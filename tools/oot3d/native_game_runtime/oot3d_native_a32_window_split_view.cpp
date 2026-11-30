// Native A32 window session: split screen, slice 1 (config/split_screen
// mode=view). Player 1's picture fills the left half of the window and the
// second instance's (oot3d_native_guest_pica_view.h) the right half. fill=
// says how each picture fills its 640x720 half:
// - letterbox (default): fitted and centred, whole, with bars above and
//   below (player 1's widened 16:9 image at 640x360, instance 2's 5:3 image
//   at 640x384: its game has no widening hook, so its targets keep the 3DS
//   aspect);
// - tall: both games' top-screen targets take the half's 8:9 shape and both
//   frustums get taller to match (Vert+: the 3DS's horizontal view, more
//   above and below; instance 2 gets player 1's frustum hook with its own
//   state);
// - zoom: both draw the 3DS's 5:3 picture (the middle of the 16:9 one) and
//   the half shows its middle 8:9, cut at the sides.
// In tall and zoom the games' placed UI is drawn on a native canvas scaled
// whole into the half's width (gfx_deko3d_pica_pipeline.h PlanPicaCanvas);
// SariaUI's HUD, the game's view of it and the host's, takes the half's HUD
// canvas (Fast::Oot3d::PlanSplitHudCanvas: a full-height screen's scale
// where the half's width allows) with the player's layout moved to its
// corners (SplitHalfUserLayout), and its pause pages fit the half's width
// whole (PlanPicaSplitHudView). Player 1's
// HUD and its touch targets take the left half once the renderer placed the
// halves. The renderer singletons (grass colliders, player shadow,
// texture-pack scene, scene environment, emission follow set, dynamic
// resolution request, vsync clock) stay player 1's: the view's replay
// publishes none of them. Player 2's HUD (oot3d_native_a32_window_player_two.h)
// is drawn over its picture, placed as player 1's on its half.
#include "oot3d_native_a32_window_session.h"

#include "oot3d_game_log.h"

#include <chrono>
#include <memory>
#include <string>
#include <utility>

namespace Oot3dA32Window {

void NativeA32WindowSession::ApplySplitScreenRegions(uint32_t width, uint32_t height) {
  auto &api = *apiPointer;
  using Region = Fast::Renderer3ds::PicaRenderBackend::PicaScanoutRegion;
  using SplitFill = Oot3dNativeGame::SplitScreenProbeOptions::Fill;
  const auto mode = splitFill == SplitFill::Tall   ? Region::Fill::Tall
                    : splitFill == SplitFill::Zoom ? Region::Fill::Crop
                                                   : Region::Fill::Fit;
  const uint32_t left = width / 2U;
  const Region playerOne{0U, 0U, left, height, true, mode};
  const Region playerTwo{left, 0U, width - left, height, false, mode};
  const bool placed =
      api.SetPicaScanoutRegion(kVisualInterpolationRenderTargetNamespace, playerOne) &&
      api.SetPicaScanoutRegion(kReducedVisualRenderTargetNamespace, playerOne) &&
      api.SetPicaScanoutRegion(kSplitViewRenderTargetNamespace, playerTwo);
  splitRegionsPlaced.store(placed, std::memory_order_relaxed);
  static bool reported = false;
  if (!placed && !reported) {
    reported = true;
    Oot3dNativeGame::WriteGameLog(
        "splitscreen_probe: this renderer has no scanout regions; both pictures fill the window");
  }
}

Fast::Oot3d::ScenePresentationPolicy NativeA32WindowSession::SplitHalfPresentation() {
  auto &window = *windowPointer;
  return Fast::Oot3d::ResolveScenePresentationPolicy(std::max<uint32_t>(1U, window.GetWidth() / 2U),
                                                     std::max<uint32_t>(1U, window.GetHeight()));
}

Fast::Oot3d::SplitHudCanvas NativeA32WindowSession::SplitHalfHudCanvas() const {
  return Fast::Oot3d::PlanSplitHudCanvas(static_cast<float>(std::max<uint32_t>(1U, windowPointer->GetWidth() / 2U)),
                                         static_cast<float>(std::max<uint32_t>(1U, windowPointer->GetHeight())));
}

Oot3dNativeGame::SariaHud::Resolved NativeA32WindowSession::SplitHudSariaLayout(bool onHalf) const {
  if (!onHalf || splitFill == Oot3dNativeGame::SplitScreenProbeOptions::Fill::Letterbox ||
      !Fast::Oot3d::GlWideHudView().load(std::memory_order_relaxed))
    return Oot3dNativeGame::SariaHud::Resolve(sariaUserLayout);
  const auto canvas = SplitHalfHudCanvas();
  return Oot3dNativeGame::SariaHud::Resolve(
      Oot3dNativeGame::SplitHalfUserLayout(sariaUserLayout, canvas.Width, canvas.Height));
}

void NativeA32WindowSession::UpdateSplitHudLayout() {
  if (!sariaInterface) return;
  const bool onHalf = splitRegionsPlaced.load(std::memory_order_relaxed);
  if (onHalf == sariaHudOnHalf) return;
  sariaHudOnHalf = onHalf;
  sariaHud.SetLayout(SplitHudSariaLayout(onHalf));
}

oot3d::ui::N64UiCanvasMode NativeA32WindowSession::PlaceTopScreenHud(
    std::vector<oot3d::ui::UiPrimitive> &primitives, bool saria, uint32_t width,
    uint32_t height) const {
  if (!saria) return oot3d::ui::N64UiCanvasMode::NativeTopScreen400x240;
  if (width == 0U || !splitRegionsPlaced.load(std::memory_order_relaxed) ||
      splitFill == Oot3dNativeGame::SplitScreenProbeOptions::Fill::Letterbox) {
    Oot3dNativeGame::PlaceSariaHudOnWideCanvas(primitives);
    return oot3d::ui::N64UiCanvasMode::Widescreen16x9;
  }
  const auto canvas = Fast::Oot3d::PlanSplitHudCanvas(static_cast<float>(width), static_cast<float>(height));
  Oot3dNativeGame::PlaceSariaHudOnSplitHalf(primitives, canvas.Width, canvas.Height);
  return oot3d::ui::N64UiCanvasMode::Widescreen16x9FullHeight;
}

void NativeA32WindowSession::UpdateSplitScreenPads() {
  nativeControlPollingState.PadOverride = nullptr;
#if defined(__SWITCH__)
  if (splitPlayerTwo == nullptr) return;
  if (splitPlayerTwo->PadTestMode() && !splitPlayerTwo->HandedOff()) {
    // pad=1: sys-autopilot's controller plays player 1 through the title
    // and file select, then player 2 only.
    if (!Oot3dNativeGame::InNativeGameplay(Oot3dNativeGame::ReadNativeGuestView(processStorage->Memory())))
      return;
    splitPlayerTwo->HandOff();
    Oot3dNativeGame::WriteGameLog("splitscreen_probe: pad=1: player 1 is in gameplay; controller 1 is "
                                  "player 2's from now on, player 1 has the handheld controls");
  }
  // Joy-Cons (from the start) or pad=1 after the hand-off: player 1's own
  // npad instead of SDL's pad 0.
  if (!splitPlayerTwo->PlayerOneReadsNpad()) return;
  splitPlayerOnePad = splitPlayerTwo->PlayerOnePad();
  nativeControlPollingState.PadOverride = &splitPlayerOnePad;
#endif
}

void NativeA32WindowSession::PresentSplitView() {
  // Shared, as player 1's frames: the command is never copied with them.
  auto frames = std::make_shared<Oot3dNativeGame::NativeGuestPicaView::Frames>(
      splitView->TakeFrames());
  // Player 2's HUD: the newest one placed on its half's canvas, and the
  // textures prepared for it since the last frame.
  std::shared_ptr<SplitScreenPlayerTwo::Hud> hud;
  const uint32_t width = std::max<uint32_t>(1U, windowPointer->GetWidth());
  const uint32_t height = std::max<uint32_t>(1U, windowPointer->GetHeight());
  const uint32_t left = width / 2U;
  auto gameplayCanvas = oot3d::ui::N64UiCanvasMode::Widescreen16x9;
  if (splitPlayerTwo != nullptr) {
    auto taken = splitPlayerTwo->TakeHud();
    if (taken.Renderer != nullptr) {
      if (taken.Gameplay.has_value())
        gameplayCanvas = PlaceTopScreenHud(*taken.Gameplay, taken.Saria, width - left, height);
      hud = std::make_shared<SplitScreenPlayerTwo::Hud>(std::move(taken));
    }
  }
  renderStream.Submit([&, frames, hud, gameplayCanvas, left, width, height,
                       serial = presentationFrameCount] {
    if (renderStream.ShutdownRequested()) return;
    if (hud != nullptr) {
      // Its textures are staged whether or not this frame draws (each is
      // prepared once).
      hud->Renderer->Stage(std::move(hud->Prepared));
      if (hud->Gameplay.has_value()) {
        splitHudGameplay = std::move(*hud->Gameplay);
        splitHudGameplayCanvas = gameplayCanvas;
      }
      if (hud->Ocarina.has_value()) splitHudOcarina = std::move(*hud->Ocarina);
    }
    if (rendererFrameSkipped) return;
    const auto started = std::chrono::steady_clock::now();
    auto &api = *apiPointer;
    splitViewScheduler.BeginPresentation(serial);
    const auto &closed = frames->Closed;
    if (!closed.empty()) splitViewCopyReferences = std::move(frames->CopyReferences);
    std::string error;
    bool executed = true;
    // Every closed frame runs (a later one may sample an earlier one's
    // copies); the newest is shown. No new frame: the last one again.
    for (size_t index = 0U; executed && index < closed.size(); ++index) {
      const auto &frame = closed[index];
      if (!Oot3dNativeGame::ViewOot3dPicaVisualFrame(frame, splitViewSample)) continue;
      PinGpuCopyResources(splitViewSample);
      const bool show = index + 1U == closed.size();
      executed = splitViewScheduler.Execute(
          api, splitViewSample, kSplitViewRenderTargetNamespace,
          Oot3dNativeGame::Oot3dPicaPresentationExecutionKind::CurrentFrame, show, &error);
      if (executed && show) splitViewShown = frame.TopTransfer;
      if (executed) splitViewStats.Frames.fetch_add(1U, std::memory_order_relaxed);
    }
    if (executed && closed.empty() && splitViewShown.has_value() &&
        splitViewScheduler.HasSnapshot(*splitViewShown, kSplitViewRenderTargetNamespace)) {
      executed = splitViewScheduler.PresentExisting(api, *splitViewShown,
                                                    kSplitViewRenderTargetNamespace, &error);
      if (executed) splitViewStats.Repeats.fetch_add(1U, std::memory_order_relaxed);
    }
    if (!executed) {
      // Player 1 goes on: the view starts over at its next frame (after a
      // renderer reset its snapshot is gone, for instance).
      if (splitViewStats.Failures.fetch_add(1U, std::memory_order_relaxed) < 8U)
        Oot3dNativeGame::WriteGameLog("splitscreen_probe: view replay failed: " + error);
      splitViewScheduler.Reset();
      splitViewShown.reset();
    }
    // Its HUD over its picture (scanned out above), in the right half.
    if (hud != nullptr && splitViewShown.has_value() &&
        splitRegionsPlaced.load(std::memory_order_relaxed)) {
      auto &renderer = *hud->Renderer;
      renderer.SetViewportOriginX(left);
      std::string hudError;
      const bool drawn =
          renderer.Render(splitHudGameplay, width - left, height, splitHudGameplayCanvas, {}, &hudError) &&
          renderer.Render(splitHudOcarina, width - left, height,
                          oot3d::ui::N64UiCanvasMode::NativeTopScreen400x240, {}, &hudError);
      if (!drawn && splitViewStats.HudFailures.fetch_add(1U, std::memory_order_relaxed) < 8U)
        Oot3dNativeGame::WriteGameLog("splitscreen_probe: player 2's HUD: " + hudError);
    }
    const auto nanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                 std::chrono::steady_clock::now() - started)
                                 .count();
    splitViewStats.Nanoseconds.fetch_add(static_cast<uint64_t>(nanoseconds),
                                         std::memory_order_relaxed);
    renderFrameCpuMs += static_cast<double>(nanoseconds) / 1.0e6;
  });
}

} // namespace Oot3dA32Window
