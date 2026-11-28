import random
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from usa_to_eur_map import AddressMap, Image, align, pc_target  # noqa: E402

BASE = 0x100000
PAGE = 0x1000
RO, DATA = 0x104000, 0x105000          # 4 text pages, 1 rodata page, 1 data page
TEXT_WORDS = 3000                      # large enough to take the k-gram anchor path


def text_addr(index: int) -> int:
    return BASE + 4*index


def bl(at: int, target: int) -> int:
    return 0xEB000000 | (((target - at - 8) >> 2) & 0xFFFFFF)


def build_image(text: list[int], rodata: list[int], data: list[int], bss_size: int) -> Image:
    header = bytearray(0x400)
    header[:8] = b'Synth\0\0\0'
    struct.pack_into('<III', header, 0x10, BASE, 4, 4*len(text))
    struct.pack_into('<III', header, 0x20, RO, 1, 4*len(rodata))
    struct.pack_into('<III', header, 0x30, DATA, 1, 4*len(data))
    struct.pack_into('<I', header, 0x3C, bss_size)

    def page(words, pages):
        raw = struct.pack(f'<{len(words)}I', *words)
        return raw + bytes(pages*PAGE - len(raw))
    return Image(page(text, 4) + page(rodata, 1) + page(data, 1), bytes(header))


class Fixture:
    """USA vs EUR: 8 words inserted at 1000, 6 USA words dropped at 2000."""

    def __init__(self):
        rng = random.Random(1)
        words = [0xE0800000 | rng.getrandbits(20) for _ in range(TEXT_WORDS)]
        inserted = [0xE1A00000 | rng.getrandbits(16) for _ in range(8)]
        self.eur_index = lambda i: i if i < 1000 else i + 8 if i < 2000 else i + 2

        def build(region: str) -> list[int]:
            index = (lambda i: i) if region == 'usa' else self.eur_index
            text = list(words)
            # BL forward over the insertion, BL backward from the shifted block.
            text[500] = bl(text_addr(index(500)), text_addr(index(1500)))
            text[1600] = bl(text_addr(index(1600)), text_addr(index(100)))
            # Literal pool word holding a shifted code address.
            text[700] = text_addr(index(1200))
            if region == 'eur':
                text = text[:1000] + inserted + text[1000:2000] + text[2006:]
            return text
        bss_size = 0x1000
        usa_bss = DATA + 4*64
        self.usa_bss = usa_bss
        rodata = [0x11111111*k & 0x7FFFFFFF for k in range(64)]
        data = [0x0BADF00D]*64
        usa_data = list(data)
        eur_data = list(data)
        usa_data[3], eur_data[3] = text_addr(1200), text_addr(self.eur_index(1200))
        usa_data[4] = eur_data[4] = usa_bss + 0x10
        self.usa = build_image(build('usa'), rodata, usa_data, bss_size)
        self.eur = build_image(build('eur'), rodata, eur_data, bss_size)
        self.words = words
        self.map = AddressMap(self.usa, self.eur)


class AlignTests(unittest.TestCase):
    def test_identical_sequences(self):
        seq = list(range(50))
        self.assertEqual(align(seq, list(seq)), [(0, 0, 50)])

    def test_shifted_block(self):
        a = list(range(100))
        b = a[:40] + [1000, 1001, 1002] + a[40:]
        self.assertEqual(align(a, b), [(0, 0, 40), (40, 43, 60)])

    def test_branch_target(self):
        self.assertEqual(pc_target(0x100000, bl(0x100000, 0x100100)), 0x100100)
        self.assertEqual(pc_target(0x100100, bl(0x100100, 0x100000)), 0x100000)


class AddressMapTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.f = Fixture()
        cls.m = cls.f.map

    def test_identical_block_maps_to_itself(self):
        t = self.m.translate(text_addr(10))
        self.assertEqual((t.eur, t.segment, t.match, t.verify, t.confidence),
                         (text_addr(10), 'text', 'exact', 'verified', 'high'))
        self.assertEqual(self.m.translate(RO + 8).eur, RO + 8)

    def test_shifted_block(self):
        for i in (1000, 1100, 1999):
            t = self.m.translate(text_addr(i) + 2)
            self.assertEqual(t.eur, text_addr(i + 8) + 2)
            self.assertEqual(t.verify, 'verified')
        self.assertEqual(self.m.translate(text_addr(2500)).eur, text_addr(2502))

    def test_branch_immediate_difference(self):
        for i in (500, 1600):
            t = self.m.translate(text_addr(i))
            self.assertEqual((t.eur, t.match, t.verify), (text_addr(self.f.eur_index(i)), 'relocated', 'verified'))
        lit = self.m.translate(text_addr(700))
        self.assertEqual((lit.match, lit.verify), ('relocated', 'verified'))
        data = self.m.translate(DATA + 12)
        self.assertEqual((data.eur, data.match), (DATA + 12, 'relocated'))

    def test_unmapped_insertion(self):
        for i in (2000, 2005):
            t = self.m.translate(text_addr(i))
            self.assertIsNone(t.eur)
            self.assertEqual(t.verify, 'unmapped')
        # Nothing maps into the EUR-only words.
        mapped = {self.m.map_raw(text_addr(i)) for i in range(TEXT_WORDS)}
        self.assertFalse(mapped & {text_addr(i) for i in range(1000, 1008)})
        self.assertEqual(self.m.translate(0x200000).segment, 'outside')

    def test_site_verification(self):
        w = self.f.words
        ok = self.m.check_words(text_addr(1100), [w[1100], w[1101]])
        self.assertEqual((ok.status, ok.translation.eur), ('verified', text_addr(1108)))
        usa_bl = self.f.usa.word(text_addr(500))
        reloc = self.m.check_words(text_addr(500), [usa_bl, w[501]])
        self.assertEqual(reloc.status, 'reloc')
        self.assertEqual(reloc.eur_words[0], self.f.eur.word(text_addr(500)))
        bad = self.m.check_words(text_addr(1100), [w[1100], w[1101] ^ 1])
        self.assertEqual(bad.status, 'usa-mismatch')
        read = self.m.check_read(text_addr(700), text_addr(1200))
        self.assertEqual(read.status, 'reloc')

    def test_bss_offset_mapping(self):
        self.assertTrue(self.m.bss_mapped)
        t = self.m.translate(self.f.usa_bss + 0x10)
        self.assertEqual((t.eur, t.segment, t.verify, t.confidence),
                         (self.f.usa_bss + 0x10, 'bss', 'verified', 'high'))
        far = self.m.translate(self.f.usa_bss + 0x800)
        self.assertEqual((far.eur, far.verify), (self.f.usa_bss + 0x800, 'unverified'))


if __name__ == '__main__':
    unittest.main()
