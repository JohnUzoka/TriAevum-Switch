// Remember save location (oot3d_remember_save_location.h) against a fake
// guest: SoH's scene rules, recognizing the loaded file among save00..05
// (03..05 are Master Quest's), the trigger on the first gameplay frame after
// the file menu, the scene-entrance warp it requests through the developer
// warp runtime, and the window's gate (no guest reads while off).
#include "oot3d_remember_save_location.h"

#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
using namespace Oot3dNativeGame;

int gChecks = 0;
void Require(bool condition, const std::string &what) {
  ++gChecks;
  if (!condition)
    throw std::runtime_error(what);
}

constexpr uint32_t kSave = 0x00587958U;
constexpr uint32_t kPlay = 0x08100000U;
constexpr uint32_t kTable = 0x00543BB8U;
constexpr uint32_t kGameMode = kSave + 0x14E4U;

class FakeGuest final : public DevWarpGuest {
public:
  bool Read(uint32_t address, std::span<uint8_t> bytes) override {
    ++Reads;
    for (size_t index = 0; index < bytes.size(); ++index) {
      const auto found = Memory.find(address + static_cast<uint32_t>(index));
      bytes[index] = found == Memory.end() ? 0U : found->second;
    }
    return true;
  }
  bool Write(uint32_t address, std::span<const uint8_t> bytes) override {
    for (size_t index = 0; index < bytes.size(); ++index)
      Memory[address + static_cast<uint32_t>(index)] = bytes[index];
    return true;
  }
  bool RequestTransition(uint32_t playState, uint16_t entrance, bool *accepted,
                         std::string *) override {
    Requests.push_back(entrance);
    *accepted = true;
    Put<int16_t>(playState + 0x5C32U, static_cast<int16_t>(entrance));
    return true;
  }
  template <class T> void Put(uint32_t address, T value) {
    std::array<uint8_t, sizeof(T)> bytes{};
    std::memcpy(bytes.data(), &value, sizeof(T));
    Write(address, bytes);
  }
  void PutBytes(uint32_t address, const std::vector<uint8_t> &bytes) {
    Write(address, std::span<const uint8_t>(bytes.data(), bytes.size()));
  }
  std::unordered_map<uint32_t, uint8_t> Memory;
  std::vector<uint16_t> Requests;
  int Reads = 0;
};

template <class T>
void PutFile(std::vector<uint8_t> &file, uint32_t offset, T value) {
  std::memcpy(file.data() + offset, &value, sizeof(T));
}

// A save file with a name and progress that identify it, saved at `entrance`
// in `scene`.
std::vector<uint8_t> SaveFile(const char *name, uint16_t saveCount,
                              int32_t entrance, uint16_t scene) {
  std::vector<uint8_t> file(kSaveFileSize, 0U);
  PutFile<int32_t>(file, 0x00U, entrance);
  for (int index = 0; name[index] != '\0'; ++index)
    PutFile<int16_t>(file, 0x1CU + index * 2U, name[index]);
  std::memcpy(file.data() + 0x30U, "ZELDAZ", 6U);
  PutFile<uint16_t>(file, 0x36U, saveCount);
  PutFile<uint16_t>(file, kSaveFileScene, scene);
  PutFile<uint32_t>(file, 0xBCU, 0x00849000U); // quest items
  return file;
}

void Decisions() {
  // SoH's converted save: Death Mountain Trail from Kakariko (0x13D, scene
  // 0x60).
  Require(DecideRememberSaveLocation({0x13D, 0x60, 0x60, 0xBB}) ==
              RememberSaveLocationChoice::Warp,
          "an overworld save warps");
  Require(DecideRememberSaveLocation({0x13D, 0x60, 0x60, 0x13D}) ==
              RememberSaveLocationChoice::AlreadyThere,
          "no warp when the game already spawned there");
  for (int scene : {0x00, 0x0D, 0x11, 0x1A, 0x4F, 0x3C, 0x3E, 0x34})
    Require(DecideRememberSaveLocation({0x10, scene, scene, 0xBB}) ==
                RememberSaveLocationChoice::VanillaScene,
            "dungeons, boss rooms, Ganon, fairy fountains, grottos and Link's "
            "house keep the vanilla spawn");
  Require(DecideRememberSaveLocation({0x13D, 0x60, 0x51, 0xBB}) ==
              RememberSaveLocationChoice::Mismatch,
          "an entrance that leads elsewhere is not used");
  Require(DecideRememberSaveLocation({0x13D, 0x60, -1, 0xBB}) ==
              RememberSaveLocationChoice::Mismatch,
          "an unknown entrance is not used");
  Require(DecideRememberSaveLocation({-1, 0x60, 0x60, 0xBB}) ==
              RememberSaveLocationChoice::Mismatch,
          "a negative entrance is not used");
  Require(DecideRememberSaveLocation({0x3B, 0x3B, 0x3B, 0xBB}) ==
              RememberSaveLocationChoice::Warp,
          "a great fairy's fountain is not excluded (only SoH's "
          "SCENE_FAIRYS_FOUNTAIN)");
}

void Matching() {
  std::vector<std::vector<uint8_t>> files{
      SaveFile("Link", 3, 0xBB, 0x34), SaveFile("Tommy", 7, 0x13D, 0x60), {}};
  auto context = files[1];
  PutFile<int32_t>(context, 0x00U, 0xBB); // the game's spawn, not the save's
  PutFile<int16_t>(context, 0x44U, 48);   // health refilled
  Require(MatchLoadedSaveFile(context, files) == 1,
          "the loaded file is recognized");
  context[0x2DU] = 1U; // Z-targeting, applied from the options on load
  PutFile<int16_t>(context, 0x2EU, 0x55);
  Require(MatchLoadedSaveFile(context, files) == 1,
          "the options bytes after the name are ignored");
  PutFile<uint16_t>(context, 0x36U,
                    8); // the console bumps a 0 save count on load
  Require(MatchLoadedSaveFile(context, files) == 1,
          "the save count is ignored");
  PutFile<uint32_t>(context, 0xBCU, 0x00849001U);
  Require(MatchLoadedSaveFile(context, files) == -1,
          "different quest items match nothing");
  const auto described = DescribeSaveFileMismatch(context, files);
  Require(described.find("save01.bin 0xBC mem 01 file 00") !=
                  std::string::npos &&
              described.find("save02.bin missing") != std::string::npos,
          "the mismatch is described per file: " + described);
  std::vector<std::vector<uint8_t>> copies{files[1], files[1], {}};
  Require(MatchLoadedSaveFile(files[1], copies) == -1,
          "two identical files are ambiguous");
  Require(MatchLoadedSaveFile(std::vector<uint8_t>(16U), files) == -1,
          "a short context matches nothing");
}

void Setting() {
  const auto dir = std::filesystem::temp_directory_path() /
                   "oot3d_remember_save_location_tests_config";
  std::error_code error;
  std::filesystem::remove_all(dir, error);
  Require(!ReadRememberSaveLocationEnabled(dir), "off by default");
  Require(SaveRememberSaveLocationEnabled(dir, true) &&
              ReadRememberSaveLocationEnabled(dir),
          "on writes the file");
  Require(std::filesystem::exists(dir / "remember_save_location"), "file name");
  Require(SaveRememberSaveLocationEnabled(dir, false) &&
              !ReadRememberSaveLocationEnabled(dir),
          "off removes it");
  std::filesystem::remove_all(dir, error);
}

// The game after a file load: normal play in Link's house (entrance 0xBB,
// scene 0x34) with the loaded file's identity in the save context.
FakeGuest LoadedGame(const std::vector<uint8_t> &file) {
  FakeGuest guest;
  guest.Put<uint8_t>(kTable + 0x13DU * 4U, 0x60U);
  guest.Put<uint8_t>(kTable + 0xBBU * 4U, 0x34U);
  guest.PutBytes(kSave, file);
  guest.Put<int32_t>(kSave, 0xBB);
  guest.Put<int32_t>(kSave + 4U, 1);
  guest.Put<int32_t>(kSave + 0x08U, 0);
  guest.Put<int16_t>(kPlay + 0x104U, 0x34);
  guest.Put<int16_t>(kPlay + 0x5C32U, -1);
  return guest;
}

void Runtime() {
  const auto dir = std::filesystem::temp_directory_path() /
                   "oot3d_remember_save_location_tests_savedata";
  std::error_code error;
  std::filesystem::remove_all(dir, error);
  std::filesystem::create_directories(dir);
  const auto tommy = SaveFile("Tommy", 7, 0x13D, 0x60);
  {
    std::ofstream out(dir / "save00.bin", std::ios::binary);
    out.write(reinterpret_cast<const char *>(tommy.data()),
              static_cast<std::streamsize>(tommy.size()));
  }

  RememberSaveLocationEnabled().store(true);
  auto guest = LoadedGame(tommy);
  DevWarpRuntime warp({});
  RememberSaveLocationRuntime remember(dir);
  uint64_t frame = 0;
  const auto step = [&] {
    warp.Advance(guest, kPlay, frame++);
    return remember.Advance(guest, warp);
  };

  // Gameplay without a file menu first (a session started in play): nothing.
  guest.Put<int32_t>(kGameMode, 0);
  Require(!step().has_value(), "no file menu, no warp");
  // The file menu, then gameplay.
  guest.Put<int32_t>(kGameMode, 2);
  Require(!step().has_value(), "nothing while the file menu is up");
  guest.Put<int32_t>(kGameMode, 0);
  const auto line = step();
  Require(line.has_value() &&
              line->find("save00.bin entrance 0x013D") != std::string::npos &&
              line->find(": warp") != std::string::npos,
          "the load is logged with the saved entrance: " +
              line.value_or("none"));
  step();
  Require(guest.Requests.size() == 1U && guest.Requests[0] == 0x13DU,
          "the saved entrance is requested");
  int32_t respawn = -1;
  std::array<uint8_t, 4> bytes{};
  guest.Read(kSave + 0x14ECU, bytes);
  std::memcpy(&respawn, bytes.data(), 4U);
  Require(respawn == 0, "the entrance's own spawn (respawnFlag 0)");
  for (int index = 0; index < 5; ++index)
    Require(!step().has_value(), "once per load");

  // Off: a later load is left alone.
  RememberSaveLocationEnabled().store(false);
  guest.Put<int32_t>(kGameMode, 2);
  step();
  guest.Put<int32_t>(kGameMode, 0);
  Require(!step().has_value(), "off does nothing");
  Require(guest.Requests.size() == 1U, "no request when off");

  // A file saved in a dungeon keeps the game's own spawn.
  RememberSaveLocationEnabled().store(true);
  auto dungeon = SaveFile("Dark", 2, 0x0000, 0x00);
  {
    std::ofstream out(dir / "save01.bin", std::ios::binary);
    out.write(reinterpret_cast<const char *>(dungeon.data()),
              static_cast<std::streamsize>(dungeon.size()));
  }
  auto dungeonGuest = LoadedGame(dungeon);
  DevWarpRuntime dungeonWarp({});
  RememberSaveLocationRuntime dungeonRemember(dir);
  dungeonGuest.Put<int32_t>(kGameMode, 2);
  dungeonWarp.Advance(dungeonGuest, kPlay, 0);
  dungeonRemember.Advance(dungeonGuest, dungeonWarp);
  dungeonGuest.Put<int32_t>(kGameMode, 0);
  dungeonWarp.Advance(dungeonGuest, kPlay, 1);
  const auto dungeonLine = dungeonRemember.Advance(dungeonGuest, dungeonWarp);
  Require(dungeonLine.has_value() &&
              dungeonLine->find("vanilla scene") != std::string::npos,
          "a dungeon save is logged as vanilla: " +
              dungeonLine.value_or("none"));
  dungeonWarp.Advance(dungeonGuest, kPlay, 2);
  Require(dungeonGuest.Requests.empty(), "no warp for a dungeon save");
  RememberSaveLocationEnabled().store(false);
  std::filesystem::remove_all(dir, error);
}

// The window's entry point: nothing read while off, on mid-game catches the
// next load, off mid-load drops the warp. The file is a Master Quest slot.
void Gating() {
  const auto dir = std::filesystem::temp_directory_path() /
                   "oot3d_remember_save_location_tests_gating";
  std::error_code error;
  std::filesystem::remove_all(dir, error);
  std::filesystem::create_directories(dir);
  const auto tommy = SaveFile("Tommy", 7, 0x13D, 0x60);
  {
    std::ofstream out(dir / "save04.bin", std::ios::binary);
    out.write(reinterpret_cast<const char *>(tommy.data()),
              static_cast<std::streamsize>(tommy.size()));
  }

  RememberSaveLocationEnabled().store(false);
  auto guest = LoadedGame(tommy);
  RememberSaveLocationService service(dir);
  uint64_t frame = 0;
  const auto step = [&] { return service.Advance(guest, kPlay, frame++); };
  guest.Put<int32_t>(kGameMode, 2);
  step();
  guest.Put<int32_t>(kGameMode, 0);
  for (int index = 0; index < 3; ++index)
    Require(!step().has_value(), "off: no load handled");
  Require(guest.Reads == 0 && !service.Active() && guest.Requests.empty(),
          "off: the guest is not read and no runtime exists");

  // On mid-game: the next trip through the file menu is caught.
  RememberSaveLocationEnabled().store(true);
  Require(!step().has_value() && service.Active(),
          "on in gameplay: nothing until a file menu");
  guest.Put<int32_t>(kGameMode, 2);
  step();
  guest.Put<int32_t>(kGameMode, 0);
  const auto line = step();
  Require(line.has_value() &&
              line->find("save04.bin entrance 0x013D") != std::string::npos &&
              line->find(": warp") != std::string::npos,
          "on mid-game, a Master Quest slot's load warps: " +
              line.value_or("none"));
  step();
  Require(guest.Requests.size() == 1U && guest.Requests[0] == 0x13DU,
          "the saved entrance is requested after turning on mid-game");

  // Off between the load and the request: no warp left pending.
  auto second = LoadedGame(tommy);
  RememberSaveLocationService pending(dir);
  pending.Advance(second, kPlay, 0);
  second.Put<int32_t>(kGameMode, 2);
  pending.Advance(second, kPlay, 1);
  second.Put<int32_t>(kGameMode, 0);
  Require(pending.Advance(second, kPlay, 2).has_value(),
          "the load is handled");
  RememberSaveLocationEnabled().store(false);
  const int reads = second.Reads;
  pending.Advance(second, kPlay, 3);
  Require(!pending.Active() && second.Reads == reads,
          "off drops the runtimes without reading");
  RememberSaveLocationEnabled().store(true);
  for (uint64_t index = 4; index < 8; ++index)
    pending.Advance(second, kPlay, index);
  Require(second.Requests.empty(), "off mid-load leaves no warp pending");
  RememberSaveLocationEnabled().store(false);
  std::filesystem::remove_all(dir, error);
}

} // namespace

int main() {
  try {
    Decisions();
    Matching();
    Setting();
    Runtime();
    Gating();
  } catch (const std::exception &error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
  }
  std::cout << "remember save location: PASS (" << gChecks << " checks)\n";
  return 0;
}
