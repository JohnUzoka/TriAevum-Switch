#pragma once

// L3+R3 > Video > "Texture filter" (config/texture_filter; issue #25,
// SWITCH_PORT.md "Texture filter: Linear or Nearest"). Linear, the default,
// samples every texture as the game asks (each PICA texture's own min/mag
// LINEAR/NEAREST bits, MakePicaSamplerKey). Nearest samples the game's world
// and character textures, texture pack images included, with nearest min and
// mag: the crisp, blocky texels of the original textures. The HUD, menus and
// text (draws in the Ui domain or layer, the relocated bottom screen, HUD
// images), textures over a rendered copy and every sampler outside the PICA
// draws (scanout, upscaling, the simple shadow, the TopScreen art) keep theirs.
// The mip filter stays the game's: nearest-mipmap-linear for a linear chain,
// so the texels stay sharp while the distance between two levels still
// blends (no popping band where the level changes, no extra shimmer).
//
// Applied at once: the renderer picks the sampler per draw (PicaResources::
// Handle), so a change shows from its next frame, on both halves of split
// screen (one PicaResources draws both).

#include "fast/backends/gfx_deko3d_pica_plan.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

namespace Fast::Deko3d {

enum class PicaTextureFilter : uint8_t { Linear, Nearest };

inline constexpr const char* kTextureFilterConfigName = "texture_filter";

// "nearest" (the first word, any case) chooses Nearest; an absent file, an
// empty one or any other word is Linear.
[[nodiscard]] constexpr PicaTextureFilter ParsePicaTextureFilter(std::optional<std::string_view> fileText) noexcept {
    if (!fileText.has_value()) return PicaTextureFilter::Linear;
    std::string_view text = *fileText;
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!text.empty() && space(text.front())) text.remove_prefix(1);
    size_t end = 0U;
    while (end < text.size() && !space(text[end])) ++end;
    constexpr std::string_view kNearest = "nearest";
    if (end != kNearest.size()) return PicaTextureFilter::Linear;
    for (size_t i = 0; i < end; ++i) {
        const char c = text[i] >= 'A' && text[i] <= 'Z' ? static_cast<char>(text[i] - 'A' + 'a') : text[i];
        if (c != kNearest[i]) return PicaTextureFilter::Linear;
    }
    return PicaTextureFilter::Nearest;
}

[[nodiscard]] inline PicaTextureFilter ReadPicaTextureFilter(const std::filesystem::path& configDirectory) {
    std::ifstream file(configDirectory / kTextureFilterConfigName);
    if (!file) return PicaTextureFilter::Linear;
    std::string line;
    std::getline(file, line);
    return ParsePicaTextureFilter(std::string_view(line));
}

// Removes config/texture_filter for Linear, writes "nearest" for Nearest;
// false when that failed.
[[nodiscard]] inline bool SavePicaTextureFilter(const std::filesystem::path& configDirectory,
                                                PicaTextureFilter filter) {
    std::error_code error;
    if (filter == PicaTextureFilter::Linear) {
        std::filesystem::remove(configDirectory / kTextureFilterConfigName, error);
        return !error;
    }
    std::filesystem::create_directories(configDirectory, error);
    std::ofstream file(configDirectory / kTextureFilterConfigName, std::ios::trunc);
    file << "nearest\n";
    return static_cast<bool>(file);
}

[[nodiscard]] constexpr const char* PicaTextureFilterName(PicaTextureFilter filter) noexcept {
    return filter == PicaTextureFilter::Nearest ? "nearest" : "linear";
}

namespace Detail {
// The menu's choice while the game runs: -1 before any.
inline std::atomic<int>& PublishedTextureFilterSlot() noexcept {
    static std::atomic<int> slot{-1};
    return slot;
}
} // namespace Detail

// The menu's choice while the game runs (nullopt before any): the renderer
// applies it at its next frame. Any thread.
inline void PublishPicaTextureFilter(PicaTextureFilter filter) noexcept {
    Detail::PublishedTextureFilterSlot().store(static_cast<int>(filter), std::memory_order_relaxed);
}

[[nodiscard]] inline std::optional<PicaTextureFilter> PublishedPicaTextureFilter() noexcept {
    const int value = Detail::PublishedTextureFilterSlot().load(std::memory_order_relaxed);
    if (value < 0) return std::nullopt;
    return static_cast<PicaTextureFilter>(value);
}

// Whether a texture of a draw follows the setting: a game world or character
// texture (texture pack image or not), not a HUD/menu draw (menuDraw), a HUD
// image (menuTexture: PicaTextureIsMenuArt, SariaUI's substitutions) or a
// texture over a rendered copy (copiedTexture: a render target's image).
[[nodiscard]] constexpr bool PicaTextureFilterApplies(bool menuDraw, bool menuTexture, bool copiedTexture) noexcept {
    return !menuDraw && !menuTexture && !copiedTexture;
}

// The sampler a game texture is drawn with under `filter`: Linear keeps the
// game's key exactly; Nearest clears min and mag linear and keeps the mip
// filter, wrap and LOD range.
[[nodiscard]] constexpr PicaSamplerKey FilteredPicaSamplerKey(PicaSamplerKey key, PicaTextureFilter filter) noexcept {
    if (filter == PicaTextureFilter::Nearest) {
        key.MinLinear = false;
        key.MagLinear = false;
    }
    return key;
}

} // namespace Fast::Deko3d
