#include "oot3d_native_a32_input.h"
#include "oot3d_top_screen_page_layout.h"

#include "oot3d/renderer/ui_presentation_layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

namespace Oot3dNativeGame {
namespace {

constexpr const char* kInputTimelineSchema =
    "oot3d.native_game.input_timeline.v1";
constexpr double kCirclePadMaximum = 154.0;

struct NativeControlActionRoute {
    bool IsDigital = true;
    ThreeDsRecomp::Input::DigitalControl Digital =
        ThreeDsRecomp::Input::DigitalControl::A;
    NativeA32TopScreenPage Page = NativeA32TopScreenPage::None;
};

using ThreeDsRecomp::Input::DigitalControl;
constexpr std::array<NativeControlActionRoute, kNativeControlActionCount>
    kNativeControlActionRoutes{{
        {true, DigitalControl::CirclePadUp},
        {true, DigitalControl::CirclePadDown},
        {true, DigitalControl::CirclePadLeft},
        {true, DigitalControl::CirclePadRight},
        {true, DigitalControl::A},
        {true, DigitalControl::B},
        {true, DigitalControl::X},
        {true, DigitalControl::Y},
        {true, DigitalControl::L},
        {true, DigitalControl::R},
        {true, DigitalControl::Zl},
        {true, DigitalControl::Zr},
        {true, DigitalControl::Select},
        {true, DigitalControl::Start},
        {true, DigitalControl::DpadUp},
        {true, DigitalControl::DpadDown},
        {true, DigitalControl::DpadLeft},
        {true, DigitalControl::DpadRight},
        {false, DigitalControl::A, NativeA32TopScreenPage::Gear},
        {false, DigitalControl::A, NativeA32TopScreenPage::Map},
        {false, DigitalControl::A, NativeA32TopScreenPage::Items},
        {true, DigitalControl::CStickUp},
        {true, DigitalControl::CStickDown},
        {true, DigitalControl::CStickLeft},
        {true, DigitalControl::CStickRight},
    }};

static_assert(kNativeControlActionRoutes.size() ==
              kNativeControlActionCount);

uint32_t ReadFrame(const nlohmann::json& segment, const char* key) {
    if (!segment.contains(key) || !segment.at(key).is_number_unsigned()) {
        throw std::runtime_error(
            std::string("native input timeline segment requires unsigned ") +
            key);
    }
    const uint64_t value = segment.at(key).get<uint64_t>();
    if (value > std::numeric_limits<uint32_t>::max()) {
        throw std::runtime_error(std::string("native input timeline ") + key +
                                 " exceeds u32 range");
    }
    return static_cast<uint32_t>(value);
}

int16_t ReadCircleAxis(const nlohmann::json& segment, const char* key) {
    if (!segment.contains(key)) {
        return 0;
    }
    if (!segment.at(key).is_number()) {
        throw std::runtime_error(std::string("native input timeline ") + key +
                                 " must be numeric");
    }
    const double value = segment.at(key).get<double>();
    if (!std::isfinite(value) || value < -1.0 || value > 1.0) {
        throw std::runtime_error(std::string("native input timeline ") + key +
                                 " must be in [-1, 1]");
    }
    return static_cast<int16_t>(std::lround(value * kCirclePadMaximum));
}

constexpr std::array<std::pair<std::string_view, NativeA32HidButton>, 16>
    kTimelineButtons{{
            {"a", NativeA32HidButton::A},
            {"b", NativeA32HidButton::B},
            {"select", NativeA32HidButton::Select},
            {"start", NativeA32HidButton::Start},
            {"right", NativeA32HidButton::DpadRight},
            {"left", NativeA32HidButton::DpadLeft},
            {"up", NativeA32HidButton::DpadUp},
            {"down", NativeA32HidButton::DpadDown},
            {"r", NativeA32HidButton::R},
            {"l", NativeA32HidButton::L},
            {"x", NativeA32HidButton::X},
            {"y", NativeA32HidButton::Y},
            {"debug", NativeA32HidButton::Debug},
            {"gpio14", NativeA32HidButton::Gpio14},
            {"zl", NativeA32HidButton::Zl},
            {"zr", NativeA32HidButton::Zr},
        }};

uint32_t ButtonMask(std::string_view name) {
    for (const auto& [candidate, button] : kTimelineButtons) {
        if (candidate == name) {
            return NativeA32HidButtonMask(button);
        }
    }
    throw std::runtime_error("native input timeline has unknown button: " +
                             std::string(name));
}

uint32_t ReadButtons(const nlohmann::json& segment) {
    if (!segment.contains("buttons")) {
        return 0;
    }
    const auto& buttons = segment.at("buttons");
    if (!buttons.is_array()) {
        throw std::runtime_error(
            "native input timeline buttons must be an array");
    }
    uint32_t mask = 0;
    for (const auto& button : buttons) {
        if (!button.is_string()) {
            throw std::runtime_error(
                "native input timeline button names must be strings");
        }
        mask |= ButtonMask(button.get<std::string>());
    }
    return mask;
}

bool ReadOptionalBool(const nlohmann::json& segment, const char* key) {
    if (!segment.contains(key)) {
        return false;
    }
    if (!segment.at(key).is_boolean()) {
        throw std::runtime_error(std::string("native input timeline ") + key +
                                 " must be boolean");
    }
    return segment.at(key).get<bool>();
}

bool ReadMotionVector(const nlohmann::json& segment, const char* key,
                      std::array<float, 3>& output) {
    if (!segment.contains(key)) return false;
    const auto& values = segment.at(key);
    if (!values.is_array() || values.size() != output.size())
        throw std::runtime_error(std::string("native input timeline requires a 3-axis ") + key);
    for (size_t axis = 0; axis < output.size(); ++axis) {
        if (!values[axis].is_number())
            throw std::runtime_error(std::string("native input timeline requires numeric ") + key);
        const auto value = values[axis].get<float>();
        if (!std::isfinite(value))
            throw std::runtime_error(std::string("native input timeline requires finite ") + key);
        output[axis] = value;
    }
    return true;
}

void ReadTouch(const nlohmann::json& segment, NativeA32HidState& state) {
    if (!segment.contains("touch")) {
        return;
    }
    const auto& touch = segment.at("touch");
    if (!touch.is_object() || !touch.contains("pressed") ||
        !touch.at("pressed").is_boolean()) {
        throw std::runtime_error(
            "native input timeline touch requires boolean pressed");
    }
    state.TouchPressed = touch.at("pressed").get<bool>();
    if (!state.TouchPressed) {
        return;
    }
    if (!touch.contains("x") || !touch.at("x").is_number_unsigned() ||
        !touch.contains("y") || !touch.at("y").is_number_unsigned()) {
        throw std::runtime_error(
            "native input timeline pressed touch requires unsigned x/y");
    }
    const uint64_t x = touch.at("x").get<uint64_t>();
    const uint64_t y = touch.at("y").get<uint64_t>();
    if (x >= 320U || y >= 240U) {
        throw std::runtime_error(
            "native input timeline touch is outside the 320x240 lower screen");
    }
    state.TouchX = static_cast<uint16_t>(x);
    state.TouchY = static_cast<uint16_t>(y);
}

bool ActionHeld(const NativeControlHostInputState& host,
                NativeControlAction action) noexcept {
    return host.Actions[static_cast<size_t>(action)];
}

ThreeDsRecomp::Input::DigitalState BuildThreeDsDigitalState(
    const NativeControlHostInputState& host) noexcept {
    ThreeDsRecomp::Input::DigitalState state;
    for (std::size_t index = 0; index < kNativeControlActionCount; ++index) {
        const auto action = static_cast<NativeControlAction>(index);
        DigitalControl control;
        if (MapNativeControlActionToThreeDsControl(action, &control)) {
            state.SetHeld(control, ActionHeld(host, action));
        }
    }
    return state;
}

ThreeDsRecomp::Input::MappingConfig BuildThreeDsMappingConfig(
    const NativeControlConfig& config) noexcept {
    return {
        config.MovementStick,
        config.MovementStickDeadZonePercent,
        config.LookStickDeadZonePercent,
        config.NativeAimSource,
        config.FreeCameraSource,
        config.MouseAimDegreesPerPixel,
        config.MouseFreeCameraUnitsPerPixel,
        config.RightStickAimMaximumDegreesPerSecond,
        config.ControllerGyroscopeSensitivity,
        config.ControllerAccelerometerSensitivity,
        config.NativeAimInvertX,
        config.NativeAimInvertY,
        config.GyroscopeBiasDegreesPerSecond,
        config.AccelerometerNeutral,
        config.TouchAimDegreesPerPixel,
    };
}

ThreeDsRecomp::Input::AimTransform BuildThreeDsAimTransform(
    const NativeAimProfileTransform& transform) noexcept {
    return {
        transform.RightStickScale,
        transform.RightStickSmoothingCoefficient,
        transform.RightStickInvertX,
        transform.RightStickInvertY,
    };
}

} // namespace

bool MapNativeControlActionToThreeDsControl(
    NativeControlAction action, DigitalControl* control) noexcept {
    const auto index = static_cast<std::size_t>(action);
    if (control == nullptr || index >= kNativeControlActionRoutes.size() ||
        !kNativeControlActionRoutes[index].IsDigital) {
        return false;
    }
    *control = kNativeControlActionRoutes[index].Digital;
    return true;
}

NativeA32TopScreenPage ResolveNativeControlPageShortcut(
    const NativeControlHostInputState& host) noexcept {
    for (std::size_t index = 0; index < kNativeControlActionRoutes.size();
         ++index) {
        const auto& route = kNativeControlActionRoutes[index];
        if (!route.IsDigital && route.Page != NativeA32TopScreenPage::None &&
            host.Actions[index]) {
            return route.Page;
        }
    }
    return NativeA32TopScreenPage::None;
}

void ApplyNativeControlShortcutTouch(
    const NativeControlHostInputState& host,
    NativeA32InputFrame& frame) noexcept {
    const auto touch = MapTopScreenPageShortcutToNativeTouch(
        ResolveNativeControlPageShortcut(host));
    if (!touch.Pressed) {
        return;
    }
    frame.Hid.TouchX = touch.X;
    frame.Hid.TouchY = touch.Y;
    frame.Hid.TouchPressed = true;
}

bool ResolveNativeGameplayMouseOwnership(
    bool nativeFrontendTouchEnabled, bool hostGuiVisible,
    bool mouseEnabled, bool sourceUsesMouse) noexcept {
    return ThreeDsRecomp::Input::ResolveGameplayPointerOwnership(
        nativeFrontendTouchEnabled, hostGuiVisible, mouseEnabled,
        sourceUsesMouse);
}

const char* NativeA32InputTimelineFrameOriginName(
    NativeA32InputTimelineFrameOrigin origin) noexcept {
    switch (origin) {
    case NativeA32InputTimelineFrameOrigin::Guest:
        return "guest";
    case NativeA32InputTimelineFrameOrigin::Run:
        return "run";
    }
    return "guest";
}

void ObserveNativeA32PolledButton(
    bool physicalHeld, NativeA32PolledButtonLatch& state) noexcept {
    if (physicalHeld && !state.PhysicalHeld) {
        state.PendingPressed = true;
        ++state.ObservedPresses;
    }
    state.PhysicalHeld = physicalHeld;
}

bool ResolveNativeA32PolledButton(
    bool physicalHeld, NativeA32PolledButtonLatch& state) noexcept {
    if (!state.PendingPressed) {
        return physicalHeld;
    }
    if (!physicalHeld) {
        ++state.RecoveredShortPresses;
    }
    state.PendingPressed = false;
    return true;
}

NativeA32InputFrame MapNativeControlInput(
    const NativeControlConfig& config,
    const NativeControlHostInputState& host,
    const NativeAimProfileTransform& aimTransform,
    NativeRightStickProfileState* rightStickState,
    bool advanceRightStickState,
    ThreeDsRecomp::Input::VirtualMotionState* virtualMotion) noexcept {
    NativeA32InputFrame frame;
    static_cast<ThreeDsRecomp::Input::InputFrame&>(frame) =
        ThreeDsRecomp::Input::ResolveInput(
            BuildThreeDsMappingConfig(config), host,
            BuildThreeDsDigitalState(host),
            BuildThreeDsAimTransform(aimTransform), rightStickState,
            advanceRightStickState, virtualMotion);
    return frame;
}

namespace {

// libnx HidNpadButton bit of each ThreeDsRecomp::Input::GamepadButton, as
// player 1's devkitPro SDL reports them (SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS):
// its mapping crosses the shoulders (kGamepadShouldersAreZlZr), so a
// LeftShoulder binding is the button labelled ZL and a LeftTrigger one L.
// Guide has none.
constexpr std::array<int8_t, 17> kSwitchPadButtonBits{
    0,  // A
    1,  // B
    2,  // X
    3,  // Y
    11, // Back: Minus
    -1, // Guide
    10, // Start: Plus
    4,  // LeftStick
    5,  // RightStick
    8,  // LeftShoulder: ZL
    9,  // RightShoulder: ZR
    13, // DpadUp
    15, // DpadDown
    12, // DpadLeft
    14, // DpadRight
    6,  // LeftTrigger: L
    7,  // RightTrigger: R
};

bool SwitchPadHeld(const NativeSwitchPadSample& pad, ThreeDsRecomp::Input::GamepadButton button) noexcept {
    const auto index = static_cast<int>(button);
    if (index < 0 || index >= static_cast<int>(kSwitchPadButtonBits.size())) return false;
    const int bit = kSwitchPadButtonBits[static_cast<size_t>(index)];
    return bit >= 0 && (pad.Buttons & (uint64_t{1} << bit)) != 0U;
}

} // namespace

bool NativeSwitchPadButtonSource::IsGamepadButtonHeld(
    ThreeDsRecomp::Input::GamepadButton button) const noexcept {
    return SwitchPadHeld(mPad, button);
}

void SampleNativeSwitchPad(const NativeSwitchPadSample& pad,
                           ThreeDsRecomp::Input::PhysicalInputState& state) noexcept {
    using ThreeDsRecomp::Input::GamepadButton;
    state.ControllerMotion = {};
    state.ControllerTouch = {};
    state.ControllerPressed = 0;
    state.ControllerButtons = 0;
    // SDL_GameControllerButton A..DPAD_RIGHT are GamepadButton A..DpadRight.
    for (int button = 0; button <= static_cast<int>(GamepadButton::DpadRight); ++button)
        if (SwitchPadHeld(pad, static_cast<GamepadButton>(button)))
            state.ControllerButtons |= uint32_t{1} << button;
    if (SwitchPadHeld(pad, GamepadButton::LeftTrigger)) state.ControllerButtons |= uint32_t{1} << 30;
    if (SwitchPadHeld(pad, GamepadButton::RightTrigger)) state.ControllerButtons |= uint32_t{1} << 31;
    state.LeftStickX = pad.LeftX;
    state.LeftStickY = pad.LeftY;
    state.RightStickX = pad.RightX;
    state.RightStickY = pad.RightY;
}

NativeControlHostInputState MapNativeSwitchPadHostInput(
    const NativeControlConfig& config, const NativeSwitchPadSample& pad) noexcept {
    NativeControlHostInputState host;
    if (!config.ControllerEnabled) return host;
    const NativeSwitchPadButtonSource source(pad);
    const ThreeDsRecomp::Input::HostDeviceEnablement controllerOnly{false, false, true};
    for (size_t index = 0; index < kNativeControlActionCount; ++index)
        host.Actions[index] =
            ThreeDsRecomp::Input::IsHostBindingHeld(config.Bindings[index], controllerOnly, source);
    SampleNativeSwitchPad(pad, host);
    return host;
}

namespace {

// The libnx HidNpadButton index of a sideways Joy-Con's button at `face`.
// Sideways, the left Joy-Con is turned a quarter counter-clockwise (its
// Down button on the right) and the right one clockwise (its X on the
// right).
constexpr int SidewaysFaceIndex(NativeJoyConSide side, NativeSidewaysFace face) noexcept {
    const bool left = side == NativeJoyConSide::Left;
    switch (face) {
    case NativeSidewaysFace::Right: return left ? 15 : 2;  // Down, X
    case NativeSidewaysFace::Bottom: return left ? 12 : 0; // Left, A
    case NativeSidewaysFace::Top: return left ? 14 : 3;    // Right, Y
    case NativeSidewaysFace::Left: break;
    }
    return left ? 13 : 1; // Up, B
}

} // namespace

uint64_t NativeSidewaysJoyConButton(NativeJoyConSide side, NativeSidewaysFace face) noexcept {
    return uint64_t{1} << SidewaysFaceIndex(side, face);
}

NativeSwitchPadSample MapSidewaysJoyCon(const NativeSwitchPadSample& upright,
                                        NativeJoyConSide side,
                                        NativeSidewaysJoyConState& state) noexcept {
    // libnx HidNpadButton bits.
    constexpr int kA = 0, kB = 1, kX = 2, kY = 3, kStickL = 4, kStickR = 5, kL = 6, kR = 7, kZl = 8,
                  kZr = 9, kPlus = 10, kMinus = 11, kLeft = 12, kRight = 14, kLeftSl = 24, kLeftSr = 25,
                  kRightSl = 26, kRightSr = 27;
    const uint64_t raw = upright.Buttons;
    const auto bit = [](int index) { return uint64_t{1} << index; };
    const bool left = side == NativeJoyConSide::Left;
    const bool shift = (raw & bit(left ? kStickL : kStickR)) != 0U;
    // A press keeps the layer it began in until released.
    state.Shifted = (state.Shifted & raw) | (shift ? raw & ~state.PreviousRaw : 0U);
    state.PreviousRaw = raw;
    const auto base = [&](int index) { return (raw & ~state.Shifted & bit(index)) != 0U; };
    const auto shifted = [&](int index) { return (state.Shifted & bit(index)) != 0U; };
    // The buttons at right, bottom, top and left (SidewaysFaceIndex).
    const int right = SidewaysFaceIndex(side, NativeSidewaysFace::Right);
    const int bottom = SidewaysFaceIndex(side, NativeSidewaysFace::Bottom);
    const int top = SidewaysFaceIndex(side, NativeSidewaysFace::Top);
    const int leftmost = SidewaysFaceIndex(side, NativeSidewaysFace::Left);
    const int start = left ? kMinus : kPlus;
    NativeSwitchPadSample pad;
    const auto set = [&](bool on, int index) {
        if (on) pad.Buttons |= bit(index);
    };
    set(base(right), kA);
    set(base(bottom), kB);
    set(base(top), kX);
    set(base(leftmost), kY);
    set(base(start), kPlus);
    // The 3DS touchscreen's buttons: item I, item II, Ocarina, View. As
    // upright labels under player 1's crossed shoulders (kSwitchPadButtonBits):
    // item I is R, item II L, and SL/SR the game's L/R (ZL/ZR).
    set(shifted(leftmost), kR);
    set(shifted(top), kL);
    pad.Ocarina = shifted(right);
    pad.View = shifted(bottom);
    pad.Menu = shifted(start);
    pad.Shift = shift;
    pad.Sideways = true;
    // SL and SR: the game's L and R; under the shift the D-pad's left and
    // right (the adult's boots by default), whatever the player's D-pad
    // assignment holds there for Link's age (the D-pad is a 3DS button like
    // any other, its actions resolved by UpdateTopScreenGuestInput).
    const int sl = left ? kLeftSl : kRightSl, sr = left ? kLeftSr : kRightSr;
    set(base(sl), kZl);
    set(base(sr), kZr);
    set(shifted(sl), kLeft);
    set(shifted(sr), kRight);
    const auto negate = [](int16_t value) { return static_cast<int16_t>(value == INT16_MIN ? INT16_MAX : -value); };
    if (left) {
        pad.LeftX = negate(upright.LeftY);
        pad.LeftY = upright.LeftX;
    } else {
        pad.LeftX = upright.RightY;
        pad.LeftY = negate(upright.RightX);
    }
    return pad;
}

NativeSwitchPadSample ReadSplitScreenPad(const NativeSwitchPadSample& upright,
                                         std::optional<NativeJoyConSide> joyCon,
                                         NativeSidewaysJoyConState& state) noexcept {
    if (joyCon.has_value()) return MapSidewaysJoyCon(upright, *joyCon, state);
    state = {};
    // libnx StickL and StickR.
    constexpr uint64_t kSticks = (uint64_t{1} << 4) | (uint64_t{1} << 5);
    NativeSwitchPadSample pad = upright;
    pad.Menu = (upright.Buttons & kSticks) == kSticks;
    return pad;
}

NativeSwitchPadSample SplitScreenMenuPad(const NativeSwitchPadSample& pad) noexcept {
    if (!pad.Sideways) return pad;
    // libnx Left, Up, Right, Down; stick Y up.
    constexpr uint64_t kLeft = uint64_t{1} << 12, kUp = uint64_t{1} << 13, kRight = uint64_t{1} << 14,
                       kDown = uint64_t{1} << 15;
    constexpr int kDeadZone = 16000;
    NativeSwitchPadSample menu = pad;
    const int x = pad.LeftX, y = pad.LeftY;
    // The stronger axis only: a diagonal push moves one way.
    if (std::abs(x) >= std::abs(y)) {
        if (x > kDeadZone) menu.Buttons |= kRight;
        else if (x < -kDeadZone) menu.Buttons |= kLeft;
    } else {
        if (y > kDeadZone) menu.Buttons |= kUp;
        else if (y < -kDeadZone) menu.Buttons |= kDown;
    }
    menu.LeftX = menu.LeftY = menu.RightX = menu.RightY = 0;
    return menu;
}

SplitScreenSeatButtons ResolveSplitScreenSeatButtons(const NativeSwitchPadSample& pad, bool joyCon) noexcept {
    // libnx A, Plus, Minus. A sideways Joy-Con's own + or − is the pad's
    // Plus (START) unless pressed under the stick click (then Menu).
    constexpr uint64_t kA = uint64_t{1} << 0, kPlus = uint64_t{1} << 10, kMinus = uint64_t{1} << 11;
    SplitScreenSeatButtons buttons;
    buttons.Join = (pad.Buttons & kA) != 0U;
    buttons.Leave = (pad.Buttons & (joyCon ? kPlus : kMinus)) != 0U;
    return buttons;
}

NativeA32TouchMapping MapHostPointerToNativeA32Touch(
    int32_t pointerX, int32_t pointerY, uint32_t hostWidth,
    uint32_t hostHeight, bool pointerPressed,
    NativeA32TouchPresentation presentation) noexcept {
    const float touchWidth = static_cast<float>(NativeA32TouchWidth);
    const float touchHeight = static_cast<float>(NativeA32TouchHeight);
    if (presentation == NativeA32TouchPresentation::NativeLowerScreen320x240) {
        const auto logical = Oot3d::Renderer::MapUiPresentationPoint(
            hostWidth, hostHeight, touchWidth, touchHeight,
            static_cast<float>(pointerX), static_cast<float>(pointerY));
        return ThreeDsRecomp::Input::MapPresentationPointToTouch(
            logical.X, logical.Y, touchWidth, touchHeight, logical.Inside,
            pointerPressed);
    }
    // The window shows the whole top screen (the renderer's centred fit);
    // the page sits on it one native pixel per touch pixel, offset as the
    // page layout places it. Rows match one to one.
    const auto topScreen = Oot3d::Renderer::MapUiPresentationPoint(
        hostWidth, hostHeight, static_cast<float>(NativeA32TopScreenWidth),
        static_cast<float>(NativeA32TopScreenHeight),
        static_cast<float>(pointerX), static_cast<float>(pointerY));
    const auto layout =
        presentation == NativeA32TouchPresentation::TopScreenWideItemsPage
            ? TopScreenPageLayout::WideItems
        : presentation == NativeA32TouchPresentation::TopScreenWideDungeonMapPage
            ? TopScreenPageLayout::WideDungeonMap
            : TopScreenPageLayout::Centred;
    return ThreeDsRecomp::Input::MapPresentationPointToTouch(
        TopScreenPresentedToPageX(topScreen.X, layout), topScreen.Y,
        touchWidth, touchHeight, topScreen.Inside, pointerPressed);
}

NativeA32TouchMapping MapHostPointerToNativeA32Touch(
    int32_t pointerX, int32_t pointerY, uint32_t hostWidth,
    uint32_t hostHeight, bool pointerPressed,
    const NativeA32TouchView& view) noexcept {
    if (!view.Saria) {
        return MapHostPointerToNativeA32Touch(pointerX, pointerY, hostWidth,
                                              hostHeight, pointerPressed,
                                              view.Presentation);
    }
    // The top screen at the window's own aspect (never narrower than its
    // 400 columns), its column 0 where the 400 start.
    const float topHeight = static_cast<float>(NativeA32TopScreenHeight);
    const float topWidth = static_cast<float>(NativeA32TopScreenWidth);
    const float shownWidth =
        hostHeight == 0U ? topWidth
                         : std::max(topWidth, topHeight * static_cast<float>(hostWidth) /
                                                  static_cast<float>(hostHeight));
    const auto top = Oot3d::Renderer::MapUiPresentationPoint(
        hostWidth, hostHeight, shownWidth, topHeight,
        static_cast<float>(pointerX), static_cast<float>(pointerY));
    const auto touch = SariaPause::TouchPoint(
        top.X - (shownWidth - topWidth) * 0.5F, top.Y, *view.Saria);
    return ThreeDsRecomp::Input::MapPresentationPointToTouch(
        touch[0], touch[1], static_cast<float>(NativeA32TouchWidth),
        static_cast<float>(NativeA32TouchHeight), top.Inside, pointerPressed);
}

NativeA32TouchMapping MapTopScreenPageShortcutToNativeTouch(
    NativeA32TopScreenPage page) noexcept {
    NativeA32TouchMapping mapped;
    switch (page) {
    case NativeA32TopScreenPage::Gear:
        mapped.X = 96U;
        break;
    case NativeA32TopScreenPage::Map:
        mapped.X = 160U;
        break;
    case NativeA32TopScreenPage::Items:
        mapped.X = 224U;
        break;
    case NativeA32TopScreenPage::None:
        return mapped;
    }
    mapped.Y = 221U;
    mapped.Inside = true;
    mapped.Pressed = true;
    return mapped;
}

void MarkTopScreenStartOpenGestureConsumed(
    TopScreenStartRoutingState& state) noexcept {
    state.OpenGestureHeld = true;
    state.CloseGestureHeld = false;
}

void MarkTopScreenStartCloseGestureConsumed(
    TopScreenStartRoutingState& state) noexcept {
    state.OpenGestureHeld = false;
    state.CloseGestureHeld = true;
}

void ObserveTopScreenStartRoutingPage(bool itemsActive, bool gearActive,
                                      bool mapActive,
                                      TopScreenStartRoutingState& state) noexcept {
    if (itemsActive)
        state.LastPage = NativeA32TopScreenPage::Items;
    else if (gearActive)
        state.LastPage = NativeA32TopScreenPage::Gear;
    else if (mapActive)
        state.LastPage = NativeA32TopScreenPage::Map;
}

void ReleaseTopScreenStartRoutingLatch(
    bool physicalStartHeld, TopScreenStartRoutingState& state) noexcept {
    if (!physicalStartHeld) {
        state.StartHeld = false;
        state.OpenGestureHeld = false;
        state.CloseGestureHeld = false;
    }
}

bool ResolveNativeA32TouchInputEnabled(
    bool topScreenProfile, bool nativeTouchPresentationActive,
    bool nativeFrontendPresentationActive,
    bool nativePausePageActive) noexcept {
    if (!topScreenProfile) {
        return nativeTouchPresentationActive;
    }
    return nativeFrontendPresentationActive || nativePausePageActive;
}

bool ApplyTopScreenVersionChoiceReveal(
    NativeA32InputFrame& frame, bool awaitingReveal, bool prompting,
    TopScreenVersionChoiceRevealState& state) noexcept {
    const uint32_t gestureButtons =
        NativeA32HidButtonMask(NativeA32HidButton::Start) |
        NativeA32HidButtonMask(NativeA32HidButton::A);
    const bool gesture = (frame.Hid.Buttons & gestureButtons) != 0U ||
                         frame.Hid.TouchPressed;
    const auto withhold = [&frame] {
        frame.Hid.Buttons = 0U;
        frame.Hid.CirclePadX = 0;
        frame.Hid.CirclePadY = 0;
        frame.Hid.TouchPressed = false;
    };
    if (state.GestureHeld) {
        if (gesture) {
            withhold();
            return false;
        }
        state.GestureHeld = false;
    }
    if (prompting && !awaitingReveal) {
        if (!gesture) {
            return false;
        }
        state.GestureHeld = true;
        return true;
    }
    if (!awaitingReveal) {
        return false;
    }
    withhold();
    if (!gesture) {
        return false;
    }
    state.GestureHeld = true;
    return true;
}

void ApplyTopScreenStartRouting(NativeA32InputFrame& frame,
                                bool topScreenProfile,
                                bool routeGameplayStartToLastPage,
                                bool nativePauseOpen,
                                bool guestRefreshWillConsume,
                                TopScreenStartRoutingState& state) noexcept {
    if (!guestRefreshWillConsume) {
        return;
    }
    state.OpenRequested = false;
    const uint32_t start = NativeA32HidButtonMask(NativeA32HidButton::Start);
    const bool startHeld = (frame.Hid.Buttons & start) != 0U;
    const bool startPressed = startHeld && !state.StartHeld;
    state.StartHeld = startHeld;
    if (!topScreenProfile) {
        state.OpenGestureHeld = false;
        state.CloseGestureHeld = false;
        return;
    }
    if (state.CloseGestureHeld || state.OpenGestureHeld) {
        if (startHeld) {
            frame.Hid.Buttons &= ~start;
            return;
        }
        state.CloseGestureHeld = false;
        state.OpenGestureHeld = false;
    }
    if (nativePauseOpen || !routeGameplayStartToLastPage || !startPressed) {
        return;
    }

    frame.Hid.Buttons &= ~start;
    state.OpenRequested = true;
    MarkTopScreenStartOpenGestureConsumed(state);
}

void NativeA32InputDiagnostics::Observe(const NativeA32InputFrame& frame) {
    ++SampledFrameCount;
    ScriptedFrameCount += frame.Scripted ? 1U : 0U;
    ActiveSegmentFrameCount += frame.ScriptSegmentIndex >= 0 ? 1U : 0U;
    ButtonFrameCount += frame.Hid.Buttons != 0U ? 1U : 0U;
    CirclePadFrameCount +=
        frame.Hid.CirclePadX != 0 || frame.Hid.CirclePadY != 0 ? 1U : 0U;
    TouchFrameCount += frame.Hid.TouchPressed ? 1U : 0U;
    LastFrame = frame;
}

NativeA32InputTimeline NativeA32InputTimeline::LoadFile(
    const std::filesystem::path& path) {
    NativeA32InputTimeline timeline;
    if (path.empty()) {
        return timeline;
    }
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("failed to open native input timeline: " +
                                 path.string());
    }
    nlohmann::json root;
    input >> root;
    if (!root.is_object() ||
        root.value("schema", std::string{}) != kInputTimelineSchema) {
        throw std::runtime_error(
            "unsupported native input timeline schema: " + path.string());
    }
    if (!root.contains("segments") || !root.at("segments").is_array() ||
        root.at("segments").empty()) {
        throw std::runtime_error(
            "native input timeline requires at least one segment: " +
            path.string());
    }
    const auto frameOrigin = root.value("frame_origin", std::string{"guest"});
    if (frameOrigin == "guest") {
        timeline.mFrameOrigin = NativeA32InputTimelineFrameOrigin::Guest;
    } else if (frameOrigin == "run") {
        timeline.mFrameOrigin = NativeA32InputTimelineFrameOrigin::Run;
    } else {
        throw std::runtime_error(
            "native input timeline frame_origin must be guest or run: " +
            path.string());
    }

    uint32_t previousEnd = 0;
    bool first = true;
    for (const auto& source : root.at("segments")) {
        if (!source.is_object()) {
            throw std::runtime_error(
                "native input timeline segment must be an object");
        }
        Segment segment;
        segment.StartFrame = ReadFrame(source, "start_frame");
        segment.EndFrameExclusive =
            ReadFrame(source, "end_frame_exclusive");
        if (segment.EndFrameExclusive <= segment.StartFrame) {
            throw std::runtime_error(
                "native input timeline segment has an empty or reversed frame range");
        }
        if (!first && segment.StartFrame < previousEnd) {
            throw std::runtime_error(
                "native input timeline segments must be sorted and non-overlapping");
        }
        segment.Hid.Buttons = ReadButtons(source);
        segment.Hid.CirclePadX = ReadCircleAxis(source, "circle_x");
        segment.Hid.CirclePadY = ReadCircleAxis(source, "circle_y");
        ThreeDsRecomp::Input::SetButtonHeld(
            segment, ThreeDsRecomp::Input::Button::Zr,
            ThreeDsRecomp::Input::IsButtonHeld(segment, ThreeDsRecomp::Input::Button::Zr) ||
            ReadOptionalBool(source, "topscreen_zr"));
        ThreeDsRecomp::Input::SetButtonHeld(
            segment, ThreeDsRecomp::Input::Button::Zl,
            ThreeDsRecomp::Input::IsButtonHeld(segment, ThreeDsRecomp::Input::Button::Zl) ||
            ReadOptionalBool(source, "topscreen_zl"));
        segment.CStick.X = ReadCircleAxis(source, "right_x");
        segment.CStick.Y = ReadCircleAxis(source, "right_y");
        ReadTouch(source, segment.Hid);
        segment.Hid.GyroscopeValid = ReadMotionVector(source, "gyroscope_dps", segment.Hid.GyroscopeDegreesPerSecond);
        segment.Hid.AccelerometerValid = ReadMotionVector(source, "accelerometer_g", segment.Hid.Accelerometer);
        timeline.mSegments.push_back(segment);
        previousEnd = segment.EndFrameExclusive;
        first = false;
    }
    timeline.mSourcePath = std::filesystem::absolute(path).lexically_normal();
    return timeline;
}

bool NativeA32InputTimeline::Enabled() const {
    return !mSourcePath.empty();
}

size_t NativeA32InputTimeline::SegmentCount() const {
    return mSegments.size();
}

const std::filesystem::path& NativeA32InputTimeline::SourcePath() const {
    return mSourcePath;
}

NativeA32InputTimelineFrameOrigin NativeA32InputTimeline::FrameOrigin() const {
    return mFrameOrigin;
}

uint32_t NativeA32InputTimeline::EndFrame() const {
    return mSegments.empty() ? 0U : mSegments.back().EndFrameExclusive;
}

void NativeA32InputRecorder::Observe(uint32_t frame,
                                     const ThreeDsRecomp::Input::InputFrame& input) {
    Segment sample;
    sample.Start = frame;
    sample.End = frame + 1U;
    sample.Buttons = input.Hid.Buttons;
    // The timeline stores axes in [-1, 1] of the circle pad's range.
    const auto axis = [](int32_t value) {
        return static_cast<int16_t>(std::clamp<int32_t>(
            value, -static_cast<int32_t>(kCirclePadMaximum), static_cast<int32_t>(kCirclePadMaximum)));
    };
    sample.CircleX = axis(input.Hid.CirclePadX);
    sample.CircleY = axis(input.Hid.CirclePadY);
    sample.RightX = axis(input.CStick.X);
    sample.RightY = axis(input.CStick.Y);
    if (!mSegments.empty()) {
        auto& last = mSegments.back();
        if (last.End == frame && last.Buttons == sample.Buttons && last.CircleX == sample.CircleX &&
            last.CircleY == sample.CircleY && last.RightX == sample.RightX && last.RightY == sample.RightY) {
            last.End = sample.End;
            return;
        }
    }
    mSegments.push_back(sample);
}

std::string NativeA32InputRecorder::ToJson() const {
    nlohmann::json segments = nlohmann::json::array();
    for (const auto& segment : mSegments) {
        nlohmann::json buttons = nlohmann::json::array();
        for (const auto& [name, button] : kTimelineButtons)
            if ((segment.Buttons & NativeA32HidButtonMask(button)) != 0U) buttons.push_back(name);
        nlohmann::json entry = {{"start_frame", segment.Start},
                                {"end_frame_exclusive", segment.End}};
        if (!buttons.empty()) entry["buttons"] = std::move(buttons);
        const auto put = [&](const char* key, int16_t value) {
            if (value != 0) entry[key] = static_cast<double>(value) / kCirclePadMaximum;
        };
        put("circle_x", segment.CircleX);
        put("circle_y", segment.CircleY);
        put("right_x", segment.RightX);
        put("right_y", segment.RightY);
        segments.push_back(std::move(entry));
    }
    return nlohmann::json{{"schema", kInputTimelineSchema},
                          {"frame_origin", "guest"},
                          {"segments", std::move(segments)}}
        .dump(1);
}

NativeA32InputFrame NativeA32InputTimeline::Sample(uint32_t guestFrame,
                                                   uint32_t runFrame) const {
    NativeA32InputFrame result;
    result.Scripted = Enabled();
    const uint32_t frame =
        mFrameOrigin == NativeA32InputTimelineFrameOrigin::Run ? runFrame
                                                               : guestFrame;
    for (size_t index = 0; index < mSegments.size(); ++index) {
        const auto& segment = mSegments[index];
        if (frame < segment.StartFrame) {
            break;
        }
        if (frame >= segment.EndFrameExclusive) {
            continue;
        }
        static_cast<ThreeDsRecomp::Input::InputFrame&>(result) =
            static_cast<const ThreeDsRecomp::Input::InputFrame&>(segment);
        result.ScriptSegmentIndex = static_cast<int32_t>(index);
        break;
    }
    return result;
}

} // namespace Oot3dNativeGame
