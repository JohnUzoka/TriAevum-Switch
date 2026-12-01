// The console's own motion sensors as controller motion: see
// oot3d_switch_motion.h.
#include "oot3d_switch_motion.h"

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>

#if defined(__SWITCH__)
#include <switch.h>

#include <atomic>
#endif

namespace Oot3dNativeGame {

ThreeDsRecomp::Input::MotionObservation ConvertSwitchSixAxis(
    const std::array<float, 3>& a, const std::array<float, 3>& w) noexcept {
  constexpr float kDegreesPerRevolution = 360.0F;
  const auto finite = [](const std::array<float, 3>& value) {
    return std::all_of(value.begin(), value.end(), [](float v) { return std::isfinite(v); });
  };
  ThreeDsRecomp::Input::MotionObservation result;
  if (finite(a)) {
    result.Accelerometer = {-a[0], a[2], a[1]};
    result.AccelerometerValid = true;
  }
  if (finite(w)) {
    result.GyroscopeDegreesPerSecond = {-w[0] * kDegreesPerRevolution, w[2] * kDegreesPerRevolution,
                                        w[1] * kDegreesPerRevolution};
    result.GyroscopeValid = true;
  }
  return result;
}

std::array<float, 3> SwitchSixAxisHeldSideways(const std::array<float, 3>& v, NativeJoyConSide side) noexcept {
  if (side == NativeJoyConSide::Left) return {-v[1], v[0], v[2]};
  return {v[1], -v[0], v[2]};
}

void SwitchMotionAccumulator::Reset(std::uint64_t nowMicroseconds, std::optional<NativeJoyConSide> sideways) noexcept {
  *this = {};
  mLastSampleMicroseconds = nowMicroseconds;
  mSideways = sideways;
}

std::size_t SwitchMotionAccumulator::Observe(std::span<const SwitchSixAxisSample> newestFirst,
                                             std::uint64_t nowMicroseconds) noexcept {
  if (newestFirst.empty()) return 0;
  const std::uint64_t newest = newestFirst.front().SamplingNumber;
  // First read after a (re)start: the LIFO may still hold the state the
  // sensor left before it stopped, so only the position is taken. A sampling
  // number that went backwards is a restart of the sensor's counter.
  if (!mHasSamplingNumber || newest < mLastSamplingNumber) {
    mLastSamplingNumber = newest;
    mHasSamplingNumber = true;
    return 0;
  }
  constexpr std::uint64_t kMaximumDeltaNanoseconds = 50'000'000;
  std::size_t added = 0;
  for (auto entry = newestFirst.rbegin(); entry != newestFirst.rend(); ++entry) {
    if (entry->SamplingNumber <= mLastSamplingNumber || !entry->Connected) continue;
    const std::uint64_t deltaNanoseconds = std::min(
        entry->DeltaTimeNanoseconds != 0 ? entry->DeltaTimeNanoseconds : DefaultDeltaNanoseconds,
        kMaximumDeltaNanoseconds);
    const double seconds = static_cast<double>(deltaNanoseconds) * 1e-9;
    for (std::size_t axis = 0; axis < 3; ++axis) {
      mAccelerationSum[axis] += static_cast<double>(entry->Acceleration[axis]) * seconds;
      mAngularVelocitySum[axis] += static_cast<double>(entry->AngularVelocity[axis]) * seconds;
    }
    mSeconds += seconds;
    ++added;
  }
  mLastSamplingNumber = newest;
  if (added != 0) {
    mLastSampleMicroseconds = nowMicroseconds;
    mWindowMicroseconds = nowMicroseconds;
  }
  return added;
}

ThreeDsRecomp::Input::MotionObservation SwitchMotionAccumulator::Take(
    bool consume, std::uint64_t nowMicroseconds) noexcept {
  if (Stale(nowMicroseconds)) {
    mLast = {};
  } else if (mSeconds > 0.0) {
    std::array<float, 3> acceleration{};
    std::array<float, 3> angularVelocity{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
      acceleration[axis] = static_cast<float>(mAccelerationSum[axis] / mSeconds);
      angularVelocity[axis] = static_cast<float>(mAngularVelocitySum[axis] / mSeconds);
    }
    if (mSideways.has_value()) {
      acceleration = SwitchSixAxisHeldSideways(acceleration, *mSideways);
      angularVelocity = SwitchSixAxisHeldSideways(angularVelocity, *mSideways);
    }
    mLast = ConvertSwitchSixAxis(acceleration, angularVelocity);
    mLast.AccelerometerTimestampMicroseconds = mWindowMicroseconds;
    mLast.GyroscopeTimestampMicroseconds = mWindowMicroseconds;
  }
  if (consume) {
    mAccelerationSum = {};
    mAngularVelocitySum = {};
    mSeconds = 0.0;
  }
  return mLast;
}

const char *SwitchMotionSourceName(SwitchMotionSource source) noexcept {
  switch (source) {
  case SwitchMotionSource::None: return "none";
  case SwitchMotionSource::FullKey: return "fullkey";
  case SwitchMotionSource::JoyDualLeft: return "joy-dual-left";
  case SwitchMotionSource::JoyDualRight: return "joy-dual-right";
  case SwitchMotionSource::Handheld: return "handheld";
  case SwitchMotionSource::JoyLeft: return "joy-left";
  case SwitchMotionSource::JoyRight: return "joy-right";
  }
  return "none";
}

SwitchMotionSource SwitchMotionSourceSelector::Select(const SwitchMotionDevices &devices, NativeGyroJoyCon joyCon,
                                                      std::uint64_t nowMicroseconds) noexcept {
  const bool left = joyCon == NativeGyroJoyCon::Left;
  const bool chosen = left ? devices.JoyDualLeft : devices.JoyDualRight;
  const bool other = left ? devices.JoyDualRight : devices.JoyDualLeft;
  if (devices.FullKey || chosen || !other) {
    mAwaiting = false;
  } else if (!mAwaiting) {
    mAwaiting = true;
    mAwaitingSinceMicroseconds = nowMicroseconds;
  }
  if (devices.FullKey) return SwitchMotionSource::FullKey;
  if (chosen) return left ? SwitchMotionSource::JoyDualLeft : SwitchMotionSource::JoyDualRight;
  if (other && nowMicroseconds - mAwaitingSinceMicroseconds >= FallbackMicroseconds)
    return left ? SwitchMotionSource::JoyDualRight : SwitchMotionSource::JoyDualLeft;
  if (devices.Handheld) return SwitchMotionSource::Handheld;
  return SwitchMotionSource::None;
}

SwitchPlayerTwoSensor SelectPlayerTwoSensor(const SwitchPlayerTwoDevice &device, NativeGyroJoyCon joyCon) noexcept {
  SwitchPlayerTwoSensor sensor{SwitchMotionSource::None, device.Sideways};
  if (device.FullKey) {
    sensor.Source = SwitchMotionSource::FullKey;
  } else if (device.JoyDualLeft && device.JoyDualRight) {
    sensor.Source =
        joyCon == NativeGyroJoyCon::Left ? SwitchMotionSource::JoyDualLeft : SwitchMotionSource::JoyDualRight;
  } else if (device.JoyDualLeft) {
    sensor.Source = SwitchMotionSource::JoyDualLeft;
  } else if (device.JoyDualRight) {
    sensor.Source = SwitchMotionSource::JoyDualRight;
  } else if (device.JoyLeft) {
    sensor.Source = SwitchMotionSource::JoyLeft;
  } else if (device.JoyRight) {
    sensor.Source = SwitchMotionSource::JoyRight;
  }
  if (sensor.Source == SwitchMotionSource::None) sensor.Sideways.reset();
  return sensor;
}

std::optional<SwitchSixAxisHandleRequest> PlayerTwoSensorHandle(std::uint32_t number,
                                                               SwitchMotionSource source) noexcept {
  if (number < 1U || number > 8U) return std::nullopt;
  const std::uint32_t id = kSwitchNpadIdNo1 + number - 1U;
  switch (source) {
  case SwitchMotionSource::FullKey: return SwitchSixAxisHandleRequest{id, kSwitchNpadStyleFullKey, 1, 0};
  case SwitchMotionSource::JoyDualLeft: return SwitchSixAxisHandleRequest{id, kSwitchNpadStyleJoyDual, 2, 0};
  case SwitchMotionSource::JoyDualRight: return SwitchSixAxisHandleRequest{id, kSwitchNpadStyleJoyDual, 2, 1};
  case SwitchMotionSource::JoyLeft: return SwitchSixAxisHandleRequest{id, kSwitchNpadStyleJoyLeft, 1, 0};
  case SwitchMotionSource::JoyRight: return SwitchSixAxisHandleRequest{id, kSwitchNpadStyleJoyRight, 1, 0};
  case SwitchMotionSource::Handheld:
  case SwitchMotionSource::None: break;
  }
  return std::nullopt;
}

std::string SwitchPlayerTwoMotionLine(SwitchPlayerTwoMotionEvent event, const SwitchPlayerTwoSensor &sensor,
                                      std::uint32_t number, std::uint32_t result, const char *why) {
  const char *name = SwitchMotionSourceName(sensor.Source);
  const char *reason = why != nullptr ? why : "";
  char text[192] = {};
  switch (event) {
  case SwitchPlayerTwoMotionEvent::Ready: {
    const char *hold = !sensor.Sideways.has_value()               ? "upright"
                       : *sensor.Sideways == NativeJoyConSide::Left ? "sideways: left Joy-Con"
                                                                    : "sideways: right Joy-Con";
    std::snprintf(text, sizeof(text), "motion: player 2 sensor=%s ready (controller %" PRIu32 ", held %s)", name,
                  number, hold);
    break;
  }
  case SwitchPlayerTwoMotionEvent::StartFailed:
    std::snprintf(text, sizeof(text), "motion: player 2 sensor=%s start failed rc=0x%" PRIX32 " (controller %" PRIu32 ")",
                  name, result, number);
    break;
  case SwitchPlayerTwoMotionEvent::Stopped:
    std::snprintf(text, sizeof(text), "motion: player 2 sensor=%s stopped (%s)", name, reason);
    break;
  case SwitchPlayerTwoMotionEvent::Restarted:
    std::snprintf(text, sizeof(text), "motion: player 2 sensor=%s restarted (its data stopped)", name);
    break;
  case SwitchPlayerTwoMotionEvent::None:
    std::snprintf(text, sizeof(text), "motion: player 2 sensor=none (%s)", reason);
    break;
  }
  return text;
}

std::optional<std::string> SwitchMotionLog::Observe(const SwitchMotionLogSample &sample,
                                                    std::uint64_t nowMicroseconds) {
  // A change waits this long after the previous line, so a state that flips
  // every poll still gives at most one line a second.
  constexpr std::uint64_t kChangeSpacingMicroseconds = 1'000'000;
  const Key key{sample.Wanted,      sample.ControllerInstance,    sample.Available, sample.Running,
                sample.StartResult, sample.GuestGyroscopeEnabled, sample.GyroJoyCon};
  ++mPolls;
  mWantedPolls += sample.Wanted ? 1U : 0U;
  mSamples += sample.SamplesAdded;
  mValidPolls += sample.GyroscopeValid ? 1U : 0U;
  mRestarts += sample.Restarted ? 1U : 0U;
  mPhysicalAimPolls += sample.PhysicalAim ? 1U : 0U;
  const std::uint64_t elapsed = nowMicroseconds - mWindowStartMicroseconds;
  const char *reason = nullptr;
  if (!mStarted) {
    reason = "start";
  } else if (key != mKey && elapsed >= kChangeSpacingMicroseconds) {
    reason = "change";
  } else if (elapsed >= IntervalMicroseconds) {
    if (mWantedPolls != 0U || sample.GuestGyroscopeSamples != mGuestSamplesAtWindowStart) reason = "interval";
  }
  std::optional<std::string> line;
  if (reason != nullptr) {
    char text[512];
    std::snprintf(text, sizeof(text),
                  "motion: reason=%s pad=%" PRId32 " wanted=%d available=%s sensor=%s start_rc=0x%" PRIX32
                  " window_s=%.1f polls=%" PRIu64 " wanted_polls=%" PRIu64 " samples=%" PRIu64
                  " valid=%" PRIu64 " restarts=%" PRIu64 " physical_aim=%" PRIu64 " guest_gyro=%s guest_ring=%" PRIu64
                  " guest_nonzero=%" PRIu64 " gyro_joycon=%s",
                  reason, sample.ControllerInstance, sample.Wanted ? 1 : 0, SwitchMotionSourceName(sample.Available),
                  SwitchMotionSourceName(sample.Running), sample.StartResult,
                  mStarted ? static_cast<double>(elapsed) * 1e-6 : 0.0, mPolls, mWantedPolls, mSamples, mValidPolls,
                  mRestarts, mPhysicalAimPolls, sample.GuestGyroscopeEnabled ? "on" : "off",
                  sample.GuestGyroscopeSamples - mGuestSamplesAtWindowStart,
                  sample.GuestNonzeroGyroscopeSamples - mGuestNonzeroAtWindowStart,
                  sample.GyroJoyCon == NativeGyroJoyCon::Left ? "left" : "right");
    line.emplace(text);
    mKey = key;
    mStarted = true;
  } else if (elapsed < IntervalMicroseconds) {
    return line;
  }
  // A line was written, or a quiet interval ended without one: a new window.
  mWindowStartMicroseconds = nowMicroseconds;
  mPolls = mWantedPolls = mSamples = mValidPolls = mRestarts = mPhysicalAimPolls = 0U;
  mGuestSamplesAtWindowStart = sample.GuestGyroscopeSamples;
  mGuestNonzeroAtWindowStart = sample.GuestNonzeroGyroscopeSamples;
  return line;
}

#if defined(__SWITCH__)
namespace {

using MotionSource = SwitchMotionSource;

static_assert(kSwitchNpadStyleFullKey == HidNpadStyleTag_NpadFullKey &&
              kSwitchNpadStyleHandheld == HidNpadStyleTag_NpadHandheld &&
              kSwitchNpadStyleJoyDual == HidNpadStyleTag_NpadJoyDual &&
              kSwitchNpadStyleJoyLeft == HidNpadStyleTag_NpadJoyLeft &&
              kSwitchNpadStyleJoyRight == HidNpadStyleTag_NpadJoyRight);
static_assert(kSwitchNpadIdNo1 == HidNpadIdType_No1 && kSwitchNpadIdHandheld == HidNpadIdType_Handheld);

// Restart a sensor whose data stalled at most this often.
constexpr std::uint64_t kRestartIntervalMicroseconds = 1'000'000;

struct SwitchMotionProvider {
  bool HandlesRequested = false;
  bool HandheldReady = false;
  bool FullKeyReady = false;
  bool JoyDualReady = false;
  // Never used unless its Ready flag is set: libnx aborts the app on a
  // handle with an invalid style index.
  HidSixAxisSensorHandle Handheld{};
  HidSixAxisSensorHandle FullKey{};
  HidSixAxisSensorHandle JoyDual[2]{};
  MotionSource Started = MotionSource::None;
  // hidStartSixAxisSensor's result for Started.
  Result StartResult = 0;
  // The current sensor has reported valid data since it last started.
  bool HadData = false;
  std::uint64_t StartedMicroseconds = 0;
  AppletHookCookie Hook{};
  // Set by the applet hook (focus change, resume); read by the poll. Both run
  // on the game thread (SDL's pump calls appletMainLoop), atomic regardless.
  std::atomic<bool> RestartRequested{false};
  SwitchMotionAccumulator Accumulator;
  SwitchMotionSourceSelector Selector;
  // SwitchMotionAvailableSource's pick for this poll.
  MotionSource Available = MotionSource::None;
};

SwitchMotionProvider& Provider() {
  static SwitchMotionProvider provider;
  return provider;
}

std::uint64_t NowMicroseconds() {
  return armTicksToNs(armGetSystemTick()) / 1000;
}

void OnAppletHook(AppletHookType hook, void* param) {
  if (hook == AppletHookType_OnFocusState || hook == AppletHookType_OnResume) {
    static_cast<SwitchMotionProvider*>(param)->RestartRequested.store(true, std::memory_order_relaxed);
  }
}

void RequestHandles(SwitchMotionProvider& provider) {
  if (provider.HandlesRequested) return;
  provider.HandlesRequested = true;
  // Computed by libnx without IPC; fails only for unsupported styles.
  provider.HandheldReady = R_SUCCEEDED(hidGetSixAxisSensorHandles(
      &provider.Handheld, 1, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld));
  provider.FullKeyReady = R_SUCCEEDED(hidGetSixAxisSensorHandles(
      &provider.FullKey, 1, HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey));
  provider.JoyDualReady = R_SUCCEEDED(hidGetSixAxisSensorHandles(
      provider.JoyDual, 2, HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual));
  appletHook(&provider.Hook, &OnAppletHook, &provider);
}

SwitchMotionDevices ReadDevices(const SwitchMotionProvider& provider) {
  SwitchMotionDevices devices;
  HidNpadCommonState state{};
  const u32 player1 = hidGetNpadStyleSet(HidNpadIdType_No1);
  devices.FullKey = provider.FullKeyReady && (player1 & HidNpadStyleTag_NpadFullKey) != 0 &&
      hidGetNpadStatesFullKey(HidNpadIdType_No1, &state, 1) != 0 &&
      (state.attributes & HidNpadAttribute_IsConnected) != 0;
  if (provider.JoyDualReady && (player1 & HidNpadStyleTag_NpadJoyDual) != 0 &&
      hidGetNpadStatesJoyDual(HidNpadIdType_No1, &state, 1) != 0) {
    devices.JoyDualLeft = (state.attributes & HidNpadAttribute_IsLeftConnected) != 0;
    devices.JoyDualRight = (state.attributes & HidNpadAttribute_IsRightConnected) != 0;
  }
  devices.Handheld = provider.HandheldReady &&
      (hidGetNpadStyleSet(HidNpadIdType_Handheld) & HidNpadStyleTag_NpadHandheld) != 0 &&
      hidGetNpadStatesHandheld(HidNpadIdType_Handheld, &state, 1) != 0 &&
      (state.attributes & HidNpadAttribute_IsConnected) != 0;
  return devices;
}

HidSixAxisSensorHandle HandleFor(const SwitchMotionProvider& provider, MotionSource source) {
  switch (source) {
  case MotionSource::FullKey: return provider.FullKey;
  case MotionSource::JoyDualLeft: return provider.JoyDual[0];
  case MotionSource::JoyDualRight: return provider.JoyDual[1];
  case MotionSource::Handheld: return provider.Handheld;
  case MotionSource::JoyLeft:
  case MotionSource::JoyRight:
  case MotionSource::None: break;
  }
  return {};
}

void Stop(SwitchMotionProvider& provider) {
  if (provider.Started == MotionSource::None) return;
  hidStopSixAxisSensor(HandleFor(provider, provider.Started));
  provider.Started = MotionSource::None;
}

// A failed start is retried by the stall check of PollSwitchMotion.
void Start(SwitchMotionProvider& provider, MotionSource source, std::uint64_t now) {
  provider.StartResult = 0;
  if (source == MotionSource::None) return;
  provider.StartResult = hidStartSixAxisSensor(HandleFor(provider, source));
  provider.Started = source;
  provider.StartedMicroseconds = now;
  provider.Accumulator.Reset(now);
}

// The sensor's LIFO into the accumulator; how many samples were new.
std::size_t ObserveSixAxis(HidSixAxisSensorHandle handle, SwitchMotionAccumulator& accumulator, std::uint64_t now) {
  HidSixAxisSensorState states[17];
  const size_t count = hidGetSixAxisSensorStates(handle, states, sizeof(states) / sizeof(states[0]));
  std::array<SwitchSixAxisSample, 17> samples{};
  for (size_t index = 0; index < count && index < samples.size(); ++index) {
    const auto& state = states[index];
    samples[index] = {state.sampling_number,
                      state.delta_time,
                      {state.acceleration.x, state.acceleration.y, state.acceleration.z},
                      {state.angular_velocity.x, state.angular_velocity.y, state.angular_velocity.z},
                      (state.attributes & HidSixAxisSensorAttribute_IsConnected) != 0};
  }
  return accumulator.Observe(std::span(samples.data(), std::min(count, samples.size())), now);
}

} // namespace

SwitchMotionSource SwitchMotionAvailableSource(NativeGyroJoyCon joyCon, bool handheldOnly) noexcept {
  auto& provider = Provider();
  RequestHandles(provider);
  provider.Available = provider.Selector.Select(PlayerOneMotionDevices(ReadDevices(provider), handheldOnly), joyCon,
                                                NowMicroseconds());
  return provider.Available;
}

SwitchMotionPoll PollSwitchMotion(bool wanted, bool consume) noexcept {
  auto& provider = Provider();
  RequestHandles(provider);
  SwitchMotionPoll result;
  const std::uint64_t now = NowMicroseconds();
  const bool inFocus = appletGetFocusState() == AppletFocusState_InFocus;
  // Out of focus (HOME menu, sleep, the controller applet) the sensor is
  // stopped; it starts again on the first poll back in focus.
  const MotionSource target = wanted && inFocus ? provider.Available : MotionSource::None;
  const bool restart = inFocus && provider.RestartRequested.exchange(false, std::memory_order_relaxed);
  if (target != provider.Started || (restart && target != MotionSource::None)) {
    Stop(provider);
    Start(provider, target, now);
    result.SourceChanged = true;
    provider.HadData = false;
  }
  if (provider.Started == MotionSource::None) {
    result.StartResult = provider.StartResult;
    return result;
  }

  result.SamplesAdded = ObserveSixAxis(HandleFor(provider, provider.Started), provider.Accumulator, now);
  result.Motion = provider.Accumulator.Take(consume, now);
  if (result.Motion.GyroscopeValid) provider.HadData = true;
  // Data that stopped arriving (a sensor that did not survive a mode change
  // or a resume without a focus message): start it again. Only the first
  // restart after real data resets the caller's pose; retries of a sensor
  // that never answers do not.
  if (provider.Accumulator.Stale(now) && now - provider.StartedMicroseconds > kRestartIntervalMicroseconds) {
    const MotionSource source = provider.Started;
    Stop(provider);
    Start(provider, source, now);
    result.SourceChanged = provider.HadData;
    result.Restarted = true;
    provider.HadData = false;
  }
  result.Running = provider.Started;
  result.StartResult = provider.StartResult;
  return result;
}

SwitchPlayerTwoMotion::~SwitchPlayerTwoMotion() { static_cast<void>(Stop(nullptr)); }

std::optional<std::string> SwitchPlayerTwoMotion::Stop(const char *why) {
  const SwitchPlayerTwoSensor stopped = mStarted;
  if (mHandleValid) {
    HidSixAxisSensorHandle handle{};
    handle.type_value = mHandle;
    hidStopSixAxisSensor(handle);
  }
  mHandleValid = false;
  mStarted = {};
  mHadData = false;
  if (stopped.Source == SwitchMotionSource::None) return std::nullopt;
  return SwitchPlayerTwoMotionLine(SwitchPlayerTwoMotionEvent::Stopped, stopped, mNumber, 0, why);
}

// A handle libnx refuses (no such style) is not retried: the controller's
// style has to change first. A refused start is retried by the stall check.
void SwitchPlayerTwoMotion::Start(const SwitchPlayerTwoSensor &sensor, std::uint64_t now,
                                  std::vector<std::string> &lines) {
  mStarted = sensor;
  mHadData = false;
  mHandleValid = false;
  mStartedMicroseconds = now;
  mAccumulator.Reset(now, sensor.Sideways);
  if (sensor.Source == SwitchMotionSource::None) return;
  const auto request = PlayerTwoSensorHandle(mNumber, sensor.Source);
  Result rc = MAKERESULT(Module_Libnx, LibnxError_BadInput);
  HidSixAxisSensorHandle handles[2]{};
  if (request.has_value())
    rc = hidGetSixAxisSensorHandles(handles, request->Count, static_cast<HidNpadIdType>(request->NpadId),
                                    static_cast<HidNpadStyleTag>(request->Style));
  if (R_SUCCEEDED(rc)) {
    mHandle = handles[request->Index].type_value;
    mHandleValid = true;
    rc = hidStartSixAxisSensor(handles[request->Index]);
  }
  lines.push_back(SwitchPlayerTwoMotionLine(
      R_SUCCEEDED(rc) ? SwitchPlayerTwoMotionEvent::Ready : SwitchPlayerTwoMotionEvent::StartFailed, sensor, mNumber,
      rc, nullptr));
}

SwitchPlayerTwoMotion::Poll SwitchPlayerTwoMotion::Read(const SwitchPlayerTwoSensor &sensor, const char *off,
                                                        bool consume) {
  Poll result;
  const std::uint64_t now = NowMicroseconds();
  // Out of focus (HOME menu, sleep, the controller applet) the sensor is
  // stopped, as player 1's; it starts again on the first read back in focus.
  const char *why = off != nullptr ? off
                    : appletGetFocusState() == AppletFocusState_InFocus ? nullptr
                                                                        : "out of focus";
  const SwitchPlayerTwoSensor target = why == nullptr ? sensor : SwitchPlayerTwoSensor{};
  if (target != mStarted) {
    const char *stopWhy = why != nullptr                                  ? why
                          : target.Source == SwitchMotionSource::None ? "its controller has no sensor now"
                                                                      : "its controller changed";
    if (auto line = Stop(stopWhy)) result.Lines.push_back(std::move(*line));
    Start(target, now, result.Lines);
    result.SensorChanged = true;
  }
  if (!mAnnounced) {
    // The join's line: ready (above), or why there is none.
    mAnnounced = true;
    if (mStarted.Source == SwitchMotionSource::None)
      result.Lines.push_back(SwitchPlayerTwoMotionLine(SwitchPlayerTwoMotionEvent::None, {}, mNumber, 0,
                                                       why != nullptr ? why : "its controller has no sensor"));
  }
  if (!mHandleValid) return result;
  HidSixAxisSensorHandle handle{};
  handle.type_value = mHandle;
  ObserveSixAxis(handle, mAccumulator, now);
  result.Motion = mAccumulator.Take(consume, now);
  if (result.Motion.GyroscopeValid) mHadData = true;
  // Data that stopped arriving: started again, at most once a second. Only
  // the first restart after real data re-aligns the pose and is logged.
  if (mAccumulator.Stale(now) && now - mStartedMicroseconds > kRestartIntervalMicroseconds) {
    hidStopSixAxisSensor(handle);
    hidStartSixAxisSensor(handle);
    mStartedMicroseconds = now;
    mAccumulator.Reset(now, mStarted.Sideways);
    if (mHadData) {
      result.SensorChanged = true;
      result.Lines.push_back(
          SwitchPlayerTwoMotionLine(SwitchPlayerTwoMotionEvent::Restarted, mStarted, mNumber, 0, nullptr));
    }
    mHadData = false;
  }
  return result;
}
#endif

} // namespace Oot3dNativeGame
