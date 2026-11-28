// LAN shared progress (oot3d_lan_progress.h): what is sent for each kind of
// save change, what never is, the live flags of the current scene, the idle
// gate, item gives, upgrades, the union on join and no echo of applied changes.
#include "oot3d_lan_progress.h"

#include <cstdio>
#include <cstdlib>
#include <map>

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
  Require(sb.QueueRemote(*sa.Snapshot()), "a snapshot decodes");
  Require(sb.Queued() == 0U, "a snapshot before gameplay waits");
  sb.Detect(b, kView);
  Require(sb.SnapshotDue(), "B owes its own snapshot");
  Require(sa.QueueRemote(*sb.Snapshot()), "B's snapshot decodes");
  const auto givesB = sb.Apply(b, kView, true);
  const auto givesA = sa.Apply(a, kView, true);
  Require(givesB.size() == 1U && givesB[0] == ItemGive{7U, 0x08U}, "B gets the Ocarina of Time");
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
  TestIdleGate();
  TestJoinUnion();
  TestDecode();
  TestReset();
  std::puts("oot3d_lan_progress_tests: ok");
  return 0;
}
