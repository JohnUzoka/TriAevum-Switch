#!/usr/bin/env python3
"""USA Rev 1 -> EUR address translator for OoT3D code.bin images.

SariaUI (https://github.com/tgacquin/oot3d-sariaui) hard-codes USA Rev 1
guest addresses; our runtime always executes the canonical EUR code.bin.
This tool aligns both executables and translates addresses between them:

* The text, rodata and data segments (from exheader.bin) are aligned word by
  word on normalized content: B/BL/BLX immediates, PC-relative load/ADR
  offsets and words that point into the module are masked, so code that only
  moved keeps aligning. Aligned runs are found with unique k-gram anchors
  (patience diff), small gaps with difflib; equal-sized unmatched gaps between
  runs are mapped positionally with low confidence, unequal gaps are unmapped.
* Each mapped word is then checked: identical words are "exact"; words that
  differ only in a relocated field are "relocated" when the field's USA target
  translates to the EUR target under the same mapping, else "inconsistent".
* BSS is not in the file. It is mapped by segment-relative offset when both
  BSS sizes match and no aligned code/data pointer pair contradicts it; the
  pointer pairs into BSS are the verification evidence.

Inputs are only read. Nothing derived from them is written except where the
user points --out.

Usage:
  usa_to_eur_map.py --usa DIR --eur DIR translate 0x43fdf8 0x1da694
  usa_to_eur_map.py --usa DIR --eur DIR audit --saria SARIAUI_CHECKOUT --out FILE

DIR holds code.bin and exheader.bin (decrypted, decompressed).
"""

from __future__ import annotations

import argparse
import bisect
import difflib
import re
import struct
import sys
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path

PAGE = 0x1000
ADDR_TOKEN = 1 << 32          # normalized stand-in for a pointer into the module
DIFFLIB_LIMIT = 1_000_000     # max len(a)*len(b) handed to difflib
ANCHOR_K = 8                  # k-gram length for unique anchors
HIGH_RUN = 4                  # aligned runs shorter than this give medium confidence
BSS_BRACKET = 0x400           # max distance to bracketing BSS pointer evidence


# --------------------------------------------------------------------------- image

@dataclass(frozen=True)
class Segment:
    name: str
    addr: int
    size: int
    offset: int | None        # file offset in code.bin, None for BSS

    @property
    def end(self) -> int:
        return self.addr + self.size

    def __contains__(self, addr: int) -> bool:
        return self.addr <= addr < self.end


class Image:
    """A code.bin plus its exheader codeset info."""

    def __init__(self, code: bytes, exheader: bytes):
        if len(exheader) < 0x40:
            raise ValueError('exheader too short')
        self.program_id = (struct.unpack_from('<Q', exheader, 0x200)[0]
                           if len(exheader) >= 0x208 else 0)
        segments = []
        offset = 0
        for name, at in (('text', 0x10), ('rodata', 0x20), ('data', 0x30)):
            addr, pages, size = struct.unpack_from('<III', exheader, at)
            if offset + size > len(code):
                raise ValueError(f'code.bin too short for {name}')
            segments.append(Segment(name, addr, size, offset))
            offset += pages * PAGE
        data = segments[2]
        bss_size = struct.unpack_from('<I', exheader, 0x3C)[0]
        # The game's own pointers place .bss right after the data file bytes.
        segments.append(Segment('bss', data.end, bss_size, None))
        self.segments = segments
        self.code = code
        self.lo = segments[0].addr
        self.hi = max(s.end for s in segments)

    def segment(self, name: str) -> Segment:
        return next(s for s in self.segments if s.name == name)

    def segment_of(self, addr: int) -> Segment | None:
        return next((s for s in self.segments if addr in s), None)

    def word(self, addr: int) -> int | None:
        seg = self.segment_of(addr)
        if seg is None or seg.offset is None or addr & 3 or addr + 4 > seg.end:
            return None
        return struct.unpack_from('<I', self.code, seg.offset + addr - seg.addr)[0]

    def words(self, seg: Segment) -> list[int]:
        n = seg.size // 4
        return list(struct.unpack_from(f'<{n}I', self.code, seg.offset))

    @classmethod
    def from_dir(cls, path: str | Path) -> 'Image':
        path = Path(path)
        return cls((path/'code.bin').read_bytes(), (path/'exheader.bin').read_bytes())


# --------------------------------------------------------------------------- ARM

def _sext(value: int, bits: int) -> int:
    sign = 1 << (bits - 1)
    return (value & (sign - 1)) - (value & sign)


def pc_target(addr: int, w: int) -> int | None:
    """Address an ARM instruction at addr refers to PC-relatively, if any."""
    cond = w >> 28
    if (w >> 25) & 7 == 5:                                   # B, BL, BLX imm
        target = addr + 8 + (_sext(w & 0xFFFFFF, 24) << 2)
        return (target + ((w >> 23) & 2)) if cond == 15 else target
    if cond == 15 or (w >> 16) & 15 != 15:
        return None
    up = (w >> 23) & 1
    if (w >> 26) & 3 == 1 and not (w >> 25) & 1:              # LDR/STR literal
        imm = w & 0xFFF
    elif (w >> 25) & 7 == 0 and (w >> 22) & 1 and w & 0x90 == 0x90 and (w >> 5) & 3:
        imm = ((w >> 4) & 0xF0) | (w & 0xF)                    # LDRH/LDRSB/LDRD literal
    elif (w >> 24) & 15 == 13 and (w >> 9) & 7 == 5:           # VLDR literal
        imm = (w & 0xFF) << 2
    elif (w >> 25) & 7 == 1 and (w >> 21) & 15 in (2, 4) and not (w >> 20) & 1:
        rot = ((w >> 8) & 15) * 2                              # ADR (ADD/SUB rd, pc, #imm)
        imm = ((w & 0xFF) >> rot | (w & 0xFF) << (32 - rot)) & 0xFFFFFFFF
        up = (w >> 21) & 15 == 4
    else:
        return None
    return addr + 8 + (imm if up else -imm)


def normalize_text(w: int, lo: int, hi: int) -> int:
    if lo <= w < hi:
        return ADDR_TOKEN
    cond = w >> 28
    if (w >> 25) & 7 == 5:
        return w & (0xFE000000 if cond == 15 else 0xFF000000)
    if cond == 15 or (w >> 16) & 15 != 15:
        return w
    if (w >> 26) & 3 == 1 and not (w >> 25) & 1:
        return w & 0xFFFFF000
    if (w >> 25) & 7 == 0 and (w >> 22) & 1 and w & 0x90 == 0x90 and (w >> 5) & 3:
        return w & 0xFFFFF0F0
    if (w >> 24) & 15 == 13 and (w >> 9) & 7 == 5:
        return w & 0xFFFFFF00
    if (w >> 25) & 7 == 1 and (w >> 21) & 15 in (2, 4) and not (w >> 20) & 1:
        return w & 0xFFFFF000
    return w


def normalize(seg_name: str, words: list[int], lo: int, hi: int) -> list[int]:
    if seg_name == 'text':
        return [normalize_text(w, lo, hi) for w in words]
    return [ADDR_TOKEN if lo <= w < hi else w for w in words]


# --------------------------------------------------------------------------- alignment

def _lis(pairs: list[tuple[int, int]]) -> list[tuple[int, int]]:
    """Longest subsequence of pairs (sorted by first) increasing in second."""
    tails: list[int] = []
    tail_index: list[int] = []
    prev = [-1] * len(pairs)
    for n, (_, j) in enumerate(pairs):
        k = bisect.bisect_left(tails, j)
        if k == len(tails):
            tails.append(j)
            tail_index.append(n)
        else:
            tails[k] = j
            tail_index[k] = n
        prev[n] = tail_index[k - 1] if k else -1
    out = []
    n = tail_index[-1] if tail_index else -1
    while n >= 0:
        out.append(pairs[n])
        n = prev[n]
    return out[::-1]


def _unique_anchors(a, b, a0, a1, b0, b1, k):
    def grams(s, lo, hi):
        seen: dict[int, int] = {}
        for i in range(lo, hi - k + 1):
            h = hash(tuple(s[i:i + k]))
            seen[h] = -1 if h in seen else i
        return seen
    ga = grams(a, a0, a1)
    gb = grams(b, b0, b1)
    pairs = []
    for h, i in ga.items():
        j = gb.get(h, -1)
        if i >= 0 and j >= 0 and a[i:i + k] == b[j:j + k]:
            pairs.append((i, j))
    pairs.sort()
    return _lis(pairs)


def _align(a, b, a0, a1, b0, b1, k, out):
    n = 0
    limit = min(a1 - a0, b1 - b0)
    while n < limit and a[a0 + n] == b[b0 + n]:
        n += 1
    if n:
        out.append((a0, b0, n))
        a0 += n
        b0 += n
    n = 0
    limit = min(a1 - a0, b1 - b0)
    while n < limit and a[a1 - 1 - n] == b[b1 - 1 - n]:
        n += 1
    if n:
        out.append((a1 - n, b1 - n, n))
        a1 -= n
        b1 -= n
    if a0 >= a1 or b0 >= b1:
        return
    if (a1 - a0) * (b1 - b0) <= DIFFLIB_LIMIT:
        matcher = difflib.SequenceMatcher(None, a[a0:a1], b[b0:b1], autojunk=False)
        out.extend((a0 + i, b0 + j, size) for i, j, size in matcher.get_matching_blocks() if size)
        return
    anchors = _unique_anchors(a, b, a0, a1, b0, b1, k)
    if not anchors:
        if k > 1:
            _align(a, b, a0, a1, b0, b1, k // 2, out)
        return                 # too large and nothing unique: left unaligned
    ca, cb = a0, b0
    for i, j in anchors:
        if i < ca or j < cb:
            continue
        while i > ca and j > cb and a[i - 1] == b[j - 1]:
            i -= 1
            j -= 1
        e = 0
        while i + e < a1 and j + e < b1 and a[i + e] == b[j + e]:
            e += 1
        _align(a, b, ca, i, cb, j, k, out)
        out.append((i, j, e))
        ca, cb = i + e, j + e
    _align(a, b, ca, a1, cb, b1, k, out)


def align(a: list, b: list, k: int = ANCHOR_K) -> list[tuple[int, int, int]]:
    """Monotonic runs (i, j, length) with a[i:i+length] == b[j:j+length]."""
    raw: list[tuple[int, int, int]] = []
    _align(a, b, 0, len(a), 0, len(b), k, raw)
    raw.sort()
    runs: list[tuple[int, int, int]] = []
    for i, j, n in raw:
        if runs and runs[-1][0] + runs[-1][2] == i and runs[-1][1] + runs[-1][2] == j:
            pi, pj, pn = runs[-1]
            runs[-1] = (pi, pj, pn + n)
        else:
            runs.append((i, j, n))
    return runs


# --------------------------------------------------------------------------- mapping

@dataclass(frozen=True)
class Piece:
    usa: int
    size: int
    eur: int
    kind: str                 # 'run' or 'positional'
    run_words: int


@dataclass(frozen=True)
class Translation:
    usa: int
    eur: int | None
    segment: str
    confidence: str           # high, medium, low, none
    match: str                # exact, relocated, inconsistent, positional, bss-offset, unmapped...
    verify: str               # verified, unverified, unmapped
    note: str = ''


@dataclass(frozen=True)
class SiteCheck:
    status: str               # verified, reloc, mismatch, usa-mismatch, unmapped
    translation: Translation
    eur_words: tuple[int | None, ...]
    note: str = ''


class AddressMap:
    def __init__(self, usa: Image, eur: Image):
        self.usa = usa
        self.eur = eur
        self.pieces: list[Piece] = []
        self.unaligned: list[tuple[int, int, int, int]] = []   # usa, usa_size, eur, eur_size
        self._pairs: list[tuple[int, int, str]] = []           # aligned word addr pairs (usa, eur, seg)
        for name in ('text', 'rodata', 'data'):
            self._align_segment(usa.segment(name), eur.segment(name))
        self.pieces.sort(key=lambda p: p.usa)
        self._starts = [p.usa for p in self.pieces]
        self._build_bss()

    @classmethod
    def from_dirs(cls, usa_dir, eur_dir) -> 'AddressMap':
        return cls(Image.from_dir(usa_dir), Image.from_dir(eur_dir))

    # -- construction

    def _align_segment(self, us: Segment, es: Segment):
        uw = self.usa.words(us)
        ew = self.eur.words(es)
        runs = align(normalize(us.name, uw, self.usa.lo, self.usa.hi),
                     normalize(es.name, ew, self.eur.lo, self.eur.hi))
        prev_i = prev_j = 0
        for i, j, n in runs + [(len(uw), len(ew), 0)]:
            gap_a, gap_b = i - prev_i, j - prev_j
            if gap_a and gap_a == gap_b:
                self.pieces.append(Piece(us.addr + 4*prev_i, 4*gap_a, es.addr + 4*prev_j,
                                         'positional', 0))
            elif gap_a or gap_b:
                self.unaligned.append((us.addr + 4*prev_i, 4*gap_a, es.addr + 4*prev_j, 4*gap_b))
            if n:
                self.pieces.append(Piece(us.addr + 4*i, 4*n, es.addr + 4*j, 'run', n))
                lo, hi = self.usa.lo, self.usa.hi
                for k in range(n):
                    if lo <= uw[i + k] < hi:
                        self._pairs.append((uw[i + k], ew[j + k], us.name))
            prev_i, prev_j = i + n, j + n

    def _build_bss(self):
        ub, eb = self.usa.segment('bss'), self.eur.segment('bss')
        evidence: dict[int, Counter] = defaultdict(Counter)
        for u, e, _ in self._pairs:
            if u in ub:
                evidence[u][e] += 1
        self.bss_evidence: dict[int, bool] = {}
        for u, counter in evidence.items():
            expected = eb.addr + (u - ub.addr)
            self.bss_evidence[u] = set(counter) == {expected}
        self.bss_contradictions = sorted(u for u, ok in self.bss_evidence.items() if not ok)
        self.bss_mapped = ub.size == eb.size and not self.bss_contradictions
        self._bss_keys = sorted(self.bss_evidence)

    # -- lookup

    def _piece(self, addr: int) -> Piece | None:
        n = bisect.bisect_right(self._starts, addr) - 1
        if n >= 0 and addr < self.pieces[n].usa + self.pieces[n].size:
            return self.pieces[n]
        return None

    def map_raw(self, addr: int) -> int | None:
        """Piecewise mapping without verification."""
        seg = self.usa.segment_of(addr)
        if seg is None:
            return None
        if seg.name == 'bss':
            return self.eur.segment('bss').addr + addr - seg.addr if self.bss_mapped else None
        piece = self._piece(addr)
        return None if piece is None else piece.eur + addr - piece.usa

    def compare_words(self, ua: int, uw: int, ea: int, ew: int, seg_name: str) -> str:
        """exact, relocated, inconsistent, unverifiable or different.

        Identical words are exact: they confirm the location even when the
        value merely looks like a pointer (pointer_consistency reports those).
        """
        if uw == ew:
            return 'exact'
        u_addr = self.usa.lo <= uw < self.usa.hi
        if u_addr and self.eur.lo <= ew < self.eur.hi:
            mapped = self.map_raw(uw)
            return 'unverifiable' if mapped is None else 'relocated' if mapped == ew else 'inconsistent'
        if seg_name == 'text' and normalize_text(uw, 0, 0) == normalize_text(ew, 0, 0):
            tu, te = pc_target(ua, uw), pc_target(ea, ew)
            if tu is not None and te is not None:
                mapped = self.map_raw(tu)
                return 'unverifiable' if mapped is None else 'relocated' if mapped == te else 'inconsistent'
        return 'different'

    def translate(self, addr: int) -> Translation:
        seg = self.usa.segment_of(addr)
        if seg is None:
            return Translation(addr, None, 'outside', 'none', 'unmapped', 'unmapped',
                               'outside the module segments')
        if seg.name == 'bss':
            return self._translate_bss(addr, seg)
        piece = self._piece(addr)
        if piece is None:
            return Translation(addr, None, seg.name, 'none', 'unmapped', 'unmapped',
                               'USA bytes have no aligned EUR counterpart')
        eur = piece.eur + addr - piece.usa
        if piece.kind == 'positional':
            return Translation(addr, eur, seg.name, 'low', 'positional', 'unverified',
                               'inside an equal-sized changed block')
        ua, ea = addr & ~3, eur & ~3
        match = self.compare_words(ua, self.usa.word(ua), ea, self.eur.word(ea), seg.name)
        if match in ('exact', 'relocated'):
            confidence = 'high' if piece.run_words >= HIGH_RUN else 'medium'
            verify = 'verified'
        else:
            confidence, verify = 'low', 'unverified'
        return Translation(addr, eur, seg.name, confidence, match, verify,
                           f'run of {piece.run_words} words')

    def _translate_bss(self, addr: int, seg: Segment) -> Translation:
        if not self.bss_mapped:
            why = ('BSS sizes differ' if seg.size != self.eur.segment('bss').size
                   else f'{len(self.bss_contradictions)} pointer pairs contradict the offset layout')
            return Translation(addr, None, 'bss', 'none', 'unmapped', 'unmapped', why)
        eur = self.eur.segment('bss').addr + addr - seg.addr
        if self.bss_evidence.get(addr):
            return Translation(addr, eur, 'bss', 'high', 'bss-offset', 'verified',
                               'same pointer at aligned code/data')
        n = bisect.bisect_left(self._bss_keys, addr)
        below = self._bss_keys[n - 1] if n else None
        above = self._bss_keys[n] if n < len(self._bss_keys) else None
        if (below is not None and above is not None
                and addr - below <= BSS_BRACKET and above - addr <= BSS_BRACKET):
            return Translation(addr, eur, 'bss', 'medium', 'bss-offset', 'verified',
                               f'bracketed by pointers at -0x{addr - below:x}/+0x{above - addr:x}')
        return Translation(addr, eur, 'bss', 'low', 'bss-offset', 'unverified',
                           'no nearby pointer evidence')

    # -- hook verification

    def check_words(self, addr: int, words: list[int]) -> SiteCheck:
        """Check that the words a hook expects at USA addr are at the mapped EUR address."""
        t = self.translate(addr)
        usa_words = [self.usa.word(addr + 4*k) for k in range(len(words))]
        if usa_words != words:
            got = ' '.join('-' if w is None else f'{w:08x}' for w in usa_words)
            return SiteCheck('usa-mismatch', t, (), f'USA image has {got}')
        if t.eur is None:
            return SiteCheck('unmapped', t, ())
        eur_words = tuple(self.eur.word(t.eur + 4*k) for k in range(len(words)))
        if list(eur_words) == words:
            return SiteCheck('verified', t, eur_words)
        notes = []
        reloc = True
        for k, (u, e) in enumerate(zip(words, eur_words)):
            if u == e:
                continue
            if self.map_raw(addr + 4*k) != t.eur + 4*k:
                reloc = False
                notes.append(f'+{4*k}: not contiguous in EUR')
                continue
            how = 'different' if e is None else self.compare_words(addr + 4*k, u, t.eur + 4*k, e, t.segment)
            reloc &= how == 'relocated'
            notes.append(f'+{4*k}: {how}')
        return SiteCheck('reloc' if reloc else 'mismatch', t, eur_words, ', '.join(notes))

    def check_read(self, addr: int, value: int) -> SiteCheck:
        """Check a `Read(addr) == value` guard; pointer values are translated too.

        Guards on BSS read runtime state, so only the expected value is translated.
        """
        t = self.translate(addr)
        expected = self.map_raw(value) if self.usa.lo <= value < self.usa.hi else value
        if t.segment == 'bss':
            if t.eur is None or expected is None:
                return SiteCheck('unmapped', t, ())
            return SiteCheck('runtime', t, (expected,), 'BSS has no file bytes; expected EUR value shown')
        usa_word = self.usa.word(addr)
        if usa_word != value:
            got = '-' if usa_word is None else f'{usa_word:08x}'
            return SiteCheck('usa-mismatch', t, (), f'USA image has {got}')
        if t.eur is None:
            return SiteCheck('unmapped', t, ())
        eur_word = self.eur.word(t.eur)
        if eur_word == value:
            if expected == value:
                return SiteCheck('verified', t, (eur_word,))
            return SiteCheck('mismatch', t, (eur_word,), f'pointer value should translate to {expected:#x}')
        how = 'different' if eur_word is None else self.compare_words(addr, value, t.eur, eur_word, t.segment)
        return SiteCheck('reloc' if how == 'relocated' else 'mismatch', t, (eur_word,), how)

    # -- summaries

    def delta_ranges(self) -> list[tuple[int, int, int, str]]:
        """(usa_start, usa_end, delta, kinds) merging adjacent pieces with one delta."""
        out: list[list] = []
        for p in self.pieces:
            delta = p.eur - p.usa
            if out and out[-1][1] == p.usa and out[-1][2] == delta:
                out[-1][1] = p.usa + p.size
                out[-1][3].add(p.kind)
            else:
                out.append([p.usa, p.usa + p.size, delta, {p.kind}])
        return [(a, b, d, '+'.join(sorted(k))) for a, b, d, k in out]

    def pointer_consistency(self) -> Counter:
        """Aligned word pairs whose USA value points into the module, checked against the map.

        'same-but-moved' are identical values whose target the map moves: almost
        always packed constants that only look like pointers.
        """
        counts: Counter = Counter()
        for u, e, _ in self._pairs:
            mapped = self.map_raw(u)
            if mapped is None:
                counts['target-unmapped'] += 1
            elif mapped == e:
                counts['consistent'] += 1
            else:
                counts['same-but-moved' if u == e else 'inconsistent'] += 1
        return counts

    def word_stats(self) -> Counter:
        """(segment, match) word counts over the file-backed USA segments."""
        counts: Counter = Counter()
        for p in self.pieces:
            seg = self.usa.segment_of(p.usa).name
            if p.kind == 'positional':
                counts[(seg, 'positional')] += p.size // 4
                continue
            for k in range(0, p.size, 4):
                ua, ea = p.usa + k, p.eur + k
                counts[(seg, self.compare_words(ua, self.usa.word(ua), ea, self.eur.word(ea), seg))] += 1
        for u, size, _, _ in self.unaligned:
            if size:
                counts[(self.usa.segment_of(u).name, 'unmapped')] += size // 4
        return counts


# --------------------------------------------------------------------------- SariaUI audit

HEX_RE = re.compile(r'(?<![\w.])0[xX]([0-9a-fA-F]+)(?![\w.]|[pP])')
SITE_RE = re.compile(r'\{\s*0[xX]([0-9a-fA-F]+)u?\s*,\s*0[xX]([0-9a-fA-F]{8})u?\s*,'
                     r'\s*0[xX]([0-9a-fA-F]{8})u?\s*\}')
WORD_ROW_RE = re.compile(r'\{\s*0[xX]([0-9a-fA-F]+)u?\s*,\s*0[xX]([0-9a-fA-F]{8})u?\s*'
                         r'(?:\}|,(?!\s*0[xX][0-9a-fA-F]{8}u?\s*\}))')
READ_RE = re.compile(r'Read(?:32)?\(\s*0[xX]([0-9a-fA-F]+)u?\s*\)(?:\.value_or\([^)]*\))?\s*'
                     r'[!=]=\s*(?:std::optional<U32>\s*\{\s*)?0[xX]([0-9a-fA-F]+)')
LITERAL_LO, LITERAL_HI = 0x100000, 0x5FFFFF


def source_files(saria: Path) -> list[Path]:
    root = saria/'src'/'oot3d'
    files = []
    for path in sorted(root.rglob('*')):
        rel = path.relative_to(root)
        if (path.is_file() and path.suffix in ('.h', '.cpp', '.inc')
                and not path.name.endswith('_data.h') and 'assets' not in rel.parts):
            files.append(path)
    return files


def audit(amap: AddressMap, saria: Path) -> str:
    root = saria/'src'/'oot3d'
    files = source_files(saria)
    per_file: dict[str, Counter] = {}
    distinct: dict[int, Translation] = {}
    problems: list[tuple[str, int, Translation]] = []
    sites: list[tuple[str, int, int, list[int], SiteCheck]] = []
    word_rows: list[tuple[str, int, int, list[int], SiteCheck]] = []
    reads: list[tuple[str, int, int, int, SiteCheck]] = []
    text = amap.usa.segment('text')

    def line_of(src, pos):
        return src.count('\n', 0, pos) + 1

    for path in files:
        rel = str(path.relative_to(root))
        src = path.read_text(errors='replace')
        counts = Counter()
        for m in HEX_RE.finditer(src):
            value = int(m.group(1), 16)
            if not LITERAL_LO <= value <= LITERAL_HI:
                continue
            t = distinct.get(value) or distinct.setdefault(value, amap.translate(value))
            status = 'unmapped' if t.eur is None else f'mapped-{t.verify}'
            counts[status] += 1
            if status != 'mapped-verified':
                problems.append((rel, line_of(src, m.start()), t))
        per_file[rel] = counts
        for m in SITE_RE.finditer(src):
            pc, ins, fol = (int(g, 16) for g in m.groups())
            if pc in text and not pc & 3:
                sites.append((rel, line_of(src, m.start()), pc, [ins, fol],
                              amap.check_words(pc, [ins, fol])))
        for m in WORD_ROW_RE.finditer(src):
            pc, word = (int(g, 16) for g in m.groups())
            if pc in text and not pc & 3:
                word_rows.append((rel, line_of(src, m.start()), pc, [word],
                                  amap.check_words(pc, [word])))
        for m in READ_RE.finditer(src):
            addr, value = (int(g, 16) for g in m.groups())
            if amap.usa.segment_of(addr) is not None:
                reads.append((rel, line_of(src, m.start()), addr, value, amap.check_read(addr, value)))

    out: list[str] = []
    w = out.append
    w('SariaUI USA Rev 1 -> EUR address audit')
    w(f'USA program id {amap.usa.program_id:016x}, EUR program id {amap.eur.program_id:016x}')
    w('')
    w('Segments (USA / EUR):')
    for us, es in zip(amap.usa.segments, amap.eur.segments):
        w(f'  {us.name:<6} {us.addr:#08x}+{us.size:#08x}  /  {es.addr:#08x}+{es.size:#08x}')
    w('')
    w('Alignment pieces (USA range, EUR delta, kind):')
    for a, b, d, kinds in amap.delta_ranges():
        w(f'  {a:#08x}-{b:#08x}  {d:+#x}  {kinds}')
    w(f'Unaligned gaps: {len(amap.unaligned)} (USA {sum(u[1] for u in amap.unaligned):#x} bytes '
      f'without EUR counterpart, EUR {sum(u[3] for u in amap.unaligned):#x} bytes without USA counterpart)')
    for u, us_, e, es_ in amap.unaligned:
        w(f'  USA {u:#08x}+{us_:#x}  EUR {e:#08x}+{es_:#x}')
    w('')
    w('Per-word alignment of file segments (USA words):')
    stats = amap.word_stats()
    kinds = ('exact', 'relocated', 'inconsistent', 'unverifiable', 'positional', 'unmapped')
    for seg in ('text', 'rodata', 'data'):
        w(f'  {seg:<6} ' + '  '.join(f'{k} {stats[(seg, k)]}' for k in kinds))
    pc = amap.pointer_consistency()
    w(f'Aligned pointer-valued pairs: {sum(pc.values())} total, {pc["consistent"]} consistent, '
      f'{pc["inconsistent"]} inconsistent, {pc["same-but-moved"]} identical values the map moves '
      f'(non-pointer constants), {pc["target-unmapped"]} target unmapped')
    w(f'BSS: {"offset-mapped" if amap.bss_mapped else "UNMAPPED"}; '
      f'{len(amap.bss_evidence)} distinct pointer targets as evidence, '
      f'{len(amap.bss_contradictions)} contradicting')
    w('')

    totals = Counter()
    for counts in per_file.values():
        totals.update(counts)
    occurrences = sum(totals.values())
    dstat = Counter('unmapped' if t.eur is None else f'mapped-{t.verify}' for t in distinct.values())
    by_seg = Counter((t.segment, 'unmapped' if t.eur is None else f'mapped-{t.verify}')
                     for t in distinct.values())
    w(f'Literals 0x{LITERAL_LO:x}-0x{LITERAL_HI:x} in {len(files)} files (skipping *_data.h and assets/):')
    w(f'  occurrences: {occurrences}  verified {totals["mapped-verified"]}  '
      f'unverified {totals["mapped-unverified"]}  unmapped {totals["unmapped"]}  '
      f'mapped {100*(occurrences - totals["unmapped"])/max(occurrences, 1):.1f}%  '
      f'verified {100*totals["mapped-verified"]/max(occurrences, 1):.1f}%')
    w(f'  distinct:    {len(distinct)}  verified {dstat["mapped-verified"]}  '
      f'unverified {dstat["mapped-unverified"]}  unmapped {dstat["unmapped"]}  '
      f'mapped {100*(len(distinct) - dstat["unmapped"])/max(len(distinct), 1):.1f}%')
    w('  distinct by segment:')
    for seg in ('text', 'rodata', 'data', 'bss', 'outside'):
        row = {k: by_seg[(seg, k)] for k in ('mapped-verified', 'mapped-unverified', 'unmapped')}
        w(f'    {seg:<8} verified {row["mapped-verified"]:>4}  unverified {row["mapped-unverified"]:>4}  '
          f'unmapped {row["unmapped"]:>4}')
    w('')

    def rate(rows):
        ok = sum(1 for r in rows if r[-1].status == 'verified')
        detail = ', '.join(f'{k} {v}' for k, v in sorted(Counter(r[-1].status for r in rows).items()))
        return f'{ok}/{len(rows)} verified ({100*ok/max(len(rows), 1):.1f}%); {detail}'

    w(f'Site rows {{pc, instruction, following}}: {rate(sites)}')
    w(f'Word rows {{pc, word, ...}}: {rate(word_rows)}')
    w(f'Read(addr)==value guards: {rate(reads)}')
    w('  reloc = same instruction/pointer with a relocated branch/literal field; the EUR word must be used.')
    w('  runtime = guard reads BSS, only the expected EUR value is translated.')
    w('')
    w('Per-file counts (worst first: unmapped+unverified literals plus non-verified checks):')
    w(f'  {"file":<44} {"total":>5} {"verif":>5} {"unver":>5} {"unmap":>5}  checks')
    site_files = defaultdict(Counter)
    for row in sites + word_rows + reads:
        site_files[row[0]][row[-1].status] += 1

    def badness(kv):
        rel, c = kv
        checks = site_files[rel]
        return (-(c['mapped-unverified'] + c['unmapped'] + sum(checks.values()) - checks['verified']), rel)
    ranked = sorted(per_file.items(), key=badness)
    for rel, c in ranked:
        total = sum(c.values())
        if not total and rel not in site_files:
            continue
        s = ' '.join(f'{k}={v}' for k, v in sorted(site_files[rel].items()))
        w(f'  {rel:<44} {total:>5} {c["mapped-verified"]:>5} {c["mapped-unverified"]:>5} '
          f'{c["unmapped"]:>5}  {s}')
    w('')

    def fmt_t(t: Translation):
        eur = '-' if t.eur is None else f'{t.eur:#08x}'
        return f'{t.usa:#08x} -> {eur:<9} {t.segment:<7} {t.confidence:<6} {t.match:<12} {t.verify:<10} {t.note}'

    def fmt_words(ws):
        return ' '.join('-' if x is None else f'{x:08x}' for x in ws)

    for title, rows in (('Site rows', sites), ('Word rows', word_rows)):
        w(f'{title}:')
        for rel, line, pc_, words, chk in rows:
            w(f'  {rel}:{line}  {pc_:#08x} [{fmt_words(words)}] -> '
              f'{"-" if chk.translation.eur is None else f"{chk.translation.eur:#08x}"} '
              f'[{fmt_words(chk.eur_words)}] {chk.status} {chk.note}'.rstrip())
        w('')
    w('Read guards:')
    for rel, line, addr, value, chk in reads:
        w(f'  {rel}:{line}  Read({addr:#08x})=={value:#x} -> '
          f'{"-" if chk.translation.eur is None else f"{chk.translation.eur:#08x}"} '
          f'[{fmt_words(chk.eur_words)}] {chk.status} {chk.note}'.rstrip())
    w('')
    w('Literals not mapped-verified:')
    for rel, line, t in problems:
        w(f'  {rel}:{line}  {fmt_t(t)}')
    w('')
    w('All distinct literals:')
    for value in sorted(distinct):
        w(f'  {fmt_t(distinct[value])}')
    return '\n'.join(out) + '\n'


# --------------------------------------------------------------------------- CLI

def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--usa', required=True, help='directory with USA Rev 1 code.bin + exheader.bin')
    parser.add_argument('--eur', required=True, help='directory with EUR code.bin + exheader.bin')
    sub = parser.add_subparsers(dest='command', required=True)
    p_translate = sub.add_parser('translate', help='translate USA addresses')
    p_translate.add_argument('addresses', nargs='+', type=lambda s: int(s, 0))
    p_audit = sub.add_parser('audit', help='audit SariaUI address literals and hook sites')
    p_audit.add_argument('--saria', required=True, type=Path, help='SariaUI checkout')
    p_audit.add_argument('--out', type=Path, help='write the report here instead of stdout')
    args = parser.parse_args(argv)

    amap = AddressMap.from_dirs(args.usa, args.eur)
    if args.command == 'translate':
        print(f'{"USA":<10} {"EUR":<10} {"segment":<8} {"confidence":<10} {"match":<12} {"verify":<10} note')
        for addr in args.addresses:
            t = amap.translate(addr)
            eur = '-' if t.eur is None else f'{t.eur:#08x}'
            print(f'{addr:#08x}   {eur:<10} {t.segment:<8} {t.confidence:<10} {t.match:<12} {t.verify:<10} {t.note}')
        return 0
    report = audit(amap, args.saria)
    if args.out:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(report)
        print(report.split('\nPer-file')[0])
    else:
        sys.stdout.write(report)
    return 0


if __name__ == '__main__':
    sys.exit(main())
