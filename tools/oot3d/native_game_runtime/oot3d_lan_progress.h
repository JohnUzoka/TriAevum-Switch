#pragma once

// LAN multiplayer, shared progress (L3+R3 > Multiplayer): what one player's
// save gains, the others get. Pure bookkeeping over the guest SaveContext
// (0x00587958, its 0x14DC persisted bytes, EUR = USA layout) and the live
// scene flags of the current scene (PlayState +0x2228..), so it is tested on
// the host (oot3d_lan_progress_tests). The window calls it once per host
// frame: Detect() sends this frame's changes, QueueRemote() takes the others',
// Apply() writes them while the game is idle and returns the items to give
// through Item_Give (0x00376A78), which also places them in the item menu.
//
// Rules (first slice):
// - grow-only bits (set events only, union on join): equipment (not bit 3,
//   the broken Giant's Knife), quest items bits 0-23 (medallions, songs,
//   stones, Gerudo card, Shard, token), dungeon items (maps, compasses, boss
//   keys), gold skulltula flags (+1 token each), world map, and per scene the
//   unk/rooms/floors words;
// - toggling bits (set and clear events, union on join): per scene chest,
//   switch, clear and collectible flags (not the Treasure Chest Shop's chests,
//   scene 16), eventChkInf (not Lake Hylia's water, [6] bit 9, nor the tower
//   collapse, [12] bit 7), itemGetInf, infTable (not swordless, [29] bit 0);
// - item slots 0-17 gained (0xFF -> item) or upgraded in place (Fairy Ocarina
//   -> Ocarina of Time, Hookshot -> Longshot); boots follow the equipment bits;
// - trade items (slots 22, 23) only forwards: the adult's along its whole
//   sequence, the child's up to Zelda's Letter (the masks are lent by a shop
//   whose flags are shared, so each player borrows their own);
// - upgrades: the higher level of each field (quiver ... nuts), and magic;
// - what is counted is sent as what was gained, so both players' finds add up:
//   heart containers and pieces (in quarters), small keys (and the ones spent:
//   the door is open for everyone), bottles (the content stays per player,
//   but for Ruto's Letter, which becomes an empty bottle once King Zora
//   moved). A join takes the higher count; small keys follow the player
//   whose dungeon is further along (SnapshotCounts).
// Never shared by this ledger: health, the magic left, ammo, equips and
// buttons, age, position, time, double defence, Farore's Wind.
// Currency uses the host-authoritative transaction ledger in oot3d_lan_wallet.h,
// not save snapshots; native queued rupee animation is never a progress event.

#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Oot3dNativeGame::LanProgress {

inline constexpr std::uint32_t kSaveContext = 0x00587958U;
inline constexpr std::uint32_t kSaveSize = 0x14DCU;
inline constexpr std::uint32_t kPlayPointer = 0x005043E0U;
inline constexpr std::uint32_t kPlaySceneOffset = 0x104U;
inline constexpr std::uint32_t kItemGive = 0x00376A78U; // Item_Give(play, item)
// The lower screen's page state (0x0050AF68): 2 on the gameplay page (in
// every interface, Single Screen and SariaUI included), 0 before its first
// page; the pause pages, Navi, the ocarina and the item popups set others.
// Items, upgrades and room refreshes wait for an idle page.
inline constexpr std::uint32_t kLowerScreenPageState = 0x0050AF68U;
inline constexpr bool LowerScreenPageIdle(std::uint32_t state) noexcept { return state == 0U || state == 2U; }

inline constexpr std::uint16_t kItemsOffset = 0x8CU;
inline constexpr std::uint8_t kSharedItemSlots = 18U;
inline constexpr std::uint16_t kUpgradesOffset = 0xB8U;
inline constexpr std::uint16_t kGsTokensOffset = 0xE8U;
inline constexpr std::uint16_t kSceneFlagsOffset = 0xECU;
inline constexpr std::uint16_t kSceneFlagsStride = 0x1CU;
inline constexpr std::uint16_t kSceneCount = 124U;
inline constexpr std::uint16_t kGsFlagsOffset = 0xEB4U;
inline constexpr std::uint16_t kGsFlagsSize = 22U;
// The live copies of the current scene's saved flags (ActorContext +0x19C):
// save field order chest, switch, clear, collectible.
inline constexpr std::array<std::uint32_t, 4> kLiveSceneFlagOffsets{0x2238U, 0x2228U, 0x223CU, 0x2244U};

inline constexpr std::uint16_t kHealthCapacityOffset = 0x42U; // u16, 0x10 a heart
inline constexpr std::uint16_t kHeartPiecesOffset = 0xBFU;    // bits 4-7: 0..3
inline constexpr std::uint16_t kMagicLevelOffset = 0x46U;
inline constexpr std::uint16_t kMagicAcquiredOffset = 0x4EU;
inline constexpr std::uint16_t kDoubleMagicOffset = 0x50U;
inline constexpr std::uint32_t kMagicFill = 0x00353998U; // fills the meter to its capacity, as the fairies do
inline constexpr std::uint16_t kButtonItemsOffset = 0x81U; // the four item buttons
inline constexpr std::uint16_t kMaximumHeartQuarters = 80U;
inline constexpr std::uint16_t kSmallKeysOffset = 0xD4U; // s8 a dungeon, -1: never had one
inline constexpr std::uint8_t kSmallKeyDungeons = 19U;   // by scene; not 16, the Treasure Chest Shop
inline constexpr std::uint8_t kFirstBottleSlot = 18U, kBottleSlots = 4U;
inline constexpr std::uint8_t kAdultTradeSlot = 22U, kChildTradeSlot = 23U;
inline constexpr std::uint8_t kEmptyBottle = 0x14U, kMilkBottle = 0x1AU, kRutosLetter = 0x1BU;
// King Zora took Ruto's Letter and moved (eventChkInf[3] bit 3, 0x003B9018).
inline constexpr std::uint16_t kKingZoraMovedOffset = 0xEF2U;
inline constexpr std::uint8_t kKingZoraMovedBit = 3U;

// Mido's qualifying conversation completes eventChkInf[0] bit 4. This is
// durable global progress, not a live scene switch or equipment selection.
inline constexpr std::uint16_t kMidoGateCompletionOffset = 0xEECU;
inline constexpr std::uint8_t kMidoGateCompletionBit = 4U;
inline constexpr std::uint16_t kKokiriForestScene = 0x55U;

using Save = std::array<std::uint8_t, kSaveSize>;

enum class EventType : std::uint8_t {
  BitSet = 1, BitClear = 2, Upgrade = 3, ItemSlot = 4,
  HeartGain = 5, HeartLevel = 6, KeyGain = 7, KeySpend = 8, KeyLevel = 9, BottleGain = 10, BottleLevel = 11, Magic = 12
};

// The player a remote event or give came from, when the caller named none.
inline constexpr std::uint8_t kNoSender = 0xFFU;

// BitSet/BitClear: save byte Offset, bit A. Upgrade: field A, level B.
// ItemSlot: slot A, item B. HeartGain/HeartLevel: quarters Offset, gained / in
// all. KeyGain: dungeon A, count B. KeySpend: dungeon A, and the switch flag of
// the door it opened (save byte Offset, bit B; Offset 0: none). KeyLevel:
// dungeon A, count B, Offset 1: exactly, 0: at least. BottleGain: item B.
// BottleLevel: item B unless A bottles are owned. Magic: level B (1, 2).
// From: the sender (not encoded).
struct Event {
  EventType Type = EventType::BitSet;
  std::uint16_t Offset = 0U;
  std::uint8_t A = 0U;
  std::uint8_t B = 0U;
  std::uint8_t From = kNoSender;
  bool operator==(const Event &) const = default;
};

// The game's play state this frame, when it is in gameplay.
struct SceneView {
  bool Gameplay = false;
  std::uint32_t Play = 0U;
  std::uint16_t Scene = 0U;
  bool operator==(const SceneView &) const = default;
};

struct ItemGive {
  std::uint8_t Slot = 0U;
  std::uint8_t Item = 0U;
  std::uint8_t From = kNoSender; // the player whose progress gave it
  bool operator==(const ItemGive &) const = default;
};

// Another player's chest, switch or collectible flag set in the scene this
// player is in: the actor showing it (a closed chest, a door locked with that
// switch flag, a heart piece or key on the floor) is still as it was until
// refreshed (oot3d_lan_actors.h).
enum class LiveFlagField : std::uint8_t { Chest, Switch, Collectible };
struct LiveFlagSet {
  LiveFlagField Field = LiveFlagField::Chest;
  std::uint8_t Flag = 0U; // save progress: 0..31; verified native puzzle live bank: 0..63
  bool operator==(const LiveFlagSet &) const = default;
};

enum class ByteRule : std::uint8_t { Ignore, Grow, Toggle };
struct ByteClass {
  ByteRule Rule = ByteRule::Ignore;
  std::uint8_t Mask = 0U;
};
// How the save byte at `offset` is shared (bit regions only; item slots and
// upgrades have their own rules).
ByteClass ClassifySaveByte(std::uint16_t offset) noexcept;

// The upgrade fields (bit position, width) in upgrades (+0xB8).
inline constexpr std::array<std::array<std::uint8_t, 2>, 8> kUpgradeFields{{
    {0, 3}, {3, 3}, {6, 3}, {9, 3}, {12, 2}, {14, 3}, {17, 3}, {20, 3}}};
std::uint8_t UpgradeLevel(std::uint32_t upgrades, std::size_t field) noexcept;

// The item a slot's `item` is shared as (a child's mask: Zelda's Letter, which
// came before it).
std::uint8_t SharedItem(std::uint8_t slot, std::uint8_t item) noexcept;
// Whether a slot holding `local` should take `remote`.
bool ItemBetter(std::uint8_t slot, std::uint8_t local, std::uint8_t remote) noexcept;
inline constexpr bool SharedItemSlot(std::uint8_t slot) noexcept {
  return slot < kSharedItemSlots || slot == kAdultTradeSlot || slot == kChildTradeSlot;
}
inline constexpr bool SmallKeyDungeon(std::uint8_t dungeon) noexcept {
  return dungeon < kSmallKeyDungeons && dungeon != 16U;
}

// Encoded messages: 'L' 'P' version kind, then kind 0: u16 count + 5 bytes
// per event; kind 1: the sender's save view (kSaveSize bytes).
std::vector<std::uint8_t> EncodeEvents(std::span<const Event> events);
std::vector<std::uint8_t> EncodeSnapshot(const Save &save);

class ProgressSync final {
public:
  // This frame's local changes, encoded (empty when none). The first frame
  // of gameplay after a Reset or a file load only takes the baseline;
  // SnapshotDue() then says a snapshot should go out. A scene change takes
  // the baseline too, and returns what was gained since the last look.
  template <typename Memory> std::vector<std::uint8_t> Detect(Memory &memory, const SceneView &view) {
    Save current{};
    if (!view.Gameplay || !ReadView(memory, view, current)) {
      mHasBaseline = false;
      if (!view.Gameplay) {
        mMidoGateRefreshPending = false;
        mMidoGateCompletionApplied.reset();
      }
      return {};
    }
    return DetectFrom(current, view);
  }
  // An events or snapshot message from player `from`; false if malformed.
  bool QueueRemote(std::span<const std::uint8_t> message, std::uint8_t from = kNoSender);
  // Writes what can be applied now (scene flags in any gameplay frame, the
  // rest only while `idle`), keeps the rest queued, and returns the items the
  // caller gives with Item_Give.
  template <typename Memory>
  std::vector<ItemGive> Apply(Memory &memory, const SceneView &view, bool idle) {
    std::vector<ItemGive> gives;
    if (!view.Gameplay || !mHasBaseline || !(view == mView)) return gives;
    std::deque<Event> kept;
    while (!mQueue.empty()) {
      const Event event = mQueue.front();
      mQueue.pop_front();
      if (!ApplyOne(memory, view, idle, event, gives)) kept.push_back(event);
    }
    mQueue = std::move(kept);
    return gives;
  }
  // The baseline as a snapshot message (after a Detect in gameplay).
  std::optional<std::vector<std::uint8_t>> Snapshot() const;
  bool SnapshotDue() const noexcept { return mSnapshotDue; }
  void SnapshotSent() noexcept { mSnapshotDue = false; }
  // A player joined: send ours again once in gameplay.
  void RequestSnapshot() noexcept { mSnapshotDue = true; }
  // Savestate load, file load, leaving the session: forget the baseline and
  // the queue.
  void Reset() noexcept;
  std::size_t Queued() const noexcept { return mQueue.size(); }
  // The current scene's chest and collectible flags Apply set since the last
  // call (forgotten on a scene change or Reset).
  std::vector<LiveFlagSet> TakeLiveSets() { return std::exchange(mLiveSets, {}); }
  std::size_t LiveSetsPending() const noexcept { return mLiveSets.size(); }
  // Current-room switch consumers with sequenced native puzzle state. An
  // unsequenced join union cannot reassert their reset or imply burn completion.
  void SetPuzzleSwitchMask(std::uint32_t mask) noexcept { mPuzzleSwitchMask = mask; }
  void NotifyPuzzleSwitchSet(std::uint8_t flag) { mLiveSets.push_back({LiveFlagField::Switch, flag}); }
  // A receipt only after a changed remote completion bit was written
  // successfully. Refresh work survives unsafe interaction frames; the caller
  // acknowledges it only when refreshed or no longer applicable.
  std::optional<std::uint8_t> TakeMidoGateCompletionApplied() {
    return std::exchange(mMidoGateCompletionApplied, std::nullopt);
  }
  bool MidoGateRefreshPending() const noexcept { return mMidoGateRefreshPending; }
  void CompleteMidoGateRefresh() noexcept { mMidoGateRefreshPending = false; }
  // Magic was given since the last call: the caller fills the meter (kMagicFill).
  bool TakeMagicFill() noexcept { return std::exchange(mMagicFillDue, false); }

  // Testing seam: the diff of a view built by the caller.
  std::vector<std::uint8_t> DetectFrom(const Save &current, const SceneView &view);

private:
  template <typename Memory> static bool ReadView(Memory &memory, const SceneView &view, Save &out) {
    for (std::uint32_t offset = 0; offset < kSaveSize; offset += 4U) {
      std::uint32_t word = 0U;
      if (!memory.Read32(kSaveContext + offset, &word)) return false;
      for (std::uint32_t byte = 0; byte < 4U; ++byte) out[offset + byte] = static_cast<std::uint8_t>(word >> (8U * byte));
    }
    if (view.Scene >= kSceneCount) return true;
    const std::uint32_t scene = kSceneFlagsOffset + kSceneFlagsStride * view.Scene;
    for (std::uint32_t field = 0; field < kLiveSceneFlagOffsets.size(); ++field) {
      std::uint32_t word = 0U;
      if (!memory.Read32(view.Play + kLiveSceneFlagOffsets[field], &word)) return false;
      for (std::uint32_t byte = 0; byte < 4U; ++byte)
        out[scene + 4U * field + byte] = static_cast<std::uint8_t>(word >> (8U * byte));
    }
    return true;
  }
  // The live byte of a save byte of the current scene's saved flags.
  static std::optional<std::uint32_t> LiveAddress(const SceneView &view, std::uint16_t offset) noexcept;
  static bool IsSceneFlag(std::uint16_t offset) noexcept;

  std::uint8_t BottlesOwned() const noexcept {
    std::uint8_t owned = 0U;
    for (std::uint8_t slot = 0; slot < kBottleSlots; ++slot)
      owned += mBaseline[kItemsOffset + kFirstBottleSlot + slot] != 0xFFU ? 1U : 0U;
    return owned;
  }
  template <typename Memory> bool AddHearts(Memory &memory, std::uint16_t quarters) {
    std::uint8_t low = 0U, high = 0U, pieces = 0U;
    if (!memory.Read8(kSaveContext + kHealthCapacityOffset, &low) ||
        !memory.Read8(kSaveContext + kHealthCapacityOffset + 1U, &high) ||
        !memory.Read8(kSaveContext + kHeartPiecesOffset, &pieces))
      return false;
    const std::uint32_t total = (low | (high << 8U)) / 4U + (pieces >> 4U);
    if (total >= kMaximumHeartQuarters) return true;
    const std::uint32_t next = std::min<std::uint32_t>(total + quarters, kMaximumHeartQuarters);
    const auto capacity = static_cast<std::uint16_t>(next / 4U * 16U);
    const std::array<std::pair<std::uint16_t, std::uint8_t>, 3> writes{{
        {kHealthCapacityOffset, static_cast<std::uint8_t>(capacity)},
        {static_cast<std::uint16_t>(kHealthCapacityOffset + 1U), static_cast<std::uint8_t>(capacity >> 8U)},
        {kHeartPiecesOffset, static_cast<std::uint8_t>((pieces & 0x0FU) | ((next % 4U) << 4U))}}};
    for (const auto &[offset, value] : writes) {
      memory.Write8(kSaveContext + offset, value);
      mBaseline[offset] = value;
    }
    return true;
  }
  // Ruto's Letter is delivered: an empty bottle, in its slot and on its button
  // (Inventory_ReplaceItem, 0x00316CEC).
  template <typename Memory> void EmptyLetterBottle(Memory &memory) {
    const auto replace = [&](std::uint16_t first) {
      for (std::uint16_t offset = first; offset < first + 4U; ++offset) {
        std::uint8_t item = 0U;
        if (!memory.Read8(kSaveContext + offset, &item) || item != kRutosLetter) continue;
        memory.Write8(kSaveContext + offset, kEmptyBottle);
        mBaseline[offset] = kEmptyBottle;
      }
    };
    replace(kItemsOffset + kFirstBottleSlot);
    replace(kButtonItemsOffset);
  }

  template <typename Memory>
  bool ApplyOne(Memory &memory, const SceneView &view, bool idle, const Event &event, std::vector<ItemGive> &gives) {
    switch (event.Type) {
    case EventType::BitSet:
    case EventType::BitClear: {
      if (event.Offset >= kSaveSize || event.A > 7U) return true;
      if (!idle && !IsSceneFlag(event.Offset)) return false;
      const ByteClass cls = ClassifySaveByte(event.Offset);
      const std::uint8_t bit = static_cast<std::uint8_t>(1U << event.A);
      if (event.B == 1U && event.Type == EventType::BitSet && view.Scene < kSceneCount) {
        const auto switches = kSceneFlagsOffset + kSceneFlagsStride * view.Scene + 4U;
        if (event.Offset >= switches && event.Offset < switches + 4U &&
            (mPuzzleSwitchMask & (1U << (8U * (event.Offset - switches) + event.A))) != 0U) return true;
      }
      if (cls.Rule == ByteRule::Ignore || (cls.Mask & bit) == 0U ||
          (event.Type == EventType::BitClear && cls.Rule != ByteRule::Toggle))
        return true;
      const bool set = event.Type == EventType::BitSet;
      const std::uint8_t before = mBaseline[event.Offset];
      const std::uint8_t after = set ? static_cast<std::uint8_t>(before | bit) : static_cast<std::uint8_t>(before & ~bit);
      if (after == before) return true;
      std::uint8_t saved = 0U;
      if (!memory.Read8(kSaveContext + event.Offset, &saved)) return false;
      if (!memory.Write8(kSaveContext + event.Offset,
                         set ? static_cast<std::uint8_t>(saved | bit) : static_cast<std::uint8_t>(saved & ~bit)))
        return false;
      if (event.Offset == kMidoGateCompletionOffset && event.A == kMidoGateCompletionBit) {
        if (set && (saved & bit) == 0U) {
          mMidoGateCompletionApplied = event.From;
          mMidoGateRefreshPending = view.Scene == kKokiriForestScene;
        } else if (!set) {
          mMidoGateRefreshPending = false;
        }
      }
      if (const auto live = LiveAddress(view, event.Offset)) {
        std::uint8_t value = 0U;
        if (!memory.Read8(*live, &value) ||
            !memory.Write8(*live, set ? static_cast<std::uint8_t>(value | bit) : static_cast<std::uint8_t>(value & ~bit)))
          return false;
        const std::uint32_t field = (event.Offset - kSceneFlagsOffset) % kSceneFlagsStride;
        const auto flag = static_cast<std::uint8_t>((field % 4U) * 8U + event.A);
        if (set && field / 4U == 0U) mLiveSets.push_back({LiveFlagField::Chest, flag});
        if (set && field / 4U == 1U) mLiveSets.push_back({LiveFlagField::Switch, flag});
        if (set && field / 4U == 3U) mLiveSets.push_back({LiveFlagField::Collectible, flag});
      }
      mBaseline[event.Offset] = after;
      if (set && event.Offset == kKingZoraMovedOffset && event.A == kKingZoraMovedBit) EmptyLetterBottle(memory);
      if (set && event.Offset >= kGsFlagsOffset && event.Offset < kGsFlagsOffset + kGsFlagsSize) {
        std::uint8_t low = 0U, high = 0U;
        if (memory.Read8(kSaveContext + kGsTokensOffset, &low) && memory.Read8(kSaveContext + kGsTokensOffset + 1U, &high)) {
          const std::uint16_t tokens = static_cast<std::uint16_t>((low | (high << 8U)) + 1U);
          memory.Write8(kSaveContext + kGsTokensOffset, static_cast<std::uint8_t>(tokens));
          memory.Write8(kSaveContext + kGsTokensOffset + 1U, static_cast<std::uint8_t>(tokens >> 8U));
          mBaseline[kGsTokensOffset] = static_cast<std::uint8_t>(tokens);
          mBaseline[kGsTokensOffset + 1U] = static_cast<std::uint8_t>(tokens >> 8U);
        }
      }
      return true;
    }
    case EventType::Upgrade: {
      if (event.A >= kUpgradeFields.size()) return true;
      if (!idle) return false;
      std::uint32_t upgrades = 0U;
      if (!memory.Read32(kSaveContext + kUpgradesOffset, &upgrades)) return false;
      const auto [shift, width] = kUpgradeFields[event.A];
      const std::uint32_t mask = ((1U << width) - 1U) << shift;
      const std::uint8_t level = static_cast<std::uint8_t>(event.B & ((1U << width) - 1U));
      if (UpgradeLevel(upgrades, event.A) >= level) return true;
      upgrades = (upgrades & ~mask) | (static_cast<std::uint32_t>(level) << shift);
      memory.Write32(kSaveContext + kUpgradesOffset, upgrades);
      for (std::uint32_t byte = 0; byte < 4U; ++byte)
        mBaseline[kUpgradesOffset + byte] = static_cast<std::uint8_t>(upgrades >> (8U * byte));
      return true;
    }
    case EventType::ItemSlot: {
      if (!SharedItemSlot(event.A)) return true;
      if (!idle) return false;
      std::uint8_t local = 0xFFU;
      if (!memory.Read8(kSaveContext + kItemsOffset + event.A, &local)) return false;
      if (!ItemBetter(event.A, local, event.B)) return true;
      gives.push_back({event.A, event.B, event.From});
      mBaseline[kItemsOffset + event.A] = event.B;
      return true;
    }
    case EventType::HeartGain:
    case EventType::HeartLevel: {
      if (!idle) return false; // not under the game's own heart piece message
      if (event.Type == EventType::HeartGain) return AddHearts(memory, event.Offset);
      const std::uint32_t total = (mBaseline[kHealthCapacityOffset] | (mBaseline[kHealthCapacityOffset + 1U] << 8U)) / 4U +
                                  (mBaseline[kHeartPiecesOffset] >> 4U);
      return event.Offset <= total || AddHearts(memory, static_cast<std::uint16_t>(event.Offset - total));
    }
    case EventType::KeyGain:
    case EventType::KeySpend:
    case EventType::KeyLevel: {
      // In any gameplay frame, like the flag of the door it opens.
      if (!SmallKeyDungeon(event.A)) return true;
      const std::uint16_t offset = static_cast<std::uint16_t>(kSmallKeysOffset + event.A);
      std::uint8_t value = 0U;
      if (!memory.Read8(kSaveContext + offset, &value)) return false;
      const int keys = std::max<int>(static_cast<std::int8_t>(value), 0);
      int next = keys;
      if (event.Type == EventType::KeyGain) next = keys + event.B;
      if (event.Type == EventType::KeySpend) next = std::max(keys - 1, 0);
      if (event.Type == EventType::KeyLevel) next = event.Offset == 1U ? event.B : std::max<int>(keys, event.B);
      next = std::min(next, 99);
      if (next == keys) return true;
      memory.Write8(kSaveContext + offset, static_cast<std::uint8_t>(next));
      mBaseline[offset] = static_cast<std::uint8_t>(next);
      return true;
    }
    case EventType::BottleGain:
    case EventType::BottleLevel: {
      if (event.B != kEmptyBottle && event.B != kMilkBottle && event.B != kRutosLetter) return true;
      if (!idle) return false;
      const std::uint8_t owned = BottlesOwned();
      if (owned >= kBottleSlots || (event.Type == EventType::BottleLevel && owned >= event.A)) return true;
      const std::uint16_t bottles = kItemsOffset + kFirstBottleSlot;
      std::uint8_t item = event.B, slot = 0U;
      if (item == kRutosLetter && (((mBaseline[kKingZoraMovedOffset] >> kKingZoraMovedBit) & 1U) != 0U ||
                                   std::count(mBaseline.begin() + bottles, mBaseline.begin() + bottles + kBottleSlots,
                                              kRutosLetter) != 0))
        item = kEmptyBottle; // it has done its work, or one is here
      while (mBaseline[bottles + slot] != 0xFFU) ++slot; // Item_Give takes the first free one too
      gives.push_back({static_cast<std::uint8_t>(kFirstBottleSlot + slot), item, event.From});
      mBaseline[bottles + slot] = item;
      return true;
    }
    case EventType::Magic: {
      if (event.B == 0U || event.B > 2U) return true;
      if (!idle) return false;
      const auto write = [&](std::uint16_t offset, std::uint8_t value) {
        memory.Write8(kSaveContext + offset, value);
        mBaseline[offset] = value;
      };
      const bool more = mBaseline[kMagicAcquiredOffset] == 0U ||
                        (event.B == 2U && mBaseline[kDoubleMagicOffset] == 0U);
      if (!more) return true;
      write(kMagicAcquiredOffset, 1U);
      if (event.B == 2U) { // as the Great Fairy, 0x00202010
        write(kDoubleMagicOffset, 1U);
        write(kMagicLevelOffset, 0U);
      }
      mMagicFillDue = true;
      return true;
    }
    }
    return true;
  }

  Save mBaseline{};
  SceneView mView;
  bool mHasBaseline = false;
  bool mSnapshotDue = false;
  std::deque<Event> mQueue;
  // Snapshots that arrived before this player's own baseline (title, file
  // select), with their senders: merged at the first gameplay frame.
  std::vector<std::pair<Save, std::uint8_t>> mPendingSnapshots;
  std::vector<LiveFlagSet> mLiveSets;
  std::uint32_t mPuzzleSwitchMask = 0U;
  std::optional<std::uint8_t> mMidoGateCompletionApplied;
  bool mMidoGateRefreshPending = false;
  bool mMagicFillDue = false;
};

} // namespace Oot3dNativeGame::LanProgress
