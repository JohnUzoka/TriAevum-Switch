#include "oot3d_top_screen_dpad_presentation.h"
#include "oot3d_ui/ui_pause_atlas_regions.h"

#include <cstdlib>
#include <cmath>
#include <iostream>

void RunTopScreenDpadPresentationTests() {
  using namespace Oot3dNativeGame;
  const auto require = [](bool value, const char *message) {
    if (!value) {
      std::cerr << message << '\n';
      std::exit(1);
    }
  };
  TopScreenUiConfig config;
  TopScreenDpadPresentationState state;
  state.OwnedEquipment = 0x7777;
  state.EquippedEquipment = 0x1122;
  state.Ocarina = 8;
  state.ItemZr = 0x0E;
  state.ItemZl = 6;
  state.Boomerang = state.Slingshot = true;
  oot3d::ui::UiTextureIdentity items, page;
  items.semantic_name = "native-items";
  page.semantic_name = "native-pause";
  const auto render = [&] {
    std::vector<oot3d::ui::UiPrimitive> result;
    AppendTopScreenDpadPresentation(config, state, {}, 1, items, page, result);
    return result;
  };
  require(render().size() == 4,
          "default adult D-pad must show view, ocarina and both boots");
  for (unsigned action = 0; action < 14; ++action) {
    for (bool child : {false, true}) {
      state.Child = child;
      config.AdultDpad.fill(static_cast<TopScreenDpadAction>(action));
      config.ChildDpad.fill(static_cast<TopScreenDpadAction>(action));
      auto result = render();
      const bool adultOnly = action == 3 || action == 4 || action == 7 ||
                             action == 8 || action == 12 || action == 13;
      const bool childOnly = action == 10 || action == 11;
      const bool visible =
          action != 0 && !(child && adultOnly) && !(!child && childOnly);
      const bool badges = visible && (action == 7 || action == 8);
      require(result.size() == (visible ? (badges ? 8 : 4) : 0),
              "D-pad action age/availability mismatch");
      for (std::size_t i = 0; i < result.size(); ++i) {
        // 2.1.1 draws View on its own quads 38..41, before the item lanes.
        require(result[i].source_quad == (action == 1 ? 38 + i : i) &&
                    result[i].owner_address == 0x005D4A8C,
                "mapped icons need stable direction identity");
        require(result[i].uv.x >= 0 && result[i].uv.y >= 0 &&
                    result[i].uv.x + result[i].uv.width <= 1 &&
                    result[i].uv.y + result[i].uv.height <= 1,
                "mapped icon must fit its native atlas");
      }
      if (badges) {
        for (std::size_t direction = 0; direction < 4; ++direction) {
          const auto &icon = result[direction];
          const auto &badge = result[4 + direction];
          require(badge.texture.semantic_name != icon.texture.semantic_name &&
                      badge.uv.x == 320.0F / 512 && badge.uv.y == 3.0F / 256 &&
                      badge.uv.width == 40.0F / 512 && badge.uv.height == 40.0F / 256,
                  "cycle mark must use the custom_ui01 rect");
          require(badge.destination.x == icon.destination.x +
                      ((action == 7 && direction < 2) ? 2.0F : 0.0F) &&
                      badge.destination.y == icon.destination.y - 1.0F &&
                      badge.layer > icon.layer,
                  "cycle mark must retain native direction offsets and order");
        }
      }
    }
  }
  state.Child = false;
  config.AdultDpad = {TopScreenDpadAction::ItemZr,
                     TopScreenDpadAction::ItemZl,
                     TopScreenDpadAction::Ocarina,
                     TopScreenDpadAction::IronBoots};
  state.ItemOpacity = {0.5F, 0.25F, 0.0F};
  std::vector<oot3d::ui::UiPrimitive> dimmed;
  AppendTopScreenDpadPresentation(config, state, {}, 0.6F, items, page, dimmed);
  require(dimmed.size() == 4 &&
              std::abs(dimmed[0].color.alpha - 0.3F) < 0.0001F &&
              std::abs(dimmed[1].color.alpha - 0.15F) < 0.0001F &&
              dimmed[2].color.alpha == 0.0F &&
              std::abs(dimmed[3].color.alpha - 0.6F) < 0.0001F,
          "native item opacity must multiply HUD alpha once, not affect boots");
  // 3.0 0x005DD78C: icons without a lane of their own take the group alpha.
  state.GroupAlpha = 0.5F;
  dimmed.clear();
  AppendTopScreenDpadPresentation(config, state, {}, 0.6F, items, page, dimmed);
  require(dimmed.size() == 4 && std::abs(dimmed[0].color.alpha - 0.3F) < 0.0001F &&
              std::abs(dimmed[3].color.alpha - 0.3F) < 0.0001F,
          "the D-pad group alpha must dim the boots, not the ZR lane");
  state.GroupAlpha = 1.0F;
  state.ItemOpacity = {};
  config.AdultDpad.fill(TopScreenDpadAction::None);
  config.AdultDpad[0] = TopScreenDpadAction::TunicToggle;
  auto before = render();
  require(before.size() == 1, "None must not emit old default icons");
  state.EquippedEquipment = 0x1222;
  auto after = render();
  const auto *goron =
      oot3d::ui::Oot3dItemIconAtlasRegion(oot3d::ui::ItemId::ITEM_TUNIC_GORON);
  require(after.size() == 1 && after[0].uv.x == goron->rect.x / 512.0F &&
              before[0].uv.x != after[0].uv.x,
          "equipment icon must follow native equipped state");
  state.OwnedEquipment = 0x1111;
  require(render().empty(), "single owned tunic must not offer a cycle");
  config.AdultDpad[0] = TopScreenDpadAction::View;
  config.RenderDpadIcons = false;
  require(render().empty(),
          "D-pad option must suppress view as well as item icons");
  config.RenderDpadIcons = true;
  config.RenderHud = false;
  require(render().empty(), "HUD suppression must include mapped icons");
  config.RenderHud = true;

  // View/Navi lane of 2.1.1 FUN_005D4A8C (005D7400..7CE0, 005D8F00..9200).
  TopScreenAuxiliaryTouchInputs view;
  const auto viewQuad = [&]() {
    std::vector<oot3d::ui::UiPrimitive> result;
    AppendTopScreenDpadPresentation(config, state, view, 1, items, page, result);
    oot3d::ui::UiPrimitive found{};
    for (const auto &primitive : result)
      if (primitive.source_quad >= 38) found = primitive;
    return found;
  };
  const auto at = [](const oot3d::ui::UiPrimitive &p, float x, float y, float w, float h) {
    return p.destination.x == x && p.destination.y == y && p.destination.width == w &&
           p.destination.height == h;
  };
  config.AdultDpad = {TopScreenDpadAction::None, TopScreenDpadAction::View,
                      TopScreenDpadAction::None, TopScreenDpadAction::None};
  const auto eye = viewQuad();
  require(at(eye, 29 - 8 + 2, 90 - 5, 16, 10) && eye.uv.x == 451.0F / 512 &&
              eye.uv.width == 48.0F / 512,
          "View eye must be 16x10 at its lane center with the 2.1.1 lane offset");
  view.HasPlayState = true;
  view.StateType = 3;
  view.StateSubtype = 2;
  view.PlayerHudMode = 0x0123;
  auto navi = viewQuad();
  require(at(navi, 29 - 7 + 2, 90 - 7, 14, 14) && navi.uv.x == 199.0F / 512 &&
              navi.uv.height == 48.0F / 256,
          "Navi prompt must be 14x14 centered on the View lane");
  config.AdultDpad[1] = TopScreenDpadAction::Ocarina;
  navi = viewQuad();
  require(at(navi, 30 - 7, 45 - 7, 14, 14),
          "Navi prompt must stay at (30,45) when no lane is mapped to View");
  config.AdultDpad[2] = TopScreenDpadAction::View;
  config.RenderDpadIcons = false;
  navi = viewQuad();
  require(at(navi, 9 - 7, 67 - 7, 14, 14),
          "Navi prompt must remain on the first View lane with D-pad icons off");
  view.PlayerHudMode = 0;
  require(viewQuad().source_quad == 0, "D-pad icons off must hide the View eye");
  config.RenderDpadIcons = true;

  // A controller without a D-pad (a sideways Joy-Con): no icons, cycle
  // marks or ammo, Navi's call still shows; a full controller's HUD keeps
  // the whole D-pad. The shift layer's SL/SR: only its left and right.
  {
    const TopScreenUiConfig dpad; // adult: View, Ocarina, iron and hover boots
    TopScreenDpadPresentationState adult = state;
    adult.Child = false;
    adult.OwnedEquipment = 0x7777;
    const auto draw = [&](TopScreenDpadDraw mode, const TopScreenAuxiliaryTouchInputs &aux) {
      std::vector<oot3d::ui::UiPrimitive> result;
      AppendTopScreenDpadPresentation(dpad, adult, aux, 1, items, page, result, mode);
      return result;
    };
    require(draw(TopScreenDpadDraw::Whole, {}).size() == 4, "a full controller's HUD lost its D-pad");
    require(draw(TopScreenDpadDraw::NaviOnly, {}).empty(), "a Joy-Con's HUD still draws the D-pad");
    TopScreenAuxiliaryTouchInputs naviCall = view;
    naviCall.PlayerHudMode = 0x0123;
    const auto calling = draw(TopScreenDpadDraw::NaviOnly, naviCall);
    require(calling.size() == 1 && calling[0].source_quad == 38U && at(calling[0], 30 - 7, 45 - 7, 14, 14),
            "without the D-pad Navi's call must still show where View sits");
    const auto sides = draw(TopScreenDpadDraw::Sides, naviCall);
    require(sides.size() == 2 && sides[0].source_quad == 2U && sides[1].source_quad == 3U,
            "the D-pad's sides must be its left and right only, without Navi");
    TopScreenUiConfig ammoConfig;
    ammoConfig.AdultDpad[2] = TopScreenDpadAction::Item;
    ammoConfig.AdultDpadItemSlots[2] = 1U;
    adult.Inventory.fill(0xFFU);
    adult.Inventory[1] = 0x01U; // nuts
    adult.Ammo[1] = 5U;
    oot3d::ui::UiTextureIdentity glyphs;
    glyphs.semantic_name = "number-glyphs";
    std::vector<oot3d::ui::UiPrimitive> ammo;
    require(AppendTopScreenDpadItemAmmo(ammoConfig, adult, {}, 1, glyphs, ammo) == 1U &&
                AppendTopScreenDpadItemAmmo(ammoConfig, adult, {}, 1, glyphs, ammo,
                                            TopScreenDpadDraw::NaviOnly) == 0U,
            "a Joy-Con's HUD still draws the D-pad's ammo");

    // SL/SR beside the face buttons: from the middle of the turn on, the
    // left's icon at SL's place and the right's at SR's, grown to 18.
    const auto shifted = [&](float progress, const TopScreenUiConfig &config) {
      std::vector<oot3d::ui::UiPrimitive> result;
      AppendTopScreenShiftDpadSides(TopScreenShiftFlip{progress}, config, adult, view, 1, items, page, glyphs,
                                    result);
      return result;
    };
    require(shifted(0.25F, dpad).empty(), "SL/SR shown before the middle of the turn");
    const auto boots = shifted(1.0F, dpad);
    const auto centred = [&](const oot3d::ui::UiPrimitive &p, const TopScreenVec2 &c, float size) {
      return std::abs(p.destination.x + p.destination.width * 0.5F - c.X) < 0.001F &&
             std::abs(p.destination.y + p.destination.height * 0.5F - c.Y) < 0.001F &&
             std::abs(p.destination.width - size) < 0.001F;
    };
    require(boots.size() == 2 && boots[0].source_quad == 2U && boots[1].source_quad == 3U &&
                centred(boots[0], kTopScreenShiftDpadSides[0], kTopScreenShiftDpadSideIcon) &&
                centred(boots[1], kTopScreenShiftDpadSides[1], kTopScreenShiftDpadSideIcon),
            "adult SL/SR must show the iron boots above-left and the hover boots above-right");
    const auto *iron = oot3d::ui::Oot3dItemIconAtlasRegion(oot3d::ui::ItemId::ITEM_BOOTS_IRON);
    require(boots[0].uv.x == iron->rect.x / 512.0F, "SL's icon is not the D-pad's left");
    require(centred(shifted(0.75F, dpad)[0], kTopScreenShiftDpadSides[0], kTopScreenShiftDpadSideIcon * 0.5F),
            "SL's icon must turn in about its own centre");
    // The player's own assignment, its item dimmed when refused, its ammo
    // under it.
    adult.ItemUsable = {true, true, false, true};
    const auto custom = shifted(1.0F, ammoConfig);
    require(custom.size() == 3 && custom[0].color.alpha < 0.31F &&
                centred(custom[0], kTopScreenShiftDpadSides[0], kTopScreenShiftDpadSideIcon) &&
                std::abs(custom[2].destination.x - kTopScreenShiftDpadSides[0].X) < 10.0F &&
                custom[2].color.alpha < 0.31F,
            "SL must show the player's left item, dimmed as the D-pad's, with its ammo");
    // Lit as the face buttons' items: full when usable, whatever the D-pad
    // cross's group alpha (int3 h-02-L3: the nuts and sticks were faint).
    adult.ItemUsable = {true, true, true, true};
    adult.GroupAlpha = 0.3F;
    const auto lit = shifted(1.0F, ammoConfig);
    require(lit.size() == 3 && lit[0].color.alpha > 0.99F && lit[2].color.alpha > 0.99F,
            "a usable SL/SR item (or its ammo) dimmed by the D-pad cross's group alpha");
    // SariaUI: an item in X's or Y's circle, its count a circle's count.
    std::vector<oot3d::ui::UiPrimitive> face;
    AppendTopScreenShiftDpadSides(TopScreenShiftFlip{1.0F}, ammoConfig, adult, view, 1, items, page, glyphs, face,
                                  TopScreenShiftSideSize::FaceItem);
    const auto ones = TopScreenNativeAmmoDigitRect(kTopScreenShiftDpadSides[0], 0U);
    require(face.size() == 3 && centred(face[0], kTopScreenShiftDpadSides[0], TopScreenNativeItemSlotFrame(1U).Size) &&
                face[2].role == oot3d::ui::UiPrimitiveRole::AmmoCounter &&
                std::abs(face[2].destination.x - ones.x) < 0.001F && std::abs(face[2].destination.y - ones.y) < 0.001F &&
                std::abs(face[2].destination.height - ones.height) < 0.001F,
            "SariaUI's SL must be an item in a face button's circle, its ammo that circle's count");
    // Its count coloured as the circles' (english.9: a full 20 nuts grey):
    // green at the save's capacity, white below it, grey when empty.
    const auto sideCount = [&](std::uint8_t ammo, std::uint32_t upgrades) {
      adult.Ammo[1] = ammo, adult.Upgrades = upgrades;
      std::vector<oot3d::ui::UiPrimitive> out;
      AppendTopScreenShiftDpadSides(TopScreenShiftFlip{1.0F}, ammoConfig, adult, view, 1, items, page, glyphs, out,
                                    TopScreenShiftSideSize::FaceItem);
      std::vector<oot3d::ui::UiColor> colors;
      for (const auto &p : out)
        if (p.role == oot3d::ui::UiPrimitiveRole::AmmoCounter) colors.push_back(p.color);
      return colors;
    };
    const auto green = [](const oot3d::ui::UiColor &c) { return c.red < 0.5F && c.green == 1.0F && c.blue == 0.0F; };
    const auto white = [](const oot3d::ui::UiColor &c) { return c.red == 1.0F && c.green == 1.0F && c.blue == 1.0F; };
    const auto full20 = sideCount(20U, 1U << 20U), full30 = sideCount(30U, 2U << 20U),
               partial = sideCount(20U, 2U << 20U), empty = sideCount(0U, 2U << 20U);
    require(full20.size() == 2U && green(full20[0]) && green(full20[1]) && full30.size() == 2U && green(full30[0]) &&
                partial.size() == 2U && white(partial[0]) && white(partial[1]) && empty.size() == 1U &&
                empty[0].red < 0.5F && empty[0].red == empty[0].green && empty[0].green == empty[0].blue &&
                full20[0].alpha > 0.99F,
            "SL/SR counts must be green at the save's capacity, white below it, grey when empty");
    require(TopScreenAmmoCountColor(0U, 10U, 1U << 17U).blue == 0.0F &&
                TopScreenAmmoCountColor(2U, 40U, 3U << 3U).blue == 0.0F &&
                TopScreenAmmoCountColor(3U, 30U, 2U).blue == 1.0F &&
                TopScreenAmmoCountColor(8U, 50U, 0U).blue == 0.0F,
            "the count colour uses each item's own upgrade field");
    adult.Ammo[1] = 5U, adult.Upgrades = 0U;
    adult.GroupAlpha = 1.0F;
  }
  std::cout << "TopScreen mapped D-pad presentation contracts passed\n";
}
