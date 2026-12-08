// The split-screen probe's host thread (oot3d_splitscreen_probe.h): the
// game's binary only (thread placement, heap accounting on the Switch).
#include "oot3d_splitscreen_probe.h"

#include "oot3d_game_log.h"
#include "oot3d_native_offload.h"
#include "oot3d_switch_guest_window.h"
#include "oot3d_switch_threads.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <exception>
#include <optional>
#include <utility>

#if defined(__SWITCH__)
#include "oot3d_heap_bin_check.h"

#include <malloc.h>
#include <switch.h>

extern "C" {
extern struct mallinfo __malloc_current_mallinfo __attribute__((weak));
}
#endif

namespace Oot3dNativeGame {
namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kRefreshPeriod = std::chrono::nanoseconds(1'000'000'000LL / 60LL);
// Further behind than this, the probe drops the refreshes it missed (as the
// session's DropExcess catch-up) instead of running them back to back.
constexpr int kMaximumDebtRefreshes = 4;
constexpr double kMb = 1024.0 * 1024.0;

double MillisecondsBetween(Clock::time_point begin, Clock::time_point end) {
    return std::chrono::duration<double, std::milli>(end - begin).count();
}

// A refresh this long gets its own line with its phases.
constexpr double kSlowRefreshMs = 30.0;

// The calling thread's CPU time in system ticks (Switch; 0 elsewhere).
uint64_t ThreadCpuTicks() {
#if defined(__SWITCH__)
    uint64_t ticks = 0U;
    if (R_SUCCEEDED(svcGetInfo(&ticks, InfoType_ThreadTickCount, threadGetCurHandle(), UINT64_MAX)))
        return ticks;
#endif
    return 0U;
}

double TicksToMs(uint64_t ticks) {
#if defined(__SWITCH__)
    return static_cast<double>(armTicksToNs(ticks)) / 1.0e6;
#else
    static_cast<void>(ticks);
    return 0.0;
#endif
}

// The heap's arena (lock-free) and, when `walk`, its bytes in use (the
// bounded bin walk, which takes the malloc lock): -1 where unknown.
struct HeapSample {
    double ArenaMb = -1.0;
    double UsedMb = -1.0;
};

HeapSample SampleHeap(bool walk) {
    HeapSample sample;
#if defined(__SWITCH__)
    if (&__malloc_current_mallinfo != nullptr) {
        const volatile size_t& arena = __malloc_current_mallinfo.arena;
        sample.ArenaMb = static_cast<double>(arena) / kMb;
    }
    if (walk) {
        uint64_t used = 0U;
        if (CheckSwitchMallocHeap(&used).Ok) sample.UsedMb = static_cast<double>(used) / kMb;
    }
#else
    static_cast<void>(walk);
#endif
    return sample;
}

std::string DescribeView(const NativeHeadlessGuestView& view) {
    char text[160];
    if (!view.Valid) return "state=unreadable";
    std::snprintf(text, sizeof(text), "mode=%u state=0x%08X type=%u scene=%d room=%d",
                  view.GameMode, view.GameState, view.GameStateType, view.Scene, view.Room);
    return text;
}

bool SameView(const NativeHeadlessGuestView& a, const NativeHeadlessGuestView& b) {
    return a.Valid == b.Valid && a.GameMode == b.GameMode && a.GameStateType == b.GameStateType &&
           a.Scene == b.Scene && a.Room == b.Room;
}

// The instance's completions are numbered from here in mode=view: far above
// any player 1 reaches, so the renderer's copy versions never mix; each
// join's view from a base of its own (2^36 completions apart), so a later
// join's copies never meet versions an earlier one left in the renderer.
constexpr uint64_t kViewFirstCompletionId = 1ULL << 40U;
constexpr unsigned kViewJoinShift = 36U;

NativeHeadlessInstanceConfig DrawingThrough(NativeHeadlessInstanceConfig instance,
                                            NativeGuestPicaView* view) {
    instance.PicaView = view;
    return instance;
}

} // namespace

SplitScreenProbeRunner::SplitScreenProbeRunner(SplitScreenProbeOptions options,
                                               NativeHeadlessInstanceConfig instance,
                                               AsyncLineWriter& log, uint32_t join,
                                               SplitScreenProbeClient* client,
                                               std::filesystem::path playerOneSaves,
                                               const NativeGuestPicaViewOptions& viewOptions)
    : mOptions(std::move(options)), mJoin(join),
      mView(mOptions.Presentation == SplitScreenProbeOptions::Mode::View
                ? std::make_unique<NativeGuestPicaView>(
                      kViewFirstCompletionId + (static_cast<uint64_t>(join == 0U ? 0U : join - 1U) << kViewJoinShift),
                      viewOptions, mOptions.Offload)
                : nullptr),
      mInstanceConfig(DrawingThrough(std::move(instance), mView.get())),
      mLog(log), mClient(client), mPlayerOneSaves(std::move(playerOneSaves)), mThread([this] {
          // The game goes on whatever happens to the probe.
          try {
              Run();
          } catch (const std::exception& exception) {
              WriteGameLog(std::string("splitscreen_probe: stopped by an exception: ") +
                           exception.what());
          }
          mFinished.store(true, std::memory_order_release);
      }) {}

SplitScreenProbeRunner::~SplitScreenProbeRunner() {
    RequestStop();
    if (mThread.joinable()) mThread.join();
}

void SplitScreenProbeRunner::Run() {
    // Its thread as placed (the booted line): priority and core mask.
    char placement[64] = "thread=host";
#if defined(__SWITCH__)
    // The role pins it to core 1 (core=1); the other choices widen or move
    // it, priority= replaces the role's.
    PlaceSwitchThread(SwitchThreadRole::GuestInstance);
    if (mOptions.HostCores == SplitScreenProbeOptions::Cores::Any) {
        (void)svcSetThreadCoreMask(CUR_THREAD_HANDLE, 1, 0x6U);
    } else if (mOptions.HostCores == SplitScreenProbeOptions::Cores::Core2) {
        (void)svcSetThreadCoreMask(CUR_THREAD_HANDLE, 2, 0x4U);
    }
    if (mOptions.Priority != 0U) (void)svcSetThreadPriority(CUR_THREAD_HANDLE, mOptions.Priority);
    {
        s32 priority = -1, idealCore = -1;
        u64 mask = 0U;
        (void)svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
        (void)svcGetThreadCoreMask(&idealCore, &mask, CUR_THREAD_HANDLE);
        std::snprintf(placement, sizeof(placement), "thread=priority 0x%X core %d mask 0x%llX",
                      static_cast<unsigned>(priority), static_cast<int>(idealCore),
                      static_cast<unsigned long long>(mask));
    }
#endif
    // While this thread holds core 1 (boot to close): player 1's plan worker
    // may run on core 2 too and, with config/offload_split, the audio threads
    // move to core 2 (ResolveSecondInstancePlacement).
    PlaceSwitchThreadsForSecondInstance(true, mOptions.Offload);
    struct PlacementBack {
        ~PlacementBack() { PlaceSwitchThreadsForSecondInstance(false, false); }
    } placementBack;
    const auto write = [&](const std::string& line) { mLog.Push(line + '\n'); };
    const auto sessionStart = Clock::now();
    const auto seconds = [&] {
        return std::chrono::duration<double>(Clock::now() - sessionStart).count();
    };
    // Copy the captured LAST SAVED source into the private writer's folder.
    // Invalid source/copy failure never silently boots P2's unrelated files.
    if (mOptions.PlayerTwoFile != 0U) {
        const auto copyStart = Clock::now();
        const auto copy = mPlayerOneSaves.parent_path() / kSplitScreenFileCopyFolder;
        std::string copyError;
        const bool ownDirectory = mOptions.SaveFolder == kSplitScreenFileCopyFolder ||
            SameSaveDirectory(mInstanceConfig.SaveDataDirectory, copy);
        const bool copied = !ownDirectory && mOptions.SavedJoin && !mPlayerOneSaves.empty() &&
            CopyPlayerOneFileForPlayerTwo(mPlayerOneSaves, copy, *mOptions.SavedJoin, &copyError);
        if (!copied) {
            if (copyError.empty()) copyError = ownDirectory ? "copy directory is configured as P2's own files"
                                                            : "no validated P1 active slot/bank at join";
            if (mOptions.SaveFailed) mOptions.SaveFailed->store(true, std::memory_order_release);
            const auto line = "splitscreen_probe: saved-file join stopped: " + copyError;
            write(line);
            WriteGameLog(line);
            return;
        }
        mInstanceConfig.SaveDataDirectory = copy;
        char text[224];
        std::snprintf(text, sizeof(text),
                      "splitscreen_probe: join %u: last-saved %s source slot %u -> private slot %u copied in %.1f ms",
                      mJoin, mOptions.SavedJoin->MasterQuest ? "MQ" : "Normal",
                      unsigned(mOptions.SavedJoin->SourceSlot), unsigned(mOptions.SavedJoin->DestinationSlot),
                      MillisecondsBetween(copyStart, Clock::now()));
        write(text);
    }
    // Player 2's hooks on its config (block entries, TopScreen source port).
    if (mClient != nullptr) mClient->Install(mInstanceConfig);
    const std::string save = mInstanceConfig.SaveDataDirectory.string();
    const HeapSample heapBefore = SampleHeap(true);
    std::string error;
    std::optional<NativeHeadlessInstance> instance;
    instance.emplace(std::move(mInstanceConfig));
    if (mClient != nullptr) mClient->Attach(*instance, mView.get());
    const bool started = instance->Start(&error);
    const double bootMs = MillisecondsBetween(sessionStart, Clock::now());
    const HeapSample heapBooted = SampleHeap(true);
    {
        char text[512];
        std::snprintf(text, sizeof(text),
                      "splitscreen_probe: join %u: instance 2 %s in %.1f ms save=%s heap_arena_mb=%.1f->%.1f "
                      "heap_used_mb=%.1f->%.1f fastmem=%s %s %s",
                      mJoin, started ? "booted" : "failed to boot", bootMs, save.c_str(), heapBefore.ArenaMb,
                      heapBooted.ArenaMb, heapBefore.UsedMb, heapBooted.UsedMb,
                      instance->Process().Memory().InGuestWindow() ? "window" : "slow",
                      GuestWindow::FormatStatus(GuestWindow::CurrentStatus(1)).c_str(), placement);
        write(text);
        WriteGameLog(text);
    }
    if (!started) {
        if (mOptions.PlayerTwoFile != 0U && mOptions.SaveFailed)
            mOptions.SaveFailed->store(true, std::memory_order_release);
        write("splitscreen_probe: " + error);
        WriteGameLog("splitscreen_probe: " + error);
        return;
    }

    SplitScreenProbeWindow window;
    NativeHeadlessGuestView lastView = instance->ReadGuestView();
    WriteGameLog("splitscreen_probe: instance 2 " + DescribeView(lastView));
    const auto runStart = Clock::now();
    const auto end = runStart + std::chrono::minutes(mOptions.Minutes);
    auto scheduled = runStart;
    auto windowStart = runStart;
    double totalMs = 0.0, maximumMs = 0.0;
    uint64_t lateTotal = 0U, skippedTotal = 0U;
    bool failed = false;
    // Refreshes run on each host core in the current window.
    std::array<uint64_t, 3> cores{};
    // RomFS reads of the instance up to the last window line.
    NativeA32CtrRuntimeProfile romFsSeen = instance->HostProfile();
    // mode=view: its drawn work up to the last window line.
    NativeGuestPicaView::Stats viewSeen = mView != nullptr ? mView->ReadStats() : NativeGuestPicaView::Stats{};
    // Its game reached gameplay (input=menu stops there); input=pad: player
    // 2's controller is live (the session script waits for this line).
    bool inGameplay = false;
    bool padLive = false;
    bool paused = false;
    while (!mStop.load(std::memory_order_acquire) &&
           (mOptions.Minutes == 0U || Clock::now() < end)) {
        // Split screen's settings menu: no refresh, then on from now.
        if (mPaused.load(std::memory_order_acquire) != paused) {
            paused = !paused;
            char text[96];
            std::snprintf(text, sizeof(text), "splitscreen_probe: t=%.1f %s", seconds(),
                          paused ? "paused (settings menu)" : "goes on");
            write(text);
        }
        if (paused) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            scheduled = Clock::now();
            continue;
        }
        const auto begin = Clock::now();
        const uint64_t cpuBefore = ThreadCpuTicks();
        const bool late = begin - scheduled > kRefreshPeriod;
        const bool pad = mOptions.Script == SplitScreenProbeOptions::Input::Pad;
        NativeA32HidState input =
            pad ? NativeA32HidState{} : SplitScreenProbeInput(mOptions.Script, instance->Refreshes(), inGameplay);
        // Player 2's step before the refresh (its TopScreen input, guest
        // calls included): part of the refresh's time.
        if (mClient != nullptr) input = mClient->Input(*instance, input);
        if (mClient != nullptr && !mClient->BootError().empty()) {
            error = mClient->BootError();
            if (mOptions.SaveFailed) mOptions.SaveFailed->store(true, std::memory_order_release);
            failed = true;
            break;
        }
        if (pad && !padLive && mClient != nullptr && mClient->PadLive()) {
            padLive = true;
            char text[96];
            std::snprintf(text, sizeof(text), "splitscreen_probe: t=%.1f pad live: player 2's controller",
                          seconds());
            write(text);
        }
        const auto refreshStart = Clock::now();
        const uint64_t framesBefore = mClient != nullptr && mView != nullptr ? mView->ReadClosedFrameCount() : 0U;
        if (!instance->RunRefresh(input, &error)) {
            failed = true;
            break;
        }
        // Its game's state after the refresh (the scene's log line below,
        // the client's fill), then its HUD (the frame it closed) and
        // anything else the game's side reads after a refresh: part of the
        // refresh's time.
        const auto afterStart = Clock::now();
        const NativeHeadlessGuestView view = instance->ReadGuestView();
        if (mClient != nullptr)
            mClient->AfterRefresh(*instance, mView != nullptr && mView->ReadClosedFrameCount() != framesBefore,
                                  view);
        const auto finished = Clock::now();
        const double ms = MillisecondsBetween(begin, finished);
        window.AddRefresh(ms, late);
        totalMs += ms;
        maximumMs = std::max(maximumMs, ms);
        lateTotal += late ? 1U : 0U;
        if (ms >= kSlowRefreshMs) {
            // Where a slow refresh went: player 2's step before it (input=)
            // and after it (after=: its HUD build and texture prepare), its
            // phases, the RomFS reads inside them, and how much of the wall
            // time this thread ran (the rest: preempted or blocked).
            const auto& phases = instance->LastPhases();
            char text[352];
            std::snprintf(text, sizeof(text),
                          "splitscreen_probe: t=%.1f slow refresh=%llu ms=%.1f cpu_ms=%.1f input=%.1f after=%.1f "
                          "clock=%.1f hid=%.1f dsp=%.1f(mix %.1f, %u frames) vblank=%.1f romfs=%.1f",
                          seconds(), static_cast<unsigned long long>(instance->Refreshes()), ms,
                          TicksToMs(ThreadCpuTicks() - cpuBefore), MillisecondsBetween(begin, refreshStart),
                          MillisecondsBetween(afterStart, finished), phases.ClockMs, phases.HidMs, phases.DspMs,
                          phases.DspMixMs, phases.DspFrames, phases.VBlankMs, phases.RomFsMs);
            write(text);
        }
#if defined(__SWITCH__)
        // perf.txt's guest_instance_cpu=…@c0:c1:c2 and this file's cores=.
        NoteSwitchThreadCore();
        const uint32_t core = svcGetCurrentProcessorNumber();
        if (core < cores.size()) ++cores[core];
#endif

        if (view.Valid && view.Scene >= 0 && (!mOptions.SavedJoin || InNativeGameplay(view)))
            mInScene.store(true, std::memory_order_release);
        if (!SameView(view, lastView)) {
            char text[256];
            std::snprintf(text, sizeof(text), "splitscreen_probe: t=%.1f refresh=%llu %s", seconds(),
                          static_cast<unsigned long long>(instance->Refreshes()),
                          DescribeView(view).c_str());
            write(text);
            WriteGameLog(text);
            lastView = view;
        }
        // input=menu stops once its game plays (gameplay mode, a play state
        // in a scene): it never walks into the pause menu's Save page.
        if (!inGameplay && InNativeGameplay(view)) {
            inGameplay = true;
            char text[128];
            std::snprintf(text, sizeof(text), "splitscreen_probe: t=%.1f in gameplay%s", seconds(),
                          mOptions.Script == SplitScreenProbeOptions::Input::Menu ? ": scripted input stops" : "");
            write(text);
        }
        if (finished - windowStart >= std::chrono::seconds(mOptions.LogSeconds)) {
            const HeapSample heap = SampleHeap(false);
            const auto& pica = instance->Pica().Stats();
            const NativeA32CtrRuntimeProfile romFs = instance->HostProfile();
            // Its save writer (cumulative): jobs, their time on the writer
            // thread and the time the instance's thread waited for them.
            const CtrSaveWriter::Stats saves = instance->SaveWrites();
            char text[512];
            std::snprintf(text, sizeof(text),
                          " cores=%llu:%llu:%llu romfs_reads=%llu romfs_kb=%llu romfs_ms=%.1f "
                          "dsp_frames=%llu lists=%llu p3d=%llu transfers=%llu heap_arena_mb=%.1f "
                          "save_jobs=%llu save_ms=%.1f save_ms_max=%.1f save_failures=%llu save_waits=%llu "
                          "save_wait_ms=%.1f ",
                          static_cast<unsigned long long>(cores[0]),
                          static_cast<unsigned long long>(cores[1]),
                          static_cast<unsigned long long>(cores[2]),
                          static_cast<unsigned long long>(romFs.RomFsReadCalls - romFsSeen.RomFsReadCalls),
                          static_cast<unsigned long long>((romFs.RomFsReadBytes - romFsSeen.RomFsReadBytes) / 1024U),
                          static_cast<double>(romFs.RomFsReadNanoseconds - romFsSeen.RomFsReadNanoseconds) / 1.0e6,
                          static_cast<unsigned long long>(instance->DspFrames()),
                          static_cast<unsigned long long>(pica.CommandLists),
                          static_cast<unsigned long long>(pica.P3dInterrupts),
                          static_cast<unsigned long long>(pica.Transfers), heap.ArenaMb,
                          static_cast<unsigned long long>(saves.Jobs), saves.JobMs, saves.MaxJobMs,
                          static_cast<unsigned long long>(saves.Failures),
                          static_cast<unsigned long long>(saves.Drains), saves.DrainMs);
            romFsSeen = romFs;
            cores = {};
            std::string drawn;
            if (mView != nullptr) {
                // Frames it closed (its game's own rate), draws and plan
                // time on this thread per window; with config/offload_split
                // the plans its worker built and those the render thread
                // built itself (the worker behind).
                const auto stats = mView->ReadStats();
                const double windowSeconds = MillisecondsBetween(windowStart, finished) / 1000.0;
                char viewText[320];
                std::snprintf(viewText, sizeof(viewText),
                              "view: frames=%llu frame_hz=%.2f draws=%llu plan_ms=%.1f plan_worker=%llu "
                              "plan_render=%llu copies=%llu dropped=%llu drains=%llu ",
                              static_cast<unsigned long long>(stats.FramesClosed - viewSeen.FramesClosed),
                              windowSeconds > 0.0
                                  ? static_cast<double>(stats.FramesClosed - viewSeen.FramesClosed) / windowSeconds
                                  : 0.0,
                              static_cast<unsigned long long>(stats.Draws - viewSeen.Draws),
                              stats.PlanMs - viewSeen.PlanMs,
                              static_cast<unsigned long long>(stats.WorkerBuilds - viewSeen.WorkerBuilds),
                              static_cast<unsigned long long>(stats.RenderBuilds - viewSeen.RenderBuilds),
                              static_cast<unsigned long long>(stats.TextureCopies - viewSeen.TextureCopies),
                              static_cast<unsigned long long>(stats.FramesDropped),
                              static_cast<unsigned long long>(stats.DrainPasses - viewSeen.DrainPasses));
                drawn = viewText;
                viewSeen = stats;
            }
            char head[48];
            std::snprintf(head, sizeof(head), "splitscreen_probe: t=%.1f ", seconds());
            write(head + window.TakeLine(MillisecondsBetween(windowStart, finished) / 1000.0) + text +
                  drawn + DescribeView(view));
            windowStart = finished;
        }

        scheduled += kRefreshPeriod;
        const auto now = Clock::now();
        if (now < scheduled) {
            std::this_thread::sleep_until(scheduled);
        } else if (now - scheduled > kRefreshPeriod * kMaximumDebtRefreshes) {
            const auto missed = static_cast<uint64_t>((now - scheduled) / kRefreshPeriod);
            window.AddSkipped(missed);
            skippedTotal += missed;
            scheduled = now;
        }
    }
    const HeapSample heapEnd = SampleHeap(true);
    const uint64_t refreshes = instance->Refreshes();
    const double runSeconds = std::chrono::duration<double>(Clock::now() - runStart).count();
    char text[512];
    std::snprintf(text, sizeof(text),
                  "splitscreen_probe: join %u: end%s after %.1f s refreshes=%llu hz=%.2f guest_ms_avg=%.3f "
                  "guest_ms_max=%.3f late=%llu skipped=%llu heap_used_mb=%.1f %s",
                  mJoin, failed ? " (instance stopped)" : "", runSeconds,
                  static_cast<unsigned long long>(refreshes),
                  runSeconds > 0.0 ? static_cast<double>(refreshes) / runSeconds : 0.0,
                  refreshes != 0U ? totalMs / static_cast<double>(refreshes) : 0.0, maximumMs,
                  static_cast<unsigned long long>(lateTotal),
                  static_cast<unsigned long long>(skippedTotal), heapEnd.UsedMb,
                  DescribeView(lastView).c_str());
    write(text);
    WriteGameLog(text);
    if (failed) {
        write("splitscreen_probe: " + error);
        WriteGameLog("splitscreen_probe: " + error);
    }
    // Its memory, kernel, save writer (pending writes finished) and DSP go
    // here, on this thread: the game's thread never waits for them.
    const auto closing = Clock::now();
    instance.reset();
    const HeapSample heapClosed = SampleHeap(false);
    std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: instance 2 closed in %.1f ms heap_arena_mb=%.1f",
                  mJoin, MillisecondsBetween(closing, Clock::now()), heapClosed.ArenaMb);
    write(text);
    WriteGameLog(text);
}

} // namespace Oot3dNativeGame
