// Switch six-axis -> 3DS motion (oot3d_switch_motion.h): the axis conversion
// against known rotations and the existing SDL path, the averaging of the
// six-axis LIFO into one observation per poll, and the game log's motion line.
#include "oot3d_switch_motion.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

using namespace Oot3dNativeGame;
using ThreeDsRecomp::Input::MotionObservation;
using Vector = std::array<float, 3>;

void Require(bool condition, const char* message) {
  if (!condition) {
    std::fprintf(stderr, "oot3d_switch_motion_tests: %s\n", message);
    std::exit(1);
  }
}
bool Contains(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

bool Near(float a, float b, float tolerance = 1e-3F) { return std::abs(a - b) <= tolerance; }

bool Near(const Vector& a, const Vector& b, float tolerance = 1e-3F) {
  return Near(a[0], b[0], tolerance) && Near(a[1], b[1], tolerance) && Near(a[2], b[2], tolerance);
}

Vector Cross(const Vector& a, const Vector& b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

float Dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

Vector Scale(const Vector& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }

// The Switch frame: +X right, +Y toward the top edge, +Z out of the screen.
// Gravity as the sensor reports it, for a few ways of holding the console.
constexpr Vector kFaceUp{0.0F, 0.0F, -1.0F};
constexpr Vector kUpright{0.0F, -1.0F, 0.0F};  // screen facing the player
const Vector kTilted{0.0F, -std::sqrt(0.5F), -std::sqrt(0.5F)};  // halfway

void TestRestPoses() {
  const auto flat = ConvertSwitchSixAxis(kFaceUp, {});
  Require(flat.AccelerometerValid && flat.GyroscopeValid, "conversion did not mark both sensors valid");
  // The fork's neutral pose (MappingConfig::AccelerometerNeutral) is a 3DS
  // lying face up.
  Require(Near(flat.Accelerometer, {0.0F, -1.0F, 0.0F}), "face up did not read the 3DS neutral pose");
  const auto upright = ConvertSwitchSixAxis(kUpright, {});
  Require(Near(upright.Accelerometer, {0.0F, 0.0F, -1.0F}), "upright did not read gravity along -Z");
  const auto right = ConvertSwitchSixAxis({1.0F, 0.0F, 0.0F}, {});
  Require(Near(right.Accelerometer, {-1.0F, 0.0F, 0.0F}), "Switch +X did not map to 3DS -X");
  Require(Near(ConvertSwitchSixAxis({}, {1.0F, 0.0F, 0.0F}).GyroscopeDegreesPerSecond, {-360.0F, 0.0F, 0.0F}),
          "one revolution per second is not 360 deg/s");
}

void TestMatchesSdlPath() {
  // libnx -> SDL (yuzu, Ryujinx): accel_sdl = g * (-a.x, -a.z, a.y),
  // gyro_sdl = 2pi * (w.x, w.z, -w.y); then the fork's ConvertSdlMotion.
  constexpr float kGravity = 9.80665F;
  constexpr float kTwoPi = 6.28318530717958647692F;
  const std::array<std::pair<Vector, Vector>, 4> cases{{
      {{0.1F, -0.2F, -0.97F}, {0.3F, -0.05F, 0.12F}},
      {kUpright, {0.0F, 0.25F, 0.0F}},
      {{0.5F, 0.5F, -0.7F}, {-0.4F, 0.6F, -0.2F}},
      {{-0.9F, 0.1F, 0.4F}, {0.01F, -0.02F, 0.9F}},
  }};
  for (const auto& [a, w] : cases) {
    const auto direct = ConvertSwitchSixAxis(a, w);
    const auto viaSdl = ThreeDsRecomp::Input::ConvertSdlMotion(
        {-a[0] * kGravity, -a[2] * kGravity, a[1] * kGravity}, true,
        {w[0] * kTwoPi, w[2] * kTwoPi, -w[1] * kTwoPi}, true);
    Require(Near(direct.Accelerometer, viaSdl.Accelerometer), "accelerometer differs from the SDL path");
    Require(Near(direct.GyroscopeDegreesPerSecond, viaSdl.GyroscopeDegreesPerSecond, 1e-2F),
            "gyroscope differs from the SDL path");
  }
}

void TestRotationIsCoherent() {
  // A world-fixed vector seen from a body turning at w changes as -w x v.
  // The accelerometer and gyroscope must be mapped by the same proper
  // rotation, or the guest's fusion sees gravity move against the gyro.
  const std::array<Vector, 3> rates{{{0.2F, 0.0F, 0.0F}, {0.0F, -0.3F, 0.1F}, {0.05F, 0.4F, -0.2F}}};
  for (const auto& gravity : {kFaceUp, kUpright, kTilted}) {
    for (const auto& w : rates) {
      const auto converted = ConvertSwitchSixAxis(gravity, w);
      const auto changeInSwitch = Cross(w, gravity);
      const auto expected = ConvertSwitchSixAxis(changeInSwitch, {}).Accelerometer;
      const auto actual = Cross(Scale(converted.GyroscopeDegreesPerSecond, 1.0F / 360.0F), converted.Accelerometer);
      Require(Near(expected, actual), "gyroscope and accelerometer are not the same rotation");
    }
  }
}

ThreeDsRecomp::Input::HidState Resolve(ThreeDsRecomp::Input::MotionSource source, const MotionObservation& motion,
                                       std::int32_t mouseX = 0, std::int32_t mouseY = 0, bool invertY = false) {
  ThreeDsRecomp::Input::MappingConfig config;
  config.NativeMotionSource = source;
  config.NativeMotionInvertY = invertY;
  ThreeDsRecomp::Input::PhysicalInputState input;
  input.ControllerMotion = motion;
  input.MouseDeltaX = mouseX;
  input.MouseDeltaY = mouseY;
  return ThreeDsRecomp::Input::ResolveInput(config, input, {}).Hid;
}

void TestAimFollowsTheConsole() {
  using ThreeDsRecomp::Input::MotionSource;
  // Pitching the back of the console (-Z) up is a positive turn about +X.
  // It must reach the guest with the sign of the mouse moving up.
  const auto tiltUp = ConvertSwitchSixAxis(kUpright, {0.1F, 0.0F, 0.0F});
  const float gyroUp = Resolve(MotionSource::ControllerGyroscope, tiltUp).GyroscopeDegreesPerSecond[0];
  const float mouseUp = Resolve(MotionSource::Mouse, {}, 0, -10).GyroscopeDegreesPerSecond[0];
  Require(gyroUp < 0.0F && mouseUp < 0.0F, "tilting the console up does not aim like the mouse moving up");
  Require(Near(gyroUp, -36.0F), "0.1 rev/s did not reach the guest as 36 deg/s");
  // invert_y (aim.invert_y in the config) flips it.
  Require(Resolve(MotionSource::ControllerGyroscope, tiltUp, 0, 0, true).GyroscopeDegreesPerSecond[0] > 0.0F,
          "invert Y did not flip console pitch");

  // Turning left while lying flat is a positive turn about the screen normal
  // (+Z); the mouse moving left yaws the same way at the virtual flat pose.
  const auto flatLeft = ConvertSwitchSixAxis(kFaceUp, {0.0F, 0.0F, 0.1F});
  const float gyroLeft = Resolve(MotionSource::ControllerGyroscope, flatLeft).GyroscopeDegreesPerSecond[1];
  const float mouseLeft = Resolve(MotionSource::Mouse, {}, -10, 0).GyroscopeDegreesPerSecond[1];
  Require(gyroLeft > 0.0F && mouseLeft > 0.0F, "turning left does not aim like the mouse moving left");

  // Turning left about world up, however the console is held, turns the 3DS
  // body left about its own world up (minus gravity).
  for (const auto& gravity : {kFaceUp, kUpright, kTilted}) {
    const auto left = ConvertSwitchSixAxis(gravity, Scale(gravity, -0.1F));
    Require(Dot(left.GyroscopeDegreesPerSecond, Scale(left.Accelerometer, -1.0F)) > 0.0F,
            "turning left about world up did not reach the 3DS as a left turn");
  }
  // Upright, that turn is about the 3DS's long axis (Z), as the fork's own
  // virtual motion composes yaw when pitched (ResolveMotion).
  const auto uprightLeft = ConvertSwitchSixAxis(kUpright, {0.0F, 0.1F, 0.0F});
  Require(Near(uprightLeft.GyroscopeDegreesPerSecond, {0.0F, 0.0F, 36.0F}), "upright yaw is not about 3DS +Z");
}

SwitchSixAxisSample Sample(std::uint64_t number, Vector angularVelocity, std::uint64_t deltaNanoseconds = 5'000'000,
                           Vector acceleration = kFaceUp, bool connected = true) {
  return {number, deltaNanoseconds, acceleration, angularVelocity, connected};
}

void TestAccumulator() {
  SwitchMotionAccumulator accumulator;
  std::uint64_t now = 1'000'000;
  accumulator.Reset(now);
  // After a start the LIFO may hold the stopped sensor's state: position only.
  std::vector<SwitchSixAxisSample> lifo{Sample(10, {1.0F, 0.0F, 0.0F})};
  Require(accumulator.Observe(lifo, now) == 0, "first read after a start was averaged");
  Require(!accumulator.Take(false, now).GyroscopeValid, "motion reported before any new sample");

  // Newest first; 11 at 5 ms and 12 at 15 ms: time-weighted mean.
  now += 20'000;
  lifo = {Sample(12, {0.0F, 0.0F, 0.2F}, 15'000'000), Sample(11, {0.0F, 0.0F, 0.4F}), Sample(10, {1.0F, 0.0F, 0.0F})};
  Require(accumulator.Observe(lifo, now) == 2, "new samples were not taken exactly once");
  auto motion = accumulator.Take(false, now);
  Require(motion.GyroscopeValid && motion.AccelerometerValid, "averaged motion is not valid");
  Require(Near(motion.GyroscopeDegreesPerSecond[1], 360.0F * 0.25F), "mean is not weighted by delta time");
  Require(motion.GyroscopeTimestampMicroseconds == now && motion.AccelerometerTimestampMicroseconds == now,
          "timestamps do not follow the newest samples");
  const auto firstStamp = motion.GyroscopeTimestampMicroseconds;

  // Nothing new: same value and timestamp (calibration counts it once).
  now += 2'000;
  Require(accumulator.Observe(lifo, now) == 0, "already seen samples were averaged again");
  motion = accumulator.Take(true, now);
  Require(motion.GyroscopeTimestampMicroseconds == firstStamp && Near(motion.GyroscopeDegreesPerSecond[1], 90.0F),
          "a poll without new samples changed the observation");
  // Consumed: the next window holds only new samples; disconnected entries
  // and the default delta time.
  now += 10'000;
  lifo.insert(lifo.begin(), {Sample(14, {0.0F, 0.0F, 0.6F}, 0), Sample(13, {0.0F, 0.0F, 5.0F}, 5'000'000, kFaceUp, false)});
  Require(accumulator.Observe(lifo, now) == 1, "disconnected sample was averaged");
  motion = accumulator.Take(true, now);
  Require(Near(motion.GyroscopeDegreesPerSecond[1], 216.0F) && motion.GyroscopeTimestampMicroseconds > firstStamp,
          "consumed window leaked into the next one");

  // A stopped sensor leaves its last state behind: stale after 200 ms.
  now += SwitchMotionAccumulator::StaleMicroseconds + 1;
  Require(accumulator.Observe(lifo, now) == 0 && accumulator.Stale(now), "stalled sensor not detected");
  Require(!accumulator.Take(false, now).GyroscopeValid, "stale motion was reported as valid");

  // A counter that went backwards (sensor restarted) only resets the position.
  lifo = {Sample(3, {0.0F, 0.0F, 1.0F})};
  Require(accumulator.Observe(lifo, now) == 0, "restarted counter replayed old samples");
  now += 5'000;
  lifo.insert(lifo.begin(), Sample(4, {0.0F, 0.0F, 0.1F}));
  Require(accumulator.Observe(lifo, now) == 1 && Near(accumulator.Take(false, now).GyroscopeDegreesPerSecond[1], 36.0F),
          "samples after a counter restart were lost");
}

void TestReadDiagnostics() {
  SwitchMotionAccumulator accumulator;
  SwitchSixAxisRead read;
  std::uint64_t now = 1'000'000;
  accumulator.Reset(now);
  Require(accumulator.Observe({}, now, &read) == 0 && read.Count == 0 && !read.Baseline && !read.Stale,
          "empty initial LIFO diagnostics");
  auto sample = Sample(40, {0.1F, 0, 0});
  sample.Attributes = 3; // connected and interpolated: neither means new
  std::array lifo{sample};
  Require(accumulator.Observe(lifo, now, &read) == 0 && read.Baseline && read.Count == 1 &&
          read.Newest.SamplingNumber == 40 && read.Newest.Attributes == 3 && read.SamplesAdded == 0 &&
          !accumulator.Take(true, now).GyroscopeValid, "baseline reported usable new motion");
  Require(accumulator.Observe(lifo, now += 5'000, &read) == 0 && !read.Baseline && read.SamplesAdded == 0,
          "unchanged interpolated sample counted as new");
  lifo[0].SamplingNumber = 41;
  Require(accumulator.Observe(lifo, now += 5'000, &read) == 1 && read.SamplesAdded == 1 && !read.Stale &&
          accumulator.Take(true, now).GyroscopeValid, "accepted sample missing from diagnostic");
  Require(accumulator.Observe({}, now += SwitchMotionAccumulator::StaleMicroseconds + 1, &read) == 0 &&
          read.Count == 0 && read.Stale && !accumulator.Take(true, now).GyroscopeValid,
          "empty stalled LIFO did not report stale motion");
  lifo[0].SamplingNumber = 1;
  Require(accumulator.Observe(lifo, now, &read) == 0 && read.Baseline && read.Stale,
          "counter discontinuity counted old motion as fresh");
  lifo[0].SamplingNumber = 2;
  lifo[0].Connected = false;
  Require(accumulator.Observe(lifo, now += 5'000, &read) == 0 && !read.Newest.Connected && read.Stale,
          "disconnected LIFO produced valid samples");
}

void TestPlayerTwoDiagnosticWindows() {
  SwitchMotionLog log(5'000'000);
  SwitchMotionLogSample sample;
  sample.Wanted = true;
  sample.ControllerInstance = 2;
  sample.Available = sample.Running = SwitchMotionSource::JoyLeft;
  sample.Diagnostics.emplace();
  auto &d = *sample.Diagnostics;
  d.State.Controller = 2;
  d.State.HandleValid = true;
  d.State.Sideways = 0;
  auto line = log.Observe(sample, 1'000'000);
  Require(line && Contains(*line, "motion: player=2 reason=start") && Contains(*line, "controller=2") &&
          Contains(*line, "empty_reads=1") && Contains(*line, "samples=0 valid=0"),
          "never-producing P2 sensor was reported healthy at startup");
  // Successful start but no samples: the same state still produces a bounded
  // five-second diagnostic window, with every existing restart counted.
  for (std::uint64_t second = 1; second <= 5; ++second) {
    sample.Restarted = true;
    line = log.Observe(sample, 1'000'000 + second * 1'000'000);
    if (second < 5) Require(!line, "steady unavailable sensor logged before five seconds");
  }
  Require(line && Contains(*line, "reason=interval") && Contains(*line, "empty_reads=5") &&
          Contains(*line, "restarts=5") && Contains(*line, "guest_ring=0"),
          "never-producing sensor silently disappeared from diagnostics");
  sample.Restarted = false;
  sample.SamplesAdded = 1;
  sample.GyroscopeValid = true;
  d.Read.Count = 1;
  d.Read.Newest = Sample(42, {0.1F, 0, 0});
  d.Read.Newest.Attributes = 1;
  d.Read.Baseline = true;
  d.Converted = ConvertSwitchSixAxis(kFaceUp, {0.1F, 0, 0});
  auto config = NativeControlDefaults();
  config.NativeAimSource = NativeMotionSource::ControllerGyroscope;
  config.ControllerGyroscopeSensitivity = 1.0F / 3.0F;
  NativeControlHostInputState host;
  host.ControllerMotion = d.Converted;
  d.Mapped = MapNativeControlInput(config, host).Hid;
  // Final routing is a distinct boundary, not inferred from mapped motion.
  d.Final.GyroscopeValid = true;
  d.Final.GyroscopeDegreesPerSecond = {4, 0, 0};
  d.State.ConvertedValid = d.State.MappedValid = d.State.FinalValid = true;
  d.State.ReadPresent = d.State.Connected = true;
  sample.GuestGyroscopeEnabled = true;
  sample.GuestGyroscopeSamples = sample.GuestNonzeroGyroscopeSamples = 1;
  d.LastRing = {58, 0, 0};
  d.RingIndex = 1;
  d.State.RingMapped = true;
  line = log.Observe(sample, 7'000'000);
  Require(line && Contains(*line, "reason=change") && Contains(*line, "newest=42") &&
          Contains(*line, "baselines=1") && Contains(*line, "converted_peak_dps=36,0,0") &&
          Contains(*line, "mapped_peak_dps=12,0,0") && Contains(*line, "final_peak_dps=4,0,0") &&
          Contains(*line, "ring_peak_raw=58,0,0") && Contains(*line, "guest_ring=1 guest_nonzero=1"),
          "raw, converted, mapped, final, and guest ring diagnostic stages were conflated");
  // Do not report a previously written ring entry as a current-window peak.
  d.Read.Baseline = false;
  sample.GuestGyroscopeSamples = sample.GuestNonzeroGyroscopeSamples = 0; // state load
  line = log.Observe(sample, 12'000'000);
  Require(line && Contains(*line, "guest_ring=0 guest_nonzero=0") && Contains(*line, "ring_peak_raw=0,0,0"),
          "restored counters underflowed or old ring contents were counted as a new write");
  d.Read.Stale = d.State.Stale = true;
  line = log.Observe(sample, 13'000'000);
  Require(line && Contains(*line, "reason=change") && Contains(*line, "stale=1") &&
          Contains(*line, "stale_polls=1"), "stale-state transition missing from P2 diagnostics");
}


void TestCalibrationSeesFreshSamples() {
  // The fork's calibration skips observations whose timestamp did not move.
  SwitchMotionAccumulator accumulator;
  ThreeDsRecomp::Input::MotionCalibrationAccumulator calibration;
  std::uint64_t now = 5'000'000;
  accumulator.Reset(now);
  std::uint64_t number = 100;
  std::vector<SwitchSixAxisSample> lifo{Sample(number, {0.001F, 0.0F, 0.0F})};
  accumulator.Observe(lifo, now);
  bool done = false;
  for (int poll = 0; poll < 200 && !done; ++poll) {
    now += 16'000;
    if (poll % 2 == 0) {  // every other poll brings new samples
      lifo = {Sample(number + 3, {0.001F, 0.0F, 0.0F}), Sample(number + 2, {0.001F, 0.0F, 0.0F}),
              Sample(number + 1, {0.001F, 0.0F, 0.0F})};
      number += 3;
    }
    accumulator.Observe(lifo, now);
    done = calibration.Observe(accumulator.Take(true, now));
    Require(calibration.SamplesCollected() <= static_cast<std::uint32_t>(poll / 2 + 1),
            "calibration counted a repeated observation");
  }
  Require(done, "calibration never completed from the Switch sensor");
  const auto mean = calibration.Mean();
  Require(Near(mean.GyroscopeDegreesPerSecond[0], -0.36F) && Near(mean.Accelerometer, {0.0F, -1.0F, 0.0F}),
          "calibration mean is not the converted bias and pose");
}


void TestMotionLog() {
  SwitchMotionLog log;
  std::uint64_t now = 10'000'000;
  SwitchMotionLogSample sample;
  sample.Wanted = true;
  sample.ControllerInstance = 0;
  sample.Available = SwitchMotionSource::Handheld;
  sample.Running = SwitchMotionSource::Handheld;
  auto line = log.Observe(sample, now);
  Require(line && Contains(*line, "motion: reason=start pad=0 wanted=1 available=handheld sensor=handheld start_rc=0x0"),
          "the first poll did not write the state line");

  // A minute of polls at 60 Hz: one line, at the minute, with the counts.
  sample.SamplesAdded = 3;
  sample.GyroscopeValid = true;
  sample.PhysicalAim = true;
  sample.GuestGyroscopeEnabled = false;
  int lines = 0;
  for (int poll = 0; poll < 3600; ++poll) {
    now += 16'667;
    sample.GuestGyroscopeSamples += 1;
    if (poll % 2 == 0) sample.GuestNonzeroGyroscopeSamples += 1;
    if ((line = log.Observe(sample, now))) {
      ++lines;
      Require(Contains(*line, "reason=interval") && Contains(*line, " polls=3600 wanted_polls=3600 samples=10800") &&
                  Contains(*line, " valid=3600 restarts=0 physical_aim=3600 guest_gyro=off guest_ring=3600") &&
                  Contains(*line, " guest_nonzero=1800"),
              "the minute line does not count the minute's polls");
    }
  }
  Require(lines == 1, "a minute of steady polls did not give exactly one line");

  // The game enables its gyro: a change line, but not within a second of
  // the previous line, so a state flipping every poll stays at one a second.
  sample.GuestGyroscopeEnabled = true;
  now += 16'667;
  Require(!log.Observe(sample, now), "a change within a second of the previous line was written at once");
  now += 1'000'000;
  line = log.Observe(sample, now);
  Require(line && Contains(*line, "reason=change") && Contains(*line, "guest_gyro=on"),
          "the game's gyro enable did not write a change line");
  sample.GuestGyroscopeEnabled = false;
  int changes = 0;
  for (int poll = 0; poll < 120; ++poll) {
    now += 16'667;
    sample.GuestGyroscopeEnabled = !sample.GuestGyroscopeEnabled;
    changes += log.Observe(sample, now) ? 1 : 0;
  }
  Require(changes <= 2, "a state flipping every poll wrote more than one line a second");

  // Not wanted and no guest gyro samples: the state line, then nothing more.
  sample = {};
  sample.ControllerInstance = 1;
  sample.Available = SwitchMotionSource::Handheld;
  now += 2'000'000;
  line = log.Observe(sample, now);
  Require(line && Contains(*line, "reason=change pad=1 wanted=0 available=handheld sensor=none"),
          "selecting another pad did not write a change line");
  for (int poll = 0; poll < 3 * 3600; ++poll) {
    now += 16'667;
    Require(!log.Observe(sample, now), "a quiet minute wrote a line");
  }

  // A failed start shows its result.
  sample.Wanted = true;
  sample.ControllerInstance = 0;
  sample.Running = SwitchMotionSource::Handheld;
  sample.StartResult = 0x1234;
  now += 2'000'000;
  line = log.Observe(sample, now);
  Require(line && Contains(*line, "sensor=handheld start_rc=0x1234"), "a failed start did not show its result");
  Require(Contains(*line, " guest_nonzero=0 gyro_joycon=right"), "the line does not name the gyro's Joy-Con");

  // Picking the left Joy-Con is a change.
  sample.GyroJoyCon = NativeGyroJoyCon::Left;
  now += 2'000'000;
  line = log.Observe(sample, now);
  Require(line && Contains(*line, "reason=change") && Contains(*line, " gyro_joycon=left"),
          "choosing the left Joy-Con did not write a change line");
}

// The sequences of a player's log (11/13, official Joy-Cons detached).
void TestSourceSelector() {
  constexpr auto kRight = NativeGyroJoyCon::Right;
  constexpr std::uint64_t kSecond = 1'000'000;
  const SwitchMotionDevices handheld{.Handheld = true};
  const SwitchMotionDevices none{};
  const SwitchMotionDevices leftOnly{.JoyDualLeft = true};
  const SwitchMotionDevices rightOnly{.JoyDualRight = true};
  const SwitchMotionDevices pair{.JoyDualLeft = true, .JoyDualRight = true};
  SwitchMotionSourceSelector selector;
  std::uint64_t now = 100 * kSecond;
  Require(selector.Select(handheld, kRight, now) == SwitchMotionSource::Handheld, "handheld was not read");
  Require(selector.Select({.FullKey = true, .Handheld = true}, kRight, now) == SwitchMotionSource::FullKey,
          "a Pro Controller did not win over handheld");
  // Split screen (int.2: player 2's Pro Controller on No1 fed player 1's
  // aim): while player 1 reads the console's own controls, only its sensor.
  Require(selector.Select(PlayerOneMotionDevices({.FullKey = true, .Handheld = true}, true), kRight, now) ==
              SwitchMotionSource::Handheld,
          "player 2's Pro Controller aimed player 1");
  Require(selector.Select(PlayerOneMotionDevices(pair, true), kRight, now) == SwitchMotionSource::None,
          "player 2's Joy-Con pair aimed player 1");
  Require(selector.Select(PlayerOneMotionDevices({.FullKey = true, .Handheld = true}, false), kRight, now) ==
              SwitchMotionSource::FullKey,
          "without split screen the Pro Controller no longer wins");

  // 22:08: the pair detached, the left one connects 1.6 s before the right.
  Require(selector.Select(none, kRight, now += kSecond) == SwitchMotionSource::None, "nothing connected");
  Require(selector.Select(leftOnly, kRight, now += kSecond) == SwitchMotionSource::None,
          "the left Joy-Con was read while the right one was connecting");
  Require(selector.Select(leftOnly, kRight, now += 1'600'000) == SwitchMotionSource::None,
          "the left Joy-Con was read 1.6 s into the pairing");
  Require(selector.Select(pair, kRight, now += 16'667) == SwitchMotionSource::JoyDualRight,
          "the right Joy-Con of the pair was not read");

  // 22:09:46-22:09:48: the left one drops for a second; the right stays.
  Require(selector.Select(rightOnly, kRight, now += kSecond) == SwitchMotionSource::JoyDualRight &&
              selector.Select(pair, kRight, now += kSecond) == SwitchMotionSource::JoyDualRight,
          "the left Joy-Con's drop moved the sensor");

  // A short drop of the right one (2 s), twice: never the left hand.
  for (int drop = 0; drop < 2; ++drop) {
    const std::uint64_t start = now += kSecond;
    while (now < start + 2 * kSecond) {
      Require(selector.Select(leftOnly, kRight, now) == SwitchMotionSource::None,
              "a short drop of the right Joy-Con moved the sensor to the left hand");
      now += 16'667;
    }
    Require(selector.Select(pair, kRight, now) == SwitchMotionSource::JoyDualRight,
            "the right Joy-Con was not read again after its drop");
  }

  // 22:09:50-22:10:22: the right one gone for 31 s: the left one after the
  // fallback delay, the right one again as soon as it is back.
  const std::uint64_t gone = now += kSecond;
  Require(selector.Select(leftOnly, kRight, now) == SwitchMotionSource::None, "the right one's drop");
  now = gone + SwitchMotionSourceSelector::FallbackMicroseconds;
  Require(selector.Select(leftOnly, kRight, now) == SwitchMotionSource::JoyDualLeft,
          "the left Joy-Con was not read once the right one stayed away");
  Require(selector.Select(leftOnly, kRight, now += 27 * kSecond) == SwitchMotionSource::JoyDualLeft,
          "the fallback did not hold");
  Require(selector.Select(pair, kRight, now += kSecond) == SwitchMotionSource::JoyDualRight,
          "the right Joy-Con was not read again when it came back");

  // aim.gyro_joycon left: the same rules mirrored.
  SwitchMotionSourceSelector leftHanded;
  Require(leftHanded.Select(pair, NativeGyroJoyCon::Left, now) == SwitchMotionSource::JoyDualLeft,
          "the chosen left Joy-Con was not read");
  Require(leftHanded.Select(rightOnly, NativeGyroJoyCon::Left, now += kSecond) == SwitchMotionSource::None &&
              leftHanded.Select(rightOnly, NativeGyroJoyCon::Left,
                                now += SwitchMotionSourceSelector::FallbackMicroseconds) ==
                  SwitchMotionSource::JoyDualRight,
          "the left choice did not fall back to the right one after the delay");
  // Back to handheld (the pair attached): the console's sensor at once.
  Require(leftHanded.Select(handheld, NativeGyroJoyCon::Left, now += 16'667) == SwitchMotionSource::Handheld,
          "attaching the pair did not read handheld");
}

// A lone Joy-Con held sideways (split screen's player 2): rail up, stick on
// the left. A vector of the hold's frame (+X right, +Y toward the rail, +Z
// out of its face) as the Joy-Con's own upright frame reports it. Left: the
// rail is its +X edge, the stick its +Y end; right: the rail is its -X edge,
// the stick below the buttons (-Y).
Vector LeftJoyConReports(const Vector& held) { return {held[1], -held[0], held[2]}; }
Vector RightJoyConReports(const Vector& held) { return {-held[1], held[0], held[2]}; }

void TestSidewaysJoyCon() {
  using ThreeDsRecomp::Input::MotionSource;
  const std::array<Vector, 5> held{{kFaceUp, kUpright, kTilted, {0.3F, -0.4F, 0.5F}, {-0.7F, 0.2F, -0.1F}}};
  for (const auto& h : held) {
    Require(Near(SwitchSixAxisHeldSideways(LeftJoyConReports(h), NativeJoyConSide::Left), h),
            "a left Joy-Con held sideways did not read in the hold's frame");
    Require(Near(SwitchSixAxisHeldSideways(RightJoyConReports(h), NativeJoyConSide::Right), h),
            "a right Joy-Con held sideways did not read in the hold's frame");
  }
  // The two sides differ: the same report is a half turn apart.
  const Vector report{1.0F, 0.0F, 0.0F};
  Require(Near(SwitchSixAxisHeldSideways(report, NativeJoyConSide::Left), {0.0F, 1.0F, 0.0F}) &&
              Near(SwitchSixAxisHeldSideways(report, NativeJoyConSide::Right), {0.0F, -1.0F, 0.0F}),
          "left and right Joy-Cons were turned the same way");

  // The turn of its stick (MapSidewaysJoyCon): pushing the stick toward the
  // rail is up, as tilting toward the rail is.
  for (const auto side : {NativeJoyConSide::Left, NativeJoyConSide::Right}) {
    for (const auto& [x, y] : std::array<std::pair<std::int16_t, std::int16_t>, 4>{
             {{20000, 0}, {0, 20000}, {-12000, 9000}, {7000, -15000}}}) {
      NativeSwitchPadSample upright;
      (side == NativeJoyConSide::Left ? upright.LeftX : upright.RightX) = x;
      (side == NativeJoyConSide::Left ? upright.LeftY : upright.RightY) = y;
      NativeSidewaysJoyConState state;
      const auto stick = MapSidewaysJoyCon(upright, side, state);
      const auto turned = SwitchSixAxisHeldSideways({static_cast<float>(x), static_cast<float>(y), 0.0F}, side);
      Require(Near(turned, {static_cast<float>(stick.LeftX), static_cast<float>(stick.LeftY), 0.0F}),
              "the six-axis turn is not the stick's turn");
    }
  }

  // Each sensor turned by the same proper rotation: the guest's fusion sees
  // gravity move with the gyro.
  const std::array<Vector, 3> rates{{{0.2F, 0.0F, 0.0F}, {0.0F, -0.3F, 0.1F}, {0.05F, 0.4F, -0.2F}}};
  for (const auto side : {NativeJoyConSide::Left, NativeJoyConSide::Right}) {
    for (const auto& gravity : {kFaceUp, kUpright, kTilted}) {
      for (const auto& w : rates) {
        const auto a = SwitchSixAxisHeldSideways(gravity, side);
        const auto r = SwitchSixAxisHeldSideways(w, side);
        Require(Near(Cross(r, a), SwitchSixAxisHeldSideways(Cross(w, gravity), side)),
                "the sideways turn is not one rotation for both sensors");
      }
    }
  }

  // Aiming: held sideways and tilted toward the rail (pitch up about the
  // hold's +X), or turned left lying flat, aims as a Pro Controller does.
  const Vector pitchUp{0.1F, 0.0F, 0.0F};
  const Vector yawLeft{0.0F, 0.0F, 0.1F};
  const float proUp =
      Resolve(MotionSource::ControllerGyroscope, ConvertSwitchSixAxis(kUpright, pitchUp)).GyroscopeDegreesPerSecond[0];
  const float proLeft =
      Resolve(MotionSource::ControllerGyroscope, ConvertSwitchSixAxis(kFaceUp, yawLeft)).GyroscopeDegreesPerSecond[1];
  for (const auto side : {NativeJoyConSide::Left, NativeJoyConSide::Right}) {
    const auto reports = side == NativeJoyConSide::Left ? LeftJoyConReports : RightJoyConReports;
    const auto up = ConvertSwitchSixAxis(SwitchSixAxisHeldSideways(reports(kUpright), side),
                                         SwitchSixAxisHeldSideways(reports(pitchUp), side));
    Require(Near(Resolve(MotionSource::ControllerGyroscope, up).GyroscopeDegreesPerSecond[0], proUp) && proUp < 0.0F,
            "tilting a sideways Joy-Con up did not aim up");
    const auto left = ConvertSwitchSixAxis(SwitchSixAxisHeldSideways(reports(kFaceUp), side),
                                           SwitchSixAxisHeldSideways(reports(yawLeft), side));
    Require(Near(Resolve(MotionSource::ControllerGyroscope, left).GyroscopeDegreesPerSecond[1], proLeft) &&
                proLeft > 0.0F,
            "turning a sideways Joy-Con left did not aim left");
    // Read upright instead (no turn), the same tilt would have aimed sideways.
    const auto unturned = ConvertSwitchSixAxis(reports(kUpright), reports(pitchUp));
    Require(!Near(Resolve(MotionSource::ControllerGyroscope, unturned).GyroscopeDegreesPerSecond[0], proUp),
            "the upright reading already matched the hold (the test proves nothing)");
  }

  // The accumulator turns its mean when reset for a sideways sensor, and
  // only then.
  for (const auto side : {NativeJoyConSide::Left, NativeJoyConSide::Right}) {
    const auto reports = side == NativeJoyConSide::Left ? LeftJoyConReports : RightJoyConReports;
    SwitchMotionAccumulator accumulator;
    std::uint64_t now = 1'000'000;
    accumulator.Reset(now, side);
    std::vector<SwitchSixAxisSample> lifo{Sample(1, reports(pitchUp), 5'000'000, reports(kUpright))};
    accumulator.Observe(lifo, now);
    lifo.insert(lifo.begin(), Sample(2, reports(pitchUp), 5'000'000, reports(kUpright)));
    accumulator.Observe(lifo, now += 5'000);
    const auto taken = accumulator.Take(true, now);
    const auto pro = ConvertSwitchSixAxis(kUpright, pitchUp);
    Require(Near(taken.Accelerometer, pro.Accelerometer) &&
                Near(taken.GyroscopeDegreesPerSecond, pro.GyroscopeDegreesPerSecond),
            "the accumulator did not turn a sideways Joy-Con's samples");
    accumulator.Reset(now);
    lifo.insert(lifo.begin(), Sample(3, reports(pitchUp), 5'000'000, reports(kUpright)));
    accumulator.Observe(lifo, now);
    lifo.insert(lifo.begin(), Sample(4, reports(pitchUp), 5'000'000, reports(kUpright)));
    accumulator.Observe(lifo, now += 5'000);
    Require(Near(accumulator.Take(true, now).Accelerometer, ConvertSwitchSixAxis(reports(kUpright), {}).Accelerometer),
            "a reset without a side still turned the samples");
  }
}

// Player 2's sensor per controller style, and the npad its handle is on.
void TestPlayerTwoSensor() {
  constexpr auto kRight = NativeGyroJoyCon::Right;
  constexpr auto kLeftChoice = NativeGyroJoyCon::Left;
  constexpr auto kLeftSide = NativeJoyConSide::Left;
  constexpr auto kRightSide = NativeJoyConSide::Right;
  using Sensor = SwitchPlayerTwoSensor;
  // Pro Controller: upright.
  Require(SelectPlayerTwoSensor({.FullKey = true}, kRight) == Sensor{SwitchMotionSource::FullKey, std::nullopt},
          "a Pro Controller's sensor was not read upright");
  // A pair: aim.gyro_joycon's Joy-Con, upright, as player 1's.
  Require(SelectPlayerTwoSensor({.JoyDualLeft = true, .JoyDualRight = true}, kRight) ==
                  Sensor{SwitchMotionSource::JoyDualRight, std::nullopt} &&
              SelectPlayerTwoSensor({.JoyDualLeft = true, .JoyDualRight = true}, kLeftChoice) ==
                  Sensor{SwitchMotionSource::JoyDualLeft, std::nullopt},
          "a pair did not follow aim.gyro_joycon");
  // One side of a pair (dual assignment), read sideways: that Joy-Con at
  // once, turned, whatever aim.gyro_joycon says.
  Require(SelectPlayerTwoSensor({.JoyDualLeft = true, .Sideways = kLeftSide}, kRight) ==
              Sensor{SwitchMotionSource::JoyDualLeft, kLeftSide},
          "a lone left Joy-Con in dual assignment was not its own sensor, sideways");
  Require(SelectPlayerTwoSensor({.JoyDualRight = true, .Sideways = kRightSide}, kLeftChoice) ==
              Sensor{SwitchMotionSource::JoyDualRight, kRightSide},
          "a lone right Joy-Con in dual assignment was not its own sensor, sideways");
  // Single assignment.
  Require(SelectPlayerTwoSensor({.JoyLeft = true, .Sideways = kLeftSide}, kRight) ==
              Sensor{SwitchMotionSource::JoyLeft, kLeftSide},
          "a lone left Joy-Con was not read sideways");
  Require(SelectPlayerTwoSensor({.JoyRight = true, .Sideways = kRightSide}, kRight) ==
              Sensor{SwitchMotionSource::JoyRight, kRightSide},
          "a lone right Joy-Con was not read sideways");
  // joycon_test: a Pro Controller read as a lone Joy-Con, held so.
  Require(SelectPlayerTwoSensor({.FullKey = true, .Sideways = kLeftSide}, kRight) ==
              Sensor{SwitchMotionSource::FullKey, kLeftSide},
          "the joycon_test word did not hold the sensor sideways");
  // Disconnected: none.
  Require(SelectPlayerTwoSensor({.Sideways = kRightSide}, kRight) == Sensor{},
          "a disconnected controller kept a sensor");

  // Its handle: its own npad, never another's.
  for (std::uint32_t number = 1U; number <= 8U; ++number) {
    const std::uint32_t npad = kSwitchNpadIdNo1 + number - 1U;
    Require(PlayerTwoSensorHandle(number, SwitchMotionSource::FullKey) ==
                SwitchSixAxisHandleRequest{npad, kSwitchNpadStyleFullKey, 1, 0},
            "a Pro Controller's handle is not on player 2's npad");
    Require(PlayerTwoSensorHandle(number, SwitchMotionSource::JoyDualLeft) ==
                    SwitchSixAxisHandleRequest{npad, kSwitchNpadStyleJoyDual, 2, 0} &&
                PlayerTwoSensorHandle(number, SwitchMotionSource::JoyDualRight) ==
                    SwitchSixAxisHandleRequest{npad, kSwitchNpadStyleJoyDual, 2, 1},
            "a pair's handles are not on player 2's npad (left 0, right 1)");
    Require(PlayerTwoSensorHandle(number, SwitchMotionSource::JoyLeft) ==
                    SwitchSixAxisHandleRequest{npad, kSwitchNpadStyleJoyLeft, 1, 0} &&
                PlayerTwoSensorHandle(number, SwitchMotionSource::JoyRight) ==
                    SwitchSixAxisHandleRequest{npad, kSwitchNpadStyleJoyRight, 1, 0},
            "a lone Joy-Con's handle is not on player 2's npad");
    Require(!PlayerTwoSensorHandle(number, SwitchMotionSource::Handheld) &&
                !PlayerTwoSensorHandle(number, SwitchMotionSource::None),
            "player 2 got the handheld's sensor or one for nothing");
    // Player 1 reads No1 and the handheld (SwitchMotionAvailableSource):
    // player 2 on another controller never shares an npad with it; on
    // controller 1, player 1 reads the handheld alone (the pad override).
    if (number == 1U) {
      const SwitchMotionDevices all{.FullKey = true, .JoyDualLeft = true, .JoyDualRight = true, .Handheld = true};
      const auto playerOne = PlayerOneMotionDevices(all, true);
      Require(!playerOne.FullKey && !playerOne.JoyDualLeft && !playerOne.JoyDualRight && playerOne.Handheld,
              "player 1 still reads controller 1's sensors while it is player 2's");
    } else {
      Require(npad != kSwitchNpadIdNo1 && npad != kSwitchNpadIdHandheld, "player 2's npad is player 1's");
    }
  }
  Require(!PlayerTwoSensorHandle(0U, SwitchMotionSource::FullKey) &&
              !PlayerTwoSensorHandle(9U, SwitchMotionSource::FullKey),
          "a controller number outside 1-8 got a handle");
}

void TestPlayerTwoMotionLine() {
  using Event = SwitchPlayerTwoMotionEvent;
  const SwitchPlayerTwoSensor right{SwitchMotionSource::JoyRight, NativeJoyConSide::Right};
  const SwitchPlayerTwoSensor pro{SwitchMotionSource::FullKey, std::nullopt};
  Require(SwitchPlayerTwoMotionLine(Event::Ready, right, 3U, 0U, nullptr) ==
              "motion: player 2 sensor=joy-right ready (controller 3, held sideways: right Joy-Con)",
          "the join's line for a lone right Joy-Con");
  Require(SwitchPlayerTwoMotionLine(Event::Ready, {SwitchMotionSource::JoyDualLeft, NativeJoyConSide::Left}, 2U, 0U,
                                    nullptr) ==
              "motion: player 2 sensor=joy-dual-left ready (controller 2, held sideways: left Joy-Con)",
          "the join's line for a lone left Joy-Con in dual assignment");
  Require(SwitchPlayerTwoMotionLine(Event::Ready, pro, 2U, 0U, nullptr) ==
              "motion: player 2 sensor=fullkey ready (controller 2, held upright)",
          "the join's line for a Pro Controller");
  Require(SwitchPlayerTwoMotionLine(Event::StartFailed, pro, 2U, 0x1759U, nullptr) ==
              "motion: player 2 sensor=fullkey start failed rc=0x1759 (controller 2)",
          "the failed start's line");
  Require(SwitchPlayerTwoMotionLine(Event::Stopped, right, 3U, 0U, "player 2 leaves") ==
              "motion: player 2 sensor=joy-right stopped (player 2 leaves)",
          "the leave's line");
  Require(SwitchPlayerTwoMotionLine(Event::Restarted, right, 3U, 0U, nullptr) ==
              "motion: player 2 sensor=joy-right restarted (its data stopped)",
          "the restart's line");
  Require(SwitchPlayerTwoMotionLine(Event::None, {}, 3U, 0U, "aim.source without controller motion") ==
              "motion: player 2 sensor=none (aim.source without controller motion)",
          "the line without a sensor");
  // aim.source: the gyro on or off for both players.
  using ThreeDsRecomp::Input::MotionSource;
  Require(AimUsesControllerMotion(MotionSource::Automatic) && AimUsesControllerMotion(MotionSource::ControllerGyroscope) &&
              AimUsesControllerMotion(MotionSource::ControllerAccelerometer) &&
              AimUsesControllerMotion(MotionSource::ControllerMotion) &&
              !AimUsesControllerMotion(MotionSource::RightStick) && !AimUsesControllerMotion(MotionSource::Mouse) &&
              !AimUsesControllerMotion(MotionSource::Disabled) && !AimUsesControllerMotion(MotionSource::DigitalLook),
          "aim.source's controller-motion choices");
}

} // namespace

int main() {
  TestRestPoses();
  TestMatchesSdlPath();
  TestRotationIsCoherent();
  TestAimFollowsTheConsole();
  TestAccumulator();
  TestReadDiagnostics();
  TestCalibrationSeesFreshSamples();
  TestMotionLog();
  TestPlayerTwoDiagnosticWindows();
  TestSourceSelector();
  TestSidewaysJoyCon();
  TestPlayerTwoSensor();
  TestPlayerTwoMotionLine();
  std::puts("oot3d_switch_motion_tests: ok");
  return 0;
}
