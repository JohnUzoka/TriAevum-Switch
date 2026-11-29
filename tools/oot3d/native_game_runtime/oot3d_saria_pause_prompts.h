// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface: the pause pages' button prompts, after SariaUI's
// pause_prompts.h and pause_prompt_layout.h (tgacquin/oot3d-sariaui
// 40703bf5, GPL-2.0-or-later). SariaUI draws them as a guest mesh from the
// RomFS's button art; here the window draws them as host UI over the game
// image (oot3d_native_a32_window_frame.cpp DrawSariaPausePrompts) with our
// font and Switch button glyphs. This header is the part tested on the host:
// which prompts a page shows and where.
//  - Items and Gear: a bottom row "L / R Change tab", "A Choose",
//    "B Return", "ZL - Equip to I", "ZR - Equip to II" (the controls
//    SariaPauseMenuInput gives the pages);
//  - Map: "Move cursor" and "Return" stacked at the bottom right;
//  - the page arrows: Items "R > Map" at the right edge, Map "< L Items" at
//    the left;
//  - the file select (file_select.h Prompts): "Select A" and "Back B"
//    stacked at the bottom right, name entry "Choose A" and "Clear B".
// Positions are fractions of the game image (16:9 upper screen).

#include "oot3d_saria_file_select.h"
#include "oot3d_saria_pause.h"

#include <array>
#include <cstdint>
#include <string_view>

namespace Oot3dNativeGame::SariaPausePrompts {

enum class Page : std::uint8_t { None, Items, Gear, Map };

// The page the prompts follow: the routed pages open, not closing; the map
// once its controller runs (both controllers idle while a page builds).
template <typename M> Page CurrentPage(M &m) {
  using namespace SariaPauseDetail;
  if (!Routable(m) || Closing(m)) return Page::None;
  if (ItemPage(m)) return Page::Items;
  if (GearPage(m)) return Page::Gear;
  return Read(m, kMap + 0x38U).value_or(0U) != 0U ? Page::Map : Page::None;
}

// A glyph: a round face button, a shoulder or trigger, or the stick.
enum class Glyph : std::uint8_t { None, Round, Shoulder, Stick };
struct Button {
  Glyph Shape = Glyph::None;
  std::string_view Label;
};
// One prompt: up to two buttons ("L / R") and its text, the buttons before
// the text unless `TextFirst`.
struct Prompt {
  std::array<Button, 2> Buttons{};
  std::string_view Text;
  bool TextFirst = false;
};

inline constexpr unsigned kRowCount = 5U;
inline constexpr std::array<Prompt, kRowCount> kRow{{
    {{{{Glyph::Shoulder, "L"}, {Glyph::Shoulder, "R"}}}, "Change tab"},
    {{{{Glyph::Round, "A"}, {}}}, "Choose"},
    {{{{Glyph::Round, "B"}, {}}}, "Return"},
    {{{{Glyph::None, "ZL"}, {}}}, "- Equip to I"},
    {{{{Glyph::None, "ZR"}, {}}}, "- Equip to II"},
}};
inline constexpr std::array<Prompt, 2> kMapColumn{{
    {{{{Glyph::Stick, ""}, {}}}, "Move cursor", true},
    {{{{Glyph::Round, "B"}, {}}}, "Return", true},
}};

// The prompts of `page` (empty for None) and where they go.
struct Layout {
  const Prompt *Row = nullptr;  // the bottom row, right-aligned
  unsigned RowCount = 0U;
  const Prompt *Column = nullptr;  // stacked at the bottom right
  unsigned ColumnCount = 0U;
  // The page arrow: none, to the right (Items > Map) or left (Map < Items).
  int Arrow = 0;
  std::string_view ArrowButton, ArrowText;
};
inline Layout LayoutFor(Page page) {
  Layout l;
  switch (page) {
  case Page::Items:
    l.Arrow = 1, l.ArrowButton = "R", l.ArrowText = "Map";
    [[fallthrough]];
  case Page::Gear:
    l.Row = kRow.data(), l.RowCount = kRowCount;
    break;
  case Page::Map:
    l.Column = kMapColumn.data(), l.ColumnCount = static_cast<unsigned>(kMapColumn.size());
    l.Arrow = -1, l.ArrowButton = "L", l.ArrowText = "Items";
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
inline constexpr std::array<Prompt, 2> kNameColumn{{
    {{{{Glyph::Round, "A"}, {}}}, "Choose", true},
    {{{{Glyph::Round, "B"}, {}}}, "Clear", true},
}};
inline Layout LayoutFor(SariaFilesPrompts prompts) {
  Layout l;
  if (prompts == SariaFilesPrompts::Files) l.Column = kFilesColumn.data(), l.ColumnCount = 2U;
  if (prompts == SariaFilesPrompts::Name) l.Column = kNameColumn.data(), l.ColumnCount = 2U;
  return l;
}

// Sizes as fractions of the image height: the row ends where the reference
// shots' does and starts right of the page tabs (about 39% of the width).
inline constexpr float kFontHeight = 0.028F, kBottomMargin = 0.022F, kSideMargin = 0.028F;
inline constexpr float kPromptGap = 0.026F, kGlyphGap = 0.007F, kArrowY = 0.54F;

} // namespace Oot3dNativeGame::SariaPausePrompts
