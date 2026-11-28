// LAN multiplayer lobby: what the Multiplayer panel's one-press flow decides,
// with no I/O (host-tested in oot3d_lan_session_tests).
//
// - The search runs while the panel shows (KeepSearching at each draw) and
//   stops kSearchLeaseMs after it was last drawn, or when a game starts.
// - "Play together" joins the best game found (PickSession); when none shows
//   up within kPlayTogetherSettleMs of searching (one full subnet sweep and a
//   second of beacons) plus a per-press jitter, it hosts. The jitter (under
//   kPlayTogetherJitterMs) keeps two players who press at once from both
//   hosting: the later one finds the earlier one's game first.
// - Remembered hosts (config/lan_known_hosts, one a.b.c.d per line, newest
//   first) are probed by every search, also across networks a sweep misses.
#pragma once

#include "oot3d_lan_session.h"
#include "oot3d_lan_socket.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::Lan {

inline constexpr std::uint32_t kSearchLeaseMs = 2000;
inline constexpr std::uint32_t kPlayTogetherSettleMs = 2500;
inline constexpr std::uint32_t kPlayTogetherJitterMs = 1500;
// After Play together hosts, it keeps searching this long (a subnet sweep
// and then some) while nobody has joined: if another host who pressed at the
// same moment shows up, the newer game (higher session id) leaves and joins
// the older one.
inline constexpr std::uint32_t kPlayTogetherMergeMs = 12000;

// The game Play together joins: compatible and not full, the most players
// first, then the first listed. nullptr when none.
const SessionInfo *PickSession(std::span<const SessionInfo> sessions);

// Moves (or adds) `ip` to the front; at most kMaxKnownHosts.
void RememberHost(std::vector<std::uint32_t> &hosts, std::uint32_t ip);
std::vector<std::uint32_t> ParseKnownHosts(std::string_view text);
std::string FormatKnownHosts(std::span<const std::uint32_t> hosts);

class Lobby {
public:
  enum class ActionType : std::uint8_t {
    None,
    StartSearch, // StartBrowsing (with the remembered hosts)
    StopSearch,
    Join,   // Target
    Host,
    Rejoin, // Leave the game hosted, then Join Target
  };
  struct Action {
    ActionType Type = ActionType::None;
    Address Target;
  };
  // The session as it is this tick.
  struct View {
    SessionState State = SessionState::Idle;
    bool Browsing = false;
    std::span<const SessionInfo> Sessions;
    std::uint32_t SessionId = 0; // hosting
    std::size_t Players = 0;
  };

  // The panel drew this frame.
  void KeepSearching(std::uint64_t nowMs) { mLeaseMs = nowMs; }
  // `jitterMs` (random per press; taken modulo kPlayTogetherJitterMs)
  // lengthens the wait before hosting.
  void RequestPlayTogether(std::uint64_t nowMs, std::uint32_t jitterMs) {
    mPlayTogetherMs = nowMs;
    mSettleMs = kPlayTogetherSettleMs + jitterMs % kPlayTogetherJitterMs;
    mLeaseMs = nowMs;
  }
  void CancelPlayTogether() { mPlayTogetherMs.reset(); }
  bool PlayTogetherPending() const { return mPlayTogetherMs.has_value(); }

  // Once per game tick; the caller carries out the action.
  Action Update(std::uint64_t nowMs, const View &view);

private:
  std::optional<std::uint64_t> mLeaseMs;
  std::optional<std::uint64_t> mPlayTogetherMs;
  std::optional<std::uint64_t> mSearchStartMs;
  std::optional<std::uint64_t> mMergeUntilMs;
  std::uint32_t mSettleMs = kPlayTogetherSettleMs;
};

} // namespace Oot3dNativeGame::Lan
