#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace Oot3dNativeGame::LanSettledOtherBlocks {

// Canonical EUR ActorInit records, independently verified native bodies.
// Hookshot type 1 and Deku timed-platform type 2 have genuine finite native
// endpoints. Other variants/families below are verified classifications only.
enum class Behavior : std::uint8_t { FiniteRise, ContinuousIce, WaterPlatform, SongVisibility, PairedSongWarp, Sensor };
struct Descriptor {
  std::uint16_t Id;
  std::uint32_t Record, Init, Destroy, Update, Draw;
  Behavior NativeBehavior;
};
inline constexpr Descriptor kHs{0x012DU,0x00535114U,0x002315A8U,0x00231708U,0x00270298U,0x002701E4U,Behavior::FiniteRise};
inline constexpr Descriptor kSpotIce{0x00D1U,0x005138C4U,0x0037B49CU,0x0037B7F4U,0x0038B9ACU,0x0038B92CU,Behavior::ContinuousIce};
inline constexpr Descriptor kHasi{0x0050U,0x00514160U,0x00241944U,0x00241B2CU,0x0027B7FCU,0x0027B790U,Behavior::WaterPlatform};
inline constexpr Descriptor kTime{0x01D1U,0x005358E4U,0x002703ACU,0x0027057CU,0x0036D10CU,0x002974ACU,Behavior::SongVisibility};
inline constexpr Descriptor kWarp{0x01D6U,0x005359E8U,0x00287100U,0x00287224U,0x002A8E34U,0x002A8DE4U,Behavior::PairedSongWarp};
inline constexpr Descriptor kStop{0x0139U,0x00534E54U,0x0026F950U,0x0026F98CU,0x002970DCU,0U,Behavior::Sensor};
inline constexpr std::uint32_t kHsWait = 0x003C07A8U, kHsRise = 0x003F59B8U;
inline constexpr std::uint32_t kHasiWait = 0x001CB8A4U, kHasiMove = 0x001CB7F0U;
// Specialized logical (actor,play) continuation bridges; see Apply ABI below.
inline constexpr std::uint32_t kHasiStart = 0x001CB8C4U, kHasiFinish = 0x001CB818U;
inline constexpr std::uint32_t kHasiTopEffects = 0x0036D940U;
inline constexpr std::uint32_t kDynaRebuild = 0x00477E44U, kMatrixBuild = 0x00358188U, kModelMatrix = 0x003721E0U;
inline constexpr std::uint8_t kInitial = 0U, kRaised = 1U;
inline constexpr std::array<std::uint32_t,6> kHookPcs{kHs.Init,kHs.Destroy,kHs.Update,kHasi.Init,kHasi.Destroy,kHasi.Update};
inline auto HookPcs() noexcept { return std::span(kHookPcs); }
inline constexpr const Descriptor *Classifier(std::uint16_t id) noexcept {
  switch (id) {
  case kHs.Id: return &kHs;
  case kSpotIce.Id: return &kSpotIce;
  case kHasi.Id: return &kHasi;
  case kTime.Id: return &kTime;
  case kWarp.Id: return &kWarp;
  case kStop.Id: return &kStop;
  default: return nullptr;
  }
}
inline constexpr bool Supported(std::uint16_t id, std::uint16_t params) noexcept {
  return (id == kHs.Id && (params & 3U) == 1U) || (id == kHasi.Id && (params & 0xFFU) == 2U);
}
// Null action is a real native terminal idle ONLY for ObjHsblock. Never add
// null to the common action-only idle predicate or seed unobserved actors.
inline constexpr bool IdleFor(std::uint16_t id, std::uint32_t action) noexcept {
  return (id == kHs.Id && (action == kHsWait || action == 0U)) || (id == kHasi.Id && action == kHasiWait);
}
inline constexpr bool MovingFor(std::uint16_t id, std::uint32_t action) noexcept {
  return (id == kHs.Id && action == kHsRise) || (id == kHasi.Id && action == kHasiMove);
}
inline constexpr bool Idle(std::uint32_t action) noexcept { return action == kHsWait || action == kHasiWait; }
inline constexpr bool Moving(std::uint32_t action) noexcept { return action == kHsRise || action == kHasiMove; }
// Hasi's top wait shares its movement PC. Source hooks MUST attempt Observe
// before MovingFor; timer/position validation, not the PC alone, proves idle.

// Spot08's valid low-byte variants are 01/04/10/11/12/14/20/23/24;
// invalid variants become 10. Low nibble 0/1 uses 3BCD9C (perpetual bob),
// 2 uses 3B35C8 (+0x10B yaw every frame), 3 uses 3C0460 (paired orbit),
// 4 is static/null. Every moving action also runs 317218's random tilt and
// rider-dependent response. No native move/fall settlement exists.
// Hasi 0 is 177AAC's water-relative sinusoidal raft. Type 1 controls the
// scene water-box height (19FDAC -> 19FAF4 -> 19FC54 -> 19FAF4), not a
// collision block. Type 2 has a separate timed reversible platform lifecycle:
// 1CB8A4 starts a local 390-tick timer/camera/draw; 1CB7F0 rises home+120,
// waits at that height on the SAME action, then lowers and clears its switch.
// Timeblock never translates: +1D0 is visibility, and Update sets/clears
// its dyna slot's disabled bit 4. Song actions 3F74A0/1CF11C/1A2864 mutate
// native switch/visibility, not a physical settlement or actor removal.
// Warp2block's 184184 pairs complementary bit15 actors by params&0x3F;
// 185468 -> 1A36B0 swaps BOTH actors' world positions, yaw, shape yaw,
// home roll, scales, focus transform and low 15 parameter bits. Only the
// bit15 actor owns collision. It is an atomic song warp, not move/fall.
// Blockstop is only a sensor: 2970DC raycasts for actor FF, sets its native
// switch and kills itself. It registers no model/dynamic collision at all.
// Hs 0/2 are static. Type 1 starts at home.y-105 if its native switch is
// unset, waits at 3C07A8, rises at 3F59B8, then snaps home.y and sets action
// NULL, clearing actor flag 0x10. It never resets in the same incarnation.
// Bit5 creates child 11E (ice flame); its live collider freezes parent+118.
// Do not transport/melt that child: defer applying until native removes it.

template <typename State> bool ValidState(const State &state) noexcept {
  const auto &spawn = state.Identity.Spawn;
  if (!Supported(spawn.Id,spawn.Params) || state.Generation == 0U || state.Lifecycle > kRaised ||
      state.Value.Rotation != spawn.Rotation) return false;
  for (unsigned axis = 0U; axis < 3U; ++axis) {
    const float value = std::bit_cast<float>(state.Value.Position[axis]);
    const float expected = static_cast<float>(spawn.Position[axis]) +
        (axis != 1U ? 0.0F : spawn.Id == kHs.Id ?
          (state.Lifecycle == kInitial ? -105.0F : 0.0F) : (state.Lifecycle == kRaised ? 120.0F : 0.0F));
    if (!std::isfinite(value) || std::abs(value) > 32760.0F || value != expected) return false;
  }
  return true;
}
template <typename State> bool AllowsTransition(const State &canonical, const State &proposal) noexcept {
  return ValidState(canonical) && ValidState(proposal) && canonical.Identity == proposal.Identity &&
         canonical.Generation == proposal.Generation &&
         (canonical.Identity.Spawn.Id != kHs.Id || canonical.Lifecycle != kRaised || proposal.Lifecycle == kRaised);
}
template <typename Memory, typename Actor>
bool Registration(Memory &memory, std::uint32_t play, Actor &actor) {
  std::uint32_t owner = 0U, header = 0U;
  std::uint16_t flags = 0U;
  if (!memory.Read32(actor.Address+0x1A4U,&actor.Collision) || actor.Collision >= 50U) return false;
  const auto context = play+0xAE8U, record = context+actor.Collision*0x6CU;
  return memory.Read32(record+4U,&owner) && owner == actor.Address &&
         memory.Read32(record+8U,&header) && header != 0U &&
         memory.Read16(context+0x151CU+actor.Collision*2U,&flags) && (flags&7U) == 1U;
}
template <typename Memory, typename Actor>
bool Observe(Memory &memory, std::uint32_t play, Actor &actor) {
  const auto &spawn = actor.Observed.Identity.Spawn;
  const auto *family = Classifier(spawn.Id);
  std::uint16_t id = 0U, params = 0U, timer = 0U;
  std::uint8_t nativeSwitch = 0U;
  std::uint32_t init = 1U, destroy = 0U, update = 0U, draw = 0U;
  const auto expectedParams = spawn.Id == kHasi.Id ? 2U : spawn.Params;
  if (actor.Address == 0U || actor.Address > UINT32_MAX-0x1CCU || play == 0U || play > UINT32_MAX-0x4000U ||
      !Supported(spawn.Id,spawn.Params) || !family || !memory.Read16(actor.Address,&id) || id != spawn.Id ||
      !memory.Read16(actor.Address+0x1CU,&params) || params != expectedParams ||
      !memory.Read32(actor.Address+0x134U,&init) || init != 0U ||
      !memory.Read32(actor.Address+0x138U,&destroy) || destroy != family->Destroy ||
      !memory.Read32(actor.Address+0x13CU,&update) || update != family->Update ||
      !memory.Read32(actor.Address+0x140U,&draw) ||
      !memory.Read32(actor.Address+0x1BCU,&actor.Action) || !Registration(memory,play,actor)) return false;
  if (id == kHs.Id) {
    if (!IdleFor(id,actor.Action) || draw != family->Draw) return false;
  } else {
    if (!memory.Read8(actor.Address+0x1C8U,&nativeSwitch) || nativeSwitch != ((spawn.Params >> 8U)&0x3FU) ||
        !memory.Read16(actor.Address+0x1C4U,&timer)) return false;
    if (actor.Action == kHasiWait) {
      if (timer != 0U || draw != 0U) return false;
    } else if (actor.Action != kHasiMove || timer <= 1U || timer > 390U || draw != family->Draw) return false;
  }
  auto observed = actor.Observed;
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t home = 0U;
    std::uint16_t rotation = 0U, homeRotation = 0U;
    if (!memory.Read32(actor.Address+8U+axis*4U,&home) ||
        std::bit_cast<float>(home) != static_cast<float>(spawn.Position[axis]) ||
        !memory.Read16(actor.Address+0x14U+axis*2U,&homeRotation) ||
        static_cast<std::int16_t>(homeRotation) != spawn.Rotation[axis] ||
        !memory.Read32(actor.Address+0x28U+axis*4U,&observed.Value.Position[axis]) ||
        !memory.Read16(actor.Address+0xBCU+axis*2U,&rotation)) return false;
    observed.Value.Rotation[axis] = static_cast<std::int16_t>(rotation);
  }
  observed.Lifecycle = id == kHs.Id ? (actor.Action == 0U ? kRaised : kInitial) :
                                             (actor.Action == kHasiMove ? kRaised : kInitial);
  if (!ValidState(observed)) return false;
  actor.Observed = observed;
  return true;
}
template <typename Memory, typename Actor>
bool IsSettled(Memory &memory, std::uint32_t play, Actor &actor) { return Observe(memory,play,actor); }
template <typename Memory, typename Actor>
bool Safe(Memory &memory, std::uint32_t play, Actor &actor) {
  if (!Observe(memory,play,actor)) return false;
  std::uint32_t parent = 0U, child = 0U, push = 0U, player = 0U, flags = 0U;
  std::uint16_t frozen = 0U;
  std::uint8_t interaction = 0U;
  if (!memory.Read32(actor.Address+0x124U,&parent) || parent != 0U ||
      !memory.Read32(actor.Address+0x128U,&child) || child != 0U ||
      !memory.Read16(actor.Address+0x118U,&frozen) || frozen != 0U ||
      !memory.Read32(actor.Address+0x1A8U,&push) || std::bit_cast<float>(push) != 0.0F ||
      !memory.Read8(actor.Address+0x1B8U,&interaction) || interaction != 0U ||
      !memory.Read32(play+0x20ACU,&player) || player == 0U || player > UINT32_MAX-0x1800U ||
      !memory.Read32(player+0x1714U,&flags) || (flags&0x10U) != 0U) return false;
  for (auto offset : std::array<std::uint32_t,3>{0x16F8U,0x172CU,0x1740U}) {
    std::uint32_t reference = 0U;
    if (!memory.Read32(player+offset,&reference) || reference == actor.Address) return false;
  }
  for (std::uint32_t category = 0U; category < 12U; ++category) {
    std::uint32_t address = 0U;
    if (!memory.Read32(play+0x209CU+category*8U,&address)) return false;
    std::uint32_t walked = 0U;
    while (address != 0U && walked++ < 512U) {
      std::uint32_t next = 0U;
      std::uint8_t floor = 50U;
      if (address > UINT32_MAX-0x134U || !memory.Read32(address+0x130U,&next) ||
          !memory.Read8(address+0x81U,&floor) || (address != actor.Address && floor == actor.Collision)) return false;
      address = next;
    }
    if (address != 0U) return false;
  }
  return true;
}

// Shared caller supplies paused/cutscene-safe dispatch and global owner safety.
// kHasiStart(actor,play): PC 1CB8C4, r4=actor,r5=play, synthetic 16-byte
// frame [saved r3,r4,r5,returnPC]. Native writes timer390/draw/action and calls
// camera 371808(play,BE0,30,actor,0); no switch predicate/flag is fabricated.
// kHasiFinish(actor,play): PC 1CB818, r0=1,r4=actor,r5=actor+100,r6=play,
// r7=0100017B,s0=home.y,s1=3.0, synthetic 24-byte frame [saved r4..r8,returnPC].
// Native decrements register1 to local timer0, completes its home StepTo,
// clears its OWN switch, hides draw, and restores wait. This is a native
// lifecycle completion, not a packet carrying switch/timer/camera authority.
// TopEffects is ordinary (actor,localTimer), preserving native draw effects.
// MatrixBuild is the specialized actor/play bridge. Any failure after native
// camera/switch effects is fatal, even if geometry could otherwise be repaired.
template <typename Memory, typename Actor, typename State, typename Native>
bool Apply(Memory &memory, std::uint32_t play, Actor &actor, const State &state, Native &&native) {
  if (!ValidState(state) || actor.Observed.Identity != state.Identity ||
      actor.Observed.Generation != state.Generation || !Safe(memory,play,actor) ||
      !AllowsTransition(actor.Observed,state)) return false;
  const auto beforeObserved = actor.Observed;
  const auto record = play+0xAE8U+actor.Collision*0x6CU;
  const bool hasi = state.Identity.Spawn.Id == kHasi.Id;
  std::uint32_t header = 0U, handle = 0U;
  constexpr std::uint32_t handleOffset = 0x1C0U;
  if (!memory.Read32(record+8U,&header) || !memory.Read32(actor.Address+handleOffset,&handle) ||
      handle == 0U || handle > UINT32_MAX-0xADU ||
      !memory.IsWritable(handle+0x7CU,48U) || !memory.IsWritable(handle+0xACU,1U) ||
      !memory.IsWritable(actor.Address+0x148U,48U) || !memory.IsWritable(play+0xAE8U,1U)) return false;
  constexpr std::array<std::uint32_t,6> offsets{0x28U,0x2CU,0x30U,0x108U,0x10CU,0x110U};
  constexpr std::array<std::uint32_t,6> nativeOffsets{0x1BCU,4U,0x140U,0x1C4U,0x24U,0x64U};
  const auto &p = state.Value.Position;
  const std::array<std::uint32_t,6> desired{p[0],p[1],p[2],p[0],p[1],p[2]};
  std::array<std::uint32_t,6> before{}, beforeNative{};
  for (std::size_t i = 0U; i < offsets.size(); ++i)
    if (!memory.Read32(actor.Address+offsets[i],&before[i]) || !memory.IsWritable(actor.Address+offsets[i],4U) ||
        !memory.Read32(actor.Address+nativeOffsets[i],&beforeNative[i]) || !memory.IsWritable(actor.Address+nativeOffsets[i],4U)) return false;
  constexpr std::array<std::uint32_t,12> transforms{0x18U,0x1CU,0x20U,0x2CU,0x30U,0x34U,0x38U,0x3CU,0x40U,0x4CU,0x50U,0x54U};
  constexpr std::array<std::uint32_t,6> rotations{0x24U,0x26U,0x28U,0x44U,0x46U,0x48U};
  std::array<std::uint32_t,12> oldTransforms{};
  std::array<std::uint16_t,6> oldRotations{};
  for (std::size_t i = 0U; i < transforms.size(); ++i)
    if (!memory.Read32(record+transforms[i],&oldTransforms[i]) || !memory.IsWritable(record+transforms[i],4U)) return false;
  for (std::size_t i = 0U; i < rotations.size(); ++i)
    if (!memory.Read16(record+rotations[i],&oldRotations[i]) || !memory.IsWritable(record+rotations[i],2U)) return false;
  bool irreversible = false;
  const auto geometry = [&] {
    std::uint8_t dirty = 0U;
    if (!memory.Read8(play+0xAE8U,&dirty) || !memory.Write8(play+0xAE8U,dirty|1U) ||
        !native(kDynaRebuild,play,play+0xAE8U) || !memory.Read8(play+0xAE8U,&dirty) || (dirty&1U) != 0U ||
        !native(kMatrixBuild,actor.Address,play) || !native(kModelMatrix,handle,actor.Address+0x148U) ||
        !memory.Write8(handle+0xACU,1U)) return false;
    for (std::uint32_t word = 0U; word < 12U; ++word) {
      std::uint32_t matrix = 0U, model = 0U;
      if (!memory.Read32(actor.Address+0x148U+word*4U,&matrix) ||
          !memory.Read32(handle+0x7CU+word*4U,&model) || matrix != model) return false;
    }
    std::uint32_t currentHeader = 0U, currentHandle = 0U;
    if (!Registration(memory,play,actor) || !memory.Read32(record+8U,&currentHeader) || currentHeader != header ||
        !memory.Read32(actor.Address+handleOffset,&currentHandle) || currentHandle != handle) return false;
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      std::uint32_t world = 0U, offset = 0U, scaleY = 0U, position = 0U, matrix = 0U, scale = 0U, localScale = 0U;
      std::uint16_t rotation = 0U, localRotation = 0U;
      if (!memory.Read32(actor.Address+0x28U+axis*4U,&world) || !memory.Read32(actor.Address+0xC4U,&offset) ||
          !memory.Read32(actor.Address+0x58U,&scaleY) || !memory.Read32(record+0x4CU+axis*4U,&position) ||
          !memory.Read32(actor.Address+0x154U+axis*16U,&matrix) || !memory.Read32(record+0x38U+axis*4U,&scale) ||
          !memory.Read32(actor.Address+0x54U+axis*4U,&localScale) || scale != localScale ||
          !memory.Read16(record+0x44U+axis*2U,&rotation) || !memory.Read16(actor.Address+0xBCU+axis*2U,&localRotation) ||
          rotation != localRotation) return false;
      const float expected = std::bit_cast<float>(world) + (axis == 1U ? std::bit_cast<float>(offset)*std::bit_cast<float>(scaleY) : 0.0F);
      if (!std::isfinite(expected) || std::bit_cast<float>(position) != expected || std::bit_cast<float>(matrix) != expected) return false;
    }
    return true;
  };
  const auto rollback = [&] {
    if (irreversible) throw std::runtime_error("settled platform partial native lifecycle; guest must not resume");
    bool repaired = true;
    for (std::size_t i = 0U; i < offsets.size(); ++i) repaired = memory.Write32(actor.Address+offsets[i],before[i]) && repaired;
    for (std::size_t i = 0U; i < transforms.size(); ++i) repaired = memory.Write32(record+transforms[i],oldTransforms[i]) && repaired;
    for (std::size_t i = 0U; i < rotations.size(); ++i) repaired = memory.Write16(record+rotations[i],oldRotations[i]) && repaired;
    for (std::size_t i = 0U; i < nativeOffsets.size(); ++i) repaired = memory.Write32(actor.Address+nativeOffsets[i],beforeNative[i]) && repaired;
    if (!repaired || !geometry()) throw std::runtime_error("settled other block repair failed; guest must not resume with partial collision");
    actor.Observed = beforeObserved;
    actor.Action = beforeNative[0];
  };
  if (hasi && state.Lifecycle == kRaised && beforeObserved.Lifecycle == kInitial) {
    irreversible = true;
    if (!native(kHasiStart,actor.Address,play)) { rollback(); return false; }
  }
  for (std::size_t i = 0U; i < offsets.size(); ++i)
    if (!memory.Write32(actor.Address+offsets[i],desired[i])) { rollback(); return false; }
  if (hasi) {
    if (state.Lifecycle == kInitial && beforeObserved.Lifecycle == kRaised) {
      irreversible = true;
      if (!native(kHasiFinish,actor.Address,play)) { rollback(); return false; }
    } else if (state.Lifecycle == kRaised) {
      std::uint16_t timer = 0U;
      if (!memory.Read16(actor.Address+0x1C4U,&timer) || timer <= 1U || timer > 390U ||
          !native(kHasiTopEffects,actor.Address,timer)) { rollback(); return false; }
    }
  } else if (state.Lifecycle == kRaised && beforeObserved.Lifecycle == kInitial &&
             !native(kHsRise,actor.Address,play)) { rollback(); return false; }
  if (!geometry()) { rollback(); return false; }
  std::uint32_t afterHeader = 0U, afterHandle = 0U;
  if (!Observe(memory,play,actor) || actor.Observed.Value != state.Value || actor.Observed.Lifecycle != state.Lifecycle ||
      !memory.Read32(record+8U,&afterHeader) || afterHeader != header ||
      !memory.Read32(actor.Address+handleOffset,&afterHandle) || afterHandle != handle) { rollback(); return false; }
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t position = 0U, scale = 0U;
    std::uint16_t rotation = 0U;
    if (!memory.Read32(record+0x4CU+axis*4U,&position) || !memory.Read32(record+0x38U+axis*4U,&scale) ||
        !memory.Read16(record+0x44U+axis*2U,&rotation) || !memory.Write32(record+0x2CU+axis*4U,position) ||
        !memory.Write32(record+0x18U+axis*4U,scale) || !memory.Write16(record+0x24U+axis*2U,rotation)) { rollback(); return false; }
  }
  actor.Observed = state;
  return true;
}

} // namespace Oot3dNativeGame::LanSettledOtherBlocks
