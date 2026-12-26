// Native A32 window: the session driver (Run, Finish) and the guest-run helpers the session files share.
#include "oot3d_native_a32_window.h"
#include "oot3d_native_a32_window_session.h"
#include "oot3d_native_a32_window_summary.h"
#include "oot3d_hang_watchdog.h"
#include "oot3d_game_log.h"
#include "oot3d_native_kernel_options.h"
#include "oot3d_switch_guard_alloc.h"
#include "oot3d_switch_threads.h"
#include "fast/backends/gfx_deko3d.h"
#include "oot3d_romfs_mods.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>

namespace Oot3dA32Window {

#if defined(__SWITCH__)
namespace {
std::string FormatSwitchBootStage(const char* stage) {
  std::ostringstream stream;
  stream << "status=launching\n"
         << "stage=" << stage << '\n';
#if defined(OOT3D_MM3D_BUILD)
  stream << "game=mm3d_usa_v1.1\n"
         << "whole_aot_entries="
         << Oot3dNativeGame::Oot3dCompiledFunctionEntryPoints(
                true, false).size() << '\n'
         << "fixed_address_hook_count=" << gSwitchBlockHookCount << '\n';
#else
  stream << "whole_aot_functions=12419\n"
         << "host_boundaries=3\n"
         << "residual_a32=0\n";
#endif
  stream
         << "block_hook_count=" << gSwitchBlockHookCount << '\n'
         << "block_hooks_sorted=" << (gSwitchBlockHooksSorted ? 1 : 0)
         << '\n'
         << "block_hooks_contain_process_entry="
         << (gSwitchBlockHooksContainProcessEntry ? 1 : 0) << '\n'
         << "host_frames=" << gSwitchRuntimeHostFrames << '\n'
         << "guest_frames=" << gSwitchRuntimeGuestFrames << '\n'
         << "ui_profile=" << gSwitchUiProfile << '\n'
         << "gameplay_timing=" << gSwitchGameplayTiming << '\n'
         << "presentation_rate_hz=" << gSwitchPresentationRateHz << '\n'
         << "visual_interpolation=" << (gSwitchVisualInterpolation ? 1 : 0)
         << '\n'
         << "control_profile=" << gSwitchControlProfile << '\n'
         << "topscreen_211_assets=" << (gSwitchTopScreen211Assets ? 1 : 0)
         << '\n'
         << "romfs_mods=" << Oot3dNativeGame::RomFsModsStartupState().BootStatus << '\n'
         << "whole_aot_block_budget=" << gSwitchWholeAotBlockBudget << '\n'
         << "whole_aot_block_limit_exits="
         << gSwitchWholeAotBlockLimitExits << '\n'
         << "pica_geometry_cache_enabled="
         << (gSwitchPicaGeometryCacheEnabled ? 1 : 0) << '\n'
         << "pica_geometry_persistent_draws="
         << gSwitchPicaGeometryPersistentDraws << '\n'
         << "pica_geometry_persistent_uploads="
         << gSwitchPicaGeometryPersistentUploads << '\n'
         << "pica_geometry_registry_entries="
         << gSwitchPicaGeometryRegistryEntries << '\n';
  return std::move(stream).str();
}
} // namespace

void WriteSwitchBootStage(const char* stage) {
  (void)Oot3dNativeGame::RecordSwitchBootStage(stage);
  (void)Oot3dNativeGame::SwitchBootStatusFile().WriteNow(FormatSwitchBootStage(stage));
}

void PostSwitchBootStage(const char* stage) {
  (void)Oot3dNativeGame::RecordSwitchBootStage(stage);
  Oot3dNativeGame::SwitchBootStatusFile().Post(FormatSwitchBootStage(stage));
}
#endif

void WriteA32BlockTrace(const std::filesystem::path &path,
                        const NativeWidescreenProjectionState &runtime) {
  const auto parent = path.parent_path();
  if (!parent.empty()) {
    std::filesystem::create_directories(parent);
  }
  std::ofstream stream(path, std::ios::binary | std::ios::trunc);
  if (!stream) {
    throw std::runtime_error("cannot open A32 block trace: " + path.string());
  }
  stream << nlohmann::json({
                               {"format", "oot3d_a32_block_trace_v2"},
                               {"records", runtime.BlockTrace.size()},
                               {"records_observed",
                                runtime.BlockTraceRecordsObserved},
                               {"truncated", runtime.BlockTraceTruncated},
                           })
                .dump()
         << '\n';
  for (const auto &record : runtime.BlockTrace) {
    stream
        << nlohmann::json(
               {
                   {"host_frame", record.HostFrame},
                   {"pc", record.Pc},
                   {"memory_write_generation", record.MemoryWriteGeneration},
                   {"memory_write_fingerprint", record.MemoryWriteFingerprint},
                   {"fast_read_mismatch_count", record.FastReadMismatchCount},
                   {"last_fast_read_mismatch_address",
                    record.LastFastReadMismatchAddress},
                   {"last_fast_read_mismatch_value",
                    record.LastFastReadMismatchValue},
                   {"last_checked_read_mismatch_value",
                    record.LastCheckedReadMismatchValue},
                   {"r", record.Registers},
                   {"cpsr", record.Cpsr},
                   {"fpscr", record.Fpscr},
                   {"thread_pointer", record.ThreadPointer},
                   {"vfp", record.Vfp},
                   {"exclusive_address", record.ExclusiveAddress},
                   {"exclusive_token", record.ExclusiveToken},
                   {"exclusive_size", record.ExclusiveSize},
                   {"exclusive_valid", record.ExclusiveValid},
               })
               .dump()
        << '\n';
  }
  if (!stream) {
    throw std::runtime_error("cannot write A32 block trace: " + path.string());
  }
}

Oot3dNativeGame::NativeA32ProcessRunResult
RunUntilGuestWait(Oot3dNativeGame::NativeA32Process &process,
                  uint32_t wholeAotBlockBudget,
                  const std::function<void()> *betweenRuns) {
  static const bool diagnoseWait = std::getenv("TRIAEVUM_DIAGNOSE_GUEST_WAIT") != nullptr;
  const auto waitStart = diagnoseWait ? std::chrono::steady_clock::now()
                                    : std::chrono::steady_clock::time_point{};
  // A block-limit exit unwinds the native whole-AOT call chain. The caller
  // resumes it immediately: this is a stack-safety boundary, not an SDL event
  // pump or guest scheduling boundary.
  auto result = process.Run(wholeAotBlockBudget);
  while (result.Kind == Oot3dNativeGame::NativeA32ProcessRunKind::Yielded) {
    // Low-priority workers may poll indefinitely. Once the foreground is
    // waiting, let the host deliver its timers, HID and GPU completions.
    // The worker stays Ready and resumes after those events, not next boot.
    if (process.OnlyBackgroundThreadsReady()) return result;
    if (diagnoseWait && std::chrono::steady_clock::now() - waitStart > std::chrono::seconds(20)) {
      for (uint32_t id = 0; id < process.ThreadCount(); ++id) {
        const auto* thread = process.ThreadState(id);
        if (thread != nullptr)
          std::fprintf(stderr, "GUEST_WAIT_TIMEOUT thread=%u pc=%08x lr=%08x sp=%08x r0=%08x r1=%08x r2=%08x\n",
                       id, thread->r[15], thread->r[14], thread->r[13],
                       thread->r[0], thread->r[1], thread->r[2]);
      }
      throw std::runtime_error("guest did not reach a wait boundary within diagnostic deadline");
    }
    if (betweenRuns != nullptr) (*betweenRuns)();
    result = process.Run(wholeAotBlockBudget);
  }
  return result;
}

void RequireRunnableGuest(
    const Oot3dNativeGame::NativeA32ProcessRunResult &result) {
  if (result.Kind == Oot3dNativeGame::NativeA32ProcessRunKind::Faulted) {
    // The report (registers, backtrace, memory, area, last perf windows) goes
    // to the game log only; boot-status.txt and the error screen keep the
    // one-line error of the exception.
    if (!result.GuestReport.empty()) {
      LogFatalErrorForDemo(
          (result.GuestReport + Oot3dNativeGame::GuestFaultPerf().Format()).c_str());
    }
    throw std::runtime_error("native A32 process faulted: " + result.Error);
  }
}

// config/second_core: guest threads that asked for processor 1 (the sound
// thread) run on their own host thread, pinned to core 1
// (SwitchThreadRole::GuestCore1). From here on the game thread holds the
// kernel lock for all its host work; NativeA32Process::Run releases it
// around guest code (oot3d_native_a32_second_core.h).
void NativeA32WindowSession::StartSecondCore() {
  auto &process = *processStorage;
  process.EnableSecondCore();
  process.Kernel().Lock();
  // With the host audio stream the DSP frames run on the second core's host
  // thread (DeliverDspAudioFrameOnSecondCore); without it (SDL player and
  // its resampler on the game thread) the game thread's pump delivers them.
  dspOnSecondCore = hostAudioStream != nullptr;
  if (dspOnSecondCore) {
    process.SetSecondCoreIdleWork(
        {[this] { return deferredDspAudioFrames != 0U; },
         [this] { DeliverDspAudioFrameOnSecondCore(); }});
  } else {
    secondCorePump = [this] { PumpDspAudioFrame(); };
  }
  const uint32_t budget = launch.WholeAotBlockBudget;
  secondCoreThread = std::thread([&process, budget] {
    Oot3dNativeGame::PlaceSwitchThread(Oot3dNativeGame::SwitchThreadRole::GuestCore1);
    process.RunSecondCore(budget);
  });
}

void NativeA32WindowSession::StopSecondCore() noexcept {
  if (!secondCoreThread.joinable()) return;
  auto &process = *processStorage;
  process.RequestSecondCoreStop();
  {
    // It may be waiting for the lock to see the request.
    const Oot3dNativeGame::SecondCore::KernelRelease release(process.Kernel());
    secondCoreThread.join();
  }
  process.SetSecondCoreIdleWork({});
  dspOnSecondCore = false;
  process.DisableSecondCore();
  process.Kernel().Unlock();
}

// Split screen (L3+R3 > Game > Split screen, config/split_screen,
// oot3d_splitscreen_probe.h): a second game instance beside this one, on
// its own host thread, with the same image, RomFS mods and language and its
// own save folder beside savedata. With player 2's own controller
// (input=pad, mode=view: the default) it is drop-in: nothing runs while
// player 1 plays alone; other controllers are offered the join and the
// first one's join button splits the screen and boots player 2
// (oot3d_split_screen_join.h,
// oot3d_native_a32_window_split_view.cpp). Headless and scripted input
// (test words) boot at once with split=on.
void NativeA32WindowSession::StartSplitScreenProbe() {
#if defined(OOT3D_MM3D_BUILD)
  // The secondary OoT instance installs its own guest-PC hooks.
  return;
#endif
#if defined(__SWITCH__)
  const std::filesystem::path gameConfig = "sdmc:/switch/mm3d/config";
#else
  const std::filesystem::path gameConfig =
      std::filesystem::path(launch.Host.ConfigurationPath).parent_path() / "config";
#endif
  // No file: the defaults (drop-in on).
  const auto text = Oot3dNativeGame::ReadSplitScreenConfig(gameConfig);
  std::vector<std::string> rejected;
  auto options = Oot3dNativeGame::ParseSplitScreenProbeOptions(text.value_or(std::string()), &rejected);
  // Player 2's plans and the audio threads off its core 1 (config/offload_split).
  options.Offload = offload.Split;
  std::string line = std::string("splitscreen_probe: split=") + (options.On ? "on" : "off") +
                     " minutes=" + std::to_string(options.Minutes) +
                     " log_s=" + std::to_string(options.LogSeconds) + " save=" + options.SaveFolder +
                     (options.Presentation == Oot3dNativeGame::SplitScreenProbeOptions::Mode::View
                          ? " mode=view"
                          : " mode=headless") +
                     (options.Layout == Oot3dNativeGame::SplitScreenProbeOptions::Fill::Tall   ? " fill=tall"
                      : options.Layout == Oot3dNativeGame::SplitScreenProbeOptions::Fill::Zoom ? " fill=zoom"
                                                                                               : " fill=letterbox") +
                     (options.Script == Oot3dNativeGame::SplitScreenProbeOptions::Input::Pad
                          ? " input=pad pad=" + (options.Pad == 0U ? std::string("any") : std::to_string(options.Pad))
                          : std::string()) +
                     (options.Holding == Oot3dNativeGame::SplitScreenProbeOptions::Controllers::JoyCons
                          ? " controllers=joycons"
                          : " controllers=separate") +
                     (options.Link ? " link=on" : " link=off") +
                     (!options.JoyConTest.has_value() ? std::string()
                      : *options.JoyConTest == Oot3dNativeGame::NativeJoyConSide::Left
                          ? std::string(" joycon_test=left")
                          : std::string(" joycon_test=right")) +
                     std::string(options.PlayerTwoFile == 0U ? " p2file=own" : " p2file=active") +
                     (options.LockThirty ? " lock30=on" : " lock30=off") +
                     (options.Offload ? " offload_split=1" : " offload_split=0");
  for (const auto &word : rejected) line += " rejected=" + word;
  Oot3dNativeGame::WriteGameLog(line);
  splitStartLine = line;
  splitClockStart = std::chrono::steady_clock::now();
  splitOptions = std::move(options);
  const bool view = splitOptions.Presentation == Oot3dNativeGame::SplitScreenProbeOptions::Mode::View;
  const bool pad = splitOptions.Script == Oot3dNativeGame::SplitScreenProbeOptions::Input::Pad;
  // Steady 30 FPS while split (live from the menu, UpdateSplitLockThirty).
  splitJoinControl->LockThirty.store(splitOptions.LockThirty, std::memory_order_release);
  if (view) {
    splitFill = splitOptions.Layout;
    splitPlayerOneFill = Oot3dNativeGame::SplitScreenFillFollower(splitFill);
    // Both games' SariaUI HUDs build the same HD number atlases: the second
    // takes the first's (player 2's first HUD stalled its game 2 s).
    if (sariaInterface) Oot3dNativeGame::SariaHudTextures::ShareNumberAtlases(true);
  }
  if (view && pad) {
    // Drop-in: the setting and player 2's file live from the menu; the
    // controllers are read only while the setting is on
    // (UpdateSplitScreenJoin).
    splitDropIn = true;
    splitOffer = Oot3dNativeGame::SplitScreenJoin::Offer(splitOptions.Pad);
    splitJoinControl->DropIn.store(splitOptions.On, std::memory_order_release);
    splitJoinControl->PlayerTwoFile.store(splitOptions.PlayerTwoFile, std::memory_order_release);
    splitJoinControl->Active.store(true, std::memory_order_release);
    return;
  }
  if (!splitOptions.On) return;
  OpenSplitLog();
  if (view) {
    splitHalves = true;
    splitDip = Oot3dNativeGame::SplitScreenJoin::LayoutDip(true);
  }
  BootSplitScreenPlayerTwo();
}

void NativeA32WindowSession::OpenSplitLog() {
  if (splitLog != nullptr) return;
#if defined(__SWITCH__)
  const std::filesystem::path logPath = "sdmc:/switch/mm3d/logs/splitscreen_probe.txt";
#else
  const std::filesystem::path logPath = "splitscreen_probe.txt";
#endif
  // Each line appended and the file closed again on a service thread
  // (perf.txt's writer): a file the game keeps open reads as empty on the
  // Switch while it runs, and session scripts wait for lines of this one.
  std::error_code ignored;
  std::filesystem::create_directories(logPath.parent_path(), ignored);
  std::ofstream(logPath, std::ios::trunc).close();
  splitLog = std::make_unique<Oot3dNativeGame::AsyncLineWriter>(logPath.string(), 256U);
  splitLog->Push(splitStartLine + '\n');
}

void NativeA32WindowSession::BootSplitScreenPlayerTwo() {
  const auto started = std::chrono::steady_clock::now();
  OpenSplitLog();
  splitJoinControl->SaveFailed.store(false, std::memory_order_release);
  splitOptions.SaveFailed = &splitJoinControl->SaveFailed;
  splitOptions.SavedJoin.reset();
  if (splitOptions.PlayerTwoFile != 0U) {
    // The accepted join runs on P1's thread. Drain posted saves, not an
    // unsaved-game serialization, then capture the bank and s32 active slot.
    if (hostServicesStorage) hostServicesStorage->DrainSaveWrites();
    splitOptions.SavedJoin = Oot3dNativeGame::CaptureNativeSavedJoin(
        processStorage->Memory(), Oot3dNativeGame::ReadNativeGuestView(processStorage->Memory()));
    if (!splitOptions.SavedJoin) {
      splitJoinControl->SaveFailed.store(true, std::memory_order_release);
      WriteSplitScreenLine("splitscreen_probe: saved-file join refused: P1 has no validated gameplay slot/bank");
    }
  }
  const auto &options = splitOptions;
  Oot3dNativeGame::NativeHeadlessInstanceConfig instance;
  instance.Manifest = *manifest;
  // p2file=active: the instance's thread copies player 1's last-saved active
  // file first (the runner's playerOneSaves) and boots on the copy.
  instance.SaveDataDirectory = saveDataDirectory.parent_path() / options.SaveFolder;
  instance.RomFsOverlay = romFsOverlay;
  instance.SystemLanguage = languageSettings->SystemId();
  instance.WholeAotBlockBudget = launch.WholeAotBlockBudget;
  // Player 1's config/kernel_svc as read at start (no SD reads here).
  instance.FastSvc = hostConfig.FastSvc;
  const bool view = options.Presentation == Oot3dNativeGame::SplitScreenProbeOptions::Mode::View;
  // Player 2: the TopScreen profile on its half (HUD, pages, item buttons,
  // free camera, ocarina lane; mode=view) and its pad (input=pad); fill=tall
  // makes its frustum the half's shape. Player 1's settings as they are now.
  SplitScreenPlayerTwo::Config playerTwo;
  playerTwo.TopScreen = view && launch.UiProfile == Oot3dNativeGame::Oot3dUiProfile::TopScreen &&
                        uiRenderBackendStorage.has_value();
  playerTwo.TopScreenSettings = activeTopScreenConfig;
  playerTwo.UiAtlasAvailable =
      topScreenTextureOverridePackPointer != nullptr &&
      topScreenTextureOverridePack.FindProfileTexture(Oot3dNativeGame::kTopScreen30UiAtlasSemantic) != nullptr;
  // Its SariaUI HUD is always on a half: its HUD canvas's layout
  // (SplitHudSariaLayout; player 1's follows the halves, UpdateSplitHudLayout).
  // Its SariaUI pages and song list: player 1's art (the save throbber, the
  // maps' composed images, taken at its construction here), the item preview
  // at the half's scale, the page title only over the header on a tall/zoom
  // half (SetSplitHalf).
  if (sariaInterface) {
    playerTwo.Saria = SplitHudSariaLayout(view);
    playerTwo.SariaPauseArt = &sariaPause;
    playerTwo.SariaFilesArt = &sariaFiles;
    playerTwo.SariaPreviewViewScale = SplitPreviewViewScale(view, splitFill);
    playerTwo.SariaZoomPreviewViewScale =
        SplitPreviewViewScale(view, Oot3dNativeGame::SplitScreenProbeOptions::Fill::Zoom);
    playerTwo.SariaSplitHalf = SplitPagesOnHalf(view);
  }
  playerTwo.TexturePack = topScreenTextureOverridePackPointer;
  playerTwo.CustomTextures = uiCustomTextureSource;
  playerTwo.UiBackend = uiRenderBackendStorage.has_value() ? &*uiRenderBackendStorage : nullptr;
  if (splitFill == Oot3dNativeGame::SplitScreenProbeOptions::Fill::Tall)
    playerTwo.TallPresentation = SplitHalfPresentation();
  playerTwo.FovMultiplier = Fast::Oot3d::GraphicsSettingsRuntime::Instance().Snapshot().FovMultiplier;
  playerTwo.Pad = options.Script == Oot3dNativeGame::SplitScreenProbeOptions::Input::Pad;
  playerTwo.PadNumber = options.Pad;
  playerTwo.JoyConTest = options.JoyConTest;
  playerTwo.Controls = controlConfigRuntime;
  if (options.PlayerTwoFile == Oot3dNativeGame::kSplitScreenActiveSavedFile)
    playerTwo.ActiveSavedJoin = options.SavedJoin;
  // The in-process LAN link (link=on): player 1's session hosts it, player
  // 2's joins; a new wire at each join. Player 2's reads no settings (no SD
  // card access on this thread: LanMultiplayer::CreateLinked).
  const auto linkStart = std::chrono::steady_clock::now();
  if (view && options.Link && lanMultiplayer) {
    auto link = Oot3dNativeGame::Lan::CreateInProcessLink();
    lanMultiplayer->Link(std::move(link[0]), std::nullopt, "P1");
    playerTwo.Lan = Oot3dNativeGame::LanMultiplayer::CreateLinked(
        std::move(link[1]),
        Oot3dNativeGame::Lan::Address{Oot3dNativeGame::Lan::InProcessLinkIp(0), Oot3dNativeGame::Lan::kDefaultGamePort},
        "P2");
    playerTwo.Lan->ShareWalletAuthority(*lanMultiplayer);
  }
  const auto playerTwoStart = std::chrono::steady_clock::now();
  // Its hooks go on the instance's config on the instance's thread
  // (SplitScreenProbeClient::Install), as the p2file= copy is made there.
  if (playerTwo.TopScreen || playerTwo.Pad || playerTwo.TallPresentation.has_value() || playerTwo.Lan != nullptr ||
      playerTwo.ActiveSavedJoin.has_value())
    splitPlayerTwo = std::make_unique<SplitScreenPlayerTwo>(std::move(playerTwo));
  splitPlayerTwoFillsLogged = 0U;
  const auto threadStart = std::chrono::steady_clock::now();
  const uint32_t join = std::max<uint32_t>(1U, splitJoin.Joins());
  splitViewFramesAtJoin = splitViewStats.Frames.load(std::memory_order_relaxed);
  splitViewDeferredAtJoin = splitViewStats.DeferredDraws.load(std::memory_order_relaxed);
  splitViewStats.TexturesSettled.store(false, std::memory_order_relaxed);
  splitReveal.Reset();
  // Player 2's draws captured and planned as player 1's (its config kill
  // switches as read at setup), whether its own worker (offload_split) or
  // its thread builds the plans and decodes their new textures.
  Oot3dNativeGame::NativeGuestPicaViewOptions viewOptions;
  if (submissionQueueStorage.has_value()) {
    viewOptions.LeanCapture = submissionQueueStorage->LeanCapture();
    viewOptions.VertexSnapshotFast = submissionQueueStorage->VertexSnapshotFast();
    viewOptions.TextureSnapshotFast = submissionQueueStorage->TextureSnapshotFast();
  }
  viewOptions.ListWalkFast = picaFrontend.ListWalkFast();
  viewOptions.PlanCanonicalIdentity = picaPlanBuilder.Options().CanonicalIdentity;
  viewOptions.PlanInPlace = picaPlanBuilder.Options().InPlace;
  viewOptions.PlanParallel = picaPlanBuilder.Parallel();
  viewOptions.PredecodeTextures = picaPlanBuilder.PredecodeTexturesEnabled();
  splitScreenProbe = std::make_unique<Oot3dNativeGame::SplitScreenProbeRunner>(
      options, std::move(instance), *splitLog, join, splitPlayerTwo.get(), saveDataDirectory, viewOptions);
  splitView = splitScreenProbe->View();
  const auto ms = [](std::chrono::steady_clock::time_point from, std::chrono::steady_clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
  };
  const auto now = std::chrono::steady_clock::now();
  char text[192];
  std::snprintf(text, sizeof(text),
                "splitscreen_probe: join %u: player 2 joins (game thread %.1f ms: setup %.1f, link %.1f, "
                "player 2 %.1f, thread %.1f)",
                join, ms(started, now), ms(started, linkStart), ms(linkStart, playerTwoStart),
                ms(playerTwoStart, threadStart), ms(threadStart, now));
  WriteSplitScreenLine(text);
}

// Second core: the deferred DSP frames of the host frame go out while the
// game thread runs guest code, one at a time, each once the work the previous
// one woke is done: the sound thread back in its wait on the second core and
// no interrupt-level thread ready on the game thread (as the real DSP's
// 4.9 ms period leaves it). It is parked while the HLE mix updates the shared
// regions in place, so the mix never meets its writes; its processing then
// overlaps the game thread's guest code.
void NativeA32WindowSession::PumpDspAudioFrame() {
  if (deferredDspAudioFrames == 0U) return;
  if (processStorage->AuxiliaryWorkPending()) return;
  --deferredDspAudioFrames;
  ++secondCoreDsp.Pumped;
  DeliverDspAudioFrames(1U, false);
}

void NativeA32WindowSession::Run() {
  Setup();
  if (launch.ConvertStatePath.empty()) StartSplitScreenProbe();
  if (!launch.ConvertStatePath.empty()) {
    // The loaded moment, re-saved before any guest frame runs.
    const std::string *settings =
        initialStateHostSettings ? &*initialStateHostSettings : nullptr;
    const auto outcome = SaveState(launch.ConvertStatePath, false, settings);
    Finish();
    if (outcome != SaveStateOutcome::Saved) {
      throw std::runtime_error("savestate conversion failed: " +
                               (lastSavestateMessage.empty()
                                    ? std::string("a host continuation is pending")
                                    : lastSavestateMessage));
    }
    return;
  }
  auto &window = *windowPointer;
#if defined(__SWITCH__)
  // config/grass (mod): the grass source rules of the product preset (the
  // PC's default Grass object) for the deko3d backend; off without the file.
  // The budgets follow the FPS: the start's here, a change in L3+R3 > Video
  // at once (Deko3dSetGrassFrameRate, RunFrame).
  if (Fast::Deko3dRendererSelected()) {
    static constexpr std::string_view kProductGraphics =
#include "triaevum_product_graphics.inc"
        ;
    Fast::Deko3dConfigureGrass(kProductGraphics, visualInterpolationEnabled);
  }
  // Guard pages (config/guard_alloc) from here on: the boot is left out (it
  // ran out of memory with every small block guarded).
  Oot3dNativeGame::GuardAlloc::Arm();
  // Hang watchdog (oot3d_hang_watchdog.h): logs/hang.txt when the game or
  // the render thread stops for > 3 s. The extra section reads the stream's
  // sync state with try_lock only (it runs while something may be stuck).
  Oot3dNativeGame::HangWatch::Start(
      [](void *user, Oot3dNativeGame::HangWatch::Text &text) {
        auto &session = *static_cast<NativeA32WindowSession *>(user);
        Oot3dNativeGame::NativeRenderCommandStream::SyncSnapshot sync;
        text.Str("stream: shutdown=")
            .Dec(session.renderStream.ShutdownRequested() ? 1U : 0U);
        if (session.renderStream.TryGetSyncSnapshot(sync)) {
          text.Str(" queued=").Dec(sync.Queued)
              .Str(" frames_queued=").Dec(sync.FramesQueued)
              .Str(" busy=").Dec(sync.Busy ? 1U : 0U)
              .Str(" worker_waiting=").Dec(sync.WorkerWaiting ? 1U : 0U)
              .Str(" progress_waiters=").Dec(sync.ProgressWaiters)
              .Str(" stop=").Dec(sync.Stop ? 1U : 0U)
              .Str(" failed=").Dec(sync.Failed ? 1U : 0U)
              .Str(" submitted=").Dec(sync.Submitted)
              .Str(" executed=").Dec(sync.Executed)
              .Str(" submit_waits=").Dec(sync.Waits.SubmitWaits)
              .Str(" drain_waits=").Dec(sync.Waits.DrainWaits)
              .Str(" worker_idle_waits=").Dec(sync.Waits.WorkerIdleWaits)
              .Str(" signals_skipped=").Dec(sync.Waits.SkippedNotifies);
        } else {
          text.Str(" mutex=BUSY");
        }
        if (session.realtimePacerStorage.has_value()) {
          const auto tail = session.realtimePacerStorage->TailCounters();
          text.Str("\npacer: waits=").Dec(tail.Waits)
              .Str(" oversleep_max_us=")
              .Dec(tail.MaximumOversleepNanoseconds / 1000U);
        }
      },
      this);
#endif
  while (window.IsRunning() &&
         processResult.Kind !=
             Oot3dNativeGame::NativeA32ProcessRunKind::Terminated) {
    if (!RunFrame()) break;
  }
  Finish();
}

NativeA32WindowSession::~NativeA32WindowSession() {
#if defined(__SWITCH__)
  // A run that left by an exception never reached Finish.
  Oot3dNativeGame::HangWatch::Stop();
#endif
  splitScreenProbe.reset();
  StopSecondCore();
  StopRendering();
}

void NativeA32WindowSession::StopRendering() noexcept {
  if (renderingStopped) return;
  renderingStopped = true;
  // No queued command starts any more; the one running finishes (and draws
  // no further sample: ExecuteVisualSample checks the stream); the worker is
  // joined. The GL context stays where it was, as before: teardown after
  // this point issues no rendering.
  const size_t discarded = renderStream.Shutdown();
  if (discarded != 0U) {
    std::fprintf(stderr, "TRIAEVUM_RENDER_SHUTDOWN discarded_commands=%zu\n",
                 discarded);
  }
  // The overlay no longer routes into the closed stream.
  guiRendererRoutingReset.reset();
  // After the render worker: resolving a placeholder takes the builder's
  // lock, so the plan worker stops once nobody can resolve any more.
  picaPlanBuilder.StopWorker();
  if (rendererTiming != &phaseTiming && rendererTiming != nullptr) {
    phaseTiming.PicaBackendSeconds += workerPhaseTiming.PicaBackendSeconds;
    phaseTiming.VisualReplaySeconds += workerPhaseTiming.VisualReplaySeconds;
    phaseTiming.PacingWaitSeconds += workerPhaseTiming.PacingWaitSeconds;
    rendererTiming = &phaseTiming;
  }
}

void NativeA32WindowSession::Finish() {
#if defined(__SWITCH__)
  // Before anything the watchdog's extra section reads goes away.
  Oot3dNativeGame::HangWatch::Stop();
#endif
  // The split-screen probe's instance writes its last line and goes.
  splitScreenProbe.reset();
  // The second core's host thread joins first: everything below reads guest
  // state single-threaded.
  StopSecondCore();
  auto &hostServices = *hostServicesStorage;
  auto &frameRatePolicy = *frameRatePolicyStorage;
  auto &blockTraceWriter = *blockTraceWriterStorage;
  auto &process = *processStorage;
  auto &uiLifecycleBridge = *uiLifecycleBridgeStorage;
  auto &submissionQueue = *submissionQueueStorage;
  auto &window = *windowPointer;
  auto &api = *apiPointer;
  auto &preparationScreen = *preparationScreenStorage;
  auto &nativeUiTextureProvider = *nativeUiTextureProviderStorage;
  auto &ocarinaText = *ocarinaTextStorage;
  auto &n64UiRenderer = *n64UiRendererStorage;
  auto &picaSemanticTrace = *picaSemanticTraceStorage;
  auto &presentationScheduler = *presentationSchedulerStorage;
  auto &realtimePacer = *realtimePacerStorage;
  // Before anything is released: frames still queued behind the exit are
  // discarded, not drained (they would run against state the exit tears
  // down), the render worker is joined and the plan worker stopped. Every
  // renderer-owned value below is read after the last command ran, and the
  // shader-source cache with no build still running. A run that closed
  // itself first completes what it submitted (nothing is released yet).
  if (scriptedExit.load() && !renderStream.ShutdownRequested()) renderStream.Drain();
  StopRendering();
  CpuProbe::Thread.Active = false;
  // The audio worker stops before anything below can tear the device down.
  hostAudioStream.reset();

#if defined(__SWITCH__)
  WriteSwitchBootStage(
      processResult.Kind ==
              Oot3dNativeGame::NativeA32ProcessRunKind::Terminated
          ? "runtime_guest_terminated"
          : "runtime_window_closed");
#endif

  if (!launch.AudioPcmDumpPath.empty()) {
    Oot3dNativeGame::WriteStereoPcm16Wave(
        launch.AudioPcmDumpPath,
        Oot3dNativeGame::NativeA32DspHle::NativeSampleRate, pcmDumpSamples);
  }

  blockTraceWriter.Write();
  picaSemanticTrace.Finish();

  WriteNativeA32WindowRuntimeSummary({launch,
      controlConfigRuntime, activeTopScreenConfig, scenarioBootstrap, hdFonts,
      hdFontsLoaded, quickStatePath, hostServices, frameRatePolicy,
      sceneViewProbe, playerTimingProbe, temporalEventLedger, playerTemporalBridge,
      widescreenProjection, enableCompiledFunctions, wholeAotAvailable, enableWholeAot,
      enableManualCompiledFunctions, process, uiLifecycleBridge, nativeCandidateDispatch,
      submissionQueue, hostArgs, window, api,
      nativeUiTextureProvider, ocarinaText, n64UiRenderer, inputTimeline,
      phaseTiming, inputDiagnostics, inputConsumerDiagnostics, nativeControlPollingState,
      shaderSourceCache, audioPlayer, processResult, frameCount,
      runFrameCount, presentationFrameCount, nextVblankTick, lateVblankDeadlineCount,
      maximumVblankDeadlineOvershootTicks, savestateStats, presentationScheduler, visualSampleCadence,
      visualContinuityEpoch, picaStats, visualStats, visualInterpolationTiming,
      vblankCount, dspStats, displayTransferEvents, drawEvents,
      visualTransitionEvents, timing, frameCompositionPolicy, realtimePacer,
      visualInterpolationEnabled, audioOutputDiagnostics, pcmContinuityDiagnostics, pcmDumpSamples,
      screenshotState, publishedSceneViewCount, automatedStateSavedAtRunFrame, automatedStateSavedAtGuestFrame,
      benchmark, benchmarkFrameTimes, cpuProbeRequested, benchmarkCpuPhases,
      picaCompositionTracker, topScreenTextureOverridePackPointer, topScreenTextureOverrideRuntime, preparationScreen,
      lastTopScreenPrimitivesBySubsystem, picaPresentationScheduler, parallelPresentation});

  if (launch.ExtendedDiagnostics &&
      (process.Memory().RangeWatchActive() || watchReportRequested)) {
    const auto& watched = process.Memory().WatchCounters();
    std::fprintf(
        stderr,
        "TRIAEVUM_RAW_COPY_HOST_ACCESS active=%d ranges=%zu typed_reads=%llu typed_writes=%llu "
        "byte_reads=%llu pointer_reads=%llu pointer_writes=%llu byte_writes=%llu "
        "host_byte_writes=%llu fills=%llu suppressed_byte_writes=%llu first_read=0x%08X "
        "first_size=%u first_write=0x%08X first_write_size=%u\n",
        process.Memory().RangeWatchActive() ? 1 : 0,
        process.Memory().WatchedRangeCount(),
        static_cast<unsigned long long>(watched.TypedReads),
        static_cast<unsigned long long>(watched.TypedWrites),
        static_cast<unsigned long long>(watched.ByteReads),
        static_cast<unsigned long long>(watched.PointerReads),
        static_cast<unsigned long long>(watched.PointerWrites),
        static_cast<unsigned long long>(watched.ByteWrites),
        static_cast<unsigned long long>(watched.HostByteWrites),
        static_cast<unsigned long long>(watched.Fills),
        static_cast<unsigned long long>(watched.SuppressedByteWrites),
        watched.FirstReadAddress,
        static_cast<unsigned>(watched.FirstReadSize),
        watched.FirstWriteAddress,
        static_cast<unsigned>(watched.FirstWriteSize));
  }

  if (launch.ScenarioStrict &&
      (!scenarioBootstrap.has_value() || !scenarioBootstrap->Complete())) {
    const std::string detail =
        scenarioBootstrap.has_value()
            ? scenarioBootstrap->Stats().Error
            : "structural scenario bootstrap is unavailable";
    throw std::runtime_error("structural scenario did not complete capture" +
                             (detail.empty() ? std::string() : ": " + detail));
  }
}

} // namespace Oot3dA32Window

void RunOot3dNativeA32Window(const Oot3dNativeGameLaunch &launch) {
  Oot3dA32Window::NativeA32WindowSession session(launch);
  session.Run();
}
