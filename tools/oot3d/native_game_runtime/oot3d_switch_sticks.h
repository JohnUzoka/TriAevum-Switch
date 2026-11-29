#pragma once

// Player 1's sticks on the Switch, merged over the devices behind SDL pad 0
// (PollNativeA32Input, oot3d_native_a32_window_input.cpp).
//
// devkitPro's SDL pad 0 is libnx's default pad: the handheld plus npad No1
// (a Pro Controller, a Joy-Con pair, or sys-autopilot's virtual Pro
// Controller). libnx's padUpdate ORs their buttons but takes each stick from
// the FIRST device whose stick is off (0, 0), and it reads the handheld
// first. The user's Switch Lite stick rests at about (-1021, -301) (game log,
// 11/29), so the stick of a controller on No1 never reached the game while
// its buttons did. Here each stick comes from the device that deflects it
// the most, so any connected controller moves Link and a resting stick never
// masks one that is held.
//
// Pure and tested on the host (oot3d_switch_sticks_tests.cpp); the libnx
// reads stay in the window input.

#include <cstddef>
#include <cstdint>
#include <span>

namespace Oot3dNativeGame {

// One stick in libnx's units and directions: -32767..32767, +X right,
// +Y up (PhysicalInputState's convention).
struct SwitchStick {
  std::int16_t X = 0;
  std::int16_t Y = 0;
};

// One device's two sticks.
struct SwitchSticks {
  SwitchStick Left;
  SwitchStick Right;
};

struct SwitchStickMerge {
  SwitchSticks Sticks;
  // The device each stick came from (index into the sources).
  std::size_t LeftSource = 0;
  std::size_t RightSource = 0;
};

// Per stick, the source with the largest deflection; the earlier source on a
// tie (all at rest: source 0). No sources: both sticks centred.
[[nodiscard]] constexpr SwitchStickMerge MergeSwitchSticks(std::span<const SwitchSticks> sources) noexcept {
  const auto magnitude = [](const SwitchStick &stick) {
    return static_cast<std::int64_t>(stick.X) * stick.X + static_cast<std::int64_t>(stick.Y) * stick.Y;
  };
  SwitchStickMerge merge;
  std::int64_t left = -1;
  std::int64_t right = -1;
  for (std::size_t index = 0; index < sources.size(); ++index) {
    if (const auto value = magnitude(sources[index].Left); value > left) {
      left = value;
      merge.Sticks.Left = sources[index].Left;
      merge.LeftSource = index;
    }
    if (const auto value = magnitude(sources[index].Right); value > right) {
      right = value;
      merge.Sticks.Right = sources[index].Right;
      merge.RightSource = index;
    }
  }
  return merge;
}

} // namespace Oot3dNativeGame
