#include "oot3d_native_headless_instance.h"

#include "oot3d_native_a32_dsp_memory_adapter.h"
#include "oot3d_native_a32_window_guest_pcs.h"
#include "oot3d_native_a32_registry.h"
#include "oot3d_native_area.h"
#include "oot3d_native_pica_frontend.h"

#include <chrono>
#include <utility>

namespace Oot3dNativeGame {
namespace {

// Oot3dNativePicaFrontend's IRQ registers (oot3d_native_pica_frontend.cpp).
constexpr uint32_t kPicaIrqRequest = 0x010U;
constexpr uint32_t kPicaIrqCompare = 0x020U;
constexpr uint32_t kPicaIrqAutoStop = 0x034U;
// Drain passes per guest run before a completion chain counts as runaway
// (the session's kMaximumPicaDrainPassesPerRefresh).
constexpr uint32_t kMaximumPicaDrainPasses = 64U;
constexpr uint64_t kArm11TicksPerSecond = 268111856ULL;
constexpr uint64_t kDisplayRefreshRate = 60ULL;
// Yielded runs in a row before the instance counts as stuck in guest code.
constexpr uint32_t kMaximumYieldedRuns = 4096U;

constexpr uint32_t ExpandParameterMask(uint32_t nibble) noexcept {
    uint32_t mask = 0U;
    for (uint32_t byte = 0U; byte < 4U; ++byte) {
        if ((nibble & (1U << byte)) != 0U) mask |= 0xFFU << (byte * 8U);
    }
    return mask;
}

bool AnyByteMatches(uint32_t request, uint32_t compare) noexcept {
    for (uint32_t shift = 0U; shift < 32U; shift += 8U) {
        if (((request >> shift) & 0xFFU) == ((compare >> shift) & 0xFFU)) return true;
    }
    return false;
}

void SetError(std::string* error, std::string text) {
    if (error != nullptr) *error = std::move(text);
}

} // namespace

bool HeadlessPicaBridge::WriteHardwareRegisters(uint32_t, std::span<const uint32_t>,
                                                std::span<const uint32_t>, std::string*) {
    return true;
}

bool HeadlessPicaBridge::SubmitGspCommand(uint32_t control, const std::array<uint32_t, 7>&,
                                          std::span<const uint32_t> commandWords,
                                          NativeA32CtrPicaSubmissionResult* result, std::string* error) {
    if (result == nullptr) {
        SetError(error, "PICA submission result is null");
        return false;
    }
    *result = {};
    switch (static_cast<Oot3dGspCommandId>(control & 0xFFU)) {
    case Oot3dGspCommandId::SubmitCommandList: break;
    case Oot3dGspCommandId::DisplayTransfer:
    case Oot3dGspCommandId::TextureCopy:
        // Nothing was drawn: no copy, only the PPF the host services raise.
        result->DisplayTransferCpuCopySuppressed = true;
        ++mCounters.Transfers;
        return true;
    case Oot3dGspCommandId::MemoryFill:
        ++mCounters.Fills;
        return true;
    default:
        return true;
    }
    ++mCounters.CommandLists;
    mCounters.CommandWords += commandWords.size();
    // The frontend's walk, keeping only the IRQ registers: header word after
    // its first parameter, 8-byte aligned, extra words for the same register
    // (or the following ones when grouped).
    size_t cursor = 0U;
    const size_t count = commandWords.size();
    bool stop = false;
    const auto write = [&](uint32_t id, uint32_t value, uint32_t mask) {
        const auto masked = [&](uint32_t current) { return (current & ~mask) | (value & mask); };
        if (id == kPicaIrqCompare) {
            mIrqCompare = masked(mIrqCompare);
        } else if (id == kPicaIrqAutoStop) {
            mIrqAutoStop = masked(mIrqAutoStop);
        } else if (id == kPicaIrqRequest) {
            mIrqRequest = masked(mIrqRequest);
            if (AnyByteMatches(mIrqRequest, mIrqCompare)) {
                mPending.push_back(static_cast<uint8_t>(Oot3dPicaInterruptId::P3d));
                ++mCounters.P3dInterrupts;
                stop = mIrqAutoStop != 0U;
            }
        }
    };
    while (cursor < count && !stop) {
        cursor += cursor & 1U;
        if (cursor + 2U > count) break;
        const uint32_t value = commandWords[cursor];
        const uint32_t header = commandWords[cursor + 1U];
        cursor += 2U;
        const uint32_t id = header & 0xFFFFU;
        const uint32_t mask = ExpandParameterMask((header >> 16U) & 0xFU);
        const uint32_t extra = (header >> 20U) & 0xFFU;
        const bool grouped = (header >> 31U) != 0U;
        write(id, value, mask);
        if (extra > count - cursor) {
            SetError(error, "PICA command list extra data is truncated");
            return false;
        }
        for (uint32_t index = 0U; index < extra && !stop; ++index)
            write(grouped ? id + index + 1U : id, commandWords[cursor + index], mask);
        cursor += extra;
    }
    return true;
}

bool HeadlessPicaBridge::SetFramebuffer(const NativeA32CtrPicaFramebuffer&, std::string*) {
    ++mCounters.FramebufferSets;
    return true;
}

bool HeadlessPicaBridge::SetLcdForceBlack(bool, std::string*) { return true; }

bool HeadlessPicaBridge::TakePendingInterrupts(std::vector<uint8_t>* interrupts, std::string* error) {
    if (interrupts == nullptr) {
        SetError(error, "PICA interrupt destination is null");
        return false;
    }
    *interrupts = std::move(mPending);
    mPending.clear();
    return true;
}

namespace {

// Everything but the manifest from `config` (its manifest has moved into the
// instance by then).
NativeA32CtrHostConfig BuildHeadlessHostConfig(const NativeA32ProcessImageManifest& manifest,
                                               const NativeHeadlessInstanceConfig& config,
                                               HeadlessPicaBridge& pica) {
    NativeA32CtrHostConfig host;
    host.ResourceLimitValues = manifest.ResourceLimitValues;
    host.ResourceCurrentValues = manifest.ResourceCurrentValues;
    host.LinearHeapBaseAddress = manifest.LinearHeapBaseAddress;
    host.LinearHeapSize = manifest.LinearHeapSize;
    host.HeapBaseAddress = manifest.HeapBaseAddress;
    host.HeapSize = manifest.HeapSize;
    host.PrimaryStackBaseAddress = manifest.PrimaryThread.StackBaseAddress;
    host.PrimaryStackSize = manifest.PrimaryThread.StackSize;
    host.RomFsImagePath = manifest.RomFsImagePath;
    host.RomFsImageOffset = manifest.RomFsImageOffset;
    host.RomFsImageSize = manifest.RomFsImageSize;
    host.RomFsOverlay = config.RomFsOverlay;
    if (config.PicaView != nullptr) {
        host.PicaFrontend = &config.PicaView->Frontend();
        host.PicaCompositionDomain = config.PicaCompositionDomain;
        host.PicaCompositionProvider = config.PicaCompositionProvider;
    } else {
        host.PicaBridge = &pica;
    }
    host.SaveDataDirectory = config.SaveDataDirectory;
    host.SystemLanguage = config.SystemLanguage;
#if defined(OOT3D_MM3D_BUILD)
    host.SystemRegion = 1U;
#endif
    host.FastSvc = config.FastSvc;
    // Its saves on its own writer thread, as the game's.
    host.AsyncSaveWrites = true;
    // RomFS read calls, bytes and time (the probe logs them per window).
    host.ProfileRuntime = true;
    return host;
}

} // namespace

NativeHeadlessInstance::NativeHeadlessInstance(NativeHeadlessInstanceConfig config)
    : mManifest(std::move(config.Manifest)),
      mBlockBudget(config.WholeAotBlockBudget),
      mPicaView(config.PicaView),
      mBlockEntry(std::move(config.BlockEntry)),
      mNativeBlock(config.NativeBlock),
      mMounted(std::move(config.Mounted)),
      mHostServices(BuildHeadlessHostConfig(mManifest, config, mPica)),
      mProcess(Oot3dNativeA32Registry(), mHostServices, NativeA32GuestWindowClaim::SecondInstance),
      mDsp(BuildNativeA32DspPhysicalRegions(mManifest)) {}

bool NativeHeadlessInstance::Start(std::string* error) {
    if (!MountNativeA32ProcessImage(mProcess, mManifest, std::filesystem::path{}, error)) return false;
    if (mBlockEntry.Callback != nullptr)
        mProcess.SetBlockEntryCallback(mBlockEntry.Callback, mBlockEntry.User, mBlockEntry.Pcs);
    if (mNativeBlock.Callback != nullptr) mProcess.SetNativeBlockCallback(mNativeBlock.Callback, mNativeBlock.User);
    if (mPicaView != nullptr) mPicaView->Attach(mProcess.Memory(), mManifest);
    if (mMounted && !mMounted(mProcess, error)) return false;
    mNextVblankTick = mHostServices.SystemTicks();
    mStopped = false;
    return RunUntilWait(error);
}

bool NativeHeadlessInstance::RunUntilWait(std::string* error) {
    if (!RunGuestUntilWait(error)) return false;
    if (mPicaView == nullptr) return true;
    // As the session's drain (RunGuestRefresh): a completion the guest
    // waited for runs it again, and it may submit more. Past the limit, only
    // work still waking the guest is a runaway chain.
    for (uint32_t pass = 0U;; ++pass) {
        bool signaled = false;
        if (!mPicaView->Drain(mHostServices, mProcess.Memory(), &signaled, error)) {
            mStopped = true;
            return false;
        }
        if (!signaled) return true;
        if (pass == kMaximumPicaDrainPasses) break;
        if (!RunGuestUntilWait(error)) return false;
    }
    mStopped = true;
    SetError(error, "the PICA completion chain exceeded the drain limit");
    return false;
}

bool NativeHeadlessInstance::RunGuestUntilWait(std::string* error) {
    for (uint32_t run = 0U; run < kMaximumYieldedRuns; ++run) {
        mLastRun = mProcess.Run(mBlockBudget);
        switch (mLastRun.Kind) {
        case NativeA32ProcessRunKind::Yielded:
            // Low-priority workers may poll indefinitely: as the session,
            // let the host deliver its events once only they are ready.
            if (mProcess.OnlyBackgroundThreadsReady()) return true;
            continue;
        case NativeA32ProcessRunKind::Waiting:
            return true;
        case NativeA32ProcessRunKind::Terminated:
            mStopped = true;
            SetError(error, "the guest terminated");
            return false;
        case NativeA32ProcessRunKind::Faulted:
            mStopped = true;
            SetError(error, "guest fault: " + mLastRun.Error +
                                (mLastRun.GuestReport.empty() ? "" : "\n" + mLastRun.GuestReport));
            return false;
        }
    }
    mStopped = true;
    SetError(error, "the guest did not reach a wait");
    return false;
}

bool NativeHeadlessInstance::AdvanceClockTo(uint64_t deadline, std::string* error) {
    while (true) {
        const auto wake = mHostServices.NextSleepWakeTick();
        if (!wake.has_value() || *wake > deadline) break;
        const uint64_t now = mHostServices.SystemTicks();
        mHostServices.AdvanceSystemTicks(*wake > now ? *wake - now : 0U);
        if (!RunUntilWait(error)) return false;
    }
    const uint64_t now = mHostServices.SystemTicks();
    if (now < deadline) mHostServices.AdvanceSystemTicks(deadline - now);
    return true;
}

bool NativeHeadlessInstance::RunRefresh(const NativeA32HidState& input, std::string* error) {
    if (mStopped) {
        SetError(error, "the instance is stopped");
        return false;
    }
    using Clock = std::chrono::steady_clock;
    const auto toMs = [](Clock::duration d) {
        return std::chrono::duration<double, std::milli>(d).count();
    };
    const uint64_t romFsBefore = mHostServices.RuntimeProfile().RomFsReadNanoseconds;
    const auto start = Clock::now();
    mRefreshTickRemainder += kArm11TicksPerSecond;
    mNextVblankTick += mRefreshTickRemainder / kDisplayRefreshRate;
    mRefreshTickRemainder %= kDisplayRefreshRate;
    if (!AdvanceClockTo(mNextVblankTick, error)) return false;
    const auto clocked = Clock::now();
    const auto hid = mHostServices.AdvanceHidToCurrentTick(mProcess.Memory(), input);
    if (hid.Status == NativeA32CtrHidUpdateStatus::Failed) {
        SetError(error, "HID sample could not be written");
        mStopped = true;
        return false;
    }
    if (hid.EventsSignaled && !RunUntilWait(error)) return false;
    const auto sampled = Clock::now();
    // DSP frames: mixed (the guest's sound thread waits for their buffers'
    // status) and dropped; one guest run per frame, as the session.
    const uint32_t dspFrames = mHostServices.TakePendingDspAudioFrames();
    double dspMixMs = 0.0;
    for (uint32_t frame = 0U; frame < dspFrames; ++frame) {
        mDspSamples.clear();
        const auto mixStart = Clock::now();
        if (!mDsp.ProcessFrame(mProcess.Memory(), mDspSamples, error)) {
            mStopped = true;
            return false;
        }
        dspMixMs += toMs(Clock::now() - mixStart);
        ++mDspFrames;
        if (!mHostServices.SignalDspAudioFrame()) break;
        if (!RunUntilWait(error)) return false;
    }
    const auto mixed = Clock::now();
    if (!mHostServices.SignalVBlank(mProcess.Memory())) {
        SetError(error, "VBlank could not enter the GSP relay queue");
        mStopped = true;
        return false;
    }
    if (!RunUntilWait(error)) return false;
    const auto done = Clock::now();
    mLastPhases = {toMs(clocked - start), toMs(sampled - clocked), toMs(mixed - sampled), dspMixMs,
                   toMs(done - mixed),
                   static_cast<double>(mHostServices.RuntimeProfile().RomFsReadNanoseconds -
                                       romFsBefore) / 1.0e6,
                   dspFrames};
    ++mRefreshes;
    // The frame the guest put on its top screen at this vblank, if new.
    if (mPicaView != nullptr) mPicaView->CloseFrames(mHostServices);
    return true;
}

NativeHeadlessGuestView NativeHeadlessInstance::ReadGuestView() {
    return ReadNativeGuestView(mProcess.Memory());
}

NativeHeadlessGuestView ReadNativeGuestView(NativeA32Memory& memory) {
    using Oot3dA32Window::kNativeGameMode;
    NativeHeadlessGuestView view;
    if (!memory.Read32(kNativeGameMode, &view.GameMode) ||
        !memory.Read32(kNativeGameStatePointer, &view.GameState))
        return view;
    view.Valid = true;
    if (view.GameState == 0U) return view;
    if (!memory.Read8(view.GameState + kNativeGameStateTypeOffset, &view.GameStateType)) {
        view.Valid = false;
        return view;
    }
    if (view.GameStateType != kNativeGameStatePlay) return view;
    uint16_t scene = 0U;
    uint8_t room = 0U;
    if (!memory.Read16(view.GameState + kNativePlaySceneOffset, &scene) ||
        !memory.Read8(view.GameState + kNativePlayRoomOffset, &room)) {
        view.Valid = false;
        return view;
    }
    view.Scene = static_cast<int16_t>(scene);
    view.Room = static_cast<int8_t>(room);
    return view;
}

} // namespace Oot3dNativeGame
