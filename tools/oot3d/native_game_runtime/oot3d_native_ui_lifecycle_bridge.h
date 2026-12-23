#pragma once

#include "oot3d_hud_entry_timing.h"
#include "oot3d_n64_integrated_ui_runtime.h"
#include "oot3d_native_a32_memory.h"
#include "oot3d_native_omote_ura_selector.h"
#include "oot3d_saria_hud.h"
#include "oot3d_saria_songs.h"
#include "oot3d_top_screen_config.h"
#include "oot3d_top_screen_items_hint.h"
#include "oot3d_top_screen_mod_profile.h"
#include "oot3d_top_screen_ocarina.h"
#include "oot3d_ui/ui_localized_menu_resources.h"
#include "oot3d_ui/ui_state_adapter.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

inline constexpr std::size_t NativeUiSeamPhaseCount = 10U;
inline constexpr std::uint32_t kTopScreenQuestMaterializedHook = 0x0042B884U;
inline constexpr std::uint32_t kTopScreenQuestSubmitModelsHook = 0x0042B86CU;
inline constexpr std::uint32_t kTopScreenQuestDrawHook = 0x0042B9F4U;

struct NativeUiLifecycleBridgeStats {
  uint64_t topscreen_ocarina_frames = 0;
  uint64_t topscreen_ocarina_primitives = 0;
  uint64_t topscreen_ocarina_failures = 0;
  std::string topscreen_ocarina_error;
  uint64_t matched_entries = 0;
  uint64_t guest_routed_entries = 0;
  uint64_t host_routed_entries = 0;
  uint64_t state_captures = 0;
  uint64_t fields_read = 0;
  uint64_t fields_missing = 0;
  uint32_t current_host_frame = 0;
  uint32_t last_guest_entry = 0;
  uint64_t shadow_presentation_frames = 0;
  uint64_t shadow_presentation_primitives = 0;
  uint64_t topscreen_quest_hook_calls = 0;
  uint64_t topscreen_quest_transforms = 0;
  uint64_t topscreen_quest_hook_failures = 0;
  uint64_t topscreen_native_touch_copy_frames = 0;
  uint64_t topscreen_native_touch_copy_primitives = 0;
  uint64_t topscreen_native_touch_visible_primitives = 0;
  uint64_t topscreen_horse_stamina_visible_frames = 0;
  uint64_t topscreen_horse_stamina_visible_primitives = 0;
  // State captures that found the title's normal / Master Quest choice on
  // the lower screen, and its last highlighted panel (-1 before any).
  uint64_t version_choice_captures = 0;
  int32_t version_choice_last_selection = -1;
  // Reveals of the choice on one screen (START, A or touch on the title).
  uint64_t version_choice_reveals = 0;
  std::array<uint64_t, oot3d::ui::kUiSubsystemCount> calls_by_subsystem{};
  std::array<uint64_t, NativeUiSeamPhaseCount> calls_by_phase{};
};

struct NativeUiLifecycleObservation {
  bool matched = false;
  bool route_to_guest = true;
  const oot3d::ui::UiNativeFunctionContract *contract = nullptr;
  oot3d::ui::UiFramePlan frame_plan;
};

[[nodiscard]] bool BeginsNativeGameplayUiPresentation(
    const NativeUiLifecycleObservation &observation) noexcept;

// Adapter boundary between the A32 process and the integrated N64 UI. This is
// the only layer allowed to decode guest addresses; the UI runtime receives
// only UiBackendStateView through UiRuntimeRouter.
class Oot3dNativeUiLifecycleBridge {
public:
  explicit Oot3dNativeUiLifecycleBridge(NativeA32Memory &memory);

  void BeginHostFrame(uint32_t hostFrame) noexcept;
  void ResetAfterStateLoad(uint32_t hostFrame) noexcept;
  NativeUiLifecycleObservation ObserveGuestEntry(uint32_t guestEntry);
  void ObserveGameplayComposition() noexcept;
  bool ApplyTopScreenGuestHook(uint32_t guestPc, uint32_t guestR0 = 0U);
  bool AdvanceTopScreenViewIcon() {
    return AdvanceTopScreenViewAlpha(mMemory, &mTopScreenViewAlpha);
  }
  bool BeginTopScreenTouchCopies() {
    return BeginTopScreenTouchCopyUpdate(mMemory, &mTopScreenTouchCopies);
  }
  bool FinishTopScreenTouchCopies(bool retainPrevious) {
    return FinishTopScreenTouchCopyUpdate(mMemory, retainPrevious,
                                         &mTopScreenTouchCopies);
  }
  std::vector<oot3d::ui::UiPrimitive>
  BuildShadowPresentation(oot3d::ui::UiSubsystem subsystem);
  std::vector<oot3d::ui::UiPrimitive>
  BuildTopScreenPresentation(oot3d::ui::UiSubsystem subsystem);
  void SetTopScreenPauseEdgePresentation(
      std::optional<TopScreenPauseEdgeGeometry> geometry) noexcept;
  void SetTopScreenPausePageRedrawEdgePresentation(
      std::optional<TopScreenPauseEdgeGeometry> geometry) noexcept;
  // SingleScreen 3.1 0x005D52E8 before the upper transfer of the Visions menu.
  void SetTopScreenVisionsEdgePresentation(
      std::optional<TopScreenPauseEdgeGeometry> geometry) noexcept {
    mTopScreenVisionsEdgeGeometry = std::move(geometry);
  }
  // Retained across host refreshes, including the native tail's temporary
  // System suppression. Updated before the first render-target bind.
  void SetTopScreenSystemPagePresentation(bool active) noexcept {
    mTopScreenSystemPagePresentation = active;
  }
  // SariaUI's pause pages (oot3d_saria_pause.h) are drawn this frame: the
  // Single Screen page edges, tab hints and Items hint are not.
  void SetSariaPausePresentation(bool active) noexcept { mSariaPausePresentation = active; }
  void
  SetTopScreenInputFrame(const TopScreenExtendedInputFrame &input) noexcept;
  void SetTopScreenConfig(const TopScreenUiConfig &config) noexcept;
  // Item I/II on ZR/ZL after Controls > "Swap shoulders / triggers": their
  // touch labels read ZR/ZL instead of R/L.
  void SetTopScreenSwappedItemLabels(bool itemIZr, bool itemIIZl) noexcept {
    mTopScreenSwappedItemLabels = {itemIZr, itemIIZl};
  }
  // Whether the TopScreen pack has custom_ui01 (kTopScreen30UiAtlasSemantic):
  // the button circles, D-pad cross, touch labels and tab hints draw from it
  // and are left out without it.
  void SetTopScreenUiAtlasAvailable(bool available) noexcept {
    mTopScreenUiAtlasAvailable = available;
  }
  // A sideways Joy-Con's shift layer (L3 held, NativeA32InputFrame::
  // ShiftHeld): the HUD's face buttons turn to its actions
  // (TopScreenShiftFlip). ShiftFacesShown: the TopScreenShiftFace bits the
  // last HUD frame could turn (any thread); the shift hint shows the others.
  void SetShiftLayerHeld(bool held) noexcept { mShiftHeld = held; }
  std::uint8_t ShiftFacesShown() const noexcept { return mShiftFaces.load(std::memory_order_relaxed); }
  // The player's controller has a D-pad (NativeA32InputFrame::NoDpad: not a
  // sideways Joy-Con): the HUD's D-pad cross, icons and their ammo are left
  // out without one (the shift layer's SL/SR show its left and right).
  void SetDpadShown(bool shown) noexcept { mDpadShown = shown; }
  // SariaUI interface (oot3d_saria_hud.h): its HUD placement over the Single
  // Screen compositor and the A atlas hook; null while the interface is off.
  void SetSariaHud(SariaHudRuntime *hud) noexcept { mSariaHud = hud; }
  // Set, and its EUR code words match.
  bool SariaHudActive() { return mSariaHud != nullptr && mSariaHud->CodeMatches(mMemory); }
  // SariaUI's HUD not fully faded in at its last presentation (hidden, or
  // its first frames after a load): its styled textures are made on workers
  // then (SariaHudTextureProvider::SetBuildStyledOnWorkers).
  bool SariaHudFadingIn() const noexcept { return mSariaHud != nullptr && mSariaHud->FadeProgress() < 0.99F; }
  // Once per frame, from the title screen on: SariaUI's HD numbers for the
  // game's own number draws, made on a worker as soon as num_all00 is
  // resident and published when made (SariaHudRuntime::PublishHdNumbers).
  void PrepareSariaHudAhead();
  // Its song list (oot3d_saria_songs.h): set, and its code words match, the
  // Single Screen song lane, browser and guide stand down.
  void SetSariaSongs(SariaSongsRuntime *songs) noexcept { mSariaSongs = songs; }
  bool SariaSongsActive() { return mSariaSongs != nullptr && mSariaSongs->CodeMatches(mMemory); }
  bool ReadOcarinaGeometry(TopScreenOcarinaGeometry &geometry, std::string *error) {
    return ReadTopScreenOcarinaGeometry(mMemory, mTopScreenOcarina, &geometry, error);
  }
  std::uint32_t TakeOcarinaGuideSound() noexcept {
    return mTopScreenOcarina.TakeGuideSound();
  }
  bool
  NativePresentationActive(oot3d::ui::UiSubsystem subsystem) const noexcept;
  bool NativeGameplayPresentationActive() const noexcept;
  bool NativeFrontendPresentationActive() const noexcept;
  bool NativeTouchPresentationActive() const noexcept;
  // The guest address of the version choice's own menu background
  // (common_bg01) while the choice is presented.
  std::optional<uint32_t> NativeVersionChoiceBackdropGuestAddress() const noexcept;
  // One-screen profiles show the version choice only once the player reveals
  // it (see ApplyTopScreenVersionChoiceReveal); the two-screen profile shows
  // it as the game does. The reveal ends with the choice.
  void SetVersionChoiceRevealRequired(bool required) noexcept {
    mVersionChoiceRevealRequired = required;
  }
  bool NativeVersionChoiceAwaitingReveal() const noexcept;
  // The title prompt before the panels enter: a press there reaches the game
  // (which starts the panels) and also counts as the reveal.
  bool NativeVersionChoicePrompting() const noexcept;
  void RevealNativeVersionChoice() noexcept;
  std::optional<oot3d::ui::UiTextureIdentity> NativePauseSharedTextureIdentity(
      oot3d::ui::UiPauseSharedTextureSlot slot) const;
  std::optional<oot3d::ui::UiTextureIdentity>
  NativeActiveFileSelectTextureIdentity() const;
  std::optional<uint32_t> NativePauseSharedTextureGuestAddress(
      oot3d::ui::UiPauseSharedTextureSlot slot) const;
  // The textures the HUD presentation (BuildTopScreenPresentation with
  // `topScreen`, else BuildShadowPresentation) draws through the UI
  // renderer, in the order the player first sees them: the HUD's own
  // (pause_top_page, item_icons, number_glyphs; then custom_ui01 when the
  // TopScreen pack has it), then the pause edge's item_page and the ocarina
  // lane's ocarina_page. Only those the game has loaded (the pause-shared
  // CTXBs, from the title screen on); `complete` tells whether that is all.
  // For N64UiFast3dRenderer::RequestAhead: their texture pack images decode
  // before the HUD's first frame.
  std::vector<oot3d::ui::UiTextureIdentity> HudTexturesAhead(bool topScreen,
                                                             bool *complete) const;

  const NativeUiLifecycleBridgeStats &Stats() const noexcept;
  const oot3d::ui::N64IntegratedUiRuntime &Runtime() const noexcept;
  TopScreenPauseProjectionState &TopScreenPauseProjection() noexcept;

  static const std::vector<uint32_t> &GuestEntryPoints();

private:
  // The Single Screen HUD primitives in `output`, moved and faded as
  // SariaUI places them, and its copies of the native HUD quads appended;
  // returns the HUD's opacity.
  float ComposeSariaHud(std::vector<oot3d::ui::UiPrimitive> &output,
                        const oot3d::ui::UiTextureIdentity &hudAtlas, bool naviCalling);
  // The game log's "hud entry" line (oot3d_hud_entry_timing.h); `drawn`:
  // the HUD compositor drew this frame.
  void ObserveHudEntry(bool drawn, bool saria);
  void BeginObservationFrameIfNeeded() noexcept;
  void CaptureState();

  NativeA32Memory &mMemory;
  oot3d::ui::Oot3dUiGuestRoots mRoots;
  oot3d::ui::N64IntegratedUiRuntime mRuntime;
  oot3d::ui::UiRuntimeRouter mRouter;
  NativeUiLifecycleBridgeStats mStats;
  uint64_t mHostFrameGeneration = 0;
  uint64_t mObservationFrameGeneration = UINT64_MAX;
  uint64_t mCapturedGeneration = UINT64_MAX;
  oot3d::ui::Oot3dUiSemanticState mLatestState;
  bool mHasLatestState = false;
  NativeOmoteUraSelectorState mOmoteUraSelector;
  std::array<bool, oot3d::ui::kUiSubsystemCount> mObservedSubsystems{};
  std::optional<oot3d::ui::UiSubsystem> mLastObservedSubsystem;
  TopScreenPauseProjectionState mTopScreenPauseProjection;
  // Captured at the Quest draw, cleared at the next submit.
  std::vector<TopScreenQuestCopiedQuad> mTopScreenQuestBCopies;
  std::optional<TopScreenPauseEdgeGeometry> mTopScreenPauseEdgeGeometry;
  std::optional<TopScreenPauseEdgeGeometry>
      mTopScreenPausePageRedrawEdgeGeometry;
  std::optional<TopScreenPauseEdgeGeometry> mTopScreenVisionsEdgeGeometry;
  bool mTopScreenSystemPagePresentation = false;
  bool mSariaPausePresentation = false;
  TopScreenExtendedInputFrame mTopScreenInput;
  TopScreenOcarinaBrowser mTopScreenOcarina;
  TopScreenItemsHintRuntimeState mTopScreenItemsHint;
  TopScreenTouchCopyState mTopScreenTouchCopies;
  float mTopScreenViewAlpha = 1.0F;
  bool mVersionChoiceRevealRequired = false;
  bool mVersionChoiceRevealed = false;
  bool mTopScreenUiAtlasAvailable = false;
  std::array<bool, 2> mTopScreenSwappedItemLabels{};
  TopScreenUiConfig mTopScreenConfig;
  SariaHudRuntime *mSariaHud = nullptr;
  TopScreenShiftFlip mShiftFlip;
  bool mShiftHeld = false;
  bool mDpadShown = true;
  std::optional<std::chrono::steady_clock::time_point> mShiftLast;
  // A's action word's width at the A atlas hook (1: untouched).
  float mShiftActionLabelWidth = 1.0F;
  std::atomic<std::uint8_t> mShiftFaces{0U};
  SariaSongsRuntime *mSariaSongs = nullptr;
  HudEntryTiming mHudEntry;
};

} // namespace Oot3dNativeGame
