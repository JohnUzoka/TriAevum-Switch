// SariaUI song list (oot3d_saria_songs.h) and shop prompts
// (oot3d_saria_shops.h): the layout, the atlas laid out and composed with
// its panel and shadows, the slide, the input (Start/B toggles, the
// two-column grid, the entrance), the route and its draw, the posed cursor
// and lettering, the prompts and vignette; the shop prompts' and area
// title's rectangles and the bracket's refresh; differing code does nothing.
#include "oot3d_saria_pause_prompts.h"
#include "oot3d_saria_shops.h"
#include "oot3d_saria_songs.h"

#include <cstdio>
#include <cstdlib>
#include <map>

namespace {

using namespace Oot3dNativeGame;
using namespace Oot3dNativeGame::SariaSongs;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}
bool Near(float value, float expected, float tolerance = 1e-3F) { return std::abs(value - expected) < tolerance; }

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

constexpr std::uint32_t kPlay = 0x08000000U, kModel = 0x08400000U, kMesh = 0x08410000U, kDescriptor = 0x08420000U;
constexpr std::uint32_t kHelper = 0x08430000U, kPositions = 0x08440000U, kUvs = 0x08450000U, kColors = 0x08460000U;
constexpr std::uint32_t kMaterial = 0x08470000U, kView = 0x08480000U, kCursor = 0x08490000U, kCursorModel = 0x084A0000U;
constexpr std::uint32_t kCursorHelper = 0x084B0000U, kCursorPositions = 0x084C0000U, kTitleModel = 0x084D0000U;

void PutQuad(FakeMemory &m, unsigned q, float left, float top, float right, float bottom, float alpha = 1.0F) {
  const std::array<float, 12> v{left, top, 0, right, top, 0, left, bottom, 0, right, bottom, 0};
  for (unsigned i = 0; i < 12U; ++i) m.PutFloat(kPositions + q * 48U + i * 4U, v[i]);
  const std::array<float, 8> uv{0.1F, 0.9F, 0.2F, 0.9F, 0.1F, 0.8F, 0.2F, 0.8F};
  for (unsigned i = 0; i < 8U; ++i) m.PutFloat(kUvs + q * 32U + i * 4U, uv[i]);
  for (unsigned i = 0; i < 16U; ++i) m.PutFloat(kColors + q * 64U + i * 4U, i % 4U == 3U ? alpha : 1.0F);
}
void PutIdentity(FakeMemory &m, std::uint32_t at) {
  constexpr std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  for (unsigned i = 0; i < 12U; ++i) m.PutFloat(at + i * 4U, identity[i]);
}

// Gameplay with the ocarina's list in `state`: the twelve stones at their
// native 4x3 places (learned over their placeholders), the staff and name
// box, the cursor and the code words.
FakeMemory SongsMemory(std::uint32_t state = 4U) {
  FakeMemory m;
  for (const auto &word : kCode) m.Words[word.Address] = word.Word;
  for (const auto &word : GuestUi::kGuestUiCode) m.Words[word.Address] = word.Word;
  m.Words[kPlayPointer] = kPlay;
  m.Words[kPlay + 0x100U] = 0x0203U;
  m.Words[kPlay + 0x5C2CU] = 0U;
  m.Words[kPlay + 0x7F10U] = 0U;
  m.Words[kOwner] = kMesh;
  m.Words[kOwner + 4U] = kModel;
  m.Words[kOwner + 8U] = kHelper;
  m.Words[kOwner + 0xCU] = kCursor;
  m.Words[kOwner + 0x14U] = state;
  m.Words[kOwner + 0x18U] = 1U;
  m.Words[kOwner + 0x1CU] = 0U;
  m.Words[kOwner + 0x28U] = 0U;
  m.Words[kOwner + 0x38U] = 7U;
  m.Words[kOwner + 0x40U] = 1U;
  m.Words[kOwner + 0x44U] = 1U;
  m.Words[kModel] = GuestUi::kBoardModelVtable;
  m.Words[kModel + 4U] = kMesh;
  for (std::uint32_t at = 8U; at < 0x1E4U; at += 4U) m.Words.try_emplace(kModel + at, 0U);
  PutIdentity(m, kModel + 0xCU);
  m.Words[kModel + 0x1DCU] = kMaterial;
  m.Words[kMesh] = kDescriptor;
  m.Words[kHelper] = kQuadCount;
  m.Words[kHelper + 0x10U] = kPositions;
  m.Words[kHelper + 0x14U] = kUvs;
  m.Words[kHelper + 0x18U] = kColors;
  for (unsigned q = 0; q < kQuadCount; ++q) PutQuad(m, q, 500, 500, 510, 510);
  for (unsigned q = 0; q < 3U; ++q) PutQuad(m, q, 40.0F + 80.0F * float(q), 20, 120.0F + 80.0F * float(q), 52);
  for (unsigned q = 3U; q <= 14U; ++q) {
    const unsigned stone = StoneIndex(q);
    const float x = 52.0F + 72.0F * float(stone % 4U), y = 90.0F + 44.0F * float(stone / 4U);
    PutQuad(m, q, x - 34, y - 20, x + 34, y + 20);
    PutQuad(m, q + 15U, x - 30, y - 16, x + 30, y + 16);
  }
  for (unsigned q = 35U; q <= 37U; ++q) PutQuad(m, q, 100.0F + 40.0F * float(q - 35U), 208, 140.0F + 40.0F * float(q - 35U), 232);
  // The cursor (a model whose helper's positions are at rest).
  m.Words[kCursor + 4U] = kCursorModel;
  m.Words[kCursor + 8U] = kCursorHelper;
  m.Words[kCursorHelper + 0x10U] = kCursorPositions;
  for (unsigned i = 0; i < 12U; ++i) m.PutFloat(kCursorPositions + i * 4U, 100.0F);
  PutIdentity(m, kCursorModel + 0xCU);
  PutIdentity(m, kTitleModel + 0xCU);
  return m;
}

void TestLayout() {
  const auto l = DefaultLayout();
  Require(l.Columns() == 2U && l.BottomPanels, "SariaUI's shipped layout: two columns, bottom panels");
  // Stone 0 (Zelda's Lullaby) top left, stone 1 beside it, stone 2 below.
  const auto t0 = PartTransform(l, Stones, 0U), t1 = PartTransform(l, Stones, 1U), t2 = PartTransform(l, Stones, 2U);
  const float x0 = t0.AnchorX + t0.X, x1 = t1.AnchorX + t1.X, y0 = t0.AnchorY + t0.Y, y2 = t2.AnchorY + t2.Y;
  Require(Near(t0.ScaleX, 0.63F), "stones at 0.63");
  Require(Near(x1 - x0, (72.0F + 6.4F) * 0.63F) && Near(y2 - y0, (44.0F + 8.6F) * 0.63F), "stone grid spacing");
  Require(Near(x0, 200.0F - 0.5F * 78.4F * 0.63F - 156.0F), "stones moved to the left panel");
  // The staff to the bottom, the name box above it.
  const auto notes = PartTransform(l, Notes), name = PartTransform(l, Name);
  Require(Near(notes.AnchorY + notes.Y, 36.0F + 169.4F) && Near(name.AnchorY + name.Y, 220.0F - 57.0F),
          "the staff low, the name box above it");
  Require(PartTransform(l, Stones, 12U).ScaleX == 0.0F && PartTransform(l, PartCount).ScaleX == 0.0F,
          "no thirteenth stone");
  Require(QuadPart(0U) == Notes && QuadPart(3U) == Stones && QuadPart(29U) == Stones && QuadPart(36U) == Name &&
              QuadPart(40U) == Notes && QuadPart(50U) == PartCount,
          "quad parts");
  Require(StoneIndex(3U) == 0U && StoneIndex(4U) == 4U && StoneIndex(6U) == 1U && StoneIndex(21U) == 1U,
          "column-major quads, row-major stones");
}

void TestAtlas() {
  auto m = SongsMemory();
  const auto l = DefaultLayout();
  const auto atlas = BuildAtlas(m, l);
  Require(atlas.Count == kQuadCount, "the list's atlas");
  // A learned stone sits where its stone goes; its placeholder is hidden.
  const auto t = PartTransform(l, Stones, 1U);
  const float cx = (atlas.Positions[21U * 12U] + atlas.Positions[21U * 12U + 3U]) * 0.5F;
  Require(Near(cx, t.AnchorX + t.X, 0.01F), "stone 1 centred on its slot");
  Require(atlas.Colors[6U * 16U + 3U] == 0.0F && atlas.Colors[21U * 16U + 3U] == 1.0F,
          "the placeholder under a learned stone hidden");
  Require(atlas.Colors[60U * 16U + 3U] == 0.0F, "parked quads stay hidden");
  // Seams: the staff's edge texels.
  Require(Near(SongPanelUv(0U, 1U, 1.0F - 192.0F / 256.0F), 1.0F - 192.5F / 256.0F) &&
              SongPanelUv(5U, 0U, 0.25F) == 0.25F,
          "the staff's seam texels");
  // Composed: the panel, 60 shadows, then the atlas; the panel slides in x,
  // the staff rises in y.
  const auto at = Compose(atlas, l, -50.0F, 30.0F, kWideLeftEdge);
  Require(at.Count == kDrawQuadCount, "panel, shadows and atlas in one mesh");
  Require(Near(at.Positions[0], kWideLeftEdge - 50.0F) && Near(at.Positions[12U + 0U], l.PanelRight - l.PanelBorder - 50.0F),
          "the side panel from the view's left edge, sliding");
  const unsigned shadow = 2U + 3U * kShadowLayers; // stone quad 21's first tap
  Require(at.Colors[shadow * 16U] == 0.0F && Near(at.Colors[shadow * 16U + 3U], 0.18F), "a black soft shadow");
  Require(Near(at.Positions[(kAtlasDrawOffset + 21U) * 12U], atlas.Positions[21U * 12U] - 50.0F),
          "the stones slide with the panel");
  Require(Near(at.Positions[(kAtlasDrawOffset + 0U) * 12U], atlas.Positions[0]) &&
              Near(at.Positions[(kAtlasDrawOffset + 0U) * 12U + 1U], atlas.Positions[1] + 30.0F),
          "the staff rises from below");
  Require(BottomTravel(atlas) > 0.0F && Travel(atlas, l, kWideLeftEdge) > l.PanelRight - kWideLeftEdge,
          "slide travels past the edges");
  // Not gameplay, or the playable notes: no atlas.
  auto notes = SongsMemory(12U);
  Require(BuildAtlas(notes, l).Count == 0U, "no list atlas in the notes");
  m.Words[kPlay + 0x100U] = 0x0103U;
  Require(State(m) == 0U && BuildAtlas(m, l).Count == 0U, "no list outside gameplay");
}

void TestSlide() {
  Slide s;
  Require(s.Advance(1000, true) == 0.0F, "starts parked");
  const float half = s.Advance(1000 + 90000, true);
  Require(half > 0.5F && half < 1.0F, "eases in");
  Require(s.Advance(1000 + 180000, true) == 1.0F, "in place after 180 ms");
  Require(s.Advance(1000 + 360000, false) == 0.0F, "and back out");
  Fade f;
  (void)f.Advance(0, true);
  Require(Near(f.Advance(75000, true), 0.5F), "prompts fade over 150 ms");
}

void TestInput() {
  // Start in the notes opens the list; B in the notes stays the game's.
  auto m = SongsMemory(12U);
  Input input;
  std::uint32_t buttons = kButtonStart | kButtonB;
  input.Filter(m, buttons, true);
  Require(buttons == kButtonB, "Start is the ocarina's, B stays the game's in the notes");
  oot3d::recomp::a32::GuestState state{};
  state.r[5] = kOwner;
  Require(input.Update(m, state) == kSariaSongsShowListPc, "Start enters the list");
  Require(!input.Update(m, state), "once");
  // B in the list (after a release) returns to the notes.
  m.Words[kOwner + 0x14U] = 4U;
  buttons = 0U;
  input.Filter(m, buttons, true);
  buttons = kButtonB;
  input.Filter(m, buttons, true);
  Require(buttons == 0U && input.Update(m, state) == kSariaSongsShowNotesPc, "B returns to the notes");
  buttons = kButtonB;
  input.Filter(m, buttons, true);
  Require(buttons == 0U && !input.Update(m, state), "a held B neither repeats nor reaches the game");
  // Unavailable toggle (a lesson): nothing.
  m.Words[kOwner + 0x40U] = 0U;
  buttons = 0U;
  input.Filter(m, buttons, true);
  buttons = kButtonB;
  input.Filter(m, buttons, true);
  Require(!input.Update(m, state), "no toggle while unavailable");
  // Not the ocarina: buttons untouched.
  auto off = SongsMemory(0U);
  buttons = kButtonStart | kButtonB;
  input.Filter(off, buttons, true);
  Require(buttons == (kButtonStart | kButtonB), "untouched without the ocarina");
}

void TestNavigation() {
  auto m = SongsMemory(4U);
  Input input;
  oot3d::recomp::a32::GuestState state{};
  state.r[5] = kOwner;
  // Stone 1 (x 1, y 0); down in two columns is stone 3 (x 3, y 0).
  m.Words[kPad + 0x24U] = 0x80U;
  Require(input.Navigate(m, state, 2U) == kSariaSongsNavigateSoundPc, "a move plays the native sound");
  Require(m.Words[kOwner + 0x18U] == 3U && m.Words[kOwner + 0x1CU] == 0U, "down a row of two");
  Require(input.AfterSound() == kSariaSongsNavigateDonePc && !input.AfterSound(), "past the native left step once");
  // Right from stone 3 wraps to stone 2.
  m.Words[kPad + 0x24U] = 0x10U;
  (void)input.Navigate(m, state, 2U);
  Require(m.Words[kOwner + 0x18U] == 2U, "right wraps within the row");
  // Up from stone 0 wraps to stone 10.
  m.Words[kOwner + 0x18U] = 0U;
  m.Words[kPad + 0x24U] = 0x40U;
  (void)input.Navigate(m, state, 2U);
  Require(m.Words[kOwner + 0x18U] == 2U && m.Words[kOwner + 0x1CU] == 2U, "up wraps to the last row");
  // No direction: the native movement is skipped, no sound.
  m.Words[kPad + 0x24U] = 0U;
  m.Words[kPad + 0x20U] = 0U;
  Require(input.Navigate(m, state, 2U) == kSariaSongsNavigateDonePc && !input.AfterSound(), "no move, no sound");
  // The notes: native.
  m.Words[kOwner + 0x14U] = 12U;
  Require(!input.Navigate(m, state, 2U), "native outside the list");
}

void TestEntrance() {
  auto m = SongsMemory(13U);
  Input input;
  oot3d::recomp::a32::GuestState state{};
  state.r[5] = kOwner;
  Require(input.BeginList(m, state) == kSariaSongsBeginListResumePc && m.Words[kOwner + 0x38U] == 0U,
          "the entrance pose evaluated once");
  Require(input.FinishList(m, state) == kSariaSongsRefresh && state.r[14] == kSariaSongsFinishListReturn &&
              m.Words[kOwner + 0x14U] == 4U && m.Words[kOwner + 0x20U] == ~0U && state.r[0] == 4U,
          "the list at rest, then the native refresh");
  auto list = SongsMemory(4U);
  Require(!input.BeginList(list, state) && !input.FinishList(list, state), "only during the entrance");
}

void TestRoute() {
  auto m = SongsMemory(4U);
  SariaSongsRuntime songs;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  std::uint32_t blocks = 0U;
  Require(!songs.ExecuteRoute(m, state, &result, &blocks, 1000), "no route before the upper target");
  songs.ObserveTarget(0x800U);
  Require(!songs.ExecuteRoute(m, state, &result, &blocks, 1000), "the lower target does not arm");
  // The first frame of the list: parked, nothing visible yet, but routed
  // (the slide starts from the left).
  songs.ObserveTarget(0x400U);
  Require(songs.ExecuteRoute(m, state, &result, &blocks, 1000) && result.pc == kSariaSongsQueueCall &&
              state.r[14] == kSariaSongsRoutePc,
          "the queue's own call first");
  Require(songs.ExecuteRoute(m, state, &result, &blocks, 1000) && result.pc == kSariaSongsDrawPc &&
              state.r[14] == kSariaSongsRouteResumePc && songs.Drawing(),
          "then the list draw returning to 0x00300560");
  Require(!songs.ExecuteRoute(m, state, &result, &blocks, 1000), "once a frame");
  Require(songs.Offset() < -100.0F && songs.Geometry().Count == kDrawQuadCount, "parked at the left");
  // The draw: the mesh's first call (the linear allocator), returning to the draw.
  state.r[14] = kSariaSongsRouteResumePc;
  m.Words[kDescriptor] = 0U;
  const auto first = songs.Execute(kSariaSongsDrawPc, state, m, true);
  Require(first == GuestUi::kLinearAllocate && state.r[14] == kSariaSongsDrawPc, "the mesh's native calls");
  // (The test memory has no linear heap: the sequence ends, registers back.)
  state.r[0] = 0U;
  Require(!songs.Execute(kSariaSongsDrawPc, state, m, true) && state.r[14] == kSariaSongsRouteResumePc,
          "the caller's registers restored");
  // The native atlas skipped, the cursor and lettering follow.
  state.r[4] = kOwner;
  Require(songs.Execute(kSariaSongsAtlasPc, state, m, true) == kSariaSongsAtlasSkipPc, "the native atlas skipped");
  // The lower pass's list draw returns at once on a routed frame.
  songs.EndRoute();
  state.r[14] = kSariaSongsLowerDrawReturn;
  Require(songs.Execute(kSariaSongsDrawPc, state, m, true) == kSariaSongsLowerDrawReturn, "the lower draw skipped");
  Require(!songs.Execute(kSariaSongsAtlasPc, state, m, true), "the lower atlas untouched outside the route");
  // 180 ms later the list is in place.
  songs.ObserveTarget(0x400U);
  (void)songs.ExecuteRoute(m, state, &result, &blocks, 1000 + 200000);
  (void)songs.ExecuteRoute(m, state, &result, &blocks, 1000 + 200000);
  Require(songs.Offset() == 0.0F && songs.Rise() == 0.0F, "at rest");
  const auto prompts = songs.Prompts();
  Require(prompts.Alpha == 1.0F && prompts.Songs && prompts.List, "the list's prompts shown");
  // The notes: prompts only, no route once the list has slid out.
  auto notes = SongsMemory(12U);
  songs.ObserveTarget(0x400U);
  Require(!songs.ExecuteRoute(notes, state, &result, &blocks, 1000 + 600000), "the notes are not routed");
  Require(!songs.Prompts().List && songs.Prompts().Alpha > 0.0F, "Cancel in the notes");
}

void TestModelView() {
  auto m = SongsMemory(4U);
  SariaSongsRuntime songs;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  songs.ObserveTarget(0x400U);
  (void)songs.ExecuteRoute(m, state, &result, nullptr, 1000);
  (void)songs.ExecuteRoute(m, state, &result, nullptr, 1000);
  PutIdentity(m, kView);
  Require(!songs.TransformModelView(m, kView, kCursorModel), "nothing before the native part of the draw");
  state.r[4] = kOwner;
  (void)songs.Execute(kSariaSongsAtlasPc, state, m, true);
  // The cursor on stone 1, slid with the stones.
  Require(songs.TransformModelView(m, kView, kCursorModel), "the cursor posed");
  const auto t = PartTransform(songs.Layout(), Stones, 1U);
  Require(Near(m.Float(kView), t.ScaleX) &&
              Near(m.Float(kView + 12U), t.X + songs.Offset() + t.AnchorX * (1.0F - t.ScaleX), 0.01F),
          "the cursor's view: its stone's scale and place");
  // The lettering with the name box, risen.
  PutIdentity(m, kView);
  Require(songs.TransformModelView(m, kView, kTitleModel), "the lettering posed");
  const auto n = PartTransform(songs.Layout(), Name);
  Require(Near(m.Float(kView + 28U), n.Y + songs.Rise() + n.AnchorY * (1.0F - n.ScaleY), 0.01F),
          "the lettering's view: the name box's place");
  songs.EndRoute();
  Require(!songs.TransformModelView(m, kView, kTitleModel), "nothing after the route");
}

void TestPrompts() {
  namespace Prompts = SariaPausePrompts;
  auto l = Prompts::LayoutFor(SariaSongsPrompts{1.0F, true, true});
  Require(l.ColumnCount == 2U && l.Column[0].Text == "Songs" && l.Column[0].Buttons[0].Label == "+" &&
              l.Column[1].Text == "Back" && l.Column[1].TextFirst,
          "Songs + over Back B");
  l = Prompts::LayoutFor(SariaSongsPrompts{0.5F, false, false});
  Require(l.ColumnCount == 1U && l.Column[0].Text == "Cancel", "Cancel B alone without the toggle");
  Require(Prompts::LayoutFor(SariaSongsPrompts{}).ColumnCount == 0U, "nothing faded out");
  const auto grid = PromptVignette(DefaultLayout().PromptVignette, 1.0F);
  Require(grid.Visible && Near(grid.Left + 12.0F * grid.CellWidth, 240.0F * 16.0F / 9.0F) &&
              Near(grid.Top + 12.0F * grid.CellHeight, 240.0F),
          "the vignette in the view's bottom right corner");
  Require(Near(grid.Alpha[12U * 13U + 12U], 0.53F) && grid.Alpha[0] == 0.0F, "darkest in the corner, none at its far edge");
  Require(!PromptVignette(DefaultLayout().PromptVignette, 0.0F).Visible, "no vignette faded out");
}

void TestCodeDiffers() {
  auto m = SongsMemory(12U);
  m.Words[kSariaSongsUpdatePc] = 0U;
  SariaSongsRuntime songs;
  oot3d::recomp::a32::GuestState state{};
  state.r[5] = kOwner;
  std::uint32_t buttons = kButtonStart;
  songs.FilterButtons(m, buttons);
  Require(buttons == kButtonStart && songs.CodeDiffers() && !songs.OcarinaOut(m), "differing code: untouched");
  Require(!songs.Execute(kSariaSongsUpdatePc, state, m, true), "differing code: native");
  oot3d::recomp::a32::ExecutionResult result{};
  songs.ObserveTarget(0x400U);
  Require(!songs.ExecuteRoute(m, state, &result, nullptr, 1000), "differing code: no route");
}

void TestDialogueOcarinaStanddown() {
  auto m = SongsMemory(4U);
  SariaSongsRuntime songs;
  Require(SariaSongs::State(m) == 4U, "free play shows the song list");
  Require(songs.OcarinaOut(m), "free play reports ocarina out");
  for (const std::uint32_t action : {2U, 15U, 27U, 40U, 42U, 45U}) {
    m.Words[kPlay + 0x2B80U] = action;
    Require(SariaSongs::State(m) == 0U, "dialogue ocarina action stands down SariaUI song list");
    Require(!songs.OcarinaOut(m), "dialogue ocarina action does not report SariaUI ocarina out");
  }
  for (const std::uint32_t action : {0U, 1U, 28U, 41U}) {
    m.Words[kPlay + 0x2B80U] = action;
    Require(SariaSongs::State(m) == 4U, "non-dialogue ocarina action keeps SariaUI song list");
  }
}

// The game's "Play with ..." box (message 0x86E) and its staff sit where the
// list's staff and name box are drawn: while the list is shown its draw
// returns at once; in the notes, and for any other message, it draws.
void TestInstructionBoxUnderList() {
  auto m = SongsMemory(4U);
  m.Words[kMessage] = kMessageVtable;
  m.Words[kMessage + 0xF40U] = kOcarinaInstructionMessage;
  SariaSongsRuntime songs;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  const auto drawBox = [&](FakeMemory &memory) {
    state.r[0] = kMessage;
    state.r[14] = 0x00300554U;
    return songs.Execute(kSariaSongsMessageDrawPc, state, memory, true);
  };
  Require(!drawBox(m), "the box draws before the list is shown");
  songs.ObserveTarget(0x400U);
  (void)songs.ExecuteRoute(m, state, &result, nullptr, 1000);
  (void)songs.ExecuteRoute(m, state, &result, nullptr, 1000);
  Require(drawBox(m) == 0x00300554U, "the box returns at once under the shown list");
  m.Words[kMessage + 0xF40U] = 0x086FU;
  Require(!drawBox(m), "a song's result message still draws");
  m.Words[kMessage + 0xF40U] = kOcarinaInstructionMessage;
  state.r[0] = kMessage + 4U;
  state.r[14] = 0x00300554U;
  Require(!songs.Execute(kSariaSongsMessageDrawPc, state, m, true), "another message context draws");
  // Back in the notes, once the list has slid out, the box is drawn again.
  auto notes = SongsMemory(12U);
  notes.Words[kMessage] = kMessageVtable;
  notes.Words[kMessage + 0xF40U] = kOcarinaInstructionMessage;
  songs.ObserveTarget(0x400U);
  (void)songs.ExecuteRoute(notes, state, &result, nullptr, 1000 + 600000);
  Require(!drawBox(notes), "the box draws in the notes");
}

// ---- Shops ----

constexpr std::uint32_t kStack = 0x08600000U, kShop = 0x08700000U, kItem = 0x08710000U, kTitle = 0x08720000U;

FakeMemory ShopMemory() {
  FakeMemory m;
  for (const auto &word : SariaShops::kCode) m.Words[word.Address] = word.Word;
  m.Words[kShop] = 0x3DU;
  m.Words[kShop + 0x228U] = SariaShops::kShopActorUpdate;
  return m;
}
void PutRect(FakeMemory &m, float top, float bottom, float left, float right) {
  m.PutFloat(kStack + 0x14U, top);
  m.PutFloat(kStack + 0x18U, bottom);
  m.PutFloat(kStack + 0x1CU, left);
  m.PutFloat(kStack + 0x20U, right);
}

void TestShopPrompts() {
  auto m = ShopMemory();
  SariaShopsRuntime shops;
  oot3d::recomp::a32::GuestState state{};
  state.r[13] = kStack;
  // A normal right arrow (prompt 4 is left, 5 right of the normal ones).
  PutRect(m, 100, 120, 300, 320);
  m.Words[kStack + 0x44U] = SariaShops::kPromptHelperReturn;
  m.Words[kStack + 0xCCU] = SariaShops::kPromptCalls[5] + 4U;
  m.Words[kStack + 0xBCU] = kShop;
  Require(!shops.Execute(kSariaShopsRectPc, state, m, true), "the block runs natively");
  Require(Near(m.Float(kStack + 0x1CU), 309.0F) && Near(m.Float(kStack + 0x20U), 329.0F) &&
              Near(m.Float(kStack + 0x14U), 100.0F),
          "the right prompt 9 units outwards");
  PutRect(m, 100, 120, 80, 100);
  m.Words[kStack + 0xCCU] = SariaShops::kPromptCalls[4] + 4U;
  (void)shops.Execute(kSariaShopsRectPc, state, m, true);
  Require(Near(m.Float(kStack + 0x1CU), 71.0F), "the left prompt 9 units outwards");
  // A mirrored left prompt (calls 0..3 swap the sides).
  PutRect(m, 100, 120, 80, 100);
  m.Words[kStack + 0xCCU] = SariaShops::kPromptCalls[1] + 4U;
  (void)shops.Execute(kSariaShopsRectPc, state, m, true);
  Require(Near(m.Float(kStack + 0x1CU), 71.0F), "mirrored prompts swap sides");
  // Another sprite of that helper: untouched.
  PutRect(m, 100, 120, 80, 100);
  m.Words[kStack + 0xCCU] = 0x00123456U;
  (void)shops.Execute(kSariaShopsRectPc, state, m, true);
  Require(Near(m.Float(kStack + 0x1CU), 80.0F), "other sprites untouched");
  // The area title at y 192: 74 higher, 0.94 of its size.
  m.Words[kStack + 0x44U] = SariaShops::kAreaTitleReturn;
  m.Words[kStack + 0x2CU] = kTitle;
  m.Words[kTitle + 4U] = (192U << 16) | 200U;
  m.Words[SariaShops::kAreaTitleOrigin + 0x54U] = 0U;
  m.Words[kStack + 0x30U] = std::bit_cast<std::uint32_t>(std::int32_t(100 * 4));
  m.Words[kStack + 0x34U] = std::bit_cast<std::uint32_t>(std::int32_t(300 * 4));
  m.Words[kStack + 0x38U] = std::bit_cast<std::uint32_t>(std::int32_t(208 * 4));
  (void)shops.Execute(kSariaShopsRectPc, state, m, true);
  const float top = m.Float(kStack + 0x14U), bottom = m.Float(kStack + 0x18U);
  Require(Near((top + bottom) * 0.5F, 192.0F - 74.0F - 0.125F, 0.01F) && Near(bottom - top, (32.0F + 0.25F) * 0.94F, 0.01F),
          "the area title higher and smaller");
  Require(Near(m.Float(kStack + 0x1CU), 200.0F - 100.0F * 0.94F) && Near(m.Float(kStack + 0x20U), 200.0F + 100.0F * 0.94F),
          "about its centre");
  Require(SariaShops::AreaTitleY(120, true, -74.0F) == 120, "cutscene titles stay");
}

void TestShopBracket() {
  auto m = ShopMemory();
  SariaShopsRuntime shops;
  m.Words[kPlayPointer] = kPlay;
  m.Words[kShop + 0x2A0U] = 4U;                 // panning to the left shelf
  m.Words[kShop + 0x2F8U] = 5U << 16;           // item 5 (left shelf)
  m.Words[kShop + 0x2A4U + 5U * 4U] = kItem;
  m.Words[kItem] = 4U;
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kPlay;
  state.r[1] = kShop;
  state.r[2] = kShop + 0x2D4U;
  state.r[3] = 0U;
  state.r[14] = 0x0035E000U;
  Require(shops.Execute(kSariaShopsBracketPc, state, m, true) == kSariaShopsItemPosition &&
              state.r[14] == kSariaShopsBracketPc,
          "the item's position first while panning");
  state.r[0] = 0x1234U; // the routine's result
  Require(!shops.Execute(kSariaShopsBracketPc, state, m, true) && state.r[3] == 1U && state.r[14] == 0x0035E000U &&
              state.r[0] == kPlay,
          "then the bracket, shown, with the caller's registers");
  // Browsing a settled shelf without the bracket shown: native.
  m.Words[kShop + 0x2A0U] = 8U;
  state.r[3] = 0U;
  Require(!shops.Execute(kSariaShopsBracketPc, state, m, true), "native otherwise");
  m.Words[SariaShops::kCode[0].Address] = 0U;
  SariaShopsRuntime differs;
  m.Words[kShop + 0x2A0U] = 4U;
  Require(!differs.Execute(kSariaShopsBracketPc, state, m, true), "differing code: native");
}

} // namespace

int main() {
  TestLayout();
  TestAtlas();
  TestSlide();
  TestInput();
  TestNavigation();
  TestEntrance();
  TestRoute();
  TestModelView();
  TestPrompts();
  TestCodeDiffers();
  TestDialogueOcarinaStanddown();
  TestInstructionBoxUnderList();
  TestShopPrompts();
  TestShopBracket();
  std::puts("oot3d_saria_songs_tests: ok");
  return 0;
}
