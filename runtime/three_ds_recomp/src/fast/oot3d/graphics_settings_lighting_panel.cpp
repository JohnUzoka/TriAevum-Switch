#include "fast/oot3d/graphics_settings_window.h"
#include "fast/oot3d/graphics_settings_runtime.h"
#include "fast/oot3d/settings_panel_widgets.h"
#include "fast/oot3d/ui_i18n.h"

namespace Fast::Oot3d {
using Fast::Oot3d::UiI18n::Tr;
using SettingsUi::EnumCombo;

bool GraphicsSettingsPanel::DrawLightingSettings(GraphicsSettings& settings, const GraphicsCapabilities& capabilities) {
    bool changed = false;
    ImGui::SeparatorText(Tr("Surface lighting"));
    // Native: native shading, PBR on supported pack materials (plain native
    // shading when the renderer cannot relight). Modern: per-pixel + PBR.
    const char* const surfaceLightingModes[] = {Tr("Native"), Tr("Modern")};
    changed |= SettingsUi::ValidatedCombo<int>(
        Tr("Lighting model"), settings, capabilities, surfaceLightingModes,
        [&capabilities](auto& value, int choice) {
            value.Effects.SurfaceLighting =
                choice == 1 ? SurfaceLightingMode::PerPixelPbr
                : capabilities.Has(GraphicsCapability::NativeSurfaceLighting) ? SurfaceLightingMode::NativePbr
                                                                                : SurfaceLightingMode::Native;
        },
        [](const auto& value) { return UsesFullSceneLighting(value.Effects.SurfaceLighting) ? 1 : 0; });
    const bool modern = UsesFullSceneLighting(settings.Effects.SurfaceLighting);
    ImGui::TextWrapped(modern
        ? Tr("Per-pixel lighting from native scene lights and selected local lights, with PBR materials. Unsupported native materials keep their original shading.")
        : Tr("Original native shading. Supported PBR materials use the native scene lights; other surfaces and projected shadows stay native. Lights & Shadows is available with Modern."));
    if (UsesPbrMaterials(settings.Effects.SurfaceLighting)) {
        ImGui::TextWrapped(modern
            ? Tr("PBR uses Azahar material packs configured in Materials > Texture packs. Materials without a pack use native per-pixel lighting.")
            : Tr("PBR uses Azahar material packs configured in Materials > Texture packs. Surfaces without a supported material keep original native shading."));
        ImGui::TextWrapped(Tr("Edit individual materials, maps and PBR response in Materials > Material editor."));
    }

    ImGui::SeparatorText(Tr("Global illumination"));
    const char* const giModes[] = {Tr("Off"), Tr("Brixelizer GI"), Tr("Screen-space GI")};
    changed |= SettingsUi::ValidatedCombo<GlobalIlluminationMode>(
        Tr("Global illumination"), settings, capabilities, giModes,
        [](auto& value, auto mode) { value.Effects.GlobalIllumination.Mode = mode; },
        [](const auto& value) { return value.Effects.GlobalIllumination.Mode; });
    auto& globalIllumination = settings.Effects.GlobalIllumination;
    const bool brixelizer = globalIllumination.Mode == GlobalIlluminationMode::BrixelizerGi;
    const bool screenSpace = globalIllumination.Mode == GlobalIlluminationMode::ScreenSpace;
    if (globalIllumination.Mode != GlobalIlluminationMode::Off) {
        const char* const resolutionNames[] = {Tr("Half"), Tr("Quarter")};
        // Each mode's own resolution: Brixelizer's internal resolution, or the
        // screen-space GI's work scale.
        auto& resolutionSetting = screenSpace ? globalIllumination.ScreenSpace.WorkScale : globalIllumination.Resolution;
        int resolution = static_cast<int>(resolutionSetting);
        if (ImGui::Combo(screenSpace ? Tr("SSGI work scale") : Tr("GI resolution"), &resolution, resolutionNames, 2)) {
            resolutionSetting = static_cast<GlobalIlluminationResolution>(resolution);
            changed = true;
        }
        changed |= ImGui::SliderFloat(Tr("GI diffuse intensity"), &globalIllumination.DiffuseIntensity,
                                      0.0F, 8.0F, "%.2f");
        changed |= ImGui::SliderFloat(Tr("GI native scene light"), &globalIllumination.SceneLight, 0.0F, 4.0F, "%.2f");
        changed |= ImGui::SliderFloat(Tr("GI key light"), &globalIllumination.KeyLight, 0.0F, 4.0F, "%.2f");
        changed |= ImGui::SliderFloat(Tr("GI dynamic lights"), &globalIllumination.DynamicLights, 0.0F, 4.0F, "%.2f");
        if (brixelizer) {
            changed |= ImGui::SliderFloat(Tr("GI sky light"), &globalIllumination.SkyLight, 0.0F, 4.0F, "%.2f");
            ImGui::TextWrapped(Tr("GI bounces the direct light of the native scene directionals, the added key light "
                                  "and dynamic lights (native local lights, Navi, fairies), and adds the sky light that "
                                  "open surfaces receive (the native sky colour). Ambient and fill light are baked into "
                                  "OoT's colours and are never bounced."));
            ImGui::TextWrapped(Tr("Intensity, the strongest source and switching a source off apply at once; other "
                                  "changes of the source mix settle over a few seconds."));
            changed |= ImGui::Checkbox(Tr("GI specular reflections"), &globalIllumination.Specular);
            if (globalIllumination.Specular) {
                changed |= ImGui::SliderFloat(Tr("GI specular intensity"), &globalIllumination.SpecularIntensity,
                                              0.0F, 2.0F, "%.2f");
                if (settings.Effects.Reflections != ReflectionMode::Off)
                    ImGui::TextWrapped(Tr("Screen-space reflections are enabled and provide the reflections; "
                                          "GI specular applies when they are off."));
            }
        }
        if (screenSpace) {
            auto& screen = globalIllumination.ScreenSpace;
            ImGui::TextWrapped(Tr("Screen-space GI bounces the direct light of the native scene directionals, the "
                                  "added key light and dynamic lights between surfaces visible on screen. Ambient and "
                                  "fill light are baked into OoT's colours and are never bounced."));
            int sections = screen.Sections;
            if (ImGui::SliderInt(Tr("SSGI sections"), &sections, 1, 4)) {
                screen.Sections = static_cast<uint8_t>(sections);
                changed = true;
            }
            const auto choice = [&changed](const char* label, uint16_t& value, const auto& options,
                                           const auto& names) {
                const int count = static_cast<int>(sizeof(options) / sizeof(options[0]));
                int index = count - 1;
                for (int i = 0; i < count; ++i)
                    if (value <= options[i]) {
                        index = i;
                        break;
                    }
                if (ImGui::Combo(label, &index, names, count)) {
                    value = options[index];
                    changed = true;
                }
            };
            const uint16_t candidateOptions[] = {8U, 16U, 20U, 24U, 32U};
            const char* const candidateNames[] = {"8", "16", "20", "24", "32"};
            choice(Tr("SSGI radial candidates"), screen.RadialCandidates, candidateOptions, candidateNames);
            const uint16_t sectorOptions[] = {32U, 64U, 128U};
            const char* const sectorNames[] = {"32", "64", "128"};
            choice(Tr("SSGI sectors"), screen.Sectors, sectorOptions, sectorNames);
            changed |= ImGui::SliderFloat(Tr("SSGI radius"), &screen.Radius, 10.0F, 1000.0F, Tr("%.0f units"));
            changed |= ImGui::SliderFloat(Tr("SSGI thickness"), &screen.Thickness, 1.0F, 200.0F, Tr("%.1f units"));
            changed |= ImGui::Checkbox(Tr("SSGI temporal accumulation"), &screen.Temporal);
            int filterLevels = screen.FilterLevels;
            if (ImGui::SliderInt(Tr("SSGI filter levels"), &filterLevels, 0, 4)) {
                screen.FilterLevels = static_cast<uint8_t>(filterLevels);
                changed = true;
            }
            changed |= ImGui::SliderFloat(Tr("SSGI highlight clamp"), &screen.HighlightClamp, 0.0F, 16.0F,
                                          screen.HighlightClamp > 0.0F ? "%.2f" : Tr("Off"));
            changed |= ImGui::Checkbox(Tr("SSGI validation"), &screen.Validation);
            ImGui::TextWrapped(Tr("Radius and thickness are in OoT scene units (child Link is about 45-50 units tall). "
                                  "Fewer radial candidates darken the bounce. Validation composes the bounce without "
                                  "the intensity gain and the highlight clamp."));
        }
        if (!UsesFullSceneLighting(settings.Effects.SurfaceLighting))
            ImGui::TextWrapped(Tr("Active only with the Modern lighting model."));
        const auto status = GraphicsSettingsRuntime::Instance().GlobalIlluminationStatus();
        if (status.Mode == globalIllumination.Mode && !status.Ready && !status.Reason.empty())
            ImGui::TextWrapped(Tr("GI not available yet: %s"), Tr(status.Reason.c_str()));
    }
    if (!capabilities.Has(GraphicsCapability::BrixelizerGlobalIllumination))
        ImGui::TextWrapped(Tr("Brixelizer GI unavailable: %s"),
                           Tr(capabilities.Get(GraphicsCapability::BrixelizerGlobalIllumination).Reason.c_str()));
    if (!capabilities.Has(GraphicsCapability::ScreenSpaceGlobalIllumination))
        ImGui::TextWrapped(Tr("Screen-space GI unavailable: %s"),
                           Tr(capabilities.Get(GraphicsCapability::ScreenSpaceGlobalIllumination).Reason.c_str()));
    return changed;
}

bool GraphicsSettingsPanel::DrawAmbientOcclusionSettings(GraphicsSettings& settings,
                                                         const GraphicsCapabilities& capabilities) {
    bool changed = false;
    ImGui::SeparatorText(Tr("Ambient occlusion"));
    const bool aoReady = capabilities.Has(GraphicsCapability::NriInterop) &&
                         capabilities.Has(GraphicsCapability::SampledDepth) &&
                         capabilities.Has(GraphicsCapability::NormalGuide) &&
                         capabilities.Has(GraphicsCapability::ValidViewMetadata);
    const char* const aoModes[] = {Tr("Off"), Tr("Multiscale GTAO"), Tr("FidelityFX CACAO"), Tr("iMMERSE MXAO")};
    changed |= SettingsUi::ValidatedCombo<AmbientOcclusionMode>(
        Tr("Ambient occlusion"), settings, capabilities, aoModes,
        [](auto& value, auto mode) { value.Effects.AmbientOcclusion = mode; },
        [](const auto& value) { return value.Effects.AmbientOcclusion; });
    const bool cacao = settings.Effects.AmbientOcclusion == AmbientOcclusionMode::Cacao;
    const bool mxao = settings.Effects.AmbientOcclusion == AmbientOcclusionMode::Mxao;
    const bool ao = settings.Effects.AmbientOcclusion != AmbientOcclusionMode::Off;
    if (mxao) {
        ImGui::BeginDisabled(!aoReady || !capabilities.Has(GraphicsCapability::ImmerseMxao));
        changed |= DrawMxaoSettings(settings.Effects);
        ImGui::EndDisabled();
    } else if (ao) {
        ImGui::BeginDisabled(!aoReady || (cacao && !capabilities.Has(GraphicsCapability::FidelityFxCacao)));
        int quality = settings.Effects.AoQuality;
        const char* const qualityNames[] = {Tr("Low"), Tr("Medium")};
        if (ImGui::Combo(Tr("AO quality"), &quality, qualityNames, 2)) {
            settings.Effects.AoQuality = static_cast<uint8_t>(quality);
            changed = true;
        }
        changed |= ImGui::SliderFloat(cacao ? Tr("AO radius") : Tr("Broad radius"), &settings.Effects.AoRadius,
                                      0.05F, 100.0F, "%.2f", ImGuiSliderFlags_Logarithmic);
        if (!cacao)
            changed |= ImGui::SliderFloat(Tr("Fine radius"), &settings.Effects.AoDetailRadius,
                                          0.01F, settings.Effects.AoRadius, "%.2f", ImGuiSliderFlags_Logarithmic);
        changed |= ImGui::SliderFloat(cacao ? Tr("Detail strength") : Tr("Fine strength"), &settings.Effects.AoDetailStrength,
                                      0.0F, 10.0F, "%.2f");
        changed |= ImGui::SliderFloat(cacao ? Tr("AO strength") : Tr("Broad strength"), &settings.Effects.AoStrength,
                                      0.0F, 10.0F, "%.2f");
        if (!cacao)
            ImGui::TextWrapped(Tr("Separate gains for fine contacts and additional broad occlusion. Radii use native scene units."));
        if (ImGui::TreeNode(Tr("Advanced AO"))) {
            changed |= ImGui::SliderFloat(Tr("Shadow power"),
                                          &settings.Effects.AoShadowPower,
                                          0.1F, 10.0F, "%.2f");
            changed |= ImGui::SliderFloat(Tr("Shadow clamp"),
                                          &settings.Effects.AoShadowClamp,
                                          0.0F, 1.0F, "%.3f");
            if (cacao) {
                changed |= ImGui::SliderFloat(Tr("Horizon angle threshold"), &settings.Effects.AoHorizonAngleThreshold,
                                              0.0F, 0.2F, "%.3f");
                int blurPasses = static_cast<int>(settings.Effects.AoBlurPassCount);
                if (ImGui::SliderInt(Tr("Blur passes"), &blurPasses, 0, 8)) {
                    settings.Effects.AoBlurPassCount = static_cast<uint32_t>(blurPasses);
                    changed = true;
                }
            }
            changed |= ImGui::DragFloat(Tr("Fade start"),
                                        &settings.Effects.AoFadeOutFrom,
                                        1.0F, 0.0F, 100000.0F, "%.1f");
            changed |= ImGui::DragFloat(Tr("Fade end"),
                                        &settings.Effects.AoFadeOutTo,
                                        1.0F, 0.01F, 100000.0F, "%.1f");
            changed |= ImGui::SliderFloat(Tr("Sharpness"),
                                          &settings.Effects.AoSharpness,
                                          0.0F, 1.0F, "%.3f");
            ImGui::TreePop();
        }
        ImGui::EndDisabled();
    }
    if (ao) {
        ImGui::BeginDisabled(!aoReady);
        int relief = static_cast<int>(settings.Effects.AoRelief);
        const char* const reliefNames[] = {Tr("Off"), Tr("Subtle"), Tr("Medium"), Tr("Strong")};
        if (ImGui::Combo(Tr("AO texture relief"), &relief, reliefNames, 4)) {
            settings.Effects.AoRelief = static_cast<AoTextureRelief>(relief);
            changed = true;
        }
        ImGui::TextWrapped(Tr("Relief from each world material's colour texture, added to the scene normals the AO "
                              "reads (reflections and GI read the same normals)."));
        ImGui::EndDisabled();
    }
    if (!aoReady) {
        ImGui::TextWrapped(Tr("AO unavailable: NRI, depth, normals or camera metadata missing."));
    }
    if (!capabilities.Has(GraphicsCapability::FidelityFxCacao))
        ImGui::TextWrapped(Tr("CACAO unavailable: %s"), Tr(capabilities.Get(GraphicsCapability::FidelityFxCacao).Reason.c_str()));
    if (!capabilities.Has(GraphicsCapability::ImmerseMxao))
        ImGui::TextWrapped(Tr("MXAO unavailable: %s"), Tr(capabilities.Get(GraphicsCapability::ImmerseMxao).Reason.c_str()));
    DrawMxaoCredits();
    return changed;
}
} // namespace Fast::Oot3d
