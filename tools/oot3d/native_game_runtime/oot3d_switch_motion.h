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
// Lite's built-in sensor. A single sideways Joy-Con is not supported: the
// frame of its processed six-axis state is undocumented.
//
// The conversion, the averaging and the game log's "motion:" line
// (SwitchMotionLog) are pure and tested on the host
// (oot3d_switch_motion_tests.cpp); only the libnx part is Switch-only.

#include "oot3d_native_control_config.h"
#include "three_ds_input.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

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
  void Reset(std::uint64_t nowMicroseconds) noexcept;

  // `newestFirst` is the LIFO as hidGetSixAxisSensorStates returns it.
  // Entries with a sampling number above the last one seen are added, oldest
  // first. Returns how many were added.
  std::size_t Observe(std::span<const SwitchSixAxisSample> newestFirst,
                      std::uint64_t nowMicroseconds) noexcept;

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
};

// The sensor PollSwitchMotion reads (the order of preference above).
enum class SwitchMotionSource : std::uint8_t { None, FullKey, JoyDualLeft, JoyDualRight, Handheld };

// none, fullkey, joy-dual-left, joy-dual-right, handheld.
[[nodiscard]] const char *SwitchMotionSourceName(SwitchMotionSource source) noexcept;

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
  // The guest's side (oot3d_guest_motion_telemetry.h): the game's
  // EnableGyroscopeLow state and its gyro ring's running totals.
  bool GuestGyroscopeEnabled = false;
  std::uint64_t GuestGyroscopeSamples = 0;
  std::uint64_t GuestNonzeroGyroscopeSamples = 0;
  // aim.gyro_joycon: the Joy-Con of a dual pair the sensor follows.
  NativeGyroJoyCon GyroJoyCon = NativeGyroJoyCon::Right;
};

// The game log's "motion:" line. A line at the first poll and whenever the
// pad, the wanted state, the available or running sensor, the start result,
// the game's gyro enable or aim.gyro_joycon change; otherwise one every
// IntervalMicroseconds while the sensor is wanted or the game's gyro ring
// moves. Counts cover the polls since the previous line, so a change line's
// counts belong to the state of the line before it. Game thread only; no
// allocation unless a line is due.
class SwitchMotionLog {
 public:
  static constexpr std::uint64_t IntervalMicroseconds = 60'000'000;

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
  std::uint64_t mGuestSamplesAtWindowStart = 0;
  std::uint64_t mGuestNonzeroAtWindowStart = 0;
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
#endif

} // namespace Oot3dNativeGame
