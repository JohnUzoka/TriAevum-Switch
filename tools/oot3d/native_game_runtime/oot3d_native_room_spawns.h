#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace Oot3dNativeGame::NativeRoomSpawns {
inline constexpr std::uint32_t kQueueCount = 0x5C03U, kQueueTable = 0x5C10U;

// Play+5C03 is a consumable spawn QUEUE count, not the room's persistent
// actor count. Preserve its immutable source records at the proven native
// Actor_Spawn boundary, before either original room-population loop clears it.
struct Entry {
  std::uint16_t Id = 0, Params = 0;
  std::array<std::int16_t, 3> Position{}, Rotation{};
};
class Catalog final {
public:
  void Reset() noexcept { mValid = false; mCount = 0; mPlay = mTable = 0; }

  template <typename Memory, typename State>
  void Observe(std::uint32_t pc, const State &state, Memory &memory) {
    if (pc != 0x3738D0U) return;
    const bool initial = state.r[14] == 0x4522C4U;
    if (!initial && state.r[14] != 0x461444U) return;
    Location where;
    const auto play = state.r[1];
    const auto index = initial ? state.r[6] : state.r[7];
    const auto next = initial ? state.r[5] : state.r[6];
    std::uint8_t count = 0;
    std::uint32_t table = 0, instruction = 0, params = 0;
    std::uint16_t id = 0, rowParams = 0;
    const auto call = state.r[14] - 4U;
    if (!ReadLocation(memory, play, where) || state.r[0] != play + 0x208CU ||
        (initial && (state.r[9] != play || state.r[7] != play + 0x5000U)) ||
        !memory.Read32(call, &instruction) || (instruction & 0x0F000000U) != 0x0B000000U ||
        !memory.Read8(play + kQueueCount, &count) || index >= count ||
        !memory.Read32(play + kQueueTable, &table) || table == 0 || table > UINT32_MAX - 16U * count ||
        state.r[4] != table + 16U * index || next != state.r[4] + 16U ||
        !memory.Read16(state.r[4], &id) || id != state.r[2] ||
        !memory.Read16(state.r[4] + 14U, &rowParams) ||
        !memory.Read32(state.r[13] + 8U, &params) || rowParams != static_cast<std::uint16_t>(params)) return;
    const auto displacement = static_cast<std::int32_t>((instruction & 0xFFFFFFU) << 8U) >> 6U;
    if (call + 8U + static_cast<std::uint32_t>(displacement) != 0x3738D0U) return;
    if (index != 0 && mValid && mPlay == play && mWhere == where && mTable == table && mCount == count) return;
    ReadRecords(memory, play, where, table, count);
  }

  // Room_ProcessRoomRequest (2E5628) preserves the active command root at
  // RoomContext+3CC (Play+4FFC), equal to its file buffer+10. This survives
  // queue consumption and savestates; no new provenance receipt is required.
  template <typename Memory>
  bool Refresh(Memory &memory) {
    std::uint32_t play = 0;
    Location where;
    if (!memory.Read32(0x5043E0U, &play) || !ReadLocation(memory, play, where)) return false;
    if (mValid && mPlay == play && mWhere == where) return true;
    mValid = false;
    std::uint32_t root = 0, buffer = 0, activeTable = 0;
    if (!memory.Read32(play + 0x4FFCU, &root) || !memory.Read32(play + 0x53E8U, &buffer) ||
        buffer == 0 || buffer > UINT32_MAX - 0x10U || root != buffer + 0x10U ||
        !memory.Read32(play + kQueueTable, &activeTable)) return false;
    std::uint32_t cursor = root, table = 0;
    std::uint8_t count = 0;
    bool actors = false;
    for (unsigned command = 0; command < 256; ++command) {
      std::uint8_t op = 0;
      if (cursor > UINT32_MAX - 8U || !memory.Read8(cursor, &op)) return false;
      if (op == 0x14U) {
        if (actors && table != activeTable) return false;
        return ReadRecords(memory, play, where, table, count);
      }
      if (op == 1U || (op == 0x18U && where.Setup != 0)) {
        std::uint32_t offset = 0;
        if (!memory.Read32(cursor + 4U, &offset) || offset > UINT32_MAX - root) return false;
        const auto address = root + offset;
        if (op == 1U) {
          if (!memory.Read8(cursor + 1U, &count) || address > UINT32_MAX - 16U * count) return false;
          table = address; actors = true;
        } else {
          // Exact native AlternateHeaders (378FF8): setup 3 falls back to
          // entry 1 if its own entry is absent; selected streams replace the root stream.
          if (where.Setup > 255U || address > UINT32_MAX - 4U * where.Setup ||
              !memory.Read32(address + 4U * (where.Setup - 1U), &offset)) return false;
          if (offset == 0 && where.Setup == 3U && !memory.Read32(address + 4U, &offset)) return false;
          if (offset != 0) {
            if (offset > UINT32_MAX - root) return false;
            cursor = root + offset;
            continue;
          }
        }
      }
      cursor += 8U;
    }
    return false;
  }

  template <typename Memory>
  std::span<const Entry> Entries(Memory &memory, std::uint32_t play) const {
    Location where;
    if (!mValid || play != mPlay || !ReadLocation(memory, play, where) || where != mWhere) return {};
    return {mRows.data(), mCount};
  }

private:
  struct Location {
    std::uint16_t Scene = 0;
    std::uint8_t Room = 0, Quest = 0;
    std::uint32_t Setup = 0;
    bool operator==(const Location &) const = default;
  };
  template <typename Memory>
  bool ReadRecords(Memory &memory, std::uint32_t play, const Location &where, std::uint32_t table, std::uint8_t count) {
    mValid = false;
    for (std::uint32_t i = 0; i < count; ++i) {
      auto &entry = mRows[i];
      const auto row = table + 16U * i;
      if (!memory.Read16(row, &entry.Id) || !memory.Read16(row + 14U, &entry.Params)) return false;
      for (std::uint32_t axis = 0; axis < 3; ++axis) {
        std::uint16_t position = 0, rotation = 0;
        if (!memory.Read16(row + 2U + 2U * axis, &position) ||
            !memory.Read16(row + 8U + 2U * axis, &rotation)) return false;
        entry.Position[axis] = static_cast<std::int16_t>(position);
        entry.Rotation[axis] = static_cast<std::int16_t>(rotation);
      }
    }
    mWhere = where; mPlay = play; mTable = table; mCount = count; mValid = true;
    return true;
  }
  template <typename Memory>
  static bool ReadLocation(Memory &memory, std::uint32_t play, Location &where) {
    std::uint32_t active = 0;
    std::uint8_t type = 0;
    return play != 0 && play <= UINT32_MAX - 0x5C14U &&
        memory.Read32(0x5043E0U, &active) && active == play &&
        memory.Read8(play + 0x100U, &type) && type == 3 &&
        memory.Read16(play + 0x104U, &where.Scene) && where.Scene < 124 &&
        memory.Read8(play + 0x4C30U, &where.Room) && where.Room < 64 &&
        memory.Read8(0x587966U, &where.Quest) && where.Quest < 2 &&
        memory.Read32(0x588E40U, &where.Setup);
  }
  std::array<Entry, 255> mRows{};
  Location mWhere;
  std::uint32_t mPlay = 0, mTable = 0;
  std::uint8_t mCount = 0;
  bool mValid = false;
};

} // namespace Oot3dNativeGame::NativeRoomSpawns
