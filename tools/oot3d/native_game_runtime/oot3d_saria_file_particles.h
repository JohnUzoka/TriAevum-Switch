// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface: the file select's floating motes. Ported from SariaUI's
// file_particles.h (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later). The
// sprite is the game's own tex/acto_huyuchu1.ctxb from the player's
// actor/zelda_keep.zar (read from the RomFS at start, nothing bundled), next
// to a computed light falloff: a 128x64 RGBA8 atlas in the PICA's tiled order.

#include "oot3d_saria_file_select_layout.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::SariaFileParticles {

using U32 = std::uint32_t;
inline constexpr unsigned kSpriteSize = 64U, kWidth = 128U, kHeight = 64U, kMaxParticles = 64U;
using Pixels = std::vector<U32>;
// One light pool per mote, then a halo and up to three clipped core quads,
// plus one transparent cover (below).
using Geometry = GuestUi::QuadGeometry<kMaxParticles * 5U + 1U>;

inline U32 Le32(std::span<const std::uint8_t> b, std::size_t at) {
  if (at + 4U > b.size()) return 0U;
  return U32(b[at]) | U32(b[at + 1U]) << 8 | U32(b[at + 2U]) << 16 | U32(b[at + 3U]) << 24;
}
constexpr unsigned Tiled(unsigned x, unsigned y, unsigned width = kWidth) {
  unsigned morton = 0U;
  for (unsigned bit = 0; bit < 3U; ++bit) morton |= ((x >> bit) & 1U) << (2U * bit) | ((y >> bit) & 1U) << (2U * bit + 1U);
  return ((y / 8U) * (width / 8U) + x / 8U) * 64U + morton;
}

// The glint from the ZAR1 archive (entries bounded before use), and a smooth
// falloff beside it; white RGB with intensity alpha.
inline std::optional<Pixels> MakePixels(std::span<const std::uint8_t> archive) {
  if (archive.size() < 24U || Le32(archive, 0) != 0x0152415AU) return std::nullopt;
  const unsigned count = archive[10] | unsigned(archive[11]) << 8;
  const U32 files = Le32(archive, 16), offsets = Le32(archive, 20);
  if (count == 0U || count > 4096U || files > archive.size() || offsets > archive.size() ||
      count * 8U > archive.size() - files || count * 4U > archive.size() - offsets)
    return std::nullopt;
  constexpr std::string_view name = "tex/acto_huyuchu1.ctxb";
  for (unsigned i = 0; i < count; ++i) {
    const U32 size = Le32(archive, files + i * 8U), at = Le32(archive, offsets + i * 4U), text = Le32(archive, files + i * 8U + 4U);
    if (text >= archive.size() || name.size() + 1U > archive.size() - text) continue;
    if (archive[text + name.size()] != 0U || !std::equal(name.begin(), name.end(), archive.begin() + text)) continue;
    if (at > archive.size() || size > archive.size() - at || size != 72U + kSpriteSize * kSpriteSize) return std::nullopt;
    const auto source = archive.subspan(at, size);
    if (Le32(source, 0) != 0x62787463U || Le32(source, 4) != size || Le32(source, 8) != 1U || Le32(source, 16) != 24U ||
        Le32(source, 20) != 72U || Le32(source, 24) != 0x20786574U || Le32(source, 32) != 1U ||
        Le32(source, 36) != kSpriteSize * kSpriteSize || Le32(source, 44) != (kSpriteSize | (kSpriteSize << 16)) ||
        Le32(source, 48) != 0x14016757U)
      return std::nullopt;
    Pixels out(kWidth * kHeight, 0U);
    for (unsigned y = 0; y < kSpriteSize; ++y)
      for (unsigned x = 0; x < kSpriteSize; ++x) {
        out[Tiled(x, y)] = 0xFFFFFF00U | source[72U + Tiled(x, y, kSpriteSize)];
        const float dx = (float(x) + 0.5F - 32.0F) / 31.0F, dy = (float(y) + 0.5F - 32.0F) / 31.0F;
        const float falloff = std::max(0.0F, 1.0F - dx * dx - dy * dy);
        out[Tiled(x + kSpriteSize, y)] = 0xFFFFFF00U | U32(std::lround(255.0F * falloff * falloff * falloff));
      }
    return out;
  }
  return std::nullopt;
}

inline float Random(unsigned seed) {
  std::uint32_t x = seed + 0x9E3779B9U;
  x = (x ^ (x >> 16)) * 0x85EBCA6BU;
  x = (x ^ (x >> 13)) * 0xC2B2AE35U;
  x ^= x >> 16;
  return float(x & 0xFFFFFFU) / 16777216.0F;
}
inline float Smooth(float v) {
  v = std::clamp(v, 0.0F, 1.0F);
  return v * v * (3.0F - 2.0F * v);
}

// A rotated sprite clipped (with its UVs) to the screen: at most three quads.
inline void AddSprite(Geometry &out, unsigned firstQuad, float cx, float cy, float diameter, float aspect, float angle,
                      float alpha, const std::array<float, 3> &color, unsigned tile, float width) {
  if (alpha <= 0.0F) return;
  struct Vertex {
    float X, Y, U, V;
  };
  const float cs = std::cos(angle), sn = std::sin(angle), half = diameter / 2.0F;
  const float u0 = (float(tile * kSpriteSize) + 0.5F) / kWidth, u1 = (float(tile * kSpriteSize) + 63.5F) / kWidth;
  constexpr float v0 = 0.5F / kHeight, v1 = 63.5F / kHeight;
  std::array<Vertex, 12> polygon{}, scratch{};
  unsigned count = 4U;
  constexpr std::array<std::array<float, 2>, 4> corners{{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}};
  for (unsigned i = 0; i < 4U; ++i) {
    const float x = corners[i][0] * half, y = corners[i][1] * half * aspect;
    polygon[i] = {cx + x * cs - y * sn, cy + x * sn + y * cs, corners[i][0] < 0 ? u0 : u1, corners[i][1] < 0 ? v0 : v1};
  }
  const float left = (400.0F - width) / 2.0F;
  if (angle == 0.0F && (cx + half <= left || cx - half >= left + width || cy + half * aspect <= 0.0F ||
                        cy - half * aspect >= 240.0F))
    return;
  for (unsigned edge = 0; edge < 4U && count != 0U; ++edge) {
    const auto distance = [&](const Vertex &v) {
      switch (edge) {
      case 0: return v.X - left;
      case 1: return left + width - v.X;
      case 2: return v.Y;
      default: return 240.0F - v.Y;
      }
    };
    unsigned next = 0U;
    auto previous = polygon[count - 1U];
    float pd = distance(previous);
    for (unsigned i = 0; i < count; ++i) {
      const auto current = polygon[i];
      const float cd = distance(current);
      if ((cd >= 0.0F) != (pd >= 0.0F)) {
        const float t = pd / (pd - cd);
        scratch[next++] = {std::lerp(previous.X, current.X, t), std::lerp(previous.Y, current.Y, t),
                           std::lerp(previous.U, current.U, t), std::lerp(previous.V, current.V, t)};
      }
      if (cd >= 0.0F) scratch[next++] = current;
      previous = current;
      pd = cd;
    }
    count = next;
    polygon = scratch;
  }
  for (unsigned i = 1; i + 1U < count; i += 2U) {
    const unsigned q = firstQuad + (i - 1U) / 2U;
    if (q >= Geometry::kCapacity - 1U) return;
    const std::array<Vertex, 4> quad{polygon[i], polygon[i + 1U], polygon[0], polygon[std::min(i + 2U, count - 1U)]};
    for (unsigned v = 0; v < 4U; ++v) {
      const unsigned p = q * 12U + v * 3U, uv = q * 8U + v * 2U, c = q * 16U + v * 4U;
      out.Positions[p] = quad[v].X, out.Positions[p + 1U] = quad[v].Y, out.Positions[p + 2U] = 0.0F;
      out.Uvs[uv] = quad[v].U, out.Uvs[uv + 1U] = quad[v].V;
      std::copy(color.begin(), color.end(), out.Colors.begin() + c);
      out.Colors[c + 3U] = std::clamp(alpha, 0.0F, 1.0F);
    }
    out.Count = std::max(out.Count, q + 1U);
  }
}

inline float Visibility(double seconds, unsigned i) {
  const double period = 5.0 + Random(i * 13U + 71U) * 6.0;
  const float phase = float(std::fmod(seconds / period + Random(i * 13U + 72U), 1.0));
  return Smooth((phase - 0.08F) / 0.22F) * Smooth((0.92F - phase) / 0.22F);
}

// The motes at `seconds` over a screen `screenWidth` units wide centred on
// the 400-unit canvas. The last quad is a transparent cover of that screen,
// so the draw is presented over the whole widened target like the
// backdrop (a draw that covers its viewport is stretched, not framed).
inline Geometry Draw(const SariaFiles::ParticleSettings &s, double seconds, double rotationSeconds, float screenWidth) {
  Geometry out;
  if (!s.Enabled || !std::isfinite(seconds) || seconds < 0.0 || !std::isfinite(screenWidth) || screenWidth < 200.0F ||
      screenWidth > 1200.0F)
    return out;
  const float density = std::clamp(float(s.Density), 0.0F, float(kMaxParticles));
  const unsigned count = unsigned(std::ceil(density));
  const float size = std::clamp(s.Size, 0.25F, 3.0F), glow = std::clamp(s.Glow, 0.0F, 2.0F);
  const float light = std::clamp(s.LightStrength, 0.0F, 1.0F), radius = std::clamp(s.LightRadius, 0.25F, 3.0F);
  const float left = (400.0F - screenWidth) / 2.0F;
  for (unsigned i = 0; i < count; ++i) {
    const double life = 20.0 + Random(i * 7U + 2U) * 20.0;
    const float phase = float(std::fmod(seconds / life + Random(i * 7U + 1U), 1.0));
    const float x = left + Random(i * 7U + 3U) * screenWidth + 9.0F * float(std::sin(seconds * 0.22 + Random(i * 7U + 4U) * 6.2831853));
    const float y = 258.0F - 276.0F * phase + 3.0F * float(std::sin(seconds * 0.37 + i));
    const float fade = Smooth(phase / 0.13F) * Smooth((1.0F - phase) / 0.17F) * Visibility(seconds, i);
    const float diameter = 3.2F * size * (0.7F + Random(i * 7U + 5U));
    const float opacity = fade * (0.45F + 0.3F * Random(i * 7U + 6U)) * std::clamp(density - float(i), 0.0F, 1.0F);
    const unsigned variant = s.Variations ? i % 3U : 0U;
    constexpr std::array<std::array<float, 3>, 3> colors{{{0.9F, 1.0F, 0.65F}, {0.68F, 1.0F, 0.8F}, {1.0F, 0.92F, 0.65F}}};
    const auto color = colors[variant];
    const unsigned halo = kMaxParticles + 4U * i;
    AddSprite(out, i, x, y, diameter * 15.0F * radius, 1.0F, 0.0F, opacity * light, color, 1U, screenWidth);
    AddSprite(out, halo, x, y, diameter * 3.4F, 1.0F, 0.0F, opacity * 0.25F * glow, color, 1U, screenWidth);
    const double angle = Random(i * 11U + 51U) * 6.28318530718 +
                         rotationSeconds * (0.8 + Random(i * 11U + 52U) * 1.4) * (i % 2U != 0U ? -1.0 : 1.0);
    AddSprite(out, halo + 1U, x, y, diameter, variant == 2U ? 0.65F : 1.0F, float(std::remainder(angle, 6.28318530718)),
              opacity, color, variant == 1U ? 1U : 0U, screenWidth);
  }
  // Unused slots stay degenerate (zero size); the cover is last.
  const unsigned cover = Geometry::kCapacity - 1U;
  const std::array<float, 12> v{left, 0, 0, left + screenWidth, 0, 0, left, 240, 0, left + screenWidth, 240, 0};
  std::copy(v.begin(), v.end(), out.Positions.begin() + cover * 12U);
  std::fill_n(out.Uvs.begin() + cover * 8U, 8U, 0.5F / kWidth);
  std::fill_n(out.Colors.begin() + cover * 16U, 16U, 0.0F);
  out.Count = Geometry::kCapacity;
  return out;
}

// The established field from the first frame; time from the real clock.
struct Animation {
  double Seconds = 0.0, RotationSeconds = 0.0;
  void Reset() { *this = {}; }
  Geometry Frame(const SariaFiles::ParticleSettings &s, float screenWidth, double dt) {
    if (!s.Enabled) {
      Reset();
      return {};
    }
    dt = std::clamp(dt, 0.0, 0.05);
    Seconds += dt * (std::isfinite(s.Speed) ? std::clamp(s.Speed, 0.0F, 3.0F) : 1.0F);
    RotationSeconds += dt * (std::isfinite(s.Spin) ? std::clamp(s.Spin, 0.0F, 3.0F) : 1.0F);
    return Draw(s, Seconds, RotationSeconds, screenWidth);
  }
};

} // namespace Oot3dNativeGame::SariaFileParticles
