#include "oot3d_native_settled_crates.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

namespace {
namespace Crates = Oot3dNativeGame::LanSettledCrates;
void Require(bool value, const char *message) {
  if (!value) { std::fprintf(stderr, "settled crates: %s\n", message); std::abort(); }
}
struct SpawnIdentity {
  std::uint16_t Id = Crates::kActorId, Params = 0x8041U;
  std::array<std::int16_t, 3> Position{750,1490,-500}, Rotation{0,16384,0};
  bool operator==(const SpawnIdentity &) const = default;
};
struct Key {
  SpawnIdentity Spawn;
  std::uint8_t Index = 7U;
  bool operator==(const Key &) const = default;
};
struct Transform {
  std::array<std::uint32_t, 3> Position{};
  std::array<std::int16_t, 3> Rotation{};
  bool operator==(const Transform &) const = default;
};
struct State {
  Key Identity;
  std::uint32_t Generation = 1U, Revision = 0U;
  Transform Value;
  std::uint8_t Lifecycle = Crates::kNativeIdle;
  bool operator==(const State &) const = default;
};
struct Actor {
  std::uint32_t Address = 0x10000U, Action = Crates::kIdle, Collision = 3U;
  State Observed;
  bool MovingLocally = false, PendingSettle = false, ReportedRemoved = false, Reinitialize = false;
};
std::uint32_t Bits(float value) { return std::bit_cast<std::uint32_t>(value); }
struct Memory {
  std::map<std::uint32_t, std::uint8_t> Bytes;
  std::uint32_t Unwritable = 0U, FailWrite = 0U, FailRead = 0U, Writes = 0U;
  bool PersistentFailure = false, Freed = false;
  bool Read8(std::uint32_t address, std::uint8_t *value) {
    Require(!Freed || address < 0x10000U || address >= 0x101E0U, "never inspect actor after native delete");
    if (FailRead != 0U && address == FailRead) return false;
    *value = Bytes[address]; return true;
  }
  bool Read16(std::uint32_t address, std::uint16_t *value) {
    std::uint8_t a = 0U, b = 0U;
    if (!Read8(address,&a) || !Read8(address + 1U,&b)) return false;
    *value = static_cast<std::uint16_t>(a | (std::uint16_t(b) << 8U)); return true;
  }
  bool Read32(std::uint32_t address, std::uint32_t *value) {
    std::uint16_t a = 0U, b = 0U;
    if (!Read16(address,&a) || !Read16(address + 2U,&b)) return false;
    *value = a | (std::uint32_t(b) << 16U); return true;
  }
  bool IsWritable(std::uint32_t address, std::size_t size) {
    return Unwritable == 0U || Unwritable < address || Unwritable - address >= size;
  }
  bool Write8(std::uint32_t address, std::uint8_t value) {
    if (!IsWritable(address,1U)) return false;
    if (FailWrite != 0U && address == FailWrite) {
      if (!PersistentFailure) FailWrite = 0U;
      return false;
    }
    ++Writes; Bytes[address] = value; return true;
  }
  bool Write16(std::uint32_t address, std::uint16_t value) {
    return Write8(address,static_cast<std::uint8_t>(value)) &&
           Write8(address + 1U,static_cast<std::uint8_t>(value >> 8U));
  }
  bool Write32(std::uint32_t address, std::uint32_t value) {
    return Write16(address,static_cast<std::uint16_t>(value)) &&
           Write16(address + 2U,static_cast<std::uint16_t>(value >> 16U));
  }
  std::uint32_t Word(std::uint32_t address) {
    std::uint32_t value = 0U; Require(Read32(address,&value), "fixture word readable"); return value;
  }
  std::uint16_t Half(std::uint32_t address) {
    std::uint16_t value = 0U; Require(Read16(address,&value), "fixture halfword readable"); return value;
  }
  float Float(std::uint32_t address) { return std::bit_cast<float>(Word(address)); }
};

// Deterministic consumers of the real adapter contract. Native rebuild derives
// transformed vertices, polygon planes and the query list from OWN registration;
// render derives a model matrix from OWN scale/shape/pose. Tests assert consumer
// geometry and queries, not just which callback PCs were emitted.
struct Consumer {
  Memory Mem;
  Actor Block;
  static constexpr std::uint32_t Play = 0x20000U, Player = 0x30000U, Handle = 0x40000U,
      OtherHandle = 0x41000U, Header = 0x50000U, FloorPoly = 0x51000U;
  struct Vertex { float X, Y, Z; };
  std::array<Vertex, 4> Top{};
  float Plane = 0.0F;
  std::vector<std::uint32_t> Calls;
  std::uint32_t FailPc = 0U;
  bool PersistentNativeFailure = false, SkipCollision = false, SkipRender = false,
      Support = true, WrongFloor = false, QueryListed = true, CorruptHandle = false;
  explicit Consumer(SpawnIdentity spawn = {}, std::uint8_t index = 7U) {
    auto &state = Block.Observed;
    state.Identity.Spawn = spawn; state.Identity.Index = index;
    state.Value.Rotation = state.Identity.Spawn.Rotation;
    Mem.Write16(Play + 0x104U,spawn.Params == 4U ? 95U : 76U);
    Mem.Write16(Block.Address,Crates::kActorId);
    Mem.Write16(Block.Address + 0x1CU,state.Identity.Spawn.Params);
    Mem.Write32(Block.Address + 4U,0x80400031U);
    Mem.Write32(Block.Address + 0x138U,Crates::kCrate.Destroy);
    Mem.Write32(Block.Address + 0x13CU,Crates::kCrate.Update);
    Mem.Write32(Block.Address + 0x140U,Crates::kCrate.Draw);
    Mem.Write32(Block.Address + 0x1BCU,Crates::kIdle);
    Mem.Write32(Block.Address + 0x1A4U,Block.Collision);
    Mem.Write32(Block.Address + 0x1DCU,Handle);
    Mem.Write32(Block.Address + 0x1D8U,50U);
    Mem.Write32(Block.Address + 0x7CU,FloorPoly);
    Mem.Write32(Record() + 4U,Block.Address);
    Mem.Write32(Record() + 8U,Header);
    Mem.Write16(Play + 0xAE8U + 0x151CU + Block.Collision * 2U,1U);
    Mem.Write32(Play + 0x20ACU,Player);
    Mem.Write32(Play + 0x209CU,Block.Address);
    Mem.Write32(Block.Address + 0x130U,Player);
    Mem.Write8(Block.Address + 0x81U,50U);
    Mem.Write8(Player + 0x81U,50U);
    Mem.Write16(Block.Address + 0x1B0U,16384U);
    Mem.Write16(Block.Address + 0x36U,16384U);
    Mem.Write16(Block.Address + 0x1C0U,9U); // local cooldown is not transported
    Mem.Write32(Block.Address + 0x1C4U,Bits(1.0F));
    Mem.Write32(Block.Address + 0x1C8U,Bits(0.0F));
    Mem.Write32(Block.Address + 0x1D4U,Bits(-2.0F)); // native last-push direction
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      const auto bits = Bits(static_cast<float>(state.Identity.Spawn.Position[axis]));
      state.Value.Position[axis] = bits;
      Mem.Write32(Block.Address + 8U + axis * 4U,bits);
      Mem.Write32(Block.Address + 0x28U + axis * 4U,bits);
      Mem.Write32(Block.Address + 0x108U + axis * 4U,bits);
      Mem.Write32(Block.Address + 0x54U + axis * 4U,Bits(axis == 0U ? 2.0F : 1.0F));
      Mem.Write16(Block.Address + 0x14U + axis * 2U,static_cast<std::uint16_t>(state.Value.Rotation[axis]));
      Mem.Write16(Block.Address + 0xBCU + axis * 2U,static_cast<std::uint16_t>(state.Value.Rotation[axis]));
    }
    Mem.Write32(Block.Address + 0x84U,state.Value.Position[1]);
    Rebuild(); BuildMatrix(); CopyModel(); Rebase();
    Mem.Write32(OtherHandle + 0x7CU,0xAABBCCDDU);
    Mem.Writes = 0U;
  }
  std::uint32_t Record() const { return Play + 0xAE8U + Block.Collision * 0x6CU; }
  float ShapeY() { return Mem.Float(Block.Address + 0x2CU) + Mem.Float(Block.Address + 0xC4U) * Mem.Float(Block.Address + 0x58U); }
  std::array<float, 2> Yaw() {
    const auto yaw = static_cast<std::int16_t>(Mem.Half(Block.Address + 0xBEU));
    if (yaw == 0) return {0.0F,1.0F};
    if (yaw == 16384) return {1.0F,0.0F};
    if (yaw == -16384) return {-1.0F,0.0F};
    const float radians = static_cast<float>(yaw) * (3.14159265358979323846F / 32768.0F);
    return {std::sin(radians),std::cos(radians)};
  }
  void Rebuild() {
    if (SkipCollision) return;
    const float x = Mem.Float(Block.Address + 0x28U), y = ShapeY(), z = Mem.Float(Block.Address + 0x30U);
    const float sx = Mem.Float(Block.Address + 0x54U), sy = Mem.Float(Block.Address + 0x58U), sz = Mem.Float(Block.Address + 0x5CU);
    constexpr std::array<std::array<float, 2>, 4> corners{{{-30,-30},{30,-30},{30,30},{-30,30}}};
    const auto yaw = Yaw();
    for (std::size_t i = 0U; i < corners.size(); ++i) {
      const float dx = corners[i][0] * sx, dz = corners[i][1] * sz;
      Top[i] = {x + yaw[1] * dx + yaw[0] * dz,y + 60.0F * sy,z - yaw[0] * dx + yaw[1] * dz};
    }
    Plane = -Top[0].Y; QueryListed = true;
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      Mem.Write32(Record() + 0x38U + axis * 4U,Mem.Word(Block.Address + 0x54U + axis * 4U));
      Mem.Write32(Record() + 0x4CU + axis * 4U,axis == 1U ? Bits(y) : Mem.Word(Block.Address + 0x28U + axis * 4U));
      Mem.Write16(Record() + 0x44U + axis * 2U,Mem.Half(Block.Address + 0xBCU + axis * 2U));
    }
    Mem.Write8(Play + 0xAE8U,0U);
  }
  bool FloorAt(float x, float z, float y) const {
    if (!QueryListed) return false;
    float minX = Top[0].X, maxX = minX, minZ = Top[0].Z, maxZ = minZ;
    for (const auto &vertex : Top) {
      minX = std::fmin(minX,vertex.X); maxX = std::fmax(maxX,vertex.X);
      minZ = std::fmin(minZ,vertex.Z); maxZ = std::fmax(maxZ,vertex.Z);
    }
    return x >= minX && x <= maxX && z >= minZ && z <= maxZ && y == -Plane;
  }
  void BuildMatrix() {
    if (SkipRender) return;
    const auto matrix = Block.Address + 0x148U;
    const auto yaw = Yaw();
    for (std::uint32_t row = 0U; row < 3U; ++row) {
      for (std::uint32_t column = 0U; column < 4U; ++column) {
        const float basis = row == 1U && column == 1U ? Mem.Float(Block.Address + 0x58U) :
            row == 0U && column == 0U ? yaw[1] * Mem.Float(Block.Address + 0x54U) :
            row == 0U && column == 2U ? yaw[0] * Mem.Float(Block.Address + 0x5CU) :
            row == 2U && column == 0U ? -yaw[0] * Mem.Float(Block.Address + 0x54U) :
            row == 2U && column == 2U ? yaw[1] * Mem.Float(Block.Address + 0x5CU) : 0.0F;
        Mem.Write32(matrix + row * 16U + column * 4U,column == 3U ?
            (row == 1U ? Bits(ShapeY()) : Mem.Word(Block.Address + 0x28U + row * 4U)) : Bits(basis));
      }
    }
  }
  void CopyModel() {
    for (std::uint32_t offset = 0U; offset < 48U; offset += 4U)
      Mem.Write32(Handle + 0x7CU + offset,Mem.Word(Block.Address + 0x148U + offset));
  }
  void Rebase() {
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      Mem.Write32(Record() + 0x18U + axis * 4U,Mem.Word(Record() + 0x38U + axis * 4U));
      Mem.Write32(Record() + 0x2CU + axis * 4U,Mem.Word(Record() + 0x4CU + axis * 4U));
      Mem.Write16(Record() + 0x24U + axis * 2U,Mem.Half(Record() + 0x44U + axis * 2U));
    }
  }
  bool Native(std::uint32_t pc, std::uint32_t a, std::uint32_t b) {
    Calls.push_back(pc);
    if (pc == Crates::kFloorProbe) {
      Require(a == Block.Address && b == Play,"specialized five-point probe uses local actor/context");
      Mem.Write32(Block.Address + 0x7CU,FloorPoly);
      Mem.Write32(Block.Address + 0x1D8U,50U);
      Mem.Write32(Block.Address + 0x84U,Bits(Mem.Float(Block.Address + 0x2CU) + (WrongFloor ? 1.0F : 0.0F)));
      if (!Support) return false;
      Mem.Write32(Block.Address + 0x2CU,Mem.Word(Block.Address + 0x84U));
    } else if (pc == Crates::kIdleSetup) {
      Require(a == Block.Address && b == Play,"idle setup uses local actor only");
      for (auto offset : std::array<std::uint32_t, 4>{0x60U,0x64U,0x68U,0x70U}) Mem.Write32(Block.Address + offset,0U);
      Mem.Write32(Block.Address + 0x1BCU,Crates::kIdle);
    } else if (pc == Crates::kDynaRebuild) {
      Require(a == Play && b == Play + 0xAE8U,"native collision context ABI");
      if (Mem.Freed) {
        Mem.Write32(Record() + 4U,0U); Mem.Write32(Record() + 8U,0U);
        Mem.Write16(Play + 0xAE8U + 0x151CU + Block.Collision * 2U,0U);
        Mem.Write8(Play + 0xAE8U,0U); QueryListed = false;
      } else Rebuild();
    } else if (pc == Crates::kMatrixBuild) {
      Require(a == Block.Address && b == Play,"specialized matrix bridge uses receiver scale/pose"); BuildMatrix();
    } else if (pc == Crates::kModelTransform) {
      Require(a == Handle && b == Block.Address + 0x148U,"draw +1DC keeps own model handle"); CopyModel();
      if (CorruptHandle) { CorruptHandle = false; Mem.Write32(Block.Address + 0x1DCU,OtherHandle); }
    } else if (pc == Crates::kActorDelete) {
      Require(a == Block.Address && b == Play,"delete bridge uses receiver ownership");
      Mem.Write16(Play + 0xAE8U + 0x151CU + Block.Collision * 2U,3U); Mem.Freed = true;
    } else Require(false,"never run solved player action, switch, camera, audio, registration or unknown callback");
    if (pc == FailPc) {
      if (!PersistentNativeFailure) FailPc = 0U;
      return false; // deliberately AFTER native mutation
    }
    return true;
  }
  State Destination(float x, float y, float z, std::uint8_t life = Crates::kNativeIdle) const {
    auto state = Block.Observed;
    state.Value.Position = {Bits(x),Bits(y),Bits(z)}; state.Lifecycle = life; ++state.Revision; return state;
  }
  bool Apply(const State &state) {
    return Crates::Apply(Mem,Play,Block,state,
        [&](std::uint32_t pc, std::uint32_t a, std::uint32_t b) { return Native(pc,a,b); });
  }
};

void TestDescriptorsAndNativeEvents() {
  Require(Crates::kCrate.Init == 0x28C9A0U && Crates::kCrate.Destroy == 0x28CAACU &&
      Crates::kCrate.Update == 0x2AD484U && Crates::kCrate.Draw == 0x2AD440U &&
      Crates::kCrate.ActionOffset == 0x1BCU && Crates::kCrate.ModelOffset == 0x1DCU,
      "canonical ActorInit and per-family ABI");
  Require(Crates::HookPcs().size() == 4U && Crates::kRemovalEvent.ActorGpr == 0U &&
      Crates::kRemovalEvent.PlayFromContext,"removal event does not mistake popped r5 for play");
  for (auto params : std::array<std::uint16_t, 5>{0U,1U,63U,0x8000U,0xFFFFU})
    Require(Crates::Supported(0x107U,params),"no invented static params variant");
  Require(!Crates::Supported(0x106U,0U) && Crates::Classifier(0xFFU) == nullptr,"only native crate family");
  Require(Crates::Idle(Crates::kIdle) && Crates::Idle(Crates::kSolvedAction) &&
      Crates::Moving(Crates::kPush) && Crates::Moving(Crates::kFall),"complete native action classification");
  Consumer c;
  Require(Crates::Observe(c.Mem,Consumer::Play,c.Block),"native spawn idle observed");
  auto invalid = c.Block.Observed; invalid.Value.Position[0] = 0x7FC00000U;
  Require(!Crates::ValidState(invalid),"NaN endpoint rejected");
  invalid = c.Block.Observed; invalid.Value.Position[2] = Bits(32761.0F);
  Require(!Crates::ValidState(invalid),"unbounded endpoint rejected");
  invalid = c.Block.Observed; invalid.Value.Rotation[1] = 0;
  Require(!Crates::ValidState(invalid),"remote variant rotation rejected");
  invalid = c.Block.Observed; invalid.Lifecycle = 3U;
  Require(!Crates::ValidState(invalid),"no native retained-hole lifecycle");
  c.Mem.Write32(c.Block.Address + 0x1BCU,Crates::kFall);
  Require(!Crates::DescribeState(c.Mem,Consumer::Play,c.Block,Crates::kRemovalHook),"untaken kill branch not a removal event");
  c.Mem.Write32(c.Block.Address + 0x2CU,Bits(Crates::kAbyss));
  Require(Crates::DescribeState(c.Mem,Consumer::Play,c.Block,Crates::kRemovalHook) &&
      c.Block.Observed.Lifecycle == Crates::kRemoved,"pre-kill source captures final native abyss pose");
  c.Mem.Write32(c.Block.Address + 0x13CU,0U); c.Mem.Write32(c.Block.Address + 0x140U,0U);
  Require(Crates::Observe(c.Mem,Consumer::Play,c.Block),"actual abyss kill is observable before destroy");
  Consumer teardown;
  teardown.Mem.Write32(teardown.Block.Address + 0x13CU,0U); teardown.Mem.Write32(teardown.Block.Address + 0x140U,0U);
  Require(!Crates::Observe(teardown.Mem,Consumer::Play,teardown.Block),"room teardown is not terminal movement");
}
void TestGeometryAndLocalControls() {
  Consumer c;
  const auto original = c.Block.Observed;
  const auto destination = c.Destination(950,1430,-500);
  c.Mem.Write32(c.Block.Address + 0xC4U,Bits(5.0F)); c.Rebuild(); c.BuildMatrix(); c.CopyModel(); c.Rebase();
  Require(c.FloorAt(750,-500,1555),"receiver-owned initial rotated mesh floor query");
  Require(c.Apply(destination),"native settled push/fall consumer apply");
  Require(c.FloorAt(950,-500,1495) && !c.FloorAt(750,-500,1555),"vertices, polygon plane and query list move immediately");
  Require(c.Top[0].X == 920 && c.Top[0].Z == -440,"own nonuniform scale and quarter-turn retained");
  Require(c.Mem.Word(c.Block.Address + 0x1DCU) == Consumer::Handle &&
      c.Mem.Word(c.Record() + 8U) == Consumer::Header && c.Mem.Word(c.Record() + 4U) == c.Block.Address &&
      c.Mem.Word(Consumer::OtherHandle + 0x7CU) == 0xAABBCCDDU,"model and dyna ownership remain local");
  Require(c.Mem.Word(c.Block.Address + 4U) == 0x80400031U &&
      c.Mem.Half(c.Block.Address + 0x1CU) == original.Identity.Spawn.Params &&
      c.Mem.Half(c.Block.Address + 0x1B0U) == 16384U && c.Mem.Half(c.Block.Address + 0x1C0U) == 9U &&
      c.Mem.Word(c.Block.Address + 0x1D4U) == Bits(-2.0F),"own flags, params, heading, cooldown and push direction preserved");
  Require(c.Mem.Float(c.Block.Address + 8U) == 950 && c.Mem.Float(c.Block.Address + 0x10U) == -500 &&
      c.Mem.Float(c.Block.Address + 0x0CU) == 1490,"manual push anchor rebased, original home.y retained");
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    Require(c.Mem.Word(c.Record() + 0x18U + axis * 4U) == c.Mem.Word(c.Record() + 0x38U + axis * 4U) &&
        c.Mem.Word(c.Record() + 0x2CU + axis * 4U) == c.Mem.Word(c.Record() + 0x4CU + axis * 4U) &&
        c.Mem.Half(c.Record() + 0x24U + axis * 2U) == c.Mem.Half(c.Record() + 0x44U + axis * 2U),
        "rebase prevents next native dyna update from moving local riders");
  }
  for (std::uint32_t offset = 0U; offset < 48U; offset += 4U)
    Require(c.Mem.Word(c.Block.Address + 0x148U + offset) == c.Mem.Word(Consumer::Handle + 0x7CU + offset),
        "complete draw matrix committed to own handle");
  Require(c.Mem.Word(c.Block.Address + 0x1D8U) == 50U && c.Mem.Word(c.Block.Address + 0x7CU) == Consumer::FloorPoly,
      "native support pointers are receiver-derived, not transported");
  Require(c.Block.Observed == destination,"canonical identity and revision adopted only after consumers reconcile");
  auto next = c.Destination(970,1430,-500);
  Require(c.Apply(next) && c.Mem.Float(c.Block.Address + 8U) == 970,"next native manual push does not snap to original spawn");
}
void TestMotionContactAndResetDeferrals() {
  for (unsigned condition = 0U; condition < 14U; ++condition) {
    Consumer c;
    const auto destination = c.Destination(950,1490,-500);
    switch (condition) {
    case 0: c.Mem.Write32(c.Block.Address + 0x1BCU,Crates::kPush); break;
    case 1: c.Mem.Write32(c.Block.Address + 0x1BCU,Crates::kFall); break;
    case 2: c.Mem.Write32(c.Block.Address + 0x1A8U,Bits(1.0F)); break;
    case 3: c.Mem.Write32(c.Block.Address + 0x64U,Bits(-1.0F)); break;
    case 4: c.Mem.Write8(c.Block.Address + 0x1B8U,1U); break;
    case 5: c.Mem.Write8(Consumer::Player + 0x81U,3U); break;
    case 6: c.Mem.Write32(Consumer::Player + 0x1714U,0x10U); break;
    case 7: c.Mem.Write32(Consumer::Player + 0x172CU,c.Block.Address); break;
    case 8: c.Mem.Write32(c.Block.Address + 0x124U,0x60000U); break;
    case 9: c.Mem.Write32(c.Record() + 4U,0x60000U); break;
    case 10: c.Block.MovingLocally = true; break;
    case 11: c.Block.PendingSettle = true; break;
    case 12: c.Block.Reinitialize = true; break;
    case 13: c.Mem.Write32(c.Block.Address + 0x130U,c.Block.Address); break;
    }
    c.Mem.Writes = 0U;
    Require(!c.Apply(destination) && c.Calls.empty() && c.Mem.Writes == 0U,"motion/contact/reset defers before native mutation");
  }
  Consumer rider;
  rider.Mem.Write32(Consumer::Player + 0x130U,0x60000U);
  rider.Mem.Write8(0x60000U + 0x81U,3U);
  Require(!rider.Apply(rider.Destination(950,1490,-500)),"non-player native floor contact also defers");
  Consumer stale;
  auto wrongLife = stale.Destination(950,1490,-500); ++wrongLife.Generation;
  Require(!stale.Apply(wrongLife) && stale.Calls.empty(),"new generation requires genuine native init");
  wrongLife = stale.Destination(950,1490,-500); ++wrongLife.Identity.Index;
  Require(!stale.Apply(wrongLife),"spawn identity is original index, never live world position");
}
void TestCataloguedOrdinaryVariants() {
  // Every physical native resource row from block_spawn_catalog_extended.json.
  // MQ Spirit's one row is quest 1 only; outside-dungeon rows serve both quests.
  struct Row { std::uint8_t Index; SpawnIdentity Spawn; };
  constexpr std::array<Row, 12> rows{{
      {0,{Crates::kActorId,255,{1303,123,-1352},{0,0,0}}},
      {1,{Crates::kActorId,255,{-370,-10,-170},{0,0,0}}},
      {2,{Crates::kActorId,255,{-370,-10,-110},{0,0,0}}},
      {3,{Crates::kActorId,255,{-330,-10,-50},{0,0,0}}},
      {4,{Crates::kActorId,255,{-310,-10,-110},{0,0,0}}},
      {5,{Crates::kActorId,255,{-270,-10,-50},{0,0,0}}},
      {6,{Crates::kActorId,255,{-250,-10,-170},{0,0,0}}},
      {5,{Crates::kActorId,4,{910,1561,-519},{0,-16384,0}}},
      {6,{Crates::kActorId,4,{950,1561,-459},{0,0,0}}},
      {13,{Crates::kActorId,255,{589,0,-362},{0,0,0}}},
      {14,{Crates::kActorId,255,{557,0,-422},{0,0,0}}},
      {15,{Crates::kActorId,255,{585,0,-496},{0,6189,0}}}}};
  for (const auto &row : rows) {
    Consumer c(row.Spawn,row.Index);
    Require(Crates::ValidState(c.Block.Observed) && Crates::Observe(c.Mem,Consumer::Play,c.Block),
        "every actual ordinary native crate row binds without a cardinal-only assumption");
    auto moved = c.Destination(static_cast<float>(row.Spawn.Position[0]) + 200.0F,
        static_cast<float>(row.Spawn.Position[1]) - 60.0F,static_cast<float>(row.Spawn.Position[2]));
    Require(c.Apply(moved) && c.FloorAt(std::bit_cast<float>(moved.Value.Position[0]),
        std::bit_cast<float>(moved.Value.Position[2]),std::bit_cast<float>(moved.Value.Position[1]) + 60.0F),
        "each catalogued crate retains its own yaw and collision/render ownership after settling");
    if (row.Spawn.Params == 255U) {
      moved.Lifecycle = Crates::kSolved;
      moved.Value.Position = {Bits(770.0F),Bits(1490.0F),Bits(-299.0F)};
      Require(!Crates::ValidState(moved),"ordinary crates cannot adopt a foreign native flag-selected stack slot");
    }
  }
  Consumer contacts;
  contacts.Mem.Write8(contacts.Block.Address + 0x1B8U,1U);
  contacts.Mem.Write8(Consumer::Player + 0x81U,3U);
  Require(Crates::Observe(contacts.Mem,Consumer::Play,contacts.Block),
      "genuine source settled observation is not delayed solely by local native contacts");
  Require(!contacts.Apply(contacts.Destination(950,1430,-500)),
      "receiver still defers its own contacts at native apply boundary");
}
void TestPartialFailuresAndRepair() {
  for (const auto pc : std::array<std::uint32_t, 5>{Crates::kFloorProbe,Crates::kIdleSetup,
      Crates::kDynaRebuild,Crates::kMatrixBuild,Crates::kModelTransform}) {
    Consumer c;
    const auto original = c.Block.Observed;
    c.FailPc = pc;
    Require(!c.Apply(c.Destination(950,1430,-500)),"post-mutation native callback failure rejected");
    Require(c.Block.Observed == original && c.Mem.Float(c.Block.Address + 0x28U) == 750 &&
        c.FloorAt(750,-500,1550) && !c.FloorAt(950,-500,1490),"native partial failure repairs vertices, planes and lookup lists");
    Require(c.Mem.Float(Consumer::Handle + 0x88U) == 750 && c.Mem.Float(Consumer::Handle + 0x98U) == 1490,
        "native partial failure repairs own render matrix");
  }
  Consumer unsupported;
  unsupported.Support = false;
  Require(!unsupported.Apply(unsupported.Destination(950,1430,-500)) && unsupported.FloorAt(750,-500,1550),
      "unsupported remote pose repairs original collision");
  Consumer mismatch;
  mismatch.WrongFloor = true;
  Require(!mismatch.Apply(mismatch.Destination(950,1430,-500)) && mismatch.Mem.Float(mismatch.Block.Address + 0x2CU) == 1490,
      "native floor snap cannot silently change canonical end state");
  Consumer write;
  write.Mem.FailWrite = write.Block.Address + 0x2CU + 2U;
  Require(!write.Apply(write.Destination(950,1430,-500)) && write.FloorAt(750,-500,1550),
      "partial multi-byte guest write repairs native geometry");
  Consumer preflight;
  preflight.Mem.Unwritable = Consumer::Handle + 0x7CU + 8U;
  Require(!preflight.Apply(preflight.Destination(950,1430,-500)) && preflight.Calls.empty(),"unwritable model defers before mutation");
  Consumer skippedRender;
  skippedRender.SkipRender = true;
  Require(!skippedRender.Apply(skippedRender.Destination(950,1430,-500)) &&
      skippedRender.FloorAt(750,-500,1550) && skippedRender.Mem.Float(Consumer::Handle + 0x88U) == 750,
      "unchanged stale matrix cannot falsely acknowledge canonical render state");
  for (unsigned kind = 0U; kind < 4U; ++kind) {
    Consumer fatal;
    if (kind == 0U) { fatal.FailPc = Crates::kDynaRebuild; fatal.PersistentNativeFailure = true; }
    if (kind == 1U) fatal.SkipCollision = true;
    if (kind == 2U) { fatal.Mem.FailWrite = fatal.Block.Address + 0x28U; fatal.Mem.PersistentFailure = true; }
    if (kind == 3U) fatal.CorruptHandle = true;
    bool threw = false;
    try { (void)fatal.Apply(fatal.Destination(950,1430,-500)); } catch (const std::runtime_error &) { threw = true; }
    Require(threw,"unrepairable native geometry/write failure must latch fatal, not resume guest");
  }
}
void TestScopedNewOwnerInitAndResetGuard() {
  Require(Crates::kInitEvent.Pc == 0x28CA30U && Crates::kInitEvent.ActorGpr == 4U &&
      Crates::kInitEvent.PlayGpr == 5U && Crates::kInitEvent.ResultGpr == 0U,
      "post-switch CMP hook recomputes condition flags with exact native registers");
  Consumer ordinary;
  ordinary.Mem.Write16(Crates::kInitEvent.Counter,2U);
  std::uint32_t switchResult = 1U;
  Require(!Crates::SelectNewInit(ordinary.Mem,Consumer::Play,ordinary.Block.Address,
      ordinary.Block.Observed,true,switchResult),"live native action rejects an Init rerun");
  ordinary.Mem.Write32(ordinary.Block.Address + 0x1BCU,0U); // NEW owner at post-switch Init branch
  Require(!Crates::SelectNewInit(ordinary.Mem,Consumer::Play,ordinary.Block.Address,
      ordinary.Block.Observed,false,switchResult),"branch requires explicit scoped new-owner authorization");
  const auto before = ordinary.Mem.Bytes;
  Require(Crates::SelectNewInit(ordinary.Mem,Consumer::Play,ordinary.Block.Address,
      ordinary.Block.Observed,true,switchResult) && switchResult == 0U && ordinary.Mem.Bytes == before,
      "canonical ordinary phase overrides switch result without modifying any guest flag or counter");

  const SpawnIdentity upperSpawn{Crates::kActorId,4U,{950,1561,-459},{0,0,0}};
  Consumer upper(upperSpawn,6U);
  auto solved = upper.Destination(770,1550,-299,Crates::kSolved);
  upper.Mem.Write16(Crates::kInitEvent.Counter,2U);
  std::uint16_t saved = 3U;
  Require(Crates::ReadInitCounter(upper.Mem,saved) && saved == 2U,"save global bookkeeping before native reset destroy");
  upper.Mem.Write16(Crates::kInitEvent.Counter,0U); // exact native Destroy reset
  upper.Mem.Write32(upper.Block.Address + 0x1BCU,0U); // exact NEW-owner Init branch
  upper.Mem.Write32(0x60000U,0xAABBCCDDU); // unaffected surviving crate bookkeeping
  switchResult = 0U; // receiver switch can still be readonly/clear
  Require(Crates::SelectNewInit(upper.Mem,Consumer::Play,upper.Block.Address,solved,true,switchResult) &&
      switchResult == 1U && upper.Mem.Half(Crates::kInitEvent.Counter) == 1U,
      "partial reset of original index6 selects slot1 even after native Destroy zeroed counter");
  // Native branch itself uses this signed counter to select +0x50 + slot*12,
  // writes the solved position/action, then increments the counter.
  const auto slot = upper.Mem.Half(Crates::kInitEvent.Counter);
  const auto &position = Crates::kSolvedPositions[slot];
  for (std::uint32_t axis = 0U; axis < 3U; ++axis)
    upper.Mem.Write32(upper.Block.Address + 0x28U + axis * 4U,Bits(position[axis]));
  upper.Mem.Write32(upper.Block.Address + 0x1BCU,Crates::kSolvedAction);
  upper.Mem.Write16(Crates::kInitEvent.Counter,static_cast<std::uint16_t>(slot + 1U));
  Require(Crates::ReadInitCounter(upper.Mem,saved) && saved == 2U &&
      Crates::Observe(upper.Mem,Consumer::Play,upper.Block) && upper.Block.Observed.Value == solved.Value,
      "native new-owner branch selects correct canonical phase and upper endpoint");
  Crates::RestoreInitCounter(upper.Mem,2U);
  Require(upper.Mem.Half(Crates::kInitEvent.Counter) == 2U && upper.Mem.Word(0x60000U) == 0xAABBCCDDU,
      "scoped Init restores pre-delete global counter without modifying surviving owner bookkeeping");
  upper.Mem.Write16(Crates::kInitEvent.Counter,0xFFFFU);
  Require(!Crates::ReadInitCounter(upper.Mem,saved),"negative/unbounded native counter rejected before table indexing");
  Crates::RestoreInitCounter(upper.Mem,2U);
  upper.Mem.FailWrite = Crates::kInitEvent.Counter;
  bool threw = false;
  try { Crates::RestoreInitCounter(upper.Mem,2U); } catch (const std::runtime_error &) { threw = true; }
  Require(threw,"failed bookkeeping repair cannot resume native guest");

  Consumer reset;
  reset.Block.Reinitialize = true;
  Require(!Crates::Safe(reset.Mem,Consumer::Play,reset.Block) &&
      Crates::Safe(reset.Mem,Consumer::Play,reset.Block,true),"reset guard ignores ONLY receipt Reinitialize");
  reset.Block.MovingLocally = true;
  Require(!Crates::Safe(reset.Mem,Consumer::Play,reset.Block,true),"reset authorization does not bypass local movement");
  reset.Block.MovingLocally = false; reset.Block.PendingSettle = true;
  Require(!Crates::Safe(reset.Mem,Consumer::Play,reset.Block,true),"reset authorization does not bypass pending settle");
  reset.Block.PendingSettle = false; reset.Mem.Write8(Consumer::Player + 0x81U,3U);
  Require(!Crates::Safe(reset.Mem,Consumer::Play,reset.Block,true),"reset authorization does not bypass native rider contact");
}
void TestSolvedAndRemovedLifecycles() {
  for (std::size_t slot = 0U; slot < Crates::kSolvedPositions.size(); ++slot) {
    const auto &position = Crates::kSolvedPositions[slot];
    const SpawnIdentity spawn{Crates::kActorId,4U,slot == 0U ?
        std::array<std::int16_t, 3>{910,1561,-519} : std::array<std::int16_t, 3>{950,1561,-459},
        slot == 0U ? std::array<std::int16_t, 3>{0,-16384,0} : std::array<std::int16_t, 3>{0,0,0}};
    Consumer c(spawn,static_cast<std::uint8_t>(5U + slot));
    auto solved = c.Destination(position[0],position[1],position[2],Crates::kSolved);
    auto wrongSlot = solved;
    const auto &other = Crates::kSolvedPositions[1U - slot];
    wrongSlot.Value.Position = {Bits(other[0]),Bits(other[1]),Bits(other[2])};
    Require(!Crates::ValidState(wrongSlot),"original native spawn key determines completion stack slot");
    c.Mem.Write16(Consumer::Play + 0x104U,76U);
    Require(!c.Apply(solved) && c.Calls.empty(),"foreign scene cannot consume native castle completion");
    c.Mem.Write16(Consumer::Play + 0x104U,95U);
    Require(c.Apply(solved) && c.Block.Action == Crates::kSolvedAction,
        "native flag-selected endpoint reconciles without replaying native player action");
    Require(c.FloorAt(position[0],position[2],position[1] + 60),"solved endpoint owns complete collision geometry");
    Require(c.Mem.Word(Consumer::Player + 0x1714U) == 0U &&
        c.Mem.Half(c.Block.Address + 0x1CU) == solved.Identity.Spawn.Params &&
        c.Mem.Word(c.Block.Address + 4U) == 0x80400031U,"solved apply never forces switch/actor/player flags");
    Require(!c.Apply(c.Destination(950,1490,-500)) && !Crates::AllowsTransition(solved,c.Destination(950,1490,-500)),
        "same-incarnation solved endpoint cannot reset to manual push");
    auto changed = solved; changed.Value.Position[1] = Bits(position[1] + 60.0F);
    Require(!Crates::AllowsTransition(solved,changed),"terminal solved slot cannot migrate to other stack position");
  }
  Consumer c;
  auto bad = c.Destination(770,1491,-299,Crates::kSolved);
  Require(!c.Apply(bad),"arbitrary one-time completion pose rejected");
  auto removed = c.Destination(950,Crates::kAbyss,-500,Crates::kRemoved);
  const auto retiredRecord = c.Record();
  Require(Crates::ValidState(removed) && c.Apply(removed),"canonical abyss removal invokes native ownership delete");
  Require(c.Block.Address == 0U && c.Block.Collision == UINT32_MAX && c.Block.Observed == removed &&
      !c.QueryListed && c.Mem.Word(retiredRecord + 4U) == 0U,"native retirement releases actor, collision and query list");
  Require(!Crates::AllowsTransition(removed,c.Destination(950,1490,-500)),"removed generation cannot resurrect");
  Consumer fatal;
  fatal.FailPc = Crates::kActorDelete;
  bool threw = false;
  try { (void)fatal.Apply(fatal.Destination(950,Crates::kAbyss,-500,Crates::kRemoved)); }
  catch (const std::runtime_error &) { threw = true; }
  Require(threw,"failed native delete after freeing must halt without touching freed actor");
}
} // namespace

int main() {
  TestDescriptorsAndNativeEvents();
  TestGeometryAndLocalControls();
  TestCataloguedOrdinaryVariants();
  TestMotionContactAndResetDeferrals();
  TestPartialFailuresAndRepair();
  TestSolvedAndRemovedLifecycles();
  TestScopedNewOwnerInitAndResetGuard();
  std::puts("settled crate tests passed");
  return 0;
}
