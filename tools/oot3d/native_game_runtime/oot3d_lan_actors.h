#pragma once

// LAN multiplayer: the live actors of a flag another player set in this
// player's scene (LanProgress::LiveFlagSet), refreshed as a room reload would
// show them, without one (EUR; Actor layout of z3Dactor.h):
// - a chest (En_Box 0x000A, params & 0x1F its treasure flag) is spawned again
//   with the same params, room and home position and rotation; its init finds
//   the flag set and starts it open (lid up, nothing to take), as on a room
//   load. The closed one is killed.
// - a door locked with that switch flag (params & 0x3F) opens for a key no
//   more: En_Door 0x0009 (lock timer s16 at +0x3E8) and Door_Shutter 0x002E
//   (small-key and boss doors, unlock timer s8 at +0x1C6) lose their lock
//   timer, as their init leaves them when the flag is set; the chains and
//   padlock go and the door opens like any other.
// - an item on the floor (En_Item00 0x0015, collectibleFlag u16 at +0x1A8)
//   with that collectible flag is killed: a heart piece or small key someone
//   else picked up is not there to take a second time. A boss's heart
//   container (Item_B_Heart 0x005F) goes with flag 0x1F, as its init does.
// Actors are found in the 12 lists of the ActorContext (play +0x208C: the
// first actor of category n at +0x10 + 8n, next at +0x130). Killing is
// Actor_Kill's three writes (draw, update, targetable flag).
//
// `Memory`: Read8/Read16/Read32/Write8/Write32 as NativeA32Memory has them.
// `Spawn`: std::uint32_t(const SpawnRequest &), the new actor or 0
// (Actor_Spawn, 0x003738D0, called by the caller).

#include "oot3d_lan_progress.h"

#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <vector>

namespace Oot3dNativeGame::LanActors {

inline constexpr std::uint32_t kPlayActorContext = 0x208CU;
inline constexpr std::uint32_t kActorContextFirst = 0x10U;
inline constexpr std::uint32_t kActorCategories = 12U;
inline constexpr std::uint32_t kActorWalkLimit = 512U;

inline constexpr std::uint32_t kActorId = 0x00U;
inline constexpr std::uint32_t kActorRoom = 0x03U;
inline constexpr std::uint32_t kActorFlags = 0x04U;
inline constexpr std::uint32_t kActorHomePosition = 0x08U;
inline constexpr std::uint32_t kActorHomeRotation = 0x14U;
inline constexpr std::uint32_t kActorParams = 0x1CU;
inline constexpr std::uint32_t kActorNext = 0x130U;
inline constexpr std::uint32_t kActorUpdate = 0x13CU;
inline constexpr std::uint32_t kActorDraw = 0x140U;

inline constexpr std::uint16_t kEnBox = 0x000AU;
inline constexpr std::uint16_t kEnBoxFlagMask = 0x1FU;
inline constexpr std::uint16_t kEnItem00 = 0x0015U;
inline constexpr std::uint32_t kEnItem00CollectibleFlag = 0x1A8U;
inline constexpr std::uint16_t kItemBHeart = 0x005FU;
inline constexpr std::uint32_t kItemBHeartCollectibleFlag = 0x1FU;
inline constexpr std::uint16_t kEnDoor = 0x0009U;
inline constexpr std::uint32_t kEnDoorLockTimer = 0x3E8U;
inline constexpr std::uint16_t kDoorShutter = 0x002EU;
inline constexpr std::uint32_t kDoorShutterUnlockTimer = 0x1C6U;
inline constexpr std::uint16_t kDoorSwitchFlagMask = 0x3FU;

// EUR ActorInit records 0x0052C524/0x005230A4 and native consumers:
// EnMd_Init 0x0016604C, EnMd_Update 0x001B736C, talk 0x00342714,
// Actor_Delete 0x002DA114, ocarina acceptance 0x00105BD0, fairy 0x00129FAC.
inline constexpr std::uint16_t kEnMd = 0x016DU;
inline constexpr std::uint32_t kNpcCategory = 4U;
inline constexpr std::uint32_t kActorInit = 0x134U;
inline constexpr std::uint32_t kActorParent = 0x124U;
inline constexpr std::uint32_t kActorChild = 0x128U;
inline constexpr std::uint32_t kEnMdUpdate = 0x001B736CU;
inline constexpr std::uint32_t kEnMdAction = 0x3F4U;
inline constexpr std::uint32_t kEnMdBlockingAction = 0x00105BD0U;
inline constexpr std::uint32_t kEnMdCompletedAction = 0x00370CF4U;
inline constexpr std::uint32_t kEnMdTalkState = 0x450U;
inline constexpr std::uint32_t kAcceptedTalkFlag = 0x100U;
inline constexpr std::uint16_t kEnElf = 0x0018U;
inline constexpr std::uint16_t kNpcFairyParams = 3U;
inline constexpr std::uint32_t kEnElfUpdate = 0x001D732CU;
inline constexpr std::uint32_t kPlayPlayer = 0x20ACU;
inline constexpr std::array<std::uint32_t, 3> kPlayerInteractionActors{0x16F8U, 0x172CU, 0x1740U};

struct SpawnRequest {
  std::uint32_t Play = 0U;
  std::uint16_t Id = 0U;
  std::array<float, 3> Position{};
  std::array<std::int16_t, 3> Rotation{};
  std::uint16_t Params = 0U;
  bool operator==(const SpawnRequest &) const = default;
};

struct RefreshCounts {
  std::uint32_t ChestsOpened = 0U;
  std::uint32_t ItemsRemoved = 0U;
  std::uint32_t DoorsUnlocked = 0U;
  std::uint32_t SpawnFailures = 0U;
  std::uint32_t ActorsWalked = 0U; // the game log's check that the lists were read
};

template <typename Memory> void KillActor(Memory &memory, std::uint32_t actor) {
  std::uint32_t flags = 0U;
  memory.Write32(actor + kActorDraw, 0U);
  memory.Write32(actor + kActorUpdate, 0U);
  if (memory.Read32(actor + kActorFlags, &flags)) memory.Write32(actor + kActorFlags, flags & ~1U);
}

template <typename Memory, typename Spawn>
RefreshCounts RefreshLiveActors(Memory &memory, std::uint32_t play, std::span<const LanProgress::LiveFlagSet> sets,
                                Spawn &&spawn) {
  RefreshCounts counts;
  if (sets.empty() || play == 0U) return counts;
  const auto wanted = [&](LanProgress::LiveFlagField field, std::uint32_t flag) {
    for (const LanProgress::LiveFlagSet &set : sets)
      if (set.Field == field && set.Flag == flag) return true;
    return false;
  };
  // Collected first: a spawn adds to the lists being walked.
  std::vector<std::uint32_t> chests, items, doors;
  for (std::uint32_t category = 0; category < kActorCategories; ++category) {
    std::uint32_t actor = 0U;
    if (!memory.Read32(play + kPlayActorContext + kActorContextFirst + 8U * category, &actor)) return counts;
    for (std::uint32_t walked = 0; actor != 0U && walked < kActorWalkLimit; ++walked) {
      std::uint16_t id = 0xFFFFU, params = 0U, collectible = 0U;
      std::uint32_t update = 0U, next = 0U;
      if (!memory.Read16(actor + kActorId, &id) || !memory.Read16(actor + kActorParams, &params) ||
          !memory.Read32(actor + kActorUpdate, &update) || !memory.Read32(actor + kActorNext, &next))
        break;
      ++counts.ActorsWalked;
      if (update != 0U) { // not already killed
        if (id == kEnBox && wanted(LanProgress::LiveFlagField::Chest, params & kEnBoxFlagMask))
          chests.push_back(actor);
        // Flag 0 is "none" (Flags_GetCollectible ignores it).
        if (id == kEnItem00 && memory.Read16(actor + kEnItem00CollectibleFlag, &collectible) && collectible != 0U &&
            collectible < 32U && wanted(LanProgress::LiveFlagField::Collectible, collectible))
          items.push_back(actor);
        if (id == kItemBHeart && wanted(LanProgress::LiveFlagField::Collectible, kItemBHeartCollectibleFlag))
          items.push_back(actor);
      }
      if (update != 0U && (id == kEnDoor || id == kDoorShutter) &&
          wanted(LanProgress::LiveFlagField::Switch, params & kDoorSwitchFlagMask))
        doors.push_back(actor);
      actor = next;
    }
  }
  for (const std::uint32_t chest : chests) {
    SpawnRequest request{.Play = play, .Id = kEnBox};
    std::uint8_t room = 0xFFU;
    bool ok = memory.Read16(chest + kActorParams, &request.Params) && memory.Read8(chest + kActorRoom, &room);
    for (std::uint32_t axis = 0; ok && axis < 3U; ++axis) {
      std::uint32_t bits = 0U;
      std::uint16_t rotation = 0U;
      ok = memory.Read32(chest + kActorHomePosition + 4U * axis, &bits) &&
           memory.Read16(chest + kActorHomeRotation + 2U * axis, &rotation);
      request.Position[axis] = std::bit_cast<float>(bits);
      request.Rotation[axis] = static_cast<std::int16_t>(rotation);
    }
    const std::uint32_t opened = ok ? spawn(request) : 0U;
    if (opened == 0U) {
      ++counts.SpawnFailures; // the closed chest stays: still correct after a reload
      continue;
    }
    memory.Write8(opened + kActorRoom, room);
    KillActor(memory, chest);
    ++counts.ChestsOpened;
  }
  for (const std::uint32_t item : items) {
    KillActor(memory, item);
    ++counts.ItemsRemoved;
  }
  for (const std::uint32_t door : doors) {
    std::uint16_t id = 0U;
    if (!memory.Read16(door + kActorId, &id)) continue;
    const std::uint32_t timer = door + (id == kEnDoor ? kEnDoorLockTimer : kDoorShutterUnlockTimer);
    const std::uint32_t bytes = id == kEnDoor ? 2U : 1U;
    bool locked = false;
    for (std::uint32_t byte = 0; byte < bytes; ++byte) {
      std::uint8_t value = 0U;
      locked |= memory.Read8(timer + byte, &value) && value != 0U;
    }
    if (!locked) continue; // an unlocked door, or a switch flag it uses otherwise
    for (std::uint32_t byte = 0; byte < bytes; ++byte) memory.Write8(timer + byte, 0U);
    ++counts.DoorsUnlocked;
  }
  return counts;
}

enum class MidoGateRefreshOutcome : std::uint8_t { Deferred, NotNeeded, Refreshed, Failed };
struct MidoGateRefreshResult {
  MidoGateRefreshOutcome Outcome = MidoGateRefreshOutcome::Deferred;
  const char *Reason = "not idle";
  std::uint32_t Actor = 0U;
  std::uint32_t Replacement = 0U;
  std::uint32_t FairyRetired = 0U;
};

template <typename Memory> bool CanRetireActor(Memory &memory, std::uint32_t actor) {
  std::uint32_t flags = 0U;
  return memory.Read32(actor + kActorFlags, &flags) && memory.IsWritable(actor + kActorFlags, 4U) &&
         memory.IsWritable(actor + kActorUpdate, 4U) && memory.IsWritable(actor + kActorDraw, 4U);
}

// The same three writes as Actor_Kill; normal guest update/destruction still
// owns unlinking, collider/model teardown and freeing. A receipt needs all
// writes and the killed state read back, not merely an attempted operation.
template <typename Memory> bool RetireActor(Memory &memory, std::uint32_t actor) {
  std::uint32_t flags = 0U, update = 1U, draw = 1U, after = 1U;
  return memory.Read32(actor + kActorFlags, &flags) && memory.Write32(actor + kActorDraw, 0U) &&
         memory.Write32(actor + kActorUpdate, 0U) && memory.Write32(actor + kActorFlags, flags & ~1U) &&
         memory.Read32(actor + kActorUpdate, &update) && update == 0U &&
         memory.Read32(actor + kActorDraw, &draw) && draw == 0U &&
         memory.Read32(actor + kActorFlags, &after) && after == (flags & ~1U);
}

template <typename Memory> bool ReadOwnedMidoFairy(Memory &memory, std::uint32_t actor, std::uint32_t *fairy) {
  if (!memory.Read32(actor + kActorChild, fairy)) return false;
  if (*fairy == 0U) return true; // the native fairy spawn can fail independently
  std::uint16_t id = 0U, params = 0U;
  std::uint32_t parent = 0U, update = 0U, init = 0U;
  return memory.Read16(*fairy + kActorId, &id) && id == kEnElf &&
         memory.Read16(*fairy + kActorParams, &params) && params == kNpcFairyParams &&
         memory.Read32(*fairy + kActorParent, &parent) && parent == actor &&
         memory.Read32(*fairy + kActorInit, &init) && init == 0U &&
         memory.Read32(*fairy + kActorUpdate, &update) && (update == kEnElfUpdate || update == 0U);
}

template <typename Memory> bool RetireMidoWithFairy(Memory &memory, std::uint32_t actor) {
  std::uint32_t fairy = 0U;
  if (!ReadOwnedMidoFairy(memory, actor, &fairy) || !CanRetireActor(memory, actor) ||
      (fairy != 0U && !CanRetireActor(memory, fairy)))
    return false;
  return (fairy == 0U || RetireActor(memory, fairy)) && RetireActor(memory, actor);
}

// Only the initial Kokiri completion branch. `idle` includes the native
// Gameplay_InCsMode predicate and lower-screen page gate. Spawn must use
// Actor_Spawn's final initialize argument = 1, so EnMd_Init runs on a NEW
// object through the native lifecycle before the old object is retired.
// This reproduces re-entry placement, not the remote walking/cutscene.
template <typename Memory, typename Spawn>
MidoGateRefreshResult RefreshMidoGate(Memory &memory, const LanProgress::SceneView &view, bool idle, Spawn &&spawn) {
  MidoGateRefreshResult result;
  if (!view.Gameplay || view.Scene != LanProgress::kKokiriForestScene) {
    result.Outcome = MidoGateRefreshOutcome::NotNeeded;
    result.Reason = "not the Kokiri Forest gate";
    return result;
  }
  if (!idle) return result;
  std::uint32_t age = 0U, quest = 0U, player = 0U, playerUpdate = 0U;
  std::uint16_t completion = 0U, later = 0U, house = 0U, health = 0U, playerId = 0xFFFFU;
  result.Reason = "progress or Player unavailable";
  if (!memory.Read32(LanProgress::kSaveContext + 4U, &age) ||
      !memory.Read32(LanProgress::kSaveContext + 0xBCU, &quest) ||
      !memory.Read16(LanProgress::kSaveContext + LanProgress::kMidoGateCompletionOffset, &completion) ||
      !memory.Read16(LanProgress::kSaveContext + 0xEEEU, &later) ||
      !memory.Read16(LanProgress::kSaveContext + 0xEF4U, &house))
    return result;
  // EnMd_Init: the Emerald returns Mido to his blocking/story branch; later
  // flags remove him from the forest. None of those branches is replaced.
  if (age == 0U || (completion & 0x10U) == 0U || (quest & 0x00040000U) != 0U ||
      (later & 0x1000U) != 0U || (house & 1U) != 0U) {
    result.Outcome = MidoGateRefreshOutcome::NotNeeded;
    result.Reason = "native initial completion branch no longer applies";
    return result;
  }
  if (!memory.Read16(LanProgress::kSaveContext + 0x44U, &health) || health == 0U ||
      !memory.Read32(view.Play + kPlayPlayer, &player) || player == 0U ||
      !memory.Read16(player + kActorId, &playerId) || playerId != 0U ||
      !memory.Read32(player + kActorUpdate, &playerUpdate) || playerUpdate == 0U)
    return result;
  std::array<std::uint32_t, kPlayerInteractionActors.size()> references{};
  for (std::size_t index = 0U; index < references.size(); ++index)
    if (!memory.Read32(player + kPlayerInteractionActors[index], &references[index])) return result;
  std::uint32_t actor = 0U;
  if (!memory.Read32(view.Play + kPlayActorContext + kActorContextFirst + 8U * kNpcCategory, &actor)) return result;
  for (std::uint32_t walked = 0U; actor != 0U && walked < kActorWalkLimit; ++walked) {
    std::uint16_t id = 0U, talk = 0U;
    std::uint32_t next = 0U, init = 0U, update = 0U, action = 0U, flags = 0U;
    result.Reason = "NPC list unavailable";
    if (!memory.Read16(actor + kActorId, &id) || !memory.Read32(actor + kActorNext, &next)) return result;
    if (id != kEnMd) {
      actor = next;
      continue;
    }
    result.Actor = actor;
    result.Reason = "Mido native state unavailable or initializing";
    if (!memory.Read32(actor + kActorInit, &init) || init != 0U ||
        !memory.Read32(actor + kActorUpdate, &update))
      return result;
    if (update == 0U) {
      actor = next;
      continue;
    }
    if (update != kEnMdUpdate || !memory.Read32(actor + kEnMdAction, &action)) return result;
    if (action != kEnMdBlockingAction) {
      actor = next;
      continue; // already following his own native completion/action path
    }
    result.Reason = "Mido interaction active or unavailable";
    if (!memory.Read16(actor + kEnMdTalkState, &talk) || talk != 0U ||
        !memory.Read32(actor + kActorFlags, &flags) || (flags & kAcceptedTalkFlag) != 0U)
      return result;
    std::uint32_t fairy = 0U;
    result.Reason = "owned fairy unavailable or unvalidated";
    if (!ReadOwnedMidoFairy(memory, actor, &fairy)) return result;
    for (const std::uint32_t reference : references) {
      if (reference == actor || (fairy != 0U && reference == fairy)) {
        result.Reason = "Player references Mido or his fairy";
        return result;
      }
    }
    result.Reason = "actor retirement unavailable";
    if (!CanRetireActor(memory, actor) || (fairy != 0U && !CanRetireActor(memory, fairy))) return result;
    SpawnRequest request{.Play = view.Play, .Id = kEnMd};
    std::uint8_t room = 0U;
    result.Reason = "native spawn identity unavailable";
    if (!memory.Read16(actor + kActorParams, &request.Params) || !memory.Read8(actor + kActorRoom, &room)) return result;
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      std::uint32_t position = 0U;
      std::uint16_t rotation = 0U;
      if (!memory.Read32(actor + kActorHomePosition + 4U * axis, &position) ||
          !memory.Read16(actor + kActorHomeRotation + 2U * axis, &rotation))
        return result;
      request.Position[axis] = std::bit_cast<float>(position);
      request.Rotation[axis] = static_cast<std::int16_t>(rotation);
    }
    result.Outcome = MidoGateRefreshOutcome::Failed;
    result.Reason = "native spawn failed";
    const std::uint32_t replacement = spawn(request);
    result.Replacement = replacement;
    if (replacement == 0U || replacement == actor) return result;
    std::uint16_t replacementId = 0U;
    std::uint32_t replacementFairy = 0U;
    result.Reason = "native replacement did not initialize the completed branch";
    if (!memory.Read16(replacement + kActorId, &replacementId) || replacementId != kEnMd) return result;
    if (!memory.Read32(replacement + kActorInit, &init) || init != 0U ||
        !memory.Read32(replacement + kActorUpdate, &update) || update != kEnMdUpdate ||
        !memory.Read32(replacement + kEnMdAction, &action) || action != kEnMdCompletedAction ||
        !ReadOwnedMidoFairy(memory, replacement, &replacementFairy)) {
      RetireMidoWithFairy(memory, replacement);
      return result;
    }
    result.Reason = "replacement room write failed";
    std::uint8_t actualRoom = 0U;
    if (!memory.Write8(replacement + kActorRoom, room) ||
        !memory.Read8(replacement + kActorRoom, &actualRoom) || actualRoom != room ||
        (replacementFairy != 0U && (!memory.Write8(replacementFairy + kActorRoom, room) ||
                                   !memory.Read8(replacementFairy + kActorRoom, &actualRoom) || actualRoom != room))) {
      RetireMidoWithFairy(memory, replacement);
      return result;
    }
    result.Reason = "old actor retirement failed";
    // EnElf's follower reads its parent's update pointer. Retire this
    // validated child BEFORE NPC destruction can free the old parent.
    if ((fairy != 0U && !RetireActor(memory, fairy)) || !RetireActor(memory, actor)) {
      RetireMidoWithFairy(memory, replacement);
      return result;
    }
    result.FairyRetired = fairy;
    result.Outcome = MidoGateRefreshOutcome::Refreshed;
    result.Reason = "native re-entry completion initialized";
    return result;
  }
  if (actor != 0U) {
    result.Reason = "NPC walk limit reached";
    return result;
  }
  result.Outcome = MidoGateRefreshOutcome::NotNeeded;
  result.Reason = "no stale blocking Mido";
  return result;
}

} // namespace Oot3dNativeGame::LanActors
