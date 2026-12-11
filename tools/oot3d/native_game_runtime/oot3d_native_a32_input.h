#pragma once

#include "oot3d_native_control_config.h"
#include "oot3d_saria_pause_touch.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace Oot3dNativeGame {

inline constexpr uint16_t NativeA32TouchWidth =
    ThreeDsRecomp::Input::kTouchWidth;
inline constexpr uint16_t NativeA32TouchHeight =
    ThreeDsRecomp::Input::kTouchHeight;
inline constexpr uint16_t NativeA32TopScreenWidth = 400U;
inline constexpr uint16_t NativeA32TopScreenHeight = 240U;

using NativeA32HidButton = ThreeDsRecomp::Input::Button;

constexpr uint32_t NativeA32HidButtonMask(NativeA32HidButton button) {
    return ThreeDsRecomp::Input::ButtonMask(button);
}

using NativeA32HidState = ThreeDsRecomp::Input::HidState;
using NativeFreeCameraInputKind = ThreeDsRecomp::Input::AxisInputKind;
using NativeFreeCameraInputSample = ThreeDsRecomp::Input::AxisInputSample;
using NativeFreeCameraInputAccumulator =
    ThreeDsRecomp::Input::AxisInputAccumulator;

struct NativeA32InputFrame : ThreeDsRecomp::Input::InputFrame {
    bool Exit = false;
    bool Scripted = false;
    int32_t ScriptSegmentIndex = -1;
    // The 3DS touchscreen's View and Ocarina buttons held through a sideways
    // Joy-Con's shift layer (NativeSwitchPadSample): the TopScreen step
    // runs them as the View and Ocarina D-pad actions, wherever the D-pad
    // assignment put those (UpdateTopScreenGuestInput).
    bool ViewHeld = false;
    bool OcarinaHeld = false;
    // That shift layer held (L3 on the Joy-Con): the HUD's face buttons turn
    // to its actions (Oot3dNativeUiLifecycleBridge::SetShiftLayerHeld).
    bool ShiftHeld = false;
    // The player's controller has no D-pad (a sideways Joy-Con): their HUD
    // leaves out the D-pad (Oot3dNativeUiLifecycleBridge::SetDpadShown).
    bool NoDpad = false;
};

bool ResolveNativeGameplayMouseOwnership(
    bool nativeFrontendTouchEnabled, bool hostGuiVisible,
    bool mouseEnabled, bool sourceUsesMouse) noexcept;

// Host polling may observe a complete press between guest refreshes. Preserve
// that rising edge without replacing the physical held level with a pulse.
struct NativeA32PolledButtonLatch {
    bool PhysicalHeld = false;
    bool PendingPressed = false;
    uint64_t ObservedPresses = 0;
    uint64_t RecoveredShortPresses = 0;
};

void ObserveNativeA32PolledButton(
    bool physicalHeld, NativeA32PolledButtonLatch& state) noexcept;

bool ResolveNativeA32PolledButton(
    bool physicalHeld, NativeA32PolledButtonLatch& state) noexcept;

// Platform-independent sample assembled by the SDL/window adapter. Digital
// actions are resolved from the active binding profile before reaching this
// boundary; analog and motion values retain their physical units.
struct NativeControlHostInputState
    : ThreeDsRecomp::Input::PhysicalInputState {
    std::array<bool, kNativeControlActionCount> Actions{};
};

// Optional application/profile adjustment applied only to right-stick-derived
// native aiming. Free-camera routing retains its own TopScreen speed,
// inversion and dead-zone contract.
struct NativeAimProfileTransform {
  float RightStickScale = 1.0F;
  float RightStickSmoothingCoefficient = 1.0F;
  bool RightStickInvertX = false;
  bool RightStickInvertY = false;
};

using NativeRightStickProfileState =
    ThreeDsRecomp::Input::CStickFilterState;

NativeA32InputFrame MapNativeControlInput(
    const NativeControlConfig& config,
    const NativeControlHostInputState& host,
    const NativeAimProfileTransform& aimTransform = {},
    NativeRightStickProfileState* rightStickState = nullptr,
    bool advanceRightStickState = true,
    ThreeDsRecomp::Input::VirtualMotionState* virtualMotion = nullptr) noexcept;

// A Switch pad read straight from its npad (libnx), for a player SDL does
// not tell apart: SDL's pad 0 is No.1 and the handheld together, so split
// screen reads player 2's pad (and, in its test mode, player 1's handheld
// controls) here. Buttons are libnx HidNpadButton bits; sticks -32767..32767
// with Y up. Both report what devkitPro's SDL game controller would for
// the same pad: its buttons by label, ZL/ZR as full triggers, Plus/Minus as
// Start/Back.
struct NativeSwitchPadSample {
    uint64_t Buttons = 0U;
    int16_t LeftX = 0;
    int16_t LeftY = 0;
    int16_t RightX = 0;
    int16_t RightY = 0;
    // Beyond the buttons (MapSidewaysJoyCon): a sideways Joy-Con's stick
    // click held (its shift layer), and what that layer holds: the 3DS
    // touchscreen's View and Ocarina buttons, and the settings menu chord
    // (stick click + its Plus or Minus). Split screen reads a full
    // controller's L3 + R3 as the menu chord too (SplitScreenNpad).
    bool Shift = false;
    bool View = false;
    bool Ocarina = false;
    bool Menu = false;
    // Read sideways (MapSidewaysJoyCon): no D-pad (its HUD shows none), its
    // stick is the only direction (SplitScreenMenuPad).
    bool Sideways = false;
};

// A lone Joy-Con (single assignment: one Joy-Con per player in split
// screen) as its npad reports it: buttons and stick as held upright.
enum class NativeJoyConSide : uint8_t { Left, Right };

// Where a sideways Joy-Con's four buttons sit (MapSidewaysJoyCon).
enum class NativeSidewaysFace : uint8_t { Left, Top, Right, Bottom };
// The libnx button bit (as held upright) of that Joy-Con's button at
// `face`: at the right the left Joy-Con's Down, the right one's X.
[[nodiscard]] uint64_t NativeSidewaysJoyConButton(NativeJoyConSide side, NativeSidewaysFace face) noexcept;

// One Joy-Con's reads, for its shift layer: a button keeps the layer it was
// pressed in until it is released (L3 let go before the button, or pressed
// after it, changes nothing about that press).
struct NativeSidewaysJoyConState {
    // Upright bits of the last read, and those pressed while the stick
    // click was held (still held).
    uint64_t PreviousRaw = 0U;
    uint64_t Shifted = 0U;
};

// That Joy-Con held sideways, as a whole pad (the player's bindings then
// apply as to any pad):
// - its stick, turned a quarter, is the left stick (circle pad); there is no
//   right stick (no free camera);
// - its four buttons by where they sit sideways: right A, bottom B, top X,
//   left Y;
// - SL and SR (the rail's shoulders) are the game's L and R (Z-target,
//   shield), labelled ZL and ZR (kSwitchPadButtonBits crosses the shoulders
//   as player 1's SDL does);
// - its Minus or Plus is Plus (START);
// - its stick click held is the shift layer (Shift): the 3DS touchscreen's
//   buttons on the four buttons, left (Y) R (item I), top (X) L (item II),
//   right (A) Ocarina, bottom (B) View, SL and SR the D-pad's left and
//   right, and its Minus or Plus the settings menu (Menu, no START);
// - its own trigger (ZL/ZR) and bumper (L/R) do nothing (awkward sideways).
NativeSwitchPadSample MapSidewaysJoyCon(const NativeSwitchPadSample& upright,
                                        NativeJoyConSide side,
                                        NativeSidewaysJoyConState& state) noexcept;

// How split screen reads one player's controller (SplitScreenNpad): a lone
// Joy-Con (`joyCon`: its npad style says so, or the joycon_test word)
// sideways (MapSidewaysJoyCon); any other controller as it is, its L3 + R3
// held being the menu chord (Menu).
NativeSwitchPadSample ReadSplitScreenPad(const NativeSwitchPadSample& upright,
                                         std::optional<NativeJoyConSide> joyCon,
                                         NativeSidewaysJoyConState& state) noexcept;

// The pad that drives the settings menu (Fast::Oot3d::DebugMenuPad) for
// its seat: a sideways Joy-Con's stick, past a dead zone, is the D-pad
// (the menu's selection moves on the D-pad; the stick only scrolls) and
// leaves the sticks centred; any other controller as it is.
NativeSwitchPadSample SplitScreenMenuPad(const NativeSwitchPadSample& pad) noexcept;

// Player 2's join and leave buttons in that pad: A (by position on a
// Joy-Con) joins; − held leaves, or on a lone Joy-Con its own + or −, but
// not when pressed under its stick click (L3 + it is the menu chord).
struct SplitScreenSeatButtons {
    bool Join = false;
    bool Leave = false;
};
SplitScreenSeatButtons ResolveSplitScreenSeatButtons(const NativeSwitchPadSample& pad, bool joyCon) noexcept;
// The sideways Joy-Con button that joins (A by position), as the join
// toast pictures it: its four buttons, this one lit.
inline constexpr NativeSidewaysFace kSplitScreenJoinFace = NativeSidewaysFace::Right;

// The pad as a binding source (keyboard and mouse never held).
class NativeSwitchPadButtonSource final
    : public ThreeDsRecomp::Input::HostButtonSource {
  public:
    explicit NativeSwitchPadButtonSource(const NativeSwitchPadSample& pad) noexcept
        : mPad(pad) {}
    [[nodiscard]] bool IsKeyboardKeyHeld(
        ThreeDsRecomp::Input::KeyboardKey) const noexcept override { return false; }
    [[nodiscard]] bool IsMouseButtonHeld(
        ThreeDsRecomp::Input::MouseButton) const noexcept override { return false; }
    [[nodiscard]] bool IsGamepadButtonHeld(
        ThreeDsRecomp::Input::GamepadButton button) const noexcept override;

  private:
    const NativeSwitchPadSample& mPad;
};

// SampleSdlController's buttons (SDL_GameControllerButton bits, ZL/ZR at
// bits 30/31) and sticks for the pad; motion and touch cleared.
void SampleNativeSwitchPad(const NativeSwitchPadSample& pad,
                           ThreeDsRecomp::Input::PhysicalInputState& state) noexcept;

// One guest refresh's host input from the pad alone, with `config`'s
// bindings (controller only: keyboard and mouse belong to player 1).
NativeControlHostInputState MapNativeSwitchPadHostInput(
    const NativeControlConfig& config, const NativeSwitchPadSample& pad) noexcept;

using NativeA32TouchMapping = ThreeDsRecomp::Input::TouchMapping;

// Where the window shows the native touch screen. TopScreen draws the lower
// screen's pages on the top screen: the window shows the 400x240 top screen
// (the renderer's centred fit) and the page sits on it as
// oot3d_top_screen_page_layout.h describes.
enum class NativeA32TouchPresentation : uint8_t {
    NativeLowerScreen320x240,
    // Centred pages, the frontend menus and System.
    TopScreenCentredPage,
    // The widened Items page (grid at X + 63, sixth column at X + 80).
    TopScreenWideItemsPage,
    // The widened dungeon Map (left column at X + 0, right column at X + 80).
    TopScreenWideDungeonMapPage,
};

// The page that owns the touch: where the window shows it or, under SariaUI
// (oot3d_saria_interface.h) while its routed pause page is open, where that
// page's parts are (oot3d_saria_pause_touch.h).
struct NativeA32TouchView {
    NativeA32TouchPresentation Presentation =
        NativeA32TouchPresentation::NativeLowerScreen320x240;
    std::optional<SariaPause::TouchView> Saria;
};

enum class NativeA32TopScreenPage : uint8_t {
    None,
    Gear,
    Map,
    Items,
};

// Native lower-screen tab centers retained by the TopScreen mod. Desktop
// shortcuts synthesize these touch positions instead of adding a new menu
// control path.
NativeA32TouchMapping MapTopScreenPageShortcutToNativeTouch(
    NativeA32TopScreenPage page) noexcept;

// OoT3D convenience bindings are adapters, not additional gameplay inputs.
// The regular actions resolve to DigitalControl; Gear/Map/Items synthesize
// the title's native lower-screen touch targets.
[[nodiscard]] bool MapNativeControlActionToThreeDsControl(
    NativeControlAction action,
    ThreeDsRecomp::Input::DigitalControl* control) noexcept;
[[nodiscard]] NativeA32TopScreenPage ResolveNativeControlPageShortcut(
    const NativeControlHostInputState& host) noexcept;
void ApplyNativeControlShortcutTouch(
    const NativeControlHostInputState& host,
    NativeA32InputFrame& frame) noexcept;

// The native pause-open gesture spans multiple guest refreshes. Keep START
// suppressed until that physical gesture is released so it cannot also close
// the page it just opened.
struct TopScreenStartRoutingState {
    bool StartHeld = false;
    // One consuming sample's START edge, transferred to the pause transaction.
    bool OpenRequested = false;
    bool OpenGestureHeld = false;
    bool CloseGestureHeld = false;
    // TopScreen 2.1.1 005D52C4..537C records the page that owns the pause UI
    // (Items 0xC, Gear 0x10, Map 0x14 in 005E21C8, initial 0xC) on every
    // update, and the START open at 005D5B0C..5B24 reopens that page.
    NativeA32TopScreenPage LastPage = NativeA32TopScreenPage::Items;
};

// Source form of the 005E21C8 page memory: Items, then Gear, then Map, as in
// 005D52C4..537C. Other states (System Menu, no page) keep the last value.
void ObserveTopScreenStartRoutingPage(bool itemsActive, bool gearActive,
                                      bool mapActive,
                                      TopScreenStartRoutingState& state) noexcept;

void MarkTopScreenStartOpenGestureConsumed(
    TopScreenStartRoutingState& state) noexcept;

void MarkTopScreenStartCloseGestureConsumed(
    TopScreenStartRoutingState& state) noexcept;

// Guest refreshes release the consumed-gesture latch only when one of them
// observes the physical release. During guest stalls several host polls can
// pass without a consuming refresh, so a release-plus-repress landing in that
// window would be swallowed by the stale latch. Releasing the latch at host
// poll rate keeps the suppression window tied to the physical gesture.
void ReleaseTopScreenStartRoutingLatch(
    bool physicalStartHeld, TopScreenStartRoutingState& state) noexcept;

// TopScreen keeps pointer ownership only for actual pause pages, the drawn
// Game Over choices (TopScreenNativeTouchPageActive) and native frontends.
// The broad OoT3D touch-presentation flag is still authoritative
// for the unchanged default two-screen profile.
bool ResolveNativeA32TouchInputEnabled(
    bool topScreenProfile, bool nativeTouchPresentationActive,
    bool nativeFrontendPresentationActive,
    bool nativePausePageActive) noexcept;

// On one screen the title keeps its "PRESS START" until the player acts: the
// game slides the normal / Master Quest cards onto the lower screen by itself,
// so TopScreen withholds them and every guest input until a START, A or touch
// press reveals them. That press only reveals (it is swallowed until released,
// so it cannot also confirm a card). A press during the title prompt, before
// the panels enter, reaches the game as on hardware and counts as the reveal.
// Returns true on the revealing sample.
struct TopScreenVersionChoiceRevealState {
    bool GestureHeld = false;
};

bool ApplyTopScreenVersionChoiceReveal(
    NativeA32InputFrame& frame, bool awaitingReveal, bool prompting,
    TopScreenVersionChoiceRevealState& state) noexcept;

// Capture one OpenLastPage request on a gameplay START edge, without touch.
// Once Pause owns the UI, leave START for the pause-close dispatcher. Routing
// state changes only when a guest refresh will consume the sample.
void ApplyTopScreenStartRouting(NativeA32InputFrame& frame,
                                bool topScreenProfile,
                                bool routeGameplayStartToLastPage,
                                bool nativePauseOpen,
                                bool guestRefreshWillConsume,
                                TopScreenStartRoutingState& state) noexcept;

// SaveContext.game_mode uses 0 for ordinary play and 1 for the title
// screen's gameplay demo; frontend modes begin at 2.
constexpr bool
IsTopScreenGameplayInputMode(std::uint32_t nativeGameMode) noexcept {
  return nativeGameMode <= 1U;
}

// START opens the last page only in ordinary play, as 2.1.1 0x005D5A54
// does. The title demo draws the gameplay HUD but owns START: routing it
// there swallowed the press that leaves the title.
constexpr bool
IsTopScreenStartRoutingMode(std::uint32_t nativeGameMode) noexcept {
  return nativeGameMode == 0U;
}

NativeA32TouchMapping MapHostPointerToNativeA32Touch(
    int32_t pointerX, int32_t pointerY, uint32_t hostWidth,
    uint32_t hostHeight, bool pointerPressed,
    NativeA32TouchPresentation presentation =
        NativeA32TouchPresentation::NativeLowerScreen320x240) noexcept;

// With `view.Saria` the window shows the top screen's 240 rows over its
// height, centred, with what lies past the 400 columns at the sides (SariaUI's
// routed view, Fast::Oot3d::IsGlWideHudView), and the page's parts where it
// places them; otherwise as `view.Presentation`.
NativeA32TouchMapping MapHostPointerToNativeA32Touch(
    int32_t pointerX, int32_t pointerY, uint32_t hostWidth,
    uint32_t hostHeight, bool pointerPressed,
    const NativeA32TouchView& view) noexcept;

struct NativeA32InputDiagnostics {
    uint32_t SampledFrameCount = 0;
    uint32_t ScriptedFrameCount = 0;
    uint32_t ActiveSegmentFrameCount = 0;
    uint32_t ButtonFrameCount = 0;
    uint32_t CirclePadFrameCount = 0;
    uint32_t TouchFrameCount = 0;
    NativeA32InputFrame LastFrame;

    void Observe(const NativeA32InputFrame& frame);
};

enum class NativeA32InputTimelineFrameOrigin : uint8_t {
    Guest,
    Run,
};

const char* NativeA32InputTimelineFrameOriginName(
    NativeA32InputTimelineFrameOrigin origin) noexcept;

class NativeA32InputTimeline {
  public:
    static NativeA32InputTimeline LoadFile(const std::filesystem::path& path);

    bool Enabled() const;
    size_t SegmentCount() const;
    const std::filesystem::path& SourcePath() const;
    NativeA32InputTimelineFrameOrigin FrameOrigin() const;
    NativeA32InputFrame Sample(uint32_t guestFrame, uint32_t runFrame) const;
    // One past the last scripted frame (0 when empty).
    uint32_t EndFrame() const;

  private:
    struct Segment : ThreeDsRecomp::Input::InputFrame {
        uint32_t StartFrame = 0;
        uint32_t EndFrameExclusive = 0;
    };

    std::filesystem::path mSourcePath;
    std::vector<Segment> mSegments;
    NativeA32InputTimelineFrameOrigin mFrameOrigin =
        NativeA32InputTimelineFrameOrigin::Guest;
};

// Records the guest input frame by frame as an input timeline (the format
// NativeA32InputTimeline loads, frame origin "guest"): one segment per run
// of identical frames. Buttons, circle pad and C-stick; no touch or motion.
class NativeA32InputRecorder {
  public:
    // `frame` counts from 0 and grows by one per call.
    void Observe(uint32_t frame, const ThreeDsRecomp::Input::InputFrame& input);
    size_t SegmentCount() const { return mSegments.size(); }
    uint32_t EndFrame() const { return mSegments.empty() ? 0U : mSegments.back().End; }
    std::string ToJson() const;

  private:
    struct Segment {
        uint32_t Start = 0;
        uint32_t End = 0;
        uint32_t Buttons = 0;
        int16_t CircleX = 0;
        int16_t CircleY = 0;
        int16_t RightX = 0;
        int16_t RightY = 0;
    };
    std::vector<Segment> mSegments;
};

} // namespace Oot3dNativeGame
