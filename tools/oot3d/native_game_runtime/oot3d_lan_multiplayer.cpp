#include "oot3d_lan_multiplayer.h"

#include "oot3d_game_log.h"
#include "oot3d_native_a32_process.h"
#include "oot3d_native_area.h"
#include "oot3d_native_a32_window_guest_pcs.h"

#include <array>
#include <fstream>
#include <system_error>
#include <utility>

#if defined(__SWITCH__)
#include <switch.h>
#endif

namespace Oot3dNativeGame {
namespace {

using Oot3dA32Window::kNativeGameMode;
using Oot3dA32Window::kTopScreenDirectCallReturn;
using Oot3dA32Window::kTopScreenPauseState;

constexpr std::uint32_t kGameplayInCsMode = 0x0037577CU; // (play): nonzero in a cutscene
constexpr std::uint32_t kPlayTransitionTrigger = 0x5C2DU; // u8, nonzero while a transition starts
constexpr std::uint32_t kPlayNextEntrance = 0x5C32U;      // s16, negative when none is pending
// Half a second of game frames without a pose hides that player's ghost.
constexpr std::uint32_t kLanPoseStaleTicks = 15U;
constexpr std::uint8_t kLanPlayersMax = 4U;

std::string ReadConfigLine(const std::filesystem::path &path) {
  std::ifstream file(path);
  std::string line;
  if (file) std::getline(file, line);
  while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();
  return line;
}

void WriteConfigLine(const std::filesystem::path &config, const char *name, const std::string &value) {
  std::error_code error;
  std::filesystem::create_directories(config, error);
  std::ofstream file(config / name, std::ios::trunc);
  if (file) file << value << '\n';
}

// The console's nickname (System Settings), or "Player".
std::string DefaultName() {
#if defined(__SWITCH__)
  std::string name;
  if (R_SUCCEEDED(setsysInitialize())) {
    SetSysDeviceNickName nickname{};
    if (R_SUCCEEDED(setsysGetDeviceNickname(&nickname))) name = nickname.nickname;
    setsysExit();
  }
  if (!name.empty()) return name;
#endif
  return "Player";
}

bool IsProgressMessage(std::span<const std::uint8_t> bytes) {
  return bytes.size() >= 2U && bytes[0] == 'L' && bytes[1] == 'P';
}

} // namespace

std::string DescribeLanDisconnect(Lan::DisconnectReason reason) {
  switch (reason) {
  case Lan::DisconnectReason::Left: return "left the session";
  case Lan::DisconnectReason::HostLeft: return "the host ended the session";
  case Lan::DisconnectReason::TimedOut: return "lost the connection (no answer for 5 s)";
  case Lan::DisconnectReason::NoAnswer: return "no host answered at that address";
  case Lan::DisconnectReason::Full: return "the session is full";
  case Lan::DisconnectReason::VersionMismatch: return "the host runs another version of the game";
  case Lan::DisconnectReason::BadRequest: return "the host refused the request";
  }
  return "disconnected";
}

LanMultiplayer::LanMultiplayer(std::filesystem::path config) : mConfig(std::move(config)) {
  mName = ReadConfigLine(mConfig / kLanNameConfigName);
  if (mName.empty()) mName = DefaultName();
  mLastHost = ReadConfigLine(mConfig / kLanLastHostConfigName);
  mStatus.Name = mName;
  mStatus.LastHost = mLastHost;
}

LanMultiplayer::~LanMultiplayer() {
  if (mSession && mSession->State() != Lan::SessionState::Idle) {
    mSession->Leave();
    mSession->Poll();
  }
}

void LanMultiplayer::RequestHost() {
  std::lock_guard lock(mMutex);
  mCommands.push_back({Command::Host, {}});
}

void LanMultiplayer::RequestBrowse(bool browse) {
  std::lock_guard lock(mMutex);
  mCommands.push_back({browse ? Command::BrowseOn : Command::BrowseOff, {}});
}

void LanMultiplayer::RequestJoin(std::string address) {
  std::lock_guard lock(mMutex);
  mCommands.push_back({Command::Join, std::move(address)});
}

void LanMultiplayer::RequestLeave() {
  std::lock_guard lock(mMutex);
  mCommands.push_back({Command::Leave, {}});
}

void LanMultiplayer::SetName(std::string name) {
  std::lock_guard lock(mMutex);
  mName = std::move(name);
  mStatus.Name = mName;
  WriteConfigLine(mConfig, kLanNameConfigName, mName);
}

LanMultiplayer::Status LanMultiplayer::Snapshot() const {
  std::lock_guard lock(mMutex);
  return mStatus;
}

void LanMultiplayer::SetMessage(std::string message) {
  WriteGameLog("multiplayer: " + message);
  std::lock_guard lock(mMutex);
  mStatus.Message = std::move(message);
}

bool LanMultiplayer::EnsureSession() {
  if (!mTransport) mTransport = Lan::CreateUdpTransport();
  if (!mTransport) return false;
  if (!mSession) mSession = std::make_unique<Lan::Session>(*mTransport);
  return true;
}

void LanMultiplayer::RunCommand(const PendingCommand &command) {
  std::string name;
  {
    std::lock_guard lock(mMutex);
    name = mName;
  }
  const bool inSession = mSession && mSession->State() != Lan::SessionState::Idle;
  switch (command.Kind) {
  case Command::Host:
    if (inSession || !EnsureSession()) return;
    mSession->StopBrowsing();
    if (mSession->Host(name, kLanPlayersMax))
      SetMessage("hosting on port " + std::to_string(mSession->LocalPort()) + " as " + mSession->LocalName());
    else
      SetMessage("could not open a network socket to host");
    return;
  case Command::BrowseOn:
    if (inSession || !EnsureSession()) return;
    if (!mSession->StartBrowsing()) SetMessage("could not listen for sessions on this network");
    return;
  case Command::BrowseOff:
    if (mSession) mSession->StopBrowsing();
    return;
  case Command::Join: {
    if (inSession || !EnsureSession()) return;
    mSession->StopBrowsing();
    if (!mSession->Join(command.Address, name)) {
      SetMessage("not an address: " + command.Address);
      return;
    }
    SetMessage("joining " + command.Address + "...");
    {
      std::lock_guard lock(mMutex);
      mLastHost = command.Address;
      mStatus.LastHost = mLastHost;
    }
    WriteConfigLine(mConfig, kLanLastHostConfigName, command.Address);
    return;
  }
  case Command::Leave:
    if (inSession) mSession->Leave();
    return;
  }
}

void LanMultiplayer::HandleEvents(const std::vector<Lan::Event> &events) {
  for (const Lan::Event &event : events) {
    switch (event.Type) {
    case Lan::EventType::Connected:
      SetMessage("joined as " + event.Name);
      mProgress.RequestSnapshot();
      break;
    case Lan::EventType::PlayerJoined:
      WriteGameLog("multiplayer: " + event.Name + " joined (player " + std::to_string(event.Player + 1) + ")");
      // Every player sends its progress to the newcomer's union.
      mProgress.RequestSnapshot();
      break;
    case Lan::EventType::PlayerLeft:
      WriteGameLog("multiplayer: " + event.Name + (event.Leave == Lan::LeaveReason::TimedOut ? " timed out" : " left"));
      if (event.Player < mRemotePoses.size()) mRemotePoses[event.Player].reset();
      break;
    case Lan::EventType::Message:
      if (event.MessageChannel == Lan::Channel::Reliable) {
        if (IsProgressMessage(event.Bytes) && mProgress.QueueRemote(event.Bytes)) ++mProgressReceived;
      } else if (event.Player < mRemotePoses.size()) {
        if (auto pose = DecodeLinkGhostPose(event.Bytes)) {
          mRemotePoses[event.Player] = *pose;
          mRemotePoseAge[event.Player] = 0U;
        }
      }
      break;
    case Lan::EventType::Disconnected:
      SetMessage(DescribeLanDisconnect(event.Disconnect));
      mRemotePoses = {};
      mProgress.Reset();
      break;
    case Lan::EventType::SessionListChanged:
      break;
    }
  }
}

void LanMultiplayer::SyncProgress(NativeA32Process &process) {
  auto &memory = process.Memory();
  LanProgress::SceneView view;
  std::uint32_t mode = 1U, play = 0U;
  std::uint8_t type = 0U;
  if (memory.Read32(kNativeGameMode, &mode) && mode == 0U && memory.Read32(kNativeGameStatePointer, &play) &&
      play != 0U && memory.Read8(play + kNativeGameStateTypeOffset, &type) && type == kNativeGameStatePlay) {
    std::uint8_t trigger = 0U;
    std::uint16_t next = 0xFFFFU, scene = 0U;
    if (!memory.Read8(play + kPlayTransitionTrigger, &trigger) || !memory.Read16(play + kPlayNextEntrance, &next) ||
        !memory.Read16(play + LanProgress::kPlaySceneOffset, &scene))
      return;
    // A scene is being left: its flags move to the save; wait for the next.
    if (trigger != 0U || static_cast<std::int16_t>(next) >= 0) return;
    view = {true, play, scene};
  }
  const auto changes = mProgress.Detect(memory, view);
  if (!changes.empty() && mSession->Send(Lan::kAllPlayers, Lan::Channel::Reliable, changes)) ++mProgressSent;
  if (view.Gameplay && mProgress.SnapshotDue()) {
    if (const auto snapshot = mProgress.Snapshot();
        snapshot && mSession->Send(Lan::kAllPlayers, Lan::Channel::Reliable, *snapshot))
      mProgress.SnapshotSent();
  }
  if (!view.Gameplay || mProgress.Queued() == 0U) return;
  std::uint32_t pause = 1U, cutscene = 1U;
  const std::array<std::uint32_t, 1> playArgument{play};
  const bool idle = memory.Read32(kTopScreenPauseState, &pause) && pause == 0U &&
                    process.InvokeFunctionWithResult(kGameplayInCsMode, playArgument, kTopScreenDirectCallReturn,
                                                     &cutscene) &&
                    cutscene == 0U;
  for (const LanProgress::ItemGive &give : mProgress.Apply(memory, view, idle)) {
    const std::array<std::uint32_t, 2> arguments{play, give.Item};
    std::string error;
    if (process.InvokeFunction(LanProgress::kItemGive, arguments, kTopScreenDirectCallReturn, &error))
      ++mItemsGiven;
    else
      WriteGameLog("multiplayer: giving item " + std::to_string(give.Item) + " failed: " + error);
  }
}

void LanMultiplayer::SyncGhosts(NativeA32Process &process) {
  if (mGhosts == nullptr) return;
  if (const auto local = CaptureLinkGhostPose(process.Memory()))
    mSession->Send(Lan::kAllPlayers, Lan::Channel::Unreliable, EncodeLinkGhostPose(*local));
  // Every other player in the session: one whose pose has not arrived (or
  // was lost) keeps a hidden ghost instead of losing it.
  std::vector<LinkGhostRemote> remotes;
  std::uint8_t shown = 0U;
  for (const Lan::PlayerInfo &player : mSession->Players()) {
    if (player.Id == mSession->LocalPlayer() || player.Id >= mRemotePoses.size()) continue;
    if (++mRemotePoseAge[player.Id] > kLanPoseStaleTicks) mRemotePoses[player.Id].reset();
    remotes.push_back({player.Id, mRemotePoses[player.Id]});
    shown += mRemotePoses[player.Id].has_value() ? 1U : 0U;
  }
  mGhosts->SetRemotePoses(remotes);
  mGhostsShown = shown;
}

void LanMultiplayer::Tick(NativeA32Process &process) {
  std::vector<PendingCommand> commands;
  {
    std::lock_guard lock(mMutex);
    commands.swap(mCommands);
  }
  for (const PendingCommand &command : commands) RunCommand(command);
  if (mSession) {
    HandleEvents(mSession->Poll());
    const auto state = mSession->State();
    if (state == Lan::SessionState::Host || state == Lan::SessionState::Client) {
      SyncProgress(process);
      SyncGhosts(process);
    } else if (mGhostsShown != 0U && mGhosts != nullptr) {
      mGhosts->SetRemotePoses({});
      mGhostsShown = 0U;
    }
    // Neither in a session nor browsing: close the sockets (and release the
    // console's socket driver).
    if (state == Lan::SessionState::Idle && !mSession->Browsing()) {
      mSession.reset();
      mTransport.reset();
      mProgress.Reset();
    }
  }
  PublishStatus();
}

void LanMultiplayer::OnSavestateLoaded() { mProgress.Reset(); }

void LanMultiplayer::PublishStatus() {
  std::lock_guard lock(mMutex);
  if (mSession) {
    mStatus.State = mSession->State();
    mStatus.Players = mSession->Players();
    mStatus.Sessions = mSession->Sessions();
    mStatus.Browsing = mSession->Browsing();
    mStatus.Port = mSession->LocalPort();
    mStatus.LocalPlayer = mSession->LocalPlayer();
  } else {
    mStatus.State = Lan::SessionState::Idle;
    mStatus.Players.clear();
    mStatus.Sessions.clear();
    mStatus.Browsing = false;
    mStatus.Port = 0U;
  }
  mStatus.ProgressSent = mProgressSent;
  mStatus.ProgressReceived = mProgressReceived;
  mStatus.ItemsGiven = mItemsGiven;
  mStatus.ProgressQueued = mProgress.Queued();
  mStatus.GhostsShown = mGhostsShown;
}

} // namespace Oot3dNativeGame
