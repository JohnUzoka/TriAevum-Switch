#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compiles the SariaUI interface's controller messages for the EUR game.

From SariaUI's tools/oot3d/build-message-patches.py (tgacquin/oot3d-sariaui
40703bf5, GPL-2.0-or-later), regenerated for the game this port runs: the EUR
executable reads message/eu/eu.qm, English in slot 2, French 4, Spanish 6
(a USA dump's us.qm gets the same text there at import, AdaptQmTable).

Usage:
  build_saria_messages.py eu.qm ltn16.qbf messages/english.json messages/french.json
      messages/spanish.json output.h [review.txt]

Catalogs (messages/*.json) give find/replace edits on each message's text in
SariaUI's markup: UTF-8 text, a newline for QM's line break, {cc} or {cc:args}
for QM commands ({24:06} the A icon, {1d:43} a colour). On top of that the
replacement text names the player's controls with labels resolved in game from
the bindings (oot3d_saria_messages.h):
  {$item1} {$item2}    the buttons that use item slots I / II
  {$equip1} {$equip2}  the Items page's buttons that assign to I / II
  {$prev} {$next}      the pause pages' buttons towards Gear / towards Map
  {$pause}             the button that opens the pause pages (the game's START)
  {$view} {$ocarina} {$minimap}  the D-pad direction (or button) of that action
and {?name}text{|}other text{/} picks the first text when that label is bound.
A message whose labels outside {?..} are unbound keeps the game's text.

Only changed spans are embedded (with each original message's FNV-1a 64 and
size), as SariaUI does: the player's own eu.qm supplies all other text.

Checks, as SariaUI's message-catalog-check.py: script controls (everything but
colours and icons) unchanged; no touch-screen icon (16-1d) or touch wording
left; lines no wider than max(310, the original's) in ltn16 at the widest
labels; no page grows past max(4, its original lines).
"""

import difflib
import json
import re
import struct
import sys
from pathlib import Path

ARGS = {0: 0, 1: 0, 2: 1, 3: 2, 4: 0, 5: 0, 6: 1, 7: 0, 8: 1, 10: 1, 11: 0, 12: 0, 14: 5, 15: 1,
        16: 1, 17: 3, 18: 0, 19: 0, 20: 0, 21: 0, 22: 0, 23: 0, 24: 1, 25: 0, 26: 4, 27: 6, 28: 0,
        29: 1, 30: 0, 35: 1, 36: 1, 37: 3, 38: 1, 39: 0, 40: 0, 41: 0, 42: 0, 43: 0}
LABELS = ['item1', 'item2', 'equip1', 'equip2', 'prev', 'next', 'pause', 'view', 'ocarina', 'minimap']
CPP_LABELS = ['Item1', 'Item2', 'Equip1', 'Equip2', 'PagePrev', 'PageNext', 'Pause', 'View', 'Ocarina',
              'Minimap']
# What a label can read in game: a button name or a D-pad / stick icon.
LABEL_TEXTS = ['ZL', 'ZR', 'L', 'R', '+', '-', 'X', 'Y', 'A', 'B', 'LS', 'RS']
ICON_WIDTH = 16
SLOTS = {'English': 2, 'French': 4, 'Spanish': 6}
TOUCH_WORDS = {
    'English': r'\b(tap|touch|subscreen|upper.screen|lower.screen)\b',
    'French': r'écran (tactile|supérieur|inférieur)',
    'Spanish': r'pantalla (táctil|superior|inferior)',
}


def decode(b):
    out = []
    i = 0
    while i < len(b):
        if b[i] != 127:
            end = b.find(b'\x7f', i)
            end = len(b) if end < 0 else end
            out.append(b[i:end].decode('utf8'))
            i = end
            continue
        cmd = b[i + 1]
        n = ARGS[cmd]
        v = b[i + 2:i + 2 + n]
        assert len(v) == n
        out.append('\n' if cmd == 28 else '{%02x%s}' % (cmd, ':' + v.hex() if n else ''))
        i += 2 + n
        if cmd == 0:
            assert not any(b[i:])
            break
    return ''.join(out)


TOKEN = re.compile(r'(\{\?[a-z0-9]+\}.*?\{\|\}.*?\{/\}|\{\$[a-z0-9]+\}|\{[0-9a-f]{2}(?::[0-9a-f]+)?\}|\n)', re.S)


def units(s):
    """Markup -> units: ('b', bytes) per character or command, ('l', name),
    ('if', name, then units, else units)."""
    out = []
    for part in TOKEN.split(s):
        if not part:
            continue
        if part == '\n':
            out.append(('b', b'\x7f\x1c'))
        elif part.startswith('{?'):
            m = re.fullmatch(r'\{\?([a-z0-9]+)\}(.*?)\{\|\}(.*?)\{/\}', part, re.S)
            assert m and m[1] in LABELS, part
            then, other = units(m[2]), units(m[3])
            assert all(u[0] != 'if' for u in then + other), part
            out.append(('if', m[1], tuple(then), tuple(other)))
        elif part.startswith('{$'):
            name = part[2:-1]
            assert name in LABELS, part
            out.append(('l', name))
        elif part.startswith('{'):
            bits = part[1:-1].split(':')
            cmd = int(bits[0], 16)
            args = bytes.fromhex(bits[1]) if len(bits) > 1 else b''
            assert len(args) == ARGS[cmd], part
            out.append(('b', bytes([127, cmd]) + args))
        else:
            for ch in part:
                out.append(('b', ch.encode('utf8')))
    return out


def script_controls(s):
    # Typography and control icons can change. Script flow, timing, choices,
    # variables, item-get events and normal/MQ alternatives must stay exact.
    s = TOKEN.sub(lambda m: '' if m[0].startswith('{$') or m[0].startswith('{?') else m[0], s)
    return [x for x in re.findall(r'\{[0-9a-f]{2}(?::[0-9a-f]+)?\}', s) if x[1:3] not in ('1d', '24')]


def fnv(b):
    h = 14695981039346656037
    for x in b:
        h = ((h ^ x) * 1099511628211) & ((1 << 64) - 1)
    return h


def renderings(s):
    """Each way the text can read: every {?..} both ways, labels as '\x01'."""
    m = re.search(r'\{\?([a-z0-9]+)\}(.*?)\{\|\}(.*?)\{/\}', s, re.S)
    if not m:
        return [re.sub(r'\{\$[a-z0-9]+\}', '\x01', s)]
    head, tail = s[:m.start()], s[m.end():]
    return renderings(head + m[2] + tail) + renderings(head + m[3] + tail)


def compile_catalog(qm, catalog, advances, label_width):
    language = catalog['language']
    slot = catalog['language_slot']
    assert SLOTS[language] == slot, language
    count = struct.unpack_from('<I', qm, 8)[0]
    source = {}
    for i in range(count):
        at = 16 + i * 96
        mid = struct.unpack_from('<I', qm, at)[0]
        off, size = struct.unpack_from('<II', qm, at + 16 + slot * 8)
        if size:
            source[mid] = qm[off:off + size]

    def widths(s):
        s = re.sub(r'\{24:[0-9a-f]+\}', '\x02', s).replace('{0b}', 'WWWWWWWW').replace('{01}', '\n')
        lines = re.sub(r'\{[^}]+\}', '', s).splitlines()
        return [sum(label_width if c == '\x01' else ICON_WIDTH if c == '\x02' else advances[ord(c)]
                    for c in line) for line in lines]

    compiled = []
    review = []
    errors = []
    for key, entry in catalog['messages'].items():
        mid = int(key, 16)
        old = source[mid]
        text = decode(old)
        original = text
        for edit in entry.get('edits', []):
            assert text.count(edit['find']) == 1, (language, key, edit['find'])
            text = text.replace(edit['find'], edit['replace'])
        for edit in catalog.get('common', []):
            text = text.replace(edit['find'], edit['replace'])
        assert text != original, (language, key)
        assert script_controls(text) == script_controls(original), (language, key)
        for reading in renderings(text):
            if re.search(r'\{24:(16|17|18|19|1a|1b|1c|1d)\}', reading):
                errors.append('%s %s: a touch-screen icon is left' % (language, key))
            plain = ' '.join(re.sub(r'\{[^}]+\}', '', reading).split())
            if re.search(TOUCH_WORDS[language], plain, re.I):
                errors.append('%s %s: touch wording is left: %s' % (language, key, plain))
            limit = max(310, max(widths(original)))
            for line, width in zip(re.sub(r'\{[^}]+\}', '', reading.replace('{01}', '\n')).splitlines(),
                                   widths(reading)):
                if width > limit:
                    errors.append('%s %s: %d > %d wide: %r' % (language, key, width, limit, line))
            pages = re.split(r'\{(?:01|08:..)\}\n?', reading)
            for old_page, new_page in zip(re.split(r'\{(?:01|08:..)\}\n?', original), pages):
                if len(new_page.splitlines()) > max(4, len(old_page.splitlines())):
                    errors.append('%s %s: a page of %d lines' % (language, key, len(new_page.splitlines())))
        if errors:
            continue
        old_units = units(original)
        assert b''.join(u[1] for u in old_units) == old, (language, key)
        new_units = units(text)
        offsets = [0]
        for u in old_units:
            offsets.append(offsets[-1] + len(u[1]))
        edits = []
        matcher = difflib.SequenceMatcher(None, old_units, new_units, autojunk=False)
        for op, a1, a2, b1, b2 in matcher.get_opcodes():
            if op != 'equal':
                edits.append((offsets[a1], offsets[a2] - offsets[a1], new_units[b1:b2]))
        compiled.append((mid, fnv(old), len(old), edits))
        review.append('%s 0x%s\n%s\n' % (language.upper(), key, text))
    return compiled, review, errors


def pieces(units_list):
    """Units -> C++ Piece initialisers (adjacent bytes merged)."""
    out = []
    pending = b''

    def flush():
        nonlocal pending
        if pending:
            escaped = ''.join('\\x%02x' % x for x in pending)
            out.append('{PieceKind::Text, Label::Item1, 0, 0, std::string_view{"%s", %d}}' % (escaped, len(pending)))
            pending = b''

    for u in units_list:
        if u[0] == 'b':
            pending += u[1]
            continue
        flush()
        if u[0] == 'l':
            out.append('{PieceKind::Label, Label::%s, 0, 0, {}}' % CPP_LABELS[LABELS.index(u[1])])
        else:
            then, other = pieces(u[2]), pieces(u[3])
            out.append('{PieceKind::IfBound, Label::%s, %d, %d, {}}' % (
                CPP_LABELS[LABELS.index(u[1])], len(then), len(other)))
            out.extend(then)
            out.extend(other)
    flush()
    return out


def main():
    if len(sys.argv) not in (7, 8):
        sys.exit(__doc__)
    qm = Path(sys.argv[1]).read_bytes()
    font = Path(sys.argv[2]).read_bytes()
    assert qm[:8] == b'QM\0\0\4\0\0\0'
    assert font[:4] == b'QBF1'
    glyphs = struct.unpack_from('<H', font, 4)[0]
    advances = {struct.unpack_from('<H', font, 16 + i * 8)[0]: font[16 + i * 8 + 5] + font[15]
                for i in range(glyphs)}
    label_width = max([ICON_WIDTH] + [sum(advances[ord(c)] for c in t) for t in LABEL_TEXTS])
    lines = ['// SPDX-License-Identifier: GPL-2.0-or-later',
             '// Generated by tools/oot3d/sariaui/build_saria_messages.py from',
             '// tools/oot3d/sariaui/messages/*.json (SariaUI\'s controller messages for our',
             '// controls); edit those and regenerate. Only changed spans of each message',
             '// are embedded; the player\'s eu.qm supplies all other text.',
             '#pragma once', '', '#include "oot3d_saria_messages.h"', '',
             'namespace Oot3dNativeGame::SariaMessages {', '']
    catalogs = []
    review = []
    errors = []
    ids = None
    results = []
    for path in sys.argv[3:6]:
        catalog = json.loads(Path(path).read_text())
        compiled, text, problems = compile_catalog(qm, catalog, advances, label_width)
        errors += problems
        review += text
        results.append((catalog, compiled))
    if errors:
        sys.exit('\n'.join(errors))
    for catalog, compiled in results:
        language = catalog['language']
        these = {mid for mid, _, _, _ in compiled}
        assert ids is None or these == ids, language
        ids = these
        for mid, _, _, edits in compiled:
            for index, (_, _, insert) in enumerate(edits):
                body = pieces(insert)
                if body:
                    lines.append('inline constexpr Piece k%s%04X_%d[]{' % (language, mid, index))
                    lines += ['    %s,' % p for p in body]
                    lines.append('};')
            lines.append('inline constexpr Edit k%s%04X[]{' % (language, mid))
            for index, (offset, remove, insert) in enumerate(edits):
                span = 'k%s%04X_%d' % (language, mid, index) if insert else '{}'
                lines.append('    {%d, %d, %s},' % (offset, remove, span))
            lines.append('};')
        lines.append('inline constexpr Message k%sMessages[]{' % language)
        for mid, h, size, _ in compiled:
            lines.append('    {0x%04X, 0x%016XULL, %d, k%s%04X},' % (mid, h, size, language, mid))
        lines += ['};', '']
        catalogs.append((language, catalog['language_slot']))
    lines.append('inline constexpr Catalog kCatalogs[]{')
    for language, slot in catalogs:
        lines.append('    {"%s", %d, k%sMessages},' % (language.lower(), slot, language))
    lines += ['};', '', '} // namespace Oot3dNativeGame::SariaMessages', '']
    Path(sys.argv[6]).write_text('\n'.join(lines))
    if len(sys.argv) > 7:
        Path(sys.argv[7]).write_text('\n'.join(review))
    print('compiled %d messages in %s' % (len(ids), ', '.join(l for l, _ in catalogs)))


if __name__ == '__main__':
    main()
