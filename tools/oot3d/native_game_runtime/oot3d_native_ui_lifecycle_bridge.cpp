#include "oot3d_native_ui_lifecycle_bridge.h"
#include "oot3d_top_screen_controls.h"
#include "oot3d_top_screen_dpad_items.h"
#include "oot3d_top_screen_dpad_presentation.h"

#include "oot3d_native_a32_input.h"
#include "oot3d_top_screen_items_hint_consumer.h"
#include "oot3d_top_screen_mod_profile.h"
#include "oot3d_game_log.h"
#include "oot3d_ui/ui_gameplay_hud_inline_semantics.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Oot3dNativeGame {
namespace {

constexpr uint32_t kRendererBuiltinCtxbSources = 0x0055B490U;
constexpr uint32_t kCtxbRuntimeTextureGuestAddressOffset = 0x4CU;
constexpr std::string_view kPauseSharedSemanticPrefix =
    "oot3d/native/pause_shared/";

class NativeA32UiMemoryReader final : public oot3d::ui::GuestMemoryReader {
public:
  explicit NativeA32UiMemoryReader(const NativeA32Memory &memory) noexcept
      : mMemory(memory) {}

  bool Read(uint32_t address, void *destination,
            std::size_t size) const noexcept override {
    if (destination == nullptr && size != 0U) {
      return false;
    }
    return mMemory.ReadBytes(
        address, std::span<uint8_t>(static_cast<uint8_t *>(destination), size));
  }

private:
  const NativeA32Memory &mMemory;
};

std::size_t SeamPhaseIndex(oot3d::ui::UiSeamPhase phase) noexcept {
  return static_cast<std::size_t>(phase);
}

bool RouteGuestForPhase(oot3d::ui::UiSeamPhase phase,
                        const oot3d::ui::UiFramePlan &plan,
                        oot3d::ui::UiNativeDisposition disposition) noexcept {
  if (disposition != oot3d::ui::UiNativeDisposition::Replaceable) {
    return true;
  }
  switch (phase) {
  case oot3d::ui::UiSeamPhase::Update:
  case oot3d::ui::UiSeamPhase::Initialize:
  case oot3d::ui::UiSeamPhase::Reset:
  case oot3d::ui::UiSeamPhase::Helper:
    return plan.run_guest_mechanics;
  case oot3d::ui::UiSeamPhase::Draw:
  case oot3d::ui::UiSeamPhase::Submit:
  case oot3d::ui::UiSeamPhase::Composite:
    return plan.run_guest_presentation;
  case oot3d::ui::UiSeamPhase::Input:
    return plan.forward_input_to_guest;
  case oot3d::ui::UiSeamPhase::Action:
  case oot3d::ui::UiSeamPhase::Query:
    return true;
  }
  return true;
}

std::int64_t SariaHudNowUs() noexcept {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

} // namespace

bool BeginsNativeGameplayUiPresentation(
    const NativeUiLifecycleObservation &observation) noexcept {
  if (!observation.matched || observation.contract == nullptr ||
      observation.contract->subsystem != oot3d::ui::UiSubsystem::GameplayHud) {
    return false;
  }
  const auto phase = observation.contract->phase;
  const bool presentationPhase = phase == oot3d::ui::UiSeamPhase::Draw ||
                                 phase == oot3d::ui::UiSeamPhase::Submit ||
                                 phase == oot3d::ui::UiSeamPhase::Composite;
  const bool ownsPresentation =
      (observation.contract->responsibilities &
       oot3d::ui::UiResponsibilityBit(
           oot3d::ui::UiResponsibility::Presentation)) != 0U;
  return presentationPhase && ownsPresentation;
}

Oot3dNativeUiLifecycleBridge::Oot3dNativeUiLifecycleBridge(
    NativeA32Memory &memory)
    : mMemory(memory), mRoots(oot3d::ui::BuildVerifiedOot3dUiGuestRoots(
                           oot3d::ui::kOot3dSaveContextAddress)),
      mRouter(mRuntime) {}

void Oot3dNativeUiLifecycleBridge::BeginHostFrame(uint32_t hostFrame) noexcept {
  ++mHostFrameGeneration;
  mStats.current_host_frame = hostFrame;
}

void Oot3dNativeUiLifecycleBridge::BeginObservationFrameIfNeeded() noexcept {
  if (mObservationFrameGeneration == mHostFrameGeneration) {
    return;
  }
  mObservedSubsystems.fill(false);
  mLastObservedSubsystem.reset();
  mObservationFrameGeneration = mHostFrameGeneration;
}

void Oot3dNativeUiLifecycleBridge::ResetAfterStateLoad(
    uint32_t hostFrame) noexcept {
  mRuntime = oot3d::ui::N64IntegratedUiRuntime{};
  mStats = {};
  mStats.current_host_frame = hostFrame;
  mHostFrameGeneration = 0;
  mObservationFrameGeneration = UINT64_MAX;
  mCapturedGeneration = UINT64_MAX;
  mLatestState = {};
  mHasLatestState = false;
  mOmoteUraSelector = {};
  mVersionChoiceRevealed = false;
  mObservedSubsystems.fill(false);
  mLastObservedSubsystem.reset();
  mTopScreenPauseProjection = {};
  mTopScreenPauseProjection.AlternatePage = mTopScreenConfig.MinimapVisible;
  mTopScreenPauseEdgeGeometry.reset();
  mTopScreenPausePageRedrawEdgeGeometry.reset();
  mTopScreenSystemPagePresentation = false;
  mTopScreenItemsHint = {};
  mTopScreenTouchCopies = {};
  mTopScreenViewAlpha = 1.0F;
  mTopScreenOcarina.Reset();
}

NativeUiLifecycleObservation
Oot3dNativeUiLifecycleBridge::ObserveGuestEntry(uint32_t guestEntry) {
  NativeUiLifecycleObservation result;
  const auto &entries = GuestEntryPoints();
  if (!std::binary_search(entries.begin(), entries.end(), guestEntry)) {
    return result;
  }
  const auto &contracts = oot3d::ui::Oot3dNativeUiFunctionContracts();
  const auto found = std::find_if(
      contracts.begin(), contracts.end(),
      [guestEntry](const oot3d::ui::UiNativeFunctionContract &contract) {
        return contract.guest_entry == guestEntry;
      });
  if (found == contracts.end()) {
    return result;
  }

  BeginObservationFrameIfNeeded();

  result.matched = true;
  result.contract = &*found;
  result.frame_plan = mRouter.PlanFrame(found->subsystem);
  mObservedSubsystems[static_cast<std::size_t>(found->subsystem)] = true;
  mLastObservedSubsystem = found->subsystem;
  result.route_to_guest =
      RouteGuestForPhase(found->phase, result.frame_plan, found->disposition);
  ++mStats.matched_entries;
  mStats.last_guest_entry = guestEntry;
  ++mStats.calls_by_subsystem[static_cast<std::size_t>(found->subsystem)];
  const std::size_t phaseIndex = SeamPhaseIndex(found->phase);
  if (phaseIndex < mStats.calls_by_phase.size()) {
    ++mStats.calls_by_phase[phaseIndex];
  }
  if (result.route_to_guest) {
    ++mStats.guest_routed_entries;
  } else {
    ++mStats.host_routed_entries;
  }

  if (mCapturedGeneration != mHostFrameGeneration) {
    CaptureState();
    mCapturedGeneration = mHostFrameGeneration;
  }
  return result;
}

void Oot3dNativeUiLifecycleBridge::ObserveGameplayComposition() noexcept {
  BeginObservationFrameIfNeeded();
  mObservedSubsystems[static_cast<std::size_t>(
      oot3d::ui::UiSubsystem::GameplayHud)] = true;
  mLastObservedSubsystem = oot3d::ui::UiSubsystem::GameplayHud;
}

static_assert(kSariaHudActionPc == kTopScreenQuestMaterializedHook,
              "SariaUI's HUD site 1 is the Single Screen A atlas hook");

bool Oot3dNativeUiLifecycleBridge::ApplyTopScreenGuestHook(uint32_t guestPc,
                                                           uint32_t guestR0) {
  // SariaUI moves the special-B models through their view instead
  // (oot3d_saria_hud.h), and draws no host copies of them.
  const bool saria = SariaHudActive();
  if (guestPc == kTopScreenQuestSubmitModelsHook) {
    // Native submit refreshes counter geometry before the next draw.
    // TopScreen 2.1.1 resets its guard (005E3D1C) in update 005D4A8C.
    mTopScreenPauseProjection.QuestDrawModelAdjusted = false;
    mTopScreenQuestBCopies.clear();
    ++mStats.topscreen_quest_hook_calls;
    if (saria) return true;
    TopScreenQuestModelTransformStats stats;
    std::string error;
    if (!ApplyTopScreenQuestSubmitModelTransforms(mMemory, mTopScreenConfig,
                                                  &stats, &error)) {
      ++mStats.topscreen_quest_hook_failures;
      return true;
    }
    mStats.topscreen_quest_transforms +=
        stats.MainModelsTransformed + stats.ChildModelsTransformed;
    return true;
  }
  if (guestPc == kTopScreenQuestDrawHook) {
    ++mStats.topscreen_quest_hook_calls;
    if (saria) return true;
    TopScreenQuestModelTransformStats stats;
    std::string error;
    if (!ApplyTopScreenQuestDrawModelTransform(
            mMemory, guestR0, mTopScreenConfig, mTopScreenPauseProjection,
            &stats, &error)) {
      ++mStats.topscreen_quest_hook_failures;
      return true;
    }
    mStats.topscreen_quest_transforms += stats.DrawModelsTransformed;
    // The host HUD draws the B icon and digits above its B circle, as 3.0's
    // native order does; only while that HUD is composed.
    TopScreenHudCompositorGate gate;
    if (mTopScreenConfig.RenderHud && ReadTopScreenHudCompositorGate(mMemory, &gate, &error) &&
        gate.Draw && !CaptureTopScreenQuestBButtonCopies(mMemory, mTopScreenConfig,
                                                         &mTopScreenQuestBCopies, &error))
      ++mStats.topscreen_quest_hook_failures;
    return true;
  }
  if (guestPc != kTopScreenQuestMaterializedHook)
    return false;

  ++mStats.topscreen_quest_hook_calls;
  constexpr uint32_t kQuestRenderBufferBinding = 0x004FC660U;
  uint32_t renderBuffer = 0U;
  TopScreenQuestGeometryContext context;
  std::string error;
  if (!mMemory.Read32(kQuestRenderBufferBinding, &renderBuffer) ||
      renderBuffer == 0U ||
      !ReadTopScreenQuestGeometryContext(mMemory, &context,
                                         &mTopScreenPauseProjection, &error)) {
    ++mStats.topscreen_quest_hook_failures;
    return true;
  }
  if (context.NativePageGateActive) {
    return true;
  }
  // SariaUI's HUD site 1: its placement replaces the Single Screen one and
  // the timer digits move with their model's view.
  // A sideways Joy-Con's shift layer turns A's action word out for the
  // Ocarina (BuildTopScreenPresentation), after either placement.
  if (saria) {
    if (mSariaHud->TransformActionGroup(mMemory, mTopScreenPauseProjection.AlternatePage,
                                        context.PauseState >= 12U))
      ++mStats.topscreen_quest_transforms;
    if (mShiftActionLabelWidth < 1.0F) (void)SqueezeTopScreenActionLabel(mMemory, mShiftActionLabelWidth);
    return true;
  }
  context.HudScale = mTopScreenConfig.HudScale;
  context.HudMarginX = static_cast<float>(mTopScreenConfig.HudMarginX);
  context.HudMarginY = static_cast<float>(mTopScreenConfig.HudMarginY);
  TopScreenQuestRenderBufferStats stats;
  if (!TransformTopScreenQuestRenderBuffer(mMemory, renderBuffer, context,
                                           &stats, &error)) {
    ++mStats.topscreen_quest_hook_failures;
    return true;
  }
  if (!ApplyTopScreenTimerCounterLayout(mMemory, context.HudScale, &error)) {
    ++mStats.topscreen_quest_hook_failures;
    return true;
  }
  ++mStats.topscreen_quest_transforms;
  if (mShiftActionLabelWidth < 1.0F) (void)SqueezeTopScreenActionLabel(mMemory, mShiftActionLabelWidth);
  return true;
}

std::vector<oot3d::ui::UiPrimitive>
Oot3dNativeUiLifecycleBridge::BuildShadowPresentation(
    oot3d::ui::UiSubsystem subsystem) {
  std::vector<oot3d::ui::UiPrimitive> output;
  const std::size_t index = static_cast<std::size_t>(subsystem);
  if (!mHasLatestState || index >= mObservedSubsystems.size() ||
      !mObservedSubsystems[index]) {
    return output;
  }
  if (subsystem == oot3d::ui::UiSubsystem::GameplayHud) {
    oot3d::ui::Oot3dHudTextureSources sources;
    if (auto identity = NativePauseSharedTextureIdentity(
            oot3d::ui::UiPauseSharedTextureSlot::PauseTopPage)) {
      sources.pause_top_page = std::move(*identity);
    }
    if (auto identity = NativePauseSharedTextureIdentity(
            oot3d::ui::UiPauseSharedTextureSlot::ItemIcons)) {
      sources.item_icons = std::move(*identity);
    }
    if (auto identity = NativePauseSharedTextureIdentity(
            oot3d::ui::UiPauseSharedTextureSlot::NumberGlyphs)) {
      sources.number_glyphs = std::move(*identity);
    }
    mRuntime.SetHudTextureSources(std::move(sources));
  }
  mRuntime.AppendPresentation(
      subsystem, oot3d::ui::UiBackendStateView(mLatestState), output);
  if (!output.empty()) {
    ++mStats.shadow_presentation_frames;
    mStats.shadow_presentation_primitives += output.size();
  }
  return output;
}

std::vector<oot3d::ui::UiPrimitive>
Oot3dNativeUiLifecycleBridge::BuildTopScreenPresentation(
    oot3d::ui::UiSubsystem subsystem) {
  std::vector<oot3d::ui::UiPrimitive> output;
  const std::size_t index = static_cast<std::size_t>(subsystem);
  const bool ocarinaLane = subsystem == oot3d::ui::UiSubsystem::TouchControls;
  if (index >= mObservedSubsystems.size()) {
    return output;
  }
  // SariaUI's song list (oot3d_saria_songs.h) replaces the lane.
  if (ocarinaLane && SariaSongsActive()) {
    return output;
  }
  if (ocarinaLane) {
    const auto ocarinaTexture = NativePauseSharedTextureIdentity(
        oot3d::ui::UiPauseSharedTextureSlot::OcarinaPage);
    if (!ocarinaTexture.has_value()) {
      return output;
    }
    TopScreenOcarinaGeometry geometry;
    std::string ocarinaError;
    if (ReadTopScreenOcarinaGeometry(mMemory, mTopScreenOcarina, &geometry, &ocarinaError)) {
      const auto itemIcons = NativePauseSharedTextureIdentity(
          oot3d::ui::UiPauseSharedTextureSlot::ItemIcons);
      (void)AppendTopScreenOcarinaPresentation(
          geometry, *ocarinaTexture, output,
          itemIcons.value_or(oot3d::ui::UiTextureIdentity{}));
      // The arrows: custom_ui01 (replaced by TopScreen's HD UI atlas).
      if (geometry.Active && mTopScreenUiAtlasAvailable) {
        oot3d::ui::UiTextureIdentity uiAtlas;
        uiAtlas.semantic_name = kTopScreen30UiAtlasSemantic;
        (void)AppendTopScreenOcarinaNavigationPresentation(
            BuildTopScreenOcarinaNavigationGeometry(mTopScreenOcarina.Direction()), uiAtlas,
            output);
      }
    } else {
      ++mStats.topscreen_ocarina_failures;
      mStats.topscreen_ocarina_error = ocarinaError;
    }
    if (!output.empty()) {
      ++mStats.topscreen_ocarina_frames;
      mStats.topscreen_ocarina_primitives += output.size();
      ++mStats.shadow_presentation_frames;
      mStats.shadow_presentation_primitives += output.size();
    }
    return output;
  }
  if (subsystem != oot3d::ui::UiSubsystem::GameplayHud) {
    return output;
  }
  TopScreenHudCompositorGate compositorGate;
  std::string compositorGateError;
  const bool compositorGateKnown = ReadTopScreenHudCompositorGate(
      mMemory, &compositorGate, &compositorGateError);
  const auto texture = NativePauseSharedTextureIdentity(
      oot3d::ui::UiPauseSharedTextureSlot::PauseTopPage);
  if (!texture.has_value()) {
    return output;
  }
  // SariaUI interface (oot3d_saria_hud.h): the same compositor, then its
  // placement; the hearts, magic, rupee and key rows and carrots are its
  // copies of the native quads.
  const bool saria = SariaHudActive();
  bool naviCalling = false;
  // A sideways Joy-Con's shift layer (L3 held): the face buttons' contents
  // turn, one step per HUD frame; the faces turned are published for the
  // shift hint (the others).
  const auto shiftNow = std::chrono::steady_clock::now();
  const float shiftSeconds =
      mShiftLast.has_value()
          ? std::clamp(std::chrono::duration<float>(shiftNow - *mShiftLast).count(), 0.0F, 0.1F)
          : 0.0F;
  mShiftLast = shiftNow;
  mShiftFlip.Advance(mShiftHeld, shiftSeconds);
  std::uint8_t shiftFaces = 0U;
  TopScreenShiftFaceInputs shiftFaceInputs;
  // The shift layer's SL and SR (the D-pad's left and right), in the
  // 400-unit canvas; placed with the face buttons below.
  std::vector<oot3d::ui::UiPrimitive> shiftSides;
  oot3d::ui::UiTextureIdentity shiftUiAtlas;
  if (mTopScreenUiAtlasAvailable) shiftUiAtlas.semantic_name = kTopScreen30UiAtlasSemantic;
  if (compositorGateKnown && compositorGate.Draw &&
      mTopScreenConfig.RenderHud) {
    oot3d::ui::UiHudContentSnapshot content{};
    if (!saria) {
      std::uint32_t pulsePhase = 0U;
      (void)mMemory.Read32(0x0050AF8CU, &pulsePhase);
      // Only the Single Screen health/magic consumers use this projection.
      // SariaUI reads their live native quad streams in AppendNativeHud.
      const NativeA32UiMemoryReader reader(mMemory);
      const auto capture = oot3d::ui::CaptureOot3dUiState(reader, mRoots);
      content = oot3d::ui::BuildOot3dUiHudContent(capture.state);
      (void)AppendTopScreenHealthPresentation(
          content, *texture, static_cast<std::uint8_t>(pulsePhase), output);
    }
    TopScreenTouchDynamicState touchState;
    std::string touchStateError;
    if (ReadTopScreenTouchDynamicState(mMemory, &touchState,
                                       &touchStateError)) {
      // Item icons first (appended below, after the labels); their opacity
      // feeds the D-pad presentation.
      TopScreenNativeItemOpacity itemOpacity;
      std::vector<oot3d::ui::UiPrimitive> itemIconCopies;
      const auto itemIcons = NativePauseSharedTextureIdentity(
          oot3d::ui::UiPauseSharedTextureSlot::ItemIcons);
      if (itemIcons.has_value()) {
        std::string itemCopyError;
        if (AppendTopScreenNativeItemIconCopies(
                mMemory, touchState.Alpha, *itemIcons, itemIconCopies,
                &itemCopyError, false, &itemOpacity, &mShiftFlip))
          shiftFaces |= kTopScreenShiftFaceY | kTopScreenShiftFaceX;
      }
      shiftFaceInputs.Alpha = touchState.Alpha;
      auto touchGeometry = BuildTopScreenTouchClusterGeometry(touchState.Alpha);
      // No D-pad on the player's controller (a sideways Joy-Con): no cross,
      // icons or ammo; Navi's call still shows (TopScreenDpadDraw::NaviOnly).
      const auto dpadDraw = mDpadShown ? TopScreenDpadDraw::Whole : TopScreenDpadDraw::NaviOnly;
      if (!mTopScreenConfig.RenderDpadIcons || dpadDraw == TopScreenDpadDraw::NaviOnly) {
        touchGeometry.Alpha[5] = 0.0F;
      }
      // Button circles, D-pad cross and touch labels: custom_ui01, which
      // TopScreen's HD UI atlas replaces (left out without it).
      oot3d::ui::UiTextureIdentity uiAtlas;
      if (mTopScreenUiAtlasAvailable)
        uiAtlas.semantic_name = kTopScreen30UiAtlasSemantic;
      const std::size_t clusterStart = output.size();
      (void)AppendTopScreenTouchClusterPresentation(touchGeometry, uiAtlas,
                                                    output);
      const std::size_t clusterEnd = output.size();
      TopScreenAuxiliaryTouchInputs auxiliaryInputs;
      std::string auxiliaryInputError;
      if (ReadTopScreenAuxiliaryTouchInputs(mMemory, &auxiliaryInputs,
                                            &auxiliaryInputError)) {
        auxiliaryInputs.SuppressBCopies = mTopScreenTouchCopies.SuppressBCopies;
        naviCalling = auxiliaryInputs.HasPlayState && auxiliaryInputs.StateType == 3U &&
                      auxiliaryInputs.StateSubtype == 2U && auxiliaryInputs.PlayerHudMode != 0;
        auto auxiliaryGeometry = BuildTopScreenAuxiliaryTouchGeometry(
            auxiliaryInputs, touchState.Alpha);
        if (auxiliaryGeometry.Quads[4].Visible) shiftFaceInputs.View = auxiliaryGeometry.Quads[4];
        auxiliaryGeometry.Quads[4].Visible = false;
        (void)AppendTopScreenAuxiliaryTouchPresentation(
            auxiliaryGeometry, uiAtlas, output);
      }
      (void)AppendTopScreenTouchLabelsPresentation(
          BuildTopScreenTouchLabelsGeometry(touchState.Alpha,
                                            mTopScreenSwappedItemLabels[0],
                                            mTopScreenSwappedItemLabels[1]),
          uiAtlas, output);
      output.insert(output.end(),
                    std::make_move_iterator(itemIconCopies.begin()),
                    std::make_move_iterator(itemIconCopies.end()));
      // 3.0 0x005DCC90: the cross takes 0x005CCF6C on top of the HUD alpha.
      bool nestedOwner = false;
      float dpadAlpha = 1.0F;
      if (ReadTopScreenPlayerNestedOwner(mMemory, &nestedOwner)) {
        dpadAlpha = ResolveTopScreenDpadGroupAlpha(itemOpacity, nestedOwner);
        for (std::size_t index = clusterStart; index < clusterEnd; ++index)
          if (output[index].source_quad == 5U) output[index].color.alpha *= dpadAlpha;
      }
      TopScreenDpadPresentationState dpadState;
      if (ReadTopScreenDpadPresentationState(mMemory, &dpadState)) {
        dpadState.ItemOpacity = itemOpacity;
        dpadState.GroupAlpha = dpadAlpha;
        shiftFaceInputs.Ocarina = dpadState.Ocarina;
        (void)ReadTopScreenDpadItemUsability(
            mMemory, TopScreenDpadItemSlots(mTopScreenConfig, true),
            TopScreenDpadItemSlots(mTopScreenConfig, false), &dpadState.ItemUsable);
        const auto items = itemIcons.value_or(oot3d::ui::UiTextureIdentity{});
        const auto numberGlyphs =
            NativePauseSharedTextureIdentity(oot3d::ui::UiPauseSharedTextureSlot::NumberGlyphs);
        (void)AppendTopScreenDpadPresentation(
            mTopScreenConfig, dpadState, auxiliaryInputs, mTopScreenViewAlpha,
            items, uiAtlas, output, dpadDraw);
        if (numberGlyphs.has_value())
          (void)AppendTopScreenDpadItemAmmo(mTopScreenConfig, dpadState,
                                            auxiliaryInputs, mTopScreenViewAlpha,
                                            *numberGlyphs, output, dpadDraw);
        if (itemIcons.has_value() && mTopScreenConfig.RenderDpadIcons) {
          // Lit and (SariaUI) sized as the face buttons' items.
          shiftFaces |= kTopScreenShiftFaceSl | kTopScreenShiftFaceSr;
          (void)AppendTopScreenShiftDpadSides(mShiftFlip, mTopScreenConfig, dpadState, auxiliaryInputs,
                                              touchState.Alpha, items, uiAtlas,
                                              numberGlyphs.value_or(oot3d::ui::UiTextureIdentity{}),
                                              shiftSides,
                                              saria ? TopScreenShiftSideSize::FaceItem
                                                    : TopScreenShiftSideSize::DpadIcon);
        }
      }
      if (const auto numberGlyphs = NativePauseSharedTextureIdentity(
              oot3d::ui::UiPauseSharedTextureSlot::NumberGlyphs);
          numberGlyphs.has_value()) {
        std::string counterError;
        const std::size_t countersStart = output.size();
        (void)AppendTopScreenNativeCounters(mMemory, *numberGlyphs, output,
                                            &counterError, &mTopScreenConfig);
        ApplyTopScreenShiftFlipToAmmo(output, countersStart, mShiftFlip);
      }
    }
    TopScreenNativeTouchCopyStats nativeTouchStats;
    std::string nativeTouchError;
    const std::size_t nativeTouchStart = output.size();
    (void)AppendTopScreenNativeTouchCopies(mMemory, *texture, output,
                                           &nativeTouchStats, &nativeTouchError,
                                           &mTopScreenConfig,
                                           mTopScreenTouchCopies.SuppressBCopies);
    const std::size_t nativeTouchEnd = output.size();
    if (nativeTouchStats.SourceQuadsRead != 0U) {
      ++mStats.topscreen_native_touch_copy_frames;
      mStats.topscreen_native_touch_copy_primitives +=
          nativeTouchStats.PrimitivesEmitted;
    }
    if (!saria && content.health.capacity_units.IsKnown()) {
      const auto magic = BuildTopScreenMagicMeterGeometry(
          content.magic, content.health.capacity_units.value);
      (void)AppendTopScreenMagicMeterPresentation(magic, *texture, output);
    }
    if (const auto ring = ReadTopScreenActionButtonQuads(mMemory)) shiftFaceInputs.ARing = ring->Ring;
    const auto itemIcons = NativePauseSharedTextureIdentity(oot3d::ui::UiPauseSharedTextureSlot::ItemIcons);
    if (saria) {
      const float opacity = ComposeSariaHud(output, *texture, naviCalling);
      // View where SariaUI's sword sits, the size of an item in a bubble.
      if (const auto b = mSariaHud->BItemPlace(mMemory)) {
        shiftFaceInputs.BCentre = TopScreenVec2{(*b)[0], (*b)[1]};
        shiftFaceInputs.BSize = (*b)[2] * 0.8F;
      }
      shiftFaceInputs.Alpha *= opacity;
      shiftFaces |= AppendTopScreenShiftFaces(mShiftFlip, shiftFaceInputs,
                                              itemIcons.value_or(oot3d::ui::UiTextureIdentity{}),
                                              shiftUiAtlas, output);
      // B's sword turns out for View, as Single Screen's B copies do.
      if ((shiftFaces & kTopScreenShiftFaceB) != 0U && mShiftFlip.Progress > 0.0F)
        for (auto &primitive : output)
          if (IsSariaSwordCopy(primitive))
            SqueezeTopScreenPrimitives(std::span(&primitive, 1U), shiftFaceInputs.BCentre->X,
                                       mShiftFlip.NativeWidth());
      // SL and SR in the R/L bubbles' places, which a sideways Joy-Con's
      // half leaves out (PlaceSariaShiftSides).
      if (!shiftSides.empty()) {
        const auto &sources = kTopScreenShiftDpadSides;
        PlaceSariaShiftSides(shiftSides, {{{sources[0].X, sources[0].Y}, {sources[1].X, sources[1].Y}}},
                             (sources[0].X + sources[1].X) * 0.5F, mSariaHud->ControlAnchorsNow(mMemory));
        const std::size_t sidesStart = output.size();
        for (auto &side : shiftSides) {
          if (!side.visible) continue;
          side.color.alpha *= opacity;
          output.push_back(std::move(side));
        }
        (void)SariaHudStyle::StyleAmmoCounts(output, sidesStart, mSariaHud->Layout().Hud.Style);
      }
      // Its letters last, over the icons and counts (SariaUI's draw order):
      // items I and II read R and L as Single Screen's lanes do (their
      // custom_ui01 letters; ZR/ZL after Swap shoulders / triggers).
      std::array<SariaHudButtons::ShoulderLabel, 2> shoulders{};
      if (mTopScreenUiAtlasAvailable) {
        const auto labels = BuildTopScreenTouchLabelsGeometry(1.0F, mTopScreenSwappedItemLabels[0],
                                                              mTopScreenSwappedItemLabels[1]);
        for (std::size_t i = 0; i < shoulders.size(); ++i) {
          const auto &q = labels.Quads[i];
          shoulders[i].Texture.semantic_name = kTopScreen30UiAtlasSemantic;
          shoulders[i].Uv = {q.AtlasOrigin.X / 512.0F, q.AtlasOrigin.Y / 256.0F, q.AtlasSize.X / 512.0F,
                             q.AtlasSize.Y / 256.0F};
          shoulders[i].Aspect = q.Size.X / q.Size.Y;
        }
      }
      (void)mSariaHud->AppendLetters(
          NativePauseSharedTextureIdentity(oot3d::ui::UiPauseSharedTextureSlot::Cursor)
              .value_or(oot3d::ui::UiTextureIdentity{}),
          shoulders, opacity, output);
    } else {
      output.insert(output.end(), std::make_move_iterator(shiftSides.begin()),
                    std::make_move_iterator(shiftSides.end()));
      ApplyTopScreenHudScale(output, mTopScreenConfig);
      const std::size_t bCopiesStart = output.size();
      if (itemIcons.has_value()) {
        const auto numberGlyphs = NativePauseSharedTextureIdentity(
            oot3d::ui::UiPauseSharedTextureSlot::NumberGlyphs);
        (void)AppendTopScreenQuestBButtonCopiesPresentation(
            mTopScreenQuestBCopies, *itemIcons,
            numberGlyphs.value_or(oot3d::ui::UiTextureIdentity{}), output);
      }
      const std::size_t bCopiesEnd = output.size();
      // View in the B circle (32 units at the HUD scale).
      shiftFaceInputs.BCentre = TopScreenQuestBButtonCentre(mTopScreenConfig);
      shiftFaceInputs.BSize = 32.0F * mTopScreenConfig.HudScale * 0.6F;
      shiftFaces |= AppendTopScreenShiftFaces(mShiftFlip, shiftFaceInputs,
                                              itemIcons.value_or(oot3d::ui::UiTextureIdentity{}),
                                              shiftUiAtlas, output);
      // B's item and count turn out for View.
      if ((shiftFaces & kTopScreenShiftFaceB) != 0U && mShiftFlip.Progress > 0.0F)
        SqueezeTopScreenPrimitives(std::span(output).subspan(bCopiesStart, bCopiesEnd - bCopiesStart),
                                   shiftFaceInputs.BCentre->X, mShiftFlip.NativeWidth());
    }
    // SariaUI's HUD is clipped to its wider canvas instead
    // (PlaceSariaHudOnWideCanvas, at its submission with deko3d; elsewhere
    // the 400-unit canvas's viewport clips it).
    if (!saria) ApplyTopScreenGameplayCanvas(output);
    std::uint64_t visibleNativeTouchCopies = 0U;
    std::uint64_t visibleHorseStamina = 0U;
    for (std::size_t index = nativeTouchStart; index < nativeTouchEnd;
         ++index) {
      const auto &primitive = output[index];
      if (primitive.visible) {
        ++visibleNativeTouchCopies;
      }
      if (primitive.visible &&
          primitive.role == oot3d::ui::UiPrimitiveRole::HorseStamina) {
        ++visibleHorseStamina;
      }
    }
    mStats.topscreen_native_touch_visible_primitives +=
        visibleNativeTouchCopies;
    if (visibleHorseStamina != 0U) {
      ++mStats.topscreen_horse_stamina_visible_frames;
      mStats.topscreen_horse_stamina_visible_primitives += visibleHorseStamina;
    }
  } else if (saria) {
    // Hidden: hud_return.h's envelope takes the HUD back in afterwards.
    (void)mSariaHud->AdvanceFade(mMemory, true, SariaHudNowUs());
  }
  // The guest-drawn contents follow from the next draw: A's action word
  // (ApplyTopScreenGuestHook).
  mShiftActionLabelWidth = (shiftFaces & kTopScreenShiftFaceA) != 0U ? mShiftFlip.NativeWidth() : 1.0F;
  mShiftFaces.store(shiftFaces, std::memory_order_relaxed);
  // The Single Screen screens after the HUD keep the 400-unit canvas under
  // SariaUI's wider one (PlaceSariaHudOnWideCanvas).
  const std::size_t hudEnd = output.size();
  std::uint32_t systemPage = 0U;
  const bool systemActive = mTopScreenSystemPagePresentation ||
                            (mMemory.Read32(0x0050A530U, &systemPage) && systemPage != 0U);
  const auto *pauseEdge =
      mTopScreenVisionsEdgeGeometry.has_value()
          ? &*mTopScreenVisionsEdgeGeometry
          : (mTopScreenPausePageRedrawEdgeGeometry.has_value()
                 ? &*mTopScreenPausePageRedrawEdgeGeometry
                 : (mTopScreenPauseEdgeGeometry.has_value()
                        ? &*mTopScreenPauseEdgeGeometry
                        : nullptr));
  if (!systemActive && !mSariaPausePresentation && pauseEdge != nullptr) {
    if (const auto itemPage = NativePauseSharedTextureIdentity(
            oot3d::ui::UiPauseSharedTextureSlot::ItemPage);
        itemPage.has_value()) {
      (void)AppendTopScreenPauseEdgePresentation(*pauseEdge, *itemPage, output);
    }
  }
  // 3.0 0x005E0E6C -> 0x005D4A0C: the tab hints follow the redrawn page,
  // from custom_ui01.
  if (!systemActive && !mSariaPausePresentation && mTopScreenUiAtlasAvailable &&
      mTopScreenPausePageRedrawEdgeGeometry.has_value()) {
    TopScreenTabHintInputs tabHints;
    oot3d::ui::UiTextureIdentity uiAtlas;
    uiAtlas.semantic_name = kTopScreen30UiAtlasSemantic;
    if (ReadTopScreenTabHintInputs(mMemory, &tabHints))
      (void)AppendTopScreenTabHintPresentation(tabHints, uiAtlas, output);
  }
  // SELECT ? from custom_ui01 (left out without it).
  oot3d::ui::UiTextureIdentity itemsHintAtlas;
  if (mTopScreenUiAtlasAvailable)
    itemsHintAtlas.semantic_name = kTopScreen30UiAtlasSemantic;
  if (!mSariaPausePresentation)
    (void)AppendTopScreenItemsHintPresentation(
        BuildTopScreenItemsHintGeometry(mTopScreenItemsHint,
                                        mTopScreenConfig.RenderItemsHint),
        itemsHintAtlas, output);
  bool fileSelectStripActive = false;
  std::string fileSelectStripError;
  if (ReadTopScreenFileSelectStripActive(mMemory, &fileSelectStripActive,
                                         &fileSelectStripError) &&
      fileSelectStripActive) {
    if (const auto fileSelectTexture = NativeActiveFileSelectTextureIdentity();
        fileSelectTexture.has_value()) {
      (void)AppendTopScreenFileSelectStripPresentation(
          BuildTopScreenFileSelectStripGeometry(true), *fileSelectTexture,
          output);
    }
  }
  if (saria)
    ApplyTopScreenGameplayCanvas(std::span<oot3d::ui::UiPrimitive>(output).subspan(hudEnd));
  ObserveHudEntry(compositorGateKnown && compositorGate.Draw && mTopScreenConfig.RenderHud, saria);
  if (!output.empty()) {
    ++mStats.shadow_presentation_frames;
    mStats.shadow_presentation_primitives += output.size();
  }
  return output;
}

float Oot3dNativeUiLifecycleBridge::ComposeSariaHud(
    std::vector<oot3d::ui::UiPrimitive> &output,
    const oot3d::ui::UiTextureIdentity &hudAtlas, bool naviCalling) {
  using oot3d::ui::UiPrimitiveRole;
  constexpr std::uint32_t kSave = 0x00587958U;
  constexpr std::uint32_t kTouchCopyOwner = 0x005D4A8CU; // copies and D-pad icons
  constexpr std::uint32_t kHubOwner = 0x005C9940U;
  const std::int64_t nowUs = SariaHudNowUs();
  const float opacity = mSariaHud->AdvanceFade(mMemory, false, nowUs);
  const float naviPulse =
      SariaNaviOpacity(nowUs, mSariaHud->Layout().Dpad.NaviPulseSpeed);
  for (auto &primitive : output) {
    // SariaUI places the rupee and key icons and digits and the carrots
    // itself (AppendNativeHud below).
    const bool touchCopy = primitive.owner_address == kTouchCopyOwner &&
                           (primitive.role == UiPrimitiveRole::TouchControl ||
                            primitive.role == UiPrimitiveRole::HorseStamina);
    const bool replacedCopy =
        touchCopy && (primitive.source_quad == 26U || primitive.source_quad == 27U ||
                      primitive.source_quad >= 86U);
    const bool replacedCounter =
        primitive.role == UiPrimitiveRole::CounterDigit && primitive.owner_address == kHubOwner &&
        (primitive.descriptor_address == kSave + 0x48U ||
         (primitive.descriptor_address >= kSave + 0xD4U &&
          primitive.descriptor_address < kSave + 0x1D4U));
    if (replacedCopy || replacedCounter) {
      primitive.visible = false;
      continue;
    }
    // dpad_hud.h: Navi's call pulses on the D-pad.
    if (naviCalling && primitive.owner_address == kTouchCopyOwner &&
        primitive.role == UiPrimitiveRole::ActionButton && primitive.source_quad >= 38U)
      primitive.color.alpha *= naviPulse;
    primitive.color.alpha *= opacity;
  }
  // Our D-pad keeps Single Screen's on-screen size (its HUD scale).
  mSariaHud->SetSingleScreenHudScale(mTopScreenConfig.HudScale);
  // A sideways Joy-Con (no D-pad, no R/L): no item I/II bubbles.
  mSariaHud->SetShoulderItemsShown(mDpadShown);
  // With TopScreen's HD art, B's letter is drawn by the host as X's and Y's
  // (menu_cursor00's HD image), hud_all00's own 6x7-texel B left out.
  mSariaHud->SetHostBLetter(mTopScreenUiAtlasAvailable &&
                            NativePauseSharedTextureIdentity(oot3d::ui::UiPauseSharedTextureSlot::Cursor).has_value());
  // The game draws SariaUI's own bubbles when its pass draw did last frame
  // (oot3d_saria_hud_buttons.h; the letters are appended after the icons):
  // ours then keep only the item icons, B's sword (moved into SariaUI's B)
  // and the counts, in its HD numbers.
  RelocateSariaHudControls(output, mSariaHud->ControlAnchorsNow(mMemory), mSariaHud->Buttons().Drawn(),
                           mSariaHud->SwordPlace(mMemory));
  (void)SariaHudStyle::StyleAmmoCounts(output, 0U, mSariaHud->Layout().Hud.Style);
  const SariaHudAtlases textures{
      hudAtlas, NativePauseSharedTextureIdentity(oot3d::ui::UiPauseSharedTextureSlot::NumberGlyphs)
                    .value_or(oot3d::ui::UiTextureIdentity{})};
  (void)mSariaHud->AppendNativeHud(mMemory, textures, SariaHudKeysShown(mMemory), opacity, output, nowUs);
  return opacity;
}

void Oot3dNativeUiLifecycleBridge::PrepareSariaHudAhead() {
  // The game's own number draws (timer, scores) take its HD digits too.
  if (mSariaHud == nullptr) return;
  if (const auto glyphs = NativePauseSharedTextureIdentity(oot3d::ui::UiPauseSharedTextureSlot::NumberGlyphs))
    mSariaHud->PublishHdNumbers(mMemory, glyphs->guest_surface_address);
}

void Oot3dNativeUiLifecycleBridge::ObserveHudEntry(bool drawn, bool saria) {
  constexpr std::uint32_t kPlayRoot = 0x005043D4U + 0x0CU, kMainState = 0x0050AF34U + 0x34U;
  std::uint32_t play = 0U, context = 0U, scene = 0U, running = 0U, mainState = 0U;
  if (!mMemory.Read32(kPlayRoot, &play) || play == 0U || !mMemory.Read32(play + 0x100U, &context) ||
      (context & 0xFFFFU) != 0x0203U || !mMemory.Read32(play + 0x104U, &scene) ||
      !mMemory.Read32(play + 0x7F24U, &running) || !mMemory.Read32(kMainState, &mainState))
    return;
  HudEntryTiming::Sample s;
  s.Play = play;
  s.Scene = scene & 0xFFFFU;
  s.NowUs = SariaHudNowUs();
  s.Picture = (running & 0xFF00U) != 0U && mainState != 0U && mainState < 0x17U
                  ? SariaHudRuntime::CoverVisibility(mMemory, 4U)
                  : 0.0F;
  s.Ready = SariaHudRuntime::GameplayReady(mMemory, play);
  if (saria) {
    s.Native = mSariaHud->ActionOpacity();
    s.Hud = drawn ? mSariaHud->FadeProgress() : 0.0F;
    s.Flags = mSariaHud->EntryFlags(mMemory);
  } else {
    // Single Screen: the hearts at once, the controls at their native fade.
    TopScreenTouchDynamicState touch;
    if (ReadTopScreenTouchDynamicState(mMemory, &touch, nullptr)) s.Native = touch.Alpha;
    s.Hud = drawn ? 1.0F : 0.0F;
  }
  // D: the compositor gate draws the HUD; then its parts
  // (ReadTopScreenHudCompositorGate), each letter when it holds the HUD
  // back: 1-4 a competing UI owner, t not type 3/2, h no health, x a player
  // transition, r the runtime mode, y no player HUD readiness (nor the
  // alternate owner), s suppressed, p the player's HUD state, c a cutscene.
  s.Flags.insert(0U, 1U, drawn ? 'D' : '-');
  {
    std::string gate = "/";
    std::uint32_t word = 0U, player = 0U;
    std::uint16_t half = 0U;
    std::uint8_t byte = 0U;
    const std::uint32_t owners[] = {0x0050446CU + 0x18U, 0x005066F8U + 0x34U, 0x00506CB0U + 0x38U,
                                    0x0050A508U + 0x28U};
    for (std::size_t i = 0; i < 4U; ++i) gate += mMemory.Read32(owners[i], &word) && word != 0U ? char('1' + i) : '-';
    gate += (context & 0xFFFFU) != 0x0203U ? 't' : '-';
    gate += mMemory.Read16(0x00587958U + 0x44U, &half) && half == 0U ? 'h' : '-';
    gate += mMemory.Read16(play + 0x318CU, &half) && half != 0U ? 'x' : '-';
    gate += mMemory.Read32(0x00588958U + 0x4E4U, &word) && word != 0U ? 'r' : '-';
    std::uint32_t alternate = 0U;
    (void)mMemory.Read32(0x004FC648U + 0x48U, &alternate);
    gate += mMemory.Read16(play + 0x2E30U, &half) && half == 0U && alternate == 0U ? 'y' : '-';
    gate += mMemory.Read8(play + 0x7F40U, &byte) && byte != 0U ? 's' : '-';
    (void)mMemory.Read32(play + 0x20ACU, &player);
    gate += player != 0U && mMemory.Read16(player + 0x224EU, &half) && half != 0U ? 'p' : '-';
    bool cutscene = false;
    gate += player != 0U && ReadTopScreenGameplayInCutsceneMode(mMemory, play, player, &cutscene, nullptr) && cutscene
                ? 'c'
                : '-';
    s.Flags += gate;
  }
  if (auto line = mHudEntry.Observe(s))
    WriteGameLog(std::move(*line) + (saria ? " (SariaUI)" : " (Single Screen)"));
}

void Oot3dNativeUiLifecycleBridge::SetTopScreenPauseEdgePresentation(
    std::optional<TopScreenPauseEdgeGeometry> geometry) noexcept {
  mTopScreenPauseEdgeGeometry = std::move(geometry);
}

void Oot3dNativeUiLifecycleBridge::SetTopScreenPausePageRedrawEdgePresentation(
    std::optional<TopScreenPauseEdgeGeometry> geometry) noexcept {
  mTopScreenPausePageRedrawEdgeGeometry = std::move(geometry);
}

void Oot3dNativeUiLifecycleBridge::SetTopScreenInputFrame(
    const TopScreenExtendedInputFrame &input) noexcept {
  mTopScreenInput = input;
  TopScreenOcarinaState state;
  // SariaUI's song list (oot3d_saria_songs.h) owns the ocarina's D-pad.
  if (!SariaSongsActive() && ReadTopScreenOcarinaState(mMemory, &state)) {
    mTopScreenOcarina.Advance(state, input.DpadLeftHeld || input.DpadLeftPressed,
                            input.DpadRightHeld || input.DpadRightPressed,
                            input.DpadLeftPressed, input.DpadRightPressed,
                            input.DpadUpPressed);
  }
}

void Oot3dNativeUiLifecycleBridge::SetTopScreenConfig(
    const TopScreenUiConfig &config) noexcept {
  mTopScreenConfig = config;
  mTopScreenPauseProjection.AlternatePage = config.MinimapVisible;
}

bool Oot3dNativeUiLifecycleBridge::NativePresentationActive(
    oot3d::ui::UiSubsystem subsystem) const noexcept {
  if (!mHasLatestState) {
    return false;
  }
  switch (subsystem) {
  case oot3d::ui::UiSubsystem::FileSelect:
    return mLatestState.file_select.controller_state.known &&
           mLatestState.file_select.controller_state.value != 0;
  case oot3d::ui::UiSubsystem::NameEntry:
    return mLatestState.name_entry.controller_state.known &&
           mLatestState.name_entry.controller_state.value != 0;
  default:
    return false;
  }
}

bool Oot3dNativeUiLifecycleBridge::NativeGameplayPresentationActive()
    const noexcept {
  return mObservedSubsystems[static_cast<std::size_t>(
      oot3d::ui::UiSubsystem::GameplayHud)];
}

bool Oot3dNativeUiLifecycleBridge::NativeTouchPresentationActive()
    const noexcept {
  // Pause pages retain OoT3D's touch-owned tabs and widgets after their
  // TopScreen relocation. Physical pointer input must therefore stay mapped
  // to the native 320x240 touch domain for the complete pause session.
  if (mHasLatestState && mLatestState.pause.open.known &&
      mLatestState.pause.open.value) {
    return true;
  }
  return NativeFrontendPresentationActive();
}

bool Oot3dNativeUiLifecycleBridge::NativeFrontendPresentationActive()
    const noexcept {
  // The title's normal / Master Quest choice is a lower-screen menu of the
  // root pause UI that runs while game_mode is still 1, so it has its own
  // native discriminator.
  if (mHasLatestState && IsNativeVersionChoicePresented(mOmoteUraSelector) &&
      !NativeVersionChoiceAwaitingReveal()) {
    return true;
  }
  // FileSelect owns the out-of-game options as well as the slot list.
  // NameEntry is its separate native controller.
  // Gameplay and frontend callbacks share a global update chain, so callback
  // order is not ownership. SaveContext.game_mode is the persistent native
  // discriminator: 0/1 are gameplay, while frontend modes are greater.
  if (!mHasLatestState || !mLatestState.save.game_mode.known ||
      IsTopScreenGameplayInputMode(
          static_cast<uint32_t>(mLatestState.save.game_mode.value))) {
    return false;
  }
  return NativePresentationActive(oot3d::ui::UiSubsystem::FileSelect) ||
         NativePresentationActive(oot3d::ui::UiSubsystem::NameEntry);
}

std::optional<uint32_t>
Oot3dNativeUiLifecycleBridge::NativeVersionChoiceBackdropGuestAddress()
    const noexcept {
  if (!mHasLatestState || !IsNativeVersionChoicePresented(mOmoteUraSelector) ||
      NativeVersionChoiceAwaitingReveal() ||
      mOmoteUraSelector.BackdropTexture == 0U) {
    return std::nullopt;
  }
  return mOmoteUraSelector.BackdropTexture;
}

bool Oot3dNativeUiLifecycleBridge::NativeVersionChoiceAwaitingReveal()
    const noexcept {
  return mVersionChoiceRevealRequired && !mVersionChoiceRevealed &&
         mHasLatestState && IsNativeVersionChoicePresented(mOmoteUraSelector);
}

bool Oot3dNativeUiLifecycleBridge::NativeVersionChoicePrompting()
    const noexcept {
  return mVersionChoiceRevealRequired && !mVersionChoiceRevealed &&
         mHasLatestState && IsNativeVersionChoicePrompting(mOmoteUraSelector);
}

void Oot3dNativeUiLifecycleBridge::RevealNativeVersionChoice() noexcept {
  if (NativeVersionChoiceAwaitingReveal() || NativeVersionChoicePrompting()) {
    mVersionChoiceRevealed = true;
    ++mStats.version_choice_reveals;
  }
}

std::optional<uint32_t>
Oot3dNativeUiLifecycleBridge::NativePauseSharedTextureGuestAddress(
    oot3d::ui::UiPauseSharedTextureSlot slot) const {
  const auto identity = NativePauseSharedTextureIdentity(slot);
  return identity.has_value()
             ? std::optional<uint32_t>(identity->guest_surface_address)
             : std::nullopt;
}

std::optional<oot3d::ui::UiTextureIdentity>
Oot3dNativeUiLifecycleBridge::NativePauseSharedTextureIdentity(
    oot3d::ui::UiPauseSharedTextureSlot slot) const {
  const std::size_t slotIndex = static_cast<std::size_t>(slot);
  if (slotIndex >= oot3d::ui::kOot3dPauseSharedTextureCount) {
    return std::nullopt;
  }

  // RendererTextureDescriptor_GetBuiltin returns these decoded CTXB source
  // objects. The native descriptor binding copies their payload pointer,
  // dimensions, and PICA format/type from +0x4c/+0x2c..+0x32.
  uint32_t source = 0;
  if (!mMemory.Read32(kRendererBuiltinCtxbSources +
                          static_cast<uint32_t>(slotIndex * sizeof(uint32_t)),
                      &source) ||
      source == 0U) {
    return std::nullopt;
  }
  uint32_t guestTextureAddress = 0;
  if (!mMemory.Read32(source + kCtxbRuntimeTextureGuestAddressOffset,
                      &guestTextureAddress) ||
      guestTextureAddress == 0U) {
    return std::nullopt;
  }

  const auto kind = oot3d::ui::Oot3dPauseSharedTextureKind(slot);
  const auto *descriptor =
      oot3d::ui::Oot3dLocalizedMenuTextureDescriptorFor(kind);
  if (descriptor == nullptr || descriptor->semantic_name == nullptr) {
    return std::nullopt;
  }
  oot3d::ui::UiTextureIdentity identity;
  identity.guest_resource_address = source;
  identity.guest_surface_address = guestTextureAddress;
  identity.semantic_name =
      std::string(kPauseSharedSemanticPrefix) + descriptor->semantic_name;
  return identity;
}

std::optional<oot3d::ui::UiTextureIdentity>
Oot3dNativeUiLifecycleBridge::NativeActiveFileSelectTextureIdentity() const {
  // Payload 0x005CD64C expresses this as FileSelect globals 0x00504000 plus
  // 0xFA0. The original loader at 0x00481390 and disposer at 0x002EE468 both
  // own the resulting CTXB pointer at this exact absolute address.
  constexpr std::uint32_t kFileSelectTextureOwner = 0x00504FA0U;
  std::uint32_t source = 0U;
  std::uint32_t guestTextureAddress = 0U;
  if (!mMemory.Read32(kFileSelectTextureOwner, &source) || source == 0U ||
      !mMemory.Read32(source + kCtxbRuntimeTextureGuestAddressOffset,
                      &guestTextureAddress) ||
      guestTextureAddress == 0U) {
    return std::nullopt;
  }
  return oot3d::ui::UiTextureIdentity{
      source, guestTextureAddress, "oot3d/native/localized/file_select_active"};
}

std::vector<oot3d::ui::UiTextureIdentity>
Oot3dNativeUiLifecycleBridge::HudTexturesAhead(bool topScreen,
                                               bool *complete) const {
  using Slot = oot3d::ui::UiPauseSharedTextureSlot;
  std::vector<oot3d::ui::UiTextureIdentity> identities;
  bool all = true;
  const auto add = [&](Slot slot) {
    if (auto identity = NativePauseSharedTextureIdentity(slot))
      identities.push_back(std::move(*identity));
    else
      all = false;
  };
  add(Slot::PauseTopPage);
  add(Slot::ItemIcons);
  add(Slot::NumberGlyphs);
  // SariaUI's HD digits of its rupee and ammo counts: their atlases are
  // made on a worker from here (SariaHudTextureProvider), not at the HUD's
  // first frame.
  if (mSariaHud != nullptr && all) {
    using namespace SariaHudTextures;
    const auto &style = mSariaHud->Layout().Hud.Style;
    const auto glyphs = identities.back();
    for (const auto [enabled, variant] : {std::pair{style.Rupees.Enabled, NumberVariant::Rupees},
                                          std::pair{style.Ammo.Enabled, NumberVariant::Ammo}})
      if (style.HdNumbers && enabled)
        identities.push_back(SariaHudStyle::Derived(glyphs, NumberSemantic(variant, glyphs.semantic_name)));
  }
  // SariaUI's button letters (menu_cursor00, AppendLetters).
  if (mSariaHud != nullptr) add(Slot::Cursor);
  if (topScreen) {
    if (mTopScreenUiAtlasAvailable) {
      oot3d::ui::UiTextureIdentity uiAtlas;
      uiAtlas.semantic_name = kTopScreen30UiAtlasSemantic;
      identities.push_back(std::move(uiAtlas));
    }
    add(Slot::ItemPage);
    add(Slot::OcarinaPage);
  }
  if (complete != nullptr)
    *complete = all;
  return identities;
}

void Oot3dNativeUiLifecycleBridge::CaptureState() {
  const NativeA32UiMemoryReader reader(mMemory);
  const auto capture = oot3d::ui::CaptureOot3dUiState(reader, mRoots);
  ++mStats.state_captures;
  mStats.fields_read += capture.fields_read;
  mStats.fields_missing += capture.fields_missing;
  mLatestState = capture.state;
  mHasLatestState = true;
  if (!ReadNativeOmoteUraSelectorState(mMemory, &mOmoteUraSelector)) {
    mOmoteUraSelector = {};
  }
  if (IsNativeVersionChoicePresented(mOmoteUraSelector)) {
    ++mStats.version_choice_captures;
    mStats.version_choice_last_selection = mOmoteUraSelector.Selection;
  } else if (!IsNativeVersionChoicePrompting(mOmoteUraSelector)) {
    // The next title waits for the player again.
    mVersionChoiceRevealed = false;
  }
  mRouter.ObserveState(capture.state);
  TopScreenItemsHintCursorBounds itemsHintCursor;
  std::string itemsHintError;
  if (!ReadTopScreenItemsHintCursorBounds(mMemory, &itemsHintCursor,
                                          &itemsHintError)) {
    itemsHintCursor = {};
  }
  AdvanceTopScreenItemsHintState(mTopScreenItemsHint, itemsHintCursor);
}

const NativeUiLifecycleBridgeStats &
Oot3dNativeUiLifecycleBridge::Stats() const noexcept {
  return mStats;
}

const oot3d::ui::N64IntegratedUiRuntime &
Oot3dNativeUiLifecycleBridge::Runtime() const noexcept {
  return mRuntime;
}

TopScreenPauseProjectionState &
Oot3dNativeUiLifecycleBridge::TopScreenPauseProjection() noexcept {
  return mTopScreenPauseProjection;
}

const std::vector<uint32_t> &Oot3dNativeUiLifecycleBridge::GuestEntryPoints() {
  static const std::vector<uint32_t> entries = [] {
    std::vector<uint32_t> result;
    const auto &contracts = oot3d::ui::Oot3dNativeUiFunctionContracts();
    result.reserve(contracts.size());
    for (const auto &contract : contracts) {
      result.push_back(contract.guest_entry);
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
  }();
  return entries;
}

} // namespace Oot3dNativeGame
