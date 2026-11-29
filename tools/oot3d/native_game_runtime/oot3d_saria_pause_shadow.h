// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface: the pause pages' shadows. Ported from SariaUI's
// pause_shadow.h and assets/panel_shadow.h (tgacquin/oot3d-sariaui 40703bf5,
// GPL-2.0-or-later). The shadow texture is SariaUI's own procedural falloff,
// no game art. The geometry is built in upper-screen units as SariaUI places
// it, then given in the routed page's units (its view adds kScale and
// kOffsetY back); oot3d_saria_pause.h reads the guest and draws the meshes.

#include "oot3d_guest_ui_mesh.h"
#include "oot3d_saria_pause_layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace Oot3dNativeGame::SariaPauseShadow {

using U32 = std::uint32_t;
template <unsigned N> using Geometry = GuestUi::QuadGeometry<N>;

// assets/panel_shadow.h: 64x8 RGBA8 in the PICA's tiled order (8x8 tiles,
// Morton inside), black with a quadratic falloff from opaque at x 0 to
// transparent at x 63, no seam at its transparent end. Little-endian ABGR:
// the word is the alpha.
inline constexpr std::array<U32, 64U * 8U> kTexture = [] {
  std::array<U32, 64U * 8U> pixels{};
  for (unsigned y = 0; y < 8U; ++y)
    for (unsigned x = 0; x < 64U; ++x) {
      unsigned morton = 0U;
      for (unsigned bit = 0; bit < 3U; ++bit)
        morton |= ((x >> bit) & 1U) << (bit * 2U) | ((y >> bit) & 1U) << (bit * 2U + 1U);
      pixels[(x / 8U) * 64U + morton] = (255U * (63U - x) * (63U - x) + 1984U) / 3969U;
    }
  return pixels;
}();
inline constexpr unsigned kTextureWidth = 64U, kTextureHeight = 8U;

// Four background pieces, up to sixteen clipped gradient pieces and the two
// gear rings, each piece split in up to four by the other panel.
inline constexpr unsigned kPanelQuads = 84U;
inline constexpr unsigned kTabQuads = 32U;
inline constexpr float kDepth = 8.0F;

struct Rect {
  float Left = 0.0F, Top = 0.0F, Right = 0.0F, Bottom = 0.0F;
};

// MeshGeometry::Add. Vertices (left, bottom), (left, top), (right, bottom),
// (right, top). The texture's opaque end is at its left: by default the
// shadow fades downward from its top edge; `right` to the right, `left` to
// the left; `solid` is the opaque end alone (a shade).
template <unsigned N>
void Add(Geometry<N> &g, Rect box, float opacity, bool right = false, bool solid = false, bool left = false) {
  if (g.Count == N || opacity <= 0.0F || box.Right <= box.Left || box.Bottom <= box.Top) return;
  const std::array<float, 12> v{box.Left, box.Bottom, 0, box.Left, box.Top, 0, box.Right, box.Bottom, 0, box.Right, box.Top, 0};
  constexpr float nearU = 0.5F / 64.0F, farU = 63.5F / 64.0F;
  const std::array<float, 8> uv = solid ? std::array{nearU, 0.5F, nearU, 0.5F, nearU, 0.5F, nearU, 0.5F}
                                  : left  ? std::array{farU, 0.5F, farU, 0.5F, nearU, 0.5F, nearU, 0.5F}
                                  : right ? std::array{nearU, 0.5F, nearU, 0.5F, farU, 0.5F, farU, 0.5F}
                                          : std::array{farU, 0.5F, nearU, 0.5F, farU, 0.5F, nearU, 0.5F};
  std::copy(v.begin(), v.end(), g.Positions.begin() + g.Count * 12U);
  std::copy(uv.begin(), uv.end(), g.Uvs.begin() + g.Count * 8U);
  for (unsigned i = 0; i < 16U; ++i) g.Colors[g.Count * 16U + i] = i % 4U == 3U ? std::clamp(opacity, 0.0F, 1.0F) : 1.0F;
  ++g.Count;
}

// A shadow all round `box`: the four edges, then the corners fading
// outward in both axes.
template <unsigned N> void Perimeter(Geometry<N> &g, Rect box, float depth, float opacity) {
  Add(g, {box.Left, box.Bottom, box.Right, box.Bottom + depth}, opacity);
  Add(g, {box.Left - depth, box.Top, box.Left, box.Bottom}, opacity, false, false, true);
  Add(g, {box.Right, box.Top, box.Right + depth, box.Bottom}, opacity, true);
  const unsigned top = g.Count;
  Add(g, {box.Left, box.Top - depth, box.Right, box.Top}, opacity);
  if (g.Count > top)
    for (unsigned i = top * 8U; i < top * 8U + 8U; i += 2U) g.Uvs[i] = 1.0F - g.Uvs[i];
  for (unsigned corner = 0; corner < 4U; ++corner) {
    const bool right = (corner & 1U) != 0U, bottom = (corner & 2U) != 0U;
    const unsigned q = g.Count;
    Add(g,
        {right ? box.Right : box.Left - depth, bottom ? box.Bottom : box.Top - depth, right ? box.Right + depth : box.Left,
         bottom ? box.Bottom + depth : box.Top},
        opacity, right, false, !right);
    if (g.Count > q)
      for (unsigned v = 0; v < 4U; ++v)
        if ((v % 2U == 0U) == bottom) g.Colors[q * 16U + v * 4U + 3U] = 0.0F;
  }
}

// Piece `q` of `source` without the part inside `obstacle`, its UVs and
// colours interpolated so the falloff is kept, not squeezed.
template <unsigned N, unsigned Capacity>
void ClipShadow(Geometry<Capacity> &out, const Geometry<N> &source, unsigned q, Rect obstacle) {
  const float *v = source.Positions.data() + q * 12U;
  const Rect b{v[0], v[4], v[6], v[1]};
  const float left = std::max(b.Left, obstacle.Left), right = std::min(b.Right, obstacle.Right);
  const float top = std::max(b.Top, obstacle.Top), bottom = std::min(b.Bottom, obstacle.Bottom);
  const auto add = [&](Rect r) {
    if (r.Right <= r.Left || r.Bottom <= r.Top || out.Count >= Capacity) return;
    const unsigned dst = out.Count;
    Add(out, r, 1.0F);
    for (unsigned i = 0; i < 4U; ++i) {
      const float x = (out.Positions[dst * 12U + i * 3U] - b.Left) / (b.Right - b.Left);
      const float y = (out.Positions[dst * 12U + i * 3U + 1U] - b.Top) / (b.Bottom - b.Top);
      const auto sample = [&](const auto &values, unsigned stride, unsigned c) {
        const float *a = values.data() + q * 4U * stride;
        return (a[stride + c] * (1.0F - x) + a[3U * stride + c] * x) * (1.0F - y) + (a[c] * (1.0F - x) + a[2U * stride + c] * x) * y;
      };
      for (unsigned c = 0; c < 2U; ++c) out.Uvs[dst * 8U + i * 2U + c] = sample(source.Uvs, 2U, c);
      for (unsigned c = 0; c < 4U; ++c) out.Colors[dst * 16U + i * 4U + c] = sample(source.Colors, 4U, c);
    }
  };
  if (left >= right || top >= bottom) {
    add(b);
    return;
  }
  add({b.Left, b.Top, left, b.Bottom});
  add({right, b.Top, b.Right, b.Bottom});
  add({left, b.Top, right, top});
  add({left, bottom, right, b.Bottom});
}

// A page rectangle (its native units) in upper-screen units with a part's
// pose: the routed view's kScale and kOffsetY.
inline Rect ToTop(Rect b, const SariaPause::Pose &p = {0.0F, 0.0F, 1.0F}) {
  using SariaPause::kOffsetY, SariaPause::kScale;
  return {200.0F + (b.Left - 160.0F) * kScale * p.Scale + p.X, 120.0F + (b.Top - 120.0F) * kScale * p.Scale + kOffsetY + p.Y,
          200.0F + (b.Right - 160.0F) * kScale * p.Scale + p.X,
          120.0F + (b.Bottom - 120.0F) * kScale * p.Scale + kOffsetY + p.Y};
}
// The other way, for a vertex: what the routed view draws at (x, y).
inline std::array<float, 2> ToPage(float x, float y) {
  using SariaPause::kOffsetY, SariaPause::kScale;
  return {160.0F + (x - 200.0F) / kScale, 120.0F + (y - 120.0F - kOffsetY) / kScale};
}
template <unsigned N> void ToPage(Geometry<N> &g) {
  for (unsigned i = 0; i < g.Count * 4U; ++i) {
    const auto p = ToPage(g.Positions[i * 3U], g.Positions[i * 3U + 1U]);
    g.Positions[i * 3U] = p[0], g.Positions[i * 3U + 1U] = p[1];
  }
}

// Gear's two green panels (gear_panel.h boxes), each ringed, the ring's
// pieces cut where the other panel covers them. `alpha` the panels' fade,
// `motion` the slide's X.
template <unsigned N> void GearPanels(Geometry<N> &g, const SariaPause::Layout &l, float alpha, float motion) {
  const std::array<SariaPause::GearPanelRect, 2> poses{l.GearPanel, l.GearPanelLower};
  std::array<Rect, 2> boxes{};
  for (unsigned i = 0; i < 2U; ++i) {
    const auto &p = poses[i];
    boxes[i] = {200.0F - 128.0F * p.Width + p.X + motion, 122.0F - 75.2F * p.Height + p.Y,
                200.0F + 128.0F * p.Width + p.X + motion, 122.0F + 75.2F * p.Height + p.Y};
  }
  for (unsigned i = 0; i < 2U; ++i) {
    Geometry<8> ring;
    Perimeter(ring, boxes[i], kDepth * SariaPause::ShadowWidth(l.GearShadows[i]) * SariaPause::kScale,
              SariaPause::ShadowOpacity(l.GearShadows[i]) * alpha);
    for (unsigned q = 0; q < ring.Count; ++q) ClipShadow(g, ring, q, boxes[1U - i]);
  }
}

// The bottom gradient across [left, right]: transparent at its top, cut
// where the brown panel covers it. `visibility` the slide's progress.
template <unsigned N>
void BottomGradient(Geometry<N> &g, const SariaPause::Layout &l, float left, float right, float visibility, Rect panel) {
  const float height = std::clamp(l.BottomGradientHeight, 1.0F, 240.0F);
  Geometry<1> gradient;
  Add(gradient, {left, 240.0F - height, right, 240.0F}, l.BottomGradientOpacity * std::clamp(visibility, 0.0F, 1.0F),
      false, true);
  if (gradient.Count == 0U) return;
  gradient.Colors[7] = gradient.Colors[15] = 0.0F; // the top vertices
  ClipShadow(g, gradient, 0U, panel);
}

// The brown panel's shade and right-edge shadow.
template <unsigned N> void BrownPanel(Geometry<N> &g, const SariaPause::Layout &l, Rect panel) {
  if (panel.Right <= panel.Left || panel.Bottom <= panel.Top) return;
  const float depth = kDepth * SariaPause::ShadowWidth(l.BackgroundShadow) * l.Parts[SariaPause::Background].Scale;
  Add(g, {panel.Right, panel.Top, panel.Right + depth, panel.Bottom}, SariaPause::ShadowOpacity(l.BackgroundShadow), true);
  Add(g, panel, l.BackgroundDarkness, false, true);
}

// The header's shadow under its bottom edge at `y`, across [left, right].
inline Geometry<1> HeaderShadow(const SariaPause::Layout &l, float y, float left, float right) {
  Geometry<1> g;
  Add(g, {left, y, right, y + kDepth * SariaPause::ShadowWidth(l.HeaderShadow)}, SariaPause::ShadowOpacity(l.HeaderShadow));
  ToPage(g);
  return g;
}

// The page tabs' soft copy (TabHook::Make): sixteen black copies of a
// stone's quad (its page-unit positions `p`, UVs and colours) on two rings
// about it, each at the strength's sixteenth root so together they reach it.
template <unsigned N>
void TabCopies(Geometry<N> &g, const std::array<float, 12> &p, const std::array<float, 8> &uv,
               const std::array<float, 16> &color, const SariaPause::TabShadow &shadow) {
  const auto safe = [](float v, float lo, float hi, float fallback) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
  };
  const float radius = safe(shadow.Softness, 0.5F, 12.0F, 3.0F), ox = safe(shadow.X, -12.0F, 12.0F, 0.0F);
  const float oy = safe(shadow.Y, -12.0F, 12.0F, 1.0F), strength = safe(shadow.Strength, 0.0F, 1.0F, 0.5F);
  if (strength == 0.0F) return;
  const float weight = 1.0F - std::pow(1.0F - strength, 1.0F / 16.0F);
  constexpr std::array<std::array<float, 2>, 8> directions{{{1, 0},
                                                            {0.7071068F, 0.7071068F},
                                                            {0, 1},
                                                            {-0.7071068F, 0.7071068F},
                                                            {-1, 0},
                                                            {-0.7071068F, -0.7071068F},
                                                            {0, -1},
                                                            {0.7071068F, -0.7071068F}}};
  for (const float ring : {0.5F, 1.0F})
    for (const auto &d : directions) {
      if (g.Count == N) return;
      const unsigned at = g.Count++;
      std::copy(uv.begin(), uv.end(), g.Uvs.begin() + at * 8U);
      for (unsigned i = 0; i < 4U; ++i) {
        // Offsets in upper-screen units, the positions in page units.
        g.Positions[at * 12U + i * 3U] = p[i * 3U] + (ox + d[0] * radius * ring) / SariaPause::kScale;
        g.Positions[at * 12U + i * 3U + 1U] = p[i * 3U + 1U] + (oy + d[1] * radius * ring) / SariaPause::kScale;
        g.Positions[at * 12U + i * 3U + 2U] = 0.0F;
        // Black: the texture's alpha keeps the stone's exact contour.
        for (unsigned c = 0; c < 3U; ++c) g.Colors[at * 16U + i * 4U + c] = 0.0F;
        g.Colors[at * 16U + i * 4U + 3U] = std::clamp(color[i * 4U + 3U], 0.0F, 1.0F) * weight;
      }
    }
}

} // namespace Oot3dNativeGame::SariaPauseShadow
