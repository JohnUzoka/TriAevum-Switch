#pragma once

// Split screen drop-in (SWITCH_PORT.md "Split screen: drop-in join"). Player
// 1 plays in full screen and nothing of split screen runs. When another
// controller is connected (Offer) and player 1 is in gameplay, a small toast
// at the top of the screen says "Player 2: press (A) to join"; it fades after
// a few seconds and comes back when that controller presses a button or
// connects again. A on that controller splits the screen live (LayoutDip:
// a short dip to black, player 1's targets rebuilt for the left half) and
// boots instance 2 (oot3d_splitscreen_probe.h) behind a dark panel over the
// right half, which fades out onto player 2's title. Holding − for 2 s (a
// lone right Joy-Con: +), L3+R3 > Game > Split screen > Player 2 leaves,
// turning drop-in off, or player 2's controller gone for
// kDisconnectLeaveSeconds covers the half again, closes instance 2 and the
// in-process link, and the screen goes back to full. This header is the part
// tested on the host: the phases, the offer, the dip, the toast's and the
// panel's layout. The session (oot3d_native_a32_window_split_view.cpp) reads
// the controllers, boots and closes the instance and draws.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string_view>

namespace Oot3dNativeGame::SplitScreenJoin {

enum class Phase : std::uint8_t {
    Waiting,    // full screen; player 2's game is not running
    Booting,    // A pressed: the halves, instance 2 booting behind the opaque panel
    Revealing,  // its title is shown: the panel fades out
    Playing,    // player 2 plays
    Covering,   // leaving: the panel fades in over player 2's game
    Closing,    // instance 2 and the link are closing behind the panel
};

// Why player 2 left (the log's and the panel's words).
enum class LeaveReason : std::uint8_t { None, Hold, Menu, Disconnected, Off, Stopped };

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
// Player 2's controller gone (battery, out of range, turned off): their
// game goes on with nothing held and a "Controller disconnected" notice
// counts down over their half; back within this, they play on, else they
// leave and the screen is whole again.
inline constexpr double kDisconnectLeaveSeconds = 10.0;
// While its half is covered (Booting), one present of player 2's game makes
// at most this many new textures, and none after this long since its first
// (GfxRenderingAPI::SetNativePicaNewTextureCap): its title's first frame
// made 28-50 at once on the render thread, one 101-106 ms frame of player
// 1's (split-int.1). The rest wait for the next presents, behind the panel.
inline constexpr uint32_t kCoveredNewTexturesPerPresent = 8U;
inline constexpr uint64_t kCoveredNewTextureNanoseconds = 4'000'000U;

// When player 2's game is worth revealing (the session's Input::Shown).
class RevealGate {
  public:
    void Reset() noexcept { mFirstFrame = mScene = -1.0; }
    // `frameShown`: a frame of this join is on screen; `inScene`: its game
    // has loaded a scene; `texturesSettled`: its last present made every
    // texture it drew (none left over for later presents by the cap). The
    // reveal after the scene waits for that too; the one without a scene
    // does not.
    [[nodiscard]] bool Ready(double now, bool frameShown, bool inScene, bool texturesSettled) noexcept {
        if (frameShown && mFirstFrame < 0.0) mFirstFrame = now;
        if (inScene && mScene < 0.0) mScene = now;
        if (mFirstFrame < 0.0) return false;
        return (mScene >= 0.0 && now - mScene >= kSceneSettleSeconds && texturesSettled) ||
               now - mFirstFrame >= kRevealAnywaySeconds;
    }

  private:
    double mFirstFrame = -1.0, mScene = -1.0;
};

// One host frame of player 2's seat.
struct Input {
    double Now = 0.0;  // seconds, monotonic
    // A controller is offered to player 2 (Offer) and the settings menu is
    // closed: its A joins.
    bool Ready = true;
    bool JoinHeld = false;      // A on the offered controller
    bool LeaveHeld = false;     // −, or + on a lone right Joy-Con, of player 2's controller
    bool MenuLeave = false;     // L3+R3 > Game > Split screen > Player 2 leaves
    bool Off = false;           // drop-in was turned off: player 2 leaves
    bool Disconnected = false;  // player 2's controller is not connected
    bool Shown = false;         // instance 2's game is on screen (RevealGate)
    bool Stopped = false;       // instance 2's thread is over (it failed to boot)
    bool Released = false;      // the closing is done: instance, player 2 and link gone
};

enum class Action : std::uint8_t { None, Boot, Close };

class Machine {
  public:
    // One step per host frame; the action the session takes now.
    Action Step(const Input& in) {
        switch (mPhase) {
        case Phase::Waiting:
            // A fresh press only: held through the offer, a leave or player
            // 1's last A (the offered controller was theirs a moment ago)
            // does not join.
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
            mGoneSince = -1.0;
            mReason = LeaveReason::None;
            Enter(Phase::Booting, in.Now);
            return Action::Boot;
        case Phase::Booting:
            if (in.Stopped || in.MenuLeave || in.Off) {
                mReason = in.Stopped ? LeaveReason::Stopped : in.MenuLeave ? LeaveReason::Menu : LeaveReason::Off;
                return Close(in.Now);
            }
            if (Gone(in)) {
                mReason = LeaveReason::Disconnected;
                return Close(in.Now);
            }
            if (in.Shown) Enter(Phase::Revealing, in.Now);
            return Action::None;
        case Phase::Revealing:
        case Phase::Playing:
            if (in.Stopped) {
                mReason = LeaveReason::Stopped;
                return Close(in.Now);
            }
            if (in.MenuLeave || in.Off) {
                Leave(in.MenuLeave ? LeaveReason::Menu : LeaveReason::Off, in.Now);
                return Action::None;
            }
            if (Gone(in)) {
                Leave(LeaveReason::Disconnected, in.Now);
                return Action::None;
            }
            if (mPhase == Phase::Revealing && in.Now - mSince >= kRevealSeconds) Enter(Phase::Playing, in.Now);
            if (mPhase != Phase::Playing) return Action::None;
            if (!in.LeaveHeld) {
                mLeaveSince = -1.0;
                return Action::None;
            }
            if (mLeaveSince < 0.0) mLeaveSince = in.Now;
            if (in.Now - mLeaveSince >= kLeaveHoldSeconds) Leave(LeaveReason::Hold, in.Now);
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
    // The screen is split: from the join until the closing is done.
    [[nodiscard]] bool Halves() const noexcept { return mPhase != Phase::Waiting; }
    // Joins so far (the first is 1).
    [[nodiscard]] std::uint32_t Joins() const noexcept { return mJoins; }
    // Why the last join ended (None while it lasts).
    [[nodiscard]] LeaveReason Reason() const noexcept { return mReason; }
    // How long player 2's controller has been gone (0 while connected).
    [[nodiscard]] double DisconnectedFor(double now) const noexcept {
        return mGoneSince < 0.0 ? 0.0 : std::max(0.0, now - mGoneSince);
    }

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
    void Leave(LeaveReason reason, double now) noexcept {
        mReason = reason;
        Enter(Phase::Covering, now);
    }
    // Player 2's controller gone for kDisconnectLeaveSeconds.
    bool Gone(const Input& in) noexcept {
        if (!in.Disconnected) {
            mGoneSince = -1.0;
            return false;
        }
        if (mGoneSince < 0.0) mGoneSince = in.Now;
        return in.Now - mGoneSince >= kDisconnectLeaveSeconds;
    }

    Phase mPhase = Phase::Waiting;
    double mSince = 0.0;
    double mLeaveSince = -1.0;
    double mGoneSince = -1.0;
    bool mArmed = false;
    LeaveReason mReason = LeaveReason::None;
    std::uint32_t mJoins = 0U;
};

// The console's controllers in one host frame (the session's Switch side
// reads them; bit n is controller n + 1, libnx's No1..No8).
struct Pads {
    // The console's own controls (a Lite's, or Joy-Cons on the console).
    bool Handheld = false;
    std::uint8_t Connected = 0U;
    // Any button held, of the controllers the offer watches (Offer::Watched).
    std::uint8_t Pressed = 0U;
};

inline constexpr std::uint8_t PadBit(std::uint32_t number) noexcept {
    return number >= 1U && number <= 8U ? static_cast<std::uint8_t>(1U << (number - 1U)) : 0U;
}

// The toast's opacity: in, kToastHoldSeconds, out.
inline constexpr double kToastInSeconds = 0.25;
inline constexpr double kToastHoldSeconds = 5.0;
inline constexpr double kToastOutSeconds = 0.6;

class Toast {
  public:
    // Shown (again) from `now`; one already showing stays and its hold
    // starts over.
    void Show(double now) noexcept {
        const double shown = now - mShownAt;
        mShownAt = shown >= 0.0 && shown < kToastInSeconds + kToastHoldSeconds + kToastOutSeconds
                       ? now - std::min(shown, kToastInSeconds)
                       : now;
    }
    void Hide() noexcept { mShownAt = -kNever; }
    [[nodiscard]] float Alpha(double now) const noexcept {
        const double t = now - mShownAt;
        if (t < 0.0) return 0.0F;
        if (t < kToastInSeconds) return static_cast<float>(t / kToastInSeconds);
        if (t < kToastInSeconds + kToastHoldSeconds) return 1.0F;
        return static_cast<float>(std::clamp(1.0 - (t - kToastInSeconds - kToastHoldSeconds) / kToastOutSeconds,
                                             0.0, 1.0));
    }

  private:
    static constexpr double kNever = std::numeric_limits<double>::max() / 4.0;
    double mShownAt = -kNever;
};

// Which controller is offered to player 2 (game thread, one Step per host
// frame while nobody plays).
// - Player 1's controllers are never offered: the console's own controls,
//   and controller 1 when there are none (docked, tabletop) or when it was
//   used before player 1 reached gameplay (the title and file select are
//   player 1's: whoever started the game with it). SDL's pad 0, player 1's,
//   is controller 1 and the handheld together.
// - Otherwise the first connected controller, from controller 1 up, is
//   offered once player 1 is in gameplay. While controller 1 is offered (or
//   player 2's), player 1 reads the console's own controls alone
//   (PlayerOneHandheldOnly), so its buttons never move player 1.
// - pad=N (test word) pins the offer to controller N. pad=1 is the test mode
//   for sys-autopilot's virtual controller (controller 1 on the Lite): it is
//   player 1's until player 1 is in gameplay, then offered.
class Offer {
  public:
    explicit Offer(std::uint32_t pinned = 0U) noexcept : mPinned(pinned) {}

    // The controllers whose buttons the session reads this frame: the
    // offered one (its A, a press shows the toast again) and controller 1
    // while it may still become player 1's.
    [[nodiscard]] std::uint8_t Watched(bool inGameplay) const noexcept {
        std::uint8_t watched = PadBit(mOffered);
        if (mPinned == 0U && !inGameplay && !mOneClaimed) watched |= PadBit(1U);
        return watched;
    }

    // The offered controller (1-8), 0 for none.
    std::uint32_t Step(double now, const Pads& pads, bool inGameplay) noexcept {
        if (!(pads.Connected & PadBit(1U))) mOneClaimed = false;
        else if (mPinned == 0U && !inGameplay && (pads.Pressed & PadBit(1U))) mOneClaimed = true;
        std::uint32_t offered = 0U;
        if (inGameplay) {
            if (mPinned != 0U) {
                offered = (pads.Connected & PadBit(mPinned)) ? mPinned : 0U;
            } else {
                for (std::uint32_t number = 1U; number <= 8U && offered == 0U; ++number) {
                    if (!(pads.Connected & PadBit(number))) continue;
                    if (number == 1U && (!pads.Handheld || mOneClaimed)) continue;
                    offered = number;
                }
            }
        }
        if (offered != mOffered) {
            mOffered = offered;
            if (offered != 0U) mToast.Show(now);
            else mToast.Hide();
        } else if (offered != 0U && (pads.Pressed & PadBit(offered)) && mToast.Alpha(now) <= 0.0F) {
            // A press on a faded toast: shown again (its A joins anyway).
            mToast.Show(now);
        }
        return mOffered;
    }
    [[nodiscard]] std::uint32_t Offered() const noexcept { return mOffered; }
    // Nothing offered (drop-in off, a join made); the next offer shows the
    // toast again.
    void Clear() noexcept {
        mOffered = 0U;
        mToast.Hide();
    }
    [[nodiscard]] float ToastAlpha(double now) const noexcept { return mOffered != 0U ? mToast.Alpha(now) : 0.0F; }

  private:
    std::uint32_t mPinned = 0U;
    std::uint32_t mOffered = 0U;
    bool mOneClaimed = false;
    Toast mToast;
};

// Player 1 reads the console's own controls alone (not SDL's pad 0, which
// merges controller 1 in) while controller 1 is offered to, or played by,
// player 2 on a console with its own controls.
[[nodiscard]] inline bool PlayerOneHandheldOnly(std::uint32_t playerTwoController, bool handheld) noexcept {
    return playerTwoController == 1U && handheld;
}

// Player 2's controller once they have left, until its buttons are all up:
// kept from player 1 like player 2's. The − that left is still held then,
// and before the offer comes back (the next frame, or only in gameplay)
// player 1 would read controller 1's − as its own: the save screen.
class LeftPad {
  public:
    void Left(std::uint32_t number) noexcept { mNumber = number; }
    // While nobody plays, each frame: released once nothing on it is held
    // (pads.Pressed, a gone controller none).
    std::uint32_t Step(const Pads& pads) noexcept {
        if (!(pads.Pressed & PadBit(mNumber))) mNumber = 0U;
        return mNumber;
    }
    [[nodiscard]] std::uint32_t Number() const noexcept { return mNumber; }
    void Clear() noexcept { mNumber = 0U; }

  private:
    std::uint32_t mNumber = 0U;
};

// The live switch between full screen and the halves: a short dip to black,
// the layout changed at its darkest (the renderer rebuilds player 1's
// targets and HUD canvas for the new shape there; the frame or two in
// between are under the black), then back.
inline constexpr double kDipOutSeconds = 0.12;
inline constexpr double kDipHoldSeconds = 0.07;
inline constexpr double kDipInSeconds = 0.2;

class LayoutDip {
  public:
    explicit LayoutDip(bool halves = false) noexcept : mHalves(halves) {}
    // One step per host frame with the layout wanted; the layout to show now.
    bool Step(double now, bool wanted) noexcept {
        if (mState == State::Idle && wanted != mHalves) {
            mState = State::Out;
            mSince = now;
        } else if (mState == State::In && wanted != mHalves) {
            // Wanted back before the dip ended: darken again from here.
            const float alpha = Alpha(now);
            mState = State::Out;
            mSince = now - static_cast<double>(alpha) * kDipOutSeconds;
        } else if (mState == State::Out && wanted == mHalves) {
            // Wanted back before the change: lighten again from here.
            const float alpha = Alpha(now);
            mState = State::In;
            mSince = now - kDipHoldSeconds - (1.0 - static_cast<double>(alpha)) * kDipInSeconds;
        }
        if (mState == State::Out && now - mSince >= kDipOutSeconds) {
            mHalves = wanted;
            ++mChanges;
            mState = State::In;
            mSince = now;
        }
        if (mState == State::In && now - mSince >= kDipHoldSeconds + kDipInSeconds) mState = State::Idle;
        return mHalves;
    }
    [[nodiscard]] bool Halves() const noexcept { return mHalves; }
    // How black the window is (0: no dip).
    [[nodiscard]] float Alpha(double now) const noexcept {
        const double t = now - mSince;
        switch (mState) {
        case State::Out:
            return static_cast<float>(std::clamp(t / kDipOutSeconds, 0.0, 1.0));
        case State::In:
            return static_cast<float>(std::clamp(1.0 - (t - kDipHoldSeconds) / kDipInSeconds, 0.0, 1.0));
        case State::Idle:
            break;
        }
        return 0.0F;
    }
    // Layout changes so far.
    [[nodiscard]] std::uint32_t Changes() const noexcept { return mChanges; }

  private:
    enum class State : std::uint8_t { Idle, Out, In };
    State mState = State::Idle;
    bool mHalves = false;
    double mSince = 0.0;
    std::uint32_t mChanges = 0U;
};

// Shared with L3+R3 > Game > Split screen (any thread).
struct Control {
    // This run has drop-in (player 2's own controller, mode=view).
    std::atomic<bool> Active{false};
    // The setting (split=, live): off, nothing is offered and a player 2
    // leaves.
    std::atomic<bool> DropIn{true};
    // p2file= (live): 0 player 2's own files, N a copy of player 1's file N,
    // taken at each join.
    std::atomic<std::uint8_t> PlayerTwoFile{0U};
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

// Where the panel's text goes: a "Player 2" label, the prompt line (sized
// for "Press (A) to join", the toast's words) centred in the half, and a
// hint line below (the controller that joined). Text positions are each
// line's top-left.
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

// The toast: a dark pill at the top of the screen, centred (SariaUI's HUD
// holds all four corners: hearts and magic, the item buttons, rupees, the
// minimap), "Player 2:" in the label colour, then "press (A) to join".
inline constexpr std::string_view kToastLabel = "Player 2:";
inline constexpr std::string_view kToastPress = "press";

struct ToastLayout {
    Rect Box;            // the pill
    float TextSize = 0.0F;
    float TextY = 0.0F;  // the line's top
    float LabelX = 0.0F, PressX = 0.0F, JoinX = 0.0F;
    float GlyphX = 0.0F, GlyphY = 0.0F, GlyphRadius = 0.0F;
};

// At most this much of the window's width.
inline constexpr float kToastMaxWidth = 0.6F;

template <typename Measure>
ToastLayout LayoutToast(const Rect& window, Measure&& width) {
    ToastLayout t;
    float size = window.Height * 0.032F;
    const auto line = [&](float s) {
        const float gap = s * 0.3F, radius = s * 0.62F;
        return width(kToastLabel, s) + gap + width(kToastPress, s) + gap + radius * 2.0F + gap + width(kToJoin, s);
    };
    const float pad = size * 0.9F;
    const float whole = line(size) + pad * 2.0F;
    if (whole > window.Width * kToastMaxWidth && whole > 0.0F) size *= window.Width * kToastMaxWidth / whole;
    const float gap = size * 0.3F, padding = size * 0.9F;
    t.TextSize = size;
    t.GlyphRadius = size * 0.62F;
    t.Box.Width = line(size) + padding * 2.0F;
    t.Box.Height = size * 2.0F;
    t.Box.X = window.X + (window.Width - t.Box.Width) * 0.5F;
    t.Box.Y = window.Y + window.Height * 0.04F;
    const float centreY = t.Box.Y + t.Box.Height * 0.5F;
    t.TextY = centreY - size * 0.55F;
    t.LabelX = t.Box.X + padding;
    t.PressX = t.LabelX + width(kToastLabel, size) + gap;
    t.GlyphX = t.PressX + width(kToastPress, size) + gap + t.GlyphRadius;
    t.GlyphY = centreY;
    t.JoinX = t.GlyphX + t.GlyphRadius + gap;
    return t;
}

// The booting line: "Joining", then one to three dots in turn.
inline std::string_view JoiningText(double now) noexcept {
    static constexpr std::string_view kText = "Joining...";
    const auto dots = static_cast<std::size_t>(std::fmod(std::max(now, 0.0) * 2.5, 3.0)) + 1U;
    return kText.substr(0, kText.size() - 3U + dots);
}

} // namespace Oot3dNativeGame::SplitScreenJoin
