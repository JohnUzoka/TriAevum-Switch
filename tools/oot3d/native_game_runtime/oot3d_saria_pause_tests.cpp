// SariaUI pause pages (oot3d_saria_pause.h): the route through the upper
// pass, a page's quad moved in its upload slot, the routed view, the slot
// row's cursor steps, the gear panels, the authored layout, the shared
// slide and the close that waits for it, the shadows, the cards' pressed
// looks, the arrow chooser's dim, the closing preview and the description;
// the save menu routed with them (oot3d_saria_save.h): its parts, backdrop,
// prompts, the native tint and the quit blackout.
#include "oot3d_saria_pause_prompts.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <thread>

namespace {

using namespace Oot3dNativeGame;
using SariaPauseGuest::kItems;
using SariaPauseGuest::kUi;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

bool Near(float value, float expected) { return std::abs(value - expected) < 1e-4F; }

struct FakeMemory {
  std::map<std::uint32_t, std::uint32_t> Words;
  bool Read32(std::uint32_t address, std::uint32_t *value) {
    const auto it = Words.find(address);
    if (it == Words.end()) return false;
    *value = it->second;
    return true;
  }
  bool Write32(std::uint32_t address, std::uint32_t value) {
    Words[address] = value;
    return true;
  }
  void PutFloat(std::uint32_t address, float value) { Words[address] = std::bit_cast<std::uint32_t>(value); }
  float Float(std::uint32_t address) const { return std::bit_cast<float>(Words.at(address)); }
};

constexpr std::uint32_t kPlay = 0x08500000U;
constexpr std::uint32_t kMesh = 0x08400000U;
constexpr std::uint32_t kDescriptor = 0x08410000U;
constexpr std::uint32_t kBuffer = 0x08420000U;
constexpr std::uint32_t kSource = 0x08430000U;
constexpr std::uint32_t kModel = 0x08440000U;
constexpr std::uint32_t kView = 0x08600000U;

// The pause up in a gameplay scene, its Items page open (state 2).
FakeMemory PauseMemory() {
  FakeMemory m;
  for (const auto &word : kSariaPauseCode) m.Words[word.Address] = word.Word;
  for (const auto &word : kSariaMapsCode) m.Words[word.Address] = word.Word;
  for (const auto &word : SariaSave::kCode) m.Words[word.Address] = word.Word;
  for (const auto &word : GuestUi::kGuestUiCode) m.Words[word.Address] = word.Word;
  m.Words[kUi + 0xCU] = kPlay;
  m.Words[kUi + 0x14U] = 1U;
  m.Words[kUi + 0x20U] = 0U;
  m.Words[kUi + 0x24U] = 1U;
  m.Words[kPlay + 0x100U] = 3U;
  m.Words[kItems + 0x34U] = 2U;
  return m;
}

// The Items controller's model owns `kMesh`, whose next upload slot (two
// buffers, current 0, four vertices) is kBuffer.
void AddItemsMesh(FakeMemory &m) {
  m.Words[kItems + 0x20U] = kModel;
  m.Words[kModel] = SariaPauseGuest::kModelVtable;
  m.Words[kModel + 4U] = kMesh;
  m.Words[kModel + 0x10U] = 0U;
  m.Words[kModel + 0x1E0U] = 0U;
  m.Words[kMesh] = kDescriptor;
  m.Words[kDescriptor + 0xCU] = 4U;
  m.Words[kDescriptor + 0x1CU] = 0U;
  m.Words[kMesh + 0x124U] = 0U;
  m.Words[kMesh + 0x128U] = 2U;
  m.Words[kMesh + 0x1A0U + 4U] = kBuffer;
  for (std::uint32_t i = 0; i < 12U; ++i) m.Words[kBuffer + 4U * i] = 0U;
}

void TestRoute() {
  auto m = PauseMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  std::uint32_t blocks = 0U;
  Require(pause.CodeMatches(m), "the EUR words match");
  Require(pause.Routable(m), "the Items page routes");
  Require(!pause.ExecuteRoute(m, state, &result, &blocks), "no route before the upper target");
  pause.ObserveTarget(0x401U, true);
  Require(!pause.ExecuteRoute(m, state, &result, &blocks), "the lower target does not arm");
  pause.ObserveTarget(0x400U, true);
  state.r[13] = 0x0FFFF000U;
  Require(pause.ExecuteRoute(m, state, &result, &blocks) && result.pc == kSariaPauseQueueCall &&
              state.r[14] == kSariaPauseRoutePc && blocks == 1U,
          "the queue's own call first, returning to the route");
  Require(!pause.Drawing(), "not drawing during the queue");
  Require(pause.ExecuteRoute(m, state, &result, &blocks) && result.pc == kSariaPauseUiDraw &&
              state.r[14] == kSariaPauseRouteResumePc,
          "then PauseUi_Draw, returning past the queue's call");
  Require(pause.Drawing(), "drawing the routed page");
  pause.EndRoute();
  Require(!pause.Drawing(), "the draw returned");
  Require(!pause.ExecuteRoute(m, state, &result, &blocks), "once a frame");
  Require(pause.TakeRoutedDraw() && !pause.TakeRoutedDraw(), "the lower pass skips its draw once");
  // The save menu is routed with the pages.
  m.Words[SariaPauseGuest::kSaveMenu + 0x28U] = 2U;
  Require(pause.Routable(m), "with the save menu open");
  pause.ObserveTarget(0x400U, pause.Routable(m));
  Require(pause.ExecuteRoute(m, state, &result, &blocks) && result.pc == kSariaPauseQueueCall,
          "the save menu routes too");
  // Other code: nothing.
  auto other = PauseMemory();
  other.Words[0x0036759CU] = 0U;
  SariaPauseRuntime differs;
  Require(!differs.Routable(other) && differs.CodeDiffers(), "another module is left alone");
}

void TestItemsQuad() {
  auto m = PauseMemory();
  AddItemsMesh(m);
  const std::array<float, 12> quad{10, 10, 0, 52, 10, 0, 10, 52, 0, 52, 52, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kSource + 4U * i, quad[i]);
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kMesh, state.r[1] = 48U, state.r[2] = kSource;
  Require(!pause.Execute(kSariaPausePositionsPc, state, m, true), "the upload continues natively");
  Require(state.r[1] == 0U, "its tail copy copies nothing");
  const auto layout = SariaPause::DefaultLayout();
  // Before any routed frame the slide is out: the parts sit off to the left.
  const auto motion = pause.CurrentMotion(m);
  Require(motion.X < -400.0F && motion.Slots < 0.0F && motion.Bottom > 0.0F, "the slide starts out of view");
  for (unsigned v = 0; v < 4U; ++v) {
    const auto p = SariaPause::AnimatedMove(quad[v * 3U], quad[v * 3U + 1U], SariaPause::Items,
                                            layout.Parts[SariaPause::Items], motion);
    Require(Near(m.Float(kBuffer + v * 12U), p[0]) && Near(m.Float(kBuffer + v * 12U + 4U), p[1]),
            "the grid quad moved with the Items pose and the slide into the slot");
  }
  // A slot icon (right column) to its place in the slot row.
  const std::array<float, 12> slot{271, 7, 0, 313, 7, 0, 271, 49, 0, 313, 49, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kSource + 4U * i, slot[i]);
  state.r[1] = 48U;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  const auto point = SariaPause::SlotPoint(271, 7, 0, layout);
  const auto expected =
      SariaPause::AnimatedMove(point[0], point[1], SariaPause::Slots, layout.Parts[SariaPause::Slots], motion);
  Require(Near(m.Float(kBuffer), expected[0]) && Near(m.Float(kBuffer + 4U), expected[1]),
          "the slot icon moved into the slot row, from above");
  // Larger than the slot: native.
  m.PutFloat(kBuffer, 0.0F);
  state.r[1] = 96U;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  Require(state.r[1] == 96U && m.Float(kBuffer) == 0.0F, "an upload past the slot's capacity is native");
  // An unowned mesh: native.
  m.Words[kModel + 4U] = kMesh + 0x1000U;
  state.r[1] = 48U;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  Require(state.r[1] == 48U, "another mesh is left alone");
}

void PutIdentityView(FakeMemory &m) {
  const std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kView + 4U * i, identity[i]);
}

void TestModelView() {
  auto m = PauseMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  PutIdentityView(m);
  Require(!pause.TransformModelView(m, kView, kModel), "no page model outside the routed draw");
  pause.ObserveTarget(0x400U, true);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  Require(pause.TransformModelView(m, kView, kModel), "a routed model's view");
  // 0.8 of a native pixel on 400 units (x 0.64 of the 320-unit page), 18 down.
  Require(Near(m.Float(kView), 0.64F) && Near(m.Float(kView + 20U), 0.8F) &&
              Near(m.Float(kView + 12U), 160.0F * 0.36F) && Near(m.Float(kView + 28U), 18.0F + 120.0F * 0.2F),
          "the routed page's view");
  pause.EndRoute();
  // The page title keeps its pose while the pages are open.
  PutIdentityView(m);
  m.Words[SariaPauseGuest::kAction + 0x28U] = kModel;
  Require(pause.TransformModelView(m, kView, kModel), "the page title");
  const auto titles = SariaPause::DefaultLayout().Parts[SariaPause::Titles];
  Require(Near(m.Float(kView), titles.Scale) && Near(m.Float(kView + 12U), titles.X + 200.0F * (1.0F - titles.Scale)),
          "the page title's pose about its anchor");
}

void TestNavigationAndPanels() {
  using namespace SariaPauseDetail;
  Require((HorizontalItemStep(0, 0, 0x40U) == std::array<std::uint32_t, 2>{5U, 0U}), "up from the grid to the slots");
  Require((HorizontalItemStep(4, 0, 0x40U) == std::array<std::uint32_t, 2>{5U, 3U}), "up from the last column");
  Require((HorizontalItemStep(5, 1, 0x80U) == std::array<std::uint32_t, 2>{1U, 0U}), "down from a slot to the grid");
  Require((HorizontalItemStep(5, 3, 0x10U) == std::array<std::uint32_t, 2>{5U, 0U}), "along the slot row");
  Require((HorizontalItemStep(2, 1, 0x20U) == std::array<std::uint32_t, 2>{1U, 1U}), "left in the grid");
  const auto layout = SariaPause::DefaultLayout();
  Require(SariaPause::Valid(layout), "the authored layout is valid");
  const auto panel = SariaPause::MakeGearPanel(layout.GearPanel);
  Require(panel.Count == 9U, "nine slices a panel");
  Require(Near(panel.Positions[8][9] - panel.Positions[0][0], 320.0F * layout.GearPanel.Width),
          "the panel's width");
  for (SariaPause::Part part : {SariaPause::Items, SariaPause::Slots, SariaPause::GearLeft}) {
    const auto pose = layout.Parts[part];
    const auto moved = SariaPause::Move(100, 60, part, pose);
    const auto back = SariaPause::Unmove(moved[0], moved[1], part, pose);
    Require(Near(back[0], 100) && Near(back[1], 60), "Unmove inverts Move");
  }
  // Gear's nearest target to the right.
  GearPoints points{};
  for (unsigned i = 0; i < points.size(); ++i) points[i] = {float(i) * 10.0F, 0.0F};
  points[1] = {10.0F, 0.0F};
  Require(GearNeighbor(points, 0U, 0x10U) == 1U, "right to the nearest target");
  Require(GearNeighbor(points, 0U, 0x20U) == 0xFFFFFFFFU, "an outer edge keeps the selection");
}

// pause_header.h's shared slide: travels past the parts' edges, eased.
void TestSlide() {
  using namespace SariaPause;
  const auto layout = DefaultLayout();
  const auto t = SlideTravels(layout);
  // SariaUI's defaults: the dungeon's right stone reaches farthest (494.2,
  // past the 16:9 view's edge at -13.3), the slot row 72, the cards 50.8.
  Require(std::abs(t.Panels - (494.235F + 40.0F / 3.0F + 1.0F)) < 0.01F, "the panels' travel");
  Require(std::abs(t.Slots - 71.98F) < 0.01F && std::abs(t.Bottom - 50.776F) < 0.01F,
          "the slot row's and cards' travels");
  const auto out = SlideMotion(t, 0.0F, false, false, -40.0F), rest = SlideMotion(t, 1.0F, false, false, 0.0F);
  Require(Near(out.X, -t.Panels) && Near(out.Slots, -t.Slots) && Near(out.Bottom, t.Bottom), "out of view at 0");
  Require(rest.X == 0.0F && rest.Slots == 0.0F && rest.Bottom == 0.0F, "at rest at 1");
  Require(Near(Remaining(0.5F), 0.5F) && SlideMotion(t, 0.0F, true, true, 0.0F).X == 0.0F &&
              SlideMotion(t, 0.0F, true, true, 0.0F).Bottom == 0.0F,
          "smoothstep; the map pages' art stays");
  Require(PartMotion(Items, out)[0] == out.X && PartMotion(GearLeft, out)[0] == out.X &&
              PartMotion(Slots, out)[1] == out.Slots && PartMotion(ItemsTab, out)[1] == out.Bottom &&
              PartMotion(Titles, out)[1] == -40.0F && PartMotion(Preview, out)[0] == 0.0F,
          "each part's share");
}

// pause_shadow.h: the texture, the pieces and their clipping.
void TestShadowGeometry() {
  namespace S = SariaPauseShadow;
  Require(S::kTexture[0] == 255U && S::kTexture[7U * 64U + 63U] == 0U, "opaque at x 0, clear at x 63");
  Require(S::kTexture[1] < 255U && S::kTexture[2] == 255U, "the falloff across, uniform down");
  GuestUi::QuadGeometry<16> g;
  S::Perimeter(g, {100, 100, 200, 150}, 8.0F, 0.45F);
  Require(g.Count == 8U, "four edges and four corners");
  Require(Near(g.Positions[1], 158.0F) && Near(g.Positions[4], 150.0F) && Near(g.Colors[3], 0.45F), "the bottom edge");
  GuestUi::QuadGeometry<1> band;
  S::Add(band, {0, 0, 100, 10}, 0.5F, false, true);
  GuestUi::QuadGeometry<4> cut;
  S::ClipShadow(cut, band, 0U, {40, -5, 60, 20});
  Require(cut.Count == 2U && Near(cut.Positions[6], 40.0F) && Near(cut.Positions[12], 60.0F), "cut around the panel");
  const auto header = S::HeaderShadow(SariaPause::DefaultLayout(), 29.0F, -120.0F, 520.0F);
  Require(header.Count == 1U && Near(header.Positions[4], S::ToPage(0.0F, 29.0F)[1]) &&
              Near(header.Positions[1], S::ToPage(0.0F, 37.0F)[1]),
          "the header's shadow, eight deep, in page units");
  GuestUi::QuadGeometry<S::kPanelQuads> gear;
  S::GearPanels(gear, SariaPause::DefaultLayout(), 1.0F, 0.0F);
  // Each ring's edge over the other panel keeps its gap's strip only.
  Require(gear.Count == 16U, "the gear rings, cut where the panels meet");
  GuestUi::QuadGeometry<S::kTabQuads> tabs;
  std::array<float, 16> color{};
  color.fill(1.0F);
  S::TabCopies(tabs, {0, 0, 0, 10, 0, 0, 0, 10, 0, 10, 10, 0}, {}, color, {});
  Require(tabs.Count == 16U && tabs.Colors[0] == 0.0F && tabs.Colors[3] > 0.0F && tabs.Colors[3] < 0.05F,
          "sixteen faint black copies a stone");
}

// The Items page's panel shadows from its brown background.
void TestPanelShadows() {
  auto m = PauseMemory();
  constexpr std::uint32_t kBg = 0x08700000U, kBgMesh = 0x08710000U, kBgDesc = 0x08720000U, kLive = 0x08730000U;
  m.Words[kUi + 0x10U] = kBg;
  m.Words[kBg + 4U] = kBgMesh;
  const std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kBg + 0xCU + 4U * i, identity[i]);
  m.Words[kBgMesh] = kBgDesc;
  m.Words[kBgDesc + 0xCU] = 4U;
  m.Words[kBgMesh + 0x124U] = 0U;
  m.Words[kBgMesh + 0x1A0U] = kLive;
  const std::array<float, 12> screen{0, 0, 0, 320, 0, 0, 0, 240, 0, 320, 240, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kLive + 4U * i, screen[i]);
  const auto layout = SariaPause::DefaultLayout();
  const auto g = SariaPauseDetail::PanelShadows(m, layout, {}, 1.0F);
  // The gradient's pieces either side of the panel, the panel's edge and shade.
  Require(g.Count == 4U, "gradient, edge and shade");
  const auto bg = layout.Parts[SariaPause::Background];
  const auto brown = SariaPauseShadow::ToTop({0, 0, 320, 240}, bg);
  const auto shade = SariaPauseShadow::ToPage(brown.Right, brown.Bottom);
  Require(Near(g.Positions[3U * 12U + 6U], shade[0]) && Near(g.Positions[3U * 12U + 7U], shade[1]) &&
              Near(g.Colors[3U * 16U + 3U], layout.BackgroundDarkness),
          "the brown panel's shade in page units");
  // The map page: the two backgrounds' shades only.
  m.Words[kItems + 0x34U] = 0U;
  Require(SariaPauseDetail::PanelShadows(m, layout, {}, 1.0F).Count == 2U, "the map backgrounds' shades");
}

// The accepted close waits for the slide; the cards' pressed looks rest;
// the arrow chooser keeps the page's colours.
void TestCloseAndCards() {
  auto m = PauseMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  m.Words[SariaPauseGuest::kMenuCounter] = 0x01000000U; // open
  pause.ObserveTarget(0x400U, true);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  pause.EndRoute();
  Require(pause.HeaderProgress() > 0.0F, "the slide came in");
  Require(!pause.Execute(kSariaPauseItemsClosePc, state, m, true), "no hold while open");
  m.Words[SariaPauseGuest::kMenuCounter] = 0U; // the accepted close
  state.r[0] = 7U;
  Require(pause.Execute(kSariaPauseItemsClosePc, state, m, true) == std::optional<std::uint32_t>{0x00433E64U} &&
              state.r[0] == 0U,
          "the exit waits while the slide is in");
  for (int i = 0; i < 20 && pause.HeaderProgress() > 0.0F; ++i) {
    // The slide runs on the clock.
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    pause.ObserveTarget(0x400U, true);
    (void)pause.ExecuteRoute(m, state, &result, nullptr);
    (void)pause.ExecuteRoute(m, state, &result, nullptr);
    pause.EndRoute();
  }
  Require(pause.HeaderProgress() == 0.0F, "the slide left");
  Require(result.pc == kSariaPauseRouteResumePc && state.r[15] == kSariaPauseRouteResumePc,
          "then the pages are no longer drawn");
  Require(pause.Execute(kSariaPauseGearClosePc, state, m, true) == std::optional<std::uint32_t>{0x00424A24U} &&
              state.r[0] == 1U,
          "then the exit is done");
  // The cards.
  auto open = PauseMemory();
  state.r[5] = kItems, state.r[1] = 5U;
  Require(pause.Execute(kSariaPauseItemsTabPressPcs[1], state, open, true) == std::optional<std::uint32_t>{0x00445438U} &&
              state.r[1] == 2U,
          "a pressed Items card rests");
  state.r[5] = SariaPauseGuest::kGear;
  Require(!pause.Execute(kSariaPauseItemsTabPressPcs[0], state, open, true), "another controller's is left alone");
  Require(pause.Execute(kSariaPauseGearTabPressPcs[2], state, open, true) == std::optional<std::uint32_t>{0x00438CB0U},
          "a pressed Gear card rests");
  // The arrow chooser's dim.
  open.Words[kItems + 0x34U] = 12U;
  open.Words[kItems + 0x38U] = 1U;
  open.Words[kItems + 0x24U] = 0x08800000U;
  state.r = {};
  state.r[0] = 0x08800000U, state.r[1] = 37U, state.r[8] = kItems, state.r[14] = 0x004459ECU;
  Require(pause.Execute(kSariaPauseDimPc, state, open, true) == std::optional<std::uint32_t>{0x004459ECU},
          "the chooser's dim returns at once");
  state.r[14] = 0x00400000U;
  Require(!pause.Execute(kSariaPauseDimPc, state, open, true), "other callers dim");
}

// pause_menu.h sites 15/16: the item preview leaves with the close.
void TestClosingPreview() {
  auto m = PauseMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  constexpr std::uint32_t kOwner = 0x08900000U, kPreview = 0x08910000U, kEntries = 0x08920000U;
  m.Words[SariaPauseGuest::kAction + 0x34U] = kOwner;
  m.Words[kOwner + 0xFCU] = kPreview;
  m.Words[kPreview] = SariaPauseGuest::kPreviewVtable;
  m.Words[kEntries + 8U] = kPreview;
  state.r[8] = kEntries, state.r[4] = 1U;
  Require(!pause.Execute(kSariaPauseOpaqueQueuePc, state, m, true), "drawn while open");
  m.Words[SariaPauseGuest::kMenuCounter] = 0U;
  pause.ObserveTarget(0x400U, true);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  pause.EndRoute();
  state.r[8] = kEntries, state.r[4] = 1U;
  Require(pause.Execute(kSariaPauseTranslucentQueuePc, state, m, true) == std::optional<std::uint32_t>{0x002FAD9CU} &&
              state.r[5] == 0U && state.r[0] == kEntries + 8U,
          "skipped as an empty entry while closing");
  state.r[4] = 0U;
  Require(!pause.Execute(kSariaPauseOpaqueQueuePc, state, m, true), "other models are drawn");
}

// oot3d_saria_maps.h: the world map page with the location banner held back
// for after the header, tinted and faded; the banner's early setup; the
// maps' exits waiting for the slide; the dungeon entrance; the world map's
// colours.
FakeMemory WorldMapMemory() {
  auto m = PauseMemory();
  m.Words[kItems + 0x34U] = 0U;
  m.Words[SariaPauseGuest::kGear + 0x18U] = 0U;
  m.Words[SariaPauseGuest::kMap + 0x38U] = 1U;
  m.Words[SariaPauseGuest::kMinimap + 0x50U] = 0U;
  m.Words[SariaPauseGuest::kMenuCounter] = 0x01000000U;
  m.Words[0x00587964U] = 0x8000U; // noon: no tint
  return m;
}
void TestMaps() {
  for (const auto pc : kSariaMapsHookPcs) Require(IsSariaMapsHookPc(pc) && !IsSariaPauseHookPc(pc), "the maps' own hooks");
  constexpr std::uint32_t kBannerOwner = 0x08700000U, kBanner = 0x08710000U, kCaller = 0x00123450U;
  auto m = WorldMapMemory();
  m.Words[SariaPauseGuest::kAction + 0x38U] = kBannerOwner;
  m.Words[kBannerOwner + 4U] = kBanner;
  m.Words[kBanner] = SariaPauseGuest::kModelVtable;
  for (std::uint32_t at = 0; at < 0x1E4U; at += 4U) m.Words.try_emplace(kBanner + at, 0U);
  for (std::uint32_t c = 0; c < 4U; ++c) m.PutFloat(kBanner + 0xF0U + c * 4U, 0.5F);
  const auto layout = SariaPause::DefaultLayout();
  SariaMaps maps;
  oot3d::recomp::a32::GuestState state{};
  maps.Advance(m, layout, 1.0F, true, false, 1.0F / 60.0F);
  maps.BeginFrame();
  state.r[0] = kBanner, state.r[14] = kCaller, state.r[5] = 55U;
  const SariaMapsFrame upper{layout, false, true, 1.0F, {}};
  Require(maps.Execute(kSariaMapsModelDrawPc, state, m, upper) == std::optional<std::uint32_t>{kCaller},
          "the upper queue's banner is held back");
  state.r[0] = kModel;
  Require(!maps.Execute(kSariaMapsModelDrawPc, state, m, upper), "other models draw");
  // After the header: the banner drawn, tinted by half the clock's tint and
  // its fade, then everything as it was.
  const SariaMapsFrame routed{layout, true, true, 1.0F, {}};
  state.r[0] = 1U, state.r[14] = SariaMaps::kHeaderPc;
  Require(maps.BeginForeground(state, m, routed) == std::optional<std::uint32_t>{kSariaMapsModelDrawPc} &&
              state.r[0] == kBanner && state.r[14] == SariaMaps::kHeaderPc,
          "the banner's draw returns to the header hook");
  Require(Near(m.Float(kBanner + 0xF0U), 0.5F) && Near(m.Float(kBanner + 0xFCU), 0.5F), "no tint at noon");
  Require(!maps.Execute(kSariaMapsModelDrawPc, state, m, routed), "our own draw runs natively");
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kView + i * 4U, i % 5U == 0U ? 1.0F : 0.0F);
  Require(maps.TransformModelView(m, kView, kBanner, layout), "the banner's view");
  const auto p = layout.Parts[SariaPause::LocationBanner];
  Require(Near(m.Float(kView), p.Scale * SariaPause::kScale) && Near(m.Float(kView + 20U), p.Scale) &&
              Near(m.Float(kView + 28U), p.Y + 200.0F * (1.0F - p.Scale)),
          "at its pose, 0.8 wide in the page's projection");
  m.Words[0x00587964U] = 0U; // midnight
  Require(!maps.Resume(state, m, routed) && state.r[0] == 1U && state.r[5] == 55U, "the header's registers back");
  Require(Near(m.Float(kBanner + 0xF0U), 0.5F), "its material back");
  // Midnight tints the next one.
  maps.BeginFrame();
  state.r[0] = kBanner, state.r[14] = kCaller;
  (void)maps.Execute(kSariaMapsModelDrawPc, state, m, upper);
  (void)maps.BeginForeground(state, m, routed);
  Require(Near(m.Float(kBanner + 0xF8U), 0.5F * (1.0F + 0.72F) * 0.5F) && Near(m.Float(kBanner + 0xFCU), 0.5F),
          "the night's blue, half strength");
  (void)maps.Execute(kSariaMapsModelDrawPc, state, m, routed);
  (void)maps.Resume(state, m, routed);
  // Not on another page: dropped.
  m.Words[kItems + 0x34U] = 2U;
  maps.BeginFrame();
  state.r[0] = kBanner, state.r[14] = kCaller;
  Require(maps.Execute(kSariaMapsModelDrawPc, state, m, upper) == std::optional<std::uint32_t>{kCaller},
          "a stale banner on the Items page is not drawn");
  Require(!maps.BeginForeground(state, m, routed), "and not held");

  // The dungeon's icon group (boss key, compass, map and the banner's
  // Skulltula) is held back in the routed draw and drawn after the header
  // in the page's own view, above the side blocks.
  {
    constexpr std::uint32_t kIcons = 0x08900000U, kIconModel = 0x08910000U, kIconMesh = 0x08920000U,
                            kIconDesc = 0x08930000U;
    auto d = WorldMapMemory();
    d.Words[SariaPauseGuest::kMinimap + 0x50U] = 1U;
    d.Words[SariaPauseGuest::kMap + 0x20U] = kIcons;
    for (std::uint32_t at = 0; at < 0x228U; at += 4U) d.Words.try_emplace(kIcons + at, 0U);
    d.Words[kIcons + 8U] = kIconModel;
    d.Words[kIcons + 0x224U] = 4U;
    for (std::uint32_t at = 0; at < 0x1E4U; at += 4U) d.Words.try_emplace(kIconModel + at, 0U);
    d.Words[kIconModel] = SariaPauseGuest::kModelVtable;
    d.Words[kIconModel + 4U] = kIconMesh;
    for (std::uint32_t at = 0; at < 0x1A8U; at += 4U) d.Words.try_emplace(kIconMesh + at, 0U);
    d.Words[kIconMesh] = kIconDesc;
    d.Words[kIconDesc + 0xCU] = 16U;
    SariaMaps icons;
    icons.BeginFrame();
    icons.BeginRoute();
    state = {};
    state.r[0] = kIconModel, state.r[14] = kCaller;
    Require(icons.Execute(kSariaMapsModelDrawPc, state, d, routed) == std::optional<std::uint32_t>{kCaller},
            "the icon group is held back in the routed draw");
    state.r[14] = SariaMaps::kHeaderPc;
    Require(icons.BeginForeground(state, d, routed) == std::optional<std::uint32_t>{kSariaMapsModelDrawPc} &&
                state.r[0] == kIconModel,
            "and drawn after the header");
    Require(!icons.TransformModelView(d, kView, kIconModel, layout), "in the routed page's view");
  }

  // The banner's setup during the world map's entrance (state 9).
  auto entry = WorldMapMemory();
  SariaPauseRuntime pause;
  entry.Words[SariaPauseGuest::kMap + 0x38U] = 9U;
  entry.Words[SariaPauseGuest::kAction + 0x38U] = 0U;
  entry.Words[kPlay + 0x104U] = 0x51U;
  state = {};
  state.r[6] = kPlay, state.r[4] = 77U, state.vfp[3] = 99U;
  Require(pause.Execute(kSariaMapsLocationSetupPc, state, entry, true) ==
                  std::optional<std::uint32_t>{kSariaMapsLocationSetupCall} &&
              state.r[0] == kPlay && state.r[14] == kSariaMapsLocationSetupPc,
          "the game's banner setup, returning to the hook");
  state.r[4] = 0U, state.vfp[3] = 0U;
  Require(!pause.Execute(kSariaMapsLocationSetupPc, state, entry, true) && state.r[4] == 77U && state.vfp[3] == 99U,
          "then every register as it was");
  entry.Words[kPlay + 0x104U] = 0x10U;
  Require(!pause.Execute(kSariaMapsLocationSetupPc, state, entry, true), "not in a dungeon scene");

  // The exits wait for the slide: closing with the slide out, done.
  auto closing = WorldMapMemory();
  closing.Words[SariaPauseGuest::kMenuCounter] = 0U;
  state = {};
  Require(pause.Execute(kSariaMapsDungeonClosePc, state, closing, true) ==
                  std::optional<std::uint32_t>{kSariaMapsDungeonClosePc + 8U} &&
              state.r[0] == 1U,
          "the dungeon's exit helper reports done");
  closing.Words[kSariaMapsWorldCloseLiteral] = 0x3F800000U;
  Require(pause.Execute(kSariaMapsWorldClosePc, state, closing, true) ==
                  std::optional<std::uint32_t>{kSariaMapsWorldCloseDonePc} &&
              state.vfp[16] == 0x3F800000U,
          "the world's exit loop goes on, its vldr done");
  auto open = WorldMapMemory();
  Require(!pause.Execute(kSariaMapsWorldClosePc, state, open, true), "not while open");

  // The dungeon map's entrance clears its offsets at once.
  auto dungeon = WorldMapMemory();
  dungeon.Words[SariaPauseGuest::kMinimap + 0x50U] = 1U;
  dungeon.Words[SariaPauseGuest::kMap + 0x38U] = 7U;
  dungeon.Words[SariaPauseGuest::kMap + 0x44U] = 3U;
  Require(!pause.Execute(kSariaMapsDungeonEntryPc, state, dungeon, true) &&
              dungeon.Words[SariaPauseGuest::kMap + 0x44U] == 0U,
          "the dungeon entrance's last step");

  // The world map's colours: the location panel by its fade.
  auto colors = WorldMapMemory();
  constexpr std::uint32_t kHelper = 0x08800000U, kUvs = 0x08810000U, kSrc = 0x08820000U, kDst = 0x08830000U;
  colors.Words[SariaPauseGuest::kMap] = kMesh;
  colors.Words[SariaPauseGuest::kMap + 4U] = kModel;
  colors.Words[SariaPauseGuest::kMap + 0x10U] = kHelper;
  colors.Words[kModel] = SariaPauseGuest::kModelVtable;
  colors.Words[kModel + 4U] = kMesh;
  colors.Words[kHelper] = 30U;
  colors.Words[kHelper + 0x14U] = kUvs;
  colors.Words[kHelper + 0x18U] = kSrc;
  for (std::uint32_t i = 0; i < 30U * 16U; ++i) colors.PutFloat(kSrc + i * 4U, 1.0F), colors.Words[kDst + i * 4U] = 0U;
  for (std::uint32_t i = 0; i < 30U * 8U; ++i) colors.PutFloat(kUvs + i * 4U, 0.0F);
  Require(SariaMapsDetail::CopyWorldMapColors(colors, layout, kMesh, kDst, kSrc, 30U * 64U, 0.25F) &&
              Near(colors.Float(kDst + (12U * 16U + 3U) * 4U), 0.25F) && Near(colors.Float(kDst + 3U * 4U), 1.0F),
          "the panel fades, the rest keeps its alpha");
  Require(!SariaMapsDetail::CopyWorldMapColors(colors, layout, kMesh, kDst, kSrc, 30U * 64U, 1.0F),
          "nothing to change at rest at noon");
}

// pause_description.h: built and revealed in one update.
void TestDescription() {
  using SariaPauseGuest::kMessage;
  auto m = PauseMemory();
  m.Words[kMessage] = 0x004ED0A0U;
  m.Words[kMessage + 0xCU] = 1U;
  m.Words[kMessage + 0xF40U] = 0x705U;
  m.Words[kMessage + 0xF38U] = 3U;
  m.Words[kMessage + 0xEB4U] = 0U;
  m.Words[kMessage + 0xFA4U] = 3U;
  m.Words[kMessage + 0xFC8U] = 0x0101U;
  m.Words[kMessage + 0xFCCU] = 5U;
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kMessage, state.r[13] = 0x0FFFF000U;
  Require(!pause.Execute(kSariaDescriptionUpdatePc, state, m, true), "the update runs natively");
  state.r[4] = kMessage, state.r[13] -= 24U;
  state.r[0] = kMessage + 0xEACU, state.r[1] = 2U;
  (void)pause.Execute(kSariaDescriptionRevealPc, state, m, true);
  Require(state.r[1] == 4096U, "the whole text a reveal tick");
  Require(pause.Execute(kSariaDescriptionEpiloguePc, state, m, true) ==
              std::optional<std::uint32_t>{kSariaDescriptionDispatchPc},
          "preparation runs again in this update");
  m.Words[kMessage + 0xF38U] = 13U;
  (void)pause.Execute(kSariaDescriptionDispatchPc, state, m, true);
  Require(m.Words[kMessage + 0xFA4U] == 1U, "the replacement wait cut to one update");
  Require(pause.Execute(kSariaDescriptionCleanupPc, state, m, true) ==
                  std::optional<std::uint32_t>{kSariaDescriptionCleanupCall} &&
              state.r[14] == kSariaDescriptionEpiloguePc && state.r[0] == kMessage + 0x44U &&
              m.Words[kMessage + 0xFC8U] == 0x0100U && m.Words[kMessage + 0xFCCU] == 0U,
          "the cleanup called with the frame kept");
  m.Words[kMessage + 0xF38U] = 5U;
  Require(!pause.Execute(kSariaDescriptionEpiloguePc, state, m, true), "a waiting text returns");
  state.r[0] = kMessage + 0xEACU, state.r[1] = 2U;
  (void)pause.Execute(kSariaDescriptionRevealPc, state, m, true);
  Require(state.r[1] == 2U, "the next update's reveal is its own");
  // Dialogue keeps its pace.
  m.Words[kMessage + 0xF40U] = 0x1000U;
  state.r[0] = kMessage, state.r[13] = 0x0FFFF000U;
  (void)pause.Execute(kSariaDescriptionUpdatePc, state, m, true);
  state.r[0] = kMessage + 0xEACU, state.r[1] = 2U;
  (void)pause.Execute(kSariaDescriptionRevealPc, state, m, true);
  Require(state.r[1] == 2U, "other messages type out");
}

} // namespace

// pause_input.h: R from Items touches the hidden Map tab, the outward R on
// the map is swallowed; with the default bindings the controller's L/R are
// the pages' and its ZL/ZR the I (3DS ZR) / II (3DS ZL) slots.
void TestMenuInput() {
  using In = SariaPauseMenuInput;
  // The default bindings' bits of the controller's buttons.
  constexpr std::uint32_t kL = In::Zl, kR = In::Zr, kZl = In::L, kZr = In::R;
  auto m = PauseMemory();
  In input;
  std::uint32_t buttons = kR;
  auto touch = input.Filter(m, buttons, true, true);
  Require(touch == std::optional<std::uint16_t>{170U} && buttons == 0U, "R from Items touches the Map tab");
  for (int i = 0; i < 9; ++i) buttons = kR, touch = input.Filter(m, buttons, true, true);
  Require(touch && buttons == 0U, "the touch holds ten polls, R kept from the guest");
  m.Words[kItems + 0x34U] = 0U;  // the map is open
  buttons = kR;
  Require(!input.Filter(m, buttons, true, true) && buttons == 0U, "the map swallows an outward R");
  buttons = 0U;
  input.Filter(m, buttons, true, true);
  buttons = kL;
  Require(input.Filter(m, buttons, true, true) == std::optional<std::uint16_t>{220U}, "L from the map touches Items");
  In slots;
  buttons = 0U;
  slots.Filter(m, buttons, true, true);
  buttons = kZl;
  Require(!slots.Filter(m, buttons, true, true) && buttons == In::Zr, "ZL is slot I's (3DS ZR)");
  buttons = 0U;
  slots.Filter(m, buttons, true, true);
  buttons = kZr;
  Require(!slots.Filter(m, buttons, true, true) && buttons == In::Zl, "ZR is slot II's (3DS ZL)");
  m.Words[kUi + 0x14U] = 0U;
  buttons = kZr;
  Require(!slots.Filter(m, buttons, true, true) && buttons == 0U, "closing holds the moved shoulder");
  buttons = 0U;
  slots.Filter(m, buttons, true, true);
  buttons = kZr;
  Require(!slots.Filter(m, buttons, true, true) && buttons == kZr, "gameplay keeps its buttons");
  In custom;
  m.Words[kUi + 0x14U] = 1U;
  m.Words[kItems + 0x34U] = 2U;
  buttons = In::R;
  Require(custom.Filter(m, buttons, true, false) == std::optional<std::uint16_t>{170U},
          "other bindings: the 3DS R pages");
}

// pause_header.h: the tiled header across the wide view, in the routed
// page's units, tinted; its slide.
void TestHeader() {
  GuestUi::QuadGeometry<SariaPauseDetail::kHeaderQuads> g;
  const std::array<float, 8> atlas{0.5F, 0.25F, 0.75F, 0.25F, 0.5F, 0.5F, 0.75F, 0.5F};
  Require(SariaPauseDetail::HeaderGeometry(g, -11.0F, atlas) && g.Count == SariaPauseDetail::kHeaderQuads,
          "the header's tiles");
  // (left, bottom) of the first tile: upper-screen (-120, 29).
  Require(Near(g.Positions[0], 160.0F + (-120.0F - 200.0F) / 0.8F) &&
              Near(g.Positions[1], 120.0F + (29.0F - 138.0F) / 0.8F),
          "the first tile in page units");
  const unsigned last = (SariaPauseDetail::kHeaderQuads - 1U) * 12U;
  Require(Near(g.Positions[last + 6], 160.0F + (520.0F - 200.0F) / 0.8F), "the last tile ends at 520");
  Require(Near(g.Colors[0], SariaPauseDetail::kHeaderTint[0]) && Near(g.Colors[3], 1.0F), "tinted, opaque");
  Require(Near(SariaPauseDetail::HeaderOffset(0.0F), -40.0F) && Near(SariaPauseDetail::HeaderOffset(1.0F), 0.0F),
          "the slide's travel");
}

void TestPrompts() {
  using namespace SariaPausePrompts;
  auto m = PauseMemory();
  Require(CurrentPage(m) == Page::Items, "the Items page's prompts");
  const auto items = LayoutFor(Page::Items);
  Require(items.RowCount == kRowCount && items.Arrow == 1 && items.ArrowText == "Map", "Items: the row, R > Map");
  const auto map = LayoutFor(Page::Map);
  Require(map.RowCount == 0U && map.ColumnCount == 2U && map.Arrow == -1, "Map: the column, < L Items");
  Require(LayoutFor(Page::Gear).Arrow == 0, "Gear: no arrow");
  m.Words[kItems + 0x34U] = 0U;
  Require(CurrentPage(m) == Page::None, "no page while the next builds");
}

// The save question open (page 2, state 3: selectable, Save chosen), its
// atlas mesh (78 quads) with every quad at the origin but the Save stone
// (quad 6), the Options button (18) and a parked Don't Save stone (10).
FakeMemory SaveMemory() {
  using SariaSave::kOwner;
  auto m = PauseMemory();
  m.Words[kItems + 0x34U] = 0U;
  m.Words[kOwner + 0x28U] = 2U;
  m.Words[kOwner + 0x24U] = 3U;
  m.Words[kOwner + 0x2CU] = 9U;
  m.Words[kOwner + 0x34U] = 1U;
  m.Words[kOwner + 0x38U] = 0U;
  m.Words[kOwner] = kMesh;
  m.Words[kMesh] = kDescriptor;
  m.Words[kDescriptor + 0xCU] = 78U * 4U;
  m.Words[kDescriptor + 0x1CU] = 0U;
  m.Words[kMesh + 0x124U] = 0U;
  m.Words[kMesh + 0x128U] = 2U;
  m.Words[kMesh + 0x1A0U + 4U] = kBuffer;
  for (std::uint32_t i = 0; i < 78U * 28U; ++i) m.Words[kBuffer + 4U * i] = 0U;
  for (std::uint32_t i = 0; i < 78U * 12U; ++i) m.PutFloat(kSource + 4U * i, 0.0F);
  const auto put = [&](unsigned q, float x0, float y0, float x1, float y1) {
    const std::array<float, 12> v{x0, y0, 0, x1, y0, 0, x0, y1, 0, x1, y1, 0};
    for (unsigned i = 0; i < 12U; ++i) m.PutFloat(kSource + q * 48U + i * 4U, v[i]);
  };
  put(6U, 164, 96, 284, 144);
  put(10U, 400, 96, 520, 144);
  put(18U, 100, 200, 220, 236);
  return m;
}

void TestSaveMenu() {
  using SariaSave::kOwner;
  auto m = SaveMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kMesh, state.r[1] = 78U * 48U, state.r[2] = kSource;
  Require(!pause.Execute(kSariaPausePositionsPc, state, m, true) && state.r[1] == 0U, "the save atlas is ours");
  // Save stone: its pose (0, -12.7, 0.91) about (224, 120); the y offset is
  // in upper-screen units (/0.8 in the page's).
  Require(Near(m.Float(kBuffer + 6U * 48U), 224.0F - 60.0F * 0.91F) &&
              Near(m.Float(kBuffer + 6U * 48U + 4U), 120.0F - 24.0F * 0.91F - 12.7F / 0.8F),
          "the Save stone moved with its pose");
  const auto collapsed = [&](unsigned q) {
    return m.Float(kBuffer + q * 48U + 12U) == m.Float(kBuffer + q * 48U) &&
           m.Float(kBuffer + q * 48U + 36U) == m.Float(kBuffer + q * 48U);
  };
  Require(collapsed(18U), "the Options button is hidden");
  Require(collapsed(10U), "a parked stone stays hidden");
  Require(!collapsed(6U), "the Save stone is drawn");
  // Opening (state 0, first tick): the stones start 18 lower and transparent.
  m.Words[kOwner + 0x24U] = 0U;
  m.Words[kOwner + 0x2CU] = 1U;
  state.r[0] = kMesh, state.r[1] = 78U * 48U, state.r[2] = kSource;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  Require(Near(m.Float(kBuffer + 6U * 48U + 4U), 120.0F - 24.0F * 0.91F - 12.7F / 0.8F + 18.0F),
          "the stones rise from 18 below");
  const auto animation = SariaSave::CurrentAnimation(m);
  Require(animation.Buttons == 0.0F && animation.Prompt == 0.0F, "and fade in with the prompt");
  Require(Near(SariaSave::BackdropOpacity(m, SariaSave::DefaultLayout()), 0.0F), "the backdrop fades in with them");
  m.Words[kOwner + 0x24U] = 3U;
  m.Words[kOwner + 0x2CU] = 9U;
  Require(Near(SariaSave::BackdropOpacity(m, SariaSave::DefaultLayout()), 1.0F - 0.3F * 0.55F),
          "the settled backdrop: the native tint and the darkness in one");
  Require(pause.Routable(m) && SariaPausePrompts::CurrentPage(m) == SariaPausePrompts::Page::Save &&
              SariaPausePrompts::Opacity(m, SariaPausePrompts::Page::Save) == 1.0F,
          "A Select / B Back");
  Require(SariaPausePrompts::LayoutFor(SariaPausePrompts::Page::Save).ColumnCount == 2U, "stacked at the bottom right");
  m.Words[kOwner + 0x24U] = 8U;
  Require(SariaPausePrompts::Opacity(m, SariaPausePrompts::Page::Save) == 0.0F, "no prompts while saving");
  m.Words[kOwner + 0x24U] = 3U;

  // In the routed draw: the brown background collapsed, the prompt's text
  // scaled with its box about (160, 24).
  oot3d::recomp::a32::ExecutionResult result{};
  pause.ObserveTarget(0x400U, true);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  Require(pause.Drawing(), "the save menu is drawn");
  constexpr std::uint32_t kBackground = 0x08A00000U, kText = 0x08A10000U, kTextModel = 0x08A20000U;
  m.Words[kUi + 0x10U] = kBackground;
  PutIdentityView(m);
  Require(pause.TransformModelView(m, kView, kBackground) && m.Float(kView) == 0.0F && m.Float(kView + 20U) == 0.0F,
          "no brown background under the save menu");
  m.Words[kOwner + 0x1CU] = kText;
  m.Words[kText + 0x40U] = 1U;
  m.Words[kText + 0x10U] = kTextModel;
  PutIdentityView(m);
  Require(pause.TransformModelView(m, kView, kTextModel), "the prompt's text");
  Require(Near(m.Float(kView), 0.64F * 0.84F) && Near(m.Float(kView + 20U), 0.8F * 0.84F), "at the prompt box's scale");
  pause.EndRoute();
  // No page title over it.
  m.Words[SariaPauseGuest::kAction + 0x28U] = kModel;
  PutIdentityView(m);
  Require(pause.TransformModelView(m, kView, kModel) && m.Float(kView) == 0.0F, "no page title");

  // The pause's native tint returns at once while the backdrop stands for it.
  state = {};
  state.r[14] = SariaSave::kNativeTintReturn;
  Require(pause.Execute(SariaSave::kFullscreenRect, state, m, true) == SariaSave::kNativeTintReturn,
          "the native tint is skipped");
  state.r[14] = 0x00300624U;
  Require(!pause.Execute(SariaSave::kFullscreenRect, state, m, true), "other fullscreen rectangles are drawn");

  // Quit: the controller gone (state 16) while the scene fades out; before
  // the scene's own rectangle, one of the settled darkness is queued.
  constexpr std::uint32_t kRect = 0x08B00000U;
  m.Words[kOwner + 0x28U] = 0U;
  m.Words[kOwner + 0x24U] = 16U;
  m.Words[SariaSave::kSceneFade] = 1U;
  m.Words[kPlay + 0x100U] = 0x203U;
  m.Words[kPlay + 0x5C2CU] = 20U << 8;
  m.Words[kPlay + 0x5C74U] = 2U << 16;
  m.Words[SariaSave::kQueue + 8U] = 0U;
  m.Words[SariaSave::kQueue + 0x14U + 16U] = 0U;
  m.Words[SariaSave::kQueue + 0x24U] = 0U;
  m.Words[SariaSave::kQueue + 0xF4U] = kRect;
  m.Words[kRect] = SariaSave::kModelVtable;
  for (std::uint32_t at = 0x0FFFEFF0U; at < 0x0FFFF000U; at += 4U) m.Words[at] = 0U;
  Require(SariaSave::QuitTransition(m), "quitting");
  state = {};
  state.r[0] = SariaSave::kQueue, state.r[13] = 0x0FFFF000U, state.r[7] = 77U;
  Require(pause.Execute(SariaSave::kQuitUpdatePc, state, m, true) == SariaSave::kFullscreenRect,
          "a fullscreen rectangle queued first");
  Require(state.r[1] == 4U && state.r[2] == 0x0FFFEFF0U && state.r[14] == SariaSave::kQuitUpdatePc &&
              Near(m.Float(0x0FFFEFFCU), 1.0F - 0.3F * 0.55F),
          "in pass 4, black at the settled darkness, returning to the update");
  Require(!pause.Execute(SariaSave::kQuitUpdatePc, state, m, true) && state.r[13] == 0x0FFFF000U &&
              state.r[0] == SariaSave::kQueue && state.r[7] == 77U,
          "then the update runs with its own state");
  // Once the scene fade's own rectangle is queued, it carries the darkness.
  m.Words[SariaSave::kQueue + 8U] = 1U;
  m.Words[SariaSave::kQueue + 0x14U + 16U] = 1U;
  m.Words[SariaSave::kQueue + 0x214U + 4U * 0x60U] = kRect;
  const std::array<float, 6> rect{200, 120, 0, 400, 240, 1};
  for (unsigned i = 0; i < 6U; ++i) m.PutFloat(kRect + 0x3CU + i * 4U, rect[i]);
  for (unsigned i = 0; i < 4U; ++i) m.PutFloat(kRect + 0xF0U + i * 4U, i == 3U ? 0.5F : 0.0F);
  Require(!pause.Execute(SariaSave::kQuitUpdatePc, state, m, true), "the scene's rectangle is reused");
  const float base = 1.0F - 0.3F * 0.55F;
  Require(Near(m.Float(kRect + 0xFCU), base + (1.0F - base) * 0.5F), "continuing from the menu's darkness");
}

int main() {
  TestRoute();
  TestItemsQuad();
  TestModelView();
  TestNavigationAndPanels();
  TestMenuInput();
  TestHeader();
  TestPrompts();
  TestSlide();
  TestShadowGeometry();
  TestPanelShadows();
  TestCloseAndCards();
  TestClosingPreview();
  TestDescription();
  TestMaps();
  TestSaveMenu();
  std::puts("oot3d_saria_pause_tests: ok");
  return 0;
}
