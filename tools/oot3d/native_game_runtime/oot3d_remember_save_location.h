#pragma once
// L3+R3 > Game > Gameplay > "Remember save location" (config/
// remember_save_location, present = on; off by default, as in SoH).
//
// Ship of Harkinian's Remember Save Location over OOT3D. Loading a file, the
// game discards the entrance the save holds and spawns child Link in his
// house and adult Link in the Temple of Time, except in dungeons, boss rooms
// and Ganon's areas, which send Link to the dungeon's entrance. With this on,
// the first gameplay frame after the file menu warps Link to the saved
// entrance instead, unless the saved scene is one the game itself routes
// (SoH z_sram.c, Sram_OpenSave: the dungeon/boss cases stay; the default case
// keeps the saved entrance except for fairy fountains and grottos).
//
// The warp is the developer warp's scene-entrance request
// (oot3d_dev_warp.h): respawnFlag 0, code.bin's own transition helper, age
// and time of day unchanged. The loaded file is savedata/saveNN.bin with NN
// the slot picked in the file menu (SaveContext fileNum, +3 for a Master
// Quest file: save03..05.bin), checked against the save context's identity
// bytes; see FindLoadedSaveFile for the fallbacks. The saved entrance and
// scene are read from that file, since the game has already overwritten the
// entrance in memory. The decision and the file matching are plain code,
// tested on the host (oot3d_remember_save_location_tests).
#include "oot3d_dev_warp.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <vector>

namespace Oot3dNativeGame {

inline std::atomic<bool> &RememberSaveLocationEnabled() noexcept {
  static std::atomic<bool> enabled{false};
  return enabled;
}

inline constexpr const char *kRememberSaveLocationConfigName =
    "remember_save_location";

inline bool
ReadRememberSaveLocationEnabled(const std::filesystem::path &config) {
  std::error_code error;
  return std::filesystem::exists(config / kRememberSaveLocationConfigName,
                                 error);
}

inline bool SaveRememberSaveLocationEnabled(const std::filesystem::path &config,
                                            bool enabled) {
  std::error_code error;
  if (!enabled) {
    std::filesystem::remove(config / kRememberSaveLocationConfigName, error);
    return !error;
  }
  std::filesystem::create_directories(config, error);
  std::ofstream file(config / kRememberSaveLocationConfigName, std::ios::trunc);
  return static_cast<bool>(file);
}

// Save file layout (EUR, the save context from 0x00587958 up to the
// checksum; OoT3D Randomizer z3D.h).
inline constexpr std::uint32_t kSaveFileSize = 0x14DCU;
inline constexpr std::uint32_t kSaveFileEntrance = 0x00U; // s32
inline constexpr std::uint32_t kSaveFileScene = 0x7EU;    // u16 savedSceneNum
inline constexpr std::uint32_t kSaveFileMasterQuest = 0x0EU; // u8
// In memory only: the slot picked in the file menu, 0..2 in either mode
// ("file_no"; the OoT3D Randomizer's ext save data number is it + 3 for a
// Master Quest file, the digit of the saveNN.bin the game writes).
inline constexpr std::uint32_t kSaveContextFileNum = 0x14DCU; // s32
inline constexpr std::uint32_t kSaveContextSize = 0x14E0U;    // read up to it
inline constexpr std::uint32_t kSaveFileGameMode =
    0x14E4U; // s32, in memory only
// Fields that identify a file and do not change between loading it and the
// first gameplay frame: name and its length, "ZELDAZ"; equipment,
// upgrades, quest items, dungeon items and keys, skulltula tokens. Left
// out: the bytes between the name length and "ZELDAZ" (Z-targeting and an
// unknown s16), and the save count at 0x36, which the console showed going
// from 0 in the file to 1 in memory on load.
inline constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 3>
    kSaveFileIdentity{{
        {0x1CU, 0x2DU},
        {0x30U, 0x36U},
        {0xB6U, 0xEAU},
    }};

// Bytes that differ between a file and the save context it loads into by the
// first gameplay frame, or can: the spawn entrance, time of day, the options
// bytes after the name and the motion setting, the save count, health
// (refilled), the Navi timer, the scene (the spawn's) and the checksum. Left
// out when comparing whole files to tell copies of one playthrough apart.
inline constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 9>
    kSaveFileLoadChanges{{
        {0x00U, 0x04U},
        {0x0CU, 0x0EU},
        {0x0FU, 0x10U},
        {0x2DU, 0x30U},
        {0x36U, 0x38U},
        {0x44U, 0x46U},
        {0x4CU, 0x4EU},
        {0x7EU, 0x80U},
        {0x14D8U, 0x14DCU},
    }};

// SoH scene numbers (OOT3D keeps the N64 numbering).
inline constexpr std::int32_t kSceneLinksHouse = 0x34;
inline constexpr std::int32_t kSceneFairysFountain = 0x3C;
inline constexpr std::int32_t kSceneGrottos = 0x3E;
inline constexpr std::int32_t kSceneGanonBoss = 0x4F;

// Scenes Sram_OpenSave routes itself (dungeons, their boss rooms, Ganon's
// areas) or that SoH excludes (fairy fountains, grottos); Link's house is
// where the game spawns anyway.
constexpr bool RememberSaveLocationVanillaScene(std::int32_t scene) noexcept {
  return (scene >= 0x00 && scene <= 0x1A) || scene == kSceneGanonBoss ||
         scene == kSceneFairysFountain || scene == kSceneGrottos ||
         scene == kSceneLinksHouse;
}

struct RememberSaveLocationInputs {
  std::int32_t SavedEntrance = -1;
  std::int32_t SavedScene = -1;
  // The scene of SavedEntrance in code.bin's entrance table, -1 when unknown.
  std::int32_t TableScene = -1;
  // The entrance the game chose for this load.
  std::int32_t CurrentEntrance = -1;
};

enum class RememberSaveLocationChoice : std::uint8_t {
  Warp,
  VanillaScene,
  AlreadyThere,
  Mismatch
};

constexpr RememberSaveLocationChoice
DecideRememberSaveLocation(const RememberSaveLocationInputs &in) noexcept {
  if (RememberSaveLocationVanillaScene(in.SavedScene))
    return RememberSaveLocationChoice::VanillaScene;
  if (in.SavedEntrance < 0 || in.TableScene < 0 ||
      in.TableScene != in.SavedScene)
    return RememberSaveLocationChoice::Mismatch;
  if (in.SavedEntrance == in.CurrentEntrance)
    return RememberSaveLocationChoice::AlreadyThere;
  return RememberSaveLocationChoice::Warp;
}

// How the loaded file was told apart (for the log).
enum class LoadedSaveFileBasis : std::uint8_t {
  None,
  PickedSlot,   // the file menu's slot, its identity bytes matching
  OnlyMatch,    // the one file whose identity bytes match
  Closest,      // among identity matches, the fewest differing bytes
  SameLocation, // identity matches that all hold the same entrance and scene
};

struct LoadedSaveFile {
  int Index = -1; // saveNN.bin, -1 when not found
  LoadedSaveFileBasis Basis = LoadedSaveFileBasis::None;
  int Matches = 0; // files whose identity bytes match
};

// The loaded file among save00..05.bin (`files[N]` is saveN.bin, empty when
// missing). Only files whose identity bytes equal the save context's count.
// In order: the slot picked in the file menu (fileNum, or fileNum + 3 for a
// Master Quest file, telling them apart by the Master Quest byte); the only
// match; the match whose bytes outside kSaveFileLoadChanges differ least
// from the context, if one alone is closest (copies of one playthrough);
// the first match, if every match was saved at the same entrance and scene.
// `saveContext` holds kSaveContextSize bytes; a shorter one (no fileNum)
// skips the slot.
LoadedSaveFile
FindLoadedSaveFile(std::span<const std::uint8_t> saveContext,
                   std::span<const std::vector<std::uint8_t>> files) noexcept;

// For the log when nothing matches: each file's first differing identity
// byte ("save00.bin 0x2D mem 01 file 00"), or that it is missing.
std::string
DescribeSaveFileMismatch(std::span<const std::uint8_t> saveContext,
                         std::span<const std::vector<std::uint8_t>> files);

class RememberSaveLocationRuntime {
public:
  explicit RememberSaveLocationRuntime(std::filesystem::path saveData);
  // Once per guest frame, after `warp.Advance`. Returns a game log line when
  // a file load was handled.
  std::optional<std::string> Advance(DevWarpGuest &guest, DevWarpRuntime &warp);

private:
  std::filesystem::path mSaveData;
  // The last game mode read: the file menu is 2, normal gameplay 0.
  std::int32_t mGameMode = -1;
  bool mFileMenuSeen = false;
};

// The window's per-frame entry point. Reads nothing from the guest while the
// setting is off. The first enabled frame creates the warp runtime (empty
// path: no warp points read or written, no developer log) and the load
// runtime, which watch the file menu from then on, so turning the option on
// mid-game still catches the next file load. Turning it off destroys both,
// dropping a warp requested for a load in progress.
class RememberSaveLocationService {
public:
  explicit RememberSaveLocationService(std::filesystem::path saveData)
      : mSaveData(std::move(saveData)) {}
  std::optional<std::string> Advance(DevWarpGuest &guest,
                                     std::uint32_t playState,
                                     std::uint64_t guestFrame);
  [[nodiscard]] bool Active() const noexcept { return mWarp != nullptr; }

private:
  std::filesystem::path mSaveData;
  std::unique_ptr<DevWarpRuntime> mWarp;
  std::optional<RememberSaveLocationRuntime> mLoad;
};

} // namespace Oot3dNativeGame
