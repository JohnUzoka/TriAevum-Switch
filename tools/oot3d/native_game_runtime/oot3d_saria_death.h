// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the Game Over menu. Ported
// from SariaUI's death_menu.h (tgacquin/oot3d-sariaui 40703bf5,
// GPL-2.0-or-later) to the EUR code; the menu's QLY/QAN files are the same
// in both releases (misc/<region>/english/gameover_*.qly, gameover.qan), so
// the pane, resource and animation numbers are SariaUI's.
//
// The game draws the Game Over title on the upper screen (the native draw
// 0x00427A3C, called from 0x00300544) and its "Save your progress?" and
// "Continue playing?" questions on the lower one. Single Screen moves the
// whole lower screen (the brown page included) into the upper one after the
// title. Under SariaUI the native draw's entry (Single Screen's product hook
// 0x00427A3C) is this route's instead (SariaUI's site 0 is the call at
// 0x00300544): the native draw runs (the title), then the lower layout's
// panes SariaUI routes are drawn one by one with the pane draw 0x002F1280,
// each call returning to the entry, over the gameplay:
//  - the question's box as one guest UI mesh (oot3d_guest_ui_mesh.h, the
//    pane's own atlas with the save atlas' seams) instead of its nine
//    pieces, its text, the Save / Don't Save (Continue / Quit) stones and
//    the selection corners, at the save menu's places (oot3d_saria_save.h:
//    the same composite of its [SaveMenu] poses, the selected stone 5%
//    larger), linearly filtered;
//  - the models' poses at the model draw's fresh view (0x003FB910, the HUD's
//    hook), their opacity at the model draw's material upload (0x003FB9AC /
//    0x003FBA10, the HUD's): the box and text fade in, the stones fade in
//    rising 18 units, over 4 native updates;
//  - then SariaUI's throbber while saving (oot3d_saria_save_loading.h).
// The brown page, the Visions stone and the native slides are not drawn;
// "A Select" is host UI (oot3d_saria_pause_prompts.h). The draw's span is
// presented over the wide view like the HUD (Fast::Oot3d::IsGlWideHudView).
// SariaUI's other sites, each hooked at its block start (no observed site):
//  - 0x0041C97C (its site 2 at 0x0041C984): the title's exit animation
//    (0x13) instead of its idle one, the block's call made here;
//  - 0x0041C9AC (site 3 at 0x0041C9B0): the stones' entrance waits for it;
//  - 0x00494EDC (site 4 at 0x00494EF4): the routed panes' evaluated
//    position, scale, rotation, UV and resource channels (and the stones'
//    grey) dropped where the evaluation left them, before the copy;
//  - 0x0041CE38 (site 5 at 0x0041CE40): before the layout's evaluation the
//    box's nine pieces and the message are bound to the state's text
//    (0x00344670 calls returning to the block's start);
//  - 0x00426AE0 (site 12 at 0x00426AEC): Visions unavailable;
//  - 0x00426FF4 (site 11 at 0x00427004): B on the save question is Don't
//    Save.
// Not ported: its sites 7-10 (A answered through the stones' touch
// callbacks, the Boss Challenge's), 1 (the lower screen's own draw of the
// routed panes, a screen this port does not show) and 6 (its 120 Hz menu
// pacing); touch on the stones (the Game Over touch stays blanked, as
// before Single Screen draws its choices); its layout editor.

#include "oot3d_guest_ui_mesh.h"
#include "oot3d_saria_save.h"
#include "oot3d_saria_save_loading.h"
#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace Oot3dNativeGame {

namespace SariaDeath {

using U32 = std::uint32_t;
using GuestUi::Is;
using GuestUi::Pointer;
using GuestUi::Read;

inline constexpr U32 kControllerPointer = 0x005C588CU;
inline constexpr U32 kLayout = 0x2E0U, kPanes = 0xAF8U, kPaneResources = kLayout + 0x18U;
inline constexpr U32 kTitle = kLayout + 0x41CU;  // the upper layout's pane 1
inline constexpr U32 kModelVtable = 0x004EBD60U;

// The native upper draw's entry and its caller's return (0x00300544).
inline constexpr U32 kTopPc = 0x00427A3CU;
inline constexpr U32 kTopReturn = 0x00300548U;
inline constexpr U32 kPaneDraw = 0x002F1280U;
// Its other hooks (block starts) and the pcs they leave for.
inline constexpr U32 kTitleNextPc = 0x0041C97CU;      // state 1: mov r3, #1; str r3, [sp]; mov r3, #0x12 ...
inline constexpr U32 kTitleNextCall = 0x00307840U;    // the title's next animation
inline constexpr U32 kTitleNextReturn = 0x0041C998U;
inline constexpr U32 kStoneEntrancePc = 0x0041C9ACU;  // state 2: mov r0, r4; bl 0x00426894
inline constexpr U32 kStoneEntranceSkip = 0x0041C9B4U;
inline constexpr U32 kPaneAnimationPc = 0x00494EDCU;  // add r0, r4, #0x24 (the evaluated channels' copy)
inline constexpr U32 kLayoutUpdatePc = 0x0041CE38U;   // vldr s0; add r0, r4, #0x2E0; bl 0x002FD8E8
inline constexpr U32 kRebind = 0x00344670U;
inline constexpr U32 kVisionsPc = 0x00426AE0U;        // cmp r0, #0 (Visions available)
inline constexpr U32 kSaveQuestionPc = 0x00426FF4U;   // bics r0, r6, r1 (A pressed?)
inline constexpr U32 kSaveQuestionAccept = 0x00427008U;
inline constexpr std::array<U32, 6> kHookPcs{kTitleNextPc,     kStoneEntrancePc, kPaneAnimationPc,
                                             kLayoutUpdatePc,  kVisionsPc,       kSaveQuestionPc};
constexpr bool IsHookPc(U32 pc) noexcept {
  return std::find(kHookPcs.begin(), kHookPcs.end(), pc) != kHookPcs.end();
}

struct CodeWord {
  U32 Address, Word;
};
// The EUR words assumed: the call and the draw's entry, the pane draw and
// rebind entries, the hooked blocks, and death_menu.h CodeMatches' three
// (translated with tools/oot3d/sariaui/usa_to_eur_map.py).
inline constexpr std::array<CodeWord, 38> kCode{{
    {0x00300544U, 0xEB049D3CU}, // bl 0x00427A3C
    {0x00300548U, 0xE2840DCBU},
    {0x00427A3CU, 0xE92D4010U},
    {0x002F1280U, 0xE92D4010U},
    {0x00344670U, 0xE92D4070U},
    {0x00307840U, 0xE0801501U},
    {0x0041C97CU, 0xE3A03001U},
    {0x0041C980U, 0xE58D3000U},
    {0x0041C984U, 0xE3A03012U},
    {0x0041C988U, 0xE3A02001U},
    {0x0041C98CU, 0xE3A01000U},
    {0x0041C990U, 0xE2840E2EU},
    {0x0041C994U, 0xEBFBABA9U}, // bl 0x00307840
    {0x0041C998U, 0xE5940EE0U},
    {0x0041C9ACU, 0xE1A00004U},
    {0x0041C9B0U, 0xEB0027B7U}, // bl 0x00426894
    {0x0041C9B4U, 0xE320F000U},
    {0x00494EDCU, 0xE2840024U},
    {0x00494EE0U, 0xE28DE058U},
    {0x00494EE4U, 0xE8B011CEU},
    {0x00494EF4U, 0xE59D0058U},
    {0x0041CE38U, 0xED9F0A12U},
    {0x0041CE3CU, 0xE2840E2EU},
    {0x0041CE40U, 0xEBFB82A8U}, // bl 0x002FD8E8
    {0x00426AE0U, 0xE3500000U},
    {0x00426AE4U, 0xD3A00000U},
    {0x00426AE8U, 0xC3A00001U},
    {0x00426AECU, 0xE2865A01U},
    {0x00426FF4U, 0xE1D60001U},
    {0x00426FF8U, 0x13A00000U},
    {0x00426FFCU, 0x03A00001U},
    {0x00427000U, 0xE3500000U},
    {0x00427004U, 0x0AFFFFCBU}, // beq 0x00426F38
    {0x00427008U, 0xE5940010U},
    {0x002E71ACU, 0x005C55B8U},
    {0x002E4FD8U, 0xE92D4FF0U},
    {0x002D2A08U, 0xE2871018U}, // pane resources = layout + 0x18
    {0x004EBD6CU, 0x003F9680U},
}};

template <typename M> U32 Controller(M &m) {
  const U32 owner = Read(m, kControllerPointer).value_or(0U);
  return Pointer(owner, 0x1180U) ? owner : 0U;
}
// Loaded is not open: the controller stays resident during gameplay.
template <typename M> bool Active(M &m) {
  const U32 owner = Controller(m);
  if (owner == 0U) return false;
  const U32 flags = Read(m, owner + 8U).value_or(0U), state = flags & 255U;
  return state >= 1U && state <= 17U && ((flags >> 16) & 255U) != 0U;
}
template <typename M> bool Drawable(M &m, U32 owner) {
  return owner != 0U && owner == Controller(m) && Active(m) && (Read(m, owner + 8U).value_or(0U) >> 24) == 0U &&
         Read(m, owner + kLayout + 4U).value_or(0U) != 0U;
}
template <typename M> U32 State(M &m, U32 owner) { return Read(m, owner + 8U).value_or(0U) & 255U; }
// The native curves and the selectable stones have their own states.
constexpr bool Moving(U32 state) {
  return state == 3U || state == 5U || state == 9U || state == 11U || state == 13U || state == 15U;
}
constexpr bool Selectable(U32 state) { return state == 4U || state == 10U || state == 14U; }

// The lower layout's panes: the box's nine pieces (5..13, the warning's
// 15..23), the stones (25..29 Save, 30..33 Don't Save), the pressed stone's
// border (45..47), the selection corners (60..63, 65..68), the message (90)
// and the warning's text (91).
enum Part : unsigned { Prompt, Save, DontSave, Count };
inline constexpr std::array<std::array<float, 2>, Count> kAnchors{{{160, 24}, {224, 120}, {96, 120}}};
constexpr bool CursorPane(unsigned pane) { return (pane >= 60U && pane <= 63U) || (pane >= 65U && pane <= 68U); }
constexpr bool RoutedPane(unsigned pane, U32 selection) {
  return (pane >= 5U && pane <= 13U) || (pane >= 15U && pane <= 23U) || (pane >= 25U && pane <= 33U) ||
         (pane >= 45U && pane <= 47U) || pane == 90U || pane == 91U || (selection < 2U && CursorPane(pane));
}
constexpr Part PanePart(unsigned pane, U32 selection) {
  if ((pane >= 5U && pane <= 13U) || (pane >= 15U && pane <= 23U) || pane == 90U || pane == 91U) return Prompt;
  if (pane >= 25U && pane <= 29U) return Save;
  if (pane >= 30U && pane <= 33U) return DontSave;
  if ((pane >= 45U && pane <= 47U) || CursorPane(pane)) return selection == 0U ? Save : selection == 1U ? DontSave : Count;
  return Count;
}
constexpr bool UpperPrompt(unsigned pane) { return (pane >= 5U && pane <= 13U) || pane == 90U; }
constexpr bool WarningPane(unsigned pane) { return (pane >= 15U && pane <= 23U) || pane == 91U; }
constexpr bool Stone(unsigned pane) { return pane >= 25U && pane <= 33U; }
constexpr bool PressedStone(unsigned pane) { return pane >= 45U && pane <= 47U; }

using Pose = SariaSave::Pose;
using Layout = std::array<Pose, Count>;
inline bool ValidRenderedPose(const Pose &p) {
  // The warning composes two poses with the 0.8 base scale: a wider range.
  return std::isfinite(p.X) && std::abs(p.X) <= 1000.0F && std::isfinite(p.Y) && std::abs(p.Y) <= 1000.0F &&
         std::isfinite(p.Scale) && p.Scale >= 0.008F && p.Scale <= 8.0F;
}
// The save menu is drawn from the lower screen's page at 0.8 about
// (200, 138) on the upper one; this layout draws in upper-screen units, so
// the same poses are composed with that base.
inline Pose SharedPose(SariaSave::Part part, const SariaSave::Layout &l, const std::array<float, 2> &focus) {
  const bool valid = SariaSave::Valid(l.Parts[part]) &&
                     (part != SariaSave::CardWarning || SariaSave::Valid(l.Parts[SariaSave::Prompt]));
  const auto p = valid ? SariaSave::ControlPose(part, l, focus) : Pose{};
  const auto a = SariaSave::kAnchors[part];
  return {p.X + 0.2F * (160.0F - a[0]), 18.0F + p.Y + 0.2F * (120.0F - a[1]), 0.8F * p.Scale};
}
inline Layout SharedLayout(const SariaSave::Layout &l, const std::array<float, 2> &focus) {
  return {SharedPose(SariaSave::Prompt, l, focus), SharedPose(SariaSave::Save, l, focus),
          SharedPose(SariaSave::DontSave, l, focus)};
}

// screen_model_hooks.h Transform: about the anchor (or the model's origin).
struct Transform {
  float X = 0.0F, Y = 0.0F, ScaleX = 1.0F, ScaleY = 1.0F, AnchorX = 0.0F, AnchorY = 0.0F;
  bool Anchored = false;
};
// The lower layout's 320 units centred on the upper screen's 400.
inline Transform PaneTransform(unsigned pane, U32 selection, const Layout &poses) {
  const auto part = PanePart(pane, selection);
  if (part == Count || !ValidRenderedPose(poses[part])) return {40.0F, 0.0F};
  const auto p = poses[part];
  auto a = kAnchors[part];
  if (part == Prompt && WarningPane(pane)) a[1] = 204.0F;
  return {40.0F + p.X, p.Y, p.Scale, p.Scale, a[0], a[1], true};
}
inline Transform SharedTransform(unsigned pane, U32 selection, const SariaSave::Layout &l,
                                 const std::array<float, 2> &focus) {
  auto layout = SharedLayout(l, focus);
  if (WarningPane(pane)) layout[Prompt] = SharedPose(SariaSave::CardWarning, l, focus);
  return PaneTransform(pane, selection, layout);
}

// The message each state shows (the layout's resources 200..205).
constexpr U32 PromptResource(U32 state, bool saving, U32 current) {
  if (state == 3U || state == 4U) return 200U;                          // Save your progress?
  if (state >= 5U && state <= 7U) return saving ? 201U : 204U;          // Saving... / Continue playing?
  if (state == 8U) return 201U;                                         // until Continue/Quit start
  if (state == 9U) return saving ? 203U : 204U;
  return current;  // Continue/Quit keeps the native saved/not-saved wording
}

// One box from the nine atlas slices the panes bind (short: 5..13, tall:
// 15..23), so a new message changes its height at once.
using PromptGeometry = GuestUi::QuadGeometry<9>;
inline PromptGeometry MakePrompt(bool tall) {
  PromptGeometry g;
  for (unsigned row = 0; row < 3U; ++row)
    for (unsigned col = 0; col < 3U; ++col) {
      if (!tall && row == 1U) continue;
      const float x = col == 0U ? -148.0F : col == 1U ? -124.0F : 124.0F;
      const float y = row == 0U ? (tall ? -32.0F : -20.0F) : row == 1U ? -12.0F : (tall ? 12.0F : 0.0F);
      const float w = col == 1U ? 248.0F : 24.0F, h = row == 1U ? 24.0F : 20.0F;
      const float u = col == 0U ? 96.0F : col == 1U ? (row == 1U ? 111.0F : 118.0F) : 120.0F;
      const float du = col == 0U ? 24.0F : col == 1U ? (row == 1U ? 8.0F : 1.0F) : -24.0F;
      const float v = row == 0U ? 0.0F : row == 1U ? (col == 1U ? 16.0F : 19.0F) : 20.0F;
      const float dv = row == 1U ? (col == 1U ? 8.0F : 1.0F) : 20.0F;
      const unsigned q = g.Count;
      g.Add(x, y, w, h, u / 256.0F, 1.0F - v / 256.0F, (u + du) / 256.0F, 1.0F - (v + dv) / 256.0F);
      for (unsigned c = 0; c < 8U; ++c) {
        auto &uv = g.Uvs[q * 8U + c];
        uv = std::bit_cast<float>(SariaSave::SavePromptWord(22U + row * 3U + col, c, std::bit_cast<U32>(uv)));
        // The middle row's caps are one texel tall, like the rows' middles.
        if (row == 1U && col != 1U && c % 2U != 0U) uv = 1.0F - 19.5F / 256.0F;
      }
    }
  return g;
}

// The box and text (Prompt) and the stones (Buttons): opacity and rise, on
// 4 native updates (the save menu's 133 ms).
inline SariaSave::Animation Animation(U32 state, float ticks) {
  const float t = std::clamp(ticks / 4.0F, 0.0F, 1.0F);
  const float ease = 1.0F - (1.0F - t) * (1.0F - t) * (1.0F - t);
  if (state == 12U) return {0.0F, 0.0F, 18.0F};  // the Boss Challenge's preparation
  if (state == 3U || state == 13U) return {ease, ease, 18.0F * (1.0F - ease)};
  if (state == 9U) return {ease, 1.0F, 18.0F * (1.0F - ease)};
  if (state == 5U) return {1.0F - ease, 1.0F, 18.0F * ease};
  if (state == 11U || state == 15U) return {1.0F - ease, 1.0F - ease, 18.0F * ease};
  if (state >= 6U && state <= 8U) return {0.0F, 1.0F, 18.0F};
  if (state == 16U || state == 17U) return {0.0F, 0.0F, 18.0F};
  return {};
}

// screen_model_hooks.h Apply: composed into the draw's fresh view.
template <typename M> bool ApplyTransform(M &m, U32 view, U32 model, const Transform &t) {
  std::array<float, 12> v{}, mm{};
  if (!SariaSave::ReadFloats(m, view, v) || !SariaSave::ReadFloats(m, model + 0xCU, mm)) return false;
  const float ax = t.Anchored ? t.AnchorX : mm[3], ay = t.Anchored ? t.AnchorY : mm[7];
  const float tx = t.X + ax * (1.0F - t.ScaleX), ty = t.Y + ay * (1.0F - t.ScaleY);
  for (unsigned row = 0; row < 3U; ++row) {
    const unsigned i = row * 4U;
    v[i + 3U] += v[i] * tx + v[i + 1U] * ty;
    v[i] *= t.ScaleX;
    v[i + 1U] *= t.ScaleY;
  }
  for (unsigned i = 0; i < 12U; ++i) m.Write32(view + i * 4U, std::bit_cast<U32>(v[i]));
  return true;
}

} // namespace SariaDeath

class SariaDeathRuntime {
public:
  using U32 = std::uint32_t;
  using GuestState = oot3d::recomp::a32::GuestState;

  // Start-up: the throbber's art (misc/throbber.ctxb; empty: none) and the
  // HUD layout's LoadingIcon pose.
  void SetThrobber(std::vector<U32> pixels, SariaSaveLoading::Pose pose) { mThrobber.SetArt(std::move(pixels), pose); }

  template <typename M> bool CodeMatches(M &m) {
    if (mCode == Code::Unchecked) {
      mCode = Code::Matches;
      for (const auto &word : SariaDeath::kCode)
        if (!GuestUi::Is(m, word.Address, word.Word)) mCode = Code::Differs;
      if (!GuestUi::CodeMatches(m)) mCode = Code::Differs;
    }
    return mCode == Code::Matches;
  }
  bool CodeDiffers() const noexcept { return mCode == Code::Differs; }

  // At the native upper draw's entry 0x00427A3C (product hook; Single
  // Screen's Game Over route stands down). Nothing: the code differs, Single
  // Screen's route runs. kTopPc: run the native draw now (r14 is set to
  // return here). Any other pc: leave for it with `state` as set: a call
  // returning here, or the caller's return with its registers back.
  template <typename M> std::optional<U32> ExecuteTop(M &m, GuestState &state, std::int64_t nowUs) {
    if (!CodeMatches(m)) return std::nullopt;
    switch (mStage) {
    case Stage::Idle: return Begin(m, state, nowUs);
    case Stage::Native: return AfterNative(m, state, nowUs);
    case Stage::Panes: return Panes(m, state, nowUs);
    case Stage::Throbber:
      if (const auto next = mThrobber.Resume(m, state)) return next;
      return Finish(state);
    }
    return Finish(state);
  }

  // At one of SariaDeath::kHookPcs, before the block's first instruction.
  // The pc to leave the compiled graph at, or nothing (the block runs
  // natively with `state`). `compiled`: the hook runs in whole-AOT code.
  template <typename M> std::optional<U32> Execute(U32 pc, GuestState &state, M &m, bool compiled) {
    using namespace SariaDeath;
    if (pc == kLayoutUpdatePc && mUpdating) return Update(state, m, compiled);
    if (!CodeMatches(m)) return std::nullopt;
    switch (pc) {
    case kTitleNextPc: return TitleNext(state, m, compiled);
    case kStoneEntrancePc: return StoneEntrance(state, m, compiled);
    case kPaneAnimationPc: PaneAnimation(state, m); return std::nullopt;
    case kLayoutUpdatePc: return Update(state, m, compiled);
    case kVisionsPc:
      // Visions unavailable: its stone hidden, its navigation off.
      if (state.r[6] == Controller(m)) state.r[0] = 0U;
      return std::nullopt;
    case kSaveQuestionPc: return SaveQuestion(state, m, compiled);
    default: return std::nullopt;
    }
  }

  // At the model draw's fresh view (0x003FB910): a routed part's pose.
  // True: handled (no other transform applies).
  template <typename M> bool TransformModelView(M &m, U32 view, U32 model) {
    if (mStage != Stage::Panes && mStage != Stage::Throbber) return false;
    if (mThrobber.Drawing()) return true;  // upper-screen units already
    if (mStage != Stage::Panes) return false;
    return SariaDeath::ApplyTransform(m, view, model, ModelTransform(m, model));
  }
  // At a UI model draw's entry (0x003FB9AC, r0 its renderer) and its
  // material upload's return (0x003FBA10): a routed part's opacity for the
  // upload (death_menu.h Material), then the model's own back.
  template <typename M> void MaterialEntry(M &m, U32 renderer) {
    using namespace SariaDeath;
    mMaterialSaved = false;
    if (mStage != Stage::Panes) return;
    const U32 model = Read(m, renderer + 0x354U).value_or(0U);
    const U32 pane = mRoutedPanes[mCurrentPane];
    if (!Pointer(model, 0x1E4U) || !Is(m, model, kModelVtable)) return;
    if (!Is(m, pane + 0x64U, model) && !Is(m, pane + 0x68U, model) && !mPrompts[0].Drawing() &&
        !mPrompts[1].Drawing())
      return;
    const bool upper = UpperPrompt(mCurrentPane), stone = Stone(mCurrentPane);
    const bool transition = Moving(mState);
    if (!((upper && mState >= 3U && mState <= 15U) || (stone && (transition || (mState >= 6U && mState <= 8U))) ||
          ((upper || stone) && (mState == 16U || mState == 17U))))
      return;
    const auto word = Read(m, model + 0xFCU);
    if (!word) return;
    mMaterialSaved = true;
    mMaterialModel = model;
    mMaterialAlpha = *word;
    m.Write32(model + 0xFCU, std::bit_cast<U32>(upper ? mAnimation.Prompt : mAnimation.Buttons));
  }
  template <typename M> void MaterialEnd(M &m, U32 renderer) {
    if (mMaterialSaved && GuestUi::Is(m, renderer + 0x354U, mMaterialModel))
      m.Write32(mMaterialModel + 0xFCU, mMaterialAlpha);
    mMaterialSaved = false;
  }

  // The host prompt's ("A Select") opacity this frame (read by the
  // present thread).
  float PromptOpacity() const noexcept { return mPromptOpacity.load(std::memory_order_relaxed); }

  // A state load or a new session: nothing in flight survives.
  void Forget() noexcept {
    for (auto &prompt : mPrompts) prompt.Forget();
    mThrobber.Forget();
    mStage = Stage::Idle;
    mUpdating = false;
    mMaterialSaved = false;
    mFadingOwner = 0U;
    mSamplers = {};
    mVisiblePane = 0U;
    mAnimationOwner = mAnimationState = 0U;
    mTicks = 0.0F;
    mFocus = {};
    mLastUs.reset();
    mPromptOpacity.store(0.0F, std::memory_order_relaxed);
  }

private:
  enum class Code : std::uint8_t { Unchecked, Matches, Differs };
  enum class Stage : std::uint8_t { Idle, Native, Panes, Throbber };
  struct SamplerRestore {
    U32 Mesh = 0U, Mag = 0U, Min = 0U;
  };

  template <typename M> static U32 Controller(M &m) { return SariaDeath::Controller(m); }

  // death_menu.h Top, before the native draw: this frame's layout and focus,
  // whether the menu is routed; the title linearly filtered for its draw.
  template <typename M> std::optional<U32> Begin(M &m, GuestState &state, std::int64_t nowUs) {
    using namespace SariaDeath;
    mEntry = state.r;
    mRoutedPanes = {};
    mSubmitted = 0U;
    mReplaced = {};
    mAttempted = {};
    mAnimation = {};
    const U32 controller = Controller(m);
    mState = controller != 0U ? State(m, controller) : 0U;
    AdvanceFocus(m, controller, nowUs);
    mOwner = state.r[0];
    const U32 play = Read(m, state.r[1] + 0x100U).value_or(0U);
    // The native draw can still submit the upper layout after the last
    // state (the scene's fade).
    const bool nativeVisible =
        (play & 255U) != 3U || ((play >> 8) & 255U) == 0U || ((play >> 8) & 255U) == 2U;
    mRoute = nativeVisible && mOwner != 0U && mOwner == controller && Drawable(m, mOwner);
    // The title is the upper layout's pane, outside the routed ones.
    const U32 title = Read(m, mOwner + kTitle).value_or(0U);
    if (mRoute && Pointer(title, 0xB4U) && Is(m, title + 4U, mOwner + kPaneResources)) FilterPane(m, title);
    mStage = Stage::Native;
    state.r[14] = kTopPc;
    return kTopPc;
  }

  // The native draw returned: the routed panes next.
  template <typename M> std::optional<U32> AfterNative(M &m, GuestState &state, std::int64_t nowUs) {
    using namespace SariaDeath;
    RestoreSamplers(m);
    if (!mRoute || !Drawable(m, mOwner)) {
      mPromptOpacity.store(0.0F, std::memory_order_relaxed);
      mThrobber.Begin(m, state, kTopPc, nowUs, 0U, false, false, 0U);
      return Finish(state);
    }
    mSelection = Read(m, mOwner + 0x10U).value_or(~0U);
    const U32 clockPane = Read(m, mOwner + kPanes + 25U * 4U).value_or(0U);
    const float clock = std::bit_cast<float>(Read(m, clockPane + 0x18U).value_or(0U));
    // The layout's clock counts after it is evaluated.
    mAnimation = Animation(mState, mAnimationOwner == mOwner && mAnimationState == mState
                                       ? mTicks
                                       : (std::isfinite(clock) ? std::max(0.0F, clock - 1.0F) : 0.0F));
    mNext = 0U;
    mStage = Stage::Panes;
    return Panes(m, state, nowUs);
  }

  template <typename M> std::optional<U32> Panes(M &m, GuestState &state, std::int64_t nowUs) {
    using namespace SariaDeath;
    for (unsigned i = 0; i < mPrompts.size(); ++i)
      if (mPrompts[i].Pending()) {
        if (const auto next = mPrompts[i].Resume(m, state)) return next;
        mReplaced[i] = mPrompts[i].Drew();
        // A failed box keeps the native pieces.
        if (!mReplaced[i]) mNext = mCurrentPane;
      }
    RestoreSamplers(m);
    while (mNext < 256U) {
      const unsigned index = mNext++;
      if (!RoutedPane(index, mSelection)) continue;
      const U32 pane = Read(m, mOwner + kPanes + 4U * index).value_or(0U);
      if (!Pointer(pane, 0xB4U) || !Is(m, pane + 4U, mOwner + kPaneResources)) continue;
      // The native draw keeps visibility, animation, text and shadow order.
      mRoutedPanes[index] = pane;
      ++mSubmitted;
      mCurrentPane = index;
      const bool upper = index >= 5U && index <= 13U, warning = index >= 15U && index <= 23U;
      const unsigned group = warning ? 1U : 0U;
      // State 12 prepares the Boss Challenge's dialog, hidden until 13.
      if (mState == 12U && (upper || index == 90U)) continue;
      if (upper || warning) {
        if (mReplaced[group]) continue;
        if ((index == 5U || index == 15U) && !mAttempted[group]) {
          const U32 resource = Read(m, pane + 0x78U).value_or(0U), flags = Read(m, pane + 0x6CU).value_or(0U);
          if (((flags >> 8) & 255U) != 0U && Read(m, pane + 0xB0U).value_or(0U) > 2U &&
              (resource == 5U || resource == 15U)) {
            FilterPane(m, pane);
            mAttempted[group] = true;
            state.r = mEntry;
            if (const auto first = mPrompts[group].Begin(m, state, kTopPc, MakePrompt(resource == 15U), {},
                                                         Read(m, pane + 0x64U).value_or(0U)))
              return first;
            RestoreSamplers(m);
          }
        }
      }
      if (mState == 16U || mState == 17U) continue;  // gone during the scene's fade
      if (PressedStone(index)) continue;             // the stone keeps its art when pressed
      if (index == 90U && mState >= 3U && mState <= 15U) {
        // The bound message shows with its box, not after the stones.
        if (const auto flags = Read(m, pane + 0x6CU)) {
          mVisiblePane = pane;
          mVisibleFlags = *flags;
          m.Write32(pane + 0x6CU, *flags | 0x100U);
        }
      }
      FilterPane(m, pane);
      state.r = mEntry;
      state.r[0] = pane;
      state.r[14] = kTopPc;
      return kPaneDraw;
    }
    // The prompt and, while the menu writes, the throbber.
    const bool onTop = mSubmitted != 0U;
    mPromptOpacity.store(onTop && mState >= 3U && mState <= 15U && mState != 12U ? mAnimation.Buttons : 0.0F,
                         std::memory_order_relaxed);
    const bool visible = onTop && Drawable(m, mOwner) && mState >= 3U && mState <= 11U;
    const bool busy = mState >= 5U && mState <= 7U && (Read(m, mOwner + 0xCU).value_or(0U) & 255U) != 0U;
    const U32 box = Read(m, mOwner + kPanes + 5U * 4U).value_or(0U);
    const U32 source = Pointer(box, 0xB4U) ? Read(m, box + 0x64U).value_or(0U) : 0U;
    state.r = mEntry;
    if (const auto first = mThrobber.Begin(m, state, kTopPc, nowUs, mOwner, visible, busy, source)) {
      mStage = Stage::Throbber;
      return first;
    }
    return Finish(state);
  }

  // The caller's registers back, returning where the native draw would.
  std::optional<U32> Finish(GuestState &state) {
    state.r = mEntry;
    state.r[15] = mEntry[14];
    mStage = Stage::Idle;
    return mEntry[14];
  }

  // death_menu.h ModelTransform: the part's pose, the native entrance's or
  // exit's translation taken back off (the stones rise instead).
  template <typename M> SariaDeath::Transform ModelTransform(M &m, U32 model) const {
    using namespace SariaDeath;
    auto t = SharedTransform(mCurrentPane, mSelection, mSaveLayout, mFocus.Scale);
    const U32 pane = mRoutedPanes[mCurrentPane];
    const bool upper = UpperPrompt(mCurrentPane), stone = Stone(mCurrentPane);
    if ((upper || stone) && Moving(mState)) {
      std::array<float, 12> matrix{};
      std::array<float, 2> base{};
      if (SariaSave::ReadFloats(m, model + 0xCU, matrix) && SariaSave::ReadFloats(m, pane + 0x80U, base)) {
        t.X += (base[0] - matrix[3]) * t.ScaleX;
        t.Y += (base[1] - matrix[7]) * t.ScaleY;
        if (stone) t.Y += mAnimation.Rise * t.ScaleY;
      }
    }
    return t;
  }

  // stone_focus.h through pause_framerate.h: the selectable stone grows.
  template <typename M> void AdvanceFocus(M &m, U32 controller, std::int64_t nowUs) {
    const float dt = mLastUs && nowUs >= *mLastUs ? std::clamp(float(nowUs - *mLastUs) / 1e6F, 0.0F, 0.1F)
                                                  : 1.0F / 30.0F;
    mLastUs = nowUs;
    std::optional<SariaSave::Part> selected;
    const bool death = mState >= 3U && mState <= 15U && SariaDeath::Drawable(m, controller);
    if (death && SariaDeath::Selectable(mState)) {
      const U32 choice = SariaDeath::Read(m, controller + 0x10U).value_or(2U);
      if (choice < 2U) selected = choice == 0U ? SariaSave::Save : SariaSave::DontSave;
    }
    mFocus.Advance(mSaveLayout, selected, dt);
  }

  // Native BoardModel samplers (linear mag 1, min 3) for this pane's draw
  // only, put back before the next.
  template <typename M> void FilterPane(M &m, U32 pane) {
    using namespace SariaDeath;
    for (unsigned i = 0; i < 2U; ++i) {
      const U32 model = Read(m, pane + 0x64U + 4U * i).value_or(0U);
      if (!Pointer(model, 0x1E4U) || !Is(m, model, kModelVtable)) continue;
      const U32 mesh = Read(m, model + 4U).value_or(0U);
      if (!Pointer(mesh, 0x19CU) || (i != 0U && mSamplers[0].Mesh == mesh)) continue;
      const auto mag = Read(m, mesh + 0x13CU), min = Read(m, mesh + 0x140U);
      if (!mag || !min || *mag > 1U || *min > 5U) continue;
      mSamplers[i] = {mesh, *mag, *min};
      m.Write32(mesh + 0x13CU, 1U);
      m.Write32(mesh + 0x140U, 3U);
    }
  }
  template <typename M> void RestoreSamplers(M &m) {
    if (mVisiblePane != 0U) {
      m.Write32(mVisiblePane + 0x6CU, mVisibleFlags);
      mVisiblePane = 0U;
    }
    for (auto &s : mSamplers)
      if (s.Mesh != 0U) {
        m.Write32(s.Mesh + 0x13CU, s.Mag);
        m.Write32(s.Mesh + 0x140U, s.Min);
        s = {};
      }
  }

  // The Game Over menu of the play scene (scene 3) with its title pane.
  template <typename M> bool DeathTitle(M &m, U32 menu, U32 &title) {
    using namespace SariaDeath;
    const U32 play = Read(m, menu + 4U).value_or(0U);
    const bool death = menu == Controller(m) && Active(m) && Pointer(play, 0x104U) &&
                       (Read(m, play + 0x100U).value_or(0U) & 255U) == 3U;
    title = Read(m, menu + kTitle).value_or(0U);
    return death && Pointer(title, 0xB4U) && Is(m, title + 4U, menu + kPaneResources);
  }
  // death_menu.h Transition site 2: the title leaves with its exit
  // animation; the block's call made here with that animation.
  template <typename M> std::optional<U32> TitleNext(GuestState &state, M &m, bool compiled) {
    const U32 menu = state.r[4];
    U32 title = 0U;
    mFadingOwner = compiled && DeathTitle(m, menu, title) && SariaDeath::Read(m, state.r[13]) ? menu : 0U;
    if (mFadingOwner == 0U) return std::nullopt;
    m.Write32(state.r[13], 1U);
    state.r[0] = menu + SariaDeath::kLayout;
    state.r[1] = 0U;
    state.r[2] = 1U;
    state.r[3] = 0x13U;
    state.r[14] = SariaDeath::kTitleNextReturn;
    return SariaDeath::kTitleNextCall;
  }
  // Site 3: the stones' entrance waits for that exit, then the finished
  // title stays hidden (later exits replay its animation).
  template <typename M> std::optional<U32> StoneEntrance(GuestState &state, M &m, bool compiled) {
    using namespace SariaDeath;
    const U32 menu = state.r[4];
    U32 title = 0U;
    if (!compiled || !DeathTitle(m, menu, title) || mFadingOwner != menu) {
      mFadingOwner = 0U;
      return std::nullopt;
    }
    const auto clock = Read(m, title + 0x18U), length = Read(m, title + 0x1CU);
    if (Read(m, title + 0xCU).value_or(0U) != 0U && clock && length) {
      const float time = std::bit_cast<float>(*clock), end = std::bit_cast<float>(*length);
      if (std::isfinite(time) && std::isfinite(end) && time < end) {
        state.r[0] = menu;
        return kStoneEntranceSkip;
      }
    }
    if (const auto flags = Read(m, title + 0x6CU)) m.Write32(title + 0x6CU, *flags & ~255U);
    mFadingOwner = 0U;
    return std::nullopt;
  }
  // Site 4: the routed panes' evaluated channels without position, scale,
  // rotation, UV and resource (the box scaled from zero, its rows growing),
  // the stones' grey too; the evaluation writes them afresh each update.
  template <typename M> void PaneAnimation(const GuestState &state, M &m) {
    using namespace SariaDeath;
    const U32 pane = state.r[4], menu = Controller(m), at = pane + 0x24U;
    const U32 menuState = State(m, menu);
    if (!Drawable(m, menu) || menuState < 3U || menuState > 15U || !Pointer(pane, 0xB4U) ||
        !Is(m, pane + 4U, menu + kPaneResources))
      return;
    const auto flags = Read(m, at);
    if (!flags) return;
    for (unsigned i : {5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U, 13U, 15U, 16U, 17U, 18U, 19U, 20U, 21U, 22U, 23U, 25U, 26U,
                       27U, 28U, 30U, 31U, 32U, 33U, 90U, 91U}) {
      if (!Is(m, menu + kPanes + i * 4U, pane)) continue;
      U32 next = *flags & ~0x3FFU;
      if (Stone(i)) next &= ~0x1C00U;
      m.Write32(at, next);
      return;
    }
  }
  // Site 5: before the layout is evaluated, the box's pieces and the
  // message bound to the state's resources by the game's helper (integer
  // only), each call returning to the block's start; then the block runs.
  template <typename M> std::optional<U32> Update(GuestState &state, M &m, bool compiled) {
    using namespace SariaDeath;
    if (!mUpdating) {
      const U32 owner = state.r[4];
      const U32 menuState = State(m, owner);
      const U32 text = Read(m, owner + kPanes + 90U * 4U).value_or(0U);
      if (!compiled || !Drawable(m, owner) || menuState < 3U || menuState == 12U || menuState > 15U ||
          !Pointer(text, 0xB4U) || !Is(m, text + 4U, owner + kPaneResources))
        return std::nullopt;
      const U32 current = Read(m, text + 0x78U).value_or(0U);
      const U32 message = PromptResource(menuState, (Read(m, owner + 0xCU).value_or(0U) & 255U) != 0U, current);
      if (message < 200U || message > 205U || message == 202U) return std::nullopt;
      if (mAnimationOwner != owner || mAnimationState != menuState) {
        mAnimationOwner = owner, mAnimationState = menuState, mTicks = 0.0F;
      } else {
        mTicks = std::min(4.0F, mTicks + 1.0F);
      }
      mUpdateSaved = state.r;
      mUpdateOwner = owner;
      mUpdateMessage = message;
      mUpdateNext = 0U;
      mUpdating = true;
    }
    const bool tall = mUpdateMessage >= 203U && mUpdateMessage <= 205U;
    const U32 owner = mUpdateOwner;
    while (mUpdateNext < 10U) {
      const unsigned i = mUpdateNext++, index = i == 9U ? 90U : 5U + i;
      const U32 pane = Read(m, owner + kPanes + index * 4U).value_or(0U);
      const U32 resource = i == 9U ? mUpdateMessage : (tall ? 15U : 5U) + i;
      if (!Pointer(pane, 0xB4U) || !Is(m, pane + 4U, owner + kPaneResources)) continue;
      const bool visible = i == 9U || tall || i < 3U || i > 5U;
      if (const auto flags = Read(m, pane + 0x6CU)) m.Write32(pane + 0x6CU, (*flags & ~255U) | U32(visible));
      if (i != 9U && Read(m, pane + 0x84U)) m.Write32(pane + 0x84U, std::bit_cast<U32>(tall ? 36.0F : 24.0F));
      // The short box's empty middle pieces are never rebound.
      if (!visible || Is(m, pane + 0x78U, resource)) continue;
      const U32 asset = Read(m, owner + kPaneResources + 4U * resource).value_or(0U);
      if (!Pointer(asset, 0x394U)) continue;
      bool valid = true;
      for (unsigned j = 0; j < 2U; ++j) {
        const U32 model = Read(m, pane + 0x64U + 4U * j).value_or(0U);
        const U32 desc = Read(m, asset + (j != 0U ? 0x1BCU : 4U)).value_or(0U);
        valid = valid && Pointer(model, 0x1E4U) && Is(m, model, kModelVtable) &&
                Pointer(Read(m, model + 8U).value_or(0U), 0x35CU) && Pointer(desc, 0x18U);
      }
      if (!valid) continue;
      state.r = mUpdateSaved;
      state.r[0] = pane;
      state.r[1] = resource;
      state.r[14] = kLayoutUpdatePc;
      return kRebind;
    }
    state.r = mUpdateSaved;
    mUpdating = false;
    return std::nullopt;
  }
  // Site 11: on the save question B declines saving (the native Don't Save
  // path, as A on that stone).
  template <typename M> std::optional<U32> SaveQuestion(GuestState &state, M &m, bool compiled) {
    using namespace SariaDeath;
    if ((state.r[6] & ~state.r[1]) == 0U) return std::nullopt;  // A pressed: native
    const U32 menu = Controller(m), control = menu + 0x113CU;
    if (!compiled || state.r[4] != menu || !Drawable(m, menu) || State(m, menu) != 4U || (state.r[1] & 2U) == 0U ||
        (Read(m, control + 0x18U).value_or(0U) & 0xFFFF00U) != 0x10100U || Read(m, menu + 0x24U).value_or(1U) != 0U)
      return std::nullopt;
    m.Write32(menu + 0x10U, 1U);
    state.r[0] = 0U;
    return kSaveQuestionAccept;
  }

  Code mCode = Code::Unchecked;
  Stage mStage = Stage::Idle;
  std::array<U32, 16> mEntry{};
  U32 mOwner = 0U, mState = 0U, mSelection = ~0U;
  bool mRoute = false;
  unsigned mNext = 0U, mSubmitted = 0U, mCurrentPane = 0U;
  std::array<U32, 256> mRoutedPanes{};
  std::array<bool, 2> mReplaced{}, mAttempted{};
  std::array<GuestUi::Mesh<SariaDeath::PromptGeometry, 1U, 1U, 0U, true>, 2> mPrompts;
  std::array<SamplerRestore, 2> mSamplers{};
  U32 mVisiblePane = 0U, mVisibleFlags = 0U;
  SariaSave::Animation mAnimation{};
  SariaSave::Layout mSaveLayout = SariaSave::DefaultLayout();
  SariaSave::StoneFocus mFocus;
  std::optional<std::int64_t> mLastUs;
  // Site 5's staged rebinds and the animation clock it counts.
  bool mUpdating = false;
  std::array<U32, 16> mUpdateSaved{};
  U32 mUpdateOwner = 0U, mUpdateMessage = 0U;
  unsigned mUpdateNext = 0U;
  U32 mAnimationOwner = 0U, mAnimationState = 0U;
  float mTicks = 0.0F;
  U32 mFadingOwner = 0U;
  bool mMaterialSaved = false;
  U32 mMaterialModel = 0U, mMaterialAlpha = 0U;
  SariaSaveLoading::Throbber mThrobber;
  std::atomic<float> mPromptOpacity{0.0F};
};

} // namespace Oot3dNativeGame
