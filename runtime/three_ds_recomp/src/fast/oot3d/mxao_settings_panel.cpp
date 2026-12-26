// The MXAO controls of the F1 Lighting tab and MXAO's credits. The labels,
// option names, ranges and descriptions are the iMMERSE module's
// (TriaevumMxaoUi, from the original); without the module MXAO cannot be
// selected and nothing is drawn.
#include "fast/oot3d/graphics_settings_window.h"
#include "fast/oot3d/ui_i18n.h"
#ifdef ENABLE_OOT3D_VULKAN
#include "fast/oot3d/immerse_module_loader.h"
#endif
#include "fast/oot3d/settings_panel_widgets.h"
#include <type_traits>
#include <vector>

namespace Fast::Oot3d {
bool GraphicsSettingsPanel::DrawMxaoSettings(EffectsSettings& effects) {
#ifndef ENABLE_OOT3D_VULKAN
    // MXAO is a Vulkan pass; OpenGL-only ports such as Switch never offer it.
    (void)effects;
    return false;
#else
    const auto* module = ImmerseModule();
    if (module == nullptr || module->MxaoUi == nullptr)
        return false;
    const auto& ui = *module->MxaoUi;
    bool changed = false;
    const auto tr = [](const char* text) {
        const char* translated = UiI18n::Tr(text);
        return translated != nullptr ? translated : "";
    };
    const auto combo = [&](const TriaevumImmerseChoice& choice, auto& field) {
        int index = static_cast<int>(field);
        const int count = static_cast<int>(choice.Count);
        std::vector<const char*> names;
        if (count > 0) {
            names.reserve(static_cast<std::size_t>(count));
            for (int i = 0; i < count; ++i)
                names.push_back(tr(choice.Names != nullptr ? choice.Names[i] : nullptr));
        }
        // Every entry visible: a scrolled list hides the first ones.
        if (ImGui::Combo(tr(choice.Label), &index, names.data(), count, count)) {
            field = static_cast<std::remove_reference_t<decltype(field)>>(index);
            changed = true;
        }
        if (choice.Tooltip != nullptr && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr(choice.Tooltip));
    };
    const auto tooltip = [&tr](const char* text) {
        if (text != nullptr && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr(text));
    };
    combo(ui.Quality, effects.MxaoQuality);
    combo(ui.ShadingRate, effects.MxaoShadingRate);
    combo(ui.Method, effects.MxaoMethod);
    combo(ui.Normals, effects.MxaoNormals);
    changed |= ImGui::Checkbox(tr(ui.RadiusGrowsWithDistance), &effects.MxaoRadiusGrowsWithDistance);
    if (effects.MxaoRadiusGrowsWithDistance)
        changed |= ImGui::SliderFloat(tr(ui.ScreenRadius.Label), &effects.MxaoScreenRadius, ui.ScreenRadius.Minimum,
                                      ui.ScreenRadius.Maximum, ui.ScreenRadius.Format);
    else
        changed |= ImGui::SliderFloat(tr(ui.Radius.Label), &effects.AoRadius, ui.Radius.Minimum, ui.Radius.Maximum,
                                      ui.Radius.Format, ImGuiSliderFlags_Logarithmic);
    tooltip(effects.MxaoRadiusGrowsWithDistance ? ui.ScreenRadius.Tooltip : ui.Radius.Tooltip);
    changed |= ImGui::SliderFloat(tr(ui.Amount.Label), &effects.AoStrength, ui.Amount.Minimum, ui.Amount.Maximum,
                                  ui.Amount.Format);
    tooltip(ui.Amount.Tooltip);
    int filter = effects.MxaoFilter;
    if (ImGui::SliderInt(tr(ui.FilterLabel), &filter, 0, static_cast<int>(ui.FilterMaximum))) {
        effects.MxaoFilter = static_cast<uint8_t>(filter);
        changed = true;
    }
    changed |= ImGui::Checkbox(tr(ui.TemporalLabel), &effects.MxaoTemporal);
    if (effects.MxaoTemporal)
        ImGui::TextWrapped("%s", tr(ui.TemporalNote));
    ImGui::TextWrapped("%s", tr(ui.ReliefNote));
    if (ImGui::TreeNode(tr(ui.AdvancedLabel))) {
        changed |= ImGui::Checkbox(tr(ui.OriginalFadeLabel), &effects.MxaoOriginalFade);
        tooltip(ui.OriginalFadeTooltip);
        if (effects.MxaoOriginalFade) {
            changed |= ImGui::SliderFloat(tr(ui.FadeDistance.Label), &effects.MxaoFadeDistance,
                                          ui.FadeDistance.Minimum, ui.FadeDistance.Maximum, ui.FadeDistance.Format);
        } else {
            changed |= ImGui::DragFloat(tr(ui.FadeStart.Label), &effects.AoFadeOutFrom, 1.0F, ui.FadeStart.Minimum,
                                        ui.FadeStart.Maximum, ui.FadeStart.Format);
            changed |= ImGui::DragFloat(tr(ui.FadeEnd.Label), &effects.AoFadeOutTo, 1.0F, ui.FadeEnd.Minimum,
                                        ui.FadeEnd.Maximum, ui.FadeEnd.Format);
        }
        ImGui::TreePop();
    }
    combo(ui.DebugView, effects.MxaoDebug);
    return changed;
#endif
}

void GraphicsSettingsPanel::DrawMxaoCredits() {
#ifdef ENABLE_OOT3D_VULKAN
    const auto* module = ImmerseModule();
    if (module == nullptr || module->MxaoUi == nullptr)
        return;
    if (const char* title = UiI18n::Tr(module->MxaoUi->CreditsTitle); title != nullptr)
        ImGui::SeparatorText(title);
    for (const char* line : module->MxaoUi->Credits) {
        if (line == nullptr)
            continue;
        ImGui::TextWrapped("%s", UiI18n::Tr(line));
    }
#endif
}
} // namespace Fast::Oot3d
