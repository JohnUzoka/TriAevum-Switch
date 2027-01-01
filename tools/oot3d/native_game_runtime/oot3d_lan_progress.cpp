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

bool ItemBetter(std::uint8_t slot, std::uint8_t local, std::uint8_t remote) noexcept {
  if (slot >= kSharedItemSlots || remote == 0xFFU || remote == local) return false;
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

// What `remote` has that `local` lacks, as events (a union: no clears).
void UnionEvents(const Save &local, const Save &remote, std::vector<Event> &events) {
  for (std::uint16_t offset = 0; offset < kSaveSize; ++offset) {
    const ByteClass cls = ClassifySaveByte(offset);
    if (cls.Rule == ByteRule::Ignore) continue;
    const std::uint8_t gained = static_cast<std::uint8_t>(remote[offset] & ~local[offset] & cls.Mask);
    for (std::uint8_t bit = 0; bit < 8U; ++bit)
      if ((gained >> bit) & 1U) events.push_back({EventType::BitSet, offset, bit, 1U}); // snapshot provenance
  }
  for (std::uint8_t slot = 0; slot < kSharedItemSlots; ++slot)
    if (ItemBetter(slot, local[kItemsOffset + slot], remote[kItemsOffset + slot]))
      events.push_back({EventType::ItemSlot, 0U, slot, remote[kItemsOffset + slot]});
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
      mPendingSnapshots.emplace_back(remote, from);
      return true;
    }
    std::vector<Event> events;
    UnionEvents(mBaseline, remote, events);
    queue(events);
    return true;
  }
  if (message[3] != kKindEvents || message.size() < kHeader + 2U) return false;
  const std::size_t count = message[4] | (static_cast<std::size_t>(message[5]) << 8U);
  if (message.size() != kHeader + 2U + count * kEventBytes) return false;
  for (std::size_t index = 0; index < count; ++index) {
    const std::uint8_t *at = message.data() + kHeader + 2U + index * kEventBytes;
    if (at[0] < static_cast<std::uint8_t>(EventType::BitSet) || at[0] > static_cast<std::uint8_t>(EventType::ItemSlot))
      return false;
  }
  std::vector<Event> events;
  for (std::size_t index = 0; index < count; ++index) {
    const std::uint8_t *at = message.data() + kHeader + 2U + index * kEventBytes;
    events.push_back({static_cast<EventType>(at[0]), static_cast<std::uint16_t>(at[1] | (at[2] << 8U)), at[3], at[4]});
  }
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
      for (std::size_t index = first; index < merged.size(); ++index) merged[index].From = from;
    }
    mPendingSnapshots.clear();
    mLiveSets.clear();
    mQueue.insert(mQueue.end(), merged.begin(), merged.end());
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
  for (std::uint8_t slot = 0; slot < kSharedItemSlots; ++slot)
    if (ItemBetter(slot, mBaseline[kItemsOffset + slot], current[kItemsOffset + slot]))
      events.push_back({EventType::ItemSlot, 0U, slot, current[kItemsOffset + slot]});
  std::uint32_t before = 0U, after = 0U;
  std::memcpy(&before, mBaseline.data() + kUpgradesOffset, sizeof(before));
  std::memcpy(&after, current.data() + kUpgradesOffset, sizeof(after));
  for (std::uint8_t field = 0; field < kUpgradeFields.size(); ++field) {
    const std::uint8_t level = UpgradeLevel(after, field);
    if (level > UpgradeLevel(before, field)) events.push_back({EventType::Upgrade, 0U, field, level});
  }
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
