// SaltyNX's shared page and NX-FPS block (Switch). See the header.
//
// Port protocol (masagrator/SaltyNX saltysd_core, command numbers stable
// since 0.7): the named port "SaltySD" takes ONE session at a time, so the
// session is closed before returning; command 7 hands over the shared page's
// handle (the process id is sent with the request), command 6 reserves bytes
// in it and answers the offset, command 0 ends the session. The page is
// mapped with Perm_Rw. If the port does not exist (SaltyNX not installed)
// nothing else happens - that is the whole failure mode.
//
// Session room: a homebrew NRO's resource limit can be tight (hbloader gives
// the process its pool), and libnx holds one session for the name service.
// When no session is free, raise the process' own session cap (SVC 0x7E;
// asked for only when the NPDM hints it, a forbidden SVC would kill the
// process); otherwise release the name-service session for the attempt and
// bring it back after: the shared-memory handle stays ours regardless.
#if defined(__SWITCH__)
#include "fast/backends/gfx_deko3d_saltynx.h"
#include "fast/backends/gfx_deko3d_device.h"

#include <switch.h>

namespace Fast::Deko3d {
namespace {

Result ReserveBytes(Service* service, uint64_t bytes, uint64_t* offset) {
    return serviceDispatchInOut(service, 6, bytes, *offset, .in_send_pid = true);
}

Result TakePageHandle(Service* service, Handle* out) {
    return serviceDispatch(service, 7, .in_send_pid = true,
                           .out_handle_attrs = {SfOutHandleAttr_HipcCopy}, .out_handles = out);
}

void EndSession(Service* service) {
    const uint64_t zero = 0;
    serviceDispatchIn(service, 0, zero, .in_send_pid = true);
}

// Free room for one more port session, if the cap is the tight part.
// Returns whether a session may be attempted at all, and whether the name
// service had to be released (the caller restores it).
bool MakeSessionRoom(bool& releasedSm) {
    releasedSm = false;
    u64 raw = 0;
    if (R_FAILED(svcGetInfo(&raw, InfoType_ResourceLimit, INVALID_HANDLE, 0)) &&
        R_FAILED(svcGetInfo(&raw, InfoType_ResourceLimit, CUR_PROCESS_HANDLE, 0))) {
        return true; // unknown: try anyway
    }
    const Handle limit = static_cast<Handle>(raw);
    auto room = [limit]() {
        s64 now = 0, cap = 0;
        if (R_FAILED(svcGetResourceLimitCurrentValue(&now, limit, LimitableResource_Sessions)) ||
            R_FAILED(svcGetResourceLimitLimitValue(&cap, limit, LimitableResource_Sessions))) {
            return true;
        }
        return now < cap;
    };
    if (!room()) {
        if (envIsSyscallHinted(0x7E)) { // svcSetResourceLimitLimitValue
            s64 cap = 0;
            svcGetResourceLimitLimitValue(&cap, limit, LimitableResource_Sessions);
            if (R_SUCCEEDED(svcSetResourceLimitLimitValue(limit, LimitableResource_Sessions,
                                                          static_cast<u64>(cap + 4)))) {
                Log("saltynx: session cap raised %lld -> %lld", static_cast<long long>(cap),
                    static_cast<long long>(cap + 4));
            }
        }
    }
    bool can = room();
    // Still tight: the name service session is the usual holder in a
    // homebrew process. smExit closes it only if this process initialized
    // it (libnx counts), and the attempt restores it right away: the
    // shared-memory handle outlives the session.
    if (!can) {
        smExit();
        if (room()) {
            releasedSm = true;
            can = true;
            Log("saltynx: the name service session released for the attempt");
        } else {
            smInitialize(); // it did not close: restore the count
        }
    }
    svcCloseHandle(limit);
    return can;
}

} // namespace

void SaltynxLink::Start() {
    const uint64_t hz = armGetSystemTickFreq();
    const uint64_t tick = armGetSystemTick();
    if (!TryAttach(tick, hz) && !mPortMissingLogged) {
        // One line per boot kind: the retry loop stays quiet after this.
        mPortMissingLogged = true;
        Log("saltynx: no SaltySD port in reach (SaltyNX not installed, or not up yet); "
            "the overlays show no frame rate for this game");
    }
}

bool SaltynxLink::TryAttach(uint64_t tick, uint64_t hz) {
    if (mFps.BlockValid()) {
        return true;
    }
    mFps.Detach();
    bool releasedSm = false;
    struct RestoreSm {
        bool& active;
        ~RestoreSm() {
            if (active) smInitialize();
        }
    } restore{releasedSm};
    if (!MakeSessionRoom(releasedSm)) {
        return false;
    }
    Handle port = INVALID_HANDLE;
    const Result connected = svcConnectToNamedPort(&port, "SaltySD");
    if (R_FAILED(connected)) {
        return false;
    }
    Service service{};
    service.session = port;
    bool attached = false;
    if (!mMapped) {
        Handle remote = INVALID_HANDLE;
        if (R_SUCCEEDED(TakePageHandle(&service, &remote))) {
            SharedMemory page{};
            shmemLoadRemote(&page, remote, kNxFpsPageBytes, Perm_Rw);
            if (R_SUCCEEDED(shmemMap(&page))) {
                mPage = static_cast<uint8_t*>(shmemGetAddr(&page));
                mMapped = true;
            } else {
                svcCloseHandle(remote);
            }
        }
    }
    if (mMapped) {
        const uint8_t* found = SaltynxFps::FindBlock(mPage, kNxFpsPageBytes);
        uint8_t* block = const_cast<uint8_t*>(found);
        if (block == nullptr) {
            uint64_t offset = 0;
            if (R_SUCCEEDED(ReserveBytes(&service, kNxFpsReserveBytes, &offset)) &&
                offset + sizeof(NxFpsBlock) <= kNxFpsPageBytes) {
                block = mPage + offset;
                std::memset(block, 0, sizeof(NxFpsBlock));
                const uint32_t magic = kNxFpsMagic;
                std::memcpy(block, &magic, sizeof(magic));
                Log("saltynx: NX-FPS block created at +0x%llx of the shared page",
                    static_cast<unsigned long long>(offset));
            }
        } else {
            Log("saltynx: an earlier NX-FPS block reused at +0x%llx",
                static_cast<unsigned long long>(block - mPage));
        }
        if (block != nullptr) {
            mFps.Attach(block, tick, hz);
            attached = true;
            Log("saltynx: overlays get the frame rate (API NVN, page %p)", static_cast<void*>(mPage));
        }
    }
    EndSession(&service);
    svcCloseHandle(port); // one session at a time: the overlays need it back
    return attached;
}

void SaltynxLink::NotePresent(uint32_t width, uint32_t height) {
    const uint64_t hz = armGetSystemTickFreq();
    const uint64_t tick = armGetSystemTick();
    if (mFps.BlockValid()) {
        mFps.Present(width, height, tick, hz);
        return;
    }
    if (mFps.Attached()) {
        mFps.Detach(); // the page is shared: the magic went (another client)
    }
    // No block yet (the overlay or SaltyNX came up late): retry once a
    // second while the window is open.
    if (mTries < kTryCap && tick >= mNextTry) {
        ++mTries;
        mNextTry = tick + hz;
        if (!TryAttach(tick, hz) && mTries == kTryCap) {
            Log("saltynx: no NX-FPS block after the first minute: not trying further");
        }
    }
}

void SaltynxLink::Shutdown() noexcept {
    mFps.Detach();
    // The shared page stays mapped until the process exits (right after):
    // the kernel reclaims the mapping with the process.
    mMapped = false;
    mPage = nullptr;
}

} // namespace Fast::Deko3d
#endif
