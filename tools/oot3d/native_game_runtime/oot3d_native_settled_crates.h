#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace Oot3dNativeGame::LanSettledCrates {

// Canonical EUR BgSpot15Rrbox ActorInit 0x513B20, size 0x1E0.
// Init registers dyna collision for EVERY params value; only params & 0x3F
// selects the native switch. There is no static/noncolliding params variant.
struct Descriptor {
  std::uint16_t Id;
  std::uint32_t Init, Destroy, Update, Draw, ActionOffset, ModelOffset;
};
inline constexpr Descriptor kCrate{0x0107U, 0x0028C9A0U, 0x0028CAACU,
    0x002AD484U, 0x002AD440U, 0x1BCU, 0x1DCU};
inline constexpr std::uint16_t kActorId = kCrate.Id;
inline constexpr std::uint32_t kIdle = 0x00184FF8U, kPush = 0x003BD528U,
    kFall = 0x003BC294U, kSolvedAction = 0x003B3080U;
inline constexpr std::uint32_t kIdleSetup = 0x00315FD8U, kFloorProbe = 0x00315EDCU,
    kRemovalHook = 0x003BC2F8U, kActorDelete = 0x002DA114U;
inline constexpr std::uint32_t kDynaRebuild = 0x00477E44U, kMatrixBuild = 0x00358188U,
    kModelTransform = 0x003721E0U;
inline constexpr std::uint8_t kNativeIdle = 0U, kSolved = 1U, kRemoved = 2U;
inline constexpr float kAbyss = -31990.0F;
inline constexpr std::array<std::array<float, 3>, 2> kSolvedPositions{{
    {770.0F,1490.0F,-299.0F}, {770.0F,1550.0F,-299.0F}}};
inline constexpr std::array<std::uint32_t, 4> kHookPcs{
    kCrate.Init,kCrate.Destroy,kCrate.Update,kRemovalHook};
inline auto HookPcs() noexcept { return std::span(kHookPcs); }
inline constexpr const Descriptor *Classifier(std::uint16_t id) noexcept {
  return id == kActorId ? &kCrate : nullptr;
}
inline constexpr bool Supported(std::uint16_t id, std::uint16_t /* originalParams */) noexcept {
  return Classifier(id) != nullptr;
}
inline constexpr bool Idle(std::uint32_t action) noexcept {
  return action == kIdle || action == kSolvedAction;
}
inline constexpr bool Moving(std::uint32_t action) noexcept {
  return action == kPush || action == kFall;
}

// Init -> Idle -> Push (20-unit native step, own heading +0x1B0).
// Push rebases home.x/z, then either IdleSetup or Fall. Fall snaps to native
// floor +0x84 and IdleSetup, or kills below -31990. No same-life reset exists.
// Switch-set Init instead picks one of 0x513B08's two positions using the
// native global counter at 0x513AB8, then selects permanently SolvedAction.
// That counter and its Destroy reset remain native/local, never packet data.
// SolvedAction clears LOCAL Link's push bit; NEVER call it for remote apply.
// Destroy alone is room teardown, not evidence of an abyss removal.
struct EventDescriptor {
  std::uint32_t Pc;
  std::uint8_t ActorGpr;
  bool PlayFromContext;
};
// At 0x3BC2F8 the fall action has already popped its saved registers; r0 is
// actor but r5 is NOT play. Observe the branch before Actor_Kill, using the
// parent's current play context. DescribeState rejects its untaken condition.
inline constexpr EventDescriptor kRemovalEvent{kRemovalHook,0U,true};

struct InitDescriptor {
  std::uint32_t Pc, Counter;
  std::uint8_t ActorGpr, PlayGpr, ResultGpr;
};
// AFTER Flags_GetSwitch, BEFORE CMP recomputes CPSR. This is a scoped hook
// only while SpawnActor(initialize=true) creates the exact NEW receiver owner;
// not an ordinary source-event hook and never an Init rerun on a live actor.
inline constexpr InitDescriptor kInitEvent{0x0028CA30U,0x00513AB8U,4U,5U,0U};

template <typename Memory> bool ReadInitCounter(Memory &memory, std::uint16_t &counter) {
  return memory.Read16(kInitEvent.Counter, &counter) && counter <= 2U;
}
template <typename Memory> void RestoreInitCounter(Memory &memory, std::uint16_t counter) {
  std::uint16_t restored = 3U;
  if (counter > 2U || !memory.IsWritable(kInitEvent.Counter, 2U) ||
      !memory.Write16(kInitEvent.Counter, counter) || !ReadInitCounter(memory, restored) || restored != counter)
    throw std::runtime_error("settled crate Init counter repair failed; guest must not resume");
}

// The two flag-selected scene rows load in this order. Unlike ordinary crates
// in souko, MQ Spirit and spot20 (including yaw 6189), these are the only
// catalogued params=4 completion variants. Never use native pointers, world
// position or collision slot to decide which global Init endpoint belongs here.
template <typename State> int SolvedSlot(const State &state) noexcept {
  const auto &spawn = state.Identity.Spawn;
  if (spawn.Params != 4U) return -1;
  if (state.Identity.Index == 5U && spawn.Position == std::array<std::int16_t, 3>{910,1561,-519} &&
      spawn.Rotation == std::array<std::int16_t, 3>{0,-16384,0}) return 0;
  if (state.Identity.Index == 6U && spawn.Position == std::array<std::int16_t, 3>{950,1561,-459} &&
      spawn.Rotation == std::array<std::int16_t, 3>{0,0,0}) return 1;
  return -1;
}

template <typename State> bool ValidState(const State &state) noexcept {
  const auto &spawn = state.Identity.Spawn;
  if (!Supported(spawn.Id, spawn.Params) || state.Generation == 0U ||
      state.Lifecycle > kRemoved || state.Value.Rotation != spawn.Rotation) return false;
  for (const auto bits : state.Value.Position) {
    const float value = std::bit_cast<float>(bits);
    if (!std::isfinite(value) || std::abs(value) > 32760.0F) return false;
  }
  const float y = std::bit_cast<float>(state.Value.Position[1]);
  if (state.Lifecycle == kRemoved) return y <= kAbyss;
  if (y <= kAbyss) return false;
  if (state.Lifecycle == kSolved) {
    const int slot = SolvedSlot(state);
    if (slot < 0) return false;
    const auto &position = kSolvedPositions[static_cast<std::size_t>(slot)];
    return state.Value.Position == std::array<std::uint32_t, 3>{
        std::bit_cast<std::uint32_t>(position[0]),std::bit_cast<std::uint32_t>(position[1]),
        std::bit_cast<std::uint32_t>(position[2])};
  }
  // Arbitrary native push headings and collision-derived floor heights are
  // not an invented Cartesian endpoint table. Apply additionally requires
  // the receiver's actual native five-sample support probe to accept the pose.
  return true;
}
template <typename State> bool AllowsTransition(const State &canonical, const State &proposal) noexcept {
  if (!ValidState(canonical) || !ValidState(proposal) || canonical.Identity != proposal.Identity ||
      canonical.Generation != proposal.Generation) return false;
  if (canonical.Lifecycle != kNativeIdle)
    return proposal.Lifecycle == canonical.Lifecycle && proposal.Value == canonical.Value;
  return true;
}

template <typename Memory, typename Actor>
bool Registration(Memory &memory, std::uint32_t play, Actor &actor) {
  std::uint32_t slot = 50U, owner = 0U, header = 0U;
  std::uint16_t flags = 0U;
  if (!memory.Read32(actor.Address + 0x1A4U, &slot) || slot >= 50U) return false;
  const auto context = play + 0xAE8U, record = context + slot * 0x6CU;
  if (!memory.Read32(record + 4U, &owner) || owner != actor.Address ||
      !memory.Read32(record + 8U, &header) || header == 0U ||
      !memory.Read16(context + 0x151CU + slot * 2U, &flags) || (flags & 7U) != 1U) return false;
  actor.Collision = slot;
  return true;
}

// Parent snapshots the bounded counter BEFORE deleting a reset owner (native
// Destroy zeroes it at 0x28CAD4), or immediately before spawning a missing one.
// At this hook set r0 to nativeSwitchResult below; do not touch switch memory.
// Solved native Init reads signed counter at 0x28CA48, indexes table +0x50,
// and increments it at 0x28CA70. After synchronous Init verify slot+1, then
// restore the pre-delete/pre-spawn snapshot on success AND failure before any
// guest continuation. Serialize this scope: no other Init/Destroy may execute
// while the temporary counter is selected. Existing live owners are untouched.
template <typename Memory, typename State>
bool SelectNewInit(Memory &memory, std::uint32_t play, std::uint32_t address,
                   const State &state, bool authorizedNewOwner, std::uint32_t &nativeSwitchResult) {
  if (!authorizedNewOwner || !ValidState(state) || state.Lifecycle == kRemoved || address == 0U ||
      address > UINT32_MAX - 0x1E0U || play == 0U || play > UINT32_MAX - 0x4000U) return false;
  std::uint16_t id = 0U, params = 0U, counter = 3U;
  std::uint32_t action = 1U, model = 0U, slot = 50U, owner = 0U, header = 0U;
  std::uint16_t flags = 0U;
  const auto &spawn = state.Identity.Spawn;
  if (!memory.Read16(address, &id) || id != spawn.Id ||
      !memory.Read16(address + 0x1CU, &params) || params != spawn.Params ||
      !memory.Read32(address + kCrate.ActionOffset, &action) || action != 0U ||
      !memory.Read32(address + kCrate.ModelOffset, &model) || model == 0U ||
      !memory.Read32(address + 0x1A4U, &slot) || slot >= 50U || !ReadInitCounter(memory, counter)) return false;
  const auto context = play + 0xAE8U, record = context + slot * 0x6CU;
  if (!memory.Read32(record + 4U, &owner) || owner != address ||
      !memory.Read32(record + 8U, &header) || header == 0U ||
      !memory.Read16(context + 0x151CU + slot * 2U, &flags) || (flags & 7U) != 1U) return false;
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t home = 0U;
    std::uint16_t rotation = 0U;
    if (!memory.Read32(address + 8U + axis * 4U, &home) ||
        std::bit_cast<float>(home) != static_cast<float>(spawn.Position[axis]) ||
        !memory.Read16(address + 0x14U + axis * 2U, &rotation) ||
        static_cast<std::int16_t>(rotation) != spawn.Rotation[axis]) return false;
  }
  if (state.Lifecycle == kSolved) {
    std::uint16_t scene = 0U;
    std::uint8_t room = 1U;
    if (!memory.Read16(play + 0x104U, &scene) || scene != 95U ||
        !memory.Read8(address + 3U, &room) || room != 0U ||
        !memory.IsWritable(kInitEvent.Counter, 2U)) return false;
    const auto selected = static_cast<std::uint16_t>(SolvedSlot(state));
    if (!memory.Write16(kInitEvent.Counter, selected) || !ReadInitCounter(memory, counter) || counter != selected)
      throw std::runtime_error("settled crate scoped Init counter selection failed; repair before guest resumes");
  }
  nativeSwitchResult = state.Lifecycle == kSolved ? 1U : 0U;
  return true;
}

template <typename Memory, typename Actor>
bool NativeIdentity(Memory &memory, std::uint32_t play, const Actor &actor) {
  std::uint16_t id = 0U, params = 0U;
  std::uint32_t init = 1U, destroy = 0U;
  const auto &spawn = actor.Observed.Identity.Spawn;
  if (actor.Address == 0U || actor.Address > UINT32_MAX - 0x1E0U ||
      play == 0U || play > UINT32_MAX - 0x4000U || !Supported(spawn.Id, spawn.Params) ||
      !memory.Read16(actor.Address, &id) || id != spawn.Id ||
      !memory.Read16(actor.Address + 0x1CU, &params) || params != spawn.Params ||
      !memory.Read32(actor.Address + 0x134U, &init) || init != 0U ||
      !memory.Read32(actor.Address + 0x138U, &destroy) || destroy != kCrate.Destroy) return false;
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint16_t rotation = 0U;
    if (!memory.Read16(actor.Address + 0x14U + axis * 2U, &rotation) ||
        static_cast<std::int16_t>(rotation) != spawn.Rotation[axis]) return false;
  }
  return true;
}
template <typename Memory, typename Actor, typename State>
bool ReadTransform(Memory &memory, const Actor &actor, State &state) {
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint16_t rotation = 0U;
    if (!memory.Read32(actor.Address + 0x28U + axis * 4U, &state.Value.Position[axis]) ||
        !memory.Read16(actor.Address + 0xBCU + axis * 2U, &rotation)) return false;
    state.Value.Rotation[axis] = static_cast<std::int16_t>(rotation);
  }
  return true;
}
template <typename Memory, typename Actor>
bool Observe(Memory &memory, std::uint32_t play, Actor &actor) {
  std::uint32_t update = 0U, draw = 0U, action = 0U;
  auto observed = actor.Observed;
  if (!NativeIdentity(memory, play, actor) ||
      !memory.Read32(actor.Address + 0x13CU, &update) ||
      !memory.Read32(actor.Address + 0x140U, &draw) ||
      !memory.Read32(actor.Address + kCrate.ActionOffset, &action) ||
      !ReadTransform(memory, actor, observed)) return false;
  if (update == 0U && draw == 0U && action == kFall) {
    observed.Lifecycle = kRemoved;
  } else {
    if (update != kCrate.Update || draw != kCrate.Draw || !Idle(action) ||
        !Registration(memory, play, actor)) return false;
    observed.Lifecycle = action == kSolvedAction ? kSolved : kNativeIdle;
    for (const auto offset : std::array<std::uint32_t, 8>{
        0x60U,0x64U,0x68U,0x6CU,0x70U,0x1A8U,0x1CCU,0x1D0U}) {
      std::uint32_t value = 0U;
      if (!memory.Read32(actor.Address + offset, &value) || std::bit_cast<float>(value) != 0.0F) return false;
    }
    if (observed.Lifecycle == kNativeIdle) {
      for (const auto axis : std::array<std::uint32_t, 2>{0U,2U}) {
        std::uint32_t home = 0U;
        if (!memory.Read32(actor.Address + 8U + axis * 4U, &home) || home != observed.Value.Position[axis]) return false;
      }
      std::uint32_t homeY = 0U, floor = 0U;
      if (!memory.Read32(actor.Address + 0x0CU, &homeY) ||
          std::bit_cast<float>(homeY) != static_cast<float>(observed.Identity.Spawn.Position[1]) ||
          !memory.Read32(actor.Address + 0x84U, &floor)) return false;
      if (observed.Value.Position[1] != homeY && floor != observed.Value.Position[1]) return false;
    }
    if (observed.Lifecycle == kSolved) {
      std::uint16_t scene = 0U;
      std::uint8_t room = 1U;
      if (!memory.Read16(play + 0x104U, &scene) || scene != 95U ||
          !memory.Read8(actor.Address + 3U, &room) || room != 0U) return false;
    }
  }
  if (!ValidState(observed)) return false;
  actor.Action = action; actor.Observed = observed;
  return true;
}
template <typename Memory, typename Actor>
bool DescribeState(Memory &memory, std::uint32_t play, Actor &actor, std::uint32_t pc) {
  if (pc != kRemovalHook) return Observe(memory, play, actor);
  std::uint32_t update = 0U, draw = 0U, action = 0U;
  auto observed = actor.Observed;
  if (!NativeIdentity(memory, play, actor) ||
      !memory.Read32(actor.Address + 0x13CU, &update) || update != kCrate.Update ||
      !memory.Read32(actor.Address + 0x140U, &draw) || draw != kCrate.Draw ||
      !memory.Read32(actor.Address + kCrate.ActionOffset, &action) || action != kFall ||
      !Registration(memory, play, actor) || !ReadTransform(memory, actor, observed)) return false;
  observed.Lifecycle = kRemoved;
  if (!ValidState(observed)) return false;
  actor.Action = action; actor.Observed = observed;
  return true;
}

template <typename Memory, typename Actor>
bool Safe(Memory &memory, std::uint32_t play, Actor &actor, bool resetting = false) {
  // Reset authorization bypasses ONLY receipt Reinitialize, never real motion
  // or native contact. Apply itself retains the ordinary non-reset guard.
  if (actor.MovingLocally || actor.PendingSettle || (actor.Reinitialize && !resetting) ||
      !Observe(memory, play, actor) || actor.Observed.Lifecycle == kRemoved) return false;
  for (const auto offset : std::array<std::uint32_t, 2>{0x124U,0x128U}) {
    std::uint32_t reference = 0U;
    if (!memory.Read32(actor.Address + offset, &reference) || reference != 0U) return false;
  }
  std::uint8_t interaction = 1U;
  std::uint32_t player = 0U, pushing = 0U;
  if (!memory.Read8(actor.Address + 0x1B8U, &interaction) || interaction != 0U ||
      !memory.Read32(play + 0x20ACU, &player) || player == 0U || player > UINT32_MAX - 0x1800U ||
      !memory.Read32(player + 0x1714U, &pushing) || (pushing & 0x10U) != 0U) return false;
  for (const auto offset : std::array<std::uint32_t, 3>{0x16F8U,0x172CU,0x1740U}) {
    std::uint32_t reference = 0U;
    if (!memory.Read32(player + offset, &reference) || reference == actor.Address) return false;
  }
  for (std::uint32_t category = 0U; category < 12U; ++category) {
    std::uint32_t address = 0U;
    if (!memory.Read32(play + 0x209CU + category * 8U, &address)) return false;
    std::uint32_t walked = 0U;
    while (address != 0U && walked++ < 512U) {
      std::uint32_t next = 0U;
      std::uint8_t floor = 50U;
      if (address > UINT32_MAX - 0x134U || !memory.Read32(address + 0x130U, &next) ||
          !memory.Read8(address + 0x81U, &floor) || (address != actor.Address && floor == actor.Collision)) return false;
      address = next;
    }
    if (address != 0U) return false;
  }
  return true;
}

// Parent must also require its paused/cutscene-safe native boundary and global
// CollisionReady (no OTHER pending/destroyed dyna owner), and suppress hooks
// during these calls. No remote player action, switch, camera, sound or spawn.
// native(kFloorProbe,actor,play): SPECIALIZED bridge invokes 0x315EDC with
// r0=actor,r1=play,r2=0..4 until first true; return false when unsupported.
// native(kIdleSetup,actor,play): actual r0=actor; ignores play, no player call.
// native(kMatrixBuild,actor,play): SPECIALIZED r0=actor+0x148,r1..r3=shape
// rotations,s0..s2=own scale,s3..s5=world including shape yOffset*scale.y.
// native(kModelTransform,ownHandle,actor+0x148): ordinary two-GPR ABI.
// native(kActorDelete,actor,play): SPECIALIZED r0=play+0x208C,r1=actor,r2=play;
// native(kDynaRebuild,play,play+0xAE8): ordinary two-GPR ABI, full completion.
// Unrepairable native/memory partial mutation throws; parent MUST stop guest.
template <typename Memory, typename Actor, typename State, typename Native>
bool Apply(Memory &memory, std::uint32_t play, Actor &actor, const State &state, Native &&native) {
  if (!ValidState(state) || actor.Observed.Identity != state.Identity ||
      actor.Observed.Generation != state.Generation) return false;
  auto local = actor;
  if (!Safe(memory, play, local) || !AllowsTransition(local.Observed, state)) return false;
  if (state.Lifecycle == kSolved) {
    std::uint16_t scene = 0U;
    std::uint8_t room = 1U;
    if (!memory.Read16(play + 0x104U, &scene) || scene != 95U ||
        !memory.Read8(local.Address + 3U, &room) || room != 0U) return false;
  }
  const auto oldObserved = local.Observed;
  const auto context = play + 0xAE8U, record = context + local.Collision * 0x6CU;
  const auto fatal = [] { throw std::runtime_error("settled crate native repair failed; guest must not resume with partial collision"); };
  if (state.Lifecycle == kRemoved) {
    if (!native(kActorDelete, local.Address, play) || !native(kDynaRebuild, play, context)) fatal();
    std::uint32_t owner = 1U, header = 1U;
    std::uint16_t flags = 1U;
    std::uint8_t dirty = 1U;
    if (!memory.Read32(record + 4U, &owner) || owner != 0U ||
        !memory.Read32(record + 8U, &header) || header != 0U ||
        !memory.Read16(context + 0x151CU + local.Collision * 2U, &flags) || (flags & 7U) != 0U ||
        !memory.Read8(context, &dirty) || (dirty & 1U) != 0U) fatal();
    actor.Address = 0U; actor.Action = 0U; actor.Collision = UINT32_MAX; actor.Observed = state;
    return true;
  }
  std::uint32_t handle = 0U, header = 0U;
  if (!memory.Read32(local.Address + kCrate.ModelOffset, &handle) || handle == 0U || handle > UINT32_MAX - 0xADU ||
      !memory.Read32(record + 8U, &header) || !memory.IsWritable(handle + 0x7CU, 48U) ||
      !memory.IsWritable(handle + 0xACU, 1U) || !memory.IsWritable(local.Address + 0x148U, 48U) ||
      !memory.IsWritable(context, 1U)) return false;
  constexpr std::array<std::uint32_t, 20> offsets{
      0x28U,0x2CU,0x30U,0x08U,0x10U,0x108U,0x10CU,0x110U,0x60U,0x64U,0x68U,0x6CU,
      0x70U,0x1A8U,0x1CCU,0x1D0U,0x1BCU,0x7CU,0x84U,0x1D8U};
  std::array<std::uint32_t, offsets.size()> before{};
  for (std::size_t i = 0U; i < offsets.size(); ++i)
    if (!memory.Read32(local.Address + offsets[i], &before[i]) ||
        !memory.IsWritable(local.Address + offsets[i], 4U)) return false;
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
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t scale = 0U;
    if (!memory.Read32(local.Address + 0x54U + axis * 4U, &scale) ||
        !std::isfinite(std::bit_cast<float>(scale)) || std::bit_cast<float>(scale) <= 0.0F) return false;
  }
  const auto repairGeometry = [&] {
    std::uint8_t dirty = 0U;
    if (!memory.Read8(context, &dirty) || !memory.Write8(context, dirty | 1U) ||
        !native(kDynaRebuild, play, context) || !memory.Read8(context, &dirty) || (dirty & 1U) != 0U ||
        !native(kMatrixBuild, local.Address, play) ||
        !native(kModelTransform, handle, local.Address + 0x148U) || !memory.Write8(handle + 0xACU, 1U)) return false;
    for (std::uint32_t offset = 0U; offset < 48U; offset += 4U) {
      std::uint32_t matrix = 0U, model = 0U;
      if (!memory.Read32(local.Address + 0x148U + offset, &matrix) ||
          !memory.Read32(handle + 0x7CU + offset, &model) || matrix != model) return false;
    }
    return true;
  };
  const auto rollback = [&] {
    bool restored = true;
    for (std::size_t i = 0U; i < offsets.size(); ++i)
      restored = memory.Write32(local.Address + offsets[i], before[i]) && restored;
    for (std::size_t i = 0U; i < transformOffsets.size(); ++i)
      restored = memory.Write32(record + transformOffsets[i], oldTransforms[i]) && restored;
    for (std::size_t i = 0U; i < rotationOffsets.size(); ++i)
      restored = memory.Write16(record + rotationOffsets[i], oldRotations[i]) && restored;
    if (!restored || !repairGeometry()) fatal();
    std::uint32_t repairedHandle = 0U, repairedHeader = 0U;
    local.Observed = oldObserved;
    if (!memory.Read32(local.Address + kCrate.ModelOffset, &repairedHandle) || repairedHandle != handle ||
        !memory.Read32(record + 8U, &repairedHeader) || repairedHeader != header ||
        !Observe(memory, play, local) || local.Observed.Value != oldObserved.Value ||
        local.Observed.Lifecycle != oldObserved.Lifecycle) fatal();
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      std::uint32_t position = 0U, matrix = 0U;
      auto expected = oldObserved.Value.Position[axis];
      if (axis == 1U) {
        std::uint32_t yOffset = 0U, yScale = 0U;
        if (!memory.Read32(local.Address + 0xC4U, &yOffset) ||
            !memory.Read32(local.Address + 0x58U, &yScale)) fatal();
        expected = std::bit_cast<std::uint32_t>(std::bit_cast<float>(expected) +
            std::bit_cast<float>(yOffset) * std::bit_cast<float>(yScale));
      }
      if (!memory.Read32(record + 0x4CU + axis * 4U, &position) || position != expected ||
          !memory.Read32(local.Address + 0x154U + axis * 16U, &matrix) || matrix != expected) fatal();
    }
  };
  const auto &p = state.Value.Position;
  const std::array<std::uint32_t, 17> desired{
      p[0],p[1],p[2],p[0],p[2],p[0],p[1],p[2],0U,0U,0U,0U,0U,0U,0U,0U,
      state.Lifecycle == kSolved ? kSolvedAction : kIdle};
  for (std::size_t i = 0U; i < desired.size(); ++i)
    if (!memory.Write32(local.Address + offsets[i], desired[i])) { rollback(); return false; }
  if (state.Lifecycle == kNativeIdle &&
      (!native(kFloorProbe, local.Address, play) || !native(kIdleSetup, local.Address, play))) {
    rollback(); return false;
  }
  if (!repairGeometry()) { rollback(); return false; }
  std::uint32_t afterHandle = 0U, afterHeader = 0U;
  if (!Observe(memory, play, local) || local.Observed.Value != state.Value || local.Observed.Lifecycle != state.Lifecycle ||
      !memory.Read32(local.Address + kCrate.ModelOffset, &afterHandle) || afterHandle != handle ||
      !memory.Read32(record + 8U, &afterHeader) || afterHeader != header) { rollback(); return false; }
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t position = 0U, scale = 0U, ownScale = 0U, matrix = 0U;
    std::uint16_t rotation = 0U;
    std::uint32_t expected = p[axis];
    if (axis == 1U) {
      std::uint32_t yOffset = 0U, yScale = 0U;
      if (!memory.Read32(local.Address + 0xC4U, &yOffset) ||
          !memory.Read32(local.Address + 0x58U, &yScale)) { rollback(); return false; }
      const float y = std::bit_cast<float>(p[1]) + std::bit_cast<float>(yOffset) * std::bit_cast<float>(yScale);
      if (!std::isfinite(y)) { rollback(); return false; }
      expected = std::bit_cast<std::uint32_t>(y);
    }
    if (!memory.Read32(record + 0x4CU + axis * 4U, &position) || position != expected ||
        !memory.Read32(record + 0x38U + axis * 4U, &scale) ||
        !memory.Read32(local.Address + 0x54U + axis * 4U, &ownScale) || scale != ownScale ||
        !memory.Read16(record + 0x44U + axis * 2U, &rotation) ||
        rotation != static_cast<std::uint16_t>(state.Value.Rotation[axis]) ||
        !memory.Read32(local.Address + 0x154U + axis * 16U, &matrix) || matrix != expected ||
        !memory.Write32(record + 0x2CU + axis * 4U, position) ||
        !memory.Write32(record + 0x18U + axis * 4U, scale) ||
        !memory.Write16(record + 0x24U + axis * 2U, rotation)) { rollback(); return false; }
  }
  actor.Collision = local.Collision; actor.Action = local.Action; actor.Observed = state;
  return true;
}

} // namespace Oot3dNativeGame::LanSettledCrates
