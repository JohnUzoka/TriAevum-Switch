#include "oot3d_splitscreen_probe.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <numeric>

namespace Oot3dNativeGame {
namespace {

bool ParseUnsigned(std::string_view text, uint32_t maximum, uint32_t* value, int base = 10) {
    uint32_t parsed = 0U;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), parsed, base);
    if (error != std::errc{} || end != text.data() + text.size() || parsed > maximum) return false;
    *value = parsed;
    return true;
}

// A save folder name beside savedata: letters, digits, '-' and '_' only.
bool ValidFolderName(std::string_view name) {
    return !name.empty() && name.size() <= 64U &&
           std::all_of(name.begin(), name.end(), [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                      c == '-' || c == '_';
           }) &&
           name != "savedata";
}

} // namespace

SplitScreenProbeOptions ParseSplitScreenProbeOptions(std::string_view text,
                                                     std::vector<std::string>* rejected) {
    SplitScreenProbeOptions options;
    size_t begin = 0U;
    while (begin < text.size()) {
        while (begin < text.size() && (text[begin] == ' ' || text[begin] == '\t' ||
                                       text[begin] == '\r' || text[begin] == '\n'))
            ++begin;
        size_t end = begin;
        while (end < text.size() && text[end] != ' ' && text[end] != '\t' && text[end] != '\r' &&
               text[end] != '\n')
            ++end;
        if (end == begin) break;
        const std::string_view word = text.substr(begin, end - begin);
        begin = end;
        const size_t equals = word.find('=');
        const std::string_view key = word.substr(0U, equals);
        const std::string_view value =
            equals == std::string_view::npos ? std::string_view{} : word.substr(equals + 1U);
        bool accepted = equals != std::string_view::npos;
        if (!accepted) {
        } else if (key == "minutes") {
            accepted = ParseUnsigned(value, 24U * 60U, &options.Minutes);
        } else if (key == "log_s") {
            uint32_t seconds = 0U;
            accepted = ParseUnsigned(value, 600U, &seconds) && seconds != 0U;
            if (accepted) options.LogSeconds = seconds;
        } else if (key == "core") {
            if (value == "any") options.HostCores = SplitScreenProbeOptions::Cores::Any;
            else if (value == "1") options.HostCores = SplitScreenProbeOptions::Cores::Core1;
            else if (value == "2") options.HostCores = SplitScreenProbeOptions::Cores::Core2;
            else accepted = false;
        } else if (key == "priority") {
            // Horizon's thread priorities the game's threads use (0x2C, the
            // game's, to 0x3B, the time-sliced one).
            const bool hex = value.substr(0U, 2U) == "0x";
            uint32_t priority = 0U;
            accepted = ParseUnsigned(hex ? value.substr(2U) : value, 0x3BU, &priority, hex ? 16 : 10) &&
                       priority >= 0x2CU;
            if (accepted) options.Priority = priority;
        } else if (key == "input") {
            if (value == "idle") options.Script = SplitScreenProbeOptions::Input::Idle;
            else if (value == "menu") options.Script = SplitScreenProbeOptions::Input::Menu;
            else if (value == "save") options.Script = SplitScreenProbeOptions::Input::Save;
            else if (value == "pad") options.Script = SplitScreenProbeOptions::Input::Pad;
            else accepted = false;
        } else if (key == "pad") {
            uint32_t pad = 0U;
            accepted = ParseUnsigned(value, 8U, &pad) && pad != 0U;
            if (accepted) options.Pad = pad;
        } else if (key == "save") {
            accepted = ValidFolderName(value);
            if (accepted) options.SaveFolder = std::string(value);
        } else if (key == "mode") {
            if (value == "headless") options.Presentation = SplitScreenProbeOptions::Mode::Headless;
            else if (value == "view") options.Presentation = SplitScreenProbeOptions::Mode::View;
            else accepted = false;
        } else if (key == "fill") {
            if (value == "letterbox") options.Layout = SplitScreenProbeOptions::Fill::Letterbox;
            else if (value == "tall") options.Layout = SplitScreenProbeOptions::Fill::Tall;
            else if (value == "zoom") options.Layout = SplitScreenProbeOptions::Fill::Zoom;
            else accepted = false;
        } else if (key == "controllers") {
            if (value == "separate") options.Holding = SplitScreenProbeOptions::Controllers::Separate;
            else if (value == "joycons") options.Holding = SplitScreenProbeOptions::Controllers::JoyCons;
            else accepted = false;
        } else if (key == "joycon_test") {
            if (value == "left") options.JoyConTest = NativeJoyConSide::Left;
            else if (value == "right") options.JoyConTest = NativeJoyConSide::Right;
            else accepted = false;
        } else if (key == "link") {
            if (value == "on") options.Link = true;
            else if (value == "off") options.Link = false;
            else accepted = false;
        } else if (key == "split") {
            if (value == "on") options.On = true;
            else if (value == "off") options.On = false;
            else accepted = false;
        } else if (key == "p2file") {
            if (value == "own") options.PlayerTwoFile = 0U;
            else if (value == "1" || value == "2" || value == "3")
                options.PlayerTwoFile = static_cast<uint8_t>(value[0] - '0');
            else accepted = false;
        } else if (key == "lock30") {
            if (value == "on") options.LockThirty = true;
            else if (value == "off") options.LockThirty = false;
            else accepted = false;
        } else {
            accepted = false;
        }
        if (!accepted && rejected != nullptr) rejected->emplace_back(word);
    }
    // Controller 1 is player 1's with Joy-Cons: pad=1 (its test mode) would
    // give it to both.
    if (options.Holding == SplitScreenProbeOptions::Controllers::JoyCons && options.Pad == 1U) {
        options.Pad = 0U;
        if (rejected != nullptr) rejected->emplace_back("pad=1");
    }
    return options;
}

SplitScreenProbeOptions::Fill SplitScreenSceneFill(SplitScreenProbeOptions::Fill configured, int scene) noexcept {
    if (configured != SplitScreenProbeOptions::Fill::Tall) return configured;
    return std::find(kSplitScreenZoomScenes.begin(), kSplitScreenZoomScenes.end(), scene) !=
                   kSplitScreenZoomScenes.end()
               ? SplitScreenProbeOptions::Fill::Zoom
               : configured;
}

bool SplitScreenFillFollower::Observe(int scene) noexcept {
    if (scene < 0 || scene == mScene) return false;
    mScene = scene;
    const Fill fill = SplitScreenSceneFill(mConfigured, scene);
    if (fill == mShown) return false;
    mShown = fill;
    return true;
}

std::string_view SplitScreenFillName(SplitScreenProbeOptions::Fill fill) noexcept {
    switch (fill) {
    case SplitScreenProbeOptions::Fill::Tall: return "tall";
    case SplitScreenProbeOptions::Fill::Zoom: return "zoom";
    case SplitScreenProbeOptions::Fill::Letterbox: break;
    }
    return "letterbox";
}

std::string SplitScreenFillSwitchLine(unsigned player, int scene, SplitScreenProbeOptions::Fill from,
                                      SplitScreenProbeOptions::Fill to, bool halves) {
    char head[96];
    std::snprintf(head, sizeof(head), "splitscreen_probe: player %u's half: scene %d (0x%X) loads: ", player, scene,
                  static_cast<unsigned>(scene));
    std::string line = head;
    line.append(SplitScreenFillName(from)).append(" -> ").append(SplitScreenFillName(to));
    if (!halves) line += " (full screen now: the half shows it at the next join)";
    return line;
}

NativeA32HidState SplitScreenProbeInput(SplitScreenProbeOptions::Input script, uint64_t refresh,
                                        bool inGameplay) {
    NativeA32HidState state;
    if (script == SplitScreenProbeOptions::Input::Idle || script == SplitScreenProbeOptions::Input::Pad ||
        (script == SplitScreenProbeOptions::Input::Menu && inGameplay))
        return state;
    // A tap of 6 refreshes (0.1 s) every 90 (1.5 s), START and A in turn,
    // after 10 s of boot.
    constexpr uint64_t kBoot = 600U, kPeriod = 90U, kHeld = 6U;
    if (refresh < kBoot || (refresh - kBoot) % kPeriod >= kHeld) return state;
    const bool start = ((refresh - kBoot) / kPeriod) % 2U == 0U;
    state.Buttons = NativeA32HidButtonMask(start ? NativeA32HidButton::Start : NativeA32HidButton::A);
    return state;
}

void SplitScreenProbeWindow::AddRefresh(double milliseconds, bool late) {
    mSamples.push_back(milliseconds);
    mLate += late ? 1U : 0U;
}

std::string SplitScreenProbeWindow::TakeLine(double seconds) {
    double average = 0.0, p95 = 0.0, maximum = 0.0;
    if (!mSamples.empty()) {
        average = std::accumulate(mSamples.begin(), mSamples.end(), 0.0) /
                  static_cast<double>(mSamples.size());
        std::sort(mSamples.begin(), mSamples.end());
        maximum = mSamples.back();
        p95 = mSamples[std::min(mSamples.size() - 1U, (mSamples.size() * 95U) / 100U)];
    }
    char text[256];
    std::snprintf(text, sizeof(text),
                  "refreshes=%zu hz=%.2f guest_ms_avg=%.3f guest_ms_p95=%.3f guest_ms_max=%.3f "
                  "late=%llu skipped=%llu",
                  mSamples.size(), seconds > 0.0 ? static_cast<double>(mSamples.size()) / seconds : 0.0,
                  average, p95, maximum, static_cast<unsigned long long>(mLate),
                  static_cast<unsigned long long>(mSkipped));
    mSamples.clear();
    mLate = 0U;
    mSkipped = 0U;
    return text;
}

std::optional<std::string> ReadSplitScreenConfig(const std::filesystem::path& configDirectory) {
#if !defined(__SWITCH__)
    if (const char* value = std::getenv("TRIAEVUM_SPLITSCREEN_PROBE")) return std::string(value);
#endif
    std::ifstream input(configDirectory / kSplitScreenConfigName);
    if (!input) return std::nullopt;
    std::string text;
    std::getline(input, text, '\0');
    return text;
}

std::string UpdateSplitScreenSettingText(std::string_view text, const SplitScreenProbeOptions& setting) {
    std::string out = std::string("split=") + (setting.On ? "on" : "off") + " p2file=" +
                      (setting.PlayerTwoFile == 0U ? std::string("own")
                                                   : std::to_string(setting.PlayerTwoFile)) +
                      " lock30=" + (setting.LockThirty ? "on" : "off");
    size_t begin = 0U;
    while (begin < text.size()) {
        const size_t start = text.find_first_not_of(" \t\r\n", begin);
        if (start == std::string_view::npos) break;
        size_t end = text.find_first_of(" \t\r\n", start);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view word = text.substr(start, end - start);
        const std::string_view key = word.substr(0U, word.find('='));
        if (key != "split" && key != "p2file" && key != "lock30") {
            out += ' ';
            out += word;
        }
        begin = end;
    }
    return out + '\n';
}

bool CopyPlayerOneFileForPlayerTwo(const std::filesystem::path& saveDirectory,
                                   const std::filesystem::path& copyDirectory, uint8_t file,
                                   std::string* error) {
    const auto source = saveDirectory / ("save0" + std::to_string(file - 1U) + ".bin");
    std::error_code code;
    if (file < 1U || file > 3U || !std::filesystem::is_regular_file(source, code)) {
        if (error != nullptr) *error = "player 1 has no file " + std::to_string(file);
        return false;
    }
    // A stream copy, read back and compared: devkitA64's std::filesystem::copy_file
    // fails on the Switch's SD card ("Function not implemented"), as in
    // oot3d_native_a32_ctr_save_safety.cpp's CopyBytes.
    std::string bytes;
    {
        std::ifstream input(source, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
        if (!input && !input.eof()) {
            if (error != nullptr) *error = "reading " + source.string();
            return false;
        }
    }
    std::filesystem::create_directories(copyDirectory, code);
    for (int slot = 0; slot < 3; ++slot) {
        const auto target = copyDirectory / ("save0" + std::to_string(slot) + ".bin");
        {
            std::ofstream output(target, std::ios::binary | std::ios::trunc);
            output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        }
        std::ifstream check(target, std::ios::binary);
        const std::string copied{std::istreambuf_iterator<char>(check), std::istreambuf_iterator<char>()};
        if (copied != bytes) {
            if (error != nullptr) *error = "copying to " + target.string() + ": the copy differs from the file";
            return false;
        }
    }
    return true;
}

} // namespace Oot3dNativeGame
