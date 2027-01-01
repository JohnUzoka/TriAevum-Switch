// LAN shared progress (oot3d_lan_progress.h): what is sent for each kind of
// save change, what never is, the live flags of the current scene, the idle
// gate, item gives, upgrades, the union on join and no echo of applied changes;
// the chests and floor items another player took, refreshed in this player's
// room (oot3d_lan_actors.h).
#include "oot3d_lan_actors.h"
#include "oot3d_lan_progress.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

namespace {

using namespace Oot3dNativeGame::LanProgress;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

struct FakeMemory {
  std::map<std::uint32_t, std::uint8_t> Bytes;
  std::uint32_t RefuseWrite = 0U;
  bool Read8(std::uint32_t address, std::uint8_t *value) {
    const auto it = Bytes.find(address);
    if (it == Bytes.end()) return false;
    *value = it->second;
    return true;
  }
  bool Write8(std::uint32_t address, std::uint8_t value) {
    if (address == RefuseWrite) return false;
    Bytes[address] = value;
    return true;
  }
  bool Read32(std::uint32_t address, std::uint32_t *value) {
    std::uint32_t word = 0U;
    for (std::uint32_t byte = 0; byte < 4U; ++byte) {
      std::uint8_t part = 0U;
      if (!Read8(address + byte, &part)) return false;
      word |= static_cast<std::uint32_t>(part) << (8U * byte);
    }
    *value = word;
    return true;
  }
  bool Write32(std::uint32_t address, std::uint32_t value) {
    for (std::uint32_t byte = 0; byte < 4U; ++byte) Write8(address + byte, static_cast<std::uint8_t>(value >> (8U * byte)));
    return true;
  }
  std::uint8_t &Save(std::uint32_t offset) { return Bytes[kSaveContext + offset]; }
};

constexpr std::uint32_t kPlay = 0x08000000U;
constexpr std::uint16_t kScene = 0x55U; // Kokiri Forest
constexpr SceneView kView{true, kPlay, kScene};

FakeMemory NewGame() {
  FakeMemory memory;
  for (std::uint32_t offset = 0; offset < kSaveSize; ++offset) memory.Save(offset) = 0U;
  for (std::uint32_t slot = 0; slot < 26U; ++slot) memory.Save(kItemsOffset + slot) = 0xFFU;
  for (const std::uint32_t live : kLiveSceneFlagOffsets)
    for (std::uint32_t byte = 0; byte < 4U; ++byte) memory.Bytes[kPlay + live + byte] = 0U;
  return memory;
}

std::uint32_t SceneField(std::uint16_t scene, std::uint32_t field) {
  return kSceneFlagsOffset + kSceneFlagsStride * scene + 4U * field;
}

// Detect, then hand the message to `other` (as the session would).
bool Relay(ProgressSync &from, FakeMemory &memory, ProgressSync &to) {
  const auto message = from.Detect(memory, kView);
  if (message.empty()) return false;
  Require(to.QueueRemote(message), "a sent message decodes");
  return true;
}

void TestDetect() {
  auto a = NewGame();
  ProgressSync sync;
  Require(sync.Detect(a, kView).empty() && sync.SnapshotDue(), "the first gameplay frame only takes the baseline");
  ProgressSync peer;
  auto b = NewGame();
  peer.Detect(b, kView);

  // Never shared: health, the magic left, rupees, ammo, equips.
  a.Save(0x44) = 0x30;
  a.Save(0x47) = 0x20;
  a.Save(0x48) = 99;
  a.Save(0xA6) = 20;
  a.Save(0x80) = 0x3B;
  Require(!Relay(sync, a, peer), "per-player fields are not sent");

  // Grow-only: a medallion; its loss is not sent.
  a.Save(0xBC) = 0x01;
  Require(Relay(sync, a, peer) && peer.Queued() == 1U, "a medallion is sent");
  a.Save(0xBC) = 0x00;
  Require(!Relay(sync, a, peer), "a grow-only bit going away is not sent");

  // Toggling: an event flag both ways, but not Lake Hylia's water.
  a.Save(0xEEC) = 0x04;
  Require(Relay(sync, a, peer), "an event flag set is sent");
  a.Save(0xEEC) = 0x00;
  Require(Relay(sync, a, peer), "an event flag cleared is sent");
  a.Save(0xEEC + 13U) = 0x02;
  Require(!Relay(sync, a, peer), "Lake Hylia's water level stays per player");

  // The broken Giant's Knife bit, the Treasure Chest Shop's chests.
  a.Save(0xB6) = 0x08;
  a.Save(SceneField(16, 0)) = 0x01;
  Require(!Relay(sync, a, peer), "ignored bits are not sent");

  // Items gained and upgraded in place.
  a.Save(kItemsOffset + 9U) = 0x0A;
  Require(Relay(sync, a, peer), "the Hookshot is sent");
  a.Save(kItemsOffset + 9U) = 0x0B;
  Require(Relay(sync, a, peer), "the Longshot is sent");
  Require(peer.Queued() == 5U, "medallion, flag set and clear, hookshot, longshot");
}

void TestLiveSceneFlags() {
  auto a = NewGame(), b = NewGame();
  ProgressSync sa, sb;
  sa.Detect(a, kView);
  sb.Detect(b, kView);
  // A chest opened in the current scene is only in the live copy.
  a.Bytes[kPlay + kLiveSceneFlagOffsets[0]] = 0x04;
  Require(Relay(sa, a, sb), "a chest of the current scene is sent from the live flags");
  const auto gives = sb.Apply(b, kView, false);
  Require(gives.empty(), "nothing to give");
  Require(b.Save(SceneField(kScene, 0)) == 0x04, "the save copy takes the chest");
  Require(b.Bytes[kPlay + kLiveSceneFlagOffsets[0]] == 0x04, "the live copy takes it too, even while not idle");
  Require(sb.Detect(b, kView).empty(), "an applied flag is not sent back");

  // Another scene's switch flag: only the save copy.
  a.Save(SceneField(0x51, 1) + 2U) = 0x80;
  Require(Relay(sa, a, sb), "another scene's switch flag is sent");
  sb.Apply(b, kView, false);
  Require(b.Save(SceneField(0x51, 1) + 2U) == 0x80, "it is written to that scene's save flags");
}

// The chests and floor items another player took in this player's room: the
// live sets Apply reports, then the actors refreshed (oot3d_lan_actors.h).
void TestLiveSets() {
  auto a = NewGame(), b = NewGame();
  ProgressSync sa, sb;
  sa.Detect(a, kView);
  sb.Detect(b, kView);
  a.Bytes[kPlay + kLiveSceneFlagOffsets[0]] = 0x04;      // chest 2
  a.Bytes[kPlay + kLiveSceneFlagOffsets[3] + 1U] = 0x20; // collectible 13 (a heart piece)
  a.Bytes[kPlay + kLiveSceneFlagOffsets[1]] = 0x01;      // switch 0 (a door's, or a floor switch)
  a.Save(SceneField(0x51, 0)) = 0x08;                     // another scene's chest
  Require(Relay(sa, a, sb), "sent");
  sb.Apply(b, kView, false);
  Require(sb.LiveSetsPending() == 3U, "three live sets wait for the refresh");
  const auto sets = sb.TakeLiveSets();
  Require(sets == std::vector<LiveFlagSet>{{LiveFlagField::Chest, 2U},
                                           {LiveFlagField::Switch, 0U},
                                           {LiveFlagField::Collectible, 13U}},
          "this room's chest, switch and collectible flags, not other scenes");
  Require(sb.TakeLiveSets().empty(), "taken once");
  // A clear (the toggling rule) refreshes nothing; a chest already open here
  // neither.
  a.Bytes[kPlay + kLiveSceneFlagOffsets[0]] = 0x00;
  Require(Relay(sa, a, sb), "the clear is sent");
  sb.Apply(b, kView, false);
  a.Bytes[kPlay + kLiveSceneFlagOffsets[0]] = 0x04;
  b.Bytes[kPlay + kLiveSceneFlagOffsets[0]] = 0x04;
  sb.Detect(b, kView); // B opened it itself
  Require(Relay(sa, a, sb), "set again");
  sb.Apply(b, kView, false);
  Require(sb.LiveSetsPending() == 0U, "no refresh for a clear or a chest B opened itself");
  // Pending sets go with a scene change.
  a.Bytes[kPlay + kLiveSceneFlagOffsets[0]] = 0x0C;
  Require(Relay(sa, a, sb), "chest 3");
  sb.Apply(b, kView, false);
  Require(sb.LiveSetsPending() == 1U, "pending");
  sb.Detect(b, SceneView{true, kPlay, 0x56U});
  Require(sb.LiveSetsPending() == 0U, "forgotten on a scene change");
}

struct ActorMemory : FakeMemory {
  std::vector<std::uint32_t> Stores;
  bool Write32(std::uint32_t address, std::uint32_t value) {
    Stores.push_back(address);
    return FakeMemory::Write32(address, value);
  }
  bool IsWritable(std::uint32_t address, std::uint32_t size) {
    if (RefuseWrite >= address && RefuseWrite - address < size) return false;
    for (std::uint32_t byte = 0U; byte < size; ++byte)
      if (!Bytes.contains(address + byte)) return false;
    return true;
  }
  bool Read16(std::uint32_t address, std::uint16_t *value) {
    std::uint8_t low = 0U, high = 0U;
    if (!Read8(address, &low) || !Read8(address + 1U, &high)) return false;
    *value = static_cast<std::uint16_t>(low | (high << 8U));
    return true;
  }
  void Write16(std::uint32_t address, std::uint16_t value) {
    Write8(address, static_cast<std::uint8_t>(value));
    Write8(address + 1U, static_cast<std::uint8_t>(value >> 8U));
  }
  // A live actor (draw and update set) of `id` at `actor`, linked first in
  // `category`.
  void AddActor(std::uint32_t actor, std::uint32_t category, std::uint16_t id, std::uint16_t params) {
    using namespace Oot3dNativeGame::LanActors;
    for (std::uint32_t offset = 0; offset < 0x200U; offset += 4U) Write32(actor + offset, 0U);
    Write16(actor + kActorId, id);
    Write8(actor + kActorRoom, 2U);
    Write32(actor + kActorFlags, 0x11U);
    for (std::uint32_t axis = 0; axis < 3U; ++axis) {
      Write32(actor + kActorHomePosition + 4U * axis, std::bit_cast<std::uint32_t>(100.0F * (axis + 1U)));
      Write16(actor + kActorHomeRotation + 2U * axis, static_cast<std::uint16_t>(0x1000U * (axis + 1U)));
    }
    Write16(actor + kActorParams, params);
    Write32(actor + kActorUpdate, 0x00200000U);
    Write32(actor + kActorDraw, 0x00200004U);
    const std::uint32_t head = kPlay + kPlayActorContext + kActorContextFirst + 8U * category;
    std::uint32_t first = 0U;
    Read32(head, &first);
    Write32(actor + kActorNext, first);
    Write32(head, actor);
  }
};

constexpr std::uint32_t kMido = 0x08200000U, kMidoFairy = 0x08201000U, kGatePlayer = 0x08202000U;
constexpr std::uint32_t kMidoReplacement = 0x08203000U, kReplacementFairy = 0x08204000U;

ActorMemory MidoMemory() {
  using namespace Oot3dNativeGame::LanActors;
  ActorMemory memory;
  memory.Bytes = NewGame().Bytes;
  for (std::uint32_t category = 0U; category < kActorCategories; ++category)
    memory.Write32(kPlay + kPlayActorContext + kActorContextFirst + 8U * category, 0U);
  memory.Write32(kSaveContext + 4U, 1U);
  memory.Write16(kSaveContext + 0x44U, 0x30U);
  memory.Save(kMidoGateCompletionOffset) = 0x10U;
  memory.AddActor(kGatePlayer, 2U, 0U, 0U);
  memory.Write32(kPlay + kPlayPlayer, kGatePlayer);
  for (const std::uint32_t offset : kPlayerInteractionActors) memory.Write32(kGatePlayer + offset, 0U);
  memory.AddActor(kMido, kNpcCategory, kEnMd, 0x0100U);
  memory.Write16(kMido + kActorHomeRotation + 2U, 0xA123U);
  memory.Write32(kMido + kActorUpdate, kEnMdUpdate);
  memory.Write32(kMido + kEnMdAction, kEnMdBlockingAction);
  memory.Write16(kMido + kEnMdTalkState, 0U);
  memory.AddActor(kMidoFairy, 7U, kEnElf, kNpcFairyParams);
  memory.Write32(kMidoFairy + kActorUpdate, kEnElfUpdate);
  memory.Write32(kMidoFairy + kActorParent, kMido);
  memory.Write32(kMido + kActorChild, kMidoFairy);
  return memory;
}

// The spawn seam supplies the state of a completed native initialization;
// it does not replace or exercise the ELF's EnMd_Init body on the host.
std::uint32_t SpawnCompletedMido(ActorMemory &memory, const Oot3dNativeGame::LanActors::SpawnRequest &request) {
  using namespace Oot3dNativeGame::LanActors;
  std::uint32_t update = 0U;
  Require(memory.Read32(kMido + kActorUpdate, &update) && update == kEnMdUpdate &&
              memory.Read32(kMidoFairy + kActorUpdate, &update) && update == kEnElfUpdate,
          "native replacement is requested before retiring the old NPC or fairy");
  memory.AddActor(kMidoReplacement, kNpcCategory, request.Id, request.Params);
  for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
    memory.Write32(kMidoReplacement + kActorHomePosition + 4U * axis,
                   std::bit_cast<std::uint32_t>(request.Position[axis]));
    memory.Write16(kMidoReplacement + kActorHomeRotation + 2U * axis,
                   static_cast<std::uint16_t>(request.Rotation[axis]));
  }
  memory.Write32(kMidoReplacement + kActorUpdate, kEnMdUpdate);
  memory.Write32(kMidoReplacement + kEnMdAction, kEnMdCompletedAction);
  memory.Write16(kMidoReplacement + kEnMdTalkState, 0U);
  memory.AddActor(kReplacementFairy, 7U, kEnElf, kNpcFairyParams);
  memory.Write32(kReplacementFairy + kActorUpdate, kEnElfUpdate);
  memory.Write32(kReplacementFairy + kActorParent, kMidoReplacement);
  memory.Write32(kMidoReplacement + kActorChild, kReplacementFairy);
  return kMidoReplacement;
}

void TestMidoGateConsumer() {
  using namespace Oot3dNativeGame::LanActors;
  auto memory = MidoMemory();
  memory.Save(kMidoGateCompletionOffset) = 0U;
  memory.Write16(kSaveContext + 0x8AU, 0x1100U);
  ProgressSync sync;
  sync.Detect(memory, kView);
  sync.QueueRemote(EncodeEvents(std::array{Event{EventType::BitSet, 0xB6U, 0U, 0U},
                                         Event{EventType::BitSet, 0xB6U, 4U, 0U}}), 2U);
  Require(sync.Apply(memory, kView, true).empty() && !sync.MidoGateRefreshPending() &&
              !sync.TakeMidoGateCompletionApplied(),
          "remote sword/shield ownership alone neither qualifies the gate nor schedules a refresh");
  const auto completion = EncodeEvents(std::array{Event{EventType::BitSet, kMidoGateCompletionOffset,
                                                       kMidoGateCompletionBit, 0U}});
  Require(sync.QueueRemote(completion, 2U), "remote qualifying completion queued");
  sync.Apply(memory, kView, false);
  Require(sync.Queued() == 1U && memory.Save(kMidoGateCompletionOffset) == 0U &&
              !sync.MidoGateRefreshPending() && !sync.TakeMidoGateCompletionApplied(),
          "unsafe global progress application produces no success receipt");
  sync.Apply(memory, kView, true);
  Require(sync.Queued() == 0U && memory.Save(kMidoGateCompletionOffset) == 0x10U &&
              sync.MidoGateRefreshPending() && sync.LiveSetsPending() == 0U &&
              sync.TakeMidoGateCompletionApplied() == std::optional<std::uint8_t>{2U} &&
              !sync.TakeMidoGateCompletionApplied(),
          "successful global completion has a one-shot sender receipt, not a live switch event");
  std::uint16_t equipped = 0U;
  Require(memory.Read16(kSaveContext + 0x8AU, &equipped) && equipped == 0x1100U,
          "remote progression never takes over local worn equipment");
  Require(sync.Detect(memory, kView).empty(), "applied completion is not echoed as local progress");
  std::uint32_t spawns = 0U;
  auto consume = [&](bool idle, auto &&spawn) {
    const auto result = RefreshMidoGate(memory, kView, idle, spawn);
    if (result.Outcome == MidoGateRefreshOutcome::Refreshed || result.Outcome == MidoGateRefreshOutcome::NotNeeded)
      sync.CompleteMidoGateRefresh();
    return result;
  };
  auto failedSpawn = [&](const SpawnRequest &) {
    ++spawns;
    return 0U;
  };
  Require(consume(false, failedSpawn).Outcome == MidoGateRefreshOutcome::Deferred && spawns == 0U &&
              sync.MidoGateRefreshPending(),
          "pending refresh survives page/cutscene unsafe frames after the progress queue has drained");
  memory.Write32(kGatePlayer + kPlayerInteractionActors[1], kMido);
  Require(consume(true, failedSpawn).Outcome == MidoGateRefreshOutcome::Deferred && spawns == 0U &&
              sync.MidoGateRefreshPending(),
          "idle talk-candidate reference defers replacement without losing pending progress");
  memory.Write32(kGatePlayer + kPlayerInteractionActors[1], 0U);
  Require(consume(true, failedSpawn).Outcome == MidoGateRefreshOutcome::Failed && spawns == 1U &&
              sync.MidoGateRefreshPending(),
          "native spawn failure keeps refresh pending and is not counted as success");
  std::uint32_t update = 0U;
  Require(memory.Read32(kMido + kActorUpdate, &update) && update == kEnMdUpdate &&
              memory.Read32(kMidoFairy + kActorUpdate, &update) && update == kEnElfUpdate,
          "spawn failure preserves both old NPC and owned fairy");
  memory.Stores.clear();
  SpawnRequest captured;
  const auto refreshed = consume(true, [&](const SpawnRequest &request) {
    ++spawns;
    captured = request;
    return SpawnCompletedMido(memory, request);
  });
  Require(refreshed.Outcome == MidoGateRefreshOutcome::Refreshed && refreshed.Actor == kMido &&
              refreshed.Replacement == kMidoReplacement && refreshed.FairyRetired == kMidoFairy &&
              !sync.MidoGateRefreshPending() && spawns == 2U,
          "successful initialized replacement and retirement acknowledge the pending consumer");
  Require(captured.Play == kPlay && captured.Id == kEnMd && captured.Params == 0x0100U &&
              captured.Position == std::array<float, 3>{100.0F, 200.0F, 300.0F} &&
              captured.Rotation == std::array<std::int16_t, 3>{0x1000, static_cast<std::int16_t>(0xA123U), 0x3000},
          "native spawn receives exact home position, signed rotation and path params");
  std::uint8_t room = 0U;
  Require(memory.Read8(kMidoReplacement + kActorRoom, &room) && room == 2U &&
              memory.Read8(kReplacementFairy + kActorRoom, &room) && room == 2U,
          "replacement NPC and its own fairy preserve the original room");
  std::uint32_t draw = 1U, flags = 1U, parent = 0U, child = 0U;
  for (const std::uint32_t retired : {kMidoFairy, kMido})
    Require(memory.Read32(retired + kActorUpdate, &update) && update == 0U &&
                memory.Read32(retired + kActorDraw, &draw) && draw == 0U &&
                memory.Read32(retired + kActorFlags, &flags) && (flags & 1U) == 0U,
            "retired objects have the native Actor_Kill state, not a freed/copied guest object");
  const auto fairyKill = std::find(memory.Stores.begin(), memory.Stores.end(), kMidoFairy + kActorDraw);
  const auto npcKill = std::find(memory.Stores.begin(), memory.Stores.end(), kMido + kActorDraw);
  Require(fairyKill != memory.Stores.end() && npcKill != memory.Stores.end() && fairyKill < npcKill,
          "owned fairy is retired before old parent can be destroyed by the guest");
  Require(memory.Read32(kReplacementFairy + kActorUpdate, &update) && update == kEnElfUpdate &&
              memory.Read32(kReplacementFairy + kActorParent, &parent) && parent == kMidoReplacement &&
              memory.Read32(kMidoReplacement + kActorChild, &child) && child == kReplacementFairy,
          "new native-owned fairy stays live; old guest pointers are not transplanted");
  Require(sync.QueueRemote(completion, 2U), "duplicate completion queued");
  sync.Apply(memory, kView, true);
  Require(!sync.MidoGateRefreshPending() && !sync.TakeMidoGateCompletionApplied(),
          "duplicate completion cannot cause another NPC/fairy spawn");
}

void TestMidoGateInteractionAndVariants() {
  using namespace Oot3dNativeGame::LanActors;
  std::uint32_t spawns = 0U;
  auto spawn = [&](const SpawnRequest &) {
    ++spawns;
    return 0U;
  };
  auto deferred = [&](ActorMemory &memory) {
    std::uint32_t npcBefore = 0U, fairyBefore = 0U, update = 0U;
    Require(memory.Read32(kMido + kActorUpdate, &npcBefore) &&
                memory.Read32(kMidoFairy + kActorUpdate, &fairyBefore),
            "interaction fixture has readable old actor states");
    Require(RefreshMidoGate(memory, kView, true, spawn).Outcome == MidoGateRefreshOutcome::Deferred && spawns == 0U,
            "unsafe or unreadable NPC interaction never reaches native spawn");
    Require(memory.Read32(kMido + kActorUpdate, &update) && update == npcBefore &&
                memory.Read32(kMidoFairy + kActorUpdate, &update) && update == fairyBefore,
            "deferred interaction leaves the old NPC/fairy untouched");
  };
  for (const std::uint16_t talk : {1U, 2U}) {
    auto memory = MidoMemory();
    memory.Write16(kMido + kEnMdTalkState, talk);
    deferred(memory);
  }
  {
    auto memory = MidoMemory();
    memory.Write32(kMido + kActorFlags, 0x11U | kAcceptedTalkFlag);
    deferred(memory);
  }
  for (const std::uint32_t offset : kPlayerInteractionActors) {
    for (const std::uint32_t referenced : {kMido, kMidoFairy}) {
      auto memory = MidoMemory();
      memory.Write32(kGatePlayer + offset, referenced);
      deferred(memory);
    }
  }
  {
    auto memory = MidoMemory();
    memory.Write32(kMido + kActorInit, 0x0016604CU);
    deferred(memory);
  }
  {
    auto memory = MidoMemory();
    memory.Bytes.erase(kMido + kEnMdTalkState);
    deferred(memory);
  }
  {
    auto memory = MidoMemory();
    memory.RefuseWrite = kMido + kActorUpdate;
    deferred(memory);
  }
  for (const std::uint32_t field : {kActorParent, kActorParams, kActorId, kActorInit, kActorUpdate}) {
    auto memory = MidoMemory();
    if (field == kActorParams || field == kActorId)
      memory.Write16(kMidoFairy + field, 0x1234U);
    else
      memory.Write32(kMidoFairy + field, 0x1234U);
    deferred(memory);
  }
  auto notNeeded = [&](ActorMemory &memory, const SceneView &view) {
    Require(RefreshMidoGate(memory, view, true, spawn).Outcome == MidoGateRefreshOutcome::NotNeeded && spawns == 0U,
            "native age, scene and later-story variants are not replaced");
  };
  for (const std::uint16_t scene : {0x28U, 0x5BU}) {
    auto memory = MidoMemory();
    notNeeded(memory, SceneView{true, kPlay, scene});
  }
  for (const std::uint32_t field : {4U, 0xBCU, 0xEEEU, 0xEF4U, kEnMdAction}) {
    auto memory = MidoMemory();
    if (field == 4U) memory.Write32(kSaveContext + field, 0U);
    if (field == 0xBCU) memory.Write32(kSaveContext + field, 0x00040000U);
    if (field == 0xEEEU) memory.Write16(kSaveContext + field, 0x1000U);
    if (field == 0xEF4U) memory.Write16(kSaveContext + field, 1U);
    if (field == kEnMdAction) memory.Write32(kMido + field, kEnMdCompletedAction);
    notNeeded(memory, kView);
  }
  {
    auto memory = MidoMemory();
    memory.Save(kMidoGateCompletionOffset) = 0U;
    memory.Save(0xB6U) = 0x11U;
    notNeeded(memory, kView);
  }
  {
    auto memory = MidoMemory();
    memory.Write32(kMido + kActorUpdate, 0U);
    notNeeded(memory, kView);
  }
  {
    auto memory = MidoMemory();
    memory.Write32(kMido + kActorChild, 0U);
    memory.Write32(kMidoFairy + kActorParent, kGatePlayer);
    const auto result = RefreshMidoGate(memory, kView, true, [&](const SpawnRequest &request) {
      return SpawnCompletedMido(memory, request);
    });
    Require(result.Outcome == MidoGateRefreshOutcome::Refreshed && result.FairyRetired == 0U,
            "a native Mido whose independent fairy spawn failed can still be refreshed");
    std::uint32_t update = 0U;
    Require(memory.Read32(kMidoFairy + kActorUpdate, &update) && update == kEnElfUpdate,
            "an unowned fairy is never retired by proximity or actor ID alone");
  }
}

void TestMidoGateReplacementFailure() {
  using namespace Oot3dNativeGame::LanActors;
  for (const std::uint32_t refusedRoom : {0U, kMidoReplacement + kActorRoom, kReplacementFairy + kActorRoom}) {
    auto memory = MidoMemory();
    const auto result = RefreshMidoGate(memory, kView, true, [&](const SpawnRequest &request) {
      const auto replacement = SpawnCompletedMido(memory, request);
      if (refusedRoom == 0U)
        memory.Write32(replacement + kEnMdAction, kEnMdBlockingAction);
      else
        memory.RefuseWrite = refusedRoom;
      return replacement;
    });
    Require(result.Outcome == MidoGateRefreshOutcome::Failed && result.FairyRetired == 0U,
            "wrong native branch or failed room preservation cannot produce a refresh success receipt");
    std::uint32_t update = 0U;
    Require(memory.Read32(kMido + kActorUpdate, &update) && update == kEnMdUpdate &&
                memory.Read32(kMidoFairy + kActorUpdate, &update) && update == kEnElfUpdate,
            "failed replacement validation preserves old NPC and owned fairy");
    Require(memory.Read32(kMidoReplacement + kActorUpdate, &update) && update == 0U &&
                memory.Read32(kReplacementFairy + kActorUpdate, &update) && update == 0U,
            "failed initialized replacement and its validated own fairy are retired through normal kill semantics");
  }
}

void TestMidoGateSnapshotsAndReset() {
  const auto completion = EncodeEvents(std::array{Event{EventType::BitSet, kMidoGateCompletionOffset,
                                                       kMidoGateCompletionBit, 0U}});
  Save remote{};
  for (std::uint32_t slot = 0U; slot < 26U; ++slot) remote[kItemsOffset + slot] = 0xFFU;
  remote[kMidoGateCompletionOffset] = 0x10U;
  {
    auto joinedMemory = NewGame();
    ProgressSync joined;
    joined.Detect(joinedMemory, kView);
    joined.QueueRemote(EncodeSnapshot(remote), 2U);
    joined.Apply(joinedMemory, kView, true);
    Require(joined.MidoGateRefreshPending() &&
                joined.TakeMidoGateCompletionApplied() == std::optional<std::uint8_t>{2U} &&
                joined.LiveSetsPending() == 0U,
            "a completion snapshot after the baseline schedules the same global consumer");
    const auto clear = EncodeEvents(std::array{Event{EventType::BitClear, kMidoGateCompletionOffset,
                                                    kMidoGateCompletionBit, 0U}});
    joined.QueueRemote(clear);
    joined.Apply(joinedMemory, kView, true);
    Require(!joined.MidoGateRefreshPending() && !joined.TakeMidoGateCompletionApplied() &&
                joinedMemory.Save(kMidoGateCompletionOffset) == 0U,
            "cleared durable completion cancels pending reevaluation, without forcing any actor state");
  }
  auto memory = NewGame();
  ProgressSync sync;
  Require(sync.QueueRemote(EncodeSnapshot(remote), 3U), "completion snapshot before gameplay accepted");
  Require(!sync.MidoGateRefreshPending() && !sync.TakeMidoGateCompletionApplied(),
          "snapshot receipt alone is not an application/refresh success");
  sync.Detect(memory, kView);
  sync.Apply(memory, kView, true);
  Require(sync.MidoGateRefreshPending() && sync.TakeMidoGateCompletionApplied() == std::optional<std::uint8_t>{3U},
          "pre-baseline snapshot merge schedules the same durable completion consumer");
  sync.CompleteMidoGateRefresh();
  sync.QueueRemote(EncodeSnapshot(remote), 3U);
  sync.Apply(memory, kView, true);
  Require(!sync.MidoGateRefreshPending() && !sync.TakeMidoGateCompletionApplied(),
          "duplicate snapshot cannot schedule another refresh");
  const auto clear = EncodeEvents(std::array{Event{EventType::BitClear, kMidoGateCompletionOffset,
                                                  kMidoGateCompletionBit, 0U}});
  sync.QueueRemote(clear);
  sync.Apply(memory, kView, true);
  sync.QueueRemote(completion);
  sync.Apply(memory, kView, true);
  Require(sync.MidoGateRefreshPending(), "changed completion becomes pending again");
  sync.Detect(memory, SceneView{true, kPlay, 0x28U});
  Require(!sync.MidoGateRefreshPending() && !sync.TakeMidoGateCompletionApplied(),
          "scene change discards old-scene refresh work and receipt");
  sync.Reset();
  memory.Save(kMidoGateCompletionOffset) = 0U;
  sync.Detect(memory, kView);
  sync.QueueRemote(completion, 4U);
  memory.RefuseWrite = kSaveContext + kMidoGateCompletionOffset;
  sync.Apply(memory, kView, true);
  Require(sync.Queued() == 1U && memory.Save(kMidoGateCompletionOffset) == 0U &&
              !sync.MidoGateRefreshPending() && !sync.TakeMidoGateCompletionApplied(),
          "failed save write retains the event and produces no application success receipt");
  memory.RefuseWrite = 0U;
  sync.Apply(memory, kView, true);
  Require(sync.MidoGateRefreshPending() && sync.TakeMidoGateCompletionApplied() == std::optional<std::uint8_t>{4U},
          "successful later save write schedules exactly one refresh");
  memory.Bytes.erase(kSaveContext + 0x400U);
  sync.Detect(memory, kView);
  Require(sync.MidoGateRefreshPending(), "transient save-read failure preserves same-world pending refresh");
  memory.Save(0x400U) = 0U;
  sync.Detect(memory, kView);
  Require(sync.MidoGateRefreshPending(), "same-world rebaseline after a read failure does not drop pending work");
  sync.Reset();
  Require(!sync.MidoGateRefreshPending() && !sync.TakeMidoGateCompletionApplied(),
          "file/savestate/session reset discards pending work and application receipt");
  memory.Save(kMidoGateCompletionOffset) = 0U;
  sync.Detect(memory, kView);
  sync.QueueRemote(completion);
  sync.Apply(memory, kView, true);
  sync.Detect(memory, SceneView{});
  Require(!sync.MidoGateRefreshPending() && !sync.TakeMidoGateCompletionApplied(),
          "leaving gameplay discards old-world pending refresh");
  sync.Reset();
  memory.Save(kMidoGateCompletionOffset) = 0U;
  sync.Detect(memory, SceneView{true, kPlay, 0x5BU});
  sync.QueueRemote(EncodeSnapshot(remote), 2U);
  sync.Apply(memory, SceneView{true, kPlay, 0x5BU}, true);
  Require(memory.Save(kMidoGateCompletionOffset) == 0x10U && !sync.MidoGateRefreshPending() &&
              sync.TakeMidoGateCompletionApplied() == std::optional<std::uint8_t>{2U},
          "global completion still shares outside the forest, without changing Lost Woods Mido");
}

void TestActorRefresh() {
  using namespace Oot3dNativeGame::LanActors;
  ActorMemory memory;
  for (std::uint32_t category = 0; category < kActorCategories; ++category)
    memory.Write32(kPlay + kPlayActorContext + kActorContextFirst + 8U * category, 0U);
  constexpr std::uint32_t kChestA = 0x08100000U, kChestB = 0x08101000U, kKilled = 0x08102000U;
  constexpr std::uint32_t kHeart = 0x08103000U, kRupee = 0x08104000U, kKey = 0x08105000U, kSpawned = 0x08106000U;
  memory.AddActor(kChestA, 11U, kEnBox, 0x5842U);  // flag 2 (a small key chest)
  memory.AddActor(kChestB, 11U, kEnBox, 0x5843U);  // flag 3
  memory.AddActor(kKilled, 11U, kEnBox, 0x5842U);  // flag 2, already being deleted
  memory.Write32(kKilled + kActorUpdate, 0U);
  memory.AddActor(kHeart, 8U, kEnItem00, 0x0D06U); // heart piece, collectible 13
  memory.Write16(kHeart + kEnItem00CollectibleFlag, 13U);
  memory.AddActor(kRupee, 8U, kEnItem00, 0x0000U); // no flag
  memory.AddActor(kKey, 8U, kEnItem00, 0x0E11U);   // small key, collectible 14
  memory.Write16(kKey + kEnItem00CollectibleFlag, 14U);
  constexpr std::uint32_t kBossHeart = 0x0810C000U;
  memory.AddActor(kBossHeart, 8U, kItemBHeart, 0U);
  for (std::uint32_t offset = 0; offset < 0x200U; offset += 4U) memory.Write32(kSpawned + offset, 0U);
  // Doors: locked with switch 5 (a wooden door and a dungeon shutter), one
  // with switch 5 already open, one locked with switch 6.
  constexpr std::uint32_t kDoor = 0x08108000U, kShutter = 0x08109000U, kOpenDoor = 0x0810A000U,
                          kOtherDoor = 0x0810B000U;
  memory.AddActor(kDoor, 10U, kEnDoor, 0x0085U);
  memory.Write16(kDoor + kEnDoorLockTimer, 10U);
  memory.AddActor(kShutter, 10U, kDoorShutter, 0x02C5U);
  memory.Write8(kShutter + kDoorShutterUnlockTimer, 10U);
  memory.AddActor(kOpenDoor, 10U, kEnDoor, 0x0005U);
  memory.Write16(kOpenDoor + kEnDoorLockTimer, 0U);
  memory.AddActor(kOtherDoor, 10U, kEnDoor, 0x0086U);
  memory.Write16(kOtherDoor + kEnDoorLockTimer, 10U);

  const std::vector<LiveFlagSet> sets{{LiveFlagField::Chest, 2U}, {LiveFlagField::Collectible, 13U},
                                      {LiveFlagField::Collectible, 0U}, {LiveFlagField::Switch, 5U}};
  std::vector<SpawnRequest> requests;
  const auto counts = RefreshLiveActors(memory, kPlay, sets, [&](const SpawnRequest &request) {
    requests.push_back(request);
    return kSpawned;
  });
  Require(counts.ChestsOpened == 1U && counts.ItemsRemoved == 1U && counts.DoorsUnlocked == 2U &&
              counts.SpawnFailures == 0U,
          "counts");
  std::uint16_t timer = 1U;
  std::uint8_t shutterTimer = 1U;
  Require(memory.Read16(kDoor + kEnDoorLockTimer, &timer) && timer == 0U &&
              memory.Read8(kShutter + kDoorShutterUnlockTimer, &shutterTimer) && shutterTimer == 0U,
          "the doors locked with that switch flag are unlocked in place");
  Require(memory.Read16(kOtherDoor + kEnDoorLockTimer, &timer) && timer == 10U, "another door stays locked");
  Require(requests.size() == 1U && requests[0].Play == kPlay && requests[0].Id == kEnBox &&
              requests[0].Params == 0x5842U && requests[0].Position == std::array<float, 3>{100.0F, 200.0F, 300.0F} &&
              requests[0].Rotation == std::array<std::int16_t, 3>{0x1000, 0x2000, 0x3000},
          "the chest is spawned again in place with its params (its init opens it)");
  std::uint8_t room = 0U;
  std::uint32_t update = 1U, draw = 1U, flags = 0U;
  Require(memory.Read8(kSpawned + kActorRoom, &room) && room == 2U, "in the old chest's room");
  Require(memory.Read32(kChestA + kActorUpdate, &update) && update == 0U && memory.Read32(kChestA + kActorDraw, &draw) &&
              draw == 0U && memory.Read32(kChestA + kActorFlags, &flags) && flags == 0x10U,
          "the closed chest is killed");
  Require(memory.Read32(kChestB + kActorUpdate, &update) && update != 0U, "another chest stays");
  Require(memory.Read32(kHeart + kActorUpdate, &update) && update == 0U, "the heart piece taken elsewhere goes");
  Require(memory.Read32(kRupee + kActorUpdate, &update) && update != 0U, "flag 0 is no flag: the rupee stays");
  Require(memory.Read32(kKey + kActorUpdate, &update) && update != 0U, "a key of another flag stays");

  Require(memory.Read32(kBossHeart + kActorUpdate, &update) && update != 0U, "a boss's heart stays until its flag");
  const std::vector<LiveFlagSet> bossHeart{{LiveFlagField::Collectible, 0x1FU}};
  RefreshLiveActors(memory, kPlay, bossHeart, [](const SpawnRequest &) { return 0U; });
  Require(memory.Read32(kBossHeart + kActorUpdate, &update) && update == 0U, "taken by the other player: gone here");

  // A failed spawn leaves the closed chest (a reload still shows it open).
  constexpr std::uint32_t kChestC = 0x08107000U;
  memory.AddActor(kChestC, 11U, kEnBox, 0x5844U);
  const std::vector<LiveFlagSet> four{{LiveFlagField::Chest, 4U}};
  const auto failed = RefreshLiveActors(memory, kPlay, four, [](const SpawnRequest &) { return 0U; });
  Require(failed.SpawnFailures == 1U && failed.ChestsOpened == 0U && memory.Read32(kChestC + kActorUpdate, &update) &&
              update != 0U,
          "a failed spawn keeps the chest");
}

void TestIdleGate() {
  auto a = NewGame(), b = NewGame();
  ProgressSync sa, sb;
  sa.Detect(a, kView);
  sb.Detect(b, kView);
  a.Save(kItemsOffset + 3U) = 0x03; // the bow
  a.Save(0xB8) = 0x01;              // quiver level 1
  a.Save(0xEB4) = 0x01;             // a gold skulltula
  Require(Relay(sa, a, sb), "the bow, quiver and skulltula are sent");
  Require(sb.Apply(b, kView, false).empty() && sb.Queued() == 3U, "items, upgrades and flags wait for an idle frame");
  sb.Detect(b, kView);
  const auto gives = sb.Apply(b, kView, true);
  Require(gives.size() == 1U && gives[0] == ItemGive{3U, 0x03U}, "the bow is given through Item_Give");
  Require(sb.Queued() == 0U, "the queue drains when idle");
  Require((b.Save(0xB8) & 7U) == 1U, "the quiver level is raised");
  Require(b.Save(0xEB4) == 0x01 && b.Save(kGsTokensOffset) == 1U, "a skulltula flag adds its token");
  b.Save(kItemsOffset + 3U) = 0x03; // the game's Item_Give
  Require(sb.Detect(b, kView).empty(), "the given item and raised level are not sent back");

  // A lower upgrade does not lower; a second give of the same item is skipped.
  sb.QueueRemote(EncodeEvents(std::array{Event{EventType::Upgrade, 0U, 0U, 0U},
                                         Event{EventType::ItemSlot, 0U, 3U, 0x03U}}));
  sb.Detect(b, kView);
  Require(sb.Apply(b, kView, true).empty() && (b.Save(0xB8) & 7U) == 1U, "no lowering, no double give");

  // A give names the player whose events brought it (the activity feed).
  sb.QueueRemote(EncodeEvents(std::array{Event{EventType::ItemSlot, 0U, 6U, 0x06U}}), 3U);
  const auto fromThree = sb.Apply(b, kView, true);
  Require(fromThree.size() == 1U && fromThree[0] == ItemGive{6U, 0x06U, 3U}, "the slingshot, from player 3");

  // The lower screen's gameplay page (2, Single Screen and SariaUI too) is
  // idle; pause pages (12-19), Navi or the ocarina (1) are not.
  Require(LowerScreenPageIdle(2U) && LowerScreenPageIdle(0U), "the gameplay page is idle");
  Require(!LowerScreenPageIdle(1U) && !LowerScreenPageIdle(12U) && !LowerScreenPageIdle(19U),
          "pause pages, Navi and the ocarina are not idle");
}

void TestJoinUnion() {
  auto a = NewGame(), b = NewGame();
  a.Save(0xBC) = 0x41;                      // two medallions... and Minuet
  a.Save(kItemsOffset + 7U) = 0x08;         // Ocarina of Time
  a.Save(0xB8) = 0x40;                      // strength 1
  b.Save(kItemsOffset + 7U) = 0x07;         // Fairy Ocarina
  b.Save(0xBC) = 0x02;
  b.Save(0xEEC + 1U) = 0x10;
  ProgressSync sa, sb;
  sa.Detect(a, kView);
  // B is still on the title screen: the snapshot waits for its gameplay.
  Require(sb.QueueRemote(*sa.Snapshot(), 2U), "a snapshot decodes");
  Require(sb.Queued() == 0U, "a snapshot before gameplay waits");
  sb.Detect(b, kView);
  Require(sb.SnapshotDue(), "B owes its own snapshot");
  Require(sa.QueueRemote(*sb.Snapshot()), "B's snapshot decodes");
  const auto givesB = sb.Apply(b, kView, true);
  const auto givesA = sa.Apply(a, kView, true);
  Require(givesB.size() == 1U && givesB[0] == ItemGive{7U, 0x08U, 2U}, "B gets the Ocarina of Time, from player 2");
  Require(givesA.empty(), "A keeps its better ocarina");
  Require(a.Save(0xBC) == 0x43 && b.Save(0xBC) == 0x43, "both have the union of quest items");
  Require(a.Save(0xEEC + 1U) == 0x10 && ((b.Save(0xB8) >> 6U) & 7U) == 1U, "flags and upgrades merge both ways");
}

void TestDecode() {
  ProgressSync sync;
  Require(!sync.QueueRemote(std::array<std::uint8_t, 3>{'L', 'P', 1}), "short");
  Require(!sync.QueueRemote(std::array<std::uint8_t, 6>{'L', 'P', 2, 0, 0, 0}), "wrong version");
  Require(!sync.QueueRemote(std::array<std::uint8_t, 11>{'L', 'P', 1, 0, 1, 0, 99, 0, 0, 0, 0}), "unknown type");
  Require(!sync.QueueRemote(std::array<std::uint8_t, 10>{'L', 'P', 1, 0, 1, 0, 1, 0, 0, 0}), "truncated event");
  Require(sync.Queued() == 0U, "nothing queued from bad messages");
  const auto message = EncodeEvents(std::array{Event{EventType::BitSet, 0x1234U, 5U, 0U}});
  Require(sync.QueueRemote(message) && sync.Queued() == 1U, "round trip");
}

void TestReset() {
  auto a = NewGame();
  ProgressSync sync;
  sync.Detect(a, kView);
  sync.QueueRemote(EncodeEvents(std::array{Event{EventType::BitSet, 0xBCU, 0U, 0U}}));
  sync.Reset();
  Require(sync.Queued() == 0U && !sync.Snapshot(), "a reset forgets the baseline and queue");
  a.Save(0xBC) = 0x01;
  Require(sync.Detect(a, kView).empty(), "after a reset (savestate) the loaded state is the baseline, not a change");
  // Leaving gameplay drops the baseline too.
  Require(sync.Detect(a, SceneView{}).empty() && !sync.Snapshot(), "out of gameplay: no baseline");
}

// A boss's reward is given in the frame that starts the warp out, which the
// multiplayer step skips: the next look is already in the new scene.
void TestRewardAtSceneChange() {
  constexpr SceneView kBossRoom{true, kPlay, 0x11U}, kForest{true, kPlay, 0x55U};
  auto a = NewGame(), b = NewGame();
  ProgressSync sa, sb;
  sa.Detect(a, kBossRoom);
  sb.Detect(b, kBossRoom);
  a.Save(0xBE) |= 0x04; // Kokiri's Emerald
  a.Bytes[kPlay + kLiveSceneFlagOffsets[1]] = 0x08; // the forest's own flags, just loaded
  const auto message = sa.Detect(a, kForest);
  Require(!message.empty() && sb.QueueRemote(message), "the reward goes out with the scene change");
  Require(sb.Queued() == 1U, "the new scene's loaded flags do not");
  sb.Apply(b, kBossRoom, true);
  Require((b.Save(0xBE) & 0x04U) != 0U, "the other player gets the stone");
  Require(sa.Detect(a, kForest).empty(), "once");
  a.Save(0xBE) = 0U;
  Require(sa.Detect(a, kBossRoom).empty(), "a scene change sends no losses");
}

// Two linked players in the same scene, as the session runs them each frame.
struct Pair {
  SceneView View{true, kPlay, 5U}; // the Water Temple
  FakeMemory A = NewGame(), B = NewGame();
  ProgressSync SyncA, SyncB;
  bool MagicA = false, MagicB = false;
  Pair() {
    for (FakeMemory *memory : {&A, &B}) {
      memory->Save(kHealthCapacityOffset) = 0x30; // three hearts
      for (std::uint32_t dungeon = 0; dungeon < kSmallKeyDungeons; ++dungeon)
        memory->Save(kSmallKeysOffset + dungeon) = 0xFFU;
    }
  }
  static void Give(FakeMemory &memory, const std::vector<ItemGive> &gives) { // Item_Give
    for (const ItemGive &give : gives) memory.Save(kItemsOffset + give.Slot) = give.Item;
  }
  void Frame(bool idle = true) {
    const auto fromA = SyncA.Detect(A, View), fromB = SyncB.Detect(B, View);
    if (!fromA.empty()) Require(SyncB.QueueRemote(fromA, 0U), "B decodes A's events");
    if (!fromB.empty()) Require(SyncA.QueueRemote(fromB, 1U), "A decodes B's events");
    Give(A, SyncA.Apply(A, View, idle));
    Give(B, SyncB.Apply(B, View, idle));
    MagicA |= SyncA.TakeMagicFill();
    MagicB |= SyncB.TakeMagicFill();
  }
  void Join() {
    SyncA.Detect(A, View);
    SyncB.Detect(B, View);
    Require(SyncB.QueueRemote(*SyncA.Snapshot(), 0U) && SyncA.QueueRemote(*SyncB.Snapshot(), 1U), "snapshots");
    Give(A, SyncA.Apply(A, View, true));
    Give(B, SyncB.Apply(B, View, true));
  }
  // Nothing bounces back and forth once both hold it.
  void Settled() {
    Require(SyncA.Detect(A, View).empty() && SyncB.Detect(B, View).empty() && SyncA.Queued() == 0U &&
                SyncB.Queued() == 0U,
            "no echo");
  }
};

void TestHeartsAddUp() {
  Pair game;
  game.Frame();
  game.A.Save(kHeartPiecesOffset) = 0x10;
  game.B.Save(kHeartPiecesOffset) = 0x10; // another piece, in the same frame
  game.Frame(false);
  Require(game.B.Save(kHeartPiecesOffset) == 0x10, "a piece waits for an idle frame");
  game.Frame();
  Require(game.A.Save(kHeartPiecesOffset) == 0x20 && game.B.Save(kHeartPiecesOffset) == 0x20, "both pieces count for both");
  game.A.Save(0x44) = game.B.Save(0x44) = 0x08;
  game.A.Save(kHeartPiecesOffset) = 0x30;
  game.Frame();
  game.A.Save(kHeartPiecesOffset) = 0x40; // the fourth, before its message closes
  game.Frame();
  Require(game.B.Save(kHeartPiecesOffset) == 0x00 && game.B.Save(kHealthCapacityOffset) == 0x40, "a whole heart for B");
  game.A.Save(kHeartPiecesOffset) = 0x00;
  game.A.Save(kHealthCapacityOffset) = 0x40;
  game.Frame();
  Require(game.B.Save(kHealthCapacityOffset) == 0x40, "the game's own conversion is no second heart");
  game.A.Save(kHealthCapacityOffset) = 0x50; // a container
  game.Frame();
  Require(game.B.Save(kHealthCapacityOffset) == 0x50 && game.B.Save(0x44) == 0x08, "B's container, its health its own");
  game.Settled();
  game.A.Save(kHealthCapacityOffset) = 0x40;
  game.A.Save(kHealthCapacityOffset + 1U) = 0x01; // twenty hearts
  game.Frame();
  game.A.Save(kHeartPiecesOffset) = 0x10;
  game.Frame();
  Require(game.B.Save(kHealthCapacityOffset + 1U) == 0x01 && game.B.Save(kHealthCapacityOffset) == 0x40 &&
              game.B.Save(kHeartPiecesOffset) == 0x00,
          "never more than twenty");
}

void TestSmallKeys() {
  constexpr std::uint32_t kWater = kSmallKeysOffset + 5U;
  const std::uint32_t door = kPlay + kLiveSceneFlagOffsets[1];
  Pair game;
  game.Frame();
  game.A.Save(kWater) = 1;
  game.B.Save(kWater) = 1; // another chest, in the same frame
  game.Frame(false);
  Require(game.A.Save(kWater) == 2 && game.B.Save(kWater) == 2, "both keys are both players', at once");
  // A opens a door: its flag and its key go for both.
  game.A.Save(kWater) = 1;
  game.A.Bytes[door] = 0x01;
  game.Frame(false);
  Require(game.B.Save(kWater) == 1 && game.B.Bytes[door] == 0x01, "the door is open and the key spent for B too");
  // Both at the same door in the same frame: one key.
  game.A.Save(kWater) = game.B.Save(kWater) = 3;
  game.SyncA.Reset();
  game.SyncB.Reset();
  game.Frame();
  game.A.Save(kWater) = game.B.Save(kWater) = 2;
  game.A.Bytes[door] = game.B.Bytes[door] = 0x03;
  game.Frame();
  Require(game.A.Save(kWater) == 2 && game.B.Save(kWater) == 2, "one door takes one key");
  // Two doors in the same frame: two.
  game.A.Save(kWater) = game.B.Save(kWater) = 1;
  game.A.Bytes[door] = 0x07;
  game.B.Bytes[door] = 0x0B;
  game.Frame();
  Require(game.A.Save(kWater) == 0 && game.B.Save(kWater) == 0 && game.A.Bytes[door] == 0x0F, "two doors take two");
  game.Settled();
  game.A.Save(kSmallKeysOffset + 16U) = 1;
  game.Frame();
  Require(game.B.Save(kSmallKeysOffset + 16U) == 0xFF, "the Treasure Chest Shop's stay the player's");
}

void TestSmallKeysOnJoin() {
  constexpr std::uint32_t kWater = kSmallKeysOffset + 5U;
  const std::uint32_t chest = kPlay + kLiveSceneFlagOffsets[0], door = kPlay + kLiveSceneFlagOffsets[1];
  // B plays on A's last save: A has opened a door since.
  Pair game;
  game.A.Bytes[chest] = game.B.Bytes[chest] = 0x01;
  game.A.Bytes[door] = 0x01;
  game.A.Save(kWater) = 0;
  game.B.Save(kWater) = 1;
  game.Join();
  Require(game.A.Save(kWater) == 0 && game.B.Save(kWater) == 0, "the spent key does not come back");
  // Two files of their own: neither is an earlier state of the other.
  Pair other;
  other.A.Bytes[chest] = 0x01;
  other.B.Bytes[door] = 0x02;
  other.A.Save(kWater) = 1;
  other.Join();
  Require(other.A.Save(kWater) == 1 && other.B.Save(kWater) == 1, "never fewer keys than either had");
}

void TestBottlesAndRutosLetter() {
  constexpr std::uint32_t kBottles = kItemsOffset + kFirstBottleSlot;
  Pair game;
  game.Frame();
  game.A.Save(kBottles) = kEmptyBottle;
  game.B.Save(kBottles) = kRutosLetter; // found in the same frame
  game.Frame();
  Require(game.A.Save(kBottles + 1U) == kRutosLetter && game.B.Save(kBottles + 1U) == kEmptyBottle, "two bottles each");
  game.A.Save(kBottles) = 0x1C; // a fish
  game.Frame();
  Require(game.B.Save(kBottles + 1U) == kEmptyBottle, "what is in it is the player's own");
  // B shows the letter; King Zora moves.
  game.A.Save(kButtonItemsOffset + 1U) = kRutosLetter;
  game.B.Save(kBottles) = kEmptyBottle;
  game.B.Save(kKingZoraMovedOffset) = 1U << kKingZoraMovedBit;
  game.Frame();
  Require(game.A.Save(kBottles + 1U) == kEmptyBottle && game.A.Save(kButtonItemsOffset + 1U) == kEmptyBottle,
          "A's letter is an empty bottle too, in its slot and on its button");
  game.Settled();
  // A third player joins with the letter still to come from an old save.
  Pair late;
  late.A.Save(kBottles) = kRutosLetter;
  late.B.Save(kKingZoraMovedOffset) = 1U << kKingZoraMovedBit;
  late.Join();
  Require(late.A.Save(kBottles) == kEmptyBottle && late.B.Save(kBottles) == kEmptyBottle, "no letter without a king to read it");
  late.Settled();
}

void TestTradesAndMagic() {
  Pair game;
  game.Frame();
  const std::uint32_t adult = kItemsOffset + kAdultTradeSlot, child = kItemsOffset + kChildTradeSlot;
  game.A.Save(adult) = 0x30; // the Odd Mushroom
  game.B.Save(child) = 0x21; // the Weird Egg
  game.Frame();
  Require(game.B.Save(adult) == 0x30 && game.A.Save(child) == 0x21, "trade items go to both");
  game.B.Save(adult) = 0x31;
  game.A.Save(child) = 0x23;
  game.Frame();
  Require(game.A.Save(adult) == 0x31 && game.B.Save(child) == 0x23, "and move on for both");
  game.A.Save(adult) = 0x2F; // spoiled
  game.A.Save(child) = 0x24; // the Keaton Mask, lent
  game.Frame();
  Require(game.B.Save(adult) == 0x31 && game.B.Save(child) == 0x23, "neither a loss nor a mask");
  Pair masks;
  masks.A.Save(child) = 0x2C; // sold out
  masks.Join();
  Require(masks.B.Save(child) == 0x23, "a mask's owner had the letter: B gets that");

  game.A.Save(kMagicAcquiredOffset) = 1U;
  game.Frame();
  Require(game.B.Save(kMagicAcquiredOffset) == 1U && game.B.Save(kDoubleMagicOffset) == 0U && game.MagicB && !game.MagicA,
          "magic for B, its meter filled once");
  game.MagicB = false;
  game.B.Save(kMagicLevelOffset) = 1U;
  game.A.Save(kDoubleMagicOffset) = 1U;
  game.Frame();
  Require(game.B.Save(kDoubleMagicOffset) == 1U && game.B.Save(kMagicLevelOffset) == 0U && game.MagicB, "the longer meter");
  game.Settled();
}

// A player still at the title: what the others gain meanwhile counts once.
void TestGainsAroundASnapshot() {
  Pair game;
  game.SyncA.Detect(game.A, game.View);
  game.A.Save(kHeartPiecesOffset) = 0x10;
  Require(game.SyncB.QueueRemote(game.SyncA.Detect(game.A, game.View), 0U), "before the snapshot");
  Require(game.SyncB.QueueRemote(*game.SyncA.Snapshot(), 0U), "the snapshot");
  game.A.Save(kHeartPiecesOffset) = 0x20;
  Require(game.SyncB.QueueRemote(game.SyncA.Detect(game.A, game.View), 0U), "after it");
  game.SyncB.Detect(game.B, game.View);
  game.SyncB.Apply(game.B, game.View, true);
  Require(game.B.Save(kHeartPiecesOffset) == 0x20, "two pieces, not three");
}

} // namespace

int main() {
  TestDetect();
  TestLiveSceneFlags();
  TestLiveSets();
  TestActorRefresh();
  TestMidoGateConsumer();
  TestMidoGateInteractionAndVariants();
  TestMidoGateSnapshotsAndReset();
  TestMidoGateReplacementFailure();
  TestIdleGate();
  TestJoinUnion();
  TestDecode();
  TestReset();
  TestRewardAtSceneChange();
  TestHeartsAddUp();
  TestSmallKeys();
  TestSmallKeysOnJoin();
  TestBottlesAndRutosLetter();
  TestTradesAndMagic();
  TestGainsAroundASnapshot();
  std::puts("oot3d_lan_progress_tests: ok");
  return 0;
}
