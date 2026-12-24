#include "fast/oot3d/graphics_settings_window.h"
#include "fast/oot3d/graphics_settings_runtime.h"
#include "fast/oot3d/settings_panel_widgets.h"
#include "fast/oot3d/pica_toon_telemetry.h"
#include "fast/oot3d/ui_i18n.h"

namespace Fast::Oot3d {
using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;
using SettingsUi::EnumCombo;

bool GraphicsSettingsPanel::DrawToonSettings(GraphicsSettings& settings, const GraphicsCapabilities&) {
    bool changed = false;
    ImGui::SeparatorText(Tr("Advanced PICA toon"));
    const char* const toonModes[] = {
        Tr("Off"), Tr("Albedo-preserving preview"), Tr("PICA material toon") };
    int toonMode = static_cast<int>(settings.Effects.Toon);
    if (ImGui::Combo(Tr("Toon mode"), &toonMode, toonModes,
                     static_cast<int>(std::size(toonModes)))) {
        settings.Effects.Toon = static_cast<ToonMode>(toonMode);
        changed = true;
    }
    if (settings.Effects.Toon != ToonMode::Off) {
        auto& toon = settings.Effects.ToonStyle;
        int lightBands = toon.LightBands;
        if (ImGui::SliderInt(Tr("Light bands"), &lightBands, 2,
                             kMaximumToonLightBands)) {
            ResizeToonLightBandProfile(toon, static_cast<uint8_t>(lightBands));
            changed = true;
        }
        bool customLightBands = toon.CustomLightBands;
        if (ImGui::Checkbox(Tr("Custom light band profile"),
                            &customLightBands)) {
            toon.CustomLightBands = customLightBands;
            changed = true;
        }
        if (toon.CustomLightBands) {
            const size_t bandCount = toon.LightBands;
            const size_t thresholdCount = bandCount - 1U;
            if (ImGui::Button(Tr("Reset light bands"))) {
                ResetToonLightBandProfile(toon);
                changed = true;
            }
            for (size_t index = 0; index < bandCount; ++index) {
                const std::string label =
                    TrFormat("Band %zu level", index + 1U);
                changed |= ImGui::SliderFloat(
                    label.c_str(), &toon.LightBandLevels[index],
                    0.0F, 1.0F, "%.3f");
            }
            for (size_t index = 0; index < thresholdCount; ++index) {
                const float minimum = index == 0U
                    ? 0.001F
                    : toon.LightBandThresholds[index - 1U] + 0.001F;
                const float maximum = index + 1U == thresholdCount
                    ? 0.999F
                    : toon.LightBandThresholds[index + 1U] - 0.001F;
                const std::string label =
                    TrFormat("Threshold %zu to %zu", index + 1U, index + 2U);
                changed |= ImGui::SliderFloat(
                    label.c_str(), &toon.LightBandThresholds[index],
                    minimum, std::max(minimum, maximum), "%.3f");
            }
        }
        changed |= ImGui::SliderFloat(Tr("Band softness"), &toon.BandSoftness,
                                      0.0F, 0.5F, "%.3f");
        changed |= ImGui::SliderFloat(Tr("Toon saturation"), &toon.Saturation,
                                      0.0F, 2.0F, "%.2f");
        changed |= ImGui::ColorEdit3(Tr("Shadow tint"), toon.ShadowTint.data());
        changed |= ImGui::SliderFloat(Tr("Shadow tint strength"),
                                      &toon.ShadowStrength, 0.0F, 1.0F, "%.2f");
        changed |= ImGui::ColorEdit3(Tr("Rim tint"), toon.RimTint.data());
        changed |= ImGui::SliderFloat(Tr("Rim strength"), &toon.RimStrength,
                                      0.0F, 2.0F, "%.2f");
        changed |= ImGui::SliderFloat(Tr("Rim falloff"), &toon.RimWidth,
                                      0.25F, 12.0F, "%.2f");
        if (ImGui::TreeNode(Tr("Outline"))) {
            changed |= ImGui::Checkbox(Tr("Enable depth outline"),
                                       &toon.OutlineEnabled);
            if (toon.OutlineEnabled) {
                changed |= ImGui::SliderFloat(Tr("Outline width (1080p)"),
                    &toon.OutlineWidth, 0.5F, 12.0F, Tr("%.2f px"));
                changed |= ImGui::SliderFloat(Tr("Outline softness"),
                    &toon.OutlineSoftness, 0.0F, 1.0F, "%.2f");
                changed |= ImGui::ColorEdit3(Tr("Outline tint"),
                                              toon.OutlineTint.data());
                changed |= ImGui::SliderFloat(Tr("Outline opacity"),
                    &toon.OutlineOpacity, 0.0F, 1.0F, "%.2f");
                if (ImGui::TreeNode(Tr("Edge detection"))) {
                    changed |= ImGui::SliderFloat(Tr("Depth sensitivity"),
                        &toon.OutlineDepthSensitivity, 0.0F, 8.0F, "%.2f");
                    changed |= ImGui::SliderFloat(Tr("Normal sensitivity"),
                        &toon.OutlineNormalSensitivity, 0.0F, 8.0F, "%.2f");
                    ImGui::TreePop();
                }
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode(Tr("Toon status"))) {
            const auto telemetry = PicaToonTelemetry::Instance().Snapshot();
            ImGui::Text(Tr("Eligible draws: %llu / %llu"),
                static_cast<unsigned long long>(telemetry.Count(PicaToonEligibility::Eligible)),
                static_cast<unsigned long long>(telemetry.Total()));
            ImGui::TreePop();
        }
    }

    return changed;
}
} // namespace Fast::Oot3d
