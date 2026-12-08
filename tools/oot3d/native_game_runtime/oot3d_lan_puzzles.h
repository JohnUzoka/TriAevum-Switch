#pragma once

// EUR native puzzle consumers. Completion flags are not animation events:
// BgYdanSp sets its removal flag at ignition. This channel carries an observed
// action transition, scoped to BOTH guests' room lifetimes. No contact/occupancy
// is synthesized. Native updates and Actor_Delete retain collision ownership.
#include "oot3d_lan_actors.h"
#include "oot3d_native_room_spawns.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>
#include <stdexcept>

namespace Oot3dNativeGame::LanPuzzles {

inline constexpr std::uint16_t kWeb = 0x0036U, kButton = 0x012AU;
inline constexpr std::uint32_t kWebUpdate = 0x00241EF8U, kButtonUpdate = 0x002554A8U;
inline constexpr std::uint32_t kAction = 0x1BCU, kInit = 0x134U;
inline constexpr std::uint32_t kFloorIdle = 0x0019A8ECU, kWallIdle = 0x00181C88U;
inline constexpr std::uint32_t kFloorBurn = 0x0019A52CU, kWallBurn = 0x00181878U;
inline constexpr std::uint32_t kFloorBreak = 0x001E8438U;
inline constexpr std::uint32_t kButtonUp = 0x0012B0D8U, kButtonPress = 0x00144228U;
inline constexpr std::uint32_t kFloorBreakEnd = 0x001C84F4U;
inline constexpr std::uint32_t kButtonDown = 0x00110A70U, kButtonRelease = 0x0012B6C8U;
// 0x00378FF8 reads 0x00588958+0x4E8 for alternate-header selection.
inline constexpr std::uint32_t kSetup = 0x00588E40U;
inline constexpr std::uint32_t kRoom = 0x4C30U, kLiveSwitch = 0x2228U;
inline constexpr std::size_t kMaxPuzzles = 64U, kPeers = 4U;
// ObjSwitch_Update: after its resource gate, and after the floor-contact copy.
inline constexpr std::array<std::uint32_t, 3> kButtonHookPcs{0x00255564U, 0x002555B4U, 0x00110B10U};
inline constexpr std::uint8_t kBodyContact = 0x0AU, kCutsceneHold = 0x10U;
inline bool ButtonHookPc(std::uint32_t pc) noexcept {
  return std::find(kButtonHookPcs.begin(), kButtonHookPcs.end(), pc) != kButtonHookPcs.end();
}

enum class Phase : std::uint8_t { Intact, Burning, Removed, Raised, Pressed, Breaking, Absent };
// Absent = no live actor after a flag reset. Intact = an actual live native
// web, even when another web sharing its removal flag has started burning.
enum class Kind : std::uint8_t { Request, Snapshot, Transition, Contact, Departure };
struct Area {
  std::uint16_t Scene = 0U;
  std::uint8_t Room = 0U;
  std::uint32_t Setup = 0U;
  bool operator==(const Area &) const = default;
};
struct View {
  bool Gameplay = false;
  std::uint32_t Play = 0U;
  Area Location;
  bool operator==(const View &) const = default;
};
struct Identity {
  std::uint16_t Id = 0U, Params = 0U;
  std::array<std::int16_t, 3> Position{}, Rotation{};
  bool operator==(const Identity &) const = default;
};
struct State {
  Identity Key;
  Phase Action = Phase::Intact;
  std::uint8_t Timer = 0U;
  std::array<std::uint32_t, 3> Origin{}; // burn effect origin, NEVER actor identity
  bool Flag = false;
  std::uint8_t Contact = 0U, Grace = 0U;
  bool operator==(const State &) const = default;
};
struct Message {
  Kind Type = Kind::Request;
  Area Location;
  std::uint32_t SourceLife = 0U, TargetLife = 0U, Sequence = 0U;
  std::vector<State> States;
};
struct Outbound { std::uint8_t To = 0xFFU; std::vector<std::uint8_t> Bytes; };
struct Counts {
  std::uint32_t Applied = 0U, Deferred = 0U, Ambiguous = 0U, Failed = 0U;
};

inline bool Supported(const Identity &key) noexcept {
  if (key.Id == kWeb) return ((key.Params >> 12U) & 3U) <= 1U;
  // Floor types 0/1 use the verified native behavior 0..3 graph. Preserve
  // timed, silent, camera and child modifiers rather than treating them as
  // ordinary permanently latched buttons. Behavior 4 has no floor activation.
  return key.Id == kButton && (key.Params & 7U) <= 1U && ((key.Params & 0x7FU) >> 4U) <= 3U;
}
inline std::uint8_t Flag(const Identity &key) noexcept {
  return static_cast<std::uint8_t>(key.Id == kWeb ? key.Params & 63U : (key.Params >> 8U) & 63U);
}
inline bool Valid(const State &state) noexcept {
  if (!Supported(state.Key)) return false;
  if (state.Key.Id == kButton)
    return (state.Action == Phase::Raised || state.Action == Phase::Pressed) && state.Timer <= 150U &&
           state.Grace <= 9U && (state.Contact & ~(kBodyContact | kCutsceneHold)) == 0U;
  if (state.Action != Phase::Intact && state.Action != Phase::Burning && state.Action != Phase::Removed &&
      state.Action != Phase::Breaking && state.Action != Phase::Absent) return false;
  if (state.Action == Phase::Removed && !state.Flag) return false;
  if (state.Action == Phase::Absent && state.Flag) return false;
  if (state.Action == Phase::Breaking && ((state.Key.Params >> 12U) & 3U) != 0U) return false;
  if (state.Action != Phase::Burning && state.Timer != 0U) return false;
  if (state.Action == Phase::Burning) {
    if (state.Timer == 0U || state.Timer > 45U) return false;
    for (const auto bits : state.Origin) if (!std::isfinite(std::bit_cast<float>(bits))) return false;
  }
  if (state.Contact != 0U || state.Grace != 0U) return false;
  return true;
}

inline std::vector<std::uint8_t> Encode(const Message &message, std::span<const State> states) {
  if (states.size() > kMaxPuzzles) return {};
  std::vector<std::uint8_t> out;
  out.reserve(24U + 33U * states.size());
  const auto put = [&](std::uint32_t value, unsigned bytes) {
    for (unsigned byte = 0U; byte < bytes; ++byte) out.push_back(static_cast<std::uint8_t>(value >> (8U * byte)));
  };
  put('L', 1); put('Q', 1); put(2U, 1); put(static_cast<std::uint8_t>(message.Type), 1);
  put(message.Location.Scene, 2); put(message.Location.Room, 1); put(message.Location.Setup, 4);
  put(message.SourceLife, 4); put(message.TargetLife, 4); put(message.Sequence, 4);
  put(static_cast<std::uint32_t>(states.size()), 1);
  for (const State &state : states) {
    if (!Valid(state)) return {};
    put(state.Key.Id, 2); put(state.Key.Params, 2);
    for (const auto value : state.Key.Position) put(static_cast<std::uint16_t>(value), 2);
    for (const auto value : state.Key.Rotation) put(static_cast<std::uint16_t>(value), 2);
    put(static_cast<std::uint8_t>(state.Action), 1); put(state.Timer, 1); put(state.Flag ? 1U : 0U, 1);
    for (const auto value : state.Origin) put(value, 4);
    put(state.Contact, 1); put(state.Grace, 1);
  }
  return out;
}
inline std::vector<std::uint8_t> Encode(const Message &message) { return Encode(message, message.States); }
inline std::optional<Message> Decode(std::span<const std::uint8_t> bytes) {
  constexpr std::size_t header = 24U, entry = 33U;
  if (bytes.size() < header || bytes[0] != 'L' || bytes[1] != 'Q' || bytes[2] != 2U || bytes[3] > 4U ||
      bytes[23] > kMaxPuzzles || bytes.size() != header + entry * bytes[23]) return std::nullopt;
  std::size_t at = 4U;
  const auto get = [&](unsigned count) {
    std::uint32_t value = 0U;
    for (unsigned byte = 0U; byte < count; ++byte) value |= static_cast<std::uint32_t>(bytes[at++]) << (8U * byte);
    return value;
  };
  Message message;
  message.Type = static_cast<Kind>(bytes[3]);
  message.Location.Scene = static_cast<std::uint16_t>(get(2));
  message.Location.Room = static_cast<std::uint8_t>(get(1)); message.Location.Setup = get(4);
  message.SourceLife = get(4); message.TargetLife = get(4); message.Sequence = get(4);
  const auto count = get(1);
  if (message.SourceLife == 0U || message.Location.Scene >= LanProgress::kSceneCount || message.Location.Room >= 64U ||
      (message.Type == Kind::Request ? count != 0U : message.TargetLife == 0U || message.Sequence == 0U) ||
      (message.Type == Kind::Departure && count != 0U))
    return std::nullopt;
  message.States.reserve(count);
  for (std::uint32_t index = 0U; index < count; ++index) {
    State state;
    state.Key.Id = static_cast<std::uint16_t>(get(2)); state.Key.Params = static_cast<std::uint16_t>(get(2));
    for (auto &value : state.Key.Position) value = static_cast<std::int16_t>(get(2));
    for (auto &value : state.Key.Rotation) value = static_cast<std::int16_t>(get(2));
    state.Action = static_cast<Phase>(get(1)); state.Timer = static_cast<std::uint8_t>(get(1));
    const auto flag = get(1); if (flag > 1U) return std::nullopt; state.Flag = flag != 0U;
    for (auto &value : state.Origin) value = get(4);
    state.Contact = static_cast<std::uint8_t>(get(1)); state.Grace = static_cast<std::uint8_t>(get(1));
    if (message.Type == Kind::Contact && state.Key.Id != kButton) return std::nullopt;
    if (!Valid(state) || std::any_of(message.States.begin(), message.States.end(),
        [&](const State &other) { return other.Key == state.Key; })) return std::nullopt;
    message.States.push_back(state);
  }
  return message;
}

// Native continuation frames verified from canonical ELF, NOT guessed C
// signatures. Entrypoints execute initialization, helpers and epilogues.
// The adapter supplies/restores 56 bytes of readable/writable guest stack.
enum class NativeOp : std::uint8_t { BurnFloor, BurnWall, Press, Release, Kill, Spawn };
struct NativeRequest { NativeOp Op; std::uint32_t Actor, Play; Identity Key{}; };
struct NativeFrame {
  std::uint32_t Pc = 0U;
  std::array<std::uint32_t, 16> Registers{};
  std::array<std::uint32_t, 14> Stack{};
  bool Continuation = false;
  std::uint8_t SavedStart = 6U, ReturnWord = 13U;
};
inline NativeFrame Frame(const NativeRequest &request, std::uint32_t returnPc) {
  NativeFrame frame;
  frame.Registers[0] = request.Actor; frame.Registers[1] = request.Play;
  if (request.Op == NativeOp::Kill) { frame.Pc = 0x00374428U; return frame; }
  frame.Continuation = true;
  frame.Registers[4] = request.Actor; frame.Registers[6] = request.Play;
  if (request.Op == NativeOp::Release) {
    // FloorDown's verified r4-r8/lr frame; bypass its local-contact gate.
    const auto behavior = (request.Key.Params & 0x7FU) >> 4U;
    frame.Pc = behavior == 0U ? 0x00110B60U : behavior == 1U ? 0x00110B90U : 0x00110B28U;
    frame.Registers[1] = request.Key.Params;
    if (behavior == 1U) frame.Registers[0] = 0U; // native TST establishes the verified release edge
    frame.Registers[5] = request.Actor + 0x100U;
    frame.Registers[7] = kButtonRelease; frame.Registers[8] = 150U;
    frame.SavedStart = 0U; frame.ReturnWord = 5U; frame.Stack[5] = returnPc;
    return frame;
  }
  frame.Stack[13] = returnPc;
  if (request.Op == NativeOp::Press) {
    // FloorUp's ordinary and rusty initialization branches share the 0x18
    // local/r4-r10 frame. Rusty additionally consumes its native hit edge.
    frame.Pc = (request.Key.Params & 7U) == 1U ? 0x0012B1D8U :
        ((request.Key.Params & 0x7FU) >> 4U) == 3U ? 0x0012B254U : 0x0012B2B8U;
    frame.Registers[5] = request.Actor + 0x100U;
    frame.Registers[8] = kButtonPress; frame.Registers[9] = 45U;
  } else if (request.Op == NativeOp::BurnFloor) {
    // FloorWebIdle +0xC4: 0x10 locals, d8, r4-r10,pc.
    frame.Pc = 0x0019A9B0U;
    frame.Registers[1] = 45U; frame.Registers[2] = 0x3F800000U;
    frame.Registers[3] = request.Play + 0x5FCCU;
    frame.Registers[5] = request.Actor + 0x200U;
    frame.Registers[9] = kFloorBurn; frame.Registers[10] = kWallBurn;
  } else {
    // WallWebIdle +0x12C: 0x14 locals, r4-r11,pc.
    frame.Pc = 0x00181DB4U;
    frame.SavedStart = 5U;
    frame.Registers[7] = request.Actor + 0x200U; frame.Registers[8] = 45U;
    frame.Registers[9] = kFloorBurn; frame.Registers[10] = kWallBurn;
    frame.Registers[11] = request.Play + 0x5FCCU;
  }
  return frame;
}

template <typename Memory, typename ThreadState, typename Invoke>
bool InvokeNative(Memory &memory, ThreadState state, const NativeRequest &request, std::uint32_t returnPc,
                  Invoke &&invoke) {
  const auto frame = Frame(request, returnPc);
  std::array<std::uint32_t, 14> saved{}, words = frame.Stack;
  std::uint32_t stack = 0U;
  if (frame.Continuation) {
    if (state.r[13] < 64U) return false;
    stack = (state.r[13] - 56U) & ~7U;
    for (std::uint32_t word = 0U; word < saved.size(); ++word)
      if (!memory.IsWritable(stack + 4U * word, 4U) || !memory.Read32(stack + 4U * word, &saved[word])) return false;
    for (std::uint32_t word = frame.SavedStart; word < frame.ReturnWord; ++word)
      words[word] = state.r[4U + word - frame.SavedStart];
    if (request.Op == NativeOp::BurnFloor) { words[4] = state.vfp[16]; words[5] = state.vfp[17]; }
    bool written = true;
    for (std::uint32_t word = 0U; written && word < words.size(); ++word)
      written = memory.Write32(stack + 4U * word, words[word]);
    if (!written) {
      for (std::uint32_t word = 0U; word < saved.size(); ++word) memory.Write32(stack + 4U * word, saved[word]);
      return false;
    }
    state.r[13] = stack;
    for (std::size_t index = 0U; index < 12U; ++index) state.r[index] = frame.Registers[index];
  } else { state.r[0] = request.Actor; state.r[1] = request.Play; }
  const bool called = invoke(frame.Pc, state);
  bool restored = true;
  if (frame.Continuation)
    for (std::uint32_t word = 0U; word < saved.size(); ++word)
      restored = memory.Write32(stack + 4U * word, saved[word]) && restored;
  return called && restored;
}

template <typename Memory> std::optional<View> CaptureView(Memory &memory, const LanProgress::SceneView &scene) {
  View view{scene.Gameplay, scene.Play, {scene.Scene}};
  if (!scene.Gameplay || scene.Scene >= LanProgress::kSceneCount) { view.Gameplay = false; return view; }
  std::uint16_t health = 0U;
  if (!memory.Read8(scene.Play + kRoom, &view.Location.Room) || view.Location.Room >= 64U ||
      !memory.Read32(kSetup, &view.Location.Setup) ||
      !memory.Read16(LanProgress::kSaveContext + 0x44U, &health)) return std::nullopt;
  if (health == 0U) view.Gameplay = false;
  return view;
}

template <typename Memory> bool ReadFlag(Memory &memory, const View &view, std::uint8_t flag, bool &set) {
  std::uint32_t word = 0U;
  if (!memory.Read32(view.Play + kLiveSwitch + 4U * (flag / 32U), &word)) return false;
  set = (word & (1U << (flag % 32U))) != 0U;
  return true;
}
template <typename Memory>
bool WriteFlag(Memory &memory, const View &view, std::uint8_t flag, bool set, bool durable = true) {
  const std::uint32_t address = view.Play + kLiveSwitch + 4U * (flag / 32U), bit = 1U << (flag % 32U);
  std::uint32_t word = 0U, actual = 0U;
  if (!memory.Read32(address, &word)) return false;
  const auto after = set ? word | bit : word & ~bit;
  if (!memory.Write32(address, after) || !memory.Read32(address, &actual) || actual != after) return false;
  if (!durable || flag >= 32U) return true; // +0x222C has NO durable save counterpart
  const auto saved = LanProgress::kSaveContext + LanProgress::kSceneFlagsOffset +
                     LanProgress::kSceneFlagsStride * view.Location.Scene + 4U;
  if (!memory.Read32(saved, &word)) return false;
  const auto persisted = set ? word | bit : word & ~bit;
  return memory.Write32(saved, persisted) && memory.Read32(saved, &actual) && actual == persisted;
}

struct Actor { std::uint32_t Address = 0U, Action = 0U; State Observed; };
struct Scan {
  std::vector<Actor> Actors;
  std::vector<Identity> Spawns, Unidentified;
  std::uint32_t Ambiguous = 0U;
};
inline bool AmbiguousIdentity(const Scan &scan, const Identity &key) {
  return std::any_of(scan.Unidentified.begin(), scan.Unidentified.end(), [&](const Identity &unknown) {
    return unknown.Id == key.Id && unknown.Params == key.Params && unknown.Rotation == key.Rotation;
  });
}

template <typename Memory>
std::optional<Scan> ReadActors(Memory &memory, const NativeRoomSpawns::Catalog &sources, const View &view,
                               std::span<const Actor> previous, Scan scan = {}) {
  scan.Actors.clear(); scan.Spawns.clear(); scan.Unidentified.clear(); scan.Ambiguous = 0U;
  for (const auto &entry : sources.Entries(memory, view.Play)) {
    Identity key{entry.Id, entry.Params, entry.Position, entry.Rotation};
    if (!Supported(key)) continue;
    if (scan.Spawns.capacity() == 0U) scan.Spawns.reserve(kMaxPuzzles);
    if (scan.Spawns.size() == kMaxPuzzles) return std::nullopt;
    scan.Spawns.push_back(key);
  }
  if (scan.Spawns.empty()) return scan;
  scan.Actors.reserve(scan.Spawns.size());
  for (std::uint32_t category = 0U; category < LanActors::kActorCategories; ++category) {
    std::uint32_t address = 0U;
    if (!memory.Read32(view.Play + LanActors::kPlayActorContext + LanActors::kActorContextFirst + 8U * category,
                       &address)) return std::nullopt;
    std::uint32_t walked = 0U;
    for (; address != 0U && walked < LanActors::kActorWalkLimit; ++walked) {
      std::uint16_t id = 0U, params = 0U; std::uint32_t next = 0U, update = 0U, init = 0U;
      if (!memory.Read16(address, &id) || !memory.Read32(address + LanActors::kActorNext, &next)) return std::nullopt;
      if (id != kWeb && id != kButton) { address = next; continue; }
      if (!memory.Read32(address + LanActors::kActorUpdate, &update) || !memory.Read32(address + kInit, &init) ||
          !memory.Read16(address + LanActors::kActorParams, &params)) return std::nullopt;
      if (init != 0U) return std::nullopt; // do not mistake deferred native init for completed removal
      if (update == 0U) { address = next; continue; }
      if (update != (id == kWeb ? kWebUpdate : kButtonUpdate)) return std::nullopt;
      Actor actor; actor.Address = address; actor.Observed.Key.Id = id;
      std::uint8_t room = 0U;
      if (!memory.Read8(address + LanActors::kActorRoom, &room) || !memory.Read32(address + kAction, &actor.Action))
        return std::nullopt;
      if (room != view.Location.Room && !(id == kWeb && room == 0xFFU)) { address = next; continue; }
      if (id == kWeb) {
        if (params > 1U) { address = next; continue; }
        std::uint8_t removal = 0U, control = 0U, camera = 0U, special = 0U, timer = 0U;
        if (!memory.Read8(address + 0x2C4U, &removal) || removal > 63U ||
            !memory.Read8(address + 0x2C5U, &control) || control > 63U ||
            !memory.Read8(address + 0x2C7U, &camera) || camera > 1U ||
            !memory.Read8(address + 0x2C8U, &special) || special > 1U ||
            !memory.Read8(address + 0x2C6U, &timer)) return std::nullopt;
        params = static_cast<std::uint16_t>(removal | (control << 6U) | (params << 12U) |
                                           (special << 14U) | ((camera ^ 1U) << 15U));
        const bool floor = ((params >> 12U) & 3U) == 0U;
        if (actor.Action == (floor ? kFloorBurn : kWallBurn)) {
          actor.Observed.Action = Phase::Burning; actor.Observed.Timer = timer;
          if (timer == 0U || timer > 45U) return std::nullopt;
        } else if (floor && (actor.Action == kFloorBreak || actor.Action == kFloorBreakEnd))
          actor.Observed.Action = Phase::Breaking;
        else if (actor.Action != (floor ? kFloorIdle : kWallIdle)) { address = next; continue; }
        for (std::uint32_t axis = 0U; axis < 3U; ++axis)
          if (!memory.Read32(address + LanActors::kActorHomePosition + 4U * axis, &actor.Observed.Origin[axis]))
            return std::nullopt;
      } else {
        actor.Observed.Action = (actor.Action == kButtonPress || actor.Action == kButtonDown)
                                    ? Phase::Pressed : Phase::Raised;
        if (actor.Action != kButtonPress && actor.Action != kButtonDown && actor.Action != kButtonUp &&
            actor.Action != kButtonRelease) { address = next; continue; }
        std::uint16_t timer = 0U, grace = 0U;
        if (!memory.Read16(address + 0x1C4U, &timer) || timer > 150U ||
            !memory.Read16(address + 0x1C0U, &grace) || grace > 9U) return std::nullopt;
        actor.Observed.Timer = static_cast<std::uint8_t>(timer);
        actor.Observed.Grace = static_cast<std::uint8_t>(grace);
      }
      actor.Observed.Key.Params = params;
      if (!Supported(actor.Observed.Key)) { address = next; continue; }
      std::array<std::uint32_t, 3> home{}; std::array<std::int16_t, 3> rotation{};
      for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
        std::uint16_t value = 0U;
        if (!memory.Read32(address + LanActors::kActorHomePosition + 4U * axis, &home[axis]) ||
            !memory.Read16(address + LanActors::kActorHomeRotation + 2U * axis, &value)) return std::nullopt;
        rotation[axis] = static_cast<std::int16_t>(value);
      }
      if (room == 0xFFU && !std::any_of(previous.begin(), previous.end(), [&](const Actor &known) {
            return known.Address == address && known.Observed.Key.Id == id;
          })) {
        // Floor breaking makes room=-1. Without this lifetime's original
        // room binding it could belong to a room just left, not this table.
        ++scan.Ambiguous;
        if (scan.Unidentified.size() == kMaxPuzzles) return std::nullopt;
        scan.Unidentified.push_back({id, params, {}, rotation});
        address = next; continue;
      }
      const Identity *matched = nullptr; std::size_t matches = 0U;
      // Retain the ORIGINAL key across native mutation of web home/effect origin.
      for (const Actor &old : previous)
        if (old.Address == address && old.Observed.Key.Id == id && old.Observed.Key.Params == params &&
            old.Observed.Key.Rotation == rotation && std::count(scan.Spawns.begin(), scan.Spawns.end(), old.Observed.Key) == 1) {
          bool sameHome = true;
          for (std::size_t axis = 0U; axis < 3U; ++axis)
            sameHome &= home[axis] == std::bit_cast<std::uint32_t>(static_cast<float>(old.Observed.Key.Position[axis]));
          if (!sameHome && actor.Observed.Action != Phase::Burning && actor.Observed.Action != Phase::Breaking) continue;
          matched = &old.Observed.Key; matches = 1U; break;
        }
      if (matched == nullptr) {
        for (const Identity &key : scan.Spawns) {
          if (key.Id != id || key.Params != params || key.Rotation != rotation) continue;
          bool sameHome = true;
          for (std::size_t axis = 0U; axis < 3U; ++axis)
            sameHome &= home[axis] == std::bit_cast<std::uint32_t>(static_cast<float>(key.Position[axis]));
          // Joining during burn: only a UNIQUE decoded-params+home-rotation
          // discriminator in the ORIGINAL spawn table may recover identity.
          if (!sameHome && actor.Observed.Action != Phase::Burning && actor.Observed.Action != Phase::Breaking) continue;
          matched = &key; ++matches;
        }
      }
      if (matches != 1U) {
        ++scan.Ambiguous;
        if (scan.Unidentified.size() == kMaxPuzzles) return std::nullopt;
        scan.Unidentified.push_back({id, params, {}, rotation});
        address = next; continue;
      }
      actor.Observed.Key = *matched;
      if (!ReadFlag(memory, view, Flag(actor.Observed.Key), actor.Observed.Flag)) return std::nullopt;
      if (scan.Actors.size() == kMaxPuzzles) return std::nullopt;
      scan.Actors.push_back(actor); address = next;
    }
    if (address != 0U) return std::nullopt;
  }
  // Duplicate native instances/spawn records are explicitly ineligible.
  for (const Actor &actor : scan.Actors) {
    const auto equal = [&](const auto &other) { return other.Observed.Key == actor.Observed.Key; };
    if (std::count_if(scan.Actors.begin(), scan.Actors.end(), equal) > 1 ||
        std::count(scan.Spawns.begin(), scan.Spawns.end(), actor.Observed.Key) > 1) ++scan.Ambiguous;
  }
  return scan;
}

class Sync final {
public:
  explicit Sync(const NativeRoomSpawns::Catalog &sources) noexcept : mRoomSpawns(sources) {}

  void Reset() {
    // Keep departure notifications across transition frames without gameplay.
    std::erase_if(mOutgoing, [](const Outbound &out) {
      return out.Bytes.size() < 4U || out.Bytes[3] != static_cast<std::uint8_t>(Kind::Departure);
    });
    if (mView.Gameplay) {
      for (std::uint8_t from = 0U; from < kPeers; ++from)
        if (mPeer[from].Target != 0U)
          Send(from, {Kind::Departure, mView.Location, mLife, mPeer[from].Target, ++mSequence});
    }
    ++mLife; if (mLife == 0U) ++mLife;
    mView = {}; mActors.clear(); mStates.clear(); mPending.clear();
    mFlagSets.clear();
    mFinished.clear();
    for (auto &peer : mPeer) peer = {};
    mLocalContactCount = 0U; mRemoteContactCount = {};
    mRequest = true;
  }
  void PeerLeft(std::uint8_t from) {
    if (from >= kPeers) return;
    mPeer[from] = {};
    mRemoteContactCount[from] = 0U;
    std::erase_if(mPending, [&](const Pending &pending) { return pending.From == from; });
    std::erase_if(mIncoming, [&](const Incoming &incoming) { return incoming.From == from; });
    std::erase_if(mOutgoing, [&](const Outbound &outgoing) { return outgoing.To == from; });
  }
  void RequestSnapshot() noexcept { mRequest = true; }
  bool QueueRemote(std::span<const std::uint8_t> bytes, std::uint8_t from) {
    auto message = Decode(bytes);
    if (!message || from >= kPeers) return false;
    if (mIncoming.size() >= kPeers * 4U) return false;
    mIncoming.push_back({from, std::move(*message)}); return true;
  }
  std::vector<Outbound> TakeOutgoing() { return std::exchange(mOutgoing, {}); }
  std::uint32_t Life() const noexcept { return mLife; }
  std::size_t PendingCount() const noexcept { return mPending.size(); }
  std::uint32_t SwitchMask() const noexcept {
    std::uint32_t mask = 0U;
    for (const State &state : mStates) {
      const auto flag = Flag(state.Key);
      if (flag < 32U) mask |= 1U << flag;
      if (state.Key.Id == kWeb && ((state.Key.Params >> 12U) & 3U) == 1U) {
        const auto control = (state.Key.Params >> 6U) & 63U;
        if (control < 32U) mask |= 1U << control;
      }
    }
    return mask;
  }
  std::vector<std::uint8_t> TakeFlagSets() { return std::exchange(mFlagSets, {}); }

  bool CaptureSafe() const noexcept { return mContactOverlay.Actor == 0U; }
  template <typename Memory>
  void OnButtonHook(Memory &memory, std::uint32_t pc, std::uint32_t actor, std::uint32_t &result) {
    if (pc == kButtonHookPcs[1]) {
      if (mContactOverlay.Actor != 0U) {
        if (!memory.Write8(mContactOverlay.Actor + 0x1B8U, mContactOverlay.Contact))
          throw std::runtime_error("shared button: native local contact restoration failed");
        mContactOverlay = {};
      }
      return;
    }
    if (pc == kButtonHookPcs[2]) {
      if (mContactOverlay.Actor != 0U && mContactOverlay.Life == mLife) {
        auto &local = LocalInput(mContactOverlay.Key);
        if (result != 0U) local.Contact |= kCutsceneHold;
        result = (result != 0U || (RemoteContact(local.Key) & kCutsceneHold) != 0U) ? 1U : 0U;
      }
      return;
    }
    if (pc != kButtonHookPcs[0] || !mView.Gameplay) return;
    const auto known = std::find_if(mActors.begin(), mActors.end(), [&](const Actor &candidate) {
      return candidate.Address == actor && candidate.Observed.Key.Id == kButton;
    });
    if (known == mActors.end()) return; // deferred init/ambiguous spawn is not a contact source
    if (mContactOverlay.Actor != 0U)
      throw std::runtime_error("shared button: overlapping native update contact scopes");
    std::uint8_t contact = 0U;
    if (!memory.Read8(actor + 0x1B8U, &contact) || !memory.IsWritable(actor + 0x1B8U, 1U))
      throw std::runtime_error("shared button: native contact source unreadable");
    auto &local = LocalInput(known->Observed.Key);
    local.Contact = contact & kBodyContact; // before any remote projection; NEVER a ghost pose
    const auto combined = static_cast<std::uint8_t>(contact | (RemoteContact(local.Key) & kBodyContact));
    mContactOverlay = {actor, mLife, local.Key, contact};
    if (!memory.Write8(actor + 0x1B8U, combined)) {
      mContactOverlay = {};
      throw std::runtime_error("shared button: native contact projection failed");
    }
    // ObjSwitch's own update consumes the combined input and stores its edge
    // history. Its floor-return hook restores local collision input afterwards.
  }

  template <typename Send> void Flush(Send &&send) {
    for (auto it = mOutgoing.begin(); it != mOutgoing.end();)
      if (send(it->To, it->Bytes)) it = mOutgoing.erase(it); else ++it;
  }
  template <typename Memory> Counts Observe(Memory &memory, const View &view) {
    Counts counts;
    if (!(view == mView)) { Reset(); mView = view; }
    if (!view.Gameplay) { mIncoming.clear(); return counts; }
    if (mOutgoing.size() >= kPeers * 16U) { counts.Failed = 1U; return counts; }
    auto scan = ReadActors(memory, mRoomSpawns, view, mActors, std::move(mScan));
    if (!scan) { mActors.clear(); mStates.clear(); mRequest = true; counts.Failed = 1U; return counts; }
    counts.Ambiguous = scan->Ambiguous;
    auto &current = mCurrent;
    current.clear(); current.reserve(scan->Spawns.size());
    for (const Identity &key : scan->Spawns) {
      if (std::count(scan->Spawns.begin(), scan->Spawns.end(), key) != 1) continue;
      const Actor *actor = nullptr; unsigned matches = 0U;
      for (const Actor &candidate : scan->Actors) if (candidate.Observed.Key == key) { actor = &candidate; ++matches; }
      if (matches > 1U || AmbiguousIdentity(*scan, key)) continue;
      State state; state.Key = key;
      if (actor != nullptr) state = actor->Observed;
      else {
        if (key.Id != kWeb || !ReadFlag(memory, view, Flag(key), state.Flag)) continue;
        state.Action = state.Flag ? Phase::Removed : Phase::Absent;
      }
      if (key.Id == kButton) state.Contact = LocalContact(key);
      current.push_back(state);
    }
    // Only an actual native idle->burn action is an ignition event. Timers
    // changing, an LP union, or a floor-break action NEVER produces one.
    auto &changes = mChanges; changes.clear();
    auto &reconciled = mReconciled; reconciled.clear();
    auto &contacts = mContactChanges; contacts.clear();
    for (const State &state : current) {
      const auto old = std::find_if(mStates.begin(), mStates.end(), [&](const State &other) { return other.Key == state.Key; });
      if (old == mStates.end()) continue;
      if (state.Key.Id == kButton && state.Contact != old->Contact) contacts.push_back(state);
      if ((state.Action == Phase::Removed || state.Action == Phase::Absent) &&
          (old->Action == Phase::Burning || old->Action == Phase::Breaking)) CompleteLocal(state.Key);
      if (state.Action == Phase::Intact && (old->Action == Phase::Removed || old->Action == Phase::Absent))
        std::erase(mFinished, state.Key); // an actually observed new native owner
      if (state.Action == old->Action && state.Flag == old->Flag) continue;
      if (state.Action == Phase::Burning && old->Action != Phase::Intact) {
        if (old->Action == Phase::Burning && state.Flag != old->Flag) reconciled.push_back(state);
        continue;
      }
      changes.push_back(state);
    }
    mActors.swap(scan->Actors); mStates.swap(current); mScan = std::move(*scan);
    if (mRequest) { Send(0xFFU, {Kind::Request, view.Location, mLife}); mRequest = false; }
    for (const Incoming &incoming : mIncoming) Receive(incoming);
    mIncoming.clear();
    if (!contacts.empty()) {
      ++mSequence;
      for (std::uint8_t from = 0U; from < kPeers; ++from)
        if (mPeer[from].Target != 0U)
          Send(from, {Kind::Contact, view.Location, mLife, mPeer[from].Target, mSequence}, contacts);
    }
    if (!changes.empty()) {
      ++mSequence;
      for (std::uint8_t from = 0U; from < kPeers; ++from)
        if (mPeer[from].Target != 0U)
          Send(from, {Kind::Transition, view.Location, mLife, mPeer[from].Target, mSequence}, changes);
    }
    if (!reconciled.empty()) {
      ++mSequence;
      for (std::uint8_t from = 0U; from < kPeers; ++from)
        if (mPeer[from].Target != 0U)
          Send(from, {Kind::Snapshot, view.Location, mLife, mPeer[from].Target, mSequence}, reconciled);
    }
    return counts;
  }

  template <typename Memory, typename Native>
  Counts Apply(Memory &memory, bool idle, Native &&native) {
    Counts counts;
    if (mPending.empty()) return counts;
    if (!mView.Gameplay || !idle) { counts.Deferred = static_cast<std::uint32_t>(mPending.size()); return counts; }
    auto scan = ReadActors(memory, mRoomSpawns, mView, mActors, std::move(mScan));
    if (!scan) { counts.Failed = 1U; return counts; }
    counts.Ambiguous = scan->Ambiguous;
    auto &attempted = mAttempted; attempted.clear();
    if (attempted.capacity() == 0U) attempted.reserve(kPeers * kMaxPuzzles * 2U);
    for (auto it = mPending.begin(); it != mPending.end();) {
      const State &state = it->Value;
      if (std::find(attempted.begin(), attempted.end(), state.Key) != attempted.end()) {
        ++counts.Deferred; ++it; continue;
      }
      if (state.Action == Phase::Removed && std::any_of(mPending.begin(), mPending.end(), [&](const Pending &pending) {
            return pending.Value.Key == state.Key && pending.Value.Action == Phase::Burning;
          })) { ++counts.Deferred; ++it; continue; }
      attempted.push_back(state.Key);
      const auto eligible = std::count(scan->Spawns.begin(), scan->Spawns.end(), state.Key);
      const Actor *actor = nullptr; unsigned matches = 0U;
      for (const Actor &candidate : scan->Actors) if (candidate.Observed.Key == state.Key) { actor = &candidate; ++matches; }
      if (eligible != 1 || matches > 1U || AmbiguousIdentity(*scan, state.Key)) { ++counts.Ambiguous; ++it; continue; }
      if (actor == nullptr && state.Key.Id == kWeb &&
          std::find(mFinished.begin(), mFinished.end(), state.Key) != mFinished.end() &&
          (state.Action != Phase::Intact || state.Flag)) {
        if (state.Action == Phase::Burning || state.Action == Phase::Intact) {
          // A late start/duplicate cannot recreate a web whose own native
          // burn/break already retired this lifetime. Initial join removal
          // snapshots are NOT such proof and never create this tombstone.
          if (!WriteFlag(memory, mView, Flag(state.Key), state.Flag)) { ++counts.Failed; ++it; continue; }
          if (state.Flag) mFlagSets.push_back(Flag(state.Key));
          for (State &local : mStates) if (local.Key == state.Key) {
            local.Action = state.Flag ? Phase::Removed : Phase::Absent; local.Flag = state.Flag;
          }
          it = mPending.erase(it); ++counts.Applied; continue;
        }
      }
      if (actor == nullptr && state.Key.Id == kWeb && (state.Action == Phase::Burning || state.Action == Phase::Intact)) {
        if (it->Spawned != 0U) { ++counts.Failed; ++it; continue; } // never duplicate a failed/unreadable new owner
        if (!SafeActor(memory, 0U)) { ++counts.Deferred; ++it; continue; }
        bool before = false;
        if (!ReadFlag(memory, mView, Flag(state.Key), before) || !WriteFlag(memory, mView, Flag(state.Key), false, false)) {
          ++counts.Failed; ++it; continue;
        }
        // A join snapshot can set the durable removal bit before Actor_Init.
        // Spawn a NEW native resource owner with verified initialize=1, never
        // rerun Init on an old object. Restore only this bit even on failure.
        const auto spawned = native(NativeRequest{NativeOp::Spawn, 0U, mView.Play, state.Key});
        it->Spawned = spawned;
        const bool restored = WriteFlag(memory, mView, Flag(state.Key), before, false);
        auto fresh = ReadActors(memory, mRoomSpawns, mView, mActors);
        if (!restored || spawned == 0U || !fresh) { ++counts.Failed; ++it; continue; }
        scan = std::move(fresh);
        matches = 0U;
        for (const Actor &candidate : scan->Actors)
          if (candidate.Observed.Key == state.Key) { actor = &candidate; ++matches; }
        if (matches != 1U || actor->Address != spawned || actor->Observed.Action != Phase::Intact) {
          ++counts.Failed; ++it; continue;
        }
        mActors.push_back(*actor); // preserve original spawn before native home mutation
      }
      if (actor == nullptr) {
        if (state.Key.Id == kWeb && state.Action != Phase::Burning && state.Action != Phase::Breaking) {
          if (!WriteFlag(memory, mView, Flag(state.Key), state.Flag)) { ++counts.Failed; ++it; continue; }
          if (state.Flag) mFlagSets.push_back(Flag(state.Key));
          if (state.Action == Phase::Removed && !it->Snapshot) CompleteLocal(state.Key);
          for (State &local : mStates) if (local.Key == state.Key) { local.Action = state.Action; local.Flag = state.Flag; }
          it = mPending.erase(it); ++counts.Applied;
        } else { ++counts.Deferred; ++it; }
        continue;
      }
      if (!SafeActor(memory, actor->Address)) { ++counts.Deferred; ++it; continue; }
      if (std::none_of(mActors.begin(), mActors.end(), [&](const Actor &known) { return known.Address == actor->Address; }))
        mActors.push_back(*actor);
      bool ok = true;
      if (state.Key.Id == kWeb) {
        const bool floor = ((state.Key.Params >> 12U) & 3U) == 0U;
        if (state.Action == Phase::Burning) {
          if (actor->Observed.Action == Phase::Intact) {
            // Only origin is copied; native init owns timer/flag/action/camera.
            std::array<std::uint32_t, 3> before{};
            ok = WriteOrigin(memory, actor->Address, state.Origin, before);
            if (ok) {
              it->InitAttempted = true;
              ok = native(NativeRequest{floor ? NativeOp::BurnFloor : NativeOp::BurnWall, actor->Address, mView.Play});
              if (!ok) {
                std::uint32_t after = 0U;
                if (memory.Read32(actor->Address + kAction, &after) && after == (floor ? kFloorIdle : kWallIdle))
                  RestoreOrigin(memory, actor->Address, before);
              }
            }
            std::uint32_t action = 0U; std::uint8_t timer = 0U;
            ok = ok && memory.Read32(actor->Address + kAction, &action) && action == (floor ? kFloorBurn : kWallBurn) &&
                 memory.Read8(actor->Address + 0x2C6U, &timer) && timer == 45U;
          }
          // Newly started snapshot consumers join the remaining phase. Never
          // increase a timer on a retry after the native guest resumed.
          if (ok && it->Snapshot && it->InitAttempted) {
            std::uint8_t timer = 0U;
            ok = memory.Read8(actor->Address + 0x2C6U, &timer);
            const auto remaining = std::min(timer, state.Timer);
            if (ok) ok = memory.Write8(actor->Address + 0x2C6U, remaining) &&
                memory.Read8(actor->Address + 0x2C6U, &timer) && timer == remaining;
          } else if (actor->Observed.Action == Phase::Breaking) { ++counts.Deferred; ++it; continue; }
          if (ok) ok = WriteFlag(memory, mView, Flag(state.Key), state.Flag);
        } else if (state.Action == Phase::Removed) {
          // An in-flight native burn MUST finish itself, even if a later
          // completion/snapshot arrives before this guest's 45 updates finish.
          if (actor->Observed.Action == Phase::Burning || actor->Observed.Action == Phase::Breaking) {
            ++counts.Deferred; ++it; continue;
          }
          ok = WriteFlag(memory, mView, Flag(state.Key), true) &&
               native(NativeRequest{NativeOp::Kill, actor->Address, mView.Play});
          std::uint32_t update = 1U, draw = 1U;
          ok = ok && memory.Read32(actor->Address + LanActors::kActorUpdate, &update) && update == 0U &&
               memory.Read32(actor->Address + LanActors::kActorDraw, &draw) && draw == 0U;
        } else if (state.Action == Phase::Intact || state.Action == Phase::Absent) {
          // Reset the flag, never resurrect/re-init a live resource owner.
          // Native room entry spawns intact webs when the reset is applicable.
          ok = WriteFlag(memory, mView, Flag(state.Key), state.Flag);
        } // Physical floor Breaking is observable, but not remotely simulated.
      } else {
        ok = WriteFlag(memory, mView, Flag(state.Key), state.Flag);
        const bool pressed = state.Action == Phase::Pressed;
        if (ok && pressed && (actor->Action == kButtonUp || actor->Action == kButtonRelease)) {
          it->InitAttempted = true;
          ok = native(NativeRequest{NativeOp::Press, actor->Address, mView.Play, state.Key});
        }
        else if (ok && !pressed && (actor->Action == kButtonPress || actor->Action == kButtonDown))
          ok = native(NativeRequest{NativeOp::Release, actor->Address, mView.Play, state.Key});
        std::uint32_t action = 0U;
        ok = ok && memory.Read32(actor->Address + kAction, &action) &&
             (pressed ? action == kButtonPress || action == kButtonDown : action == kButtonRelease || action == kButtonUp);
        if (ok && pressed && it->InitAttempted) {
          // A timed down button may legitimately have a clear flag after water
          // resets. Joining it must not start a fresh 45-update water trigger.
          std::uint16_t timer = 0U;
          ok = memory.Read16(actor->Address + 0x1C4U, &timer) &&
               memory.Write16(actor->Address + 0x1C4U, std::min<std::uint16_t>(timer, state.Timer)) &&
               WriteFlag(memory, mView, Flag(state.Key), state.Flag);
          if (ok && it->Snapshot)
            ok = memory.Write16(actor->Address + 0x1C0U, state.Grace);
        }
      }
      if (!ok) { ++counts.Failed; ++it; continue; }
      // Suppress echoes of our own native application, retaining original key.
      if (state.Flag && state.Action != Phase::Breaking) mFlagSets.push_back(Flag(state.Key));
      if (state.Action == Phase::Removed && !it->Snapshot) CompleteLocal(state.Key);
      if (state.Key.Id == kWeb && state.Action == Phase::Intact && !state.Flag) std::erase(mFinished, state.Key);
      for (State &local : mStates) if (local.Key == state.Key) {
        if (state.Key.Id == kButton) local.Action = state.Action;
        else if (state.Action == Phase::Intact || state.Action == Phase::Absent || state.Action == Phase::Breaking)
          local.Action = actor->Observed.Action;
        else local.Action = state.Action;
        if (local.Action == Phase::Burning) {
          const auto timer = actor->Observed.Action == Phase::Burning ? actor->Observed.Timer : std::uint8_t{45U};
          local.Timer = it->Snapshot && it->InitAttempted ? std::min(timer, state.Timer) : timer;
          local.Origin = it->InitAttempted ? state.Origin : actor->Observed.Origin;
        }
        local.Flag = state.Flag;
      }
      it = mPending.erase(it); ++counts.Applied;
    }
    mScan = std::move(*scan);
    return counts;
  }

private:
  struct Peer { std::uint32_t Target = 0U, Source = 0U, Sequence = 0U; };
  struct Incoming { std::uint8_t From; Message Value; };
  struct ContactInput { Identity Key; std::uint8_t Contact = 0U; };
  struct ContactOverlay {
    std::uint32_t Actor = 0U, Life = 0U;
    Identity Key;
    std::uint8_t Contact = 0U;
  };
  ContactInput &LocalInput(const Identity &key) {
    for (std::size_t index = 0U; index < mLocalContactCount; ++index)
      if (mLocalContacts[index].Key == key) return mLocalContacts[index];
    if (mLocalContactCount == kMaxPuzzles)
      throw std::runtime_error("shared button: native contact source capacity exceeded");
    auto &entry = mLocalContacts[mLocalContactCount++]; entry = {key, 0U}; return entry;
  }
  std::uint8_t LocalContact(const Identity &key) const noexcept {
    for (std::size_t index = 0U; index < mLocalContactCount; ++index)
      if (mLocalContacts[index].Key == key) return mLocalContacts[index].Contact;
    return 0U;
  }
  std::uint8_t RemoteContact(const Identity &key) const noexcept {
    std::uint8_t contact = 0U;
    for (std::size_t from = 0U; from < kPeers; ++from)
      for (std::size_t index = 0U; index < mRemoteContactCount[from]; ++index)
        if (mRemoteContacts[from][index].Key == key) contact |= mRemoteContacts[from][index].Contact;
    return contact;
  }
  void RememberContact(std::uint8_t from, const State &state) {
    auto &count = mRemoteContactCount[from];
    for (std::size_t index = 0U; index < count; ++index)
      if (mRemoteContacts[from][index].Key == state.Key) {
        mRemoteContacts[from][index].Contact = state.Contact; return;
      }
    if (count == kMaxPuzzles)
      throw std::runtime_error("shared button: peer contact source capacity exceeded");
    mRemoteContacts[from][count++] = {state.Key, state.Contact};
  }
  struct Pending { std::uint8_t From; State Value; bool Snapshot; bool InitAttempted = false; std::uint32_t Spawned = 0U; };
  void Send(std::uint8_t to, const Message &message, std::span<const State> states = {}) {
    mOutgoing.push_back({to, Encode(message, states)});
  }
  void Receive(const Incoming &incoming) {
    const Message &message = incoming.Value; Peer &peer = mPeer[incoming.From];
    if (!(message.Location == mView.Location)) {
      if (message.Type == Kind::Request && message.SourceLife > peer.Source) {
        mRemoteContactCount[incoming.From] = 0U;
        std::erase_if(mPending, [&](const Pending &pending) { return pending.From == incoming.From; });
      }
      return;
    }
    if (message.Type == Kind::Request) {
      if (peer.Target != 0U && message.SourceLife < peer.Target) return;
      peer.Target = message.SourceLife;
      if (peer.Source != 0U && message.SourceLife > peer.Source) {
        std::erase_if(mPending, [&](const Pending &pending) { return pending.From == incoming.From; });
        mRemoteContactCount[incoming.From] = 0U;
        peer.Source = 0U; peer.Sequence = 0U; mRequest = true;
      }
      Send(incoming.From, {Kind::Snapshot, mView.Location, mLife, peer.Target, ++mSequence}, mStates);
      return;
    }
    if (message.TargetLife != mLife || message.SourceLife < peer.Target ||
        (peer.Source != 0U && message.SourceLife < peer.Source)) return;
    if ((message.Type == Kind::Transition || message.Type == Kind::Contact) && message.SourceLife != peer.Source) {
      mRequest = true; return;
    }
    if (message.SourceLife == peer.Source && message.Sequence <= peer.Sequence) return;
    if (mPending.size() + message.States.size() > kPeers * kMaxPuzzles * 2U) { mRequest = true; return; }
    if (message.SourceLife != peer.Source || message.Type == Kind::Departure) {
      mRemoteContactCount[incoming.From] = 0U;
      std::erase_if(mPending, [&](const Pending &pending) { return pending.From == incoming.From; });
    }
    peer.Source = message.SourceLife; peer.Sequence = message.Sequence;
    if (message.Type == Kind::Departure) return;
    for (const State &state : message.States) {
      if (state.Key.Id == kButton) RememberContact(incoming.From, state);
      if (message.Type == Kind::Contact) continue;
      // Edge/held floor transitions are native responses to the combined
      // contacts, not last-writer-wins claims about another player's occupancy.
      if (state.Key.Id == kButton && (state.Key.Params & 7U) == 0U &&
          ((state.Key.Params & 0x7FU) >> 4U) != 0U && message.Type != Kind::Snapshot) continue;
      // Per-key pending consumer lifecycle. A completion cannot overwrite an
      // unapplied ignition; it waits behind it. Reset supersedes older work.
      const auto same = [&](const Pending &pending) { return pending.From == incoming.From && pending.Value.Key == state.Key; };
      if (message.Type == Kind::Snapshot && state.Action == Phase::Burning) {
        auto ignition = std::find_if(mPending.begin(), mPending.end(), [&](const Pending &pending) {
          return same(pending) && pending.Value.Action == Phase::Burning && !pending.Snapshot;
        });
        if (ignition != mPending.end()) { ignition->Value.Flag = state.Flag; continue; }
      }
      if (state.Action == Phase::Removed) {
        if (std::any_of(mPending.begin(), mPending.end(), [&](const Pending &pending) {
              return same(pending) && pending.Value.Action == Phase::Removed;
            })) continue;
      } else std::erase_if(mPending, same);
      mPending.push_back({incoming.From, state, message.Type == Kind::Snapshot});
    }
  }
  template <typename Memory> bool SafeActor(Memory &memory, std::uint32_t actor) const {
    std::uint32_t player = 0U, update = 0U; std::uint16_t id = 1U, health = 0U;
    if (!memory.Read16(LanProgress::kSaveContext + 0x44U, &health) || health == 0U ||
        !memory.Read32(mView.Play + 0x20ACU, &player) || player == 0U || !memory.Read16(player, &id) || id != 0U ||
        !memory.Read32(player + LanActors::kActorUpdate, &update) || update == 0U) return false;
    for (const auto offset : std::array<std::uint32_t, 3>{0x16F8U, 0x172CU, 0x1740U}) {
      std::uint32_t reference = 0U;
      if (!memory.Read32(player + offset, &reference) || (actor != 0U && reference == actor)) return false;
    }
    return true;
  }
  template <typename Memory>
  static void RestoreOrigin(Memory &memory, std::uint32_t actor, const std::array<std::uint32_t, 3> &origin) {
    for (std::uint32_t axis = 0U; axis < 3U; ++axis)
      memory.Write32(actor + LanActors::kActorHomePosition + 4U * axis, origin[axis]);
  }
  template <typename Memory>
  static bool WriteOrigin(Memory &memory, std::uint32_t actor, const std::array<std::uint32_t, 3> &origin,
                          std::array<std::uint32_t, 3> &before) {
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      const auto address = actor + LanActors::kActorHomePosition + 4U * axis;
      if (!memory.IsWritable(address, 4U) || !memory.Read32(address, &before[axis])) return false;
    }
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      const auto address = actor + LanActors::kActorHomePosition + 4U * axis;
      std::uint32_t actual = 0U;
      if (!memory.Write32(address, origin[axis]) || !memory.Read32(address, &actual) || actual != origin[axis]) {
        RestoreOrigin(memory, actor, before); return false;
      }
    }
    return true;
  }
  const NativeRoomSpawns::Catalog &mRoomSpawns;
  std::array<ContactInput, kMaxPuzzles> mLocalContacts{};
  std::array<std::array<ContactInput, kMaxPuzzles>, kPeers> mRemoteContacts{};
  std::size_t mLocalContactCount = 0U;
  std::array<std::size_t, kPeers> mRemoteContactCount{};
  ContactOverlay mContactOverlay;
  View mView;
  std::uint32_t mLife = 1U, mSequence = 0U;
  bool mRequest = true;
  std::array<Peer, kPeers> mPeer{};
  std::vector<Actor> mActors;
  std::vector<State> mStates;
  std::vector<Pending> mPending;
  std::vector<Incoming> mIncoming;
  std::vector<Outbound> mOutgoing;
  std::vector<std::uint8_t> mFlagSets;
  Scan mScan;
  std::vector<State> mCurrent, mChanges, mReconciled, mContactChanges;
  std::vector<Identity> mAttempted, mFinished;
  void CompleteLocal(const Identity &key) {
    if (std::find(mFinished.begin(), mFinished.end(), key) != mFinished.end()) return;
    if (mFinished.capacity() == 0U) mFinished.reserve(kMaxPuzzles);
    mFinished.push_back(key);
  }
};

} // namespace Oot3dNativeGame::LanPuzzles
