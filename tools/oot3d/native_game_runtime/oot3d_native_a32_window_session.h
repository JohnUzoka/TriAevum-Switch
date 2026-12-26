#pragma once

// The native A32 window session: one run of the game window, from setup through the frame loop to the
// runtime summary. Methods: oot3d_native_a32_window.cpp (driver and guest-run helpers), _setup.cpp,
// _frame.cpp (frame loop and renderer side) and _savestate.cpp.

#include "three_ds_sdl_controller.h"
#include "mm3d_name_entry.h"
#include "mm3d_controls.h"
#include "oot3d_prebackend_budget.h"
#include "oot3d_cpu_phase_probe.h"
#include "oot3d_saria_pause_prompts.h"
#include "fast/renderer/frame_time_distribution.h"
#include "fast/renderer/slow_frame_samples.h"
#include "fast/renderer3ds/pica_program_preparation.h"
#include "fast/renderer3ds/slow_step_trace.h"
#include "oot3d_native_preparation_screen.h"
#include "oot3d_input_bench.h"
#include "oot3d_game_language_panel.h"
#include "oot3d_gameplay_options_log.h"
#include "oot3d_graphics_settings_schedule.h"
#include "oot3d_scene_environment.h"
#include "oot3d_savestate_library.h"
#include "oot3d_savestate_panel.h"
#include "oot3d_savestate_settings.h"
#ifdef OOT3D_WHOLE_AOT_PRODUCT_MODE
#include "oot3d_native_crash_diagnostics.h"
#endif

#include "oot3d_a32_provenance.h"
#include "oot3d_demo_host_context.h"
#include "oot3d_demo_host_io.h"
#include "oot3d_demo_host_screenshot.h"
#include "oot3d_demo_host_window_timing.h"
#include "oot3d_legacy_ui_adapters.h"
#include "oot3d_n64_ui_renderer.h"
#include "oot3d_native_a32_ctr_host.h"
#include "oot3d_native_a32_dsp_hle.h"
#include "oot3d_host_audio_resampler.h"
#include "oot3d_host_audio_stream.h"
#include "oot3d_native_a32_dsp_memory_adapter.h"
#include "oot3d_native_a32_process_image.h"
#include "oot3d_native_a32_registry.h"
#include "oot3d_native_a32_savestate.h"
#include "oot3d_native_a32_second_core.h"
#include "oot3d_native_a32_scene_view.h"
#include "oot3d_native_actor_interactions.h"
#include "fast/oot3d/grass_interaction_bridge.h"
#include "fast/oot3d/gl_widescreen_menu_policy.h"
#include "oot3d_native_a32_timing_probe.h"
#include "oot3d_native_compiled_functions.h"
#include "oot3d_native_guest_profile.h"
#include "oot3d_native_controls_settings_panel.h"
#include "oot3d_native_frame_rate.h"
#include "oot3d_native_cadence_governor.h"
#include "oot3d_native_dynamic_resolution.h"
#include "oot3d_native_interpolation_pacing.h"
#include "oot3d_native_reduced_replay.h"
#include "oot3d_native_launch_frame_rate.h"
#include "oot3d_native_rate_pacing.h"
#include "oot3d_native_game_bootstrap.h"
#include "oot3d_native_mass_aot.h"
#include "oot3d_native_pcm_diagnostics.h"
#include "oot3d_native_presentation_pacer.h"
#include "oot3d_split_screen_join.h"
#include "oot3d_split_view_cadence.h"
#include "oot3d_splitscreen_probe.h"
#include "oot3d_native_pica_frontend.h"
#include "oot3d_native_pica_composition.h"
#include "oot3d_native_pica_presentation_scheduler.h"
#include "oot3d_native_render_command_stream.h"
#include "oot3d_native_pica_semantic_trace.h"
#include "oot3d_native_pica_submission.h"
#include "oot3d_native_pica_visual_frame.h"
#include "oot3d_native_pica_visual_savestate.h"
#include "oot3d_native_pica_vulkan_bridge.h"
#include "oot3d_native_pica_vulkan_plan.h"
#include "oot3d_native_pica_deferred_plan.h"
#include "oot3d_native_offload.h"
#include "oot3d_native_status_file.h"
#include "oot3d_hitch_recorder.h"
#include "oot3d_native_guest_fault_report.h"
#include "oot3d_frame_spike_log.h"
#include "oot3d_vsync_clock.h"
#include "oot3d_native_player_temporal_bridge.h"
#include "oot3d_native_scenario_bootstrap.h"
#include "oot3d_native_temporal_event_ledger.h"
#include "oot3d_native_true_aot_blocks.h"
#include "oot3d_native_ui_lifecycle_bridge.h"
#include "oot3d_native_ui_texture_provider.h"
#include "oot3d_top_screen_ocarina_text_runtime.h"
#include "oot3d_top_screen_menu_cadence.h"
#include "oot3d_native_whole_aot_runtime.h"
#ifdef OOT3D_NATIVE_DIRECT_AOT_PLUGIN
#include "oot3d_native_direct_aot.h"
#endif
#include "oot3d_top_screen_camera_guest.h"
#include "oot3d_top_screen_controls.h"
#include "oot3d_top_screen_frontend_composition.h"
#include "oot3d_top_screen_gameplay_actions.h"
#include "oot3d_top_screen_gameplay_action_consumer.h"
#include "oot3d_top_screen_item_guest.h"
#include "oot3d_top_screen_item_dispatch.h"
#include "oot3d_top_screen_input_cadence.h"
#include "oot3d_top_screen_items_hint.h"
#include "oot3d_top_screen_settings_panel.h"
#include "oot3d_top_screen_texture_overrides.h"
#include "oot3d_native_hd_font_runtime.h"
#include "oot3d_top_screen_texture_runtime.h"
#include "oot3d_typed_gameplay_bridge.h"

#include "fast/Fast3dGui.h"
#include "fast/Fast3dWindow.h"
#include "fast/oot3d/graphics_settings_persistence.h"
#include "fast/oot3d/graphics_settings_runtime.h"
#include "fast/oot3d/graphics_settings_window.h"
#include "fast/oot3d/perspective_fov_policy.h"
#include "fast/oot3d/presentation_pacing_policy.h"
#include "fast/oot3d/title_render_backend.h"
#include "ship/Context.h"
#include "ship/audio/Audio.h"
#include "ship/audio/AudioPlayer.h"
#include "ship/controller/controldeck/ControlDeck.h"
#include "ship/controller/controldevice/controller/mapping/keyboard/KeyboardScancodes.h"
#include "ship/controller/physicaldevice/ConnectedPhysicalDeviceManager.h"
#include "ship/controller/physicaldevice/GlobalSDLDeviceSettings.h"
#include "ship/window/gui/Gui.h"

#include <SDL2/SDL.h>
#include <imgui.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <Windows.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

#include "oot3d_native_a32_window_shared.h"
#include "oot3d_native_a32_window_player_two.h"
#include "oot3d_native_a32_window_stats.h"
#include "oot3d_remember_save_location.h"
#if defined(TRIAEVUM_DEVELOPER_TOOLS)
#include "oot3d_dev_tools_panel.h"
#include "oot3d_dev_warp.h"
#include "oot3d_dev_emitter_inventory.h"
#include "oot3d_dev_lab.h"
#endif

namespace Oot3dA32Window {

#if defined(__SWITCH__)
inline size_t gSwitchBlockHookCount = 0U;
inline bool gSwitchBlockHooksSorted = false;
inline bool gSwitchBlockHooksContainProcessEntry = false;
inline uint64_t gSwitchRuntimeHostFrames = 0U;
inline uint32_t gSwitchRuntimeGuestFrames = 0U;
inline std::string gSwitchUiProfile = "unknown";
inline std::string gSwitchGameplayTiming = "unknown";
inline std::string gSwitchControlProfile = "unknown";
inline uint32_t gSwitchPresentationRateHz = 0U;
inline bool gSwitchVisualInterpolation = false;
inline bool gSwitchTopScreen211Assets = false;
inline uint32_t gSwitchWholeAotBlockBudget = 0U;
inline uint64_t gSwitchWholeAotBlockLimitExits = 0U;
inline bool gSwitchPicaGeometryCacheEnabled = false;
inline uint64_t gSwitchPicaGeometryPersistentDraws = 0U;
inline uint64_t gSwitchPicaGeometryPersistentUploads = 0U;
inline uint64_t gSwitchPicaGeometryRegistryEntries = 0U;
inline bool gSwitchPicaGeometryCacheObserved = false;

// boot-status.txt (oot3d_native_status_file.h): Write on this thread, Post
// through the service thread (config/async_status_writes).
void WriteSwitchBootStage(const char* stage);
void PostSwitchBootStage(const char* stage);
#endif

inline double SecondsSince(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start)
      .count();
}

// Runs the guest until it waits. `betweenRuns` (optional) runs between two
// Run() calls that yielded: the second core's DSP pump.
Oot3dNativeGame::NativeA32ProcessRunResult
RunUntilGuestWait(Oot3dNativeGame::NativeA32Process &process,
                  uint32_t wholeAotBlockBudget,
                  const std::function<void()> *betweenRuns = nullptr);

void RequireRunnableGuest(
    const Oot3dNativeGame::NativeA32ProcessRunResult &result);

void WriteA32BlockTrace(const std::filesystem::path &path,
                        const NativeWidescreenProjectionState &runtime);

class ScopedA32BlockTraceWriter final {
 public:
  ScopedA32BlockTraceWriter(
      const std::filesystem::path &path,
      const NativeWidescreenProjectionState &runtime)
      : Path(path), Runtime(runtime) {}

  ~ScopedA32BlockTraceWriter() {
    if (Written || Path.empty()) {
      return;
    }
    try {
      Write();
    } catch (const std::exception &exception) {
      std::cerr << "oot3d_native_game: failed to preserve A32 fault trace: "
                << exception.what() << '\n';
    }
  }

  void Write() {
    if (Written || Path.empty()) {
      return;
    }
    WriteA32BlockTrace(Path, Runtime);
    Written = true;
  }

 private:
  std::filesystem::path Path;
  const NativeWidescreenProjectionState &Runtime;
  bool Written = false;
};

// One run of the native A32 window. The members are the former locals of RunOot3dNativeA32Window, in
// declaration order and with their names: Setup() is the code before the frame loop, RunFrame() its body
// and Finish() the code after it; the setup's lambdas are member functions. A member constructed with
// arguments lives in `<name>Storage` and is emplaced where the local was declared; a reference lives in
// `<name>Pointer`. Methods bind `<name>` to either on entry, so the bodies read as before.
class NativeA32WindowSession {
public:
  explicit NativeA32WindowSession(const Oot3dNativeGameLaunch &launch) : launch(launch) {}
  // Stops the renderer before any member dies (also when Run throws).
  ~NativeA32WindowSession();
  NativeA32WindowSession(const NativeA32WindowSession &) = delete;
  NativeA32WindowSession &operator=(const NativeA32WindowSession &) = delete;

  void Run();

private:
  struct CopyWriteObserverLifetime {
    Oot3dNativeGame::NativeA32Memory& Memory;
    ~CopyWriteObserverLifetime() { Memory.SetWriteObserver({}); }
  };

  struct PhysicalMemoryAccessLifetime {
    Fast::Renderer3ds::PicaRenderBackend& Backend;
    ~PhysicalMemoryAccessLifetime() { Backend.SetPicaPhysicalMemoryAccess({}, {}, {}, {}, {}); }
  };

  struct RenderStreamStop {
    Oot3dNativeGame::NativeRenderCommandStream& Stream;
    ~RenderStreamStop() {
      try {
        Stream.SetMode(Oot3dNativeGame::NativeRenderCommandStream::Mode::Inline);
      } catch (...) {
      }
    }
  };

  struct GuiRendererRoutingReset {
    Fast::Fast3dGui* Gui;
    ~GuiRendererRoutingReset() {
      if (Gui != nullptr) Gui->SetRendererRouting({});
    }
  };

  void Setup();
  // One iteration of the frame loop; false when the frame closed the window.
  bool RunFrame();
  // The phases of one guest refresh inside RunFrame() (oot3d_native_a32_window_frame.cpp).
  bool SampleGuestRefreshInput(
      const uint32_t &guestRefreshIndex,
      bool &nativeFrontendTouchEnabled,
      uint32_t &topScreenNativeGameMode,
      bool &topScreenStartRoutingEligible,
      Oot3dNativeGame::NativeA32InputFrame &physicalInputFrame,
      Oot3dNativeGame::NativeA32InputFrame &inputFrame);
  bool UpdateGuestServicesForRefresh(
      bool &topScreenStartRoutingEligible,
      Oot3dNativeGame::NativeA32InputFrame &inputFrame);
  // Single Screen's Start routing (Start opens the last pause page) for a
  // refresh: gameplay in a routing mode, and not while SariaUI's ocarina is
  // out (its song list takes Start, oot3d_saria_songs.h).
  bool TopScreenStartRoutingEligible(bool gameplayInputMode, uint32_t gameMode);
  // dspAudioFrames frames: HLE mix, DSP interrupt, then (runGuest) the guest
  // threads it woke on the game thread, then the host audio output.
  void DeliverDspAudioFrames(uint32_t dspAudioFrames, bool runGuest = true);
  // config/second_core (SWITCH_PORT.md "Second guest core").
  void StartSecondCore();
  void StopSecondCore() noexcept;
  // config/split_screen: reads it at start. With player 2's own controller
  // (input=pad, mode=view: the default) drop-in watches for a second
  // controller while split= (the setting, live) is on; headless and
  // scripted input (test words) boot player 2 at once in the halves.
  void StartSplitScreenProbe();
  // A join: player 2 (SplitScreenPlayerTwo), the link and instance 2's
  // runner, booting on its own thread.
  void BootSplitScreenPlayerTwo();
  // Drop-in (oot3d_split_screen_join.h), once per host frame before the
  // input poll: the offer and its toast, player 2's A and −, the menu's
  // leave, a disconnect, the boot, reveal and closing, and the layout (full
  // screen or the halves, through the dip). `hostGuiVisible`: the settings
  // menu has the controllers.
  void UpdateSplitScreenJoin(bool hostGuiVisible);
  // Steady 30 FPS while split (config/split_screen lock30=,
  // oot3d_native_launch_frame_rate.h SplitLockThirtyFrameRateMode), once
  // per host frame after the join: on from the join until player 2 has
  // left while the setting is on; logs each change.
  void UpdateSplitLockThirty();
  // Closing, one step per frame: instance 2's thread over, then the render
  // thread done with player 2's frames and HUD, then player 2 and the link
  // gone. True once done.
  bool AdvanceSplitScreenClose();
  // ImGui, under the settings menu: the join panel over player 2's half,
  // the disconnect notice, the toast over the full screen and the dip.
  void DrawSplitScreenJoinPanel();
  // While a sideways Joy-Con's stick click is held: the shift layer's four
  // icons next to that player's HUD (ImGui, under the settings menu).
  void DrawSplitScreenShiftHints();
  // The shared settings menu (SplitScreenJoin::MenuOwner): either player's
  // menu chord opens it for them, their controller drives it
  // (Fast::Oot3d::DebugMenuPad), and both games pause while it is open.
  void UpdateSplitScreenMenu();
  // Split screen's menu is open: neither game runs (RunFrame shows the
  // menu on black instead).
  [[nodiscard]] bool SplitScreenMenuPauses() const;
  [[nodiscard]] double SplitScreenSeconds() const;
  // A line in logs/splitscreen_probe.txt (t= the run's seconds; the file is
  // made at the first line) and the game log.
  void WriteSplitScreenLine(const std::string &text);
  // logs/splitscreen_probe.txt made (emptied) with the start's line.
  void OpenSplitLog();
  // Split screen (oot3d_native_a32_window_split_view.cpp), render thread at
  // a frame's begin: the scanout halves when `halves`, else none (full
  // screen), each half filled as `fills` (player 1's, player 2's: fill=tall
  // zooms in its zoom rooms); a change rebuilds that half's top-screen
  // targets for the new shape (SetPicaScanoutRegion) and is timed
  // (splitLayoutTiming).
  void ApplySplitScreenRegions(uint32_t width, uint32_t height, bool halves,
                               std::array<Oot3dNativeGame::SplitScreenProbeOptions::Fill, 2> fills);
  void PresentSplitView();
  // Render thread: player 2's frames in the delayed presentation at fps60
  // (false: a replay failed), and forgetting its pairs.
  bool PresentSplitViewDelayed(std::vector<Oot3dNativeGame::Oot3dPicaVisualFrame> &closed, bool menuHold,
                               std::string *error);
  void ForgetSplitViewPairs();
  // fill=tall: the scene presentation of a half's shape (the 3DS's
  // horizontal view, a taller frustum), for both games' frustum hooks.
  Fast::Oot3d::ScenePresentationPolicy SplitHalfPresentation();
  // A TopScreen HUD's primitives placed on its canvas (player 1's, and
  // player 2's in split screen): SariaUI's (`saria`: its GameplayHud with
  // that interface on) on the 16:9 canvas, or on the half's HUD canvas
  // (SplitHalfHudCanvas) with fill=tall/zoom once the halves are placed;
  // the others on the native 400x240. `width`: the HUD's (a half once the
  // halves are placed).
  oot3d::ui::N64UiCanvasMode PlaceTopScreenHud(std::vector<oot3d::ui::UiPrimitive> &primitives,
                                               bool saria, uint32_t width, uint32_t height) const;
  // Split screen: SariaUI's HUD canvas in a half of the window
  // (Fast::Oot3d::PlanSplitHudCanvas), in native units.
  Fast::Oot3d::SplitHudCanvas SplitHalfHudCanvas() const;
  // The player's SariaUI layout, with its corners moved to a half's HUD
  // canvas when `onHalf` under fill=tall/zoom (SplitHalfUserLayout; only
  // where the game's HUD view is drawn that way, GlWideHudView).
  Oot3dNativeGame::SariaHud::Resolved SplitHudSariaLayout(bool onHalf) const;
  // The SariaUI pages fit a half (`onHalf`, fill=tall/zoom, the wide HUD
  // view): the preview's scale and SariaPauseRuntime::SetSplitHalf follow.
  bool SplitPagesOnHalf(bool onHalf) const;
  // The SariaUI item preview's scale (SariaPauseRuntime::SetPreviewViewScale)
  // in a half when `onHalf` under fill=tall/zoom (`fill`: the half's as
  // shown), 1 elsewhere: both players'.
  float SplitPreviewViewScale(bool onHalf, Oot3dNativeGame::SplitScreenProbeOptions::Fill fill) const;
  // Game thread, each host frame: player 1's SariaUI layout follows the
  // halves (placed or not, as the join and leave change them) and its
  // half's fill (tall's zoom rooms).
  void UpdateSplitHudLayout();
  // Split screen: player 2's pad hand-off (pad=1) and player 1's controls
  // for this host frame's poll.
  void UpdateSplitScreenPads();
  // Between two yielded Run() calls of the game thread: one deferred DSP
  // frame, once the work the previous one woke is done (the second core on
  // without the host audio stream).
  void PumpDspAudioFrame();
  // The second core's idle work (dspOnSecondCore): one deferred DSP frame on
  // its host thread, kernel lock held on entry and return (config/kernel_retake:
  // released around the mix and the host audio submit).
  void DeliverDspAudioFrameOnSecondCore();
  // Statistics, PCM dump and host output of mixed DSP samples.
  void AccountDspSamples(const std::vector<int16_t> &samples);
  // The pump for RunUntilGuestWait (null with the second core off, or when
  // the second core delivers the DSP frames itself).
  const std::function<void()> *SecondCorePump() const noexcept {
    return secondCoreThread.joinable() && !dspOnSecondCore ? &secondCorePump
                                                           : nullptr;
  }
  void RunGuestRefresh();
  void PresentVisualFrame(const double &presentationElapsedSeconds, const float &visualInterpolationAlpha);
  void Finish();
  // Leaving the game: no render command that has not started runs any more
  // (queued frames, interpolated or repeated samples are discarded), the
  // render worker is joined, then the plan worker stops. Idempotent; the
  // first thing Finish and the destructor do.
  void StopRendering() noexcept;
  // The setup's former lambdas.
  void ApplyTopScreenConfigSnapshot();
  void SetTopScreenSessionMinimapVisible(bool visible);
  void ApplySelectedUiProfile();
  void UpdateScenePresentation();
  // Roll dash (oot3d_roll_dash_runtime.h), outside guest code at each host
  // frame and after a state load: the option of the frame, its guest
  // regions, and the game log lines of the Gameplay settings on a change.
  void UpdateRollDash();
  // Link ghosts (oot3d_link_ghost.h), with UpdateRollDash: the echo option
  // of the frame and the "link_ghost:" game log line on a change.
  void UpdateLinkGhost();
  // LAN multiplayer over the game image (oot3d_lan_overlay.h): the other
  // players' names over their ghosts and the activity feed; ImGui's
  // foreground list, between StartDraw and EndDraw. Split screen with the
  // in-process link: each player's in their half.
  void DrawLanOverlay();
  // One player's names and feed, clipped to `area`: the names projected onto
  // `picture` (the rectangle the game image fills) through the rendered
  // frustum's `presentation` and FOV (null: the game's own frustum).
  void DrawLanOverlayIn(const Oot3dNativeGame::LanMultiplayer::Overlay &overlay,
                        const Oot3dNativeGame::LanOverlay::Rect &area,
                        const Oot3dNativeGame::LanOverlay::Rect &picture,
                        const Fast::Oot3d::ScenePresentationPolicy *presentation, float fovMultiplier);
  // Where the SariaUI prompts go: the 16:9 view, or the 16:9 band of a half
  // (player 1's left, player 2's right).
  struct SariaPromptRect {
    float Left, Top, Width, Height;
  };
  SariaPromptRect SariaPromptArea(bool playerTwo) const;
  void DrawSariaPausePrompts();
  void DrawSariaFilesPrompts();
  void DrawSariaSongsPrompts();
  void DrawSariaDeathPrompts();
  // Split screen: player 2's (SplitScreenPlayerTwo::NewestSariaPrompts) on
  // its half while it plays.
  void DrawPlayerTwoSariaPrompts();
  void DrawSariaPrompts(const Oot3dNativeGame::SariaPausePrompts::Layout &layout, float opacity,
                        const SariaPromptRect &area);
  // The song list's corner vignette under its prompts.
  void DrawSariaSongsVignette(const Oot3dNativeGame::SariaSongs::VignetteGrid &grid, const SariaPromptRect &area);
  // The OpenGL widescreen moves the relocated lower menu's bottom corners to
  // the window's corners (TopScreen frontend menus); touch follows.
  bool WidescreenMenuCornersActive();
  void RestoreSavestateTiming(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime);
  void RestoreSavestateTopScreenTemporalState(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime);
  void RestoreSavestatePicaTextureCache(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime);
  void RestoreSavestatePicaColorTargets(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime);
  void RestoreSavestatePicaPresentationState(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime);
  void RestoreSavestatePicaVisualReplayState(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime);
  Fast::Renderer3ds::PicaFrameCompositionPolicy ResolveFrameCompositionPolicy(const Fast::Oot3d::PresentationPacingPolicy& pacing);
  void PublishNativeSceneView();
  void RequireStoppedGuest(const char *access);
  std::vector<Fast::Renderer3ds::PicaTextureCopyReference> CollectGuestCopyReferences();
  void PinGpuCopyResources(const Oot3dNativeGame::Oot3dPicaVisualFrameViewSample& sample);
  bool FlushNativeDependencies();
  // Render thread: configures the paced interpolation once the backend and
  // the pacer rate are known (and again if the rate changes).
  void EnsureInterpolationPacing();
  // Render thread, before the pacing wait: closes the frame's cost (GPU
  // timestamps, render-thread time) and feeds the governor and perf.txt.
  void FinishRenderFrameCost();
  // Render thread, right after the swap: the presentation cadence
  // (oot3d_native_cadence_governor.h) of the frame just presented.
  void ObservePresentCadence(uint8_t renderFrameKind);
  // config/frame_spikes (or gpu_timing): one sample per presented frame
  // (render thread, after the swap); a frame that lost its vsync goes to
  // spikeRing (logs/spikes.txt). skipped: a renderer-skipped present (only
  // keeps the refresh counter's clock).
  void ObserveFrameSpike(uint8_t renderFrameKind, bool thirtyStep,
                         double pacerWaitMs, uint64_t guestFrame, bool skipped);
  // Game thread, perf window: formats the ring's records in one batch.
  void DrainFrameSpikes();
  void ExecuteVisualSample(const Oot3dNativeGame::Oot3dPicaVisualFrameViewSample &sample, Oot3dNativeGame::Oot3dPicaPresentationExecutionKind kind, bool present, const Fast::Oot3d::NativeFrameTemporalSample& temporalSample, uint64_t renderTargetNamespace = kVisualInterpolationRenderTargetNamespace);
  // Deferred: a host continuation is pending, retry at a later frame boundary. Failed: reported once; the request is
  // dropped because every retry repeats the full GPU drain and readback.
  enum class SaveStateOutcome : uint8_t { Saved, Deferred, Failed };
  // A save state holds the game moment only; withSettings also stores the host settings beside it, or
  // storedSettings verbatim when given (a conversion keeps the settings block it loaded).
  SaveStateOutcome SaveState(const std::filesystem::path &path, bool withSettings = false,
                             const std::string *storedSettings = nullptr);
  SaveStateOutcome FailSave(std::string message);
  // applySettings applies the settings a state carries before the renderer restore, so the restored
  // content is rebuilt at their scale. lastSavestateMessage describes the outcome.
  bool LoadState(const std::filesystem::path &path, bool applySettings = false);
  void ApplyLoadedSavestateSettings(const Oot3dNativeGame::NativeA32SavestateRuntimeState &runtime,
                                    bool applySettings);
  // F5/F8 and the F1 Save states tab: one request per frame boundary.
  void ServiceSavestateRequests();
  Oot3dNativeGame::SavestateSettingsOwners SavestateSettingsOwners() const;

  // The former locals, in declaration order: construction (in Setup()), lifetime and destruction order are
  // those of the function.
  const Oot3dNativeGameLaunch &launch;
  std::shared_ptr<Oot3dNativeGame::TopScreenUiConfigRuntime> topScreenConfigRuntime{};
  std::shared_ptr<Oot3dNativeGame::NativeControlConfigRuntime> controlConfigRuntime{};
  Oot3dNativeGame::TopScreenUiConfig activeTopScreenConfig{};
  std::string error;
  std::optional<Oot3dNativeGame::NativeA32ProcessImageManifest> manifest{};
  std::optional<Oot3dNativeGame::NativeScenarioCatalog> scenarioCatalog;
  std::optional<Oot3dNativeGame::NativeScenarioBootstrap> scenarioBootstrap;
#if defined(TRIAEVUM_DEVELOPER_TOOLS)
  // F1 > Dev Tools warping (developer builds only).
  std::shared_ptr<Oot3dNativeGame::DevWarpRuntime> devWarp;
  std::unique_ptr<Oot3dNativeGame::DevWarpGuest> devWarpGuest;
  // TRIAEVUM_DEV_FREECAM_TOUR="f,r,u,yaw,pitch;...": free camera poses
  // relative to Link (forward/right/up units, yaw offset and pitch in
  // degrees), from 3 s after the scripted warp arrives (or gameplay starts),
  // each held 1.5 s then captured to TRIAEVUM_DEV_FREECAM_TOUR_OUT/tour-NN.bmp.
  // A pose written "@x,y,z,yaw,pitch" is absolute (world units, yaw 0
  // facing +Z): Forward/Right/Up then hold x/y/z.
  struct DevFreeCameraTourPose {
    float Forward = 0.0F, Right = 0.0F, Up = 0.0F, Yaw = 0.0F, Pitch = 0.0F;
    bool Absolute = false;
  };
  std::vector<DevFreeCameraTourPose> devTourPoses;
  std::filesystem::path devTourDirectory;
  bool devTourAfterWarp = false;
  int devTourIndex = -1;
  uint32_t devTourFrames = 0;
  uint64_t devTourAppliedAtPose = 0;
  std::array<float, 3> devTourAnchor{};
  float devTourAnchorYaw = 0.0F;
  void UpdateDevFreeCameraTour(uint64_t guestFrame);
  // TRIAEVUM_DEV_LAB=<dir>: commands from an agent (oot3d_dev_lab.h), one
  // at a time: warp, camera, camera_off, wait, capture, graphics, gizmos,
  // status, quit.
  std::unique_ptr<Oot3dNativeGame::DevLabChannel> devLab;
  std::optional<nlohmann::json> devLabCommand;
  uint32_t devLabFrames = 0;
  uint64_t devLabAppliedAt = 0;
  bool devLabSawArrival = false;
  int16_t devLabStickX = 0;
  int16_t devLabStickY = 0;
  uint32_t devLabButtons = 0U;
  void UpdateDevLab(uint64_t guestFrame);
  // TRIAEVUM_DEV_EMITTERS=<file.jsonl>: the native lights per scene/room.
  std::unique_ptr<Oot3dNativeGame::NativeEmitterInventoryLog> devEmitterLog;
  uint64_t devEmitterFrames = 0;
  // F6 (free camera) rising edge and the free camera's refresh clock.
  bool devFreeCameraToggleHeld = false;
  std::chrono::steady_clock::time_point devFreeCameraLastRefresh{};
  // Moves the free camera from the pad, keyboard and mouse and withholds that
  // input from the game while it is active.
  void UpdateDevFreeCamera(Oot3dNativeGame::NativeA32InputFrame &inputFrame);
  // config/bench_record, config/bench_replay: a walk recorded or replayed
  // from the boot warp's arrival (oot3d_input_bench.h); the result goes to
  // logs/bench_status.txt, the recording to bench/input.json.
  Oot3dNativeGame::InputBench inputBench;
  std::chrono::steady_clock::time_point inputBenchStarted{};
  void UpdateInputBench(Oot3dNativeGame::NativeA32InputFrame &inputFrame);
#endif
  Oot3dNativeGame::TopScreenTextureOverridePack topScreenTextureOverridePack;
  Oot3dNativeGame::NativeHdFontRuntime hdFonts;
  bool hdFontsLoaded = false;
  const Oot3dNativeGame::TopScreenTextureOverridePack *topScreenTextureOverridePackPointer = nullptr;
  Oot3dNativeGame::Oot3dNativePicaFrontend picaFrontend;
  Oot3dNativeGame::Oot3dNativePicaCompositionTracker picaCompositionTracker;
  Oot3dNativeGame::Oot3dPicaCompositionDomain picaCompositionDomain{};
  // The domain of the last refresh (hostConfig.PicaRefreshCompositionDomain).
  Oot3dNativeGame::Oot3dPicaCompositionDomain picaRefreshCompositionDomain{};
  Oot3dNativeGame::NativeA32CtrHostConfig hostConfig;
  std::shared_ptr<Oot3dNativeGame::GameLanguageSettings> languageSettings{};
  std::filesystem::path saveDataDirectory{};
  // The RomFS mods overlay the host services serve (shared with the
  // split-screen probe's instance).
  std::shared_ptr<const Oot3dNativeGame::NativeA32RomFsOverlay> romFsOverlay{};
  std::filesystem::path quickStatePath{};
  std::shared_ptr<Oot3dNativeGame::SavestateLibrary> savestateLibrary{};
  std::string lastSavestateMessage;
  Oot3dNativeGame::NativeA32SavestateCompatibility savestateCompatibility{};
  std::optional<Oot3dNativeGame::NativeA32CtrHostServices> hostServicesStorage;
  Oot3dNativeGame::NativeFrameRateContract frameRateContract{};
  std::optional<Oot3dNativeGame::NativeFrameRatePolicy> frameRatePolicyStorage;
  Oot3dNativeGame::NativeA32SceneViewProbe sceneViewProbe;
  Oot3dNativeGame::NativeA32PlayerTimingProbe playerTimingProbe;
  Oot3dNativeGame::NativeTemporalEventLedger temporalEventLedger;
  Oot3dNativeGame::NativeA32PlayerTemporalBridge playerTemporalBridge;
  NativeWidescreenProjectionState widescreenProjection;
  std::optional<ScopedA32BlockTraceWriter> blockTraceWriterStorage;
  // Per-function profile of the guest code (config/guest_profile); inactive by default.
  Oot3dNativeGame::GuestBlockProfiler guestProfiler;
  bool guestProfilerInstalled = true;
  std::vector<uint32_t> blockEntryHooks{};
#if defined(OOT3D_MM3D_BUILD)
  Oot3dNativeGame::Mm3dControls mm3dControls;
#endif
  std::span<const uint32_t> picaCompositionHooks{};
  std::span<const uint32_t> typedGameplayObservableExitHooks{};
  bool enableCompiledFunctions{};
  bool wholeAotAvailable{};
  bool enableWholeAot{};
  bool enableMassAot{};
  bool enableTrueAot{};
  bool enableManualCompiledFunctions{};
  std::span<const uint32_t> trueAotEntries{};
  std::span<const uint32_t> compiledFunctionEntries{};
  std::span<const uint32_t> typedGameplayEntries{};
  std::vector<uint32_t> nativeCandidateEntries;
  // Player 1's TopScreen input step (UpdateTopScreenGuestInput): its picker
  // writes the TopScreen config, its minimap toggle this session's.
  TopScreenGuestInputPlayer topScreenGuestInput;
  std::vector<uint32_t> wholeAotObservableExitBlocks;
  std::optional<Oot3dNativeGame::NativeA32Process> processStorage;
  std::optional<Oot3dNativeGame::Oot3dNativeUiLifecycleBridge> uiLifecycleBridgeStorage;
  std::span<const uint32_t> nativeBlockEntryPcs{};
  NativeCandidateDispatchState nativeCandidateDispatch{};
  std::uint64_t appliedTopScreenConfigRevision{};
  std::vector<Oot3dNativeGame::Oot3dPicaPhysicalMemoryRegion> picaMemoryRegions{};
  std::optional<Oot3dNativeGame::Oot3dPicaPhysicalMemoryView> picaMemoryViewStorage;
  std::optional<Oot3dNativeGame::TopScreenTextureOverrideRuntime> topScreenTextureOverrideRuntime;
  std::optional<Oot3dNativeGame::Oot3dNativePicaSubmissionQueue> submissionQueueStorage;
  bool copyWritesObservable{};
  std::optional<CopyWriteObserverLifetime> copyWriteObserverLifetime;
  Args hostArgs{};
  std::shared_ptr<Oot3dNativeGame::SceneEnvironmentRuntime> sceneEnvironment{};
  std::vector<std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>> applicationSettingsTabs;
  Fast::Fast3dWindow *windowPointer = nullptr;
  Fast::GfxRenderingAPI *apiPointer = nullptr;
  Fast::Renderer3ds::PicaProgramPreparationBackend *programPreparation{};
  bool alwaysAvailablePrograms{};
  std::optional<Oot3dNativeGame::NativePreparationScreen> preparationScreenStorage;
  Fast::Oot3d::TitleRenderBackend *titleRenderBackend{};
  std::shared_ptr<Ship::Gui> gui{};
  std::optional<Oot3dNativeGame::Oot3dNativeA32UiTextureProvider> nativeUiTextureProviderStorage;
  // The HUD textures' replacements (texture pack, TopScreen HD art): player
  // 1's provider and, in split screen, player 2's.
  Oot3dNativeGame::Oot3dNativeUiCustomTextureSource uiCustomTextureSource;
  std::optional<Oot3dNativeGame::TopScreenOcarinaTextRuntime> ocarinaTextStorage;
  std::optional<Oot3dNativeGame::TopScreenPauseTransactionRuntime> pauseTransactionStorage;
  std::optional<Oot3dNativeGame::TopScreenSystemPageRuntime> systemPageStorage;
  std::optional<Oot3dNativeGame::TopScreenItemDescriptionRuntime> itemDescriptionStorage;
  std::optional<Oot3dNativeGame::TopScreenWideItemsRuntime> wideItemsStorage;
  std::optional<Oot3dNativeGame::TopScreenVisionsRuntime> visionsStorage;
  std::optional<Oot3dNativeGame::RollDashRuntime> rollDashStorage;
  std::optional<Oot3dNativeGame::LinkGhostRuntime> linkGhostStorage;
  // LAN multiplayer (L3+R3 > Game > Multiplayer, oot3d_lan_multiplayer.h):
  // shared with its panel; ticked once per guest refresh.
  std::shared_ptr<Oot3dNativeGame::LanMultiplayer> lanMultiplayer;
  // The game image's width over its height (UpdateScenePresentation): the
  // window's on Vulkan, 5:3 widened by the GL/deko3d widescreen factor.
  float sceneAspect = 5.0F / 3.0F;
  Oot3dNativeGame::GameplayOptionsLog gameplayOptionsLog;
  // Remember save location (oot3d_remember_save_location.h): its own warp
  // runtime with no warp points, run at the developer warp's frame boundary,
  // created the first time the option is on.
  std::unique_ptr<Oot3dNativeGame::DevWarpGuest> saveLocationGuest;
  std::optional<Oot3dNativeGame::RememberSaveLocationService> rememberSaveLocation;
  // Simple shadow (oot3d_simple_shadow.h): its hook, and the shadow of each
  // native frame for the deko3d backend (fast/oot3d/player_shadow.h).
  Oot3dNativeGame::SimpleShadowRuntime simpleShadow;
  // SariaUI interface (oot3d_saria_interface.h), read once at setup, its
  // title prompt hooks (oot3d_saria_title.h), its HUD (oot3d_saria_hud.h)
  // and the HUD styling's textures in front of the UI renderer's provider.
  bool sariaInterface = false;
  Oot3dNativeGame::SariaTitleRuntime sariaTitle;
  Oot3dNativeGame::SariaHudRuntime sariaHud;
  // config/saria_hud.ini as read at setup; whether sariaHud has it on a
  // split-screen half's canvas now and the half's fill it took
  // (UpdateSplitHudLayout).
  Oot3dNativeGame::SariaHud::UserLayout sariaUserLayout;
  bool sariaHudOnHalf = false;
  Oot3dNativeGame::SplitScreenProbeOptions::Fill sariaHudFill =
      Oot3dNativeGame::SplitScreenProbeOptions::Fill::Letterbox;
  Oot3dNativeGame::SariaPauseRuntime sariaPause;
  // Its file select and name entry (oot3d_saria_file_select.h).
  Oot3dNativeGame::SariaFilesRuntime sariaFiles;
  // Its song list (oot3d_saria_songs.h) and shop prompts (oot3d_saria_shops.h).
  Oot3dNativeGame::SariaSongsRuntime sariaSongs;
  Oot3dNativeGame::SariaShopsRuntime sariaShops;
  // Its Game Over menu (oot3d_saria_death.h).
  Oot3dNativeGame::SariaDeathRuntime sariaDeath;
  // Its dialogue: textbox layout and controller messages (oot3d_saria_text.h).
  Oot3dNativeGame::SariaTextRuntime sariaText;
  Oot3dNativeGame::SariaPauseMenuInput sariaPauseMenuInput;
  // Its buttons at the last input poll (oot3d_saria_pause_buttons.h), for the prompts.
  Oot3dNativeGame::SariaPauseControls sariaPauseControls;
  Oot3dNativeGame::SariaRumble::Runtime sariaRumble;
  Oot3dNativeGame::SariaRumble::Output sariaRumbleOutput{1U};
  // Player 2's motors (its instance's rumble, SplitScreenPlayerTwo::SariaRumble):
  // its controller alone, while it plays.
  Oot3dNativeGame::SariaRumble::Output sariaRumbleTwoOutput{2U};
  std::optional<Oot3dNativeGame::SariaHudTextures::SariaHudTextureProvider> sariaHudTextures;
  std::optional<oot3d::ui::Fast3dUiRenderBackend> uiRenderBackendStorage;
  std::optional<oot3d::ui::N64UiFast3dRenderer> n64UiRendererStorage;
  // The UI texture revision at which every HUD texture was asked for ahead
  // of its first draw (N64UiFast3dRenderer::RequestAhead); none yet: empty.
  std::optional<std::uint64_t> hudTexturesAheadRevision;
  std::array<std::vector<oot3d::ui::UiPrimitive>, oot3d::ui::kUiSubsystemCount> lastTopScreenPrimitivesBySubsystem;
  Oot3dNativeGame::NativeA32InputTimeline inputTimeline{};
  Oot3dNativeGame::GraphicsSettingsSchedule graphicsSettingsSchedule{};
  NativeFramePhaseTiming phaseTiming;
  Oot3dNativeGame::NativeA32InputDiagnostics inputDiagnostics;
  NativeInputConsumerDiagnostics inputConsumerDiagnostics;
  NativeControlPollingState nativeControlPollingState;
  Oot3dNativeGame::Oot3dPicaVulkanShaderSourceCache shaderSourceCache;
  // Builds the PICA draw plans; with deferred planning (Switch default,
  // config/serial_pica turns it off) on a worker and the render thread
  // instead of the guest thread. Declared after the cache it uses and before
  // the render stream, whose commands resolve deferred plans.
  Oot3dNativeGame::Oot3dPicaDeferredPlanBuilder picaPlanBuilder{shaderSourceCache};
  std::optional<Oot3dNativeGame::Oot3dPicaSemanticTraceWriter> picaSemanticTraceStorage;
  std::optional<Oot3dNativeGame::NativeA32DspHle> dspHleStorage;
  Ship::Context *context{};
  std::shared_ptr<Ship::Audio> audio{};
  std::shared_ptr<Ship::AudioPlayer> audioPlayer{};
  // DSP HLE (32728 Hz) to the host device rate when they differ (Switch:
  // 48000 Hz, so the console plays the game's own resampled PCM unchanged).
  std::optional<Oot3dNativeGame::HostAudioResampler> hostAudioResampler;
  std::vector<int16_t> hostAudioResampled;
  double hostAudioQueueEstimate = -1.0;
  // Host audio off the game thread (stretch on a low queue, concealment of
  // late frames, resampling, device queue). Null: the inline path above.
  // Declared after audioPlayer so its worker stops before the player goes.
  std::unique_ptr<Oot3dNativeGame::HostAudioStream> hostAudioStream;
  std::chrono::steady_clock::time_point phaseStart{};
  Oot3dNativeGame::NativeA32ProcessRunResult processResult;
  uint32_t frameCount = 0;
  uint32_t runFrameCount = 0;
  // A one-frame capture path requested by a developer camera tour.
  std::filesystem::path pendingForcedScreenshot;
  // A developer lab asked the session to end (closes like the window).
  bool devLabQuit = false;
  uint64_t presentationFrameCount = 0;
  uint64_t refreshTickRemainder = 0;
  uint64_t nextVblankTick = 0;
  uint64_t lateVblankDeadlineCount = 0;
  uint64_t maximumVblankDeadlineOvershootTicks = 0;
  NativeA32SavestateStats savestateStats;
  std::optional<Oot3dNativeGame::NativePresentationScheduler> presentationSchedulerStorage;
  Oot3dNativeGame::NativeVisualSampleCadence visualSampleCadence;
  Oot3dNativeGame::Oot3dPicaPresentationScheduler picaPresentationScheduler;
  Oot3dNativeGame::Oot3dPicaVisualContinuityTracker visualContinuityTracker;
  Oot3dNativeGame::Oot3dPicaPreparedVisualTransition preparedVisualTransition;
  std::optional<Oot3dNativeGame::Oot3dPicaVisualFrame> latestVisualFrame;
  std::optional<Oot3dNativeGame::Oot3dPicaVisualFrame> previousVisualFrame;
  bool latestVisualTransitionContinuous = false;
  uint64_t visualContinuityEpoch = 1U;
  std::map<uint32_t, Oot3dNativeGame::Oot3dPicaDisplayTransferSubmission> displayTransfersByOutput;
  uint64_t lastSubmittedDrawId = 0;
  // Diagnostic: raw TextureCopy destinations watched for guest access while
  // extended diagnostics are on. Empty otherwise, so normal runs are untouched.
  std::vector<std::pair<uint32_t, uint32_t>> rawCopyWatchRanges;
  // Instrument control: TRIAEVUM_WATCH_GUEST_RANGE=0xSTART:0xSIZE watches an
  // arbitrary guest range, so a run can show that typed accesses from the
  // precompiled title module really are counted instead of assumed.
  bool watchReportRequested = false;
  uint64_t lastSelectedTopTransferCompletionId = 0;
  NativeA32PicaSubmissionStats picaStats;
  NativeA32VisualStats visualStats;
  Oot3dNativeGame::Oot3dPicaVisualInterpolationTiming visualInterpolationTiming;
  // Output addresses of selected top-screen transfers (the display
  // framebuffers): an earlier snapshot into one ends a superseded guest frame.
  std::vector<uint32_t> topDisplayOutputs;
  uint64_t vblankCount = 0;
  NativeA32DspMixStats dspStats;
  nlohmann::json displayTransferEvents = nlohmann::json::array();
  nlohmann::json drawEvents = nlohmann::json::array();
  nlohmann::json visualTransitionEvents = nlohmann::json::array();
  WindowDemoTimingState timing;
  Fast::Oot3d::PresentationPacingPolicy presentationPacingPolicy{};
  // Set on the Switch from the launch (ResolveLaunchFrameRateMode): it
  // replaces the graphics settings' FrameRate when pacing is resolved.
  // L3+R3 > Video > FPS replaces it at a frame boundary (LiveFrameRate);
  // liveFrameRateRevision is the last choice applied (game thread).
  std::optional<Fast::Oot3d::FrameRateMode> launchFrameRateMode;
  uint64_t liveFrameRateRevision = 0U;
  // The player's FrameRate (the launch's, the menu's since, or the graphics
  // settings'), and the one presented: 30 while split screen's lock holds.
  Fast::Oot3d::FrameRateMode ChosenFrameRateMode() const;
  Fast::Oot3d::FrameRateMode EffectiveFrameRateMode() const;
  // UpdateSplitLockThirty's state (game thread; perf.txt split_lock30=) and
  // whether player 2 was in at its last frame (the log's reason).
  bool splitLockThirty = false;
  bool splitLockPlayerTwo = false;
  Fast::Renderer3ds::PicaFrameCompositionPolicy frameCompositionPolicy{};
  std::optional<Oot3dNativeGame::NativeRealtimeRefreshPacer> realtimePacerStorage;
  bool visualInterpolationEnabled{};
  Fast::Renderer3ds::PicaFrameCompositionPolicy guestCompositionPolicy{};
  bool guestInterpolationEnabled{};
  std::chrono::steady_clock::time_point lastPresentationTime{};
  // config/early_frame_slot (opt-in): the end-of-frame command hands the
  // frame slot back when the pacer starts waiting, so the next game frame
  // starts during the previous picture's pacer and swap instead of after it;
  // that frame's refresh clock is then the pacer deadline it waited for (not
  // the wake-up time), published here per presentation serial.
  bool earlyFrameSlot{};
  std::array<std::atomic<uint64_t>, 4> earlySlotDeadlineSerial{};
  std::array<std::atomic<int64_t>, 4> earlySlotDeadlineNs{};
  uint64_t earlySlotClockFrames = 0;
  void PublishPresentationDeadline(uint64_t serial,
                                   std::chrono::steady_clock::time_point deadline);
  std::optional<std::chrono::steady_clock::time_point>
  PublishedPresentationDeadline(uint64_t serial) const;
  NativeAudioOutputDiagnostics audioOutputDiagnostics;
  Oot3dNativeGame::NativePcmContinuityDiagnostics pcmContinuityDiagnostics;
  std::vector<int16_t> pcmDumpSamples;
  FramebufferScreenshotState screenshotState;
  uint64_t lastPublishedSceneViewSerial = 0;
  uint64_t publishedSceneViewCount = 0;
  // Renderer work of the loop, in program order. Inline: runs at submission.
  // Declared after every object its commands touch, so destruction drains it
  // first.
  Oot3dNativeGame::NativeRenderCommandStream renderStream;
  std::optional<PhysicalMemoryAccessLifetime> physicalMemoryAccessLifetime;
  std::optional<Fast::Oot3d::NativeFrameTemporalSample> capturedTemporalSample;
  std::vector<Fast::Renderer3ds::PicaTextureCopyReference> pinnedCopyReferences;
  // Renderer-side state written only by render commands (or at a drain).
  // Inline mode points the timings at the loop's own phase timing.
  NativeFramePhaseTiming workerPhaseTiming;
  NativeFramePhaseTiming* rendererTiming{};
  std::string renderError;
  // A renderer frame that acquired no image skips its drawing commands. In
  // worker mode the guest learns it at its next frame begin and synchronizes.
  bool rendererFrameSkipped = false;
  std::atomic<bool> rendererFrameWasInactive{false};
  // Copy references still owned by the guest side (submission queue and the
  // accumulator), snapshotted where the serial loop read them.
  std::vector<Fast::Renderer3ds::PicaTextureCopyReference> guestCopyReferences;
  Oot3dNativeGame::Oot3dPicaVisualFrameViewSample dependencySampleScratch;
  Oot3dNativeGame::Oot3dPicaVisualFrameViewSample visualFrameSampleScratch;
  // Paced interpolation and frame costs (render thread; see
  // oot3d_native_interpolation_pacing.h). Options read at setup.
  struct InterpolationPacingOptions {
    bool KeepGameSpeed = true;
    std::string ReducedScaleText;
    // config/interp_margin_ms (ms off the pair budget; empty: the default).
    std::string MarginText;
    bool ReducedAlways = false;
    // config/native_replay=1: replay the native namespace although the
    // backend never observes it (A/B).
    bool ForceNativeReplay = false;
    // config/pacer_entry_recover ("0": off): sooner probes after a scene
    // entry, back-off after failed probes, render-thread holds left out of
    // the frame cost (oot3d_native_interpolation_pacing.h).
    bool PacerEntryRecover = true;
    // config/fps60_mode (oot3d_native_cadence_governor.h): adaptive
    // (default), strict60 or legacy, then options.
    Oot3dNativeGame::Fps60ModeConfig Fps60Mode{};
    // config/dynamic_resolution (oot3d_native_dynamic_resolution.h): the
    // file turns it on (off by default); its text, if any, is the lowest
    // scale ("2.25").
    bool DynamicResolution = false;
    std::string DynamicResolutionText;
    // config/drs_60 (L3+R3 > Video > Resolution at 60 FPS): Full holds the
    // full scale at 60 FPS. Changed live through LiveDynamicResolutionSixty.
    Oot3dNativeGame::DynamicResolutionSixtyMode DynamicResolutionSixty =
        Oot3dNativeGame::DynamicResolutionSixtyMode::Dynamic;
    // config/interp_menu = 1: the TopScreen pause menu's in-between frames
    // interpolated as before (oot3d_top_screen_menu_cadence.h; A/B).
    bool MenuInterpolation = false;
    // config/interp_menu_fresh ("0": off): with a held TopScreen pause page,
    // the step frame presents the guest frame just drawn instead of the
    // delayed previous one; the held in-between still repeats it, so each
    // step shows exactly twice, one step fresher (oot3d_top_screen_menu_
    // cadence.h).
    bool MenuStepCurrent = true;
  } interpolationPacingOptions;
  Oot3dNativeGame::InterpolationPacingGovernor interpolationPacing;
  // Dynamic resolution of the top-screen scene (render thread).
  Oot3dNativeGame::DynamicResolutionController dynamicResolution;
  bool dynamicResolutionActive = false;
  // deko3d: a reduced in-between frame is a dynamic-resolution step for
  // that frame alone (DynamicStepReducedScale), not a namespace of its own.
  // reducedStepScale: the scale the step frame asked for, while an
  // in-between frame drew lower; a full in-between frame after it asks for
  // it again.
  bool reducedViaDynamicScale = false;
  std::optional<float> reducedStepScale;
  // The Resolution at 60 FPS mode the pacing was configured with (Dynamic
  // while split, SplitViewCadence::EffectiveResolutionSixty), the split
  // state it last saw, and the last LiveDynamicResolutionSixty revision
  // applied.
  Oot3dNativeGame::DynamicResolutionSixtyMode dynamicResolutionSixtyMode =
      Oot3dNativeGame::DynamicResolutionSixtyMode::Dynamic;
  bool dynamicResolutionSplit = false;
  uint64_t liveDynamicResolutionSixtyRevision = 0U;
  // The scale 60 FPS last ran at: a switch back to 60 begins there
  // (oot3d_native_rate_pacing.h; log16).
  Oot3dNativeGame::RatePacingResolutionMemory dynamicResolutionMemory;
  // Render-thread busy time per frame (no acquire wait), averaged: a
  // governor that sheds with this above the GPU is CPU-bound and fewer
  // pixels do not help (dynamic resolution ignores that shedding).
  double drsRenderBusyAverageMs = 0.0;
  // Presentation cadence (render thread): counters and the locked 30.
  Oot3dNativeGame::NativeCadenceGovernor cadenceGovernor;
  bool cadenceGovernorConfigured = false;
  // Render thread -> game thread: the cadence is locked at 30 (the game
  // thread then runs both refreshes of a step in one host frame).
  std::atomic<bool> cadenceLockedThirty{false};
  // New images presented (a step's frame or an interpolated in-between
  // frame, not a repeat of the previous one); the render thread counts them
  // in FinishRenderFrameCost, the performance overlay reads the total.
  std::atomic<uint64_t> newImagesPresented{0U};
  // Game thread: the previous host frame, for the governor's game-thread
  // cost (busy = duration minus the waits for the renderer).
  struct HostFrameCost {
    bool Valid = false;
    std::chrono::steady_clock::time_point Start{};
    double GuestSeconds = 0.0;
    uint64_t WaitNanoseconds = 0U;
    uint32_t Refreshes = 0U;
  } previousHostFrameCost;
  // Game thread: the host frame being built completed a guest frame.
  bool hostFrameCompletedStep = false;
  // Scratch of SampleSuitsReducedReplay (render thread only).
  Oot3dNativeGame::ReducedReplayScratch reducedReplayScratch;
  bool interpolationPacingConfigured = false;
  uint32_t interpolationPacingRateHz = 0U;
  bool skipNativeReplay = false;
  // Work taken off the game thread (config/offload_*; oot3d_native_offload.h).
  Oot3dNativeGame::NativeOffloadOptions offload;
  // logs/perf.txt through a service thread (config/offload_perf).
  std::optional<Oot3dNativeGame::AsyncLineWriter> perfWriter;
  // boot-status.txt's heartbeat every 600 host frames: posted to a service
  // thread (config/async_status_writes, default) or written here, as before.
  // Game-thread time spent on it and the updates, cumulative (perf.txt
  // status_* fields).
  bool asyncStatusWrites = true;
  uint64_t statusUpdates = 0U;
  uint64_t statusGameNanoseconds = 0U;
  // logs/hitches.txt (render thread): one line per late presentation.
  std::optional<Oot3dNativeGame::AsyncLineWriter> hitchWriter;
  Oot3dNativeGame::HitchRecorder hitchRecorder;
  uint64_t hitchPresents = 0U;
  double hitchGameBusyMs = 0.0;
  double hitchGuestMs = 0.0;
  Oot3dNativeGame::NativeArea hitchArea{};
  std::array<std::atomic<uint64_t>, static_cast<size_t>(Oot3dNativeGame::HitchCause::Count)>
      hitchCounts{};
  // The game's scene and room, read once per host frame on the game thread
  // (hitches.txt lines, perf.txt windows; oot3d_native_area.h).
  Oot3dNativeGame::NativeArea frameArea{};
  // The scene last handed to the texture pack runtime (deko3d; -2 = none yet).
  int texturePackScene = -2;
  // The scene of the last frame for the pacing governor's entries
  // (InterpolationPacingGovernor::NoteEntry; -2 = none yet).
  int pacerEntryScene = -2;
  Oot3dNativeGame::NativeAreaWindow perfAreaWindow;
  // Actor cost profile (config/actor_profile; oot3d_native_actor_profile.h).
  std::optional<Oot3dNativeGame::NativeActorProfile> actorProfile;
  // Indirect call profile (config/indirect_profile; oot3d_native_indirect_profile.h).
  std::optional<Oot3dNativeGame::Oot3dIndirectProfileInstall> indirectProfile;
  // Frame spikes (oot3d_frame_spike_log.h): config/frame_spikes or
  // config/gpu_timing. Render-thread scratch below is written by
  // FinishRenderFrameCost and the scene lambda, read at the present.
  bool frameSpikesEnabled = false;
  std::optional<Oot3dNativeGame::AsyncLineWriter> spikeWriter;
  Oot3dNativeGame::FrameSpikeRing<256> spikeRing;
  Oot3dNativeGame::FrameSpikeTotals spikeTotals;
  Oot3dNativeGame::SpikeRefreshCounter spikeRefreshCounter;
  std::atomic<uint64_t> spikeHoldPresents{0U}; // presents without a new sample
  uint64_t spikePresents = 0U;
  double spikeRenderBusyMs = 0.0;
  double spikeRenderWaitMs = 0.0;
  double spikeGpuMs = 0.0;
  bool spikeHasPrevious = false;
  uint64_t spikePrevTextures = 0U, spikePrevPrograms = 0U, spikePrevEvicted = 0U,
           spikePrevOom = 0U, spikePrevShaders = 0U, spikePrevDrsChanges = 0U;
  std::optional<uint32_t> spikeLastScene;
  // The newest present, waiting for its host frame's game-thread cost.
  std::optional<Oot3dNativeGame::FrameSpikeSample> spikePending;
  double spikePendingPeriodMs = 1000.0 / 60.0;
  uint64_t spikeSceneChangePresent = ~uint64_t{0};
  // Real vsync of the display (config/pacer_vsync, config/frame_spikes).
  Oot3dNativeGame::SwitchVsyncClock vsyncClock;
  bool pacerVsyncConfigured = false;
  double pacerVsyncOffsetMs = 1.0;
  // Game-thread cost of the previous perf.txt window line (format + write
  // or enqueue), ms, and of the PICA capture inside the guest's GX
  // commands (SubmitDrawPacket), cumulative.
  double perfLineGameMs = 0.0;
  // Game-thread work outside the perf.txt phases (logs/perf.txt "untimed:"),
  // cumulative seconds: RunFrame's head before host_frame_start, each
  // refresh's input sampling and service update, the UI submission, and the
  // kernel lock taken back after the frame start and the presentation
  // hand-off (config/second_core: a wait for the second core's SVC).
  struct UntimedSeconds {
    double FrameHead = 0.0;
    double RefreshPrep = 0.0;
    double UiSubmit = 0.0;
    double KernelReacquire = 0.0;
    // Inside `input`: PollNativeA32Input alone.
    double InputPoll = 0.0;
    // frame_head in four parts: the frame-rate policy (PrepareNextWindowDemoFrame
    // and a mode change), the area read and texture-pack scene note, the
    // cadence report and refresh plan, and the UI/config head
    // (ApplyTopScreenConfigSnapshot .. UpdateScenePresentation).
    double HeadPolicy = 0.0;
    double HeadArea = 0.0;
    double HeadCadence = 0.0;
    double HeadUi = 0.0;
    // ui_submit in four parts: the HUD textures asked for ahead, the
    // presentation build (guest memory reads), PrepareTextures (texture
    // keys, provider resolves) and the render-stream submission.
    double UiAhead = 0.0;
    double UiBuild = 0.0;
    double UiPrepare = 0.0;
    double UiQueue = 0.0;
    // Game-thread kernel-lock acquisitions (Kernel().Core0Lock*) inside
    // ui_submit and inside the frame start's released region (host frame
    // start, input, savestate requests: up to the kernel_reacquire there).
    uint64_t UiLockTakes = 0U;
    uint64_t UiLockWaits = 0U;
    double UiLockWait = 0.0;
    uint64_t StartLockTakes = 0U;
    uint64_t StartLockWaits = 0U;
    double StartLockWait = 0.0;
  } untimed;
  // config/kernel_ui_lock (oot3d_native_kernel_options.h): the UI submission
  // keeps the kernel lock (one acquisition) instead of releasing it and
  // taking it again at every guest memory read.
  bool uiSubmitHoldsKernel = false;
  // config/kernel_retake (oot3d_native_kernel_options.h): the second core's
  // DSP frame mixes with the kernel lock released.
  bool dspMixReleasesKernel = false;
  // DSP HLE frames of one refresh: storage reused across refreshes.
  std::vector<int16_t> refreshAudioSamples;
  // config/audio_deferred (Switch, absent = on, "0" = off): DSP frames of
  // the host frame's refreshes are delivered after its presentation.
  bool deferDspAudio = false;
  uint32_t deferredDspAudioFrames = 0U;
  uint64_t dspAudioInRenderWait = 0U;
  // config/second_core: the second core's host thread. With the host audio
  // stream (dspOnSecondCore) every DSP frame is deferred and the second core
  // delivers it as its idle work, as soon as it is pending and its threads
  // are parked; the game thread only adds frames. Without it a pump delivers
  // them while the game thread runs guest code, or the deferred points above
  // after a bounded wait for the second core to go idle.
  std::thread secondCoreThread;
  std::function<void()> secondCorePump;
  bool dspOnSecondCore = false;
  // Second core's DSP frame storage (its host thread only).
  std::vector<int16_t> secondCoreDspSamples;
  struct SecondCoreDspStats {
    uint64_t Pumped = 0U;    // delivered by the pump
    uint64_t Flushed = 0U;   // delivered at a deferred point
    uint64_t Late = 0U;      // ... after the idle wait timed out
    double WaitSeconds = 0.0; // game thread waiting for the second core
  } secondCoreDsp;
  SecondCoreDspStats secondCoreDspWindowStart;
  Oot3dNativeGame::NativeA32GuestThreadProfile secondCoreProfileWindowStart;
  // Kind of the frame the render thread is drawing (RenderFrameKind) and
  // its render-thread milliseconds so far.
  uint8_t renderFrameKind = 0U;
  double renderFrameCpuMs = 0.0;
  // Completed host-overlay work; render thread writes, perf windows exchange.
  std::atomic<uint64_t> uiRenderNanoseconds{0U};
  std::atomic<uint64_t> uiRenderDraws{0U};
  double lastSwapMs = 0.0;
  // The transfer and namespace of the last presented visual sample: a
  // dropped in-between frame presents it again.
  std::optional<std::pair<Oot3dNativeGame::Oot3dPicaDisplayTransferSubmission,
                          uint64_t>>
      lastPresentedVisual;
  // Cumulative counters for logs/perf.txt (written by the render thread,
  // read by the guest thread under the mutex).
  struct VisualUnmatchedTotals {
    uint64_t Transitions = 0;
    uint64_t WithUnmatched = 0;     // transitions with any unmatched draw
    uint64_t UnmatchedPrevious = 0;
    uint64_t UnmatchedCurrent = 0;
    uint64_t CarriedCurrent = 0;
    uint64_t InsertedPrevious = 0;
    uint64_t WithoutCamera = 0;
    uint64_t CameraMeasured = 0;
    uint64_t Discontinuities = 0;
    // Effect quad batches (Oot3dPicaVisualQuadBatchStats), window totals.
    uint64_t QuadBatches = 0;
    uint64_t QuadPaired = 0;
    uint64_t QuadCountChanged = 0;
    uint64_t QuadRematched = 0;
    uint64_t QuadNew = 0;
    uint64_t QuadDropped = 0;
    uint64_t QuadRejectCorners = 0;
    uint64_t QuadRejectJoin = 0;
    uint64_t QuadRejectCap = 0;
    uint64_t QuadRejectUnreadable = 0;
  };
  VisualUnmatchedTotals visualUnmatchedTotals;
  struct InterpolationPerfCounters {
    std::array<uint64_t, 5> Frames{};
    std::array<uint64_t, 5> GpuFrames{};
    std::array<double, 5> GpuMs{};
    std::array<double, 5> CpuMs{};
    std::array<double, 5> WaitMs{}; // of CpuMs, blocked at the window acquire
    uint64_t NativeReplaysSkipped = 0;
    uint64_t ReducedRefused = 0;
    uint64_t RepeatFallbacks = 0;
    // In-between frames of the TopScreen pause menu that showed the step
    // image again (oot3d_top_screen_menu_cadence.h; counted as Other).
    uint64_t MenuHeld = 0;
    uint64_t Probes = 0;
    // config/pacer_entry_recover (InterpolationPacingStats): failed and
    // entry probes, scene entries, in-between decisions below full in their
    // entry windows, the current probe interval (back-off), the frames
    // whose render-thread hold (texture pack, grass) left the cost and the
    // frames of an entry window with its work still running.
    uint64_t FailedProbes = 0;
    uint64_t EntryProbes = 0;
    uint64_t StaleProbes = 0; // probes made early for a stale ratio
    uint64_t Entries = 0;
    uint64_t EntryBelowDecisions = 0;
    uint32_t ProbeInterval = 0U;
    uint64_t HoldFrames = 0;
    double HoldMs = 0.0;
    uint64_t EntryWorkFrames = 0;
    uint64_t LevelChanges = 0;
    uint8_t Level = 0;
    bool GpuTimer = false;
    double GpuFactor = 1.0;
    double StepCostMs = 0.0;
    double FullEstimateMs = 0.0;
    double ReducedEstimateMs = 0.0;
    double BudgetMs = 0.0;
    double DecisionBudgetMs = 0.0; // BudgetMs minus config/interp_margin_ms
    float ReducedScale = 0.0F;
    // Render-thread visual-frame preparation (matching + analysis) and
    // sampling, cumulative (copy of visualInterpolationTiming).
    Oot3dNativeGame::Oot3dPicaVisualInterpolationTiming VisualTiming{};
    // Draws without a partner between two guest frames (copy of
    // visualUnmatchedTotals): what config/interp_exact_step and
    // config/interp_carry_unmatched act on.
    VisualUnmatchedTotals Unmatched{};
    // Presentation cadence (cadenceGovernor): counters, the lock, the hold
    // and the game-thread step pair p90; guest frames never shown.
    Oot3dNativeGame::CadenceStats Cadence{};
    bool CadenceThirty = false;
    double CadenceHoldSeconds = 0.0;
    double GamePairP90Ms = 0.0;
    uint64_t SupersededFrames = 0;
    // The rate the governors are configured for and the cadence mode in
    // effect (config/fps60_mode at 60, legacy at 30): both change with
    // L3+R3 > Video > FPS.
    uint32_t RateHz = 0U;
    Oot3dNativeGame::Fps60Mode CadenceMode = Oot3dNativeGame::Fps60Mode::Legacy;
    // Dynamic resolution (config/dynamic_resolution): on, current and lowest
    // scale, the controller's pair average and its changes.
    bool DrsActive = false;
    float DrsScale = 0.0F;
    float DrsMinScale = 0.0F;
    Oot3dNativeGame::DynamicResolutionSixtyMode DrsMode =
        Oot3dNativeGame::DynamicResolutionSixtyMode::Dynamic;
    double DrsPairMs = 0.0;
    Oot3dNativeGame::DynamicResolutionStats Drs{};
  };
  std::mutex interpolationPerfMutex;
  InterpolationPerfCounters interpolationPerf;
  std::optional<RenderStreamStop> renderStreamStop;
  bool renderingStopped = false;
  // The run closed itself (frame limit, structural scenario, dev lab quit):
  // the frames it already submitted still complete (screenshots, captures)
  // before rendering stops. Any other exit (Quit, HOME > Close, the window)
  // discards them.
  std::atomic<bool> scriptedExit{false};
  std::vector<Oot3dNativeGame::Oot3dPicaDrawSubmission> drainedDraws;
  bool quickSaveKeyWasDown = false;
  bool quickLoadKeyWasDown = false;
  bool automatedStateSaved = false;
  bool automatedStateSaveFailed = false;
  // The settings block of the --load-state file, for --convert-state.
  std::optional<std::string> initialStateHostSettings;
  std::optional<uint32_t> automatedStateSavedAtRunFrame;
  std::optional<uint32_t> automatedStateSavedAtGuestFrame;
  NativeA32BenchmarkWindow benchmark;
  const char* pacingTrace{};
  bool measurePacing{};
  std::unique_ptr<Fast::Renderer::FrameTimeDistribution> benchmarkFrameTimes{};
  // Measurement starts after the initial preparation and the warm-up frames.
  bool benchmarkMeasurementStarted = false;
  std::chrono::steady_clock::time_point lastCompletedFrameTime{};
  const char* cpuProbeEnvironment{};
  bool cpuProbeRequested{};
  CpuProbe::Totals benchmarkCpuPhases{};
  uint32_t guestFrameBeginWidth = 0;
  uint32_t guestFrameBeginHeight = 0;
  uint64_t guestFrameBeginSettings = 0;
  bool guestFrameBeginNativePresentation = false;
  const char* parallelPresentationEnvironment{};
  bool parallelPresentation{};
  Fast::Fast3dGui *fast3dGui{};
  std::optional<GuiRendererRoutingReset> guiRendererRoutingReset;
  // Split screen's layout this host frame (game thread; captured by the
  // frame's begin, which places the halves or takes them away): drop-in's
  // dip result, or always with headless/scripted player 2.
  bool splitHalves = false;
  // Render thread: the halves are set in the renderer (a change rebuilds
  // player 1's top-screen targets) with each half's fill (a fill switch at
  // a scene load reshapes that half's), and the timing of the last change:
  // the rebuild's milliseconds at the frame begin and the longest frame
  // begin to begin over the kSplitLayoutFrames after it (the hitch), handed
  // to the game thread's log by Serial.
#if defined(__SWITCH__) && defined(OOT3D_MM3D_BUILD)
  uint8_t mm3dVisibleSlots = 0;
  Oot3dNativeGame::Mm3dNameEntry mm3dNameEntry;
  Fast::Renderer3ds::PicaRenderBackend::PicaScanoutRegion mm3dLowerRegion{};
#endif
  bool splitRegionsSet = false;
  std::array<Oot3dNativeGame::SplitScreenProbeOptions::Fill, 2> splitRegionFills{};
  struct SplitLayoutTiming {
    std::chrono::steady_clock::time_point LastBegin{};
    uint32_t FramesLeft = 0U;
    double RebuildMs = 0.0;
    double LongestFrameMs = 0.0;
    double FirstFrameMs = 0.0;
    bool ToHalves = false;
    // A fill switch within the halves (not a layout change): each half's
    // fill before and now.
    bool FillSwitch = false;
    std::array<Oot3dNativeGame::SplitScreenProbeOptions::Fill, 2> FillsBefore{};
    std::array<Oot3dNativeGame::SplitScreenProbeOptions::Fill, 2> Fills{};
    std::atomic<uint32_t> Serial{0U};
  } splitLayoutTiming;
  uint32_t splitLayoutLogged = 0U;
  static constexpr uint32_t kSplitLayoutFrames = 6U;
  // The second instance's GPU work (splitScreenProbe's, while player 2
  // plays; game thread), drawn in the right half.
  Oot3dNativeGame::NativeGuestPicaView *splitView = nullptr;
  // The renderer placed the two pictures in their halves (render thread
  // writes, game thread reads): only then does player 1's HUD, and its
  // touch targets, take the left half.
  std::atomic<bool> splitRegionsPlaced{false};
  // Render thread only: the replay of its frames in their own namespace,
  // the last one shown (repeated until the next), the copy versions its
  // draws may still sample (pinned with player 1's) and the sample scratch.
  Oot3dNativeGame::Oot3dPicaPresentationScheduler splitViewScheduler;
  std::optional<Oot3dNativeGame::Oot3dPicaDisplayTransferSubmission> splitViewShown;
  std::vector<Fast::Renderer3ds::PicaTextureCopyReference> splitViewCopyReferences;
  Oot3dNativeGame::Oot3dPicaVisualFrameViewSample splitViewSample;
  // fps60: player 2's picture in the delayed presentation as player 1's
  // (oot3d_split_view_cadence.h; render thread): its last two frames, their
  // prepared pair, the pair's continuity and whether its in-between frame
  // is still to show.
  std::optional<Oot3dNativeGame::Oot3dPicaVisualFrame> splitViewPrevious;
  std::optional<Oot3dNativeGame::Oot3dPicaVisualFrame> splitViewLatest;
  Oot3dNativeGame::Oot3dPicaPreparedVisualTransition splitViewTransition;
  Oot3dNativeGame::Oot3dPicaVisualContinuityTracker splitViewContinuity;
  bool splitViewTransitionOptionsSet = false;
  bool splitViewInBetweenDue = false;
  // perf.txt split_view: (written by the render thread, read per window).
  struct SplitViewRenderStats {
    std::atomic<uint64_t> Frames{0U};
    std::atomic<uint64_t> Repeats{0U};
    // Of the presents: in-between frames drawn, and in-between frames that
    // showed the last picture again (player 1's drop or cadence, player 2's
    // pause page).
    std::atomic<uint64_t> InBetweens{0U};
    std::atomic<uint64_t> InBetweensHeld{0U};
    std::atomic<uint64_t> Failures{0U};
    std::atomic<uint64_t> Nanoseconds{0U};
    std::atomic<uint64_t> HudFailures{0U};
    // Presents of 20 ms or more (the first 32 logged with their parts).
    std::atomic<uint64_t> SlowPresents{0U};
    // Faster presents of a covered join that made or left textures (the
    // first 64 logged).
    std::atomic<uint64_t> CoveredPresentLines{0U};
    // The last present that ran a frame made every texture it drew (none
    // left for later presents by the covered join's cap; RevealGate), and
    // the draws so left over in all.
    std::atomic<bool> TexturesSettled{false};
    std::atomic<uint64_t> DeferredDraws{0U};
  } splitViewStats;
  uint64_t splitViewPerfFrames = 0U;
  uint64_t splitViewPerfRepeats = 0U;
  uint64_t splitViewPerfInBetweens = 0U;
  uint64_t splitViewPerfInBetweensHeld = 0U;
  uint64_t splitViewPerfNanoseconds = 0U;
  // fill= of mode=view: how both pictures fill their halves (letterbox,
  // tall, zoom); set before the instance starts, read by every thread after.
  Oot3dNativeGame::SplitScreenProbeOptions::Fill splitFill =
      Oot3dNativeGame::SplitScreenProbeOptions::Fill::Letterbox;
  // Player 1's half as shown (game thread): fill=tall zooms in its zoom
  // rooms, decided as its scene loads (PublishNativeSceneView's scene id).
  Oot3dNativeGame::SplitScreenFillFollower splitPlayerOneFill{
      Oot3dNativeGame::SplitScreenProbeOptions::Fill::Letterbox};
  // config/split_screen as read at start (each join's instance and player 2
  // are made from it).
  Oot3dNativeGame::SplitScreenProbeOptions splitOptions;
  // The start's options line (the split log's first).
  std::string splitStartLine;
  // Drop-in (oot3d_split_screen_join.h; game thread): on with player 2's
  // own controller (input=pad, mode=view); its phases, the offer and its
  // toast, the layout's dip, the controller that joined, the seconds it
  // counts in, the frames player 2's view had shown at the join (more: its
  // first frame is on screen) and when the join started.
  bool splitDropIn = false;
  Oot3dNativeGame::SplitScreenJoin::Offer splitOffer;
  Oot3dNativeGame::SplitScreenJoin::LayoutDip splitDip;
  uint32_t splitPlayerTwoPad = 0U;
  Oot3dNativeGame::SplitScreenJoin::LeftPad splitLeftPad;
  bool splitHandheld = false;
  // The lone Joy-Cons the last poll read (SplitScreenJoin::Pads::Lone): one
  // on controller 1 is never player 1's beside the console's own controls.
  std::uint8_t splitLoneJoyCons = 0U;
  // Player 1 in gameplay as the offer sees it (StaysInNativeGameplay: its
  // scene changes keep it), looked at every frame.
  bool splitPlayerOneInGameplay = false;
  bool splitPlayerTwoGone = false;
  Oot3dNativeGame::SplitScreenJoin::Machine splitJoin;
  std::chrono::steady_clock::time_point splitClockStart = std::chrono::steady_clock::now();
  uint64_t splitViewFramesAtJoin = 0U;
  uint64_t splitViewDeferredAtJoin = 0U;
  Oot3dNativeGame::SplitScreenJoin::RevealGate splitReveal;
  double splitJoinStartedAt = 0.0;
  // Closing: the render thread has been asked to forget player 2's frames
  // and HUD (splitReleasing) and has done so (splitViewReleased).
  bool splitReleasing = false;
  std::atomic<bool> splitViewReleased{false};
  // Shared with L3+R3 > Game > Split screen (the setting, live; Player 2
  // leaves).
  std::shared_ptr<Oot3dNativeGame::SplitScreenJoin::Control> splitJoinControl =
      std::make_shared<Oot3dNativeGame::SplitScreenJoin::Control>();
  // The controllers, from drop-in's first use: the offer, player 2's join
  // and leave buttons, player 1's npad, Joy-Cons split
  // (oot3d_native_a32_window_player_two.h).
  std::unique_ptr<SplitScreenSeats> splitSeats;
  // Split screen: the second instance as player 2 (its HUD and pad,
  // oot3d_native_a32_window_player_two.h), made at each join. Before
  // splitScreenProbe, so it outlives the instance's thread.
  std::unique_ptr<SplitScreenPlayerTwo> splitPlayerTwo;
  // Its half's fill switches logged so far (UpdateSplitScreenJoin; 0 at
  // each join).
  uint32_t splitPlayerTwoFillsLogged = 0U;
  // Render thread only: player 2's newest HUD (drawn again until the next)
  // and the renderer it was built for.
  std::vector<oot3d::ui::UiPrimitive> splitHudGameplay;
  std::vector<oot3d::ui::UiPrimitive> splitHudOcarina;
  oot3d::ui::N64UiCanvasMode splitHudGameplayCanvas = oot3d::ui::N64UiCanvasMode::Widescreen16x9;
  // Player 1's controls read from their npad this frame (controllers=joycons,
  // or controller 1 offered to or played by player 2: the handheld).
  Oot3dNativeGame::NativeSwitchPadSample splitPlayerOnePad;
  // The controllers player 1's rumble shakes (UpdateSplitScreenPads,
  // SplitScreenJoin::PlayerOneRumbleControllers): controller 1 without drop-in.
  std::uint8_t splitPlayerOneRumble = Oot3dNativeGame::SplitScreenJoin::PadBit(1U);
  // Player 2's controller this frame (UpdateSplitScreenPads).
  SplitScreenSeats::Buttons splitPlayerTwoButtons;
  Oot3dNativeGame::SplitScreenJoin::MenuOwner splitMenuOwner;
  // logs/splitscreen_probe.txt (the session's and each join's instance's
  // lines; readable while the game runs), made at its first line. Before
  // splitScreenProbe.
  std::unique_ptr<Oot3dNativeGame::AsyncLineWriter> splitLog;
  // config/split_screen (oot3d_splitscreen_probe.h): a second game
  // instance on its own host thread, while player 2 plays. Last: it goes
  // first.
  std::unique_ptr<Oot3dNativeGame::SplitScreenProbeRunner> splitScreenProbe;
};

} // namespace Oot3dA32Window
