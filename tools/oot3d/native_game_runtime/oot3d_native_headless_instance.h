#pragma once

// A further game instance in the same host process (split screen: SWITCH_PORT.md
// "Split-screen probe"). It owns everything one guest needs and nothing of
// the window session: its guest memory and kernel (NativeA32Process, in the
// second fastmem window, with its own exclusive monitor), the CTR host
// services with their own save folder, the DSP HLE (frames mixed and
// dropped) and its GPU: HeadlessPicaBridge, which completes the GPU's work at
// once without drawing, or a NativeGuestPicaView (oot3d_native_guest_pica_view.h)
// whose frames the session's renderer draws.
//
// RunRefresh is one 3DS display refresh (60 Hz): the guest clock to the
// next vblank (sleeping threads woken on the way), one HID sample, the DSP
// frames that became due, the VBlank interrupt and the guest work it starts.
// One host thread drives an instance; instances share no mutable state
// except the process-wide ones listed in the split-screen audit (the second
// core's kernel lock).

#include "oot3d_native_a32_ctr_host.h"
#include "oot3d_native_a32_ctr_pica_bridge.h"
#include "oot3d_native_a32_dsp_hle.h"
#include "oot3d_native_guest_pica_view.h"
#include "oot3d_native_a32_input.h"
#include "oot3d_native_a32_process.h"
#include "oot3d_native_a32_process_image.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

class NativeA32RomFsOverlay;

// The GPU of an instance that draws nothing. Command lists complete at once:
// the P3D interrupt where the list's IRQ request matches its compare value
// (the frontend's rule, registers 0x010/0x020, auto-stop 0x034); memory
// fills run on the CPU (the host services); display transfers and texture
// copies skip their CPU copy and only raise PPF. Every pending interrupt
// goes out with the TriggerCmdReqQueue that caused it.
class HeadlessPicaBridge final : public NativeA32CtrPicaBridge {
  public:
    bool WriteHardwareRegisters(uint32_t base, std::span<const uint32_t> values,
                                std::span<const uint32_t> masks, std::string* error) override;
    bool SubmitGspCommand(uint32_t control, const std::array<uint32_t, 7>& parameters,
                          std::span<const uint32_t> commandWords,
                          NativeA32CtrPicaSubmissionResult* result, std::string* error) override;
    bool SetFramebuffer(const NativeA32CtrPicaFramebuffer& framebuffer, std::string* error) override;
    bool SetLcdForceBlack(bool forceBlack, std::string* error) override;
    bool TakePendingInterrupts(std::vector<uint8_t>* interrupts, std::string* error) override;

    struct Counters {
        uint64_t CommandLists = 0;
        uint64_t CommandWords = 0;
        uint64_t P3dInterrupts = 0;
        uint64_t Transfers = 0;
        uint64_t Fills = 0;
        uint64_t FramebufferSets = 0;
    };
    [[nodiscard]] const Counters& Stats() const noexcept { return mCounters; }

  private:
    // The registers the list walk keeps (initial values as the frontend's reset).
    uint32_t mIrqRequest = 0U;
    uint32_t mIrqCompare = 0x12345678U;
    uint32_t mIrqAutoStop = 1U;
    std::vector<uint8_t> mPending;
    Counters mCounters;
};

struct NativeHeadlessInstanceConfig {
    NativeA32ProcessImageManifest Manifest;
    // Its own: two instances on one save folder would overwrite each other.
    std::filesystem::path SaveDataDirectory;
    std::shared_ptr<const NativeA32RomFsOverlay> RomFsOverlay;
    uint8_t SystemLanguage = 1;
    uint32_t WholeAotBlockBudget = 1'000'000U;
    // config/kernel_svc, as the game's session (oot3d_native_kernel_options.h).
    bool FastSvc = false;
    // Draw through this view (owned by the caller, outliving the instance)
    // instead of HeadlessPicaBridge.
    NativeGuestPicaView* PicaView = nullptr;
    // With a view: the composition domain each command list is submitted in
    // and the provider of its spans (split screen: player 2's tracker, as
    // player 1's on the session's host). None by default.
    const Oot3dPicaCompositionDomain* PicaCompositionDomain = nullptr;
    Oot3dPicaCommandListCompositionProvider* PicaCompositionProvider = nullptr;
    // Its game's block-entry hook (split screen: the widening projection
    // hook with this instance's own state), called on the instance's thread
    // at `Pcs` (whole-AOT hook gates) with `User`. None by default.
    struct BlockEntryHook {
        oot3d::recomp::a32::BlockEntryCallback Callback = nullptr;
        void* User = nullptr;
        std::vector<uint32_t> Pcs;
    } BlockEntry;
    // Its product block hook (split screen: the TopScreen source port with
    // this instance's own dispatcher), as NativeA32Process::SetNativeBlockCallback.
    struct NativeBlockHook {
        oot3d::recomp::a32::NativeBlockCallback Callback = nullptr;
        void* User = nullptr;
    } NativeBlock;
    // After the image is mounted and the view attached, before the guest
    // runs (split screen: the TopScreen layout patch). False stops Start.
    std::function<bool(NativeA32Process& process, std::string* error)> Mounted;
};

// What the instance's game is doing, read from its guest memory
// (oot3d_native_area.h, oot3d_native_a32_window_guest_pcs.h).
struct NativeHeadlessGuestView {
    uint32_t GameMode = 0U;        // 0 = gameplay
    uint32_t GameState = 0U;       // the current GameState (0 between states)
    uint8_t GameStateType = 0U;    // 3 = PlayState
    int16_t Scene = -1;            // PlayState only
    int8_t Room = -1;
    bool Valid = false;            // every read succeeded
};

// Any game's (the session's player 1 too); its thread or with it stopped.
NativeHeadlessGuestView ReadNativeGuestView(NativeA32Memory& memory);
// In gameplay: the gameplay mode in a scene's PlayState.
constexpr bool InNativeGameplay(const NativeHeadlessGuestView& view) noexcept {
    return view.Valid && view.GameMode == 0U && view.GameStateType == 3U && view.Scene >= 0;
}
// A scene change in gameplay: its frames between the two scenes (no state
// between two states, or the new PlayState before its scene is set; the
// mode stays gameplay's). Neither in gameplay nor out of it.
constexpr bool BetweenNativeScenes(const NativeHeadlessGuestView& view) noexcept {
    return view.Valid && view.GameMode == 0U && (view.GameState == 0U || (view.GameStateType == 3U && view.Scene < 0));
}
// In gameplay, from `before` (the last answer): a scene change's frames and
// an unreadable view keep it. Split screen's drop-in (player 1's controller
// chosen by use before gameplay, the others offered in it): a door is not
// the title.
constexpr bool StaysInNativeGameplay(bool before, const NativeHeadlessGuestView& view) noexcept {
    return !view.Valid || BetweenNativeScenes(view) ? before : InNativeGameplay(view);
}

// Where one RunRefresh spent its host time (milliseconds).
struct NativeHeadlessRefreshPhases {
    double ClockMs = 0.0;   // guest clock to the vblank, sleeping threads woken on the way
    double HidMs = 0.0;     // HID sample and the guest work it signals
    double DspMs = 0.0;     // DSP frames: mix plus the guest runs they signal
    double DspMixMs = 0.0;  // of which the HLE mix
    double VBlankMs = 0.0;  // VBlank and the guest work it starts
    double RomFsMs = 0.0;   // RomFS reads inside all of the above
    uint32_t DspFrames = 0U;
};

class NativeHeadlessInstance {
  public:
    explicit NativeHeadlessInstance(NativeHeadlessInstanceConfig config);
    NativeHeadlessInstance(const NativeHeadlessInstance&) = delete;
    NativeHeadlessInstance& operator=(const NativeHeadlessInstance&) = delete;

    // Maps the image and runs the guest to its first wait.
    bool Start(std::string* error);
    // One 60 Hz display refresh with this HID state. False: the guest faulted
    // or a service failed (the error names it; the instance stays stopped).
    bool RunRefresh(const NativeA32HidState& input, std::string* error);

    [[nodiscard]] NativeHeadlessGuestView ReadGuestView();
    [[nodiscard]] NativeA32ProcessRunKind LastRunKind() const noexcept { return mLastRun.Kind; }
    [[nodiscard]] uint64_t Refreshes() const noexcept { return mRefreshes; }
    [[nodiscard]] uint64_t DspFrames() const noexcept { return mDspFrames; }
    // HeadlessPicaBridge's counters (all zero when drawing through a view).
    [[nodiscard]] const HeadlessPicaBridge& Pica() const noexcept { return mPica; }
    [[nodiscard]] const NativeHeadlessRefreshPhases& LastPhases() const noexcept { return mLastPhases; }
    [[nodiscard]] NativeA32CtrRuntimeProfile HostProfile() const noexcept {
        return mHostServices.RuntimeProfile();
    }
    [[nodiscard]] NativeA32CtrHidRuntimeProfile HidProfile() const noexcept {
        return mHostServices.HidRuntimeProfile();
    }
    [[nodiscard]] bool GyroscopeEnabled() const { return mHostServices.HidGyroscopeEnabled(); }
    // Its save writer (the probe logs its jobs per window).
    [[nodiscard]] CtrSaveWriter::Stats SaveWrites() const { return mHostServices.SaveWriterStats(); }
    [[nodiscard]] NativeA32Process& Process() noexcept { return mProcess; }

  private:
    // Runs the guest to its next wait and, with a view, drains the GPU work
    // it submitted (again while completions wake it).
    bool RunUntilWait(std::string* error);
    bool RunGuestUntilWait(std::string* error);
    bool AdvanceClockTo(uint64_t deadline, std::string* error);

    NativeA32ProcessImageManifest mManifest;
    uint32_t mBlockBudget;
    HeadlessPicaBridge mPica;
    NativeGuestPicaView* mPicaView;
    NativeHeadlessInstanceConfig::BlockEntryHook mBlockEntry;
    NativeHeadlessInstanceConfig::NativeBlockHook mNativeBlock;
    std::function<bool(NativeA32Process&, std::string*)> mMounted;
    NativeA32CtrHostServices mHostServices;
    NativeA32Process mProcess;
    NativeA32DspHle mDsp;
    NativeA32ProcessRunResult mLastRun{};
    std::vector<int16_t> mDspSamples;
    uint64_t mNextVblankTick = 0U;
    uint64_t mRefreshTickRemainder = 0U;
    uint64_t mRefreshes = 0U;
    uint64_t mDspFrames = 0U;
    NativeHeadlessRefreshPhases mLastPhases;
    bool mStopped = true;
};

} // namespace Oot3dNativeGame
