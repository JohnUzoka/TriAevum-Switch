#pragma once

// EUR native profiles, accepted instruction sites and finite native death recipes.
// Only immutable native evidence and local invocation receipts live here.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Oot3dNativeGame::CopiedEnemyHits::LowNative {

enum class Kind : std::uint8_t {
  ByteHealth, OneHit, PackedOwner, PackedPart, OrderedEncounter,
  NonlethalHazard, AttackEffect, PresentationChild, EncounterSpawner
};
struct Family {
  std::uint16_t SpawnId, ProfileId;
  std::uint32_t Profile, Size, Init, Destroy, Update, Draw;
  Kind Type;
};
inline constexpr std::array<Family, 32> kFamilies{{
  {84U, 84U, 0x5203C4U, 1448U, 0x162098U, 0x350860U, 0x1ACEA8U, 0x1ACD4CU, Kind::ByteHealth},
  {224U, 224U, 0x5205E8U, 1800U, 0x20DF34U, 0x20E04CU, 0x246E58U, 0x246E00U, Kind::OneHit},
  {225U, 225U, 0x520660U, 604U, 0x290ED8U, 0x290FF8U, 0x2B072CU, 0x2B053CU, Kind::AttackEffect},
  {324U, 324U, 0x520988U, 1640U, 0x26585CU, 0x2659CCU, 0x291060U, 0x291034U, Kind::PresentationChild},
  {222U, 222U, 0x5209B4U, 3148U, 0x16B3ECU, 0x16B84CU, 0x1BE174U, 0x1BE0C8U, Kind::ByteHealth},
  {105U, 105U, 0x520B60U, 1544U, 0x162328U, 0x162C28U, 0x1005ECU, 0x149AF8U, Kind::ByteHealth},
  {198U, 198U, 0x520E20U, 2932U, 0x228818U, 0x2289D0U, 0x266148U, 0x265E24U, Kind::ByteHealth},
  {52U, 52U, 0x520E70U, 1736U, 0x1AD7CCU, 0x1AD96CU, 0x1F33A0U, 0x1F3338U, Kind::ByteHealth},
  {182U, 182U, 0x5213E8U, 1392U, 0x1ADC10U, 0x1ADE98U, 0x1F4418U, 0x1F4388U, Kind::NonlethalHazard},
  {45U, 45U, 0x521450U, 736U, 0x1F4850U, 0x1F4A34U, 0x228F24U, 0x228CB4U, Kind::OneHit},
  {56U, 56U, 0x5214F4U, 1388U, 0x162C84U, 0x350420U, 0x1AE310U, 0x1ADEECU, Kind::ByteHealth},
  {223U, 223U, 0x521608U, 1924U, 0x16B8ACU, 0x16BBF0U, 0x1BE8B4U, 0x1BE63CU, Kind::NonlethalHazard},
  {448U, 448U, 0x521AC8U, 1560U, 0x1AEF98U, 0x1AF0BCU, 0x1F4D40U, 0x1F4D0CU, Kind::ByteHealth},
  {85U, 85U, 0x521E0CU, 1548U, 0x228FDCU, 0x22930CU, 0x267018U, 0x266C54U, Kind::ByteHealth},
  {96U, 96U, 0x521FE0U, 1696U, 0x229368U, 0x2295D8U, 0x267560U, 0x2674E8U, Kind::ByteHealth},
  {164U, 164U, 0x522098U, 2360U, 0x16BC34U, 0x16BE64U, 0x102550U, 0x14D15CU, Kind::ByteHealth},
  {165U, 165U, 0x522160U, 1360U, 0x190184U, 0x190290U, 0x113050U, 0x16BEB0U, Kind::ByteHealth},
  {47U, 47U, 0x5226C4U, 1312U, 0x1F51E8U, 0x1F52CCU, 0x1630A4U, 0x1D68A8U, Kind::OneHit},
  {18U, 18U, 0x522728U, 3580U, 0x20F294U, 0x20F534U, 0x249428U, 0x24936CU, Kind::ByteHealth},
  {58U, 58U, 0x522DE8U, 2120U, 0x1D6CB8U, 0x1D6E94U, 0x20F700U, 0x20F5C8U, Kind::ByteHealth},
  {180U, 180U, 0x523190U, 1920U, 0x229B74U, 0x229C38U, 0x2685E4U, 0x2682ECU, Kind::EncounterSpawner},
  {153U, 153U, 0x52322CU, 10476U, 0x163818U, 0x350B2CU, 0x1B004CU, 0x1AFC00U, Kind::PackedOwner},
  {163U, 163U, 0x523520U, 540U, 0x20FE10U, 0x20FF3CU, 0x24A080U, 0x249CF4U, Kind::AttackEffect},
  {181U, 181U, 0x5236F0U, 584U, 0x24A164U, 0x24A51CU, 0x280B98U, 0x2808CCU, Kind::AttackEffect},
  {19U, 19U, 0x523780U, 1972U, 0x20FF60U, 0x210154U, 0x24A640U, 0x24A57CU, Kind::ByteHealth},
  {142U, 142U, 0x523838U, 2108U, 0x22A4C4U, 0x22A6F0U, 0x268DFCU, 0x268D30U, Kind::ByteHealth},
  {171U, 171U, 0x523A5CU, 2868U, 0x163CDCU, 0x163E4CU, 0x1B178CU, 0x1B14D4U, Kind::PackedPart},
  {289U, 289U, 0x523B10U, 5084U, 0x163E94U, 0x34FD60U, 0x1B1A78U, 0x1B184CU, Kind::ByteHealth},
  {407U, 407U, 0x524D4CU, 3564U, 0x1D7BD8U, 0x1D7EACU, 0x14A04CU, 0x1B2B00U, Kind::ByteHealth},
  {43U, 40U, 0x525F24U, 2076U, 0x1B2FC8U, 0x1B33C4U, 0x1F597CU, 0x1F53D0U, Kind::ByteHealth},
  {402U, 402U, 0x5263A4U, 1592U, 0x22AB2CU, 0x22ADE0U, 0x269B4CU, 0x269AD4U, Kind::OrderedEncounter},
  {199U, 199U, 0x52B734U, 1072U, 0x22D7A4U, 0x22D974U, 0x26ADCCU, 0x26A8D0U, Kind::OneHit},
}};
inline constexpr const Family* Find(std::uint16_t spawn, std::uint32_t profile) noexcept {
  for (const auto& f : kFamilies) if (f.SpawnId == spawn && f.Profile == profile) return &f;
  return nullptr;
}
struct Memory {
  void* Context = nullptr;
  const std::uint8_t* (*Read)(void*, std::uint32_t, std::size_t) = nullptr;
};
inline std::optional<std::uint32_t> Load(const Memory& m, std::uint32_t address,
                                       std::uint8_t width = 4U) noexcept {
  if (!m.Read || (width != 1U && width != 2U && width != 4U) || address > UINT32_MAX - width) return {};
  const auto* p = m.Read(m.Context, address, width);
  if (!p) return {};
  std::uint32_t value = 0U;
  for (std::uint8_t i = 0U; i < width; ++i) value |= std::uint32_t(p[i]) << (8U * i);
  return value;
}
inline bool Match(const Memory& m, const Family& f, std::uint32_t actor) noexcept {
  return actor != 0U && actor <= UINT32_MAX - f.Size &&
    Load(m, f.Profile + 2U, 1U) == 5U && Load(m, f.Profile + 12U) == f.Size &&
    Load(m, f.Profile + 16U) == f.Init && Load(m, f.Profile + 20U) == f.Destroy &&
    Load(m, f.Profile + 24U) == f.Update && Load(m, actor + 0x13CU) == f.Update;
}
enum class DamageKind : std::uint8_t { CommonAccepted, Unit, DirectRegister, DirectPhaseClamped };
struct DamageSite { std::uint32_t Profile, Pc; DamageKind Type; std::uint8_t ActorRegister, AmountRegister; };
inline constexpr std::array<DamageSite, 33> kDamageSites{{
  {0x520B60U, 0x1D4D20U, DamageKind::CommonAccepted, 0U, 0U},
  {0x520B60U, 0x1D4DC0U, DamageKind::CommonAccepted, 0U, 0U},
  {0x520B60U, 0x1D4F2CU, DamageKind::CommonAccepted, 0U, 0U},
  {0x520E20U, 0x2663F8U, DamageKind::CommonAccepted, 0U, 0U},
  {0x520E70U, 0x1F3460U, DamageKind::CommonAccepted, 0U, 0U},
  {0x5214F4U, 0x1AE48CU, DamageKind::CommonAccepted, 0U, 0U},
  {0x5214F4U, 0x1AE4F8U, DamageKind::CommonAccepted, 0U, 0U},
  {0x521AC8U, 0x1F4DF4U, DamageKind::CommonAccepted, 0U, 0U},
  {0x521FE0U, 0x2676BCU, DamageKind::CommonAccepted, 0U, 0U},
  {0x522098U, 0x10262CU, DamageKind::CommonAccepted, 0U, 0U},
  {0x522160U, 0x1130E8U, DamageKind::CommonAccepted, 0U, 0U},
  {0x522728U, 0x2495E0U, DamageKind::CommonAccepted, 0U, 0U},
  {0x522728U, 0x249668U, DamageKind::CommonAccepted, 0U, 0U},
  {0x522DE8U, 0x20F76CU, DamageKind::CommonAccepted, 0U, 0U},
  {0x523780U, 0x24A758U, DamageKind::CommonAccepted, 0U, 0U},
  {0x523838U, 0x268F08U, DamageKind::CommonAccepted, 0U, 0U},
  {0x523A5CU, 0x3AB20CU, DamageKind::CommonAccepted, 0U, 0U},
  {0x523B10U, 0x1B1BF8U, DamageKind::CommonAccepted, 0U, 0U},
  {0x523B10U, 0x1B1D34U, DamageKind::CommonAccepted, 0U, 0U},
  {0x524D4CU, 0x14A130U, DamageKind::CommonAccepted, 0U, 0U},
  {0x524D4CU, 0x14A1C0U, DamageKind::CommonAccepted, 0U, 0U},
  {0x5203C4U, 0x1AD1A4U, DamageKind::Unit, 4U, 0U},
  {0x5203C4U, 0x1AD228U, DamageKind::Unit, 4U, 0U},
  {0x5205E8U, 0x246F70U, DamageKind::Unit, 4U, 0U},
  {0x5205E8U, 0x247024U, DamageKind::Unit, 4U, 0U},
  {0x5209B4U, 0x1BE1D8U, DamageKind::Unit, 4U, 0U},
  {0x521450U, 0x3B50E8U, DamageKind::Unit, 4U, 0U},
  {0x521E0CU, 0x267234U, DamageKind::DirectPhaseClamped, 4U, 5U},
  {0x521E0CU, 0x2672D4U, DamageKind::Unit, 4U, 0U},
  {0x525F24U, 0x1F5E24U, DamageKind::DirectRegister, 4U, 5U},
  {0x52B734U, 0x3E1DBCU, DamageKind::Unit, 4U, 0U},
  {0x5226C4U, 0x163214U, DamageKind::Unit, 4U, 0U},
  {0x52B734U, 0x12756CU, DamageKind::Unit, 4U, 0U},
}};
struct AcceptedDamage { std::uint32_t Actor; std::uint16_t Amount; };
inline std::optional<AcceptedDamage> CaptureDamage(const Memory& m, const Family& family,
    std::uint32_t pc, const std::array<std::uint32_t, 16>& r, bool remoteTransition) noexcept {
  if (remoteTransition) return {}; // a canonical death continuation is NOT a local hit
  for (const auto& site : kDamageSites) {
    if (site.Profile != family.Profile || site.Pc != pc) continue;
    const auto actor = r[site.ActorRegister];
    if (!Match(m, family, actor)) return {};
    std::uint32_t amount = 1U;
    if (site.Type == DamageKind::CommonAccepted) {
      const auto accepted = Load(m, actor + 0xB8U, 1U);
      if (!accepted) return {};
      amount = *accepted;
    } else if (site.Type == DamageKind::DirectRegister) {
      amount = r[site.AmountRegister];
    } else if (site.Type == DamageKind::DirectPhaseClamped) {
      const auto before = Load(m, actor + 0xB7U, 1U);
      const auto incoming = Load(m, actor + 0xB8U, 1U);
      if (!before || !incoming) return {};
      const auto result = static_cast<std::int32_t>(r[site.AmountRegister]);
      amount = result < 0 ? *incoming : (*before > std::uint32_t(result) ? *before - std::uint32_t(result) : 0U);
    }
    if (amount == 0U || amount > 255U) return {};
    return AcceptedDamage{actor, static_cast<std::uint16_t>(amount)};
  }
  return {};
}

enum class Bank : std::uint8_t { None, Core, Vfp };
enum class Source : std::uint8_t { Immediate, ActorOffset, PlayOffset, Literal };
struct Patch { Bank Target = Bank::None; std::uint8_t Index = 0U; Source From = Source::Immediate; std::uint32_t Value = 0U; };
constexpr Patch R(std::uint8_t i, Source from, std::uint32_t v) noexcept { return {Bank::Core, i, from, v}; }
constexpr Patch F(std::uint8_t i, std::uint32_t literal) noexcept { return {Bank::Vfp, i, Source::Literal, literal}; }
struct Step { std::uint32_t Hook = 0U, Jump = 0U; std::array<Patch, 8> Operands{}; };
constexpr Step At(std::uint32_t hook, std::uint32_t jump, Patch a = {}, Patch b = {}, Patch c = {},
                  Patch d = {}, Patch e = {}, Patch f = {}, Patch g = {}, Patch h = {}) noexcept {
  return {hook, jump, {a,b,c,d,e,f,g,h}};
}
struct Transition {
  std::uint32_t Profile, Entry, MarkerOffset, MarkerValue;
  std::uint8_t ActorRegister, PlayRegister, MarkerWidth, Count;
  std::array<Step, 4> Steps;
};
inline constexpr std::array<Transition, 21> kTransitions{{
  {0x5203C4U, 0x1ACEA8U, 0x44CU, 0x3D4E70U, 4U, 5U, 4U, 2U, {At(0x1ACF0CU, 0x1AD220U), At(0x1AD2A8U, 0x1AD38CU)}},
  {0x5205E8U, 0x246E58U, 0x638U, 0x1746D4U, 4U, 6U, 4U, 2U, {At(0x246E98U, 0x246F70U, R(10U, Source::Literal, 0x24726CU)), At(0x246FB0U, 0x246FB0U)}},
  {0x5209B4U, 0x1BE174U, 0x9ACU, 0x3D51ECU, 4U, 6U, 4U, 2U, {At(0x1BE1A4U, 0x1BE1E0U, R(5U, Source::Literal, 0x1BE460U), R(7U, Source::ActorOffset, 0xB00U)), At(0x1BE3F0U, 0x1BE3F0U)}},
  {0x520B60U, 0x1D4B0CU, 0x52CU, 0x247338U, 4U, 1U, 4U, 2U, {At(0x1D4B40U, 0x1D4F58U, R(7U, Source::Immediate, 0U)), At(0x1D516CU, 0x1D519CU)}},
  {0x520E20U, 0x266148U, 0xA48U, 0x1213DCU, 4U, 5U, 4U, 2U, {At(0x266170U, 0x266408U, R(7U, Source::Immediate, 0U)), At(0x266484U, 0x266484U)}},
  {0x520E70U, 0x1F33A0U, 0x664U, 0x120844U, 4U, 6U, 4U, 3U, {At(0x1F341CU, 0x1F3470U), At(0x1F3494U, 0x1F379CU, R(9U, Source::Immediate, 30U), R(10U, Source::Literal, 0x1F371CU)), At(0x1F37F4U, 0x1F3810U)}},
  {0x521450U, 0x3B4FCCU, 0x1A4U, 0x1321A8U, 4U, 9U, 4U, 2U, {At(0x3B4FDCU, 0x3B50E8U, R(7U, Source::Literal, 0x3B516CU), R(6U, Source::Immediate, 0U), R(8U, Source::Immediate, 1U)), At(0x3B5118U, 0x3B5118U)}},
  {0x5214F4U, 0x1AE310U, 0x44CU, 0x248264U, 4U, 7U, 4U, 2U, {At(0x1AE394U, 0x1AE51CU), At(0x1AE5E0U, 0x1AE670U)}},
  {0x521AC8U, 0x1F4D40U, 0x598U, 0x3D526CU, 4U, 6U, 4U, 2U, {At(0x1F4D6CU, 0x1F4DF8U), At(0x1F500CU, 0x1F500CU)}},
  {0x521FE0U, 0x267560U, 0x1A4U, 0x1218C4U, 4U, 7U, 4U, 4U, {At(0x2675A0U, 0x267610U), At(0x267620U, 0x26765CU), At(0x2676B4U, 0x2676C0U, R(0U, Source::Immediate, 0U)), At(0x2676D8U, 0x2677B0U)}},
  {0x522098U, 0x102550U, 0x844U, 0x24FD4CU, 4U, 7U, 4U, 2U, {At(0x102574U, 0x10263CU, F(17U, 0x1028B0U)), At(0x1026B0U, 0x102734U)}},
  {0x522160U, 0x113050U, 0x364U, 0x26E80CU, 4U, 6U, 4U, 2U, {At(0x11309CU, 0x1130F8U), At(0x113154U, 0x113184U)}},
  {0x522728U, 0x249428U, 0x97CU, 0x249100U, 4U, 6U, 4U, 2U, {At(0x249458U, 0x249678U, R(5U, Source::ActorOffset, 0x900U)), At(0x2496B8U, 0x2497D8U)}},
  {0x522DE8U, 0x20F700U, 0x7DCU, 0x13F714U, 4U, 7U, 4U, 3U, {At(0x20F730U, 0x20F77CU), At(0x20F7A0U, 0x20FA74U, R(1U, Source::Immediate, 30U), R(6U, Source::ActorOffset, 0x800U), R(10U, Source::Immediate, 0xFFCFFFFFU), F(17U, 0x20FA3CU), F(16U, 0x20FA40U), F(20U, 0x20FA44U)), At(0x20F8B0U, 0x20F9E8U)}},
  {0x523780U, 0x24A640U, 0x24CU, 0x121120U, 4U, 6U, 4U, 3U, {At(0x24A670U, 0x24A768U), At(0x24A780U, 0x24AAD4U, R(8U, Source::Immediate, 60U), R(9U, Source::Literal, 0x24A9E0U), F(17U, 0x24A9D8U), F(19U, 0x24A9DCU)), At(0x24AB38U, 0x24AB38U)}},
  {0x523838U, 0x268DFCU, 0x7D8U, 0x121940U, 4U, 6U, 4U, 4U, {At(0x268E84U, 0x268F38U), At(0x268F74U, 0x269058U, F(19U, 0x26922CU)), At(0x269068U, 0x2690A4U), At(0x2690D0U, 0x2690D0U)}},
  {0x523A5CU, 0x3AB0ECU, 0x6C2U, 0x9U, 4U, 7U, 2U, 2U, {At(0x3AB1C0U, 0x3AB234U, R(8U, Source::Immediate, 0U), R(9U, Source::Immediate, 1U)), At(0x3AB294U, 0x3AB294U)}},
  {0x523B10U, 0x1B1A78U, 0x1A4U, 0x3B3990U, 5U, 11U, 4U, 2U, {At(0x1B1B3CU, 0x1B1D60U, R(8U, Source::Immediate, 1U), R(7U, Source::Immediate, 0x01000416U)), At(0x1B1DA8U, 0x1B1DA8U)}},
  {0x524D4CU, 0x14A04CU, 0xBF0U, 0x3D5FF8U, 4U, 8U, 4U, 2U, {At(0x14A074U, 0x14A1D4U, R(10U, Source::Immediate, 1U), F(17U, 0x14A3D8U)), At(0x14A2FCU, 0x14A2FCU)}},
  {0x52B734U, 0x3E1D34U, 0x228U, 0x3D8BE0U, 4U, 6U, 4U, 2U, {At(0x3E1DB0U, 0x3E1DBCU), At(0x3E1E10U, 0x3E1E10U)}},
  {0x5263A4U, 0x269B4CU, 0x1A4U, 0x177460U, 4U, 5U, 4U, 3U, {At(0x269BA0U, 0x269D30U), At(0x269D50U, 0x269CC0U), At(0x269DA8U, 0x269DA8U)}},
}};
inline constexpr std::uint32_t kOrderedCounter = 0x5263C4U;
struct OrderedState { std::int16_t Counter = 0; };
inline bool ValidOrder(OrderedState order) noexcept { return order.Counter >= -4 && order.Counter <= 3; }
struct OrderedReceipt { OrderedState Before, After; std::uint16_t NativeParam; std::uint32_t Actor, Pc; };
inline OrderedState AcceptedOrder(OrderedState before, std::uint16_t nativeParam) noexcept {
  auto counter = before.Counter == -4 ? 0 : before.Counter;
  if (nativeParam == static_cast<std::uint16_t>(counter + 1)) ++counter;
  else { if (counter > 0) counter = -counter; --counter; }
  return {static_cast<std::int16_t>(counter)};
}
inline std::optional<OrderedReceipt> CaptureOrder(const Memory& m, const Family& f,
    std::uint32_t pc, const std::array<std::uint32_t,16>& r, bool replay) noexcept {
  if (replay || f.SpawnId != 402U || (pc != 0x269C88U && pc != 0x269D74U) || !Match(m, f, r[4])) return {};
  const auto category = Load(m, r[4] + 2U, 1U);
  const auto param = Load(m, r[4] + 0x1CU, 2U);
  const auto counter = Load(m, kOrderedCounter, 2U);
  if (!param || !counter || category != 5U || *param < 1U || *param > 3U) return {};
  OrderedState before{static_cast<std::int16_t>(*counter)};
  if (!ValidOrder(before)) return {};
  const auto after = AcceptedOrder(before, static_cast<std::uint16_t>(*param));
  if (!ValidOrder(after)) return {};
  return OrderedReceipt{before, after, static_cast<std::uint16_t>(*param), r[4], pc};
}
struct DirectSetup {
  std::uint16_t SpawnId;
  std::uint32_t Profile, Entry, MarkerOffset, MarkerValue, WaitOffset;
  std::uint8_t CoreCount;
};
inline constexpr std::array<DirectSetup,3> kDirectSetups{{
  {85U,0x521E0CU,0x32D48CU,0x258U,0x121654U,0U,2U},
  {43U,0x525F24U,0x120948U,0x708U,0x3D6E2CU,0x724U,1U},
  {47U,0x5226C4U,0x104648U,0x498U,0x13336CU,0x514U,1U},
}};

} // namespace Oot3dNativeGame::CopiedEnemyHits::LowNative
