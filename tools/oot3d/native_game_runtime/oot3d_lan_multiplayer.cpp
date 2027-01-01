#include "oot3d_lan_multiplayer.h"

#include "fast/oot3d/ui_i18n.h"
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
#include <thread>
#include <stdexcept>

#if defined(__SWITCH__)
#include <switch.h>
#endif

namespace Oot3dNativeGame {
using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;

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
// initialize) through its verified EUR ABI. Existing chest/ghost behavior
// defers init; the gate consumer requests native init before retiring anyone.
// 0x003738D0 reads the final stack word and passes it to 0x004A31E0.
// The puzzle consumer also initializes missing live webs on NEW objects.
std::uint32_t SpawnActor(NativeA32Process &process, const LanActors::SpawnRequest &request, bool initialize = false) {
  auto &memory = process.Memory();
  auto state = process.PrimaryThreadState();
  if (state.r[13] < 32U) return 0U;
  const std::uint32_t stack = (state.r[13] - 16U) & ~7U;
  std::array<std::uint32_t, 4> saved{};
  for (std::uint32_t word = 0; word < saved.size(); ++word)
    if (!memory.IsWritable(stack + 4U * word, 4U) || !memory.Read32(stack + 4U * word, &saved[word])) return 0U;
  const auto signExtend = [](std::int16_t value) { return static_cast<std::uint32_t>(static_cast<std::int32_t>(value)); };
  const std::array<std::uint32_t, 4> words{signExtend(request.Rotation[1]), signExtend(request.Rotation[2]),
                                           request.Params, initialize ? 1U : 0U};
  for (std::uint32_t word = 0; word < words.size(); ++word)
    if (!memory.Write32(stack + 4U * word, words[word])) {
      for (std::uint32_t restore = 0; restore < saved.size(); ++restore) memory.Write32(stack + 4U * restore, saved[restore]);
      return 0U;
    }
  state.r[0] = request.Play + LanActors::kPlayActorContext;
  state.r[1] = request.Play;
  state.r[2] = request.Id;
  state.r[3] = signExtend(request.Rotation[0]);
  for (std::size_t axis = 0; axis < 3U; ++axis) state.vfp[axis] = std::bit_cast<std::uint32_t>(request.Position[axis]);
  state.r[13] = stack;
  std::string error;
  const bool ok = process.InvokeFunctionWithState(kLinkGhostActorSpawn, state, kTopScreenDirectCallReturn, &error);
  bool restored = true;
  for (std::uint32_t word = 0; word < saved.size(); ++word)
    restored = memory.Write32(stack + 4U * word, saved[word]) && restored;
  if (!ok || !restored) WriteGameLog("multiplayer: Actor_Spawn failed or scratch restoration failed: " + error);
  return ok && restored ? state.r[0] : 0U;
}

std::uint32_t ApplyNativePuzzle(NativeA32Process &process, const LanPuzzles::NativeRequest &request) {
  // A previous consumer in this batch may have opened a native attention
  // cutscene/page. Reuse the existing progress safe point before EACH call.
  std::uint32_t page = 1U, cutscene = 1U;
  const std::array<std::uint32_t, 1> arguments{request.Play};
  if (!process.Memory().Read32(LanProgress::kLowerScreenPageState, &page) ||
      !LanProgress::LowerScreenPageIdle(page) ||
      !process.InvokeFunctionWithResult(kGameplayInCsMode, arguments, kTopScreenDirectCallReturn, &cutscene) ||
      cutscene != 0U) return 0U;
  if (request.Op == LanPuzzles::NativeOp::Spawn) {
    LanActors::SpawnRequest spawn{.Play = request.Play, .Id = request.Key.Id, .Params = request.Key.Params};
    for (std::size_t axis = 0U; axis < 3U; ++axis) {
      spawn.Position[axis] = static_cast<float>(request.Key.Position[axis]);
      spawn.Rotation[axis] = request.Key.Rotation[axis];
    }
    return SpawnActor(process, spawn, true);
  }
  std::string error;
  const bool ok = LanPuzzles::InvokeNative(process.Memory(), process.PrimaryThreadState(), request,
      kTopScreenDirectCallReturn, [&](std::uint32_t pc, auto &state) {
        return process.InvokeFunctionWithState(pc, state, kTopScreenDirectCallReturn, &error);
      });
  if (!ok) WriteGameLog("multiplayer: native puzzle transition failed: " + error);
  return ok ? 1U : 0U;
}

bool InvokeSettledBlockNative(NativeA32Process &process, std::uint32_t pc, std::uint32_t first, std::uint32_t second) {
  auto state = process.PrimaryThreadState();
  state.r[0] = first; state.r[1] = second;
  if (pc == LanSettledCrates::kFloorProbe) {
    std::string error;
    for (std::uint32_t sample = 0U; sample < 5U; ++sample) {
      auto probe = process.PrimaryThreadState(); probe.r[0] = first; probe.r[1] = second; probe.r[2] = sample;
      if (!process.InvokeFunctionWithState(pc, probe, kTopScreenDirectCallReturn, &error)) return false;
      if (probe.r[0] != 0U) return true;
    }
    return false;
  }
  if (pc == LanSettledOtherBlocks::kHasiStart || pc == LanSettledOtherBlocks::kHasiFinish) {
    const bool start = pc == LanSettledOtherBlocks::kHasiStart;
    const std::uint32_t words = start ? 4U : 6U;
    if (state.r[13] < words * 4U + 8U) return false;
    const auto stack = (state.r[13] - words * 4U) & ~7U;
    std::array<std::uint32_t, 6> saved{}, frame{};
    for (std::uint32_t word = 0U; word < words; ++word)
      if (!process.Memory().IsWritable(stack + word * 4U, 4U) || !process.Memory().Read32(stack + word * 4U, &saved[word])) return false;
    if (start) frame = {state.r[3], state.r[4], state.r[5], kTopScreenDirectCallReturn, 0U, 0U};
    else frame = {state.r[4], state.r[5], state.r[6], state.r[7], state.r[8], kTopScreenDirectCallReturn};
    state.r[4] = first; state.r[5] = start ? second : first + 0x100U;
    if (!start) {
      state.r[0] = 1U; state.r[6] = second; state.r[7] = 0x0100017BU;
      if (!process.Memory().Read32(first + 0x0CU, &state.vfp[0])) return false;
      state.vfp[1] = 0x40400000U;
    }
    bool written = true;
    for (std::uint32_t word = 0U; word < words; ++word) written = process.Memory().Write32(stack + word * 4U, frame[word]) && written;
    state.r[13] = stack;
    std::string error;
    const bool called = written && process.InvokeFunctionWithState(pc, state, kTopScreenDirectCallReturn, &error);
    bool restored = true;
    for (std::uint32_t word = 0U; word < words; ++word) restored = process.Memory().Write32(stack + word * 4U, saved[word]) && restored;
    return called && restored;
  }
  if (pc == 0x00358188U) {
    // Native matrix constructor: r0=out, r1..r3=shape rotation;
    // s0..s2=scale, s3..s5=world position including shape y-offset.
    state.r[0] = first + 0x148U;
    std::uint32_t offset = 0U;
    for (std::uint32_t axis = 0U; axis < 3U; ++axis) {
      std::uint16_t rotation = 0U;
      if (!process.Memory().Read16(first + 0xBCU + axis * 2U, &rotation) ||
          !process.Memory().Read32(first + 0x54U + axis * 4U, &state.vfp[axis]) ||
          !process.Memory().Read32(first + 0x28U + axis * 4U, &state.vfp[axis + 3U])) return false;
      state.r[axis + 1U] = static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int16_t>(rotation)));
    }
    if (!process.Memory().Read32(first + 0xC4U, &offset)) return false;
    state.vfp[4] = std::bit_cast<std::uint32_t>(std::bit_cast<float>(state.vfp[4]) +
        std::bit_cast<float>(offset) * std::bit_cast<float>(state.vfp[1]));
  }
  if (pc == 0x002DA114U) {
    state.r[0] = second + LanActors::kPlayActorContext;
    state.r[1] = first; state.r[2] = second;
  }
  if (pc == LanSettledBlocks::kDynaRebuild) {
    std::uint8_t dirty = 0U;
    if (!process.Memory().Read8(second, &dirty) || !process.Memory().Write8(second, dirty | 1U)) return false;
  }
  std::string error;
  bool ok = process.InvokeFunctionWithState(pc, state, kTopScreenDirectCallReturn, &error);
  if (ok && pc == LanSettledBlocks::kDynaRebuild) {
    std::uint8_t dirty = 1U;
    ok = process.Memory().Read8(second, &dirty) && (dirty & 1U) == 0U;
  }
  if (!ok) WriteGameLog("multiplayer: native settled block call failed at " + std::to_string(pc) + ": " + error);
  return ok;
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
  return Tr("Player");
}

bool IsProgressMessage(std::span<const std::uint8_t> bytes) {
  return bytes.size() >= 2U && bytes[0] == 'L' && bytes[1] == 'P';
}

LanProgress::SceneView WalletGameplayView(NativeA32Memory &memory) {
  std::uint32_t mode = 1U, play = 0U;
  std::uint8_t type = 0U;
  std::uint16_t scene = 0U;
  if (!memory.Read32(kNativeGameMode, &mode) || mode != 0U || !memory.Read32(kNativeGameStatePointer, &play) ||
      play == 0U || !memory.Read8(play + kNativeGameStateTypeOffset, &type) || type != kNativeGameStatePlay ||
      !memory.Read16(play + LanProgress::kPlaySceneOffset, &scene)) return {};
  return {true, play, scene};
}

} // namespace

std::string DescribeLanDisconnect(Lan::DisconnectReason reason) {
  switch (reason) {
  case Lan::DisconnectReason::Left: return Tr("left the session");
  case Lan::DisconnectReason::HostLeft: return Tr("the host ended the session");
  case Lan::DisconnectReason::TimedOut: return Tr("lost the connection (no answer for 5 s)");
  case Lan::DisconnectReason::NoAnswer: return Tr("no host answered at that address");
  case Lan::DisconnectReason::Full: return Tr("the session is full");
  case Lan::DisconnectReason::VersionMismatch: return Tr("the host runs another version of the game");
  case Lan::DisconnectReason::BadRequest: return Tr("the host refused the request");
  }
  return Tr("disconnected");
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
  FinishWalletAuthority();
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
  return Tr("Another player");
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
      SetMessage(TrFormat("hosting on port %u as %s", static_cast<unsigned>(mSession->LocalPort()),
                          mSession->LocalName().c_str()));
    else
      SetMessage(Tr("could not open a network socket to host"));
    return;
  case Command::Join: {
    if (inSession || !EnsureSession()) return;
    mSession->StopBrowsing();
    if (!mSession->Join(command.Address, name)) {
      SetMessage(TrFormat("not an address: %s", command.Address.c_str()));
      return;
    }
    SetMessage(TrFormat("joining %s...", command.Address.c_str()));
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
  if (mSession && (mSession->State() == Lan::SessionState::Host || mSession->State() == Lan::SessionState::Client)) {
    std::array<std::uint32_t, Lan::kMaxPlayers> connections{};
    for (std::uint8_t player = 0U; player < connections.size(); ++player) connections[player] = mSession->PlayerConnectionToken(player);
    mSettledBlocks.SetConnectionTokens(mSession->LocalConnectionToken(), connections);
  }
  for (const Lan::Event &event : events) {
    mCopiedEnemyHits->Handle(event);
    switch (event.Type) {
    case Lan::EventType::Connected:
      SetMessage(TrFormat("joined as %s", event.Name.c_str()));
      mProgress.RequestSnapshot();
      mPuzzles.RequestSnapshot();
      mSettledBlocks.RequestSnapshot();
      RememberPlayer(0U);
      break;
    case Lan::EventType::PlayerJoined:
      WriteGameLog("multiplayer: " + event.Name + " joined (player " + std::to_string(event.Player + 1) + ")");
      PushFeed(TrFormat("%s joined", event.Name.c_str()));
      // Every player sends its progress to the newcomer's union.
      mProgress.RequestSnapshot();
      mPuzzles.RequestSnapshot();
      mSettledBlocks.RequestSnapshot();
      if (mSession->State() == Lan::SessionState::Host && mWalletAuthority->Snapshot().Epoch != 0U) {
        mWalletAuthority->Join(event.Player, mSession->PlayerConnectionToken(event.Player));
        mWalletState = mWalletAuthority->Snapshot();
        PublishWallet({mWalletState});
      }
      if (mSession->State() == Lan::SessionState::Host) RememberPlayer(event.Player);
      break;
    case Lan::EventType::PlayerLeft:
      PushFeed(event.Leave == Lan::LeaveReason::TimedOut ? TrFormat("%s lost the connection", event.Name.c_str())
                                                         : TrFormat("%s left", event.Name.c_str()));
      if (event.Player < mRemotePoses.size()) mRemotePoses[event.Player].reset();
      mPuzzles.PeerLeft(event.Player);
      mSettledBlocks.PeerLeft(event.Player);
      if (mSession->State() == Lan::SessionState::Host) {
        mWalletAuthority->Leave(event.Player);
        mWalletState = mWalletAuthority->Snapshot();
        if (mWalletState.Epoch != 0U) PublishWallet({mWalletState});
      }
      break;
    case Lan::EventType::Message:
      if (event.MessageChannel == Lan::Channel::Reliable) {
        if (IsProgressMessage(event.Bytes) && mProgress.QueueRemote(event.Bytes, event.Player)) ++mProgressReceived;
        if (event.Bytes.size() >= 2U && event.Bytes[0] == 'L' && event.Bytes[1] == 'Q' &&
            !mPuzzles.QueueRemote(event.Bytes, event.Player))
          WriteGameLog("multiplayer: malformed or over-capacity native puzzle message");
        if (event.Bytes.size() >= 2U && event.Bytes[0] == 'L' && event.Bytes[1] == 'B' &&
            !mSettledBlocks.QueueRemote(event.Bytes, event.Player, mSession->PlayerConnectionToken(event.Player)))
          WriteGameLog("multiplayer: malformed or over-capacity settled block message");
        if (LanWallet::Wire::Message(event.Bytes)) {
          if (mSession->State() == Lan::SessionState::Host) {
            if (const auto request = LanWallet::Wire::DecodeRequest(event.Bytes))
              PublishWallet(mWalletAuthority->Apply(event.Player, *request));
          } else if (event.Player == 0U) {
            if (const auto reply = LanWallet::Wire::DecodeReply(event.Bytes)) {
              if ((reply->Wallet.Epoch >> 32U) == mSession->SessionId()) {
                if (reply->Wallet.Epoch > mWalletState.Epoch ||
                    (reply->Wallet.Epoch == mWalletState.Epoch && reply->Wallet.Revision >= mWalletState.Revision)) {
                  if (reply->Wallet.Epoch != mWalletState.Epoch) mWalletEvents.CancelTransient();
                  mWalletState = reply->Wallet;
                }
                // Correlation is independent of projection freshness: an old
                // rejection can follow a newer snapshot without being lost.
                if (reply->Player == mSession->LocalPlayer() && reply->Sequence != 0U) mWalletReply = *reply;
              }
            }
          }
        }
      } else if (event.Player < mRemotePoses.size()) {
        if (auto pose = DecodeLinkGhostPose(event.Bytes)) {
          mRemotePoses[event.Player] = *pose;
          mRemotePoseAge[event.Player] = 0U;
        }
      }
      break;
    case Lan::EventType::Disconnected:
      SetMessage(DescribeLanDisconnect(event.Disconnect));
      PushFeed(TrFormat("Multiplayer: %s", DescribeLanDisconnect(event.Disconnect).c_str()));
      mRemotePoses = {};
      mProgress.Reset();
      mPuzzles.Reset();
      mSettledBlocks.EndSession();
      FinishWalletAuthority();
      mCopiedEnemyHits->EndSession();
      mWalletGameplay = false;
      mWalletReload = false;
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
    if (!mSession->StartBrowsing()) SetMessage(Tr("could not search this network (no connection?)"));
    break;
  case Lan::Lobby::ActionType::StopSearch:
    if (mSession) mSession->StopBrowsing();
    break;
  case Lan::Lobby::ActionType::Join: {
    std::string label = Lan::FormatAddress(action.Target);
    for (const Lan::SessionInfo &session : sessions)
      if (session.Host == action.Target) label = session.HostName + "'s game (" + label + ")";
    RunCommand({Command::Join, Lan::FormatAddress(action.Target)});
    if (mSession && mSession->State() == Lan::SessionState::Joining)
      SetMessage(TrFormat("Play together: joining %s", label.c_str()));
    break;
  }
  case Lan::Lobby::ActionType::Host:
    RunCommand({Command::Host, {}});
    if (mSession && mSession->State() == Lan::SessionState::Host)
      SetMessage(Tr("Play together: no game found nearby, so you are hosting; others will find yours"));
    break;
  case Lan::Lobby::ActionType::Rejoin:
    WriteGameLog("multiplayer: another player hosted at the same moment; joining their game");
    RunCommand({Command::Leave, {}});
    RunCommand({Command::Join, Lan::FormatAddress(action.Target)});
    if (mSession && mSession->State() == Lan::SessionState::Joining)
      SetMessage(Tr("Play together: joining the game another player started at the same moment"));
    break;
  }
}

void LanMultiplayer::OnButtonHook(std::uint32_t pc, oot3d::recomp::a32::GuestState &state, NativeA32Memory &memory) {
  if (!LanPuzzles::ButtonHookPc(pc)) return;
  // Always finish an already-entered native scope, even after session closure.
  if (pc != LanPuzzles::kButtonHookPcs[1] &&
      (!mSession || (mSession->State() != Lan::SessionState::Host && mSession->State() != Lan::SessionState::Client)))
    return;
  mPuzzles.OnButtonHook(memory, pc, state.r[4], state.r[0]);
}

void LanMultiplayer::SyncProgress(NativeA32Process &process) {
  SyncWallet(process.Memory(), WalletGameplayView(process.Memory()));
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
    if (trigger != 0U || static_cast<std::int16_t>(next) >= 0) {
      mPuzzles.Reset();
      mSettledBlocks.Reset();
      mPuzzles.Flush([&](std::uint8_t to, const auto &bytes) { return mSession->Send(to, Lan::Channel::Reliable, bytes); });
      return;
    }
    view = {true, play, scene};
  }
  const auto puzzleView = LanPuzzles::CaptureView(memory, view);
  if (puzzleView) {
    const auto observed = mPuzzles.Observe(memory, *puzzleView);
    if (observed.Failed != 0U || observed.Ambiguous != 0U)
      WriteGameLog("multiplayer: native puzzle observation deferred: read failure=" +
                   std::to_string(observed.Failed) + ", ambiguous=" + std::to_string(observed.Ambiguous));
    mPuzzles.Flush([&](std::uint8_t to, const auto &bytes) {
      return mSession->Send(to == 0xFFU ? Lan::kAllPlayers : to, Lan::Channel::Reliable, bytes);
    });
  } else mPuzzles.Reset();
  if (view.Gameplay && puzzleView && puzzleView->Gameplay && mSettledBlocks.View(memory, view.Play)) {
    mSettledBlocks.Tick(mSession->State() == Lan::SessionState::Host, mSession->SessionId());
    mSettledBlocks.Flush([&](std::uint8_t to, const auto &bytes) { return mSession->Send(to, Lan::Channel::Reliable, bytes); });
  } else mSettledBlocks.EndSession();
  mProgress.SetPuzzleSwitchMask(mPuzzles.SwitchMask());
  const auto changes = mProgress.Detect(memory, view);
  if (!changes.empty() && mSession->Send(Lan::kAllPlayers, Lan::Channel::Reliable, changes)) ++mProgressSent;
  if (view.Gameplay && mProgress.SnapshotDue()) {
    if (const auto snapshot = mProgress.Snapshot();
        snapshot && mSession->Send(Lan::kAllPlayers, Lan::Channel::Reliable, *snapshot))
      mProgress.SnapshotSent();
  }
  if (!view.Gameplay || (mProgress.Queued() == 0U && mProgress.LiveSetsPending() == 0U &&
                        !mProgress.MidoGateRefreshPending() && mPuzzles.PendingCount() == 0U && mSettledBlocks.PendingCount() == 0U))
    return;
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
      const char *itemName = LanOverlay::ItemName(give.Item);
      PushFeed(TrFormat("%s got %s!", PlayerName(give.From).c_str(),
                        itemName != nullptr ? Tr(itemName) : Tr("an item")));
    } else
      WriteGameLog("multiplayer: giving item " + std::to_string(give.Item) + " failed: " + error);
  }
  if (mProgress.TakeMagicFill()) {
    std::string error;
    if (!process.InvokeFunction(LanProgress::kMagicFill, {}, kTopScreenDirectCallReturn, &error))
      WriteGameLog("multiplayer: filling the magic meter failed: " + error);
  }
  if (const auto from = mProgress.TakeMidoGateCompletionApplied()) {
    WriteGameLog("multiplayer: remote Mido completion applied: save+0xEEC bit4, from=" +
                 std::to_string(*from) + ", scene=" + std::to_string(view.Scene) +
                 ", refresh_pending=" + (mProgress.MidoGateRefreshPending() ? "1" : "0"));
  }
  if (mProgress.MidoGateRefreshPending()) {
    const auto refresh = LanActors::RefreshMidoGate(memory, view, idle, [&](const LanActors::SpawnRequest &request) {
      return SpawnActor(process, request, true);
    });
    if (refresh.Outcome == LanActors::MidoGateRefreshOutcome::Refreshed) {
      mProgress.CompleteMidoGateRefresh();
      WriteGameLog("multiplayer: Mido completion refreshed through native re-entry initialization: old_actor=" +
                   std::to_string(refresh.Actor) + ", replacement=" + std::to_string(refresh.Replacement) +
                   ", fairy_retired=" + std::to_string(refresh.FairyRetired));
    } else if (refresh.Outcome == LanActors::MidoGateRefreshOutcome::NotNeeded) {
      mProgress.CompleteMidoGateRefresh();
      WriteGameLog(std::string("multiplayer: Mido completion refresh not needed: ") + refresh.Reason);
    } else if (refresh.Outcome == LanActors::MidoGateRefreshOutcome::Failed) {
      WriteGameLog(std::string("multiplayer: Mido completion refresh failed: ") + refresh.Reason +
                   "; pending=1, old_actor=" + std::to_string(refresh.Actor) +
                   ", replacement=" + std::to_string(refresh.Replacement));
    }
  }
  const auto puzzles = mPuzzles.Apply(memory, idle, [&](const LanPuzzles::NativeRequest &request) {
    return ApplyNativePuzzle(process, request);
  });
  if (puzzles.Failed != 0U || puzzles.Ambiguous != 0U)
    WriteGameLog("multiplayer: native puzzle consumer pending: failures=" + std::to_string(puzzles.Failed) +
                 ", ambiguous=" + std::to_string(puzzles.Ambiguous));
  for (const auto flag : mPuzzles.TakeFlagSets()) mProgress.NotifyPuzzleSwitchSet(flag);
  // A preceding native puzzle/item consumer can open a page or attention
  // cutscene. Reuse the same progress gate after those native calls.
  const bool blocksIdle = idle && memory.Read32(LanProgress::kLowerScreenPageState, &page) &&
      LanProgress::LowerScreenPageIdle(page) && process.InvokeFunctionWithResult(kGameplayInCsMode, playArgument,
          kTopScreenDirectCallReturn, &cutscene) && cutscene == 0U;
  const auto blocks = mSettledBlocks.Apply(memory, blocksIdle, [&](std::uint32_t pc, std::uint32_t first, std::uint32_t second) {
    return InvokeSettledBlockNative(process, pc, first, second);
  }, [&](const LanSettledBlocks::State &canonical) {
    const auto &key = canonical.Identity;
    mInitializingBlock = &canonical; mInitializingBlockActor = 0U;
    struct InitializationScope {
      const LanSettledBlocks::State *&State; std::uint32_t &Actor;
      ~InitializationScope() { State = nullptr; Actor = 0U; }
    } scope{mInitializingBlock, mInitializingBlockActor};
    LanActors::SpawnRequest request{.Play = play, .Id = key.Spawn.Id, .Params = key.Spawn.Params};
    for (std::size_t axis = 0U; axis < 3U; ++axis) {
      request.Position[axis] = static_cast<float>(key.Spawn.Position[axis]); request.Rotation[axis] = key.Spawn.Rotation[axis];
    }
    const auto address = SpawnActor(process, request, true);
    if (address == 0U || address != mInitializingBlockActor) return 0U;
    const auto modelOffset = key.Spawn.Id == LanSettledCrates::kActorId ? LanSettledCrates::kCrate.ModelOffset :
        LanSettledIceBlocks::Classifier(key.Spawn.Id) ? 0x1CCU : key.Spawn.Id == LanSettledHeavyBlocks::kActorId ? 0x1D4U : 0x1C0U;
    std::uint32_t model = 0U;
    if (!InvokeSettledBlockNative(process, LanSettledBlocks::kDynaRebuild, play, play + 0xAE8U) ||
        !InvokeSettledBlockNative(process, 0x00358188U, address, play) || !memory.Read32(address + modelOffset, &model) || model == 0U ||
        !InvokeSettledBlockNative(process, 0x003721E0U, model, address + 0x148U) || !memory.Write8(model + 0xACU, 1U))
      throw std::runtime_error("new native settled block geometry initialization failed");
    return address;
  });
  if (blocks.Failed != 0U || blocks.Ambiguous != 0U)
    WriteGameLog("multiplayer: settled block reconciliation pending: failed=" + std::to_string(blocks.Failed) +
                 ", ambiguous=" + std::to_string(blocks.Ambiguous));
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

void LanMultiplayer::OnSettledBlockHook(std::uint32_t pc, oot3d::recomp::a32::GuestState &state, NativeA32Memory &memory) {
  std::uint16_t health = 0U;
  const bool connected = mSession && (mSession->State() == Lan::SessionState::Host || mSession->State() == Lan::SessionState::Client) &&
      memory.Read16(LanProgress::kSaveContext + 0x44U, &health) && health != 0U;
  mSettledBlocks.SetConnected(connected);
  if (LanSettledBlocks::InitializationPc(pc)) {
    if (mInitializingBlock == nullptr) return;
    const auto actor = state.r[4];
    const auto play = pc == 0x0027785CU || pc == 0x002778E4U ? state.r[8] : state.r[5];
    if (actor != mInitializingBlockActor || !LanSettledBlocks::SelectNewInitialization(memory, mRoomSpawns, *mInitializingBlock, actor, play, pc, state.r[0]))
      throw std::runtime_error("canonical new native block initialization failed its source/profile guard");
    return;
  }
  const auto actor = pc == LanSettledHeavyBlocks::kBreakHook ? state.r[8] : state.r[0];
  const auto play = pc == LanSettledHeavyBlocks::kBreakHook ? state.r[6] : pc == LanSettledCrates::kRemovalHook ? WalletGameplayView(memory).Play : state.r[1];
  if (mInitializingBlock != nullptr && LanSettledBlocks::InitPc(pc)) {
    std::uint16_t id = 0U;
    if (memory.Read16(actor, &id) && id == mInitializingBlock->Identity.Spawn.Id) mInitializingBlockActor = actor;
  }
  const auto counts = mSettledBlocks.Hook(memory, pc, actor, play);
  const bool ineligible = counts.Failed != 0U || counts.Ambiguous != 0U || counts.Unsupported != 0U;
  if (ineligible && (counts.Failed != mSettledIneligibleLogged.Failed || counts.Ambiguous != mSettledIneligibleLogged.Ambiguous ||
                     counts.Unsupported != mSettledIneligibleLogged.Unsupported)) {
    mSettledIneligibleLogged = counts;
    WriteGameLog("multiplayer: settled block native identity/state not eligible: failed=" + std::to_string(counts.Failed) +
                 ", ambiguous=" + std::to_string(counts.Ambiguous) + ", unsupported=" + std::to_string(counts.Unsupported));
  }
}

LanSettledBlocks::Receipt LanMultiplayer::BlockReceipt(NativeA32Memory &memory) {
  const auto view = WalletGameplayView(memory);
  if (!view.Gameplay || !mSettledBlocks.View(memory, view.Play)) return {};
  return mSettledBlocks.SaveReceipt();
}

LanSettledBlocks::CaptureStatus LanMultiplayer::PrepareBlockSave(NativeA32Memory &memory, std::string *error) {
  const auto view = WalletGameplayView(memory);
  if (!view.Gameplay) return LanSettledBlocks::CaptureStatus::Ready;
  return mSettledBlocks.PrepareCapture(memory, view.Play, error);
}

bool LanMultiplayer::ValidateBlockReceipt(const LanSettledBlocks::Receipt *receipt, std::string *error) const {
  if (receipt && !LanSettledBlocks::ValidReceipt(*receipt)) {
    if (error) *error = "The savestate's native block provenance is invalid.";
    return false;
  }
  const bool connected = mSession && (mSession->State() == Lan::SessionState::Host || mSession->State() == Lan::SessionState::Client);
  if (connected && receipt == nullptr) {
    if (error) *error = "This older state has no native block provenance. Leave multiplayer before loading it; re-enter rooms before sharing ambiguous blocks.";
    return false;
  }
  return true;
}

void LanMultiplayer::RestoreBlockReceipt(const LanSettledBlocks::Receipt *receipt, NativeA32Process &process) {
  mRoomSpawns.Refresh(process.Memory());
  if (receipt == nullptr) { WriteGameLog("multiplayer: legacy state has no block provenance; only uniquely identifiable actors can share until native room re-entry"); return; }
  const auto view = WalletGameplayView(process.Memory());
  if (!mSettledBlocks.RestoreReceipt(process.Memory(), *receipt, view.Play))
    throw std::runtime_error("savestate block provenance does not match restored scene/setup/quest/room/source/native profile");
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
  FinishWalletAuthority();
  if (mSession && mSession->State() != Lan::SessionState::Idle) {
    mSession->Leave();
    mSession->Poll();
  }
  mCopiedEnemyHits->EndSession();
  // The session before the transport it sends through.
  mSession.reset();
  mTransport.reset();
  mProgress.Reset();
  mPuzzles.Reset();
  mSettledBlocks.EndSession();
  mWalletAuthority = std::make_shared<LanWallet::Authority>();
  mWalletState = {};
  mWalletEvents.CancelTransient();
  mWalletReply.reset();
  mWalletGameplay = false;
  mWalletReload = false;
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
  SetMessage(Tr("split screen: the link ended (player 2 left)"));
  std::lock_guard lock(mMutex);
  mStatus.Name = mName;
  mStatus.Linked = false;
}

void LanMultiplayer::RunLink(std::uint64_t nowMs) {
  if (mSession->State() != Lan::SessionState::Idle || nowMs < mLinkRetryMs) return;
  mLinkRetryMs = nowMs + 1000U;
  if (!mLinkHost) {
    if (mSession->Host(mLinkName, 2))
      SetMessage(TrFormat("split screen: hosting the other half's game as %s", mSession->LocalName().c_str()));
    else
      SetMessage(Tr("split screen: could not open the in-process link"));
  } else if (mSession->Join(*mLinkHost, mLinkName)) {
    SetMessage(TrFormat("split screen: joining the other half's game as %s", mLinkName.c_str()));
  }
}

void LanMultiplayer::Tick(NativeA32Process &process) {
  mRoomSpawns.Refresh(process.Memory());
  ApplyWalletClosure(process.Memory());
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
      mCopiedEnemyHits->EndSession();
      mSession.reset();
      mTransport.reset();
      mProgress.Reset();
      mPuzzles.Reset();
      mSettledBlocks.EndSession();
    }
  }
  mCopiedEnemyHits->Tick(process, mSession.get());
  ApplyWalletClosure(process.Memory());
  if (!mSession || (mSession->State() != Lan::SessionState::Host && mSession->State() != Lan::SessionState::Client))
    TrackWalletContext(WalletGameplayView(process.Memory()));
  UpdateTags(process);
  PublishStatus();
}

void LanMultiplayer::OnSavestateLoaded() {
  mRoomSpawns.Reset();
  mProgress.Reset();
  mPuzzles.Reset();
  mSettledBlocks.Reset();
  mCopiedEnemyHits->Reset();
  mWalletEvents.Reset();
  mWalletReload = true;
  mWalletRestoreReceipt.reset();
}

void LanMultiplayer::ShareWalletAuthority(LanMultiplayer &host) {
  // The wire and wallet have the same per-join lifetime. Never alias a save
  // writer or any guest memory; only this mutex-protected ledger is shared.
  mWalletAuthority = host.mWalletAuthority;
}

std::optional<std::uint32_t> LanMultiplayer::OnCopiedEnemyHitHook(std::uint32_t pc, oot3d::recomp::a32::GuestState &state,
                                                               NativeA32Memory &memory) {
  mRoomSpawns.Observe(pc, state, memory);
  static const auto pcs = [] {
    auto result = CopiedEnemyHits::Runtime::HookPcs();
    std::sort(result.begin(), result.end());
    return result;
  }();
  return std::binary_search(pcs.begin(), pcs.end(), pc) ? mCopiedEnemyHits->Hook(pc, state, memory) : std::nullopt;
}

bool LanMultiplayer::PrepareWalletSave(NativeA32Memory &memory) {
  if (!WalletCaptureSafe()) return false;
  ApplyWalletClosure(memory);
  if (mWalletState.Epoch == 0U || !mWalletGameplay) return true;
  if (mSession && (mSession->State() == Lan::SessionState::Host || mSession->State() == Lan::SessionState::Client))
    SyncWallet(memory, WalletGameplayView(memory));
  ApplyWalletClosure(memory);
  if (mWalletState.Epoch == 0U) return true;
  return LanWallet::Project(memory, mWalletState);
}

bool LanMultiplayer::ValidateWalletReceipt(const std::optional<LanWallet::Receipt> &receipt, std::string *error) {
  const bool active = mSession && (mSession->State() == Lan::SessionState::Host ||
                                 mSession->State() == Lan::SessionState::Client);
  const auto fail = [&](const char *message) { if (error) *error = message; return false; };
  if (active && !WalletCaptureSafe()) return fail("Finish the current wallet transaction before loading a state.");
  if (active && mSession->State() == Lan::SessionState::Host && mWalletAuthority->HasReservations())
    return fail("Another player's purchase is still in progress; finish it before the host resets the world.");
  if (!receipt) return !active || fail("This older state has no shared-wallet receipt; end multiplayer before loading it.");
  if (receipt->Amount == 0U) return *receipt == LanWallet::Receipt{};
  if (receipt->Amount > 500U || receipt->Player >= 4U || receipt->Epoch == 0U ||
      receipt->Generation == 0U || receipt->Sequence == 0U || !LanWallet::NativeEvents::PrepaidSource(receipt->Source))
    return fail("The saved native wallet receipt is invalid.");
  if (!active) return true; // saved native balance already includes this paid continuation
  if (receipt->Player != mSession->LocalPlayer()) return fail("This prepaid wallet state belongs to another player.");
  if (mSession->State() == Lan::SessionState::Host) return true; // explicit host restore starts a new epoch
  if (mWalletState.Epoch == 0U || mWalletState.Connection[receipt->Player] != mSession->LocalConnectionToken())
    return fail("This prepaid wallet state belongs to a different connection.");
  if (receipt->Epoch != mWalletState.Epoch || receipt->Generation != mWalletState.Generation[receipt->Player])
    return fail("This prepaid wallet state belongs to an old multiplayer epoch.");
  const bool paid = mLinked ? mWalletAuthority->Paid(*receipt) :
      WalletTransaction(LanWallet::Op::CheckReceipt, receipt->Amount,
          (std::uint64_t(receipt->Sequence) << 32U) | receipt->Source).Accepted;
  return paid || fail("The host cannot confirm this state's prepaid wallet transaction.");
}

void LanMultiplayer::RestoreWalletReceipt(const std::optional<LanWallet::Receipt> &receipt, NativeA32Process &process) {
  mWalletRestoreReceipt = receipt;
  mWalletEvents.RestoreReceipt(receipt.value_or(LanWallet::Receipt{}));
  if (mSession && (mSession->State() == Lan::SessionState::Host || mSession->State() == Lan::SessionState::Client)) {
    SyncWallet(process.Memory(), WalletGameplayView(process.Memory()));
  } else {
    mWalletFinalProjection.reset(); // an offline rewind restores its own saved native balance
    TrackWalletContext(WalletGameplayView(process.Memory()), true);
    mWalletReload = false;
    mWalletRestoreReceipt.reset();
  }
}

void LanMultiplayer::PublishWallet(const LanWallet::Reply &reply) {
  mWalletState = reply.Wallet;
  if (mLinked) return; // linked worlds read the same authority; no duplicate packet/copy
  mSession->Send(Lan::kAllPlayers, Lan::Channel::Reliable, LanWallet::Wire::Encode(reply));
}

void LanMultiplayer::FinishWalletAuthority() {
  if (mWalletState.Epoch != 0U) {
    if (mOwnsWalletAuthority) {
      mWalletFinalProjection = mWalletAuthority->Close();
    } else if (mLinked) {
      const auto final = mWalletAuthority->Snapshot();
      if (final.Epoch == 0U || (final.Epoch >> 32U) == (mWalletState.Epoch >> 32U)) {
        mWalletFinalProjection = mWalletState;
        mWalletFinalProjection->Balance = final.Balance;
        mWalletFinalProjection->Capacity = final.Capacity;
      }
    } else {
      mWalletFinalProjection = mWalletState;
    }
  }
  mOwnsWalletAuthority = false;
  mWalletState = {};
  mWalletEvents.CancelTransient();
  if (!mWalletRequestInFlight) mWalletReply.reset();
}

void LanMultiplayer::ApplyWalletClosure(NativeA32Memory &memory) {
  if (!mWalletFinalProjection) return;
  if (!LanWallet::Project(memory, *mWalletFinalProjection))
    throw std::runtime_error("shared wallet: final native projection failed");
  mWalletFinalProjection.reset();
}

LanWallet::TransactionResult LanMultiplayer::WalletTransaction(
    LanWallet::Op operation, std::uint16_t amount, std::uint64_t reward) {
  if (!mSession || mWalletState.Epoch == 0U) return {};
  const auto player = mSession->LocalPlayer();
  if (player >= 4U) return {};
  // Welcome may precede the wallet join event by one poll. Generation zero
  // cannot transact, and another connection cannot borrow a reused player id.
  while (mSession->State() == Lan::SessionState::Client && mWalletState.Generation[player] == 0U) {
    HandleEvents(mLinked ? mSession->Poll(mLinkClock.Now(NowMs())) : mSession->Poll());
    if (mLinked) {
      const auto current = mWalletAuthority->Snapshot();
      if ((current.Epoch >> 32U) == mSession->SessionId()) mWalletState = current;
    }
    if (mWalletState.Epoch == 0U) return {};
    if (mWalletState.Generation[player] == 0U) std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  if ((mWalletState.Epoch >> 32U) != mSession->SessionId() ||
      mWalletState.Connection[player] != mSession->LocalConnectionToken()) {
    FinishWalletAuthority();
    return {};
  }
  if (mSession->State() == Lan::SessionState::Host || mLinked) {
    const auto reply = mWalletAuthority->ApplyLocal(player, mSession->LocalConnectionToken(), operation, amount, reward);
    mWalletState = reply.Wallet;
    if (mSession->State() == Lan::SessionState::Host) PublishWallet(reply);
    const LanWallet::Request identity{reply.RequestEpoch, reply.Wallet.Generation[player], reply.Sequence,
        operation, amount, reward, mSession->LocalConnectionToken()};
    return LanWallet::TransactionOutcome(identity, player, reply.Accepted);
  }
  while (mSession->State() == Lan::SessionState::Client && mWalletState.Epoch != 0U) {
    const LanWallet::Request request{mWalletState.Epoch, mWalletState.Generation[player],
        mWalletState.Sequence[player] + 1U, operation, amount, reward, mSession->LocalConnectionToken()};
    mWalletReply.reset();
    mWalletRequestInFlight = true;
    if (!mSession->Send(0U, Lan::Channel::Reliable, LanWallet::Wire::Encode(request))) {
      mWalletRequestInFlight = false;
      return {};
    }
    LanWallet::TransactionResult result;
    bool correlated = false;
    while (mSession->State() == Lan::SessionState::Client) {
      HandleEvents(mSession->Poll());
      if (mWalletReply && mWalletReply->RequestEpoch == request.Epoch &&
          mWalletReply->Player == player && mWalletReply->Sequence == request.Sequence) {
        result = LanWallet::TransactionOutcome(request, player, mWalletReply->Accepted);
        correlated = true;
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    mWalletRequestInFlight = false;
    mWalletReply.reset();
    if (result) return result;
    // A correlated old-epoch rejection proves this genuine native credit was
    // NOT applied. Linearize it in the new epoch, never echo an accepted event.
    if (operation != LanWallet::Op::Credit || !correlated || mWalletState.Epoch == request.Epoch ||
        mWalletState.Connection[player] != mSession->LocalConnectionToken()) return {};
  }
  return {};
}

void LanMultiplayer::TrackWalletContext(const LanProgress::SceneView &view, bool restored) {
  if (!restored && ((!view.Gameplay && mWalletGameplay) || (view.Gameplay && mWalletScene != 0xFFFFU &&
      view.Scene != mWalletScene))) mWalletEvents.Reset();
  mWalletGameplay = view.Gameplay;
  mWalletScene = view.Gameplay ? view.Scene : 0xFFFFU;
}

void LanMultiplayer::SyncWallet(NativeA32Memory &memory, const LanProgress::SceneView &view) {
  std::uint32_t upgrades = 0U;
  const auto play = view.Play;
  const bool gameplay = view.Gameplay;
  if (!gameplay) {
    if (mWalletState.Epoch != 0U && mWalletState.Reserved[mSession->LocalPlayer()] != 0U)
      WalletTransaction(LanWallet::Op::Cancel, 0U, 0U);
    mWalletGameplay = false;
    if (!mWalletReload) mWalletEvents.Reset();
    mWalletScene = 0xFFFFU;
    return;
  }
  if (mWalletScene != 0xFFFFU && mWalletScene != view.Scene && !mWalletReload) mWalletEvents.Reset();
  mWalletScene = view.Scene;
  if (!memory.Read32(LanWallet::kUpgrades, &upgrades)) return;
  const bool host = mSession->State() == Lan::SessionState::Host;
  if (host && (mWalletState.Epoch == 0U || mWalletReload || !mWalletGameplay)) {
    std::uint16_t balance = 0U;
    if (!memory.Read16(LanWallet::kRupees, &balance)) return;
    // A world/host reset is serialized AFTER already-authorized native
    // charges. New price checks are refused while that short fence drains;
    // existing reliable/in-process commits and departures still complete.
    mWalletAuthority->BeginReset();
    if (mWalletState.Epoch != 0U && mWalletState.Reserved[0] != 0U)
      WalletTransaction(LanWallet::Op::Cancel, 0U, 0U);
    while (mWalletAuthority->HasReservations() && mSession->State() == Lan::SessionState::Host) {
      HandleEvents(mLinked ? mSession->Poll(mLinkClock.Now(NowMs())) : mSession->Poll());
      if (mWalletAuthority->HasReservations()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (mSession->State() != Lan::SessionState::Host) return;
    // Host CURRENT native balance only. A copied P2 saved slot and its queued
    // animation are never income. Host file/state loads start a fresh epoch;
    // client loads merely adopt the still-live committed host authority.
    const auto epoch = (std::uint64_t(mSession->SessionId()) << 32U) | ++mWalletEpoch;
    const auto savedReceipt = mWalletRestoreReceipt.value_or(mWalletEvents.SavedReceipt());
    mWalletAuthority->Start(epoch, balance, LanWallet::Cap(upgrades), mSession->LocalConnectionToken());
    mOwnsWalletAuthority = true;
    // A previously-opened persistent chest/collectible in a copied save is
    // not a new pickup. Seed claims from the host's persisted/live flag banks.
    const auto currentScene = view.Scene;
    for (std::uint16_t scene = 0U; scene < LanProgress::kSceneCount; ++scene) {
      for (const auto field : {0U, 3U}) {
        std::uint32_t flags = 0U, live = 0U;
        if (!memory.Read32(LanProgress::kSaveContext + LanProgress::kSceneFlagsOffset +
            scene * LanProgress::kSceneFlagsStride + 4U * field, &flags)) continue;
        if (scene == currentScene && memory.Read32(play + LanProgress::kLiveSceneFlagOffsets[field], &live)) flags |= live;
        for (unsigned flag = field == 0U ? 0U : 1U; flag < 32U; ++flag)
          if ((flags & (1U << flag)) != 0U)
            mWalletAuthority->RememberReward((std::uint64_t(field == 0U ? 1U : 2U) << 32U) |
                (std::uint64_t(scene) << 8U) | flag);
      }
    }
    for (const auto &peer : mSession->Players()) if (peer.Id != 0U)
      mWalletAuthority->Join(peer.Id, mSession->PlayerConnectionToken(peer.Id));
    mWalletEvents.Reset();
    if (savedReceipt.Amount != 0U) mWalletEvents.RestoreReceipt(mWalletAuthority->AdoptSeedReceipt(savedReceipt));
    PublishWallet({mWalletAuthority->Snapshot()});
  } else if (host || mLinked) {
    const auto current = mWalletAuthority->Snapshot();
    if (current.Epoch != 0U && (current.Epoch >> 32U) == mSession->SessionId() &&
        (current.Generation[mSession->LocalPlayer()] == 0U ||
         current.Connection[mSession->LocalPlayer()] == mSession->LocalConnectionToken())) {
      const bool changed = current.Revision != mWalletState.Revision || current.Epoch != mWalletState.Epoch;
      if (current.Epoch != mWalletState.Epoch) {
        const auto paidContinuation = mWalletEvents.SavedReceipt();
        mWalletEvents.Reset();
        mWalletEvents.RestoreReceipt(paidContinuation);
      }
      mWalletState = current;
      if (host && changed) PublishWallet({current});
    }
    else if (!host && mWalletState.Epoch != 0U) FinishWalletAuthority();
  }
  if (mWalletState.Epoch != 0U) {
    if (mWalletReload && !host) WalletTransaction(LanWallet::Op::Cancel, 0U, 0U);
    if (!host && mWalletRestoreReceipt) mWalletEvents.RestoreReceipt(*mWalletRestoreReceipt);
    const auto receipt = mWalletEvents.SavedReceipt();
    if (!host && receipt.Amount != 0U && (receipt.Epoch != mWalletState.Epoch ||
        receipt.Generation != mWalletState.Generation[mSession->LocalPlayer()])) {
      const auto adopted = WalletTransaction(LanWallet::Op::AdoptReceipt, receipt.Amount, receipt.Source);
      if (!adopted) {
        if (mWalletState.Epoch == 0U || mSession->State() != Lan::SessionState::Client) {
          ApplyWalletClosure(memory);
          mWalletEvents.CancelTransient();
          return;
        }
        throw std::runtime_error("shared wallet: paid native continuation could not rejoin");
      }
      mWalletEvents.RestoreReceipt(adopted.Payment);
    }
    if (LanWallet::Cap(upgrades) > mWalletState.Capacity)
      WalletTransaction(LanWallet::Op::Upgrade, LanWallet::Cap(upgrades), 0U);
    if (mWalletState.Epoch != 0U && !LanWallet::Project(memory, mWalletState))
      throw std::runtime_error("shared wallet: native projection failed");
    ApplyWalletClosure(memory);
  }
  mWalletGameplay = true;
  mWalletReload = false;
  mWalletRestoreReceipt.reset();
}

void LanMultiplayer::OnWalletHook(std::uint32_t pc, oot3d::recomp::a32::GuestState &state, NativeA32Memory &memory) {
  if (!LanWallet::HookPc(pc) || !mWalletEvents.ShouldObserve(pc)) return;
  ApplyWalletClosure(memory);
  const auto view = WalletGameplayView(memory);
  if (!view.Gameplay) {
    if (!mWalletReload) mWalletEvents.Reset();
    mWalletGameplay = false;
    mWalletScene = 0xFFFFU;
    return;
  }
  if (mWalletScene != 0xFFFFU && mWalletScene != view.Scene && !mWalletReload) mWalletEvents.Reset();
  const bool active = mSession && (mSession->State() == Lan::SessionState::Host ||
                                 mSession->State() == Lan::SessionState::Client);
  if (active && (mWalletState.Epoch == 0U || !mWalletGameplay || mWalletReload)) SyncWallet(memory, view);
  mWalletScene = view.Scene;
  if (!active || mWalletState.Epoch == 0U) {
    mWalletEvents.ApplyStandalone(pc, state, memory);
    return;
  }
  if (mLinked) {
    const auto current = mWalletAuthority->Snapshot();
    if (current.Epoch == 0U || (current.Epoch >> 32U) != mSession->SessionId() ||
        (current.Generation[mSession->LocalPlayer()] != 0U &&
         current.Connection[mSession->LocalPlayer()] != mSession->LocalConnectionToken())) {
      FinishWalletAuthority();
      ApplyWalletClosure(memory);
      mWalletEvents.ApplyStandalone(pc, state, memory);
      return;
    }
    mWalletState = current;
  }
  std::uint32_t upgrades = 0U;
  if (memory.Read32(LanWallet::kUpgrades, &upgrades) && LanWallet::Cap(upgrades) > mWalletState.Capacity)
    WalletTransaction(LanWallet::Op::Upgrade, LanWallet::Cap(upgrades), 0U);
  if (mWalletState.Epoch == 0U || mSession->State() == Lan::SessionState::Idle) {
    ApplyWalletClosure(memory);
    mWalletEvents.ApplyStandalone(pc, state, memory);
    mWalletEvents.CancelTransient();
    return;
  }
  const bool observed = mWalletEvents.Observe(pc, state, memory, mWalletState, mSession->LocalPlayer(),
      [&](auto operation, auto amount, auto reward) {
        return WalletTransaction(operation, amount, reward);
      });
  if (!mSession || mWalletState.Epoch == 0U || (mSession->State() != Lan::SessionState::Host &&
      mSession->State() != Lan::SessionState::Client)) {
    ApplyWalletClosure(memory);
    if (!observed) mWalletEvents.ApplyStandalone(pc, state, memory);
    mWalletEvents.CancelTransient();
    return;
  }
  if (!observed) throw std::runtime_error("shared wallet: native transaction could not commit");
  if (!LanWallet::Project(memory, mWalletState)) throw std::runtime_error("shared wallet: native projection failed");
}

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
