// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the dialogue textbox and its
// controller text. Ported from SariaUI's textbox_layout.h, the textbox part
// of screen_model_hooks.h, textbox_open.h's opening speed (pause_description
// site 5) and control_swap_text.h, with the [Textboxes] layout its
// presentation.ini ships (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later),
// to the EUR code (the message context, its panes and the model draw are
// where the USA build has them).
//
//  - Layout: at the model draw's fresh view (0x003FB910, the HUD's hook) the
//    message's plate, lettering and icons are scaled 0.83 about the plate's
//    centre, the plate 1.05 wide, the box 4.6 up, the advance icon moved
//    under the text's middle and 1.1 its size; a wooden sign's box goes
//    77.5 up. The pause pages' description keeps their own pose
//    (oot3d_saria_pause.h).
//  - Opening: a message pane's animation step (0x002F2D7C, `vmov s0, s17`,
//    s17 is that function's own saved copy) runs 1.3 times faster while the
//    box opens (state 2).
//  - Text: the controller messages (oot3d_saria_messages.h) are in the
//    RomFS's eu.qm; at the record lookup's entry (0x002DF4C4, r0 the table,
//    r1 the id) a catalog message's text is rendered again in its slot from
//    the bindings in use (ResolveLabels), so a changed binding reads right
//    the next time the message opens.
// Not ported: textbox_close.h's Majora's Mask closing and textbox_indicator.h's
// springy advance icon (both redraw the box after the game stopped drawing it,
// at the UI pass's 0x00300554, from SariaUI's own draw scheduling), and the
// map page's opening overshoot (the maps' step).

#include "oot3d_saria_messages.h"
#include "oot3d_saria_pause.h"
#include "oot3d_saria_pause_buttons.h"
#include "oot3d_top_screen_config.h"
#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace Oot3dNativeGame {

namespace SariaText {

using U32 = std::uint32_t;
// TextureArchive_FindLayout: the QM record binary search (r0 the table, its
// +4 the file, r1 the id), called by TextResourceContext_LoadMessage.
inline constexpr U32 kMessageLookupPc = 0x002DF4C4U;
// A message pane's animation step: `vmov.f32 s0, s17` before its evaluation.
inline constexpr U32 kPaneStepPc = 0x002F2D7CU;
inline constexpr std::array<U32, 2> kHookPcs{kMessageLookupPc, kPaneStepPc};
inline constexpr U32 kMessage = SariaPauseGuest::kMessage;
inline constexpr U32 kMessageVtable = 0x004ED0A0U;
inline constexpr U32 kSaveContext = SariaPauseGuest::kSave;

struct CodeWord {
  U32 Address;
  U32 Word;
};
inline constexpr std::array<CodeWord, 7> kCode{{
    {0x002DF4C4U, 0xE52D4004U}, // str r4, [sp, #-4]!
    {0x002DF4C8U, 0xE5902004U}, // ldr r2, [r0, #4]
    {0x002DF4E4U, 0xE5904008U}, // ldr r4, [r0, #8]: the records
    {0x002F2C98U, 0xEEF08A40U}, // vmov.f32 s17, s0
    {0x002F2D7CU, 0xEEB00A68U}, // vmov.f32 s0, s17
    {0x002F2D80U, 0xE1A00004U}, // mov r0, r4
    {0x002F2E2CU, 0xECBD8B02U}, // vpop {d8}
}};

// presentation.ini [Textboxes].
struct Layout {
  float X = 0.0F;
  float Y = -4.6F;
  float Width = 1.05F;
  float Scale = 0.83F;
  float SignY = -77.5F; // a wooden sign's box
  SariaPause::Pose Indicator{-168.7F, 5.3F, 1.1F};
  float OpeningSpeed = 1.3F;
};

using SariaPauseDetail::Byte;
using SariaPauseDetail::Is;
using SariaPauseDetail::Pointer;
using SariaPauseDetail::Read;
using SariaPauseDetail::Transform;

// screen_model_hooks.h Select (the message's part) and ScaleBox.
template <typename M> std::optional<Transform> TextboxTransform(M &m, U32 model, const Layout &box) {
  if (!SariaPause::Valid(box.Indicator) || !std::isfinite(box.X) || !std::isfinite(box.Y) ||
      !std::isfinite(box.SignY) || !std::isfinite(box.Width) || box.Width < 1.0F || box.Width > 3.0F ||
      !std::isfinite(box.Scale) || box.Scale < 0.1F || box.Scale > 3.0F)
    return std::nullopt;
  // Message+0xF48 is the plate type, 1 wooden signage.
  const float y = box.Y + (Is(m, kMessage + 0xF48U, 1U) ? box.SignY : 0.0F);
  const auto element = SariaPauseDetail::MessageElement(m, model);
  if (!element) return std::nullopt;
  if (*element == 256U && box.X == 0.0F && y == 0.0F && box.Scale == 1.0F) return std::nullopt;
  std::array<float, 12> origin{};
  if (!SariaPauseDetail::ReadFloats(m, model + 0xCU, origin)) return std::nullopt;
  Transform t{box.X, y, 1.0F, 1.0F, origin[3], origin[7]};
  if (*element == 1U) t.ScaleX = box.Width;
  if (*element == 2U) {
    t.X += box.Indicator.X;
    t.Y += box.Indicator.Y;
    t.ScaleX = t.ScaleY = box.Indicator.Scale;
  }
  if (box.Scale == 1.0F) return t;
  const U32 plate = Read(m, kMessage + 0x56CU).value_or(0U);
  if (!Pointer(plate, 0xB4U) || !Is(m, plate, 0x004ED234U) || !Is(m, plate + 4U, kMessage + 0x168U))
    return std::nullopt;
  const U32 background = Read(m, plate + 0x64U).value_or(0U);
  if (!SariaPauseDetail::IsModel(m, background)) return std::nullopt;
  std::array<float, 12> center{};
  if (!SariaPauseDetail::ReadFloats(m, background + 0xCU, center)) return std::nullopt;
  t.X = box.X + box.Scale * (t.X - box.X + (1.0F - t.ScaleX) * (origin[3] - center[3]));
  t.Y = y + box.Scale * (t.Y - y + (1.0F - t.ScaleY) * (origin[7] - center[7]));
  t.ScaleX *= box.Scale;
  t.ScaleY *= box.Scale;
  t.AnchorX = center[3];
  t.AnchorY = center[7];
  return t;
}

// What the labels are read from: the controller buttons of the game's ZR
// (slot I), ZL (slot II), START and SELECT, the pause pages' buttons
// (oot3d_saria_pause_buttons.h), what SELECT does and the D-pad's actions
// (Up, Down, Left, Right) of each age.
struct LabelInputs {
  using Button = ThreeDsRecomp::Input::GamepadButton;
  Button Item1 = Button::None, Item2 = Button::None, Pause = Button::None, Select = Button::None;
  SariaPauseControls PauseControls{};
  bool ShouldersAreZlZr = false;
  TopScreenSelectAction SelectAction = TopScreenSelectAction::SaveScreen;
  std::array<TopScreenDpadAction, 4> Dpad{};
};

inline SariaMessages::LabelText ButtonLabel(ThreeDsRecomp::Input::GamepadButton button, bool shouldersAreZlZr) {
  using Button = ThreeDsRecomp::Input::GamepadButton;
  using namespace SariaMessages;
  switch (button) {
  case Button::DpadUp: return IconLabel(kIconDpadUp);
  case Button::DpadDown: return IconLabel(kIconDpadDown);
  case Button::DpadLeft: return IconLabel(kIconDpadLeft);
  case Button::DpadRight: return IconLabel(kIconDpadRight);
  default: return TextLabel(SwitchButtonLabel(button, shouldersAreZlZr));
  }
}

// The D-pad icon of the first direction doing `action`, unbound if none.
inline SariaMessages::LabelText DpadLabel(const std::array<TopScreenDpadAction, 4> &dpad, TopScreenDpadAction action) {
  using namespace SariaMessages;
  constexpr std::array<std::uint8_t, 4> kIcons{kIconDpadUp, kIconDpadDown, kIconDpadLeft, kIconDpadRight};
  for (std::size_t i = 0; i < dpad.size(); ++i)
    if (dpad[i] == action) return IconLabel(kIcons[i]);
  return {};
}

inline SariaMessages::Labels ResolveLabels(const LabelInputs &in) {
  using SariaMessages::Index;
  using SariaMessages::Label;
  const bool crossed = in.ShouldersAreZlZr;
  SariaMessages::Labels labels{};
  labels[Index(Label::Item1)] = ButtonLabel(in.Item1, crossed);
  labels[Index(Label::Item2)] = ButtonLabel(in.Item2, crossed);
  labels[Index(Label::Equip1)] = ButtonLabel(in.PauseControls.EquipI, crossed);
  labels[Index(Label::Equip2)] = ButtonLabel(in.PauseControls.EquipII, crossed);
  labels[Index(Label::PagePrev)] = ButtonLabel(in.PauseControls.PageLeft, crossed);
  labels[Index(Label::PageNext)] = ButtonLabel(in.PauseControls.PageRight, crossed);
  labels[Index(Label::Pause)] = ButtonLabel(in.Pause, crossed);
  labels[Index(Label::View)] = DpadLabel(in.Dpad, TopScreenDpadAction::View);
  labels[Index(Label::Ocarina)] = DpadLabel(in.Dpad, TopScreenDpadAction::Ocarina);
  labels[Index(Label::Minimap)] = in.SelectAction == TopScreenSelectAction::MinimapToggle
                                      ? ButtonLabel(in.Select, crossed)
                                      : DpadLabel(in.Dpad, TopScreenDpadAction::MinimapToggle);
  return labels;
}

// Before any binding is read: the Switch defaults (R / L items, ZL / ZR
// pages, + pauses, View on Up, Ocarina on Down).
inline SariaMessages::Labels DefaultLabels() {
  using Button = ThreeDsRecomp::Input::GamepadButton;
  LabelInputs in;
  in.ShouldersAreZlZr = true;
  in.Item1 = Button::RightTrigger;
  in.Item2 = Button::LeftTrigger;
  in.Pause = Button::Start;
  in.Select = Button::Back;
  in.PauseControls = ResolveSariaPauseControls(
      {Button::LeftShoulder, Button::RightShoulder, Button::LeftTrigger, Button::RightTrigger},
      SariaPauseButtons::Triggers, true);
  in.Dpad = kTopScreenChildDpadDefaults;
  return ResolveLabels(in);
}

} // namespace SariaText

class SariaTextRuntime {
public:
  using U32 = std::uint32_t;

  // The table the RomFS's eu.qm was built with (its bytes are not kept).
  void Install(SariaMessages::Table table) {
    mSlots = std::move(table.Slots);
    mOriginals = std::move(table.Originals);
    mSignature = table.Signature;
  }
  bool Installed() const noexcept { return !mSlots.empty(); }
  // Each refresh, from the bindings (child and adult D-pads).
  void SetLabels(const SariaMessages::Labels &child, const SariaMessages::Labels &adult) {
    std::lock_guard lock(mLabelsMutex);
    mChild = child;
    mAdult = adult;
  }
  const SariaText::Layout &Layout() const noexcept { return mLayout; }

  template <typename M> bool CodeMatches(M &m) {
    if (!mChecked) {
      mChecked = true;
      mCodeMatches = std::all_of(SariaText::kCode.begin(), SariaText::kCode.end(),
                                 [&](const auto &word) { return SariaText::Is(m, word.Address, word.Word); });
    }
    return mCodeMatches;
  }

  template <typename M> void Execute(U32 pc, oot3d::recomp::a32::GuestState &state, M &m) {
    if (!CodeMatches(m)) return;
    if (pc == SariaText::kMessageLookupPc) Refresh(m, state.r[0], state.r[1]);
    else if (pc == SariaText::kPaneStepPc) PaneStep(m, state);
  }

  // At the model draw's view (0x003FB910): the textbox's parts. True when
  // handled (the HUD's transform is then not applied).
  template <typename M> bool TransformModelView(M &m, U32 view, U32 model) {
    if (!CodeMatches(m) || SariaPauseDetail::PauseActive(m)) return false;
    const auto t = SariaText::TextboxTransform(m, model, mLayout);
    return t && SariaPauseDetail::Apply(m, view, *t);
  }

  // The message context's plate pane opening (state 2): its step scaled.
  template <typename M> void PaneStep(M &m, oot3d::recomp::a32::GuestState &state) {
    using namespace SariaText;
    if (!Is(m, kMessage, kMessageVtable) || Byte(m, kMessage + 0xCU) == 0U || Byte(m, kMessage + 0xF38U) != 2U ||
        !Is(m, kMessage + 0x56CU, state.r[4]))
      return;
    const float delta = std::bit_cast<float>(state.vfp[17]);
    const float speed = mLayout.OpeningSpeed;
    if (std::isfinite(delta) && delta > 0.0F && delta <= 2.0F && std::isfinite(speed))
      state.vfp[17] = std::bit_cast<U32>(delta * std::clamp(speed, 0.25F, 3.0F));
  }

  // The lookup of message `id` in `table`: its slots rendered again (only
  // words that differ are written).
  template <typename M> void Refresh(M &m, U32 table, U32 id) {
    using namespace SariaText;
    if (mSlots.empty()) return;
    const auto first = std::lower_bound(mSlots.begin(), mSlots.end(), id,
                                        [](const SariaMessages::Slot &slot, U32 value) { return slot.Id < value; });
    if (first == mSlots.end() || first->Id != id) return;
    const U32 base = Read(m, table + 4U).value_or(0U);
    if (!Pointer(base, mSignature + 8U) || !Is(m, base, 0x4D51U) ||
        !Is(m, base + mSignature, SariaMessages::kSignature0) ||
        !Is(m, base + mSignature + 4U, SariaMessages::kSignature1))
      return;
    SariaMessages::Labels labels;
    {
      std::lock_guard lock(mLabelsMutex);
      labels = Read(m, kSaveContext + 4U).value_or(0U) != 0U ? mChild : mAdult;
    }
    for (auto slot = first; slot != mSlots.end() && slot->Id == id; ++slot) {
      const auto original = std::span(mOriginals).subspan(slot->Original, slot->OriginalSize);
      if (!SariaMessages::Render(original, *slot->Edits, labels, mScratch) || mScratch.size() > slot->Capacity)
        mScratch.assign(original.begin(), original.end());
      const U32 size = static_cast<U32>(mScratch.size());
      mScratch.resize((mScratch.size() + 3U) & ~std::size_t{3U}, 0U);
      for (std::size_t at = 0; at < mScratch.size(); at += 4U) {
        const U32 word = static_cast<U32>(mScratch[at]) | (static_cast<U32>(mScratch[at + 1]) << 8U) |
                         (static_cast<U32>(mScratch[at + 2]) << 16U) | (static_cast<U32>(mScratch[at + 3]) << 24U);
        const U32 address = base + slot->Offset + static_cast<U32>(at);
        if (!Is(m, address, word)) m.Write32(address, word);
      }
      const U32 field = base + 16U + slot->Record * 96U + 16U + slot->Language * 8U;
      if (Is(m, field, slot->Offset) && !Is(m, field + 4U, size)) m.Write32(field + 4U, size);
    }
  }

private:
  std::vector<SariaMessages::Slot> mSlots;
  std::vector<std::uint8_t> mOriginals;
  U32 mSignature = 0U;
  std::vector<std::uint8_t> mScratch;
  std::mutex mLabelsMutex;
  SariaMessages::Labels mChild = SariaText::DefaultLabels(), mAdult = SariaText::DefaultLabels();
  SariaText::Layout mLayout{};
  bool mChecked = false;
  bool mCodeMatches = false;
};

} // namespace Oot3dNativeGame
