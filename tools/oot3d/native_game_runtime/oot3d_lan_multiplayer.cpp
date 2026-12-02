#include "oot3d_lan_multiplayer.h"

#include "oot3d_game_log.h"
#include "oot3d_lan_actors.h"
#include "oot3d_native_a32_process.h"
#include "oot3d_native_area.h"
#include "oot3d_native_a32_window_guest_pcs.h"
#include "oot3d_saria_pause_detail.h"

#include <array>
#include <bit>
#include <chrono>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

#if defined(__SWITCH__)
#include <switch.h>
#endif

namespace Oot3dNativeGame {
namespace {

using Oot3dA32Window::kNativeGameMode;
using Oot3dA32Window::kTopScreenDirectCallReturn;

constexpr std::uint32_t kGameplayInCsMode = 0x0037577CU; // (play): nonzero in a cutscene
constexpr std::uint32_t kPlayTransitionTrigger = 0x5C2DU; // u8, nonzero while a transition starts
constexpr std::uint32_t kPlayNextEntrance = 0x5C32U;      // s16, negative when none is pending
// The view-projection the title culls actors with (row-major, native frustum).
constexpr std::uint32_t kPlayCullingViewProjection = 0x5BB4U;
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

void WriteConfigText(const std::filesystem::path &config, const char *name, const std::string &text) {
  std::error_code error;
  std::filesystem::create_directories(config, error);
  std::ofstream file(config / name, std::ios::trunc);
  if (file) file << text;
}

void WriteConfigLine(const std::filesystem::path &config, const char *name, const std::string &value) {
  WriteConfigText(config, name, value + '\n');
}

std::string ReadConfigText(const std::filesystem::path &path) {
  std::ifstream file(path);
  std::ostringstream text;
  if (file) text << file.rdbuf();
  return text.str();
}

std::uint64_t NowMs() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

// Actor_Spawn(actorCtx, play, id, x, y, z (s0-s2), rotX, rotY, rotZ, params,
// 0) as the ghost calls it (oot3d_link_ghost.h), the stack arguments below the
// guest's stack pointer; the new actor or 0.
std::uint32_t SpawnActor(NativeA32Process &process, const LanActors::SpawnRequest &request) {
  auto &memory = process.Memory();
  auto state = process.PrimaryThreadState();
  if (state.r[13] < 32U) return 0U;
  const std::uint32_t stack = (state.r[13] - 16U) & ~7U;
  std::array<std::uint32_t, 4> saved{};
  for (std::uint32_t word = 0; word < saved.size(); ++word)
    if (!memory.IsWritable(stack + 4U * word, 4U) || !memory.Read32(stack + 4U * word, &saved[word])) return 0U;
  const auto signExtend = [](std::int16_t value) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(value)); };
  const std::array<std::uint32_t, 4> words{signExtend(request.Rotation[1]), signExtend(request.Rotation[2]),
                                           request.Params, 0U};
  for (std::uint32_t word = 0; word < words.size(); ++word) memory.Write32(stack + 4U * word, words[word]);
  state.r[0] = request.Play + LanActors::kPlayActorContext;
  state.r[1] = request.Play;
  state.r[2] = request.Id;
  state.r[3] = signExtend(request.Rotation[0]);
  for (std::size_t axis = 0; axis < 3U; ++axis) state.vfp[axis] = std::bit_cast<std::uint32_t>(request.Position[axis]);
  state.r[13] = stack;
  std::string error;
  const bool ok = process.InvokeFunctionWithState(kLinkGhostActorSpawn, state, kTopScreenDirectCallReturn, &error);
  for (std::uint32_t word = 0; word < saved.size(); ++word) memory.Write32(stack + 4U * word, saved[word]);
  if (!ok) WriteGameLog("multiplayer: Actor_Spawn failed: " + error);
  return ok ? state.r[0] : 0U;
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
  mKnownHosts = Lan::ParseKnownHosts(ReadConfigText(mConfig / kLanKnownHostsConfigName));
  // An address typed before hosts were remembered.
  if (mKnownHosts.empty())
    if (const auto address = Lan::ParseAddress(mLastHost, Lan::kDefaultGamePort)) mKnownHosts.push_back(address->Ip);
  mStatus.Name = mName;
  mStatus.LastHost = mLastHost;
}

std::unique_ptr<LanMultiplayer> LanMultiplayer::CreateLinked(std::unique_ptr<Lan::Transport> transport,
                                                             Lan::Address host, std::string name) {
  std::unique_ptr<LanMultiplayer> lan(new LanMultiplayer());
  lan->mLinkOnly = true;
  lan->Link(std::move(transport), host, std::move(name));
  return lan;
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

void LanMultiplayer::KeepSearching() {
  std::lock_guard lock(mMutex);
  mLobby.KeepSearching(NowMs());
}

void LanMultiplayer::RequestPlayTogether() {
  std::lock_guard lock(mMutex);
  // The press time's low bits as the jitter (oot3d_lan_lobby.h).
  const std::uint64_t now = NowMs();
  const auto jitter = static_cast<std::uint32_t>(
      std::chrono::steady_clock::now().time_since_epoch().count() ^ reinterpret_cast<std::uintptr_t>(this));
  mLobby.RequestPlayTogether(now, jitter);
  mStatus.PlayTogetherPending = true;
}

void LanMultiplayer::CancelPlayTogether() {
  std::lock_guard lock(mMutex);
  mLobby.CancelPlayTogether();
  mStatus.PlayTogetherPending = false;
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

LanMultiplayer::Overlay LanMultiplayer::OverlaySnapshot() {
  std::lock_guard lock(mMutex);
  Overlay overlay = mOverlay;
  overlay.Feed = mFeed.Visible(NowMs());
  return overlay;
}

void LanMultiplayer::PushFeed(std::string text) {
  WriteGameLog("multiplayer: feed: " + text);
  std::lock_guard lock(mMutex);
  mFeed.Push(std::move(text), NowMs());
}

std::string LanMultiplayer::PlayerName(std::uint8_t player) const {
  if (mSession)
    for (const Lan::PlayerInfo &info : mSession->Players())
      if (info.Id == player) return info.Name;
  return "Another player";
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
      RememberPlayer(0U);
      break;
    case Lan::EventType::PlayerJoined:
      WriteGameLog("multiplayer: " + event.Name + " joined (player " + std::to_string(event.Player + 1) + ")");
      PushFeed(event.Name + " joined");
      // Every player sends its progress to the newcomer's union.
      mProgress.RequestSnapshot();
      if (mSession->State() == Lan::SessionState::Host) RememberPlayer(event.Player);
      break;
    case Lan::EventType::PlayerLeft:
      PushFeed(event.Name + (event.Leave == Lan::LeaveReason::TimedOut ? " lost the connection" : " left"));
      if (event.Player < mRemotePoses.size()) mRemotePoses[event.Player].reset();
      break;
    case Lan::EventType::Message:
      if (event.MessageChannel == Lan::Channel::Reliable) {
        if (IsProgressMessage(event.Bytes) && mProgress.QueueRemote(event.Bytes, event.Player)) ++mProgressReceived;
      } else if (event.Player < mRemotePoses.size()) {
        if (auto pose = DecodeLinkGhostPose(event.Bytes)) {
          mRemotePoses[event.Player] = *pose;
          mRemotePoseAge[event.Player] = 0U;
        }
      }
      break;
    case Lan::EventType::Disconnected:
      SetMessage(DescribeLanDisconnect(event.Disconnect));
      PushFeed("Multiplayer: " + DescribeLanDisconnect(event.Disconnect));
      mRemotePoses = {};
      mProgress.Reset();
      break;
    case Lan::EventType::SessionListChanged:
      break;
    }
  }
}

void LanMultiplayer::RememberPlayer(std::uint8_t player) {
  // The in-process link's addresses are no hosts to search for again.
  if (mLinked) return;
  const auto address = mSession->PlayerAddress(player);
  if (!address || (!mKnownHosts.empty() && mKnownHosts.front() == address->Ip)) return;
  Lan::RememberHost(mKnownHosts, address->Ip);
  WriteConfigText(mConfig, kLanKnownHostsConfigName, Lan::FormatKnownHosts(mKnownHosts));
}

void LanMultiplayer::RunLobby(std::uint64_t nowMs) {
  static const std::vector<Lan::SessionInfo> kNone;
  Lan::Lobby::View view;
  if (mSession) {
    view = {mSession->State(), mSession->Browsing(), mSession->Sessions(), mSession->SessionId(),
            mSession->Players().size()};
  }
  const auto &sessions = mSession ? mSession->Sessions() : kNone;
  Lan::Lobby::Action action;
  {
    std::lock_guard lock(mMutex);
    action = mLobby.Update(nowMs, view);
  }
  switch (action.Type) {
  case Lan::Lobby::ActionType::None: break;
  case Lan::Lobby::ActionType::StartSearch:
    if (!EnsureSession()) break;
    mSession->SetKnownHosts(mKnownHosts);
    if (!mSession->StartBrowsing()) SetMessage("could not search this network (no connection?)");
    break;
  case Lan::Lobby::ActionType::StopSearch:
    if (mSession) mSession->StopBrowsing();
    break;
  case Lan::Lobby::ActionType::Join: {
    std::string label = Lan::FormatAddress(action.Target);
    for (const Lan::SessionInfo &session : sessions)
      if (session.Host == action.Target) label = session.HostName + "'s game (" + label + ")";
    RunCommand({Command::Join, Lan::FormatAddress(action.Target)});
    if (mSession && mSession->State() == Lan::SessionState::Joining) SetMessage("Play together: joining " + label);
    break;
  }
  case Lan::Lobby::ActionType::Host:
    RunCommand({Command::Host, {}});
    if (mSession && mSession->State() == Lan::SessionState::Host)
      SetMessage("Play together: no game found nearby, so you are hosting; others will find yours");
    break;
  case Lan::Lobby::ActionType::Rejoin:
    WriteGameLog("multiplayer: another player hosted at the same moment; joining their game");
    RunCommand({Command::Leave, {}});
    RunCommand({Command::Join, Lan::FormatAddress(action.Target)});
    if (mSession && mSession->State() == Lan::SessionState::Joining)
      SetMessage("Play together: joining the game another player started at the same moment");
    break;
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
  if (!view.Gameplay || (mProgress.Queued() == 0U && mProgress.LiveSetsPending() == 0U)) return;
  std::uint32_t page = 1U, cutscene = 1U;
  const std::array<std::uint32_t, 1> playArgument{play};
  const bool idle = memory.Read32(LanProgress::kLowerScreenPageState, &page) &&
                    LanProgress::LowerScreenPageIdle(page) &&
                    process.InvokeFunctionWithResult(kGameplayInCsMode, playArgument, kTopScreenDirectCallReturn,
                                                     &cutscene) &&
                    cutscene == 0U;
  for (const LanProgress::ItemGive &give : mProgress.Apply(memory, view, idle)) {
    const std::array<std::uint32_t, 2> arguments{play, give.Item};
    std::string error;
    if (process.InvokeFunction(LanProgress::kItemGive, arguments, kTopScreenDirectCallReturn, &error)) {
      ++mItemsGiven;
      PushFeed(LanOverlay::ItemLine(PlayerName(give.From), give.Item));
    } else
      WriteGameLog("multiplayer: giving item " + std::to_string(give.Item) + " failed: " + error);
  }
  // Chests, doors and floor items another player opened or took, in this
  // scene: shown as a room reload would (oot3d_lan_actors.h), once idle.
  if (!idle || mProgress.LiveSetsPending() == 0U) return;
  const auto sets = mProgress.TakeLiveSets();
  const auto counts = LanActors::RefreshLiveActors(
      memory, play, sets, [&](const LanActors::SpawnRequest &request) { return SpawnActor(process, request); });
  mChestsOpened += counts.ChestsOpened;
  mItemsRemoved += counts.ItemsRemoved;
  mDoorsUnlocked += counts.DoorsUnlocked;
  WriteGameLog("multiplayer: " + std::to_string(sets.size()) + " flag(s) set by another player in this room (" +
               std::to_string(counts.ActorsWalked) + " actors): chests opened " +
               std::to_string(counts.ChestsOpened) + ", items removed " + std::to_string(counts.ItemsRemoved) +
               ", doors unlocked " + std::to_string(counts.DoorsUnlocked) + ", chest spawns failed " +
               std::to_string(counts.SpawnFailures));
}

void LanMultiplayer::SyncGhosts(NativeA32Process &process) {
  if (mGhosts == nullptr) return;
  if (auto local = CaptureLinkGhostPose(process.Memory())) {
    // The worn tunic's colour (oot3d_tunic_colors.h), drawn on our ghost:
    // this game's Link's colours (in split screen, that player's own).
    local->Color = PoseTunicColor(mGhosts->LocalTunicColors(), local->Tunic, local->Age);
    mSession->Send(Lan::kAllPlayers, Lan::Channel::Unreliable, EncodeLinkGhostPose(*local));
  }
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

std::optional<LanOverlay::Matrix> ReadLanTagCamera(NativeA32Memory &memory) {
  std::uint32_t mode = 1U, play = 0U;
  std::uint8_t type = 0U;
  if (!memory.Read32(kNativeGameMode, &mode) || mode != 0U || !memory.Read32(kNativeGameStatePointer, &play) ||
      play == 0U || !memory.Read8(play + kNativeGameStateTypeOffset, &type) || type != kNativeGameStatePlay)
    return std::nullopt;
  // The game's own menus over its scene (SariaUI reads them as the game's
  // state, whatever the interface).
  if (SariaPauseDetail::PauseActive(memory) || SariaPauseDetail::SaveMenuActive(memory) ||
      SariaPauseDetail::DeathMenuActive(memory))
    return std::nullopt;
  LanOverlay::Matrix matrix{};
  for (std::uint32_t index = 0; index < matrix.size(); ++index) {
    std::uint32_t bits = 0U;
    if (!memory.Read32(play + kPlayCullingViewProjection + 4U * index, &bits)) return std::nullopt;
    matrix[index] = std::bit_cast<float>(bits);
  }
  return matrix;
}

void LanMultiplayer::UpdateTags(NativeA32Process &process) {
  const bool session = mSession && (mSession->State() == Lan::SessionState::Host ||
                                    mSession->State() == Lan::SessionState::Client);
  const auto camera = session && mGhosts != nullptr ? ReadLanTagCamera(process.Memory()) : std::nullopt;
  std::lock_guard lock(mMutex);
  mOverlay.Camera = camera.has_value();
  mOverlay.ViewProjection = camera.value_or(LanOverlay::Matrix{});
  mOverlay.Tags.clear();
  if (!camera) return;
  for (const Lan::PlayerInfo &player : mSession->Players()) {
    if (player.Id == mSession->LocalPlayer() || player.Id >= mRemotePoses.size() || !mRemotePoses[player.Id] ||
        !mGhosts->GhostShown(player.Id))
      continue;
    const LinkGhostPose &pose = *mRemotePoses[player.Id];
    const float height = pose.Age == 0U ? LanOverlay::kTagHeightAdult : LanOverlay::kTagHeightChild;
    mOverlay.Tags.push_back({player.Name, {pose.Position[0], pose.Position[1] + height, pose.Position[2]}});
  }
}

void LanMultiplayer::EndSession() {
  if (mSession && mSession->State() != Lan::SessionState::Idle) {
    mSession->Leave();
    mSession->Poll();
  }
  // The session before the transport it sends through.
  mSession.reset();
  mTransport.reset();
  mProgress.Reset();
  mRemotePoses = {};
  mRemotePoseAge = {};
  if (mGhostsShown != 0U && mGhosts != nullptr) mGhosts->SetRemotePoses({});
  mGhostsShown = 0U;
}

void LanMultiplayer::Link(std::unique_ptr<Lan::Transport> transport, std::optional<Lan::Address> host,
                          std::string name) {
  // A Wi-Fi session (player 1's, when player 2 drops in) ends first.
  EndSession();
  mTransport = std::move(transport);
  mSession = std::make_unique<Lan::Session>(*mTransport);
  mLinked = true;
  mLinkHost = host;
  mLinkName = std::move(name);
  mLinkRetryMs = 0U;
  std::lock_guard lock(mMutex);
  mStatus.Name = mLinkName;
  mStatus.Linked = true;
}

void LanMultiplayer::Unlink() {
  if (!mLinked || mLinkOnly) return;
  EndSession();
  mLinked = false;
  mLinkHost.reset();
  SetMessage("split screen: the link ended (player 2 left)");
  std::lock_guard lock(mMutex);
  mStatus.Name = mName;
  mStatus.Linked = false;
}

void LanMultiplayer::RunLink(std::uint64_t nowMs) {
  if (mSession->State() != Lan::SessionState::Idle || nowMs < mLinkRetryMs) return;
  mLinkRetryMs = nowMs + 1000U;
  if (!mLinkHost) {
    if (mSession->Host(mLinkName, 2))
      SetMessage("split screen: hosting the other half's game as " + mSession->LocalName());
    else
      SetMessage("split screen: could not open the in-process link");
  } else if (mSession->Join(*mLinkHost, mLinkName)) {
    SetMessage("split screen: joining the other half's game as " + mLinkName);
  }
}

void LanMultiplayer::Tick(NativeA32Process &process) {
  std::vector<PendingCommand> commands;
  {
    std::lock_guard lock(mMutex);
    commands.swap(mCommands);
  }
  if (mLinked) {
    RunLink(NowMs());
  } else {
    for (const PendingCommand &command : commands) RunCommand(command);
    RunLobby(NowMs());
  }
  if (mSession) {
    // The in-process link on its pause-free clock (both games pause under
    // split screen's settings menu); Wi-Fi play on the wall clock.
    HandleEvents(mLinked ? mSession->Poll(mLinkClock.Now(NowMs())) : mSession->Poll());
    const auto state = mSession->State();
    if (state == Lan::SessionState::Host || state == Lan::SessionState::Client) {
      SyncProgress(process);
      SyncGhosts(process);
    } else if (mGhostsShown != 0U && mGhosts != nullptr) {
      mGhosts->SetRemotePoses({});
      mGhostsShown = 0U;
    }
    // Neither in a session nor browsing: close the sockets (and release the
    // console's socket driver). The in-process link keeps its own.
    if (!mLinked && state == Lan::SessionState::Idle && !mSession->Browsing()) {
      mSession.reset();
      mTransport.reset();
      mProgress.Reset();
    }
  }
  UpdateTags(process);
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
  mStatus.PlayTogetherPending = mLobby.PlayTogetherPending();
  mStatus.ProgressSent = mProgressSent;
  mStatus.ProgressReceived = mProgressReceived;
  mStatus.ItemsGiven = mItemsGiven;
  mStatus.ProgressQueued = mProgress.Queued();
  mStatus.ChestsOpened = mChestsOpened;
  mStatus.ItemsRemoved = mItemsRemoved;
  mStatus.DoorsUnlocked = mDoorsUnlocked;
  mStatus.GhostsShown = mGhostsShown;
}

} // namespace Oot3dNativeGame
