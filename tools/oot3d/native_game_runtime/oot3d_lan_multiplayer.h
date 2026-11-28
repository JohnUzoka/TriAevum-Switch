#pragma once

// LAN multiplayer (L3+R3 > Game > Multiplayer): players on one Wi-Fi find a
// host (any Switch or PC build of the port), join it, share progress
// (oot3d_lan_progress.h) and see each other as Link ghosts
// (oot3d_link_ghost.h). The session layer is oot3d_lan_session.h; this class
// owns it, runs it once per guest refresh from the window's frame loop
// (Tick, guest stopped) and takes the panel's commands from its own thread.

#include "oot3d_lan_progress.h"
#include "oot3d_lan_session.h"
#include "oot3d_lan_socket.h"
#include "oot3d_link_ghost.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

class NativeA32Process;

inline constexpr const char *kLanNameConfigName = "lan_name";
inline constexpr const char *kLanLastHostConfigName = "lan_last_host";

class LanMultiplayer final {
public:
  struct Status {
    Lan::SessionState State = Lan::SessionState::Idle;
    std::vector<Lan::PlayerInfo> Players;
    std::vector<Lan::SessionInfo> Sessions;
    bool Browsing = false;
    std::uint16_t Port = 0U;
    std::uint8_t LocalPlayer = Lan::kNoPlayer;
    std::string Name;
    std::string LastHost;
    // The last session event a player should read (joined, refused, lost).
    std::string Message;
    std::uint64_t ProgressSent = 0U, ProgressReceived = 0U, ItemsGiven = 0U;
    std::size_t ProgressQueued = 0U;
    std::uint8_t GhostsShown = 0U;
  };

  explicit LanMultiplayer(std::filesystem::path config);
  ~LanMultiplayer();
  LanMultiplayer(const LanMultiplayer &) = delete;
  LanMultiplayer &operator=(const LanMultiplayer &) = delete;

  // Panel thread.
  void RequestHost();
  void RequestBrowse(bool browse);
  void RequestJoin(std::string address);
  void RequestLeave();
  void SetName(std::string name);
  Status Snapshot() const;

  // Window frame loop, between guest refreshes.
  void Tick(NativeA32Process &process);
  // A savestate replaced guest memory: progress takes it as the new baseline.
  void OnSavestateLoaded();
  // The ghost runtime, once the window has made it (before the first Tick).
  void AttachGhosts(LinkGhostRuntime *ghosts) noexcept { mGhosts = ghosts; }

private:
  enum class Command : std::uint8_t { Host, BrowseOn, BrowseOff, Join, Leave };
  struct PendingCommand {
    Command Kind;
    std::string Address;
  };
  void RunCommand(const PendingCommand &command);
  void HandleEvents(const std::vector<Lan::Event> &events);
  void SyncProgress(NativeA32Process &process);
  void SyncGhosts(NativeA32Process &process);
  void PublishStatus();
  void SetMessage(std::string message);
  bool EnsureSession();

  std::filesystem::path mConfig;
  LinkGhostRuntime *mGhosts = nullptr;

  // Game thread only.
  std::unique_ptr<Lan::Transport> mTransport;
  std::unique_ptr<Lan::Session> mSession;
  LanProgress::ProgressSync mProgress;
  std::array<std::optional<LinkGhostPose>, Lan::kMaxPlayers> mRemotePoses{};
  // Ticks since each pose arrived: a player who stopped sending (title, file
  // select, a cutscene) is hidden after kLanPoseStaleTicks.
  std::array<std::uint32_t, Lan::kMaxPlayers> mRemotePoseAge{};
  std::uint64_t mProgressSent = 0U, mProgressReceived = 0U, mItemsGiven = 0U;
  std::uint8_t mGhostsShown = 0U;

  // Shared with the panel.
  mutable std::mutex mMutex;
  std::vector<PendingCommand> mCommands;
  std::string mName;
  std::string mLastHost;
  Status mStatus;
};

// The game log line of a session change (also the panel's message).
std::string DescribeLanDisconnect(Lan::DisconnectReason reason);

} // namespace Oot3dNativeGame
