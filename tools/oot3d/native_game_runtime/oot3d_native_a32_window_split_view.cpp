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
//
// Drop-in join (oot3d_split_screen_join.h): with player 2's controller the
// halves are placed from the start and player 2's half shows the join panel
// until A on that controller boots instance 2 behind it; the panel fades out
// at its first frame. Leaving (− held 2 s, or the menu) covers the half
// again, stops instance 2's thread (which closes the instance itself), has
// the render thread forget its frames and release its HUD's textures, then
// drops player 2 and ends the link.
#include "oot3d_native_a32_window_session.h"

#include "oot3d_game_log.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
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

bool NativeA32WindowSession::SplitPagesOnHalf(bool onHalf) const {
  // The SariaUI pages fit the half's 16:9 width (PlanPicaSplitHudView) in
  // tall and zoom, with SariaUI's wide HUD view.
  return onHalf && splitFill != Oot3dNativeGame::SplitScreenProbeOptions::Fill::Letterbox &&
         Fast::Oot3d::GlWideHudView().load(std::memory_order_relaxed);
}

float NativeA32WindowSession::SplitPreviewViewScale(bool onHalf) const {
  // The pause page's item preview is a scene model: in tall and zoom the
  // scene fills the half (tall: the 3DS's 400 units across; zoom: its 240
  // rows down) while the pages fit the half's 16:9 width, so the preview is
  // drawn at the page's pixels a unit over the scene's.
  if (!SplitPagesOnHalf(onHalf)) return 1.0F;
  const float width = static_cast<float>(std::max<uint32_t>(1U, windowPointer->GetWidth() / 2U));
  const float height = static_cast<float>(std::max<uint32_t>(1U, windowPointer->GetHeight()));
  const float across = width / static_cast<float>(Fast::Oot3d::kNativeTopScreenLogicalWidth);
  const float down = height / static_cast<float>(Fast::Oot3d::kNativeTopScreenLogicalHeight);
  const float scene = splitFill == Oot3dNativeGame::SplitScreenProbeOptions::Fill::Zoom ? std::max(across, down)
                                                                                       : std::min(across, down);
  const float previewScale = width / Fast::Oot3d::kSplitPauseCanvasUnits / scene;
  return previewScale;
}

void NativeA32WindowSession::UpdateSplitHudLayout() {
  if (!sariaInterface) return;
  const bool onHalf = splitRegionsPlaced.load(std::memory_order_relaxed);
  if (onHalf == sariaHudOnHalf) return;
  sariaHudOnHalf = onHalf;
  sariaHud.SetLayout(SplitHudSariaLayout(onHalf));
  // Player 2's are set once at its join (BootSplitScreenPlayerTwo).
  const float previewScale = SplitPreviewViewScale(onHalf);
  sariaPause.SetPreviewViewScale(previewScale);
  // The HUD pass's copy of the page title (at the HUD canvas's scale, left
  // of the half) stays hidden; the header's is drawn.
  sariaPause.SetSplitHalf(SplitPagesOnHalf(onHalf));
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
  if (splitSeats == nullptr) return;
  if (splitSeats->PadTestMode() && !splitSeats->HandedOff()) {
    // pad=1: sys-autopilot's controller plays player 1 through the title
    // and file select, then player 2 only.
    if (!Oot3dNativeGame::InNativeGameplay(Oot3dNativeGame::ReadNativeGuestView(processStorage->Memory())))
      return;
    splitSeats->HandOff();
    WriteSplitScreenLine("splitscreen_probe: pad=1: player 1 is in gameplay; controller 1 is player 2's from "
                         "now on, player 1 has the handheld controls");
  }
  // Joy-Cons (from the start) or pad=1 after the hand-off: player 1's own
  // npad instead of SDL's pad 0.
  if (!splitSeats->PlayerOneReadsNpad()) return;
  splitPlayerOnePad = splitSeats->PlayerOnePad();
  nativeControlPollingState.PadOverride = &splitPlayerOnePad;
#endif
}

double NativeA32WindowSession::SplitScreenSeconds() const {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - splitClockStart).count();
}

void NativeA32WindowSession::WriteSplitScreenLine(const std::string &text) {
  Oot3dNativeGame::WriteGameLog(text);
  if (splitLog == nullptr) return;
  char head[32];
  std::snprintf(head, sizeof(head), "t=%.1f ", SplitScreenSeconds());
  splitLog->Push(head + text + '\n');
}

void NativeA32WindowSession::UpdateSplitScreenJoin(bool hostGuiVisible) {
  if (!splitJoinPanel) return;
  namespace Join = Oot3dNativeGame::SplitScreenJoin;
  Join::Input in;
  in.Now = SplitScreenSeconds();
  in.Ready = splitSeats->PlayerTwoReady();
  // While the settings menu is open its A and − are the menu's.
  const auto buttons = splitSeats->ReadPlayerTwo();
  in.JoinHeld = buttons.Join && !hostGuiVisible;
  in.LeaveHeld = buttons.Leave && !hostGuiVisible;
  in.MenuLeave = splitJoinControl->LeaveRequested.exchange(false, std::memory_order_acq_rel);
  in.Shown = splitScreenProbe != nullptr &&
             splitReveal.Ready(in.Now, splitViewStats.Frames.load(std::memory_order_relaxed) > splitViewFramesAtJoin,
                               splitScreenProbe->InScene());
  in.Stopped = splitScreenProbe != nullptr && splitScreenProbe->Finished();
  if (splitJoin.Current() == Join::Phase::Closing) in.Released = AdvanceSplitScreenClose();
  const auto before = splitJoin.Current();
  const auto action = splitJoin.Step(in);
  const auto after = splitJoin.Current();
  splitJoinControl->Current.store(after, std::memory_order_release);
  char text[192];
  if (action == Join::Action::Boot) {
    splitJoinStartedAt = in.Now;
    BootSplitScreenPlayerTwo();
  } else if (action == Join::Action::Close) {
    std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: instance 2 closing%s", splitJoin.Joins(),
                  in.Stopped ? " (its thread stopped)" : "");
    WriteSplitScreenLine(text);
    if (splitScreenProbe != nullptr) splitScreenProbe->RequestStop();
  }
  if (after == before) return;
  if (after == Join::Phase::Revealing) {
    std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: its title %.2f s after A; the panel fades out",
                  splitJoin.Joins(), in.Now - splitJoinStartedAt);
    WriteSplitScreenLine(text);
  } else if (after == Join::Phase::Playing) {
    std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: player 2 plays", splitJoin.Joins());
    WriteSplitScreenLine(text);
  } else if (after == Join::Phase::Covering) {
    std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: player 2 leaves (%s)", splitJoin.Joins(),
                  in.MenuLeave ? "menu" : "held - 2 s");
    WriteSplitScreenLine(text);
  } else if (after == Join::Phase::Waiting) {
    std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: closed; the join panel waits again",
                  splitJoin.Joins());
    WriteSplitScreenLine(text);
  }
}

bool NativeA32WindowSession::AdvanceSplitScreenClose() {
  if (splitScreenProbe == nullptr) return true;
  // Its thread closes the instance (memory, kernel, save writer) itself.
  if (!splitScreenProbe->Finished()) return false;
  if (!splitReleasing) {
    // No more of its frames go to the render thread; after the commands
    // queued before (which may still draw them), the render thread forgets
    // its frames and HUD and releases the HUD's textures.
    splitView = nullptr;
    splitReleasing = true;
    splitViewReleased.store(false, std::memory_order_relaxed);
    auto *hudRenderer = splitPlayerTwo != nullptr ? splitPlayerTwo->HudRenderer() : nullptr;
    renderStream.Submit([this, hudRenderer] {
      splitViewScheduler.Reset();
      splitViewShown.reset();
      splitViewCopyReferences.clear();
      splitHudGameplay.clear();
      splitHudOcarina.clear();
      if (hudRenderer != nullptr) hudRenderer->Release();
      splitViewReleased.store(true, std::memory_order_release);
    });
    return false;
  }
  if (!splitViewReleased.load(std::memory_order_acquire)) return false;
  splitReleasing = false;
  splitScreenProbe.reset();
  // Its LAN session leaves the link as it goes; then player 1's ends.
  splitPlayerTwo.reset();
  if (lanMultiplayer) lanMultiplayer->Unlink();
  return true;
}

void NativeA32WindowSession::DrawSplitScreenJoinPanel() {
  if (!splitJoinPanel || !splitRegionsPlaced.load(std::memory_order_relaxed)) return;
  namespace Join = Oot3dNativeGame::SplitScreenJoin;
  const double now = SplitScreenSeconds();
  const auto phase = splitJoin.Current();
  const float alpha = splitJoin.PanelAlpha(now);
  const float leave = splitJoin.LeaveProgress(now);
  const float leaveHint = splitJoin.LeaveHintAlpha(now);
  if (alpha <= 0.003F && leave <= 0.0F && leaveHint <= 0.0F) return;
  const ImGuiViewport *viewport = ImGui::GetMainViewport();
  // Under the settings menu's windows, over both pictures.
  ImDrawList *draw = ImGui::GetBackgroundDrawList(const_cast<ImGuiViewport *>(viewport));
  ImFont *font = ImGui::GetFont();
  const float left = std::floor(viewport->Size.x * 0.5F);
  const Join::Rect half{viewport->Pos.x + left, viewport->Pos.y, viewport->Size.x - left, viewport->Size.y};
  const auto colour = [](int r, int g, int b, float a) {
    return IM_COL32(r, g, b, static_cast<int>(std::lround(std::clamp(a, 0.0F, 1.0F) * 255.0F)));
  };
  const auto width = [&](std::string_view s, float size) {
    return font->CalcTextSizeA(size, FLT_MAX, 0.0F, s.data(), s.data() + s.size()).x;
  };
  const auto text = [&](float size, float x, float y, std::string_view s, int r, int g, int b, float a) {
    const float offset = std::max(1.0F, size * 0.05F);
    draw->AddText(font, size, ImVec2(x + offset, y + offset), colour(0, 0, 0, a * 0.6F), s.data(),
                  s.data() + s.size());
    draw->AddText(font, size, ImVec2(x, y), colour(r, g, b, a), s.data(), s.data() + s.size());
  };
  // A round Switch face button (as SariaUI's pause prompts draw theirs):
  // a light face, its label in ink; − and + drawn as bars.
  const auto button = [&](float cx, float cy, float radius, std::string_view label, float a) {
    draw->AddCircleFilled(ImVec2(cx + radius * 0.08F, cy + radius * 0.08F), radius, colour(0, 0, 0, a * 0.55F), 40);
    draw->AddCircleFilled(ImVec2(cx, cy), radius, colour(236, 236, 236, a), 40);
    const ImU32 ink = colour(40, 40, 40, a);
    if (label == "-" || label == "+") {
      const float bar = radius * 0.5F, thick = std::max(2.0F, radius * 0.16F);
      draw->AddLine(ImVec2(cx - bar, cy), ImVec2(cx + bar, cy), ink, thick);
      if (label == "+") draw->AddLine(ImVec2(cx, cy - bar), ImVec2(cx, cy + bar), ink, thick);
      return;
    }
    const float size = radius * 1.3F;
    const float w = width(label, size);
    draw->AddText(font, size, ImVec2(cx - w * 0.5F, cy - size * 0.52F), ink, label.data(), label.data() + label.size());
  };
  const float centreX = half.X + half.Width * 0.5F;
  if (alpha > 0.003F) {
    // The dark tinted panel: deep teal over a darker blue-green, a soft glow
    // behind the prompt breathing with it, the line between the halves.
    const float pulse = Join::Machine::Pulse(now);
    draw->AddRectFilledMultiColor(ImVec2(half.X, half.Y), ImVec2(half.X + half.Width, half.Y + half.Height),
                                  colour(16, 40, 46, alpha * 0.97F), colour(16, 40, 46, alpha * 0.97F),
                                  colour(6, 14, 20, alpha * 0.98F), colour(6, 14, 20, alpha * 0.98F));
    const ImVec2 glow(centreX, half.Y + half.Height * 0.5F);
    const float glowRadius = std::min(half.Width, half.Height) * (0.40F + 0.03F * pulse);
    for (int ring = 10; ring >= 1; --ring)
      draw->AddCircleFilled(glow, glowRadius * static_cast<float>(ring) / 10.0F,
                            colour(70, 150, 130, alpha * (0.022F + 0.012F * pulse)), 64);
    draw->AddLine(ImVec2(half.X + 1.0F, half.Y), ImVec2(half.X + 1.0F, half.Y + half.Height),
                  colour(150, 200, 185, alpha * 0.35F), 2.0F);
    const std::string &hint = splitSeats->Hint();
    const auto layout = Join::LayoutPanel(half, hint, width);
    text(layout.LabelSize, layout.LabelX, layout.LabelY, Join::kLabel, 170, 215, 195, alpha * 0.9F);
    if (phase == Join::Phase::Waiting) {
      const float prompt = alpha * (0.78F + 0.22F * pulse);
      text(layout.PromptSize, layout.PressX, layout.PromptY, Join::kPress, 255, 255, 255, prompt);
      button(layout.GlyphX, layout.GlyphY, layout.GlyphRadius * (1.0F + 0.05F * pulse), "A", prompt);
      text(layout.PromptSize, layout.JoinX, layout.PromptY, Join::kToJoin, 255, 255, 255, prompt);
      text(layout.HintSize, layout.HintX, layout.HintY, hint, 170, 190, 185, alpha * 0.75F);
    } else {
      const std::string_view line = phase == Join::Phase::Booting || phase == Join::Phase::Revealing
                                        ? Join::JoiningText(now)
                                        : std::string_view("See you!");
      // Centred on the full "Joining..." so the dots do not move the line.
      const float x = centreX - width(phase == Join::Phase::Booting || phase == Join::Phase::Revealing
                                          ? std::string_view("Joining...")
                                          : line,
                                      layout.PromptSize) *
                                    0.5F;
      text(layout.PromptSize, x, layout.PromptY, line, 255, 255, 255, alpha);
    }
  }
  if (phase != Join::Phase::Playing) return;
  // Over player 2's game: the leave hold's progress, or for a while after
  // the reveal how to leave.
  const std::string_view key = splitSeats->Settings().JoyCons ? "+" : "-";
  const float size = half.Height * 0.03F, radius = size * 0.6F, pad = size * 0.5F, gap = size * 0.3F;
  const bool leaving = leave > 0.0F;
  const float a = leaving ? 1.0F : leaveHint;
  // "(−) Leaving [bar]" while held, else "Hold (−) to leave".
  const std::string_view before = leaving ? std::string_view() : std::string_view("Hold");
  const std::string_view after = leaving ? std::string_view("Leaving") : std::string_view("to leave");
  const float beforeWidth = before.empty() ? 0.0F : width(before, size) + gap;
  const float afterWidth = width(after, size), barW = size * 4.0F;
  const float boxWidth = pad * 2.0F + beforeWidth + radius * 2.0F + gap + afterWidth + (leaving ? gap + barW : 0.0F);
  const float boxHeight = size * 1.7F;
  const float boxX = centreX - boxWidth * 0.5F, boxY = half.Y + half.Height * 0.86F;
  draw->AddRectFilled(ImVec2(boxX, boxY), ImVec2(boxX + boxWidth, boxY + boxHeight), colour(8, 18, 22, a * 0.72F),
                      boxHeight * 0.5F);
  const float cy = boxY + boxHeight * 0.5F;
  float x = boxX + pad;
  if (!before.empty()) text(size, x, cy - size * 0.55F, before, 255, 255, 255, a);
  x += beforeWidth;
  button(x + radius, cy, radius, key, a);
  x += radius * 2.0F + gap;
  text(size, x, cy - size * 0.55F, after, 255, 255, 255, a);
  if (leaving) {
    const float barX = x + afterWidth + gap, barH = size * 0.32F;
    draw->AddRectFilled(ImVec2(barX, cy - barH * 0.5F), ImVec2(barX + barW, cy + barH * 0.5F),
                        colour(255, 255, 255, 0.25F), barH * 0.5F);
    draw->AddRectFilled(ImVec2(barX, cy - barH * 0.5F), ImVec2(barX + barW * leave, cy + barH * 0.5F),
                        colour(120, 220, 190, 1.0F), barH * 0.5F);
  }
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
    const auto started = std::chrono::steady_clock::now();
    const size_t prepared = hud != nullptr ? hud->Prepared.size() : 0U;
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
    const auto replayStarted = std::chrono::steady_clock::now();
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
    const auto hudStarted = std::chrono::steady_clock::now();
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
    const auto finished = std::chrono::steady_clock::now();
    const auto nanoseconds = std::chrono::duration_cast<std::chrono::nanoseconds>(finished - started).count();
    splitViewStats.Nanoseconds.fetch_add(static_cast<uint64_t>(nanoseconds),
                                         std::memory_order_relaxed);
    renderFrameCpuMs += static_cast<double>(nanoseconds) / 1.0e6;
    // A slow one (player 1's render thread waited that long): where it went.
    if (nanoseconds >= 20'000'000 && splitViewStats.SlowPresents.fetch_add(1U, std::memory_order_relaxed) < 32U) {
      const auto ms = [](std::chrono::steady_clock::time_point from, std::chrono::steady_clock::time_point to) {
        return std::chrono::duration<double, std::milli>(to - from).count();
      };
      char text[192];
      std::snprintf(text, sizeof(text),
                    "splitscreen_probe: slow view present %.1f ms: stage %.1f (%zu textures), replay %.1f (%zu "
                    "frames), hud %.1f",
                    ms(started, finished), ms(started, replayStarted), prepared, ms(replayStarted, hudStarted),
                    closed.size(), ms(hudStarted, finished));
      WriteSplitScreenLine(text);
    }
  });
}

} // namespace Oot3dA32Window
