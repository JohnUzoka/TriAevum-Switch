#include "oot3d_copied_enemy_native.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace Oot3dNativeGame::CopiedEnemyHits;
using namespace Oot3dNativeGame::CopiedEnemyHits::Detail;
namespace {
void Require(bool value, const char *message) {
  if (!value) { std::fprintf(stderr, "%s\n", message); std::abort(); }
}

// A deterministic instruction fixture for the native blocks these tests enter.
// Unknown calls fail rather than pretending a native continuation succeeded.
// The production Engine, original-spawn hooks, wire codec, bounded queues,
// source observer and replay hooks are used without replacement.
struct World {
  static constexpr std::uint32_t Play = 0x60000, Rows = 0x50000, Stack = 0xF00000, Player = 0x80000;
  Engine Sync;
  std::vector<std::uint8_t> Bytes = std::vector<std::uint8_t>(0x1000000);
  std::vector<std::uint32_t> Dying;
  unsigned NativeCalls = 0, DeathSetups = 0, Drops = 0, Applications = 0;
  bool MakeReplayEffect = false;
  std::uint32_t Effect = 0xD00000;

  World() {
    Put(0x5043E0, Play); Put(Play + 0x100, 3, 1); Put(Play + 0x104, 7, 2);
    Put(Play + 0x4C30, 0, 1); Put(0x587966, 0, 1); Put(0x588E40, 2);
    Put(Play + 0x5C03, 255, 1); Put(Play + 0x5C10, Rows);
    Put(Play + 0x20AC,Player); Put(Player,0,2); Put(Player + 2,2,1); Put(Player + 0x144,kOverlay); Put(kOverlay + 0x14,0x500100);
    Branch(kOriginalCall, kSpawn);
    Branch(0x4522C0, kSpawn);
    Sync.Refresh(Access());
  }
  bool Get(std::uint32_t address, std::uint32_t &value, std::uint8_t width = 4) const {
    if (address > Bytes.size() || width > Bytes.size() - address) return false;
    value = 0; for (unsigned i = 0; i < width; ++i) value |= std::uint32_t(Bytes[address + i]) << (8 * i);
    return true;
  }
  std::uint32_t At(std::uint32_t address, std::uint8_t width = 4) const {
    std::uint32_t value = 0; Require(Get(address, value, width), "fixture read in bounds"); return value;
  }
  void Put(std::uint32_t address, std::uint32_t value, std::uint8_t width = 4) {
    Require(address <= Bytes.size() && width <= Bytes.size() - address, "fixture write in bounds");
    for (unsigned i = 0; i < width; ++i) Bytes[address + i] = static_cast<std::uint8_t>(value >> (8 * i));
  }
  void Branch(std::uint32_t pc, std::uint32_t target) { Put(pc, 0xEB000000U | (((target - pc - 8U) >> 2U) & 0xFFFFFFU)); }
  Memory Access() {
    return {this,
      [](void *p, std::uint32_t a, std::uint8_t w, std::uint32_t &v) { return static_cast<World *>(p)->Get(a,v,w); },
      [](void *p, std::uint32_t a, std::uint8_t w, std::uint32_t v) { static_cast<World *>(p)->Put(a,v,w); return true; },
      [](void *p, std::uint32_t a, std::size_t n) -> const std::uint8_t * {
        auto &bytes = static_cast<World *>(p)->Bytes; return a <= bytes.size() && n <= bytes.size() - a ? bytes.data() + a : nullptr;
      },
      [](void *p, std::uint32_t a, std::size_t n) -> std::uint8_t * {
        auto &bytes = static_cast<World *>(p)->Bytes; return a <= bytes.size() && n <= bytes.size() - a ? bytes.data() + a : nullptr;
      },
      [](void *p, Call &call) { return static_cast<World *>(p)->Invoke(call); },
      [](void *p, const Hit &, std::uint32_t, std::uint32_t, bool applied) { Require(applied, "native application completed"); ++static_cast<World *>(p)->Applications; }};
  }
  std::optional<std::uint32_t> Hook(std::uint32_t pc, State &state) { return Sync.Hook(pc,state,Access()); }
  void Room(std::uint8_t room) { Put(Play + 0x4C30, room, 1); Sync.Refresh(Access()); }
  std::uint32_t Profile(std::uint16_t spawn) {
    for (const auto &f : LowNative::kFamilies) if (f.SpawnId == spawn) {
      Put(f.Profile + 2, 5, 1); Put(f.Profile + 12, f.Size); Put(f.Profile + 16, f.Init); Put(f.Profile + 20, f.Destroy); Put(f.Profile + 24, f.Update); return f.Profile;
    }
    if (const auto *f = HighNative::Find(spawn)) { Put(f->Profile + 24, f->SpawnUpdate); return f->Profile; }
    for (const auto &f : BossNative::kProfiles) if (f.SpawnId == spawn) { Put(f.Address + 24, f.Update); return f.Address; }
    Require(false, "fixture has native profile evidence"); return 0;
  }
  void Spawn(std::uint16_t spawn, std::uint16_t params, std::uint16_t row, std::uint32_t actor, std::uint8_t hp = 10,
             bool original = true, bool initialLoad = false) {
    const auto profile = Profile(spawn);
    Put(kOverlay + 32U * spawn + 0x14, profile); Put(actor + 0x144, kOverlay + 32U * spawn);
    Put(actor + 0x134, 0); Put(actor + 0x13C, At(profile + 24)); Put(actor + 0x140, 0x1234);
    Put(actor + 0x1C, params, 2); Put(actor + 2, BossNative::FindProfile(spawn,profile) ? 9 : 5, 1);
    Put(actor + 0xB7, hp, 1);
    State state; state.r[1] = Play; state.r[2] = spawn; state.r[13] = Stack;
    Put(Stack + 8, params);
    if (original) {
      Put(Rows + 16U * row, spawn, 2); Put(Rows + 16U * row + 14, params, 2);
      state.r[4] = Rows + 16U * row;
      if (initialLoad) {
        state.r[0] = Play + 0x208C; state.r[5] = state.r[4] + 16; state.r[6] = row;
        state.r[7] = Play + 0x5000; state.r[9] = Play; state.r[14] = 0x4522C4;
      } else {
        state.r[6] = state.r[4] + 16; state.r[7] = row;
        Hook(kOriginalCall,state);
        state.r[14] = 0xDEADC0DC; // this path captured provenance before the original call
      }
    }
    Hook(kSpawn,state);
    state.r[13] -= 0x58; state.r[4] = actor; Hook(kAllocated,state);
    state.r[0] = actor; Hook(kSpawnReturn,state);
    Require(Sync.Find(actor) != nullptr, "native allocation tracked even when unshareable");
  }
  void Child(std::uint32_t parent, std::uint16_t spawn, std::uint16_t params, std::uint32_t site, std::uint32_t actor, std::uint8_t hp = 8) {
    const auto profile = Profile(spawn);
    Put(kOverlay + 32U * spawn + 0x14,profile); Put(actor + 0x144,kOverlay + 32U * spawn);
    Put(actor + 0x134,0); Put(actor + 0x13C,At(profile + 24)); Put(actor + 0x140,0x1234);
    Put(actor + 0x1C,params,2); Put(actor + 2,BossNative::FindProfile(spawn,profile) ? 9 : 5,1); Put(actor + 0xB7,hp,1);
    Branch(site,kChild); State state; state.r[1] = parent; state.r[2] = Play; state.r[3] = spawn;
    state.r[13] = Stack; state.r[14] = site + 4; Hook(kChild,state);
    state.r[1] = Play; state.r[2] = spawn; state.r[4] = parent; state.r[13] = Stack - 0x28; state.r[14] = kChildReturn;
    Put(state.r[13] + 8,params); Hook(kSpawn,state);
    state.r[13] -= 0x58; state.r[4] = actor; Hook(kAllocated,state); state.r[0] = actor; Hook(kSpawnReturn,state);
    state.r[13] = Stack - 0x28; state.r[4] = parent; Hook(kChildReturn,state);
    Put(actor + 0x124,parent); Put(parent + 0x128,actor);
    Require(Sync.Find(actor) != nullptr,"explicit native wrapper allocation tracked");
  }
  void Select(std::uint32_t victim, std::uint32_t attacker = Player, std::uint8_t flags = 9) {
    constexpr std::uint32_t ac = 0x48000, element = 0x48100, at = 0x48200;
    Put(ac,victim); Put(element + 0x1C,at); Put(at,attacker); Put(at + 0x10,flags,1);
    State state; state.r[1] = at; state.r[2] = element; state.r[12] = ac; Hook(0x319254,state);
  }
  void NativeDeath(std::uint32_t actor) {
    for (const auto existing : Dying) if (existing == actor) return;
    Dying.push_back(actor); ++DeathSetups;
  }
  void FinishNativeDeaths() {
    for (const auto actor : Dying) if (At(actor + 0x13C)) {
      ++Drops; // native per-world reward creation, with no coordinator/reward gate
      Put(actor + 0x13C, 0); Put(actor + 0x140, 0);
    }
  }
  void NativeApply(State &state) {
    state.r[1] = At(state.r[0] + 0xB7,1); state.r[2] = At(state.r[0] + 0xB8,1);
    Hook(kDamageOperand,state); // exactly after the original two LDRB instructions
    state.r[1] = state.r[1] > state.r[2] ? state.r[1] - state.r[2] : 0;
    Put(state.r[0] + 0xB7,state.r[1],1); state.r[0] = state.r[1] & 255U;
  }
  void LocalHit(std::uint32_t actor, std::uint8_t amount, std::uint32_t site = 0x2663F8) {
    if (const auto *binding = Sync.Find(actor); binding && !binding->Contacts && !binding->SourceSeen) Select(actor);
    Put(actor + 0xB8, amount, 1);
    State state; state.r[0] = actor; state.r[14] = site + 4; state.r[13] = Stack;
    const auto update = At(actor + 0x13C);
    Require(!Hook(kApply,state), "local accepted damage is never redirected");
    Require(At(actor + 0x13C) == update, "observation leaves native update unchanged");
    NativeApply(state);
    if (state.r[0] == 0) { Put(actor + 0xA48,0x1213DC); NativeDeath(actor); }
  }
  void Source(std::uint32_t victim, std::uint32_t attacker, std::uint8_t amount, std::uint8_t flags = 9) {
    constexpr std::uint32_t ac = 0x48000, element = 0x48100;
    Select(victim,attacker ? attacker : Player,flags);
    State state; state.r[0] = victim; state.r[1] = At(victim + 0xB8,1) + amount; state.r[2] = ac; state.r[3] = element;
    Hook(0x31B024,state); Put(victim + 0xB8,state.r[1],1);
  }
  void ClearSource(std::uint32_t victim) {
    State state; state.r[0] = victim + 0xA0; Hook(0x47C938,state); Put(victim + 0xB8,0,1);
  }
  bool Invoke(Call &call) {
    ++NativeCalls; Require(!Sync.CaptureSafe(), "capture unsafe for native replay transaction only");
    call.EntryStack = 0xEF0000; call.ReturnPc = 0xFFF00000;
    State state; for (std::size_t i = 0; i < 4; ++i) state.r[i] = call.R[i];
    state.r[13] = call.EntryStack; state.r[14] = call.ReturnPc;
    if (call.Entry == kApply) {
      Hook(kApply,state); NativeApply(state);
    } else if (call.Entry == 0x266148) {
      const auto actor = call.R[0]; state.r[4] = actor; state.r[5] = call.R[1]; state.r[13] -= 56;
      Require(Hook(0x266170,state) == 0x266408, "original prologue enters verified native death block");
      Require(state.r[7] == 0, "native death operand initialized");
      Put(actor + 0xA48,0x1213DC); NativeDeath(actor);
      if (MakeReplayEffect) { MakeReplayEffect = false; Spawn(225,0,0,Effect,1,false); }
      Require(!Hook(0x266484,state), "last native receipt does not fabricate a redirect");
    } else if (call.Entry == 0x120948) {
      Require(At(call.R[0] + 0x724,2) == 0, "private native timer is never erased or bypassed");
      Put(call.R[0] + 0x708,0x3D6E2C); NativeDeath(call.R[0]);
    } else if (call.Entry == 0x1630A4) {
      state.r[4] = call.R[0]; state.r[6] = call.R[1]; state.r[13] -= 72;
      Require(Hook(0x1630BC,state) == 0x163210, "one-hit native accepted setup bypasses collision gates");
      Put(state.r[5] + 0x14,2,2); Put(state.r[4] + 0x498,0x104648);
      Require(Hook(0x163220,state) == 0x163414, "one-hit setup uses original early epilogue");
    } else if (call.Entry == 0x396C58) {
      state.r[4] = call.R[0]; state.r[7] = call.R[1]; state.r[13] -= 0x68;
      Require(Hook(0x396C7C,state) == 0x396E38, "encoded health enters native accepted arithmetic");
      auto stage = At(BossNative::kBarinadeState + 8,1);
      auto slot = BossNative::SignedByte(state.r[0]);
      if (slot <= 0) { ++stage; slot = BossNative::SignedByte(static_cast<std::uint32_t>(slot + 3)); }
      Put(BossNative::kBarinadeState + 8,stage,1); Put(BossNative::kBarinadeState + 11,static_cast<std::uint32_t>(slot),1);
      if (stage < 18) Require(Hook(0x396F98,state) == 0x396EE4, "native nonterminal epilogue selected");
      else NativeDeath(call.R[0]);
      Hook(0x396EE4,state);
    } else if (call.Entry == 0x395F64) {
      state.r[5] = call.R[0]; state.r[11] = call.R[1]; state.r[4] = BossNative::kBarinadeState; state.r[13] -= 0x50;
      Require(Hook(0x395F8C,state) == 0x3960A4,"body command enters original native accepted block");
      Put(BossNative::kBarinadeState,(At(BossNative::kBarinadeState,1) + 1) & 255U,1);
      Require(Hook(0x396110,state) == 0x3964B0,"body command retains finite native epilogue");
      state.r[13] = call.EntryStack; state.r[14] = call.ReturnPc;
      Require(Hook(0x3964D0,state) == call.ReturnPc,"body command returns through restored native LR");
    } else if (call.Entry == 0x262258) {
      state.r[4] = call.R[0]; state.r[0] = call.R[1]; state.r[13] -= 0x50;
      Require(Hook(0x26227C,state) == 0x2625DC,"Gohma enters her native death block");
      NativeDeath(call.R[0]);
      Require(Hook(0x262660,state) == 0x2624B8,"Gohma leaves through her native epilogue");
    } else {
      Require(false,"fixture refuses an unimplemented native entry"); return false;
    }
    for (std::size_t i = 0; i < 4; ++i) call.R[i] = state.r[i];
    return true;
  }
  void Apply() { Sync.Refresh(Access()); Sync.ApplyPending(Access()); Require(Sync.CaptureSafe(), "capture safe after native return"); }
};
Hit Take(World &world) { Hit hit; Require(world.Sync.Pop(hit),"accepted native hit queued"); return hit; }
void Deliver(World &from, World &to) {
  Hit hit; while (from.Sync.Pop(hit)) {
    const auto wire = Encode(hit); const auto decoded = Decode(wire);
    Require(decoded && *decoded == hit,"real wire round trip preserves original identity and accepted amount");
    Require(to.Sync.Receive(*decoded),"matching loaded actor admits copied hit");
  }
  to.Apply();
}
constexpr std::uint32_t A = 0x610000, B = 0x620000, C = 0x630000;

void CopiedOnceWithoutEchoOrStuns() {
  World sender, receiver;
  sender.Spawn(198,4,0,A); receiver.Spawn(198,4,0,B);
  sender.Sync.EndSession(); receiver.Sync.EndSession();
  Require(sender.Sync.Find(A) && receiver.Sync.Find(B),"ending session preserves offline original-spawn bindings");
  sender.Sync.Connected(true); receiver.Sync.Connected(true); // original provenance captured while offline
  receiver.Put(B + 0x11C,45,2); receiver.Put(B + 0xB8,99,1); receiver.Put(B + 0xB9,8,1);
  sender.LocalHit(A,3); Require(sender.At(A + 0xB7,1) == 7,"sender native damage proceeds immediately");
  Deliver(sender,receiver);
  Require(receiver.At(B + 0xB7,1) == 7,"accepted damage copied once despite recipient native invulnerability timer");
  Require(receiver.At(B + 0x11C,2) == 45 && receiver.At(B + 0xB8,1) == 99 && receiver.At(B + 0xB9,1) == 8,"no synchronized stuns, pending collision/effect mutation");
  Require(receiver.NativeCalls == 1 && receiver.Applications == 1,"one real native scalar application");
  Hit echo; Require(!receiver.Sync.Pop(echo),"native copied application never echoes"); receiver.Apply();
  Require(receiver.At(B + 0xB7,1) == 7,"drained hit is not applied on another refresh");
}
void RoomAdmissionAndNoCatchUp() {
  World sender, receiver; sender.Spawn(198,0,0,A); receiver.Spawn(198,0,0,B);
  sender.Sync.Connected(true); receiver.Sync.Connected(true); sender.LocalHit(A,2); const auto hit = Take(sender);
  receiver.Room(1); Require(!receiver.Sync.Receive(hit),"different room discards hit at admission");
  receiver.Room(0); receiver.Apply(); Require(receiver.At(B + 0xB7,1) == 10,"returning room has no catch-up");
  Require(receiver.Sync.Receive(hit),"same room admits hit"); receiver.Room(1); receiver.Room(0); receiver.Apply();
  Require(receiver.At(B + 0xB7,1) == 10,"room exit discards even already queued hit");
}
void InitialRoomSpawnsCopyAcceptedHits() {
  World sender, receiver;
  sender.Spawn(85,0,13,A,10,true,true); receiver.Spawn(85,0,13,B);
  sender.Sync.Connected(true); receiver.Sync.Connected(true);
  sender.Source(A,0,2);
  State accepted; accepted.r[4] = A; accepted.r[5] = 8; accepted.r[13] = World::Stack;
  sender.Hook(0x267234,accepted); sender.Put(A + 0xB7,8,1);
  const auto hit = Take(sender);
  Require(hit.Key.Row == 13 && hit.Amount == 2, "initial native room loop captures Deku Baba original row and accepted damage");
  Require(receiver.Sync.Receive(hit), "initial and later room spawn loops identify the same enemy");
  receiver.Apply();
  Require(receiver.At(B + 0xB7,1) == 8, "initially populated Deku Baba damage reaches the matching idle enemy");
}
void OriginalRowsAndNativeHomeMutation() {
  World sender, receiver; sender.Spawn(198,5,0,A); sender.Spawn(198,5,1,C);
  receiver.Spawn(198,5,1,A); receiver.Spawn(198,5,0,B);
  sender.Sync.Connected(true); receiver.Sync.Connected(true);
  receiver.Put(B + 8,0x47F00000); receiver.Put(B + 0x28,0xC4F00000); receiver.Put(B + 0x1C,99,2);
  sender.LocalHit(A,4); Deliver(sender,receiver);
  Require(receiver.At(B + 0xB7,1) == 6 && receiver.At(A + 0xB7,1) == 10,"original row selects duplicate profile despite address/list/home/params mutation");
  // Duplicate original identities are ambiguous, never resolved by proximity.
  receiver.Spawn(198,5,0,C); sender.LocalHit(A,1); const auto hit = Take(sender);
  Require(!receiver.Sync.Receive(hit),"duplicate original key is unshareable");
}
void SimultaneousAndMultipleAcceptedHits() {
  World left, right; left.Spawn(198,0,0,A); right.Spawn(198,0,0,B);
  left.Sync.Connected(true); right.Sync.Connected(true);
  left.LocalHit(A,2); right.LocalHit(B,3);
  const auto leftHit = Take(left), rightHit = Take(right);
  Require(left.Sync.Receive(rightHit) && right.Sync.Receive(leftHit),"simultaneous accepted hits both admitted");
  left.Apply(); right.Apply();
  Require(left.At(A + 0xB7,1) == 5 && right.At(B + 0xB7,1) == 5,"simultaneous hits add, not last-writer HP snapshots");
  left.LocalHit(A,1); left.LocalHit(A,1); Deliver(left,right);
  Require(right.At(B + 0xB7,1) == 3,"two accepted sites between refreshes remain two hits");
  left.Put(A + 0xB7,20,1); State state; left.Hook(0x4617B4,state);
  Hit hit; Require(!left.Sync.Pop(hit),"native healing or sentinel writes are never inferred as hits");
}
void NativeDeathsAndIndependentRewards() {
  World sender, receiver; sender.Spawn(198,0,0,A,2); receiver.Spawn(198,0,0,B,2);
  sender.Sync.Connected(true); receiver.Sync.Connected(true); sender.LocalHit(A,2); Deliver(sender,receiver);
  Require(sender.DeathSetups == 1 && receiver.DeathSetups == 1,"both sides run their native death paths");
  Require(receiver.At(B + 0x13C) != 0 && receiver.At(B + 0x140) != 0,"copied lethal does not zero native update/draw or generically kill actor");
  sender.FinishNativeDeaths(); receiver.FinishNativeDeaths();
  Require(sender.Drops == 1 && receiver.Drops == 1,"native rewards independently created in each world");
  receiver.FinishNativeDeaths(); Require(receiver.Drops == 1,"native lifecycle, not another host reward gate, owns retirement");
}
void UnshareableAndReusedActors() {
  World world; world.Spawn(198,0,0,A,10,false); world.Sync.Connected(true); world.LocalHit(A,2);
  Hit hit; Require(!world.Sync.Pop(hit) && world.At(A + 0xB7,1) == 8,"missing original identity stays native, without exception or false packet");
  World sender, receiver; sender.Spawn(198,0,0,A); receiver.Spawn(198,0,0,B);
  sender.Sync.Connected(true); receiver.Sync.Connected(true); sender.LocalHit(A,2); hit = Take(sender);
  Require(receiver.Sync.Receive(hit),"old native actor accepts pending hit");
  State state; state.r[4] = B; receiver.Hook(0x2DA290,state); receiver.Spawn(198,0,0,B);
  receiver.Apply(); Require(receiver.At(B + 0xB7,1) == 10,"native allocation serial prevents pending hit crossing pointer reuse");
}
void PrivateHealthAndNativeTimerDeferral() {
  World sender, receiver; sender.Spawn(39,0,0,A); receiver.Spawn(39,0,0,B);
  sender.Put(A + 0x764,12,2); receiver.Put(B + 0x764,12,2);
  sender.Sync.Connected(true); receiver.Sync.Connected(true);
  sender.Select(A);
  for (const auto amount : {3U,4U}) {
    State state; state.r[5] = A; state.r[7] = amount;
    sender.Hook(0x29ECB0,state); sender.Put(A + 0x764,sender.At(A + 0x764,2) - amount,2);
  }
  Deliver(sender,receiver);
  Require(receiver.At(B + 0x764,2) == 5 && receiver.At(B + 0xB7,1) == 10,"private halfword HP receives accepted hits, unrelated B7 untouched");
  World waiting; waiting.Spawn(43,0,0,A,1); waiting.Sync.Connected(true);
  Hit lethal{waiting.Sync.Find(A)->Key,0x1F5E24,1,HitKind::Scalar}; waiting.Put(A + 0x724,2,2);
  Require(waiting.Sync.Receive(lethal),"private accepted hit admitted"); waiting.Apply();
  Require(waiting.Sync.Find(A)->DeathPending && waiting.NativeCalls == 1,"timer-gated native lethal waits in same room after real scalar damage");
  waiting.Put(A + 0x724,0,2); waiting.Apply();
  Require(!waiting.Sync.Find(A)->DeathPending && waiting.At(A + 0x708) == 0x3D6E2C,"verified private native setup runs when original timer finishes");
  World canceled; canceled.Spawn(43,0,0,A,1); canceled.Sync.Connected(true); lethal.Key = canceled.Sync.Find(A)->Key;
  canceled.Put(A + 0x724,2,2); Require(canceled.Sync.Receive(lethal),"pending death admitted before room exit"); canceled.Apply();
  canceled.Room(1); canceled.Room(0); canceled.Put(A + 0x724,0,2); canceled.Apply();
  Require(canceled.At(A + 0x708) == 0,"deferred native continuation has no room reentry catch-up");
}
// Issue #77: her death leaves the heart and the blue warp at her height.
void GohmaDiesOnTheFloor() {
  World sender, receiver; sender.Spawn(40,0,0,A,3); receiver.Spawn(40,0,0,B,3);
  sender.Sync.Connected(true); receiver.Sync.Connected(true);
  receiver.Put(B + 0x22C,0x11AB80); // BossGoma_CeilingIdle
  sender.Select(A); State state; state.r[4] = A; state.r[8] = 3;
  sender.Hook(0x26256C,state); sender.Put(A + 0xB7,0,1);
  Deliver(sender,receiver);
  Require(receiver.DeathSetups == 0 && receiver.Sync.Find(B)->DeathPending,"a copied lethal waits while she is on the ceiling");
  receiver.Put(B + 0x22C,0x1249B0); receiver.Apply(); // BossGoma_FallJump
  Require(receiver.DeathSetups == 0,"and while she falls");
  receiver.Put(B + 0x22C,0x3EA048); receiver.Apply(); // BossGoma_FloorMain
  Require(receiver.DeathSetups == 1 && !receiver.Sync.Find(B)->DeathPending,"she dies once on the floor");
}
void OneHitAndEncodedNativeHealth() {
  World one; one.Spawn(47,0,0,A); one.Sync.Connected(true);
  Hit defeat{one.Sync.Find(A)->Key,0x163214,1,HitKind::Defeat};
  Require(one.Sync.Receive(defeat),"one-hit native defeat admitted"); one.Apply();
  Require(one.At(A + 0x514,2) == 2 && one.At(A + 0x498) == 0x104648,"one-hit native accepted continuation installs its own timer/action");
  World body; body.Spawn(186,0xFFFF,0,A); body.Sync.Connected(true);
  body.Put(0x58432C,World::Play); body.Put(BossNative::kBarinadeState + 0x18,0x49000);
  body.Put(BossNative::kBarinadeState + 8,15,1); body.Put(BossNative::kBarinadeState + 11,1,1);
  body.Put(A + 0xB7,77,1);
  Hit damage{body.Sync.Find(A)->Key,0x396E2C,4,HitKind::Barinade};
  Require(body.Sync.Receive(damage),"encoded native accepted damage admitted"); body.Apply();
  Require(body.At(BossNative::kBarinadeState + 8,1) == 16 && body.At(BossNative::kBarinadeState + 11,1) == 0,"encoded stage advances exactly once, preserving native signed-slot arithmetic");
  Require(body.At(A + 0xB7,1) == 77,"encoded phase data never mistaken for common HP");
}
void ReplayGeneratedDamageDoesNotEcho() {
  World world; world.Spawn(198,0,0,A,1); world.Spawn(198,0,1,B,20); world.Sync.Connected(true);
  world.MakeReplayEffect = true;
  Hit lethal{world.Sync.Find(A)->Key,0x2663F8,1,HitKind::Scalar};
  Require(world.Sync.Receive(lethal),"remote lethal admitted"); world.Apply();
  Require(world.Sync.Find(world.Effect)->RemoteOrigin,"unshareable native effect born during replay retains causal provenance");
  world.Source(B,world.Effect,2); world.LocalHit(B,2);
  Hit hit; Require(!world.Sync.Pop(hit),"later native damage caused by replay effect does not become an outgoing local hit");
  world.ClearSource(B); world.Source(B,0,1); world.Source(B,world.Effect,2); world.LocalHit(B,3);
  hit = Take(world); Require(hit.Amount == 1,"mixed native accepted sum copies only genuinely local contribution");
  Require(!world.Sync.Pop(hit),"mixed accepted event does not split into an echo event");
  world.ClearSource(B); world.LocalHit(B,1); Require(Take(world).Amount == 1,"native collision clear retires stale source filtering");
}
void BoundedQueuesAndMalformedWire() {
  World world; world.Spawn(198,0,0,A,255); world.Sync.Connected(true);
  for (std::size_t i = 0; i < kPending + 1; ++i) world.LocalHit(A,1);
  Hit hit; std::size_t count = 0; while (world.Sync.Pop(hit)) ++count;
  Require(count == kPending && world.Sync.Dropped() != 0 && world.At(A + 0xB7,1) == 126,"outgoing capacity bounded without suppressing local native damage");
  World receiver; receiver.Spawn(198,0,0,B,255); receiver.Sync.Connected(true);
  hit.Key = receiver.Sync.Find(B)->Key; hit.Site = 0x2663F8; hit.Amount = 1; hit.Kind = HitKind::Scalar;
  for (std::size_t i = 0; i < kPending; ++i) Require(receiver.Sync.Receive(hit),"last bounded incoming slot usable");
  Require(!receiver.Sync.Receive(hit),"incoming overflow rejected"); receiver.Apply();
  Require(receiver.At(B + 0xB7,1) == 127,"bounded incoming FIFO applies every admitted hit exactly once");
  const auto good = Encode(hit); Require(Decode(good) == hit,"valid minimal payload decodes");
  auto bad = good; bad[4] = 2; Require(!Decode(bad),"foreign payload version rejected");
  bad = good; bad[21] = 1; Require(!Decode(bad),"reserved bits rejected");
  bad = good; bad[20] = 5; Require(!Decode(bad),"lineage capacity validated before indexing");
  bad = good; bad[22] = 1; Require(!Decode(bad),"unused lineage bytes must be canonical zero");
  Require(!Decode(std::span<const std::uint8_t>(good.data(),good.size() - 1)),"truncated payload rejected");
  hit.Site = 0x1234; Require(!receiver.Sync.Receive(hit),"unknown native instruction site cannot authorize damage");
}
void BoundedActorRegistry() {
  World world;
  for (std::size_t i = 0; i < kActors; ++i) {
    world.Room(static_cast<std::uint8_t>(i / 255));
    world.Spawn(198,0,static_cast<std::uint16_t>(i % 255),0x610000 + static_cast<std::uint32_t>(0x4000 * i));
  }
  // Use the hook flow directly because the fixture's Spawn helper requires a
  // tracked allocation; this final native birth deliberately exceeds capacity.
  const std::uint32_t actor = 0xE20000; State state;
  world.Put(actor + 0x144,kOverlay + 32U * 198); world.Put(World::Rows + 32,198,2); world.Put(World::Rows + 46,0,2);
  state.r[1] = World::Play; state.r[2] = 198; state.r[4] = World::Rows + 32; state.r[6] = state.r[4] + 16; state.r[7] = 2; state.r[13] = World::Stack;
  world.Put(World::Stack + 8,0); world.Hook(kOriginalCall,state); world.Hook(kSpawn,state);
  state.r[13] -= 0x58; state.r[4] = actor; world.Hook(kAllocated,state);
  state.r[0] = actor; world.Hook(kSpawnReturn,state);
  Require(!world.Sync.Find(actor) && world.Sync.Dropped() != 0,"actor capacity overflow stays unshared without abort or guessing");
}
void NativeChildIdentityAndPlayerOwnedProjectiles() {
  World left, right; left.Spawn(153,0,0,A,34); right.Spawn(153,0,0,B,34);
  left.Child(A,171,8,0x1B0290,C); right.Child(B,171,8,0x1B04A4,A);
  Require(left.Sync.Find(C)->Key == right.Sync.Find(A)->Key,"alternative packed-child branches canonicalize same native generation slot");
  left.Sync.Connected(true); right.Sync.Connected(true); right.Put(B + 0xB7,26,1); right.Put(A + 8,0xFFFFFFFF);
  left.LocalHit(C,3,0x3AB20C); Deliver(left,right);
  Require(right.At(A + 0xB7,1) == 5,"native child identity remains original despite parent/private HP and home mutation");
  World causal; causal.Spawn(198,0,0,A,20); causal.Sync.Connected(true);
  State update; update.r[4] = World::Player; causal.Hook(0x461784,update);
  causal.Spawn(225,0,0,B,1,false); causal.Hook(0x4617B4,update);
  Require(causal.Sync.Find(B)->PlayerOrigin,"actual native Player update proves projectile birth, not actor ID");
  causal.Source(A,B,2,0x39); causal.LocalHit(A,2); Require(Take(causal).Amount == 2,"combined-allegiance projectile shares only with proven player birth");
  causal.ClearSource(A); update.r[4] = A; causal.Hook(0x461784,update);
  causal.Spawn(225,0,0,C,1,false); causal.Hook(0x4617B4,update);
  causal.Source(A,C,2,0x39); causal.LocalHit(A,2);
  Hit hit; Require(!causal.Sync.Pop(hit),"same projectile profile without player cause stays native/local");
  causal.ClearSource(A); causal.Source(A,C,1,0x11); causal.LocalHit(A,1);
  Require(!causal.Sync.Pop(hit),"ordinary enemy-origin collateral is never sent");
}
void PrivateSelectedCauseAndBarinadeCommands() {
  World sender, receiver; sender.Spawn(186,0xFFFF,0,A); receiver.Spawn(186,0xFFFF,0,B);
  sender.Sync.Connected(true); receiver.Sync.Connected(true);
  sender.Put(0x58432C,World::Play); receiver.Put(0x58432C,World::Play);
  sender.Put(A + 0xF90,0x395F64); receiver.Put(B + 0xF90,0x395F64);
  receiver.Put(BossNative::kBarinadeState,7,1); receiver.Put(BossNative::kBarinadeState + 8,5,1);
  sender.Select(A); State state; state.r[5] = A; state.r[4] = BossNative::kBarinadeState;
  Require(!sender.Hook(0x3960AC,state),"local accepted body command untouched"); Deliver(sender,receiver);
  Require(receiver.At(BossNative::kBarinadeState,1) == 8 && receiver.At(BossNative::kBarinadeState + 8,1) == 5,"copied body attack adds native command, not shared counter/phase snapshot");
  World environmental; environmental.Spawn(224,0,0,A); environmental.Sync.Connected(true); environmental.Select(A);
  state = {}; state.r[4] = A; environmental.Hook(0x246F70,state);
  Hit hit; Require(!environmental.Sync.Pop(hit),"nearby-fire environmental one-hit path stays local even alongside a player contact");
  environmental.Hook(0x247024,state); Require(Take(environmental).Kind == HitKind::Defeat,"actual player-selected collision defeat remains shared for same profile");
  World unknown; unknown.Spawn(198,0,0,A); unknown.Sync.Connected(true);
  unknown.Put(A + 0xB8,2,1); state = {}; state.r[0] = A; state.r[14] = 0x2663FC; unknown.Hook(kApply,state); unknown.NativeApply(state);
  Require(!unknown.Sync.Pop(hit) && unknown.At(A + 0xB7,1) == 8,"accepted damage without proven player cause is native/local, never guessed");
}
void MemoryResetDoesNotGuessLoadedActorIdentity() {
  World world; world.Spawn(198,0,0,A); world.Sync.Connected(true);
  world.Sync.Reset(); world.Sync.Connected(true); world.LocalHit(A,1);
  Hit hit; Require(!world.Sync.Pop(hit) && world.At(A + 0xB7,1) == 9,"memory replacement invalidates provenance without blocking native damage");
  world.Spawn(198,0,0,A); world.LocalHit(A,1);
  Require(Take(world).Key.Row == 0,"original native room reload establishes fresh shareable provenance");
}
} // namespace
int main() {
  CopiedOnceWithoutEchoOrStuns(); RoomAdmissionAndNoCatchUp(); InitialRoomSpawnsCopyAcceptedHits(); OriginalRowsAndNativeHomeMutation();
  SimultaneousAndMultipleAcceptedHits(); NativeDeathsAndIndependentRewards(); UnshareableAndReusedActors();
  PrivateHealthAndNativeTimerDeferral(); GohmaDiesOnTheFloor(); OneHitAndEncodedNativeHealth(); ReplayGeneratedDamageDoesNotEcho();
  BoundedQueuesAndMalformedWire(); BoundedActorRegistry();
  NativeChildIdentityAndPlayerOwnedProjectiles(); PrivateSelectedCauseAndBarinadeCommands();
  MemoryResetDoesNotGuessLoadedActorIdentity();
  std::puts("copied enemy accepted-hit tests passed");
}
