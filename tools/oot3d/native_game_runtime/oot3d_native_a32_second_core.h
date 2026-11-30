#pragma once

// The second guest core (config/second_core, SWITCH_PORT.md "Second guest
// core"). Guest threads that asked svcCreateThread for processor 1 run on
// their own host thread (NativeA32Process::RunSecondCore), concurrently with
// the cooperative scheduler on the game thread (NativeA32Process::Run).
//
// One Kernel per guest image (NativeA32Memory::Kernel(), so one per
// NativeA32Process): two game instances in one process (split screen) each
// have their own lock, world stops and counters, and never wait for each
// other. Everything here is inert until that kernel's SetActive(true): with
// the switch absent no lock is taken, no monitor is consulted and every path
// is the single-thread one.
//
// While active:
// - The kernel lock serializes the guest kernel and the host emulation: SVCs
//   and the scheduling of both cores, thread records, waits, handles, the
//   host services, the DSP HLE, savestates, and every out-of-line
//   NativeA32Memory path (slow paths, byte and pointer APIs, the page table
//   and its bookkeeping). The game thread holds it except while
//   NativeA32Process::Run executes guest code; the second core holds it for
//   its SVCs and scheduling. It is recursive per thread (each kernel keeps
//   its owner and depth, so a thread may hold two instances' locks).
// - Guest code itself runs without it: plain loads and stores stay plain, and
//   LDREX/STREX go through the image's exclusive monitor (memory.cpp), whose
//   lock is only ever taken after the kernel lock, never before it.
// - Guest code of each host core is bracketed by EnterGuest/LeaveGuest, so a
//   WorldStop (page-table rebuild, savestate) can wait until no other core is
//   inside guest code, where it may hold page pointers.

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <utility>

namespace Oot3dNativeGame::SecondCore {

// Host cores that run guest code: 0 = the cooperative scheduler (the game
// thread or an instance's thread, and every host-side caller), 1 = the
// second core's host thread of that instance.
inline constexpr size_t kProcessors = 2U;

// The calling thread's host core within the kernel it runs guest code for
// (the same index for any instance's kernel).
inline thread_local uint8_t tProcessor = 0U;
[[nodiscard]] inline uint8_t Processor() noexcept { return tProcessor; }

// A per-thread address, the owner mark of a kernel lock.
inline thread_local char tThreadMark = 0;
[[nodiscard]] inline const void* ThreadMark() noexcept { return &tThreadMark; }

class Kernel;
// The kernel whose lock the calling thread took first and still holds (the
// game thread's own between frames): HostWaitRelease's.
inline thread_local Kernel* tHeldKernel = nullptr;

struct Core0LockSample {
    uint64_t Takes = 0;
    uint64_t Waits = 0;
    uint64_t WaitNanoseconds = 0;
};

class Kernel final {
  public:
    Kernel() = default;
    Kernel(const Kernel&) = delete;
    Kernel& operator=(const Kernel&) = delete;

    [[nodiscard]] bool Active() const noexcept { return mActive.load(std::memory_order_acquire); }

    // Only while no other host thread runs this instance's guest code or
    // host services (before the second core's host thread starts, after it
    // was joined).
    void SetActive(bool active) noexcept {
        InGuest = {};
        InKernel = {};
        StopRequests = 0U;
        StopOwner = -1;
        StopDepth = 0U;
        Waiters = 0U;
        StopWaiters = 0U;
        mActive.store(active, std::memory_order_release);
    }

    [[nodiscard]] bool Held() const noexcept {
        return mOwner.load(std::memory_order_relaxed) == ThreadMark();
    }
    // The calling thread's depth (0 when another thread holds it).
    [[nodiscard]] uint32_t Depth() const noexcept { return Held() ? mDepth : 0U; }

    void Lock() {
        if (Held()) {
            ++mDepth;
            return;
        }
        Acquire();
        Own(1U);
        if (tHeldKernel == nullptr) tHeldKernel = this;
    }

    // As Lock, without waiting: false when another thread holds it.
    [[nodiscard]] bool TryLock() {
        if (Held()) {
            ++mDepth;
            return true;
        }
        if (!mMutex.try_lock()) return false;
        Own(1U);
        if (tHeldKernel == nullptr) tHeldKernel = this;
        return true;
    }

    void Unlock() {
        if (--mDepth != 0U) return;
        if (tHeldKernel == this) tHeldKernel = nullptr;
        Disown();
        mMutex.unlock();
    }

    // Lock held: wakes the kernel waiters (none: no system call).
    void Notify() noexcept {
        if (Waiters != 0U) mChanged.notify_all();
    }

    // Waits for `ready`; the caller holds the kernel lock at any depth, which
    // is released while blocked. `ready` runs with the lock held and the
    // depth kept, so it may call code that takes the lock (recursively).
    template <typename Predicate>
    void Wait(Predicate ready) {
        if (ready()) return;
        const uint32_t depth = mDepth;
        std::unique_lock<std::mutex> lock(mMutex, std::adopt_lock);
        ++Waiters;
        do {
            Disown();
            mChanged.wait(lock);
            Own(depth);
        } while (!ready());
        --Waiters;
        lock.release();
    }

    // As Wait, bounded; false when `ready` still fails at the deadline.
    template <typename Predicate>
    bool WaitFor(std::chrono::steady_clock::duration timeout, Predicate ready) {
        if (ready()) return true;
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        const uint32_t depth = mDepth;
        std::unique_lock<std::mutex> lock(mMutex, std::adopt_lock);
        ++Waiters;
        bool result = false;
        for (;;) {
            Disown();
            const bool timedOut = mChanged.wait_until(lock, deadline) == std::cv_status::timeout;
            Own(depth);
            result = ready();
            if (result || timedOut) break;
        }
        --Waiters;
        lock.release();
        return result;
    }

    // Lock held.
    [[nodiscard]] bool OtherCoresInGuest() const noexcept {
        for (size_t processor = 0; processor < kProcessors; ++processor) {
            if (processor != tProcessor && InGuest[processor] != 0U) return true;
        }
        return false;
    }

    [[nodiscard]] bool OtherCoresInKernel() const noexcept {
        for (size_t processor = 0; processor < kProcessors; ++processor) {
            if (processor != tProcessor && InKernel[processor] != 0U) return true;
        }
        return false;
    }

    // Lock held. The calling core is about to run guest code: waits out a
    // world stop first.
    void EnterGuest() {
        Wait([this] { return StopRequests == 0U; });
        ++InGuest[tProcessor];
    }

    // Lock held. The calling core left guest code.
    void LeaveGuest() {
        --InGuest[tProcessor];
        if (!QuietWakes || StopWaiters != 0U) Notify();
    }

    [[nodiscard]] Core0LockSample SampleCore0Lock() const noexcept {
        return {Core0LockTakes.load(std::memory_order_relaxed),
                Core0LockWaits.load(std::memory_order_relaxed),
                Core0LockWaitNanoseconds.load(std::memory_order_relaxed)};
    }

    // Releases every level the calling thread holds; returns them for
    // Reacquire (0: it held none, nothing was released).
    [[nodiscard]] uint32_t ReleaseAll() noexcept {
        if (!Held()) return 0U;
        const uint32_t depth = mDepth;
        Disown();
        mMutex.unlock();
        return depth;
    }
    // `counted`: core 0's retake counts in Core0Lock* (KernelRelease's);
    // HostWaitRelease's end of its released region does not.
    void Reacquire(uint32_t depth, bool counted = true) {
        if (depth == 0U) return;
        if (counted) {
            Acquire();
        } else {
            mMutex.lock();
        }
        Own(depth);
        // A guard inside the released scope that took and dropped the lock
        // cleared the mark.
        if (tHeldKernel == nullptr) tHeldKernel = this;
    }

    // Under the lock.
    std::array<uint32_t, kProcessors> InGuest{};
    std::array<uint32_t, kProcessors> InKernel{};
    uint32_t StopRequests = 0U;
    int StopOwner = -1;
    uint32_t StopDepth = 0U;
    uint32_t Waiters = 0U;
    // WorldStop constructors waiting for the other cores to leave guest code
    // and their SVCs: the only waits that depend on InGuest and InKernel.
    uint32_t StopWaiters = 0U;
    // config/kernel_wake (oot3d_native_kernel_options.h): a core leaving
    // guest code or a second-core SVC wakes the kernel waiters only while a
    // world stop waits for it, and the game thread resuming one of its own
    // threads does not wake them. Off: every such change wakes them (the idle
    // second core then woke at each of the game thread's SVCs, retook the
    // kernel lock and handed it back). Set before SetActive(true).
    bool QuietWakes = false;

    // Every wait of the second core's host thread for the kernel lock (after
    // its dispatches and DSP frames, in its SVCs and memory paths), in
    // nanoseconds: the perf line's core1_lock_wait_ms.
    std::atomic<uint64_t> Core1LockWaitNanoseconds{0};
    // Core 0's acquisitions at depth 0 (each guest memory access of a region
    // that released the lock takes one), those that found it taken (the
    // second core held it, or Horizon handed it over at an unlock) and their
    // wait. Written by core 0 only; perf.txt untimed: *_lock_* fields sample
    // them around the frame loop's released regions.
    std::atomic<uint64_t> Core0LockTakes{0};
    std::atomic<uint64_t> Core0LockWaits{0};
    std::atomic<uint64_t> Core0LockWaitNanoseconds{0};

  private:
    static void AddCore0Counter(std::atomic<uint64_t>& counter, uint64_t value) noexcept {
        counter.store(counter.load(std::memory_order_relaxed) + value, std::memory_order_relaxed);
    }

    void Own(uint32_t depth) noexcept {
        mOwner.store(ThreadMark(), std::memory_order_relaxed);
        mDepth = depth;
    }
    void Disown() noexcept {
        mDepth = 0U;
        mOwner.store(nullptr, std::memory_order_relaxed);
    }

    void Acquire() {
        if (tProcessor == 0U) {
            AddCore0Counter(Core0LockTakes, 1U);
            if (mMutex.try_lock()) return;
            const auto start = std::chrono::steady_clock::now();
            mMutex.lock();
            AddCore0Counter(Core0LockWaits, 1U);
            AddCore0Counter(Core0LockWaitNanoseconds,
                            static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                                      std::chrono::steady_clock::now() - start)
                                                      .count()));
            return;
        }
        if (mMutex.try_lock()) return;
        const auto start = std::chrono::steady_clock::now();
        mMutex.lock();
        Core1LockWaitNanoseconds.fetch_add(
            static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                      std::chrono::steady_clock::now() - start)
                                      .count()),
            std::memory_order_relaxed);
    }

    std::atomic<bool> mActive{false};
    std::mutex mMutex;
    // Every change a kernel waiter may wait for: a second-core thread became
    // ready, a core left guest code, a world stop ended, the second core went
    // idle, faulted or stopped. Few waiters (core 0 and the second core), so
    // one condition and notify_all.
    std::condition_variable mChanged;
    // The holder's mark and its depth (written by the holder only).
    std::atomic<const void*> mOwner{nullptr};
    uint32_t mDepth = 0U;
};

// Holds `kernel`'s lock for the scope while it is active (recursive).
class KernelGuard final {
  public:
    explicit KernelGuard(Kernel& kernel) : mKernel(kernel.Active() ? &kernel : nullptr) {
        if (mKernel != nullptr) mKernel->Lock();
    }
    ~KernelGuard() {
        if (mKernel != nullptr) mKernel->Unlock();
    }
    KernelGuard(const KernelGuard&) = delete;
    KernelGuard& operator=(const KernelGuard&) = delete;

  private:
    Kernel* mKernel;
};

// Releases every level of `kernel`'s lock the calling thread holds for the
// scope (guest code of the game thread, blocking host waits).
class KernelRelease final {
  public:
    explicit KernelRelease(Kernel& kernel) noexcept : mKernel(kernel), mDepth(kernel.ReleaseAll()) {}
    ~KernelRelease() { mKernel.Reacquire(mDepth); }
    KernelRelease(const KernelRelease&) = delete;
    KernelRelease& operator=(const KernelRelease&) = delete;

  private:
    Kernel& mKernel;
    uint32_t mDepth;
};

// A blocking host wait of the game thread at the frame loop's own level
// (holding only its base level of its kernel lock: not inside an SVC, a
// memory path or a world stop) releases the lock for the scope, so the
// second core keeps its SVCs while the game thread waits for the renderer;
// so does host work of the frame loop that touches no kernel, thread or
// host-service state (frame start, UI submission, presentation hand-off),
// whose guest memory accesses take the lock themselves. Anywhere else it
// does nothing. The kernel is the one the thread holds (tHeldKernel).
class HostWaitRelease final {
  public:
    HostWaitRelease() noexcept
        : mKernel(tProcessor == 0U && tHeldKernel != nullptr && tHeldKernel->Active() &&
                          tHeldKernel->Depth() == 1U
                      ? tHeldKernel
                      : nullptr),
          mDepth(mKernel != nullptr ? mKernel->ReleaseAll() : 0U) {}
    ~HostWaitRelease() {
        if (mKernel != nullptr) mKernel->Reacquire(mDepth, false);
    }
    HostWaitRelease(const HostWaitRelease&) = delete;
    HostWaitRelease& operator=(const HostWaitRelease&) = delete;

  private:
    Kernel* mKernel;
    uint32_t mDepth;
};

// Lock held. The second core's SVC handling: it may release the lock inside
// (its own world stop), so a world stop of the game thread waits until it is
// over and never replaces the thread record or registers it works on.
class KernelSection final {
  public:
    explicit KernelSection(Kernel& kernel) noexcept : mKernel(kernel) { ++mKernel.InKernel[tProcessor]; }
    ~KernelSection() {
        --mKernel.InKernel[tProcessor];
        if (!mKernel.QuietWakes || mKernel.StopWaiters != 0U) mKernel.Notify();
    }
    KernelSection(const KernelSection&) = delete;
    KernelSection& operator=(const KernelSection&) = delete;

  private:
    Kernel& mKernel;
};

// For its scope no other host core of `kernel`'s instance runs guest code
// (each one stops at its next dispatch boundary, holding no page pointer) or
// handles an SVC (the second core does not start one while a stop is
// requested): page-table rebuilds, savestates. One core at a time owns the
// stop; holds the kernel lock; nests on the owner.
class WorldStop final {
  public:
    explicit WorldStop(Kernel& kernel) : mKernel(kernel.Active() ? &kernel : nullptr) {
        if (mKernel == nullptr) return;
        Kernel& k = *mKernel;
        k.Lock();
        ++k.StopWaiters;
        k.Wait([&k] {
            return (k.StopOwner < 0 || k.StopOwner == static_cast<int>(tProcessor)) &&
                   !k.OtherCoresInKernel();
        });
        k.StopOwner = static_cast<int>(tProcessor);
        ++k.StopDepth;
        ++k.StopRequests;
        k.Wait([&k] { return !k.OtherCoresInGuest(); });
        --k.StopWaiters;
    }
    ~WorldStop() {
        if (mKernel == nullptr) return;
        Kernel& k = *mKernel;
        --k.StopRequests;
        if (--k.StopDepth == 0U) k.StopOwner = -1;
        k.Notify();
        k.Unlock();
    }
    WorldStop(const WorldStop&) = delete;
    WorldStop& operator=(const WorldStop&) = delete;

  private:
    Kernel* mKernel;
};

// The exclusive monitor (NativeA32Memory: one per guest image, so per game
// instance), as dynarmic's ExclusiveMonitor: one reservation granule per
// host core. LDREX marks the granule and returns the loaded value as the
// token; STREX succeeds only while the core's mark survives (another core's
// exclusive store to the granule clears it) and its compare-and-swap still
// finds the loaded value. NativeA32Memory::ClearExclusive drops the calling
// core's reservation, ResetExclusiveMonitor every one.
inline constexpr uint32_t kExclusiveGranuleMask = ~7U;

} // namespace Oot3dNativeGame::SecondCore
