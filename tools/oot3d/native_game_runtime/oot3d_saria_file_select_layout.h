// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the file select's and name
// entry's layout. Ported from SariaUI's file_select.h, stone_focus.h and the
// UI part of file_select_timing.h (tgacquin/oot3d-sariaui 40703bf5,
// GPL-2.0-or-later) with the values of its shipped defaults/presentation.ini
// [FileSelect]; no editor, no randomizer or multiplayer branches.
//
// Coordinates: the menu is the lower screen's 320x240 canvas. SariaUI draws
// it in the upper pass with each part's pose (Transform, whose X includes the
// +40 that centres the 320 canvas on the 400-unit screen). Here Single
// Screen's relocation already places the lower pass's canvas centred on the
// upper screen, so the menu's own geometry and models stay in 320 units
// (the +40 is taken back off) and only the backdrop, vignette, particles and
// shadows that SariaUI adds are drawn in the upper pass, in 400 units.
//
// Guest addresses (EUR, the same as USA Rev 1 here; translated with
// tools/oot3d/sariaui/usa_to_eur_map.py): the file select's owner 0x00504FA0,
// its rest positions 0x00504FF8, the stones' positions/targets/velocities
// 0x0055B5E0..0x0055B628, its message controllers 0x0055B548, name entry's
// owner 0x005077F0, its controllers 0x0055BE60 and rest positions 0x00507864,
// the slots' save flags 0x0055BEA8.

#include "oot3d_guest_ui_mesh.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace Oot3dNativeGame::SariaFiles {

using U32 = std::uint32_t;
using GuestUi::Is;
using GuestUi::Pointer;
using GuestUi::Read;

inline constexpr U32 kOwner = 0x00504FA0U, kNameOwner = 0x005077F0U;
inline constexpr U32 kRestPositions = 0x00504FF8U, kNameRestPositions = 0x00507864U;
inline constexpr U32 kStoneTargetX = 0x0055B5E0U, kStoneTargetY = 0x0055B5ECU, kStoneX = 0x0055B5F8U,
                     kStoneY = 0x0055B604U, kStoneVelocityX = 0x0055B610U, kStoneVelocityY = 0x0055B61CU;
inline constexpr U32 kControllers = 0x0055B548U, kNameControllers = 0x0055BE60U, kSlotExists = 0x0055BEA8U;
inline constexpr U32 kQuadCount = 184U;

template <unsigned N> using Geometry = GuestUi::QuadGeometry<N>;
using AtlasGeometry = Geometry<kQuadCount>;

struct Pose {
  float X = 0.0F, Y = 0.0F, Scale = 1.0F;
};
inline bool Valid(const Pose &p) {
  return std::isfinite(p.X) && std::abs(p.X) <= 800.0F && std::isfinite(p.Y) && std::abs(p.Y) <= 480.0F &&
         std::isfinite(p.Scale) && p.Scale >= 0.1F && p.Scale <= 4.0F;
}

enum Part : unsigned {
  Stone1, Stone2, Stone3, Prompt, Start, Copy, Erase, LowerPrompt, DeleteCancel, DeleteErase, OverwriteCancel,
  OverwriteAccept, CopyArrow, Count
};
enum NamePart : unsigned { Keyboard, NameBox, Cancel, Okay, KeyboardBackground, ConfirmNo, ConfirmYes, NameCount };
// Focus slots: the parts, the version choice's two (not drawn here), the
// name entry's parts.
inline constexpr unsigned kQuestFocus = Count, kNameFocus = Count + 2U, kFocusCount = kNameFocus + NameCount;

// file_particle_settings.h with presentation.ini's [FileSelect] particles.
struct ParticleSettings {
  bool Enabled = true;
  int Density = 44;
  float Glow = 0.34F, Size = 0.85F, Speed = 0.83F, LightStrength = 0.22F, LightRadius = 0.48F, Spin = 1.32F;
  bool Variations = true;
};
struct VignetteSettings {
  bool Enabled = true;
  float Strength = 0.55F, Width = 0.85F, Height = 0.85F, Softness = 0.85F, BottomRightBoost = 0.0F;
};
struct KeyboardShadow {
  bool Enabled = true;
  float Opacity = 0.7F, Softness = 13.7F, Spread = -6.9F, X = -0.4F, Y = 0.6F;
  float PaddingTop = 57.4F, PaddingLeft = 40.0F, PaddingBottom = 28.8F, PaddingRight = 40.0F;
};
// PauseMenu::MapBackground: the menu's background pose and its darkness.
struct Background {
  Pose Placement;
  float Darkness = 0.0F;
};

struct Layout {
  std::array<Pose, Count> Parts{{{0, 0, 1},
                                 {0, 0, 1},
                                 {0, 0, 1},
                                 {0, -3.8F, 0.7F},
                                 {0, 11, 0.76F},
                                 {0, 0, 0.76F},
                                 {0, 0, 0.76F},
                                 {0, 209.2F, 0.31F},
                                 {9.8F, 6, 0.73F},
                                 {-9.8F, 6, 0.73F},
                                 {4, 0, 0.73F},
                                 {-4, 0, 0.73F},
                                 {0, 0, 1}}};
  std::array<Pose, NameCount> NameParts{{{-6.4F, 16.4F, 0.8F},
                                         {-0.8F, 34, 0.74F},
                                         {73.6F, 41.8F, 0.8F},
                                         {-60.4F, 39.2F, 0.8F},
                                         {13.2F, 219.8F, 0.8F},
                                         {0, 0, 0.8F},
                                         {0, 0, 0.8F}}};
  KeyboardShadow NameShadow;
  float NameBoxEdgeFade = 148.0F;
  VignetteSettings Vignette;
  ParticleSettings Particles;
  Pose Stones{0, 0, 0.78F};
  float StoneSpacing = 1.22F, StoneShadowOpacity = 0.58F, StoneEaseOut = 2.0F;
  bool StoneFocusGrow = true;
  float StoneFocusSeconds = 0.1F;
  bool BackgroundsEnabled = true;
  std::array<Background, 2> Backgrounds{{{{-159.6F, -118.0F, 1.24F}, 0.6F}, {{157.8F, -118.0F, 1.24F}, 0.6F}}};
};

// stone_focus.h: the focused part grows 5% over StoneFocusSeconds.
inline float FocusScale(float eased) { return 1.0F + 0.05F * std::clamp(eased, 0.0F, 1.0F); }
using FocusAmounts = std::array<float, kFocusCount>;
inline FocusAmounts AdvanceFocus(FocusAmounts &amount, unsigned selected, const Layout &l, float seconds) {
  const float duration = std::isfinite(l.StoneFocusSeconds) ? std::clamp(l.StoneFocusSeconds, 0.0F, 0.3F) : 0.1F;
  const float step = duration > 0.0F ? seconds / duration : 1.0F;
  FocusAmounts eased{};
  for (unsigned i = 0; i < kFocusCount; ++i) {
    const float t = l.StoneFocusGrow ? std::clamp(amount[i] + (selected == i ? step : -step), 0.0F, 1.0F) : 0.0F;
    amount[i] = t;
    eased[i] = t * t * (3.0F - 2.0F * t);
  }
  return eased;
}

// The 60 Hz page exchanges SariaUI plays between the file list and its
// action, erase and copy pages (file_select_timing.h's state stores).
enum class Exchange : std::uint8_t { None, Erase, Copy, Start, BackErase, BackCopy, Overwrite, BackOverwrite };
inline bool ExchangeState(Exchange e, U32 state) {
  switch (e) {
  case Exchange::Erase: return state == 34U || state == 36U;
  case Exchange::Copy: return state == 12U || state == 13U;
  case Exchange::Start: return state == 10U;
  case Exchange::BackErase: return state == 38U || state == 7U;
  case Exchange::BackCopy: return state == 15U || state == 7U;
  case Exchange::Overwrite: return state == 16U || state == 17U;
  case Exchange::BackOverwrite: return state == 18U;
  case Exchange::None: break;
  }
  return false;
}
// The exchange a state change starts (its store sites 32-34 and 37).
inline Exchange ExchangeFor(U32 previous, U32 state) {
  if (previous == 8U) return state == 34U ? Exchange::Erase : state == 12U ? Exchange::Copy : state == 10U ? Exchange::Start : Exchange::None;
  if (previous == 37U && state == 38U) return Exchange::BackErase;
  if (previous == 14U && state == 15U) return Exchange::BackCopy;
  if (previous == 14U && state == 16U) return Exchange::Overwrite;
  if (previous == 17U && state == 18U) return Exchange::BackOverwrite;
  return Exchange::None;
}

// What the frame shows beside the native state: the presentation clocks in
// SariaUI's 60 Hz frames (fractions from the real time between draws).
struct Presentation {
  Exchange Exchanging = Exchange::None;
  float ExchangeFrames = 0.0F;
  bool ActionOpening = false;
  float ActionFrames = 0.0F;
  FocusAmounts Focus{};
};

struct Rect {
  float Left = 0, Top = 0, Right = 0, Bottom = 0;
  bool Moving = false;
  float SlideX = 0, SlideY = 0;
  bool Valid() const {
    return std::isfinite(Left) && std::isfinite(Top) && std::isfinite(Right) && std::isfinite(Bottom) && Right > Left &&
           Bottom > Top;
  }
  bool Visible() const { return Valid() && Right > 0 && Left < 320 && Bottom > 0 && Top < 240; }
  float X() const { return (Left + Right) / 2; }
  float Y() const { return (Top + Bottom) / 2; }
};
using PartRects = std::array<Rect, Count>;

// screen_model_hooks.h Transform: X/Y include SariaUI's +40 centring.
struct Transform {
  float X = 0, Y = 0, ScaleX = 1, ScaleY = 1, AnchorX = 0, AnchorY = 0;
  bool Anchored = false;
};
inline constexpr Transform kHidden{0, 0, 0, 0, 0, 0, true};

template <typename M, std::size_t N> bool ReadFloats(M &m, U32 address, std::array<float, N> &values, std::size_t count = N) {
  if (!Pointer(address, static_cast<U32>(count * 4U))) return false;
  for (std::size_t i = 0; i < count; ++i) {
    const auto word = Read(m, address + static_cast<U32>(i * 4U));
    if (!word) return false;
    values[i] = std::bit_cast<float>(*word);
    if (!std::isfinite(values[i])) return false;
  }
  return true;
}
template <typename M> std::optional<float> ReadFloat(M &m, U32 address) {
  const auto word = Read(m, address);
  if (!word) return std::nullopt;
  const float value = std::bit_cast<float>(*word);
  if (!std::isfinite(value)) return std::nullopt;
  return value;
}

constexpr bool BackQuad(unsigned q) { return (q >= 118U && q <= 120U) || q == 173U || q == 174U; }
constexpr unsigned QuadPart(unsigned q) {
  if (q < 6U) return Prompt;
  if (q < 117U) return (q - 6U) / 37U;
  if ((q >= 122U && q <= 125U) || (q >= 175U && q <= 177U)) return Start;
  if ((q >= 126U && q <= 129U) || (q >= 178U && q <= 180U)) return Copy;
  if ((q >= 130U && q <= 133U) || q >= 181U) return Erase;
  if (q >= 134U && q <= 140U) return DeleteCancel;
  if (q >= 141U && q <= 147U) return DeleteErase;
  if (q >= 148U && q <= 154U) return OverwriteCancel;
  if (q >= 155U && q <= 161U) return OverwriteAccept;
  if (q == 171U) return CopyArrow;
  if (q >= 162U && q <= 170U) return LowerPrompt;
  return Count;
}

template <typename M> U32 State(M &m) { return Read(m, kOwner + 0x10U).value_or(0U); }
// The file select's board (its atlas model and mesh, 184 quads) exists.
template <typename M> bool Active(M &m) {
  const U32 state = State(m);
  const U32 model = Read(m, kOwner + 8U).value_or(0U), mesh = Read(m, kOwner + 4U).value_or(0U);
  const U32 helper = Read(m, kOwner + 0x30U).value_or(0U);
  return state > 0U && state < 48U && Pointer(model, 0x1E4U) && Is(m, model, GuestUi::kBoardModelVtable) &&
         Is(m, model + 4U, mesh) && Pointer(mesh, 0x19CU) && Is(m, helper, kQuadCount);
}
// Name entry's two atlases (the keyboard, and the frames and action keys).
template <typename M> bool NameActive(M &m) {
  const U32 state = Read(m, kNameOwner + 4U).value_or(0U);
  if (state == 0U || state > 10U) return false;
  for (U32 offset : {0x64U, 0x68U}) {
    const U32 model = Read(m, kNameOwner + offset).value_or(0U);
    if (!Pointer(model, 0x1E4U) || !Is(m, model, GuestUi::kBoardModelVtable) ||
        !Pointer(Read(m, model + 4U).value_or(0U), 0x19CU))
      return false;
  }
  return true;
}
template <typename M> bool Occupied(M &m, unsigned slot) {
  return slot < 3U && Read(m, kSlotExists + slot * 4U).value_or(0U) != 0U;
}
// Native copy selection is a row (0/1) excluding the source slot.
template <typename M> unsigned CopyDestinationSlot(M &m) {
  const U32 source = Read(m, kOwner + 0x14U).value_or(3U), row = Read(m, kOwner + 0x1CU).value_or(2U);
  if (source >= 3U || row >= 2U) return Count;
  return row + (row >= source ? 1U : 0U);
}

template <unsigned N> Rect Bounds(const Geometry<N> &g, unsigned first, unsigned last) {
  Rect b{INFINITY, INFINITY, -INFINITY, -INFINITY};
  for (unsigned q = first; q <= last; ++q)
    for (unsigned v = 0; v < 4U; ++v) {
      const float x = g.Positions[q * 12U + v * 3U], y = g.Positions[q * 12U + v * 3U + 1U];
      if (!std::isfinite(x) || !std::isfinite(y)) return {};
      b.Left = std::min(b.Left, x), b.Right = std::max(b.Right, x);
      b.Top = std::min(b.Top, y), b.Bottom = std::max(b.Bottom, y);
    }
  return b;
}
inline PartRects PartBounds(const AtlasGeometry &g) {
  PartRects out{Bounds(g, 6, 8),     Bounds(g, 43, 45),   Bounds(g, 80, 82),   Bounds(g, 0, 5),     Bounds(g, 122, 124),
                Bounds(g, 126, 128), Bounds(g, 130, 132), Bounds(g, 162, 170), Bounds(g, 134, 136), Bounds(g, 141, 143),
                Bounds(g, 148, 150), Bounds(g, 155, 157), Bounds(g, 171, 171)};
  for (unsigned part = DeleteCancel; part <= OverwriteAccept; ++part) {
    const unsigned first = 134U + (part - DeleteCancel) * 7U;
    const auto pressed = Bounds(g, first + 4U, first + 6U), label = Bounds(g, first + 3U, first + 3U);
    if (pressed.Valid() && label.Valid() && std::abs(pressed.X() - label.X()) < std::abs(out[part].X() - label.X()))
      out[part] = pressed;
  }
  return out;
}

// Both mirrored prompt caps end beside transparent white atlas padding:
// sample the last interior texel (no crease).
template <unsigned N> void PromptCapUvs(Geometry<N> &g, unsigned q, float edge) {
  const float boundary = edge / 512.0F, inside = (edge - 0.5F) / 512.0F;
  for (unsigned v = 0; v < 4U; ++v) {
    auto &u = g.Uvs[q * 8U + v * 2U];
    if (u == boundary) u = inside;
  }
}
// Full stone faces abut other art in the 512x256 atlas: half a texel in.
inline void StoneFaceUvs(AtlasGeometry &g, unsigned q) {
  for (unsigned axis = 0; axis < 2U; ++axis) {
    float lo = INFINITY, hi = -INFINITY;
    for (unsigned v = 0; v < 4U; ++v) {
      const float uv = g.Uvs[q * 8U + v * 2U + axis];
      lo = std::min(lo, uv), hi = std::max(hi, uv);
    }
    if (!std::isfinite(lo) || !std::isfinite(hi) || hi <= lo) continue;
    const float inset = std::min((hi - lo) / 2.0F, 0.5F / (axis != 0U ? 256.0F : 512.0F));
    for (unsigned v = 0; v < 4U; ++v) {
      auto &uv = g.Uvs[q * 8U + v * 2U + axis];
      uv = std::clamp(uv, lo + inset, hi - inset);
    }
  }
}

inline float EasePosition(float value, float start, float end, float strength) {
  if (!std::isfinite(value) || start == end) return value;
  const float remaining = (value - end) / (start - end);
  if (remaining <= 0.0F || remaining >= 1.0F) return value;
  const float power = 1.0F + (std::isfinite(strength) ? std::clamp(strength, 0.0F, 4.0F) : 2.0F);
  return end + (start - end) * std::pow(remaining, power);
}
// Each stone reaches x=336 at its own native time: ease the last 320 units.
inline float EntranceX(float x, float strength) {
  if (!std::isfinite(x) || x <= 16.0F || x >= 336.0F) return x;
  const float power = 1.0F + (std::isfinite(strength) ? std::clamp(strength, 0.0F, 4.0F) : 2.0F);
  return 16.0F + 320.0F * std::pow((x - 16.0F) / 320.0F, power);
}

inline float PartFocus(const Layout &l, const Presentation &p, unsigned index) {
  return l.StoneFocusGrow && index < kFocusCount ? FocusScale(p.Focus[index]) : 1.0F;
}

// file_select.h PartTransform: the part's pose about its own centre; the
// stones as a group about the middle stone, with SariaUI's spacing.
inline Transform PartTransform(const Layout &l, const Presentation &pr, unsigned part, const PartRects &bounds) {
  if (part >= Count) return {40, 0};
  const auto b = bounds[part];
  if (!b.Valid() || (!b.Visible() && !b.Moving)) return kHidden;
  const auto p = Valid(l.Parts[part]) ? l.Parts[part] : Pose{};
  const float scale = p.Scale * PartFocus(l, pr, part);
  if (part <= Stone3) {
    const auto group = Valid(l.Stones) ? l.Stones : Pose{};
    const float spacing = std::isfinite(l.StoneSpacing) ? std::clamp(l.StoneSpacing, 0.0F, 4.0F) : 1.0F;
    const auto middle = Valid(l.Parts[Stone2]) ? l.Parts[Stone2] : Pose{};
    const float cx = 160.0F + middle.X, cy = 122.0F + middle.Y;
    return {40.0F + group.X + cx + (b.X() + b.SlideX + p.X - cx) * group.Scale - b.X(),
            group.Y + cy + (b.Y() + b.SlideY + p.Y - cy) * spacing * group.Scale - b.Y(),
            scale * group.Scale,
            scale * group.Scale,
            b.X(),
            b.Y(),
            true};
  }
  float slide = 0.0F;
  if (b.Moving && ((part >= DeleteCancel && part <= OverwriteAccept) ||
                   (part >= Start && part <= Erase && pr.Exchanging != Exchange::None))) {
    const float nativeLeft = (part == DeleteCancel || part == OverwriteCancel)  ? 34.0F
                             : (part == DeleteErase || part == OverwriteAccept) ? 162.0F
                             : part == Start                                    ? 98.0F
                             : part == Copy                                     ? 70.0F
                                                                                : 166.0F;
    const float offset = b.Left - nativeLeft, center = b.X() - offset;
    const float halfWidth = (b.Right - b.Left) * scale / 2.0F;
    const float travel = offset >= 0.0F ? std::max(500.0F, 424.0F - (40.0F + p.X + center - halfWidth))
                                        : std::max(500.0F, 40.0F + p.X + center + halfWidth + 24.0F);
    slide = offset * (travel / 500.0F - 1.0F);
  }
  return {40.0F + p.X + slide + b.SlideX, p.Y + b.SlideY, scale, scale, b.X(), b.Y(), true};
}

template <unsigned N> void Hide(Geometry<N> &g, unsigned q) { std::fill_n(g.Positions.begin() + q * 12U, 12U, 0.0F); }
// Unclassified native decoration keeps its native screen limits.
inline bool Clip(AtlasGeometry &g, unsigned q) {
  const auto b = Bounds(g, q, q);
  if (!b.Visible()) {
    Hide(g, q);
    return false;
  }
  if (b.Left >= 0 && b.Right <= 320 && b.Top >= 0 && b.Bottom <= 240) return true;
  std::array<float, 12> positions{};
  std::array<float, 8> uvs{};
  std::array<float, 16> colors{};
  std::copy_n(g.Positions.begin() + q * 12U, 12U, positions.begin());
  std::copy_n(g.Uvs.begin() + q * 8U, 8U, uvs.begin());
  std::copy_n(g.Colors.begin() + q * 16U, 16U, colors.begin());
  for (unsigned v = 0; v < 4U; ++v) {
    const float x = std::clamp(positions[v * 3U], 0.0F, 320.0F), y = std::clamp(positions[v * 3U + 1U], 0.0F, 240.0F);
    const float fx = (x - b.Left) / (b.Right - b.Left), fy = (y - b.Top) / (b.Bottom - b.Top);
    g.Positions[q * 12U + v * 3U] = x;
    g.Positions[q * 12U + v * 3U + 1U] = y;
    for (unsigned c = 0; c < 6U; ++c) {
      float value = 0.0F;
      for (unsigned k = 0; k < 4U; ++k) {
        const float weight = (positions[k * 3U] == b.Left ? 1.0F - fx : fx) * (positions[k * 3U + 1U] == b.Top ? 1.0F - fy : fy);
        value += weight * (c < 2U ? uvs[k * 2U + c] : colors[k * 4U + c - 2U]);
      }
      if (c < 2U) g.Uvs[q * 8U + v * 2U + c] = value;
      else g.Colors[q * 16U + v * 4U + c - 2U] = value;
    }
  }
  return true;
}

// The native arrays the board uploads (helper +0x10/+0x14/+0x18).
template <typename M> bool ReadAtlas(M &m, AtlasGeometry &out) {
  const U32 helper = Read(m, kOwner + 0x30U).value_or(0U);
  if (!Is(m, helper, kQuadCount)) return false;
  if (!ReadFloats(m, Read(m, helper + 0x10U).value_or(0U), out.Positions) ||
      !ReadFloats(m, Read(m, helper + 0x14U).value_or(0U), out.Uvs) ||
      !ReadFloats(m, Read(m, helper + 0x18U).value_or(0U), out.Colors))
    return false;
  out.Count = kQuadCount;
  return true;
}

template <typename M> void MoveToRest(M &m, AtlasGeometry &g, unsigned q, float offsetX) {
  const auto x = ReadFloat(m, kRestPositions + q * 8U), y = ReadFloat(m, kRestPositions + q * 8U + 4U);
  if (!x || !y) return;
  const auto raw = Bounds(g, q, q);
  if (!raw.Valid()) return;
  const float dx = *x + offsetX - raw.Left, dy = *y - raw.Top;
  for (unsigned v = 0; v < 4U; ++v) {
    g.Positions[q * 12U + v * 3U] += dx;
    g.Positions[q * 12U + v * 3U + 1U] += dy;
  }
}

// file_select.h Atlas: the board's quads laid out SariaUI's way, in the
// lower canvas's units, with the parts' bounds (for the lettering).
template <typename M>
AtlasGeometry Atlas(M &m, const Layout &l, const Presentation &pr, PartRects *nativeBounds = nullptr) {
  AtlasGeometry out;
  if (!Active(m) || !ReadAtlas(m, out)) return {};
  for (unsigned q : {0U, 2U, 3U, 5U, 162U, 164U, 165U, 167U, 168U, 170U}) PromptCapUvs(out, q, 288.0F);
  for (unsigned q : {125U, 129U, 133U, 137U, 144U, 151U, 158U}) StoneFaceUvs(out, q);
  auto bounds = PartBounds(out);
  const U32 state = State(m);
  if ((state == 4U || state == 7U) && pr.ActionOpening) {
    const float progress = std::min(pr.ActionFrames / 10.0F, 1.0F);
    const float offset = EasePosition(400.0F * (1.0F - progress), 400.0F, 0.0F, l.StoneEaseOut);
    for (unsigned q = 0; q < kQuadCount; ++q) {
      const auto part = QuadPart(q);
      if (part < Start || part > Erase) continue;
      // The pressed variants are parked apart by the game.
      if (q >= 175U) {
        Hide(out, q);
        continue;
      }
      if (q == 125U || q == 129U || q == 133U)
        for (unsigned v = 0; v < 4U; ++v) out.Colors[q * 16U + v * 4U + 3U] = 1.0F;
      MoveToRest(m, out, q, offset);
    }
    bounds = PartBounds(out);
  }
  const auto exchange = pr.Exchanging;
  const bool exchanging = ExchangeState(exchange, state);
  const bool returning = exchange == Exchange::BackErase || exchange == Exchange::BackCopy;
  const float progress = std::min(pr.ExchangeFrames / 10.0F, 1.0F);
  const float incoming = EasePosition(500.0F * (1.0F - progress), 500.0F, 0.0F, l.StoneEaseOut);
  const float outgoing = EasePosition(-500.0F * progress, 0.0F, -500.0F, l.StoneEaseOut);
  const bool overwrite = exchange == Exchange::Overwrite || exchange == Exchange::BackOverwrite;
  if (exchanging && !overwrite) {
    for (unsigned q = 0; q < kQuadCount; ++q) {
      const auto part = QuadPart(q);
      const bool action = part >= Start && part <= Erase;
      const bool confirmation = (exchange == Exchange::Erase || exchange == Exchange::BackErase) &&
                                (part == DeleteCancel || part == DeleteErase);
      if (!action && !confirmation) continue;
      if (q >= 175U || (confirmation && ((q >= 138U && q <= 140U) || (q >= 145U && q <= 147U)))) {
        Hide(out, q);
        continue;
      }
      const float offset = action ? (returning ? -incoming : outgoing) : (returning ? -outgoing : incoming);
      MoveToRest(m, out, q, offset);
    }
    bounds = PartBounds(out);
    for (unsigned part = Start; part <= Erase; ++part) bounds[part].Moving = true;
    if (exchange == Exchange::Erase || exchange == Exchange::BackErase)
      bounds[DeleteCancel].Moving = bounds[DeleteErase].Moving = true;
  }
  if (exchanging && overwrite) {
    const float offset = exchange == Exchange::Overwrite ? incoming : -outgoing;
    for (unsigned q = 148U; q <= 161U; ++q) {
      const unsigned first = q < 155U ? 148U : 155U;
      if (q >= first + 4U) {
        Hide(out, q);
        continue;
      }
      MoveToRest(m, out, q, offset);
    }
    bounds = PartBounds(out);
    bounds[OverwriteCancel].Moving = bounds[OverwriteAccept].Moving = true;
  }
  const auto stoneScale = Valid(l.Stones) ? l.Stones.Scale : 1.0F;
  for (unsigned i = 0; i < 3U; ++i) {
    const auto vx = ReadFloat(m, kStoneVelocityX + i * 4U), vy = ReadFloat(m, kStoneVelocityY + i * 4U);
    float velocityX = 0.0F;
    if (vx && vy) {
      velocityX = *vx;
      bounds[i].Moving = *vx != 0.0F || *vy != 0.0F;
    }
    if (state == 2U)
      if (const auto x = ReadFloat(m, kStoneX + i * 4U)) bounds[i].SlideX = EntranceX(*x, l.StoneEaseOut) - *x;
    if (state == 4U || state == 5U) {
      const auto x = ReadFloat(m, kStoneX + i * 4U), target = ReadFloat(m, kStoneTargetX + i * 4U);
      if (x && target && *target == -384.0F) {
        // An exit stays linear, extended to clear the shadow.
        bounds[i].SlideX = 16.0F - *x;
        const auto pose = PartTransform(l, pr, i, bounds);
        const float right = pose.X + pose.AnchorX + (bounds[i].Right - pose.AnchorX) * pose.ScaleX;
        const float travel = std::max(400.0F, (right + 24.0F) / stoneScale);
        bounds[i].SlideX += (*x - 16.0F) * travel / 400.0F;
      }
      const auto y = ReadFloat(m, kStoneY + i * 4U), targetY = ReadFloat(m, kStoneTargetY + i * 4U);
      if (state == 4U && Is(m, kOwner + 0x14U, i) && y && targetY && *targetY == 56.0F)
        bounds[i].SlideY = EasePosition(*y, 48.0F + 52.0F * float(i), 56.0F, l.StoneEaseOut) - *y;
    }
    if (state == 9U) {
      const auto x = ReadFloat(m, kStoneX + i * 4U), y = ReadFloat(m, kStoneY + i * 4U);
      if (x && velocityX > 0.0F) bounds[i].SlideX = EasePosition(*x, -384.0F, 16.0F, l.StoneEaseOut) - *x;
      if (y && Is(m, kOwner + 0x14U, i))
        bounds[i].SlideY = EasePosition(*y, 56.0F, 48.0F + 52.0F * float(i), l.StoneEaseOut) - *y;
    }
  }
  if (exchanging && exchange == Exchange::Overwrite) {
    const auto selected = CopyDestinationSlot(m);
    if (selected < 3U && bounds[selected].Valid())
      if (const auto y = ReadFloat(m, kStoneY + 4U * selected)) {
        // The chosen destination on the exchange's clock.
        const float start = 56.0F + 60.0F * float(Read(m, kOwner + 0x1CU).value_or(0U));
        const float desired = 56.0F + (start - 56.0F) * EasePosition(1.0F - progress, 1.0F, 0.0F, l.StoneEaseOut);
        bounds[selected].SlideY = desired - *y;
        bounds[selected].Moving = true;
      }
  }
  if ((state == 4U || state == 7U) && pr.ActionOpening) {
    // The other files leave on the same clock as the actions' entrance.
    const float leave = std::min(pr.ActionFrames / 9.0F, 1.0F);
    const U32 selected = Read(m, kOwner + 0x14U).value_or(3U);
    for (unsigned i = 0; i < 3U; ++i) {
      if (i == selected || !bounds[i].Valid()) continue;
      const auto x = ReadFloat(m, kStoneX + 4U * i);
      if (!x) continue;
      auto &b = bounds[i];
      b.Moving = true;
      b.SlideX = 16.0F - *x;
      const auto pose = PartTransform(l, pr, i, bounds);
      const float right = pose.X + pose.AnchorX + (b.Right - pose.AnchorX) * pose.ScaleX;
      b.SlideX -= leave * std::max(400.0F, (right + 24.0F) / stoneScale);
    }
  }
  if (exchanging && (exchange == Exchange::Copy || exchange == Exchange::BackCopy)) {
    const U32 selected = Read(m, kOwner + 0x14U).value_or(3U);
    unsigned row = 0U;
    for (unsigned i = 0; i < 3U; ++i) {
      auto &b = bounds[i];
      if (!b.Valid()) continue;
      const float offset = i == selected ? (returning ? -incoming : outgoing) : (returning ? -outgoing : incoming);
      const float y = i == selected ? 56.0F : 56.0F + 60.0F * float(row++);
      const auto xWord = ReadFloat(m, kStoneX + 4U * i), yWord = ReadFloat(m, kStoneY + 4U * i);
      if (!xWord || !yWord) continue;
      b.SlideX = 16.0F - *xWord, b.SlideY = y - *yWord, b.Moving = true;
      const auto pose = PartTransform(l, pr, i, bounds);
      const float left = pose.X + pose.AnchorX + (b.Left - pose.AnchorX) * pose.ScaleX;
      const float right = pose.X + pose.AnchorX + (b.Right - pose.AnchorX) * pose.ScaleX;
      const float travel = std::max(500.0F, (offset < 0.0F ? right + 24.0F : 424.0F - left) / stoneScale);
      b.SlideX += offset * travel / 500.0F;
    }
  }
  if (state == 7U || state == 9U || (state == 4U && pr.ActionOpening))
    for (unsigned i = Start; i <= Erase; ++i) bounds[i].Moving = true;
  if (state >= 36U && state <= 39U) bounds[DeleteCancel].Moving = bounds[DeleteErase].Moving = true;
  // Erase uses the upper prompt; the lower frame can be parked partly in view.
  if (state >= 34U && state <= 39U) bounds[LowerPrompt] = {};
  if (nativeBounds != nullptr) *nativeBounds = bounds;
  // Whole faces are compared before any slice is moved.
  std::array<bool, kQuadCount> parked{};
  for (unsigned first : {134U, 141U, 148U, 155U}) {
    const auto part = QuadPart(first);
    for (unsigned face : {first, first + 4U}) {
      const bool hidden = std::abs(Bounds(out, face, face + 2U).X() - bounds[part].X()) > 350.0F;
      for (unsigned q = face; q < face + 3U; ++q) parked[q] = hidden;
    }
  }
  const U32 selectedFile = Read(m, kOwner + 0x14U).value_or(3U);
  for (unsigned q = 0; q < kQuadCount; ++q) {
    // Back's red tab: SariaUI's B prompt replaces it.
    if (BackQuad(q)) {
      Hide(out, q);
      continue;
    }
    if (q == 171U && (state < 12U || state > 23U || state == 15U)) {
      // Copy's direction arrow only on the copy pages.
      Hide(out, q);
      for (unsigned v = 0; v < 4U; ++v) out.Colors[q * 16U + v * 4U + 3U] = 0.0F;
      continue;
    }
    const auto part = QuadPart(q);
    if ((state == 37U || state == 39U) && part != Prompt && part != DeleteCancel && part != DeleteErase &&
        !(part <= Stone3 && part == selectedFile)) {
      Hide(out, q);
      continue;
    }
    if (parked[q] || (state >= 34U && state <= 39U && q >= 148U && q <= 161U)) {
      Hide(out, q);
      continue;
    }
    if (part == Count) {
      if (!Clip(out, q)) continue;
    } else if (!bounds[part].Valid() || (!bounds[part].Visible() && !bounds[part].Moving)) {
      Hide(out, q);
      continue;
    }
    if (part >= DeleteCancel && part <= OverwriteAccept && std::abs(Bounds(out, q, q).X() - bounds[part].X()) > 350.0F) {
      Hide(out, q);
      continue;
    }
    const auto t = PartTransform(l, pr, part, bounds);
    for (unsigned v = 0; v < 4U; ++v) {
      auto &x = out.Positions[q * 12U + v * 3U];
      auto &y = out.Positions[q * 12U + v * 3U + 1U];
      x = t.X - 40.0F + t.AnchorX + (x - t.AnchorX) * t.ScaleX;
      y = t.Y + t.AnchorY + (y - t.AnchorY) * t.ScaleY;
    }
  }
  return out;
}

// The stones' and buttons' soft shadows from the final card geometry (90
// quads: nine per card), in the lower canvas's units.
using ShadowGeometry = Geometry<90>;
inline void AddStoneShadow(ShadowGeometry &out, const Rect &b, float alpha, float opacity, float softness = -1.0F) {
  if (!b.Valid() || !std::isfinite(alpha) || !std::isfinite(opacity)) return;
  alpha = std::clamp(alpha, 0.0F, 1.0F) * std::clamp(opacity, 0.0F, 1.0F);
  if (alpha <= 0.0F) return;
  const float w = b.Right - b.Left, h = b.Bottom - b.Top, d = softness >= 0.0F ? softness : std::min(w, h) * 0.16F;
  const auto add = [&](float x, float y, float width, float height, std::array<float, 4> a) {
    out.Add(x, y, width, height, 0.5F, 0.5F, 0.5F, 0.5F);
    for (unsigned v = 0; v < 4U; ++v) out.Colors[(out.Count - 1U) * 16U + v * 4U + 3U] = a[v] * alpha;
  };
  add(b.Left - d, b.Top, d, h, {0, 1, 0, 1});
  add(b.Right, b.Top, d, h, {1, 0, 1, 0});
  add(b.Left, b.Top - d, w, d, {0, 0, 1, 1});
  add(b.Left, b.Bottom, w, d, {1, 1, 0, 0});
  add(b.Left - d, b.Top - d, d, d, {0, 0, 0, 1});
  add(b.Right, b.Top - d, d, d, {0, 0, 1, 0});
  add(b.Left - d, b.Bottom, d, d, {0, 1, 0, 0});
  add(b.Right, b.Bottom, d, d, {1, 0, 0, 0});
  // The chamfered corners too.
  add(b.Left, b.Top, w, h, {1, 1, 1, 1});
}
inline ShadowGeometry StoneShadows(const AtlasGeometry &atlas, float opacity) {
  ShadowGeometry out;
  for (unsigned first : {6U, 43U, 80U, 122U, 126U, 130U, 134U, 141U, 148U, 155U}) {
    float alpha = 1.0F;
    for (unsigned q = first; q < first + 3U; ++q)
      for (unsigned v = 0; v < 4U; ++v) alpha = std::min(alpha, std::clamp(atlas.Colors[q * 16U + v * 4U + 3U], 0.0F, 1.0F));
    AddStoneShadow(out, Bounds(atlas, first, first + 2U), alpha, opacity);
  }
  return out;
}
// The shadow texture: 8x8 opaque black (the vertex alpha shapes it).
inline constexpr std::array<U32, 64> kShadowPixels = [] {
  std::array<U32, 64> a{};
  a.fill(0x000000FFU);
  return a;
}();

// The menu background (common_bg01, 512x256 ETC1): two stacks of two
// copies of its 320x240 crop, darkened, in 400 units.
inline constexpr unsigned kBackgroundWidth = 512U, kBackgroundHeight = 256U;
using BackgroundGeometry = Geometry<4>;
inline BackgroundGeometry Backgrounds(const Layout &l) {
  BackgroundGeometry g;
  if (!l.BackgroundsEnabled) return g;
  for (const auto &stack : l.Backgrounds) {
    const auto p = stack.Placement;
    if (!Valid(p) || !std::isfinite(stack.Darkness)) continue;
    const float w = 256.0F * p.Scale, h = 192.0F * p.Scale;
    const float left = 200.0F + p.X - w / 2.0F, seam = 120.0F + p.Y;
    const float brightness = 1.0F - std::clamp(stack.Darkness, 0.0F, 1.0F);
    for (unsigned row = 0; row < 2U; ++row) {
      g.Add(left, seam + (float(row) - 1.0F) * h, w, h, 0.5F / kBackgroundWidth, 255.5F / kBackgroundHeight,
            319.5F / kBackgroundWidth, 16.5F / kBackgroundHeight);
      for (unsigned i = 0; i < 16U; ++i) g.Colors[(g.Count - 1U) * 16U + i] = i % 4U == 3U ? 1.0F : brightness;
    }
  }
  return g;
}

// Four soft corner patches over the game image (`screen` units wide,
// centred on the 400-unit canvas), the centre clear.
using VignetteGeometry = Geometry<4 * 12 * 12>;
inline VignetteGeometry CornerVignette(const VignetteSettings &s, float screen) {
  VignetteGeometry g;
  if (!s.Enabled || !std::isfinite(s.Strength) || !std::isfinite(s.Width) || !std::isfinite(s.Height) ||
      !std::isfinite(s.Softness) || s.Strength <= 0.0F)
    return g;
  const float left = (400.0F - screen) / 2.0F;
  const float w = screen * 0.5F * std::clamp(s.Width, 0.05F, 1.0F);
  const float h = 120.0F * std::clamp(s.Height, 0.05F, 1.0F);
  const float softness = std::clamp(s.Softness, 0.05F, 1.0F);
  const auto alpha = [&](float x, float y, unsigned corner) {
    const float t = std::clamp((std::sqrt(x * x + y * y) - (1.0F - softness)) / softness, 0.0F, 1.0F);
    const float base = std::clamp(s.Strength, 0.0F, 1.0F) * (1.0F - t * t * (3.0F - 2.0F * t));
    const float boost = std::isfinite(s.BottomRightBoost) ? std::clamp(s.BottomRightBoost, 0.0F, 4.0F) : 0.0F;
    return corner == 3U && boost > 0.0F ? 1.0F - std::pow(1.0F - base, 1.0F + boost) : base;
  };
  for (unsigned corner = 0; corner < 4U; ++corner)
    for (unsigned y = 0; y < 12U; ++y)
      for (unsigned x = 0; x < 12U; ++x) {
        const bool right = (corner & 1U) != 0U, bottom = (corner & 2U) != 0U;
        const float px = right ? left + screen - w + float(x) * w / 12.0F : left + float(x) * w / 12.0F;
        const float py = bottom ? 240.0F - h + float(y) * h / 12.0F : float(y) * h / 12.0F;
        g.Add(px, py, w / 12.0F, h / 12.0F, 0.5F, 0.5F, 0.5F, 0.5F);
        for (unsigned v = 0; v < 4U; ++v) {
          float nx = float(x + (v & 1U)) / 12.0F, ny = float(y + (v >> 1U)) / 12.0F;
          if (right) nx = 1.0F - nx;
          if (bottom) ny = 1.0F - ny;
          g.Colors[(g.Count - 1U) * 16U + v * 4U + 3U] = alpha(nx, ny, corner);
        }
      }
  return g;
}

// The part the file select focuses (stone_focus.h).
template <typename M> unsigned FocusedPart(M &m, bool naming, const Layout &) {
  if (naming) {
    if (!Is(m, kNameOwner + 4U, 4U)) return kFocusCount;
    if (Is(m, kNameOwner + 8U, 4U)) return kNameFocus + (Is(m, kNameOwner + 0x2CU, 0U) ? ConfirmNo : ConfirmYes);
    if (Is(m, kNameOwner + 0x14U, 5U)) return kNameFocus + (Is(m, kNameOwner + 0x28U, 0U) ? Cancel : Okay);
    return kFocusCount;
  }
  const U32 state = State(m);
  if (state == 3U || state == 14U) {
    const auto i = state == 14U ? CopyDestinationSlot(m) : Read(m, kOwner + 0x14U).value_or(3U);
    return i < 3U ? i : kFocusCount;
  }
  if (state == 8U || state == 10U) {
    const auto i = Read(m, kOwner + 0x18U).value_or(3U);
    return i < 3U ? Start + i : kFocusCount;
  }
  if (state == 37U) return Is(m, kOwner + 0x24U, 0U) ? DeleteCancel : DeleteErase;
  if (state == 17U) return Is(m, kOwner + 0x20U, 0U) ? OverwriteCancel : OverwriteAccept;
  return kFocusCount;
}

// The message controller whose text box the state shows (its prompt slot).
inline unsigned TransitionPromptSlot(U32 state, bool eraseCancel, unsigned destination) {
  if (state == 12U || state == 13U || state == 14U) return 9U;
  if ((state == 16U || state == 17U) && destination < 3U) return 10U + destination;
  if (state == 18U) return 9U;
  if (state >= 24U && state <= 28U) return 15U;
  if (state == 32U) return 16U;
  if (state == 15U) return 7U;
  if (state == 39U || (state == 42U && !eraseCancel)) return 22U;
  if (state == 34U || state == 36U) return 19U;
  if (state == 4U || state == 7U || state == 8U || state == 38U) return 7U;
  if (state == 2U || state == 3U || state == 9U) return 6U;
  return 0U;
}

// A text model's glyph extent with its model transform (MessageBounds).
template <typename M> Rect MessageBounds(M &m, U32 controller) {
  Rect result{INFINITY, INFINITY, -INFINITY, -INFINITY};
  if (!Pointer(controller, 0x4CU)) return {};
  for (unsigned layer = 0; layer < 2U; ++layer) {
    const U32 model = Read(m, controller + 0x10U + layer * 4U).value_or(0U);
    if (!Pointer(model, 0x1E4U)) return {};
    const U32 mesh = Read(m, model + 4U).value_or(0U), desc = Read(m, mesh).value_or(0U);
    const U32 positions = Read(m, desc).value_or(0U), count = Read(m, desc + 12U).value_or(0U);
    if (count == 0U || count > 1024U || !Pointer(positions, count * 12U)) return {};
    std::array<float, 12> matrix{};
    if (!ReadFloats(m, model + 0xCU, matrix)) return {};
    for (unsigned i = 0; i < count; ++i) {
      std::array<float, 3> v{};
      if (!ReadFloats(m, positions + i * 12U, v)) return {};
      const float x = matrix[0] * v[0] + matrix[1] * v[1] + matrix[2] * v[2] + matrix[3];
      const float y = matrix[4] * v[0] + matrix[5] * v[1] + matrix[6] * v[2] + matrix[7];
      if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 2000.0F || std::abs(y) > 2000.0F) return {};
      result.Left = std::min(result.Left, x), result.Right = std::max(result.Right, x);
      result.Top = std::min(result.Top, y), result.Bottom = std::max(result.Bottom, y);
    }
  }
  return result.Valid() ? result : Rect{};
}
struct MessageFit {
  float Left = 0, Right = 0, Dx = 0, Scale = 1;
};
// The prompt box widened for its text, kept on the 400-unit screen
// (PausePrompts::SafeLeft is 0 without SariaUI's overscan margin).
inline MessageFit FitMessage(float boxLeft, float boxRight, float textLeft, float textRight) {
  const float lo = 0.0F, hi = 400.0F, padding = 12.0F;
  const float textWidth = textRight - textLeft;
  if (textWidth <= 0.0F || boxRight <= boxLeft) return {boxLeft, boxRight};
  const float scale = std::min(1.0F, (hi - lo - 2.0F * padding) / textWidth);
  const float width = std::min(hi - lo, std::max(boxRight - boxLeft, textWidth * scale + 2.0F * padding));
  const float center = std::clamp((boxLeft + boxRight) / 2.0F, lo + width / 2.0F, hi - width / 2.0F);
  const float textCenter = (textLeft + textRight) / 2.0F;
  const float target = std::clamp(textCenter, center - width / 2.0F + padding + textWidth * scale / 2.0F,
                                  center + width / 2.0F - padding - textWidth * scale / 2.0F);
  return {center - width / 2.0F, center + width / 2.0F, target - textCenter, scale};
}

// One frame of the file select's layout: the board, its parts' bounds and
// the fitted prompt text (FitPromptBox), from which the lettering's poses
// follow.
struct Frame {
  AtlasGeometry Atlas;
  PartRects Bounds{};
  unsigned PromptSlot = 0U;
  std::optional<Transform> FittedPromptText;
  bool Valid = false;
};
template <typename M> Frame BuildFrame(M &m, const Layout &l, const Presentation &pr) {
  Frame f;
  f.Atlas = Atlas(m, l, pr, &f.Bounds);
  if (f.Atlas.Count == 0U) return f;
  f.Valid = true;
  f.PromptSlot = TransitionPromptSlot(State(m), Read(m, kOwner + 0x2CU).value_or(0U) != 0U, CopyDestinationSlot(m));
  if (f.PromptSlot == 0U) return f;
  const U32 controller = Read(m, kControllers + f.PromptSlot * 4U).value_or(0U);
  const auto text = MessageBounds(m, controller);
  const unsigned part = (f.PromptSlot == 18U || f.PromptSlot == 21U || f.PromptSlot == 24U) ? LowerPrompt : Prompt;
  const unsigned first = part == Prompt ? 0U : 162U, last = part == Prompt ? 5U : 170U;
  const auto box = Bounds(f.Atlas, first, last);
  if (!text.Valid() || !box.Valid() || box.Right - box.Left < 10.0F) return f;
  auto t = PartTransform(l, pr, part, f.Bounds);
  const float left = t.X + t.AnchorX + (text.Left - t.AnchorX) * t.ScaleX;
  const float right = t.X + t.AnchorX + (text.Right - t.AnchorX) * t.ScaleX;
  const auto fit = FitMessage(box.Left + 40.0F, box.Right + 40.0F, left, right);
  const float dl = fit.Left - (box.Left + 40.0F), dr = fit.Right - (box.Right + 40.0F);
  for (unsigned q = first; q <= last; ++q)
    for (unsigned v = 0; v < 4U; ++v) {
      auto &x = f.Atlas.Positions[q * 12U + v * 3U];
      // Caps move whole; only the centre slices stretch.
      x += (q - first) % 3U == 0U ? dl : (q - first) % 3U == 2U ? dr : x < box.X() ? dl : dr;
    }
  const float cx = text.X(), cy = text.Y();
  t.X += fit.Dx + (1.0F - fit.Scale) * (cx - t.AnchorX) * t.ScaleX;
  t.Y += (1.0F - fit.Scale) * (cy - t.AnchorY) * t.ScaleY;
  t.ScaleX *= fit.Scale, t.ScaleY *= fit.Scale;
  f.FittedPromptText = t;
  return f;
}

// file_select.h ModelTransform (the file list's part): the pose of a
// native text or cursor model drawn by the file select, nothing for the
// rest (in SariaUI {40, 0}, the centring Single Screen already does).
template <typename M>
std::optional<Transform> ModelTransform(M &m, U32 model, const Layout &l, const Presentation &pr, const Frame &f) {
  if (!f.Valid) return std::nullopt;
  const U32 state = State(m);
  // The name/date controllers belong to their stone, the rest to a box.
  for (unsigned i = 0; i < 27U; ++i) {
    const U32 controller = Read(m, kControllers + i * 4U).value_or(0U);
    if (!Pointer(controller, 0x4CU)) continue;
    const U32 kind = Read(m, controller + 0x40U).value_or(0U);
    const unsigned count = kind == 2U ? 9U : kind == 3U ? 1U : 2U;
    for (unsigned j = 0; j < count; ++j) {
      if (!Is(m, controller + 0x10U + j * 4U, model)) continue;
      const unsigned slot = f.PromptSlot;
      if ((slot == 6U && i == 7U && (state == 2U || state == 9U)) || (slot == 7U && (i == 6U || i == 9U || i == 19U)) ||
          (slot == 9U && (i == 7U || (i >= 10U && i <= 12U))) ||
          (slot >= 10U && slot <= 12U && i >= 6U && i <= 12U && i != slot) ||
          (slot == 15U && i >= 6U && i <= 18U && i != 15U) || (slot == 16U && i >= 6U && i <= 23U && i != 16U) ||
          (slot == 22U && (i == 7U || i == 19U || i == 20U || i == 21U)) || (slot == 19U && i == 7U))
        return kHidden;
      const unsigned part = i < 6U ? i % 3U : (i == 18U || i == 21U || i == 24U) ? LowerPrompt : Prompt;
      if (i == slot && f.FittedPromptText) return f.FittedPromptText;
      return PartTransform(l, pr, part, f.Bounds);
    }
  }
  const U32 cursor = Read(m, kOwner + 0x34U).value_or(0U);
  if (cursor != 0U && Is(m, cursor + 4U, model)) {
    if (ExchangeState(pr.Exchanging, state) &&
        !(pr.Exchanging == Exchange::Overwrite && state == 17U && pr.ExchangeFrames >= 10.0F))
      return kHidden;
    unsigned part = Count;
    if (state == 3U || state == 14U) {
      const unsigned index = state == 14U ? CopyDestinationSlot(m) : Read(m, kOwner + 0x14U).value_or(3U);
      if (state == 14U && index >= 3U) return kHidden;
      if (index < 3U) part = index;
    } else if (state == 8U || state == 10U) {
      const unsigned index = Read(m, kOwner + 0x18U).value_or(3U);
      if (index < 3U) part = Start + index;
    } else if (state == 37U) {
      part = Is(m, kOwner + 0x24U, 0U) ? DeleteCancel : DeleteErase;
    } else if (state == 17U) {
      part = Is(m, kOwner + 0x20U, 0U) ? OverwriteCancel : OverwriteAccept;
    } else if (state != 22U && state != 41U) {
      return kHidden; // The native cursor is parked at x=400.
    }
    if (part == Count) return std::nullopt;
    return PartTransform(l, pr, part, f.Bounds);
  }
  return std::nullopt;
}

// screen_model_hooks.h Apply, in the lower canvas's units (`shiftX` -40
// takes SariaUI's centring back off): composed into the draw's fresh view.
template <typename M> bool ApplyTransform(M &m, U32 view, U32 model, const Transform &t, float shiftX) {
  std::array<float, 12> v{}, mm{};
  if (!ReadFloats(m, view, v) || !ReadFloats(m, model + 0xCU, mm)) return false;
  const float ax = t.Anchored ? t.AnchorX : mm[3], ay = t.Anchored ? t.AnchorY : mm[7];
  const float tx = t.X + shiftX + ax * (1.0F - t.ScaleX), ty = t.Y + ay * (1.0F - t.ScaleY);
  for (unsigned row = 0; row < 3U; ++row) {
    const unsigned i = row * 4U;
    v[i + 3U] += v[i] * tx + v[i + 1U] * ty;
    v[i] *= t.ScaleX;
    v[i + 1U] *= t.ScaleY;
  }
  for (unsigned i = 0; i < 12U; ++i) m.Write32(view + i * 4U, std::bit_cast<U32>(v[i]));
  return true;
}

// ---- Name entry (file_select.h's name parts) ----

inline constexpr std::array<Rect, NameCount> kNameBounds{{{-2, 34, 322, 200},
                                                          {12, -2, 308, 38},
                                                          {2, 202, 102, 238},
                                                          {218, 202, 318, 238},
                                                          {-2, 34, 322, 200},
                                                          {34, 94, 158, 146},
                                                          {162, 94, 286, 146}}};
inline constexpr unsigned kNameSlideFrames = 12U; // 200 ms at 60 Hz
inline float NameEase(float t) {
  t = 1.0F - std::clamp(t, 0.0F, 1.0F);
  return 1.0F - t * t * t;
}
// A name part's pose, its slide in (`progress` 0..1) included.
inline Transform NameTransform(const Layout &l, const Presentation &pr, unsigned part, float progress = 1.0F) {
  if (part >= NameCount) return {40, 0};
  auto p = Valid(l.NameParts[part]) ? l.NameParts[part] : Pose{};
  if (part == Cancel || part == Okay || part == ConfirmNo || part == ConfirmYes)
    p.Scale *= PartFocus(l, pr, kNameFocus + part);
  const auto b = kNameBounds[part];
  const float remaining = 1.0F - NameEase(progress);
  // One travel for the box, keyboard and its shadow.
  float travel = 400.0F;
  for (unsigned moving : {Keyboard, KeyboardBackground, NameBox}) {
    const auto pose = Valid(l.NameParts[moving]) ? l.NameParts[moving] : Pose{};
    const auto bounds = kNameBounds[moving];
    travel = std::max(travel, 424.0F - (40.0F + pose.X + bounds.X() - (bounds.Right - bounds.Left) * pose.Scale / 2.0F));
  }
  const float down = std::max(48.0F, 264.0F - (p.Y + b.Y() - (b.Bottom - b.Top) * p.Scale / 2.0F));
  const bool slides = part == Keyboard || part == KeyboardBackground || part == NameBox;
  return {40.0F + p.X + (slides ? travel * remaining : 0.0F),
          p.Y + ((part == Cancel || part == Okay) ? down * remaining : 0.0F),
          p.Scale,
          p.Scale,
          b.X(),
          b.Y(),
          true};
}
inline unsigned NameQuadPart(unsigned q) {
  if (q == 0U) return Keyboard;
  if ((q >= 1U && q <= 7U) || (q >= 16U && q <= 25U) || q == 46U || (q >= 48U && q <= 56U)) return NameBox;
  if ((q >= 8U && q <= 11U) || (q >= 34U && q <= 36U)) return Cancel;
  if ((q >= 12U && q <= 15U) || (q >= 37U && q <= 39U)) return Okay;
  if ((q >= 26U && q <= 29U) || (q >= 40U && q <= 42U)) return ConfirmNo;
  if ((q >= 30U && q <= 33U) || (q >= 43U && q <= 45U)) return ConfirmYes;
  if (q == 47U) return Keyboard; // the pressed key
  return NameCount;
}
// The name atlases' quads (atlas 0: the keyboard, 1 quad; atlas 1: frames
// and keys, 62) posed in place, in the lower canvas's units; the entrance
// from the canonical rest positions. The native quad count is kept: the
// keyboard backing is not re-tiled and the box's edge fade not sliced.
inline constexpr std::array<U32, 2> kNameQuads{1U, 62U};
using NameGeometry = Geometry<62>;
template <typename M> bool ReadNameAtlas(M &m, unsigned atlas, NameGeometry &raw) {
  const U32 helper = Read(m, kNameOwner + 0x6CU + atlas * 4U).value_or(0U);
  const U32 count = kNameQuads[atlas];
  if (!Is(m, helper, count)) return false;
  if (!ReadFloats(m, Read(m, helper + 0x10U).value_or(0U), raw.Positions, count * 12U) ||
      !ReadFloats(m, Read(m, helper + 0x14U).value_or(0U), raw.Uvs, count * 8U) ||
      !ReadFloats(m, Read(m, helper + 0x18U).value_or(0U), raw.Colors, count * 16U))
    return false;
  raw.Count = count;
  return true;
}
template <typename M>
bool NameAtlas(M &m, unsigned atlas, const Layout &l, const Presentation &pr, float progress, NameGeometry &out) {
  if (atlas > 1U || !ReadNameAtlas(m, atlas, out)) return false;
  if (atlas == 1U)
    for (unsigned q : {1U, 3U, 4U, 6U, 16U, 18U, 19U, 21U, 22U, 24U, 48U, 50U, 51U, 53U, 54U, 56U}) PromptCapUvs(out, q, 360.0F);
  const U32 mode = Read(m, kNameOwner + 8U).value_or(0U);
  const bool western = Read(m, kNameOwner + 0x40U).value_or(0U) != 0U;
  const unsigned keyboard = mode < (western ? 3U : 2U) ? 0U : 1U;
  const U32 state = Read(m, kNameOwner + 4U).value_or(0U);
  const bool entering = progress < 1.0F && (state == 1U || state == 2U || state == 4U);
  for (unsigned q = 0; q < out.Count; ++q) {
    const unsigned part = atlas != 0U ? NameQuadPart(q) : Keyboard;
    auto b = Bounds(out, q, q);
    if (!b.Valid()) continue;
    if (progress <= 0.0F) {
      Hide(out, q);
      continue;
    }
    // The two name-field backings stay native for the glyphs' placement but
    // are not drawn; the insertion cursor (46) keeps only its bottom tenth.
    if (atlas != 0U && (q == 7U || q == 25U)) {
      Hide(out, q);
      continue;
    }
    if (entering && ((q == 0U && atlas == keyboard) || (atlas != 0U && q >= 1U && q <= 15U))) {
      const auto x = ReadFloat(m, kNameRestPositions + q * 8U), y = ReadFloat(m, kNameRestPositions + q * 8U + 4U);
      if (!x || !y) return false;
      const float dx = *x - b.Left, dy = *y - b.Top;
      for (unsigned v = 0; v < 4U; ++v) {
        out.Positions[q * 12U + v * 3U] += dx;
        out.Positions[q * 12U + v * 3U + 1U] += dy;
        if (part == NameBox) out.Colors[q * 16U + v * 4U + 3U] = 1.0F;
      }
      b = Bounds(out, q, q);
    }
    if (!b.Visible() || (q == 0U && entering && atlas != keyboard) || part == NameCount) {
      if (part == NameCount && b.Visible()) continue; // other native help keeps its layout
      Hide(out, q);
      continue;
    }
    if (atlas != 0U && q == 46U) {
      const float top = b.Top + 0.9F * (b.Bottom - b.Top);
      for (unsigned v = 0; v < 4U; ++v) {
        auto &y = out.Positions[q * 12U + v * 3U + 1U];
        if (y < top) {
          // The UV follows the cut edge.
          const float f = (top - b.Top) / (b.Bottom - b.Top);
          const unsigned other = v ^ 2U;
          auto &vv = out.Uvs[q * 8U + v * 2U + 1U];
          vv += (out.Uvs[q * 8U + other * 2U + 1U] - vv) * f;
          y = top;
        }
      }
    }
    const auto t = NameTransform(l, pr, part, progress);
    for (unsigned v = 0; v < 4U; ++v) {
      auto &x = out.Positions[q * 12U + v * 3U];
      auto &y = out.Positions[q * 12U + v * 3U + 1U];
      x = t.X - 40.0F + t.AnchorX + (x - t.AnchorX) * t.ScaleX;
      y = t.Y + t.AnchorY + (y - t.AnchorY) * t.ScaleY;
      if (part == NameBox) out.Colors[q * 16U + v * 4U + 3U] *= NameEase(progress);
    }
  }
  return true;
}
// The keyboard's soft shadow, in the lower canvas's units.
template <typename M> ShadowGeometry NameShadow(M &m, const Layout &l, const Presentation &pr, float progress) {
  ShadowGeometry out;
  const auto s = l.NameShadow;
  if (progress <= 0.0F || !s.Enabled) return out;
  const U32 mode = Read(m, kNameOwner + 8U).value_or(0U);
  const bool western = Read(m, kNameOwner + 0x40U).value_or(0U) != 0U;
  const unsigned keyboard = mode < (western ? 3U : 2U) ? 0U : 1U;
  const U32 helper = Read(m, kNameOwner + 0x6CU + keyboard * 4U).value_or(0U);
  std::array<float, 12> raw{};
  if (!ReadFloats(m, Read(m, helper + 0x10U).value_or(0U), raw)) return out;
  Rect b{std::min({raw[0], raw[3], raw[6], raw[9]}), std::min({raw[1], raw[4], raw[7], raw[10]}),
         std::max({raw[0], raw[3], raw[6], raw[9]}), std::max({raw[1], raw[4], raw[7], raw[10]})};
  if (!b.Valid()) return out;
  const U32 state = Read(m, kNameOwner + 4U).value_or(0U);
  const bool entering = progress < 1.0F && (state == 1U || state == 2U || state == 4U);
  if (entering) b = kNameBounds[Keyboard];
  else if (!b.Visible()) return out;
  const auto alpha = ReadFloat(m, Read(m, helper + 0x18U).value_or(0U) + 12U);
  if (!alpha) return out;
  const float spread = std::clamp(s.Spread, -20.0F, 40.0F);
  b.Left += s.X - spread, b.Right += s.X + spread, b.Top += s.Y - spread, b.Bottom += s.Y + spread;
  b.Left -= std::clamp(s.PaddingLeft, -240.0F, 400.0F);
  b.Right += std::clamp(s.PaddingRight, -240.0F, 400.0F);
  b.Top -= std::clamp(s.PaddingTop, -240.0F, 400.0F);
  b.Bottom += std::clamp(s.PaddingBottom, -240.0F, 400.0F);
  AddStoneShadow(out, b, entering ? 1.0F : *alpha, s.Opacity, std::clamp(s.Softness, 0.0F, 40.0F));
  const auto t = NameTransform(l, pr, Keyboard, progress);
  for (unsigned q = 0; q < out.Count; ++q)
    for (unsigned v = 0; v < 4U; ++v) {
      auto &x = out.Positions[q * 12U + v * 3U];
      auto &y = out.Positions[q * 12U + v * 3U + 1U];
      x = t.X - 40.0F + t.AnchorX + (x - t.AnchorX) * t.ScaleX;
      y = t.Y + t.AnchorY + (y - t.AnchorY) * t.ScaleY;
    }
  return out;
}
// The typed glyphs sit in their name slots (native code parks them at
// x=400 between states); every letter model follows the name field.
template <typename M>
Transform NameGlyphTransform(M &m, const Layout &l, const Presentation &pr, U32 controller, U32 model, unsigned index,
                             float progress) {
  const U32 helper = Read(m, kNameOwner + 0x70U).value_or(0U);
  if (!Is(m, helper, 62U)) return kHidden;
  const U32 positions = Read(m, helper + 0x10U).value_or(0U), colors = Read(m, helper + 0x18U).value_or(0U);
  for (unsigned q : {25U, 7U}) {
    std::array<float, 12> field{};
    if (!ReadFloats(m, positions + q * 48U, field)) continue;
    Rect b{std::min({field[0], field[3], field[6], field[9]}), std::min({field[1], field[4], field[7], field[10]}),
           std::max({field[0], field[3], field[6], field[9]}), std::max({field[1], field[4], field[7], field[10]})};
    const auto alpha = ReadFloat(m, colors + q * 64U + 12U);
    if (!b.Valid() || !b.Visible() || !alpha || *alpha <= 0.0F) continue;
    if (q == 7U && progress < 1.0F) {
      const auto x = ReadFloat(m, kNameRestPositions + q * 8U), y = ReadFloat(m, kNameRestPositions + q * 8U + 4U);
      if (!x || !y) return kHidden;
      const float dx = *x - b.Left, dy = *y - b.Top;
      b.Left += dx, b.Right += dx, b.Top += dy, b.Bottom += dy;
    }
    const U32 kind = Read(m, controller + 0x40U).value_or(0U);
    std::array<float, 2> origin{};
    if (kind == 1U) {
      // Placement is in the glyph mesh's live buffer.
      const U32 mesh = Read(m, model + 4U).value_or(0U);
      const U32 current = Read(m, mesh + 0x124U).value_or(2U);
      const U32 live = current < 2U ? Read(m, mesh + 0x1A0U + current * 4U).value_or(0U) : 0U;
      if (live == 0U || !ReadFloats(m, live, origin)) return kHidden;
      // The first model is the one-pixel shadow.
      if (Is(m, controller + 0x10U, model)) origin[0] -= 1.0F, origin[1] -= 1.0F;
    } else {
      const U32 reference = Read(m, controller + (kind == 2U ? 0x30U : 0x10U)).value_or(0U);
      if (!ReadFloats(m, reference + 0x3CU, origin)) return kHidden;
    }
    auto t = NameTransform(l, pr, NameBox, progress);
    t.X += (b.Left + 2.0F + 22.0F * float(index) - origin[0]) * t.ScaleX;
    t.Y += (b.Top + 2.0F - origin[1]) * t.ScaleY;
    return t;
  }
  return kHidden;
}
// Name entry's text and cursor models.
template <typename M>
std::optional<Transform> NameModelTransform(M &m, U32 model, const Layout &l, const Presentation &pr, float progress) {
  if (progress <= 0.0F) {
    // Held off screen until its entrance starts (the native glyphs too).
    for (unsigned i = 0; i < 12U; ++i) {
      const U32 controller = Read(m, kNameControllers + i * 4U).value_or(0U);
      if (!Pointer(controller, 0x4CU)) continue;
      const U32 kind = Read(m, controller + 0x40U).value_or(0U);
      const unsigned count = kind == 2U ? 9U : kind == 3U ? 1U : 2U;
      for (unsigned j = 0; j < count; ++j)
        if (Is(m, controller + 0x10U + j * 4U, model)) return kHidden;
    }
    return std::nullopt;
  }
  for (unsigned i = 0; i < 12U; ++i) {
    const U32 controller = Read(m, kNameControllers + i * 4U).value_or(0U);
    if (!Pointer(controller, 0x4CU)) continue;
    const U32 kind = Read(m, controller + 0x40U).value_or(0U);
    const unsigned count = kind == 2U ? 9U : kind == 3U ? 1U : 2U;
    for (unsigned j = 0; j < count; ++j)
      if (Is(m, controller + 0x10U + j * 4U, model))
        return i < 8U ? NameGlyphTransform(m, l, pr, controller, model, i, progress)
                      : NameTransform(l, pr, NameBox, progress);
  }
  const U32 cursor = Read(m, kNameOwner).value_or(0U);
  if (cursor != 0U && Is(m, cursor + 4U, model)) {
    const U32 mode = Read(m, kNameOwner + 8U).value_or(6U);
    if (!Is(m, kNameOwner + 4U, 4U) || mode > 4U) return kHidden;
    const unsigned part = mode == 4U ? (Is(m, kNameOwner + 0x2CU, 0U) ? ConfirmNo : ConfirmYes)
                          : Is(m, kNameOwner + 0x14U, 5U) ? (Is(m, kNameOwner + 0x28U, 0U) ? Cancel : Okay)
                                                          : Keyboard;
    return NameTransform(l, pr, part, progress);
  }
  return std::nullopt;
}

} // namespace Oot3dNativeGame::SariaFiles
