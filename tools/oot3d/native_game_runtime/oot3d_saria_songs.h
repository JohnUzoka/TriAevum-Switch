// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the ocarina's song list on
// the upper screen. Ported from SariaUI's ocarina.h, ocarina_layout.h,
// ocarina_input.h and the song parts of atlas_seams.h (tgacquin/oot3d-sariaui
// 40703bf5, GPL-2.0-or-later) to the EUR code (addresses translated with
// tools/oot3d/sariaui/usa_to_eur_map.py: +0x24 in 0x00419EEC..0x0043668C),
// with SariaUI's shipped presentation.ini [Ocarina] layout.
//
// The game keeps its song list (the ocarina owner 0x005093E4: twelve song
// stones, the staff of the selected song and its name box, one 108-quad
// atlas from menu_okarina_parts00, a cursor and the name's lettering) on
// the 3DS lower screen, which this port never shows; Single Screen draws its
// own song lane and melody browser instead. Under SariaUI that lane stands
// down (its D-pad browse, guide and text too) and SariaUI's list is shown:
//  - Start (Plus) in the playable notes (state 12) enters the native list
//    branch (0x0042642C), B in the list returns to the notes (0x004261B4),
//    at the update's dispatch 0x00425B2C (its site 0); both are taken from
//    the game while the ocarina is out, Start always (never Save);
//  - the list's entrance (states 13/14) is SariaUI's slide instead of the
//    native one: 0x00426640 (its site 5) and 0x00426664 (its site 6);
//  - the stones are laid out in SariaUI's two columns (its Columns), so the
//    D-pad moves through that grid at 0x00425CC8 / 0x00425CFC (its sites 1
//    and 2) and the native cursor (Owner+0x18 / +0x1C, a 4x3 grid) follows;
//  - drawing: in the upper pass, at the UI queue's end 0x0030055C (the
//    pause pages' route, Single Screen's System page boundary) the queue's
//    own call returns there, then the native list draw 0x0042676C is called
//    returning to 0x00300560: that span is a UI view presented over the 16:9
//    view like the pause pages (Fast::Oot3d::IsGlWideHudView). At its entry
//    one guest UI mesh (oot3d_guest_ui_mesh.h, the atlas model's material
//    and texture) draws SariaUI's side panel, the stones' soft shadows and
//    the atlas laid out SariaUI's way, sliding in from the left (the staff
//    and name box rise from below); at 0x00426780 the native atlas draw is
//    skipped and the cursor and the name's lettering follow, posed at the
//    model view (0x003FB910, the HUD's hook). The lower pass's call of the
//    list draw (from 0x0041EE98) returns at once on a routed frame;
//  - the prompts ("Songs +" over "Back B", or "Cancel B" in the notes) and
//    the corner vignette under them are host UI like the pause pages'
//    (DrawSariaSongsPrompts).
// Every hook is an existing block start. While the list is shown or sliding,
// the game's ocarina instruction box (message 0x86E, "Play with ...", and its
// staff) is not drawn: SariaUI hides it during every continuous play (its
// site 7, message draw 0x0042CBCC, a pica_composition gate here), and the
// list's staff and name would otherwise overlap it. Back in the notes the
// box returns; nothing is played while the list is open. Not ported:
// SariaUI's hidden box during the notes themselves and its rolling
// recognizer (its site 8), the ocarina camera's lens easing (site 9), its
// 120 FPS slide capture (ocarina_slide.h's interpolation routes) and the
// title kept through the Back slide (its back_title); song_widescreen.h
// (backdrop zoom for its wider FOV) is not needed.

#include "oot3d_guest_ui_mesh.h"
#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace Oot3dNativeGame {

// The route (the pause pages' boundary and return) and the list draw.
inline constexpr std::uint32_t kSariaSongsRoutePc = 0x0030055CU;       // bl 0x004228D4 (UI queue 5)
inline constexpr std::uint32_t kSariaSongsRouteResumePc = 0x00300560U;
inline constexpr std::uint32_t kSariaSongsQueueCall = 0x004228D4U;
inline constexpr std::uint32_t kSariaSongsDrawPc = 0x0042676CU;        // the list draw: push {r4, lr}
inline constexpr std::uint32_t kSariaSongsLowerDrawReturn = 0x0041EE9CU; // after PauseUi_Draw's bl at 0x0041EE98
inline constexpr std::uint32_t kSariaSongsAtlasPc = 0x00426780U;       // block of the atlas's blx r1 (0x0042678C)
inline constexpr std::uint32_t kSariaSongsAtlasSkipPc = 0x00426790U;
inline constexpr std::uint32_t kSariaSongsDrawEpiloguePc = 0x004267BCU; // pop {r4, pc}
// The owner's update (its sites 0, 1, 2, 5, 6) and the branches it enters.
inline constexpr std::uint32_t kSariaSongsUpdatePc = 0x00425B2CU;      // ldr r0, [r5, #0x14]; state dispatch
inline constexpr std::uint32_t kSariaSongsShowListPc = 0x0042642CU;    // the accepted "Songs" toggle
inline constexpr std::uint32_t kSariaSongsShowNotesPc = 0x004261B4U;   // the accepted return to the notes
inline constexpr std::uint32_t kSariaSongsNavigatePc = 0x00425CC8U;    // nop; bl 0x0033B5D0 (key repeat)
inline constexpr std::uint32_t kSariaSongsNavigateSoundPc = 0x00425CDCU;
inline constexpr std::uint32_t kSariaSongsNavigateDonePc = 0x00425DF0U;
inline constexpr std::uint32_t kSariaSongsAfterSoundPc = 0x00425CFCU;  // ldr r0, [r5, #0x18]
inline constexpr std::uint32_t kSariaSongsBeginListPc = 0x00426640U;   // mov r0, #5 (state 13's end)
inline constexpr std::uint32_t kSariaSongsBeginListResumePc = 0x00426650U;
inline constexpr std::uint32_t kSariaSongsFinishListPc = 0x00426664U;  // mov r0, #4 (state 14's end)
inline constexpr std::uint32_t kSariaSongsFinishListReturn = 0x00425E64U;
inline constexpr std::uint32_t kSariaSongsRefresh = 0x002F663CU;
inline constexpr std::uint32_t kSariaSongsModelViewPc = 0x003FB910U;
// The message draw (ocarina_input.h site 7): its entry, a leaf returning by lr.
inline constexpr std::uint32_t kSariaSongsMessageDrawPc = 0x0042CBCCU; // ldrb r1, [r0, #0xC]
// Block-entry hooks: the list draw, its atlas block, the owner's update and
// the message draw; the model view is the HUD's, the route's return the
// pause pages'.
inline constexpr std::array<std::uint32_t, 10> kSariaSongsHookPcs{
    kSariaSongsDrawPc,     kSariaSongsAtlasPc,       kSariaSongsUpdatePc,
    kSariaSongsNavigatePc, kSariaSongsAfterSoundPc,  kSariaSongsBeginListPc,
    kSariaSongsFinishListPc, kSariaSongsModelViewPc, kSariaSongsRouteResumePc,
    kSariaSongsMessageDrawPc};
inline bool IsSariaSongsHookPc(std::uint32_t pc) {
  return pc == kSariaSongsDrawPc || pc == kSariaSongsAtlasPc || pc == kSariaSongsUpdatePc ||
         pc == kSariaSongsNavigatePc || pc == kSariaSongsAfterSoundPc || pc == kSariaSongsBeginListPc ||
         pc == kSariaSongsFinishListPc || pc == kSariaSongsMessageDrawPc;
}

namespace SariaSongs {

using U32 = std::uint32_t;

inline constexpr U32 kOwner = 0x005093E4U;
inline constexpr U32 kPlayPointer = 0x005043E0U;
inline constexpr U32 kPad = 0x0050AF0CU;
// The message context, its class and the ocarina instruction message's id
// (ocarina_input.h DrawMessage: Message, 0x4ed0a0, +0xf40 == 0x86e).
inline constexpr U32 kMessage = 0x005C1878U;
inline constexpr U32 kMessageVtable = 0x004ED0A0U;
inline constexpr U32 kOcarinaInstructionMessage = 0x086EU;

struct CodeWord {
  U32 Address, Word;
};
// The EUR words assumed (ocarina_input.h CodeMatches, translated, and the
// hooks' own blocks and branch targets).
inline constexpr std::array<CodeWord, 32> kCode{{
    {0x0030055CU, 0xEB0488DCU}, // the route: bl 0x004228D4
    {0x00300560U, 0xE1A00005U},
    {0x0041EE98U, 0xEB001E33U}, // PauseUi_Draw's bl 0x0042676C
    {0x0042676CU, 0xE92D4010U}, // the list draw
    {0x00426770U, 0xE59F4048U},
    {0x00426780U, 0xE5940004U},
    {0x0042678CU, 0xE12FFF31U}, // blx r1 (the atlas)
    {0x00426790U, 0xE5940038U},
    {0x004267BCU, 0xE8BD8010U},
    {0x004267C0U, kOwner},
    {0x00425B2CU, 0xE5950014U}, // the update's dispatch
    {0x00425B30U, 0xE3500011U},
    {0x00425CC8U, 0xE320F000U}, // navigation
    {0x00425CCCU, 0xEBFC563FU},
    {0x00425CDCU, 0xE59F323CU},
    {0x00425CFCU, 0xE5950018U},
    {0x00425D00U, 0xE2500001U},
    {0x00425DF0U, 0xE5960284U},
    {0x00426640U, 0xE3A00005U}, // the list's entrance
    {0x00426644U, 0xE5850038U},
    {0x00426650U, 0xE320F000U},
    {0x00426664U, 0xE3A00004U},
    {0x00426668U, 0xE5850014U},
    {0x00425E64U, 0xE320F000U},
    {0x002F663CU, 0xE92D4FF0U},
    {0x0042642CU, 0xE5950010U}, // the accepted toggles
    {0x004261B4U, 0xE5950010U},
    {0x004263ECU, 0x00006016U},
    {0x00425F14U, kOwner},      // the owner literal of the update
    {0x004267A4U, 0x1BFB5462U}, // blne 0x002FB934 (the cursor)
    {0x0042CBCCU, 0xE5D0100CU}, // the message draw: ldrb r1, [r0, #0xC]
    {0x0042CBD0U, 0xE3510000U},
}};

inline bool Pointer(U32 address, U32 bytes) {
  return address >= 0x00100000U && (address & 3U) == 0U && address <= 0x3FFFFFFFU - bytes;
}
template <typename M> std::optional<U32> Read(M &m, U32 address) {
  U32 value = 0U;
  if (!m.Read32(address, &value)) return std::nullopt;
  return value;
}
template <typename M> bool Is(M &m, U32 address, U32 expected) { return Read(m, address) == expected; }
template <typename M, std::size_t N> bool ReadFloats(M &m, U32 address, std::array<float, N> &values) {
  if (!Pointer(address, static_cast<U32>(N * 4U))) return false;
  for (std::size_t i = 0; i < N; ++i) {
    const auto word = Read(m, address + static_cast<U32>(i * 4U));
    if (!word) return false;
    values[i] = std::bit_cast<float>(*word);
    if (!std::isfinite(values[i]) || std::abs(values[i]) > 100000.0F) return false;
  }
  return true;
}

// ---- Layout (ocarina_layout.h, presentation.ini [Ocarina]) ----

inline constexpr unsigned kQuadCount = 108U, kShadowLayers = 5U, kAtlasDrawOffset = 2U + 12U * kShadowLayers;
inline constexpr unsigned kDrawQuadCount = kQuadCount + kAtlasDrawOffset;
enum Part : unsigned { Stones, Notes, Name, PartCount };
struct Pose {
  float X = 0, Y = 0, Scale = 1;
};
struct Vignette {
  bool Enabled = true;
  float Strength = 0.53F, Width = 156.0F, Height = 109.0F, Softness = 0.76F, X = 0.0F, Y = 0.0F;
};
struct Layout {
  std::array<Pose, PartCount> Parts{};
  Vignette PromptVignette;
  float PanelRight = 107.8F, PanelOpacity = 1.0F, PanelBorder = 5.0F;
  bool TwoColumns = true, BottomPanels = true;
  float RowSpacing = 8.6F, ColumnSpacing = 6.4F, StoneSize = 1.0F;
  unsigned Columns() const { return TwoColumns ? 2U : 3U; }
};
inline Layout DefaultLayout() {
  Layout l;
  l.Parts[Stones] = {-156.0F, -14.0F, 0.63F};
  l.Parts[Notes] = {33.0F, 169.4F, 0.92F};
  l.Parts[Name] = {31.8F, -57.0F, 0.66F};
  return l;
}
inline bool Valid(const Pose &p) {
  return std::isfinite(p.X) && std::abs(p.X) <= 400.0F && std::isfinite(p.Y) && std::abs(p.Y) <= 240.0F &&
         std::isfinite(p.Scale) && p.Scale >= 0.1F && p.Scale <= 4.0F;
}

// screen_model_hooks.h Transform: about an anchor, then moved.
struct Transform {
  float X = 0, Y = 0, ScaleX = 1, ScaleY = 1, AnchorX = 0, AnchorY = 0;
  bool Anchored = false;
};
inline constexpr Transform kHidden{0, 0, 0, 0, 0, 0, true};

// ocarina.h Transform: a part (a stone by its native row-major index) from
// the lower screen's 320 units onto the upper screen's 400.
inline Transform PartTransform(const Layout &l, unsigned part, unsigned stone = 0U) {
  if (part >= PartCount || !Valid(l.Parts[part])) return kHidden;
  auto p = l.Parts[part];
  float ax = 160.0F, ay = part == Notes ? 36.0F : 220.0F, tx = 200.0F, ty = ay;
  if (part == Stones) {
    if (stone >= 12U) return kHidden;
    ax = 52.0F + 72.0F * float(stone % 4U);
    ay = 90.0F + 44.0F * float(stone / 4U);
    const unsigned columns = l.Columns(), rows = 12U / columns;
    tx = 200.0F + (float(stone % columns) - float(columns - 1U) / 2.0F) * (72.0F + l.ColumnSpacing) * p.Scale;
    ty = 134.0F + (float(stone / columns) - float(rows - 1U) / 2.0F) * (44.0F + l.RowSpacing) * p.Scale;
    p.Scale *= l.StoneSize;
  }
  return {tx - ax + p.X, ty - ay + p.Y, p.Scale, p.Scale, ax, ay, true};
}

// screen_model_hooks.h Apply: the transform folded into a model's view.
template <typename M> bool ApplyTransform(M &m, U32 view, U32 model, const Transform &t) {
  std::array<float, 12> v{}, mm{};
  if (!ReadFloats(m, view, v) || !ReadFloats(m, model + 0xCU, mm)) return false;
  const float ax = t.Anchored ? t.AnchorX : mm[3], ay = t.Anchored ? t.AnchorY : mm[7];
  const float tx = t.X + ax * (1.0F - t.ScaleX), ty = t.Y + ay * (1.0F - t.ScaleY);
  for (unsigned row = 0; row < 3U; ++row) {
    const unsigned i = row * 4U;
    v[i + 3U] += v[i] * tx + v[i + 1U] * ty;
    v[i] *= t.ScaleX;
    v[i + 1U] *= t.ScaleY;
  }
  for (unsigned i = 0; i < 12U; ++i) m.Write32(view + i * 4U, std::bit_cast<U32>(v[i]));
  return true;
}

// ---- The owner's state (ocarina_input.h) ----

// The list's state while gameplay (scene type 0x0203) runs without a pause,
// transition, or dialogue-owned ocarina action; 0 otherwise. 1..16: 4 the
// list, 12 the playable notes, 13 and 14 the entrance from the notes, 2/10/11
// the exits.
// Dialogue-owned ocarina actions (teaching/playback 2..27, 40, 42..45 — same
// predicate as ReadTopScreenOcarinaUiActive, 3.2.2 0x005CD63C) draw their own
// staff inside the dialogue box, so SariaUI's song list and prompts stand down.
template <typename M> U32 State(M &m) {
  const U32 play = Read(m, kPlayPointer).value_or(0U);
  if (!Pointer(play, 0x7F28U) || (Read(m, play + 0x100U).value_or(0U) & 0xFFFFU) != 0x0203U ||
      (Read(m, play + 0x5C2CU).value_or(0U) & 0xFF00U) != 0U || (Read(m, play + 0x7F10U).value_or(0U) & 0xFF0000U) != 0U)
    return 0U;
  const U32 ocarinaAction = Read(m, play + 0x2B80U).value_or(0U) & 0xFFFFU;
  if ((ocarinaAction >= 2U && ocarinaAction <= 27U) ||
      (ocarinaAction >= 40U && ocarinaAction <= 45U && ocarinaAction != 41U))
    return 0U;
  const U32 state = Read(m, kOwner + 0x14U).value_or(0U);
  return state <= 16U ? state : 0U;
}
inline bool List(U32 state) {
  return state == 1U || state == 2U || state == 3U || state == 4U || state == 6U || state == 7U || state == 10U ||
         state == 14U;
}
inline bool Opening(U32 state) { return state == 1U || state == 13U || state == 14U; }
inline bool Closing(U32 state) { return state == 2U || state == 10U || state == 11U; }
template <typename M> bool Ready(M &m) {
  const U32 state = State(m);
  return (state == 4U || state == 12U) && Is(m, kOwner + 0x44U, 1U);
}

// ---- The atlas (ocarina.h) ----

template <unsigned Capacity> using Geometry = GuestUi::QuadGeometry<Capacity>;
using Atlas = Geometry<kQuadCount>;
using DrawGeometry = Geometry<kDrawQuadCount>;

// 3..14 the stones' dark placeholders, 18..29 the learned stones, 0..2 the
// staff, 39..46 its notes, 35..37 the name box.
constexpr unsigned QuadPart(unsigned q) {
  if ((q >= 3U && q <= 14U) || (q >= 18U && q <= 29U)) return Stones;
  if (q <= 2U || (q >= 39U && q <= 46U)) return Notes;
  if (q >= 35U && q <= 37U) return Name;
  return PartCount;
}
// Native quads are column-major, the selection row-major.
constexpr unsigned StoneIndex(unsigned q) {
  const unsigned n = q >= 18U ? q - 18U : q - 3U;
  return n / 3U + 4U * (n % 3U);
}

// atlas_seams.h SongNoteUVs: each note is its own 16x16 cell of the
// 512x256 atlas; the crop is clamped inside it.
inline void SongNoteUvs(std::span<float, 8> uv) {
  for (unsigned axis = 0; axis < 2U; ++axis) {
    float lo = 1, hi = 0;
    for (unsigned v = 0; v < 4U; ++v) {
      if (!std::isfinite(uv[v * 2U + axis])) return;
      lo = std::min(lo, uv[v * 2U + axis]);
      hi = std::max(hi, uv[v * 2U + axis]);
    }
    const float dimension = axis ? 256.0F : 512.0F, half = 0.5F / dimension;
    if (lo < 0 || hi > 1 || hi - lo < 2 * half) continue;
    const float first = (std::floor(lo * dimension) + 0.5F) / dimension;
    const float last = (std::ceil(hi * dimension) - 0.5F) / dimension;
    for (unsigned v = 0; v < 4U; ++v) uv[v * 2U + axis] = std::clamp(uv[v * 2U + axis], first, last);
  }
}
// atlas_seams.h SongPanelWord: the staff's and the name box's edge texels.
inline float SongPanelUv(unsigned q, unsigned component, float uv) {
  if (q <= 2U) {
    if (component % 2U) {
      if (uv == 1.0F - 192.0F / 256.0F) return 1.0F - 192.5F / 256.0F;
      if (uv == 0.0F) return 0.5F / 256.0F;
    } else {
      if (q == 0U && uv == 56.0F / 512.0F) return 56.5F / 512.0F;
      if (q == 2U && uv == 136.0F / 512.0F) return 135.5F / 512.0F;
      if (q == 1U && (uv == 103.0F / 512.0F || uv == 104.0F / 512.0F)) return 103.5F / 512.0F;
    }
  } else if (component % 2U == 0U) {
    if ((q == 35U || q == 37U) && uv == 224.0F / 512.0F) return 223.5F / 512.0F;
    if (q == 36U && (uv == 222.0F / 512.0F || uv == 223.0F / 512.0F)) return 222.5F / 512.0F;
  }
  return uv;
}

template <typename M> bool HasAtlas(M &m) {
  const U32 model = Read(m, kOwner + 4U).value_or(0U), helper = Read(m, kOwner + 8U).value_or(0U);
  return Pointer(model, 0x1E4U) && Is(m, model, GuestUi::kBoardModelVtable) && Read(m, model + 4U) == Read(m, kOwner) &&
         Is(m, helper, kQuadCount);
}

inline bool VisibleStone(const Atlas &g, unsigned q) {
  float left = INFINITY, right = -INFINITY, top = INFINITY, bottom = -INFINITY;
  float umin = INFINITY, umax = -INFINITY, vmin = INFINITY, vmax = -INFINITY, alpha = 0;
  for (unsigned v = 0; v < 4U; ++v) {
    left = std::min(left, g.Positions[q * 12U + v * 3U]);
    right = std::max(right, g.Positions[q * 12U + v * 3U]);
    top = std::min(top, g.Positions[q * 12U + v * 3U + 1U]);
    bottom = std::max(bottom, g.Positions[q * 12U + v * 3U + 1U]);
    umin = std::min(umin, g.Uvs[q * 8U + v * 2U]);
    umax = std::max(umax, g.Uvs[q * 8U + v * 2U]);
    vmin = std::min(vmin, g.Uvs[q * 8U + v * 2U + 1U]);
    vmax = std::max(vmax, g.Uvs[q * 8U + v * 2U + 1U]);
    alpha = std::max(alpha, g.Colors[q * 16U + v * 4U + 3U]);
  }
  return alpha > 0 && right > left && bottom > top && umax > umin && vmax > vmin;
}

// ocarina.h Atlas: the native atlas (its helper's position, UV and colour
// arrays) laid out SariaUI's way, on the upper screen's 400 units. Parked
// quads stay hidden; `normalize` (the entrance) puts the stones, staff and
// name box at their rest rectangles instead of the native slide's.
template <typename M> Atlas BuildAtlas(M &m, const Layout &l, bool normalize = false) {
  Atlas out;
  const U32 state = State(m);
  if ((!List(state) && state != 13U) || !HasAtlas(m)) return out;
  const U32 helper = Read(m, kOwner + 8U).value_or(0U);
  const U32 positions = Read(m, helper + 0x10U).value_or(0U), uvs = Read(m, helper + 0x14U).value_or(0U),
            colors = Read(m, helper + 0x18U).value_or(0U);
  if (!Pointer(positions, kQuadCount * 48U) || !Pointer(uvs, kQuadCount * 32U) || !Pointer(colors, kQuadCount * 64U))
    return out;
  for (unsigned q = 0; q < kQuadCount; ++q) {
    std::array<float, 12> p{};
    std::array<float, 8> uv{};
    std::array<float, 16> c{};
    if (!ReadFloats(m, positions + q * 48U, p) || !ReadFloats(m, uvs + q * 32U, uv) ||
        !ReadFloats(m, colors + q * 64U, c)) {
      // The game sets only the sizes of unused note quads: their positions
      // and UVs can be garbage. Keep just those as transparent quads.
      if (q >= 39U && q <= 46U) continue;
      return Atlas{};
    }
    std::copy(p.begin(), p.end(), out.Positions.begin() + q * 12U);
    std::copy(uv.begin(), uv.end(), out.Uvs.begin() + q * 8U);
    std::copy(c.begin(), c.end(), out.Colors.begin() + q * 16U);
  }
  for (unsigned q = 39U; q <= 46U; ++q) SongNoteUvs(std::span<float, 8>{out.Uvs.data() + q * 8U, 8U});
  for (unsigned q : {0U, 1U, 2U, 35U, 36U, 37U})
    for (unsigned c = 0; c < 8U; ++c) out.Uvs[q * 8U + c] = SongPanelUv(q, c, out.Uvs[q * 8U + c]);
  for (unsigned q = 0; q < kQuadCount; ++q) {
    const unsigned part = QuadPart(q);
    const auto t = PartTransform(l, part, part == Stones ? StoneIndex(q) : 0U);
    if (normalize && (part == Stones || q <= 2U || part == Name)) {
      std::array<float, 2> xy{}, size{};
      if (!ReadFloats(m, kOwner + 0x68U + q * 8U, xy) || !ReadFloats(m, kOwner + 0x3C8U + q * 8U, size)) return Atlas{};
      for (unsigned v = 0; v < 4U; ++v) {
        out.Positions[q * 12U + v * 3U] = xy[0] + float(v % 2U) * size[0];
        out.Positions[q * 12U + v * 3U + 1U] = xy[1] + float(v / 2U) * size[1];
      }
    }
    const float x = out.Positions[q * 12U], y = out.Positions[q * 12U + 1U];
    float left = INFINITY, right = -INFINITY, top = INFINITY, bottom = -INFINITY;
    for (unsigned v = 0; v < 4U; ++v) {
      left = std::min(left, out.Positions[q * 12U + v * 3U]);
      right = std::max(right, out.Positions[q * 12U + v * 3U]);
      top = std::min(top, out.Positions[q * 12U + v * 3U + 1U]);
      bottom = std::max(bottom, out.Positions[q * 12U + v * 3U + 1U]);
    }
    const bool hide = part == PartCount || right <= 0 || left >= 320 || bottom <= 0 || top >= 240;
    for (unsigned v = 0; v < 4U; ++v) {
      const unsigned i = q * 12U + v * 3U;
      if (hide) {
        out.Positions[i] = x;
        out.Positions[i + 1U] = y;
        out.Colors[q * 16U + v * 4U + 3U] = 0;
      } else {
        out.Positions[i] = t.AnchorX + (out.Positions[i] - t.AnchorX) * t.ScaleX + t.X;
        out.Positions[i + 1U] = t.AnchorY + (out.Positions[i + 1U] - t.AnchorY) * t.ScaleY + t.Y;
      }
    }
  }
  // A learned stone (18..29) covers a larger placeholder (3..14): its rim
  // would outline the artwork.
  for (unsigned q = 18U; q <= 29U; ++q)
    if (VisibleStone(out, q))
      for (unsigned v = 0; v < 4U; ++v) out.Colors[(q - 15U) * 16U + v * 4U + 3U] = 0;
  out.Count = kQuadCount;
  return out;
}

// The left edge of the 16:9 view on the 400-unit canvas.
inline constexpr float kWideLeftEdge = (400.0F - 240.0F * 16.0F / 9.0F) / 2.0F;

// ocarina.h Travel: how far left the side panel goes to leave the view.
inline float Travel(const Atlas &g, const Layout &l, float left) {
  float right = l.PanelRight;
  for (unsigned q = 0; q < g.Count; ++q)
    for (unsigned v = 0; v < 4U; ++v)
      if (g.Colors[q * 16U + v * 4U + 3U] > 0) right = std::max(right, g.Positions[q * 12U + v * 3U]);
  return std::max(1.0F, right - left + 8.0F);
}
// ocarina.h BottomTravel: how far down the staff and name box go.
inline float BottomTravel(const Atlas &g) {
  float top = 240;
  for (unsigned q = 0; q < g.Count; ++q)
    if (QuadPart(q) == Notes || QuadPart(q) == Name)
      for (unsigned v = 0; v < 4U; ++v)
        if (g.Colors[q * 16U + v * 4U + 3U] > 0) top = std::min(top, g.Positions[q * 12U + v * 3U + 1U]);
  return std::max(0.0F, 241.0F - top);
}

// ocarina.h WithPanel / SplitPanel in one mesh: the side panel (the right
// cap's translucent black fill and its pale border texels), the learned
// stones' soft shadows (their alpha silhouettes, black, five taps), then
// the atlas. The panel, shadows and stones slide by `slide` in x; with
// bottom panels the staff and name box slide by `rise` in y instead.
inline DrawGeometry Compose(const Atlas &g, const Layout &l, float slide, float rise, float left) {
  DrawGeometry out;
  if (g.Count == 0U) return out;
  constexpr float u = 104.0F / 512.0F, v = 1.0F - 192.0F / 256.0F, du = 1.0F / 512.0F, dv = -1.0F / 256.0F;
  const float row = v + 24.5F * dv, edge = std::clamp(l.PanelRight, left + 1.0F, 800.0F);
  const float border = std::clamp(l.PanelBorder, 0.0F, 32.0F);
  out.Add(left + slide, 0, std::max(0.0F, edge - left - border), 240, u + 20.5F * du, row, u + 20.5F * du, row);
  out.Add(edge - border + slide, 0, border, 240, u + 26.5F * du, row, u + 31.5F * du, row);
  for (unsigned i = 3U; i < 32U; i += 4U) out.Colors[i] = std::clamp(l.PanelOpacity, 0.0F, 1.0F);
  constexpr std::array<std::array<float, 2>, kShadowLayers> offsets{{{0, 3}, {-1, 3}, {1, 3}, {0, 2}, {0, 4}}};
  const float scale = PartTransform(l, Stones).ScaleX;
  for (unsigned q = 18U; q <= 29U; ++q)
    for (unsigned tap = 0; tap < kShadowLayers; ++tap) {
      const unsigned dest = out.Count++;
      const bool visible = VisibleStone(g, q);
      std::copy_n(g.Uvs.begin() + q * 8U, 8U, out.Uvs.begin() + dest * 8U);
      for (unsigned k = 0; k < 4U; ++k) {
        out.Positions[dest * 12U + k * 3U] = g.Positions[q * 12U + k * 3U] + slide + offsets[tap][0] * scale;
        out.Positions[dest * 12U + k * 3U + 1U] = g.Positions[q * 12U + k * 3U + 1U] + offsets[tap][1] * scale;
        out.Positions[dest * 12U + k * 3U + 2U] = g.Positions[q * 12U + k * 3U + 2U];
        for (unsigned c = 0; c < 3U; ++c) out.Colors[dest * 16U + k * 4U + c] = 0.0F;
        out.Colors[dest * 16U + k * 4U + 3U] = visible ? g.Colors[q * 16U + k * 4U + 3U] * (tap == 0U ? 0.18F : 0.10F) : 0.0F;
      }
    }
  std::copy(g.Positions.begin(), g.Positions.end(), out.Positions.begin() + kAtlasDrawOffset * 12U);
  std::copy(g.Uvs.begin(), g.Uvs.end(), out.Uvs.begin() + kAtlasDrawOffset * 8U);
  std::copy(g.Colors.begin(), g.Colors.end(), out.Colors.begin() + kAtlasDrawOffset * 16U);
  for (unsigned q = 0; q < kQuadCount; ++q) {
    const bool bottom = l.BottomPanels && (QuadPart(q) == Notes || QuadPart(q) == Name);
    for (unsigned k = 0; k < 4U; ++k) {
      const unsigned i = (kAtlasDrawOffset + q) * 12U + k * 3U;
      if (bottom) out.Positions[i + 1U] += rise;
      else out.Positions[i] += slide;
    }
  }
  out.Count = kDrawQuadCount;
  return out;
}

// ---- Clocks (ocarina.h Slide / Fade; microseconds) ----

struct Slide {
  std::optional<std::int64_t> Time;
  float Progress = 0;
  // The eased amount (0 parked .. 1 in place), 180 ms each way.
  float Advance(std::int64_t now, bool visible) {
    if (!Time || now < *Time) {
      Time = now;
      Progress = 0;
      return 0;
    }
    const float dt = std::clamp(float(now - *Time) / 180000.0F, 0.0F, 1.0F);
    Time = now;
    Progress = std::clamp(Progress + (visible ? dt : -dt), 0.0F, 1.0F);
    return 1.0F - std::pow(1.0F - Progress, 3.0F);
  }
};
struct Fade {
  std::optional<std::int64_t> Time;
  float Alpha = 0;
  float Advance(std::int64_t now, bool visible) {
    if (!Time || now < *Time) {
      Time = now;
      Alpha = 0;
      return Alpha;
    }
    const float dt = std::clamp(float(now - *Time) / 150000.0F, 0.0F, 1.0F);
    Time = now;
    Alpha = std::clamp(Alpha + (visible ? dt : -dt), 0.0F, 1.0F);
    return Alpha;
  }
};

// ocarina.h PromptCorner: the corner vignette under the prompts as a 12x12
// grid of alphas at its 13x13 corners (row-major, top-left first), in units
// of the 16:9 view's height (240): `Left`/`Top` its corner, `Cell` sizes.
struct VignetteGrid {
  bool Visible = false;
  float Left = 0, Top = 0, CellWidth = 0, CellHeight = 0;
  std::array<float, 13U * 13U> Alpha{};
};
inline VignetteGrid PromptVignette(const Vignette &v, float alpha) {
  VignetteGrid g;
  if (!v.Enabled || !std::isfinite(alpha) || alpha <= 0 || !std::isfinite(v.Strength) || !std::isfinite(v.Width) ||
      !std::isfinite(v.Height) || !std::isfinite(v.Softness) || !std::isfinite(v.X) || !std::isfinite(v.Y))
    return g;
  const float strength = std::clamp(v.Strength, 0.0F, 1.0F) * std::clamp(alpha, 0.0F, 1.0F);
  if (strength <= 0) return g;
  const float w = std::clamp(v.Width, 8.0F, 600.0F), h = std::clamp(v.Height, 8.0F, 240.0F);
  const float soft = std::clamp(v.Softness, 0.05F, 1.0F);
  const float right = 240.0F * 16.0F / 9.0F + std::clamp(v.X, -400.0F, 400.0F), bottom = 240.0F + std::clamp(v.Y, -240.0F, 240.0F);
  g.Visible = true;
  g.Left = right - w, g.Top = bottom - h, g.CellWidth = w / 12.0F, g.CellHeight = h / 12.0F;
  for (unsigned y = 0; y <= 12U; ++y)
    for (unsigned x = 0; x <= 12U; ++x) {
      const float nx = 1.0F - float(x) / 12.0F, ny = 1.0F - float(y) / 12.0F;
      const float t = std::clamp((std::hypot(nx, ny) - (1.0F - soft)) / soft, 0.0F, 1.0F);
      g.Alpha[y * 13U + x] = strength * (1.0F - t * t * (3.0F - 2.0F * t));
    }
  return g;
}

// ---- Input (ocarina_input.h Input) ----

// HID bits of the game's buttons.
inline constexpr U32 kButtonB = 2U, kButtonStart = 8U;

struct Input {
  enum class Action : std::uint8_t { None, Songs, Back };
  U32 Previous = 0U, Consumed = 0U;
  Action Pending = Action::None;
  bool NavigationSound = false;

  // The buttons the game is about to see. While the ocarina is out Start is
  // the list's (never Save or the pause menu): in the notes it opens the
  // list; in the list B returns to the notes (held until released). B in
  // the notes stays the game's (it puts the ocarina away).
  template <typename M> void Filter(M &m, U32 &buttons, bool live) {
    const U32 raw = buttons, edges = raw & ~Previous;
    Previous = raw;
    Consumed &= raw;
    const U32 state = live ? State(m) : 0U;
    if (!state) {
      Pending = Action::None;
      Consumed = 0U;
      return;
    }
    Consumed |= raw & kButtonStart;
    if ((edges & kButtonStart) && state == 12U && Ready(m) && Is(m, kOwner + 0x40U, 1U)) Pending = Action::Songs;
    if (List(state)) {
      Consumed |= raw & kButtonB;
      if ((edges & kButtonB) && state == 4U && Ready(m) && Is(m, kOwner + 0x40U, 1U)) Pending = Action::Back;
    }
    buttons &= ~Consumed;
  }

  // At the update's dispatch (0x00425B2C, r5 the owner): enter the
  // accepted native toggle (it owns text, sound and panes). The pc to
  // continue at, or nothing.
  template <typename M> std::optional<U32> Update(M &m, const oot3d::recomp::a32::GuestState &state) {
    NavigationSound = false;
    const auto action = Pending;
    Pending = Action::None;
    if (state.r[5] != kOwner || !Ready(m) || !Is(m, kOwner + 0x40U, 1U)) return std::nullopt;
    const U32 current = Read(m, kOwner + 0x14U).value_or(0U);
    if (action == Action::Songs && current == 12U) return kSariaSongsShowListPc;
    if (action == Action::Back && current == 4U) return kSariaSongsShowNotesPc;
    return std::nullopt;
  }

  // At 0x00426640 (state 13's notes cleanup done): the native entrance
  // pose is evaluated once (Owner+0x38 = 0); SariaUI's slide shows it.
  template <typename M> std::optional<U32> BeginList(M &m, const oot3d::recomp::a32::GuestState &state) {
    if (state.r[5] != kOwner || State(m) != 13U || !Is(m, kOwner + 0x40U, 1U)) return std::nullopt;
    m.Write32(kOwner + 0x38U, 0U);
    return kSariaSongsBeginListResumePc;
  }

  // At 0x00426664 (the entrance's end): the list at rest (state 4) with
  // the selected song's title recreated, then the native refresh
  // (0x002F663C) returning to the update's tail.
  template <typename M> std::optional<U32> FinishList(M &m, oot3d::recomp::a32::GuestState &state) {
    const U32 s = State(m);
    if (state.r[5] != kOwner || (s != 13U && s != 14U) || !Is(m, kOwner + 0x40U, 1U)) return std::nullopt;
    m.Write32(kOwner + 0x14U, 4U);
    m.Write32(kOwner + 0x28U, 0U);
    m.Write32(kOwner + 0x20U, ~U32{0});
    state.r[0] = 4U;
    state.r[14] = kSariaSongsFinishListReturn;
    return kSariaSongsRefresh;
  }

  // At 0x00425CC8 in the list (state 4): one D-pad step (the game's held
  // and repeated directions) through SariaUI's grid of `columns`, written
  // to the native 4x3 cursor; the native move sound plays for a move.
  template <typename M> std::optional<U32> Navigate(M &m, const oot3d::recomp::a32::GuestState &state, unsigned columns) {
    if (state.r[5] != kOwner || State(m) != 4U) return std::nullopt;
    const U32 x = Read(m, kOwner + 0x18U).value_or(4U), y = Read(m, kOwner + 0x1CU).value_or(3U);
    if (x >= 4U || y >= 3U || columns == 0U || 12U % columns != 0U) return std::nullopt;
    const U32 repeat = Read(m, kPad + 0x24U).value_or(0U);
    const U32 keys = (repeat ? repeat : Read(m, kPad + 0x20U).value_or(0U)) & 0xF0U;
    const unsigned rows = 12U / columns, old = x + 4U * y;
    unsigned col = old % columns, row = old / columns;
    if (keys & 0x20U) col = (col + columns - 1U) % columns;
    else if (keys & 0x10U) col = (col + 1U) % columns;
    else if (keys & 0x40U) row = (row + rows - 1U) % rows;
    else if (keys & 0x80U) row = (row + 1U) % rows;
    const unsigned next = row * columns + col;
    m.Write32(kOwner + 0x18U, next % 4U);
    m.Write32(kOwner + 0x1CU, next / 4U);
    NavigationSound = next != old;
    return NavigationSound ? kSariaSongsNavigateSoundPc : kSariaSongsNavigateDonePc;
  }
  // At 0x00425CFC after that sound: past the native left step.
  std::optional<U32> AfterSound() {
    if (!NavigationSound) return std::nullopt;
    NavigationSound = false;
    return kSariaSongsNavigateDonePc;
  }
};

} // namespace SariaSongs

// The prompts the host draws (read by the present thread).
struct SariaSongsPrompts {
  float Alpha = 0.0F;
  bool Songs = false; // "Songs +" shown (the toggle is available)
  bool List = false;  // "Back B" (the list) or "Cancel B" (the notes)
};

class SariaSongsRuntime {
public:
  using U32 = std::uint32_t;

  const SariaSongs::Layout &Layout() const noexcept { return mLayout; }

  template <typename M> bool CodeMatches(M &m) {
    if (mCode == Code::Unchecked) {
      mCode = Code::Matches;
      for (const auto &word : SariaSongs::kCode)
        if (!SariaSongs::Is(m, word.Address, word.Word)) mCode = Code::Differs;
      if (!GuestUi::CodeMatches(m)) mCode = Code::Differs;
    }
    return mCode == Code::Matches;
  }
  bool CodeDiffers() const noexcept { return mCode == Code::Differs; }

  // The ocarina is out (any list or notes state): Single Screen's song lane,
  // browser and Start routing stand down.
  template <typename M> bool OcarinaOut(M &m) { return CodeMatches(m) && SariaSongs::State(m) != 0U; }

  // The window's input poll: the buttons the game will see.
  template <typename M> void FilterButtons(M &m, U32 &buttons) { mInput.Filter(m, buttons, CodeMatches(m)); }

  // At the renderer's target set: the upper screen's (0x400) arms the
  // route once a frame.
  void ObserveTarget(U32 command) noexcept {
    if (command != 0x400U) return;
    mArmed = true;
    mRouted = false;
  }

  // At 0x0030055C (candidate dispatch, after the pause pages declined): the
  // presentation advanced once a frame; with the list shown or sliding the
  // UI queue's call returns here, then the list draw returns to 0x00300560.
  // False: the block runs natively.
  template <typename M>
  bool ExecuteRoute(M &m, oot3d::recomp::a32::GuestState &state, oot3d::recomp::a32::ExecutionResult *result,
                    std::uint32_t *blocksConsumed, std::int64_t nowUs) {
    const auto branch = [&](U32 entry, U32 returnPc) {
      state.r[14] = returnPc;
      state.r[15] = entry;
      *result = {oot3d::recomp::a32::ExitKind::Branch, entry, oot3d::recomp::a32::FallbackReason::None,
                 kSariaSongsRoutePc};
      if (blocksConsumed != nullptr) *blocksConsumed = 1U;
      return true;
    };
    if (!mQueueCalled) {
      if (!mArmed || !CodeMatches(m)) return false;
      mArmed = false;
      if (!Advance(m, nowUs)) return false;
      mQueueCalled = true;
      return branch(kSariaSongsQueueCall, kSariaSongsRoutePc);
    }
    mQueueCalled = false;
    mRouted = true;
    mDrawing = true;
    mNative = false;
    return branch(kSariaSongsDrawPc, kSariaSongsRouteResumePc);
  }
  // At 0x00300560: the routed draw returned.
  void EndRoute() noexcept { mDrawing = mNative = false; }
  bool Drawing() const noexcept { return mDrawing; }

  // At one of IsSariaSongsHookPc's pcs: the pc to leave the compiled graph
  // at, or nothing (the block runs natively with `state`).
  template <typename M>
  std::optional<U32> Execute(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    if (!compiled || !CodeMatches(m)) return std::nullopt;
    switch (pc) {
    case kSariaSongsUpdatePc: return mInput.Update(m, state);
    case kSariaSongsNavigatePc: return mInput.Navigate(m, state, mLayout.Columns());
    case kSariaSongsAfterSoundPc: return mInput.AfterSound();
    case kSariaSongsBeginListPc: return mInput.BeginList(m, state);
    case kSariaSongsFinishListPc: return mInput.FinishList(m, state);
    case kSariaSongsDrawPc:
      if (mMesh.Pending()) return mMesh.Resume(m, state);
      // The list was drawn on the upper screen: the lower pass's returns.
      if (state.r[14] == kSariaSongsLowerDrawReturn && mRouted) return kSariaSongsLowerDrawReturn;
      if (!mDrawing || state.r[14] != kSariaSongsRouteResumePc || mGeometry.Count == 0U) return std::nullopt;
      return mMesh.Begin(m, state, kSariaSongsDrawPc, mGeometry, {},
                         SariaSongs::Read(m, SariaSongs::kOwner + 4U).value_or(0U));
    case kSariaSongsAtlasPc:
      // The native atlas is ours: the cursor and lettering follow, posed,
      // or (closing, a song played) nothing more.
      if (!mDrawing || state.r[4] != SariaSongs::kOwner) return std::nullopt;
      mNative = mDrawNative;
      return mDrawNative ? kSariaSongsAtlasSkipPc : kSariaSongsDrawEpiloguePc;
    case kSariaSongsMessageDrawPc:
      // The instruction box under the list: returns at once (the message
      // keeps updating; recognition, results and B stay native).
      if (!mListShown || state.r[0] != SariaSongs::kMessage || SariaSongs::State(m) == 0U ||
          !SariaSongs::Is(m, SariaSongs::kMessage, SariaSongs::kMessageVtable) ||
          !SariaSongs::Is(m, SariaSongs::kMessage + 0xF40U, SariaSongs::kOcarinaInstructionMessage))
        return std::nullopt;
      return state.r[14];
    default: return std::nullopt;
    }
  }

  // At the model draw's fresh view (0x003FB910) inside the routed draw: the
  // cursor on its stone, the name's lettering with its box. True: handled.
  template <typename M> bool TransformModelView(M &m, U32 view, U32 model) {
    using namespace SariaSongs;
    if (!mNative || !CodeMatches(m)) return false;
    const U32 cursor = Read(m, kOwner + 0xCU).value_or(0U);
    if (cursor != 0U && Is(m, cursor + 4U, model)) {
      const U32 x = Read(m, kOwner + 0x18U).value_or(4U), y = Read(m, kOwner + 0x1CU).value_or(3U);
      if (x >= 4U || y >= 3U || !Is(m, kOwner + 0x28U, 0U)) return ApplyTransform(m, view, model, kHidden);
      // The cursor is parked at (400, 400) until the list's first update.
      const U32 helper = Read(m, cursor + 8U).value_or(0U);
      std::array<float, 12> first{};
      if (!ReadFloats(m, Read(m, helper + 0x10U).value_or(0U), first) || first[0] >= 320 || first[1] >= 240 ||
          first[0] < -32 || first[1] < -32)
        return ApplyTransform(m, view, model, kHidden);
      auto t = PartTransform(mLayout, Stones, x + 4U * y);
      t.X += mOffset;
      return ApplyTransform(m, view, model, t);
    }
    auto t = PartTransform(mLayout, Name);
    if (mLayout.BottomPanels) t.Y += mRise;
    else t.X += mOffset;
    return ApplyTransform(m, view, model, t);
  }

  // The prompts for this frame.
  SariaSongsPrompts Prompts() const noexcept {
    SariaSongsPrompts p;
    p.Alpha = mPromptAlpha.load(std::memory_order_relaxed);
    p.Songs = mPromptSongs.load(std::memory_order_relaxed);
    p.List = mPromptList.load(std::memory_order_relaxed);
    return p;
  }

  // A state load or a new session: nothing in flight survives.
  void Forget() noexcept {
    mMesh.Forget();
    mFade = {};
    mSlide = {};
    mLast = {};
    mLastSource = 0U;
    mGeometry = {};
    mArmed = mQueueCalled = mRouted = mDrawing = mNative = mListShown = false;
    mPromptAlpha.store(0.0F, std::memory_order_relaxed);
  }

  float Offset() const noexcept { return mOffset; }
  float Rise() const noexcept { return mRise; }
  const SariaSongs::DrawGeometry &Geometry() const noexcept { return mGeometry; }

private:
  enum class Code : std::uint8_t { Unchecked, Matches, Differs };

  // ocarina.h Begin: once a frame, the prompts' fade, the list's slide and
  // this frame's mesh. True: the list is drawn (route it).
  template <typename M> bool Advance(M &m, std::int64_t now) {
    using namespace SariaSongs;
    const U32 state = State(m);
    const bool valid = HasAtlas(m);
    // Switching between the notes and the list keeps the prompts.
    const bool switching = (state == 13U || state == 14U || state == 10U || state == 11U) && Is(m, kOwner + 0x40U, 1U);
    const float alpha = mFade.Advance(now, valid && (Ready(m) || switching));
    const U32 source = Read(m, kOwner + 4U).value_or(0U);
    if (!valid || !state || source != mLastSource || (mSlide.Time && now < *mSlide.Time)) {
      mSlide = {};
      mLast = {};
      mLastSource = source;
    }
    const bool listRequested = valid && state != 0U && (List(state) || state == 13U) && !Closing(state);
    mPromptAlpha.store(valid && state != 0U ? alpha : 0.0F, std::memory_order_relaxed);
    mPromptSongs.store(Is(m, kOwner + 0x40U, 1U), std::memory_order_relaxed);
    mGeometry = {};
    mListShown = false;
    if (!valid || !state) return false;
    // State 13 still builds the songs' artwork: no placeholders slide in.
    const bool wanted = listRequested && state != 13U;
    const float amount = mSlide.Advance(now, wanted);
    mPromptList.store(listRequested || amount > 0.0F, std::memory_order_relaxed);
    if (wanted) mLast = BuildAtlas(m, mLayout, Opening(state));
    mOffset = -(1.0F - amount) * Travel(mLast, mLayout, kWideLeftEdge);
    mRise = (1.0F - amount) * BottomTravel(mLast);
    mDrawNative = List(state) && !Closing(state);
    if (!(wanted || amount > 0.0F) || mLast.Count == 0U) return false;
    mGeometry = Compose(mLast, mLayout, mOffset, mLayout.BottomPanels ? mRise : 0.0F, kWideLeftEdge);
    mListShown = true;
    return true;
  }

  Code mCode = Code::Unchecked;
  SariaSongs::Layout mLayout = SariaSongs::DefaultLayout();
  SariaSongs::Input mInput;
  SariaSongs::Fade mFade;
  SariaSongs::Slide mSlide;
  SariaSongs::Atlas mLast;
  SariaSongs::DrawGeometry mGeometry;
  GuestUi::Mesh<SariaSongs::DrawGeometry, 1U, 1U, 0U, true> mMesh;
  U32 mLastSource = 0U;
  float mOffset = 0.0F, mRise = 0.0F;
  bool mArmed = false, mQueueCalled = false, mRouted = false, mDrawing = false, mNative = false, mDrawNative = false;
  // The list is drawn this frame (Advance): the instruction box stands down.
  bool mListShown = false;
  std::atomic<float> mPromptAlpha{0.0F};
  std::atomic<bool> mPromptSongs{false}, mPromptList{false};
};

} // namespace Oot3dNativeGame
