#include "oot3d_native_block_entry_hooks.h"

#include "oot3d_damage_multiplier.h"
#include "oot3d_landing_roll.h"
#include "oot3d_master_quest_mirror.h"
#include "oot3d_n64_idle_animations.h"
#include "oot3d_quick_put_away.h"
#include "oot3d_roll_dash.h"
#include "oot3d_simple_shadow.h"
#include "oot3d_native_a32_actor_visibility.h"
#include "oot3d_native_a32_timing_probe.h"
#include "oot3d_native_a32_window_guest_pcs.h"
#include "oot3d_native_actor_profile.h"
#include "oot3d_native_frame_rate.h"
#include "oot3d_native_hd_font_runtime.h"
#include "oot3d_native_pica_composition.h"
#include "oot3d_native_player_temporal_bridge.h"
#include "oot3d_native_ui_lifecycle_bridge.h"
#include "oot3d_saria_death.h"
#include "oot3d_saria_hud.h"
#include "oot3d_saria_file_select.h"
#include "oot3d_saria_pause.h"
#include "oot3d_saria_rumble.h"
#include "oot3d_saria_shops.h"
#include "oot3d_saria_songs.h"
#include "oot3d_saria_text.h"
#include "oot3d_saria_title.h"
#include "oot3d_top_screen_input_cadence.h"
#include "oot3d_top_screen_item_dispatch.h"
#include "oot3d_top_screen_mod_profile.h"
#include "oot3d_top_screen_pause_transaction.h"
#include "oot3d_top_screen_visions_runtime.h"
#include "oot3d_top_screen_wide_items_runtime.h"
#include "oot3d_typed_gameplay_bridge.h"
#include "oot3d_native_wallet.h"
#include "oot3d_lan_puzzles.h"
#include "oot3d_lan_settled_blocks.h"
#include "oot3d_copied_enemy_hits.h"

#include <algorithm>
#include <array>

namespace Oot3dNativeGame {

std::vector<Oot3dBlockEntryHookSource> Oot3dNativeBlockEntryHookSources(
    const Oot3dBlockEntryHookOptions &options) {
#if defined(OOT3D_MM3D_BUILD)
  static_cast<void>(options);
  return {};
#else
  using namespace Oot3dA32Window;
  std::vector<Oot3dBlockEntryHookSource> hooks;
  const auto add = [&hooks](std::string_view source, auto &&pcs) {
    for (const uint32_t pc : pcs) hooks.push_back({pc, source});
  };
  add("base", std::array{
                  kMtx4x4BuildFrustum,
                  kMtx4x4BuildOrthographicProjectionRotated,
                  kGameStateUpdate,
                  kOot3dPlayerUpdateEntry,
                  kOot3dFramePacingBeginEntry,
                  kOot3dFramePacingDecisionEntry,
                  kOot3dFramePacingCommitEntry,
                  kOot3dMeshCommandPacketSubmitEntry,
                  // Landing roll (N64): the policy diverts to the game's roll setup.
                  kLandingRollHookPc,
              });
  add("shared_wallet", LanWallet::HookPcs());
  add("shared_buttons", LanPuzzles::kButtonHookPcs);
  add("shared_settled_blocks", LanSettledBlocks::HookPcs());
  add("copied_enemy_hits", CopiedEnemyHits::Runtime::HookPcs());
  // Roll dash (config/roll_dash, oot3d_roll_dash.h): always hooked, so the
  // menu turns it on at once; inert while it is off.
  add("roll_dash", kRollDashHookPcs);
  // Damage multiplier, quick put away, unmirrored Master Quest and simple
  // shadow (L3+R3 > Game > Gameplay): always hooked too; inert while off.
  add("gameplay_options", std::array{kDamageMultiplierHookPc, kQuickPutAwayHookPc,
                                     kMasterQuestMirrorApplyPc, kSimpleShadowHookPc});
  for (const auto &read : kMasterQuestMirrorReads)
    hooks.push_back({read.HookPc, "master_quest_mirror"});
  // N64 idle animations (oot3d_n64_idle_animations.h): always hooked too.
  add("gameplay_options", std::array{kN64IdleAnimationsHookPc});
  add("actor_visibility", NativeActorVisibilityHookPcs());
  add("pica_composition", Oot3dNativePicaCompositionHookPcs());
  if (options.PlayerTemporal)
    add("player_temporal", NativeA32PlayerTemporalHookPcs());
  if (options.TypedGameplayObservableExits)
    add("typed_gameplay_exits", Oot3dTypedGameplayObservableExitPoints());
  add("ui_lifecycle", Oot3dNativeUiLifecycleBridge::GuestEntryPoints());
  if (options.TopScreen) {
    // Texture payloads are patched when the native pause owner has loaded
    // them, before its update can submit HUD or pause draws.
    add("top_screen", std::array{
                          kPauseUiUpdate,
                          kTopScreenQuestMaterializedHook,
                          kTopScreenQuestSubmitModelsHook,
                          kTopScreenQuestDrawHook,
                          0x00300588U,
                          0x002FEABCU,
                          0x00311364U,
                          kPauseProjectionPrepare,
                          kPauseUiDraw,
                          kPauseUiDrawReturn,
                          kPauseRendererVisibilityNativeDraw,
                          kPauseIconBuild,
                      });
    add("top_screen_source_port", std::array{
                                      kPauseTouchButtonsDrawCall,
                                      kPauseTouchButtonsTouchBranch,
                                      kPauseLowerScreenBlock,
                                      kPauseUiNativeUpdateCall,
                                      kPauseProjectionPrepareCall,
                                      kPauseAlternateViewportDrawCall,
                                      kPauseConditionalDrawCall,
                                      kPauseRoutedCommandCallA,
                                      kPauseRoutedCommandCallB,
                                      kPauseOverlayViewportDrawCall,
                                      kPauseAlternateRendererUpdateCall,
                                      kPauseSceneSevenDrawCall,
                                      kPauseSceneViewportDrawCall,
                                      kPauseSceneFiveDrawCall,
                                      kTopScreenSystemPageBoundary,
                                      kPauseTouchButtonsHeldDownQuery,
                                      kPauseTouchCoordinateUpdateCall,
                                      kPauseRendererVisibilityCall,
                                      kPauseControllerDrawCall,
                                      kTopScreenCameraNormal1Scalar,
                                      kTopScreenCameraFovScalar,
                                      kTopScreenCameraUpdateEntry,
                                      kTopScreenCameraUpdatePatchSite,
                                      kTopScreenGameplayCompositionPrefix,
                                      kTopScreenPageProjectionUploadCall,
                                      kTopScreenItemsPageDrawCall,
                                      kTopScreenItemsCursorDrawCallA,
                                      kTopScreenItemsCursorDrawCallB,
                                      kTopScreenVisionsUpperDispatch,
                                      kTopScreenVisionsLowerDispatch,
                                  });
    for (const auto &contract : TopScreenVerifiedControlFlowContracts())
      hooks.push_back({contract.Entry, "top_screen_control_flow_contracts"});
    for (const auto &contract : TopScreenVerifiedFloatLoadContracts())
      hooks.push_back({contract.Entry, "top_screen_float_load_contracts"});
    add("top_screen_map_icons", TopScreenDungeonMapIconCoordinateSites());
    add("top_screen_item_dispatch", TopScreenItemDispatchEntries());
    hooks.push_back({kTopScreenInputUpdateBoundary, "top_screen_input_boundary"});
  }
  if (options.ExtendedDiagnostics) {
    add("extended_diagnostics", std::array{
                                    kEnMagInit,
                                    kEnMagUpdate,
                                    kEnMagDraw,
                                    kPauseUiUpdate,
                                    kPauseUiDraw,
                                    kFileSelectUpdate,
                                    kFileSelectInit,
                                    kFileChooseInit,
                                    kPlayTransitionUpdate,
                                    kFileSelectActivate,
                                    kBlockingQueuePop,
                                    kBlockingQueuePush,
                                    kRendererCommandQueueProcessPending,
                                    kBlockingQueueTryPush,
                                    kTaskQueueTakeFirstFromPriority,
                                    kTaskQueueEnqueuePriorityNode,
                                    kTaskQueueWorkerDrainPriorityNodes,
                                    kNngxP3dCallback,
                                    kNngxCommonInterruptHandler,
                                    kNngxCmdlistCompletionDispatch,
                                    kRendererGlobalCallbackAfterLookup,
                                });
  }
  // Actor cost profile (config/actor_profile; off by default): its hooks
  // exist only while it is on.
  if (options.ActorProfile) add("actor_profile", NativeActorProfile::HookPcs());
  if (options.HdFonts) hooks.push_back({kNativeQbfA4Blit, "hd_fonts"});
  // SariaUI interface (oot3d_saria_interface.h): its title prompt, HUD,
  // rumble, pause pages (whose route and lower draw are the top_screen
  // group's 0x0030055C and 0x0041EC50), maps, save menu, file select (whose
  // upper-pass call is that group's 0x00300520), song list (routed at the
  // same 0x0030055C), shop prompts, Game Over menu (whose route is that
  // group's 0x00427A3C) and dialogue (its textbox at the HUD's model view).
  if (options.SariaInterface) {
    add("saria_title", kSariaTitleHookPcs);
    add("saria_hud", kSariaHudHookPcs);
    add("saria_rumble", SariaRumble::kHookPcs);
    add("saria_pause", kSariaPauseHookPcs);
    add("saria_maps", kSariaMapsHookPcs);
    add("saria_files", kSariaFilesHookPcs);
    add("saria_save", SariaSave::kHookPcs);
    add("saria_songs", kSariaSongsHookPcs);
    add("saria_shops", kSariaShopsHookPcs);
    add("saria_death", SariaDeath::kHookPcs);
    add("saria_text", SariaText::kHookPcs);
  }
  else add("saria_rumble", SariaRumble::kHookPcs);
  return hooks;
#endif
}

std::vector<uint32_t> Oot3dNativeBlockEntryHookPcs(
    const Oot3dBlockEntryHookOptions &options) {
  std::vector<uint32_t> pcs;
  for (const auto &hook : Oot3dNativeBlockEntryHookSources(options))
    pcs.push_back(hook.Pc);
  std::sort(pcs.begin(), pcs.end());
  pcs.erase(std::unique(pcs.begin(), pcs.end()), pcs.end());
  return pcs;
}

Oot3dBlockEntryHookOptions Oot3dAllBlockEntryHookOptions() noexcept {
  return {true, true, true, true, true, true, true};
}

std::vector<uint32_t> Oot3dNativeAllBlockEntryHookPcs() {
  return Oot3dNativeBlockEntryHookPcs(Oot3dAllBlockEntryHookOptions());
}

std::vector<uint32_t> Oot3dGameplayOptionBlockPcs() {
#if defined(OOT3D_MM3D_BUILD)
  return {};
#else
  std::vector<uint32_t> pcs{kDamageMultiplierHookPc, kQuickPutAwayHookPc, kQuickPutAwayStorePc,
                            kMasterQuestMirrorApplyPc, kSimpleShadowHookPc,
                            kN64IdleAnimationsHookPc, kN64IdleAnimationsResumePc};
  for (const auto &read : kMasterQuestMirrorReads) pcs.push_back(read.HookPc);
  std::sort(pcs.begin(), pcs.end());
  return pcs;
#endif
}

} // namespace Oot3dNativeGame
