// SariaUI pause pages (oot3d_saria_pause.h): the route through the upper
// pass, a page's quad moved in its upload slot, the routed view, the slot
// row's cursor steps, the gear panels and the authored layout.
#include "oot3d_saria_pause_prompts.h"

#include <cstdio>
#include <cstdlib>
#include <map>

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
  // The save menu keeps Single Screen's page.
  m.Words[SariaPauseGuest::kSaveMenu + 0x28U] = 2U;
  Require(!pause.Routable(m), "not with the save menu open");
  pause.ObserveTarget(0x400U, pause.Routable(m));
  Require(!pause.ExecuteRoute(m, state, &result, &blocks), "no route with the save menu");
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
  for (unsigned v = 0; v < 4U; ++v) {
    const auto p = SariaPause::Move(quad[v * 3U], quad[v * 3U + 1U], SariaPause::Items, layout.Parts[SariaPause::Items]);
    Require(Near(m.Float(kBuffer + v * 12U), p[0]) && Near(m.Float(kBuffer + v * 12U + 4U), p[1]),
            "the grid quad moved with the Items pose into the slot");
  }
  // A slot icon (right column) to its place in the slot row.
  const std::array<float, 12> slot{271, 7, 0, 313, 7, 0, 271, 49, 0, 313, 49, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kSource + 4U * i, slot[i]);
  state.r[1] = 48U;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  const auto point = SariaPause::SlotPoint(271, 7, 0, layout);
  const auto expected = SariaPause::Move(point[0], point[1], SariaPause::Slots, layout.Parts[SariaPause::Slots]);
  Require(Near(m.Float(kBuffer), expected[0]) && Near(m.Float(kBuffer + 4U), expected[1]),
          "the slot icon moved into the slot row");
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

int main() {
  TestRoute();
  TestItemsQuad();
  TestModelView();
  TestNavigationAndPanels();
  TestMenuInput();
  TestHeader();
  TestPrompts();
  std::puts("oot3d_saria_pause_tests: ok");
  return 0;
}
