#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Oot3dNativeGame {

enum class NativeA32IpcService : uint8_t {
    Unknown, Other, Srv, FsUser, RomFsFile, SavedataFile, Gsp, Dsp, Hid, Apt, Cfg, Ndm, Y2r
};

inline constexpr NativeA32IpcService ClassifyNativeA32IpcService(std::string_view session) noexcept {
    using S = NativeA32IpcService;
    if (session == "client_session:gsp::Gpu") return S::Gsp;
    if (session == "client_session:dsp::DSP") return S::Dsp;
    if (session == "client_session:hid:USER") return S::Hid;
    if (session == "client_session:file:romfs") return S::RomFsFile;
    if (session == "client_session:file:savedata") return S::SavedataFile;
    if (session == "client_session:fs:USER") return S::FsUser;
    if (session == "client_session:srv:") return S::Srv;
    if (session == "client_session:APT:A" || session == "client_session:APT:U") return S::Apt;
    if (session == "client_session:cfg:u") return S::Cfg;
    if (session == "client_session:ndm:u") return S::Ndm;
    if (session == "client_session:y2r:u") return S::Y2r;
    return session.starts_with("client_session:") ? S::Other : S::Unknown;
}

struct NativeA32IpcKey {
    NativeA32IpcService Service = NativeA32IpcService::Unknown;
    uint32_t Command = UINT32_MAX; // Original request header, before the service writes its response.
    uint32_t Thread = 0;
    bool operator==(const NativeA32IpcKey&) const = default;
};

struct NativeA32IpcCounters {
    uint64_t Calls = 0;
    uint64_t Ticks = 0;
    uint64_t MaxTicks = 0;
    void Add(uint64_t ticks) noexcept {
        ++Calls;
        Ticks += ticks;
        if (ticks > MaxTicks) MaxTicks = ticks;
    }
};

// Game-thread dispatch only, like guest_kernel's per-immediate totals.
// Fixed storage and bounded probing: no allocation or variable event strings per IPC.
// A full table retains every call/time in Overflow, rather than silently dropping it.
struct NativeA32IpcProfile {
    static constexpr size_t Capacity = 64;
    struct Entry {
        NativeA32IpcKey Key;
        NativeA32IpcCounters Counters;
    };
    std::array<Entry, Capacity> Entries{};
    NativeA32IpcCounters Overflow;

    void Record(const NativeA32IpcKey& key, uint64_t ticks) noexcept {
        const uint32_t hash = (key.Command ^ (key.Command >> 16U)) * 0x9E3779B1U ^
                              key.Thread * 0x85EBCA77U ^
                              static_cast<uint32_t>(key.Service) * 0xC2B2AE3DU;
        for (size_t probe = 0; probe < Capacity; ++probe) {
            auto& entry = Entries[(hash + probe) & (Capacity - 1U)];
            if (entry.Counters.Calls == 0U) {
                entry.Key = key;
                entry.Counters.Add(ticks);
                return;
            }
            if (entry.Key == key) {
                entry.Counters.Add(ticks);
                return;
            }
        }
        Overflow.Add(ticks);
    }
};

// Emits all nonempty groups, highest elapsed time first, then clears the window.
// Counts and elapsed ms are per host presentation; avg/max us are per call.
std::string TakeNativeA32IpcProfileLine(NativeA32IpcProfile& profile,
                                      uint64_t hostFrameCount, uint64_t windowHostFrames);

} // namespace Oot3dNativeGame
