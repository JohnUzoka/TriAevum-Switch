// Native A32 window session: split screen, slice 1 (config/splitscreen_probe
// mode=view). Player 1's picture fills the left half of the window and the
// second instance's (oot3d_native_guest_pica_view.h) the right half, each
// fitted and centred in its half: both keep their whole frame with bars
// above and below (a 640x720 half shows player 1's widened 16:9 image at
// 640x360 and instance 2's 5:3 image at 640x384: its game has no widening
// projection hook, so its targets keep the 3DS aspect), so the HUD at the
// screen's edges stays whole instead of cropped away. Player 1's HUD and its
// touch targets take the left half's canvas once the renderer placed the
// halves. The renderer singletons (grass colliders, player shadow,
// texture-pack scene, scene environment, emission follow set, dynamic
// resolution request, vsync clock) stay player 1's: the view's replay
// publishes none of them.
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
  const uint32_t left = width / 2U;
  const Region playerOne{0U, 0U, left, height};
  const Region playerTwo{left, 0U, width - left, height, false};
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

void NativeA32WindowSession::PresentSplitView() {
  // Shared, as player 1's frames: the command is never copied with them.
  auto frames = std::make_shared<Oot3dNativeGame::NativeGuestPicaView::Frames>(
      splitView->TakeFrames());
  renderStream.Submit([&, frames, serial = presentationFrameCount] {
    if (rendererFrameSkipped || renderStream.ShutdownRequested()) return;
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
    const auto nanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                 std::chrono::steady_clock::now() - started)
                                 .count();
    splitViewStats.Nanoseconds.fetch_add(static_cast<uint64_t>(nanoseconds),
                                         std::memory_order_relaxed);
    renderFrameCpuMs += static_cast<double>(nanoseconds) / 1.0e6;
  });
}

} // namespace Oot3dA32Window
