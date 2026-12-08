#include "oot3d_native_settled_ice_blocks.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

namespace {
namespace Ice = Oot3dNativeGame::LanSettledIceBlocks;
void Require(bool value, const char *message) {
  if (!value) { std::fprintf(stderr, "settled ice: %s\n", message); std::abort(); }
}
struct SpawnIdentity {
  std::uint16_t Id = 0U, Params = 0U;
  std::array<std::int16_t, 3> Position{}, Rotation{};
  bool operator==(const SpawnIdentity &) const = default;
};
struct Key {
  SpawnIdentity Spawn;
  std::uint8_t Index = 0U;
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
  std::uint8_t Lifecycle = Ice::kNativeIdle;
  bool operator==(const State &) const = default;
};
struct Actor {
  std::uint32_t Address = 0x10000U, Action = 0U, Collision = 3U;
  State Observed;
};
std::uint32_t Bits(float value) { return std::bit_cast<std::uint32_t>(value); }
struct Memory {
  std::map<std::uint32_t, std::uint8_t> Bytes;
  std::uint32_t FailWrite = 0U, Unwritable = 0U, FailRead = 0U;
  bool PersistentFailure = false;
  bool Read8(std::uint32_t address, std::uint8_t *value) {
    if (address == FailRead && FailRead != 0U) return false;
    *value = Bytes[address]; return true;
  }
  bool Read16(std::uint32_t address, std::uint16_t *value) {
    std::uint8_t a = 0U, b = 0U;
    if (!Read8(address, &a) || !Read8(address + 1U, &b)) return false;
    *value = static_cast<std::uint16_t>(a | (std::uint16_t(b) << 8U)); return true;
  }
  bool Read32(std::uint32_t address, std::uint32_t *value) {
    std::uint16_t a = 0U, b = 0U;
    if (!Read16(address, &a) || !Read16(address + 2U, &b)) return false;
    *value = a | (std::uint32_t(b) << 16U); return true;
  }
  bool IsWritable(std::uint32_t address, std::size_t size) {
    return Unwritable == 0U || Unwritable < address || Unwritable - address >= size;
  }
  bool Write8(std::uint32_t address, std::uint8_t value) {
    if (!IsWritable(address, 1U)) return false;
    if (address == FailWrite && FailWrite != 0U) {
      if (!PersistentFailure) FailWrite = 0U;
      return false;
    }
    Bytes[address] = value; return true;
  }
  bool Write16(std::uint32_t address, std::uint16_t value) {
    return Write8(address, static_cast<std::uint8_t>(value)) &&
           Write8(address + 1U, static_cast<std::uint8_t>(value >> 8U));
  }
  bool Write32(std::uint32_t address, std::uint32_t value) {
    return Write16(address, static_cast<std::uint16_t>(value)) &&
           Write16(address + 2U, static_cast<std::uint16_t>(value >> 16U));
  }
  std::uint32_t Word(std::uint32_t address) {
    std::uint32_t value = 0U; Require(Read32(address, &value), "fixture word readable"); return value;
  }
  float Float(std::uint32_t address) { return std::bit_cast<float>(Word(address)); }
};

// Deterministic native consumer model: a translated/rotated block mesh, its
// transformed polygon plane and spatial floor query are derived from receiver
// registration and actor data. Assertions inspect collision results, not only
// calls, dirty flags, source strings, or the absence of an exception.
struct Consumer {
  Memory Mem;
  Actor Block;
  static constexpr std::uint32_t Play = 0x20000U, Player = 0x30000U, Handle = 0x40000U;
  static constexpr std::uint32_t Header = 0x50000U;
  struct Vertex { float X, Y, Z; };
  std::array<Vertex, 4> Top{};
  float Plane = 0.0F;
  std::vector<std::uint32_t> Calls;
  std::uint32_t FailPc = 0U;
  bool PersistentNativeFailure = false, SkipCollision = false, SkipRender = false;
  explicit Consumer(const Ice::Family &family, bool secondGnd = false) {
    Block.Action = family.Idle;
    auto &state = Block.Observed;
    state.Identity.Spawn.Id = family.Id;
    state.Identity.Spawn.Params = 0xE000U;
    state.Identity.Index = secondGnd ? 8U : 7U;
    state.Identity.Spawn.Position = family.Id == Ice::kGnd.Id ?
        (secondGnd ? std::array<std::int16_t, 3>{3032,-320,-900} : std::array<std::int16_t, 3>{2792,-320,-1020}) :
        std::array<std::int16_t, 3>{-1060,0,-900};
    state.Identity.Spawn.Rotation = family.Id == Ice::kGnd.Id ?
        std::array<std::int16_t, 3>{0,16384,0} : std::array<std::int16_t, 3>{0,0,0};
    state.Value.Rotation = state.Identity.Spawn.Rotation;
    Mem.Write16(Block.Address, family.Id);
    Mem.Write16(Block.Address + 0x1CU, secondGnd ? 1U : 0U);
    Mem.Write32(Block.Address + 4U, 0x80400030U);
    Mem.Write32(Block.Address + 0x13CU, family.Update);
    Mem.Write32(Block.Address + 0x1BCU, family.Idle);
    Mem.Write32(Block.Address + 0x1A4U, Block.Collision);
    Mem.Write32(Block.Address + 0x1CCU, Handle);
    Mem.Write32(Record() + 4U, Block.Address);
    Mem.Write32(Record() + 8U, Header);
    Mem.Write16(Play + 0xAE8U + 0x151CU + Block.Collision * 2U, 1U);
    Mem.Write32(Play + 0x20ACU, Player);
    Mem.Write32(Play + 0x209CU, Block.Address);
    Mem.Write32(Block.Address + 0x130U, Player);
    Mem.Write8(Block.Address + 0x81U, 50U);
    Mem.Write8(Player + 0x81U, 50U);
    Mem.Write8(Ice::kGndTiles, 7U);
    Mem.Write8(Ice::kGndTiles + 1U, 14U);
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      const auto bits = Bits(static_cast<float>(state.Identity.Spawn.Position[axis]));
      state.Value.Position[axis] = bits;
      Mem.Write32(Block.Address + 8U + axis * 4U, bits);
      Mem.Write32(Block.Address + 0x28U + axis * 4U, bits);
      Mem.Write32(Block.Address + 0x108U + axis * 4U, bits);
      Mem.Write32(Block.Address + 0x1C0U + axis * 4U, bits);
      Mem.Write32(Block.Address + 0x54U + axis * 4U, Bits(1.0F));
      Mem.Write16(Block.Address + 0xBCU + axis * 2U,
                  static_cast<std::uint16_t>(state.Value.Rotation[axis]));
    }
    Rebuild(); BuildMatrix(); CopyModel(); Rebase();
  }
  std::uint32_t Record() const { return Play + 0xAE8U + Block.Collision * 0x6CU; }
  float ShapeY() {
    return Mem.Float(Block.Address + 0x2CU) + Mem.Float(Block.Address + 0xC4U) * Mem.Float(Block.Address + 0x58U);
  }
  void Rebuild() {
    if (SkipCollision) return;
    const float x = Mem.Float(Block.Address + 0x28U), y = ShapeY(), z = Mem.Float(Block.Address + 0x30U);
    const float sx = Mem.Float(Block.Address + 0x54U), sy = Mem.Float(Block.Address + 0x58U);
    const float sz = Mem.Float(Block.Address + 0x5CU);
    const bool quarterTurn = Block.Observed.Identity.Spawn.Rotation[1] == 16384;
    constexpr std::array<std::array<float, 2>, 4> corners{{{-60,-60},{60,-60},{60,60},{-60,60}}};
    for (std::size_t i = 0U; i < corners.size(); ++i) {
      const float dx = corners[i][0] * sx, dz = corners[i][1] * sz;
      Top[i] = {x + (quarterTurn ? dz : dx), y + 120.0F * sy, z + (quarterTurn ? -dx : dz)};
    }
    Plane = -Top[0].Y;
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      Mem.Write32(Record() + 0x38U + axis * 4U, Mem.Word(Block.Address + 0x54U + axis * 4U));
      Mem.Write32(Record() + 0x4CU + axis * 4U, axis == 1U ? Bits(y) : Mem.Word(Block.Address + 0x28U + axis * 4U));
      std::uint16_t rotation = 0U; Mem.Read16(Block.Address + 0xBCU + axis * 2U, &rotation);
      Mem.Write16(Record() + 0x44U + axis * 2U, rotation);
    }
    Mem.Write8(Play + 0xAE8U, 0U);
  }
  bool FloorAt(float x, float z, float y) const {
    float minX = Top[0].X, maxX = minX, minZ = Top[0].Z, maxZ = minZ;
    for (const auto &vertex : Top) {
      minX = std::fmin(minX, vertex.X); maxX = std::fmax(maxX, vertex.X);
      minZ = std::fmin(minZ, vertex.Z); maxZ = std::fmax(maxZ, vertex.Z);
    }
    return x >= minX && x <= maxX && z >= minZ && z <= maxZ && y == -Plane;
  }
  void BuildMatrix() {
    if (SkipRender) return;
    const auto matrix = Block.Address + 0x148U;
    const bool quarterTurn = Block.Observed.Identity.Spawn.Rotation[1] == 16384;
    for (std::uint32_t row = 0U; row < 3U; ++row) {
      for (std::uint32_t column = 0U; column < 4U; ++column) {
        float basis = row == column ? Mem.Float(Block.Address + 0x54U + column * 4U) : 0.0F;
        if (quarterTurn && row != 1U && column != 3U) {
          basis = row == 0U && column == 2U ? Mem.Float(Block.Address + 0x5CU) :
                  row == 2U && column == 0U ? -Mem.Float(Block.Address + 0x54U) : 0.0F;
        }
        Mem.Write32(matrix + row * 16U + column * 4U,
            column == 3U ? (row == 1U ? Bits(ShapeY()) : Mem.Word(Block.Address + 0x28U + row * 4U)) : Bits(basis));
      }
    }
  }
  void CopyModel() {
    for (std::uint32_t offset = 0U; offset < 48U; offset += 4U)
      Mem.Write32(Handle + 0x7CU + offset, Mem.Word(Block.Address + 0x148U + offset));
  }
  void Rebase() {
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      Mem.Write32(Record() + 0x18U + axis * 4U, Mem.Word(Record() + 0x38U + axis * 4U));
      Mem.Write32(Record() + 0x2CU + axis * 4U, Mem.Word(Record() + 0x4CU + axis * 4U));
      std::uint16_t rotation = 0U; Mem.Read16(Record() + 0x44U + axis * 2U, &rotation);
      Mem.Write16(Record() + 0x24U + axis * 2U, rotation);
    }
  }
  bool Native(std::uint32_t pc, std::uint32_t a, std::uint32_t b) {
    Calls.push_back(pc);
    if (pc == Ice::kDynaRebuild) {
      Require(a == Play && b == Play + 0xAE8U, "native collision ABI receives local context"); Rebuild();
    } else if (pc == Ice::kMatrixBuild) {
      Require(a == Block.Address && b == Play, "specialized render bridge receives local actor"); BuildMatrix();
    } else if (pc == Ice::kModelTransform) {
      Require(a == Handle && b == Block.Address + 0x148U, "model ABI keeps receiver-owned handle"); CopyModel();
    } else Require(false, "no progression, lifecycle, camera, registration or unknown native call");
    if (pc == FailPc) {
      if (!PersistentNativeFailure) FailPc = 0U;
      return false;
    }
    return true;
  }
  State Destination(float x, float y, float z, std::uint8_t lifecycle = Ice::kNativeIdle) const {
    auto state = Block.Observed;
    state.Value.Position = {Bits(x),Bits(y),Bits(z)}; state.Lifecycle = lifecycle; ++state.Revision;
    return state;
  }
  bool Apply(const State &state) {
    return Ice::Apply(Mem, Play, Block, state,
        [&](std::uint32_t pc, std::uint32_t a, std::uint32_t b) { return Native(pc,a,b); });
  }
};
void TestDescriptorsAndVariants() {
  Require(Ice::HookPcs().size() == 6U && Ice::kGnd.Init == 0x28A708U &&
      Ice::kObjects.Update == 0x29BEC4U && Ice::kGnd.Destroy == 0x28A818U, "verified family lifecycle roots");
  for (const auto params : std::array<std::uint16_t, 4>{0U,1U,0x8000U,0xFFFFU})
    Require(Ice::Supported(0xD6U,params) && Ice::Supported(0x1B7U,params), "native moving family ignores original params");
  Require(!Ice::Supported(0xFFU,0U) && Ice::Classifier(0xD5U) == nullptr, "static and unrelated actors rejected");
  Consumer gnd(Ice::kGnd), objects(Ice::kObjects);
  Require(Ice::ValidState(gnd.Block.Observed) && Ice::ValidState(objects.Block.Observed), "native original spawns valid");
  auto bad = gnd.Block.Observed; bad.Identity.Spawn.Position[0] = 2800;
  Require(!Ice::ValidState(bad), "uninitialized native Gnd index placement excluded");
  bad = objects.Destination(-1800,0,-1087);
  Require(!Ice::ValidState(bad), "native reset destination cannot masquerade as settled");
  bad = objects.Destination(-1200,0,-580);
  Require(!Ice::ValidState(bad), "unreachable Cartesian grid combination rejected");
  bad = objects.Block.Observed; bad.Value.Rotation[1] = 1;
  Require(!Ice::ValidState(bad), "packets cannot rotate into another native control graph");
}
void TestGeometryAndReceiverOwnership() {
  for (const auto *family : std::array<const Ice::Family *, 2>{&Ice::kGnd,&Ice::kObjects}) {
    Consumer c(*family);
    const auto old = c.Block.Observed;
    const auto destination = family == &Ice::kGnd ? c.Destination(2912,-320,-660) : c.Destination(-1200,0,-900);
    Require(c.FloorAt(std::bit_cast<float>(old.Value.Position[0]),std::bit_cast<float>(old.Value.Position[2]),
        std::bit_cast<float>(old.Value.Position[1]) + 120.0F), "initial collision mesh queryable");
    Require(c.Apply(destination), "settled family applies through native collision and model consumers");
    Require(c.FloorAt(std::bit_cast<float>(destination.Value.Position[0]),std::bit_cast<float>(destination.Value.Position[2]),
        std::bit_cast<float>(destination.Value.Position[1]) + 120.0F), "transformed mesh and polygon plane query new position");
    Require(!c.FloorAt(std::bit_cast<float>(old.Value.Position[0]),std::bit_cast<float>(old.Value.Position[2]),
        std::bit_cast<float>(old.Value.Position[1]) + 120.0F), "old collision removed immediately");
    Require(c.Mem.Word(c.Block.Address + 0x1CCU) == Consumer::Handle && c.Mem.Word(c.Record() + 8U) == Consumer::Header &&
        c.Mem.Word(c.Record() + 4U) == c.Block.Address && c.Mem.Word(c.Block.Address + 0x1A4U) == 3U,
        "registration, model and collision handles remain receiver-owned");
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      Require(c.Mem.Word(c.Block.Address + 8U + axis * 4U) == old.Value.Position[axis], "original home retained for reset");
      Require(c.Mem.Word(c.Record() + 0x2CU + axis * 4U) == c.Mem.Word(c.Record() + 0x4CU + axis * 4U) &&
          c.Mem.Word(c.Block.Address + 0x108U + axis * 4U) == destination.Value.Position[axis], "no deferred rider delta");
    }
    Require(c.Block.Observed == destination && c.Calls.size() == 3U, "only successful native repair consumes revision");
  }
}
void TestHoleSolvedAndSameActorReset() {
  Consumer gnd(Ice::kGnd);
  const auto original = gnd.Block.Observed;
  const auto hole = gnd.Destination(2792,-420,-780,Ice::kHole);
  Require(gnd.Apply(hole) && gnd.Block.Action == Ice::kGnd.Idle && gnd.Mem.Bytes[Ice::kGndTiles] == 8U,
      "retained hole is native Idle with receiver-local cell 8");
  Require(gnd.Mem.Bytes[Ice::kGndTiles + 1U] == 14U && gnd.FloorAt(2792,-780,-300),
      "hole collision sinks and other native block control index remains unchanged");
  Require(gnd.Mem.Word(gnd.Block.Address + 8U) == original.Value.Position[0] &&
      gnd.Mem.Word(gnd.Block.Address + 0xCU) == original.Value.Position[1], "hole never changes original reset home");
  Require(gnd.Mem.Float(gnd.Block.Address + 0x1C4U) == -320.0F,
      "sunken world y does not replace original native target y");
  Consumer second(Ice::kGnd, true);
  const auto secondTarget = second.Destination(2912,-320,-660);
  Require(second.Apply(secondTarget) && second.Mem.Bytes[Ice::kGndTiles] == 7U &&
      second.Mem.Bytes[Ice::kGndTiles + 1U] == 11U && second.Block.Observed.Identity.Index == 8U,
      "second original spawn controls native local slot 1 without transmitting that index");
  Consumer wrongIndex(Ice::kGnd, true);
  wrongIndex.Mem.Write16(wrongIndex.Block.Address + 0x1CU, 0U);
  Require(!wrongIndex.Apply(wrongIndex.Destination(2912,-320,-660)) && wrongIndex.Calls.empty(),
      "mismatched receiver-owned native index is not silently repaired");
  Consumer objects(Ice::kObjects);
  const auto solved = objects.Destination(-1387,0,-260,Ice::kSolved);
  Require(objects.Apply(solved) && objects.Block.Action == Ice::kObjectsSolved &&
      (objects.Mem.Word(objects.Block.Address + 4U) & 0x10U) == 0U && objects.FloorAt(-1387,-260,120),
      "solved block retains geometry and native terminal push-cancel action");
  for (const auto action : std::array<std::uint32_t, 4>{Ice::kGnd.Slide,Ice::kGndHole,Ice::kGnd.Reset,Ice::kGnd.Rise}) {
    Require(Ice::Moving(action) && !Ice::Idle(action), "all sink/rise/slide states classified moving");
    Consumer deferred(Ice::kGnd);
    deferred.Mem.Write32(deferred.Block.Address + 0x1BCU, action);
    Require(!deferred.Apply(deferred.Destination(2912,-320,-660)) && deferred.Calls.empty(),
        "native slide, hole descent, reset descent and rise all defer canonical commits");
  }
  Consumer reset(Ice::kGnd);
  const auto target = reset.Destination(2912,-320,-660);
  reset.Mem.Write32(reset.Block.Address + 0x1BCU, Ice::kGnd.Rise);
  reset.Mem.Write32(reset.Block.Address + 0x2CU, Bits(-420));
  Require(!reset.Apply(target) && reset.Calls.empty(), "incoming commit never interrupts receiver's native reset rise");
  reset.Mem.Write32(reset.Block.Address + 0x1BCU, Ice::kGnd.Idle);
  reset.Mem.Write32(reset.Block.Address + 0x2CU, Bits(-320));
  Require(reset.Apply(target) && reset.Block.Observed.Generation == 1U, "post-reset idle applies in same incarnation");
}
void TestContactAndMovingDeferrals() {
  for (const auto offset : std::array<std::uint32_t, 4>{0x1A8U,0x64U,0x6CU,0x1B8U}) {
    Consumer c(Ice::kObjects); const auto state = c.Destination(-1200,0,-900);
    c.Mem.Write32(c.Block.Address + offset, offset == 0x1B8U ? 1U : Bits(1));
    Require(!c.Apply(state) && c.Calls.empty(), "native push/motion/contact defers without guest mutation");
  }
  Consumer rider(Ice::kObjects); const auto state = rider.Destination(-1200,0,-900);
  rider.Mem.Write8(Consumer::Player + 0x81U, 3U);
  Require(!rider.Apply(state) && rider.Calls.empty(), "native floor registration rider defers");
  rider.Mem.Write8(Consumer::Player + 0x81U, 50U);
  rider.Mem.Write32(Consumer::Player + 0x172CU, rider.Block.Address);
  Require(!rider.Apply(state) && rider.Calls.empty(), "player push reference defers");
  Consumer moving(Ice::kObjects);
  moving.Mem.Write32(moving.Block.Address + 0x1BCU, Ice::kObjects.Slide);
  Require(!moving.Apply(state) && moving.Calls.empty(), "slide action alone defers even zero instantaneous speed");
  Consumer dead(Ice::kObjects);
  dead.Mem.Write32(dead.Block.Address + 0x13CU, 0U);
  Require(!dead.Apply(state) && dead.Calls.empty(), "native destroy lifetime cannot consume old commit");
  Consumer mismatch(Ice::kObjects); auto stale = mismatch.Destination(-1200,0,-900); ++stale.Generation;
  Require(!mismatch.Apply(stale) && mismatch.Calls.empty(), "new incarnation cannot receive prior actor state");
}
void TestPartialFailuresAndFatalRepair() {
  for (const auto pc : std::array<std::uint32_t, 3>{Ice::kDynaRebuild,Ice::kMatrixBuild,Ice::kModelTransform}) {
    Consumer c(Ice::kGnd); const auto before = c.Block.Observed;
    c.FailPc = pc;
    Require(!c.Apply(c.Destination(2912,-320,-660)) && c.Block.Observed == before &&
        c.FloorAt(2792,-1020,-200) && !c.FloorAt(2912,-660,-200) && c.Mem.Bytes[Ice::kGndTiles] == 7U,
        "partial native failure repairs original collision, tile controls and revision");
  }
  Consumer rebase(Ice::kObjects); const auto before = rebase.Block.Observed;
  rebase.Mem.FailWrite = rebase.Record() + 0x2CU;
  Require(!rebase.Apply(rebase.Destination(-1200,0,-900)) && rebase.Block.Observed == before &&
      rebase.FloorAt(-1060,-900,120), "late previous-transform write failure repairs collision instead of resuming partial apply");
  Consumer skipped(Ice::kObjects); skipped.SkipRender = true;
  Require(!skipped.Apply(skipped.Destination(-1200,0,-900)) && skipped.Block.Observed.Revision == 0U &&
      skipped.FloorAt(-1060,-900,120), "incomplete render bridge cannot acknowledge collision-only apply");
  Consumer incomplete(Ice::kObjects); incomplete.SkipCollision = true;
  bool incompleteThrew = false;
  try { incomplete.Apply(incomplete.Destination(-1200,0,-900)); } catch (const std::runtime_error &) { incompleteThrew = true; }
  Require(incompleteThrew, "native early-return dirty context fails closed even when invocation returns true");
  Consumer preflight(Ice::kObjects);
  preflight.Mem.Unwritable = preflight.Record() + 0x24U;
  Require(!preflight.Apply(preflight.Destination(-1200,0,-900)) && preflight.Calls.empty() &&
      preflight.Mem.Float(preflight.Block.Address + 0x28U) == -1060, "preflight rejects unwritable rebase before mutation");
  Consumer fatal(Ice::kObjects); fatal.FailPc = Ice::kDynaRebuild; fatal.PersistentNativeFailure = true;
  bool threw = false;
  try { fatal.Apply(fatal.Destination(-1200,0,-900)); } catch (const std::runtime_error &) { threw = true; }
  Require(threw && fatal.Block.Observed.Revision == 0U, "failed collision repair is fatal, never acknowledged or silently resumed");
  Consumer writeFatal(Ice::kObjects); writeFatal.Mem.FailWrite = writeFatal.Block.Address + 0x2CU;
  writeFatal.Mem.PersistentFailure = true; threw = false;
  try { writeFatal.Apply(writeFatal.Destination(-1200,0,-900)); } catch (const std::runtime_error &) { threw = true; }
  Require(threw, "failed scalar rollback also fails closed");
}
} // namespace

int main() {
  TestDescriptorsAndVariants();
  TestGeometryAndReceiverOwnership();
  TestHoleSolvedAndSameActorReset();
  TestContactAndMovingDeferrals();
  TestPartialFailuresAndFatalRepair();
  return 0;
}
