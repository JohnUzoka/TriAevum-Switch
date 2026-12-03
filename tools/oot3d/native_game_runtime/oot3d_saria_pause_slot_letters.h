// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_pause.h): the Items page's slot bar names
// items I and II as the HUD does (SWITCH_PORT.md "Labels R/L"): R and L, the
// Switch shoulders the items are on, or ZR and ZL after Controls > "Swap
// shoulders / triggers" moved the game's ZR / ZL there (the HUD's
// SetTopScreenSwappedItemLabels test, SariaSwappedSlots).
//
// The bar's letters are not page art: native PauseItemsPage_Init
// (0x0046B554) builds a type-8 quad group (0x002F2448, r1 8, r2 4; its table
// 0x004D2630) at Items + 0x30 with menu_cursor00's letter cells:
//   quad 0 X  at (270, 67)  11x11 from (67, 51)
//   quad 1 Y  at (260, 119) 11x11 from (83, 51)
//   quad 2 I  at (270, 8)   13x13 from (66, 34)
//   quad 3 II at (270, 192) 13x13 from (82, 34)
// (page units at rest, its position (0, 0)); the Items draw draws it
// (0x00434CEC). CopyPositions moves it with the slot art (Slots,
// SlotPoint). While the HUD's art is there (the TopScreen pack's
// custom_ui01) and the player's controller has R and L (not a sideways
// Joy-Con, whose HUD has no R/L either), quads 2 and 3 are collapsed in
// their upload and this mesh draws custom_ui01's R of ZR and L of ZL (the
// HUD's cells, BuildTopScreenTouchLabelsGeometry; the whole ZR / ZL after
// the swap) where they were, after the Items draw (0x0041EE78), each glyph
// as tall as the I or II glyph it replaces (13 rows of its 13), centred on
// it, with its vertex colours. The texture is cut at start from the
// player's TopScreen HD UI atlas (config/topscreen_ui_atlas_hd.png, 3x: the
// HUD's own R and L), else from its custom_ui01 (1x; nothing bundled). The
// mesh's texture is the game's to sample, so no texture pack image can
// stand in for it: cut from custom_ui01 alone, the R and L were 9 texel
// rows on a 31-pixel glyph at 720p.

#include "oot3d_guest_ui_mesh.h"
#include "oot3d_saria_map_art.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace Oot3dNativeGame::SariaSlotLetters {

using U32 = std::uint32_t;

// custom_ui01: 512x256 ETC1A4 (PICA format 13).
inline constexpr unsigned kAtlasWidth = 512U, kAtlasHeight = 256U, kAtlasFormat = 13U;
inline constexpr std::size_t kAtlasWords = std::size_t(kAtlasWidth) * kAtlasHeight / 4U;
// The mesh's texture: 256x128 RGBA8 holding custom_ui01's ZR and ZL cells
// at the art's scale (1: custom_ui01 itself, up to kMaxScale: an HD atlas).
inline constexpr unsigned kWidth = 256U, kHeight = 128U, kMaxScale = 4U;
using Geometry = GuestUi::QuadGeometry<2>;
using Mesh = GuestUi::Mesh<Geometry, kWidth, kHeight>;
// The texture's words (empty: none) and its art's scale over custom_ui01.
struct Art {
  std::vector<U32> Words;
  unsigned Scale = 0U;
};

// A cell of custom_ui01 in its texels (top-down), as the HUD's labels.
struct Cell {
  float X = 0.0F, Y = 0.0F, Width = 0.0F, Height = 0.0F;
};
// BuildTopScreenTouchLabelsGeometry's: the R of ZR (rect 15 from x +7.625)
// and the L of ZL (rect 14 from x +8); after the swap the whole ZR and ZL.
inline constexpr Cell kR{54.625F, 231.0F, 7.75F, 16.0F}, kL{253.0F, 227.0F, 6.375F, 16.0F};
inline constexpr Cell kZr{47.0F, 231.0F, 16.0F, 16.0F}, kZl{245.0F, 227.0F, 16.0F, 16.0F};
// The glyphs' rows in each 16-row cell, measured on custom_ui01 (R and ZR
// 235..243, L and ZL 231..239): 4 rows down, 9 rows high.
inline constexpr float kGlyphTop = 4.0F, kGlyphRows = 9.0F;

// The texture holds a 24x24 window of custom_ui01 about each cell (4 texels
// of its neighbours around, so the bilinear taps at a cell's edges read what
// the HUD's do), at the art's scale: the ZR cell's at (0, 0), the ZL cell's
// at (32, 0) times the scale.
struct Window {
  unsigned AtlasX = 0U, AtlasY = 0U, X = 0U;
};
inline constexpr unsigned kWindowSize = 24U;
inline constexpr std::array<Window, 2> kWindows{{{43U, 227U, 0U}, {241U, 223U, 32U}}};
static_assert((kWindows[1].X + kWindowSize) * kMaxScale <= kWidth && kWindowSize * kMaxScale <= kHeight);

// Slot `slot` (0 item I, 1 item II): its cell and its place in the texture
// of art `scale` times custom_ui01's size.
constexpr Cell AtlasCell(unsigned slot, bool swapped) noexcept {
  return slot == 0U ? (swapped ? kZr : kR) : (swapped ? kZl : kL);
}
constexpr Cell TextureCell(unsigned slot, bool swapped, unsigned scale) noexcept {
  const Cell c = AtlasCell(slot, swapped);
  const Window &w = kWindows[slot == 0U ? 0U : 1U];
  const float s = float(scale);
  return {(float(w.X) + c.X - float(w.AtlasX)) * s, (c.Y - float(w.AtlasY)) * s, c.Width * s, c.Height * s};
}

// PICA's tiled order for the texture's width; row 0 is the top (v = 1).
constexpr unsigned TiledOffset(unsigned x, unsigned y) noexcept {
  unsigned morton = 0U;
  for (unsigned bit = 0; bit < 3U; ++bit) morton |= ((x >> bit) & 1U) << (2U * bit) | ((y >> bit) & 1U) << (2U * bit + 1U);
  return ((y / 8U) * (kWidth / 8U) + x / 8U) * 64U + morton;
}

// The windows at `scale`, each texel (x, y) of the art (top-down) from
// `texel` (SariaMapArt::Color).
template <typename Texel> Art CutWindows(unsigned scale, Texel texel) {
  Art art{std::vector<U32>(std::size_t(kWidth) * kHeight, 0U), scale};
  const unsigned size = kWindowSize * scale;
  for (const auto &w : kWindows)
    for (unsigned y = 0; y < size; ++y)
      for (unsigned x = 0; x < size; ++x)
        art.Words[TiledOffset(w.X * scale + x, y)] = SariaMapArt::Pack(texel(w.AtlasX * scale + x, w.AtlasY * scale + y));
  return art;
}

// The texture (RGBA8 packed as SariaMapArt::Pack) from custom_ui01's ETC1A4
// words; none when `atlas` is not that texture's size.
inline Art MakeTexture(std::span<const U32> atlas) {
  if (atlas.size() != kAtlasWords) return {};
  return CutWindows(1U, [&](unsigned x, unsigned y) { return SariaMapArt::Etc1a4Texel(atlas, kAtlasWidth, x, y); });
}
// The same from a texture pack's custom_ui01 (its PICA format, size and
// payload bytes); none for any other texture.
inline Art MakeTexture(unsigned format, unsigned width, unsigned height, std::span<const std::uint8_t> payload) {
  if (format != kAtlasFormat || width != kAtlasWidth || height != kAtlasHeight || payload.size() != kAtlasWords * 4U)
    return {};
  std::vector<U32> words(kAtlasWords);
  for (std::size_t i = 0; i < words.size(); ++i)
    words[i] = U32(payload[4U * i]) | U32(payload[4U * i + 1U]) << 8 | U32(payload[4U * i + 2U]) << 16 |
               U32(payload[4U * i + 3U]) << 24;
  return MakeTexture(words);
}
// The same from TopScreen's HD UI atlas (top-down RGBA8, a whole multiple
// of custom_ui01's size up to kMaxScale; none otherwise): the art the HUD's
// R and L are drawn from.
inline Art MakeHdTexture(std::span<const std::uint8_t> rgba8, unsigned width, unsigned height) {
  const unsigned scale = width / kAtlasWidth;
  if (scale == 0U || scale > kMaxScale || width != kAtlasWidth * scale || height != kAtlasHeight * scale ||
      rgba8.size() != std::size_t(width) * height * 4U)
    return {};
  return CutWindows(scale, [&](unsigned x, unsigned y) {
    const auto *p = rgba8.data() + (std::size_t(y) * width + x) * 4U;
    return SariaMapArt::Color{float(p[0]), float(p[1]), float(p[2]), float(p[3])};
  });
}

// Items I and II's letters as drawn this frame: their quads (page units, as
// uploaded, through the group model's matrix) and vertex colours; `Found`
// bit i: quad 2 + i is ours to replace.
struct Letters {
  std::array<std::array<float, 12>, 2> Quads{};
  std::array<std::array<float, 16>, 2> Colors{};
  unsigned Found = 0U;
};

// The R / L (or ZR / ZL) over `letters`: the glyph's rows on its quad's
// height, centred on the quad; UVs in a texture of art `scale`.
inline Geometry MakeGeometry(const Letters &letters, const std::array<bool, 2> &swapped, unsigned scale) {
  Geometry g;
  for (unsigned i = 0; i < 2U; ++i) {
    if ((letters.Found & (1U << i)) == 0U) continue;
    const auto &v = letters.Quads[i];
    float left = v[0], right = v[0], top = v[1], bottom = v[1];
    for (unsigned k = 3; k < 12U; k += 3U) {
      left = std::min(left, v[k]), right = std::max(right, v[k]);
      top = std::min(top, v[k + 1U]), bottom = std::max(bottom, v[k + 1U]);
    }
    if (!std::isfinite(left) || !std::isfinite(right) || !std::isfinite(top) || !std::isfinite(bottom) ||
        right <= left || bottom <= top)
      continue;
    const Cell c = AtlasCell(i, swapped[i]), t = TextureCell(i, swapped[i], scale);
    const float rows = (bottom - top) / kGlyphRows;
    const float width = c.Width * rows, x = (left + right - width) * 0.5F, y = top - kGlyphTop * rows;
    const unsigned at = g.Count;
    g.Add(x, y, width, c.Height * rows, t.X / float(kWidth), 1.0F - t.Y / float(kHeight),
          (t.X + t.Width) / float(kWidth), 1.0F - (t.Y + t.Height) / float(kHeight));
    std::copy(letters.Colors[i].begin(), letters.Colors[i].end(), g.Colors.begin() + at * 16U);
  }
  return g;
}

} // namespace Oot3dNativeGame::SariaSlotLetters
