// SPDX-License-Identifier: GPL-2.0-or-later
#include "oot3d_saria_hud_textures.h"

#include "oot3d_host_stall_scope.h"

#include "oot3d_saria_number_glyphs_data.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <charconv>
#include <cmath>
#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <span>
#include <utility>
#include <vector>

namespace Oot3dNativeGame::SariaHudTextures {
namespace {

using oot3d::ui::UiRect;
using oot3d::ui::UiTexturePixels;

constexpr std::string_view kSprite = "saria/sprite/";
constexpr std::string_view kDigits = "saria/digits/";
constexpr std::string_view kMeter = "saria/meter/";
constexpr std::string_view kOval = "saria/oval/";

// Fixed-point fields of the semantic names.
constexpr float kUvQuantum = 65536.0F;
constexpr float kUnitQuantum = 1024.0F;

long Fixed(float value, float quantum) { return std::lround(value * quantum); }

void AppendField(std::string &out, long value) {
  out += std::to_string(value);
  out += '/';
}

// Splits "a/b/c|base" into numbers and the base semantic.
bool ParseFields(std::string_view text, std::span<long> fields, std::string_view *base) {
  const auto bar = text.find('|');
  if (base != nullptr) *base = bar == std::string_view::npos ? std::string_view{} : text.substr(bar + 1);
  text = text.substr(0, bar);
  for (auto &field : fields) {
    const auto slash = text.find('/');
    const auto part = text.substr(0, slash);
    const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), field);
    if (error != std::errc{} || end != part.data() + part.size()) return false;
    text.remove_prefix(slash == std::string_view::npos ? text.size() : slash + 1);
  }
  return true;
}

void Transparent(UiTexturePixels &out) {
  out = {};
  out.width = 1U;
  out.height = 1U;
  out.rgba8.assign(4U, 0U);
}

struct Rgba {
  float R = 0.0F, G = 0.0F, B = 0.0F, A = 0.0F;
};

// Bilinear sample (texel centres at +0.5) clamped into [x0,x1)x[y0,y1);
// outside it, nothing (heart_contour.h hudTexel).
struct Sampler {
  std::span<const std::uint8_t> Data;
  int Width = 0, Height = 0;
  float X0 = 0.0F, Y0 = 0.0F, X1 = 0.0F, Y1 = 0.0F;
  Rgba Texel(int x, int y) const {
    x = std::clamp(x, 0, Width - 1);
    y = std::clamp(y, 0, Height - 1);
    const auto *p = Data.data() + (static_cast<std::size_t>(y) * Width + x) * 4U;
    return {p[0] / 255.0F, p[1] / 255.0F, p[2] / 255.0F, p[3] / 255.0F};
  }
  Rgba Sample(float x, float y) const {
    if (x < X0 || y < Y0 || x > X1 || y > Y1) return {};
    const float sx = std::clamp(x, X0 + 0.5F, X1 - 0.5F) - 0.5F;
    const float sy = std::clamp(y, Y0 + 0.5F, Y1 - 0.5F) - 0.5F;
    const int ix = static_cast<int>(std::floor(sx)), iy = static_cast<int>(std::floor(sy));
    const float fx = sx - ix, fy = sy - iy;
    const auto a = Texel(ix, iy), b = Texel(ix + 1, iy), c = Texel(ix, iy + 1), d = Texel(ix + 1, iy + 1);
    const auto mix = [&](float pa, float pb, float pc, float pd) {
      return std::lerp(std::lerp(pa, pb, fx), std::lerp(pc, pd, fx), fy);
    };
    return {mix(a.R, b.R, c.R, d.R), mix(a.G, b.G, c.G, d.G), mix(a.B, b.B, c.B, d.B), mix(a.A, b.A, c.A, d.A)};
  }
};

std::uint8_t Byte(float value) { return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F)); }

// glsl_fs_shader_gen.cpp tintHeart: the red pigment replaced, highlights kept.
std::array<float, 3> TintHeart(std::array<float, 3> heart, const std::array<float, 3> &pigment, float brightness) {
  const float red = std::max(heart[0] - std::max(heart[1], heart[2]), 0.0F);
  constexpr std::array<float, 3> native{1.0F, 0.0F, 0.0F};
  float peak = 0.0F;
  for (unsigned c = 0; c < 3U; ++c) {
    heart[c] = (heart[c] + red * (pigment[c] - native[c])) * brightness;
    peak = std::max(peak, heart[c]);
  }
  const float highlight = 0.5F * std::max(peak - 1.0F, 0.0F);
  for (auto &c : heart) c = std::clamp(c + highlight, 0.0F, 1.0F);
  return heart;
}

// heartContourAlpha: eight directions, one ring (three when soft).
float ContourAlpha(const Sampler &s, float x, float y, const SariaHud::Contour &layer, float texelsX, float texelsY) {
  const float opacity = layer.Enabled ? layer.Opacity : 0.0F;
  if (opacity <= 0.0F) return 0.0F;
  constexpr float d = 0.70710678F;
  constexpr std::array<std::array<float, 2>, 8> directions{
      {{1, 0}, {d, d}, {0, 1}, {-d, d}, {-1, 0}, {-d, -d}, {0, -1}, {d, -d}}};
  float uncovered = 1.0F;
  const int rings = layer.Softness > 0.0F ? 3 : 1;
  for (int ring = 0; ring < rings; ++ring) {
    const float radius = 1.0F - layer.Softness * static_cast<float>(ring) / 3.0F;
    const float weight = ring == 0 ? 1.0F - 0.85F * layer.Softness : (ring == 1 ? 0.30F : 0.55F) * layer.Softness;
    for (const auto &direction : directions) {
      const float ox = (layer.X + direction[0] * radius * layer.Width) * texelsX;
      const float oy = (layer.Y + direction[1] * radius * layer.Height) * texelsY;
      uncovered *= 1.0F - opacity * weight * s.Sample(x - ox, y - oy).A;
    }
  }
  return 1.0F - uncovered;
}

float LayerExtent(const SariaHud::Contour &layer, bool vertical) {
  if (!layer.Enabled || layer.Opacity <= 0.0F) return 0.0F;
  return vertical ? std::abs(layer.Y) + layer.Height : std::abs(layer.X) + layer.Width;
}

// The layers of a sprite kind: shadow first, then the rim.
struct SpriteLayers {
  const SariaHud::Contour *Shadow = nullptr, *Rim = nullptr;
  bool Tint = false;
};
SpriteLayers LayersOf(SpriteKind kind, const SariaHud::Style &style) {
  switch (kind) {
  case SpriteKind::Heart: return {&style.HeartShadow, &style.HeartOutline, true};
  case SpriteKind::DefenseHeart:
    return {&style.HeartShadow, style.HeartDefense.Enabled ? &style.HeartDefense : &style.HeartOutline, true};
  case SpriteKind::RupeeGem: return {nullptr, &style.RupeeContour, false};
  }
  return {};
}

// One native atlas texel of margin beyond the contours.
constexpr float kSpriteMarginUv = 1.0F / 512.0F;

// Glyph runs to a 64x64 alpha cell.
bool DecodeGlyph(char code, bool bold, std::array<std::uint8_t, 4096> &glyph, unsigned *left, unsigned *width) {
  using namespace SariaNumberGlyphData;
  const auto decode = [&](std::span<const Record> records, std::span<const std::uint8_t> runs) {
    const auto it = std::find_if(records.begin(), records.end(), [&](const Record &r) { return r.Code == code; });
    if (it == records.end() || it->Size % 2U || it->Offset + it->Size > runs.size()) return false;
    std::size_t n = 0U;
    for (std::size_t p = it->Offset; p < it->Offset + it->Size; p += 2U) {
      const unsigned count = runs[p];
      if (count == 0U || n + count > glyph.size()) return false;
      std::fill_n(glyph.begin() + static_cast<std::ptrdiff_t>(n), count, runs[p + 1U]);
      n += count;
    }
    if (left != nullptr) *left = it->Left;
    if (width != nullptr) *width = it->Width;
    return n == glyph.size();
  };
  return bold ? decode(kBoldRecords, kBoldRuns) : decode(kThinRecords, kThinRuns);
}

float Smoothstep(float edge0, float edge1, float x) {
  const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

// glsl_fs_shader_gen.cpp roundedBoxDistance.
float BoxDistance(float x, float y, float halfWidth, float halfHeight, float radius) {
  const float qx = std::abs(x) - halfWidth + radius, qy = std::abs(y) - halfHeight + radius;
  return std::hypot(std::max(qx, 0.0F), std::max(qy, 0.0F)) + std::min(std::max(qx, qy), 0.0F) - radius;
}

} // namespace

// --- HD numbers ----------------------------------------------------------

NumberLook LookOf(NumberVariant variant, const SariaHud::Style &style) {
  switch (variant) {
  case NumberVariant::Rupees: return {style.HdBold, true, style.OutlineHdRupees()};
  case NumberVariant::Timer: return {style.HdBold, false, style.OutlineHdTimer()};
  case NumberVariant::Ammo: return {true, true, false};
  case NumberVariant::Skulltula: return {true, true, style.OutlineHdSkulltula()};
  case NumberVariant::Score: return {style.HdBold, true, false};
  }
  return {};
}

std::optional<NumberCell> FindNumberCell(float x, float y, float width, float height) {
  for (unsigned row = 0; row < kNumberRowY.size(); ++row) {
    if (std::abs(y - static_cast<float>(kNumberRowY[row])) > 0.5F ||
        std::abs(height - static_cast<float>(kNumberRowHeight[row])) > 1.5F)
      continue;
    const bool bank = x >= 127.5F;
    const float local = bank ? x - 128.0F : x;
    const long glyph = std::lround(local / 12.0F);
    if (glyph < 0 || glyph > 10 || std::abs(local - static_cast<float>(glyph) * 12.0F) > 0.5F) return std::nullopt;
    const float expected = glyph == 10 ? 8.0F : 12.0F;
    if (width < expected - 2.5F || width > expected + 0.5F) return std::nullopt;
    return NumberCell{row, static_cast<unsigned>(glyph) + (bank ? 11U : 0U)};
  }
  return std::nullopt;
}

UiRect HdNumberCellUv(const NumberCell &cell) {
  const float width = (cell.Cell % 11U == 10U ? 8.0F : 12.0F) + 2.0F * kNumberPad;
  return {static_cast<float>(cell.Cell * kNumberCellWidth) / kNumberHdWidth,
          static_cast<float>(NumberRowTop(cell.Row)) / kNumberHdHeight, width / kNumberHdWidth,
          static_cast<float>(kNumberRowHeight[cell.Row] + 2U * kNumberPad) / kNumberHdHeight};
}

bool BuildNumberAtlas(const UiTexturePixels &base, const NumberLook &look, const SariaHud::Style &style,
                      UiTexturePixels &out) {
  const auto data = base.Data();
  if (base.width < kNumberAtlasWidth || base.width % kNumberAtlasWidth != 0U ||
      base.height * 2U != base.width || data.size() < std::size_t(base.width) * base.height * 4U)
    return false;
  const unsigned k = base.width / kNumberAtlasWidth;
  // The native texel at (x, y): the centre of its k x k block.
  const auto native = [&](unsigned x, unsigned y) {
    const auto *p = data.data() + ((std::size_t(y) * k + k / 2U) * base.width + x * k + k / 2U) * 4U;
    return std::array<unsigned, 4>{p[0], p[1], p[2], p[3]};
  };
  std::array<std::array<std::uint8_t, 4096>, 11> glyphs{};
  int gx0 = 64, gy0 = 64, gx1 = 0, gy1 = 0;
  for (unsigned d = 0; d < 11U; ++d) {
    if (!DecodeGlyph(d == 10U ? ':' : static_cast<char>('0' + d), look.Bold, glyphs[d], nullptr, nullptr))
      return false;
    for (int y = 0; y < 64; ++y)
      for (int x = 0; x < 64; ++x)
        if (d < 10U && glyphs[d][y * 64 + x]) {
          gx0 = std::min(gx0, x), gy0 = std::min(gy0, y);
          gx1 = std::max(gx1, x + 1), gy1 = std::max(gy1, y + 1);
        }
  }
  if (gx1 <= gx0 || gy1 <= gy0) return false;
  constexpr unsigned S = kNumberScale;
  const unsigned W = kNumberHdWidth * S, H = kNumberHdHeight * S;
  out = {};
  out.width = static_cast<std::uint16_t>(W);
  out.height = static_cast<std::uint16_t>(H);
  out.rgba8.assign(std::size_t(W) * H * 4U, 0U);
  const auto &shadow = style.Shadow;
  const bool shadowed = look.Shadow && shadow.Enabled && shadow.Strength > 0.0F && std::isfinite(shadow.X) &&
                        std::isfinite(shadow.Y) && std::abs(shadow.X) <= 3.0F && std::abs(shadow.Y) <= 3.0F &&
                        shadow.Blur >= 0.0F && shadow.Blur <= 2.0F;
  const bool outlined = look.Outline && style.Outline.Enabled;
  const float thickness = std::clamp(style.Outline.Thickness, 0.25F, 3.0F);
  for (unsigned row = 0; row < kNumberRowY.size(); ++row) {
    int x0 = 12, y0 = static_cast<int>(kNumberRowHeight[row]), x1 = 0, y1 = 0;
    std::array<unsigned, 3> color{}, red{};
    for (unsigned d = 0; d < 10U; ++d)
      for (unsigned y = 0; y < kNumberRowHeight[row]; ++y)
        for (unsigned x = 0; x < 12U; ++x) {
          const auto p = native(d * 12U + x, kNumberRowY[row] + y);
          if (p[3] < 128U || std::max({p[0], p[1], p[2]}) < 128U) continue;
          x0 = std::min(x0, static_cast<int>(x)), x1 = std::max(x1, static_cast<int>(x) + 1);
          y0 = std::min(y0, static_cast<int>(y)), y1 = std::max(y1, static_cast<int>(y) + 1);
          for (unsigned c = 0; c < 3U; ++c) color[c] = std::max(color[c], p[c]);
        }
    if (x1 <= x0 || y1 <= y0) continue; // An empty row stays empty.
    bool bank = false;
    for (unsigned y = 0; y < kNumberRowHeight[row]; ++y)
      for (unsigned x = 128U; x < 248U; ++x) {
        const auto p = native(x, kNumberRowY[row] + y);
        if (p[3] < 128U) continue;
        bank = true;
        for (unsigned c = 0; c < 3U; ++c) red[c] = std::max(red[c], p[c]);
      }
    const float scale = std::min(float((x1 - x0) * int(S)) / float(gx1 - gx0), float((y1 - y0) * int(S)) / float(gy1 - gy0));
    const float oy = float(y0 * int(S)) + (float((y1 - y0) * int(S)) - float(gy1 - gy0) * scale) * 0.5F;
    for (unsigned cell = 0; cell < (bank ? kNumberCells : 11U); ++cell) {
      const unsigned glyph = cell % 11U;
      const auto &ink = cell >= 11U ? red : color;
      const auto &g = glyphs[glyph];
      int left = 64, right = 0;
      for (int y = gy0; y < gy1; ++y)
        for (int x = 0; x < 64; ++x)
          if (g[y * 64 + x]) left = std::min(left, x), right = std::max(right, x + 1);
      if (right <= left) continue;
      const float cellWidth = glyph == 10U ? 8.0F : 12.0F;
      const float ox = glyph == 10U ? (cellWidth * S - float(right - left) * scale) * 0.5F
                                    : float(x0 * int(S)) + (float((x1 - x0) * int(S)) - float(right - left) * scale) * 0.5F;
      const auto alpha = [&](float x, float y) {
        const float sx = (x - ox) / scale + float(left) - 0.5F, sy = (y - oy) / scale + float(gy0) - 0.5F;
        const int ix = int(std::floor(sx)), iy = int(std::floor(sy));
        const auto sample = [&](int a, int b) -> float {
          return a < 0 || a >= 64 || b < 0 || b >= 64 ? 0.0F : float(g[b * 64 + a]);
        };
        return std::lerp(std::lerp(sample(ix, iy), sample(ix + 1, iy), sx - float(ix)),
                         std::lerp(sample(ix, iy + 1), sample(ix + 1, iy + 1), sx - float(ix)), sy - float(iy)) /
               255.0F;
      };
      // The face: the ink over its drop shadow (straight alpha).
      const auto face = [&](float x, float y, float *inkAlpha) {
        const float a = alpha(x, y);
        float sh = 0.0F;
        if (shadowed) {
          const float sx = x - S * shadow.X, sy = y - S * shadow.Y;
          if (shadow.Blur == 0.0F) sh = alpha(sx, sy);
          else {
            constexpr std::array<float, 3> weights{1.0F, 2.0F, 1.0F};
            for (int by = -1; by <= 1; ++by)
              for (int bx = -1; bx <= 1; ++bx)
                sh += alpha(sx + float(bx) * S * shadow.Blur, sy + float(by) * S * shadow.Blur) * weights[bx + 1] *
                      weights[by + 1] / 16.0F;
          }
          sh *= shadow.Strength;
        }
        if (inkAlpha != nullptr) *inkAlpha = a;
        return a + sh * (1.0F - a);
      };
      const float inkPeak = std::max({ink[0], ink[1], ink[2]}) / 255.0F;
      const int pad = int(kNumberPad * S);
      const int cellX = int((cell * kNumberCellWidth + kNumberPad) * S), cellY = int((NumberRowTop(row) + kNumberPad) * S);
      for (int y = -pad; y < int(kNumberRowHeight[row] * S) + pad; ++y)
        for (int x = -pad; x < int(cellWidth * S) + pad; ++x) {
          const float px = float(x) + 0.5F, py = float(y) + 0.5F;
          float a = 0.0F;
          // Outside the native cell the game samples nothing (hudTexel).
          const bool inside = x >= 0 && y >= 0 && x < int(cellWidth * S) && y < int(kNumberRowHeight[row] * S);
          const float combined = inside ? face(px, py, &a) : 0.0F;
          std::array<float, 3> rgb{};
          for (unsigned c = 0; c < 3U; ++c) rgb[c] = combined > 0.0F ? float(ink[c]) / 255.0F * a / combined : 0.0F;
          float total = combined;
          if (outlined && combined < 1.0F) {
            // rupee digits' outline: eight samples per ring of the coloured ink.
            float uncovered = 1.0F;
            for (int ring = 1; ring <= int(std::ceil(thickness)); ++ring) {
              const float radius = std::min(float(ring), thickness) * S;
              for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                  if (dx == 0 && dy == 0) continue;
                  const float sx = px + float(dx) * radius, sy = py + float(dy) * radius;
                  if (sx < 0.0F || sy < 0.0F || sx > cellWidth * S || sy > float(kNumberRowHeight[row] * S)) continue;
                  uncovered *= 1.0F - alpha(sx, sy) * inkPeak;
                }
            }
            const float rim = (1.0F - combined) * (1.0F - uncovered);
            total = combined + rim;
            if (total > 0.0F)
              for (unsigned c = 0; c < 3U; ++c) rgb[c] = (rgb[c] * combined + style.Outline.Color[c] * rim) / total;
          }
          if (total <= 0.0F) continue;
          auto *p = out.rgba8.data() + (std::size_t(cellY + y) * W + std::size_t(cellX + x)) * 4U;
          p[0] = Byte(rgb[0]), p[1] = Byte(rgb[1]), p[2] = Byte(rgb[2]), p[3] = Byte(total);
        }
    }
  }
  return true;
}

// --- Semantic names --------------------------------------------------------

std::string SpriteSemantic(SpriteKind kind, const UiRect &cell, float uvPerUnitX, float uvPerUnitY,
                           std::string_view base) {
  std::string out(kSprite);
  AppendField(out, static_cast<long>(kind));
  for (const float value : {cell.x, cell.y, cell.width, cell.height}) AppendField(out, Fixed(value, kUvQuantum));
  AppendField(out, Fixed(uvPerUnitX, kUvQuantum * 256.0F));
  out += std::to_string(Fixed(uvPerUnitY, kUvQuantum * 256.0F));
  out += '|';
  out += base;
  return out;
}

std::string NumberSemantic(NumberVariant variant, std::string_view base) {
  std::string out(kDigits);
  out += std::to_string(static_cast<int>(variant));
  out += '|';
  out += base;
  return out;
}

std::string MeterSemantic(const MeterShapeParameters &s) {
  std::string out(kMeter);
  AppendField(out, static_cast<long>(s.Shape));
  for (const float value : {s.HalfWidth, s.HalfHeight, s.Radius, s.Unit, s.Softness, s.ExtentX})
    AppendField(out, Fixed(value, kUnitQuantum));
  out += std::to_string(Fixed(s.ExtentY, kUnitQuantum));
  return out;
}

std::string OvalSemantic(float softness) {
  return std::string(kOval) + std::to_string(Fixed(std::clamp(softness, 0.0F, 1.0F), 1000.0F));
}

float QuantizeUvPerUnit(float uvPerUnit) {
  if (!(uvPerUnit > 0.0F) || !std::isfinite(uvPerUnit)) return 0.0F;
  return std::exp2(std::round(std::log2(uvPerUnit) * 24.0F) / 24.0F);
}

SpritePadding SpriteGeometry(SpriteKind kind, const SariaHud::Style &style, float uvPerUnitX, float uvPerUnitY) {
  const auto layers = LayersOf(kind, style);
  float x = 0.0F, y = 0.0F;
  for (const auto *layer : {layers.Shadow, layers.Rim})
    if (layer != nullptr) x = std::max(x, LayerExtent(*layer, false)), y = std::max(y, LayerExtent(*layer, true));
  SpritePadding p;
  if (!(uvPerUnitX > 0.0F) || !(uvPerUnitY > 0.0F)) return p;
  p.Left = x + kSpriteMarginUv / uvPerUnitX;
  p.Top = y + kSpriteMarginUv / uvPerUnitY;
  p.Width = 2.0F * p.Left;
  p.Height = 2.0F * p.Top;
  return p;
}

// --- Generators --------------------------------------------------------------

bool BuildSprite(const UiTexturePixels &base, SpriteKind kind, const UiRect &cell, float uvPerUnitX, float uvPerUnitY,
                 const SariaHud::Style &style, UiTexturePixels &out) {
  const auto data = base.Data();
  if (base.width == 0U || base.height == 0U || data.size() < std::size_t(base.width) * base.height * 4U ||
      !(uvPerUnitX > 0.0F) || !(uvPerUnitY > 0.0F) || !(cell.width > 0.0F) || !(cell.height > 0.0F))
    return false;
  const auto layers = LayersOf(kind, style);
  const float bw = base.width, bh = base.height;
  // The base's texels per canvas unit, and the padded rectangle in texels.
  const float tx = uvPerUnitX * bw, ty = uvPerUnitY * bh;
  const auto pad = SpriteGeometry(kind, style, uvPerUnitX, uvPerUnitY);
  // Double defence draws the plain heart 80 rows below with its own rim.
  const float shift = kind == SpriteKind::DefenseHeart && style.HeartDefense.Enabled ? 80.0F / 256.0F : 0.0F;
  Sampler s{data, int(base.width), int(base.height), cell.x * bw, (cell.y + shift) * bh,
            (cell.x + cell.width) * bw, (cell.y + shift + cell.height) * bh};
  const float left = s.X0 - pad.Left * tx, top = s.Y0 - pad.Top * ty;
  const float width = (cell.width * bw) + pad.Width * tx, height = (cell.height * bh) + pad.Height * ty;
  // About four output texels per native one (512-wide atlas).
  const float k = bw / 512.0F;
  const float density = std::max(1.0F, std::round(4.0F / std::max(k, 0.25F)));
  const unsigned w = std::clamp<unsigned>(unsigned(std::ceil(width * density)), 1U, 2048U);
  const unsigned h = std::clamp<unsigned>(unsigned(std::ceil(height * density)), 1U, 2048U);
  out = {};
  out.width = static_cast<std::uint16_t>(w);
  out.height = static_cast<std::uint16_t>(h);
  out.rgba8.assign(std::size_t(w) * h * 4U, 0U);
  out.provisional = base.provisional;
  out.native_stand_in = base.native_stand_in;
  for (unsigned oy = 0; oy < h; ++oy)
    for (unsigned ox = 0; ox < w; ++ox) {
      const float x = left + (float(ox) + 0.5F) * width / float(w), y = top + (float(oy) + 0.5F) * height / float(h);
      Rgba face = s.Sample(x, y);
      std::array<float, 3> rgb{face.R, face.G, face.B};
      if (layers.Tint) rgb = TintHeart(rgb, style.HeartColor, style.HeartBrightness);
      float alpha = face.A;
      if (face.A < 1.0F) {
        const SariaHud::Contour *rimLayer = layers.Rim;
        const float rim = rimLayer != nullptr ? (1.0F - face.A) * ContourAlpha(s, x, y, *rimLayer, tx, ty) : 0.0F;
        const float shadow =
            layers.Shadow != nullptr ? (1.0F - face.A - rim) * ContourAlpha(s, x, y, *layers.Shadow, tx, ty) : 0.0F;
        alpha = face.A + rim + shadow;
        if (alpha > 0.0F)
          for (unsigned c = 0; c < 3U; ++c) {
            const float rimColor = rimLayer != nullptr ? rimLayer->Color[c] : 0.0F;
            const float shadowColor = layers.Shadow != nullptr ? layers.Shadow->Color[c] : 0.0F;
            rgb[c] = (rgb[c] * face.A + rimColor * rim + shadowColor * shadow) / alpha;
          }
      }
      auto *p = out.rgba8.data() + (std::size_t(oy) * w + ox) * 4U;
      p[0] = Byte(rgb[0]), p[1] = Byte(rgb[1]), p[2] = Byte(rgb[2]), p[3] = Byte(alpha);
    }
  return true;
}

void BuildMeterShape(const MeterShapeParameters &s, UiTexturePixels &out) {
  constexpr float kTexelsPerUnit = 8.0F;
  const unsigned w = std::clamp<unsigned>(unsigned(std::ceil(2.0F * s.ExtentX * kTexelsPerUnit)), 1U, 4096U);
  const unsigned h = std::clamp<unsigned>(unsigned(std::ceil(2.0F * s.ExtentY * kTexelsPerUnit)), 1U, 1024U);
  out = {};
  out.width = static_cast<std::uint16_t>(w);
  out.height = static_cast<std::uint16_t>(h);
  out.rgba8.assign(std::size_t(w) * h * 4U, 255U);
  const float pixel = 2.0F * s.ExtentX / float(w), pixelY = 2.0F * s.ExtentY / float(h);
  const float aa = std::max(pixel, pixelY);
  const auto edge = [&](float d) { return std::clamp(0.5F - d / aa, 0.0F, 1.0F); };
  for (unsigned oy = 0; oy < h; ++oy)
    for (unsigned ox = 0; ox < w; ++ox) {
      const float x = -s.ExtentX + (float(ox) + 0.5F) * pixel, y = -s.ExtentY + (float(oy) + 0.5F) * pixelY;
      float alpha = 0.0F;
      switch (s.Shape) {
      case MeterShape::Mask: alpha = edge(BoxDistance(x, y, s.HalfWidth, s.HalfHeight, s.Radius)); break;
      case MeterShape::Ring: {
        // magic_meter.h's contour (-4 marker): one unit outside the bar.
        const float outer = BoxDistance(x, y, s.HalfWidth + s.Unit, s.HalfHeight + s.Unit, s.Radius);
        const float inner = BoxDistance(x, y, s.HalfWidth, s.HalfHeight, std::max(s.Radius - s.Unit, 0.0F));
        alpha = edge(outer) * (1.0F - edge(inner)) * std::lerp(1.0F, std::clamp(-outer / s.Unit, 0.0F, 1.0F), s.Softness);
        break;
      }
      case MeterShape::Shadow: {
        // The drop shadow (-5 marker): a feathered box.
        const float d = BoxDistance(x, y, s.HalfWidth, s.HalfHeight, s.Radius);
        const float feather = std::max(s.Softness, 0.5F * aa);
        alpha = 1.0F - Smoothstep(-feather, feather, d);
        break;
      }
      }
      out.rgba8[(std::size_t(oy) * w + ox) * 4U + 3U] = Byte(alpha);
    }
}

bool DecodeNumberAtlas(std::span<const std::uint8_t> encoded, UiTexturePixels &out) {
  constexpr unsigned W = kNumberAtlasWidth, H = kNumberAtlasHeight;
  if (encoded.size() < W * H * 2U) return false;
  out = {};
  out.width = W, out.height = H;
  out.rgba8.assign(std::size_t(W) * H * 4U, 0U);
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x) {
      unsigned morton = 0U;
      for (unsigned bit = 0; bit < 3U; ++bit) morton |= ((x >> bit) & 1U) << (bit * 2U) | ((y >> bit) & 1U) << (bit * 2U + 1U);
      const std::size_t at = 2U * ((y / 8U * (W / 8U) + x / 8U) * 64U + morton);
      const unsigned v = encoded[at] | (unsigned(encoded[at + 1U]) << 8);
      for (unsigned c = 0; c < 4U; ++c) out.rgba8[(std::size_t(y) * W + x) * 4U + c] = std::uint8_t(((v >> (12U - c * 4U)) & 15U) * 17U);
    }
  return true;
}

bool BuildNativeLayoutNumberAtlas(const UiTexturePixels &base, const NumberLook &look, const SariaHud::Style &style,
                                  UiTexturePixels &out) {
  UiTexturePixels padded;
  if (!BuildNumberAtlas(base, look, style, padded)) return false;
  constexpr unsigned S = kNumberScale;
  const unsigned k = base.width / kNumberAtlasWidth;
  const unsigned W = kNumberAtlasWidth * S, H = kNumberAtlasHeight * S;
  const auto source = base.Data();
  out = {};
  out.width = static_cast<std::uint16_t>(W);
  out.height = static_cast<std::uint16_t>(H);
  out.rgba8.resize(std::size_t(W) * H * 4U);
  // The native art, enlarged.
  for (unsigned y = 0; y < H; ++y)
    for (unsigned x = 0; x < W; ++x)
      std::memcpy(out.rgba8.data() + (std::size_t(y) * W + x) * 4U,
                  source.data() + ((std::size_t(y * k / S)) * base.width + x * k / S) * 4U, 4U);
  for (unsigned row = 0; row < kNumberRowY.size(); ++row)
    for (unsigned cell = 0; cell < kNumberCells; ++cell) {
      const unsigned width = (cell % 11U == 10U ? 8U : 12U) * S, height = kNumberRowHeight[row] * S;
      const unsigned sx = (cell * kNumberCellWidth + kNumberPad) * S, sy = (NumberRowTop(row) + kNumberPad) * S;
      bool ink = false;
      for (unsigned y = 0; y < height && !ink; ++y)
        for (unsigned x = 0; x < width && !ink; ++x)
          ink = padded.rgba8[((std::size_t(sy + y)) * padded.width + sx + x) * 4U + 3U] != 0U;
      if (!ink) continue;
      const unsigned dx = (cell < 11U ? cell * 12U : 128U + (cell - 11U) * 12U) * S, dy = kNumberRowY[row] * S;
      for (unsigned y = 0; y < height; ++y)
        std::memcpy(out.rgba8.data() + (std::size_t(dy + y) * W + dx) * 4U,
                    padded.rgba8.data() + (std::size_t(sy + y) * padded.width + sx) * 4U, std::size_t(width) * 4U);
    }
  return true;
}

void BuildOval(float softness, UiTexturePixels &out) {
  // ammo_backdrop.h: opacity f*f*(3-2f), f = (1 - radius) / softness.
  constexpr unsigned kSize = 64U;
  out = {};
  out.width = out.height = kSize;
  out.rgba8.assign(std::size_t(kSize) * kSize * 4U, 255U);
  for (unsigned y = 0; y < kSize; ++y)
    for (unsigned x = 0; x < kSize; ++x) {
      const float dx = (float(x) + 0.5F) / kSize * 2.0F - 1.0F, dy = (float(y) + 0.5F) / kSize * 2.0F - 1.0F;
      const float radius = std::hypot(dx, dy);
      float f = radius >= 1.0F ? 0.0F : softness > 0.0F ? std::clamp((1.0F - radius) / softness, 0.0F, 1.0F) : 1.0F;
      out.rgba8[(std::size_t(y) * kSize + x) * 4U + 3U] = Byte(f * f * (3.0F - 2.0F * f));
    }
}

// --- Shared number atlases (split screen) --------------------------------------

namespace {

struct SharedAtlas {
  std::uint16_t Width = 0U, Height = 0U;
  std::shared_ptr<const std::vector<std::uint8_t>> Pixels; // null: the build failed
};
struct AtlasMemo {
  std::mutex Mutex;
  bool On = false;
  // Oldest first; an entry's future is ready once its build is done.
  std::deque<std::pair<std::string, std::shared_future<SharedAtlas>>> Entries;
};
constexpr std::size_t kSharedAtlases = 8U;

AtlasMemo &Memo() {
  static AtlasMemo memo;
  return memo;
}

// Everything the build reads: the base's size and texels (FNV-1a), the look
// and the style's shadow and outline.
std::string AtlasKey(char kind, const UiTexturePixels &base, const NumberLook &look, const SariaHud::Style &style) {
  std::uint64_t hash = 0xCBF29CE484222325ULL;
  for (const std::uint8_t byte : base.Data()) hash = (hash ^ byte) * 0x100000001B3ULL;
  std::string key(1U, kind);
  key += '/';
  AppendField(key, base.width);
  AppendField(key, base.height);
  key += std::to_string(hash);
  key += '/';
  AppendField(key, (look.Bold ? 1L : 0L) | (look.Shadow ? 2L : 0L) | (look.Outline ? 4L : 0L));
  const auto bits = [&key](float value) {
    std::uint32_t word = 0U;
    std::memcpy(&word, &value, sizeof(word));
    AppendField(key, static_cast<long>(word));
  };
  AppendField(key, style.Shadow.Enabled ? 1L : 0L);
  for (const float value : {style.Shadow.X, style.Shadow.Y, style.Shadow.Blur, style.Shadow.Strength}) bits(value);
  AppendField(key, style.Outline.Enabled ? 1L : 0L);
  bits(style.Outline.Thickness);
  for (const float value : style.Outline.Color) bits(value);
  return key;
}

using AtlasBuild = bool (*)(const UiTexturePixels &, const NumberLook &, const SariaHud::Style &, UiTexturePixels &);

bool SharedBuild(char kind, const UiTexturePixels &base, const NumberLook &look, const SariaHud::Style &style,
                 UiTexturePixels &out, AtlasBuild build) {
  auto &memo = Memo();
  bool on = false;
  {
    const std::lock_guard lock(memo.Mutex);
    on = memo.On;
  }
  // A provisional base (a texture pack image still decoding) is never kept.
  if (!on || base.provisional) return build(base, look, style, out);
  const std::string key = AtlasKey(kind, base, look, style);
  std::promise<SharedAtlas> promise;
  std::shared_future<SharedAtlas> atlasFuture;
  bool mine = false;
  {
    const std::lock_guard lock(memo.Mutex);
    const auto found = std::find_if(memo.Entries.begin(), memo.Entries.end(),
                                    [&key](const auto &entry) { return entry.first == key; });
    if (found != memo.Entries.end()) {
      atlasFuture = found->second;
    } else {
      atlasFuture = promise.get_future().share();
      memo.Entries.emplace_back(key, atlasFuture);
      if (memo.Entries.size() > kSharedAtlases) memo.Entries.pop_front();
      mine = true;
    }
  }
  if (mine) {
    UiTexturePixels built;
    SharedAtlas atlas;
    if (build(base, look, style, built)) {
      atlas.Width = built.width;
      atlas.Height = built.height;
      atlas.Pixels = std::make_shared<const std::vector<std::uint8_t>>(std::move(built.rgba8));
    }
    promise.set_value(std::move(atlas));
  }
  const SharedAtlas &atlas = atlasFuture.get();
  if (atlas.Pixels == nullptr) return false;
  out = {};
  out.width = atlas.Width;
  out.height = atlas.Height;
  out.shared_rgba8 = atlas.Pixels;
  return true;
}

} // namespace

void ShareNumberAtlases(bool on) {
  auto &memo = Memo();
  const std::lock_guard lock(memo.Mutex);
  memo.On = on;
  if (!on) memo.Entries.clear();
}

bool SharedNumberAtlas(const UiTexturePixels &base, const NumberLook &look, const SariaHud::Style &style,
                       UiTexturePixels &out) {
  return SharedBuild('d', base, look, style, out, &BuildNumberAtlas);
}

bool SharedNativeLayoutNumberAtlas(const UiTexturePixels &base, const NumberLook &look, const SariaHud::Style &style,
                                   UiTexturePixels &out) {
  return SharedBuild('n', base, look, style, out, &BuildNativeLayoutNumberAtlas);
}

// --- Provider ------------------------------------------------------------------

namespace {

bool SamePixels(const UiTexturePixels &a, const UiTexturePixels &b) {
  if (a.width != b.width || a.height != b.height || a.provisional != b.provisional ||
      a.native_stand_in != b.native_stand_in)
    return false;
  if (a.shared_rgba8 && a.shared_rgba8 == b.shared_rgba8) return true;
  const auto x = a.Data(), y = b.Data();
  return x.size() == y.size() && std::memcmp(x.data(), y.data(), x.size()) == 0;
}

// The atlases kept besides those being made: each holds a 1584x624 one.
constexpr std::size_t kDigitsKept = 4U;
// Styled textures being made (or made and not asked for again) kept at most.
constexpr std::size_t kStyledKept = 32U;

} // namespace

bool SariaHudTextureProvider::Collect(MadeDigits &made) {
  if (!made.Made && made.Job.valid() && made.Job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    made.Pixels = made.Job.get();
    made.Made = true;
  }
  return made.Made;
}

SariaHudTextureProvider::MadeDigits &SariaHudTextureProvider::Digits(NumberVariant variant,
                                                                    const UiTexturePixels &base) const {
  for (auto &made : mDigits)
    if (made.Variant == variant && SamePixels(made.Base, base)) return made;
  if (mDigits.size() >= kDigitsKept) {
    // The oldest made one goes (one being made stays: dropping its future
    // would wait for it).
    const auto done = std::find_if(mDigits.begin(), mDigits.end(), [](MadeDigits &m) { return Collect(m); });
    if (done != mDigits.end()) mDigits.erase(done);
  }
  auto &made = mDigits.emplace_back();
  made.Variant = variant;
  made.Base = base;
  ++mDigitBuilds;
  // Split screen: the other game's atlas when it built the same one
  // (SharedNumberAtlas; a build it has started is waited for here, on the
  // worker).
  auto build = [base = made.Base, look = LookOf(variant, mStyle), style = mStyle]() -> Rgba8 {
    UiTexturePixels out;
    if (!SharedNumberAtlas(base, look, style, out)) return nullptr;
    return out.shared_rgba8 != nullptr ? out.shared_rgba8
                                       : std::make_shared<const std::vector<std::uint8_t>>(std::move(out.rgba8));
  };
  try {
    made.Job = std::async(std::launch::async, build);
  } catch (...) {
    // No thread to be had: made here, as before.
    made.Pixels = build();
    made.Made = true;
  }
  return made;
}

bool SariaHudTextureProvider::BuildStyled(std::string_view name, const StyledJob &job, UiTexturePixels &pixels) const {
  if (mStyledOnWorkers) {
    if (mStyled.size() >= kStyledKept) {
      // One never asked for again goes once made (dropping one being made
      // would wait for it).
      const auto done = std::find_if(mStyled.begin(), mStyled.end(), [](const MadeStyled &m) {
        return m.Job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
      });
      if (done != mStyled.end()) mStyled.erase(done);
    }
    try {
      mStyled.push_back({std::string(name), mBase.Revision(), std::async(std::launch::async, [job]() {
                           UiTexturePixels out;
                           return job(out) ? std::optional<UiTexturePixels>(std::move(out)) : std::nullopt;
                         })});
      ++mStyledBuilds;
      ++mStyledHolds;
      Transparent(pixels);
      pixels.provisional = pixels.native_stand_in = true;
      return true;
    } catch (...) {
      // No thread to be had: made here, as before.
    }
  }
  return job(pixels);
}

bool SariaHudTextureProvider::Resolve(const oot3d::ui::UiTextureIdentity &identity, UiTexturePixels &pixels,
                                      std::string *error) const {
  const std::string_view name = identity.semantic_name;
  const HostStallScope stall("ui texture resolve", name);
  if (!name.starts_with(kPrefix)) return mBase.Resolve(identity, pixels, error);
  // Started on a worker: held until made (waited for once the HUD shows); one
  // started before a new revision (a pack change) is made again.
  if (const auto made = std::find_if(mStyled.begin(), mStyled.end(), [&](const MadeStyled &m) { return m.Name == name; });
      made != mStyled.end() && made->Revision != mBase.Revision()) {
    mStyled.erase(made);
  } else if (made != mStyled.end()) {
    if (mStyledOnWorkers && made->Job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      ++mStyledHolds;
      Transparent(pixels);
      pixels.provisional = pixels.native_stand_in = true;
      return true;
    }
    auto result = made->Job.get();
    mStyled.erase(made);
    if (result.has_value()) {
      pixels = std::move(*result);
    } else {
      ++mFailures;
      Transparent(pixels);
    }
    return true;
  }
  std::string_view baseName;
  const auto resolveBase = [&](UiTexturePixels &base) {
    oot3d::ui::UiTextureIdentity baseIdentity = identity;
    baseIdentity.semantic_name = std::string(baseName);
    return !baseName.empty() && mBase.Resolve(baseIdentity, base, nullptr);
  };
  bool built = false;
  if (name.starts_with(kSprite)) {
    std::array<long, 7> f{};
    UiTexturePixels base;
    if (ParseFields(name.substr(kSprite.size()), f, &baseName) && f[0] >= 0 && f[0] <= 2 && resolveBase(base)) {
      const auto kind = static_cast<SpriteKind>(f[0]);
      // Shared, so the job's copies copy no texels.
      if (!base.shared_rgba8) {
        base.shared_rgba8 = std::make_shared<const std::vector<std::uint8_t>>(std::move(base.rgba8));
        base.rgba8.clear();
      }
      const UiRect cell{f[1] / kUvQuantum, f[2] / kUvQuantum, f[3] / kUvQuantum, f[4] / kUvQuantum};
      const float uvPerUnitX = f[5] / (kUvQuantum * 256.0F), uvPerUnitY = f[6] / (kUvQuantum * 256.0F);
      built = BuildStyled(
          name,
          [base = std::move(base), kind, cell, uvPerUnitX, uvPerUnitY, style = mStyle](UiTexturePixels &out) {
            return BuildSprite(base, kind, cell, uvPerUnitX, uvPerUnitY, style, out);
          },
          pixels);
    }
  } else if (name.starts_with(kDigits)) {
    std::array<long, 1> f{};
    UiTexturePixels base;
    if (ParseFields(name.substr(kDigits.size()), f, &baseName) && f[0] >= 0 && f[0] <= 4 && resolveBase(base)) {
      auto &made = Digits(static_cast<NumberVariant>(f[0]), base);
      if (!Collect(made)) {
        // Still being made: the game's art stands in (held), asked again.
        ++mDigitHolds;
        Transparent(pixels);
        pixels.provisional = pixels.native_stand_in = true;
        return true;
      }
      if (made.Pixels) {
        pixels = {};
        pixels.width = static_cast<std::uint16_t>(kNumberHdWidth * kNumberScale);
        pixels.height = static_cast<std::uint16_t>(kNumberHdHeight * kNumberScale);
        pixels.shared_rgba8 = made.Pixels;
        pixels.provisional = base.provisional;
        pixels.native_stand_in = base.native_stand_in;
        built = true;
      }
    }
  } else if (name.starts_with(kMeter)) {
    std::array<long, 8> f{};
    if (ParseFields(name.substr(kMeter.size()), f, nullptr) && f[0] >= 0 && f[0] <= 2) {
      const MeterShapeParameters shape{static_cast<MeterShape>(f[0]), f[1] / kUnitQuantum, f[2] / kUnitQuantum,
                                       f[3] / kUnitQuantum,          f[4] / kUnitQuantum, f[5] / kUnitQuantum,
                                       f[6] / kUnitQuantum,          f[7] / kUnitQuantum};
      built = BuildStyled(
          name,
          [shape](UiTexturePixels &out) {
            BuildMeterShape(shape, out);
            return true;
          },
          pixels);
    }
  } else if (name.starts_with(kOval)) {
    std::array<long, 1> f{};
    if (ParseFields(name.substr(kOval.size()), f, nullptr)) {
      // 64x64: made here.
      BuildOval(f[0] / 1000.0F, pixels);
      built = true;
    }
  }
  if (!built) {
    // Never fail the frame for a styled copy: it is drawn as nothing.
    ++mFailures;
    Transparent(pixels);
  }
  return true;
}

void SariaHudTextureProvider::RequestAhead(const oot3d::ui::UiTextureIdentity &identity) const {
  const std::string_view name = identity.semantic_name;
  if (!name.starts_with(kPrefix)) {
    mBase.RequestAhead(identity);
    return;
  }
  const auto bar = name.find('|');
  if (bar == std::string_view::npos) return;
  oot3d::ui::UiTextureIdentity base = identity;
  base.semantic_name = std::string(name.substr(bar + 1));
  mBase.RequestAhead(base);
  // A digit atlas: made once its base is there (PollAhead). Asked again (a
  // new revision: the pack's index ready), it is looked at again.
  std::array<long, 1> f{};
  if (!name.starts_with(kDigits) || !ParseFields(name.substr(kDigits.size()), f, nullptr) || f[0] < 0 || f[0] > 4)
    return;
  const auto variant = static_cast<NumberVariant>(f[0]);
  const auto same = std::find_if(mAhead.begin(), mAhead.end(), [&](const AheadDigits &a) { return a.Variant == variant; });
  auto &ahead = same != mAhead.end() ? *same : mAhead.emplace_back();
  ahead = {std::move(base), variant, 0U, 0U, false};
}

void SariaHudTextureProvider::PollAhead() {
  ++mPolls;
  for (auto &ahead : mAhead) {
    if (ahead.Started || mPolls < ahead.NextPoll) continue;
    ahead.NextPoll = mPolls + kAheadPollInterval;
    UiTexturePixels base;
    if (!mBase.Resolve(ahead.Identity, base, nullptr)) continue;
    // A pack image still decoding: made from it when it is there.
    if (base.native_stand_in && ++ahead.ProvisionalPolls < kAheadProvisionalPolls) continue;
    (void)Digits(ahead.Variant, base);
    ahead.Started = true;
  }
}

} // namespace Oot3dNativeGame::SariaHudTextures
