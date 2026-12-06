// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the in-game HUD. Ported from
// SariaUI's hud_hooks.h, hud_fade.h, screen_model_hooks.h, minimap_control.h,
// minimap_bounds.h, heart_pulse.h, atlas_seams.h and dpad_hud.h
// (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later) to the EUR code, with
// the layout of oot3d_saria_hud_layout.h.
//
// SariaUI queues the lower-screen HUD model (hearts, magic, rupees, keys,
// carrots) a second time on the upper screen and moves its fresh upload, and
// its Vulkan rasterizer then drops the triangles of each screen's other half
// (HUD::KeepTriangle). This port has no such filter: the Single Screen
// (TopScreen) compositor already draws the HUD on the upper screen as host
// primitives, so SariaUI's placement is applied there instead:
//  - the same native quads (PauseTouchButtons' renderer at 0x0050AF34+4) and
//    the native rupee and key counters are copied to host primitives and
//    moved with SariaUI's own per-element math (SariaHudQuads, its Quads);
//  - the Single Screen button circles, item icons, labels and counts are
//    moved and sized onto SariaUI's button diamond, and its D-pad (our
//    custom_ui01 cross and icons, at Single Screen's size) is moved into
//    SariaUI's D-pad corner (RelocateSariaHudControls);
//  - the guest-drawn parts keep SariaUI's guest edits: the A/B/arrows/clock
//    atlas at the Single Screen hook 0x0042B884 (its HUD site 1), the
//    minimap, timer, minigame, Shard of Agony and targeting models through
//    the draw's fresh view matrix (its screen_model_hooks site, 0x003FB918,
//    hooked at its block start 0x003FB910), and the loading icon's rectangle
//    (its HUD site 5, EUR 0x0041F29C, hooked at its block start 0x0041F280).
// Also ported: the renderer styling (oot3d_saria_hud_style.h and
// oot3d_saria_hud_textures.h: magic meter, heart and rupee contours, HD
// numbers, ammo backdrops, carrot animation, the Lens pulse), its own
// button bubbles (oot3d_saria_hud_buttons.h, guest UI meshes; B's sword is
// Single Screen's host copy, RelocateSariaHudControls),
// hud_return.h (one return envelope after menus) and minimap_control.h's
// instrument fade. Hooks, all existing block starts:
//  - 0x0042B9F4 the HUD draw's entry: its own bubbles (SariaUI draws them
//    at its HUD site 4, the pass draw), by native calls returning here;
//  - 0x003FB9AC / 0x003FBA10 a UI model draw's entry and the return of its
//    material upload (its site 8 at 0x003FBA04 writes the fresh stack copy):
//    the model's material alpha is set for the upload and put back after;
//  - 0x0042B9F4 the HUD draw's entry (its minimap fade site 2 at 0x0042B9F8),
//    0x0042BB28 its map gate (fade site 0, the same pc) and 0x00441F28 the
//    map submission's entry (fade site 1 at 0x00441F44 is past its loading
//    gate, re-checked here): the map kept for the ocarina's exit fade.
// SariaUI hides the Shard of Agony while rumble is on; that is
// oot3d_saria_rumble.h's call.

#include "oot3d_saria_hud_buttons.h"
#include "oot3d_saria_hud_layout.h"
#include "oot3d_saria_hud_style.h"
#include "oot3d_saria_rumble.h"
#include "oot3d_ui/ui_contract_types.h"
#include "oot3d_ui/ui_primitives.h"
#include "oot3d/renderer/texture_substitution.h"
#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

// Hook pcs (EUR). The A atlas uses the Single Screen hook at 0x0042B884.
inline constexpr std::uint32_t kSariaHudModelViewPc = 0x003FB910U;   // ldr r0, [r4, #0x354]
inline constexpr std::uint32_t kSariaHudLoadingIconPc = 0x0041F280U; // ldr r0, [r4, #0xc]
inline constexpr std::uint32_t kSariaHudActionPc = 0x0042B884U;      // ldr r0, [r4, #0x18]
inline constexpr std::uint32_t kSariaHudMaterialPc = 0x003FB9ACU;    // push {r4-r9, lr}
inline constexpr std::uint32_t kSariaHudMaterialEndPc = 0x003FBA10U; // mov r5, #0
inline constexpr std::uint32_t kSariaHudEntryPc = 0x0042B9F4U;       // push {r4-r10, lr}
inline constexpr std::uint32_t kSariaHudMapGatePc = 0x0042BB28U;     // ldr r6, [pc, #0x3e4]
inline constexpr std::uint32_t kSariaHudMapGateSkipPc = 0x0042BBB8U;
inline constexpr std::uint32_t kSariaHudMapGateLiteral = 0x0042BF14U;
inline constexpr std::uint32_t kSariaHudMapSubmitPc = 0x00441F28U;   // push {r4, lr}
inline constexpr std::array<std::uint32_t, 7> kSariaHudHookPcs{
    kSariaHudModelViewPc, kSariaHudLoadingIconPc, kSariaHudMaterialPc,
    kSariaHudMaterialEndPc, kSariaHudEntryPc, kSariaHudMapGatePc, kSariaHudMapSubmitPc};

constexpr bool IsSariaHudHookPc(std::uint32_t pc) noexcept {
  return std::find(kSariaHudHookPcs.begin(), kSariaHudHookPcs.end(), pc) != kSariaHudHookPcs.end();
}

namespace SariaHudGuest {
inline constexpr std::uint32_t kMain = 0x0050AF34U;   // PauseTouchButtons: the lower-screen HUD
inline constexpr std::uint32_t kAction = 0x004FC648U; // the upper-screen A/B atlas and its numbers
inline constexpr std::uint32_t kUi = 0x005043D4U;
inline constexpr std::uint32_t kQueue = 0x005C0BA8U;
inline constexpr std::uint32_t kSave = 0x00587958U;
inline constexpr std::uint32_t kMinimap = 0x004FDA6CU;
inline constexpr std::uint32_t kModelVtable = 0x004EBD60U;
inline constexpr std::uint32_t kLoadingVtable = 0x004ED274U;
inline constexpr std::uint32_t kOcarina = 0x005093E4U;  // the ocarina/song controller (+0x14 state)
inline constexpr std::uint32_t kSaveMenu = 0x0050A508U; // the save prompt (+0x28 state)
inline constexpr std::uint32_t kDismountAction = 0x004C502CU;
} // namespace SariaHudGuest

struct SariaHudCodeWord {
  std::uint32_t Address;
  std::uint32_t Word;
};

// The EUR words the HUD assumes (SariaUI's HUD, ScreenModels, HUDFade,
// HeartPulse, HUDReturn, MinimapControl and CarrotAnimation CodeMatches,
// translated with tools/oot3d/sariaui/usa_to_eur_map.py).
inline constexpr std::array<SariaHudCodeWord, 60> kSariaHudCode{{
    {0x0042B884U, 0xE5940018U}, // A atlas: ldr r0, [r4, #0x18]
    {0x0042B888U, 0xE5900010U},
    {0x0041F280U, 0xE594000CU}, // loading icon: ldr r0, [r4, #0xc]
    {0x0041F284U, 0xE3A03009U},
    {0x0041F29CU, 0xE28D3044U}, // add r3, sp, #0x44 (its rectangle)
    {0x0041F2A0U, 0xE1A01006U},
    {0x0041F2A4U, 0xEBFB9CC9U}, // bl 0x003065D0
    {0x003FB910U, 0xE5940354U}, // model draw: ldr r0, [r4, #0x354]
    {0x003FB914U, 0xE28D1020U}, // add r1, sp, #0x20 (the view)
    {0x003FB918U, 0xE280200CU},
    {0x003FB91CU, 0xE28D0020U},
    {0x0046B084U, 0x0050AF34U}, // literals: PauseTouchButtons, the A atlas owner,
    {0x0042B9E0U, 0x004FC648U}, // the loading icon class, the model draw,
    {0x0041A374U, 0x004ED274U}, // the minimap owner
    {0x004EBD6CU, 0x003F9680U},
    {0x00441F90U, 0x004FDA6CU},
    {0x002D3F2CU, 0xE92D43F0U}, // HUDFade: the fullscreen cover pool,
    {0x002D3F84U, 0xE59140F4U},
    {0x002D3FFCU, 0xE28400F0U},
    {0x002D4004U, 0xE880100EU},
    {0x00333A00U, 0xE3510006U},
    {0x003008D4U, 0x005C0BA8U},
    {0x003FB9FCU, 0xED8D0A0EU},
    {0x0041EC1CU, 0x005043D4U},
    {0x0041E98CU, 0xE585400CU},
    {0x0041DF00U, 0xE5D00100U},
    {0x0041DF08U, 0x05D60101U},
    {0x0042EA24U, 0x0050AF34U},
    {0x0042EA4CU, 0x00007F12U},
    {0x002E2E80U, 0xE5D00025U},
    {0x002E2EF4U, 0xE5D40F12U},
    {0x002E2F20U, 0xE5DA002DU},
    {0x0042B87CU, 0xE5940018U},
    {0x0042BC48U, 0xE5970020U},
    {0x002FC3E4U, 0xE5900018U},
    {0x004228DCU, 0xE3A01003U},
    {0x004228E4U, 0xE3A01004U},
    {0x004228D4U, 0xE3A01005U},
    {0x004444FCU, 0xEBFA8AF4U}, // HeartPulse: the active heart's 12-unit rectangle
    {0x00444560U, 0x0050AF34U},
    {0x0044453CU, 0x41400000U},
    {0x00425F14U, 0x005093E4U}, // HUDReturn: the ocarina controller,
    {0x004267C0U, 0x005093E4U},
    {0x002E9754U, 0x0050A508U}, // the save prompt
    {0x0042BB28U, 0xE59F63E4U}, // minimap fade: the HUD's map gate,
    {0x0042BB2CU, 0xE5D60F38U},
    {0x0042BBB8U, 0xE1A00005U},
    {0x00441F28U, 0xE92D4010U}, // the map submission,
    {0x00441F2CU, 0xE59F405CU},
    {0x00441F30U, 0xE5940060U},
    {0x0042B9F4U, 0xE92D47F0U}, // the HUD draw's entry
    {0x0042B9F8U, 0xE1A05000U},
    {0x003FB9ACU, 0xE92D43F0U}, // material: the model draw's entry,
    {0x003FB9B8U, 0xE5901354U},
    {0x003FB9BCU, 0xE28100F0U}, // its colour from model+0xF0,
    {0x003FBA0CU, 0xEBFC6392U}, // the upload and its return
    {0x003FBA10U, 0xE3A05000U},
    {0x004C502CU, 0xE92D41F0U}, // CarrotAnimation: the dismount action
    {0x004C5114U, 0xE3C00502U},
    {0x0042BF14U, 0x005C1878U},
}};
// Every entry written (a missing one would be {0, 0}, never matching).
static_assert(std::none_of(kSariaHudCode.begin(), kSariaHudCode.end(),
                           [](const SariaHudCodeWord &w) { return w.Address == 0U; }));

namespace SariaHudDetail {

using U32 = std::uint32_t;
using namespace SariaHudGuest;

inline bool Pointer(U32 address, U32 bytes) {
  return address >= 0x00100000U && (address & 3U) == 0U && address <= 0x3FFFFFFFU - bytes;
}

template <typename M> std::optional<U32> Read(M &m, U32 address) {
  U32 value = 0U;
  if (!m.Read32(address, &value)) return std::nullopt;
  return value;
}

template <typename M, std::size_t N> bool ReadFloats(M &m, U32 address, std::array<float, N> &values) {
  if (!Pointer(address, static_cast<U32>(N * 4U))) return false;
  // Reuse the memory's multi-word path: one page/permission check, with the
  // same ordered word loads. Trapped or page-crossing ranges still use the
  // checked reads below, including their deferred-read and fault behavior.
  if constexpr (requires { m.ReadWordsFast(address, static_cast<U32 *>(nullptr), U32{N}); }) {
    std::array<U32, N> words;
    if (m.ReadWordsFast(address, words.data(), static_cast<U32>(N))) {
      for (std::size_t i = 0; i < N; ++i) {
        values[i] = std::bit_cast<float>(words[i]);
        if (!std::isfinite(values[i]) || std::abs(values[i]) > 100000.0F) return false;
      }
      return true;
    }
  }
  for (std::size_t i = 0; i < N; ++i) {
    const auto word = Read(m, address + static_cast<U32>(i * 4U));
    if (!word) return false;
    values[i] = std::bit_cast<float>(*word);
    if (!std::isfinite(values[i]) || std::abs(values[i]) > 100000.0F) return false;
  }
  return true;
}

template <typename M> bool Is(M &m, U32 address, U32 expected) { return Read(m, address) == expected; }

// Action+0x48 (0x00444544): 1..4 minigame HUDs, 5 riding Epona.
template <typename M> U32 ActionMode(M &m) { return Read(m, kAction + 0x48U).value_or(0U); }
template <typename M> bool MinigameActive(M &m) { return ActionMode(m) == 4U; }
template <typename M> bool UsesBLayout(M &m) {
  const U32 mode = ActionMode(m);
  return mode >= 1U && mode <= 5U;
}

template <typename M> std::optional<SariaHud::Element> AuxiliaryModel(M &m, U32 model) {
  if (!Pointer(model, 0x1E4U) || !Is(m, model, kModelVtable)) return std::nullopt;
  if (Is(m, kAction + 0x78U, model)) return SariaHud::TargetIndicator;
  if (Is(m, kAction + 0x80U, model) || Is(m, kAction + 0x88U, model)) return SariaHud::ShardAgony;
  return std::nullopt;
}

// The upper-screen timer, minigame and auxiliary models, by ownership.
template <typename M> std::optional<SariaHud::Element> ExtraHudModel(M &m, U32 model) {
  if (!Pointer(model, 0x1E4U) || !Is(m, model, kModelVtable)) return std::nullopt;
  const auto number = [&](U32 owner) { return Pointer(owner, 0x14U) && Is(m, owner + 0x10U, model); };
  if (const auto auxiliary = AuxiliaryModel(m, model)) return auxiliary;
  if (number(Read(m, kAction + 0x2CU).value_or(0U))) return SariaHud::Timer;
  if (number(Read(m, kAction + 0x30U).value_or(0U))) return SariaHud::Minigame;
  const U32 owner = Read(m, kAction + 0x40U).value_or(0U);
  if (!Pointer(owner, 0x534U)) return std::nullopt;
  if (Is(m, owner + 8U, model)) return SariaHud::Minigame;
  const U32 kind = Read(m, owner + 0x428U).value_or(0xFFFFFFFFU);
  if (kind < 2U) {
    const U32 count = Read(m, owner + 0x224U).value_or(0U);
    if (count > 64U) return std::nullopt;
    for (U32 i = 0; i < count; ++i)
      if (number(Read(m, owner + 0xCU + i * 4U).value_or(0U))) return SariaHud::Minigame;
  } else if (kind == 2U || kind == 3U || kind == 5U || kind == 6U) {
    if (number(Read(m, owner + 0xCU).value_or(0U))) return SariaHud::Minigame;
  }
  return std::nullopt;
}

// Ordinary horseback (5) keeps the regular B; minigames may move it.
template <typename M> SariaHud::ButtonEntry SpecialBButton(M &m, const SariaHud::ButtonLayout &buttons) {
  auto button = buttons.Buttons[SariaHud::B];
  const U32 mode = ActionMode(m);
  if (mode >= 1U && mode <= 4U && std::isfinite(buttons.MinigameBX))
    button.Placement.X += std::clamp(buttons.MinigameBX, -100.0F, 100.0F);
  return button;
}

// --- minimap_bounds.h: the map texture's visible edge ---------------------

struct TextureBounds {
  float Left = 0.0F, Bottom = 0.0F, Right = 0.0F, Top = 0.0F; // Normalised.
  bool operator==(const TextureBounds &) const = default;
};
using AlphaBlocks = std::array<std::uint64_t, 1024>;

inline std::optional<TextureBounds> VisibleBounds(const AlphaBlocks &alpha, TextureBounds crop) {
  const int x0 = std::max(0, static_cast<int>(std::floor(crop.Left * 128.0F)));
  const int y0 = std::max(0, static_cast<int>(std::floor((1.0F - crop.Top) * 128.0F)));
  const int x1 = std::min(128, static_cast<int>(std::ceil(crop.Right * 128.0F)));
  const int y1 = std::min(128, static_cast<int>(std::ceil((1.0F - crop.Bottom) * 128.0F)));
  int left = 128, bottom = 128, right = 0, top = 0;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) {
      const unsigned block = static_cast<unsigned>(((y / 8) * 16 + x / 8) * 4 + (y % 8) / 4 * 2 + (x % 8) / 4);
      if (((alpha[block] >> (4 * (4 * (x % 4) + y % 4))) & 15U) == 0U) continue;
      left = std::min(left, x);
      bottom = std::min(bottom, y);
      right = std::max(right, x + 1);
      top = std::max(top, y + 1);
    }
  if (right <= left || top <= bottom) return std::nullopt;
  // PICA samples row height-1-t: row zero of the encoding is the map's top.
  return TextureBounds{std::max(crop.Left, static_cast<float>(left) / 128.0F),
                       std::max(crop.Bottom, 1.0F - static_cast<float>(top) / 128.0F),
                       std::min(crop.Right, static_cast<float>(right) / 128.0F),
                       std::min(crop.Top, 1.0F - static_cast<float>(bottom) / 128.0F)};
}

inline unsigned RgbaTexel(std::span<const U32> data, unsigned x, unsigned y) {
  const unsigned morton = (x & 1U) | ((y & 1U) << 1) | ((x & 2U) << 1) | ((y & 2U) << 2) | ((x & 4U) << 2) |
                          ((y & 4U) << 3);
  const unsigned pixel = ((y / 8U) * 16U + x / 8U) * 64U + morton;
  return (data[pixel / 2U] >> (16U * (pixel % 2U))) & 0xFFFFU;
}

// A lone opaque red texel in a corner (mizusin_03_b1) is not artwork.
inline bool IsCornerMarker(std::span<const U32> data, unsigned x, unsigned y) {
  if ((x != 0U && x != 127U) || (y != 0U && y != 127U) || RgbaTexel(data, x, y) != 0xF00FU) return false;
  const unsigned nx = x == 0U ? 1U : 126U, ny = y == 0U ? 1U : 126U;
  return (RgbaTexel(data, nx, y) & 15U) == 0U && (RgbaTexel(data, x, ny) & 15U) == 0U &&
         (RgbaTexel(data, nx, ny) & 15U) == 0U;
}

// RGBA4 (Morton order within each 8x8 tile) to ETC1A4's alpha blocks.
inline AlphaBlocks RgbaAlpha(std::span<const U32> data) {
  AlphaBlocks alpha{};
  for (unsigned tile = 0; tile < 256U; ++tile)
    for (unsigned y = 0; y < 8U; ++y)
      for (unsigned x = 0; x < 8U; ++x) {
        if (IsCornerMarker(data, (tile % 16U) * 8U + x, (tile / 16U) * 8U + y)) continue;
        const unsigned morton =
            (x & 1U) | ((y & 1U) << 1) | ((x & 2U) << 1) | ((y & 2U) << 2) | ((x & 4U) << 2) | ((y & 4U) << 3);
        const unsigned pixel = tile * 64U + morton;
        const std::uint64_t a = (data[pixel / 2U] >> (16U * (pixel % 2U))) & 15U;
        alpha[tile * 4U + (y / 4U) * 2U + x / 4U] |= a << (4U * (4U * (x % 4U) + y % 4U));
      }
  return alpha;
}

// The visible corner given the UV->screen mapping of the quad.
inline std::optional<std::array<float, 2>> VisibleCorner(const std::array<float, 8> &xy,
                                                         const std::array<float, 8> &uv, TextureBounds bounds) {
  const float du1 = uv[2] - uv[0], dv1 = uv[3] - uv[1], du2 = uv[4] - uv[0], dv2 = uv[5] - uv[1];
  const float det = du1 * dv2 - du2 * dv1;
  if (!std::isfinite(det) || std::abs(det) < 1e-6F) return std::nullopt;
  const auto point = [&](float u, float v) {
    const float a = ((u - uv[0]) * dv2 - (v - uv[1]) * du2) / det;
    const float b = (du1 * (v - uv[1]) - dv1 * (u - uv[0])) / det;
    return std::array<float, 2>{xy[0] + a * (xy[2] - xy[0]) + b * (xy[4] - xy[0]),
                                xy[1] + a * (xy[3] - xy[1]) + b * (xy[5] - xy[1])};
  };
  const auto fourth = point(uv[6], uv[7]);
  if (std::abs(fourth[0] - xy[6]) > 0.01F || std::abs(fourth[1] - xy[7]) > 0.01F) return std::nullopt;
  std::array<float, 2> corner{-1e6F, -1e6F};
  for (const float u : {bounds.Left, bounds.Right})
    for (const float v : {bounds.Bottom, bounds.Top}) {
      const auto p = point(u, v);
      if (!std::isfinite(p[0]) || !std::isfinite(p[1])) return std::nullopt;
      corner[0] = std::max(corner[0], p[0]);
      corner[1] = std::max(corner[1], p[1]);
    }
  return corner;
}

struct Placement {
  float X = 0.0F, Y = 0.0F, Scale = 1.0F, AnchorX = 40.0F, AnchorY = 204.0F;
};

// --- hud_hooks.h Quads: one element's quads, about its anchor --------------

struct QuadTransform {
  SariaHud::Pose Pose{};
  float AnchorX = 0.0F, AnchorY = 0.0F, NativeWidth = 400.0F, Spacing = 0.0F;
  std::array<float, 2> Adjustment{};
  float MaxScale = 3.0F;
};

inline bool UsablePose(const QuadTransform &t) {
  const auto &p = t.Pose;
  return std::isfinite(p.Scale) && p.Scale >= 0.1F && p.Scale <= t.MaxScale && std::isfinite(p.X) &&
         std::isfinite(p.Y) && std::abs(p.X) <= 480.0F && std::abs(p.Y) <= 360.0F;
}

enum class QuadFate : std::uint8_t { Moved, Untouched, Hidden };

// v: four XYZ vertices. `column` is the quad's index within its element.
inline QuadFate MoveQuad(std::array<float, 12> &v, unsigned column, const QuadTransform &t) {
  const float minX = std::min({v[0], v[3], v[6], v[9]}), maxX = std::max({v[0], v[3], v[6], v[9]});
  const float minY = std::min({v[1], v[4], v[7], v[10]}), maxY = std::max({v[1], v[4], v[7], v[10]});
  // A point is an unused sprite. A line is routed: the game's A flip
  // (0x0042B1B8 step 2) draws the circle 0 units tall, and left at its
  // native place the 60 FPS in-between frames blended it from and back to
  // there (SariaUI routes its empty magic fill for the same reason).
  if (minX == maxX && minY == maxY) return QuadFate::Untouched;
  // Native hidden sprites are parked beyond their source screen.
  if (minX >= t.NativeWidth || minY >= 240.0F || maxX <= 0.0F || maxY <= 0.0F) return QuadFate::Hidden;
  const auto &p = t.Pose;
  for (unsigned i = 0; i < 12U; i += 3U) {
    v[i] = t.AnchorX + (v[i] - t.AnchorX + static_cast<float>(column % 10U) * t.Spacing) * p.Scale + p.X +
           t.Adjustment[0];
    v[i + 1] = t.AnchorY + (v[i + 1] - t.AnchorY) * p.Scale + p.Y + t.Adjustment[1];
  }
  return QuadFate::Moved;
}

// SariaUI's Quads on a guest upload (helper+0x10): hidden quads collapse.
template <typename M>
void Quads(M &m, U32 helper, unsigned first, unsigned count, const QuadTransform &t) {
  if (!UsablePose(t) || !Pointer(helper, 0x20U)) return;
  const auto total = Read(m, helper);
  const auto vertices = Read(m, helper + 0x10U);
  if (!total || *total > 256U || first > *total || count > *total - first || !vertices ||
      !Pointer(*vertices, *total * 48U))
    return;
  for (unsigned q = first; q < first + count; ++q) {
    const U32 address = *vertices + q * 48U;
    std::array<float, 12> v{};
    if (!ReadFloats(m, address, v)) continue;
    const auto fate = MoveQuad(v, q - first, t);
    if (fate == QuadFate::Untouched) continue;
    if (fate == QuadFate::Hidden)
      for (unsigned i = 3; i < 12U; i += 3U) v[i] = v[0], v[i + 1] = v[1];
    for (unsigned i = 0; i < 12U; i += 3U) {
      m.Write32(address + i * 4U, std::bit_cast<U32>(v[i]));
      m.Write32(address + (i + 1U) * 4U, std::bit_cast<U32>(v[i + 1]));
    }
  }
}

// Collapses fresh upload positions; sources stay native.
template <typename M> void HideQuads(M &m, U32 helper, unsigned first, unsigned count) {
  const auto total = Read(m, helper);
  const U32 vertices = Read(m, helper + 0x10U).value_or(0U);
  if (!total || *total > 256U || first > *total || count > *total - first || !Pointer(vertices, *total * 48U))
    return;
  for (unsigned q = first; q < first + count; ++q) {
    std::array<float, 12> v{};
    if (!ReadFloats(m, vertices + q * 48U, v)) continue;
    for (unsigned i = 1; i < 4U; ++i)
      for (unsigned c = 0; c < 2U; ++c) m.Write32(vertices + q * 48U + i * 12U + c * 4U, std::bit_cast<U32>(v[c]));
  }
}

// Scales one fresh upload quad about its own centre (both axes). Parked
// (hidden) and degenerate quads stay as they are.
template <typename M> void ScaleQuad(M &m, U32 helper, unsigned quad, float factor) {
  const auto total = Read(m, helper);
  const U32 vertices = Read(m, helper + 0x10U).value_or(0U);
  if (!total || *total > 256U || quad >= *total || !Pointer(vertices, *total * 48U)) return;
  const U32 address = vertices + quad * 48U;
  std::array<float, 12> v{};
  if (!ReadFloats(m, address, v)) return;
  const float minX = std::min({v[0], v[3], v[6], v[9]}), maxX = std::max({v[0], v[3], v[6], v[9]});
  const float minY = std::min({v[1], v[4], v[7], v[10]}), maxY = std::max({v[1], v[4], v[7], v[10]});
  if (!(maxX > minX) || minX >= 400.0F || minY >= 240.0F || maxX <= 0.0F || maxY <= 0.0F) return;
  const float cx = (minX + maxX) * 0.5F, cy = (minY + maxY) * 0.5F;
  for (unsigned i = 0; i < 12U; i += 3U) {
    m.Write32(address + i * 4U, std::bit_cast<U32>(cx + (v[i] - cx) * factor));
    m.Write32(address + (i + 1U) * 4U, std::bit_cast<U32>(cy + (v[i + 1] - cy) * factor));
  }
}

inline oot3d::ui::UiRect HostUv(const std::array<float, 8> &uv) {
  // Native UI geometry stores V bottom-up; host atlases are top-down.
  return {uv[0], 1.0F - uv[1], uv[2] - uv[0], uv[1] - uv[5]};
}

} // namespace SariaHudDetail

// The textures of the copied native quads.
struct SariaHudAtlases {
  oot3d::ui::UiTextureIdentity HudAtlas;     // menu_top_parts00 (PauseTopPage)
  oot3d::ui::UiTextureIdentity NumberGlyphs; // the native digit atlas
};

// The Single Screen compositor's anchors, in its 400x240 canvas before its
// HUD scale: the X, Y, Item I and Item II lanes (32-unit circles), B, the
// D-pad cross (28) and its up, down, left and right icons (14).
struct SariaHudControlAnchor {
  float SourceX = 0.0F, SourceY = 0.0F, SourceSize = 1.0F;
  float TargetX = 0.0F, TargetY = 0.0F, TargetSize = 1.0F;
  bool Hidden = false;
};
enum SariaHudControl : unsigned {
  SariaLaneX, SariaLaneY, SariaLaneI, SariaLaneII, SariaLaneB, SariaDpadCross, SariaDpadUp, SariaDpadDown,
  SariaDpadLeft, SariaDpadRight, SariaHudControlCount
};
using SariaHudControlAnchors = std::array<SariaHudControlAnchor, SariaHudControlCount>;

// Our D-pad keeps Single Screen's on-screen size: the cross (28) and icons
// (14) at its HUD scale, both canvases being 3 pixels a unit at 720p. The
// player's D-pad and overall scale (config/saria_hud.ini) apply on top, as
// SariaUI's group scale over its default. The group keeps the top-left
// corner of SariaUI's own (its icon slots 20 out, 20 wide), so it grows away
// from the screen edge and the magic meter.
inline constexpr float kSingleScreenDpadX = 30.5F, kSingleScreenDpadY = 67.0F;
inline constexpr float kSingleScreenDpadCross = 28.0F, kSingleScreenDpadIcon = 14.0F;
// Ours: up, down, left, right.
inline constexpr std::array<std::array<float, 2>, 4> kSingleScreenDpadIcons{
    {{30.0F, 45.0F}, {29.0F, 90.0F}, {9.0F, 67.0F}, {51.0F, 67.0F}}};
inline constexpr float kSingleScreenDpadLeft =
    kSingleScreenDpadX - kSingleScreenDpadIcons[2][0] + kSingleScreenDpadIcon * 0.5F;
inline constexpr float kSingleScreenDpadTop =
    kSingleScreenDpadY - kSingleScreenDpadIcons[0][1] + kSingleScreenDpadIcon * 0.5F;
inline constexpr float kSariaDpadExtent = 30.0F;

// Our D-pad's five anchors (SariaDpadCross..SariaDpadRight) in SariaUI's
// D-pad corner. `scale`: Single Screen's HUD scale, in the target canvas's
// units (a canvas drawn at half height, such as a split-screen half, passes
// twice the scale to keep the same pixel size).
inline void PlaceSariaDpadAnchors(SariaHudControlAnchors &anchors, const SariaHud::DpadLayout &dpad, float scale) {
  using namespace SariaHud;
  const auto &g = dpad.Group;
  const float base = Resolve().Dpad.Group.ScaleX;
  const float sx = scale * g.ScaleX / base, sy = scale * g.ScaleY / base;
  const float cx = kDpadCenterX + g.X - kSariaDpadExtent * g.ScaleX + kSingleScreenDpadLeft * sx;
  const float cy = kDpadCenterY + g.Y - kSariaDpadExtent * g.ScaleY + kSingleScreenDpadTop * sy;
  anchors[SariaDpadCross] = {kSingleScreenDpadX, kSingleScreenDpadY, kSingleScreenDpadCross, cx, cy,
                             kSingleScreenDpadCross * sx, !dpad.Enabled};
  // SariaUI's icon slots: up, right, left, down.
  constexpr std::array<unsigned, 4> kSlotIcons{0U, 3U, 2U, 1U};
  for (unsigned d = 0; d < 4U; ++d) {
    const auto &icon = dpad.Icons[kSlotIcons[d]];
    const auto &source = kSingleScreenDpadIcons[d];
    anchors[SariaDpadUp + d] = {source[0], source[1], kSingleScreenDpadIcon,
                                cx + (source[0] - kSingleScreenDpadX) * sx + icon.X * g.ScaleX,
                                cy + (source[1] - kSingleScreenDpadY) * sy + icon.Y * g.ScaleY,
                                kSingleScreenDpadIcon * sx * icon.ScaleX, !dpad.Enabled};
  }
}

inline SariaHudControlAnchors BuildSariaHudControlAnchors(const SariaHud::Resolved &layout,
                                                         float singleScreenHudScale) {
  using namespace SariaHud;
  SariaHudControlAnchors anchors{};
  const auto &buttons = layout.Buttons;
  const auto pivot = ItemPivot(buttons);
  constexpr std::array<std::array<float, 2>, 4> kLanes{{{358.0F, 20.0F}, {334.0F, 44.0F}, {382.0F, 44.0F},
                                                        {358.0F, 68.0F}}};
  constexpr std::array<Button, 4> kLaneButtons{X, Y, I, II};
  for (unsigned lane = 0; lane < 4U; ++lane) {
    const auto button = kLaneButtons[lane];
    const auto pose = ItemPose(buttons, button, pivot);
    anchors[lane] = {kLanes[lane][0], kLanes[lane][1], 32.0F, pose.X, pose.Y, BubbleWidth(button) * pose.Scale,
                     !buttons.ShowItems || !buttons.Buttons[button].Enabled};
  }
  const auto &b = buttons.Buttons[B];
  anchors[SariaLaneB] = {248.0F, 24.0F, 32.0F, b.Placement.X, b.Placement.Y, BubbleWidth(B) * b.Placement.Scale,
                         !b.Enabled};
  PlaceSariaDpadAnchors(anchors, layout.Dpad, singleScreenHudScale);
  return anchors;
}

// One primitive moved with an anchor: its offset from the anchor's centre
// kept in proportion to the anchor's size.
inline void MoveWithSariaAnchor(oot3d::ui::UiPrimitive &p, const SariaHudControlAnchor &anchor) {
  auto &d = p.destination;
  const float f = anchor.TargetSize / anchor.SourceSize;
  d = {anchor.TargetX + (d.x - anchor.SourceX) * f, anchor.TargetY + (d.y - anchor.SourceY) * f, d.width * f,
       d.height * f};
}

// Single Screen's copy of B's sword (AppendTopScreenNativeTouchCopies: the
// lower-screen HUD's quad 35, menu_top_parts00 through the UI renderer, so
// the texture pack's or TopScreen's HD image).
inline constexpr std::uint32_t kSariaTouchCopyOwner = 0x005D4A8CU, kSariaSwordQuad = 35U;
inline bool IsSariaSwordCopy(const oot3d::ui::UiPrimitive &p) noexcept {
  return p.owner_address == kSariaTouchCopyOwner && p.source_quad == kSariaSwordQuad &&
         p.role == oot3d::ui::UiPrimitiveRole::TouchControl;
}

// Moves each Single Screen control primitive with the nearest anchor, keeping
// its offset from the anchor's centre in proportion to the anchor's size.
// `guestBubbles`: SariaUI's own bubbles are drawn by the game and its letters
// after the icons (oot3d_saria_hud_buttons.h), so of the button lanes only
// the item icons, ammo counts and B's sword stay; the sword fitted into
// `sword` (SariaHudButtons::ItemPlace: centre x, y and size; hidden without
// one), as SariaUI's hud_buttons.h IconQuad fits it.
inline void RelocateSariaHudControls(std::span<oot3d::ui::UiPrimitive> primitives,
                                     const SariaHudControlAnchors &anchors, bool guestBubbles = false,
                                     const std::optional<std::array<float, 3>> &sword = std::nullopt) {
  constexpr std::string_view kItemIcons = "oot3d/native/pause_shared/item_icons";
  constexpr std::string_view kNumbers = "oot3d/native/pause_shared/number_glyphs";
  for (auto &p : primitives) {
    auto &d = p.destination;
    const float x = d.x + d.width * 0.5F, y = d.y + d.height * 0.5F;
    const SariaHudControlAnchor *nearest = nullptr;
    float best = 40.0F * 40.0F;
    for (const auto &anchor : anchors) {
      const float dx = x - anchor.SourceX, dy = y - anchor.SourceY, distance = dx * dx + dy * dy;
      if (distance < best) best = distance, nearest = &anchor;
    }
    if (nearest == nullptr) continue;
    const bool lane = nearest <= &anchors[SariaLaneB];
    const std::string_view texture = p.texture.semantic_name;
    if (!nearest->Hidden && guestBubbles && sword && IsSariaSwordCopy(p)) {
      const float extent = std::max(std::abs(d.width), std::abs(d.height));
      if (extent > 0.0F) {
        const float f = (*sword)[2] / extent;
        d = {(*sword)[0] - d.width * f * 0.5F, (*sword)[1] - d.height * f * 0.5F, d.width * f, d.height * f};
        continue;
      }
    }
    if (nearest->Hidden || (guestBubbles && lane && texture != kItemIcons && texture != kNumbers)) {
      p.visible = false;
      continue;
    }
    MoveWithSariaAnchor(p, *nearest);
  }
}

// A sideways Joy-Con's SL and SR on SariaUI's buttons: its half has no R/L
// (item I/II) bubbles (SariaHudRuntime::SetShoulderItemsShown), and the
// shift layer's D-pad left and right (AppendTopScreenShiftDpadSides with
// TopScreenShiftSideSize::FaceItem, each centred on `sources[side]` in Single
// Screen's canvas, its ammo with it) take their places as the rail runs held
// sideways (SL the left shoulder): SL R's (item I, below X), SR L's (item II,
// right of X). Moved with the lanes, so icon and count are the size of an
// item and its count in X's or Y's circle at any HUD scale and keep within
// the bubble they replace. `middleX`: Single Screen's split between the two
// sides. Hidden with the face buttons (a minigame, items off).
inline void PlaceSariaShiftSides(std::span<oot3d::ui::UiPrimitive> sides,
                                 const std::array<std::array<float, 2>, 2> &sources, float middleX,
                                 const SariaHudControlAnchors &anchors) {
  const bool faces = !anchors[SariaLaneX].Hidden || !anchors[SariaLaneY].Hidden;
  for (auto &p : sides) {
    auto &d = p.destination;
    const unsigned side = d.x + d.width * 0.5F < middleX ? 0U : 1U;
    if (!faces) {
      p.visible = false;
      continue;
    }
    const auto &to = anchors[side == 0U ? SariaLaneI : SariaLaneII];
    const float f = to.TargetSize / to.SourceSize;
    d = {to.TargetX + (d.x - sources[side][0]) * f, to.TargetY + (d.y - sources[side][1]) * f, d.width * f,
         d.height * f};
  }
}

// dpad_hud.h: a 1.2-second Navi call pulse between 30% and full opacity.
inline float SariaNaviOpacity(std::int64_t nowUs, float speed) {
  const double phase = std::fmod(static_cast<double>(nowUs) * speed / 1200000.0, 1.0);
  return 0.3F + 0.7F * static_cast<float>(0.5 + 0.5 * std::cos(phase * 6.283185307179586));
}

// SariaUI presents the upper screen at 16:9 with its 400-unit UI centred
// (widescreen.h, on in its shipped settings), and its layout reaches 40/3
// units past either side (II, the D-pad, the minimap corner). The game's HUD
// view is presented that way too (Fast::Oot3d::GlWideHudView); the host HUD
// is drawn on the 16:9 UI canvas (1280/3 x 240): moved right by that margin
// and clipped to it.
inline constexpr float kSariaHudWideCanvasWidth = 1280.0F / 3.0F;
inline constexpr float kSariaHudWideMargin = (kSariaHudWideCanvasWidth - 400.0F) * 0.5F;

// Native-unit primitives moved by -origin, scaled about the canvas's
// top-left corner and clipped (with their UVs) to [0,width] x [0,height].
inline void PlaceSariaHudPrimitives(std::span<oot3d::ui::UiPrimitive> primitives, float originX, float originY,
                                    float scale, float width, float height) noexcept {
  const auto clip = [](float low, float high, float &position, float &extent, float &uvPosition, float &uvExtent) {
    if (!(extent > 0.0F)) return false;
    const float start = std::max(position, low), end = std::min(position + extent, high);
    if (end <= start) return false;
    uvPosition += uvExtent * (start - position) / extent;
    uvExtent *= (end - start) / extent;
    position = start;
    extent = end - start;
    return true;
  };
  for (auto &p : primitives) {
    auto &d = p.destination;
    d.x = (d.x - originX) * scale;
    d.y = (d.y - originY) * scale;
    d.width *= scale;
    d.height *= scale;
    if (p.visible && (!clip(0.0F, width, d.x, d.width, p.uv.x, p.uv.width) ||
                      !clip(0.0F, height, d.y, d.height, p.uv.y, p.uv.height)))
      p.visible = false;
  }
}

inline void PlaceSariaHudOnWideCanvas(std::span<oot3d::ui::UiPrimitive> primitives) noexcept {
  PlaceSariaHudPrimitives(primitives, -kSariaHudWideMargin, 0.0F, 1.0F, kSariaHudWideCanvasWidth, 240.0F);
}

// Split screen's fill=tall/zoom (Fast::Oot3d::PlanSplitHudCanvas): a half
// shows a HUD canvas of canvasWidth x canvasHeight native units centred on
// the native screen's middle (200,120). The player's layout with its
// corners moved in (or out) to the canvas's: SariaUI's padding, which moves
// each element from its own edge (the hearts, magic, D-pad and counters
// from the left, the buttons and map from the right, ...), plus the
// difference between the 16:9 view's edges and the canvas's.
inline SariaHud::UserLayout SplitHalfUserLayout(SariaHud::UserLayout player, float canvasWidth,
                                                float canvasHeight) noexcept {
  const float side = (kSariaHudWideCanvasWidth - canvasWidth) * 0.5F;
  const float vertical = (240.0F - canvasHeight) * 0.5F;
  player.Pad.Left += side;
  player.Pad.Right += side;
  player.Pad.Top += vertical;
  player.Pad.Bottom += vertical;
  return player;
}

// The host HUD of such a layout on the half's
// N64UiCanvasMode::Widescreen16x9FullHeight canvas (the 16:9 width across
// the half, as many rows as its shape gives): the HUD canvas scaled whole
// onto it, so it lands where the game's HUD view does
// (gfx_deko3d_pica_pipeline.h PlanPicaSplitHudView).
inline void PlaceSariaHudOnSplitHalf(std::span<oot3d::ui::UiPrimitive> primitives, float canvasWidth,
                                     float canvasHeight) noexcept {
  if (!(canvasWidth > 0.0F) || !(canvasHeight > 0.0F)) return;
  const float scale = kSariaHudWideCanvasWidth / canvasWidth;
  PlaceSariaHudPrimitives(primitives, 200.0F - canvasWidth * 0.5F, 120.0F - canvasHeight * 0.5F, scale,
                          kSariaHudWideCanvasWidth, canvasHeight * scale);
}

// hud_fade.h: the HUD follows the A button's opacity at a fixed rate.
struct SariaHudFade {
  float Progress = 0.0F, Opacity = 0.0F;
  bool Initialized = false;
  std::uint32_t Context = 0U;
  std::int64_t LastUs = 0;
};
inline constexpr std::int64_t kSariaHudFadeUs = 150000;

// hud_return.h State: one envelope for A and the whole HUD after a menu, the
// ocarina or the save prompt (A alone may jump straight back to full).
struct SariaHudReturn {
  std::uint32_t Context = 0U;
  std::int64_t LastUs = 0;
  std::optional<std::int64_t> Started;
  float Opacity = 0.0F;
  bool Seen = false, Returning = false, Hidden = false;
};

// minimap_control.h InstrumentFade: the map kept (its submission forced)
// while it fades out as the ocarina opens, faded back in on its return.
struct SariaMinimapFade {
  std::uint32_t Context = 0U, Scene = 0U, Model = 0U;
  std::int64_t Last = 0, Submitted = -1000000;
  float Opacity = 1.0F, ReturnFrom = 0.0F;
  std::optional<std::int64_t> ReturnStarted;
  bool Initialized = false, Hidden = false, Retain = false, Forced = false, RetainedDraw = false;
  void Advance(bool instrument, std::int64_t now) {
    const float step = Initialized ? std::clamp(float(now - Last) / float(kSariaHudFadeUs), 0.0F, 1.0F) : 0.0F;
    if (instrument && !Hidden) Retain = Initialized && now >= Submitted && now - Submitted < 100000;
    if (!instrument) Retain = false;
    Hidden = instrument;
    if (instrument) {
      Opacity = std::max(0.0F, Opacity - step);
      ReturnStarted.reset();
    }
    Last = now;
    Initialized = true;
  }
};

// Single Screen's dungeon key gate (its 2.1.1 0x005D8434): PlayState type 3,
// subtype 2, scene 3..16 and a key count of 0 or more. The native draw
// decides it; the key quads alone do not say.
template <typename M> bool SariaHudKeysShown(M &m) {
  using namespace SariaHudDetail;
  const U32 play = Read(m, kUi + 0xCU).value_or(0U);
  if (!Pointer(play, 0x108U)) return false;
  const U32 mode = Read(m, play + 0x100U).value_or(0U), scene = Read(m, play + 0x104U).value_or(0U) & 0xFFFFU;
  const U32 map = Read(m, kSave + 0x1590U).value_or(0U) >> 16;
  const U32 keyAddress = kSave + 0xD4U + map;
  const auto keys = Read(m, keyAddress & ~3U);
  return keys && (mode & 0xFFFFU) == 0x0203U && scene >= 3U && scene <= 16U &&
         ((*keys >> (8U * (keyAddress & 3U))) & 0x80U) == 0U;
}

class SariaHudRuntime final {
public:
  explicit SariaHudRuntime(SariaHud::Resolved layout = SariaHud::Resolve())
      : mLayout(layout), mAnchors(BuildSariaHudControlAnchors(layout, mSingleScreenHudScale)) {}
  // Before the first frame (window setup): the player's layout.
  void SetLayout(const SariaHud::Resolved &layout) {
    mLayout = layout;
    mAnchors = BuildSariaHudControlAnchors(layout, mSingleScreenHudScale);
  }
  // Each frame, by the compositor: Single Screen's HUD scale
  // (config/topscreen_ui.json), which sizes our D-pad.
  void SetSingleScreenHudScale(float scale) {
    if (scale == mSingleScreenHudScale || !(scale > 0.0F)) return;
    mSingleScreenHudScale = scale;
    mAnchors = BuildSariaHudControlAnchors(mLayout, scale);
  }

  // Each frame, by the compositor: whether the player's controller has the
  // R and L that items I and II are on. A sideways Joy-Con has neither: its
  // half draws no I/II bubbles, letters, icons or counts (its shift layer
  // puts the items on Y and X, and SL/SR in their places, PlaceSariaShiftSides).
  void SetShoulderItemsShown(bool shown) noexcept { mShoulderItems = shown; }
  // The button layout drawn now: I and II off without the shoulders.
  SariaHud::ButtonLayout ButtonsNow() const {
    auto buttons = mLayout.Buttons;
    if (!mShoulderItems) buttons.Buttons[SariaHud::I].Enabled = buttons.Buttons[SariaHud::II].Enabled = false;
    return buttons;
  }

  const SariaHud::Resolved &Layout() const noexcept { return mLayout; }
  const SariaHudControlAnchors &ControlAnchors() const noexcept { return mAnchors; }
  // This frame's anchors: in minigame and horseback modes (1..5) B is the
  // native special B, and minigames (4) draw no buttons or D-pad.
  template <typename M> SariaHudControlAnchors ControlAnchorsNow(M &m) const {
    auto anchors = mAnchors;
    if (!mShoulderItems) anchors[SariaLaneI].Hidden = anchors[SariaLaneII].Hidden = true;
    if (SariaHudDetail::MinigameActive(m))
      for (auto &anchor : anchors) anchor.Hidden = true;
    else if (SariaHudDetail::UsesBLayout(m))
      anchors[SariaLaneB].Hidden = true;
    return anchors;
  }

  // Checked once, by the game thread's hooks or the frame's compositor,
  // whichever comes first; false keeps every SariaUI HUD edit off (the
  // Single Screen HUD stays).
  template <typename M> bool CodeMatches(M &m) {
    auto code = mCode.load(std::memory_order_acquire);
    if (code == Code::Unchecked) {
      code = Code::Matches;
      for (const auto &word : kSariaHudCode)
        if (!SariaHudDetail::Is(m, word.Address, word.Word)) code = Code::Differs;
      mCode.store(code, std::memory_order_release);
    }
    return code == Code::Matches;
  }
  bool CodeDiffers() const noexcept { return mCode.load(std::memory_order_acquire) == Code::Differs; }

  // At one of kSariaHudHookPcs, before the block's first instruction. The pc
  // to leave the compiled graph at (a native call returning to this pc, or a
  // skip), or nothing: the block runs natively with `state`. `compiled`: the
  // hook runs in whole-AOT code (the only place the graph can be left).
  template <typename M>
  std::optional<std::uint32_t> Execute(std::uint32_t pc, oot3d::recomp::a32::GuestState &state, M &m,
                                       bool compiled = false, std::int64_t nowUs = 0) {
    using namespace SariaHudDetail;
    // A sequence of native calls in flight finishes whatever happens: the
    // outgoing map, then the bubbles, each returning to the HUD draw's entry.
    if (pc == kSariaHudEntryPc && mMapForcedPending) {
      mMapForcedPending = false;
      state.r = mMapSaved;
      return Bubbles(state, m, compiled);
    }
    if (pc == kSariaHudEntryPc && mButtons.Pending()) return Bubbles(state, m, compiled);
    if (!CodeMatches(m)) return std::nullopt;
    if (pc == kSariaHudModelViewPc) {
      // The model is [r4+0x354]; the fresh view copy is sp+0x20.
      if (const auto model = Read(m, state.r[4] + 0x354U)) TransformModelView(m, state.r[13] + 0x20U, *model);
    } else if (pc == kSariaHudLoadingIconPc) {
      PlaceLoadingIcon(m, state.r[4], state.r[13] + 0x44U);
    } else if (pc == kSariaHudMaterialPc) {
      Material(state.r[0], m, nowUs);
    } else if (pc == kSariaHudMaterialEndPc) {
      // The upload is done: the model's own alpha back.
      if (mMaterialSaved && Is(m, state.r[4] + 0x354U, mMaterialModel)) m.Write32(mMaterialModel + 0xFCU, mMaterialAlpha);
      mMaterialSaved = false;
    } else if (pc == kSariaHudEntryPc) {
      // A's opacity is captured afresh for each frame's HUD.
      mActionCapture.reset();
      if (MapEntry(state, m, nowUs)) {
        if (compiled) {
          // Enter the map submission with the HUD draw's own frame; its
          // return re-enters here, where the caller's registers come back.
          mMapSaved = state.r;
          mMapForcedPending = true;
          state.r[14] = kSariaHudEntryPc;
          return kSariaHudMapSubmitPc;
        }
        mMap.Forced = mMap.RetainedDraw = false;
      }
      return Bubbles(state, m, compiled);
    } else if (pc == kSariaHudMapGatePc) {
      // The entry already submitted the outgoing map: not twice.
      if (mMap.RetainedDraw && compiled) {
        state.r[6] = Read(m, kSariaHudMapGateLiteral).value_or(0U);
        return kSariaHudMapGateSkipPc;
      }
    } else if (pc == kSariaHudMapSubmitPc) {
      // Past the loading gate (owner+0x60): an actual submission starts the
      // return fade.
      if (Is(m, kMinimap + 0x60U, 0U)) {
        if (!mMap.Forced && Read(m, kMinimap + 8U).value_or(0U) != 0U) {
          mMap.Submitted = nowUs;
          if (!mMap.Hidden && mMap.Opacity < 1.0F) {
            if (!mMap.ReturnStarted) mMap.ReturnStarted = nowUs, mMap.ReturnFrom = mMap.Opacity;
            mMap.Opacity = std::clamp(mMap.ReturnFrom + float(nowUs - *mMap.ReturnStarted) / float(kSariaHudFadeUs),
                                      0.0F, 1.0F);
          }
        }
        mMap.Forced = false;
      }
    }
    return std::nullopt;
  }

  // SariaUI HUD site 1, at the Single Screen hook 0x0042B884 (the A atlas
  // just rebuilt): A and its label, the special B, Navi's label, the map
  // arrows, the clock and the minigame quad. `minimapShown` is our minimap
  // toggle; `pagesOpen` the pause pages Single Screen draws over the HUD.
  template <typename M> bool TransformActionGroup(M &m, bool minimapShown, bool pagesOpen) {
    if (!CodeMatches(m)) return false;
    using namespace SariaHudDetail;
    using namespace SariaHud;
    mPagesOpen = pagesOpen;
    mMinimapShown = minimapShown;
    const U32 helper = Read(m, kAction + 0x18U).value_or(0U);
    if (!Pointer(helper, 0x20U) || !Is(m, helper, 8U)) return true;
    const auto &hud = mLayout.Hud;
    const auto action = hud[AButton];
    // 0x0042B3A4's mode table raises both A quads by 35 for fishing (3)
    // and horseback (5); cancel that before the layout's transform.
    const U32 mode = ActionMode(m);
    const bool raised = mode == 3U || mode == 5U;
    // The action word (quad 1) fitted to the circle (kActionLabelScale);
    // the game's flip (0x0042B1B8, owner+0x54 steps 1-3: the circle 18, 0,
    // 18 of 38 units tall, the word 12, 4, 12 of 18) keeps its proportions.
    ScaleQuad(m, helper, 1, kActionLabelScale);
    Quads(m, helper, 0, 2, {action, kActionAnchorX, kActionAnchorY, 400.0F, 0.0F, {0.0F, raised ? 35.0F * action.Scale : 0.0F}});
    if (UsesBLayout(m)) {
      const auto button = SpecialBButton(m, mLayout.Buttons);
      const auto p = button.Placement;
      if (!button.Enabled)
        HideQuads(m, helper, 7, 1);
      else if (std::isfinite(p.X) && std::abs(p.X) <= 500.0F && std::isfinite(p.Y) && std::abs(p.Y) <= 240.0F)
        Quads(m, helper, 7, 1, {{0.0F, 0.0F, p.Scale}, 336.0F, 215.5F, 400.0F, 0.0F, {p.X - 336.0F, p.Y - 215.5F}, 4.0F});
    }
    Quads(m, helper, 4, 1, {hud.NaviText, 160.0F, 137.0F});
    const auto map = MapPose(m);
    if (Valid(map)) {
      const auto p = Place(m, map);
      Quads(m, helper, 2, 2, {map, p.AnchorX, p.AnchorY, 400.0F, 0.0F, {p.X - map.X, p.Y - map.Y}});
    }
    if (!minimapShown) HideQuads(m, helper, 2, 2);
    // 0x0041DEF0 hides an idle timer with a zero clock alpha: follow A's.
    const U32 colors = Read(m, helper + 0x18U).value_or(0U);
    if (Pointer(colors, 8U * 64U)) {
      std::array<float, 16> circle{}, clock{};
      if (ReadFloats(m, colors, circle) && circle[3] >= 0.0F && circle[3] <= 1.0F && circle[3] == circle[7] &&
          circle[3] == circle[11] && circle[3] == circle[15] && ReadFloats(m, colors + 5U * 64U, clock) &&
          clock[3] >= 0.0F && clock[3] <= 1.0F && clock[3] == clock[7] && clock[3] == clock[11] &&
          clock[3] == clock[15])
        for (U32 v = 0; v < 4U; ++v)
          m.Write32(colors + 5U * 64U + v * 16U + 12U, std::bit_cast<U32>(clock[3] * circle[3]));
    }
    // minimap_control.h CopyArrows: the player's and entrance arrows (2, 3)
    // at a loading room map's own alpha and the player's map opacity.
    const float arrowOpacity = std::clamp(mLayout.Hud.MinimapOpacity, 0.0F, 1.0F), mapAlpha = DungeonMarkerOpacity(m);
    if (minimapShown && (arrowOpacity != 1.0F || mapAlpha != 1.0F) && Pointer(colors, 8U * 64U))
      for (U32 q = 2U; q <= 3U; ++q)
        for (U32 v = 0; v < 4U; ++v) {
          const U32 at = colors + q * 64U + v * 16U + 12U;
          const float native = std::bit_cast<float>(Read(m, at).value_or(0U));
          if (std::isfinite(native) && native >= 0.0F && native <= 1.0F)
            m.Write32(at, std::bit_cast<U32>(std::min(native, mapAlpha) * arrowOpacity));
        }
    Quads(m, helper, 5, 1, {hud[Timer], 159.0F, 216.0F});
    Quads(m, helper, 6, 1, {hud[Minigame], 200.0F, 216.0F});
    if (MinigameActive(m)) HideQuads(m, helper, 0, 7);
    // The Single Screen pause pages cover the HUD; A would show through.
    if (pagesOpen) HideQuads(m, helper, 0, 2);
    return true;
  }

  // The native HUD's opacity for this host frame (hud_fade.h Update): A's
  // drawn opacity (its material alpha times its vertex alpha), reached at
  // 1/150 ms, times the fullscreen covers of pass 4; after a menu, the
  // return envelope (hud_return.h) instead of a fresh fade.
  template <typename M> float AdvanceFade(M &m, bool paused, std::int64_t nowUs) {
    using namespace SariaHudDetail;
    auto &s = mFade;
    if (!CodeMatches(m)) return 1.0F;
    mPaused = paused;
    TrackReturn(m, paused, nowUs);
    const U32 play = Read(m, kUi + 0xCU).value_or(0U);
    const bool reset = !s.Initialized || s.Context != play || nowUs < s.LastUs || nowUs - s.LastUs > 250000;
    const float step = reset ? 0.0F : static_cast<float>(nowUs - s.LastUs) / static_cast<float>(kSariaHudFadeUs);
    if (reset) s.Progress = 0.0F;
    s.Initialized = true;
    s.Context = play;
    s.LastUs = nowUs;
    const float cover = CoverVisibility(m, 4U);
    if (paused || mReturn.Hidden || !GameplayReady(m, play) || cover == 0.0F) {
      s.Progress = s.Opacity = 0.0F;
      return 0.0F;
    }
    // A's draw this frame (the material hook; hud_fade.h CaptureAction), 0
    // when the HUD draw left A out: on the console the host HUD came back a
    // few frames before A and the bubbles after the pause menu.
    const float target = mActionCapture.value_or(0.0F);
    if (mReturn.Returning) s.Progress = target * std::clamp(mReturn.Opacity, 0.0F, 1.0F);
    else s.Progress += std::clamp(target - s.Progress, -step, step);
    s.Opacity = s.Progress * cover * mLayout.Hud.OverallOpacity;
    return s.Opacity;
  }
  const SariaHudReturn &Return() const noexcept { return mReturn; }
  const SariaMinimapFade &MinimapFade() const noexcept { return mMap; }

  // hud_fade.h Visibility: the fullscreen black/white covers of a pass.
  template <typename M> static float CoverVisibility(M &m, unsigned pass) {
    using namespace SariaHudDetail;
    const auto count = Read(m, kQueue + 0x14U + 4U * pass), used = Read(m, kQueue + 8U);
    if (!count || *count > 24U || !used || *used > 24U) return 1.0F;
    float visibility = 1.0F;
    for (U32 i = 0; i < *count; ++i) {
      const auto entry = Read(m, kQueue + 0x214U + pass * 0x60U + i * 4U);
      if (!entry || !Pointer(*entry, 0x174U)) continue;
      bool pooled = false;
      for (U32 j = 0; j < *used; ++j) pooled |= Read(m, kQueue + 0xF4U + j * 4U) == entry;
      if (!pooled) continue;
      std::array<float, 6> rect{};
      std::array<float, 4> rgba{};
      if (!ReadFloats(m, *entry + 0x3CU, rect) || !ReadFloats(m, *entry + 0xF0U, rgba)) continue;
      const float width = pass < 6U ? 400.0F : 320.0F;
      if (rect != std::array<float, 6>{width / 2.0F, 120.0F, 0.0F, width, 240.0F, 1.0F}) continue;
      if ((rgba[0] != 0.0F && rgba[0] != 1.0F) || rgba[1] != rgba[0] || rgba[2] != rgba[0] || rgba[3] < 0.0F ||
          rgba[3] > 1.0F)
        continue;
      visibility *= 1.0F - rgba[3];
    }
    return visibility;
  }

  template <typename M> static bool GameplayReady(M &m, std::uint32_t play) {
    using namespace SariaHudDetail;
    const auto zero = [&](U32 at, U32 mask) {
      const auto word = Read(m, at);
      return word && (*word & mask) == 0U;
    };
    if (!Pointer(play, 0x104U)) return false;
    const auto context = Read(m, play + 0x100U);
    if (!context || (*context & 0xFFFFU) != 0x0203U || !Pointer(play, 0x7F28U)) return false;
    const auto running = Read(m, play + 0x7F24U), state = Read(m, kMain + 0x34U);
    if (!running || (*running & 0xFF00U) == 0U || !state || *state == 0U || *state >= 0x17U) return false;
    return zero(play + 0x5C2CU, 0xFF00U) && zero(play + 0x7F10U, 0xFF0000U);
  }

  // Our HUD's fade (before the covers and the overall opacity) and A's
  // drawn opacity in the last HUD draw: the game log's "hud entry" line.
  float FadeProgress() const noexcept { return mFade.Progress; }
  float ActionOpacity() const noexcept { return mActionCapture.value_or(0.0F); }
  // The "hud entry" line's trace: one letter per state that can hold A or
  // our HUD back ('-' when off). H/S/R hud_return Hidden/Seen/Returning, P
  // paused, Y GameplayReady, A A's material drawn since the last call, n/v
  // its material/vertex alpha above 0, c the capture above 0, M save menu,
  // O ocarina, G pause pages, g minigame.
  template <typename M> std::string EntryFlags(M &m) {
    const std::uint32_t play = SariaHudDetail::Read(m, SariaHudGuest::kUi + 0xCU).value_or(0U);
    const bool drawn = mTraceDraws != mTraceSeen;
    mTraceSeen = mTraceDraws;
    const bool flags[] = {mReturn.Hidden,     mReturn.Seen,        mReturn.Returning,      mPaused,
                          GameplayReady(m, play), drawn,           mTraceNative > 0.0F,    mTraceVertex > 0.0F,
                          mActionCapture.value_or(0.0F) > 0.0F,     SaveMenuActive(m),       OcarinaState(m) != 0U,
                          mPagesOpen,         SariaHudDetail::MinigameActive(m)};
    std::string out = "HSRPYAnvcMOGg";
    for (std::size_t i = 0; i < out.size(); ++i)
      if (!flags[i]) out[i] = '-';
    return out;
  }

  // The lower-screen HUD's hearts, magic, rupee and key icons, carrots and
  // counters, copied from the native quads and placed and styled as SariaUI
  // does. `keysShown`: the dungeon key gate (the native draw decides it, not
  // the quads). Appends nothing when the code differs.
  template <typename M>
  std::size_t AppendNativeHud(M &m, const SariaHudAtlases &textures, bool keysShown, float opacity,
                              std::vector<oot3d::ui::UiPrimitive> &output, std::int64_t nowUs = 0) {
    using namespace SariaHudDetail;
    using namespace SariaHud;
    const std::size_t start = output.size();
    if (!CodeMatches(m) || !(opacity > 0.0F) || MinigameActive(m)) {
      mCarrots.Apply(output, start, {}, nowUs, mLayout.Hud.Style, mLayout.Hud.CarrotShadowY);
      return 0U;
    }
    const U32 state = Read(m, kMain + 0x34U).value_or(0U);
    if (state == 0U || state == 0x17U) return 0U;
    const auto &hud = mLayout.Hud;
    const auto &style = hud.Style;
    const bool returning = mReturn.Returning || mReturn.Hidden;
    if (!textures.HudAtlas.semantic_name.empty()) {
      const U32 renderer = Read(m, kMain + 4U).value_or(0U);
      if (Pointer(renderer, 0x20U) && Is(m, renderer, 92U)) {
        // Mounted or returning from a menu, the native slide offsets of
        // hearts and magic are dropped (hud_return.h Stationary).
        const bool stationary = ActionMode(m) == 5U || returning;
        const auto capacity = static_cast<std::int16_t>(Read(m, kSave + 0x40U).value_or(0U) >> 16);
        const float heartScale =
            hud[Hearts].Scale >= 0.1F && hud[Hearts].Scale <= 3.0F ? hud[Hearts].Scale : 1.0F;
        const float rowY = capacity > 10 * 16 ? hud.MagicTwoRowY : hud.MagicOneRowY;
        const float rowOffset = capacity > 0 ? rowY * heartScale : 0.0F;
        const float carrotSpacing = std::isfinite(hud.CarrotSpacing) ? std::clamp(hud.CarrotSpacing, -20.0F, 40.0F) : 0.0F;
        const auto carrots = TopPose(hud[Carrots], Carrots);
        const float heartSpacing = std::isfinite(hud.HeartSpacing) ? std::clamp(hud.HeartSpacing, -8.0F, 20.0F) : 0.0F;
        CopyQuads(m, renderer, 63, 20, {TopPose(hud[Hearts], Hearts), 82.0F, 2.0F, 320.0F, heartSpacing},
                  stationary, textures.HudAtlas, oot3d::ui::UiPrimitiveRole::Heart, 10U, opacity, output);
        CopyQuads(m, renderer, 59, 4, {TopPose(hud[Magic], Magic), 78.0F, 28.0F, 320.0F, 0.0F, {0.0F, rowOffset}},
                  stationary, textures.HudAtlas, oot3d::ui::UiPrimitiveRole::MagicFrame, 11U, opacity, output);
        CopyQuads(m, renderer, 26, 1, {TopPose(hud[Rupees], Rupees), 2.0F, 111.0F, 320.0F}, mReturn.Returning,
                  textures.HudAtlas, oot3d::ui::UiPrimitiveRole::RupeeIcon, 13U, opacity, output);
        if (keysShown && state < 0xCU)
          CopyQuads(m, renderer, 27, 1, {TopPose(hud[Keys], Keys), 2.0F, 151.0F, 320.0F}, false, textures.HudAtlas,
                    oot3d::ui::UiPrimitiveRole::SmallKeyIcon, 13U, opacity, output);
        CopyQuads(m, renderer, 86, 6,
                  {carrots, 160.0F, 20.0F, 320.0F, carrotSpacing, {-2.5F * carrotSpacing * carrots.Scale, 0.0F}},
                  false, textures.HudAtlas, oot3d::ui::UiPrimitiveRole::HorseStamina, 13U, opacity, output);
      }
    }
    if (!textures.NumberGlyphs.semantic_name.empty()) {
      if (mReturn.Returning || !(state >= 0xCU && state < 0x14U))
        CopyCounter(m, false, textures.NumberGlyphs, opacity, mReturn.Returning, output);
      if (keysShown && state < 0xCU) CopyCounter(m, true, textures.NumberGlyphs, opacity, false, output);
    }
    // The renderer styling.
    const auto copied = std::span<oot3d::ui::UiPrimitive>(output).subspan(start);
    SariaHudStyle::StyleHearts(copied, style);
    SariaHudStyle::StyleRupeeGem(copied, style);
    const bool lens = !mPaused && (Read(m, kSave + 0x1580U).value_or(0U) & 0xFFFFU) == 7U && LensActive(m);
    SariaHudStyle::StyleMagicMeter(output, start, style, SariaHudStyle::LensBrightness(mLens.Sample(lens, nowUs)));
    mCarrots.Apply(output, start, CarrotInput(m), nowUs, style, hud.CarrotShadowY);
    return output.size() - start;
  }

  // SariaUI's HD numbers in the game's own number draws (the timer, scores,
  // Skulltula tokens): num_all00's resident base level at `surface` (a guest
  // address) and its HD image in the same layout, published to the renderer
  // (oot3d/renderer/texture_substitution.h). Built again when the atlas
  // moves or its sampled words change. SariaUI styles them per counter; one
  // atlas serves all of them here, with the timer's look (thin, outlined).
  // The image is made on a worker thread (several hundred ms on the console:
  // made in the HUD's first frame after a file load, it held the picture)
  // and published by the first call after it is done; the bridge calls this
  // ahead of the HUD too (PrepareSariaHudAhead), from the title screen.
  template <typename M> void PublishHdNumbers(M &m, std::uint32_t surface) {
    using namespace SariaHudDetail;
    if (mNumberJob.valid() && mNumberJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      if (auto made = mNumberJob.get()) {
        made->Revision = ++mNumberRevision;
        Oot3d::Renderer::PublishTextureSubstitution(std::move(made));
      }
    }
    const auto &style = mLayout.Hud.Style;
    if (!CodeMatches(m) || !style.HdNumbers || !style.Timer.Enabled || !Pointer(surface, 0x10000U)) return;
    std::array<U32, 16> sample{};
    for (U32 i = 0; i < sample.size(); ++i) sample[i] = Read(m, surface + i * 0x1000U).value_or(0U);
    // One image at a time: a change during one is looked at after it.
    if ((surface == mNumberSurface && sample == mNumberSample) || mNumberJob.valid()) return;
    std::vector<std::uint8_t> bytes(0x10000U);
    for (U32 i = 0; i < 0x4000U; ++i) {
      const auto word = Read(m, surface + i * 4U);
      if (!word) return;
      std::memcpy(bytes.data() + i * 4U, &*word, 4U);
    }
    mNumberSurface = surface;
    mNumberSample = sample;
    // Split screen: the other game's atlas when it built the same one
    // (SharedNativeLayoutNumberAtlas; 0.7 s of CPU otherwise).
    auto build = [bytes = std::move(bytes),
                  look = SariaHudTextures::LookOf(SariaHudTextures::NumberVariant::Timer, style),
                  style]() mutable -> std::shared_ptr<Oot3d::Renderer::TextureSubstitution> {
      oot3d::ui::UiTexturePixels native, hd;
      if (!SariaHudTextures::DecodeNumberAtlas(bytes, native) ||
          !SariaHudTextures::SharedNativeLayoutNumberAtlas(native, look, style, hd))
        return nullptr;
      auto substitution = std::make_shared<Oot3d::Renderer::TextureSubstitution>();
      substitution->NativeFormat = 4U; // RGBA4
      substitution->Width = SariaHudTextures::kNumberAtlasWidth;
      substitution->Height = SariaHudTextures::kNumberAtlasHeight;
      substitution->NativeBytes = std::move(bytes);
      auto &r = substitution->Replacement;
      r.Width = r.SourceWidth = hd.width;
      r.Height = r.SourceHeight = hd.height;
      r.Rgba8 = hd.shared_rgba8 != nullptr ? hd.shared_rgba8
                                           : std::make_shared<const std::vector<std::uint8_t>>(std::move(hd.rgba8));
      return substitution;
    };
    try {
      mNumberJob = std::async(std::launch::async, build);
    } catch (...) {
      // No thread to be had: made here, as before.
      if (auto made = build()) {
        made->Revision = ++mNumberRevision;
        Oot3d::Renderer::PublishTextureSubstitution(std::move(made));
      }
    }
  }
  std::uint64_t HdNumberRevision() const noexcept { return mNumberRevision; }

  // The bubbles' guest meshes (a state load or a new session: forgotten).
  const SariaHudButtons::Runtime &Buttons() const noexcept { return mButtons; }
  // SariaUI's letters (X, Y; R and L on items I and II, `shoulders`; B when
  // its bubble was drawn without hud_all00's, SetHostBLetter) over
  // everything in its bubbles (the item icons, B's sword, ammo counts and a
  // sideways Joy-Con's shift layer): appended last, while the game drew its
  // bubbles in the last pass.
  std::size_t AppendLetters(const oot3d::ui::UiTextureIdentity &cursor,
                            const std::array<SariaHudButtons::ShoulderLabel, 2> &shoulders, float opacity,
                            std::vector<oot3d::ui::UiPrimitive> &output) const {
    if (!mButtons.Drawn()) return 0U;
    return SariaHudButtons::AppendLetters(ButtonsNow(), opacity, cursor, shoulders, mButtons.LetterlessBDrawn(),
                                          output);
  }
  // Each frame, by the compositor: B's letter is the host's (menu_cursor00,
  // as X's and Y's) from the next pass on, while TopScreen's HD art is
  // installed; without it B keeps hud_all00's own letter.
  void SetHostBLetter(bool host) noexcept { mButtons.SetHostBLetter(host); }
  // Where B's item sits in SariaUI's own B (SariaHudButtons::ItemPlace: centre
  // and size) while the last pass drew it (not a native special B): the
  // shift layer's View (TopScreenShiftFlip) is drawn there.
  template <typename M> std::optional<std::array<float, 3>> BItemPlace(M &m) const {
    using namespace SariaHudDetail;
    if (!mButtons.Drawn()) return std::nullopt;
    return SariaHudButtons::ItemPlace(mLayout.Buttons, SariaHudButtons::NativeBVisible(m, UsesBLayout(m)));
  }
  // ... and B's sword (RelocateSariaHudControls), unless items are hidden.
  template <typename M> std::optional<std::array<float, 3>> SwordPlace(M &m) const {
    if (!mLayout.Buttons.ShowItems) return std::nullopt;
    return BItemPlace(m);
  }
  void Reset() {
    mButtons.Forget();
    mMaterialSaved = mMapForcedPending = false;
    mMap = {};
    mReturn = {};
    mActionCapture.reset();
  }

  // Exposed for tests: SariaUI's minimap placement for the current map.
  template <typename M> SariaHudDetail::Placement Place(M &m, const SariaHud::Pose &p) {
    if (mLayout.Hud.MinimapLockCorner)
      if (const auto corner = NativeCorner(m))
        return {128.0F + p.X - (*corner)[0], 232.0F + p.Y - (*corner)[1], p.Scale, (*corner)[0], (*corner)[1]};
    return {p.X, p.Y, p.Scale, 40.0F, 204.0F};
  }

private:
  enum class Code : std::uint8_t { Unchecked, Matches, Differs };

  // ocarina_input.h State: the song/ocarina controller's state in gameplay.
  template <typename M> static std::uint32_t OcarinaState(M &m) {
    using namespace SariaHudDetail;
    const U32 play = Read(m, kUi + 0xCU).value_or(0U);
    if (!Pointer(play, 0x7F28U) || (Read(m, play + 0x100U).value_or(0U) & 0xFFFFU) != 0x0203U ||
        (Read(m, play + 0x5C2CU).value_or(0U) & 0xFF00U) != 0U || (Read(m, play + 0x7F10U).value_or(0U) & 0xFF0000U) != 0U)
      return 0U;
    const U32 state = Read(m, kOcarina + 0x14U).value_or(0U);
    return state <= 16U ? state : 0U;
  }
  // save_menu.h Active.
  template <typename M> static bool SaveMenuActive(M &m) {
    const std::uint32_t state = SariaHudDetail::Read(m, SariaHudGuest::kSaveMenu + 0x28U).value_or(0U);
    return state >= 1U && state <= 3U;
  }
  template <typename M> static bool Zero(M &m, std::uint32_t at, std::uint32_t mask) {
    const auto word = SariaHudDetail::Read(m, at);
    return word && (*word & mask) == 0U;
  }

  // hud_return.h Track: hidden while a menu, the ocarina or the save prompt
  // is up; the next return is one envelope from A's first draw.
  template <typename M> void TrackReturn(M &m, bool paused, std::int64_t now) {
    using namespace SariaHudDetail;
    auto &r = mReturn;
    const U32 play = Read(m, kUi + 0xCU).value_or(0U);
    if (!Pointer(play, 0x7F28U) || (Read(m, play + 0x100U).value_or(0U) & 0xFFFFU) != 0x0203U ||
        !Zero(m, play + 0x5C2CU, 0xFF00U) || !Zero(m, play + 0x7F10U, 0xFF0000U)) {
      r = {};
      return;
    }
    if (play != r.Context || now < r.LastUs) r = {};
    r.Context = play;
    r.LastUs = now;
    r.Hidden = paused || SaveMenuActive(m) || OcarinaState(m) != 0U;
    if (r.Hidden) {
      r.Seen = true;
      r.Returning = false;
      r.Started.reset();
      r.Opacity = 0.0F;
      return;
    }
    if (r.Returning && Read(m, kMain + 0x34U) == 2U && r.Opacity == 1.0F) r.Seen = false;
    r.Returning = r.Seen;
    // hud_return.h Action: the envelope starts with A drawn again.
    if (r.Returning && GameplayReady(m, play) && mActionCapture.value_or(0.0F) > 0.0F) {
      if (!r.Started) r.Started = now;
      r.Opacity = std::clamp(float(now - *r.Started) / float(kSariaHudFadeUs), 0.0F, 1.0F);
    }
  }

  // minimap_control.h DungeonMarkerOpacity: a room map loading in
  // (0x002F233C destroys, 0x00441AAC loads, 0x0042C0C8 fades it in) keeps the
  // arrows and markers at its own alpha.
  template <typename M> static float DungeonMarkerOpacity(M &m) {
    using namespace SariaHudDetail;
    if (!Is(m, kMinimap + 0x50U, 1U)) return 1.0F;
    if (Read(m, kMinimap + 0x60U).value_or(1U) != 0U || Read(m, kMinimap + 0x58U).value_or(1U) != 0U) return 0.0F;
    const U32 model = Read(m, kMinimap + 8U).value_or(0U), mesh = Read(m, kMinimap + 4U).value_or(0U);
    const U32 helper = Read(m, kMinimap + 0x18U).value_or(0U);
    if (!Pointer(model, 0x1E4U) || !Pointer(mesh, 0x1B8U) || !Pointer(helper, 0x20U) || !Is(m, model, kModelVtable) ||
        !Is(m, model + 4U, mesh) || !Is(m, helper, 1U))
      return 0.0F;
    std::array<float, 16> colors{};
    std::array<float, 1> material{};
    if (!ReadFloats(m, Read(m, helper + 0x18U).value_or(0U), colors) || !ReadFloats(m, model + 0xFCU, material))
      return 0.0F;
    float alpha = material[0];
    if (alpha < 0.0F || alpha > 1.0F) return 0.0F;
    for (unsigned v = 0; v < 4U; ++v) {
      if (colors[v * 4U + 3U] < 0.0F || colors[v * 4U + 3U] > 1.0F) return 0.0F;
      alpha = std::min(alpha, colors[v * 4U + 3U]);
    }
    return alpha;
  }

  // At a UI model draw's entry (r0: its renderer): its material alpha for
  // the upload SariaUI's site 8 edits, put back at kSariaHudMaterialEndPc.
  template <typename M> void Material(std::uint32_t renderer, M &m, std::int64_t) {
    using namespace SariaHudDetail;
    mMaterialSaved = false;
    const U32 model = Read(m, renderer + 0x354U).value_or(0U);
    if (!Pointer(model, 0x1E4U) || !Is(m, model, kModelVtable)) return;
    const auto word = Read(m, model + 0xFCU);
    if (!word) return;
    const float native = std::bit_cast<float>(*word);
    if (!std::isfinite(native) || native < 0.0F || native > 1.0F) return;
    const float overall = mLayout.Hud.OverallOpacity;
    const float envelope = mReturn.Hidden ? 0.0F : mReturn.Returning ? mReturn.Opacity : 1.0F;
    std::optional<float> alpha;
    const U32 timer = Read(m, kAction + 0x2CU).value_or(0U);
    if (Is(m, kAction + 0x20U, model)) {
      // hud_fade.h CaptureAction: A's drawn opacity, the HUD's target.
      const U32 helper = Read(m, kAction + 0x18U).value_or(0U);
      std::array<float, 16> circle{};
      ++mTraceDraws;
      mTraceNative = native;
      mTraceVertex = ReadFloats(m, Read(m, helper + 0x18U).value_or(0U), circle) ? circle[3] : -1.0F;
      if (Pointer(helper, 0x20U) && Is(m, helper, 8U) && ReadFloats(m, Read(m, helper + 0x18U).value_or(0U), circle) &&
          circle[3] >= 0.0F && circle[3] <= 1.0F && circle[7] == circle[3] && circle[11] == circle[3] &&
          circle[15] == circle[3])
        mActionCapture = native * circle[3];
      // hud_return.h Action: A hidden while the HUD is, then the envelope.
      if (mReturn.Hidden || mReturn.Returning)
        alpha = mReturn.Hidden || !GameplayReady(m, mReturn.Context) || mActionCapture.value_or(0.0F) <= 0.0F
                    ? 0.0F
                    : native * mReturn.Opacity;
      if (overall != 1.0F) alpha = alpha.value_or(native) * overall;
    } else if (Pointer(timer, 0x14U) && Is(m, timer + 0x10U, model)) {
      // The timer beside A's clock: A's opacity and the same envelope.
      if (mActionCapture) alpha = *mActionCapture * envelope;
    } else if (IsMinimapModel(m, model)) {
      // minimap_control.h Material: the instrument fade, the player's map
      // opacity and a loading room map's own alpha.
      const float opacity = MinigameActive(m) || !mMinimapShown ? 0.0F
                                                               : mMap.Opacity * mLayout.Hud.MinimapOpacity * overall;
      const float mapAlpha = Is(m, kMinimap + 8U, model) ? 1.0F : DungeonMarkerOpacity(m);
      if (opacity != 1.0F || mapAlpha != 1.0F) alpha = std::min(native, mapAlpha) * opacity;
    } else if (SariaRumbleEnabled().load(std::memory_order_relaxed) &&
               AuxiliaryModel(m, model) == SariaHud::ShardAgony) {
      // hud_hooks.h: the Shard of Agony's icon stays off while it rumbles.
      alpha = 0.0F;
    } else if (overall != 1.0F && ExtraHudModel(m, model)) {
      alpha = native * overall;
    }
    if (!alpha || *alpha == native) return;
    mMaterialSaved = true;
    mMaterialModel = model;
    mMaterialAlpha = *word;
    m.Write32(model + 0xFCU, std::bit_cast<U32>(std::clamp(*alpha, 0.0F, 1.0F)));
  }

  // minimap_control.h InstrumentFade at the HUD draw's entry (r0: the play
  // state). True: submit the outgoing map now (the ocarina just opened).
  template <typename M> bool MapEntry(const oot3d::recomp::a32::GuestState &state, M &m, std::int64_t now) {
    using namespace SariaHudDetail;
    auto &f = mMap;
    f.RetainedDraw = false;
    const U32 play = Read(m, kUi + 0xCU).value_or(0U);
    const U32 scene = Read(m, play + 0x104U).value_or(0U), model = Read(m, kMinimap + 8U).value_or(0U);
    if (mPaused || SaveMenuActive(m) || !Pointer(play, 0x7F28U) || state.r[0] != play ||
        (Read(m, play + 0x100U).value_or(0U) & 0xFFFFU) != 0x0203U || !Zero(m, play + 0x5C2CU, 0xFF00U) ||
        !Zero(m, play + 0x7F10U, 0xFF0000U)) {
      f = {};
      return false;
    }
    if (f.Context != play || f.Scene != scene || f.Model != model || now < f.Last ||
        (f.Initialized && now - f.Last > 250000))
      f = {};
    f.Context = play, f.Scene = scene, f.Model = model;
    f.Advance(OcarinaState(m) != 0U, now);
    if (f.Hidden && f.Retain && f.Opacity > 0.0F && model != 0U && Is(m, kMinimap + 0x60U, 0U) &&
        Is(m, kAction + 0x68U, 1U) && mMinimapShown) {
      f.Forced = f.RetainedDraw = true;
      return true;
    }
    return false;
  }

  template <typename M> static bool LensActive(M &m) {
    using namespace SariaHudDetail;
    const U32 play = Read(m, kUi + 0xCU).value_or(0U);
    return Pointer(play, 0x2090U) && (Read(m, play + 0x208CU).value_or(0U) >> 24) != 0U;
  }

  // carrot_animation.h Publish: the riding HUD's carrots.
  template <typename M> SariaHudStyle::CarrotInput CarrotInput(M &m) {
    using namespace SariaHudDetail;
    SariaHudStyle::CarrotInput in;
    in.Play = Read(m, kUi + 0xCU).value_or(0U);
    in.Player = Read(m, in.Play + 0x20ACU).value_or(0U);
    in.Horse = Read(m, in.Player + 0x124U).value_or(0U);
    in.Valid = !mPaused && GameplayReady(m, in.Play) && Pointer(in.Player, 0x1718U);
    const auto count = Read(m, in.Play + 0x2BA4U + 0x274U);
    in.Count = count ? (*count & 255U) : 0U;
    in.Visible = in.Valid && ActionMode(m) == 5U && !Is(m, in.Player + 0x1708U, kDismountAction) &&
                 Pointer(in.Horse, 0x278U) && count && in.Count <= 6U;
    return in;
  }

  // The bubbles from the HUD draw's entry, while the HUD is up.
  template <typename M>
  std::optional<std::uint32_t> Bubbles(oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaHudDetail;
    const bool allowed = !mPaused && !mPagesOpen && !mReturn.Hidden && !MinigameActive(m);
    return mButtons.Execute(m, state, kSariaHudEntryPc, ButtonsNow(), mFade.Opacity, allowed, UsesBLayout(m),
                            compiled);
  }

  // 0x0042C0C8 sets owner+0x50 to 1 for room/floor maps, 0 for field maps.
  template <typename M> SariaHud::Pose MapPose(M &m) const {
    return SariaHudDetail::Is(m, SariaHudGuest::kMinimap + 0x50U, 0U) ? mLayout.Hud.OutsideMinimap
                                                                      : mLayout.Hud[SariaHud::Minimap];
  }

  template <typename M> static bool IsMinimapModel(M &m, std::uint32_t model) {
    using namespace SariaHudDetail;
    if (!Pointer(model, 0x1E4U) || !Is(m, model, kModelVtable)) return false;
    if (Is(m, kMinimap + 8U, model)) return true;
    for (const U32 offset : {0x20U, 0x28U}) {
      const U32 marker = Read(m, kMinimap + offset).value_or(0U);
      if (Pointer(marker, 8U) && Is(m, marker + 4U, model)) return true;
    }
    return false;
  }

  // minimap_control.h NativeCorner: the map quad's visible bottom-right
  // corner on screen, from its source rectangle, animation offset, model
  // matrix and the texture's alpha.
  template <typename M> std::optional<std::array<float, 2>> NativeCorner(M &m) {
    using namespace SariaHudDetail;
    const U32 model = Read(m, kMinimap + 8U).value_or(0U), helper = Read(m, kMinimap + 0x18U).value_or(0U);
    const auto mesh = Read(m, kMinimap + 4U);
    if (!mesh || !Pointer(*mesh, 0x1B8U) || !Pointer(model, 0x1E4U) || !Pointer(helper, 0x20U) ||
        !Is(m, model, kModelVtable) || !Is(m, helper, 1U) || !Is(m, model + 4U, *mesh))
      return std::nullopt;
    const U32 source = Read(m, helper + 0xCU).value_or(0U), offset = Read(m, helper + 0x1CU).value_or(0U);
    std::array<float, 12> v{}, matrix{};
    std::array<float, 2> shift{};
    if (!ReadFloats(m, source, v) || !ReadFloats(m, offset, shift) || !ReadFloats(m, model + 0xCU, matrix))
      return std::nullopt;
    float left = 1e6F, top = 1e6F, right = -1e6F, bottom = -1e6F;
    std::array<float, 8> xy{};
    for (unsigned i = 0; i < 12U; i += 3U) {
      const float x = v[i] + shift[0], y = v[i + 1] + shift[1], z = v[i + 2];
      const float sx = matrix[0] * x + matrix[1] * y + matrix[2] * z + matrix[3];
      const float sy = matrix[4] * x + matrix[5] * y + matrix[6] * z + matrix[7];
      xy[i / 3U * 2U] = sx;
      xy[i / 3U * 2U + 1U] = sy;
      left = std::min(left, sx), right = std::max(right, sx);
      top = std::min(top, sy), bottom = std::max(bottom, sy);
    }
    if (!std::isfinite(right) || !std::isfinite(bottom) || right <= left || bottom <= top || right - left > 512.0F ||
        bottom - top > 512.0F || left >= 400.0F || top >= 240.0F || right <= 0.0F || bottom <= 0.0F)
      return std::nullopt;
    std::array<float, 8> uv{};
    if (ReadFloats(m, Read(m, helper + 0x14U).value_or(0U), uv))
      if (const auto edges = TextureEdges(m, *mesh, uv))
        if (const auto visible = VisibleCorner(xy, uv, *edges)) return visible;
    return std::array<float, 2>{right, bottom};
  }

  // The 128x128 ETC1A4 or RGBA4 map's visible bounds within the quad's UVs.
  // The scan is cached by texture, format, crop and 64 sampled words, so a
  // room change rescans it while an unchanged map costs 64 reads.
  template <typename M>
  std::optional<SariaHudDetail::TextureBounds> TextureEdges(M &m, std::uint32_t mesh, const std::array<float, 8> &uv) {
    using namespace SariaHudDetail;
    const U32 format = Read(m, mesh + 0x164U).value_or(~0U);
    if (!Is(m, mesh + 0x15CU, 128U | (128U << 16)) || (format != 13U && format != 4U)) return std::nullopt;
    const U32 address = Read(m, mesh + 0x158U).value_or(0U);
    const U32 bytes = format == 4U ? 32768U : 16384U;
    if (!Pointer(address, bytes)) return std::nullopt;
    TextureBounds crop{1.0F, 1.0F, 0.0F, 0.0F};
    for (unsigned i = 0; i < 8U; i += 2U) {
      if (!std::isfinite(uv[i]) || !std::isfinite(uv[i + 1]) || uv[i] < 0.0F || uv[i] > 1.0F || uv[i + 1] < 0.0F ||
          uv[i + 1] > 1.0F)
        return std::nullopt;
      crop.Left = std::min(crop.Left, uv[i]), crop.Right = std::max(crop.Right, uv[i]);
      crop.Bottom = std::min(crop.Bottom, uv[i + 1]), crop.Top = std::max(crop.Top, uv[i + 1]);
    }
    if (crop.Right <= crop.Left || crop.Top <= crop.Bottom) return std::nullopt;
    std::array<U32, 64> sample{};
    for (U32 i = 0; i < sample.size(); ++i) {
      const auto word = Read(m, address + i * (bytes / 64U) + (i % 16U) * 4U);
      if (!word) return std::nullopt;
      sample[i] = *word;
    }
    auto &c = mMapCache;
    if (c.Valid && c.Address == address && c.Format == format && c.Crop == crop && c.Sample == sample) return c.Bounds;
    std::vector<U32> words(bytes / 4U);
    for (U32 i = 0; i < words.size(); ++i) {
      const auto word = Read(m, address + i * 4U);
      if (!word) return std::nullopt;
      words[i] = *word;
    }
    AlphaBlocks alpha{};
    if (format == 4U) {
      alpha = RgbaAlpha(words);
    } else {
      for (U32 i = 0; i < alpha.size(); ++i) alpha[i] = words[i * 4U] | (std::uint64_t{words[i * 4U + 1U]} << 32);
    }
    c = {true, address, format, crop, sample, VisibleBounds(alpha, crop)};
    return c.Bounds;
  }

  // screen_model_hooks.h Select + Apply: the minigame B, the timer, minigame,
  // Shard of Agony and targeting models, and the minimap and its markers.
  template <typename M> void TransformModelView(M &m, std::uint32_t view, std::uint32_t model) {
    using namespace SariaHudDetail;
    using namespace SariaHud;
    struct Transform {
      float X, Y, ScaleX, ScaleY, AnchorX, AnchorY;
    };
    std::optional<Transform> t;
    const auto extra = ExtraHudModel(m, model);
    if (extra == Minigame && UsesBLayout(m)) {
      // The gallery and horseback weapon follow the B bubble.
      const auto button = SpecialBButton(m, mLayout.Buttons);
      const auto p = button.Placement;
      if (std::isfinite(p.X) && std::abs(p.X) <= 500.0F && std::isfinite(p.Y) && std::abs(p.Y) <= 240.0F &&
          std::isfinite(p.Scale) && p.Scale >= 0.1F && p.Scale <= 4.0F) {
        const float s = button.Enabled ? p.Scale : 0.0F;
        t = Transform{p.X - 336.0F, p.Y - 215.5F, s, s, 336.0F, 215.5F};
      }
    } else if (extra) {
      const auto p = mLayout.Hud[*extra];
      if (Valid(p) && (p.X != 0.0F || p.Y != 0.0F || p.Scale != 1.0F)) {
        const auto anchor = *extra == Timer             ? std::array{159.0F, 216.0F}
                            : *extra == ShardAgony      ? std::array{36.0F, 34.0F}
                            : *extra == TargetIndicator ? std::array{368.5F, 32.5F}
                                                        : std::array{200.0F, 216.0F};
        t = Transform{p.X, p.Y, p.Scale, p.Scale, anchor[0], anchor[1]};
      }
    } else if (IsMinimapModel(m, model)) {
      const auto map = MapPose(m);
      if (Valid(map)) {
        const auto p = Place(m, map);
        if (p.X != 0.0F || p.Y != 0.0F || p.Scale != 1.0F)
          t = Transform{p.X, p.Y, p.Scale, p.Scale, p.AnchorX, p.AnchorY};
      }
    }
    if (!t) return;
    std::array<float, 12> v{};
    if (!ReadFloats(m, view, v)) return;
    const float tx = t->X + t->AnchorX * (1.0F - t->ScaleX), ty = t->Y + t->AnchorY * (1.0F - t->ScaleY);
    for (unsigned row = 0; row < 3U; ++row) {
      const unsigned i = row * 4U;
      v[i + 3] += v[i] * tx + v[i + 1] * ty;
      v[i] *= t->ScaleX;
      v[i + 1] *= t->ScaleY;
    }
    for (unsigned i = 0; i < 12U; ++i) m.Write32(view + i * 4U, std::bit_cast<U32>(v[i]));
  }

  // hud_hooks.h LoadingRect: the throbber's fresh rectangle {top, bottom,
  // left, right}, scaled about its centre and moved; only on the upper screen
  // queue's exact native rectangle, so a second pass is left alone.
  template <typename M> void PlaceLoadingIcon(M &m, std::uint32_t controller, std::uint32_t rect) {
    using namespace SariaHudDetail;
    const auto pose = mLayout.Hud[SariaHud::LoadingIcon];
    if (!SariaHud::Valid(pose) || !Pointer(controller, 0x24U) || !Is(m, controller, kLoadingVtable)) return;
    const auto flags = Read(m, controller + 8U), visibility = Read(m, controller + 0x20U);
    if (!flags || (*flags & 255U) != 1U || ((*flags >> 8) & 255U) > 1U || !visibility ||
        ((*visibility >> 8) & 255U) != 1U)
      return;
    std::array<float, 4> bounds{};
    std::array<float, 2> center{};
    if (!ReadFloats(m, rect, bounds) || !ReadFloats(m, controller + 0x14U, center)) return;
    const float half = ((*flags >> 8) & 255U) == 0U ? 8.0F : 16.0F;
    const std::array<float, 4> expected{center[1] - half, center[1] + half, center[0] - half, center[0] + half};
    for (unsigned i = 0; i < 4U; ++i)
      if (std::abs(bounds[i] - expected[i]) > 0.001F) return;
    if (pose.X == 0.0F && pose.Y == 0.0F && pose.Scale == 1.0F) return;
    for (unsigned i = 0; i < 4U; ++i) {
      const float anchor = center[i < 2U ? 1U : 0U];
      const float offset = i < 2U ? pose.Y : pose.X;
      m.Write32(rect + i * 4U, std::bit_cast<U32>(anchor + offset + (bounds[i] - anchor) * pose.Scale));
    }
  }

  // Copies `count` native quads from `first` of a renderer (+0x0C sources,
  // +0x14 UVs, +0x18 colours, +0x1C animation offsets), placed by `t`.
  template <typename M>
  void CopyQuads(M &m, std::uint32_t renderer, unsigned first, unsigned count, const SariaHudDetail::QuadTransform &t,
                 bool stationary, const oot3d::ui::UiTextureIdentity &texture, oot3d::ui::UiPrimitiveRole role,
                 std::uint32_t layer, float opacity, std::vector<oot3d::ui::UiPrimitive> &output) {
    using namespace SariaHudDetail;
    if (!UsablePose(t)) return;
    const U32 positions = Read(m, renderer + 0x0CU).value_or(0U), uvs = Read(m, renderer + 0x14U).value_or(0U),
              colors = Read(m, renderer + 0x18U).value_or(0U), offsets = Read(m, renderer + 0x1CU).value_or(0U);
    for (unsigned q = first; q < first + count; ++q) {
      std::array<float, 12> v{};
      std::array<float, 8> uv{};
      std::array<float, 16> color{};
      std::array<float, 2> shift{};
      if (!ReadFloats(m, positions + q * 48U, v) || !ReadFloats(m, uvs + q * 32U, uv) ||
          !ReadFloats(m, colors + q * 64U, color) || !ReadFloats(m, offsets + q * 8U, shift))
        continue;
      if (!stationary)
        for (unsigned i = 0; i < 12U; i += 3U) v[i] += shift[0], v[i + 1] += shift[1];
      if (q >= 63U && q <= 82U) HalvePulse(v);
      if (q >= 59U && q <= 61U)
        // atlas_seams.h MagicWord: the cap's last texel and the one-texel middle.
        for (unsigned c = 0; c < 8U; c += 2U) {
          if ((q == 59U || q == 61U) && uv[c] == 144.0F / 512.0F) uv[c] = 143.5F / 512.0F;
          if (q == 60U && (uv[c] == 142.0F / 512.0F || uv[c] == 143.0F / 512.0F)) uv[c] = 142.5F / 512.0F;
        }
      if (q >= 86U) uv[5] += 1.0F / 256.0F, uv[7] += 1.0F / 256.0F; // As Single Screen's carrot copies.
      if (MoveQuad(v, q - first, t) != QuadFate::Moved) continue;
      Emit(v, uv, color, texture, q == 62U ? oot3d::ui::UiPrimitiveRole::MagicFill : role, q, layer, opacity, output);
    }
  }

  // heart_pulse.h: half the native heartbeat expansion (12 + 2k units square).
  static void HalvePulse(std::array<float, 12> &v) {
    const float minX = std::min({v[0], v[3], v[6], v[9]}), maxX = std::max({v[0], v[3], v[6], v[9]});
    const float minY = std::min({v[1], v[4], v[7], v[10]}), maxY = std::max({v[1], v[4], v[7], v[10]});
    const float w = maxX - minX, h = maxY - minY;
    if (!(w > 12.0F) || w > 20.0F || std::abs(w - h) > 0.01F) return;
    const float change = (w - 12.0F) * 0.25F;
    const float cx = (minX + maxX) * 0.5F, cy = (minY + maxY) * 0.5F;
    for (unsigned i = 0; i < 12U; i += 3U) {
      v[i] += v[i] < cx ? change : -change;
      v[i + 1] += v[i + 1] < cy ? change : -change;
    }
  }

  // The rupee (Main+0x1C) or small key (Main+0x20) counter: its live digits
  // with the icon's group transform, then hud_hooks.h CounterNumberLayout
  // (the icon-to-digit gap and, with HD numbers, their text pose and
  // spacing) and the HD digit cells. `returning`: hud_return.h RupeeDigits,
  // the rupee number the menus parked at y=400 drawn where it returns to.
  template <typename M>
  void CopyCounter(M &m, bool keys, const oot3d::ui::UiTextureIdentity &texture, float opacity, bool returning,
                   std::vector<oot3d::ui::UiPrimitive> &output) {
    using namespace SariaHudDetail;
    using namespace SariaHud;
    const U32 counter = Read(m, kMain + (keys ? 0x20U : 0x1CU)).value_or(0U);
    if (!Pointer(counter, 0x14U)) return;
    const U32 helper = Read(m, counter + 8U).value_or(0U);
    if (!Pointer(helper, 0x20U)) return;
    const U32 count = Read(m, helper).value_or(0U);
    if (count == 0U || count > 4U) return;
    const auto element = keys ? Keys : Rupees;
    const auto &group = mLayout.Hud[element];
    const QuadTransform t{TopPose(group, element), 2.0F, keys ? 151.0F : 111.0F, 320.0F};
    if (!UsablePose(t)) return;
    const auto &style = mLayout.Hud.Style;
    const bool hd = style.HdNumbers && style.Rupees.Enabled;
    const float gap = mLayout.Hud.RupeeNumberGap, spacing = hd ? style.Rupees.Spacing : 0.0F;
    const Pose text = hd ? style.Rupees.Text : Pose{};
    const bool layout = Valid(group) && Valid(text) && std::isfinite(gap) && std::abs(gap) <= 100.0F &&
                        std::isfinite(spacing) && spacing >= -8.0F && spacing <= 24.0F &&
                        (gap != 0.0F || text.X != 0.0F || text.Y != 0.0F || text.Scale != 1.0F || spacing != 0.0F);
    const float ax = 2.0F + 18.0F * group.Scale + t.Pose.X;
    const float ay = (keys ? 151.0F : 111.0F) - group.Scale + t.Pose.Y;
    const U32 digits = Read(m, counter + 4U).value_or(0U);
    const U32 positions = Read(m, helper + 0x0CU).value_or(0U), uvs = Read(m, helper + 0x14U).value_or(0U),
              colors = Read(m, helper + 0x18U).value_or(0U), offsets = Read(m, helper + 0x1CU).value_or(0U);
    for (U32 q = 0; q < count; ++q) {
      std::array<float, 12> v{};
      std::array<float, 8> uv{};
      std::array<float, 16> color{};
      std::array<float, 2> shift{};
      if (!ReadFloats(m, positions + q * 48U, v) || !ReadFloats(m, uvs + q * 32U, uv) ||
          !ReadFloats(m, colors + q * 64U, color) || !ReadFloats(m, offsets + q * 8U, shift))
        continue;
      // 0x002FCB04 collapses the UVs of unused leading digits.
      const auto [u0, u1] = std::minmax({uv[0], uv[2], uv[4], uv[6]});
      const auto [v0, v1] = std::minmax({uv[1], uv[3], uv[5], uv[7]});
      if (u1 <= u0 || v1 <= v0) continue;
      // 0x002EF9B4 parks the rupee number at (20,400) during menus.
      const bool parked = !keys && returning && digits == count && v[0] == 20.0F + 10.0F * float(count - q - 1U) &&
                          v[1] == 400.0F && v[3] - v[0] == 11.0F && v[4] == 400.0F;
      for (unsigned i = 0; i < 12U; i += 3U) v[i] += shift[0], v[i + 1] += shift[1] - (parked ? 290.0F : 0.0F);
      if (MoveQuad(v, 0, t) != QuadFate::Moved) continue;
      if (layout) {
        // Keys can include parked leading cells: use the visible column.
        const float column = keys ? std::clamp(std::round((v[0] - ax) / (10.0F * group.Scale)), 0.0F, float(count - 1U))
                                  : float(count - q - 1U);
        const float dx = group.Scale * (gap + text.X + spacing * column * text.Scale);
        for (unsigned i = 0; i < 12U; i += 3U) {
          v[i] = ax + (v[i] - ax) * text.Scale + dx;
          v[i + 1] = ay + (v[i + 1] - ay) * text.Scale + group.Scale * text.Y;
        }
      }
      Emit(v, uv, color, texture, oot3d::ui::UiPrimitiveRole::CounterDigit, q, 14U, opacity, output);
      if (hd) (void)SariaHudStyle::StyleDigit(output.back(), SariaHudTextures::NumberVariant::Rupees);
    }
  }

  static void Emit(const std::array<float, 12> &v, const std::array<float, 8> &uv, const std::array<float, 16> &color,
                   const oot3d::ui::UiTextureIdentity &texture, oot3d::ui::UiPrimitiveRole role, std::uint32_t quad,
                   std::uint32_t layer, float opacity, std::vector<oot3d::ui::UiPrimitive> &output) {
    oot3d::ui::UiPrimitive p;
    p.subsystem = oot3d::ui::UiSubsystem::GameplayHud;
    p.role = role;
    p.owner_address = SariaHudGuest::kMain;
    p.source_quad = quad;
    p.texture = texture;
    // Vertices: top-left, top-right, bottom-left, bottom-right.
    p.destination = {v[0], v[1], v[3] - v[0], v[7] - v[1]};
    p.uv = SariaHudDetail::HostUv(uv);
    p.color = {color[0], color[1], color[2], std::clamp(color[3], 0.0F, 1.0F) * opacity};
    p.layer = layer;
    p.visible = p.color.alpha > 0.0F && p.destination.width != 0.0F && p.destination.height != 0.0F;
    output.push_back(std::move(p));
  }

  struct MapTextureCache {
    bool Valid = false;
    std::uint32_t Address = 0U, Format = 0U;
    SariaHudDetail::TextureBounds Crop{};
    std::array<std::uint32_t, 64> Sample{};
    std::optional<SariaHudDetail::TextureBounds> Bounds;
  };

  SariaHud::Resolved mLayout;
  // The Switch default (kTopScreenHudScaleDefault) until the compositor's.
  float mSingleScreenHudScale = 0.75F;
  bool mShoulderItems = true;
  SariaHudControlAnchors mAnchors;
  std::atomic<Code> mCode{Code::Unchecked};
  SariaHudFade mFade;
  MapTextureCache mMapCache;
  SariaHudReturn mReturn;
  SariaMinimapFade mMap;
  std::array<std::uint32_t, 16> mMapSaved{};
  bool mMapForcedPending = false;
  bool mMaterialSaved = false;
  std::uint32_t mMaterialModel = 0U, mMaterialAlpha = 0U;
  std::optional<float> mActionCapture;
  std::uint32_t mTraceDraws = 0U, mTraceSeen = 0U;
  float mTraceNative = -1.0F, mTraceVertex = -1.0F;
  bool mPaused = false, mPagesOpen = false, mMinimapShown = true;
  SariaHudButtons::Runtime mButtons;
  SariaHudStyle::CarrotAnimation mCarrots;
  SariaHudStyle::LensPulse mLens;
  std::uint32_t mNumberSurface = 0U;
  std::array<std::uint32_t, 16> mNumberSample{};
  std::uint64_t mNumberRevision = 0U;
  // The HD numbers image being made (PublishHdNumbers).
  std::future<std::shared_ptr<Oot3d::Renderer::TextureSubstitution>> mNumberJob;
};

} // namespace Oot3dNativeGame
