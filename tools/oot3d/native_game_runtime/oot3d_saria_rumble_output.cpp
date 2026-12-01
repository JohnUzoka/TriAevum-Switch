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

namespace {
std::uint64_t Send(const std::array<std::uint32_t, 2> &stored, int motors, float strength) {
  HidVibrationDeviceHandle handles[2];
  std::memcpy(handles, stored.data(), sizeof(handles));
  HidVibrationValue values[2];
  for (auto &value : values) value = {strength, 160.0F, strength, 320.0F};
  return R_SUCCEEDED(hidSendVibrationValues(handles, values, motors)) ? 1U : 0U;
}
} // namespace
#endif

std::string Output::Present(int amplitude, std::uint8_t controllers) {
  amplitude = std::clamp(amplitude, 0, 255);
  std::string line;
  if (!mInitialized || controllers != mControllers) {
#if defined(__SWITCH__)
    // Player 1's controllers changed (chosen on the title, player 2 took
    // controller 1): the old ones stop, the new ones' motors are set up.
    for (const auto &device : mDevices) mSends += Send(device.Handles, device.Motors, 0.0F);
    mDevices.clear();
    unsigned failures = 0U;
    for (const auto &target : VibrationDevices(controllers)) {
      HidVibrationDeviceHandle handles[2]{};
      if (R_FAILED(hidInitializeVibrationDevices(handles, target.Motors, static_cast<HidNpadIdType>(target.Npad),
                                                 static_cast<HidNpadStyleTag>(target.Style)))) {
        ++failures;
        continue;
      }
      Device device;
      device.Motors = target.Motors;
      std::memcpy(device.Handles.data(), handles, sizeof(handles));
      mDevices.push_back(device);
    }
    line = "rumble: player 1's controllers (bits) " + std::to_string(controllers) + ": " +
           std::to_string(mDevices.size()) + " vibration device(s) ready, " + std::to_string(failures) + " refused";
#else
    if (!mInitialized) line = "rumble: no vibration output on this platform";
#endif
    mInitialized = true;
    mControllers = controllers;
    mLast = -1;
  }
  if (amplitude == mLast) return line;
  mLast = amplitude;
#if defined(__SWITCH__)
  const float strength = float(amplitude) / 255.0F;
  for (const auto &device : mDevices) mSends += Send(device.Handles, device.Motors, strength);
#else
  ++mSends;
#endif
  return line;
}

} // namespace Oot3dNativeGame::SariaRumble
