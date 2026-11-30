#pragma once

// LAN multiplayer (L3+R3 > Game > Multiplayer): players on one Wi-Fi find a
// host (any Switch or PC build of the port), join it, share progress
// (oot3d_lan_progress.h) and see each other as Link ghosts
// (oot3d_link_ghost.h). The session layer is oot3d_lan_session.h, the
// panel's search and Play together oot3d_lan_lobby.h; this class owns them,
// runs them once per guest refresh from the window's frame loop (Tick, guest
// stopped) and takes the panel's commands from its own thread.

#include "oot3d_lan_lobby.h"
#include "oot3d_lan_overlay.h"
#include "oot3d_lan_progress.h"
#include "oot3d_lan_session.h"
#include "oot3d_lan_socket.h"
#include "oot3d_link_ghost.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

class NativeA32Memory;
class NativeA32Process;

// The camera the names over the ghosts are projected with (play + 0x5BB4):
// gameplay's, none outside gameplay or while the pause (its pages, maps and
// save menu) or the Game Over menu is up: those are drawn over the frozen
// scene, whose camera still projects the ghosts (split screen showed "P1"
// on player 2's map and gear pages, int.2).
std::optional<LanOverlay::Matrix> ReadLanTagCamera(NativeA32Memory &memory);

inline constexpr const char *kLanNameConfigName = "lan_name";
// The address last typed in "Join by address" (a.b.c.d:port).
inline constexpr const char *kLanLastHostConfigName = "lan_last_host";
// Hosts played with, newest first (oot3d_lan_lobby.h): every search probes them.
inline constexpr const char *kLanKnownHostsConfigName = "lan_known_hosts";

class LanMultiplayer final {
public:
  struct Status {
    Lan::SessionState State = Lan::SessionState::Idle;
    std::vector<Lan::PlayerInfo> Players;
    std::vector<Lan::SessionInfo> Sessions;
    bool Browsing = false;
    bool PlayTogetherPending = false;
    std::uint16_t Port = 0U;
    std::uint8_t LocalPlayer = Lan::kNoPlayer;
    std::string Name;
    std::string LastHost;
    // The last session event a player should read (joined, refused, lost).
    std::string Message;
    std::uint64_t ProgressSent = 0U, ProgressReceived = 0U, ItemsGiven = 0U;
    std::size_t ProgressQueued = 0U;
    std::uint32_t ChestsOpened = 0U, ItemsRemoved = 0U, DoorsUnlocked = 0U;
    std::uint8_t GhostsShown = 0U;
    // Split screen's in-process link (Link): Wi-Fi play is off meanwhile.
    bool Linked = false;
  };

  // Reads the Wi-Fi settings in `config` (name, last and known hosts) and,
  // without a name, the console's nickname.
  explicit LanMultiplayer(std::filesystem::path config);
  // Split screen's player 2: linked (Link) as `name` joining `host` from the
  // start, for its whole life (Unlink does nothing). It never plays over
  // Wi-Fi, so nothing is read: no SD card, no system call. It is made on
  // player 1's game thread at the join, where reading those files waited
  // behind the log writers' SD writes (the join's link step took ~40 ms).
  static std::unique_ptr<LanMultiplayer> CreateLinked(std::unique_ptr<Lan::Transport> transport,
                                                      Lan::Address host, std::string name);
  ~LanMultiplayer();
  LanMultiplayer(const LanMultiplayer &) = delete;
  LanMultiplayer &operator=(const LanMultiplayer &) = delete;

  // Panel thread.
  // The panel is showing: search the network (stops ~2 s after the last call).
  void KeepSearching();
  // Join the game found, else host (oot3d_lan_lobby.h); Cancel stops waiting.
  void RequestPlayTogether();
  void CancelPlayTogether();
  void RequestHost();
  void RequestJoin(std::string address);
  void RequestLeave();
  void SetName(std::string name);
  Status Snapshot() const;

  // What the window draws over the game (oot3d_lan_overlay.h): the names
  // over the ghosts shown this frame, with the camera that projects them
  // (none outside gameplay), and the activity feed.
  struct Overlay {
    bool Camera = false;
    LanOverlay::Matrix ViewProjection{};
    std::vector<LanOverlay::Tag> Tags;
    std::vector<LanOverlay::FeedLine> Feed;
  };
  // Any thread.
  Overlay OverlaySnapshot();

  // Split screen (both games in this process): the session runs over
  // `transport` (one side of Lan::CreateInProcessLink) instead of the
  // network, as `name`: hosting (`host` empty) or joining `host`, and again
  // a second after it ends. Any session before (Wi-Fi) is left first. The
  // panel's commands and searches are then ignored and no host is
  // remembered. Window frame loop's thread (or before the first Tick).
  void Link(std::unique_ptr<Lan::Transport> transport, std::optional<Lan::Address> host, std::string name);
  // Player 2 left: the linked session is left (its leave sent) and closed,
  // and Wi-Fi play is back (not on CreateLinked's). Window frame loop's
  // thread.
  void Unlink();

  // Window frame loop, between guest refreshes.
  void Tick(NativeA32Process &process);
  // A savestate replaced guest memory: progress takes it as the new baseline.
  void OnSavestateLoaded();
  // The ghost runtime, once the window has made it (before the first Tick).
  void AttachGhosts(LinkGhostRuntime *ghosts) noexcept { mGhosts = ghosts; }

private:
  LanMultiplayer() = default; // CreateLinked
  enum class Command : std::uint8_t { Host, Join, Leave };
  struct PendingCommand {
    Command Kind;
    std::string Address;
  };
  void RunCommand(const PendingCommand &command);
  void RunLobby(std::uint64_t nowMs);
  // Split screen: (re)hosts or (re)joins the in-process link while Idle.
  void RunLink(std::uint64_t nowMs);
  // Leaves the session (if any), then closes it and its transport, and
  // forgets the progress baseline and the ghosts' poses.
  void EndSession();
  void HandleEvents(const std::vector<Lan::Event> &events);
  void RememberPlayer(std::uint8_t player);
  void SyncProgress(NativeA32Process &process);
  void SyncGhosts(NativeA32Process &process);
  // The overlay's camera and tags of this frame.
  void UpdateTags(NativeA32Process &process);
  void PublishStatus();
  void SetMessage(std::string message);
  // A line in the activity feed (and the game log).
  void PushFeed(std::string text);
  std::string PlayerName(std::uint8_t player) const;
  bool EnsureSession();

  std::filesystem::path mConfig;
  LinkGhostRuntime *mGhosts = nullptr;

  // Game thread only.
  std::unique_ptr<Lan::Transport> mTransport;
  std::unique_ptr<Lan::Session> mSession;
  LanProgress::ProgressSync mProgress;
  std::vector<std::uint32_t> mKnownHosts;
  std::array<std::optional<LinkGhostPose>, Lan::kMaxPlayers> mRemotePoses{};
  // Ticks since each pose arrived: a player who stopped sending (title, file
  // select, a cutscene) is hidden after kLanPoseStaleTicks.
  std::array<std::uint32_t, Lan::kMaxPlayers> mRemotePoseAge{};
  std::uint64_t mProgressSent = 0U, mProgressReceived = 0U, mItemsGiven = 0U;
  std::uint32_t mChestsOpened = 0U, mItemsRemoved = 0U, mDoorsUnlocked = 0U;
  std::uint8_t mGhostsShown = 0U;
  // Split screen (Link): the in-process session, its host (none: this side
  // hosts), its name and when Idle may next try again.
  bool mLinked = false;
  // CreateLinked's: no Wi-Fi settings were read, so it stays linked.
  bool mLinkOnly = false;
  std::optional<Lan::Address> mLinkHost;
  std::string mLinkName;
  std::uint64_t mLinkRetryMs = 0U;
  // The linked session's time: a pause of both games (the shared settings
  // menu) is not counted, so neither side times the other out.
  Lan::LinkPauseClock mLinkClock;

  // Shared with the panel.
  mutable std::mutex mMutex;
  std::vector<PendingCommand> mCommands;
  Lan::Lobby mLobby;
  std::string mName;
  std::string mLastHost;
  Status mStatus;
  LanOverlay::Feed mFeed;
  Overlay mOverlay; // Camera and Tags; the feed is taken at each snapshot
};

// The game log line of a session change (also the panel's message).
std::string DescribeLanDisconnect(Lan::DisconnectReason reason);

} // namespace Oot3dNativeGame
