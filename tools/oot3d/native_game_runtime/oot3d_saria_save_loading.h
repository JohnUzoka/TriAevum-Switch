// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface: its throbber while a save is written. Ported from
// SariaUI's save_loading.h and loading_icon_assets.h (tgacquin/oot3d-sariaui
// 40703bf5, GPL-2.0-or-later). The art is the game's own loading icon,
// misc/throbber.ctxb (64x64 RGBA4, read from the player's RomFS at start;
// nothing bundled): its three staggered triangle layers pulse over one
// rectangle where the game puts its own icon on the upper screen, a guest UI
// mesh (oot3d_guest_ui_mesh.h) with SariaUI's fade in (80 ms) while the
// menu writes and out (100 ms) after. The save menu (oot3d_saria_pause.h)
// draws it in its routed page pass, the Game Over menu (oot3d_saria_death.h)
// after its routed parts.
//
// SariaUI places it at the anchor the game's top-screen loading icon last
// had (its HUD site 5); here at that icon's usual place (380, 220, half 8)
// with the HUD layout's LoadingIcon pose.

#include "oot3d_guest_ui_mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace Oot3dNativeGame::SariaSaveLoading {

using U32 = std::uint32_t;
inline constexpr unsigned kWidth = 64U, kHeight = 64U;
inline constexpr unsigned kFormat = 4U;  // RGBA4
using Geometry = GuestUi::QuadGeometry<3>;
using Mesh = GuestUi::Mesh<Geometry, kWidth, kHeight, kFormat>;
inline constexpr std::string_view kRomFsPath = "misc/throbber.ctxb";

// loading_icon_assets.h MakePixels: the ctxb's single RGBA4 level as the
// texture's words; empty for any other file.
inline std::vector<U32> MakePixels(std::span<const std::uint8_t> source) {
  const auto le32 = [&](std::size_t at) {
    return U32(source[at]) | U32(source[at + 1U]) << 8 | U32(source[at + 2U]) << 16 | U32(source[at + 3U]) << 24;
  };
  if (source.size() != 72U + kWidth * kHeight * 2U || le32(0) != 0x62787463U || le32(4) != source.size() ||
      le32(8) != 1U || le32(20) != 72U || le32(44) != (kWidth | (kHeight << 16)) || le32(48) != 0x80336752U)
    return {};
  std::vector<U32> out(kWidth * kHeight / 2U);
  for (std::size_t i = 0; i < out.size(); ++i) out[i] = le32(72U + 4U * i);
  return out;
}

struct Pose {
  float X = 0.0F, Y = 0.0F, Scale = 1.0F;
};
struct Anchor {
  float X = 380.0F, Y = 220.0F, Half = 8.0F;
};

// loading_icon_assets.h Draw: the three layers over one rectangle (upper
// screen units), each pulsing once per 0.4 s (24 ticks at 60 Hz, a third
// apart), at `opacity`.
inline Geometry Draw(std::int64_t nowUs, float opacity, Pose pose, Anchor base = {}) {
  if (!std::isfinite(pose.Scale) || pose.Scale <= 0.0F) pose = {};
  const bool large = base.Half > 8.0F;
  constexpr std::array<std::array<float, 2>, 3> small{{{0, 48}, {16, 48}, {16, 32}}};
  constexpr std::array<std::array<float, 2>, 3> big{{{32, 32}, {0, 0}, {32, 0}}};
  constexpr std::array<float, 3> phases{8, 0, 16};
  const float size = large ? 32.0F : 16.0F, half = base.Half * pose.Scale;
  Geometry g;
  for (unsigned i = 0; i < 3U; ++i) {
    const auto uv = (large ? big : small)[i];
    g.Add(base.X + pose.X - half, base.Y + pose.Y - half, 2.0F * half, 2.0F * half, (uv[0] + 0.5F) / 64.0F,
          (uv[1] + size - 0.5F) / 64.0F, (uv[0] + size - 0.5F) / 64.0F, (uv[1] + 0.5F) / 64.0F);
    float a = std::fmod(float(double(std::max<std::int64_t>(nowUs, 0)) * 0.00006) + phases[i], 24.0F) * 0.125F;
    if (a >= 1.0F) a = 2.0F - a;
    a = std::max(a, 0.0F) * std::clamp(opacity, 0.0F, 1.0F);
    for (unsigned v = 0; v < 4U; ++v) g.Colors[i * 16U + v * 4U + 3U] = a;
  }
  return g;
}

// save_loading.h Fade: in while busy, out after, restarting for another
// menu or after a pause of over 250 ms; smoothstep.
struct Fade {
  U32 Owner = 0U;
  std::int64_t Last = 0;
  float Opacity = 0.0F;
  float Advance(std::int64_t now, U32 owner, bool visible, bool busy) {
    if (!visible || owner == 0U) {
      Owner = 0U, Last = now, Opacity = 0.0F;
      return 0.0F;
    }
    if (Owner != owner || now < Last || now - Last > 250000) Owner = owner, Last = now, Opacity = 0.0F;
    const float dt = std::clamp(float(now - Last) / 1000000.0F, 0.0F, 0.1F);
    Last = now;
    Opacity = std::clamp(Opacity + (busy ? dt / 0.08F : -dt / 0.10F), 0.0F, 1.0F);
    return Opacity * Opacity * (3.0F - 2.0F * Opacity);
  }
};

// One menu's throbber: SetArt at start, then Begin each frame from a hook
// whose native calls return to `returnPc` (Resume there while Pending).
class Throbber {
public:
  void SetArt(std::vector<U32> pixels, Pose pose) {
    mPixels = std::move(pixels);
    mPose = pose;
  }
  bool HasArt() const noexcept { return !mPixels.empty(); }
  const std::vector<U32> &Pixels() const noexcept { return mPixels; }
  Pose ArtPose() const noexcept { return mPose; }
  bool Pending() const noexcept { return mMesh.Pending(); }
  bool Drawing() const noexcept { return mMesh.Drawing(); }
  // The fade for this frame; the first call's pc when it shows (the
  // registers are then the call's), else nothing. `source`: a native model
  // whose material the mesh borrows.
  template <typename M>
  std::optional<U32> Begin(M &m, oot3d::recomp::a32::GuestState &state, U32 returnPc, std::int64_t nowUs, U32 owner,
                           bool visible, bool busy, U32 source) {
    const float opacity = mFade.Advance(nowUs, owner, visible, busy);
    if (opacity <= 0.0F || !HasArt()) return std::nullopt;
    return mMesh.Begin(m, state, returnPc, Draw(nowUs, 0.8F * opacity, mPose), mPixels, source);
  }
  template <typename M> std::optional<U32> Resume(M &m, oot3d::recomp::a32::GuestState &state) {
    return mMesh.Resume(m, state);
  }
  float Opacity() const noexcept { return mFade.Opacity; }
  void Forget() noexcept {
    mMesh.Forget();
    mFade = {};
  }

private:
  std::vector<U32> mPixels;
  Pose mPose{};
  Fade mFade{};
  Mesh mMesh;
};

} // namespace Oot3dNativeGame::SariaSaveLoading
