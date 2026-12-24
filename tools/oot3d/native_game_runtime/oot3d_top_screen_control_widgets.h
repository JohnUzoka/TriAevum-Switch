#pragma once

#include "fast/oot3d/ui_i18n.h"
#include "oot3d_top_screen_config.h"
#include "oot3d_control_settings_widgets.h"
#include <imgui.h>
#include <algorithm>
#include <array>
#include <iterator>

namespace Oot3dNativeGame {

// Controls owns these fields, not the HUD layout stored in the same JSON file.
inline void CopyTopScreenControlSettings(const TopScreenUiConfig& source, TopScreenUiConfig& target) {
    target.SelectAction = source.SelectAction;
    target.ExitItemsToSaveScreen = source.ExitItemsToSaveScreen;
    target.CameraZoomPercent = source.CameraZoomPercent;
    target.FreeCameraZoomPercent = source.FreeCameraZoomPercent;
    target.CameraFovPercent = source.CameraFovPercent;
    target.ChildDpad = source.ChildDpad;
    target.AdultDpad = source.AdultDpad;
    target.ChildDpadItemSlots = source.ChildDpadItemSlots;
    target.AdultDpadItemSlots = source.AdultDpadItemSlots;
    target.FreeCameraEnabled = source.FreeCameraEnabled;
    target.FreeCameraSpeedLevel = source.FreeCameraSpeedLevel;
    target.FreeCameraSmoothing = source.FreeCameraSmoothing;
    target.FreeCameraInvertX = source.FreeCameraInvertX;
    target.FreeCameraInvertY = source.FreeCameraInvertY;
    target.CStickAimSpeedLevel = source.CStickAimSpeedLevel;
    target.CStickAimInvertX = source.CStickAimInvertX;
    target.CStickAimInvertY = source.CStickAimInvertY;
}

inline bool DrawTopScreenCameraBehavior(TopScreenUiConfig& config) {
    using Fast::Oot3d::UiI18n::Tr;
    using Fast::Oot3d::UiI18n::TrLabel;
    bool changed = ImGui::Checkbox(TrLabel("Enabled##freecam"), &config.FreeCameraEnabled);
    int speed = config.FreeCameraSpeedLevel;
    if (ControlWidgets::SliderInt(TrLabel("Speed##freecam"), &speed, 0, 6)) {
        config.FreeCameraSpeedLevel = static_cast<uint8_t>(speed);
        changed = true;
    }
    changed |= ImGui::Checkbox(TrLabel("Invert X##freecam"), &config.FreeCameraInvertX);
    changed |= ImGui::Checkbox(TrLabel("Invert Y##freecam"), &config.FreeCameraInvertY);
    int zoom = config.CameraZoomPercent, fov = config.CameraFovPercent;
    if (ControlWidgets::SliderInt(Tr("Regular camera zoom"), &zoom, kTopScreenCameraZoomMinimum, kTopScreenCameraZoomMaximum, "%d%%")) {
        config.CameraZoomPercent = static_cast<uint8_t>(zoom / 5 * 5);
        changed = true;
    }
    int freeZoom = config.FreeCameraZoomPercent;
    if (ControlWidgets::SliderInt(Tr("Free camera zoom"), &freeZoom, kTopScreenCameraZoomMinimum, kTopScreenCameraZoomMaximum, "%d%%")) {
        config.FreeCameraZoomPercent = static_cast<uint8_t>(freeZoom / 5 * 5);
        changed = true;
    }
    if (ControlWidgets::SliderInt(Tr("Field of view"), &fov, kTopScreenCameraFovMinimum, kTopScreenCameraFovMaximum, "%d%%")) {
        config.CameraFovPercent = static_cast<uint8_t>(fov / 5 * 5);
        changed = true;
    }
    return changed;
}

inline bool DrawTopScreenStickAiming(TopScreenUiConfig& config) {
    using Fast::Oot3d::UiI18n::Tr;
    using Fast::Oot3d::UiI18n::TrLabel;
    ImGui::SeparatorText(Tr("C-stick aiming"));
    bool changed = false;
    int speed = config.CStickAimSpeedLevel;
    if (ControlWidgets::SliderInt(TrLabel("Speed##aim"), &speed, 0, 6)) {
        config.CStickAimSpeedLevel = static_cast<uint8_t>(speed);
        changed = true;
    }
    const char* smoothingLabels[]{Tr("Off"), Tr("Light"), Tr("Medium"), Tr("Default"), Tr("Heavy")};
    int smoothing = static_cast<int>(config.FreeCameraSmoothing);
    if (ControlWidgets::Combo(TrLabel("Smoothing##aim"), &smoothing, smoothingLabels, 5)) {
        config.FreeCameraSmoothing = static_cast<TopScreenFreeCameraSmoothing>(smoothing);
        changed = true;
    }
    changed |= ImGui::Checkbox(TrLabel("Invert X##aim"), &config.CStickAimInvertX);
    changed |= ImGui::Checkbox(TrLabel("Invert Y##aim"), &config.CStickAimInvertY);
    return changed;
}

// itemIZr / itemIIZl: Item I / II are on ZR / ZL (after "Swap shoulders /
// triggers"), else on R / L, as the HUD's labels say
// (SetTopScreenSwappedItemLabels).
inline bool DrawTopScreenActionBindings(TopScreenUiConfig& config, bool itemIZr, bool itemIIZl) {
    using Fast::Oot3d::UiI18n::Tr;
    const char* labels[]{Tr("None"), Tr("View"), Tr("Ocarina"), Tr("Iron Boots"), Tr("Hover Boots"),
        itemIZr ? Tr("Item ZR") : Tr("Item R"), itemIIZl ? Tr("Item ZL") : Tr("Item L"), Tr("Sword toggle"),
        Tr("All boots"), Tr("Minimap toggle"), Tr("Boomerang"), Tr("Slingshot"), Tr("Tunic toggle"),
        Tr("Shield toggle"), Tr("Item")};
    const char* directions[]{Tr("Up"), Tr("Down"), Tr("Left"), Tr("Right")};
    const char* itemDirections[]{Tr("Up item"), Tr("Down item"), Tr("Left item"), Tr("Right item")};
    // None, then kTopScreenDpadItemSlots in order.
    const char* itemLabels[]{Tr("None"), Tr("Deku Sticks"), Tr("Deku Nuts"), Tr("Bombs"), Tr("Bow"),
        Tr("Din's Fire"), Tr("Slingshot"), Tr("Ocarina"), Tr("Bombchus"), Tr("Hookshot"), Tr("Farore's Wind"),
        Tr("Boomerang"), Tr("Lens of Truth"), Tr("Magic Beans"), Tr("Megaton Hammer"), Tr("Nayru's Love"),
        Tr("Bottle 1"), Tr("Bottle 2"), Tr("Bottle 3"), Tr("Bottle 4"), Tr("Adult trade item"),
        Tr("Child trade item or mask")};
    static_assert(std::size(itemLabels) == kTopScreenDpadItemSlots.size() + 1);
    bool changed = false;
    const auto draw = [&](const char* id, auto& bindings, auto& slots) {
        ImGui::SeparatorText(id);
        ImGui::PushID(id);
        for (size_t i = 0; i < bindings.size(); ++i) {
            int action = static_cast<int>(bindings[i]);
            if (ControlWidgets::Combo(directions[i], &action, labels,
                                      static_cast<int>(std::size(labels)))) {
                bindings[i] = static_cast<TopScreenDpadAction>(action);
                if (bindings[i] != TopScreenDpadAction::Item)
                    slots[i] = kTopScreenDpadItemSlotNone;
                changed = true;
            }
            if (bindings[i] != TopScreenDpadAction::Item) continue;
            const auto found = std::find(kTopScreenDpadItemSlots.begin(),
                                         kTopScreenDpadItemSlots.end(), slots[i]);
            int item = found == kTopScreenDpadItemSlots.end()
                ? 0 : static_cast<int>(found - kTopScreenDpadItemSlots.begin()) + 1;
            if (ControlWidgets::Combo(itemDirections[i], &item, itemLabels,
                                      static_cast<int>(std::size(itemLabels)))) {
                slots[i] = item == 0 ? kTopScreenDpadItemSlotNone
                                     : kTopScreenDpadItemSlots[static_cast<size_t>(item - 1)];
                changed = true;
            }
        }
        ImGui::PopID();
    };
    draw(Tr("Child D-pad"), config.ChildDpad, config.ChildDpadItemSlots);
    draw(Tr("Adult D-pad"), config.AdultDpad, config.AdultDpadItemSlots);
    int select = static_cast<int>(config.SelectAction);
    const char* actions[]{Tr("Open Save screen"), Tr("Toggle minimap")};
    if (ControlWidgets::Combo(Tr("SELECT action"), &select, actions, 2)) {
        config.SelectAction = static_cast<TopScreenSelectAction>(select);
        changed = true;
    }
    changed |= ImGui::Checkbox(Tr("B exits Items to Save screen"), &config.ExitItemsToSaveScreen);
    return changed;
}

} // namespace Oot3dNativeGame
