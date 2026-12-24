#include "fast/oot3d/azahar_texture_pack_panel.h"

#include "fast/oot3d/ui_i18n.h"
#include "oot3d/renderer/azahar_texture_pack.h"

#include <imgui.h>

namespace Fast::Oot3d {

using Fast::Oot3d::UiI18n::Tr;

namespace {

int ResizeStringInput(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag != ImGuiInputTextFlags_CallbackResize) {
        return 0;
    }
    auto& value = *static_cast<std::string*>(data->UserData);
    value.resize(static_cast<size_t>(data->BufTextLen));
    data->Buf = value.data();
    return 0;
}

bool DrawDirectoryInput(const char* label, std::string& value) {
    if (value.capacity() < 256U) {
        value.reserve(256U);
    }
    return ImGui::InputTextWithHint(label, Tr("Azahar default"), value.data(), value.capacity() + 1U,
                                    ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackResize,
                                    ResizeStringInput, &value);
}

void SynchronizeDirectoryInputs(const AzaharTexturePackSettings& settings, AzaharTexturePackPanelState& state) {
    if (state.DirectoriesInitialized && state.BoundLoadDirectory == settings.LoadDirectory &&
        state.BoundDumpDirectory == settings.DumpDirectory) {
        return;
    }
    state.LoadDirectoryInput = settings.LoadDirectory;
    state.DumpDirectoryInput = settings.DumpDirectory;
    state.BoundLoadDirectory = settings.LoadDirectory;
    state.BoundDumpDirectory = settings.DumpDirectory;
    state.DirectoriesInitialized = true;
}

} // namespace

bool DrawAzaharTexturePackPanel(AzaharTexturePackSettings& settings, AzaharTexturePackPanelState& state) {
    SynchronizeDirectoryInputs(settings, state);
    bool changed = false;
    changed |= ImGui::Checkbox(Tr("Load custom textures"), &settings.LoadCustomTextures);
    changed |= ImGui::Checkbox(Tr("Dump native textures"), &settings.DumpTextures);

    ImGui::SeparatorText(Tr("Folders"));
    bool applyDirectories = DrawDirectoryInput(Tr("Custom texture folder"), state.LoadDirectoryInput);
    applyDirectories |= DrawDirectoryInput(Tr("Texture dump folder"), state.DumpDirectoryInput);
    if (ImGui::Button(Tr("Apply folders"))) {
        applyDirectories = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Use Azahar defaults"))) {
        state.LoadDirectoryInput.clear();
        state.DumpDirectoryInput.clear();
        applyDirectories = true;
    }
    if (applyDirectories) {
        settings.LoadDirectory = state.LoadDirectoryInput;
        settings.DumpDirectory = state.DumpDirectoryInput;
        state.BoundLoadDirectory = settings.LoadDirectory;
        state.BoundDumpDirectory = settings.DumpDirectory;
        changed = true;
    }

    auto& texturePacks = ::Oot3d::Renderer::AzaharTexturePackRuntime::Instance();
    if (ImGui::Button(Tr("Reload custom textures"))) {
        texturePacks.Reload();
        state.Status = Tr("Custom texture and material reload requested");
    }

    const auto status = texturePacks.Snapshot();
    ImGui::SeparatorText(Tr("Resolved paths"));
    ImGui::TextWrapped(Tr("Load: %s"), status.LoadDirectory.string().c_str());
    ImGui::TextWrapped(Tr("Dump: %s"), status.DumpDirectory.string().c_str());
    ImGui::Text(
        Tr("Indexed: %zu  Loaded: %zu  Loading: %zu  Failed: %zu"),
        status.IndexedTextures, status.LoadedTextures,
        status.PendingLoads, status.FailedLoads);
    ImGui::Text(Tr("PBR materials: %zu indexed  %zu loaded  %zu failed"),
                status.IndexedMaterials, status.LoadedMaterials, status.FailedMaterials);
    if (status.IndexPending) ImGui::TextDisabled(Tr("Indexing texture and material files..."));
    ImGui::Text(Tr("Dumped: %zu  Pending dumps: %zu"),
                status.DumpedTextures, status.PendingDumps);
    if (status.UnsupportedTextureFiles != 0U) {
        ImGui::TextDisabled(Tr("DDS/KTX awaiting compressed GPU upload: %zu"), status.UnsupportedTextureFiles);
    }
    if (!status.LastError.empty()) {
        ImGui::TextWrapped(Tr("Error: %s"), status.LastError.c_str());
    } else if (!state.Status.empty()) {
        ImGui::TextDisabled("%s", state.Status.c_str());
    }
    return changed;
}

} // namespace Fast::Oot3d
