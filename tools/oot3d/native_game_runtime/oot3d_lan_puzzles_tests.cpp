#include "oot3d_lan_puzzles.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

namespace {
using namespace Oot3dNativeGame;
using namespace LanPuzzles;
constexpr std::uint32_t kPlay = 0x08000000U, kTable = 0x08100000U, kActor = 0x08200000U;
constexpr std::uint32_t kPlayer = 0x08300000U, kStack = 0x08401000U, kReturn = 0x00900000U;
constexpr View kView{true, kPlay, {0U, 2U, 0U}};
constexpr Identity kFloor{kWeb, static_cast<std::uint16_t>(5U | (6U << 6U)), {10, 20, 30}, {0, 0, 0}};
constexpr Identity kWall{kWeb, static_cast<std::uint16_t>(40U | (41U << 6U) | 0x9000U), {100, 200, 300}, {0, 100, 0}};
constexpr Identity kPermanent{kButton, static_cast<std::uint16_t>(42U << 8U), {20, 40, 60}, {0, 0, 0}};
constexpr Identity kWater{kButton, 0xC200U, {-150, -845, -289}, {0, 0, 0}};
constexpr Identity kHeld{kButton, 0x3E20U, {-527, -880, 1114}, {0, 0, 0}};

void Require(bool condition, const char *why) {
  if (!condition) { std::fprintf(stderr, "FAIL: %s\n", why); std::exit(1); }
}
struct Memory {
  std::map<std::uint32_t, std::uint8_t> Bytes;
  std::set<std::uint32_t> ReadFailures, WriteFailures, Unwritable;
  bool Read8(std::uint32_t address, std::uint8_t *value) {
    if (ReadFailures.contains(address)) return false;
    const auto it = Bytes.find(address);
    if (it == Bytes.end()) return false;
    *value = it->second; return true;
  }
  bool Write8(std::uint32_t address, std::uint8_t value) {
    if (WriteFailures.contains(address)) return false;
    Bytes[address] = value; return true;
  }
  bool Read16(std::uint32_t address, std::uint16_t *value) {
    std::uint8_t a = 0U, b = 0U;
    if (!Read8(address, &a) || !Read8(address + 1U, &b)) return false;
    *value = static_cast<std::uint16_t>(a | (b << 8U)); return true;
  }
  bool Read32(std::uint32_t address, std::uint32_t *value) {
    *value = 0U;
    for (unsigned byte = 0U; byte < 4U; ++byte) {
      std::uint8_t part = 0U; if (!Read8(address + byte, &part)) return false;
      *value |= static_cast<std::uint32_t>(part) << (8U * byte);
    }
    return true;
  }
  bool Write16(std::uint32_t address, std::uint16_t value) {
    return Write8(address, static_cast<std::uint8_t>(value)) && Write8(address + 1U, static_cast<std::uint8_t>(value >> 8U));
  }
  bool Write32(std::uint32_t address, std::uint32_t value) {
    for (unsigned byte = 0U; byte < 4U; ++byte)
      if (!Write8(address + byte, static_cast<std::uint8_t>(value >> (8U * byte)))) return false;
    return true;
  }
  bool IsWritable(std::uint32_t address, std::uint32_t count) {
    for (std::uint32_t byte = 0U; byte < count; ++byte) if (Unwritable.contains(address + byte)) return false;
    return true;
  }
  std::uint32_t Word(std::uint32_t address) { std::uint32_t value = 0U; Require(Read32(address, &value), "word readable"); return value; }
  std::uint8_t Byte(std::uint32_t address) { std::uint8_t value = 0U; Require(Read8(address, &value), "byte readable"); return value; }
};
struct Thread {
  std::array<std::uint32_t, 16> r{};
  std::array<std::uint32_t, 32> vfp{};
};
struct Fixture {
  Memory Mem;
  NativeRoomSpawns::Catalog Sources;
  Sync Sharing{Sources};
  std::set<std::uint32_t> Collision;
  std::vector<std::uint32_t> NativeCalls;
  std::uint32_t Spawns = 0U, NextSpawn = kActor + 0x1000U;
  bool NativeFailure = false, PartialNativeFailure = false, SpawnFailure = false;
  explicit Fixture(std::span<const Identity> keys, bool actors = true) {
    for (std::uint32_t offset = 0U; offset < LanProgress::kSaveSize; ++offset) Mem.Write8(LanProgress::kSaveContext + offset, 0U);
    for (auto offset : LanProgress::kLiveSceneFlagOffsets) Mem.Write32(kPlay + offset, 0U);
    Mem.Write32(kPlay + kLiveSwitch + 4U, 0U);
    Mem.Write8(kPlay + kRoom, 2U); Mem.Write32(kSetup, 0U);
    Mem.Write32(0x5043E0U, kPlay); Mem.Write8(kPlay + 0x100U, 3U);
    Mem.Write16(kPlay + 0x104U, kView.Location.Scene); Mem.Write8(0x587966U, 0U);
    Mem.Write16(LanProgress::kSaveContext + 0x44U, 0x30U);
    Mem.Write16(kPlayer, 0U);
    Mem.Write32(kPlayer + LanActors::kActorUpdate, 1U);
    for (auto offset : std::array<std::uint32_t, 3>{0x16F8U, 0x172CU, 0x1740U}) Mem.Write32(kPlayer + offset, 0U);
    for (std::uint32_t category = 0U; category < LanActors::kActorCategories; ++category)
      Mem.Write32(kPlay + LanActors::kPlayActorContext + LanActors::kActorContextFirst + 8U * category, 0U);
    // The category-2 head IS play+0x20AC, the native Player pointer.
    Mem.Write32(kPlay + 0x20ACU, kPlayer); Mem.Write32(kPlayer + LanActors::kActorNext, 0U);
    Mem.Write8(kPlay + NativeRoomSpawns::kQueueCount, static_cast<std::uint8_t>(keys.size()));
    Mem.Write32(kPlay + NativeRoomSpawns::kQueueTable, kTable);
    for (std::size_t index = 0U; index < keys.size(); ++index) {
      const auto &key = keys[index]; const auto row = kTable + 16U * static_cast<std::uint32_t>(index);
      Mem.Write16(row, key.Id); Mem.Write16(row + 14U, key.Params);
      for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
        Mem.Write16(row + 2U + 2U * axis, static_cast<std::uint16_t>(key.Position[axis]));
        Mem.Write16(row + 8U + 2U * axis, static_cast<std::uint16_t>(key.Rotation[axis]));
      }
      if (actors) AddActor(kActor + static_cast<std::uint32_t>(index) * 0x1000U, key);
    }
    for (std::uint32_t word = 0U; word < 16U; ++word) Mem.Write32(kStack - 64U + 4U * word, 0xABCD0000U + word);
    if (!keys.empty()) CaptureSources(keys.front());
    Mem.Write8(kPlay + NativeRoomSpawns::kQueueCount, 0U); // both native room-population loops consume this queue
    Sharing.Observe(Mem, kView); Sharing.TakeOutgoing();
  }
  explicit Fixture(const Identity &key, bool actors = true) : Fixture(std::span<const Identity>(&key, 1U), actors) {}
  void CaptureSources(const Identity &first) {
    constexpr std::uint32_t call = 0x4522C0U;
    Mem.Write32(call, 0xEB000000U | (((0x3738D0U - call - 8U) >> 2U) & 0xFFFFFFU));
    struct { std::array<std::uint32_t, 16> r{}; } state;
    state.r[0] = kPlay + 0x208CU; state.r[1] = kPlay; state.r[2] = first.Id;
    state.r[4] = kTable; state.r[5] = kTable + 16U; state.r[6] = 0U;
    state.r[7] = kPlay + 0x5000U; state.r[9] = kPlay;
    state.r[13] = kStack - 64U; state.r[14] = call + 4U;
    Mem.Write32(state.r[13] + 8U, first.Params);
    Sources.Observe(0x3738D0U, state, Mem);
    Require(!Sources.Entries(Mem, kPlay).empty(), "verified native population captures original source rows");
  }
  void AddActor(std::uint32_t actor, const Identity &key) {
    for (std::uint32_t byte = 0U; byte < 0x700U; ++byte) Mem.Write8(actor + byte, 0U);
    Mem.Write16(actor, key.Id); Mem.Write8(actor + LanActors::kActorRoom, 2U);
    Mem.Write32(actor + LanActors::kActorDraw, 1U); Mem.Write32(actor + LanActors::kActorFlags, 1U);
    Mem.Write32(actor + LanActors::kActorUpdate, key.Id == kWeb ? kWebUpdate : kButtonUpdate);
    if (key.Id == kWeb) {
      const auto floor = ((key.Params >> 12U) & 3U) == 0U;
      Mem.Write16(actor + LanActors::kActorParams, static_cast<std::uint16_t>((key.Params >> 12U) & 3U));
      Mem.Write8(actor + 0x2C4U, Flag(key)); Mem.Write8(actor + 0x2C5U, static_cast<std::uint8_t>((key.Params >> 6U) & 63U));
      Mem.Write8(actor + 0x2C7U, static_cast<std::uint8_t>(((key.Params >> 15U) & 1U) ^ 1U));
      Mem.Write8(actor + 0x2C8U, static_cast<std::uint8_t>((key.Params >> 14U) & 1U));
      Mem.Write32(actor + kAction, floor ? kFloorIdle : kWallIdle);
    } else { Mem.Write16(actor + LanActors::kActorParams, key.Params); Mem.Write32(actor + kAction, kButtonUp); }
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      Mem.Write32(actor + LanActors::kActorHomePosition + 4U * axis, std::bit_cast<std::uint32_t>(static_cast<float>(key.Position[axis])));
      Mem.Write16(actor + LanActors::kActorHomeRotation + 2U * axis, static_cast<std::uint16_t>(key.Rotation[axis]));
    }
    const auto first = kPlay + LanActors::kPlayActorContext + LanActors::kActorContextFirst;
    Mem.Write32(actor + LanActors::kActorNext, Mem.Word(first)); Mem.Write32(first, actor);
    Collision.insert(actor);
  }
  std::uint32_t Native(const NativeRequest &request) {
    if (request.Op == NativeOp::Spawn) {
      ++Spawns;
      bool removal = true;
      Require(ReadFlag(Mem, kView, Flag(request.Key), removal) && !removal, "new native web init sees live removal temporarily clear");
      if (SpawnFailure) return 0U;
      const auto actor = NextSpawn; NextSpawn += 0x1000U; AddActor(actor, request.Key); return actor;
    }
    Thread thread; thread.r[13] = kStack;
    const bool ok = InvokeNative(Mem, thread, request, kReturn, [&](std::uint32_t pc, auto &state) {
      NativeCalls.push_back(pc);
      if (NativeFailure) return false;
      if (pc == 0x00374428U) {
        Mem.Write32(request.Actor + LanActors::kActorDraw, 0U); Mem.Write32(request.Actor + LanActors::kActorUpdate, 0U);
        Mem.Write32(request.Actor + LanActors::kActorFlags, Mem.Word(request.Actor + LanActors::kActorFlags) & ~1U);
      } else if (pc == 0x00181DB4U || pc == 0x0019A9B0U) {
        Require(state.r[4] == request.Actor && state.r[6] == request.Play && Mem.Word(state.r[13] + 52U) == kReturn,
                "native burn continuation receives its verified actor/play/epilogue frame");
        Require(pc == 0x00181DB4U ? state.r[8] == 45U && state.r[11] == kPlay + 0x5FCCU :
                state.r[1] == 45U && state.r[3] == kPlay + 0x5FCCU && state.r[2] == 0x3F800000U,
                "native initialization receives subtype-specific register inputs");
        Mem.Write32(request.Actor + kAction, pc == 0x00181DB4U ? kWallBurn : kFloorBurn);
        Mem.Write8(request.Actor + 0x2C6U, 45U);
        Require(WriteFlag(Mem, kView, Mem.Byte(request.Actor + 0x2C4U), true, false), "native ignition sets removal at start");
      } else if (pc == 0x0012B2B8U || pc == 0x0012B1D8U || pc == 0x0012B254U) {
        Require(state.r[8] == kButtonPress && state.r[9] == 45U, "native press initializes action and timer");
        Mem.Write32(request.Actor + kAction, kButtonPress); Mem.Write16(request.Actor + 0x1C4U, 45U);
        if (pc == 0x0012B1D8U) Mem.Write8(request.Actor + 0x1E9U, static_cast<std::uint8_t>(Mem.Byte(request.Actor + 0x1E9U) & ~2U));
        if (pc == 0x0012B254U) WriteFlag(Mem, kView, Flag(request.Key), false);
        else if ((request.Key.Params & 0x4000U) == 0U) WriteFlag(Mem, kView, Flag(request.Key), true);
      } else if (pc == 0x00110B60U || pc == 0x00110B28U || pc == 0x00110B90U) {
        Mem.Write32(request.Actor + kAction, kButtonRelease); Mem.Write16(request.Actor + 0x1C4U, 150U);
        const auto behavior = (request.Key.Params & 0x7FU) >> 4U;
        if (behavior != 0U) WriteFlag(Mem, kView, Flag(request.Key), behavior == 3U);
      }
      else Require(false, "only verified native transitions invoked");
      return !PartialNativeFailure;
    });
    return ok ? 1U : 0U;
  }
  Counts Apply(bool idle = true) { return Sharing.Apply(Mem, idle, [&](const NativeRequest &request) { return Native(request); }); }
  void Queue(const State &state, Kind kind, std::uint32_t sequence, std::uint32_t source = 7U, std::uint8_t from = 0U) {
    Require(Sharing.QueueRemote(Encode({kind, kView.Location, source, Sharing.Life(), sequence, {state}}), from), "consumer decodes puzzle state");
    Sharing.Observe(Mem, kView); Sharing.TakeOutgoing();
  }
  void Prime(const Identity &key) { Queue({key, key.Id == kWeb ? Phase::Intact : Phase::Raised}, Kind::Snapshot, 1U); Apply(); }
  void NativeTick(std::uint32_t actor) {
    if (Mem.Word(actor + LanActors::kActorUpdate) == 0U) { Collision.erase(actor); return; }
    const auto action = Mem.Word(actor + kAction);
    if (action != kFloorBurn && action != kWallBurn) return;
    const auto timer = Mem.Byte(actor + 0x2C6U);
    Mem.Write8(actor + 0x2C6U, static_cast<std::uint8_t>(timer - 1U));
    if (timer == 1U) Native({NativeOp::Kill, actor, kPlay});
  }
  bool ButtonFlag(const Identity &key) {
    bool value = false; Require(ReadFlag(Mem, kView, Flag(key), value), "native button flag readable"); return value;
  }
  // Canonical floor action contract; production runs the original A32 body.
  void FloorTick(const Identity &key, std::uint8_t localContact = 0U, bool localCutscene = false) {
    Mem.Write8(kActor + 0x1B8U, localContact);
    for (const auto offset : {0x1C0U, 0x1C4U}) {
      std::uint16_t value = 0U; Require(Mem.Read16(kActor + offset, &value), "native timer readable");
      if (value != 0U) Mem.Write16(kActor + offset, static_cast<std::uint16_t>(value - 1U));
    }
    std::uint32_t result = 0U;
    Sharing.OnButtonHook(Mem, kButtonHookPcs[0], kActor, result);
    const auto contact = Mem.Byte(kActor + 0x1B8U);
    const auto behavior = (key.Params & 0x7FU) >> 4U;
    const auto action = Mem.Word(kActor + kAction);
    const bool edge = (contact & 2U) != 0U && (Mem.Byte(kActor + 0x1D7U) & 2U) == 0U;
    if (action == kButtonUp) {
      const bool activate = behavior == 0U ? (contact & 2U) != 0U : behavior == 1U ? edge : (contact & 8U) != 0U;
      if (activate) Native({NativeOp::Press, kActor, kPlay, key});
    } else if (action == kButtonPress) {
      Mem.Write32(kActor + kAction, kButtonDown); Mem.Write16(kActor + 0x1C0U, 9U);
    } else if (action == kButtonDown) {
      std::uint16_t timer = 0U, grace = 0U;
      Mem.Read16(kActor + 0x1C4U, &timer); Mem.Read16(kActor + 0x1C0U, &grace);
      if ((key.Params & 0x4000U) != 0U && !ButtonFlag(key)) {
        if (timer == 1U) WriteFlag(Mem, kView, Flag(key), true);
      } else if (behavior == 0U) {
        if (!ButtonFlag(key)) Native({NativeOp::Release, kActor, kPlay, key});
      } else if (behavior == 1U) {
        if (edge) Native({NativeOp::Release, kActor, kPlay, key});
      } else {
        result = localCutscene ? 1U : 0U;
        if ((contact & 8U) == 0U) Sharing.OnButtonHook(Mem, kButtonHookPcs[2], 0U, result);
        if ((contact & 8U) != 0U || result != 0U) Mem.Write16(kActor + 0x1C0U, 9U);
        else if (grace == 0U) Native({NativeOp::Release, kActor, kPlay, key});
      }
    } else if (action == kButtonRelease) Mem.Write32(kActor + kAction, kButtonUp);
    Mem.Write8(kActor + 0x1D7U, contact);
    Sharing.OnButtonHook(Mem, kButtonHookPcs[1], 0U, result);
    Require(Mem.Byte(kActor + 0x1B8U) == localContact, "remote occupancy never becomes a local collision report");
  }
};
State Burn(const Identity &key, std::uint8_t timer = 45U) {
  return {key, Phase::Burning, timer, {std::bit_cast<std::uint32_t>(11.0F), std::bit_cast<std::uint32_t>(22.0F),
          std::bit_cast<std::uint32_t>(33.0F)}, true};
}

void TestCodecAndVariants() {
  Message message{Kind::Snapshot, kView.Location, 7U, 8U, 9U, {Burn(kFloor), Burn(kWall, 12U), {kPermanent, Phase::Pressed, 0U, {}, true}}};
  const auto encoded = Encode(message); const auto decoded = Decode(encoded);
  Require(decoded && decoded->States == message.States && decoded->Location == message.Location && decoded->Sequence == 9U,
          "wire codec retains original spawn, origin, live flag bank and remaining timer");
  auto truncated = encoded; truncated.pop_back(); Require(!Decode(truncated), "truncated message rejected atomically");
  auto duplicate = message; duplicate.States.push_back(message.States[0]); Require(!Decode(Encode(duplicate)), "duplicate actor identities rejected");
  auto bad = message; bad.States[0].Timer = 46U; Require(Encode(bad).empty(), "invalid burn timer rejected");
  auto unsupported = message; auto eye = kPermanent; eye.Params |= 2U;
  unsupported.States = {{eye, Phase::Pressed, 0U, {}, true}};
  Require(Encode(unsupported).empty(), "eye switches cannot masquerade as floor-button state");
  auto rusty = kPermanent; rusty.Params |= 1U; Require(Supported(rusty), "rusty floor behavior0 verified supported");
  auto unknown = kFloor; unknown.Params |= 0x2000U; Require(!Supported(unknown), "unverified web subtype excluded");
}
void TestIgnitionCompletionOrdering() {
  Fixture f(kFloor); f.Prime(kFloor);
  f.Queue(Burn(kFloor), Kind::Transition, 2U);
  f.Queue({kFloor, Phase::Removed, 0U, {}, true}, Kind::Snapshot, 3U);
  Require(f.Sharing.PendingCount() == 2U && f.Apply(false).Deferred == 2U && f.NativeCalls.empty(), "unsafe frame retains ignition and completion separately");
  const auto applied = f.Apply();
  Require(applied.Applied == 1U && f.Mem.Word(kActor + kAction) == kFloorBurn && f.Mem.Byte(kActor + 0x2C6U) == 45U,
          "ignition initializes native burn, never immediate completion kill");
  Require(f.Sharing.PendingCount() == 1U && f.Collision.contains(kActor), "completion waits and native collision remains owned");
  f.Apply(); Require(f.NativeCalls.size() == 1U, "completion cannot kill an in-flight native burn");
  for (unsigned tick = 0U; tick < 45U; ++tick) f.NativeTick(kActor);
  Require(f.Mem.Word(kActor + LanActors::kActorUpdate) == 0U && f.Collision.contains(kActor), "native burn kills at timer expiry, destruction still pending");
  f.NativeTick(kActor); f.Apply();
  Require(!f.Collision.contains(kActor) && f.Sharing.PendingCount() == 0U, "native destruction removes collision and completion is acknowledged");
  Require(f.Mem.Word(LanProgress::kSaveContext + LanProgress::kSceneFlagsOffset + 4U) == (1U << 5U), "lower-bank completion is durable");
}
void TestSnapshotNotIgnitionAndLiveBank() {
  Fixture f(kWall);
  const auto savedBefore = f.Mem.Bytes;
  f.Queue(Burn(kWall, 13U), Kind::Snapshot, 1U);
  Require(f.Apply().Applied == 1U && f.Mem.Byte(kActor + 0x2C6U) == 13U, "join while burning initializes remaining native phase");
  Require(f.NativeCalls[0] == 0x00181DB4U && f.Mem.Word(kPlay + kLiveSwitch + 4U) == (1U << 8U), "wall native initialization and upper live bank used");
  for (std::uint32_t offset = 0U; offset < LanProgress::kSaveSize; ++offset)
    Require(f.Mem.Bytes[LanProgress::kSaveContext + offset] == savedBefore.at(LanProgress::kSaveContext + offset), "live bank never ORs into durable save");
  f.Queue(Burn(kWall, 40U), Kind::Snapshot, 2U); f.Apply();
  Require(f.Mem.Byte(kActor + 0x2C6U) == 13U && f.NativeCalls.size() == 1U, "late snapshot never restarts or extends existing burn");
  Fixture complete(kWall); complete.Queue({kWall, Phase::Removed, 0U, {}, true}, Kind::Snapshot, 1U); complete.Apply();
  Require(complete.NativeCalls == std::vector<std::uint32_t>{0x00374428U}, "completed reconciliation uses native Kill, not burn update/init");
  Require(complete.Collision.contains(kActor), "native Kill does not eagerly tear collision down"); complete.NativeTick(kActor);
  Require(!complete.Collision.contains(kActor), "native lifecycle owns completed collision teardown");
}
void TestAbsentBurnSpawnAndFailure() {
  Fixture f(kFloor, false);
  Require(WriteFlag(f.Mem, kView, 5U, true), "join snapshot already marked durable removal before actor entry");
  f.Queue(Burn(kFloor, 9U), Kind::Snapshot, 1U);
  f.SpawnFailure = true;
  Require(f.Apply().Failed == 1U && f.Sharing.PendingCount() == 1U && f.Spawns == 1U, "native spawn failure retains burn consumer");
  Require(f.Mem.Word(kPlay + kLiveSwitch) == (1U << 5U) &&
          f.Mem.Word(LanProgress::kSaveContext + LanProgress::kSceneFlagsOffset + 4U) == (1U << 5U),
          "failed new spawn restores live flag and never temporarily clears durable completion");
  f.SpawnFailure = false;
  Require(f.Apply().Applied == 1U && f.Spawns == 2U && f.Mem.Byte(kActor + 0x1000U + 0x2C6U) == 9U,
          "burning join with no actor spawns and initializes a new native resource owner");
  Require(f.Collision.contains(kActor + 0x1000U), "new actor collision belongs to native spawn");
  Fixture removed(kFloor, false); removed.Queue({kFloor, Phase::Removed, 0U, {}, true}, Kind::Snapshot, 1U); removed.Apply();
  Require(removed.Spawns == 0U && removed.NativeCalls.empty(), "already removed join does not spawn hidden resource owners");
  Fixture intact(kFloor, false); WriteFlag(intact.Mem, kView, 5U, true);
  intact.Queue({kFloor, Phase::Intact, 0U, {}, true}, Kind::Snapshot, 1U); intact.Apply();
  Require(intact.Spawns == 1U && intact.NativeCalls.empty() &&
          intact.Mem.Word(kActor + 0x1000U + kAction) == kFloorIdle,
          "live intact spawn snapshot wins over another web's shared at-ignition removal flag");
  Fixture absent(kFloor, false); WriteFlag(absent.Mem, kView, 5U, true);
  absent.Queue({kFloor, Phase::Absent, 0U, {}, false}, Kind::Snapshot, 1U); absent.Apply();
  Require(absent.Spawns == 0U && absent.Mem.Word(kPlay + kLiveSwitch) == 0U,
          "absence after reset clears flag without resurrecting an unobserved actor");
}
void TestObservedDetectionAndFloorBreaking() {
  Fixture f(kFloor);
  Require(f.Sharing.QueueRemote(Encode({Kind::Request, kView.Location, 7U}), 0U), "peer subscribes to local room lifetime");
  f.Sharing.Observe(f.Mem, kView); f.Sharing.TakeOutgoing();
  f.Mem.Write32(kActor + kAction, kFloorBurn); f.Mem.Write8(kActor + 0x2C6U, 44U);
  f.Mem.Write32(kActor + LanActors::kActorHomePosition, std::bit_cast<std::uint32_t>(55.0F));
  WriteFlag(f.Mem, kView, 5U, true, false);
  f.Sharing.Observe(f.Mem, kView);
  const auto outgoing = f.Sharing.TakeOutgoing(); Require(outgoing.size() == 1U, "one actual observed native transition sent");
  const auto event = Decode(outgoing[0].Bytes);
  Require(event && event->Type == Kind::Transition && event->States[0].Key == kFloor && event->States[0].Action == Phase::Burning &&
          event->States[0].Origin[0] == std::bit_cast<std::uint32_t>(55.0F), "native home mutation affects effect origin, not original spawn identity");
  f.Mem.Write8(kActor + 0x2C6U, 43U); f.Sharing.Observe(f.Mem, kView);
  Require(f.Sharing.TakeOutgoing().empty(), "timer changes are not repeated ignition events");
  Fixture broken(kFloor); broken.Prime(kFloor); broken.Queue({kFloor, Phase::Breaking}, Kind::Transition, 2U); broken.Apply();
  Require(broken.NativeCalls.empty() && broken.Mem.Word(kActor + kAction) == kFloorIdle, "floor physical break does not masquerade as burn or shared physics");
  const auto original = ReadActors(broken.Mem, broken.Sources, kView, {});
  Require(original && original->Actors.size() == 1U, "original room ownership captured before native floor break");
  broken.Mem.Write32(kActor + kAction, kFloorBreak); broken.Mem.Write8(kActor + LanActors::kActorRoom, 0xFFU);
  const auto scan = ReadActors(broken.Mem, broken.Sources, kView, original->Actors);
  Require(scan && scan->Actors.size() == 1U && scan->Actors[0].Observed.Action == Phase::Breaking, "native floor-breaking action remains distinct across room=-1");
  const auto unknownRoom = ReadActors(broken.Mem, broken.Sources, kView, {});
  Require(unknownRoom && unknownRoom->Actors.empty() && unknownRoom->Ambiguous != 0U,
          "global room=-1 actor cannot be reassigned to the current room's spawn table without lifetime ownership");
}
void TestIdentityAmbiguityAndSceneLifetime() {
  const std::array<Identity, 2> duplicate{kFloor, kFloor}; Fixture f(duplicate); f.Queue(Burn(kFloor), Kind::Snapshot, 1U);
  Require(f.Apply().Ambiguous != 0U && f.NativeCalls.empty(), "duplicate spawn/actor identity explicitly deferred, never list-order selected");
  auto second = kFloor; second.Position[0] = 200;
  const std::array<Identity, 2> distinct{kFloor, second}; Fixture unique(distinct); unique.Queue(Burn(second), Kind::Snapshot, 1U); unique.Apply();
  Require(unique.Mem.Word(kActor + kAction) == kFloorIdle && unique.Mem.Word(kActor + 0x1000U + kAction) == kFloorBurn,
          "shared flag/params/rotation do not select the wrong original home spawn");
  Fixture old(kFloor); old.Prime(kFloor); old.Queue(Burn(kFloor), Kind::Transition, 2U);
  const auto previousLife = old.Sharing.Life();
  old.Sharing.Observe(old.Mem, View{true, kPlay, {0U, 3U, 0U}});
  old.Sharing.Observe(old.Mem, kView);
  Require(old.Sharing.Life() != previousLife && old.Sharing.PendingCount() == 0U, "room leave/re-entry discards live actor work");
  Require(old.Sharing.QueueRemote(Encode({Kind::Snapshot, kView.Location, 7U, previousLife, 3U, {Burn(kFloor)}}), 0U), "old packet is well formed");
  old.Sharing.Observe(old.Mem, kView); old.Apply();
  Require(old.NativeCalls.empty(), "old receiver-lifetime snapshot cannot ignite a re-entered room");
  old.Queue(Burn(kFloor), Kind::Snapshot, 4U); old.Sharing.Reset();
  Require(old.Sharing.PendingCount() == 0U, "savestate/session reset invalidates pending pointers and work");
}
void TestReorderDuplicateAndPeerDeparture() {
  Fixture f(kFloor); f.Prime(kFloor); f.Queue(Burn(kFloor), Kind::Transition, 3U);
  f.Queue({kFloor, Phase::Intact}, Kind::Snapshot, 2U); f.Queue(Burn(kFloor), Kind::Transition, 3U);
  Require(f.Sharing.PendingCount() == 1U, "reordered snapshot and duplicate transition cannot replace newest ignition");
  f.Sharing.PeerLeft(0U); Require(f.Sharing.PendingCount() == 0U && f.Apply().Applied == 0U, "peer departure invalidates queued live work");
  Fixture reversed(kFloor); reversed.Prime(kFloor);
  reversed.Queue({kFloor, Phase::Removed, 0U, {}, true}, Kind::Snapshot, 2U);
  reversed.Queue(Burn(kFloor), Kind::Snapshot, 1U, 9U, 1U);
  reversed.Apply();
  Require(reversed.Mem.Word(kActor + kAction) == kFloorBurn && reversed.NativeCalls.size() == 1U,
          "pending ignition from another peer takes precedence over completed reconciliation");
}
void TestPermanentNativePressAndReset() {
  Fixture f(kPermanent); f.Prime(kPermanent);
  f.Queue({kPermanent, Phase::Pressed, 0U, {}, true}, Kind::Transition, 2U); f.Apply();
  Require(f.Mem.Word(kActor + kAction) == kButtonPress && f.ButtonFlag(kPermanent),
          "remote permanent activation changes native button state and its world switch");
  f.Queue({kPermanent, Phase::Raised, 0U, {}, false}, Kind::Transition, 3U); f.Apply();
  Require(f.Mem.Word(kActor + kAction) == kButtonRelease &&
          f.Mem.Word(kPlay + kLiveSwitch + 4U) == 0U, "real flag reset during press enters native release");
  f.Queue({kPermanent, Phase::Pressed, 0U, {}, true}, Kind::Transition, 4U); f.Apply();
  Require(f.Mem.Word(kActor + kAction) == kButtonPress, "press during native release reverses through native press initialization");
  auto rusty = kPermanent; rusty.Params |= 1U; Fixture rust(rusty); rust.Prime(rusty);
  rust.Mem.Write8(kActor + 0x1E9U, 2U);
  rust.Queue({rusty, Phase::Pressed, 0U, {}, true}, Kind::Transition, 2U); rust.Apply();
  Require(rust.Mem.Word(kActor + kAction) == kButtonPress && rust.Mem.Byte(kActor + 0x1E9U) == 0U,
          "rusty native press consumes hit edge rather than leaking it across reset");
  rust.Queue({rusty, Phase::Raised, 0U, {}, false}, Kind::Transition, 3U); rust.Apply();
  Require(rust.Mem.Word(kActor + kAction) == kButtonRelease && rust.Mem.Word(kPlay + kLiveSwitch + 4U) == 0U,
          "rusty behavior0 resets through native release with no stale hit re-press");
}
void TestConsumerFailuresAndInteraction() {
  Fixture f(kFloor); f.Prime(kFloor); f.Queue(Burn(kFloor), Kind::Transition, 2U);
  f.Mem.Write32(kPlayer + 0x172CU, kActor);
  Require(f.Apply().Deferred == 1U && f.NativeCalls.empty(), "Player interaction defers native transition without consuming it");
  f.Mem.Write32(kPlayer + 0x172CU, 0U);
  f.Mem.ReadFailures.insert(kActor + LanActors::kActorNext);
  Require(f.Apply().Failed == 1U && f.Sharing.PendingCount() == 1U, "actor read failure retains pending consumer");
  f.Mem.ReadFailures.clear(); f.Mem.WriteFailures.insert(kActor + LanActors::kActorHomePosition);
  Require(f.Apply().Failed == 1U && f.NativeCalls.empty(), "origin write failure does not call native initializer");
  f.Mem.WriteFailures.clear(); f.NativeFailure = true;
  Require(f.Apply().Failed == 1U && f.Sharing.PendingCount() == 1U, "native-call failure leaves consumer pending");
  f.NativeFailure = false; Require(f.Apply().Applied == 1U, "consumer retries when native call becomes available");
  Fixture partialWrite(kFloor); partialWrite.Prime(kFloor); partialWrite.Queue(Burn(kFloor), Kind::Transition, 2U);
  partialWrite.Mem.WriteFailures.insert(kActor + LanActors::kActorHomePosition + 4U);
  Require(partialWrite.Apply().Failed == 1U &&
          partialWrite.Mem.Word(kActor + LanActors::kActorHomePosition) == std::bit_cast<std::uint32_t>(10.0F),
          "partial origin writes roll back before corrupting original-spawn matching");
  partialWrite.Mem.WriteFailures.clear(); Require(partialWrite.Apply().Applied == 1U, "partial origin failure remains retryable");
  Fixture partialNative(kFloor); partialNative.Queue(Burn(kFloor, 9U), Kind::Snapshot, 1U);
  partialNative.PartialNativeFailure = true;
  Require(partialNative.Apply().Failed == 1U && partialNative.Mem.Word(kActor + kAction) == kFloorBurn,
          "partial native failure does not claim a successful receipt");
  partialNative.PartialNativeFailure = false;
  Require(partialNative.Apply().Applied == 1U && partialNative.NativeCalls.size() == 1U &&
          partialNative.Mem.Byte(kActor + 0x2C6U) == 9U, "partial native retry reconciles remaining phase without restarting it");
  Fixture durable(kFloor); durable.Queue({kFloor, Phase::Removed, 0U, {}, true}, Kind::Snapshot, 1U);
  durable.Mem.WriteFailures.insert(LanProgress::kSaveContext + LanProgress::kSceneFlagsOffset + 4U);
  Require(durable.Apply().Failed == 1U && durable.NativeCalls.empty(), "durable write failure never acknowledges or retires actor");
  durable.Mem.WriteFailures.clear(); Require(durable.Apply().Applied == 1U, "durable failure retries even after live bank changed");
  Fixture death(kFloor); death.Queue(Burn(kFloor), Kind::Snapshot, 1U);
  death.Mem.Write16(LanProgress::kSaveContext + 0x44U, 0U);
  const auto dead = CaptureView(death.Mem, {true, kPlay, 0U}); Require(dead && !dead->Gameplay, "death invalidates live gameplay lifetime");
  death.Sharing.Observe(death.Mem, *dead); Require(death.Sharing.PendingCount() == 0U, "death removes live pending work");
}
void TestNativeStackAndSendFailures() {
  Fixture f(kWall); Thread state; state.r[13] = kStack;
  const auto before = f.Mem.Bytes;
  bool invoked = false;
  f.Mem.Unwritable.insert(kStack - 56U);
  Require(!InvokeNative(f.Mem, state, {NativeOp::BurnWall, kActor, kPlay}, kReturn,
      [&](std::uint32_t, auto &) { invoked = true; return true; }) && !invoked, "unwritable native frame never invokes guest");
  f.Mem.Unwritable.clear(); f.Mem.WriteFailures.insert(kStack - 48U);
  Require(!InvokeNative(f.Mem, state, {NativeOp::BurnWall, kActor, kPlay}, kReturn,
      [&](std::uint32_t, auto &) { invoked = true; return true; }) && !invoked, "failed frame write never invokes guest");
  f.Mem.WriteFailures.clear();
  Require(!InvokeNative(f.Mem, state, {NativeOp::BurnFloor, kActor, kPlay}, kReturn,
      [&](std::uint32_t, auto &) { return false; }), "native invoke failure is reported");
  for (std::uint32_t byte = 0U; byte < 56U; ++byte)
    Require(f.Mem.Bytes[kStack - 56U + byte] == before.at(kStack - 56U + byte), "native scratch stack restored after failures");
  f.Sharing.RequestSnapshot(); f.Sharing.Observe(f.Mem, kView);
  unsigned attempts = 0U; f.Sharing.Flush([&](std::uint8_t, const auto &) { ++attempts; return false; });
  f.Sharing.Flush([&](std::uint8_t, const auto &) { ++attempts; return true; });
  Require(attempts == 2U && f.Sharing.TakeOutgoing().empty(), "failed reliable send retains exact packet for retry");
}
void TestProgressSnapshotAndWriteFailure() {
  Fixture f(kFloor); LanProgress::ProgressSync progress;
  const LanProgress::SceneView view{true, kPlay, 0U}; progress.Detect(f.Mem, view); progress.SetPuzzleSwitchMask(f.Sharing.SwitchMask());
  LanProgress::Save remote{}; remote[LanProgress::kSceneFlagsOffset + 4U] = 1U << 5U;
  remote[LanProgress::kSceneFlagsOffset] = 1U << 2U;
  Require(progress.QueueRemote(LanProgress::EncodeSnapshot(remote)), "durable progress snapshot decoded"); progress.Apply(f.Mem, view, true);
  Require(f.Mem.Word(kPlay + kLiveSwitch) == 0U && f.Mem.Byte(LanProgress::kSaveContext + LanProgress::kSceneFlagsOffset + 4U) == 0U,
          "unsequenced progress union is not live ignition or stale reset authority");
  Require(f.Mem.Byte(kPlay + LanProgress::kLiveSceneFlagOffsets[0]) == (1U << 2U), "ordinary chest refresh preserved beside puzzle snapshot routing");
  const std::array<LanProgress::Event, 1> set{{{LanProgress::EventType::BitSet, LanProgress::kSceneFlagsOffset + 4U, 5U}}};
  progress.QueueRemote(LanProgress::EncodeEvents(set)); f.Mem.WriteFailures.insert(kPlay + kLiveSwitch);
  progress.Apply(f.Mem, view, true); Require(progress.Queued() == 1U && progress.LiveSetsPending() == 1U, "failed live progress write emits no switch receipt");
  f.Mem.WriteFailures.clear(); progress.Apply(f.Mem, view, true);
  Require(progress.Queued() == 0U && progress.LiveSetsPending() == 2U, "successful retry produces ordinary switch/door refresh receipt");
}

void TestLiveIgnitionSurvivesSnapshotsAndReset() {
  Fixture f(kFloor); f.Prime(kFloor); f.Queue(Burn(kFloor), Kind::Transition, 2U);
  f.Queue(Burn(kFloor, 8U), Kind::Snapshot, 3U); f.Apply();
  Require(f.Mem.Byte(kActor + 0x2C6U) == 45U, "late-entry state cannot replace a pending actual live ignition with shortened reconciliation");
  Require(f.Sharing.QueueRemote(Encode({Kind::Request, kView.Location, 7U}), 0U), "peer remains subscribed for resets");
  f.Sharing.Observe(f.Mem, kView); f.Sharing.TakeOutgoing();
  f.Queue({kFloor, Phase::Intact, 0U, {}, false}, Kind::Transition, 4U); f.Apply();
  f.Sharing.Observe(f.Mem, kView);
  const auto messages = f.Sharing.TakeOutgoing();
  for (const auto &outgoing : messages) {
    const auto message = Decode(outgoing.Bytes);
    if (message && message->Type == Kind::Transition)
      for (const auto &state : message->States) Require(state.Action != Phase::Burning, "flag reset during burn is not a new observed ignition");
  }
  Require(f.Mem.Word(kActor + kAction) == kFloorBurn && f.Mem.Word(kPlay + kLiveSwitch) == 0U,
          "reset clears real flag while the existing native burn retains lifecycle ownership");
  Fixture capacity(kFloor);
  for (std::uint32_t sequence = 1U; sequence <= kPeers * 4U; ++sequence)
    Require(capacity.Sharing.QueueRemote(Encode({Kind::Snapshot, kView.Location, 7U, capacity.Sharing.Life(), sequence,
            {{kFloor, Phase::Intact}}}), 0U), "bounded incoming capacity accepted");
  Require(!capacity.Sharing.QueueRemote(Encode({Kind::Snapshot, kView.Location, 7U, capacity.Sharing.Life(), 99U,
          {{kFloor, Phase::Intact}}}), 0U), "over-capacity input explicitly rejected without unbounded allocation");
}

void TestInitialBurnIdentityAndObservedReset() {
  Fixture source(kWall);
  source.Mem.Write32(kActor + kAction, kWallBurn); source.Mem.Write8(kActor + 0x2C6U, 12U);
  source.Mem.Write32(kActor + LanActors::kActorHomePosition, std::bit_cast<std::uint32_t>(999.0F));
  WriteFlag(source.Mem, kView, 40U, true);
  source.Sharing.Reset(); source.Sharing.Observe(source.Mem, kView); source.Sharing.TakeOutgoing();
  Require(source.Sharing.QueueRemote(Encode({Kind::Request, kView.Location, 7U}), 0U), "newcomer requests live native phase");
  source.Sharing.Observe(source.Mem, kView);
  auto outgoing = source.Sharing.TakeOutgoing(); Require(outgoing.size() == 1U, "one current native phase snapshot emitted");
  auto snapshot = Decode(outgoing[0].Bytes);
  Require(snapshot && snapshot->States.size() == 1U && snapshot->States[0].Key == kWall &&
          snapshot->States[0].Timer == 12U, "unique decoded-params/home-rotation recovers original spawn when joining mid-burn");
  WriteFlag(source.Mem, kView, 40U, false); source.Sharing.Observe(source.Mem, kView);
  outgoing = source.Sharing.TakeOutgoing(); Require(outgoing.size() == 1U, "native flag reset during live burn is propagated immediately");
  snapshot = Decode(outgoing[0].Bytes);
  Require(snapshot && snapshot->Type == Kind::Snapshot && snapshot->States[0].Action == Phase::Burning &&
          !snapshot->States[0].Flag, "observed burn reset is phase reconciliation, never a second ignition event");
  auto other = kFloor; other.Position[0] = 200;
  const std::array<Identity, 2> keys{kFloor, other}; Fixture ambiguous(keys);
  ambiguous.Mem.Write32(kActor + kAction, kFloorBurn); ambiguous.Mem.Write8(kActor + 0x2C6U, 12U);
  ambiguous.Mem.Write32(kActor + LanActors::kActorHomePosition, std::bit_cast<std::uint32_t>(99.0F));
  WriteFlag(ambiguous.Mem, kView, 5U, true); ambiguous.Sharing.Reset();
  Require(ambiguous.Sharing.Observe(ambiguous.Mem, kView).Ambiguous != 0U, "nonunique mid-burn discriminator is explicitly ambiguous");
  ambiguous.Sharing.TakeOutgoing(); ambiguous.Queue(Burn(kFloor, 12U), Kind::Snapshot, 1U);
  Require(ambiguous.Apply().Ambiguous != 0U && ambiguous.NativeCalls.empty(), "ambiguous native lifetime never selects a pointer or actor-list first entry");
}

void TestRetiredNativeLifetime() {
  Fixture finished(kFloor); finished.Queue(Burn(kFloor), Kind::Snapshot, 1U); finished.Apply();
  for (unsigned tick = 0U; tick < 45U; ++tick) finished.NativeTick(kActor);
  finished.Sharing.Observe(finished.Mem, kView); finished.Sharing.TakeOutgoing(); finished.NativeTick(kActor);
  const auto calls = finished.NativeCalls.size();
  finished.Queue(Burn(kFloor), Kind::Transition, 2U); finished.Apply();
  Require(finished.Spawns == 0U && finished.NativeCalls.size() == calls && finished.Collision.empty(),
          "late ignition never resurrects a locally completed native burn lifetime");
  finished.Queue({kFloor, Phase::Intact, 0U, {}, false}, Kind::Snapshot, 3U); finished.Apply();
  Require(finished.Spawns == 1U && finished.Mem.Word(kActor + 0x1000U + kAction) == kFloorIdle &&
          finished.Mem.Word(kPlay + kLiveSwitch) == 0U,
          "actual intact reset creates a new initialized native owner, not a forced old-object pose");
  Fixture joined(kFloor); joined.Prime(kFloor);
  joined.Queue({kFloor, Phase::Removed, 0U, {}, true}, Kind::Snapshot, 1U, 9U, 1U); joined.Apply(); joined.NativeTick(kActor);
  joined.Queue(Burn(kFloor), Kind::Transition, 2U); joined.Apply();
  Require(joined.Spawns == 1U && joined.Mem.Word(kActor + 0x1000U + kAction) == kFloorBurn,
          "durable removal snapshot is not proof of native burn completion and cannot suppress an actual live ignition");
}
void Exchange(Fixture &a, Fixture &b) {
  for (unsigned round = 0U; round < 3U; ++round) {
    a.Sharing.Observe(a.Mem, kView); b.Sharing.Observe(b.Mem, kView);
    for (const auto &packet : a.Sharing.TakeOutgoing())
      Require(b.Sharing.QueueRemote(packet.Bytes, 0U), "P1 native puzzle update accepted by P2");
    for (const auto &packet : b.Sharing.TakeOutgoing())
      Require(a.Sharing.QueueRemote(packet.Bytes, 1U), "P2 native puzzle update accepted by P1");
  }
  a.Sharing.Observe(a.Mem, kView); b.Sharing.Observe(b.Mem, kView); a.Apply(); b.Apply();
}
void Connect(Fixture &a, Fixture &b) {
  a.Sharing.RequestSnapshot(); b.Sharing.RequestSnapshot(); Exchange(a, b); Exchange(a, b);
}
void TestConsumedWaterSourcesAndLocationInvalidation() {
  Fixture f(kWater);
  Require(f.Mem.Byte(kPlay + NativeRoomSpawns::kQueueCount) == 0U, "native room population has consumed the spawn queue");
  f.Mem.ReadFailures.insert(kPlay + NativeRoomSpawns::kQueueCount);
  f.Mem.ReadFailures.insert(kPlay + NativeRoomSpawns::kQueueTable);
  f.Mem.ReadFailures.insert(kTable);
  const auto bound = ReadActors(f.Mem, f.Sources, kView, {});
  Require(bound && bound->Actors.size() == 1U && bound->Actors[0].Observed.Key == kWater,
          "water button binds its immutable source after queue and source memory become unavailable");
  f.Prime(kWater);
  f.Queue({kWater, Phase::Pressed, 45U}, Kind::Transition, 2U);
  Require(f.Apply().Applied == 1U && f.Mem.Word(kActor + kAction) == kButtonPress && !f.ButtonFlag(kWater),
          "consumed queue water press uses native timed initialization without forcing water active");
  f.Queue({kWater, Phase::Raised}, Kind::Transition, 3U);
  Require(f.Apply().Applied == 1U && f.Mem.Word(kActor + kAction) == kButtonRelease,
          "consumed queue water release uses the original native button continuation");
  for (const bool setup : {false, true}) {
    Fixture changed(kWater);
    auto view = kView;
    if (setup) { view.Location.Setup = 1U; changed.Mem.Write32(kSetup, 1U); }
    else { view.Location.Room = 3U; changed.Mem.Write8(kPlay + kRoom, 3U); }
    const auto stale = ReadActors(changed.Mem, changed.Sources, view, {});
    Require(stale && stale->Spawns.empty() && stale->Actors.empty(),
            "room or setup change rejects prior native source provenance");
    changed.Sharing.Observe(changed.Mem, view);
    std::uint32_t result = 0U;
    changed.Sharing.OnButtonHook(changed.Mem, kButtonHookPcs[0], kActor, result);
    Require(changed.Sharing.CaptureSafe() && changed.Sharing.SwitchMask() == 0U,
            "invalidated water source cannot retain a contact binding or flag ownership");
  }
}

void TestOnePlayerWaterButtonAndExpiredJoin() {
  Fixture a(kWater), b(kWater); Connect(a, b);
  for (unsigned tick = 0U; tick < 48U; ++tick) {
    a.FloorTick(kWater); b.FloorTick(kWater, tick == 0U ? 0x0AU : 0U); Exchange(a, b);
  }
  Require(a.ButtonFlag(kWater) && b.ButtonFlag(kWater) &&
          a.Mem.Word(kActor + kAction) == kButtonDown && b.Mem.Word(kActor + kAction) == kButtonDown,
          "P2 alone presses the retail timed water button and both worlds reach its active native state");
  Fixture join(kWater); join.Queue({kWater, Phase::Pressed, 0U, {}, false}, Kind::Snapshot, 1U); join.Apply();
  for (unsigned tick = 0U; tick < 50U; ++tick) join.FloorTick(kWater);
  Require(!join.ButtonFlag(kWater), "joining a down button after water reset cannot start another water interval");
}
void TestSharedHoldAndLastRelease() {
  Fixture a(kHeld), b(kHeld); Connect(a, b);
  for (unsigned tick = 0U; tick < 12U; ++tick) { a.FloorTick(kHeld); b.FloorTick(kHeld, 0x0AU); Exchange(a, b); }
  Require(a.ButtonFlag(kHeld) && b.ButtonFlag(kHeld), "one real P2 contact holds both native buttons");
  for (unsigned tick = 0U; tick < 12U; ++tick) { a.FloorTick(kHeld, 0x0AU); b.FloorTick(kHeld); Exchange(a, b); }
  Require(a.ButtonFlag(kHeld) && b.ButtonFlag(kHeld), "P2 leaving cannot release P1's continuing contact");
  for (unsigned tick = 0U; tick < 12U; ++tick) { a.FloorTick(kHeld); b.FloorTick(kHeld); Exchange(a, b); }
  Require(!a.ButtonFlag(kHeld) && !b.ButtonFlag(kHeld), "last real player leaving releases both after native grace");
}
void TestSharedEdgeAndDeparture() {
  auto toggle = kPermanent; toggle.Params |= 0x10U;
  Fixture a(toggle), b(toggle); Connect(a, b);
  for (unsigned tick = 0U; tick < 4U; ++tick) { a.FloorTick(toggle); b.FloorTick(toggle, 0x0AU); Exchange(a, b); }
  for (unsigned tick = 0U; tick < 4U; ++tick) { a.FloorTick(toggle, 0x0AU); b.FloorTick(toggle, 0x0AU); Exchange(a, b); }
  Require(a.ButtonFlag(toggle) && b.ButtonFlag(toggle), "a second player joining existing occupancy is not another toggle edge");
  for (unsigned tick = 0U; tick < 3U; ++tick) { a.FloorTick(toggle); b.FloorTick(toggle); Exchange(a, b); }
  for (unsigned tick = 0U; tick < 4U; ++tick) { a.FloorTick(toggle, 0x0AU); b.FloorTick(toggle); Exchange(a, b); }
  Require(!a.ButtonFlag(toggle) && !b.ButtonFlag(toggle), "the next combined contact edge toggles both worlds off");
  Fixture heldA(kHeld), heldB(kHeld); Connect(heldA, heldB);
  for (unsigned tick = 0U; tick < 4U; ++tick) { heldA.FloorTick(kHeld); heldB.FloorTick(kHeld, 0x0AU); Exchange(heldA, heldB); }
  heldB.Sharing.Reset();
  for (const auto &packet : heldB.Sharing.TakeOutgoing()) heldA.Sharing.QueueRemote(packet.Bytes, 1U);
  heldA.Sharing.Observe(heldA.Mem, kView);
  for (unsigned tick = 0U; tick < 12U; ++tick) heldA.FloorTick(kHeld);
  Require(!heldA.ButtonFlag(kHeld), "peer death/room departure removes its held contact without a phantom occupant");
}
} // namespace
int main() {
  TestCodecAndVariants(); TestIgnitionCompletionOrdering(); TestSnapshotNotIgnitionAndLiveBank();
  TestAbsentBurnSpawnAndFailure(); TestObservedDetectionAndFloorBreaking(); TestIdentityAmbiguityAndSceneLifetime();
  TestReorderDuplicateAndPeerDeparture(); TestPermanentNativePressAndReset(); TestConsumerFailuresAndInteraction();
  TestNativeStackAndSendFailures(); TestProgressSnapshotAndWriteFailure();
  TestLiveIgnitionSurvivesSnapshotsAndReset();
  TestInitialBurnIdentityAndObservedReset();
  TestRetiredNativeLifetime();
  TestOnePlayerWaterButtonAndExpiredJoin(); TestSharedHoldAndLastRelease(); TestSharedEdgeAndDeparture();
  TestConsumedWaterSourcesAndLocationInvalidation();
  std::puts("oot3d_lan_puzzles_tests: ok");
}
