// Link ghosts (oot3d_link_ghost.h): the pose capture and its wire form, the
// echo delay, and each native call the runtime issues from its three hooks
// (registers, stack words, the caller restored on the return), on a synthetic
// guest whose native functions the test plays.
#include "oot3d_link_ghost.h"

#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
using namespace Oot3dNativeGame;
using GuestState = oot3d::recomp::a32::GuestState;

constexpr std::uint32_t kPlay = 0x01000000U;
constexpr std::uint32_t kPlayer = 0x01100000U;
constexpr std::uint32_t kActors = 0x01200000U;
constexpr std::uint32_t kModels = 0x01300000U;
constexpr std::uint32_t kPlayerModel = kModels + 0x0000U;
constexpr std::uint32_t kPlayerMeshes = kModels + 0x0100U;
constexpr std::uint32_t kPlayerVisibility = kModels + 0x0200U;
constexpr std::uint32_t kZar = kModels + 0x1000U;
constexpr std::uint32_t kCmb = kModels + 0x1800U;
constexpr std::uint32_t kCmab = kModels + 0x1900U;
constexpr std::uint32_t kGhostModels = kModels + 0x4000U; // 0x400 per ghost
constexpr std::uint32_t kStack = 0x02000000U;
constexpr std::uint32_t kNpcFirst = kPlay + 0x208CU + 0x10U + 8U * 4U;
constexpr std::uint16_t kScene = 0x52U;
constexpr std::uint32_t kMeshCountValue = 40U;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
  }
}

float F(std::uint32_t bits) { return std::bit_cast<float>(bits); }
std::uint32_t B(float value) { return std::bit_cast<std::uint32_t>(value); }

bool SameRegisters(const GuestState &a, const GuestState &b) {
  return a.r == b.r && a.vfp == b.vfp && a.cpsr == b.cpsr && a.thread_pointer == b.thread_pointer;
}

struct Fixture {
  NativeA32Memory Memory;
  LinkGhostRuntime Runtime{Memory};
  std::uint32_t NextActor = kActors;
  std::uint32_t NextModel = kGhostModels;
  std::uint32_t Frame = 0U;

  Fixture() {
    std::string error;
    Require(Memory.MapRegion({"globals", 0x00504000U, 0x1000U, true, false, {}}, &error) &&
                Memory.MapRegion({"actor table", 0x0050C000U, 0x4000U, true, false, {}}, &error) &&
                Memory.MapRegion({"init data", 0x0052E000U, 0x1000U, true, false, {}}, &error) &&
                Memory.MapRegion({"system arena", 0x00565000U, 0x1000U, true, false, {}}, &error) &&
                Memory.MapRegion({"save", 0x00587000U, 0x2000U, true, false, {}}, &error) &&
                Memory.MapRegion({"zelda arena", 0x005A2000U, 0x1000U, true, false, {}}, &error) &&
                Memory.MapRegion({"play", kPlay, 0x10000U, true, false, {}}, &error) &&
                Memory.MapRegion({"player", kPlayer, 0x3000U, true, false, {}}, &error) &&
                Memory.MapRegion({"actors", kActors, 0x10000U, true, false, {}}, &error) &&
                Memory.MapRegion({"models", kModels, 0x8000U, true, false, {}}, &error) &&
                Memory.MapRegion({"stack", kStack - 0x10000U, 0x10000U, true, false, {}}, &error),
            "cannot map the fixture");
    W32(0x005043E0U, kPlay);
    W8(kPlay + 0x100U, 3U);
    W16(kPlay + 0x104U, kScene);
    W8(kPlay + 0x4C30U, 1U);
    W32(kPlay + 0x20ACU, kPlayer);
    W32(0x00587958U + 4U, 0U); // adult
    // EnSda's actor table entry and init data, as in the EUR image.
    W32(0x0050CD84U + 0x13AU * 0x20U + 0x14U, 0x0052EABCU);
    W16(0x0052EABCU, 0x13AU);
    W8(0x0052EABCU + 2U, 9U);
    W32(0x0052EABCU + 4U, 0x30U); // always update, always draw
    W16(0x0052EABCU + 8U, 1U); // gameplay_keep
    W32(0x0052EABCU + 0x0CU, 0x1A4U);
    W32(0x0052EABCU + 0x10U, 0x0018EA04U);
    W32(0x0052EABCU + 0x14U, 0x0018EA08U);
    W32(0x0052EABCU + 0x18U, 0x001DE28CU);
    W32(0x0052EABCU + 0x1CU, 0x001DE288U);
    // Link: id 0, tunic 1, scale 0.01, his model and archive.
    W16(kPlayer, 0U);
    W8(kPlayer + 0x1A4U, 1U);
    for (std::uint32_t axis = 0; axis < 3U; ++axis) W32(kPlayer + 0x54U + 4U * axis, B(0.01F));
    W8(kPlayer + 0x2C8U, 25U);
    W32(kPlayer + 0x2CCU, kPlayer + 0x2D8U);
    W32(kPlayer + 0x254U + 0x28U, kPlayerModel);
    W32(kPlayerModel + 0x14U, kPlayerMeshes);
    W32(kPlayerMeshes + 0x68U, kMeshCountValue);
    W32(kPlayerMeshes + 0x6CU, kPlayerVisibility);
    for (std::uint32_t index = 0; index < kMeshCountValue; ++index) W8(kPlayerVisibility + index, index % 3U == 0U);
    W32(kPlayer + 0x24DCU, kCmb);
    W32(kPlayer + 0x24E0U, kZar);
    W32(kZar + 0x30U, 0U);
    W32(kZar + 0x0CU, kZar + 0x100U);
    W32(kZar + 0x100U, 5U);
    W32(kZar + 0x58U, kZar + 0x200U);
    W32(kZar + 0x200U + 8U, kCmab);
    // One free block in each arena; the Link skeleton counter.
    for (const std::uint32_t arena : {0x005A2E3CU, 0x00565500U}) {
      const std::uint32_t block = arena == 0x005A2E3CU ? 0x005A2100U : 0x00565100U;
      W32(arena, block);
      W16(block, 0x7373U);
      W16(block + 2U, 1U);
      W32(block + 4U, 0x800U);
      W32(block + 8U, 0U);
    }
    SetLink(0);
  }
  void W8(std::uint32_t address, std::uint8_t value) { Require(Memory.Write8(address, value), "write8"); }
  void W16(std::uint32_t address, std::uint16_t value) { Require(Memory.Write16(address, value), "write16"); }
  void W32(std::uint32_t address, std::uint32_t value) { Require(Memory.Write32(address, value), "write32"); }
  std::uint8_t R8(std::uint32_t address) {
    std::uint8_t value = 0U;
    Require(Memory.Read8(address, &value), "read8");
    return value;
  }
  std::uint16_t R16(std::uint32_t address) {
    std::uint16_t value = 0U;
    Require(Memory.Read16(address, &value), "read16");
    return value;
  }
  std::uint32_t R32(std::uint32_t address) {
    std::uint32_t value = 0U;
    Require(Memory.Read32(address, &value), "read32");
    return value;
  }

  // Link at frame `frame`: x = frame, facing yaw 0x4000 (+x), joints tagged.
  void SetLink(std::uint32_t frame) {
    W32(kPlayer + 0x28U, B(static_cast<float>(frame)));
    W32(kPlayer + 0x2CU, B(10.0F));
    W32(kPlayer + 0x30U, B(-20.0F));
    W16(kPlayer + 0xBCU, 0U);
    W16(kPlayer + 0xBEU, 0x4000U);
    W16(kPlayer + 0xC0U, 0U);
    for (std::uint32_t word = 0; word < kLinkGhostJointBytes / 4U; ++word)
      W32(kPlayer + 0x2D8U + 4U * word, frame * 0x10000U + word);
  }

  GuestState Title() const {
    GuestState state;
    state.r[0] = kPlayer;
    state.r[1] = kPlay;
    state.r[4] = 0x44444444U;
    state.r[13] = kStack;
    state.r[14] = 0x001E0000U;
    state.r[15] = kLinkGhostPlayerUpdate;
    state.vfp[0] = B(3.0F);
    state.vfp[5] = B(5.0F);
    state.cpsr = 0x60000010U;
    state.thread_pointer = 0x1FF80000U;
    return state;
  }

  std::optional<std::uint32_t> Execute(std::uint32_t pc, GuestState &state, bool compiled = true) {
    if (!Runtime.ShouldObserve(pc)) return std::nullopt;
    return Runtime.Execute(pc, state, compiled);
  }

  // A native function returning into `hook` with r0 = `result`, the
  // scratch registers clobbered and sp at its arguments.
  static GuestState Returned(GuestState state, std::uint32_t hook, std::uint32_t result) {
    state.r[0] = result;
    state.r[1] = state.r[2] = state.r[3] = state.r[12] = 0xDEADBEEFU;
    state.vfp[0] = state.vfp[1] = 0xDEADBEEFU;
    state.r[15] = hook;
    return state;
  }

  // Actor_Spawn: a zeroed instance at the head of the NPC list.
  std::uint32_t Spawn(std::uint32_t params) {
    const std::uint32_t actor = NextActor;
    NextActor += 0x1000U;
    for (std::uint32_t word = 0; word < 0x1000U / 4U; ++word) W32(actor + 4U * word, 0U);
    W16(actor, 0x13AU);
    W8(actor + 2U, 4U);
    W16(actor + 0x1CU, static_cast<std::uint16_t>(params));
    // Its flags from the init data; Actor_Init's uncull zone.
    W32(actor + 4U, R32(0x0052EABCU + 4U));
    W32(actor + 0xFCU, B(1000.0F));
    W32(actor + 0x100U, B(350.0F));
    W32(actor + 0x104U, B(700.0F));
    W32(actor + 0x13CU, 0x001DE28CU);
    W32(actor + 0x140U, 0x001DE288U);
    // Its model context (Actor_Spawn allocates 0x234 bytes), past the instance.
    W32(actor + 0x178U, actor + 0x800U);
    W32(actor + 0x130U, R32(kNpcFirst));
    W32(kNpcFirst, actor);
    W8(kPlay + 0x208CU + 8U, static_cast<std::uint8_t>(R8(kPlay + 0x208CU + 8U) + 1U));
    return actor;
  }
  // SkelAnime_InitLink: the joint table given (the instance's, +0x84 past the
  // skeleton), 25 limbs, and a model with a material animation and 40 meshes.
  void InitLink(std::uint32_t skel) {
    const std::uint32_t model = NextModel;
    NextModel += 0x400U;
    W8(skel + 0x74U, 25U);
    W32(skel + 0x78U, skel + 0x84U);
    W32(skel + 0x28U, model);
    W32(model + 0x0CU, model + 0x100U);   // material animation
    W32(model + 0x14U, model + 0x200U);   // meshes
    W32(model + 0x200U + 0x68U, kMeshCountValue);
    W32(model + 0x200U + 0x6CU, model + 0x300U);
    for (std::uint32_t index = 0; index < kMeshCountValue; ++index) W8(model + 0x300U + index, 1U);
    W32(model + 0x100U + 0x0CU, B(1.0F)); // playing
    W32(0x0050C060U, R32(0x0050C060U) + 1U);
  }
  void Unlink(std::uint32_t actor) {
    std::uint32_t at = kNpcFirst - 0x130U; // the list head as a "next" field
    while (R32(at + 0x130U) != 0U) {
      if (R32(at + 0x130U) == actor) {
        W32(at + 0x130U, R32(actor + 0x130U));
        return;
      }
      at = R32(at + 0x130U);
    }
  }

  // One Player_Update; with `spawnExpected`, plays Actor_Spawn,
  // SkelAnime_InitLink and MaterialAnimation_Init checking each call.
  // Returns the ghost actor spawned, 0 otherwise.
  std::uint32_t Update(bool spawnExpected, std::uint8_t player = 0U, float expectX = 0.0F,
                       float expectZ = -20.0F) {
    GuestState state = Title();
    const GuestState title = state;
    const auto exit = Execute(kLinkGhostPlayerUpdate, state);
    if (!spawnExpected) {
      Require(!exit && SameRegisters(state, title), "a Player_Update without a call changed the registers");
      return 0U;
    }
    // Actor_Spawn(actorCtx, play, 0x13A, x, y, z, 0, 0, 0, params, 0).
    const std::uint32_t args = kStack - 0x20U;
    Require(exit == 0x003738D0U && state.r[15] == 0x003738D0U && state.r[14] == kLinkGhostPlayerUpdate &&
                state.r[13] == args && state.r[0] == kPlay + 0x208CU && state.r[1] == kPlay &&
                state.r[2] == 0x13AU && state.r[3] == 0U && R32(args) == 0U && R32(args + 4U) == 0U &&
                R32(args + 8U) == (0x4C40U | player) && R32(args + 12U) == 0U && Runtime.Pending(),
            "Actor_Spawn registers or stack words");
    Require(std::fabs(F(state.vfp[0]) - expectX) < 1e-3F && F(state.vfp[1]) == 10.0F &&
                std::fabs(F(state.vfp[2]) - expectZ) < 1e-3F,
            "Actor_Spawn position (s0-s2)");
    Require(R8(0x0052EABCU + 2U) == 4U && R32(0x0052EABCU + 0x0CU) == 0x73CU && R32(0x0052EABCU + 4U) == 0x10U,
            "EnSda's init data was not patched to a culled NPC holding the skeleton");
    const std::uint32_t actor = Spawn(R32(args + 8U));
    state = Returned(state, kLinkGhostPlayerUpdate, actor);
    // SkelAnime_InitLink(skel, zarInfo, play, cmbMan, actor+0x178, 0, 9, joints, 0).
    Require(Execute(kLinkGhostPlayerUpdate, state) == 0x003413ECU && state.r[14] == kLinkGhostPlayerUpdate &&
                state.r[13] == args && state.r[0] == actor + 0x1A4U && state.r[1] == kZar &&
                state.r[2] == kPlay && state.r[3] == kCmb && R32(args) == R32(actor + 0x178U) &&
                R32(args) == actor + 0x800U &&
                R32(args + 4U) == 0U && R32(args + 8U) == 9U && R32(args + 12U) == actor + 0x228U &&
                R32(args + 16U) == 0U,
            "SkelAnime_InitLink registers or stack words");
    Require(R8(actor + 3U) == 0xFFU, "the ghost would despawn on a room change");
    Require(Culled(actor), "the spawned ghost is drawn off screen or has the title's uncull zone");
    InitLink(actor + 0x1A4U);
    state = Returned(state, kLinkGhostPlayerUpdate, 0U);
    // MaterialAnimation_Init(matAnim, ZAR_GetCMABByIndex(zarInfo, 2)).
    const std::uint32_t model = R32(actor + 0x1A4U + 0x28U);
    Require(Execute(kLinkGhostPlayerUpdate, state) == 0x00372D94U && state.r[14] == kLinkGhostPlayerUpdate &&
                state.r[13] == args && state.r[0] == model + 0x100U && state.r[1] == kCmab,
            "MaterialAnimation_Init registers");
    state = Returned(state, kLinkGhostPlayerUpdate, 0U);
    Require(!Execute(kLinkGhostPlayerUpdate, state) && SameRegisters(state, title) && !Runtime.Pending(),
            "the title's registers were not restored after the calls");
    Require(F(R32(model + 0x100U + 0x0CU)) == 0.0F, "the tunic animation still plays");
    return actor;
  }

  // Actor_Draw's callback return for `actor`; whether it drew the ghost.
  bool Draw(std::uint32_t actor) {
    GuestState state = Title();
    state.r[4] = actor;
    state.r[5] = kPlay;
    state.r[15] = kLinkGhostDrawReturn;
    const GuestState caller = state;
    const auto exit = Execute(kLinkGhostDrawReturn, state);
    if (!exit) {
      Require(SameRegisters(state, caller), "a draw return without a call changed the registers");
      return false;
    }
    const std::uint32_t args = kStack - 0x20U;
    Require(exit == 0x0035E240U && state.r[14] == kLinkGhostDrawReturn && state.r[13] == args &&
                state.r[0] == actor + 0x1A4U && state.r[1] == actor + 0x148U && state.r[2] == 0U &&
                state.r[3] == 0U && R32(args) == actor && R32(args + 4U) == 0U,
            "SkelAnime_DrawOpa registers or stack words");
    state = Returned(state, kLinkGhostDrawReturn, 0U);
    Require(!Execute(kLinkGhostDrawReturn, state) && SameRegisters(state, caller),
            "Actor_Draw's registers were not restored after the draw");
    return true;
  }

  // The game deletes `actor`: Actor_Destroy, then the list drops it.
  bool Destroy(std::uint32_t actor) {
    GuestState state = Title();
    state.r[0] = actor;
    state.r[1] = kPlay;
    state.r[15] = kLinkGhostActorDestroy;
    const GuestState caller = state;
    bool freed = false;
    if (const auto exit = Execute(kLinkGhostActorDestroy, state)) {
      Require(exit == 0x00350BE0U && state.r[14] == kLinkGhostActorDestroy && state.r[13] == kStack - 0x20U &&
                  state.r[0] == actor + 0x1A4U,
              "SkelAnime_Free2 registers");
      W32(actor + 0x1A4U + 0x28U, 0U);
      W32(0x0050C060U, R32(0x0050C060U) - 1U);
      state = Returned(state, kLinkGhostActorDestroy, 0U);
      Require(!Execute(kLinkGhostActorDestroy, state) && SameRegisters(state, caller),
              "Actor_Destroy's registers were not restored after the free");
      freed = true;
    } else {
      Require(SameRegisters(state, caller), "a destroy without a call changed the registers");
    }
    Unlink(actor);
    return freed;
  }

  // The ghost's culling: always updated, drawn only in view (no 0x20), and
  // its uncull zone (forward, scale, downward).
  bool Culled(std::uint32_t actor) {
    return R32(actor + 4U) == 0x10U && F(R32(actor + 0xFCU)) == 20000.0F && F(R32(actor + 0x100U)) == 200.0F &&
           F(R32(actor + 0x104U)) == 300.0F;
  }
};

LinkGhostPose PoseAt(Fixture &f, std::uint32_t frame) {
  f.SetLink(frame);
  auto pose = CaptureLinkGhostPose(f.Memory);
  Require(pose.has_value(), "the capture refused gameplay");
  return *pose;
}

void TestCaptureAndWire() {
  Fixture f;
  const LinkGhostPose pose = PoseAt(f, 7U);
  Require(pose.Scene == kScene && pose.Room == 1 && pose.Age == 0U && pose.Position[0] == 7.0F &&
              pose.Position[1] == 10.0F && pose.Rotation[1] == 0x4000 && pose.Tunic == 1,
          "the capture fields");
  std::uint32_t joint = 0U;
  std::memcpy(&joint, pose.Joints.data() + 4U * 3U, 4U);
  Require(joint == 7U * 0x10000U + 3U, "the capture joint table");
  // Mesh groups 0, 3, .. 39 and the adult body (32 + 13, 32 + 14).
  Require(pose.MeshMasks[0] == 0x49249249U && pose.MeshMasks[1] == (0x92U | 0x6000U), "the capture mesh groups");
  // The wire carries a captured-looking joint table: per limb a rotation
  // (rows of a 3x3), a translation (the root's in the world's units, the
  // others bone offsets) and the +0x30 word; one limb scaled.
  LinkGhostPose wire = pose;
  for (std::uint32_t limb = 0; limb < kLinkGhostLimbs; ++limb) {
    const float a = 0.37F * static_cast<float>(limb) - 2.0F, b = 0.21F * static_cast<float>(limb) + 0.5F,
                c = -0.13F * static_cast<float>(limb) + 1.0F;
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b), cc = std::cos(c),
                sc = std::sin(c);
    const float scale = limb == 7U ? 1.25F : 1.0F;
    const std::array<float, 12> matrix{
        scale * cb * cc, scale * (sa * sb * cc - ca * sc), scale * (ca * sb * cc + sa * sc),
        limb == 0U ? 12.5F : 3.0F * static_cast<float>(limb),
        scale * cb * sc, scale * (sa * sb * sc + ca * cc), scale * (ca * sb * sc - sa * cc),
        limb == 0U ? 1040.25F : -1.5F,
        scale * -sb, scale * sa * cb, scale * ca * cb,
        limb == 0U ? -3.75F : 0.0F};
    const std::uint32_t word = 0xABCD0000U | limb;
    std::memcpy(wire.Joints.data() + limb * kLinkGhostJointSize, matrix.data(), sizeof(matrix));
    std::memcpy(wire.Joints.data() + limb * kLinkGhostJointSize + 0x30U, &word, 4U);
  }
  const auto bytes = EncodeLinkGhostPose(wire);
  Require(bytes.size() == kLinkGhostPoseEncodedSize && kLinkGhostPoseEncodedSize == 988U &&
              kLinkGhostPoseEncodedSize <= 1150U && bytes[0] == 'L' && bytes[1] == 'G' && bytes[2] == 2U,
          "the wire size or header");
  const auto decoded = DecodeLinkGhostPose(bytes);
  Require(decoded.has_value() && decoded->Scene == wire.Scene && decoded->Room == wire.Room &&
              decoded->Age == wire.Age && decoded->Position == wire.Position &&
              decoded->Rotation == wire.Rotation && decoded->MeshMasks == wire.MeshMasks &&
              decoded->Tunic == wire.Tunic && decoded->Color == wire.Color,
          "the wire round trip of the pose fields");
  // Rotation elements within one step of 1/32767 of the limb's largest; the
  // translations and the word exact.
  for (std::uint32_t limb = 0; limb < kLinkGhostLimbs; ++limb) {
    std::array<float, 12> sent{}, got{};
    std::uint32_t sentWord = 0U, gotWord = 0U;
    std::memcpy(sent.data(), wire.Joints.data() + limb * kLinkGhostJointSize, sizeof(sent));
    std::memcpy(got.data(), decoded->Joints.data() + limb * kLinkGhostJointSize, sizeof(got));
    std::memcpy(&sentWord, wire.Joints.data() + limb * kLinkGhostJointSize + 0x30U, 4U);
    std::memcpy(&gotWord, decoded->Joints.data() + limb * kLinkGhostJointSize + 0x30U, 4U);
    const float tolerance = (limb == 7U ? 1.25F : 1.0F) / 32767.0F;
    for (std::uint32_t row = 0; row < 3U; ++row) {
      for (std::uint32_t column = 0; column < 3U; ++column)
        Require(std::fabs(sent[row * 4U + column] - got[row * 4U + column]) <= tolerance,
                "a joint rotation element outside the wire tolerance");
      Require(sent[row * 4U + 3U] == got[row * 4U + 3U], "a joint translation changed on the wire");
    }
    Require(sentWord == gotWord, "a joint's +0x30 word changed on the wire");
  }
  auto shortBytes = bytes;
  shortBytes.pop_back();
  auto version = bytes;
  version[2] = 1U;
  auto magic = bytes;
  magic[0] = 'X';
  // A version 1 pose (the raw 1300-byte table, 1338 bytes).
  std::vector<std::uint8_t> versionOne(1338U, 0U);
  versionOne[0] = 'L';
  versionOne[1] = 'G';
  versionOne[2] = 1U;
  Require(!DecodeLinkGhostPose(shortBytes) && !DecodeLinkGhostPose(version) && !DecodeLinkGhostPose(magic) &&
              !DecodeLinkGhostPose(versionOne),
          "the wire accepted a wrong size, version or magic");
  auto badScale = bytes;
  const std::uint32_t nan = 0x7FC00000U;
  std::memcpy(badScale.data() + 38U, &nan, 4U); // the first joint's scale
  Require(!DecodeLinkGhostPose(badScale), "the wire accepted a non-finite joint scale");
  // No pose outside gameplay or in a cutscene.
  f.W32(kPlayer + 0x1710U, 0x20000000U);
  Require(!CaptureLinkGhostPose(f.Memory), "a cutscene pose was captured");
  f.W32(kPlayer + 0x1710U, 0U);
  f.W8(kPlay + 0x100U, 2U);
  Require(!CaptureLinkGhostPose(f.Memory), "a pose was captured outside gameplay");
}

void TestInertWhenOff() {
  Fixture f;
  const std::uint32_t initWord = f.R32(0x0052EABCU + 0x0CU);
  // The first gameplay update looks for loaded ghosts (reads only).
  Require(f.Runtime.ShouldObserve(kLinkGhostPlayerUpdate), "the first update did not look for loaded ghosts");
  for (std::uint32_t frame = 0; frame < 100U; ++frame) {
    f.SetLink(frame);
    f.Update(false);
  }
  Require(!f.Runtime.ShouldObserve(kLinkGhostPlayerUpdate) && !f.Runtime.ShouldObserve(kLinkGhostDrawReturn) &&
              !f.Runtime.ShouldObserve(kLinkGhostActorDestroy),
          "the hooks observe with the echo off and no poses");
  Require(f.R32(kNpcFirst) == 0U && f.R32(0x0052EABCU + 0x0CU) == initWord && f.Runtime.Spawns() == 0U,
          "something was spawned or patched with the echo off");
  GuestState state = f.Title();
  Require(!f.Runtime.Execute(kLinkGhostDrawReturn, state, true) &&
              !f.Runtime.Execute(kLinkGhostActorDestroy, state, true),
          "a draw or destroy hook called with nothing to do");
}

void TestEchoDelayDrawAndFree() {
  Fixture f;
  f.Runtime.SetEchoEnabled(true);
  // 60 frames fill the delay: no ghost.
  for (std::uint32_t frame = 0; frame < kLinkGhostEchoDelay; ++frame) {
    f.SetLink(frame);
    f.Update(false);
  }
  // Frame 60 shows frame 0, 60 units to the right of +x: (0, 10, -20 - 60).
  f.SetLink(kLinkGhostEchoDelay);
  const std::uint32_t ghost = f.Update(true, 0U, 0.0F, -80.0F);
  Require(f.Runtime.Spawns() == 1U && f.Runtime.Inits() == 1U && f.Runtime.GhostActor(0U) == ghost,
          "the echo ghost was not spawned and initialized");
  const auto x = F(f.R32(ghost + 0x28U)), z = F(f.R32(ghost + 0x30U));
  Require(std::fabs(x - 0.0F) < 1e-3F && std::fabs(z - -80.0F) < 1e-3F && f.R16(ghost + 0xBEU) == 0x4000U &&
              f.R32(ghost + 0x228U + 12U) == 3U && F(f.R32(ghost + 0x54U)) == 0.01F,
          "the delayed pose (frame 0) was not written after the init");
  const std::uint32_t model = f.R32(ghost + 0x1A4U + 0x28U);
  Require(f.R8(model + 0x300U + 0U) == 1U && f.R8(model + 0x300U + 1U) == 0U &&
              f.R8(model + 0x300U + 38U) == 0U && f.R8(model + 0x300U + 39U) == 1U &&
              F(f.R32(model + 0x100U + 8U)) == 1.0F,
          "the mesh groups or the tunic frame");
  // The next frame writes frame 1's pose with no call.
  f.SetLink(kLinkGhostEchoDelay + 1U);
  f.Update(false);
  Require(std::fabs(F(f.R32(ghost + 0x28U)) - 1.0F) < 1e-3F && f.R32(ghost + 0x228U) == 0x10000U,
          "the next frame did not write the next delayed pose");
  // Drawn after its draw callback; another actor is not.
  Require(f.Draw(ghost) && f.Runtime.Draws() == 1U && !f.Draw(ghost + 0x10U), "the ghost draw");
  // Not compiled: no call.
  GuestState interpreted = f.Title();
  interpreted.r[4] = ghost;
  Require(!f.Runtime.Execute(kLinkGhostDrawReturn, interpreted, false), "a draw called outside compiled code");
  // A local cutscene hides it.
  f.W32(kPlayer + 0x1710U, 0x20000000U);
  f.SetLink(kLinkGhostEchoDelay + 2U);
  f.Update(false);
  Require(!f.Draw(ghost), "the ghost drew during a cutscene");
  f.W32(kPlayer + 0x1710U, 0U);
  f.SetLink(kLinkGhostEchoDelay + 3U);
  f.Update(false);
  Require(f.Draw(ghost), "the ghost did not draw after the cutscene");
  // The echo off: killed at the next update, freed at its destroy.
  f.Runtime.SetEchoEnabled(false);
  f.Update(false);
  Require(f.R32(ghost + 0x13CU) == 0U && f.R32(ghost + 0x140U) == 0U && f.Runtime.Kills() == 1U,
          "the ghost was not killed with the echo off");
  Require(f.Destroy(ghost) && f.Runtime.Frees() == 1U && f.Runtime.Ghosts() == 0U &&
              f.R32(0x0050C060U) == 0U,
          "the ghost's skeleton was not freed at its destroy");
  Require(!f.Runtime.ShouldObserve(kLinkGhostPlayerUpdate) && !f.Runtime.ShouldObserve(kLinkGhostActorDestroy),
          "the hooks still observe after the ghost went");
  const auto line = f.Runtime.TakeLogLine();
  Require(line.has_value() &&
              line->find("link_ghost: echo=off remotes=0 ghosts=0 spawns=1 inits=1 draws=2 shown=2 frees=1 kills=1 "
                         "adopted=0 failures=0 missed_frees=0 link_skeletons=0 zelda_free=2048 "
                         "system_free=2048") == 0U,
          "the log line");
  Require(!f.Runtime.TakeLogLine(), "the log line repeated with no change");
}

void TestRemoteGates() {
  Fixture f;
  // Another age: no ghost.
  LinkGhostPose pose = PoseAt(f, 5U);
  pose.Age = 1U;
  const std::array<LinkGhostRemote, 1> child{LinkGhostRemote{2U, pose}};
  f.Runtime.SetRemotePoses(child);
  f.Update(false);
  // Same age and scene: player 2's ghost.
  pose.Age = 0U;
  const std::array<LinkGhostRemote, 1> same{LinkGhostRemote{2U, pose}};
  f.Runtime.SetRemotePoses(same);
  const std::uint32_t ghost = f.Update(true, 2U, 5.0F);
  // Known without a pose: kept, hidden.
  const std::array<LinkGhostRemote, 1> idle{LinkGhostRemote{2U, std::nullopt}};
  f.Runtime.SetRemotePoses(idle);
  f.Update(false);
  Require(f.Runtime.Ghosts() == 1U && f.R32(ghost + 0x140U) != 0U && !f.Draw(ghost),
          "a player without a pose lost or drew the ghost");
  // Another scene: killed.
  pose.Scene = kScene + 1;
  const std::array<LinkGhostRemote, 1> away{LinkGhostRemote{2U, pose}};
  f.Runtime.SetRemotePoses(away);
  f.Update(false);
  Require(f.R32(ghost + 0x140U) == 0U && (f.R32(ghost + 4U) & 1U) == 0U, "the ghost in another scene lived");
  Require(f.Destroy(ghost) && f.Runtime.Ghosts() == 0U, "the killed ghost was not freed");
  // The empty list removes every ghost.
  pose.Scene = kScene;
  const std::array<LinkGhostRemote, 1> back{LinkGhostRemote{1U, pose}};
  f.Runtime.SetRemotePoses(back);
  const std::uint32_t again = f.Update(true, 1U, 5.0F);
  f.Runtime.SetRemotePoses({});
  f.Update(false);
  Require(f.R32(again + 0x140U) == 0U && f.Destroy(again) && f.Runtime.Ghosts() == 0U,
          "the empty pose list did not remove the ghost");
  // At most three ghosts.
  std::array<LinkGhostRemote, 4> four{};
  for (std::uint8_t player = 0; player < 4U; ++player) four[player] = {player, pose};
  f.Runtime.SetRemotePoses(four);
  for (std::uint8_t player = 0; player < 3U; ++player) f.Update(true, player, 5.0F);
  f.Update(false);
  Require(f.Runtime.Ghosts() == 3U && f.Runtime.GhostActor(3U) == 0U, "more than three ghosts");
}

void TestStateLoadAdoptAndKill() {
  Fixture f;
  // Loaded memory: initialized ghosts of players 0 (twice) and 2, and an
  // unrelated EnSda.
  const std::uint32_t other = f.Spawn(0x0001U);
  const std::uint32_t two = f.Spawn(0x4C42U);
  f.InitLink(two + 0x1A4U);
  const std::uint32_t duplicate = f.Spawn(0x4C40U);
  f.InitLink(duplicate + 0x1A4U);
  const std::uint32_t zero = f.Spawn(0x4C40U);
  f.InitLink(zero + 0x1A4U);
  f.Runtime.Reset();
  const LinkGhostPose pose = PoseAt(f, 9U);
  const std::array<LinkGhostRemote, 1> remotes{LinkGhostRemote{0U, pose}};
  f.Runtime.SetRemotePoses(remotes);
  f.Update(false);
  // Player 2's is adopted, then killed (no pose for it): its slot stays until
  // the game destroys it.
  Require(f.Runtime.Adopted() == 2U && f.Runtime.GhostActor(0U) == zero && f.Runtime.GhostActor(2U) == two,
          "the loaded ghosts were not adopted by player");
  Require(f.R32(duplicate + 0x140U) == 0U && f.R32(two + 0x140U) == 0U && f.R32(other + 0x140U) != 0U &&
              f.R32(zero + 0x140U) != 0U,
          "the wrong loaded actors were killed");
  Require(std::fabs(F(f.R32(zero + 0x28U)) - 9.0F) < 1e-3F, "the adopted ghost was not posed");
  Require(f.Draw(zero), "the adopted ghost did not draw");
  // Saved before the ghosts culled (EnSda's 0x30 and the title's zone): the
  // adopted ones cull from now on, other actors keep theirs.
  Require(f.Culled(zero) && f.Culled(two), "an adopted ghost is still drawn off screen");
  Require(f.R32(other + 4U) == 0x30U && F(f.R32(other + 0x100U)) == 350.0F && f.R32(duplicate + 4U) == 0x30U,
          "an actor that is not an adopted ghost had its culling changed");
  // The killed ones (one adopted, one never) free their skeletons.
  Require(f.Destroy(duplicate) && f.Destroy(two) && !f.Destroy(other) && f.Runtime.Frees() == 2U,
          "the killed loaded ghosts were not freed");
}

void TestRefusalsAndMismatch() {
  {
    // The actor table no longer names EnSda's init data: never spawn.
    Fixture f;
    f.W32(0x0050CD84U + 0x13AU * 0x20U + 0x14U, 0U);
    const std::array<LinkGhostRemote, 1> remotes{LinkGhostRemote{0U, PoseAt(f, 1U)}};
    f.Runtime.SetRemotePoses(remotes);
    f.Update(false);
    f.Update(false);
    Require(f.Runtime.Failures() == 1U && f.R32(0x0052EABCU + 0x0CU) == 0x1A4U,
            "a foreign actor table was patched");
    Require(f.Runtime.TakeLogLine()->find(" last_failure=init_data") != std::string::npos,
            "the refusal is not in the log line");
  }
  {
    // EnSda's flags are not the image's (nor the patch's): never spawn.
    Fixture f;
    f.W32(0x0052EABCU + 4U, 0x35U);
    const std::array<LinkGhostRemote, 1> remotes{LinkGhostRemote{0U, PoseAt(f, 1U)}};
    f.Runtime.SetRemotePoses(remotes);
    f.Update(false);
    Require(f.Runtime.Failures() == 1U && f.R32(0x0052EABCU + 4U) == 0x35U && f.R8(0x0052EABCU + 2U) == 9U &&
                f.R32(0x0052EABCU + 0x0CU) == 0x1A4U,
            "init data with foreign flags was patched");
  }
  {
    // Outside compiled code: no call.
    Fixture f;
    const std::array<LinkGhostRemote, 1> remotes{LinkGhostRemote{0U, PoseAt(f, 1U)}};
    f.Runtime.SetRemotePoses(remotes);
    GuestState state = f.Title();
    Require(!f.Execute(kLinkGhostPlayerUpdate, state, false) && f.Runtime.Spawns() == 0U,
            "a spawn outside compiled code");
    // A return on another stack is not ours.
    state = f.Title();
    Require(f.Execute(kLinkGhostPlayerUpdate, state).has_value(), "no spawn");
    state.r[13] += 8U;
    bool threw = false;
    try {
      (void)f.Execute(kLinkGhostPlayerUpdate, state);
    } catch (const std::runtime_error &) {
      threw = true;
    }
    Require(threw, "a mismatched return was taken for the call's");
    // A state load drops the call in flight.
    f.Runtime.Reset();
    Require(!f.Runtime.Pending(), "the call survived a state load");
  }
}

// Split screen (logs42): EnSda's always-draw flag drew each player's ghost of
// the other in every step, behind the camera too. The patch changes only the
// init data's category, flags and size; a ghost the title culls skips
// Actor_Draw (no draw hook), and its posed frames still count as shown.
void TestCulling() {
  Fixture f;
  const std::array<LinkGhostRemote, 1> one{LinkGhostRemote{0U, PoseAt(f, 5U)}};
  f.Runtime.SetRemotePoses(one);
  const std::uint32_t ghost = f.Update(true, 0U, 5.0F);
  Require(f.R16(0x0052EABCU) == 0x13AU && f.R16(0x0052EABCU + 8U) == 1U &&
              f.R32(0x0052EABCU + 0x10U) == 0x0018EA04U && f.R32(0x0052EABCU + 0x14U) == 0x0018EA08U &&
              f.R32(0x0052EABCU + 0x18U) == 0x001DE28CU && f.R32(0x0052EABCU + 0x1CU) == 0x001DE288U,
          "the init data patch changed more than the category, flags and size");
  // The in-view bit (0x40) is the title's: the pose writes leave the flags
  // and the zone alone.
  f.W32(ghost + 4U, f.R32(ghost + 4U) | 0x40U);
  f.Update(false);
  Require(f.R32(ghost + 4U) == 0x50U && F(f.R32(ghost + 0x100U)) == 200.0F, "a pose write touched the culling");
  // Culled in that step (no Actor_Draw), drawn in the next.
  f.Update(false);
  Require(f.Runtime.Shown() == 2U && f.Runtime.Draws() == 0U, "the posed frames were not counted as shown");
  Require(f.Draw(ghost) && f.Runtime.Draws() == 1U && f.Runtime.Shown() == 2U, "the ghost in view did not draw");
  // A state saved after the patch (EnSda's init data already 0x10 and 0x73C)
  // loads: the ghost is adopted and the next one spawns.
  f.Runtime.Reset();
  const std::array<LinkGhostRemote, 2> two{LinkGhostRemote{0U, PoseAt(f, 6U)}, LinkGhostRemote{1U, PoseAt(f, 6U)}};
  f.Runtime.SetRemotePoses(two);
  const std::uint32_t second = f.Update(true, 1U, 6.0F);
  Require(f.Runtime.Failures() == 0U && f.Runtime.Adopted() == 1U && f.Runtime.GhostActor(0U) == ghost &&
              f.Runtime.GhostActor(1U) == second,
          "the patched init data was refused after a state load");
  // Three posed frames (the adopted ghost's after the load), one drawn.
  const auto line = f.Runtime.TakeLogLine();
  Require(line && line->find(" draws=1 shown=3 ") != std::string::npos, "the log line lacks the shown frames");
}

// Console crash (NRO aa9632ae): with the echo on, the title demo (scene 0x6B,
// gameMode not 0, Link on Epona in a play state) spawned a ghost.
void TestTitleDemoGate() {
  Fixture f;
  f.W32(0x00587958U + 0x14E4U, 1U); // the title demo
  f.Runtime.SetEchoEnabled(true);
  Require(!CaptureLinkGhostPose(f.Memory), "a pose was captured in the title demo");
  for (std::uint32_t frame = 0; frame < 2U * kLinkGhostEchoDelay; ++frame) {
    f.SetLink(frame);
    f.Update(false);
  }
  // A remote pose does not spawn in the demo either.
  f.W32(0x00587958U + 0x14E4U, 0U);
  const std::array<LinkGhostRemote, 1> remote{LinkGhostRemote{1U, PoseAt(f, 0U)}};
  f.W32(0x00587958U + 0x14E4U, 1U);
  f.Runtime.SetEchoEnabled(false);
  f.Runtime.SetRemotePoses(remote);
  f.Update(false);
  Require(f.Runtime.Spawns() == 0U && f.R32(kNpcFirst) == 0U && f.R32(0x0052EABCU + 0x0CU) == 0x1A4U,
          "a ghost was spawned or the init data patched in the title demo");
  // Gameplay spawns it; the demo starting kills it.
  f.W32(0x00587958U + 0x14E4U, 0U);
  const std::uint32_t ghost = f.Update(true, 1U, 0.0F);
  f.W32(0x00587958U + 0x14E4U, 1U);
  f.Update(false);
  Require(f.R32(ghost + 0x140U) == 0U && !f.Draw(ghost) && f.Destroy(ghost) && f.Runtime.Ghosts() == 0U,
          "the ghost outlived the switch to the title demo");
}

// The init must leave the skeleton the draw needs; else no draw, killed.
void TestSkeletonRefused() {
  Fixture f;
  const std::array<LinkGhostRemote, 1> remotes{LinkGhostRemote{0U, PoseAt(f, 2U)}};
  f.Runtime.SetRemotePoses(remotes);
  const std::uint32_t ghost = f.Update(true, 0U, 2.0F);
  f.Update(false); // the next frame shows it
  Require(f.Draw(ghost), "the ghost did not draw");
  // Its joint table moved (e.g. a skeleton not made from ours).
  f.W32(ghost + 0x1A4U + 0x78U, 0x01234560U);
  f.Update(false);
  Require(!f.Draw(ghost) && f.R32(ghost + 0x140U) == 0U && f.Runtime.Failures() == 1U &&
              std::string(f.Runtime.LastFailure()) == "joint_table",
          "a skeleton with another joint table was drawn");
  Require(f.Runtime.TakeLogLine()->find(" last_failure=joint_table") != std::string::npos,
          "the refusal is not in the log line");
  Require(f.Destroy(ghost), "the refused ghost was not freed");
  // No model context: no init.
  const std::uint32_t next = f.NextActor;
  GuestState state = f.Title();
  Require(f.Execute(kLinkGhostPlayerUpdate, state) == 0x003738D0U, "no respawn");
  const std::uint32_t actor = f.Spawn(f.R32(kStack - 0x20U + 8U));
  Require(actor == next, "fixture spawn");
  f.W32(actor + 0x178U, 0U);
  state = Fixture::Returned(state, kLinkGhostPlayerUpdate, actor);
  Require(!f.Execute(kLinkGhostPlayerUpdate, state) && SameRegisters(state, f.Title()) &&
              std::string(f.Runtime.LastFailure()) == "model_context",
          "a skeleton was made without a model context");
}

// Tunic colours (oot3d_tunic_colors.h): the archive's palette at kCmab (the
// fixture's cmabMan) with three 64-block ETC1 textures in the linear heap,
// and a Link instance's materials listing it.
constexpr std::uint32_t kLinear = 0x14000000U;
constexpr std::uint32_t kCmabFile = kModels + 0x2000U;
constexpr std::uint32_t kPaletteKeys = kModels + 0x2100U;
constexpr std::uint32_t kPaletteValues = kModels + 0x2110U;
constexpr std::uint32_t kTunicTextures = kLinear + 0x8000U;
constexpr std::uint32_t kTunicBytes = 0x200U;
constexpr std::uint32_t kPaletteBlockBytes = 0x80U + 3U * kTunicBytes;

void TunicArchive(Fixture &f) {
  std::string error;
  Require(f.Memory.MapRegion({"linear", kLinear, 0x10000U, true, false, {}}, &error), "cannot map the linear heap");
  f.W32(kCmab, kCmabFile);
  f.W32(kCmab + 0x10U, 3U);
  f.W32(kCmab + 0x14U, kPaletteKeys);
  f.W32(kCmab + 0x18U, kPaletteValues);
  // link_body.cmab's layout: the table at +0x20, its tracks at +0x34 and
  // textures at +0x7C; one texture-palette track on material 1, channel 0.
  f.W32(kCmabFile + 0x14U, 0x20U);
  f.W32(kCmabFile + 0x20U + 0x0CU, 0x14U);
  f.W32(kCmabFile + 0x20U + 0x10U, 0x5CU);
  const std::uint32_t mads = kCmabFile + 0x34U, txpt = kCmabFile + 0x7CU;
  f.W32(mads, 0x7364616DU);
  f.W32(mads + 4U, 1U);
  f.W32(mads + 8U, 0x0CU);
  f.W8(mads + 0x0CU + 4U, 2U);
  f.W32(mads + 0x0CU + 8U, 1U);
  f.W32(mads + 0x0CU + 0x0CU, 0U);
  f.W32(txpt, 0x74707874U);
  f.W32(txpt + 4U, 3U);
  for (std::uint32_t tunic = 0; tunic < 3U; ++tunic) {
    f.W32(txpt + 8U + tunic * 0x18U, kTunicBytes);
    f.W32(txpt + 8U + tunic * 0x18U + 0x0CU, 0x675AU);
    f.W32(kPaletteKeys + 4U * tunic, tunic);
    f.W32(kPaletteValues + 4U * tunic, kTunicTextures + tunic * kTunicBytes);
    // Each tunic's cloth in its hue, the last 16 blocks a belt alike in all.
    for (std::uint32_t block = 0; block < kTunicBytes / 8U; ++block) {
      Etc1Texels texels{};
      for (auto &texel : texels)
        texel = block >= 48U ? Etc1Texel{120, 60, 30}
                : tunic == 0U ? Etc1Texel{10, 105, 15}
                : tunic == 1U ? Etc1Texel{112, 3, 5}
                              : Etc1Texel{5, 26, 110};
      const std::uint64_t encoded = EncodeEtc1Block(texels);
      f.W32(kTunicTextures + tunic * kTunicBytes + 8U * block, static_cast<std::uint32_t>(encoded));
      f.W32(kTunicTextures + tunic * kTunicBytes + 8U * block + 4U, static_cast<std::uint32_t>(encoded >> 32U));
    }
  }
}

// A Link instance listing the palette: `animation` (a MaterialAnimation)
// with its model's materials at `materials`; material 1's address.
std::uint32_t TunicInstance(Fixture &f, std::uint32_t animation, std::uint32_t sub, std::uint32_t materials) {
  f.W32(animation, sub);
  f.W32(animation + 4U, kCmab);
  f.W32(sub + 4U, materials);
  const std::uint32_t material = materials + 0x124U;
  f.W32(material + 0x118U, 3U);
  f.W32(material + 0x11CU, kPaletteKeys);
  f.W32(material + 0x120U, kPaletteValues);
  return material;
}

// One Player_Update that asks the linear heap for a palette block, given
// `block`; the title's registers back after it.
void AllocatePalette(Fixture &f, std::uint32_t block) {
  GuestState state = f.Title();
  const GuestState title = state;
  Require(f.Execute(kLinkGhostPlayerUpdate, state) == 0x002A8BDCU && state.r[0] == 0x10000U &&
              state.r[1] == 0x101U && state.r[2] == 0U && state.r[3] == kPaletteBlockBytes &&
              state.r[14] == kLinkGhostPlayerUpdate && state.r[13] == kStack - 0x20U && f.Runtime.Pending(),
          "the linear allocator's registers");
  state = Fixture::Returned(state, kLinkGhostPlayerUpdate, block);
  Require(!f.Execute(kLinkGhostPlayerUpdate, state) && SameRegisters(state, title) && !f.Runtime.Pending(),
          "the title's registers after the allocation");
}

double MeanChannel(Fixture &f, std::uint32_t texture, std::size_t channel) {
  double sum = 0.0;
  for (std::uint32_t block = 0; block < 48U; ++block) {
    const std::uint64_t raw = f.R32(texture + 8U * block) | std::uint64_t{f.R32(texture + 8U * block + 4U)} << 32U;
    for (const Etc1Texel &texel : DecodeEtc1Block(raw)) sum += texel[channel];
  }
  return sum / (48.0 * 16.0);
}

void TestLocalTunicColors() {
  Fixture f;
  TunicArchive(f);
  const std::uint32_t material =
      TunicInstance(f, kPlayer + kLinkGhostPlayerTunicAnimation, kModels + 0x2800U, kModels + 0x3000U);
  // The game's colours: nothing observed after the first scan, nothing written.
  f.Update(false);
  Require(!f.Runtime.ShouldObserve(kLinkGhostPlayerUpdate) && f.R32(material + 0x120U) == kPaletteValues &&
              f.R8(material + 7U) == 0U,
          "the game's colours touched the material");
  // Kokiri purple: a block first (the archive's textures meanwhile), then
  // the material lists it with the Kokiri texture recoloured.
  constexpr std::uint32_t kBlock = kLinear + 0x1000U;
  f.Runtime.SetLocalTunicColors({MakeTunicColor(0x953080U), kTunicDefault, kTunicDefault});
  AllocatePalette(f, kBlock);
  Require(f.R32(material + 0x120U) == kPaletteValues && f.R32(kBlock) == 0x314E5554U && f.R32(kBlock + 4U) == kBlock,
          "the block's header");
  f.Update(false);
  Require(f.R32(material + 0x120U) == kBlock + 0x10U && f.R32(kBlock + 0x10U) == kBlock + 0x80U &&
              f.R32(kBlock + 0x14U) == kTunicTextures + kTunicBytes &&
              f.R32(kBlock + 0x18U) == kTunicTextures + 2U * kTunicBytes && f.R8(material + 7U) == 1U &&
              f.Runtime.TunicTextures() == 1U,
          "the material's own list");
  Require(std::fabs(MeanChannel(f, kBlock + 0x80U, 0) - 0x95) < 12.0 &&
              std::fabs(MeanChannel(f, kBlock + 0x80U, 1) - 0x30) < 12.0 &&
              std::fabs(MeanChannel(f, kBlock + 0x80U, 2) - 0x80) < 12.0,
          "the Kokiri texture is not purple");
  Require(std::fabs(MeanChannel(f, kTunicTextures, 1) - 105.0) < 12.0, "the archive's texture changed");
  // Each frame flags the channel again; the texture is made once.
  f.W8(material + 7U, 0U);
  f.Update(false);
  Require(f.R8(material + 7U) == 1U && f.Runtime.TunicTextures() == 1U, "the texture was made again");
  // Goron too: its texture made, Kokiri's kept.
  f.Runtime.SetLocalTunicColors({MakeTunicColor(0x953080U), MakeTunicColor(0xE0D860U), kTunicDefault});
  f.Update(false);
  Require(f.R32(kBlock + 0x14U) == kBlock + 0x80U + kTunicBytes && f.Runtime.TunicTextures() == 2U,
          "the Goron texture");
  // The Player made again (a scene change): his material lists the archive.
  f.W32(material + 0x120U, kPaletteValues);
  f.Update(false);
  Require(f.R32(material + 0x120U) == kBlock + 0x10U && f.Runtime.TunicTextures() == 2U, "the list after a reload");
  // A state load that lost the block: another one.
  f.W32(kBlock, 0U);
  f.Runtime.Reset();
  AllocatePalette(f, kLinear + 0x3000U);
  f.Update(false);
  Require(f.R32(material + 0x120U) == kLinear + 0x3010U && f.Runtime.TunicTextures() == 4U,
          "the new block after a state load");
  // The game's colours again: the archive's list, then nothing observed.
  f.Runtime.SetLocalTunicColors({});
  f.Update(false);
  Require(f.R32(material + 0x120U) == kPaletteValues, "the archive's list was not put back");
  Require(!f.Runtime.ShouldObserve(kLinkGhostPlayerUpdate), "observed with the game's colours");
  // A child: no palette, nothing written.
  f.W32(0x00587958U + 4U, 1U);
  f.Runtime.SetLocalTunicColors({MakeTunicColor(0x953080U), kTunicDefault, kTunicDefault});
  f.Update(false);
  Require(f.R32(material + 0x120U) == kPaletteValues, "a child's material was written");
  // An archive that is not the tunic's (no palette track): left alone.
  f.W32(0x00587958U + 4U, 0U);
  f.W8(kCmabFile + 0x34U + 0x0CU + 4U, 1U);
  f.Update(false);
  Require(f.R32(material + 0x120U) == kPaletteValues, "a material without a palette track was written");
}

void TestRefusedPalette() {
  Fixture f;
  TunicArchive(f);
  const std::uint32_t material =
      TunicInstance(f, kPlayer + kLinkGhostPlayerTunicAnimation, kModels + 0x2800U, kModels + 0x3000U);
  f.Runtime.SetLocalTunicColors({MakeTunicColor(0x953080U), kTunicDefault, kTunicDefault});
  AllocatePalette(f, 0U);
  Require(std::string(f.Runtime.LastFailure()) == "tunic_allocate", "the refusal is not logged");
  for (int frame = 0; frame < 3; ++frame) f.Update(false);
  Require(f.R32(material + 0x120U) == kPaletteValues, "a refused palette was used");
}

// The echo ghost carries the local colours: its own block, the tunic worn
// (the fixture's Link wears the Goron tunic) recoloured, the local Link's
// material and block untouched by it.
void TestGhostTunicColors() {
  Fixture f;
  TunicArchive(f);
  const std::uint32_t local =
      TunicInstance(f, kPlayer + kLinkGhostPlayerTunicAnimation, kModels + 0x2800U, kModels + 0x3000U);
  f.Runtime.SetLocalTunicColors({kTunicDefault, MakeTunicColor(0xE0D860U), kTunicDefault});
  f.Runtime.SetEchoEnabled(true);
  AllocatePalette(f, kLinear + 0x1000U);
  for (std::uint32_t frame = 1; frame < kLinkGhostEchoDelay; ++frame) {
    f.SetLink(frame);
    f.Update(false);
  }
  Require(f.R32(local + 0x120U) == kLinear + 0x1010U && f.Runtime.TunicTextures() == 1U, "the local Link's list");
  f.SetLink(kLinkGhostEchoDelay);
  const std::uint32_t ghost = f.Update(true, 0U, 0.0F, -80.0F);
  // MaterialAnimation_Init as the game runs it: the ghost's materials list
  // the palette.
  const std::uint32_t model = f.R32(ghost + 0x1A4U + 0x28U);
  const std::uint32_t material = TunicInstance(f, model + 0x100U, model + 0x180U, kModels + 0x3400U);
  AllocatePalette(f, kLinear + 0x5000U);
  f.Update(false);
  Require(f.R32(material + 0x120U) == kLinear + 0x5010U && f.R32(kLinear + 0x5010U) == kTunicTextures &&
              f.R32(kLinear + 0x5014U) == kLinear + 0x5080U + kTunicBytes &&
              f.R32(kLinear + 0x5018U) == kTunicTextures + 2U * kTunicBytes && f.R8(material + 7U) == 1U &&
              f.Runtime.TunicTextures() == 2U,
          "the ghost's own list for the Goron tunic");
  Require(f.R32(local + 0x120U) == kLinear + 0x1010U, "the ghost moved the local Link's list");
  // The local colour back to the game's: the ghost (whose poses are a second
  // behind) still has it, the local Link no longer.
  f.Runtime.SetLocalTunicColors({});
  f.Update(false);
  Require(f.R32(local + 0x120U) == kPaletteValues && f.R32(material + 0x120U) == kLinear + 0x5010U,
          "each Link's colour is its own");
}

// Child Link: his model's cmb file (in the heap, as the game loads it) names
// childlink_01 and childlink_00; materials 1 and 2 use them; the GL drew its
// own copies (cmbMan +0x28, in the linear heap).
void TestChildTunicColor() {
  Fixture f;
  TunicArchive(f);
  std::string error;
  Require(f.Memory.MapRegion({"heap", 0x08000000U, 0x4000U, true, false, {}}, &error), "cannot map the heap");
  constexpr std::uint32_t kCmbFile = 0x08000000U, kData = kCmbFile + 0x1000U;
  constexpr std::uint32_t kSub = kModels + 0x2800U, kManager = kModels + 0x2900U, kMaterials = kModels + 0x3000U;
  constexpr std::uint32_t kBoundTable = kModels + 0x2A00U, kBound = kLinear + 0xC000U;
  f.W32(0x00587958U + 4U, 1U); // a child
  f.W32(kPlayerModel + 0x10U, kSub);
  f.W32(kSub, kManager);
  f.W32(kSub + 4U, kMaterials);
  f.W32(kManager, kCmbFile);
  f.W32(kManager + 0x28U, kBoundTable);
  for (std::uint32_t texture = 0; texture < 3U; ++texture) f.W32(kBoundTable + 4U * texture, kBound + texture * 0x400U);
  f.W32(kCmbFile, 0x20626D63U);
  f.W32(kCmbFile + 0x28U, 0x200U);
  f.W32(kCmbFile + 0x2CU, 0x100U);
  f.W32(kCmbFile + 0x40U, 0x1000U);
  const std::uint32_t tex = kCmbFile + 0x100U, mats = kCmbFile + 0x200U;
  f.W32(tex, 0x20786574U);
  f.W32(tex + 8U, 3U);
  const std::array<const char *, 3> names{"p_tex20", "childlink_01", "childlink_00"};
  for (std::uint32_t texture = 0; texture < 3U; ++texture) {
    const std::uint32_t entry = tex + 0x0CU + texture * 0x24U;
    f.W32(entry, kTunicBytes);
    f.W32(entry + 0x0CU, 0x675AU);
    f.W32(entry + 0x10U, texture == 0U ? 0x400U : (texture - 1U) * kTunicBytes);
    for (std::uint32_t at = 0; names[texture][at] != '\0'; ++at)
      f.W8(entry + 0x14U + at, static_cast<std::uint8_t>(names[texture][at]));
  }
  f.W32(mats, 0x7374616DU);
  f.W32(mats + 8U, 3U);
  for (std::uint32_t material = 0; material < 3U; ++material)
    f.W16(mats + 0x0CU + material * 0x15CU + 0x10U, static_cast<std::uint16_t>(material));
  // childlink_01 all cloth; childlink_00 half skin, half cloth.
  for (std::uint32_t block = 0; block < 2U * kTunicBytes / 8U; ++block) {
    Etc1Texels texels{};
    for (auto &texel : texels)
      texel = block >= 64U && block < 96U ? Etc1Texel{230, 180, 140} : Etc1Texel{12, 100, 18};
    const std::uint64_t encoded = EncodeEtc1Block(texels);
    f.W32(kData + 8U * block, static_cast<std::uint32_t>(encoded));
    f.W32(kData + 8U * block + 4U, static_cast<std::uint32_t>(encoded >> 32U));
  }
  constexpr std::uint32_t kBlock = kLinear + 0x1000U;
  const std::uint32_t first = kMaterials, tunic = kMaterials + 0x124U, collar = kMaterials + 0x248U;
  f.Runtime.SetLocalTunicColors({MakeTunicColor(0x953080U), kTunicDefault, kTunicDefault});
  AllocatePalette(f, kBlock);
  f.Update(false);
  for (const std::uint32_t material : {tunic, collar})
    Require(f.R32(material + 0x118U) == 1U && f.R32(material + 0x11CU) == kBlock + 0x40U &&
                f.R16(material + 0xD0U) == 0U && f.R8(material + 7U) == 1U,
            "a child tunic material's list of one");
  Require(f.R32(tunic + 0x120U) == kBlock + 0x44U && f.R32(collar + 0x120U) == kBlock + 0x48U &&
              f.R32(kBlock + 0x40U) == 0U && f.R32(kBlock + 0x44U) == kBlock + 0x80U &&
              f.R32(kBlock + 0x48U) == kBlock + 0x80U + kTunicBytes && f.Runtime.TunicTextures() == 2U,
          "the child's textures");
  Require(f.R32(first + 0x118U) == 0U && f.R8(first + 7U) == 0U, "another material was taken");
  const auto found = f.Runtime.TakeLogLine();
  Require(found && found->ends_with(" child_tunic=found materials=2 source=0x08001000 bound=0x1400C400"),
          "the child's tunic is not logged");
  Require(std::fabs(MeanChannel(f, kBlock + 0x80U, 0) - 0x95) < 12.0 &&
              std::fabs(MeanChannel(f, kBlock + 0x80U, 2) - 0x80) < 12.0,
          "childlink_01 is not purple");
  // childlink_00's first 32 blocks are skin.
  for (std::uint32_t word = 0; word < 64U; ++word)
    Require(f.R32(kBlock + 0x80U + kTunicBytes + 4U * word) == f.R32(kData + kTunicBytes + 4U * word),
            "the skin changed");
  // The game's colour: his textures bound again from the list (the GL's
  // copies, not the file), then the materials' lists emptied and unflagged.
  f.Runtime.SetLocalTunicColors({});
  f.Update(false);
  Require(f.R32(kBlock + 0x44U) == kBound + 0x400U && f.R32(kBlock + 0x48U) == kBound + 0x800U &&
              f.R8(tunic + 7U) == 1U && f.R32(tunic + 0x118U) == 1U,
          "the game's textures were not bound again first");
  Require(f.Runtime.ShouldObserve(kLinkGhostPlayerUpdate), "the undo stopped half way");
  f.Update(false);
  for (const std::uint32_t material : {tunic, collar})
    Require(f.R32(material + 0x118U) == 0U && f.R32(material + 0x11CU) == 0U && f.R32(material + 0x120U) == 0U &&
                f.R8(material + 7U) == 0U,
            "a child material's lists were not given back");
  Require(!f.Runtime.ShouldObserve(kLinkGhostPlayerUpdate), "observed after the undo");
  // A model whose textures the GL never listed: nothing taken, and why.
  f.W32(kManager + 0x28U, 0U);
  f.Runtime.SetLocalTunicColors({MakeTunicColor(0x953080U), kTunicDefault, kTunicDefault});
  f.Update(false);
  Require(f.R32(tunic + 0x118U) == 0U && f.R8(tunic + 7U) == 0U, "a material was taken without its bound texture");
  const auto missing = f.Runtime.TakeLogLine();
  Require(missing && missing->ends_with(" child_tunic=no_textures materials=0 source=0x00000000 bound=0x00000000"),
          "the missing textures are not logged");
}

} // namespace

int main() {
  TestCaptureAndWire();
  TestLocalTunicColors();
  TestRefusedPalette();
  TestGhostTunicColors();
  TestChildTunicColor();
  TestInertWhenOff();
  TestEchoDelayDrawAndFree();
  TestRemoteGates();
  TestStateLoadAdoptAndKill();
  TestRefusalsAndMismatch();
  TestCulling();
  TestTitleDemoGate();
  TestSkeletonRefused();
  std::cout << "oot3d_link_ghost_tests passed\n";
  return 0;
}
