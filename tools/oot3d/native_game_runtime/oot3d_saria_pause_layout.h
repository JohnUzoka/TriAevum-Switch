// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the pause pages' layout.
// Ported from SariaUI's pause_menu.h and gear_panel.h (tgacquin/oot3d-sariaui
// 40703bf5, GPL-2.0-or-later) with the values of its shipped
// defaults/presentation.ini [PauseScreen] (and [Textboxes] width). There is
// no editor: these are SariaUI's authored poses.
//
// Coordinates are the lower screen's 320x240 page units. SariaUI draws the
// routed page in the upper screen's pass with the page's own 320-unit
// projection stretched over 400 units, its view scaled by kScale (0.8 of a
// native pixel) and moved down kOffsetY; Move() then places each part about
// its anchor, with the pose's offset in upper-screen pixels.

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace Oot3dNativeGame::SariaPause {

inline constexpr float kScale = 0.8F, kOffsetY = 18.0F;

enum Part : unsigned {
  Tabs, Items, Slots, Background, Back, GearTab, MapTab, ItemsTab, Titles, GearLeft, GearRight,
  GearBottomLeft, GearBottomRight, Description, Preview, Map, LocationMap, LocationBanner, DungeonMap,
  DungeonContents, DungeonLeft, DungeonRight, DungeonBanner, DungeonItems, DungeonFloors,
  WorldLocationPanel, DungeonDescription, DungeonLocationPaper, DungeonLocationTitle, DungeonSkulltula,
  PartCount
};

struct Pose {
  float X = 0.0F, Y = 0.0F, Scale = 1.0F;
};
// A tint: 1 + Opacity * (Color - 1) per channel.
struct ColorOverlay {
  std::array<float, 3> Color{1.0F, 1.0F, 1.0F};
  float Opacity = 0.0F;
};
struct GearPanelRect {
  float X = 0.0F, Y = 0.0F, Width = 1.0F, Height = 1.0F;
};
// pause_shadow.h: a shadow `Width` x 8 units deep at `Opacity`.
struct Shadow {
  float Width = 1.0F, Opacity = 0.45F;
};
// The page tabs' soft copy (tab_shadow): `Softness` the ring radius,
// offset (X, Y), `Strength` the sixteen copies' combined opacity.
struct TabShadow {
  float Softness = 3.0F, X = 0.0F, Y = 1.0F, Strength = 0.5F;
};
// The dungeon pages' side blocks (dungeon_sides.h Blocks): a shade `Width`
// wide against each map background's inner edge (moved by X, Y), fading
// out over its last `Fade` units.
struct DungeonBlock {
  bool Enabled = true;
  float X = 0.0F, Y = 0.0F, Width = 72.0F, Height = 240.0F, Fade = 40.0F, Opacity = 0.65F;
};
// world_map.h's overworld parchment stacks: two copies of the dungeon
// parchment `Spacing` apart vertically about each pose.
struct WorldParchmentStack {
  bool Enabled = true;
  Pose Place{};
  float Spacing = 88.0F;
};
// map_top_fade.h: a colour fading down from a paper's top edge.
struct MapTopFade {
  bool Enabled = false;
  float Opacity = 0.65F, Height = 48.0F, Y = 0.0F, Softness = 1.0F;
  std::array<float, 3> Color{0.0F, 0.0F, 0.0F};
};
// An extra dungeon parchment piece (dungeon_parchment.h), its pose like the
// dungeon map's.
struct DungeonParchment {
  bool Enabled = false;
  Pose Place{};
};
// dungeon_floor_line.h: the rounded dark line behind the floor buttons.
struct DungeonFloorLine {
  bool Enabled = true;
  Pose Place{};
  float Width = 4.0F, Height = 184.0F, Opacity = 0.8F, Roundness = 1.0F;
};
// dungeon_sides.h TopShadow: a shadow cast up from the paper's top edge.
struct DungeonTopShadow {
  bool Enabled = true;
  float Height = 32.0F, Opacity = 0.65F, Y = 0.0F;
};
// pause_menu.h FloorGrowth: the selected floor (or item) grows to `Size`.
struct FloorGrowth {
  bool Enabled = false;
  float Size = 1.25F, Speed = 1.0F;
};
// pause_prompts.h PromptCorner: a soft dark corner behind the map prompts.
struct PromptCorner {
  bool Enabled = true;
  float Strength = 0.55F, Width = 128.0F, Height = 72.0F, Softness = 0.9F, X = 0.0F, Y = 0.0F;
  std::array<float, 3> Color{0.0F, 0.0F, 0.0F};
};
struct Layout {
  std::array<Pose, PartCount> Parts{};
  // The slot bar (I, X, Y, II) as a row above the items instead of a column.
  bool Horizontal = true;
  // The brown background twice, one above the other.
  bool StackBackground = true;
  float SlotContentScale = 0.87F, SlotSpacing = 0.94F, SlotContentX = -1.6F, SlotContentY = 1.6F;
  // Gear's lower panels turned upright.
  std::array<bool, 2> GearVertical{true, true};
  GearPanelRect GearPanel{-138.2F, -43.4F, 0.55F, 0.585F};
  GearPanelRect GearPanelLower{-138.2F, 46.992F, 0.55F, 0.585F};
  // The map page's two backgrounds (each stacked once).
  std::array<Pose, 2> MapBackgrounds{{{-128.0F, 15.1F, 1.0F}, {128.0F, 15.1F, 1.0F}}};
  // color_layouts layout_1 (active 0).
  ColorOverlay SlotBackground{{0.59607846F, 0.7607843F, 0.4862745F}, 1.0F};
  ColorOverlay DungeonLeftOverlay{{1.0F, 0.0F, 0.0F}, 0.66F};
  ColorOverlay DungeonRightOverlay{{1.0F, 0.0F, 0.0F}, 0.66F};
  float DungeonBrightness = 1.0F;
  std::array<float, 2> DungeonSpacing{0.95F, 1.03F}; // items, floors
  // The floor stones hidden behind the drawn floor line.
  bool HideDungeonFloorStones = true;
  float DungeonCursorScale = 0.83F;
  // [Textboxes] width: the description's background width.
  float DescriptionWidth = 1.05F;
  // pause_shadow.h.
  Shadow HeaderShadow{}, SlotsShadow{}, BackgroundShadow{}, ItemsShadow{};
  std::array<Shadow, 2> GearShadows{};
  Shadow DungeonLeftShadow{1.0F, 0.45F}, DungeonRightShadow{1.63F, 0.45F}, DungeonEdgeShadow{1.0F, 0.45F};
  bool DungeonEdgeShadows = true;
  // Solid shades over the brown background and the map pages' backgrounds.
  float BackgroundDarkness = 0.1F;
  std::array<float, 2> MapBackgroundDarkness{0.46F, 0.46F}, DungeonBackgroundDarkness{0.64F, 0.64F};
  // The bottom gradient: the view's width, 23 high, 0.49 at the bottom
  // edge (not on the map pages).
  float BottomGradientHeight = 23.0F, BottomGradientOpacity = 0.49F;
  TabShadow PageTabShadow{};
  std::array<DungeonBlock, 2> DungeonBlocks{{{true, -164.2F, 0.0F, 72.0F, 240.4F, 24.8F, 0.75F},
                                             {true, 164.4F, 0.0F, 72.0F, 240.0F, 24.8F, 0.75F}}};
  // The maps (world_map.h, dungeon_sides.h, map_time_tint.h, ...).
  float MapDarkness = 0.0F;
  // The location panel's key tile and Skulltula moved together (map\skulltula_*).
  float WorldSkulltulaX = 4.4F, WorldSkulltulaY = 0.0F, WorldSkulltulaScale = 1.0F;
  bool WorldMapTimeTint = true;
  std::array<WorldParchmentStack, 3> WorldParchments{{{true, {-17.0F, -6.2F, 1.05F}, 128.6F},
                                                      {true, {130.4F, -18.2F, 1.05F}, 88.0F},
                                                      {true, {-155.8F, -17.0F, 1.06F}, 88.0F}}};
  float WorldParchmentBlend = 75.9F, WorldParchmentDarkness = 0.11F;
  bool WorldMapOutline = true;
  float WorldMapShadowOpacity = 0.0F, WorldMapShadowWidth = 0.0F;
  MapTopFade WorldMapTopFade{true, 0.65F, 56.0F, 0.0F, 1.0F, {0.22058821F, 0.16572739F, 0.096237018F}};
  MapTopFade DungeonMapTopFade{true, 0.44F, 61.2F, 0.0F, 1.0F, {0.23289901F, 0.11768383F, 0.091414757F}};
  std::array<DungeonParchment, 3> DungeonParchments{
      {{true, {81.2F, 32.0F, 1.0F}}, {true, {-81.0F, -68.2F, 1.0F}}, {true, {81.2F, -68.8F, 1.0F}}}};
  float ParchmentBlend = 31.4F;
  DungeonTopShadow DungeonMapTopShadow{true, 8.3F, 0.45F, 0.0F};
  DungeonFloorLine FloorLine{true, {1.2F, 12.4F, 1.04F}, 42.0F, 184.0F, 0.59F, 0.56F};
  FloorGrowth DungeonFloorGrowth{true, 1.13F, 3.48F};
  PromptCorner WorldPromptVignette{true, 0.33F, 114.2F, 72.0F, 0.9F, 0.0F, 0.0F, {0.0F, 0.0F, 0.0F}};
  PromptCorner DungeonPromptVignette{true, 0.55F, 128.0F, 72.0F, 0.9F, 0.0F, 0.0F, {0.0F, 0.0F, 0.0F}};
  // The shared open/close slide (pause_header.h transition_seconds).
  float TransitionSeconds = 0.108F;
};
// Off in SariaUI's defaults and not ported: the background vignette, the
// map's side shadows, frame and extension, the dungeon pages' particles.

inline Layout DefaultLayout() {
  Layout l;
  auto &p = l.Parts;
  p[Tabs] = {0.0F, 0.0F, 1.0F};
  p[Items] = {-112.2F, 21.3F, 0.71F};
  p[Slots] = {-239.7F, -91.3F, 0.79F};
  p[Background] = {-142.1F, 41.7F, 0.63F};
  p[Back] = {0.0F, 45.0F, 0.25F};
  p[GearTab] = {-109.1F, 9.6F, 0.76F};
  p[MapTab] = {-143.3F, 9.6F, 0.76F};
  p[ItemsTab] = {-168.5F, 9.6F, 0.76F};
  p[Titles] = {-169.7F, -9.4F, 0.73F};
  p[GearLeft] = {-91.4F, -26.4F, 0.74F};
  p[GearRight] = {-214.4F, 64.2F, 0.73F};
  p[GearBottomLeft] = {-26.3F, -102.7F, 0.74F};
  p[GearBottomRight] = {-155.9F, -10.7F, 0.74F};
  p[Description] = {74.5F, -0.7F, 0.62F};
  p[Preview] = {52.7F, 8.3F, 0.87F};
  p[Map] = {-4.2F, 14.3F, 1.28F};
  p[LocationMap] = {104.0F, 234.6F, 0.18F};
  p[LocationBanner] = {0.0F, -179.7F, 0.71F};
  p[DungeonMap] = {-81.0F, 31.8F, 1.0F};
  p[DungeonContents] = {-3.4F, 7.0F, 1.31F};
  p[DungeonLeft] = {-161.0F, 0.0F, 1.1F};
  p[DungeonRight] = {143.4F, -2.2F, 1.1F};
  p[DungeonBanner] = {-0.8F, -12.8F, 0.99F};
  p[DungeonItems] = {-35.2F, 11.6F, 0.8F};
  p[DungeonFloors] = {39.0F, -15.2F, 0.65F};
  p[WorldLocationPanel] = {-11.5F, -8.3F, 0.84F};
  p[DungeonDescription] = {0.0F, 4.4F, 0.71F};
  p[DungeonLocationPaper] = {0.0F, -179.7F, 0.71F};
  p[DungeonLocationTitle] = {0.0F, -179.7F, 0.71F};
  p[DungeonSkulltula] = {214.8F, -3.2F, 1.26F};
  return l;
}

inline bool Valid(const Pose &p) {
  return std::isfinite(p.X) && std::abs(p.X) <= 400.0F && std::isfinite(p.Y) && std::abs(p.Y) <= 240.0F &&
         std::isfinite(p.Scale) && p.Scale >= 0.1F && p.Scale <= 3.0F;
}
inline bool ValidSlotContents(const Layout &l) {
  return std::isfinite(l.SlotContentScale) && l.SlotContentScale >= 0.25F && l.SlotContentScale <= 2.0F &&
         std::isfinite(l.SlotSpacing) && l.SlotSpacing >= 0.25F && l.SlotSpacing <= 2.0F &&
         std::isfinite(l.SlotContentX) && std::abs(l.SlotContentX) <= 240.0F && std::isfinite(l.SlotContentY) &&
         std::abs(l.SlotContentY) <= 240.0F;
}
inline bool Valid(const Layout &l) {
  if (!ValidSlotContents(l)) return false;
  return std::all_of(l.Parts.begin(), l.Parts.end(), [](const Pose &p) { return Valid(p); });
}

inline std::array<float, 3> OverlayTint(const ColorOverlay &overlay) {
  const float opacity = std::isfinite(overlay.Opacity) ? std::clamp(overlay.Opacity, 0.0F, 1.0F) : 0.0F;
  std::array<float, 3> tint{};
  for (unsigned c = 0; c < 3U; ++c) {
    const float color = std::isfinite(overlay.Color[c]) ? std::clamp(overlay.Color[c], 0.0F, 1.0F) : 1.0F;
    tint[c] = 1.0F + opacity * (color - 1.0F);
  }
  return tint;
}

inline constexpr std::array<std::array<float, 2>, PartCount> kAnchors{{
    {128, 220}, {128, 100}, {288, 120}, {160, 120}, {28, 220}, {100, 220}, {160, 220}, {220, 220},
    {200, 24},  {79, 78},   {241, 78},  {79, 174},  {241, 174}, {200, 190}, {200, 100}, {128, 100},
    {200, 104}, {200, 200}, {160, 120}, {160, 120}, {32, 120},  {288, 120}, {160, 20},  {32, 120},
    {288, 120}, {252, 172}, {200, 190}, {200, 200}, {200, 200}, {80, 20}}};

constexpr bool IsDungeon(Part p) { return p >= DungeonMap && p <= DungeonFloors; }
constexpr bool IsTab(Part p) { return p >= Back && p <= ItemsTab; }
// Map is reached from Items with R and left with L: its card row is hidden,
// and the Map card is removed from the Items and Gear pages.
constexpr bool TabVisible(Part p, bool items, bool gear) { return !IsTab(p) || (p != MapTab && (items || gear)); }
constexpr bool IsLowerGear(Part p) { return p == GearBottomLeft || p == GearBottomRight; }
constexpr bool IsGearOverlay(Part p) { return p >= GearLeft && p <= GearBottomRight; }

inline float GearSlotX(Part p, unsigned slot) {
  // The final left-hand group is the Skulltula count beside its icon.
  if (p == GearBottomLeft && slot == 3U) return 128.0F;
  return (p == GearBottomLeft ? 27.0F : 185.0F) + 36.0F * float(slot);
}
inline unsigned GearSlot(Part p, float x) {
  return static_cast<unsigned>(std::clamp(std::floor((x - GearSlotX(p, 0) + 18.0F) / 36.0F), 0.0F, 3.0F));
}
// A lower gear panel turned upright (GearVertical): each icon and its cursor
// (`centerX` the quad's native centre) move as a group about the anchor so
// their art stays upright, one group under the other.
inline std::array<float, 2> UprightGearIcon(float x, float y, Part p, float centerX) {
  const float anchor = kAnchors[p][0], center = GearSlotX(p, GearSlot(p, centerX));
  return {x + anchor - center, y + center - anchor};
}
// The part of a quad with none of its own (CopyPositions' last case), by
// its native bounds `b` (left, top, right, bottom) on the page shown.
inline Part PagePart(const std::array<float, 4> &b, bool itemPage, bool gearPage, bool arrowChooser) {
  const float cx = (b[0] + b[2]) * 0.5F, cy = (b[1] + b[3]) * 0.5F;
  return arrowChooser                  ? Items
         : itemPage && b[0] >= 256.0F ? Slots
         : b[1] >= 198.0F             ? (cx < 64.0F ? Back : cx < 140.0F ? GearTab : cx < 198.0F ? MapTab : ItemsTab)
         : gearPage ? (cy < 152.0F ? (cx < 160.0F ? GearLeft : GearRight) : (cx < 160.0F ? GearBottomLeft : GearBottomRight))
                    : (itemPage ? Items : Map);
}
inline unsigned Slot(float y) { return y < 62.0F ? 0U : y < 120.0F ? 1U : y < 180.0F ? 2U : 3U; }
inline constexpr std::array<std::array<float, 2>, 4> kSlotCenters{{{292, 28}, {296, 94}, {284, 146}, {292, 212}}};
// Upright slot art inside the rail; the long green background is separate.
inline std::array<float, 2> SlotCenter(unsigned slot, const Layout &l) {
  const auto c = kSlotCenters[slot];
  const float centerY = 120.0F + l.SlotContentY;
  return l.Horizontal ? std::array{288.0F + (c[1] - 120.0F) * l.SlotSpacing + l.SlotContentX, centerY}
                      : std::array{c[0] + l.SlotContentX, centerY + (c[1] - 120.0F) * l.SlotSpacing};
}
inline std::array<float, 2> SlotPoint(float x, float y, unsigned slot, const Layout &l) {
  const auto c = kSlotCenters[slot], target = SlotCenter(slot, l);
  return {target[0] + (x - c[0]) * l.SlotContentScale, target[1] + (y - c[1]) * l.SlotContentScale};
}
inline std::array<float, 2> Move(float x, float y, Part part, const Pose &p) {
  const auto a = kAnchors[part];
  return {a[0] + (x - a[0]) * p.Scale + p.X / kScale, a[1] + (y - a[1]) * p.Scale + p.Y / kScale};
}
// The inverse of Move.
inline std::array<float, 2> Unmove(float x, float y, Part part, const Pose &p) {
  const auto a = kAnchors[part];
  return {a[0] + (x - a[0] - p.X / kScale) / p.Scale, a[1] + (y - a[1] - p.Y / kScale) / p.Scale};
}
// The routed page's view: where the upper screen shows a page point
// (upper-screen units, 400 across), and what the view draws at an upper
// point.
inline std::array<float, 2> PageToTop(float x, float y) {
  return {200.0F + (x - 160.0F) * kScale, 120.0F + kOffsetY + (y - 120.0F) * kScale};
}
inline std::array<float, 2> TopToPage(float x, float y) {
  return {160.0F + (x - 200.0F) / kScale, 120.0F + (y - 120.0F - kOffsetY) / kScale};
}
// The world map's location panel follows the map and then its own pose.
inline std::array<float, 2> MoveWorldLocation(float x, float y, const Layout &l) {
  const auto a = kAnchors[WorldLocationPanel];
  const auto center = Move(a[0], a[1], Map, l.Parts[Map]), point = Move(x, y, Map, l.Parts[Map]);
  const auto p = l.Parts[WorldLocationPanel];
  if (p.X == 0.0F && p.Y == 0.0F && p.Scale == 1.0F) return point;
  return {center[0] + (point[0] - center[0]) * p.Scale + p.X / kScale,
          center[1] + (point[1] - center[1]) * p.Scale + p.Y / kScale};
}
// The dungeon Skulltula's offsets are local to the parchment.
inline std::array<float, 2> MoveDungeonSkulltula(float x, float y, const Layout &l) {
  const auto paper = l.Parts[DungeonLocationPaper], icon = l.Parts[DungeonSkulltula];
  const float topX = 200.0F + (-92.0F + icon.X + (x - 80.0F) * kScale * icon.Scale) * paper.Scale + paper.X;
  const float topY = 200.0F + (22.0F + icon.Y + (y - 20.0F) * kScale * icon.Scale) * paper.Scale + paper.Y;
  return TopToPage(topX, topY);
}

// Dungeon rows: the row centres are spaced, each well, icon, number and
// cursor keeping its size and offsets. The key row belongs to the items.
inline float DungeonRowCenter(Part part, unsigned row) {
  return part == DungeonFloors ? 27.0F + 46.0F * float(row) : row == 3U ? 178.0F : 33.0F + 50.0F * float(row);
}
inline unsigned DungeonRow(Part part, float y) {
  const unsigned count = part == DungeonFloors ? 5U : 4U;
  unsigned best = 0U;
  for (unsigned i = 1; i < count; ++i)
    if (std::abs(y - DungeonRowCenter(part, i)) < std::abs(y - DungeonRowCenter(part, best))) best = i;
  return best;
}
inline float DungeonRowShift(Part part, unsigned row, const Layout &l, unsigned floorRows = 0U) {
  if (part != DungeonItems && part != DungeonFloors) return 0.0F;
  const float spacing = l.DungeonSpacing[part == DungeonFloors ? 1U : 0U];
  const float factor = std::isfinite(spacing) ? std::clamp(spacing, 0.2F, 3.0F) : 1.0F;
  if (part == DungeonFloors && row < 5U && (floorRows & (1U << row)) != 0U) {
    const unsigned count = static_cast<unsigned>(std::popcount(floorRows & 31U));
    const unsigned rank = static_cast<unsigned>(std::popcount(floorRows & ((1U << row) - 1U)));
    // Stone centres are 28 + 46 * row (0x004D4E94, a 52x40 stone), the
    // available rows compacted about the floor line.
    const float center = 120.0F + 46.0F * (float(rank) - float(count - 1U) * 0.5F) * factor;
    const float lineY = Valid(l.FloorLine.Place) ? l.FloorLine.Place.Y : 0.0F;
    return center - (28.0F + 46.0F * float(row)) + lineY / (kScale * l.Parts[DungeonFloors].Scale);
  }
  return (DungeonRowCenter(part, row) - kAnchors[part][1]) * (factor - 1.0F);
}

// Gear's green panels (gear_panel.h Make): nine slices of the large upper
// green region of the gear atlas (512x256, pixels 0..158 x 0..144), borders
// two pixels thick whatever the size.
struct GearPanelQuads {
  std::array<std::array<float, 12>, 9> Positions{};
  std::array<std::array<float, 8>, 9> Uvs{};
  unsigned Count = 0U;
};
inline bool Valid(const GearPanelRect &p) {
  return Valid(Pose{p.X, p.Y, 1.0F}) && std::isfinite(p.Width) && p.Width >= 0.1F && p.Width <= 3.0F &&
         std::isfinite(p.Height) && p.Height >= 0.05F && p.Height <= 3.0F;
}
inline GearPanelQuads MakeGearPanel(const GearPanelRect &p) {
  GearPanelQuads g;
  if (!Valid(p)) return g;
  const float left = 160.0F - 160.0F * p.Width + p.X / kScale;
  const float top = 100.0F - 94.0F * p.Height + p.Y / kScale;
  const std::array<float, 4> x{left, left + 2.0F, left + 320.0F * p.Width - 2.0F, left + 320.0F * p.Width};
  const std::array<float, 4> y{top, top + 2.0F, top + 188.0F * p.Height - 2.0F, top + 188.0F * p.Height};
  constexpr std::array<std::array<float, 2>, 3> u{{{0.5F, 2.5F}, {2.5F, 157.5F}, {2.5F, 0.5F}}};
  constexpr std::array<std::array<float, 2>, 3> v{{{0.5F, 2.5F}, {2.5F, 142.5F}, {2.5F, 0.5F}}};
  for (unsigned row = 0; row < 3U; ++row)
    for (unsigned col = 0; col < 3U; ++col) {
      const unsigned q = row * 3U + col;
      g.Positions[q] = {x[col], y[row], 0, x[col + 1], y[row], 0, x[col], y[row + 1], 0, x[col + 1], y[row + 1], 0};
      g.Uvs[q] = {u[col][0] / 512.0F, 1.0F - v[row][0] / 256.0F, u[col][1] / 512.0F, 1.0F - v[row][0] / 256.0F,
                  u[col][0] / 512.0F, 1.0F - v[row][1] / 256.0F, u[col][1] / 512.0F, 1.0F - v[row][1] / 256.0F};
    }
  g.Count = 9U;
  return g;
}

// pause_header.h's shared slide: on opening the panels come in from the
// left, the slot row from above and the page cards from below, over
// TransitionSeconds with a smoothstep, and leave the same way on the
// accepted close. Each travel reaches past its parts' farthest edge in the
// 16:9 view (upper-screen units). The map pages' art stays at rest.
inline constexpr float kWideWidth = 240.0F * 16.0F / 9.0F;
inline float ShadowWidth(const Shadow &s) { return std::isfinite(s.Width) ? std::clamp(s.Width, 0.1F, 4.0F) : 1.0F; }
inline float ShadowOpacity(const Shadow &s) {
  return std::isfinite(s.Opacity) ? std::clamp(s.Opacity, 0.0F, 1.0F) : 0.45F;
}
inline float ShadowReach(const Shadow &s) { return s.Opacity > 0.0F ? 8.0F * ShadowWidth(s) : 0.0F; }

struct Travels {
  float Panels = 0.0F, Slots = 0.0F, Bottom = 0.0F;
};
inline float PanelTravel(const Layout &l) {
  const float edge = (400.0F - kWideWidth) * 0.5F;
  const auto &bg = l.Parts[Background], &items = l.Parts[Items], &map = l.Parts[Map];
  float right = std::max(200.0F + 128.0F * bg.Scale + bg.X + ShadowReach(l.BackgroundShadow) * bg.Scale,
                         200.0F + kScale * (-32.0F + 124.0F * items.Scale) + items.X);
  right = std::max(right, 200.0F + kScale * (-32.0F + 192.0F * map.Scale) + map.X);
  for (const auto &g : {l.GearPanel, l.GearPanelLower}) right = std::max(right, 200.0F + 160.0F * kScale * g.Width + g.X);
  for (const auto &b : l.MapBackgrounds) right = std::max(right, 200.0F + 128.0F * b.Scale + b.X);
  constexpr std::array<float, 7> dungeonExtent{104, 160, 40, 42, 96, 40, 42};
  for (unsigned i = DungeonMap; i <= DungeonFloors; ++i) {
    const auto &p = l.Parts[i];
    const float shadow = i == DungeonRight ? ShadowReach(l.DungeonRightShadow) : 0.0F;
    right = std::max(right, 200.0F + kScale * (kAnchors[i][0] - 160.0F + (dungeonExtent[i - DungeonMap] + shadow) * p.Scale) + p.X);
  }
  for (unsigned side = 0; side < 2U; ++side) {
    const auto &b = l.DungeonBlocks[side];
    const auto &p = l.MapBackgrounds[side];
    right = std::max(right, 200.0F + p.X + (side ? -128.0F : 128.0F) * p.Scale + b.X +
                                (side ? 0.0F : std::clamp(b.Width, 0.0F, 600.0F)));
  }
  const auto &dungeon = l.Parts[DungeonMap];
  right = std::max(right, 200.0F + 104.0F * kScale * dungeon.Scale + dungeon.X + ShadowReach(l.DungeonEdgeShadow));
  for (unsigned i = GearLeft; i <= GearBottomRight; ++i)
    right = std::max(right, 200.0F + kScale * (kAnchors[i][0] - 160.0F + 100.0F * l.Parts[i].Scale) + l.Parts[i].X);
  return std::max(0.0F, right - edge) + 1.0F;
}
inline float SlotsTravel(const Layout &l) {
  const auto &slots = l.Parts[Slots];
  float bottom = l.Horizontal ? 32.0F : 120.0F;
  for (unsigned slot = 0; slot < 4U; ++slot)
    bottom = std::max(bottom, SlotCenter(slot, l)[1] - 120.0F + (slot == 1U || slot == 2U ? 26.0F : 28.0F) * l.SlotContentScale);
  return std::max(0.0F, 138.0F + slots.Y + kScale * slots.Scale * (bottom + ShadowReach(l.SlotsShadow)));
}
inline float BottomTravel(const Layout &l) {
  float distance = 0.0F;
  for (unsigned i = Back; i <= ItemsTab; ++i) {
    const auto part = static_cast<Part>(i);
    auto p = Move(kAnchors[i][0], 198.0F, part, l.Parts[i]);
    p = Move(p[0], p[1], Tabs, l.Parts[Tabs]);
    distance = std::max(distance, 240.0F - kOffsetY - kScale * p[1]);
  }
  return distance + 1.0F;
}
inline Travels SlideTravels(const Layout &l) { return {PanelTravel(l), SlotsTravel(l), BottomTravel(l)}; }

// The offsets at `progress` (0 out, 1 at rest), upper-screen units.
// `Panel`: the world map location panel's rise (oot3d_saria_maps.h).
struct Motion {
  float X = 0.0F, Slots = 0.0F, Bottom = 0.0F, Title = 0.0F, Panel = 0.0F;
};
inline float Remaining(float progress) {
  const float p = std::clamp(progress, 0.0F, 1.0F);
  return 1.0F - p * p * (3.0F - 2.0F * p);
}
// `title`: the header's own offset (the titles and the dungeon banner).
inline Motion SlideMotion(const Travels &t, float progress, bool mapPage, bool dungeonPage, float title) {
  const float rest = Remaining(progress);
  return {mapPage ? 0.0F : -t.Panels * rest, -t.Slots * rest, dungeonPage ? 0.0F : t.Bottom * rest, title};
}
inline std::array<float, 2> PartMotion(Part p, const Motion &m) {
  const bool x = p == Items || p == Map || p == WorldLocationPanel || p == Background || IsDungeon(p) || IsGearOverlay(p);
  return {x ? m.X : 0.0F, p == Slots                         ? m.Slots
                          : p == Titles || p == DungeonBanner ? m.Title
                          : IsTab(p)                          ? m.Bottom
                          : p == WorldLocationPanel           ? m.Panel
                                                              : 0.0F};
}
// Move, then the slide (pause_menu.h AnimatedMove).
inline std::array<float, 2> AnimatedMove(float x, float y, Part part, const Pose &p, const Motion &m) {
  const auto v = Move(x, y, part, p);
  const auto d = PartMotion(part, m);
  return {v[0] + d[0] / kScale, v[1] + d[1] / kScale};
}
// A point of `part` at its pose (a card then at the cards' pose) and the
// slide.
inline std::array<float, 2> PagePoint(float x, float y, Part part, const Layout &l, const Motion &motion) {
  auto p = Move(x, y, part, l.Parts[part]);
  if (IsTab(part)) p = Move(p[0], p[1], Tabs, l.Parts[Tabs]);
  const auto d = PartMotion(part, motion);
  return {p[0] + d[0] / kScale, p[1] + d[1] / kScale};
}

} // namespace Oot3dNativeGame::SariaPause
