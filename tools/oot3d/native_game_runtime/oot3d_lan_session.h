// LAN multiplayer session: discovery, handshake, star topology and two
// channels over UDP. Game-agnostic: payloads are opaque bytes.
//
// Use: one Session per game, polled once per frame on one thread.
//   Lan::Session session(*transport);
//   session.StartBrowsing();               // fills Sessions() from beacons
//   session.Host("Link", 4);  or  session.Join(info.Host, "Link");
//   session.Send(Lan::kAllPlayers, Lan::Channel::Unreliable, pose);
//   for (const Lan::Event &event : session.Poll()) ...
//
// Topology: the host is player 0 and assigns ids 1..3 to clients. Clients talk
// only to the host; the host relays what a client addresses to other players
// (keeping the original sender), so every Message names its origin player.
//
// Discovery: a host broadcasts a beacon every BeaconIntervalMs to the discovery
// port at 255.255.255.255 and at every local subnet's directed broadcast;
// browsers list each host until SessionExpiryMs without a beacon. Wi-Fi with
// client (AP) isolation, guest networks and some mesh setups drop broadcasts
// and traffic between stations: there discovery finds nothing and only a
// manual Join by IP can work (and only if unicast between stations passes).
//
// Wire format: see the comment at the top of oot3d_lan_session.cpp.
#pragma once

#include "oot3d_lan_socket.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::Lan {

inline constexpr std::uint8_t kProtocolVersion = 1;
inline constexpr std::uint16_t kDiscoveryPort = 47130;
inline constexpr std::uint16_t kDefaultGamePort = 47131;
inline constexpr int kMaxPlayers = 4;
inline constexpr std::uint8_t kAllPlayers = 0xFF; // Send target: everyone else
inline constexpr std::uint8_t kNoPlayer = 0xFE;
inline constexpr std::size_t kMaxNameBytes = 16; // UTF-8 bytes
// A Link ghost pose (oot3d_link_ghost.h, ~1344 bytes) fits in one packet.
inline constexpr std::size_t kMaxUnreliablePayload = 1400;
inline constexpr std::size_t kMaxReliablePayload = 256 * 1024;
inline constexpr std::size_t kFragmentPayload = 1024;

enum class Channel : std::uint8_t {
  Unreliable, // latest wins: a datagram older than one already seen from that player is dropped
  Reliable,   // every message once, in send order per sender, any size up to kMaxReliablePayload
};

enum class RejectReason : std::uint8_t { None = 0, Full = 1, VersionMismatch = 2, BadRequest = 3 };
enum class LeaveReason : std::uint8_t { Left = 0, TimedOut = 1 };
enum class DisconnectReason : std::uint8_t {
  Left,            // Leave() (or the Session was destroyed)
  HostLeft,        // the host closed the session
  TimedOut,        // the host stopped answering
  NoAnswer,        // Join got no answer within ConnectTimeoutMs
  Full,            // rejected: the session has MaxPlayers players
  VersionMismatch, // rejected: the host runs another kProtocolVersion
  BadRequest,      // rejected: malformed hello
};

enum class EventType : std::uint8_t {
  Connected,          // Join accepted: Player = own id, Name = own (possibly suffixed) name
  PlayerJoined,       // Player, Name (clients also get one per player already present)
  PlayerLeft,         // Player, Name, Leave
  Message,            // Player = sender, MessageChannel, Bytes
  Disconnected,       // Disconnect; the session is Idle again
  SessionListChanged, // Sessions() changed (added, removed or updated)
};

struct Event {
  EventType Type = EventType::Message;
  std::uint8_t Player = kNoPlayer;
  std::string Name;
  Channel MessageChannel = Channel::Unreliable;
  std::vector<std::uint8_t> Bytes;
  LeaveReason Leave = LeaveReason::Left;
  DisconnectReason Disconnect = DisconnectReason::Left;
};

struct PlayerInfo {
  std::uint8_t Id = kNoPlayer;
  std::string Name;
};

// A discovery beacon (the header's version and session id plus its body).
struct Beacon {
  std::uint8_t Version = kProtocolVersion;
  std::uint32_t SessionId = 0;
  std::uint16_t GamePort = 0;
  std::uint8_t Players = 0;
  std::uint8_t MaxPlayers = 0;
  std::string HostName;
};
std::vector<std::uint8_t> EncodeBeacon(const Beacon &beacon);
std::optional<Beacon> ParseBeacon(std::span<const std::uint8_t> bytes);

// A host seen by StartBrowsing.
struct SessionInfo {
  Address Host; // beacon source IP and its game port: pass to Join
  std::uint32_t SessionId = 0;
  std::string HostName;
  std::uint8_t Players = 0;
  std::uint8_t MaxPlayers = 0;
  std::uint8_t Version = 0;
  bool Compatible = false; // Version == kProtocolVersion
  std::uint64_t LastSeenMs = 0;
};

struct SessionConfig {
  std::uint16_t GamePort = kDefaultGamePort; // Host binds it (ephemeral if taken; 0 = ephemeral)
  std::uint16_t DiscoveryPort = kDiscoveryPort;
  std::uint32_t BeaconIntervalMs = 1000;
  std::uint32_t SessionExpiryMs = 4000;
  std::uint32_t KeepaliveMs = 1000; // a ping when nothing else went to a peer for this long
  std::uint32_t TimeoutMs = 5000;   // a peer silent this long is gone
  std::uint32_t HelloIntervalMs = 250;
  std::uint32_t ConnectTimeoutMs = 5000;
  std::uint32_t ResendMs = 100; // reliable fragment retransmission
  std::uint32_t RandomSeed = 0; // session ids and nonces; 0 = from the clock
};

enum class SessionState : std::uint8_t { Idle, Joining, Client, Host };

class Session {
public:
  explicit Session(Transport &transport, SessionConfig config = {});
  ~Session(); // Leave()s an active session, closes the sockets
  Session(const Session &) = delete;
  Session &operator=(const Session &) = delete;

  // Opens a session as player 0 (Idle only). maxPlayers is clamped to 1..4.
  bool Host(std::string_view name, int maxPlayers);
  // Starts joining (Idle only); Connected or Disconnected follows from Poll.
  bool Join(const Address &host, std::string_view name);
  // "a.b.c.d[:port]", the port defaulting to kDefaultGamePort.
  bool Join(std::string_view address, std::string_view name);
  // Says goodbye to the peers; queues Disconnected{Left}. No-op when Idle.
  void Leave();

  // Listens for beacons on DiscoveryPort, independent of the session state.
  bool StartBrowsing();
  void StopBrowsing();
  bool Browsing() const { return mDiscovery != nullptr; }
  const std::vector<SessionInfo> &Sessions() const { return mSessions; }

  // Host or Client only. target is a player id or kAllPlayers (everyone but
  // the sender). False when not connected, the target is unknown or self, or
  // the payload is over the channel's limit.
  bool Send(std::uint8_t target, Channel channel, std::span<const std::uint8_t> bytes);

  // Receives, runs timers, sends; returns the events since the last Poll. The
  // returned vector stays valid until the next Poll.
  const std::vector<Event> &Poll(std::uint64_t nowMs);
  const std::vector<Event> &Poll(); // steady clock

  SessionState State() const { return mState; }
  std::uint8_t LocalPlayer() const { return mLocalId; }
  const std::string &LocalName() const { return mLocalName; }
  const std::vector<PlayerInfo> &Players() const { return mPlayers; } // includes the local player
  std::uint32_t SessionId() const { return mSessionId; }
  std::uint8_t MaxPlayers() const { return mMaxPlayers; }
  std::uint16_t LocalPort() const; // the game socket's port, 0 when Idle

private:
  struct OutFragment {
    std::uint32_t Seq = 0;
    std::vector<std::uint8_t> Packet;
    std::uint64_t LastSentMs = 0;
    bool Sent = false;
    bool Acked = false;
  };
  struct InFragment {
    std::uint8_t Kind = 0, Origin = 0, Target = 0;
    std::uint16_t Index = 0, Count = 0;
    std::vector<std::uint8_t> Bytes;
  };
  // One peer: the host for a client, a client for the host.
  struct Link {
    Address Peer;
    std::uint8_t Id = kNoPlayer;
    std::uint32_t Nonce = 0;
    std::uint64_t LastHeardMs = 0;
    std::uint64_t LastSentMs = 0;
    std::uint32_t NextSendSeq = 0;
    std::deque<OutFragment> Outgoing; // unacknowledged, oldest first
    std::uint32_t NextExpected = 0;
    std::map<std::uint32_t, InFragment> Early; // received ahead of NextExpected
    bool AckDue = false;
    bool Assembling = false;
    std::uint8_t Kind = 0, Origin = 0, Target = 0;
    std::uint16_t NextIndex = 0, Count = 0;
    std::vector<std::uint8_t> Message;
  };

  std::uint32_t NextRandom();
  void Disconnect(DisconnectReason reason, bool sayBye);
  void HandlePacket(std::span<const std::uint8_t> bytes, const Address &from);
  void HandleHostPacket(std::span<const std::uint8_t> bytes, const Address &from);
  void HandleClientPacket(std::span<const std::uint8_t> bytes, const Address &from);
  void HandleHello(std::uint8_t version, std::span<const std::uint8_t> body, const Address &from);
  void ReceiveDiscovery();
  void ReceiveReliable(Link &link, std::span<const std::uint8_t> body);
  void AcceptFragment(Link &link, std::uint8_t kind, std::uint8_t origin, std::uint8_t target, std::uint16_t index,
                      std::uint16_t count, std::span<const std::uint8_t> payload);
  void DeliverReliable(Link &link, std::uint8_t kind, std::uint8_t origin, std::uint8_t target,
                       std::vector<std::uint8_t> bytes);
  void ReceiveAck(Link &link, std::span<const std::uint8_t> body);
  void ReceiveUnreliable(Link &link, std::span<const std::uint8_t> body);
  bool FreshUnreliable(std::uint8_t origin, std::uint32_t seq);
  void QueueReliable(Link &link, std::uint8_t kind, std::uint8_t origin, std::uint8_t target,
                     std::span<const std::uint8_t> bytes);
  void SendUnreliable(Link &link, std::uint32_t seq, std::uint8_t origin, std::uint8_t target,
                      std::span<const std::uint8_t> bytes);
  void SendWelcome(const Link &link);
  void SendReject(const Address &to, std::uint32_t nonce, RejectReason reason);
  void SendBeacon();
  // `keepsAlive`: a sent datagram postpones the next ping. Unreliable payloads
  // do not: a network that drops large (fragmented) datagrams would otherwise
  // carry nothing small enough to keep the link.
  void SendTo(Link &link, std::span<const std::uint8_t> packet, bool keepsAlive = true);
  void SendSimple(Link &link, std::uint8_t type);
  void AddPlayer(std::uint8_t id, std::string name);
  void RemovePlayer(std::uint8_t id, LeaveReason reason); // host side
  void UpdateTimers();
  void Flush();
  void ExpireSessions();
  Link *FindLink(const Address &peer);
  const PlayerInfo *FindPlayer(std::uint8_t id) const;
  Event &Push(EventType type, std::uint8_t player = kNoPlayer, std::string name = {}) {
    Event &event = mQueue.emplace_back();
    event.Type = type;
    event.Player = player;
    event.Name = std::move(name);
    return event;
  }
  void PushMessage(std::uint8_t origin, Channel channel, std::vector<std::uint8_t> bytes) {
    Event &event = Push(EventType::Message, origin);
    event.MessageChannel = channel;
    event.Bytes = std::move(bytes);
  }

  Transport &mTransport;
  SessionConfig mConfig;
  SessionState mState = SessionState::Idle;
  std::unique_ptr<DatagramSocket> mSocket;
  std::unique_ptr<DatagramSocket> mDiscovery;
  std::uint32_t mRandomState = 0;
  std::uint32_t mSessionId = 0;
  std::uint8_t mLocalId = kNoPlayer;
  std::uint8_t mMaxPlayers = 0;
  std::string mLocalName;
  std::array<std::optional<Link>, kMaxPlayers> mLinks; // host: by client id; client: [0] = host
  std::vector<PlayerInfo> mPlayers;
  std::array<std::optional<std::uint32_t>, kMaxPlayers> mLastUnreliable; // newest seq seen per origin
  std::uint32_t mUnreliableSeq = 0;
  Address mHostAddress;
  std::uint32_t mNonce = 0;
  std::optional<std::uint64_t> mJoinStartMs;
  std::optional<std::uint64_t> mLastHelloMs;
  std::optional<std::uint64_t> mLastBeaconMs;
  std::vector<Address> mBroadcastTargets;
  std::vector<SessionInfo> mSessions;
  bool mSessionsChanged = false;
  std::vector<Event> mQueue;
  std::vector<Event> mDelivered;
  std::uint64_t mNowMs = 0;
  std::vector<std::uint8_t> mScratch;
  std::array<std::uint8_t, 2048> mReceive{};
};

} // namespace Oot3dNativeGame::Lan
