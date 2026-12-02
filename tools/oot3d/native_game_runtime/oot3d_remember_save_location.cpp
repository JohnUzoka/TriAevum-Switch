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

const char *BasisName(LoadedSaveFileBasis basis) {
  switch (basis) {
  case LoadedSaveFileBasis::PickedSlot:
    return "the file picked";
  case LoadedSaveFileBasis::OnlyMatch:
    return "the only match";
  case LoadedSaveFileBasis::Closest:
    return "the closest match";
  case LoadedSaveFileBasis::SameLocation:
    return "matches saved at the same place";
  case LoadedSaveFileBasis::None:
    break;
  }
  return "?";
}

bool IdentityMatches(std::span<const std::uint8_t> saveContext,
                     const std::vector<std::uint8_t> &file) noexcept {
  return file.size() >= kSaveFileSize &&
         std::all_of(kSaveFileIdentity.begin(), kSaveFileIdentity.end(),
                     [&](const auto &range) {
                       return std::equal(saveContext.begin() + range.first,
                                         saveContext.begin() + range.second,
                                         file.begin() + range.first);
                     });
}

// Bytes of the file that differ from the save context, outside the ones a
// load changes.
std::uint32_t DifferingBytes(std::span<const std::uint8_t> saveContext,
                             const std::vector<std::uint8_t> &file) noexcept {
  std::uint32_t count = 0;
  std::uint32_t offset = 0;
  const auto compareUpTo = [&](std::uint32_t end) {
    for (; offset < end; ++offset)
      count += saveContext[offset] != file[offset] ? 1U : 0U;
  };
  for (const auto &skip : kSaveFileLoadChanges) {
    compareUpTo(skip.first);
    offset = skip.second;
  }
  compareUpTo(kSaveFileSize);
  return count;
}

} // namespace

LoadedSaveFile
FindLoadedSaveFile(std::span<const std::uint8_t> saveContext,
                   std::span<const std::vector<std::uint8_t>> files) noexcept {
  LoadedSaveFile found;
  if (saveContext.size() < kSaveFileSize)
    return found;
  const auto matches = [&](std::size_t index) {
    return index < files.size() && IdentityMatches(saveContext, files[index]);
  };
  int first = -1;
  for (std::size_t index = 0; index < files.size(); ++index) {
    if (!matches(index))
      continue;
    if (first < 0)
      first = static_cast<int>(index);
    ++found.Matches;
  }
  if (found.Matches == 0)
    return found;
  const auto pick = [&](int index, LoadedSaveFileBasis basis) {
    found.Index = index;
    found.Basis = basis;
    return found;
  };

  if (saveContext.size() >= kSaveContextSize) {
    const auto slot = Load<std::int32_t>(saveContext, kSaveContextFileNum);
    if (slot >= 0 && slot < 3) {
      const bool vanilla = matches(static_cast<std::size_t>(slot));
      const bool master = matches(static_cast<std::size_t>(slot) + 3U);
      if (vanilla && master)
        return pick(saveContext[kSaveFileMasterQuest] != 0 ? slot + 3 : slot,
                    LoadedSaveFileBasis::PickedSlot);
      if (vanilla || master)
        return pick(vanilla ? slot : slot + 3, LoadedSaveFileBasis::PickedSlot);
    }
  }
  if (found.Matches == 1)
    return pick(first, LoadedSaveFileBasis::OnlyMatch);

  int closest = -1;
  bool tied = false;
  std::uint32_t fewest = 0;
  for (std::size_t index = 0; index < files.size(); ++index) {
    if (!matches(index))
      continue;
    const auto count = DifferingBytes(saveContext, files[index]);
    if (closest < 0 || count < fewest) {
      closest = static_cast<int>(index);
      fewest = count;
      tied = false;
    } else if (count == fewest) {
      tied = true;
    }
  }
  if (!tied)
    return pick(closest, LoadedSaveFileBasis::Closest);

  const auto &reference = files[static_cast<std::size_t>(first)];
  for (std::size_t index = 0; index < files.size(); ++index)
    if (matches(index) &&
        (Load<std::int32_t>(files[index], kSaveFileEntrance) !=
             Load<std::int32_t>(reference, kSaveFileEntrance) ||
         Load<std::uint16_t>(files[index], kSaveFileScene) !=
             Load<std::uint16_t>(reference, kSaveFileScene)))
      return found;
  return pick(first, LoadedSaveFileBasis::SameLocation);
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

  std::vector<std::uint8_t> context(kSaveContextSize);
  if (!guest.Read(kSaveContext, context))
    return std::string("remember save location: cannot read the save context");
  std::vector<std::vector<std::uint8_t>> files;
  for (int index = 0; index < kSaveFiles; ++index) {
    char name[16];
    std::snprintf(name, sizeof(name), "save%02d.bin", index);
    files.push_back(ReadSaveFile(mSaveData / name));
  }
  const auto loaded = FindLoadedSaveFile(context, files);
  const auto fileNum = Load<std::int32_t>(context, kSaveContextFileNum);
  char line[320];
  if (loaded.Index < 0) {
    std::snprintf(line, sizeof(line),
                  "remember save location: the loaded file (fileNum %d) "
                  "matches no single save file (game mode %d -> %d); spawn "
                  "kept: ",
                  fileNum, previous, mode);
    return std::string(line) + DescribeSaveFileMismatch(context, files);
  }

  const int file = loaded.Index;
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
                "0x%02X (table 0x%02X), spawned at 0x%04X: %s (%s: fileNum "
                "%d, %d of %d files match)",
                file, static_cast<unsigned>(in.SavedEntrance),
                static_cast<unsigned>(in.SavedScene),
                static_cast<unsigned>(in.TableScene & 0xFF),
                static_cast<unsigned>(in.CurrentEntrance), ChoiceName(choice),
                BasisName(loaded.Basis), fileNum, loaded.Matches, kSaveFiles);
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
