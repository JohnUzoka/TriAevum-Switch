// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): touch on its routed pause
// pages. The game still hit-tests its own rectangles on the 320x240 touch
// screen, but SariaUI draws each part of the page where its layout puts it on
// the upper screen (oot3d_saria_pause_layout.h: the routed view, then each
// part about its anchor, the slot bar as a row, Gear's lower panels upright,
// the dungeon rows spaced). A point on the upper screen is taken back
// through the same draw: on an element the page draws (an item, a slot, a
// card, a gear, a dungeon item or floor, a world-map action) it lands at the
// same place inside that element's rectangle; elsewhere the Items grid's or
// the world map's own pose is undone (the arrow chooser and a dragged item
// are drawn with it), and a point that would then fall on an element drawn
// somewhere else, or off the touch screen, goes to kTouchNowhere.

#include "oot3d_saria_pause_layout.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace Oot3dNativeGame::SariaPause {

// A rectangle of the game's on the touch screen, tested inclusive of both
// edges (0x0033F428).
struct TouchRect {
  float X = 0.0F, Y = 0.0F, Width = 0.0F, Height = 0.0F;
  constexpr bool Contains(float x, float y) const {
    return x >= X && x <= X + Width && y >= Y && y <= Y + Height;
  }
};

// PauseItemsPage_UpdateTouchGrid (0x002EBA9C): 42x42 at
// PauseItemsSlot_GetPosition (0x002EB304), slot n at X 11 + 48 * (n % 6),
// Y 7 + 48 * (n / 6), the sixth column (the slot bar) at fixed places.
inline constexpr float kItemTouchSize = 42.0F;
inline constexpr std::array<std::array<float, 2>, 4> kSlotTouchCorners{{{271, 7}, {275, 73}, {263, 125}, {271, 191}}};
constexpr TouchRect ItemTouchRect(unsigned slot) {
  const unsigned column = slot % 6U, row = slot / 6U;
  return column == 5U ? TouchRect{kSlotTouchCorners[row][0], kSlotTouchCorners[row][1], kItemTouchSize, kItemTouchSize}
                      : TouchRect{11.0F + 48.0F * float(column), 7.0F + 48.0F * float(row), kItemTouchSize,
                                  kItemTouchSize};
}
// PauseGearPage_UpdateTouchSlot (0x00438F20): X, Y, width, height from
// 0x004D46F0, 0x004D475C, 0x00504D84 and 0x00504DF0.
inline constexpr std::array<TouchRect, 27> kGearTouchRects{{
    {169, 9, 42, 42},    {219, 9, 42, 42},    {269, 9, 42, 42},    {169, 57, 42, 42},   {219, 57, 42, 42},
    {269, 57, 42, 42},   {169, 105, 42, 42},  {219, 105, 42, 42},  {269, 105, 42, 42},  {125, 31, 24, 24},
    {125, 65, 24, 24},   {93, 83, 24, 24},    {61, 65, 24, 24},    {61, 31, 24, 24},    {93, 13, 24, 24},
    {61, 119, 24, 24},   {93, 119, 24, 24},   {125, 119, 24, 24},  {9, 105, 42, 42},    {15, 162, 24, 24},
    {51, 162, 24, 24},   {87, 162, 52, 24},   {169, 158, 32, 32},  {205, 158, 32, 32},  {241, 158, 32, 32},
    {277, 158, 32, 32},  {9, 34, 42, 42},
}};
// PauseDungeonMap_UpdateTouchSelection (0x004435B0): the Map, Compass and
// Boss Key, then the five floors (8 + 46 n).
inline constexpr std::array<TouchRect, 3> kDungeonItemTouchRects{{{10, 12, 42, 42}, {10, 62, 42, 42}, {10, 122, 42, 42}}};
constexpr TouchRect DungeonFloorTouchRect(unsigned floor) { return {264.0F, 8.0F + 46.0F * float(floor), 52.0F, 40.0F}; }
// PauseWorldMap_UpdateTouchAction (0x002F5CD4): its five actions.
inline constexpr std::array<TouchRect, 5> kWorldTouchRects{
    {{52, 61, 56, 32}, {216, 61, 56, 32}, {88, 145, 46, 46}, {186, 145, 46, 46}, {137, 91, 46, 46}}};
// PauseTouchButtons_Update (0x0042DF3C): the Gear, Map and Items cards,
// then its corner buttons (the first one Back's).
inline constexpr std::array<TouchRect, 3> kCardTouchRects{{{64, 202, 64, 38}, {128, 202, 64, 38}, {192, 202, 64, 38}}};
inline constexpr std::array<TouchRect, 6> kCornerTouchRects{
    {{0, 186, 52, 52}, {0, 0, 52, 52}, {266, 2, 52, 52}, {266, 186, 52, 52}, {284, 67, 41, 41}, {266, 109, 41, 41}}};
// On none of the rectangles above.
inline constexpr std::array<float, 2> kTouchNowhere{319.0F, 239.0F};

enum class TouchPage : std::uint8_t { Items, Gear, WorldMap, DungeonMap };
// The routed page shown and where its parts are now.
struct TouchView {
  TouchPage Page = TouchPage::Items;
  const Layout *Poses = nullptr;
  // The shared slide's offsets (SariaPauseRuntime::CurrentMotion).
  Motion Slide{};
  // DungeonFloorRows: the floors drawn (none read: all five).
  unsigned FloorRows = 0U;
};

// One drawn element: its rectangle, the part that draws it and its own
// steps before the part's pose.
struct TouchElement {
  TouchRect Native{};
  Part Owner = Items;
  // The slot bar's slot (Owner Slots).
  unsigned Slot = 0U;
  // An upright lower gear panel's group, by its native centre X.
  bool Upright = false;
  float GroupX = 0.0F;
  // A dungeon row's spacing (DungeonRowShift).
  float ShiftY = 0.0F;
};

// Where the upper screen shows the element's native point (x, y): the
// upload's moves (pause_detail.h CopyPositions), then the routed view.
inline std::array<float, 2> DrawnTouchPoint(const TouchElement &e, float x, float y, const TouchView &view) {
  const auto &l = *view.Poses;
  std::array<float, 2> p{x, y + e.ShiftY};
  if (e.Owner == Slots) p = SlotPoint(p[0], p[1], e.Slot, l);
  if (e.Upright) p = UprightGearIcon(p[0], p[1], e.Owner, e.GroupX);
  p = PagePoint(p[0], p[1], e.Owner, l, view.Slide);
  return PageToTop(p[0], p[1]);
}

struct TouchElements {
  std::array<TouchElement, 40> Items{};
  unsigned Count = 0U;
  void Add(const TouchElement &e) {
    if (Count < Items.size()) Items[Count++] = e;
  }
};
// The page's drawn elements (the cards the page hides are not).
inline TouchElements PageTouchElements(const TouchView &view) {
  const auto &l = *view.Poses;
  const bool items = view.Page == TouchPage::Items, gear = view.Page == TouchPage::Gear;
  TouchElements elements;
  const auto add = [&](const TouchRect &r) {
    const Part part = PagePart({r.X, r.Y, r.X + r.Width, r.Y + r.Height}, items, gear, false);
    if (!TabVisible(part, items, gear)) return;
    TouchElement e{r, part};
    if (part == Slots) e.Slot = Slot(r.Y + r.Height * 0.5F);
    if (!IsLowerGear(part) || !l.GearVertical[part - GearBottomLeft]) return elements.Add(e);
    // Upright: a rectangle across two groups (the Skulltula and its count)
    // is cut where the groups are.
    e.Upright = true;
    for (unsigned slot = 0; slot < 4U; ++slot) {
      const float from = GearSlotX(part, 0) - 18.0F + 36.0F * float(slot);
      const float left = slot == 0U ? r.X : std::max(r.X, from);
      const float right = slot == 3U ? r.X + r.Width : std::min(r.X + r.Width, from + 36.0F);
      if (right <= left) continue;
      e.Native = {left, r.Y, right - left, r.Height};
      e.GroupX = (left + right) * 0.5F;
      elements.Add(e);
    }
  };
  switch (view.Page) {
  case TouchPage::Items:
    for (unsigned slot = 0; slot < 24U; ++slot) add(ItemTouchRect(slot));
    break;
  case TouchPage::Gear:
    for (const auto &r : kGearTouchRects) add(r);
    break;
  case TouchPage::WorldMap:
    for (const auto &r : kWorldTouchRects) add(r);
    break;
  case TouchPage::DungeonMap:
    for (const auto &r : kDungeonItemTouchRects)
      elements.Add({r, DungeonItems, 0U, false, 0.0F,
                    DungeonRowShift(DungeonItems, DungeonRow(DungeonItems, r.Y + r.Height * 0.5F), l)});
    for (unsigned floor = 0; floor < 5U; ++floor) {
      if (view.FloorRows != 0U && (view.FloorRows & (1U << floor)) == 0U) continue;
      const auto r = DungeonFloorTouchRect(floor);
      elements.Add({r, DungeonFloors, 0U, false, 0.0F,
                    DungeonRowShift(DungeonFloors, DungeonRow(DungeonFloors, r.Y + r.Height * 0.5F), l,
                                    view.FloorRows)});
    }
    return elements;
  }
  for (const auto &r : kCardTouchRects) add(r);
  // Back's rectangle reaches above the cards' row: its card is Back.
  if (TabVisible(Back, items, gear)) elements.Add({kCornerTouchRects[0], Back});
  return elements;
}

// The touch point (touch-screen units) under upper-screen point (x, y).
inline std::array<float, 2> TouchPoint(float x, float y, const TouchView &view) {
  if (view.Poses == nullptr) return kTouchNowhere;
  const auto &l = *view.Poses;
  // Not laid out (CopyPositions leaves the page as it is): the view only.
  if (!Valid(l)) return TopToPage(x, y);
  const auto elements = PageTouchElements(view);
  for (unsigned i = 0; i < elements.Count; ++i) {
    const auto &e = elements.Items[i];
    const auto &r = e.Native;
    // Each step scales and moves: the drawn box maps back linearly.
    const auto a = DrawnTouchPoint(e, r.X, r.Y, view);
    const auto b = DrawnTouchPoint(e, r.X + r.Width, r.Y + r.Height, view);
    if (x >= a[0] && x <= b[0] && y >= a[1] && y <= b[1])
      return {r.X + (x - a[0]) / (b[0] - a[0]) * r.Width, r.Y + (y - a[1]) / (b[1] - a[1]) * r.Height};
  }
  if (view.Page != TouchPage::Items && view.Page != TouchPage::WorldMap) return kTouchNowhere;
  const Part part = view.Page == TouchPage::Items ? Items : Map;
  const auto page = TopToPage(x, y);
  const auto d = PartMotion(part, view.Slide);
  const auto p = Unmove(page[0] - d[0] / kScale, page[1] - d[1] / kScale, part, l.Parts[part]);
  const auto on = [&](const TouchRect &r) { return r.Contains(p[0], p[1]); };
  const bool elsewhere =
      std::any_of(elements.Items.begin(), elements.Items.begin() + elements.Count,
                  [&](const TouchElement &e) { return on(e.Native); }) ||
      std::any_of(kCardTouchRects.begin(), kCardTouchRects.end(), on) ||
      std::any_of(kCornerTouchRects.begin(), kCornerTouchRects.end(), on);
  if (elsewhere || !(p[0] >= 0.0F && p[0] < 320.0F && p[1] >= 0.0F && p[1] < 240.0F)) return kTouchNowhere;
  return p;
}

} // namespace Oot3dNativeGame::SariaPause
