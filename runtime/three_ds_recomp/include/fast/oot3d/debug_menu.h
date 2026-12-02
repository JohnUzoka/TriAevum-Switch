#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace Fast::Oot3d {

// Debug menu on the console (like Ship of Harkinian's): both stick buttons
// (L3+R3, unused by OoT3D) open and close a window with the application
// settings tabs (Dev Tools warp, savestates, ...). While it is open the game
// gets no input and the controller drives ImGui.
class DebugMenuCombo {
  public:
    // One sample of "both stick buttons held"; true once per press.
    bool Update(bool held) noexcept {
        const bool pressed = held && !mHeld;
        mHeld = held;
        return pressed;
    }

  private:
    bool mHeld = false;
};

inline std::atomic<bool>& DebugMenuOpenFlag() noexcept {
    static std::atomic<bool> open{false};
    return open;
}

inline bool DebugMenuOpen() noexcept {
    return DebugMenuOpenFlag().load(std::memory_order_relaxed);
}

inline void ToggleDebugMenu() noexcept {
    auto& open = DebugMenuOpenFlag();
    bool current = open.load(std::memory_order_relaxed);
    while (!open.compare_exchange_weak(current, !current, std::memory_order_relaxed)) {
    }
}

// The line at the top of the menu (the build's version), set once by the
// game at start; the menu shows nothing there while it is null.
inline std::atomic<const char*>& DebugMenuTitleText() noexcept {
    static std::atomic<const char*> text{nullptr};
    return text;
}

// "Exit game" in the menu, and the updater's "Close game": the game thread
// sees the request at its next frame and closes the window the way HOME >
// Close does; main then ends the application (oot3d_native_game.cpp).
inline std::atomic<bool>& ExitGameRequestedFlag() noexcept {
    static std::atomic<bool> requested{false};
    return requested;
}

inline void RequestExitGame() noexcept {
    ExitGameRequestedFlag().store(true, std::memory_order_release);
}

inline bool ExitGameRequested() noexcept {
    return ExitGameRequestedFlag().load(std::memory_order_acquire);
}

// The controller that drives the menu instead of SDL's first pad: in split
// screen the player who opened it with their menu chord (a sideways
// Joy-Con's stick click + its + or −, a controller's L3 + R3) controls it
// with that controller, read from its npad by the game thread, which
// publishes it every frame while the menu is open. Buttons are
// SDL_GameControllerButton bits with the triggers at bits 30 (left) and
// 31 (right); axes SDL's (left X, left Y, right X, right Y; Y down).
class DebugMenuPadFeed {
  public:
    void Publish(std::uint32_t buttons, std::array<std::int16_t, 4> axes) noexcept {
        std::uint64_t packed = 0U;
        for (std::size_t index = 0U; index < axes.size(); ++index)
            packed |= std::uint64_t{static_cast<std::uint16_t>(axes[index])} << (16U * index);
        mButtons.store(buttons, std::memory_order_relaxed);
        mAxes.store(packed, std::memory_order_relaxed);
        mActive.store(true, std::memory_order_release);
    }
    void Clear() noexcept { mActive.store(false, std::memory_order_release); }
    // False: SDL's first pad drives the menu.
    bool Read(std::uint32_t* buttons, std::array<std::int16_t, 4>* axes) const noexcept {
        if (!mActive.load(std::memory_order_acquire)) return false;
        *buttons = mButtons.load(std::memory_order_relaxed);
        const std::uint64_t packed = mAxes.load(std::memory_order_relaxed);
        for (std::size_t index = 0U; index < axes->size(); ++index)
            (*axes)[index] = static_cast<std::int16_t>(static_cast<std::uint16_t>(packed >> (16U * index)));
        return true;
    }

  private:
    std::atomic<bool> mActive{false};
    std::atomic<std::uint32_t> mButtons{0U};
    std::atomic<std::uint64_t> mAxes{0U};
};

inline DebugMenuPadFeed& DebugMenuPad() noexcept {
    static DebugMenuPadFeed feed;
    return feed;
}

// Split screen with player 2's game running: Exit game warns that both
// players' unsaved progress is lost.
inline std::atomic<bool>& DebugMenuTwoPlayersFlag() noexcept {
    static std::atomic<bool> twoPlayers{false};
    return twoPlayers;
}

// Split screen: player 2's menu chord opened the menu (SplitScreenJoin::
// MenuOwner), so panels with a setting per player show player 2's.
inline std::atomic<bool>& DebugMenuPlayerTwoFlag() noexcept {
    static std::atomic<bool> playerTwo{false};
    return playerTwo;
}

} // namespace Fast::Oot3d
