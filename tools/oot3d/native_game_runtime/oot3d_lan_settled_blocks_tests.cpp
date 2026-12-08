#include "oot3d_lan_settled_blocks.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <source_location>

namespace {
using namespace Oot3dNativeGame;
using namespace LanSettledBlocks;
void Require(bool value, const char *why) {
  if (!value) { std::fprintf(stderr, "FAIL: %s\n", why); std::exit(1); }
}
std::uint32_t Bits(float value) { return std::bit_cast<std::uint32_t>(value); }
struct Memory {
  std::map<std::uint32_t, std::uint8_t> Bytes;
  std::set<std::uint32_t> Unwritable;
  bool Read8(std::uint32_t at, std::uint8_t *value) {
    const auto it = Bytes.find(at); if (it == Bytes.end()) return false; *value = it->second; return true;
  }
  bool Read16(std::uint32_t at, std::uint16_t *value) {
    std::uint8_t a = 0U, b = 0U;
    if (!Read8(at, &a) || !Read8(at + 1U, &b)) return false;
    *value = static_cast<std::uint16_t>(a | (b << 8U)); return true;
  }
  bool Read32(std::uint32_t at, std::uint32_t *value) {
    *value = 0U;
    for (unsigned byte = 0U; byte < 4U; ++byte) {
      std::uint8_t part = 0U; if (!Read8(at + byte, &part)) return false;
      *value |= static_cast<std::uint32_t>(part) << (byte * 8U);
    }
    return true;
  }
  bool Write8(std::uint32_t at, std::uint8_t value) { if (Unwritable.contains(at)) return false; Bytes[at] = value; return true; }
  bool Write16(std::uint32_t at, std::uint16_t value) { return Write8(at, static_cast<std::uint8_t>(value)) && Write8(at + 1U, static_cast<std::uint8_t>(value >> 8U)); }
  bool Write32(std::uint32_t at, std::uint32_t value) {
    for (unsigned byte = 0U; byte < 4U; ++byte) if (!Write8(at + byte, static_cast<std::uint8_t>(value >> (byte * 8U)))) return false;
    return true;
  }
  bool IsWritable(std::uint32_t at, std::uint32_t size) {
    for (std::uint32_t byte = 0U; byte < size; ++byte) if (Unwritable.contains(at + byte)) return false;
    return true;
  }
  std::uint32_t Word(std::uint32_t at, std::source_location caller = std::source_location::current()) {
    std::uint32_t result = 0U;
    if (!Read32(at, &result)) {
      std::fprintf(stderr, "FAIL: missing fixture word 0x%08X at %s:%u\n", at, caller.file_name(), caller.line());
      std::exit(1);
    }
    return result;
  }
};
State Initial() {
  State state; state.Identity = {{kActorId, 0x4000U, {0,20,0}, {0,0,0}}, 0U};
  state.Generation = 1U; state.Value.Position = {Bits(0),Bits(20),Bits(0)}; return state;
}
struct Fixture {
  Memory Mem; NativeRoomSpawns::Catalog Sources; Sync Sharing{Sources};
  std::uint32_t Play, Address, Player, Model, Header, Slot, Record, Vertex;
  std::vector<std::uint32_t> Calls;
  unsigned FailRebuilds = 0U;
  bool NoRebuildEffects = false;
  unsigned SpawnCalls = 0U;
  bool SpawnFailure = false;
  bool HeavyInitSuppressed = false;
  Fixture(std::uint32_t base, std::uint32_t slot) : Play(base), Address(base + 0x10000U), Player(base + 0x20000U),
      Model(base + 0x30000U), Header(base + 0x40000U), Slot(slot), Record(base + 0xAE8U + slot * 0x6CU), Vertex(base + 0x50000U) {
    Mem.Write8(Play + 0xAE8U, 0U);
    for (std::uint32_t index = 0U; index < 50U; ++index) Mem.Write16(Play + 0xAE8U + 0x151CU + index * 2U, 0U);
    Sharing.SetConnectionTokens(7U, {7U, 101U, 202U, 303U});
    const auto state = Initial();
    for (std::uint32_t byte = 0U; byte < 0x230U; ++byte) Mem.Write8(Address + byte, 0U);
    Mem.Write32(0x5043E0U, Play); Mem.Write8(Play + 0x100U, 3U);
    Mem.Write16(Play + LanProgress::kPlaySceneOffset, 0U); Mem.Write8(Play + LanPuzzles::kRoom, 2U);
    Mem.Write32(LanPuzzles::kSetup, 0U); Mem.Write8(0x00587966U, 0U);
    Mem.Write8(Play + NativeRoomSpawns::kQueueCount, 1U); Mem.Write32(Play + NativeRoomSpawns::kQueueTable, Play + 0x60000U);
    SpawnRow(0U, state.Identity.Spawn);
    Mem.Write8(Address + 0x81U, 50U);
    Mem.Write16(Address, kActorId); Mem.Write8(Address + 3U, 2U); Mem.Write16(Address + 0x1CU, state.Identity.Spawn.Params);
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      Mem.Write32(Address + 8U + axis * 4U, Bits(static_cast<float>(state.Identity.Spawn.Position[axis])));
      Mem.Write32(Address + 0x28U + axis * 4U, state.Value.Position[axis]);
      Mem.Write32(Address + 0x108U + axis * 4U, state.Value.Position[axis]);
      Mem.Write32(Address + 0x54U + axis * 4U, Bits(1.0F));
    }
    Mem.Write32(Address + 0x84U, state.Value.Position[1]);
    Mem.Write32(Address + LanActors::kActorUpdate, kUpdate); Mem.Write32(Address + LanPuzzles::kAction, kIdle);
    Mem.Write32(Address + 0x138U, kDestroy);
    Mem.Write32(Address + 0x1A4U, Slot); Mem.Write32(Address + 0x1C0U, Model);
    Mem.Write32(Record + 4U, Address); Mem.Write32(Record + 8U, Header);
    Mem.Write16(Play + 0xAE8U + 0x151CU + Slot * 2U, 1U);
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      Mem.Write32(Record + 0x18U + axis * 4U, Bits(1)); Mem.Write32(Record + 0x38U + axis * 4U, Bits(1));
      Mem.Write16(Record + 0x24U + axis * 2U, 0U); Mem.Write16(Record + 0x44U + axis * 2U, 0U);
      Mem.Write32(Record + 0x2CU + axis * 4U, state.Value.Position[axis]);
      Mem.Write32(Record + 0x4CU + axis * 4U, state.Value.Position[axis]);
    }
    for (std::uint32_t category = 0U; category < LanActors::kActorCategories; ++category)
      Mem.Write32(Play + LanActors::kPlayActorContext + LanActors::kActorContextFirst + category * 8U, 0U);
    Mem.Write32(Play + 0x20ACU, Player); Mem.Write32(Player + LanActors::kActorNext, 0U); Mem.Write8(Player + 0x81U, 50U);
    Mem.Write16(Player, 0U); Mem.Write8(Player + 3U, 2U); Mem.Write32(Player + LanActors::kActorUpdate, 1U);
    Mem.Write32(Player + 0x1714U, 0U);
    for (auto offset : std::array<std::uint32_t,3>{0x16F8U,0x172CU,0x1740U}) Mem.Write32(Player + offset, 0U);
    Mem.Write32(Play + LanActors::kPlayActorContext + LanActors::kActorContextFirst + 6U * 8U, Address);
    Mem.Write8(Play + NativeRoomSpawns::kQueueCount, 0U); // native population consumed the queue
    Require(Sharing.Hook(Mem, kInit, Address, Play).Ambiguous == 0U, "original native spawn binds uniquely");
    Require(Sharing.Hook(Mem, kUpdate, Address, Play).Failed == 0U, "native initialized block observed");
    Native(kFloorProbe, Address, Play); Native(kDynaRebuild, Play, Play + 0xAE8U); Calls.clear();
  }
  void SpawnRow(std::uint32_t index, const LanPuzzles::Identity &key) {
    const auto row = Play + 0x60000U + 16U * index;
    Mem.Write16(row, key.Id); Mem.Write16(row + 14U, key.Params);
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      Mem.Write16(row + 2U + axis * 2U, static_cast<std::uint16_t>(key.Position[axis]));
      Mem.Write16(row + 8U + axis * 2U, static_cast<std::uint16_t>(key.Rotation[axis]));
    }
    CaptureSources();
  }
  void CaptureSources() {
    std::uint8_t count = 0;
    if (!Mem.Read8(Play + NativeRoomSpawns::kQueueCount, &count) || count == 0) return;
    const auto table = Mem.Word(Play + NativeRoomSpawns::kQueueTable);
    std::uint16_t id = 0, params = 0;
    if (!Mem.Read16(table, &id) || !Mem.Read16(table + 14U, &params)) return;
    Mem.Write32(0x4522C0U, 0xEB000000U | (((0x3738D0U - 0x4522C0U - 8U) >> 2U) & 0xFFFFFFU));
    constexpr std::uint32_t stack = 0x70000U;
    Mem.Write32(stack + 8U, params);
    struct { std::array<std::uint32_t, 16> r{}; } state;
    state.r[0] = Play + 0x208CU; state.r[1] = Play; state.r[2] = id;
    state.r[4] = table; state.r[5] = table + 16U; state.r[6] = 0U;
    state.r[7] = Play + 0x5000U; state.r[9] = Play; state.r[13] = stack; state.r[14] = 0x4522C4U;
    Sources.Observe(0x3738D0U, state, Mem);
  }
  Actor Local() { Actor actor{Address, kIdle, Slot, Initial()}; return actor; }
  bool Native(std::uint32_t pc, std::uint32_t first, std::uint32_t second) {
    Calls.push_back(pc);
    if (pc == LanSettledHeavyBlocks::kInit) {
      std::uint16_t scene = 0U;
      Require(Mem.Read16(Play + LanProgress::kPlaySceneOffset, &scene), "native scene id readable");
      if (scene == 100U) {
        std::uint16_t params = 0U; Mem.Read16(Address + 0x1CU,&params);
        Mem.Write16(Address + 0x1CU,static_cast<std::uint16_t>((params & 0xFF00U) | 4U));
        constexpr std::array<std::uint32_t,3> p{0x44D50000U,0x44BC0000U,0x44010000U};
        constexpr std::array<std::int16_t,3> r{LanSettledHeavyBlocks::kFinalPitch,-16384,0};
        Mem.Write32(Address + 0x1CCU,LanSettledHeavyBlocks::kLandedAction);
        for (std::uint32_t axis = 0U; axis < 3U; ++axis) { Mem.Write32(Address + 0x28U + axis * 4U,p[axis]); Mem.Write16(Address + 0xBCU + axis * 2U,static_cast<std::uint16_t>(r[axis])); }
      } else if (HeavyInitSuppressed) {
        Mem.Write32(Address + 0x13CU,0U); Mem.Write32(Address + 0x140U,0U); return true;
      }
      Mem.Write32(Address + 0x1CCU,LanSettledHeavyBlocks::kInitialAction); return true;
    }
    if (pc == kFloorProbe) {
      Require(first == Address && second == Play, "support query uses receiver actor/play");
      Mem.Write32(Address + 0x84U, Mem.Word(Address + 0x2CU)); Mem.Write16(Address + 0x22CU, 0U);
      for (std::uint32_t index = 0U; index < 5U; ++index) Mem.Write32(Address + 0x1F0U + index * 4U, 50U);
    } else if (pc == kDynaRebuild) {
      Require(first == Play && second == Play + 0xAE8U, "dyna rebuild uses receiver context");
      if (!NoRebuildEffects) for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
        const auto position = Mem.Word(Address + 0x28U + axis * 4U);
        Mem.Write32(Record + 0x4CU + axis * 4U, position); Mem.Write32(Vertex + axis * 4U, position);
        Mem.Write32(Record + 0x38U + axis * 4U,Mem.Word(Address + 0x54U + axis * 4U));
        std::uint16_t rotation = 0U;
        Require(Mem.Read16(Address + 0xBCU + axis * 2U,&rotation), "native collision reads receiver shape rotation");
        Mem.Write16(Record + 0x44U + axis * 2U,rotation);
      }
      if (FailRebuilds != 0U) { --FailRebuilds; return false; }
      Mem.Write8(Play + 0xAE8U, 0U);
    } else if (pc == LanSettledHeavyBlocks::kLand) {
      Require(first == Address && second == Play, "heavy native landing uses receiver actor/play");
      Mem.Write32(Address + 0x1CCU,LanSettledHeavyBlocks::kLandedAction); Mem.Write32(Address + 4U,Mem.Word(Address + 4U) & ~0x30U);
    } else if (pc == 0x0021E8E4U || pc == 0x00316000U) {
      Require(first == Address && second == Play, "settle setup uses receiver-owned native block");
      Mem.Write32(Address + LanPuzzles::kAction, pc == 0x0021E8E4U ? kIdle : kOnActor);
      for (auto offset : std::array<std::uint32_t,4>{0x60U,0x64U,0x68U,0x70U}) Mem.Write32(Address + offset, 0U);
    } else if (pc == 0x00358188U) {
      Require(first == Address, "matrix request uses local actor");
      for (std::uint32_t row = 0U; row < 3U; ++row) for (std::uint32_t column = 0U; column < 4U; ++column)
        Mem.Write32(Address + 0x148U + row * 16U + column * 4U,
                    column == 3U ? Mem.Word(Address + 0x28U + row * 4U) : row == column ? Bits(1) : 0U);
    } else if (pc == 0x003721E0U) {
      Require(first == Model && second == Address + 0x148U, "model matrix uses local model handle, never sender model");
      for (std::uint32_t word = 0U; word < 12U; ++word) Mem.Write32(Model + 0x7CU + word * 4U, Mem.Word(second + word * 4U));
    } else if (pc == 0x002DA114U) {
      Require(first == Address && second == Play, "retirement deletes only the receiver-owned matching actor");
      Mem.Write32(Play + LanActors::kPlayActorContext + LanActors::kActorContextFirst + 6U * 8U, 0U);
      Mem.Write32(Record + 4U, 0U); Mem.Write32(Record + 8U, 0U); Mem.Write16(Play + 0xAE8U + 0x151CU + Slot * 2U, 0U);
      Mem.Write32(Address + LanActors::kActorUpdate, 0U);
    } else Require(false, "fixture implements only actual native consumer calls");
    return true;
  }
  std::uint32_t Respawn(const Key &key) {
    ++SpawnCalls;
    if (SpawnFailure) return 0U;
    Address += 0x1000U; Model += 0x1000U;
    for (std::uint32_t byte = 0U; byte < 0x230U; ++byte) Mem.Write8(Address + byte, 0U);
    std::uint8_t room = 0U; Require(Mem.Read8(Play + LanPuzzles::kRoom,&room), "native spawn reads current room");
    Mem.Write16(Address,key.Spawn.Id); Mem.Write8(Address + 3U,room); Mem.Write8(Address + 0x81U,50U);
    Mem.Write16(Address + 0x1CU,key.Spawn.Params); Mem.Write32(Address + 0x138U,DestroyPcFor(key.Spawn.Id));
    Mem.Write32(Address + 0x13CU,UpdatePc(key.Spawn.Id)); Mem.Write32(Address + LanPuzzles::kAction,kIdle);
    Mem.Write32(Address + 0x1A4U, Slot); Mem.Write32(Address + 0x1C0U, Model);
    Mem.Write32(Record + 4U, Address); Mem.Write32(Record + 8U, Header); Mem.Write16(Play + 0xAE8U + 0x151CU + Slot * 2U, 1U);
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      const auto position = Bits(static_cast<float>(key.Spawn.Position[axis]));
      Mem.Write32(Address + 8U + axis * 4U, position); Mem.Write32(Address + 0x28U + axis * 4U, position);
      Mem.Write32(Address + 0x108U + axis * 4U, position); Mem.Write32(Address + 0x54U + axis * 4U, Bits(1));
      Mem.Write16(Address + 0x14U + axis * 2U, static_cast<std::uint16_t>(key.Spawn.Rotation[axis]));
      Mem.Write16(Address + 0xBCU + axis * 2U, static_cast<std::uint16_t>(key.Spawn.Rotation[axis]));
    }
    Mem.Write32(Play + LanActors::kPlayActorContext + LanActors::kActorContextFirst + 6U * 8U, Address);
    if (key.Spawn.Id == LanSettledHeavyBlocks::kActorId) {
      Mem.Write32(Address + 0x140U,LanSettledHeavyBlocks::kHeavy.Draw); Mem.Write32(Address + 0x1D4U,Model);
      Native(LanSettledHeavyBlocks::kInit,Address,Play);
    }
    Native(kFloorProbe, Address, Play); Native(kDynaRebuild, Play, Play + 0xAE8U); return Address;
  }
  Counts Apply(bool idle = true) {
    return Sharing.Apply(Mem, idle, [&](auto pc, auto first, auto second) { return Native(pc, first, second); },
                         [&](const State &state) { return Respawn(state.Identity); });
  }
  void Begin() {
    Mem.Write32(Address + LanPuzzles::kAction, kPush);
    Require(Sharing.Hook(Mem, kUpdate, Address, Play).Failed == 0U, "local native push starts");
  }
  void Settle(float x) {
    Mem.Write32(Address + 0x28U, Bits(x)); Mem.Write32(Address + 8U, Bits(x));
    Mem.Write32(Address + LanPuzzles::kAction, kIdle);
    Require(Sharing.Hook(Mem, kUpdate, Address, Play).Failed == 0U, "genuine native push settles");
    Native(kDynaRebuild, Play, Play + 0xAE8U); Native(0x00358188U, Address, Play); Native(0x003721E0U, Model, Address + 0x148U);
  }
  State HeavyOwner(bool fixed, bool suppressed) {
    Sharing.Reset(); Sharing.SetConnected(true);
    State state; state.Generation = 1U;
    state.Identity = {{LanSettledHeavyBlocks::kActorId,static_cast<std::uint16_t>(fixed ? 0x100U : 0x401U),
      fixed ? std::array<std::int16_t,3>{3003,1186,517} : std::array<std::int16_t,3>{-1212,-240,-840},
      fixed ? std::array<std::int16_t,3>{0,-16384,0} : std::array<std::int16_t,3>{0,16384,0}},static_cast<std::uint8_t>(fixed ? 1U : 0U)};
    Mem.Write16(Play + 0x104U,static_cast<std::uint16_t>(fixed ? 100U : 13U));
    Mem.Write8(Play + LanPuzzles::kRoom,static_cast<std::uint8_t>(fixed ? 0U : 2U)); Mem.Write8(Address + 3U,static_cast<std::uint8_t>(fixed ? 0U : 2U));
    Mem.Write8(Play + NativeRoomSpawns::kQueueCount,static_cast<std::uint8_t>(fixed ? 2U : 1U));
    if (fixed) { LanPuzzles::Identity player{}; SpawnRow(0U,player); }
    SpawnRow(state.Identity.Index,state.Identity.Spawn);
    Mem.Write16(Address,state.Identity.Spawn.Id); Mem.Write16(Address + 0x1CU,state.Identity.Spawn.Params);
    Mem.Write32(Address + 0x138U,LanSettledHeavyBlocks::kDestroy); Mem.Write32(Address + 0x13CU,LanSettledHeavyBlocks::kUpdate);
    Mem.Write32(Address + 0x140U,LanSettledHeavyBlocks::kHeavy.Draw); Mem.Write32(Address + 0x1D4U,Model); Mem.Write32(Address + 0x1CCU,0U);
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      state.Value.Position[axis] = Bits(static_cast<float>(state.Identity.Spawn.Position[axis])); state.Value.Rotation[axis] = state.Identity.Spawn.Rotation[axis];
      Mem.Write32(Address + 8U + axis * 4U,state.Value.Position[axis]); Mem.Write32(Address + 0x28U + axis * 4U,state.Value.Position[axis]);
      Mem.Write16(Address + 0x14U + axis * 2U,static_cast<std::uint16_t>(state.Identity.Spawn.Rotation[axis]));
      Mem.Write16(Address + 0xBCU + axis * 2U,static_cast<std::uint16_t>(state.Value.Rotation[axis]));
    }
    Mem.Write8(Play + NativeRoomSpawns::kQueueCount, 0U);
    Require(Sharing.Hook(Mem,LanSettledHeavyBlocks::kInit,Address,Play).Failed == 0U, "original Heavy Init binds before switch-driven native outcome");
    HeavyInitSuppressed = suppressed; Native(LanSettledHeavyBlocks::kInit,Address,Play); Calls.clear(); return state;
  }
};
std::vector<Message> Relay(Fixture &from, Fixture &to, std::uint8_t player) {
  std::vector<Message> messages;
  from.Sharing.Flush([&](std::uint8_t, const auto &bytes) {
    const auto message = Decode(bytes); Require(message.has_value(), "outbound codec valid"); messages.push_back(*message);
    Require(to.Sharing.QueueRemote(bytes, player, player == 0U ? 7U : 101U), "reliable consumer receives message from current connection"); return true;
  });
  return messages;
}
void Join(Fixture &host, Fixture &guest) {
  guest.Sharing.SetConnectionTokens(101U, {7U, 101U, 202U, 303U});
  host.Sharing.Tick(true, 7U); guest.Sharing.Tick(false, 7U);
  Relay(guest, host, 1U); host.Sharing.Tick(true, 7U); Relay(host, guest, 0U);
  guest.Sharing.Tick(false, 7U); Relay(guest, host, 1U); host.Sharing.Tick(true, 7U); Relay(host, guest, 0U);
  guest.Sharing.Tick(false, 7U); host.Apply(); guest.Apply();
}
void ConflictAndDuplicates() {
  Fixture host(0x08000000U, 2U), guest(0x09000000U, 9U); Join(host, guest);
  host.Begin(); guest.Begin(); host.Settle(60); guest.Settle(-60);
  // Host's native proposal is serialized before the guest's conflicting one.
  host.Sharing.Tick(true, 7U); guest.Sharing.Tick(false, 7U);
  auto proposals = Relay(guest, host, 1U); host.Sharing.Tick(true, 7U);
  auto commits = Relay(host, guest, 0U); guest.Sharing.Tick(false, 7U);
  for (const auto &commit : commits) for (const auto &state : commit.States)
    Require(state.Revision == 1U, "two conflicting base-zero proposals produce exactly one canonical revision");
  Require(guest.Apply().Applied == 1U, "losing settled move reconciles at native idle");
  Require(guest.Mem.Word(guest.Address + 0x28U) == Bits(60), "host first proposal wins conflicting base revision");
  Require(guest.Mem.Word(guest.Record + 0x4CU) == Bits(60) && guest.Mem.Word(guest.Vertex) == Bits(60), "collision transform and transformed vertex follow canonical position");
  Require(guest.Mem.Word(guest.Model + 0x88U) == Bits(60), "rendered native model follows canonical position");
  Require(guest.Mem.Word(guest.Record + 4U) == guest.Address && guest.Mem.Word(guest.Record + 8U) == guest.Header &&
          guest.Mem.Word(guest.Address + 0x1A4U) == guest.Slot && guest.Mem.Word(guest.Address + 0x1C0U) == guest.Model,
          "sender pointers/registration/model never cross worlds");
  Require(guest.Mem.Word(guest.Record + 0x2CU) == Bits(60), "receiver previous collision transform rebased, no remote rider delta");
  for (const auto &commit : commits) Require(guest.Sharing.QueueRemote(Encode(commit), 0U, 7U), "duplicate commit queued");
  guest.Sharing.Tick(false, 7U); const auto calls = guest.Calls.size(); guest.Apply();
  Require(guest.Calls.size() == calls, "duplicate canonical commit does not repeat native mutation");
  for (const auto &proposal : proposals) Require(host.Sharing.QueueRemote(Encode(proposal), 1U, 101U), "duplicate proposal queued");
  host.Sharing.Tick(true, 7U);
  host.Sharing.Flush([&](std::uint8_t, const auto &bytes) { Require(Decode(bytes)->States.empty(), "duplicate proposal does not advance revision"); return true; });
}
void NativeFailureAndDeferral() {
  Fixture fixture(0x0A000000U, 4U); auto actor = fixture.Local(); auto target = Initial(); target.Value.Position[0] = Bits(60); target.Revision = 1U;
  const auto invoke = [&](auto pc, auto first, auto second) { return fixture.Native(pc, first, second); };
  fixture.Mem.Write16(fixture.Play + 0xAE8U + 0x151CU, 2U);
  Require(!ApplyNative(fixture.Mem, fixture.Play, actor, target, invoke) && fixture.Calls.empty(),
          "unrelated pending native collision retirement defers context-wide rebuild");
  fixture.Mem.Write16(fixture.Play + 0xAE8U + 0x151CU, 0U);
  fixture.Mem.Write32(fixture.Address + LanPuzzles::kAction, kPush);
  Require(!ApplyNative(fixture.Mem, fixture.Play, actor, target, invoke) && fixture.Calls.empty(), "local moving block defers without touching transform/collision");
  fixture.Mem.Write32(fixture.Address + LanPuzzles::kAction, kIdle); fixture.Mem.Write8(fixture.Player + 0x81U, static_cast<std::uint8_t>(fixture.Slot));
  Require(!ApplyNative(fixture.Mem, fixture.Play, actor, target, invoke) && fixture.Calls.empty(), "local rider contact defers without moving player");
  fixture.Mem.Write8(fixture.Player + 0x81U, 50U); fixture.FailRebuilds = 1U;
  Require(!ApplyNative(fixture.Mem, fixture.Play, actor, target, invoke), "partial native collision failure remains uncommitted");
  Require(fixture.Mem.Word(fixture.Address + 0x28U) == Bits(0) && fixture.Mem.Word(fixture.Record + 0x4CU) == Bits(0) &&
          fixture.Mem.Word(fixture.Vertex) == Bits(0) && fixture.Mem.Word(fixture.Model + 0x88U) == Bits(0), "native partial failure restores both geometry and collision before resume");
  fixture.NoRebuildEffects = true;
  Require(!ApplyNative(fixture.Mem, fixture.Play, actor, target, invoke) && fixture.Mem.Word(fixture.Address + 0x28U) == Bits(0),
          "position-only native success cannot satisfy collision postconditions");
  fixture.NoRebuildEffects = false;
  Require(ApplyNative(fixture.Mem, fixture.Play, actor, target, invoke), "safe retry performs complete native reconciliation");
  target.Value.Position[0] = Bits(120); fixture.FailRebuilds = 2U; bool failedClosed = false;
  try { ApplyNative(fixture.Mem, fixture.Play, actor, target, invoke); } catch (const std::runtime_error &) { failedClosed = true; }
  Require(failedClosed, "unrepairable native partial failure cannot resume guest");
}
void LifetimeAndAmbiguity() {
  Fixture host(0x0B000000U, 2U), guest(0x0C000000U, 8U); Join(host, guest);
  host.Begin(); host.Settle(60); host.Sharing.Tick(true, 7U); auto old = Relay(host, guest, 0U);
  guest.Sharing.Reset(); Require(guest.Sharing.View(guest.Mem, guest.Play), "loaded guest establishes new lifetime");
  Require(guest.Sharing.Hook(guest.Mem, kUpdate, guest.Address, guest.Play).Failed == 0U, "unique original discriminator rebinds loaded native actor");
  guest.Sharing.Tick(false, 7U);
  Require(guest.Apply().Applied == 0U && guest.Mem.Word(guest.Address + 0x28U) == Bits(0), "old target lifetime cannot apply after load/reset");
  for (const auto &message : old) guest.Sharing.QueueRemote(Encode(message), 0U, 7U);
  guest.Sharing.Tick(false, 7U); Require(guest.Apply().Applied == 0U, "duplicate stale generation/lifetime stays rejected");
  Fixture ambiguous(0x0D000000U, 1U); ambiguous.Sharing.Reset(); ambiguous.Mem.Write8(ambiguous.Play + NativeRoomSpawns::kQueueCount, 2U);
  ambiguous.SpawnRow(1U, Initial().Identity.Spawn); ambiguous.Sharing.View(ambiguous.Mem, ambiguous.Play);
  Require(ambiguous.Sharing.Hook(ambiguous.Mem, kInit, ambiguous.Address, ambiguous.Play).Ambiguous == 1U, "identical original spawn records cannot claim unique actor identity");
  Fixture unsupported(0x0E000000U, 3U); unsupported.Sharing.Reset(); unsupported.Mem.Write16(unsupported.Address + 0x1CU, 0x4008U);
  unsupported.Sharing.View(unsupported.Mem, unsupported.Play);
  Require(unsupported.Sharing.Hook(unsupported.Mem, kInit, unsupported.Address, unsupported.Play).Unsupported == 1U, "ObjOshihiki no-registration variants 8 through15 explicitly unsupported");
  Authority authority; auto initial = Initial(); Require(authority.Seed(initial), "authority seeds first incarnation");
  auto replacement = initial; replacement.Generation = 2U; Require(authority.Seed(replacement), "native respawn starts next incarnation");
  initial.Value.Position[0] = Bits(60); const auto rejected = authority.Apply(initial);
  Require(rejected && rejected->Generation == 2U && rejected->Revision == 0U && rejected->Value.Position[0] == Bits(0), "old generation proposal cannot move native respawn");
}
void ProvenanceReceipts() {
  Fixture fixture(0x0F000000U, 3U);
  auto other = Initial().Identity.Spawn; other.Position[0] = 60;
  fixture.Mem.Write8(fixture.Play + NativeRoomSpawns::kQueueCount, 2U); fixture.SpawnRow(1U, other);
  fixture.Begin(); fixture.Settle(60);
  const auto captured = fixture.Sharing.SaveReceipt();
  Require(captured.Bindings.size() == 1U && captured.Bindings[0].Identity.Index == 0U &&
          captured.Bindings[0].Identity.Spawn.Position[0] == 0, "native push-grid home never changes original saved spawn identity");
  const auto bytes = EncodeReceipt(captured); const auto receipt = DecodeReceipt(bytes);
  Require(receipt.has_value() && !Decode(bytes), "local pointer provenance receipt cannot enter the LAN actor codec");
  fixture.Sharing.Reset(); fixture.Sharing.View(fixture.Mem, fixture.Play);
  Require(fixture.Sharing.Hook(fixture.Mem, kUpdate, fixture.Address, fixture.Play).Ambiguous == 1U,
          "mutable home equal to another original spawn cannot reassociate a duplicate-param actor");
  Require(fixture.Sharing.RestoreReceipt(fixture.Mem, *receipt, fixture.Play), "loaded native image restores validated original provenance");
  Require(fixture.Sharing.SaveReceipt().Bindings[0].Identity.Index == 0U && fixture.Mem.Word(fixture.Record + 4U) == fixture.Address,
          "receipt commits the original binding and receiver-owned collision identity");
  auto forged = *receipt; forged.Bindings[0].Identity.Index = 1U;
  fixture.Sharing.Reset();
  Require(!fixture.Sharing.RestoreReceipt(fixture.Mem, forged, fixture.Play) && fixture.Sharing.SaveReceipt().Bindings.empty(),
          "forged source-row receipt cannot partially commit native associations");
  fixture.Mem.Write32(fixture.Address + 0x138U, LanSettledHeavyBlocks::kDestroy);
  Require(!fixture.Sharing.RestoreReceipt(fixture.Mem, *receipt, fixture.Play), "native profile mismatch rejects loaded actor provenance");
  fixture.Mem.Write32(fixture.Address + 0x138U, kDestroy);
  fixture.Mem.Write8(0x00587966U, 1U);
  Require(!fixture.Sharing.RestoreReceipt(fixture.Mem, *receipt, fixture.Play), "quest mismatch cannot reuse a source binding");
  fixture.Mem.Write8(0x00587966U, 0U);
  Require(fixture.Sharing.RestoreReceipt(fixture.Mem, *receipt, fixture.Play), "valid provenance remains restorable after rejected metadata");
  fixture.Sharing.Tick(true, 7U); fixture.Sharing.EndSession();
  Require(fixture.Sharing.SaveReceipt().Bindings[0].Identity.Index == 0U, "ending a LAN session retains native single-player provenance");
}
void NativeEpochResetAndMissingOwner() {
  Fixture host(0x10000000U, 2U), guest(0x11000000U, 9U); Join(host, guest);
  host.Begin(); host.Settle(60); host.Sharing.Tick(true, 7U); const auto old = Relay(host, guest, 0U);
  guest.Sharing.Tick(false, 7U); guest.Apply(); guest.Begin();
  const auto oldActor = guest.Address, oldModel = guest.Model;
  host.Native(0x002DA114U, host.Address, host.Play); host.Sharing.Reset(); host.Respawn(Initial().Identity);
  host.Sharing.Hook(host.Mem, kInit, host.Address, host.Play); host.Sharing.Hook(host.Mem, kUpdate, host.Address, host.Play);
  host.Sharing.Tick(true, 7U); Relay(host, guest, 0U); guest.Sharing.Tick(false, 7U);
  Relay(guest, host, 1U); host.Sharing.Tick(true, 7U); Relay(host, guest, 0U); guest.Sharing.Tick(false, 7U);
  Require(guest.Apply().Deferred != 0U && guest.SpawnCalls == 0U && guest.Address == oldActor,
          "host reset defers while receiver's genuine local motion is active");
  guest.Settle(-60); guest.Apply();
  Require(guest.SpawnCalls == 1U && guest.Address != oldActor && guest.Model != oldModel &&
          guest.Mem.Word(guest.Record + 4U) == guest.Address && guest.Mem.Word(guest.Vertex) == Bits(0) &&
          guest.Mem.Word(guest.Address + 0x28U) == Bits(0), "new canonical epoch resets only matching native owner and its collision");
  const auto freshActor = guest.Address;
  for (const auto &message : old) guest.Sharing.QueueRemote(Encode(message), 0U, 7U);
  guest.Sharing.Tick(false, 7U); guest.Apply();
  Require(guest.Address == freshActor && guest.SpawnCalls == 1U && guest.Mem.Word(guest.Vertex) == Bits(0),
          "reordered old-epoch commits cannot resurrect the previous native owner or transform");
  guest.Sharing.Hook(guest.Mem, kDestroy, guest.Address, guest.Play); guest.Native(0x002DA114U, guest.Address, guest.Play);
  guest.Apply();
  Require(guest.SpawnCalls == 2U && guest.Mem.Word(guest.Record + 4U) == guest.Address &&
          guest.Mem.Word(guest.Address + 0x1A4U) == guest.Slot, "missing matching block is a fresh receiver-owned native init, never raw resurrection");
  guest.Sharing.Hook(guest.Mem, kDestroy, guest.Address, guest.Play); guest.Native(0x002DA114U, guest.Address, guest.Play);
  guest.SpawnFailure = true; bool fatal = false;
  try { guest.Apply(); } catch (const std::runtime_error &) { fatal = true; }
  Require(fatal && guest.SpawnCalls == 3U && guest.Mem.Word(guest.Record + 4U) == 0U,
          "native spawn failure cannot create duplicate owned registrations or resume as cosmetic fallback");
}
void HeavyInitializationLifecycleConsumers() {
  Fixture host(0x12000000U,2U), guest(0x13000000U,9U);
  host.HeavyOwner(false,true); guest.HeavyOwner(false,false);
  guest.Sharing.Hook(guest.Mem,LanSettledHeavyBlocks::kUpdate,guest.Address,guest.Play);
  host.Sharing.Hook(host.Mem,LanSettledHeavyBlocks::kDestroy,host.Address,host.Play); host.Native(0x002DA114U,host.Address,host.Play);
  const auto retired = host.Sharing.SaveReceipt();
  Require(retired.Bindings.empty() && retired.Retired.size() == 1U && retired.Retired[0].Lifecycle == 2U &&
          retired.Retired[0].Identity.Spawn.Params == 0x401U && DecodeReceipt(EncodeReceipt(retired)),
          "Init-suppressed heavy is retained as original-incarnation retirement provenance and savestate receipt before first Update");
  Join(host,guest);
  Require(guest.Mem.Word(guest.Record + 4U) == 0U && guest.Mem.Word(guest.Record + 8U) == 0U &&
          guest.Mem.Word(guest.Address + 0x13CU) == 0U && guest.Sharing.SaveReceipt().Retired.size() == 1U,
          "already-resident peer consumes Init-suppressed canonical retirement and removes its own block and collision");
  Fixture teardown(0x14000000U,3U); teardown.HeavyOwner(false,false);
  teardown.Sharing.Hook(teardown.Mem,LanSettledHeavyBlocks::kUpdate,teardown.Address,teardown.Play);
  teardown.Sharing.Hook(teardown.Mem,LanSettledHeavyBlocks::kDestroy,teardown.Address,teardown.Play);
  Require(teardown.Sharing.SaveReceipt().Retired.empty(), "ordinary heavy room teardown cannot seed a removal tombstone");
  Fixture fixedHost(0x15000000U,4U), fixedGuest(0x16000000U,8U);
  fixedHost.HeavyOwner(true,false); fixedGuest.HeavyOwner(true,false);
  Require(fixedHost.Sharing.Hook(fixedHost.Mem,LanSettledHeavyBlocks::kUpdate,fixedHost.Address,fixedHost.Play).Deferred == 1U &&
          fixedHost.Sharing.PendingCount() != 0U, "actual scene100 fixed Init overwritten to Initial queues native landing completion");
  Require(fixedHost.Apply().Applied == 1U && fixedHost.Mem.Word(fixedHost.Address + 0x1CCU) == LanSettledHeavyBlocks::kLandedAction &&
          fixedHost.Mem.Word(fixedHost.Record + 0x4CU) == 0x44D50000U && fixedHost.Sharing.SaveReceipt().Bindings[0].Identity.Index == 1U,
          "natural initialized fixed owner reaches actual native landing and collision before canonical observation");
  fixedGuest.Sharing.Hook(fixedGuest.Mem,LanSettledHeavyBlocks::kDestroy,fixedGuest.Address,fixedGuest.Play);
  fixedGuest.Native(0x002DA114U,fixedGuest.Address,fixedGuest.Play); Join(fixedHost,fixedGuest);
  Require(fixedGuest.SpawnCalls == 1U && fixedGuest.Mem.Word(fixedGuest.Address + 0x1CCU) == LanSettledHeavyBlocks::kLandedAction &&
          fixedGuest.Mem.Word(fixedGuest.Record + 0x4CU) == 0x44D50000U && fixedGuest.Mem.Word(fixedGuest.Model + 0x88U) == 0x44D50000U &&
          fixedGuest.Sharing.SaveReceipt().Bindings[0].Identity.Spawn.Params == 0x100U,
          "recreated scene100 owner reaches native landing before mandatory SpawnNative observation and preserves original key/local geometry");
}
void PersistentRoomSourcesSurviveQueueAndMemoryRestore() {
  Fixture fixture(0x17000000U, 2U);
  const auto receipt = fixture.Sharing.SaveReceipt();
  const auto buffer = fixture.Play + 0x58000U, root = buffer + 0x10U;
  const auto rows = fixture.Play + 0x60000U;
  fixture.Mem.Write32(fixture.Play + 0x53E8U, buffer);
  fixture.Mem.Write32(fixture.Play + 0x4FFCU, root);
  fixture.Mem.Write8(root, 1U); fixture.Mem.Write8(root + 1U, 1U);
  fixture.Mem.Write32(root + 4U, rows - root); fixture.Mem.Write8(root + 8U, 0x14U);
  fixture.Mem.Bytes.erase(fixture.Play + NativeRoomSpawns::kQueueCount);
  fixture.Sources.Reset(); fixture.Sharing.Reset();
  Require(fixture.Sources.Refresh(fixture.Mem), "restored active room commands recover original sources without a live spawn queue");
  Require(fixture.Sharing.RestoreReceipt(fixture.Mem, receipt, fixture.Play),
          "restored native block provenance validates against immutable room sources after queue consumption");
  // Native setup 3 selects its alternate header, falling back to entry 1.
  fixture.Mem.Write32(LanPuzzles::kSetup, 3U);
  fixture.Mem.Write8(root, 0x18U); fixture.Mem.Write32(root + 4U, 32U);
  fixture.Mem.Write32(root + 40U, 0U); fixture.Mem.Write32(root + 36U, 64U);
  fixture.Mem.Write8(root + 64U, 1U); fixture.Mem.Write8(root + 65U, 1U);
  fixture.Mem.Write32(root + 68U, rows - root); fixture.Mem.Write8(root + 72U, 0x14U);
  fixture.Sources.Reset();
  Require(fixture.Sources.Refresh(fixture.Mem) && fixture.Sources.Entries(fixture.Mem, fixture.Play).size() == 1U &&
          fixture.Sources.Entries(fixture.Mem, fixture.Play)[0].Params == Initial().Identity.Spawn.Params,
          "native alternate-header fallback recovers the selected original actor records");
  fixture.Sources.Reset(); fixture.Mem.Write32(fixture.Play + NativeRoomSpawns::kQueueTable, rows + 16U);
  Require(!fixture.Sources.Refresh(fixture.Mem) && fixture.Sources.Entries(fixture.Mem, fixture.Play).empty(),
          "a header that does not own the active native source table cannot supply provenance");
}
void CodecRejectsInvalidTransforms() {
  Message message{Kind::Commit, {{0U,2U,0U},0U},1U,2U,1U,0x700000001ULL,{Initial()}};
  message.SourceConnection = 7U; message.TargetConnection = 101U;
  Require(Decode(Encode(message)).has_value(), "canonical transform round trips");
  message.States[0].Value.Position[0] = 0x7FC00000U; Require(Encode(message).empty(), "nonfinite native transform rejected");
  message.States[0] = Initial(); message.States[0].Value.Rotation[1] = 100;
  Require(Encode(message).empty(), "ordinary translating block cannot receive unverified rotated variant");
}
} // namespace
int main() {
  ConflictAndDuplicates(); NativeFailureAndDeferral(); LifetimeAndAmbiguity(); ProvenanceReceipts();
  NativeEpochResetAndMissingOwner(); HeavyInitializationLifecycleConsumers(); PersistentRoomSourcesSurviveQueueAndMemoryRestore(); CodecRejectsInvalidTransforms();
  std::puts("settled block consumer regressions passed");
}
