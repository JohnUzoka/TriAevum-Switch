// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the save menu. Ported from
// SariaUI's save_menu.h, save_quit_backdrop.h and stone_focus.h, with the
// [SaveMenu] layout its presentation.ini ships (tgacquin/oot3d-sariaui
// 40703bf5, GPL-2.0-or-later), to the EUR code (the save controller and
// every data address are where the USA build has them).
//
// The save menu is a page of PauseUi_Draw: under SariaUI it is routed to the
// upper screen with the pause pages (oot3d_saria_pause.h), over the frozen
// gameplay at 0.8 of its size, and each of its parts is moved in its fresh
// vertex upload (CopyPositions): the prompt box, the Save / Don't Save
// stones (the selected one grows 5%), the parked native widgets hidden and
// the B Back and Options buttons hidden (the prompts are host UI). One dark
// rectangle replaces the brown background and the native fullscreen tint;
// on Quit it continues into the scene's blackout (QuitBackdrop). The
// stones rise and fade in on the native opening clock (CurrentAnimation).

#include "oot3d_guest_ui_mesh.h"
#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace Oot3dNativeGame::SariaSave {

using U32 = std::uint32_t;
inline constexpr U32 kOwner = 0x0050A508U;     // the save menu controller
inline constexpr U32 kUi = 0x005043D4U;
inline constexpr U32 kMain = 0x0050AF34U;      // the pause menu's main state (+0x34)
inline constexpr U32 kSceneFade = 0x00588E3CU;
inline constexpr U32 kQueue = 0x005C0BA8U;     // the render queue (hud_fade.h Queue)
inline constexpr U32 kModelVtable = 0x004EBD60U;
// The quit backdrop's model update (save_quit_backdrop.h at its 0x00300624,
// mid-block here): hooked at the function's entry, before its push.
inline constexpr U32 kQuitUpdatePc = 0x00300620U;
// The queue's fullscreen rectangle (a pointer to four floats: RGBA).
inline constexpr U32 kFullscreenRect = 0x003339E8U;
// pause_header.h Backdrop: the pause's native fullscreen tint is this call
// (its 0x0041EBE8, `bl 0x003339E8`, mid-block here); seen at the callee's
// entry by its return address.
inline constexpr U32 kNativeTintReturn = 0x0041EC10U;
inline constexpr std::array<U32, 2> kHookPcs{kQuitUpdatePc, kFullscreenRect};

struct CodeWord {
  U32 Address;
  U32 Word;
};
// The EUR words assumed (hud_fade.h's quad pool and rectangle words, the
// quit update and the tint call; save controller literal at 0x0043AE94).
inline constexpr std::array<CodeWord, 13> kCode{{
    {0x002D3F2CU, 0xE92D43F0U},
    {0x002D3F84U, 0xE59140F4U},
    {0x002D3FFCU, 0xE28400F0U},
    {0x002D4004U, 0xE880100EU},
    {0x003339E8U, 0xE52DE004U},
    {0x00333A00U, 0xE3510006U},
    {0x003008D4U, kQueue},
    {0x00300620U, 0xE92D4FF7U},
    {0x00300624U, 0xE1A07000U},
    {0x0041EC0CU, 0xEBFC5375U},
    {0x0041EC10U, 0xE28DD03CU},
    {0x0041EC1CU, kUi},
    {0x0043AE94U, kOwner},
}};

enum Part : unsigned { DontSave, Save, Prompt, Back, Options, OptionsItems, HelpMessage, Cancel, Okay, CardWarning, Count };
inline constexpr std::array<std::array<float, 2>, Count> kAnchors{{
    {96, 120}, {224, 120}, {160, 24}, {28, 220}, {160, 220}, {160, 120}, {200, 195}, {52, 220}, {268, 220}, {160, 204}}};
struct Pose {
  float X = 0.0F, Y = 0.0F, Scale = 1.0F;
};
struct Layout {
  std::array<Pose, Count> Parts{};
  float Darkness = 0.45F;
  bool HideHeader = false;
  std::array<Pose, 2> Prompts{};  // "A Select" (0) and "B Back" (1)
  bool FocusGrow = true;           // file_select.h stones\focus_grow
  float FocusSeconds = 0.1F;
};
// presentation.ini [SaveMenu] and [FileSelect] stones\focus_*.
inline Layout DefaultLayout() {
  Layout l;
  l.Parts[Back] = {0.0F, 99.0F, 0.1F};
  l.Parts[Cancel] = {10.8F, 99.8F, 1.2F};
  l.Parts[CardWarning] = {0.0F, 123.2F, 1.0F};
  l.Parts[DontSave] = {0.0F, -12.7F, 0.91F};
  l.Parts[HelpMessage] = {-11.7F, 126.3F, 0.66F};
  l.Parts[Okay] = {-7.2F, 102.5F, 1.2F};
  l.Parts[Options] = {-0.6F, -51.0F, 0.92F};
  l.Parts[OptionsItems] = {1.8F, -7.0F, 0.8F};
  l.Parts[Prompt] = {0.0F, 0.0F, 0.84F};
  l.Parts[Save] = {0.0F, -12.7F, 0.91F};
  l.Darkness = 0.45F;
  l.HideHeader = true;
  l.Prompts = {Pose{338.8F, -9.4F, 0.7F}, Pose{67.0F, 2.6F, 0.7F}};
  return l;
}

inline bool Valid(const Pose &p) {
  return std::isfinite(p.X) && std::abs(p.X) <= 400.0F && std::isfinite(p.Y) && std::abs(p.Y) <= 240.0F &&
         std::isfinite(p.Scale) && p.Scale >= 0.1F && p.Scale <= 3.0F;
}

using GuestUi::Is;
using GuestUi::Pointer;
using GuestUi::Read;
template <typename M, std::size_t N> bool ReadFloats(M &m, U32 address, std::array<float, N> &values) {
  if (!Pointer(address, static_cast<U32>(N * 4U))) return false;
  for (std::size_t i = 0; i < N; ++i) {
    const auto word = Read(m, address + static_cast<U32>(i * 4U));
    if (!word) return false;
    values[i] = std::bit_cast<float>(*word);
    if (!std::isfinite(values[i])) return false;
  }
  return true;
}

// The menu's page (+0x28): 1 preparing, 2 the save question, 3 Options.
template <typename M> U32 Page(M &m) { return Read(m, kOwner + 0x28U).value_or(0U); }
template <typename M> U32 SubState(M &m) { return Read(m, kOwner + 0x24U).value_or(~0U); }
template <typename M> bool Active(M &m) {
  const U32 page = Page(m);
  return page >= 1U && page <= 3U;
}
// The return to the title after Quit: the controller is gone (state 16
// selected by Quit) while the scene fades out.
template <typename M> bool QuitTransition(M &m) {
  if (!Is(m, kOwner + 0x28U, 0U) || !Is(m, kOwner + 0x24U, 16U) || !Is(m, kSceneFade, 1U)) return false;
  const U32 play = Read(m, kUi + 0xCU).value_or(0U);
  return Pointer(play, 0x5C78U) && (Read(m, play + 0x100U).value_or(0U) & 0xFFFFU) == 0x203U &&
         ((Read(m, play + 0x5C2CU).value_or(0U) >> 8) & 255U) == 20U &&
         ((Read(m, play + 0x5C74U).value_or(0U) >> 16) & 255U) == 2U;
}
template <typename M> bool BackdropActive(M &m) { return Active(m) || QuitTransition(m); }
template <typename M> bool OptionsActive(M &m) { return Page(m) == 3U; }
template <typename M> bool HideHeader(M &m, const Layout &l) {
  const U32 page = Page(m);
  return page == 3U || ((page == 1U || page == 2U || QuitTransition(m)) && l.HideHeader);
}

// save_menu.h CurrentAnimation, on the native clock (+0x2C, 8 ticks): the
// stones' and the prompt's opacity and the stones' rise.
struct Animation {
  float Buttons = 1.0F, Prompt = 1.0F, Rise = 0.0F;
};
inline float Ease(U32 tick) {
  const float t = std::clamp((float(tick) - 1.0F) / 8.0F, 0.0F, 1.0F);
  return 1.0F - (1.0F - t) * (1.0F - t) * (1.0F - t);
}
template <typename M> Animation CurrentAnimation(M &m) {
  const U32 page = Page(m);
  const float ease = Ease(Read(m, kOwner + 0x2CU).value_or(0U));
  if (page == 3U) {
    const U32 sub = Read(m, kOwner + 0x3CU).value_or(2U);
    if (sub == 1U) return {ease, ease, 18.0F * (1.0F - ease)};
    if (sub == 3U) return {1.0F - ease, 1.0F - ease, 18.0F * ease};
    return {};
  }
  if (page != 2U) return {};
  const U32 state = Read(m, kOwner + 0x24U).value_or(1U);
  if (state == 0U) return {ease, ease, 18.0F * (1.0F - ease)};
  if (state == 10U) return {ease, 1.0F, 18.0F * (1.0F - ease)};
  if (state == 2U || state == 15U || state == 14U) return {1.0F - ease, 1.0F - ease, 18.0F * ease};
  if (state == 7U || state == 8U) return {1.0F - ease, 1.0F, 18.0F * ease};
  if (state == 9U) return {0.0F, 1.0F, 18.0F};  // saving: the stones stay hidden
  return {};
}

// save_menu.h BackdropOpacity: one rectangle for the settled composite of
// the native tint (0.7) and the layout's darkness, fading with the prompt
// on opening and closing.
inline constexpr float kNativeBackdropAlpha = 0.7F;
template <typename M> float BackdropOpacity(M &m, const Layout &l) {
  const float darkness = std::isfinite(l.Darkness) ? std::clamp(l.Darkness, 0.0F, 1.0F) : 0.45F;
  const U32 page = Page(m);
  if (page == 1U) return 0.0F;  // controller preparation, before the prompt
  const float settled = 1.0F - (1.0F - kNativeBackdropAlpha) * (1.0F - darkness);
  const U32 state = SubState(m);
  if (page == 2U && (state == 0U || state == 2U)) return settled * CurrentAnimation(m).Prompt;
  return settled;
}
// pause_header.h Backdrop: the native tint is not drawn while the menu
// prepares (main state 14 before the controller starts) or while ours is.
template <typename M> bool SkipNativeTint(M &m, bool pauseActive) {
  return (pauseActive && Is(m, kMain + 0x34U, 14U) && Page(m) == 0U) || BackdropActive(m);
}

enum class InputPage : std::uint8_t { Hidden, Save, Options };
template <typename M> InputPage CurrentInputPage(M &m) {
  const U32 page = Page(m);
  if (page == 2U) {
    // Only these states have a selectable control (0x002E9768 parks the
    // cursor while opening, closing, saving and changing page).
    const U32 sub = Read(m, kOwner + 0x24U).value_or(0U);
    if (sub == 1U || (sub >= 3U && sub <= 6U) || (sub >= 11U && sub <= 13U)) return InputPage::Save;
  } else if (page == 3U) {
    const U32 sub = Read(m, kOwner + 0x3CU).value_or(1U);
    if (sub == 0U || sub == 2U || (sub >= 4U && sub <= 8U)) return InputPage::Options;
  }
  return InputPage::Hidden;
}
template <typename M> Part SelectedSaveControl(M &m) {
  if (Read(m, kOwner + 0x38U).value_or(0U) != 0U) return Options;
  return Read(m, kOwner + 0x34U).value_or(1U) != 0U ? Save : DontSave;
}
// The prompt's text models (the controller's two texts, +0x1C / +0x20).
template <typename M> std::optional<Part> PromptPart(M &m, U32 model) {
  for (U32 off : {0x1CU, 0x20U}) {
    const U32 text = Read(m, kOwner + off).value_or(0U);
    if (!Pointer(text, 0x4CU)) continue;
    const U32 kind = Read(m, text + 0x40U).value_or(0U);
    const unsigned count = kind == 2U ? 9U : kind == 3U ? 1U : 2U;
    for (unsigned i = 0; i < count; ++i)
      if (Is(m, text + 0x10U + 4U * i, model))
        return off == 0x20U && Page(m) == 2U && SubState(m) == 9U ? CardWarning : Prompt;
  }
  return std::nullopt;
}

// stone_focus.h: the selected stone grows 5% over FocusSeconds.
struct StoneFocus {
  std::array<float, 2> Amount{};  // DontSave, Save
  std::array<float, 2> Scale{1.0F, 1.0F};
  void Advance(const Layout &l, std::optional<Part> selected, float dt) {
    const float duration = std::isfinite(l.FocusSeconds) ? std::clamp(l.FocusSeconds, 0.0F, 0.3F) : 0.1F;
    const float step = duration > 0.0F ? dt / duration : 1.0F;
    for (unsigned i = 0; i < 2U; ++i) {
      const float t = l.FocusGrow ? std::clamp(Amount[i] + (selected == Part(i) ? step : -step), 0.0F, 1.0F) : 0.0F;
      Amount[i] = t;
      Scale[i] = 1.0F + 0.05F * t * t * (3.0F - 2.0F * t);
    }
  }
};

// save_menu.h ControlPose / Move / MoveControl: anchored about each part;
// the warning adds to the prompt's pose, the Options buttons to the
// Options controls'. X/Y are upper-screen units (/0.8 in the page's).
inline Pose ControlPose(Part part, const Layout &l, const std::array<float, 2> &focus) {
  if (part == Save || part == DontSave) {
    auto p = l.Parts[part];
    p.Scale *= focus[part];
    return p;
  }
  if (part != CardWarning) return l.Parts[part];
  const auto base = l.Parts[Prompt], extra = l.Parts[CardWarning];
  return {base.X + extra.X, base.Y + extra.Y + 0.8F * (kAnchors[CardWarning][1] - kAnchors[Prompt][1]) * (base.Scale - 1.0F),
          base.Scale * extra.Scale};
}
inline std::array<float, 2> Move(float x, float y, Part part, const Pose &p) {
  const auto a = kAnchors[part];
  return {a[0] + (x - a[0]) * p.Scale + p.X / 0.8F, a[1] + (y - a[1]) * p.Scale + p.Y / 0.8F};
}
constexpr bool OptionsButton(Part part) { return part == Cancel || part == Okay; }
constexpr bool RisingControl(Part part) { return part == Save || part == DontSave || part == Options; }
inline std::array<float, 2> MoveControl(float x, float y, Part part, const Layout &l, const std::array<float, 2> &focus) {
  if (!OptionsButton(part)) return Move(x, y, part, ControlPose(part, l, focus));
  const auto a = kAnchors[part];
  const auto center = Move(a[0], a[1], OptionsItems, l.Parts[OptionsItems]);
  const auto point = Move(x, y, OptionsItems, l.Parts[OptionsItems]);
  const auto p = l.Parts[part];
  return {center[0] + (point[0] - center[0]) * p.Scale + p.X / 0.8F, center[1] + (point[1] - center[1]) * p.Scale + p.Y / 0.8F};
}
// The atlas' fixed groups (78 quads), or the two labels (8 quads).
inline std::optional<Part> AtlasPart(unsigned q, bool labels) {
  if (labels) return q == 0U || (q >= 2U && q <= 4U) ? DontSave : Save;
  if (q < 6U || (q >= 22U && q <= 30U)) return Prompt;
  if ((q >= 6U && q <= 9U) || (q >= 34U && q <= 36U)) return Save;
  if ((q >= 10U && q <= 13U) || (q >= 31U && q <= 33U)) return DontSave;
  if ((q >= 15U && q <= 17U) || (q >= 37U && q <= 39U)) return Back;
  if ((q >= 18U && q <= 21U) || (q >= 40U && q <= 42U)) return Options;
  if ((q >= 64U && q <= 67U) || (q >= 72U && q <= 74U)) return Cancel;
  if ((q >= 68U && q <= 71U) || (q >= 75U && q <= 77U)) return Okay;
  if (q >= 43U && q < 64U) return OptionsItems;
  return std::nullopt;
}

// save_menu.h CopyPositions: the atlas (+0), labels (+0xC) or selection
// cursor ([+0x18]) mesh's fresh positions, written to `dst`.
template <typename M>
bool CopyPositions(M &m, const Layout &l, const std::array<float, 2> &focus, U32 mesh, U32 dst, U32 src, U32 bytes) {
  const bool atlas = Is(m, kOwner, mesh);
  const bool labels = Is(m, kOwner + 0xCU, mesh);
  const U32 cursor = Read(m, kOwner + 0x18U).value_or(0U);
  const bool selection = cursor != 0U && Is(m, cursor, mesh);
  if (!Active(m) || (!atlas && !labels && !selection) || bytes != (atlas ? 78U : 8U) * 48U || !Pointer(src, bytes) ||
      !Pointer(dst, bytes))
    return false;
  for (const auto &p : l.Parts)
    if (!Valid(p)) return false;
  std::vector<std::array<float, 12>> quads(bytes / 48U);
  for (unsigned q = 0; q < quads.size(); ++q)
    if (!ReadFloats(m, src + q * 48U, quads[q])) return false;
  for (U32 off = 0; off < bytes; off += 4U)
    if (!Read(m, dst + off)) return false;
  const auto page = CurrentInputPage(m);
  const U32 state = Page(m), sub = Read(m, kOwner + 0x24U).value_or(1U);
  const auto animation = CurrentAnimation(m);
  const U32 helper = Read(m, kOwner + (atlas ? 8U : 0x14U)).value_or(0U);
  const U32 offsets = Read(m, helper + 0x1CU).value_or(0U);
  for (unsigned q = 0; q < quads.size(); ++q) {
    std::optional<Part> part;
    if (selection) {
      if (page == InputPage::Save) part = SelectedSaveControl(m);
      else if (page == InputPage::Options) {
        const U32 row = Read(m, kOwner + 0x30U).value_or(0U);
        part = row == 3U ? Cancel : row == 4U ? Okay : OptionsItems;
      }
    } else {
      part = atlas && state == 2U && sub == 9U && q >= 22U && q <= 30U ? std::optional<Part>{CardWarning}
                                                                       : AtlasPart(q, labels);
    }
    auto &v = quads[q];
    // Undo the native horizontal slide only for the quads it animates in
    // this state (the original Save / Don't Save lettering, 9 / 13, stays
    // parked when the confirmation replaces it).
    const bool primary = sub == 0U || sub == 2U || sub == 7U || sub == 8U || sub == 15U;
    const bool confirmation = sub == 10U || sub == 14U;
    const bool moving = atlas ? (q >= 6U && q < 14U && (primary || (confirmation && q != 9U && q != 13U)))
                              : labels && confirmation && q < 2U;
    const bool optionsMoving = atlas && q >= 18U && q < 22U && primary;
    if (state == 2U && (moving || optionsMoving) && Is(m, helper, atlas ? 78U : 8U)) {
      std::array<float, 2> offset{};
      if (Pointer(offsets, U32(quads.size() * 8U)) && ReadFloats(m, offsets + q * 8U, offset) &&
          std::abs(offset[0]) <= 320.0F && std::abs(offset[1]) <= 64.0F)
        for (unsigned i = 0; i < 12U; i += 3U) {
          if (moving) v[i] -= offset[0];
          if (optionsMoving) v[i + 1] -= offset[1];
        }
    }
    // Options rows slide horizontally, its footer stones vertically: only
    // their live offsets are removed before the shared rise.
    if (state == 3U && atlas && q >= 43U && q < 72U &&
        (Is(m, kOwner + 0x3CU, 1U) || Is(m, kOwner + 0x3CU, 3U))) {
      std::array<float, 2> offset{};
      if (ReadFloats(m, offsets + q * 8U, offset) && std::abs(offset[0]) <= 640.0F && std::abs(offset[1]) <= 128.0F)
        for (unsigned i = 0; i < 12U; i += 3U) {
          if (q < 64U) v[i] -= offset[0];
          else v[i + 1] -= offset[1];
        }
    }
    const float minX = std::min({v[0], v[3], v[6], v[9]}), maxX = std::max({v[0], v[3], v[6], v[9]});
    const float minY = std::min({v[1], v[4], v[7], v[10]}), maxY = std::max({v[1], v[4], v[7], v[10]});
    // Widgets parked outside the 320x240 viewport stay hidden (tested at
    // their native positions, so none reappears in the wide margins).
    const bool hidden = state == 1U || minX >= 320.0F || maxX <= 0.0F || minY >= 240.0F || maxY <= 0.0F ||
                        part == Options || (selection && page == InputPage::Hidden) || (labels && state == 3U) ||
                        (atlas && ((q >= 43U) != (state == 3U)));
    if (hidden) {
      for (unsigned i = 3; i < 12U; i += 3U) v[i] = v[0], v[i + 1] = v[1], v[i + 2] = v[2];
    } else if (part) {
      for (unsigned i = 0; i < 12U; i += 3U) {
        const auto p = MoveControl(v[i], v[i + 1], *part, l, focus);
        v[i] = p[0], v[i + 1] = p[1];
        if (RisingControl(*part) || (state == 3U && (*part == OptionsItems || OptionsButton(*part))))
          v[i + 1] += animation.Rise;
      }
    }
    for (unsigned i = 0; i < 12U; ++i) m.Write32(dst + q * 48U + i * 4U, std::bit_cast<U32>(v[i]));
  }
  return true;
}

// save_menu.h CopyColors: the stones' and the prompt's opacity on the
// opening and closing clock, in the fresh colour upload.
template <typename M> bool CopyColors(M &m, U32 mesh, U32 dst, U32 src, U32 bytes) {
  if (!Active(m)) return false;
  const auto animation = CurrentAnimation(m);
  if (animation.Buttons == 1.0F && animation.Prompt == 1.0F) return false;
  const bool atlas = Is(m, kOwner, mesh);
  const bool labels = Is(m, kOwner + 0xCU, mesh);
  bool prompt = false;
  for (U32 off : {0x1CU, 0x20U}) {
    const U32 text = Read(m, kOwner + off).value_or(0U);
    if (!Pointer(text, 0x4CU)) continue;
    const U32 kind = Read(m, text + 0x40U).value_or(0U);
    const unsigned count = kind == 2U ? 9U : kind == 3U ? 1U : 2U;
    for (unsigned i = 0; i < count; ++i) {
      const U32 model = Read(m, text + 0x10U + 4U * i).value_or(0U);
      if (Pointer(model, 8U) && Is(m, model + 4U, mesh)) prompt = true;
    }
  }
  if ((!atlas && !labels && !prompt) || bytes == 0U || bytes % 64U != 0U || bytes > 65536U ||
      (atlas && bytes != 78U * 64U) || (labels && bytes != 8U * 64U) || !Pointer(src, bytes) || !Pointer(dst, bytes))
    return false;
  std::vector<U32> colors(bytes / 4U);
  for (unsigned i = 0; i < colors.size(); ++i) {
    const auto value = Read(m, src + 4U * i);
    if (!value || !Read(m, dst + 4U * i)) return false;
    colors[i] = *value;
  }
  for (unsigned q = 0; q < bytes / 64U; ++q) {
    const auto part = prompt ? std::optional<Part>{Prompt} : AtlasPart(q, labels);
    const float opacity = part == Prompt ? animation.Prompt
                          : part && (RisingControl(*part) ||
                                     (OptionsActive(m) && (*part == OptionsItems || OptionsButton(*part))))
                              ? animation.Buttons
                              : 1.0F;
    for (unsigned v = 0; v < 4U; ++v) {
      auto &color = colors[q * 16U + v * 4U + 3U];
      const float alpha = std::bit_cast<float>(color);
      if (!std::isfinite(alpha)) return false;
      color = std::bit_cast<U32>(alpha * opacity);
    }
  }
  for (unsigned i = 0; i < colors.size(); ++i) m.Write32(dst + 4U * i, colors[i]);
  return true;
}

// atlas_seams.h SavePromptWord (the prompt box's caps) and the Options
// tiles' inset: the save atlas' fresh UVs keep bilinear sampling inside
// each crop. True when changed.
inline U32 SavePromptWord(unsigned q, unsigned component, U32 word) {
  const bool top = q <= 2U || (q >= 22U && q <= 24U);
  const bool bottom = (q >= 3U && q <= 5U) || (q >= 28U && q <= 30U);
  const float uv = std::bit_cast<float>(word);
  if (component % 2U != 0U) {
    if (top && uv == 1.0F) return std::bit_cast<U32>(1.0F - 0.5F / 256.0F);
    if (bottom && uv == 1.0F - 40.0F / 256.0F) return std::bit_cast<U32>(1.0F - 39.5F / 256.0F);
  } else {
    const bool cap = q == 0U || q == 2U || q == 3U || q == 5U || q == 22U || q == 24U || q == 25U || q == 27U ||
                     q == 28U || q == 30U;
    if (cap && uv == 120.0F / 256.0F) return std::bit_cast<U32>(119.5F / 256.0F);
    if ((q == 1U || q == 4U || q == 23U || q == 29U) && (uv == 118.0F / 256.0F || uv == 119.0F / 256.0F))
      return std::bit_cast<U32>(118.5F / 256.0F);
  }
  return word;
}
template <typename M> bool CopySeams(M &m, U32 mesh, U32 dst, U32 src, U32 bytes) {
  const U32 model = Read(m, kOwner + 4U).value_or(0U), helper = Read(m, kOwner + 8U).value_or(0U);
  if (bytes != 78U * 32U || !Pointer(model, 0x1E4U) || !Is(m, model, kModelVtable) || !Is(m, model + 4U, mesh) ||
      !Is(m, helper, 78U) || !Is(m, helper + 0x14U, src) || !Pointer(src, bytes) || !Pointer(dst, bytes) ||
      (src < dst + bytes && dst < src + bytes))
    return false;
  std::vector<U32> uv(bytes / 4U);
  for (unsigned i = 0; i < uv.size(); ++i) {
    const auto word = Read(m, src + 4U * i);
    if (!word || !Read(m, dst + 4U * i) || !std::isfinite(std::bit_cast<float>(*word))) return false;
    uv[i] = *word;
  }
  bool changed = false;
  for (unsigned q = 0; q < 78U; ++q) {
    if (q >= 43U && q < 64U) {
      for (unsigned axis = 0; axis < 2U; ++axis) {
        float lo = 1.0F, hi = 0.0F;
        for (unsigned v = 0; v < 4U; ++v) {
          const float f = std::bit_cast<float>(uv[q * 8U + v * 2U + axis]);
          lo = std::min(lo, f), hi = std::max(hi, f);
        }
        if (lo < 0.0F || hi > 1.0F || hi <= lo) continue;
        const float inset = std::min((hi - lo) * 0.5F, 0.5F / 256.0F);
        for (unsigned v = 0; v < 4U; ++v) {
          auto &u = uv[q * 8U + v * 2U + axis];
          const auto clamped = std::bit_cast<U32>(std::clamp(std::bit_cast<float>(u), lo + inset, hi - inset));
          changed |= u != clamped;
          u = clamped;
        }
      }
    } else {
      for (unsigned c = 0; c < 8U; ++c) {
        auto &u = uv[q * 8U + c];
        const U32 next = SavePromptWord(q, c, u);
        changed |= next != u;
        u = next;
      }
    }
  }
  if (!changed) return false;
  for (unsigned i = 0; i < uv.size(); ++i) m.Write32(dst + 4U * i, uv[i]);
  return true;
}

// save_quit_backdrop.h: after Quit the native blackout of the upper screen
// continues from the menu's settled darkness. At the queue's model update
// (0x00300620, r0 the queue) either the scene fade's own pooled fullscreen
// rectangle in pass 4 gets base + (1 - base) x its alpha, or, before the
// scene builds it, a rectangle of that darkness is queued (0x003339E8 with
// four floats in scratch below sp, returning to the update's entry, where
// the whole state is put back and the update runs).
class QuitBackdrop {
public:
  template <typename M>
  std::optional<U32> Execute(oot3d::recomp::a32::GuestState &state, M &m, const Layout &l, bool compiled) {
    if (mPending) {
      state = mSaved;
      mPending = false;
      return std::nullopt;
    }
    if (!compiled || state.r[0] != kQueue || !QuitTransition(m)) {
      mAdjustedModel = 0U;
      return std::nullopt;
    }
    const float base = BackdropOpacity(m, l);
    if (ContinueFade(m, base)) return std::nullopt;
    const U32 sp = state.r[13], scratch = sp - 16U;
    if (sp < 16U || (scratch & 7U) != 0U) return std::nullopt;
    for (U32 at = scratch; at < sp; at += 4U)
      if (!Read(m, at)) return std::nullopt;
    const U32 used = Read(m, kQueue + 8U).value_or(24U);
    if (used >= 24U || Read(m, kQueue + 0x24U).value_or(24U) >= 24U) return std::nullopt;
    const U32 model = Read(m, kQueue + 0xF4U + used * 4U).value_or(0U);
    if (!Pointer(model, 0x1E4U) || !Is(m, model, kModelVtable)) return std::nullopt;
    mSaved = state;
    mPending = true;
    for (unsigned i = 0; i < 3U; ++i) m.Write32(scratch + i * 4U, 0U);
    // The first closed frame can come before the scene's own fade: its
    // starting darkness in the same pass; later frames reuse the fade.
    mAdjustedModel = model;
    mAdjustedAlpha = base;
    m.Write32(scratch + 12U, std::bit_cast<U32>(base));
    state.r[13] = scratch;
    state.r[0] = kQueue;
    state.r[1] = 4U;
    state.r[2] = scratch;
    state.r[3] = 9U;
    state.r[14] = kQuitUpdatePc;
    return kFullscreenRect;
  }
  void Forget() noexcept { *this = {}; }

private:
  template <typename M> bool ContinueFade(M &m, float base) {
    constexpr unsigned pass = 4U;
    const U32 used = Read(m, kQueue + 8U).value_or(25U);
    const U32 count = Read(m, kQueue + 0x14U + pass * 4U).value_or(25U);
    if (used > 24U || count > 24U) return false;
    for (unsigned i = 0; i < count; ++i) {
      const U32 model = Read(m, kQueue + 0x214U + pass * 0x60U + i * 4U).value_or(0U);
      bool pooled = false;
      for (unsigned j = 0; j < used; ++j) pooled |= Is(m, kQueue + 0xF4U + j * 4U, model);
      std::array<float, 6> rect{};
      std::array<float, 4> rgba{};
      if (!pooled || !Is(m, model, kModelVtable) || !ReadFloats(m, model + 0x3CU, rect) ||
          rect != std::array<float, 6>{200, 120, 0, 400, 240, 1} || !ReadFloats(m, model + 0xF0U, rgba) ||
          rgba[0] != 0.0F || rgba[1] != 0.0F || rgba[2] != 0.0F || rgba[3] < 0.0F || rgba[3] > 1.0F)
        continue;
      // Matrix preparation again without a new enqueue must not compound
      // the opacity; a fresh enqueue replaces the colour.
      if (model == mAdjustedModel && rgba[3] == mAdjustedAlpha) return true;
      mAdjustedModel = model;
      mAdjustedAlpha = base + (1.0F - base) * rgba[3];
      m.Write32(model + 0xFCU, std::bit_cast<U32>(mAdjustedAlpha));
      return true;
    }
    return false;
  }

  oot3d::recomp::a32::GuestState mSaved{};
  bool mPending = false;
  U32 mAdjustedModel = 0U;
  float mAdjustedAlpha = 0.0F;
};

} // namespace Oot3dNativeGame::SariaSave
