// SPDX-License-Identifier: GPL-2.0-or-later
// SariaUI rumble's motors (oot3d_saria_rumble.h): libnx HID vibration.
#include "oot3d_saria_rumble.h"

#if defined(__SWITCH__)
#include <switch.h>
#endif

#include <cstring>

namespace Oot3dNativeGame::SariaRumble {

std::string Output::Present(int amplitude) {
  amplitude = std::clamp(amplitude, 0, 255);
  std::string line;
#if defined(__SWITCH__)
  static_assert(sizeof(HidVibrationDeviceHandle) == sizeof(std::uint32_t));
  if (!mInitialized) {
    mInitialized = true;
    // Two motors per controller: handheld, then player 1 as a Pro
    // Controller or a Joy-Con pair (whichever is connected answers).
    struct Device {
      HidNpadIdType Id;
      HidNpadStyleTag Style;
    };
    constexpr Device kDevices[] = {{HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld},
                                   {HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey},
                                   {HidNpadIdType_No1, HidNpadStyleTag_NpadJoyDual}};
    unsigned failures = 0U;
    for (const auto &device : kDevices) {
      HidVibrationDeviceHandle handles[2]{};
      if (R_FAILED(hidInitializeVibrationDevices(handles, 2, device.Id, device.Style))) {
        ++failures;
        continue;
      }
      std::memcpy(&mHandles[mDevices * 2U], handles, sizeof(handles));
      ++mDevices;
    }
    line = "rumble: " + std::to_string(mDevices) + " vibration device pair(s) ready, " + std::to_string(failures) +
           " refused";
  }
  if (amplitude == mLast || mDevices == 0U) return line;
  mLast = amplitude;
  const float strength = float(amplitude) / 255.0F;
  HidVibrationValue values[6];
  for (auto &value : values) value = {strength, 160.0F, strength, 320.0F};
  HidVibrationDeviceHandle handles[6];
  std::memcpy(handles, mHandles.data(), sizeof(handles));
  for (unsigned d = 0; d < mDevices; ++d)
    if (R_SUCCEEDED(hidSendVibrationValues(&handles[d * 2U], &values[d * 2U], 2))) ++mSends;
#else
  if (amplitude != mLast) {
    mLast = amplitude;
    ++mSends;
  }
  if (!mInitialized) {
    mInitialized = true;
    line = "rumble: no vibration output on this platform";
  }
#endif
  return line;
}

} // namespace Oot3dNativeGame::SariaRumble
