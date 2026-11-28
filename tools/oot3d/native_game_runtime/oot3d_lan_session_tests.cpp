// LAN session (oot3d_lan_session.h): handshake and rejections, reliable ordered
// delivery (fragmented 16 KiB included) under 20% loss with reordering and
// duplicates, unreliable latest-wins, host relay, timeouts and leaving,
// discovery beacons and their expiry over an in-process fake network; then a
// manual join over real UDP sockets on 127.0.0.1.
#include "oot3d_lan_session.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <memory>
#include <random>
#include <set>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace Oot3dNativeGame::Lan;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

constexpr std::uint32_t kSubnet = 0x0A000000U; // 10.0.0.0/24
constexpr std::uint32_t kSubnetBroadcast = 0x0A0000FFU;

struct FakeNetwork {
  struct Endpoint {
    Address Local;
    bool Shared = false;
    bool Open = true;
    std::deque<std::pair<Address, std::vector<std::uint8_t>>> Inbox;
  };
  struct Packet {
    Address From, To;
    std::vector<std::uint8_t> Bytes;
    std::uint64_t DeliverAt = 0;
    std::uint64_t Order = 0;
  };

  std::vector<std::shared_ptr<Endpoint>> Endpoints;
  std::vector<Packet> InFlight;
  std::set<std::uint32_t> Cut; // machines whose traffic is dropped both ways
  std::mt19937 Random{20261128U};
  double Loss = 0.0, Duplicate = 0.0;
  std::uint32_t MaxDelayMs = 0;
  std::uint64_t Now = 0, Order = 0;
  std::uint16_t NextEphemeral = 50000;
  std::size_t Sent = 0;

  bool Chance(double probability) { return std::uniform_real_distribution<double>(0.0, 1.0)(Random) < probability; }

  void Send(const Address &from, const Address &to, std::span<const std::uint8_t> bytes) {
    ++Sent;
    if (Cut.contains(from.Ip) || Cut.contains(to.Ip) || Chance(Loss)) return;
    const int copies = Chance(Duplicate) ? 2 : 1;
    for (int copy = 0; copy < copies; ++copy) {
      const std::uint64_t delay = MaxDelayMs == 0 ? 0 : Random() % (MaxDelayMs + 1);
      InFlight.push_back(Packet{from, to, {bytes.begin(), bytes.end()}, Now + delay, Order++});
    }
  }

  void Advance(std::uint64_t now) {
    Now = now;
    std::stable_sort(InFlight.begin(), InFlight.end(), [](const Packet &a, const Packet &b) {
      return a.DeliverAt != b.DeliverAt ? a.DeliverAt < b.DeliverAt : a.Order < b.Order;
    });
    std::size_t delivered = 0;
    for (; delivered < InFlight.size() && InFlight[delivered].DeliverAt <= now; ++delivered) {
      const Packet &packet = InFlight[delivered];
      const bool broadcast = packet.To.Ip == kLimitedBroadcastIp || packet.To.Ip == kSubnetBroadcast;
      for (const auto &endpoint : Endpoints) {
        if (!endpoint->Open || endpoint->Local.Port != packet.To.Port) continue;
        if (!broadcast && endpoint->Local.Ip != packet.To.Ip) continue;
        endpoint->Inbox.emplace_back(packet.From, packet.Bytes);
      }
    }
    InFlight.erase(InFlight.begin(), InFlight.begin() + static_cast<std::ptrdiff_t>(delivered));
  }
};

class FakeSocket final : public DatagramSocket {
public:
  FakeSocket(FakeNetwork &network, std::shared_ptr<FakeNetwork::Endpoint> endpoint)
      : mNetwork(network), mEndpoint(std::move(endpoint)) {}
  ~FakeSocket() override { mEndpoint->Open = false; }
  bool Send(const Address &to, std::span<const std::uint8_t> bytes) override {
    mNetwork.Send(mEndpoint->Local, to, bytes);
    return true;
  }
  std::optional<std::size_t> Receive(std::span<std::uint8_t> buffer, Address *from) override {
    if (mEndpoint->Inbox.empty()) return std::nullopt;
    auto [source, bytes] = std::move(mEndpoint->Inbox.front());
    mEndpoint->Inbox.pop_front();
    *from = source;
    const std::size_t size = std::min(bytes.size(), buffer.size());
    std::copy_n(bytes.begin(), size, buffer.begin());
    return size;
  }
  std::uint16_t LocalPort() const override { return mEndpoint->Local.Port; }

private:
  FakeNetwork &mNetwork;
  std::shared_ptr<FakeNetwork::Endpoint> mEndpoint;
};

class FakeMachine final : public Transport {
public:
  FakeMachine(FakeNetwork &network, std::uint32_t host) : mNetwork(network), mIp(kSubnet | host) {}
  std::uint32_t Ip() const { return mIp; }
  std::unique_ptr<DatagramSocket> Open(std::uint16_t port, bool shared) override {
    if (port == 0) port = mNetwork.NextEphemeral++;
    for (const auto &endpoint : mNetwork.Endpoints) {
      if (endpoint->Open && endpoint->Local == Address{mIp, port} && !(shared && endpoint->Shared)) return nullptr;
    }
    auto endpoint = std::make_shared<FakeNetwork::Endpoint>();
    endpoint->Local = Address{mIp, port};
    endpoint->Shared = shared;
    mNetwork.Endpoints.push_back(endpoint);
    return std::make_unique<FakeSocket>(mNetwork, std::move(endpoint));
  }
  void BroadcastTargets(std::uint16_t port, std::vector<Address> *targets) override {
    *targets = {Address{kLimitedBroadcastIp, port}, Address{kSubnetBroadcast, port}};
  }

private:
  FakeNetwork &mNetwork;
  std::uint32_t mIp;
};

// A session on its own fake machine, with every event it reported.
struct Peer {
  FakeMachine Machine;
  Session Lan;
  std::vector<Event> Log;
  Peer(FakeNetwork &network, std::uint32_t host, std::uint32_t seed)
      : Machine(network, host), Lan(Machine, SessionConfig{.RandomSeed = seed}) {}
  Address GameAddress() const { return Address{Machine.Ip(), Lan.LocalPort()}; }
  std::size_t Count(EventType type) const {
    return static_cast<std::size_t>(
        std::count_if(Log.begin(), Log.end(), [&](const Event &e) { return e.Type == type; }));
  }
  const Event *Last(EventType type) const {
    for (auto it = Log.rbegin(); it != Log.rend(); ++it)
      if (it->Type == type) return &*it;
    return nullptr;
  }
  std::vector<Event> Messages(Channel channel) const {
    std::vector<Event> out;
    for (const Event &event : Log)
      if (event.Type == EventType::Message && event.MessageChannel == channel) out.push_back(event);
    return out;
  }
};

struct World {
  FakeNetwork Network;
  std::vector<std::unique_ptr<Peer>> Peers;
  std::uint64_t Now = 1000;

  Peer &Add() {
    const auto host = static_cast<std::uint32_t>(Peers.size() + 1);
    Peers.push_back(std::make_unique<Peer>(Network, host, 0x1000U + host));
    return *Peers.back();
  }
  // Runs every session at 10 ms ticks for `ms`.
  void Run(std::uint64_t ms) {
    for (const std::uint64_t end = Now + ms; Now < end;) {
      Now += 10;
      Network.Advance(Now);
      for (auto &peer : Peers) {
        for (const Event &event : peer->Lan.Poll(Now)) peer->Log.push_back(event);
      }
    }
  }
  template <typename Condition> bool RunUntil(Condition condition, std::uint64_t limitMs) {
    for (std::uint64_t waited = 0; waited < limitMs; waited += 10) {
      if (condition()) return true;
      Run(10);
    }
    return condition();
  }
};

std::vector<std::uint8_t> Payload(std::uint32_t index, std::size_t size) {
  std::vector<std::uint8_t> bytes(size);
  for (std::size_t i = 0; i < size; ++i) bytes[i] = static_cast<std::uint8_t>((index * 131U + i * 7U) & 0xFFU);
  if (size >= 4) {
    for (int b = 0; b < 4; ++b) bytes[b] = static_cast<std::uint8_t>(index >> (8 * b));
  }
  return bytes;
}

std::uint32_t Index(const std::vector<std::uint8_t> &bytes) {
  return bytes.size() < 4 ? 0 : bytes[0] | (bytes[1] << 8) | (bytes[2] << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
}

void TestAddressParse() {
  const auto plain = ParseAddress(" 192.168.1.20 ", kDefaultGamePort);
  Require(plain && plain->Ip == 0xC0A80114U && plain->Port == kDefaultGamePort, "address without a port");
  const auto port = ParseAddress("10.0.0.7:5000", kDefaultGamePort);
  Require(port && port->Ip == 0x0A000007U && port->Port == 5000, "address with a port");
  Require(FormatAddress(*port) == "10.0.0.7:5000", "address format");
  for (const char *bad : {"", "10.0.0", "10.0.0.256", "10.0.0.1:", "10.0.0.1:70000", "a.b.c.d", "0.0.0.0",
                          "10.0.0.1:0", "10.0.0.1.2", "10..0.1"})
    Require(!ParseAddress(bad, kDefaultGamePort), "bad address rejected");
}

void TestBeaconCodec() {
  const Beacon beacon{.SessionId = 0xA1B2C3D4U, .GamePort = 47131, .Players = 2, .MaxPlayers = 4, .HostName = "Link"};
  const auto bytes = EncodeBeacon(beacon);
  Require(bytes.size() == 12 + 2 + 1 + 1 + 1 + 4, "beacon size");
  Require(bytes[0] == 'O' && bytes[1] == '3' && bytes[2] == 'L' && bytes[3] == 'N' && bytes[4] == kProtocolVersion &&
              bytes[5] == 1,
          "beacon header");
  const auto parsed = ParseBeacon(bytes);
  Require(parsed && parsed->SessionId == beacon.SessionId && parsed->GamePort == 47131 && parsed->Players == 2 &&
              parsed->MaxPlayers == 4 && parsed->HostName == "Link" && parsed->Version == kProtocolVersion,
          "beacon round trip");
  for (std::size_t length = 0; length < bytes.size(); ++length)
    Require(!ParseBeacon(std::span(bytes.data(), length)), "truncated beacon rejected");
  auto garbage = bytes;
  garbage[0] = 'X';
  Require(!ParseBeacon(garbage), "bad magic rejected");
  garbage = bytes;
  garbage[5] = 2;
  Require(!ParseBeacon(garbage), "other packet type rejected");
  garbage = bytes;
  garbage[16] = 40; // name longer than the limit and the packet
  Require(!ParseBeacon(garbage), "bad name length rejected");
}

void TestHandshake() {
  World world;
  Peer &host = world.Add();
  Peer &a = world.Add();
  Peer &b = world.Add();
  Require(host.Lan.Host("Link", 4), "host starts");
  Require(host.Lan.State() == SessionState::Host && host.Lan.LocalPlayer() == 0, "host is player 0");
  Require(!host.Lan.Host("Link", 4) && !host.Lan.Join(host.GameAddress(), "x"), "host busy");
  Require(host.Lan.LocalPort() == kDefaultGamePort, "host on the default game port");
  Require(a.Lan.Join(host.GameAddress(), "Link"), "a joins");
  Require(world.RunUntil([&] { return a.Lan.State() == SessionState::Client; }, 1000), "a connected");
  world.Run(200);
  const Event *connected = a.Last(EventType::Connected);
  Require(connected && connected->Player == 1 && connected->Name == "Link 2", "a gets id 1 and a suffixed name");
  Require(a.Lan.LocalName() == "Link 2", "a local name");
  const Event *hostSaw = host.Last(EventType::PlayerJoined);
  Require(hostSaw && hostSaw->Player == 1 && hostSaw->Name == "Link 2", "host sees a");
  const Event *aSaw = a.Last(EventType::PlayerJoined);
  Require(aSaw && aSaw->Player == 0 && aSaw->Name == "Link" && a.Count(EventType::PlayerJoined) == 1, "a sees host");

  Require(b.Lan.Join(host.GameAddress(), "  Zelda\x01 "), "b joins");
  Require(world.RunUntil([&] { return b.Lan.Players().size() == 3 && a.Lan.Players().size() == 3; }, 1000),
          "rosters complete");
  Require(b.Lan.LocalPlayer() == 2 && b.Lan.LocalName() == "Zelda", "b id 2, name cleaned");
  Require(a.Last(EventType::PlayerJoined)->Player == 2, "a sees b");
  for (const Peer *peer : {&host, &a, &b}) {
    const auto &players = peer->Lan.Players();
    Require(players.size() == 3 && players[0].Id == 0 && players[0].Name == "Link" && players[1].Id == 1 &&
                players[1].Name == "Link 2" && players[2].Id == 2 && players[2].Name == "Zelda",
            "same roster everywhere");
    Require(peer->Lan.SessionId() == host.Lan.SessionId() && peer->Lan.MaxPlayers() == 4, "same session");
  }
  // Long names are cut to 16 bytes; a taken 16-byte name is cut to fit its suffix.
  Peer &c = world.Add();
  Peer &d = world.Add();
  Peer &e = world.Add();
  Require(c.Lan.Join(host.GameAddress(), "ABCDEFGHIJKLMNOPQRS"), "c joins");
  world.RunUntil([&] { return c.Lan.State() == SessionState::Client; }, 1000);
  Require(c.Lan.LocalPlayer() == 3 && c.Lan.LocalName() == "ABCDEFGHIJKLMNOP", "long name truncated");
  Require(e.Lan.Join(host.GameAddress(), "E"), "e joins");
  world.RunUntil([&] { return e.Lan.State() == SessionState::Idle; }, 1000);
  Require(e.Last(EventType::Disconnected)->Disconnect == DisconnectReason::Full, "fifth player rejected as full");
  b.Lan.Leave();
  world.Run(100);
  Require(d.Lan.Join(host.GameAddress(), "abcdefghijklmnop"), "d joins");
  world.RunUntil([&] { return d.Lan.State() == SessionState::Client; }, 1000);
  Require(d.Lan.LocalPlayer() == 2 && d.Lan.LocalName() == "abcdefghijklmn 2", "taken name suffixed within 16 bytes");
}

void TestRejections() {
  World world;
  Peer &host = world.Add();
  Peer &a = world.Add();
  Peer &b = world.Add();
  Require(host.Lan.Host("Host", 2), "host of two");
  a.Lan.Join(host.GameAddress(), "A");
  Require(world.RunUntil([&] { return a.Lan.State() == SessionState::Client; }, 1000), "a joins");
  b.Lan.Join(host.GameAddress(), "B");
  Require(world.RunUntil([&] { return b.Lan.State() == SessionState::Idle; }, 1000), "b refused");
  Require(b.Count(EventType::Connected) == 0 && b.Last(EventType::Disconnected)->Disconnect == DisconnectReason::Full,
          "full");
  Require(host.Count(EventType::PlayerJoined) == 1, "host unchanged");

  // A Hello of another protocol version, raw from a third machine.
  FakeMachine raw(world.Network, 9);
  auto socket = raw.Open(0, false);
  std::vector<std::uint8_t> hello{'O', '3', 'L', 'N', 2, 2, kNoPlayer, 0, 0, 0, 0, 0, 0x78, 0x56, 0x34, 0x12, 1, 'X'};
  socket->Send(host.GameAddress(), hello);
  world.Run(50);
  std::array<std::uint8_t, 64> buffer{};
  Address from;
  const auto size = socket->Receive(buffer, &from);
  Require(size && *size == 17 && from == host.GameAddress() && buffer[5] == 4, "version mismatch answered by a reject");
  Require(buffer[12] == 0x78 && buffer[15] == 0x12 && buffer[16] == 2, "reject carries the nonce and reason 2");

  // A client told so by a host of another version.
  Peer &c = world.Add();
  auto fakeHost = raw.Open(7000, false);
  c.Lan.Join(Address{raw.Ip(), 7000}, "C");
  world.Run(20);
  const auto helloSize = fakeHost->Receive(buffer, &from);
  Require(helloSize && buffer[5] == 2 && buffer[4] == kProtocolVersion, "client hello");
  std::vector<std::uint8_t> reject{'O', '3', 'L', 'N', 9, 4, 0, 0, 1, 0, 0, 0,
                                   buffer[12], buffer[13], buffer[14], buffer[15], 2};
  fakeHost->Send(from, reject);
  world.Run(30);
  Require(c.Lan.State() == SessionState::Idle &&
              c.Last(EventType::Disconnected)->Disconnect == DisconnectReason::VersionMismatch,
          "client reports version mismatch");

  // Nobody at the address.
  Peer &d = world.Add();
  d.Lan.Join(Address{kSubnet | 200U, kDefaultGamePort}, "D");
  world.Run(4900);
  Require(d.Lan.State() == SessionState::Joining, "still trying before the timeout");
  world.Run(200);
  Require(d.Lan.State() == SessionState::Idle && d.Last(EventType::Disconnected)->Disconnect == DisconnectReason::NoAnswer,
          "no answer");
  Require(!d.Lan.Join(std::string_view("not an address"), "D"), "bad address string");
}

void TestReliableUnderLoss() {
  World world;
  world.Network.Loss = 0.20;
  world.Network.Duplicate = 0.10;
  world.Network.MaxDelayMs = 40;
  Peer &host = world.Add();
  Peer &client = world.Add();
  host.Lan.Host("Host", 4);
  client.Lan.Join(host.GameAddress(), "Client");
  Require(world.RunUntil([&] { return client.Lan.Players().size() == 2; }, 3000), "joined through loss");

  // Sizes include fragment boundaries and a 16 KiB snapshot.
  const std::vector<std::size_t> sizes{0, 1, 4, 1023, 1024, 1025, 2048, 5000, 16 * 1024, 16 * 1024 + 1, 300};
  std::vector<std::vector<std::uint8_t>> sentUp, sentDown;
  for (std::uint32_t i = 0; i < 120; ++i) {
    std::vector<std::uint8_t> up = Payload(i, std::max<std::size_t>(4, sizes[i % sizes.size()]));
    std::vector<std::uint8_t> down = Payload(1000 + i, std::max<std::size_t>(4, sizes[(i + 3) % sizes.size()]));
    Require(client.Lan.Send(0, Channel::Reliable, up), "client reliable send");
    Require(host.Lan.Send(kAllPlayers, Channel::Reliable, down), "host reliable send");
    sentUp.push_back(std::move(up));
    sentDown.push_back(std::move(down));
    // Unreliable noise alongside.
    client.Lan.Send(0, Channel::Unreliable, Payload(i, 32));
    if (i % 10 == 0) world.Run(10);
  }
  Require(client.Lan.Send(0, Channel::Reliable, {}), "empty reliable message");
  const auto done = [&] {
    return host.Messages(Channel::Reliable).size() >= sentUp.size() + 1 &&
           client.Messages(Channel::Reliable).size() >= sentDown.size();
  };
  Require(world.RunUntil(done, 60000), "every reliable message arrives");
  world.Run(1000);
  const auto up = host.Messages(Channel::Reliable);
  const auto down = client.Messages(Channel::Reliable);
  Require(up.size() == sentUp.size() + 1 && down.size() == sentDown.size(), "each exactly once");
  for (std::size_t i = 0; i < sentUp.size(); ++i) {
    Require(up[i].Bytes == sentUp[i] && up[i].Player == 1, "client to host in order, intact");
    Require(down[i].Bytes == sentDown[i] && down[i].Player == 0, "host to client in order, intact");
  }
  Require(up.back().Bytes.empty(), "empty message last");
  std::uint32_t previous = 0;
  const auto unreliable = host.Messages(Channel::Unreliable);
  Require(!unreliable.empty() && unreliable.size() < 120, "unreliable: some lost, none duplicated");
  for (const Event &event : unreliable) {
    Require(previous == 0 || Index(event.Bytes) > previous, "unreliable never goes back");
    previous = Index(event.Bytes);
  }
  Require(host.Lan.Players().size() == 2 && client.Lan.State() == SessionState::Client, "no timeout under loss");
  Require(!client.Lan.Send(0, Channel::Reliable, std::vector<std::uint8_t>(kMaxReliablePayload + 1)),
          "reliable size limit");
  Require(!client.Lan.Send(0, Channel::Unreliable, std::vector<std::uint8_t>(kMaxUnreliablePayload + 1)),
          "unreliable size limit");
  Require(!client.Lan.Send(1, Channel::Reliable, std::vector<std::uint8_t>(4)), "no send to self");
  Require(!client.Lan.Send(3, Channel::Reliable, std::vector<std::uint8_t>(4)), "no send to an unknown player");
}

void TestUnreliableLatestWins() {
  World world;
  world.Network.MaxDelayMs = 60; // heavy reordering, no loss
  world.Network.Duplicate = 0.3;
  Peer &host = world.Add();
  Peer &client = world.Add();
  host.Lan.Host("Host", 4);
  client.Lan.Join(host.GameAddress(), "Client");
  Require(world.RunUntil([&] { return client.Lan.Players().size() == 2; }, 2000), "joined");
  for (std::uint32_t i = 1; i <= 300; ++i) {
    Require(host.Lan.Send(1, Channel::Unreliable, Payload(i, 48)), "pose send");
    world.Run(10);
  }
  world.Run(200);
  const auto poses = client.Messages(Channel::Unreliable);
  Require(!poses.empty() && Index(poses.back().Bytes) == 300, "newest pose arrives");
  Require(poses.size() < 300, "stale poses dropped");
  for (std::size_t i = 1; i < poses.size(); ++i)
    Require(Index(poses[i].Bytes) > Index(poses[i - 1].Bytes), "poses strictly newer");
}

void TestRelay() {
  World world;
  Peer &host = world.Add();
  Peer &a = world.Add();
  Peer &b = world.Add();
  host.Lan.Host("Host", 4);
  a.Lan.Join(host.GameAddress(), "A");
  b.Lan.Join(host.GameAddress(), "B");
  Require(world.RunUntil([&] { return a.Lan.Players().size() == 3 && b.Lan.Players().size() == 3; }, 2000),
          "three players");
  const std::uint8_t idA = a.Lan.LocalPlayer(), idB = b.Lan.LocalPlayer();
  Require(a.Lan.Send(kAllPlayers, Channel::Reliable, Payload(1, 2000)), "a to all");
  Require(a.Lan.Send(idB, Channel::Reliable, Payload(2, 16)), "a to b");
  Require(a.Lan.Send(kAllPlayers, Channel::Unreliable, Payload(3, 16)), "a pose to all");
  Require(b.Lan.Send(0, Channel::Reliable, Payload(4, 16)), "b to host");
  Require(host.Lan.Send(idA, Channel::Reliable, Payload(5, 16)), "host to a");
  world.Run(300);
  const auto hostGot = host.Messages(Channel::Reliable);
  const auto bGot = b.Messages(Channel::Reliable);
  const auto aGot = a.Messages(Channel::Reliable);
  Require(hostGot.size() == 2 && hostGot[0].Player == idA && Index(hostGot[0].Bytes) == 1 && hostGot[1].Player == idB &&
              Index(hostGot[1].Bytes) == 4,
          "host gets a's broadcast and b's direct message, not a's message to b");
  Require(bGot.size() == 2 && bGot[0].Player == idA && bGot[0].Bytes == Payload(1, 2000) && bGot[1].Player == idA &&
              Index(bGot[1].Bytes) == 2,
          "b gets a's broadcast and direct message relayed with a as sender");
  Require(aGot.size() == 1 && aGot[0].Player == 0 && Index(aGot[0].Bytes) == 5, "a gets only the host's message");
  const auto bPoses = b.Messages(Channel::Unreliable);
  const auto hostPoses = host.Messages(Channel::Unreliable);
  Require(bPoses.size() == 1 && bPoses[0].Player == idA && hostPoses.size() == 1 && hostPoses[0].Player == idA,
          "a's pose reaches host and b");
  Require(a.Messages(Channel::Unreliable).empty(), "no echo to the sender");
}

void TestLeaveAndTimeouts() {
  World world;
  Peer &host = world.Add();
  Peer &a = world.Add();
  Peer &b = world.Add();
  host.Lan.Host("Host", 4);
  a.Lan.Join(host.GameAddress(), "A");
  b.Lan.Join(host.GameAddress(), "B");
  Require(world.RunUntil([&] { return a.Lan.Players().size() == 3 && b.Lan.Players().size() == 3; }, 2000),
          "three players");
  const std::uint8_t idA = a.Lan.LocalPlayer(), idB = b.Lan.LocalPlayer();

  // Quiet links stay up on keepalives alone.
  world.Run(12000);
  Require(host.Lan.Players().size() == 3 && a.Lan.State() == SessionState::Client, "keepalive holds idle links");

  b.Lan.Leave();
  Require(b.Lan.State() == SessionState::Idle, "b idle after leave");
  world.Run(300);
  Require(b.Last(EventType::Disconnected)->Disconnect == DisconnectReason::Left, "b reports its own leave");
  const Event *hostLeft = host.Last(EventType::PlayerLeft);
  const Event *aLeft = a.Last(EventType::PlayerLeft);
  Require(hostLeft && hostLeft->Player == idB && hostLeft->Name == "B" && hostLeft->Leave == LeaveReason::Left,
          "host sees b leave");
  Require(aLeft && aLeft->Player == idB && aLeft->Leave == LeaveReason::Left && a.Lan.Players().size() == 2,
          "a sees b leave");

  // A drops off the network: both sides time out after ~5 s.
  world.Network.Cut.insert(a.Machine.Ip());
  world.Run(4500);
  Require(host.Lan.Players().size() == 2 && a.Lan.State() == SessionState::Client, "not yet timed out");
  world.Run(1000);
  Require(host.Last(EventType::PlayerLeft)->Player == idA && host.Last(EventType::PlayerLeft)->Leave == LeaveReason::TimedOut,
          "host times a out");
  Require(a.Lan.State() == SessionState::Idle && a.Last(EventType::Disconnected)->Disconnect == DisconnectReason::TimedOut,
          "a times the host out");
  world.Network.Cut.clear();

  // The freed id is reused; the host leaving disconnects the client.
  Peer &c = world.Add();
  c.Lan.Join(host.GameAddress(), "C");
  Require(world.RunUntil([&] { return c.Lan.State() == SessionState::Client; }, 1000), "c joins");
  Require(c.Lan.LocalPlayer() == 1, "lowest free id");
  host.Lan.Leave();
  world.Run(100);
  Require(c.Lan.State() == SessionState::Idle && c.Last(EventType::Disconnected)->Disconnect == DisconnectReason::HostLeft,
          "host leaving disconnects the client");
  Require(host.Last(EventType::Disconnected)->Disconnect == DisconnectReason::Left, "host reports its leave");
  Require(!host.Lan.Send(kAllPlayers, Channel::Reliable, Payload(1, 4)), "no send when idle");
}

void TestDiscovery() {
  World world;
  Peer &host = world.Add();
  Peer &browser = world.Add();
  Require(browser.Lan.StartBrowsing() && browser.Lan.Browsing(), "browsing");
  Require(host.Lan.StartBrowsing(), "two browsers share the discovery port");
  host.Lan.Host("Saria", 3);
  Require(world.RunUntil([&] { return !browser.Lan.Sessions().empty(); }, 1100), "beacon within a second");
  const SessionInfo info = browser.Lan.Sessions().front();
  Require(info.Host == host.GameAddress() && info.HostName == "Saria" && info.Players == 1 && info.MaxPlayers == 3 &&
              info.SessionId == host.Lan.SessionId() && info.Compatible,
          "session info");
  Require(browser.Count(EventType::SessionListChanged) == 1, "one change for the new host");
  Require(host.Lan.Sessions().empty(), "a host does not list itself");
  world.Run(3000);
  Require(browser.Lan.Sessions().size() == 1 && browser.Count(EventType::SessionListChanged) == 1,
          "steady beacons change nothing");

  // Joining from the list; the player count follows.
  browser.Lan.Join(info.Host, "Browser");
  world.RunUntil([&] { return browser.Lan.Sessions().front().Players == 2; }, 1500);
  Require(browser.Lan.Sessions().front().Players == 2 && browser.Count(EventType::SessionListChanged) == 2,
          "player count updated");

  // Another version's host is listed as incompatible.
  FakeMachine raw(world.Network, 9);
  auto socket = raw.Open(5555, false);
  Beacon other{.Version = 9, .SessionId = 77, .GamePort = 5555, .Players = 1, .MaxPlayers = 4, .HostName = "Old"};
  socket->Send(Address{kLimitedBroadcastIp, kDiscoveryPort}, EncodeBeacon(other));
  world.Run(20);
  Require(browser.Lan.Sessions().size() == 2 && !browser.Lan.Sessions().back().Compatible &&
              browser.Lan.Sessions().back().Version == 9,
          "incompatible host listed");
  world.Run(4000);
  Require(browser.Lan.Sessions().size() == 1, "silent host expires after ~4 s");

  host.Lan.Leave();
  const std::size_t changes = browser.Count(EventType::SessionListChanged);
  world.Run(2900); // the last beacon went out at most 1 s before Leave
  Require(browser.Lan.Sessions().size() == 1, "still listed before expiry");
  world.Run(1200);
  Require(browser.Lan.Sessions().empty() && browser.Count(EventType::SessionListChanged) == changes + 1,
          "closed host expires");
  browser.Lan.StopBrowsing();
  Require(!browser.Lan.Browsing(), "browsing stopped");
}

void TestLocalAddresses() {
  const std::vector<Address> addresses = LocalAddresses();
  std::printf("local addresses:");
  for (const Address &address : addresses) {
    Require(address.Ip != 0 && (address.Ip >> 24) != 127U && address.Port == 0, "local address not loopback");
    Require(std::count(addresses.begin(), addresses.end(), address) == 1, "local addresses distinct");
    std::printf(" %s", FormatAddress(address).c_str());
  }
  std::printf("%s\n", addresses.empty() ? " none (offline)" : "");
}

void TestRealLoopback() {
  auto transport = CreateUdpTransport();
  SessionConfig config{.GamePort = 0, .DiscoveryPort = 47190};
  Session host(*transport, config);
  Session client(*transport, config);
  Session browser(*transport, config);
  Require(host.Host("Host", 4), "real host socket");
  const bool browsing = browser.StartBrowsing();
  const std::uint16_t port = host.LocalPort();
  Require(port != 0, "ephemeral port");
  Require(client.Join("127.0.0.1:" + std::to_string(port), "Client"), "manual join by address");
  std::vector<Event> hostEvents, clientEvents;
  bool discovered = false;
  const auto start = std::chrono::steady_clock::now();
  const auto pump = [&] {
    for (const Event &e : host.Poll()) hostEvents.push_back(e);
    for (const Event &e : client.Poll()) clientEvents.push_back(e);
    if (browsing) {
      browser.Poll();
      for (const SessionInfo &s : browser.Sessions()) discovered |= s.SessionId == host.SessionId();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  };
  const auto elapsed = [&] { return std::chrono::steady_clock::now() - start; };
  while (client.State() != SessionState::Client && elapsed() < std::chrono::seconds(3)) pump();
  Require(client.State() == SessionState::Client && client.LocalPlayer() == 1, "real join accepted");
  const auto snapshot = Payload(42, 16 * 1024);
  Require(host.Send(1, Channel::Reliable, snapshot), "real snapshot send");
  Require(client.Send(0, Channel::Unreliable, Payload(7, 64)), "real pose send");
  const auto received = [&](const std::vector<Event> &events, Channel channel) {
    return std::count_if(events.begin(), events.end(), [&](const Event &e) {
      return e.Type == EventType::Message && e.MessageChannel == channel;
    });
  };
  while ((received(clientEvents, Channel::Reliable) == 0 || received(hostEvents, Channel::Unreliable) == 0) &&
         elapsed() < std::chrono::seconds(5))
    pump();
  const auto snapshotEvent = std::find_if(clientEvents.begin(), clientEvents.end(), [](const Event &e) {
    return e.Type == EventType::Message && e.MessageChannel == Channel::Reliable;
  });
  Require(snapshotEvent != clientEvents.end() && snapshotEvent->Bytes == snapshot, "real 16 KiB snapshot intact");
  Require(received(hostEvents, Channel::Unreliable) == 1, "real pose received");
  while (browsing && !discovered && elapsed() < std::chrono::seconds(7)) pump();
  client.Leave();
  const auto leaveStart = std::chrono::steady_clock::now();
  while (host.Players().size() != 1 && std::chrono::steady_clock::now() - leaveStart < std::chrono::seconds(2)) pump();
  Require(host.Players().size() == 1, "real leave seen by the host");
  std::printf("real loopback: manual join ok; broadcast discovery %s\n",
              !browsing ? "skipped (discovery port unavailable)"
                        : discovered ? "ok" : "skipped (the sandbox blocks broadcast)");
}

} // namespace

int main() {
  TestAddressParse();
  TestBeaconCodec();
  TestHandshake();
  TestRejections();
  TestReliableUnderLoss();
  TestUnreliableLatestWins();
  TestRelay();
  TestLeaveAndTimeouts();
  TestDiscovery();
  TestLocalAddresses();
  TestRealLoopback();
  std::printf("oot3d_lan_session_tests: ok\n");
  return 0;
}
