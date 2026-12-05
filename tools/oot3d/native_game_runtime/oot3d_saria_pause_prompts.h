// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface: the pause pages' button prompts, after SariaUI's
// pause_prompts.h and pause_prompt_layout.h (tgacquin/oot3d-sariaui
// 40703bf5, GPL-2.0-or-later). SariaUI draws them as a guest mesh from the
// RomFS's button art; here the window draws them as host UI over the game
// image (oot3d_native_a32_window_frame.cpp DrawSariaPausePrompts) with our
// font and Switch button glyphs. This header is the part tested on the host:
// which prompts a page shows and where.
//  - Items and Gear: a bottom row "<page buttons> Change tab", "A Choose",
//    "B Return", then the slots: named as on the HUD and the slot bar
//    (oot3d_saria_pause_slot_letters.h) where those read R / L, one prompt
//    "<I> / <II> - Equip to R / L" (ZR / ZL after Swap shoulders /
//    triggers); else SariaUI's "<I> - Equip to I", "<II> - Equip to II".
//    The buttons are those SariaPauseMenuInput gives the pages
//    (oot3d_saria_pause_buttons.h: by default "ZL / ZR Change tab",
//    "R / L - Equip to R / L"; SariaUI's own "L / R", "ZL", "ZR" with
//    Bumpers). A sideways Joy-Con's player sees its own buttons
//    (SidewaysGlyphOf) and the bar's I and II: by default "SL / SR Change
//    tab", "<stick> + Y Equip to I", "<stick> + X Equip to II";
//  - Map: "Move cursor" and "Return" stacked at the bottom right;
//  - the save menu (its pause_prompts.h SavePrompts): "A Select" over
//    "B Back" at the bottom right, "A OK" / "B Cancel" on its Options page,
//    fading with the prompt box and gone while saving;
//  - the page arrows: Items "<right> > Map" at the right edge, Map
//    "< <left> Items" at the left;
//  - the file select (file_select.h Prompts): "Select A" and "Back B"
//    stacked at the bottom right; name entry also shows "+ Go to OK".
//  - the song list (ocarina.h Prompts, oot3d_saria_songs.h): "Songs +" over
//    "Back B" in the list, "Cancel B" in the notes;
//  - the Game Over menu (its SavePrompts with select_only): "A Select" at
//    the bottom right, fading with the stones (oot3d_saria_death.h).
// Positions are fractions of the game image (16:9 upper screen).

#include "oot3d_saria_file_select.h"
#include "oot3d_saria_pause.h"
#include "oot3d_saria_songs.h"
#include "oot3d_saria_pause_buttons.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace Oot3dNativeGame::SariaPausePrompts {
enum class Page : std::uint8_t { None, Items, Gear, Map, Save, Options };

// pause_prompts.h SavePromptsVisible: the question's states up to 15 (its
// transitions included, so the prompts fade before saving) or Options.
template <typename M> bool SavePromptsVisible(M &m) {
  const std::uint32_t page = SariaSave::Page(m);
  return page == 3U || (page == 2U && SariaSave::SubState(m) <= 15U);
}

// The page the prompts follow: the routed pages open, not closing; the map
// once its controller runs (both controllers idle while a page builds).
template <typename M> Page CurrentPage(M &m) {
  using namespace SariaPauseDetail;
  if (!Routable(m)) return Page::None;
  if (SariaSave::Active(m))
    return !SavePromptsVisible(m) ? Page::None : SariaSave::OptionsActive(m) ? Page::Options : Page::Save;
  if (Closing(m)) return Page::None;
  if (ItemPage(m)) return Page::Items;
  if (GearPage(m)) return Page::Gear;
  return Read(m, kMap + 0x38U).value_or(0U) != 0U ? Page::Map : Page::None;
}
// The prompts' opacity: the save menu's fade with its prompt box (none while
// the save is being written, states 7..9); the pages' are opaque.
template <typename M> float Opacity(M &m, Page page) {
  if (page != Page::Save) return 1.0F;
  const std::uint32_t state = SariaSave::SubState(m);
  if (state >= 7U && state <= 9U) return 0.0F;
  return state == 15U ? 1.0F : std::clamp(SariaSave::CurrentAnimation(m).Prompt, 0.0F, 1.0F);
}

// A glyph: a round face button, a shoulder or trigger, or the stick.
enum class Glyph : std::uint8_t { None, Round, Shoulder, Stick };
// `Held`: pressed while the stick is clicked (a sideways Joy-Con's shift
// layer), drawn as the stick, "+", then the button.
struct Button {
  Glyph Shape = Glyph::None;
  std::string_view Label;
  bool Held = false;
};
// One prompt: up to two buttons ("L / R") and its text, the buttons before
// the text unless `TextFirst`.
struct Prompt {
  std::array<Button, 2> Buttons{};
  std::string_view Text;
  bool TextFirst = false;
};

inline constexpr unsigned kRowCount = 5U;
inline constexpr std::array<Prompt, 2> kMapColumn{{
    {{{{Glyph::Stick, ""}, {}}}, "Move cursor", true},
    {{{{Glyph::Round, "B"}, {}}}, "Return", true},
}};
inline constexpr std::array<Prompt, 2> kSaveColumn{{
    {{{{Glyph::Round, "A"}, {}}}, "Select"},
    {{{{Glyph::Round, "B"}, {}}}, "Back"},
}};
inline constexpr std::array<Prompt, 2> kOptionsColumn{{
    {{{{Glyph::Round, "A"}, {}}}, "OK"},
    {{{{Glyph::Round, "B"}, {}}}, "Cancel"},
}};

// A controller button's glyph: a shoulder or trigger, a face button, else
// its label as text.
constexpr Button GlyphOf(ThreeDsRecomp::Input::GamepadButton button, bool shouldersAreZlZr) noexcept {
  using B = ThreeDsRecomp::Input::GamepadButton;
  const auto label = SwitchButtonLabel(button, shouldersAreZlZr);
  switch (button) {
  case B::LeftShoulder:
  case B::RightShoulder:
  case B::LeftTrigger:
  case B::RightTrigger: return {Glyph::Shoulder, label};
  case B::A:
  case B::B:
  case B::X:
  case B::Y: return {Glyph::Round, label};
  default: return {Glyph::None, label};
  }
}

// What a sideways Joy-Con presses for a controller button
// (oot3d_native_a32_input.cpp MapSidewaysJoyCon): SL and SR are its ZL and
// ZR; under the stick click, Y (the left face) is its R and X (the top) its
// L; the faces keep their places' names, as on its HUD.
constexpr Button SidewaysGlyphOf(ThreeDsRecomp::Input::GamepadButton button, bool shouldersAreZlZr) noexcept {
  const auto label = SwitchButtonLabel(button, shouldersAreZlZr);
  if (label == "ZL") return {Glyph::Shoulder, "SL"};
  if (label == "ZR") return {Glyph::Shoulder, "SR"};
  if (label == "R") return {Glyph::Round, "Y", true};
  if (label == "L") return {Glyph::Round, "X", true};
  return GlyphOf(button, shouldersAreZlZr);
}

// The equip prompts' text: SariaUI's row puts the button as text before a
// dash ("R - Equip to I"); after a glyph, none.
constexpr std::string_view EquipText(bool second, bool dash) noexcept {
  constexpr std::array<std::string_view, 4> kTexts{"- Equip to I", "- Equip to II", "Equip to I", "Equip to II"};
  return kTexts[(dash ? 0U : 2U) + (second ? 1U : 0U)];
}
// The one equip prompt's text with the slots named as on the HUD: R and L,
// ZR (I) and ZL (II) where `swapped`.
constexpr std::string_view ShoulderEquipText(std::array<bool, 2> swapped) noexcept {
  constexpr std::array<std::string_view, 4> kTexts{"- Equip to R / L", "- Equip to ZR / L", "- Equip to R / ZL",
                                                   "- Equip to ZR / ZL"};
  return kTexts[(swapped[0] ? 1U : 0U) + (swapped[1] ? 2U : 0U)];
}

// The prompts of `page` (empty for None) and where they go.
struct Layout {
  std::array<Prompt, kRowCount> Row{};  // the bottom row, right-aligned
  unsigned RowCount = 0U;
  std::array<Prompt, 3> Column{};  // stacked at the bottom right
  unsigned ColumnCount = 0U;
  // The page arrow: none, to the right (Items > Map) or left (Map < Items).
  int Arrow = 0;
  Button ArrowButton;
  std::string_view ArrowText;
};
inline Layout LayoutFor(Page page, const SariaPauseControls &controls) {
  const bool crossed = controls.ShouldersAreZlZr;
  const auto glyph = [&](ThreeDsRecomp::Input::GamepadButton button) {
    return controls.Sideways ? SidewaysGlyphOf(button, crossed) : GlyphOf(button, crossed);
  };
  Layout l;
  switch (page) {
  case Page::Items:
    l.Arrow = 1, l.ArrowButton = glyph(controls.PageRight), l.ArrowText = "Map";
    [[fallthrough]];
  case Page::Gear:
    l.Row = {{
        {{glyph(controls.PageLeft), glyph(controls.PageRight)}, "Change tab"},
        {{{{Glyph::Round, "A"}, {}}}, "Choose"},
        {{{{Glyph::Round, "B"}, {}}}, "Return"},
    }};
    if (controls.Sideways) {
      // Its own buttons as glyphs ("<stick> + Y Equip to I").
      l.Row[3] = {{{glyph(controls.EquipI), {}}}, EquipText(false, false)};
      l.Row[4] = {{{glyph(controls.EquipII), {}}}, EquipText(true, false)};
      l.RowCount = kRowCount;
    } else if (controls.ShoulderSlots) {
      // The slots as the HUD and the slot bar name them ("R / L - Equip to
      // R / L"), the buttons as text as SariaUI's row.
      l.Row[3] = {{{{Glyph::None, SwitchButtonLabel(controls.EquipI, crossed)},
                    {Glyph::None, SwitchButtonLabel(controls.EquipII, crossed)}}},
                  ShoulderEquipText(controls.SwappedSlots)};
      l.RowCount = kRowCount - 1U;
    } else {
      // SariaUI's row: the slots' buttons as text ("R - Equip to I").
      l.Row[3] = {{{{Glyph::None, SwitchButtonLabel(controls.EquipI, crossed)}, {}}}, EquipText(false, true)};
      l.Row[4] = {{{{Glyph::None, SwitchButtonLabel(controls.EquipII, crossed)}, {}}}, EquipText(true, true)};
      l.RowCount = kRowCount;
    }
    break;
  case Page::Map:
    std::copy(kMapColumn.begin(), kMapColumn.end(), l.Column.begin());
    l.ColumnCount = static_cast<unsigned>(kMapColumn.size());
    l.Arrow = -1, l.ArrowButton = glyph(controls.PageLeft), l.ArrowText = "Items";
    break;
  case Page::Save:
    std::copy(kSaveColumn.begin(), kSaveColumn.end(), l.Column.begin());
    l.ColumnCount = static_cast<unsigned>(kSaveColumn.size());
    break;
  case Page::Options:
    std::copy(kOptionsColumn.begin(), kOptionsColumn.end(), l.Column.begin());
    l.ColumnCount = static_cast<unsigned>(kOptionsColumn.size());
    break;
  case Page::None:
    break;
  }
  return l;
}

// The file select's (or name entry's) prompts: stacked at the bottom right,
// the text before its button as in SariaUI's shot.
inline constexpr std::array<Prompt, 2> kFilesColumn{{
    {{{{Glyph::Round, "A"}, {}}}, "Select", true},
    {{{{Glyph::Round, "B"}, {}}}, "Back", true},
}};
inline constexpr std::array<Prompt, 3> kNameColumn{{
    {{{{Glyph::Round, "+"}, {}}}, "Go to OK", true},
    {{{{Glyph::Round, "A"}, {}}}, "Choose / confirm", true},
    {{{{Glyph::Round, "B"}, {}}}, "Clear", true},
}};
inline Layout LayoutFor(SariaFilesPrompts prompts) {
  Layout l;
  if (prompts == SariaFilesPrompts::Files) {
    std::copy(kFilesColumn.begin(), kFilesColumn.end(), l.Column.begin());
    l.ColumnCount = static_cast<unsigned>(kFilesColumn.size());
  }
  if (prompts == SariaFilesPrompts::Name) {
    l.Column = kNameColumn;
    l.ColumnCount = static_cast<unsigned>(kNameColumn.size());
  }
  return l;
}

// The song list's (ocarina.h Prompts): "Songs" with Start (the Switch's
// Plus) over "Back" in the list or "Cancel" in the notes, both B, stacked at
// the bottom right; "Songs" only while the toggle is available.
inline constexpr Prompt kSongsPrompt{{{{Glyph::Round, "+"}, {}}}, "Songs", true};
inline constexpr Prompt kSongsBackPrompt{{{{Glyph::Round, "B"}, {}}}, "Back", true};
inline constexpr Prompt kSongsCancelPrompt{{{{Glyph::Round, "B"}, {}}}, "Cancel", true};
inline Layout LayoutFor(const SariaSongsPrompts &prompts) {
  Layout l;
  if (prompts.Alpha <= 0.0F) return l;
  if (prompts.Songs) l.Column[l.ColumnCount++] = kSongsPrompt;
  l.Column[l.ColumnCount++] = prompts.List ? kSongsBackPrompt : kSongsCancelPrompt;
  return l;
}

// The Game Over menu's one prompt (shown at SariaDeathRuntime::PromptOpacity).
inline constexpr std::array<Prompt, 1> kDeathColumn{{
    {{{{Glyph::Round, "A"}, {}}}, "Select"},
}};
inline Layout DeathLayout() {
  Layout l;
  l.Column[0] = kDeathColumn[0], l.ColumnCount = 1U;
  return l;
}

// Sizes as fractions of the image height: the row ends where the reference
// shots' does and starts right of the page tabs (about 39% of the width).
inline constexpr float kFontHeight = 0.028F, kBottomMargin = 0.022F, kSideMargin = 0.028F;
inline constexpr float kPromptGap = 0.026F, kGlyphGap = 0.007F, kArrowY = 0.54F;

} // namespace Oot3dNativeGame::SariaPausePrompts
