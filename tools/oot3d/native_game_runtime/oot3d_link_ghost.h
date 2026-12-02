#pragma once

// Link ghosts: other players drawn as Link (LAN multiplayer), and the
// "Echo ghost (test)" (L3+R3 > Game > Gameplay, config/echo_ghost, present =
// on; off by default), which replays the local Link 60 game frames late and
// 60 units to his side through the same path, with no network.
//
// A ghost is a game actor: EnSda (ACTOR_EN_SDA 0x013A), whose init, destroy,
// update and draw are empty (EUR 0x0018EA04, 0x0018EA08, 0x001DE28C,
// 0x001DE288) and whose object is gameplay_keep (1). Its init data (EUR
// 0x0052EABC, actor table 0x0050CD84 + 0x13A * 0x20 + 0x14) is patched once,
// right before the first spawn, to the NPC category and an instance holding a
// SkelAnime (+0x1A4) and Link's 25-limb joint table (+0x228). Each step is a
// native call issued from an existing block-entry hook (no AOT regeneration),
// which points r14 at the hook so the call returns into it; the return
// restores the caller's registers and the block runs natively:
//
//   Player_Update entry (0x001E1B54): Actor_Spawn(0x013A, params 0x4C40 | the
//     player id), then SkelAnime_InitLink with the local Player's model
//     (zarInfo +0x24E0, cmbMan +0x24DC) and the ghost's model context (the
//     pointer at actor +0x178, as every native caller passes it) and, adult,
//     MaterialAnimation_Init with his tunic animation; every frame the pose
//     (position, rotation, the joint table, the mesh groups, the tunic
//     frame) is written to memory.
//     Removing a ghost is Actor_Kill's three writes (draw, update, flag 1).
//   Actor_Draw after the actor's draw callback (0x002D6314, r4 the actor;
//     its model matrix +0x148 is this frame's and its lights are bound):
//     SkelAnime_DrawOpa(skel, actor + 0x148, 0, 0, actor, 0), as native
//     actors call it, once the skeleton checks out (its joint table ours,
//     no morph table, at most 25 limbs, a model and a model context); a
//     ghost that fails is killed instead, and the reason logged.
//   Actor_Destroy entry (0x002D644C, r0 the actor): SkelAnime_Free2(skel),
//     before the actor's model context goes.
//
// Culling: EnSda's flags (init data +0x04, 0x30; Actor_Spawn copies them to
// the actor's +0x04 at 0x00373A20) always update (0x10) and always draw
// (0x20). Actor_DrawAll (0x00461904) draws an actor flagged 0x20 or 0x40,
// the in-view bit its culling test sets each frame from the projected
// position (+0xEC..+0xF8, from the play state's culling matrix at +0x5BB4)
// and the uncull zone (+0xFC forward, +0x100 scale, +0x104 downward;
// Actor_Init 0x004A31E0 sets 1000, 350, 700). The init data patch drops 0x20
// (0x10 stays: the update is empty, the pose comes from Player_Update) and
// each spawned or adopted ghost gets a Link-sized zone that never culls by
// distance, so a ghost behind or beside the camera skips Actor_Draw, and
// with it the draw hook's SkelAnime_DrawOpa. The presented-width extension
// (oot3d_native_a32_actor_visibility.h) widens the test as for every actor.
//
// A ghost exists only in gameplay (a play state in gameMode 0: not the title
// demo), draws only at the local Link's age (the model is his own object)
// and in his scene, and not while he is in a cutscene. At most three. With
// the echo off and no remote poses nothing is spawned and no call is issued;
// after a state load the loaded actors with the ghost id and params are
// adopted (or killed when there is no pose for them).
//
// Tunic colours (oot3d_tunic_colors.h), at the same Player_Update entry: a
// Link (the local one in any play state, title demo included, and each
// ghost with the colour its pose carries) whose tunic has a custom colour
// draws it from an address list of his own: one block of the SDK linear
// heap per Link (allocator 0x002A8BDC, called as the other steps, kept for
// the session) holds the list and the recoloured textures. An adult's
// material's list pointer (+0x120) and channel flag are written each frame
// (the game's colours put the archive's list back); a child's tunic
// materials get a list of one and the flag (the game's colour binds his
// textures again from it, then empties it). Nothing is allocated or written
// while every colour is the game's.

#include "oot3d_native_a32_memory.h"
#include "oot3d_native_area.h"
#include "oot3d_tunic_colors.h"
#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <vector>

namespace Oot3dNativeGame {

// Hook PCs (all block-entry hooks of the window already: base,
// pica_composition), sorted.
inline constexpr std::uint32_t kLinkGhostPlayerUpdate = 0x001E1B54U;
inline constexpr std::uint32_t kLinkGhostDrawReturn = 0x002D6314U;
inline constexpr std::uint32_t kLinkGhostActorDestroy = 0x002D644CU;
inline constexpr std::array<std::uint32_t, 3> kLinkGhostHookPcs{
    kLinkGhostPlayerUpdate, kLinkGhostDrawReturn, kLinkGhostActorDestroy};

// Native calls (EUR; AOT entries of the title module).
inline constexpr std::uint32_t kLinkGhostActorSpawn = 0x003738D0U;
inline constexpr std::uint32_t kLinkGhostSkelInitLink = 0x003413ECU;
inline constexpr std::uint32_t kLinkGhostSkelDrawOpa = 0x0035E240U;
inline constexpr std::uint32_t kLinkGhostSkelFree = 0x00350BE0U;
inline constexpr std::uint32_t kLinkGhostMatAnimInit = 0x00372D94U;
// The SDK linear heap's allocator (r0 0x10000, r1 0x101, r2 0, r3 bytes;
// oot3d_guest_ui_mesh.h): GPU-addressable memory for the tunic textures.
inline constexpr std::uint32_t kLinkGhostLinearAllocate = 0x002A8BDCU;
inline constexpr std::uint32_t kLinkGhostLinearHeapBase = 0x14000000U;
inline constexpr std::uint32_t kLinkGhostLinearHeapEnd = 0x1C000000U;

// The ghost actor and its init data.
inline constexpr std::uint16_t kLinkGhostActorId = 0x013AU;
inline constexpr std::uint32_t kLinkGhostActorTable = 0x0050CD84U;
inline constexpr std::uint32_t kLinkGhostInitData = 0x0052EABCU;
inline constexpr std::uint32_t kLinkGhostNativeDraw = 0x001DE288U;
inline constexpr std::uint8_t kLinkGhostCategory = 4U; // ACTORCAT_NPC
inline constexpr std::uint16_t kLinkGhostParamsMagic = 0x4C40U;
inline constexpr std::uint16_t kLinkGhostParamsMask = 0xFFFCU;
inline constexpr std::uint32_t kLinkGhostSkel = 0x1A4U;
inline constexpr std::uint32_t kLinkGhostJoints = 0x228U;
inline constexpr std::uint32_t kLinkGhostInstanceSize = 0x73CU;
// Flags (init data and actor +0x04): EnSda's, the always-draw bit and the
// ghost's (always update only).
inline constexpr std::uint32_t kLinkGhostNativeFlags = 0x30U;
inline constexpr std::uint32_t kLinkGhostFlagDrawAlways = 0x20U;
inline constexpr std::uint32_t kLinkGhostFlags = kLinkGhostNativeFlags & ~kLinkGhostFlagDrawAlways;
// The ghost's uncull zone (actor +0xFC, +0x100, +0x104), in the culling
// projection's units (about world units times 1 across and 1.7 up at a 60
// degree view). Forward: far past any room's view, no distance cull (the
// title's 1000 + 350 hid a player 1350 units ahead; the ghost was always
// drawn before). Scale and downward: a 100-unit reach from his feet (a
// sword swing, a raised hammer) stays inside down to a view about 35
// degrees high, and a ghost more than 200 behind the camera or that far
// past a side is culled (the defaults, 350 and 700, kept him drawn up to
// 350 behind).
inline constexpr float kLinkGhostCullForward = 20000.0F;
inline constexpr float kLinkGhostCullScale = 200.0F;
inline constexpr float kLinkGhostCullDownward = 300.0F;

inline constexpr std::size_t kLinkGhostMaxGhosts = 3U;
inline constexpr std::uint32_t kLinkGhostLimbs = 25U;
inline constexpr std::uint32_t kLinkGhostJointBytes = kLinkGhostLimbs * 0x34U; // 0x514
inline constexpr std::size_t kLinkGhostEchoDelay = 60U;      // game frames
inline constexpr float kLinkGhostEchoOffset = 60.0F;         // units to the side
// The randomizer's puppet lowers a child posed by a copied joint table.
inline constexpr float kLinkGhostChildOffsetY = 12.5F;

// Game memory the capture and the runtime read (EUR).
inline constexpr std::uint32_t kLinkGhostSaveAge = 0x00587958U + 0x04U; // 0 adult, 1 child
// SaveContext gameMode (s32, +0x14E4): 0 normal gameplay; the title demo,
// file select and the credits are not.
inline constexpr std::uint32_t kLinkGhostGameMode = 0x00587958U + 0x14E4U;
inline constexpr std::uint32_t kLinkGhostPlayActorContext = 0x208CU;
inline constexpr std::uint32_t kLinkGhostPlayPlayer = 0x20ACU;
inline constexpr std::uint32_t kLinkGhostZeldaArena = 0x005A2E3CU;
inline constexpr std::uint32_t kLinkGhostSystemArena = 0x00565500U;
// SkelAnime_InitLink adds one to this word, SkelAnime_Free2 takes one off.
inline constexpr std::uint32_t kLinkGhostSkeletonCounter = 0x0050C058U + 0x08U;
// Player: the tunic's MaterialAnimation (tunicTexAnim; subSAM10, cmabMan,
// frame), set up by the Player's init with ZAR_GetCMABByIndex(zarInfo, 2).
inline constexpr std::uint32_t kLinkGhostPlayerTunicAnimation = 0x2704U;

// Read by the runtime at each host frame, written by the panel.
inline std::atomic<bool> &EchoGhostEnabled() noexcept {
  static std::atomic<bool> enabled{false};
  return enabled;
}
inline constexpr const char *kEchoGhostConfigName = "echo_ghost";
inline bool ReadEchoGhostEnabled(const std::filesystem::path &config) {
  std::error_code error;
  return std::filesystem::exists(config / kEchoGhostConfigName, error);
}
// Creates (on) or removes (off) the file; false if that failed.
inline bool SaveEchoGhostEnabled(const std::filesystem::path &config, bool enabled) {
  std::error_code error;
  if (!enabled) {
    std::filesystem::remove(config / kEchoGhostConfigName, error);
    return !error;
  }
  std::filesystem::create_directories(config, error);
  std::ofstream file(config / kEchoGhostConfigName, std::ios::trunc);
  return static_cast<bool>(file);
}

// One player's Link for a frame.
struct LinkGhostPose {
  std::int16_t Scene = -1;
  std::int8_t Room = -1;
  std::uint8_t Age = 0U; // 0 adult, 1 child
  std::array<float, 3> Position{};
  std::array<std::int16_t, 3> Rotation{}; // shape.rot
  std::array<std::uint32_t, 2> MeshMasks{}; // mesh groups 0..31, 32..63
  std::int8_t Tunic = 0;
  std::uint32_t Color = 0U; // the worn tunic's colour: 0xRRGGBBFF, 0 the game's (oot3d_tunic_colors.h)
  std::array<std::uint8_t, kLinkGhostJointBytes> Joints{}; // Player +0x2D8 as in memory
  bool operator==(const LinkGhostPose &) const = default;
};

struct LinkGhostRemote {
  std::uint8_t Player = 0U; // 0..3
  // Absent: the player is known but has no pose now (a ghost stays, hidden).
  std::optional<LinkGhostPose> Pose;
};

// A joint-table entry (0x34 bytes; the joint blend 0x002D4258 and the
// per-limb lerp 0x0030F6E4 read it): a 3x4 float matrix by rows, the 3x3
// rotation in floats 0-2, 4-6, 8-10 (rows X, Y, Z: the blend renormalises X,
// rebuilds Z = X x Y and Y = Z x X, so they are unit and orthogonal there,
// though a decoded frame may carry scale) and the translation in floats 3, 7
// and 11 (only the root's blends; the other limbs keep their bone offset),
// then a word at +0x30 that neither touches (the 12-float copy 0x00372224
// stops before it).
inline constexpr std::uint32_t kLinkGhostJointSize = 0x34U;

// Wire form, version 2: 'L' 'G', version, then the fields little-endian in
// declaration order, then each of the 25 joints as: f32 s, the largest
// |element| of its 3x3, the nine elements as s16 (element / s * 32767,
// rounded), its three translation floats and the +0x30 word as they are.
// One element is then within s / 65534 of the original (under 1e-3 degrees
// for a unit rotation); the translations are exact. 988 bytes: one datagram under
// the 1150-byte payload limit of a 1280-byte MTU (version 1 sent the 1300-byte
// table raw and is refused). Color, unused before tunic colours, is 0 from
// older peers (the game's colours), which ignore it in turn.
inline constexpr std::uint8_t kLinkGhostPoseVersion = 2U;
inline constexpr std::size_t kLinkGhostJointEncodedSize = 4U + 9U * 2U + 3U * 4U + 4U;
inline constexpr std::size_t kLinkGhostPoseEncodedSize =
    3U + 2U + 1U + 1U + 12U + 6U + 8U + 1U + 4U + kLinkGhostLimbs * kLinkGhostJointEncodedSize;
static_assert(kLinkGhostPoseEncodedSize <= 1150U, "a ghost pose must fit one datagram");
inline constexpr float kLinkGhostJointQuantum = 32767.0F;

inline std::vector<std::uint8_t> EncodeLinkGhostPose(const LinkGhostPose &pose) {
  std::vector<std::uint8_t> bytes;
  bytes.reserve(kLinkGhostPoseEncodedSize);
  const auto put = [&bytes](std::uint32_t value, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) bytes.push_back(static_cast<std::uint8_t>(value >> (8U * i)));
  };
  bytes.push_back('L');
  bytes.push_back('G');
  bytes.push_back(kLinkGhostPoseVersion);
  put(static_cast<std::uint16_t>(pose.Scene), 2U);
  put(static_cast<std::uint8_t>(pose.Room), 1U);
  put(pose.Age, 1U);
  for (const float axis : pose.Position) put(std::bit_cast<std::uint32_t>(axis), 4U);
  for (const std::int16_t axis : pose.Rotation) put(static_cast<std::uint16_t>(axis), 2U);
  for (const std::uint32_t mask : pose.MeshMasks) put(mask, 4U);
  put(static_cast<std::uint8_t>(pose.Tunic), 1U);
  put(pose.Color, 4U);
  for (std::uint32_t joint = 0; joint < kLinkGhostLimbs; ++joint) {
    std::array<float, 12> matrix{};
    std::uint32_t word = 0U;
    std::memcpy(matrix.data(), pose.Joints.data() + joint * kLinkGhostJointSize, sizeof(matrix));
    std::memcpy(&word, pose.Joints.data() + joint * kLinkGhostJointSize + 0x30U, 4U);
    float scale = 0.0F;
    for (std::uint32_t row = 0; row < 3U; ++row)
      for (std::uint32_t column = 0; column < 3U; ++column)
        scale = std::max(scale, std::fabs(matrix[row * 4U + column]));
    // A non-finite rotation goes as zeros.
    if (!std::isfinite(scale)) scale = 0.0F;
    put(std::bit_cast<std::uint32_t>(scale), 4U);
    for (std::uint32_t row = 0; row < 3U; ++row)
      for (std::uint32_t column = 0; column < 3U; ++column) {
        const float element = matrix[row * 4U + column];
        const float unit = scale > 0.0F && std::isfinite(element) ? element / scale : 0.0F;
        const auto quantum = static_cast<std::int16_t>(
            std::lround(std::clamp(unit, -1.0F, 1.0F) * kLinkGhostJointQuantum));
        put(static_cast<std::uint16_t>(quantum), 2U);
      }
    for (std::uint32_t row = 0; row < 3U; ++row) put(std::bit_cast<std::uint32_t>(matrix[row * 4U + 3U]), 4U);
    put(word, 4U);
  }
  return bytes;
}

inline std::optional<LinkGhostPose> DecodeLinkGhostPose(std::span<const std::uint8_t> bytes) {
  if (bytes.size() != kLinkGhostPoseEncodedSize || bytes[0] != 'L' || bytes[1] != 'G' ||
      bytes[2] != kLinkGhostPoseVersion)
    return std::nullopt;
  std::size_t at = 3U;
  const auto get = [&](std::size_t size) {
    std::uint32_t value = 0U;
    for (std::size_t i = 0; i < size; ++i) value |= std::uint32_t{bytes[at + i]} << (8U * i);
    at += size;
    return value;
  };
  LinkGhostPose pose;
  pose.Scene = static_cast<std::int16_t>(get(2U));
  pose.Room = static_cast<std::int8_t>(get(1U));
  pose.Age = static_cast<std::uint8_t>(get(1U));
  for (float &axis : pose.Position) axis = std::bit_cast<float>(get(4U));
  for (std::int16_t &axis : pose.Rotation) axis = static_cast<std::int16_t>(get(2U));
  for (std::uint32_t &mask : pose.MeshMasks) mask = get(4U);
  pose.Tunic = static_cast<std::int8_t>(get(1U));
  pose.Color = get(4U);
  if (pose.Age > 1U) return std::nullopt;
  for (const float axis : pose.Position)
    if (!std::isfinite(axis)) return std::nullopt;
  for (std::uint32_t joint = 0; joint < kLinkGhostLimbs; ++joint) {
    std::array<float, 12> matrix{};
    const float scale = std::bit_cast<float>(get(4U));
    if (!std::isfinite(scale) || scale < 0.0F) return std::nullopt;
    for (std::uint32_t row = 0; row < 3U; ++row)
      for (std::uint32_t column = 0; column < 3U; ++column)
        matrix[row * 4U + column] =
            static_cast<float>(static_cast<std::int16_t>(get(2U))) / kLinkGhostJointQuantum * scale;
    for (std::uint32_t row = 0; row < 3U; ++row) {
      matrix[row * 4U + 3U] = std::bit_cast<float>(get(4U));
      if (!std::isfinite(matrix[row * 4U + 3U])) return std::nullopt;
    }
    const std::uint32_t word = get(4U);
    std::memcpy(pose.Joints.data() + joint * kLinkGhostJointSize, matrix.data(), sizeof(matrix));
    std::memcpy(pose.Joints.data() + joint * kLinkGhostJointSize + 0x30U, &word, 4U);
  }
  return pose;
}

// The local Link's pose, from the play state's Player (memory reads only;
// guest code stopped or at a hook). Nothing outside gameplay (a play state in
// gameMode 0: not the title demo), without a Player, or while he is in a
// cutscene (stateFlags1 0x20000000).
// `Memory`: Read8/Read16/Read32 as oot3d::recomp::a32::MemoryBus has them.
template <typename Memory>
std::optional<LinkGhostPose> CaptureLinkGhostPose(Memory &memory) {
  std::uint32_t play = 0U, player = 0U, age = 0U, flags = 0U, skelModel = 0U, meshes = 0U, mode = 1U;
  std::uint8_t type = 0U, room = 0U, tunic = 0U;
  std::uint16_t scene = 0U, id = 0xFFFFU;
  if (!memory.Read32(kLinkGhostGameMode, &mode) || mode != 0U ||
      !memory.Read32(kNativeGameStatePointer, &play) || play == 0U ||
      !memory.Read8(play + kNativeGameStateTypeOffset, &type) || type != kNativeGameStatePlay ||
      !memory.Read32(play + kLinkGhostPlayPlayer, &player) || player == 0U ||
      !memory.Read16(player, &id) || id != 0U || !memory.Read32(player + 0x1710U, &flags) ||
      (flags & 0x20000000U) != 0U || !memory.Read16(play + kNativePlaySceneOffset, &scene) ||
      !memory.Read8(play + kNativePlayRoomOffset, &room) || !memory.Read32(kLinkGhostSaveAge, &age) ||
      age > 1U || !memory.Read8(player + 0x1A4U, &tunic))
    return std::nullopt;
  LinkGhostPose pose;
  pose.Scene = static_cast<std::int16_t>(scene);
  pose.Room = static_cast<std::int8_t>(room);
  pose.Age = static_cast<std::uint8_t>(age);
  pose.Tunic = static_cast<std::int8_t>(tunic);
  for (std::uint32_t axis = 0; axis < 3U; ++axis) {
    std::uint32_t bits = 0U;
    std::uint16_t rotation = 0U;
    if (!memory.Read32(player + 0x28U + 4U * axis, &bits) ||
        !memory.Read16(player + 0xBCU + 2U * axis, &rotation))
      return std::nullopt;
    pose.Position[axis] = std::bit_cast<float>(bits);
    pose.Rotation[axis] = static_cast<std::int16_t>(rotation);
  }
  // The skeleton's joint table (+0x2CC; the Player's own +0x2D8) and its
  // limb count (+0x2C8).
  std::uint32_t joints = 0U;
  std::uint8_t limbs = 0U;
  if (!memory.Read32(player + 0x2CCU, &joints) || joints == 0U || !memory.Read8(player + 0x2C8U, &limbs))
    return std::nullopt;
  const std::uint32_t words = std::min<std::uint32_t>(limbs, kLinkGhostLimbs) * 0x34U / 4U;
  for (std::uint32_t word = 0; word < words; ++word) {
    std::uint32_t value = 0U;
    if (!memory.Read32(joints + 4U * word, &value)) return std::nullopt;
    std::memcpy(pose.Joints.data() + 4U * word, &value, 4U);
  }
  // Mesh groups: saModel (skelAnime +0x28) +0x14 holds the count (+0x68) and
  // a visibility byte per group (+0x6C), as Model_IsMeshGroupUsed reads them.
  std::int32_t count = 0;
  std::uint32_t countBits = 0U, visibility = 0U;
  if (memory.Read32(player + 0x254U + 0x28U, &skelModel) && skelModel != 0U &&
      memory.Read32(skelModel + 0x14U, &meshes) && meshes != 0U &&
      memory.Read32(meshes + 0x68U, &countBits) && memory.Read32(meshes + 0x6CU, &visibility)) {
    count = std::min<std::int32_t>(std::bit_cast<std::int32_t>(countBits), 64);
    for (std::int32_t index = 0; index < count; ++index) {
      std::uint8_t visible = 0U;
      if (!memory.Read8(visibility + static_cast<std::uint32_t>(index), &visible)) return std::nullopt;
      if (visible != 0U) pose.MeshMasks[index / 32] |= 1U << (index % 32);
    }
  }
  // The body is always on, as the randomizer sends it (first person hides it).
  if (pose.Age == 0U)
    pose.MeshMasks[1] |= 0x6000U;
  else
    pose.MeshMasks[0] |= 0x7000000U;
  return pose;
}

class LinkGhostRuntime final {
public:
  explicit LinkGhostRuntime(NativeA32Memory &memory) : mMemory(memory) {}

  static std::span<const std::uint32_t> HookPcs() noexcept { return kLinkGhostHookPcs; }
  // Outside guest code, at each host frame: the echo option.
  void SetEchoEnabled(bool enabled);
  [[nodiscard]] bool EchoEnabled() const noexcept { return mEcho; }
  // Outside guest code (the host frame loop): the other players' poses,
  // replacing the last ones. Ghosts without a pose here are removed at the
  // next Player_Update (their memory is freed when the game destroys them).
  // While the echo is on, the echo ghost (player 0) is drawn instead.
  void SetRemotePoses(std::span<const LinkGhostRemote> remotes);
  // The poses last given (the ghosts drawn at the next Player_Update).
  [[nodiscard]] std::span<const LinkGhostRemote> RemotePoses() const noexcept { return mRemotes; }
  // Outside guest code, at each host frame: the local Link's tunic colours
  // (oot3d_tunic_colors.h; in split screen that player's own); the echo
  // ghost's poses and the poses sent to the other players carry them too.
  void SetLocalTunicColors(const TunicColors &colors) noexcept { mLocalColors = colors; }
  [[nodiscard]] const TunicColors &LocalTunicColors() const noexcept { return mLocalColors; }

  // Whether the hook at `pc` has anything to do.
  [[nodiscard]] bool ShouldObserve(std::uint32_t pc) const noexcept;
  // The pc to leave the compiled graph at with `state` (a native call that
  // returns to `pc`), or nothing: the block runs with `state`, unchanged or
  // the caller's registers restored after such a call. `compiled`: called
  // from whole-AOT code, the only place a call is issued.
  std::optional<std::uint32_t> Execute(std::uint32_t pc, oot3d::recomp::a32::GuestState &state,
                                       bool compiled);
  // A native call is in flight (its caller is host-held).
  [[nodiscard]] bool Pending() const noexcept { return mStep != Step::None; }
  // A state load: host state goes; the next Player_Update adopts or kills
  // the loaded ghost actors.
  void Reset() noexcept;

  // The game log line ("link_ghost: ..."), when a count other than draws
  // and shown changed since the last one; nothing otherwise. Reads the
  // arenas.
  [[nodiscard]] std::optional<std::string> TakeLogLine();

  [[nodiscard]] std::size_t Ghosts() const noexcept;
  [[nodiscard]] std::uint64_t Spawns() const noexcept { return mSpawns; }
  [[nodiscard]] std::uint64_t Inits() const noexcept { return mInits; }
  [[nodiscard]] std::uint64_t Draws() const noexcept { return mDraws; }
  // Ghost frames posed to draw (each ghost visible at a Player_Update): the
  // culled ones are about Shown() - Draws() (a paused game draws without
  // updating).
  [[nodiscard]] std::uint64_t Shown() const noexcept { return mShown; }
  [[nodiscard]] std::uint64_t Frees() const noexcept { return mFrees; }
  [[nodiscard]] std::uint64_t Kills() const noexcept { return mKills; }
  [[nodiscard]] std::uint64_t Adopted() const noexcept { return mAdopted; }
  [[nodiscard]] std::uint64_t Failures() const noexcept { return mFailures; }
  // Why the last failure refused a ghost (a log word), nullptr none.
  [[nodiscard]] const char *LastFailure() const noexcept { return mLastFailure; }
  [[nodiscard]] std::uint64_t MissedFrees() const noexcept { return mMissedFrees; }
  // Recoloured tunic textures made (oot3d_tunic_colors.h).
  [[nodiscard]] std::uint64_t TunicTextures() const noexcept { return mTunicTextures; }
  // The ghost actor of `player`, 0 if none.
  [[nodiscard]] std::uint32_t GhostActor(std::uint8_t player) const noexcept;
  // The ghost of `player` is drawn this frame (posed, not killed, the local
  // Link not in a cutscene): its name tag shows (oot3d_lan_overlay.h).
  [[nodiscard]] bool GhostShown(std::uint8_t player) const noexcept;

private:
  enum class Step : std::uint8_t { None, Spawn, Init, Tunic, Draw, Free, Palette };
  struct Slot {
    bool Used = false;
    std::uint8_t Player = 0U;
    std::uint32_t Actor = 0U;
    bool Killed = false;
    bool Posed = false;   // initialized and posed at least once
    bool Visible = false; // a pose this frame and no local cutscene
  };
  // A Link's tunic palette: his material's lists (+0x118 count, +0x11C keys,
  // +0x120 addresses), the channel whose flag (+7 + channel) rebinds it,
  // the archive's address list (cmabMan +0x18) and its textures' format.
  struct TunicSite {
    std::uint32_t Material = 0U;
    std::uint32_t Channel = 0U;
    std::uint32_t Values = 0U;
    std::uint32_t TextureBytes = 0U;
    bool Alpha = false; // ETC1A4, else ETC1
  };
  // Child Link's tunic: the instance's materials whose first texture is one
  // of kChildTunicTextures (which one each), those textures' data in his cmb
  // file and the addresses the game binds them at (the GL's copies).
  struct ChildTunicSite {
    std::array<std::uint32_t, 4> Materials{};
    std::array<std::uint8_t, 4> Slots{};
    std::size_t Count = 0U;
    std::array<std::uint32_t, kChildTunicTextures.size()> Sources{}; // 0: not in his model
    std::array<std::uint32_t, kChildTunicTextures.size()> Bound{};
    std::uint32_t TextureBytes = 0U;
    bool Alpha = false;
  };
  // The local child's last look for his tunic, for the log line: "found"
  // (materials taken, childlink_01's data and bound address) or why not.
  struct ChildTunicStatus {
    const char *Reason = nullptr;
    std::uint32_t Materials = 0U;
    std::uint32_t Source = 0U;
    std::uint32_t Bound = 0U;
    bool operator==(const ChildTunicStatus &) const = default;
  };
  // A linear heap block per Link (oot3d_link_ghost.cpp: its layout).
  struct TunicPalette {
    std::uint32_t Block = 0U;
    bool Refused = false; // the allocator gave nothing usable: not asked again before a Reset
    bool Applied = false; // his material holds the block's list
  };
  static constexpr std::size_t kLocalTunicPalette = kLinkGhostMaxGhosts; // after the ghosts' slots

  std::optional<std::uint32_t> PlayerUpdate(oot3d::recomp::a32::GuestState &state, bool compiled);
  // The call's return into its hook: the next call of the sequence, or the
  // caller's registers back.
  std::optional<std::uint32_t> Return(oot3d::recomp::a32::GuestState &state);
  std::optional<std::uint32_t> Call(oot3d::recomp::a32::GuestState &state, Step step, std::uint32_t target,
                                    std::span<const std::uint32_t> stackWords);
  std::optional<std::uint32_t> CallInit(oot3d::recomp::a32::GuestState &state);
  void FinishInit();
  void PushEcho();
  const LinkGhostRemote *FindRemote(std::uint8_t player) const noexcept;
  bool ActorListed(std::uint32_t play, std::uint32_t actor) const;
  bool IsGhostActor(std::uint32_t actor) const;
  void Scan(std::uint32_t play);
  void Kill(std::uint32_t actor);
  // The culling of a spawned or adopted ghost: no always-draw flag, the
  // ghost's uncull zone.
  void SetCulling(std::uint32_t actor);
  bool PatchInitData();
  void WritePose(const Slot &slot, const LinkGhostPose &pose);
  Slot *FindSlot(std::uint32_t actor) noexcept;
  std::uint32_t Read32(std::uint32_t address) const;
  void Write32(std::uint32_t address, std::uint32_t value);
  // A word of guest memory, if mapped (0 is never read).
  std::optional<std::uint32_t> Peek(std::uint32_t address) const;
  // A precondition failed: counted, the reason kept for the log line.
  void Fail(const char *reason) noexcept;
  // The skeleton the init left is the one the draw needs (its joint table
  // ours, no morph table, at most 25 limbs, a model); else the reason.
  const char *CheckSkeleton(std::uint32_t actor) const;
  // ZAR_GetCMABByIndex(zarInfo, 2) (0x00372F0C): the adult tunic animation, 0 none.
  std::uint32_t TunicAnimation(std::uint32_t zarInfo) const;
  // The palette `animation` (a MaterialAnimation) drives, if it is the tunic
  // archive's three textures and his material still lists them (or ours).
  std::optional<TunicSite> FindTunicSite(std::uint32_t animation) const;
  // The palette's block, if it is still ours (a state load may have taken it)
  // for textures of this size and format.
  bool PaletteOwned(const TunicPalette &palette, std::uint32_t textureBytes, bool alpha) const;
  // Points `animation`'s material at the archive's list (every wanted colour
  // the game's) or at palette `index`'s, the textures of the wanted colours
  // made first; without a block, asks for one (mPaletteRequest).
  void ApplyTunicColors(std::size_t index, std::uint32_t animation, const TunicColors &wanted);
  // His tunic's materials and textures, from the model (a
  // SkeletonAnimationModel: +0x10 its cmbMan and materials) and its cmb
  // file; else nothing and `why` the reason (a log word).
  std::optional<ChildTunicSite> FindChildTunicSite(std::uint32_t model, const char *&why) const;
  // Child Link: his tunic's materials listing palette `index`'s recoloured
  // textures (a list of one, the channel flagged each frame); the game's
  // colour binds his textures again from it, then gives the materials back.
  void ApplyChildTunicColor(std::size_t index, std::uint32_t model, TunicColor color);
  // The local Link wants a colour, or still holds one to undo.
  bool LocalTunicPending() const noexcept;
  std::optional<std::uint32_t> CallPaletteAllocate(oot3d::recomp::a32::GuestState &state);
  void FinishPaletteAllocate(std::uint32_t block);

  NativeA32Memory &mMemory;
  bool mEcho = false;
  std::deque<std::optional<LinkGhostPose>> mEchoBuffer;
  std::vector<LinkGhostRemote> mEchoRemote; // player 0, while the echo is on
  std::vector<LinkGhostRemote> mRemotes;
  std::array<Slot, kLinkGhostMaxGhosts> mSlots{};
  // Loaded ghost actors killed with no slot; freed at their destroy.
  std::vector<std::uint32_t> mOrphans;
  bool mScanPending = true;
  bool mInitDataPatched = false;
  bool mInitDataRefused = false;
  // The call in flight: its caller (Player_Update, Actor_Draw's callback
  // return or Actor_Destroy), the hook it returns to and its subject.
  Step mStep = Step::None;
  oot3d::recomp::a32::GuestState mCaller{};
  std::uint32_t mCallerPc = 0U;
  std::size_t mStepSlot = 0U;
  std::uint32_t mStepActor = 0U;
  std::uint32_t mStepPlay = 0U;
  std::uint32_t mStepPlayer = 0U;
  std::uint64_t mSpawns = 0U, mInits = 0U, mDraws = 0U, mShown = 0U, mFrees = 0U, mKills = 0U, mAdopted = 0U,
                mFailures = 0U, mMissedFrees = 0U;
  const char *mLastFailure = nullptr;
  std::optional<std::array<std::uint64_t, 11>> mLogged;
  TunicColors mLocalColors{};
  std::array<TunicPalette, kLinkGhostMaxGhosts + 1U> mPalettes{};
  // A block to allocate at the next Player_Update: its palette and textures.
  struct PaletteRequest {
    std::size_t Index = 0U;
    std::uint32_t TextureBytes = 0U;
    bool Alpha = false;
  };
  std::optional<PaletteRequest> mPaletteRequest;
  std::uint64_t mTunicTextures = 0U;
  ChildTunicStatus mChildTunic{};
  ChildTunicStatus mChildTunicLogged{};
};

} // namespace Oot3dNativeGame
