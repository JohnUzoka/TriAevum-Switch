from __future__ import annotations

import unittest

import apply_guest_overrides as overrides
from whole_aot_cpp import GIANT_COLD_ATTRIBUTE


SHARD = """#include "oot3d_whole_aot_generated_internal.h"
#include "oot3d_native_a32_memory.h"

#include <atomic>

namespace Oot3dNativeGame::GeneratedWholeAot {
{attribute}Oot3dWholeAotFlow Execute_Giant_00002000(
    Oot3dWholeAotFrame& frame, Oot3dWholeAotContext& context,
    Oot3dAotArchitecturalState& state,
    uint32_t entryPc) {
    switch (entryPc) {
    }
block_00002000:
    {
    }
block_00002010:
    {
    }
block_00002020:
    {
    }
}
} // namespace Oot3dNativeGame::GeneratedWholeAot
"""


def audio_shard(function: int, blocks: tuple[int, ...], charged: set[int],
                promoted: bool = False) -> str:
    lines = [
        '#include "oot3d_whole_aot_generated_internal.h"', "",
        f"Oot3dWholeAotFlow Execute_Audio_{function:08X}(",
        "    Oot3dWholeAotFrame& frame, Oot3dWholeAotContext& context,",
        "    Oot3dAotArchitecturalState& state,",
        "    uint32_t entryPc) {",
        # An uncharged sparse resume is charged by the dispatch, not its body.
        "    if (!Oot3dAotConsumeBlock(context)) return Oot3dAotBlockLimit(context, entryPc);",
    ]
    for pc in blocks:
        lines += [f"block_{pc:08X}:", "    {"]
        if pc in charged:
            barrier = ("blocksRemaining == 0U" if promoted else
                       f"!Oot3dAotEnterBlock(context, frame, state, 0x{pc:08X}U)")
            lines += [f"        if ({barrier}) {{", "            return {};", "        }"]
        lines += ["        return Oot3dAotReturned(0U);", "    }"]
    return "\n".join([*lines, "}", ""])


class ApplyGuestOverridesTests(unittest.TestCase):
    def setUp(self) -> None:
        self.saved = (dict(overrides.BLOCK_OVERRIDES), set(overrides.INLINE_OVERRIDES),
                      dict(overrides.BUDGET_OVERRIDES))

    def tearDown(self) -> None:
        overrides.BLOCK_OVERRIDES.clear()
        overrides.BLOCK_OVERRIDES.update(self.saved[0])
        overrides.INLINE_OVERRIDES.clear()
        overrides.INLINE_OVERRIDES.update(self.saved[1])
        overrides.BUDGET_OVERRIDES.clear()
        overrides.BUDGET_OVERRIDES.update(self.saved[2])

    def test_finds_giant_cold_functions(self) -> None:
        # A generation without a hot list (the PGO=generate build) marks giant
        # functions cold on their signature line: their overrides must still
        # be wired in.
        overrides.BLOCK_OVERRIDES[0x2010] = (0x2000, (0x2020,))
        overrides.INLINE_OVERRIDES.update({0x2010, 0x2000})
        for attribute in ("", GIANT_COLD_ATTRIBUTE):
            for entry, marker in ((0x2010, "block_00002010: /*guest-override-inline*/"),
                                  (0x2000, "GuestOverrides::Override_00002000(")):
                with self.subTest(attribute=bool(attribute), entry=entry):
                    text, patched = overrides.patch_text(
                        SHARD.replace("{attribute}", attribute), [entry])
                    self.assertEqual(patched, [entry])
                    self.assertIn(marker, text)
                    self.assertEqual(len(text.split("\n")), len(SHARD.split("\n")))

    def test_audio_continuations_coexist_with_function_overrides(self) -> None:
        manifest = {item["entry"]: item for item in overrides.load_manifest(overrides.DEFAULT_MANIFEST)}
        for loop, function, tail in ((0x004A0298, 0x004A022C, 0x004A0304),
                                     (0x004A03A0, 0x004A0338, 0x004A050C)):
            blocks = overrides.BUDGET_OVERRIDES[function]
            self.assertEqual(overrides.BUDGET_OVERRIDES[loop], blocks)
            self.assertEqual(manifest[loop]["function"], function)
            self.assertEqual(manifest[loop]["resume"], [loop, tail])
            for charged, promoted in ((set(blocks), False), ({function, loop}, False),
                                      (set(blocks), True)):
                with self.subTest(loop=hex(loop), charged=charged, promoted=promoted):
                    source = audio_shard(function, blocks, charged, promoted)
                    mask = sum(1 << bit for bit, pc in enumerate(blocks) if pc in charged)
                    entries = [function, loop]
                    patched, located = overrides.patch_text(source, entries)
                    self.assertEqual(located, sorted(entries))
                    self.assertIn(f"GuestOverrides::Override_{function:08X}(", patched)
                    self.assertIn(f"GuestOverrides::Override_{loop:08X}(", patched)
                    self.assertIn(f"nativeFlow, 0x{mask:08X}U)", patched)
                    self.assertIn(f"resumePc, 0x{mask:08X}U)", patched)
                    self.assertIn(f"goto block_{loop:08X};", patched)
                    self.assertIn(f"goto block_{tail:08X};", patched)
                    self.assertEqual(overrides.patch_text(patched, entries)[0], patched)
                    self.assertEqual("\n".join(overrides.strip(patched.split("\n"))), source)

    def test_audio_budget_rejects_missing_entry_barrier(self) -> None:
        overrides.load_manifest(overrides.DEFAULT_MANIFEST)
        function = 0x004A022C
        blocks = overrides.BUDGET_OVERRIDES[function]
        with self.assertRaisesRegex(ValueError, "no entry budget barrier"):
            overrides.patch_text(audio_shard(function, blocks, {0x004A0298}), [function])


if __name__ == "__main__":
    unittest.main()
