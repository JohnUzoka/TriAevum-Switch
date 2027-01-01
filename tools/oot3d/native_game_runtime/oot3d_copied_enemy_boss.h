#pragma once

// EUR native profiles, accepted instruction sites and finite native death recipes.
// Only immutable native evidence and local invocation receipts live here.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Oot3dNativeGame::CopiedEnemyHits::BossNative {

enum class Family : std::uint8_t {
  Dodongo, Gohma, Volvagia, Phantom, Ganondorf, Ganon, Morpha,
  Twinrova, Bongo, Barinade, IronKnuckle, DarkLink, Inert
};
enum class Classification : std::uint8_t { Encounter, Multipart, VisualProp, InertActor };
struct Profile {
  std::uint16_t SpawnId, CopiedProfileId;
  std::uint32_t Address, Size, Init, Destroy, Update;
  Family Kind;
  Classification Class;
};
inline constexpr std::array<Profile, 18> kProfiles{{
  {39,18,0x514594,8300,0x241F00,0x2422C8,0x27BE30,Family::Dodongo,Classification::Encounter},
  {150,150,0x514944,18912,0x1A62C4,0x1A6C58,0x1EC834,Family::Volvagia,Classification::Multipart},
  {162,162,0x514D3C,2940,0x1D08AC,0x1D0B88,0x20A668,Family::Volvagia,Classification::Multipart},
  {232,232,0x514F44,4676,0x20AE70,0x20BDF0,0x242A94,Family::Ganondorf,Classification::Multipart},
  {378,378,0x5152B8,4364,0x221A20,0x221B74,0x260F24,Family::Ganon,Classification::Encounter},
  {82,82,0x5156A8,1252,0x27CBC8,0x27CEB8,0x29F164,Family::Phantom,Classification::Multipart},
  {40,40,0x5157BC,4184,0x1ED884,0x1EDB68,0x221F20,Family::Gohma,Classification::Encounter},
  {196,196,0x515C1C,12276,0x1A6DF4,0x1A7C58,0x1EDBB0,Family::Morpha,Classification::Multipart},
  {233,233,0x5163E0,6884,0x1D0D04,0x1D15D4,0x28DA40,Family::Bongo,Classification::Multipart},
  {220,220,0x516820,2196,0x1A7E18,0x1A88E8,0x1EF880,Family::Twinrova,Classification::Multipart},
  {186,186,0x516AEC,4772,0x1A8A5C,0x1A9C2C,0x12DE30,Family::Barinade,Classification::Multipart},
  {434,434,0x51B998,452,0x1F095C,0x1F0990,0x1616C8,Family::Inert,Classification::VisualProp},
  {315,315,0x5219DC,616,0x24903C,0x249040,0x27FE58,Family::Inert,Classification::InertActor},
  {367,367,0x523C88,6116,0x26966C,0x26967C,0x2925AC,Family::Inert,Classification::VisualProp},
  {350,350,0x524A3C,428,0x280E0C,0x280E34,0x2A4120,Family::Inert,Classification::VisualProp},
  {275,275,0x528374,4092,0x164B0C,0x164FCC,0x293080,Family::IronKnuckle,Classification::Encounter},
  {314,314,0x52EABC,420,0x18EA04,0x18EA08,0x1DE28C,Family::Inert,Classification::InertActor},
  {51,51,0x52F998,10920,0x1F853C,0x1F8764,0x22F0C8,Family::DarkLink,Classification::Encounter}
}};
inline constexpr const Profile* FindProfile(std::uint16_t spawnId, std::uint32_t profile) noexcept {
  for (const auto& p : kProfiles) if (p.SpawnId == spawnId && p.Address == profile) return &p;
  return nullptr;
}
struct Memory {
  void* Context = nullptr;
  bool (*Read)(void*, std::uint32_t, std::uint8_t, std::uint32_t&) = nullptr;
  bool (*Write)(void*, std::uint32_t, std::uint8_t, std::uint32_t) = nullptr;
  bool Get(std::uint32_t address, std::uint8_t width, std::uint32_t& value) const {
    return Read != nullptr && Read(Context, address, width, value);
  }
};
struct Binding {
  std::uint32_t Actor = 0, Play = 0, ProfileAddress = 0;
  std::uint16_t SpawnId = 0, Params = 0;
  bool Initialized = false, NativeLinksValidated = false;
};
enum class Status : std::uint8_t {
  Ready, NotHealthOwner, InvalidBinding, UnavailableMemory, PendingNativePhase,
  NeedOrderedPhaseReceipt, NativeFailure
};
struct ScratchWord { std::uint16_t Offset = 0; std::uint32_t Value = 0; };
struct Recipe {
  std::uint32_t Entry = 0, Actor = 0, Play = 0;
  std::uint32_t InjectPc = 0, ResumePc = 0, ExitAt = 0, ExitPc = 0, ReturnAt = 0;
  std::uint16_t FrameBytes = 0, LocalBytes = 0, GprMask = 0;
  std::uint8_t GateActorRegister = 0, GatePlayRegister = 1;
  std::uint32_t VfpMask = 0;
  std::array<std::uint32_t, 13> R{};
  std::array<std::uint32_t, 32> S{};
  std::array<ScratchWord, 4> Scratch{};
  std::uint8_t ScratchCount = 0;
  std::uint32_t OperandPc = 0, OperandValue = 0;
  std::uint8_t OperandRegister = 0;
  void Reg(std::uint8_t r, std::uint32_t value) { R[r] = value; GprMask |= std::uint16_t(1U << r); }
  void Float(std::uint8_t s, std::uint32_t bits) { S[s] = bits; VfpMask |= std::uint32_t(1U << s); }
  void Word(std::uint16_t offset, std::uint32_t value) { Scratch[ScratchCount++] = {offset, value}; }
};
struct Plan {
  Status Result = Status::InvalidBinding;
  Recipe Native;
  std::uint32_t HealthAddress = 0, HealthValue = 0;
  std::uint8_t HealthWidth = 0;
  bool WriteHealthWhilePending = false;
};
inline bool Equal(const Memory& memory, std::uint32_t address, std::uint8_t width, std::uint32_t wanted) {
  std::uint32_t value = 0;
  return memory.Get(address, width, value) && value == wanted;
}
inline bool NativeUpdateMatches(const Memory& memory, const Binding& b) {
  const auto* p = FindProfile(b.SpawnId,b.ProfileAddress);
  std::uint32_t update=0;
  if (p==nullptr || !memory.Get(b.Actor+0x13C,4,update)) return false;
  return update==p->Update || (b.SpawnId==196 && update==0x1358D0) ||
         (b.SpawnId==233 && b.Params==0xFFFFU && update==0x28D1C4) ||
         (b.SpawnId==275 && update==0x1008B4) ||
         (b.SpawnId==220 && b.Params==2 && update==0x18741C);
}
inline bool Bound(const Memory& memory, const Binding& b) {
  if (!b.Initialized || !b.NativeLinksValidated || b.Actor == 0 || b.Play == 0 ||
      FindProfile(b.SpawnId, b.ProfileAddress) == nullptr) return false;
  const auto overlay=0x50CD84U+32U*b.SpawnId;
  if (b.SpawnId==51 && (!Equal(memory,b.Play+0x5B90,4,0x250768) ||
      !Equal(memory,b.Play+0x5B94,4,0x250AD0) || !Equal(memory,b.Play+0x5BA8,4,0x34BC38))) return false;
  return NativeUpdateMatches(memory,b) && Equal(memory,b.Actor+0x134,4,0) &&
         Equal(memory,b.Actor+0x144,4,overlay) && Equal(memory,overlay+0x14,4,b.ProfileAddress) &&
         Equal(memory,b.Actor+2,1,9) && Equal(memory,b.Actor+0x1C,2,b.Params);
}
inline Recipe Branch(std::uint32_t entry, const Binding& b, std::uint32_t inject,
                     std::uint32_t resume, std::uint32_t exitAt,
                     std::uint32_t exitPc, std::uint16_t frameBytes) {
  Recipe r;
  r.Entry = entry; r.Actor = b.Actor; r.Play = b.Play;
  r.InjectPc = inject; r.ResumePc = resume; r.ExitAt = exitAt;
  r.ExitPc = exitPc; r.FrameBytes = frameBytes;
  switch (entry) {
  case 0x262258: r.GateActorRegister=4; r.GatePlayRegister=0; r.LocalBytes=0x14; break;
  case 0x29F164: r.GateActorRegister=4; r.GatePlayRegister=10; r.LocalBytes=0x14; break;
  case 0x20A668: r.GateActorRegister=4; r.GatePlayRegister=9; r.LocalBytes=0x3C; break;
  case 0x1FDCB8: r.GateActorRegister=8; r.GatePlayRegister=0; r.LocalBytes=0x34; break;
  case 0x213614: r.GateActorRegister=4; r.GatePlayRegister=1; r.LocalBytes=0x14; break;
  case 0x29F8A0: r.GateActorRegister=4; r.GatePlayRegister=11; r.LocalBytes=0x1C; break;
  case 0x11E508: r.GateActorRegister=5; r.GatePlayRegister=11; r.LocalBytes=0x7C; break;
  case 0x396C58: r.GateActorRegister=4; r.GatePlayRegister=7; r.LocalBytes=0x14; break;
  case 0x1008B4: r.GateActorRegister=4; r.GatePlayRegister=5; r.LocalBytes=0x14; break;
  case 0x22F0C8: r.GateActorRegister=5; r.GatePlayRegister=1; r.LocalBytes=0x24; break;
  case 0x38BDD0: r.GateActorRegister=4; r.GatePlayRegister=5; r.LocalBytes=0x14; break;
  case 0x395F64: r.GateActorRegister=5; r.GatePlayRegister=11; r.LocalBytes=0x1C; break;
  }
  return r;
}
inline std::int32_t SignedByte(std::uint32_t value) noexcept {
  value &= 0xFFU;
  return value < 128U ? static_cast<std::int32_t>(value) : static_cast<std::int32_t>(value) - 256;
}

enum class HookKind : std::uint8_t { Damage, ForceZero, FloorBarrier, PartDeath, PhaseTransition };
struct DamageHook {
  Family Kind; std::uint32_t Pc; HookKind Event;
  std::uint8_t ActorReg, AmountReg; std::uint16_t ConstantAmount, StackOffset;
};
inline constexpr std::array<DamageHook, 26> kAcceptedHooks{{
  {Family::Dodongo,0x29ECB0,HookKind::Damage,5,7,0,0},
  {Family::Dodongo,0x29E878,HookKind::ForceZero,5,255,0,0},
  {Family::Gohma,0x26256C,HookKind::Damage,4,8,0,0},
  {Family::Volvagia,0x1EC94C,HookKind::Damage,5,7,0,0},
  {Family::Volvagia,0x1EC948,HookKind::FloorBarrier,5,255,2,0},
  {Family::Volvagia,0x20A850,HookKind::Damage,7,255,2,0},
  {Family::Volvagia,0x20A860,HookKind::FloorBarrier,7,255,1,0},
  {Family::Volvagia,0x20AA94,HookKind::Damage,7,0,0,0},
  {Family::Phantom,0x29F39C,HookKind::Damage,4,0,0,0},
  {Family::Phantom,0x29F5B4,HookKind::Damage,4,255,2,0},
  {Family::Ganondorf,0x1FE05C,HookKind::Damage,8,0,0,0},
  {Family::Ganon,0x213800,HookKind::Damage,4,255,2,0},
  {Family::Ganon,0x213A14,HookKind::Damage,4,0,0,0},
  {Family::Ganon,0x213B4C,HookKind::FloorBarrier,4,255,1,0},
  {Family::Ganon,0x213848,HookKind::PhaseTransition,4,255,20,0},
  {Family::Morpha,0x11F9B8,HookKind::Damage,5,255,0,0x38},
  {Family::Morpha,0x11FAE8,HookKind::FloorBarrier,5,255,1,0},
  {Family::Twinrova,0x349310,HookKind::Damage,4,9,0,0},
  {Family::Bongo,0x29FA48,HookKind::Damage,4,255,0,0},
  {Family::Barinade,0x396E2C,HookKind::Damage,4,255,0,0},
  {Family::Barinade,0x38BF18,HookKind::PartDeath,4,255,1,0},
  {Family::Barinade,0x3960AC,HookKind::PhaseTransition,5,255,1,0},
  {Family::Barinade,0x3969D4,HookKind::PhaseTransition,4,255,4,0},
  {Family::IronKnuckle,0x100A34,HookKind::PhaseTransition,4,255,10,0},
  {Family::IronKnuckle,0x100A10,HookKind::Damage,4,255,0,0},
  {Family::DarkLink,0x22F490,HookKind::Damage,5,255,0,0}
}};
inline constexpr std::uint32_t kBiriDeathEntry = 0x31DC84;

// BossGoma_Floor*: Attack, Damaged, LandStruckDown, AttackPosture, Land,
// PrepareAttack, Stunned, Idle, Main.
inline constexpr std::array<std::uint32_t, 9> kGohmaFloorActions{
    0x106934,0x120F38,0x1545F0,0x1797CC,0x1981D4,0x19C780,0x3E11EC,0x3E4894,0x3EA048};

inline Plan PrepareDeath(const Memory& memory, const Binding& b, std::uint16_t damage = 0) {
  Plan p;
  if (!Bound(memory, b)) return p;
  const auto* profile = FindProfile(b.SpawnId, b.ProfileAddress);
  const auto a = b.Actor, play = b.Play;
  p.HealthAddress = a + 0xB7; p.HealthWidth = 1;
  p.Result = Status::Ready;
  switch (profile->Kind) {
  case Family::Dodongo:
    p.HealthAddress = a + 0x764; p.HealthWidth = 2;
    p.Native.Entry = 0x29E828; p.Native.Actor = a; p.Native.Play = play;
    break;
  case Family::Gohma: {
    // Her own hit code only damages her stunned on the floor, and her death
    // leaves the heart and the blue warp at her height: copied to her on the
    // ceiling or a wall, both stayed out of reach. Wait for a floor action.
    std::uint32_t action = 0;
    if (!memory.Get(a+0x22C,4,action)) { p.Result = Status::UnavailableMemory; break; }
    if (std::find(kGohmaFloorActions.begin(),kGohmaFloorActions.end(),action)==kGohmaFloorActions.end()) {
      p.Result = Status::PendingNativePhase; break;
    }
    p.Native = Branch(0x262258,b,0x26227C,0x2625DC,0x262660,0x2624B8,0x50);
    p.Native.Reg(7,a+0x1000); p.Native.Reg(9,1); p.Native.Reg(10,0);
    p.Native.Float(16,0); p.Native.Float(17,0xC0000000); p.Native.Float(18,0x3F800000);
    break;
  }
  case Family::Volvagia: {
    if (b.SpawnId != 162) { p.Result = Status::NotHealthOwner; break; }
    std::uint32_t owner = 0;
    if (!memory.Get(a+0x124,4,owner) || owner == 0 ||
        !Equal(memory,owner+0x13C,4,0x1EC834)) { p.Result = Status::InvalidBinding; break; }
    p.HealthAddress = owner + 0xB7;
    p.Native = Branch(0x20A668,b,0x20A688,0x20AAA4,0x20AB28,0x20AE18,0x78);
    p.Native.Reg(7,owner); p.Native.Reg(10,10);
    p.Native.Float(16,0); p.Native.Word(0x38,a+0x800);
    break;
  }
  case Family::Phantom:
    if (b.Params >= 10) { p.Result = Status::NotHealthOwner; break; }
    p.Native = Branch(0x29F164,b,0x29F178,0x29F3D0,0x29F450,0x29F874,0x48);
    p.Native.Reg(5,a+0x200); p.Native.Reg(9,0); p.Native.Float(17,0x3FC00000);
    break;
  case Family::Ganondorf: {
    if (static_cast<std::int16_t>(b.Params) >= 100) { p.Result = Status::NotHealthOwner; break; }
    p.Native = Branch(0x1FDCB8,b,0x1FDCD0,0x1FE168,0x1FE234,0x1FDEC0,0x80);
    p.Native.Reg(9,a+0x800); p.Native.Reg(10,a+0xA00);
    p.Native.Float(20,0); p.Native.Word(0x2C,play+0x3A58); p.Native.Word(0x30,a+0xC00);
    break;
  }
  case Family::Ganon:
    if (!Equal(memory,a+0xA30,1,1) || damage < 2) {
      p.Result = Status::PendingNativePhase; break;
    }
    p.Native = Branch(0x213614,b,0x213630,0x213AE8,0x213B40,0x213CCC,0x40);
    p.Native.Reg(5,a+0x800); p.Native.Reg(7,0x588958); p.Native.Reg(9,0);
    p.Native.Float(16,0xC0A00000); // native morph -5, animation7
    break;
  case Family::Morpha: {
    if (b.Params != 0) { p.Result = Status::NotHealthOwner; break; }
    std::uint32_t first=0, second=0, player=0;
    if (!Equal(memory,play+0x7F64,4,a) || !memory.Get(play+0x7F68,4,first) || first==0 ||
        !memory.Get(play+0x7F6C,4,second) || !memory.Get(play+0x20AC,4,player) || player==0) {
      p.Result = Status::InvalidBinding; break;
    }
    if (!Equal(memory,first+0xFBA,2,0) || (second!=0 && !Equal(memory,second+0xFBA,2,0))) {
      p.Result = Status::PendingNativePhase; p.HealthValue = 1;
      p.WriteHealthWhilePending = true; break;
    }
    p.Native = Branch(0x11E508,b,0x11E528,0x11FA40,0x11FAEC,0x11FD18,0xE0);
    p.Native.Reg(4,player); p.Native.Reg(6,a+0x100); p.Native.Reg(8,play+0x7000);
    p.Native.Float(16,0); p.Native.Word(0x74,a+0xF00);
    break;
  }
  case Family::Twinrova: {
    if (b.Params != 2) { p.Result = Status::NotHealthOwner; break; }
    p.Native=Branch(0x349270,b,0x34929C,0x3492D0,0,0,40);
    p.Native.GateActorRegister=4; p.Native.GatePlayRegister=8; p.Native.LocalBytes=0;
    p.Native.Reg(2,damage); p.HealthAddress=0; p.HealthWidth=0;
    break;
  }
  case Family::Bongo:
    if (b.Params != 0xFFFFU) { p.Result = Status::NotHealthOwner; break; }
    p.Native = Branch(0x29F8A0,b,0x29F8B8,0x29FA58,0x29FD00,0x29FD18,0x48);
    p.Native.Reg(6,0); p.Native.Reg(7,0x516200); p.Native.Reg(8,0x1966B8);
    p.Native.Reg(9,1); p.Native.Reg(10,a+0x1000); p.Native.Float(16,0xC0A00000);
    break;
  case Family::Barinade:
    p.HealthAddress=0; p.HealthWidth=0;
    if (b.Params>=6 && b.Params<=15) {
      p.Native.Entry=0x31DC84; p.Native.Actor=a; p.Native.Play=play;
    } else if (b.Params<=2) {
      p.Native=Branch(0x38BDD0,b,0x38BDE8,0x38BF18,0x38BFA8,0x38C03C,0x30);
      p.Native.Reg(6,a+0x1000);
    } else if (b.Params==0xFFFFU) p.Result=Status::NeedOrderedPhaseReceipt;
    else p.Result=Status::NotHealthOwner;
    break;
  case Family::IronKnuckle:
    if (b.Params==0) { p.Result=Status::PendingNativePhase; break; }
    p.Native=Branch(0x1008B4,b,0x1008D8,0x100AD0,0x100B4C,0x100EB0,0x48);
    p.Native.Reg(10,0); p.Native.Float(16,0); p.Native.Float(17,0xC0800000);
    p.Native.Float(18,0x3F800000); p.Native.Word(0x10,play);
    break;
  case Family::DarkLink:
    if (damage>255) { p.Result=Status::InvalidBinding; break; }
    p.Native=Branch(0x22F0C8,b,0x22F0F8,0x22F4A4,0x22F514,0x22FA50,0x68);
    p.Native.Reg(0,play); p.Native.Reg(7,a+0x1000); p.Native.Reg(9,a+0x2200);
    p.Native.Float(17,0x40C00000);
    p.Native.OperandPc=0x22F4B8; p.Native.OperandValue=damage;
    break;
  case Family::Inert:
    p.Result=Status::NotHealthOwner; break;
  }
  return p;
}

inline Plan PrepareGanonFirstForm(const Memory& memory, const Binding& b, std::uint16_t hp) {
  Plan p;
  if (!Bound(memory,b) || b.SpawnId!=378 || hp>20 || !Equal(memory,b.Actor+0xA30,1,0)) return p;
  p.Result=Status::Ready; p.HealthAddress=b.Actor+0xB7; p.HealthWidth=1; p.HealthValue=hp;
  p.Native=Branch(0x213614,b,0x213630,0x213818,0x213860,0x213CCC,0x40);
  p.Native.Reg(5,b.Actor+0x800); p.Native.Reg(9,0); p.Native.Float(16,0xC0A00000);
  return p;
}
inline Plan PrepareNabooruDefeat(const Memory& memory, const Binding& b, std::uint16_t hp) {
  Plan p;
  if (!Bound(memory,b) || b.SpawnId!=275 || b.Params!=0 || hp>10) return p;
  p.Result=Status::Ready; p.HealthAddress=b.Actor+0xB7; p.HealthWidth=1; p.HealthValue=hp;
  p.Native=Branch(0x1008B4,b,0x1008D8,0x100D98,0x100EB0,0x100EB0,0x48);
  p.Native.Reg(10,0); p.Native.Float(16,0); p.Native.Float(18,0x3F800000);
  return p;
}

struct BarinadePhase {
  std::uint8_t Stage=0; std::int16_t Slot=0;
  bool operator==(const BarinadePhase&) const = default;
};
inline constexpr std::uint32_t kBarinadeState=0x516B0C;
inline bool ReadBarinadePhase(const Memory& memory, BarinadePhase& phase) {
  std::uint32_t stage=0, slot=0;
  if (!memory.Get(kBarinadeState+8,1,stage) || !memory.Get(kBarinadeState+11,1,slot)) return false;
  phase={static_cast<std::uint8_t>(stage),static_cast<std::int16_t>(SignedByte(slot))};
  return true;
}
inline constexpr std::uint16_t BarinadeHealth(BarinadePhase phase) noexcept {
  if (phase.Stage<15 || phase.Stage>17) return 0;
  const int hp=phase.Slot+3*(17-phase.Stage);
  return hp<1 ? 0 : static_cast<std::uint16_t>(hp);
}
inline Plan PrepareBarinadeDamage(const Memory& memory, const Binding& b,
                                  BarinadePhase before, BarinadePhase after,
                                  std::uint16_t amount) {
  Plan p;
  std::uint32_t effects=0;
  if (!Bound(memory,b) || b.SpawnId!=186 || b.Params!=0xFFFFU || amount>255 ||
      before.Stage<15 || before.Stage>17 || (amount==0 && before.Slot>0) ||
      !Equal(memory,0x58432C,4,b.Play) || !memory.Get(kBarinadeState+0x18,4,effects) || effects==0) return p;
  BarinadePhase observed;
  if (!ReadBarinadePhase(memory,observed)) { p.Result=Status::UnavailableMemory; return p; }
  if (!(observed==before)) { p.Result=Status::NeedOrderedPhaseReceipt; return p; }
  const std::int32_t raw=before.Slot-static_cast<std::int32_t>(amount);
  std::int32_t slot=SignedByte(static_cast<std::uint32_t>(raw));
  auto stage=before.Stage;
  if (slot<=0) { ++stage; slot=SignedByte(static_cast<std::uint32_t>(slot+3)); }
  if (after.Stage!=stage || after.Slot!=slot) return p;
  p.Result=Status::Ready;
  p.Native=Branch(0x396C58,b,0x396C7C,0x396E38,0x396F98,0x396EE4,0x68);
  p.Native.Reg(0,static_cast<std::uint32_t>(raw)); p.Native.Reg(10,b.Actor+0xC00);
  p.Native.Float(16,0x40400000); p.Native.Float(17,0x3F000000);
  p.Native.Float(18,0); p.Native.Float(19,0x43160000); p.Native.Float(21,0x3F800000);
  return p;
}

inline Plan PrepareIronArmorLoss(const Memory& memory, const Binding& b, std::uint16_t hp) {
  Plan p;
  if (!Bound(memory,b) || b.SpawnId!=275 || b.Params==0 || hp>10 ||
      !Equal(memory,b.Actor+0xE0F,1,0)) return p;
  p.Result=Status::Ready; p.HealthAddress=b.Actor+0xB7; p.HealthWidth=1; p.HealthValue=hp;
  p.Native=Branch(0x1008B4,b,0x1008D8,0x100A34,0x100A50,0x100EB0,0x48);
  p.Native.Word(0x10,b.Play);
  return p;
}
inline Plan PrepareVolvagiaArmorLoss(const Memory& memory, const Binding& flying, std::uint16_t hp) {
  Plan p;
  if (!Bound(memory,flying) || flying.SpawnId!=150 || hp==0 || hp>24 ||
      !Equal(memory,flying.Actor+0x93F,1,0)) return p;
  p.Result=Status::Ready; p.HealthAddress=flying.Actor+0xB7; p.HealthWidth=1; p.HealthValue=hp;
  p.Native.Entry=0x260008; p.Native.Actor=flying.Actor; p.Native.Play=flying.Play;
  return p;
}
inline Plan PrepareBarinadeBodyCommand(const Memory& memory, const Binding& b,
                                      std::uint8_t before, std::uint8_t after) {
  Plan p;
  if (!Bound(memory,b) || b.SpawnId!=186 || b.Params!=0xFFFF ||
      !Equal(memory,b.Actor+0xF90,4,0x395F64) || !Equal(memory,0x58432C,4,b.Play) ||
      !Equal(memory,kBarinadeState,1,before) || after!=static_cast<std::uint8_t>(before+1)) return p;
  p.Result=Status::Ready;
  p.Native=Branch(0x395F64,b,0x395F8C,0x3960A4,0x396110,0x3964B0,0x50);
  p.Native.Reg(10,0); p.Native.ReturnAt=0x3964D0;
  return p;
}
struct AcceptedFact {
  Family Kind=Family::Inert; HookKind Event=HookKind::Damage;
  std::uint32_t Pc=0, SourceActor=0, OwnerActor=0;
  std::uint16_t Amount=0, NativeFloor=0;
  BarinadePhase PhaseBefore;
  BarinadePhase PhaseAfter;
  std::uint8_t CommandBefore=0, CommandAfter=0;
};
inline bool CaptureAccepted(const Memory& memory, const Binding& source, std::uint32_t pc,
                            std::span<const std::uint32_t,16> r, std::uint32_t cpsr,
                            bool replaying, AcceptedFact& fact) {
  if (replaying || !Bound(memory,source)) return false;
  const DamageHook* hook=nullptr;
  for (const auto& candidate:kAcceptedHooks) if (candidate.Pc==pc) { hook=&candidate; break; }
  if (hook==nullptr || hook->Kind!=FindProfile(source.SpawnId,source.ProfileAddress)->Kind) return false;
  const bool z=(cpsr&0x40000000U)!=0, le=z||(((cpsr>>31U)^(cpsr>>28U))&1U)!=0;
  if ((pc==0x20AA94 && z) || (pc==0x29E878 && z) ||
      ((pc==0x1EC948 || pc==0x20A860) && !le)) return false;
  const auto actor=r[hook->ActorReg];
  if (actor!=source.Actor && !(source.SpawnId==162 && Equal(memory,source.Actor+0x124,4,actor))) return false;
  std::uint32_t amount=hook->ConstantAmount;
  if (hook->Event==HookKind::FloorBarrier) {
    fact={hook->Kind,hook->Event,pc,source.Actor,actor,0,static_cast<std::uint16_t>(amount),{}};
    return true;
  }
  if (hook->Event==HookKind::ForceZero) {
    if (!memory.Get(actor+0x764,2,amount)) return false;
    if (amount>=0x8000U) return false;
  } else if (pc==0x1EC94C) amount=(r[7]&0x1000U)!=0 ? 4U : 2U;
  else if (hook->StackOffset!=0) {
    if (!memory.Get(r[13]+hook->StackOffset,4,amount)) return false;
  } else if (hook->AmountReg!=255) amount=r[hook->AmountReg];
  else if (amount==0 && !memory.Get(actor+0xB8,1,amount)) return false;
  if (amount>255U || (amount==0 && pc!=0x396E2C)) return false;
  fact={hook->Kind,hook->Event,pc,source.Actor,actor,static_cast<std::uint16_t>(amount),0,{}};
  if (hook->Kind==Family::Barinade) {
    if (!ReadBarinadePhase(memory,fact.PhaseBefore)) return false;
    if (amount==0) fact.Event=HookKind::PhaseTransition;
    fact.PhaseAfter=fact.PhaseBefore;
    if (pc==0x396E2C) {
      auto slot=SignedByte(static_cast<std::uint32_t>(fact.PhaseBefore.Slot)-amount);
      if (slot<=0) { ++fact.PhaseAfter.Stage; slot=SignedByte(static_cast<std::uint32_t>(slot+3)); }
      fact.PhaseAfter.Slot=static_cast<std::int16_t>(slot);
    } else if (pc==0x3969D4) fact.PhaseAfter.Slot=4;
    else if (pc==0x3960AC) {
      std::uint32_t before=0;
      if (!memory.Get(kBarinadeState,1,before)) return false;
      fact.CommandBefore=static_cast<std::uint8_t>(before);
      fact.CommandAfter=static_cast<std::uint8_t>(r[0]);
    }
  }
  return true;
}

} // namespace Oot3dNativeGame::CopiedEnemyHits::BossNative
