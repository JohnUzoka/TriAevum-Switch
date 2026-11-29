// LAN multiplayer transport: IPv4 UDP datagrams behind a small interface so the
// session layer (oot3d_lan_session.h) runs over real sockets or, in tests, over
// an in-process fake network.
//
// Real sockets: POSIX on the host build, libnx BSD sockets on the Switch
// (__SWITCH__), Winsock under _WIN32. Every socket is non-blocking and is
// polled; nothing here starts a thread.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::Lan {

// An IPv4 endpoint, both fields in host byte order (127.0.0.1 is 0x7F000001).
struct Address {
  std::uint32_t Ip = 0;
  std::uint16_t Port = 0;
  friend bool operator==(const Address &, const Address &) = default;
};

inline constexpr std::uint32_t kLimitedBroadcastIp = 0xFFFFFFFFU;

// A local IPv4 network: this device's address on it and its netmask (both in
// host byte order; 192.168.1.20/24 is {0xC0A80114, 0xFFFFFF00}).
struct Subnet {
  std::uint32_t Ip = 0;
  std::uint32_t Mask = 0;
  friend bool operator==(const Subnet &, const Subnet &) = default;
};

// "a.b.c.d" or "a.b.c.d:port" (surrounding spaces allowed); the port falls back
// to defaultPort. Port 0 and the address 0.0.0.0 are rejected.
std::optional<Address> ParseAddress(std::string_view text, std::uint16_t defaultPort);
std::string FormatAddress(const Address &address);

class DatagramSocket {
public:
  virtual ~DatagramSocket() = default;
  // Fire and forget; false when the datagram could not be handed to the stack.
  virtual bool Send(const Address &to, std::span<const std::uint8_t> bytes) = 0;
  // The next pending datagram (its size; *from its source), or nullopt when
  // none is pending. Never blocks.
  virtual std::optional<std::size_t> Receive(std::span<std::uint8_t> buffer, Address *from) = 0;
  // The bound port (resolved when the socket was opened on port 0).
  virtual std::uint16_t LocalPort() const = 0;
};

class Transport {
public:
  virtual ~Transport() = default;
  // A UDP socket bound to every local IPv4 address on `port` (0 = ephemeral),
  // allowed to send broadcasts. `shared` lets several sockets of the same
  // machine bind the port and all receive its broadcasts (the discovery port).
  // nullptr when the port is taken or the network is unavailable.
  virtual std::unique_ptr<DatagramSocket> Open(std::uint16_t port, bool shared) = 0;
  // This device's IPv4 networks (not loopback or link-local): beacons go to
  // their directed broadcasts, searches probe their addresses.
  virtual void Subnets(std::vector<Subnet> *subnets) = 0;
};

// The platform's UDP stack. The socket driver is held only while a socket of
// it is open (see AcquireSocketDriver).
std::unique_ptr<Transport> CreateUdpTransport();

// Split screen (both players' games in one process): two transports joined
// by an in-process wire, each a machine of its own (InProcessLinkIp(0) and
// (1)) with no subnets, so no beacons and no searches. A datagram goes into
// the queue of the socket bound to its address, under the wire's mutex; with
// no socket there, or kInProcessQueueLimit datagrams already waiting in its
// queue (a full socket buffer), it is dropped. Either side may run on its own
// thread; the wire lives until both transports and their sockets are gone.
inline constexpr std::size_t kInProcessQueueLimit = 256U;
constexpr std::uint32_t InProcessLinkIp(int side) noexcept { return 0x7F500001U + static_cast<std::uint32_t>(side); }
std::array<std::unique_ptr<Transport>, 2> CreateInProcessLink();

// This device's IPv4 networks, not loopback or link-local (169.254/16); empty
// when offline. Switch: nifm's current address and mask (needs no socket
// driver); POSIX: getifaddrs; Windows: GetAdaptersAddresses (adapters that are
// up).
std::vector<Subnet> LocalSubnets();
// LocalSubnets' addresses (Port 0), for "others can join at a.b.c.d".
std::vector<Address> LocalAddresses();

// Reference-counted start of the platform socket driver: libnx
// socketInitializeDefault/socketExit on the Switch, WSAStartup/WSACleanup on
// Windows, nothing elsewhere. Every user of sockets in the process should go
// through this pair so one user's exit does not close another's sockets. On
// the Switch, a driver someone else already initialised without this pair is
// borrowed (used, never exited).
bool AcquireSocketDriver();
void ReleaseSocketDriver();

} // namespace Oot3dNativeGame::Lan
