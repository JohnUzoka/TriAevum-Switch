// LAN multiplayer (oot3d_lan_multiplayer.h) at split screen's join: player
// 1's session (its Wi-Fi settings read from config/) links to player 2's
// CreateLinked one over the in-process link, which reads none of them; the
// two connect through Tick, player 2 stays linked, and a second join after
// player 2 left connects again. Neither side writes a settings file. Over
// that link each game's ghost of the other player wears the other player's
// tunic colours (split screen: one setting per player).

#include "oot3d_lan_multiplayer.h"
#include "oot3d_lan_socket.h"
#include "oot3d_link_ghost.h"
#include "oot3d_native_a32_process.h"
#include "oot3d_tunic_colors.h"

#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>

namespace {

using namespace Oot3dNativeGame;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

// A guest with nothing mapped: no gameplay, so Tick only runs the session.
class NoServices final : public NativeA32HostServices {
public:
  NativeA32HostResult HandleSvc(uint32_t, oot3d::recomp::a32::GuestState &, NativeA32Memory &,
                                NativeA32HostContext &) override {
    return {};
  }
};

std::map<std::string, std::string> ReadFolder(const std::filesystem::path &folder) {
  std::map<std::string, std::string> files;
  for (const auto &entry : std::filesystem::directory_iterator(folder)) {
    std::ifstream file(entry.path(), std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    files[entry.path().filename().string()] = text.str();
  }
  return files;
}

void WriteFile(const std::filesystem::path &path, const std::string &text) {
  std::ofstream file(path, std::ios::trunc | std::ios::binary);
  file << text;
}

bool Connected(const LanMultiplayer::Status &status, Lan::SessionState state) {
  return status.State == state && status.Players.size() == 2U;
}

// Both games tick (player 1 first, as the window's frame loop and player
// 2's thread do) until each sees the other, at most 3 s.
bool TickUntilConnected(LanMultiplayer &one, LanMultiplayer &two, NativeA32Process &processOne,
                        NativeA32Process &processTwo) {
  const auto start = std::chrono::steady_clock::now();
  while (std::chrono::steady_clock::now() - start < std::chrono::seconds(3)) {
    one.Tick(processOne);
    two.Tick(processTwo);
    if (Connected(one.Snapshot(), Lan::SessionState::Host) && Connected(two.Snapshot(), Lan::SessionState::Client))
      return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return false;
}

std::unique_ptr<LanMultiplayer> Join(LanMultiplayer &one) {
  auto link = Lan::CreateInProcessLink();
  one.Link(std::move(link[0]), std::nullopt, "P1");
  return LanMultiplayer::CreateLinked(std::move(link[1]),
                                      Lan::Address{Lan::InProcessLinkIp(0), Lan::kDefaultGamePort}, "P2");
}

void TestSplitScreenJoin() {
  std::error_code error;
  const auto config = std::filesystem::temp_directory_path() /
                      ("oot3d_lan_multiplayer_tests_" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  std::filesystem::create_directories(config, error);
  Require(!error, "a config folder");
  WriteFile(config / kLanNameConfigName, "Wifi name\n");
  WriteFile(config / kLanLastHostConfigName, "192.168.1.5:47131\n");
  WriteFile(config / kLanKnownHostsConfigName, "192.168.1.5\n");
  const auto before = ReadFolder(config);

  const oot3d::recomp::a32::Registry registry{};
  NoServices services;
  NativeA32Process processOne(registry, services, NativeA32GuestWindowClaim::Leave);
  NativeA32Process processTwo(registry, services, NativeA32GuestWindowClaim::Leave);

  LanMultiplayer one(config);
  Require(one.Snapshot().Name == "Wifi name" && one.Snapshot().LastHost == "192.168.1.5:47131",
          "player 1 reads its Wi-Fi settings");

  auto two = Join(one);
  const auto linked = two->Snapshot();
  Require(linked.Linked && linked.Name == "P2" && linked.LastHost.empty(),
          "player 2 is linked as P2 at once and read no settings");
  Require(one.Snapshot().Linked && one.Snapshot().Name == "P1", "player 1 is linked as P1");
  Require(TickUntilConnected(one, *two, processOne, processTwo), "join 1: both games see each other");
  const auto players = one.Snapshot().Players;
  Require(players[0].Name == "P1" && players[1].Name == "P2", "the host's roster: P1 and P2");

  two->Unlink();
  Require(two->Snapshot().Linked, "player 2 stays linked (it has no Wi-Fi play to go back to)");
  two->Tick(processTwo);
  Require(two->Snapshot().State == Lan::SessionState::Client, "and keeps its session");

  // Player 2 leaves: its session is closed with it, player 1 unlinks.
  two.reset();
  one.Unlink();
  Require(!one.Snapshot().Linked && one.Snapshot().Name == "Wifi name", "player 1 is back on its Wi-Fi name");

  two = Join(one);
  Require(TickUntilConnected(one, *two, processOne, processTwo), "join 2: both games see each other again");
  two.reset();
  one.Unlink();

  Require(ReadFolder(config) == before, "no settings file written or changed");
  std::filesystem::remove_all(config, error);
}

// The names over the ghosts: projected in gameplay only, never over the
// pause pages (int.2: "P1" on player 2's map and gear pages), the save menu
// or outside gameplay.
void TestTagCamera() {
  constexpr std::uint32_t kPlay = 0x08000000U, kUi = 0x005043D4U, kSaveMenu = 0x0050A508U;
  NativeA32Memory memory;
  std::string error;
  Require(memory.MapRegion({"globals", 0x00504000U, 0x1000U, true, false, {}}, &error) &&
              memory.MapRegion({"save menu", 0x0050A000U, 0x1000U, true, false, {}}, &error) &&
              memory.MapRegion({"game mode", 0x00588000U, 0x1000U, true, false, {}}, &error) &&
              memory.MapRegion({"play", kPlay, 0x6000U, true, false, {}}, &error),
          "cannot map the guest");
  const auto write32 = [&](std::uint32_t address, std::uint32_t value) {
    Require(memory.Write32(address, value), "cannot write the guest");
  };
  write32(0x00588E3CU, 0U); // game mode: running
  write32(kUi + 0xCU, kPlay);
  write32(kPlay + 0x100U, 3U); // a gameplay state
  for (std::uint32_t index = 0; index < 16U; ++index)
    write32(kPlay + 0x5BB4U + 4U * index, std::bit_cast<std::uint32_t>(static_cast<float>(index + 1U)));
  const auto camera = ReadLanTagCamera(memory);
  Require(camera && (*camera)[0] == 1.0F && (*camera)[15] == 16.0F, "gameplay: the names follow its camera");

  // The pause up (as SariaUI reads it: its UI flags in a gameplay scene).
  write32(kUi + 0x14U, 1U);
  write32(kUi + 0x20U, 0U);
  write32(kUi + 0x24U, 1U);
  Require(!ReadLanTagCamera(memory), "the pause pages showed the other player's name");
  write32(kUi + 0x14U, 0U);
  Require(ReadLanTagCamera(memory).has_value(), "the pause closed: the names are back");

  // The save menu (its page 1..3), then outside gameplay (the file select).
  write32(kSaveMenu + 0x28U, 2U);
  Require(!ReadLanTagCamera(memory), "the save menu showed the other player's name");
  write32(kSaveMenu + 0x28U, 0U);
  Require(ReadLanTagCamera(memory).has_value(), "the save menu closed: the names are back");
  write32(kPlay + 0x100U, 5U);
  Require(!ReadLanTagCamera(memory), "outside gameplay: no names");
}

// A game in gameplay whose adult Link wears `tunic` (what CaptureLinkGhostPose
// reads), so its session sends his pose.
void MapGameplay(NativeA32Memory &memory, std::uint8_t tunic) {
  constexpr std::uint32_t kPlay = 0x08000000U, kPlayer = 0x08100000U;
  std::string error;
  Require(memory.MapRegion({"globals", 0x00504000U, 0x1000U, true, false, {}}, &error) &&
              memory.MapRegion({"save", 0x00587000U, 0x2000U, true, false, {}}, &error) &&
              memory.MapRegion({"play", kPlay, 0x10000U, true, false, {}}, &error) &&
              memory.MapRegion({"player", kPlayer, 0x3000U, true, false, {}}, &error),
          "a gameplay guest");
  Require(memory.Write32(kNativeGameStatePointer, kPlay) &&
              memory.Write8(kPlay + kNativeGameStateTypeOffset, kNativeGameStatePlay) &&
              memory.Write32(kPlay + kLinkGhostPlayPlayer, kPlayer) && memory.Write8(kPlayer + 0x1A4U, tunic) &&
              memory.Write8(kPlayer + 0x2C8U, 1U) && memory.Write32(kPlayer + 0x2CCU, kPlayer + 0x2D8U),
          "Link in gameplay");
}

// The colour of the other player's pose this game's ghost was last given.
std::optional<TunicColor> GhostColor(const LinkGhostRuntime &ghosts) {
  for (const LinkGhostRemote &remote : ghosts.RemotePoses())
    if (remote.Pose) return remote.Pose->Color;
  return std::nullopt;
}

// Split screen (the in-process link): each game's Link wears that player's
// tunic colours (TunicColorSettings of player 1 and player 2, as the window
// and player 2's thread give them to their ghost runtimes each frame), so
// each game's ghost of the other player shows the other player's colours;
// a change for one player reaches the other game's ghost of them only. With
// no files, player 1's ghost of player 2 wears player 2's defaults (the
// pose's Color), player 2's ghost of player 1 the game's.
void TestSplitScreenTunicColors() {
  std::error_code error;
  const auto config = std::filesystem::temp_directory_path() /
                      ("oot3d_lan_multiplayer_tests_tunic_" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  std::filesystem::create_directories(config, error);
  Require(!error, "a config folder");

  const oot3d::recomp::a32::Registry registry{};
  NoServices services;
  NativeA32Process processOne(registry, services, NativeA32GuestWindowClaim::Leave);
  NativeA32Process processTwo(registry, services, NativeA32GuestWindowClaim::Leave);
  MapGameplay(processOne.Memory(), 0U); // player 1 in the Kokiri tunic
  MapGameplay(processTwo.Memory(), 1U); // player 2 in the Goron tunic
  LinkGhostRuntime ghostsOne(processOne.Memory());
  LinkGhostRuntime ghostsTwo(processTwo.Memory());

  constexpr TunicColor kPurple = MakeTunicColor(0x953080U), kOrange = MakeTunicColor(0xE07940U),
                       kPink = MakeTunicColor(0xFF90B3U), kTeal = MakeTunicColor(0x30D0B0U);
  LoadTunicColorsConfig(config); // no tunic_colors, no tunic_colors_p2

  LanMultiplayer one(config);
  one.AttachGhosts(&ghostsOne);
  auto two = Join(one);
  two->AttachGhosts(&ghostsTwo);
  // Frames until each game's ghost of the other player is in `ofTwo` (player
  // 1's ghost of player 2) and `ofOne` (player 2's ghost of player 1).
  const auto tickUntil = [&](std::optional<TunicColor> ofTwo, std::optional<TunicColor> ofOne) {
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start < std::chrono::seconds(3)) {
      ghostsOne.SetLocalTunicColors(LoadTunicColorSettings(TunicPlayer::One));
      one.Tick(processOne);
      ghostsTwo.SetLocalTunicColors(LoadTunicColorSettings(TunicPlayer::Two));
      two->Tick(processTwo);
      if (GhostColor(ghostsOne) == ofTwo && GhostColor(ghostsTwo) == ofOne) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
  };
  Require(tickUntil(kOrange, kTunicDefault),
          "no files: player 1's ghost of player 2 in player 2's default Goron orange, player 2's ghost of player 1 "
          "in the game's");
  Require(processTwo.Memory().Write8(0x08100000U + 0x1A4U, 2U), "player 2 puts on the Zora tunic");
  Require(tickUntil(kPink, kTunicDefault), "player 2's default Zora pink on player 1's ghost of player 2");
  Require(processTwo.Memory().Write8(0x08100000U + 0x1A4U, 0U), "player 2 puts on the Kokiri tunic");
  Require(tickUntil(kPurple, kTunicDefault), "player 2's default Kokiri purple on player 1's ghost of player 2");
  // Player 2 picks the game's Kokiri green: the ghost of player 2 wears the game's.
  Require(StoreTunicColor(config, TunicPlayer::Two, 0U, kTunicDefault), "player 2's game's colour written");
  Require(tickUntil(kTunicDefault, kTunicDefault), "player 2's explicit game's colour on player 1's ghost of player 2");
  Require(processTwo.Memory().Write8(0x08100000U + 0x1A4U, 1U), "player 2 back in the Goron tunic");

  for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic) {
    TunicColorSettings(TunicPlayer::One)[tunic].store(tunic == 0U ? kPurple : kTunicDefault);
    TunicColorSettings(TunicPlayer::Two)[tunic].store(tunic == 1U ? kOrange : kTunicDefault);
  }
  Require(tickUntil(kOrange, kPurple),
          "player 1's ghost of player 2 in player 2's Goron colour, player 2's ghost of player 1 in player 1's "
          "Kokiri colour");
  // Player 2 changes the Goron tunic: only player 1's ghost of player 2.
  TunicColorSettings(TunicPlayer::Two)[1].store(kTeal);
  Require(tickUntil(kTeal, kPurple), "player 2's change reaches player 1's ghost of player 2 only");
  Require(LoadTunicColorSettings(TunicPlayer::One) == TunicColors{kPurple, kTunicDefault, kTunicDefault},
          "player 1's colours unchanged");

  // Player 1 back to the game's Kokiri colour: player 2's ghost of player 1
  // wears the game's (0), player 2's colour stays.
  TunicColorSettings(TunicPlayer::One)[0].store(kTunicDefault);
  Require(tickUntil(kTeal, kTunicDefault), "player 1's change reaches player 2's ghost of player 1 only");

  // Player 2 in the Kokiri tunic, which player 2 left the game's: not
  // player 1's Kokiri colour.
  TunicColorSettings(TunicPlayer::One)[0].store(kPurple);
  Require(processTwo.Memory().Write8(0x08100000U + 0x1A4U, 0U), "player 2 changes tunic");
  Require(tickUntil(kTunicDefault, kPurple), "player 2's Kokiri tunic in player 2's (game's) colour, not player 1's");

  two.reset();
  one.Unlink();
  for (TunicPlayer player : {TunicPlayer::One, TunicPlayer::Two})
    for (auto &color : TunicColorSettings(player)) color.store(kTunicDefault);
  std::filesystem::remove_all(config, error);
}

} // namespace

int main() {
  TestSplitScreenJoin();
  TestTagCamera();
  TestSplitScreenTunicColors();
  std::printf("oot3d_lan_multiplayer_tests: ok\n");
  return 0;
}
