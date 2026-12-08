// SariaUI HUD (oot3d_saria_hud.h, oot3d_saria_hud_layout.h): SariaUI's
// shipped layout and the player's offsets, the native HUD quads placed as it
// places them, the A atlas, model views and loading icon, the Single Screen
// controls moved onto its buttons and D-pad, its 16:9 canvas, and nothing at
// all when the EUR code words differ.
#include "oot3d_saria_hud.h"
#include "oot3d_hud_entry_timing.h"
#include "oot3d_saria_pause_slot_letters.h"
#include "oot3d_top_screen_dpad_presentation.h"
#include "oot3d_top_screen_mod_profile.h"
#include "oot3d_split_screen_join.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <thread>

namespace {

using namespace Oot3dNativeGame;
using oot3d::ui::UiPrimitive;
using oot3d::ui::UiPrimitiveRole;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

bool Near(float value, float expected, float tolerance = 1e-3F) { return std::abs(value - expected) < tolerance; }

struct FakeMemory {
  std::map<std::uint32_t, std::uint32_t> Words;
  std::size_t Writes = 0;
  bool Read32(std::uint32_t address, std::uint32_t *value) {
    const auto it = Words.find(address);
    if (it == Words.end()) return false;
    *value = it->second;
    return true;
  }
  bool Write32(std::uint32_t address, std::uint32_t value) {
    ++Writes;
    Words[address] = value;
    return true;
  }
  void PutFloat(std::uint32_t address, float value) { Words[address] = std::bit_cast<std::uint32_t>(value); }
  float Float(std::uint32_t address) const { return std::bit_cast<float>(Words.at(address)); }
  // A quad: top-left, top-right, bottom-left, bottom-right.
  void PutQuad(std::uint32_t address, float left, float top, float right, float bottom) {
    const std::array<float, 12> v{left, top, 0, right, top, 0, left, bottom, 0, right, bottom, 0};
    for (std::uint32_t i = 0; i < v.size(); ++i) PutFloat(address + i * 4U, v[i]);
  }
  void PutFloats(std::uint32_t address, std::initializer_list<float> values) {
    for (const float value : values) PutFloat(address, value), address += 4U;
  }
};

struct FastWordMemory : FakeMemory {
  bool FastWordsEnabled = true;
  bool ReadWordsFast(std::uint32_t address, std::uint32_t *values, std::uint32_t count) {
    if (!FastWordsEnabled || count > 1024U || (address & 0xFFFU) > 0x1000U - count * 4U) return false;
    for (std::uint32_t i = 0; i < count; ++i)
      if (!Words.contains(address + i * 4U)) return false;
    for (std::uint32_t i = 0; i < count; ++i) values[i] = Words.at(address + i * 4U);
    return true;
  }
};

constexpr std::uint32_t kMain = SariaHudGuest::kMain;
constexpr std::uint32_t kAction = SariaHudGuest::kAction;
constexpr std::uint32_t kSave = SariaHudGuest::kSave;
constexpr std::uint32_t kVtable = SariaHudGuest::kModelVtable;

FakeMemory CodeMemory() {
  FakeMemory memory;
  for (const auto &word : kSariaHudCode) memory.Words[word.Address] = word.Word;
  return memory;
}

// A renderer of `count` quads: +0 count, +0x0C sources, +0x10 upload,
// +0x14 UVs, +0x18 colours (opaque white), +0x1C offsets (zero).
void PutRenderer(FakeMemory &m, std::uint32_t renderer, std::uint32_t count, std::uint32_t base) {
  m.Words[renderer] = count;
  m.Words[renderer + 0x0CU] = base;
  m.Words[renderer + 0x10U] = base + 0x4000U;
  m.Words[renderer + 0x14U] = base + 0x8000U;
  m.Words[renderer + 0x18U] = base + 0xA000U;
  m.Words[renderer + 0x1CU] = base + 0xE000U;
  for (std::uint32_t q = 0; q < count; ++q) {
    m.PutQuad(base + q * 48U, 0, 0, 0, 0);
    m.PutQuad(base + 0x4000U + q * 48U, 0, 0, 0, 0);
    m.PutFloats(base + 0x8000U + q * 32U, {0.25F, 0.5F, 0.5F, 0.5F, 0.25F, 0.25F, 0.5F, 0.25F});
    for (std::uint32_t c = 0; c < 16U; ++c) m.PutFloat(base + 0xA000U + q * 64U + c * 4U, 1.0F);
    m.PutFloats(base + 0xE000U + q * 8U, {0.0F, 0.0F});
  }
}

void TestLayout() {
  // SariaUI's shipped layout (presentation.ini [HUD]) with no player offsets,
  // resolved as its GetEffectiveLayout: padding (-2, -3, -3, -4) and the
  // overall scale 0.9446 applied per group.
  const auto r = SariaHud::Resolve();
  const auto pose = [&](SariaHud::Element e, float x, float y, float s, const char *message) {
    const auto p = r.Hud[e];
    Require(Near(p.X, x) && Near(p.Y, y) && Near(p.Scale, s), message);
  };
  pose(SariaHud::Hearts, -11.6F, 0.9F, 0.82184F, "hearts: left and top padding, overall scale");
  pose(SariaHud::Magic, -10.84429F, -12.06392F, 0.63291F, "magic: scaled about the hearts' origin");
  pose(SariaHud::Rupees, -13.3F, 3.83699F, 0.7935F, "rupees: the counter group, its bottom-left pivot");
  pose(SariaHud::Keys, -13.3F, 7.2694F, 0.7935F, "keys: the authored distance above the rupees");
  pose(SariaHud::AButton, -77.58825F, -171.82813F, 0.75571F, "A: the button cluster keeps its top-right edge");
  pose(SariaHud::Timer, 13.46144F, -1.84787F, 0.81239F, "timer: grows about its clock's bottom");
  pose(SariaHud::Minimap, 275.0F, 1.4F, 0.94464F, "minimap: right and bottom padding");
  pose(SariaHud::TargetIndicator, 400.0F, -2.0F, 0.1F, "targeting: parked at the right edge");
  const auto &b = r.Buttons.Buttons[SariaHud::B].Placement;
  Require(Near(b.X, 258.01048F) && Near(b.Y, 25.45168F) && Near(b.Scale, 0.60457F), "B: moved with the cluster");
  const auto pivot = SariaHud::ItemPivot(r.Buttons);
  const auto x = SariaHud::ItemPose(r.Buttons, SariaHud::X, pivot);
  const auto ii = SariaHud::ItemPose(r.Buttons, SariaHud::II, pivot);
  Require(Near(x.X, 367.96699F) && Near(x.Y, 21.25179F) && Near(x.Scale, 0.69904F) && Near(ii.X, 390.96528F) &&
              Near(ii.Y, 44.25008F),
          "item buttons: the diamond in the top-right corner");
  const auto &g = r.Dpad.Group;
  Require(Near(g.X, -27.28714F) && Near(g.Y, -19.47675F) && Near(g.ScaleX, 0.56679F), "D-pad: group pose");

  // config/saria_hud.ini: its UserHUD/ keys, flat or in a [UserHUD] section.
  const auto user = SariaHud::ParseUserLayout("UserHUD/hearts/x=4\r\n"
                                              "[UserHUD]\n"
                                              "padding\\left=2\n"
                                              "minimap\\scale=-50\n"
                                              "overall_scale=1\n"
                                              "bogus=5\n"
                                              "hearts\\y=not-a-number\n");
  Require(user.Items[SariaHud::Hearts].X == 4.0F && user.Pad.Left == 2 &&
              user.Items[SariaHud::Minimap].Scale == -50.0F &&
              user.Items[SariaHud::UserOutsideMinimap].Scale == -50.0F && user.Items[SariaHud::Hearts].Y == 0.0F,
          "the player's offsets are read from both key forms");
  const auto moved = SariaHud::Resolve(user);
  Require(Near(moved.Hud[SariaHud::Hearts].X, r.Hud[SariaHud::Hearts].X + 6.0F) &&
              Near(moved.Hud[SariaHud::Minimap].Scale, r.Hud[SariaHud::Minimap].Scale * 0.5F),
          "the player's offsets move the authored layout");
  Require(SariaHud::ParseUserLayout("UserHUD/hearts/x=9999\n").Items[SariaHud::Hearts].X == 400.0F,
          "the player's offsets are clamped");
}

// The lower-screen HUD renderer: hearts at 82 + 10 per column, magic at
// (78,28), the rupee icon at (2,111), three hearts of capacity.
FakeMemory HudMemory() {
  auto m = CodeMemory();
  constexpr std::uint32_t renderer = 0x08100000U, base = 0x08110000U;
  m.Words[kMain + 4U] = renderer;
  m.Words[kMain + 0x34U] = 2U;
  m.Words[kAction + 0x48U] = 0U;
  m.Words[kSave + 0x40U] = 48U << 16;
  PutRenderer(m, renderer, 92U, base);
  m.PutQuad(base + 63U * 48U, 82, 2, 94, 14);
  m.PutQuad(base + 64U * 48U, 92, 2, 104, 14);
  m.PutQuad(base + 65U * 48U, 100, 0, 116, 16); // pulsing: 12 + 2*2
  m.PutQuad(base + 66U * 48U, 400, 400, 412, 412); // parked
  m.PutQuad(base + 59U * 48U, 78, 28, 84, 36);
  m.PutQuad(base + 26U * 48U, 2, 111, 18, 127);
  m.PutFloats(base + 0xE000U + 26U * 8U, {1.0F, 2.0F}); // its animation offset
  // The rupee counter: three digits, the first collapsed (unused).
  constexpr std::uint32_t counter = 0x08200000U, helper = 0x08210000U, digits = 0x08220000U;
  m.Words[kMain + 0x1CU] = counter;
  m.Words[counter + 8U] = helper;
  PutRenderer(m, helper, 3U, digits);
  m.PutQuad(digits + 0U * 48U, 40, 110, 51, 131);
  m.PutQuad(digits + 1U * 48U, 30, 110, 41, 131);
  m.PutQuad(digits + 2U * 48U, 20, 110, 31, 131);
  m.PutFloats(digits + 0x8000U + 2U * 32U, {0.1F, 0.5F, 0.1F, 0.5F, 0.1F, 0.25F, 0.1F, 0.25F});
  return m;
}

const UiPrimitive *Find(const std::vector<UiPrimitive> &output, UiPrimitiveRole role, std::uint32_t quad) {
  for (const auto &p : output)
    if (p.role == role && p.source_quad == quad) return &p;
  return nullptr;
}

void TestNativeHud() {
  auto m = HudMemory();
  // Placement only: the styling (TestStyle) off.
  auto unstyled = SariaHud::Resolve();
  unstyled.Hud.Style = SariaHud::Style{};
  unstyled.Hud.Style.HdNumbers = false;
  SariaHudRuntime hud(unstyled);
  const auto &l = hud.Layout().Hud;
  SariaHudAtlases textures;
  textures.HudAtlas.semantic_name = "hud";
  textures.NumberGlyphs.semantic_name = "digits";
  std::vector<UiPrimitive> output;
  Require(hud.AppendNativeHud(m, textures, false, 0.5F, output) == 7U,
          "three hearts, the magic cap, the rupee icon and two digits; no key, no parked heart");

  const auto hearts = SariaHud::TopPose(l[SariaHud::Hearts], SariaHud::Hearts);
  const float s = hearts.Scale, spacing = l.HeartSpacing;
  const auto *first = Find(output, UiPrimitiveRole::Heart, 63U);
  const auto *second = Find(output, UiPrimitiveRole::Heart, 64U);
  const auto *pulsing = Find(output, UiPrimitiveRole::Heart, 65U);
  Require(first && Near(first->destination.x, 82.0F + hearts.X) && Near(first->destination.y, 2.0F + hearts.Y) &&
              Near(first->destination.width, 12.0F * s) && first->texture.semantic_name == "hud",
          "hearts: about SariaUI's anchor (82,2) with its routing offset (-70,+8)");
  Require(second && Near(second->destination.x, 82.0F + (10.0F + spacing) * s + hearts.X),
          "hearts: the authored spacing per column");
  Require(pulsing && Near(pulsing->destination.width, 14.0F * s) &&
              Near(pulsing->destination.x, 82.0F + (101.0F - 82.0F + 2.0F * spacing) * s + hearts.X),
          "hearts: half the native heartbeat (heart_pulse.h)");
  Require(Near(first->color.alpha, 0.5F) && Near(first->uv.x, 0.25F) && Near(first->uv.y, 0.5F) &&
              Near(first->uv.height, 0.25F),
          "copies keep the native UVs (top-down) and fade with the A button");
  Require(!Find(output, UiPrimitiveRole::Heart, 66U), "a parked heart stays hidden");

  const auto magic = SariaHud::TopPose(l[SariaHud::Magic], SariaHud::Magic);
  const auto *cap = Find(output, UiPrimitiveRole::MagicFrame, 59U);
  Require(cap && Near(cap->destination.x, 78.0F + magic.X) &&
              Near(cap->destination.y, 28.0F + magic.Y + l.MagicOneRowY * l[SariaHud::Hearts].Scale),
          "magic: under one row of hearts");

  const auto rupees = SariaHud::TopPose(l[SariaHud::Rupees], SariaHud::Rupees);
  const auto *icon = Find(output, UiPrimitiveRole::RupeeIcon, 26U);
  Require(icon && Near(icon->destination.x, 2.0F + 1.0F * rupees.Scale + rupees.X) &&
              Near(icon->destination.y, 111.0F + 2.0F * rupees.Scale + rupees.Y) &&
              Near(icon->destination.width, 16.0F * rupees.Scale),
          "rupee icon: its animation offset, then the group transform");
  const auto *ones = Find(output, UiPrimitiveRole::CounterDigit, 0U);
  Require(ones && ones->texture.semantic_name == "digits" &&
              Near(ones->destination.x,
                   2.0F + 38.0F * rupees.Scale + rupees.X + l[SariaHud::Rupees].Scale * l.RupeeNumberGap) &&
              Near(ones->destination.y, 111.0F + -1.0F * rupees.Scale + rupees.Y),
          "rupee digits: the group transform and the icon-to-digit gap");
  Require(!Find(output, UiPrimitiveRole::CounterDigit, 2U), "an unused leading digit stays hidden");

  // Keys only with Single Screen's dungeon gate; nothing while paused (0x17)
  // or in a minigame.
  m.Words[kMain + 0x34U] = 0x17U;
  output.clear();
  Require(hud.AppendNativeHud(m, textures, true, 1.0F, output) == 0U, "no native HUD in state 0x17");
  m.Words[kMain + 0x34U] = 2U;
  m.Words[kAction + 0x48U] = 4U;
  Require(hud.AppendNativeHud(m, textures, true, 1.0F, output) == 0U, "no native HUD in a minigame");
}

void TestLiveHudWordReads() {
  auto checked = HudMemory();
  FastWordMemory fast;
  auto layout = SariaHud::Resolve();
  layout.Hud.Style = SariaHud::Style{};
  layout.Hud.Style.HdNumbers = false;
  SariaHudRuntime checkedHud(layout), fastHud(layout);
  SariaHudAtlases textures;
  textures.HudAtlas.semantic_name = "hud";
  textures.NumberGlyphs.semantic_name = "digits";
  std::vector<UiPrimitive> expected, actual;
  const auto rect = [](const oot3d::ui::UiRect &r) { return std::array{r.x, r.y, r.width, r.height}; };
  const auto color = [](const oot3d::ui::UiColor &c) { return std::array{c.red, c.green, c.blue, c.alpha}; };
  const auto frame = [&] {
    fast.Words = checked.Words;
    expected.clear();
    actual.clear();
    checkedHud.AppendNativeHud(checked, textures, false, 0.5F, expected);
    fastHud.AppendNativeHud(fast, textures, false, 0.5F, actual);
    Require(expected.size() == actual.size(), "bulk HUD: same visible quads as checked reads");
    for (std::size_t i = 0; i < expected.size(); ++i) {
      const auto &a = actual[i], &e = expected[i];
      Require(a.role == e.role && a.source_quad == e.source_quad && a.owner_address == e.owner_address &&
                  a.layer == e.layer && a.visible == e.visible && rect(a.destination) == rect(e.destination) &&
                  rect(a.uv) == rect(e.uv) && color(a.color) == color(e.color) &&
                  a.texture.semantic_name == e.texture.semantic_name,
              "bulk HUD: painter order, geometry, UVs, tint and texture remain unchanged");
    }
  };
  frame();
  Require(actual.size() == 7U, "bulk HUD: the native fixture draws");
  constexpr std::uint32_t base = 0x08110000U;
  const float firstX = Find(actual, UiPrimitiveRole::Heart, 64U)->destination.x;
  checked.PutQuad(base + 64U * 48U, 94, 2, 106, 14);
  checked.PutFloats(base + 0x8000U + 64U * 32U, {0.375F, 0.5F, 0.5F, 0.5F, 0.375F, 0.25F, 0.5F, 0.25F});
  checked.PutFloat(base + 0xA000U + 63U * 64U + 3U * 4U, 0.4F);
  frame();
  Require(Find(actual, UiPrimitiveRole::Heart, 64U)->destination.x != firstX &&
              Near(Find(actual, UiPrimitiveRole::Heart, 63U)->color.alpha, 0.2F),
          "bulk HUD: fresh positions, UVs and alpha after guest changes");
  checked.Words.erase(base + 0xA000U + 65U * 64U + 4U);
  frame();
  Require(!Find(actual, UiPrimitiveRole::Heart, 65U), "bulk HUD: unreadable payload is not drawn stale");
  checked.Words[base + 0x8000U + 64U * 32U] = 0x7FC00000U;
  frame();
  Require(!Find(actual, UiPrimitiveRole::Heart, 64U), "bulk HUD: non-finite payload is rejected");
  fast.FastWordsEnabled = false;
  checked.PutFloats(base + 0xE000U + 26U * 8U, {3.0F, 4.0F});
  frame();
}

void TestKeysGate() {
  auto m = CodeMemory();
  constexpr std::uint32_t play = 0x08300000U;
  m.Words[SariaHudGuest::kUi + 0xCU] = play;
  m.Words[play + 0x100U] = 0x0203U;
  m.Words[play + 0x104U] = 5U;
  m.Words[kSave + 0x1590U] = 2U << 16;
  m.Words[kSave + 0xD4U] = 0x00030000U; // map 2: three keys
  Require(SariaHudKeysShown(m), "keys in a dungeon scene with a key count");
  m.Words[kSave + 0xD4U] = 0x00FF0000U;
  Require(!SariaHudKeysShown(m), "no keys with no key count");
  m.Words[kSave + 0xD4U] = 0x00030000U;
  m.Words[play + 0x104U] = 0x51U;
  Require(!SariaHudKeysShown(m), "no keys outside dungeon scenes 3..16");
}

FakeMemory ActionMemory(std::uint32_t helper, std::uint32_t base) {
  auto m = CodeMemory();
  m.Words[kAction + 0x18U] = helper;
  m.Words[kAction + 0x48U] = 0U;
  PutRenderer(m, helper, 8U, base);
  m.PutQuad(base + 0x4000U + 0U * 48U, 349, 195, 387, 233); // A circle
  m.PutQuad(base + 0x4000U + 2U * 48U, 30, 180, 40, 190);   // player arrow
  m.PutQuad(base + 0x4000U + 5U * 48U, 159, 216, 179, 236); // clock
  m.PutFloat(base + 0xA000U + 5U * 64U + 12U, 0.5F);
  m.PutFloat(base + 0xA000U + 5U * 64U + 28U, 0.5F);
  m.PutFloat(base + 0xA000U + 5U * 64U + 44U, 0.5F);
  m.PutFloat(base + 0xA000U + 5U * 64U + 60U, 0.5F);
  for (std::uint32_t v = 0; v < 4U; ++v) m.PutFloat(base + 0xA000U + v * 16U + 12U, 0.8F);
  return m;
}

void TestActionGroup() {
  constexpr std::uint32_t helper = 0x08400000U, base = 0x08410000U, upload = base + 0x4000U;
  auto m = ActionMemory(helper, base);
  SariaHudRuntime hud;
  const auto a = hud.Layout().Hud[SariaHud::AButton];
  Require(hud.TransformActionGroup(m, true, false), "the A atlas is SariaUI's");
  Require(Near(m.Float(upload), 368.0F + (349.0F - 368.0F) * a.Scale + a.X) &&
              Near(m.Float(upload + 4U), 214.0F + (195.0F - 214.0F) * a.Scale + a.Y),
          "A: about its native centre (368,214)");
  const auto timer = hud.Layout().Hud[SariaHud::Timer];
  Require(Near(m.Float(upload + 5U * 48U), 159.0F + timer.X) &&
              Near(m.Float(base + 0xA000U + 5U * 64U + 12U), 0.4F),
          "clock: moved with the timer, its alpha times A's");
  // Without the map shown (our minimap toggle), the arrows collapse.
  m = ActionMemory(helper, base);
  Require(hud.TransformActionGroup(m, false, false), "the A atlas with the map hidden");
  Require(m.Float(upload + 2U * 48U + 12U) == m.Float(upload + 2U * 48U) &&
              m.Float(upload + 2U * 48U + 40U) == m.Float(upload + 2U * 48U + 4U),
          "hidden map: its arrows collapse");
  // Under an open Single Screen pause page, A is hidden.
  m = ActionMemory(helper, base);
  Require(hud.TransformActionGroup(m, true, true) && m.Float(upload + 36U) == m.Float(upload),
          "an open pause page hides A");
  // Horseback (5): A's native 35-unit raise is cancelled.
  m = ActionMemory(helper, base);
  m.Words[kAction + 0x48U] = 5U;
  Require(hud.TransformActionGroup(m, true, false) &&
              Near(m.Float(upload + 4U), 214.0F + (195.0F - 214.0F) * a.Scale + a.Y + 35.0F * a.Scale),
          "horseback: A's mode raise is cancelled");
}

// A's action word through the game's flip (0x0042B1B8, owner+0x54 steps
// 0-8): the circle is routed with the layout at every step, also at step 2
// where the game draws it 0 units tall (left at its native place, the 60 FPS
// in-between frames blended it there and back), and the word, 64 units wide
// natively over a 38-unit circle, is drawn at kActionLabelScale about its
// own centre, centred on the circle.
void TestActionLabel() {
  constexpr std::uint32_t helper = 0x08400000U, base = 0x08410000U, upload = base + 0x4000U;
  // {circle dy, word dy, both dx} per step: 349..387 x 195..233 and
  // 336..400 x 207..225, top += dy, bottom -= dy, left -= dx, right += dx.
  constexpr std::array<std::array<float, 3>, 9> kSteps{{{0, 0, 0}, {10, 3, 0}, {19, 7, 0}, {10, 3, 0}, {0, 0, 0},
                                                        {0, -1, 2}, {0, -2, 4}, {0, -1, 2}, {0, 0, 0}}};
  for (std::size_t step = 0; step < kSteps.size(); ++step) {
    const auto [ringDy, wordDy, dx] = kSteps[step];
    auto m = ActionMemory(helper, base);
    m.PutQuad(upload, 349 - dx, 195 + ringDy, 387 + dx, 233 - ringDy);
    m.PutQuad(upload + 48U, 336 - dx, 207 + wordDy, 400 + dx, 225 - wordDy);
    SariaHudRuntime hud;
    const auto a = hud.Layout().Hud[SariaHud::AButton];
    Require(hud.TransformActionGroup(m, true, false), "flip: the A atlas is SariaUI's");
    const auto x = [&](float native) { return 368.0F + (native - 368.0F) * a.Scale + a.X; };
    const auto y = [&](float native) { return 214.0F + (native - 214.0F) * a.Scale + a.Y; };
    Require(Near(m.Float(upload), x(349 - dx)) && Near(m.Float(upload + 4U), y(195 + ringDy)) &&
                Near(m.Float(upload + 36U), x(387 + dx)) && Near(m.Float(upload + 40U), y(233 - ringDy)),
            "flip: the circle keeps the game's geometry at every step");
    // The user (12/02): "the attack button becomes a squished circle LOWER,
    // below the HUD": at step 2 the 0-tall circle stayed at the native
    // (368,214), and 60 FPS in-between frames drew it halfway there.
    const float cx = (m.Float(upload) + m.Float(upload + 36U)) * 0.5F;
    const float cy = (m.Float(upload + 4U) + m.Float(upload + 40U)) * 0.5F;
    Require(Near(cx, x(368.0F)) && Near(cy, y(214.0F)), "flip: the squashed circle stays on SariaUI's A centre");
    Require(std::abs(cx - 368.0F) + std::abs(cy - 214.0F) > 1.0F, "fixture: SariaUI's A is not at the native centre");
    const float wordWidth = (64.0F + 2.0F * dx) * SariaHud::kActionLabelScale * a.Scale;
    const float wordHeight = (18.0F - 2.0F * wordDy) * SariaHud::kActionLabelScale * a.Scale;
    const float left = m.Float(upload + 48U), top = m.Float(upload + 52U);
    const float right = m.Float(upload + 48U + 36U), bottom = m.Float(upload + 48U + 40U);
    Require(Near(right - left, wordWidth) && Near(bottom - top, wordHeight), "flip: the word at 0.68 of its size");
    Require(Near((left + right) * 0.5F, x(368.0F)) && Near((top + bottom) * 0.5F, y(216.0F)),
            "flip: the word stays on its native centre, the circle's column");
    const float circleWidth = (38.0F + 2.0F * dx) * a.Scale;
    Require(right - left <= circleWidth * 1.15F, "flip: the word's cell fits the circle (the 3DS's ran 1.68 wide)");
  }
  // A parked word (hidden) is not scaled: it collapses at the game's corner.
  auto m = ActionMemory(helper, base);
  m.PutQuad(upload + 48U, 500, 300, 564, 318);
  SariaHudRuntime hud;
  Require(hud.TransformActionGroup(m, true, false) && m.Float(upload + 48U) == 500.0F &&
              m.Float(upload + 52U) == 300.0F,
          "a parked word is not scaled");
}

void TestModelView() {
  constexpr std::uint32_t model = 0x08500000U, owner = 0x08510000U, sp = 0x0FFF0000U;
  auto m = CodeMemory();
  SariaHudRuntime hud;
  // The timer's number model (Action+0x2C owner, +0x10 its model).
  m.Words[model] = kVtable;
  m.Words[kAction + 0x2CU] = owner;
  m.Words[owner + 0x10U] = model;
  for (const auto offset : {0x78U, 0x80U, 0x88U, 0x30U, 0x40U}) m.Words[kAction + offset] = 0U;
  m.PutFloats(sp + 0x20U, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0});
  oot3d::recomp::a32::GuestState state;
  constexpr std::uint32_t drawer = 0x08520000U;
  state.r[4] = drawer;
  state.r[13] = sp;
  m.Words[drawer + 0x354U] = model;
  hud.Execute(kSariaHudModelViewPc, state, m);
  const auto t = hud.Layout().Hud[SariaHud::Timer];
  Require(Near(m.Float(sp + 0x20U), t.Scale) && Near(m.Float(sp + 0x2CU), t.X + 159.0F * (1.0F - t.Scale)) &&
              Near(m.Float(sp + 0x3CU), t.Y + 216.0F * (1.0F - t.Scale)),
          "timer model: scaled about the clock (159,216) in its fresh view");

  // The minimap: its visible bottom-right corner to SariaUI's corner.
  auto map = CodeMemory();
  constexpr std::uint32_t mesh = 0x08600000U, helper = 0x08610000U, source = 0x08620000U, offset = 0x08630000U;
  map.Words[model] = kVtable;
  map.Words[model + 4U] = mesh;
  map.PutFloats(model + 0xCU, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0});
  map.Words[SariaHudGuest::kMinimap + 4U] = mesh;
  map.Words[SariaHudGuest::kMinimap + 8U] = model;
  map.Words[SariaHudGuest::kMinimap + 0x18U] = helper;
  map.Words[SariaHudGuest::kMinimap + 0x50U] = 1U; // a room map
  map.Words[helper] = 1U;
  map.Words[helper + 0xCU] = source;
  map.Words[helper + 0x1CU] = offset;
  map.Words[helper + 0x14U] = 0U; // no UVs: the quad's own corner
  map.PutQuad(source, 10, 120, 110, 220);
  map.PutFloats(offset, {2.0F, 3.0F});
  map.Words[kAction + 0x2CU] = 0U;
  for (const auto o : {0x78U, 0x80U, 0x88U, 0x30U, 0x40U}) map.Words[kAction + o] = 0U;
  map.PutFloats(sp + 0x20U, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0});
  map.Words[drawer + 0x354U] = model;
  hud.Execute(kSariaHudModelViewPc, state, map);
  const auto p = hud.Layout().Hud[SariaHud::Minimap];
  const float cornerX = 112.0F, cornerY = 223.0F;
  const float tx = 128.0F + p.X - cornerX + cornerX * (1.0F - p.Scale);
  const float ty = 232.0F + p.Y - cornerY + cornerY * (1.0F - p.Scale);
  Require(Near(map.Float(sp + 0x2CU), tx) && Near(map.Float(sp + 0x3CU), ty) && Near(map.Float(sp + 0x20U), p.Scale),
          "minimap: its corner locked to (128,232) plus the layout, scaled about it");
  // Another model's view is untouched.
  map.Words[drawer + 0x354U] = 0x08700000U;
  map.PutFloats(sp + 0x20U, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0});
  const auto writes = map.Writes;
  hud.Execute(kSariaHudModelViewPc, state, map);
  Require(map.Writes == writes, "other models' views are untouched");
}

void TestLoadingIcon() {
  auto m = CodeMemory();
  constexpr std::uint32_t controller = 0x08800000U, sp = 0x0FFF0000U, rect = sp + 0x44U;
  m.Words[controller] = SariaHudGuest::kLoadingVtable;
  m.Words[controller + 8U] = 0x0101U;  // visible, 16-unit half size
  m.Words[controller + 0x20U] = 0x0101U; // upper screen
  m.PutFloats(controller + 0x14U, {370.0F, 210.0F});
  m.PutFloats(rect, {194.0F, 226.0F, 354.0F, 386.0F});
  oot3d::recomp::a32::GuestState state;
  state.r[4] = controller;
  state.r[13] = sp;
  SariaHudRuntime hud;
  hud.Execute(kSariaHudLoadingIconPc, state, m);
  const auto p = hud.Layout().Hud[SariaHud::LoadingIcon];
  Require(Near(m.Float(rect), 210.0F + p.Y - 16.0F * p.Scale) && Near(m.Float(rect + 8U), 370.0F + p.X - 16.0F * p.Scale),
          "loading icon: its rectangle scaled about its centre and moved");
  const float once = m.Float(rect);
  hud.Execute(kSariaHudLoadingIconPc, state, m);
  Require(m.Float(rect) == once, "a moved rectangle is not moved again");
}

UiPrimitive Control(float x, float y, float size) {
  UiPrimitive p;
  p.destination = {x - size * 0.5F, y - size * 0.5F, size, size};
  return p;
}

void TestControls() {
  SariaHudRuntime hud;
  const auto &r = hud.Layout();
  const auto pivot = SariaHud::ItemPivot(r.Buttons);
  const auto x = SariaHud::ItemPose(r.Buttons, SariaHud::X, pivot);
  const auto itemI = SariaHud::ItemPose(r.Buttons, SariaHud::I, pivot);
  std::vector<UiPrimitive> controls{Control(358, 20, 32), Control(346, 14, 16), Control(382, 44, 32),
                                    Control(248, 24, 32), Control(30.5F, 67, 28), Control(9, 67, 14),
                                    Control(200, 120, 10), Control(30, 45, 14)};
  auto m = CodeMemory();
  m.Words[kAction + 0x48U] = 0U;
  RelocateSariaHudControls(controls, hud.ControlAnchorsNow(m));
  const auto center = [](const UiPrimitive &p) {
    return std::array{p.destination.x + p.destination.width * 0.5F, p.destination.y + p.destination.height * 0.5F};
  };
  Require(Near(center(controls[0])[0], x.X) && Near(center(controls[0])[1], x.Y) &&
              Near(controls[0].destination.width, 40.0F * x.Scale),
          "X circle: on SariaUI's X bubble at its size");
  const float f = 40.0F * x.Scale / 32.0F;
  Require(Near(center(controls[1])[0], x.X - 12.0F * f) && Near(center(controls[1])[1], x.Y - 6.0F * f),
          "X label: keeps its place on the circle");
  Require(Near(center(controls[2])[0], itemI.X) && Near(center(controls[2])[1], itemI.Y), "Item I: on SariaUI's I");
  const auto &b = r.Buttons.Buttons[SariaHud::B].Placement;
  Require(Near(center(controls[3])[0], b.X) && Near(controls[3].destination.width, 48.0F * b.Scale),
          "B: on SariaUI's B bubble");
  // Our D-pad at Single Screen's size (its HUD scale, 0.75 by default),
  // grown from the top-left corner of SariaUI's.
  const auto &g = r.Dpad.Group;
  const float left = SariaHud::kDpadCenterX + g.X - 30.0F * g.ScaleX;
  const float top = SariaHud::kDpadCenterY + g.Y - 30.0F * g.ScaleY;
  Require(Near(controls[4].destination.width, 28.0F * 0.75F) && Near(controls[4].destination.height, 28.0F * 0.75F),
          "D-pad cross: Single Screen's size");
  Require(Near(controls[5].destination.x, left) && Near(controls[5].destination.width, 14.0F * 0.75F) &&
              Near(center(controls[5])[1], center(controls[4])[1]) &&
              Near(center(controls[4])[0] - center(controls[5])[0], 21.5F * 0.75F),
          "D-pad left: Single Screen's size and spacing, at SariaUI's left edge");
  Require(Near(controls[7].destination.y, top) && Near(center(controls[4])[1] - center(controls[7])[1], 22.0F * 0.75F),
          "D-pad up: at SariaUI's top edge");
  Require(Near(controls[6].destination.x, 195.0F), "something far from every control stays");

  // Single Screen's HUD scale, then the player's D-pad scale, on top.
  hud.SetSingleScreenHudScale(1.0F);
  std::vector<UiPrimitive> cross{Control(30.5F, 67, 28), Control(9, 67, 14)};
  RelocateSariaHudControls(cross, hud.ControlAnchorsNow(m));
  Require(Near(cross[0].destination.width, 28.0F) && Near(cross[1].destination.x, left),
          "D-pad: Single Screen's HUD scale 1, the same corner");
  SariaHudRuntime bigger(SariaHud::Resolve(SariaHud::ParseUserLayout("UserHUD/dpad/scale=50\n")));
  cross = {Control(30.5F, 67, 28)};
  RelocateSariaHudControls(cross, bigger.ControlAnchorsNow(m));
  Require(Near(cross[0].destination.width, 28.0F * 0.75F * 1.5F), "D-pad: the player's D-pad scale on top");

  // Horseback and minigames: the native special B replaces ours; minigames
  // draw no buttons or D-pad.
  std::vector<UiPrimitive> b5{Control(248, 24, 32), Control(358, 20, 32)};
  m.Words[kAction + 0x48U] = 5U;
  RelocateSariaHudControls(b5, hud.ControlAnchorsNow(m));
  Require(!b5[0].visible && b5[1].visible, "horseback: our B is hidden");
  std::vector<UiPrimitive> b4{Control(248, 24, 32), Control(358, 20, 32), Control(30.5F, 67, 28)};
  m.Words[kAction + 0x48U] = 4U;
  RelocateSariaHudControls(b4, hud.ControlAnchorsNow(m));
  Require(!b4[0].visible && !b4[1].visible && !b4[2].visible, "minigame: no buttons or D-pad");
}

void TestWideCanvas() {
  std::vector<UiPrimitive> output{Control(0, 100, 10), Control(-10, 100, 10)};
  output[1].uv = {0.0F, 0.0F, 1.0F, 1.0F};
  PlaceSariaHudOnWideCanvas(output);
  Require(Near(output[0].destination.x, -5.0F + kSariaHudWideMargin) && output[0].visible,
          "left of 400-unit canvas: visible on the 16:9 canvas");
  Require(Near(output[1].destination.x, 0.0F) && Near(output[1].destination.width, kSariaHudWideMargin - 5.0F) &&
              Near(output[1].uv.x, (5.0F - kSariaHudWideMargin + 10.0F) / 10.0F, 1e-3F) && output[1].visible,
          "past the 16:9 edge: clipped with its UVs");
}

// Split screen (fill=tall/zoom): a 640x720 half's HUD canvas, 320x360
// native units centred on (200,120). Every element moves from its own edge
// to the canvas's, the same way for the game's parts and ours; the host HUD
// is scaled whole onto the half's 16:9-wide canvas.
void TestSplitHalf() {
  const auto r = SariaHud::Resolve();
  const auto split = SariaHud::Resolve(SplitHalfUserLayout({}, 320.0F, 360.0F));
  const float side = (kSariaHudWideCanvasWidth - 320.0F) * 0.5F;
  const auto moved = [&](SariaHud::Element e, float dx, float dy, const char *message) {
    const auto &a = r.Hud[e], &b = split.Hud[e];
    Require(Near(b.X, a.X + dx) && Near(b.Y, a.Y + dy) && Near(b.Scale, a.Scale), message);
  };
  moved(SariaHud::Hearts, side, -60.0F, "hearts: the canvas's top-left corner");
  moved(SariaHud::Magic, side, -60.0F, "magic: with the hearts");
  moved(SariaHud::Rupees, side, 60.0F, "rupees: bottom-left");
  moved(SariaHud::Keys, side, 60.0F, "keys: with the rupees");
  moved(SariaHud::Minimap, -side, 60.0F, "minimap: bottom-right");
  moved(SariaHud::AButton, -side, -60.0F, "A: top-right");
  moved(SariaHud::Timer, 0.0F, 60.0F, "timer: bottom, centred");
  const auto &b0 = r.Buttons.Buttons[SariaHud::B].Placement, &b1 = split.Buttons.Buttons[SariaHud::B].Placement;
  Require(Near(b1.X, b0.X - side) && Near(b1.Y, b0.Y - 60.0F) && Near(b1.Scale, b0.Scale), "B: top-right");
  const auto ii0 = SariaHud::ItemPose(r.Buttons, SariaHud::II, SariaHud::ItemPivot(r.Buttons));
  const auto ii1 = SariaHud::ItemPose(split.Buttons, SariaHud::II, SariaHud::ItemPivot(split.Buttons));
  Require(Near(ii1.X, ii0.X - side) && Near(ii1.Y, ii0.Y - 60.0F) && Near(ii1.Scale, ii0.Scale),
          "item buttons: top-right");
  Require(Near(split.Dpad.Group.X, r.Dpad.Group.X + side) && Near(split.Dpad.Group.Y, r.Dpad.Group.Y - 60.0F) &&
              Near(split.Dpad.Group.ScaleX, r.Dpad.Group.ScaleX),
          "D-pad: with the hearts");
  // Their right edge (II) and left edge (the hearts) stay inside the canvas.
  Require(ii1.X + 20.0F * ii1.Scale <= 360.0F && split.Hud[SariaHud::Hearts].X + 12.0F >= 40.0F,
          "the corners inside the 320 units");

  std::vector<UiPrimitive> output{Control(45, -55, 10), Control(360, 300, 10), Control(30, 100, 10)};
  PlaceSariaHudOnSplitHalf(output, 320.0F, 360.0F);
  const float scale = kSariaHudWideCanvasWidth / 320.0F;
  Require(Near(output[0].destination.x, 0.0F) && Near(output[0].destination.y, 0.0F) &&
              Near(output[0].destination.width, 10.0F * scale) && output[0].visible,
          "the canvas's top-left corner: the half's");
  Require(Near(output[1].destination.x + output[1].destination.width, kSariaHudWideCanvasWidth) &&
              Near(output[1].destination.y + output[1].destination.height, 360.0F * scale) && output[1].visible,
          "past the bottom-right corner: clipped");
  Require(!output[2].visible, "left of the canvas: hidden");
}

void TestNaviPulse() {
  Require(Near(SariaNaviOpacity(0, 1.0F), 1.0F) && Near(SariaNaviOpacity(600000, 1.0F), 0.3F),
          "Navi's call pulse: full, then 30% half a cycle later");
}

void TestCodeDiffers() {
  // One differing EUR word keeps every SariaUI HUD edit off: the Single
  // Screen HUD stays as it is.
  constexpr std::uint32_t helper = 0x08400000U, base = 0x08410000U;
  auto m = ActionMemory(helper, base);
  m.Words[0x003FB918U] = 0xE1A00000U;
  SariaHudRuntime hud;
  const auto before = m.Words;
  Require(!hud.TransformActionGroup(m, true, false) && hud.CodeDiffers(), "the A atlas is left to Single Screen");
  oot3d::recomp::a32::GuestState state;
  state.r[13] = 0x0FFF0000U;
  hud.Execute(kSariaHudModelViewPc, state, m);
  hud.Execute(kSariaHudLoadingIconPc, state, m);
  std::vector<UiPrimitive> output;
  SariaHudAtlases textures;
  textures.HudAtlas.semantic_name = "hud";
  Require(hud.AppendNativeHud(m, textures, true, 1.0F, output) == 0U && output.empty(), "no native HUD copies");
  Require(m.Words == before, "no guest memory written");
  // The hooks run only at their own pcs.
  Require(!IsSariaHudHookPc(kSariaHudActionPc) && IsSariaHudHookPc(0x003FB910U) && IsSariaHudHookPc(0x0041F280U),
          "the two SariaUI HUD hook pcs");
}

void TestFade() {
  auto m = CodeMemory();
  constexpr std::uint32_t play = 0x08900000U, helper = 0x08910000U, colors = 0x08920000U;
  m.Words[SariaHudGuest::kUi + 0xCU] = play;
  m.Words[play + 0x100U] = 0x0203U;
  m.Words[play + 0x7F24U] = 0x0100U;
  m.Words[play + 0x5C2CU] = 0U;
  m.Words[play + 0x7F10U] = 0U;
  m.Words[kMain + 0x34U] = 2U;
  m.Words[kAction + 0x18U] = helper;
  m.Words[helper] = 8U;
  m.Words[helper + 0x18U] = colors;
  for (std::uint32_t v = 0; v < 4U; ++v) m.PutFloats(colors + v * 16U, {1, 1, 1, 1});
  m.Words[SariaHudGuest::kQueue + 0x14U + 16U] = 0U;
  m.Words[SariaHudGuest::kQueue + 8U] = 0U;
  SariaHudRuntime hud;
  // The HUD draw's entry, then A's material (r0: its renderer).
  constexpr std::uint32_t renderer = 0x08930000U, model = 0x08940000U;
  m.Words[renderer + 0x354U] = model;
  m.Words[model] = kVtable;
  m.Words[kAction + 0x20U] = model;
  m.PutFloats(model + 0xFCU, {1});
  oot3d::recomp::a32::GuestState state;
  state.r[13] = 0x0FFF0000U;
  const auto hudDraw = [&](bool drawsA) {
    (void)hud.Execute(kSariaHudEntryPc, state, m);
    state.r[0] = state.r[4] = renderer;
    if (!drawsA) return;
    (void)hud.Execute(kSariaHudMaterialPc, state, m);
    (void)hud.Execute(kSariaHudMaterialEndPc, state, m);
  };
  hudDraw(true);
  Require(hud.AdvanceFade(m, false, 1000000) == 0.0F, "the first frame starts from nothing");
  Require(Near(hud.AdvanceFade(m, false, 1075000), 0.5F), "half of A's opacity after 75 ms");
  Require(Near(hud.AdvanceFade(m, false, 1150000), 1.0F), "A's opacity after 150 ms");
  Require(hud.AdvanceFade(m, true, 1160000) == 0.0F, "hidden at once while paused");
  // A left out of the HUD draw (the frames after the pause menu): the host
  // HUD stays out with it instead of following A's vertex alpha.
  hudDraw(false);
  Require(hud.AdvanceFade(m, false, 1170000) == 0.0F && hud.AdvanceFade(m, false, 1245000) == 0.0F,
          "no HUD while the HUD draw leaves A out");
  // A back: the return envelope (hud_return.h) from A's first draw.
  hudDraw(true);
  Require(hud.AdvanceFade(m, false, 1250000) == 0.0F, "the return starts with A's first draw");
  hudDraw(true);
  Require(Near(hud.AdvanceFade(m, false, 1325000), 0.5F), "half way back after 75 ms");
}

// The game log's "hud entry" line: from the first picture frame, once both
// HUDs are full (or never, after 8 s); again after the next cover.
void TestHudEntryTiming() {
  HudEntryTiming timing;
  HudEntryTiming::Sample s{0x08900000U, 0x34U, 1000000, 0.0F, false, 0.0F, 0.0F};
  Require(!timing.Observe(s), "covered: no line");
  s.NowUs = 1100000, s.Picture = 0.5F;
  Require(!timing.Observe(s), "the picture starts");
  s.NowUs = 1300000, s.Picture = 1.0F, s.Ready = true, s.Native = 0.4F;
  Require(!timing.Observe(s), "A fading in");
  s.NowUs = 1400000, s.Native = 1.0F, s.Hud = 0.3F;
  Require(!timing.Observe(s), "our HUD fading in");
  s.NowUs = 1550000, s.Hud = 1.0F;
  const auto line = timing.Observe(s);
  Require(line && *line == "hud entry: scene 0x34, from the first picture frame: picture full 200 ms, ready 200 ms, "
                           "game HUD 200 ms / full 300 ms, our HUD 300 ms / full 450 ms",
          "the entry's line");
  s.NowUs = 1600000;
  Require(!timing.Observe(s), "once per entry");
  s.NowUs = 2000000, s.Picture = 0.0F, s.Ready = false, s.Native = s.Hud = 0.0F;
  Require(!timing.Observe(s), "the next cover");
  s.NowUs = 2100000, s.Picture = 1.0F;
  Require(!timing.Observe(s) && !timing.Observe({0x08900000U, 0x34U, 10099000, 1.0F}), "within 8 s");
  const auto timeout = timing.Observe({0x08900000U, 0x34U, 10100000, 1.0F});
  Require(timeout && timeout->ends_with("game HUD never / full never, our HUD never / full never"),
          "8 s without a HUD");
  // The flag trace: each change from the cover on, times from the picture.
  HudEntryTiming traced;
  HudEntryTiming::Sample t{0x08900000U, 0x34U, 1000000, 0.0F, false, 0.0F, 0.0F, "-H"};
  (void)traced.Observe(t);
  t.NowUs = 1100000, t.Picture = 1.0F;
  (void)traced.Observe(t);
  t.NowUs = 1300000, t.Ready = true, t.Native = t.Hud = 1.0F, t.Flags = "D-";
  const auto tracedLine = traced.Observe(t);
  Require(tracedLine && tracedLine->ends_with("our HUD 200 ms / full 200 ms; trace -100:-H 200:D-"),
          "the flag changes, before and after the picture");
}

// The renderer styling (oot3d_saria_hud_style.h, oot3d_saria_hud_textures.h).
void TestStyle() {
  using namespace SariaHudTextures;
  const auto style = SariaHud::Resolve().Hud.Style;
  // HD number cells of num_all00.
  const auto two = FindNumberCell(24.0F, 0.0F, 12.0F, 12.0F);
  const auto red = FindNumberCell(128.0F + 36.0F, 60.0F, 12.0F, 21.0F);
  const auto colon = FindNumberCell(120.0F, 0.0F, 8.0F, 12.0F);
  Require(two && two->Row == 0U && two->Cell == 2U && red && red->Row == 4U && red->Cell == 14U && colon &&
              colon->Cell == 10U && !FindNumberCell(5.0F, 0.0F, 12.0F, 12.0F),
          "digit cells: rows, the colon and the red bank");
  oot3d::ui::UiTexturePixels base;
  base.width = 256U, base.height = 128U;
  base.rgba8.assign(256U * 128U * 4U, 0U);
  for (unsigned d = 0; d < 10U; ++d)
    for (unsigned y = 1; y < 11U; ++y)
      for (unsigned x = 3; x < 9U; ++x) {
        auto *p = base.rgba8.data() + ((y * 256U) + d * 12U + x) * 4U;
        p[0] = p[1] = p[2] = p[3] = 255U;
      }
  oot3d::ui::UiTexturePixels hd;
  Require(BuildNumberAtlas(base, LookOf(NumberVariant::Rupees, style), style, hd) &&
              hd.width == kNumberHdWidth * kNumberScale && hd.height == kNumberHdHeight * kNumberScale,
          "HD numbers: the padded 4x atlas");
  const auto pixel = [&](unsigned x, unsigned y) { return hd.rgba8.data() + (std::size_t(y) * hd.width + x) * 4U; };
  unsigned ink = 0U, rim = 0U;
  for (unsigned y = 0; y < (12U + 2U * kNumberPad) * kNumberScale; ++y)
    for (unsigned x = kNumberCellWidth * kNumberScale; x < 2U * kNumberCellWidth * kNumberScale; ++x) {
      const auto *p = pixel(x, y);
      if (p[3] > 200U && p[0] > 200U) ++ink;
      if (p[3] > 100U && p[0] < 40U) ++rim;
    }
  Require(ink > 100U && rim > 100U, "HD '1': white ink, black outline and shadow");
  // The game's own number draws: the same layout at four times the size,
  // published by its exact base level.
  oot3d::ui::UiTexturePixels native;
  Require(BuildNativeLayoutNumberAtlas(base, LookOf(NumberVariant::Timer, style), style, native) &&
              native.width == 1024U && native.height == 512U &&
              native.rgba8[((6U * 4U) * 1024U + 18U * 4U) * 4U + 3U] > 200U &&
              native.rgba8[((60U * 4U) * 1024U + 18U * 4U) * 4U + 3U] == 0U,
          "native-layout HD numbers: '1' in its own cell, an empty row stays empty");
  // Split screen: the second game takes the first's atlas (the same shared
  // pixels, never built again); another style or base is its own; off,
  // each call builds as before.
  {
    oot3d::ui::UiTexturePixels first, second, other, plain;
    ShareNumberAtlases(true);
    Require(SharedNumberAtlas(base, LookOf(NumberVariant::Rupees, style), style, first) &&
                SharedNumberAtlas(base, LookOf(NumberVariant::Rupees, style), style, second) &&
                first.shared_rgba8 != nullptr && first.shared_rgba8 == second.shared_rgba8 &&
                first.rgba8.empty() && second.width == hd.width && second.height == hd.height &&
                *second.shared_rgba8 == hd.rgba8,
            "shared HD numbers: the first build's pixels, handed on");
    auto outlined = style;
    outlined.Outline.Enabled = !outlined.Outline.Enabled;
    Require(SharedNumberAtlas(base, LookOf(NumberVariant::Rupees, outlined), outlined, other) &&
                other.shared_rgba8 != first.shared_rgba8,
            "shared HD numbers: another style builds its own");
    oot3d::ui::UiTexturePixels sharedNative;
    Require(SharedNativeLayoutNumberAtlas(base, LookOf(NumberVariant::Timer, style), style, sharedNative) &&
                sharedNative.shared_rgba8 != nullptr && *sharedNative.shared_rgba8 == native.rgba8,
            "shared native-layout numbers: the same pixels");
    ShareNumberAtlases(false);
    Require(SharedNumberAtlas(base, LookOf(NumberVariant::Rupees, style), style, plain) &&
                plain.shared_rgba8 == nullptr && plain.rgba8 == hd.rgba8,
            "unshared HD numbers: built as before");
  }
  std::vector<std::uint8_t> encoded(256U * 128U * 2U, 0U);
  encoded[2] = 0x0F; // texel (1,0) of the first tile: alpha only
  oot3d::ui::UiTexturePixels decoded;
  Require(DecodeNumberAtlas(encoded, decoded) && decoded.rgba8[4U + 3U] == 255U && decoded.rgba8[3] == 0U,
          "num_all00 RGBA4 Morton decode");
  auto published = std::make_shared<Oot3d::Renderer::TextureSubstitution>();
  published->NativeFormat = 4U, published->Width = 256U, published->Height = 128U;
  published->NativeBytes = encoded;
  Oot3d::Renderer::PublishTextureSubstitution(published);
  auto other = encoded;
  other[100] = 1U;
  Require(Oot3d::Renderer::FindTextureSubstitution(4U, 256U, 128U, encoded) != nullptr &&
              Oot3d::Renderer::FindTextureSubstitution(4U, 256U, 128U, other) == nullptr &&
              Oot3d::Renderer::FindTextureSubstitution(0U, 256U, 128U, encoded) == nullptr,
          "texture substitution: only the exact native bytes");
  Oot3d::Renderer::PublishTextureSubstitution(nullptr);
  // The rounded magic meter.
  oot3d::ui::UiTexturePixels mask;
  BuildMeterShape({MeterShape::Mask, 10.0F, 3.0F, 2.0F, 1.0F, 0.0F, 10.0F, 3.0F}, mask);
  Require(mask.width == 160U && mask.height == 48U && mask.rgba8[(24U * 160U + 80U) * 4U + 3U] == 255U &&
              mask.rgba8[3] == 0U,
          "meter mask: solid inside, the rounded corner clear");
  std::vector<UiPrimitive> meter(4);
  const float f = 0.5F;
  const std::array<oot3d::ui::UiRect, 4> rects{{{10.0F, 20.0F, 8.0F * f, 8.0F * f},
                                                 {10.0F + 8.0F * f, 20.0F, 66.0F * f, 8.0F * f},
                                                 {10.0F + 74.0F * f, 20.0F, 8.0F * f, 8.0F * f},
                                                 {10.0F + 2.0F * f, 20.0F + 2.0F * f, 39.0F * f, 4.0F * f}}};
  for (unsigned q = 0; q < 4U; ++q) {
    meter[q].role = q == 3U ? UiPrimitiveRole::MagicFill : UiPrimitiveRole::MagicFrame;
    meter[q].source_quad = 59U + q;
    meter[q].destination = rects[q];
    meter[q].color.alpha = 1.0F;
    meter[q].texture.semantic_name = "top";
  }
  Require(SariaHudStyle::StyleMagicMeter(meter, 0U, style, 1.0F) && meter.size() == 4U, "meter: four layers");
  bool shapes = true;
  for (const auto &p : meter) shapes &= p.texture.semantic_name.starts_with("saria/meter/");
  const float padding = 2.0F * style.MagicBorder * style.MagicPaddingRatio;
  Require(shapes && Near(meter[3].destination.width, (82.0F - 2.0F * padding) * f * 0.5F, 1e-2F) &&
              Near(meter[3].color.green, 1.0F) && Near(meter[2].color.alpha, style.MagicBackgroundOpacity),
          "meter: half the fill, its colour, the backdrop's opacity");
  // Heart contours: a styled, larger copy of the cell.
  std::vector<UiPrimitive> hearts(1);
  hearts[0].role = UiPrimitiveRole::Heart;
  hearts[0].texture.semantic_name = "top";
  hearts[0].uv = {240.0F / 512.0F, 100.0F / 256.0F, 16.0F / 512.0F, 16.0F / 256.0F};
  hearts[0].destination = {0.0F, 0.0F, 10.0F, 10.0F};
  Require(SariaHudStyle::StyleHearts(hearts, style) == 1U &&
              hearts[0].texture.semantic_name.starts_with("saria/sprite/") && hearts[0].destination.x < 0.0F &&
              hearts[0].destination.width > 10.0F,
          "hearts: the outlined copy, grown by its rim");
  oot3d::ui::UiTexturePixels atlas, sprite;
  atlas.width = 512U, atlas.height = 256U;
  atlas.rgba8.assign(512U * 256U * 4U, 0U);
  for (unsigned y = 104; y < 112U; ++y)
    for (unsigned x = 244; x < 252U; ++x) {
      auto *p = atlas.rgba8.data() + (y * 512U + x) * 4U;
      p[0] = 255U, p[3] = 255U;
    }
  Require(BuildSprite(atlas, SpriteKind::Heart, {240.0F / 512.0F, 100.0F / 256.0F, 16.0F / 512.0F, 16.0F / 256.0F},
                      QuantizeUvPerUnit(1.6F / 512.0F), QuantizeUvPerUnit(1.6F / 256.0F), style, sprite),
          "heart sprite built");
  unsigned outline = 0U, face = 0U;
  for (std::size_t i = 0; i < sprite.rgba8.size(); i += 4U) {
    if (sprite.rgba8[i + 3U] > 128U && sprite.rgba8[i] > 200U) ++face;
    if (sprite.rgba8[i + 3U] > 128U && sprite.rgba8[i] < 100U) ++outline;
  }
  Require(face > 0U && outline > 0U, "heart sprite: the tinted face and its dark outline");
  // The bubbles: B and two halves for each of X/Y/I/II (their letters are
  // the host's, TestLetters).
  const auto buttons = SariaHud::Resolve().Buttons;
  const auto bubbles = SariaHudButtons::MakeGeometry(buttons, 0.5F, false, false);
  const auto horseback = SariaHudButtons::MakeGeometry(buttons, 0.5F, true, false);
  Require(bubbles.Circles.Count == 9U && horseback.Circles.Count == 8U && Near(bubbles.Circles.Colors[3], 0.5F),
          "bubbles: nine quads (none for a native B), the fade in their alpha");
}

bool Overlap(const oot3d::ui::UiRect &a, const oot3d::ui::UiRect &b) {
  return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

oot3d::ui::UiTextureIdentity Texture(const char *name) {
  oot3d::ui::UiTextureIdentity t;
  t.semantic_name = name;
  return t;
}

// custom_ui01's R of ZR and L of ZL, as the bridge passes them.
std::array<SariaHudButtons::ShoulderLabel, 2> Shoulders() {
  const auto atlas = Texture("oot3d/topscreen/3.0/ui_atlas");
  return {{{atlas, {54.625F / 512.0F, 231.0F / 256.0F, 7.75F / 512.0F, 16.0F / 256.0F}, 7.75F / 16.0F},
           {atlas, {253.0F / 512.0F, 227.0F / 256.0F, 6.375F / 512.0F, 16.0F / 256.0F}, 6.375F / 16.0F}}};
}

// The pause slot bar's R / L (oot3d_saria_pause_slot_letters.h) are the
// HUD's own cells of custom_ui01, the whole ZR / ZL after the swap.
void TestSlotBarCells() {
  for (const bool swapped : {false, true}) {
    const auto labels = BuildTopScreenTouchLabelsGeometry(1.0F, swapped, swapped);
    for (unsigned slot = 0; slot < 2U; ++slot) {
      const auto cell = SariaSlotLetters::AtlasCell(slot, swapped);
      const auto &q = labels.Quads[slot];
      Require(cell.X == q.AtlasOrigin.X && cell.Y == q.AtlasOrigin.Y && cell.Width == q.AtlasSize.X &&
                  cell.Height == q.AtlasSize.Y,
              "the slot bar's R / L (ZR / ZL) are the HUD's cells");
    }
  }
}

// SariaUI's letters: host primitives above the item icons and ammo counts
// (the console showed the bomb's fuse over I, the bottle's cork over II);
// items I and II read R and L, the Switch shoulders they are on.
void TestLetters() {
  const auto buttons = SariaHud::Resolve().Buttons;
  const auto cursor = Texture("oot3d/native/pause_shared/cursor");
  const auto shoulders = Shoulders();
  // An item icon and its ammo digit in I, appended before the letters.
  const auto pivot = SariaHud::ItemPivot(buttons);
  const auto itemI = SariaHud::ItemPose(buttons, SariaHud::I, pivot);
  std::vector<UiPrimitive> output(2U);
  output[0].layer = 13U, output[1].layer = 14U;
  const float half = SariaHud::BubbleWidth(SariaHud::I) * itemI.Scale * 0.5F;
  output[0].destination = {itemI.X - half, itemI.Y - half, 2.0F * half, 2.0F * half};
  output[1].destination = {itemI.X, itemI.Y, 6.0F, 8.0F};
  Require(SariaHudButtons::AppendLetters(buttons, 0.5F, cursor, shoulders, false, output) == 4U,
          "four letters: X, Y, R and L");
  constexpr std::size_t outlines = 4U * SariaHudButtons::kLetterOutlineDirections;
  const std::size_t first = 2U + outlines;
  Require(output.size() == first + 4U, "each letter: its outline copies, then the letter");
  // The renderer's order: stable by layer.
  std::vector<std::size_t> order(output.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(),
                   [&](std::size_t a, std::size_t b) { return output[a].layer < output[b].layer; });
  for (std::size_t i = 0; i < order.size(); ++i)
    Require(order[i] == i, "outlines over the item icons and ammo digits, letters over the outlines");
  // The outline: every letter's own glyph in black, all around it within
  // kLetterOutlineWidth screen units, 1-2 px at 720p (the bottle's orange
  // cork under L, english.9), drawn under every letter and above the icon.
  for (std::size_t n = 0; n < 4U; ++n) {
    const auto &l = output[first + n];
    constexpr float r = SariaHudButtons::kLetterOutlineWidth;
    float left = 0.0F, right = 0.0F, up = 0.0F, down = 0.0F;
    for (unsigned d = 0; d < SariaHudButtons::kLetterOutlineDirections; ++d) {
      const auto &o = output[2U + n * SariaHudButtons::kLetterOutlineDirections + d];
      const float dx = o.destination.x - l.destination.x, dy = o.destination.y - l.destination.y;
      Require(o.texture.semantic_name == l.texture.semantic_name && Near(o.uv.x, l.uv.x) && Near(o.uv.y, l.uv.y) &&
                  Near(o.uv.width, l.uv.width) && Near(o.destination.width, l.destination.width) &&
                  Near(o.destination.height, l.destination.height) && o.source_quad == l.source_quad &&
                  o.layer == l.layer,
              "an outline copy: the letter's own glyph and size");
      Require(o.color.red == 0.0F && o.color.green == 0.0F && o.color.blue == 0.0F &&
                  Near(o.color.alpha, 0.5F * SariaHudButtons::kLetterOutlineOpacity),
              "an outline copy: black, in the HUD's fade");
      Require(std::hypot(dx, dy) <= r * 1.001F && r >= 1.0F / 3.0F && r <= 2.0F / 3.0F,
              "an outline copy: 1-2 px out at 720p (3 px a unit)");
      left = std::min(left, dx), right = std::max(right, dx), up = std::min(up, dy), down = std::max(down, dy);
    }
    Require(Near(left, -r) && Near(right, r) && Near(up, -r) && Near(down, r), "the outline goes all around");
  }
  const auto &labels = buttons.ItemLabels;
  for (std::size_t i = first; i < output.size(); ++i) {
    const auto &l = output[i];
    const auto button = l.source_quad;
    const auto p = SariaHud::ItemPose(buttons, button, pivot);
    const float size = 16.0F * p.Scale * labels.Scale;
    const float cx = p.X + labels.X * p.Scale, cy = p.Y + (-11.0F + labels.Y) * p.Scale;
    Require(Near(l.color.alpha, 0.5F) && Near(l.destination.height, size) &&
                Near(l.destination.x + l.destination.width * 0.5F, cx) &&
                Near(l.destination.y + size * 0.5F, cy),
            "a letter: SariaUI's place and size");
    if (button == SariaHud::X || button == SariaHud::Y) {
      const float ty = 48.0F, tx = button == SariaHud::X ? 64.0F : 80.0F;
      Require(l.texture.semantic_name == cursor.semantic_name && Near(l.destination.width, size) &&
                  Near(l.uv.x, (tx + 0.5F) / 128.0F) && Near(l.uv.y, (ty + 0.5F) / 128.0F) &&
                  Near(l.uv.width, 15.0F / 128.0F),
              "X and Y: menu_cursor00's cells (host atlases top-down)");
    } else {
      const auto &s = shoulders[button == SariaHud::I ? 0U : 1U];
      Require(l.texture.semantic_name == s.Texture.semantic_name && Near(l.uv.x, s.Uv.x) &&
                  Near(l.uv.width, s.Uv.width) && Near(l.destination.width, size * s.Aspect),
              "item I reads R and item II L (custom_ui01's R of ZR, L of ZL), as high as a letter");
    }
  }
  Require(Overlap(output[0].destination, output[first + 2U].destination) &&
              Overlap(output[0].destination, output[2U + 2U * SariaHudButtons::kLetterOutlineDirections].destination),
          "fixture: I's icon reaches its label and its outline (they are what draws over it)");
  // Without the TopScreen atlas: SariaUI's I and II cells.
  std::vector<UiPrimitive> plain;
  Require(SariaHudButtons::AppendLetters(buttons, 1.0F, cursor, {}, false, plain) == 4U && plain.size() == 4U + outlines &&
              plain[outlines + 2U].texture.semantic_name == cursor.semantic_name &&
              Near(plain[outlines + 2U].uv.x, 64.5F / 128.0F) && Near(plain[outlines + 2U].uv.y, 32.5F / 128.0F),
          "no R/L art: SariaUI's own I and II letters");
  std::vector<UiPrimitive> none;
  Require(SariaHudButtons::AppendLetters(buttons, 0.0F, cursor, shoulders, true, none) == 0U,
          "no letters while faded out");

  // A sideways Joy-Con has no R or L: its half draws no I/II bubbles,
  // letters, icons or counts; a full controller's keeps them.
  SariaHudRuntime hud;
  auto m = CodeMemory();
  m.Words[kAction + 0x48U] = 0U;
  Require(SariaHudButtons::MakeGeometry(hud.ButtonsNow(), 1.0F, false, false).Circles.Count == 9U &&
              !hud.ControlAnchorsNow(m)[SariaLaneI].Hidden && !hud.ControlAnchorsNow(m)[SariaLaneII].Hidden,
          "a full controller's half lost its R/L bubbles");
  hud.SetShoulderItemsShown(false);
  const auto anchors = hud.ControlAnchorsNow(m);
  Require(SariaHudButtons::MakeGeometry(hud.ButtonsNow(), 1.0F, false, false).Circles.Count == 5U &&
              anchors[SariaLaneI].Hidden && anchors[SariaLaneII].Hidden && !anchors[SariaLaneX].Hidden &&
              !anchors[SariaLaneY].Hidden && !anchors[SariaLaneB].Hidden,
          "a sideways Joy-Con's half: B, X and Y bubbles only");
  std::vector<UiPrimitive> sideways;
  Require(SariaHudButtons::AppendLetters(hud.ButtonsNow(), 1.0F, cursor, shoulders, false, sideways) == 2U &&
              sideways.size() == 2U * (SariaHudButtons::kLetterOutlineDirections + 1U) &&
              sideways[sideways.size() - 2U].source_quad == SariaHud::X &&
              sideways.back().source_quad == SariaHud::Y,
          "a sideways Joy-Con's half: X and Y letters only");
  // Single Screen's item I and II icons and counts go with their lanes.
  std::vector<UiPrimitive> lanes{Control(382, 44, 20), Control(390, 52, 6), Control(358, 68, 20),
                                 Control(358, 20, 20), Control(334, 44, 20)};
  for (auto &p : lanes) p.texture = Texture("oot3d/native/pause_shared/item_icons");
  RelocateSariaHudControls(lanes, anchors, true);
  Require(!lanes[0].visible && !lanes[1].visible && !lanes[2].visible && lanes[3].visible && lanes[4].visible,
          "a sideways Joy-Con's half kept item I/II's icons or counts");
  hud.SetShoulderItemsShown(true);
  Require(SariaHudButtons::MakeGeometry(hud.ButtonsNow(), 1.0F, false, false).Circles.Count == 9U,
          "the R/L bubbles come back with a full controller");
}

// SariaUI's B with Single Screen's HD art (0.2.9, user: "we don't have HD HUD
// textures on the SariaUI: the sword and the B are SD"). The sword was a guest
// mesh sampling the game's menu_top_parts00, which TopScreen's override
// rewrites before the PICA draw, so no texture pack image matched: the 1x
// sword at ~3.5 px a texel. It is now Single Screen's own copy of quad 35
// (menu_top_parts00 through the UI renderer: the pack's or TopScreen's 3x
// image), fitted where SariaUI fits its sword. B's letter was hud_all00's
// 6x7-texel glyph; with TopScreen's HD art its bubble is drawn without it and
// menu_cursor00's B is drawn as X's and Y's letters are.
void TestHdB() {
  SariaHudRuntime hud;
  const auto &buttons = hud.Layout().Buttons;
  const auto &b = buttons.Buttons[SariaHud::B].Placement;
  auto m = CodeMemory();
  m.Words[kAction + 0x48U] = 0U;
  const auto pauseTopPage = Texture("oot3d/native/pause_shared/pause_top_page");
  // Single Screen's B lane as its compositor draws it about (248, 24): the
  // circle (custom_ui01) and the native touch copies of the B label (34)
  // and sword (35) (AppendTopScreenNativeTouchCopies).
  const auto copy = [&](std::uint32_t quad, float x, float y, float width, float height) {
    UiPrimitive p;
    p.owner_address = 0x005D4A8CU;
    p.role = UiPrimitiveRole::TouchControl;
    p.source_quad = quad;
    p.texture = pauseTopPage;
    p.destination = {x, y, width, height};
    p.uv = {0.5F, 0.25F, 38.0F / 512.0F, 34.0F / 256.0F};
    p.layer = 13U;
    return p;
  };
  auto circle = Control(248.0F, 24.0F, 32.0F);
  circle.texture = Texture("oot3d/topscreen/3.0/ui_atlas");
  std::vector<UiPrimitive> lane{circle, copy(34U, 232.0F, 9.0F, 12.0F, 12.0F), copy(35U, 229.0F, 11.0F, 38.0F, 34.0F)};
  const auto sword = SariaHudButtons::ItemPlace(buttons, false);
  Require(sword.has_value(), "fixture: SariaUI's B");
  RelocateSariaHudControls(lane, hud.ControlAnchorsNow(m), true, sword);
  Require(!lane[0].visible && !lane[1].visible, "Single Screen's B circle and label hidden under SariaUI's bubble");
  const auto &s = lane[2];
  const auto &icons = buttons.ItemIcons;
  const float cx = b.X + icons.X * b.Scale, cy = b.Y + (5.0F + icons.Y) * b.Scale, side = 30.0F * b.Scale * icons.Scale;
  Require(s.visible && s.texture.semantic_name == pauseTopPage.semantic_name && Near(s.uv.x, 0.5F) &&
              Near(s.uv.width, 38.0F / 512.0F) && s.layer == 13U,
          "B's sword must be Single Screen's host copy (menu_top_parts00 through the UI renderer: its HD image)");
  Require(Near(s.destination.x + s.destination.width * 0.5F, cx) &&
              Near(s.destination.y + s.destination.height * 0.5F, cy) && Near(s.destination.width, side) &&
              Near(s.destination.height, side * 34.0F / 38.0F),
          "B's sword: where SariaUI fits it (30 units at the item offset, its longer side), its aspect kept");
  // A native special B (horseback, minigames) or no SariaUI B: no sword.
  std::vector<UiPrimitive> special{copy(35U, 229.0F, 11.0F, 38.0F, 34.0F)};
  m.Words[kAction + 0x48U] = 5U;
  RelocateSariaHudControls(special, hud.ControlAnchorsNow(m), true, SariaHudButtons::ItemPlace(buttons, true));
  Require(!special[0].visible && !SariaHudButtons::ItemPlace(buttons, true), "horseback: the native special B only");
  m.Words[kAction + 0x48U] = 0U;
  std::vector<UiPrimitive> none{copy(35U, 229.0F, 11.0F, 38.0F, 34.0F)};
  RelocateSariaHudControls(none, hud.ControlAnchorsNow(m), true, std::nullopt);
  Require(!none[0].visible, "no sword place (items hidden): no sword");
  // Before the game drew SariaUI's bubbles: Single Screen's whole B, moved.
  std::vector<UiPrimitive> plain{copy(35U, 229.0F, 11.0F, 38.0F, 34.0F)};
  RelocateSariaHudControls(plain, hud.ControlAnchorsNow(m), false, sword);
  const float f = SariaHud::BubbleWidth(SariaHud::B) * b.Scale / 32.0F;
  Require(plain[0].visible && Near(plain[0].destination.width, 38.0F * f), "without the bubbles: moved with B");
  Require(!hud.SwordPlace(m) && !hud.BItemPlace(m), "no sword place before the game drew SariaUI's B");

  // B's bubble without hud_all00's letter: the B tile's lower half (rows
  // 32.5..55.5 of 9.5..55.5), the top one mirrored, as X's from A's tile.
  const auto lettered = SariaHudButtons::MakeGeometry(buttons, 1.0F, false, false);
  const auto letterless = SariaHudButtons::MakeGeometry(buttons, 1.0F, false, true);
  Require(lettered.Circles.Count == 9U && letterless.Circles.Count == 10U, "B in two halves without its letter");
  const auto &g = letterless.Circles;
  const float size = SariaHud::BubbleWidth(SariaHud::B) * b.Scale, height = size * SariaHud::kBubbleAspectY;
  Require(Near(g.Positions[0], b.X - size * 0.5F) && Near(g.Positions[1], b.Y - height * 0.5F) &&
              Near(g.Positions[10], b.Y) && Near(g.Positions[12 + 1], b.Y) &&
              Near(g.Positions[12 + 10], b.Y + height * 0.5F) && Near(g.Positions[12 + 9], b.X + size * 0.5F),
          "the two halves fill B's bubble");
  for (unsigned v = 1U; v < 16U; v += 2U)
    Require(g.Uvs[v] >= 200.5F / 256.0F - 1e-6F && g.Uvs[v] <= 223.5F / 256.0F + 1e-6F,
            "only the tile's lower half: no row of hud_all00's B glyph (rows 13..19)");
  Require(Near(g.Uvs[1], 200.5F / 256.0F) && Near(g.Uvs[5], 223.5F / 256.0F) && Near(g.Uvs[8 + 1], 223.5F / 256.0F) &&
              Near(g.Uvs[8 + 5], 200.5F / 256.0F),
          "the top half mirrored, the bottom half as it is");
  Require(Near(lettered.Circles.Uvs[1], 246.5F / 256.0F) && Near(lettered.Circles.Uvs[5], 200.5F / 256.0F),
          "without the host's letter: the whole tile, its own B");
  // The host's B: menu_cursor00's cell (96, 48), in its bubble as X's letter
  // is in X's, outlined, after the icons.
  const auto cursor = Texture("oot3d/native/pause_shared/cursor");
  std::vector<UiPrimitive> letters;
  Require(SariaHudButtons::AppendLetters(buttons, 0.5F, cursor, Shoulders(), true, letters) == 5U &&
              letters.size() == 5U * (SariaHudButtons::kLetterOutlineDirections + 1U),
          "five letters with B's, each outlined");
  const auto &l = letters[5U * SariaHudButtons::kLetterOutlineDirections];
  const auto pivot = SariaHud::ItemPivot(buttons);
  const auto x = SariaHud::ItemPose(buttons, SariaHud::X, pivot);
  const auto &xl = letters[5U * SariaHudButtons::kLetterOutlineDirections + 1U];
  const float k = size / SariaHud::BubbleWidth(SariaHud::X), xSize = SariaHud::BubbleWidth(SariaHud::X) * x.Scale;
  Require(l.source_quad == SariaHud::B && l.texture.semantic_name == cursor.semantic_name &&
              Near(l.uv.x, 96.5F / 128.0F) && Near(l.uv.y, 48.5F / 128.0F) && Near(l.uv.width, 15.0F / 128.0F) &&
              l.layer == SariaHudButtons::kLetterLayer && Near(l.color.alpha, 0.5F),
          "B's letter: menu_cursor00's B cell (row 48: X, Y, B), the letters' layer and fade");
  Require(xl.source_quad == SariaHud::X && Near(l.destination.width / size, xl.destination.width / xSize) &&
              Near(l.destination.x + l.destination.width * 0.5F - b.X, (xl.destination.x + xl.destination.width * 0.5F - x.X) * k / x.Scale) &&
              Near(l.destination.y + l.destination.height * 0.5F - b.Y, (xl.destination.y + xl.destination.height * 0.5F - x.Y) * k / x.Scale),
          "B's letter: sized and placed in its bubble as X's in X's");
  // menu_cursor00's B glyph is 11 of its cell's 16 rows; hud_all00's was 7
  // of the B tile's 46 rows (the bubble 47/48 of its width tall).
  Require(l.destination.height * 11.0F / 16.0F > 1.3F * 7.0F * size / 47.0F,
          "B's letter: taller than hud_all00's 7-texel glyph, as tall as X's");
}

// A sideways Joy-Con's SL and SR (L3 held) on SariaUI's buttons: in the R/L
// bubbles' places as the rail runs (SL R's, left; SR L's, right), icon and
// ammo clear of every bubble and letter its half draws, inside the canvas,
// full screen and in a split half (fill=tall and zoom; 1280x360 halves
// too); gone when L3 is let go. As an item in X's circle (int3 h-02-L3: they
// were smaller, faint, their ammo in the small native digits): its icon's
// size, its count's HD digits at its count's size, full opacity when usable.
void TestShiftSides() {
  TopScreenUiConfig config;
  config.AdultDpad[2] = config.AdultDpad[3] = TopScreenDpadAction::Item;
  config.AdultDpadItemSlots[2] = 1U; // nuts
  config.AdultDpadItemSlots[3] = 0U; // sticks
  TopScreenDpadPresentationState state;
  state.GroupAlpha = 0.3F; // the D-pad cross's: not the sides'
  state.Inventory.fill(0xFFU);
  state.Inventory[0] = 0x00U, state.Inventory[1] = 0x01U;
  state.Ammo[0] = 10U, state.Ammo[1] = 20U;
  const auto items = Texture("oot3d/native/pause_shared/item_icons");
  const auto atlas = Texture("ui-atlas");
  const auto glyphs = Texture("oot3d/native/pause_shared/number_glyphs");
  const auto cursor = Texture("oot3d/native/pause_shared/cursor");
  const std::array<std::array<float, 2>, 2> sources{
      {{kTopScreenShiftDpadSides[0].X, kTopScreenShiftDpadSides[0].Y},
       {kTopScreenShiftDpadSides[1].X, kTopScreenShiftDpadSides[1].Y}}};
  const float middle = (sources[0][0] + sources[1][0]) * 0.5F;
  const auto sidesAt = [&](float progress) {
    std::vector<UiPrimitive> sides;
    (void)AppendTopScreenShiftDpadSides(TopScreenShiftFlip{progress}, config, state, {}, 1.0F, items, atlas,
                                        glyphs, sides, TopScreenShiftSideSize::FaceItem);
    return sides;
  };
  Require(sidesAt(0.0F).empty() && sidesAt(0.25F).empty(), "SL/SR shown without the shift layer");
  struct Canvas {
    float Width, Height;
    bool Split;
  };
  // Full screen: SariaUI's 16:9 canvas (its L bubble itself reaches past
  // the 400-unit one, PlaceSariaHudOnWideCanvas).
  for (const auto canvas : {Canvas{kSariaHudWideCanvasWidth, 240.0F, false}, Canvas{320.0F, 360.0F, true},
                            Canvas{1280.0F / 1.5F, 240.0F, true}}) {
    const auto layout = SariaHud::Resolve(canvas.Split ? SplitHalfUserLayout({}, canvas.Width, canvas.Height)
                                                       : SariaHud::UserLayout{});
    SariaHudRuntime hud(layout);
    hud.SetShoulderItemsShown(false);
    auto m = CodeMemory();
    m.Words[kAction + 0x48U] = 0U;
    auto sides = sidesAt(1.0F);
    Require(sides.size() == 2U + 4U, "fixture: SL's nuts and SR's sticks, two ammo digits each");
    PlaceSariaShiftSides(sides, sources, middle, hud.ControlAnchorsNow(m));
    (void)SariaHudStyle::StyleAmmoCounts(sides, 0U, layout.Hud.Style);
    // The half's circles (A, B, X and Y) and letters (X and Y).
    const auto &b = layout.Buttons;
    const auto pivot = SariaHud::ItemPivot(b);
    const auto &bPose = b.Buttons[SariaHud::B].Placement;
    const auto &a = layout.Hud[SariaHud::AButton];
    std::vector<std::array<float, 3>> circles{
        {bPose.X, bPose.Y, SariaHud::BubbleWidth(SariaHud::B) * 0.5F * bPose.Scale},
        {SariaHud::kActionAnchorX + a.X, SariaHud::kActionAnchorY + a.Y, 19.0F * a.Scale}};
    for (const auto button : {SariaHud::X, SariaHud::Y}) {
      const auto p = SariaHud::ItemPose(b, button, pivot);
      circles.push_back({p.X, p.Y, SariaHud::BubbleWidth(button) * 0.5F * p.Scale});
    }
    std::vector<UiPrimitive> letters;
    Require(SariaHudButtons::AppendLetters(hud.ButtonsNow(), 1.0F, cursor, Shoulders(), false, letters) == 2U,
            "fixture: the X and Y letters");
    // Each side within the bubble it replaces, in the rail's order held
    // sideways: SL (left shoulder) in R's (item I), SR in L's (item II), SL
    // left of SR.
    const auto ii = SariaHud::ItemPose(b, SariaHud::II, pivot), itemI = SariaHud::ItemPose(b, SariaHud::I, pivot);
    const float f = SariaHud::BubbleWidth(SariaHud::I) * itemI.Scale / 32.0F;
    Require(Near(sides[0].destination.x + sides[0].destination.width * 0.5F, itemI.X) &&
                Near(sides[0].destination.y + sides[0].destination.height * 0.5F, itemI.Y) &&
                Near(sides[1].destination.x + sides[1].destination.width * 0.5F, ii.X) &&
                Near(sides[1].destination.y + sides[1].destination.height * 0.5F, ii.Y) &&
                Near(sides[0].destination.width, TopScreenNativeItemSlotFrame(1U).Size * f),
            "SL/SR must sit where the R and L bubbles were, an item in X's circle's size");
    Require(sides[0].destination.x < sides[1].destination.x, "SL must be left of SR, as on the Joy-Con's rail");
    // Their ammo as a native count in X's circle (moved and styled as
    // ComposeSariaHud does): SariaUI's HD digits, the same size and place
    // in the bubble; all at full opacity while usable.
    std::vector<UiPrimitive> xCount;
    (void)AppendTopScreenAmmoDigits(0x005C9940U, 0x1234U, 20U, 358.0F, 23.0F, 0.7F, glyphs, xCount);
    for (auto &p : xCount) p.role = UiPrimitiveRole::AmmoCounter;
    RelocateSariaHudControls(xCount, hud.ControlAnchorsNow(m), true);
    (void)SariaHudStyle::StyleAmmoCounts(xCount, 0U, layout.Hud.Style);
    const auto xPose = SariaHud::ItemPose(b, SariaHud::X, pivot);
    Require(xCount.size() >= 2U && xCount[0].texture.semantic_name != glyphs.semantic_name,
            "fixture: X's count in SariaUI's HD digits");
    for (std::size_t digit = 0U; digit < 2U; ++digit) {
      const auto &s = sides[2U + digit].destination, &n = xCount[digit].destination;
      Require(sides[2U + digit].role == UiPrimitiveRole::AmmoCounter &&
                  sides[2U + digit].texture.semantic_name == xCount[digit].texture.semantic_name &&
                  Near(s.width, n.width) && Near(s.height, n.height) && Near(s.x - itemI.X, n.x - xPose.X) &&
                  Near(s.y - itemI.Y, n.y - xPose.Y),
              "SL's ammo must be a circle count: SariaUI's HD digits, its size and place");
    }
    for (std::size_t i = 0U; i < 6U; ++i)
      Require(Near(sides[i].color.alpha, 1.0F), "a usable SL/SR item or its ammo dimmed");
    unsigned icons = 0U;
    for (const auto &s : sides) {
      Require(s.visible, "SL/SR (or their ammo) hidden");
      const auto &d = s.destination;
      if (s.texture.semantic_name == items.semantic_name) ++icons;
      for (const auto &c : circles) {
        const float nx = std::clamp(c[0], d.x, d.x + d.width), ny = std::clamp(c[1], d.y, d.y + d.height);
        Require(std::hypot(nx - c[0], ny - c[1]) > c[2], "SL/SR or their ammo overlap a button's circle");
      }
      for (const auto &l : letters)
        Require(!Overlap(d, l.destination), "SL/SR or their ammo overlap a button's letter");
      Require(d.x >= 200.0F - canvas.Width * 0.5F && d.x + d.width <= 200.0F + canvas.Width * 0.5F &&
                  d.y >= 120.0F - canvas.Height * 0.5F && d.y + d.height <= 120.0F + canvas.Height * 0.5F,
              "SL/SR or their ammo past the canvas's edge");
    }
    Require(icons == 2U, "both SL and SR icons");
    // Within the replaced bubbles: no side reaches another lane's place;
    // the icons inside it, the counts (and their backdrops) no further out
    // than X's own count reaches from its bubble's centre.
    float left = INFINITY, top = INFINITY, right = -INFINITY, bottom = -INFINITY;
    for (const auto &n : xCount) {
      const auto &d = n.destination;
      left = std::min(left, d.x - xPose.X), top = std::min(top, d.y - xPose.Y);
      right = std::max(right, d.x + d.width - xPose.X), bottom = std::max(bottom, d.y + d.height - xPose.Y);
    }
    for (const auto &s : sides) {
      const auto &d = s.destination;
      const float cx = d.x + d.width * 0.5F;
      const auto &home = cx > (ii.X + itemI.X) * 0.5F ? ii : itemI;
      const float r = SariaHud::BubbleWidth(SariaHud::I) * 0.5F * home.Scale;
      if (s.texture.semantic_name == items.semantic_name)
        Require(d.x >= home.X - r && d.x + d.width <= home.X + r && d.y >= home.Y - r && d.y + d.height <= home.Y + r,
                "SL/SR spill out of the bubble's place");
      else
        Require(d.x - home.X >= left - 1e-3F && d.x + d.width - home.X <= right + 1e-3F &&
                    d.y - home.Y >= top - 1e-3F && d.y + d.height - home.Y <= bottom + 1e-3F,
                "SL/SR's ammo reaches further than a circle's count");
    }
  }
}

// The split-screen join toast (oot3d_split_screen_join.h LayoutToast) at
// full screen, 1280x720, clear of every HUD element: SariaUI's (its resolved
// layout and the native quads it places) and Single Screen's (its control
// anchors and the native quads at their routing offsets), the minimap's
// corner included. In 400x240 HUD units on the 16:9 canvas.
struct HudBox {
  const char *Name;
  float Left, Top, Right, Bottom;
};

void TestJoinToastClearOfHud() {
  namespace Join = SplitScreenJoin;
  using namespace SariaHud;
  const Join::Rect window{0.0F, 0.0F, 1280.0F, 720.0F};
  const auto toastBox = [&](float perCharacter) {
    const auto width = [=](std::string_view text, float size) {
      return static_cast<float>(text.size()) * size * perCharacter;
    };
    const auto t = Join::LayoutToast(window, width);
    // Pixels to HUD units (3 pixels a unit, the 400 units centred).
    return HudBox{"toast", t.Box.X / 3.0F - kSariaHudWideMargin, t.Box.Y / 3.0F,
                  (t.Box.X + t.Box.Width) / 3.0F - kSariaHudWideMargin, (t.Box.Y + t.Box.Height) / 3.0F};
  };
  const auto circle = [](const char *name, float x, float y, float diameter) {
    const float r = diameter * 0.5F;
    return HudBox{name, x - r, y - r, x + r, y + r};
  };
  // The A button, its "Check" word wider than its circle.
  const auto action = [](const char *name, float x, float y, float scale) {
    return HudBox{name, x - 30.0F * scale, y - 19.0F * scale, x + 30.0F * scale, y + 19.0F * scale};
  };
  std::vector<HudBox> saria, single;

  // SariaUI: the resolved buttons, D-pad and the native quads it places.
  const auto r = Resolve();
  const auto &b = r.Buttons.Buttons[B].Placement;
  saria.push_back(circle("SariaUI B", b.X, b.Y, BubbleWidth(B) * b.Scale));
  const auto &a = r.Hud[AButton];
  saria.push_back(action("SariaUI A", kActionAnchorX + a.X, kActionAnchorY + a.Y, a.Scale));
  const auto pivot = ItemPivot(r.Buttons);
  constexpr std::array<const char *, 4> kItemNames{"SariaUI X", "SariaUI Y", "SariaUI R (I)", "SariaUI L (II)"};
  for (unsigned i = X; i < ButtonCount; ++i) {
    const auto p = ItemPose(r.Buttons, i, pivot);
    saria.push_back(circle(kItemNames[i - X], p.X, p.Y, BubbleWidth(i) * p.Scale));
  }
  const auto &g = r.Dpad.Group;
  saria.push_back({"SariaUI D-pad", kDpadCenterX + g.X - kSariaDpadExtent * g.ScaleX,
                   kDpadCenterY + g.Y - kSariaDpadExtent * g.ScaleY, kDpadCenterX + g.X + kSariaDpadExtent * g.ScaleX,
                   kDpadCenterY + g.Y + kSariaDpadExtent * g.ScaleY});
  auto m = HudMemory();
  auto unstyled = r;
  unstyled.Hud.Style = Style{};
  unstyled.Hud.Style.HdNumbers = false;
  SariaHudRuntime hud(unstyled);
  SariaHudAtlases textures;
  textures.HudAtlas.semantic_name = "hud";
  textures.NumberGlyphs.semantic_name = "digits";
  std::vector<UiPrimitive> output;
  hud.AppendNativeHud(m, textures, false, 1.0F, output);
  const auto *heart = Find(output, UiPrimitiveRole::Heart, 63U);
  const auto *cap = Find(output, UiPrimitiveRole::MagicFrame, 59U);
  const auto *rupee = Find(output, UiPrimitiveRole::RupeeIcon, 26U);
  const auto *ones = Find(output, UiPrimitiveRole::CounterDigit, 0U);
  Require(heart && cap && rupee && ones, "toast: the HUD's hearts, magic and rupees placed");
  // Twenty hearts (two rows of ten), a double magic meter, three digits.
  const auto &l = hud.Layout().Hud;
  const float hs = TopPose(l[Hearts], Hearts).Scale, pitch = (10.0F + l.HeartSpacing) * hs;
  const auto &hd = heart->destination, &cd = cap->destination, &rd = rupee->destination, &od = ones->destination;
  saria.push_back({"SariaUI hearts", hd.x - hs, hd.y - hs, hd.x + 9.0F * pitch + 14.0F * hs, hd.y + 24.0F * hs});
  saria.push_back({"SariaUI magic", cd.x, cd.y, cd.x + 128.0F * l[Magic].Scale, cd.y + 16.0F * l[Magic].Scale});
  saria.push_back({"SariaUI rupees", rd.x, std::min(rd.y, od.y), od.x + od.width * 2.0F,
                   std::max(rd.y + rd.height, od.y + od.height)});
  saria.push_back({"SariaUI minimap", std::min(l[Minimap].X, l.OutsideMinimap.X), 120.0F, 400.0F + kSariaHudWideMargin,
                   240.0F});

  // Single Screen: its control anchors (before its HUD scale, the larger),
  // the native A (either screen edge) and the native quads at their routing
  // offsets (hearts (12,10), magic (12,36), rupees (12,212)).
  const auto anchors = BuildSariaHudControlAnchors(r, 0.75F);
  constexpr std::array<const char *, SariaHudControlCount> kAnchorNames{
      "Single Screen X", "Single Screen Y", "Single Screen R (I)", "Single Screen L (II)", "Single Screen B",
      "Single Screen D-pad", "Single Screen D-pad up", "Single Screen D-pad down", "Single Screen D-pad left",
      "Single Screen D-pad right"};
  for (unsigned i = 0; i < SariaHudControlCount; ++i)
    single.push_back(circle(kAnchorNames[i], anchors[i].SourceX, anchors[i].SourceY, anchors[i].SourceSize));
  single.push_back(action("Single Screen A", kActionAnchorX, kActionAnchorY, 1.0F));
  single.push_back(action("Single Screen A (top)", kActionAnchorX, 240.0F - kActionAnchorY, 1.0F));
  const auto native = [](Element e, float x, float y) {
    const auto p = TopPose(Pose{}, e);
    return std::array<float, 2>{x + p.X, y + p.Y};
  };
  const auto h = native(Hearts, 82.0F, 2.0F), mg = native(Magic, 78.0F, 28.0F), rp = native(Rupees, 2.0F, 111.0F);
  single.push_back({"Single Screen hearts", h[0] - 1.0F, h[1] - 1.0F, h[0] + 104.0F, h[1] + 24.0F});
  single.push_back({"Single Screen magic", mg[0], mg[1], mg[0] + 128.0F, mg[1] + 16.0F});
  single.push_back({"Single Screen rupees", rp[0], rp[1] - 2.0F, rp[0] + 52.0F, rp[1] + 22.0F});
  single.push_back({"Single Screen minimap", AuthoredLayout()[Minimap].X, 120.0F, 400.0F + kSariaHudWideMargin, 240.0F});

  // A typical font's width and one wide enough to be held to kToastMaxWidth.
  for (const float perCharacter : {0.5F, 3.0F}) {
    const auto toast = toastBox(perCharacter);
    Require(toast.Left > -kSariaHudWideMargin && toast.Right < 400.0F + kSariaHudWideMargin && toast.Top > 120.0F &&
                toast.Bottom < 240.0F,
            "toast: on screen, in the bottom half");
    for (const auto *elements : {&saria, &single})
      for (const auto &e : *elements)
        if (toast.Left < e.Right && e.Left < toast.Right && toast.Top < e.Bottom && e.Top < toast.Bottom) {
          std::fprintf(stderr, "toast (%.1f,%.1f)-(%.1f,%.1f) over %s (%.1f,%.1f)-(%.1f,%.1f)\n", toast.Left,
                       toast.Top, toast.Right, toast.Bottom, e.Name, e.Left, e.Top, e.Right, e.Bottom);
          Require(false, "toast: clear of the HUD");
        }
  }
}

// Rumble (oot3d_saria_rumble.h): cues computed at each event's block start.
void TestRumble() {
  using namespace SariaRumble;
  FakeMemory m;
  for (const auto &site : kSites) m.Words[site.Pc] = site.Word, m.Words[site.Pc + 4U] = site.Following;
  m.Words[0x0036F5D0U] = 0x0054AC24U;
  m.Words[kBombLiteral] = kBombExplodeAction;
  m.Words[kFishHookLiteral] = 0x42F00000U;
  constexpr std::uint32_t link = 0x08100000U;
  m.Words[link] = 0x00020000U; // category byte (+2) = 2: the player
  Runtime rumble;
  oot3d::recomp::a32::GuestState s{};
  s.r[4] = link;
  SariaRumbleEnabled().store(false);
  (void)rumble.Execute(kSites[Bonk].Pc, s, m, true);
  Require(rumble.Requests() == 0U, "rumble off: no request");
  SariaRumbleEnabled().store(true);
  Require(rumble.CodeMatches(m), "rumble: its EUR words");
  (void)rumble.Execute(kSites[Bonk].Pc, s, m, true);
  Require(rumble.Requests() == 1U && rumble.Sample() == 255, "bonk: full strength at once");
  s.r[6] = 150U;
  (void)rumble.Execute(kSites[Land].Pc, s, m, true);
  Require(rumble.Requests() == 1U, "a short fall: no landing cue");
  // The bomb's block stores r7 to +0x1C before the site.
  constexpr std::uint32_t bomb = 0x08200000U;
  m.Words[bomb] = 0x00030010U;
  m.PutFloat(bomb + 0x98U, 500.0F);
  s.r[4] = bomb, s.r[7] = 1U;
  Require(EventCue(m, s, BombExplode) && EventCue(m, s, BombExplode)->Value.Amplitude == 255 - 500 * 255 / 1000,
          "bomb: strength by distance");
  s.r[7] = 2U;
  Require(!EventCue(m, s, BombExplode), "bomb: not the exploding action");
  // The fish hook's s0 from the block start's s20/s28 and the fish length.
  constexpr std::uint32_t play = 0x08300000U, fish = 0x08400000U;
  m.Words[kPlayPointer] = play;
  m.Words[play + 0x104U] = 73U;
  m.Words[fish] = 0xFEU;
  m.PutFloat(fish + 0x204U, 50.0F);
  m.Words[fish + 0x1A8U] = 1U;
  m.Words[kFishingGlobals + 0x14U] = 0U;
  s.r[4] = fish;
  s.vfp[20] = std::bit_cast<std::uint32_t>(1.5F);
  s.vfp[28] = std::bit_cast<std::uint32_t>(0.5F);
  const auto hooked = EventCue(m, s, FishHook);
  Require(hooked && hooked->Override && hooked->Value.Amplitude == 195 && hooked->Value.Hold == 120,
          "fish hooked: 120 + 50 x 1.5");
  // The Shard's sound and icon: skipped (compiled only).
  Require(rumble.Execute(kSites[ShardSound].Pc, s, m, true) == kShardSoundSkipPc &&
              !rumble.Execute(kSites[ShardSound].Pc, s, m, false),
          "shard sound skipped while rumble is on");
  SariaRumbleEnabled().store(false);
  Require(rumble.Sample() == 0, "off: silent");
}

// The HD digit atlases (SariaHudTextureProvider): asked for ahead, made on
// a worker from the first poll that reads their base; a Resolve before it
// is done is held (provisional, the game's art standing in), never waits;
// then the same atlas for any address with the same base pixels.
class FixedTextures final : public oot3d::ui::UiTextureProvider {
public:
  oot3d::ui::UiTexturePixels Pixels;
  bool Resolve(const oot3d::ui::UiTextureIdentity &, oot3d::ui::UiTexturePixels &out, std::string *) const override {
    out = Pixels;
    return true;
  }
};

void TestDigitsMadeAhead() {
  using namespace SariaHudTextures;
  const auto style = SariaHud::Resolve().Hud.Style;
  FixedTextures game;
  game.Pixels.width = 256U, game.Pixels.height = 128U;
  game.Pixels.rgba8.assign(256U * 128U * 4U, 0U);
  for (unsigned d = 0; d < 10U; ++d)
    for (unsigned y = 1; y < 11U; ++y)
      for (unsigned x = 3; x < 9U; ++x) {
        auto *p = game.Pixels.rgba8.data() + ((y * 256U) + d * 12U + x) * 4U;
        p[0] = p[1] = p[2] = p[3] = 255U;
      }
  SariaHudTextureProvider provider(game);
  provider.SetStyle(style);
  const oot3d::ui::UiTextureIdentity glyphs{0x100U, 0x200U, "oot3d/native/pause_shared/number_glyphs"};
  auto digits = glyphs;
  digits.semantic_name = NumberSemantic(NumberVariant::Rupees, glyphs.semantic_name);
  provider.RequestAhead(digits);
  Require(provider.DigitBuilds() == 0U, "digits: started by the poll, not the request");
  provider.PollAhead();
  Require(provider.DigitBuilds() == 1U, "digits: started at the first poll that reads the base");
  const auto made = [&](const oot3d::ui::UiTextureIdentity &identity, oot3d::ui::UiTexturePixels &pixels) {
    for (int wait = 0; wait < 12000; ++wait) {
      Require(provider.Resolve(identity, pixels), "digits: resolved");
      if (!pixels.provisional) return;
      Require(pixels.native_stand_in, "digits: held while being made");
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    Require(false, "digits: never made");
  };
  oot3d::ui::UiTexturePixels pixels, expected;
  made(digits, pixels);
  Require(BuildNumberAtlas(game.Pixels, LookOf(NumberVariant::Rupees, style), style, expected) &&
              pixels.width == expected.width && pixels.height == expected.height &&
              pixels.Data().size() == expected.rgba8.size() &&
              std::memcmp(pixels.Data().data(), expected.rgba8.data(), expected.rgba8.size()) == 0,
          "digits: the atlas BuildNumberAtlas makes");
  // A second file load (the atlas elsewhere, the same pixels): at once.
  auto moved = digits;
  moved.guest_surface_address = 0x300U;
  Require(provider.Resolve(moved, pixels) && !pixels.provisional && provider.DigitBuilds() == 1U,
          "digits: kept for the same base pixels");
  for (int poll = 0; poll < 40; ++poll) provider.PollAhead();
  Require(provider.DigitBuilds() == 1U, "digits: one atlas per request");
  // Other base pixels (a texture pack's image): another atlas.
  game.Pixels.rgba8[(5U * 256U + 200U) * 4U + 3U] = 255U;
  made(digits, pixels);
  Require(provider.DigitBuilds() == 2U, "digits: made again for other base pixels");
}

// english.8: the HUD's first frame after a file load built its styled
// sprites and meter shapes on the game thread. While the HUD fades in they
// are made on workers and held (provisional, the game's art standing in),
// the same pixels as made at once; once it shows they are made at once, and
// one still being made is waited for (never held then).
void TestStyledOnWorkers() {
  using namespace SariaHudTextures;
  const auto style = SariaHud::Resolve().Hud.Style;
  FixedTextures game;
  game.Pixels.width = 512U, game.Pixels.height = 256U;
  game.Pixels.rgba8.assign(512U * 256U * 4U, 0U);
  for (unsigned y = 104; y < 112U; ++y)
    for (unsigned x = 244; x < 252U; ++x) {
      auto *p = game.Pixels.rgba8.data() + (y * 512U + x) * 4U;
      p[0] = 255U, p[3] = 255U;
    }
  const oot3d::ui::UiRect cell{240.0F / 512.0F, 100.0F / 256.0F, 16.0F / 512.0F, 16.0F / 256.0F};
  const float ux = QuantizeUvPerUnit(1.6F / 512.0F), uy = QuantizeUvPerUnit(1.6F / 256.0F);
  const oot3d::ui::UiTextureIdentity heart{0x100U, 0x200U,
                                           SpriteSemantic(SpriteKind::Heart, cell, ux, uy, "oot3d/native/top")};
  const MeterShapeParameters ring{MeterShape::Ring, 40.0F, 3.0F, 2.0F, 1.0F, 0.5F, 41.0F, 4.0F};
  const oot3d::ui::UiTextureIdentity meter{0U, 0U, MeterSemantic(ring)};
  oot3d::ui::UiTexturePixels expectedHeart, expectedMeter, pixels;
  Require(BuildSprite(game.Pixels, SpriteKind::Heart, cell, ux, uy, style, expectedHeart), "styled: heart built");
  BuildMeterShape(ring, expectedMeter);
  const auto same = [](const oot3d::ui::UiTexturePixels &a, const oot3d::ui::UiTexturePixels &b) {
    return !a.provisional && a.width == b.width && a.height == b.height && a.Data().size() == b.Data().size() &&
           std::memcmp(a.Data().data(), b.Data().data(), b.Data().size()) == 0;
  };
  {
    SariaHudTextureProvider provider(game);
    provider.SetStyle(style);
    provider.SetBuildStyledOnWorkers(true);
    for (const auto *identity : {&heart, &meter}) {
      Require(provider.Resolve(*identity, pixels) && pixels.provisional && pixels.native_stand_in,
              "styled: held at its first sight while the HUD fades in");
    }
    Require(provider.StyledBuilds() == 2U, "styled: each started on a worker");
    const auto made = [&](const oot3d::ui::UiTextureIdentity &identity) {
      for (int wait = 0; wait < 12000; ++wait) {
        Require(provider.Resolve(identity, pixels), "styled: resolved");
        if (!pixels.provisional) return;
        Require(pixels.native_stand_in, "styled: held while being made");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      Require(false, "styled: never made");
    };
    made(heart);
    Require(same(pixels, expectedHeart), "styled: the heart BuildSprite makes");
    made(meter);
    Require(same(pixels, expectedMeter), "styled: the ring BuildMeterShape makes");
    Require(provider.StyledBuilds() == 2U, "styled: started once each");
    // Shown: a new one is made at once; one being made is waited for.
    Require(provider.Resolve(heart, pixels) && provider.StyledBuilds() == 3U && pixels.provisional,
            "styled: asked again while fading in, started again");
    provider.SetBuildStyledOnWorkers(false);
    Require(provider.Resolve(heart, pixels) && same(pixels, expectedHeart), "styled: waited for once the HUD shows");
    Require(provider.Resolve(meter, pixels) && same(pixels, expectedMeter) && provider.StyledBuilds() == 3U,
            "styled: made at once once the HUD shows");
  }
}

} // namespace

int main() {
  TestLayout();
  TestNativeHud();
  TestLiveHudWordReads();
  TestKeysGate();
  TestActionGroup();
  TestActionLabel();
  TestModelView();
  TestLoadingIcon();
  TestSplitHalf();
  TestControls();
  TestWideCanvas();
  TestNaviPulse();
  TestCodeDiffers();
  TestFade();
  TestHudEntryTiming();
  TestStyle();
  TestLetters();
  TestHdB();
  TestSlotBarCells();
  TestShiftSides();
  TestDigitsMadeAhead();
  TestStyledOnWorkers();
  TestJoinToastClearOfHud();
  TestRumble();
  std::puts("oot3d_saria_hud_tests: ok");
  return 0;
}
