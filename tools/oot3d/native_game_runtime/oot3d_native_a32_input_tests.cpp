#include "oot3d_native_a32_input.h"
#include "oot3d_top_screen_controls.h"
#include "oot3d_top_screen_hud_touch.h"
#include "oot3d_top_screen_mod_profile.h"
#include "oot3d_top_screen_page_layout.h"

#include "fast/backends/gfx_deko3d_pica_pipeline.h"
#include "fast/oot3d/gl_widescreen_menu_policy.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>
#include <nlohmann/json.hpp>

namespace {

using namespace Oot3dNativeGame;

[[noreturn]] void Fail(std::string_view message) {
    std::cerr << "oot3d_native_a32_input_tests: " << message << '\n';
    std::exit(1);
}

void Require(bool condition, std::string_view message) {
    if (!condition) {
        Fail(message);
    }
}

void WriteText(const std::filesystem::path& path, std::string_view text) {
    std::ofstream output(path, std::ios::trunc);
    Require(output.good(), "cannot create temporary timeline");
    output << text;
    Require(output.good(), "cannot write temporary timeline");
}

void RequireTouch(const NativeA32TouchMapping& touch, bool inside,
                  bool pressed, uint16_t x, uint16_t y,
                  std::string_view message) {
    Require(touch.Inside == inside && touch.Pressed == pressed &&
                touch.X == x && touch.Y == y,
            message);
}

class ControllerButtonSource final : public ThreeDsRecomp::Input::HostButtonSource {
  public:
    NativeGamepadButton Held = NativeGamepadButton::None;
    bool IsKeyboardKeyHeld(NativeKeyboardKey) const noexcept override { return false; }
    bool IsMouseButtonHeld(NativeMouseButton) const noexcept override { return false; }
    bool IsGamepadButtonHeld(NativeGamepadButton button) const noexcept override {
        return button == Held;
    }
};

void TestShoulderMappings() {
    using ThreeDsRecomp::Input::IsHostBindingHeld;
    constexpr std::array actions{NativeControlAction::L, NativeControlAction::R,
                                 NativeControlAction::Zl, NativeControlAction::Zr};
    constexpr std::array masks{NativeA32HidButtonMask(NativeA32HidButton::L),
                               NativeA32HidButtonMask(NativeA32HidButton::R),
                               NativeA32HidButtonMask(NativeA32HidButton::Zl),
                               NativeA32HidButtonMask(NativeA32HidButton::Zr)};
    std::array sources{NativeGamepadButton::LeftShoulder, NativeGamepadButton::RightShoulder,
                       NativeGamepadButton::LeftTrigger, NativeGamepadButton::RightTrigger};
    std::sort(sources.begin(), sources.end());
    unsigned permutations = 0;
    do {
        auto config = NativeControlPreset(NativeControlProfile::Controller);
        config.Profile = NativeControlProfile::Custom;
        for (size_t i = 0; i < actions.size(); ++i)
            config.Bindings[static_cast<size_t>(actions[i])].Gamepad = sources[i];
        std::string json, error;
        NativeControlConfig loaded;
        Require(SerializeNativeControlConfigText(config, &json, &error) &&
                    ParseNativeControlConfigText(json, &loaded, &error) && loaded == config,
                "custom shoulder mapping did not survive save/reload");
        ControllerButtonSource physical;
        for (size_t i = 0; i < actions.size(); ++i) {
            // Exercise the same host-binding -> title action -> native HID path as the window.
            for (const bool held : {true, true, false}) {
                physical.Held = held ? sources[i] : NativeGamepadButton::None;
                NativeControlHostInputState host;
                for (size_t j = 0; j < host.Actions.size(); ++j)
                    host.Actions[j] = IsHostBindingHeld(loaded.Bindings[j], {}, physical);
                const auto frame = MapNativeControlInput(loaded, host);
                Require(frame.Hid.Buttons == (held ? masks[i] : 0U),
                        "remapped shoulder lost ZL/ZR or leaked L/R into the item press");
            }
        }
        ++permutations;
    } while (std::next_permutation(sources.begin(), sources.end()));
    Require(permutations == 24U, "not all shoulder/trigger assignments were exercised");
}

void EmitMouseAimTimeline(const std::filesystem::path& path, std::string_view axis) {
    Require(axis == "pitch" || axis == "yaw", "probe axis must be pitch or yaw");
    const auto config = NativeControlPreset(NativeControlProfile::KeyboardMouse);
    ThreeDsRecomp::Input::VirtualMotionState motion;
    nlohmann::json segments = nlohmann::json::array();
    for (int frame = 0; frame < 320; ++frame) {
        NativeControlHostInputState host;
        host.SamplePeriodSeconds = 1.0 / 30.0;
        if (frame >= 100 && frame < 140) {
            if (axis == "pitch") host.MouseDeltaY = 3;
            else host.MouseDeltaX = 3;
        }
        const auto mapped = MapNativeControlInput(config, host, {}, nullptr, true, &motion);
        segments.push_back({{"start_frame", frame}, {"end_frame_exclusive", frame + 1},
            {"buttons", frame >= 60 && frame < 310 ? nlohmann::json::array({"zr"}) : nlohmann::json::array()},
            {"gyroscope_dps", mapped.Hid.GyroscopeDegreesPerSecond},
            {"accelerometer_g", mapped.Hid.Accelerometer}});
    }
    WriteText(path, nlohmann::json{{"schema", "oot3d.native_game.input_timeline.v1"},
        {"frame_origin", "run"}, {"segments", segments}}.dump(2));
}

// Where the Switch shows native page X, Y: the deko3d top target (scale 3,
// one sample per presented line, widened by GlWidescreenFactor), the
// widescreen placement of a pause-page
// draw on it, the page's projection row inside that viewport, and the
// scanout of the 720x1280 display image on the 1280x720 screen.
struct ScreenPoint {
    int32_t X = 0;
    int32_t Y = 0;
};

struct PageDraw {
    float ViewportY = 0.0F;     // native, presented axis
    float ViewportHeight = 0.0F;
    float ProjectionScale = 0.0F; // clip = scale * x + offset
    float ProjectionOffset = 0.0F;
};

ScreenPoint SwitchScreenPoint(const PageDraw& page, float pageX, float pageY) {
    constexpr uint32_t kWindowWidth = 1280U;
    constexpr uint32_t kWindowHeight = 720U;
    constexpr float kScale = 3.0F;
    const float factor = Fast::Oot3d::GlWidescreenFactor(kWindowWidth, kWindowHeight);
    Require(std::abs(factor - 1280.0F / 1200.0F) < 1.0e-4F, "Switch widescreen factor is not 1.0667");
    const auto extent = Fast::Deko3d::PlanPicaTargetExtent(
        Fast::Deko3d::kTopScreenPhysicalWidth, Fast::Deko3d::kTopScreenPhysicalHeight, kScale, factor,
        Fast::Deko3d::kTopScreenPhysicalWidth, Fast::Deko3d::kTopScreenPhysicalHeight,
        Fast::Deko3d::PicaTargetSamplingX(Fast::Deko3d::kTopScreenPhysicalWidth,
                                          Fast::Deko3d::kTopScreenPhysicalHeight, kScale,
                                          Fast::Deko3d::TopScreenLineSamples::One));
    Require(extent.Wide && extent.Width == 720U && extent.Height == 1280U,
            "Switch top target is not 720x1280 wide");
    // A pause-page element: Ui domain, a quad that does not cover the
    // viewport (gfx_deko3d_pica_draw.cpp ResolveWidescreenPlacement).
    Fast::Oot3d::GlWidescreenDrawEvidence evidence;
    evidence.UiDomain = true;
    evidence.ViewportSpansPresentedWidth =
        page.ViewportY <= 0.5F && page.ViewportY + page.ViewportHeight >= 399.5F;
    evidence.ViewportCoversTarget = evidence.ViewportSpansPresentedWidth;
    const auto placement = Fast::Oot3d::ResolveGlWidescreenDrawPlacement(
        evidence, extent.ScaleY / extent.Scale, true);
    Require(placement.Canvas, "a pause-page element left the native canvas");
    Fast::Oot3d::GlWidescreenPresentedAxisInput axisInput;
    axisInput.ViewportY = page.ViewportY;
    axisInput.ViewportHeight = page.ViewportHeight;
    axisInput.FramebufferHeight = Fast::Deko3d::kTopScreenPhysicalHeight;
    axisInput.TargetHeight = extent.Height;
    axisInput.ResolutionScale = extent.Scale;
    axisInput.TargetScaleY = extent.ScaleY;
    const auto axis = Fast::Oot3d::ResolveGlWidescreenPresentedAxis(placement, axisInput);
    const float clip = page.ProjectionScale * pageX + page.ProjectionOffset;
    const float targetY = static_cast<float>(axis.ViewportBegin) +
                          (1.0F - clip) * 0.5F * static_cast<float>(axis.ViewportEnd - axis.ViewportBegin);
    const auto scanout = Fast::Deko3d::PlanPicaScanout(240U, 400U, extent.Height, kScale, kWindowWidth,
                                                       kWindowHeight);
    Require(scanout.CoversWindow, "Switch scanout does not cover the screen");
    const float screenX = static_cast<float>(scanout.Viewport.X) +
                          targetY * static_cast<float>(scanout.Viewport.Width) / static_cast<float>(extent.Height);
    const float screenY = static_cast<float>(scanout.Viewport.Y) +
                          pageY * static_cast<float>(scanout.Viewport.Height) / 240.0F;
    return {static_cast<int32_t>(std::lround(screenX)), static_cast<int32_t>(std::lround(screenY))};
}

// Split screen's second pad (libnx bits, as player 1's devkitPro SDL with
// button labels reports them, shoulders crossed): A is the A action, Plus
// START, R the ZR item and ZR the game's R (as player 1's), D-pad Up the
// D-pad, and the sticks keep SDL's up-positive Y.
void TestSwitchPadSample() {
    constexpr uint64_t kA = 1ULL << 0, kPlus = 1ULL << 10, kR = 1ULL << 7, kZr = 1ULL << 9, kUp = 1ULL << 13,
                       kMinus = 1ULL << 11;
    const auto config = NativeControlPreset(NativeControlProfile::Controller);
    const auto mapped = [&](const NativeSwitchPadSample& pad) {
        return MapNativeControlInput(config, MapNativeSwitchPadHostInput(config, pad));
    };
    const auto buttons = [&](uint64_t bits) {
        NativeSwitchPadSample pad;
        pad.Buttons = bits;
        return mapped(pad).Hid.Buttons;
    };
    Require(buttons(kA) == NativeA32HidButtonMask(NativeA32HidButton::A), "pad A is not the A action");
    Require(buttons(kPlus) == NativeA32HidButtonMask(NativeA32HidButton::Start), "pad Plus is not START");
    Require(buttons(kMinus) == NativeA32HidButtonMask(NativeA32HidButton::Select), "pad Minus is not SELECT");
    Require(buttons(kR) == NativeA32HidButtonMask(NativeA32HidButton::Zr), "pad R is not the ZR item");
    Require(buttons(kZr) == NativeA32HidButtonMask(NativeA32HidButton::R), "pad ZR is not the game's R");
    Require(buttons(kUp) == NativeA32HidButtonMask(NativeA32HidButton::DpadUp), "pad D-pad Up is not Up");
    Require(buttons(0U) == 0U, "an idle pad pressed a button");
    NativeSwitchPadSample stick;
    stick.LeftY = 32767;
    stick.RightX = 32767;
    const auto moved = mapped(stick);
    Require(moved.Hid.CirclePadY == 154 && moved.Hid.CirclePadX == 0 && moved.CStick.X == 154,
            "pad sticks did not reach the circle pad (up) and the C-stick");
    ThreeDsRecomp::Input::PhysicalInputState sampled;
    NativeSwitchPadSample triggers;
    triggers.Buttons = (1ULL << 6) | kR | kA;
    SampleNativeSwitchPad(triggers, sampled);
    Require(sampled.ControllerButtons == ((1U << 30) | (1U << 31) | 1U),
            "pad triggers are not SDL's trigger bits");
    auto disabled = config;
    disabled.ControllerEnabled = false;
    NativeSwitchPadSample pressed;
    pressed.Buttons = kA;
    pressed.LeftX = 32767;
    const auto none = MapNativeSwitchPadHostInput(disabled, pressed);
    Require(none.LeftStickX == 0 && std::none_of(none.Actions.begin(), none.Actions.end(), [](bool held) { return held; }),
            "a disabled controller still moved player 2");
}

// Split screen's controllers=joycons: one Joy-Con per player, held
// sideways. Each Joy-Con's buttons by where they sit sideways, its rail
// shoulders as L/R, its stick turned a quarter, its stick click held the
// shift layer (the 3DS touchscreen's item I, item II, Ocarina and View, and
// the menu chord); then the player's bindings as for any pad.
void TestSidewaysJoyCon() {
    constexpr uint64_t kA = 1ULL << 0, kB = 1ULL << 1, kX = 1ULL << 2, kY = 1ULL << 3,
                       kStickL = 1ULL << 4, kStickR = 1ULL << 5, kL = 1ULL << 6, kR = 1ULL << 7,
                       kZl = 1ULL << 8, kZr = 1ULL << 9, kPlus = 1ULL << 10, kMinus = 1ULL << 11,
                       kLeft = 1ULL << 12, kUp = 1ULL << 13, kRight = 1ULL << 14, kDown = 1ULL << 15,
                       kLeftSl = 1ULL << 24, kLeftSr = 1ULL << 25, kRightSl = 1ULL << 26,
                       kRightSr = 1ULL << 27;
    // One read of a Joy-Con that held nothing before.
    const auto mapped = [](uint64_t bits, NativeJoyConSide side) {
        NativeSwitchPadSample upright;
        upright.Buttons = bits;
        NativeSidewaysJoyConState state;
        return MapSidewaysJoyCon(upright, side, state);
    };
    const auto map = [&](uint64_t bits, NativeJoyConSide side) { return mapped(bits, side).Buttons; };
    constexpr auto Left = NativeJoyConSide::Left;
    constexpr auto Right = NativeJoyConSide::Right;
    // Left Joy-Con: Down is on the right, Left at the bottom, Right on top,
    // Up on the left.
    Require(map(kDown, Left) == kA && map(kLeft, Left) == kB && map(kRight, Left) == kX &&
                map(kUp, Left) == kY,
            "left Joy-Con: its arrows are not A/B/X/Y by position");
    // Right Joy-Con: X on the right, A at the bottom, Y on top, B on the left.
    Require(map(kX, Right) == kA && map(kA, Right) == kB && map(kY, Right) == kX &&
                map(kB, Right) == kY,
            "right Joy-Con: its buttons are not A/B/X/Y by position");
    Require(map(kLeftSl, Left) == kZl && map(kLeftSr, Left) == kZr && map(kRightSl, Right) == kZl &&
                map(kRightSr, Right) == kZr,
            "SL/SR are not the game's L/R (ZL/ZR)");
    Require(map(kMinus, Left) == kPlus && map(kPlus, Right) == kPlus, "Minus/Plus is not START");
    // The old top-trigger and bumper mappings are gone (awkward sideways),
    // and the stick click alone presses nothing: it is the shift.
    Require(map(kZl, Left) == 0U && map(kL, Left) == 0U && map(kZr, Right) == 0U && map(kR, Right) == 0U,
            "a Joy-Con's own trigger or bumper still presses something");
    Require(map(kStickL, Left) == 0U && map(kStickR, Right) == 0U && mapped(kStickL, Left).Shift &&
                mapped(kStickR, Right).Shift && !mapped(kStickR, Left).Shift,
            "the stick click is not the shift alone");
    // The other Joy-Con's buttons in the same npad word mean nothing.
    Require(map(kA | kX | kStickR | kRightSl | kPlus, Left) == 0U &&
                map(kDown | kStickL | kLeftSl | kMinus, Right) == 0U,
            "a lone Joy-Con took the other one's buttons");
    // Shift layer, both sides, by position: left (Y) item I (ZR), top (X)
    // item II (ZL), right (A) Ocarina, bottom (B) View, its own +/- the
    // menu (no START).
    struct Side {
        NativeJoyConSide Which;
        uint64_t Stick, Right, Bottom, Top, Leftmost, Start;
    };
    for (const Side side : {Side{Left, kStickL, kDown, kLeft, kRight, kUp, kMinus},
                            Side{Right, kStickR, kX, kA, kY, kB, kPlus}}) {
        const auto layer = [&](uint64_t button) { return mapped(side.Stick | button, side.Which); };
        Require(layer(side.Leftmost).Buttons == kR && layer(side.Top).Buttons == kL,
                "shift + left/top are not item I (R) / item II (L)");
        const auto ocarina = layer(side.Right), view = layer(side.Bottom), menu = layer(side.Start);
        Require(ocarina.Buttons == 0U && ocarina.Ocarina && !ocarina.View && !ocarina.Menu,
                "shift + right is not the Ocarina");
        Require(view.Buttons == 0U && view.View && !view.Ocarina && !view.Menu, "shift + bottom is not View");
        Require(menu.Buttons == 0U && menu.Menu && menu.Shift, "shift + its +/- is not the menu chord alone");
        const auto plain = mapped(side.Right | side.Bottom | side.Start, side.Which);
        Require(!plain.Ocarina && !plain.View && !plain.Menu && !plain.Shift,
                "without the stick click a shift-layer action fired");
        // The stick works under the shift too; SL is the D-pad's left there.
        NativeSwitchPadSample tilted;
        tilted.Buttons = side.Stick | (side.Which == Left ? kLeftSl : kRightSl);
        tilted.LeftX = tilted.RightX = 32767;
        NativeSidewaysJoyConState state;
        const auto shifted = MapSidewaysJoyCon(tilted, side.Which, state);
        Require(shifted.Buttons == kLeft && shifted.LeftY != 0, "SL or the stick stopped under the shift");
    }
    // A press keeps its layer until released.
    {
        NativeSidewaysJoyConState state;
        NativeSwitchPadSample read;
        const auto step = [&](uint64_t bits) {
            read.Buttons = bits;
            return MapSidewaysJoyCon(read, Right, state);
        };
        // A held, then the stick clicked: still A, no Ocarina.
        Require(step(kX).Buttons == kA, "right Joy-Con: A");
        auto pad = step(kX | kStickR);
        Require(pad.Buttons == kA && !pad.Ocarina, "a held A became the Ocarina when the stick was clicked");
        Require(step(0U).Buttons == 0U, "release");
        // Stick, then A: Ocarina; the stick let go first: still the Ocarina,
        // not an A press, until A is released.
        pad = step(kStickR | kX);
        Require(pad.Ocarina && pad.Buttons == 0U, "shift + A is not the Ocarina");
        pad = step(kX);
        Require(pad.Ocarina && pad.Buttons == 0U, "letting go of the stick first turned the Ocarina into A");
        pad = step(0U);
        Require(!pad.Ocarina && pad.Buttons == 0U, "release");
        Require(step(kX).Buttons == kA, "a new A press is not A");
        // + held under the stick, the stick let go: no START.
        step(0U);
        pad = step(kStickR | kPlus);
        Require(pad.Menu, "shift + plus is not the menu chord");
        pad = step(kPlus);
        Require(pad.Menu && (pad.Buttons & kPlus) == 0U, "the menu chord's + became START");
    }
    // The stick turned a quarter: pushed toward the player's right sideways is
    // the left Joy-Con's down (-Y) and the right Joy-Con's up (+Y).
    NativeSidewaysJoyConState stickState;
    NativeSwitchPadSample leftStick;
    leftStick.LeftY = -32767;
    auto sideways = MapSidewaysJoyCon(leftStick, Left, stickState);
    Require(sideways.LeftX == 32767 && sideways.LeftY == 0, "left Joy-Con: right is not +X");
    leftStick = {};
    leftStick.LeftX = 32767;
    sideways = MapSidewaysJoyCon(leftStick, Left, stickState);
    Require(sideways.LeftX == 0 && sideways.LeftY == 32767, "left Joy-Con: up is not +Y");
    NativeSwitchPadSample rightStick;
    rightStick.RightY = 32767;
    sideways = MapSidewaysJoyCon(rightStick, Right, stickState);
    Require(sideways.LeftX == 32767 && sideways.LeftY == 0 && sideways.RightX == 0 && sideways.RightY == 0,
            "right Joy-Con: right is not +X on the left stick");
    rightStick = {};
    rightStick.RightX = -32767;
    sideways = MapSidewaysJoyCon(rightStick, Right, stickState);
    Require(sideways.LeftX == 0 && sideways.LeftY == 32767, "right Joy-Con: up is not +Y");
    // Through the controller bindings: the sideways A is the A action and
    // the stick moves the circle pad; shift + Y is item I (ZR), shift + X
    // item II (ZL).
    const auto config = NativeControlPreset(NativeControlProfile::Controller);
    NativeSwitchPadSample press;
    press.Buttons = kX;
    press.RightY = 32767;
    NativeSidewaysJoyConState pressState;
    auto frame = MapNativeControlInput(
        config, MapNativeSwitchPadHostInput(config, MapSidewaysJoyCon(press, Right, pressState)));
    Require(frame.Hid.Buttons == NativeA32HidButtonMask(NativeA32HidButton::A) &&
                frame.Hid.CirclePadX == 154 && frame.Hid.CirclePadY == 0,
            "a sideways Joy-Con did not reach A and the circle pad");
    press = {};
    press.Buttons = kStickL | kUp;
    pressState = {};
    frame = MapNativeControlInput(config,
                                  MapNativeSwitchPadHostInput(config, MapSidewaysJoyCon(press, Left, pressState)));
    Require(frame.Hid.Buttons == NativeA32HidButtonMask(NativeA32HidButton::Zr), "shift + Y is not item I (ZR)");
    press.Buttons = kStickR | kY;
    pressState = {};
    frame = MapNativeControlInput(config,
                                  MapNativeSwitchPadHostInput(config, MapSidewaysJoyCon(press, Right, pressState)));
    Require(frame.Hid.Buttons == NativeA32HidButtonMask(NativeA32HidButton::Zl), "shift + X is not item II (ZL)");
}

// A sideways Joy-Con's SL and SR: the game's L and R, under the stick click
// the D-pad's left and right, so the action there for Link's age (the
// player's D-pad assignment) runs; a full controller is read as it is.
void TestSidewaysJoyConDpadSides() {
    constexpr uint64_t kStickL = 1ULL << 4, kStickR = 1ULL << 5, kZl = 1ULL << 8, kZr = 1ULL << 9,
                       kLeft = 1ULL << 12, kRight = 1ULL << 14, kLeftSl = 1ULL << 24, kLeftSr = 1ULL << 25,
                       kRightSl = 1ULL << 26, kRightSr = 1ULL << 27;
    struct Side {
        NativeJoyConSide Which;
        uint64_t Stick, Sl, Sr;
    };
    for (const Side side : {Side{NativeJoyConSide::Left, kStickL, kLeftSl, kLeftSr},
                            Side{NativeJoyConSide::Right, kStickR, kRightSl, kRightSr}}) {
        NativeSidewaysJoyConState state;
        NativeSwitchPadSample read;
        const auto step = [&](uint64_t bits) {
            read.Buttons = bits;
            return MapSidewaysJoyCon(read, side.Which, state);
        };
        Require(step(side.Sl).Buttons == kZl && step(0U).Buttons == 0U && step(side.Sr).Buttons == kZr,
                "without the stick click SL/SR are not the game's L/R (ZL/ZR)");
        step(0U);
        auto pad = step(side.Stick | side.Sl);
        Require(pad.Buttons == kLeft && pad.Shift, "stick click + SL is not the D-pad's left");
        step(0U);
        pad = step(side.Stick | side.Sr);
        Require(pad.Buttons == kRight && pad.Shift, "stick click + SR is not the D-pad's right");
        // Each press keeps its layer until released.
        pad = step(side.Sr);
        Require(pad.Buttons == kRight, "letting go of the stick first turned the D-pad's right into R");
        step(0U);
        step(side.Sl);
        pad = step(side.Sl | side.Stick);
        Require(pad.Buttons == kZl, "a held SL became the D-pad's left when the stick was clicked");
        step(0U);
        Require(step(side.Stick | side.Sl | side.Sr).Buttons == (kLeft | kRight), "both sides under the shift");
    }
    // A full controller: L3 changes nothing about its own D-pad and
    // shoulders, and it is not sideways (its HUD keeps the D-pad).
    {
        NativeSidewaysJoyConState state;
        NativeSwitchPadSample upright;
        upright.Buttons = kStickL | kLeft | kZl | kZr;
        const auto pad = ReadSplitScreenPad(upright, std::nullopt, state);
        Require(pad.Buttons == upright.Buttons && !pad.Sideways && !pad.Shift,
                "a full controller's D-pad or shoulders changed under L3");
        upright.Buttons = kRightSl;
        Require(ReadSplitScreenPad(upright, std::nullopt, state).Buttons == kRightSl &&
                    ReadSplitScreenPad(upright, NativeJoyConSide::Right, state).Sideways,
                "a lone Joy-Con is not read sideways, or a full controller is");
    }
    // Through the controller bindings to the TopScreen D-pad step: the
    // action on the D-pad's left/right for Link's age, defaults and a
    // player's own assignment.
    const auto controls = NativeControlPreset(NativeControlProfile::Controller);
    const auto actions = [&](uint64_t bits, bool child, const TopScreenUiConfig& dpad) {
        NativeSwitchPadSample upright;
        upright.Buttons = bits;
        NativeSidewaysJoyConState state;
        const auto frame = MapNativeControlInput(
            controls, MapNativeSwitchPadHostInput(controls, MapSidewaysJoyCon(upright, NativeJoyConSide::Left, state)));
        TopScreenDpadPhysicalState physical;
        physical.ChildLink = child;
        physical.Held[2] = physical.Pressed[2] =
            (frame.Hid.Buttons & NativeA32HidButtonMask(NativeA32HidButton::DpadLeft)) != 0U;
        physical.Held[3] = physical.Pressed[3] =
            (frame.Hid.Buttons & NativeA32HidButtonMask(NativeA32HidButton::DpadRight)) != 0U;
        return ResolveTopScreenDpadActions(dpad, physical);
    };
    const TopScreenUiConfig defaults;
    const auto adultLeft = actions(kStickL | kLeftSl, false, defaults);
    const auto adultRight = actions(kStickL | kLeftSr, false, defaults);
    Require(adultLeft.WasPressed(TopScreenDpadAction::IronBoots) &&
                !adultLeft.IsHeld(TopScreenDpadAction::HoverBoots) &&
                adultRight.WasPressed(TopScreenDpadAction::HoverBoots) &&
                !adultRight.IsHeld(TopScreenDpadAction::IronBoots),
            "adult: stick click + SL/SR are not the iron/hover boots");
    Require(actions(kStickL | kLeftSl, true, defaults).WasPressed(TopScreenDpadAction::ItemZr) &&
                actions(kStickL | kLeftSr, true, defaults).WasPressed(TopScreenDpadAction::ItemZl),
            "child: stick click + SL/SR are not the D-pad's left/right items");
    const auto plain = actions(kLeftSl | kLeftSr, false, defaults);
    Require(!plain.IsHeld(TopScreenDpadAction::IronBoots) && !plain.IsHeld(TopScreenDpadAction::HoverBoots),
            "SL/SR without the stick click ran a D-pad action");
    TopScreenUiConfig custom;
    custom.AdultDpad[2] = TopScreenDpadAction::TunicToggle;
    custom.AdultDpad[3] = TopScreenDpadAction::MinimapToggle;
    Require(actions(kStickL | kLeftSl, false, custom).WasPressed(TopScreenDpadAction::TunicToggle) &&
                actions(kStickL | kLeftSr, false, custom).WasPressed(TopScreenDpadAction::MinimapToggle) &&
                !actions(kStickL | kLeftSl, false, custom).IsHeld(TopScreenDpadAction::IronBoots),
            "stick click + SL/SR do not follow the player's D-pad assignment");
}

// Split screen's reading of a player's controller: a lone Joy-Con sideways,
// any other as it is with L3 + R3 its menu chord; player 2's leave hold is
// − (a lone Joy-Con: its own + or −), never the menu chord.
void TestSplitScreenSeatButtons() {
    constexpr uint64_t kA = 1ULL << 0, kX = 1ULL << 2, kStickL = 1ULL << 4, kStickR = 1ULL << 5,
                       kPlus = 1ULL << 10, kMinus = 1ULL << 11, kDown = 1ULL << 15;
    const auto read = [](uint64_t bits, std::optional<NativeJoyConSide> side, NativeSidewaysJoyConState& state) {
        NativeSwitchPadSample upright;
        upright.Buttons = bits;
        return ReadSplitScreenPad(upright, side, state);
    };
    // A full controller.
    {
        NativeSidewaysJoyConState state;
        auto pad = read(kA, std::nullopt, state);
        auto seat = ResolveSplitScreenSeatButtons(pad, false);
        Require(pad.Buttons == kA && seat.Join && !seat.Leave && !pad.Menu, "controller: A is not the join");
        pad = read(kMinus, std::nullopt, state);
        seat = ResolveSplitScreenSeatButtons(pad, false);
        Require(seat.Leave && !pad.Menu, "controller: - is not the leave");
        pad = read(kStickL | kStickR, std::nullopt, state);
        seat = ResolveSplitScreenSeatButtons(pad, false);
        Require(pad.Menu && !seat.Leave && !seat.Join, "controller: L3 + R3 is not the menu chord");
        Require(!read(kStickL, std::nullopt, state).Menu && !read(kStickL | kPlus, std::nullopt, state).Menu,
                "controller: L3 alone or L3 + plus opened the menu");
    }
    // Lone Joy-Cons: their own + or − is the leave; under the stick click
    // it is the menu chord and not the leave.
    struct Case {
        NativeJoyConSide Side;
        uint64_t Stick, Start, Right;
    };
    for (const Case side : {Case{NativeJoyConSide::Left, kStickL, kMinus, kDown},
                            Case{NativeJoyConSide::Right, kStickR, kPlus, kX}}) {
        NativeSidewaysJoyConState state;
        Require(NativeSidewaysJoyConButton(side.Side, kSplitScreenJoinFace) == side.Right,
                "Joy-Con: the toast's lit button is not the one at the right");
        auto pad = read(side.Right, side.Side, state);
        Require(ResolveSplitScreenSeatButtons(pad, true).Join, "Joy-Con: A by position does not join");
        // The toast pictures the button that joins: only the one it lights.
        for (const auto face : {NativeSidewaysFace::Left, NativeSidewaysFace::Top, NativeSidewaysFace::Right,
                                NativeSidewaysFace::Bottom}) {
            NativeSidewaysJoyConState fresh;
            Require(ResolveSplitScreenSeatButtons(read(NativeSidewaysJoyConButton(side.Side, face), side.Side, fresh),
                                                  true)
                            .Join == (face == kSplitScreenJoinFace),
                    "Joy-Con: a button the toast does not light joins (or the lit one does not)");
        }
        pad = read(side.Start, side.Side, state);
        Require(ResolveSplitScreenSeatButtons(pad, true).Leave && !pad.Menu,
                "Joy-Con: its +/- held is not the leave");
        read(0U, side.Side, state);
        // L3 held, then +/-: the menu, never the leave hold, while it is held.
        read(side.Stick, side.Side, state);
        for (int frame = 0; frame < 3; ++frame) {
            pad = read(side.Stick | side.Start, side.Side, state);
            Require(pad.Menu && !ResolveSplitScreenSeatButtons(pad, true).Leave,
                    "Joy-Con: L3 + its +/- started the leave");
        }
        // Its stick let go before +/-: still the chord's press, no leave.
        pad = read(side.Start, side.Side, state);
        Require(!ResolveSplitScreenSeatButtons(pad, true).Leave, "Joy-Con: the chord's +/- became the leave");
        read(0U, side.Side, state);
        pad = read(side.Start, side.Side, state);
        Require(ResolveSplitScreenSeatButtons(pad, true).Leave, "Joy-Con: a new +/- press is not the leave");
        // A Joy-Con's A under the shift is the Ocarina: no join.
        read(0U, side.Side, state);
        pad = read(side.Stick | side.Right, side.Side, state);
        Require(!ResolveSplitScreenSeatButtons(pad, true).Join && pad.Ocarina, "Joy-Con: shift + A joined");
    }
    // joycon_test: a full controller read as a lone left Joy-Con (its
    // D-pad Down is A, its Minus START, L3 + Minus the menu).
    NativeSidewaysJoyConState state;
    Require(read(kDown, NativeJoyConSide::Left, state).Buttons == kA, "joycon_test=left: Down is not A");
    read(0U, NativeJoyConSide::Left, state);
    read(kStickL, NativeJoyConSide::Left, state);
    Require(read(kStickL | kMinus, NativeJoyConSide::Left, state).Menu, "joycon_test=left: L3 + - is not the menu");
    // 30/11 console: player 2's sideways Joy-Con opened the settings menu
    // but could not move its selection (no D-pad; the stick only scrolled).
    // The menu takes its stick as the D-pad; A/B stay as remapped.
    {
        constexpr uint64_t kPadLeft = 1ULL << 12, kPadUp = 1ULL << 13, kPadRight = 1ULL << 14,
                           kPadDown = 1ULL << 15, kDirections = kPadLeft | kPadUp | kPadRight | kPadDown;
        const auto menu = [](NativeSwitchPadSample upright, NativeJoyConSide side) {
            NativeSidewaysJoyConState fresh;
            return SplitScreenMenuPad(MapSidewaysJoyCon(upright, side, fresh));
        };
        NativeSwitchPadSample tilt;
        tilt.LeftY = -30000; // left Joy-Con sideways: its stick's down is right
        auto pad = menu(tilt, NativeJoyConSide::Left);
        Require((pad.Buttons & kDirections) == kPadRight && pad.LeftX == 0 && pad.LeftY == 0,
                "menu: left Joy-Con's stick is not the D-pad");
        tilt = {};
        tilt.LeftX = 30000; // its right is up
        Require((menu(tilt, NativeJoyConSide::Left).Buttons & kDirections) == kPadUp, "menu: left Joy-Con up");
        tilt = {};
        tilt.RightX = 30000; // right Joy-Con sideways: its right is down
        Require((menu(tilt, NativeJoyConSide::Right).Buttons & kDirections) == kPadDown, "menu: right Joy-Con down");
        tilt = {};
        tilt.RightY = 4000; // inside the dead zone
        Require((menu(tilt, NativeJoyConSide::Right).Buttons & kDirections) == 0U, "menu: dead zone moved");
        tilt = {};
        tilt.Buttons = kDown; // left Joy-Con's right button: A
        Require(menu(tilt, NativeJoyConSide::Left).Buttons == kA, "menu: Joy-Con A is not A");
        // A full controller: as it is (its stick still scrolls).
        NativeSwitchPadSample pro;
        pro.LeftY = 30000;
        pro.Buttons = kA;
        NativeSidewaysJoyConState none;
        pad = SplitScreenMenuPad(ReadSplitScreenPad(pro, std::nullopt, none));
        Require(pad.Buttons == kA && pad.LeftY == 30000, "menu: a full controller changed");
    }
}

// 05/11 console bug: on the TopScreen Items page a tap on an item selected
// the one to its right (left side of the page). The touch mapping scaled
// the 400-wide top screen down to the 320-wide touch screen, but the page is
// drawn one pixel per pixel: centred at X + 40, the widened Items grid at
// X + 63 and its sixth column at X + 80.
void TestSwitchPageTouchLandsOnTheTappedElement() {
    // PauseItemsSlot_GetPosition (0x002EB304): slot n at X 11 + 48 * (n % 6),
    // Y 7 + 48 * (n / 6); the sixth column's slots are fixed (slot 11 at
    // 275, 73). PauseItemsPage_UpdateTouchGrid (0x002EBA9C) hit-tests each
    // as a 42x42 rectangle in touch coordinates.
    struct Slot {
        const char* Name;
        float X, Y;
    };
    constexpr float kSlotSize = 42.0F;
    const PageDraw itemsGrid{0.0F, 400.0F, kTopScreenWidePageScale, kTopScreenWideItemsOffset};
    for (const Slot slot : {Slot{"left (slot 0)", 11.0F, 7.0F}, Slot{"centre (slot 8)", 107.0F, 55.0F},
                            Slot{"right (slot 11)", 275.0F, 73.0F}}) {
        const float centreX = slot.X + kSlotSize * 0.5F;
        const float centreY = slot.Y + kSlotSize * 0.5F;
        // The grid's quads left of X 256 move by -17 before the 0.6 draw.
        const float drawnX = centreX < kTopScreenWideItemsLeftRegionEnd
                                 ? centreX + kTopScreenWideItemsGridShift
                                 : centreX;
        const auto screen = SwitchScreenPoint(itemsGrid, drawnX, centreY);
        const auto touch = MapHostPointerToNativeA32Touch(screen.X, screen.Y, 1280U, 720U, true,
                                                          NativeA32TouchPresentation::TopScreenWideItemsPage);
        if (!(touch.Inside && touch.X >= slot.X && touch.X < slot.X + kSlotSize && touch.Y >= slot.Y &&
              touch.Y < slot.Y + kSlotSize && std::abs(touch.X - centreX) <= 1.0F &&
              std::abs(touch.Y - centreY) <= 1.0F)) {
            std::cerr << "Items " << slot.Name << ": centre " << centreX << ',' << centreY << " drawn at screen "
                      << screen.X << ',' << screen.Y << " -> touch " << touch.X << ',' << touch.Y << '\n';
            Fail("a tap on an Items slot's on-screen centre did not land on that slot");
        }
    }
    // Centred pages (Gear, World Map, file select, name entry): viewport
    // (0, 40, 480, 320) and the page's own 320-wide orthographic.
    const PageDraw centred{40.0F, 320.0F, -1.0F / 160.0F, 1.0F};
    for (const float pageX : {20.0F, 160.0F, 300.0F}) {
        const auto screen = SwitchScreenPoint(centred, pageX, 120.0F);
        const auto touch = MapHostPointerToNativeA32Touch(screen.X, screen.Y, 1280U, 720U, true,
                                                          NativeA32TouchPresentation::TopScreenCentredPage);
        if (!(touch.Inside && std::abs(touch.X - pageX) <= 1.0F && touch.Y == 120U)) {
            std::cerr << "centred page X " << pageX << " drawn at screen " << screen.X << " -> touch "
                      << touch.X << '\n';
            Fail("a tap on a centred page did not land where it is drawn");
        }
    }
    // System uses the wide page offset 0.8 and is drawn centred.
    const PageDraw widePage{0.0F, 400.0F, kTopScreenWidePageScale, kTopScreenWidePageOffset};
    for (const float pageX : {20.0F, 160.0F, 300.0F}) {
        const auto screen = SwitchScreenPoint(widePage, pageX, 120.0F);
        const auto touch = MapHostPointerToNativeA32Touch(screen.X, screen.Y, 1280U, 720U, true,
                                                          NativeA32TouchPresentation::TopScreenCentredPage);
        Require(touch.Inside && std::abs(touch.X - pageX) <= 1.0F,
                "a tap on System did not land where it is drawn");
    }
    // Forward and inverse layouts agree, and the gap between the Items
    // grid's region and its sixth column maps between them.
    for (const auto layout : {TopScreenPageLayout::Centred, TopScreenPageLayout::WideItems,
                              TopScreenPageLayout::WideDungeonMap}) {
        for (float pageX = 0.0F; pageX < 320.0F; pageX += 1.0F) {
            Require(std::abs(TopScreenPresentedToPageX(TopScreenPageToPresentedX(pageX, layout), layout) - pageX) <
                        1.0e-3F,
                    "TopScreen page layout does not invert");
        }
    }
    Require(TopScreenPresentedToPageX(327.0F, TopScreenPageLayout::WideItems) == kTopScreenWideItemsLeftRegionEnd,
            "the widened Items gap left the gap");
}

// Issue 20 (0.2.8-test.2): in a dungeon the Map page ignored every tap until
// L or R changed the page. The 3DS mod hid the dungeon Map's touch (it is not
// on the 3DS touch screen there) and moves its side columns 40 pixels
// outwards; the native touch rectangles stay where the lower screen had them.
void TestSwitchDungeonMapTapLandsOnTheDrawnColumns() {
    // The column moves this port draws (TopScreenVerifiedLayoutPatches).
    const auto patchedX = [](std::string_view semantic, float* native, float* drawn) {
        for (const auto& patch : TopScreenVerifiedLayoutPatches()) {
            if (patch.Semantic == semantic) {
                *native = std::bit_cast<float>(patch.Expected[0]);
                *drawn = std::bit_cast<float>(patch.Replacement[0]);
                return;
            }
        }
        Fail("a dungeon Map layout contract is missing");
    };
    float native = 0.0F, drawn = 0.0F;
    patchedX("dungeon_map_left_column_x", &native, &drawn);
    Require(native - drawn == kTopScreenWideDungeonMapColumnShift,
            "the touch layout's left column shift is not the drawn one");
    patchedX("dungeon_map_right_column_x", &native, &drawn);
    Require(native == kTopScreenWideDungeonMapRightColumnStart &&
                drawn - native == kTopScreenWideDungeonMapColumnShift,
            "the touch layout's right column is not the drawn one");
    patchedX("dungeon_map_floor_outer_0_x", &native, &drawn);
    Require(drawn - native == kTopScreenWideDungeonMapColumnShift,
            "the floor buttons do not move with the right column");
    patchedX("dungeon_map_panel_x", &native, &drawn);
    Require(native == kTopScreenWideDungeonMapLeftColumnEnd,
            "the touch layout's left column does not end at the panel");

    // PauseDungeonMap_UpdateTouchSelection (0x004435B0) hit-tests, inclusive
    // of both edges (0x0033F428): the Map, Compass and Boss Key at X 10..52
    // (Y 12, 62, 122; 42 high), drawn 40 left (icon R2 10 -> -30), and the
    // five floors at X 264..316 (Y 8 + 46 n; 40 high), drawn 40 right.
    struct Rect {
        float X, Y, W, H, DrawnShift;
    };
    std::vector<Rect> targets;
    for (const float y : {12.0F, 62.0F, 122.0F})
        targets.push_back({10.0F, y, 42.0F, 42.0F, -kTopScreenWideDungeonMapColumnShift});
    for (float y = 8.0F; y <= 192.0F; y += 46.0F)
        targets.push_back({264.0F, y, 52.0F, 40.0F, kTopScreenWideDungeonMapColumnShift});
    const auto inside = [](const Rect& rect, const NativeA32TouchMapping& touch) {
        return touch.X >= rect.X && touch.X <= rect.X + rect.W && touch.Y >= rect.Y &&
               touch.Y <= rect.Y + rect.H;
    };
    const PageDraw dungeonMap{0.0F, 400.0F, kTopScreenWidePageScale, kTopScreenWidePageOffset};
    for (const auto& target : targets) {
        const float centreX = target.X + target.W * 0.5F;
        const float centreY = target.Y + target.H * 0.5F;
        const auto screen = SwitchScreenPoint(dungeonMap, centreX + target.DrawnShift, centreY);
        const auto touch = MapHostPointerToNativeA32Touch(
            screen.X, screen.Y, 1280U, 720U, true, NativeA32TouchPresentation::TopScreenWideDungeonMapPage);
        if (!(touch.Inside && inside(target, touch) && std::abs(touch.X - centreX) <= 1.0F)) {
            std::cerr << "dungeon Map target " << target.X << ',' << target.Y << " drawn at screen " << screen.X
                      << ',' << screen.Y << " -> touch " << touch.X << ',' << touch.Y << '\n';
            Fail("a tap on a dungeon Map item or floor did not land on it");
        }
    }
    // The widened panel next to each column (where the centred page had the
    // columns) and the page tabs keep the panel's touch: no item or floor.
    for (const float pageX : {30.0F, 50.0F, 270.0F, 290.0F}) {
        for (const auto& target : targets) {
            const auto screen = SwitchScreenPoint(dungeonMap, pageX, target.Y + target.H * 0.5F);
            const auto touch = MapHostPointerToNativeA32Touch(
                screen.X, screen.Y, 1280U, 720U, true, NativeA32TouchPresentation::TopScreenWideDungeonMapPage);
            for (const auto& other : targets)
                Require(!inside(other, touch), "a tap on the dungeon Map panel selected an item or a floor");
        }
    }
    for (const float tabX : {96.0F, 160.0F, 224.0F}) {
        const auto screen = SwitchScreenPoint(dungeonMap, tabX, 221.0F);
        const auto touch = MapHostPointerToNativeA32Touch(
            screen.X, screen.Y, 1280U, 720U, true, NativeA32TouchPresentation::TopScreenWideDungeonMapPage);
        Require(touch.Inside && std::abs(touch.X - tabX) <= 1.0F, "a dungeon Map page tab moved");
    }
}

// Host input is published at the CTR's 60 Hz refresh rate, but the native
// pause controller updates every other refresh. Drive the real touch tracker
// and pointer mapper from the renderer's page placement for both update phases.
void TestQuickSwitchMapTapReachesEitherUpdatePhase() {
    struct MapPage {
        PageDraw Draw;
        TopScreenPageLayout Layout;
        NativeA32TouchPresentation Presentation;
    };
    constexpr MapPage pages[]{
        {{40.0F, 320.0F, -1.0F / 160.0F, 1.0F}, TopScreenPageLayout::Centred,
         NativeA32TouchPresentation::TopScreenCentredPage}, // World Map
        {{0.0F, 400.0F, kTopScreenWidePageScale, kTopScreenWidePageOffset}, TopScreenPageLayout::WideDungeonMap,
         NativeA32TouchPresentation::TopScreenWideDungeonMapPage}, // Dungeon Map
    };
    // A left-column item, the panel, a floor, and the Map tab.
    constexpr ScreenPoint points[]{{20, 120}, {160, 120}, {300, 120}, {160, 221}};
    const TopScreenTouchPollContext pageContext{true, false, nullptr, 1280U, 720U, true};
    for (const auto& page : pages) {
        for (const auto& point : points) {
            // Where the page draws the element at native X (both pages put
            // page X 0 at top-screen X 40).
            const float drawnX = TopScreenPageToPresentedX(static_cast<float>(point.X), page.Layout) -
                                 static_cast<float>(kTopScreenCentredPageX);
            const auto screen = SwitchScreenPoint(page.Draw, drawnX, static_cast<float>(point.Y));
            for (unsigned updatePhase = 0U; updatePhase < 2U; ++updatePhase) {
                TopScreenTouchTracker tracker;
                const std::array contact{TopScreenTouchContact{
                    1U, static_cast<float>(screen.X) / 1280.0F,
                    static_cast<float>(screen.Y) / 720.0F}};
                tracker.ObserveSample(contact);
                tracker.ObserveSample({}); // The whole tap happened between polls.
                bool gameSawTap = false;
                for (unsigned refresh = 0U; refresh < 4U; ++refresh) {
                    const auto waiting = ResolveTopScreenTouchPoll(tracker, pageContext, false);
                    Require(waiting.PagePressed == (refresh < 2U),
                            "an intervening host poll consumed or repeated a map tap");
                    const auto result = ResolveTopScreenTouchPoll(tracker, pageContext, true);
                    const auto touch = MapHostPointerToNativeA32Touch(
                        static_cast<int32_t>(result.PageX * 1280.0F),
                        static_cast<int32_t>(result.PageY * 720.0F), 1280U, 720U,
                        result.PagePressed, page.Presentation);
                    Require(touch.Pressed == (refresh < 2U),
                            "a quick map tap did not span exactly two guest refreshes");
                    Require(result.HudButtons == 0U && result.AimDeltaX == 0.0F &&
                                result.AimDeltaY == 0.0F && !result.MenuPressed,
                            "a map tap leaked to gameplay or the host menu");
                    if (refresh % 2U == updatePhase && touch.Pressed) {
                        Require(touch.Inside && std::abs(static_cast<int>(touch.X) - point.X) <= 1 &&
                                    std::abs(static_cast<int>(touch.Y) - point.Y) <= 1,
                                "a map tap did not reach its drawn native touch coordinate");
                        gameSawTap = true;
                    }
                }
                Require(gameSawTap, "the 30 Hz map update missed a quick tap on one refresh phase");
            }
        }
    }
}

// 0.3.2 (SariaUI, handheld): a tap in the pause inventory selected another
// item on Items, Gear and Map. Its routed page was mapped through Single
// Screen's layout. SariaUI's view is stretched over the window like the
// scene with its clip X divided by the widescreen factor
// (Fast::Oot3d::NarrowGlWideHudProjection): every drawn element's centre must
// reach that element's rectangle.
void TestSariaPauseTapLandsOnTheDrawnElement() {
    using namespace SariaPause;
    const auto layout = DefaultLayout();
    for (const auto [width, height] : std::array<std::array<uint32_t, 2>, 2>{{{1280U, 720U}, {1920U, 1080U}}}) {
        const float factor = Fast::Oot3d::GlWidescreenFactor(width, height);
        const auto screen = [&](std::array<float, 2> top) {
            const float clip = (top[0] - 200.0F) / 200.0F / factor;
            return ScreenPoint{static_cast<int32_t>((1.0F + clip) * 0.5F * static_cast<float>(width)),
                               static_cast<int32_t>(top[1] * static_cast<float>(height) / 240.0F)};
        };
        for (const auto page : {TouchPage::Items, TouchPage::Gear, TouchPage::WorldMap, TouchPage::DungeonMap}) {
            const NativeA32TouchView view{NativeA32TouchPresentation::TopScreenCentredPage,
                                          TouchView{page, &layout, {}, page == TouchPage::DungeonMap ? 0b01101U : 0U}};
            const auto elements = PageTouchElements(*view.Saria);
            unsigned singleScreenHits = 0U;
            for (unsigned i = 0; i < elements.Count; ++i) {
                const auto& e = elements.Items[i];
                const auto& r = e.Native;
                const auto centre = DrawnTouchPoint(e, r.X + r.Width * 0.5F, r.Y + r.Height * 0.5F, *view.Saria);
                // Back's card is posed off the screen.
                if (centre[1] >= 240.0F) continue;
                const auto point = screen(centre);
                const auto touch = MapHostPointerToNativeA32Touch(point.X, point.Y, width, height, true, view);
                if (!(touch.Inside && touch.Pressed && r.Contains(touch.X, touch.Y))) {
                    std::cerr << "SariaUI page " << unsigned(page) << " element " << i << " (" << r.X << ',' << r.Y
                              << ") drawn at screen " << point.X << ',' << point.Y << " -> touch " << touch.X << ','
                              << touch.Y << '\n';
                    Fail("a SariaUI tap on a drawn pause element missed its rectangle");
                }
                // What the touch used before: Single Screen's layout of the page.
                const auto single = MapHostPointerToNativeA32Touch(
                    point.X, point.Y, width, height, true,
                    page == TouchPage::Items        ? NativeA32TouchPresentation::TopScreenWideItemsPage
                    : page == TouchPage::DungeonMap ? NativeA32TouchPresentation::TopScreenWideDungeonMapPage
                                                    : NativeA32TouchPresentation::TopScreenCentredPage);
                singleScreenHits += single.Inside && r.Contains(single.X, single.Y) ? 1U : 0U;
            }
            Require(singleScreenHits * 4U < elements.Count, "Single Screen's page layout found SariaUI's elements");
        }
    }
    // No SariaUI page: the presentation's mapping, unchanged.
    for (const auto presentation : {NativeA32TouchPresentation::NativeLowerScreen320x240,
                                    NativeA32TouchPresentation::TopScreenCentredPage,
                                    NativeA32TouchPresentation::TopScreenWideItemsPage,
                                    NativeA32TouchPresentation::TopScreenWideDungeonMapPage}) {
        for (int32_t x = 0; x < 1280; x += 37) {
            const auto viaView = MapHostPointerToNativeA32Touch(x, 400, 1280U, 720U, true,
                                                                NativeA32TouchView{presentation, std::nullopt});
            const auto direct = MapHostPointerToNativeA32Touch(x, 400, 1280U, 720U, true, presentation);
            Require(viaView.X == direct.X && viaView.Y == direct.Y && viaView.Inside == direct.Inside &&
                        viaView.Pressed == direct.Pressed,
                    "without SariaUI the touch view changed Single Screen's mapping");
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string_view(argv[1]) == "--emit-mouse-aim") {
        EmitMouseAimTimeline(argv[2], argv[3]);
        return 0;
    }
    Require(argc == 1, "usage: [--emit-mouse-aim FILE pitch|yaw]");
    TestShoulderMappings();
    TestSwitchPageTouchLandsOnTheTappedElement();
    TestSwitchPadSample();
    TestSidewaysJoyCon();
    TestSidewaysJoyConDpadSides();
    TestSplitScreenSeatButtons();
    TestSwitchDungeonMapTapLandsOnTheDrawnColumns();
    TestQuickSwitchMapTapReachesEitherUpdatePhase();
    TestSariaPauseTapLandsOnTheDrawnElement();
    const auto mousePreset = NativeControlPreset(NativeControlProfile::KeyboardMouse);
    const auto controllerPreset = NativeControlPreset(NativeControlProfile::Controller);
    Require(mousePreset.NativeAimSource == NativeMotionSource::Mouse &&
            mousePreset.FreeCameraSource == NativeMotionSource::Mouse && mousePreset.CaptureMouseInGameplay,
            "keyboard/mouse preset must use mouse for aim and free camera");
    Require(controllerPreset.NativeAimSource == NativeMotionSource::Automatic &&
            controllerPreset.FreeCameraSource == NativeMotionSource::RightStick,
            "controller preset must discover aiming sensors without changing free camera");
    NativeControlHostInputState controllerMotion;
    controllerMotion.RightStickX = 28000;
    controllerMotion.ControllerMotion.GyroscopeValid = true;
    controllerMotion.ControllerMotion.GyroscopeDegreesPerSecond = {-90, 0, -90};
    const auto controllerMapped = MapNativeControlInput(controllerPreset, controllerMotion);
    controllerMotion.ControllerMotion = {};
    const auto withoutSensor = MapNativeControlInput(controllerPreset, controllerMotion);
    Require(controllerMapped.CStick.X > 0 && controllerMapped.CStick.X == withoutSensor.CStick.X &&
            controllerMapped.Hid.GyroscopeDegreesPerSecond[0] < -89.0F &&
            std::abs(controllerMapped.Hid.GyroscopeDegreesPerSecond[1]) > 1.0F,
            "controller preset must combine stick and gyro in aim, but not in camera");
    controllerMotion.RightStickX = 0;
    controllerMotion.ControllerMotion.GyroscopeValid = true;
    controllerMotion.ControllerMotion.AccelerometerValid = true;
    controllerMotion.ControllerMotion.GyroscopeDegreesPerSecond = {-12, 23, 5};
    controllerMotion.ControllerMotion.Accelerometer = {0.1F, -0.95F, 0.2F};
    const auto automaticMotion = MapNativeControlInput(controllerPreset, controllerMotion);
    Require(automaticMotion.Hid.GyroscopeDegreesPerSecond == controllerMotion.ControllerMotion.GyroscopeDegreesPerSecond &&
            automaticMotion.Hid.Accelerometer == controllerMotion.ControllerMotion.Accelerometer &&
            automaticMotion.CStick.X == 0 && automaticMotion.CStick.Y == 0,
            "factory controller preset requires manual setup/calibration for motion aiming");
    auto explicitStick = controllerPreset;
    explicitStick.NativeAimSource = NativeMotionSource::RightStick;
    Require(MapNativeControlInput(explicitStick, controllerMotion).Hid.GyroscopeDegreesPerSecond == std::array<float, 3>{},
            "automatic motion overrides explicit stick-only choice");
    const auto defaults = NativeControlDefaults();
    Require(defaults.ControllerEnabled && defaults.KeyboardEnabled && defaults.MouseEnabled &&
                defaults.MovementStick == NativeAnalogStick::Left &&
                defaults.NativeAimSource == NativeMotionSource::Automatic &&
                defaults.FreeCameraSource == NativeMotionSource::Automatic &&
                defaults.PreferredControllerGuid.empty(),
            "fresh-install controls must accept all devices without a device-specific GUID");
    NativeControlHostInputState defaultGamepad;
    defaultGamepad.LeftStickX = 32767;
    defaultGamepad.RightStickY = 32767;
    const auto mappedDefaultGamepad = MapNativeControlInput(defaults, defaultGamepad);
    Require(mappedDefaultGamepad.Hid.CirclePadX == 154 && mappedDefaultGamepad.CStick.Y == 154,
            "fresh-install defaults discarded controller movement or camera axes");
    const auto keyboardMouse =
        NativeControlPreset(NativeControlProfile::KeyboardMouse);
    Require(keyboardMouse.Profile ==
                NativeControlProfile::KeyboardMouse &&
                keyboardMouse.KeyboardEnabled &&
                keyboardMouse.MouseEnabled &&
                keyboardMouse.Bindings[static_cast<size_t>(
                    NativeControlAction::MoveForward)]
                        .KeyboardPrimary == NativeKeyboardKey::W &&
                keyboardMouse.Bindings[static_cast<size_t>(
                    NativeControlAction::A)]
                        .Mouse == NativeMouseButton::Left,
            "keyboard/mouse preset lost its canonical bindings");

    std::size_t nativeDigitalActions = 0;
    std::size_t nativeTouchShortcuts = 0;
    for (std::size_t index = 0; index < kNativeControlActionCount; ++index) {
        const auto action = static_cast<NativeControlAction>(index);
        ThreeDsRecomp::Input::DigitalControl control;
        if (MapNativeControlActionToThreeDsControl(action, &control)) {
            ++nativeDigitalActions;
            Require(ThreeDsRecomp::Input::NativeRouteFor(control).Channel !=
                        ThreeDsRecomp::Input::NativeChannelKind::None,
                    "an OoT3D binding targets no native 3DS channel");
            NativeControlHostInputState host;
            host.Actions[index] = true;
            auto frame = MapNativeControlInput(keyboardMouse, host);
            ApplyNativeControlShortcutTouch(host, frame);
            Require(!frame.Hid.TouchPressed,
                    "a regular native control became a title shortcut");
            continue;
        }

        ++nativeTouchShortcuts;
        NativeControlHostInputState host;
        host.Actions[index] = true;
        const auto page = ResolveNativeControlPageShortcut(host);
        auto frame = MapNativeControlInput(keyboardMouse, host);
        Require(!frame.Hid.TouchPressed,
                "a title shortcut bypassed its native touch adapter");
        ApplyNativeControlShortcutTouch(host, frame);
        const auto expected = MapTopScreenPageShortcutToNativeTouch(page);
        Require(page != NativeA32TopScreenPage::None && expected.Pressed &&
                    frame.Hid.TouchPressed && frame.Hid.TouchX == expected.X &&
                    frame.Hid.TouchY == expected.Y,
                "an OoT3D convenience binding did not synthesize native touch");
    }
    Require(nativeDigitalActions ==
                ThreeDsRecomp::Input::kDigitalControlCount &&
                nativeTouchShortcuts == 3U,
            "OoT3D actions are duplicated or missing from native routes");

    NativeControlHostInputState mappedHost;
    mappedHost.Actions[static_cast<size_t>(
        NativeControlAction::MoveForward)] = true;
    mappedHost.Actions[static_cast<size_t>(
        NativeControlAction::MoveRight)] = true;
    mappedHost.Actions[static_cast<size_t>(NativeControlAction::A)] = true;
    mappedHost.Actions[static_cast<size_t>(
        NativeControlAction::Start)] = true;
    mappedHost.MouseDeltaX = 2;
    mappedHost.MouseDeltaY = -1;
    mappedHost.SamplePeriodSeconds = 0.01;
    const auto mappedKeyboardMouse =
        MapNativeControlInput(keyboardMouse, mappedHost);
    Require(mappedKeyboardMouse.Hid.CirclePadX == 154 &&
                mappedKeyboardMouse.Hid.CirclePadY == 154 &&
                (mappedKeyboardMouse.Hid.Buttons &
                 NativeA32HidButtonMask(NativeA32HidButton::A)) != 0U &&
                (mappedKeyboardMouse.Hid.Buttons &
                 NativeA32HidButtonMask(NativeA32HidButton::Start)) != 0U &&
                mappedKeyboardMouse.CStick.X == 8 &&
                mappedKeyboardMouse.CStick.Y == 4 &&
                mappedKeyboardMouse.CStick.Kind ==
                    NativeFreeCameraInputKind::Relative &&
                mappedKeyboardMouse.Hid.GyroscopeValid &&
                std::abs(
                    mappedKeyboardMouse.Hid
                        .GyroscopeDegreesPerSecond[0] +
                    35.0F) < 0.001F &&
                std::abs(
                    mappedKeyboardMouse.Hid
                        .GyroscopeDegreesPerSecond[1] +
                    70.0F) < 0.001F,
            "keyboard/mouse profile did not map movement, buttons and "
            "native gyro units");

    auto controllerConfig =
        NativeControlPreset(NativeControlProfile::Controller);
    controllerConfig.GyroscopeBiasDegreesPerSecond =
        {1.0F, 2.0F, 3.0F};
    NativeControlHostInputState controllerHost;
    controllerHost.LeftStickX = 32767;
    controllerHost.RightStickY = 32767;
    controllerHost.ControllerMotion.GyroscopeDegreesPerSecond =
        {11.0F, 22.0F, 33.0F};
    controllerHost.ControllerMotion.GyroscopeValid = true;
    controllerHost.ControllerMotion.Accelerometer =
        {0.25F, -0.9F, 0.1F};
    controllerHost.ControllerMotion.AccelerometerValid = true;
    const auto mappedController =
        MapNativeControlInput(controllerConfig, controllerHost);
    Require(mappedController.Hid.CirclePadX == 154 &&
                mappedController.CStick.Y == 154 &&
                mappedController.Hid.GyroscopeValid &&
                mappedController.Hid.AccelerometerValid &&
                std::abs(
                    mappedController.Hid.GyroscopeDegreesPerSecond[0] -
                    -170.0F) < 0.001F &&
                std::abs(
                    mappedController.Hid.GyroscopeDegreesPerSecond[2] -
                    (20.0F * std::sin(3.14159265358979323846 / 120.0) +
                     30.0F * std::cos(3.14159265358979323846 / 120.0))) < 0.001F,
            "automatic controller profile did not compose calibrated motion with C-stick");
    auto motionOnlyControllerHost = controllerHost;
    motionOnlyControllerHost.RightStickY = 0;
    auto automaticControllerConfig = controllerConfig;
    automaticControllerConfig.NativeAimSource = NativeMotionSource::Automatic;
    const auto mappedControllerMotion =
        MapNativeControlInput(automaticControllerConfig, motionOnlyControllerHost);
    Require(mappedControllerMotion.Hid.GyroscopeValid &&
                mappedControllerMotion.Hid.AccelerometerValid &&
                std::abs(mappedControllerMotion.Hid
                             .GyroscopeDegreesPerSecond[0] -
                         10.0F) < 0.001F &&
                std::abs(mappedControllerMotion.Hid
                             .GyroscopeDegreesPerSecond[2] -
                         30.0F) < 0.001F,
            "automatic controller profile lost calibrated motion fallback");

    auto rightStickAimConfig = controllerConfig;
    rightStickAimConfig.NativeAimSource = NativeMotionSource::RightStick;
    rightStickAimConfig.LookStickDeadZonePercent = 0;
    rightStickAimConfig.RightStickAimMaximumDegreesPerSecond = 180.0F;
    NativeControlHostInputState rightStickAimHost;
    rightStickAimHost.RightStickX = 32767;
    rightStickAimHost.RightStickY = 32767;
    const auto transformedRightStickAim = MapNativeControlInput(
        rightStickAimConfig, rightStickAimHost,
        {.RightStickScale = 2.0F, .RightStickInvertX = true});
    Require(transformedRightStickAim.Hid.GyroscopeValid &&
                std::abs(transformedRightStickAim.Hid
                             .GyroscopeDegreesPerSecond[0] +
                         360.0F) < 0.001F &&
                transformedRightStickAim.Hid.GyroscopeDegreesPerSecond[1] > 0.0F &&
                std::abs(std::hypot(transformedRightStickAim.Hid.GyroscopeDegreesPerSecond[1],
                                    transformedRightStickAim.Hid.GyroscopeDegreesPerSecond[2]) -
                         360.0F) < 0.001F,
            "profile transform did not scale and invert right-stick aim");
    auto smoothedRightStickConfig = rightStickAimConfig;
    smoothedRightStickConfig.FreeCameraSource = NativeMotionSource::RightStick;
    NativeRightStickProfileState rightStickState;
    NativeAimProfileTransform smoothingTransform;
    smoothingTransform.RightStickSmoothingCoefficient = 0.5F;
    const auto firstSmoothedFrame = MapNativeControlInput(
        smoothedRightStickConfig, rightStickAimHost, smoothingTransform,
        &rightStickState, true);
    const auto heldSmoothedFrame = MapNativeControlInput(
        smoothedRightStickConfig, rightStickAimHost, smoothingTransform,
        &rightStickState, false);
    const auto secondSmoothedFrame = MapNativeControlInput(
        smoothedRightStickConfig, rightStickAimHost, smoothingTransform,
        &rightStickState, true);
    Require(firstSmoothedFrame.CStick.X == 154 &&
                heldSmoothedFrame.CStick.X == 154 &&
                secondSmoothedFrame.CStick.X == 154 &&
                std::abs(std::hypot(firstSmoothedFrame.Hid.GyroscopeDegreesPerSecond[1],
                                    firstSmoothedFrame.Hid.GyroscopeDegreesPerSecond[2]) -
                         90.0F) < 0.001F,
            "C-stick aiming smoothing contaminated free-camera input");

    NativeControlHostInputState fastMouseHost;
    fastMouseHost.MouseDeltaX = 100;
    const auto fastMouseFrame = MapNativeControlInput(
        keyboardMouse, fastMouseHost);
    Require(fastMouseFrame.CStick.X == 400 &&
                fastMouseFrame.CStick.Kind ==
                    NativeFreeCameraInputKind::Relative,
            "relative free-camera mouse input was clamped as an analog stick");
    NativeFreeCameraInputAccumulator freeCameraInput;
    freeCameraInput.Observe(
        {12, -7, NativeFreeCameraInputKind::Relative});
    freeCameraInput.Observe(
        {0, 0, NativeFreeCameraInputKind::Relative});
    freeCameraInput.Observe(
        {5, 3, NativeFreeCameraInputKind::Relative});
    const auto retainedMouseInput = freeCameraInput.Consume();
    Require(retainedMouseInput.X == 17 && retainedMouseInput.Y == -4 &&
                retainedMouseInput.Kind ==
                    NativeFreeCameraInputKind::Relative &&
                freeCameraInput.Peek().X == 0 &&
                freeCameraInput.Peek().Y == 0 &&
                freeCameraInput.RelativeSamplesObserved() == 2U &&
                freeCameraInput.RelativeSamplesConsumed() == 1U,
            "relative free-camera input was lost before camera consumption");
    freeCameraInput.Observe(
        {80, -40, NativeFreeCameraInputKind::Absolute});
    const auto heldAnalogInput = freeCameraInput.Consume();
    Require(heldAnalogInput.X == 80 && heldAnalogInput.Y == -40 &&
                freeCameraInput.Peek().X == 80 &&
                freeCameraInput.Peek().Y == -40,
            "held analog free-camera input was consumed as a mouse delta");
    Require(ResolveNativeGameplayMouseOwnership(false, false, true, true) &&
                !ResolveNativeGameplayMouseOwnership(true, false, true,
                                                     true) &&
                !ResolveNativeGameplayMouseOwnership(false, true, true,
                                                     true),
            "gameplay mouse ownership did not respect frontend and host GUI");
    const auto unchangedPhysicalMotion = MapNativeControlInput(
        automaticControllerConfig, motionOnlyControllerHost,
        {.RightStickScale = 2.0F,
         .RightStickInvertX = true,
         .RightStickInvertY = true});
    Require(std::abs(unchangedPhysicalMotion.Hid
                         .GyroscopeDegreesPerSecond[0] -
                     10.0F) < 0.001F &&
                std::abs(unchangedPhysicalMotion.Hid
                             .GyroscopeDegreesPerSecond[2] -
                         30.0F) < 0.001F,
            "right-stick profile transform contaminated physical motion");

    std::string serializedControls;
    std::string controlsError;
    controllerConfig.PreferredControllerGuid = "test-pad";
    controllerConfig.PreferredControllerSerial = "aa01";
    Require(SerializeNativeControlConfigText(
                controllerConfig, &serializedControls, &controlsError),
            controlsError);
    NativeControlConfig parsedControls;
    Require(ParseNativeControlConfigText(
                R"({"schema":"oot3d_native_controls_v1","profile":"controller","controller_guid":"legacy"})",
                &parsedControls, &controlsError) &&
                parsedControls.PreferredControllerGuid == "legacy" &&
                parsedControls.PreferredControllerSerial.empty(),
            "legacy GUID-only configuration did not load");
    Require(ParseNativeControlConfigText(
                serializedControls, &parsedControls, &controlsError) &&
                parsedControls.Profile ==
                    NativeControlProfile::Controller &&
                parsedControls.PreferredControllerGuid == "test-pad" &&
                parsedControls.PreferredControllerSerial == "aa01" &&
                parsedControls.GyroscopeBiasDegreesPerSecond ==
                    controllerConfig.GyroscopeBiasDegreesPerSecond,
            "native control JSON did not round-trip");
    for (const auto& config : {defaults, keyboardMouse}) {
        Require(SerializeNativeControlConfigText(config, &serializedControls, &controlsError) &&
                    ParseNativeControlConfigText(serializedControls, &parsedControls, &controlsError) &&
                    parsedControls == config,
                "control persistence changed combined defaults or an explicit keyboard-only preference");
    }
    // Touch drag aim: files from before it get the defaults (on, 0.14
    // deg/px); a changed setting round-trips; out-of-range is rejected.
    Require(ParseNativeControlConfigText(
                R"({"schema":"oot3d_native_controls_v1","profile":"controller","aim":{"source":"automatic","invert_x":true}})",
                &parsedControls, &controlsError) &&
                parsedControls.TouchAimEnabled &&
                parsedControls.TouchAimDegreesPerPixel == 0.14F &&
                parsedControls.NativeAimInvertX,
            "an aim block without touch keys did not get the touch defaults");
    {
        auto touchConfig = controllerConfig;
        touchConfig.TouchAimEnabled = false;
        touchConfig.TouchAimDegreesPerPixel = 0.3F;
        Require(SerializeNativeControlConfigText(touchConfig, &serializedControls, &controlsError) &&
                    serializedControls.find("\"touch_enabled\": false") != std::string::npos &&
                    ParseNativeControlConfigText(serializedControls, &parsedControls, &controlsError) &&
                    !parsedControls.TouchAimEnabled &&
                    parsedControls.TouchAimDegreesPerPixel == 0.3F,
                "touch aim settings did not round-trip");
        touchConfig.TouchAimDegreesPerPixel = 0.0F;
        Require(!ValidateNativeControlConfig(touchConfig, &controlsError),
                "a zero touch sensitivity was accepted");
        const auto mapped = [&](float deltaX) {
            NativeControlHostInputState host;
            host.SamplePeriodSeconds = 1.0 / 30.0;
            host.TouchAimDeltaX = deltaX;
            return MapNativeControlInput(controllerConfig, host)
                .Hid.GyroscopeDegreesPerSecond[1];
        };
        Require(std::abs(mapped(50.0F) + 210.0F) < 0.1F && mapped(0.0F) == 0.0F,
                "a touch drag did not reach the automatic aim at 0.14 deg/px");
    }
    // The gyro's Joy-Con of a detached pair: right when absent (files from
    // before it), left round-trips, an unknown name is refused.
    Require(ParseNativeControlConfigText(
                R"({"schema":"oot3d_native_controls_v1","profile":"controller","aim":{"source":"automatic"}})",
                &parsedControls, &controlsError) &&
                parsedControls.GyroJoyCon == NativeGyroJoyCon::Right && defaults.GyroJoyCon == NativeGyroJoyCon::Right,
            "the gyro's Joy-Con did not default to the right one");
    {
        auto leftConfig = controllerConfig;
        leftConfig.GyroJoyCon = NativeGyroJoyCon::Left;
        Require(SerializeNativeControlConfigText(leftConfig, &serializedControls, &controlsError) &&
                    serializedControls.find("\"gyro_joycon\": \"left\"") != std::string::npos &&
                    ParseNativeControlConfigText(serializedControls, &parsedControls, &controlsError) &&
                    parsedControls.GyroJoyCon == NativeGyroJoyCon::Left,
                "the gyro's Joy-Con did not round-trip");
        Require(!ParseNativeControlConfigText(
                    R"({"schema":"oot3d_native_controls_v1","profile":"controller","aim":{"source":"automatic","gyro_joycon":"middle"}})",
                    &parsedControls, &controlsError),
                "an unknown gyro Joy-Con was accepted");
    }

    Require(ParseNativeControlConfigText(
                R"({"schema":"oot3d_native_controls_v1","profile":"controller","free_camera":{"source":"controller_motion","motion_sensitivity":4}})",
                &parsedControls, &controlsError) &&
                parsedControls.FreeCameraSource == NativeMotionSource::RightStick,
            "legacy motion camera profile was not migrated");
    parsedControls.FreeCameraSource = NativeMotionSource::ControllerAccelerometer;
    NativeControlConfigRuntime migratedCamera({}, parsedControls);
    Require(migratedCamera.Snapshot().Config.FreeCameraSource == NativeMotionSource::RightStick &&
                migratedCamera.Preview(parsedControls, &controlsError) &&
                migratedCamera.Snapshot().Config.FreeCameraSource == NativeMotionSource::RightStick &&
                SerializeNativeControlConfigText(parsedControls, &serializedControls, &controlsError) &&
                serializedControls.find("motion_sensitivity") == std::string::npos,
            "programmatic camera profile or serialization retained motion routing");

    RequireTouch(MapHostPointerToNativeA32Touch(160, 0, 1280, 720, true),
                 true, true, 0, 0,
                 "720p presentation origin did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(1119, 719, 1280, 720, true),
                 true, true, 319, 239,
                 "720p presentation extent did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(640, 360, 1280, 720, true),
                 true, true, 160, 120,
                 "720p presentation center did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(159, 360, 1280, 720, true),
                 false, false, 0, 0,
                 "left pillarbox accepted a native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(1120, 360, 1280, 720, true),
                 false, false, 0, 0,
                 "right pillarbox accepted a native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(1920, 1080, 3840, 2160, true),
                 true, true, 160, 120,
                 "4K presentation center did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(799, 599, 800, 600, true),
                 true, true, 319, 239,
                 "4:3 presentation extent did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(33, 350, 1000, 700, true),
                 false, false, 0, 0,
                 "fractional left pillarbox accepted a native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(34, 350, 1000, 700, true),
                 true, true, 0, 120,
                 "fractional presentation origin did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(966, 699, 1000, 700, true),
                 true, true, 319, 239,
                 "fractional presentation extent did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(967, 350, 1000, 700, true),
                 false, false, 0, 0,
                 "fractional right pillarbox accepted a native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(960, 540, 1920, 1080, false),
                 true, false, 160, 120,
                 "released pointer did not preserve its mapped position");
    RequireTouch(MapHostPointerToNativeA32Touch(0, 0, 0, 1080, true), false,
                 false, 0, 0,
                 "invalid host extent accepted a native touch");
    // The lower-screen tab centres, where a centred page draws them
    // (top-screen X + 40, three pixels per native pixel at 720p).
    const auto topScreenPresentation =
        NativeA32TouchPresentation::TopScreenCentredPage;
    RequireTouch(MapHostPointerToNativeA32Touch(
                     448, 663, 1280, 720, true, topScreenPresentation),
                 true, true, 96, 221,
                 "widescreen TopScreen Gear target did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(
                     640, 663, 1280, 720, true, topScreenPresentation),
                 true, true, 160, 221,
                 "widescreen TopScreen Map target did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(
                     832, 663, 1280, 720, true, topScreenPresentation),
                 true, true, 224, 221,
                 "widescreen TopScreen Items target did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(
                     349, 643, 1024, 768, true, topScreenPresentation),
                 true, true, 96, 221,
                 "4:3 TopScreen Gear target did not map to native touch");
    RequireTouch(MapHostPointerToNativeA32Touch(
                     512, 76, 1024, 768, true, topScreenPresentation),
                 false, false, 0, 0,
                 "TopScreen letterbox accepted a native touch");
    RequireTouch(MapTopScreenPageShortcutToNativeTouch(
                     NativeA32TopScreenPage::Gear),
                 true, true, 96, 221,
                 "Gear shortcut did not preserve the native touch target");
    RequireTouch(MapTopScreenPageShortcutToNativeTouch(
                     NativeA32TopScreenPage::Map),
                 true, true, 160, 221,
                 "Map shortcut did not preserve the native touch target");
    RequireTouch(MapTopScreenPageShortcutToNativeTouch(
                     NativeA32TopScreenPage::Items),
                 true, true, 224, 221,
                 "Items shortcut did not preserve the native touch target");
    RequireTouch(MapTopScreenPageShortcutToNativeTouch(
                     NativeA32TopScreenPage::None),
                 false, false, 0, 0,
                 "inactive page shortcut synthesized a touch");
    Require(IsTopScreenStartRoutingMode(0U) &&
                !IsTopScreenStartRoutingMode(1U) &&
                !IsTopScreenStartRoutingMode(2U),
            "TopScreen START routing must leave the title demo's START alone");
    Require(IsTopScreenGameplayInputMode(0U) &&
                IsTopScreenGameplayInputMode(1U) &&
                !IsTopScreenGameplayInputMode(2U) &&
                !IsTopScreenGameplayInputMode(UINT32_MAX),
            "TopScreen gameplay input mode gate drifted");

    NativeA32PolledButtonLatch heldStart;
    ObserveNativeA32PolledButton(true, heldStart);
    Require(ResolveNativeA32PolledButton(true, heldStart) &&
                !heldStart.PendingPressed &&
                heldStart.ObservedPresses == 1U &&
                heldStart.RecoveredShortPresses == 0U,
            "held host START did not reach its first guest refresh");
    Require(ResolveNativeA32PolledButton(true, heldStart),
            "held host START became a one-refresh pulse");
    ObserveNativeA32PolledButton(false, heldStart);
    Require(!ResolveNativeA32PolledButton(false, heldStart),
            "released host START remained asserted");

    NativeA32PolledButtonLatch shortStart;
    ObserveNativeA32PolledButton(true, shortStart);
    ObserveNativeA32PolledButton(false, shortStart);
    Require(ResolveNativeA32PolledButton(false, shortStart) &&
                !shortStart.PendingPressed &&
                shortStart.ObservedPresses == 1U &&
                shortStart.RecoveredShortPresses == 1U,
            "START tap between guest refreshes was lost");
    Require(!ResolveNativeA32PolledButton(false, shortStart),
            "recovered short START tap was delivered more than once");

    NativeA32InputFrame defaultStart;
    TopScreenStartRoutingState startRouting;
    defaultStart.Hid.Buttons =
        NativeA32HidButtonMask(NativeA32HidButton::Start);
    ApplyTopScreenStartRouting(defaultStart, false, false, false, true,
                               startRouting);
    Require(defaultStart.Hid.Buttons ==
                NativeA32HidButtonMask(NativeA32HidButton::Start) &&
                !defaultStart.Hid.TouchPressed &&
                !startRouting.OpenGestureHeld &&
                !startRouting.CloseGestureHeld,
            "default profile did not preserve native START");
    startRouting = {};

    Require(ResolveNativeA32TouchInputEnabled(false, true, false, false),
            "default profile ignored native touch ownership");
    Require(!ResolveNativeA32TouchInputEnabled(true, true, false, false),
            "TopScreen gameplay inherited broad native touch ownership");
    Require(ResolveNativeA32TouchInputEnabled(true, true, true, false) &&
                ResolveNativeA32TouchInputEnabled(true, true, false, true),
            "TopScreen did not retain frontend or pause-page touch ownership");

    // TopScreen 2.1.1 reopens the last page that owned the pause UI
    // (005E21C8): Items first, then Gear, then Map; other states keep it.
    {
        TopScreenStartRoutingState pageMemory;
        const auto opened = [&](bool items, bool gear, bool map) {
            ObserveTopScreenStartRoutingPage(items, gear, map, pageMemory);
            NativeA32InputFrame start;
            start.Hid.Buttons = NativeA32HidButtonMask(NativeA32HidButton::Start);
            ReleaseTopScreenStartRoutingLatch(false, pageMemory);
            ApplyTopScreenStartRouting(start, true, true, false, true, pageMemory);
            Require(pageMemory.OpenRequested && !start.Hid.TouchPressed,
                    "START did not capture a request without synthetic touch");
            return pageMemory.LastPage;
        };
        Require(opened(false, false, false) == NativeA32TopScreenPage::Items &&
                    opened(false, true, false) == NativeA32TopScreenPage::Gear &&
                    opened(false, false, false) == NativeA32TopScreenPage::Gear &&
                    opened(false, false, true) == NativeA32TopScreenPage::Map &&
                    opened(true, true, true) == NativeA32TopScreenPage::Items,
                "TopScreen START did not reopen the last native pause page");
    }

    NativeA32InputFrame gameplayStart;
    gameplayStart.Hid.Buttons =
        NativeA32HidButtonMask(NativeA32HidButton::A) |
        NativeA32HidButtonMask(NativeA32HidButton::Start);
    ApplyTopScreenStartRouting(gameplayStart, true, true, false, false,
                               startRouting);
    Require(gameplayStart.Hid.Buttons ==
                (NativeA32HidButtonMask(NativeA32HidButton::A) |
                 NativeA32HidButtonMask(NativeA32HidButton::Start)) &&
                !gameplayStart.Hid.TouchPressed &&
                !startRouting.OpenGestureHeld &&
                !startRouting.CloseGestureHeld,
            "presentation-only frame consumed TopScreen gameplay START");

    ApplyTopScreenStartRouting(gameplayStart, true, true, false, true,
                               startRouting);
    Require(gameplayStart.Hid.Buttons ==
                NativeA32HidButtonMask(NativeA32HidButton::A) &&
                !gameplayStart.Hid.TouchPressed &&
                startRouting.OpenRequested &&
                startRouting.OpenGestureHeld &&
                !startRouting.CloseGestureHeld,
            "TopScreen gameplay START did not request the last page");

    NativeA32InputFrame continuedOpeningStart;
    continuedOpeningStart.Hid.Buttons =
        NativeA32HidButtonMask(NativeA32HidButton::Start);
    ApplyTopScreenStartRouting(continuedOpeningStart, true, true, false, true,
                               startRouting);
    Require(continuedOpeningStart.Hid.Buttons == 0U &&
                !continuedOpeningStart.Hid.TouchPressed &&
                !startRouting.OpenRequested &&
                startRouting.OpenGestureHeld &&
                !startRouting.CloseGestureHeld,
            "held opening START repeated its request or synthesized touch");

    NativeA32InputFrame heldOpeningStart;
    heldOpeningStart.Hid.Buttons =
        NativeA32HidButtonMask(NativeA32HidButton::Start);
    ApplyTopScreenStartRouting(heldOpeningStart, true, false, false, true,
                               startRouting);
    Require(heldOpeningStart.Hid.Buttons == 0U &&
                !heldOpeningStart.Hid.TouchPressed &&
                startRouting.OpenGestureHeld,
            "transient ownership gap duplicated TopScreen opening START");

    NativeA32InputFrame stillHeldOpeningStart;
    stillHeldOpeningStart.Hid.Buttons =
        NativeA32HidButtonMask(NativeA32HidButton::Start);
    ApplyTopScreenStartRouting(stillHeldOpeningStart, true, false, true, true,
                               startRouting);
    Require(stillHeldOpeningStart.Hid.Buttons == 0U &&
                !stillHeldOpeningStart.Hid.TouchPressed &&
                startRouting.OpenGestureHeld,
            "held TopScreen opening START reached the new pause owner");

    NativeA32InputFrame releasedOpeningStart;
    ApplyTopScreenStartRouting(releasedOpeningStart, true, false, true, false,
                               startRouting);
    Require(startRouting.OpenGestureHeld,
            "presentation-only release cleared TopScreen START latch");
    ApplyTopScreenStartRouting(releasedOpeningStart, true, false, true, true,
                               startRouting);
    Require(!startRouting.OpenGestureHeld,
            "TopScreen opening START latch survived release");

    NativeA32InputFrame pauseStart;
    pauseStart.Hid.Buttons =
        NativeA32HidButtonMask(NativeA32HidButton::Start);
    ApplyTopScreenStartRouting(pauseStart, true, false, true, true,
                               startRouting);
    Require(pauseStart.Hid.Buttons ==
                NativeA32HidButtonMask(NativeA32HidButton::Start) &&
                !pauseStart.Hid.TouchPressed,
            "TopScreen pause START did not remain native");

    MarkTopScreenStartCloseGestureConsumed(startRouting);
    NativeA32InputFrame heldClosingStart;
    heldClosingStart.Hid.Buttons =
        NativeA32HidButtonMask(NativeA32HidButton::Start);
    ApplyTopScreenStartRouting(heldClosingStart, true, true, false, true,
                               startRouting);
    Require(heldClosingStart.Hid.Buttons == 0U &&
                !heldClosingStart.Hid.TouchPressed &&
                !startRouting.OpenGestureHeld &&
                startRouting.CloseGestureHeld,
            "held closing START reopened the TopScreen pause page");
    NativeA32InputFrame releasedClosingStart;
    ApplyTopScreenStartRouting(releasedClosingStart, true, true, false, true,
                               startRouting);
    Require(!startRouting.OpenGestureHeld &&
                !startRouting.CloseGestureHeld,
            "closing START latch survived the physical release");

    MarkTopScreenStartOpenGestureConsumed(startRouting);
    ReleaseTopScreenStartRoutingLatch(true, startRouting);
    Require(startRouting.OpenGestureHeld &&
                !startRouting.CloseGestureHeld,
            "poll-rate latch release fired while START was still held");
    ReleaseTopScreenStartRoutingLatch(false, startRouting);
    Require(!startRouting.OpenGestureHeld &&
                !startRouting.CloseGestureHeld,
            "poll-rate latch release ignored the physical release");
    NativeA32InputFrame repressedStart;
    repressedStart.Hid.Buttons =
        NativeA32HidButtonMask(NativeA32HidButton::Start);
    ApplyTopScreenStartRouting(repressedStart, true, true, false, true,
                               startRouting);
    Require(!repressedStart.Hid.TouchPressed && startRouting.OpenRequested &&
                startRouting.OpenGestureHeld &&
                !startRouting.CloseGestureHeld,
            "START re-press after a poll-rate release was swallowed");

    ReleaseTopScreenStartRoutingLatch(false, startRouting);

    // A held START that began outside gameplay does not become a fresh edge.
    {
        TopScreenStartRoutingState route;
        NativeA32InputFrame sample;
        sample.Hid.Buttons = NativeA32HidButtonMask(NativeA32HidButton::Start);
        ApplyTopScreenStartRouting(sample, true, false, false, true, route);
        Require(!route.OpenRequested, "ineligible START requested a page");
        ApplyTopScreenStartRouting(sample, true, true, false, true, route);
        Require(!route.OpenRequested, "held START became an edge on entering gameplay");
        ReleaseTopScreenStartRoutingLatch(false, route);
        sample.Hid.TouchPressed = true;
        sample.Hid.TouchX = 31U;
        sample.Hid.TouchY = 47U;
        ApplyTopScreenStartRouting(sample, true, true, false, true, route);
        Require(route.OpenRequested && sample.Hid.TouchPressed &&
                    sample.Hid.TouchX == 31U && sample.Hid.TouchY == 47U,
                "START changed an independent native touch sample");
        sample.Hid.Buttons = 0U;
        ApplyTopScreenStartRouting(sample, true, true, false, true, route);
        Require(!route.OpenRequested && !route.OpenGestureHeld,
                "short START request or gesture survived its consuming sample");
    }

    // One-screen title: the withheld version choice receives nothing until a
    // START, A or touch press reveals it; that press never reaches the guest.
    {
        const uint32_t start = NativeA32HidButtonMask(NativeA32HidButton::Start);
        const uint32_t a = NativeA32HidButtonMask(NativeA32HidButton::A);
        const uint32_t right = NativeA32HidButtonMask(NativeA32HidButton::DpadRight);
        TopScreenVersionChoiceRevealState reveal;
        NativeA32InputFrame idle;
        idle.Hid.Buttons = right;
        idle.Hid.CirclePadX = 120;
        Require(!ApplyTopScreenVersionChoiceReveal(idle, true, false, reveal) &&
                    idle.Hid.Buttons == 0U && idle.Hid.CirclePadX == 0 &&
                    !reveal.GestureHeld,
                "withheld version choice received navigation");
        NativeA32InputFrame press;
        press.Hid.Buttons = start;
        Require(ApplyTopScreenVersionChoiceReveal(press, true, false, reveal) &&
                    press.Hid.Buttons == 0U && reveal.GestureHeld,
                "START did not reveal the version choice");
        NativeA32InputFrame held;
        held.Hid.Buttons = start | right;
        Require(!ApplyTopScreenVersionChoiceReveal(held, false, false, reveal) &&
                    held.Hid.Buttons == 0U,
                "the revealing START reached the revealed choice");
        NativeA32InputFrame released;
        released.Hid.Buttons = right;
        Require(!ApplyTopScreenVersionChoiceReveal(released, false, false, reveal) &&
                    released.Hid.Buttons == right && !reveal.GestureHeld,
                "input after the revealing release was withheld");
        NativeA32InputFrame confirm;
        confirm.Hid.Buttons = a;
        Require(!ApplyTopScreenVersionChoiceReveal(confirm, false, false, reveal) &&
                    confirm.Hid.Buttons == a,
                "A did not reach the revealed choice");
        TopScreenVersionChoiceRevealState touchReveal;
        NativeA32InputFrame touch;
        touch.Hid.TouchPressed = true;
        touch.Hid.TouchX = 100U;
        Require(ApplyTopScreenVersionChoiceReveal(touch, true, false, touchReveal) &&
                    !touch.Hid.TouchPressed,
                "a touch did not reveal the version choice");
        TopScreenVersionChoiceRevealState aReveal;
        NativeA32InputFrame aPress;
        aPress.Hid.Buttons = a;
        Require(ApplyTopScreenVersionChoiceReveal(aPress, true, false, aReveal) &&
                    aPress.Hid.Buttons == 0U,
                "A did not reveal the version choice");
        // START on the title prompt reaches the game (which brings the panels
        // in) and is the reveal; holding it must not confirm a panel.
        TopScreenVersionChoiceRevealState promptReveal;
        NativeA32InputFrame promptStart;
        promptStart.Hid.Buttons = start;
        Require(ApplyTopScreenVersionChoiceReveal(promptStart, false, true, promptReveal) &&
                    promptStart.Hid.Buttons == start && promptReveal.GestureHeld,
                "START on the title prompt was not passed and counted as the reveal");
        NativeA32InputFrame promptHeld;
        promptHeld.Hid.Buttons = start;
        Require(!ApplyTopScreenVersionChoiceReveal(promptHeld, false, false, promptReveal) &&
                    promptHeld.Hid.Buttons == 0U,
                "the held prompt START reached the panels");
        NativeA32InputFrame promptIdle;
        promptIdle.Hid.Buttons = right;
        Require(!ApplyTopScreenVersionChoiceReveal(promptIdle, false, true, aReveal) &&
                    promptIdle.Hid.Buttons == right,
                "the title prompt withheld unrelated input");
    }

    const auto path = std::filesystem::temp_directory_path() /
                      "oot3d_native_a32_input_timeline.json";
    const auto controlsPath = std::filesystem::temp_directory_path() /
                              "oot3d_native_controls_test.json";
    std::filesystem::remove(controlsPath);
    {
        NativeControlConfigRuntime runtime(controlsPath, keyboardMouse);
        auto preview = keyboardMouse;
        preview.MouseFreeCameraUnitsPerPixel = 7.0F;
        const auto initialRevision = runtime.Snapshot().Revision;
        Require(runtime.Preview(preview, &controlsError) &&
                    runtime.Snapshot().Revision == initialRevision + 1U &&
                    runtime.Snapshot().Config == preview &&
                    !std::filesystem::exists(controlsPath),
                "control live preview was not isolated from persistence");
        NativeControlDeviceDescriptor calibratedDevice{1, "gyro-pad", "Motion pad", true, true, "unit1", true};
        runtime.ObserveDevices({calibratedDevice});
        runtime.BeginMotionCalibration();
        NativeControlMotionObservation observation;
        observation.GyroscopeDegreesPerSecond = {1.0F, -2.0F, 3.0F};
        observation.GyroscopeValid = true;
        observation.Accelerometer = {0.1F, -0.95F, 0.2F};
        observation.AccelerometerValid = true;
        for (uint32_t sample = 0; sample < 60U; ++sample) {
            runtime.ObserveMotion(observation);
        }
        const auto calibrated = runtime.Snapshot().Config;
        Require(!runtime.CalibrationStatus().Active &&
                    runtime.CalibrationStatus()
                        .LastCalibrationSucceeded &&
                    calibrated.GyroscopeBiasDegreesPerSecond ==
                        observation.GyroscopeDegreesPerSecond &&
                    calibrated.AccelerometerNeutral ==
                        observation.Accelerometer &&
                    std::filesystem::is_regular_file(controlsPath),
                "motion calibration did not average and persist samples");
        Require(calibrated.CalibrationControllerGuid == "gyro-pad" &&
                calibrated.CalibrationControllerSerial == "unit1" &&
                ControlsForDevice(calibrated, &calibratedDevice).GyroscopeBiasDegreesPerSecond ==
                    observation.GyroscopeDegreesPerSecond,
                "calibration was not associated with selected device");
        calibratedDevice.Serial = "unit2";
        Require(ControlsForDevice(calibrated, &calibratedDevice).GyroscopeBiasDegreesPerSecond ==
                    std::array<float, 3>{}, "calibration leaked to another physical controller");
        NativeControlConfig reloaded;
        Require(LoadNativeControlConfig(controlsPath, &reloaded, &controlsError) && reloaded == calibrated,
                "device-scoped calibration round trip");
        runtime.BeginMotionCalibration();
        runtime.ObserveDevices({});
        Require(!runtime.CalibrationStatus().Active && !runtime.CalibrationStatus().Error.empty(),
                "disconnect did not cancel calibration");
        runtime.ObserveDevices({calibratedDevice});
        observation.GyroscopeValid = false;
        runtime.BeginMotionCalibration();
        for (uint32_t sample = 0; sample < 60U; ++sample) runtime.ObserveMotion(observation);
        Require(runtime.Snapshot().Config.GyroscopeBiasDegreesPerSecond == std::array<float, 3>{},
                "partial calibration reused the previous controller's unavailable sensor bias");
        runtime.BeginMotionCalibration();
        Require(runtime.ResetMotionCalibration(&controlsError) && !runtime.CalibrationStatus().Active &&
                runtime.Snapshot().Config.CalibrationControllerGuid.empty(),
                "reset left pending calibration able to overwrite neutral values");
        auto invalidTouch = calibrated;
        invalidTouch.ControllerTouchpadIndex = -1;
        Require(!ValidateNativeControlConfig(invalidTouch, &controlsError), "invalid touchpad index accepted");
    }
    WriteText(path, R"json({
  "schema": "oot3d.native_game.input_timeline.v1",
  "segments": [
    {
      "start_frame": 3,
      "end_frame_exclusive": 6,
      "buttons": ["a", "start"],
      "topscreen_zr": true,
      "circle_x": 1.0,
      "circle_y": -0.5,
      "right_x": 0.25,
      "right_y": -0.75,
      "touch": {"pressed": true, "x": 319, "y": 239}
    },
    {
      "start_frame": 8,
      "end_frame_exclusive": 9,
      "buttons": ["b"]
    }
  ]
})json");

    const auto timeline = NativeA32InputTimeline::LoadFile(path);
    Require(timeline.Enabled() && timeline.SegmentCount() == 2U,
            "valid native input timeline was not loaded");
    Require(timeline.FrameOrigin() ==
                NativeA32InputTimelineFrameOrigin::Guest,
            "legacy timeline did not retain guest-frame origin");
    const auto gap = timeline.Sample(2, 1002);
    Require(gap.Scripted && gap.ScriptSegmentIndex == -1 &&
                gap.Hid.Buttons == 0U,
            "scripted timeline gap did not resolve to neutral input");
    const auto active = timeline.Sample(3, 1003);
    Require(active.ScriptSegmentIndex == 0 &&
                active.Hid.Buttons ==
                    (NativeA32HidButtonMask(NativeA32HidButton::A) |
                     NativeA32HidButtonMask(NativeA32HidButton::Start) |
                     ThreeDsRecomp::Input::ButtonMask(
                         ThreeDsRecomp::Input::Button::Zr)) &&
                active.Hid.CirclePadX == 154 &&
                active.Hid.CirclePadY == -77 &&
                ThreeDsRecomp::Input::IsButtonHeld(
                    active, ThreeDsRecomp::Input::Button::Zr) &&
                !ThreeDsRecomp::Input::IsButtonHeld(
                    active, ThreeDsRecomp::Input::Button::Zl) &&
                active.CStick.X == 39 &&
                active.CStick.Y == -116 &&
                active.Hid.TouchPressed && active.Hid.TouchX == 319U &&
                active.Hid.TouchY == 239U,
            "native input segment payload was decoded incorrectly");

    NativeA32InputDiagnostics diagnostics;
    diagnostics.Observe(gap);
    diagnostics.Observe(active);
    Require(diagnostics.SampledFrameCount == 2U &&
                diagnostics.ScriptedFrameCount == 2U &&
                diagnostics.ActiveSegmentFrameCount == 1U &&
                diagnostics.ButtonFrameCount == 1U &&
                diagnostics.CirclePadFrameCount == 1U &&
                diagnostics.TouchFrameCount == 1U,
            "native input diagnostics did not preserve sampled states");

    WriteText(path, R"json({
  "schema": "oot3d.native_game.input_timeline.v1",
  "frame_origin": "run",
  "segments": [{"start_frame": 3, "end_frame_exclusive": 4,
                "buttons": ["a"]}]
})json");
    const auto runTimeline = NativeA32InputTimeline::LoadFile(path);
    Require(runTimeline.FrameOrigin() ==
                NativeA32InputTimelineFrameOrigin::Run &&
                runTimeline.Sample(3, 2).ScriptSegmentIndex == -1 &&
                runTimeline.Sample(1003, 3).ScriptSegmentIndex == 0,
            "run-relative input timeline used the guest frame");

    WriteText(path, R"json({
      "schema": "oot3d.native_game.input_timeline.v1",
      "segments": [{"start_frame": 0, "end_frame_exclusive": 2,
        "buttons": ["zr", "zl"], "gyroscope_dps": [10, -20, 30],
        "accelerometer_g": [0.5, -1, 0.25]}]
    })json");
    const auto sensorTimeline = NativeA32InputTimeline::LoadFile(path);
    const auto sensorFrame = sensorTimeline.Sample(0, 0);
    Require(ThreeDsRecomp::Input::IsButtonHeld(sensorFrame, ThreeDsRecomp::Input::Button::Zr) &&
            ThreeDsRecomp::Input::IsButtonHeld(sensorFrame, ThreeDsRecomp::Input::Button::Zl),
            "absent legacy TopScreen aliases cleared explicit native shoulder buttons");
    Require(sensorFrame.Hid.GyroscopeValid && sensorFrame.Hid.AccelerometerValid &&
            sensorFrame.Hid.GyroscopeDegreesPerSecond == std::array<float, 3>{10, -20, 30} &&
            sensorFrame.Hid.Accelerometer == std::array<float, 3>{0.5F, -1, 0.25F} &&
            !sensorTimeline.Sample(2, 2).Hid.GyroscopeValid,
            "timeline sensor units or sample lifetime changed");
    WriteText(path, R"json({
      "schema": "oot3d.native_game.input_timeline.v1",
      "segments": [{"start_frame": 0, "end_frame_exclusive": 2, "gyroscope_dps": [1, 2]}]
    })json");
    bool rejectedMotion = false;
    try { static_cast<void>(NativeA32InputTimeline::LoadFile(path)); }
    catch (const std::runtime_error&) { rejectedMotion = true; }
    Require(rejectedMotion, "malformed timeline motion vector was accepted");

    WriteText(path, R"json({
  "schema": "oot3d.native_game.input_timeline.v1",
  "frame_origin": "invalid",
  "segments": [{"start_frame": 0, "end_frame_exclusive": 1}]
})json");
    bool rejectedUnknownOrigin = false;
    try {
        static_cast<void>(NativeA32InputTimeline::LoadFile(path));
    } catch (const std::runtime_error&) {
        rejectedUnknownOrigin = true;
    }
    Require(rejectedUnknownOrigin,
            "unknown native input timeline frame origin was accepted");

    WriteText(path, R"json({
  "schema": "oot3d.native_game.input_timeline.v1",
  "segments": [{"start_frame": 0, "end_frame_exclusive": 1,
                "buttons": ["unknown"]}]
})json");
    bool rejectedUnknownButton = false;
    try {
        static_cast<void>(NativeA32InputTimeline::LoadFile(path));
    } catch (const std::runtime_error&) {
        rejectedUnknownButton = true;
    }
    Require(rejectedUnknownButton, "unknown native HID button was accepted");

    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    std::filesystem::remove(controlsPath, ignored);
    std::cout << "oot3d_native_a32_input_tests: ok\n";
    return 0;
}
