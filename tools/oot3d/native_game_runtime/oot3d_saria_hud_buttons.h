// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_hud.h): its own B, X, Y, I and II bubbles,
// their letters and B's sword, drawn by the game as guest UI meshes
// (oot3d_guest_ui_mesh.h). Ported from SariaUI's hud_buttons.h
// (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later):
//  - bubbles: the native A tile of hud_all00 (its lower half mirrored, no
//    letter) for X/Y/I/II and the native B tile for B, with A's material;
//  - letters: menu_cursor00's X, Y, I and II cells, from the game's resident
//    copy of that texture (SariaUI reads the RomFS file);
//  - sword: the lower-screen HUD's B sword quad (35) with that HUD's texture.
// The item icons and ammo counts in the bubbles stay the Single Screen
// HUD's, moved onto them (RelocateSariaHudControls), drawn above.
//
// SariaUI starts this at its HUD site 4 (USA 0x002FEA38, the render queue's
// pass draw) for pass 5. Here: the HUD draw's entry (the caller's hook pc,
// EUR 0x0042B9F4, a block start), which every call returns to: its draws
// then belong to the HUD's UI view (oot3d_native_pica_composition), which
// places them in the same frame as A and the host HUD. Drawn from the pass
// draw, outside that view, they were placed as scene draws (stretched to
// 16:9) and sat right of the icons on the console.

#include "oot3d_guest_ui_mesh.h"
#include "oot3d_saria_hud_layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace Oot3dNativeGame::SariaHudButtons {

using GuestUi::U32;

inline constexpr U32 kMain = 0x0050AF34U, kAction = 0x004FC648U;
// RendererTextureDescriptor_GetBuiltin's CTXB sources; menu_cursor00 is
// slot 13 (UiPauseSharedTextureSlot::Cursor), its pixels at +0x4C.
inline constexpr U32 kBuiltinCtxbSources = 0x0055B490U, kCursorSlot = 13U;

using CircleGeometry = GuestUi::QuadGeometry<9>;
using LetterGeometry = GuestUi::QuadGeometry<4>;
using SwordGeometry = GuestUi::QuadGeometry<1>;
using Sampler = std::array<U32, 0x60U / 4U>;

inline bool ValidPose(const SariaHud::Pose &p) {
  return std::isfinite(p.X) && std::isfinite(p.Y) && std::isfinite(p.Scale) && p.Scale > 0.0F && p.Scale <= 16.0F &&
         std::abs(p.X) <= 1000.0F && std::abs(p.Y) <= 1000.0F;
}

// hud_buttons.h ButtonPose: nothing for a hidden button or a native B.
inline std::optional<SariaHud::Pose> ButtonPose(const SariaHud::ButtonLayout &l, unsigned i, bool nativeB) {
  const auto &button = l.Buttons[i];
  if (!button.Enabled || !ValidPose(button.Placement) || (i == SariaHud::B && nativeB)) return std::nullopt;
  if (i == SariaHud::B) return button.Placement;
  if (!std::isfinite(l.ItemScale) || l.ItemScale < 0.1F || l.ItemScale > 4.0F || !std::isfinite(l.ItemX) ||
      !std::isfinite(l.ItemY))
    return std::nullopt;
  return SariaHud::ItemPose(l, i, SariaHud::ItemPivot(l));
}

struct Geometry {
  CircleGeometry Circles;
  LetterGeometry Letters;
};

// hud_buttons.h MakeGeometry: the bubbles in screen units (A's projection)
// with hud_all00 UVs (bottom-up), the letters with menu_cursor00 UVs.
inline Geometry MakeGeometry(const SariaHud::ButtonLayout &l, float alpha, bool nativeB) {
  Geometry out;
  if (!std::isfinite(alpha) || alpha <= 0.0F) return out;
  for (unsigned i = 0; i < SariaHud::ButtonCount; ++i) {
    const auto pose = ButtonPose(l, i, nativeB);
    if (!pose) continue;
    const auto p = *pose;
    const float size = SariaHud::BubbleWidth(i) * p.Scale, left = p.X - size / 2.0F,
                top = p.Y - size * SariaHud::kBubbleAspectY / 2.0F;
    if (i == SariaHud::B) {
      out.Circles.Add(left, top, size, size * SariaHud::kBubbleAspectY, 16.5F / 256.0F, 246.5F / 256.0F,
                      63.5F / 256.0F, 200.5F / 256.0F);
      continue;
    }
    // The native A tile (64,0) 38x38: its lower half reflected upward hides
    // the letter.
    const float half = size * SariaHud::kBubbleAspectY / 2.0F;
    constexpr float u0 = 64.5F / 256.0F, u1 = 101.5F / 256.0F, middle = 237.0F / 256.0F, bottom = 218.5F / 256.0F;
    out.Circles.Add(left, top, size, half, u0, bottom, u1, middle);
    out.Circles.Add(left, p.Y, size, half, u0, middle, u1, bottom);
    if (ValidPose(l.ItemLabels)) {
      const float tx = (i == SariaHud::X || i == SariaHud::I) ? 64.0F : 80.0F;
      const float ty = (i == SariaHud::X || i == SariaHud::Y) ? 48.0F : 32.0F;
      const auto &label = l.ItemLabels;
      const float labelSize = 16.0F * p.Scale * label.Scale;
      out.Letters.Add(p.X + label.X * p.Scale - labelSize / 2.0F, p.Y + (-11.0F + label.Y) * p.Scale - labelSize / 2.0F,
                      labelSize, labelSize, (tx + 0.5F) / 128.0F, (128.0F - ty - 0.5F) / 128.0F, (tx + 15.5F) / 128.0F,
                      (128.0F - ty - 15.5F) / 128.0F);
    }
  }
  const float a = std::clamp(alpha, 0.0F, 1.0F);
  for (unsigned i = 0; i < out.Circles.Count * 16U; ++i) out.Circles.Colors[i] = i % 4U == 3U ? a : 1.0F;
  for (unsigned i = 0; i < out.Letters.Count * 16U; ++i) out.Letters.Colors[i] = i % 4U == 3U ? a : 1.0F;
  return out;
}

template <typename M> bool ReadFloats(M &m, U32 address, float *values, unsigned count) {
  if (!GuestUi::Pointer(address, count * 4U)) return false;
  for (unsigned i = 0; i < count; ++i) {
    const auto word = GuestUi::Read(m, address + i * 4U);
    if (!word) return false;
    values[i] = std::bit_cast<float>(*word);
    if (!std::isfinite(values[i])) return false;
  }
  return true;
}

// hud_buttons.h IconQuad: a native sprite's fresh source rectangle, UVs and
// colours, fitted into a bubble.
template <typename M>
SwordGeometry IconQuad(M &m, U32 helper, unsigned quad, const SariaHud::Pose &p, float size, float alpha,
                       const SariaHud::Pose &item) {
  SwordGeometry g;
  if (!ValidPose(item)) return g;
  const auto count = GuestUi::Read(m, helper);
  if (!count || *count > 256U || quad >= *count) return g;
  std::array<float, 12> positions{};
  if (!ReadFloats(m, GuestUi::Read(m, helper + 0xCU).value_or(0U) + quad * 48U, positions.data(), 12U) ||
      !ReadFloats(m, GuestUi::Read(m, helper + 0x14U).value_or(0U) + quad * 32U, g.Uvs.data(), 8U) ||
      !ReadFloats(m, GuestUi::Read(m, helper + 0x18U).value_or(0U) + quad * 64U, g.Colors.data(), 16U))
    return {};
  const float left = std::min({positions[0], positions[3], positions[6], positions[9]});
  const float right = std::max({positions[0], positions[3], positions[6], positions[9]});
  const float top = std::min({positions[1], positions[4], positions[7], positions[10]});
  const float bottom = std::max({positions[1], positions[4], positions[7], positions[10]});
  const float u0 = std::min({g.Uvs[0], g.Uvs[2], g.Uvs[4], g.Uvs[6]}), u1 = std::max({g.Uvs[0], g.Uvs[2], g.Uvs[4], g.Uvs[6]});
  const float v0 = std::min({g.Uvs[1], g.Uvs[3], g.Uvs[5], g.Uvs[7]}), v1 = std::max({g.Uvs[1], g.Uvs[3], g.Uvs[5], g.Uvs[7]});
  // Empty slots collapse their UVs.
  if (right <= left || bottom <= top || u1 <= u0 || v1 <= v0) return {};
  const float scale = size * p.Scale * item.Scale / std::max(right - left, bottom - top);
  for (unsigned v = 0; v < 12U; v += 3U) {
    g.Positions[v] = p.X + item.X * p.Scale + (positions[v] - (left + right) / 2.0F) * scale;
    g.Positions[v + 1U] = p.Y + (5.0F + item.Y) * p.Scale + (positions[v + 1U] - (top + bottom) / 2.0F) * scale;
    g.Positions[v + 2U] = 0.0F;
  }
  for (unsigned c = 3U; c < 16U; c += 4U) g.Colors[c] = std::clamp(g.Colors[c], 0.0F, 1.0F) * std::clamp(alpha, 0.0F, 1.0F);
  g.Count = 1U;
  return g;
}

template <typename M> std::optional<Sampler> ReadSampler(M &m, U32 model) {
  if (!GuestUi::Pointer(model, 0x1E4U) || !GuestUi::Is(m, model, GuestUi::kBoardModelVtable)) return std::nullopt;
  const U32 mesh = GuestUi::Read(m, model + 4U).value_or(0U);
  if (!GuestUi::Pointer(mesh, 0x19CU)) return std::nullopt;
  Sampler sampler{};
  for (U32 i = 0; i < sampler.size(); ++i) {
    const auto value = GuestUi::Read(m, mesh + 0x13CU + i * 4U);
    if (!value) return std::nullopt;
    sampler[i] = *value;
  }
  return sampler;
}

// The game's menu_cursor00 (128x128 RGBA4): its texture words, or nothing
// while it is not loaded.
template <typename M> std::optional<U32> CursorTexture(M &m) {
  const U32 source = GuestUi::Read(m, kBuiltinCtxbSources + kCursorSlot * 4U).value_or(0U);
  if (!GuestUi::Pointer(source, 0x50U)) return std::nullopt;
  // +0x2C: width, height (halfwords); +0x30: PICA format and type.
  if (GuestUi::Read(m, source + 0x2CU) != (128U | (128U << 16)) || GuestUi::Read(m, source + 0x30U) != (0x6752U | (0x8033U << 16)))
    return std::nullopt;
  const U32 pixels = GuestUi::Read(m, source + 0x4CU).value_or(0U);
  if (!GuestUi::Pointer(pixels, 128U * 128U * 2U)) return std::nullopt;
  return pixels;
}

// hud_hooks.h NativeBVisible: the native special B (horseback, minigames,
// or its quad 7 on screen) replaces the custom B.
template <typename M> bool NativeBVisible(M &m, bool usesBLayout) {
  const U32 helper = GuestUi::Read(m, kAction + 0x18U).value_or(0U);
  if (!GuestUi::Is(m, helper, 8U)) return false;
  if (usesBLayout) return true;
  std::array<float, 12> v{};
  if (!ReadFloats(m, GuestUi::Read(m, helper + 0x10U).value_or(0U) + 7U * 48U, v.data(), 12U)) return false;
  const float left = std::min({v[0], v[3], v[6], v[9]}), right = std::max({v[0], v[3], v[6], v[9]});
  const float top = std::min({v[1], v[4], v[7], v[10]}), bottom = std::max({v[1], v[4], v[7], v[10]});
  return right > left && bottom > top && left < 400.0F && right > 0.0F && top < 240.0F && bottom > 0.0F;
}

class Runtime {
public:
  // At `returnPc`, a block start every native call returns to. `alpha`: the
  // HUD's fade; `allowed`: the HUD is drawn (gameplay, no minigame HUD, no
  // Single Screen page over it). Returns the pc of the next native call, or
  // nothing (the block runs natively).
  template <typename M>
  std::optional<U32> Execute(M &m, oot3d::recomp::a32::GuestState &state, U32 returnPc,
                             const SariaHud::ButtonLayout &layout, float alpha, bool allowed, bool usesBLayout,
                             bool compiled) {
    if (Pending()) return Resume(m, state);
    if (!compiled) return std::nullopt;
    mDrawn = false;
    if (!allowed || !(alpha > 0.0F) || !GuestUi::CodeMatches(m)) return std::nullopt;
    const U32 helper = GuestUi::Read(m, kAction + 0x18U).value_or(0U);
    mSource = GuestUi::Read(m, kAction + 0x20U).value_or(0U);
    if (!GuestUi::Is(m, helper, 8U)) return std::nullopt;
    const bool nativeB = NativeBVisible(m, usesBLayout);
    const auto geometry = MakeGeometry(layout, alpha, nativeB);
    mLetters = geometry.Letters;
    // 0x00444CE0 picks the equipped sword (broken knife, Biggoron's too).
    mSword = {};
    if (const auto b = ButtonPose(layout, SariaHud::B, nativeB); b && layout.ShowItems) {
      const U32 main = GuestUi::Read(m, kMain + 4U).value_or(0U);
      if (GuestUi::Is(m, main, 92U)) mSword = IconQuad(m, main, 35U, *b, 30.0F, alpha, layout.ItemIcons);
      SqueezeSword();
    }
    mSwordSampler = ReadSampler(m, GuestUi::Read(m, kMain + 0xCU).value_or(0U));
    mSwordMesh.OverrideSampler(mSwordSampler);
    // The letters' texture: the resident cursor atlas (read again when it moves).
    mLettersReady = false;
    if (const auto cursor = CursorTexture(m); cursor && mLetters.Count != 0U) {
      if (*cursor != mCursorAddress || mCursorPixels.empty()) {
        mCursorPixels.assign(128U * 128U / 2U, 0U);
        bool read = true;
        for (U32 i = 0; i < mCursorPixels.size() && read; ++i) {
          const auto word = GuestUi::Read(m, *cursor + i * 4U);
          read = word.has_value();
          mCursorPixels[i] = word.value_or(0U);
        }
        mCursorAddress = read ? *cursor : 0U;
        if (!read) mCursorPixels.clear();
      }
      mLettersReady = !mCursorPixels.empty();
    }
    mReturnPc = returnPc;
    mDrawing = true;
    if (geometry.Circles.Count != 0U)
      if (const auto exit = mCircles.Begin(m, state, mReturnPc, geometry.Circles, {}, mSource)) return exit;
    return BeginSword(m, state);
  }

  bool Pending() const noexcept { return mCircles.Pending() || mSwordMesh.Pending() || mLetterMesh.Pending(); }
  // A sideways Joy-Con's shift layer turns B's sword out (TopScreenShiftFlip):
  // its width from the next draw on, 0 hiding it.
  void SetSwordWidth(float width) noexcept { mSwordWidth = std::clamp(width, 0.0F, 1.0F); }
  // The bubbles were drawn in the last pass-5 draw (the Single Screen
  // circles and letters are hidden only then).
  bool Drawn() const noexcept { return mDrawn; }
  std::uint64_t Frames() const noexcept { return mFrames; }
  std::uint64_t Failures() const noexcept {
    return mCircles.Failures() + mSwordMesh.Failures() + mLetterMesh.Failures();
  }
  void Forget() {
    mCircles.Forget();
    mSwordMesh.Forget();
    mLetterMesh.Forget();
    mCursorPixels.clear();
    mCursorAddress = 0U;
    mDrawing = mDrawn = false;
  }

private:
  void SqueezeSword() noexcept {
    if (mSword.Count == 0U || mSwordWidth >= 1.0F) return;
    if (mSwordWidth <= 0.0F) {
      mSword = {};
      return;
    }
    const float centre = (std::min({mSword.Positions[0], mSword.Positions[3], mSword.Positions[6], mSword.Positions[9]}) +
                          std::max({mSword.Positions[0], mSword.Positions[3], mSword.Positions[6], mSword.Positions[9]})) *
                         0.5F;
    for (unsigned v = 0; v < 12U; v += 3U) mSword.Positions[v] = centre + (mSword.Positions[v] - centre) * mSwordWidth;
  }
  template <typename M> std::optional<U32> Resume(M &m, oot3d::recomp::a32::GuestState &state) {
    if (mCircles.Pending()) {
      if (const auto exit = mCircles.Resume(m, state)) return exit;
      return BeginSword(m, state);
    }
    if (mSwordMesh.Pending()) {
      if (const auto exit = mSwordMesh.Resume(m, state)) return exit;
      return BeginLetters(m, state);
    }
    if (mLetterMesh.Pending()) {
      if (const auto exit = mLetterMesh.Resume(m, state)) return exit;
    }
    return End();
  }
  template <typename M> std::optional<U32> BeginSword(M &m, oot3d::recomp::a32::GuestState &state) {
    if (mCircles.Drew()) mDrawn = true;
    if (mSword.Count != 0U && mSwordSampler)
      if (const auto exit = mSwordMesh.Begin(m, state, mReturnPc, mSword, {}, mSource)) return exit;
    return BeginLetters(m, state);
  }
  template <typename M> std::optional<U32> BeginLetters(M &m, oot3d::recomp::a32::GuestState &state) {
    if (mLettersReady)
      if (const auto exit = mLetterMesh.Begin(m, state, mReturnPc, mLetters, mCursorPixels, mSource)) return exit;
    return End();
  }
  std::optional<U32> End() {
    if (mDrawing) ++mFrames;
    mDrawing = false;
    return std::nullopt;
  }

  GuestUi::Mesh<CircleGeometry, 1U, 1U, 0U, true> mCircles;
  GuestUi::Mesh<SwordGeometry, 1U, 1U, 0U, true> mSwordMesh;
  GuestUi::Mesh<LetterGeometry, 128U, 128U, 4U> mLetterMesh;
  LetterGeometry mLetters{};
  SwordGeometry mSword{};
  std::optional<Sampler> mSwordSampler;
  std::vector<U32> mCursorPixels;
  U32 mCursorAddress = 0U, mSource = 0U, mReturnPc = 0U;
  bool mLettersReady = false, mDrawing = false, mDrawn = false;
  float mSwordWidth = 1.0F;
  std::uint64_t mFrames = 0U;
};

} // namespace Oot3dNativeGame::SariaHudButtons
