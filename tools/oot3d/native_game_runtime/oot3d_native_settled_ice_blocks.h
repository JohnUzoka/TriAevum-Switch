#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace Oot3dNativeGame::LanSettledIceBlocks {

// Canonical EUR native evidence: ActorInit 0x510FD4 / 0x511FE8.
// Neither initializer selects a static variant from params: both create the
// moving dyna block and replace actor.params with their own local control index.
struct Family {
  std::uint16_t Id;
  std::uint32_t Init, Update, Destroy, Idle, Slide, Reset, Rise;
};
inline constexpr Family kGnd{0x01B7U, 0x0028A708U, 0x002AB9C4U, 0x0028A818U,
                            0x00197C1CU, 0x00197344U, 0x00196D20U, 0x001544B0U};
inline constexpr Family kObjects{0x00D6U, 0x00278284U, 0x0029BEC4U, 0x00278350U,
                                0x001979D0U, 0x00196F54U, 0U, 0x0015441CU};
inline constexpr std::uint32_t kGndHole = 0x001C7318U, kObjectsSolved = 0x001976E4U;
inline constexpr std::uint32_t kGndTiles = 0x00510FF4U;
inline constexpr std::uint32_t kDynaRebuild = 0x00477E44U, kMatrixBuild = 0x00358188U;
inline constexpr std::uint32_t kModelTransform = 0x003721E0U;
inline constexpr std::uint8_t kNativeIdle = 0U, kSolved = 1U, kHole = 3U;
inline constexpr std::array<std::uint32_t, 6> kHookPcs{
    kGnd.Init, kGnd.Update, kGnd.Destroy, kObjects.Init, kObjects.Update, kObjects.Destroy};
inline auto HookPcs() noexcept { return std::span(kHookPcs); }
inline const Family *Classifier(std::uint16_t id) noexcept {
  return id == kGnd.Id ? &kGnd : id == kObjects.Id ? &kObjects : nullptr;
}
inline bool Supported(std::uint16_t id, std::uint16_t /* originalParams */) noexcept {
  return Classifier(id) != nullptr;
}
inline bool Idle(std::uint32_t action) noexcept {
  return action == kGnd.Idle || action == kObjects.Idle || action == kObjectsSolved;
}
inline bool Moving(std::uint32_t action) noexcept {
  return action == kGnd.Slide || action == kGnd.Reset || action == kGnd.Rise ||
         action == kGndHole || action == kObjects.Slide || action == kObjects.Rise;
}

// 0x34678C's complete 22-cell native control graph. Cell 8 is a retained
// sunken block; cells 0,1,5,13,16,20,21 immediately sink and respawn instead.
inline constexpr std::array<std::uint8_t, 22> kTileX{
    0,0,0,0,0,0,2,2,2,2,3,3,3,4,4,4,6,6,6,6,6,6};
inline constexpr std::array<std::uint8_t, 22> kTileZ{
    5,4,3,2,1,0,5,4,2,1,6,1,0,5,3,2,5,4,3,2,1,0};
inline bool PersistentTile(std::size_t tile) noexcept {
  return tile < kTileX.size() && tile != 0U && tile != 1U && tile != 5U &&
         tile != 13U && tile != 16U && tile != 20U && tile != 21U;
}
template <typename State> int GndTile(const State &state) noexcept {
  const float x = std::bit_cast<float>(state.Value.Position[0]);
  const float z = std::bit_cast<float>(state.Value.Position[2]);
  for (std::size_t tile = 0U; tile < kTileX.size(); ++tile)
    if (PersistentTile(tile) && x == 2552.0F + 120.0F * kTileX[tile] &&
        z == -540.0F - 120.0F * kTileZ[tile]) return static_cast<int>(tile);
  return -1;
}
inline bool ObjectsResetRegion(float x, float z) noexcept {
  // ARM unsigned comparisons of negative float bits at 0x1971E4..0x197274.
  return (x <= -1660.0F && z <= -1060.0F) || (x <= -1580.0F && z >= -420.0F) ||
         (x >= -980.0F && z <= -1180.0F) || (x >= -860.0F && z >= -700.0F);
}
template <typename State> bool ValidState(const State &state) noexcept {
  const auto &spawn = state.Identity.Spawn;
  const auto *family = Classifier(spawn.Id);
  if (!family || state.Generation == 0U || state.Value.Rotation != spawn.Rotation) return false;
  for (const auto bits : state.Value.Position)
    if (!std::isfinite(std::bit_cast<float>(bits))) return false;
  const float x = std::bit_cast<float>(state.Value.Position[0]);
  const float y = std::bit_cast<float>(state.Value.Position[1]);
  const float z = std::bit_cast<float>(state.Value.Position[2]);
  if (family == &kGnd) {
    // Init only assigns its two independent global slots at these original
    // placements. Other placements do not have a validated local control index.
    if (spawn.Position[1] != -320 ||
        !((spawn.Position[0] == 2792 && spawn.Position[2] == -1020) ||
          (spawn.Position[0] == 3032 && spawn.Position[2] == -900))) return false;
    const int tile = GndTile(state);
    return tile >= 0 && (tile == 8 ? state.Lifecycle == kHole && y == -420.0F :
                                    state.Lifecycle == kNativeIdle && y == -320.0F);
  }
  if (spawn.Position != std::array<std::int16_t, 3>{-1060, 0, -900} || y != 0.0F) return false;
  if (x == -1387.0F && z == -260.0F) return state.Lifecycle == kSolved;
  if (state.Lifecycle != kNativeIdle || ObjectsResetRegion(x, z)) return false;
  // Complete reachable settled graph from the spawn, using 0x1979D0's
  // coordinate-keyed endpoint tables (0x511F94..0x511FE7). Reset endpoints
  // return to the spawn and the solved endpoint has no outgoing movement.
  constexpr std::array<std::array<std::int16_t, 2>, 25> positions{{
      {-1060,-900},{-1060,-580},{-1060,-1087},{-860,-900},{-1200,-900},
      {-1580,-580},{-860,-1087},{-1200,-780},{-1200,-1260},{-1580,-860},
      {-860,-780},{-1680,-780},{-1387,-860},{-1680,-860},{-1680,-660},
      {-1387,-260},{-1387,-1260},{-1240,-660},{-1780,-660},{-1240,-340},
      {-1240,-820},{-1780,-740},{-860,-820},{-1680,-820},{-860,-740}}};
  for (const auto &position : positions)
    if (x == position[0] && z == position[1]) return true;
  return false;
}

template <typename Memory, typename Actor>
bool Registration(Memory &memory, std::uint32_t play, Actor &actor) {
  std::uint32_t collision = 50U, owner = 0U, header = 0U;
  std::uint16_t flags = 0U;
  if (!memory.Read32(actor.Address + 0x1A4U, &collision) || collision >= 50U) return false;
  const auto context = play + 0xAE8U, record = context + collision * 0x6CU;
  if (!memory.Read32(record + 4U, &owner) || owner != actor.Address ||
      !memory.Read32(record + 8U, &header) || header == 0U ||
      !memory.Read16(context + 0x151CU + collision * 2U, &flags) || (flags & 7U) != 1U) return false;
  actor.Collision = collision;
  return true;
}

template <typename Memory, typename Actor>
bool Observe(Memory &memory, std::uint32_t play, Actor &actor) {
  const auto *family = Classifier(actor.Observed.Identity.Spawn.Id);
  std::uint16_t id = 0U, index = 0U;
  std::uint32_t init = 1U, update = 0U, push = 1U, fall = 1U, speed = 1U;
  if (!family || !memory.Read16(actor.Address, &id) || id != family->Id ||
      !memory.Read32(actor.Address + 0x134U, &init) || init != 0U ||
      !memory.Read32(actor.Address + 0x13CU, &update) || update != family->Update ||
      !memory.Read32(actor.Address + 0x1BCU, &actor.Action) ||
      !(actor.Action == family->Idle || (family == &kObjects && actor.Action == kObjectsSolved)) ||
      !memory.Read32(actor.Address + 0x1A8U, &push) || std::bit_cast<float>(push) != 0.0F ||
      !memory.Read32(actor.Address + 0x64U, &fall) || std::bit_cast<float>(fall) != 0.0F ||
      !memory.Read32(actor.Address + 0x6CU, &speed) || std::bit_cast<float>(speed) != 0.0F ||
      !memory.Read16(actor.Address + 0x1CU, &index) || !Registration(memory, play, actor)) return false;
  auto observed = actor.Observed;
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t home = 0U, target = 0U;
    std::uint16_t rotation = 0U;
    if (!memory.Read32(actor.Address + 8U + axis * 4U, &home) ||
        std::bit_cast<float>(home) != static_cast<float>(observed.Identity.Spawn.Position[axis]) ||
        !memory.Read32(actor.Address + 0x28U + axis * 4U, &observed.Value.Position[axis]) ||
        !memory.Read16(actor.Address + 0xBCU + axis * 2U, &rotation)) return false;
    observed.Value.Rotation[axis] = static_cast<std::int16_t>(rotation);
    if (!memory.Read32(actor.Address + 0x1C0U + axis * 4U, &target) ||
        target != (axis == 1U ? home : observed.Value.Position[axis])) return false;
  }
  observed.Lifecycle = actor.Action == kObjectsSolved ? kSolved : kNativeIdle;
  if (family == &kGnd) {
    const auto expectedIndex = observed.Identity.Spawn.Position[0] == 2792 ? 0U : 1U;
    std::uint8_t tile = 0xFFU;
    if (index != expectedIndex || !memory.Read8(kGndTiles + index, &tile)) return false;
    if (tile == 8U) observed.Lifecycle = kHole;
    if (GndTile(observed) != tile) return false;
  } else if (index != 0U) return false;
  if (!ValidState(observed)) return false;
  actor.Observed = observed;
  return true;
}

// Parent also supplies its gameplay/cutscene and dispatch-safe boundary. Every
// rider (not just Link), dyna interaction and native push reference defers apply.
template <typename Memory, typename Actor>
bool Safe(Memory &memory, std::uint32_t play, Actor &actor) {
  if (!Observe(memory, play, actor)) return false;
  std::uint8_t interaction = 1U;
  if (!memory.Read8(actor.Address + 0x1B8U, &interaction) || interaction != 0U) return false;
  std::uint32_t player = 0U, pushing = 0U;
  if (!memory.Read32(play + 0x20ACU, &player) || player == 0U ||
      !memory.Read32(player + 0x1714U, &pushing) || (pushing & 0x10U) != 0U) return false;
  for (const auto offset : std::array<std::uint32_t, 3>{0x16F8U,0x172CU,0x1740U}) {
    std::uint32_t reference = 0U;
    if (!memory.Read32(player + offset, &reference) || reference == actor.Address) return false;
  }
  for (std::uint32_t category = 0U; category < 12U; ++category) {
    std::uint32_t address = 0U;
    if (!memory.Read32(play + 0x209CU + category * 8U, &address)) return false;
    std::uint32_t walked = 0U;
    for (; address != 0U && walked < 512U; ++walked) {
      std::uint32_t next = 0U;
      std::uint8_t floor = 50U;
      if (!memory.Read32(address + 0x130U, &next) || !memory.Read8(address + 0x81U, &floor)) return false;
      if (address != actor.Address && floor == actor.Collision) return false;
      address = next;
    }
    if (address != 0U) return false;
  }
  return true;
}

// Native lifecycle: neither family kills/unregisters its actor in slide/hole/
// reset. Gnd Hole sinks to home.y-100 and returns Idle in cell 8. Reset sinks
// to home.y-300, relocates to original home.y-100, then Rise returns to home.
// IceObjects falls to -300, relocates to home.y-60, and Rise returns to home;
// its solved endpoint switches to 0x1976E4. Keep generation across all these
// transitions; only actual Init/Destroy/reinit creates/removes an incarnation.
// No switch, chest, camera or progression calls are made here.
//
// native(kMatrixBuild, actor, play) is a SPECIALIZED bridge, NOT a raw two-GPR
// call: r0=actor+0x148, r1/r2/r3=sign-extended shape rot x/y/z, s0/s1/s2=local
// scale x/y/z, s3/s4/s5=world x/(world y+shape.yOffset*scale.y)/world z.
// native(kDynaRebuild,play,play+0xAE8) and native(kModelTransform,handle,
// actor+0x148) are ordinary two-GPR ABI. A false callback must be repairable;
// failed repair throws and the parent MUST latch fatal and not resume guest.
template <typename Memory, typename Actor, typename State, typename Native>
bool Apply(Memory &memory, std::uint32_t play, Actor &actor, const State &state, Native &&native) {
  if (!ValidState(state) || actor.Observed.Identity != state.Identity ||
      actor.Observed.Generation != state.Generation || !Safe(memory, play, actor)) return false;
  const auto *family = Classifier(state.Identity.Spawn.Id);
  const auto oldObserved = actor.Observed;
  const auto record = play + 0xAE8U + actor.Collision * 0x6CU;
  std::uint32_t header = 0U, handle = 0U, flags = 0U;
  std::uint16_t index = 0U;
  std::uint8_t oldTile = 0U;
  if (!memory.Read32(record + 8U, &header) || !memory.Read32(actor.Address + 0x1CCU, &handle) || handle == 0U ||
      !memory.Read32(actor.Address + 4U, &flags) || !memory.Read16(actor.Address + 0x1CU, &index) ||
      !memory.IsWritable(handle + 0xACU, 1U) || !memory.IsWritable(actor.Address + 0x148U, 48U) ||
      !memory.IsWritable(handle + 0x7CU, 48U) || !memory.IsWritable(play + 0xAE8U, 1U)) return false;
  if (family == &kGnd && (!memory.Read8(kGndTiles + index, &oldTile) ||
                         !memory.IsWritable(kGndTiles + index, 1U))) return false;
  constexpr std::array<std::uint32_t, 14> offsets{
      0x28U,0x2CU,0x30U,0x108U,0x10CU,0x110U,0x1C0U,0x1C4U,0x1C8U,0x64U,0x6CU,0x1A8U,0x1BCU,4U};
  const auto &p = state.Value.Position;
  const std::array<std::uint32_t, offsets.size()> desired{
      p[0],p[1],p[2],p[0],p[1],p[2],p[0],
      std::bit_cast<std::uint32_t>(static_cast<float>(state.Identity.Spawn.Position[1])),p[2],0U,0U,0U,
      state.Lifecycle == kSolved ? kObjectsSolved : family->Idle,
      family == &kObjects ? flags & ~0x10U : flags};
  std::array<std::uint32_t, offsets.size()> before{};
  for (std::size_t i = 0U; i < offsets.size(); ++i)
    if (!memory.Read32(actor.Address + offsets[i], &before[i]) ||
        !memory.IsWritable(actor.Address + offsets[i], 4U)) return false;
  constexpr std::array<std::uint32_t, 12> transformOffsets{
      0x18U,0x1CU,0x20U,0x2CU,0x30U,0x34U,0x38U,0x3CU,0x40U,0x4CU,0x50U,0x54U};
  constexpr std::array<std::uint32_t, 6> rotationOffsets{0x24U,0x26U,0x28U,0x44U,0x46U,0x48U};
  std::array<std::uint32_t, transformOffsets.size()> oldTransforms{};
  std::array<std::uint16_t, rotationOffsets.size()> oldRotations{};
  for (std::size_t i = 0U; i < transformOffsets.size(); ++i)
    if (!memory.Read32(record + transformOffsets[i], &oldTransforms[i]) ||
        !memory.IsWritable(record + transformOffsets[i], 4U)) return false;
  for (std::size_t i = 0U; i < rotationOffsets.size(); ++i)
    if (!memory.Read16(record + rotationOffsets[i], &oldRotations[i]) ||
        !memory.IsWritable(record + rotationOffsets[i], 2U)) return false;
  const auto repairGeometry = [&] {
    std::uint8_t dirty = 0U;
    if (!memory.Read8(play + 0xAE8U, &dirty) || !memory.Write8(play + 0xAE8U, dirty | 1U) ||
        !native(kDynaRebuild, play, play + 0xAE8U) ||
        !memory.Read8(play + 0xAE8U, &dirty) || (dirty & 1U) != 0U ||
        !native(kMatrixBuild, actor.Address, play) ||
        !native(kModelTransform, handle, actor.Address + 0x148U) || !memory.Write8(handle + 0xACU, 1U)) return false;
    for (std::uint32_t offset = 0U; offset < 48U; offset += 4U) {
      std::uint32_t matrix = 0U, model = 0U;
      if (!memory.Read32(actor.Address + 0x148U + offset, &matrix) ||
          !memory.Read32(handle + 0x7CU + offset, &model) || matrix != model) return false;
    }
    return true;
  };
  const auto rollback = [&] {
    bool restored = true;
    for (std::size_t i = 0U; i < offsets.size(); ++i)
      restored = memory.Write32(actor.Address + offsets[i], before[i]) && restored;
    for (std::size_t i = 0U; i < transformOffsets.size(); ++i)
      restored = memory.Write32(record + transformOffsets[i], oldTransforms[i]) && restored;
    for (std::size_t i = 0U; i < rotationOffsets.size(); ++i)
      restored = memory.Write16(record + rotationOffsets[i], oldRotations[i]) && restored;
    if (family == &kGnd) restored = memory.Write8(kGndTiles + index, oldTile) && restored;
    if (!restored || !repairGeometry())
      throw std::runtime_error("settled ice native repair failed; guest must not resume with partial collision");
    actor.Observed = oldObserved;
    actor.Action = before[12];
  };
  for (std::size_t i = 0U; i < offsets.size(); ++i)
    if (!memory.Write32(actor.Address + offsets[i], desired[i])) { rollback(); return false; }
  if ((family == &kGnd && !memory.Write8(kGndTiles + index, static_cast<std::uint8_t>(GndTile(state)))) ||
      !repairGeometry()) { rollback(); return false; }
  std::uint32_t afterHeader = 0U, afterHandle = 0U;
  if (!Observe(memory, play, actor) || actor.Observed.Value != state.Value || actor.Observed.Lifecycle != state.Lifecycle ||
      !memory.Read32(record + 8U, &afterHeader) || afterHeader != header ||
      !memory.Read32(actor.Address + 0x1CCU, &afterHandle) || afterHandle != handle) { rollback(); return false; }
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t scale = 0U, position = 0U, actorScale = 0U, matrixPosition = 0U, overridePosition = 0U;
    std::uint16_t rotation = 0U;
    std::uint32_t expectedPosition = p[axis];
    if (axis == 1U) {
      std::uint32_t offset = 0U, yScale = 0U;
      if (!memory.Read32(actor.Address + 0xC4U, &offset) || !memory.Read32(actor.Address + 0x58U, &yScale)) {
        rollback(); return false;
      }
      expectedPosition = std::bit_cast<std::uint32_t>(std::bit_cast<float>(p[1]) +
          std::bit_cast<float>(offset) * std::bit_cast<float>(yScale));
    }
    if (!memory.Read32(record + 0x4CU + axis * 4U, &position) || position != expectedPosition ||
        !memory.Read32(record + 0x38U + axis * 4U, &scale) ||
        !memory.Read32(actor.Address + 0x54U + axis * 4U, &actorScale) || scale != actorScale ||
        !memory.Read16(record + 0x44U + axis * 2U, &rotation) ||
        rotation != static_cast<std::uint16_t>(state.Value.Rotation[axis]) ||
        !memory.Read32(actor.Address + 0x154U + axis * 16U, &matrixPosition) || matrixPosition != expectedPosition ||
        !memory.Read32(handle + 0x88U + axis * 16U, &overridePosition) || overridePosition != expectedPosition ||
        !memory.Write32(record + 0x2CU + axis * 4U, position) ||
        !memory.Write32(record + 0x18U + axis * 4U, scale) ||
        !memory.Write16(record + 0x24U + axis * 2U, rotation)) { rollback(); return false; }
  }
  actor.Observed = state;
  return true;
}

} // namespace Oot3dNativeGame::LanSettledIceBlocks
