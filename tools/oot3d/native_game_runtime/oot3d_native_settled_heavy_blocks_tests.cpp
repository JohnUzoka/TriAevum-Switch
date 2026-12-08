#include "oot3d_native_settled_heavy_blocks.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
namespace Heavy = Oot3dNativeGame::LanSettledHeavyBlocks;
int gFailures = 0;
void Expect(bool condition, const char *message) {
  if (!condition) { std::fprintf(stderr, "FAIL: %s\n", message); ++gFailures; }
}
struct SpawnIdentity {
  std::uint16_t Id = Heavy::kActorId, Params = 0U;
  std::array<std::int16_t, 3> Position{}, Rotation{};
  bool operator==(const SpawnIdentity &) const = default;
};
struct Key { SpawnIdentity Spawn; std::uint8_t Index = 7U; bool operator==(const Key &) const = default; };
struct Transform {
  std::array<std::uint32_t, 3> Position{};
  std::array<std::int16_t, 3> Rotation{};
  bool operator==(const Transform &) const = default;
};
struct State {
  Key Identity;
  std::uint32_t Generation = 3U, Revision = 0U;
  Transform Value;
  std::uint8_t Lifecycle = Heavy::kInitial;
  bool operator==(const State &) const = default;
};
struct Actor { std::uint32_t Address = 0U, Action = 0U, Collision = 0U; State Observed; };
constexpr std::uint32_t kPlay = 0x1000U, kActor = 0x8000U, kPlayer = 0xC000U;
constexpr std::uint32_t kHandle = 0x1A000U, kCollisionModel = 0x1B000U, kGeometry = 0x1C000U;
constexpr std::uint32_t kSlot = 3U, kContext = kPlay + 0xAE8U, kRecord = kContext + kSlot * 0x6CU;
constexpr std::uint32_t kSwitchSentinel = 0x18000U;
std::uint32_t Bits(float value) { return std::bit_cast<std::uint32_t>(value); }

struct Memory {
  std::array<std::uint8_t, 0x24000> Bytes{};
  std::uint32_t ReadOnly = UINT32_MAX, FailWrite = UINT32_MAX;
  bool Freed = false;
  unsigned FreedReads = 0U, Writes = 0U;
  std::uint8_t Quest = 0U;
  bool Readable(std::uint32_t address, unsigned size) {
    if (Freed && address < kActor + 0x1E0U && address + size > kActor) { ++FreedReads; return false; }
    return address <= Bytes.size() && size <= Bytes.size() - address;
  }
  bool IsWritable(std::uint32_t address, unsigned size) const {
    return address <= Bytes.size() && size <= Bytes.size() - address &&
           !(address <= ReadOnly && ReadOnly - address < size);
  }
  bool Read8(std::uint32_t address, std::uint8_t *value) {
    if (address == 0x00587966U) { *value = Quest; return true; }
    if (!Readable(address, 1U)) return false; *value = Bytes[address]; return true;
  }
  bool Read16(std::uint32_t address, std::uint16_t *value) {
    if (!Readable(address, 2U)) return false;
    *value = static_cast<std::uint16_t>(Bytes[address] | (Bytes[address + 1U] << 8U)); return true;
  }
  bool Read32(std::uint32_t address, std::uint32_t *value) {
    if (!Readable(address, 4U)) return false;
    *value = 0U;
    for (unsigned byte = 0U; byte < 4U; ++byte) *value |= std::uint32_t(Bytes[address + byte]) << (byte * 8U);
    return true;
  }
  bool Write8(std::uint32_t address, std::uint8_t value) {
    if (!IsWritable(address, 1U) || address == FailWrite) return false;
    ++Writes; Bytes[address] = value; return true;
  }
  bool Write16(std::uint32_t address, std::uint16_t value) {
    if (!IsWritable(address, 2U) || address == FailWrite) return false;
    ++Writes;
    for (unsigned byte = 0U; byte < 2U; ++byte) Bytes[address + byte] = static_cast<std::uint8_t>(value >> (byte * 8U));
    return true;
  }
  bool Write32(std::uint32_t address, std::uint32_t value) {
    if (!IsWritable(address, 4U) || address == FailWrite) return false;
    ++Writes;
    for (unsigned byte = 0U; byte < 4U; ++byte) Bytes[address + byte] = static_cast<std::uint8_t>(value >> (byte * 8U));
    return true;
  }
  std::uint32_t U32(std::uint32_t address) { std::uint32_t value = 0U; Read32(address, &value); return value; }
  std::uint16_t U16(std::uint32_t address) { std::uint16_t value = 0U; Read16(address, &value); return value; }
  float F32(std::uint32_t address) { return std::bit_cast<float>(U32(address)); }
};

// Deterministic native consumer: matrices feed transformed triangle vertices,
// polygon planes and lookup membership in guest memory, not call-count-only
// success. Deletion makes actor reads illegal and unregisters receiver handles.
struct Native {
  Memory &Mem;
  std::vector<std::uint32_t> Calls;
  std::uint32_t FailPc = 0U;
  bool CorruptCollision = false, ReplaceModel = false, CorruptRender = false;
  unsigned Deletes = 0U, Rebuilds = 0U;
  std::array<float, 12> Matrix{};
  void Build(std::uint32_t actor) {
    constexpr float radians = 6.2831853071795864769F / 65536.0F;
    const float x = static_cast<std::int16_t>(Mem.U16(actor + 0xBCU)) * radians;
    const float y = static_cast<std::int16_t>(Mem.U16(actor + 0xBEU)) * radians;
    const float z = static_cast<std::int16_t>(Mem.U16(actor + 0xC0U)) * radians;
    const float sx = std::sin(x), cx = std::cos(x), sy = std::sin(y), cy = std::cos(y);
    const float sz = std::sin(z), cz = std::cos(z);
    // Native builder composes Ry * Rx * Rz, then receiver-owned scale.
    Matrix = {cy*cz+sy*sx*sz, -cy*sz+sy*sx*cz, sy*cx, Mem.F32(actor+0x28U),
              cx*sz, cx*cz, -sx, Mem.F32(actor+0x2CU),
              -sy*cz+cy*sx*sz, sy*sz+cy*sx*cz, cy*cx, Mem.F32(actor+0x30U)};
    for (unsigned row = 0U; row < 3U; ++row)
      for (unsigned column = 0U; column < 3U; ++column) Matrix[row*4U+column] *= Mem.F32(actor+0x54U+column*4U);
    for (unsigned index = 0U; index < Matrix.size(); ++index) Mem.Write32(actor+0x148U+index*4U, Bits(Matrix[index]));
  }
  std::array<float, 3> Point(const std::array<float, 3> &point) const {
    std::array<float, 3> result{};
    for (unsigned row = 0U; row < 3U; ++row)
      result[row] = Matrix[row*4U+3U] + Matrix[row*4U]*point[0] + Matrix[row*4U+1U]*point[1] + Matrix[row*4U+2U]*point[2];
    return result;
  }
  bool operator()(std::uint32_t pc, std::uint32_t arg0, std::uint32_t arg1) {
    Calls.push_back(pc);
    if (pc == FailPc) return false;
    if (pc == Heavy::kInit) {
      if (arg0 != kActor || arg1 != kPlay) return false;
      if (Mem.U16(kPlay + 0x104U) == 100U) Mem.Write16(kActor + 0x1CU, static_cast<std::uint16_t>((Mem.U16(kActor + 0x1CU) & 0xFF00U) | 4U));
      const auto variant = Mem.U16(kActor + 0x1CU) & 0xFFU;
      if (variant == 1U) {
        Mem.Write32(kActor + 0x13CU, 0U); Mem.Write32(kActor + 0x140U, 0U);
        Mem.Write32(kActor + 4U, Mem.U32(kActor + 4U) & ~1U);
        return true; // native switch-set suppression returns before action install
      }
      if (variant == 4U) {
        constexpr std::array<std::uint32_t, 3> position{0x44D50000U,0x44BC0000U,0x44010000U};
        constexpr std::array<std::int16_t, 3> rotation{Heavy::kFinalPitch,-16384,0};
        Mem.Write32(kActor + 0x1CCU, Heavy::kLandedAction);
        for (unsigned axis = 0U; axis < 3U; ++axis) {
          Mem.Write32(kActor + 0x28U + axis * 4U, position[axis]);
          Mem.Write16(kActor + 0xBCU + axis * 2U, static_cast<std::uint16_t>(rotation[axis]));
        }
      }
      Mem.Write32(kActor + 0x1CCU, Heavy::kInitialAction); // actual unconditional 0x277930 overwrite
      return true;
    }
    if (pc == Heavy::kLand) {
      if (arg0 != kActor || arg1 != kPlay || Mem.U16(kActor+0xBCU) != static_cast<std::uint16_t>(Heavy::kFinalPitch)) return false;
      if ((Mem.U16(kActor+0x1CU) & 0xFFU) == 4U) {
        constexpr std::array<std::uint32_t, 3> target{0x44D50000U,0x44BC0000U,0x44010000U};
        constexpr std::array<std::int16_t, 3> rotation{Heavy::kFinalPitch,-16384,0};
        for (unsigned axis = 0U; axis < 3U; ++axis) {
          Mem.Write32(kActor+0x28U+axis*4U,target[axis]);
          Mem.Write16(kActor+0xBCU+axis*2U,static_cast<std::uint16_t>(rotation[axis]));
          Mem.Write16(kActor+0x34U+axis*2U,static_cast<std::uint16_t>(rotation[axis]));
        }
      }
      if (Mem.U16(kPlay+0x104U)==13U && Mem.Bytes[kActor+3U]==14U && Mem.Quest==0U)
        Mem.Write32(kActor+0x2CU,0x43020000U);
      Mem.Write32(kActor+4U,Mem.U32(kActor+4U)&~0x30U);
      Mem.Write32(kActor+0x1CCU,Heavy::kLandedAction);
      return true;
    }
    if (pc == Heavy::kMatrixBuilder) {
      if (arg0 != kActor || arg1 != kPlay) return false;
      Build(arg0); return true;
    }
    if (pc == Heavy::kModelMatrix) {
      if (arg0 != kHandle || arg1 != kActor+0x148U) return false;
      for (unsigned index = 0U; index < 12U; ++index) Mem.Write32(kHandle+0x7CU+index*4U,Mem.U32(arg1+index*4U));
      if (CorruptRender) Mem.Write32(kHandle+0x88U,Bits(999.0F));
      return true;
    }
    if (pc == Heavy::kActorDelete) {
      if (arg0 != kActor || arg1 != kPlay || Mem.Freed) return false;
      ++Deletes;
      Mem.Write32(kRecord+4U,0U);
      Mem.Write16(kContext+0x151CU+kSlot*2U,3U);
      Mem.Write32(kPlay+0x209CU,0U);
      Mem.Write32(kHandle,0U);
      Mem.Freed = true;
      return true;
    }
    if (pc != Heavy::kDynaRebuild || arg0 != kPlay || arg1 != kContext) return false;
    ++Rebuilds;
    if (Mem.Freed) {
      Mem.Write32(kRecord+8U,0U);
      Mem.Write16(kContext+0x151CU+kSlot*2U,0U);
      Mem.Write32(kGeometry+0x60U,0U);
      Mem.Write8(kContext,0U);
      return true;
    }
    // Rebuild takes transforms from live actor, not packet or old slot.
    Build(kActor);
    for (unsigned axis = 0U; axis < 3U; ++axis) {
      Mem.Write32(kRecord+0x38U+axis*4U,Mem.U32(kActor+0x54U+axis*4U));
      Mem.Write16(kRecord+0x44U+axis*2U,Mem.U16(kActor+0xBCU+axis*2U));
      Mem.Write32(kRecord+0x4CU+axis*4U,Mem.U32(kActor+0x28U+axis*4U));
    }
    constexpr std::array<std::array<float, 3>, 3> source{{{0,400,0},{100,400,0},{0,400,100}}};
    std::array<std::array<float, 3>, 3> vertex{};
    for (unsigned index = 0U; index < 3U; ++index) {
      vertex[index] = Point(source[index]);
      for (unsigned axis = 0U; axis < 3U; ++axis) Mem.Write32(kGeometry+index*12U+axis*4U,Bits(vertex[index][axis]));
    }
    std::array<float, 3> a{}, b{}, n{};
    for (unsigned axis = 0U; axis < 3U; ++axis) { a[axis]=vertex[1][axis]-vertex[0][axis]; b[axis]=vertex[2][axis]-vertex[0][axis]; }
    n={a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
    float distance=0.0F;
    for (unsigned axis = 0U; axis < 3U; ++axis) { Mem.Write32(kGeometry+0x40U+axis*4U,Bits(n[axis])); distance-=n[axis]*vertex[0][axis]; }
    Mem.Write32(kGeometry+0x4CU,Bits(distance));
    Mem.Write32(kGeometry+0x60U,kGeometry);
    Mem.Write8(kContext,0U);
    if (CorruptCollision) Mem.Write32(kRecord+0x4CU,Bits(999.0F));
    if (ReplaceModel) Mem.Write32(kRecord+8U,kCollisionModel+4U);
    return true;
  }
};
struct Fixture {
  Memory Mem;
  Actor Block;
  Native Guest{Mem};
  Fixture(std::uint16_t params = 0U) {
    Block.Address=kActor; Block.Action=Heavy::kInitialAction; Block.Collision=kSlot;
    Block.Observed.Identity.Spawn.Params=params;
    Mem.Write16(kPlay+0x104U,13U);
    Mem.Write16(kActor,Heavy::kActorId);
    Mem.Write16(kActor+0x1CU,params);
    Mem.Write32(kActor+4U,0x20031U);
    Mem.Write32(kActor+0x138U,Heavy::kDestroy);
    Mem.Write32(kActor+0x13CU,Heavy::kUpdate);
    Mem.Write32(kActor+0x140U,Heavy::kHeavy.Draw);
    Mem.Write32(kActor+0x1CCU,Heavy::kInitialAction);
    Mem.Write32(kActor+0x1A4U,kSlot);
    Mem.Write32(kActor+0x1D4U,kHandle);
    Mem.Write32(kHandle,0xBEEFU);
    Mem.Write32(kActor+0x1D8U,0x12345678U);
    Mem.Write32(kActor+0x1DCU,0x23456789U);
    Mem.Write32(kPlay+0x20ACU,kPlayer);
    Mem.Write32(kPlay+0x209CU,kActor);
    Mem.Write32(kPlay+0x209CU+8U,kPlayer);
    Mem.Write8(kPlayer+0x81U,50U);
    Mem.Write32(kRecord+4U,kActor);
    Mem.Write32(kRecord+8U,kCollisionModel);
    Mem.Write16(kContext+0x151CU+kSlot*2U,1U);
    Mem.Write32(kSwitchSentinel,0xA5A55A5AU);
    for (unsigned axis = 0U; axis < 3U; ++axis) Mem.Write32(kActor+0x54U+axis*4U,Bits(1.0F));
    Guest(Heavy::kDynaRebuild,kPlay,kContext);
    Guest.Calls.clear(); Mem.Writes=0U;
  }
  State Landed() const {
    auto state=Block.Observed;
    state.Lifecycle=Heavy::kLanded; state.Revision=1U;
    state.Value.Position={Bits(1000.0F),Bits(200.0F),Bits(-600.0F)};
    state.Value.Rotation={Heavy::kFinalPitch,8192,0};
    if ((state.Identity.Spawn.Params & 0xFFU)==4U) {
      state.Value.Position={0x44D50000U,0x44BC0000U,0x44010000U};
      state.Value.Rotation={Heavy::kFinalPitch,-16384,0};
    }
    return state;
  }
};

void TestClassificationAndTransitions() {
  Expect(Heavy::kHeavy.Id==0x92U && Heavy::kSpirit.Id==0x1D5U && Heavy::kHeavy.ActionOffset==0x1CCU,
         "family descriptors distinguish native owners/layouts");
  Expect(!Heavy::kSpirit.Movable && !Heavy::Supported(Heavy::kSpiritActorId,9U) && !Heavy::Supported(Heavy::kSpiritActorId,12U),
         "Spirit's static flag-gated blocks are not invented moving variants");
  for (auto params : {0U,0xFF00U,0x401U,4U}) Expect(Heavy::Supported(Heavy::kActorId,params),"solid/breakable/fixed Heavy variants supported");
  for (auto params : {2U,3U,5U,255U}) Expect(!Heavy::Supported(Heavy::kActorId,params),"debris and undocumented defaults rejected");
  Expect(Heavy::Idle(Heavy::kInitialAction) && Heavy::Idle(Heavy::kLandedAction) &&
         Heavy::Moving(Heavy::kLift) && Heavy::Moving(Heavy::kFly) && Heavy::Moving(Heavy::kLand),"native actions classified");
  Fixture f;
  auto landed=f.Landed(), initial=f.Block.Observed;
  Expect(Heavy::ValidState(landed) && Heavy::AllowsTransition(initial,landed),"initial to native settled pose allowed");
  Expect(!Heavy::AllowsTransition(landed,initial),"same-incarnation reset disallowed");
  auto relocated=landed; relocated.Value.Position[0]=Bits(2000.0F);
  Expect(!Heavy::AllowsTransition(landed,relocated),"native terminal no-op cannot propose another settled relocation");
  auto stale=landed; --stale.Generation;
  Expect(!Heavy::AllowsTransition(initial,stale),"different incarnation cannot propose transition");
  auto wrong=landed; wrong.Value.Rotation[0]=0;
  Expect(!Heavy::ValidState(wrong),"continuous flying pitch is not a settled transform");
  wrong=initial; wrong.Value.Position[0]=Bits(1.0F);
  Expect(!Heavy::ValidState(wrong),"initial lifecycle cannot smuggle a teleport");
  wrong=landed; wrong.Value.Position[0]=0x7FC00000U;
  Expect(!Heavy::ValidState(wrong),"nonfinite native transform rejected");
  Fixture breakable(0x401U);
  auto removed=breakable.Block.Observed; removed.Lifecycle=Heavy::kRemoved;
  Expect(Heavy::ValidState(removed) && Heavy::AllowsTransition(breakable.Block.Observed,removed) &&
         !Heavy::AllowsTransition(removed,breakable.Block.Observed),"broken tombstone remains terminal until native respawn");
}
void TestLandedCollisionAndHandles() {
  Fixture f;
  const auto state=f.Landed();
  Expect(Heavy::Apply(f.Mem,kPlay,f.Block,state,f.Guest),"native landing consumed");
  Expect(f.Block.Observed==state && f.Block.Action==Heavy::kLandedAction && f.Guest.Rebuilds==2U,"published only after repair");
  Expect(f.Guest.Calls==std::vector<std::uint32_t>{Heavy::kLand,Heavy::kMatrixBuilder,Heavy::kModelMatrix,Heavy::kDynaRebuild},
         "completion, receiver render and collision run in native order");
  Expect(f.Mem.U32(kRecord+4U)==kActor && f.Mem.U32(kRecord+8U)==kCollisionModel &&
         f.Mem.U32(kActor+0x1D4U)==kHandle && f.Mem.U32(kActor+0x1D8U)==0x12345678U &&
         f.Mem.U32(kActor+0x1DCU)==0x23456789U,"collision registration and every receiver model handle preserved");
  Expect(f.Mem.U32(kActor+4U)==0x20001U && f.Mem.U32(kSwitchSentinel)==0xA5A55A5AU,"native clears carry flags without progression forcing");
  for (unsigned axis=0U; axis<3U; ++axis) {
    Expect(f.Mem.U32(kRecord+0x2CU+axis*4U)==state.Value.Position[axis] &&
           f.Mem.U32(kRecord+0x4CU+axis*4U)==state.Value.Position[axis] &&
           f.Mem.U16(kRecord+0x24U+axis*2U)==static_cast<std::uint16_t>(state.Value.Rotation[axis]),"previous/current collision rebased, no platform delta");
    Expect(f.Mem.U32(kActor+0x108U+axis*4U)==state.Value.Position[axis],"native previous actor position rebased");
    Expect(f.Mem.U32(kHandle+0x7CU+axis*16U+12U)==state.Value.Position[axis],"receiver model matrix displays canonical translation");
  }
  // Local native model point (0,400,0) is both the first collision vertex
  // and the throw pivot. Plane and spatial-list consumers see the new pose.
  float plane=f.Mem.F32(kGeometry+0x4CU);
  for (unsigned axis=0U; axis<3U; ++axis) {
    const float expected=f.Guest.Point({0,400,0})[axis];
    Expect(std::abs(f.Mem.F32(kGeometry+axis*4U)-expected)<0.01F &&
           std::abs(f.Mem.F32(kActor+8U+axis*4U)-expected)<0.01F,"native rotated collision/pivot agree, no copied remote home");
    plane+=f.Mem.F32(kGeometry+0x40U+axis*4U)*f.Mem.F32(kGeometry+axis*4U);
  }
  Expect(std::abs(plane)<1.0F && f.Mem.U32(kGeometry+0x60U)==kGeometry,"native plane and lookup list repaired");
  Expect(f.Block.Observed.Identity.Spawn.Position==std::array<std::int16_t,3>{0,0,0},"identity retains original spawn, not moving native pivot");
  Expect(!Heavy::Apply(f.Mem,kPlay,f.Block,State{state.Identity,state.Generation,2U,{},Heavy::kInitial},f.Guest),"landed actor cannot be forced back into initial");
}
void TestNativeFixedLanding() {
  Fixture f(4U);
  const auto state=f.Landed();
  Expect(Heavy::Apply(f.Mem,kPlay,f.Block,state,f.Guest),"fixed native type4 landing supported");
  Expect(f.Mem.U16(kActor+0x34U)==static_cast<std::uint16_t>(Heavy::kFinalPitch) &&
         f.Mem.U16(kActor+0x36U)==0xC000U,"native fixed landing sets its own world rotations");
  Fixture override;
  override.Mem.Write16(kPlay+0x104U,0x64U);
  override.Mem.Write16(kActor+0x1CU,4U);
  auto fixed=override.Landed(); fixed.Value=state.Value;
  Expect(Heavy::Apply(override.Mem,kPlay,override.Block,fixed,override.Guest),"scene0x64 native params override retains original type0 identity");
  Fixture malformed(4U);
  auto wrong=malformed.Landed(); wrong.Value.Position[0]=Bits(12.0F);
  Expect(!Heavy::Apply(malformed.Mem,kPlay,malformed.Block,wrong,malformed.Guest) && malformed.Guest.Calls.empty(),"type4 is not a universal teleport");
  Fixture room;
  room.Mem.Write8(kActor+3U,14U);
  auto adjusted=room.Landed(); adjusted.Value.Position[1]=0x43020000U;
  Expect(Heavy::Apply(room.Mem,kPlay,room.Block,adjusted,room.Guest),"native scene13/room14 normal-quest y130 correction supported");
  Fixture invalidRoom;
  invalidRoom.Mem.Write8(kActor+3U,14U);
  Expect(!Heavy::Apply(invalidRoom.Mem,kPlay,invalidRoom.Block,invalidRoom.Landed(),invalidRoom.Guest) &&
         invalidRoom.Guest.Calls.empty(),"impossible native room landing rejected before mutation");
}

void TestSwitchInitializedFixedOwner() {
  Fixture f(0x100U);
  f.Block.Observed.Identity.Index = 1U;
  f.Block.Observed.Identity.Spawn.Position = {3003,1186,517};
  f.Block.Observed.Identity.Spawn.Rotation = {0,-16384,0};
  f.Block.Observed.Value.Position = {Bits(3003),Bits(1186),Bits(517)};
  f.Block.Observed.Value.Rotation = f.Block.Observed.Identity.Spawn.Rotation;
  f.Mem.Write16(kPlay + 0x104U, 100U);
  for (unsigned axis = 0U; axis < 3U; ++axis) {
    f.Mem.Write32(kActor + 8U + axis * 4U, f.Block.Observed.Value.Position[axis]);
    f.Mem.Write32(kActor + 0x28U + axis * 4U, f.Block.Observed.Value.Position[axis]);
    f.Mem.Write16(kActor + 0x14U + axis * 2U, static_cast<std::uint16_t>(f.Block.Observed.Identity.Spawn.Rotation[axis]));
  }
  Expect(f.Guest(Heavy::kInit,kActor,kPlay) && f.Mem.U32(kActor + 0x1CCU) == Heavy::kInitialAction,
         "switch-set type4 Init really overwrites its temporary Landed action with Initial");
  auto strict = f.Block;
  Expect(!Heavy::Observe(f.Mem,kPlay,strict), "fixed Init pose is not falsely accepted as a settled Initial state");
  f.Guest.Calls.clear();
  Expect(Heavy::CompleteInitializationLanding(f.Mem,kPlay,f.Block,f.Guest), "native landing completion reconciles a switch-initialized scene100 owner");
  Expect(f.Guest.Calls == std::vector<std::uint32_t>{Heavy::kLand,Heavy::kMatrixBuilder,Heavy::kModelMatrix,Heavy::kDynaRebuild},
         "initialization repair executes actual landing once before model and dynamic collision rebuild");
  Expect(Heavy::Observe(f.Mem,kPlay,f.Block) && f.Block.Observed.Lifecycle == Heavy::kLanded &&
         f.Mem.U32(kActor + 0x1CCU) == Heavy::kLandedAction && f.Block.Observed.Identity.Spawn.Params == 0x100U &&
         f.Block.Observed.Identity.Spawn.Position == std::array<std::int16_t,3>{3003,1186,517},
         "native terminal action is reached while original scene100 spawn provenance remains immutable");
  const auto expected = f.Guest.Point({0,400,0});
  Expect(f.Mem.F32(kGeometry) == expected[0] && f.Mem.F32(kGeometry + 4U) == expected[1] &&
         f.Mem.U32(kGeometry + 0x60U) == kGeometry && f.Mem.U32(kRecord + 4U) == kActor &&
         f.Mem.U32(kRecord + 8U) == kCollisionModel && f.Mem.U32(kActor + 0x1D4U) == kHandle,
         "initialized fixed landing updates real mesh/query membership and preserves local handles");
  Expect(f.Mem.U32(kRecord + 0x2CU) == f.Mem.U32(kRecord + 0x4CU) &&
         f.Mem.U32(kHandle + 0x88U) == f.Mem.U32(kActor + 0x28U) && f.Mem.U32(kSwitchSentinel) == 0xA5A55A5AU,
         "fixed initialization synchronizes rendered and previous collision transforms without progression writes");
  Fixture contact(4U);
  contact.Guest(Heavy::kInit,kActor,kPlay); contact.Mem.Write8(kActor + 0x1B8U,4U); contact.Guest.Calls.clear();
  Expect(!Heavy::CompleteInitializationLanding(contact.Mem,kPlay,contact.Block,contact.Guest) && contact.Guest.Calls.empty(),
         "natural initialized fixed owner defers native landing when local contact exists");
}
void TestContactAndMovingDeferral() {
  for (auto action : {Heavy::kLift,Heavy::kFly,Heavy::kLand}) {
    Fixture f; f.Mem.Write32(kActor+0x1CCU,action);
    Expect(!Heavy::Apply(f.Mem,kPlay,f.Block,f.Landed(),f.Guest) && f.Guest.Calls.empty() && f.Mem.Writes==1U,
           "local lift/throw/landing defers without guest writes or native calls");
  }
  for (unsigned contact=0U; contact<6U; ++contact) {
    Fixture f;
    if (contact==0U) f.Mem.Write32(kActor+0x124U,kPlayer);
    if (contact==1U) f.Mem.Write32(kActor+0x1A8U,Bits(1.0F));
    if (contact==2U) f.Mem.Write8(kActor+0x1B8U,1U);
    if (contact==3U) f.Mem.Write32(kPlayer+0x172CU,kActor);
    if (contact==4U) f.Mem.Write8(kPlayer+0x81U,kSlot);
    if (contact==5U) f.Mem.Write32(kPlayer+0x1714U,0x10U);
    const auto writes=f.Mem.Writes;
    Expect(!Heavy::Apply(f.Mem,kPlay,f.Block,f.Landed(),f.Guest) && f.Guest.Calls.empty() && f.Mem.Writes==writes,
           "carried/pushed/ridden/contact-sensitive receiver deferred");
  }
  Fixture wrongOwner; wrongOwner.Mem.Write32(kRecord+4U,kPlayer);
  Expect(!Heavy::Apply(wrongOwner.Mem,kPlay,wrongOwner.Block,wrongOwner.Landed(),wrongOwner.Guest),"wrong local registration owner rejected");
}
void TestBreakHookAndNativeDeletion() {
  Fixture f(0x401U);
  f.Mem.Write32(kActor+0x1CCU,Heavy::kFly);
  f.Mem.Write16(kActor+0xBCU,1234U);
  Expect(!Heavy::Observe(f.Mem,kPlay,f.Block),"flight is not emitted as settled state");
  Expect(Heavy::DescribeState(f.Mem,kPlay,f.Block,Heavy::kBreakHook) && f.Block.Observed.Lifecycle==Heavy::kRemoved,
         "pre-kill hook captures native break tombstone with exact incarnation");
  Fixture receiver(0x401U);
  auto removed=receiver.Block.Observed; removed.Lifecycle=Heavy::kRemoved; removed.Revision=1U;
  Expect(Heavy::Apply(receiver.Mem,kPlay,receiver.Block,removed,receiver.Guest),"terminal break deletes receiver native owner");
  Expect(receiver.Guest.Calls==std::vector<std::uint32_t>{Heavy::kActorDelete,Heavy::kDynaRebuild} &&
         receiver.Guest.Deletes==1U && receiver.Mem.Freed && receiver.Mem.FreedReads==0U,"destroy/unlink/free once, never read freed actor");
  Expect(receiver.Mem.U32(kRecord+4U)==0U && receiver.Mem.U32(kRecord+8U)==0U &&
         receiver.Mem.U16(kContext+0x151CU+kSlot*2U)==0U && receiver.Mem.U32(kGeometry+0x60U)==0U,
         "removed native collision and query lists cannot remain active");
  Expect(receiver.Block.Address==0U && receiver.Block.Observed==removed && receiver.Mem.U32(kSwitchSentinel)==0xA5A55A5AU,
         "tombstone retained, no remote handles or flag forcing");
  Fixture solid;
  solid.Mem.Write32(kActor+0x1CCU,Heavy::kFly);
  Expect(!Heavy::DescribeState(solid.Mem,kPlay,solid.Block,Heavy::kBreakHook),"solid room destruction is not a break tombstone");
  Fixture suppressed(0x401U);
  suppressed.Mem.Write32(kActor+0x13CU,0U); suppressed.Mem.Write32(kActor+0x140U,0U);
  Expect(Heavy::Observe(suppressed.Mem,kPlay,suppressed.Block) && suppressed.Block.Observed.Lifecycle==Heavy::kRemoved,
         "native init switch suppression observed as removed");
  suppressed.Mem.Write32(kActor + 0x1CCU,0U);
  Expect(Heavy::ObserveInitializationRetirement(suppressed.Mem,kPlay,suppressed.Block),
         "native killed-before-first-Update initialization has a distinct NULL-action removal outcome");
  Fixture roomDestroyed(0x401U);
  roomDestroyed.Mem.Write32(kActor + 0x13CU,0U); roomDestroyed.Mem.Write32(kActor + 0x140U,0U);
  Expect(!Heavy::ObserveInitializationRetirement(roomDestroyed.Mem,kPlay,roomDestroyed.Block),
         "ordinary room destruction of an initialized heavy owner is not Init suppression");
  auto suppressedState=suppressed.Block.Observed;
  Expect(Heavy::Apply(suppressed.Mem,kPlay,suppressed.Block,suppressedState,suppressed.Guest) &&
         suppressed.Guest.Deletes==1U && suppressed.Mem.FreedReads==0U,"already native-killed/suppressed owner still cleaned exactly once");
}
void TestResetGenerationAndFailure() {
  Fixture f;
  auto stale=f.Landed(); --stale.Generation;
  Expect(!Heavy::Apply(f.Mem,kPlay,f.Block,stale,f.Guest) && f.Guest.Calls.empty(),"previous incarnation packet cannot touch respawn");
  auto initial=f.Block.Observed; ++initial.Revision;
  Expect(Heavy::Apply(f.Mem,kPlay,f.Block,initial,f.Guest) && f.Guest.Calls.empty(),"native fresh initial pose needs no re-init/allocation");
  Fixture respawn(1U); ++respawn.Block.Observed.Generation;
  auto oldLife=respawn.Block.Observed; --oldLife.Generation; oldLife.Lifecycle=Heavy::kRemoved;
  Expect(!Heavy::Apply(respawn.Mem,kPlay,respawn.Block,oldLife,respawn.Guest) &&
         Heavy::Apply(respawn.Mem,kPlay,respawn.Block,respawn.Block.Observed,respawn.Guest),"new native incarnation resets initial without accepting previous tombstone");
  Fixture readonly; readonly.Mem.ReadOnly=kActor+0xBCU;
  Expect(!Heavy::Apply(readonly.Mem,kPlay,readonly.Block,readonly.Landed(),readonly.Guest) && readonly.Guest.Calls.empty(),"preflight failure does not mutate native state");
  for (auto pc : {Heavy::kLand,Heavy::kMatrixBuilder,Heavy::kModelMatrix,Heavy::kDynaRebuild}) {
    Fixture broken; broken.Guest.FailPc=pc;
    bool fatal=false;
    try { Heavy::Apply(broken.Mem,kPlay,broken.Block,broken.Landed(),broken.Guest); }
    catch (const std::runtime_error &error) { fatal=std::strstr(error.what(),"must not resume")!=nullptr; }
    Expect(fatal && broken.Block.Observed.Revision==0U,"native repair failure stops guest, never reports applied state");
  }
  for (unsigned corruption=0U; corruption<3U; ++corruption) {
    Fixture broken;
    broken.Guest.CorruptCollision=corruption==0U; broken.Guest.ReplaceModel=corruption==1U;
    broken.Guest.CorruptRender=corruption==2U;
    bool fatal=false;
    try { Heavy::Apply(broken.Mem,kPlay,broken.Block,broken.Landed(),broken.Guest); }
    catch (const std::runtime_error &) { fatal=true; }
    Expect(fatal && broken.Block.Observed.Revision==0U,"native collision/model/render mismatch fails closed");
  }
  Fixture partial; partial.Mem.FailWrite=kActor+0x2CU;
  bool fatal=false;
  try { Heavy::Apply(partial.Mem,kPlay,partial.Block,partial.Landed(),partial.Guest); }
  catch (const std::runtime_error &) { fatal=true; }
  Expect(fatal && partial.Guest.Calls.empty() && partial.Block.Observed.Revision==0U,"partial guest write is not a resumable failure");
  Fixture removal(1U); removal.Guest.FailPc=Heavy::kDynaRebuild;
  auto removed=removal.Block.Observed; removed.Lifecycle=Heavy::kRemoved;
  fatal=false;
  try { Heavy::Apply(removal.Mem,kPlay,removal.Block,removed,removal.Guest); }
  catch (const std::runtime_error &) { fatal=true; }
  Expect(fatal && removal.Guest.Deletes==1U && removal.Mem.FreedReads==0U && removal.Block.Observed.Lifecycle==Heavy::kInitial,
         "terminal cleanup failure cannot resume or read freed owner");
}
} // namespace

int main() {
  TestClassificationAndTransitions();
  TestLandedCollisionAndHandles();
  TestNativeFixedLanding();
  TestSwitchInitializedFixedOwner();
  TestContactAndMovingDeferral();
  TestBreakHookAndNativeDeletion();
  TestResetGenerationAndFailure();
  if (gFailures!=0) return 1;
  std::puts("native settled heavy block tests passed");
  return 0;
}
