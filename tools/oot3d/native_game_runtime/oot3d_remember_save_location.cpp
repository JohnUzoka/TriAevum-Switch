#include "oot3d_remember_save_location.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace Oot3dNativeGame {
namespace {

constexpr std::uint32_t kSaveContext = 0x00587958U;
constexpr std::uint32_t kEntranceTable =
    0x00543BB8U; // rows of scene (u8), spawn (u8), flags (u16)
constexpr std::uint32_t kEntranceCount = 1586U;
constexpr std::int32_t kGameModeNormal = 0;
constexpr std::int32_t kGameModeFileMenu = 2;
// save00..02.bin are the three files, save03..05.bin Master Quest's three.
constexpr int kSaveFiles = 6;

template <typename T>
T Load(std::span<const std::uint8_t> bytes, std::uint32_t offset) {
  T value{};
  std::memcpy(&value, bytes.data() + offset, sizeof(T));
  return value;
}

std::vector<std::uint8_t> ReadSaveFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file)
    return {};
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                  std::istreambuf_iterator<char>());
  if (bytes.size() < kSaveFileSize)
    return {};
  return bytes;
}

const char *ChoiceName(RememberSaveLocationChoice choice) {
  switch (choice) {
  case RememberSaveLocationChoice::Warp:
    return "warp";
  case RememberSaveLocationChoice::VanillaScene:
    return "vanilla scene";
  case RememberSaveLocationChoice::AlreadyThere:
    return "already there";
  case RememberSaveLocationChoice::Mismatch:
    return "entrance does not lead to the saved scene";
  }
  return "?";
}

} // namespace

int MatchLoadedSaveFile(
    std::span<const std::uint8_t> saveContext,
    std::span<const std::vector<std::uint8_t>> files) noexcept {
  if (saveContext.size() < kSaveFileSize)
    return -1;
  int match = -1;
  for (size_t index = 0; index < files.size(); ++index) {
    const auto &file = files[index];
    if (file.size() < kSaveFileSize)
      continue;
    const bool same =
        std::all_of(kSaveFileIdentity.begin(), kSaveFileIdentity.end(),
                    [&](const auto &range) {
                      return std::equal(saveContext.begin() + range.first,
                                        saveContext.begin() + range.second,
                                        file.begin() + range.first);
                    });
    if (!same)
      continue;
    if (match >= 0)
      return -1;
    match = static_cast<int>(index);
  }
  return match;
}

std::string
DescribeSaveFileMismatch(std::span<const std::uint8_t> saveContext,
                         std::span<const std::vector<std::uint8_t>> files) {
  std::string text;
  for (size_t index = 0; index < files.size(); ++index) {
    char part[64];
    const auto &file = files[index];
    if (file.size() < kSaveFileSize || saveContext.size() < kSaveFileSize) {
      std::snprintf(part, sizeof(part), "%ssave%02zu.bin missing",
                    text.empty() ? "" : ", ", index);
      text += part;
      continue;
    }
    std::uint32_t differs = 0;
    for (const auto &range : kSaveFileIdentity) {
      for (std::uint32_t offset = range.first;
           offset < range.second && differs == 0; ++offset)
        if (saveContext[offset] != file[offset])
          differs = offset;
      if (differs != 0)
        break;
    }
    if (differs == 0)
      std::snprintf(part, sizeof(part), "%ssave%02zu.bin matches",
                    text.empty() ? "" : ", ", index);
    else
      std::snprintf(
          part, sizeof(part), "%ssave%02zu.bin 0x%X mem %02X file %02X",
          text.empty() ? "" : ", ", index, static_cast<unsigned>(differs),
          saveContext[differs], file[differs]);
    text += part;
  }
  return text;
}

RememberSaveLocationRuntime::RememberSaveLocationRuntime(
    std::filesystem::path saveData)
    : mSaveData(std::move(saveData)) {}

std::optional<std::string>
RememberSaveLocationRuntime::Advance(DevWarpGuest &guest,
                                     DevWarpRuntime &warp) {
  std::array<std::uint8_t, 4> modeBytes{};
  if (!guest.Read(kSaveContext + kSaveFileGameMode, modeBytes))
    return std::nullopt;
  const auto mode = Load<std::int32_t>(modeBytes, 0);
  const auto previous = mGameMode;
  mGameMode = mode;
  if (mode == kGameModeFileMenu)
    mFileMenuSeen = true;
  // The first gameplay frame after the file menu: the file has just been
  // loaded and the game has picked its spawn.
  if (!mFileMenuSeen || mode != kGameModeNormal ||
      !warp.Status().Observation.Gameplay)
    return std::nullopt;
  mFileMenuSeen = false;
  if (!RememberSaveLocationEnabled().load(std::memory_order_relaxed))
    return std::nullopt;

  std::vector<std::uint8_t> context(kSaveFileSize);
  if (!guest.Read(kSaveContext, context))
    return std::string("remember save location: cannot read the save context");
  std::vector<std::vector<std::uint8_t>> files;
  for (int index = 0; index < kSaveFiles; ++index) {
    char name[16];
    std::snprintf(name, sizeof(name), "save%02d.bin", index);
    files.push_back(ReadSaveFile(mSaveData / name));
  }
  const int file = MatchLoadedSaveFile(context, files);
  char line[256];
  if (file < 0) {
    std::snprintf(
        line, sizeof(line),
        "remember save location: the loaded file matches no single save file "
        "(game mode %d -> %d); spawn kept: ",
        previous, mode);
    return std::string(line) + DescribeSaveFileMismatch(context, files);
  }

  RememberSaveLocationInputs in;
  in.SavedEntrance = Load<std::int32_t>(files[file], kSaveFileEntrance);
  in.SavedScene = Load<std::uint16_t>(files[file], kSaveFileScene);
  in.CurrentEntrance = Load<std::int32_t>(context, kSaveFileEntrance);
  if (in.SavedEntrance >= 0 &&
      static_cast<std::uint32_t>(in.SavedEntrance) < kEntranceCount) {
    std::array<std::uint8_t, 1> scene{};
    if (guest.Read(kEntranceTable +
                       static_cast<std::uint32_t>(in.SavedEntrance) * 4U,
                   scene))
      in.TableScene = scene[0];
  }
  const auto choice = DecideRememberSaveLocation(in);
  std::snprintf(line, sizeof(line),
                "remember save location: save%02d.bin entrance 0x%04X scene "
                "0x%02X (table 0x%02X), "
                "spawned at 0x%04X: %s",
                file, static_cast<unsigned>(in.SavedEntrance),
                static_cast<unsigned>(in.SavedScene),
                static_cast<unsigned>(in.TableScene & 0xFF),
                static_cast<unsigned>(in.CurrentEntrance), ChoiceName(choice));
  if (choice == RememberSaveLocationChoice::Warp) {
    DevWarpPoint point;
    point.EntranceId = in.SavedEntrance;
    point.UseSceneEntrance = true;
    warp.WarpToPlace("saved location", point);
  }
  return std::string(line);
}

std::optional<std::string>
RememberSaveLocationService::Advance(DevWarpGuest &guest,
                                     std::uint32_t playState,
                                     std::uint64_t guestFrame) {
  if (!RememberSaveLocationEnabled().load(std::memory_order_relaxed)) {
    mLoad.reset();
    mWarp.reset();
    return std::nullopt;
  }
  if (!mWarp) {
    mWarp = std::make_unique<DevWarpRuntime>(std::filesystem::path{});
    mLoad.emplace(mSaveData);
  }
  mWarp->Advance(guest, playState, guestFrame);
  return mLoad->Advance(guest, *mWarp);
}

} // namespace Oot3dNativeGame
