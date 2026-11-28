// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_hud.h): the HUD's renderer styling on its
// host primitives. Ported from SariaUI's magic_meter.h (Append), heart_contour.h,
// ammo_backdrop.h, carrot_animation.h, magic_lens_pulse.h and the HD-number
// placement of hud_hooks.h (CounterNumberLayout, NumberPositions)
// (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later). The per-texel parts
// SariaUI's HUD shader does are textures of oot3d_saria_hud_textures.h; the
// geometry and colours are applied here.

#include "oot3d_saria_hud_layout.h"
#include "oot3d_saria_hud_textures.h"
#include "oot3d_ui/ui_contract_types.h"
#include "oot3d_ui/ui_primitives.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Oot3dNativeGame::SariaHudStyle {

using oot3d::ui::UiPrimitive;
using oot3d::ui::UiPrimitiveRole;
using oot3d::ui::UiRect;

// The base semantic of a styled texture's identity (its addresses kept).
inline oot3d::ui::UiTextureIdentity Derived(const oot3d::ui::UiTextureIdentity &base, std::string semantic) {
  auto identity = base;
  identity.semantic_name = std::move(semantic);
  return identity;
}

// heart_contour.h PrepareContourQuad on a host sprite: the quad grows by the
// contours' reach and draws the styled copy of its cell.
inline bool StyleSprite(UiPrimitive &p, SariaHudTextures::SpriteKind kind, const SariaHud::Style &style) {
  using namespace SariaHudTextures;
  auto &d = p.destination;
  if (!p.visible || p.uv_quarter_turn || !(d.width > 0.0F) || !(d.height > 0.0F) || !(p.uv.width > 0.0F) ||
      !(p.uv.height > 0.0F) || p.texture.semantic_name.empty() || p.texture.semantic_name.starts_with(kPrefix))
    return false;
  const float ux = p.uv.width / d.width, uy = p.uv.height / d.height;
  const float qx = QuantizeUvPerUnit(ux), qy = QuantizeUvPerUnit(uy);
  if (!(qx > 0.0F) || !(qy > 0.0F)) return false;
  const auto pad = SpriteGeometry(kind, style, qx, qy);
  // The texture spans the cell and pad*q of UV each side; this quad draws
  // the cell at `u` UV per unit.
  const float left = pad.Left * qx / ux, top = pad.Top * qy / uy;
  p.texture = Derived(p.texture, SpriteSemantic(kind, p.uv, qx, qy, p.texture.semantic_name));
  d = {d.x - left, d.y - top, d.width + 2.0F * left, d.height + 2.0F * top};
  p.uv = {0.0F, 0.0F, 1.0F, 1.0F};
  return true;
}

// Hearts: tint and the outline (double defence: its white rim instead).
inline unsigned StyleHearts(std::span<UiPrimitive> primitives, const SariaHud::Style &style) {
  if (!style.HeartContours() && !style.CustomHeartColor()) return 0U;
  unsigned styled = 0U;
  for (auto &p : primitives) {
    if (p.role != UiPrimitiveRole::Heart) continue;
    // Defence hearts are the atlas' top 78 rows.
    const bool defense = p.uv.y + p.uv.height * 0.5F < 78.0F / 256.0F;
    styled += StyleSprite(p, defense ? SariaHudTextures::SpriteKind::DefenseHeart : SariaHudTextures::SpriteKind::Heart,
                          style);
  }
  return styled;
}

inline bool StyleRupeeGem(std::span<UiPrimitive> primitives, const SariaHud::Style &style) {
  if (!style.RupeeContour.Enabled || style.RupeeContour.Opacity <= 0.0F) return false;
  bool styled = false;
  for (auto &p : primitives)
    if (p.role == UiPrimitiveRole::RupeeIcon) styled |= StyleSprite(p, SariaHudTextures::SpriteKind::RupeeGem, style);
  return styled;
}

// --- magic_meter.h Append ----------------------------------------------------

inline bool MagicValid(const SariaHud::Style &s) {
  return std::isfinite(s.MagicWidth) && s.MagicWidth >= 0.5F && s.MagicWidth <= 4.0F && std::isfinite(s.MagicHeight) &&
         s.MagicHeight >= 1.0F && s.MagicHeight <= 8.0F && std::isfinite(s.MagicBorder) && s.MagicBorder >= 0.0F &&
         s.MagicBorder <= 4.0F && std::isfinite(s.MagicPaddingRatio) && s.MagicPaddingRatio > 0.0F &&
         std::isfinite(s.MagicBackgroundOpacity) && s.MagicBackgroundOpacity >= 0.0F && s.MagicBackgroundOpacity <= 1.0F;
}

// magic_lens_pulse.h: Interface_UpdateMagicBar's grey/white cycle while the
// Lens of Truth drains magic (elapsed < 0: not active).
inline float LensBrightness(std::int64_t elapsedUs) {
  if (elapsedUs < 0) return 1.0F;
  constexpr float gray = 150.0F / 255.0F;
  const auto phase = elapsedUs % 300000;
  if (phase < 100000) return 1.0F - (1.0F - gray) * (float(phase) / 100000.0F);
  if (phase < 150000) return gray;
  if (phase < 250000) return gray + (1.0F - gray) * (float(phase - 150000) / 100000.0F);
  return 1.0F;
}

struct LensPulse {
  std::int64_t Start = -1, Last = -1;
  std::int64_t Sample(bool active, std::int64_t now) {
    if (!active) Start = -1;
    else if (Start < 0 || now < Last) Start = now;
    Last = now;
    return Start < 0 ? -1 : now - Start;
  }
};

// The four native magic quads (59 left cap, 60 middle, 61 right cap, 62
// fill), already placed, replaced by the shadow, contour, background and
// fill of SariaUI's rounded meter. Untouched unless they are the verified
// native shape (8-unit caps, an 82 or 164 wide frame, a fill inside it).
inline bool StyleMagicMeter(std::vector<UiPrimitive> &output, std::size_t first, const SariaHud::Style &style,
                            float lensBrightness) {
  using namespace SariaHudTextures;
  std::array<UiPrimitive *, 4> quad{};
  for (std::size_t i = first; i < output.size(); ++i) {
    auto &p = output[i];
    if ((p.role == UiPrimitiveRole::MagicFrame || p.role == UiPrimitiveRole::MagicFill) && p.source_quad >= 59U &&
        p.source_quad <= 62U)
      quad[p.source_quad - 59U] = &p;
  }
  if (!MagicValid(style) || quad[0] == nullptr || quad[1] == nullptr || quad[2] == nullptr) return false;
  const auto &cap = quad[0]->destination;
  const float fx = cap.width / 8.0F, fy = cap.height / 8.0F;
  if (!(fx > 0.0F) || !(fy > 0.0F)) return false;
  const float ox = cap.x, oy = cap.y;
  const auto &right = quad[2]->destination;
  const float width = (right.x + right.width - ox) / fx;
  if (!std::isfinite(width) || (std::abs(width - 82.0F) > 0.05F && std::abs(width - 164.0F) > 0.05F)) return false;
  const auto near = [](float a, float b) { return std::abs(a - b) < 0.05F; };
  bool fillVisible = false;
  float fraction = 0.0F;
  if (quad[3] != nullptr && quad[3]->visible) {
    const auto &fill = quad[3]->destination;
    const float fillWidth = fill.width / fx;
    if (fillWidth < -0.05F || fillWidth > width - 4.0F + 0.05F) return false;
    fillVisible = fillWidth > 0.0F && near((fill.x - ox) / fx, 2.0F) && near((fill.y - oy) / fy, 2.0F);
    if (fillWidth > 0.0F && !fillVisible) return false;
    fraction = std::clamp(fillWidth / (width - 4.0F), 0.0F, 1.0F);
  }
  const float frameAlpha = quad[0]->color.alpha;
  const float fillAlpha = quad[3] != nullptr ? quad[3]->color.alpha : 0.0F;
  const bool visible = quad[0]->visible;
  const auto frameTexture = quad[0]->texture;
  const auto layer = quad[0]->layer;
  // Local units (native atlas pixels) to canvas units.
  const float padding = 2.0F * style.MagicBorder * style.MagicPaddingRatio;
  const float barWidth = std::max(width * style.MagicWidth, 2.0F * padding + 1.0F);
  const float barHeight = std::max(4.0F * (style.MagicHeight + style.MagicBorder), 2.0F * padding + 1.0F);
  const float fillHeight = barHeight - 2.0F * padding;
  const float bw = barWidth * fx, bh = barHeight * fy, cx = ox + bw * 0.5F, cy = oy + bh * 0.5F;
  const auto &contour = style.MagicContour;
  const bool bordered = contour.Enabled && contour.Opacity > 0.0F && contour.Width > 0.0F && contour.Height > 0.0F;
  const bool shadowed = style.MagicShadow.Enabled && style.MagicShadow.Strength > 0.0F;
  const float unit = bordered ? contour.Width : 1.0F;
  const float halfUnits = std::min(bw * 0.5F / unit, bh * 0.5F / unit);
  const float radius = bordered ? std::clamp(style.MagicRoundness, 0.0F, 1.0F) * (1.0F + halfUnits) * unit : 0.0F;
  const float innerRadius = std::max(radius - unit, 0.0F);
  // Drop the native quads.
  output.erase(std::remove_if(output.begin() + static_cast<std::ptrdiff_t>(first), output.end(),
                              [](const UiPrimitive &p) {
                                return (p.role == UiPrimitiveRole::MagicFrame || p.role == UiPrimitiveRole::MagicFill) &&
                                       p.source_quad >= 59U && p.source_quad <= 62U;
                              }),
               output.end());
  const auto emit = [&](const MeterShapeParameters &shape, float centerX, float centerY, oot3d::ui::UiColor color,
                        UiRect uv = {0.0F, 0.0F, 1.0F, 1.0F}, std::optional<UiRect> destination = std::nullopt) {
    UiPrimitive p;
    p.subsystem = oot3d::ui::UiSubsystem::GameplayHud;
    p.role = UiPrimitiveRole::MagicFrame;
    p.owner_address = 0x0050AF34U;
    p.source_quad = 59U;
    p.texture = Derived(frameTexture, MeterSemantic(shape));
    p.texture.guest_resource_address = p.texture.guest_surface_address = 0U;
    p.destination = destination.value_or(UiRect{centerX - shape.ExtentX, centerY - shape.ExtentY,
                                                2.0F * shape.ExtentX, 2.0F * shape.ExtentY});
    p.uv = uv;
    p.color = color;
    p.layer = layer;
    p.visible = visible && color.alpha > 0.0F && p.destination.width > 0.0F;
    output.push_back(std::move(p));
  };
  if (frameAlpha > 0.0F && bordered && shadowed) {
    const float feather = style.MagicShadow.Blur * unit / std::sqrt(contour.Width * contour.Height);
    const float rim = unit;
    emit({MeterShape::Shadow, bw * 0.5F + rim, bh * 0.5F + rim, radius, unit, feather, bw * 0.5F + rim + feather,
          bh * 0.5F + rim + feather},
         cx + contour.X + style.MagicShadow.X, cy + contour.Y + style.MagicShadow.Y,
         {0.0F, 0.0F, 0.0F, frameAlpha * style.MagicShadow.Strength});
  }
  if (frameAlpha > 0.0F && bordered)
    emit({MeterShape::Ring, bw * 0.5F, bh * 0.5F, radius, unit, std::clamp(contour.Softness, 0.0F, 1.0F),
          bw * 0.5F + unit, bh * 0.5F + unit},
         cx + contour.X, cy + contour.Y,
         {contour.Color[0] * lensBrightness, contour.Color[1] * lensBrightness, contour.Color[2] * lensBrightness,
          frameAlpha * contour.Opacity});
  const MeterShapeParameters mask{MeterShape::Mask, bw * 0.5F, bh * 0.5F, innerRadius, unit, 0.0F, bw * 0.5F, bh * 0.5F};
  if (style.MagicBackgroundOpacity > 0.0F)
    emit(mask, cx, cy, {0.0F, 0.0F, 0.0F, frameAlpha * style.MagicBackgroundOpacity});
  if (fillVisible) {
    // The fill keeps its fraction of the inner width; the bar's rounded
    // corners clip it (the fill samples the same mask).
    const float px = padding * fx, py = padding * fy, fw = (bw - 2.0F * px) * fraction, fh = fillHeight * fy;
    emit(mask, cx, cy, {style.MagicFill[0], style.MagicFill[1], style.MagicFill[2], fillAlpha},
         {px / bw, py / bh, fw / bw, fh / bh}, UiRect{ox + px, oy + py, fw, fh});
  }
  return true;
}

// --- HD numbers ----------------------------------------------------------------

// A number primitive drawn from its HD cell (`variant`'s atlas): the cell
// grows by the atlas padding. False: not a native digit cell.
inline bool StyleDigit(UiPrimitive &p, SariaHudTextures::NumberVariant variant) {
  using namespace SariaHudTextures;
  if (p.texture.semantic_name.empty() || p.texture.semantic_name.starts_with(kPrefix) || p.uv_quarter_turn)
    return false;
  const float x = p.uv.x * kNumberAtlasWidth, y = p.uv.y * kNumberAtlasHeight;
  const float w = p.uv.width * kNumberAtlasWidth, h = p.uv.height * kNumberAtlasHeight;
  const auto cell = FindNumberCell(x, y, w, h);
  if (!cell || !(p.destination.width > 0.0F) || !(p.destination.height > 0.0F)) return false;
  const float sx = p.destination.width / w, sy = p.destination.height / h;
  const float cellWidth = cell->Cell % 11U == 10U ? 8.0F : 12.0F;
  p.texture = Derived(p.texture, NumberSemantic(variant, p.texture.semantic_name));
  p.uv = HdNumberCellUv(*cell);
  p.destination = {p.destination.x - kNumberPad * sx, p.destination.y - kNumberPad * sy,
                   (cellWidth + 2.0F * kNumberPad) * sx, (h + 2.0F * kNumberPad) * sy};
  return true;
}

// hud_hooks.h NumberPositions on placed digit rectangles: digits move by
// `spacing` (native digit units times `unit`) per rank from the anchored
// edge, then scale about it by the text pose (canvas units).
inline void NumberPositions(std::span<UiPrimitive *> digits, const SariaHud::Pose &text, float spacing, float unit,
                            bool right) {
  if (digits.empty() || !SariaHud::Valid(text) || !std::isfinite(spacing) || spacing < -8.0F || spacing > 24.0F) return;
  float left = INFINITY, top = INFINITY, end = -INFINITY, bottom = -INFINITY;
  for (const auto *p : digits) {
    left = std::min(left, p->destination.x), top = std::min(top, p->destination.y);
    end = std::max(end, p->destination.x + p->destination.width);
    bottom = std::max(bottom, p->destination.y + p->destination.height);
  }
  const float ax = right ? end : left, ay = right ? bottom : top;
  std::vector<float> x0(digits.size());
  for (std::size_t i = 0; i < digits.size(); ++i) x0[i] = digits[i]->destination.x;
  for (std::size_t i = 0; i < digits.size(); ++i) {
    int rank = 0;
    for (std::size_t o = 0; o < digits.size(); ++o)
      rank += right ? -(x0[o] > x0[i] + 0.01F) : (x0[o] < x0[i] - 0.01F);
    auto &d = digits[i]->destination;
    const float nx = ax + (d.x - ax + float(rank) * spacing * unit) * text.Scale + text.X;
    const float ny = ay + (d.y - ay) * text.Scale + text.Y;
    d = {nx, ny, d.width * text.Scale, d.height * text.Scale};
  }
}

// The Single Screen B/X/Y/I/II ammo counts (each counter's digits share an
// owner and descriptor): HD digits, SariaUI's ammo text pose and spacing, and
// a soft backdrop behind each counter.
inline unsigned StyleAmmoCounts(std::vector<UiPrimitive> &output, std::size_t first, const SariaHud::Style &style) {
  using namespace SariaHudTextures;
  if (!style.HdNumbers || !style.Ammo.Enabled) return 0U;
  unsigned counters = 0U;
  std::vector<UiPrimitive> backdrops;
  std::vector<bool> done(output.size(), false);
  for (std::size_t i = first; i < output.size(); ++i) {
    if (done[i] || output[i].role != UiPrimitiveRole::AmmoCounter || !output[i].visible) continue;
    std::vector<UiPrimitive *> digits;
    float alpha = 0.0F, unit = 0.0F;
    for (std::size_t j = i; j < output.size(); ++j) {
      auto &p = output[j];
      if (done[j] || p.role != UiPrimitiveRole::AmmoCounter || !p.visible || p.owner_address != output[i].owner_address ||
          p.descriptor_address != output[i].descriptor_address)
        continue;
      done[j] = true;
      const float nativeHeight = p.uv.height * kNumberAtlasHeight;
      if (!StyleDigit(p, NumberVariant::Ammo)) continue;
      // Canvas units per native digit pixel.
      unit = p.destination.height / (nativeHeight + 2.0F * kNumberPad);
      alpha = std::max(alpha, p.color.alpha);
      digits.push_back(&p);
    }
    if (digits.empty()) continue;
    // Spacing and the pose act on the native cells, not the padded ones.
    for (auto *p : digits) {
      auto &d = p->destination;
      d = {d.x + kNumberPad * unit, d.y + kNumberPad * unit, d.width - 2.0F * kNumberPad * unit,
           d.height - 2.0F * kNumberPad * unit};
    }
    NumberPositions(digits, style.Ammo.Text, style.Ammo.Spacing, unit, true);
    float lo[2]{INFINITY, INFINITY}, hi[2]{-INFINITY, -INFINITY};
    for (auto *p : digits) {
      auto &d = p->destination;
      lo[0] = std::min(lo[0], d.x), lo[1] = std::min(lo[1], d.y);
      hi[0] = std::max(hi[0], d.x + d.width), hi[1] = std::max(hi[1], d.y + d.height);
      const float pad = kNumberPad * unit * style.Ammo.Text.Scale;
      d = {d.x - pad, d.y - pad, d.width + 2.0F * pad, d.height + 2.0F * pad};
    }
    ++counters;
    const auto &b = style.AmmoBackdrop;
    if (!b.Enabled || !(b.Opacity > 0.0F)) continue;
    UiPrimitive back = *digits.front();
    const float rx = (hi[0] - lo[0]) * 0.5F * std::clamp(b.Width, 0.25F, 4.0F);
    const float ry = (hi[1] - lo[1]) * 0.5F * std::clamp(b.Height, 0.25F, 4.0F);
    const float cx = (lo[0] + hi[0]) * 0.5F + std::clamp(b.X, -20.0F, 20.0F);
    const float cy = (lo[1] + hi[1]) * 0.5F + std::clamp(b.Y, -20.0F, 20.0F);
    back.texture = {};
    back.texture.semantic_name = OvalSemantic(b.Softness);
    back.destination = {cx - rx, cy - ry, 2.0F * rx, 2.0F * ry};
    back.uv = {0.0F, 0.0F, 1.0F, 1.0F};
    back.color = {0.0F, 0.0F, 0.0F, std::clamp(alpha, 0.0F, 1.0F) * std::clamp(b.Opacity, 0.0F, 1.0F)};
    back.layer = back.layer > 0U ? back.layer - 1U : 0U;
    back.role = UiPrimitiveRole::Unknown;
    backdrops.push_back(std::move(back));
  }
  output.insert(output.end(), backdrops.begin(), backdrops.end());
  return counters;
}

// --- carrot_animation.h ----------------------------------------------------------

struct CarrotInput {
  std::uint32_t Play = 0U, Player = 0U, Horse = 0U;
  unsigned Count = 0U;
  bool Visible = false, Valid = false;
};

// The six carrots: SariaUI's spend bounce (after its delay), fade in and out
// with the riding HUD, and the drop shadow under the row.
class CarrotAnimation {
public:
  static constexpr std::int64_t kFadeUs = 150000, kSpendUs = 160000;
  // `row`: this frame's six carrot primitives (empty when not drawn).
  // Replaces them in `output` (from `first`) with the animated row.
  void Apply(std::vector<UiPrimitive> &output, std::size_t first, const CarrotInput &next, std::int64_t now,
             const SariaHud::Style &style, float carrotShadowY) {
    std::array<std::optional<UiPrimitive>, 6> row{};
    for (std::size_t i = first; i < output.size(); ++i) {
      const auto &p = output[i];
      if (p.role == UiPrimitiveRole::HorseStamina && p.source_quad >= 86U && p.source_quad <= 91U)
        row[p.source_quad - 86U] = p;
    }
    output.erase(std::remove_if(output.begin() + static_cast<std::ptrdiff_t>(first), output.end(),
                                [](const UiPrimitive &p) {
                                  return p.role == UiPrimitiveRole::HorseStamina && p.source_quad >= 86U &&
                                         p.source_quad <= 91U;
                                }),
                 output.end());
    if (!next.Valid) {
      *this = {};
      return;
    }
    if (!mSeen || mPrior.Play != next.Play || mPrior.Player != next.Player ||
        (mPrior.Visible && next.Visible && mPrior.Horse != next.Horse) || now < mLast || now - mLast > 250000) {
      *this = {};
    }
    if (!mSeen) mSeen = true, mChanged = now;
    if (next.Visible != mTarget) {
      mFrom = Opacity(now);
      mChanged = now;
      mTarget = next.Visible;
    }
    const bool complete = std::all_of(row.begin(), row.end(), [](const auto &p) { return p.has_value(); });
    if (next.Visible && complete) {
      if (mCached && mPrior.Visible && mPrior.Horse == next.Horse && next.Count < mPrior.Count)
        for (unsigned i = next.Count; i < mPrior.Count && i < 6U; ++i) {
          mSpent[i] = now + DelayUs(style.CarrotDelay);
          mOld[i] = mRow[i];
        }
      for (unsigned i = 0; i < 6U; ++i) {
        if (i < next.Count) mSpent[i].reset();
        mRow[i] = *row[i];
      }
      mCached = true;
    }
    mPrior = next;
    mLast = now;
    const float opacity = Opacity(now) * (std::isfinite(style.CarrotOpacity) ? std::clamp(style.CarrotOpacity, 0.0F, 1.0F) : 1.0F);
    if (!mCached || opacity <= 0.0F) return;
    std::vector<UiPrimitive> sprites;
    for (unsigned i = 0; i < 6U; ++i) {
      const float t = mSpent[i] ? std::clamp(float(now - *mSpent[i]) / float(kSpendUs), 0.0F, 1.0F) : 1.0F;
      const float bounce = mSpent[i] && t > 0.0F && t < 1.0F ? std::sin(t * 3.14159265F) : 0.0F;
      const bool previous = mSpent[i] && now < *mSpent[i];
      UiPrimitive p = mRow[i];
      // The charged artwork until the delay ends; the cell's half-texel inset.
      p.uv = Inset(previous ? mOld[i].uv : mRow[i].uv);
      p.destination.y -= 3.0F * bounce;
      p.color.alpha *= opacity;
      p.visible = p.color.alpha > 0.0F;
      sprites.push_back(std::move(p));
    }
    if (style.CarrotShadow && std::isfinite(style.CarrotShadowOpacity) && style.CarrotShadowOpacity > 0.0F) {
      const float dx = std::isfinite(style.CarrotShadowX) ? std::clamp(style.CarrotShadowX, -12.0F, 12.0F) : 0.0F;
      const float dy = std::isfinite(carrotShadowY) ? std::clamp(carrotShadowY, -12.0F, 12.0F) : 0.0F;
      for (const auto &sprite : std::vector<UiPrimitive>(sprites)) {
        UiPrimitive shadow = sprite;
        shadow.destination.x += dx;
        shadow.destination.y += dy;
        shadow.color = {0.0F, 0.0F, 0.0F, sprite.color.alpha * std::min(style.CarrotShadowOpacity, 1.0F)};
        shadow.layer = sprite.layer > 0U ? sprite.layer - 1U : 0U;
        output.push_back(std::move(shadow));
      }
    }
    output.insert(output.end(), sprites.begin(), sprites.end());
  }
  float Opacity(std::int64_t now) const {
    const float step = std::clamp(float(now - mChanged) / float(kFadeUs), 0.0F, 1.0F);
    return mTarget ? std::min(1.0F, mFrom + step) : std::max(0.0F, mFrom - step);
  }

private:
  static std::int64_t DelayUs(float seconds) {
    return std::isfinite(seconds) ? std::int64_t(std::clamp(seconds, 0.0F, 2.0F) * 1000000.0F) : 0;
  }
  // Each carrot is a 24x24 cell: sample half a source texel inside it.
  static UiRect Inset(UiRect uv) {
    const float ix = uv.width / 48.0F, iy = uv.height / 48.0F;
    return {uv.x + ix, uv.y + iy, uv.width - 2.0F * ix, uv.height - 2.0F * iy};
  }
  std::array<UiPrimitive, 6> mRow{}, mOld{};
  std::array<std::optional<std::int64_t>, 6> mSpent{};
  CarrotInput mPrior{};
  std::int64_t mLast = 0, mChanged = 0;
  float mFrom = 0.0F;
  bool mSeen = false, mTarget = false, mCached = false;
};

} // namespace Oot3dNativeGame::SariaHudStyle
