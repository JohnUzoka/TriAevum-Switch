#include "oot3d_splitscreen_probe.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>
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
        } else if (key == "link") {
            if (value == "on") options.Link = true;
            else if (value == "off") options.Link = false;
            else accepted = false;
        } else {
            accepted = false;
        }
        if (!accepted && rejected != nullptr) rejected->emplace_back(word);
    }
    // Controller 1 is player 1's with Joy-Cons: pad=1 (its test mode) would
    // give it to both.
    if (options.Holding == SplitScreenProbeOptions::Controllers::JoyCons && options.Pad == 1U) {
        options.Pad = 2U;
        if (rejected != nullptr) rejected->emplace_back("pad=1");
    }
    return options;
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

std::optional<std::string> ReadSplitScreenProbeConfig() {
#if defined(__SWITCH__)
    std::ifstream input("sdmc:/switch/oot3dre/config/splitscreen_probe");
    if (!input) return std::nullopt;
    std::string text;
    std::getline(input, text, '\0');
    return text;
#else
    const char* value = std::getenv("TRIAEVUM_SPLITSCREEN_PROBE");
    if (value == nullptr) return std::nullopt;
    return std::string(value);
#endif
}

} // namespace Oot3dNativeGame
