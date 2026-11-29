// LAN multiplayer test peer (developer tool, not shipped): plays a second
// player without the game against the port (Switch or PC): finds a game with
// nothing typed, joins one by address, or hosts one.
//
//   oot3d_lan_peer_tool find [--list-only 1] [--known A.B.C.D] [options]
//   oot3d_lan_peer_tool host [options]
//   oot3d_lan_peer_tool <host[:port]> [options]
//   options: [--name N] [--seconds S] [--mirror DX] [--tunic RRGGBB|default]
//            [--give SLOT:ITEM@T] [--set OFFSET:BIT@T] [--clear OFFSET:BIT@T]
//            [--commands FILE]
//
// find         searches as the game's Multiplayer panel does (beacons, probes
//              and the subnet sweep; --known adds a remembered host) and
//              joins the first game it lists (--list-only 1: lists only).
// host         hosts a game the port finds in its Multiplayer list.
// --mirror DX  sends every pose received from another player back as this
//              player's own, DX units along world X: that player sees its
//              Link followed by a ghost through the whole network path.
// --tunic      the mirrored poses' tunic colour (oot3d_tunic_colors.h):
//              RRGGBB, or "default" for the game's; without it they keep the
//              colour received.
// --give       at second T, a shared-progress ItemSlot event (oot3d_lan_progress.h).
// --set/clear  at second T, a BitSet/BitClear event on save byte OFFSET (hex).
// --commands   lines appended to FILE while it runs: "scene chest|switch|collect
//              set|clear" (all 32 flags of that field in the scene another
//              player is in), "set|clear OFFSET BIT" or "give SLOT ITEM" (hex).
// Prints the session events and each progress message it receives.
#include "oot3d_lan_lobby.h"
#include "oot3d_lan_progress.h"
#include "oot3d_lan_session.h"
#include "oot3d_lan_socket.h"

#include <array>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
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
// Then rotation (3 s16), mesh masks (2 u32), tunic (s8), its colour (u32).
constexpr std::size_t kPoseColorOffset = kPosePositionOffset + 12U + 6U + 8U + 1U;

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
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s find|host|<host[:port]> [--list-only 1] [--known A.B.C.D] [--name N] "
                         "[--seconds S] [--mirror DX] [--tunic RRGGBB|default] [--give SLOT:ITEM@T] [--set OFFSET:BIT@T] "
                         "[--clear OFFSET:BIT@T]\n", argv[0]);
    return 2;
  }
  const std::string target = argv[1];
  const bool find = target == "find", hosting = target == "host";
  std::string name = "PeerTool";
  double seconds = 120.0;
  bool mirror = false, listOnly = false;
  float mirrorDx = 0.0F;
  std::optional<std::uint32_t> tunicColor; // 0xRRGGBBFF, 0 the game's
  std::vector<Timed> timed;
  std::vector<std::uint32_t> known;
  std::string commandsPath;
  std::size_t commandsRead = 0U;
  double lastCommandCheck = 0.0;
  int lastScene = -1;
  for (int index = 2; index + 1 < argc; index += 2) {
    const std::string flag = argv[index], value = argv[index + 1];
    if (flag == "--name") {
      name = value;
    } else if (flag == "--seconds") {
      seconds = std::atof(value.c_str());
    } else if (flag == "--mirror") {
      mirror = true;
      mirrorDx = static_cast<float>(std::atof(value.c_str()));
    } else if (flag == "--tunic") {
      char *end = nullptr;
      const unsigned long rgb = std::strtoul(value.c_str(), &end, 16);
      if (value != "default" && (value.size() != 6U || end == nullptr || *end != '\0')) {
        std::fprintf(stderr, "bad --tunic %s (RRGGBB or default)\n", value.c_str());
        return 2;
      }
      tunicColor = value == "default" ? 0U : static_cast<std::uint32_t>(rgb) << 8U | 0xFFU;
    } else if (flag == "--list-only") {
      listOnly = value != "0";
    } else if (flag == "--known") {
      if (const auto address = Lan::ParseAddress(value, Lan::kDefaultGamePort)) known.push_back(address->Ip);
    } else if (flag == "--commands") {
      commandsPath = value;
    } else if (flag == "--give" || flag == "--set" || flag == "--clear") {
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
        event = {flag == "--set" ? LanProgress::EventType::BitSet : LanProgress::EventType::BitClear,
                 static_cast<std::uint16_t>(a), static_cast<std::uint8_t>(b), 0U};
      }
      timed.push_back({event, at});
    }
  }

  auto transport = Lan::CreateUdpTransport();
  Lan::Session session(*transport);
  const auto start = std::chrono::steady_clock::now();
  if (find) {
    std::printf("searching; this device:");
    for (const Lan::Subnet &subnet : Lan::LocalSubnets()) {
      const std::string address = Lan::FormatAddress({subnet.Ip, 0});
      std::printf(" %s/%d", address.substr(0, address.find(':')).c_str(), std::popcount(subnet.Mask));
    }
    std::printf("\n");
    session.SetKnownHosts(known);
    if (!session.StartBrowsing()) {
      std::fprintf(stderr, "cannot search: no socket\n");
      return 1;
    }
  } else if (hosting) {
    if (!session.Host(name, Lan::kMaxPlayers)) {
      std::fprintf(stderr, "cannot host: no socket\n");
      return 1;
    }
    std::printf("hosting on port %u as %s\n", session.LocalPort(), session.LocalName().c_str());
  } else if (!session.Join(target, name)) {
    std::fprintf(stderr, "not an address: %s\n", target.c_str());
    return 2;
  }
  std::uint64_t posesIn = 0, posesOut = 0;
  std::array<int, Lan::kMaxPlayers> lastPlace{-1, -1, -1, -1};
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
          // 'L' 'G' version, s16 scene, s8 room, u8 age: printed as it changes.
          const int scene = static_cast<std::int16_t>(event.Bytes[3] | (event.Bytes[4] << 8U));
          const int place = scene * 256 + event.Bytes[5];
          if (place != lastPlace[event.Player & 3U]) {
            lastPlace[event.Player & 3U] = place;
            lastScene = scene;
            std::printf("[%6.2f] player %u is in scene 0x%02X room %d (%s)\n", now, event.Player, scene,
                        static_cast<std::int8_t>(event.Bytes[5]), event.Bytes[6] == 0U ? "adult" : "child");
          }
          if (mirror) {
            std::vector<std::uint8_t> pose = event.Bytes;
            float x = 0.0F;
            std::memcpy(&x, pose.data() + kPosePositionOffset, sizeof(x));
            x += mirrorDx;
            std::memcpy(pose.data() + kPosePositionOffset, &x, sizeof(x));
            if (tunicColor && pose.size() >= kPoseColorOffset + 4U)
              for (std::size_t i = 0; i < 4U; ++i)
                pose[kPoseColorOffset + i] = static_cast<std::uint8_t>(*tunicColor >> (8U * i));
            if (session.Send(Lan::kAllPlayers, Lan::Channel::Unreliable, pose)) ++posesOut;
          }
        }
        break;
      case Lan::EventType::SessionListChanged:
        std::printf("[%6.2f] games found: %zu (probes sent %llu)\n", now, session.Sessions().size(),
                    static_cast<unsigned long long>(session.ProbesSent()));
        for (const Lan::SessionInfo &info : session.Sessions())
          std::printf("         %s  %u/%u players  %s%s\n", info.HostName.c_str(), info.Players, info.MaxPlayers,
                      Lan::FormatAddress(info.Host).c_str(), info.Compatible ? "" : "  (another version)");
        break;
      }
    }
    if (find && !listOnly && session.State() == Lan::SessionState::Idle) {
      if (const Lan::SessionInfo *pick = Lan::PickSession(session.Sessions())) {
        const Lan::Address host = pick->Host;
        std::printf("[%6.2f] joining %s at %s (nothing typed)\n", now, pick->HostName.c_str(),
                    Lan::FormatAddress(host).c_str());
        session.StopBrowsing();
        session.Join(host, name);
      }
    }
    // Commands appended to --commands FILE while running, one per line:
    //   scene chest|switch|collect set|clear   all 32 flags of that field of
    //                                          the scene another player is in
    //   set|clear OFFSET(hex) BIT              one save bit
    //   give SLOT ITEM (hex)                   an ItemSlot event
    if (!commandsPath.empty() && now - lastCommandCheck >= 0.25) {
      lastCommandCheck = now;
      if (std::FILE *file = std::fopen(commandsPath.c_str(), "rb")) {
        std::fseek(file, static_cast<long>(commandsRead), SEEK_SET);
        char line[128];
        while (std::fgets(line, sizeof(line), file) != nullptr) {
          commandsRead += std::strlen(line);
          char word[16] = {}, field[16] = {}, mode[16] = {};
          unsigned offset = 0, bit = 0;
          std::vector<LanProgress::Event> events;
          if (std::sscanf(line, "scene %15s %15s", field, mode) == 2 && lastScene >= 0) {
            const std::string which = field;
            const unsigned index = which == "chest" ? 0U : which == "switch" ? 1U : which == "collect" ? 3U : 9U;
            const auto type = std::string(mode) == "set" ? LanProgress::EventType::BitSet
                                                         : LanProgress::EventType::BitClear;
            for (unsigned byte = 0; index < 4U && byte < 4U; ++byte)
              for (unsigned b = 0; b < 8U; ++b)
                events.push_back({type,
                                  static_cast<std::uint16_t>(LanProgress::kSceneFlagsOffset +
                                                             LanProgress::kSceneFlagsStride * lastScene +
                                                             4U * index + byte),
                                  static_cast<std::uint8_t>(b), 0U});
          } else if (std::sscanf(line, "give %x %x", &offset, &bit) == 2) {
            events.push_back({LanProgress::EventType::ItemSlot, 0U, static_cast<std::uint8_t>(offset),
                              static_cast<std::uint8_t>(bit)});
          } else if (std::sscanf(line, "%15s %x %u", word, &offset, &bit) == 3) {
            events.push_back({std::string(word) == "set" ? LanProgress::EventType::BitSet
                                                         : LanProgress::EventType::BitClear,
                              static_cast<std::uint16_t>(offset), static_cast<std::uint8_t>(bit), 0U});
          }
          const bool sent = !events.empty() &&
                            session.Send(Lan::kAllPlayers, Lan::Channel::Reliable, LanProgress::EncodeEvents(events));
          std::printf("[%6.2f] command %s -> %zu events %s\n", now, line, events.size(), sent ? "sent" : "not sent");
        }
        std::fclose(file);
      }
    }
    if ((session.State() == Lan::SessionState::Client || session.State() == Lan::SessionState::Host) &&
        session.Players().size() > 1U) {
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
