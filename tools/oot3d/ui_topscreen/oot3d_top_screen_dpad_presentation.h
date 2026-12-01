#pragma once

#include "oot3d_top_screen_mod_profile.h"

namespace Oot3dNativeGame {

struct TopScreenDpadPresentationState {
  bool Child = false;
  std::uint16_t OwnedEquipment = 0;
  std::uint16_t EquippedEquipment = 0;
  std::uint8_t ItemZr = 0xFF;
  std::uint8_t ItemZl = 0xFF;
  std::uint8_t Ocarina = 0xFF;
  bool Boomerang = false;
  bool Slingshot = false;
  // SaveContext items[0..23] and ammo[0..15], for the D-pad item buttons.
  std::array<std::uint8_t, 24> Inventory{};
  std::array<std::uint8_t, 16> Ammo{};
  // SaveContext upgrades (+0xB8): each ammo item's capacity, for its count's
  // colour (TopScreenAmmoCountColor).
  std::uint32_t Upgrades = 0;
  // Per direction, from ReadTopScreenDpadItemUsability: false greys a D-pad
  // item button the rules refuse now.
  std::array<bool, 4> ItemUsable{true, true, true, true};
  TopScreenNativeItemOpacity ItemOpacity;
  // 3.0 0x005CCF6C, as for the cross: the icons without a lane alpha of
  // their own (not ZR, ZL or the Ocarina) take it (loop at 0x005DD78C).
  float GroupAlpha = 1.0F;
};

bool ReadTopScreenDpadPresentationState(NativeA32Memory &memory,
                                        TopScreenDpadPresentationState *state);

// How much of the D-pad a HUD draws: all of it; none for a controller
// without a D-pad (a sideways Joy-Con: Navi's call still shows where View
// sits, as with the D-pad icons off); or only its left and right (the shift
// layer's SL and SR, AppendTopScreenShiftDpadSides).
enum class TopScreenDpadDraw : std::uint8_t { Whole, NaviOnly, Sides };

// Emits mapped action icons and their native cycle marks. The cross, face buttons and global
// HUD scale remain owned by the existing HUD compositor.
std::size_t AppendTopScreenDpadPresentation(
    const TopScreenUiConfig &config,
    const TopScreenDpadPresentationState &state,
    const TopScreenAuxiliaryTouchInputs &viewState, float alpha,
    const oot3d::ui::UiTextureIdentity &itemIcons,
    // custom_ui01 (kTopScreen30UiAtlasSemantic): the View eye, Navi and camera.
    const oot3d::ui::UiTextureIdentity &uiAtlas,
    std::vector<oot3d::ui::UiPrimitive> &output,
    TopScreenDpadDraw draw = TopScreenDpadDraw::Whole);

// The ammo of each D-pad item button holding sticks, nuts, bombs, the bow,
// the slingshot, bombchus or beans, at the bottom right of its icon.
std::size_t AppendTopScreenDpadItemAmmo(
    const TopScreenUiConfig &config,
    const TopScreenDpadPresentationState &state,
    const TopScreenAuxiliaryTouchInputs &viewState, float alpha,
    const oot3d::ui::UiTextureIdentity &numberGlyphs,
    std::vector<oot3d::ui::UiPrimitive> &output,
    TopScreenDpadDraw draw = TopScreenDpadDraw::Whole);

// The game's count colour (OoT's Interface_DrawAmmoCount, as the circles'
// counts): grey when empty, green at the item's capacity (its upgrade level
// in `upgrades`; bombchus 50, beans 15), else white. Ammo slot `slot`.
oot3d::ui::UiColor TopScreenAmmoCountColor(std::size_t slot, std::uint8_t ammo, std::uint32_t upgrades) noexcept;

// A sideways Joy-Con's shift layer (TopScreenShiftFlip): SL and SR are the
// D-pad's left and right, so its icons (and their ammo) as the D-pad draws
// them, the player's assignment for Link's age, show beside the face buttons
// in the 400-unit canvas before the HUD scale: SL above-left (between Y and
// X), SR above-right (between X and item I), where the shoulders sit on the
// Joy-Con held sideways; turning in after the middle as the face buttons'
// contents. Lit as the face buttons' items (`alpha` theirs): only an item
// the rules refuse now is dimmed, not by the D-pad cross's group alpha.
// `size`: DpadIcon, kTopScreenShiftDpadSideIcon icons and the D-pad's small
// ammo (Single Screen, clear of its circles); FaceItem, as an item in X's or
// Y's circle: its native icon (TopScreenNativeItemSlotFrame) and its circle's
// ammo digits (TopScreenNativeAmmoDigitRect, AmmoCounter for SariaUI's HD
// numbers), for SariaUI, whose R/L bubbles' places they take.
inline constexpr std::array<TopScreenVec2, 2> kTopScreenShiftDpadSides{{{330.0F, 16.0F}, {386.0F, 16.0F}}};
inline constexpr float kTopScreenShiftDpadSideIcon = 18.0F;
enum class TopScreenShiftSideSize : std::uint8_t { DpadIcon, FaceItem };
std::size_t AppendTopScreenShiftDpadSides(
    const TopScreenShiftFlip &shift, const TopScreenUiConfig &config,
    const TopScreenDpadPresentationState &state,
    const TopScreenAuxiliaryTouchInputs &viewState, float alpha,
    const oot3d::ui::UiTextureIdentity &itemIcons,
    const oot3d::ui::UiTextureIdentity &uiAtlas,
    const oot3d::ui::UiTextureIdentity &numberGlyphs,
    std::vector<oot3d::ui::UiPrimitive> &output,
    TopScreenShiftSideSize size = TopScreenShiftSideSize::DpadIcon);

} // namespace Oot3dNativeGame
