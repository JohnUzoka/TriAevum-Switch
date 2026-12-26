#include "fast/oot3d/graphics_settings_runtime.h"
#include "fast/oot3d/pbr_material_editor.h"
#include "fast/oot3d/texture_catalog_viewer.h"
#include "fast/oot3d/ui_i18n.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <imgui.h>
#include <stdexcept>

namespace Fast::Oot3d {

using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;

namespace {
using namespace ::Oot3d::Renderer;
constexpr std::array<const char *, 8> kImageNames{"Normal",    "Packed ORM", "Emissive",
                                                  "Height",    "Base color", "Occlusion",
                                                  "Roughness", "Metallic"};

std::string PathText(const std::filesystem::path &path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}
std::filesystem::path PathFromText(const char *text) {
    return std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t *>(text)));
}
std::string MaterialName(uint64_t hash) {
    char name[17];
    std::snprintf(name, sizeof(name), "%016llX", static_cast<unsigned long long>(hash));
    return name;
}
template <size_t N> void SetPath(std::array<char, N> &buffer, const std::filesystem::path &path) {
    const auto text = PathText(path);
    std::snprintf(buffer.data(), buffer.size(), "%s", text.c_str());
}

void SelectMaterial(PbrMaterialEditorState &state, uint64_t hash,
                    const AzaharTexturePackStatus &pack) {
    try {
        const auto found =
            std::find_if(state.Catalog.begin(), state.Catalog.end(),
                         [&](const auto &entry) { return entry.NativeHash == hash; });
        auto document = OpenMaterialDocument(
            pack.LoadDirectory, hash, found == state.Catalog.end() ? nullptr : &found->Definition);
        state.Document = std::move(document);
        for (size_t slot = 0; slot < state.ImagePaths.size(); ++slot)
            SetPath(state.ImagePaths[slot], state.Document->Images[slot].Path);
        state.OrmPreview.reset();
        state.Status.clear();
        AzaharTexturePackRuntime::Instance().SetMaterialPreview(
            AzaharMaterialParameterPreview{hash, state.Document->Parameters});
    } catch (const std::exception &exception) {
        state.Status = TrFormat("Cannot open material: %s", exception.what());
    }
}

void RequestSelection(PbrMaterialEditorState &state, uint64_t hash,
                      const AzaharTexturePackStatus &pack) {
    if (state.Document && state.Document->NativeHash == hash &&
        state.Document->Root == std::filesystem::weakly_canonical(pack.LoadDirectory))
        return;
    if (state.Document && (state.Document->Dirty || MaterialImagesPending(*state.Document)))
        state.PendingSelection = hash;
    else
        SelectMaterial(state, hash, pack);
}

bool Save(PbrMaterialEditorState &state, const AzaharTexturePackStatus &pack) {
    if (!state.Document)
        return false;
    auto &document = *state.Document;
    try {
        if (document.Root != std::filesystem::weakly_canonical(pack.LoadDirectory))
            throw std::runtime_error(Tr("The texture pack folder changed. Reload or discard this "
                                        "draft before editing the new pack."));
        if (pack.IndexPending)
            throw std::runtime_error(Tr("Wait for texture pack indexing before saving"));
        if (!SaveMaterialDocument(document))
            return false;
        for (size_t slot = 0; slot < 5; ++slot)
            SetPath(state.ImagePaths[slot], document.Images[slot].Path);
        state.Status = Tr("Material saved. Texture pack reload requested; the renderer keeps the last "
                          "valid bundle until publication completes.");
        return true;
    } catch (const std::exception &exception) {
        document.Error = exception.what();
        return false;
    }
}

void RefreshBrowser(PbrMaterialEditorState &state, const std::filesystem::path &directory) {
    state.BrowserEntries.clear();
    state.BrowserError.clear();
    SetPath(state.BrowserDirectory, directory);
    std::error_code error;
    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end;
         it.increment(error)) {
        const bool folder = it->is_directory(error);
        if (error)
            break;
        auto extension = PathText(it->path().extension());
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (folder || extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
            extension == ".bmp" || extension == ".tga")
            state.BrowserEntries.push_back(*it);
    }
    if (error)
        state.BrowserError = error.message();
    std::sort(
        state.BrowserEntries.begin(), state.BrowserEntries.end(), [](const auto &a, const auto &b) {
            std::error_code first, second;
            const bool aDirectory = a.is_directory(first), bDirectory = b.is_directory(second);
            return aDirectory != bDirectory ? aDirectory
                                            : a.path().filename() < b.path().filename();
        });
}

void DrawBrowser(PbrMaterialEditorState &state) {
    if (state.BrowserSlot < 0)
        return;
    const char *title = Tr("Choose material image");
    if (!ImGui::IsPopupOpen(title))
        ImGui::OpenPopup(title);
    ImGui::SetNextWindowSize(ImVec2(720, 520), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::Text(Tr("Import %s (PNG, JPEG, BMP or TGA)"),
                    Tr(kImageNames[state.BrowserSlot]));
        const bool enter =
            ImGui::InputText(Tr("Folder"), state.BrowserDirectory.data(), state.BrowserDirectory.size(),
                             ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if (ImGui::Button(Tr("Open folder")) || enter)
            RefreshBrowser(state, PathFromText(state.BrowserDirectory.data()));
        if (ImGui::Button(Tr("Parent folder")))
            RefreshBrowser(state, PathFromText(state.BrowserDirectory.data()).parent_path());
        if (!state.BrowserError.empty())
            ImGui::TextWrapped(Tr("Folder error: %s"), state.BrowserError.c_str());
        std::optional<std::filesystem::path> chosen, directory;
        ImGui::BeginChild("##MaterialFiles", ImVec2(0, -40), true);
        for (const auto &entry : state.BrowserEntries) {
            std::error_code error;
            const bool folder = entry.is_directory(error);
            if (error)
                continue;
            const auto name = PathText(entry.path().filename());
            const auto label =
                folder ? TrFormat("[Folder] %s", name.c_str()) : name;
            if (ImGui::Selectable(label.c_str())) {
                if (folder)
                    directory = entry.path();
                else
                    chosen = entry.path();
            }
        }
        ImGui::EndChild();
        if (directory)
            RefreshBrowser(state, *directory);
        if (chosen && state.Document) {
            SetPath(state.ImagePaths[state.BrowserSlot], *chosen);
            LoadMaterialEditorImage(*state.Document, state.BrowserSlot, *chosen);
            state.OrmPreview.reset();
            state.BrowserSlot = -1;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Button(Tr("Cancel file selection"))) {
            state.BrowserSlot = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void DrawImage(PbrMaterialEditorState &state, size_t slot) {
    auto &document = *state.Document;
    auto &image = document.Images[slot];
    ImGui::PushID(kImageNames[slot]);
    const bool enter =
        ImGui::InputText(Tr("Image path"), state.ImagePaths[slot].data(), state.ImagePaths[slot].size(),
                         ImGuiInputTextFlags_EnterReturnsTrue);
    if (ImGui::Button(Tr("Browse image"))) {
        state.BrowserSlot = static_cast<int>(slot);
        auto directory = PathFromText(state.ImagePaths[slot].data()).parent_path();
        if (directory.empty())
            directory = document.Root;
        RefreshBrowser(state, directory);
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Load image")) || enter) {
        LoadMaterialEditorImage(document, slot, PathFromText(state.ImagePaths[slot].data()));
        state.OrmPreview.reset();
    }
    ImGui::SameLine();
    if (ImGui::Button(Tr("Clear image"))) {
        image = {};
        state.ImagePaths[slot][0] = '\0';
        document.Dirty = true;
        state.OrmPreview.reset();
    }
    if (image.Loading.valid())
        ImGui::TextDisabled(Tr("Loading image on texture pack worker..."));
    if (!image.Error.empty())
        ImGui::TextWrapped(Tr("Image error: %s"), image.Error.c_str());
    if (image.Pixels) {
        ImGui::Text(Tr("%u x %u"), image.Pixels->Width, image.Pixels->Height);
        DrawTexturePixelPreview(*image.Pixels->Rgba8, image.Pixels->Width, image.Pixels->Height);
    } else
        ImGui::TextDisabled(slot == 4
                                ? Tr("Uses the bound native texture or its ordinary pack replacement.")
                                : Tr("No image assigned."));
    ImGui::PopID();
}

bool Scalar(const char *label, float &value, float minimum, float maximum,
            const char *format = "%.3f") {
    return ImGui::SliderFloat(label, &value, minimum, maximum, format,
                              ImGuiSliderFlags_AlwaysClamp);
}

void DrawParameters(PbrMaterialDocument &document) {
    auto &p = document.Parameters;
    bool changed = ImGui::ColorEdit3(Tr("Base color factor"), p.BaseColorFactor.data());
    changed |= Scalar(Tr("Normal strength"), p.NormalScale, 0, 8, "%.2f");
    int convention = p.NormalYSign < 0 ? 1 : 0;
    const char *const conventions[]{"+Y", "-Y"};
    if (ImGui::Combo(Tr("Normal convention"), &convention, conventions, 2)) {
        p.NormalYSign = convention ? -1.0F : 1.0F;
        changed = true;
    }
    changed |= Scalar(Tr("Occlusion strength"), p.OcclusionStrength, 0, 1);
    changed |= Scalar(Tr("Roughness factor"), p.RoughnessFactor, 0, 1);
    changed |= Scalar(Tr("Metallic factor"), p.MetallicFactor, 0, 1);
    changed |= Scalar(Tr("Glossiness strength"), p.GlossinessStrength, 0, 2, "%.2fx");
    changed |= Scalar(Tr("Minimum roughness"), p.MinimumRoughness, 0.045F, 1);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Tr("Limits only the smoothest areas. Shared by direct GGX lighting and "
                             "reflection guides.\n0.045 preserves the previous minimum."));
    changed |= Scalar(Tr("Dielectric reflectance"), p.SpecularLevel, 0, 2, "%.2fx");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Tr("Non-metal base reflectance: 1x = 4%%, 2x = 8%%.\n0x removes the base, "
                             "not grazing Fresnel reflection. Metallic response is unchanged."));
    changed |= Scalar(Tr("Specular weight"), p.SpecularWeight, 0, 1);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Tr("Attenuates the complete specular response, including grazing Fresnel and metals.\n"
                             "Zero removes direct highlights and screen-space reflections; diffuse and emission stay unchanged."));
    changed |= Scalar(Tr("Screen-space reflection weight"), p.ScreenSpaceReflectionWeight, 0, 2, "%.2fx");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Tr("Scales only this material's Hi-Z/SSSR contribution after filtering.\n"
                             "Zero leaves direct highlights intact. Multiplied by Specular weight."));
    changed |= Scalar(Tr("Height depth (UV)"), p.HeightScale, 0, 0.1F, "%.4f");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(
            Tr("Authored parallax depth, not a scene multiplier. Zero disables relief.\nRequires a "
               "height map; geometry, collision and native alpha remain unchanged."));
    changed |= ImGui::DragFloat3(Tr("Emissive factor"), p.EmissiveFactor.data(), 0.01F, 0, 65504,
                                 "%.3f", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::TreeNode(Tr("UV seam softening"))) {
        changed |= ImGui::Checkbox(Tr("Enable UV seam softening"), &p.SeamSoftening);
        changed |= Scalar(Tr("Seam strength"), p.SeamStrength, 0, 1);
        float widthPercent = p.SeamWidth * 100.0F;
        if (Scalar(Tr("Seam width (% edge)"), widthPercent, 0.1F, 25, "%.2f%%")) {
            p.SeamWidth = widthPercent * 0.01F;
            changed = true;
        }
        ImGui::TextWrapped(Tr("Blends auxiliary maps along connected native UV seams. Width is a "
                          "percentage of each seam edge, not screen pixels. Hard edges, open edges "
                          "and ambiguous connections remain separate. Requires typed affine UVs."));
        const char* const channels[]{Tr("Soften normals"), Tr("Soften occlusion"),
                                     Tr("Soften roughness"), Tr("Soften metallic"),
                                     Tr("Soften emission"), Tr("Soften height")};
        for (uint32_t i = 0; i < 6; ++i)
            changed |= ImGui::CheckboxFlags(channels[i], &p.SeamChannels, 1U << i);
        ImGui::TextWrapped(Tr("Base color is never blended. Height smoothing affects auxiliary-map "
                          "parallax only; base-color relief and native alpha keep their original sampling."));
        if (p.SeamSoftening) {
            const auto status = AzaharTexturePackRuntime::Instance().MaterialSeamStatus(document.NativeHash);
            ImGui::TextWrapped(Tr("Last native draw: %s"), status.c_str());
        }
        ImGui::TreePop();
    }
    int slot = p.TextureSlot == 0xffU ? 0 : p.TextureSlot + 1;
    const char *const slots[]{Tr("Automatic"), "0", "1", "2"};
    if (ImGui::Combo(Tr("Native texture slot"), &slot, slots, 4)) {
        p.TextureSlot = slot ? static_cast<uint8_t>(slot - 1) : 0xffU;
        changed = true;
    }
    int view = static_cast<int>(p.DebugView);
    const char *const views[]{Tr("Shaded"), Tr("Surface normals"), Tr("Roughness")};
    if (ImGui::Combo(Tr("Material view"), &view, views, 3))
        p.DebugView = static_cast<Renderer3ds::PicaPbrDebugView>(view);
    ImGui::TextDisabled(Tr("Material view is a selected-material preview, not saved in JSON."));
    if (ImGui::Button(Tr("Reset material parameters"))) {
        p = {};
        if (document.SeparateOrm || !document.Images[1].Path.empty())
            p.MetallicFactor = 1.0F;
        if (!document.Images[2].Path.empty())
            p.EmissiveFactor.fill(1.0F);
        changed = true;
    }
    document.Dirty |= changed;
}

void DrawImages(PbrMaterialEditorState &state) {
    auto &document = *state.Document;
    ImGui::TextWrapped(Tr("Imports are copied into this pack as PNG files when saved. Map edits apply "
                       "after Save material and asynchronous reload. Numeric parameters preview "
                       "live on the selected existing material."));
    if (!ImGui::BeginTabBar("##MaterialImageSlots", ImGuiTabBarFlags_FittingPolicyScroll))
        return;
    for (size_t slot : {4U, 0U, 1U, 2U, 3U}) {
        if (!ImGui::BeginTabItem(slot == 1 ? "ORM" : Tr(kImageNames[slot])))
            continue;
        if (slot != 1)
            DrawImage(state, slot);
        else {
            ImGui::TextWrapped(Tr("Linear data: R = occlusion, G = roughness, B = metallic. No gamma "
                               "conversion. Separate images must have identical dimensions."));
            int mode = document.SeparateOrm ? 1 : 0;
            const char *const modes[]{Tr("Packed ORM image"), Tr("Separate channels")};
            ImGui::BeginDisabled(MaterialImagesPending(document));
            if (ImGui::Combo(Tr("ORM input"), &mode, modes, 2)) {
                document.SeparateOrm = mode != 0;
                document.Dirty = true;
                state.OrmPreview.reset();
                if (document.SeparateOrm && !document.OrmSplitInitialized) {
                    for (size_t channel = 0; channel < 3; ++channel) {
                        auto &input = document.Images[5 + channel];
                        input.Path = document.Images[1].Path;
                        input.Pixels = document.Images[1].Pixels;
                        document.OrmSourceChannels[channel] =
                            input.Pixels ? static_cast<int>(channel) : 0;
                        SetPath(state.ImagePaths[5 + channel], input.Path);
                    }
                    if (document.Images[1].Path.empty())
                        document.Parameters.MetallicFactor = 1.0F;
                    document.OrmSplitInitialized = true;
                }
            }
            ImGui::EndDisabled();
            if (!document.SeparateOrm)
                DrawImage(state, 1);
            else {
                if (ImGui::BeginTabBar("##OrmChannels")) {
                    for (size_t channel = 0; channel < 3; ++channel) {
                        if (!ImGui::BeginTabItem(Tr(kImageNames[5 + channel])))
                            continue;
                        const char *const channels[]{Tr("R"), Tr("G"), Tr("B"), Tr("A")};
                        bool changed = ImGui::Combo(
                            Tr("Source channel"), &document.OrmSourceChannels[channel], channels, 4);
                        changed |=
                            Scalar(Tr("Constant without image"), document.OrmConstants[channel], 0, 1);
                        if (changed) {
                            document.Dirty = true;
                            state.OrmPreview.reset();
                        }
                        DrawImage(state, 5 + channel);
                        ImGui::EndTabItem();
                    }
                    ImGui::EndTabBar();
                }
                ImGui::BeginDisabled(MaterialImagesPending(document));
                if (ImGui::Button(Tr("Preview packed ORM"))) {
                    try {
                        state.OrmPreview = PackMaterialOrm(document);
                        document.Error.clear();
                    } catch (const std::exception &exception) {
                        document.Error = exception.what();
                    }
                }
                ImGui::EndDisabled();
                if (state.OrmPreview)
                    DrawTexturePixelPreview(*state.OrmPreview->Rgba8, state.OrmPreview->Width,
                                            state.OrmPreview->Height);
                ImGui::TextWrapped(Tr("Save material exports one packed ORM PNG and references it "
                                   "from the descriptor."));
            }
        }
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}
} // namespace

void DrawPbrMaterialEditor(PbrMaterialEditorState &state) {
    auto &runtime = AzaharTexturePackRuntime::Instance();
    const auto pack = runtime.Snapshot();
    if (state.CatalogGeneration != pack.Generation) {
        state.Catalog = runtime.MaterialCatalog();
        state.CatalogGeneration = pack.Generation;
    }
    ImGui::TextWrapped(Tr("Pack: %s"), PathText(pack.LoadDirectory).c_str());
    ImGui::TextDisabled(Tr("Pack folder and loading are owned by Materials > Texture packs."));
    if (pack.IndexPending)
        ImGui::TextDisabled(Tr("Indexing material descriptors..."));
    if (!pack.LastError.empty())
        ImGui::TextWrapped(Tr("Pack error: %s"), pack.LastError.c_str());
    const auto graphics = GraphicsSettingsRuntime::Instance().SnapshotForRendering();
    if (!pack.LoadCustomTextures || !UsesPbrMaterials(graphics.Value.Effects.SurfaceLighting))
        ImGui::TextWrapped(
            Tr("Editing remains available. To render these materials, enable Load custom textures and "
               "a PBR lighting model. Native/F2 bypasses material previews."));
    const auto selectedName = state.Document ? MaterialName(state.Document->NativeHash)
                                             : std::string(Tr("Select a PBR material"));
    if (ImGui::BeginCombo(Tr("Existing PBR material"), selectedName.c_str())) {
        for (const auto &entry : state.Catalog) {
            const auto label = MaterialName(entry.NativeHash);
            if (ImGui::Selectable(label.c_str(),
                                  state.Document && entry.NativeHash == state.Document->NativeHash))
                RequestSelection(state, entry.NativeHash, pack);
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button(Tr("Refresh material list")))
        runtime.Reload();
    if (state.Document) {
        PollMaterialEditorImages(*state.Document);
        ImGui::SameLine();
        ImGui::BeginDisabled(MaterialImagesPending(*state.Document));
        if (ImGui::Button(Tr("Save material")))
            Save(state, pack);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Tr("Discard changes / reload")))
            SelectMaterial(state, state.Document->NativeHash, pack);
        ImGui::TextWrapped(Tr("JSON: %s"), PathText(state.Document->Descriptor).c_str());
        if (state.Document->Dirty)
            ImGui::TextWrapped(Tr("Unsaved material changes. Save to keep them; selecting another "
                               "material requires confirmation."));
        if (state.Document->NewMaterial)
            ImGui::TextDisabled(Tr("New material: save once to publish its first renderable bundle."));
        if (!state.Document->Error.empty())
            ImGui::TextWrapped(Tr("Material error: %s"), state.Document->Error.c_str());
    }
    if (!state.Status.empty())
        ImGui::TextWrapped("%s", state.Status.c_str());
    if (ImGui::BeginTabBar("##MaterialEditorSections", ImGuiTabBarFlags_FittingPolicyScroll)) {
        if (ImGui::BeginTabItem(Tr("Material"))) {
            if (state.Document)
                DrawParameters(*state.Document);
            else
                ImGui::TextWrapped(Tr("Select an existing material, or create one from a texture in "
                                   "Create from texture."));
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Images"))) {
            if (state.Document)
                DrawImages(state);
            else
                ImGui::TextDisabled(Tr("Select a material first."));
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(Tr("Create from texture"))) {
            const auto textures = TextureCatalogRuntime::Instance().Snapshot();
            std::vector<TextureCatalogTag> tags;
            for (const auto &texture : textures) {
                if (!texture.MaterialHashAvailable ||
                    texture.MaterialUsesNewHash != pack.PackUsesNewHash)
                    continue;
                if (std::any_of(state.Catalog.begin(), state.Catalog.end(), [&](const auto &entry) {
                        return entry.NativeHash == texture.MaterialHash;
                    }))
                    tags.push_back({texture.ContentHash, texture.Width, texture.Height, "PBR"});
            }
            const auto catalog = DrawTextureCatalogViewer(state.TextureSelection, tags);
            const bool ready = catalog.Selected && catalog.Selected->MaterialHashAvailable &&
                               catalog.Selected->MaterialUsesNewHash == pack.PackUsesNewHash &&
                               !pack.IndexPending && !pack.LoadDirectory.empty();
            ImGui::BeginDisabled(!ready);
            if (ImGui::Button(Tr("Create / edit selected texture")))
                RequestSelection(state, catalog.Selected->MaterialHash, pack);
            ImGui::EndDisabled();
            if (ready)
                ImGui::Text(Tr("Azahar material hash: %s"),
                            MaterialName(catalog.Selected->MaterialHash).c_str());
            else
                ImGui::TextWrapped(Tr("Waiting for the native texture's pack identity. Render the "
                                   "texture after the current pack has finished indexing."));
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (state.Document) {
        const auto invalid = ValidateMaterialParameters(state.Document->Parameters);
        if (!invalid.empty())
            ImGui::TextWrapped(Tr("Parameter error: %s"), invalid.c_str());
        else if (state.Document->Root == std::filesystem::weakly_canonical(pack.LoadDirectory))
            runtime.SetMaterialPreview(AzaharMaterialParameterPreview{state.Document->NativeHash,
                                                                      state.Document->Parameters});
    }
    if (state.PendingSelection) {
        const char *title = Tr("Unsaved material changes");
        if (!ImGui::IsPopupOpen(title))
            ImGui::OpenPopup(title);
        if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped(Tr("Save or discard this material before selecting another one."));
            if (state.Document && !state.Document->Error.empty())
                ImGui::TextWrapped("%s", state.Document->Error.c_str());
            bool switchMaterial = false;
            if (ImGui::Button(Tr("Save and select")))
                switchMaterial = Save(state, pack);
            ImGui::SameLine();
            if (ImGui::Button(Tr("Discard and select")))
                switchMaterial = true;
            ImGui::SameLine();
            if (ImGui::Button(Tr("Keep editing"))) {
                state.PendingSelection.reset();
                ImGui::CloseCurrentPopup();
            }
            if (switchMaterial) {
                const auto hash = *state.PendingSelection;
                state.PendingSelection.reset();
                SelectMaterial(state, hash, pack);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
    DrawBrowser(state);
}

} // namespace Fast::Oot3d
