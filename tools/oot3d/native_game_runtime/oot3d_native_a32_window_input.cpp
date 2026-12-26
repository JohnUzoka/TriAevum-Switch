// Host input polling of the A32 window and the TopScreen pause transitions it drives.
#include "oot3d_native_a32_window_shared.h"
#include "mm3d_display.h"
#include "fast/oot3d/gl_widescreen_menu_policy.h"
#if defined(__SWITCH__)
#include "fast/oot3d/debug_menu.h"
#include "oot3d_game_log.h"
#include "oot3d_host_menu_touch.h"
#include "oot3d_switch_controller_applet.h"
#include "oot3d_switch_motion.h"
#include "oot3d_switch_sticks.h"
#include "oot3d_top_screen_hud_touch.h"

#include <cfloat>
#include <cstdio>
#include <imgui_internal.h>
#include <optional>
#include <switch.h>
#endif

namespace Oot3dA32Window {

#if defined(__SWITCH__)
namespace {

// The console's touch screen, read from HID shared memory (libnx). With the
// deko3d renderer SDL has no window, and its Switch driver reports no finger
// events without one, so SDL cannot be the source. The panel is 1280x720 in
// handheld; docked there are no touches. SDL's synthetic touch->mouse events
// stay disabled so a touch never reaches mouse-bound actions or mouse aim.
//
// Polling the current state alone would miss a tap that lands and lifts
// between two polls, so every sample of the HID history (17 entries) newer
// than the last poll is fed to the tracker, which latches each press until a
// guest refresh has consumed it.
struct SwitchTouchScreen {
  Oot3dNativeGame::TopScreenTouchTracker Tracker;
  Oot3dNativeGame::HostMenuTouchGesture MenuGesture;
  std::array<HidTouchScreenState, 17> States{};
  std::uint64_t LastSample = 0;
  bool Started = false;
};

SwitchTouchScreen &SwitchTouch() {
  static SwitchTouchScreen touch;
  return touch;
}

void ObserveSwitchTouchScreen(SwitchTouchScreen &touch) {
  constexpr float kPanelWidth = 1280.0F;
  constexpr float kPanelHeight = 720.0F;
  if (!touch.Started) {
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    hidInitializeTouchScreen();
  }
  auto &states = touch.States;
  const std::size_t count = std::min(
      hidGetTouchScreenStates(states.data(), states.size()), states.size());
  // The oldest sample newer than the last one fed, or null.
  const auto nextSample = [&]() -> const HidTouchScreenState * {
    const HidTouchScreenState *next = nullptr;
    for (std::size_t index = 0; index < count; ++index) {
      const auto &state = states[index];
      if (state.sampling_number > touch.LastSample &&
          (next == nullptr || state.sampling_number < next->sampling_number))
        next = &state;
    }
    return next;
  };
  if (!touch.Started) {
    // History from before launch (the tap that started the app) is not a press.
    touch.Started = true;
    while (const auto *state = nextSample())
      touch.LastSample = state->sampling_number;
    return;
  }
  std::array<Oot3dNativeGame::TopScreenTouchContact, 16> contacts{};
  while (const auto *state = nextSample()) {
    touch.LastSample = state->sampling_number;
    const std::size_t touches = std::min<std::size_t>(
        static_cast<std::size_t>(std::max(state->count, 0)), contacts.size());
    for (std::size_t index = 0; index < touches; ++index) {
      const auto &contact = state->touches[index];
      contacts[index] = {contact.finger_id,
                         static_cast<float>(contact.x) / kPanelWidth,
                         static_cast<float>(contact.y) / kPanelHeight,
                         (contact.attributes & HidTouchAttribute_End) != 0U};
    }
    touch.Tracker.ObserveSample(std::span(contacts.data(), touches));
  }
}

// Scrolls the window under the pointer (or the nearest scrollable parent, as
// ImGui's mouse wheel picks it) so its content follows the finger.
void ScrollHostMenuUnderPointer(float scrollY) {
  ImGuiWindow *target = ImGui::GetCurrentContext()->HoveredWindow;
  const auto scrollable = [](const ImGuiWindow *window) {
    return window->ScrollMax.y != 0.0F &&
           (window->Flags & (ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoMouseInputs)) == 0;
  };
  while (target != nullptr && !scrollable(target) &&
         (target->Flags & ImGuiWindowFlags_ChildWindow) != 0) {
    target = target->ParentWindow;
  }
  if (target != nullptr && scrollable(target)) {
    ImGui::SetScrollY(target, target->Scroll.y - scrollY);
  }
}

// The title-bar close buttons of the ImGui windows drawn this frame, where a
// landing finger snaps (oot3d_host_menu_touch.h): ImGui draws the X a font
// height wide (17 px at 720p, under 2 mm on a Switch Lite), so a finger
// mostly lands beside it. A button under a window in front (a popup) within
// the snap radius is left out. Docked windows close from their tab instead.
std::size_t CollectHostMenuCloseButtons(
    std::span<Oot3dNativeGame::HostMenuTouchRect> out, float radius) {
  const ImGuiContext &g = *ImGui::GetCurrentContext();
  const ImGuiStyle &style = g.Style;
  const auto shown = [](const ImGuiWindow *window) {
    return window->Active && !window->Hidden &&
           (window->Flags & ImGuiWindowFlags_NoMouseInputs) == 0;
  };
  std::size_t count = 0;
  for (int index = 0; index < g.Windows.Size && count < out.size(); ++index) {
    const ImGuiWindow *window = g.Windows[index];
    if (!shown(window) || !window->HasCloseButton || window->DockIsActive ||
        (window->Flags & (ImGuiWindowFlags_NoTitleBar |
                          ImGuiWindowFlags_ChildWindow)) != 0) {
      continue;
    }
    // RenderWindowTitleBarContents' layout.
    const ImRect title = window->TitleBarRect();
    const float size = window->FontRefSize;
    const ImVec2 min(title.Max.x - style.FramePadding.x - size,
                     title.Min.y + style.FramePadding.y);
    const ImRect button(min, ImVec2(min.x + size, min.y + size));
    ImRect zone = button;
    zone.Expand(radius);
    bool covered = false;
    // g.Windows runs back to front.
    for (int front = index + 1; front < g.Windows.Size && !covered; ++front) {
      const ImGuiWindow *other = g.Windows[front];
      covered = shown(other) && other->RootWindow != window &&
                other->Rect().Overlaps(zone);
    }
    if (!covered) {
      out[count++] = {button.Min.x, button.Min.y, button.Max.x, button.Max.y};
    }
  }
  return count;
}

// The host menu finger as a touch-screen mouse for ImGui (no platform
// backend on deko3d). Runs on the game thread inside the ImGui frame, after
// the windows were drawn; the events apply at the next ImGui::NewFrame, and
// ImGui's input trickling spreads a press and its release over separate
// frames.
void FeedHostMenuTouch(Oot3dNativeGame::HostMenuTouchGesture &gesture,
                       const Oot3dNativeGame::TopScreenTouchPollResult &touch) {
  if (ImGui::GetCurrentContext() == nullptr ||
      (gesture.Idle() && !touch.MenuPressed)) {
    return;
  }
  ImGuiIO &io = ImGui::GetIO();
  // Distances in 720p pixels (the handheld panel), scaled to the display.
  const float unit = io.DisplaySize.y / 720.0F;
  Oot3dNativeGame::HostMenuTouchSample sample{
      touch.MenuPressed, touch.MenuX * io.DisplaySize.x,
      touch.MenuY * io.DisplaySize.y, ImGui::IsAnyItemHovered()};
  sample.TapSlop = 16.0F * unit;
  std::array<Oot3dNativeGame::HostMenuTouchRect, 8> closeButtons{};
  // Snap targets are only read when the finger lands.
  if (gesture.Idle()) {
    sample.SnapRadius = 24.0F * unit;
    sample.SnapTargets = std::span(closeButtons.data(),
                                   CollectHostMenuCloseButtons(
                                       closeButtons, sample.SnapRadius));
  }
  const auto events = gesture.Update(sample);
  if (events.MovePointer || events.Press || events.Release ||
      events.ClearPointer) {
    io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
  }
  if (events.MovePointer) io.AddMousePosEvent(events.PointerX, events.PointerY);
  if (events.Press) io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
  if (events.Release) io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
  // Off-screen after a lift: no hover or held item is left to block the
  // controller's navigation.
  if (events.ClearPointer) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
  if (events.ScrollY != 0.0F) ScrollHostMenuUnderPointer(events.ScrollY);
}

// SDL asked for the Controllers applet after a controller change; the wrap
// (oot3d_switch_controller_applet.h) did not launch it. One line per poll
// that finds requests, with what HID reports for player 1 and handheld now.
void LogSkippedControllerApplets() {
  const std::uint32_t skipped = Oot3dNativeGame::TakeSkippedControllerApplets();
  if (skipped == 0U) return;
  char text[384];
  std::snprintf(text, sizeof(text),
                "controllers: SDL asked for the Controllers applet after a controller change (skipped: "
                "launching it from the game loop froze the game, issue #11); requests=%u player1_style=0x%X "
                "player1_device=0x%X handheld_style=0x%X; pair controllers through HOME > Controllers",
                static_cast<unsigned>(skipped), static_cast<unsigned>(hidGetNpadStyleSet(HidNpadIdType_No1)),
                static_cast<unsigned>(hidGetNpadDeviceType(HidNpadIdType_No1)),
                static_cast<unsigned>(hidGetNpadStyleSet(HidNpadIdType_Handheld)));
  Oot3dNativeGame::WriteGameLog(text);
}

// The game log's "motion:" line (oot3d_switch_motion.h).
Oot3dNativeGame::SwitchMotionLog &MotionLog() {
  static Oot3dNativeGame::SwitchMotionLog log;
  return log;
}

// Player 1's sticks over SDL pad 0's devices, the handheld and npad No1
// (oot3d_switch_sticks.h), read from HID shared memory (no IPC). A single
// sideways Joy-Con on No1 gives none, as in SDL (its stick is its D-pad).
// The first time a stick comes from No1 while the handheld's is off centre
// (where SDL/libnx kept the handheld's), one game log line says so.
Oot3dNativeGame::SwitchSticks ReadPlayerOneSticks() {
  struct Pads {
    PadState Handheld{};
    PadState PlayerOne{};
    bool Logged = false;
    Pads() {
      padInitializeWithMask(&Handheld, 1ULL << HidNpadIdType_Handheld);
      padInitializeWithMask(&PlayerOne, 1ULL << HidNpadIdType_No1);
    }
  };
  static Pads pads;
  const auto read = [](PadState &pad) {
    Oot3dNativeGame::SwitchSticks sticks;
    padUpdate(&pad);
    const u32 style = padGetStyleSet(&pad);
    if (!padIsConnected(&pad) ||
        ((style & (HidNpadStyleTag_NpadJoyLeft | HidNpadStyleTag_NpadJoyRight)) != 0 &&
         (style & HidNpadStyleTag_NpadJoyDual) == 0)) {
      return sticks;
    }
    const auto stick = [&pad](u32 index) {
      const HidAnalogStickState state = padGetStickPos(&pad, index);
      return Oot3dNativeGame::SwitchStick{static_cast<std::int16_t>(std::clamp<s32>(state.x, -32767, 32767)),
                                          static_cast<std::int16_t>(std::clamp<s32>(state.y, -32767, 32767))};
    };
    sticks.Left = stick(0);
    sticks.Right = stick(1);
    return sticks;
  };
  const std::array<Oot3dNativeGame::SwitchSticks, 2> sources{read(pads.Handheld), read(pads.PlayerOne)};
  const auto merge = Oot3dNativeGame::MergeSwitchSticks(sources);
  const auto &handheld = sources[0].Left;
  if (!pads.Logged && merge.LeftSource == 1 && (handheld.X != 0 || handheld.Y != 0)) {
    pads.Logged = true;
    char text[256];
    std::snprintf(text, sizeof(text),
                  "controllers: left stick from player 1 (%d, %d) while the handheld stick reads (%d, %d) "
                  "(SDL pad 0 kept the handheld's)",
                  sources[1].Left.X, sources[1].Left.Y, handheld.X, handheld.Y);
    Oot3dNativeGame::WriteGameLog(text);
  }
  return merge.Sticks;
}

} // namespace
#endif

Oot3dNativeGame::NativeA32InputFrame
PollNativeA32Input(Fast::Fast3dWindow &window,
                   bool nativeFrontendTouchEnabled,
                   const Oot3dNativeGame::NativeA32TouchView
                       &nativeTouchView,
                   bool hostGuiVisible,
                   bool topScreenUiProfile,
                   bool topScreenFreeCameraEnabled,
                   Oot3dNativeGame::NativeControlConfigRuntime &controls,
                   [[maybe_unused]] const Oot3dNativeGame::NativeA32CtrHostServices &hostServices,
                   const Oot3dNativeGame::NativeAimProfileTransform
                       &aimTransform,
                   double samplePeriodSeconds,
                   bool guestRefreshWillConsume,
                   NativeControlPollingState &pollingState,
                   [[maybe_unused]] std::span<const oot3d::ui::UiPrimitive>
                       topScreenHudPrimitives,
                   bool widescreenMenuCorners) {
  using namespace Oot3dNativeGame;
  auto config = controls.Snapshot().Config;
  NativeControlHostInputState host;
  if (hostGuiVisible) pollingState.PendingInputSeconds = 0.0;
  host.SamplePeriodSeconds = ThreeDsRecomp::Input::ConsumeInputPeriod(
      samplePeriodSeconds, guestRefreshWillConsume || hostGuiVisible, pollingState.PendingInputSeconds);
  ThreeDsRecomp::Input::SdlControllerSelection selectedController;
  auto *context = Ship::Context::GetRawInstance();
  auto controlDeck = context != nullptr ? context->GetControlDeck() : nullptr;
  if (controlDeck != nullptr) {
    auto devices = controlDeck->GetConnectedPhysicalDeviceManager();
    if (devices != nullptr) {
      selectedController = ThreeDsRecomp::Input::ResolveSdlController(
          devices->GetConnectedSDLGamepadsForPort(0), config.PreferredControllerGuid,
          config.PreferredControllerSerial, pollingState.ControllerInstance);
    }
  }
  if (pollingState.ControllerInstance != selectedController.InstanceId) {
    pollingState.RightStickProfile = {};
    pollingState.VirtualMotion.ResetController();
    pollingState.PreviousControllerButtons = pollingState.PendingControllerButtons = 0;
  }
  pollingState.ControllerInstance = selectedController.InstanceId;
#if defined(__SWITCH__)
  LogSkippedControllerApplets();
  // L3+R3 opens/closes the debug menu (fast/oot3d/debug_menu.h). Read from the
  // physical pad even when the controller is disabled for gameplay; while the
  // menu is open the game sees it as host UI (no buttons, sticks or touch).
  {
    SDL_GameController *pad = selectedController.Controller;
    const bool left = pad && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSTICK);
    const bool right = pad && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK);
    const bool debugCombo = left && right;
#if defined(OOT3D_MM3D_BUILD)
    if (pollingState.Mm3dLayout.Poll(left, right, pad && !hostGuiVisible && !Fast::Oot3d::DebugMenuOpen()))
      Oot3dNativeGame::WriteGameLog(pollingState.Mm3dLayout.ShowBoth() ?
          "MM3D dual screens" : "MM3D top LCD full screen");
#endif
    if (pollingState.DebugMenuCombo.Update(debugCombo) && pollingState.SdlMenuCombo) Fast::Oot3d::ToggleDebugMenu();
  }
  if (Fast::Oot3d::DebugMenuOpen()) {
    hostGuiVisible = true;
    pollingState.PendingInputSeconds = 0.0;
  }
#endif
  const auto &io = ImGui::GetIO();
  const bool keyboardCaptured = hostGuiVisible || io.WantCaptureKeyboard;
  const bool mouseCaptured = hostGuiVisible;

#if defined(__SWITCH__)
  // SDL pad 0 is player 1 plus handheld. Its sensors come from
  // oot3d_switch_motion.h, which devkitPro's SDL does not report; of a
  // detached Joy-Con pair, the one of aim.gyro_joycon. Split screen's pad
  // override (player 1 on its own npad: the console's controls while
  // controller 1 is player 2's, or a lone Joy-Con): the handheld's alone.
  const auto availableMotion = SwitchMotionAvailableSource(config.GyroJoyCon, pollingState.PadOverride != nullptr);
  if (availableMotion != SwitchMotionSource::None) {
    for (auto &device : selectedController.Devices) {
      if (device.InstanceId == 0) device.HasGyroscope = device.HasAccelerometer = true;
    }
  }
#endif
  const auto selectedDevice = std::find_if(selectedController.Devices.begin(), selectedController.Devices.end(),
      [](const auto& device) { return device.Selected; });
  config = ControlsForDevice(config, selectedDevice != selectedController.Devices.end() ? &*selectedDevice : nullptr);
#if defined(__SWITCH__) && defined(OOT3D_MM3D_BUILD)
  // Match the physical labels in kSwitchPadButtonBits, including custom profiles.
  const auto label = [&](NativeControlAction action) {
    using Button = NativeGamepadButton;
    switch (config.Bindings[static_cast<size_t>(action)].Gamepad) {
      case Button::A: return "A";
      case Button::B: return "B";
      case Button::X: return "X";
      case Button::Y: return "Y";
      case Button::Back: return "-";
      case Button::Start: return "+";
      case Button::LeftStick: return "LS";
      case Button::RightStick: return "RS";
      case Button::LeftShoulder: return "ZL";
      case Button::RightShoulder: return "ZR";
      case Button::LeftTrigger: return "L";
      case Button::RightTrigger: return "R";
      case Button::DpadUp: return "Up";
      case Button::DpadDown: return "Dn";
      case Button::DpadLeft: return "Lt";
      case Button::DpadRight: return "Rt";
      default: return "-";
    }
  };
  pollingState.Mm3dItemButtons = {label(NativeControlAction::Y), label(NativeControlAction::X),
                                  label(NativeControlAction::Zl), label(NativeControlAction::Zr)};
#endif
  controls.ObserveDevices(std::move(selectedController.Devices));

  const int16_t triggerThreshold = static_cast<int16_t>(
      32767 * std::clamp(config.TriggerDeadZonePercent, 0, 95) / 100);
  class LusHostButtonSource final
      : public ThreeDsRecomp::Input::HostButtonSource {
   public:
    LusHostButtonSource(Fast::Fast3dWindow &window,
                        bool keyboardCaptured,
                        bool mouseCaptured,
                        SDL_GameController *controller,
                        int16_t triggerThreshold,
                        const NativeSwitchPadSample *pad = nullptr)
        : mWindow(window), mKeyboardCaptured(keyboardCaptured),
          mMouseCaptured(mouseCaptured), mController(controller),
          mTriggerThreshold(triggerThreshold), mPad(pad) {}

    bool IsKeyboardKeyHeld(
        NativeKeyboardKey key) const noexcept override {
      return !mKeyboardCaptured && key != NativeKeyboardKey::None && key != NativeKeyboardKey::Escape &&
             mWindow.IsKeyDown(static_cast<int32_t>(key));
    }

    bool IsMouseButtonHeld(
        NativeMouseButton button) const noexcept override {
      return !mMouseCaptured && button != NativeMouseButton::None &&
             mWindow.GetMouseState(static_cast<Ship::MouseBtn>(button));
    }

    bool IsGamepadButtonHeld(
        NativeGamepadButton binding) const noexcept override {
      if (mPad != nullptr) return NativeSwitchPadButtonSource(*mPad).IsGamepadButtonHeld(binding);
      return ThreeDsRecomp::Input::IsSdlControllerButtonHeld(mController, binding, mTriggerThreshold);
    }

   private:
    Fast::Fast3dWindow &mWindow;
    bool mKeyboardCaptured = false;
    bool mMouseCaptured = false;
    SDL_GameController *mController = nullptr;
    int16_t mTriggerThreshold = 0;
    const NativeSwitchPadSample *mPad = nullptr;
  };
  // Remapping observes the same physical source, before gameplay's device and
  // UI filters. It works even for a currently disabled device.
  LusHostButtonSource rawButtonSource(window, false, false,
      selectedController.Controller,
      triggerThreshold);
  if (hostGuiVisible) {
    controls.ObserveBindingCapture(rawButtonSource, window.IsKeyDown(Ship::LUS_KB_ESCAPE));
  } else {
    const auto phase = controls.BindingCaptureStatus().Phase;
    if (phase != ThreeDsRecomp::Input::BindingCapturePhase::Idle &&
        phase != ThreeDsRecomp::Input::BindingCapturePhase::Cancelled)
      controls.CancelBindingCapture();
  }
  // Split screen's pad=1: the handheld's buttons instead (none while host
  // UI is visible, as SDL's).
  static const NativeSwitchPadSample kNoPad{};
  const NativeSwitchPadSample *padOverride =
      pollingState.PadOverride == nullptr ? nullptr : hostGuiVisible ? &kNoPad : pollingState.PadOverride;
  LusHostButtonSource buttonSource(
      window, keyboardCaptured, mouseCaptured,
      !hostGuiVisible ? selectedController.Controller : nullptr,
      triggerThreshold, padOverride);
  const ThreeDsRecomp::Input::HostDeviceEnablement enabledDevices{
      config.KeyboardEnabled,
      config.MouseEnabled,
      config.ControllerEnabled,
  };

  for (size_t index = 0; index < kNativeControlActionCount; ++index) {
    if (hostGuiVisible) pollingState.PendingPressedActions[index] = false;
    const auto &binding = config.Bindings[index];
    const bool physicalHeld = ThreeDsRecomp::Input::IsHostBindingHeld(
        binding, enabledDevices, buttonSource);
    if (physicalHeld && !pollingState.PhysicalActions[index] &&
        static_cast<NativeControlAction>(index) !=
            NativeControlAction::Start) {
      pollingState.PendingPressedActions[index] = true;
    }
    pollingState.PhysicalActions[index] = physicalHeld;
    host.Actions[index] = physicalHeld;
    if (guestRefreshWillConsume &&
        static_cast<NativeControlAction>(index) !=
            NativeControlAction::Start) {
      host.Actions[index] =
          physicalHeld || pollingState.PendingPressedActions[index];
      pollingState.PendingPressedActions[index] = false;
    }
  }

  ThreeDsRecomp::Input::SampleSdlController(
      config.ControllerEnabled ? selectedController.Controller : nullptr, host, !hostGuiVisible,
      config.ControllerTouchpadEnabled ? config.ControllerTouchpadIndex : -1, triggerThreshold);
  if (padOverride != nullptr)
    SampleNativeSwitchPad(config.ControllerEnabled ? *padOverride : kNoPad, host);
#if defined(__SWITCH__)
  // SDL pad 0 takes each stick from the handheld unless it rests at exactly
  // (0, 0) (libnx padUpdate), so a controller on No1 never moved Link while
  // its buttons worked (oot3d_switch_sticks.h). Its sticks are replaced by
  // the merge over both devices. Not with split screen's PadOverride: player
  // 1 reads that npad alone (with pad=1, No1 is player 2's).
  std::optional<SwitchSticks> playerOneSticks;
  if (selectedController.InstanceId == 0 && padOverride == nullptr) playerOneSticks = ReadPlayerOneSticks();
  if (playerOneSticks && config.ControllerEnabled && !hostGuiVisible) {
    host.LeftStickX = playerOneSticks->Left.X;
    host.LeftStickY = playerOneSticks->Left.Y;
    host.RightStickX = playerOneSticks->Right.X;
    host.RightStickY = playerOneSticks->Right.Y;
  }
  // devkitPro's SDL has no sensor support: the console's own six-axis sensor
  // (oot3d_switch_motion.h) fills the same observation for SDL pad 0. It
  // also runs while host UI is visible so calibration from the L3+R3 menu
  // receives samples; the motion is cleared below for gameplay.
  SwitchMotionPoll switchMotion;
  bool motionWanted = false;
  if (!host.ControllerMotion.GyroscopeValid && !host.ControllerMotion.AccelerometerValid) {
    motionWanted = config.ControllerEnabled && selectedController.InstanceId == 0 &&
        (AimUsesControllerMotion(config.NativeAimSource) || controls.CalibrationStatus().Active);
    switchMotion = PollSwitchMotion(motionWanted, guestRefreshWillConsume || hostGuiVisible);
    // Same pad, another sensor (or restarted): keep the aim's owner, so the
    // new sensor aims at once after a gap without one (ResetSensor).
    if (switchMotion.SourceChanged) pollingState.VirtualMotion.ResetSensor();
    host.ControllerMotion = switchMotion.Motion;
  }
#endif
  controls.ObserveMotion(host.ControllerMotion);
  pollingState.PendingControllerButtons |= host.ControllerButtons & ~pollingState.PreviousControllerButtons;
  pollingState.PreviousControllerButtons = host.ControllerButtons;
  if (guestRefreshWillConsume) {
    host.ControllerPressed = pollingState.PendingControllerButtons;
    pollingState.PendingControllerButtons = 0;
  }
  if (hostGuiVisible) {
    pollingState.PendingControllerButtons = 0;
    host.ControllerMotion = {};
    pollingState.RightStickProfile = {};
  }

  const bool sourceUsesMouse =
      config.NativeAimSource == NativeMotionSource::Mouse ||
      config.NativeAimSource == NativeMotionSource::Automatic ||
      (topScreenUiProfile && topScreenFreeCameraEnabled &&
       (config.FreeCameraSource == NativeMotionSource::Mouse ||
        config.FreeCameraSource == NativeMotionSource::Automatic));
  const bool gameplayMouseEligible = ResolveNativeGameplayMouseOwnership(
      nativeFrontendTouchEnabled, hostGuiVisible, config.MouseEnabled,
      sourceUsesMouse);
  const bool wasCaptured = window.IsMouseCaptured();
  window.SetMouseCapture(gameplayMouseEligible && config.CaptureMouseInGameplay);
  window.SetCursorVisibility(!window.IsMouseCaptured());
  const bool gameplayMouseOwned = gameplayMouseEligible && !window.IsMouseCaptureReleased();
  bool mouseCaptureChanged =
      gameplayMouseOwned != pollingState.GameplayMouseOwned || wasCaptured != window.IsMouseCaptured();
  pollingState.MouseEligiblePolls += gameplayMouseEligible ? 1U : 0U;
  pollingState.MouseReleasedPolls += window.IsMouseCaptureReleased() ? 1U : 0U;
  pollingState.MouseHostUiPolls += hostGuiVisible ? 1U : 0U;
  pollingState.MouseNativeUiPolls += nativeFrontendTouchEnabled ? 1U : 0U;
  pollingState.MouseCaptureTransitions += mouseCaptureChanged ? 1U : 0U;
  pollingState.GameplayMouseOwned = gameplayMouseOwned;
  // SDL relative motion is an accumulator. Drain it even while ImGui owns the
  // pointer so menu movement and capture warps cannot leak into gameplay.
  const auto mouseDelta = window.GetMouseDelta();
  pollingState.MouseMovementPolls += mouseDelta.x != 0 || mouseDelta.y != 0 ? 1U : 0U;
  pollingState.DevMouseDeltaX += mouseDelta.x;
  pollingState.DevMouseDeltaY += mouseDelta.y;
  pollingState.DevMouseRightHeld = window.GetMouseState(Ship::LUS_MOUSE_BTN_RIGHT);
  {
    // Up-positive raw axes: SDL's, or player 1's merged sticks on the Switch.
    SDL_GameController *pad = selectedController.Controller;
    const auto sdlAxis = [pad](SDL_GameControllerAxis which) -> std::int32_t {
      return pad != nullptr ? SDL_GameControllerGetAxis(pad, which) : 0;
    };
    std::array<std::int32_t, 4> raw{sdlAxis(SDL_CONTROLLER_AXIS_LEFTX), -sdlAxis(SDL_CONTROLLER_AXIS_LEFTY),
                                    sdlAxis(SDL_CONTROLLER_AXIS_RIGHTX), -sdlAxis(SDL_CONTROLLER_AXIS_RIGHTY)};
#if defined(__SWITCH__)
    if (playerOneSticks) {
      raw = {playerOneSticks->Left.X, playerOneSticks->Left.Y, playerOneSticks->Right.X,
             playerOneSticks->Right.Y};
    }
#endif
    const auto axis = [](std::int32_t value32) {
      const float value = static_cast<float>(value32) / 32767.0F;
      constexpr float kDeadZone = 0.2F;
      return std::abs(value) < kDeadZone ? 0.0F
          : std::clamp((value - std::copysign(kDeadZone, value)) / (1.0F - kDeadZone), -1.0F, 1.0F);
    };
    pollingState.DevPadLeftStick = {axis(raw[0]), axis(raw[1])};
    pollingState.DevPadRightStick = {axis(raw[2]), axis(raw[3])};
    pollingState.DevPadLeftShoulder =
        pad != nullptr && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER) != 0;
    pollingState.DevPadRightShoulder =
        pad != nullptr && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) != 0;
  }
  if (gameplayMouseOwned && !mouseCaptureChanged) {
    pollingState.PendingMouseDeltaX += mouseDelta.x;
    pollingState.PendingMouseDeltaY += mouseDelta.y;
    if (guestRefreshWillConsume) {
      host.MouseDeltaX = static_cast<int32_t>(std::clamp<int64_t>(
          pollingState.PendingMouseDeltaX, INT32_MIN, INT32_MAX));
      host.MouseDeltaY = static_cast<int32_t>(std::clamp<int64_t>(
          pollingState.PendingMouseDeltaY, INT32_MIN, INT32_MAX));
      pollingState.PendingMouseDeltaX = 0;
      pollingState.PendingMouseDeltaY = 0;
    }
  } else {
    pollingState.PendingMouseDeltaX = 0;
    pollingState.PendingMouseDeltaY = 0;
  }

#if defined(__SWITCH__)
  // Sampled every poll: each finger gets its owner when it lands (the native
  // page touch, a gameplay HUD control, the aim, the host menu, or nothing),
  // so a press that landed outside a touch-enabled page is never replayed
  // when one opens.
  const bool hudTouchEligible =
      topScreenUiProfile && !nativeFrontendTouchEnabled && !hostGuiVisible;
  // Split screen: the HUD is drawn on the left half's canvas.
  const auto hudTargets =
      hudTouchEligible
          ? ResolveTopScreenHudTouchTargets(
                topScreenHudPrimitives,
                pollingState.HudOnLeftHalf ? window.GetWidth() / 2U : window.GetWidth(),
                window.GetHeight())
          : TopScreenHudTouchTargets{};
  auto &touchScreen = SwitchTouch();
  ObserveSwitchTouchScreen(touchScreen);
  const auto switchTouch = ResolveTopScreenTouchPoll(
      touchScreen.Tracker,
      {nativeFrontendTouchEnabled, hostGuiVisible, &hudTargets,
       window.GetWidth(), window.GetHeight(), config.TouchAimEnabled},
      guestRefreshWillConsume);
  FeedHostMenuTouch(touchScreen.MenuGesture, switchTouch);
  // A drag aims through the native aim sources, next to the right stick and
  // the gyro (aim.touch_degrees_per_pixel; nonzero only on consuming polls).
  host.TouchAimDeltaX = switchTouch.AimDeltaX;
  host.TouchAimDeltaY = switchTouch.AimDeltaY;
#endif
  auto frame = MapNativeControlInput(config, host, aimTransform,
                                     &pollingState.RightStickProfile,
                                     guestRefreshWillConsume,
                                     &pollingState.VirtualMotion);
#if defined(__SWITCH__)
  // A tapped HUD control presses the physical control it pictures.
  frame.Hid.Buttons |= switchTouch.HudButtons;
  // The physical gyro reached this poll's aim: a controller source with a
  // valid gyro, or automatic aim on the physical base (not virtual motion).
  // Host UI clears the motion above, so its polls count as not.
  const bool physicalAim = host.ControllerMotion.GyroscopeValid &&
      (config.NativeAimSource == NativeMotionSource::ControllerGyroscope ||
       config.NativeAimSource == NativeMotionSource::ControllerMotion ||
       (config.NativeAimSource == NativeMotionSource::Automatic && !pollingState.VirtualMotion.Active));
  const auto guestMotion = hostServices.HidRuntimeProfile();
  if (auto line = MotionLog().Observe(
          {motionWanted, selectedController.InstanceId, availableMotion, switchMotion.Running,
           switchMotion.StartResult, switchMotion.SamplesAdded, switchMotion.Motion.GyroscopeValid,
           switchMotion.Restarted, physicalAim,
           hostServices.HidGyroscopeEnabled(), guestMotion.GyroscopeSamplesWritten,
           guestMotion.NonzeroGyroscopeSamplesWritten, config.GyroJoyCon},
          armTicksToNs(armGetSystemTick()) / 1000U))
    WriteGameLog(std::move(*line));
#endif
  if (nativeFrontendTouchEnabled && !hostGuiVisible) {
    if (window.IsMouseCaptured()) {
      window.SetMouseCapture(false);
    }
    window.SetCursorVisibility(true);
    auto pointer = window.GetMousePos();
    bool pointerPressed = window.GetMouseState(Ship::LUS_MOUSE_BTN_LEFT);
#if defined(__SWITCH__)
    if (switchTouch.PagePressed) {
      pointer.x = static_cast<int32_t>(
          switchTouch.PageX * static_cast<float>(window.GetWidth()));
      pointer.y = static_cast<int32_t>(
          switchTouch.PageY * static_cast<float>(window.GetHeight()));
      pointerPressed = true;
    }
#endif
    if (widescreenMenuCorners && !nativeTouchView.Saria) {
      // The OpenGL widescreen draws the relocated lower menu's bottom
      // corners (the BACK tab) at the window's corners
      // (gl_widescreen_menu_policy.h); a touch there goes back to the corner
      // of the menu the game expects.
      const auto remapped = Fast::Oot3d::RemapGlWidescreenCornerPointer(
          static_cast<float>(pointer.x), static_cast<float>(pointer.y),
          static_cast<float>(window.GetWidth()),
          static_cast<float>(window.GetHeight()));
      pointer.x = static_cast<int32_t>(remapped.X);
      pointer.y = static_cast<int32_t>(remapped.Y);
    }
    uint32_t touchWidth = window.GetWidth();
#if defined(__SWITCH__) && defined(OOT3D_MM3D_BUILD)
    if (pollingState.Mm3dLayout.ShowBoth()) {
      const auto left = Oot3dNativeGame::Mm3dDisplay::TopWidth(touchWidth);
      pointer.x -= static_cast<int32_t>(left);
      touchWidth -= left;
    } else if (pollingState.Mm3dLayout.Menu()) {
      touchWidth = Oot3dNativeGame::Mm3dDisplay::InventoryWidth(touchWidth);
    } else if (pollingState.Mm3dLayout.Enabled) {
      pointerPressed = false;
    }
#endif
    const auto touch = Oot3dNativeGame::MapHostPointerToNativeA32Touch(
        pointer.x, pointer.y, touchWidth, window.GetHeight(),
        pointerPressed, nativeTouchView);
    frame.Hid.TouchX = touch.X;
    frame.Hid.TouchY = touch.Y;
    frame.Hid.TouchPressed = touch.Pressed;
    if (!frame.Hid.TouchPressed) {
      const auto pad = ThreeDsRecomp::Input::MapNormalizedTouch(host.ControllerTouch);
      if (pad.Pressed) {
        frame.Hid.TouchX = pad.X;
        frame.Hid.TouchY = pad.Y;
        frame.Hid.TouchPressed = true;
      }
    }
  }
  ApplyNativeControlShortcutTouch(host, frame);
  // Player 1 on a sideways Joy-Con (PadOverride): its shift layer's View and
  // Ocarina; a press shorter than a refresh waits for one, as the buttons'.
  const std::array<bool, 2> shortcuts{
      padOverride != nullptr && config.ControllerEnabled && padOverride->View,
      padOverride != nullptr && config.ControllerEnabled && padOverride->Ocarina};
  std::array<bool, 2> shortcutHeld{};
  for (size_t index = 0; index < shortcuts.size(); ++index) {
    if (shortcuts[index] && !pollingState.ShortcutHeld[index]) pollingState.ShortcutPending[index] = true;
    pollingState.ShortcutHeld[index] = shortcuts[index];
    shortcutHeld[index] = shortcuts[index];
    if (guestRefreshWillConsume) {
      shortcutHeld[index] = shortcutHeld[index] || pollingState.ShortcutPending[index];
      pollingState.ShortcutPending[index] = false;
    }
  }
  frame.ViewHeld = shortcutHeld[0];
  frame.OcarinaHeld = shortcutHeld[1];
  frame.ShiftHeld = padOverride != nullptr && config.ControllerEnabled && padOverride->Shift;
  // Its controller itself, menu or not (the D-pad stays hidden under it).
  frame.NoDpad = pollingState.PadOverride != nullptr && pollingState.PadOverride->Sideways;
  return frame;
}

Oot3dNativeGame::NativeA32InputFrame ResolveNativeA32GuestInput(
    const Oot3dNativeGame::NativeA32InputFrame &physical,
    const Oot3dNativeGame::NativeA32InputTimeline &timeline,
    uint32_t guestFrameIndex, uint32_t runFrameIndex,
    bool nativeFrontendTouchEnabled,
    bool topScreenStartRoutingEligible, bool topScreenUiProfile,
    Oot3dNativeGame::NativeA32PolledButtonLatch &startButtonLatch,
    Oot3dNativeGame::TopScreenStartRoutingState &startRoutingState) {
  auto resolved = physical;
  if (timeline.Enabled()) {
    resolved = timeline.Sample(guestFrameIndex, runFrameIndex);
    resolved.Exit = physical.Exit;
  } else {
    const uint32_t start = Oot3dNativeGame::NativeA32HidButtonMask(
        Oot3dNativeGame::NativeA32HidButton::Start);
    const bool physicalStartHeld = (resolved.Hid.Buttons & start) != 0U;
    if (Oot3dNativeGame::ResolveNativeA32PolledButton(
            physicalStartHeld, startButtonLatch)) {
      resolved.Hid.Buttons |= start;
    } else {
      resolved.Hid.Buttons &= ~start;
    }
  }
  Oot3dNativeGame::ApplyTopScreenStartRouting(
      resolved, topScreenUiProfile, topScreenStartRoutingEligible,
      nativeFrontendTouchEnabled, true, startRoutingState);
  return resolved;
}

bool ResolveNativeA32TouchInputEnabled(
    Oot3dNativeGame::NativeA32Memory &memory,
    const Oot3dNativeGame::Oot3dNativeUiLifecycleBridge &uiLifecycleBridge,
    const NativeCandidateDispatchState &dispatch) {
#if defined(__SWITCH__) && defined(OOT3D_MM3D_BUILD)
  // The right LCD is a touch surface even without OoT lifecycle callbacks.
  if (!dispatch.TopScreenUiProfile) return true;
#endif
  bool nativePageActive = false;
  if (dispatch.TopScreenUiProfile) {
    Oot3dNativeGame::TopScreenPauseDrawInputs pauseInputs;
    nativePageActive =
        Oot3dNativeGame::ReadTopScreenPauseDrawInputs(memory, &pauseInputs) &&
        Oot3dNativeGame::TopScreenNativeTouchPageActive(
            pauseInputs,
            dispatch.TopScreenTouchCoordinateRoute.RuntimeSceneLatch,
            dispatch.TopScreenRendererVisibilityRoute);
  }
  return Oot3dNativeGame::ResolveNativeA32TouchInputEnabled(
      dispatch.TopScreenUiProfile,
      uiLifecycleBridge.NativeTouchPresentationActive(),
      // A touch on the title also reveals the withheld version choice.
      uiLifecycleBridge.NativeFrontendPresentationActive() ||
          uiLifecycleBridge.NativeVersionChoiceAwaitingReveal(),
      nativePageActive);
}

Oot3dNativeGame::NativeA32TouchView ResolveNativeA32TouchPresentation(
    Oot3dNativeGame::NativeA32Memory &memory, bool topScreenUiProfile,
    Oot3dNativeGame::SariaPauseRuntime *sariaPause) {
  using Oot3dNativeGame::NativeA32TouchPresentation;
  if (!topScreenUiProfile) {
    return {NativeA32TouchPresentation::NativeLowerScreen320x240, std::nullopt};
  }
  // SariaUI draws its routed pages its own way: each part where its layout
  // puts it.
  if (sariaPause != nullptr) {
    if (auto saria = sariaPause->TouchView(memory)) {
      return {NativeA32TouchPresentation::TopScreenCentredPage, std::move(saria)};
    }
  }
  // A failed read leaves every page flag false: the centred page.
  Oot3dNativeGame::TopScreenWidePageState page;
  return {Oot3dNativeGame::ReadTopScreenWidePageState(memory, &page) &&
                  page.ItemsActive
              ? NativeA32TouchPresentation::TopScreenWideItemsPage
          // The System page (drawn centred) owns touch while it is open.
          : page.DungeonMapActive && !page.SystemActive
              ? NativeA32TouchPresentation::TopScreenWideDungeonMapPage
              : NativeA32TouchPresentation::TopScreenCentredPage,
          std::nullopt};
}

} // namespace Oot3dA32Window
