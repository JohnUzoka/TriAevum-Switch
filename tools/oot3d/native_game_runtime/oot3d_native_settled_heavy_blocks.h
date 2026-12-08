#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace Oot3dNativeGame::LanSettledHeavyBlocks {

// Canonical EUR ActorInit records: Heavy 0x5115D0, Jya 0x512314.
// Inventory names were checked against the native bodies, not their N64 analogues.
struct Descriptor {
  std::uint16_t Id;
  std::uint32_t Init, Update, Destroy, Draw, ActionOffset;
  bool Movable;
};
inline constexpr Descriptor kHeavy{0x0092U, 0x002776C0U, 0x0029AEC0U,
                                    0x002779DCU, 0x0029ACDCU, 0x1CCU, true};
inline constexpr Descriptor kSpirit{0x01D5U, 0x00240B48U, 0x002789ECU,
                                     0x00240C08U, 0x002789A0U, 0U, false};
inline constexpr std::uint16_t kActorId = kHeavy.Id, kSpiritActorId = kSpirit.Id;
inline constexpr std::uint32_t kInit = kHeavy.Init, kUpdate = kHeavy.Update,
                               kDestroy = kHeavy.Destroy;
inline constexpr std::uint32_t kInitialAction = 0x003F532CU;
inline constexpr std::uint32_t kLift = 0x0010CC88U, kFly = 0x0010F524U;
inline constexpr std::uint32_t kLand = 0x003CAD78U, kLandedAction = 0x003F0500U;
inline constexpr std::uint32_t kFragment = 0x003EE108U;
inline constexpr std::uint32_t kBreakHook = 0x0010F780U;
inline constexpr std::uint32_t kActorDelete = 0x002DA114U;
inline constexpr std::uint32_t kDynaRebuild = 0x00477E44U;
inline constexpr std::uint32_t kMatrixBuilder = 0x00358188U, kModelMatrix = 0x003721E0U;
inline constexpr std::uint8_t kInitial = 0U, kLanded = 1U, kRemoved = 2U;
inline constexpr std::int16_t kFinalPitch = static_cast<std::int16_t>(0x8AD0U);
inline constexpr std::array<std::uint32_t, 7> kHookPcs{
    kInit, kDestroy, kUpdate, kBreakHook, kSpirit.Init, kSpirit.Destroy, kSpirit.Update};
inline auto HookPcs() noexcept { return std::span(kHookPcs); }
inline constexpr const Descriptor *Describe(std::uint16_t id) noexcept {
  return id == kHeavy.Id ? &kHeavy : id == kSpirit.Id ? &kSpirit : nullptr;
}
inline constexpr bool Supported(std::uint16_t id, std::uint16_t params) noexcept {
  // Low bytes 2 and 3 are short-lived, unregistered debris. Undocumented
  // default cases are not a validated scene variant. 0=solid, 1=breakable,
  // 4=Ganon's fixed landing. The upper byte's switch remains native/local.
  const auto variant = params & 0xFFU;
  return id == kHeavy.Id && (variant == 0U || variant == 1U || variant == 4U);
}
inline constexpr bool Idle(std::uint32_t action) noexcept {
  return action == kInitialAction || action == kLandedAction;
}
inline constexpr bool Moving(std::uint32_t action) noexcept {
  return action == kLift || action == kFly || action == kLand || action == kFragment;
}

// Jya is genuinely STATIC in this binary: Init registers collision then kills
// unless adult and switch(params & 0x3F); Update only clears player+0x1714 bit
// 0x10 and actor+0x1A8. There is no action, translation, reset or moving variant.
// Its appearance belongs to native progression, not settled movement sharing.
// Heavy: Initial -> Lift(parent at +0x124) -> Fly -> Land -> no-op Landed.
// Variant 1 instead emits debris, sets its native switch, and calls Actor_Kill.
// Hook 0x10F780 is BEFORE that kill, r0/r8=actor, r6=play. Ordinary Update entry
// cannot publish the final outcome of a flying actor. Room destruction is NOT
// a break event. Initial switch suppression of variant 1 is already Removed.
// Native has no same-incarnation reset: respawn/room reload needs a new
// Generation, initialized by native Init; no re-enable flags or fake respawn.

template <typename State> bool ValidState(const State &state) noexcept {
  const auto &spawn = state.Identity.Spawn;
  if (!Supported(spawn.Id, spawn.Params) || state.Generation == 0U || state.Lifecycle > kRemoved) return false;
  for (auto bits : state.Value.Position) {
    const float value = std::bit_cast<float>(bits);
    if (!std::isfinite(value) || std::abs(value) > 32760.0F) return false;
  }
  const auto variant = spawn.Params & 0xFFU;
  if (state.Lifecycle == kRemoved) return variant == 1U;
  if (state.Lifecycle == kInitial) {
    if (state.Value.Rotation != spawn.Rotation) return false;
    for (unsigned axis = 0U; axis < 3U; ++axis)
      if (std::bit_cast<float>(state.Value.Position[axis]) != static_cast<float>(spawn.Position[axis])) return false;
    return true;
  }
  // Scene 0x64 changes every supported original variant to effective type 4.
  // Original type 1 may therefore be Landed, but only at that exact fixed
  // pose; Observe/Apply still require the receiver's native scene override.
  if (variant == 1U || variant == 4U)
    return state.Value.Position == std::array<std::uint32_t, 3>{0x44D50000U, 0x44BC0000U, 0x44010000U} &&
           state.Value.Rotation == std::array<std::int16_t, 3>{kFinalPitch, -16384, 0};
  if (state.Value.Rotation[0] != kFinalPitch || state.Value.Rotation[2] != spawn.Rotation[2]) return false;
  return true;
}

template <typename Memory, typename Actor>
bool ReadTransform(Memory &memory, Actor &actor) {
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint16_t rotation = 0U;
    if (!memory.Read32(actor.Address + 0x28U + axis * 4U, &actor.Observed.Value.Position[axis]) ||
        !memory.Read16(actor.Address + 0xBCU + axis * 2U, &rotation)) return false;
    actor.Observed.Value.Rotation[axis] = static_cast<std::int16_t>(rotation);
  }
  return true;
}

template <typename Memory, typename Actor>
bool EffectiveVariant(Memory &memory, std::uint32_t play, const Actor &actor, std::uint16_t &variant) {
  std::uint16_t id = 0U, params = 0U, scene = 0U;
  const auto &spawn = actor.Observed.Identity.Spawn;
  if (actor.Address == 0U || actor.Address > UINT32_MAX - 0x1E0U || play > UINT32_MAX - 0x4000U ||
      !Supported(spawn.Id, spawn.Params) || !memory.Read16(actor.Address, &id) || id != spawn.Id ||
      !memory.Read16(actor.Address + 0x1CU, &params) || !memory.Read16(play + 0x104U, &scene)) return false;
  const auto expected = scene == 0x64U ? static_cast<std::uint16_t>((spawn.Params & 0xFF00U) | 4U) : spawn.Params;
  if (params != expected) return false;
  variant = params & 0xFFU;
  return true;
}

template <typename State>
bool AllowsTransition(const State &canonical, const State &proposal) noexcept {
  if (!ValidState(canonical) || !ValidState(proposal) || canonical.Identity != proposal.Identity ||
      canonical.Generation != proposal.Generation) return false;
  if (canonical.Lifecycle == kRemoved) return proposal.Lifecycle == kRemoved && proposal.Value == canonical.Value;
  if (canonical.Lifecycle == kLanded) return proposal.Lifecycle == kLanded && proposal.Value == canonical.Value;
  return true;
}

template <typename Memory, typename Actor>
bool Registration(Memory &memory, std::uint32_t play, Actor &actor) {
  std::uint32_t owner = 0U, model = 0U;
  std::uint16_t flags = 0U;
  if (!memory.Read32(actor.Address + 0x1A4U, &actor.Collision) || actor.Collision >= 50U) return false;
  const auto context = play + 0xAE8U, record = context + actor.Collision * 0x6CU;
  return memory.Read32(record + 4U, &owner) && owner == actor.Address &&
         memory.Read32(record + 8U, &model) && model != 0U &&
         memory.Read16(context + 0x151CU + actor.Collision * 2U, &flags) && (flags & 7U) == 1U;
}

template <typename Memory, typename Actor>
bool Observe(Memory &memory, std::uint32_t play, Actor &actor) {
  std::uint16_t variant = 0U;
  std::uint32_t init = 1U, update = 0U, draw = 0U, destroy = 0U;
  if (!EffectiveVariant(memory, play, actor, variant) || !memory.Read32(actor.Address + 0x134U, &init) || init != 0U ||
      !memory.Read32(actor.Address + 0x138U, &destroy) || destroy != kDestroy ||
      !memory.Read32(actor.Address + 0x13CU, &update) || !memory.Read32(actor.Address + 0x140U, &draw) ||
      !memory.Read32(actor.Address + kHeavy.ActionOffset, &actor.Action) || !ReadTransform(memory, actor)) return false;
  if (variant == 1U && update == 0U && draw == 0U) {
    actor.Observed.Lifecycle = kRemoved;
    return ValidState(actor.Observed);
  }
  if (update != kUpdate || draw != kHeavy.Draw || !Registration(memory, play, actor)) return false;
  if (actor.Action == kInitialAction) actor.Observed.Lifecycle = kInitial;
  else if (actor.Action == kLandedAction && variant != 1U) actor.Observed.Lifecycle = kLanded;
  else return false;
  if (!ValidState(actor.Observed)) return false;
  if (variant == 4U && actor.Observed.Lifecycle == kLanded)
    return actor.Observed.Value.Position == std::array<std::uint32_t, 3>{0x44D50000U, 0x44BC0000U, 0x44010000U} &&
           actor.Observed.Value.Rotation == std::array<std::int16_t, 3>{kFinalPitch, -16384, 0};
  return true;
}

// Variant-1 Init can retire before its first Update, leaving action NULL.
// A room-destroyed live block has its initialized action instead and is NOT
// this outcome. Keep the native removal event distinct from room teardown.
template <typename Memory, typename Actor>
bool ObserveInitializationRetirement(Memory &memory, std::uint32_t play, Actor &actor) {
  Actor local = actor;
  if (!Observe(memory, play, local) || local.Observed.Lifecycle != kRemoved || local.Action != 0U) return false;
  for (unsigned axis = 0U; axis < 3U; ++axis)
    if (std::bit_cast<float>(local.Observed.Value.Position[axis]) != static_cast<float>(local.Observed.Identity.Spawn.Position[axis])) return false;
  actor = local; return true;
}

// The effective type-4 switch-set Init installs a fixed pose but then its
// unconditional 0x277930 store overwrites Landed with Initial (0x3F532C).
// This is an initialization continuation, not a valid settled Initial state.
template <typename Memory, typename Actor>
bool InitializationLandingPending(Memory &memory, std::uint32_t play, Actor &actor) {
  std::uint16_t variant = 0U; std::uint32_t init = 1U, update = 0U, draw = 0U, destroy = 0U;
  if (!EffectiveVariant(memory, play, actor, variant) || variant != 4U ||
      !memory.Read32(actor.Address + 0x134U, &init) || init != 0U ||
      !memory.Read32(actor.Address + 0x138U, &destroy) || destroy != kDestroy ||
      !memory.Read32(actor.Address + 0x13CU, &update) || update != kUpdate ||
      !memory.Read32(actor.Address + 0x140U, &draw) || draw != kHeavy.Draw ||
      !memory.Read32(actor.Address + kHeavy.ActionOffset, &actor.Action) || actor.Action != kInitialAction ||
      !Registration(memory, play, actor) || !ReadTransform(memory, actor)) return false;
  return actor.Observed.Value.Position == std::array<std::uint32_t, 3>{0x44D50000U, 0x44BC0000U, 0x44010000U} &&
         actor.Observed.Value.Rotation == std::array<std::int16_t, 3>{kFinalPitch, -16384, 0};
}

template <typename Memory, typename Actor>
bool DescribeState(Memory &memory, std::uint32_t play, Actor &actor, std::uint32_t pc) {
  if (pc != kBreakHook) return Observe(memory, play, actor);
  std::uint16_t variant = 0U;
  std::uint32_t update = 0U, destroy = 0U, init = 1U;
  if (!EffectiveVariant(memory, play, actor, variant) || variant != 1U ||
      !memory.Read32(actor.Address + 0x134U, &init) || init != 0U ||
      !memory.Read32(actor.Address + 0x138U, &destroy) || destroy != kDestroy ||
      !memory.Read32(actor.Address + 0x13CU, &update) || update != kUpdate ||
      !memory.Read32(actor.Address + kHeavy.ActionOffset, &actor.Action) || actor.Action != kFly ||
      !Registration(memory, play, actor) || !ReadTransform(memory, actor)) return false;
  actor.Observed.Lifecycle = kRemoved;
  return ValidState(actor.Observed);
}

// No contacts, carried parent, pushing, riders or stale collision ownership.
// Reads the receiver's native lists: no pointers/handles are part of State.
template <typename Memory, typename Actor>
bool ContactSafe(Memory &memory, std::uint32_t play, Actor &actor) {
  std::uint32_t parent = 1U, child = 1U, magnitude = 1U, player = 0U, pushing = 0U;
  std::uint8_t interaction = 1U;
  if (!memory.Read32(actor.Address + 0x124U, &parent) || parent != 0U ||
      !memory.Read32(actor.Address + 0x128U, &child) || child != 0U ||
      !memory.Read32(actor.Address + 0x1A8U, &magnitude) || std::bit_cast<float>(magnitude) != 0.0F ||
      !memory.Read8(actor.Address + 0x1B8U, &interaction) || interaction != 0U ||
      !memory.Read32(play + 0x20ACU, &player) || player == 0U || player > UINT32_MAX - 0x1800U ||
      !memory.Read32(player + 0x1714U, &pushing) || (pushing & 0x10U) != 0U) return false;
  for (auto offset : std::array<std::uint32_t, 3>{0x16F8U, 0x172CU, 0x1740U}) {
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

template <typename Memory, typename Actor>
bool Safe(Memory &memory, std::uint32_t play, Actor &actor, bool removing = false) {
  return Observe(memory, play, actor) &&
      (actor.Observed.Lifecycle == kRemoved ? removing && Registration(memory, play, actor) : Idle(actor.Action)) &&
      ContactSafe(memory, play, actor);
}

// Native callback ABI:
// - kLand: r0=actor,r1=play, completion branch only (pitch already 0x8AD0).
// - kMatrixBuilder: logical (actor,play), SPECIALIZED parent ABI builds +0x148
//   with receiver scale, world position + shape y-offset, shape rotations;
//   actual 0x358188 uses s0..s5, r0=matrix,r1..r3=rotations (not two integers).
// - kModelMatrix: ordinary r0=LOCAL model(+0x1D4),r1=matrix(+0x148).
// - kActorDelete: logical (actor,play), SPECIALIZED r0=play+0x208C,r1=actor,
//   r2=play. Runs native destroy/unregister, frees/unlinks once; suppress hooks
//   during Apply and discard binding afterwards. Never read the freed actor.
// - kDynaRebuild: ordinary r0=play,r1=play+0xAE8; must execute synchronously.
// Native/Memory failure AFTER mutation is fatal, not a resumable bool failure.
// Parent must stop the guest on the exception: no partial collision can resume.
template <typename Memory, typename Actor, typename State, typename Native>
bool Apply(Memory &memory, std::uint32_t play, Actor &actor, const State &state, Native &&native) {
  if (!ValidState(state) || actor.Observed.Identity != state.Identity ||
      actor.Observed.Generation != state.Generation) return false;
  Actor local = actor;
  const bool initializing = state.Lifecycle == kLanded && InitializationLandingPending(memory, play, local);
  if (initializing ? !ContactSafe(memory, play, local) : !Safe(memory, play, local, state.Lifecycle == kRemoved)) return false;
  if (state.Lifecycle == kInitial) {
    // Native has no reset transition out of Landed/Removed. A new native Init
    // and Generation, not a same-life packet, is required to restore Initial.
    if (local.Observed.Lifecycle != kInitial || local.Observed.Value != state.Value) return false;
    actor.Observed = state;
    return true;
  }
  std::uint16_t variant = 0U;
  if (!EffectiveVariant(memory, play, local, variant)) return false;
  const auto context = play + 0xAE8U, record = context + local.Collision * 0x6CU;
  std::uint32_t model = 0U;
  if (!memory.Read32(record + 8U, &model)) return false;
  const auto fatal = [] { throw std::runtime_error("heavy settled native repair failed; guest must not resume with partial collision"); };
  if (state.Lifecycle == kRemoved) {
    if (variant != 1U) return false;
    // Do not rerun Fly: its camera, debris spawns and switch side effects are
    // a local gameplay event, not a transportable lifecycle. Delete owns all
    // native resources and leaves progression to the independent flag path.
    if (!native(kActorDelete, local.Address, play) || !native(kDynaRebuild, play, context)) fatal();
    std::uint32_t owner = 1U, collisionModel = 1U;
    std::uint16_t flags = 1U;
    std::uint8_t dirty = 1U;
    if (!memory.Read32(record + 4U, &owner) || owner != 0U ||
        !memory.Read32(record + 8U, &collisionModel) || collisionModel != 0U ||
        !memory.Read16(context + 0x151CU + local.Collision * 2U, &flags) || (flags & 7U) != 0U ||
        !memory.Read8(context, &dirty) || (dirty & 1U) != 0U) fatal();
    actor.Address = 0U; actor.Action = 0U; actor.Collision = UINT32_MAX; actor.Observed = state;
    return true;
  }
  if (variant == 1U || (variant == 4U &&
      (state.Value.Position != std::array<std::uint32_t, 3>{0x44D50000U, 0x44BC0000U, 0x44010000U} ||
       state.Value.Rotation != std::array<std::int16_t, 3>{kFinalPitch, -16384, 0}))) return false;
  std::uint16_t scene = 0U;
  std::uint8_t room = 0U, quest = 0U;
  if (!memory.Read16(play + 0x104U, &scene) || !memory.Read8(local.Address + 3U, &room) ||
      !memory.Read8(0x00587966U, &quest) ||
      (scene == 13U && room == 14U && quest == 0U && state.Value.Position[1] != 0x43020000U)) return false;
  std::uint32_t handle = 0U, shapeOffset = 1U;
  if (!memory.Read32(local.Address + 0x1D4U, &handle) || handle == 0U || handle > UINT32_MAX - 0xADU ||
      !memory.Read32(local.Address + 0xC4U, &shapeOffset) || std::bit_cast<float>(shapeOffset) != 0.0F ||
      !memory.IsWritable(handle + 0x7CU, 48U) || !memory.IsWritable(handle + 0xACU, 1U) ||
      !memory.IsWritable(local.Address + 0x148U, 48U) ||
      !memory.IsWritable(record + 0x18U, 0x20U)) return false;
  for (auto offset : std::array<std::uint32_t, 17>{0x28U,0x2CU,0x30U,0x08U,0x0CU,0x10U,
       0x60U,0x64U,0x68U,0x6CU,0x70U,0x108U,0x10CU,0x110U,0x1CCU,0x04U,0xC4U})
    if (!memory.IsWritable(local.Address + offset, 4U)) return false;
  if (!memory.IsWritable(local.Address + 0x34U, 6U) || !memory.IsWritable(local.Address + 0xBCU, 6U)) return false;
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t scale = 0U;
    if (!memory.Read32(local.Address + 0x54U + axis * 4U, &scale) ||
        !std::isfinite(std::bit_cast<float>(scale)) || std::bit_cast<float>(scale) <= 0.0F) return false;
  }
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    const auto worldRotation = axis == 1U ? state.Value.Rotation[axis] : state.Identity.Spawn.Rotation[axis];
    if (!memory.Write32(local.Address + 0x28U + axis * 4U, state.Value.Position[axis]) ||
        !memory.Write32(local.Address + 0x108U + axis * 4U, state.Value.Position[axis]) ||
        !memory.Write16(local.Address + 0xBCU + axis * 2U, static_cast<std::uint16_t>(state.Value.Rotation[axis])) ||
        !memory.Write16(local.Address + 0x34U + axis * 2U, static_cast<std::uint16_t>(worldRotation))) fatal();
  }
  for (auto offset : std::array<std::uint32_t, 5>{0x60U,0x64U,0x68U,0x6CU,0x70U})
    if (!memory.Write32(local.Address + offset, 0U)) fatal();
  // Let the actual native completion branch clear carry/interact flags and
  // apply its scene/room correction; it never calls the switch setter.
  if (!native(kLand, local.Address, play) || !native(kMatrixBuilder, local.Address, play)) fatal();
  // Draw derives its +8 pivot by transforming the local model point (0,400,0).
  // Copying remote home would change identity and copying world into home
  // would produce a different throw pivot on the next native Draw.
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t column = 0U, translation = 0U;
    if (!memory.Read32(local.Address + 0x148U + axis * 16U + 4U, &column) ||
        !memory.Read32(local.Address + 0x148U + axis * 16U + 12U, &translation) ||
        translation != state.Value.Position[axis]) fatal();
    const float pivot = std::bit_cast<float>(translation) + std::bit_cast<float>(column) * 400.0F;
    if (!std::isfinite(pivot) || !memory.Write32(local.Address + 8U + axis * 4U, std::bit_cast<std::uint32_t>(pivot))) fatal();
  }
  if (!native(kModelMatrix, handle, local.Address + 0x148U) || !memory.Write8(handle + 0xACU, 1U)) fatal();
  // 0x3721E0 copies twelve words to model+0x7C..0xA8; verify the actual
  // render consumer, not only a successful callback and unchanged handle.
  for (std::uint32_t index = 0U; index < 12U; ++index) {
    std::uint32_t matrix = 0U, cached = 0U;
    if (!memory.Read32(local.Address + 0x148U + index * 4U, &matrix) ||
        !memory.Read32(handle + 0x7CU + index * 4U, &cached) || matrix != cached) fatal();
  }
  if (!native(kDynaRebuild, play, context)) fatal();
  std::uint32_t afterModel = 0U, afterHandle = 0U, flags = 0U;
  std::uint8_t dirty = 1U;
  if (!Observe(memory, play, local) || local.Observed.Lifecycle != kLanded || local.Observed.Value != state.Value ||
      !memory.Read32(record + 8U, &afterModel) || afterModel != model ||
      !memory.Read32(local.Address + 0x1D4U, &afterHandle) || afterHandle != handle ||
      !memory.Read32(local.Address + 4U, &flags) || (flags & 0x30U) != 0U ||
      !memory.Read8(context, &dirty) || (dirty & 1U) != 0U) fatal();
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t position = 0U, scale = 0U, actorScale = 0U;
    std::uint16_t rotation = 0U;
    if (!memory.Read32(record + 0x4CU + axis * 4U, &position) || position != state.Value.Position[axis] ||
        !memory.Read16(record + 0x44U + axis * 2U, &rotation) || rotation != static_cast<std::uint16_t>(state.Value.Rotation[axis]) ||
        !memory.Read32(record + 0x38U + axis * 4U, &scale) ||
        !memory.Read32(local.Address + 0x54U + axis * 4U, &actorScale) || scale != actorScale ||
        !memory.Write32(record + 0x2CU + axis * 4U, position) ||
        !memory.Write16(record + 0x24U + axis * 2U, rotation) ||
        !memory.Write32(record + 0x18U + axis * 4U, scale)) fatal();
  }
  actor.Action = local.Action; actor.Collision = local.Collision; actor.Observed = state;
  return true;
}

template <typename Memory, typename Actor, typename Native>
bool CompleteInitializationLanding(Memory &memory, std::uint32_t play, Actor &actor, Native &&native) {
  Actor local = actor;
  if (!InitializationLandingPending(memory, play, local)) return false;
  auto state = local.Observed;
  state.Lifecycle = kLanded;
  // Apply executes the actual kLand completion, then rebuilds receiver-owned
  // model/collision. No action pointer is fabricated and ValidState stays strict.
  return Apply(memory, play, actor, state, native);
}

} // namespace Oot3dNativeGame::LanSettledHeavyBlocks
