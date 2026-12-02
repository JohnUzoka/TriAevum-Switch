#pragma once

// L3+R3 > Game > Tunic colours (config/tunic_colors; no file = the game's
// colours, for player 2 kPlayerTwoDefaultTunicColors): a colour for each of
// Link's tunics, for the local Link and, over LAN multiplayer, each player's
// ghost in that player's colours.
//
// The game draws the adult tunic from a texture palette: Link's material
// animation link_body.cmab (ZAR_GetCMABByIndex(zarInfo, 2)) holds three
// ETC1 textures (link_01g, link_01r, link_01b) and its frame (the tunic)
// picks one. MaterialAnimation_Init (EUR 0x00372D94) points the model
// instance's material (+0x118 count, +0x11C keys, +0x120 texture addresses)
// at the archive's lists, and the instance's renderer (0x00452B40) rebinds
// the texture whose key the frame selects when the material's channel flag
// (+7 + channel) is set. The archive is shared by every Link, so a colour is
// a texture of the instance's own: the runtime (oot3d_link_ghost.h) gives
// each Link that wears a custom colour its own address list in a block of
// the SDK linear heap, with the recoloured textures made here from the three
// the game loaded (so a Link model mod is recoloured too). Child Link has
// no palette: his tunic is the model's own textures (childlink_01, and the
// collar band of childlink_00), bound when his model is made; the runtime
// gives their materials a one-texture list of its own (the renderer takes a
// flagged channel's texture from the list whatever the material) with the
// Kokiri colour.
//
// The recolouring works on ETC1 blocks in place (any size, mip levels and
// tile order alike): the cloth is what differs between the three tunics (a
// child's: what is greener than red and blue), its shading the source's
// brightness, its mean the chosen colour; the belt and buckle stay as they
// are.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame {

// Player +0x1A4 (currentTunic): 0 Kokiri, 1 Goron, 2 Zora.
inline constexpr std::size_t kTunicCount = 3U;
inline constexpr std::array<const char *, kTunicCount> kTunicNames{"Kokiri", "Goron", "Zora"};
inline constexpr std::array<const char *, kTunicCount> kTunicConfigKeys{"kokiri", "goron", "zora"};

// A tunic's colour: 0xRRGGBBFF, or 0 for the game's own (as
// LinkGhostPose::Color carries it over the network).
using TunicColor = std::uint32_t;
inline constexpr TunicColor kTunicDefault = 0U;
constexpr TunicColor MakeTunicColor(std::uint32_t rgb) noexcept { return (rgb & 0xFFFFFFU) << 8U | 0xFFU; }
constexpr std::uint32_t TunicColorRgb(TunicColor color) noexcept { return color >> 8U; }
constexpr bool TunicColorCustom(TunicColor color) noexcept { return (color & 0xFFU) == 0xFFU; }

using TunicColors = std::array<TunicColor, kTunicCount>;

// The panel's palette (the N64's three first; the rest as the OoT
// randomizers name them).
struct TunicPreset {
  const char *Name;
  std::uint32_t Rgb;
};
inline constexpr std::array<TunicPreset, 20> kTunicPresets{{
    {"Kokiri green (N64)", 0x1E691BU},
    {"Goron red (N64)", 0x641400U},
    {"Zora blue (N64)", 0x003C64U},
    {"Black", 0x303030U},
    {"White", 0xF0F0FFU},
    {"Gray", 0xA0A0B0U},
    {"Purple", 0x953080U},
    {"Majora purple", 0x400040U},
    {"Pink", 0xFF90B3U},
    {"Hot pink", 0xFF69B4U},
    {"Orange", 0xE07940U},
    {"Yellow", 0xE0D860U},
    {"Gold", 0xD8B060U},
    {"Light red", 0xF87C6DU},
    {"Blood red", 0x830303U},
    {"Azure blue", 0x139ED8U},
    {"Royal blue", 0x400090U},
    {"Teal", 0x30D0B0U},
    {"Dark green", 0x002518U},
    {"Silver", 0xD0F0FFU},
}};

// Split screen: each player has colours of their own. Player 1's (and the
// only player's) are config/tunic_colors, player 2's config/tunic_colors_p2
// (same lines), worn by player 2's game from its join; the panel edits the
// colours of the player whose menu chord opened the menu.
enum class TunicPlayer : std::uint8_t { One, Two };
inline constexpr std::size_t kTunicPlayers = 2U;
inline constexpr std::array<const char *, kTunicPlayers> kTunicColorsConfigNames{"tunic_colors", "tunic_colors_p2"};
constexpr const char *TunicColorsConfigName(TunicPlayer player) noexcept {
  return kTunicColorsConfigNames[static_cast<std::size_t>(player)];
}
// The panel's player: player 2's colours while player 2's chord opened the
// menu (Fast::Oot3d::DebugMenuPlayerTwoFlag), player 1's otherwise.
constexpr TunicPlayer TunicPanelPlayer(bool openedByPlayerTwo) noexcept {
  return openedByPlayerTwo ? TunicPlayer::Two : TunicPlayer::One;
}
// Player 2's colours where the file sets none (no file, a tunic not listed or
// not readable): purple, orange and pink (palette entries), so the two Links
// never look alike by default. Player 1's are the game's.
inline constexpr TunicColors kPlayerTwoDefaultTunicColors{MakeTunicColor(0x953080U), MakeTunicColor(0xE07940U),
                                                          MakeTunicColor(0xFF90B3U)};
constexpr TunicColors TunicColorDefaults(TunicPlayer player) noexcept {
  return player == TunicPlayer::Two ? kPlayerTwoDefaultTunicColors : TunicColors{};
}

// Read by that player's game thread at each host frame, written by the panel.
inline std::array<std::atomic<TunicColor>, kTunicCount> &TunicColorSettings(TunicPlayer player) noexcept {
  static std::array<std::array<std::atomic<TunicColor>, kTunicCount>, kTunicPlayers> colors{};
  return colors[static_cast<std::size_t>(player)];
}
inline TunicColors LoadTunicColorSettings(TunicPlayer player) noexcept {
  TunicColors colors{};
  for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic)
    colors[tunic] = TunicColorSettings(player)[tunic].load(std::memory_order_relaxed);
  return colors;
}

// One line per tunic, "kokiri=RRGGBB" (hex, '#' allowed) or "kokiri=default"
// (the game's colour); a tunic not listed or not readable takes its colour in
// `unset` (the player's defaults).
TunicColors ParseTunicColors(std::string_view text, const TunicColors &unset = {});
std::string FormatTunicColors(const TunicColors &colors);
// `config` is the folder of the config/ files; no file: the player's
// defaults (TunicColorDefaults).
TunicColors ReadTunicColors(const std::filesystem::path &config, TunicPlayer player);
// Writes `player`'s file (every tunic listed, so a choice of the game's colour
// by player 2 is kept), or removes it when every tunic is the player's
// default; false if that failed.
bool SaveTunicColors(const std::filesystem::path &config, TunicPlayer player, const TunicColors &colors);
// Both players' files into TunicColorSettings (the panel, at start).
void LoadTunicColorsConfig(const std::filesystem::path &config);
// A change in the panel: `player`'s colour of `tunic`, worn at once and
// written to that player's file (the other player's colours and file are
// untouched); false if the file could not be written.
bool StoreTunicColor(const std::filesystem::path &config, TunicPlayer player, std::size_t tunic, TunicColor color);

// The colour a pose carries for the tunic `tunic` worn (a child's is the
// Kokiri tunic's: his tunic is green as the adult's Kokiri one).
constexpr TunicColor PoseTunicColor(const TunicColors &colors, std::int8_t tunic, std::uint8_t age) noexcept {
  const std::size_t index = age != 0U || tunic < 0 || static_cast<std::size_t>(tunic) >= kTunicCount
                                ? 0U
                                : static_cast<std::size_t>(tunic);
  return colors[index];
}

// ETC1 (PICA format 12; little-endian 64-bit blocks, the decoder of
// pica_texture_decode.cpp): the 16 texels of a block, texel 4 * x + y.
using Etc1Texel = std::array<std::uint8_t, 3>;
using Etc1Texels = std::array<Etc1Texel, 16>;
Etc1Texels DecodeEtc1Block(std::uint64_t block) noexcept;
// The block that decodes closest (squared error) to `texels` among the
// individual and differential modes of both splits, each half's base its
// mean colour.
std::uint64_t EncodeEtc1Block(const Etc1Texels &texels) noexcept;

// The palette texture of `tunic` (0..2) recoloured to `rgb`: `textures` are
// the palette's three textures, same size, ETC1 (`alpha` false) or ETC1A4
// (each block after its 8 alpha bytes, which are kept). Texels that differ
// between the three are the cloth: each takes rgb times its brightness over
// the cloth's mean brightness, blended in as they differ (edges); the others
// are kept. Empty if the sizes do not match whole blocks.
std::vector<std::uint8_t> RecolorTunicTexture(const std::array<std::span<const std::uint8_t>, kTunicCount> &textures,
                                              bool alpha, std::size_t tunic, std::uint32_t rgb);
// Child Link's tunic textures: the cloth is the green (green over the larger
// of red and blue, from 16 to 48), recoloured as above. Empty if not whole
// blocks.
std::vector<std::uint8_t> RecolorGreenCloth(std::span<const std::uint8_t> texture, bool alpha, std::uint32_t rgb);
// Child Link's model (childlink_v2.cmb): the textures of his tunic.
inline constexpr std::array<const char *, 2> kChildTunicTextures{"childlink_01", "childlink_00"};

} // namespace Oot3dNativeGame
