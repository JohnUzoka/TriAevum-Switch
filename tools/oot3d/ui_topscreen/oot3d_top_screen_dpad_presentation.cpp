#include "oot3d_top_screen_dpad_presentation.h"
#include "oot3d_top_screen_controls.h"
#include "oot3d_top_screen_dpad_items.h"
#include "oot3d_top_screen_items_hint.h"

#include "oot3d_native_a32_memory.h"
#include "oot3d_ui/ui_contract_types.h"
#include "oot3d_ui/ui_pause_atlas_regions.h"

#include <algorithm>
#include <bit>
#include <optional>

namespace Oot3dNativeGame {
namespace {
using oot3d::ui::ItemId;
// TopScreen 2.1.1 FUN_005D4A8C, tables 005E1840 / 005E1830.
constexpr std::array<float, 4> kCenterX{30, 29, 9, 51};
constexpr std::array<float, 4> kCenterY{45, 90, 67, 67};
constexpr float kIconSize = 14.0F; // literal 005D7D14
constexpr std::uint32_t kSave = 0x00587958U;
// As the cross with a nested owner (3.0 0x005CCF6C).
constexpr float kRefusedItemAlpha = 0.3F;
// Two half-size ammo digits, right-aligned on the icon's lower half.
constexpr float kAmmoScale = 0.5F;
constexpr float kAmmoOffsetX = kIconSize / 2 - 21.0F * kAmmoScale;
constexpr float kAmmoOffsetY = 1.0F;

// Left and right are directions 2 and 3.
bool Drawn(TopScreenDpadDraw draw, std::size_t direction) {
  return draw == TopScreenDpadDraw::Whole || (draw == TopScreenDpadDraw::Sides && direction >= 2U);
}

std::optional<ItemId> ResolveItem(TopScreenDpadAction action,
                                  const TopScreenDpadPresentationState &s) {
  const auto equipped = [&](unsigned shift) {
    return (s.EquippedEquipment >> shift) & 15U;
  };
  const auto group = [&](unsigned shift, unsigned mask,
                         unsigned base) -> std::optional<ItemId> {
    const auto value = equipped(shift);
    if (s.Child || value < 1 || value > 3 ||
        std::popcount((s.OwnedEquipment >> shift) & mask) < 2)
      return {};
    return static_cast<ItemId>(base + value - 1);
  };
  switch (action) {
  case TopScreenDpadAction::ItemZr:
    return static_cast<ItemId>(s.ItemZr);
  case TopScreenDpadAction::ItemZl:
    return static_cast<ItemId>(s.ItemZl);
  case TopScreenDpadAction::Ocarina:
    return static_cast<ItemId>(s.Ocarina);
  case TopScreenDpadAction::Boomerang:
    if (s.Child && s.Boomerang)
      return ItemId::ITEM_BOOMERANG;
    break;
  case TopScreenDpadAction::Slingshot:
    if (s.Child && s.Slingshot)
      return ItemId::ITEM_SLINGSHOT;
    break;
  case TopScreenDpadAction::IronBoots:
    if (!s.Child &&
        ((s.OwnedEquipment & 0x2000) || equipped(12) == 2 || s.ItemZr == 0x45))
      return ItemId::ITEM_BOOTS_IRON;
    break;
  case TopScreenDpadAction::HoverBoots:
    if (!s.Child &&
        ((s.OwnedEquipment & 0x4000) || equipped(12) == 3 || s.ItemZl == 0x46))
      return ItemId::ITEM_BOOTS_HOVER;
    break;
  case TopScreenDpadAction::SwordToggle:
    if (!s.Child && (s.OwnedEquipment & 6) == 6 && equipped(0) >= 1 &&
        equipped(0) <= 3)
      return static_cast<ItemId>(0x3A + equipped(0));
    break;
  case TopScreenDpadAction::AllBootsToggle:
    if (!s.Child &&
        ((s.OwnedEquipment & 0x6000) || equipped(12) == 2 ||
         equipped(12) == 3 || s.ItemZr == 0x45 || s.ItemZl == 0x46) &&
        equipped(12) >= 1 && equipped(12) <= 3)
      return static_cast<ItemId>(0x43 + equipped(12));
    break;
  case TopScreenDpadAction::TunicToggle:
    return group(8, 7, 0x41);
  case TopScreenDpadAction::ShieldToggle:
    return group(4, 6, 0x3E);
  default:
    break;
  }
  return {};
}
} // namespace

bool ReadTopScreenDpadPresentationState(NativeA32Memory &memory,
                                        TopScreenDpadPresentationState *state) {
  if (!state)
    return false;
  TopScreenDpadPresentationState result;
  std::uint32_t age = 0;
  if (!memory.Read32(kSave + 4, &age) ||
      !memory.Read16(kSave + 0xB6, &result.OwnedEquipment) ||
      !memory.Read16(kSave + 0x8A, &result.EquippedEquipment) ||
      !memory.Read8(kSave + 0x83, &result.ItemZr) ||
      !memory.Read8(kSave + 0x84, &result.ItemZl))
    return false;
  result.Child = age != 0;
  for (std::size_t slot = 0; slot < result.Inventory.size(); ++slot)
    if (!memory.Read8(kSave + 0x8C + slot, &result.Inventory[slot]))
      return false;
  for (std::size_t slot = 0; slot < result.Ammo.size(); ++slot)
    if (!memory.Read8(kSave + 0xA6 + slot, &result.Ammo[slot]))
      return false;
  if (!memory.Read32(kSave + 0xB8, &result.Upgrades))
    return false;
  const auto owns = [&](std::uint8_t item, bool *owned) {
    std::uint8_t slot = 0, stored = 0xFF;
    if (!memory.Read8(0x0053CC44U + item, &slot))
      return false;
    if (slot <= 0x17 && !memory.Read8(kSave + 0x8C + slot, &stored))
      return false;
    *owned = slot <= 0x17 && stored == item;
    return true;
  };
  bool fairy = false, time = false;
  if (!owns(7, &fairy) || !owns(8, &time) || !owns(0x0E, &result.Boomerang) ||
      !owns(6, &result.Slingshot))
    return false;
  if (fairy)
    result.Ocarina = 7;
  else if (time)
    result.Ocarina = 8;
  *state = result;
  return true;
}

std::size_t AppendTopScreenDpadPresentation(
    const TopScreenUiConfig &config,
    const TopScreenDpadPresentationState &state,
    const TopScreenAuxiliaryTouchInputs &viewState, float alpha,
    const oot3d::ui::UiTextureIdentity &itemIcons,
    const oot3d::ui::UiTextureIdentity &uiAtlas,
    std::vector<oot3d::ui::UiPrimitive> &output, TopScreenDpadDraw draw) {
  if (!config.RenderHud || !(alpha > 0) ||
      (viewState.PauseState >= 12U && viewState.PauseState <= 19U) ||
      viewState.PauseState == 23U)
    return 0;
  const auto start = output.size();
  const auto &actions = state.Child ? config.ChildDpad : config.AdultDpad;
  const bool navi = viewState.HasPlayState && viewState.StateType == 3U &&
                    viewState.StateSubtype == 2U && viewState.PlayerHudMode != 0;
  const auto view =
      BuildTopScreenAuxiliaryTouchGeometry(viewState, alpha).Quads[4];
  constexpr std::array<float, 4> kViewLaneOffsetX{1.0F, 2.0F, 0.0F, 0.0F};
  const auto firstView = std::find(actions.begin(), actions.end(), TopScreenDpadAction::View);
  std::uint32_t viewCount = 0U;
  const auto appendView = [&](std::size_t direction, bool laneCorrection) {
    if (!view.Visible || uiAtlas.semantic_name.empty()) return;
    oot3d::ui::UiPrimitive p;
    p.subsystem = oot3d::ui::UiSubsystem::GameplayHud;
    p.role = oot3d::ui::UiPrimitiveRole::ActionButton;
    p.owner_address = 0x005D4A8CU;
    p.source_quad = 38U + viewCount++;
    p.layer = 13U;
    p.texture = uiAtlas;
    p.color = view.Color;
    p.destination = {
        view.Position.X + kCenterX[direction] - kCenterX[0] +
            (laneCorrection ? kViewLaneOffsetX[direction] : 0.0F),
        view.Position.Y + kCenterY[direction] - kCenterY[0],
        view.Size.X, view.Size.Y};
    p.uv = {view.AtlasOrigin.X / 512.0F, view.AtlasOrigin.Y / 256.0F,
            view.AtlasSize.X / 512.0F, view.AtlasSize.Y / 256.0F};
    output.push_back(std::move(p));
  };
  const bool icons = config.RenderDpadIcons && draw != TopScreenDpadDraw::NaviOnly;
  if (icons && firstView != actions.end()) {
    for (std::size_t direction = 0; direction < actions.size(); ++direction)
      if (actions[direction] == TopScreenDpadAction::View && Drawn(draw, direction))
        appendView(direction, true);
  } else if (navi && draw != TopScreenDpadDraw::Sides) {
    // 005D77E0 / 005D9054: unmapped Navi is centered at (30,45).
    // With display disabled, use the FIRST mapped center, without +1/+2.
    const auto direction = firstView == actions.end()
                               ? 0U : static_cast<std::size_t>(firstView - actions.begin());
    appendView(direction, false);
  }
  // Unused 38..41 slots are parked at (500,300) with alpha 0 in the payload;
  // host presentation is rebuilt each frame, so simply omit those slots.
  if (!icons) return output.size() - start;
  const auto itemSlots = TopScreenDpadItemSlots(config, state.Child);
  for (std::size_t direction = 0; direction < actions.size(); ++direction) {
    if (actions[direction] == TopScreenDpadAction::View || !Drawn(draw, direction)) continue;
    oot3d::ui::UiPrimitive p;
    p.subsystem = oot3d::ui::UiSubsystem::GameplayHud;
    p.role = oot3d::ui::UiPrimitiveRole::ActionButton;
    p.owner_address = 0x005D4A8CU;
    p.source_quad = static_cast<std::uint32_t>(direction);
    p.layer = 13;
    p.color = {1, 1, 1, std::clamp(alpha, 0.0F, 1.0F)};
    // 005D7D68 / 005D7C9C / 005D7C6C multiply native lane alpha once.
    if (actions[direction] == TopScreenDpadAction::ItemZr)
      p.color.alpha *= state.ItemOpacity.ItemZr;
    else if (actions[direction] == TopScreenDpadAction::ItemZl)
      p.color.alpha *= state.ItemOpacity.ItemZl;
    else if (actions[direction] == TopScreenDpadAction::Ocarina)
      p.color.alpha *= state.ItemOpacity.Ocarina;
    else
      p.color.alpha *= state.GroupAlpha;
    if (itemSlots[direction] != kTopScreenDpadItemSlotNone &&
        !state.ItemUsable[direction])
      p.color.alpha *= kRefusedItemAlpha;
    p.destination = {kCenterX[direction] - kIconSize / 2,
                     kCenterY[direction] - kIconSize / 2, kIconSize, kIconSize};
    if (actions[direction] == TopScreenDpadAction::MinimapToggle) {
      // FUN_005D8AB8: map glyph is not an inventory ItemId.
      p.texture = itemIcons;
      p.uv = {420.0F / 512, 380.0F / 512, 42.0F / 512, 42.0F / 512};
    } else {
      const auto &slots =
          state.Child ? config.ChildDpadItemSlots : config.AdultDpadItemSlots;
      const auto slotItem =
          TopScreenDpadSlotItem(state.Inventory, slots[direction]);
      const auto item =
          actions[direction] != TopScreenDpadAction::Item
              ? ResolveItem(actions[direction], state)
          : slotItem != kTopScreenNoItem
              ? std::optional<ItemId>(static_cast<ItemId>(slotItem))
              : std::nullopt;
      const auto *region =
          item ? oot3d::ui::Oot3dItemIconAtlasRegion(*item) : nullptr;
      if (!region || !region->IsDrawable())
        continue;
      p.texture = itemIcons;
      p.uv = {region->rect.x / 512.0F, region->rect.y / 512.0F,
              region->rect.width / 512.0F, region->rect.height / 512.0F};
    }
    if (!p.texture.semantic_name.empty())
      output.push_back(std::move(p));
  }
  // 005D818C..005D81FC: the original adds cycle marks only for boots/sword.
  // Rect 005E1894 belongs to custom_menu, not either native item atlas: the
  // custom_ui01 cycle mark (320,3,40,40), which the 2.1.1 menu atlas copied
  // to (458,2). Drawn from custom_ui01, TopScreen's HD UI atlas replaces it.
  for (std::size_t direction = 0; direction < actions.size(); ++direction) {
    const auto action = actions[direction];
    if ((action != TopScreenDpadAction::SwordToggle &&
         action != TopScreenDpadAction::AllBootsToggle) ||
        !Drawn(draw, direction) ||
        !ResolveItem(action, state) || uiAtlas.semantic_name.empty())
      continue;
    oot3d::ui::UiPrimitive p;
    p.subsystem = oot3d::ui::UiSubsystem::GameplayHud;
    p.role = oot3d::ui::UiPrimitiveRole::ActionButton;
    p.owner_address = 0x005D4A8CU;
    p.source_quad = static_cast<std::uint32_t>(4 + direction);
    p.layer = 14;
    p.texture = uiAtlas;
    p.color = {1, 1, 1, std::clamp(alpha, 0.0F, 1.0F) * state.GroupAlpha};
    const float shift = action == TopScreenDpadAction::SwordToggle && direction < 2 ? 2.0F : 0.0F;
    p.destination = {kCenterX[direction] - 7.0F + shift,
                     kCenterY[direction] - 8.0F, 14.0F, 14.0F};
    p.uv = {320.0F / 512, 3.0F / 256, 40.0F / 512, 40.0F / 256};
    output.push_back(std::move(p));
  }
  return output.size() - start;
}

oot3d::ui::UiColor TopScreenAmmoCountColor(std::size_t slot, std::uint8_t ammo, std::uint32_t upgrades) noexcept {
  if (ammo == 0U) return {100.0F / 255.0F, 100.0F / 255.0F, 100.0F / 255.0F, 1.0F};
  // gUpgradeCapacities by level, each with its field (shift) in upgrades.
  const auto capacity = [upgrades](unsigned shift, std::array<std::uint8_t, 4> levels) {
    return levels[(upgrades >> shift) & 3U];
  };
  std::uint8_t full = 0U;
  switch (slot) {
  case 0: full = capacity(17U, {0, 10, 20, 30}); break;  // Deku Sticks
  case 1: full = capacity(20U, {0, 20, 30, 40}); break;  // Deku Nuts
  case 2: full = capacity(3U, {0, 20, 30, 40}); break;   // bombs (bomb bag)
  case 3: full = capacity(0U, {0, 30, 40, 50}); break;   // bow (quiver)
  case 6: full = capacity(14U, {0, 30, 40, 50}); break;  // slingshot (bullet bag)
  case 8: full = 50U; break;                              // bombchus
  case 14: full = 15U; break;                             // magic beans
  default: break;
  }
  if (full != 0U && ammo == full) return {120.0F / 255.0F, 1.0F, 0.0F, 1.0F};
  return {};
}

std::size_t AppendTopScreenDpadItemAmmo(
    const TopScreenUiConfig &config,
    const TopScreenDpadPresentationState &state,
    const TopScreenAuxiliaryTouchInputs &viewState, float alpha,
    const oot3d::ui::UiTextureIdentity &numberGlyphs,
    std::vector<oot3d::ui::UiPrimitive> &output, TopScreenDpadDraw draw) {
  if (!config.RenderHud || !config.RenderDpadIcons || draw == TopScreenDpadDraw::NaviOnly ||
      !(alpha > 0) ||
      numberGlyphs.semantic_name.empty() ||
      (viewState.PauseState >= 12U && viewState.PauseState <= 19U) ||
      viewState.PauseState == 23U)
    return 0;
  // Slots 0, 1, 2, 3, 6, 8 and 14: the items with a native ammo counter.
  constexpr std::uint32_t kAmmoSlots = 0x414FU;
  const auto start = output.size();
  const auto slots = TopScreenDpadItemSlots(config, state.Child);
  for (std::size_t direction = 0; direction < slots.size(); ++direction) {
    const auto slot = slots[direction];
    if (!Drawn(draw, direction) || slot > 14U || (kAmmoSlots & (1U << slot)) == 0U ||
        TopScreenDpadSlotItem(state.Inventory, slot) == kTopScreenNoItem)
      continue;
    const auto first = output.size();
    const auto ammo = state.Ammo[slot];
    (void)AppendTopScreenAmmoDigits(
        0x005D4A8CU, kSave + 0xA6U + slot, ammo,
        kCenterX[direction] + kAmmoOffsetX, kCenterY[direction] + kAmmoOffsetY,
        kAmmoScale, numberGlyphs, output);
    // The circles' colour rule: grey empty, green full, else white.
    auto color = TopScreenAmmoCountColor(slot, ammo, state.Upgrades);
    color.alpha = std::clamp(alpha, 0.0F, 1.0F) * state.GroupAlpha *
                  (state.ItemUsable[direction] ? 1.0F : kRefusedItemAlpha);
    for (auto index = first; index < output.size(); ++index)
      output[index].color = color;
  }
  return output.size() - start;
}

std::size_t AppendTopScreenShiftDpadSides(
    const TopScreenShiftFlip &shift, const TopScreenUiConfig &config,
    const TopScreenDpadPresentationState &state,
    const TopScreenAuxiliaryTouchInputs &viewState, float alpha,
    const oot3d::ui::UiTextureIdentity &itemIcons,
    const oot3d::ui::UiTextureIdentity &uiAtlas,
    const oot3d::ui::UiTextureIdentity &numberGlyphs,
    std::vector<oot3d::ui::UiPrimitive> &output, TopScreenShiftSideSize size) {
  if (!shift.Swapped()) return 0U;
  const auto start = output.size();
  // Lit as the face buttons' items: the cross's group alpha stays on the D-pad.
  auto lit = state;
  lit.GroupAlpha = 1.0F;
  (void)AppendTopScreenDpadPresentation(config, lit, viewState, alpha, itemIcons, uiAtlas, output,
                                        TopScreenDpadDraw::Sides);
  (void)AppendTopScreenDpadItemAmmo(config, lit, viewState, alpha, numberGlyphs, output,
                                    TopScreenDpadDraw::Sides);
  // Each from its D-pad direction (the one nearer its centre) to its side,
  // the icon grown to the side's size about it.
  const bool faceItem = size == TopScreenShiftSideSize::FaceItem;
  const float grow = (faceItem ? TopScreenNativeItemSlotFrame(1U).Size : kTopScreenShiftDpadSideIcon) / kIconSize;
  constexpr float kMiddleX = (kCenterX[2] + kCenterX[3]) * 0.5F;
  for (auto index = start; index < output.size(); ++index) {
    auto &p = output[index];
    auto &d = p.destination;
    const std::size_t side = d.x + d.width * 0.5F < kMiddleX ? 0U : 1U;
    const auto &to = kTopScreenShiftDpadSides[side];
    if (faceItem && p.role == oot3d::ui::UiPrimitiveRole::CounterDigit) {
      // A circle's count (its digits' index: 0 the ones, 1 the tens).
      d = TopScreenNativeAmmoDigitRect(to, p.source_quad);
      p.role = oot3d::ui::UiPrimitiveRole::AmmoCounter;
    } else {
      d = {to.X + (d.x - kCenterX[2 + side]) * grow, to.Y + (d.y - kCenterY[2 + side]) * grow, d.width * grow,
           d.height * grow};
    }
    SqueezeTopScreenPrimitives(std::span(&output[index], 1U), to.X, shift.Width());
  }
  return output.size() - start;
}
} // namespace Oot3dNativeGame
