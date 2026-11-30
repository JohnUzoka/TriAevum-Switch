// Gameplay HUD taps (oot3d_top_screen_hud_touch.h): the controls are read
// from the primitives the real HUD emitters produce at the Switch settings.
#include "oot3d_top_screen_hud_touch.h"

#include "oot3d_native_a32_memory.h"
#include "oot3d_top_screen_dpad_presentation.h"
#include "oot3d_top_screen_mod_profile.h"
#include "three_ds_input.h"
#include "oot3d_ui/ui_pause_atlas_regions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <span>
#include <string>
#include <vector>

namespace {

using namespace Oot3dNativeGame;
using Control = TopScreenHudTouchControl;
using ThreeDsRecomp::Input::Button;
using ThreeDsRecomp::Input::ButtonMask;

constexpr std::uint32_t kWidth = 1280;
constexpr std::uint32_t kHeight = 720;

void Require(bool value, const char *message) {
  if (!value) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}

bool Near(float a, float b) { return std::abs(a - b) < 0.01F; }

// config/topscreen_ui.switch.json before 0.75 became its default: scale 0.9, margins 4/1,
// D-pad icons on (adult: view, ocarina, iron boots, hover boots).
TopScreenUiConfig SwitchConfig() {
  TopScreenUiConfig config;
  config.HudScale = 0.9F;
  config.HudMarginX = 4;
  config.HudMarginY = 1;
  return config;
}

std::vector<oot3d::ui::UiPrimitive> BuildHud(const TopScreenUiConfig &config,
                                             float alpha) {
  oot3d::ui::UiTextureIdentity items;
  oot3d::ui::UiTextureIdentity page;
  items.semantic_name = "native-items";
  page.semantic_name = "native-pause";
  std::vector<oot3d::ui::UiPrimitive> hud;
  AppendTopScreenTouchClusterPresentation(
      BuildTopScreenTouchClusterGeometry(alpha), page, hud);
  TopScreenDpadPresentationState dpad;
  dpad.OwnedEquipment = 0x7777;
  dpad.EquippedEquipment = 0x1122;
  dpad.Ocarina = 8;
  AppendTopScreenDpadPresentation(config, dpad, {}, alpha, items, page, hud);
  ApplyTopScreenHudScale(hud, config);
  ApplyTopScreenGameplayCanvas(hud);
  return hud;
}

float CenterX(const oot3d::ui::UiRect &rect) { return rect.x + rect.width / 2; }
float CenterY(const oot3d::ui::UiRect &rect) { return rect.y + rect.height / 2; }

TopScreenHudTouchTargets Targets(const TopScreenUiConfig &config, float alpha) {
  return ResolveTopScreenHudTouchTargets(BuildHud(config, alpha), kWidth,
                                         kHeight);
}

bool IsClusterCircle(const oot3d::ui::UiPrimitive &primitive) {
  return primitive.owner_address == 0x005C9940U && primitive.layer == 12U &&
         primitive.role == oot3d::ui::UiPrimitiveRole::TouchControl &&
         primitive.source_quad < 5U && primitive.visible &&
         primitive.color.alpha > 0.0F;
}

template <typename T> std::span<const std::uint8_t> Bytes(const T &values) {
  return {reinterpret_cast<const std::uint8_t *>(values.data()),
          values.size() * sizeof(values[0])};
}

// The native item renderer read by AppendTopScreenNativeItemIconCopies, with
// one icon in each lower-screen item slot of payload table 0x005D33C8
// (sources 0-3: Item I, X, Y, Item II, at their slot corners, sized as the
// game's: items I and II fill their 32-unit circles, X's and Y's 22 units,
// TopScreenNativeItemSlotFrame) and source 4 (48 units) in the D-pad lane,
// which the bridge leaves out (render_dpad_icons off).
// itemIAlpha is the native alpha of source 0 (0: the game draws no Item I).
// Each source has its own UVs (u from 0.1 x source); `actionSlot` puts
// source 4 in the action region (5) instead; `shift`: the shift layer;
// `parked`: a source the game parks off screen at (500,300) (none: 5).
std::vector<oot3d::ui::UiPrimitive>
NativeItemIcons(float alpha, float itemIAlpha = 1.0F,
                TopScreenNativeItemOpacity *opacity = nullptr,
                const TopScreenShiftFlip *shift = nullptr,
                bool actionSlot = false, std::uint32_t parked = 5U) {
  NativeA32Memory memory;
  std::string error;
  Require(memory.MapRegion({"hud-item-icons", 0x00500000U, 0x00040000U, true,
                            false, {}},
                           &error),
          "could not map the item renderer fixture");
  constexpr std::uint32_t kPlayState = 0x00522000U;
  constexpr std::uint32_t kRenderer = 0x00523000U;
  constexpr std::uint32_t kPositions = 0x00524000U;
  constexpr std::uint32_t kUvs = 0x00525000U;
  constexpr std::uint32_t kColors = 0x00526000U;
  constexpr std::uint32_t kTranslations = 0x00527000U;
  Require(memory.Write32(0x0050AF34U + 0x14U, kPlayState) &&
              memory.Write32(kPlayState + 0x10CU, kRenderer) &&
              memory.Write32(kRenderer + 0x0CU, kPositions) &&
              memory.Write32(kRenderer + 0x14U, kUvs) &&
              memory.Write32(kRenderer + 0x18U, kColors) &&
              memory.Write32(kRenderer + 0x1CU, kTranslations),
          "could not seed the item renderer");
  const auto quad = [](float size) {
    return std::array<float, 12>{0, 0, 0, size, 0, 0, 0, size, 0, size, size, 0};
  };
  std::array<float, 8> uv{0.0F, 0.8F, 0.1F, 0.8F, 0.0F, 0.6F, 0.1F, 0.6F};
  std::array<float, 16> white{};
  white.fill(1.0F);
  auto itemI = white;
  for (std::size_t vertex = 0; vertex < 4; ++vertex)
    itemI[vertex * 4U + 3U] = itemIAlpha;
  std::array<std::array<float, 2>, 5> slots{
      {{266, 2}, {282, 65}, {264, 107}, {266, 186}, {2, 186}}};
  if (actionSlot) slots[4] = {346, 191};
  if (parked < slots.size()) slots[parked] = {500, 300};
  for (std::uint32_t source = 0; source < slots.size(); ++source) {
    const float u = 0.1F * static_cast<float>(source);
    uv[0] = uv[4] = u;
    uv[2] = uv[6] = u + 0.1F;
    // The regions' scale is 0.6.
    const float size = source < 4U ? TopScreenNativeItemSlotFrame(source).Size / 0.6F : 48.0F;
    Require(memory.WriteBytes(kPositions + source * 0x30U, Bytes(quad(size))) &&
                memory.WriteBytes(kUvs + source * 0x20U, Bytes(uv)) &&
                memory.WriteBytes(kColors + source * 0x40U,
                                  Bytes(source == 0 ? itemI : white)) &&
                memory.WriteBytes(kTranslations + source * 0x08U,
                                  Bytes(slots[source])),
            "could not seed an item icon");
  }
  oot3d::ui::UiTextureIdentity items;
  items.semantic_name = "native-items";
  std::vector<oot3d::ui::UiPrimitive> icons;
  Require(AppendTopScreenNativeItemIconCopies(memory, alpha, items, icons,
                                              &error, false, opacity, shift),
          "the item icons were not copied");
  return icons;
}

void TestCanvasMapping() {
  // Handheld: the 5:3 canvas is fitted at x3 between 40 px side bars.
  const auto handheld =
      MapTopScreenCanvasRectToWindow({0, 0, 400, 240}, kWidth, kHeight);
  Require(Near(handheld.x, 40) && Near(handheld.y, 0) &&
              Near(handheld.width, 1200) && Near(handheld.height, 720),
          "handheld canvas must fill x 40..1240");
  const auto point = MapTopScreenCanvasRectToWindow({100, 60, 10, 20}, kWidth,
                                                    kHeight);
  Require(Near(point.x, 340) && Near(point.y, 180) && Near(point.width, 30) &&
              Near(point.height, 60),
          "canvas units are three handheld pixels");
  const auto docked =
      MapTopScreenCanvasRectToWindow({0, 0, 400, 240}, 1920, 1080);
  Require(Near(docked.x, 60) && Near(docked.width, 1800),
          "1080p canvas must fill x 60..1860");
  const auto none = MapTopScreenCanvasRectToWindow({0, 0, 400, 240}, 0, 0);
  Require(none.width == 0 && none.height == 0, "no window maps to nothing");
}

void TestButtonsUnderTheirCircles() {
  const auto hud = BuildHud(SwitchConfig(), 1.0F);
  const auto targets = ResolveTopScreenHudTouchTargets(hud, kWidth, kHeight);
  constexpr std::array<Control, 5> kOrder{Control::X, Control::Y,
                                          Control::ItemI, Control::ItemII,
                                          Control::B};
  for (std::size_t index = 0; index < kOrder.size(); ++index) {
    Require(targets.ButtonVisible[index], "every cluster circle is a target");
    const auto &rect = targets.Buttons[index];
    Require(HitTestTopScreenHudTouch(targets, CenterX(rect), CenterY(rect)) ==
                kOrder[index],
            "a circle's centre hits its control");
    // Just outside the drawn edge, toward the screen edge, still counts.
    Require(HitTestTopScreenHudTouch(targets, CenterX(rect),
                                     rect.y + rect.height + 4) != Control::None,
            "a near miss below a circle still hits a control");
  }
  // X: canvas centre (358,20) scaled 0.9 about (400,0), margins -4/+1.
  const auto &x = targets.Buttons[0];
  Require(Near(CenterX(x), 40 + 3 * 358.2F) && Near(CenterY(x), 3 * 19.0F),
          "X sits where the renderer draws it");
  Require(Near(x.width, 3 * 28.8F), "X is 86 pixels wide at 0.9");
  Require(HitTestTopScreenHudTouch(targets, 640, 360) == Control::None,
          "the middle of the screen is no control");
  Require(HitTestTopScreenHudTouch(targets, 20, 700) == Control::None,
          "the side bar is no control");
  Require(TopScreenHudTouchButtons(Control::X) == ButtonMask(Button::X) &&
              TopScreenHudTouchButtons(Control::Y) == ButtonMask(Button::Y) &&
              TopScreenHudTouchButtons(Control::ItemI) ==
                  ButtonMask(Button::Zr) &&
              TopScreenHudTouchButtons(Control::ItemII) ==
                  ButtonMask(Button::Zl) &&
              TopScreenHudTouchButtons(Control::B) == ButtonMask(Button::B) &&
              TopScreenHudTouchButtons(Control::None) == 0U,
          "controls press their physical buttons");
}

void TestDpadIcons() {
  const auto config = SwitchConfig();
  const auto hud = BuildHud(config, 1.0F);
  const auto targets = ResolveTopScreenHudTouchTargets(hud, kWidth, kHeight);
  Require(targets.DpadVisible, "the D-pad cross is a target");
  std::size_t icons = 0;
  for (const auto &primitive : hud) {
    if (primitive.owner_address != 0x005D4A8CU || primitive.layer != 13U)
      continue;
    // Icon slots: 0..3 by direction; View uses 38.. in direction order.
    const auto rect =
        MapTopScreenCanvasRectToWindow(primitive.destination, kWidth, kHeight);
    const auto hit = HitTestTopScreenHudTouch(targets, CenterX(rect),
                                              CenterY(rect));
    const auto direction = primitive.source_quad >= 38U
                               ? 0U // View is the first adult lane: Up
                               : primitive.source_quad;
    constexpr std::array<Control, 4> kDirections{
        Control::DpadUp, Control::DpadDown, Control::DpadLeft,
        Control::DpadRight};
    Require(hit == kDirections[direction],
            "an action icon presses its D-pad direction");
    ++icons;
  }
  Require(icons == 4, "adult defaults draw view, ocarina and both boots");
  Require(HitTestTopScreenHudTouch(targets, targets.DpadCenterX,
                                   targets.DpadCenterY) == Control::None,
          "the cross centre picks no direction");
  Require(TopScreenHudTouchButtons(Control::DpadDown) ==
              ButtonMask(Button::DpadDown),
          "the ocarina lane is D-pad down");

  // With render_dpad_icons off the bridge gives the cross alpha 0, so the
  // emitter drops it: no D-pad zone, even where an eye is still drawn.
  auto noCross = hud;
  std::erase_if(noCross, [](const oot3d::ui::UiPrimitive &primitive) {
    return primitive.owner_address == 0x005C9940U && primitive.layer == 12U &&
           primitive.source_quad == 5U;
  });
  const auto noDpad = ResolveTopScreenHudTouchTargets(noCross, kWidth, kHeight);
  Require(!noDpad.DpadVisible &&
              HitTestTopScreenHudTouch(noDpad, targets.DpadCenterX,
                                       targets.DpadCenterY +
                                           targets.DpadDeadZone * 3) ==
                  Control::None,
          "no cross, no D-pad taps");
}

void TestHiddenControls() {
  const auto normalTargets = Targets(SwitchConfig(), 1.0F);
  const auto &itemI = normalTargets.Buttons[2];
  Require(normalTargets.ButtonVisible[2] && normalTargets.ButtonVisible[3],
          "Item I/II circles take taps");

  const auto faded = Targets(SwitchConfig(), 0.25F);
  for (std::size_t index = 0; index < 4; ++index)
    Require(!faded.ButtonVisible[index], "a faded HUD takes no taps");
  Require(!faded.DpadVisible, "a faded D-pad takes no taps");

  const auto empty = ResolveTopScreenHudTouchTargets({}, kWidth, kHeight);
  Require(HitTestTopScreenHudTouch(empty, CenterX(itemI), CenterY(itemI)) ==
              Control::None,
          "no HUD, no controls");
}

// Every item icon drawn sits in exactly one circle.
void TestEveryItemIconHasACircle() {
  {
    const auto config = SwitchConfig();
    oot3d::ui::UiTextureIdentity page;
    page.semantic_name = "native-pause";
    std::vector<oot3d::ui::UiPrimitive> hud;
    const auto icons = NativeItemIcons(1.0F);
    AppendTopScreenTouchClusterPresentation(
        BuildTopScreenTouchClusterGeometry(1.0F), page, hud);
    hud.insert(hud.end(), icons.begin(), icons.end());
    ApplyTopScreenHudScale(hud, config);
    ApplyTopScreenGameplayCanvas(hud);
    std::array<bool, 4> drawn{};
    for (const auto &icon : hud) {
      if (icon.role != oot3d::ui::UiPrimitiveRole::ActionButton ||
          icon.layer != 13U || !icon.visible)
        continue;
      Require(icon.source_quad < 4U, "only the four face-button items");
      drawn[icon.source_quad] = true;
      const float x = CenterX(icon.destination);
      const float y = CenterY(icon.destination);
      std::size_t circles = 0;
      for (const auto &circle : hud) {
        const auto &rect = circle.destination;
        if (!IsClusterCircle(circle) || x < rect.x || y < rect.y ||
            x >= rect.x + rect.width || y >= rect.y + rect.height)
          continue;
        ++circles;
        // The renderer stable-sorts by layer: circle first, icon over it.
        Require(circle.layer < icon.layer && &circle < &icon,
                "the item icon is drawn above its circle");
      }
      Require(circles == 1, "an item icon sits in exactly one circle");
    }
    Require(drawn == (std::array<bool, 4>{true, true, true, true}),
            "the HUD draws the four face-button items");
  }
}

// The button labels draw over the item icons, as on the mod's screenshots
// (ZR over the slingshot/bow, X and Y over their items): the bridge appends
// the labels before the icons and the renderer stable-sorts by layer, so the
// labels need a higher layer. Before, both were layer 13 and a texture pack's
// larger icon (Henriko's bomb) covered the R of ZR.
void TestLabelsOverItemIcons() {
  {
    oot3d::ui::UiTextureIdentity atlas;
    atlas.semantic_name = "custom-ui01";
    std::vector<oot3d::ui::UiPrimitive> hud;
    AppendTopScreenAuxiliaryTouchPresentation(
        BuildTopScreenAuxiliaryTouchGeometry({}, 1.0F), atlas, hud);
    AppendTopScreenTouchLabelsPresentation(
        BuildTopScreenTouchLabelsGeometry(1.0F), atlas, hud);
    const std::size_t labels = hud.size();
    Require(labels >= 2U, "the HUD has button labels");
    const auto icons = NativeItemIcons(1.0F);
    hud.insert(hud.end(), icons.begin(), icons.end());
    for (std::size_t index = 0; index < hud.size(); ++index)
      hud[index].source_quad += index < labels ? 0x1000U : 0x2000U; // tag
    std::stable_sort(hud.begin(), hud.end(), [](const auto &a, const auto &b) {
      return a.layer < b.layer;
    });
    std::size_t overlaps = 0;
    for (std::size_t l = 0; l < hud.size(); ++l) {
      if ((hud[l].source_quad & 0x1000U) == 0U || !hud[l].visible)
        continue;
      for (std::size_t i = 0; i < hud.size(); ++i) {
        const auto &icon = hud[i];
        if ((icon.source_quad & 0x2000U) == 0U || !icon.visible ||
            icon.role != oot3d::ui::UiPrimitiveRole::ActionButton)
          continue;
        const auto &a = hud[l].destination;
        const auto &b = icon.destination;
        if (a.x >= b.x + b.width || b.x >= a.x + a.width ||
            a.y >= b.y + b.height || b.y >= a.y + a.height)
          continue;
        ++overlaps;
        Require(l > i, "a button label is drawn over the item icon it touches");
      }
    }
    Require(overlaps != 0U, "the labels overlap their item icons (layout)");
  }
}

TopScreenTouchContact At(std::uint32_t id, float windowX, float windowY,
                         bool end = false) {
  return {id, windowX / kWidth, windowY / kHeight, end};
}

void TestTracker() {
  const auto hud = BuildHud(SwitchConfig(), 1.0F);
  const auto targets = ResolveTopScreenHudTouchTargets(hud, kWidth, kHeight);
  const TopScreenTouchPollContext gameplay{false, false, &targets, kWidth,
                                           kHeight};
  const auto &x = targets.Buttons[0];
  const auto &itemI = targets.Buttons[2];
  const float downX = targets.DpadCenterX;
  const float downY = targets.DpadCenterY + targets.DpadDeadZone * 3;

  // A tap that lands and lifts between two polls is still delivered, for
  // at least two consuming polls.
  TopScreenTouchTracker tracker;
  const std::array tap{At(0, CenterX(x), CenterY(x))};
  tracker.ObserveSample(tap);
  tracker.ObserveSample({});
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, false).HudButtons ==
              ButtonMask(Button::X),
          "a quick tap holds X");
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons ==
              ButtonMask(Button::X),
          "a quick tap reaches the first refresh");
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons ==
              ButtonMask(Button::X),
          "a quick tap lasts two refreshes");
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons == 0U,
          "a delivered tap is released");

  // Two fingers hit-test independently; each holds until it lifts.
  tracker.Reset();
  const std::array both{At(3, CenterX(itemI), CenterY(itemI)),
                        At(4, downX, downY)};
  tracker.ObserveSample(both);
  for (int poll = 0; poll < 4; ++poll)
    Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons ==
                (ButtonMask(Button::Zr) | ButtonMask(Button::DpadDown)),
            "held fingers keep Item I and D-pad down");
  const std::array onlyDown{At(4, downX, downY)};
  tracker.ObserveSample(onlyDown);
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons ==
              ButtonMask(Button::DpadDown),
          "lifting Item I releases ZR only");
  const std::array endDown{At(4, downX, downY, true)};
  tracker.ObserveSample(endDown);
  tracker.ObserveSample(endDown);
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons == 0U,
          "an ended contact is released and not reborn");

  // A finger keeps the owner it landed with.
  tracker.Reset();
  const std::array empty{At(5, 640, 360)};
  tracker.ObserveSample(empty);
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons == 0U,
          "a touch on empty screen does nothing");
  const std::array slid{At(5, CenterX(x), CenterY(x))};
  tracker.ObserveSample(slid);
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons == 0U,
          "sliding onto a control does not press it");
  tracker.ObserveSample({});
  (void)ResolveTopScreenTouchPoll(tracker, gameplay, true);

  // Pages keep the single pointer of before.
  const TopScreenTouchPollContext page{true, false, &targets, kWidth, kHeight};
  tracker.Reset();
  const std::array first{At(6, 640, 360)};
  tracker.ObserveSample(first);
  auto result = ResolveTopScreenTouchPoll(tracker, page, true);
  Require(result.PagePressed && Near(result.PageX, 0.5F) &&
              Near(result.PageY, 0.5F) && result.HudButtons == 0U,
          "the first finger is the page pointer");
  const std::array second{At(6, 640, 360), At(7, CenterX(x), CenterY(x))};
  tracker.ObserveSample(second);
  result = ResolveTopScreenTouchPoll(tracker, page, true);
  Require(result.PagePressed && Near(result.PageX, 0.5F) &&
              result.HudButtons == 0U,
          "a second finger does not move the pointer");
  // A quick page tap spans the game's two-refresh update interval.
  tracker.Reset();
  tracker.ObserveSample(first);
  tracker.ObserveSample({});
  Require(ResolveTopScreenTouchPoll(tracker, page, false).PagePressed,
          "a page tap waits for a refresh");
  Require(ResolveTopScreenTouchPoll(tracker, page, true).PagePressed,
          "a page tap reaches the first refresh");
  Require(ResolveTopScreenTouchPoll(tracker, page, true).PagePressed,
          "a page tap reaches the second refresh");
  Require(!ResolveTopScreenTouchPoll(tracker, page, true).PagePressed,
          "a page tap is released after two refreshes");

  // A page-owned finger never becomes a HUD press when the page closes, and
  // a HUD press stops while a page is open.
  tracker.Reset();
  tracker.ObserveSample(slid);
  Require(ResolveTopScreenTouchPoll(tracker, page, true).PagePressed,
          "a finger landing on a page belongs to it");
  result = ResolveTopScreenTouchPoll(tracker, gameplay, true);
  Require(!result.PagePressed && result.HudButtons == 0U,
          "a page finger does nothing in gameplay");
  tracker.Reset();
  const std::array hold{At(8, CenterX(itemI), CenterY(itemI))};
  tracker.ObserveSample(hold);
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons ==
              ButtonMask(Button::Zr),
          "Item I held");
  result = ResolveTopScreenTouchPoll(tracker, page, true);
  Require(!result.PagePressed && result.HudButtons == 0U,
          "a HUD finger does nothing on a page");

  // Host UI owns every finger that lands while it is open.
  const TopScreenTouchPollContext hostUi{false, true, &targets, kWidth,
                                         kHeight};
  tracker.Reset();
  tracker.ObserveSample(slid);
  Require(ResolveTopScreenTouchPoll(tracker, hostUi, true).HudButtons == 0U,
          "host UI blocks HUD taps");
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons == 0U,
          "a finger that landed on host UI stays ignored");

  // A finger id reused by a new touch right after a tap is a new finger.
  tracker.Reset();
  tracker.ObserveSample(tap);
  tracker.ObserveSample({});
  const std::array again{At(0, CenterX(itemI), CenterY(itemI))};
  tracker.ObserveSample(again);
  Require(ResolveTopScreenTouchPoll(tracker, gameplay, true).HudButtons ==
              (ButtonMask(Button::X) | ButtonMask(Button::Zr)),
          "a reused finger id starts a new touch");
}

void TestAimOwnership() {
  const auto hud = BuildHud(SwitchConfig(), 1.0F);
  const auto targets = ResolveTopScreenHudTouchTargets(hud, kWidth, kHeight);
  const TopScreenTouchPollContext aim{false, false, &targets, kWidth, kHeight,
                                      true};
  const auto &x = targets.Buttons[0];
  const auto &itemI = targets.Buttons[2];
  TopScreenTouchTracker tracker;

  // A finger landing on empty screen aims; its motion is reported in panel
  // pixels on consuming polls only, accumulated across the others.
  const std::array land{At(1, 640, 360)};
  tracker.ObserveSample(land);
  auto result = ResolveTopScreenTouchPoll(tracker, aim, true);
  Require(result.AimDeltaX == 0 && result.AimDeltaY == 0 &&
              result.HudButtons == 0U,
          "landing does not move the aim");
  const std::array moved{At(1, 700, 340)};
  tracker.ObserveSample(moved);
  result = ResolveTopScreenTouchPoll(tracker, aim, false);
  Require(result.AimDeltaX == 0 && result.AimDeltaY == 0,
          "motion waits for a consuming poll");
  const std::array further{At(1, 740, 350)};
  tracker.ObserveSample(further);
  result = ResolveTopScreenTouchPoll(tracker, aim, true);
  Require(Near(result.AimDeltaX, 100) && Near(result.AimDeltaY, -10),
          "the drag since the last consuming poll is delivered once");
  Require(Near(ResolveTopScreenTouchPoll(tracker, aim, true).AimDeltaX, 0),
          "a still finger does not aim");

  // The aim finger never presses a control it slides over; a second finger
  // on a control still taps, one on empty screen does not aim.
  const std::array overX{At(1, CenterX(x), CenterY(x)),
                         At(2, CenterX(itemI), CenterY(itemI)),
                         At(3, 640, 600)};
  tracker.ObserveSample(overX);
  result = ResolveTopScreenTouchPoll(tracker, aim, true);
  Require(result.HudButtons == ButtonMask(Button::Zr),
          "a sliding aim finger presses nothing; a second finger taps");
  Require(Near(result.AimDeltaX, CenterX(x) - 740) &&
              Near(result.AimDeltaY, CenterY(x) - 350),
          "only the first aim finger moves the aim");

  // A lifted aim finger delivers its last motion, then a new finger aims.
  const std::array lastMove{At(1, CenterX(x) + 20, CenterY(x))};
  tracker.ObserveSample(lastMove);
  tracker.ObserveSample({});
  result = ResolveTopScreenTouchPoll(tracker, aim, false);
  Require(result.AimDeltaX == 0, "the last motion waits for a refresh");
  result = ResolveTopScreenTouchPoll(tracker, aim, true);
  // (Item I, lifted in the same sample, still owes its second refresh.)
  Require(Near(result.AimDeltaX, 20) &&
              result.HudButtons == ButtonMask(Button::Zr),
          "a lifted aim finger delivers its last motion");
  const std::array next{At(4, 300, 300)};
  tracker.ObserveSample(next);
  (void)ResolveTopScreenTouchPoll(tracker, aim, true);
  const std::array nextMoved{At(4, 290, 330)};
  tracker.ObserveSample(nextMoved);
  result = ResolveTopScreenTouchPoll(tracker, aim, true);
  Require(Near(result.AimDeltaX, -10) && Near(result.AimDeltaY, 30),
          "the next finger on empty screen aims");

  // A HUD finger never aims.
  tracker.Reset();
  const std::array tapX{At(5, CenterX(x), CenterY(x))};
  tracker.ObserveSample(tapX);
  (void)ResolveTopScreenTouchPoll(tracker, aim, true);
  const std::array dragX{At(5, CenterX(x) - 200, CenterY(x) + 100)};
  tracker.ObserveSample(dragX);
  result = ResolveTopScreenTouchPoll(tracker, aim, true);
  Require(result.AimDeltaX == 0 && result.AimDeltaY == 0 &&
              result.HudButtons == ButtonMask(Button::X),
          "a finger that landed on X keeps pressing X and never aims");

  // Drag aim off, pages and host UI: no aim finger.
  for (const auto &context :
       {TopScreenTouchPollContext{false, false, &targets, kWidth, kHeight,
                                  false},
        TopScreenTouchPollContext{true, false, &targets, kWidth, kHeight,
                                  true},
        TopScreenTouchPollContext{false, true, &targets, kWidth, kHeight,
                                  true}}) {
    tracker.Reset();
    tracker.ObserveSample(land);
    (void)ResolveTopScreenTouchPoll(tracker, context, true);
    tracker.ObserveSample(further);
    result = ResolveTopScreenTouchPoll(tracker, context, true);
    Require(result.AimDeltaX == 0 && result.AimDeltaY == 0,
            "no aim without drag aim, or under a page or host UI");
    // The finger keeps its owner after the page or host UI closes.
    tracker.ObserveSample(land);
    result = ResolveTopScreenTouchPoll(tracker, aim, true);
    Require(result.AimDeltaX == 0 && result.AimDeltaY == 0,
            "a finger that landed elsewhere never starts aiming");
  }

  // An aim finger under a page that opens mid-drag: the motion made under
  // the page is dropped, not replayed when it closes.
  const TopScreenTouchPollContext page{true, false, &targets, kWidth, kHeight,
                                       true};
  tracker.Reset();
  tracker.ObserveSample(land);
  (void)ResolveTopScreenTouchPoll(tracker, aim, true);
  tracker.ObserveSample(further);
  Require(ResolveTopScreenTouchPoll(tracker, page, true).AimDeltaX == 0,
          "a page owns the screen");
  Require(ResolveTopScreenTouchPoll(tracker, aim, true).AimDeltaX == 0,
          "motion under a page is not replayed");
}

void TestAimRates() {
  using namespace ThreeDsRecomp::Input;
  MappingConfig config;
  Require(config.TouchMotionDegreesPerPixel == 0.14F,
          "default touch sensitivity");
  // Integrated over the sample period, half the 1280-pixel screen turns
  // about 90 degrees.
  constexpr double kSeconds = 1.0 / 30.0;
  auto rates = ResolveTouchAimRates(config, 640.0F, 0.0F, kSeconds);
  Require(std::abs(rates.YawDegreesPerSecond * kSeconds + 89.6) < 0.01 &&
              rates.PitchDegreesPerSecond == 0.0F,
          "a half-screen drag right turns 89.6 degrees right");
  rates = ResolveTouchAimRates(config, 0.0F, 100.0F, kSeconds);
  Require(std::abs(rates.PitchDegreesPerSecond * kSeconds - 14.0) < 0.01,
          "a drag down looks down like the mouse");
  config.TouchMotionDegreesPerPixel = 0.28F;
  rates = ResolveTouchAimRates(config, 640.0F, 100.0F, kSeconds);
  Require(std::abs(rates.YawDegreesPerSecond * kSeconds + 179.2) < 0.02 &&
              std::abs(rates.PitchDegreesPerSecond * kSeconds - 28.0) < 0.01,
          "sensitivity scales the turn");
  config.NativeMotionInvertX = true;
  config.NativeMotionInvertY = true;
  rates = ResolveTouchAimRates(config, 640.0F, 100.0F, kSeconds);
  Require(rates.YawDegreesPerSecond > 0.0F &&
              rates.PitchDegreesPerSecond < 0.0F,
          "aim inversion applies to touch");
  rates = ResolveTouchAimRates(config, std::nanf(""), 1.0F, kSeconds);
  Require(rates.YawDegreesPerSecond == 0.0F &&
              rates.PitchDegreesPerSecond == 0.0F,
          "a broken sample does not aim");
}

void TestAimThroughMotionSources() {
  using namespace ThreeDsRecomp::Input;
  const DigitalState digital;
  MappingConfig config;
  config.NativeMotionSource = MotionSource::Automatic;
  config.MouseMotionDegreesPerPixel = config.TouchMotionDegreesPerPixel;
  PhysicalInputState physical;
  physical.SamplePeriodSeconds = 1.0 / 30.0;

  // Without a sensor, a touch drag aims exactly like the same mouse motion.
  auto touch = physical;
  touch.TouchAimDeltaX = 50.0F;
  touch.TouchAimDeltaY = -20.0F;
  auto mouse = physical;
  mouse.MouseDeltaX = 50;
  mouse.MouseDeltaY = -20;
  VirtualMotionState touchState;
  VirtualMotionState mouseState;
  const auto byTouch =
      ResolveInput(config, touch, digital, {}, nullptr, true, &touchState);
  const auto byMouse =
      ResolveInput(config, mouse, digital, {}, nullptr, true, &mouseState);
  for (std::size_t axis = 0; axis < 3; ++axis)
    Require(std::abs(byTouch.Hid.GyroscopeDegreesPerSecond[axis] -
                     byMouse.Hid.GyroscopeDegreesPerSecond[axis]) < 0.01F,
            "touch aims like the mouse at equal sensitivity");
  Require(std::abs(byTouch.Hid.GyroscopeDegreesPerSecond[1] + 210.0F) < 0.1F,
          "50 px right at 0.14 deg/px over 1/30 s is -210 deg/s of yaw");
  Require(byTouch.CStick.X == 0 && byTouch.CStick.Y == 0,
          "touch aim never moves the camera stick");

  // With the gyro owning the aim, touch adds to it and does not take over.
  auto gyro = physical;
  gyro.ControllerMotion.GyroscopeValid = true;
  gyro.ControllerMotion.AccelerometerValid = true;
  gyro.ControllerMotion.GyroscopeDegreesPerSecond = {0.0F, 30.0F, 0.0F};
  gyro.ControllerPressed = 1U;
  VirtualMotionState gyroState;
  const auto gyroOnly =
      ResolveInput(config, gyro, digital, {}, nullptr, false, &gyroState);
  auto gyroTouch = gyro;
  gyroTouch.TouchAimDeltaX = 50.0F;
  const auto combined =
      ResolveInput(config, gyroTouch, digital, {}, nullptr, true, &gyroState);
  Require(std::abs(combined.Hid.GyroscopeDegreesPerSecond[1] -
                   (gyroOnly.Hid.GyroscopeDegreesPerSecond[1] - 210.0F)) < 0.1F,
          "touch adds its yaw to the gyro");
  Require(gyroState.AutomaticOwner == VirtualMotionState::Owner::Controller,
          "a touch drag leaves the controller (gyro) as owner");

  // A physical-sensor-only source ignores touch.
  config.NativeMotionSource = MotionSource::ControllerGyroscope;
  const auto sensor = ResolveInput(config, gyro, digital);
  const auto sensorTouch = ResolveInput(config, gyroTouch, digital);
  Require(sensor.Hid.GyroscopeDegreesPerSecond ==
              sensorTouch.Hid.GyroscopeDegreesPerSecond,
          "controller_gyroscope ignores touch");
  // A virtual source adds it.
  config.NativeMotionSource = MotionSource::RightStick;
  const auto stick = ResolveInput(config, gyroTouch, digital);
  Require(std::abs(stick.Hid.GyroscopeDegreesPerSecond[1] + 210.0F) < 0.1F,
          "right_stick adds touch");
}

void TestMenuOwnership() {
  const auto hud = BuildHud(SwitchConfig(), 1.0F);
  const auto targets = ResolveTopScreenHudTouchTargets(hud, kWidth, kHeight);
  const TopScreenTouchPollContext gameplay{false, false, &targets, kWidth,
                                           kHeight, true};
  const TopScreenTouchPollContext menu{false, true, &targets, kWidth, kHeight,
                                       true};
  const auto &x = targets.Buttons[0];
  TopScreenTouchTracker tracker;

  // A finger that lands while the menu is open is the menu's: it is the
  // pointer, even over a HUD control, and never presses or aims.
  const std::array onX{At(1, CenterX(x), CenterY(x))};
  tracker.ObserveSample(onX);
  auto result = ResolveTopScreenTouchPoll(tracker, menu, false);
  Require(result.MenuPressed && Near(result.MenuX, CenterX(x) / kWidth) &&
              result.HudButtons == 0U && result.AimDeltaX == 0,
          "a finger landing on the open menu is its pointer");
  // Still the menu's after it closes: no HUD press, no aim.
  const std::array dragged{At(1, CenterX(x) - 300, CenterY(x) + 100)};
  tracker.ObserveSample(dragged);
  result = ResolveTopScreenTouchPoll(tracker, gameplay, true);
  Require(!result.MenuPressed && result.HudButtons == 0U &&
              result.AimDeltaX == 0 && result.AimDeltaY == 0,
          "a menu finger never reaches the game");

  // One menu pointer; a quick tap reaches the menu once even when no guest
  // refresh consumes input (the game may be stopped behind the menu).
  tracker.Reset();
  const std::array two{At(2, 100, 100), At(3, 900, 500)};
  tracker.ObserveSample(two);
  result = ResolveTopScreenTouchPoll(tracker, menu, false);
  Require(result.MenuPressed && Near(result.MenuX, 100.0F / kWidth),
          "the first finger is the menu pointer");
  tracker.Reset();
  const std::array tap{At(4, 640, 360)};
  tracker.ObserveSample(tap);
  tracker.ObserveSample({});
  Require(ResolveTopScreenTouchPoll(tracker, menu, false).MenuPressed,
          "a quick tap reaches the menu");
  Require(!ResolveTopScreenTouchPoll(tracker, menu, false).MenuPressed,
          "a quick tap is released without a guest refresh");

  // A finger that landed before the menu opened stays out of it.
  tracker.Reset();
  tracker.ObserveSample(tap);
  (void)ResolveTopScreenTouchPoll(tracker, gameplay, true);
  Require(!ResolveTopScreenTouchPoll(tracker, menu, true).MenuPressed,
          "a gameplay finger is not the menu pointer");
}

bool SameRect(const oot3d::ui::UiRect &a, const oot3d::ui::UiRect &b) {
  return Near(a.x, b.x) && Near(a.y, b.y) && Near(a.width, b.width) && Near(a.height, b.height);
}

// A sideways Joy-Con's shift layer (L3 held) turns the face buttons'
// contents: Y to item I, X to item II, A to the Ocarina, B to View.
void TestShiftLayerFaces() {
  TopScreenShiftFlip flip;
  flip.Advance(true, TopScreenShiftFlip::kTurnSeconds * 0.5F);
  Require(flip.Swapped() && Near(flip.Width(), 0.0F) && Near(flip.NativeWidth(), 0.0F),
          "half a turn: the contents are edge-on");
  flip.Advance(true, 1.0F);
  Require(flip.Progress == 1.0F && Near(flip.Width(), 1.0F), "held: the shifted contents");
  flip.Advance(false, TopScreenShiftFlip::kTurnSeconds * 0.25F);
  Require(flip.Swapped() && Near(flip.Width(), 0.5F), "released: turning back");
  flip.Advance(false, -1.0F);
  Require(Near(flip.Progress, 0.75F), "time never runs backwards");

  // Item icons: X and Y narrow, then show item II's and item I's icons.
  const auto plain = NativeItemIcons(1.0F);
  Require(plain.size() == 4U, "four face-button icons");
  TopScreenShiftFlip quarter{0.25F};
  const auto turning = NativeItemIcons(1.0F, 1.0F, nullptr, &quarter);
  Require(turning.size() == 4U && SameRect(turning[0].destination, plain[0].destination) &&
              SameRect(turning[3].destination, plain[3].destination),
          "items I and II never turn");
  for (const std::size_t lane : {1U, 2U}) {
    const auto &a = turning[lane].destination, &b = plain[lane].destination;
    Require(Near(a.width, b.width * 0.5F) && Near(CenterX(a), CenterX(b)) && Near(a.y, b.y) &&
                Near(turning[lane].uv.x, plain[lane].uv.x),
            "X and Y turn about their centres");
  }
  TopScreenShiftFlip held{1.0F};
  const auto shifted = NativeItemIcons(1.0F, 1.0F, nullptr, &held);
  Require(shifted.size() == 4U && SameRect(shifted[1].destination, plain[1].destination) &&
              Near(shifted[1].uv.x, plain[3].uv.x) && shifted[1].source_quad == 3U &&
              SameRect(shifted[2].destination, plain[2].destination) &&
              Near(shifted[2].uv.x, plain[0].uv.x) && shifted[2].source_quad == 0U &&
              Near(shifted[0].uv.x, plain[0].uv.x) && Near(shifted[3].uv.x, plain[3].uv.x),
          "held: X shows item II's icon and Y item I's, where theirs were");
  // Exactly a native item's frame in its circle (int3 h-02-L3: the bomb in Y
  // and the jar in X kept item I's and II's larger frames, off centre),
  // not the source's.
  Require(!Near(plain[2].destination.width, plain[0].destination.width) &&
              Near(shifted[2].destination.width, TopScreenNativeItemSlotFrame(2U).Size) &&
              Near(CenterX(shifted[2].destination), 334.0F) && Near(CenterY(shifted[2].destination), 44.0F) &&
              Near(CenterX(shifted[1].destination), 358.0F) && Near(CenterY(shifted[1].destination), 20.0F) &&
              Near(shifted[2].color.alpha, plain[0].color.alpha),
          "held: item I's icon in Y must take a native Y item's size, place and its own opacity");
  // No native Y quad (parked off screen): Y's frame from its region.
  const auto noY = NativeItemIcons(1.0F, 1.0F, nullptr, &held, false, 2U);
  Require(noY.size() == 5U && SameRect(noY.back().destination, plain[2].destination) &&
              Near(noY.back().uv.x, plain[0].uv.x),
          "held without a native Y icon: item I's icon in Y's native frame");
  // No item I: Y's lane is empty while shifted.
  const auto noItemI = NativeItemIcons(1.0F, 0.0F, nullptr, &held);
  Require(!noItemI[2].visible || noItemI[2].color.alpha == 0.0F, "an empty item I leaves Y empty");
  // The action icon (B's item) goes for View.
  const auto action = NativeItemIcons(1.0F, 1.0F, nullptr, nullptr, true);
  const auto actionShifted = NativeItemIcons(1.0F, 1.0F, nullptr, &held, true);
  Require(action.size() == 5U && action[4].visible && actionShifted.size() == 5U && !actionShifted[4].visible,
          "shifted, B's item goes");

  // Ammo counts: X's and Y's turn out, then item II's and item I's show there.
  const auto digit = [](float x, float y) {
    oot3d::ui::UiPrimitive p;
    p.role = oot3d::ui::UiPrimitiveRole::CounterDigit;
    p.destination = {x - 4.0F, y - 5.0F, 8.0F, 10.0F};
    return p;
  };
  std::vector<oot3d::ui::UiPrimitive> counts{digit(24.0F, 218.0F), digit(334.0F, 47.0F), digit(382.0F, 47.0F),
                                             digit(358.0F, 71.0F)};
  auto turningCounts = counts;
  ApplyTopScreenShiftFlipToAmmo(turningCounts, 0U, quarter);
  Require(turningCounts.size() == 4U && SameRect(turningCounts[0].destination, counts[0].destination) &&
              Near(turningCounts[1].destination.width, 4.0F) && Near(CenterX(turningCounts[1].destination), 334.0F) &&
              SameRect(turningCounts[2].destination, counts[2].destination),
          "Y's count turns with its icon; the rupees and item I's stay");
  auto shiftedCounts = counts;
  ApplyTopScreenShiftFlipToAmmo(shiftedCounts, 1U, held);
  Require(shiftedCounts.size() == 6U && !shiftedCounts[1].visible && shiftedCounts[2].visible &&
              Near(CenterX(shiftedCounts[4].destination), 334.0F) && Near(CenterY(shiftedCounts[4].destination), 47.0F) &&
              Near(CenterX(shiftedCounts[5].destination), 358.0F) && Near(CenterY(shiftedCounts[5].destination), 23.0F),
          "held: item I's count in Y, item II's in X");
  // Digit for digit where a native count of Y's own item draws.
  std::vector<oot3d::ui::UiPrimitive> itemICount;
  for (std::uint32_t d = 0U; d < 2U; ++d) {
    oot3d::ui::UiPrimitive p;
    p.role = oot3d::ui::UiPrimitiveRole::AmmoCounter;
    p.source_quad = d;
    p.destination = TopScreenNativeAmmoDigitRect({382.0F, 44.0F}, d);
    itemICount.push_back(p);
  }
  ApplyTopScreenShiftFlipToAmmo(itemICount, 0U, held);
  Require(itemICount.size() == 4U &&
              SameRect(itemICount[2].destination, TopScreenNativeAmmoDigitRect({334.0F, 44.0F}, 0U)) &&
              SameRect(itemICount[3].destination, TopScreenNativeAmmoDigitRect({334.0F, 44.0F}, 1U)),
          "held: item I's count must sit where a native Y count does");
  std::vector<oot3d::ui::UiPrimitive> untouched = counts;
  ApplyTopScreenShiftFlipToAmmo(untouched, 0U, TopScreenShiftFlip{});
  Require(untouched.size() == 4U && SameRect(untouched[1].destination, counts[1].destination), "unshifted: no change");

  // A: the native Quest render buffer's ring and action word.
  NativeA32Memory memory;
  std::string error;
  Require(memory.MapRegion({"hud-action", 0x004F0000U, 0x00050000U, true, false, {}}, &error),
          "could not map the A fixture");
  constexpr std::uint32_t kBuffer = 0x00530000U, kPositions = 0x00531000U;
  Require(memory.Write32(0x004FC660U, kBuffer) && memory.Write32(kBuffer, 8U) &&
              memory.Write32(kBuffer + 0x10U, kPositions),
          "could not seed the A buffer");
  const auto quad = [&](std::uint32_t index, float left, float top, float right, float bottom) {
    const std::array<float, 12> v{left, top, 0, right, top, 0, left, bottom, 0, right, bottom, 0};
    Require(memory.WriteBytes(kPositions + index * 0x30U, Bytes(v)), "could not seed an A quad");
  };
  quad(0U, 272.0F, 8.0F, 304.0F, 40.0F);
  quad(1U, 270.0F, 40.0F, 306.0F, 50.0F);
  const auto buttons = ReadTopScreenActionButtonQuads(memory);
  Require(buttons.has_value() && buttons->RingQuad == 0U && buttons->LabelQuad == 1U &&
              SameRect(buttons->Ring, {272.0F, 8.0F, 32.0F, 32.0F}),
          "A's ring is the square quad");
  const auto label = [&]() {
    std::array<float, 12> v{};
    Require(memory.ReadBytes(kPositions + 0x30U,
                             std::span<std::uint8_t>(reinterpret_cast<std::uint8_t *>(v.data()), sizeof(v))),
            "could not read the label");
    return v;
  };
  Require(SqueezeTopScreenActionLabel(memory, 0.5F) && Near(label()[0], 279.0F) && Near(label()[3], 297.0F) &&
              Near(label()[1], 40.0F),
          "the action word narrows about its centre");
  Require(SqueezeTopScreenActionLabel(memory, 0.0F) && Near(label()[0], 491.0F) && Near(label()[1], 295.0F),
          "edge-on, the action word goes off screen");
  quad(0U, 488.0F, 288.0F, 520.0F, 320.0F);
  Require(!ReadTopScreenActionButtonQuads(memory).has_value(), "no ring off screen");

  // A's Ocarina and B's View.
  oot3d::ui::UiTextureIdentity items, atlas;
  items.semantic_name = "native-items";
  atlas.semantic_name = "custom-ui01";
  TopScreenShiftFaceInputs faces;
  faces.ARing = oot3d::ui::UiRect{272.0F, 8.0F, 32.0F, 32.0F};
  faces.Ocarina = 8U;
  faces.BCentre = TopScreenVec2{248.0F, 24.0F};
  faces.BSize = 20.0F;
  faces.View = BuildTopScreenAuxiliaryTouchGeometry({}, 1.0F).Quads[4];
  faces.Alpha = 0.5F;
  std::vector<oot3d::ui::UiPrimitive> drawn;
  Require(AppendTopScreenShiftFaces(quarter, faces, items, atlas, drawn) ==
                  (kTopScreenShiftFaceA | kTopScreenShiftFaceB) &&
              drawn.empty(),
          "before the middle: A and B can turn, nothing new drawn yet");
  Require(AppendTopScreenShiftFaces(held, faces, items, atlas, drawn) ==
                  (kTopScreenShiftFaceA | kTopScreenShiftFaceB) &&
              drawn.size() == 2U,
          "held: the Ocarina and View");
  const auto *ocarina = oot3d::ui::Oot3dItemIconAtlasRegion(static_cast<oot3d::ui::ItemId>(8U));
  Require(ocarina != nullptr && drawn[0].texture.semantic_name == "native-items" &&
              Near(CenterX(drawn[0].destination), 288.0F) && Near(CenterY(drawn[0].destination), 24.0F) &&
              Near(drawn[0].destination.width, 32.0F * 0.72F) && Near(drawn[0].uv.x, ocarina->rect.x / 512.0F) &&
              Near(drawn[0].color.alpha, 0.5F),
          "the Ocarina of Time in A's ring");
  Require(drawn[1].texture.semantic_name == "custom-ui01" && Near(CenterX(drawn[1].destination), 248.0F) &&
              Near(CenterY(drawn[1].destination), 24.0F) && Near(drawn[1].destination.width, 20.0F) &&
              Near(drawn[1].destination.height, 12.5F) && Near(drawn[1].uv.x, 451.0F / 512.0F),
          "the View eye in B");
  TopScreenShiftFlip back{0.75F};
  drawn.clear();
  (void)AppendTopScreenShiftFaces(back, faces, items, atlas, drawn);
  Require(drawn.size() == 2U && Near(drawn[0].destination.width, 32.0F * 0.72F * 0.5F) &&
              Near(CenterX(drawn[0].destination), 288.0F),
          "turning back: narrower about the centre");
  faces.Ocarina = 0U;
  drawn.clear();
  Require(AppendTopScreenShiftFaces(held, faces, items, {}, drawn) == 0U && drawn.empty(),
          "no Ocarina and no UI atlas: neither turns (the hint shows them)");
  TopScreenUiConfig unscaled;
  unscaled.HudScale = 1.0F;
  unscaled.HudMarginX = unscaled.HudMarginY = 0;
  Require(Near(TopScreenQuestBButtonCentre(unscaled).X, 248.0F) && Near(TopScreenQuestBButtonCentre(unscaled).Y, 24.0F) &&
              Near(TopScreenQuestBButtonCentre(SwitchConfig()).X, 400.0F - 152.0F * 0.9F - 4.0F) &&
              Near(TopScreenQuestBButtonCentre(SwitchConfig()).Y, 24.0F * 0.9F + 1.0F),
          "B's centre after the HUD scale");
}

} // namespace

int main() {
  TestCanvasMapping();
  TestButtonsUnderTheirCircles();
  TestDpadIcons();
  TestHiddenControls();
  TestEveryItemIconHasACircle();
  TestLabelsOverItemIcons();
  TestTracker();
  TestAimOwnership();
  TestAimRates();
  TestAimThroughMotionSources();
  TestMenuOwnership();
  TestShiftLayerFaces();
  std::cout << "oot3d_top_screen_hud_touch_tests: ok\n";
  return 0;
}
