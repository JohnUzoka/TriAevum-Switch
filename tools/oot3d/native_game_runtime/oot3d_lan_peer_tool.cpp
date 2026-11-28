// LAN multiplayer test peer (developer tool, not shipped): joins a game hosted
// by the port (Switch or PC) and plays a second player without the game.
//
//   oot3d_lan_peer_tool <host[:port]> [--name N] [--seconds S]
//                       [--mirror DX] [--give SLOT:ITEM@T] [--set OFFSET:BIT@T]
//
// --mirror DX  sends every pose received from the host back as this player's
//              own, DX units along world X: the host sees its Link followed
//              by a ghost through the whole network path.
// --give       at second T, a shared-progress ItemSlot event (oot3d_lan_progress.h).
// --set        at second T, a BitSet event on save byte OFFSET (hex).
// Prints the session events and each progress message it receives.
#include "oot3d_lan_progress.h"
#include "oot3d_lan_session.h"
#include "oot3d_lan_socket.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace Oot3dNativeGame;

struct Timed {
  LanProgress::Event Event;
  double At = 0.0;
  bool Sent = false;
};

// 'L' 'G' version, s16 scene, s8 room, u8 age, then position (3 floats).
constexpr std::size_t kPosePositionOffset = 7U;

void PrintProgress(std::uint8_t from, const std::vector<std::uint8_t> &bytes) {
  if (bytes.size() < 4U || bytes[0] != 'L' || bytes[1] != 'P') return;
  if (bytes[3] == 1U) {
    std::printf("progress from %u: snapshot (%zu bytes)\n", from, bytes.size());
    return;
  }
  const std::size_t count = bytes.size() >= 6U ? (bytes[4] | (bytes[5] << 8U)) : 0U;
  std::printf("progress from %u: %zu events\n", from, count);
  for (std::size_t index = 0; index < count && 6U + index * 5U + 5U <= bytes.size(); ++index) {
    const std::uint8_t *at = bytes.data() + 6U + index * 5U;
    const unsigned offset = at[1] | (at[2] << 8U);
    switch (at[0]) {
    case 1: std::printf("  set   save+0x%04X bit %u\n", offset, at[3]); break;
    case 2: std::printf("  clear save+0x%04X bit %u\n", offset, at[3]); break;
    case 3: std::printf("  upgrade field %u -> level %u\n", at[3], at[4]); break;
    case 4: std::printf("  item slot %u -> 0x%02X\n", at[3], at[4]); break;
    default: std::printf("  unknown type %u\n", at[0]); break;
    }
  }
}

} // namespace

int main(int argc, char **argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <host[:port]> [--name N] [--seconds S] [--mirror DX] "
                         "[--give SLOT:ITEM@T] [--set OFFSET:BIT@T]\n", argv[0]);
    return 2;
  }
  std::string host = argv[1], name = "PeerTool";
  double seconds = 120.0;
  bool mirror = false;
  float mirrorDx = 0.0F;
  std::vector<Timed> timed;
  for (int index = 2; index + 1 < argc; index += 2) {
    const std::string flag = argv[index], value = argv[index + 1];
    if (flag == "--name") {
      name = value;
    } else if (flag == "--seconds") {
      seconds = std::atof(value.c_str());
    } else if (flag == "--mirror") {
      mirror = true;
      mirrorDx = static_cast<float>(std::atof(value.c_str()));
    } else if (flag == "--give" || flag == "--set") {
      unsigned a = 0, b = 0;
      double at = 0.0;
      const bool give = flag == "--give";
      if (std::sscanf(value.c_str(), give ? "%u:%x@%lf" : "%x:%u@%lf", &a, &b, &at) != 3) {
        std::fprintf(stderr, "bad %s %s\n", flag.c_str(), value.c_str());
        return 2;
      }
      LanProgress::Event event;
      if (give) {
        event = {LanProgress::EventType::ItemSlot, 0U, static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b)};
      } else {
        event = {LanProgress::EventType::BitSet, static_cast<std::uint16_t>(a), static_cast<std::uint8_t>(b), 0U};
      }
      timed.push_back({event, at});
    }
  }

  auto transport = Lan::CreateUdpTransport();
  Lan::Session session(*transport);
  if (!session.Join(host, name)) {
    std::fprintf(stderr, "not an address: %s\n", host.c_str());
    return 2;
  }
  const auto start = std::chrono::steady_clock::now();
  std::uint64_t posesIn = 0, posesOut = 0;
  for (;;) {
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (now > seconds) break;
    for (const Lan::Event &event : session.Poll()) {
      switch (event.Type) {
      case Lan::EventType::Connected:
        std::printf("[%6.2f] connected as player %u (%s)\n", now, event.Player, event.Name.c_str());
        break;
      case Lan::EventType::PlayerJoined:
        std::printf("[%6.2f] player %u joined: %s\n", now, event.Player, event.Name.c_str());
        break;
      case Lan::EventType::PlayerLeft:
        std::printf("[%6.2f] player %u left\n", now, event.Player);
        break;
      case Lan::EventType::Disconnected:
        std::printf("[%6.2f] disconnected (%u)\n", now, static_cast<unsigned>(event.Disconnect));
        return 1;
      case Lan::EventType::Message:
        if (event.MessageChannel == Lan::Channel::Reliable) {
          PrintProgress(event.Player, event.Bytes);
        } else if (event.Bytes.size() > kPosePositionOffset + 12U && event.Bytes[0] == 'L' && event.Bytes[1] == 'G') {
          ++posesIn;
          if (mirror) {
            std::vector<std::uint8_t> pose = event.Bytes;
            float x = 0.0F;
            std::memcpy(&x, pose.data() + kPosePositionOffset, sizeof(x));
            x += mirrorDx;
            std::memcpy(pose.data() + kPosePositionOffset, &x, sizeof(x));
            if (session.Send(Lan::kAllPlayers, Lan::Channel::Unreliable, pose)) ++posesOut;
          }
        }
        break;
      case Lan::EventType::SessionListChanged:
        break;
      }
    }
    if (session.State() == Lan::SessionState::Client) {
      for (Timed &item : timed) {
        if (item.Sent || now < item.At) continue;
        const auto message = LanProgress::EncodeEvents(std::span<const LanProgress::Event>(&item.Event, 1));
        item.Sent = session.Send(Lan::kAllPlayers, Lan::Channel::Reliable, message);
        std::printf("[%6.2f] sent event type %u (%u, %u, 0x%04X): %s\n", now, static_cast<unsigned>(item.Event.Type),
                    item.Event.A, item.Event.B, item.Event.Offset, item.Sent ? "ok" : "failed");
      }
    }
    static double lastReport = 0.0;
    if (now - lastReport >= 5.0) {
      lastReport = now;
      std::printf("[%6.2f] state=%u players=%zu poses in=%llu out=%llu\n", now, static_cast<unsigned>(session.State()),
                  session.Players().size(), static_cast<unsigned long long>(posesIn),
                  static_cast<unsigned long long>(posesOut));
      std::fflush(stdout);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
  }
  session.Leave();
  session.Poll();
  return 0;
}
