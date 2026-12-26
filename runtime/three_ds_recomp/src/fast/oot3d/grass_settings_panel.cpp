#include "fast/oot3d/grass_settings_panel.h"

#include "fast/oot3d/grass_blade_geometry.h"
#include "fast/oot3d/grass_scene_bridge.h"
#include "fast/oot3d/graphics_settings_runtime.h"
#include "fast/oot3d/grass_interaction_bridge.h"
#include "fast/oot3d/grass_render_telemetry.h"
#include "fast/oot3d/grass_texture_rule_editor.h"
#include "fast/oot3d/grass_texture_twins.h"
#include "fast/oot3d/texture_assignment_model.h"
#include "fast/oot3d/texture_catalog_viewer.h"
#include "fast/oot3d/ui_i18n.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <tuple>
#include <vector>

namespace Fast::Oot3d {

using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;

namespace {

template <typename T, size_t N>
bool EnumCombo(
    const char* label, T& value,
    const char* const (&labels)[N]) {
    int selected = static_cast<int>(value);
    if (!ImGui::Combo(
            label, &selected, labels, static_cast<int>(N))) {
        return false;
    }
    value = static_cast<T>(selected);
    return true;
}

const char* MaskBadge(GrassMaskMode mode) {
    switch (mode) {
        case GrassMaskMode::Custom:
            return Tr("MASK custom");
        case GrassMaskMode::Off:
            return Tr("MASK off");
        default:
            return Tr("MASK auto");
    }
}

bool SameTexture(const GrassTextureSelector& a, const GrassTextureSelector& b) {
    return a.Rgba8Hash == b.Rgba8Hash && a.Width == b.Width && a.Height == b.Height;
}

void AppendMaskTags(std::vector<TextureCatalogTag>& tags, const InteractiveGrassSettings& grass) {
    for (const auto& mask : GrassSceneBridge::Instance().ObservedMasks()) {
        const auto& t = mask.Texture;
        const auto* rule = FindGrassMaskRule(grass.Masks, t.Rgba8Hash, t.Width, t.Height);
        tags.push_back({ t.Rgba8Hash, t.Width, t.Height, MaskBadge(rule ? rule->Mode : GrassMaskMode::Automatic) });
    }
    for (const auto& rule : grass.Masks) {
        const auto& t = rule.Coverage.Target;
        tags.push_back({ t.Rgba8Hash, t.Width, t.Height, MaskBadge(rule.Mode) });
    }
}

bool DrawMasks(InteractiveGrassSettings& grass, GrassSettingsPanelState& state) {
    bool changed = false;
    const auto observations = GrassSceneBridge::Instance().ObservedMasks();
    std::vector<GrassTextureSelector> textures;
    const auto append = [&](const auto& t) {
        if (std::none_of(textures.begin(), textures.end(), [&](const auto& other) { return SameTexture(t, other); }))
            textures.push_back(t);
    };
    for (const auto& mask : observations)
        append(mask.Texture);
    for (const auto& rule : grass.Masks)
        append(rule.Coverage.Target);
    std::sort(textures.begin(), textures.end(), [](const auto& a, const auto& b) {
        return std::tie(a.Rgba8Hash, a.Width, a.Height) < std::tie(b.Rgba8Hash, b.Width, b.Height);
    });
    if (std::none_of(textures.begin(), textures.end(),
                     [&](const auto& t) { return SameTexture(t, state.SelectedMask); }))
        state.SelectedMask = textures.empty() ? GrassTextureSelector{} : textures.front();
    ImGui::TextWrapped(Tr("Masks thin grass beneath room overlays. Automatic follows the native alpha; Custom uses the "
                          "texture controls; Off lets grass pass."));
    std::string label = Tr("No masks observed");
    const auto format = [](const GrassTextureSelector& texture,
                           const InteractiveGrassSettings& settings) {
        const auto* rule = FindGrassMaskRule(settings.Masks, texture.Rgba8Hash, texture.Width, texture.Height);
        return TrFormat("%016llX | %ux%u | %s", static_cast<unsigned long long>(texture.Rgba8Hash),
                        texture.Width, texture.Height,
                        MaskBadge(rule ? rule->Mode : GrassMaskMode::Automatic));
    };
    if (state.SelectedMask.Rgba8Hash)
        label = format(state.SelectedMask, grass);
    if (ImGui::BeginCombo(Tr("Overlay mask"), label.c_str())) {
        for (const auto& texture : textures) {
            const std::string entryLabel = format(texture, grass);
            ImGui::PushID(entryLabel.c_str());
            const auto preview = GrassTextureSourceCache::Instance().AcquirePreview(texture.Rgba8Hash);
            if (!preview.Rgba8.empty()) {
                DrawTexturePixelPreview(preview.Rgba8, preview.Width, preview.Height, 40, 40);
                ImGui::SameLine();
            }
            if (ImGui::Selectable(entryLabel.c_str(), SameTexture(texture, state.SelectedMask), 0, ImVec2(0, 40)))
                state.SelectedMask = texture;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (state.SelectedMask.Rgba8Hash) {
        const auto target = state.SelectedMask;
        const auto* configured = FindGrassMaskRule(grass.Masks, target.Rgba8Hash, target.Width, target.Height);
        GrassMaskRule value = configured ? *configured : GrassMaskRule{};
        value.Coverage.Target = target;
        const char* const modes[] = { Tr("Automatic"), Tr("Custom"), Tr("Off") };
        const bool ruleLimit = configured == nullptr && grass.Masks.size() >= 256;
        ImGui::BeginDisabled(ruleLimit);
        bool edited = EnumCombo(Tr("Mask mode"), value.Mode, modes);
        ImGui::EndDisabled();
        if (ruleLimit)
            ImGui::TextWrapped(Tr("Mask rule limit reached. Remove an override to edit another texture."));
        bool removed = false;
        if (ImGui::Button(Tr("Reset mask to automatic"))) {
            std::erase_if(grass.Masks, [&](const auto& rule) { return SameTexture(rule.Coverage.Target, target); });
            value = GrassMaskRule{};
            value.Coverage.Target = target;
            changed = true;
            removed = true;
            state.Status = Tr("Mask reset to automatic");
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(configured == nullptr);
        if (ImGui::Button(Tr("Remove mask rule"))) {
            std::erase_if(grass.Masks, [&](const auto& rule) { return SameTexture(rule.Coverage.Target, target); });
            changed = true;
            removed = true;
            state.Status = Tr("Mask rule removed; observed overlays use Automatic");
        }
        ImGui::EndDisabled();
        ImGui::Checkbox(Tr("Highlight mask in scene"), &state.HighlightMask);
        if (state.HighlightMask && !GraphicsSettingsRuntime::Instance().NativePresentationOverrideActive())
            GrassSceneBridge::Instance().HighlightMask(target);
        double area = 0, coverage = 0, transparent = 0, opaque = 0;
        bool supported = true;
        std::vector<GrassTextureSelector> sources;
        for (const auto& mask : observations)
            if (SameTexture(mask.Texture, target)) {
                area += mask.Area;
                coverage += mask.CoverageArea;
                transparent += mask.NativeAlphaArea[0];
                opaque += mask.NativeAlphaArea[15];
                supported &= mask.NativeSupported;
                if (std::none_of(sources.begin(), sources.end(),
                                 [&](const auto& source) { return SameTexture(source, mask.Source); }))
                    sources.push_back(mask.Source);
            }
        if (area > 0) {
            ImGui::Text(Tr("Covered source area: %.3f m2 | estimated coverage: %.1f%%"), area / 10000,
                        100 * coverage / area);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(Tr("Sum of clipped triangle overlaps. Overlapping draws are counted separately."));
            ImGui::TextDisabled(Tr("Native coverage: transparent %.1f%% | opaque %.1f%%"), 100 * transparent / area,
                                100 * opaque / area);
            for (const auto& source : sources)
                ImGui::Text(Tr("Covers source %016llX (%ux%u)"), static_cast<unsigned long long>(source.Rgba8Hash),
                            source.Width, source.Height);
            if (!supported)
                ImGui::TextWrapped(Tr("Native alpha unavailable for some draws; Automatic leaves those draws unmasked. "
                                      "Custom remains available."));
        } else
            ImGui::TextDisabled(Tr("No overlap observed in the current scene. Enable grass to refresh coverage."));
        const auto preview = GrassTextureSourceCache::Instance().AcquirePreview(target.Rgba8Hash);
        DrawTexturePixelPreview(preview.Rgba8, preview.Width, preview.Height);
        if (value.Mode == GrassMaskMode::Custom && !removed) {
            edited |= ImGui::SliderFloat(Tr("Mask strength"), &value.Strength, 0, 1, "%.3f");
            ImGui::TextDisabled(Tr("White suppresses grass; black lets it pass."));
            edited |= DrawGrassTextureRuleControls(value.Coverage, false, value.Strength);
        }
        if (edited && !removed) {
            NormalizeGrassMaskRule(value);
            const auto found = std::find_if(grass.Masks.begin(), grass.Masks.end(), [&](const auto& rule) {
                return SameTexture(rule.Coverage.Target, target);
            });
            if (found != grass.Masks.end())
                *found = std::move(value);
            else if (grass.Masks.size() < 256)
                grass.Masks.push_back(std::move(value));
            changed = true;
        }
    }
    ImGui::SeparatorText(Tr("Add mask from observed textures"));
    std::vector<TextureCatalogTag> tags;
    AppendMaskTags(tags, grass);
    for (const auto& rule : grass.Rules)
        tags.push_back({ rule.Target.Rgba8Hash, rule.Target.Width, rule.Target.Height, "GRASS" });
    const auto catalog = DrawTextureCatalogViewer(state.MaskTextureSelection, tags, 8);
    if (catalog.Selected) {
        const auto& texture = *catalog.Selected;
        ImGui::BeginDisabled(grass.Masks.size() >= 256);
        if (ImGui::Button(Tr("Add selected texture mask"))) {
            state.SelectedMask = { "", texture.ContentHash, texture.Width, texture.Height };
            if (!FindGrassMaskRule(grass.Masks, texture.ContentHash, texture.Width, texture.Height)) {
                GrassMaskRule rule;
                rule.Mode = GrassMaskMode::Custom;
                rule.Coverage.Target = state.SelectedMask;
                grass.Masks.push_back(rule);
                changed = true;
            }
            state.Status = Tr("Mask selected; configured source rules keep priority");
        }
        ImGui::EndDisabled();
    }
    return changed;
}

bool DrawSourcesAndPlacement(InteractiveGrassSettings& grass, GrassSettingsPanelState& state) {
    bool changed = false;
    std::vector<TextureCatalogTag> tags;
    tags.reserve(grass.Rules.size());
    AppendMaskTags(tags, grass);
    for (const auto& rule : grass.Rules) {
        tags.push_back(
            {rule.Target.Rgba8Hash, rule.Target.Width,
             rule.Target.Height, "GRASS"});
    }
    // Textures that are the same image as a source inherit its rule.
    for (const auto& texture :
         TextureCatalogRuntime::Instance().Snapshot()) {
        if (GrassTwinRules::Instance().Inherited(
                grass.Rules, texture.ContentHash, texture.Width,
                texture.Height)) {
            tags.push_back(
                {texture.ContentHash, texture.Width,
                 texture.Height, Tr("GRASS twin")});
        }
    }

    auto findSelectedSource = [&]() -> GrassPlacementRule* {
        const auto found = std::find_if(
            grass.Rules.begin(), grass.Rules.end(),
            [&](const auto& rule) {
                return rule.RuleId ==
                    state.SelectedSourceRuleId;
            });
        return found == grass.Rules.end() ? nullptr : &*found;
    };
    if (findSelectedSource() == nullptr &&
        !grass.Rules.empty()) {
        state.SelectedSourceRuleId =
            grass.Rules.front().RuleId;
    }

    ImGui::SeparatorText(Tr("Configured texture sources"));
    ImGui::Text(
        Tr("Active source textures: %zu"), grass.Rules.size());
    if (grass.Rules.empty()) {
        ImGui::TextDisabled(
            Tr("Add one or more observed textures below."));
    } else {
        auto* selectedSource = findSelectedSource();
        std::string selectedLabel = Tr("Select source");
        if (selectedSource != nullptr) {
            selectedLabel = TrFormat(
                "%016llX | %ux%u",
                static_cast<unsigned long long>(
                    selectedSource->Target.Rgba8Hash),
                selectedSource->Target.Width,
                selectedSource->Target.Height);
        }
        if (ImGui::BeginCombo(
                Tr("Configured source"), selectedLabel.c_str())) {
            for (const auto& rule : grass.Rules) {
                const std::string label = TrFormat(
                    "%016llX | %ux%u",
                    static_cast<unsigned long long>(
                        rule.Target.Rgba8Hash),
                    rule.Target.Width, rule.Target.Height);
                const bool selected =
                    rule.RuleId ==
                    state.SelectedSourceRuleId;
                ImGui::PushID(rule.RuleId);
                if (ImGui::Selectable(label.c_str(), selected)) {
                    state.SelectedSourceRuleId =
                        rule.RuleId;
                }
                if (selected) {
                    ImGui::SetItemDefaultFocus();
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        selectedSource = findSelectedSource();
        if (selectedSource != nullptr) {
            const uint32_t selectedRuleId =
                selectedSource->RuleId;
            if (ImGui::Button(Tr("Remove configured source"))) {
                std::erase_if(
                    grass.Rules,
                    [selectedRuleId](const auto& rule) {
                        return rule.RuleId == selectedRuleId;
                    });
                state.SelectedSourceRuleId =
                    grass.Rules.empty()
                    ? 0U
                    : grass.Rules.front().RuleId;
                state.Status = Tr("Texture removed from grass");
                changed = true;
                selectedSource = nullptr;
            }
        }
        if (selectedSource != nullptr) {
            changed |=
                DrawGrassTextureRuleControls(*selectedSource);
        }
    }

    ImGui::SeparatorText(Tr("Add from observed textures"));
    const auto catalog = DrawTextureCatalogViewer(
        state.TextureSelection, tags);
    if (catalog.SelectionChanged && catalog.Selected.has_value()) {
        state.Status = TrFormat(
            "Selected %016llX (%ux%u, format %u)",
            static_cast<unsigned long long>(
                catalog.Selected->ContentHash),
            catalog.Selected->Width, catalog.Selected->Height,
            catalog.Selected->NativeFormat);
    }
    if (!catalog.Selected.has_value()) {
        ImGui::TextDisabled(
            Tr("Select an observed texture to define a grass source."));
        return changed;
    }

    const auto& texture = *catalog.Selected;
    bool assigned =
        FindGrassTextureRule(grass, texture) != nullptr;
    const auto inherited = assigned
        ? std::nullopt
        : GrassTwinRules::Instance().Inherited(
              grass.Rules, texture.ContentHash, texture.Width,
              texture.Height);
    if (inherited.has_value()) {
        const auto source = std::find_if(
            grass.Rules.begin(), grass.Rules.end(),
            [&](const auto& rule) {
                return rule.RuleId == inherited->InheritedFrom;
            });
        if (source != grass.Rules.end()) {
            ImGui::TextWrapped(
                Tr("Same image as source %016llX | %ux%u: it grows "
                   "that source's grass, with its mask."),
                static_cast<unsigned long long>(
                    source->Target.Rgba8Hash),
                source->Target.Width, source->Target.Height);
        }
    }
    if (!assigned) {
        if (ImGui::Button(inherited.has_value()
                              ? Tr("Make it a source of its own")
                              : Tr("Add selected texture source"))) {
            changed |= AssignTextureToGrass(grass, texture);
            if (auto* source =
                    FindGrassTextureRule(grass, texture)) {
                if (inherited.has_value()) {
                    // Start from what it inherited.
                    auto own = OwnGrassRuleFromInherited(
                        *inherited, source->RuleId);
                    own.Target = source->Target;
                    *source = std::move(own);
                }
                state.SelectedSourceRuleId = source->RuleId;
            }
            state.Status = Tr("Texture assigned to grass");
        }
    } else if (ImGui::Button(Tr("Edit configured source"))) {
        const auto* source =
            FindGrassTextureRule(grass, texture);
        state.SelectedSourceRuleId =
            source != nullptr ? source->RuleId : 0U;
        state.Status = Tr("Configured source selected");
    } else {
        ImGui::TextDisabled(
            Tr("This texture is already configured as a source."));
    }
    return changed;
}

bool DrawGeneration(InteractiveGrassSettings& grass) {
    auto& generation = grass.Generation;
    bool changed = false;
    ImGui::SeparatorText(Tr("Coverage"));
    changed |= ImGui::SliderFloat(
        Tr("Blades per square metre"),
        &generation.InstancesPerSquareMeter, 0.0F,
        kMaximumGrassInstancesPerSquareMeter, "%.1f",
        ImGuiSliderFlags_Logarithmic);
    changed |= ImGui::SliderFloat(
        Tr("Minimum spacing"), &generation.MinimumSpacing,
        0.0F, 100.0F, "%.2f");

    ImGui::SeparatorText(Tr("Distribution"));
    changed |= ImGui::SliderFloat(
        Tr("Position randomness"),
        &generation.IndividualRandomness,
        0.0F, 1.0F, "%.2f");
    changed |= ImGui::SliderFloat(
        Tr("Cluster strength"), &generation.ClusterStrength,
        0.0F, 1.0F, "%.2f");
    ImGui::BeginDisabled(
        generation.ClusterStrength <= 0.0F);
    changed |= ImGui::SliderFloat(
        Tr("Cluster scale"), &generation.ClusterScale,
        10.0F, 3000.0F, Tr("%.0f world units"),
        ImGuiSliderFlags_Logarithmic);
    changed |= ImGui::SliderFloat(
        Tr("Cluster coverage"), &generation.ClusterCoverage,
        0.01F, 1.0F, "%.2f");
    ImGui::EndDisabled();
    changed |= ImGui::InputScalar(
        Tr("Distribution seed"), ImGuiDataType_U32,
        &generation.Seed);

    ImGui::SeparatorText(Tr("Blade geometry"));
    std::array<float, 2> bladeHeight{
        generation.BladeHeightMin,
        generation.BladeHeightMax};
    if (ImGui::SliderFloat2(
            Tr("Blade height range"), bladeHeight.data(),
            0.01F, 200.0F, "%.2f")) {
        generation.BladeHeightMin = bladeHeight[0];
        generation.BladeHeightMax =
            std::max(bladeHeight[0], bladeHeight[1]);
        changed = true;
    }
    std::array<float, 2> bladeWidth{
        generation.BladeWidthMin,
        generation.BladeWidthMax};
    if (ImGui::SliderFloat2(
            Tr("Blade width range"), bladeWidth.data(),
            0.01F, 50.0F, "%.2f")) {
        generation.BladeWidthMin = bladeWidth[0];
        generation.BladeWidthMax =
            std::max(bladeWidth[0], bladeWidth[1]);
        changed = true;
    }
    return changed;
}

bool DrawAppearance(InteractiveGrassSettings& grass) {
    bool changed = false;
    changed |= ImGui::ColorEdit3(
        Tr("Root color"), grass.Appearance.RootColor.data());
    changed |= ImGui::ColorEdit3(
        Tr("Tip color"), grass.Appearance.TipColor.data());
    changed |= ImGui::SliderFloat(
        Tr("Texture color blend"),
        &grass.Appearance.TextureColorInfluence,
        0.0F, 1.0F, "%.2f");
    std::array<float, 2> textureBrightness{
        grass.Appearance.TextureRootBrightness,
        grass.Appearance.TextureTipBrightness};
    if (ImGui::SliderFloat2(
            Tr("Texture brightness range"),
            textureBrightness.data(), 0.0F, 4.0F, "%.2f")) {
        grass.Appearance.TextureRootBrightness =
            textureBrightness[0];
        grass.Appearance.TextureTipBrightness =
            textureBrightness[1];
        changed = true;
    }
    changed |= ImGui::SliderFloat(
        Tr("Master height scale"),
        &grass.Appearance.HeightScale,
        0.05F, 8.0F, "%.2fx",
        ImGuiSliderFlags_Logarithmic);
    ImGui::SeparatorText(Tr("Blade shape"));
    changed |= ImGui::SliderFloat(Tr("Curvature"), &grass.Appearance.BladeCurvature,
                                   0.0F, 2.0F, "%.2f");
    changed |= ImGui::SliderFloat(Tr("Tip droop"), &grass.Appearance.BladeDroop,
                                   0.0F, 0.95F, "%.2f");
    changed |= ImGui::SliderFloat(Tr("Shape irregularity"), &grass.Appearance.ShapeVariation,
                                   0.0F, 1.0F, "%.2f");
    changed |= ImGui::SliderFloat(Tr("Blade twist"), &grass.Appearance.BladeTwistDegrees,
                                   0.0F, 180.0F, Tr("%.0f deg"));
    changed |= ImGui::Checkbox(
        Tr("Receive native lighting"),
        &grass.Appearance.ReceiveLighting);
    changed |= ImGui::Checkbox(
        Tr("Receive native fog"),
        &grass.Appearance.ReceiveFog);
    ImGui::SeparatorText(Tr("Nearby toon rim"));
    changed |= ImGui::Checkbox(Tr("Enable nearby rim"), &grass.Appearance.ToonRimEnabled);
    ImGui::BeginDisabled(!grass.Appearance.ToonRimEnabled);
    float start = grass.Appearance.ToonRimFadeStart / 100.0F;
    float end = grass.Appearance.ToonRimFadeEnd / 100.0F;
    if (ImGui::DragFloat(Tr("Rim fade start (m)"), &start, 0.1F, 0.0F, 1000.0F, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
        grass.Appearance.ToonRimFadeStart = start * 100.0F;
        grass.Appearance.ToonRimFadeEnd = std::max(grass.Appearance.ToonRimFadeEnd, start * 100.0F + 1.0F);
        end = grass.Appearance.ToonRimFadeEnd / 100.0F;
        changed = true;
    }
    if (ImGui::DragFloat(Tr("Rim fade end (m)"), &end, 0.1F, start + 0.01F, 1000.01F, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
        grass.Appearance.ToonRimFadeEnd = end * 100.0F;
        changed = true;
    }
    ImGui::EndDisabled();
    return changed;
}

bool DrawPerformance(InteractiveGrassSettings& grass) {
    bool changed = false;
    int instanceBudget =
        static_cast<int>(grass.MaxInstancesPerRoom);
    if (ImGui::SliderInt(
            Tr("Visible blade budget"), &instanceBudget,
            1000, 500000, "%d",
            ImGuiSliderFlags_Logarithmic)) {
        grass.MaxInstancesPerRoom =
            static_cast<uint32_t>(instanceBudget);
        changed = true;
    }
    changed |= ImGui::SliderFloat(
        Tr("Draw distance"), &grass.DrawDistance,
        100.0F, 50000.0F, Tr("%.0f world units"),
        ImGuiSliderFlags_Logarithmic);
    changed |= ImGui::SliderFloat(Tr("Final fade range"), &grass.DrawFadeFraction,
        0.0F, 1.0F, Tr("%.2f draw distance"));
    ImGui::SeparatorText(Tr("Density by distance"));
    changed |= ImGui::SliderFloat(Tr("Density falloff distance"), &grass.LodReferenceDistance,
        100.0F, 50000.0F, Tr("%.0f world units"), ImGuiSliderFlags_Logarithmic);
    changed |= ImGui::SliderFloat(
        Tr("Density reduction start"), &grass.LodStartFraction,
        0.0F, 1.0F, Tr("%.2f falloff distance"));
    changed |= ImGui::SliderFloat(
        Tr("Density at falloff end"), &grass.FarDensity,
        0.01F, 1.0F, "%.2f");
    changed |= ImGui::SliderFloat(Tr("Density fade softness"), &grass.DensityFadeFraction, 0.0F, 1.0F, "%.2f");
    ImGui::SeparatorText(Tr("Distant tufts"));
    changed |= ImGui::Checkbox(Tr("Distant tufts"), &grass.FarTuftsEnabled);
    changed |= ImGui::SliderFloat(Tr("Distant LOD starts"), &grass.LodEndFraction,
        grass.LodStartFraction, 1.0F, Tr("%.2f falloff distance"));
    changed |= ImGui::SliderFloat(Tr("LOD transition range"), &grass.TuftTransitionFraction,
        0.0F, 1.0F, Tr("%.2f falloff distance"));
    if (grass.FarTuftsEnabled) {
        changed |= ImGui::SliderFloat(Tr("Distant tuft quantity"), &grass.FarTuftDensity, 0.1F, 4.0F, "%.2fx");
        changed |= ImGui::SliderFloat(Tr("Distant tuft spread"), &grass.FarTuftSpread, 0.25F, 4.0F, "%.2fx");
        int tuftBlades = grass.FarTuftBladeCount;
        if (ImGui::SliderInt(Tr("Blades per distant tuft"), &tuftBlades, 2, 9)) {
            grass.FarTuftBladeCount = static_cast<uint8_t>(tuftBlades);
            changed = true;
        }
    }
    ImGui::SeparatorText(Tr("Segments by distance"));
    int bladeSegments = static_cast<int>(grass.Appearance.BladeSegments);
    if (ImGui::SliderInt(Tr("Near blade segments"), &bladeSegments,
                         kMinimumGrassBladeSegments, kMaximumGrassBladeSegments)) {
        grass.Appearance.BladeSegments = static_cast<uint8_t>(bladeSegments);
        grass.FarBladeSegments = std::min(grass.FarBladeSegments, grass.Appearance.BladeSegments);
        changed = true;
    }
    int farSegments = static_cast<int>(grass.FarBladeSegments);
    if (ImGui::SliderInt(
            Tr("Far blade segments"), &farSegments,
            kMinimumGrassBladeSegments,
            grass.Appearance.BladeSegments)) {
        grass.FarBladeSegments =
            static_cast<uint8_t>(farSegments);
        changed = true;
    }
    changed |= ImGui::SliderFloat(Tr("Segment reduction begins"), &grass.SegmentLodStartDistance,
                                   0.0F, 10000.0F, Tr("%.0f world units"));
    grass.SegmentLodEndDistance = std::max(grass.SegmentLodEndDistance, grass.SegmentLodStartDistance);
    changed |= ImGui::SliderFloat(Tr("Minimum segments reached"), &grass.SegmentLodEndDistance,
                                   grass.SegmentLodStartDistance, 10000.0F, Tr("%.0f world units"));
    changed |= ImGui::SliderFloat(Tr("Segment transition spread"), &grass.SegmentLodSoftness, 0.0F, 1.0F, "%.2f");
    ImGui::SeparatorText(Tr("Visibility"));
    changed |= ImGui::Checkbox(
        Tr("Frustum culling"), &grass.FrustumCulling);
    changed |= ImGui::SliderFloat(
        Tr("Spatial batch size"), &grass.CullingClusterSize,
        25.0F, 1500.0F, Tr("%.0f world units"),
        ImGuiSliderFlags_Logarithmic);
    if (changed) {
        grass.Quality = GrassQuality::Custom;
    }
    return changed;
}

bool DrawWind(InteractiveGrassSettings& grass) {
    bool changed = false;
    changed |= ImGui::SliderFloat(
        Tr("Direction"), &grass.WindDirectionDegrees,
        0.0F, 360.0F, Tr("%.0f deg"));
    changed |= ImGui::SliderFloat(
        Tr("Strength"), &grass.WindStrength,
        0.0F, 4.0F, "%.2f");
    changed |= ImGui::SliderFloat(
        Tr("Speed"), &grass.WindSpeed,
        0.0F, 10.0F, "%.2f");
    changed |= ImGui::SliderFloat(
        Tr("Spatial scale"), &grass.WindSpatialScale,
        0.01F, 20.0F, "%.2f",
        ImGuiSliderFlags_Logarithmic);
    changed |= ImGui::SliderFloat(
        Tr("Gust strength"), &grass.WindGustStrength,
        0.0F, 4.0F, "%.2f");
    changed |= ImGui::SliderFloat(
        Tr("Gust frequency"), &grass.WindGustFrequency,
        0.01F, 4.0F, Tr("%.2f Hz"),
        ImGuiSliderFlags_Logarithmic);
    changed |= ImGui::SliderFloat(
        Tr("Turbulence"), &grass.WindTurbulence,
        0.0F, 2.0F, "%.2f");
    changed |= ImGui::SliderFloat(
        Tr("Per-blade variation"), &grass.WindRandomness,
        0.0F, 1.0F, "%.2f");
    changed |= ImGui::SliderFloat(
        Tr("Maximum bend"), &grass.MaximumBend,
        0.05F, 2.0F, Tr("%.2f blade heights"));
    return changed;
}

bool DrawInteraction(InteractiveGrassSettings& grass) {
    const auto actors = GrassInteractionBridge::Instance().LatestActors();
    ImGui::Text(Tr("Active actor colliders: %zu"), actors.size());

    bool changed = false;
    changed |= ImGui::SliderFloat(
        Tr("Push strength"), &grass.CollisionPush,
        0.0F, 4.0F, "%.2f");
    changed |= ImGui::SliderFloat(
        Tr("Velocity response"),
        &grass.CollisionVelocityResponse,
        0.0F, 3.0F, "%.2f");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Tr("Extra bend of the trail a moving actor leaves; it recovers like the rest of the trail."));
    changed |= ImGui::SliderFloat(
        Tr("Collider radius"),
        &grass.ColliderRadiusMultiplier,
        0.1F, 5.0F, "%.2fx");
    changed |= ImGui::SliderFloat(
        Tr("Collider height"),
        &grass.ColliderHeightMultiplier,
        0.1F, 5.0F, "%.2fx");
    changed |= ImGui::SliderFloat(
        Tr("Recovery time"), &grass.RecoverySeconds,
        0.05F, 10.0F, Tr("%.2f s"));
    changed |= ImGui::SliderFloat(
        Tr("Damping"), &grass.InteractionDamping,
        0.1F, 4.0F, "%.2f");
    changed |= ImGui::SliderFloat(
        Tr("Field radius"), &grass.InteractionFieldRadius,
        100.0F, 2500.0F, Tr("%.0f world units"),
        ImGuiSliderFlags_Logarithmic);

    constexpr std::array<uint16_t, 4> fieldResolutions{
        32, 64, 128, 256};
    const char* const fieldResolutionLabels[] = {
        Tr("32 x 32"), Tr("64 x 64"), Tr("128 x 128"), Tr("256 x 256")};
    int resolutionIndex = 0;
    for (size_t index = 0;
         index < fieldResolutions.size(); ++index) {
        if (grass.InteractionFieldResolution ==
            fieldResolutions[index]) {
            resolutionIndex = static_cast<int>(index);
            break;
        }
    }
    if (ImGui::Combo(
            Tr("Field resolution"), &resolutionIndex,
            fieldResolutionLabels,
            static_cast<int>(fieldResolutions.size()))) {
        grass.InteractionFieldResolution =
            fieldResolutions[
                static_cast<size_t>(resolutionIndex)];
        changed = true;
    }
    changed |= ImGui::SliderFloat(
        Tr("Vertical floor tolerance"),
        &grass.InteractionVerticalMargin,
        0.0F, 300.0F, Tr("%.0f world units"));
    return changed;
}

void DrawRuntimeStatus() {
    const auto telemetry =
        GrassRenderTelemetry::Instance().Snapshot();
    ImGui::Text(
        Tr("Runtime: %s | visible blades: %u"),
        GrassRenderStatusName(telemetry.Status),
        telemetry.VisibleBlades);
    ImGui::TextDisabled(
        Tr("rules %zu | masks %zu | surfaces %zu/%zu | "
           "placements %zu (cache %zu/%zu hit/miss) | "
           "pending %zu | "
           "anchors %llu/%llu evaluated/total | "
           "draws %u | workers %u | upload %.1f KiB | "
           "CPU %.2f ms (place %.2f, select %.2f, copy %.2f)"),
        telemetry.ConfiguredRules, telemetry.ReadyMasks,
        telemetry.ScopedMeshes, telemetry.MatchingMeshes,
        telemetry.Placements,
        telemetry.PlacementCacheHits,
        telemetry.PlacementCacheMisses,
        telemetry.PendingPlacements,
        static_cast<unsigned long long>(
            telemetry.EvaluatedAnchors),
        static_cast<unsigned long long>(
            telemetry.ExtractedAnchors),
        telemetry.DrawCalls,
        telemetry.CullingWorkers,
        static_cast<double>(telemetry.UploadedBytes) / 1024.0,
        telemetry.CpuMilliseconds,
        telemetry.PlacementMilliseconds,
        telemetry.SelectionMilliseconds,
        telemetry.UploadMilliseconds);
}

} // namespace

bool DrawGrassSettingsPanel(
    InteractiveGrassSettings& grass,
    InteractiveGrassSettings& savedPreset,
    GrassSettingsPanelState& state) {
    bool changed = false;
    if (ImGui::Button(Tr("Save current preset"))) {
        savedPreset = grass;
        state.Status = Tr("Grass preset saved");
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Reset to saved preset"))) {
        grass = savedPreset;
        state.Status = Tr("Saved grass preset restored");
        changed = true;
    }

    const char* const qualities[] = {
        Tr("Off"), Tr("Low"), Tr("Medium"), Tr("High"), Tr("Custom")};
    GrassQuality quality = grass.Quality;
    if (EnumCombo(Tr("Quality"), quality, qualities)) {
        ApplyGrassQualityPreset(grass, quality);
        changed = true;
    }
    if (ImGui::TreeNode(Tr("Grass status"))) {
        DrawRuntimeStatus();
        ImGui::TreePop();
    }
    if (!state.Status.empty()) {
        ImGui::TextWrapped("%s", state.Status.c_str());
    }

    if (ImGui::BeginTabBar("##GrassFeatureTabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
        if (ImGui::BeginTabItem(Tr("Sources"))) {
            ImGui::BeginChild(Tr("Sources"));
            changed |= DrawSourcesAndPlacement(grass, state);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Masks"))) {
            ImGui::BeginChild(Tr("Masks"));
            changed |= DrawMasks(grass, state);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Generation"))) {
            ImGui::BeginChild(Tr("Generation"));
            changed |= DrawGeneration(grass);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Appearance"))) {
            ImGui::BeginChild(Tr("Appearance"));
            changed |= DrawAppearance(grass);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Performance"))) {
            ImGui::BeginChild(Tr("Performance"));
            changed |= DrawPerformance(grass);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Wind"))) {
            ImGui::BeginChild(Tr("Wind"));
            changed |= DrawWind(grass);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Interaction"))) {
            ImGui::BeginChild(Tr("Interaction"));
            changed |= DrawInteraction(grass);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    return changed;
}

} // namespace Fast::Oot3d
