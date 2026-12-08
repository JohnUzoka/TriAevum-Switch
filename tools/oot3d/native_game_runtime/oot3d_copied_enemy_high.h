#pragma once

// EUR native profiles, accepted instruction sites and finite native death recipes.
// Only immutable native evidence and local invocation receipts live here.
#include <array>
#include <cstddef>
#include <cstdint>
#include "recomp/a32_runtime.h"

namespace Oot3dNativeGame::CopiedEnemyHits::HighNative {
using Address = std::uint32_t;
inline constexpr Address kOverlayTable = 0x50CD84U;
inline constexpr std::uint16_t kNoHealthField = 0xFFFFU;
enum class Kind : std::uint8_t { Common, Aggregate, BinaryDefeat, BinaryPop, Projectile, Controller };
struct Family {
  std::uint16_t SpawnId;
  Address Profile, Init, Destroy, SpawnUpdate, ActiveUpdate;
  std::uint16_t ActionOffset, HealthOffset;
  Kind Class;
  Address GatePc, DeathContinuation;
};
inline constexpr Family kFamilies[] = {
  {0x4BU, 0x52C348U, 0x165BA4U, 0x165FE8U, 0x1B6D80U, 0x1B6D80U, 0x8F0U, 0xB7U, Kind::Common, 0x0U, 0x0U},
  {0xECU, 0x52D208U, 0x166F0CU, 0x167184U, 0x1B8288U, 0x1B8288U, 0x1A4U, 0xB7U, Kind::Common, 0x1B8448U, 0x1B8540U},
  {0xEU, 0x52DACCU, 0x1DC8B0U, 0x1DCABCU, 0x2123A4U, 0x2123A4U, 0x8ACU, 0xB7U, Kind::Common, 0x2123F0U, 0x21242CU},
  {0x1DU, 0x52DC64U, 0x1F7D84U, 0x1F80E4U, 0x167644U, 0x167644U, 0x644U, 0xB7U, Kind::Common, 0x167674U, 0x167854U},
  {0x175U, 0x52DDF0U, 0x22DFECU, 0x22E1E4U, 0x26CA40U, 0x26CA40U, 0x8F4U, 0xB7U, Kind::Common, 0x0U, 0x0U},
  {0x91U, 0x52E0A0U, 0x26D128U, 0x26D5A4U, 0x2942E0U, 0x2942E0U, 0x9DCU, 0xB7U, Kind::Common, 0x0U, 0x0U},
  {0xDU, 0x52E1A0U, 0x18DF00U, 0x18E20CU, 0x24D368U, 0x1DD974U, 0x918U, 0xB7U, Kind::Common, 0x0U, 0x0U},
  {0x90U, 0x52E210U, 0x167C94U, 0x167FA0U, 0x10109CU, 0x10109CU, 0x950U, 0xB7U, Kind::Common, 0x101150U, 0x1011ECU},
  {0x1CU, 0x52E304U, 0x1DDF04U, 0x1DE0D8U, 0x14C184U, 0x14C184U, 0x4A0U, 0xB7U, Kind::Common, 0x0U, 0x0U},
  {0xDDU, 0x52E3F8U, 0x168158U, 0x1684C4U, 0x1B8D90U, 0x1B8D90U, 0x1A4U, 0xB7U, Kind::Common, 0x0U, 0x0U},
  {0xC5U, 0x52E9E8U, 0x1688F0U, 0x168A24U, 0x1B994CU, 0x1B994CU, 0x228U, 0xB7U, Kind::Common, 0x1B9A28U, 0x1B9F10U},
  {0x195U, 0x52EADCU, 0x22ED2CU, 0x22EF40U, 0x26DD2CU, 0x26DD2CU, 0x1A4U, kNoHealthField, Kind::BinaryDefeat, 0x26DD50U, 0x26DD84U},
  {0x1B0U, 0x52EC84U, 0x18EA0CU, 0x18EBC8U, 0x1DE320U, 0x1DE320U, 0xDF4U, 0xB7U, Kind::Common, 0x1DE35CU, 0x1DE374U},
  {0x115U, 0x52EE0CU, 0x18EC30U, 0x18F06CU, 0x1DE890U, 0x1DE890U, 0x9ACU, 0xB7U, Kind::Common, 0x0U, 0x0U},
  {0x116U, 0x52EE2CU, 0x24DF28U, 0x24DFBCU, 0x283DB0U, 0x283DB0U, 0x0U, kNoHealthField, Kind::Projectile, 0x0U, 0x0U},
  {0x37U, 0x52EF68U, 0x168C8CU, 0x169154U, 0x1BA22CU, 0x1BA22CU, 0x6A0U, 0xB7U, Kind::Common, 0x1BA288U, 0x1BA668U},
  {0x2U, 0x52F750U, 0x1BB6DCU, 0x1BBA28U, 0x12E2D0U, 0x12E2D0U, 0x1C50U, 0xB7U, Kind::Common, 0x12E314U, 0x12E464U},
  {0x1BU, 0x52F7D4U, 0x1BBC0CU, 0x1BBE24U, 0x12EE3CU, 0x12EE3CU, 0x63CU, 0xB7U, Kind::Common, 0x12EE84U, 0x12EF80U},
  {0x35U, 0x52FA58U, 0x169FE8U, 0x16A3C0U, 0x1016BCU, 0x1016BCU, 0x1ACU, 0xB7U, Kind::Aggregate, 0x10172CU, 0x1017B4U},
  {0x63U, 0x52FC28U, 0x1BC498U, 0x1BC6CCU, 0x1F8848U, 0x1F8848U, 0x6A0U, 0xB7U, Kind::Common, 0x0U, 0x0U},
  {0x8AU, 0x52FF3CU, 0x16C0C8U, 0x368564U, 0x102954U, 0x102954U, 0x498U, 0xB7U, Kind::Common, 0x102970U, 0x1029BCU},
  {0x11U, 0x53007CU, 0x21318CU, 0x213368U, 0x24F268U, 0x24F268U, 0x7DCU, 0xB7U, Kind::Common, 0x0U, 0x0U},
  {0x18CU, 0x53012CU, 0x1F8FD8U, 0x1F90A4U, 0x22FF04U, 0x22FF04U, 0x228U, 0xB7U, Kind::Common, 0x22FF3CU, 0x230028U},
  {0x1AFU, 0x530328U, 0x16A5C8U, 0x16A8BCU, 0x1BC898U, 0x1BC898U, 0xCC0U, 0xB7U, Kind::Common, 0x1BC8BCU, 0x1BCA40U},
  {0x6BU, 0x530638U, 0x230300U, 0x2303E0U, 0x26E628U, 0x26E628U, 0x1A4U, kNoHealthField, Kind::BinaryPop, 0x26E648U, 0x26E6F4U},
  {0x25U, 0x5308A4U, 0x16A95CU, 0x16ADD8U, 0x101C48U, 0x101C48U, 0xA54U, 0xB7U, Kind::Common, 0x101C80U, 0x101DA0U},
  {0x187U, 0x535674U, 0x270338U, 0x270380U, 0x2974A4U, 0x2974A4U, 0x1A4U, kNoHealthField, Kind::Controller, 0x0U, 0x0U},
};
inline constexpr const Family *Find(std::uint16_t spawnId) noexcept {
  for (const auto &family : kFamilies) if (family.SpawnId == spawnId) return &family;
  return nullptr;
}
struct Memory {
  void *Context = nullptr;
  bool (*Read)(void *, Address, std::uint8_t *, std::size_t) = nullptr;
  bool (*Write)(void *, Address, const std::uint8_t *, std::size_t) = nullptr;
};
inline bool Read(const Memory &m, Address p, std::uint32_t &value, std::size_t width = 4U) {
  std::uint8_t bytes[4]{};
  if (width == 0U || width > 4U || m.Read == nullptr || !m.Read(m.Context, p, bytes, width)) return false;
  value = 0U;
  for (std::size_t i = 0U; i < width; ++i) value |= std::uint32_t(bytes[i]) << (i * 8U);
  return true;
}
inline bool Write(const Memory &m, Address p, std::uint32_t value, std::size_t width = 4U) {
  std::uint8_t bytes[4]{};
  if (width == 0U || width > 4U || m.Write == nullptr) return false;
  for (std::size_t i = 0U; i < width; ++i) bytes[i] = static_cast<std::uint8_t>(value >> (i * 8U));
  return m.Write(m.Context, p, bytes, width);
}
inline bool Mask(const Memory &m, Address p, std::uint32_t clear, std::uint32_t set = 0U,
                 std::size_t width = 4U) {
  std::uint32_t value;
  return Read(m, p, value, width) && Write(m, p, (value & ~clear) | set, width);
}
inline bool Match(const Memory &m, const Family &f, Address actor, bool requireUpdate = true) {
  std::uint32_t overlay, profile, update;
  if (actor == 0U || !Read(m, actor + 0x144U, overlay) ||
      overlay != kOverlayTable + std::uint32_t(f.SpawnId) * 32U ||
      !Read(m, overlay + 0x14U, profile) || profile != f.Profile) return false;
  return !requireUpdate || (Read(m, actor + 0x13CU, update) && update == f.ActiveUpdate);
}
inline bool Damageable(const Memory &m, const Family &f, Address actor) {
  std::uint32_t role;
  if (!Match(m, f, actor) || f.Class == Kind::Projectile || f.Class == Kind::Controller) return false;
  if (f.SpawnId == 0xEU) return Read(m, actor + 0x1CU, role, 2U) && role == 0U;
  if (f.SpawnId == 0x91U) return Read(m, actor + 0x9E1U, role, 1U) && role == 0U;
  return true;
}
inline bool BinaryActor(const Memory &m, const Family &f, Address actor) {
  if (f.Class == Kind::BinaryDefeat || f.Class == Kind::BinaryPop) return true;
  std::uint32_t params;
  return f.SpawnId == 0x1DU && Read(m, actor + 0x1CU, params, 2U) && static_cast<std::int16_t>(params) > 0;
}
inline bool AggregateOwner(const Memory &m, const Family &f, Address part, Address &owner) {
  owner = part;
  if (f.SpawnId != 0x35U) return true;
  std::uint32_t head, params, node;
  if (!Read(m, part + 0x530U, head) || !Match(m, f, head) ||
      !Read(m, head + 0x1CU, params, 2U) || static_cast<std::int16_t>(params) >= 0 ||
      !Read(m, head + 0x128U, node)) return false;
  for (unsigned count = 0U; node != 0U; ++count) {
    std::uint32_t root, next;
    if (count == 64U || !Match(m, f, node) || !Read(m, node + 0x530U, root) || root != head ||
        !Read(m, node + 0x128U, next) || next == node) return false;
    node = next;
  }
  owner = head;
  return true;
}
struct Frame {
  Address &Pc;
  std::array<std::uint32_t, 16> &R;
  std::array<std::uint32_t, 32> &S;
  std::uint32_t &Cpsr;
  explicit Frame(oot3d::recomp::a32::GuestState &state) noexcept
      : Pc(state.r[15]), R(state.r), S(state.vfp), Cpsr(state.cpsr) {}
};
enum class DamageKind : std::uint8_t { CommonApply, ForceZero, ForceZeroEq, DecrementOne, Binary };
struct DamageSite { std::uint16_t SpawnId; Address Pc; DamageKind Type; std::uint8_t ActorRegister; };
inline constexpr DamageSite kDamageSites[] = {
  {0x4BU, 0x1B6EC8U, DamageKind::CommonApply, 0U},
  {0x4BU, 0x1B6F40U, DamageKind::CommonApply, 0U},
  {0xECU, 0x1B8520U, DamageKind::CommonApply, 0U},
  {0x1DU, 0x167780U, DamageKind::CommonApply, 0U},
  {0x175U, 0x26CA84U, DamageKind::CommonApply, 0U},
  {0x91U, 0x2944D4U, DamageKind::CommonApply, 0U},
  {0xDU, 0x1DDA28U, DamageKind::CommonApply, 0U},
  {0x90U, 0x1011D0U, DamageKind::CommonApply, 0U},
  {0x90U, 0x101254U, DamageKind::CommonApply, 0U},
  {0x1CU, 0x14C350U, DamageKind::CommonApply, 0U},
  {0x1CU, 0x14C3DCU, DamageKind::CommonApply, 0U},
  {0xDDU, 0x14F168U, DamageKind::CommonApply, 0U},
  {0xDDU, 0x14F348U, DamageKind::CommonApply, 0U},
  {0xDDU, 0x14F3F4U, DamageKind::CommonApply, 0U},
  {0xDDU, 0x14F48CU, DamageKind::CommonApply, 0U},
  {0xC5U, 0x1B9D10U, DamageKind::CommonApply, 0U},
  {0xC5U, 0x1B9E9CU, DamageKind::CommonApply, 0U},
  {0x1B0U, 0x1DE42CU, DamageKind::CommonApply, 0U},
  {0x1B0U, 0x1DE534U, DamageKind::CommonApply, 0U},
  {0x115U, 0x1DEBB4U, DamageKind::CommonApply, 0U},
  {0x37U, 0x1BA45CU, DamageKind::CommonApply, 0U},
  {0x2U, 0x12E3CCU, DamageKind::CommonApply, 0U},
  {0x2U, 0x12E49CU, DamageKind::CommonApply, 0U},
  {0x2U, 0x12E5CCU, DamageKind::CommonApply, 0U},
  {0x1BU, 0x12EF10U, DamageKind::CommonApply, 0U},
  {0x1BU, 0x12EFC0U, DamageKind::CommonApply, 0U},
  {0x35U, 0x1017A0U, DamageKind::CommonApply, 0U},
  {0x63U, 0x1F890CU, DamageKind::CommonApply, 0U},
  {0x11U, 0x24F2C8U, DamageKind::CommonApply, 0U},
  {0x18CU, 0x230024U, DamageKind::CommonApply, 0U},
  {0x1AFU, 0x1BC9CCU, DamageKind::CommonApply, 0U},
  {0x1AFU, 0x1BCA3CU, DamageKind::CommonApply, 0U},
  {0x25U, 0x101D18U, DamageKind::CommonApply, 0U},
  {0x25U, 0x101DD0U, DamageKind::CommonApply, 0U},
  {0xEU, 0x21243CU, DamageKind::ForceZero, 4U},
  {0x1DU, 0x1676FCU, DamageKind::ForceZeroEq, 4U},
  {0x1DU, 0x3916FCU, DamageKind::ForceZero, 4U},
  {0x1B0U, 0x1DE378U, DamageKind::ForceZero, 4U},
  {0x8AU, 0x102998U, DamageKind::DecrementOne, 4U},
  {0x1DU, 0x3918CCU, DamageKind::Binary, 0U},
  {0x195U, 0x26DD84U, DamageKind::Binary, 4U},
  {0x6BU, 0x26E6F4U, DamageKind::Binary, 4U},
};
inline bool AcceptedAmount(const Memory &m, const DamageSite &site, const Frame &frame,
                           Address &actor, Address &owner, std::uint16_t &amount) {
  const Family *family = Find(site.SpawnId);
  const bool common = site.Type == DamageKind::CommonApply;
  if (family == nullptr || (common ? frame.Pc != 0x375EB8U || frame.R[14] != site.Pc + 4U : frame.Pc != site.Pc) ||
      (site.Type == DamageKind::ForceZeroEq && (frame.Cpsr & 0x40000000U) == 0U)) return false;
  actor = frame.R[site.ActorRegister];
  if (!Damageable(m, *family, actor) || !AggregateOwner(m, *family, actor, owner)) return false;
  const bool binary = BinaryActor(m, *family, actor);
  if (site.SpawnId == 0x1DU && site.Type == DamageKind::Binary && !binary) return false;
  std::uint32_t value = 1U;
  if (common && !Read(m, actor + 0xB8U, value, 1U)) return false;
  if ((site.Type == DamageKind::ForceZero || site.Type == DamageKind::ForceZeroEq) && !binary &&
      !Read(m, actor + 0xB7U, value, 1U)) return false;
  amount = static_cast<std::uint16_t>(value);
  return amount != 0U;
}

struct NativeCall {
  Address Entry = 0U;
  std::array<std::uint32_t, 4> R{}, S{}, Stack{};
  std::uint8_t SUsed = 0U, StackWords = 0U;
};
struct Invoker { void *Context = nullptr; bool (*Call)(void *, NativeCall &) = nullptr; };
inline bool Call(const Invoker &invoke, Address entry, Address r0, std::uint32_t r1 = 0U,
                 std::uint32_t r2 = 0U, std::uint32_t r3 = 0U,
                 std::uint32_t s0 = 0U, std::uint8_t sUsed = 0U,
                 std::uint32_t stack0 = 0U, std::uint8_t stackWords = 0U) {
  NativeCall call; call.Entry = entry; call.R = {r0, r1, r2, r3};
  call.S[0] = s0; call.SUsed = sUsed; call.Stack[0] = stack0; call.StackWords = stackWords;
  return invoke.Call != nullptr && invoke.Call(invoke.Context, call);
}
inline bool Animation(const Invoker &i, Address actor, std::uint16_t offset,
                      std::uint32_t anim, std::uint32_t morph) {
  return Call(i, 0x374A58U, actor + offset, anim, 0U, 0U, morph, 1U);
}
inline bool Filter(const Invoker &i, Address actor, std::uint32_t duration,
                   std::uint32_t intensity = 255U, std::uint32_t mode = 0U) {
  return Call(i, 0x375ED8U, actor, 0x400000U, intensity, mode, 0U, 0U, duration, 1U);
}
inline bool Sound(const Invoker &i, Address actor, std::uint32_t sound) {
  return Call(i, 0x375BCCU, actor, sound);
}
inline bool DeathSoundPresentation(const Invoker &i, Address actor, Address play) {
  return Call(i, 0x375B70U, play, actor);
}

struct DyingAction { std::uint16_t SpawnId; Address Action; };
inline constexpr DyingAction kDyingActions[] = {
  {0x4BU,0x3D4F38U}, {0x4BU,0x2501ACU}, {0xECU,0x114930U}, {0xECU,0x130DC0U},
  {0xEU,0x120ED4U}, {0xEU,0x3CA350U}, {0xEU,0x3D55DCU},
  {0x1DU,0x37F2A0U}, {0x1DU,0x2B2CC0U}, {0x1DU,0x2A4C90U}, {0x175U,0x121A70U}, {0x175U,0x3D8EB4U},
  {0x91U,0x121E10U}, {0x91U,0x3D970CU}, {0x91U,0x1E80D4U},
  {0xDU,0x120388U}, {0xDU,0x3D64A4U}, {0x90U,0x24D5DCU},
  {0x1CU,0x174660U}, {0x1CU,0x3D4CB0U}, {0xDDU,0x3C3E54U},
  {0x195U,0x176F18U}, {0x1B0U,0x3D6A44U}, {0x115U,0x3C429CU},
  {0x37U,0x3C2844U}, {0x37U,0x15F5D8U}, {0x37U,0x3C26A4U}, {0x2U,0x3928CCU},
  {0x2U,0x387FECU}, {0x2U,0x26E080U}, {0x1BU,0x392BD0U},
  {0x1BU,0x2954A8U}, {0x1BU,0x29559CU}, {0x35U,0x24DFE4U},
  {0x63U,0x120AD0U}, {0x63U,0x3D53A0U}, {0x8AU,0x2503E4U},
  {0x11U,0x121204U}, {0x11U,0x3E18F4U}, {0x11U,0x3DCB6CU},
  {0x18CU,0x13F804U}, {0x18CU,0x3D59B8U}, {0x1AFU,0x3D6230U},
  {0x6BU,0x107054U}, {0x25U,0x24F670U}
};
inline bool NativeDeathStarted(const Memory &m, const Family &f, Address actor) {
  std::uint32_t hp, action;
  if (f.Class == Kind::Aggregate) {
    std::uint32_t head, role;
    return Read(m, actor + 0x530U, head) && Match(m, f, head, false) &&
           Read(m, head + 0x1CU, role, 2U) && role == 12U &&
           Read(m, head + 0x1ACU, action) && action == 0x24DFE4U;
  }
  if (!Match(m, f, actor, false)) return false;
  if (f.SpawnId == 0x25U) {
    std::uint32_t phase = 0U;
    if (!Read(m, actor + 0xA48U, phase)) return false;
    if (phase >= 15U) return true;
  }
  if (f.HealthOffset != kNoHealthField && f.Class != Kind::Aggregate && !BinaryActor(m, f, actor) &&
      (!Read(m, actor + f.HealthOffset, hp, 1U) || hp != 0U)) return false;
  std::uint32_t update = 0U;
  if (!Read(m, actor + 0x13CU, update)) return false;
  if ((f.SpawnId == 0x175U && update == 0x387564U) ||
      (f.SpawnId == 0xDU && update == 0x282E88U)) return true;
  if (f.SpawnId == 0xC5U) {
    return Read(m, actor + 0x29CU, action, 2U) && action != 0U;
  }
  if (!Read(m, actor + f.ActionOffset, action)) return false;
  for (const auto &marker : kDyingActions)
    if (marker.SpawnId == f.SpawnId && marker.Action == action) return true;
  return false;
}
enum class EnterResult : std::uint8_t { Entered, AlreadyEntered, NeedNativeGate, NeedNativeCall, NotDamageable, MemoryFault, NativeCallFault };
inline EnterResult EnterDeathUsingCalls(const Memory &m, const Invoker &invoke,
                                       const Family &f, Address actor, Address play) {
  if (NativeDeathStarted(m, f, actor)) return EnterResult::AlreadyEntered;
  if (!Damageable(m, f, actor)) return EnterResult::NotDamageable;
  std::uint32_t params, yaw, toward, subtype, grab;
  if (!Read(m, actor + 0x1CU, params, 2U)) return EnterResult::MemoryFault;
  const bool larva = f.SpawnId == 0x1DU && static_cast<std::int16_t>(params) > 0;
  if (f.GatePc != 0U && !larva) return EnterResult::NeedNativeGate;
  if ((f.SpawnId == 0x4BU && (!Read(m, actor + 0xBEU, yaw, 2U) || !Read(m, actor + 0x92U, toward, 2U))) ||
      ((f.SpawnId == 0xDU || f.SpawnId == 0x91U) &&
       !Read(m, actor + (f.SpawnId == 0xDU ? 0x91FU : 0x9E0U), subtype, 1U)) ||
      (f.SpawnId == 0xDDU && !Read(m, actor + 0x3E8U, grab, 2U))) return EnterResult::MemoryFault;
  if (!larva && !Write(m, actor + 0xB7U, 0U, 1U)) return EnterResult::MemoryFault;
  bool ok = true;
  switch (f.SpawnId) {
  case 0x1DU:
    if (!Read(m, actor + 0x92U, toward, 2U)) return EnterResult::MemoryFault;
    if (!Animation(invoke, actor, 0x1A4U, 3U, 0xC0800000U)) return EnterResult::NativeCallFault;
    if (!Mask(m, actor + 0x765U, 0x80U, 0U, 1U) || !Write(m, actor + 0x63CU, 7U) ||
        !Write(m, actor + 0x6CU, 0xC1100000U) || !Write(m, actor + 0x36U, toward, 2U) ||
        !Write(m, actor + 0x644U, 0x2B2CC0U)) return EnterResult::MemoryFault;
    return EnterResult::Entered;
  case 0x4BU:
    ok = Filter(invoke, actor, 12U) && Animation(invoke, actor, 0x1E4U, params == 0U ? 22U : 11U, 0xC0800000U);
    if (!ok) return EnterResult::NativeCallFault;
    if (!Mask(m, actor + 4U, 1U) || !Write(m, actor + 0x8F6U, 45U, 2U) ||
        !Write(m, actor + 0x8ECU, params == 0U ? 1U : 0U)) return EnterResult::MemoryFault;
    if (params == 0U) {
      if (!Write(m, actor + 0x6CU, 0U) || !Write(m, actor + 0x978U, 0x42A00000U) ||
          !Write(m, actor + 0x974U, 0x42BE0000U)) return EnterResult::MemoryFault;
    } else {
      const auto facing = std::uint32_t(static_cast<std::int16_t>(toward - yaw)) + 0x4000U;
      if (!Write(m, actor + 0x6CU, facing <= 0x8000U ? 0xC1000000U : 0x41000000U) ||
          !Write(m, actor + 0x36U, yaw, 2U)) return EnterResult::MemoryFault;
    }
    if (!Sound(invoke, actor, 0x100032EU)) return EnterResult::NativeCallFault;
    return Write(m, actor + 0x8F0U, params == 0U ? 0x3D4F38U : 0x2501ACU) ? EnterResult::Entered : EnterResult::MemoryFault;
  case 0x175U:
  case 0xDU:
    if (!DeathSoundPresentation(invoke, actor, play) || !Sound(invoke, actor, 0x10002E6U)) return EnterResult::NativeCallFault;
    ok = f.SpawnId == 0xDU && subtype != 0U ? Call(invoke, 0x373D40U, actor + 0x1A4U, 1U) :
         Animation(invoke, actor, 0x1A4U, 4U, 0xC0C00000U);
    if (!ok || !Filter(invoke, actor, 16U)) return EnterResult::NativeCallFault;
    if (!Write(m, actor + 0x6CU, 0x40A00000U) ||
        !Mask(m, actor + (f.SpawnId == 0xDU ? 0x985U : 0x949U), 3U, 0U, 1U) ||
        !Write(m, actor + f.ActionOffset, f.SpawnId == 0xDU ? 0x120388U : 0x121A70U)) return EnterResult::MemoryFault;
    return EnterResult::Entered;
  case 0x91U:
    if (!DeathSoundPresentation(invoke, actor, play) || !Sound(invoke, actor, 0x10002F6U) ||
        !Animation(invoke, actor, 0x1A4U, 4U, 0xC0400000U) || !Filter(invoke, actor, 16U)) return EnterResult::NativeCallFault;
    if ((subtype != 0U && !Write(m, actor + 0x6CU, 0x41200000U)) ||
        !Mask(m, actor + 0x9E5U, 0xBU, 0U, 1U) || !Mask(m, actor + 0xA81U, 2U, 0U, 1U) ||
        !Write(m, actor + 0x9DCU, 0x121E10U)) return EnterResult::MemoryFault;
    return EnterResult::Entered;
  case 0x1CU:
    if (!Sound(invoke, actor, 0x10003F9U) || !DeathSoundPresentation(invoke, actor, play) ||
        !Call(invoke, 0x174660U, actor)) return EnterResult::NativeCallFault;
    return EnterResult::Entered;
  case 0xDDU: {
    if (grab != 0U && !Call(invoke, 0x355B40U, actor, play)) return EnterResult::NativeCallFault;
    constexpr std::uint16_t zeroWords[] = {0x3D8U,0x3D4U,0x298U,0x2C8U,0x2C0U,0x2D8U,0x308U,0x300U,
      0x318U,0x348U,0x340U,0x358U,0x388U,0x380U,0x398U,0x3C8U,0x3C0U};
    for (const auto offset : zeroWords) if (!Write(m, actor + offset, 0U)) return EnterResult::MemoryFault;
    if (!Write(m, actor + 0x3E6U, 0U, 1U) || !Write(m, actor + 0x3E1U, 1U, 1U) || !Write(m, actor + 0x258U, 0U, 2U) ||
        !Write(m, actor + 0x1A4U, 0x3C3E54U) || !Mask(m, actor + 4U, 1U)) return EnterResult::MemoryFault;
    return Sound(invoke, actor, 0x1000406U) ? EnterResult::Entered : EnterResult::NativeCallFault;
  }
  case 0x115U:
    if (!Sound(invoke, actor, 0x100046FU) || !Filter(invoke, actor, 8U) || !Call(invoke, 0x3686A8U, actor, 3U) ||
        !Call(invoke, 0x3729B8U, actor, 3U)) return EnterResult::NativeCallFault;
    return EnterResult::Entered;
  case 0x63U:
    if (!Sound(invoke, actor, 0x100030FU) || !DeathSoundPresentation(invoke, actor, play) ||
        !Call(invoke, 0x373D40U, actor + 0x1A4U, 2U) || !Filter(invoke, actor, 30U, 150U, 0x200000U)) return EnterResult::NativeCallFault;
    if (!Mask(m, actor + 4U, 1U) || !Write(m, actor + 0x1CU, 0U, 2U) ||
        !Write(m, actor + 0x8B8U, 10U, 1U) || !Mask(m, actor + 0x7C1U, 1U, 0U, 1U) ||
        !Write(m, actor + 0x6A0U, 0x120AD0U)) return EnterResult::MemoryFault;
    return EnterResult::Entered;
  case 0x11U:
    if (!DeathSoundPresentation(invoke, actor, play) || !Sound(invoke, actor, 0x1000306U) ||
        !Animation(invoke, actor, 0x1A4U, 0U, 0xC0400000U) || !Filter(invoke, actor, 20U)) return EnterResult::NativeCallFault;
    if (!Mask(m, actor + 4U, 1U) || !Mask(m, actor + 0x7F9U, 2U, 0U, 1U) ||
        !Write(m, actor + 0x6CU, 0x40A00000U) || !Write(m, actor + 0x64U, 0x41200000U) ||
        !Write(m, actor + 0x7DCU, 0x121204U)) return EnterResult::MemoryFault;
    return EnterResult::Entered;
  default: return EnterResult::NotDamageable;
  }
}

struct GateFrameAbi { std::uint16_t SpawnId, StackDepth; std::uint8_t ActorRegister, PlayRegister; };
inline constexpr GateFrameAbi kGateFrames[] = {
  {0xECU,64U,4U,9U}, {0xEU,72U,4U,6U}, {0x1DU,96U,4U,5U},
  {0x90U,48U,4U,5U}, {0xC5U,72U,4U,10U}, {0x195U,32U,4U,5U},
  {0x1B0U,80U,4U,7U}, {0x37U,176U,4U,11U}, {0x2U,96U,4U,7U},
  {0x1BU,72U,4U,6U}, {0x35U,96U,5U,8U}, {0x8AU,48U,4U,6U},
  {0x18CU,40U,4U,7U}, {0x1AFU,56U,4U,6U}, {0x6BU,32U,4U,5U},
  {0x25U,72U,4U,6U}
};
struct RemoteControl {
  Address Actor = 0U;
  std::uint16_t SpawnId = 0U;
  bool Armed = false;
};
inline EnterResult EnterAtGate(const Memory &m, const Family &f, Address actor, Address play,
                              Address nativeEntrySp, Frame &frame, RemoteControl &control) {
  if (control.Armed || frame.Pc != f.GatePc || f.GatePc == 0U) return EnterResult::NeedNativeGate;
  if (NativeDeathStarted(m, f, actor)) return EnterResult::AlreadyEntered;
  if (!Damageable(m, f, actor)) return EnterResult::NotDamageable;
  if (f.SpawnId == 0x1DU && BinaryActor(m, f, actor)) return EnterResult::NeedNativeCall;
  const GateFrameAbi *abi = nullptr;
  for (const auto &candidate : kGateFrames) if (candidate.SpawnId == f.SpawnId) { abi = &candidate; break; }
  if (abi == nullptr || nativeEntrySp == 0U || frame.R[13] + abi->StackDepth != nativeEntrySp ||
      frame.R[abi->ActorRegister] != actor || frame.R[abi->PlayRegister] != play) return EnterResult::MemoryFault;
  if (f.SpawnId == 0x35U) { Address head; if (!AggregateOwner(m, f, actor, head)) return EnterResult::MemoryFault; }
  if (f.SpawnId == 0x25U) {
    std::uint32_t group, partner;
    if (!Read(m, 0x53069AU, group, 2U)) return EnterResult::MemoryFault;
    if (group != 0xFFFFU && (!Read(m, actor + 0x12CU, partner) ||
        (partner == 0U && !Read(m, actor + 0x130U, partner)) || partner == actor ||
        !Match(m, f, partner))) return EnterResult::MemoryFault;
  }
  if (f.SpawnId == 0xECU) {
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      std::uint32_t value;
      if (!Read(m, actor + 0x28U + axis * 4U, value) ||
          !Write(m, frame.R[13] + 8U + axis * 4U, value)) return EnterResult::MemoryFault;
    }
    frame.R[5] = 0U; frame.R[8] = 0U;
  }
  if (f.HealthOffset != kNoHealthField && !Write(m, actor + f.HealthOffset, 0U, 1U)) return EnterResult::MemoryFault;
  switch (f.SpawnId) {
  case 0xC5U: frame.R[7] = 0U; break;
  case 0x37U: frame.R[6] = 0U; break;
  case 0x1BU: frame.R[0] = actor; break;
  case 0x35U: frame.R[0] = 38U; frame.R[10] = 1U; break;
  case 0x18CU: frame.R[0] = 0U; frame.R[5] = actor + 0x200U; frame.R[6] = actor + 0x800U; break;
  case 0x1AFU: frame.R[0] = 0U; break;
  case 0x25U: frame.R[7] = 1U; break;
  default: break;
  }
  control = {actor, f.SpawnId, true};
  frame.Pc = f.DeathContinuation;
  return EnterResult::Entered;
}
inline bool SkipRemoteApply(const Memory &m, RemoteControl &control, Frame &frame) {
  if (!control.Armed) return false;
  const Address pc = frame.Pc == 0x375EB8U ? frame.R[14] - 4U : frame.Pc;
  const bool skip = (control.SpawnId == 0x90U && pc == 0x101254U) ||
      (control.SpawnId == 0x2U && (pc == 0x12E49CU || pc == 0x12E5CCU)) ||
      (control.SpawnId == 0x1BU && pc == 0x12EFC0U) ||
      (control.SpawnId == 0x25U && pc == 0x101DD0U);
  std::uint32_t hp;
  if (!skip || frame.R[0] != control.Actor || !Read(m, control.Actor + 0xB7U, hp, 1U) || hp != 0U) return false;
  frame.R[0] = 0U;
  frame.Pc = pc + 4U;
  return true;
}
inline bool FinishNativeTransition(const Memory &m, RemoteControl &control) {
  const Family *family = Find(control.SpawnId);
  if (!control.Armed || family == nullptr || !NativeDeathStarted(m, *family, control.Actor)) return false;
  control.Armed = false; return true;
}

} // namespace Oot3dNativeGame::CopiedEnemyHits::HighNative
