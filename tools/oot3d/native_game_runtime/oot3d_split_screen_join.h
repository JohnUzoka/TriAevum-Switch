#pragma once

// Split screen drop-in (SWITCH_PORT.md "Split screen: drop-in join"): with
// split screen on, player 2's half starts as a dark tinted panel with "Press
// (A) to join" while player 1 plays in theirs. A on player 2's controller
// boots instance 2 (oot3d_splitscreen_probe.h) behind the panel, which fades
// out once its first frame is shown; holding − for 2 s (a lone right
// Joy-Con: +), or L3+R3 > Game > Split screen > Player 2 leaves, covers the
// half again and closes instance 2 and the in-process link. This header is
// the part tested on the host: the phases and the panel's layout. The
// session (oot3d_native_a32_window_split_view.cpp) reads the controller,
// boots and closes the instance and draws the panel.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace Oot3dNativeGame::SplitScreenJoin {

enum class Phase : std::uint8_t {
    Waiting,    // the panel and its prompt; player 2's game is not running
    Booting,    // A pressed: instance 2 boots behind the opaque panel
    Revealing,  // its first frame is shown: the panel fades out
    Playing,    // player 2 plays
    Covering,   // leaving: the panel fades in over player 2's game
    Closing,    // instance 2 and the link are closing behind the panel
};

inline constexpr double kRevealSeconds = 0.6;
inline constexpr double kCoverSeconds = 0.35;
inline constexpr double kLeaveHoldSeconds = 2.0;
// A leave hold shorter than this shows no progress (a tap of −).
inline constexpr double kLeaveProgressDelaySeconds = 0.25;
inline constexpr double kPulseSeconds = 1.6;
// After the reveal, how long the "Hold − to leave" hint stays.
inline constexpr double kLeaveHintSeconds = 6.0;
// The reveal waits for its game's first scene (the title) plus this: the
// boot's first frames are black, then the loading triangle, and the title
// fades in from black (console, split.14: first frame 0.6 s after A, scene
// at 1.0 s, the title drawn at ~2 s).
inline constexpr double kSceneSettleSeconds = 1.0;
// Without a scene this long after its first frame, it is revealed anyway.
inline constexpr double kRevealAnywaySeconds = 8.0;

// When player 2's game is worth revealing (the session's Input::Shown).
class RevealGate {
  public:
    void Reset() noexcept { mFirstFrame = mScene = -1.0; }
    // `frameShown`: a frame of this join is on screen; `inScene`: its game
    // has loaded a scene.
    [[nodiscard]] bool Ready(double now, bool frameShown, bool inScene) noexcept {
        if (frameShown && mFirstFrame < 0.0) mFirstFrame = now;
        if (inScene && mScene < 0.0) mScene = now;
        if (mFirstFrame < 0.0) return false;
        return (mScene >= 0.0 && now - mScene >= kSceneSettleSeconds) || now - mFirstFrame >= kRevealAnywaySeconds;
    }

  private:
    double mFirstFrame = -1.0, mScene = -1.0;
};

// One host frame of player 2's seat.
struct Input {
    double Now = 0.0;  // seconds, monotonic
    // Player 2's controller is theirs (pad=1: after the hand-off to player 2).
    bool Ready = true;
    bool JoinHeld = false;   // A
    bool LeaveHeld = false;  // −, or + on a lone right Joy-Con
    bool MenuLeave = false;  // L3+R3 > Game > Split screen > Player 2 leaves
    bool Shown = false;      // instance 2's game is on screen (RevealGate)
    bool Stopped = false;    // instance 2's thread is over (it failed to boot)
    bool Released = false;   // the closing is done: instance, player 2 and link gone
};

enum class Action : std::uint8_t { None, Boot, Close };

class Machine {
  public:
    // One step per host frame; the action the session takes now.
    Action Step(const Input& in) {
        switch (mPhase) {
        case Phase::Waiting:
            // A fresh press only: held through the hand-off, a leave or a
            // file select's last A does not join.
            if (!in.Ready) {
                mArmed = false;
                return Action::None;
            }
            if (!in.JoinHeld) {
                mArmed = true;
                return Action::None;
            }
            if (!mArmed) return Action::None;
            mArmed = false;
            ++mJoins;
            Enter(Phase::Booting, in.Now);
            return Action::Boot;
        case Phase::Booting:
            if (in.Stopped || in.MenuLeave) return Close(in.Now);
            if (in.Shown) Enter(Phase::Revealing, in.Now);
            return Action::None;
        case Phase::Revealing:
        case Phase::Playing:
            if (in.Stopped) return Close(in.Now);
            if (in.MenuLeave) {
                Enter(Phase::Covering, in.Now);
                return Action::None;
            }
            if (mPhase == Phase::Revealing && in.Now - mSince >= kRevealSeconds) Enter(Phase::Playing, in.Now);
            if (mPhase != Phase::Playing) return Action::None;
            if (!in.LeaveHeld) {
                mLeaveSince = -1.0;
                return Action::None;
            }
            if (mLeaveSince < 0.0) mLeaveSince = in.Now;
            if (in.Now - mLeaveSince >= kLeaveHoldSeconds) Enter(Phase::Covering, in.Now);
            return Action::None;
        case Phase::Covering:
            if (in.Stopped || in.Now - mSince >= kCoverSeconds) return Close(in.Now);
            return Action::None;
        case Phase::Closing:
            if (in.Released) Enter(Phase::Waiting, in.Now);
            return Action::None;
        }
        return Action::None;
    }

    [[nodiscard]] Phase Current() const noexcept { return mPhase; }
    // Joins so far (the first is 1).
    [[nodiscard]] std::uint32_t Joins() const noexcept { return mJoins; }

    // How opaque the panel is over player 2's half at `now` (0: not drawn).
    [[nodiscard]] float PanelAlpha(double now) const noexcept {
        switch (mPhase) {
        case Phase::Revealing:
            return 1.0F - Smooth((now - mSince) / kRevealSeconds);
        case Phase::Playing:
            return 0.0F;
        case Phase::Covering:
            return Smooth((now - mSince) / kCoverSeconds);
        default:
            return 1.0F;
        }
    }
    // Playing: how far the leave hold is (0 until kLeaveProgressDelaySeconds).
    [[nodiscard]] float LeaveProgress(double now) const noexcept {
        if (mPhase != Phase::Playing || mLeaveSince < 0.0) return 0.0F;
        const double held = now - mLeaveSince;
        if (held < kLeaveProgressDelaySeconds) return 0.0F;
        return static_cast<float>(std::clamp(held / kLeaveHoldSeconds, 0.0, 1.0));
    }
    // The leave hint's opacity: shown for a while after the reveal.
    [[nodiscard]] float LeaveHintAlpha(double now) const noexcept {
        if (mPhase != Phase::Playing) return 0.0F;
        const double left = kLeaveHintSeconds - (now - mSince);
        return static_cast<float>(std::clamp(left / 0.5, 0.0, 1.0));
    }
    // 0..1, the prompt's pulse.
    [[nodiscard]] static float Pulse(double now) noexcept {
        constexpr double kTwoPi = 6.283185307179586;
        return static_cast<float>(0.5 - 0.5 * std::cos(kTwoPi * now / kPulseSeconds));
    }

  private:
    static float Smooth(double t) noexcept {
        const double x = std::clamp(t, 0.0, 1.0);
        return static_cast<float>(x * x * (3.0 - 2.0 * x));
    }
    void Enter(Phase phase, double now) noexcept {
        mPhase = phase;
        mSince = now;
        mLeaveSince = -1.0;
    }
    Action Close(double now) noexcept {
        Enter(Phase::Closing, now);
        return Action::Close;
    }

    Phase mPhase = Phase::Waiting;
    double mSince = 0.0;
    double mLeaveSince = -1.0;
    bool mArmed = false;
    std::uint32_t mJoins = 0U;
};

// Shared with L3+R3 > Game > Split screen (any thread).
struct Control {
    // This run has the join panel (split screen on, a controller for player 2).
    std::atomic<bool> Active{false};
    std::atomic<Phase> Current{Phase::Waiting};
    std::atomic<bool> LeaveRequested{false};
};

// The settings menu in split screen is shared: either player's menu chord
// (a sideways Joy-Con's stick click + its + or −, a controller's L3 + R3,
// read from that player's npad) opens it for that player, who alone
// controls it and closes it with the same chord. Opened otherwise (SDL's
// L3+R3 with player 1 on SDL), it has no seat and its own chord closes it.
enum class MenuSeat : std::uint8_t { None, PlayerOne, PlayerTwo };

class MenuOwner {
  public:
    // One host frame: `open`, the menu is open; each player's chord held.
    // True: toggle the menu now.
    [[nodiscard]] bool Step(bool open, bool playerOneChord, bool playerTwoChord) noexcept {
        const bool onePressed = playerOneChord && !mOneHeld;
        const bool twoPressed = playerTwoChord && !mTwoHeld;
        mOneHeld = playerOneChord;
        mTwoHeld = playerTwoChord;
        if (!open) {
            // Closed (also by the window's X): no seat until a chord opens it.
            mSeat = onePressed   ? MenuSeat::PlayerOne
                    : twoPressed ? MenuSeat::PlayerTwo
                                 : MenuSeat::None;
            return mSeat != MenuSeat::None;
        }
        if ((mSeat == MenuSeat::PlayerOne && onePressed) || (mSeat == MenuSeat::PlayerTwo && twoPressed)) {
            mSeat = MenuSeat::None;
            return true;
        }
        return false;
    }
    [[nodiscard]] MenuSeat Seat() const noexcept { return mSeat; }

  private:
    MenuSeat mSeat = MenuSeat::None;
    bool mOneHeld = false, mTwoHeld = false;
};

// The panel over a half (window pixels, origin top-left).
struct Rect {
    float X = 0.0F, Y = 0.0F, Width = 0.0F, Height = 0.0F;
};

inline constexpr std::string_view kLabel = "Player 2";
inline constexpr std::string_view kPress = "Press";
inline constexpr std::string_view kToJoin = "to join";

// Where the panel's text goes: a "Player 2" label, the prompt line "Press
// (A) to join" centred in the half, and a hint line below (the controller to
// use). Text positions are each line's top-left.
struct Layout {
    float LabelSize = 0.0F, PromptSize = 0.0F, HintSize = 0.0F;
    float LabelX = 0.0F, LabelY = 0.0F;
    float PromptY = 0.0F;  // the prompt line's top
    float PressX = 0.0F;
    float GlyphX = 0.0F, GlyphY = 0.0F, GlyphRadius = 0.0F;  // the A glyph's centre
    float JoinX = 0.0F;
    float HintX = 0.0F, HintY = 0.0F;
};

// The prompt line fills at most this much of the half's width, the hint line
// this much (each scaled down to fit).
inline constexpr float kPromptMaxWidth = 0.86F;
inline constexpr float kHintMaxWidth = 0.92F;

// `width(text, size)`: the font's width of `text` at `size` pixels.
template <typename Measure>
Layout LayoutPanel(const Rect& half, std::string_view hint, Measure&& width) {
    Layout l;
    float prompt = half.Height * 0.055F;
    const auto line = [&](float size) {
        const float radius = size * 0.58F, gap = size * 0.32F;
        return width(kPress, size) + gap + radius * 2.0F + gap + width(kToJoin, size);
    };
    const float whole = line(prompt);
    if (whole > half.Width * kPromptMaxWidth && whole > 0.0F) prompt *= half.Width * kPromptMaxWidth / whole;
    l.PromptSize = prompt;
    l.LabelSize = prompt * 0.62F;
    l.GlyphRadius = prompt * 0.58F;
    const float gap = prompt * 0.32F;
    const float lineWidth = line(prompt);
    const float centreX = half.X + half.Width * 0.5F, centreY = half.Y + half.Height * 0.5F;
    l.PromptY = centreY - prompt * 0.5F;
    l.PressX = centreX - lineWidth * 0.5F;
    l.GlyphX = l.PressX + width(kPress, prompt) + gap + l.GlyphRadius;
    l.GlyphY = centreY;
    l.JoinX = l.GlyphX + l.GlyphRadius + gap;
    l.LabelX = centreX - width(kLabel, l.LabelSize) * 0.5F;
    l.LabelY = l.PromptY - l.LabelSize * 2.4F;
    float hintSize = prompt * 0.48F;
    const float hintWidth = width(hint, hintSize);
    if (hintWidth > half.Width * kHintMaxWidth && hintWidth > 0.0F)
        hintSize *= half.Width * kHintMaxWidth / hintWidth;
    l.HintSize = hintSize;
    l.HintX = centreX - width(hint, hintSize) * 0.5F;
    l.HintY = l.PromptY + prompt * 2.0F;
    return l;
}

// The booting line: "Joining", then one to three dots in turn.
inline std::string_view JoiningText(double now) noexcept {
    static constexpr std::string_view kText = "Joining...";
    const auto dots = static_cast<std::size_t>(std::fmod(std::max(now, 0.0) * 2.5, 3.0)) + 1U;
    return kText.substr(0, kText.size() - 3U + dots);
}

} // namespace Oot3dNativeGame::SplitScreenJoin
