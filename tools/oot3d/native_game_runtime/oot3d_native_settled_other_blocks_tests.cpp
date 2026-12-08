#include "oot3d_native_settled_other_blocks.h"
#include "oot3d_lan_settled_blocks.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace {
namespace Other = Oot3dNativeGame::LanSettledOtherBlocks;
namespace Shared = Oot3dNativeGame::LanSettledBlocks;
int gFailures = 0;
void Expect(bool condition, const char *message) {
  if (!condition) { std::fprintf(stderr,"FAIL: %s\n",message); ++gFailures; }
}
constexpr std::uint32_t kPlay=0x1000U, kActor=0x9000U, kPlayer=0xC000U, kRider=0xF000U;
constexpr std::uint32_t kHandle=0x16000U, kHeader=0x17000U, kGeometry=0x18000U, kProgress=0x19000U;
constexpr std::uint32_t kSlot=4U, kContext=kPlay+0xAE8U, kRecord=kContext+kSlot*0x6CU;
std::uint32_t Bits(float value) { return std::bit_cast<std::uint32_t>(value); }
struct Memory {
  std::array<std::uint8_t,0x22000> Bytes{};
  std::uint32_t ReadOnly=UINT32_MAX, FailOnce=UINT32_MAX;
  unsigned Writes=0U;
  bool IsWritable(std::uint32_t at, std::uint32_t size) const {
    return at<=Bytes.size() && size<=Bytes.size()-at && !(at<=ReadOnly && ReadOnly-at<size);
  }
  bool Read8(std::uint32_t at,std::uint8_t *value) {
    if (at>=Bytes.size()) return false; *value=Bytes[at]; return true;
  }
  bool Read16(std::uint32_t at,std::uint16_t *value) {
    if (at>Bytes.size()-2U) return false;
    *value=static_cast<std::uint16_t>(Bytes[at] | (std::uint16_t(Bytes[at+1U])<<8U)); return true;
  }
  bool Read32(std::uint32_t at,std::uint32_t *value) {
    if (at>Bytes.size()-4U) return false;
    *value=0U; for (unsigned byte=0U;byte<4U;++byte) *value|=std::uint32_t(Bytes[at+byte])<<(8U*byte); return true;
  }
  bool Write8(std::uint32_t at,std::uint8_t value) {
    if (!IsWritable(at,1U)) return false;
    if (at==FailOnce) { FailOnce=UINT32_MAX; return false; }
    ++Writes; Bytes[at]=value; return true;
  }
  bool Write16(std::uint32_t at,std::uint16_t value) {
    if (!IsWritable(at,2U)) return false;
    if (at==FailOnce) { FailOnce=UINT32_MAX; return false; }
    ++Writes; for(unsigned byte=0U;byte<2U;++byte) Bytes[at+byte]=static_cast<std::uint8_t>(value>>(8U*byte)); return true;
  }
  bool Write32(std::uint32_t at,std::uint32_t value) {
    if (!IsWritable(at,4U)) return false;
    if (at==FailOnce) { FailOnce=UINT32_MAX; return false; }
    ++Writes; for(unsigned byte=0U;byte<4U;++byte) Bytes[at+byte]=static_cast<std::uint8_t>(value>>(8U*byte)); return true;
  }
  std::uint32_t U32(std::uint32_t at) { std::uint32_t value=0U; Read32(at,&value); return value; }
  std::uint16_t U16(std::uint32_t at) { std::uint16_t value=0U; Read16(at,&value); return value; }
  float F32(std::uint32_t at) { return std::bit_cast<float>(U32(at)); }
};

// Deterministic native consumer model: actor matrix -> triangle vertices ->
// plane and lookup membership -> floor query, plus receiver model matrix.
// Lifecycle continuations implement the observed native writes/effects. The
// test validates resulting consumers, not source strings or call counts alone.
struct Native {
  Memory &Mem;
  std::vector<std::uint32_t> Calls;
  std::uint32_t FailPcOnce=0U, FailPcAlways=0U;
  bool DirtyNeverCompletes=false, WrongRenderOnce=false;
  unsigned CameraStarts=0U, NativeSwitchClears=0U;
  std::array<float,12> Matrix{};
  void Build() {
    constexpr float radians=6.2831853071795864769F/65536.0F;
    const float x=static_cast<std::int16_t>(Mem.U16(kActor+0xBCU))*radians;
    const float y=static_cast<std::int16_t>(Mem.U16(kActor+0xBEU))*radians;
    const float z=static_cast<std::int16_t>(Mem.U16(kActor+0xC0U))*radians;
    const float sx=std::sin(x),cx=std::cos(x),sy=std::sin(y),cy=std::cos(y),sz=std::sin(z),cz=std::cos(z);
    Matrix={cy*cz+sy*sx*sz,-cy*sz+sy*sx*cz,sy*cx,Mem.F32(kActor+0x28U),
            cx*sz,cx*cz,-sx,Mem.F32(kActor+0x2CU)+Mem.F32(kActor+0xC4U)*Mem.F32(kActor+0x58U),
            -sy*cz+cy*sx*sz,sy*sz+cy*sx*cz,cy*cx,Mem.F32(kActor+0x30U)};
    for(unsigned row=0U;row<3U;++row) for(unsigned column=0U;column<3U;++column)
      Matrix[row*4U+column]*=Mem.F32(kActor+0x54U+column*4U);
    for(unsigned word=0U;word<12U;++word) Mem.Write32(kActor+0x148U+word*4U,Bits(Matrix[word]));
  }
  std::array<float,3> Point(const std::array<float,3> &point) const {
    std::array<float,3> result{};
    for(unsigned axis=0U;axis<3U;++axis)
      result[axis]=Matrix[axis*4U+3U]+Matrix[axis*4U]*point[0]+Matrix[axis*4U+1U]*point[1]+Matrix[axis*4U+2U]*point[2];
    return result;
  }
  void Rebuild() {
    Build();
    for(unsigned axis=0U;axis<3U;++axis) {
      Mem.Write32(kRecord+0x38U+axis*4U,Mem.U32(kActor+0x54U+axis*4U));
      Mem.Write16(kRecord+0x44U+axis*2U,Mem.U16(kActor+0xBCU+axis*2U));
      Mem.Write32(kRecord+0x4CU+axis*4U,Bits(Matrix[axis*4U+3U]));
    }
    constexpr std::array<std::array<float,3>,3> local{{{0,10,0},{0,10,8},{8,10,0}}};
    std::array<std::array<float,3>,3> vertices{};
    for(unsigned vertex=0U;vertex<3U;++vertex) {
      vertices[vertex]=Point(local[vertex]);
      for(unsigned axis=0U;axis<3U;++axis) Mem.Write32(kGeometry+vertex*12U+axis*4U,Bits(vertices[vertex][axis]));
    }
    std::array<float,3> a{},b{};
    for(unsigned axis=0U;axis<3U;++axis) { a[axis]=vertices[1][axis]-vertices[0][axis]; b[axis]=vertices[2][axis]-vertices[0][axis]; }
    const std::array<float,3> normal{a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
    float distance=0.0F;
    for(unsigned axis=0U;axis<3U;++axis) { Mem.Write32(kGeometry+0x40U+axis*4U,Bits(normal[axis])); distance-=normal[axis]*vertices[0][axis]; }
    Mem.Write32(kGeometry+0x4CU,Bits(distance));
    Mem.Write32(kGeometry+0x60U,kGeometry);
    Mem.Write8(kContext,DirtyNeverCompletes?1U:0U);
  }
  float FloorAtCentroid() {
    if (Mem.U32(kGeometry+0x60U)!=kGeometry) return NAN;
    float x=0.0F,z=0.0F;
    for(unsigned vertex=0U;vertex<3U;++vertex) { x+=Mem.F32(kGeometry+vertex*12U)/3.0F; z+=Mem.F32(kGeometry+vertex*12U+8U)/3.0F; }
    return -(Mem.F32(kGeometry+0x4CU)+Mem.F32(kGeometry+0x40U)*x+Mem.F32(kGeometry+0x48U)*z)/Mem.F32(kGeometry+0x44U);
  }
  bool operator()(std::uint32_t pc,std::uint32_t a,std::uint32_t b) {
    Calls.push_back(pc);
    if (pc==FailPcAlways) return false;
    if (pc==FailPcOnce) { FailPcOnce=0U; return false; }
    if (pc==Other::kHsRise) {
      if (a!=kActor || b!=kPlay || Mem.F32(kActor+0x2CU)!=Mem.F32(kActor+0xCU)) return false;
      Mem.Write32(kActor+0x64U,Bits(0.8F));
      Mem.Write32(kActor+0x1BCU,0U);
      Mem.Write32(kActor+4U,Mem.U32(kActor+4U)&~0x10U); return true;
    }
    if (pc==Other::kHasiStart) {
      if (a!=kActor || b!=kPlay || Mem.U32(kActor+0x1BCU)!=Other::kHasiWait || Mem.U16(kActor+0x1C4U)!=0U) return false;
      ++CameraStarts;
      Mem.Write16(kActor+0x1C4U,390U);
      Mem.Write32(kActor+0x140U,Other::kHasi.Draw);
      Mem.Write32(kActor+0x1BCU,Other::kHasiMove); return true;
    }
    if (pc==Other::kHasiFinish) {
      if (a!=kActor || b!=kPlay || Mem.F32(kActor+0x2CU)!=Mem.F32(kActor+0xCU)) return false;
      Mem.Write16(kActor+0x1C4U,0U);
      ++NativeSwitchClears;
      Mem.Write32(kProgress,Mem.U32(kProgress)&~(1U<<3U));
      Mem.Write32(kActor+0x140U,0U);
      Mem.Write32(kActor+0x1BCU,Other::kHasiWait); return true;
    }
    if (pc==Other::kHasiTopEffects) {
      if (a!=kActor || b!=Mem.U16(kActor+0x1C4U)) return false;
      Mem.Write32(kActor+4U,(Mem.U32(kActor+4U)&~0x380000U)|0x10000000U);
      Mem.Write32(kActor+0x24U,b<40U?3U:b<100U?2U:1U); return true;
    }
    if (pc==Other::kDynaRebuild) {
      if (a!=kPlay || b!=kContext || (Mem.Bytes[kContext]&1U)==0U) return false;
      Rebuild(); return true;
    }
    if (pc==Other::kMatrixBuild) { if(a!=kActor || b!=kPlay) return false; Build(); return true; }
    if (pc==Other::kModelMatrix) {
      if(a!=kHandle || b!=kActor+0x148U) return false;
      for(unsigned word=0U;word<12U;++word) Mem.Write32(kHandle+0x7CU+word*4U,Mem.U32(b+word*4U));
      if (WrongRenderOnce) { WrongRenderOnce=false; Mem.Write32(kHandle+0x88U,Bits(9999.0F)); }
      return true;
    }
    return false;
  }
};
struct Fixture {
  Memory Mem;
  Shared::Actor Actor;
  Native Guest{Mem};
  bool Hasi;
  Fixture(bool hasi=false,std::uint16_t hsParams=0x0301U):Hasi(hasi) {
    const auto &family=hasi?Other::kHasi:Other::kHs;
    Actor.Address=kActor; Actor.Collision=kSlot;
    Actor.Observed.Generation=7U;
    auto &spawn=Actor.Observed.Identity.Spawn;
    Actor.Observed.Identity.Index=9U;
    spawn.Id=family.Id; spawn.Params=hasi?0x0302U:hsParams;
    spawn.Position={100,300,-200}; spawn.Rotation={0,16384,0};
    Mem.Write16(kActor,family.Id);
    Mem.Write16(kActor+0x1CU,hasi?2U:hsParams);
    Mem.Write32(kActor+0x138U,family.Destroy);
    Mem.Write32(kActor+0x13CU,family.Update);
    Mem.Write32(kActor+0x140U,hasi?0U:family.Draw);
    Mem.Write32(kActor+0x1BCU,hasi?Other::kHasiWait:Other::kHsWait);
    Mem.Write32(kActor+0x1C0U,kHandle);
    Mem.Write8(kActor+0x1C8U,3U);
    Mem.Write32(kActor+4U,0x80000010U);
    Mem.Write32(kActor+0xC4U,Bits(2.0F));
    for(unsigned axis=0U;axis<3U;++axis) {
      Mem.Write32(kActor+8U+axis*4U,Bits(float(spawn.Position[axis])));
      Mem.Write16(kActor+0x14U+axis*2U,static_cast<std::uint16_t>(spawn.Rotation[axis]));
      Mem.Write16(kActor+0xBCU+axis*2U,static_cast<std::uint16_t>(spawn.Rotation[axis]));
      Mem.Write16(kActor+0x34U+axis*2U,static_cast<std::uint16_t>(spawn.Rotation[axis]));
      Mem.Write32(kActor+0x54U+axis*4U,Bits(axis==0U?0.5F:axis==1U?1.25F:1.5F));
      const float position=float(spawn.Position[axis])-(axis==1U && !hasi?105.0F:0.0F);
      Mem.Write32(kActor+0x28U+axis*4U,Bits(position));
      Mem.Write32(kActor+0x108U+axis*4U,Bits(position));
    }
    Mem.Write32(kPlay+0x20ACU,kPlayer);
    Mem.Write8(kPlayer+0x81U,50U);
    Mem.Write8(kActor+0x81U,50U);
    Mem.Write32(kPlay+0x209CU,kActor);
    Mem.Write32(kActor+0x130U,kPlayer);
    Mem.Write32(kActor+0x1A4U,kSlot);
    Mem.Write32(kRecord+4U,kActor); Mem.Write32(kRecord+8U,kHeader);
    Mem.Write16(kContext+0x151CU+kSlot*2U,1U);
    Mem.Write32(kProgress,0x5A5AFFFFU);
    Guest.Rebuild(); Guest(Other::kModelMatrix,kHandle,kActor+0x148U);
    for(unsigned axis=0U;axis<3U;++axis) {
      Mem.Write32(kRecord+0x2CU+axis*4U,Mem.U32(kRecord+0x4CU+axis*4U));
      Mem.Write32(kRecord+0x18U+axis*4U,Mem.U32(kRecord+0x38U+axis*4U));
      Mem.Write16(kRecord+0x24U+axis*2U,Mem.U16(kRecord+0x44U+axis*2U));
    }
    Expect(Other::Observe(Mem,kPlay,Actor),"fixture observes genuine native endpoint");
    Mem.Writes=0U; Guest.Calls.clear();
  }
  Shared::State Raised() const {
    auto state=Actor.Observed; state.Lifecycle=Other::kRaised; ++state.Revision;
    state.Value.Position[1]=Bits(float(state.Identity.Spawn.Position[1])+(Hasi?120.0F:0.0F)); return state;
  }
  Shared::State Bottom() const {
    auto state=Actor.Observed; state.Lifecycle=Other::kInitial; ++state.Revision;
    state.Value.Position[1]=Bits(float(state.Identity.Spawn.Position[1])-(Hasi?0.0F:105.0F)); return state;
  }
  void ExpectGeometry(float worldY,const char *message) {
    Expect(std::abs(Guest.FloorAtCentroid()-(worldY+15.0F))<0.001F,message);
    Expect(Mem.F32(kHandle+0x98U)==worldY+2.5F,"model consumes shape-offset translated endpoint");
    for(unsigned axis=0U;axis<3U;++axis) {
      Expect(Mem.U32(kRecord+0x2CU+axis*4U)==Mem.U32(kRecord+0x4CU+axis*4U),"previous collision position rebases without rider delta");
      Expect(Mem.U32(kRecord+0x18U+axis*4U)==Mem.U32(kRecord+0x38U+axis*4U),"previous collision scale remains receiver-owned");
      Expect(Mem.U16(kRecord+0x24U+axis*2U)==Mem.U16(kRecord+0x44U+axis*2U),"previous collision rotation rebases");
    }
    Expect(Mem.U32(kRecord+4U)==kActor && Mem.U32(kRecord+8U)==kHeader,"receiver collision ownership stays native");
    Expect(Mem.U32(kActor+0x1C0U)==kHandle && Mem.Bytes[kHandle+0xACU]==1U,"receiver model ownership and dirty consumer survive");
  }
};
void Classifications() {
  Expect(Other::Classifier(0x50U)==&Other::kHasi && Other::kHasi.Record==0x514160U,"native record derives YdanHasi ID50");
  Expect(Other::Supported(0x12DU,0x0321U),"hookshot block with native ice child retains supported identity");
  Expect(!Other::Supported(0x12DU,0U) && !Other::Supported(0x12DU,2U),"static hookshot variants aren't fake movement consumers");
  Expect(Other::Supported(0x50U,0x0302U) && !Other::Supported(0x50U,0U) && !Other::Supported(0x50U,1U),"only genuine timed platform endpoint is supported");
  for(auto id:std::array<std::uint16_t,4>{0xD1U,0x1D1U,0x1D6U,0x139U}) Expect(!Other::Supported(id,0U),"continuous/song/sensor classifications stay outside physical settlement");
  Expect(Other::IdleFor(0x12DU,0U) && !Other::Idle(0U) && !Other::IdleFor(0x50U,0U),"null idle is actor-aware only");
}
void HookshotRise() {
  Fixture f;
  const auto originalProgress=f.Mem.U32(kProgress);
  auto raised=f.Raised();
  Expect(Other::ValidState(raised),"finite hookshot endpoint validates");
  Expect(Other::Apply(f.Mem,kPlay,f.Actor,raised,f.Guest),"cross-world finite rise applies with native completion");
  Expect(f.Actor.Action==0U && (f.Mem.U32(kActor+4U)&0x10U)==0U,"native null action and runtime flag complete terminal rise");
  Expect(f.Actor.Observed==raised && f.Mem.U32(kProgress)==originalProgress,"endpoint revision applies without switch/progression authority");
  f.ExpectGeometry(300.0F,"native triangle and plane move 105 units to terminal height");
  Expect(!Other::AllowsTransition(raised,f.Bottom()),"terminal hookshot rise cannot reset without generation");
  const auto calls=f.Guest.Calls.size();
  Expect(!Other::Apply(f.Mem,kPlay,f.Actor,f.Bottom(),f.Guest) && f.Guest.Calls.size()==calls,"terminal regression has no native effects");
}
void SourceAndSafety() {
  Fixture f(false,0x0321U);
  f.Mem.Write8(kActor+0x1B8U,1U);
  Expect(Other::Observe(f.Mem,kPlay,f.Actor),"native source settlement observes with a local rider contact");
  const auto writes=f.Mem.Writes;
  Expect(!Other::Apply(f.Mem,kPlay,f.Actor,f.Raised(),f.Guest) && f.Mem.Writes==writes,"receiver contact defers without writes");
  f.Mem.Write8(kActor+0x1B8U,0U); f.Mem.Write32(kActor+0x128U,kRider);
  Expect(!Other::Safe(f.Mem,kPlay,f.Actor),"native frozen ice child is never transported or melted");
  f.Mem.Write32(kActor+0x128U,0U); f.Mem.Write16(kActor+0x118U,40U);
  Expect(!Other::Safe(f.Mem,kPlay,f.Actor),"residual native freeze timer defers");
  f.Mem.Write16(kActor+0x118U,0U);
  f.Mem.Write32(kPlayer+0x130U,kRider); f.Mem.Write8(kRider+0x81U,kSlot);
  Expect(!Other::Safe(f.Mem,kPlay,f.Actor),"all actor categories' floor byte detects non-Link rider");
  f.Mem.Write8(kRider+0x81U,50U); f.Mem.Write32(kRider+0x130U,kRider);
  Expect(!Other::Safe(f.Mem,kPlay,f.Actor),"cyclic native actor list fails closed");
  f.Mem.Write32(kRider+0x130U,0U);
  Expect(Other::Apply(f.Mem,kPlay,f.Actor,f.Raised(),f.Guest),"native child removal and contact release allow real endpoint");
}
void TimedPlatform() {
  Fixture f(true);
  const auto initialProgress=f.Mem.U32(kProgress);
  const auto upperCounter=0x1234U;
  f.Mem.Write16(kActor+0x1C6U,upperCounter);
  auto raised=f.Raised();
  Expect(Other::Apply(f.Mem,kPlay,f.Actor,raised,f.Guest),"canonical top initializes real native lifecycle without local trigger");
  Expect(f.Guest.CameraStarts==1U && f.Mem.U16(kActor+0x1C4U)==390U && f.Mem.U16(kActor+0x1C6U)==upperCounter,"native local timer initializes, unshared phase counter survives");
  Expect(f.Mem.U32(kProgress)==initialProgress && f.Actor.Action==Other::kHasiMove,"start does not force switch and top retains genuine native PC");
  Expect(Other::MovingFor(Other::kHasi.Id,f.Actor.Action) && Other::IsSettled(f.Mem,kPlay,f.Actor),"same action PC conditionally observes true top wait");
  f.ExpectGeometry(420.0F,"native platform triangle and plane settle at home+120");
  f.Mem.Write16(kActor+0x1C4U,85U);
  raised.Revision=2U;
  Expect(Other::Apply(f.Mem,kPlay,f.Actor,raised,f.Guest),"same top canonical receipt reconciles native geometry");
  Expect(f.Mem.U16(kActor+0x1C4U)==85U && f.Guest.CameraStarts==1U && f.Mem.U32(kActor+0x24U)==2U,"same top preserves local timer and native timer-based drawing");
  f.Mem.Write32(kActor+0x2CU,Bits(417.0F));
  Expect(!Other::Observe(f.Mem,kPlay,f.Actor),"same-PC rising pose isn't falsely settled");
  f.Mem.Write32(kActor+0x2CU,Bits(420.0F)); f.Mem.Write16(kActor+0x1C4U,1U);
  Expect(!Other::Observe(f.Mem,kPlay,f.Actor),"last timer tick is impending descent, not stable top wait");
  f.Mem.Write16(kActor+0x1C4U,85U);
  auto bottom=f.Bottom();
  Expect(Other::AllowsTransition(raised,bottom),"timed platform can genuinely lower in same incarnation");
  Expect(Other::Apply(f.Mem,kPlay,f.Actor,bottom,f.Guest),"cross-world bottom completes proper native reset");
  Expect(f.Guest.NativeSwitchClears==1U && f.Mem.U16(kActor+0x1C4U)==0U && f.Mem.U32(kActor+0x140U)==0U && f.Actor.Action==Other::kHasiWait,"native finish resets timer/draw/action and clears own switch");
  Expect(f.Mem.U32(kProgress)==(initialProgress&~(1U<<3U)),"native finish touches only its original local switch");
  f.ExpectGeometry(300.0F,"native lowering reconciles retained bottom collision even with hidden draw");
  Expect(Other::Apply(f.Mem,kPlay,f.Actor,f.Raised(),f.Guest) && f.Guest.CameraStarts==2U,"next genuine native rise works in same generation");
}
void ValidationAndRepair() {
  Fixture f;
  auto invalid=f.Raised(); invalid.Value.Position[0]=Bits(101.0F);
  Expect(!Other::ValidState(invalid) && !Other::Apply(f.Mem,kPlay,f.Actor,invalid,f.Guest),"out-of-graph finite coordinate is rejected");
  invalid=f.Raised(); ++invalid.Value.Rotation[1];
  Expect(!Other::ValidState(invalid),"packets cannot change static native shape yaw");
  invalid=f.Raised(); ++invalid.Generation;
  Expect(!Other::Apply(f.Mem,kPlay,f.Actor,invalid,f.Guest),"generation mismatch rejects reused actor pointer");
  f.Mem.ReadOnly=kHandle+0x7CU;
  Expect(!Other::Apply(f.Mem,kPlay,f.Actor,f.Raised(),f.Guest) && f.Guest.Calls.empty(),"consumer memory is preflighted before native transition");
  f.Mem.ReadOnly=UINT32_MAX;
  const auto before=f.Actor.Observed;
  f.Guest.WrongRenderOnce=true;
  Expect(!Other::Apply(f.Mem,kPlay,f.Actor,f.Raised(),f.Guest),"partial model consumer failure repairs rather than claiming cosmetic success");
  Expect(f.Actor.Observed==before && f.Mem.F32(kActor+0x2CU)==195.0F && f.Actor.Action==Other::kHsWait,"repair restores native endpoint and action");
  f.ExpectGeometry(195.0F,"repair rebuilds vertices/plane/query and renderer at old endpoint");
  f.Mem.FailOnce=kActor+0x2CU;
  Expect(!Other::Apply(f.Mem,kPlay,f.Actor,f.Raised(),f.Guest),"partial guest field failure repairs atomically");
  Expect(f.Actor.Observed==before && f.Mem.U32(kActor+4U)==0x80000010U,"rollback preserves native runtime flags");
  f.Guest.FailPcAlways=Other::kModelMatrix;
  bool fatal=false;
  try { Other::Apply(f.Mem,kPlay,f.Actor,f.Raised(),f.Guest); } catch(const std::runtime_error &) { fatal=true; }
  Expect(fatal,"unrepairable native consumer failure requires guest pause latch");
}
void IrreversibleLifecycleFailure() {
  Fixture f(true);
  f.Guest.FailPcOnce=Other::kDynaRebuild;
  bool fatal=false;
  try { Other::Apply(f.Mem,kPlay,f.Actor,f.Raised(),f.Guest); } catch(const std::runtime_error &) { fatal=true; }
  Expect(fatal && f.Guest.CameraStarts==1U,"geometry failure after real camera initialization cannot fake rollback");
  Fixture g(true);
  Expect(Other::Apply(g.Mem,kPlay,g.Actor,g.Raised(),g.Guest),"native top establishes finish failure fixture");
  g.Guest.FailPcOnce=Other::kModelMatrix; fatal=false;
  try { Other::Apply(g.Mem,kPlay,g.Actor,g.Bottom(),g.Guest); } catch(const std::runtime_error &) { fatal=true; }
  Expect(fatal && g.Guest.NativeSwitchClears==1U,"failure after native switch reset cannot resume partial lifecycle");
  Fixture h;
  h.Guest.DirtyNeverCompletes=true; fatal=false;
  try { Other::Apply(h.Mem,kPlay,h.Actor,h.Raised(),h.Guest); } catch(const std::runtime_error &) { fatal=true; }
  Expect(fatal,"dirty-bit-only native result isn't full collision completion");
}
} // namespace

int main() {
  Classifications(); HookshotRise(); SourceAndSafety(); TimedPlatform(); ValidationAndRepair(); IrreversibleLifecycleFailure();
  if(gFailures==0) std::puts("native settled other block consumer tests passed");
  return gFailures==0?0:1;
}
