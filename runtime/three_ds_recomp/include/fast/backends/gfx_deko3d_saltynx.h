#pragma once
// SaltyNX's NX-FPS block: the frame rate the console's overlays show.
//
// Status Monitor (and its forks, as Ultrahand's) does not measure anything:
// it reads a block in a shared page that SaltyNX hosts, written for retail
// games by SaltyNX's NX-FPS core, which hooks their present call
// (eglSwapBuffers / NVN present). SaltyNX never injects into a homebrew NRO
// (its attach fails for homebrew title ids), and our present is
// dkQueuePresentImage - no hook point - so the overlay shows nothing over
// this game. The fix, as other homebrew ports do (FH2-recompiled,
// Ounce2NX, SwitchWakerHD's console test): map SaltyNX's shared page through
// its own port, create the block there, and write it at every present; with
// no SaltyNX installed the port does not exist and none of this runs.
//
// The block (packed, magic 0x465053, 174 bytes) is Status Monitor's
// NxFpsSharedBlock (masagrator/Status-Monitor-Overlay source/Utils.hpp,
// static_assert 174). Only the fields the frame code writes are written.
// The overlay's two handshakes are short and per-frame: it clears
// PluginActive and waits ~100 ms to see it set again, and it asks for
// resolutions by writing 0xFFFF into RenderCalls[0].Calls; the average it
// shows comes from the Ticks ring (a zero ring renders as "inf", so the
// ring is seeded when a rate is already known).
//
// The pure parts (layout, block search, per-present math) are header-only
// and host-tested (oot3d_deko3d_backend_tests); the port/session/shared-
// memory half is Switch-only (gfx_deko3d_saltynx.cpp).

#include <cstdint>
#include <cstddef>
#include <cstring>

namespace Fast::Deko3d {

inline constexpr uint32_t kNxFpsMagic = 0x465053u;    // "SPF\0"
inline constexpr uint32_t kNxFpsAsk = 0xFFFFu;        // the overlay's resolution request
inline constexpr uint32_t kNxFpsTickRing = 10u;
inline constexpr size_t kNxFpsPageBytes = 0x1000u;    // SaltyNX maps one page
// SaltyNX 2.1.3's page: the first word is the service's own, and its block
// is 310 bytes; reserving room for a 2.x-era block keeps the service's
// offset counter from handing us space another client expects.
inline constexpr uint32_t kNxFpsReserveBytes = 314u;

struct NxFpsResolution {
    uint16_t Width, Height, Calls; // Calls 0: a free entry; 0xFFFF: the request
};

// Status Monitor's struct NxFpsSharedBlock.
struct NxFpsBlock {
    uint32_t Magic;
    uint8_t Fps;                    // presents in the last whole second
    float FpsAvg;                   // moving average, presents per second
    bool PluginActive;              // set at every present; cleared by the overlay
    uint8_t FpsLocked, FpsMode, ZeroSync, PatchApplied;
    uint8_t Api;                    // 1 = NVN (deko3d works at that level)
    uint32_t Ticks[kNxFpsTickRing]; // ticks between presents, a ring
    uint8_t Buffers, SetBuffers, ActiveBuffers, SetActiveBuffers, DisplaySync;
    NxFpsResolution RenderCalls[8];
    NxFpsResolution ViewportCalls[8];
    bool ForceOriginalRefreshRate, DontForce60InDocked, ForceSuspend;
    uint8_t CurrentRefreshRate;
    float ReadSpeedPerSecond;
    uint8_t FpsLockedDocked;
    uint64_t FrameNumber;
    int8_t ExpectedSetBuffers;
} __attribute__((packed));
static_assert(sizeof(NxFpsBlock) == 174u);

// The per-present state, pure (host-testable). The block itself lives in
// the shared page; this keeps the rates measured even while no block exists,
// so a block found late (the overlay opened later) is seeded at once.
class SaltynxFps {
  public:
    // The first NX-FPS block in a page, at a multiple of 4 (the overlay
    // scans the same way), or nullptr.
    [[nodiscard]] static const uint8_t* FindBlock(const uint8_t* page, size_t bytes) {
        if (page == nullptr) return nullptr;
        for (size_t off = 0U; off + sizeof(NxFpsBlock) <= bytes; off += 4U) {
            uint32_t word = 0U;
            std::memcpy(&word, page + off, sizeof(word));
            if (word == kNxFpsMagic) {
                return page + off;
            }
        }
        return nullptr;
    }

    // Take over a block (a fresh one this side just stamped, or an earlier
    // run's magic being reused: the service's reservations are never given
    // back for homebrew) and seed what the overlay needs at once.
    void Attach(uint8_t* block, uint64_t tick, uint64_t hz) {
        mBlock = block;
        auto& b = *reinterpret_cast<NxFpsBlock*>(mBlock);
        b.PluginActive = true;
        b.Api = 1u;
        b.Fps = mLastFps;
        b.FpsAvg = mAvg > 0.0 ? static_cast<float>(static_cast<double>(hz) / mAvg) : 0.0F;
        b.FrameNumber = mFrame;
        if (mLastFps != 0U) {
            const uint32_t gap = static_cast<uint32_t>(hz / mLastFps);
            for (uint32_t i = 0U; i < kNxFpsTickRing; ++i) {
                b.Ticks[i] = gap;
            }
        }
        if (mLastWidth != 0U && mLastHeight != 0U) {
            const uint16_t calls = mLastFps != 0U ? mLastFps : 1U;
            b.RenderCalls[0] = {static_cast<uint16_t>(mLastWidth), static_cast<uint16_t>(mLastHeight), calls};
            b.ViewportCalls[0] = b.RenderCalls[0];
        }
    }

    [[nodiscard]] bool Attached() const noexcept { return mBlock != nullptr; }

    // The page is shared by several clients: a good pointer can go bad.
    // The magic check is four bytes, done at every present.
    [[nodiscard]] bool BlockValid() const noexcept {
        if (mBlock == nullptr) return false;
        uint32_t word = 0U;
        std::memcpy(&word, mBlock, sizeof(word));
        return word == kNxFpsMagic;
    }

    void Detach() noexcept { mBlock = nullptr; }

    // One presented frame. `tick` is a counter running at `hz`. The rate is
    // measured whether or not a block exists, so a block found late (the
    // overlay opened after the game) is seeded with what was already
    // measured instead of showing nothing until the next second.
    void Present(uint32_t width, uint32_t height, uint64_t tick, uint64_t hz) {
        ++mFrame;
        if (mLastTick != 0U && tick > mLastTick) {
            const uint64_t delta = tick - mLastTick;
            mRing[mSlot] = delta > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<uint32_t>(delta);
            mSlot = (mSlot + 1U) % kNxFpsTickRing;
            mAvg = mAvg > 0.0 ? 0.9 * mAvg + 0.1 * static_cast<double>(delta) : static_cast<double>(delta);
        }
        mLastTick = tick;
        if (mWindowStart == 0U) mWindowStart = tick;
        ++mCount;
        if (tick - mWindowStart >= hz) {
            // This present closes a one-second window and opens the next;
            // after a pause of two seconds or more the next starts here.
            const uint32_t done = mCount - 1U;
            mLastFps = static_cast<uint8_t>(done > 255U ? 255U : done);
            mWindowStart = tick - mWindowStart >= 2U * hz ? tick : mWindowStart + hz;
            mCount = 1U;
        }
        mLastWidth = width;
        mLastHeight = height;
        if (!BlockValid()) return;
        auto& b = *reinterpret_cast<NxFpsBlock*>(mBlock);
        b.FrameNumber = mFrame;
        for (uint32_t i = 0U; i < kNxFpsTickRing; ++i) {
            b.Ticks[i] = mRing[i];
        }
        b.FpsAvg = mAvg > 0.0 ? static_cast<float>(static_cast<double>(hz) / mAvg) : 0.0F;
        b.Fps = mLastFps;
        b.PluginActive = true; // the overlay's liveness handshake
        b.Api = 1u;
        if (b.RenderCalls[0].Calls == kNxFpsAsk) {
            mResOn = true;
            for (uint32_t i = 0U; i < 8U; ++i) {
                b.RenderCalls[i] = {0U, 0U, 0U};
                b.ViewportCalls[i] = {0U, 0U, 0U};
            }
        }
        if (mResOn && width != 0U && height != 0U) {
            const uint16_t calls = mLastFps != 0U ? mLastFps : 1U; // 0xFFFF is the request
            b.RenderCalls[0] = {static_cast<uint16_t>(width), static_cast<uint16_t>(height), calls};
            b.ViewportCalls[0] = b.RenderCalls[0];
        }
    }

    [[nodiscard]] uint64_t Presented() const noexcept { return mFrame; }

  private:
    uint8_t* mBlock = nullptr;
    uint64_t mLastTick = 0U, mWindowStart = 0U;
    double mAvg = 0.0;
    uint64_t mFrame = 0U;
    uint32_t mCount = 0U, mSlot = 0U;
    uint32_t mRing[kNxFpsTickRing] = {};
    bool mResOn = false;
    uint8_t mLastFps = 0U;
    uint32_t mLastWidth = 0U, mLastHeight = 0U;
};

// The Switch half: SaltyNX's port, its shared page, the block. Declared
// here (plain state) so the device holds it; only ever called on the render
// thread, from Device::Create and every presented frame.
class SaltynxLink {
  public:
    // One attempt now (the port may not exist at all, or may not be up
    // yet); logs what it found, once per kind.
    void Start();
    // One presented frame: update the block, and if none exists yet, retry
    // the port at most once a second.
    void NotePresent(uint32_t width, uint32_t height);
    void Shutdown() noexcept;
    [[nodiscard]] SaltynxFps& Fps() noexcept { return mFps; }

  private:
    bool TryAttach(uint64_t tick, uint64_t hz);

    SaltynxFps mFps;
    uint8_t* mPage = nullptr;
    bool mMapped = false;
    bool mPortMissingLogged = false;
    uint64_t mNextTry = 0U;
    // SaltyNX's sysmodule is up before any game starts: if the port has
    // not answered within the first minute of play it is not installed,
    // and the attempts stop (one log line).
    static constexpr uint32_t kTryCap = 60U;
    uint32_t mTries = 0U;
};

} // namespace Fast::Deko3d
