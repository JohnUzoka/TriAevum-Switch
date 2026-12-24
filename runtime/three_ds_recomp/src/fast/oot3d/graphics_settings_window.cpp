#include "fast/oot3d/graphics_settings_window.h"
#include "fast/oot3d/grass_scene_bridge.h"
#include "fast/oot3d/graphics_settings_runtime.h"
#include "fast/oot3d/settings_panel_widgets.h"
#include "fast/oot3d/host_notice.h"
#include "fast/oot3d/debug_menu.h"
#include "fast/oot3d/ui_i18n.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace Fast::Oot3d {
using Fast::Oot3d::UiI18n::Tr;

namespace {
std::mutex& PanelTabMutex() {
    static std::mutex mutex;
    return mutex;
}

std::vector<std::shared_ptr<GraphicsSettingsPanelTab>>& PanelTabs() {
    static std::vector<std::shared_ptr<GraphicsSettingsPanelTab>> tabs;
    return tabs;
}

std::vector<std::shared_ptr<GraphicsSettingsPanelTab>> SnapshotPanelTabs() {
    std::scoped_lock lock(PanelTabMutex());
    return PanelTabs();
}
} // namespace
void InstallGraphicsSettingsPanelTabs(
    std::vector<std::shared_ptr<GraphicsSettingsPanelTab>> tabs) {
    std::erase(tabs, nullptr);
    std::scoped_lock lock(PanelTabMutex());
    PanelTabs() = std::move(tabs);
}

void InstallGraphicsSettingsPanelTab(
    std::shared_ptr<GraphicsSettingsPanelTab> tab) {
    std::vector<std::shared_ptr<GraphicsSettingsPanelTab>> tabs;
    if (tab != nullptr) {
        tabs.push_back(std::move(tab));
    }
    InstallGraphicsSettingsPanelTabs(std::move(tabs));
}

void DrawApplicationSettingsTabs() {
    std::vector<std::pair<std::string, std::vector<std::shared_ptr<GraphicsSettingsPanelTab>>>> groups;
    for (const auto& tab : SnapshotPanelTabs()) {
        const char* group = tab->Group();
        const std::string name = group != nullptr ? group : tab->Label();
        auto existing = std::find_if(groups.begin(), groups.end(),
                                     [&](const auto& entry) { return entry.first == name; });
        if (existing == groups.end()) {
            groups.emplace_back(name, std::vector<std::shared_ptr<GraphicsSettingsPanelTab>>{});
            existing = std::prev(groups.end());
        }
        existing->second.push_back(tab);
    }
    if (!ImGui::BeginTabBar("##DebugMenuTabs", ImGuiTabBarFlags_FittingPolicyScroll)) return;
    for (const auto& [name, tabs] : groups) {
        if (!ImGui::BeginTabItem(name.c_str())) continue;
        for (const auto& tab : tabs) {
            if (tabs.size() > 1U) ImGui::SeparatorText(tab->Label());
            ImGui::PushID(tab->Label());
            tab->Draw();
            ImGui::PopID();
        }
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

void EndGraphicsSettingsPreviews() {
    GrassSceneBridge::Instance().HighlightMask(std::nullopt);
    for (const auto& tab : SnapshotPanelTabs())
        if (tab)
            tab->EndPreview();
}
void ToggleGraphicsNativePresentation() {
    GraphicsSettingsRuntime::Instance().ToggleNativePresentationOverride();
    EndGraphicsSettingsPreviews();
}

namespace {
std::mutex& HostNoticeMutex() {
    static std::mutex mutex;
    return mutex;
}
HostNoticeTimer& CurrentHostNotice() {
    static HostNoticeTimer notice;
    return notice;
}
std::atomic<bool>& HostNoticesCovered() {
    static std::atomic<bool> covered{false};
    return covered;
}
} // namespace

void PostHostNotice(std::string text, bool failure, std::chrono::seconds duration) {
    std::scoped_lock lock(HostNoticeMutex());
    CurrentHostNotice().Post(std::move(text), failure, duration);
}

void SetHostNoticesCovered(bool covered) {
    HostNoticesCovered().store(covered, std::memory_order_relaxed);
}

void DrawHostNotice(float fontScale) {
    // Drawn under the lock: no copy of the text each frame.
    std::scoped_lock lock(HostNoticeMutex());
    auto& notice = CurrentHostNotice();
    if (!notice.Show(std::chrono::steady_clock::now(),
                     HostNoticesCovered().load(std::memory_order_relaxed) || DebugMenuOpen())) {
        return;
    }
    const auto* viewport = ImGui::GetMainViewport();
    // The FPS overlay is at the top left. A passive notice belongs at the
    // bottom right, and waits while the console menu owns that screen.
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 16.0F,
                                 viewport->WorkPos.y + viewport->WorkSize.y - 16.0F),
                            ImGuiCond_Always, ImVec2(1.0F, 1.0F));
    const float width = std::max(1.0F, viewport->WorkSize.x - 32.0F);
    ImGui::SetNextWindowSizeConstraints(ImVec2(0.0F, 0.0F),
        ImVec2(width, std::max(1.0F, viewport->WorkSize.y - 32.0F)));
    ImGui::SetNextWindowSize(ImVec2(std::min(width, 640.0F * fontScale), 0.0F), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.75F);
    // NoInputs/NoNav/NoFocusOnAppearing: the notice never takes the focus,
    // the mouse or the controller's navigation from the game or a menu.
    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("##TriAevumHostNotice", nullptr, flags)) {
        ImGui::SetWindowFontScale(fontScale);
        if (notice.Failure()) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.45F, 0.4F, 1.0F));
        ImGui::PushTextWrapPos(0.0F);
        ImGui::TextUnformatted(notice.Text().c_str());
        ImGui::PopTextWrapPos();
        if (notice.Failure()) ImGui::PopStyleColor();
    }
    ImGui::End();
}

void DrawDisplayConfirmation() {
    auto& runtime = GraphicsSettingsRuntime::Instance();
    const bool awaiting = runtime.PresentationStatus().Phase == PresentationTransactionPhase::AwaitingConfirmation;
    const char* const title = Tr("Keep display settings?");
    if (awaiting && !ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title);
    if (!awaiting && !ImGui::IsPopupOpen(title)) return;
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0),
        ImVec2(std::max(240.0F, viewport->WorkSize.x - 16.0F), viewport->WorkSize.y - 16.0F));
    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
        if (!awaiting) {
            ImGui::CloseCurrentPopup();
        } else {
            runtime.PresentationConfirmationVisible();
            const auto metrics = runtime.DisplayMetrics();
            if (metrics.OutputWidth)
                ImGui::Text(Tr("Output: %u x %u"), metrics.OutputWidth, metrics.OutputHeight);
            ImGui::Text(Tr("Reverting in %u seconds"), (runtime.PresentationStatus().RemainingMilliseconds + 999U) / 1000U);
            if (ImGui::Button(Tr("Keep display settings"))) {
                runtime.ConfirmPresentation();
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::Button(Tr("Revert display settings"))) {
                runtime.RollbackPresentation();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
}
void GraphicsSettingsPanel::DrawPresentationStatus() {
    auto& runtime = GraphicsSettingsRuntime::Instance();
    runtime.TickPresentation();
    if (!ImGui::IsAnyItemActive()) runtime.SavePending();
    const auto status = runtime.PresentationStatus();
    const auto rejection = runtime.LastPresentationRejection();
    if (!rejection.empty()) {
        ImGui::TextWrapped(Tr("Display change reverted: %s"), Tr(rejection.c_str()));
    }
    if (status.Phase == PresentationTransactionPhase::AwaitingConfirmation) {
        ImGui::TextUnformatted(Tr("Waiting for display confirmation..."));
    } else if (status.Phase == PresentationTransactionPhase::ApplyRequested) {
        ImGui::TextUnformatted(Tr("Applying display settings..."));
    } else if (status.Phase == PresentationTransactionPhase::RollbackRequested) {
        ImGui::TextUnformatted(Tr("Restoring previous display settings..."));
    }
    switch (runtime.SaveState()) {
        case GraphicsSettingsSaveState::Failed:
            ImGui::TextWrapped(Tr("Settings applied, but could not be saved."));
            if (ImGui::Button(Tr("Retry saving graphics"))) runtime.RetrySave();
            break;
        case GraphicsSettingsSaveState::SessionOnly:
            ImGui::TextDisabled(Tr("Graphics: session only"));
            break;
        case GraphicsSettingsSaveState::Pending:
            ImGui::TextDisabled(Tr("Graphics: unsaved"));
            break;
        case GraphicsSettingsSaveState::Saved:
            ImGui::TextDisabled(Tr("Graphics: saved"));
            break;
        case GraphicsSettingsSaveState::WaitingForDisplay:
            break;
    }
}

void GraphicsSettingsPanel::Draw() {
    GrassSceneBridge::Instance().HighlightMask(std::nullopt);
    const bool nativeRequired = GraphicsSettingsRuntime::Instance().NativePresentationOverrideRequired();
    if (nativeRequired) {
        ImGui::TextWrapped(Tr("Native presentation: Grass, Toon/outline, AO and reflections are unavailable in this build."));
    } else {
        ImGui::TextWrapped(Tr("F2: quick native presentation - Grass, Toon/outline, AO and reflections off."));
    }
    const bool nativeOverride = GraphicsSettingsRuntime::Instance().NativePresentationOverrideActive();
    ImGui::PushStyleColor(ImGuiCol_Text, nativeOverride ? ImVec4(1.0F, 0.78F, 0.25F, 1.0F)
                                                      : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped(nativeRequired ? Tr("Vulkan/NRI active. Configured effect values are preserved.") : nativeOverride
        ? Tr("F2 override ACTIVE. Configured effects are suspended; press F2 to restore.")
        : Tr("F2 override inactive. Using configured effects."));
    ImGui::PopStyleColor();
    ImGui::Separator();
    DrawPresentationStatus();
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.48F);
    DrawPresetSelector();
    // Application tabs: the Lighting group joins the built-in Lighting tab;
    // every other group (or ungrouped tab) is a top-level tab, in the order
    // it was first installed.
    std::vector<std::shared_ptr<GraphicsSettingsPanelTab>> lightingTabs;
    std::vector<std::pair<std::string, std::vector<std::shared_ptr<GraphicsSettingsPanelTab>>>> groups;
    for (const auto& tab : SnapshotPanelTabs()) {
        const char* group = tab->Group();
        if (group != nullptr && std::string_view(group) == kLightingSettingsGroup) {
            lightingTabs.push_back(tab);
            continue;
        }
        const std::string name = group != nullptr ? group : tab->Label();
        auto existing = std::find_if(groups.begin(), groups.end(),
                                     [&](const auto& entry) { return entry.first == name; });
        if (existing == groups.end()) {
            groups.emplace_back(name, std::vector<std::shared_ptr<GraphicsSettingsPanelTab>>{});
            existing = std::prev(groups.end());
        }
        existing->second.push_back(tab);
    }
    const auto drawApplicationTab = [](const std::shared_ptr<GraphicsSettingsPanelTab>& tab) {
        ImGui::PushID(tab->Label());
        tab->Draw();
        ImGui::PopID();
    };
    if (ImGui::BeginTabBar("##Oot3dSettingsTabs", ImGuiTabBarFlags_FittingPolicyScroll)) {
        if (ImGui::BeginTabItem(Tr("Display"))) {
            DrawSettingsPage("##DisplayContent", {&GraphicsSettingsPanel::DrawDisplaySettings,
                                                  &GraphicsSettingsPanel::DrawAntialiasingSettings,
                                                  &GraphicsSettingsPanel::DrawMotionSettings});
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Lighting"))) {
            DrawLightingTab(lightingTabs);
            ImGui::EndTabItem();
        }
        if (!nativeRequired && ImGui::BeginTabItem(Tr("Grass"))) {
            DrawGrassSettings();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Materials"))) {
            DrawMaterialsTab();
            ImGui::EndTabItem();
        }
        for (const auto& [name, tabs] : groups) {
            if (!ImGui::BeginTabItem(name.c_str())) continue;
            if (tabs.size() == 1U && tabs.front()->Group() == nullptr) {
                drawApplicationTab(tabs.front());
            } else if (ImGui::BeginTabBar(("##" + name + "Sections").c_str(), ImGuiTabBarFlags_FittingPolicyScroll)) {
                for (const auto& tab : tabs) {
                    if (ImGui::BeginTabItem(tab->Label())) {
                        drawApplicationTab(tab);
                        ImGui::EndTabItem();
                    }
                }
                ImGui::EndTabBar();
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::PopItemWidth();
}

void GraphicsSettingsPanel::DrawGrassSettings() {
    auto& runtime = GraphicsSettingsRuntime::Instance();
    auto settings = runtime.Snapshot();
    if (DrawGrassSettingsPanel(settings.Grass, settings.GrassSavedPreset, mGrassPanelState)) {
        settings.Preset = GraphicsPreset::Custom;
        mGrassPanelState.Status = SettingsUi::DescribeApply(
            runtime.Apply(settings, !ImGui::IsAnyItemActive()));
    }
}

void GraphicsSettingsPanel::DrawTextureSettings() {
    auto& runtime = GraphicsSettingsRuntime::Instance();
    auto settings = runtime.Snapshot();
    if (DrawAzaharTexturePackPanel(settings.TexturePacks.Azahar, mTexturePackPanelState)) {
        settings.Preset = GraphicsPreset::Custom;
        mTexturePackPanelState.Status = SettingsUi::DescribeApply(runtime.Apply(settings));
    }
}

// The graphics preset covers every graphics tab, so it sits above them: the
// built-in presets, the user's own, then Custom. Choosing one applies it.
void GraphicsSettingsPanel::DrawPresetSelector() {
    auto& runtime = GraphicsSettingsRuntime::Instance();
    auto settings = runtime.Snapshot();
    const auto userPresets = runtime.UserPresetNames();
    const auto activeUserPreset = runtime.ActiveUserPreset();
    const char* const builtIns[] = {Tr("Authentic"), Tr("Enhanced"), Tr("Toon")};
    const bool custom = settings.Preset == GraphicsPreset::Custom;
    const std::string shown = !custom ? builtIns[static_cast<size_t>(settings.Preset)]
                              : !activeUserPreset.empty() ? activeUserPreset : Tr("Custom");
    const auto applyBuiltIn = [&](GraphicsPreset preset) {
        settings = GraphicsSettingsService::PresetForCurrent(preset, settings);
        mRendererStatus = SettingsUi::DescribeApply(runtime.Apply(settings));
        mRenderScaleEditing = false;
        mOutputResolutionEditing = false;
    };
    if (ImGui::BeginCombo(Tr("Graphics preset"), shown.c_str())) {
        for (size_t index = 0; index < std::size(builtIns); ++index) {
            const auto preset = static_cast<GraphicsPreset>(index);
            if (ImGui::Selectable(builtIns[index], settings.Preset == preset)) applyBuiltIn(preset);
        }
        if (!userPresets.empty()) ImGui::SeparatorText(Tr("Your presets"));
        ImGui::PushID("UserPresets");
        for (const auto& name : userPresets) {
            if (!ImGui::Selectable(name.c_str(), custom && name == activeUserPreset)) continue;
            const auto change = runtime.LoadUserPreset(name);
            mRendererStatus = change.Message;
            mPresetStatus = change.Message;
            mPresetStatusFailed = !change.Succeeded;
            mPresetPendingDelete.clear();
            mRenderScaleEditing = false;
            mOutputResolutionEditing = false;
        }
        ImGui::PopID();
        ImGui::Separator();
        if (ImGui::Selectable(Tr("Custom"), custom && activeUserPreset.empty())) applyBuiltIn(GraphicsPreset::Custom);
        ImGui::EndCombo();
    }
    DrawUserPresetControls(activeUserPreset);
    if (!mRendererStatus.empty() && ImGui::TreeNode(Tr("Last change"))) {
        ImGui::TextWrapped("%s", mRendererStatus.c_str());
        ImGui::TreePop();
    }
}

void GraphicsSettingsPanel::DrawUserPresetControls(const std::string& activeUserPreset) {
    auto& runtime = GraphicsSettingsRuntime::Instance();
    if (!ImGui::TreeNode(Tr("Save or delete presets"))) return;
    const auto readOnly = runtime.UserPresetsReadOnlyReason();
    if (!readOnly.empty()) {
        ImGui::TextWrapped(Tr("%s Presets cannot be saved or deleted here."), readOnly.c_str());
        ImGui::TreePop();
        return;
    }
    ImGui::TextWrapped(Tr("Built-in presets cannot be changed. Save the current settings as a preset of "
                          "your own; window, output and texture packs stay as they are when it is loaded."));
    ImGui::InputTextWithHint(Tr("Preset name"), Tr("Name of a new preset"), mPresetName.data(), mPresetName.size());
    const std::string_view typed(mPresetName.data());
    const auto nameError = GraphicsPresetLibrary::ValidateName(typed);
    const bool replaces = nameError == GraphicsPresetNameError::None && runtime.HasUserPreset(typed);
    ImGui::BeginDisabled(nameError != GraphicsPresetNameError::None);
    if (ImGui::Button(replaces ? Tr("Overwrite preset") : Tr("Save preset"))) {
        const auto change = runtime.SaveUserPreset(typed);
        mPresetStatus = change.Message;
        mPresetStatusFailed = !change.Succeeded;
        mPresetPendingDelete.clear();
        if (change.Succeeded) mPresetName.fill('\0');
    }
    ImGui::EndDisabled();
    if (nameError != GraphicsPresetNameError::None && nameError != GraphicsPresetNameError::Empty) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0F, 0.45F, 0.35F, 1.0F), "%s", GraphicsPresetLibrary::DescribeNameError(nameError));
    } else if (replaces) {
        ImGui::SameLine();
        ImGui::TextDisabled(Tr("Replaces your preset of this name."));
    }

    if (activeUserPreset.empty()) {
        ImGui::BeginDisabled();
        ImGui::Button(Tr("Delete preset"));
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled(Tr("Choose one of your presets above to delete it."));
    } else if (mPresetPendingDelete != activeUserPreset) {
        if (ImGui::Button(Tr("Delete preset"))) mPresetPendingDelete = activeUserPreset;
        ImGui::SameLine();
        ImGui::TextDisabled("\"%s\"", activeUserPreset.c_str());
    } else {
        if (ImGui::Button(Tr("Confirm delete"))) {
            const auto change = runtime.DeleteUserPreset(activeUserPreset);
            mPresetStatus = change.Message;
            mPresetStatusFailed = !change.Succeeded;
            mPresetPendingDelete.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button(Tr("Cancel"))) mPresetPendingDelete.clear();
        ImGui::SameLine();
        ImGui::TextWrapped(Tr("Delete \"%s\"? The current settings stay as they are."), activeUserPreset.c_str());
    }
    if (!mPresetStatus.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, mPresetStatusFailed ? ImVec4(1.0F, 0.45F, 0.35F, 1.0F)
                                                                 : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", mPresetStatus.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::TreePop();
}

void GraphicsSettingsPanel::DrawSettingsPage(const char* id, std::initializer_list<Section> sections) {
    ImGui::BeginChild(id);
    DrawSettingsSections(sections);
    ImGui::EndChild();
}

void GraphicsSettingsPanel::DrawSettingsSections(std::initializer_list<Section> sections) {
    auto& runtime = GraphicsSettingsRuntime::Instance();
    auto settings = runtime.Snapshot();
    const auto capabilities = runtime.Capabilities();
    bool changed = false;
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.48F);
    for (const auto section : sections) changed |= (this->*section)(settings, capabilities);
    ImGui::PopItemWidth();
    if (changed) {
        settings.Preset = GraphicsPreset::Custom;
        mRendererStatus = SettingsUi::DescribeApply(
            runtime.Apply(settings, !ImGui::IsAnyItemActive()));
    }
}

void GraphicsSettingsPanel::DrawLightingTab(
    const std::vector<std::shared_ptr<GraphicsSettingsPanelTab>>& lightingTabs) {
    if (!ImGui::BeginTabBar("##LightingSections", ImGuiTabBarFlags_FittingPolicyScroll)) return;
    const auto section = [&](const char* label, Section draw) {
        if (ImGui::BeginTabItem(label)) {
            DrawSettingsPage(label, {draw});
            ImGui::EndTabItem();
        }
    };
    section(Tr("Lighting & GI"), &GraphicsSettingsPanel::DrawLightingSettings);
    // Lights & Shadows: the application's scene lights (saved per scene) above
    // the renderer's shadows (every scene). Both act only in the Modern model,
    // so the section exists only while it is chosen.
    if (UsesFullSceneLighting(GraphicsSettingsRuntime::Instance().Snapshot().Effects.SurfaceLighting) &&
        ImGui::BeginTabItem(Tr("Lights & Shadows"))) {
        ImGui::BeginChild("##LightsAndShadows");
        for (const auto& tab : lightingTabs) {
            ImGui::PushID(tab->Label());
            tab->Draw();
            ImGui::PopID();
        }
        DrawSettingsSections({&GraphicsSettingsPanel::DrawShadowSettings});
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    section(Tr("Ambient Occlusion"), &GraphicsSettingsPanel::DrawAmbientOcclusionSettings);
    section(Tr("Reflections"), &GraphicsSettingsPanel::DrawReflectionSettings);
    section(Tr("Toon"), &GraphicsSettingsPanel::DrawToonSettings);
    ImGui::EndTabBar();
}

void GraphicsSettingsPanel::DrawMaterialsTab() {
    if (!ImGui::BeginTabBar("##MaterialSections", ImGuiTabBarFlags_FittingPolicyScroll)) return;
    if (ImGui::BeginTabItem(Tr("Texture packs"))) {
        ImGui::BeginChild("##TextureContent");
        DrawTextureSettings();
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(Tr("Material editor"))) {
        ImGui::BeginChild("##MaterialEditorContent");
        DrawPbrMaterialEditor(mMaterialEditorState);
        ImGui::EndChild();
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(Tr("Reflection materials"))) {
        DrawSettingsPage("##ReflectionMaterialContent", {&GraphicsSettingsPanel::DrawReflectionMaterialSettings});
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}
} // namespace Fast::Oot3d
