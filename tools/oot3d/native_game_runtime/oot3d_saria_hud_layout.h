// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): where the in-game HUD goes.
// Ported from SariaUI's hud_layout.h, user_hud.h, user_hud_config.h,
// hud_buttons_layout.h, hud_defaults.h and dpad_layout.h
// (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later). The authored layout is
// SariaUI's shipped one (src/oot3d/defaults/presentation.ini, [HUD]); the
// player's own offsets are its UserHUD/ keys, read from config/saria_hud.ini
// instead of Qt's QSettings. There is no layout editor.
//
// The styling values (Style: magic meter, heart and rupee contours, HD
// numbers, backdrops, carrots) are its shipped [HUD] and [HDNumbers] ones;
// oot3d_saria_hud_style.h applies them.

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace Oot3dNativeGame::SariaHud {

struct Pose {
  float X = 0.0F, Y = 0.0F, Scale = 1.0F;
};

enum Element : unsigned {
  Hearts, Rupees, Magic, AButton, LoadingIcon, Minimap, Keys, Timer, Minigame, ShardAgony,
  TargetIndicator, Carrots, ElementCount
};

// The player's offsets (UserHUD): the first entries in Element order.
enum UserElement : unsigned {
  UserOutsideMinimap = ElementCount, UserBButton, UserItemButtons, UserDpad, UserXButton,
  UserYButton, UserIButton, UserIIButton, UserCounterGroup, UserElementCount
};
inline constexpr std::array<const char *, UserElementCount> kUserElementNames{
    "hearts", "rupees", "magic", "a_button", "loading_icon", "minimap", "keys", "timer",
    "minigame", "shard_agony", "target_indicator", "carrots", "outside_minimap", "b_button",
    "item_buttons", "dpad", "x_button", "y_button", "i_button", "ii_button", "counter_group"};

struct Adjustment {
  float X = 0.0F, Y = 0.0F, Scale = 0.0F; // Scale is a percentage change.
};
// Whole units from config/saria_hud.ini (SariaUI's); split screen's halves
// add fractions (SplitHalfUserLayout).
struct Padding {
  float Top = 0.0F, Bottom = 0.0F, Left = 0.0F, Right = 0.0F;
};
inline constexpr int kSidePaddingLimit = 100, kVerticalPaddingLimit = 40;
inline constexpr float kMaxCounterDistance = 64.0F;

struct UserLayout {
  std::array<Adjustment, UserElementCount> Items{};
  Padding Pad{};
  float OverallScale = 1.0F, OverallOpacity = 1.0F, MinimapOpacity = 1.0F;
  float ButtonX = 0.0F, ButtonY = 0.0F, ButtonScale = 0.0F;
  float CounterDistanceOffset = 0.0F, HeartSpacing = 0.0F;
};

enum Button : unsigned { B, X, Y, I, II, ButtonCount };
struct ButtonEntry {
  bool Enabled = true;
  Pose Placement{};
};
struct ButtonLayout {
  bool ShowItems = true;
  std::array<Adjustment, 4> UserItems{}; // Effective layout only.
  float MinigameBX = 0.0F;
  float ItemX = 0.0F, ItemY = 0.0F, ItemScale = 1.0F;
  // hud_buttons.h: the X/Y/I/II letters about each bubble and the sword in
  // B, relative to the button pose.
  Pose ItemLabels{}, ItemIcons{};
  std::array<ButtonEntry, ButtonCount> Buttons{{{true, {336.0F, 215.5F, 1.0F}},
                                                {true, {304.0F, 124.0F, 1.0F}},
                                                {true, {270.0F, 158.0F, 1.0F}},
                                                {true, {304.0F, 192.0F, 1.0F}},
                                                {true, {338.0F, 158.0F, 1.0F}}}};
};

struct DpadPose {
  float X = 0.0F, Y = 0.0F, ScaleX = 1.0F, ScaleY = 1.0F;
};
// SariaUI's slots: up (its Navi), right, left, down.
struct DpadLayout {
  bool Enabled = true;
  float NaviPulseSpeed = 1.0F;
  DpadPose Group{};
  std::array<DpadPose, 4> Icons{};
};
inline constexpr float kDpadCenterX = 36.0F, kDpadCenterY = 88.0F;

// The renderer styling (SariaUI's magic_meter.h, heart_contour.h,
// ammo_backdrop.h, carrot_animation.h, hd_rupee_font and the [HDNumbers]
// settings). Units are 400x240 canvas units unless noted.
struct Contour {
  bool Enabled = false;
  float Width = 1.0F, Height = 1.0F, Opacity = 0.65F, X = 0.0F, Y = 0.0F, Softness = 0.0F;
  std::array<float, 3> Color{};
};
struct DropShadow {
  bool Enabled = false;
  float X = 1.5F, Y = 2.0F, Blur = 1.0F, Strength = 0.6F;
};
// hd_rupee_font.h RupeeShadow, in native digit pixels.
struct DigitShadow {
  bool Enabled = true;
  float X = 0.75F, Y = 0.75F, Blur = 0.0F, Strength = 0.8F;
};
struct DigitOutline {
  bool Enabled = false;
  float Thickness = 1.0F; // Native digit pixels, 0.25..3.
  std::array<float, 3> Color{0.08F, 0.08F, 0.08F};
};
// One HD counter kind: on/off, its local text pose and extra digit advance.
struct NumberText {
  bool Enabled = true;
  Pose Text{};
  float Spacing = 0.0F;
};
struct Backdrop {
  bool Enabled = false;
  float X = 0.0F, Y = 1.0F, Width = 1.25F, Height = 1.25F, Softness = 0.75F, Opacity = 0.3F;
};
inline constexpr std::array<float, 3> kNativeHeartColor{1.0F, 0.0F, 0.0F};
inline constexpr std::array<float, 3> kNativeMagicFill{2.0F / 15.0F, 1.0F, 2.0F / 15.0F};
struct Style {
  bool HdNumbers = true, HdBold = false;
  NumberText Rupees, Timer, Ammo, Score, Skulltula;
  DigitShadow Shadow{};
  DigitOutline Outline{};
  Backdrop AmmoBackdrop{}, RupeeBackdrop{};
  Contour HeartShadow{}, HeartOutline{.Color = {1.0F, 1.0F, 1.0F}}, HeartDefense{.Color = {1.0F, 1.0F, 1.0F}};
  std::array<float, 3> HeartColor = kNativeHeartColor;
  float HeartBrightness = 1.0F;
  Contour RupeeContour{}, MagicContour{};
  float MagicRoundness = 0.0F;
  DropShadow MagicShadow{};
  float MagicWidth = 1.0F, MagicHeight = 1.0F, MagicBorder = 1.0F, MagicPaddingRatio = 1.0F;
  std::array<float, 3> MagicFill = kNativeMagicFill;
  float MagicBackgroundOpacity = 1.0F;
  bool CarrotShadow = false;
  float CarrotShadowX = 1.5F, CarrotShadowOpacity = 0.8F, CarrotOpacity = 1.0F, CarrotDelay = 0.0F;
  bool CustomHeartColor() const { return HeartBrightness != 1.0F || HeartColor != kNativeHeartColor; }
  bool HeartContours() const { return HeartShadow.Enabled || HeartOutline.Enabled || HeartDefense.Enabled; }
  bool OutlineHdRupees() const { return HdNumbers && Rupees.Enabled && Outline.Enabled; }
  bool OutlineHdTimer() const { return HdNumbers && Timer.Enabled && Outline.Enabled; }
  bool OutlineHdSkulltula() const { return HdNumbers && Skulltula.Enabled && Outline.Enabled; }
};

struct Layout {
  std::array<Pose, ElementCount> Poses{};
  Padding Pad{};
  float OverallOpacity = 1.0F, MinimapOpacity = 1.0F, OverallScale = 1.0F;
  float CounterDistance = 20.0F; // Between the two counter pivots at 1x.
  float RupeeNumberGap = 0.0F;
  bool MinimapLockCorner = true;
  Pose OutsideMinimap{};
  Pose NaviText{};
  float CarrotSpacing = 0.0F, CarrotShadowY = 0.0F;
  float HeartSpacing = 0.0F;
  float MagicOneRowY = 2.0F, MagicTwoRowY = 13.0F;
  struct Style Style{};
  Pose &operator[](unsigned element) { return Poses[element]; }
  const Pose &operator[](unsigned element) const { return Poses[element]; }
};

// The authored ("F1") layout SariaUI ships: hud_defaults.h with
// presentation.ini's [HUD] values over it.
inline Layout AuthoredLayout() {
  Layout l;
  l[Hearts] = {-8.6F, 2.9F, 0.87F};
  l[Rupees] = {-10.3F, 0.0F, 0.84F};
  l[Magic] = {-7.8F, -9.3F, 0.67F};
  l[AButton] = {-88.3F, -167.8F, 0.8F};
  l[LoadingIcon] = {25.8F, 5.0F, 0.87F};
  l[Minimap] = {271.0F, -1.6F, 1.0F};
  l[Keys] = {-14.2F, 2.6F, 0.95F};
  l[Timer] = {11.7F, -5.8F, 0.86F};
  l[Minigame] = {0.0F, 0.7F, 1.0F};
  l[ShardAgony] = {-26.6F, 68.9F, 0.52F};
  l[TargetIndicator] = {400.0F, 0.0F, 0.1F};
  l[Carrots] = {0.0F, 182.0F, 0.71F};
  l.OutsideMinimap = {271.0F, -1.6F, 1.0F};
  l.NaviText = {0.0F, 37.6F, 1.0F};
  l.Pad = {-2, -3, -3, -4};
  l.OverallScale = 0.944643497467041F;
  l.CounterDistance = 20.879119873046875F;
  l.RupeeNumberGap = 2.6F;
  l.CarrotShadowY = 1.4F;
  l.HeartSpacing = -3.0F;
  l.MagicOneRowY = 3.4F;
  l.MagicTwoRowY = 13.0F;
  // presentation.ini [HUD] hearts/rupees/magic/carrots and [HDNumbers]
  // (which LoadHDNumbers reads over the older [HUD] rupee and timer keys).
  auto &s = l.Style;
  s.HeartColor = {1.0F, 0.08957654237747192F, 0.08957654237747192F};
  s.HeartBrightness = 1.0299999713897705F;
  s.HeartShadow = {false, 2.18F, 2.17F, 0.12F, 0.0F, 0.0F, 1.0F, {0.0F, 0.0F, 0.0F}};
  s.HeartOutline = {true, 0.47F, 0.47F, 1.0F, 0.0F, 0.0F, 0.0F,
                    {0.2235294133424759F, 0.18039216101169586F, 0.2823529541492462F}};
  s.HeartDefense = {true, 0.77F, 0.77F, 1.0F, 0.0F, 0.0F, 0.0F, {1.0F, 1.0F, 1.0F}};
  s.RupeeContour = {true, 0.25F, 0.25F, 0.05F, 1.2F, 1.2F, 1.0F, {0.0F, 0.0F, 0.0F}};
  s.Outline = {true, 1.09F, {0.0F, 0.0F, 0.0F}};
  s.MagicBackgroundOpacity = 0.75F;
  s.MagicBorder = 0.36F;
  s.MagicContour = {true, 1.18F, 1.18F, 1.0F, 0.0F, 0.0F, 0.0F, {1.0F, 1.0F, 1.0F}};
  s.MagicRoundness = 0.53F;
  s.MagicFill = {0.014925360679626465F, 1.0F, 0.0F};
  s.MagicHeight = 2.14F;
  s.MagicShadow = {true, 1.5F, 1.8F, 0.6F, 0.32F};
  s.CarrotShadow = true;
  s.CarrotShadowX = 1.5F;
  s.CarrotShadowOpacity = 0.4F;
  s.CarrotDelay = 0.22F;
  s.Shadow = {true, 1.4F, -0.4F, 0.1F, 1.0F};
  s.Rupees = {true, {-1.2F, -3.2F, 1.28F}, -2.6F};
  s.Timer = {true, {-0.6F, -1.4F, 1.22F}, -2.6F};
  s.Ammo = {true, {-0.2F, 0.8F, 1.38F}, -3.6F};
  s.Score = {true, {-0.2F, 0.0F, 1.0F}, -1.8F};
  s.Skulltula = {true, {0.2F, 1.0F, 1.12F}, -1.4F};
  s.AmmoBackdrop = {true, 0.0F, 1.0F, 1.25F, 1.25F, 0.51F, 0.45F};
  s.RupeeBackdrop = {false, 0.8F, 1.0F, 1.57F, 1.25F, 0.71F, 0.3F};
  return l;
}

inline ButtonLayout AuthoredButtons() {
  ButtonLayout l;
  l.ItemX = 57.8F;
  l.ItemY = -109.6F;
  l.ItemScale = 0.74F;
  l.ItemLabels = {0.0F, -3.8F, 0.74F};
  l.ItemIcons = {1.4F, -1.8F, 1.34F};
  l.Buttons[B].Placement = {245.4F, 28.5F, 0.64F};
  l.Buttons[X].Placement = {304.0F, 125.1F, 1.0F};
  l.Buttons[Y].Placement = {271.1F, 158.0F, 1.0F};
  l.Buttons[I].Placement = {304.0F, 190.9F, 1.0F};
  l.Buttons[II].Placement = {336.9F, 158.0F, 1.0F};
  return l;
}

inline DpadLayout AuthoredDpad() {
  DpadLayout l;
  l.NaviPulseSpeed = 1.66F;
  l.Group = {-23.8F, -14.1F, 0.6F, 0.6F};
  return l;
}

// SariaUI's TopPose: its native screen-routing offsets, from the 320-wide
// lower-screen HUD to the upper screen, added to the authored pose.
inline Pose TopPose(Pose pose, Element element) {
  if (element == Hearts) { pose.X -= 70.0F; pose.Y += 8.0F; }
  if (element == Magic) { pose.X -= 66.0F; pose.Y += 8.0F; }
  if (element == Rupees) { pose.X += 10.0F; pose.Y += 101.0F; }
  if (element == Keys) { pose.X += 10.0F; pose.Y += 41.0F; }
  if (element == Carrots) pose.X += 40.0F;
  return pose;
}

inline bool Valid(const Pose &p) {
  return std::isfinite(p.X) && std::isfinite(p.Y) && std::isfinite(p.Scale) && std::abs(p.X) <= 400.0F &&
         std::abs(p.Y) <= 240.0F && p.Scale >= 0.1F && p.Scale <= 3.0F;
}
inline bool Valid(const DpadPose &p) {
  return std::isfinite(p.X) && std::isfinite(p.Y) && std::abs(p.X) <= 400.0F && std::abs(p.Y) <= 240.0F &&
         std::isfinite(p.ScaleX) && std::isfinite(p.ScaleY) && p.ScaleX >= 0.1F && p.ScaleX <= 4.0F &&
         p.ScaleY >= 0.1F && p.ScaleY <= 4.0F;
}

inline float Clean(float value, float low, float high) {
  return std::isfinite(value) ? std::clamp(value, low, high) : 0.0F;
}
inline Adjustment Sanitize(Adjustment a) {
  return {Clean(a.X, -400.0F, 400.0F), Clean(a.Y, -240.0F, 240.0F), Clean(a.Scale, -90.0F, 200.0F)};
}
inline float Factor(const Adjustment &a) { return 1.0F + a.Scale / 100.0F; }

// Exact identity for a zero adjustment.
inline Pose Apply(Pose p, const Adjustment &a, float maximumScale = 3.0F) {
  if (a.X != 0.0F) p.X = std::clamp(p.X + a.X, -400.0F, 400.0F);
  if (a.Y != 0.0F) p.Y = std::clamp(p.Y + a.Y, -240.0F, 240.0F);
  if (a.Scale != 0.0F) p.Scale = std::clamp(p.Scale * Factor(a), 0.1F, maximumScale);
  return p;
}

// Player offsets anchored to each group's authored edge, then scaled once.
inline UserLayout EffectiveOffsets(UserLayout r, float overallScale) {
  r.OverallScale = overallScale;
  auto &items = r.Items;
  for (unsigned e : {+Hearts, +Magic, +UserDpad, +ShardAgony, +Rupees, +Keys}) items[e].X += r.Pad.Left;
  for (unsigned e : {+AButton, +UserBButton, +UserItemButtons, +TargetIndicator, +Minimap, +UserOutsideMinimap,
                     +LoadingIcon, +Minigame})
    items[e].X -= r.Pad.Right;
  for (unsigned e : {+Hearts, +Magic, +UserDpad, +ShardAgony, +AButton, +UserBButton, +UserItemButtons,
                     +TargetIndicator, +Carrots})
    items[e].Y += r.Pad.Top;
  for (unsigned e : {+Rupees, +Keys, +Minimap, +UserOutsideMinimap, +LoadingIcon, +Timer, +Minigame})
    items[e].Y -= r.Pad.Bottom;
  items[UserOutsideMinimap] = items[Minimap];
  if (r.OverallScale != 1.0F) {
    r.ButtonScale = 100.0F * ((1.0F + r.ButtonScale / 100.0F) * r.OverallScale - 1.0F);
    for (unsigned i = 0; i < UserXButton; ++i) {
      if (i == AButton || i == UserBButton || i == UserItemButtons) continue;
      items[i].Scale = 100.0F * ((1.0F + items[i].Scale / 100.0F) * r.OverallScale - 1.0F);
    }
  }
  for (unsigned e : {+AButton, +UserBButton, +UserItemButtons}) {
    items[e].X += r.ButtonX;
    items[e].Y += r.ButtonY;
    items[e].Scale = 100.0F * ((1.0F + items[e].Scale / 100.0F) * (1.0F + r.ButtonScale / 100.0F) - 1.0F);
  }
  return r;
}

inline UserLayout PlayerAdjustments(const Layout &authored, UserLayout personal) {
  personal.Pad.Top += authored.Pad.Top;
  personal.Pad.Bottom += authored.Pad.Bottom;
  personal.Pad.Left += authored.Pad.Left;
  personal.Pad.Right += authored.Pad.Right;
  return personal;
}

inline constexpr float BubbleWidth(unsigned button) { return button == B ? 48.0F : 40.0F; }
inline constexpr float kBubbleAspectY = 47.0F / 48.0F;

inline std::array<float, 2> ItemPivot(const ButtonLayout &l) {
  std::array<float, 2> center{};
  for (unsigned i = X; i < ButtonCount; ++i) {
    center[0] += l.Buttons[i].Placement.X / 4.0F;
    center[1] += l.Buttons[i].Placement.Y / 4.0F;
  }
  return center;
}

inline Pose ItemPose(const ButtonLayout &l, unsigned i, const std::array<float, 2> &pivot) {
  auto p = l.Buttons[i].Placement;
  p.X = pivot[0] + (p.X - pivot[0]) * l.ItemScale + l.ItemX;
  p.Y = pivot[1] + (p.Y - pivot[1]) * l.ItemScale + l.ItemY;
  p.Scale *= l.ItemScale;
  const auto personal = Sanitize(l.UserItems[i - X]);
  p.X += personal.X;
  p.Y += personal.Y;
  if (personal.Scale != 0.0F) p.Scale = std::clamp(p.Scale * Factor(personal), 0.1F, 16.0F);
  return p;
}

// The native A rectangle is 38x38 around (368,214); B uses absolute centres.
inline constexpr float kActionAnchorX = 368.0F, kActionAnchorY = 214.0F;
// A's action word (its quad 1, a 64x18 cell of hud_all00 centred on the
// circle) is drawn at this share of its native size about its own centre,
// Single Screen's 0.68 (TransformTopScreenQuestGeometry, from SingleScreen
// 3.0): the 3DS has nothing beside A, but here B, Y and the diamond sit next
// to it and the native word ran past the circle under B (12/02, clips42).
inline constexpr float kActionLabelScale = 0.68F;

struct ButtonPlacement {
  Pose Action;
  ButtonLayout Buttons;
  std::array<float, 2> TopRight() const {
    float right = kActionAnchorX + Action.X + 19.0F * Action.Scale;
    float top = kActionAnchorY + Action.Y - 19.0F * Action.Scale;
    const auto pivot = ItemPivot(Buttons);
    for (unsigned i = B; i < ButtonCount; ++i) {
      const auto p = i == B ? Buttons.Buttons[i].Placement : ItemPose(Buttons, i, pivot);
      const float radius = BubbleWidth(i) * p.Scale * 0.5F;
      right = std::max(right, p.X + radius);
      top = std::min(top, p.Y - radius * kBubbleAspectY);
    }
    return {right, top};
  }
};

inline ButtonPlacement PlaceButtons(Pose a, ButtonLayout buttons, const UserLayout &offsets) {
  auto &b = buttons.Buttons[B].Placement;
  if (offsets.ButtonScale != 0.0F) {
    const auto pivot = ItemPivot(buttons);
    const float ix = pivot[0] + buttons.ItemX, iy = pivot[1] + buttons.ItemY;
    const float ax = kActionAnchorX + a.X, ay = kActionAnchorY + a.Y;
    const float cx = (ax + b.X + 4.0F * ix) / 6.0F, cy = (ay + b.Y + 4.0F * iy) / 6.0F;
    const float extra = offsets.ButtonScale / 100.0F;
    a.X += (ax - cx) * extra;
    a.Y += (ay - cy) * extra;
    b.X += (b.X - cx) * extra;
    b.Y += (b.Y - cy) * extra;
    buttons.ItemX += (ix - cx) * extra;
    buttons.ItemY += (iy - cy) * extra;
  }
  a = Apply(a, offsets.Items[AButton]);
  b = Apply(b, offsets.Items[UserBButton], 4.0F);
  const auto group = Apply(Pose{buttons.ItemX, buttons.ItemY, buttons.ItemScale}, offsets.Items[UserItemButtons], 4.0F);
  buttons.ItemX = group.X;
  buttons.ItemY = group.Y;
  buttons.ItemScale = group.Scale;
  for (unsigned i = 0; i < 4; ++i) buttons.UserItems[i] = offsets.Items[UserXButton + i];
  return {a, buttons};
}

// Keeps the cluster's outside edges fixed while it is resized.
inline ButtonPlacement EffectiveButtons(const Pose &a, const ButtonLayout &buttons, const UserLayout &personal,
                                        const UserLayout &offsets) {
  auto placed = PlaceButtons(a, buttons, offsets);
  if (offsets.OverallScale != 1.0F) {
    const auto reference = PlaceButtons(a, buttons, EffectiveOffsets(personal, 1.0F)).TopRight();
    const auto actual = placed.TopRight();
    const float dx = reference[0] - actual[0], dy = reference[1] - actual[1];
    placed.Action.X += dx;
    placed.Action.Y += dy;
    auto &b = placed.Buttons.Buttons[B].Placement;
    b.X += dx;
    b.Y += dy;
    placed.Buttons.ItemX += dx;
    placed.Buttons.ItemY += dy;
  }
  return placed;
}

// The counter pivots after routing are (12,212) and (12,192).
inline void PlaceCounters(Layout &hud, const UserLayout &personal, float overall) {
  const auto &group = personal.Items[UserCounterGroup];
  auto &wallet = hud[Rupees];
  wallet = Apply(wallet, personal.Items[Rupees]);
  const float originalScale = wallet.Scale;
  wallet.Scale = std::clamp(originalScale * overall * Factor(group), 0.1F, 3.0F);
  wallet.X = std::clamp(wallet.X + group.X + static_cast<float>(personal.Pad.Left), -400.0F, 400.0F);
  wallet.Y = std::clamp(wallet.Y + 18.0F * (originalScale - wallet.Scale) + group.Y -
                            static_cast<float>(personal.Pad.Bottom),
                        -240.0F, 240.0F);
  const float distance =
      std::clamp(hud.CounterDistance + personal.CounterDistanceOffset, 0.0F, kMaxCounterDistance);
  hud[Keys] = {wallet.X, std::clamp(wallet.Y + 20.0F - distance * wallet.Scale, -240.0F, 240.0F), wallet.Scale};
}

// The clock (159,216) grows upward about its bottom edge; native digits.
inline void PlaceTimerAndCarrots(Layout &hud, float authoredScale, float overall) {
  const float delta = authoredScale - hud[Timer].Scale;
  if (delta == 0.0F && overall <= 1.0F) return;
  constexpr float left = 23.0F, right = left + 51.0F;
  constexpr float center = (std::min(0.0F, left) + std::max(20.0F, right)) * 0.5F;
  constexpr float bottom = 20.0F;
  hud[Timer].X += center * delta;
  hud[Timer].Y += bottom * delta;
  if (overall <= 1.0F) return;
  const auto &timer = hud[Timer];
  auto &carrots = hud[Carrots];
  const float halfWidth = (72.0F + 2.5F * hud.CarrotSpacing) * carrots.Scale;
  const float rowX = 200.0F + carrots.X;
  const float clockX = 159.0F + timer.X;
  if (rowX + halfWidth <= clockX + std::min(0.0F, left) * timer.Scale ||
      rowX - halfWidth >= clockX + std::max(20.0F, right) * timer.Scale)
    return;
  const float clockY = 216.0F + timer.Y;
  if (20.0F + carrots.Y >= clockY + bottom * timer.Scale) return;
  const float timerTop = clockY + std::min(0.0F, -1.0F) * timer.Scale;
  const float shadow = std::max(0.0F, hud.CarrotShadowY);
  carrots.Y = std::min(carrots.Y, timerTop - 2.0F - shadow - 12.0F * carrots.Scale - 20.0F);
}

// Scales a routed top-left pivot about the authored heart origin (12,10).
inline void ScaleAboutHearts(float &x, float &y, float pivotX, float pivotY, const Pose &hearts, float scale) {
  x += (pivotX + x - (12.0F + hearts.X)) * (scale - 1.0F);
  y += (pivotY + y - (10.0F + hearts.Y)) * (scale - 1.0F);
}

struct Resolved {
  Layout Hud;           // HUD::GetEffectiveLayout
  ButtonLayout Buttons; // HUDButtons::GetEffectiveLayout
  DpadLayout Dpad;      // DPad::GetEffectiveLayout
};

inline Resolved Resolve(const Layout &authored, const ButtonLayout &buttons, const DpadLayout &dpad,
                        const UserLayout &player) {
  Resolved out;
  auto &result = out.Hud;
  result = authored;
  const auto personal = PlayerAdjustments(authored, player);
  result.OverallOpacity = personal.OverallOpacity;
  result.MinimapOpacity = personal.MinimapOpacity;
  const float overall = authored.OverallScale * personal.OverallScale;
  const auto offsets = EffectiveOffsets(personal, overall);
  if (offsets.OverallScale != 1.0F)
    ScaleAboutHearts(result[Magic].X, result[Magic].Y, 12.0F, 36.0F, result[Hearts], offsets.OverallScale);
  PlaceCounters(result, personal, offsets.OverallScale);
  const float authoredTimerScale = result[Timer].Scale;
  const float authoredMagicScale = result[Magic].Scale;
  const float authoredHeartScale = result[Hearts].Scale;
  if (offsets.ButtonScale != 0.0F || offsets.OverallScale != 1.0F)
    result[AButton] = EffectiveButtons(result[AButton], buttons, personal, offsets).Action;
  else
    result[AButton] = Apply(result[AButton], offsets.Items[AButton]);
  for (unsigned i = 0; i < ElementCount; ++i)
    if (i != AButton && i != Keys && i != Rupees) result[i] = Apply(result[i], offsets.Items[i]);
  PlaceTimerAndCarrots(result, authoredTimerScale, offsets.OverallScale);
  // magic_meter.h keeps the authored frame padding at any scale; heart
  // contours scale with the hearts.
  auto &style = result.Style;
  if (result[Magic].Scale > 0.0F) style.MagicPaddingRatio = authoredMagicScale / result[Magic].Scale;
  if (result[Hearts].Scale != authoredHeartScale && authoredHeartScale > 0.0F) {
    const float ratio = result[Hearts].Scale / authoredHeartScale;
    for (auto *layer : {&style.HeartOutline, &style.HeartDefense, &style.HeartShadow}) {
      layer->Width *= ratio;
      layer->Height *= ratio;
      layer->X *= ratio;
      layer->Y *= ratio;
    }
  }
  if (offsets.HeartSpacing != 0.0F)
    result.HeartSpacing = std::clamp(result.HeartSpacing + offsets.HeartSpacing, -8.0F, 20.0F);
  result.OutsideMinimap = Apply(result.OutsideMinimap, offsets.Items[UserOutsideMinimap]);

  out.Buttons = EffectiveButtons(authored[AButton], buttons, personal, offsets).Buttons;

  out.Dpad = dpad;
  auto &g = out.Dpad.Group;
  const auto a = offsets.Items[UserDpad];
  ScaleAboutHearts(g.X, g.Y, kDpadCenterX, kDpadCenterY, authored[Hearts], overall);
  g.X = std::clamp(g.X + a.X, -400.0F, 400.0F);
  g.Y = std::clamp(g.Y + a.Y, -240.0F, 240.0F);
  if (a.Scale != 0.0F) {
    g.ScaleX = std::clamp(g.ScaleX * Factor(a), 0.1F, 4.0F);
    g.ScaleY = std::clamp(g.ScaleY * Factor(a), 0.1F, 4.0F);
  }
  return out;
}

inline Resolved Resolve(const UserLayout &player = {}) {
  return Resolve(AuthoredLayout(), AuthoredButtons(), AuthoredDpad(), player);
}

// config/saria_hud.ini: SariaUI's UserHUD/ keys (its qt-config.ini), either
// flat ("UserHUD/hearts/x=4") or in an INI section ("[UserHUD]" then
// "hearts\x=4"). Unknown keys and bad numbers are ignored; values are clamped
// as SariaUI's UserHUD::SetLayout does.
inline UserLayout ParseUserLayout(std::string_view text) {
  UserLayout value;
  std::string section;
  const auto number = [](std::string_view s, float *out) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    float parsed = 0.0F;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), parsed);
    if (error != std::errc{} || end != s.data() + s.size() || !std::isfinite(parsed)) return false;
    *out = parsed;
    return true;
  };
  while (!text.empty()) {
    const auto newline = text.find('\n');
    std::string_view line = text.substr(0, newline);
    text.remove_prefix(newline == std::string_view::npos ? text.size() : newline + 1);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
    while (!line.empty() && line.front() == ' ') line.remove_prefix(1);
    if (line.empty() || line.front() == ';' || line.front() == '#') continue;
    if (line.front() == '[' && line.back() == ']') {
      section = std::string(line.substr(1, line.size() - 2));
      continue;
    }
    const auto equals = line.find('=');
    if (equals == std::string_view::npos) continue;
    std::string key(line.substr(0, equals));
    while (!key.empty() && key.back() == ' ') key.pop_back();
    std::replace(key.begin(), key.end(), '\\', '/');
    if (!section.empty() && section != "General") key = section + "/" + key;
    constexpr std::string_view prefix = "UserHUD/";
    if (key.compare(0, prefix.size(), prefix) != 0) continue;
    key.erase(0, prefix.size());
    float v = 0.0F;
    if (!number(line.substr(equals + 1), &v)) continue;
    const auto field = [&](const char *name) -> std::string_view {
      const std::string_view k = key;
      const std::size_t n = std::char_traits<char>::length(name);
      if (k.size() <= n + 1 || k.compare(0, n, name) != 0 || k[n] != '/') return {};
      return k.substr(n + 1);
    };
    bool handled = false;
    for (unsigned i = 0; i < UserElementCount && !handled; ++i) {
      const auto f = field(kUserElementNames[i]);
      auto &a = value.Items[i];
      if (f == "x") a.X = Clean(v, -400.0F, 400.0F), handled = true;
      else if (f == "y") a.Y = Clean(v, -240.0F, 240.0F), handled = true;
      else if (f == "scale") a.Scale = Clean(v, -90.0F, 200.0F), handled = true;
    }
    if (handled) continue;
    if (const auto f = field("padding"); !f.empty()) {
      const int vertical = static_cast<int>(std::clamp(v, -40.0F, 40.0F));
      const int side = static_cast<int>(std::clamp(v, -100.0F, 100.0F));
      if (f == "top") value.Pad.Top = vertical;
      else if (f == "bottom") value.Pad.Bottom = vertical;
      else if (f == "left") value.Pad.Left = side;
      else if (f == "right") value.Pad.Right = side;
    } else if (key == "overall_scale") value.OverallScale = std::clamp(v, 0.5F, 2.0F);
    else if (key == "overall_opacity") value.OverallOpacity = std::clamp(v, 0.0F, 1.0F);
    else if (key == "minimap/opacity") value.MinimapOpacity = std::clamp(v, 0.0F, 1.0F);
    else if (key == "buttons/group_scale") value.ButtonScale = Clean(v, -90.0F, 200.0F);
    else if (key == "buttons/group_x") value.ButtonX = Clean(v, -400.0F, 400.0F);
    else if (key == "buttons/group_y") value.ButtonY = Clean(v, -240.0F, 240.0F);
    else if (key == "counter_group/distance_offset")
      value.CounterDistanceOffset = Clean(v, -kMaxCounterDistance, kMaxCounterDistance);
    else if (key == "hearts/spacing") value.HeartSpacing = Clean(v, -28.0F, 28.0F);
  }
  // One adjustment moves the map in both kinds of scene.
  value.Items[UserOutsideMinimap] = value.Items[Minimap];
  return value;
}

inline constexpr const char *kUserLayoutConfigName = "saria_hud.ini";

inline UserLayout ReadUserLayout(const std::filesystem::path &config) {
  std::ifstream file(config / kUserLayoutConfigName, std::ios::binary);
  if (!file) return {};
  const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  return ParseUserLayout(text);
}

} // namespace Oot3dNativeGame::SariaHud
