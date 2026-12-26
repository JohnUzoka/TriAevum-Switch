#include "oot3d_video_settings_panel.h"
#include "oot3d_video_settings.h"
#include "oot3d_build_version.h"
#include "oot3d_fps_counter.h"
#include "oot3d_native_launch_frame_rate.h"
#include "oot3d_draw_distance_config.h"
#include "oot3d_switch_performance.h"
#include "oot3d_simple_shadow.h"
#include "fast/backends/gfx_deko3d.h"
#include "fast/backends/gfx_deko3d_texture_filter.h"
#include "fast/backends/gfx_deko3d_lighting.h"
#include "fast/oot3d/config_writer.h"
#include "fast/oot3d/graphics_settings_runtime.h"
#include "oot3d/renderer/azahar_texture_pack_settings.h"
#include "fast/oot3d/grass_switch_profile.h"
#include "fast/oot3d/ui_i18n.h"
#include <imgui.h>
#include <array>
#include <atomic>
#include <fstream>
#include <memory>
#include <cstdio>
#include <span>
#include <string>
namespace Oot3dNativeGame {
namespace {
using Fast::Oot3d::UiI18n::Tr;
// The scene image is the 400x240 top screen times the scale.
struct ScaleOption {
  float Scale;
  const char *Label;
};
constexpr std::array<ScaleOption, 6> kDocked{{{2.0F, "2x (800x480)"},
                                              {2.5F, "2,5x (1000x600)"},
                                              {3.0F, "3x (720p)"},
                                              {3.5F, "3,5x (1400x840)"},
                                              {4.0F, "4x (1600x960)"},
                                              {4.5F, "4,5x (1080p)"}}};
constexpr std::array<ScaleOption, 5> kHandheld{{{1.0F, "1x (400x240)"},
                                                {1.5F, "1,5x (600x360)"},
                                                {2.0F, "2x (800x480)"},
                                                {2.5F, "2,5x (1000x600)"},
                                                {3.0F, "3x (720p)"}}};

bool ScaleCombo(const char *label, float &value, std::span<const ScaleOption> options) {
  std::string current;
  for (const auto &option : options)
    if (option.Scale == value) current = Tr(option.Label);
  if (current.empty()) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.2fx", value);
    current = text;
  }
  bool changed = false;
  if (ImGui::BeginCombo(label, current.c_str())) {
    for (const auto &option : options) {
      const bool selected = option.Scale == value;
      if (ImGui::Selectable(Tr(option.Label), selected)) {
        value = option.Scale;
        changed = true;
      }
      if (selected) ImGui::SetItemDefaultFocus();
    }
    ImGui::EndCombo();
  }
  return changed;
}

class VideoSettingsPanel final : public Fast::Oot3d::GraphicsSettingsPanelTab {
public:
  explicit VideoSettingsPanel(std::filesystem::path config)
      : mConfig(std::move(config)), mBoot(VideoSettings::Load(mConfig)), mSettings(mBoot),
        mPack(::Oot3d::Renderer::TexturePackSettings::Load(mConfig)) {
    std::error_code error;
    PerfOverlayEnabled().store(std::filesystem::exists(mConfig / kPerfOverlayConfigName, error),
                               std::memory_order_relaxed);
    mPackFound->store(PackFolderExists(mPack.Folder), std::memory_order_relaxed);
    mGrass = Fast::Oot3d::ReadGrassSwitchMode(mConfig);
    mGrassDistance = Fast::Oot3d::ReadGrassSwitchDistance(mConfig);
    mGrassFill = Fast::Oot3d::ReadGrassSwitchFill(mConfig);
    mGrassStyle = Fast::Oot3d::ReadGrassSwitchStyle(mConfig);
    mGrassShapeIndex = static_cast<int>(Fast::Oot3d::GrassSwitchStyleShape(mGrassStyle));
    mGrassHeightIndex = static_cast<int>(Fast::Oot3d::GrassSwitchStyleHeight(mGrassStyle));
    if (const auto blend = Fast::Oot3d::ReadGrassSwitchPercent(mConfig, "grass_blend", 0, 100); blend)
      mGrassBlend = *blend;
    if (const auto density = Fast::Oot3d::ReadGrassSwitchPercent(mConfig, "grass_density", 25, 200); density)
      mGrassDensity = *density;
#if defined(__SWITCH__)
    SimpleShadowEnabled().store(ReadSimpleShadowEnabled(mConfig), std::memory_order_relaxed);
    SimpleShadowCutscenes().store(ReadSimpleShadowFlag(mConfig, kSimpleShadowCutscenesConfigName),
                                  std::memory_order_relaxed);
#endif
    // config/cpu_performance, gpu_performance and memory_performance apply at
    // start (the panel is created once, at window setup); all Standard opens
    // no apm session and no clkrst.
    mPerf = ReadPerformanceChoice(mConfig);
    if (DerivePerformanceMode(mPerf) != PerformanceMode::Off) mPerfStatus = ApplyPerformance(mPerf);
    mDrawDistance = ReadActorDrawDistance(mConfig);
    LiveActorDrawDistance().store(mDrawDistance, std::memory_order_relaxed);
    LiveDrawDistanceNativeGroups().store(ReadDrawDistanceNativeGroups(mConfig), std::memory_order_relaxed);
    mTextureFilter = Fast::Deko3d::ReadPicaTextureFilter(mConfig);
  }
  const char *Label() const noexcept override { return Tr("Video"); }
  void Draw() override {
    bool changed = ScaleCombo(Tr("Docked resolution"), mSettings.DockedScale, kDocked);
    changed |= ScaleCombo(Tr("Handheld resolution"), mSettings.HandheldScale, kHandheld);
    const char *const rates[] = {Tr("30 FPS"), Tr("60 FPS (interpolated)")};
    int rate = mSettings.Fps60 ? 1 : 0;
    bool rateChanged = false;
    if (ImGui::Combo("FPS", &rate, rates, 2)) {
      mSettings.Fps60 = rate == 1;
      changed = rateChanged = true;
    }
    const char *const drsModes[] = {Tr("Dynamic (default)"), Tr("Full")};
    int drsMode = mSettings.FullResolution60 ? 1 : 0;
    bool drsChanged = false;
    if (ImGui::Combo(Tr("Resolution at 60 FPS"), &drsMode, drsModes, 2)) {
      mSettings.FullResolution60 = drsMode == 1;
      changed = drsChanged = true;
    }
    const char *const upscalers[] = {Tr("FSR + sharpening (default)"), Tr("FSR without sharpening"),
                                     Tr("Linear (lightest)")};
    int upscaler = static_cast<int>(mSettings.Upscaler);
    const bool upscalerApplies = VideoSettings::UpscalerApplies(Fast::Deko3dRendererSelected());
    ImGui::BeginDisabled(!upscalerApplies);
    if (ImGui::Combo(Tr("Upscaling"), &upscaler, upscalers, 3)) {
      mSettings.Upscaler = static_cast<VideoSettings::Upscale>(upscaler);
      changed = true;
    }
    ImGui::EndDisabled();
    if (!upscalerApplies)
      ImGui::TextDisabled("%s", Tr(VideoSettings::kUpscalerDeko3dNote));
    const char *const filters[] = {Tr("Off"), Tr("4x (default)")};
    int anisotropy = mSettings.Anisotropy ? 1 : 0;
    if (ImGui::Combo(Tr("Anisotropic filter"), &anisotropy, filters, 2)) {
      mSettings.Anisotropy = anisotropy == 1;
      changed = true;
    }
    // Every file of this tab is written by the settings writer, off the game
    // thread (fast/oot3d/config_writer.h); the values apply at once.
    if (changed) Write("video", [settings = mSettings, config = mConfig] { return settings.Save(config).empty(); });
    // Both rates simulate at 30 Hz: the game applies the new one at its next
    // frame (oot3d_native_launch_frame_rate.h); config/fps60 keeps it.
    if (rateChanged) LiveFrameRate().Publish(mSettings.Fps60);
    // config/drs_60 likewise: the render thread reconfigures its pacing at
    // its next frame (oot3d_native_dynamic_resolution.h).
    if (drsChanged)
      LiveDynamicResolutionSixty().Publish(mSettings.FullResolution60
                                               ? DynamicResolutionSixtyMode::Full
                                               : DynamicResolutionSixtyMode::Dynamic);
    // The rest (resolution, upscaling, filter) is read at start.
    VideoSettings atStart = mSettings;
    atStart.Fps60 = mBoot.Fps60;
    atStart.FullResolution60 = mBoot.FullResolution60;
    if (Writer().Failed("video"))
      ImGui::TextWrapped(Tr("Could not write the video settings to config/."));
    else if (atStart != mBoot)
      ImGui::TextUnformatted(Tr("Saved. Close and reopen the game to apply the resolution, "
                                "upscaling and filter."));
    else
      ImGui::TextDisabled(Tr("Values in use."));
    ImGui::TextDisabled(Tr("FPS applies at once; the game keeps 30 steps a second either way."));
    ImGui::TextDisabled(Tr("Resolution at 60 FPS applies at once. Dynamic lowers the resolution in busy "
                           "rooms to keep 60 FPS. Full keeps the full resolution (handheld 3x, docked "
                           "the docked setting); where a frame between two game steps would not fit, it "
                           "is drawn one step lower (0.25) instead of being skipped. The real frame rate "
                           "can still drop where even that is too slow at the Standard GPU clock; GPU "
                           "clock High helps."));
    // Applies at once (RunFrame reads the flag every frame); the file keeps
    // it for the next start.
    ImGui::Separator();
    bool overlay = PerfOverlayEnabled().load(std::memory_order_relaxed);
    if (ImGui::Checkbox(Tr("Performance overlay (FPS, speed, clocks)"), &overlay)) {
      PerfOverlayEnabled().store(overlay, std::memory_order_relaxed);
      Write(kPerfOverlayConfigName, [config = mConfig, overlay] { return SaveOverlay(config, overlay); });
    }
    if (Writer().Failed(kPerfOverlayConfigName))
      ImGui::TextWrapped(Tr("Could not write config/%s."), kPerfOverlayConfigName);
    DrawPerformance();
    DrawDrawDistance();
    DrawTextureFilter();
    DrawTexturePack();
    DrawGrass();
    DrawSimpleShadow();
    DrawLighting();
  }

private:
  // config/fps_counter: present = overlay on.
  static bool SaveOverlay(const std::filesystem::path &config, bool enabled) {
    std::error_code error;
    if (!enabled) {
      std::filesystem::remove(config / kPerfOverlayConfigName, error);
      return !error;
    }
    std::filesystem::create_directories(config, error);
    std::ofstream file(config / kPerfOverlayConfigName, std::ios::trunc);
    return static_cast<bool>(file);
  }

  static Fast::Oot3d::ConfigWriter &Writer() { return Fast::Oot3d::SettingsConfigWriter(); }
  // A write of config file(s) `key`, on the settings writer's thread.
  static void Write(std::string key, Fast::Oot3d::ConfigWriter::Write write) {
    Writer().Submit(std::move(key), std::move(write));
  }

  // L3+R3 > Video > Performance mode (oot3d_switch_performance.h): the mode
  // row sets all three clocks, each clock row its own file; applied at once
  // and at start.
  void DrawPerformance() {
    ImGui::Separator();
    PerformanceChoice choice = mPerf;
    const PerformanceMode mode = DerivePerformanceMode(mPerf);
    if (ImGui::BeginCombo(Tr("Performance mode"), PerformanceModeName(mode))) {
      if (ImGui::Selectable(Tr("Off"), mode == PerformanceMode::Off)) choice = {false, false, false};
      if (ImGui::Selectable(Tr("On"), mode == PerformanceMode::On)) choice = {true, true, true};
      ImGui::EndCombo();
    }
    const char *const cpu[] = {Tr("Standard (1020 MHz)"), Tr("High (1224 MHz)")};
    const char *const gpu[] = {Tr("Standard (307 MHz)"), Tr("High (460.8 MHz)")};
    const char *const memory[] = {Tr("Standard (1331 MHz)"), Tr("High (1600 MHz)")};
    int value = choice.Cpu ? 1 : 0;
    if (ImGui::Combo(Tr("CPU clock"), &value, cpu, 2)) choice.Cpu = value == 1;
    value = choice.Gpu ? 1 : 0;
    if (ImGui::Combo(Tr("GPU clock"), &value, gpu, 2)) choice.Gpu = value == 1;
    value = choice.Memory ? 1 : 0;
    if (ImGui::Combo(Tr("Memory clock"), &value, memory, 2)) choice.Memory = value == 1;
    if (choice != mPerf) {
      mPerf = choice;
      Write("performance", [config = mConfig, choice = mPerf] { return SavePerformanceChoice(config, choice) == nullptr; });
      mPerfStatus = ApplyPerformance(mPerf);
    }
    if (Writer().Failed("performance"))
      ImGui::TextWrapped(Tr("Could not write the performance clocks to config/."));
    if (mPerfStatus.ApmAttempted && !mPerfStatus.ApmAvailable)
      ImGui::TextWrapped(Tr("GPU and memory unavailable: %s refused (0x%X); those clocks are unchanged."),
                         mPerfStatus.ApmFailedStep, mPerfStatus.ApmResult);
    // The CPU request changes after the choice (an override found later).
    const PerformanceStatus now = CurrentPerformanceStatus();
    // Split screen asks for CPU High too (SplitScreenClocks).
    const bool cpuHigh = mPerf.Cpu || now.SplitHigh;
    if (cpuHigh && now.CpuUnavailable)
      ImGui::TextWrapped(Tr("CPU High unavailable: %s refused (0x%X); the CPU clock is unchanged."),
                         now.CpuFailedStep, now.CpuResult);
    else if (cpuHigh && now.CpuOverridden)
      ImGui::TextWrapped(Tr("CPU: another tool (sys-clk?) keeps setting %u MHz; the game leaves the CPU clock to it."),
                         static_cast<unsigned>((now.CpuForeignHz + 500000U) / 1000000U));
    if (now.SplitHigh)
      ImGui::TextWrapped(Tr("Split screen: High clocks while player 2 plays (handheld); your choice again once "
                            "player 2 leaves."));
    ImGui::TextDisabled(Tr("More battery use. CPU High is above the clock Nintendo gives games; GPU High and Memory "
                           "High are official handheld settings (docked already runs them faster)."));
  }

  // config/draw_distance (oot3d_draw_distance_config.h, SWITCH_PORT.md "Draw
  // distance"): applied at once (the game thread reads the published choice
  // every frame).
  void DrawDrawDistance() {
    ImGui::Separator();
    const char *const choices[] = {Tr("Original (default)"), Tr("Far (2x)"), Tr("Farther (3x)"), Tr("Maximum (5x)")};
    int choice = static_cast<int>(mDrawDistance);
    if (ImGui::Combo(Tr("Draw distance"), &choice, choices, 4)) {
      mDrawDistance = static_cast<ActorDrawDistance>(choice);
      LiveActorDrawDistance().store(mDrawDistance, std::memory_order_relaxed);
      Write(kDrawDistanceConfigName,
            [config = mConfig, choice = mDrawDistance] { return SaveActorDrawDistance(config, choice); });
    }
    if (Writer().Failed(kDrawDistanceConfigName))
      ImGui::TextWrapped(Tr("Could not write config/%s."), kDrawDistanceConfigName);
    ImGui::TextDisabled(Tr("Applies at once. How far away trees, signs, people and enemies are drawn. "
                           "Original: the game's own distance, so they appear as Link comes near. The "
                           "others draw them from farther away (up to 32 more at a time), and the trees "
                           "and bushes that grow around a tree appear with it. Far away they are only "
                           "drawn: they may stand still until Link comes near, as they would in "
                           "Original. Costs some CPU time in busy places."));
  }

  // config/texture_filter (gfx_deko3d_texture_filter.h, issue #25): applied
  // at once (the renderer picks each draw's sampler from the published choice
  // at its next frame, both halves of split screen).
  void DrawTextureFilter() {
    ImGui::Separator();
    using Fast::Deko3d::PicaTextureFilter;
    const char *const filters[] = {Tr("Linear (default)"), Tr("Nearest (sharp pixels)")};
    int filter = mTextureFilter == PicaTextureFilter::Nearest ? 1 : 0;
    ImGui::BeginDisabled(!Fast::Deko3dRendererSelected());
    if (ImGui::Combo(Tr("Texture filter"), &filter, filters, 2)) {
      mTextureFilter = filter == 1 ? PicaTextureFilter::Nearest : PicaTextureFilter::Linear;
      Fast::Deko3d::PublishPicaTextureFilter(mTextureFilter);
      Write(Fast::Deko3d::kTextureFilterConfigName, [config = mConfig, choice = mTextureFilter] {
        return Fast::Deko3d::SavePicaTextureFilter(config, choice);
      });
    }
    ImGui::EndDisabled();
    if (Writer().Failed(Fast::Deko3d::kTextureFilterConfigName))
      ImGui::TextWrapped(Tr("Could not write config/%s."), Fast::Deko3d::kTextureFilterConfigName);
    ImGui::TextDisabled(Tr("Applies at once. Linear smooths the textures as the game does. Nearest draws the "
                           "world's and characters' textures (HD textures too) as sharp, blocky pixels; the HUD, "
                           "menus and text stay smooth. deko3d renderer only."));
  }

  // HD textures (config/texture_pack) and their size cap
  // (config/texture_pack_scale): applied by the deko3d renderer at the start
  // of its next frame; the files are written, and the pack folder looked for,
  // on the settings writer's thread (test.15: 117-157 ms game-thread frames).
  void DrawTexturePack() {
    ImGui::Separator();
    bool changed = ImGui::Checkbox(Tr("HD textures (texture pack)"), &mPack.Enabled);
    // The sizes this pack has (azahar_pack_scale.h): this start's measure once
    // the pack worker has one, else the last measure remembered in
    // config/texture_pack_sizes (with HD textures off too), else all of them.
    const uint32_t largest = ::Oot3d::Renderer::TexturePackMenuLargest(
        ::Oot3d::Renderer::AzaharTexturePackRuntime::Instance().LargestImageScale(), mRememberedSizes);
    if (largest != mScaleMenuLargest || mPack.MaxScale != mScaleMenuCap || mScaleMenu.Choices.empty()) {
      mScaleMenu = ::Oot3d::Renderer::MakeTexturePackScaleMenu(mPack.MaxScale, largest);
      mScaleMenuLargest = largest;
      mScaleMenuCap = mPack.MaxScale;
    }
    const char *current =
        mScaleMenu.Selected >= 0 ? mScaleMenu.Choices[static_cast<size_t>(mScaleMenu.Selected)].Label.c_str()
                                 : Tr("Custom");
    if (ImGui::BeginCombo(Tr("HD texture size"), current)) {
      for (size_t index = 0; index < mScaleMenu.Choices.size(); ++index) {
        const auto &choice = mScaleMenu.Choices[index];
        // A cap above the pack's largest shows the largest selected: picking
        // it again leaves config/texture_pack_scale as it is.
        const bool selected = static_cast<int>(index) == mScaleMenu.Selected;
        if (ImGui::Selectable(choice.Label.c_str(), selected) && !selected) {
          changed = true;
          mPack.MaxScale = choice.Scale;
        }
        if (selected) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    if (changed) {
      ::Oot3d::Renderer::LiveTexturePackSettings().Publish(mPack);
      Write(::Oot3d::Renderer::kTexturePackConfigName, [settings = mPack, config = mConfig, found = mPackFound] {
        const bool written = settings.Save(config).empty();
        found->store(PackFolderExists(settings.Folder), std::memory_order_relaxed);
        return written;
      });
    }
    if (!mPackFound->load(std::memory_order_relaxed))
      ImGui::TextWrapped(Tr("No texture pack found in %s."),
                         ::Oot3d::Renderer::TexturePackDisplayFolder(mPack.Folder).c_str());
    if (Writer().Failed(::Oot3d::Renderer::kTexturePackConfigName))
      ImGui::TextWrapped(Tr("Could not write config/%s or %s."), ::Oot3d::Renderer::kTexturePackConfigName,
                         ::Oot3d::Renderer::kTexturePackScaleConfigName);
    if (mScaleMenuLargest != 0U)
      ImGui::TextDisabled(Tr("Only the sizes this pack has: its world and character textures go up to %ux "
                             "(the HUD stays at most 3x)."),
                          mScaleMenuLargest);
    ImGui::TextDisabled(Tr("Applies at once. Larger sizes use more memory and GPU time."));
  }

  // config/simple_shadow (oot3d_simple_shadow.h): "off" = off, on by default,
  // applied at once. Only the deko3d backend draws the body, so only the Switch has it.
  // config/simple_shadow_cutscenes: whether cutscenes keep it, applied at once.
  void DrawSimpleShadow() {
#if defined(__SWITCH__)
    ImGui::Separator();
    bool simpleShadow = SimpleShadowEnabled().load(std::memory_order_relaxed);
    if (ImGui::Checkbox(Tr("Simple shadow"), &simpleShadow)) {
      SimpleShadowEnabled().store(simpleShadow, std::memory_order_relaxed);
      Write(kSimpleShadowConfigName, [config = mConfig, simpleShadow] {
        return SaveSimpleShadowEnabled(config, simpleShadow);
      });
    }
    bool cutscenes = SimpleShadowCutscenes().load(std::memory_order_relaxed);
    if (ImGui::Checkbox(Tr("Shadow in cutscenes"), &cutscenes)) {
      SimpleShadowCutscenes().store(cutscenes, std::memory_order_relaxed);
      Write(kSimpleShadowCutscenesConfigName, [config = mConfig, cutscenes] {
        return SaveSimpleShadowFlag(config, kSimpleShadowCutscenesConfigName, cutscenes);
      });
    }
    for (const char *name : {kSimpleShadowConfigName, kSimpleShadowCutscenesConfigName})
      if (Writer().Failed(name)) ImGui::TextWrapped(Tr("Could not write config/%s."), name);
    ImGui::TextDisabled(Tr("On by default, applies at once. Link's whole body casts his shadow along the scene's light, "
                           "instead of the two spots under his feet (Single Screen Experience's Simple "
                           "shadows). deko3d renderer only; it costs some GPU time."));
    ImGui::TextDisabled(Tr("It lies on whatever is under and behind Link, slopes, steps and walls included, and "
                           "ends at a ledge (the log's dkperf lines: shadow_decal_ms). Cutscenes keep the game's foot "
                           "shadows unless Shadow in cutscenes is on."));
#endif
  }

  // config/grass (SWITCH_PORT.md, "Grass on deko3d"): off, measure only
  // (placements and the grass: line, nothing drawn) or drawn. Applied at
  // once: off clears the grass, on grows it in (its budgets follow the
  // FPS at once). config/grass_distance: how far it reaches, the same way.
  void DrawGrass() {
    ImGui::Separator();
    using Fast::Oot3d::GrassSwitchMode;
    // "Measure only" (placements logged, nothing drawn) is a build for
    // measuring cost, not a look: stable players only ever see Off/On. A
    // config/grass = placements saved by a dev build stays read by the
    // renderer (the stable combo shows it as On, its closest look).
    const bool isDevBuild = Oot3dNativeGame::BuildNumber() == 0; // "0.1.0-dev", build 0
    const char *const allModes[] = {Tr("Off (default)"), Tr("Measure only (log, not drawn)"), Tr("On (drawn)")};
    const char *const stableModes[] = {Tr("Off (default)"), Tr("On (drawn)")};
    const char *const *modes = isDevBuild ? allModes : stableModes;
    const int modeCount = isDevBuild ? 3 : 2;
    int mode = isDevBuild ? static_cast<int>(mGrass) : (mGrass == GrassSwitchMode::Off ? 0 : 1);
    if (ImGui::Combo(Tr("Grass"), &mode, modes, modeCount)) {
      mGrass = isDevBuild ? static_cast<GrassSwitchMode>(mode)
                          : (mode == 0 ? GrassSwitchMode::Off : GrassSwitchMode::Draw);
      Write("grass", [config = mConfig, mode = mGrass] { return Fast::Oot3d::SaveGrassSwitchMode(config, mode); });
      Fast::Oot3d::PublishGrassSwitchMode(mGrass);
    }
    if (Writer().Failed("grass"))
      ImGui::TextWrapped(Tr("Could not write config/grass."));
    ImGui::TextDisabled(Tr("deko3d renderer only. Applied at once: Off clears the grass, On grows it in as grounds are "
                           "placed. Drawn grass costs GPU time; with 30 FPS it reaches farther."));
    // config/grass_style (SWITCH_PORT.md "Grass style", GitHub issue #26):
    // applied at once (the renderer takes the published choice at its next
    // frame; each ground's grass is placed again for the new size). Two
    // pickers, one blade shape and one height band; the file holds the
    // style they compose (Default = straight tall, the absent file).
    Fast::Oot3d::GrassSwitchShape shape = Fast::Oot3d::GrassSwitchStyleShape(mGrassStyle);
    Fast::Oot3d::GrassSwitchHeight height = Fast::Oot3d::GrassSwitchStyleHeight(mGrassStyle);
    const char *const shapes[] = {Tr("Straight (one flat blade, the port's own)"),
                                  Tr("Curved (bent blades, like the PC version)")};
    const char *const heights[] = {Tr("Short (about ankle height)"), Tr("Medium (knee height)"),
                                   Tr("Tall (waist height, the default)")};
    const bool shapeChanged = ImGui::Combo(Tr("Grass shape"), &mGrassShapeIndex, shapes, 2);
    const bool heightChanged = ImGui::Combo(Tr("Grass height"), &mGrassHeightIndex, heights, 3);
    if (shapeChanged || heightChanged) {
      shape = static_cast<Fast::Oot3d::GrassSwitchShape>(mGrassShapeIndex);
      height = static_cast<Fast::Oot3d::GrassSwitchHeight>(mGrassHeightIndex);
      mGrassStyle = Fast::Oot3d::ComposeGrassSwitchStyle(shape, height);
      Write("grass_style", [config = mConfig, style = mGrassStyle] {
        return Fast::Oot3d::SaveGrassSwitchStyle(config, style);
      });
      Fast::Oot3d::PublishGrassSwitchStyle(mGrassStyle);
    }
    if (Writer().Failed("grass_style"))
      ImGui::TextWrapped(Tr("Could not write config/grass_style."));
    ImGui::TextDisabled(Tr("Applies at once; the grass around Link grows back in its new shape within a moment. "
                           "Curved blades cost more GPU time than straight ones: open areas like Hyrule "
                           "Field can drop below 60 FPS."));
    // config/grass_blend and config/grass_density (user request after the
    // style family, SWITCH_PORT.md "Grass styles"): the dials over any
    // style, applied at once through the same live path (density re-keys
    // the placements, blend only recolours). Absent: the style's own
    // number; moving the dial back to it removes the file.
    const int styleBlend = Fast::Oot3d::GrassSwitchStyleBlendPercent(mGrassStyle);
    int blend = mGrassBlend >= 0 ? mGrassBlend : styleBlend;
    if (ImGui::SliderInt(Tr("Grass blend"), &blend, 0, 100, "%d%%")) {
      mGrassBlend = blend;
      Write("grass_blend", [config = mConfig, blend, styleBlend] {
        return Fast::Oot3d::SaveGrassSwitchPercent(config, "grass_blend", blend, blend == styleBlend);
      });
      Fast::Oot3d::PublishGrassSwitchBlend(blend);
    }
    if (Writer().Failed("grass_blend"))
      ImGui::TextWrapped(Tr("Could not write config/grass_blend."));
    int density = mGrassDensity >= 0 ? mGrassDensity : 100;
    if (ImGui::SliderInt(Tr("Grass density"), &density, 25, 200, "%d%%")) {
      mGrassDensity = density;
      Write("grass_density", [config = mConfig, density] {
        return Fast::Oot3d::SaveGrassSwitchPercent(config, "grass_density", density, density == 100);
      });
      Fast::Oot3d::PublishGrassSwitchDensity(density);
    }
    if (Writer().Failed("grass_density"))
      ImGui::TextWrapped(Tr("Could not write config/grass_density."));
    ImGui::TextDisabled(Tr("Blend: how much each blade takes the ground's colour under it (0 = the preset's "
                           "own greens, 100 = fully the ground). Density: how many tufts grow per m2; over "
                           "100 the screen's cap thins them evenly, so it costs draw time, not memory."));
    // Far was removed after test.15 (SWITCH_PORT.md "Grass distance: Near
    // and Whole area"); a saved "far" reads as Whole area.
    const char *const distances[] = {Tr("Near (default)"), Tr("Whole area")};
    int distance = static_cast<int>(mGrassDistance);
    if (ImGui::Combo(Tr("Grass distance"), &distance, distances, 2)) {
      mGrassDistance = static_cast<Fast::Oot3d::GrassSwitchDistance>(distance);
      Write("grass_distance", [config = mConfig, distance = mGrassDistance] {
        return Fast::Oot3d::SaveGrassSwitchDistance(config, distance);
      });
      Fast::Oot3d::PublishGrassSwitchDistance(mGrassDistance);
    }
    if (Writer().Failed("grass_distance"))
      ImGui::TextWrapped(Tr("Could not write config/grass_distance."));
    ImGui::TextDisabled(Tr("Applies at once. Near: full density to 10 m (16 m at 30 FPS), thinner beyond. "
                           "Whole area adds distant grass in open places like Hyrule Field; in small areas "
                           "like Kokiri Forest it looks the same as Near. In Hyrule Field it costs up to "
                           "about 1.5 ms more GPU time per frame."));
    // config/grass_lod is no longer a menu option (the user, 12/21: the
    // alternative was only ever a comparison build): Levels stays on, the
    // absent-file default; a config/grass_lod that says "0" still parses.
    // config/grass_fill (SWITCH_PORT.md "Grass on deko3d: nothing grows near
    // Link"): applied at once (the renderer's next cull takes the choice).
    const char *const fills[] = {Tr("Fixed (nothing grows near Link; default)"), Tr("Grows in (as you walk)")};
    int fill = mGrassFill ? 0 : 1;
    if (ImGui::Combo(Tr("Grass near Link"), &fill, fills, 2)) {
      mGrassFill = fill == 0;
      Write("grass_fill", [config = mConfig, fill = mGrassFill] { return Fast::Oot3d::SaveGrassSwitchFill(config, fill); });
      Fast::Oot3d::PublishGrassSwitchFill(mGrassFill);
    }
    if (Writer().Failed("grass_fill"))
      ImGui::TextWrapped(Tr("Could not write config/grass_fill."));
    ImGui::TextDisabled(Tr("Applies at once. Fixed: the same extra tufts around Link wherever he walks, at full "
                           "height; farther away they narrow out. Grows in: the tufts near Link grow out of the "
                           "ground as he comes near instead."));
  }

  // The lighting model (graphics settings: Modern = per-pixel, toon bands
  // or native), saved to config/lighting and applied at once; the renderer
  // and Lighting > Scene lights read the same settings. A shader the pack
  // lacks keeps its native look.
  void DrawLighting() {
    ImGui::Separator();
    auto &graphics = Fast::Oot3d::GraphicsSettingsRuntime::Instance();
    const auto current = graphics.Snapshot();
    const bool modernAvailable =
        graphics.Capabilities().Get(Fast::Oot3d::GraphicsCapability::NativeSurfaceLighting).Available;
    const char *const modes[] = {Tr("Native"), Tr("Toon bands"), Tr("Per-pixel (Modern model, default)")};
    int mode = static_cast<int>(Fast::Deko3d::LightingModeOf(current));
    if (ImGui::Combo(Tr("Lighting"), &mode, modes, 3)) {
      const auto chosen = static_cast<Fast::Deko3d::LightingMode>(mode);
      const auto validation = graphics.Apply(Fast::Deko3d::WithLightingMode(current, chosen), false);
      const auto applied = Fast::Deko3d::LightingModeOf(graphics.Snapshot());
      Write("lighting", [config = mConfig, applied] { return Fast::Deko3d::SaveLightingMode(config, applied).empty(); });
      if (applied != chosen && !validation.Issues.empty()) mLightingIssue = validation.Issues.front().Message;
      else mLightingIssue.clear();
    }
    if (Writer().Failed("lighting"))
      ImGui::TextWrapped(Tr("Could not write config/lighting."));
    if (!mLightingIssue.empty())
      ImGui::TextWrapped(Tr("Not applied: %s"), mLightingIssue.c_str());
    else if (!modernAvailable)
      ImGui::TextWrapped(Tr("Per-pixel needs the deko3d renderer and its shadercache/deko3d.pack."));
    ImGui::TextDisabled(Tr("deko3d renderer. Applies at once, at 30 or 60 FPS. Per-pixel, the default, is the Modern "
                           "lighting model of Lighting > Scene lights; it costs about 1-2.5 ms of GPU per frame: at "
                           "60 FPS busy rooms may drop frames. Native is the 3DS's own lighting and costs the least."));
  }

  static bool PackFolderExists(const std::string &folder) {
    std::error_code error;
    return std::filesystem::is_directory(folder, error);
  }

  std::filesystem::path mConfig;
  VideoSettings mBoot;
  VideoSettings mSettings;
  ::Oot3d::Renderer::TexturePackSettings mPack;
  // Set by the writer's thread after each HD textures change.
  std::shared_ptr<std::atomic<bool>> mPackFound = std::make_shared<std::atomic<bool>>(false);
  ::Oot3d::Renderer::TexturePackScaleMenu mScaleMenu;
  uint32_t mScaleMenuLargest = 0;
  uint32_t mScaleMenuCap = 0;
  // config/texture_pack_sizes as this start found it (read once: the pack
  // worker's measure takes over when it has one).
  std::optional<::Oot3d::Renderer::PackScaleRecord> mRememberedSizes =
      ::Oot3d::Renderer::ReadPackScaleRecord(mConfig / ::Oot3d::Renderer::kTexturePackSizesName);
  Fast::Oot3d::GrassSwitchMode mGrass = Fast::Oot3d::GrassSwitchMode::Off;
  Fast::Oot3d::GrassSwitchDistance mGrassDistance = Fast::Oot3d::GrassSwitchDistance::Near;
  bool mGrassFill = true;
  Fast::Oot3d::GrassSwitchStyle mGrassStyle = Fast::Oot3d::GrassSwitchStyle::Default;
  int mGrassShapeIndex = 0;  // the shape picker (0 straight, 1 curved)
  int mGrassHeightIndex = 2; // the height picker (0 short, 1 medium, 2 tall)
  int mGrassBlend = -1;   // config/grass_blend percent, -1: the style's own
  int mGrassDensity = -1; // config/grass_density percent, -1: 100
  std::string mLightingIssue;
  PerformanceChoice mPerf;
  PerformanceStatus mPerfStatus;
  ActorDrawDistance mDrawDistance = kDefaultActorDrawDistance;
  Fast::Deko3d::PicaTextureFilter mTextureFilter = Fast::Deko3d::PicaTextureFilter::Linear;
};
} // namespace
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateVideoSettingsPanel(std::filesystem::path config) {
  return std::make_shared<VideoSettingsPanel>(std::move(config));
}
} // namespace Oot3dNativeGame
