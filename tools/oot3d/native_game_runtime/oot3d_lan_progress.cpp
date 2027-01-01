#include "oot3d_lan_progress.h"

#include <cstring>

namespace Oot3dNativeGame::LanProgress {
namespace {

constexpr std::uint8_t kMagic0 = 'L';
constexpr std::uint8_t kMagic1 = 'P';
constexpr std::uint8_t kVersion = 1U;
constexpr std::uint8_t kKindEvents = 0U;
constexpr std::uint8_t kKindSnapshot = 1U;
constexpr std::size_t kHeader = 4U;
constexpr std::size_t kEventBytes = 5U;

constexpr std::uint16_t kEquipmentOffset = 0xB6U;
constexpr std::uint16_t kQuestOffset = 0xBCU;
constexpr std::uint16_t kDungeonItemsOffset = 0xC0U;
constexpr std::uint16_t kDungeonItemsSize = 20U;
constexpr std::uint16_t kEventChkInfOffset = 0xEECU;
constexpr std::uint16_t kItemGetInfOffset = 0xF08U;
constexpr std::uint16_t kInfTableOffset = 0xF10U;
constexpr std::uint16_t kInfTableEnd = 0xF4CU;
constexpr std::uint16_t kWorldMapOffset = 0xF50U;
constexpr std::uint16_t kTreasureChestShopScene = 16U;

constexpr std::uint8_t kFairyOcarina = 0x07U, kOcarinaOfTime = 0x08U;
constexpr std::uint8_t kHookshot = 0x0AU, kLongshot = 0x0BU;
constexpr std::uint8_t kOcarinaSlot = 7U, kHookshotSlot = 9U;
constexpr std::uint8_t kFirstAdultTrade = 0x2DU, kLastAdultTrade = 0x37U; // Pocket Egg .. Claim Check
constexpr std::uint8_t kFirstChildTrade = 0x21U, kZeldasLetter = 0x23U, kSoldOut = 0x2CU;

} // namespace

ByteClass ClassifySaveByte(std::uint16_t offset) noexcept {
  if (offset == kEquipmentOffset) return {ByteRule::Grow, 0xF7U}; // not bit 3, the broken Giant's Knife
  if (offset == kEquipmentOffset + 1U) return {ByteRule::Grow, 0xFFU};
  if (offset >= kQuestOffset && offset < kQuestOffset + 3U) return {ByteRule::Grow, 0xFFU}; // bits 0-23
  if (offset >= kDungeonItemsOffset && offset < kDungeonItemsOffset + kDungeonItemsSize) return {ByteRule::Grow, 0xFFU};
  const std::uint32_t sceneEnd = kSceneFlagsOffset + static_cast<std::uint32_t>(kSceneFlagsStride) * kSceneCount;
  if (offset >= kSceneFlagsOffset && offset < sceneEnd) {
    const std::uint32_t scene = (offset - kSceneFlagsOffset) / kSceneFlagsStride;
    const std::uint32_t field = (offset - kSceneFlagsOffset) % kSceneFlagsStride;
    if (field >= 16U) return {ByteRule::Grow, 0xFFU}; // unk, rooms, floors
    if (scene == kTreasureChestShopScene && field < 4U) return {};
    return {ByteRule::Toggle, 0xFFU};
  }
  if (offset >= kGsFlagsOffset && offset < kGsFlagsOffset + kGsFlagsSize) return {ByteRule::Grow, 0xFFU};
  if (offset >= kEventChkInfOffset && offset < kItemGetInfOffset) {
    if (offset == kEventChkInfOffset + 13U) return {ByteRule::Toggle, 0xFDU}; // [6] bit 9, Lake Hylia's water
    if (offset == kEventChkInfOffset + 24U) return {ByteRule::Toggle, 0x7FU}; // [12] bit 7, the tower collapse
    return {ByteRule::Toggle, 0xFFU};
  }
  if (offset >= kItemGetInfOffset && offset < kInfTableOffset) return {ByteRule::Toggle, 0xFFU};
  if (offset >= kInfTableOffset && offset < kInfTableEnd) {
    if (offset == kInfTableOffset + 58U) return {ByteRule::Toggle, 0xFEU}; // [29] bit 0, swordless
    return {ByteRule::Toggle, 0xFFU};
  }
  if (offset >= kWorldMapOffset && offset < kWorldMapOffset + 4U) return {ByteRule::Grow, 0xFFU};
  return {};
}

std::uint8_t UpgradeLevel(std::uint32_t upgrades, std::size_t field) noexcept {
  const auto [shift, width] = kUpgradeFields[field];
  return static_cast<std::uint8_t>((upgrades >> shift) & ((1U << width) - 1U));
}

std::uint8_t SharedItem(std::uint8_t slot, std::uint8_t item) noexcept {
  return slot == kChildTradeSlot && item > kZeldasLetter && item <= kSoldOut ? kZeldasLetter : item;
}

bool ItemBetter(std::uint8_t slot, std::uint8_t local, std::uint8_t remote) noexcept {
  remote = SharedItem(slot, remote);
  if (!SharedItemSlot(slot) || remote == 0xFFU || remote == local) return false;
  if (slot == kAdultTradeSlot)
    return remote >= kFirstAdultTrade && remote <= kLastAdultTrade && (local == 0xFFU || remote > local);
  if (slot == kChildTradeSlot)
    return remote >= kFirstChildTrade && remote <= kZeldasLetter && (local == 0xFFU || remote > local);
  if (local == 0xFFU) return true;
  if (slot == kOcarinaSlot) return local == kFairyOcarina && remote == kOcarinaOfTime;
  if (slot == kHookshotSlot) return local == kHookshot && remote == kLongshot;
  return false;
}

std::vector<std::uint8_t> EncodeEvents(std::span<const Event> events) {
  std::vector<std::uint8_t> out{kMagic0, kMagic1, kVersion, kKindEvents,
                                static_cast<std::uint8_t>(events.size()), static_cast<std::uint8_t>(events.size() >> 8U)};
  out.reserve(out.size() + events.size() * kEventBytes);
  for (const Event &event : events) {
    out.push_back(static_cast<std::uint8_t>(event.Type));
    out.push_back(static_cast<std::uint8_t>(event.Offset));
    out.push_back(static_cast<std::uint8_t>(event.Offset >> 8U));
    out.push_back(event.A);
    out.push_back(event.B);
  }
  return out;
}

std::vector<std::uint8_t> EncodeSnapshot(const Save &save) {
  std::vector<std::uint8_t> out{kMagic0, kMagic1, kVersion, kKindSnapshot};
  out.insert(out.end(), save.begin(), save.end());
  return out;
}

namespace {

std::uint32_t HeartQuarters(const Save &save) noexcept {
  return (save[kHealthCapacityOffset] | (save[kHealthCapacityOffset + 1U] << 8U)) / 4U + (save[kHeartPiecesOffset] >> 4U);
}

int SmallKeys(const Save &save, std::uint8_t dungeon) noexcept {
  const auto keys = static_cast<std::int8_t>(save[kSmallKeysOffset + dungeon]);
  return keys > 0 ? keys : 0;
}

std::uint8_t MagicLevel(const Save &save) noexcept {
  return save[kMagicAcquiredOffset] == 0U ? 0U : save[kDoubleMagicOffset] == 0U ? 1U : 2U;
}

// The item another player gets for a new bottle: its content is the finder's,
// but for the two that come with one (Item_Give gives those a slot of their own).
std::uint8_t SharedBottle(std::uint8_t item) noexcept {
  return item == kMilkBottle || item == kRutosLetter ? item : kEmptyBottle;
}

// What `after` counts more than `before` of the same save, as gains. `scene`:
// where the player was, for the door a small key opened.
void CountedGains(const Save &before, const Save &after, std::uint16_t scene, std::vector<Event> &events) {
  if (const std::uint32_t had = HeartQuarters(before), has = HeartQuarters(after); has > had)
    events.push_back({EventType::HeartGain, static_cast<std::uint16_t>(has - had)});
  for (std::uint8_t dungeon = 0; dungeon < kSmallKeyDungeons; ++dungeon) {
    if (!SmallKeyDungeon(dungeon)) continue;
    const int change = SmallKeys(after, dungeon) - SmallKeys(before, dungeon);
    if (change > 0) events.push_back({EventType::KeyGain, 0U, dungeon, static_cast<std::uint8_t>(change)});
    if (change >= 0) continue;
    Event spent{EventType::KeySpend, 0U, dungeon};
    if (scene < kSceneCount) {
      const auto switches = static_cast<std::uint16_t>(kSceneFlagsOffset + kSceneFlagsStride * scene + 4U);
      for (std::uint16_t offset = switches; offset < switches + 4U; ++offset)
        for (std::uint8_t bit = 0; bit < 8U; ++bit)
          if (((after[offset] & ~before[offset]) >> bit) & 1) {
            spent.Offset = offset;
            spent.B = bit;
          }
    }
    for (int key = change; key < 0; ++key) events.push_back(spent);
  }
  for (std::uint16_t slot = kItemsOffset + kFirstBottleSlot; slot < kItemsOffset + kFirstBottleSlot + kBottleSlots; ++slot)
    if (before[slot] == 0xFFU && after[slot] != 0xFFU)
      events.push_back({EventType::BottleGain, 0U, 0U, SharedBottle(after[slot])});
  if (const std::uint8_t level = MagicLevel(after); level > MagicLevel(before))
    events.push_back({EventType::Magic, 0U, 0U, level});
}

// A joining player's counts against ours: the higher one. Small keys are
// spent, so a count says little without its doors: a save whose flags of the
// dungeon are all in the other's is an earlier state of it and follows it
// (player 2's copy of player 1's last save); else the higher one, so that no
// door is left without its key.
void SnapshotCounts(const Save &local, const Save &remote, std::vector<Event> &events) {
  if (const std::uint32_t quarters = HeartQuarters(remote); quarters > HeartQuarters(local))
    events.push_back({EventType::HeartLevel, static_cast<std::uint16_t>(quarters)});
  for (std::uint8_t dungeon = 0; dungeon < kSmallKeyDungeons; ++dungeon) {
    if (!SmallKeyDungeon(dungeon)) continue;
    bool remoteHasMore = false, localHasMore = false;
    const std::size_t flags = kSceneFlagsOffset + std::size_t{kSceneFlagsStride} * dungeon;
    for (std::size_t offset = flags; offset < flags + 16U; ++offset) {
      remoteHasMore |= (remote[offset] & ~local[offset]) != 0;
      localHasMore |= (local[offset] & ~remote[offset]) != 0;
    }
    if (localHasMore && !remoteHasMore) continue;
    const bool exactly = remoteHasMore && !localHasMore;
    const int theirs = SmallKeys(remote, dungeon), ours = SmallKeys(local, dungeon);
    if (theirs > ours || (exactly && theirs != ours))
      events.push_back({EventType::KeyLevel, exactly ? std::uint16_t{1U} : std::uint16_t{0U}, dungeon,
                        static_cast<std::uint8_t>(theirs)});
  }
  std::uint8_t ours = 0U, theirs = 0U;
  for (std::uint8_t slot = 0; slot < kBottleSlots; ++slot)
    ours += local[kItemsOffset + kFirstBottleSlot + slot] != 0xFFU ? 1U : 0U;
  for (std::uint8_t slot = 0; slot < kBottleSlots; ++slot) {
    const std::uint8_t item = remote[kItemsOffset + kFirstBottleSlot + slot];
    if (item != 0xFFU && ++theirs > ours) events.push_back({EventType::BottleLevel, 0U, theirs, SharedBottle(item)});
  }
  if (const std::uint8_t level = MagicLevel(remote); level > MagicLevel(local))
    events.push_back({EventType::Magic, 0U, 0U, level});
}

// What `remote` has that `local` lacks, as events (a union: no clears).
void UnionEvents(const Save &local, const Save &remote, std::vector<Event> &events) {
  for (std::uint16_t offset = 0; offset < kSaveSize; ++offset) {
    const ByteClass cls = ClassifySaveByte(offset);
    if (cls.Rule == ByteRule::Ignore) continue;
    const std::uint8_t gained = static_cast<std::uint8_t>(remote[offset] & ~local[offset] & cls.Mask);
    for (std::uint8_t bit = 0; bit < 8U; ++bit)
      if ((gained >> bit) & 1U) events.push_back({EventType::BitSet, offset, bit, 1U}); // snapshot provenance
  }
  for (std::uint8_t slot = 0; slot <= kChildTradeSlot; ++slot)
    if (ItemBetter(slot, local[kItemsOffset + slot], remote[kItemsOffset + slot]))
      events.push_back({EventType::ItemSlot, 0U, slot, SharedItem(slot, remote[kItemsOffset + slot])});
  std::uint32_t localUpgrades = 0U, remoteUpgrades = 0U;
  std::memcpy(&localUpgrades, local.data() + kUpgradesOffset, sizeof(localUpgrades));
  std::memcpy(&remoteUpgrades, remote.data() + kUpgradesOffset, sizeof(remoteUpgrades));
  for (std::uint8_t field = 0; field < kUpgradeFields.size(); ++field) {
    const std::uint8_t level = UpgradeLevel(remoteUpgrades, field);
    if (level > UpgradeLevel(localUpgrades, field)) events.push_back({EventType::Upgrade, 0U, field, level});
  }
}

} // namespace

bool ProgressSync::QueueRemote(std::span<const std::uint8_t> message, std::uint8_t from) {
  const auto queue = [&](std::vector<Event> &events) {
    for (Event &event : events) event.From = from;
    mQueue.insert(mQueue.end(), events.begin(), events.end());
  };
  if (message.size() < kHeader || message[0] != kMagic0 || message[1] != kMagic1 || message[2] != kVersion) return false;
  if (message[3] == kKindSnapshot) {
    if (message.size() != kHeader + kSaveSize) return false;
    Save remote{};
    std::memcpy(remote.data(), message.data() + kHeader, kSaveSize);
    if (!mHasBaseline) {
      // What this player gained before it is counted in it.
      std::erase_if(mQueue, [&](const Event &event) {
        return event.From == from && (event.Type == EventType::HeartGain || event.Type == EventType::KeyGain ||
                                      event.Type == EventType::KeySpend || event.Type == EventType::BottleGain);
      });
      mPendingSnapshots.emplace_back(remote, from);
      return true;
    }
    std::vector<Event> events;
    UnionEvents(mBaseline, remote, events);
    SnapshotCounts(mBaseline, remote, events);
    queue(events);
    return true;
  }
  if (message[3] != kKindEvents || message.size() < kHeader + 2U) return false;
  const std::size_t count = message[4] | (static_cast<std::size_t>(message[5]) << 8U);
  if (message.size() != kHeader + 2U + count * kEventBytes) return false;
  for (std::size_t index = 0; index < count; ++index) {
    const std::uint8_t *at = message.data() + kHeader + 2U + index * kEventBytes;
    if (at[0] < static_cast<std::uint8_t>(EventType::BitSet) || at[0] > static_cast<std::uint8_t>(EventType::Magic))
      return false;
  }
  std::vector<Event> events;
  for (std::size_t index = 0; index < count; ++index) {
    const std::uint8_t *at = message.data() + kHeader + 2U + index * kEventBytes;
    events.push_back({static_cast<EventType>(at[0]), static_cast<std::uint16_t>(at[1] | (at[2] << 8U)), at[3], at[4]});
  }
  // A door both players opened at once: each paid for it, once is enough.
  // Before its switch flag, in this same message, is written here.
  std::erase_if(events, [&](const Event &event) {
    return event.Type == EventType::KeySpend && mHasBaseline && IsSceneFlag(event.Offset) && event.B < 8U &&
           ((mBaseline[event.Offset] >> event.B) & 1U) != 0U;
  });
  queue(events);
  return true;
}

std::vector<std::uint8_t> ProgressSync::DetectFrom(const Save &current, const SceneView &view) {
  if (!mHasBaseline || !(view == mView)) {
    // A file load, scene change or reset: the save and live copies move as a
    // whole; take them as they are. Gains since the last look still go out on
    // a scene change: a boss's medallion or stone is given in the frame that
    // starts the warp, which the caller skips. The new scene's own flags are
    // left out (their live copies were just loaded).
    std::vector<Event> gained;
    if (mHasBaseline) {
      UnionEvents(mBaseline, current, gained);
      const std::uint32_t flags = kSceneFlagsOffset + static_cast<std::uint32_t>(kSceneFlagsStride) * view.Scene;
      std::erase_if(gained, [&](const Event &event) {
        return view.Scene < kSceneCount && event.Offset >= flags && event.Offset < flags + kSceneFlagsStride;
      });
      CountedGains(mBaseline, current, mView.Scene, gained);
    }
    const bool firstOfGameplay = !mHasBaseline;
    if (!(view == mView)) {
      mMidoGateRefreshPending = false;
      mMidoGateCompletionApplied.reset();
    }
    mBaseline = current;
    mView = view;
    mHasBaseline = true;
    if (firstOfGameplay) mSnapshotDue = true;
    std::vector<Event> merged;
    for (const auto &[remote, from] : mPendingSnapshots) {
      const std::size_t first = merged.size();
      UnionEvents(mBaseline, remote, merged);
      SnapshotCounts(mBaseline, remote, merged);
      for (std::size_t index = first; index < merged.size(); ++index) merged[index].From = from;
    }
    mPendingSnapshots.clear();
    mLiveSets.clear();
    // Before what their senders gained since.
    mQueue.insert(mQueue.begin(), merged.begin(), merged.end());
    return gained.empty() ? std::vector<std::uint8_t>{} : EncodeEvents(gained);
  }
  std::vector<Event> events;
  for (std::uint16_t offset = 0; offset < kSaveSize; ++offset) {
    const std::uint8_t before = mBaseline[offset], after = current[offset];
    if (before == after) continue;
    const ByteClass cls = ClassifySaveByte(offset);
    if (cls.Rule == ByteRule::Ignore) continue;
    const std::uint8_t set = static_cast<std::uint8_t>(after & ~before & cls.Mask);
    const std::uint8_t cleared =
        cls.Rule == ByteRule::Toggle ? static_cast<std::uint8_t>(before & ~after & cls.Mask) : std::uint8_t{0U};
    for (std::uint8_t bit = 0; bit < 8U; ++bit) {
      if ((set >> bit) & 1U) events.push_back({EventType::BitSet, offset, bit, 0U});
      if ((cleared >> bit) & 1U) events.push_back({EventType::BitClear, offset, bit, 0U});
    }
  }
  for (std::uint8_t slot = 0; slot <= kChildTradeSlot; ++slot)
    if (ItemBetter(slot, mBaseline[kItemsOffset + slot], current[kItemsOffset + slot]))
      events.push_back({EventType::ItemSlot, 0U, slot, SharedItem(slot, current[kItemsOffset + slot])});
  std::uint32_t before = 0U, after = 0U;
  std::memcpy(&before, mBaseline.data() + kUpgradesOffset, sizeof(before));
  std::memcpy(&after, current.data() + kUpgradesOffset, sizeof(after));
  for (std::uint8_t field = 0; field < kUpgradeFields.size(); ++field) {
    const std::uint8_t level = UpgradeLevel(after, field);
    if (level > UpgradeLevel(before, field)) events.push_back({EventType::Upgrade, 0U, field, level});
  }
  CountedGains(mBaseline, current, view.Scene, events);
  mBaseline = current;
  if (events.empty()) return {};
  return EncodeEvents(events);
}

std::optional<std::vector<std::uint8_t>> ProgressSync::Snapshot() const {
  if (!mHasBaseline) return std::nullopt;
  return EncodeSnapshot(mBaseline);
}

void ProgressSync::Reset() noexcept {
  mHasBaseline = false;
  mSnapshotDue = false;
  mView = {};
  mQueue.clear();
  mPendingSnapshots.clear();
  mLiveSets.clear();
  mPuzzleSwitchMask = 0U;
  mMidoGateCompletionApplied.reset();
  mMidoGateRefreshPending = false;
  mMagicFillDue = false;
}

bool ProgressSync::IsSceneFlag(std::uint16_t offset) noexcept {
  const std::uint32_t sceneEnd = kSceneFlagsOffset + static_cast<std::uint32_t>(kSceneFlagsStride) * kSceneCount;
  return offset >= kSceneFlagsOffset && offset < sceneEnd;
}

std::optional<std::uint32_t> ProgressSync::LiveAddress(const SceneView &view, std::uint16_t offset) noexcept {
  if (!IsSceneFlag(offset) || view.Scene >= kSceneCount) return std::nullopt;
  const std::uint32_t scene = (offset - kSceneFlagsOffset) / kSceneFlagsStride;
  const std::uint32_t field = (offset - kSceneFlagsOffset) % kSceneFlagsStride;
  if (scene != view.Scene || field >= 16U) return std::nullopt;
  return view.Play + kLiveSceneFlagOffsets[field / 4U] + field % 4U;
}

} // namespace Oot3dNativeGame::LanProgress
