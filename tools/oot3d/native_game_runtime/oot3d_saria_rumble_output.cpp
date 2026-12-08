// SPDX-License-Identifier: GPL-2.0-or-later
// SariaUI rumble's motors (oot3d_saria_rumble.h): libnx HID vibration.
#include "oot3d_saria_rumble.h"

#if defined(__SWITCH__)
#include <switch.h>
#endif

#include <cstring>

namespace Oot3dNativeGame::SariaRumble {

#if defined(__SWITCH__)
static_assert(sizeof(HidVibrationDeviceHandle) == sizeof(std::uint32_t));
static_assert(kVibrationNpadHandheld == HidNpadIdType_Handheld && HidNpadIdType_No1 == 0 && HidNpadIdType_No8 == 7);
static_assert(kVibrationStyleFullKey == HidNpadStyleTag_NpadFullKey &&
              kVibrationStyleHandheld == HidNpadStyleTag_NpadHandheld &&
              kVibrationStyleJoyDual == HidNpadStyleTag_NpadJoyDual &&
              kVibrationStyleJoyLeft == HidNpadStyleTag_NpadJoyLeft &&
              kVibrationStyleJoyRight == HidNpadStyleTag_NpadJoyRight);
#endif

namespace {
template <typename D> std::uint64_t Send(const D &device, float strength) {
#if defined(__SWITCH__)
  HidVibrationDeviceHandle handles[2];
  std::memcpy(handles, device.Handles.data(), sizeof(handles));
  HidVibrationValue values[2];
  for (auto &value : values) value = {strength, 160.0F, strength, 320.0F};
  return R_SUCCEEDED(hidSendVibrationValues(handles, values, device.Target.Motors)) ? 1U : 0U;
#else
  (void)device, (void)strength;
  return 1U;
#endif
}
} // namespace

std::string Output::Present(int amplitude, std::uint8_t controllers) {
  amplitude = std::clamp(amplitude, 0, 255);
  if (!mInitialized && amplitude == 0) return {}; // disabled: no motor setup or stop to send
  std::string line;
  if (!mInitialized || controllers != mControllers) {
    // The player's controllers changed (player 1's chosen on the title or
    // given up to player 2; player 2 joined, left or joined again): the old
    // ones stop, the new ones' motors are set up.
    for (const auto &device : mDevices) mSends += Send(device, 0.0F);
    mDevices.clear();
    unsigned failures = 0U;
    for (const auto &target : VibrationDevices(controllers, mPlayer == 1U)) {
      Device device{target, {}};
#if defined(__SWITCH__)
      HidVibrationDeviceHandle handles[2]{};
      if (R_FAILED(hidInitializeVibrationDevices(handles, target.Motors, static_cast<HidNpadIdType>(target.Npad),
                                                 static_cast<HidNpadStyleTag>(target.Style)))) {
        ++failures;
        continue;
      }
      std::memcpy(device.Handles.data(), handles, sizeof(handles));
#endif
      mDevices.push_back(device);
    }
    line = "rumble: player " + std::to_string(mPlayer) + "'s controllers (bits) " + std::to_string(controllers) +
           ": " + std::to_string(mDevices.size()) + " vibration device(s) ready, " + std::to_string(failures) +
           " refused";
#if !defined(__SWITCH__)
    line += " (no vibration output on this platform)";
#endif
    mInitialized = true;
    mControllers = controllers;
    mLast = -1;
  }
  if (amplitude == mLast) return line;
  mLast = amplitude;
  const float strength = float(amplitude) / 255.0F;
  for (const auto &device : mDevices) mSends += Send(device, strength);
  return line;
}

} // namespace Oot3dNativeGame::SariaRumble
