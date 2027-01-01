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
//   -> Ocarina of Time, Hookshot -> Longshot); bottles, trade items, boots stay
//   per player (boots follow the equipment bits);
// - upgrades: the higher level of each field (quiver ... nuts).
// Never shared by this bit ledger: health, magic, ammo, keys, equips and buttons, age,
// position, time, heart pieces (questItems bits 24-31), Farore's Wind.
// Currency uses the host-authoritative transaction ledger in oot3d_lan_wallet.h,
// not save snapshots; native queued rupee animation is never a progress event.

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

// Mido's qualifying conversation completes eventChkInf[0] bit 4. This is
// durable global progress, not a live scene switch or equipment selection.
inline constexpr std::uint16_t kMidoGateCompletionOffset = 0xEECU;
inline constexpr std::uint8_t kMidoGateCompletionBit = 4U;
inline constexpr std::uint16_t kKokiriForestScene = 0x55U;

using Save = std::array<std::uint8_t, kSaveSize>;

enum class EventType : std::uint8_t { BitSet = 1, BitClear = 2, Upgrade = 3, ItemSlot = 4 };

// The player a remote event or give came from, when the caller named none.
inline constexpr std::uint8_t kNoSender = 0xFFU;

// BitSet/BitClear: save byte Offset, bit A. Upgrade: field A, level B.
// ItemSlot: slot A, item B. From: the sender (not encoded).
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

// Whether a slot holding `local` should take `remote`.
bool ItemBetter(std::uint8_t slot, std::uint8_t local, std::uint8_t remote) noexcept;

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
      if (event.A >= kSharedItemSlots) return true;
      if (!idle) return false;
      std::uint8_t local = 0xFFU;
      if (!memory.Read8(kSaveContext + kItemsOffset + event.A, &local)) return false;
      if (!ItemBetter(event.A, local, event.B)) return true;
      gives.push_back({event.A, event.B, event.From});
      mBaseline[kItemsOffset + event.A] = event.B;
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
};

} // namespace Oot3dNativeGame::LanProgress
