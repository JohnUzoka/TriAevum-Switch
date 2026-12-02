#include "oot3d_link_ghost.h"

#include <algorithm>
#include <cstdio>
#include <numbers>
#include <stdexcept>

namespace Oot3dNativeGame {
namespace {
using GuestState = oot3d::recomp::a32::GuestState;

// Actor fields (z3Dactor.h of the randomizer; Actor_Spawn/Actor_Draw EUR).
constexpr std::uint32_t kActorRoom = 0x03U;
constexpr std::uint32_t kActorFlags = 0x04U;
constexpr std::uint32_t kActorParams = 0x1CU;
constexpr std::uint32_t kActorWorldPosition = 0x28U;
constexpr std::uint32_t kActorWorldRotation = 0x34U;
constexpr std::uint32_t kActorScale = 0x54U;
constexpr std::uint32_t kActorShapeRotation = 0xBCU;
constexpr std::uint32_t kActorPreviousPosition = 0x108U;
// The uncull zone Actor_DrawAll's culling test reads (oot3d_link_ghost.h).
constexpr std::uint32_t kActorUncullForward = 0xFCU;
constexpr std::uint32_t kActorUncullScale = 0x100U;
constexpr std::uint32_t kActorUncullDownward = 0x104U;
constexpr std::uint32_t kActorNext = 0x130U;
constexpr std::uint32_t kActorUpdate = 0x13CU;
constexpr std::uint32_t kActorDraw = 0x140U;
constexpr std::uint32_t kActorModelMatrix = 0x148U;
constexpr std::uint32_t kActorModelContext = 0x178U;
// ActorContext (play +0x208C): u8 actor count +0x08, per category a length
// (+0x0C + 8n) and the first actor (+0x10 + 8n); Actor_Spawn refuses at 200.
constexpr std::uint32_t kActorContextCount = 0x08U;
constexpr std::uint32_t kActorContextFirst = 0x10U;
constexpr std::uint8_t kActorLimit = 200U;
constexpr std::uint32_t kActorWalkLimit = 512U;
// SkelAnime: saModel +0x28; SkeletonAnimationModel: matAnim +0x0C, the mesh
// groups +0x14 (count +0x68, visibility bytes +0x6C); MaterialAnimation:
// curFrame +0x08, animSpeed +0x0C, animMode +0x10.
constexpr std::uint32_t kSkelModel = 0x28U;
// SkelAnime: limb count +0x74, joint table +0x78, morph table +0x7C
// (SkelAnime_InitLink 0x003413EC); the Player's skeleton is at +0x254.
constexpr std::uint32_t kSkelLimbs = 0x74U;
constexpr std::uint32_t kSkelJointTable = 0x78U;
constexpr std::uint32_t kSkelMorphTable = 0x7CU;
constexpr std::uint32_t kPlayerSkeletonLimbs = 0x254U + kSkelLimbs;
constexpr std::uint32_t kModelMaterial = 0x0CU;
constexpr std::uint32_t kModelMeshes = 0x14U;
constexpr std::uint32_t kMeshCount = 0x68U;
constexpr std::uint32_t kMeshVisibility = 0x6CU;
constexpr std::uint32_t kMaterialFrame = 0x08U;
constexpr std::uint32_t kMaterialSpeed = 0x0CU;
constexpr std::uint32_t kMaterialMode = 0x10U;
// Player: cmbMan, zarInfo; stateFlags1 (0x20000000 in a cutscene).
constexpr std::uint32_t kPlayerCmbManager = 0x24DCU;
constexpr std::uint32_t kPlayerZarInfo = 0x24E0U;
constexpr std::uint32_t kPlayerStateFlags1 = 0x1710U;
constexpr std::uint32_t kPlayerCutscene = 0x20000000U;
// SkelAnime_InitLink's limb buffer count, as the randomizer's puppet passes it.
constexpr std::uint32_t kInitLinkBuffers = 9U;
// The adult tunic animation, ZAR_GetCMABByIndex(zarInfo, 2).
constexpr std::uint32_t kTunicAnimation = 2U;
// Staged calls take their stack arguments below the caller's stack.
constexpr std::uint32_t kCallFrame = 0x20U;
// The arenas' blocks (0x00477D30): s16 magic, u16 free, u32 size, next.
constexpr std::uint16_t kArenaMagic = 0x7373U;
constexpr std::uint32_t kArenaWalkLimit = 65536U;
// Tunic palettes (oot3d_tunic_colors.h; MaterialAnimation_Init 0x00372D94).
// MaterialAnimation: subSAM10 +0x00 (its +0x04 the instance's materials,
// 0x124 bytes each), cmabMan +0x04. cmabMan: the cmab file +0x00, its texture
// list's count +0x10, keys +0x14 and addresses +0x18. The cmab file: +0x14
// its table; the table's +0x0C its tracks (mads), +0x10 its textures (txpt),
// both relative to the table; a track ('mmad') +0x04 its type (2 a texture
// palette), +0x08 the material, +0x0C the texture channel; a texture entry
// (0x18 bytes) +0x00 its bytes, +0x0C its format.
constexpr std::uint32_t kAnimationCmab = 0x04U;
constexpr std::uint32_t kSubModelMaterials = 0x04U;
constexpr std::uint32_t kMaterialSize = 0x124U;
constexpr std::uint32_t kMaterialChannelFlags = 0x07U;
constexpr std::uint32_t kMaterialListCount = 0x118U;
constexpr std::uint32_t kMaterialListKeys = 0x11CU;
constexpr std::uint32_t kMaterialListValues = 0x120U;
constexpr std::uint32_t kCmabListCount = 0x10U;
constexpr std::uint32_t kCmabListKeys = 0x14U;
constexpr std::uint32_t kCmabListValues = 0x18U;
constexpr std::uint32_t kMagicMads = 0x7364616DU; // "mads"
constexpr std::uint32_t kMagicTxpt = 0x74707874U; // "txpt"
constexpr std::uint8_t kTrackTexturePalette = 2U;
constexpr std::uint32_t kTrackLimit = 16U;
constexpr std::uint32_t kMaterialLimit = 64U;
constexpr std::uint32_t kTextureEntrySize = 0x18U;
constexpr std::uint32_t kFormatEtc1 = 0x675AU;
constexpr std::uint32_t kFormatEtc1A4 = 0x675BU;
constexpr std::uint32_t kTunicTextureLimit = 0x20000U;
// A palette block (SDK linear heap): "TUN1", its own address, the textures'
// bytes and format (1 ETC1A4), the material's address list (3 words), the
// colour each texture was made for and the game texture it was made from,
// then the three textures, each on a 128-byte boundary.
constexpr std::uint32_t kPaletteMagic = 0x314E5554U;
constexpr std::uint32_t kPaletteSelf = 0x04U;
constexpr std::uint32_t kPaletteBytes = 0x08U;
constexpr std::uint32_t kPaletteAlpha = 0x0CU;
constexpr std::uint32_t kPaletteList = 0x10U;
constexpr std::uint32_t kPaletteMade = 0x20U;
constexpr std::uint32_t kPaletteSource = 0x30U;
constexpr std::uint32_t kPaletteTextures = 0x80U;
constexpr std::uint32_t kPaletteAlign = 0x80U;
constexpr std::uint32_t PaletteStride(std::uint32_t textureBytes) noexcept {
  return (textureBytes + kPaletteAlign - 1U) & ~(kPaletteAlign - 1U);
}
constexpr std::uint32_t PaletteBlockBytes(std::uint32_t textureBytes) noexcept {
  return kPaletteTextures + static_cast<std::uint32_t>(kTunicCount) * PaletteStride(textureBytes);
}
// Child Link's tunic (oot3d_tunic_colors.h). SkeletonAnimationModel +0x10
// its cmbMan (+0x00, the cmb file at its +0x00) and materials (+0x04). The
// cmb file: +0x28 its materials (mats: count +0x08, 0x15C bytes each from
// +0x0C, the first texture's index an s16 at +0x10), +0x2C its textures
// (tex: count +0x08, 0x24 bytes each from +0x0C: bytes +0x00, format +0x0C,
// data +0x10 from the file's +0x40, name +0x14), offsets from the file. The
// GL draws a copy of each texture: cmbMan +0x28 lists the address each is
// bound at (glGetTexParameteriv 0x6790 after its upload, 0x0031FF64), the
// file's data stays where the archive was loaded (the heap). A material's
// texture list index for channel 0 is the u16 at +0xD0.
constexpr std::uint32_t kModelSub = 0x10U;
constexpr std::uint32_t kCmbManagerBound = 0x28U;
constexpr std::uint32_t kMagicCmb = 0x20626D63U;  // "cmb "
constexpr std::uint32_t kMagicTex = 0x20786574U;  // "tex "
constexpr std::uint32_t kMagicMats = 0x7374616DU; // "mats"
constexpr std::uint32_t kCmbMats = 0x28U;
constexpr std::uint32_t kCmbTextures = 0x2CU;
constexpr std::uint32_t kCmbTextureData = 0x40U;
constexpr std::uint32_t kCmbTextureSize = 0x24U;
constexpr std::uint32_t kCmbTextureName = 0x14U;
constexpr std::uint32_t kCmbMaterialSize = 0x15CU;
constexpr std::uint32_t kCmbMaterialTexture = 0x10U;
constexpr std::uint32_t kCmbTextureLimit = 256U;
constexpr std::uint32_t kMaterialListIndex = 0xD0U;
// The child's list in a palette block: one key (0), then an address per
// material (4 at most).
constexpr std::uint32_t kPaletteChildKeys = 0x40U;
constexpr std::uint32_t kPaletteChildList = 0x44U;

std::uint32_t Bits(float value) noexcept { return std::bit_cast<std::uint32_t>(value); }

std::optional<std::uint64_t> ArenaFreeBytes(NativeA32Memory &memory, std::uint32_t arena) {
  std::uint32_t block = 0U;
  if (!memory.Read32(arena, &block)) return std::nullopt;
  std::uint64_t free = 0U;
  for (std::uint32_t walked = 0; block != 0U; ++walked) {
    std::uint16_t magic = 0U, isFree = 0U;
    std::uint32_t size = 0U, next = 0U;
    if (walked == kArenaWalkLimit || !memory.Read16(block, &magic) || magic != kArenaMagic ||
        !memory.Read16(block + 2U, &isFree) || !memory.Read32(block + 4U, &size) ||
        !memory.Read32(block + 8U, &next))
      return std::nullopt;
    if (isFree != 0U) free += size;
    block = next;
  }
  return free;
}
} // namespace

std::uint32_t LinkGhostRuntime::Read32(std::uint32_t address) const {
  std::uint32_t value = 0U;
  if (!mMemory.Read32(address, &value)) throw std::runtime_error("Link ghost cannot read guest memory");
  return value;
}

void LinkGhostRuntime::Write32(std::uint32_t address, std::uint32_t value) {
  if (!mMemory.Write32(address, value)) throw std::runtime_error("Link ghost cannot write guest memory");
}

std::optional<std::uint32_t> LinkGhostRuntime::Peek(std::uint32_t address) const {
  std::uint32_t value = 0U;
  if (address == 0U || !mMemory.Read32(address, &value)) return std::nullopt;
  return value;
}

void LinkGhostRuntime::SetEchoEnabled(bool enabled) {
  if (enabled == mEcho) return;
  mEcho = enabled;
  mEchoBuffer.clear();
  mEchoRemote.clear();
}

void LinkGhostRuntime::SetRemotePoses(std::span<const LinkGhostRemote> remotes) {
  mRemotes.assign(remotes.begin(), remotes.end());
}

std::size_t LinkGhostRuntime::Ghosts() const noexcept {
  return static_cast<std::size_t>(
      std::count_if(mSlots.begin(), mSlots.end(), [](const Slot &slot) { return slot.Used; }));
}

std::uint32_t LinkGhostRuntime::GhostActor(std::uint8_t player) const noexcept {
  for (const Slot &slot : mSlots)
    if (slot.Used && slot.Player == player) return slot.Actor;
  return 0U;
}

bool LinkGhostRuntime::GhostShown(std::uint8_t player) const noexcept {
  for (const Slot &slot : mSlots)
    if (slot.Used && slot.Player == player) return !slot.Killed && slot.Posed && slot.Visible;
  return false;
}

bool LinkGhostRuntime::ShouldObserve(std::uint32_t pc) const noexcept {
  if (mStep != Step::None) return pc == mCallerPc;
  const bool ghosts = Ghosts() != 0U;
  switch (pc) {
  case kLinkGhostPlayerUpdate:
    return mEcho || !mRemotes.empty() || ghosts || mScanPending || LocalTunicPending();
  case kLinkGhostDrawReturn:
    return ghosts;
  case kLinkGhostActorDestroy:
    return ghosts || !mOrphans.empty();
  default:
    return false;
  }
}

void LinkGhostRuntime::Reset() noexcept {
  mStep = Step::None;
  mCaller = {};
  mCallerPc = mStepActor = mStepPlay = mStepPlayer = 0U;
  mStepSlot = 0U;
  mSlots = {};
  mOrphans.clear();
  // The loaded memory decides which ghosts exist and whether the init data
  // is patched.
  mScanPending = true;
  mInitDataPatched = false;
  mInitDataRefused = false;
  mEchoBuffer.clear();
  mEchoRemote.clear();
  // The blocks stay (each checked before use: the loaded memory may not
  // hold them); a refused allocation may be asked again.
  mPaletteRequest.reset();
  for (TunicPalette &palette : mPalettes) {
    palette.Refused = false;
    palette.Applied = false;
  }
}

LinkGhostRuntime::Slot *LinkGhostRuntime::FindSlot(std::uint32_t actor) noexcept {
  for (Slot &slot : mSlots)
    if (slot.Used && slot.Actor == actor) return &slot;
  return nullptr;
}

const LinkGhostRemote *LinkGhostRuntime::FindRemote(std::uint8_t player) const noexcept {
  const auto &remotes = mEcho ? mEchoRemote : mRemotes;
  for (const auto &remote : remotes)
    if (remote.Player == player) return &remote;
  return nullptr;
}

bool LinkGhostRuntime::IsGhostActor(std::uint32_t actor) const {
  std::uint16_t id = 0U, params = 0U;
  return actor != 0U && mMemory.Read16(actor, &id) && id == kLinkGhostActorId &&
         mMemory.Read16(actor + kActorParams, &params) &&
         (params & kLinkGhostParamsMask) == kLinkGhostParamsMagic;
}

bool LinkGhostRuntime::ActorListed(std::uint32_t play, std::uint32_t actor) const {
  std::uint32_t at = 0U;
  if (!mMemory.Read32(play + kLinkGhostPlayActorContext + kActorContextFirst + 8U * kLinkGhostCategory, &at))
    return false;
  for (std::uint32_t walked = 0; at != 0U && walked < kActorWalkLimit; ++walked) {
    if (at == actor) return true;
    if (!mMemory.Read32(at + kActorNext, &at)) return false;
  }
  return false;
}

void LinkGhostRuntime::Kill(std::uint32_t actor) {
  // Actor_Kill (0x00374428): no draw, no update, not targetable; the
  // actor update deletes it, and Actor_Destroy frees the skeleton.
  Write32(actor + kActorDraw, 0U);
  Write32(actor + kActorUpdate, 0U);
  Write32(actor + kActorFlags, Read32(actor + kActorFlags) & ~1U);
  ++mKills;
}

void LinkGhostRuntime::SetCulling(std::uint32_t actor) {
  Write32(actor + kActorFlags, Read32(actor + kActorFlags) & ~kLinkGhostFlagDrawAlways);
  Write32(actor + kActorUncullForward, Bits(kLinkGhostCullForward));
  Write32(actor + kActorUncullScale, Bits(kLinkGhostCullScale));
  Write32(actor + kActorUncullDownward, Bits(kLinkGhostCullDownward));
}

void LinkGhostRuntime::Scan(std::uint32_t play) {
  std::uint32_t at = Read32(play + kLinkGhostPlayActorContext + kActorContextFirst + 8U * kLinkGhostCategory);
  for (std::uint32_t walked = 0; at != 0U && walked < kActorWalkLimit; ++walked) {
    if (IsGhostActor(at)) {
      std::uint16_t params = 0U;
      (void)mMemory.Read16(at + kActorParams, &params);
      const auto player = static_cast<std::uint8_t>(params & ~kLinkGhostParamsMask);
      const auto free = std::find_if(mSlots.begin(), mSlots.end(), [](const Slot &slot) { return !slot.Used; });
      if (GhostActor(player) != 0U || free == mSlots.end()) {
        Kill(at);
        mOrphans.push_back(at);
      } else {
        *free = {};
        free->Used = true;
        free->Player = player;
        free->Actor = at;
        free->Posed = Read32(at + kLinkGhostSkel + kSkelModel) != 0U;
        // Saved before the ghosts culled: from now on.
        SetCulling(at);
        ++mAdopted;
      }
    }
    at = Read32(at + kActorNext);
  }
}

bool LinkGhostRuntime::PatchInitData() {
  if (mInitDataRefused) return false;
  if (mInitDataPatched) return true;
  // The actor table's EnSda entry still names its init data, and the data is
  // EnSda's (an earlier patch may have set the size and flags).
  std::uint16_t id = 0U;
  const std::uint32_t size = Read32(kLinkGhostInitData + 0x0CU);
  const std::uint32_t flags = Read32(kLinkGhostInitData + 0x04U);
  if (Read32(kLinkGhostActorTable + kLinkGhostActorId * 0x20U + 0x14U) != kLinkGhostInitData ||
      !mMemory.Read16(kLinkGhostInitData, &id) || id != kLinkGhostActorId ||
      Read32(kLinkGhostInitData + 0x1CU) != kLinkGhostNativeDraw ||
      (size != 0x1A4U && size != kLinkGhostInstanceSize) ||
      (flags != kLinkGhostNativeFlags && flags != kLinkGhostFlags)) {
    mInitDataRefused = true;
    Fail("init_data");
    return false;
  }
  if (!mMemory.Write8(kLinkGhostInitData + 0x02U, kLinkGhostCategory))
    throw std::runtime_error("Link ghost cannot write the actor init data");
  Write32(kLinkGhostInitData + 0x04U, kLinkGhostFlags);
  Write32(kLinkGhostInitData + 0x0CU, kLinkGhostInstanceSize);
  mInitDataPatched = true;
  return true;
}

void LinkGhostRuntime::WritePose(const Slot &slot, const LinkGhostPose &pose) {
  const std::uint32_t actor = slot.Actor;
  std::array<float, 3> position = pose.Position;
  if (pose.Age != 0U) position[1] -= kLinkGhostChildOffsetY;
  for (std::uint32_t axis = 0; axis < 3U; ++axis) {
    Write32(actor + kActorWorldPosition + 4U * axis, Bits(position[axis]));
    Write32(actor + kActorPreviousPosition + 4U * axis, Bits(position[axis]));
    const auto rotation = static_cast<std::uint16_t>(pose.Rotation[axis]);
    if (!mMemory.Write16(actor + kActorWorldRotation + 2U * axis, rotation) ||
        !mMemory.Write16(actor + kActorShapeRotation + 2U * axis, rotation))
      throw std::runtime_error("Link ghost cannot write the rotation");
    // The local Link's scale (both ages draw at his).
    if (mStepPlayer != 0U)
      Write32(actor + kActorScale + 4U * axis, Read32(mStepPlayer + kActorScale + 4U * axis));
  }
  for (std::uint32_t word = 0; word < kLinkGhostJointBytes / 4U; ++word) {
    std::uint32_t value = 0U;
    std::memcpy(&value, pose.Joints.data() + 4U * word, 4U);
    Write32(actor + kLinkGhostJoints + 4U * word, value);
  }
  const std::uint32_t model = Read32(actor + kLinkGhostSkel + kSkelModel);
  if (model == 0U) return;
  if (const std::uint32_t meshes = Read32(model + kModelMeshes); meshes != 0U) {
    const auto count = std::min<std::int32_t>(std::bit_cast<std::int32_t>(Read32(meshes + kMeshCount)), 64);
    const std::uint32_t visibility = Read32(meshes + kMeshVisibility);
    for (std::int32_t index = 0; index < count; ++index) {
      const bool visible = (pose.MeshMasks[index / 32] >> (index % 32) & 1U) != 0U;
      if (!mMemory.Write8(visibility + static_cast<std::uint32_t>(index), visible ? 1U : 0U))
        throw std::runtime_error("Link ghost cannot write the mesh groups");
    }
  }
  if (const std::uint32_t material = Read32(model + kModelMaterial); material != 0U)
    Write32(material + kMaterialFrame, Bits(static_cast<float>(pose.Tunic)));
}

void LinkGhostRuntime::PushEcho() {
  auto pose = CaptureLinkGhostPose(mMemory);
  if (pose) pose->Color = PoseTunicColor(mLocalColors, pose->Tunic, pose->Age);
  mEchoBuffer.push_back(std::move(pose));
  std::optional<LinkGhostPose> delayed;
  if (mEchoBuffer.size() > kLinkGhostEchoDelay) {
    delayed = std::move(mEchoBuffer.front());
    mEchoBuffer.pop_front();
  }
  if (delayed) {
    // To the side of the way the delayed Link faces (forward is sin, cos).
    const double yaw = static_cast<double>(delayed->Rotation[1]) * std::numbers::pi / 32768.0;
    delayed->Position[0] += static_cast<float>(std::cos(yaw)) * kLinkGhostEchoOffset;
    delayed->Position[2] -= static_cast<float>(std::sin(yaw)) * kLinkGhostEchoOffset;
  }
  mEchoRemote.assign(1U, LinkGhostRemote{0U, std::move(delayed)});
}

std::optional<std::uint32_t> LinkGhostRuntime::Call(GuestState &state, Step step, std::uint32_t target,
                                                    std::span<const std::uint32_t> stackWords) {
  const std::uint32_t stack = mCaller.r[13] - kCallFrame;
  for (std::size_t word = 0; word < stackWords.size(); ++word)
    Write32(stack + 4U * static_cast<std::uint32_t>(word), stackWords[word]);
  state.r[13] = stack;
  state.r[14] = mCallerPc;
  state.r[15] = target;
  mStep = step;
  return target;
}

std::optional<std::uint32_t> LinkGhostRuntime::CallInit(GuestState &state) {
  const std::uint32_t actor = mSlots[mStepSlot].Actor;
  const std::uint32_t zarInfo = Read32(mStepPlayer + kPlayerZarInfo);
  const std::uint32_t cmbManager = Read32(mStepPlayer + kPlayerCmbManager);
  // The actor's model context, the object Actor_Spawn allocated (0x234
  // bytes, its +0x1A8 a texture and +0x1B5 its flag, read by the CMB
  // renderer): the pointer at +0x178, as the Player's own call passes it
  // (0x0025086C ldr r2, [r4, #0x178]), never its address.
  const std::uint32_t context = Read32(actor + kActorModelContext);
  std::uint8_t limbs = 0U;
  state = mCaller;
  if (zarInfo == 0U || cmbManager == 0U) {
    Fail("player_model");
    return std::nullopt;
  }
  if (context == 0U) {
    Fail("model_context");
    return std::nullopt;
  }
  if (!mMemory.Read8(mStepPlayer + kPlayerSkeletonLimbs, &limbs) || limbs == 0U || limbs > kLinkGhostLimbs) {
    Fail("player_limbs");
    return std::nullopt;
  }
  mStepActor = actor;
  // SkelAnime_InitLink(skel, zarInfo, play, cmbMan, modelContext, animation
  // 0, buffers, jointTable, morphTable 0).
  state.r[0] = actor + kLinkGhostSkel;
  state.r[1] = zarInfo;
  state.r[2] = mStepPlay;
  state.r[3] = cmbManager;
  const std::array<std::uint32_t, 5> stack{context, 0U, kInitLinkBuffers, actor + kLinkGhostJoints, 0U};
  return Call(state, Step::Init, kLinkGhostSkelInitLink, stack);
}

void LinkGhostRuntime::Fail(const char *reason) noexcept {
  ++mFailures;
  mLastFailure = reason;
}

const char *LinkGhostRuntime::CheckSkeleton(std::uint32_t actor) const {
  const std::uint32_t skel = actor + kLinkGhostSkel;
  std::uint8_t limbs = 0U;
  if (Read32(actor + kActorModelContext) == 0U) return "model_context";
  if (Read32(skel + kSkelModel) == 0U) return "no_model";
  if (Read32(skel + kSkelJointTable) != actor + kLinkGhostJoints) return "joint_table";
  if (Read32(skel + kSkelMorphTable) != 0U) return "morph_table";
  if (!mMemory.Read8(skel + kSkelLimbs, &limbs) || limbs == 0U || limbs > kLinkGhostLimbs) return "limbs";
  return nullptr;
}

std::uint32_t LinkGhostRuntime::TunicAnimation(std::uint32_t zarInfo) const {
  if (zarInfo == 0U) return 0U;
  const std::uint32_t group = Read32(zarInfo + 0x30U);
  const std::uint32_t count = group == 0xFFFFFFFFU ? 0U : Read32(Read32(zarInfo + 0x0CU) + group * 0x10U);
  return count > kTunicAnimation ? Read32(Read32(zarInfo + 0x58U) + kTunicAnimation * 4U) : 0U;
}

std::optional<LinkGhostRuntime::TunicSite> LinkGhostRuntime::FindTunicSite(std::uint32_t animation) const {
  const auto peek = [this](std::uint32_t address) { return Peek(address); };
  const auto sub = peek(animation), cmab = peek(animation + kAnimationCmab);
  if (!sub || !cmab || *sub == 0U || *cmab == 0U) return std::nullopt;
  const auto materials = peek(*sub + kSubModelMaterials), file = peek(*cmab), count = peek(*cmab + kCmabListCount),
             keys = peek(*cmab + kCmabListKeys), values = peek(*cmab + kCmabListValues);
  if (!materials || !file || !count || !keys || !values || *count != kTunicCount || *values == 0U)
    return std::nullopt;
  const auto tableOffset = peek(*file + 0x14U);
  if (!tableOffset) return std::nullopt;
  const std::uint32_t table = *file + *tableOffset;
  const auto madsOffset = peek(table + 0x0CU), txptOffset = peek(table + 0x10U);
  if (!madsOffset || !txptOffset) return std::nullopt;
  const std::uint32_t mads = table + *madsOffset, txpt = table + *txptOffset;
  if (peek(mads) != kMagicMads || peek(txpt) != kMagicTxpt || peek(txpt + 4U) != kTunicCount) return std::nullopt;
  TunicSite site;
  std::uint32_t format = 0U;
  for (std::uint32_t texture = 0; texture < kTunicCount; ++texture) {
    const auto bytes = peek(txpt + 8U + texture * kTextureEntrySize);
    const auto entryFormat = peek(txpt + 8U + texture * kTextureEntrySize + 0x0CU);
    if (!bytes || !entryFormat || (texture != 0U && (*bytes != site.TextureBytes || *entryFormat != format)))
      return std::nullopt;
    site.TextureBytes = *bytes;
    format = *entryFormat;
  }
  site.Alpha = format == kFormatEtc1A4;
  if ((format != kFormatEtc1 && format != kFormatEtc1A4) || site.TextureBytes == 0U ||
      site.TextureBytes > kTunicTextureLimit || site.TextureBytes % (site.Alpha ? 16U : 8U) != 0U)
    return std::nullopt;
  const auto tracks = peek(mads + 4U);
  if (!tracks) return std::nullopt;
  std::optional<std::uint32_t> materialIndex;
  for (std::uint32_t track = 0; track < std::min(*tracks, kTrackLimit) && !materialIndex; ++track) {
    const auto offset = peek(mads + 8U + 4U * track);
    std::uint8_t type = 0U;
    if (!offset || !mMemory.Read8(mads + *offset + 4U, &type) || type != kTrackTexturePalette) continue;
    const auto index = peek(mads + *offset + 8U), channel = peek(mads + *offset + 0x0CU);
    if (!index || !channel || *index >= kMaterialLimit || *channel >= 3U) return std::nullopt;
    materialIndex = *index;
    site.Channel = *channel;
  }
  if (!materialIndex) return std::nullopt;
  site.Material = *materials + *materialIndex * kMaterialSize;
  site.Values = *values;
  // His material lists the archive's textures, by its addresses or ours.
  const auto list = peek(site.Material + kMaterialListValues);
  if (peek(site.Material + kMaterialListCount) != kTunicCount || peek(site.Material + kMaterialListKeys) != *keys ||
      !list)
    return std::nullopt;
  const bool ours = std::any_of(mPalettes.begin(), mPalettes.end(), [&](const TunicPalette &palette) {
    return palette.Block != 0U && *list == palette.Block + kPaletteList;
  });
  if (*list != site.Values && !ours) return std::nullopt;
  return site;
}

bool LinkGhostRuntime::PaletteOwned(const TunicPalette &palette, std::uint32_t textureBytes, bool alpha) const {
  return palette.Block != 0U && Peek(palette.Block) == kPaletteMagic &&
         Peek(palette.Block + kPaletteSelf) == palette.Block && Peek(palette.Block + kPaletteBytes) == textureBytes &&
         Peek(palette.Block + kPaletteAlpha) == (alpha ? 1U : 0U);
}

void LinkGhostRuntime::ApplyTunicColors(std::size_t index, std::uint32_t animation, const TunicColors &wanted) {
  TunicPalette &palette = mPalettes[index];
  const bool custom = std::any_of(wanted.begin(), wanted.end(), TunicColorCustom);
  // The game's colours on a material never given ours: nothing to look at.
  if (!custom && !palette.Applied) return;
  const auto site = FindTunicSite(animation);
  if (!site) {
    palette.Applied = false;
    return;
  }
  const std::uint32_t current = Read32(site->Material + kMaterialListValues);
  // The material's list, and its channel flagged so the renderer binds the
  // texture again from it.
  const auto point = [&](std::uint32_t list) {
    if (current != list) Write32(site->Material + kMaterialListValues, list);
    if (!mMemory.Write8(site->Material + kMaterialChannelFlags + site->Channel, 1U))
      throw std::runtime_error("Link ghost cannot write the tunic material");
  };
  if (!custom || palette.Refused || !PaletteOwned(palette, site->TextureBytes, site->Alpha)) {
    if (custom && !palette.Refused && !mPaletteRequest)
      mPaletteRequest = PaletteRequest{index, site->TextureBytes, site->Alpha};
    if (current != site->Values) point(site->Values);
    palette.Applied = false;
    return;
  }
  const std::uint32_t block = palette.Block, stride = PaletteStride(site->TextureBytes);
  std::array<std::uint32_t, kTunicCount> sources{};
  for (std::uint32_t tunic = 0; tunic < kTunicCount; ++tunic) sources[tunic] = Read32(site->Values + 4U * tunic);
  std::array<std::vector<std::uint8_t>, kTunicCount> originals;
  for (std::uint32_t tunic = 0; tunic < kTunicCount; ++tunic) {
    std::uint32_t texture = sources[tunic];
    if (TunicColorCustom(wanted[tunic])) {
      texture = block + kPaletteTextures + tunic * stride;
      if (Read32(block + kPaletteMade + 4U * tunic) != wanted[tunic] ||
          Read32(block + kPaletteSource + 4U * tunic) != sources[tunic]) {
        bool read = true;
        if (originals[0].empty())
          for (std::uint32_t source = 0; source < kTunicCount; ++source) {
            originals[source].resize(site->TextureBytes);
            read = read && mMemory.ReadBytes(sources[source], originals[source]);
          }
        std::vector<std::uint8_t> recoloured;
        if (read)
          recoloured = RecolorTunicTexture({originals[0], originals[1], originals[2]}, site->Alpha, tunic,
                                           TunicColorRgb(wanted[tunic]));
        if (recoloured.size() != site->TextureBytes || !mMemory.WriteBytes(texture, recoloured)) {
          // Not tried again before a Reset: the game's colours meanwhile.
          Fail("tunic_texture");
          palette.Refused = true;
          if (current != site->Values) point(site->Values);
          palette.Applied = false;
          return;
        }
        Write32(block + kPaletteMade + 4U * tunic, wanted[tunic]);
        Write32(block + kPaletteSource + 4U * tunic, sources[tunic]);
        ++mTunicTextures;
      }
    }
    Write32(block + kPaletteList + 4U * tunic, texture);
  }
  point(block + kPaletteList);
  palette.Applied = true;
}

std::optional<LinkGhostRuntime::ChildTunicSite> LinkGhostRuntime::FindChildTunicSite(std::uint32_t model,
                                                                                     const char *&why) const {
  const auto sub = Peek(model + kModelSub);
  const auto cmbManager = sub ? Peek(*sub) : std::nullopt;
  const auto materials = sub ? Peek(*sub + kSubModelMaterials) : std::nullopt;
  const auto file = cmbManager ? Peek(*cmbManager) : std::nullopt;
  const auto boundTable = cmbManager ? Peek(*cmbManager + kCmbManagerBound) : std::nullopt;
  why = "no_cmb";
  if (!materials || !file || Peek(*file) != kMagicCmb) return std::nullopt;
  const auto texturesOffset = Peek(*file + kCmbTextures), matsOffset = Peek(*file + kCmbMats),
             dataOffset = Peek(*file + kCmbTextureData);
  if (!texturesOffset || !matsOffset || !dataOffset) return std::nullopt;
  const std::uint32_t textures = *file + *texturesOffset, mats = *file + *matsOffset;
  const auto textureCount = Peek(textures + 8U), materialCount = Peek(mats + 8U);
  if (Peek(textures) != kMagicTex || Peek(mats) != kMagicMats || !textureCount || !materialCount ||
      *textureCount > kCmbTextureLimit || *materialCount > kMaterialLimit)
    return std::nullopt;
  ChildTunicSite site;
  std::array<std::optional<std::uint32_t>, kChildTunicTextures.size()> indices{};
  for (std::uint32_t texture = 0; texture < *textureCount; ++texture) {
    const std::uint32_t entry = textures + 0x0CU + texture * kCmbTextureSize;
    std::array<std::uint8_t, 16> name{};
    if (!mMemory.ReadBytes(entry + kCmbTextureName, name)) return std::nullopt;
    const std::string_view text(reinterpret_cast<const char *>(name.data()),
                                std::find(name.begin(), name.end(), std::uint8_t{0}) - name.begin());
    for (std::size_t slot = 0; slot < kChildTunicTextures.size(); ++slot) {
      if (text != kChildTunicTextures[slot] || indices[slot]) continue;
      const auto bytes = Peek(entry), format = Peek(entry + 0x0CU), data = Peek(entry + 0x10U);
      const auto bound = boundTable && *boundTable != 0U ? Peek(*boundTable + 4U * texture) : std::nullopt;
      if (!bytes || !format || !data || !bound || *bound == 0U) continue;
      const bool alpha = (*format & 0xFFFFU) == kFormatEtc1A4;
      if (((*format & 0xFFFFU) != kFormatEtc1 && !alpha) || *bytes == 0U || *bytes > kTunicTextureLimit ||
          *bytes % (alpha ? 16U : 8U) != 0U)
        continue;
      // Both of one size and format (one palette block holds them).
      if (site.TextureBytes != 0U && (*bytes != site.TextureBytes || alpha != site.Alpha)) continue;
      // The file's data, read whole when recoloured.
      const std::uint32_t source = *file + *dataOffset + *data;
      if (!Peek(source) || !Peek(source + *bytes - 4U)) continue;
      site.TextureBytes = *bytes;
      site.Alpha = alpha;
      site.Sources[slot] = source;
      site.Bound[slot] = *bound;
      indices[slot] = texture;
    }
  }
  why = "no_textures";
  if (std::none_of(indices.begin(), indices.end(), [](const auto &index) { return index.has_value(); }))
    return std::nullopt;
  for (std::uint32_t material = 0; material < *materialCount && site.Count < site.Materials.size(); ++material) {
    std::uint16_t texture = 0xFFFFU;
    if (!mMemory.Read16(mats + 0x0CU + material * kCmbMaterialSize + kCmbMaterialTexture, &texture))
      return std::nullopt;
    for (std::size_t slot = 0; slot < kChildTunicTextures.size(); ++slot) {
      if (!indices[slot] || *indices[slot] != texture) continue;
      site.Materials[site.Count] = *materials + material * kMaterialSize;
      site.Slots[site.Count] = static_cast<std::uint8_t>(slot);
      ++site.Count;
      break;
    }
  }
  why = "no_materials";
  if (site.Count == 0U) return std::nullopt;
  why = nullptr;
  return site;
}

void LinkGhostRuntime::ApplyChildTunicColor(std::size_t index, std::uint32_t model, TunicColor color) {
  TunicPalette &palette = mPalettes[index];
  const bool custom = TunicColorCustom(color);
  if (!custom && !palette.Applied) return;
  const char *why = nullptr;
  const auto site = FindChildTunicSite(model, why);
  // The local Link's look, for the log line.
  if (index == kLocalTunicPalette)
    mChildTunic = site ? ChildTunicStatus{"found", static_cast<std::uint32_t>(site->Count), site->Sources[0],
                                          site->Bound[0]}
                       : ChildTunicStatus{why};
  if (!site) {
    palette.Applied = false;
    return;
  }
  const std::uint32_t block = palette.Block, keys = block + kPaletteChildKeys;
  const bool owned = PaletteOwned(palette, site->TextureBytes, site->Alpha);
  const auto ours = [&](std::uint32_t material) {
    return block != 0U && Peek(material + kMaterialListCount) == 1U && Peek(material + kMaterialListKeys) == keys;
  };
  const auto flag = [&](std::uint32_t material, std::uint8_t value) {
    if (!mMemory.Write8(material + kMaterialChannelFlags, value))
      throw std::runtime_error("Link ghost cannot write the tunic material");
  };
  if (!custom || palette.Refused || !owned) {
    if (custom && !palette.Refused && !owned && !mPaletteRequest)
      mPaletteRequest = PaletteRequest{index, site->TextureBytes, site->Alpha};
    // Undone in two frames: the game's textures bound again from our list,
    // then the material's (empty) lists back and its channel unflagged.
    bool undoing = false;
    for (std::size_t at = 0; at < site->Count; ++at) {
      const std::uint32_t material = site->Materials[at];
      if (!ours(material)) continue;
      const std::uint32_t entry = block + kPaletteChildList + 4U * static_cast<std::uint32_t>(at);
      const std::uint32_t original = site->Bound[site->Slots[at]];
      if (owned && Peek(entry) != original) {
        Write32(entry, original);
        flag(material, 1U);
        undoing = true;
        continue;
      }
      flag(material, 0U);
      Write32(material + kMaterialListCount, 0U);
      Write32(material + kMaterialListKeys, 0U);
      Write32(material + kMaterialListValues, 0U);
    }
    palette.Applied = undoing;
    return;
  }
  const std::uint32_t stride = PaletteStride(site->TextureBytes);
  for (std::uint32_t slot = 0; slot < kChildTunicTextures.size(); ++slot) {
    const std::uint32_t source = site->Sources[slot];
    if (source == 0U || (Read32(block + kPaletteMade + 4U * slot) == color &&
                         Read32(block + kPaletteSource + 4U * slot) == source))
      continue;
    std::vector<std::uint8_t> original(site->TextureBytes), recoloured;
    if (mMemory.ReadBytes(source, original)) recoloured = RecolorGreenCloth(original, site->Alpha, TunicColorRgb(color));
    if (recoloured.size() != site->TextureBytes ||
        !mMemory.WriteBytes(block + kPaletteTextures + slot * stride, recoloured)) {
      // The game's colour from the next frame, until a Reset.
      Fail("tunic_texture");
      palette.Refused = true;
      return;
    }
    Write32(block + kPaletteMade + 4U * slot, color);
    Write32(block + kPaletteSource + 4U * slot, source);
    ++mTunicTextures;
  }
  Write32(keys, 0U);
  bool applied = false;
  for (std::size_t at = 0; at < site->Count; ++at) {
    const std::uint32_t material = site->Materials[at];
    // A material with a list of its own (an animation) is not taken.
    if (!ours(material) && Peek(material + kMaterialListCount) != 0U) continue;
    const std::uint32_t entry = block + kPaletteChildList + 4U * static_cast<std::uint32_t>(at);
    Write32(entry, block + kPaletteTextures + site->Slots[at] * stride);
    Write32(material + kMaterialListKeys, keys);
    Write32(material + kMaterialListValues, entry);
    if (!mMemory.Write16(material + kMaterialListIndex, 0U))
      throw std::runtime_error("Link ghost cannot write the tunic material");
    Write32(material + kMaterialListCount, 1U);
    flag(material, 1U);
    applied = true;
  }
  palette.Applied = applied;
}

bool LinkGhostRuntime::LocalTunicPending() const noexcept {
  return mPalettes[kLocalTunicPalette].Applied || std::any_of(mLocalColors.begin(), mLocalColors.end(), TunicColorCustom);
}

std::optional<std::uint32_t> LinkGhostRuntime::CallPaletteAllocate(GuestState &state) {
  mCaller = state;
  mCallerPc = kLinkGhostPlayerUpdate;
  state.r[0] = 0x10000U;
  state.r[1] = 0x101U;
  state.r[2] = 0U;
  state.r[3] = PaletteBlockBytes(mPaletteRequest->TextureBytes);
  return Call(state, Step::Palette, kLinkGhostLinearAllocate, {});
}

void LinkGhostRuntime::FinishPaletteAllocate(std::uint32_t block) {
  const PaletteRequest request = *mPaletteRequest;
  mPaletteRequest.reset();
  TunicPalette &palette = mPalettes[request.Index];
  const std::uint32_t bytes = PaletteBlockBytes(request.TextureBytes);
  if (block < kLinkGhostLinearHeapBase || block > kLinkGhostLinearHeapEnd - bytes || block % kPaletteAlign != 0U) {
    Fail("tunic_allocate");
    palette.Refused = true;
    return;
  }
  Write32(block, kPaletteMagic);
  Write32(block + kPaletteSelf, block);
  Write32(block + kPaletteBytes, request.TextureBytes);
  Write32(block + kPaletteAlpha, request.Alpha ? 1U : 0U);
  for (std::uint32_t tunic = 0; tunic < kTunicCount; ++tunic) {
    Write32(block + kPaletteList + 4U * tunic, 0U);
    Write32(block + kPaletteMade + 4U * tunic, kTunicDefault);
    Write32(block + kPaletteSource + 4U * tunic, 0U);
  }
  palette.Block = block;
}

void LinkGhostRuntime::FinishInit() {
  Slot &slot = mSlots[mStepSlot];
  const std::uint32_t model = Read32(slot.Actor + kLinkGhostSkel + kSkelModel);
  // The tunic is a frame of the material animation, not played.
  if (const std::uint32_t material = Read32(model + kModelMaterial); material != 0U) {
    Write32(material + kMaterialSpeed, Bits(0.0F));
    if (!mMemory.Write8(material + kMaterialMode, 0U))
      throw std::runtime_error("Link ghost cannot write the tunic animation");
  }
  const auto *remote = FindRemote(slot.Player);
  if (remote != nullptr && remote->Pose) {
    WritePose(slot, *remote->Pose);
    slot.Posed = true;
  }
}

std::optional<std::uint32_t> LinkGhostRuntime::Return(GuestState &state) {
  if (state.r[13] != mCaller.r[13] - kCallFrame || state.thread_pointer != mCaller.thread_pointer)
    throw std::runtime_error("Link ghost re-entry caller does not match");
  const Step step = mStep;
  mStep = Step::None;
  switch (step) {
  case Step::Spawn: {
    const std::uint32_t actor = state.r[0];
    if (actor == 0U || !IsGhostActor(actor)) {
      Fail("spawn");
      break;
    }
    // Room -1: the ghost stays across room changes.
    if (!mMemory.Write8(actor + kActorRoom, 0xFFU))
      throw std::runtime_error("Link ghost cannot write the actor room");
    // Drawn only in view (Actor_Init left the title's zone), before any walk.
    SetCulling(actor);
    std::uint16_t params = 0U;
    (void)mMemory.Read16(actor + kActorParams, &params);
    Slot &slot = mSlots[mStepSlot];
    slot = {};
    slot.Used = true;
    slot.Player = static_cast<std::uint8_t>(params & ~kLinkGhostParamsMask);
    slot.Actor = actor;
    ++mSpawns;
    return CallInit(state);
  }
  case Step::Init: {
    ++mInits;
    Slot &slot = mSlots[mStepSlot];
    if (const char *reason = CheckSkeleton(slot.Actor)) {
      // Never drawn: the skeleton is freed at its destroy.
      Fail(reason);
      Kill(slot.Actor);
      slot.Killed = true;
      break;
    }
    const std::uint32_t model = Read32(slot.Actor + kLinkGhostSkel + kSkelModel);
    const std::uint32_t material = Read32(model + kModelMaterial);
    const auto *remote = FindRemote(slot.Player);
    const bool adult = remote != nullptr && remote->Pose ? remote->Pose->Age == 0U
                                                         : Read32(kLinkGhostSaveAge) == 0U;
    const std::uint32_t tunic = adult && material != 0U ? TunicAnimation(Read32(mStepPlayer + kPlayerZarInfo)) : 0U;
    if (tunic != 0U) {
      state = mCaller;
      state.r[0] = material;
      state.r[1] = tunic;
      return Call(state, Step::Tunic, kLinkGhostMatAnimInit, {});
    }
    FinishInit();
    break;
  }
  case Step::Tunic:
    FinishInit();
    break;
  case Step::Draw:
    ++mDraws;
    break;
  case Step::Palette:
    FinishPaletteAllocate(state.r[0]);
    break;
  case Step::Free:
    ++mFrees;
    if (Slot *slot = FindSlot(mStepActor)) *slot = {};
    std::erase(mOrphans, mStepActor);
    break;
  case Step::None:
    break;
  }
  state = mCaller;
  return std::nullopt;
}

std::optional<std::uint32_t> LinkGhostRuntime::PlayerUpdate(GuestState &state, bool compiled) {
  std::uint32_t play = 0U;
  std::uint8_t type = 0U;
  if (!mMemory.Read32(kNativeGameStatePointer, &play) || play == 0U ||
      !mMemory.Read8(play + kNativeGameStateTypeOffset, &type) || type != kNativeGameStatePlay)
    return std::nullopt;
  const std::uint32_t player = Read32(play + kLinkGhostPlayPlayer);
  // Only the title's Player_Update(player, play).
  if (player == 0U || state.r[0] != player) return std::nullopt;
  mStepPlay = play;
  mStepPlayer = player;
  // Gameplay only: not the title demo (Link on Epona in a play state),
  // which the capture refuses too.
  const bool gameplay = Read32(kLinkGhostGameMode) == 0U;
  if (mEcho) PushEcho();
  if (mScanPending) {
    mScanPending = false;
    Scan(play);
  }
  // The local Link's tunic colours: an adult's palette, a child's textures.
  if (LocalTunicPending()) {
    const std::uint32_t animation = player + kLinkGhostPlayerTunicAnimation;
    const std::uint32_t age = Read32(kLinkGhostSaveAge);
    if (age == 0U && Read32(animation + kAnimationCmab) == TunicAnimation(Read32(player + kPlayerZarInfo)))
      ApplyTunicColors(kLocalTunicPalette, animation, mLocalColors);
    else if (age == 1U)
      ApplyChildTunicColor(kLocalTunicPalette, Peek(player + 0x254U + kSkelModel).value_or(0U), mLocalColors[0]);
    else
      mPalettes[kLocalTunicPalette].Applied = false;
  }
  std::uint16_t scene = 0U;
  if (!mMemory.Read16(play + kNativePlaySceneOffset, &scene))
    throw std::runtime_error("Link ghost cannot read the scene");
  const std::uint32_t age = Read32(kLinkGhostSaveAge);
  const bool cutscene = (Read32(player + kPlayerStateFlags1) & kPlayerCutscene) != 0U;
  const auto matches = [&](const LinkGhostPose &pose) {
    return pose.Age == age && pose.Scene == static_cast<std::int16_t>(scene);
  };
  for (Slot &slot : mSlots) {
    if (!slot.Used) continue;
    // Gone without our destroy hook seeing it (a state load, a scene left
    // outside compiled code).
    if (!ActorListed(play, slot.Actor) || !IsGhostActor(slot.Actor)) {
      slot = {};
      continue;
    }
    if (slot.Killed) continue;
    const auto *remote = FindRemote(slot.Player);
    const LinkGhostPose *pose = remote != nullptr && remote->Pose ? &*remote->Pose : nullptr;
    if (!gameplay || remote == nullptr || (pose != nullptr && !matches(*pose))) {
      Kill(slot.Actor);
      slot.Killed = true;
      slot.Visible = false;
      continue;
    }
    const bool initialized = Read32(slot.Actor + kLinkGhostSkel + kSkelModel) != 0U;
    if (pose != nullptr && initialized) {
      WritePose(slot, *pose);
      slot.Posed = true;
      // The colour its pose carries for the tunic it wears (a child's the
      // Kokiri one).
      const auto index = static_cast<std::size_t>(&slot - mSlots.data());
      const TunicColor color = TunicColorCustom(pose->Color) ? pose->Color : kTunicDefault;
      const std::uint32_t model = Read32(slot.Actor + kLinkGhostSkel + kSkelModel);
      if (pose->Age == 0U) {
        TunicColors wanted{};
        if (pose->Tunic >= 0 && static_cast<std::size_t>(pose->Tunic) < kTunicCount)
          wanted[static_cast<std::size_t>(pose->Tunic)] = color;
        ApplyTunicColors(index, Read32(model + kModelMaterial), wanted);
      } else {
        ApplyChildTunicColor(index, model, color);
      }
    }
    slot.Visible = pose != nullptr && initialized && !cutscene;
    if (slot.Visible) ++mShown;
  }
  // A tunic palette's block, before the ghosts' calls (it is asked once).
  if (compiled && mPaletteRequest) return CallPaletteAllocate(state);
  if (!compiled || !gameplay) return std::nullopt;
  // At most one native sequence a frame: a skeleton, else a spawn.
  for (std::size_t index = 0; index < mSlots.size(); ++index) {
    const Slot &slot = mSlots[index];
    if (!slot.Used || slot.Killed || Read32(slot.Actor + kLinkGhostSkel + kSkelModel) != 0U) continue;
    mCaller = state;
    mCallerPc = kLinkGhostPlayerUpdate;
    mStepSlot = index;
    return CallInit(state);
  }
  const auto free = std::find_if(mSlots.begin(), mSlots.end(), [](const Slot &slot) { return !slot.Used; });
  if (free == mSlots.end()) return std::nullopt;
  std::uint8_t actors = 0U;
  if (!mMemory.Read8(play + kLinkGhostPlayActorContext + kActorContextCount, &actors) || actors >= kActorLimit)
    return std::nullopt;
  for (const auto &remote : mEcho ? mEchoRemote : mRemotes) {
    if (!remote.Pose || remote.Player > 3U || GhostActor(remote.Player) != 0U || !matches(*remote.Pose))
      continue;
    if (!PatchInitData()) return std::nullopt;
    mCaller = state;
    mCallerPc = kLinkGhostPlayerUpdate;
    mStepSlot = static_cast<std::size_t>(free - mSlots.begin());
    // Actor_Spawn(actorCtx, play, id, x, y, z (s0-s2), rotX, rotY, rotZ,
    // params, initImmediately 0).
    state.r[0] = play + kLinkGhostPlayActorContext;
    state.r[1] = play;
    state.r[2] = kLinkGhostActorId;
    state.r[3] = 0U;
    for (std::size_t axis = 0; axis < 3U; ++axis) state.vfp[axis] = Bits(remote.Pose->Position[axis]);
    const std::array<std::uint32_t, 4> stack{0U, 0U, std::uint32_t{kLinkGhostParamsMagic} | remote.Player, 0U};
    return Call(state, Step::Spawn, kLinkGhostActorSpawn, stack);
  }
  return std::nullopt;
}

std::optional<std::uint32_t> LinkGhostRuntime::Execute(std::uint32_t pc, GuestState &state, bool compiled) {
  if (mStep != Step::None) return pc == mCallerPc ? Return(state) : std::nullopt;
  switch (pc) {
  case kLinkGhostPlayerUpdate:
    return PlayerUpdate(state, compiled);
  case kLinkGhostDrawReturn: {
    // Actor_Draw after the draw callback: r4 the actor.
    const std::uint32_t actor = state.r[4];
    Slot *slot = FindSlot(actor);
    if (!compiled || slot == nullptr || slot->Killed || !slot->Posed || !slot->Visible) return std::nullopt;
    if (const char *reason = CheckSkeleton(actor)) {
      Fail(reason);
      Kill(actor);
      slot->Killed = true;
      slot->Visible = false;
      return std::nullopt;
    }
    mCaller = state;
    mCallerPc = pc;
    mStepActor = actor;
    // SkelAnime_DrawOpa(skel, modelMtx, overrideLimbDraw 0, postLimbDraw 0, actor, 0).
    state.r[0] = actor + kLinkGhostSkel;
    state.r[1] = actor + kActorModelMatrix;
    state.r[2] = 0U;
    state.r[3] = 0U;
    const std::array<std::uint32_t, 2> stack{actor, 0U};
    return Call(state, Step::Draw, kLinkGhostSkelDrawOpa, stack);
  }
  case kLinkGhostActorDestroy: {
    // Actor_Destroy(actor, play): r0 the actor.
    const std::uint32_t actor = state.r[0];
    Slot *slot = FindSlot(actor);
    const bool orphan = std::find(mOrphans.begin(), mOrphans.end(), actor) != mOrphans.end();
    if (slot == nullptr && !orphan) return std::nullopt;
    const bool initialized = IsGhostActor(actor) && Read32(actor + kLinkGhostSkel + kSkelModel) != 0U;
    if (!initialized || !compiled) {
      if (initialized) ++mMissedFrees;
      if (slot != nullptr) *slot = {};
      std::erase(mOrphans, actor);
      return std::nullopt;
    }
    mCaller = state;
    mCallerPc = pc;
    mStepActor = actor;
    state.r[0] = actor + kLinkGhostSkel;
    return Call(state, Step::Free, kLinkGhostSkelFree, {});
  }
  default:
    return std::nullopt;
  }
}

std::optional<std::string> LinkGhostRuntime::TakeLogLine() {
  // A repeated failure logs only when its reason changes (a retry each frame
  // would otherwise write a line each frame).
  const std::array<std::uint64_t, 11> now{mEcho ? 1U : 0U, Ghosts(), mSpawns, mInits, mFrees, mKills, mAdopted,
                                          reinterpret_cast<std::uintptr_t>(mLastFailure), mMissedFrees,
                                          mInitDataRefused ? 1U : 0U, mTunicTextures};
  if (mLogged == now && mChildTunicLogged == mChildTunic) return std::nullopt;
  mLogged = now;
  mChildTunicLogged = mChildTunic;
  // Where the local child's tunic was looked for, once it was.
  char child[96] = "";
  if (mChildTunic.Reason != nullptr)
    std::snprintf(child, sizeof(child), " child_tunic=%s materials=%u source=0x%08X bound=0x%08X", mChildTunic.Reason,
                  static_cast<unsigned>(mChildTunic.Materials), static_cast<unsigned>(mChildTunic.Source),
                  static_cast<unsigned>(mChildTunic.Bound));
  const auto number = [](std::optional<std::uint64_t> value) {
    return value ? std::to_string(*value) : std::string("?");
  };
  std::uint32_t skeletons = 0U;
  const bool skeletonsRead = mMemory.Read32(kLinkGhostSkeletonCounter, &skeletons);
  char line[640];
  std::snprintf(line, sizeof(line),
                "link_ghost: echo=%s remotes=%zu ghosts=%zu spawns=%llu inits=%llu draws=%llu shown=%llu frees=%llu "
                "kills=%llu adopted=%llu failures=%llu missed_frees=%llu link_skeletons=%s zelda_free=%s "
                "system_free=%s tunic_textures=%llu tunic_block=0x%08X%s%s%s",
                mEcho ? "on" : "off", (mEcho ? mEchoRemote : mRemotes).size(), Ghosts(),
                static_cast<unsigned long long>(mSpawns), static_cast<unsigned long long>(mInits),
                static_cast<unsigned long long>(mDraws), static_cast<unsigned long long>(mShown),
                static_cast<unsigned long long>(mFrees),
                static_cast<unsigned long long>(mKills), static_cast<unsigned long long>(mAdopted),
                static_cast<unsigned long long>(mFailures), static_cast<unsigned long long>(mMissedFrees),
                skeletonsRead ? std::to_string(static_cast<std::int32_t>(skeletons)).c_str() : "?",
                number(ArenaFreeBytes(mMemory, kLinkGhostZeldaArena)).c_str(),
                number(ArenaFreeBytes(mMemory, kLinkGhostSystemArena)).c_str(),
                static_cast<unsigned long long>(mTunicTextures),
                static_cast<unsigned>(mPalettes[kLocalTunicPalette].Block),
                mLastFailure != nullptr ? " last_failure=" : "", mLastFailure != nullptr ? mLastFailure : "", child);
  return std::string(line);
}

} // namespace Oot3dNativeGame
