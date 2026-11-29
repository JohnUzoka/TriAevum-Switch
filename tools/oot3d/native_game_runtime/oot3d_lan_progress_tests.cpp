// LAN shared progress (oot3d_lan_progress.h): what is sent for each kind of
// save change, what never is, the live flags of the current scene, the idle
// gate, item gives, upgrades, the union on join and no echo of applied changes;
// the chests and floor items another player took, refreshed in this player's
// room (oot3d_lan_actors.h).
#include "oot3d_lan_actors.h"
#include "oot3d_lan_progress.h"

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
  bool Read8(std::uint32_t address, std::uint8_t *value) {
    const auto it = Bytes.find(address);
    if (it == Bytes.end()) return false;
    *value = it->second;
    return true;
  }
  bool Write8(std::uint32_t address, std::uint8_t value) {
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

  // Never shared: health, rupees, ammo, keys, equips, heart pieces.
  a.Save(0x44) = 0x30;
  a.Save(0x48) = 99;
  a.Save(0xA6) = 20;
  a.Save(0xD4) = 2;
  a.Save(0x80) = 0x3B;
  a.Save(0xBF) = 0x10;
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

  // Items gained and upgraded in place; bottles and trade items are not.
  a.Save(kItemsOffset + 9U) = 0x0A;
  a.Save(kItemsOffset + 18U) = 0x14;
  Require(Relay(sync, a, peer), "the Hookshot is sent");
  a.Save(kItemsOffset + 9U) = 0x0B;
  Require(Relay(sync, a, peer), "the Longshot is sent");
  Require(peer.Queued() == 5U, "medallion, flag set and clear, hookshot, longshot and nothing for the bottle");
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
  Require(!sync.QueueRemote(std::array<std::uint8_t, 11>{'L', 'P', 1, 0, 1, 0, 9, 0, 0, 0, 0}), "unknown type");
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

} // namespace

int main() {
  TestDetect();
  TestLiveSceneFlags();
  TestLiveSets();
  TestActorRefresh();
  TestIdleGate();
  TestJoinUnion();
  TestDecode();
  TestReset();
  std::puts("oot3d_lan_progress_tests: ok");
  return 0;
}
