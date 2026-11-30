// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_hud.h): the HUD styling's textures. SariaUI
// styles its HUD in its Vulkan rasterizer and HUD fragment shader
// (vk_rasterizer.cpp, glsl_fs_shader_gen.cpp: heart tint and contours, the
// rupee contour, the rounded magic meter, ammo backdrops) and replaces the
// number atlas with HD digits (hd_rupee_font.cpp, hd_number_glyphs.h), all
// from tgacquin/oot3d-sariaui 40703bf5 (GPL-2.0-or-later). This port draws
// the HUD as host primitives (oot3d_n64_ui_renderer), whose backends only
// sample a texture and multiply a colour, so the same per-texel results are
// computed into textures here instead of a shader: the renderer asks for them
// by a "saria/..." semantic name (SariaHudTextureProvider, in front of the
// regular provider), the styled sprites derived from the game's own atlas
// (or a texture pack's image of it).

#include "oot3d_n64_ui_renderer.h"
#include "oot3d_saria_hud_layout.h"

#include <array>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::SariaHudTextures {

inline constexpr std::string_view kPrefix = "saria/";

// --- HD numbers (hd_rupee_font.cpp MakeRupeeAtlas) --------------------------
// num_all00 (256x128): seven rows of 12-pixel digits (row heights below),
// ':' in the eleventh cell (8 wide), and a red bank from x=128 in row 4.
inline constexpr unsigned kNumberAtlasWidth = 256U, kNumberAtlasHeight = 128U;
inline constexpr std::array<unsigned, 7> kNumberRowY{0U, 12U, 24U, 42U, 60U, 84U, 108U};
inline constexpr std::array<unsigned, 7> kNumberRowHeight{12U, 12U, 14U, 14U, 21U, 21U, 20U};
// The HD atlas keeps each glyph in its own padded cell (the outline reaches
// past the 12-pixel native cell): 22 cells a row (0-9, ':', then the red
// bank's), kNumberPad native pixels around each, kNumberScale texels a pixel.
inline constexpr unsigned kNumberCells = 22U, kNumberPad = 3U, kNumberScale = 4U;
inline constexpr unsigned kNumberCellWidth = 12U + 2U * kNumberPad;
inline constexpr unsigned NumberRowTop(unsigned row) {
  unsigned y = 0U;
  for (unsigned r = 0; r < row; ++r) y += kNumberRowHeight[r] + 2U * kNumberPad;
  return y;
}
inline constexpr unsigned kNumberHdWidth = kNumberCells * kNumberCellWidth;  // native pixels
inline constexpr unsigned kNumberHdHeight = NumberRowTop(7U);

enum class NumberVariant : std::uint8_t { Rupees, Timer, Ammo, Skulltula, Score };
// SariaUI's choice per counter (vk_rasterizer.cpp): rupees and keys thin with
// the drop shadow and outline; the timer thin, outlined, no shadow; ammo
// bold with the shadow; Skulltula tokens bold, shadowed and outlined.
struct NumberLook {
  bool Bold = false, Shadow = false, Outline = false;
};
NumberLook LookOf(NumberVariant variant, const SariaHud::Style &style);

// A native digit cell, from a quad's texel rectangle in num_all00 (top-down).
struct NumberCell {
  unsigned Row = 0U, Cell = 0U; // Cell 0..21 as in the HD atlas.
};
std::optional<NumberCell> FindNumberCell(float x, float y, float width, float height);
// The HD cell's rectangle (normalized UV) including its padding.
oot3d::ui::UiRect HdNumberCellUv(const NumberCell &cell);

// --- Semantic names ----------------------------------------------------------
enum class SpriteKind : std::uint8_t { Heart, DefenseHeart, RupeeGem };
// A styled copy of one atlas cell (`cell`, normalized top-down UV) drawn
// with `uvPerUnit` UV per canvas unit on each axis (QuantizeUvPerUnit: a
// pulsing heart reuses a few sizes), grown by SpriteGeometry.
std::string SpriteSemantic(SpriteKind kind, const oot3d::ui::UiRect &cell, float uvPerUnitX, float uvPerUnitY,
                           std::string_view base);
std::string NumberSemantic(NumberVariant variant, std::string_view base);
// The magic meter's shapes, in canvas units about the bar's centre.
enum class MeterShape : std::uint8_t { Mask, Ring, Shadow };
struct MeterShapeParameters {
  MeterShape Shape = MeterShape::Mask;
  float HalfWidth = 0.0F, HalfHeight = 0.0F, Radius = 0.0F;
  float Unit = 1.0F;      // contour thickness (canvas units)
  float Softness = 0.0F;  // ring: contour softness; shadow: feather (units)
  float ExtentX = 0.0F, ExtentY = 0.0F; // texture half extents (canvas units)
};
std::string MeterSemantic(const MeterShapeParameters &shape);
std::string OvalSemantic(float softness);

// Steps of 1/24 octave.
float QuantizeUvPerUnit(float uvPerUnit);
// The canvas units a sprite texture adds around its cell.
struct SpritePadding {
  float Left = 0.0F, Top = 0.0F; // canvas units added left of and above the cell
  float Width = 0.0F, Height = 0.0F;
};
SpritePadding SpriteGeometry(SpriteKind kind, const SariaHud::Style &style, float uvPerUnitX, float uvPerUnitY);

// --- Generators (exposed for tests) -----------------------------------------
bool BuildSprite(const oot3d::ui::UiTexturePixels &base, SpriteKind kind, const oot3d::ui::UiRect &cell,
                 float uvPerUnitX, float uvPerUnitY, const SariaHud::Style &style, oot3d::ui::UiTexturePixels &out);
bool BuildNumberAtlas(const oot3d::ui::UiTexturePixels &base, const NumberLook &look, const SariaHud::Style &style,
                      oot3d::ui::UiTexturePixels &out);
void BuildMeterShape(const MeterShapeParameters &shape, oot3d::ui::UiTexturePixels &out);
void BuildOval(float softness, oot3d::ui::UiTexturePixels &out);
// num_all00's base level as the game has it (RGBA4 in 8x8 Morton tiles) to
// RGBA8 rows.
bool DecodeNumberAtlas(std::span<const std::uint8_t> encoded, oot3d::ui::UiTexturePixels &out);
// SariaUI's HD numbers in num_all00's own layout, kNumberScale times its size
// (hd_rupee_font.cpp MakeRupeeAtlas): for the game's own number draws, which
// keep their UVs (oot3d/renderer/texture_substitution.h). An outline stays
// inside each digit's cell; cells without digits keep the native art.
bool BuildNativeLayoutNumberAtlas(const oot3d::ui::UiTexturePixels &base, const NumberLook &look,
                                  const SariaHud::Style &style, oot3d::ui::UiTexturePixels &out);
// Split screen: both games build the same HD number atlases (the same game
// art and style) at their first HUD frames, ~0.6 s of CPU each on the Switch
// (split.15: player 2's refreshes stalled 0.73 + 1.23 s after its first file
// load, as player 1's game thread does at its own). While sharing is on (the
// session turns it on with split screen) the Shared* builds keep each atlas
// (the 8 newest, shared pixels in `out.shared_rgba8`) and hand it to the
// other game, which never builds it again; a build the other game has
// started is waited for. Off: they build, as the functions above.
void ShareNumberAtlases(bool on);
bool SharedNumberAtlas(const oot3d::ui::UiTexturePixels &base, const NumberLook &look, const SariaHud::Style &style,
                       oot3d::ui::UiTexturePixels &out);
bool SharedNativeLayoutNumberAtlas(const oot3d::ui::UiTexturePixels &base, const NumberLook &look,
                                   const SariaHud::Style &style, oot3d::ui::UiTexturePixels &out);
// In front of the regular provider: "saria/..." textures are built here (their
// base resolved through `base`); everything else passes through.
//
// The HD digit atlases (BuildNumberAtlas, a few hundred ms of a desktop core
// each, more on the console) are made on a worker thread and kept by variant
// and base pixels: asked for ahead (RequestAhead, from the title screen;
// PollAhead each frame starts them once their base is there) or at their
// first Resolve. A Resolve before the worker is done hands provisional
// pixels with the game's art standing in, so the renderer holds those digits
// and asks again, and never waits: made at the HUD's first frame after a
// file load, they froze the picture for ~1.9 s (hitches.txt, LoadFreeze).
class SariaHudTextureProvider final : public oot3d::ui::UiTextureProvider {
public:
  explicit SariaHudTextureProvider(const oot3d::ui::UiTextureProvider &base) noexcept : mBase(base) {}
  void SetStyle(const SariaHud::Style &style) { mStyle = style; }
  bool Resolve(const oot3d::ui::UiTextureIdentity &identity, oot3d::ui::UiTexturePixels &pixels,
               std::string *error = nullptr) const override;
  std::uint64_t Revision() const noexcept override { return mBase.Revision(); }
  void RequestAhead(const oot3d::ui::UiTextureIdentity &identity) const override;
  // Once per frame (game thread): starts the digit atlases asked for ahead
  // whose base can be read (a texture pack's image decoded), every
  // kAheadPollInterval calls until each has started.
  void PollAhead();
  // english.8: the HUD's first frame after a file load built its styled
  // sprites and meter shapes on the game thread (~20 ms of a desktop core,
  // with the HUD textures' resolves and uploads ui prepare 58 ms + ui render
  // 40 ms). Their names come from the HUD's placed geometry, so they cannot
  // be asked for ahead; while `on` (the HUD fading in, SariaHudFadingIn) a
  // styled texture's first Resolve starts its build on a worker and holds
  // it (provisional, the renderer polls it at every call, as the digits), a
  // frame or two at the fade's first steps. Off (the HUD shown), made at
  // once as before (a new heart size or cell never blinks out).
  void SetBuildStyledOnWorkers(bool on) noexcept { mStyledOnWorkers = on; }
  // Styled textures that could not be built (drawn as nothing).
  std::uint64_t Failures() const noexcept { return mFailures; }
  // Digit atlases started on a worker, and Resolves that found theirs still
  // being made (held).
  std::uint64_t DigitBuilds() const noexcept { return mDigitBuilds; }
  std::uint64_t DigitHolds() const noexcept { return mDigitHolds; }
  // Styled textures started on a worker, and Resolves that held them.
  std::uint64_t StyledBuilds() const noexcept { return mStyledBuilds; }
  std::uint64_t StyledHolds() const noexcept { return mStyledHolds; }

  static constexpr std::uint64_t kAheadPollInterval = 15U;
  // Polls a base still standing in for a pack image is waited for before
  // the atlas is made from it anyway (~8 s at 30 FPS).
  static constexpr unsigned kAheadProvisionalPolls = 16U;

private:
  using Rgba8 = std::shared_ptr<const std::vector<std::uint8_t>>;
  struct MadeDigits {
    NumberVariant Variant = NumberVariant::Rupees;
    oot3d::ui::UiTexturePixels Base; // what it is made from (rgba8)
    std::future<Rgba8> Job;          // valid while being made
    Rgba8 Pixels;                    // once made (null: not buildable)
    bool Made = false;
  };
  struct AheadDigits {
    oot3d::ui::UiTextureIdentity Identity; // the base's
    NumberVariant Variant = NumberVariant::Rupees;
    std::uint64_t NextPoll = 0U;
    unsigned ProvisionalPolls = 0U;
    bool Started = false;
  };
  // The atlas made (or being made) for `variant` from `base`; starts it.
  MadeDigits &Digits(NumberVariant variant, const oot3d::ui::UiTexturePixels &base) const;
  // Whether it is made (a finished job collected), never waiting.
  static bool Collect(MadeDigits &made);
  using StyledJob = std::function<bool(oot3d::ui::UiTexturePixels &)>;
  struct MadeStyled {
    std::string Name;
    std::uint64_t Revision = 0U; // the base's, when started
    std::future<std::optional<oot3d::ui::UiTexturePixels>> Job; // nullopt: not buildable
  };
  // A styled texture: on a worker while mStyledOnWorkers (held), else now.
  bool BuildStyled(std::string_view name, const StyledJob &job, oot3d::ui::UiTexturePixels &pixels) const;

  const oot3d::ui::UiTextureProvider &mBase;
  SariaHud::Style mStyle{};
  mutable std::uint64_t mFailures = 0U, mDigitBuilds = 0U, mDigitHolds = 0U, mStyledBuilds = 0U, mStyledHolds = 0U;
  mutable std::vector<MadeDigits> mDigits;
  mutable std::vector<AheadDigits> mAhead;
  mutable std::vector<MadeStyled> mStyled;
  std::uint64_t mPolls = 0U;
  bool mStyledOnWorkers = false;
};

} // namespace Oot3dNativeGame::SariaHudTextures
