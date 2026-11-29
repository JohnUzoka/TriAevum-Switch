// LAN session (oot3d_lan_session.h).
//
// Wire format, protocol version 1. Every datagram is one packet; integers are
// little-endian, names are u8 length + UTF-8 bytes (at most 16). Packets are
// at most 12 + 12 + 1024 bytes (reliable) or 12 + 6 + 1400 (unreliable), so
// they stay below a 1500-byte Ethernet/Wi-Fi MTU without IP fragmentation.
//
//   Header (12 bytes, frozen across versions):
//     0  u8[4] magic "O3LN"
//     4  u8    protocol version
//     5  u8    type
//     6  u8    sender player id (0xFE = none yet)
//     7  u8    reserved, 0
//     8  u32   session id (random, nonzero; 0 in Hello)
//
//   1 Beacon      host -> broadcast:discovery port, every ~1 s
//                 u16 game port, u8 players, u8 max players, name host name
//   2 Hello       client -> host, every 250 ms until answered
//                 u32 nonce (frozen), name player name
//   3 Welcome     host -> client: u32 nonce, u8 player id, u8 max players,
//                 name assigned name (suffixed " 2".." 4" if taken)
//   4 Reject      host -> client (frozen): u32 nonce, u8 reason
//                 (1 full, 2 version mismatch, 3 bad request)
//   5 Reliable    u32 seq, u8 kind, u8 origin, u8 target, u16 fragment index,
//                 u16 fragment count, payload (<= 1024 bytes)
//                 kind 0 user message; 1 player joined (host -> client:
//                 u8 id, name); 2 player left (host -> client: u8 id, u8 reason)
//   6 Ack         u32 next expected seq, u32 mask (bit i: seq next+1+i received)
//   7 Unreliable  u32 seq, u8 origin, u8 target, payload (<= 1400 bytes)
//   8 Ping        empty; sent after 1 s without other traffic to a peer
//   9 Bye         u8 reason; sent three times on Leave
//  10 Probe       browser -> any address:game port, empty (any version, session
//                 id 0); a host answers with its Beacon, unicast to the probe's
//                 source (at most 64 answers a second)
//
// Reliable: each direction of each host<->client link numbers its fragments
// from 0; up to 64 unacknowledged fragments are in flight and each is resent
// every 100 ms until acknowledged; the receiver buffers up to 256 fragments
// ahead and delivers in order, a message being its fragments 0..count-1.
// Unreliable: one counter per sender; the host relays a client's datagram with
// its seq unchanged and every receiver drops a seq not newer than the last
// delivered from that origin.
#include "oot3d_lan_session.h"

#include <algorithm>
#include <chrono>

namespace Oot3dNativeGame::Lan {
namespace {

constexpr std::array<std::uint8_t, 4> kMagic{'O', '3', 'L', 'N'};
constexpr std::size_t kHeaderBytes = 12;
constexpr std::size_t kSendWindow = 64;
constexpr std::uint32_t kReceiveWindow = 256;
constexpr std::uint32_t kMaxFragments = (kMaxReliablePayload + kFragmentPayload - 1) / kFragmentPayload;
constexpr int kMaxReceivesPerPoll = 1024;
constexpr int kByeRepeats = 3;

enum PacketType : std::uint8_t {
  kBeacon = 1,
  kHello = 2,
  kWelcome = 3,
  kReject = 4,
  kReliable = 5,
  kAck = 6,
  kUnreliable = 7,
  kPing = 8,
  kBye = 9,
  kProbe = 10,
};

enum ReliableKind : std::uint8_t { kUserMessage = 0, kPlayerJoined = 1, kPlayerLeft = 2 };

struct Writer {
  std::vector<std::uint8_t> &Out;
  void U8(std::uint8_t value) { Out.push_back(value); }
  void U16(std::uint16_t value) {
    U8(static_cast<std::uint8_t>(value));
    U8(static_cast<std::uint8_t>(value >> 8));
  }
  void U32(std::uint32_t value) {
    U16(static_cast<std::uint16_t>(value));
    U16(static_cast<std::uint16_t>(value >> 16));
  }
  void Bytes(std::span<const std::uint8_t> bytes) { Out.insert(Out.end(), bytes.begin(), bytes.end()); }
  void Name(std::string_view name) {
    U8(static_cast<std::uint8_t>(name.size()));
    Out.insert(Out.end(), name.begin(), name.end());
  }
};

struct Reader {
  std::span<const std::uint8_t> In;
  std::size_t Pos = 0;
  bool Ok = true;
  std::uint8_t U8() {
    if (Pos >= In.size()) {
      Ok = false;
      return 0;
    }
    return In[Pos++];
  }
  std::uint16_t U16() {
    const std::uint16_t low = U8();
    return static_cast<std::uint16_t>(low | (U8() << 8));
  }
  std::uint32_t U32() {
    const std::uint32_t low = U16();
    return low | (static_cast<std::uint32_t>(U16()) << 16);
  }
  std::string Name() {
    const std::size_t length = U8();
    if (!Ok || length > kMaxNameBytes || In.size() - Pos < length) {
      Ok = false;
      return {};
    }
    std::string out(reinterpret_cast<const char *>(In.data() + Pos), length);
    Pos += length;
    return out;
  }
  std::span<const std::uint8_t> Rest() {
    const auto rest = In.subspan(Pos);
    Pos = In.size();
    return rest;
  }
};

struct Header {
  std::uint8_t Version = 0;
  std::uint8_t Type = 0;
  std::uint8_t Sender = kNoPlayer;
  std::uint32_t SessionId = 0;
};

void WriteHeader(std::vector<std::uint8_t> &out, std::uint8_t type, std::uint8_t sender, std::uint32_t sessionId) {
  out.clear();
  Writer writer{out};
  writer.Bytes(kMagic);
  writer.U8(kProtocolVersion);
  writer.U8(type);
  writer.U8(sender);
  writer.U8(0);
  writer.U32(sessionId);
}

// The header of bytes; reader then points at the body.
std::optional<Header> ReadHeader(Reader &reader) {
  if (reader.In.size() < kHeaderBytes || !std::equal(kMagic.begin(), kMagic.end(), reader.In.begin()))
    return std::nullopt;
  reader.Pos = kMagic.size();
  Header header;
  header.Version = reader.U8();
  header.Type = reader.U8();
  header.Sender = reader.U8();
  reader.U8();
  header.SessionId = reader.U32();
  return header;
}

bool SeqBefore(std::uint32_t a, std::uint32_t b) { return static_cast<std::int32_t>(a - b) < 0; }

std::string TruncateUtf8(std::string text, std::size_t limit) {
  if (text.size() <= limit) return text;
  std::size_t length = limit;
  while (length > 0 && (static_cast<std::uint8_t>(text[length]) & 0xC0U) == 0x80U) --length;
  text.resize(length);
  return text;
}

std::string SanitizeName(std::string_view name) {
  std::string out;
  for (const char c : name) {
    const auto byte = static_cast<std::uint8_t>(c);
    if (byte >= 0x20U && byte != 0x7FU) out.push_back(c);
  }
  const std::size_t first = out.find_first_not_of(' ');
  if (first == std::string::npos) return "Player";
  out = out.substr(first, out.find_last_not_of(' ') - first + 1);
  out = TruncateUtf8(std::move(out), kMaxNameBytes);
  return out.empty() ? "Player" : out;
}

bool SameName(std::string_view a, std::string_view b) {
  const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) {
           return lower(x) == lower(y);
         });
}

std::string UniqueName(const std::string &base, const std::vector<PlayerInfo> &players) {
  const auto taken = [&](const std::string &name) {
    return std::any_of(players.begin(), players.end(), [&](const PlayerInfo &p) { return SameName(p.Name, name); });
  };
  if (!taken(base)) return base;
  for (int number = 2;; ++number) {
    const std::string suffix = " " + std::to_string(number);
    std::string candidate = TruncateUtf8(base, kMaxNameBytes - suffix.size()) + suffix;
    if (!taken(candidate)) return candidate;
  }
}

DisconnectReason FromReject(std::uint8_t reason) {
  switch (static_cast<RejectReason>(reason)) {
  case RejectReason::Full: return DisconnectReason::Full;
  case RejectReason::VersionMismatch: return DisconnectReason::VersionMismatch;
  default: return DisconnectReason::BadRequest;
  }
}

} // namespace

std::vector<std::uint8_t> EncodeBeacon(const Beacon &beacon) {
  std::vector<std::uint8_t> out;
  WriteHeader(out, kBeacon, 0, beacon.SessionId);
  out[4] = beacon.Version;
  Writer writer{out};
  writer.U16(beacon.GamePort);
  writer.U8(beacon.Players);
  writer.U8(beacon.MaxPlayers);
  writer.Name(TruncateUtf8(beacon.HostName, kMaxNameBytes));
  return out;
}

std::optional<Beacon> ParseBeacon(std::span<const std::uint8_t> bytes) {
  Reader reader{bytes};
  const auto header = ReadHeader(reader);
  if (!header || header->Type != kBeacon || header->SessionId == 0) return std::nullopt;
  Beacon beacon;
  beacon.Version = header->Version;
  beacon.SessionId = header->SessionId;
  beacon.GamePort = reader.U16();
  beacon.Players = reader.U8();
  beacon.MaxPlayers = reader.U8();
  beacon.HostName = reader.Name();
  if (!reader.Ok || beacon.GamePort == 0) return std::nullopt;
  return beacon;
}

void BroadcastTargets(std::span<const Subnet> subnets, std::uint16_t port, std::vector<Address> *targets) {
  targets->assign(1, Address{kLimitedBroadcastIp, port});
  for (const Subnet &subnet : subnets) {
    if (subnet.Mask == 0 || subnet.Mask == 0xFFFFFFFFU) continue;
    const Address directed{subnet.Ip | ~subnet.Mask, port};
    if (std::find(targets->begin(), targets->end(), directed) == targets->end()) targets->push_back(directed);
  }
}

std::vector<std::uint32_t> SweepTargets(std::span<const Subnet> subnets) {
  std::vector<std::uint32_t> out;
  std::vector<Subnet> swept; // networks already listed (two adapters on one network)
  for (const Subnet &subnet : subnets) {
    // Narrower than /30 has no other host; wider than /24 is cut to the /24.
    const std::uint32_t mask = subnet.Mask < 0xFFFFFF00U ? 0xFFFFFF00U : subnet.Mask;
    const std::uint32_t hosts = ~mask; // the last is the broadcast
    const Subnet network{subnet.Ip & mask, mask};
    if (subnet.Ip == 0 || hosts < 3U || std::find(swept.begin(), swept.end(), network) != swept.end()) continue;
    swept.push_back(network);
    for (std::uint32_t host = 1; host < hosts && out.size() < kMaxSweepAddresses; ++host) {
      const std::uint32_t ip = network.Ip | host;
      if (ip != subnet.Ip) out.push_back(ip);
    }
  }
  return out;
}

Session::Session(Transport &transport, SessionConfig config) : mTransport(transport), mConfig(config) {
  std::uint64_t seed = config.RandomSeed;
  if (seed == 0) {
    seed = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) ^
           static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count()) ^
           reinterpret_cast<std::uintptr_t>(this);
  }
  mRandomState = static_cast<std::uint32_t>(seed ^ (seed >> 32)) | 1U;
}

Session::~Session() { Leave(); }

std::uint32_t Session::NextRandom() {
  for (;;) {
    std::uint32_t x = mRandomState; // xorshift32
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    mRandomState = x;
    if (x != 0) return x;
  }
}

std::uint16_t Session::LocalPort() const { return mSocket ? mSocket->LocalPort() : 0; }

bool Session::Host(std::string_view name, int maxPlayers) {
  if (mState != SessionState::Idle) return false;
  mSocket = mTransport.Open(mConfig.GamePort, false);
  if (!mSocket && mConfig.GamePort != 0) mSocket = mTransport.Open(0, false);
  if (!mSocket) return false;
  mState = SessionState::Host;
  mSessionId = NextRandom();
  mLocalId = 0;
  mMaxPlayers = static_cast<std::uint8_t>(std::clamp(maxPlayers, 1, kMaxPlayers));
  mLocalName = SanitizeName(name);
  mPlayers.assign(1, PlayerInfo{0, mLocalName});
  mLastUnreliable.fill(std::nullopt);
  mUnreliableSeq = 0;
  mLastBeaconMs.reset();
  return true;
}

bool Session::Join(const Address &host, std::string_view name) {
  if (mState != SessionState::Idle || host.Ip == 0 || host.Port == 0) return false;
  mSocket = mTransport.Open(0, false);
  if (!mSocket) return false;
  mState = SessionState::Joining;
  mHostAddress = host;
  mNonce = NextRandom();
  mSessionId = 0;
  mLocalId = kNoPlayer;
  mLocalName = SanitizeName(name);
  mPlayers.clear();
  mLastUnreliable.fill(std::nullopt);
  mUnreliableSeq = 0;
  mJoinStartMs.reset();
  mLastHelloMs.reset();
  return true;
}

bool Session::Join(std::string_view address, std::string_view name) {
  const auto host = ParseAddress(address, kDefaultGamePort);
  return host && Join(*host, name);
}

void Session::Leave() {
  if (mState != SessionState::Idle) Disconnect(DisconnectReason::Left, true);
}

void Session::Disconnect(DisconnectReason reason, bool sayBye) {
  if (sayBye && mSocket) {
    for (auto &link : mLinks) {
      if (!link) continue;
      WriteHeader(mScratch, kBye, mLocalId, mSessionId);
      mScratch.push_back(static_cast<std::uint8_t>(LeaveReason::Left));
      for (int repeat = 0; repeat < kByeRepeats; ++repeat) mSocket->Send(link->Peer, mScratch);
    }
  }
  mSocket.reset();
  for (auto &link : mLinks) link.reset();
  mPlayers.clear();
  mState = SessionState::Idle;
  mSessionId = 0;
  mLocalId = kNoPlayer;
  mMaxPlayers = 0;
  Push(EventType::Disconnected).Disconnect = reason;
}

bool Session::StartBrowsing() {
  if (!mDiscovery) mDiscovery = mTransport.Open(mConfig.DiscoveryPort, true);
  if (!mProbe) {
    mProbe = mTransport.Open(0, false);
    mLastProbeMs.reset();
    mLastSweepMs.reset();
    mLastSweepStepMs.reset();
    mSweep.clear();
    mSweepNext = 0;
  }
  return Browsing();
}

void Session::StopBrowsing() {
  mDiscovery.reset();
  mProbe.reset();
  mSweep.clear();
  mSweepNext = 0;
  if (!mSessions.empty()) {
    mSessions.clear();
    Push(EventType::SessionListChanged);
  }
}

void Session::SetKnownHosts(std::vector<std::uint32_t> ips) {
  std::erase(ips, 0U);
  if (ips.size() > kMaxKnownHosts) ips.resize(kMaxKnownHosts);
  mKnownHosts = std::move(ips);
}

const std::vector<Event> &Session::Poll() {
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  return Poll(static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count()));
}

const std::vector<Event> &Session::Poll(std::uint64_t nowMs) {
  mDelivered.clear();
  mNowMs = nowMs;
  Address from;
  for (int count = 0; count < kMaxReceivesPerPoll && mSocket; ++count) {
    const auto size = mSocket->Receive(mReceive, &from);
    if (!size) break;
    HandlePacket(std::span<const std::uint8_t>(mReceive.data(), *size), from);
  }
  ReceiveDiscovery();
  UpdateSearch();
  UpdateTimers();
  Flush();
  ExpireSessions();
  std::swap(mDelivered, mQueue);
  return mDelivered;
}

void Session::HandlePacket(std::span<const std::uint8_t> bytes, const Address &from) {
  if (mState == SessionState::Host) {
    HandleHostPacket(bytes, from);
  } else if (mState == SessionState::Joining || mState == SessionState::Client) {
    HandleClientPacket(bytes, from);
  }
}

void Session::HandleHostPacket(std::span<const std::uint8_t> bytes, const Address &from) {
  Reader reader{bytes};
  const auto header = ReadHeader(reader);
  if (!header) return;
  const auto body = bytes.subspan(kHeaderBytes);
  if (header->Type == kProbe) {
    ReplyToProbe(from);
    return;
  }
  if (header->Type == kHello) {
    HandleHello(header->Version, body, from);
    return;
  }
  if (header->Version != kProtocolVersion || header->SessionId != mSessionId) return;
  Link *link = FindLink(from);
  if (link == nullptr || link->Id != header->Sender) return;
  link->LastHeardMs = mNowMs;
  switch (header->Type) {
  case kReliable: ReceiveReliable(*link, body); break;
  case kAck: ReceiveAck(*link, body); break;
  case kUnreliable: ReceiveUnreliable(*link, body); break;
  case kBye: RemovePlayer(link->Id, LeaveReason::Left); break;
  default: break;
  }
}

void Session::HandleHello(std::uint8_t version, std::span<const std::uint8_t> body, const Address &from) {
  Reader reader{body};
  const std::uint32_t nonce = reader.U32();
  if (!reader.Ok) return;
  if (version != kProtocolVersion) {
    SendReject(from, nonce, RejectReason::VersionMismatch);
    return;
  }
  const std::string requested = reader.Name();
  if (!reader.Ok) {
    SendReject(from, nonce, RejectReason::BadRequest);
    return;
  }
  if (Link *existing = FindLink(from)) {
    if (existing->Nonce == nonce) { // our Welcome was lost
      SendWelcome(*existing);
      return;
    }
    RemovePlayer(existing->Id, LeaveReason::Left); // the client restarted
  }
  if (mPlayers.size() >= mMaxPlayers) {
    SendReject(from, nonce, RejectReason::Full);
    return;
  }
  std::uint8_t id = 1;
  while (id < kMaxPlayers && mLinks[id]) ++id;
  if (id >= kMaxPlayers) {
    SendReject(from, nonce, RejectReason::Full);
    return;
  }
  Link &link = mLinks[id].emplace();
  link.Peer = from;
  link.Id = id;
  link.Nonce = nonce;
  link.LastHeardMs = mNowMs;
  link.LastSentMs = mNowMs;
  const std::string name = UniqueName(SanitizeName(requested), mPlayers);
  std::vector<std::uint8_t> entry;
  for (const PlayerInfo &player : mPlayers) { // the roster to the newcomer
    entry.clear();
    Writer writer{entry};
    writer.U8(player.Id);
    writer.Name(player.Name);
    QueueReliable(link, kPlayerJoined, mLocalId, id, entry);
  }
  entry.clear();
  Writer writer{entry};
  writer.U8(id);
  writer.Name(name);
  for (auto &other : mLinks) {
    if (other && other->Id != id) QueueReliable(*other, kPlayerJoined, mLocalId, other->Id, entry);
  }
  AddPlayer(id, name);
  SendWelcome(link);
  Push(EventType::PlayerJoined, id, name);
}

void Session::HandleClientPacket(std::span<const std::uint8_t> bytes, const Address &from) {
  if (from != mHostAddress) return;
  Reader reader{bytes};
  const auto header = ReadHeader(reader);
  if (!header) return;
  const auto body = bytes.subspan(kHeaderBytes);
  if (mState == SessionState::Joining) {
    if (header->Type == kReject) {
      const std::uint32_t nonce = reader.U32();
      const std::uint8_t reason = reader.U8();
      if (reader.Ok && nonce == mNonce) Disconnect(FromReject(reason), false);
      return;
    }
    if (header->Type != kWelcome || header->Version != kProtocolVersion || header->SessionId == 0) return;
    const std::uint32_t nonce = reader.U32();
    const std::uint8_t id = reader.U8();
    const std::uint8_t maxPlayers = reader.U8();
    std::string name = reader.Name();
    if (!reader.Ok || nonce != mNonce || id == 0 || id >= kMaxPlayers) return;
    mState = SessionState::Client;
    mSessionId = header->SessionId;
    mLocalId = id;
    mMaxPlayers = maxPlayers;
    mLocalName = name;
    mPlayers.assign(1, PlayerInfo{id, name});
    Link &link = mLinks[0].emplace();
    link.Peer = from;
    link.Id = 0;
    link.LastHeardMs = mNowMs;
    link.LastSentMs = mNowMs;
    Push(EventType::Connected, id, std::move(name));
    return;
  }
  if (header->Version != kProtocolVersion || header->SessionId != mSessionId || header->Sender != 0) return;
  Link &link = *mLinks[0];
  link.LastHeardMs = mNowMs;
  switch (header->Type) {
  case kReliable: ReceiveReliable(link, body); break;
  case kAck: ReceiveAck(link, body); break;
  case kUnreliable: ReceiveUnreliable(link, body); break;
  case kBye: Disconnect(DisconnectReason::HostLeft, false); break;
  default: break;
  }
}

void Session::ReceiveDiscovery() {
  if (mDiscovery) ReceiveBeacons(*mDiscovery);
  if (mProbe) ReceiveBeacons(*mProbe);
}

void Session::ReceiveBeacons(DatagramSocket &socket) {
  Address from;
  for (int count = 0; count < kMaxReceivesPerPoll; ++count) {
    const auto size = socket.Receive(mReceive, &from);
    if (!size) break;
    const auto beacon = ParseBeacon(std::span<const std::uint8_t>(mReceive.data(), *size));
    if (!beacon || (mState == SessionState::Host && beacon->SessionId == mSessionId)) continue;
    const Address host{from.Ip, beacon->GamePort};
    auto entry = std::find_if(mSessions.begin(), mSessions.end(), [&](const SessionInfo &s) { return s.Host == host; });
    if (entry == mSessions.end()) {
      entry = mSessions.insert(mSessions.end(), SessionInfo{});
      entry->Host = host;
    }
    if (entry->SessionId != beacon->SessionId || entry->HostName != beacon->HostName ||
        entry->Players != beacon->Players || entry->MaxPlayers != beacon->MaxPlayers ||
        entry->Version != beacon->Version)
      mSessionsChanged = true;
    entry->SessionId = beacon->SessionId;
    entry->HostName = beacon->HostName;
    entry->Players = beacon->Players;
    entry->MaxPlayers = beacon->MaxPlayers;
    entry->Version = beacon->Version;
    entry->Compatible = beacon->Version == kProtocolVersion;
    entry->LastSeenMs = mNowMs;
  }
}

void Session::UpdateSearch() {
  if (!mProbe) return;
  if (!mLastProbeMs || mNowMs - *mLastProbeMs >= mConfig.ProbeIntervalMs) {
    mLastProbeMs = mNowMs;
    mTransport.Subnets(&mSubnets);
    BroadcastTargets(mSubnets, mConfig.GamePort, &mBroadcastTargets);
    for (const Address &target : mBroadcastTargets) SendProbe(target);
    for (const std::uint32_t ip : mKnownHosts) SendProbe(Address{ip, mConfig.GamePort});
    for (const SessionInfo &session : mSessions) {
      const bool known = session.Host.Port == mConfig.GamePort &&
                         std::find(mKnownHosts.begin(), mKnownHosts.end(), session.Host.Ip) != mKnownHosts.end();
      if (!known) SendProbe(session.Host);
    }
  }
  if (!mLastSweepMs || mNowMs - *mLastSweepMs >= mConfig.SweepIntervalMs) {
    mLastSweepMs = mNowMs;
    mTransport.Subnets(&mSubnets);
    mSweep = SweepTargets(mSubnets);
    mSweepNext = 0;
    mLastSweepStepMs.reset();
  }
  if (mSweepNext < mSweep.size() && (!mLastSweepStepMs || mNowMs - *mLastSweepStepMs >= mConfig.SweepStepMs)) {
    mLastSweepStepMs = mNowMs;
    const std::size_t end = std::min<std::size_t>(mSweep.size(), mSweepNext + mConfig.SweepBatch);
    for (; mSweepNext < end; ++mSweepNext) SendProbe(Address{mSweep[mSweepNext], mConfig.GamePort});
  }
}

void Session::SendProbe(const Address &to) {
  if (to.Port == 0) return;
  WriteHeader(mScratch, kProbe, kNoPlayer, 0);
  mProbe->Send(to, mScratch);
  ++mProbesSent;
}

void Session::ReplyToProbe(const Address &from) {
  if (mNowMs - mReplyWindowMs >= 1000) {
    mReplyWindowMs = mNowMs;
    mRepliesInWindow = 0;
  }
  if (mRepliesInWindow >= kMaxProbeRepliesPerSecond) return;
  ++mRepliesInWindow;
  mSocket->Send(from, HostBeacon());
}

void Session::ExpireSessions() {
  const auto removed = std::remove_if(mSessions.begin(), mSessions.end(), [&](const SessionInfo &s) {
    return mNowMs - s.LastSeenMs >= mConfig.SessionExpiryMs;
  });
  if (removed != mSessions.end()) {
    mSessions.erase(removed, mSessions.end());
    mSessionsChanged = true;
  }
  if (mSessionsChanged) Push(EventType::SessionListChanged);
  mSessionsChanged = false;
}

void Session::ReceiveReliable(Link &link, std::span<const std::uint8_t> body) {
  Reader reader{body};
  const std::uint32_t seq = reader.U32();
  const std::uint8_t kind = reader.U8();
  const std::uint8_t origin = reader.U8();
  const std::uint8_t target = reader.U8();
  const std::uint16_t index = reader.U16();
  const std::uint16_t count = reader.U16();
  const auto payload = reader.Rest();
  if (!reader.Ok || count == 0 || index >= count || count > kMaxFragments || payload.size() > kFragmentPayload)
    return;
  link.AckDue = true; // duplicates too: the previous ack may have been lost
  if (SeqBefore(seq, link.NextExpected) || !SeqBefore(seq, link.NextExpected + kReceiveWindow)) return;
  if (seq != link.NextExpected) {
    link.Early.try_emplace(seq, InFragment{kind, origin, target, index, count, {payload.begin(), payload.end()}});
    return;
  }
  // DeliverReliable never removes a link, so link stays valid.
  AcceptFragment(link, kind, origin, target, index, count, payload);
  ++link.NextExpected;
  for (auto it = link.Early.find(link.NextExpected); it != link.Early.end(); it = link.Early.find(link.NextExpected)) {
    const InFragment fragment = std::move(it->second);
    link.Early.erase(it);
    AcceptFragment(link, fragment.Kind, fragment.Origin, fragment.Target, fragment.Index, fragment.Count,
                   fragment.Bytes);
    ++link.NextExpected;
  }
}

void Session::AcceptFragment(Link &link, std::uint8_t kind, std::uint8_t origin, std::uint8_t target,
                             std::uint16_t index, std::uint16_t count, std::span<const std::uint8_t> payload) {
  if (index == 0) {
    link.Assembling = true;
    link.Kind = kind;
    link.Origin = origin;
    link.Target = target;
    link.Count = count;
    link.NextIndex = 0;
    link.Message.clear();
  } else if (!link.Assembling || index != link.NextIndex || count != link.Count || kind != link.Kind ||
             origin != link.Origin || target != link.Target) {
    link.Assembling = false; // a broken stream; wait for the next message start
    return;
  }
  link.Message.insert(link.Message.end(), payload.begin(), payload.end());
  if (++link.NextIndex < link.Count) return;
  link.Assembling = false;
  DeliverReliable(link, kind, origin, target, std::move(link.Message));
  link.Message = {};
}

void Session::DeliverReliable(Link &link, std::uint8_t kind, std::uint8_t origin, std::uint8_t target,
                              std::vector<std::uint8_t> bytes) {
  if (mState == SessionState::Host) {
    if (kind != kUserMessage) return;
    origin = link.Id;
    if (target == kAllPlayers) {
      for (auto &other : mLinks)
        if (other && other->Id != origin) QueueReliable(*other, kUserMessage, origin, kAllPlayers, bytes);
    } else if (target != mLocalId) {
      if (target < kMaxPlayers && target != origin && mLinks[target])
        QueueReliable(*mLinks[target], kUserMessage, origin, target, bytes);
      return;
    }
    PushMessage(origin, Channel::Reliable, std::move(bytes));
    return;
  }
  Reader reader{bytes};
  switch (kind) {
  case kUserMessage:
    if (origin >= kMaxPlayers || origin == mLocalId) return;
    PushMessage(origin, Channel::Reliable, std::move(bytes));
    break;
  case kPlayerJoined: {
    const std::uint8_t id = reader.U8();
    std::string name = reader.Name();
    if (!reader.Ok || id >= kMaxPlayers || id == mLocalId) return;
    AddPlayer(id, name);
    Push(EventType::PlayerJoined, id, std::move(name));
    break;
  }
  case kPlayerLeft: {
    const std::uint8_t id = reader.U8();
    const std::uint8_t reason = reader.U8();
    const PlayerInfo *player = FindPlayer(id);
    if (!reader.Ok || player == nullptr || id == mLocalId) return;
    Push(EventType::PlayerLeft, id, player->Name).Leave =
        reason == static_cast<std::uint8_t>(LeaveReason::TimedOut) ? LeaveReason::TimedOut : LeaveReason::Left;
    std::erase_if(mPlayers, [&](const PlayerInfo &p) { return p.Id == id; });
    mLastUnreliable[id].reset();
    break;
  }
  default: break;
  }
}

void Session::ReceiveAck(Link &link, std::span<const std::uint8_t> body) {
  Reader reader{body};
  const std::uint32_t next = reader.U32();
  const std::uint32_t mask = reader.U32();
  if (!reader.Ok) return;
  const std::size_t limit = std::min(link.Outgoing.size(), kSendWindow);
  for (std::size_t i = 0; i < limit; ++i) {
    OutFragment &fragment = link.Outgoing[i];
    if (SeqBefore(fragment.Seq, next)) {
      fragment.Acked = true;
      continue;
    }
    const std::uint32_t distance = fragment.Seq - next;
    if (distance >= 1 && distance <= 32 && ((mask >> (distance - 1)) & 1U) != 0) fragment.Acked = true;
  }
  while (!link.Outgoing.empty() && link.Outgoing.front().Acked) link.Outgoing.pop_front();
}

bool Session::FreshUnreliable(std::uint8_t origin, std::uint32_t seq) {
  auto &last = mLastUnreliable[origin];
  if (last && !SeqBefore(*last, seq)) return false;
  last = seq;
  return true;
}

void Session::ReceiveUnreliable(Link &link, std::span<const std::uint8_t> body) {
  Reader reader{body};
  const std::uint32_t seq = reader.U32();
  std::uint8_t origin = reader.U8();
  const std::uint8_t target = reader.U8();
  const auto payload = reader.Rest();
  if (!reader.Ok || payload.size() > kMaxUnreliablePayload) return;
  if (mState == SessionState::Host) {
    origin = link.Id;
    if (!FreshUnreliable(origin, seq)) return;
    if (target == kAllPlayers) {
      for (auto &other : mLinks)
        if (other && other->Id != origin) SendUnreliable(*other, seq, origin, target, payload);
    } else if (target != mLocalId) {
      if (target < kMaxPlayers && target != origin && mLinks[target])
        SendUnreliable(*mLinks[target], seq, origin, target, payload);
      return;
    }
  } else if (origin >= kMaxPlayers || origin == mLocalId || !FreshUnreliable(origin, seq)) {
    return;
  }
  PushMessage(origin, Channel::Unreliable, {payload.begin(), payload.end()});
}

bool Session::Send(std::uint8_t target, Channel channel, std::span<const std::uint8_t> bytes) {
  if (mState != SessionState::Host && mState != SessionState::Client) return false;
  if (target == mLocalId || (target != kAllPlayers && FindPlayer(target) == nullptr)) return false;
  if (bytes.size() > (channel == Channel::Reliable ? kMaxReliablePayload : kMaxUnreliablePayload)) return false;
  const std::uint32_t seq = channel == Channel::Unreliable ? ++mUnreliableSeq : 0;
  for (auto &link : mLinks) {
    if (!link) continue;
    // A client's only link is the host, which relays; the host addresses each client.
    if (mState == SessionState::Host && target != kAllPlayers && link->Id != target) continue;
    if (channel == Channel::Reliable) {
      QueueReliable(*link, kUserMessage, mLocalId, target, bytes);
    } else {
      SendUnreliable(*link, seq, mLocalId, target, bytes);
    }
  }
  return true;
}

void Session::QueueReliable(Link &link, std::uint8_t kind, std::uint8_t origin, std::uint8_t target,
                            std::span<const std::uint8_t> bytes) {
  const std::size_t count = std::max<std::size_t>(1, (bytes.size() + kFragmentPayload - 1) / kFragmentPayload);
  for (std::size_t index = 0; index < count; ++index) {
    OutFragment &fragment = link.Outgoing.emplace_back();
    fragment.Seq = link.NextSendSeq++;
    WriteHeader(fragment.Packet, kReliable, mLocalId, mSessionId);
    Writer writer{fragment.Packet};
    writer.U32(fragment.Seq);
    writer.U8(kind);
    writer.U8(origin);
    writer.U8(target);
    writer.U16(static_cast<std::uint16_t>(index));
    writer.U16(static_cast<std::uint16_t>(count));
    const std::size_t offset = index * kFragmentPayload;
    writer.Bytes(bytes.subspan(offset, std::min(kFragmentPayload, bytes.size() - offset)));
  }
}

void Session::SendUnreliable(Link &link, std::uint32_t seq, std::uint8_t origin, std::uint8_t target,
                             std::span<const std::uint8_t> bytes) {
  WriteHeader(mScratch, kUnreliable, mLocalId, mSessionId);
  Writer writer{mScratch};
  writer.U32(seq);
  writer.U8(origin);
  writer.U8(target);
  writer.Bytes(bytes);
  SendTo(link, mScratch, false);
}

void Session::SendWelcome(const Link &link) {
  const PlayerInfo *player = FindPlayer(link.Id);
  WriteHeader(mScratch, kWelcome, mLocalId, mSessionId);
  Writer writer{mScratch};
  writer.U32(link.Nonce);
  writer.U8(link.Id);
  writer.U8(mMaxPlayers);
  writer.Name(player != nullptr ? player->Name : std::string{});
  mSocket->Send(link.Peer, mScratch);
}

void Session::SendReject(const Address &to, std::uint32_t nonce, RejectReason reason) {
  WriteHeader(mScratch, kReject, mLocalId, mSessionId);
  Writer writer{mScratch};
  writer.U32(nonce);
  writer.U8(static_cast<std::uint8_t>(reason));
  mSocket->Send(to, mScratch);
}

std::vector<std::uint8_t> Session::HostBeacon() const {
  return EncodeBeacon(Beacon{.SessionId = mSessionId,
                             .GamePort = mSocket->LocalPort(),
                             .Players = static_cast<std::uint8_t>(mPlayers.size()),
                             .MaxPlayers = mMaxPlayers,
                             .HostName = mLocalName});
}

void Session::SendBeacon() {
  const std::vector<std::uint8_t> packet = HostBeacon();
  mTransport.Subnets(&mSubnets);
  BroadcastTargets(mSubnets, mConfig.DiscoveryPort, &mBroadcastTargets);
  for (const Address &target : mBroadcastTargets) mSocket->Send(target, packet);
}

void Session::SendTo(Link &link, std::span<const std::uint8_t> packet, bool keepsAlive) {
  // Only a datagram that left counts as traffic: otherwise a peer whose sends
  // all fail would never ping and be timed out by the other side.
  if (mSocket->Send(link.Peer, packet) && keepsAlive) link.LastSentMs = mNowMs;
}

void Session::SendSimple(Link &link, std::uint8_t type) {
  WriteHeader(mScratch, type, mLocalId, mSessionId);
  SendTo(link, mScratch);
}

void Session::AddPlayer(std::uint8_t id, std::string name) {
  std::erase_if(mPlayers, [&](const PlayerInfo &p) { return p.Id == id; });
  const auto position =
      std::find_if(mPlayers.begin(), mPlayers.end(), [&](const PlayerInfo &p) { return p.Id > id; });
  mPlayers.insert(position, PlayerInfo{id, std::move(name)});
  mLastUnreliable[id].reset();
}

void Session::RemovePlayer(std::uint8_t id, LeaveReason reason) {
  const PlayerInfo *player = FindPlayer(id);
  if (player == nullptr) return;
  Push(EventType::PlayerLeft, id, player->Name).Leave = reason;
  std::erase_if(mPlayers, [&](const PlayerInfo &p) { return p.Id == id; });
  mLinks[id].reset();
  mLastUnreliable[id].reset();
  const std::array<std::uint8_t, 2> body{id, static_cast<std::uint8_t>(reason)};
  for (auto &other : mLinks)
    if (other) QueueReliable(*other, kPlayerLeft, mLocalId, other->Id, body);
}

void Session::UpdateTimers() {
  switch (mState) {
  case SessionState::Joining:
    if (!mJoinStartMs) mJoinStartMs = mNowMs;
    if (mNowMs - *mJoinStartMs >= mConfig.ConnectTimeoutMs) {
      Disconnect(DisconnectReason::NoAnswer, false);
      return;
    }
    if (!mLastHelloMs || mNowMs - *mLastHelloMs >= mConfig.HelloIntervalMs) {
      WriteHeader(mScratch, kHello, kNoPlayer, 0);
      Writer writer{mScratch};
      writer.U32(mNonce);
      writer.Name(mLocalName);
      mSocket->Send(mHostAddress, mScratch);
      mLastHelloMs = mNowMs;
    }
    break;
  case SessionState::Client:
    if (mNowMs - mLinks[0]->LastHeardMs >= mConfig.TimeoutMs) Disconnect(DisconnectReason::TimedOut, false);
    break;
  case SessionState::Host:
    for (std::uint8_t id = 1; id < kMaxPlayers; ++id) {
      if (mLinks[id] && mNowMs - mLinks[id]->LastHeardMs >= mConfig.TimeoutMs) RemovePlayer(id, LeaveReason::TimedOut);
    }
    if (!mLastBeaconMs || mNowMs - *mLastBeaconMs >= mConfig.BeaconIntervalMs) {
      SendBeacon();
      mLastBeaconMs = mNowMs;
    }
    break;
  case SessionState::Idle: break;
  }
}

void Session::Flush() {
  if (mState != SessionState::Host && mState != SessionState::Client) return;
  for (auto &slot : mLinks) {
    if (!slot) continue;
    Link &link = *slot;
    const std::size_t limit = std::min(link.Outgoing.size(), kSendWindow);
    for (std::size_t i = 0; i < limit; ++i) {
      OutFragment &fragment = link.Outgoing[i];
      if (fragment.Acked || (fragment.Sent && mNowMs - fragment.LastSentMs < mConfig.ResendMs)) continue;
      SendTo(link, fragment.Packet);
      fragment.Sent = true;
      fragment.LastSentMs = mNowMs;
    }
    if (link.AckDue) {
      std::uint32_t mask = 0;
      for (std::uint32_t bit = 0; bit < 32; ++bit)
        if (link.Early.contains(link.NextExpected + 1 + bit)) mask |= 1U << bit;
      WriteHeader(mScratch, kAck, mLocalId, mSessionId);
      Writer writer{mScratch};
      writer.U32(link.NextExpected);
      writer.U32(mask);
      SendTo(link, mScratch);
      link.AckDue = false;
    }
    if (mNowMs - link.LastSentMs >= mConfig.KeepaliveMs) SendSimple(link, kPing);
  }
}

std::optional<Address> Session::PlayerAddress(std::uint8_t id) const {
  for (const auto &link : mLinks)
    if (link && link->Id == id) return link->Peer;
  return std::nullopt;
}

Session::Link *Session::FindLink(const Address &peer) {
  for (auto &link : mLinks)
    if (link && link->Peer == peer) return &*link;
  return nullptr;
}

const PlayerInfo *Session::FindPlayer(std::uint8_t id) const {
  for (const PlayerInfo &player : mPlayers)
    if (player.Id == id) return &player;
  return nullptr;
}

} // namespace Oot3dNativeGame::Lan
