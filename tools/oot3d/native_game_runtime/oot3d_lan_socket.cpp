#include "oot3d_lan_socket.h"

#include <algorithm>
#include <charconv>
#include <deque>
#include <mutex>
#include <utility>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#if defined(__SWITCH__)
#include <switch.h>
#else
#include <ifaddrs.h>
#include <net/if.h>
#endif
#endif

namespace Oot3dNativeGame::Lan {
namespace {

#if defined(_WIN32)
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;
void CloseNative(NativeSocket socket) { closesocket(socket); }
#else
using NativeSocket = int;
constexpr NativeSocket kInvalidSocket = -1;
void CloseNative(NativeSocket socket) { close(socket); }
#endif

std::mutex gDriverMutex;
int gDriverUsers = 0;
#if defined(__SWITCH__)
bool gDriverOwned = false;
#endif

sockaddr_in ToSockaddr(const Address &address) {
  sockaddr_in out{};
  out.sin_family = AF_INET;
  out.sin_port = htons(address.Port);
  out.sin_addr.s_addr = htonl(address.Ip);
  return out;
}

bool SetNonBlocking(NativeSocket socket) {
#if defined(_WIN32)
  u_long enabled = 1;
  return ioctlsocket(socket, FIONBIO, &enabled) == 0;
#else
  const int flags = fcntl(socket, F_GETFL, 0);
  return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

bool SetFlag(NativeSocket socket, int option) {
  const int enabled = 1;
  return setsockopt(socket, SOL_SOCKET, option, reinterpret_cast<const char *>(&enabled), sizeof(enabled)) == 0;
}

class UdpSocket final : public DatagramSocket {
public:
  UdpSocket(NativeSocket socket, std::uint16_t port) : mSocket(socket), mPort(port) {}
  ~UdpSocket() override {
    CloseNative(mSocket);
    ReleaseSocketDriver();
  }
  UdpSocket(const UdpSocket &) = delete;
  UdpSocket &operator=(const UdpSocket &) = delete;

  bool Send(const Address &to, std::span<const std::uint8_t> bytes) override {
    const sockaddr_in target = ToSockaddr(to);
#if defined(_WIN32)
    const int sent = sendto(mSocket, reinterpret_cast<const char *>(bytes.data()), static_cast<int>(bytes.size()), 0,
                            reinterpret_cast<const sockaddr *>(&target), sizeof(target));
#else
    const auto sent = sendto(mSocket, bytes.data(), bytes.size(), MSG_DONTWAIT,
                             reinterpret_cast<const sockaddr *>(&target), sizeof(target));
#endif
    return sent >= 0 && static_cast<std::size_t>(sent) == bytes.size();
  }

  std::optional<std::size_t> Receive(std::span<std::uint8_t> buffer, Address *from) override {
    // Errors other than "nothing pending" (an ICMP report on Windows, a signal)
    // are skipped a bounded number of times.
    for (int attempt = 0; attempt < 16; ++attempt) {
      sockaddr_in source{};
#if defined(_WIN32)
      int length = sizeof(source);
      const int received = recvfrom(mSocket, reinterpret_cast<char *>(buffer.data()), static_cast<int>(buffer.size()),
                                    0, reinterpret_cast<sockaddr *>(&source), &length);
      if (received < 0) {
        const int error = WSAGetLastError();
        if (error == WSAEWOULDBLOCK) return std::nullopt;
        if (error == WSAECONNRESET || error == WSAEMSGSIZE || error == WSAEINTR) continue;
        return std::nullopt;
      }
#else
      socklen_t length = sizeof(source);
      const auto received = recvfrom(mSocket, buffer.data(), buffer.size(), MSG_DONTWAIT,
                                     reinterpret_cast<sockaddr *>(&source), &length);
      if (received < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) return std::nullopt;
        if (errno == EINTR || errno == ECONNREFUSED) continue;
        return std::nullopt;
      }
#endif
      if (source.sin_family != AF_INET) continue;
      from->Ip = ntohl(source.sin_addr.s_addr);
      from->Port = ntohs(source.sin_port);
      return static_cast<std::size_t>(received);
    }
    return std::nullopt;
  }

  std::uint16_t LocalPort() const override { return mPort; }

private:
  NativeSocket mSocket;
  std::uint16_t mPort;
};

class UdpTransport final : public Transport {
public:
  std::unique_ptr<DatagramSocket> Open(std::uint16_t port, bool shared) override {
    if (!AcquireSocketDriver()) return nullptr;
    const NativeSocket socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket == kInvalidSocket) {
      ReleaseSocketDriver();
      return nullptr;
    }
    const sockaddr_in local = ToSockaddr(Address{0, port});
    bool ready = SetNonBlocking(socket) && SetFlag(socket, SO_BROADCAST);
#if defined(__linux__)
    // Linux sets Don't Fragment on UDP: a ghost pose (~1.4 KB) over a link
    // with a smaller MTU (WSL's 1280, VPNs) would fail to send instead of
    // fragmenting as it does on the Switch and Windows.
    if (ready) {
      const int discover = IP_PMTUDISC_DONT;
      ready = setsockopt(socket, IPPROTO_IP, IP_MTU_DISCOVER, &discover, sizeof(discover)) == 0;
    }
#endif
    if (ready && shared) ready = SetFlag(socket, SO_REUSEADDR);
    ready = ready && bind(socket, reinterpret_cast<const sockaddr *>(&local), sizeof(local)) == 0;
    sockaddr_in bound{};
#if defined(_WIN32)
    int length = sizeof(bound);
#else
    socklen_t length = sizeof(bound);
#endif
    ready = ready && getsockname(socket, reinterpret_cast<sockaddr *>(&bound), &length) == 0;
    if (!ready) {
      CloseNative(socket);
      ReleaseSocketDriver();
      return nullptr;
    }
    return std::make_unique<UdpSocket>(socket, ntohs(bound.sin_port));
  }

  void Subnets(std::vector<Subnet> *subnets) override { *subnets = LocalSubnets(); }
};

} // namespace

std::optional<Address> ParseAddress(std::string_view text, std::uint16_t defaultPort) {
  while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
  while (!text.empty() && text.back() == ' ') text.remove_suffix(1);
  Address address{0, defaultPort};
  const std::size_t colon = text.find(':');
  std::string_view host = text.substr(0, colon);
  if (colon != std::string_view::npos) {
    const std::string_view port = text.substr(colon + 1);
    unsigned value = 0;
    const auto [end, error] = std::from_chars(port.data(), port.data() + port.size(), value);
    if (port.empty() || error != std::errc{} || end != port.data() + port.size() || value > 0xFFFFU)
      return std::nullopt;
    address.Port = static_cast<std::uint16_t>(value);
  }
  for (int part = 0; part < 4; ++part) {
    const std::size_t dot = host.find('.');
    if ((part < 3) == (dot == std::string_view::npos)) return std::nullopt;
    const std::string_view digits = host.substr(0, dot);
    unsigned value = 0;
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
    if (digits.empty() || digits.size() > 3 || error != std::errc{} || end != digits.data() + digits.size() ||
        value > 255U)
      return std::nullopt;
    address.Ip = (address.Ip << 8) | value;
    host = part < 3 ? host.substr(dot + 1) : std::string_view{};
  }
  if (address.Ip == 0 || address.Port == 0) return std::nullopt;
  return address;
}

std::vector<Subnet> LocalSubnets() {
  std::vector<Subnet> subnets;
  const auto add = [&](std::uint32_t ip, std::uint32_t mask) {
    if (ip == 0 || (ip >> 24) == 127U || (ip >> 16) == 0xA9FEU) return; // loopback, link-local
    const Subnet subnet{ip, mask};
    if (std::find(subnets.begin(), subnets.end(), subnet) == subnets.end()) subnets.push_back(subnet);
  };
#if defined(__SWITCH__)
  if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
    u32 ip = 0, mask = 0, gateway = 0, dns1 = 0, dns2 = 0;
    if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&ip, &mask, &gateway, &dns1, &dns2))) add(ntohl(ip), ntohl(mask));
    nifmExit();
  }
#elif defined(_WIN32)
  std::vector<unsigned char> buffer;
  ULONG size = 16U * 1024U;
  ULONG result = ERROR_BUFFER_OVERFLOW;
  for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
    buffer.resize(size);
    result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                  nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.data()), &size);
  }
  if (result != NO_ERROR) return subnets;
  for (const auto *adapter = reinterpret_cast<const IP_ADAPTER_ADDRESSES *>(buffer.data()); adapter != nullptr;
       adapter = adapter->Next) {
    if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
    for (const auto *unicast = adapter->FirstUnicastAddress; unicast != nullptr; unicast = unicast->Next) {
      const sockaddr *address = unicast->Address.lpSockaddr;
      if (address == nullptr || address->sa_family != AF_INET) continue;
      const unsigned prefix = std::min<unsigned>(unicast->OnLinkPrefixLength, 32U);
      add(ntohl(reinterpret_cast<const sockaddr_in *>(address)->sin_addr.s_addr),
          prefix == 0U ? 0U : 0xFFFFFFFFU << (32U - prefix));
    }
  }
#else
  ifaddrs *list = nullptr;
  if (getifaddrs(&list) != 0) return subnets;
  for (const ifaddrs *entry = list; entry != nullptr; entry = entry->ifa_next) {
    if ((entry->ifa_flags & IFF_UP) == 0 || (entry->ifa_flags & IFF_LOOPBACK) != 0) continue;
    if (entry->ifa_addr == nullptr || entry->ifa_addr->sa_family != AF_INET) continue;
    const std::uint32_t mask = entry->ifa_netmask != nullptr && entry->ifa_netmask->sa_family == AF_INET
                                   ? ntohl(reinterpret_cast<const sockaddr_in *>(entry->ifa_netmask)->sin_addr.s_addr)
                                   : 0U;
    add(ntohl(reinterpret_cast<const sockaddr_in *>(entry->ifa_addr)->sin_addr.s_addr), mask);
  }
  freeifaddrs(list);
#endif
  return subnets;
}

std::vector<Address> LocalAddresses() {
  std::vector<Address> addresses;
  for (const Subnet &subnet : LocalSubnets()) {
    const Address address{subnet.Ip, 0};
    if (std::find(addresses.begin(), addresses.end(), address) == addresses.end()) addresses.push_back(address);
  }
  return addresses;
}

std::string FormatAddress(const Address &address) {
  std::string out;
  for (int shift = 24; shift >= 0; shift -= 8) {
    out += std::to_string((address.Ip >> shift) & 0xFFU);
    if (shift != 0) out += '.';
  }
  out += ':';
  out += std::to_string(address.Port);
  return out;
}

std::unique_ptr<Transport> CreateUdpTransport() { return std::make_unique<UdpTransport>(); }

bool AcquireSocketDriver() {
  const std::lock_guard lock(gDriverMutex);
  if (gDriverUsers == 0) {
#if defined(__SWITCH__)
    const Result result = socketInitializeDefault();
    if (R_SUCCEEDED(result)) {
      gDriverOwned = true;
    } else if (result == MAKERESULT(Module_Libnx, LibnxError_AlreadyInitialized)) {
      gDriverOwned = false;
    } else {
      return false;
    }
#elif defined(_WIN32)
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return false;
#endif
  }
  ++gDriverUsers;
  return true;
}

void ReleaseSocketDriver() {
  const std::lock_guard lock(gDriverMutex);
  if (gDriverUsers == 0 || --gDriverUsers != 0) return;
#if defined(__SWITCH__)
  if (gDriverOwned) socketExit();
  gDriverOwned = false;
#elif defined(_WIN32)
  WSACleanup();
#endif
}

namespace {

// The wire of CreateInProcessLink: every socket bound on either side, each
// with its queue.
struct InProcessWire {
  struct Endpoint {
    Address Local;
    std::deque<std::pair<Address, std::vector<std::uint8_t>>> Queue;
  };
  std::mutex Mutex;
  std::vector<Endpoint *> Bound;

  // Under Mutex.
  bool Taken(const Address &address) const {
    return std::any_of(Bound.begin(), Bound.end(), [&](const Endpoint *bound) { return bound->Local == address; });
  }
};

class InProcessSocket final : public DatagramSocket {
public:
  // Bound by the caller, under the wire's mutex.
  InProcessSocket(std::shared_ptr<InProcessWire> wire, const Address &local) : mWire(std::move(wire)) {
    mEndpoint.Local = local;
  }
  ~InProcessSocket() override {
    const std::lock_guard lock(mWire->Mutex);
    std::erase(mWire->Bound, &mEndpoint);
  }
  InProcessWire::Endpoint *Endpoint() noexcept { return &mEndpoint; }

  bool Send(const Address &to, std::span<const std::uint8_t> bytes) override {
    const std::lock_guard lock(mWire->Mutex);
    for (InProcessWire::Endpoint *bound : mWire->Bound) {
      if (bound->Local != to) continue;
      if (bound->Queue.size() < kInProcessQueueLimit)
        bound->Queue.emplace_back(mEndpoint.Local, std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
      break;
    }
    // Handed to the wire, delivered or not (as a datagram on a network).
    return true;
  }
  std::optional<std::size_t> Receive(std::span<std::uint8_t> buffer, Address *from) override {
    std::pair<Address, std::vector<std::uint8_t>> datagram;
    {
      const std::lock_guard lock(mWire->Mutex);
      if (mEndpoint.Queue.empty()) return std::nullopt;
      datagram = std::move(mEndpoint.Queue.front());
      mEndpoint.Queue.pop_front();
    }
    *from = datagram.first;
    const std::size_t size = std::min(datagram.second.size(), buffer.size());
    std::copy_n(datagram.second.begin(), size, buffer.begin());
    return size;
  }
  std::uint16_t LocalPort() const override { return mEndpoint.Local.Port; }

private:
  std::shared_ptr<InProcessWire> mWire;
  InProcessWire::Endpoint mEndpoint;
};

class InProcessTransport final : public Transport {
public:
  InProcessTransport(std::shared_ptr<InProcessWire> wire, std::uint32_t ip) : mWire(std::move(wire)), mIp(ip) {}

  // `shared` is not needed: nothing searches on this wire.
  std::unique_ptr<DatagramSocket> Open(std::uint16_t port, bool) override {
    const std::lock_guard lock(mWire->Mutex);
    if (port == 0U) {
      // The lowest free one: a client that joins again (its session timed
      // out) comes from the same address, so the host replaces its old link
      // at once instead of refusing it as a third player until that times out.
      for (std::uint32_t candidate = 49152U; candidate <= 65535U && port == 0U; ++candidate)
        if (!mWire->Taken({mIp, static_cast<std::uint16_t>(candidate)})) port = static_cast<std::uint16_t>(candidate);
      if (port == 0U) return nullptr;
    } else if (mWire->Taken({mIp, port})) {
      return nullptr;
    }
    auto socket = std::make_unique<InProcessSocket>(mWire, Address{mIp, port});
    mWire->Bound.push_back(socket->Endpoint());
    return socket;
  }
  void Subnets(std::vector<Subnet> *subnets) override { subnets->clear(); }

private:
  std::shared_ptr<InProcessWire> mWire;
  std::uint32_t mIp;
};

} // namespace

std::array<std::unique_ptr<Transport>, 2> CreateInProcessLink() {
  auto wire = std::make_shared<InProcessWire>();
  return {std::make_unique<InProcessTransport>(wire, InProcessLinkIp(0)),
          std::make_unique<InProcessTransport>(wire, InProcessLinkIp(1))};
}

} // namespace Oot3dNativeGame::Lan
