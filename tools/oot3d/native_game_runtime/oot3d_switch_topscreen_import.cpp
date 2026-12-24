#include "oot3d_switch_topscreen_import.h"

#if defined(__SWITCH__)

#include "oot3d_rom_import.h"
#include "oot3d_switch_console_screen.h"
#include "oot3d_switch_network.h"
#include "oot3d_roll_dash.h"
#include "oot3d_topscreen_import.h"
#include "fast/oot3d/ui_i18n.h"

#include <switch.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace Oot3dNativeGame {
using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;

namespace {

namespace fs = std::filesystem;
namespace ts = TopScreenImport;
namespace ri = RomImport;

constexpr const char* kRoot = "sdmc:/switch/oot3dre";
// Room left on the SD card beyond the download and the outputs.
constexpr std::uint64_t kSpareBytes = 16U << 20U;
constexpr std::size_t kWriteBuffer = 1U << 20U;

fs::path Root() { return kRoot; }
fs::path Config() { return Root() / "config"; }

void Log(const std::string& line) {
    std::error_code error;
    fs::create_directories(Root() / "logs", error);
    std::ofstream file(Root() / "logs" / "topscreen_import.txt", std::ios::app);
    const std::time_t now = std::time(nullptr);
    char stamp[32] = "";
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    file << stamp << ' ' << line << '\n';
}

std::string ReadText(const fs::path& path) {
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

bool SaveOfferSetting(ts::OfferSetting setting) {
    std::error_code error;
    fs::create_directories(Config(), error);
    std::ofstream file(Config() / ts::kOfferSettingName, std::ios::trunc);
    file << ts::OfferSettingText(setting) << '\n';
    return static_cast<bool>(file);
}

std::string Megabytes(std::uint64_t bytes) {
    return TrFormat("%.1f MB", static_cast<double>(bytes) / 1e6);
}

std::string Bar(std::uint64_t done, std::uint64_t total) {
    const int width = 50;
    const int filled = total ? static_cast<int>(std::min(done, total) * width / total) : 0;
    std::string bar = "[";
    bar.append(static_cast<std::size_t>(filled), '#');
    bar.append(static_cast<std::size_t>(width - filled), '.');
    return bar + "] " + std::to_string(total ? std::min(done, total) * 100 / total : 0) + "%";
}

std::string Attribution(const ts::Archive& archive) {
    return TrFormat("The HUD and menu art of this port comes from the mod\n  %s %s by %s\n  %s\n"
                    "Its license (%s) lets you download and install\n"
                    "it, but not share it, so it is not included with this game.\n\n",
                    ts::kModName, archive.Version, ts::kModAuthor, ts::kModPage, ts::kModLicense);
}

// `packExists` / `hdArtExists`: what is already installed; with both, the
// offer is for Link's Roll dash animations (Roll dash on, an install from
// before 0.2.1).
std::string Offer(bool packExists, bool hdArtExists) {
    const ts::Archive& archive = ts::DownloadArchive();
    const std::string size = std::to_string((archive.Bytes + 500'000) / 1'000'000) + " MB";
    const std::string what =
        packExists && hdArtExists
            ? TrFormat(
                  "Roll dash (L3+R3 > Game > Gameplay) is on: Link dashes with the mod's\n"
                  "dash animations, which your HUD textures were built without. The\n"
                  "console can download the mod from GameBanana (%s) and build them\n"
                  "again with the animations. Nothing else from the mod is installed, and\n"
                  "the download is deleted afterwards. Without them, Link dashes with his\n"
                  "normal run animation.\n\n",
                  size.c_str())
        : packExists
            ? TrFormat(
                  "Your HUD textures were built by an earlier version. This one also\n"
                  "builds the mod's HD HUD art (sharp buttons, D-pad, labels, hearts\n"
                  "and cursor at 720p), which needs the mod again: the console can download it\n"
                  "from GameBanana (%s) and rebuild the textures from your own\n"
                  "game data. Nothing else from the mod is installed, and the download\n"
                  "is deleted afterwards. Without it, the HUD keeps its current art.\n\n",
                  size.c_str())
            : TrFormat("The console can download it from GameBanana (%s) and build the\n"
                       "textures, the HD HUD art and the HD text font from your own game data.\n"
                       "Nothing else from the mod is installed, and the download is deleted\n"
                       "afterwards. Without them, parts of the HUD may be missing.\n\n",
                       size.c_str());
    return Attribution(archive) + what +
           TrFormat("  A  Download (%s) and start the game\n", size.c_str()) +
           Tr("  B  Not now (ask again at the next start)") + "\n" +
           Tr("  X  Never ask again (L3+R3 > Updates can turn this back on)") + "\n";
}

struct Download {
    std::atomic<bool> Cancel{false};
    std::atomic<bool> Finished{false};
    std::atomic<std::uint64_t> Done{0};
    // Set by the worker before Finished.
    bool Ok = false;
    bool Cancelled = false;
    std::string Error;
};

// Downloads the archive to `path`, checking its size and SHA-256.
void RunDownload(const ts::Archive& archive, const fs::path& path, Download& state) {
    const auto finish = [&](bool ok, std::string error) {
        state.Ok = ok;
        state.Error = std::move(error);
        state.Finished.store(true);
    };
    SwitchNetwork::NetworkSession network;
    if (!network.Ready()) {
        finish(false, Tr("No network: connect the console to the internet and try again."));
        return;
    }
    std::unique_ptr<std::FILE, int (*)(std::FILE*)> out(std::fopen(path.c_str(), "wb"), &std::fclose);
    if (!out) {
        finish(false, TrFormat("Cannot write %s.", path.string().c_str()));
        return;
    }
    std::vector<char> buffer(kWriteBuffer);
    std::setvbuf(out.get(), buffer.data(), _IOFBF, buffer.size());
    ri::Sha256 hash;
    SwitchNetwork::Transfer transfer;
    transfer.Limit = archive.Bytes;
    transfer.Cancel = &state.Cancel;
    transfer.Write = [&](const char* data, size_t length) {
        if (std::fwrite(data, 1, length, out.get()) != length) return false;
        hash.Update(data, length);
        state.Done.fetch_add(length, std::memory_order_relaxed);
        return true;
    };
    long status = 0;
    std::string error;
    const auto result = SwitchNetwork::HttpGet(archive.Url, {}, transfer, &status, &error);
    const bool closed = std::fclose(out.release()) == 0;
    const std::string digest = ri::Hex(hash.Finish());
    Log("download " + std::string(archive.Url) + ": status " + std::to_string(status) + ", " +
        std::to_string(transfer.Received) + " bytes, sha256 " + digest + (error.empty() ? "" : ", " + error));
    if (result == SwitchNetwork::GetResult::Cancelled) {
        state.Cancelled = true;
        finish(false, Tr("Download cancelled."));
    } else if (result == SwitchNetwork::GetResult::Failed) {
        finish(false, TrFormat("The download from GameBanana failed: %s.", error.c_str()));
    } else if (!closed) {
        finish(false, TrFormat("Cannot write %s (SD card full?).", path.string().c_str()));
    } else if (transfer.Received != archive.Bytes || digest != archive.Sha256) {
        finish(false,
               TrFormat("GameBanana sent a different file than the %s release this\n"
                        "game knows (%llu bytes, SHA-256\n%s).\n"
                        "The mod may have been updated; a later version of this game will\n"
                        "support it. Nothing was installed.",
                        archive.Version, static_cast<unsigned long long>(transfer.Received),
                        digest.c_str()));
    } else {
        finish(true, {});
    }
}

enum class Outcome { Installed, Failed, Cancelled, Left };

// Builds and installs from a verified archive.
Outcome BuildFrom(SwitchConsoleScreen& screen, const fs::path& archivePath, const ts::Archive& archive,
                  const std::string& header, std::string* failure) {
    screen.Show(header + Tr("Building the textures from game/romfs.bin...") + "\n");
    try {
        const ts::Outputs outputs = ts::Build(archivePath, archive, Root() / "game" / "romfs.bin");
        ts::Install(outputs, Config());
        Log("installed " + std::string(ts::kPackName) + " (" + std::to_string(outputs.Pack.size()) +
            " bytes), " + ts::kFontPackName + " (" + std::to_string(outputs.Fonts.size()) + " bytes) and " +
            (outputs.UiAtlasHd.empty() ? std::string("no HD UI atlas")
                                       : std::string(ts::kUiAtlasHdName) + " (" +
                                             std::to_string(outputs.UiAtlasHd.size()) + " bytes)") +
            ", " + std::to_string(outputs.HdTextures.size()) + " HD images in " + ts::kHdTexturesDirectoryName +
            "/, " +
            (outputs.LinkAnimations.empty() ? std::string("no Link dash animations")
                                            : std::string(kRollDashAnimationsName) + " (" +
                                                  std::to_string(outputs.LinkAnimations.size()) + " bytes)") +
            " from " + archivePath.filename().string() + " " + archive.Version);
        return Outcome::Installed;
    } catch (const std::exception& error) {
        *failure = TrFormat("Could not build the textures: %s.", error.what());
        return Outcome::Failed;
    }
}

Outcome DownloadAndBuild(SwitchConsoleScreen& screen, std::string* failure) {
    const ts::Archive& archive = ts::DownloadArchive();
    const std::string header = Attribution(archive);
    std::error_code error;
    const auto space = fs::space(Root(), error);
    if (!error && space.available < archive.Bytes + kSpareBytes) {
        const std::string needed = Megabytes(archive.Bytes + kSpareBytes);
        const std::string available = Megabytes(space.available);
        *failure = TrFormat("Not enough space on the SD card: %s needed, %s free.", needed.c_str(),
                            available.c_str());
        return Outcome::Failed;
    }
    fs::path partial = Root() / archive.FileName;
    partial += ".partial";
    // The download is removed whatever happens; only the built files stay.
    struct Remove {
        fs::path Path;
        ~Remove() {
            std::error_code ignored;
            fs::remove(Path, ignored);
        }
    } removeDownload{partial};

    Download state;
    appletSetAutoSleepDisabled(true);
    std::thread worker([&] { RunDownload(archive, partial, state); });
    bool left = false;
    std::uint64_t shownPercent = 101;
    bool shownCancel = false;
    while (!state.Finished.load()) {
        if (!appletMainLoop()) {
            left = true;
            state.Cancel.store(true);
            break;
        }
        if (screen.Poll() & HidNpadButton_B) state.Cancel.store(true);
        const std::uint64_t done = state.Done.load(std::memory_order_relaxed);
        const std::uint64_t percent = done * 100 / archive.Bytes;
        const bool cancelling = state.Cancel.load();
        if (percent != shownPercent || cancelling != shownCancel) {
            shownPercent = percent;
            shownCancel = cancelling;
            const std::string cancelLine =
                cancelling ? "\n\n" + std::string(Tr("Cancelling...")) + "\n"
                           : "\n\n" + std::string(Tr("  B  Cancel")) + "\n";
            screen.Show(header + TrFormat("Downloading %s from GameBanana...\n", archive.FileName) +
                        Bar(done, archive.Bytes) + "  " + Megabytes(done) + " / " + Megabytes(archive.Bytes) +
                        cancelLine);
        }
    }
    worker.join();
    appletSetAutoSleepDisabled(false);
    if (left) return Outcome::Left;
    if (state.Cancelled) return Outcome::Cancelled;
    if (!state.Ok) {
        *failure = state.Error;
        return Outcome::Failed;
    }
    return BuildFrom(screen, partial, archive, header, failure);
}

// An official archive the player put in sdmc:/switch/oot3dre/, and the
// release its name stands for (IdentifyArchiveFile checks it); the newest
// release when there are several.
std::optional<std::pair<fs::path, const ts::Archive*>> LocalArchive() {
    const auto known = ts::KnownArchives();
    for (auto it = known.rbegin(); it != known.rend(); ++it) {
        const ts::Archive& archive = *it;
        const fs::path path = Root() / archive.FileName;
        std::error_code error;
        if (fs::is_regular_file(path, error)) return std::pair{path, &archive};
    }
    return std::nullopt;
}

} // namespace

bool RunSwitchTopScreenImport() {
    std::error_code error;
    const bool packExists = fs::is_regular_file(Config() / ts::kPackName, error);
    const bool hdArtExists = ts::HdArtInstalled(Config());
    const bool romfsExists = fs::is_regular_file(Root() / "game" / "romfs.bin", error);
    // Roll dash on (oot3d_roll_dash.h) with an install from before the import
    // extracted Link's dash animations: only then is a 0.2.0 install with
    // the pack and the HD art offered the download again.
    const bool dashAnimationsMissing = ReadRollDashEnabled(Config()) && !RollDashAnimationsInstalled(Config());
    if ((packExists && hdArtExists && !dashAnimationsMissing) || !romfsExists) return true;
    // A download interrupted by closing the app.
    for (const ts::Archive& archive : ts::KnownArchives()) {
        fs::path partial = Root() / archive.FileName;
        partial += ".partial";
        fs::remove(partial, error);
    }
    const auto setting = ts::ParseOfferSetting(ReadText(Config() / ts::kOfferSettingName));
    auto local = LocalArchive();
    if (local && !ts::ShouldBuildFromLocalArchive(packExists, hdArtExists, dashAnimationsMissing, *local->second))
        local.reset();
    if (!local && !ts::ShouldOffer(packExists, hdArtExists, dashAnimationsMissing, romfsExists, setting)) return true;
    if (packExists && !hdArtExists)
        Log("the pack is installed without all of the HD art (" + std::string(ts::kUiAtlasHdName) + ", " +
            ts::kHdTexturesDirectoryName + "/)");
    if (dashAnimationsMissing)
        Log("Roll dash is on without Link's dash animations (" + std::string(kRollDashAnimationsName) + ")");

    SwitchConsoleScreen& screen = StartupScreen(Tr("Ocarina of Time 3D - HUD textures"));
    std::string notice;
    if (local) {
        const fs::path& localPath = local->first;
        // The player copied the archive here: build from it without asking.
        screen.Show(TrFormat("Checking %s...\n", localPath.filename().string().c_str()));
        std::string reason;
        const ts::Archive* archive = ts::IdentifyArchiveFile(localPath, &reason, [&](std::uint64_t done, std::uint64_t total) {
            if (done % (8U << 20U) < (1U << 20U) || done == total)
                screen.Show(TrFormat("Checking %s...\n", localPath.filename().string().c_str()) +
                            Bar(done, total) + "\n");
        });
        if (archive) {
            std::string failure;
            if (BuildFrom(screen, localPath, *archive, Attribution(*archive), &failure) == Outcome::Installed)
                return true;
            notice = failure + "\n\n";
        } else {
            Log("rejected " + localPath.string() + ": " + reason);
            notice = reason + Tr(".\nIt was left on the SD card untouched.") + "\n\n";
        }
        if (setting == ts::OfferSetting::Never) {
            screen.Show(notice + Tr("Press A to start the game.") + "\n");
            return screen.Wait(HidNpadButton_A).has_value();
        }
    }

    for (;;) {
        screen.Show(notice + Offer(packExists, hdArtExists));
        const auto button = screen.Wait(HidNpadButton_A | HidNpadButton_B | HidNpadButton_X);
        if (!button) return false;
        if (*button & HidNpadButton_B) {
            Log("offer: not now");
            return true;
        }
        if (*button & HidNpadButton_X) {
            Log("offer: never");
            if (!SaveOfferSetting(ts::OfferSetting::Never)) {
                screen.Show(TrFormat("Could not write config/%s.\n\nPress A to start the game.\n",
                                     ts::kOfferSettingName));
                return screen.Wait(HidNpadButton_A).has_value();
            }
            return true;
        }
        std::string failure;
        switch (DownloadAndBuild(screen, &failure)) {
        case Outcome::Installed:
            return true;
        case Outcome::Left:
            return false;
        case Outcome::Cancelled:
            Log("download cancelled");
            notice = std::string(Tr("Download cancelled.")) + "\n\n";
            continue;
        case Outcome::Failed:
            break;
        }
        Log("failed: " + failure);
        screen.Show(failure + TrFormat("\n\nYou can also download %s from\n"
                                       "%s on a PC and copy it to\n"
                                       "sdmc:/switch/oot3dre/; the next start builds from it.\n\n"
                                       "  A  Try again\n"
                                       "  B  Start the game without them (ask again next time)\n"
                                       "  X  Never ask again\n",
                                       ts::DownloadArchive().FileName, ts::kModPage));
        const auto choice = screen.Wait(HidNpadButton_A | HidNpadButton_B | HidNpadButton_X);
        if (!choice) return false;
        if (*choice & HidNpadButton_B) return true;
        if (*choice & HidNpadButton_X) {
            SaveOfferSetting(ts::OfferSetting::Never);
            return true;
        }
        notice.clear();
    }
}

} // namespace Oot3dNativeGame

#endif
