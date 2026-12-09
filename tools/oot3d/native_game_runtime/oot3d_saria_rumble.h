// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Controller rumble, ported from SariaUI's rumble.h, rumble_hooks.h and
// fishing_rumble.h (tgacquin/oot3d-sariaui
// 40703bf5, GPL-2.0-or-later): zeldaret/oot's player rumble requests (bonks,
// blocked and rebounding hits, wall hits, arrows, the hookshot, landings,
// shocks, the Shard of Agony, bomb blasts, the hammer and hookshot sounds,
// damage) and the fishing pond's, each an envelope (amplitude, hold, decay in
// 60 Hz retraces) mixed as N64 sys_rumble.c does, sent to the Switch
// controllers' motors with libnx HID vibration (Pro Controller, Joy-Con; a
// Switch Lite has none). L3+R3 > Controls > Rumble (P1 and P2)
// (config/saria_rumble, retained setting); off, nothing is requested or sent.
//
// SariaUI replaces one instruction per site; 13 of its 22 sites are past the
// start of their block in the EUR code, so each is hooked at its block start
// (all existing block starts, no observed site): every one of those blocks is
// straight-line up to the site, so the values the site reads are computed
// from the block-start state (a register the block sets first: the value it
// stores, the literal it loads). Damage uses the damage multiplier's hook
// (Health_ChangeBy's entry).

#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace Oot3dNativeGame {

inline constexpr const char *kSariaRumbleConfigName = "saria_rumble";
inline bool ReadSariaRumble(const std::filesystem::path &config) {
  std::error_code error;
  return std::filesystem::exists(config / kSariaRumbleConfigName, error);
}
inline bool SaveSariaRumble(const std::filesystem::path &config, bool on) {
  std::error_code error;
  if (!on) {
    std::filesystem::remove(config / kSariaRumbleConfigName, error);
    return !error;
  }
  std::filesystem::create_directories(config, error);
  std::ofstream file(config / kSariaRumbleConfigName, std::ios::trunc);
  return static_cast<bool>(file);
}
// The live setting (the settings panel writes it; the hooks and the output
// read it).
inline std::atomic<bool> &SariaRumbleEnabled() {
  static std::atomic<bool> enabled{false};
  return enabled;
}

namespace SariaRumble {

using U32 = std::uint32_t;
using Clock = std::chrono::steady_clock;

// Set once by the launch configuration; both guest instances observe it.
inline std::atomic<bool> &WallImpactDiagnosticsEnabled() {
  static std::atomic<bool> enabled{false};
  return enabled;
}
struct WallImpactWindow {
  std::uint64_t Count = 0U, FirstUs = 0U, LastUs = 0U;
};

struct Cue {
  int Amplitude = 0, Hold = 0, Decay = 1;
};

struct Envelope {
  int Amplitude = 0, Hold = 0, Decay = 1;
  Clock::time_point Start{};
  int Sample(Clock::time_point now) const {
    const double ticks = std::chrono::duration<double>(now - Start).count() * 60.0;
    return int(std::clamp(Amplitude - std::max(0.0, ticks - Hold) * Decay, 0.0, double(Amplitude)));
  }
};

// rumble.h Mixer: up to 16 requests, the strongest wins; an override (the
// fishing rod's) replaces the previous override.
class Mixer {
public:
  void Clear() { *this = {}; }
  void Override(Cue cue, Clock::time_point now) {
    if (cue.Amplitude <= 0 || cue.Decay <= 0) return;
    mOverride = {std::clamp(cue.Amplitude, 0, 255), std::clamp(cue.Hold, 0, 255), std::clamp(cue.Decay, 1, 255), now};
  }
  void Request(Cue cue, Clock::time_point now) {
    if (cue.Amplitude <= 0 || cue.Decay <= 0) return;
    auto slot = std::min_element(mEnvelopes.begin(), mEnvelopes.end(),
                                 [now](const auto &a, const auto &b) { return a.Sample(now) < b.Sample(now); });
    if (slot->Sample(now) > cue.Amplitude) return;
    *slot = {std::clamp(cue.Amplitude, 0, 255), std::clamp(cue.Hold, 0, 255), std::clamp(cue.Decay, 1, 255), now};
  }
  // 0..255.
  int Sample(Clock::time_point now) const {
    int amplitude = 0;
    for (const auto &e : mEnvelopes) amplitude = std::max(amplitude, e.Sample(now));
    if (const int o = mOverride.Sample(now); o > 0) amplitude = o;
    return amplitude;
  }

private:
  std::array<Envelope, 16> mEnvelopes{};
  Envelope mOverride{};
};

inline Cue BombExplosion(float distance) {
  if (!std::isfinite(distance) || distance < 0.0F || distance >= 1000.0F) return {0, 20, 150};
  return {255 - int(distance) * 255 / 1000, 20, 150};
}

// The hooks (EUR block starts) and the two words each starts with.
enum Event : unsigned {
  Bonk, Sound, Shield, MeleeBounce, MeleeWall, Projectile, Hookshot, LandDamage, Land, Shock, ShardPulse,
  BombExplode, ShardSound, FishBite, LoachBite, FishHook, FishStruggle, FishJump, FishEscape, FishCatch,
  FishWarning, FishDiscovery, EventCount
};
struct Site {
  U32 Pc, Word, Following;
};
inline constexpr std::array<Site, EventCount> kSites{{
    {0x00492CB8U, 0xE5D40002U, 0xE59F11A8U}, // bonk (Player, after the roll's wall test)
    {0x0036F59CU, 0xE59F302CU, 0xE59F202CU}, // player sound request (callers below)
    {0x00132FA0U, 0xE1A00004U, 0xEB08A8CAU}, // the shield took a hit
    {0x002B9930U, 0xED9F0A4CU, 0xE2845A02U}, // melee rebound (site 0x002B9940)
    {0x002BA158U, 0xED9F0A92U, 0xED850A87U}, // melee hit scenery (site 0x002BA15C)
    {0x0033632CU, 0xE59F0054U, 0xEDDF0A15U}, // projectile released (site 0x00336364)
    {0x00488B2CU, 0xED848A1CU, 0xE1D413F4U}, // hookshot travels (site 0x00488B34)
    {0x002BC550U, 0xE5D40002U, 0xE5981004U}, // damaging landing (impact table in r8)
    {0x002BC5DCU, 0xE1A00004U, 0xEB023DD5U}, // landing (fall distance in r6)
    {0x0035D4C0U, 0xE59F0278U, 0xEDC49A1BU}, // electric shock (site 0x0035D4D8)
    {0x00252574U, 0xEDC90ACEU, 0xE5D40002U}, // Shard of Agony pulse (site 0x00252578)
    {0x001D58F4U, 0xE3A0000FU, 0xE1C471BCU}, // a bomb explodes (site 0x001D590C)
    {0x00252584U, 0xE5950734U, 0xE3500000U}, // Shard sound and icon
    {0x001FB8DCU, 0xEE000A10U, 0xE59A1000U}, // fish bite (site 0x001FB8E0, timer r0)
    {0x001FBB50U, 0xE1C802BCU, 0xE3A00064U}, // loach bite (site 0x001FBB54)
    {0x001FBCC4U, 0xE1C792BEU, 0xE5D401A8U}, // hooked (site 0x001FBCEC, strength s0)
    {0x001FBDD8U, 0xED940A81U, 0xE51F1564U}, // struggle (site 0x001FBDDC)
    {0x001FBF64U, 0xE59A0000U, 0xE51F7A48U}, // jump
    {0x001FC740U, 0xE59F0400U, 0xE3A0100AU}, // escape (site 0x001FC744)
    {0x001FC838U, 0xE3A00006U, 0xE1C50BB0U}, // catch
    {0x003B678CU, 0xE3A0000BU, 0xE5C40009U}, // leaving with the rod
    {0x003B6400U, 0xE3A00000U, 0xE5C40001U}, // sinking lure found (site 0x003B6410)
}};
inline constexpr U32 kShardSoundSkipPc = 0x0025259CU;
inline constexpr U32 kHealthChangePc = 0x00352DBCU; // Health_ChangeBy (the damage multiplier's hook)
inline constexpr U32 kSave = 0x00587958U, kPlayPointer = 0x005043E0U, kFishingGlobals = 0x0053142CU;
inline constexpr U32 kBombExplodeAction = 0x003C4438U, kBombLiteral = 0x001D5A7CU;
inline constexpr U32 kFishHookLiteral = 0x001FBEC8U;

inline std::optional<unsigned> EventAt(U32 pc) {
  for (unsigned i = 0; i < kSites.size(); ++i)
    if (kSites[i].Pc == pc) return i;
  return std::nullopt;
}
inline bool IsHookPc(U32 pc) { return pc == kHealthChangePc || EventAt(pc).has_value(); }
// The gates (Health_ChangeBy's is the damage multiplier's).
inline constexpr std::array<U32, EventCount> kHookPcs = [] {
  std::array<U32, EventCount> pcs{};
  for (unsigned i = 0; i < EventCount; ++i) pcs[i] = kSites[i].Pc;
  return pcs;
}();

// rumble_hooks.h SoundCue: the hookshot back in Link's hand, the hammer on
// a wall or the ground, freezing.
inline std::optional<Cue> SoundCue(U32 caller, U32 sound) {
  if (sound == 0x0100011AU && (caller == 0x001EBD6CU || caller == 0x002093E0U || caller == 0x00488A78U))
    return Cue{255, 10, 250};
  if (sound == 0x010000FCU && (caller == 0x002B9E98U || caller == 0x004C2FFCU)) return Cue{255, 20, 150};
  if (sound == 0x01000075U && caller == 0x0035D448U) return Cue{255, 10, 40};
  return std::nullopt;
}

template <typename M> std::optional<U32> Read(M &m, U32 at) {
  U32 v = 0U;
  if (!m.Read32(at, &v)) return std::nullopt;
  return v;
}
template <typename M> unsigned Byte(M &m, U32 at) { return (Read(m, at & ~3U).value_or(0U) >> ((at & 3U) * 8U)) & 255U; }
inline bool Pointer(U32 address, U32 bytes) {
  return address >= 0x00100000U && (address & 3U) == 0U && address <= 0x3FFFFFFFU - bytes;
}

// fishing_rumble.h EventCue.
inline Cue FishBiteCue(bool sinking, unsigned timer) { return {sinking ? 60 : 180, int(timer * 3U), 10}; }

struct Request {
  Cue Value;
  bool Override = false;
  Event Kind = EventCount;
};

// The cue the event at `event`'s block start asks for (nothing: none).
template <typename M>
std::optional<Request> EventCue(M &m, const oot3d::recomp::a32::GuestState &s, Event event) {
  const auto player = [&](U32 actor, Cue cue) -> std::optional<Request> {
    if (!Pointer(actor, 0x1ACU) || Byte(m, actor + 2U) != 2U) return std::nullopt;
    return Request{cue, false, event};
  };
  const auto &r = s.r;
  switch (event) {
  case Bonk: return player(r[4], {255, 20, 150});
  case Sound:
    if (const auto cue = SoundCue(r[14], r[1])) return player(r[0], *cue);
    return std::nullopt;
  case Shield:
  case MeleeBounce:
  case MeleeWall: return player(r[4], {180, 20, 100});
  case Projectile: {
    // Released (the owner's +0x224), not just drawn: arrows hit harder.
    if (Read(m, r[4] + 0x224U).value_or(0U) == 0U) return std::nullopt;
    const unsigned item = Byte(m, r[6] + 0x1A9U);
    return player(r[6], item == 16U || item == 17U ? Cue{255, 20, 150} : Cue{150, 10, 150});
  }
  case Hookshot: return player(r[4], {100, 2, 100});
  case LandDamage: {
    const auto entry = Read(m, r[8]);
    if (!entry) return std::nullopt;
    return player(r[4], {int((*entry >> 8) & 255U), int((*entry >> 16) & 255U), int(*entry >> 24)});
  }
  case Land:
    if (r[6] > 200U && r[6] < 400U) return player(r[4], {255, 25, 255});
    return std::nullopt;
  case Shock: return player(r[4], {255, 80, 150});
  case ShardPulse: return player(r[4], {120, 20, 10});
  case BombExplode: {
    // The block stores r7 to +0x1C first and the action literal before the
    // site: those are the values the site sees.
    const U32 actor = r[4];
    if (!Pointer(actor, 0x294U) || (Read(m, actor).value_or(0U) & 0xFFFFFFU) != 0x030010U || (r[7] & 0xFFFFU) != 1U ||
        Read(m, kBombLiteral) != kBombExplodeAction)
      return std::nullopt;
    const auto distance = Read(m, actor + 0x98U);
    if (!distance) return std::nullopt;
    return Request{BombExplosion(std::bit_cast<float>(*distance)), false, event};
  }
  case ShardSound: return std::nullopt;
  default: break;
  }
  // The fishing pond (scene 73).
  const U32 play = Read(m, kPlayPointer).value_or(0U), actor = r[4];
  if (!Pointer(play, 0x108U) || (Read(m, play + 0x104U).value_or(0U) & 0xFFFFU) != 73U) return std::nullopt;
  if (event == FishWarning || event == FishDiscovery)
    return actor == kFishingGlobals ? std::optional<Request>{Request{{150, 10, 10}, true, event}} : std::nullopt;
  if (!Pointer(actor, 0x208U) || (Read(m, actor).value_or(0U) & 0xFFFFU) != 0xFEU) return std::nullopt;
  const float length = std::bit_cast<float>(Read(m, actor + 0x204U).value_or(0U));
  if (!std::isfinite(length) || length <= 0.0F || length > 300.0F) return std::nullopt;
  const bool sinking = Byte(m, kFishingGlobals + 0x16U) == 2U;
  const auto fish = [&](Cue cue) { return std::optional<Request>{Request{cue, true, event}}; };
  switch (event) {
  case FishBite: return r[0] >= 10U && r[0] <= 79U ? fish(FishBiteCue(sinking, r[0])) : std::nullopt;
  case LoachBite: return fish(FishBiteCue(sinking, 30U));
  case FishHook: {
    // The block computes the site's s0: 120 + length x (s20 or s28).
    const float base = std::bit_cast<float>(Read(m, kFishHookLiteral).value_or(0U));
    const float factor = std::bit_cast<float>(Byte(m, actor + 0x1A8U) == 1U ? s.vfp[20] : s.vfp[28]);
    const float strength = base + length * factor;
    if (!std::isfinite(strength) || strength <= 0.0F) return std::nullopt;
    return fish({int(std::clamp(strength, 0.0F, 255.0F)), 120, 5});
  }
  case FishStruggle: {
    if (r[7] != 7U && r[7] != 15U) return std::nullopt;
    int amplitude = length >= 70 ? 255 : length >= 60 ? 230 : length >= 50 ? 200 : length >= 40 ? 170 : 140;
    U32 seed = Read(m, actor + 0x1B4U).value_or(0U) ^ actor;
    seed ^= seed >> 16, seed *= 0x7FEB352DU, seed ^= seed >> 15;
    return fish({r[7] == 15U ? amplitude * 3 / 4 : amplitude, 10 + int(seed % 5U), 5});
  }
  case FishJump: return fish({length >= 60 ? 255 : length >= 50 ? 200 : 180, 90, 2});
  case FishEscape:
  case FishCatch: return fish({1, 3, 1});
  default: return std::nullopt;
  }
}

inline const char *EventName(Event event) {
  static constexpr std::array<const char *, EventCount + 1U> kNames{
      "bonk", "sound", "shield", "melee rebound", "melee wall", "projectile", "hookshot", "damaging landing",
      "landing", "shock", "shard", "bomb", "shard sound", "fish bite", "loach bite", "fish hooked",
      "fish struggle", "fish jump", "fish escape", "fish catch", "rod warning", "lure found", "damage"};
  return kNames[std::min<unsigned>(event, EventCount)];
}

// The hooks and the mixer of one instance (player 1's on the game thread,
// player 2's on its instance's thread, reading its own guest memory); the
// output samples on the game thread (Present): the lock covers the mixer.
class Runtime {
public:
  template <typename M> bool CodeMatches(M &m) {
    if (mCode == 0) {
      mCode = 1;
      for (const auto &site : kSites)
        if (Read(m, site.Pc) != site.Word || Read(m, site.Pc + 4U) != site.Following) mCode = -1;
      if (Read(m, 0x0036F5D0U) != 0x0054AC24U || Read(m, kBombLiteral) != kBombExplodeAction ||
          Read(m, kFishHookLiteral) != 0x42F00000U)
        mCode = -1;
    }
    return mCode > 0;
  }
  bool CodeDiffers() const noexcept { return mCode < 0; }

  // At a hook pc, before its block: the pc to leave the compiled graph at
  // (the Shard's sound and icon skipped while rumble is on), or nothing.
  template <typename M>
  std::optional<U32> Execute(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    const bool rumble = SariaRumbleEnabled().load(std::memory_order_relaxed);
    const bool impact = pc == kSites[MeleeWall].Pc &&
        WallImpactDiagnosticsEnabled().load(std::memory_order_relaxed);
    if ((!rumble && !impact) || !CodeMatches(m)) return std::nullopt;
    if (impact) {
      if (const auto request = EventCue(m, state, MeleeWall)) {
        {
          std::lock_guard lock{mMutex};
          const auto now = static_cast<std::uint64_t>(
              std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count());
          if (mWallImpacts.Count++ == 0U) mWallImpacts.FirstUs = now;
          mWallImpacts.LastUs = now;
        }
        if (rumble) Add(*request);
      }
      return std::nullopt;
    }
    if (pc == kHealthChangePc) {
      // rumble.h Damage: hits of a quarter heart or more while alive.
      const auto change = static_cast<std::int32_t>(state.r[1]);
      const unsigned health = Read(m, kSave + 0x44U).value_or(0U) & 0xFFFFU;
      if (health != 0U && change <= -4)
        Add({{change <= -20 ? 180 : 120, 20, change <= -20 ? 100 : 10}, false, EventCount});
      return std::nullopt;
    }
    const auto event = EventAt(pc);
    if (!event) return std::nullopt;
    if (*event == ShardSound) return compiled ? std::optional<U32>{kShardSoundSkipPc} : std::nullopt;
    if (const auto request = EventCue(m, state, static_cast<Event>(*event))) Add(*request);
    return std::nullopt;
  }

  void Add(const Request &request) {
    std::lock_guard lock{mMutex};
    const auto now = Clock::now();
    if (request.Override) mMixer.Override(request.Value, now);
    else mMixer.Request(request.Value, now);
    mRequests.fetch_add(1U, std::memory_order_relaxed);
    mLast = request;
  }
  // 0..255 now (0 while off).
  int Sample() {
    std::lock_guard lock{mMutex};
    if (!SariaRumbleEnabled().load(std::memory_order_relaxed)) {
      mMixer.Clear();
      return 0;
    }
    return mMixer.Sample(Clock::now());
  }
  std::uint64_t Requests() const noexcept { return mRequests.load(std::memory_order_relaxed); }
  std::optional<Request> TakeLast() {
    std::lock_guard lock{mMutex};
    auto last = mLast;
    mLast.reset();
    return last;
  }
  WallImpactWindow TakeWallImpacts() {
    std::lock_guard lock{mMutex};
    const auto impacts = mWallImpacts;
    mWallImpacts = {};
    return impacts;
  }
  void Reset() {
    std::lock_guard lock{mMutex};
    mMixer.Clear();
  }

private:
  std::mutex mMutex;
  Mixer mMixer;
  std::atomic<std::uint64_t> mRequests{0U};
  std::optional<Request> mLast;
  WallImpactWindow mWallImpacts;
  int mCode = 0;
};

// The vibration devices of one player's controllers (`controllers`, bit n:
// controller n + 1; player 1's: the drop-in's choice,
// SplitScreenJoin::PlayerOneRumbleControllers, with the console's own
// Joy-Cons (`handheld`); player 2's: its controller alone,
// SplitScreenJoin::PlayerTwoRumbleControllers): each as a Pro Controller, a
// Joy-Con pair (or one side of it in dual assignment) and a lone Joy-Con in
// single assignment (one motor), whichever is connected answers. Never
// another controller: neither player's controller shakes with the other's
// events. Npad and Style are libnx's HidNpadIdType and HidNpadStyleTag values.
struct VibrationDevice {
  std::uint32_t Npad = 0U;
  std::uint32_t Style = 0U;
  int Motors = 0;
  bool operator==(const VibrationDevice &) const = default;
};
inline constexpr std::uint32_t kVibrationNpadHandheld = 0x20U;
inline constexpr std::uint32_t kVibrationStyleFullKey = 1U << 0U;
inline constexpr std::uint32_t kVibrationStyleHandheld = 1U << 1U;
inline constexpr std::uint32_t kVibrationStyleJoyDual = 1U << 2U;
inline constexpr std::uint32_t kVibrationStyleJoyLeft = 1U << 3U;
inline constexpr std::uint32_t kVibrationStyleJoyRight = 1U << 4U;
inline std::vector<VibrationDevice> VibrationDevices(std::uint8_t controllers, bool handheld) {
  std::vector<VibrationDevice> devices;
  if (handheld) devices.push_back({kVibrationNpadHandheld, kVibrationStyleHandheld, 2});
  for (std::uint32_t npad = 0U; npad < 8U; ++npad) {
    if ((controllers & (1U << npad)) == 0U) continue;
    devices.push_back({npad, kVibrationStyleFullKey, 2});
    devices.push_back({npad, kVibrationStyleJoyDual, 2});
    devices.push_back({npad, kVibrationStyleJoyLeft, 1});
    devices.push_back({npad, kVibrationStyleJoyRight, 1});
  }
  return devices;
}

// The motors of one player (oot3d_saria_rumble_output.cpp): libnx HID
// vibration on the Switch (VibrationDevices), at 160/320 Hz with SariaUI's
// amplitude; elsewhere the same devices, counted as sent. Sends only changes.
class Output {
public:
  // Player 1's (with the handheld) or player 2's (its controller alone).
  explicit Output(unsigned player) : mPlayer(player) {}
  // `amplitude` 0..255 to the player's `controllers` (as VibrationDevices);
  // a change of controllers stops the previous ones' motors and sets up the
  // new ones' (none: nothing more is sent). A line for the log when the
  // motors were set up or refused, else empty.
  std::string Present(int amplitude, std::uint8_t controllers);
  std::uint64_t Sends() const noexcept { return mSends; }
  // The amplitude last sent (-1: none since the controllers last changed).
  int Amplitude() const noexcept { return mLast; }
  // The controllers the motors were last set up for, and their devices.
  std::uint8_t Controllers() const noexcept { return mControllers; }
  std::vector<VibrationDevice> Targets() const {
    std::vector<VibrationDevice> targets;
    for (const auto &device : mDevices) targets.push_back(device.Target);
    return targets;
  }

private:
  struct Device {
    VibrationDevice Target;
    std::array<std::uint32_t, 2> Handles{};
  };
  unsigned mPlayer = 1U;
  int mLast = -1;
  bool mInitialized = false;
  std::uint8_t mControllers = 0U;
  std::vector<Device> mDevices;
  std::uint64_t mSends = 0U;
};

} // namespace SariaRumble
} // namespace Oot3dNativeGame
