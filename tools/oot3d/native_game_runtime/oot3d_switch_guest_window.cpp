// fastmem: the guest window (see oot3d_switch_guest_window.h).
#include "oot3d_switch_guest_window.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#if defined(__SWITCH__)
#include <malloc.h>
#include <switch.h>
extern "C" {
// libnx (applet.c, weak, default 0): 1 ends the application through AM.
extern u32 __nx_applet_exit_mode;
}
#elif defined(__unix__) || defined(__APPLE__) || defined(OOT3D_GUEST_WINDOW_MMAP)
// OOT3D_GUEST_WINDOW_MMAP: a target with Linux's mmap that does not define
// __unix__ (devkitA64 under qemu-aarch64, memory_lean_diff/qemu_mman.cpp).
#include <sys/mman.h>
#define OOT3D_GUEST_WINDOW_HOST_MMAP 1
#endif

namespace Oot3dNativeGame::GuestWindow {
namespace {

#if defined(__SWITCH__)
constexpr const char* kConfigPath = "sdmc:/switch/oot3dre/config/fastmem_window";
// libnx's mutex (zero-initialised, so usable before any constructor): the
// allocator wrappers take it, as the guard allocator's quarantine ring does.
class Lock {
  public:
    void lock() noexcept { mutexLock(&mMutex); }
    void unlock() noexcept { mutexUnlock(&mMutex); }

  private:
    Mutex mMutex{};
};
uintptr_t ThreadToken() noexcept { return reinterpret_cast<uintptr_t>(armGetTls()); }
#elif defined(OOT3D_GUEST_WINDOW_HOST_MMAP)
using Lock = std::mutex;
thread_local char tThreadToken;
uintptr_t ThreadToken() noexcept { return reinterpret_cast<uintptr_t>(&tThreadToken); }
#else
// No window on this platform (bare-metal test runtimes, Windows): nothing is
// ever armed, the lock only guards the status.
class Lock {
  public:
    void lock() noexcept {
        while (mFlag.test_and_set(std::memory_order_acquire)) {
        }
    }
    void unlock() noexcept { mFlag.clear(std::memory_order_release); }

  private:
    std::atomic_flag mFlag = ATOMIC_FLAG_INIT;
};
uintptr_t ThreadToken() noexcept { return 0U; }
#endif

enum class State : uint8_t { Unstarted, Off, On };

struct Placement {
    uintptr_t Begin = 0;
    size_t Size = 0;
    size_t Window = 0;
};
// Region buffers of all live images together: 15-25 per game instance, one
// more per TLS page of eight threads.
constexpr size_t kMaxPlacements = 4096;

// One reservation and what lives in it.
struct WindowSlot {
    std::atomic<uintptr_t> Base{0};
    std::atomic<const void*> Owner{nullptr};
    std::atomic<bool> Accepting{false};
    std::atomic<size_t> Live{0};
    std::atomic<uint64_t> Conflicts{0};
    std::atomic<uint64_t> Misses{0};
    std::atomic<uint64_t> Placed{0};
    // Under gLock.
    bool Reserved = false;  // reservation attempted (window 1: at its first claim)
    uintptr_t Reservation = 0;  // start of the raw reservation
    uint64_t SlabMapped[kSlabCount / 64U] = {};
    size_t Slabs = 0;
    size_t Regions = 0;
    size_t RegionBytes = 0;
    char Reason[192] = "not started";
#if defined(__SWITCH__)
    VirtmemReservation* Virtmem = nullptr;
#endif
};

Lock gLock;         // everything below that is not atomic
Lock gReserveLock;  // one armed placement at a time
std::atomic<State> gState{State::Unstarted};
std::atomic<bool> gHooked{false};
std::atomic<bool> gVerify{false};
std::atomic<uint64_t> gShadowChecks{0};
std::atomic<uint64_t> gShadowMismatches{0};
// Armed placement: written in the order thread, size, target (release);
// TakePlacement reads target first (acquire).
std::atomic<uintptr_t> gArmedTarget{0};
std::atomic<size_t> gArmedSize{0};
std::atomic<uintptr_t> gArmedThread{0};

WindowSlot gWindows[kWindowCount];
bool gRequested = false;
const char* gRoute = "";
Placement gPlacements[kMaxPlacements];
size_t gPlacementCount = 0;
size_t gSlabsMapped = 0;  // both windows (the test's refusal counts these)
size_t gFailSlabsAfter = SIZE_MAX;
#if defined(__SWITCH__)
Handle gProcess = INVALID_HANDLE;
#endif

void SetReason(WindowSlot& slot, const char* format, unsigned long long value = 0,
               unsigned long long value2 = 0) {
    std::snprintf(slot.Reason, sizeof(slot.Reason), format, value, value2);
}

// The window is off for every slot (configuration, no hook).
void SetReasonAll(const char* reason) {
    for (WindowSlot& slot : gWindows) std::snprintf(slot.Reason, sizeof(slot.Reason), "%s", reason);
}

bool SlabMapped(const WindowSlot& slot, size_t index) noexcept {
    return (slot.SlabMapped[index / 64U] >> (index % 64U)) & 1U;
}

// The slot whose owner is `memory`; kWindowCount when none.
size_t WindowOf(const void* memory) noexcept {
    if (memory == nullptr) return kWindowCount;
    for (size_t index = 0; index < kWindowCount; ++index) {
        if (gWindows[index].Owner.load(std::memory_order_acquire) == memory) return index;
    }
    return kWindowCount;
}

// ---- platform ---------------------------------------------------------------

bool ReadMode(Mode& mode) {
#if defined(__SWITCH__)
    // On unless the file says otherwise: since phase 2 the game's inline
    // paths take the slow route without the window.
    std::FILE* file = std::fopen(kConfigPath, "rb");
    if (file == nullptr) {
        mode = Mode::On;
        return true;
    }
    char text[64] = {};
    const size_t read = std::fread(text, 1, sizeof(text) - 1U, file);
    std::fclose(file);
    text[read] = '\0';
    mode = ParseMode(text);
    if (mode == Mode::Off) SetReasonAll("config/fastmem_window says off");
    return mode != Mode::Off;
#else
    const char* value = std::getenv("TRIAEVUM_FASTMEM_WINDOW");
    if (value == nullptr) {
        mode = Mode::Off;
        SetReasonAll("TRIAEVUM_FASTMEM_WINDOW unset");
        return false;
    }
    mode = ParseMode(value);
    if (mode == Mode::Off) SetReasonAll("TRIAEVUM_FASTMEM_WINDOW says off");
    return mode != Mode::Off;
#endif
}

bool PlatformReserve(WindowSlot& slot) {
#if defined(__SWITCH__)
    gProcess = envGetOwnProcessHandle();
    if (gProcess == INVALID_HANDLE) {
        SetReason(slot, "no process handle (emulator or no loader)");
        return false;
    }
    virtmemLock();
    void* raw = virtmemFindAslr(kReservationSize, 0);
    slot.Virtmem = raw != nullptr ? virtmemAddReservation(raw, kReservationSize) : nullptr;
    virtmemUnlock();
    if (slot.Virtmem == nullptr) {
        SetReason(slot, "no free 4 GiB of address space");
        return false;
    }
    slot.Reservation = reinterpret_cast<uintptr_t>(raw);
    return true;
#elif defined(OOT3D_GUEST_WINDOW_HOST_MMAP)
    void* raw = mmap(nullptr, kReservationSize, PROT_NONE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (raw == MAP_FAILED) {
        SetReason(slot, "mmap of the 4 GiB reservation failed");
        return false;
    }
    slot.Reservation = reinterpret_cast<uintptr_t>(raw);
    gRoute = "host";
    return true;
#else
    SetReason(slot, "no window on this platform");
    return false;
#endif
}

#if defined(OOT3D_GUEST_WINDOW_HOST_MMAP)
void PlatformReleaseReservation(WindowSlot& slot) {
    if (slot.Reservation != 0) munmap(reinterpret_cast<void*>(slot.Reservation), kReservationSize);
    slot.Reservation = 0;
}
#endif

#if defined(__SWITCH__)
// Route 1: the heap pages lent straight to the window address (AliasCode),
// then made read-write (AliasCodeData).
Result MapDirect(uintptr_t va, uintptr_t source) {
    Result rc = svcMapProcessCodeMemory(gProcess, va, source, kSlabSize);
    if (R_FAILED(rc)) return rc;
    rc = svcSetProcessMemoryPermission(gProcess, va, kSlabSize, Perm_Rw);
    if (R_FAILED(rc)) svcUnmapProcessCodeMemory(gProcess, va, source, kSlabSize);
    return rc;
}

// Route 2 (libnx's JitType_CodeMemory): the pages lent to a shadow in the
// code region, which is then mapped read-write at the window address.
Result MapThroughShadow(uintptr_t va, uintptr_t source) {
    virtmemLock();
    void* shadow = virtmemFindCodeMemory(kSlabSize, 0);
    Result rc = shadow != nullptr
                    ? svcMapProcessCodeMemory(gProcess, reinterpret_cast<u64>(shadow), source,
                                              kSlabSize)
                    : MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    virtmemUnlock();
    if (R_FAILED(rc)) return rc;
    rc = svcMapProcessMemory(reinterpret_cast<void*>(va), gProcess,
                             reinterpret_cast<u64>(shadow), kSlabSize);
    if (R_FAILED(rc)) {
        svcUnmapProcessCodeMemory(gProcess, reinterpret_cast<u64>(shadow), source, kSlabSize);
    }
    return rc;
}
#endif

// Under gLock. Never unmapped: the slabs stay for the process's lifetime.
bool PlatformMapSlab(WindowSlot& slot, size_t index) {
    const uintptr_t va = slot.Base.load(std::memory_order_relaxed) + index * kSlabSize;
    if (gSlabsMapped >= gFailSlabsAfter) {
        SetReason(slot, "slab 0x%llx refused (test)",
                  static_cast<unsigned long long>(index * kSlabSize));
        return false;
    }
#if defined(__SWITCH__)
    // 2 MiB aligned, so the kernel can use a block where the physical pages
    // line up too; whole pages of its own (newlib's headers sit outside).
    void* source = memalign(kSlabSize, kSlabSize);
    if (source == nullptr) {
        SetReason(slot, "no heap for slab 0x%llx", static_cast<unsigned long long>(index * kSlabSize));
        return false;
    }
    const uintptr_t from = reinterpret_cast<uintptr_t>(source);
    // The route of the first slab sticks (both windows): once the kernel
    // refused the direct mapping, every slab goes through a shadow.
    const bool tryDirect = std::strcmp(gRoute, "shadow") != 0;
    const Result direct = tryDirect ? MapDirect(va, from)
                                    : MAKERESULT(Module_Libnx, LibnxError_NotFound);
    if (R_SUCCEEDED(direct)) {
        if (*gRoute == '\0') gRoute = "direct";
    } else {
        const Result shadow = MapThroughShadow(va, from);
        if (R_FAILED(shadow)) {
            std::free(source);
            std::snprintf(slot.Reason, sizeof(slot.Reason),
                          "slab 0x%llx not mapped: direct rc=0x%x, shadow rc=0x%x",
                          static_cast<unsigned long long>(index * kSlabSize),
                          static_cast<unsigned>(direct), static_cast<unsigned>(shadow));
            return false;
        }
        if (*gRoute == '\0') gRoute = "shadow";
    }
    // The heap lent to the kernel cannot go back to hbloader: every exit
    // ends the application through AM (as oot3d_switch_code_pages.cpp does).
    __nx_applet_exit_mode = 1;
    return true;
#elif defined(OOT3D_GUEST_WINDOW_HOST_MMAP)
    void* mapped = mmap(reinterpret_cast<void*>(va), kSlabSize, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    if (mapped != reinterpret_cast<void*>(va)) {
        SetReason(slot, "mmap of slab 0x%llx failed",
                  static_cast<unsigned long long>(index * kSlabSize));
        return false;
    }
    return true;
#else
    static_cast<void>(va);
    return false;
#endif
}

// ---- state ------------------------------------------------------------------

// Under gLock, with the module on: reserves the slot once. True while it
// takes placements.
bool ReserveLocked(WindowSlot& slot) {
    if (slot.Reserved) return slot.Accepting.load(std::memory_order_acquire);
    slot.Reserved = true;
    if (!PlatformReserve(slot)) return false;
    // Before the base is published: no placement can be armed yet.
    slot.Reason[0] = '\0';
    const uintptr_t base = (slot.Reservation + kSlabSize - 1U) & ~(uintptr_t{kSlabSize} - 1U);
    slot.Base.store(base, std::memory_order_release);
    slot.Accepting.store(true, std::memory_order_release);
    return true;
}

// Under gLock. Window 0 is reserved at once, window 1 at its first claim.
void StartLocked(Mode mode) {
    gRequested = mode != Mode::Off;
    if (mode == Mode::Off) {
        gState.store(State::Off, std::memory_order_release);
        return;
    }
    if (!gHooked.load(std::memory_order_acquire)) {
        SetReasonAll("allocator hook not linked");
        gState.store(State::Off, std::memory_order_release);
        return;
    }
    gVerify.store(mode == Mode::Verify, std::memory_order_relaxed);
    for (size_t index = 1; index < kWindowCount; ++index) SetReason(gWindows[index], "not claimed");
    gState.store(State::On, std::memory_order_release);
    ReserveLocked(gWindows[0]);
}

// The module started (configuration read, window 0 reserved); true when it
// is on.
bool Started() {
    if (gState.load(std::memory_order_acquire) == State::Unstarted) [[unlikely]] {
        const std::lock_guard<Lock> lock(gLock);
        if (gState.load(std::memory_order_acquire) == State::Unstarted) {
            Mode mode = Mode::Off;
            ReadMode(mode);
            StartLocked(mode);
        }
    }
    return gState.load(std::memory_order_acquire) == State::On;
}

// Under gLock: a live buffer already covers part of the range.
bool Overlaps(uintptr_t begin, size_t size) noexcept {
    for (size_t index = 0; index < gPlacementCount; ++index) {
        const Placement& placement = gPlacements[index];
        if (begin < placement.Begin + placement.Size && placement.Begin < begin + size) return true;
    }
    return false;
}

// Under gLock: maps every slab of [address, address + size) in the slot.
bool Commit(WindowSlot& slot, uint32_t address, size_t size) {
    const size_t first = address / kSlabSize;
    const size_t last = static_cast<size_t>((uint64_t{address} + size - 1U) / kSlabSize);
    for (size_t index = first; index <= last; ++index) {
        if (SlabMapped(slot, index)) continue;
        if (!PlatformMapSlab(slot, index)) {
            // Any refused mapping: no new placement in this window from here
            // on (regions already placed stay valid memory).
            slot.Accepting.store(false, std::memory_order_release);
            return false;
        }
        slot.SlabMapped[index / 64U] |= uint64_t{1} << (index % 64U);
        ++slot.Slabs;
        ++gSlabsMapped;
    }
    return true;
}

// Under gLock.
Placement* FindPlacement(uintptr_t begin) noexcept {
    for (size_t index = 0; index < gPlacementCount; ++index) {
        if (gPlacements[index].Begin == begin) return &gPlacements[index];
    }
    return nullptr;
}

void RemovePlacementLocked(Placement* placement) noexcept {
    WindowSlot& slot = gWindows[placement->Window];
    slot.RegionBytes -= placement->Size;
    --slot.Regions;
    slot.Live.fetch_sub(1U, std::memory_order_relaxed);
    *placement = gPlacements[--gPlacementCount];
}

} // namespace

Mode ParseMode(std::string_view text) noexcept {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
    if (text == "0" || text == "off") return Mode::Off;
    if (text == "verify") return Mode::Verify;
    return Mode::On;
}

Status CurrentStatus(size_t window) {
    const std::lock_guard<Lock> lock(gLock);
    Status status;
    if (window >= kWindowCount) return status;
    const WindowSlot& slot = gWindows[window];
    status.Window = window;
    status.Requested = gRequested;
    status.On = slot.Accepting.load(std::memory_order_acquire);
    status.Verify = gVerify.load(std::memory_order_relaxed);
    status.Base = slot.Base.load(std::memory_order_relaxed);
    status.Regions = slot.Regions;
    status.RegionBytes = slot.RegionBytes;
    status.Slabs = slot.Slabs;
    status.Conflicts = slot.Conflicts.load(std::memory_order_relaxed);
    status.Misses = slot.Misses.load(std::memory_order_relaxed);
    status.Placed = slot.Placed.load(std::memory_order_relaxed);
    status.ShadowChecks = gShadowChecks.load(std::memory_order_relaxed);
    status.ShadowMismatches = gShadowMismatches.load(std::memory_order_relaxed);
    status.Route = gRoute;
    status.Reason = slot.Reason;
    return status;
}

std::string FormatStatus(const Status& status) {
    char name[32] = "fastmem_window";
    if (status.Window != 0U) std::snprintf(name, sizeof(name), "fastmem_window_%zu", status.Window + 1U);
    char text[512];
    if (!status.On) {
        std::snprintf(text, sizeof(text), "%s: off (%s)", name,
                      status.Reason.empty() ? "not started" : status.Reason.c_str());
        std::string line = text;
        if (status.Regions != 0U) {
            std::snprintf(text, sizeof(text), " regions_in_window=%zu slabs=%zu", status.Regions,
                          status.Slabs);
            line += text;
        }
        return line;
    }
    std::snprintf(text, sizeof(text),
                  "%s: on base=0x%llx regions=%zu mapped_kb=%zu slabs=%zu "
                  "region_kb=%zu route=%s",
                  name, static_cast<unsigned long long>(status.Base), status.Regions,
                  status.Slabs * (kSlabSize / 1024U), status.Slabs, status.RegionBytes / 1024U,
                  status.Route);
    std::string line = text;
    if (status.Conflicts != 0U || status.Misses != 0U) {
        std::snprintf(text, sizeof(text), " conflicts=%llu misses=%llu",
                      static_cast<unsigned long long>(status.Conflicts),
                      static_cast<unsigned long long>(status.Misses));
        line += text;
    }
    if (status.Verify) {
        std::snprintf(text, sizeof(text), " verify checks=%llu mismatches=%llu",
                      static_cast<unsigned long long>(status.ShadowChecks),
                      static_cast<unsigned long long>(status.ShadowMismatches));
        line += text;
    }
    return line;
}

bool Accepting() {
    Started();
    return gWindows[0].Accepting.load(std::memory_order_acquire);
}

bool Claim(const void* memory, size_t window) {
    if (window >= kWindowCount || !Started()) return false;
    WindowSlot& slot = gWindows[window];
    if (window != 0U) {
        const std::lock_guard<Lock> lock(gLock);
        ReserveLocked(slot);
    }
    slot.Owner.store(memory, std::memory_order_release);
    return slot.Accepting.load(std::memory_order_acquire);
}

bool IsOwner(const void* memory) noexcept {
    return WindowOf(memory) != kWindowCount;
}

bool ClaimIfVacant(const void* memory) {
    if (!Accepting()) return false;
    WindowSlot& slot = gWindows[0];
    if (slot.Owner.load(std::memory_order_acquire) == nullptr ||
        slot.Live.load(std::memory_order_acquire) == 0U) {
        slot.Owner.store(memory, std::memory_order_release);
    }
    return IsOwner(memory);
}

size_t LivePlacements() noexcept {
    size_t live = 0;
    for (const WindowSlot& slot : gWindows) live += slot.Live.load(std::memory_order_acquire);
    return live;
}

uint8_t* Base(size_t window) noexcept {
    return window < kWindowCount
               ? reinterpret_cast<uint8_t*>(gWindows[window].Base.load(std::memory_order_acquire))
               : nullptr;
}

uint8_t* BaseOf(const void* memory) noexcept {
    return Base(WindowOf(memory));
}

uint8_t* HomeBase(const uint8_t* data, uint32_t address) noexcept {
    for (const WindowSlot& slot : gWindows) {
        const uintptr_t base = slot.Base.load(std::memory_order_acquire);
        if (base != 0U && reinterpret_cast<uintptr_t>(data) == base + address)
            return reinterpret_cast<uint8_t*>(base);
    }
    return nullptr;
}

bool Reserve(const void* owner, std::vector<uint8_t>& bytes, uint32_t address, size_t size) {
    const size_t window = WindowOf(owner);
    if (window == kWindowCount || size == 0U || bytes.capacity() != 0U ||
        uint64_t{address} + size > kGuestSpan) {
        return false;
    }
    WindowSlot& slot = gWindows[window];
    if (!slot.Accepting.load(std::memory_order_acquire)) return false;
    const std::lock_guard<Lock> reserve(gReserveLock);
    uintptr_t target = 0;
    {
        const std::lock_guard<Lock> lock(gLock);
        if (!slot.Accepting.load(std::memory_order_acquire)) return false;
        target = slot.Base.load(std::memory_order_relaxed) + address;
        if (Overlaps(target, size) || gPlacementCount == kMaxPlacements) {
            slot.Conflicts.fetch_add(1U, std::memory_order_relaxed);
            return false;
        }
        if (!Commit(slot, address, size)) return false;
        gPlacements[gPlacementCount++] = {target, size, window};
        slot.Placed.fetch_add(1U, std::memory_order_relaxed);
        slot.RegionBytes += size;
        ++slot.Regions;
        slot.Live.fetch_add(1U, std::memory_order_release);
    }
    gArmedThread.store(ThreadToken(), std::memory_order_relaxed);
    gArmedSize.store(size, std::memory_order_relaxed);
    gArmedTarget.store(target, std::memory_order_release);
    try {
        bytes.reserve(size);
    } catch (...) {
        gArmedTarget.store(0, std::memory_order_release);
        const std::lock_guard<Lock> lock(gLock);
        if (Placement* placement = FindPlacement(target)) RemovePlacementLocked(placement);
        throw;
    }
    const uintptr_t left = gArmedTarget.exchange(0, std::memory_order_acq_rel);
    if (reinterpret_cast<uintptr_t>(bytes.data()) == target) return true;
    // The allocation did not go through the hook (an allocator path the
    // wrappers do not see): it stays an ordinary heap buffer, released here.
    slot.Misses.fetch_add(1U, std::memory_order_relaxed);
    std::vector<uint8_t>().swap(bytes);
    if (left != 0U) {
        const std::lock_guard<Lock> lock(gLock);
        if (Placement* placement = FindPlacement(target)) RemovePlacementLocked(placement);
    }
    return false;
}

bool Verifying() noexcept {
    return gVerify.load(std::memory_order_relaxed);
}

void CountShadowCheck(uint64_t mismatches) noexcept {
    gShadowChecks.fetch_add(1U, std::memory_order_relaxed);
    if (mismatches != 0U) gShadowMismatches.fetch_add(mismatches, std::memory_order_relaxed);
}

void MarkAllocatorHooked() noexcept {
    gHooked.store(true, std::memory_order_release);
}

void* TakePlacement(size_t size) noexcept {
    // The armed target is read first: libnx and newlib allocate before
    // thread-local storage exists, and nothing is armed then.
    if (gArmedTarget.load(std::memory_order_acquire) == 0U) [[likely]] return nullptr;
    if (gArmedSize.load(std::memory_order_relaxed) != size ||
        gArmedThread.load(std::memory_order_relaxed) != ThreadToken()) {
        return nullptr;
    }
    return reinterpret_cast<void*>(gArmedTarget.exchange(0, std::memory_order_acq_rel));
}

bool Contains(const void* pointer) noexcept {
    const uintptr_t address = reinterpret_cast<uintptr_t>(pointer);
    for (const WindowSlot& slot : gWindows) {
        const uintptr_t base = slot.Base.load(std::memory_order_acquire);
        if (base != 0U && address >= base && address - base < kGuestSpan) return true;
    }
    return false;
}

void ReleaseAllocation(void* pointer) noexcept {
    const std::lock_guard<Lock> lock(gLock);
    if (Placement* placement = FindPlacement(reinterpret_cast<uintptr_t>(pointer))) {
        RemovePlacementLocked(placement);
    }
}

size_t AllocationSize(const void* pointer) noexcept {
    const std::lock_guard<Lock> lock(gLock);
    const Placement* placement = FindPlacement(reinterpret_cast<uintptr_t>(pointer));
    return placement != nullptr ? placement->Size : 0U;
}

bool ResetForTesting(Mode mode, size_t failSlabsAfter) {
#if defined(OOT3D_GUEST_WINDOW_HOST_MMAP)
    const std::lock_guard<Lock> lock(gLock);
    if (gPlacementCount != 0U) return false;
    for (WindowSlot& slot : gWindows) {
        slot.Accepting.store(false, std::memory_order_release);
        slot.Base.store(0, std::memory_order_release);
        PlatformReleaseReservation(slot);
        slot.Owner.store(nullptr, std::memory_order_release);
        std::memset(slot.SlabMapped, 0, sizeof(slot.SlabMapped));
        slot.Reserved = false;
        slot.Slabs = slot.Regions = slot.RegionBytes = 0;
        slot.Conflicts = slot.Misses = slot.Placed = 0;
    }
    gSlabsMapped = 0;
    gFailSlabsAfter = failSlabsAfter;
    gShadowChecks = gShadowMismatches = 0;
    gRoute = "";
    SetReasonAll(mode == Mode::Off ? "off for this test" : "");
    StartLocked(mode);
    return mode == Mode::Off || gWindows[0].Accepting.load(std::memory_order_acquire);
#else
    static_cast<void>(mode);
    static_cast<void>(failSlabsAfter);
    return false;
#endif
}

} // namespace Oot3dNativeGame::GuestWindow
