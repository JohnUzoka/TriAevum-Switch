// LAN session (oot3d_lan_session.h): handshake and rejections, reliable ordered
// delivery (fragmented 16 KiB included) under 20% loss with reordering and
// duplicates, unreliable latest-wins, host relay, timeouts and leaving,
// discovery by beacons and their expiry, by probes and the subnet sweep with
// every broadcast dropped, remembered hosts on another network, and the
// Multiplayer panel's flow (oot3d_lan_lobby.h: search while shown, one-press
// join, Play together) over an in-process fake network; then a manual join
// over real UDP sockets on 127.0.0.1, and split screen's in-process link
// with each side on its own thread.
#include "oot3d_lan_lobby.h"
#include "oot3d_lan_session.h"

#include <algorithm>
#include <array>
#include <atomic>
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
  bool DropBroadcast = false; // client isolation of broadcasts, a NAT'd VM
  std::uint32_t MaxDelayMs = 0;
  std::uint64_t Now = 0, Order = 0;
  std::uint16_t NextEphemeral = 50000;
  std::size_t Sent = 0;

  bool Chance(double probability) { return std::uniform_real_distribution<double>(0.0, 1.0)(Random) < probability; }

  void Send(const Address &from, const Address &to, std::span<const std::uint8_t> bytes) {
    ++Sent;
    const bool broadcast = to.Ip == kLimitedBroadcastIp || (to.Ip & 0xFFU) == 0xFFU;
    if (Cut.contains(from.Ip) || Cut.contains(to.Ip) || (broadcast && DropBroadcast) || Chance(Loss)) return;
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
  void Subnets(std::vector<Subnet> *subnets) override { *subnets = {Subnet{mIp, 0xFFFFFF00U}}; }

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

  Peer &Add() { return AddAt(static_cast<std::uint32_t>(Peers.size() + 1)); }
  // A machine at kSubnet | host (0x105: 10.0.1.5, another /24).
  Peer &AddAt(std::uint32_t host) {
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

// Split screen's settings menu pauses both games for as long as it is open
// (joycon.4: 47 s): on the link's clock (LinkPauseClock) neither side times
// the other out; a client that did time out joins again from the same
// in-process address and the host takes it at once (no "the session is
// full" while its old link waits out the timeout).
void TestLinkPause() {
  LinkPauseClock clock;
  Require(clock.Now(1000U) == 1000U && clock.Now(1016U) == 1016U, "frames count");
  Require(clock.Now(48016U) == 1516U, "a 47 s gap counts as kCountedGapMs");
  Require(clock.Now(48032U) == 1532U && clock.Now(48000U) == 1532U, "then on, never back");

  auto link = CreateInProcessLink();
  {
    auto first = link[1]->Open(0, false);
    const std::uint16_t port = first->LocalPort();
    first.reset();
    auto again = link[1]->Open(0, false);
    Require(again && again->LocalPort() == port, "a client's socket opened again takes the same port");
  }
  Session host(*link[0]);
  Session client(*link[1]);
  LinkPauseClock hostClock, clientClock;
  Require(host.Host("P1", 2) && client.Join({InProcessLinkIp(0), kDefaultGamePort}, "P2"), "link up");
  std::uint64_t wall = 10000U;
  const auto pollBoth = [&](bool paused) {
    std::vector<Event> events;
    for (Session *side : {&host, &client}) {
      LinkPauseClock &clock = side == &host ? hostClock : clientClock;
      for (const Event &e : side->Poll(paused ? wall : clock.Now(wall))) events.push_back(e);
    }
    return events;
  };
  for (int i = 0; i < 20; ++i, wall += 16U) (void)pollBoth(false);
  Require(host.Players().size() == 2U && client.State() == SessionState::Client, "joined");
  wall += 47000U; // the menu open: neither game polls
  for (int i = 0; i < 20; ++i, wall += 16U)
    for (const Event &e : pollBoth(false))
      Require(e.Type != EventType::Disconnected && e.Type != EventType::PlayerLeft, "no time-out over the pause");
  Require(host.Players().size() == 2U && client.State() == SessionState::Client, "still linked after it");
  // On the wall clock (before LinkPauseClock) the client timed out first,
  // the host still holding its link; it joins again at once and is taken
  // back.
  wall += 6000U;
  bool full = false;
  (void)client.Poll(wall);
  Require(client.State() == SessionState::Idle && host.Players().size() == 2U, "the client timed out first");
  Require(client.Join({InProcessLinkIp(0), kDefaultGamePort}, "P2"), "joins again");
  // The host on its own clock (its old link not timed out): the Hello comes
  // from the old address and replaces it.
  for (int i = 0; i < 20; ++i, wall += 16U) {
    for (const Event &e : host.Poll(hostClock.Now(wall))) Require(e.Type != EventType::PlayerLeft || i < 2, "one leave");
    for (const Event &e : client.Poll(wall)) full = full || (e.Type == EventType::Disconnected && e.Disconnect == DisconnectReason::Full);
  }
  Require(!full && client.State() == SessionState::Client && host.Players().size() == 2U, "taken back, never full");
}

// Split screen's in-process link (CreateInProcessLink): the wire's sockets,
// then a session per side, each polled on its own thread as the game and the
// second instance do: join, a 16 KiB reliable snapshot each way and poses.
void TestInProcessLink() {
  auto link = CreateInProcessLink();
  {
    auto a = link[0]->Open(kDefaultGamePort, false);
    auto b = link[1]->Open(0, false);
    Require(a && b && a->LocalPort() == kDefaultGamePort && b->LocalPort() != 0, "both sides bind");
    Require(!link[0]->Open(kDefaultGamePort, false), "a bound port is taken on its side");
    auto other = link[1]->Open(kDefaultGamePort, false);
    Require(other != nullptr, "the other side is another machine");
    std::vector<Subnet> subnets{Subnet{1, 1}};
    link[0]->Subnets(&subnets);
    Require(subnets.empty(), "no subnets: no beacons, no searches");
    const std::vector<std::uint8_t> bytes{1, 2, 3};
    Require(b->Send({InProcessLinkIp(0), kDefaultGamePort}, bytes), "send across");
    std::array<std::uint8_t, 16> buffer{};
    Address from;
    const auto size = a->Receive(buffer, &from);
    Require(size == 3U && buffer[2] == 3U && from == Address{InProcessLinkIp(1), b->LocalPort()}, "received with its source");
    Require(!a->Receive(buffer, &from), "nothing more");
    Require(b->Send({InProcessLinkIp(0), 1234}, bytes), "to no socket: handed over, dropped");
    for (std::size_t i = 0; i < kInProcessQueueLimit + 10U; ++i) b->Send({InProcessLinkIp(0), kDefaultGamePort}, bytes);
    std::size_t queued = 0;
    while (a->Receive(buffer, &from)) ++queued;
    Require(queued == kInProcessQueueLimit, "a full queue drops what comes after");
    a.reset();
    Require(link[0]->Open(kDefaultGamePort, false) != nullptr, "a closed socket frees its port");
  }
  Session host(*link[0]);
  Session client(*link[1]);
  Require(host.Host("P1", 2), "host on the link");
  Require(client.Join({InProcessLinkIp(0), kDefaultGamePort}, "P2"), "join on the link");
  const auto snapshot = Payload(9, 16 * 1024);
  struct Side {
    Session &Lan;
    std::uint8_t Peer;
    std::vector<Event> Events;
    bool SentSnapshot = false;
  };
  Side sides[2] = {{host, 1U, {}}, {client, 0U, {}}};
  const auto received = [](const std::vector<Event> &events, Channel channel) {
    return std::count_if(events.begin(), events.end(), [&](const Event &e) {
      return e.Type == EventType::Message && e.MessageChannel == channel;
    });
  };
  // Each side polls until both have everything (acknowledgements included).
  std::atomic<int> done{0};
  const auto run = [&](Side &side) {
    const auto start = std::chrono::steady_clock::now();
    bool complete = false;
    while (done.load() < 2 && std::chrono::steady_clock::now() - start < std::chrono::seconds(5)) {
      for (const Event &e : side.Lan.Poll()) side.Events.push_back(e);
      const bool connected = side.Lan.Players().size() == 2U;
      if (connected && !side.SentSnapshot) side.SentSnapshot = side.Lan.Send(side.Peer, Channel::Reliable, snapshot);
      if (connected) side.Lan.Send(side.Peer, Channel::Unreliable, Payload(side.Peer, 900));
      if (!complete && received(side.Events, Channel::Reliable) == 1 && received(side.Events, Channel::Unreliable) >= 10) {
        complete = true;
        ++done;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  };
  std::thread second([&] { run(sides[1]); });
  run(sides[0]);
  second.join();
  Require(client.State() == SessionState::Client && client.LocalPlayer() == 1, "joined across threads");
  for (const Side &side : sides) {
    const auto message = std::find_if(side.Events.begin(), side.Events.end(), [](const Event &e) {
      return e.Type == EventType::Message && e.MessageChannel == Channel::Reliable;
    });
    Require(message != side.Events.end() && message->Bytes == snapshot, "the 16 KiB snapshot each way intact");
    Require(received(side.Events, Channel::Unreliable) >= 10, "poses each way");
  }
  Require(host.Players().size() == 2U && host.Players()[1].Name == "P2", "the host's roster names P2");
}

void TestSweepTargets() {
  const auto own24 = SweepTargets(std::vector<Subnet>{{0xC0A80114U, 0xFFFFFF00U}}); // 192.168.1.20/24
  Require(own24.size() == 253U && own24.front() == 0xC0A80101U && own24.back() == 0xC0A801FEU,
          "a /24 sweeps .1-.254");
  Require(std::find(own24.begin(), own24.end(), 0xC0A80114U) == own24.end(), "not this device");
  const auto wide = SweepTargets(std::vector<Subnet>{{0xAC1D3A07U, 0xFFFFF000U}}); // 172.29.58.7/20
  Require(wide.size() == 253U && wide.front() == 0xAC1D3A01U && wide.back() == 0xAC1D3AFEU,
          "a wider subnet sweeps only its /24 around this device");
  const auto small = SweepTargets(std::vector<Subnet>{{0x0A000005U, 0xFFFFFFFCU}, {0x0A000009U, 0xFFFFFFFEU}});
  Require(small == std::vector<std::uint32_t>{0x0A000006U}, "a /30 has one other host, a /31 none");
  const auto twice = SweepTargets(std::vector<Subnet>{{0xC0A80114U, 0xFFFFFF00U}, {0xC0A80115U, 0xFFFFFF00U}});
  Require(twice.size() == 253U, "two adapters on one network sweep it once");
  std::vector<Subnet> many;
  for (std::uint32_t net = 0; net < 6; ++net) many.push_back({0x0A000001U | (net << 8), 0xFFFFFF00U});
  Require(SweepTargets(many).size() == kMaxSweepAddresses, "at most kMaxSweepAddresses");
  Require(SweepTargets(std::vector<Subnet>{{0x0A000001U, 0U}}).size() == 253U, "an unknown mask sweeps the /24");
  std::vector<Address> targets;
  BroadcastTargets(std::vector<Subnet>{{0xC0A80114U, 0xFFFFFF00U}, {0xC0A80114U, 0xFFFFFFFFU}}, 47131, &targets);
  Require(targets == std::vector<Address>{{kLimitedBroadcastIp, 47131}, {0xC0A801FFU, 47131}},
          "limited and directed broadcasts, none for a /32");
}

// Wi-Fi that drops every broadcast (client isolation of broadcasts, a NAT'd
// VM): the browser's subnet sweep finds the host, its answers keep it listed,
// and a join from the list works; the traffic stays a few probes a second.
void TestDiscoveryWithoutBroadcasts() {
  World world;
  world.Network.DropBroadcast = true;
  Peer &host = world.Add();
  world.AddAt(40); // another machine on the network, not hosting
  Peer &browser = world.AddAt(200);
  host.Lan.Host("Saria", 4);
  Require(browser.Lan.StartBrowsing(), "browsing");
  Require(world.RunUntil([&] { return !browser.Lan.Sessions().empty(); }, 1500),
          "the sweep finds the host with every broadcast dropped (within one sweep, ~0.8 s)");
  const SessionInfo info = browser.Lan.Sessions().front();
  Require(info.Host == host.GameAddress() && info.HostName == "Saria" && info.Compatible && info.Players == 1,
          "the answer carries the beacon");
  world.Run(8000);
  Require(browser.Lan.Sessions().size() == 1U && browser.Count(EventType::SessionListChanged) == 1U,
          "probes of the listed host keep it listed without beacons");
  // About 9 s: one sweep (253) and nine probe rounds (2 broadcasts + 1 listed).
  Require(browser.Lan.ProbesSent() >= 253U && browser.Lan.ProbesSent() <= 300U, "traffic stays small");
  Require(browser.Lan.Join(info.Host, "Browser"), "join from the list");
  Require(world.RunUntil([&] { return browser.Lan.State() == SessionState::Client; }, 1000), "joined");

  // The host leaves: the listing expires without beacons or answers.
  Peer &other = world.AddAt(201);
  Require(other.Lan.StartBrowsing(), "second browser");
  Require(world.RunUntil([&] { return !other.Lan.Sessions().empty(); }, 1500), "second browser finds it");
  Require(other.Lan.Sessions().front().Players == 2, "with both players");
  host.Lan.Leave();
  Require(world.RunUntil([&] { return other.Lan.Sessions().empty(); }, 4500), "gone within the expiry");

  // A host answers at most kMaxProbeRepliesPerSecond probes a second.
  other.Lan.StopBrowsing();
  browser.Lan.StopBrowsing();
  Peer &busy = world.AddAt(50);
  busy.Lan.Host("Busy", 4);
  FakeMachine raw(world.Network, 77);
  auto socket = raw.Open(0, false);
  const std::vector<std::uint8_t> probe{'O', '3', 'L', 'N', kProtocolVersion, 10, kNoPlayer, 0, 0, 0, 0, 0};
  for (int i = 0; i < 200; ++i) socket->Send(busy.GameAddress(), probe);
  world.Run(20);
  std::array<std::uint8_t, 64> buffer{};
  Address from;
  std::size_t answers = 0;
  while (const auto size = socket->Receive(buffer, &from))
    answers += ParseBeacon(std::span(buffer.data(), *size)).has_value() ? 1U : 0U;
  Require(answers == kMaxProbeRepliesPerSecond, "probe answers are rate-limited");
}

// A host on another network (a remembered host): no sweep or broadcast
// reaches it; the known-host probe does.
void TestKnownHostElsewhere() {
  World world;
  world.Network.DropBroadcast = true;
  Peer &host = world.AddAt(0x105); // 10.0.1.5
  Peer &plain = world.AddAt(3);
  Peer &remembering = world.AddAt(4);
  host.Lan.Host("Far", 4);
  plain.Lan.StartBrowsing();
  remembering.Lan.SetKnownHosts({0, host.Machine.Ip()});
  remembering.Lan.StartBrowsing();
  Require(world.RunUntil([&] { return !remembering.Lan.Sessions().empty(); }, 1100), "known host found in a second");
  world.Run(3000);
  Require(plain.Lan.Sessions().empty(), "not found by the sweep of another /24");
  std::vector<std::uint32_t> many(12, 0x0A000001U);
  for (std::uint32_t i = 0; i < many.size(); ++i) many[i] += i;
  remembering.Lan.SetKnownHosts(many);
  const std::uint64_t before = remembering.Lan.ProbesSent();
  world.Run(1000);
  Require(remembering.Lan.ProbesSent() - before <= 2U + kMaxKnownHosts + 1U + 16U * 20U,
          "at most kMaxKnownHosts known hosts probed");
}

void TestLobbyHelpers() {
  std::vector<SessionInfo> sessions(4);
  sessions[0] = {.Host = {1, 1}, .SessionId = 1, .HostName = "Old", .Players = 1, .MaxPlayers = 4, .Version = 9};
  sessions[1] = {.Host = {2, 1}, .SessionId = 2, .HostName = "Full", .Players = 4, .MaxPlayers = 4,
                 .Version = kProtocolVersion, .Compatible = true};
  sessions[2] = {.Host = {3, 1}, .SessionId = 3, .HostName = "One", .Players = 1, .MaxPlayers = 4,
                 .Version = kProtocolVersion, .Compatible = true};
  sessions[3] = {.Host = {4, 1}, .SessionId = 4, .HostName = "Two", .Players = 2, .MaxPlayers = 4,
                 .Version = kProtocolVersion, .Compatible = true};
  Require(PickSession(sessions) == &sessions[3], "Play together picks the compatible game with the most players");
  Require(PickSession(std::span(sessions.data(), 2)) == nullptr, "nothing to pick among other versions and full");

  std::vector<std::uint32_t> hosts;
  for (std::uint32_t ip = 1; ip <= 10; ++ip) RememberHost(hosts, 0xC0A80100U | ip);
  RememberHost(hosts, 0xC0A80105U);
  RememberHost(hosts, 0);
  Require(hosts.size() == kMaxKnownHosts && hosts[0] == 0xC0A80105U && hosts[1] == 0xC0A8010AU &&
              std::count(hosts.begin(), hosts.end(), 0xC0A80105U) == 1,
          "remembered hosts: newest first, unique, capped");
  const std::string text = FormatKnownHosts(hosts);
  Require(text.starts_with("192.168.1.5\n192.168.1.10\n"), "one address per line");
  Require(ParseKnownHosts(text) == hosts, "known hosts round trip");
  Require(ParseKnownHosts("10.0.0.1\r\nnot an address\n\n10.0.0.1:5000\n10.0.0.2") ==
              std::vector<std::uint32_t>{0x0A000001U, 0x0A000002U},
          "bad lines skipped, duplicates dropped, CRLF and ports accepted");
}

// A player of the panel: the session on a fake machine and its lobby.
struct PanelPlayer {
  Peer &Machine;
  Lobby Flow;
  bool PanelOpen = true;
  std::vector<Lobby::ActionType> Actions;
  void Tick(std::uint64_t now) {
    if (PanelOpen) Flow.KeepSearching(now);
    Session &lan = Machine.Lan;
    const Lobby::Action action =
        Flow.Update(now, {lan.State(), lan.Browsing(), lan.Sessions(), lan.SessionId(), lan.Players().size()});
    if (action.Type != Lobby::ActionType::None) Actions.push_back(action.Type);
    switch (action.Type) {
    case Lobby::ActionType::None: break;
    case Lobby::ActionType::StartSearch: Require(lan.StartBrowsing(), "lobby search starts"); break;
    case Lobby::ActionType::StopSearch: lan.StopBrowsing(); break;
    case Lobby::ActionType::Join:
      lan.StopBrowsing();
      Require(lan.Join(action.Target, "Player"), "lobby join");
      break;
    case Lobby::ActionType::Host:
      lan.StopBrowsing();
      Require(lan.Host("Player", 4), "lobby host");
      break;
    case Lobby::ActionType::Rejoin:
      lan.Leave();
      Require(lan.Join(action.Target, "Player"), "lobby rejoin");
      break;
    }
  }
  std::size_t Count(Lobby::ActionType type) const {
    return static_cast<std::size_t>(std::count(Actions.begin(), Actions.end(), type));
  }
};

template <typename Condition>
bool RunPanels(World &world, std::vector<PanelPlayer *> players, Condition condition, std::uint64_t limitMs) {
  for (std::uint64_t waited = 0; waited < limitMs; waited += 10) {
    if (condition()) return true;
    world.Run(10);
    for (PanelPlayer *player : players) player->Tick(world.Now);
  }
  return condition();
}

void TestPanelFlow(bool dropBroadcast) {
  World world;
  world.Network.DropBroadcast = dropBroadcast;
  PanelPlayer a{world.Add()}, b{world.AddAt(30)}, c{world.AddAt(31)};
  // A opens Multiplayer: the search starts with nothing pressed.
  a.PanelOpen = true;
  RunPanels(world, {&a}, [] { return false; }, 100);
  Require(a.Machine.Lan.Browsing() && a.Count(Lobby::ActionType::StartSearch) == 1U, "opening the panel searches");
  // Play together with nobody around: it hosts after the settle time.
  a.Flow.RequestPlayTogether(world.Now, 0);
  Require(RunPanels(world, {&a}, [&] { return a.Machine.Lan.State() == SessionState::Host; }, 2300) == false,
          "not before kPlayTogetherSettleMs");
  Require(RunPanels(world, {&a}, [&] { return a.Machine.Lan.State() == SessionState::Host; }, 500),
          "Play together hosts when nothing is found");
  // B opens the panel: A's game is listed live; one press joins it.
  Require(RunPanels(world, {&a, &b}, [&] { return !b.Machine.Lan.Sessions().empty(); }, 1500),
          "B's list fills with A's game, nothing typed");
  b.Flow.RequestPlayTogether(world.Now, 1000);
  Require(RunPanels(world, {&a, &b}, [&] { return b.Machine.Lan.State() == SessionState::Client; }, 500),
          "B's Play together joins A at once");
  Require(!b.Machine.Lan.Browsing() && b.Count(Lobby::ActionType::Host) == 0U, "B stopped searching, did not host");
  RunPanels(world, {&a, &b}, [] { return false; }, 12500); // past A's merge window
  Require(!a.Machine.Lan.Browsing() && a.Machine.Lan.Players().size() == 2U, "A's search ends with a player in");
  // C closes the panel: its search stops within kSearchLeaseMs.
  RunPanels(world, {&a, &b, &c}, [&] { return c.Machine.Lan.Sessions().size() == 1U; }, 1500);
  c.PanelOpen = false;
  Require(RunPanels(world, {&a, &b, &c}, [&] { return !c.Machine.Lan.Browsing(); }, kSearchLeaseMs + 50),
          "closing the panel stops the search");
}

// Two players press Play together at once with nobody hosting: both host,
// then the newer game joins the older one.
void TestPlayTogetherAtOnce(bool dropBroadcast) {
  World world;
  world.Network.DropBroadcast = dropBroadcast;
  PanelPlayer a{world.Add()}, b{world.AddAt(30)};
  RunPanels(world, {&a, &b}, [] { return false; }, 50);
  a.Flow.RequestPlayTogether(world.Now, 0);
  b.Flow.RequestPlayTogether(world.Now, 0);
  Require(RunPanels(world, {&a, &b},
                    [&] {
                      return a.Machine.Lan.State() == SessionState::Client ||
                             b.Machine.Lan.State() == SessionState::Client;
                    },
                    kPlayTogetherSettleMs + kPlayTogetherMergeMs),
          "two simultaneous Play together presses end in one game");
  const bool aHosts = a.Machine.Lan.State() == SessionState::Host;
  Peer &host = aHosts ? a.Machine : b.Machine;
  Peer &client = aHosts ? b.Machine : a.Machine;
  Require(client.Lan.State() == SessionState::Client && (aHosts ? b : a).Count(Lobby::ActionType::Rejoin) == 1U,
          "the newer host rejoined");
  Require(host.Lan.SessionId() == client.Lan.SessionId(), "same game");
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
  TestSweepTargets();
  TestDiscoveryWithoutBroadcasts();
  TestKnownHostElsewhere();
  TestLobbyHelpers();
  TestPanelFlow(false);
  TestPanelFlow(true);
  TestPlayTogetherAtOnce(false);
  TestPlayTogetherAtOnce(true);
  TestLocalAddresses();
  TestRealLoopback();
  TestInProcessLink();
  TestLinkPause();
  std::printf("oot3d_lan_session_tests: ok\n");
  return 0;
}
