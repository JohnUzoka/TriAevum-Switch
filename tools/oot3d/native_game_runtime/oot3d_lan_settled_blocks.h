#pragma once

#include "oot3d_lan_puzzles.h"
#include "oot3d_native_room_spawns.h"
#include "oot3d_native_settled_ice_blocks.h"
#include "oot3d_native_settled_heavy_blocks.h"
#include "oot3d_native_settled_crates.h"
#include "oot3d_native_settled_other_blocks.h"

#include <stdexcept>
#include <string>
#include <utility>
namespace Oot3dNativeGame::LanSettledBlocks {

// Native family-specific settled consumers; no shared continuous physics.
inline constexpr std::uint16_t kActorId = 0x00FFU;
inline constexpr std::uint32_t kInit = 0x00255200U, kUpdate = 0x00286520U, kDestroy = 0x00255460U;
inline constexpr std::uint32_t kOnActor = 0x00184BB4U, kIdle = 0x00184EC8U;
inline constexpr std::uint32_t kPush = 0x003BD348U, kFall = 0x003BC024U;
inline constexpr std::uint32_t kDynaRebuild = 0x00477E44U, kFloorProbe = 0x00359464U;
inline constexpr std::size_t kMaxBlocks = 64U;
inline constexpr std::array<std::uint32_t, 31> kHookPcs{kInit, kDestroy, kUpdate,
  LanSettledIceBlocks::kGnd.Init, LanSettledIceBlocks::kGnd.Update, LanSettledIceBlocks::kGnd.Destroy,
  LanSettledIceBlocks::kObjects.Init, LanSettledIceBlocks::kObjects.Update, LanSettledIceBlocks::kObjects.Destroy,
  LanSettledHeavyBlocks::kInit, LanSettledHeavyBlocks::kDestroy, LanSettledHeavyBlocks::kUpdate,
  LanSettledHeavyBlocks::kBreakHook, LanSettledHeavyBlocks::kSpirit.Init,
  LanSettledHeavyBlocks::kSpirit.Destroy, LanSettledHeavyBlocks::kSpirit.Update,
  LanSettledCrates::kCrate.Init, LanSettledCrates::kCrate.Destroy, LanSettledCrates::kCrate.Update, LanSettledCrates::kRemovalHook,
  LanSettledOtherBlocks::kHs.Init, LanSettledOtherBlocks::kHs.Destroy, LanSettledOtherBlocks::kHs.Update,
  LanSettledOtherBlocks::kHasi.Init, LanSettledOtherBlocks::kHasi.Destroy, LanSettledOtherBlocks::kHasi.Update,
  0x002552C4U, 0x0027785CU, 0x002778E4U, 0x0028CA30U, 0x002316BCU};
inline auto HookPcs() noexcept { return std::span(kHookPcs); }
inline bool HookPc(std::uint32_t pc) noexcept {
  return std::find(kHookPcs.begin(), kHookPcs.end(), pc) != kHookPcs.end();
}
inline bool Idle(std::uint32_t action) noexcept {
  return action == kIdle || action == kOnActor || LanSettledIceBlocks::Idle(action) || LanSettledHeavyBlocks::Idle(action) ||
         LanSettledCrates::Idle(action) || LanSettledOtherBlocks::Idle(action);
}
inline bool Moving(std::uint32_t action) noexcept {
  return action == kPush || action == kFall || LanSettledIceBlocks::Moving(action) || LanSettledHeavyBlocks::Moving(action) ||
         LanSettledCrates::Moving(action) || LanSettledOtherBlocks::Moving(action);
}
inline bool IdleFor(std::uint16_t id, std::uint32_t action) noexcept {
  return id == LanSettledOtherBlocks::kHs.Id || id == LanSettledOtherBlocks::kHasi.Id ? LanSettledOtherBlocks::IdleFor(id, action) : Idle(action);
}
inline std::uint32_t DestroyPcFor(std::uint16_t id) noexcept {
  if (id == kActorId) return kDestroy;
  if (const auto *ice = LanSettledIceBlocks::Classifier(id)) return ice->Destroy;
  if (const auto *crate = LanSettledCrates::Classifier(id)) return crate->Destroy;
  if (const auto *other = LanSettledOtherBlocks::Classifier(id)) return other->Destroy;
  if (const auto *heavy = LanSettledHeavyBlocks::Describe(id)) return heavy->Destroy;
  return 0U;
}
inline bool InitializationPc(std::uint32_t pc) noexcept {
  return pc == 0x002552C4U || pc == 0x0027785CU || pc == 0x002778E4U || pc == 0x0028CA30U || pc == 0x002316BCU;
}
inline std::uint32_t ActionOffset(std::uint16_t id) noexcept {
  return id == LanSettledHeavyBlocks::kActorId ? LanSettledHeavyBlocks::kHeavy.ActionOffset : LanPuzzles::kAction;
}
inline std::uint32_t UpdatePc(std::uint16_t id) noexcept {
  if (id == kActorId) return kUpdate;
  if (const auto *ice = LanSettledIceBlocks::Classifier(id)) return ice->Update;
  if (const auto *heavy = LanSettledHeavyBlocks::Describe(id)) return heavy->Update;
  if (const auto *crate = LanSettledCrates::Classifier(id)) return crate->Update;
  if (const auto *other = LanSettledOtherBlocks::Classifier(id)) return other->Update;
  return 0U;
}
inline bool InitPc(std::uint32_t pc) noexcept {
  return pc == kInit || pc == LanSettledIceBlocks::kGnd.Init || pc == LanSettledIceBlocks::kObjects.Init ||
         pc == LanSettledHeavyBlocks::kInit || pc == LanSettledHeavyBlocks::kSpirit.Init || pc == LanSettledCrates::kCrate.Init ||
         pc == LanSettledOtherBlocks::kHs.Init || pc == LanSettledOtherBlocks::kHasi.Init;
}
inline bool DestroyPc(std::uint32_t pc) noexcept {
  return pc == kDestroy || pc == LanSettledIceBlocks::kGnd.Destroy || pc == LanSettledIceBlocks::kObjects.Destroy ||
         pc == LanSettledHeavyBlocks::kDestroy || pc == LanSettledHeavyBlocks::kSpirit.Destroy || pc == LanSettledCrates::kCrate.Destroy ||
         pc == LanSettledOtherBlocks::kHs.Destroy || pc == LanSettledOtherBlocks::kHasi.Destroy;
}
struct Area {
  LanPuzzles::Area Room;
  std::uint8_t Quest = 0U;
  bool operator==(const Area &) const = default;
};
struct Key {
  LanPuzzles::Identity Spawn;
  std::uint8_t Index = 0U;
  bool operator==(const Key &) const = default;
};
struct Transform {
  std::array<std::uint32_t, 3> Position{};
  std::array<std::int16_t, 3> Rotation{};
  bool operator==(const Transform &) const = default;
};
struct State {
  Key Identity;
  std::uint32_t Generation = 0U, Revision = 0U;
  Transform Value;
  std::uint8_t Lifecycle = 0U; // 0 native idle/initial, 1 landed, 2 retired, 3 hole
  bool operator==(const State &) const = default;
};
enum class Kind : std::uint8_t { Request, Snapshot, Proposal, Commit };
struct Message {
  Kind Type = Kind::Request;
  Area Location;
  std::uint32_t SourceLife = 0U, TargetLife = 0U, Sequence = 0U;
  std::uint64_t Epoch = 0U;
  std::vector<State> States;
  std::uint32_t SourceConnection = 0U, TargetConnection = 0U; // existing Session hello nonce / host session ID
};
struct Counts { std::uint32_t Applied = 0U, Deferred = 0U, Failed = 0U, Ambiguous = 0U, Unsupported = 0U; };
enum class CaptureStatus : std::uint8_t { Ready, Deferred, Failed };
inline bool Supported(const Key &key) noexcept {
  return (key.Spawn.Id == kActorId && (key.Spawn.Params & 15U) < 8U) ||
         LanSettledIceBlocks::Supported(key.Spawn.Id, key.Spawn.Params) ||
         LanSettledHeavyBlocks::Supported(key.Spawn.Id, key.Spawn.Params) || LanSettledCrates::Supported(key.Spawn.Id, key.Spawn.Params) ||
         LanSettledOtherBlocks::Supported(key.Spawn.Id, key.Spawn.Params);
}
inline bool Valid(const State &state) noexcept {
  if (!Supported(state.Identity) || state.Generation == 0U ||
      (state.Identity.Spawn.Id == kActorId && state.Lifecycle != 0U && state.Lifecycle != 2U)) return false;
  for (const auto bits : state.Value.Position) {
    const float value = std::bit_cast<float>(bits);
    if (!std::isfinite(value) || std::abs(value) > 32760.0F) return false;
  }
  if (LanSettledIceBlocks::Classifier(state.Identity.Spawn.Id)) return LanSettledIceBlocks::ValidState(state);
  if (state.Identity.Spawn.Id == LanSettledHeavyBlocks::kActorId) return LanSettledHeavyBlocks::ValidState(state);
  if (LanSettledCrates::Classifier(state.Identity.Spawn.Id)) return LanSettledCrates::ValidState(state);
  if (LanSettledOtherBlocks::Supported(state.Identity.Spawn.Id, state.Identity.Spawn.Params)) return LanSettledOtherBlocks::ValidState(state);
  // Ordinary push blocks translate; their own native shape rotation never
  // changes during push/fall. A packet cannot turn a block into a new variant.
  return state.Value.Rotation == state.Identity.Spawn.Rotation;
}
inline std::vector<std::uint8_t> Encode(const Message &message) {
  if (message.States.size() > kMaxBlocks || message.SourceConnection == 0U) return {};
  std::vector<std::uint8_t> out; out.reserve(41U + 44U * message.States.size());
  const auto put = [&](std::uint64_t value, unsigned bytes) {
    for (unsigned byte = 0U; byte < bytes; ++byte) out.push_back(static_cast<std::uint8_t>(value >> (8U * byte)));
  };
  put('L', 1); put('B', 1); put(1U, 1); put(static_cast<std::uint8_t>(message.Type), 1);
  put(message.Location.Room.Scene, 2); put(message.Location.Room.Room, 1); put(message.Location.Room.Setup, 4);
  put(message.Location.Quest, 1); put(message.SourceLife, 4); put(message.TargetLife, 4);
  put(message.Sequence, 4); put(message.Epoch, 8); put(message.SourceConnection, 4); put(message.TargetConnection, 4);
  put(message.States.size(), 1);
  for (const auto &state : message.States) {
    if (!Valid(state)) return {};
    const auto &key = state.Identity;
    put(key.Index, 1); put(key.Spawn.Id, 2); put(key.Spawn.Params, 2);
    for (auto value : key.Spawn.Position) put(static_cast<std::uint16_t>(value), 2);
    for (auto value : key.Spawn.Rotation) put(static_cast<std::uint16_t>(value), 2);
    put(state.Generation, 4); put(state.Revision, 4);
    put(state.Lifecycle, 1);
    for (auto value : state.Value.Position) put(value, 4);
    for (auto value : state.Value.Rotation) put(static_cast<std::uint16_t>(value), 2);
  }
  return out;
}
inline std::optional<Message> Decode(std::span<const std::uint8_t> bytes) {
  if (bytes.size() < 41U || bytes[0] != 'L' || bytes[1] != 'B' || bytes[2] != 1U || bytes[3] > 3U ||
      bytes[40] > kMaxBlocks || bytes.size() != 41U + 44U * bytes[40]) return std::nullopt;
  std::size_t at = 4U;
  const auto get = [&](unsigned count) {
    std::uint64_t value = 0U;
    for (unsigned byte = 0U; byte < count; ++byte) value |= static_cast<std::uint64_t>(bytes[at++]) << (8U * byte);
    return value;
  };
  Message message; message.Type = static_cast<Kind>(bytes[3]);
  message.Location.Room.Scene = static_cast<std::uint16_t>(get(2));
  message.Location.Room.Room = static_cast<std::uint8_t>(get(1)); message.Location.Room.Setup = static_cast<std::uint32_t>(get(4));
  message.Location.Quest = static_cast<std::uint8_t>(get(1)); message.SourceLife = static_cast<std::uint32_t>(get(4));
  message.TargetLife = static_cast<std::uint32_t>(get(4)); message.Sequence = static_cast<std::uint32_t>(get(4));
  message.Epoch = get(8); message.SourceConnection = static_cast<std::uint32_t>(get(4));
  message.TargetConnection = static_cast<std::uint32_t>(get(4)); const auto count = get(1);
  if (message.Location.Room.Scene >= LanProgress::kSceneCount || message.Location.Room.Room >= 64U ||
      message.Location.Quest > 1U || message.SourceLife == 0U || message.SourceConnection == 0U ||
      (message.Type == Kind::Request ? count != 0U : message.TargetLife == 0U || message.TargetConnection == 0U || message.Epoch == 0U || message.Sequence == 0U) ||
      (message.Type == Kind::Proposal && count != 1U)) return std::nullopt;
  message.States.reserve(count);
  for (std::size_t index = 0U; index < count; ++index) {
    State state; state.Identity.Index = static_cast<std::uint8_t>(get(1));
    state.Identity.Spawn.Id = static_cast<std::uint16_t>(get(2)); state.Identity.Spawn.Params = static_cast<std::uint16_t>(get(2));
    for (auto &value : state.Identity.Spawn.Position) value = static_cast<std::int16_t>(get(2));
    for (auto &value : state.Identity.Spawn.Rotation) value = static_cast<std::int16_t>(get(2));
    state.Generation = static_cast<std::uint32_t>(get(4)); state.Revision = static_cast<std::uint32_t>(get(4));
    state.Lifecycle = static_cast<std::uint8_t>(get(1));
    for (auto &value : state.Value.Position) value = static_cast<std::uint32_t>(get(4));
    for (auto &value : state.Value.Rotation) value = static_cast<std::int16_t>(get(2));
    if (!Valid(state) || std::any_of(message.States.begin(), message.States.end(), [&](const State &other) {
          return other.Identity.Index == state.Identity.Index;
        })) return std::nullopt;
    message.States.push_back(state);
  }
  return message;
}

// First accepted proposal at the host wins; a losing proposal receives the
// current canonical state, not a new revision. Revisions are per incarnation.
class Authority final {
public:
  void Reset() noexcept { mStates.clear(); }
  const std::vector<State> &Snapshot() const noexcept { return mStates; }
  const State *Find(const Key &key) const noexcept {
    const auto it = std::find_if(mStates.begin(), mStates.end(), [&](const State &state) { return state.Identity == key; });
    return it == mStates.end() ? nullptr : &*it;
  }
  bool Seed(const State &state) {
    if (!Valid(state)) return false;
    for (auto &canonical : mStates) if (canonical.Identity == state.Identity) {
      if (state.Generation <= canonical.Generation) return false;
      canonical = state; canonical.Revision = 0U; return true;
    }
    if (mStates.size() == kMaxBlocks) return false;
    if (mStates.capacity() == 0U) mStates.reserve(kMaxBlocks);
    mStates.push_back(state); mStates.back().Revision = 0U; return true;
  }
  std::optional<State> Apply(const State &proposal) {
    if (!Valid(proposal)) return std::nullopt;
    for (auto &canonical : mStates) if (canonical.Identity == proposal.Identity) {
      if (proposal.Generation == canonical.Generation && proposal.Revision == canonical.Revision &&
          canonical.Revision != UINT32_MAX && !(canonical.Lifecycle == 2U && proposal.Lifecycle != 2U) &&
          (proposal.Identity.Spawn.Id != LanSettledHeavyBlocks::kActorId || LanSettledHeavyBlocks::AllowsTransition(canonical, proposal)) &&
          (proposal.Identity.Spawn.Id != LanSettledCrates::kActorId || LanSettledCrates::AllowsTransition(canonical, proposal)) &&
          (!LanSettledOtherBlocks::Supported(proposal.Identity.Spawn.Id, proposal.Identity.Spawn.Params) || LanSettledOtherBlocks::AllowsTransition(canonical, proposal))) {
        canonical.Value = proposal.Value; canonical.Lifecycle = proposal.Lifecycle; ++canonical.Revision;
      }
      return canonical;
    }
    return std::nullopt;
  }
private:
  std::vector<State> mStates;
};

struct Actor {
  std::uint32_t Address = 0U, Action = 0U, Collision = 0U;
  State Observed;
  bool MovingLocally = false, PendingSettle = false, ReportedRemoved = false, Reinitialize = false;
  bool HasEndpoint = false;
  bool InitializationLanding = false;
  std::uint64_t AppliedEpoch = 0U;
  std::uint32_t AppliedRevision = UINT32_MAX;
};

// Local savestate metadata ONLY. Addresses bind the exact loaded guest image;
// this receipt is never accepted by the LAN codec and carries no model/bg ID.
struct Binding {
  Key Identity;
  std::uint32_t Address = 0U, Generation = 0U, Action = 0U;
  std::uint8_t Lifecycle = 0U, Motion = 0U;
  Transform Endpoint;
};
struct Receipt {
  Area Location;
  std::uint32_t Play = 0U;
  std::vector<Binding> Bindings;
  std::vector<State> Retired;
};
inline bool ValidReceipt(const Receipt &receipt) noexcept {
  if (receipt.Location.Room.Scene >= LanProgress::kSceneCount || receipt.Location.Room.Room >= 64U ||
      receipt.Location.Quest > 1U || receipt.Bindings.size() + receipt.Retired.size() > kMaxBlocks ||
      (receipt.Play == 0U && (!receipt.Bindings.empty() || !receipt.Retired.empty()))) return false;
  for (std::size_t index = 0U; index < receipt.Bindings.size(); ++index) {
    const auto &binding = receipt.Bindings[index];
    if (!Supported(binding.Identity) || binding.Address == 0U || binding.Generation == 0U || binding.Lifecycle > 3U || binding.Motion > 15U ||
        (binding.Action != 0U && !Idle(binding.Action) && !Moving(binding.Action))) return false;
    if ((binding.Motion & 8U) != 0U) {
      State endpoint; endpoint.Identity = binding.Identity; endpoint.Generation = binding.Generation;
      endpoint.Value = binding.Endpoint; endpoint.Lifecycle = binding.Lifecycle;
      if (!Valid(endpoint)) return false;
    }
    for (std::size_t prior = 0U; prior < index; ++prior)
      if (receipt.Bindings[prior].Address == binding.Address || receipt.Bindings[prior].Identity.Index == binding.Identity.Index) return false;
  }
  for (std::size_t index = 0U; index < receipt.Retired.size(); ++index) {
    const auto &state = receipt.Retired[index];
    if (!Valid(state) || state.Lifecycle != 2U) return false;
    for (const auto &binding : receipt.Bindings) if (binding.Identity.Index == state.Identity.Index) return false;
    for (std::size_t prior = 0U; prior < index; ++prior) if (receipt.Retired[prior].Identity.Index == state.Identity.Index) return false;
  }
  return true;
}
inline std::vector<std::uint8_t> EncodeReceipt(const Receipt &receipt) {
  if (!ValidReceipt(receipt)) return {};
  std::vector<std::uint8_t> bytes; bytes.reserve(18U + 49U * receipt.Bindings.size() + 44U * receipt.Retired.size());
  const auto put = [&](std::uint32_t value, unsigned count) {
    for (unsigned byte = 0U; byte < count; ++byte) bytes.push_back(static_cast<std::uint8_t>(value >> (8U * byte)));
  };
  const auto key = [&](const Key &value) {
    put(value.Index,1); put(value.Spawn.Id,2); put(value.Spawn.Params,2);
    for (auto position : value.Spawn.Position) put(static_cast<std::uint16_t>(position),2);
    for (auto rotation : value.Spawn.Rotation) put(static_cast<std::uint16_t>(rotation),2);
  };
  put('S',1); put('B',1); put(2U,1); put(0U,1); put(receipt.Location.Room.Scene,2); put(receipt.Location.Room.Room,1);
  put(receipt.Location.Room.Setup,4); put(receipt.Location.Quest,1); put(receipt.Play,4);
  put(static_cast<std::uint32_t>(receipt.Bindings.size()),1); put(static_cast<std::uint32_t>(receipt.Retired.size()),1);
  for (const auto &binding : receipt.Bindings) {
    key(binding.Identity); put(binding.Address,4); put(binding.Generation,4); put(binding.Action,4);
    put(binding.Lifecycle,1); put(binding.Motion,1);
    for (auto position : binding.Endpoint.Position) put(position,4);
    for (auto rotation : binding.Endpoint.Rotation) put(static_cast<std::uint16_t>(rotation),2);
  }
  for (const auto &state : receipt.Retired) {
    key(state.Identity); put(state.Generation,4); put(state.Revision,4); put(state.Lifecycle,1);
    for (auto position : state.Value.Position) put(position,4);
    for (auto rotation : state.Value.Rotation) put(static_cast<std::uint16_t>(rotation),2);
  }
  return bytes;
}
inline std::optional<Receipt> DecodeReceipt(std::span<const std::uint8_t> bytes) {
  if (bytes.size() < 18U || bytes[0] != 'S' || bytes[1] != 'B' || bytes[2] != 2U || bytes[3] != 0U ||
      static_cast<unsigned>(bytes[16]) + bytes[17] > kMaxBlocks ||
      bytes.size() != 18U + 49U * bytes[16] + 44U * bytes[17]) return std::nullopt;
  std::size_t at = 4U;
  const auto get = [&](unsigned count) {
    std::uint32_t value = 0U;
    for (unsigned byte = 0U; byte < count; ++byte) value |= static_cast<std::uint32_t>(bytes[at++]) << (8U * byte);
    return value;
  };
  const auto key = [&] {
    Key value; value.Index = static_cast<std::uint8_t>(get(1)); value.Spawn.Id = static_cast<std::uint16_t>(get(2));
    value.Spawn.Params = static_cast<std::uint16_t>(get(2));
    for (auto &position : value.Spawn.Position) position = static_cast<std::int16_t>(get(2));
    for (auto &rotation : value.Spawn.Rotation) rotation = static_cast<std::int16_t>(get(2));
    return value;
  };
  Receipt receipt; receipt.Location.Room.Scene = static_cast<std::uint16_t>(get(2)); receipt.Location.Room.Room = static_cast<std::uint8_t>(get(1));
  receipt.Location.Room.Setup = get(4); receipt.Location.Quest = static_cast<std::uint8_t>(get(1)); receipt.Play = get(4);
  const auto bindings = get(1), retired = get(1);
  receipt.Bindings.reserve(bindings); receipt.Retired.reserve(retired);
  for (std::uint32_t index = 0U; index < bindings; ++index) {
    Binding binding; binding.Identity = key(); binding.Address = get(4); binding.Generation = get(4); binding.Action = get(4);
    binding.Lifecycle = static_cast<std::uint8_t>(get(1)); binding.Motion = static_cast<std::uint8_t>(get(1));
    for (auto &position : binding.Endpoint.Position) position = get(4);
    for (auto &rotation : binding.Endpoint.Rotation) rotation = static_cast<std::int16_t>(get(2));
    receipt.Bindings.push_back(binding);
  }
  for (std::uint32_t index = 0U; index < retired; ++index) {
    State state; state.Identity = key(); state.Generation = get(4); state.Revision = get(4); state.Lifecycle = static_cast<std::uint8_t>(get(1));
    for (auto &position : state.Value.Position) position = get(4);
    for (auto &rotation : state.Value.Rotation) rotation = static_cast<std::int16_t>(get(2));
    receipt.Retired.push_back(state);
  }
  return ValidReceipt(receipt) ? std::optional(std::move(receipt)) : std::nullopt;
}
template <typename Memory> bool ReadSpawn(Memory &memory, const NativeRoomSpawns::Catalog &sources,
    std::uint32_t play, std::uint8_t index, Key &key) {
  const auto entries = sources.Entries(memory, play);
  if (index >= entries.size()) return false;
  const auto &entry = entries[index];
  key = {{entry.Id, entry.Params, entry.Position, entry.Rotation}, index};
  return true;
}
template <typename Memory> bool ReadTransform(Memory &memory, std::uint32_t actor, Transform &value) {
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint16_t rotation = 0U;
    if (!memory.Read32(actor + 0x28U + axis * 4U, &value.Position[axis]) ||
        !memory.Read16(actor + 0xBCU + axis * 2U, &rotation)) return false;
    value.Rotation[axis] = static_cast<std::int16_t>(rotation);
  }
  return true;
}
template <typename Memory> bool Registration(Memory &memory, std::uint32_t play, Actor &actor) {
  std::uint32_t owner = 0U, model = 0U; std::uint16_t flags = 0U;
  if (!memory.Read32(actor.Address + 0x1A4U, &actor.Collision) || actor.Collision >= 50U) return false;
  const auto context = play + 0xAE8U, record = context + actor.Collision * 0x6CU;
  return memory.Read32(record + 4U, &owner) && owner == actor.Address && memory.Read32(record + 8U, &model) && model != 0U &&
         memory.Read16(context + 0x151CU + actor.Collision * 2U, &flags) && (flags & 3U) == 1U && (flags & 4U) == 0U;
}
template <typename Memory> bool CollisionReady(Memory &memory, std::uint32_t play) {
  const auto context = play + 0xAE8U;
  for (std::uint32_t slot = 0U; slot < 50U; ++slot) {
    std::uint16_t flags = 0U;
    if (!memory.Read16(context + 0x151CU + slot * 2U, &flags) || (flags & 2U) != 0U) return false;
    if ((flags & 1U) == 0U) continue;
    std::uint32_t owner = 0U, update = 0U;
    if (!memory.Read32(context + slot * 0x6CU + 4U, &owner) || owner == 0U ||
        !memory.Read32(owner + LanActors::kActorUpdate, &update) || update == 0U) return false;
  }
  return true;
}
template <typename Memory> bool Safe(Memory &memory, std::uint32_t play, Actor &actor, bool resetting = false) {
  if (LanSettledIceBlocks::Classifier(actor.Observed.Identity.Spawn.Id) ||
      actor.Observed.Identity.Spawn.Id == LanSettledHeavyBlocks::kActorId || actor.Observed.Identity.Spawn.Id == LanSettledCrates::kActorId ||
      LanSettledOtherBlocks::Supported(actor.Observed.Identity.Spawn.Id, actor.Observed.Identity.Spawn.Params)) {
    if (!CollisionReady(memory, play)) return false;
    for (const auto offset : std::array<std::uint32_t, 2>{0x124U, 0x128U}) {
      std::uint32_t reference = 0U;
      if (!memory.Read32(actor.Address + offset, &reference) || reference != 0U) return false;
    }
    if (LanSettledIceBlocks::Classifier(actor.Observed.Identity.Spawn.Id)) return LanSettledIceBlocks::Safe(memory, play, actor);
    if (LanSettledCrates::Classifier(actor.Observed.Identity.Spawn.Id)) return LanSettledCrates::Safe(memory, play, actor, resetting);
    if (LanSettledOtherBlocks::Supported(actor.Observed.Identity.Spawn.Id, actor.Observed.Identity.Spawn.Params)) return LanSettledOtherBlocks::Safe(memory, play, actor);
    return LanSettledHeavyBlocks::Safe(memory, play, actor, true);
  }
  std::uint32_t update = 0U, init = 1U, magnitude = 1U, player = 0U, pushing = 0U;
  std::uint8_t interaction = 0U, blocked = 1U;
  if (!memory.Read32(actor.Address + LanActors::kActorUpdate, &update) || update != kUpdate ||
      !memory.Read32(actor.Address + LanPuzzles::kInit, &init) || init != 0U ||
      !memory.Read32(actor.Address + LanPuzzles::kAction, &actor.Action) || !Idle(actor.Action) ||
      !memory.Read32(actor.Address + 0x1A8U, &magnitude) || std::bit_cast<float>(magnitude) != 0.0F ||
      !memory.Read8(actor.Address + 0x1B8U, &interaction) || interaction != 0U ||
      !memory.Read8(actor.Address + 0x22EU, &blocked) || blocked != 0U || !Registration(memory, play, actor) ||
      !memory.Read32(play + 0x20ACU, &player) || player == 0U ||
      !memory.Read32(player + 0x1714U, &pushing) || (pushing & 0x10U) != 0U || !CollisionReady(memory, play)) return false;
  for (auto offset : std::array<std::uint32_t, 3>{0x16F8U, 0x172CU, 0x1740U}) {
    std::uint32_t reference = 0U;
    if (!memory.Read32(player + offset, &reference) || reference == actor.Address) return false;
  }
  for (const auto offset : std::array<std::uint32_t, 2>{0x124U, 0x128U}) {
    std::uint32_t reference = 0U;
    if (!memory.Read32(actor.Address + offset, &reference) || reference != 0U) return false;
  }
  // Any native actor supported by this block (not just Player) makes it a
  // contact-sensitive boundary. No rider pointer or platform delta is copied.
  for (std::uint32_t category = 0U; category < LanActors::kActorCategories; ++category) {
    std::uint32_t address = 0U;
    if (!memory.Read32(play + LanActors::kPlayActorContext + LanActors::kActorContextFirst + category * 8U, &address)) return false;
    std::uint32_t walked = 0U;
    for (; address != 0U && walked < LanActors::kActorWalkLimit; ++walked) {
      std::uint32_t next = 0U; std::uint8_t floor = 50U;
      if (!memory.Read32(address + LanActors::kActorNext, &next) || !memory.Read8(address + 0x81U, &floor)) return false;
      if (address != actor.Address && floor == actor.Collision) return false;
      address = next;
    }
    if (address != 0U) return false;
  }
  return true;
}
// Only a synchronously created NEW owner may consume canonical initialization
// instead of a local progress predicate. No switch/save flag is written.
template <typename Memory>
bool SelectNewInitialization(Memory &memory, const NativeRoomSpawns::Catalog &sources,
                             const State &canonical, std::uint32_t actor, std::uint32_t play,
                             std::uint32_t pc, std::uint32_t &result) {
  if (!Valid(canonical) || canonical.Lifecycle == 2U || !InitializationPc(pc)) return false;
  const auto id = canonical.Identity.Spawn.Id;
  const auto init = id == kActorId ? kInit : id == LanSettledHeavyBlocks::kActorId ? LanSettledHeavyBlocks::kInit :
      id == LanSettledCrates::kActorId ? LanSettledCrates::kCrate.Init : LanSettledOtherBlocks::kHs.Init;
  if (!((id == kActorId && pc == 0x002552C4U) || (id == LanSettledHeavyBlocks::kActorId && (pc == 0x0027785CU || pc == 0x002778E4U)) ||
        (id == LanSettledCrates::kActorId && pc == 0x0028CA30U) || (id == LanSettledOtherBlocks::kHs.Id && pc == 0x002316BCU))) return false;
  Key original; std::uint32_t nativeInit = 0U; std::uint16_t nativeId = 0U;
  if (!ReadSpawn(memory, sources, play, canonical.Identity.Index, original) || original != canonical.Identity ||
      !memory.Read16(actor, &nativeId) || nativeId != id || !memory.Read32(actor + 0x134U, &nativeInit) || nativeInit != init) return false;
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t home = 0U; std::uint16_t rotation = 0U;
    if (!memory.Read32(actor + 8U + axis * 4U, &home) || home != std::bit_cast<std::uint32_t>(static_cast<float>(original.Spawn.Position[axis])) ||
        !memory.Read16(actor + 0x14U + axis * 2U, &rotation) || static_cast<std::int16_t>(rotation) != original.Spawn.Rotation[axis]) return false;
  }
  if (id == LanSettledCrates::kActorId) return LanSettledCrates::SelectNewInit(memory, play, actor, canonical, true, result);
  result = id == kActorId ? ((original.Spawn.Params & 15U) >= 4U ? 1U : 0U) :
           pc == 0x0027785CU ? 0U : canonical.Lifecycle == 1U ? 1U : 0U;
  return true;
}

// Transform -> native support probe -> native idle setup -> native dyna
// rebuild -> rebase only this receiver-owned record's previous transform.
// 0x477E44 rebuilds transformed vertices, polygon planes and lookup lists;
// setting a dirty flag alone would leave old collision queryable until UpdateAll.
// No registration, collision/model handle, contact or progression bit travels.
template <typename Memory, typename Native>
bool ApplyNative(Memory &memory, std::uint32_t play, Actor &actor, const State &state, Native &&native) {
  if (!Valid(state) || actor.Observed.Identity != state.Identity || actor.Observed.Generation != state.Generation ||
      !Safe(memory, play, actor)) return false;
  if (LanSettledIceBlocks::Classifier(state.Identity.Spawn.Id)) return LanSettledIceBlocks::Apply(memory, play, actor, state, native);
  if (state.Identity.Spawn.Id == LanSettledHeavyBlocks::kActorId) return LanSettledHeavyBlocks::Apply(memory, play, actor, state, native);
  if (LanSettledCrates::Classifier(state.Identity.Spawn.Id)) return LanSettledCrates::Apply(memory, play, actor, state, native);
  if (LanSettledOtherBlocks::Supported(state.Identity.Spawn.Id, state.Identity.Spawn.Params)) return LanSettledOtherBlocks::Apply(memory, play, actor, state, native);
  if (state.Lifecycle == 2U) {
    const auto context = play + 0xAE8U, slot = actor.Collision;
    if (!native(0x002DA114U, actor.Address, play) || !native(kDynaRebuild, play, context))
      throw std::runtime_error("settled block native retirement failed; guest must not resume with partial ownership");
    std::uint16_t flags = 1U; std::uint32_t owner = 1U;
    if (!memory.Read16(context + 0x151CU + slot * 2U, &flags) || (flags & 1U) != 0U ||
        !memory.Read32(context + slot * 0x6CU + 4U, &owner) || owner != 0U)
      throw std::runtime_error("settled block retirement retained native collision");
    actor.Observed = state; return true;
  }
  // Native UpdateAll stores previous world position at +0x108..+0x110.
  // +0x54 is scale.x; model/scale/registration ownership stays local.
  constexpr std::array<std::uint32_t, 12> writes{0x28U,0x2CU,0x30U,0x08U,0x10U,0x108U,0x10CU,0x110U,0x1D0U,0x1D4U,0x1D8U,0x1A8U};
  std::array<std::uint32_t, writes.size()> before{}, desired{
    state.Value.Position[0], state.Value.Position[1], state.Value.Position[2], state.Value.Position[0],
    state.Value.Position[2], state.Value.Position[0], state.Value.Position[1], state.Value.Position[2], 0U, 0U, 0U, 0U};
  const auto record = play + 0xAE8U + actor.Collision * 0x6CU;
  std::uint32_t model = 0U;
  if (!memory.Read32(record + 8U, &model)) return false;
  constexpr std::array<std::uint32_t, 29> nativeFields{0x60U,0x64U,0x68U,0x70U,0x84U,0x1BCU,0x1C4U,
    0x1F0U,0x1F4U,0x1F8U,0x1FCU,0x200U,0x204U,0x208U,0x20CU,0x210U,0x214U,
    0x218U,0x21CU,0x220U,0x224U,0x228U,0x22CU,0x1C8U,0x1CCU,0x1DCU,0x1E0U,0x1E4U,0x1C0U};
  std::array<std::uint32_t, nativeFields.size()> savedNative{};
  for (std::size_t index = 0U; index < nativeFields.size(); ++index)
    if (!memory.IsWritable(actor.Address + nativeFields[index], 4U) ||
        !memory.Read32(actor.Address + nativeFields[index], &savedNative[index])) return false;
  std::array<std::uint32_t, 6> previous{};
  std::array<std::uint16_t, 3> previousRotation{};
  for (std::uint32_t axis = 0U; axis < 3U; ++axis)
    if (!memory.IsWritable(record + 0x18U + axis * 4U, 4U) || !memory.IsWritable(record + 0x2CU + axis * 4U, 4U) ||
        !memory.IsWritable(record + 0x24U + axis * 2U, 2U) ||
        !memory.Read32(record + 0x18U + axis * 4U, &previous[axis]) ||
        !memory.Read32(record + 0x2CU + axis * 4U, &previous[axis + 3U]) ||
        !memory.Read16(record + 0x24U + axis * 2U, &previousRotation[axis])) return false;
  for (std::size_t index = 0U; index < writes.size(); ++index)
    if (!memory.IsWritable(actor.Address + writes[index], 4U) || !memory.Read32(actor.Address + writes[index], &before[index])) return false;
  for (std::size_t index = 0U; index < writes.size(); ++index) {
    std::uint32_t actual = 0U;
    if (!memory.Write32(actor.Address + writes[index], desired[index]) ||
        !memory.Read32(actor.Address + writes[index], &actual) || actual != desired[index]) {
      bool restored = true;
      for (std::size_t restore = 0U; restore < writes.size(); ++restore)
        restored = memory.Write32(actor.Address + writes[restore], before[restore]) && restored;
      if (!restored) throw std::runtime_error("settled block transform rollback failed");
      return false;
    }
  }
  const auto rebuild = [&] {
    std::uint8_t dirty = 0U;
    return memory.Read8(play + 0xAE8U, &dirty) && memory.Write8(play + 0xAE8U, dirty | 1U) &&
           native(kDynaRebuild, play, play + 0xAE8U) && memory.Read8(play + 0xAE8U, &dirty) && (dirty & 1U) == 0U;
  };
  const auto render = [&] {
    std::uint32_t handle = 0U;
    if (!native(0x00358188U, actor.Address, play) || !memory.Read32(actor.Address + 0x1C0U, &handle) || handle == 0U ||
        !native(0x003721E0U, handle, actor.Address + 0x148U) || !memory.Write8(handle + 0xACU, 1U)) return false;
    for (std::uint32_t word = 0U; word < 12U; ++word) {
      std::uint32_t matrix = 0U, rendered = 0U;
      if (!memory.Read32(actor.Address + 0x148U + word * 4U, &matrix) ||
          !memory.Read32(handle + 0x7CU + word * 4U, &rendered) || matrix != rendered) return false;
    }
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      std::uint32_t position = 0U, matrix = 0U, offset = 0U, scale = 0U;
      if (!memory.Read32(actor.Address + 0x28U + axis * 4U, &position) || !memory.Read32(actor.Address + 0x154U + axis * 16U, &matrix) ||
          !memory.Read32(actor.Address + 0xC4U, &offset) || !memory.Read32(actor.Address + 0x58U, &scale)) return false;
      const float expected = std::bit_cast<float>(position) +
          (axis == 1U ? std::bit_cast<float>(offset) * std::bit_cast<float>(scale) : 0.0F);
      if (std::bit_cast<float>(matrix) != expected) return false;
    }
    return true;
  };
  const auto rollback = [&] {
    bool restored = true;
    for (std::size_t index = 0U; index < writes.size(); ++index)
      restored = memory.Write32(actor.Address + writes[index], before[index]) && restored;
    for (std::size_t index = 0U; index < nativeFields.size(); ++index)
      restored = memory.Write32(actor.Address + nativeFields[index], savedNative[index]) && restored;
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      restored = memory.Write32(record + 0x18U + axis * 4U, previous[axis]) && restored;
      restored = memory.Write32(record + 0x2CU + axis * 4U, previous[axis + 3U]) && restored;
      restored = memory.Write16(record + 0x24U + axis * 2U, previousRotation[axis]) && restored;
    }
    if (!restored || !rebuild() || !render())
      throw std::runtime_error("settled block native rollback failed; guest must not resume with partial collision");
  };
  if (!native(kFloorProbe, actor.Address, play)) { rollback(); return false; }
  std::uint32_t floor = 0U; std::uint16_t support = 0U;
  if (!memory.Read32(actor.Address + 0x84U, &floor) ||
      std::abs(std::bit_cast<float>(floor) - std::bit_cast<float>(state.Value.Position[1])) > 0.01F ||
      !memory.Read16(actor.Address + 0x22CU, &support) || support > 4U) { rollback(); return false; }
  std::uint32_t bg = 50U;
  if (!memory.Read32(actor.Address + 0x1F0U + support * 4U, &bg) ||
      !native(bg == 50U ? 0x0021E8E4U : 0x00316000U, actor.Address, play) || !rebuild() || !render()) { rollback(); return false; }
  Transform actual;
  std::uint32_t afterModel = 0U;
  if (!Registration(memory, play, actor) || !memory.Read32(record + 8U, &afterModel) || model != afterModel ||
      !ReadTransform(memory, actor.Address, actual) || actual != state.Value) { rollback(); return false; }
  std::uint32_t shapeOffset = 0U, scaleY = 0U, action = 0U;
  if (!memory.Read32(actor.Address + 0xC4U, &shapeOffset) || !memory.Read32(actor.Address + 0x58U, &scaleY) ||
      !memory.Read32(actor.Address + LanPuzzles::kAction, &action) || !Idle(action)) { rollback(); return false; }
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t value = 0U;
    const float expected = std::bit_cast<float>(state.Value.Position[axis]) +
        (axis == 1U ? std::bit_cast<float>(shapeOffset) * std::bit_cast<float>(scaleY) : 0.0F);
    if (!memory.Read32(record + 0x4CU + axis * 4U, &value) || std::bit_cast<float>(value) != expected) { rollback(); return false; }
  }
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    std::uint32_t value = 0U;
    if (!memory.Read32(record + 0x4CU + axis * 4U, &value) ||
        !memory.Write32(record + 0x2CU + axis * 4U, value) ||
        !memory.Read32(record + 0x38U + axis * 4U, &value) ||
        !memory.Write32(record + 0x18U + axis * 4U, value)) { rollback(); return false; }
    std::uint16_t rotation = 0U;
    if (!memory.Read16(record + 0x44U + axis * 2U, &rotation) ||
        !memory.Write16(record + 0x24U + axis * 2U, rotation)) { rollback(); return false; }
  }
  actor.Observed = state;
  return true;
}

class Sync final {
public:
  explicit Sync(const NativeRoomSpawns::Catalog &sources) : mSources(sources) {}
  void Reset() {
    ++mLife; if (mLife == 0U) ++mLife;
    mPlay = 0U; mEpoch = 0U; mActors.clear(); mCanonical.clear(); mAuthority.Reset();
    mGenerations = {}; mPeers = {}; mIncoming.clear(); mOutgoing.clear(); mProposals.clear(); mRetired.clear(); mRequest = true;
  }
  void SetConnected(bool connected) noexcept { mConnected = connected; }
  void SetConnectionTokens(std::uint32_t local, const std::array<std::uint32_t, LanPuzzles::kPeers> &peers) {
    if (mLocalConnection != 0U && mLocalConnection != local) EndSession();
    for (std::uint8_t player = 0U; player < peers.size(); ++player)
      if (mPeerConnections[player] != peers[player]) PeerLeft(player);
    mLocalConnection = local; mPeerConnections = peers;
  }
  template <typename Memory> CaptureStatus PrepareCapture(Memory &memory, std::uint32_t play, std::string *error) {
    const auto fail = [&](const char *message) { if (error) *error = message; return CaptureStatus::Failed; };
    if (mApplying) return CaptureStatus::Deferred;
    if (!View(memory, play)) return fail("Could not read the native block scene/setup/quest/room provenance.");
    for (std::uint32_t category = 0U; category < LanActors::kActorCategories; ++category) {
      std::uint32_t address = 0U;
      if (!memory.Read32(play + LanActors::kPlayActorContext + LanActors::kActorContextFirst + category * 8U, &address))
        return fail("Could not read native block owner lists before saving.");
      std::uint32_t walked = 0U;
      for (; address != 0U && walked < LanActors::kActorWalkLimit; ++walked) {
        std::uint16_t id = 0U, params = 0U; std::uint8_t room = 0U; std::uint32_t next = 0U;
        if (!memory.Read16(address, &id) || !memory.Read16(address + 0x1CU, &params) ||
            !memory.Read8(address + 3U, &room) || !memory.Read32(address + LanActors::kActorNext, &next))
          return fail("Could not validate a native block owner before saving.");
        if (room == mArea.Room.Room && Supported({{id, params, {}, {}}, 0U})) {
          std::uint32_t init = 1U, update = 0U;
          if (!memory.Read32(address + 0x134U, &init) || !memory.Read32(address + 0x13CU, &update))
            return fail("Could not validate native block initialization before saving.");
          if (init != 0U || update == 0U) return CaptureStatus::Deferred;
          if (update != UpdatePc(id)) return fail("The native block owner profile does not match this executable.");
          if (std::none_of(mActors.begin(), mActors.end(), [&](const Actor &actor) { return actor.Address == address; })) {
            const auto binding = Bind(memory, address, false);
            if (binding.Failed != 0U || binding.Ambiguous != 0U || binding.Unsupported != 0U)
              return fail("Original native block provenance is ambiguous. Re-enter this room before saving a shared-block-capable state.");
          }
        }
        address = next;
      }
      if (address != 0U) return fail("The native block owner list is cyclic or exceeds its safe walk bound.");
    }
    if (mActors.size() + mRetired.size() > kMaxBlocks) return fail("The native block provenance exceeds its owner bound.");
    for (const auto &actor : mActors) if (!Supported(actor.Observed.Identity) || actor.Address == 0U || actor.Observed.Generation == 0U ||
        actor.Observed.Lifecycle > 3U || (actor.Action != 0U && !Idle(actor.Action) && !Moving(actor.Action)))
      return fail("The native block provenance binding is inconsistent.");
    for (const auto &state : mRetired) if (!Valid(state) || state.Lifecycle != 2U)
      return fail("The native block retirement provenance is inconsistent.");
    return CaptureStatus::Ready;
  }
  void EndSession() {
    if (!mConnected && mEpoch == 0U && mCanonical.empty() && mIncoming.empty()) return;
    mConnected = false; mEpoch = 0U; mCanonical.clear(); mAuthority.Reset(); mPeers = {};
    mIncoming.clear(); mOutgoing.clear(); mProposals.clear(); mRequest = true;
    ++mLife; if (mLife == 0U) ++mLife;
    for (auto &actor : mActors) { actor.Observed.Revision = 0U; actor.Reinitialize = false; }
  }
  Receipt SaveReceipt() const {
    Receipt receipt; receipt.Play = mPlay; receipt.Location = mArea; receipt.Retired = mRetired;
    receipt.Bindings.reserve(mActors.size());
    for (const auto &actor : mActors) receipt.Bindings.push_back({actor.Observed.Identity, actor.Address,
        actor.Observed.Generation, actor.Action, actor.Observed.Lifecycle,
        static_cast<std::uint8_t>((actor.MovingLocally ? 1U : 0U) | (actor.PendingSettle ? 2U : 0U) |
                                 (actor.ReportedRemoved ? 4U : 0U) | (actor.HasEndpoint ? 8U : 0U)), actor.Observed.Value});
    return receipt;
  }
  template <typename Memory> bool RestoreReceipt(Memory &memory, const Receipt &receipt, std::uint32_t play) {
    if (!ValidReceipt(receipt)) return false;
    if (receipt.Play == 0U) return receipt.Bindings.empty() && receipt.Retired.empty();
    if (play != receipt.Play || !View(memory, play) || receipt.Location != mArea) return false;
    std::array<unsigned, kMaxBlocks> listed{};
    for (std::uint32_t category = 0U; category < LanActors::kActorCategories; ++category) {
      std::uint32_t address = 0U;
      if (!memory.Read32(play + LanActors::kPlayActorContext + LanActors::kActorContextFirst + category * 8U, &address)) return false;
      std::uint32_t walked = 0U;
      for (; address != 0U && walked < LanActors::kActorWalkLimit; ++walked) {
        for (std::size_t index = 0U; index < receipt.Bindings.size(); ++index)
          if (receipt.Bindings[index].Address == address) ++listed[index];
        if (!memory.Read32(address + LanActors::kActorNext, &address)) return false;
      }
      if (address != 0U) return false;
    }
    std::vector<Actor> restored; restored.reserve(receipt.Bindings.size());
    for (std::size_t index = 0U; index < receipt.Bindings.size(); ++index) {
      const auto &binding = receipt.Bindings[index];
      if (listed[index] != 1U) return false;
      Key original; std::uint16_t id = 0U, params = 0U;
      std::uint32_t update = 0U, destroy = 0U, init = 1U, action = 0U, slot = 50U, owner = 0U, header = 0U;
      std::uint8_t room = 0U; std::uint16_t flags = 0U;
      if (!ReadSpawn(memory, mSources, play, binding.Identity.Index, original) || original != binding.Identity ||
          !memory.Read16(binding.Address, &id) || id != original.Spawn.Id ||
          !memory.Read8(binding.Address + 3U, &room) || room != mArea.Room.Room ||
          !memory.Read16(binding.Address + 0x1CU, &params) ||
          !memory.Read32(binding.Address + 0x134U, &init) || init != 0U ||
          !memory.Read32(binding.Address + 0x138U, &destroy) ||
          !memory.Read32(binding.Address + 0x13CU, &update) ||
          (update != UpdatePc(id) && !(update == 0U && binding.Lifecycle == 2U && (binding.Motion & 4U) != 0U)) ||
          !memory.Read32(binding.Address + ActionOffset(id), &action)) return false;
      const auto *ice = LanSettledIceBlocks::Classifier(id);
      const auto expectedDestroy = DestroyPcFor(id);
      const bool ownAction = id == kActorId ? (action == kIdle || action == kOnActor || action == kPush || action == kFall) :
          ice ? (action == ice->Idle || action == ice->Slide || action == ice->Reset || action == ice->Rise ||
                 (ice == &LanSettledIceBlocks::kGnd ? action == LanSettledIceBlocks::kGndHole : action == LanSettledIceBlocks::kObjectsSolved)) :
          id == LanSettledCrates::kActorId ? (LanSettledCrates::Idle(action) || LanSettledCrates::Moving(action)) :
          LanSettledOtherBlocks::Supported(id, original.Spawn.Params) ? (LanSettledOtherBlocks::IdleFor(id, action) || LanSettledOtherBlocks::MovingFor(id, action)) :
          (LanSettledHeavyBlocks::Idle(action) || LanSettledHeavyBlocks::Moving(action));
      if (destroy != expectedDestroy || !ownAction) return false;
      const auto expectedParams = ice ? (id == LanSettledIceBlocks::kGnd.Id && original.Spawn.Position[0] == 3032 ? 1U : 0U) :
          id == LanSettledOtherBlocks::kHasi.Id ? 2U :
          id == LanSettledHeavyBlocks::kActorId && mArea.Room.Scene == 0x64U ? ((original.Spawn.Params & 0xFF00U) | 4U) : original.Spawn.Params;
      if (params != expectedParams) return false;
      for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
        std::uint16_t rotation = 0U;
        if (!memory.Read16(binding.Address + 0x14U + axis * 2U, &rotation) ||
            static_cast<std::int16_t>(rotation) != original.Spawn.Rotation[axis]) return false;
      }
      if (!memory.Read32(binding.Address + 0x1A4U, &slot) || slot >= 50U ||
          !memory.Read16(play + 0xAE8U + 0x151CU + slot * 2U, &flags) || (flags & 3U) != 1U ||
          !memory.Read32(play + 0xAE8U + slot * 0x6CU + 4U, &owner) || owner != binding.Address ||
          !memory.Read32(play + 0xAE8U + slot * 0x6CU + 8U, &header) || header == 0U) return false;
      Actor actor; actor.Address = binding.Address; actor.Action = binding.Action; actor.Collision = slot;
      actor.Observed.Identity = original; actor.Observed.Generation = binding.Generation; actor.Observed.Lifecycle = binding.Lifecycle;
      actor.MovingLocally = (binding.Motion & 1U) != 0U; actor.PendingSettle = (binding.Motion & 2U) != 0U;
      actor.ReportedRemoved = (binding.Motion & 4U) != 0U; actor.HasEndpoint = (binding.Motion & 8U) != 0U;
      Transform current;
      if (!ReadTransform(memory, binding.Address, current)) return false;
      actor.Observed.Value = actor.HasEndpoint ? binding.Endpoint : current;
      restored.push_back(actor);
    }
    for (const auto &state : receipt.Retired) { Key original;
      if (!ReadSpawn(memory, mSources, play, state.Identity.Index, original) || original != state.Identity) return false;
    }
    // Commit associations only after every receipt row passed native validation.
    mActors = std::move(restored); mRetired = receipt.Retired; mGenerations = {};
    for (const auto &actor : mActors) mGenerations[actor.Observed.Identity.Index] = actor.Observed.Generation;
    for (const auto &state : mRetired) mGenerations[state.Identity.Index] = state.Generation;
    mRequest = true; return true;
  }
  void RequestSnapshot() noexcept { mRequest = true; }
  void PeerLeft(std::uint8_t player) {
    if (player >= mPeers.size()) return;
    mPeers[player] = {};
    std::erase_if(mIncoming, [&](const Incoming &value) { return value.Player == player; });
    std::erase_if(mOutgoing, [&](const LanPuzzles::Outbound &value) { return value.To == player; });
  }
  std::size_t PendingCount() const noexcept {
    std::size_t count = static_cast<std::size_t>(std::count_if(mActors.begin(), mActors.end(), [](const Actor &actor) { return actor.InitializationLanding; }));
    for (const auto &state : mCanonical) {
      const auto actor = std::find_if(mActors.begin(), mActors.end(), [&](const Actor &value) { return value.Observed.Identity == state.Identity; });
      if (actor != mActors.end() && actor->Observed.Generation == state.Generation &&
          !actor->Reinitialize && actor->AppliedEpoch == mEpoch && actor->AppliedRevision == state.Revision) continue;
      if (state.Lifecycle == 2U && std::any_of(mRetired.begin(), mRetired.end(), [&](const State &retired) {
            return retired.Identity == state.Identity && retired.Generation == state.Generation;
          })) continue;
      ++count;
    }
    return count;
  }
  bool QueueRemote(std::span<const std::uint8_t> bytes, std::uint8_t player, std::uint32_t connection) {
    if (player >= mPeers.size() || connection == 0U || mIncoming.size() == LanPuzzles::kPeers * kMaxBlocks) return false;
    const auto message = Decode(bytes);
    if (!message || message->SourceConnection != connection ||
        (message->TargetConnection != mLocalConnection && !(message->Type == Kind::Request && message->TargetConnection == 0U))) return false;
    mIncoming.push_back({player, *message}); return true;
  }
  template <typename Send> void Flush(Send &&send) {
    for (auto it = mOutgoing.begin(); it != mOutgoing.end();) {
      if (!send(it->To, it->Bytes)) break;
      it = mOutgoing.erase(it);
    }
  }
  template <typename Memory> bool View(Memory &memory, std::uint32_t play) {
    Area area;
    if (play == 0U || !memory.Read16(play + LanProgress::kPlaySceneOffset, &area.Room.Scene) ||
        !memory.Read8(play + LanPuzzles::kRoom, &area.Room.Room) || !memory.Read32(LanPuzzles::kSetup, &area.Room.Setup) ||
        !memory.Read8(0x00587966U, &area.Quest) || area.Room.Scene >= LanProgress::kSceneCount || area.Room.Room >= 64U || area.Quest > 1U)
      return false;
    if (mPlay != play || mArea != area) {
      auto incoming = std::move(mIncoming); Reset(); mIncoming = std::move(incoming); mPlay = play; mArea = area;
    }
    return true;
  }
  template <typename Memory> Counts Bind(Memory &memory, std::uint32_t address, bool original) {
    Counts counts; Actor actor; actor.Address = address;
    std::uint16_t params = 0U, id = 0U; std::uint8_t room = 0U;
    if (!memory.Read16(address, &id) || !memory.Read16(address + 0x1CU, &params) ||
        !memory.Read8(address + 3U, &room) || room != mArea.Room.Room) { ++counts.Failed; return counts; }
    if (!Supported({{id, params, {}, {}}, 0U})) { ++counts.Unsupported; return counts; }
    const auto sources = mSources.Entries(memory, mPlay);
    if (sources.empty()) { ++counts.Failed; return counts; }
    std::array<std::uint32_t, 3> home{}; std::array<std::int16_t, 3> rotation{};
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      std::uint16_t value = 0U;
      if (!memory.Read32(address + 8U + axis * 4U, &home[axis]) || !memory.Read16(address + 0x14U + axis * 2U, &value)) {
        ++counts.Failed; return counts;
      }
      rotation[axis] = static_cast<std::int16_t>(value);
    }
    Key match{}, exact{}; std::size_t matches = 0U, exactMatches = 0U;
    for (std::size_t index = 0U; index < sources.size(); ++index) {
      const auto &entry = sources[index];
      Key key{{entry.Id, entry.Params, entry.Position, entry.Rotation}, static_cast<std::uint8_t>(index)};
      if (key.Spawn.Id != id || !Supported(key)) continue;
      bool sameParams = key.Spawn.Params == params;
      if (!original && LanSettledIceBlocks::Classifier(id)) sameParams = true; // native local control, not original params
      if (!original && id == LanSettledOtherBlocks::kHasi.Id)
        sameParams = params == 2U && (key.Spawn.Params & 0xFFU) == 2U;
      if (!original && id == LanSettledHeavyBlocks::kActorId && mArea.Room.Scene == 0x64U)
        sameParams = params == static_cast<std::uint16_t>((key.Spawn.Params & 0xFF00U) | 4U);
      if (!sameParams) continue;
      bool same = true;
      for (std::uint32_t axis = 0U; axis < 3U; ++axis)
        same &= home[axis] == std::bit_cast<std::uint32_t>(static_cast<float>(key.Spawn.Position[axis]));
      if (key.Spawn.Rotation != rotation) continue;
      match = key; ++matches; if (same) { exact = key; ++exactMatches; }
    }
    // ObjOshihiki home is a mutable push-grid origin; Heavy home is a draw
    // pivot. A late binding may use only a UNIQUE original params+rotation
    // discriminator. Ice home is verified immutable and can refine it.
    const bool useExact = original || LanSettledIceBlocks::Classifier(id) != nullptr || LanSettledOtherBlocks::Supported(id, params);
    const auto &eligible = useExact ? exact : match;
    if ((useExact ? exactMatches : matches) != 1U) { ++counts.Ambiguous; return counts; }
    for (const auto &known : mActors) if (known.Address != address && known.Observed.Identity == eligible) {
      ++counts.Ambiguous; return counts;
    }
    if (mActors.size() == kMaxBlocks) { ++counts.Failed; return counts; }
    if (mGenerations[eligible.Index] == UINT32_MAX) { ++counts.Failed; return counts; }
    actor.Observed.Identity = eligible; actor.Observed.Generation = ++mGenerations[eligible.Index];
    std::erase_if(mRetired, [&](const State &state) { return state.Identity == eligible; });
    if (mActors.capacity() == 0U) mActors.reserve(kMaxBlocks);
    mActors.push_back(actor); mRequest = true; return counts;
  }
  template <typename Memory> Counts Hook(Memory &memory, std::uint32_t pc, std::uint32_t address, std::uint32_t play) {
    Counts counts;
    if (mApplying) return counts;
    if (!View(memory, play)) { ++counts.Failed; return counts; }
    auto found = std::find_if(mActors.begin(), mActors.end(), [&](const Actor &actor) { return actor.Address == address; });
    if (DestroyPc(pc)) {
      if (found != mActors.end()) {
        // Only ObjOshihiki's fall-out retirement and Heavy's verified break
        // hook are movement outcomes. Room destruction is never a break.
        if (found->Observed.Identity.Spawn.Id == kActorId && found->Action == kFall &&
            ReadTransform(memory, address, found->Observed.Value)) {
          found->Observed.Lifecycle = 2U;
          if (!Propose(found->Observed)) ++counts.Failed;
          mRetired.push_back(found->Observed);
        } else if (found->ReportedRemoved) mRetired.push_back(found->Observed);
        else if (!found->HasEndpoint && found->Observed.Identity.Spawn.Id == LanSettledHeavyBlocks::kActorId &&
                 LanSettledHeavyBlocks::ObserveInitializationRetirement(memory, play, *found)) {
          found->ReportedRemoved = true;
          if (!Propose(found->Observed)) ++counts.Failed;
          mRetired.push_back(found->Observed);
        }
        mActors.erase(found);
      }
      return counts;
    }
    if (InitPc(pc)) {
      if (found != mActors.end()) mActors.erase(found);
      return Bind(memory, address, true);
    }
    if (pc == LanSettledHeavyBlocks::kSpirit.Update) return counts; // proven static
    if (pc == LanSettledOtherBlocks::kHs.Update || pc == LanSettledOtherBlocks::kHasi.Update) {
      std::uint16_t id = 0U, params = 0U;
      if (!memory.Read16(address, &id) || !memory.Read16(address + 0x1CU, &params)) { ++counts.Failed; return counts; }
      if (!LanSettledOtherBlocks::Supported(id, params)) return counts; // explicitly classified static/water-control variants
    }
    if (found == mActors.end()) {
      counts = Bind(memory, address, false);
      if (counts.Failed != 0U || counts.Ambiguous != 0U || counts.Unsupported != 0U) return counts;
      found = std::prev(mActors.end());
    }
    if (pc == LanSettledHeavyBlocks::kBreakHook || pc == LanSettledCrates::kRemovalHook) {
      const bool described = found->Observed.Identity.Spawn.Id == LanSettledCrates::kActorId ?
          LanSettledCrates::DescribeState(memory, play, *found, pc) : LanSettledHeavyBlocks::DescribeState(memory, play, *found, pc);
      if (!found->ReportedRemoved && described) { found->ReportedRemoved = true; if (!Propose(found->Observed)) ++counts.Failed; }
      return counts;
    }
    std::uint32_t action = 0U;
    if (pc != UpdatePc(found->Observed.Identity.Spawn.Id) ||
        !memory.Read32(address + ActionOffset(found->Observed.Identity.Spawn.Id), &action)) { ++counts.Failed; return counts; }
    const State *canonical = Find(found->Observed.Identity);
    bool observed = false;
    const auto id = found->Observed.Identity.Spawn.Id;
    const bool other = LanSettledOtherBlocks::Supported(id, found->Observed.Identity.Spawn.Params);
    if (id == LanSettledHeavyBlocks::kActorId && LanSettledHeavyBlocks::InitializationLandingPending(memory, play, *found)) {
      found->InitializationLanding = true; ++counts.Deferred; return counts;
    }
    // The timed platform reaches a verified top endpoint without changing PC.
    if (other) observed = LanSettledOtherBlocks::IsSettled(memory, play, *found);
    if (!observed && Moving(action)) {
      if (!found->MovingLocally) found->Observed.Revision = canonical ? canonical->Revision : 0U;
      found->MovingLocally = true; found->PendingSettle = true; found->Action = action; return counts;
    }
    found->Action = action;
    if (!observed && !IdleFor(id, action)) { ++counts.Unsupported; return counts; }
    if (!observed && LanSettledIceBlocks::Classifier(id)) observed = LanSettledIceBlocks::Observe(memory, play, *found);
    else if (!observed && id == LanSettledHeavyBlocks::kActorId) observed = LanSettledHeavyBlocks::Observe(memory, play, *found);
    else if (!observed && id == LanSettledCrates::kActorId) observed = LanSettledCrates::Observe(memory, play, *found);
    else if (!observed && !other) {
      std::uint32_t floor = 0U;
      observed = ReadTransform(memory, address, found->Observed.Value) && Valid(found->Observed) && Registration(memory, play, *found) &&
          memory.Read32(address + 0x84U, &floor) && std::abs(std::bit_cast<float>(floor) - std::bit_cast<float>(found->Observed.Value.Position[1])) <= 0.01F;
    }
    if (!observed) { ++counts.Deferred; return counts; }
    found->HasEndpoint = true;
    if (found->PendingSettle && !Propose(found->Observed)) { ++counts.Failed; return counts; }
    found->MovingLocally = false; found->PendingSettle = false; return counts;
  }
  void Tick(bool host, std::uint32_t session) {
    mConnected = true;
    if (mLocalConnection == 0U) throw std::runtime_error("settled block authority has no native session connection identity");
    if (mPlay == 0U) return;
    mSession = session;
    if (host && mEpoch == 0U) mEpoch = (static_cast<std::uint64_t>(session) << 32U) | mLife;
    if (host) for (const auto &actor : mActors) if (actor.HasEndpoint && Valid(actor.Observed)) {
      if (mAuthority.Seed(actor.Observed)) Publish(*mAuthority.Find(actor.Observed.Identity));
    }
    if (host) for (const auto &state : mRetired)
      if (mAuthority.Seed(state)) Publish(*mAuthority.Find(state.Identity));
    for (const auto &incoming : mIncoming) Receive(incoming.Player, incoming.Value, host, session);
    mIncoming.clear();
    if (mRequest) {
      if (host) {
        Message discovery{Kind::Request, mArea, mLife, 0U, ++mSequence, mEpoch};
        discovery.SourceConnection = mLocalConnection;
        mOutgoing.push_back({0xFFU, Encode(discovery)});
        for (std::uint8_t player = 1U; player < mPeers.size(); ++player) if (mPeers[player].Life != 0U)
          Send(player, Kind::Snapshot, mAuthority.Snapshot());
      } else Send(0U, Kind::Request, {});
      mRequest = false;
    }
    for (const auto &proposal : mProposals) {
      if (host) { if (auto state = mAuthority.Apply(proposal)) Publish(*state); }
      else if (mEpoch != 0U && mPeers[0].Life != 0U) Send(0U, Kind::Proposal, std::span(&proposal, 1U));
      else mRequest = true;
    }
    mProposals.clear();
  }
  template <typename Memory, typename Native, typename Spawn>
  Counts Apply(Memory &memory, bool idle, Native &&native, Spawn &&spawn) {
    Counts counts;
    struct Applying { bool &Flag; explicit Applying(bool &flag) : Flag(flag) { Flag = true; } ~Applying() { Flag = false; } } applying(mApplying);
    for (auto &actor : mActors) if (actor.InitializationLanding) {
      if (!idle || !CollisionReady(memory, mPlay) ||
          !LanSettledHeavyBlocks::CompleteInitializationLanding(memory, mPlay, actor, native)) { ++counts.Deferred; continue; }
      actor.InitializationLanding = false; actor.HasEndpoint = true; ++counts.Applied;
    }
    for (const auto &canonical : mCanonical) {
      auto found = std::find_if(mActors.begin(), mActors.end(), [&](const Actor &actor) { return actor.Observed.Identity == canonical.Identity; });
      if (found == mActors.end()) {
        if (canonical.Lifecycle == 2U && std::any_of(mRetired.begin(), mRetired.end(), [&](const State &state) {
              return state.Identity == canonical.Identity && state.Generation == canonical.Generation;
            })) continue;
        if (!idle || !MissingSafe(memory, canonical.Identity, counts)) { ++counts.Deferred; continue; }
        if (canonical.Lifecycle == 2U) { mRetired.push_back(canonical); continue; }
        found = SpawnNative(memory, canonical, spawn, native);
      } else if (found->Reinitialize || canonical.Generation > found->Observed.Generation) {
        // A canonical room/load epoch or native reincarnation resets ONLY
        // this matching block. Never rerun Init on a live resource owner.
        if (!idle || !Safe(memory, mPlay, *found, true)) { ++counts.Deferred; continue; }
        const auto slot = found->Collision;
        std::optional<std::uint16_t> counter;
        if (canonical.Identity.Spawn.Id == LanSettledCrates::kActorId) {
          std::uint16_t saved = 0U;
          if (!LanSettledCrates::ReadInitCounter(memory, saved)) throw std::runtime_error("native crate initialization counter is invalid");
          counter = saved;
        }
        try {
          if (!native(0x002DA114U, found->Address, mPlay) || !native(kDynaRebuild, mPlay, mPlay + 0xAE8U))
            throw std::runtime_error("settled block native reset retirement failed");
          std::uint16_t flags = 1U;
          if (!memory.Read16(mPlay + 0xAE8U + 0x151CU + slot * 2U, &flags) || (flags & 1U) != 0U)
            throw std::runtime_error("settled block reset retained old dynamic collision");
          mActors.erase(found);
          if (canonical.Lifecycle == 2U) {
            if (counter) LanSettledCrates::RestoreInitCounter(memory, *counter);
            mRetired.push_back(canonical); ++counts.Applied; continue;
          }
          found = SpawnNative(memory, canonical, spawn, native, counter);
        } catch (...) { if (counter) LanSettledCrates::RestoreInitCounter(memory, *counter); throw; }
      }
      auto &actor = *found;
      if (canonical.Generation < actor.Observed.Generation) { ++counts.Deferred; continue; }
      if (!actor.Reinitialize && actor.AppliedEpoch == mEpoch && actor.AppliedRevision == canonical.Revision) continue;
      Transform current;
      if (!ReadTransform(memory, actor.Address, current)) { ++counts.Failed; continue; }
      if (current == canonical.Value && actor.Observed.Lifecycle == canonical.Lifecycle) {
        actor.Observed = canonical; actor.AppliedEpoch = mEpoch; actor.AppliedRevision = canonical.Revision; continue;
      }
      if (!idle || !Safe(memory, mPlay, actor)) { ++counts.Deferred; continue; }
      if (!ApplyNative(memory, mPlay, actor, canonical, native)) { ++counts.Failed; continue; }
      actor.HasEndpoint = true; actor.AppliedEpoch = mEpoch; actor.AppliedRevision = canonical.Revision;
      ++counts.Applied;
      if (canonical.Lifecycle == 2U) { mRetired.push_back(canonical); mActors.erase(found); }
    }
    return counts;
  }
private:
  template <typename Memory> bool MissingSafe(Memory &memory, const Key &key, Counts &counts) {
    Key original;
    const auto sources = mSources.Entries(memory, mPlay);
    if (!ReadSpawn(memory, mSources, mPlay, key.Index, original) || original != key) { ++counts.Failed; return false; }
    for (std::size_t index = 0U; index < sources.size(); ++index) {
      Key other;
      if (!ReadSpawn(memory, mSources, mPlay, static_cast<std::uint8_t>(index), other)) { ++counts.Failed; return false; }
      if (other.Index != key.Index && other.Spawn == key.Spawn) { ++counts.Ambiguous; return false; }
    }
    if (!CollisionReady(memory, mPlay)) return false;
    for (std::uint32_t category = 0U; category < LanActors::kActorCategories; ++category) {
      std::uint32_t address = 0U;
      if (!memory.Read32(mPlay + LanActors::kPlayActorContext + LanActors::kActorContextFirst + category * 8U, &address)) { ++counts.Failed; return false; }
      std::uint32_t walked = 0U;
      for (; address != 0U && walked < LanActors::kActorWalkLimit; ++walked) {
        std::uint16_t id = 0U; std::uint8_t room = 0U; std::uint32_t next = 0U;
        if (!memory.Read16(address, &id) || !memory.Read8(address + 3U, &room) ||
            !memory.Read32(address + LanActors::kActorNext, &next)) { ++counts.Failed; return false; }
        if (id == key.Spawn.Id && room == mArea.Room.Room && std::none_of(mActors.begin(), mActors.end(), [&](const Actor &known) {
              return known.Address == address && known.Observed.Identity != key;
            })) { ++counts.Ambiguous; return false; }
        address = next;
      }
      if (address != 0U) { ++counts.Failed; return false; }
    }
    std::uint32_t player = 0U, pushing = 0U, update = 0U;
    return memory.Read32(mPlay + 0x20ACU, &player) && player != 0U &&
           memory.Read32(player + LanActors::kActorUpdate, &update) && update != 0U &&
           memory.Read32(player + 0x1714U, &pushing) && (pushing & 0x10U) == 0U;
  }
  template <typename Memory, typename Spawn, typename Native>
  std::vector<Actor>::iterator SpawnNative(Memory &memory, const State &canonical, Spawn &spawn, Native &native,
                                         std::optional<std::uint16_t> savedCounter = std::nullopt) {
    if (mActors.size() == kMaxBlocks) throw std::runtime_error("settled native block owner capacity exceeded");
    Key original;
    if (!ReadSpawn(memory, mSources, mPlay, canonical.Identity.Index, original) || original != canonical.Identity)
      throw std::runtime_error("settled native spawn source does not match canonical identity");
    const bool crate = canonical.Identity.Spawn.Id == LanSettledCrates::kActorId;
    if (crate && !savedCounter) {
      std::uint16_t value = 0U;
      if (!LanSettledCrates::ReadInitCounter(memory, value)) throw std::runtime_error("native crate initialization counter is invalid");
      savedCounter = value;
    }
    std::uint32_t address = 0U;
    try {
      address = spawn(canonical);
      if (address == 0U) throw std::runtime_error("settled block native spawn failed; no duplicate retry");
      if (crate && canonical.Lifecycle == 1U) {
        std::uint16_t incremented = 0U;
        if (!LanSettledCrates::ReadInitCounter(memory, incremented) || incremented != LanSettledCrates::SolvedSlot(canonical) + 1)
          throw std::runtime_error("native crate initialization order did not match original spawn identity");
      }
    } catch (...) { if (savedCounter) LanSettledCrates::RestoreInitCounter(memory, *savedCounter); throw; }
    if (savedCounter) LanSettledCrates::RestoreInitCounter(memory, *savedCounter);
    Actor actor; actor.Address = address; actor.Observed.Identity = canonical.Identity; actor.Observed.Generation = canonical.Generation;
    bool observed = false;
    if (LanSettledIceBlocks::Classifier(canonical.Identity.Spawn.Id)) observed = LanSettledIceBlocks::Observe(memory, mPlay, actor);
    else if (canonical.Identity.Spawn.Id == LanSettledHeavyBlocks::kActorId) {
      if (LanSettledHeavyBlocks::InitializationLandingPending(memory, mPlay, actor) &&
          (!CollisionReady(memory, mPlay) || !LanSettledHeavyBlocks::CompleteInitializationLanding(memory, mPlay, actor, native)))
        throw std::runtime_error("new heavy owner could not complete its actual native landing");
      observed = LanSettledHeavyBlocks::Observe(memory, mPlay, actor);
    }
    else if (canonical.Identity.Spawn.Id == LanSettledCrates::kActorId) observed = LanSettledCrates::Observe(memory, mPlay, actor);
    else if (LanSettledOtherBlocks::Supported(canonical.Identity.Spawn.Id, canonical.Identity.Spawn.Params)) observed = LanSettledOtherBlocks::Observe(memory, mPlay, actor);
    else observed = memory.Read32(address + LanPuzzles::kAction, &actor.Action) && Idle(actor.Action) &&
                    ReadTransform(memory, address, actor.Observed.Value) && Registration(memory, mPlay, actor) && Valid(actor.Observed);
    if (!observed) throw std::runtime_error("settled block new native owner failed initialization; guest must not resume");
    actor.HasEndpoint = true;
    mGenerations[canonical.Identity.Index] = canonical.Generation;
    std::erase_if(mRetired, [&](const State &state) { return state.Identity == canonical.Identity; });
    mActors.push_back(actor); return std::prev(mActors.end());
  }
  bool Propose(const State &state) {
    if (!mConnected) return true; // provenance observation continues in single player
    if (!Valid(state) || mProposals.size() == kMaxBlocks) return false;
    if (mProposals.capacity() == 0U) mProposals.reserve(kMaxBlocks);
    mProposals.push_back(state); return true;
  }
  struct Peer { std::uint32_t Life = 0U, Sequence = 0U; };
  struct Incoming { std::uint8_t Player; Message Value; };
  const State *Find(const Key &key) const {
    const auto it = std::find_if(mCanonical.begin(), mCanonical.end(), [&](const State &state) { return state.Identity == key; });
    return it == mCanonical.end() ? nullptr : &*it;
  }
  void Accept(const State &state) {
    for (auto &canonical : mCanonical) if (canonical.Identity == state.Identity) {
      if (state.Generation > canonical.Generation || (state.Generation == canonical.Generation && state.Revision >= canonical.Revision)) canonical = state;
      return;
    }
    if (mCanonical.size() < kMaxBlocks) mCanonical.push_back(state);
  }
  void Publish(const State &state) {
    Accept(state);
    for (std::uint8_t player = 1U; player < mPeers.size(); ++player) if (mPeers[player].Life != 0U)
      Send(player, Kind::Commit, std::span(&state, 1U));
  }
  void Send(std::uint8_t to, Kind kind, std::span<const State> states) {
    Message message{kind, mArea, mLife, mPeers[to].Life, ++mSequence,
                    mEpoch != 0U ? mEpoch : static_cast<std::uint64_t>(mSession) << 32U};
    message.SourceConnection = mLocalConnection; message.TargetConnection = mPeerConnections[to];
    message.States.assign(states.begin(), states.end());
    mOutgoing.push_back({to, Encode(message)});
  }
  void Receive(std::uint8_t player, const Message &message, bool host, std::uint32_t session) {
    if (message.Location != mArea || message.SourceConnection != mPeerConnections[player] ||
        (message.TargetConnection != mLocalConnection && !(message.Type == Kind::Request && message.TargetConnection == 0U))) return;
    auto &peer = mPeers[player];
    if (host) {
      if (player == 0U) return;
      if (message.Type == Kind::Request) {
        if (message.SourceLife < peer.Life || (message.Epoch >> 32U) != session) return;
        peer = {message.SourceLife, 0U}; Send(player, Kind::Snapshot, mAuthority.Snapshot()); return;
      }
      if (message.Type != Kind::Proposal || message.TargetLife != mLife || message.Epoch != mEpoch ||
          message.SourceLife != peer.Life || message.Sequence <= peer.Sequence) return;
      peer.Sequence = message.Sequence;
      if (auto canonical = mAuthority.Apply(message.States[0])) Publish(*canonical);
    } else {
      if (player == 0U && message.Type == Kind::Request) {
        if (message.SourceLife >= peer.Life && (message.Epoch >> 32U) == session) mRequest = true;
        return;
      }
      if (player != 0U || (message.Type != Kind::Snapshot && message.Type != Kind::Commit) ||
          message.TargetLife != mLife || (message.Epoch >> 32U) != session || message.Epoch < mEpoch ||
          (message.Epoch == mEpoch && message.Sequence <= peer.Sequence)) return;
      if (message.Epoch != mEpoch && message.Type != Kind::Snapshot) { mRequest = true; return; }
      if (message.Epoch != mEpoch) {
        if (mEpoch != 0U) for (auto &actor : mActors) actor.Reinitialize = true;
        mCanonical.clear(); mProposals.clear(); mRetired.clear();
        if (mEpoch == 0U) for (auto &actor : mActors) for (const auto &state : message.States)
          if (actor.Observed.Identity == state.Identity &&
              (actor.Observed.Generation != state.Generation ||
               ((actor.Observed.Identity.Spawn.Id == LanSettledHeavyBlocks::kActorId || actor.Observed.Identity.Spawn.Id == LanSettledCrates::kActorId ||
                 actor.Observed.Identity.Spawn.Id == LanSettledOtherBlocks::kHs.Id) && actor.Observed.Lifecycle != 0U &&
                (actor.Observed.Lifecycle != state.Lifecycle || actor.Observed.Value != state.Value)))) actor.Reinitialize = true;
      }
      mEpoch = message.Epoch; peer = {message.SourceLife, message.Sequence};
      for (const auto &state : message.States) Accept(state);
    }
  }
  const NativeRoomSpawns::Catalog &mSources;
  Area mArea;
  std::uint32_t mPlay = 0U, mLife = 1U, mSequence = 0U, mSession = 0U;
  std::uint32_t mLocalConnection = 0U;
  std::array<std::uint32_t, LanPuzzles::kPeers> mPeerConnections{};
  std::uint64_t mEpoch = 0U;
  bool mRequest = true, mApplying = false, mConnected = false;
  Authority mAuthority;
  std::array<std::uint32_t, 256> mGenerations{};
  std::array<Peer, LanPuzzles::kPeers> mPeers{};
  std::vector<Actor> mActors;
  std::vector<State> mCanonical, mProposals;
  std::vector<State> mRetired;
  std::vector<Incoming> mIncoming;
  std::vector<LanPuzzles::Outbound> mOutgoing;
};

} // namespace Oot3dNativeGame::LanSettledBlocks
