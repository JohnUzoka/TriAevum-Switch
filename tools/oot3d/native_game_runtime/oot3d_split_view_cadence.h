#pragma once

// Player 2's half at 60 FPS (split screen, mode=view; SWITCH_PORT.md "Player
// 2's half at 60 FPS"). Both games take 30 steps a second. Player 1's half
// shows two pictures per step at 60 FPS (its step frame and the in-between
// frame of the delayed presentation, oot3d_native_frame_rate.h); player 2's
// showed each of its frames once and then the same picture again, so it ran
// at 30 beside player 1's 60 (english.9/int.2 perf.txt: split_view
// frames=75 repeats=75 per 150 presents, the probe's frame_hz=30.0 at
// hz=60.0 refreshes).
//
// With player 1's in-between frames on, player 2's half follows the same
// delayed presentation: when a new frame of its game closes, the present
// shows its previous frame exactly (alpha 0 of the pair, ExactStep), and the
// next present without a new frame shows the pair at 1/2. A pair that is not
// continuous (a scene change, the first frame) shows the new frame as it is.
// The in-between frame shows the last picture again where player 1's would:
// its cadence locked at 30, its governor's last in-between dropped (the pair
// did not fit the GPU), or player 2's own pause page up (the menu at its own
// 30 Hz, oot3d_top_screen_menu_cadence.h).
//
// Split screen at 60 FPS also takes Resolution at 60 FPS as Dynamic: each
// half is 640x720 (fill=tall: half the pixels of player 1's full screen),
// and both games draw in every pair, so a pair that would not fit steps the
// scale down (oot3d_native_dynamic_resolution.h) instead of dropping both
// halves' in-between frames; Full comes back when player 2 leaves.

#include "oot3d_native_dynamic_resolution.h"

#include <cstdint>

namespace Oot3dNativeGame::SplitViewCadence {

enum class Show : std::uint8_t {
    Step,       // a new frame: the pair's previous frame exactly (alpha 0)
    Direct,     // a new frame as it is (30 FPS, no previous, not continuous)
    InBetween,  // the pair at 1/2
    Again,      // the last picture again
};

inline constexpr float kInBetweenAlpha = 0.5F;

struct Inputs {
    // Player 1's presentation interpolates at 60 FPS, two pictures a step.
    bool Interpolation = false;
    // A frame of player 2's game closed since the last present.
    bool NewFrame = false;
    // The new frame's pair (its previous frame kept) was prepared and
    // taken as continuous.
    bool ContinuousPair = false;
    // No new frame: the newest pair's in-between frame was not shown yet.
    bool InBetweenDue = false;
    // The in-between frame shows the last picture again (player 1's cadence
    // locked at 30 or its last in-between dropped, player 2's pause page).
    bool Hold = false;
};

[[nodiscard]] constexpr Show Resolve(const Inputs& in) noexcept {
    if (in.NewFrame) return in.Interpolation && in.ContinuousPair ? Show::Step : Show::Direct;
    if (in.Interpolation && in.InBetweenDue && !in.Hold) return Show::InBetween;
    return Show::Again;
}

// Resolution at 60 FPS in effect: Dynamic while the screen is split.
[[nodiscard]] constexpr DynamicResolutionSixtyMode EffectiveResolutionSixty(DynamicResolutionSixtyMode chosen,
                                                                            bool split) noexcept {
    return split ? DynamicResolutionSixtyMode::Dynamic : chosen;
}

} // namespace Oot3dNativeGame::SplitViewCadence
