// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface: the pause maps' composed artwork. Ported from SariaUI's
// dungeon_parchment.h, world_map.h, world_map_clouds.h, world_map_assets.h,
// map_cutout.h, map_time_tint.h, map_top_fade.h, dungeon_floor_line.h,
// dungeon_sides.h, pause_shadow.h (MapEdges), pause_prompts.h
// (MapPromptCorner), pause_menu.h (FloorGrowthAnimation) and
// map_extension.h (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later).
//
// Host side only: the caller reads the guest's textures and quads and gives
// them here; nothing in this module touches guest memory. Colours are
// SariaUI's 0..255 RGBA floats. Composed textures are 1024x512 RGBA8 in the
// PICA's tiled order (SariaUI's packing r << 24 | g << 16 | b << 8 | a,
// rows flipped).

#include "oot3d_guest_ui_mesh.h"
#include "oot3d_saria_pause_layout.h"
#include "oot3d_saria_pause_shadow.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace Oot3dNativeGame::SariaMapArt {

using U32 = std::uint32_t;
using Color = std::array<float, 4>;
using Rect = SariaPauseShadow::Rect;

// map_extension.h: the map's region of its 512x256 atlas.
struct Crop {
  int Left = 0, Top = 0, Right = 320, Bottom = 240;
  bool operator==(const Crop &) const = default;
};
inline bool Valid(Crop c) {
  return c.Left >= 0 && c.Top >= 0 && c.Right <= 320 && c.Bottom <= 240 && c.Right - c.Left >= 100 &&
         c.Bottom - c.Top >= 100;
}
struct Point {
  float X = 0.0F, Y = 0.0F;
};

inline constexpr unsigned kWidth = 1024U, kHeight = 512U;
inline constexpr unsigned kMapWidth = 320U, kMapHeight = 240U;
// kWidth * kHeight words.
using Pixels = std::vector<U32>;

// ETC1A4 (PICA format 13) from a guest texture's little-endian words, as
// SariaUI's world_map.h Prepare: 8x8 tiles of four 4x4 blocks, each an alpha
// word then an ETC1 block. Texels outside `words` are transparent black.
Color Etc1a4Texel(std::span<const U32> words, unsigned textureWidth, unsigned x, unsigned y);
// Row-major width * height texels from (left, top).
std::vector<Color> DecodeEtc1a4(std::span<const U32> words, unsigned textureWidth, unsigned left, unsigned top,
                                unsigned width, unsigned height);

// dungeon_parchment.h.
inline float Mirror(float x, float size) {
  x = std::fmod(x, 2.0F * size);
  if (x < 0.0F) x += 2.0F * size;
  return x <= size ? x : 2.0F * size - x;
}
inline Color Sample(const std::vector<Color> &image, unsigned w, unsigned h, float x, float y) {
  x = std::clamp(x, 0.0F, float(w - 1U));
  y = std::clamp(y, 0.0F, float(h - 1U));
  const unsigned ix = unsigned(x), iy = unsigned(y), nx = std::min(ix + 1U, w - 1U), ny = std::min(iy + 1U, h - 1U);
  Color c{};
  for (unsigned k = 0; k < 4U; ++k)
    c[k] = std::lerp(std::lerp(image[iy * w + ix][k], image[iy * w + nx][k], x - float(ix)),
                     std::lerp(image[ny * w + ix][k], image[ny * w + nx][k], x - float(ix)), y - float(iy));
  return c;
}
// A bilinear tap's indices along one axis, shared by a whole row or column.
struct AxisSample {
  unsigned Lo = 0U, Hi = 0U;
  float Fraction = 0.0F;
  static AxisSample Make(float p, unsigned n) {
    p = std::clamp(p, 0.0F, float(n - 1U));
    const unsigned lo = unsigned(p);
    return {lo, std::min(lo + 1U, n - 1U), p - float(lo)};
  }
};
inline Color SamplePrepared(const std::vector<Color> &image, unsigned width, AxisSample x, AxisSample y) {
  Color c{};
  for (unsigned k = 0; k < 4U; ++k)
    c[k] = std::lerp(std::lerp(image[y.Lo * width + x.Lo][k], image[y.Lo * width + x.Hi][k], x.Fraction),
                     std::lerp(image[y.Hi * width + x.Lo][k], image[y.Hi * width + x.Hi][k], x.Fraction), y.Fraction);
  return c;
}
inline Rect Union(std::span<const Rect> pieces) {
  auto b = pieces[0];
  for (const auto &p : pieces) {
    b.Left = std::min(b.Left, p.Left), b.Top = std::min(b.Top, p.Top);
    b.Right = std::max(b.Right, p.Right), b.Bottom = std::max(b.Bottom, p.Bottom);
  }
  return b;
}
constexpr unsigned TiledOffset(unsigned x, unsigned y) {
  unsigned morton = 0U;
  for (unsigned bit = 0; bit < 3U; ++bit) morton |= ((x >> bit) & 1U) << (2U * bit) | ((y >> bit) & 1U) << (2U * bit + 1U);
  return ((y / 8U) * (kWidth / 8U) + x / 8U) * 64U + morton;
}
inline U32 Pack(const Color &c) {
  U32 pixel = 0U;
  for (unsigned k = 0; k < 4U; ++k) pixel |= U32(std::clamp(std::lround(c[k]), 0L, 255L)) << (24U - 8U * k);
  return pixel;
}

// The parchment (the dungeon atlas' 208x176 paper): its texels, a 25x25 box
// blur of them (the broad colour) and the interior grid lines it repeats
// between (Grid, texel coordinates).
struct Paper {
  unsigned Width = 0U, Height = 0U;
  std::vector<Color> Original, Soft;
  Rect Grid{};
  void Set(std::vector<Color> image, unsigned w, unsigned h);
};

// Overlapping parchment pieces blended over `blend` units at their edges,
// the fine texture mirrored about the first piece's grid, over `bounds`.
// Rows are split over `workers` threads (1: inline).
Pixels Compose(const Paper &paper, std::span<const Rect> pieces, float blend, Rect bounds, unsigned workers = 1U);

// dungeon_parchment.h Recipe: the dungeon map's paper (`raw`, page units
// before its pose) at the DungeonMap pose and each extra parchment's.
struct DungeonRecipe {
  DungeonRecipe(const SariaPause::Layout &layout, Rect raw);
  std::array<Rect, 4> Boxes{};
  unsigned Count = 0U;
  std::array<float, 17> Key{};
  Rect Bounds() const;
  Pixels Render(const Paper &paper, unsigned workers = 1U) const;
};

// world_map.h Pieces: each enabled stack's two papers, page units.
std::vector<Rect> WorldPieces(const SariaPause::Layout &layout);
// pause_menu.h MapBrightness.
inline float MapBrightness(float darkness) {
  return 1.0F - (std::isfinite(darkness) ? std::clamp(darkness, 0.0F, 1.0F) : 0.0F);
}
inline Color Over(Color foreground, Color background) {
  const float a = foreground[3] / 255.0F, b = background[3] / 255.0F * (1.0F - a), total = a + b;
  Color out{};
  if (total > 0.0F)
    for (unsigned c = 0; c < 3U; ++c) out[c] = (foreground[c] * a + background[c] * b) / total;
  out[3] = total * 255.0F;
  return out;
}

// map_time_tint.h At: the world map's RGB multiplier at the day clock.
std::array<float, 3> TimeTint(std::uint16_t time);
// map_top_fade.h Opacity: upper-screen units.
float TopFadeOpacity(float y, float top, const SariaPause::MapTopFade &fade);

// world_map.h LightingCache: the composed artwork before the time tint, the
// top fade's colour kept apart (added after the tint). Apply returns the
// texture by value (SariaUI: a shared_ptr); the caller keeps or shares it.
struct LightingCache {
  std::vector<Color> Base;
  std::array<std::array<float, 3>, kHeight> Additive{};
  void Reset() { Base.assign(std::size_t(kWidth) * kHeight, Color{}); }
  void Row(unsigned y, float shade, const std::array<float, 3> &color);
  void Store(unsigned x, unsigned y, Color color, float shade) {
    for (unsigned c = 0; c < 3U; ++c) color[c] *= 1.0F - shade;
    Base[y * kWidth + x] = color;
  }
  Pixels Apply(const std::array<float, 3> &tint) const;
};

// world_map_assets.h Outline: the retained map's polygon (map texels),
// feathered inward and its corners rounded.
struct Outline {
  std::vector<Point> Points;
  float Feather = 8.0F, Rounding = 8.0F;
};
// defaults/oot3d-world-map-outline.json.
const Outline &DefaultOutline();
// map_cutout.h Inside.
bool Inside(const std::vector<Point> &p, float x, float y);
// The polygon with tangent quadratic corners.
std::vector<Point> Boundary(const Outline &o);
// The feathered coverage at (x, y).
float Alpha(const std::vector<Point> &boundary, float feather, float x, float y);
// One scanline's crossings and the edges within feathering distance.
class OutlineRow {
  struct Edge {
    float X, DyFromStart, Dx, Dy, Length, Left, Right;
  };
  std::vector<float> mCrossings;
  std::vector<Edge> mNearby;
  float mFeather = 0.0F;

public:
  void Prepare(const std::vector<Point> &points, float width, float y);
  float At(float x) const;
};

// world_map.h Artwork: the world map over its parchment papers, page units.
struct WorldArtwork {
  WorldArtwork(const SariaPause::Layout &layout, std::vector<Rect> pieces, Rect map, Crop crop, bool reflected,
               std::array<float, 3> base);
  std::vector<float> Key;
  Rect Map, Bounds;
  Crop MapCrop;
  bool Reflected = false, ShadowEnabled = false;
  std::array<float, 3> MapBase{};
  std::vector<Rect> Pieces;
  float ShadowOpacity = 0.0F, ShadowWidth = 0.0F, Blend = 18.0F, Brightness = 1.0F, FadeTop = 0.0F;
  SariaPause::MapTopFade TopFade{};
  // `map320x240` the decoded map atlas region (0..320 x 0..240); `outline`
  // null when off. Rows are split over `workers` threads (1: inline).
  LightingCache Compose(const Paper &paper, const std::vector<Color> &map320x240, const Outline *outline,
                        unsigned workers = 1U) const;
};

// world_map_clouds.h: one cloud sprite, positions normalised 0..1 over the
// map rect, alpha already divided by the sprites' largest.
struct CloudQuad {
  std::array<float, 12> P{};
  std::array<float, 8> Uv{};
  std::array<float, 16> Rgba{};
};
LightingCache ComposeClouds(std::span<const CloudQuad> quads, const std::vector<Color> &atlas256x256, Crop crop,
                            bool reflected, float mapTop, float mapBottom, float fadeTop,
                            const SariaPause::MapTopFade &fade, float brightness, const Outline *outline,
                            unsigned workers = 1U);

// world_map_assets.cpp Load: the texture words of a menu_map_parts ctxb (one
// 512x256 ETC1A4 texture, laid out as the guest holds it), empty when the
// file is not one.
std::vector<U32> MapPartsWords(std::span<const std::uint8_t> ctxb);
// Whether two 512x256 ETC1A4 textures hold the same 8x8 tiles over `region`
// (texels): the ones a composition decodes, whatever the rest of the atlas
// (its labels) holds.
bool SameTiles(std::span<const U32> a, std::span<const U32> b, Crop region);
// The map in menu_map_parts01 (the world atlas) and the 208x176 parchment in
// menu_map_parts00 (world_map_assets.h ExtractPaper; the dungeon atlas).
inline constexpr Crop kWorldMapRegion{0, 0, 320, 240}, kPaperRegion{256, 0, 464, 176};

// world_map.h WarmRecipe / Warmer and world_map_assets.cpp Warmup: the art
// composed from the game's files before any map opens, for the native
// placements: the world map (plain, and mirrored for Master Quest) at the
// Map pose of its (0, 0)-(320, 240) quad on its whole crop, its colour the
// map brightness; the dungeon map's paper from quad 0's (56, 32)-(264, 208)
// on its kPaperRegion crop. A draw uses them when its key is the same and
// the guest's textures hold the files' tiles.
struct WarmArt {
  std::vector<U32> Parts, Map; // menu_map_parts00 and 01
  bool Outline = false;
  std::array<std::vector<float>, 2> WorldKeys; // WorldArtwork::Key, plain and mirrored
  std::array<std::shared_ptr<const LightingCache>, 2> World;
  std::vector<float> DungeonKey; // DungeonRecipe::Key, then the crop
  std::shared_ptr<const Pixels> Dungeon;
};
// The world (when the Map pose is valid) and the dungeon paper (when an
// extra parchment is on); `parts`/`map` from MapPartsWords. Slow: a worker's.
WarmArt MakeWarmArt(const SariaPause::Layout &layout, std::vector<U32> parts, std::vector<U32> map);
// The dungeon composition's key: the recipe's, then the paper's crop.
std::vector<float> DungeonKey(const DungeonRecipe &recipe, Crop crop);

// Geometry in upper-screen units as SariaUI builds it.
GuestUi::QuadGeometry<33> TopFadeGeometry(const SariaPause::MapTopFade &fade, Rect paper, float alpha);
GuestUi::QuadGeometry<33> FloorLineGeometry(const SariaPause::Layout &layout, float alpha, unsigned floorRows);
GuestUi::QuadGeometry<4> DungeonBlocksGeometry(const SariaPause::Layout &layout, const std::array<Rect, 2> &backgrounds,
                                               float alpha);
GuestUi::QuadGeometry<1> DungeonTopShadowGeometry(const SariaPause::Layout &layout, Rect paper, float alpha);
GuestUi::QuadGeometry<6> DungeonEdgeShadowGeometry(const SariaPause::Layout &layout, std::optional<Rect> paper,
                                                   float mapAlpha, const std::array<std::optional<Rect>, 2> &stones,
                                                   const std::array<float, 2> &stoneAlpha);
GuestUi::QuadGeometry<144> PromptCornerGeometry(const SariaPause::PromptCorner &corner, float screenWidth);

// map_top_fade.h / pause_prompts.h: white; dungeon_floor_line.h: black.
inline constexpr std::array<U32, 64> kWhite8x8 = [] {
  std::array<U32, 64> p{};
  p.fill(0xFFFFFFFFU);
  return p;
}();
inline constexpr std::array<U32, 64> kBlack8x8 = [] {
  std::array<U32, 64> p{};
  p.fill(0x000000FFU);
  return p;
}();

// The maps' shadows (SariaPauseShadow::Add quads) as solid black bands with
// the panel texture's quadratic falloff in their vertex alphas: each quad cut
// in kShadowBands along the axis its U runs on. The 64x8 shadow texture,
// verified byte for byte in guest memory, drew as white and teal stripes in
// the dungeon page's blocks and top shadow on the console (smaps.3x); the
// solid 8x8 texture the top fade and floor line use draws right there.
inline constexpr unsigned kShadowBands = 16U;
// The texture's alpha (0..1) at `u` (oot3d_saria_pause_shadow.h kTexture).
inline float ShadowFalloff(float u) {
  const float x = std::clamp(u * 64.0F - 0.5F, 0.0F, 63.0F);
  return (63.0F - x) * (63.0F - x) / 3969.0F;
}
template <unsigned N> GuestUi::QuadGeometry<N * kShadowBands> SolidShadow(const GuestUi::QuadGeometry<N> &g) {
  GuestUi::QuadGeometry<N * kShadowBands> out;
  // Add's vertices: (left, bottom), (left, top), (right, bottom), (right,
  // top); s runs left to right, r bottom to top.
  const auto at = [](const float *a, unsigned stride, unsigned c, float s, float r) {
    return std::lerp(std::lerp(a[c], a[stride + c], r), std::lerp(a[2U * stride + c], a[3U * stride + c], r), s);
  };
  for (unsigned q = 0; q < g.Count; ++q) {
    const float *p = g.Positions.data() + q * 12U, *uv = g.Uvs.data() + q * 8U, *c = g.Colors.data() + q * 16U;
    const bool vertical = uv[0] != uv[2];
    for (unsigned b = 0; b < kShadowBands; ++b) {
      const float t0 = float(b) / float(kShadowBands), t1 = float(b + 1U) / float(kShadowBands);
      const std::array<std::array<float, 2>, 4> corners =
          vertical ? std::array<std::array<float, 2>, 4>{{{0.0F, t0}, {0.0F, t1}, {1.0F, t0}, {1.0F, t1}}}
                   : std::array<std::array<float, 2>, 4>{{{t0, 0.0F}, {t0, 1.0F}, {t1, 0.0F}, {t1, 1.0F}}};
      const unsigned d = out.Count++;
      for (unsigned v = 0; v < 4U; ++v) {
        const float s = corners[v][0], r = corners[v][1];
        for (unsigned k = 0; k < 3U; ++k) out.Positions[d * 12U + v * 3U + k] = at(p, 3U, k, s, r);
        out.Uvs[d * 8U + v * 2U] = out.Uvs[d * 8U + v * 2U + 1U] = 0.5F;
        for (unsigned k = 0; k < 3U; ++k) out.Colors[d * 16U + v * 4U + k] = 1.0F;
        out.Colors[d * 16U + v * 4U + 3U] = at(c, 4U, 3U, s, r) * ShadowFalloff(at(uv, 2U, 0U, s, r));
      }
    }
  }
  return out;
}

// pause_menu.h FloorGrowthAnimation: five floor rows, then boss key,
// compass and map. `seconds` the time since the last update; a negative
// step (SariaUI: the clock going back) resets.
struct FloorGrowthAnimation {
  std::array<float, 8> Progress{};
  bool Started = false;
  void Update(float seconds, bool active, bool closing, unsigned selected, unsigned rows,
              const SariaPause::FloorGrowth &settings);
  float ScaleFor(unsigned row, const SariaPause::FloorGrowth &settings) const;
};

} // namespace Oot3dNativeGame::SariaMapArt
