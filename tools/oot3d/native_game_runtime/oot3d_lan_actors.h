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
//   else picked up is not there to take a second time.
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
inline constexpr std::uint16_t kEnDoor = 0x0009U;
inline constexpr std::uint32_t kEnDoorLockTimer = 0x3E8U;
inline constexpr std::uint16_t kDoorShutter = 0x002EU;
inline constexpr std::uint32_t kDoorShutterUnlockTimer = 0x1C6U;
inline constexpr std::uint16_t kDoorSwitchFlagMask = 0x3FU;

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

} // namespace Oot3dNativeGame::LanActors
