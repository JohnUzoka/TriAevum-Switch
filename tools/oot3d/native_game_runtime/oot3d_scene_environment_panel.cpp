#include "oot3d_key_hint.h"
#include "fast/backends/gfx_deko3d.h"
#include "fast/oot3d/graphics_settings_runtime.h"
#include "fast/oot3d/settings_panel_widgets.h"
#include "oot3d_scene_environment.h"
#include "fast/oot3d/ui_i18n.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <imgui.h>
#include <string>

namespace Oot3dNativeGame {
namespace {
using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;
class EnvironmentPanel final : public Fast::Oot3d::GraphicsSettingsPanelTab {
public:
  explicit EnvironmentPanel(std::shared_ptr<SceneEnvironmentRuntime> runtime)
      : mRuntime(std::move(runtime)) {}
  // A section of Lighting > Lights & Shadows, above the shadow settings.
  const char *Label() const noexcept override { return Tr("Scene lights"); }
  const char *Group() const noexcept override {
    return Fast::Oot3d::kLightingSettingsGroup;
  }
  void EndPreview() override { mRuntime->EndPreview(); }
  void Draw() override {
    ImGui::SeparatorText(Tr("Scene lights"));
    auto state = mRuntime->Snapshot();
    if (!state.SceneId) {
      ImGui::TextWrapped(Tr("No native gameplay scene is available. Environment overrides are inactive."));
      return;
    }
    ImGui::Text(Tr("Native scene: 0x%04X (all rooms)"), unsigned(*state.SceneId));
    ImGui::Text(Tr("Group: %s"), state.Group ? EnvironmentGroupLabel(*state.Group) : Tr("Unknown (no group standard)"));
    ImGui::Text(Tr("Day source: %s"), EnvironmentSourceLabel(state.Sources[0]));
    if (state.TimeDriven) ImGui::Text(Tr("Night source: %s"), EnvironmentSourceLabel(state.Sources[1]));
    // Keep confirmation IDs outside the tab scope: a native scene change can
    // select Day while a Night action is awaiting confirmation.
    DrawGroupActions(state);
    if (!state.TimeDriven) {
      ImGui::TextWrapped(Tr("Fixed scene lighting: one profile applies at every time."));
      DrawProfile(state);
      mLastScene.reset();
      return;
    }
    if (mLastScene != state.SceneId) { mRequestedTab = state.EditingNight; mLastScene = state.SceneId; }
    if (state.EditingNight != mLastEditingNight) mRequestedTab = state.EditingNight;
    DrawDayNight(state);
    state = mRuntime->Snapshot();
    if (ImGui::BeginTabBar("##SceneEnvironmentProfiles")) {
      for (bool night : {false, true}) {
        ImGuiTabItemFlags flags = state.DirtyTabs[night ? 1 : 0] ? ImGuiTabItemFlags_UnsavedDocument : ImGuiTabItemFlags_None;
        if (mRequestedTab && *mRequestedTab == night) flags |= ImGuiTabItemFlags_SetSelected;
        ImGui::BeginDisabled(night && !state.NightProfileExists);
        if (ImGui::BeginTabItem(night ? Tr("Night") : Tr("Day"), nullptr, flags)) {
          if (mRuntime->SelectTab(night)) DrawProfile(mRuntime->Snapshot());
          ImGui::EndTabItem();
        }
        ImGui::EndDisabled();
      }
      ImGui::EndTabBar();
    }
    mRequestedTab.reset();
    mLastEditingNight = mRuntime->Snapshot().EditingNight;
  }
private:
  void DrawProfile(const SceneEnvironmentSnapshot& state) {
    ImGui::Text(Tr("Profile source: %s"), EnvironmentSourceLabel(state.Sources[state.EditingNight ? 1 : 0]));
    if (!state.SourcePaths[state.EditingNight ? 1 : 0].empty())
      ImGui::TextWrapped(Tr("Source file: %s"), state.SourcePaths[state.EditingNight ? 1 : 0].string().c_str());
    ImGui::TextWrapped(Tr("Save writes %s for this scene only."), state.Path.filename().string().c_str());
    auto value = state.Profile;
    auto &graphics = Fast::Oot3d::GraphicsSettingsRuntime::Instance();
    const auto settings = graphics.Snapshot();
    const bool supported =
        graphics.Capabilities()
            .Get(Fast::Oot3d::GraphicsCapability::NativeSurfaceLighting)
            .Available;
    ImGui::BeginDisabled(!supported && !value.Enabled);
    bool changed = ImGui::Checkbox(Tr("Use scene environment"), &value.Enabled);
    ImGui::EndDisabled();
    // The Switch renderer (deko3d) draws a trimmed per-pixel model: what it
    // leaves out is marked below instead of silently ignored.
    const bool deko3d = Fast::Deko3dRendererSelected();
    if (!Fast::Oot3d::SceneEnvironmentActive(supported, settings, graphics.NativePresentationOverrideActive()))
      ImGui::TextWrapped(deko3d
          ? Tr("Inactive: choose Per-pixel (the Modern lighting model) in Video > Lighting.")
          : TrFormat("Inactive: needs the Modern lighting model, %s off and a supported renderer.",
                     Tr(TRIAEVUM_KEY_HINT("native override", "F2 native override"))).c_str());
    if (deko3d)
      ImGui::TextWrapped(Tr("Switch renderer, for frame time: per-pixel lights surfaces that write depth; "
                            "see-through ones that don't (water, glass, smoke, effects) and draws whose native program "
                            "spills keep native lighting."));
    ImGui::BeginDisabled(!value.Enabled || !supported);
    changed |= ImGui::Checkbox(Tr("Preserve scene brightness"), &value.PreserveSceneBrightness);
    ImGui::TextWrapped(Tr(
        "Keep the native ambient reference and authored unlit color when native lights are off. "
        "Added lights still add illumination; this is not automatic exposure."));
    changed |= ImGui::ColorEdit3(Tr("Ambient color"), value.AmbientColor.data(),
                                 ImGuiColorEditFlags_Float);
    changed |=
        ImGui::SliderFloat(Tr("Ambient intensity"), &value.AmbientIntensity, 0.0F,
                           2.0F, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::TextWrapped(
        Tr("Ambient is uniform, without direction. Colors are linear RGB."));
    changed |= ImGui::SliderFloat(Tr("Native scene direct contribution"),
                                  &value.NativeDirectStrength, 0.0F, 2.0F,
                                  "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    changed |= ImGui::SliderFloat(Tr("Native local contribution"),
                                  &value.NativeLocalStrength, 0.0F, 2.0F,
                                  "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    ImGui::TextWrapped(Tr(
        "Scene direct uses the game's two environment directions on world and actors. "
        "Local keeps other native per-draw lights separate. Neither controls the added key/fill or fairy lights."));
    ImGui::BeginDisabled(value.PreserveSceneBrightness);
    changed |= ImGui::SliderFloat(Tr("Native ambient contribution"),
                                  &value.NativeAmbientStrength, 0.0F, 2.0F,
                                  "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    ImGui::EndDisabled();
    changed |=
        ImGui::SliderFloat(Tr("Native fog contribution"), &value.FogStrength, 0.0F,
                           1.0F, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SeparatorText(Tr("Rim light"));
    changed |= ImGui::Checkbox(Tr("Enable rim light"), &value.Rim.Enabled);
    ImGui::BeginDisabled(!value.Rim.Enabled);
    int rimSource = static_cast<int>(value.Rim.Source);
    const char *const rimSourceLabels[] = {Tr("Independent"), Tr("Scene lights")};
    if (ImGui::Combo(Tr("Rim source"), &rimSource, rimSourceLabels, IM_ARRAYSIZE(rimSourceLabels))) {
      value.Rim.Source = static_cast<Fast::Renderer3ds::PicaRimLightSource>(rimSource);
      changed = true;
    }
    changed |= ImGui::SliderFloat(Tr("Rim intensity"), &value.Rim.Intensity, 0.0F,
                                  Fast::Renderer3ds::kMaximumPicaRimIntensity, "%.2fx",
                                  ImGuiSliderFlags_AlwaysClamp);
    changed |= ImGui::SliderFloat(Tr("Rim sharpness"), &value.Rim.Sharpness, 1.0F, 16.0F, "%.1f",
                                  ImGuiSliderFlags_AlwaysClamp);
    ImGui::BeginDisabled(value.Rim.Source != Fast::Renderer3ds::PicaRimLightSource::Independent);
    changed |= ImGui::ColorEdit3(Tr("Rim color"), value.Rim.Color.data(), ImGuiColorEditFlags_Float);
    changed |= ImGui::SliderFloat(Tr("Rim azimuth"), &value.Rim.Azimuth, -180.0F, 180.0F, Tr("%.0f deg"),
                                  ImGuiSliderFlags_AlwaysClamp);
    changed |= ImGui::SliderFloat(Tr("Rim coverage"), &value.Rim.Coverage, 0.0F, 1.0F, "%.2f",
                                  ImGuiSliderFlags_AlwaysClamp);
    ImGui::EndDisabled();
    int rimScope = static_cast<int>(value.Rim.Scope);
    const char *const rimScopeLabels[] = {Tr("Actors"), Tr("Actors and world")};
    if (ImGui::Combo(Tr("Rim scope"), &rimScope, rimScopeLabels, IM_ARRAYSIZE(rimScopeLabels))) {
      value.Rim.Scope = static_cast<Fast::Renderer3ds::PicaRimLightScope>(rimScope);
      changed = true;
    }
    ImGui::EndDisabled();
    ImGui::TextWrapped(Tr("Independent is a camera-relative edge light, unchanged by scene lights or shadows. "
                          "Azimuth: 0 top, 90 right, -90 left, 180 bottom. Coverage: 0 directional, 1 whole silhouette. "
                          "Scene lights uses the existing lights and their shadows. Sharpness narrows the edge. "
                          "Opaque surfaces only."));
    ImGui::TextUnformatted(Tr("Additional environment lights"));
    if (ImGui::BeginTabBar(Tr("Scene lights"))) {
      const char *labels[] = {Tr("Key light"), Tr("Fill light")};
      for (size_t i = 0; i < value.Lights.size(); ++i) {
        if (!ImGui::BeginTabItem(labels[i]))
          continue;
        auto &light = value.Lights[i];
        ImGui::PushID(static_cast<int>(i));
        changed |= ImGui::ColorEdit3(Tr("Light color"), light.Color.data(),
                                     ImGuiColorEditFlags_Float);
        changed |=
            ImGui::SliderFloat(Tr("Light intensity"), &light.Intensity, 0.0F, 4.0F,
                               "%.2f", ImGuiSliderFlags_AlwaysClamp);
        using KeyDirection = Fast::Renderer3ds::PicaEnvironmentKeyDirection;
        const bool scene = i == 0 && value.KeyDirection != KeyDirection::Authored;
        if (i == 0) {
          const char *directions[] = {Tr("Manual"), Tr("Main scene light"),
                                      Tr("Ambient light orientation")};
          int direction = static_cast<int>(value.KeyDirection);
          if (ImGui::Combo(Tr("Key light direction"), &direction, directions,
                           IM_ARRAYSIZE(directions))) {
            value.KeyDirection = static_cast<KeyDirection>(direction);
            changed = true;
          }
          if (value.KeyDirection == KeyDirection::SceneMain) {
            changed |= ImGui::SliderFloat(Tr("Azimuth offset"), &value.KeyAzimuthOffset,
                                          -180.0F, 180.0F, Tr("%.1f deg"),
                                          ImGuiSliderFlags_AlwaysClamp);
            changed |= ImGui::SliderFloat(Tr("Elevation offset"), &value.KeyElevationOffset,
                                          -90.0F, 90.0F, Tr("%.1f deg"),
                                          ImGuiSliderFlags_AlwaysClamp);
          }
          ImGui::TextWrapped(
              value.KeyDirection == KeyDirection::SceneMain
                  ? Tr("Follows the scene's main light (the strongest environment light "
                       "above the horizon, the sun or the moon outdoors), turned by a "
                       "fixed offset. It also takes that light's colour and brightness: "
                       "the colour above tints it and the intensity scales it (white "
                       "and 1 give the game's own light).")
              : value.KeyDirection == KeyDirection::SceneAmbient
                  ? Tr("Follows the axis of the scene's other environment light, always "
                       "pointing to the main light's side, with the main light's colour "
                       "and brightness, tinted and scaled as above.")
                  : Tr("Uses the azimuth and elevation below."));
        }
        changed |=
            ImGui::SliderFloat(scene ? Tr("Fallback azimuth") : Tr("Azimuth"),
                               &light.Azimuth, -180.0F, 180.0F,
                               Tr("%.1f deg"), ImGuiSliderFlags_AlwaysClamp);
        changed |=
            ImGui::SliderFloat(scene ? Tr("Fallback elevation") : Tr("Elevation"),
                               &light.Elevation, -90.0F, 90.0F,
                               Tr("%.1f deg"), ImGuiSliderFlags_AlwaysClamp);
        if (scene)
          ImGui::TextWrapped(Tr("The fallback direction applies while the scene has "
                                "no environment light."));
        ImGui::TextWrapped(
            i == 0 ? Tr("Key light casts directional shadows when they are enabled "
                        "below. It lights actors and static world surfaces.")
                   : Tr("Fill light is unshadowed."));
        ImGui::PopID();
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }
    ImGui::TextWrapped(Tr("Direction points toward the source: azimuth 0 = +Z, 90 "
                          "= +X; elevation 90 = overhead. Painted texture "
                          "lighting remains in the albedo."));
    ImGui::EndDisabled();
    ImGui::SeparatorText(Tr("Dynamic scene point lights"));
    ImGui::TextWrapped(Tr("Replace Navi and fairy vertex-light contributions with spatial scene lights, and light "
                          "the flames the game only draws (torches, fire objects). Architecture lights the room "
                          "torches, lava, windows, light shafts and glows of the room geometry, in the rooms the "
                          "game has loaded. Native positions, colors and ranges are retained. These controls are independent of Use scene environment and affect "
                          "only the Modern lighting model."));
    const char *pointLabels[] = {Tr("Navi point lights"), Tr("Fairy point lights"), Tr("Flame point lights"),
                                 Tr("Architecture point lights")};
    const char *pointNames[] = {Tr("Navi"), Tr("Fairy"), Tr("Flame"), Tr("Architecture")};
    static_assert(std::size(pointLabels) == Fast::Renderer3ds::kPicaScenePointLightGroups);
    if (deko3d)
      ImGui::TextWrapped(Tr("Switch renderer: at most 4 point lights light a surface, the first ones the game selects."));
    for (size_t i = 0; i < value.PointLights.size(); ++i) {
      auto &light = value.PointLights[i];
      ImGui::PushID(pointLabels[i]);
      ImGui::BeginDisabled(!supported && !light.Enabled);
      changed |= ImGui::Checkbox(pointLabels[i], &light.Enabled);
      ImGui::EndDisabled();
      ImGui::BeginDisabled(!supported || !light.Enabled);
      const char *const name = pointNames[i];
      const std::string intensityLabel = TrFormat("%s intensity", name);
      const std::string radiusLabel = TrFormat("%s radius scale", name);
      const std::string tintLabel = TrFormat("%s color tint", name);
      changed |= ImGui::SliderFloat(intensityLabel.c_str(), &light.Intensity, 0.0F, 8.0F, "%.2fx",
                                    ImGuiSliderFlags_AlwaysClamp);
      changed |= ImGui::SliderFloat(radiusLabel.c_str(), &light.RadiusScale, 0.1F, 8.0F, "%.2fx",
                                    ImGuiSliderFlags_AlwaysClamp);
      changed |= ImGui::ColorEdit3(tintLabel.c_str(), light.ColorTint.data(),
                                   ImGuiColorEditFlags_Float);
      ImGui::EndDisabled();
      ImGui::PopID();
    }
    ImGui::BeginDisabled(!value.Enabled || !supported || deko3d);
    changed |= DrawPlacedLights(value, state);
    ImGui::EndDisabled();
    if (deko3d)
      ImGui::TextWrapped(Tr("Unavailable on the Switch renderer: placed lights are kept in the profile but not drawn."));
    ImGui::SeparatorText(Tr("Shadows"));
    if (deko3d)
      ImGui::TextWrapped(Tr("Unavailable on the Switch renderer: it draws no directional or point shadows."));
    ImGui::BeginDisabled(!supported || deko3d);
    int faces = static_cast<int>(value.CasterFaces);
    const char *const casterFaceLabels[] = {Tr("Native"), Tr("Both faces"), Tr("Interior sun / offline")};
    if (ImGui::Combo(Tr("Shadow caster faces"), &faces, casterFaceLabels, IM_ARRAYSIZE(casterFaceLabels))) {
      value.CasterFaces = static_cast<Fast::Renderer3ds::ShadowCasterFaces>(faces);
      changed = true;
    }
    ImGui::EndDisabled();
    ImGui::TextWrapped(Tr("Native uses the title's face culling. Both faces closes one-sided gaps. "
                          "Interior sun uses offline room data to admit the key light into authored interiors. Inner roofs, "
                          "walls and foliage still cast. Rooms use both faces while their local cache is prepared."));
    if (changed)
      mRuntime->Preview(value, state.Revision);
    if (ImGui::Button(!state.TimeDriven ? Tr("Save profile") : state.EditingNight ? Tr("Save night") : Tr("Save day")))
      mRuntime->Save();
    ImGui::SameLine();
    if (ImGui::Button(!state.TimeDriven ? Tr("Revert profile") : state.EditingNight ? Tr("Revert night") : Tr("Revert day")))
      mRuntime->Reload();
    if (ImGui::Button(Tr("Use native environment"))) {
      value.Enabled = false;
      mRuntime->Preview(value, state.Revision);
    }
    const auto status = mRuntime->Snapshot();
    if (!status.Error.empty())
      ImGui::TextWrapped(Tr("Environment error: %s"), status.Error.c_str());
    if (status.Dirty)
      ImGui::TextWrapped(Tr("Unsaved changes in this tab. Time changes keep both drafts; save before leaving this scene."));
    else
      ImGui::TextUnformatted(
          status.FileExists ? Tr("Scene profile saved.")
                            : Tr("Using a fallback. Save creates this scene's own profile."));
  }

private:
  uint64_t mGroupActionRevision = 0;
  void DrawGroupActions(const SceneEnvironmentSnapshot& state) {
    ImGui::TextWrapped(Tr("Day: scene's own > group standard > base. Night: scene's own > group standard > day result. "
                          "A scene with its own day profile can still inherit the group's night standard."));
    ImGui::BeginDisabled(!state.Group);
    if (ImGui::Button(Tr("Save as group standard"))) {
      mGroupActionRevision = state.Revision;
      ImGui::OpenPopup(Tr("Save group standard?"));
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Use group standard"))) {
      mGroupActionRevision = state.Revision;
      ImGui::OpenPopup(Tr("Use group standard?"));
    }
    ImGui::EndDisabled();
    for (bool save : {true, false}) {
      const char *const popupTitle = save ? Tr("Save group standard?") : Tr("Use group standard?");
      if (ImGui::IsPopupOpen(popupTitle))
        ImGui::SetNextWindowSize(ImVec2(560, 0), ImGuiCond_Appearing);
      if (!ImGui::BeginPopupModal(popupTitle, nullptr,
                                 ImGuiWindowFlags_AlwaysAutoResize)) continue;
      ImGui::Text(Tr("Group: %s; slot: %s"), state.Group ? EnvironmentGroupLabel(*state.Group) : Tr("Unknown"),
                    state.EditingNight ? Tr("Night") : Tr("Day"));
      ImGui::TextWrapped(save
          ? Tr("Replace this group's standard with the current draft? Every scene inheriting this slot uses the new values. Scene-owned files keep precedence.")
          : Tr("Delete this scene's own file for this tab and discard its custom values and unsaved edits? The group standard applies; if absent, day uses base and night uses the day result."));
      const bool stale = state.Revision != mGroupActionRevision;
      if (stale) ImGui::TextWrapped(Tr("The scene or profile changed. Cancel and reopen this action."));
      ImGui::BeginDisabled(stale || !state.Group);
      if (ImGui::Button(save ? Tr("Save standard") : Tr("Use standard"))) {
        if (save) mRuntime->SaveAsGroupStandard(); else mRuntime->UseGroupStandard();
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndDisabled();
      ImGui::SameLine();
      if (ImGui::Button(Tr("Cancel"))) ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
  }
  // Lights placed in the scene: added where Link is, then moved, turned and
  // shaped with the controls of their type.
  bool DrawPlacedLights(SceneEnvironmentProfile &value, const SceneEnvironmentSnapshot &state) {
    ImGui::SeparatorText(Tr("Placed lights"));
    ImGui::TextWrapped(Tr("Lights of this scene's profile (day or night). New lights start where Link "
                          "is; save the scene environment to keep them."));
    ImGui::Checkbox(Tr("Show light gizmos"), &mShowGizmos);
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip(Tr("While this editor is open (and with the free camera): every light's shape in "
                           "its colour, and through the selected light its move axes (X red, Y green, Z "
                           "blue) and turn axes (yaw about Y, pitch orange, roll cyan) across the scene. "
                           "Parts behind surfaces are dashed, so an axis shows where it meets them."));
    bool changed = false;
    auto &lights = value.PlacedLights;
    ImGui::BeginDisabled(lights.size() >= kMaximumPlacedLights);
    if (ImGui::Button(Tr("Add light at Link"))) {
      PlacedLight light;
      for (const auto &existing : lights)
        light.Id = std::max(light.Id, existing.Id);
      ++light.Id;
      light.Name = TrFormat("Light %u", static_cast<unsigned>(light.Id));
      if (state.Player) {
        // At head height, facing where Link faces, tilted down.
        light.Position = state.Player->Position;
        light.Position[1] += kPlacedLightHeadHeight;
        light.Rotation = {state.Player->Yaw, -30.0F, 0.0F};
      }
      lights.push_back(light);
      mSelectedLight = light.Id;
      changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("%zu / %zu", lights.size(), kMaximumPlacedLights);
    if (!state.Player)
      ImGui::TextWrapped(Tr("Link's position is not available: new lights start at the scene origin."));
    if (lights.empty())
      return changed;
    if (std::none_of(lights.begin(), lights.end(), [&](const auto &light) { return light.Id == mSelectedLight; }))
      mSelectedLight = lights.front().Id;
    if (ImGui::BeginListBox("##PlacedLights",
                            ImVec2(-FLT_MIN, ImGui::GetTextLineHeightWithSpacing() *
                                                 static_cast<float>(std::min<size_t>(lights.size(), 6U) + 0.25F)))) {
      for (const auto &light : lights) {
        ImGui::PushID(static_cast<int>(light.Id));
        const std::string label = light.Name + " (" + Tr(kTypeNames[static_cast<size_t>(light.Type)]) + ")" +
                                  (light.Visible ? "" : Tr(", hidden"));
        if (ImGui::Selectable(label.c_str(), light.Id == mSelectedLight))
          mSelectedLight = light.Id;
        ImGui::PopID();
      }
      ImGui::EndListBox();
    }
    mRuntime->EditLightGizmo(mSelectedLight, mShowGizmos);
    const auto selected = std::find_if(lights.begin(), lights.end(),
                                       [&](const auto &light) { return light.Id == mSelectedLight; });
    auto &light = *selected;
    ImGui::PushID(Tr("PlacedLight"));
    char name[65]{};
    std::snprintf(name, sizeof(name), "%s", light.Name.c_str());
    if (ImGui::InputText(Tr("Light name"), name, sizeof(name))) {
      light.Name = name;
      changed = true;
    }
    const char *typeNames[std::size(kTypeNames)];
    for (std::size_t i = 0; i < std::size(kTypeNames); ++i)
      typeNames[i] = Tr(kTypeNames[i]);
    int type = static_cast<int>(light.Type);
    if (ImGui::Combo(Tr("Light type"), &type, typeNames, IM_ARRAYSIZE(typeNames))) {
      light.Type = static_cast<PlacedLightType>(type);
      changed = true;
    }
    ImGui::TextWrapped("%s", Tr(kTypeHelp[static_cast<size_t>(light.Type)]));
    changed |= ImGui::Checkbox(Tr("Light visible"), &light.Visible);
    changed |= ImGui::ColorEdit3(Tr("Placed light color"), light.Color.data(), ImGuiColorEditFlags_Float);
    changed |= ImGui::SliderFloat(Tr("Placed light intensity"), &light.Intensity, 0.0F, 16.0F, "%.2f",
                                  ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
    const bool sun = light.Type == PlacedLightType::Sun;
    if (!sun) {
      changed |= ImGui::DragFloat3(Tr("Position"), light.Position.data(), 1.0F, -100000.0F, 100000.0F, "%.1f",
                                   ImGuiSliderFlags_AlwaysClamp);
      ImGui::BeginDisabled(!state.Player);
      if (ImGui::Button(Tr("Move to Link")) && state.Player) {
        light.Position = state.Player->Position;
        light.Position[1] += kPlacedLightHeadHeight;
        changed = true;
      }
      ImGui::EndDisabled();
    }
    // Direction: the sun's light, the spot's beam, the surface's face.
    if (light.Type == PlacedLightType::Sun || light.Type == PlacedLightType::Spot ||
        light.Type == PlacedLightType::Surface) {
      changed |= ImGui::SliderFloat(Tr("Yaw"), &light.Rotation[0], -180.0F, 180.0F, Tr("%.1f deg"),
                                    ImGuiSliderFlags_AlwaysClamp);
      changed |= ImGui::SliderFloat(Tr("Pitch"), &light.Rotation[1], -90.0F, 90.0F, Tr("%.1f deg"),
                                    ImGuiSliderFlags_AlwaysClamp);
      if (light.Type == PlacedLightType::Surface)
        changed |= ImGui::SliderFloat(Tr("Roll"), &light.Rotation[2], -180.0F, 180.0F, Tr("%.1f deg"),
                                      ImGuiSliderFlags_AlwaysClamp);
      ImGui::BeginDisabled(!state.Player);
      if (ImGui::Button(Tr("Face Link's direction")) && state.Player) {
        light.Rotation[0] = state.Player->Yaw;
        changed = true;
      }
      ImGui::EndDisabled();
      ImGui::TextWrapped(Tr("Yaw 0 faces +Z, 90 faces +X; pitch 90 points up, -90 down."));
    }
    ImGui::BeginDisabled(sun);
    bool shadows = light.CastShadows && !sun;
    if (ImGui::Checkbox(Tr("Cast shadows"), &shadows)) {
      light.CastShadows = shadows;
      changed = true;
    }
    ImGui::EndDisabled();
    if (sun)
      ImGui::TextWrapped(Tr("Sun lights do not cast shadows; the key light keeps the directional shadows."));
    else
      ImGui::TextWrapped(light.Type == PlacedLightType::Surface
                             ? Tr("Uses a point-shadow cube map at the surface's centre (Point shadows: Cube "
                                  "maps), shared with Navi and the fairies; a large surface's shadows are "
                                  "approximate.")
                             : Tr("Uses a point-shadow cube map at the light (Point shadows: Cube maps), "
                                  "shared with Navi and the fairies."));
    switch (light.Type) {
    case PlacedLightType::Point:
    case PlacedLightType::Omni:
      changed |= ImGui::SliderFloat(Tr("Reach"), &light.Radius, 1.0F, 5000.0F, "%.0f",
                                    ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
      break;
    case PlacedLightType::Spot:
      changed |= ImGui::SliderFloat(Tr("Reach"), &light.Radius, 1.0F, 5000.0F, "%.0f",
                                    ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
      changed |= ImGui::SliderFloat(Tr("Beam angle"), &light.BeamAngle, 1.0F, 179.0F, Tr("%.1f deg"),
                                    ImGuiSliderFlags_AlwaysClamp);
      changed |= ImGui::SliderFloat(Tr("Beam softness"), &light.BeamSoftness, 0.0F, 1.0F, "%.2f",
                                    ImGuiSliderFlags_AlwaysClamp);
      break;
    case PlacedLightType::Surface: {
      const char *shapes[] = {Tr("Rectangle"), Tr("Disc")};
      int shape = static_cast<int>(light.Shape);
      if (ImGui::Combo(Tr("Surface shape"), &shape, shapes, IM_ARRAYSIZE(shapes))) {
        light.Shape = static_cast<PlacedLightShape>(shape);
        changed = true;
      }
      if (light.Shape == PlacedLightShape::Rectangle) {
        changed |= ImGui::SliderFloat(Tr("Surface width"), &light.Width, 1.0F, 5000.0F, "%.0f",
                                      ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
        changed |= ImGui::SliderFloat(Tr("Surface height"), &light.Height, 1.0F, 5000.0F, "%.0f",
                                      ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
      } else {
        changed |= ImGui::SliderFloat(Tr("Surface radius"), &light.Radius, 1.0F, 5000.0F, "%.0f",
                                      ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
      }
      changed |= ImGui::Checkbox(Tr("Emit from both sides"), &light.TwoSided);
      changed |= ImGui::SliderFloat(Tr("Surface spread"), &light.Spread, 1.0F, 180.0F, Tr("%.0f deg"),
                                    ImGuiSliderFlags_AlwaysClamp);
      ImGui::TextWrapped(Tr("180 is a diffuse surface. Less straightens its light along its axis: a sharper "
                            "footprint of its shape, as bright under it."));
      changed |= ImGui::SliderFloat(Tr("Surface reach"), &light.Range, 1.0F, 5000.0F, "%.0f",
                                    ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
      break;
    }
    case PlacedLightType::Sun:
      break;
    }
    ImGui::BeginDisabled(lights.size() >= kMaximumPlacedLights);
    if (ImGui::Button(Tr("Duplicate light"))) {
      auto copy = light;
      for (const auto &existing : lights)
        copy.Id = std::max(copy.Id, existing.Id);
      ++copy.Id;
      copy.Name = TrFormat("%s copy", light.Name.c_str());
      if (copy.Name.size() > 64U)
        copy.Name.resize(64U);
      mSelectedLight = copy.Id;
      lights.push_back(copy);
      changed = true;
      ImGui::EndDisabled();
      ImGui::PopID();
      return changed;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(Tr("Delete light"))) {
      lights.erase(selected);
      changed = true;
    }
    ImGui::PopID();
    return changed;
  }
  static constexpr const char *kTypeNames[] = {"Sun", "Spot", "Point", "Surface", "Omni"};
  static constexpr const char *kTypeHelp[] = {
      "Parallel light along its direction, everywhere in the scene, without falloff.",
      "A cone from its position: inverse-square falloff (intensity 1 is its colour at 100 "
      "units), cut at the reach.",
      "Inverse-square falloff from its position (intensity 1 is its colour at 100 units), cut "
      "smoothly at the reach.",
      "An emitting rectangle or disc facing its direction (both faces when two-sided): bright "
      "close to it, fading with distance, cut at the reach.",
      "Soft falloff to zero at the reach, like Navi and the fairies: easy to dose."};
  // World units above Link's feet where a new light starts.
  static constexpr float kPlacedLightHeadHeight = 50.0F;
  uint32_t mSelectedLight = 0;
  bool mShowGizmos = true;
  std::optional<bool> mRequestedTab;
  std::optional<uint16_t> mLastScene;
  bool mLastEditingNight = false;
  void DrawDayNight(const SceneEnvironmentSnapshot& state) {
    if (!state.NightError.empty()) ImGui::TextWrapped(Tr("Night profile: %s"), state.NightError.c_str());
    int preview = static_cast<int>(state.PreviewMode);
    const char *previewName = preview == 0 ? Tr("Auto") : preview == 1 ? Tr("Force day") : Tr("Force night");
    if (ImGui::BeginCombo(Tr("Preview"), previewName)) {
      const char* names[] = {Tr("Auto"), Tr("Force day"), Tr("Force night")};
      for (int i = 0; i < 3; ++i) {
        ImGui::BeginDisabled(i == 2 && !state.NightProfileExists);
        if (ImGui::Selectable(names[i], preview == i))
          mRuntime->SetPreviewMode(static_cast<SceneEnvironmentPreview>(i));
        ImGui::EndDisabled();
      }
      ImGui::EndCombo();
    }
    const auto applied = mRuntime->Snapshot();
    ImGui::Text(Tr("Applied: day %.0f%% / night %.0f%%"), (1 - applied.AppliedNightWeight) * 100,
                 applied.AppliedNightWeight * 100);
    if (applied.ForcedWeight) ImGui::TextUnformatted(Tr("Lab weight override active (process environment)."));
    ImGui::TextWrapped(Tr(TRIAEVUM_KEY_HINT("Edit either tab at any time. Auto follows native dawn and dusk; forced preview ends when the menu closes.",
                                            "Edit either tab at any time. Auto follows native dawn and dusk; forced preview ends on F2 or closing F1.")));
    if (!state.NightProfileExists) {
      ImGui::TextWrapped(Tr("Day applies at all times until a night profile is created."));
      if (ImGui::Button(Tr("Create night (from day)")) && mRuntime->CreateNightProfile()) mRequestedTab = true;
      return;
    }
    if (ImGui::Button(Tr("Copy day -> night"))) ImGui::OpenPopup(Tr("Copy day to night?"));
    if (ImGui::BeginPopupModal(Tr("Copy day to night?"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      ImGui::TextUnformatted(Tr("Replace the night draft with the day draft? Save night to keep the copy."));
      if (ImGui::Button(Tr("Copy"))) {
        if (mRuntime->CopyDayToNight()) mRequestedTab = true;
        ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine();
      if (ImGui::Button(Tr("Cancel"))) ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(state.Sources[1] != SceneEnvironmentSource::Scene);
    if (ImGui::Button(Tr("Remove night"))) ImGui::OpenPopup(Tr("Remove night profile?"));
    ImGui::EndDisabled();
    if (ImGui::BeginPopupModal(Tr("Remove night profile?"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 480);
      ImGui::TextWrapped(Tr("Delete the scene night file and discard its unsaved edits? The group night standard applies when present; otherwise the day result applies."));
      ImGui::PopTextWrapPos();
      if (ImGui::Button(Tr("Remove"))) {
        if (mRuntime->RemoveNightProfile()) mRequestedTab = false;
        ImGui::CloseCurrentPopup();
      }
      ImGui::SameLine();
      if (ImGui::Button(Tr("Cancel"))) ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
  }
  std::shared_ptr<SceneEnvironmentRuntime> mRuntime;
};
} // namespace
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateSceneEnvironmentPanel(std::shared_ptr<SceneEnvironmentRuntime> runtime) {
  return std::make_shared<EnvironmentPanel>(std::move(runtime));
}
} // namespace Oot3dNativeGame
