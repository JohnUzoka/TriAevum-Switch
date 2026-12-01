// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the pause maps. Ported from
// SariaUI's world_map.h, world_map_clouds.h, dungeon_sides.h,
// dungeon_parchment.h, dungeon_floor_line.h, map_top_fade.h, map_location.h,
// map_time_tint.h, the maps' parts of pause_header.h, pause_shadow.h
// (MapEdges), pause_menu.h (CopyWorldMapColors, the floor growth) and
// pause_prompts.h (the map prompts' corner) (tgacquin/oot3d-sariaui 40703bf5,
// GPL-2.0-or-later) to the EUR code. The artwork itself (parchments, outline,
// shadows, fades, tints) is composed on the host by oot3d_saria_map_art.h;
// this file reads the guest and draws it, driven by SariaPauseRuntime
// (oot3d_saria_pause.h) inside the routed page draw.
//
// Hooks (all existing block starts, no observed site):
//  - 0x003F9680, the UI model draw's entry (SariaUI's pause_header.h site
//    FirstSVC+1, the same pc): r0 the model.
//     - In the routed page draw, the world map's 30-quad model is replaced
//       by its composed artwork (the map with its outline, on SariaUI's
//       parchment stacks, top fade and time-of-day tint; a 1024x512 RGBA8
//       guest texture) and then its other quads (markers, labels, the
//       location panel) with the native atlas; the 16-quad cloud model by
//       its composed copy (outline, fade, tint); the dungeon atlas, its key
//       and cursor models are split: the parchment (composed with SariaUI's
//       extra pieces), stones and map drawn now, the items, floors and
//       banner kept for after the shadows.
//     - Before the route (the upper UI queue) the location banner, its
//       preview and the dungeon item descriptions are held back and drawn
//       after the header, where the page no longer covers them.
//    Each of our calls returns to the hook pc. The composed images are
//    ready before the page shows (see SariaMaps::Warm and Prefetch); when
//    one is not, the draw makes it and the page holds for it.
//  - 0x0041EECC (oot3d_saria_pause.h's header hook): before the header the
//    dungeon pages' side blocks, the paper's top fade and top shadow, the
//    floor line, the held-back controls and the stones' and paper's edge
//    shadows; after the header title the held-back models and the map
//    prompts' corner.
//  - 0x0042D350 (its DungeonEntrySite 0x42d32c): the dungeon map's
//    entrance clears its 50 atlas offsets at once.
//  - 0x0042D388 (its LocationSetupSite 0x42d364): opening the world map
//    creates the location banner during the entrance (native 0x00441688,
//    which the game otherwise calls after it), every register kept.
//  - 0x0042D55C / 0x0042D574 (its CloseSites 2/3): the dungeon map's exit
//    helper and the world map's exit loop wait for the shared slide.
// Not ported (off in SariaUI's defaults or needing more than a block-start
// hook): the map frame, extension and side shadows, the dungeon particles,
// the dungeon location paper and title (the scene archives' title art), the
// maps' carry and floor holds through unpause (mid-block reads), the
// dungeon brightness (1 in its defaults).

#include "oot3d_game_log.h"
#include "oot3d_guest_ui_mesh.h"
#include "oot3d_saria_map_art.h"
#include "oot3d_saria_pause_detail.h"
#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Oot3dNativeGame {

inline constexpr std::uint32_t kSariaMapsModelDrawPc = 0x003F9680U;      // ldr r1, [pc, #0x30]
inline constexpr std::uint32_t kSariaMapsDungeonEntryPc = 0x0042D350U;   // nop; bl 0x00443430
inline constexpr std::uint32_t kSariaMapsLocationSetupPc = 0x0042D388U;  // vldr s16; mov r4, #0
inline constexpr std::uint32_t kSariaMapsLocationSetupCall = 0x00441688U;
inline constexpr std::uint32_t kSariaMapsDungeonClosePc = 0x0042D55CU;   // nop; bl 0x00442DB8; cmp r0, #0
inline constexpr std::uint32_t kSariaMapsWorldClosePc = 0x0042D574U;     // vldr s16, [pc, #0x100]
inline constexpr std::uint32_t kSariaMapsWorldCloseLiteral = 0x0042D67CU;
inline constexpr std::uint32_t kSariaMapsWorldCloseDonePc = 0x0042D5DCU;
inline constexpr std::uint32_t kSariaMapsWorldCloseWaitPc = 0x0042D69CU;
inline constexpr std::array<std::uint32_t, 5> kSariaMapsHookPcs{kSariaMapsModelDrawPc, kSariaMapsDungeonEntryPc,
                                                                 kSariaMapsLocationSetupPc, kSariaMapsDungeonClosePc,
                                                                 kSariaMapsWorldClosePc};
constexpr bool IsSariaMapsHookPc(std::uint32_t pc) noexcept {
  return std::find(kSariaMapsHookPcs.begin(), kSariaMapsHookPcs.end(), pc) != kSariaMapsHookPcs.end();
}
// The EUR words the maps assume (translated with
// tools/oot3d/sariaui/usa_to_eur_map.py; checked with kSariaPauseCode).
inline constexpr std::array<SariaPauseCodeWord, 18> kSariaMapsCode{{
    {0x003F9680U, 0xE59F1030U}, // model draw and its literal
    {0x003F96B8U, 0x0054C8C8U},
    {0x0042D350U, 0xE320F000U}, // dungeon entrance helper call
    {0x0042D354U, 0xEB005835U},
    {0x0042D388U, 0xED9F8ABBU}, // world map entrance (state 9)
    {0x0042D38CU, 0xE3A04000U},
    {0x00441688U, 0xE92D4070U}, // location banner setup
    {0x0044168CU, 0xE1A05000U},
    {0x0042D55CU, 0xE320F000U}, // dungeon exit helper call
    {0x0042D560U, 0xEB005614U},
    {0x0042D564U, 0xE3500000U},
    {0x0042D574U, 0xED9F8A40U}, // world exit loop and its two exits
    {0x0042D578U, 0xE3A04000U},
    {0x0042D5DCU, 0xE320F000U},
    {0x0042D69CU, 0xE320F000U},
    {0x004596C0U, 0x00587958U}, // the clock's save (map_time_tint.h)
    {0x00459504U, 0xE1D600BCU},
    {0x004EBD6CU, 0x003F9680U},
}};
// The cloud draw 0x002F0E08 and the world draw's map quad (0x0042CEEC
// on), whose geometry SariaMapsDetail::DrawnClouds and DrawnMap predict:
// their tables and the save they read. Checked there (a mismatch only
// stops the prediction; the page then composes its clouds in the draw).
inline constexpr std::array<SariaPauseCodeWord, 17> kSariaMapsCloudDrawCode{{
    {0x002F0E08U, 0xE92D43F0U}, // push {r4-r9, lr}
    {0x002F0E6CU, 0xE5990F50U}, // ldr r0, [r9, #0xF50]: the visited areas
    {0x002F0E88U, 0xE1100001U}, // tst r0, r1
    {0x002F0E8CU, 0x0D8D8A4FU}, // vstreq s16 (0: out)
    {0x002F0E90U, 0x1DCD8A4FU}, // vstrne s17 (320: parked)
    {0x002F0F40U, 0xE5D9100EU}, // ldrb r1, [r9, #0xE]: mirrored
    {0x002F1208U, 0x00587958U}, // the save
    {0x002F120CU, 0x004FAEC4U}, // each cloud's area
    {0x002F1210U, 0x0053CB24U}, // the areas' bits
    {0x002F1214U, 0x43A00000U}, // 320.0
    {0x002F121CU, 0x004D2448U}, // left edges (controller +0xC zero, else)
    {0x002F1220U, 0x004D2488U},
    {0x002F1224U, 0x004D24C8U}, // widths (likewise)
    {0x002F1228U, 0x004D2508U},
    {0x0042CF00U, 0xE5D5100EU}, // the map quad: ldrb r1, [r5, #0xE]
    {0x0042D0D0U, 0x00587958U},
    {0x0042D0D4U, 0x43A00000U},
}};

namespace SariaMapsDetail {
using namespace SariaPauseDetail;
namespace Art = SariaMapArt;
using Rect = SariaPauseShadow::Rect;

inline constexpr U32 kBuiltinCtxbSources = 0x0055B490U;
inline constexpr unsigned kMapPartsSlot = 6U; // menu_map_parts00, 512x256 ETC1A4
inline constexpr U32 kClock = 0x00587964U;

// The builtin menu_map_parts00's pixels (its 208x176 parchment), or 0.
template <typename M> U32 MapPartsPixels(M &m) {
  const U32 source = Read(m, kBuiltinCtxbSources + kMapPartsSlot * 4U).value_or(0U);
  if (!Pointer(source, 0x50U) || !Is(m, source + 0x2CU, 512U | (256U << 16)) ||
      (Read(m, source + 0x30U).value_or(0U) & 0xFFFFU) != 0x675BU)
    return 0U;
  const U32 pixels = Read(m, source + 0x4CU).value_or(0U);
  return Pointer(pixels, 131072U) ? pixels : 0U;
}

template <typename M> std::optional<std::vector<U32>> ReadWords(M &m, U32 address, U32 count) {
  if (!Pointer(address, count * 4U)) return std::nullopt;
  std::vector<U32> words(count);
  for (U32 i = 0; i < count; ++i)
    if (!m.Read32(address + i * 4U, &words[i])) return std::nullopt;
  return words;
}
// A cheap identity of a texture: its address and every 64th word.
template <typename M> std::uint64_t Fingerprint(M &m, U32 address, U32 count) {
  std::uint64_t h = 1469598103934665603ULL ^ address;
  for (U32 i = 0; i < count; i += 64U) {
    U32 word = 0U;
    m.Read32(address + i * 4U, &word);
    h = (h ^ word) * 1099511628211ULL;
  }
  return h;
}
inline void PushKey(std::vector<float> &key, std::uint64_t value) {
  for (unsigned i = 0; i < 4U; ++i) key.push_back(float((value >> (16U * i)) & 0xFFFFU));
}

// map_time_tint.h Read: the clock (Save+0xC, verified against the native
// sun and moon at 0x004594E0) as RGB multipliers.
template <typename M> std::array<float, 3> TimeTint(M &m, bool enabled) {
  if (!enabled || !Is(m, 0x004596C0U, 0x00587958U) || !Is(m, 0x00459504U, 0xE1D600BCU)) return {1.0F, 1.0F, 1.0F};
  const auto clock = Read(m, kClock);
  return clock ? Art::TimeTint(std::uint16_t(*clock)) : std::array{1.0F, 1.0F, 1.0F};
}

// map_location.h Select: 0x0044D13C creates the location preview,
// 0x0044BD54 the parchment, label and name.
template <typename M> std::optional<Part> LocationPart(M &m, U32 model) {
  if (!IsModel(m, model)) return std::nullopt;
  const U32 preview = Read(m, kAction + 0x3CU).value_or(0U);
  if (Pointer(preview, 0xCU) && Is(m, preview + 4U, model)) return LocationMap;
  const U32 banner = Read(m, kAction + 0x38U).value_or(0U);
  if (Pointer(banner, 0x18U) && (Is(m, banner + 4U, model) || Is(m, banner + 0x10U, model))) return LocationBanner;
  return std::nullopt;
}
template <typename M> bool WorldPage(M &m) { return MapPage(m) && Is(m, kMinimap + 0x50U, 0U); }
// Native 0x004422E0 opens messages 0x774..0x776 for the dungeon's boss key,
// compass and map.
template <typename M> bool DungeonDescriptionOpen(M &m) {
  const U32 message = Read(m, kMessage + 0xF40U).value_or(0U);
  return DungeonPage(m) && message >= 0x774U && message <= 0x776U;
}
// pause_header.h DungeonIcons: the boss key, compass and map with the
// banner's Skulltula, one 4-quad model.
template <typename M> bool DungeonIconGroup(M &m, U32 model) {
  const U32 icons = Read(m, kMap + 0x20U).value_or(0U);
  return Pointer(icons, 0x228U) && Is(m, icons + 8U, model) &&
         DungeonQuadPart(m, Read(m, model + 4U).value_or(0U), 3U, 4U) == DungeonSkulltula;
}

// pause_menu.h CopyWorldMapColors: the parchment quads by the map's
// brightness and the clock's tint, the location panel (12..17) by its fade.
template <typename M>
bool CopyWorldMapColors(M &m, const Layout &l, U32 mesh, U32 dst, U32 src, U32 bytes, float locationAlpha) {
  constexpr U32 quads = 30U;
  if (!MapPage(m) || DungeonPage(m) || bytes != quads * 64U || !Pointer(src, bytes) || !Pointer(dst, bytes)) return false;
  const U32 model = Read(m, kMap + 4U).value_or(0U), helper = Read(m, kMap + 0x10U).value_or(0U);
  if (!Is(m, kMap, mesh) || !ModelOf(m, model, mesh) || !Is(m, helper, quads) || !Is(m, helper + 0x18U, src)) return false;
  const float brightness = Art::MapBrightness(l.MapDarkness);
  const auto tint = TimeTint(m, l.WorldMapTimeTint);
  if (brightness == 1.0F && locationAlpha == 1.0F && tint == std::array{1.0F, 1.0F, 1.0F}) return false;
  const U32 uvs = Read(m, helper + 0x14U).value_or(0U);
  if (!Pointer(uvs, quads * 32U)) return false;
  std::array<U32, quads * 16U> colors{};
  for (unsigned i = 0; i < colors.size(); ++i) {
    const auto word = Read(m, src + 4U * i);
    if (!word || !Read(m, dst + 4U * i)) return false;
    colors[i] = *word;
  }
  bool found = false;
  for (unsigned q = 0; q < quads; ++q) {
    if (q >= 12U && q <= 17U && locationAlpha != 1.0F) {
      found = true;
      for (unsigned v = 0; v < 4U; ++v) {
        auto &word = colors[q * 16U + v * 4U + 3U];
        const float alpha = std::bit_cast<float>(word);
        if (!std::isfinite(alpha)) return false;
        word = std::bit_cast<U32>(alpha * locationAlpha);
      }
    }
    std::array<float, 8> uv{};
    if (!ReadFloats(m, uvs + q * 32U, uv)) return false;
    float left = 1, right = 0, top = 1, bottom = 0;
    for (unsigned i = 0; i < 8U; i += 2U) {
      left = std::min(left, uv[i]), right = std::max(right, uv[i]);
      top = std::min(top, uv[i + 1U]), bottom = std::max(bottom, uv[i + 1U]);
    }
    // The parchment crop (markers, labels and tabs elsewhere in the atlas
    // keep their colours).
    if (left < 0 || right > 320.0F / 512 + 0.002F || top < 16.0F / 256 - 0.002F || bottom > 1.002F ||
        (right - left) * 512 < 100 || (bottom - top) * 256 < 100)
      continue;
    found = true;
    for (unsigned v = 0; v < 4U; ++v)
      for (unsigned c = 0; c < 3U; ++c) {
        auto &word = colors[q * 16U + v * 4U + c];
        const float value = std::bit_cast<float>(word);
        if (!std::isfinite(value)) return false;
        word = std::bit_cast<U32>(value * brightness * tint[c]);
      }
  }
  if (!found) return false;
  for (unsigned i = 0; i < colors.size(); ++i) m.Write32(dst + 4U * i, colors[i]);
  return true;
}

// A quad's live position, UV and colour streams.
struct Quad {
  std::array<float, 12> P{};
  std::array<float, 8> Uv{};
  std::array<float, 16> Rgba{};
};
template <typename M> bool ReadQuad(M &m, U32 live, U32 vertices, unsigned q, bool colors, Quad &out) {
  if (!ReadFloats(m, live + q * 48U, out.P) || !ReadFloats(m, live + vertices * 12U + q * 32U, out.Uv)) return false;
  if (!colors) {
    out.Rgba.fill(1.0F);
    return true;
  }
  return ReadFloats(m, live + vertices * 20U + q * 64U, out.Rgba);
}
template <unsigned N> bool Append(GuestUi::QuadGeometry<N> &g, const Quad &q) {
  if (g.Count == N) return false;
  std::copy(q.P.begin(), q.P.end(), g.Positions.begin() + g.Count * 12U);
  std::copy(q.Uv.begin(), q.Uv.end(), g.Uvs.begin() + g.Count * 8U);
  std::copy(q.Rgba.begin(), q.Rgba.end(), g.Colors.begin() + g.Count * 16U);
  ++g.Count;
  return true;
}
inline float MinAlpha(const std::array<float, 16> &rgba) {
  float alpha = 1.0F;
  for (unsigned v = 0; v < 4U; ++v) alpha = std::min(alpha, std::clamp(rgba[v * 4U + 3U], 0.0F, 1.0F));
  return alpha;
}
// A texture's crop from a quad's UVs (V up).
inline Art::Crop UvCrop(const std::array<float, 8> &uv, float width, float height) {
  float u0 = 1, u1 = 0, v0 = 1, v1 = 0;
  for (unsigned i = 0; i < 4U; ++i) {
    u0 = std::min(u0, uv[2U * i]), u1 = std::max(u1, uv[2U * i]);
    v0 = std::min(v0, uv[2U * i + 1U]), v1 = std::max(v1, uv[2U * i + 1U]);
  }
  return {int(std::lround(u0 * width)), int(std::lround((1.0F - v1) * height)), int(std::lround(u1 * width)),
          int(std::lround((1.0F - v0) * height))};
}
inline float Round1024(float x) { return std::round(x * 1024.0F) / 1024.0F; }
inline std::array<float, 4> QuadRect(const std::array<float, 12> &p) {
  return {std::min({p[0], p[3], p[6], p[9]}), std::min({p[1], p[4], p[7], p[10]}), std::max({p[0], p[3], p[6], p[9]}),
          std::max({p[1], p[4], p[7], p[10]})};
}

// dungeon_sides.h ClipFloorRight: the floor art stops at the paper's right
// edge, its UVs and colours cut with it.
inline void ClipFloorRight(Quad &q, float edge) {
  if (!std::isfinite(edge)) return;
  const auto original = q.P;
  const auto tex = q.Uv;
  const auto rgba = q.Rgba;
  for (unsigned i = 0; i < 4U; ++i) {
    if (original[i * 3U] <= edge) continue;
    for (unsigned j = 0; j < 4U; ++j) {
      if (original[j * 3U] >= original[i * 3U] || original[j * 3U + 1U] != original[i * 3U + 1U]) continue;
      const float t = std::clamp((edge - original[j * 3U]) / (original[i * 3U] - original[j * 3U]), 0.0F, 1.0F);
      q.P[i * 3U] = std::lerp(original[j * 3U], original[i * 3U], t);
      for (unsigned c = 0; c < 2U; ++c) q.Uv[i * 2U + c] = std::lerp(tex[j * 2U + c], tex[i * 2U + c], t);
      for (unsigned c = 0; c < 4U; ++c) q.Rgba[i * 4U + c] = std::lerp(rgba[j * 4U + c], rgba[i * 4U + c], t);
      break;
    }
  }
}
// A rectangle of page-unit points through a model's matrix, in upper-screen
// units.
inline Rect ThroughMatrix(const std::array<float, 12> &p, const std::array<float, 12> &matrix) {
  Rect b{1e9F, 1e9F, -1e9F, -1e9F};
  for (unsigned i = 0; i < 4U; ++i) {
    const float x = matrix[0] * p[i * 3U] + matrix[1] * p[i * 3U + 1U] + matrix[2] * p[i * 3U + 2U] + matrix[3];
    const float y = matrix[4] * p[i * 3U] + matrix[5] * p[i * 3U + 1U] + matrix[6] * p[i * 3U + 2U] + matrix[7];
    b.Left = std::min(b.Left, x), b.Right = std::max(b.Right, x);
    b.Top = std::min(b.Top, y), b.Bottom = std::max(b.Bottom, y);
  }
  return SariaPauseShadow::ToTop(b);
}
// dungeon_sides.h Backgrounds: the two map backgrounds (each stacked) in
// upper-screen units.
template <typename M> std::optional<std::array<Rect, 2>> Backgrounds(M &m, const Layout &l, float motionX) {
  const U32 model = Read(m, kUi + 0x10U).value_or(0U), mesh = Read(m, model + 4U).value_or(0U);
  const auto b = ModelBounds(m, LiveVertices(m, mesh), Read(m, Read(m, mesh).value_or(0U) + 0xCU).value_or(0U), model);
  if (!b || b->Left >= b->Right || b->Top >= b->Bottom) return std::nullopt;
  std::array<Rect, 2> out{};
  for (unsigned i = 0; i < 2U; ++i) {
    auto p = l.MapBackgrounds[i];
    p.X += motionX;
    out[i] = SariaPauseShadow::ToTop(*b, p);
    out[i].Top -= 240.0F * kScale * p.Scale;
  }
  return out;
}

// A composition made in the draw, or the clouds' made ahead (the pause can
// reach the map in a few frames), has its rows split over kComposeWorkers
// threads: a game has three cores.
inline constexpr unsigned kComposeWorkers = 3U;
// Milliseconds since `start`, for the log.
inline std::string MillisecondsSince(std::chrono::steady_clock::time_point start) {
  const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  return std::to_string(unsigned(ms + 0.5));
}

// A value made for a key, on a worker thread ahead of its use (Start: host
// copies only) or at its use (Get). Each artwork takes 50-120 ms of a
// desktop core (several times that on the Switch): made at its use the page
// holds (a hitch); made on a worker the draw did not wait for, the native
// map showed for ~0.5 s on a session's first open (smaps.6, user report).
// A value made at its use is never replaced by a worker started before it
// (another key): the draw would make its own again (english.9).
template <class Key, class Value> class Prepared {
public:
  // Whether Start would make `key`: not kept, no worker busy.
  bool Startable(const Key &key) {
    Collect();
    return !Has(key) && !mJob.valid();
  }
  template <class F> void Start(Key key, F &&make) {
    mJobKey = std::move(key);
    mJob = std::async(std::launch::async, std::forward<F>(make));
    mJobStale = false;
  }
  // The value kept for `key` (a finished worker's included), never waiting.
  const Value *Find(const Key &key) {
    Collect();
    return Has(key) ? &*mValue : nullptr;
  }
  // The value kept last, whatever its key.
  const Value *Kept() const { return mValue ? &*mValue : nullptr; }
  // The value for `key`: kept, the worker's (waited for) or `make()` now;
  // nothing when `make` has nothing (the guest's words unreadable). A wait
  // or a make is logged with `name` and the time the page held.
  template <class F> const Value *Get(const Key &key, F &&make, const char *name) {
    Collect();
    if (Has(key)) return &*mValue;
    const auto start = std::chrono::steady_clock::now();
    const bool waited = mJob.valid() && mJobKey == key;
    if (waited) Adopt();
    if (!Has(key)) {
      auto made = make();
      if (!made) return nullptr;
      mValue = std::move(*made), mKey = key;
      mJobStale = mJob.valid();
    }
    WriteGameLog(std::string("saria_maps: ") + name + " held the page " + MillisecondsSince(start) + " ms (" +
                 (waited ? "waited for its worker" : "made in the draw") + ")");
    return &*mValue;
  }

private:
  bool Has(const Key &key) const { return mValue && mKey == key; }
  void Collect() {
    if (mJob.valid() && mJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) Adopt();
  }
  void Adopt() {
    if (auto made = mJob.get(); made && !mJobStale) mValue = std::move(*made), mKey = mJobKey;
    mJobStale = false;
  }
  std::future<std::optional<Value>> mJob;
  Key mJobKey{}, mKey{};
  std::optional<Value> mValue;
  // The worker's value is dropped: the draw made its own since it started.
  bool mJobStale = false;
};
// A composed artwork under a clock's tint (LightingCache::Apply).
struct Tinted {
  std::shared_ptr<const Art::LightingCache> Source;
  std::array<float, 3> Tint{};
  bool operator==(const Tinted &) const = default;
};
using LightingArt = Prepared<std::vector<float>, std::shared_ptr<const Art::LightingCache>>;
using PixelArt = Prepared<std::vector<float>, std::shared_ptr<const Art::Pixels>>;
using TintedArt = Prepared<Tinted, std::shared_ptr<const Art::Pixels>>;
inline std::optional<std::shared_ptr<const Art::Pixels>> ApplyTint(const Tinted &t) {
  return std::make_shared<const Art::Pixels>(t.Source->Apply(t.Tint));
}

// world_map_clouds.h Prepare: what the cloud model's composition reads.
struct CloudScene {
  std::vector<float> Key;
  std::array<Art::CloudQuad, 16> Quads{};
  Art::Crop Crop{};
  bool Reflected = false;
  Rect Map{};
  float Alpha = 0.0F, Z = 0.0F, FadeTop = 0.0F, Brightness = 1.0F;
  U32 Texture = 0U;
};

// The geometry the page's next draw gives the clouds and the map. The
// world draw (only while the page is entered) has the cloud draw 0x002F0E08
// write each cloud's X from its tables (mirrored about 160 when the save's
// +0xE is 1) and park the clouds of the visited areas (the save's +0xF50
// bits) 320 to the right, added by 0x002F9A1C; it writes the map quad's X
// the same way. Until then the meshes keep their constructors' geometry,
// every cloud out: clouds composed ahead from it were never shown and the
// first open composed them again in the draw (held the page 38-50 ms on the
// console, english.8 and int.2). Both uploads (0x0036759C) pass through the
// pages' CopyPositions, which moves them to the Map pose and collapses the
// parked clouds (WorldPageQuad): without it the prediction never matched
// the drawn key (english.9).
template <typename M> std::optional<std::uint16_t> ReadHalf(M &m, U32 address) {
  const auto word = Read(m, address & ~3U);
  if (!word) return std::nullopt;
  return std::uint16_t(*word >> (8U * (address & 2U)));
}
template <typename M> std::optional<bool> MirroredSave(M &m) {
  const auto word = Read(m, 0x00587958U + 0xCU);
  if (!word) return std::nullopt;
  return ((*word >> 16) & 0xFFU) == 1U;
}
// The 16 clouds' positions (TL, TR, BL, BR; X, Y, Z each) after the cloud
// draw of `owner` (the world controller's +0x28) and their upload.
template <typename M>
std::optional<std::array<std::array<float, 12>, 16>> DrawnClouds(M &m, U32 owner, const SariaPause::Layout &l) {
  for (const auto &word : kSariaMapsCloudDrawCode)
    if (!Is(m, word.Address, word.Word)) return std::nullopt;
  constexpr U32 kSave = 0x00587958U, kAreaOf = 0x004FAEC4U, kAreas = 0x004FAEA4U, kBits = 0x0053CB24U;
  constexpr std::array<U32, 2> kLeft{0x004D2448U, 0x004D2488U}, kWidth{0x004D24C8U, 0x004D2508U};
  const auto mirrored = MirroredSave(m);
  const auto visited = Read(m, kSave + 0xF50U), variant = Read(m, owner + 0xCU);
  const U32 base = Read(m, Read(m, owner + 8U).value_or(0U) + 0xCU).value_or(0U);
  if (!mirrored || !visited || !variant) return std::nullopt;
  std::array<std::array<float, 12>, 16> out{};
  for (unsigned q = 0; q < 16U; ++q) {
    auto &p = out[q];
    const auto area = ReadHalf(m, kAreaOf + 2U * q);
    const auto index = area ? ReadHalf(m, kAreas + 2U * *area) : std::nullopt;
    const auto bit = index ? Read(m, kBits + 4U * *index) : std::nullopt;
    const auto left = Read(m, kLeft[*variant != 0U] + 4U * q), width = Read(m, kWidth[*variant != 0U] + 4U * q);
    if (!bit || !left || !width || !ReadFloats(m, base + 48U * q, p)) return std::nullopt;
    const float x = std::bit_cast<float>(*left), w = std::bit_cast<float>(*width);
    const float mirror = (160.0F - x) * 2.0F;
    const float park = (*visited & *bit) != 0U ? 320.0F : 0.0F;
    p[0] = p[6] = (*mirrored ? x + mirror : x) + park;
    p[3] = p[9] = (*mirrored ? x + (mirror - w) : x + w) + park;
    p = WorldPageQuad(p, l);
  }
  return out;
}
// The map quad (the world model's quad 0, `helper` its 30-quad helper)
// after the world draw (X 0..320, mirrored 320..0, plus its offset) and its
// upload.
template <typename M> std::optional<std::array<float, 12>> DrawnMap(M &m, U32 helper, const SariaPause::Layout &l) {
  const auto mirrored = MirroredSave(m);
  std::array<float, 12> p{};
  std::array<float, 2> offset{};
  if (!mirrored || !ReadFloats(m, Read(m, helper + 0xCU).value_or(0U), p) ||
      !ReadFloats(m, Read(m, helper + 0x1CU).value_or(0U), offset))
    return std::nullopt;
  for (unsigned i = 0; i < 4U; ++i) {
    p[3U * i] = ((i & 1U) != 0U) == *mirrored ? 0.0F : 320.0F;
    p[3U * i] += offset[0];
    p[3U * i + 1U] += offset[1];
  }
  return WorldPageQuad(p, l);
}

// world_map_clouds.h Prepare: the cloud `model`'s sprites over the map,
// their texture and the composition's key; nothing when the art is off or
// the model is not the world controller's. `drawn`: the geometry the page's
// next draw gives them (DrawnClouds, DrawnMap) instead of the meshes' own,
// for the composition made ahead.
template <typename M>
std::optional<CloudScene> ObserveClouds(M &m, const SariaPause::Layout &l, U32 model, bool drawn) {
  constexpr U32 quads = 16U, vertices = 64U;
  const U32 owner = Read(m, kMap + 0x28U).value_or(0U);
  if (!l.WorldMapOutline && !l.WorldMapTimeTint && l.MapDarkness == 0.0F && !l.WorldMapTopFade.Enabled)
    return std::nullopt;
  const U32 mesh = Read(m, model + 4U).value_or(0U), helper = Read(m, owner + 8U).value_or(0U);
  if (!Pointer(mesh, 0x1B8U) || !Is(m, owner, mesh) || !Pointer(helper, 0x20U)) return std::nullopt;
  const U32 desc = Read(m, mesh).value_or(0U), flags = Read(m, desc + 0x1CU).value_or(0U);
  const U32 current = Read(m, mesh + 0x124U).value_or(2U);
  if (!Is(m, helper, quads) || !Is(m, desc + 12U, vertices) || (flags & 0x80U) == 0U || (flags & 0x10U) != 0U ||
      !Is(m, mesh + 0x15CU, 256U | (256U << 16)) || !Is(m, mesh + 0x164U, 13U) || current >= 2U)
    return std::nullopt;
  // Descriptor 0x004D2330 has flag 8: a constant colour, no colour stream.
  const bool constantColor = (flags & 8U) != 0U;
  const U32 live = Read(m, mesh + 0x1A0U + current * 4U).value_or(0U), texture = Read(m, mesh + 0x158U).value_or(0U);
  if (!Pointer(live, vertices * (constantColor ? 20U : 36U)) || texture < GuestUi::kLinearHeapBase ||
      texture > GuestUi::kLinearHeapEnd - 65536U)
    return std::nullopt;
  const U32 mapModel = Read(m, kMap + 4U).value_or(0U), mapMesh = Read(m, mapModel + 4U).value_or(0U);
  const U32 mapDesc = Read(m, mapMesh).value_or(0U), mapCurrent = Read(m, mapMesh + 0x124U).value_or(2U);
  const U32 mapHelper = Read(m, kMap + 0x10U).value_or(0U);
  if (!Is(m, kMap, mapMesh) || !Is(m, mapModel, kModelVtable) || !Is(m, mapHelper, 30U) ||
      !Is(m, mapDesc + 12U, 120U) || mapCurrent >= 2U)
    return std::nullopt;
  const U32 mapLive = Read(m, mapMesh + 0x1A0U + 4U * mapCurrent).value_or(0U);
  std::array<float, 12> mapMatrix{}, cloudMatrix{};
  if (!ReadFloats(m, mapModel + 0xCU, mapMatrix) || !ReadFloats(m, model + 0xCU, cloudMatrix)) return std::nullopt;
  const float determinant = cloudMatrix[0] * cloudMatrix[5] - cloudMatrix[1] * cloudMatrix[4];
  if (std::abs(determinant) < 1e-6F) return std::nullopt;
  std::optional<std::array<std::array<float, 12>, 16>> clouds;
  if (drawn && !(clouds = DrawnClouds(m, owner, l))) return std::nullopt;
  CloudScene s;
  s.Texture = texture;
  auto &map = s.Map;
  unsigned found = 0U;
  for (unsigned q = 0; q < 30U; ++q) {
    std::array<float, 8> uv{};
    if (!ReadFloats(m, mapLive + 120U * 12U + q * 32U, uv)) return std::nullopt;
    const auto c = UvCrop(uv, 512.0F, 256.0F);
    if (!SariaMapArt::Valid(c)) continue;
    if (++found != 1U) return std::nullopt;
    std::array<float, 12> p{};
    if (drawn && q == 0U) {
      const auto quad = DrawnMap(m, mapHelper, l);
      if (!quad) return std::nullopt;
      p = *quad;
    } else if (!ReadFloats(m, mapLive + q * 48U, p)) {
      return std::nullopt;
    }
    // The map's bounds in the cloud model's own coordinates.
    for (unsigned i = 0; i < 4U; ++i) {
      const float x = mapMatrix[0] * p[3U * i] + mapMatrix[1] * p[3U * i + 1U] + mapMatrix[2] * p[3U * i + 2U] +
                      mapMatrix[3] - cloudMatrix[3];
      const float y = mapMatrix[4] * p[3U * i] + mapMatrix[5] * p[3U * i + 1U] + mapMatrix[6] * p[3U * i + 2U] +
                      mapMatrix[7] - cloudMatrix[7];
      p[3U * i] = (cloudMatrix[5] * x - cloudMatrix[1] * y) / determinant;
      p[3U * i + 1U] = (cloudMatrix[0] * y - cloudMatrix[4] * x) / determinant;
    }
    const auto b = QuadRect(p);
    map = {b[0], b[1], b[2], b[3]};
    if (map.Right - map.Left < 1.0F || map.Bottom - map.Top < 1.0F) return std::nullopt;
    const float u0 = std::min({uv[0], uv[2], uv[4], uv[6]}), u1 = std::max({uv[0], uv[2], uv[4], uv[6]});
    const float v0 = std::min({uv[1], uv[3], uv[5], uv[7]}), v1 = std::max({uv[1], uv[3], uv[5], uv[7]});
    bool normal = true, mirror = true;
    for (unsigned i = 0; i < 4U; ++i) {
      const float tx = (uv[2U * i] - u0) / (u1 - u0);
      const bool vertical = std::abs(p[3U * i + 1U] - std::lerp(map.Top, map.Bottom, (v1 - uv[2U * i + 1U]) / (v1 - v0))) <= 0.05F;
      normal &= vertical && std::abs(p[3U * i] - std::lerp(map.Left, map.Right, tx)) <= 0.05F;
      mirror &= vertical && std::abs(p[3U * i] - std::lerp(map.Right, map.Left, tx)) <= 0.05F;
    }
    if (!normal && !mirror) return std::nullopt;
    s.Reflected = !normal && mirror;
    s.Crop = c;
  }
  if (found != 1U) return std::nullopt;
  for (unsigned q = 0; q < quads; ++q) {
    Quad v;
    if (!ReadQuad(m, live, vertices, q, !constantColor, v)) return std::nullopt;
    if (clouds) v.P = (*clouds)[q];
    // Board quads are TL, TR, BL, BR; parked clouds stay absent.
    if (std::abs(v.P[1] - v.P[4]) > 0.05F || std::abs(v.P[7] - v.P[10]) > 0.05F || std::abs(v.P[0] - v.P[6]) > 0.05F ||
        std::abs(v.P[3] - v.P[9]) > 0.05F)
      return std::nullopt;
    if (v.P[3] <= v.P[0] || v.P[7] <= v.P[1] || v.P[3] <= map.Left || v.P[0] >= map.Right || v.P[7] <= map.Top ||
        v.P[1] >= map.Bottom)
      continue;
    for (unsigned i = 0; i < 4U; ++i) {
      s.Alpha = std::max(s.Alpha, std::clamp(v.Rgba[4U * i + 3U], 0.0F, 1.0F));
      v.P[3U * i] = std::round((v.P[3U * i] - map.Left) / (map.Right - map.Left) * 4096.0F) / 4096.0F;
      v.P[3U * i + 1U] = std::round((v.P[3U * i + 1U] - map.Top) / (map.Bottom - map.Top) * 4096.0F) / 4096.0F;
    }
    s.Z = v.P[2];
    s.Quads[q] = {v.P, v.Uv, v.Rgba};
  }
  s.Brightness = SariaMapArt::MapBrightness(l.MapDarkness);
  const auto &fade = l.WorldMapTopFade;
  s.FadeTop = map.Top;
  const auto pieces = SariaMapArt::WorldPieces(l);
  if (!pieces.empty()) {
    s.FadeTop = pieces[0].Top;
    for (const auto &p : pieces) s.FadeTop = std::min(s.FadeTop, p.Top);
  }
  auto &key = s.Key;
  key = {float(s.Crop.Left), float(s.Crop.Top), float(s.Crop.Right), float(s.Crop.Bottom), s.Brightness};
  if (fade.Enabled) {
    key.insert(key.end(), {map.Top, map.Bottom, s.FadeTop, fade.Opacity, fade.Height, fade.Y, fade.Softness});
    key.insert(key.end(), fade.Color.begin(), fade.Color.end());
  }
  for (auto &q : s.Quads) {
    for (unsigned i = 0; i < 4U; ++i) q.Rgba[4U * i + 3U] = s.Alpha > 0.0F ? q.Rgba[4U * i + 3U] / s.Alpha : 0.0F;
    for (unsigned i = 0; i < 4U; ++i) key.insert(key.end(), {q.P[3U * i], q.P[3U * i + 1U]});
    key.insert(key.end(), q.Uv.begin(), q.Uv.end());
    key.insert(key.end(), q.Rgba.begin(), q.Rgba.end());
  }
  key.push_back(float(s.Reflected));
  key.push_back(l.WorldMapOutline ? 1.0F : 0.0F);
  PushKey(key, Fingerprint(m, texture, 16384U));
  return s;
}

} // namespace SariaMapsDetail

// The maps' art files: menu_map_parts00's and 01's words
// (SariaMapArt::MapPartsWords; empty: missing) and their folder.
struct SariaMapFiles {
  std::vector<std::uint32_t> Parts, Map;
  std::string Folder;
};

// What the pause runtime knows of the frame.
struct SariaMapsFrame {
  const SariaPause::Layout &Layout;
  bool Drawing = false;  // inside the routed page draw
  bool Compiled = false; // the hook runs in whole-AOT code
  float Progress = 0.0F; // the shared slide (0 out, 1 at rest)
  SariaPause::Motion Motion{};
};

class SariaMaps {
public:
  using U32 = std::uint32_t;
  using State = oot3d::recomp::a32::GuestState;
  static constexpr U32 kHeaderPc = kSariaPauseHeaderPc;
  static constexpr U32 kModelDraw = kSariaMapsModelDrawPc;

  // world_map_assets.cpp Load and Warmup: the world map and dungeon paper
  // composed on a worker thread from the start, from the files `load`
  // (SariaMapFiles()) reads there, long before a map can open.
  template <class Load> void Warm(const SariaPause::Layout &l, Load load) {
    mWarmJob = std::async(std::launch::async, [l, load = std::move(load)] {
      const auto start = std::chrono::steady_clock::now();
      SariaMapFiles files = load();
      const std::string folder = files.Folder.empty() ? "no menu_map_parts files" : files.Folder;
      auto warm = std::make_shared<const SariaMapArt::WarmArt>(
          SariaMapArt::MakeWarmArt(l, std::move(files.Parts), std::move(files.Map)));
      WriteGameLog("saria_maps: " + folder + " art composed in " + SariaMapsDetail::MillisecondsSince(start) +
                   " ms (world map " + (warm->World[0] ? "plain and mirrored" : "missing") + ", dungeon paper " +
                   (warm->Dungeon ? "made" : "missing") + ")");
      return warm;
    }).share();
  }
  // Split screen: another instance's maps take this one's art (read and
  // composed once; same layout).
  void ShareWarm(const SariaMaps &from) {
    mWarmJob = from.mWarmJob;
    mWarm = from.mWarm;
  }

  // The location widgets' entrance and exit (pause_header.h Update), the
  // floor growth, once per routed frame. `pageChanged`: the page changed
  // this frame (shown at rest).
  template <typename M>
  void Advance(M &m, const SariaPause::Layout &l, float progress, bool open, bool pageChanged, float elapsed) {
    using namespace SariaMapsDetail;
    const bool world = WorldPage(m), dungeon = MapPage(m) && Is(m, kMinimap + 0x50U, 1U);
    if (!mPresenting) mMapEntrance = world || dungeon;
    if ((!world && !dungeon) || pageChanged) mMapEntrance = false;
    mPresenting = progress > 0.0F || open;
    const float eased = progress * progress * (3.0F - 2.0F * progress);
    if (open) mEntryAlpha = mMapEntrance ? eased : 1.0F;
    const bool closing = !open && (world || dungeon);
    const float visibility = closing ? std::min(eased, mEntryAlpha) : mEntryAlpha;
    mLocationY = world || dungeon ? -16.0F * (1.0F - visibility) : 0.0F;
    mPanelY = world ? 16.0F * (1.0F - mEntryAlpha) - (closing ? 16.0F * (1.0F - eased) : 0.0F) : 0.0F;
    mLocationAlpha = world || dungeon ? visibility : 1.0F;
    mGrowth.Update(elapsed, dungeon && Read(m, kMap + 0x38U).value_or(0U) != 0U, !open,
                   Read(m, kMap + 0x30U).value_or(5U), DungeonFloorRows(m), l.DungeonFloorGrowth);
    Prefetch(m, l);
  }
  // Not routed: everything at rest for the next opening.
  void Rest() noexcept {
    mPresenting = mMapEntrance = false;
    mEntryAlpha = mLocationAlpha = 1.0F;
    mLocationY = mPanelY = 0.0F;
    mGrowth = {};
  }
  float LocationAlpha() const noexcept { return mLocationAlpha; }
  float PanelY() const noexcept { return mPanelY; }
  std::array<float, 8> FloorScales(const SariaPause::Layout &l) const {
    std::array<float, 8> scales{};
    for (unsigned row = 0; row < scales.size(); ++row) scales[row] = mGrowth.ScaleFor(row, l.DungeonFloorGrowth);
    return scales;
  }

  // The upper screen's target is set: a frame starts; held-back models are
  // collected afresh.
  void BeginFrame() noexcept { mDeferredCount = 0U; }
  // The routed draw starts: this frame's dungeon pieces are collected.
  void BeginRoute() noexcept {
    mUsed = 0U;
    mPaperBounds.reset();
    mBackgrounds.reset();
    mEdges = {};
    mAlpha = 0.0F;
  }

  bool Pending() const noexcept { return mPhase != Phase::Idle; }
  bool InFinish() const noexcept { return mPhase == Phase::Finish; }

  // The pause pages' model view for our held-back models (drawn in the
  // routed span, whose projection spans 320 units over 400). True: handled.
  template <typename M> bool TransformModelView(M &m, U32 view, U32 model, const SariaPause::Layout &l) {
    using namespace SariaMapsDetail;
    // The dungeon icons keep the routed page's view.
    if (mPhase != Phase::Foreground || model != mForegroundModel || DungeonIconGroup(m, model)) return false;
    if (const auto part = LocationPart(m, model)) {
      // map_location.h Transform, the upper screen's model at 0.8 in X.
      const auto p = Valid(l.Parts[*part]) ? l.Parts[*part] : Pose{};
      const auto a = kAnchors[*part];
      const float rise = *part == LocationBanner ? mLocationY : 0.0F;
      Apply(m, view, {p.X * kScale + a[0] * (kScale - 1.0F), p.Y + rise, p.Scale * kScale, p.Scale, a[0], a[1]});
      return true;
    }
    Apply(m, view, {0.0F, 0.0F, kScale, 1.0F, 0.0F, 0.0F});
    if (const auto t = DescriptionTransform(m, model, l.Parts[DungeonDescription], l.DescriptionWidth)) Apply(m, view, *t);
    return true;
  }

  // At kSariaMapsModelDrawPc and the maps' other hooks. The pc to leave the
  // compiled graph at, or nothing (the block runs natively).
  template <typename M> std::optional<U32> Execute(U32 pc, State &state, M &m, const SariaMapsFrame &f) {
    using namespace SariaMapsDetail;
    switch (pc) {
    case kSariaMapsModelDrawPc:
      return ModelDraw(state, m, f);
    case kSariaMapsDungeonEntryPc:
      // pause_header.h EnterDungeon: the entrance helper's last step on the
      // first update (state 7): every atlas offset cleared, the icons shown.
      if (f.Compiled && Routable(m) && DungeonPage(m) && Is(m, kMap + 0x38U, 7U) && Read(m, kMap + 0x44U).value_or(0U) != 0U)
        m.Write32(kMap + 0x44U, 0U);
      return std::nullopt;
    case kSariaMapsLocationSetupPc:
      return LocationSetup(state, m, f);
    case kSariaMapsDungeonClosePc:
    case kSariaMapsWorldClosePc:
      return CloseStep(pc, state, m, f);
    default:
      return std::nullopt;
    }
  }

  // At the header hook, before the header: the dungeon's shadows, line and
  // held-back controls, then the paper's and stones' edge shadows. Nothing
  // when they are done (or there are none): the header goes on.
  template <typename M> std::optional<U32> BeginFinish(State &state, M &m, const SariaMapsFrame &f) {
    if (!SariaPauseDetail::MapPage(m)) return std::nullopt;
    mPhase = Phase::Finish;
    mStep = 0U;
    return NextFinish(state, m, f);
  }
  // After the header title: the held-back models and the map prompts'
  // corner. Nothing when done.
  template <typename M> std::optional<U32> BeginForeground(State &state, M &m, const SariaMapsFrame &f) {
    mPhase = Phase::Foreground;
    mStep = 0U;
    return NextForeground(state, m, f);
  }
  // A call made at the header hook returned there.
  template <typename M> std::optional<U32> Resume(State &state, M &m, const SariaMapsFrame &f) {
    if (mPhase == Phase::Finish) {
      if (mPiece != Piece::None)
        if (const auto next = ResumePiece(state, m)) return next;
      mPiece = Piece::None;
      return NextFinish(state, m, f);
    }
    if (mPhase == Phase::Foreground) {
      if (mPiece != Piece::None) {
        if (const auto next = ResumePiece(state, m)) return next;
        mPiece = Piece::None;
      } else {
        // A held-back model was drawn: its registers and material back.
        state.r = mSaved;
        for (U32 i = 0; i < 4U; ++i) m.Write32(mForegroundModel + 0xF0U + i * 4U, mMaterial[i]);
        mForegroundModel = 0U;
      }
      return NextForeground(state, m, f);
    }
    return std::nullopt;
  }

  // A state load or a new session: nothing in flight survives.
  void Forget() {
    mWorldImage.Forget(), mWorldContents.Forget(), mClouds.Forget(), mParchment.Forget();
    for (auto &mesh : mBacks) mesh.Forget();
    for (auto &mesh : mFronts) mesh.Forget();
    mBlocks.Forget(), mTopFade.Forget(), mTopShadow.Forget(), mFloorLine.Forget(), mEdgeShadows.Forget(),
        mCorner.Forget();
    mPhase = Phase::Idle;
    mSequence = Sequence::None;
    mPiece = Piece::None;
    mEnterDraw = mSetupPending = false;
    mDeferredCount = 0U;
    BeginRoute();
    Rest();
  }

private:
  using Image = GuestUi::Mesh<GuestUi::QuadGeometry<1>, SariaMapArt::kWidth, SariaMapArt::kHeight>;
  using Layer = GuestUi::Mesh<GuestUi::QuadGeometry<50>, 1U, 1U, 0U, true, true>;
  // The shadows as solid bands (SariaMapArt::SolidShadow) and the fades,
  // line and corner shade: one 8x8 solid texture each.
  template <unsigned N> using SolidMesh = GuestUi::Mesh<GuestUi::QuadGeometry<N>, 8U, 8U, 0U, false, true, false>;
  static constexpr unsigned kBands = SariaMapArt::kShadowBands;
  using Lighting = SariaMapArt::LightingCache;

  // The mesh a header-hook sequence is drawing.
  enum class Piece : std::uint8_t { None, Blocks, TopFade, TopShadow, FloorLine, Front, Edges, Corner };
  template <typename M> std::optional<U32> ResumePiece(State &state, M &m) {
    switch (mPiece) {
    case Piece::Blocks: return Track(mBlocks.Resume(m, state));
    case Piece::TopFade: return Track(mTopFade.Resume(m, state));
    case Piece::TopShadow: return Track(mTopShadow.Resume(m, state));
    case Piece::FloorLine: return Track(mFloorLine.Resume(m, state));
    case Piece::Front: return Track(mFronts[mPieceIndex].Resume(m, state));
    case Piece::Edges: return Track(mEdgeShadows.Resume(m, state));
    case Piece::Corner: return Track(mCorner.Resume(m, state));
    case Piece::None: break;
    }
    return std::nullopt;
  }

  enum class Phase : std::uint8_t { Idle, Model, Finish, Foreground };
  enum class Sequence : std::uint8_t { None, WorldImage, WorldContents, Clouds, Parchment, Back };

  std::optional<U32> Track(std::optional<U32> next) {
    if (next && *next == kModelDraw) mEnterDraw = true;
    return next;
  }

  // --- the model draw -----------------------------------------------------
  template <typename M> std::optional<U32> ModelDraw(State &state, M &m, const SariaMapsFrame &f) {
    using namespace SariaMapsDetail;
    // Our own call of the draw (a mesh's or a held-back model's): native.
    if (mEnterDraw) {
      mEnterDraw = false;
      return std::nullopt;
    }
    if (mSequence != Sequence::None) return ResumeSequence(state, m, f);
    if (!f.Compiled) return std::nullopt;
    const U32 model = state.r[0];
    if (!f.Drawing) {
      // The upper UI queue, before the route: hold the location models and
      // the dungeon descriptions back for after the header.
      if (mPresenting && Defer(m, model, f)) return state.r[14];
      return std::nullopt;
    }
    if (!MapPage(m) || !IsModel(m, model)) return std::nullopt;
    if (DungeonPage(m)) return DungeonDraw(state, m, f, model);
    if (Read(m, kMap + 0x38U).value_or(0U) == 0U) return std::nullopt;
    if (Is(m, kMap + 4U, model)) return WorldDraw(state, m, f, model);
    const U32 clouds = Read(m, kMap + 0x28U).value_or(0U);
    if (Pointer(clouds, 0x10U) && Is(m, clouds + 4U, model)) return CloudsDraw(state, m, f, model);
    return std::nullopt;
  }

  // pause_header.h NativeDraw/ForegroundModel.
  template <typename M> bool Defer(M &m, U32 model, const SariaMapsFrame &f) {
    using namespace SariaMapsDetail;
    if (!Routable(m)) return false;
    const auto part = LocationPart(m, model);
    const bool locationVisible = MapPage(m) && (!Closing(m) || (!DungeonPage(m) && f.Progress > 0.0F));
    if (part && !locationVisible) return true; // a stale draw on another page or after the close
    const bool held = (part && locationVisible) ||
                      (!Closing(m) && DungeonDescriptionOpen(m) && MessageElement(m, model).has_value());
    return held && Hold(model);
  }
  // Kept for the foreground once a frame; false when full (drawn natively).
  bool Hold(U32 model) {
    if (std::find(mDeferred.begin(), mDeferred.begin() + mDeferredCount, model) == mDeferred.begin() + mDeferredCount) {
      if (mDeferredCount == mDeferred.size()) return false;
      mDeferred[mDeferredCount++] = model;
    }
    return true;
  }

  // Each guest call of a model-draw sequence returned to the draw's entry.
  template <typename M> std::optional<U32> ResumeSequence(State &state, M &m, const SariaMapsFrame &f) {
    switch (mSequence) {
    case Sequence::WorldImage: {
      if (const auto next = Track(mWorldImage.Resume(m, state))) {
        if (mWorldImage.Drawing()) CopyPose(m, mWorldImage.Model(), mNativeModel);
        return next;
      }
      if (!mWorldImage.Drew()) return End();
      mSequence = Sequence::WorldContents;
      if (const auto first = Track(mWorldContents.Begin(m, state, kModelDraw, mContents, {}, mNativeModel))) return first;
      return End();
    }
    case Sequence::WorldContents:
      if (const auto next = Track(mWorldContents.Resume(m, state))) return next;
      return mWorldContents.Drew() ? Skip(state) : End();
    case Sequence::Clouds:
      if (const auto next = Track(mClouds.Resume(m, state))) {
        if (mClouds.Drawing()) CopyPose(m, mClouds.Model(), mNativeModel);
        return next;
      }
      return mClouds.Drew() ? Skip(state) : End();
    case Sequence::Parchment: {
      if (const auto next = Track(mParchment.Resume(m, state))) {
        if (mParchment.Drawing()) CopyPose(m, mParchment.Model(), mNativeModel);
        return next;
      }
      if (!mParchment.Drew()) {
        // The native atlas stays whole; its controls are not drawn twice.
        mFrontGeometry[mSlot] = {};
        return End();
      }
      if (mBackGeometry.Count == 0U) return Skip(state);
      mSequence = Sequence::Back;
      if (const auto first = Track(mBacks[mSlot].Begin(m, state, kModelDraw, mBackGeometry, {}, mNativeModel))) return first;
      return Skip(state);
    }
    case Sequence::Back:
      if (const auto next = Track(mBacks[mSlot].Resume(m, state))) return next;
      if (mBacks[mSlot].Drew()) return Skip(state);
      mFrontGeometry[mSlot] = {};
      return End();
    case Sequence::None:
      break;
    }
    return End();
  }
  // The sequence ended without replacing the model: its native draw runs.
  std::optional<U32> End() {
    mSequence = Sequence::None;
    mPhase = Phase::Idle;
    return std::nullopt;
  }
  // Replaced: the native draw returns at once.
  std::optional<U32> Skip(const State &state) {
    mSequence = Sequence::None;
    mPhase = Phase::Idle;
    return state.r[14];
  }
  // The generated model shares the native one's transform and material fade.
  template <typename M> static void CopyPose(M &m, U32 model, U32 native) {
    for (U32 at = 0xCU; at <= 0x38U; at += 4U) m.Write32(model + at, SariaPauseDetail::Read(m, native + at).value_or(0U));
    for (U32 at = 0xF0U; at <= 0xFCU; at += 4U) m.Write32(model + at, SariaPauseDetail::Read(m, native + at).value_or(0U));
  }
  template <typename Mesh, typename Geometry, typename M>
  std::optional<U32> StartImage(State &state, M &m, Mesh &mesh, Sequence sequence, const Geometry &geometry,
                                const SariaMapArt::Pixels &pixels, U32 model) {
    mNativeModel = model;
    if (const auto first = Track(mesh.Begin(m, state, kModelDraw, geometry, pixels, model))) {
      mSequence = sequence;
      mPhase = Phase::Model;
      return first;
    }
    return std::nullopt;
  }

  // world_map.h Hook: the 30-quad world map model.
  template <typename M> std::optional<U32> WorldDraw(State &state, M &m, const SariaMapsFrame &f, U32 model) {
    using namespace SariaMapsDetail;
    constexpr U32 quads = 30U, vertices = quads * 4U;
    const auto &l = f.Layout;
    const U32 mesh = Read(m, model + 4U).value_or(0U), helper = Read(m, kMap + 0x10U).value_or(0U);
    const U32 desc = Read(m, mesh).value_or(0U), current = Read(m, mesh + 0x124U).value_or(2U);
    if (!Is(m, model, kModelVtable) || !Is(m, kMap, mesh) || !Is(m, helper, quads) || !Is(m, desc + 12U, vertices) ||
        !Is(m, mesh + 0x15CU, 512U | (256U << 16)) || !Is(m, mesh + 0x164U, 13U) || current >= 2U)
      return std::nullopt;
    const U32 live = Read(m, mesh + 0x1A0U + current * 4U).value_or(0U), texture = Read(m, mesh + 0x158U).value_or(0U);
    const U32 paperPixels = MapPartsPixels(m);
    if (!Pointer(live, vertices * 36U) || texture < GuestUi::kLinearHeapBase ||
        texture > GuestUi::kLinearHeapEnd - 131072U || paperPixels == 0U)
      return std::nullopt;
    // The one map quad (its crop at least 100x100 of the 320x240 art); the
    // others are the contents drawn over the artwork.
    mContents = {};
    Rect map{};
    SariaMapArt::Crop crop{};
    std::array<float, 16> mapColor{};
    float z = 0.0F;
    unsigned found = 0U;
    bool reflected = false;
    for (unsigned q = 0; q < quads; ++q) {
      Quad v;
      if (!ReadQuad(m, live, vertices, q, true, v)) return std::nullopt;
      const auto c = UvCrop(v.Uv, 512.0F, 256.0F);
      if (!SariaMapArt::Valid(c)) {
        Append(mContents, v);
        continue;
      }
      if (++found != 1U) return std::nullopt;
      const auto b = QuadRect(v.P);
      map = {b[0], b[1], b[2], b[3]};
      if (map.Right - map.Left < 1.0F || map.Bottom - map.Top < 1.0F) return std::nullopt;
      // Master Quest reverses the map's horizontal UVs: the same outline
      // and papers, mirrored.
      float u0 = 1, u1 = 0, v0 = 1, v1 = 0;
      for (unsigned i = 0; i < 4U; ++i) {
        u0 = std::min(u0, v.Uv[2U * i]), u1 = std::max(u1, v.Uv[2U * i]);
        v0 = std::min(v0, v.Uv[2U * i + 1U]), v1 = std::max(v1, v.Uv[2U * i + 1U]);
      }
      bool normal = true, mirror = true;
      for (unsigned i = 0; i < 4U; ++i) {
        const float tx = (v.Uv[2U * i] - u0) / (u1 - u0), ty = (v1 - v.Uv[2U * i + 1U]) / (v1 - v0);
        const bool vertical = std::abs(v.P[3U * i + 1U] - std::lerp(map.Top, map.Bottom, ty)) <= 0.05F;
        normal &= vertical && std::abs(v.P[3U * i] - std::lerp(map.Left, map.Right, tx)) <= 0.05F;
        mirror &= vertical && std::abs(v.P[3U * i] - std::lerp(map.Right, map.Left, tx)) <= 0.05F;
      }
      if (!normal && !mirror) return std::nullopt;
      reflected = !normal && mirror;
      map = {Round1024(map.Left), Round1024(map.Top), Round1024(map.Right), Round1024(map.Bottom)};
      crop = c, mapColor = v.Rgba, z = v.P[2];
    }
    if (found != 1U) return std::nullopt;
    const auto tint = TimeTint(m, l.WorldMapTimeTint);
    std::array<float, 3> base{};
    for (unsigned c = 0; c < 3U; ++c) base[c] = std::round(mapColor[c] / tint[c] * 65536.0F) / 65536.0F;
    const SariaMapArt::WorldArtwork artwork(l, SariaMapArt::WorldPieces(l), map, crop, reflected, base);
    auto key = artwork.Key;
    key.push_back(l.WorldMapOutline ? 1.0F : 0.0F);
    PushKey(key, Fingerprint(m, texture, 32768U));
    PushKey(key, Fingerprint(m, paperPixels, 32768U));
    const auto *lighting = mWorldLighting.Get(
        key,
        [&]() -> std::optional<std::shared_ptr<const Lighting>> {
          const auto atlas = ReadWords(m, texture, 32768U), paperWords = ReadWords(m, paperPixels, 32768U);
          if (!atlas || !paperWords) return std::nullopt;
          // The files' art when this is its key and the guest holds their
          // map and paper.
          const char *miss = "no files' art";
          if (const auto *warm = ReadyWarm(true); warm && warm->World[reflected]) {
            miss = warm->WorldKeys[reflected] != artwork.Key || warm->Outline != l.WorldMapOutline ? "another key"
                   : !SariaMapArt::SameTiles(*atlas, warm->Map, SariaMapArt::kWorldMapRegion) ||
                           !SariaMapArt::SameTiles(*paperWords, warm->Parts, SariaMapArt::kPaperRegion)
                       ? "other textures"
                       : nullptr;
            if (miss == nullptr) return warm->World[reflected];
          }
          WriteGameLog(std::string("saria_maps: world map composed in the draw: ") + miss + " (map " +
                       std::to_string(map.Left) + ", " + std::to_string(map.Top) + ", " + std::to_string(map.Right) +
                       ", " + std::to_string(map.Bottom) + "; colour " + std::to_string(base[0]) + ")");
          const auto &r = SariaMapArt::kPaperRegion;
          const auto w = unsigned(r.Right - r.Left), h = unsigned(r.Bottom - r.Top);
          SariaMapArt::Paper paper;
          paper.Set(SariaMapArt::DecodeEtc1a4(*paperWords, 512U, unsigned(r.Left), unsigned(r.Top), w, h), w, h);
          return std::make_shared<const Lighting>(
              artwork.Compose(paper, SariaMapArt::DecodeEtc1a4(*atlas, 512U, 0U, 0U, 320U, 240U),
                              l.WorldMapOutline ? &SariaMapArt::DefaultOutline() : nullptr, kComposeWorkers));
        },
        "world map");
    if (lighting == nullptr) return std::nullopt;
    mWorldReflected = reflected;
    const Tinted tinted{*lighting, tint};
    const auto *pixels = mWorldPixels[reflected].Get(tinted, [&] { return ApplyTint(tinted); }, "world map tint");
    GuestUi::QuadGeometry<1> image;
    const auto &b = artwork.Bounds;
    const float motion = f.Motion.X / kScale;
    image.Positions = {b.Left + motion, b.Top, z, b.Right + motion, b.Top, z, b.Left + motion, b.Bottom, z,
                       b.Right + motion, b.Bottom, z};
    image.Uvs = {0, 0, 1, 0, 0, 1, 1, 1};
    image.Colors.fill(1.0F);
    for (unsigned i = 0; i < 4U; ++i) image.Colors[4U * i + 3U] = mapColor[4U * i + 3U];
    image.Count = 1U;
    return StartImage(state, m, mWorldImage, Sequence::WorldImage, image, **pixels, model);
  }

  // world_map_clouds.h: the world controller's 16-quad cloud model (+0x28),
  // its live geometry after the discovery flags and pause transforms.
  template <typename M> std::optional<U32> CloudsDraw(State &state, M &m, const SariaMapsFrame &f, U32 model) {
    using namespace SariaMapsDetail;
    const auto &l = f.Layout;
    const auto scene = ObserveClouds(m, l, model, false);
    if (!scene) return std::nullopt;
    const auto *lighting = mCloudLighting.Get(
        scene->Key,
        [&]() -> std::optional<std::shared_ptr<const Lighting>> {
          const auto atlas = ReadWords(m, scene->Texture, 16384U);
          if (!atlas) return std::nullopt;
          return ComposeClouds(*scene, *atlas, l, kComposeWorkers);
        },
        "clouds");
    if (lighting == nullptr) return std::nullopt;
    const Tinted tinted{*lighting, TimeTint(m, l.WorldMapTimeTint)};
    const auto *pixels = mCloudPixels.Get(tinted, [&] { return ApplyTint(tinted); }, "clouds tint");
    const auto &map = scene->Map;
    const float z = scene->Z;
    GuestUi::QuadGeometry<1> image;
    image.Positions = {map.Left, map.Top, z, map.Right, map.Top, z, map.Left, map.Bottom, z, map.Right, map.Bottom, z};
    image.Uvs = {0, 0, 1, 0, 0, 1, 1, 1};
    image.Colors.fill(1.0F);
    for (unsigned i = 0; i < 4U; ++i) image.Colors[4U * i + 3U] = scene->Alpha;
    image.Count = 1U;
    return StartImage(state, m, mClouds, Sequence::Clouds, image, **pixels, model);
  }
  // The clouds' composition from their texture's words (host copies).
  static std::shared_ptr<const Lighting> ComposeClouds(const SariaMapsDetail::CloudScene &s, const std::vector<U32> &atlas,
                                                       const SariaPause::Layout &l, unsigned workers) {
    return std::make_shared<const Lighting>(SariaMapArt::ComposeClouds(
        s.Quads, SariaMapArt::DecodeEtc1a4(atlas, 256U, 0U, 0U, 256U, 256U), s.Crop, s.Reflected, s.Map.Top,
        s.Map.Bottom, s.FadeTop, l.WorldMapTopFade, s.Brightness,
        l.WorldMapOutline ? &SariaMapArt::DefaultOutline() : nullptr, workers));
  }

  // dungeon_sides.h NativeDraw: a dungeon model split; its items, floors and
  // banner kept for the finish.
  template <typename M> std::optional<U32> DungeonDraw(State &state, M &m, const SariaMapsFrame &f, U32 model) {
    using namespace SariaMapsDetail;
    const auto &l = f.Layout;
    const U32 mesh = Read(m, model + 4U).value_or(0U), desc = Read(m, mesh).value_or(0U);
    const U32 vertices = Read(m, desc + 0xCU).value_or(0U), current = Read(m, mesh + 0x124U).value_or(2U);
    if (vertices == 0U || vertices % 4U != 0U || vertices > 200U || current >= 2U || mUsed == mFronts.size())
      return std::nullopt;
    const unsigned count = vertices / 4U;
    if (!DungeonQuadPart(m, mesh, 0U, count)) return std::nullopt;
    // The icon group with the banner's Skulltula: held back for after the
    // header, above the side blocks (pause_header.h ForegroundModel).
    if (count == 4U && DungeonQuadPart(m, mesh, 3U, 4U) == DungeonSkulltula)
      return Hold(model) ? std::optional<U32>(state.r[14]) : std::nullopt;
    const auto panels = Backgrounds(m, l, f.Motion.X);
    if (!panels) return std::nullopt;
    const U32 live = Read(m, mesh + 0x1A0U + current * 4U).value_or(0U);
    std::array<float, 12> matrix{};
    if (!ReadFloats(m, model + 0xCU, matrix)) return std::nullopt;
    const bool atlas = count == 50U && DungeonQuadPart(m, mesh, 0U, 50U) == DungeonMap;
    bool parchment = false;
    std::optional<float> floorEdge;
    if (atlas) {
      Quad paper;
      if (!ReadQuad(m, live, vertices, 0U, true, paper)) return std::nullopt;
      parchment = PrepareParchment(m, f, model, mesh, paper);
      const auto &p = parchment ? mParchmentGeometry.Positions : paper.P;
      std::array<float, 12> corners{};
      std::copy(p.begin(), p.begin() + 12, corners.begin());
      floorEdge = std::max({corners[0], corners[3], corners[6], corners[9]}) - (parchment ? 1.0F : 0.0F);
      mPaperBounds = ThroughMatrix(corners, matrix);
      ObserveEdges(m, l, live, matrix, parchment);
    }
    GuestUi::QuadGeometry<50> front, back;
    for (unsigned q = 0; q < count; ++q) {
      const auto part = DungeonQuadPart(m, mesh, q, count);
      if (!part) return std::nullopt;
      Quad v;
      if (!ReadQuad(m, live, vertices, q, true, v)) return std::nullopt;
      if (floorEdge && *part == DungeonFloors) ClipFloorRight(v, *floorEdge);
      if (*part == DungeonItems || *part == DungeonFloors || *part == DungeonBanner) Append(front, v);
      else if (!(*part == DungeonMap && parchment)) Append(back, v);
      if (*part == DungeonMap) mAlpha = MinAlpha(v.Rgba);
    }
    mBackgrounds = panels;
    mSources[mUsed] = model;
    mFrontGeometry[mUsed] = front;
    mSlot = mUsed++;
    mBackGeometry = back;
    mNativeModel = model;
    if (parchment) {
      if (const auto first =
              StartImage(state, m, mParchment, Sequence::Parchment, mParchmentGeometry, *mParchmentPixels, model))
        return first;
      mFrontGeometry[mSlot] = {};
      return std::nullopt; // the native paper if it cannot be drawn
    }
    if (back.Count != 0U) {
      if (const auto first = Track(mBacks[mSlot].Begin(m, state, kModelDraw, back, {}, model))) {
        mSequence = Sequence::Back;
        mPhase = Phase::Model;
        return first;
      }
      mFrontGeometry[mSlot] = {};
      return std::nullopt;
    }
    return state.r[14];
  }

  // dungeon_parchment.h Observe: the paper (quad 0) with SariaUI's extra
  // pieces, composed from the atlas's own paper. False until composed.
  template <typename M> bool PrepareParchment(M &m, const SariaMapsFrame &f, U32 model, U32 mesh, const SariaMapsDetail::Quad &paper) {
    using namespace SariaMapsDetail;
    const auto &l = f.Layout;
    const bool extra = std::any_of(l.DungeonParchments.begin(), l.DungeonParchments.end(),
                                   [](const auto &p) { return p.Enabled && Valid(p.Place); });
    const auto first = l.Parts[DungeonMap];
    const U32 texture = Read(m, mesh + 0x158U).value_or(0U);
    if (!extra || !Valid(first) || !Is(m, Read(m, mesh).value_or(0U) + 12U, 200U) ||
        !Is(m, mesh + 0x15CU, 512U | (256U << 16)) || !Is(m, mesh + 0x164U, 13U) || texture < GuestUi::kLinearHeapBase ||
        texture > GuestUi::kLinearHeapEnd - 131072U)
      return false;
    const float motion = f.Motion.X / kScale;
    Rect raw{1e9F, 1e9F, -1e9F, -1e9F};
    for (unsigned i = 0; i < 4U; ++i) {
      const float x = 160.0F + (paper.P[3U * i] - 160.0F - first.X / kScale - motion) / first.Scale;
      const float y = 120.0F + (paper.P[3U * i + 1U] - 120.0F - first.Y / kScale) / first.Scale;
      raw.Left = std::min(raw.Left, x), raw.Right = std::max(raw.Right, x);
      raw.Top = std::min(raw.Top, y), raw.Bottom = std::max(raw.Bottom, y);
    }
    if (raw.Right - raw.Left < 1.0F || raw.Bottom - raw.Top < 1.0F) return false;
    raw = {Round1024(raw.Left), Round1024(raw.Top), Round1024(raw.Right), Round1024(raw.Bottom)};
    const auto crop = UvCrop(paper.Uv, 512.0F, 256.0F);
    if (crop.Left < 0 || crop.Right > 512 || crop.Top < 0 || crop.Bottom > 256 || crop.Right - crop.Left < 16 ||
        crop.Bottom - crop.Top < 16)
      return false;
    const SariaMapArt::DungeonRecipe recipe(l, raw);
    const auto artKey = SariaMapArt::DungeonKey(recipe, crop);
    auto key = artKey;
    PushKey(key, Fingerprint(m, texture, 32768U));
    const auto *pixels = mParchmentArt.Get(
        key,
        [&]() -> std::optional<std::shared_ptr<const SariaMapArt::Pixels>> {
          const auto atlas = ReadWords(m, texture, 32768U);
          if (!atlas) return std::nullopt;
          // The files' paper when this is its key and the atlas holds it.
          if (const auto *warm = ReadyWarm(true);
              warm && warm->Dungeon && warm->DungeonKey == artKey && SariaMapArt::SameTiles(*atlas, warm->Parts, crop))
            return warm->Dungeon;
          WriteGameLog("saria_maps: dungeon paper composed in the draw");
          const unsigned w = unsigned(crop.Right - crop.Left), h = unsigned(crop.Bottom - crop.Top);
          SariaMapArt::Paper source;
          source.Set(SariaMapArt::DecodeEtc1a4(*atlas, 512U, unsigned(crop.Left), unsigned(crop.Top), w, h), w, h);
          return std::make_shared<const SariaMapArt::Pixels>(recipe.Render(source, kComposeWorkers));
        },
        "dungeon paper");
    if (pixels == nullptr) return false;
    mParchmentPixels = *pixels;
    const auto b = recipe.Bounds();
    const float z = paper.P[2];
    mParchmentGeometry = {};
    mParchmentGeometry.Positions = {b.Left + motion, b.Top, z, b.Right + motion, b.Top, z, b.Left + motion, b.Bottom, z,
                                    b.Right + motion, b.Bottom, z};
    mParchmentGeometry.Uvs = {0, 0, 1, 0, 0, 1, 1, 1};
    mParchmentGeometry.Colors = paper.Rgba;
    mParchmentGeometry.Count = 1U;
    (void)model;
    return true;
  }

  // pause_shadow.h MapEdges::Observe (dungeon): the paper and the stones
  // with their fades.
  template <typename M>
  void ObserveEdges(M &m, const SariaPause::Layout &, U32 live, const std::array<float, 12> &matrix, bool parchment) {
    using namespace SariaMapsDetail;
    const U32 helper = Read(m, kMap + 0x14U).value_or(0U), colors = Read(m, helper + 0x18U).value_or(0U);
    std::array<float, 16> rgba{};
    mEdges.MapAlpha = ReadFloats(m, colors, rgba) ? MinAlpha(rgba) : 0.0F;
    std::array<float, 12> p{};
    if (parchment) {
      const auto &g = mParchmentGeometry.Positions;
      mEdges.Paper = SariaPauseShadow::ToTop({g[0] + 1.0F, g[1] + 1.0F, g[3] - 1.0F, g[7] - 1.0F});
    } else if (ReadFloats(m, live, p)) {
      mEdges.Paper = ThroughMatrix(p, matrix);
    }
    for (unsigned side = 0; side < 2U; ++side) {
      const unsigned q = side + 1U;
      if (!ReadFloats(m, live + q * 48U, p) || !ReadFloats(m, colors + q * 64U, rgba)) continue;
      const auto b = ThroughMatrix(p, matrix);
      if (b.Right <= b.Left || b.Bottom <= b.Top) continue;
      mEdges.Stones[side] = b;
      mEdges.StoneAlpha[side] = MinAlpha(rgba);
    }
  }

  // --- the finish (before the header) -------------------------------------
  template <typename Mesh, typename Geometry, typename M>
  std::optional<U32> StartAt(State &state, M &m, Piece piece, Mesh &mesh, const Geometry &geometry,
                             std::span<const U32> pixels, U32 source, unsigned index = 0U) {
    if (geometry.Count == 0U) return std::nullopt;
    if (const auto first = Track(mesh.Begin(m, state, kHeaderPc, geometry, pixels, source))) {
      mPiece = piece;
      mPieceIndex = index;
      return first;
    }
    return std::nullopt;
  }
  template <unsigned N> static GuestUi::QuadGeometry<N> ToPage(GuestUi::QuadGeometry<N> g) {
    SariaPauseShadow::ToPage(g);
    return g;
  }
  template <typename M> std::optional<U32> NextFinish(State &state, M &m, const SariaMapsFrame &f) {
    using namespace SariaMapsDetail;
    const auto &l = f.Layout;
    const U32 items = Read(m, kItems + 0x20U).value_or(0U);
    const bool dungeon = DungeonPage(m);
    while (true) {
      const unsigned step = mStep++;
      std::optional<U32> first;
      if (step == 0U) {
        if (dungeon && mBackgrounds)
          first = StartAt(state, m, Piece::Blocks, mBlocks,
                          SariaMapArt::SolidShadow(ToPage(SariaMapArt::DungeonBlocksGeometry(l, *mBackgrounds, mAlpha))),
                          SariaMapArt::kBlack8x8, items);
      } else if (step == 1U) {
        if (dungeon && mPaperBounds)
          first = StartAt(state, m, Piece::TopFade, mTopFade,
                          ToPage(SariaMapArt::TopFadeGeometry(l.DungeonMapTopFade, *mPaperBounds, mAlpha)),
                          SariaMapArt::kWhite8x8, items);
      } else if (step == 2U) {
        if (dungeon && mPaperBounds)
          first = StartAt(state, m, Piece::TopShadow, mTopShadow,
                          SariaMapArt::SolidShadow(ToPage(SariaMapArt::DungeonTopShadowGeometry(l, *mPaperBounds, mAlpha))),
                          SariaMapArt::kBlack8x8, items);
      } else if (step == 3U) {
        if (dungeon && mUsed != 0U)
          first = StartAt(state, m, Piece::FloorLine, mFloorLine,
                          ToPage(SariaMapArt::FloorLineGeometry(l, mAlpha, DungeonFloorRows(m))),
                          SariaMapArt::kBlack8x8, items);
      } else if (step < 4U + mFronts.size()) {
        const unsigned i = step - 4U;
        if (i < mUsed) first = StartAt(state, m, Piece::Front, mFronts[i], mFrontGeometry[i], {}, mSources[i], i);
      } else if (step == 4U + mFronts.size()) {
        if (dungeon && l.DungeonEdgeShadows)
          first = StartAt(state, m, Piece::Edges, mEdgeShadows,
                          SariaMapArt::SolidShadow(ToPage(SariaMapArt::DungeonEdgeShadowGeometry(
                              l, mEdges.Paper, mEdges.MapAlpha, mEdges.Stones, mEdges.StoneAlpha))),
                          SariaMapArt::kBlack8x8, items);
      } else {
        mPhase = Phase::Idle;
        return std::nullopt;
      }
      if (first) return first;
    }
  }

  // --- the foreground (after the header) ----------------------------------
  template <typename M> std::optional<U32> NextForeground(State &state, M &m, const SariaMapsFrame &f) {
    using namespace SariaMapsDetail;
    const auto &l = f.Layout;
    while (mStep < mDeferredCount) {
      const U32 model = mDeferred[mStep++];
      if (!IsModel(m, model)) continue;
      // map_location.h Material: the banner by half the clock's tint and
      // the location's fade, its material put back after the draw.
      for (U32 i = 0; i < 4U; ++i) mMaterial[i] = Read(m, model + 0xF0U + i * 4U).value_or(0U);
      if (LocationPart(m, model) == LocationBanner && !DungeonPage(m)) {
        auto tint = TimeTint(m, l.WorldMapTimeTint);
        for (auto &c : tint) c = std::lerp(1.0F, c, 0.5F);
        for (U32 c = 0; c < 4U; ++c) {
          const float value = std::bit_cast<float>(mMaterial[c]) * (c < 3U ? tint[c] : mLocationAlpha);
          if (std::isfinite(value)) m.Write32(model + 0xF0U + c * 4U, std::bit_cast<U32>(value));
        }
      }
      mSaved = state.r;
      mForegroundModel = model;
      state.r[0] = model;
      state.r[14] = kHeaderPc;
      mEnterDraw = true;
      return kModelDraw;
    }
    if (mStep == mDeferredCount) {
      ++mStep;
      const bool corner = MapPage(m) && !Closing(m) && Read(m, kMap + 0x38U).value_or(0U) != 0U;
      if (corner) {
        const auto geometry = ToPage(SariaMapArt::PromptCornerGeometry(DungeonPage(m) ? l.DungeonPromptVignette
                                                                                     : l.WorldPromptVignette,
                                                                       SariaPause::kWideWidth));
        if (const auto first = StartAt(state, m, Piece::Corner, mCorner, geometry, SariaMapArt::kWhite8x8,
                                       Read(m, kItems + 0x20U).value_or(0U)))
          return first;
      }
    }
    mDeferredCount = 0U;
    mPhase = Phase::Idle;
    return std::nullopt;
  }

  // pause_header.h PrepareLocation: on the world map's entrance (state 9)
  // the game's own banner and preview setup (0x00441688, r0 the play
  // state), returning here with every register (VFP too) as it was.
  template <typename M> std::optional<U32> LocationSetup(State &state, M &m, const SariaMapsFrame &f) {
    using namespace SariaMapsDetail;
    if (mSetupPending) {
      mSetupPending = false;
      state.r = mSetupSaved.r, state.vfp = mSetupSaved.vfp;
      state.cpsr = mSetupSaved.cpsr, state.fpscr = mSetupSaved.fpscr;
      return std::nullopt;
    }
    if (!f.Compiled || !Routable(m) || !WorldPage(m) || Closing(m) || !Is(m, kMap + 0x38U, 9U) ||
        !Is(m, kAction + 0x38U, 0U) || !Pointer(state.r[6], 0x108U))
      return std::nullopt;
    const U32 scene = Read(m, state.r[6] + 0x104U).value_or(0U) & 0xFFFFU;
    if (scene < 0x51U || scene > 0x64U) return std::nullopt;
    mSetupSaved = state;
    mSetupPending = true;
    state.r[0] = state.r[6];
    state.r[14] = kSariaMapsLocationSetupPc;
    return kSariaMapsLocationSetupCall;
  }
  // pause_header.h CloseStep (its sites 2/3): on the accepted close the
  // map's exit waits for the shared slide; the dungeon's helper call (pc+4)
  // reports done (r0, resumed at its compare), the world's loop goes on to
  // its exit (its displaced vldr s16 done here).
  template <typename M> std::optional<U32> CloseStep(U32 pc, State &state, M &m, const SariaMapsFrame &f) {
    using namespace SariaMapsDetail;
    if (!f.Compiled || !Routable(m) || !Closing(m)) {
      mCloseHolds = 0U;
      return std::nullopt;
    }
    const bool finished = f.Progress <= 0.0F || ++mCloseHolds > 60U;
    if (pc == kSariaMapsDungeonClosePc) {
      state.r[0] = finished ? 1U : 0U;
      return pc + 8U;
    }
    state.vfp[16] = Read(m, kSariaMapsWorldCloseLiteral).value_or(0U);
    return finished ? kSariaMapsWorldCloseDonePc : kSariaMapsWorldCloseWaitPc;
  }

  // --- the art ahead of the draw -------------------------------------------
  // The files' art (Warm); `wait`: until it is composed.
  const SariaMapArt::WarmArt *ReadyWarm(bool wait) {
    if (mWarmJob.valid() && (wait || mWarmJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
      mWarm = mWarmJob.get();
      mWarmJob = {};
    }
    return mWarm.get();
  }
  // world_map_assets.cpp Warmup, each routed frame: this pause's clock on
  // the world art, and the clouds once the world controller holds them,
  // made on worker threads while another page shows, so the map's first
  // frame finds them. The world art is the one shown last, else the files'
  // (plain and mirrored until a draw tells which); the clouds are those the
  // page's next draw shows (ObserveClouds' `drawn`), counted in the log,
  // made once for each prediction: should the draw's differ, the page keeps
  // its own (english.9 composed both in turn every ~150 ms, 47 fps).
  template <typename M> void Prefetch(M &m, const SariaPause::Layout &l) {
    using namespace SariaMapsDetail;
    const auto tint = TimeTint(m, l.WorldMapTimeTint);
    std::array<std::shared_ptr<const Lighting>, 2> world{};
    if (const auto *kept = mWorldLighting.Kept(); kept && mWorldReflected) world[*mWorldReflected] = *kept;
    else if (const auto *warm = ReadyWarm(false)) world = warm->World;
    for (unsigned r = 0; r < 2U; ++r) {
      const Tinted tinted{world[r], tint};
      if (world[r] && mWorldPixels[r].Startable(tinted)) mWorldPixels[r].Start(tinted, [tinted] { return ApplyTint(tinted); });
    }
    const U32 owner = Read(m, kMap + 0x28U).value_or(0U);
    if (!Pointer(owner, 0x10U)) return;
    auto scene = ObserveClouds(m, l, Read(m, owner + 4U).value_or(0U), true);
    if (!scene || scene->Alpha <= 0.0F) return;
    if (const auto *lighting = mCloudLighting.Find(scene->Key)) {
      const Tinted tinted{*lighting, tint};
      if (mCloudPixels.Startable(tinted)) mCloudPixels.Start(tinted, [tinted] { return ApplyTint(tinted); });
      return;
    }
    if (scene->Key == mCloudAhead || !mCloudLighting.Startable(scene->Key)) return;
    auto atlas = ReadWords(m, scene->Texture, 16384U);
    if (!atlas) return;
    mCloudAhead = scene->Key;
    auto key = scene->Key;
    mCloudLighting.Start(std::move(key), [scene = std::move(*scene), atlas = std::move(*atlas), l]()
                                             -> std::optional<std::shared_ptr<const Lighting>> {
      const auto start = std::chrono::steady_clock::now();
      const auto out = std::count_if(scene.Quads.begin(), scene.Quads.end(), [](const auto &q) { return q.P[3] > q.P[0]; });
      auto lighting = ComposeClouds(scene, atlas, l, kComposeWorkers);
      WriteGameLog("saria_maps: clouds composed ahead in " + MillisecondsSince(start) + " ms (" + std::to_string(out) +
                   " of 16 out)");
      return lighting;
    });
  }

  struct Edges {
    std::optional<SariaPauseShadow::Rect> Paper;
    std::array<std::optional<SariaPauseShadow::Rect>, 2> Stones{};
    std::array<float, 2> StoneAlpha{};
    float MapAlpha = 0.0F;
  };

  Phase mPhase = Phase::Idle;
  Sequence mSequence = Sequence::None;
  bool mEnterDraw = false;
  unsigned mStep = 0U;
  // Held-back upper-queue models.
  std::array<U32, 16> mDeferred{};
  unsigned mDeferredCount = 0U;
  U32 mForegroundModel = 0U;
  std::array<U32, 16> mSaved{};
  std::array<U32, 4> mMaterial{};
  // The location widgets' slide and the floor growth.
  bool mPresenting = false, mMapEntrance = false;
  float mEntryAlpha = 1.0F, mLocationAlpha = 1.0F, mLocationY = 0.0F, mPanelY = 0.0F;
  SariaMapArt::FloorGrowthAnimation mGrowth{};
  // The banner setup's saved state, the exits' holds.
  bool mSetupPending = false;
  State mSetupSaved{};
  unsigned mCloseHolds = 0U;
  // The world map.
  U32 mNativeModel = 0U;
  Image mWorldImage, mClouds, mParchment;
  Layer mWorldContents;
  GuestUi::QuadGeometry<50> mContents{};
  // The art: the files' (Warm), then each artwork as composed and under the
  // clock's tint (the world's plain and mirrored apart).
  std::shared_future<std::shared_ptr<const SariaMapArt::WarmArt>> mWarmJob;
  std::shared_ptr<const SariaMapArt::WarmArt> mWarm;
  SariaMapsDetail::LightingArt mWorldLighting, mCloudLighting;
  // The clouds' key last made ahead (Prefetch: once per prediction).
  std::vector<float> mCloudAhead;
  std::optional<bool> mWorldReflected;
  std::array<SariaMapsDetail::TintedArt, 2> mWorldPixels;
  SariaMapsDetail::TintedArt mCloudPixels;
  SariaMapsDetail::PixelArt mParchmentArt;
  // The dungeon's pieces this frame.
  std::array<Layer, 4> mBacks{}, mFronts{};
  std::array<U32, 4> mSources{};
  std::array<GuestUi::QuadGeometry<50>, 4> mFrontGeometry{};
  GuestUi::QuadGeometry<50> mBackGeometry{};
  unsigned mUsed = 0U, mSlot = 0U;
  GuestUi::QuadGeometry<1> mParchmentGeometry{};
  std::shared_ptr<const SariaMapArt::Pixels> mParchmentPixels;
  std::optional<std::array<SariaPauseShadow::Rect, 2>> mBackgrounds;
  std::optional<SariaPauseShadow::Rect> mPaperBounds;
  float mAlpha = 0.0F;
  Edges mEdges{};
  SolidMesh<4U * kBands> mBlocks;
  SolidMesh<33U> mTopFade, mFloorLine;
  SolidMesh<kBands> mTopShadow;
  SolidMesh<6U * kBands> mEdgeShadows;
  SolidMesh<144U> mCorner;
  Piece mPiece = Piece::None;
  unsigned mPieceIndex = 0U;
};

} // namespace Oot3dNativeGame
