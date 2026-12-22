#include "fast/oot3d/grass_switch_profile.h"

#include "fast/oot3d/grass_world_placement_cache.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <charconv>
#include <string>

#include "fast/oot3d/grass_scene_hold.h"

namespace Fast::Oot3d {

namespace {
// Leading word of a config file's text.
std::string_view FirstWord(std::string_view text) noexcept {
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!text.empty() && space(text.front())) text.remove_prefix(1);
    size_t end = 0U;
    while (end < text.size() && !space(text[end])) ++end;
    return text.substr(0U, end);
}
// The menu's choice while the game runs: -1 before any.
std::atomic<int> gPublishedDistance{-1};
// The menu's grass_lod choice while the game runs: -1 before any.
std::atomic<int> gPublishedLod{-1};
// The menu's grass_fill choice while the game runs: -1 before any.
std::atomic<int> gPublishedFill{-1};
// The menu's grass_style choice while the game runs: -1 before any.
std::atomic<int> gPublishedStyle{-1};
// The menu's grass on/off (config/grass) while the game runs: -1 before
// any (the renderer builds its grass state at the first frame after one).
std::atomic<int> gPublishedMode{-1};
// The menu's grass_blend / grass_density while the game runs: -1 before any.
std::atomic<int> gPublishedBlend{-1};
std::atomic<int> gPublishedDensity{-1};

// A file that is on when absent or holding any word but "0", "off", "false".
bool ParseOnUnlessOff(std::optional<std::string_view> fileText) noexcept {
    if (!fileText.has_value()) return true;
    const std::string_view word = FirstWord(*fileText);
    return !(word == "0" || word == "off" || word == "false");
}

bool ReadOnUnlessOff(const std::filesystem::path& file) {
    std::ifstream stream(file);
    if (!stream) return true;
    std::string text;
    std::getline(stream, text);
    return ParseOnUnlessOff(std::string_view(text));
}

// Removes the file for on, writes "0" for off.
bool SaveOnUnlessOff(const std::filesystem::path& configDirectory, std::string_view name, bool on) {
    std::error_code error;
    if (on) {
        std::filesystem::remove(configDirectory / name, error);
        return !error;
    }
    std::filesystem::create_directories(configDirectory, error);
    std::ofstream file(configDirectory / name, std::ios::trunc);
    file << "0\n";
    return static_cast<bool>(file);
}
} // namespace

GrassSwitchMode ParseGrassSwitchMode(std::optional<std::string_view> fileText) noexcept {
    if (!fileText.has_value()) return GrassSwitchMode::Off;
    const std::string_view word = FirstWord(*fileText);
    if (word == "draw") return GrassSwitchMode::Draw;
    if (word == "0" || word == "off" || word == "false") return GrassSwitchMode::Off;
    return GrassSwitchMode::Placements;
}

std::optional<std::string_view> GrassSwitchModeWord(GrassSwitchMode mode) noexcept {
    switch (mode) {
    case GrassSwitchMode::Off: return std::nullopt;
    case GrassSwitchMode::Placements: return std::string_view("placements");
    case GrassSwitchMode::Draw: return std::string_view("draw");
    }
    return std::nullopt;
}

GrassSwitchMode ReadGrassSwitchMode(const std::filesystem::path& configDirectory) {
    std::ifstream file(configDirectory / "grass");
    if (!file) return GrassSwitchMode::Off;
    std::string text;
    std::getline(file, text);
    return ParseGrassSwitchMode(std::string_view(text));
}

bool SaveGrassSwitchMode(const std::filesystem::path& configDirectory, GrassSwitchMode mode) {
    std::error_code error;
    const auto word = GrassSwitchModeWord(mode);
    if (!word) {
        std::filesystem::remove(configDirectory / "grass", error);
        return !error;
    }
    std::filesystem::create_directories(configDirectory, error);
    std::ofstream file(configDirectory / "grass", std::ios::trunc);
    file << *word << '\n';
    return static_cast<bool>(file);
}

GrassSwitchDistance ParseGrassSwitchDistance(std::optional<std::string_view> fileText, bool* retiredFar) noexcept {
    if (retiredFar != nullptr) *retiredFar = false;
    if (!fileText.has_value()) return GrassSwitchDistance::Near;
    const std::string_view word = FirstWord(*fileText);
    if (word == "area") return GrassSwitchDistance::Area;
    if (word == "far") {
        // Far was removed after test.15: grass far away, as Whole area draws it.
        if (retiredFar != nullptr) *retiredFar = true;
        return GrassSwitchDistance::Area;
    }
    return GrassSwitchDistance::Near;
}

std::string_view GrassSwitchDistanceWord(GrassSwitchDistance distance) noexcept {
    switch (distance) {
    case GrassSwitchDistance::Near: return "near";
    case GrassSwitchDistance::Area: return "area";
    }
    return "near";
}

GrassSwitchDistance ReadGrassSwitchDistance(const std::filesystem::path& configDirectory, bool* retiredFar) {
    if (retiredFar != nullptr) *retiredFar = false;
    std::ifstream file(configDirectory / "grass_distance");
    if (!file) return GrassSwitchDistance::Near;
    std::string text;
    std::getline(file, text);
    return ParseGrassSwitchDistance(std::string_view(text), retiredFar);
}

bool SaveGrassSwitchDistance(const std::filesystem::path& configDirectory, GrassSwitchDistance distance) {
    std::error_code error;
    if (distance == GrassSwitchDistance::Near) {
        std::filesystem::remove(configDirectory / "grass_distance", error);
        return !error;
    }
    std::filesystem::create_directories(configDirectory, error);
    std::ofstream file(configDirectory / "grass_distance", std::ios::trunc);
    file << GrassSwitchDistanceWord(distance) << '\n';
    return static_cast<bool>(file);
}

void PublishGrassSwitchDistance(GrassSwitchDistance distance) noexcept {
    gPublishedDistance.store(static_cast<int>(distance), std::memory_order_relaxed);
}

std::optional<GrassSwitchDistance> PublishedGrassSwitchDistance() noexcept {
    const int value = gPublishedDistance.load(std::memory_order_relaxed);
    if (value < 0) return std::nullopt;
    return static_cast<GrassSwitchDistance>(value);
}

bool ParseGrassSwitchLod(std::optional<std::string_view> fileText) noexcept {
    return ParseOnUnlessOff(fileText);
}

bool ReadGrassSwitchLod(const std::filesystem::path& configDirectory) {
    return ReadOnUnlessOff(configDirectory / "grass_lod");
}

bool SaveGrassSwitchLod(const std::filesystem::path& configDirectory, bool on) {
    return SaveOnUnlessOff(configDirectory, "grass_lod", on);
}

void PublishGrassSwitchLod(bool on) noexcept {
    gPublishedLod.store(on ? 1 : 0, std::memory_order_relaxed);
}

std::optional<bool> PublishedGrassSwitchLod() noexcept {
    const int value = gPublishedLod.load(std::memory_order_relaxed);
    if (value < 0) return std::nullopt;
    return value == 1;
}

bool ParseGrassSwitchFill(std::optional<std::string_view> fileText) noexcept {
    return ParseOnUnlessOff(fileText);
}

bool ReadGrassSwitchFill(const std::filesystem::path& configDirectory) {
    return ReadOnUnlessOff(configDirectory / "grass_fill");
}

bool ParseGrassPlacementCache(std::optional<std::string_view> fileText) noexcept {
    return ParseOnUnlessOff(fileText);
}

bool ReadGrassPlacementCache(const std::filesystem::path& configDirectory) {
    return ReadOnUnlessOff(configDirectory / "grass_placement_cache");
}

bool ParseGrassPlacementReuse(std::optional<std::string_view> fileText) noexcept {
    return ParseOnUnlessOff(fileText);
}

bool ReadGrassPlacementReuse(const std::filesystem::path& configDirectory) {
    return ReadOnUnlessOff(configDirectory / "grass_placement_reuse");
}

uint32_t ParseGrassSceneHoldMs(std::optional<std::string_view> fileText) noexcept {
    if (!fileText.has_value()) return kGrassSceneHoldDefaultMs;
    const std::string_view word = FirstWord(*fileText);
    if (word == "off" || word == "false") return 0U;
    uint32_t value = 0U;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    if (word.empty() || error != std::errc{} || end != word.data() + word.size()) return kGrassSceneHoldDefaultMs;
    return std::min(value, kGrassSceneHoldLimitMs);
}

uint32_t ReadGrassSceneHoldMs(const std::filesystem::path& configDirectory) {
    std::ifstream file(configDirectory / "grass_hold");
    if (!file) return kGrassSceneHoldDefaultMs;
    std::string text;
    std::getline(file, text);
    return ParseGrassSceneHoldMs(std::string_view(text));
}

bool SaveGrassSwitchFill(const std::filesystem::path& configDirectory, bool fixed) {
    return SaveOnUnlessOff(configDirectory, "grass_fill", fixed);
}

void PublishGrassSwitchFill(bool fixed) noexcept {
    gPublishedFill.store(fixed ? 1 : 0, std::memory_order_relaxed);
}

std::optional<bool> PublishedGrassSwitchFill() noexcept {
    const int value = gPublishedFill.load(std::memory_order_relaxed);
    if (value < 0) return std::nullopt;
    return value == 1;
}

std::optional<int> ParseGrassSwitchPercent(std::optional<std::string_view> fileText,
                                           int low, int high) noexcept {
    if (!fileText.has_value()) return std::nullopt;
    const auto text = FirstWord(*fileText);
    if (text.empty()) return std::nullopt;
    // std::from_chars on a view: the word has no terminator, copy it.
    char digits[16];
    const size_t count = text.size() < sizeof(digits) ? text.size() : sizeof(digits) - 1U;
    for (size_t index = 0; index < count; ++index) digits[index] = text[index];
    digits[count] = '\0';
    int value = 0;
    const auto result = std::from_chars(digits, digits + count, value);
    if (result.ec != std::errc{} || result.ptr != digits + count) return std::nullopt;
    if (value < low || value > high) return std::nullopt;
    return value;
}

std::optional<int> ReadGrassSwitchPercent(const std::filesystem::path& configDirectory,
                                          const char* name, int low, int high) {
    std::ifstream file(configDirectory / name);
    if (!file) return std::nullopt;
    std::string text;
    std::getline(file, text);
    return ParseGrassSwitchPercent(std::string_view(text), low, high);
}

bool SaveGrassSwitchPercent(const std::filesystem::path& configDirectory, const char* name,
                            int value, bool removeDefault) {
    std::error_code error;
    if (removeDefault) {
        std::filesystem::remove(configDirectory / name, error);
        return !error;
    }
    std::filesystem::create_directories(configDirectory, error);
    std::ofstream file(configDirectory / name, std::ios::trunc);
    file << value << '\n';
    return static_cast<bool>(file);
}

int GrassSwitchStyleBlendPercent(GrassSwitchStyle style) noexcept {
    // The family's defaults: Gustavo's 0.55 on the short blades, Default's
    // own 0.85 on Tall and Default (0.55 -> 55, 0.85 -> 85).
    return style == GrassSwitchStyle::FineSmall || style == GrassSwitchStyle::FineMedium ? 55 : 85;
}

void PublishGrassSwitchMode(GrassSwitchMode mode) noexcept {
    gPublishedMode.store(static_cast<int>(mode), std::memory_order_relaxed);
}
std::optional<GrassSwitchMode> PublishedGrassSwitchMode() noexcept {
    const int value = gPublishedMode.load(std::memory_order_relaxed);
    if (value < 0) return std::nullopt;
    return static_cast<GrassSwitchMode>(value);
}

void PublishGrassSwitchBlend(int percent) noexcept { gPublishedBlend.store(percent, std::memory_order_relaxed); }
void PublishGrassSwitchDensity(int percent) noexcept { gPublishedDensity.store(percent, std::memory_order_relaxed); }
std::optional<int> PublishedGrassSwitchBlend() noexcept {
    const int value = gPublishedBlend.load(std::memory_order_relaxed);
    if (value < 0) return std::nullopt;
    return value;
}
std::optional<int> PublishedGrassSwitchDensity() noexcept {
    const int value = gPublishedDensity.load(std::memory_order_relaxed);
    if (value < 0) return std::nullopt;
    return value;
}

GrassSwitchShape GrassSwitchStyleShape(GrassSwitchStyle style) noexcept {
    // Default and the Straight entries draw one triangle per blade; the
    // Fine entries are Gustavo's curved blade.
    return style == GrassSwitchStyle::Default || style == GrassSwitchStyle::StraightSmall ||
                   style == GrassSwitchStyle::StraightMedium
               ? GrassSwitchShape::Straight
               : GrassSwitchShape::Curved;
}

GrassSwitchHeight GrassSwitchStyleHeight(GrassSwitchStyle style) noexcept {
    switch (style) {
    case GrassSwitchStyle::FineSmall:
    case GrassSwitchStyle::StraightSmall: return GrassSwitchHeight::Short;
    case GrassSwitchStyle::FineMedium:
    case GrassSwitchStyle::StraightMedium: return GrassSwitchHeight::Medium;
    default: return GrassSwitchHeight::Tall; // Default and Fine Tall
    }
}

GrassSwitchStyle ComposeGrassSwitchStyle(GrassSwitchShape shape, GrassSwitchHeight height) noexcept {
    if (shape == GrassSwitchShape::Straight) {
        switch (height) {
        case GrassSwitchHeight::Short: return GrassSwitchStyle::StraightSmall;
        case GrassSwitchHeight::Medium: return GrassSwitchStyle::StraightMedium;
        default: return GrassSwitchStyle::Default;
        }
    }
    switch (height) {
    case GrassSwitchHeight::Short: return GrassSwitchStyle::FineSmall;
    case GrassSwitchHeight::Medium: return GrassSwitchStyle::FineMedium;
    default: return GrassSwitchStyle::FineTall;
    }
}

GrassSwitchStyle ParseGrassSwitchStyle(std::optional<std::string_view> fileText) noexcept {
    if (!fileText.has_value()) return GrassSwitchStyle::Default;
    const auto word = FirstWord(*fileText);
    if (word == "straight_short") return GrassSwitchStyle::StraightSmall;
    if (word == "straight_medium") return GrassSwitchStyle::StraightMedium;
    if (word == "curved_short") return GrassSwitchStyle::FineSmall;
    if (word == "curved_medium") return GrassSwitchStyle::FineMedium;
    if (word == "curved_tall") return GrassSwitchStyle::FineTall;
    // The words the family shipped with (0.3.5 first drafts).
    if (word == "small" || word == "fine") return GrassSwitchStyle::FineSmall;
    if (word == "medium" || word == "fine_tall") return GrassSwitchStyle::FineMedium;
    if (word == "tall" || word == "fine_pc") return GrassSwitchStyle::FineTall;
    return GrassSwitchStyle::Default;
}

GrassSwitchStyle ReadGrassSwitchStyle(const std::filesystem::path& configDirectory) {
    std::ifstream file(configDirectory / "grass_style");
    if (!file) return GrassSwitchStyle::Default;
    std::string text;
    std::getline(file, text);
    return ParseGrassSwitchStyle(std::string_view(text));
}

std::string_view GrassSwitchStyleWord(GrassSwitchStyle style) noexcept {
    switch (style) {
    case GrassSwitchStyle::FineSmall: return "curved_short";
    case GrassSwitchStyle::FineMedium: return "curved_medium";
    case GrassSwitchStyle::FineTall: return "curved_tall";
    case GrassSwitchStyle::StraightSmall: return "straight_short";
    case GrassSwitchStyle::StraightMedium: return "straight_medium";
    default: return "default";
    }
}

bool SaveGrassSwitchStyle(const std::filesystem::path& configDirectory, GrassSwitchStyle style) {
    std::error_code error;
    if (style == GrassSwitchStyle::Default) {
        std::filesystem::remove(configDirectory / "grass_style", error);
        return !error;
    }
    std::filesystem::create_directories(configDirectory, error);
    std::ofstream file(configDirectory / "grass_style", std::ios::trunc);
    file << GrassSwitchStyleWord(style) << '\n';
    return static_cast<bool>(file);
}

void PublishGrassSwitchStyle(GrassSwitchStyle style) noexcept {
    gPublishedStyle.store(static_cast<int>(style), std::memory_order_relaxed);
}

std::optional<GrassSwitchStyle> PublishedGrassSwitchStyle() noexcept {
    const int value = gPublishedStyle.load(std::memory_order_relaxed);
    if (value < 0) return std::nullopt;
    return static_cast<GrassSwitchStyle>(value);
}

GrassSwitchProfile SelectGrassSwitchProfile(bool fps60, GrassSwitchDistance distance, GrassSwitchStyle style) noexcept {
    return SelectGrassSwitchProfile(fps60, distance, style, std::nullopt, std::nullopt);
}

GrassSwitchProfile SelectGrassSwitchProfile(bool fps60, GrassSwitchDistance distance, GrassSwitchStyle style,
                                            std::optional<int> blendPercent,
                                            std::optional<int> densityPercent) noexcept {
    GrassSwitchProfile profile;
    switch (distance) {
    case GrassSwitchDistance::Near:
        if (!fps60) {
            profile.FullDensityDistance = 1600.0F;
            profile.DrawDistance = 5000.0F;
            profile.FadeStart = 4200.0F;
            profile.FillDistance = 1600.0F;
            profile.MaxVisibleInstances = 22000U;
        }
        break;
    case GrassSwitchDistance::Area:
        profile.FullDensityDistance = kGrassWholeAreaDistance;
        profile.DrawDistance = kGrassWholeAreaDistance;
        profile.FadeStart = kGrassWholeAreaDistance;
        // No full-density band to match: the fill of Near around Link.
        profile.FillDistance = fps60 ? 1000.0F : 1600.0F;
        profile.MaxVisibleInstances = kGrassWholeAreaInstances;
        break;
    }
    // The style is shape x height (L3+R3 > Video > Grass). Straight is this
    // port's blade (one triangle, Default's own numbers); Curved is the PC
    // grass's blade as Gustavo Henrique Rocha ported it in TriAevum-Switch
    // v1.0.3 (e65d9a30, 740353e4, 7826c82d: the preset's curved blade, 3
    // segments near and 2 far, his ApplyGrassSwitchDensity at its default:
    // kGrassFineDensity tufts per m2, the spacing shrinking as 1/sqrt, the
    // visible cap and RetainedBytes with the same ratio). The three height
    // bands: Short = the port's tuft at the PC's HeightFactor 0.5 (3.84-
    // 6.26 tall), Medium = the PC's own (7.68-12.51), Tall = this port's
    // Default band (tuft 14-30). The curved blades blend the ground's
    // colour so no dark carpet forms: 0.55 (Gustavo's) on the short and
    // medium, Default's own 0.85 on the tall band, where the user's area-
    // by-area comparison had Default's blend matching best.
    const GrassSwitchShape shape = GrassSwitchStyleShape(style);
    const GrassSwitchHeight height = GrassSwitchStyleHeight(style);
    if (shape == GrassSwitchShape::Curved) {
        profile.TuftHeightMin = height == GrassSwitchHeight::Tall ? 14.0F : 7.68F;
        profile.TuftHeightMax = height == GrassSwitchHeight::Tall ? 30.0F : 12.51F;
        profile.BladeWidthMin = 1.8F;
        profile.BladeWidthMax = 1.94F;
        profile.HeightFactor = height == GrassSwitchHeight::Short ? 0.5F : 1.0F;
        profile.TextureColorInfluence = height == GrassSwitchHeight::Tall ? 0.85F : 0.55F;
        profile.SingleBladeDistance = 730.0F;
        const float ratio = kGrassFineDensity / profile.TuftsPerSquareMeter;
        profile.TuftsPerSquareMeter = kGrassFineDensity;
        profile.MinimumSpacing /= std::sqrt(ratio);
        profile.MaxVisibleInstances = static_cast<uint32_t>(
            std::min(static_cast<float>(kGrassWholeAreaInstances),
                     std::round(static_cast<float>(profile.MaxVisibleInstances) * ratio)));
        profile.RetainedBytes = static_cast<size_t>(
            std::round(static_cast<double>(profile.RetainedBytes) * static_cast<double>(ratio)));
    } else if (height != GrassSwitchHeight::Tall) {
        // Straight at a shorter band: this port's blade (one triangle,
        // Default's density, widths and 0.85 blend) at the same effective
        // blade heights as the curved bands: the tuft takes the PC's
        // 7.68-12.51, the HeightFactor 0.5 for Short gives 3.84-6.26 like
        // Fine Short, 1.0 for Medium like Fine Medium.
        profile.TuftHeightMin = 7.68F;
        profile.TuftHeightMax = 12.51F;
        profile.HeightFactor = height == GrassSwitchHeight::Short ? 0.5F : 1.0F;
    }
    // config/grass_blend, config/grass_density (L3+R3 > Video): the dials on
    // top of the style. Blend sets the influence outright (the style's word
    // only picks its default); density scales this style's own tufts per m2
    // the way the Fine block scales Default's: spacing by 1/sqrt, the
    // visible cap and retained memory by the same ratio, capped at the
    // stream's slots (above it the even thinning, never a short index).
    if (blendPercent.has_value())
        profile.TextureColorInfluence = static_cast<float>(*blendPercent) / 100.0F;
    if (densityPercent.has_value() && *densityPercent != 100) {
        const float target = profile.TuftsPerSquareMeter * static_cast<float>(*densityPercent) / 100.0F;
        const float ratio = target / profile.TuftsPerSquareMeter;
        profile.TuftsPerSquareMeter = target;
        profile.MinimumSpacing /= std::sqrt(ratio);
        profile.MaxVisibleInstances = static_cast<uint32_t>(
            std::min(static_cast<float>(kGrassWholeAreaInstances),
                     std::round(static_cast<float>(profile.MaxVisibleInstances) * ratio)));
        profile.RetainedBytes = static_cast<size_t>(
            std::round(static_cast<double>(profile.RetainedBytes) * static_cast<double>(ratio)));
    }
    return profile;
}

uint32_t GrassSwitchStreamCapacity() noexcept {
    return kGrassWholeAreaInstances;
}

void ApplyGrassSwitchProfile(const GrassSwitchProfile& profile, InteractiveGrassSettings& settings) noexcept {
    settings.Quality = GrassQuality::Custom;
    settings.MaxInstancesPerRoom = profile.MaxAnchorsPerPlacement;
    settings.DrawDistance = profile.DrawDistance;
    settings.LodReferenceDistance = profile.DrawDistance;
    settings.CullingClusterSize = profile.ClusterSize;
    settings.FarTuftBladeCount = profile.BladesPerTuft;
    settings.MidrangeClustersEnabled = false;
    settings.MidrangeAdaptiveEnabled = false;
    auto& generation = settings.Generation;
    generation.InstancesPerSquareMeter = profile.TuftsPerSquareMeter;
    generation.MinimumSpacing = profile.MinimumSpacing;
    generation.BladeHeightMin = profile.TuftHeightMin * profile.HeightFactor;
    generation.BladeHeightMax = std::max(profile.TuftHeightMin, profile.TuftHeightMax) * profile.HeightFactor;
    generation.BladeWidthMin = profile.BladeWidthMin;
    generation.BladeWidthMax = std::max(profile.BladeWidthMin, profile.BladeWidthMax);
    settings.Appearance.BladeSegments = 1U;
    settings.Appearance.TextureColorInfluence = profile.TextureColorInfluence;
}

size_t GrassRetainedBytesPerAnchor() noexcept {
    return sizeof(GrassWorldAnchor) + sizeof(GrassWorldCullingAnchor);
}

} // namespace Fast::Oot3d
