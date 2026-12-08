#pragma once

// The console's own motion sensors as the controller motion of
// PollNativeA32Input (oot3d_switch_motion.cpp).
//
// devkitPro's SDL2 Switch driver has no sensor support, so on the Switch the
// SDL path never reports a gyro. This module reads libnx's six-axis sensor of
// the device behind SDL pad 0 (player 1 or handheld) and converts it to the
// 3DS frame and units that host.ControllerMotion carries (ConvertSdlMotion's
// output). Everything downstream (calibration, aim.source, sensitivity,
// inversion, the guest HID ring) then treats it like any SDL gyro.
//
// Sources, in order of preference (SwitchMotionSourceSelector):
//   - player 1 Pro Controller (FullKey);
//   - player 1 dual Joy-Con pair: the Joy-Con of aim.gyro_joycon (the right
//     one, the aiming hand, unless the player picks the left one); the other
//     one only once the chosen one has been disconnected for a while;
//   - Handheld (the Switch Lite, or Joy-Cons attached to the console).
// Player 1 comes first so a Pro Controller paired to a Lite wins over the
// Lite's built-in sensor. Player 1 never reads a lone sideways Joy-Con.
//
// Split screen: player 2's sensor is its own controller's alone
// (SwitchPlayerTwoMotion, on its thread): a Pro Controller, a pair's
// Joy-Con of aim.gyro_joycon, or a lone Joy-Con held sideways, its axes
// turned to that hold (SwitchSixAxisHeldSideways). Player 1's never reads
// player 2's controller (PlayerOneMotionDevices) and player 2's never
// reads anything but its own npad (PlayerTwoSensorHandle).
//
// The conversion, the averaging and the game log's "motion:" line
// (SwitchMotionLog) are pure and tested on the host
// (oot3d_switch_motion_tests.cpp); only the libnx part is Switch-only.

#include "oot3d_native_a32_input.h"
#include "oot3d_native_control_config.h"
#include "three_ds_input.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

// HidSixAxisSensorState as libnx reports it, in the Switch frame: +X right,
// +Y toward the top edge, +Z out of the screen. Acceleration in G pointing
// along gravity (face up at rest reads (0, 0, -1)); angular velocity in
// revolutions per second, counter-clockwise positive (1.0 = 360 deg/s).
struct SwitchSixAxisSample {
  std::uint64_t SamplingNumber = 0;
  std::uint64_t DeltaTimeNanoseconds = 0;
  std::array<float, 3> Acceleration{};
  std::array<float, 3> AngularVelocity{};
  bool Connected = false;
  std::uint32_t Attributes = 0;
};

// Captured during the existing LIFO read, never by a second sensor read.
struct SwitchSixAxisRead {
  std::size_t Count = 0;
  std::size_t SamplesAdded = 0;
  SwitchSixAxisSample Newest;
  bool Baseline = false;
  bool Stale = false;
};

// Switch frame -> 3DS frame (cross-checked against yuzu, Ryujinx, Akira and
// borealis; equal to Switch -> SDL -> ConvertSdlMotion):
//   accelerometer [G]     = (-a.x, +a.z, +a.y)
//   gyroscope     [deg/s] = 360 * (-w.x, +w.z, +w.y)
// Both are the same proper rotation, so a physical rotation stays coherent
// between the two sensors. Timestamps are left at zero.
[[nodiscard]] ThreeDsRecomp::Input::MotionObservation ConvertSwitchSixAxis(
    const std::array<float, 3>& accelerationG,
    const std::array<float, 3>& angularVelocityRevolutionsPerSecond) noexcept;

// A lone Joy-Con held sideways (split screen, MapSidewaysJoyCon): one of its
// six-axis vectors as HID reports it (the Switch frame of the Joy-Con held
// upright, as in a pair) in the frame of the sideways hold, so tilting it
// reads as tilting a controller held that way. The turn of
// MapSidewaysJoyCon's stick: the left Joy-Con a quarter counter-clockwise
// (rail up, stick on the left), (x, y, z) -> (-y, x, z); the right one a
// quarter clockwise (rail up, stick on the left), (x, y, z) -> (y, -x, z).
// A proper rotation about Z, the same for both sensors.
[[nodiscard]] std::array<float, 3> SwitchSixAxisHeldSideways(const std::array<float, 3>& upright,
                                                             NativeJoyConSide side) noexcept;

// Turns the six-axis LIFO (about 200 Hz, 17 entries) into one observation per
// poll. The host polls once per presented frame and the guest consumes input
// only on some polls, while its gyro ring repeats one value for every tick of
// a refresh; the latest sample alone would alias, so this reports the
// time-weighted mean of every sample since the last consumed poll.
class SwitchMotionAccumulator {
 public:
  // Sensor data older than this is reported as unavailable (a stopped sensor
  // leaves its last state in the LIFO).
  static constexpr std::uint64_t StaleMicroseconds = 200'000;
  // Used when a sample carries no delta time.
  static constexpr std::uint64_t DefaultDeltaNanoseconds = 5'000'000;

  // Forgets every sample; the next Observe only takes the newest entry.
  // `sideways`: the sensor is a lone Joy-Con's, held that way (Take turns
  // its axes, SwitchSixAxisHeldSideways).
  void Reset(std::uint64_t nowMicroseconds, std::optional<NativeJoyConSide> sideways = std::nullopt) noexcept;

  // `newestFirst` is the LIFO as hidGetSixAxisSensorStates returns it.
  // Entries with a sampling number above the last one seen are added, oldest
  // first. Returns how many were added.
  std::size_t Observe(std::span<const SwitchSixAxisSample> newestFirst,
                      std::uint64_t nowMicroseconds, SwitchSixAxisRead *diagnostic = nullptr) noexcept;

  // This poll's motion: the mean since the last consumed poll, or the last
  // reported value when nothing arrived since then. The timestamp only
  // advances with new samples, so calibration counts each window once.
  // Invalid when the newest sample is stale. `consume` starts a new window.
  [[nodiscard]] ThreeDsRecomp::Input::MotionObservation Take(
      bool consume, std::uint64_t nowMicroseconds) noexcept;

  [[nodiscard]] bool Stale(std::uint64_t nowMicroseconds) const noexcept {
    return nowMicroseconds - mLastSampleMicroseconds > StaleMicroseconds;
  }

 private:
  std::array<double, 3> mAccelerationSum{};
  std::array<double, 3> mAngularVelocitySum{};
  double mSeconds = 0.0;
  std::uint64_t mLastSamplingNumber = 0;
  bool mHasSamplingNumber = false;
  std::uint64_t mLastSampleMicroseconds = 0;
  std::uint64_t mWindowMicroseconds = 0;
  ThreeDsRecomp::Input::MotionObservation mLast;
  std::optional<NativeJoyConSide> mSideways;
};

// The sensor PollSwitchMotion reads (the order of preference above), and
// player 2's (SelectPlayerTwoSensor): JoyLeft and JoyRight, a lone Joy-Con
// in single assignment.
enum class SwitchMotionSource : std::uint8_t { None, FullKey, JoyDualLeft, JoyDualRight, Handheld, JoyLeft, JoyRight };

// none, fullkey, joy-dual-left, joy-dual-right, handheld, joy-left, joy-right.
[[nodiscard]] const char *SwitchMotionSourceName(SwitchMotionSource source) noexcept;

// aim.source reads the controller's motion (player 1's `wanted` beside
// calibration, player 2's gyro on or off): automatic or a controller source.
[[nodiscard]] constexpr bool AimUsesControllerMotion(NativeMotionSource source) noexcept {
  return source == NativeMotionSource::Automatic || source == NativeMotionSource::ControllerGyroscope ||
         source == NativeMotionSource::ControllerAccelerometer || source == NativeMotionSource::ControllerMotion;
}

// What HID reports for player 1 and handheld, as SwitchMotionSourceSelector
// reads it: a connected device of each supported style; for a dual Joy-Con
// pair, which of its two Joy-Cons are connected.
struct SwitchMotionDevices {
  bool FullKey = false;
  bool JoyDualLeft = false;
  bool JoyDualRight = false;
  bool Handheld = false;
};

// Split screen: while player 1 reads the console's own controls alone
// (the session's pad override: controller 1 offered to or played by player
// 2), controller 1's sensors are player 2's: only the handheld's are
// player 1's.
[[nodiscard]] constexpr SwitchMotionDevices PlayerOneMotionDevices(SwitchMotionDevices devices,
                                                                   bool handheldOnly) noexcept {
  if (!handheldOnly) return devices;
  return {.Handheld = devices.Handheld};
}

// Picks the sensor in the order of preference above. Of a dual pair the
// chosen Joy-Con (aim.gyro_joycon) is kept: the other one is read only once
// the chosen one has been missing for FallbackMicroseconds. In a player's
// log (11/13) the Joy-Cons of a pair kept dropping and coming back (device
// bits 0x30, 0x20, 0x30, 0x10, 0x30 within a minute), and detaching the pair
// connected the left Joy-Con 1.6 s before the right one; each time the right
// one was missing the sensor moved to the left hand. While the chosen one is
// awaited no Joy-Con is read (the aim holds its pose).
class SwitchMotionSourceSelector {
 public:
  static constexpr std::uint64_t FallbackMicroseconds = 3'000'000;

  [[nodiscard]] SwitchMotionSource Select(const SwitchMotionDevices &devices, NativeGyroJoyCon joyCon,
                                          std::uint64_t nowMicroseconds) noexcept;

 private:
  // The chosen Joy-Con is missing while the other one is connected, since.
  bool mAwaiting = false;
  std::uint64_t mAwaitingSinceMicroseconds = 0;
};

// libnx's HidNpadStyleTag bits and HidNpadIdType values the sensors use
// (static_assert'ed against libnx on the Switch).
inline constexpr std::uint32_t kSwitchNpadStyleFullKey = 1U << 0U;
inline constexpr std::uint32_t kSwitchNpadStyleHandheld = 1U << 1U;
inline constexpr std::uint32_t kSwitchNpadStyleJoyDual = 1U << 2U;
inline constexpr std::uint32_t kSwitchNpadStyleJoyLeft = 1U << 3U;
inline constexpr std::uint32_t kSwitchNpadStyleJoyRight = 1U << 4U;
inline constexpr std::uint32_t kSwitchNpadIdNo1 = 0U;
inline constexpr std::uint32_t kSwitchNpadIdHandheld = 0x20U;

// Player 2's controller (split screen) as its npad reports it
// (SplitScreenNpad): the styles HID gives a sensor for, which Joy-Cons of a
// pair are connected, and the side it is read sideways as (a lone Joy-Con
// in single assignment or alone in a pair's, or the joycon_test word).
struct SwitchPlayerTwoDevice {
  bool FullKey = false;
  bool JoyDualLeft = false;
  bool JoyDualRight = false;
  bool JoyLeft = false;
  bool JoyRight = false;
  std::optional<NativeJoyConSide> Sideways;
};

struct SwitchPlayerTwoSensor {
  SwitchMotionSource Source = SwitchMotionSource::None;
  // Read sideways: its axes turned to that hold (SwitchSixAxisHeldSideways).
  std::optional<NativeJoyConSide> Sideways;
  bool operator==(const SwitchPlayerTwoSensor &) const = default;
};

// Player 2's sensor: a Pro Controller's; of a pair with both Joy-Cons the
// one of aim.gyro_joycon (as player 1's); a lone Joy-Con's own (JoyLeft or
// JoyRight, or the one side of a pair, read sideways at once as its buttons
// are). The sensor is held as the controller is read (Sideways). Never the
// handheld's: player 2 has no part of the console.
[[nodiscard]] SwitchPlayerTwoSensor SelectPlayerTwoSensor(const SwitchPlayerTwoDevice &device,
                                                          NativeGyroJoyCon joyCon) noexcept;

// The hidGetSixAxisSensorHandles call for one sensor: npad id, style, how
// many handles (a pair's style gives two: left, right) and which to use.
struct SwitchSixAxisHandleRequest {
  std::uint32_t NpadId = 0;
  std::uint32_t Style = 0;
  std::int32_t Count = 1;
  std::int32_t Index = 0;
  bool operator==(const SwitchSixAxisHandleRequest &) const = default;
};

// Player 2's sensor handle: on controller `number`'s npad (No1 + number - 1)
// only; none for a number outside 1-8, None or the handheld.
[[nodiscard]] std::optional<SwitchSixAxisHandleRequest> PlayerTwoSensorHandle(std::uint32_t number,
                                                                            SwitchMotionSource source) noexcept;

// The game log's lines for player 2's sensor (SwitchPlayerTwoMotion), at
// the join and at each change:
//   motion: player 2 sensor=<name> ready (controller N, held sideways left|right / upright)
//   motion: player 2 sensor=<name> start failed rc=0x.. (controller N)
//   motion: player 2 sensor=<name> stopped (<why>)
//   motion: player 2 sensor=<name> restarted (its data stopped)
//   motion: player 2 sensor=none (<why>)
enum class SwitchPlayerTwoMotionEvent : std::uint8_t { Ready, StartFailed, Stopped, Restarted, None };
[[nodiscard]] std::string SwitchPlayerTwoMotionLine(SwitchPlayerTwoMotionEvent event,
                                                    const SwitchPlayerTwoSensor &sensor, std::uint32_t number,
                                                    std::uint32_t result, const char *why);

// P2's complete input path, sampled on its own thread before and after the
// guest refresh. Numeric storage only; vectors below are the latest values.
struct SwitchMotionDiagnosticState {
  std::uint32_t Controller = 0;
  std::uint32_t Style = 0;
  std::uint32_t PadAttributes = 0;
  int Sideways = -1; // -1 upright, 0 left, 1 right
  bool ControllerEnabled = false;
  NativeMotionSource AimSource = NativeMotionSource::Automatic;
  float GyroscopeSensitivity = 1.0F;
  float AccelerometerSensitivity = 1.0F;
  bool InvertX = false;
  bool InvertY = false;
  bool InFocus = false;
  bool HandleValid = false;
  std::uint32_t Handle = 0;
  std::uint32_t HandleResult = 0;
  std::uint32_t RestartStopResult = 0;
  std::uint32_t RestartStartResult = 0;
  bool Stale = false;
  bool ReadPresent = false;
  bool Connected = false;
  bool ConvertedValid = false;
  bool MappedValid = false;
  bool FinalValid = false;
  ThreeDsRecomp::Input::VirtualMotionState::Owner Owner = ThreeDsRecomp::Input::VirtualMotionState::Owner::None;
  bool VirtualActive = false;
  bool PhysicalBase = false;
  bool RingMapped = false;
  std::uint32_t GameMode = UINT32_MAX;
  bool PageOpen = false;
  bool ViewEligible = false;
  bool operator==(const SwitchMotionDiagnosticState &) const = default;
};

struct SwitchMotionDiagnostics {
  SwitchMotionDiagnosticState State;
  SwitchSixAxisRead Read;
  ThreeDsRecomp::Input::MotionObservation Converted;
  ThreeDsRecomp::Input::HidState Mapped;
  ThreeDsRecomp::Input::HidState Final;
  std::array<std::int16_t, 3> LastRing{};
  std::uint32_t RingIndex = 0;
  std::uint64_t ViewActivations = 0;
};

// One input poll as the game log's motion line counts it.
struct SwitchMotionLogSample {
  // PollSwitchMotion's `wanted`: controller enabled, SDL pad 0 selected and
  // aim.source using controller motion (or calibration running).
  bool Wanted = false;
  // The SDL pad gameplay reads (-1: none). Only pad 0 has the sensor.
  std::int32_t ControllerInstance = -1;
  // The sensor a poll would pick whether wanted or not, and the one running.
  SwitchMotionSource Available = SwitchMotionSource::None;
  SwitchMotionSource Running = SwitchMotionSource::None;
  // hidStartSixAxisSensor's result for the running sensor (0 = started).
  std::uint32_t StartResult = 0;
  // New LIFO samples taken by this poll, and whether it reported a gyro.
  std::size_t SamplesAdded = 0;
  bool GyroscopeValid = false;
  // The sensor was started again after its data stalled.
  bool Restarted = false;
  // The aim the game got this poll came from the physical gyro.
  bool PhysicalAim = false;
  // This guest instance's own HID profile and EnableGyroscopeLow state.
  bool GuestGyroscopeEnabled = false;
  std::uint64_t GuestGyroscopeSamples = 0;
  std::uint64_t GuestNonzeroGyroscopeSamples = 0;
  // aim.gyro_joycon: the Joy-Con of a dual pair the sensor follows.
  NativeGyroJoyCon GyroJoyCon = NativeGyroJoyCon::Right;
  std::optional<SwitchMotionDiagnostics> Diagnostics;
};

// Each instance owns its log. P1 uses the default minute interval; P2 uses
// five seconds and adds the fixed-size diagnostic path above. Startup and
// state changes also emit, bounded to one change line per second. Counters
// cover all polls since the preceding line (including this poll); state and
// vectors are this poll's, while peaks cover the whole window. Ring deltas
// use this instance's profile and rebase on a guest state load. No allocation
// unless a line is due; called only on the owning instance's game thread.
class SwitchMotionLog {
 public:
  static constexpr std::uint64_t IntervalMicroseconds = 60'000'000;
  explicit SwitchMotionLog(std::uint64_t intervalMicroseconds = IntervalMicroseconds) noexcept
      : mIntervalMicroseconds(intervalMicroseconds) {}

  [[nodiscard]] std::optional<std::string> Observe(const SwitchMotionLogSample &sample,
                                                   std::uint64_t nowMicroseconds);

 private:
  struct Key {
    bool Wanted = false;
    std::int32_t ControllerInstance = -1;
    SwitchMotionSource Available = SwitchMotionSource::None;
    SwitchMotionSource Running = SwitchMotionSource::None;
    std::uint32_t StartResult = 0;
    bool GuestGyroscopeEnabled = false;
    NativeGyroJoyCon GyroJoyCon = NativeGyroJoyCon::Right;
    std::optional<SwitchMotionDiagnosticState> DiagnosticState;
    bool operator==(const Key &) const = default;
  };
  bool mStarted = false;
  Key mKey;
  std::uint64_t mWindowStartMicroseconds = 0;
  std::uint64_t mPolls = 0;
  std::uint64_t mWantedPolls = 0;
  std::uint64_t mSamples = 0;
  std::uint64_t mValidPolls = 0;
  std::uint64_t mRestarts = 0;
  std::uint64_t mPhysicalAimPolls = 0;
  std::uint64_t mIntervalMicroseconds;
  std::uint64_t mGuestSamplesSeen = 0;
  std::uint64_t mGuestNonzeroSeen = 0;
  std::uint64_t mGuestSamples = 0;
  std::uint64_t mGuestNonzero = 0;
  std::uint64_t mEmptyReads = 0;
  std::uint64_t mBaselines = 0;
  std::uint64_t mStalePolls = 0;
  std::uint64_t mMappedValidPolls = 0;
  std::uint64_t mFinalValidPolls = 0;
  // Absolute axis peaks: raw rps, converted/mapped/final dps, ring int16.
  std::array<std::array<float, 3>, 5> mPeaks{};
};

#if defined(__SWITCH__)
struct SwitchMotionPoll {
  ThreeDsRecomp::Input::MotionObservation Motion;
  // The sensor in use changed (or restarted): the caller re-aligns the pose
  // to it (VirtualMotionState::ResetSensor).
  bool SourceChanged = false;
  // For the motion log line (SwitchMotionLogSample).
  SwitchMotionSource Running = SwitchMotionSource::None;
  std::uint32_t StartResult = 0;
  std::size_t SamplesAdded = 0;
  bool Restarted = false;
};

// The sensor of player 1 or handheld this poll reads, None when no supported
// one is connected (SwitchMotionSourceSelector over HID's shared memory, no
// IPC); `handheldOnly`: the handheld's alone (PlayerOneMotionDevices).
// Called once per poll, before PollSwitchMotion, which starts the sensor
// picked here. Game thread only.
[[nodiscard]] SwitchMotionSource SwitchMotionAvailableSource(NativeGyroJoyCon joyCon, bool handheldOnly) noexcept;

// Game thread only. `wanted` false stops the sensor (no IMU streaming while
// nothing uses it). Starts and stops the sensor on device changes, restarts
// it after focus regain or resume and when its data stalls, and reads the
// LIFO every call. `consume` mirrors the guest consuming this poll's input.
[[nodiscard]] SwitchMotionPoll PollSwitchMotion(bool wanted, bool consume) noexcept;

// Player 2's sensor (split screen), on its thread (SplitScreenPlayerTwo's
// input): its own controller `number`'s, nothing else's. Made at the join;
// Stop when player 2 leaves (the destructor stops it too). Read each refresh
// starts the sensor SelectPlayerTwoSensor picks, stops and starts it when
// the controller changes (a pair's side gone, a lone Joy-Con switched to
// single assignment, a disconnect), stops it out of focus and while `off`,
// and restarts it when its data stalls. One instance per player 2.
class SwitchPlayerTwoMotion {
 public:
  explicit SwitchPlayerTwoMotion(std::uint32_t number) noexcept : mNumber(number) {}
  ~SwitchPlayerTwoMotion();
  SwitchPlayerTwoMotion(const SwitchPlayerTwoMotion &) = delete;
  SwitchPlayerTwoMotion &operator=(const SwitchPlayerTwoMotion &) = delete;

  struct Poll {
    ThreeDsRecomp::Input::MotionObservation Motion;
    // Another sensor (or a restart): the caller re-aligns its pose
    // (VirtualMotionState::ResetSensor).
    bool SensorChanged = false;
    SwitchSixAxisRead Read;
    SwitchMotionSource Running = SwitchMotionSource::None;
    bool InFocus = false;
    bool HandleValid = false;
    std::uint32_t Handle = 0;
    std::uint32_t HandleResult = 0;
    std::uint32_t StartResult = 0;
    bool Restarted = false;
    std::uint32_t RestartStopResult = 0;
    std::uint32_t RestartStartResult = 0;
    // For the game log (SwitchPlayerTwoMotionLine); empty unless something
    // changed.
    std::vector<std::string> Lines;
  };
  // `off`: why no sensor is wanted (aim.source, player 2 leaving), null
  // when one is. `consume`: the guest consumes this read.
  [[nodiscard]] Poll Read(const SwitchPlayerTwoSensor &sensor, const char *off, bool consume);
  // Stops the sensor; its log line, if one was running.
  [[nodiscard]] std::optional<std::string> Stop(const char *why);

 private:
  void Start(const SwitchPlayerTwoSensor &sensor, std::uint64_t now, std::vector<std::string> &lines);

  std::uint32_t mNumber = 0;
  SwitchPlayerTwoSensor mStarted;
  // HidSixAxisSensorHandle::type_value, valid only with mHandleValid
  // (libnx aborts on a handle of an invalid style index).
  std::uint32_t mHandle = 0;
  bool mHandleValid = false;
  std::uint32_t mHandleResult = 0;
  std::uint32_t mStartResult = 0;
  std::uint32_t mRestartStopResult = 0;
  std::uint32_t mRestartStartResult = 0;
  bool mHadData = false;
  bool mAnnounced = false;
  std::uint64_t mStartedMicroseconds = 0;
  SwitchMotionAccumulator mAccumulator;
};
#endif

} // namespace Oot3dNativeGame
