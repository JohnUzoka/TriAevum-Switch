#pragma once

#include "oot3d_copied_enemy_low.h"
#include "oot3d_copied_enemy_high.h"
#include "oot3d_copied_enemy_boss.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Oot3dNativeGame::CopiedEnemyHits::Detail {
using State = oot3d::recomp::a32::GuestState;
inline constexpr std::size_t kActors = 512, kPending = 128, kDepth = 32, kLineage = 4;
inline constexpr std::uint32_t kOverlay = 0x50CD84, kSpawn = 0x3738D0;
inline constexpr std::uint32_t kOriginalCall = 0x461440, kAllocated = 0x373B54, kSpawnReturn = 0x3739E4;
inline constexpr std::uint32_t kChild = 0x36AA20, kChildReturn = 0x36AA64;
inline constexpr std::uint32_t kApply = 0x375EB8, kDamageOperand = 0x375EC0;

struct Area {
  std::uint16_t Scene = 0;
  std::uint8_t Room = 0, Quest = 0;
  std::uint32_t Setup = 0;
  bool operator==(const Area &) const = default;
};
struct View { Area Where; std::uint32_t Play = 0; bool Gameplay = false; };
struct ChildIdentity {
  std::uint32_t Site = 0, Slot = 0;
  std::uint16_t Spawn = 0, Params = 0;
  bool operator==(const ChildIdentity &) const = default;
};
struct Identity {
  Area Where;
  std::uint16_t Row = 0, RootSpawn = 0, RootParams = 0;
  std::uint8_t Depth = 0;
  std::array<ChildIdentity, kLineage> Children{};
  bool operator==(const Identity &) const = default;
  std::uint16_t Spawn() const { return Depth ? Children[Depth - 1].Spawn : RootSpawn; }
  std::uint16_t Params() const { return Depth ? Children[Depth - 1].Params : RootParams; }
};
inline bool Valid(const Identity &key) {
  if (key.Where.Scene >= 124 || key.Where.Room >= 64 || key.Where.Quest > 1 ||
      key.Row >= 255 || key.RootSpawn == 0 || key.RootSpawn >= 512 || key.Depth > kLineage) return false;
  for (std::size_t i = 0; i < kLineage; ++i) {
    const auto &child = key.Children[i];
    if (i < key.Depth) {
      if (child.Site == 0 || (child.Site & 3) != 0 || child.Slot == 0 || child.Spawn == 0 || child.Spawn >= 512) return false;
    } else if (child != ChildIdentity{}) return false;
  }
  return true;
}
enum class HitKind : std::uint8_t { Scalar = 1, Defeat = 2, Ordered = 3, Barinade = 4, BarinadeCommand = 5 };
struct Hit {
  Identity Key;
  std::uint32_t Site = 0;
  std::uint16_t Amount = 0;
  HitKind Kind = HitKind::Scalar;
  bool operator==(const Hit &) const = default;
};
inline bool Valid(const Hit &hit) {
  return Valid(hit.Key) && hit.Site != 0 && (hit.Site & 3) == 0 && hit.Amount > 0 && hit.Amount <= 255 &&
      hit.Kind >= HitKind::Scalar && hit.Kind <= HitKind::BarinadeCommand;
}
// Unique payload, version 1. Explicit little-endian fields; no host padding,
// addresses, HP snapshots, native registers or collision data cross the wire.
inline constexpr std::size_t kWireBytes = 80;
using Wire = std::array<std::uint8_t, kWireBytes>;
inline Wire Encode(const Hit &hit) {
  Wire bytes{}; std::size_t at = 0;
  const auto put = [&](std::uint32_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) bytes[at++] = static_cast<std::uint8_t>(value >> (8 * i));
  };
  put(0x4845434F, 4); put(1, 1); put(static_cast<std::uint8_t>(hit.Kind), 1);
  put(hit.Key.Where.Scene, 2); put(hit.Key.Where.Room, 1); put(hit.Key.Where.Quest, 1); put(hit.Key.Where.Setup, 4);
  put(hit.Key.Row, 2); put(hit.Key.RootSpawn, 2); put(hit.Key.RootParams, 2); put(hit.Key.Depth, 1); put(0, 1);
  for (const auto &child : hit.Key.Children) {
    put(child.Site, 4); put(child.Slot, 4); put(child.Spawn, 2); put(child.Params, 2);
  }
  put(hit.Site, 4); put(hit.Amount, 2); put(0, 4);
  return bytes;
}
inline std::optional<Hit> Decode(std::span<const std::uint8_t> bytes) {
  if (bytes.size() != kWireBytes) return {};
  std::size_t at = 0;
  const auto get = [&](unsigned width) {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < width; ++i) value |= std::uint32_t(bytes[at++]) << (8 * i);
    return value;
  };
  if (get(4) != 0x4845434F || get(1) != 1) return {};
  Hit hit; hit.Kind = static_cast<HitKind>(get(1));
  hit.Key.Where.Scene = static_cast<std::uint16_t>(get(2)); hit.Key.Where.Room = static_cast<std::uint8_t>(get(1));
  hit.Key.Where.Quest = static_cast<std::uint8_t>(get(1)); hit.Key.Where.Setup = get(4);
  hit.Key.Row = static_cast<std::uint16_t>(get(2)); hit.Key.RootSpawn = static_cast<std::uint16_t>(get(2));
  hit.Key.RootParams = static_cast<std::uint16_t>(get(2)); hit.Key.Depth = static_cast<std::uint8_t>(get(1));
  if (get(1) != 0) return {};
  for (auto &child : hit.Key.Children) {
    child.Site = get(4); child.Slot = get(4); child.Spawn = static_cast<std::uint16_t>(get(2)); child.Params = static_cast<std::uint16_t>(get(2));
  }
  hit.Site = get(4); hit.Amount = static_cast<std::uint16_t>(get(2));
  if (get(4) != 0 || !Valid(hit)) return {};
  return hit;
}

template <class T, std::size_t N> class Ring {
public:
  bool Push(const T &value) { if (mCount == N) return false; mValues[(mHead + mCount++) % N] = value; return true; }
  bool Pop(T &value) { if (mCount == 0) return false; value = mValues[mHead]; mHead = (mHead + 1) % N; --mCount; return true; }
  void Clear() { mHead = mCount = 0; }
private:
  std::array<T, N> mValues{};
  std::size_t mHead = 0, mCount = 0;
};
struct Call {
  std::uint32_t Entry = 0, EntryStack = 0, ReturnPc = 0;
  std::array<std::uint32_t, 4> R{};
  std::array<std::uint32_t, 32> S{};
  std::uint32_t VfpMask = 0;
  std::array<std::uint32_t, 16> Stack{};
  std::uint8_t StackCount = 0;
};
struct Memory {
  void *User = nullptr;
  bool (*Read)(void *, std::uint32_t, std::uint8_t, std::uint32_t &) = nullptr;
  bool (*Write)(void *, std::uint32_t, std::uint8_t, std::uint32_t) = nullptr;
  const std::uint8_t *(*ReadPointer)(void *, std::uint32_t, std::size_t) = nullptr;
  std::uint8_t *(*WritePointer)(void *, std::uint32_t, std::size_t) = nullptr;
  bool (*Invoke)(void *, Call &) = nullptr;
  void (*Applied)(void *, const Hit &, std::uint32_t, std::uint32_t, bool) = nullptr;
  bool Get(std::uint32_t address, std::uint32_t &value, std::uint8_t width = 4) const { return Read && Read(User, address, width, value); }
  bool Put(std::uint32_t address, std::uint32_t value, std::uint8_t width = 4) const { return Write && Write(User, address, width, value); }
  LowNative::Memory Low() const { return {User, ReadPointer}; }
  HighNative::Memory High() const {
    return {const_cast<Memory *>(this),
      [](void *p, std::uint32_t a, std::uint8_t *bytes, std::size_t count) {
        auto &m = *static_cast<Memory *>(p);
        for (std::size_t i = 0; i < count; ++i) { std::uint32_t v = 0; if (!m.Get(a + static_cast<std::uint32_t>(i), v, 1)) return false; bytes[i] = static_cast<std::uint8_t>(v); }
        return true;
      },
      [](void *p, std::uint32_t a, const std::uint8_t *bytes, std::size_t count) {
        auto &m = *static_cast<Memory *>(p);
        for (std::size_t i = 0; i < count; ++i) if (!m.Put(a + static_cast<std::uint32_t>(i), bytes[i], 1)) return false;
        return true;
      }};
  }
  BossNative::Memory Boss() const { return {User, Read, Write}; }
};
inline View CaptureView(const Memory &memory) {
  View view; std::uint32_t type = 0, scene = 0, room = 0, quest = 0;
  if (!memory.Get(0x5043E0, view.Play) || view.Play == 0 || !memory.Get(view.Play + 0x100, type, 1) || type != 3 ||
      !memory.Get(view.Play + 0x104, scene, 2) || !memory.Get(view.Play + 0x4C30, room, 1) ||
      !memory.Get(0x587966, quest, 1) || !memory.Get(0x588E40, view.Where.Setup) || scene >= 124 || room >= 64 || quest > 1) return {};
  view.Where.Scene = static_cast<std::uint16_t>(scene); view.Where.Room = static_cast<std::uint8_t>(room);
  view.Where.Quest = static_cast<std::uint8_t>(quest); view.Gameplay = true; return view;
}
struct Actor {
  Identity Key;
  std::uint32_t Address = 0, Play = 0, Profile = 0, Parent = 0;
  std::uint64_t Serial = 0;
  std::uint16_t PendingLocal = 0, PendingOther = 0, PendingTotal = 0, DeathAmount = 0;
  std::uint8_t Contacts = 0;
  bool RemoteOrigin = false, PlayerOrigin = false, SourceSeen = false, SourceAmbiguous = false, DeathPending = false, OneHitPlayerContact = false;
};
class Engine final {
public:
  void Reset() noexcept {
    mCount = mSpawnDepth = mChildDepth = mInitDepth = 0; mOriginal = {}; mOutgoing.Clear(); mIncoming.Clear();
    mCurrentActor = 0; mView = {}; mConnected = false; mDropped = 0;
  }
  void EndSession() noexcept {
    mConnected = false; mIncoming.Clear(); mOutgoing.Clear(); mDropped = 0;
    for (std::size_t i = 0; i < mCount; ++i) {
      auto &actor = mActors[i]; ClearSources(actor); actor.RemoteOrigin = false; actor.DeathPending = false;
    }
  }
  bool CaptureSafe() const noexcept { return !mReplaying; }
  void Connected(bool connected) noexcept {
    if (mConnected && !connected) { EndSession(); return; }
    mConnected = connected;
  }
  void Refresh(const Memory &memory) {
    const auto view = CaptureView(memory);
    if (mView.Gameplay && (!view.Gameplay || view.Play != mView.Play || view.Where.Scene != mView.Where.Scene ||
        view.Where.Quest != mView.Where.Quest || view.Where.Setup != mView.Where.Setup)) {
      mCount = mSpawnDepth = mChildDepth = mInitDepth = 0; mOriginal = {}; mIncoming.Clear(); mCurrentActor = 0;
    }
    if (mView.Gameplay && view.Gameplay && mView.Where.Room != view.Where.Room) {
      mIncoming.Clear();
      for (std::size_t i = 0; i < mCount; ++i) { mActors[i].DeathPending = false; ClearSources(mActors[i]); }
    }
    mView = view;
  }
  std::uint32_t Dropped() const { return mDropped; }
  const Actor *Find(std::uint32_t address) const {
    for (std::size_t i = 0; i < mCount; ++i) if (mActors[i].Address == address) return &mActors[i];
    return nullptr;
  }
  const Actor *Find(const Identity &key) const {
    if (!Valid(key)) return nullptr;
    const Actor *found = nullptr;
    for (std::size_t i = 0; i < mCount; ++i) if (mActors[i].Key == key) {
      if (found) return nullptr;
      found = &mActors[i];
    }
    return found;
  }
  bool Pop(Hit &hit) { return mOutgoing.Pop(hit); }
  bool Receive(const Hit &hit) {
    if (!mConnected || !Valid(hit) || !mView.Gameplay || hit.Key.Where != mView.Where) { Drop(); return false; }
    const auto *actor = Find(hit.Key);
    if (!actor || !Supported(*actor, hit) || !mIncoming.Push({hit, actor->Address, actor->Serial})) { Drop(); return false; }
    return true;
  }
  void ApplyPending(const Memory &memory) {
    for (std::size_t i = 0; i < mCount; ++i) if (mActors[i].DeathPending) {
      auto actor = mActors[i]; mActors[i].DeathPending = false;
      if (!mConnected || !mView.Gameplay || actor.Key.Where != mView.Where || !NativeValid(memory, actor)) continue;
      struct Scope { bool &Flag; explicit Scope(bool &flag) : Flag(flag) { Flag = true; } ~Scope() { Flag = false; } } replay(mReplaying);
      if (!Death(memory, actor, actor.DeathAmount)) Drop();
    }
    Pending pending;
    while (mIncoming.Pop(pending)) {
      const auto *actor = Find(pending.Address);
      if (!mConnected || !mView.Gameplay || !actor || actor->Serial != pending.Serial || actor->Key != pending.Value.Key ||
          actor->Key.Where != mView.Where || Find(actor->Key) != actor || !NativeValid(memory, *actor)) { Drop(); continue; }
      const auto copy = *actor;
      std::uint32_t before = 0, after = 0;
      const auto offset = copy.Key.Spawn() == 39 ? 0x764U : 0xB7U;
      const std::uint8_t width = copy.Key.Spawn() == 39 ? 2 : 1;
      memory.Get(copy.Address + offset, before, width);
      struct Scope { bool &Flag; explicit Scope(bool &flag) : Flag(flag) { Flag = true; } ~Scope() { Flag = false; } } replay(mReplaying);
      const bool applied = Apply(memory, copy, pending.Value);
      memory.Get(copy.Address + offset, after, width);
      if (!applied) Drop();
      if (memory.Applied) memory.Applied(memory.User, pending.Value, before, after, applied);
    }
  }
  std::optional<std::uint32_t> Hook(std::uint32_t pc, State &state, const Memory &memory) {
    state.r[15] = pc;
    Refresh(memory);
    if (const auto exit = ReplayHook(pc, state, memory)) return exit;
    Provenance(pc, state, memory);
    if (!mConnected || mReplaying || !mView.Gameplay) return {};
    ObserveHit(pc, state, memory);
    return {};
  }
  static std::vector<std::uint32_t> HookPcs();
private:
  struct Pending { Hit Value; std::uint32_t Address = 0; std::uint64_t Serial = 0; };
  struct SpawnFrame { Identity Key; std::uint32_t Stack = 0, Play = 0, Profile = 0, Parent = 0, Actor = 0; bool Proven = false, RemoteOrigin = false, PlayerOrigin = false; };
  struct Original { Identity Key; std::uint32_t Stack = 0, Play = 0; bool Ready = false; };
  struct ChildFrame { std::uint32_t Parent = 0, Play = 0, Stack = 0, Site = 0; };
  enum class Replay { None, Common, Low, High, Boss };
  std::array<Actor, kActors> mActors{};
  std::array<SpawnFrame, kDepth> mSpawns{};
  std::array<ChildFrame, kDepth> mChildren{};
  struct InitFrame { std::uint32_t Actor = 0, Stack = 0, ReturnPc = 0; };
  std::array<InitFrame, kDepth> mInitializers{};
  std::size_t mInitDepth = 0;
  std::size_t mCount = 0, mSpawnDepth = 0, mChildDepth = 0;
  Ring<Hit, kPending> mOutgoing;
  Ring<Pending, kPending> mIncoming;
  Original mOriginal;
  View mView;
  std::uint64_t mNextSerial = 0;
  std::uint32_t mCurrentActor = 0, mDropped = 0;
  bool mConnected = false, mReplaying = false;
  Replay mReplay = Replay::None;
  Call *mCall = nullptr;
  std::uint32_t mReplayActor = 0, mReplayPlay = 0, mReplayAmount = 0;
  const LowNative::Transition *mLowRecipe = nullptr;
  std::uint8_t mLowStep = 0;
  std::uint32_t mLowMarker = 0;
  HighNative::RemoteControl mHigh;
  const HighNative::Family *mHighFamily = nullptr;
  BossNative::Recipe mBoss;
  bool mGate = false, mExit = false, mOperand = false, mReturn = false, mFault = false, mDeferred = false;
  void Drop() { if (mDropped != UINT32_MAX) ++mDropped; }
  void Forget(std::uint32_t address) {
    if (mCurrentActor == address) mCurrentActor = 0;
    for (std::size_t i = 0; i < mCount; ++i) if (mActors[i].Address == address) { mActors[i] = mActors[--mCount]; return; }
  }
  bool Bind(const Memory &memory, SpawnFrame &frame, std::uint32_t address) {
    if (address == 0 || address > UINT32_MAX - 0x3000 || frame.Profile == 0 || frame.Key.Spawn() == 0) return false;
    std::uint32_t overlay = 0;
    if (!memory.Get(address + 0x144, overlay) || overlay != kOverlay + 32U * frame.Key.Spawn()) return false;
    if (const auto *old = Find(address)) return old->Key == frame.Key && frame.Actor == address;
    if (mCount == kActors || mNextSerial == UINT64_MAX) { Drop(); return false; }
    frame.Actor = address;
    mActors[mCount++] = {frame.Key, address, frame.Play, frame.Profile, frame.Parent, ++mNextSerial};
    mActors[mCount - 1].RemoteOrigin = frame.RemoteOrigin;
    mActors[mCount - 1].PlayerOrigin = frame.PlayerOrigin;
    return true;
  }
  static bool CallSite(const Memory &memory, std::uint32_t pc, std::uint32_t target) {
    std::uint32_t instruction = 0;
    if (!memory.Get(pc, instruction) || (instruction & 0x0F000000U) != 0x0B000000U) return false;
    const auto displacement = static_cast<std::int32_t>((instruction & 0xFFFFFFU) << 8U) >> 6U;
    return pc + 8U + static_cast<std::uint32_t>(displacement) == target;
  }
  void AcceptedSource(const Memory &memory, const State &state);
  static void ClearSources(Actor &actor) {
    actor.PendingLocal = actor.PendingOther = actor.PendingTotal = 0;
    actor.SourceSeen = actor.SourceAmbiguous = actor.OneHitPlayerContact = false; actor.Contacts = 0;
  }
  bool NativePlayer(const Memory &memory, std::uint32_t actor) const {
    std::uint32_t player = 0, id = 1, category = 0, overlay = 0, profile = 0;
    return actor != 0 && memory.Get(mView.Play + 0x20AC, player) && player == actor && memory.Get(actor,id,2) && id == 0 &&
        memory.Get(actor + 2,category,1) && category == 2 && memory.Get(actor + 0x144,overlay) && overlay == kOverlay &&
        memory.Get(overlay + 0x14,profile) && profile != 0;
  }
  // EUR AT-vs-AC filters collider+10 against AC+11 using mask38. Exact
  // PLAYER08 is proof; mixed flags (bombs use39) additionally require birth
  // inside the actual native Player update/init/explicit child-spawn scope.
  std::uint8_t Allegiance(const Memory &memory, std::uint32_t collider) const {
    std::uint32_t flags = 0, attacker = 0;
    if (!collider || !memory.Get(collider + 0x10,flags,1) || !memory.Get(collider,attacker) || !attacker) return 4;
    const auto *source = Find(attacker);
    if (source && source->RemoteOrigin) return 2;
    const auto type = flags & 0x38U;
    if (type == 8) return 1;
    if ((type & 8) && (NativePlayer(memory,attacker) || (source && source->PlayerOrigin))) return 1;
    return type == 0x10 ? 2 : 4;
  }
  static bool PlayerHitSite(std::uint32_t site) {
    // Native environmental/OC/debug defeat paths are not Link attacks.
    return site != 0x246F70 && site != 0x2672D4 && site != 0x3916FC && site != 0x3918CC && site != 0x29E878;
  }
  void RemoteDeath(std::uint32_t address, std::uint16_t amount, bool pending = false) {
    if (auto *actor = const_cast<Actor *>(Find(address))) { actor->RemoteOrigin = true; actor->DeathPending = pending; actor->DeathAmount = amount; }
  }
  void Provenance(std::uint32_t pc, const State &state, const Memory &memory);
  static bool NativeValid(const Memory &memory, const Actor &actor) {
    std::uint32_t overlay = 0, profile = 0, init = 0, update = 0;
    return actor.Address != 0 && actor.Address <= UINT32_MAX - 0x3000 && actor.Play != 0 &&
        memory.Get(actor.Address + 0x144, overlay) && overlay == kOverlay + 32U * actor.Key.Spawn() &&
        memory.Get(overlay + 0x14, profile) && profile == actor.Profile &&
        memory.Get(actor.Address + 0x134, init) && init == 0 && memory.Get(actor.Address + 0x13C, update) && update != 0;
  }
  bool BossBinding(const Memory &memory, const Actor &actor, BossNative::Binding &binding) const {
    std::uint32_t params = 0;
    if (!NativeValid(memory, actor) || !memory.Get(actor.Address + 0x1C, params, 2)) return false;
    binding = {actor.Address, actor.Play, actor.Profile, actor.Key.Spawn(), static_cast<std::uint16_t>(params), true, true};
    if (!BossNative::Bound(memory.Boss(), binding)) return false;
    const auto part = [&](std::uint32_t address, std::uint16_t spawn, std::uint16_t role) {
      const auto *candidate = Find(address); std::uint32_t actual = 0;
      return candidate && candidate->Play == actor.Play && candidate->Key.Spawn() == spawn && NativeValid(memory, *candidate) &&
          memory.Get(address + 0x1C, actual, 2) && actual == role;
    };
    std::uint32_t owner = 0, first = 0, second = 0, link = 0;
    if (binding.SpawnId == 220) {
      if (params != 2 || !memory.Get(0x5168D4, owner) || owner != actor.Address ||
          !memory.Get(0x5168CC, first) || !memory.Get(0x5168D0, second) || !part(first,220,0) || !part(second,220,1)) return false;
      return memory.Get(first + 0x124, link) && link == second && memory.Get(second + 0x124, link) && link == first;
    }
    if (binding.SpawnId == 233) {
      if (params != 0xFFFF || !memory.Get(0x5161A4, owner) || owner != actor.Address ||
          !memory.Get(0x516200, first) || !memory.Get(0x516204, second) || !part(first,233,0) || !part(second,233,1)) return false;
      return memory.Get(first + 0x128, link) && link == second && memory.Get(second + 0x128, link) && link == first;
    }
    if (binding.SpawnId == 196) return params == 0 && memory.Get(actor.Play + 0x7F64, owner) && owner == actor.Address &&
        memory.Get(actor.Play + 0x7F68, first) && part(first,196,100) && memory.Get(actor.Play + 0x7F6C, second) && (!second || part(second,196,100));
    if (binding.SpawnId == 162) {
      const auto *parent = Find(actor.Parent);
      return parent && parent->Key.Spawn() == 150 && NativeValid(memory, *parent) && memory.Get(actor.Address + 0x124, owner) && owner == actor.Parent;
    }
    if (binding.SpawnId == 186 && params != 0xFFFF) return params <= 19 && part(actor.Parent,186,0xFFFF);
    return true;
  }
  void Emit(const Actor *actor, std::uint32_t site, std::uint16_t amount, HitKind kind) {
    if (!actor || !Valid(actor->Key) || actor->Key.Where != mView.Where || Find(actor->Key) != actor || amount == 0 || amount > 255) { Drop(); return; }
    if (!PlayerHitSite(site)) return;
    if (site == 0x3B50E8 && !actor->OneHitPlayerContact) { Drop(); return; }
    if (actor->SourceAmbiguous) { Drop(); return; }
    if (actor->SourceSeen) {
      if (actor->PendingOther != 0) {
        if (actor->PendingLocal == 0) return;
        if (amount != actor->PendingLocal + actor->PendingOther) { Drop(); return; }
        amount = actor->PendingLocal;
      }
    } else if (actor->Contacts != 1) { Drop(); return; }
    if (!mOutgoing.Push({actor->Key, site, amount, kind})) Drop();
  }
  void ObserveHit(std::uint32_t pc, State &state, const Memory &memory);
  static bool Supported(const Actor &actor, const Hit &hit);
  bool Apply(const Memory &memory, const Actor &actor, const Hit &hit);
  bool Death(const Memory &memory, const Actor &actor, std::uint16_t amount);
  bool Execute(const Memory &memory, Call &call) {
    if (!memory.Invoke || mCall) return false;
    struct Scope { Call *&Current; explicit Scope(Call *&current, Call &call) : Current(current) { Current = &call; } ~Scope() { Current = nullptr; } } scope(mCall, call);
    return memory.Invoke(memory.User, call);
  }
  bool Common(const Memory &memory, const Actor &actor, std::uint16_t amount, std::uint32_t &remaining) {
    mReplay = Replay::Common; mReplayActor = actor.Address; mReplayAmount = amount; mOperand = mFault = false;
    Call call; call.Entry = kApply; call.R[0] = actor.Address;
    const bool returned = Execute(memory, call); mReplay = Replay::None;
    remaining = call.R[0]; return returned && mOperand && !mFault;
  }
  bool ExecuteBoss(const Memory &memory, const BossNative::Plan &plan) {
    if (plan.Result != BossNative::Status::Ready || plan.Native.Entry == 0) return false;
    if (plan.HealthWidth && !memory.Put(plan.HealthAddress, plan.HealthValue, plan.HealthWidth)) return false;
    mBoss = plan.Native; mReplay = Replay::Boss; mGate = mExit = mOperand = mReturn = mFault = mDeferred = false;
    Call call; call.Entry = mBoss.Entry; call.R = {mBoss.Actor, mBoss.Play, 0, 0};
    if (mBoss.Entry == 0x349270) call.R[2] = mBoss.R[2];
    if (!mBoss.InjectPc) {
      for (std::size_t i = 0; i < 4; ++i) if ((mBoss.GprMask & (1U << i)) != 0) call.R[i] = mBoss.R[i];
      call.S = mBoss.S; call.VfpMask = mBoss.VfpMask;
    }
    const bool returned = Execute(memory, call); mReplay = Replay::None;
    return returned && !mFault && (!mBoss.InjectPc || mGate) && (!mBoss.ExitAt || mExit) &&
        (!mBoss.OperandPc || mOperand) && (!mBoss.ReturnAt || mReturn);
  }
  std::optional<std::uint32_t> ReplayHook(std::uint32_t pc, State &state, const Memory &memory);
};

inline void Engine::Provenance(std::uint32_t pc, const State &state, const Memory &memory) {
  if (pc == 0x461784) mCurrentActor = state.r[4];
  if (pc == 0x4617B4) mCurrentActor = 0;
  if (pc == 0x2DA290) { Forget(state.r[4]); return; }
  if ((pc == 0x4A3338 || pc == 0x4615E4) && mInitDepth < kDepth)
    mInitializers[mInitDepth++] = {state.r[0],state.r[13],pc == 0x4A3338 ? 0x4A3340U : 0x4615ECU};
  if ((pc == 0x4A3340 || pc == 0x4615EC) && mInitDepth && mInitializers[mInitDepth - 1].Stack == state.r[13] && mInitializers[mInitDepth - 1].ReturnPc == pc) --mInitDepth;
  if (pc == 0x31B024) AcceptedSource(memory, state);
  if (pc == 0x319254) {
    // At the original selected-source STR: r1 AT collider, r2 AC element,
    // r12 AC collider. Summarize ALL contacts; never guess a last contributor.
    // Bits: player1 / other2 / unknown4. Native47C938 retires this period.
    std::uint32_t victim = 0;
    if (memory.Get(state.r[12],victim)) if (auto *actor = const_cast<Actor *>(Find(victim))) actor->Contacts |= Allegiance(memory,state.r[1]);
  }
  if (pc == 0x3B4FCC) if (auto *actor = const_cast<Actor *>(Find(state.r[0]))) {
    std::uint32_t oc = 0, ac = 0;
    actor->OneHitPlayerContact = memory.Get(actor->Address + 0x1BB,oc,1) && memory.Get(actor->Address + 0x1B9,ac,1) && !(oc & 1) && (ac & 2) && actor->Contacts == 1;
  }
  if (pc == 0x47C938 && state.r[0] >= 0xA0) if (auto *actor = const_cast<Actor *>(Find(state.r[0] - 0xA0))) {
    ClearSources(*actor);
  }
  if (pc == kOriginalCall) {
    mOriginal = {};
    std::uint32_t count = 0, table = 0, spawn = 0, params = 0;
    if (!mView.Gameplay || state.r[7] >= 255 || !memory.Get(mView.Play + 0x5C03, count, 1) || state.r[7] >= count ||
        !memory.Get(mView.Play + 0x5C10, table) || table > UINT32_MAX - 16U * count ||
        state.r[4] != table + 16U * state.r[7] || state.r[6] != state.r[4] + 16 ||
        !memory.Get(state.r[4], spawn, 2) || spawn != state.r[2] || spawn == 0 || spawn >= 512 ||
        !memory.Get(state.r[4] + 14, params, 2) || state.r[1] != mView.Play || !CallSite(memory, pc, kSpawn)) { Drop(); return; }
    mOriginal.Key.Where = mView.Where; mOriginal.Key.Row = static_cast<std::uint16_t>(state.r[7]);
    mOriginal.Key.RootSpawn = static_cast<std::uint16_t>(spawn); mOriginal.Key.RootParams = static_cast<std::uint16_t>(params);
    mOriginal.Stack = state.r[13]; mOriginal.Play = mView.Play; mOriginal.Ready = true;
  }
  if (pc == kChild) {
    if (mChildDepth == kDepth) { Drop(); return; }
    mChildren[mChildDepth++] = {state.r[1], state.r[2], state.r[13], state.r[14] - 4U};
  }
  if (pc == kSpawn) {
    if (mSpawnDepth == kDepth) { Drop(); return; }
    SpawnFrame frame; frame.Stack = state.r[13]; frame.Play = state.r[1];
    frame.Key.Where = mView.Where; frame.Key.Row = 0xFFFF; frame.Key.RootSpawn = static_cast<std::uint16_t>(state.r[2]);
    frame.RemoteOrigin = mReplaying;
    const auto cause = mInitDepth ? mInitializers[mInitDepth - 1].Actor : mCurrentActor;
    frame.PlayerOrigin = NativePlayer(memory,cause);
    if (const auto *owner = Find(cause)) { frame.RemoteOrigin = frame.RemoteOrigin || owner->RemoteOrigin; frame.PlayerOrigin = frame.PlayerOrigin || owner->PlayerOrigin; }
    std::uint32_t params = 0;
    if (mView.Gameplay && state.r[2] > 0 && state.r[2] < 512 && state.r[1] == mView.Play &&
        memory.Get(state.r[13] + 8, params) && memory.Get(kOverlay + state.r[2] * 32U + 0x14, frame.Profile) && frame.Profile != 0) {
      frame.Key.RootParams = static_cast<std::uint16_t>(params);
      if (mOriginal.Ready && mOriginal.Stack == state.r[13] && mOriginal.Play == state.r[1] &&
          mOriginal.Key.RootSpawn == state.r[2] && mOriginal.Key.RootParams == static_cast<std::uint16_t>(params)) {
        frame.Key = mOriginal.Key; frame.Proven = true;
      } else if (state.r[14] == 0x4522C4U) {
        // Initial room population (452240), unlike UpdateAll's later queue:
        // r4 is the original row, r5 the next row, r6 its index, r9 Play.
        // Read it at Actor_Spawn entry before its prologue overwrites them.
        std::uint32_t count = 0, table = 0, id = 0, originalParams = 0;
        if (state.r[9] == frame.Play && state.r[7] == frame.Play + 0x5000U &&
            state.r[0] == frame.Play + 0x208CU && CallSite(memory, 0x4522C0U, kSpawn) &&
            memory.Get(frame.Play + 0x5C03U, count, 1) && state.r[6] < count &&
            memory.Get(frame.Play + 0x5C10U, table) && table <= UINT32_MAX - 16U * count &&
            state.r[4] == table + 16U * state.r[6] && state.r[5] == state.r[4] + 16U &&
            memory.Get(state.r[4], id, 2) && id == state.r[2] &&
            memory.Get(state.r[4] + 14U, originalParams, 2) && originalParams == static_cast<std::uint16_t>(params)) {
          frame.Key.Row = static_cast<std::uint16_t>(state.r[6]); frame.Proven = true;
        } else Drop();
      } else {
        const Actor *parent = nullptr; std::uint32_t site = 0, slot = 1;
        if (state.r[14] == kChildReturn && mChildDepth) {
          const auto &child = mChildren[mChildDepth - 1];
          if (child.Play == state.r[1] && child.Stack == state.r[13] + 0x28 && state.r[4] == child.Parent && CallSite(memory, child.Site, kChild)) {
            frame.PlayerOrigin = frame.PlayerOrigin || NativePlayer(memory,child.Parent);
            parent = Find(child.Parent); site = child.Site;
            if (parent && parent->Key.Spawn() == 153 && state.r[2] == 171) {
              std::uint32_t encoding = 0;
              if (!memory.Get(parent->Address + 0xB7, encoding, 1) || encoding == 0) parent = nullptr;
              else { slot = encoding; if (site == 0x1B0290 || site == 0x1B04A4) site = 0x1B0290; else parent = nullptr; }
            }
          }
        } else {
          const auto caller = state.r[14] - 4U;
          if (state.r[2] == 142 && (caller == 0x22A604 || caller == 0x22A654)) {
            parent = Find(state.r[4]); site = caller; slot = caller == 0x22A604 ? 1 : 2;
            if (parent && parent->Key.Spawn() != 142) parent = nullptr;
          }
          struct ChildSite { std::uint32_t Pc; std::uint16_t Parent, Child; std::uint8_t ParentReg, OrdinalReg; std::uint32_t Slot; };
          constexpr ChildSite sites[] = {
            {0x26D354,145,145,4,255,1}, {0x26D38C,145,145,4,255,2}, {0x26D3C4,145,145,4,255,3},
            {0x16A220,53,53,6,8,0}, {0x24E1D4,53,53,4,255,1}, {0x364584,99,52,4,5,0}};
          for (const auto &child : sites) if (caller == child.Pc && state.r[2] == child.Child) {
            parent = Find(state.r[child.ParentReg]); site = caller;
            slot = child.OrdinalReg == 255 ? child.Slot : state.r[child.OrdinalReg] + 1;
            if (parent && parent->Key.Spawn() != child.Parent) parent = nullptr;
          }
          if (parent && !CallSite(memory, site, kSpawn)) parent = nullptr;
        }
        if (parent) { frame.RemoteOrigin = frame.RemoteOrigin || parent->RemoteOrigin; frame.PlayerOrigin = frame.PlayerOrigin || parent->PlayerOrigin; }
        if (parent && Valid(parent->Key) && parent->Play == frame.Play && parent->Key.Depth < kLineage && slot != 0) {
          frame.Key = parent->Key; frame.Key.Children[frame.Key.Depth++] = {site, slot, static_cast<std::uint16_t>(state.r[2]), static_cast<std::uint16_t>(params)};
          frame.Parent = parent->Address; frame.Proven = true;
        }
      }
    }
    mOriginal = {}; mSpawns[mSpawnDepth++] = frame;
  }
  if (pc == kAllocated && mSpawnDepth) {
    auto &frame = mSpawns[mSpawnDepth - 1];
    if (state.r[13] <= UINT32_MAX - 0x58 && frame.Stack == state.r[13] + 0x58) Bind(memory, frame, state.r[4]);
  }
  if (pc == kSpawnReturn && mSpawnDepth) {
    auto &frame = mSpawns[mSpawnDepth - 1];
    if (state.r[13] <= UINT32_MAX - 0x58 && frame.Stack == state.r[13] + 0x58) {
      if (state.r[0]) Bind(memory, frame, state.r[0]);
      --mSpawnDepth;
    }
  }
  if (pc == kChildReturn && mChildDepth && state.r[13] <= UINT32_MAX - 0x28 && mChildren[mChildDepth - 1].Stack == state.r[13] + 0x28) --mChildDepth;
}

inline void Engine::AcceptedSource(const Memory &memory, const State &state) {
  auto *victim = const_cast<Actor *>(Find(state.r[0]));
  if (!victim) return;
  std::uint32_t actor = 0, before = 0, collider = 0;
  if (!memory.Get(state.r[2], actor) || actor != victim->Address || !memory.Get(actor + 0xB8, before, 1) ||
      !memory.Get(state.r[3] + 0x1C, collider) || collider == 0 ||
      state.r[1] < before || state.r[1] - before > 255) { victim->SourceAmbiguous = true; Drop(); return; }
  if (!victim->SourceSeen) {
    victim->PendingLocal = 0; victim->PendingOther = static_cast<std::uint16_t>(before); victim->SourceSeen = true;
  } else if (victim->PendingTotal != before) victim->SourceAmbiguous = true;
  const auto amount = static_cast<std::uint16_t>(state.r[1] - before);
  if (Allegiance(memory,collider) == 1) victim->PendingLocal = static_cast<std::uint16_t>(std::min<unsigned>(256, victim->PendingLocal + amount));
  else victim->PendingOther = static_cast<std::uint16_t>(std::min<unsigned>(256, victim->PendingOther + amount));
  victim->PendingTotal = static_cast<std::uint16_t>(state.r[1] & 255U);
  if (victim->PendingLocal + victim->PendingOther > 255) victim->SourceAmbiguous = true;
}

inline bool Engine::Supported(const Actor &actor, const Hit &hit) {
  if (!PlayerHitSite(hit.Site)) return false;
  if (!Valid(hit) || actor.Key != hit.Key) return false;
  if (const auto *family = LowNative::Find(actor.Key.Spawn(), actor.Profile)) {
    if (hit.Kind == HitKind::Ordered) return family->SpawnId == 402 && hit.Amount == 1 && (hit.Site == 0x269C88 || hit.Site == 0x269D74);
    const auto kind = family->Type == LowNative::Kind::OneHit ? HitKind::Defeat : HitKind::Scalar;
    if (hit.Kind != kind) return false;
    for (const auto &site : LowNative::kDamageSites) if (site.Profile == actor.Profile && site.Pc == hit.Site) return true;
    return false;
  }
  if (const auto *family = HighNative::Find(actor.Key.Spawn()); family && family->Profile == actor.Profile) {
    for (const auto &site : HighNative::kDamageSites) if (site.SpawnId == family->SpawnId && site.Pc == hit.Site) {
      const auto kind = site.Type == HighNative::DamageKind::CommonApply || site.Type == HighNative::DamageKind::DecrementOne ? HitKind::Scalar : HitKind::Defeat;
      return hit.Kind == kind;
    }
    return false;
  }
  const auto *profile = BossNative::FindProfile(actor.Key.Spawn(), actor.Profile);
  if (!profile || profile->Kind == BossNative::Family::Inert) return false;
  if (hit.Site == BossNative::kBiriDeathEntry) return actor.Key.Spawn() == 186 && actor.Key.Params() >= 6 && actor.Key.Params() <= 15 && hit.Kind == HitKind::Defeat && hit.Amount == 1;
  if (hit.Site == 0x3960AC) return actor.Key.Spawn() == 186 && actor.Key.Params() == 0xFFFF && hit.Kind == HitKind::BarinadeCommand && hit.Amount == 1;
  for (const auto &site : BossNative::kAcceptedHooks) if (site.Kind == profile->Kind && site.Pc == hit.Site) {
    if (site.Event == BossNative::HookKind::FloorBarrier || site.Event == BossNative::HookKind::PhaseTransition) return false;
    const auto kind = site.Pc == 0x396E2C ? HitKind::Barinade :
        (site.Event == BossNative::HookKind::PartDeath || site.Event == BossNative::HookKind::ForceZero) ? HitKind::Defeat : HitKind::Scalar;
    return hit.Kind == kind;
  }
  return false;
}

inline void Engine::ObserveHit(std::uint32_t pc, State &state, const Memory &memory) {
  if (pc == kApply) {
    const auto *actor = Find(state.r[0]);
    if (!actor || !NativeValid(memory, *actor)) { Drop(); return; }
    bool accepted = false;
    for (const auto &site : LowNative::kDamageSites) if (site.Type == LowNative::DamageKind::CommonAccepted && site.Pc + 4 == state.r[14] && site.Profile == actor->Profile) accepted = true;
    for (const auto &site : HighNative::kDamageSites) if (site.Type == HighNative::DamageKind::CommonApply && site.Pc + 4 == state.r[14] && site.SpawnId == actor->Key.Spawn()) accepted = true;
    for (const auto &site : BossNative::kAcceptedHooks) if ((site.Pc == 0x29FA48 || site.Pc == 0x100A10 || site.Pc == 0x22F490) && site.Pc + 4 == state.r[14]) {
      BossNative::Binding binding;
      if (BossBinding(memory, *actor, binding) && BossNative::FindProfile(binding.SpawnId, binding.ProfileAddress)->Kind == site.Kind) accepted = true;
    }
    std::uint32_t amount = 0, hp = 0;
    if (accepted && memory.Get(actor->Address + 0xB8, amount, 1) && memory.Get(actor->Address + 0xB7, hp, 1) && amount && hp)
      Emit(actor, state.r[14] - 4, static_cast<std::uint16_t>(amount), HitKind::Scalar);
    return;
  }
  for (const auto &site : LowNative::kDamageSites) if (site.Pc == pc && site.Type != LowNative::DamageKind::CommonAccepted) {
    const auto *actor = Find(state.r[site.ActorRegister]);
    if (!actor || actor->Profile != site.Profile || !NativeValid(memory, *actor)) { Drop(); return; }
    const auto *family = LowNative::Find(actor->Key.Spawn(), actor->Profile);
    if (!family) return;
    const auto damage = LowNative::CaptureDamage(memory.Low(), *family, pc, state.r, false);
    if (damage) Emit(actor, pc, damage->Amount, family->Type == LowNative::Kind::OneHit ? HitKind::Defeat : HitKind::Scalar);
    return;
  }
  for (const auto &site : HighNative::kDamageSites) if (site.Pc == pc && site.Type != HighNative::DamageKind::CommonApply) {
    const auto *actor = Find(state.r[site.ActorRegister]);
    if (!actor || actor->Key.Spawn() != site.SpawnId || !NativeValid(memory, *actor)) { Drop(); return; }
    std::uint32_t address = 0, owner = 0; std::uint16_t amount = 0; HighNative::Frame frame(state);
    if (HighNative::AcceptedAmount(memory.High(), site, frame, address, owner, amount))
      Emit(actor, pc, amount, site.Type == HighNative::DamageKind::DecrementOne ? HitKind::Scalar : HitKind::Defeat);
    return;
  }
  if (pc == 0x269C88 || pc == 0x269D74) {
    const auto *actor = Find(state.r[4]);
    const auto *family = actor ? LowNative::Find(actor->Key.Spawn(), actor->Profile) : nullptr;
    if (family && LowNative::CaptureOrder(memory.Low(), *family, pc, state.r, false)) Emit(actor, pc, 1, HitKind::Ordered);
    return;
  }
  if (pc == BossNative::kBiriDeathEntry) {
    const auto *actor = Find(state.r[0]); BossNative::Binding binding;
    if (actor && BossBinding(memory, *actor, binding) && binding.SpawnId == 186 && binding.Params >= 6 && binding.Params <= 15 &&
        state.r[1] == binding.Play && (state.r[14] == 0x383F20 || state.r[14] == 0x384124)) Emit(actor, pc, 1, HitKind::Defeat);
    return;
  }
  if (pc == 0x3960AC) {
    const auto *actor = Find(state.r[5]); BossNative::Binding binding;
    if (actor && BossBinding(memory,*actor,binding) && binding.SpawnId == 186 && binding.Params == 0xFFFF && state.r[4] == BossNative::kBarinadeState) Emit(actor,pc,1,HitKind::BarinadeCommand);
    return;
  }
  for (const auto &hook : BossNative::kAcceptedHooks) if (hook.Pc == pc) {
    if (pc == 0x29FA48 || pc == 0x100A10 || pc == 0x22F490 || hook.Event == BossNative::HookKind::FloorBarrier || hook.Event == BossNative::HookKind::PhaseTransition) return;
    const Actor *actor = Find(state.r[hook.ActorReg]);
    if (pc == 0x20A850 || pc == 0x20AA94) actor = Find(state.r[4]);
    BossNative::Binding binding; BossNative::AcceptedFact fact;
    if (!actor || !BossBinding(memory, *actor, binding) || !BossNative::CaptureAccepted(memory.Boss(), binding, pc, state.r, state.cpsr, false, fact)) { Drop(); return; }
    if (!fact.Amount) return;
    Emit(actor, pc, fact.Amount, pc == 0x396E2C ? HitKind::Barinade :
        (fact.Event == BossNative::HookKind::PartDeath || fact.Event == BossNative::HookKind::ForceZero) ? HitKind::Defeat : HitKind::Scalar);
    return;
  }
}

inline bool Engine::Apply(const Memory &memory, const Actor &actor, const Hit &hit) {
  const auto *low = LowNative::Find(actor.Key.Spawn(), actor.Profile);
  const auto *high = HighNative::Find(actor.Key.Spawn());
  const auto *boss = BossNative::FindProfile(actor.Key.Spawn(), actor.Profile);
  if (low) {
    if (low->Type == LowNative::Kind::AttackEffect || low->Type == LowNative::Kind::NonlethalHazard || low->Type == LowNative::Kind::PresentationChild ||
        low->Type == LowNative::Kind::EncounterSpawner || low->Type == LowNative::Kind::PackedOwner) return false;
    if (!LowNative::Match(memory.Low(), *low, actor.Address)) return false;
    if ((low->SpawnId == 84 && actor.Key.Params() == 0) || (low->SpawnId == 96 && actor.Key.Params() == 10)) return false;
    if (low->SpawnId == 222) {
      std::uint32_t fragment = 0;
      if (static_cast<std::int16_t>(actor.Key.Params()) >= 3 || !memory.Get(actor.Address + 0xC48,fragment,1) || fragment != 0) return false;
    }
    for (const auto &recipe : LowNative::kTransitions) if (recipe.Profile == actor.Profile && LowNative::Load(memory.Low(), actor.Address + recipe.MarkerOffset, recipe.MarkerWidth) == recipe.MarkerValue) return true;
    for (const auto &setup : LowNative::kDirectSetups) if (setup.Profile == actor.Profile && LowNative::Load(memory.Low(), actor.Address + setup.MarkerOffset) == setup.MarkerValue) return true;
    if (low->SpawnId == 47 && LowNative::Load(memory.Low(), actor.Address + 0x498) == 0x104648) return true;
    if (hit.Kind == HitKind::Ordered) {
      std::uint32_t raw = 0;
      if (low->Type != LowNative::Kind::OrderedEncounter || actor.Key.Params() < 1 || actor.Key.Params() > 3 || !memory.Get(LowNative::kOrderedCounter, raw, 2)) return false;
      const LowNative::OrderedState before{static_cast<std::int16_t>(raw)};
      if (!LowNative::ValidOrder(before)) return false;
      const auto after = LowNative::AcceptedOrder(before, actor.Key.Params());
      if (!memory.Put(LowNative::kOrderedCounter, static_cast<std::uint16_t>(after.Counter), 2)) return false;
      return Death(memory, actor, hit.Amount);
    }
    if (low->Type == LowNative::Kind::OrderedEncounter) return false;
    if (low->Type == LowNative::Kind::OneHit) return hit.Kind == HitKind::Defeat && Death(memory, actor, hit.Amount);
    if (low->Type == LowNative::Kind::PackedPart) {
      std::uint32_t owner = 0, part = 0;
      const auto *parent = Find(actor.Parent);
      const auto *ownerFamily = parent ? LowNative::Find(parent->Key.Spawn(),parent->Profile) : nullptr;
      if (!ownerFamily || ownerFamily->SpawnId != 153 || !LowNative::Match(memory.Low(),*ownerFamily,parent->Address)) return false;
      if (!parent || parent->Key.Spawn() != 153 || !memory.Get(actor.Address + 0x124, owner) || owner != actor.Parent ||
          !memory.Get(owner + 0x128, part) || part != actor.Address) return false;
    }
    std::uint32_t hp = 0;
    if (!memory.Get(actor.Address + 0xB7, hp, 1) || hp == 0) return true;
    std::uint32_t after = 0;
    if (!Common(memory, actor, hit.Kind == HitKind::Defeat ? static_cast<std::uint16_t>(hp) : hit.Amount, after)) return false;
    return after != 0 || Death(memory, actor, hit.Amount);
  }
  if (high && high->Profile == actor.Profile) {
    if (!HighNative::Damageable(memory.High(), *high, actor.Address)) return false;
    if (HighNative::NativeDeathStarted(memory.High(), *high, actor.Address)) return true;
    if (HighNative::BinaryActor(memory.High(), *high, actor.Address)) return hit.Kind == HitKind::Defeat && Death(memory, actor, hit.Amount);
    std::uint32_t hp = 0, after = 0;
    if (!memory.Get(actor.Address + 0xB7, hp, 1) || hp == 0) return true;
    if (!Common(memory, actor, hit.Kind == HitKind::Defeat ? static_cast<std::uint16_t>(hp) : hit.Amount, after)) return false;
    return after != 0 || Death(memory, actor, hit.Amount);
  }
  if (!boss || boss->Kind == BossNative::Family::Inert) return false;
  BossNative::Binding binding;
  if (!BossBinding(memory, actor, binding)) return false;
  if (binding.SpawnId == 186) {
    if (binding.Params != 0xFFFF) {
      std::uint32_t action = 0;
      if (!memory.Get(actor.Address + 0xF90,action)) return false;
      if ((binding.Params <= 2 && action == 0x38C110) || (binding.Params >= 6 && binding.Params <= 15 && action == 0x384370)) return true;
      return hit.Kind == HitKind::Defeat && Death(memory, actor, hit.Amount);
    }
    if (hit.Kind == HitKind::BarinadeCommand) {
      std::uint32_t command = 0;
      if (!memory.Get(BossNative::kBarinadeState,command,1)) return false;
      return ExecuteBoss(memory,BossNative::PrepareBarinadeBodyCommand(memory.Boss(),binding,static_cast<std::uint8_t>(command),static_cast<std::uint8_t>(command + 1)));
    }
    if (hit.Kind != HitKind::Barinade) return false;
    BossNative::BarinadePhase before;
    if (!BossNative::ReadBarinadePhase(memory.Boss(), before) || before.Stage < 15 || before.Stage > 17) return false;
    auto after = before;
    auto slot = BossNative::SignedByte(static_cast<std::uint32_t>(before.Slot) - hit.Amount);
    if (slot <= 0) { ++after.Stage; slot = BossNative::SignedByte(static_cast<std::uint32_t>(slot + 3)); }
    after.Slot = static_cast<std::int16_t>(slot);
    if (after.Stage >= 18) RemoteDeath(actor.Address, hit.Amount);
    return ExecuteBoss(memory, BossNative::PrepareBarinadeDamage(memory.Boss(), binding, before, after, hit.Amount));
  }
  std::uint32_t address = actor.Address, hp = 0;
  if (binding.SpawnId == 162) {
    if (!memory.Get(actor.Address + 0x124, address) || address != actor.Parent) return false;
    const auto *parent = Find(address);
    if (!parent || parent->Key.Spawn() != 150 || !NativeValid(memory, *parent)) return false;
  }
  const std::uint32_t offset = binding.SpawnId == 39 ? 0x764 : 0xB7;
  const std::uint8_t width = binding.SpawnId == 39 ? 2 : 1;
  if (!memory.Get(address + offset, hp, width) || hp == 0) return true;
  if (binding.SpawnId == 275 && binding.Params == 0 && hp <= 10) return true;
  if ((width == 2 && hp >= 0x8000) || (width == 1 && hp >= 128)) return false;
  std::uint32_t after = hit.Kind == HitKind::Defeat || hp <= hit.Amount ? 0 : hp - hit.Amount;
  if (binding.SpawnId == 150) after = std::max(after, 2U);
  if (binding.SpawnId == 162 && hit.Site == 0x20A850) after = std::max(after, 1U);
  if (binding.SpawnId == 378 && (after == 0 && (hit.Amount < 2 || !BossNative::Equal(memory.Boss(), actor.Address + 0xA30, 1, 1)))) after = 1;
  if (binding.SpawnId == 220) {
    if (binding.Params != 2) return false;
    if (after == 0) {
      RemoteDeath(actor.Address, hit.Amount);
      return ExecuteBoss(memory, BossNative::PrepareDeath(memory.Boss(), binding, static_cast<std::uint16_t>(hp)));
    }
  }
  if (!memory.Put(address + offset, after, width)) return false;
  if (binding.SpawnId == 162 && hit.Site == 0x20A850) {
    const auto *parent = Find(address); BossNative::Binding flying;
    if (!parent || !BossBinding(memory, *parent, flying)) return false;
    if (BossNative::Equal(memory.Boss(), address + 0x93F, 1, 0) && !ExecuteBoss(memory, BossNative::PrepareVolvagiaArmorLoss(memory.Boss(), flying, static_cast<std::uint16_t>(after)))) return false;
  }
  if (binding.SpawnId == 378 && after <= 20 && BossNative::Equal(memory.Boss(), actor.Address + 0xA30, 1, 0))
    return ExecuteBoss(memory, BossNative::PrepareGanonFirstForm(memory.Boss(), binding, static_cast<std::uint16_t>(after)));
  if (binding.SpawnId == 275 && after <= 10) {
    if (binding.Params == 0) return ExecuteBoss(memory, BossNative::PrepareNabooruDefeat(memory.Boss(), binding, static_cast<std::uint16_t>(after)));
    if (BossNative::Equal(memory.Boss(), actor.Address + 0xE0F, 1, 0)) {
      if (!ExecuteBoss(memory, BossNative::PrepareIronArmorLoss(memory.Boss(), binding, static_cast<std::uint16_t>(after)))) return false;
    }
  }
  return after != 0 || Death(memory, actor, hit.Amount);
}

inline bool Engine::Death(const Memory &memory, const Actor &actor, std::uint16_t amount) {
  RemoteDeath(actor.Address, amount);
  if (const auto *family = LowNative::Find(actor.Key.Spawn(), actor.Profile)) {
    if (family->SpawnId == 45) {
      std::uint32_t element = 0;
      if (!memory.Get(actor.Address + 0x1C4,element) || !element || !memory.ReadPointer || !memory.ReadPointer(memory.User,element,0x16)) return false;
    }
    if (family->SpawnId == 47) {
      BossNative::Plan plan; plan.Result = BossNative::Status::Ready;
      auto &recipe = plan.Native; recipe.Entry = 0x1630A4; recipe.Actor = actor.Address; recipe.Play = actor.Play;
      recipe.InjectPc = 0x1630BC; recipe.ResumePc = 0x163210; recipe.ExitAt = 0x163220; recipe.ExitPc = 0x163414;
      recipe.FrameBytes = 72; recipe.LocalBytes = 12; recipe.GateActorRegister = 4; recipe.GatePlayRegister = 6;
      recipe.Reg(5, actor.Address + 0x500);
      return ExecuteBoss(memory, plan);
    }
    for (const auto &setup : LowNative::kDirectSetups) if (setup.Profile == actor.Profile) {
      if (setup.WaitOffset) {
        std::uint32_t timer = 0;
        if (!memory.Get(actor.Address + setup.WaitOffset, timer, 2)) return false;
        if (timer != 0) { RemoteDeath(actor.Address, amount, true); return true; }
      }
      Call call; call.Entry = setup.Entry; call.R = {actor.Address, 0, 0, 0};
      // These original setters own their own native wait timers. Never erase a
      // local timer to make a remotely copied death appear to have completed.
      if (!Execute(memory, call)) return false;
      return LowNative::Load(memory.Low(), actor.Address + setup.MarkerOffset) == setup.MarkerValue;
    }
    for (const auto &recipe : LowNative::kTransitions) if (recipe.Profile == actor.Profile) {
      mLowRecipe = &recipe; mLowStep = 0; mLowMarker = recipe.MarkerValue;
      mReplayActor = actor.Address; mReplayPlay = actor.Play; mReplay = Replay::Low; mFault = false;
      if (family->Type == LowNative::Kind::PackedPart) {
        std::uint32_t encoding = 0;
        if (!memory.Get(actor.Parent + 0xB7, encoding, 1)) { mReplay = Replay::None; return false; }
        mLowMarker = encoding > 8 ? 0 : 9;
      }
      Call call; call.Entry = recipe.Entry; call.R = {actor.Address, actor.Play, 0, 0};
      const bool returned = Execute(memory, call); mReplay = Replay::None;
      return returned && !mFault && mLowStep == recipe.Count;
    }
    return false;
  }
  if (const auto *family = HighNative::Find(actor.Key.Spawn()); family && family->Profile == actor.Profile) {
    const auto high = memory.High();
    const HighNative::Invoker invoke{const_cast<Memory *>(&memory), nullptr};
    struct Context { Engine *Self; const Memory *Mem; } context{this, &memory};
    auto native = invoke; native.Context = &context;
    native.Call = [](void *p, HighNative::NativeCall &call) {
      auto &context = *static_cast<Context *>(p); Call request; request.Entry = call.Entry; request.R = call.R;
      request.StackCount = call.StackWords; request.VfpMask = call.SUsed;
      for (std::size_t i = 0; i < call.S.size(); ++i) { request.S[i] = call.S[i]; request.Stack[i] = call.Stack[i]; }
      const bool returned = context.Self->Execute(*context.Mem, request); call.R = request.R; return returned;
    };
    const auto result = HighNative::EnterDeathUsingCalls(high, native, *family, actor.Address, actor.Play);
    if (result == HighNative::EnterResult::Entered || result == HighNative::EnterResult::AlreadyEntered) return true;
    if (result != HighNative::EnterResult::NeedNativeGate) return false;
    mReplay = Replay::High; mHigh = {}; mHighFamily = family;
    mReplayActor = actor.Address; mReplayPlay = actor.Play; mFault = false;
    Call call; call.Entry = family->ActiveUpdate; call.R = {actor.Address, actor.Play, 0, 0};
    const bool returned = Execute(memory, call); mReplay = Replay::None;
    return returned && !mFault && HighNative::FinishNativeTransition(high, mHigh);
  }
  BossNative::Binding binding;
  if (!BossBinding(memory, actor, binding)) return false;
  const auto plan = BossNative::PrepareDeath(memory.Boss(), binding, amount);
  if (plan.Result == BossNative::Status::PendingNativePhase) {
    if (plan.WriteHealthWhilePending && plan.HealthWidth && !memory.Put(plan.HealthAddress, plan.HealthValue, plan.HealthWidth)) return false;
    RemoteDeath(actor.Address, amount, true); return true;
  }
  const bool returned = ExecuteBoss(memory, plan);
  if (returned && mDeferred) RemoteDeath(actor.Address, amount, true);
  return returned;
}

inline std::optional<std::uint32_t> Engine::ReplayHook(std::uint32_t pc, State &state, const Memory &memory) {
  if (!mReplaying || !mCall) return {};
  if (mReplay == Replay::Common && pc == kDamageOperand && state.r[0] == mReplayActor) {
    if (state.r[13] != mCall->EntryStack) { mFault = true; return {}; }
    state.r[2] = mReplayAmount; mOperand = true; return {};
  }
  if (mReplay == Replay::Low && mLowRecipe && mLowStep < mLowRecipe->Count && pc == mLowRecipe->Steps[mLowStep].Hook) {
    const auto &recipe = *mLowRecipe; const auto &step = recipe.Steps[mLowStep];
    const auto frameBytes = [](std::uint32_t profile) -> std::uint32_t {
      switch (profile) {
      case 0x5203C4: return 96; case 0x5205E8: return 136; case 0x5209B4: return 56;
      case 0x520B60: return 80; case 0x520E20: return 56; case 0x520E70: return 112;
      case 0x521450: return 32; case 0x5214F4: return 120; case 0x521AC8: return 96;
      case 0x521FE0: return 40; case 0x522098: return 40; case 0x522160: return 32;
      case 0x522728: return 64; case 0x522DE8: return 72; case 0x523780: return 96;
      case 0x523838: return 56; case 0x523A5C: return 120; case 0x523B10: return 72;
      case 0x524D4C: return 48; case 0x52B734: return 24; case 0x5263A4: return 48;
      default: return 0;
      }
    }(recipe.Profile);
    if (!frameBytes || mCall->EntryStack < frameBytes || state.r[recipe.ActorRegister] != mReplayActor ||
        state.r[13] != mCall->EntryStack - frameBytes) { mFault = true; return {}; }
    if (mLowStep == 0) {
      std::uint32_t play = state.r[recipe.PlayRegister];
      if (recipe.Profile == 0x520B60 && !memory.Get(state.r[13] + 0x28, play)) { mFault = true; return {}; }
      if (play != mReplayPlay) { mFault = true; return {}; }
    }
    for (const auto &patch : step.Operands) {
      if (patch.Target == LowNative::Bank::None) continue;
      std::uint32_t value = patch.Value;
      if (patch.From == LowNative::Source::Literal && !memory.Get(patch.Value, value)) { mFault = true; return {}; }
      if (patch.From == LowNative::Source::ActorOffset) value += mReplayActor;
      if (patch.From == LowNative::Source::PlayOffset) value += mReplayPlay;
      if (patch.Target == LowNative::Bank::Core) state.r[patch.Index] = value;
      else state.vfp[patch.Index] = value;
    }
    const bool last = mLowStep + 1 == recipe.Count;
    if (last && LowNative::Load(memory.Low(), mReplayActor + recipe.MarkerOffset, recipe.MarkerWidth) != mLowMarker) { mFault = true; return {}; }
    std::uint32_t target = step.Jump;
    if (mLowStep == 0 && recipe.Profile == 0x523A5C) { state.r[0] = 0; state.r[8] = 0; state.r[9] = 1; target = 0x3AB210; }
    ++mLowStep;
    if (target != pc) { state.r[15] = target; return target; }
    return {};
  }
  if (mReplay == Replay::High && mHighFamily) {
    HighNative::Frame frame(state);
    if (HighNative::SkipRemoteApply(memory.High(), mHigh, frame)) return state.r[15];
    if (pc == mHighFamily->GatePc) {
      const auto result = HighNative::EnterAtGate(memory.High(), *mHighFamily, mReplayActor, mReplayPlay, mCall->EntryStack, frame, mHigh);
      if (result == HighNative::EnterResult::Entered) return state.r[15];
      mFault = true;
    }
  }
  if (mReplay != Replay::Boss || !mBoss.InjectPc) return {};
  const auto stack = mCall->EntryStack - mBoss.FrameBytes;
  if (!mGate && pc == mBoss.InjectPc) {
    if (mCall->EntryStack < mBoss.FrameBytes || state.r[13] != stack || state.r[mBoss.GateActorRegister] != mBoss.Actor || state.r[mBoss.GatePlayRegister] != mBoss.Play) { mFault = true; return {}; }
    for (std::size_t i = 0; i < mBoss.ScratchCount; ++i) {
      std::uint32_t saved = 0;
      if (!memory.Get(stack + mBoss.Scratch[i].Offset, saved) || !memory.WritePointer || !memory.WritePointer(memory.User, stack + mBoss.Scratch[i].Offset, 4)) { mFault = true; return {}; }
    }
    for (std::size_t i = 0; i < mBoss.ScratchCount; ++i) if (!memory.Put(stack + mBoss.Scratch[i].Offset, mBoss.Scratch[i].Value)) { mFault = true; return {}; }
    for (std::size_t i = 0; i < 13; ++i) if ((mBoss.GprMask & (1U << i)) != 0) state.r[i] = mBoss.R[i];
    for (std::size_t i = 0; i < 32; ++i) if ((mBoss.VfpMask & (1U << i)) != 0) state.vfp[i] = mBoss.S[i];
    mGate = true; state.r[15] = mBoss.ResumePc; return state.r[15];
  }
  if (mGate && !mOperand && mBoss.OperandPc && pc == mBoss.OperandPc) {
    if (state.r[13] != stack) { mFault = true; return {}; }
    state.r[mBoss.OperandRegister] = mBoss.OperandValue; mOperand = true;
  }
  if (mGate && !mExit && mBoss.Entry == 0x396C58 && pc == 0x396EE4) {
    if (state.r[13] != stack) mFault = true;
    else mExit = true;
  }
  if (mGate && !mExit && mBoss.ExitAt && pc == mBoss.ExitAt) {
    if (state.r[13] != stack) { mFault = true; return {}; }
    mExit = true; state.r[15] = mBoss.ExitPc; return state.r[15];
  }
  if (mGate && mBoss.Entry == 0x1FDCB8 && pc == 0x1FE190 && (state.cpsr & 0x40000000U) != 0) mDeferred = true;
  if (mExit && !mReturn && mBoss.ReturnAt && pc == mBoss.ReturnAt) {
    if (state.r[13] != mCall->EntryStack || state.r[14] != mCall->ReturnPc) { mFault = true; return {}; }
    mReturn = true; state.r[15] = state.r[14]; return state.r[15];
  }
  return {};
}

inline std::vector<std::uint32_t> Engine::HookPcs() {
  static const auto manifest = [] {
  std::vector<std::uint32_t> pcs{kOriginalCall,kSpawn,kAllocated,kSpawnReturn,kChild,kChildReturn,0x461784,0x4617B4,0x2DA290,kApply,kDamageOperand,0x269C88,0x269D74,BossNative::kBiriDeathEntry,0x3AB210};
  for (const auto &site : LowNative::kDamageSites) if (site.Type != LowNative::DamageKind::CommonAccepted && PlayerHitSite(site.Pc)) pcs.push_back(site.Pc);
  for (const auto &recipe : LowNative::kTransitions) {
    for (std::size_t i = 0; i < recipe.Count; ++i) { pcs.push_back(recipe.Steps[i].Hook); pcs.push_back(recipe.Steps[i].Jump); }
  }
  for (const auto &site : HighNative::kDamageSites) if (site.Type != HighNative::DamageKind::CommonApply && PlayerHitSite(site.Pc)) pcs.push_back(site.Pc);
  for (const auto &family : HighNative::kFamilies) if (family.GatePc) { pcs.push_back(family.GatePc); pcs.push_back(family.DeathContinuation); }
  for (const auto &hook : BossNative::kAcceptedHooks) if (hook.Event != BossNative::HookKind::FloorBarrier && hook.Event != BossNative::HookKind::PhaseTransition && hook.Pc != 0x29FA48 && hook.Pc != 0x100A10 && hook.Pc != 0x22F490 && PlayerHitSite(hook.Pc)) pcs.push_back(hook.Pc);
  for (const auto pc : {0x4A3338U,0x4615E4U,0x4A3340U,0x4615ECU,0x31B024U,0x47C938U,0x1630BCU,0x163210U,0x163220U,0x163414U,0x34929CU,0x3492D0U}) pcs.push_back(pc);
  for (const auto pc : {0x319254U,0x3B4FCCU,0x3960ACU,0x395F8CU,0x3960A4U,0x396110U,0x3964B0U,0x3964D0U}) pcs.push_back(pc);
  constexpr std::uint32_t bossPcs[] = {
    0x26227C,0x2625DC,0x262660,0x2624B8,0x20A688,0x20AAA4,0x20AB28,0x20AE18,
    0x29F178,0x29F3D0,0x29F450,0x29F874,0x1FDCD0,0x1FE168,0x1FE190,0x1FE234,0x1FDEC0,
    0x213630,0x213AE8,0x213B40,0x213CCC,0x213818,0x213860,0x11E528,0x11FA40,0x11FAEC,0x11FD18,
    0x29F8B8,0x29FA58,0x29FD00,0x29FD18,0x38BDE8,0x38BF18,0x38BFA8,0x38C03C,
    0x1008D8,0x100AD0,0x100B4C,0x100EB0,0x100D98,0x100A34,0x100A50,
    0x22F0F8,0x22F4A4,0x22F514,0x22FA50,0x22F4B8,0x396C7C,0x396E38,0x396F98,0x396EE4};
  pcs.insert(pcs.end(), std::begin(bossPcs), std::end(bossPcs));
  std::sort(pcs.begin(), pcs.end()); pcs.erase(std::unique(pcs.begin(), pcs.end()), pcs.end()); return pcs;
  }();
  return manifest;
}

} // namespace Oot3dNativeGame::CopiedEnemyHits::Detail
