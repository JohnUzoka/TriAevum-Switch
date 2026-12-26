// Native A32 window session: split screen, slice 1 (config/split_screen
// mode=view). Player 1's picture fills the left half of the window and the
// second instance's (oot3d_native_guest_pica_view.h) the right half. fill=
// says how each picture fills its 640x720 half:
// - letterbox: fitted and centred, whole, with bars above and
//   below (player 1's widened 16:9 image at 640x360, instance 2's 5:3 image
//   at 640x384: its game has no widening hook, so its targets keep the 3DS
//   aspect);
// - tall (default): both games' top-screen targets take the half's 8:9
//   shape and both frustums get taller to match (Vert+: the 3DS's
//   horizontal view, more above and below; instance 2 gets player 1's
//   frustum hook with its own state); in the rooms modelled only inside the
//   3DS's view (kSplitScreenZoomScenes) a half is shown as zoom's, each half
//   following its own player's scene (SplitScreenFillFollower: player 1's
//   on the game thread from PublishNativeSceneView's scene id, player 2's
//   on its thread after each refresh), switched only at a scene load (the
//   picture black) through the next frame begin's regions;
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
// Drop-in (oot3d_split_screen_join.h): player 1 plays in full screen and
// nothing of split screen runs until another controller is connected; then
// a toast offers it the join, and its A splits the screen live (a short dip
// to black; at its darkest the frame begin places the halves, which rebuilds
// player 1's top-screen targets for the half's shape, SetPicaScanoutRegion)
// and boots instance 2 behind the panel over the right half; the panel
// fades out onto its title. Leaving (− held 2 s, the menu, drop-in turned
// off, the controller gone 10 s) covers the half again, stops instance 2's
// thread (which closes the instance itself), has the render thread forget
// its frames and release its HUD's textures, drops player 2 and ends the
// link, and the screen goes back to full through the same dip.
#include "oot3d_native_a32_window_session.h"

#include "fast/oot3d/debug_menu.h"
#include "fast/oot3d/ui_i18n.h"
#include "oot3d_game_log.h"
#include "oot3d_switch_performance.h"
#include "oot3d_top_screen_menu_cadence.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace Oot3dA32Window {

void NativeA32WindowSession::ApplySplitScreenRegions(uint32_t width, uint32_t height, bool halves,
                                                     std::array<Oot3dNativeGame::SplitScreenProbeOptions::Fill, 2> fills) {
  // A layout change's hitch: frame begin to begin over the frames after it
  // (the first includes the new targets' creation at their first draws).
  auto &timing = splitLayoutTiming;
  const auto begun = std::chrono::steady_clock::now();
  if (timing.FramesLeft != 0U) {
    const double ms = std::chrono::duration<double, std::milli>(begun - timing.LastBegin).count();
    if (timing.FramesLeft == kSplitLayoutFrames) timing.FirstFrameMs = ms;
    timing.LongestFrameMs = std::max(timing.LongestFrameMs, ms);
    if (--timing.FramesLeft == 0U) timing.Serial.fetch_add(1U, std::memory_order_release);
  }
  timing.LastBegin = begun;
  if (!halves && !splitRegionsSet) return;
  auto &api = *apiPointer;
  using Region = Fast::Renderer3ds::PicaRenderBackend::PicaScanoutRegion;
  bool placed = false;
  if (halves) {
    using SplitFill = Oot3dNativeGame::SplitScreenProbeOptions::Fill;
    const auto mode = [](SplitFill fill) {
      return fill == SplitFill::Tall ? Region::Fill::Tall : fill == SplitFill::Zoom ? Region::Fill::Crop : Region::Fill::Fit;
    };
    const uint32_t left = width / 2U;
    const Region playerOne{0U, 0U, left, height, true, mode(fills[0])};
    const Region playerTwo{left, 0U, width - left, height, false, mode(fills[1])};
    placed = api.SetPicaScanoutRegion(kVisualInterpolationRenderTargetNamespace, playerOne) &&
             api.SetPicaScanoutRegion(kReducedVisualRenderTargetNamespace, playerOne) &&
             api.SetPicaScanoutRegion(kSplitViewRenderTargetNamespace, playerTwo);
    static bool reported = false;
    if (!placed && !reported) {
      reported = true;
      Oot3dNativeGame::WriteGameLog(
          "splitscreen_probe: this renderer has no scanout regions; both pictures fill the window");
    }
  } else {
    // Full screen again: player 1's targets take the backend's widescreen.
    api.SetPicaScanoutRegion(kVisualInterpolationRenderTargetNamespace, std::nullopt);
    api.SetPicaScanoutRegion(kReducedVisualRenderTargetNamespace, std::nullopt);
    api.SetPicaScanoutRegion(kSplitViewRenderTargetNamespace, std::nullopt);
  }
  // A half's fill switched (its player's scene load) while split: timed as
  // a layout change.
  const bool fillSwitch = halves && splitRegionsSet && fills != splitRegionFills;
  if (halves != splitRegionsSet || fillSwitch) {
    timing.RebuildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
    timing.ToHalves = halves;
    timing.FillSwitch = fillSwitch;
    timing.FillsBefore = splitRegionFills;
    timing.Fills = fills;
    timing.LongestFrameMs = 0.0;
    timing.FirstFrameMs = 0.0;
    timing.FramesLeft = kSplitLayoutFrames;
  }
  splitRegionsSet = halves;
  splitRegionFills = fills;
  splitRegionsPlaced.store(placed, std::memory_order_relaxed);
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

float NativeA32WindowSession::SplitPreviewViewScale(bool onHalf,
                                                   Oot3dNativeGame::SplitScreenProbeOptions::Fill fill) const {
  // The pause page's item preview is a scene model: in tall and zoom the
  // scene fills the half (tall: the 3DS's 400 units across; zoom: its 240
  // rows down) while the pages fit the half's 16:9 width, so the preview is
  // drawn at the page's pixels a unit over the scene's.
  if (!SplitPagesOnHalf(onHalf)) return 1.0F;
  const float width = static_cast<float>(std::max<uint32_t>(1U, windowPointer->GetWidth() / 2U));
  const float height = static_cast<float>(std::max<uint32_t>(1U, windowPointer->GetHeight()));
  const float across = width / static_cast<float>(Fast::Oot3d::kNativeTopScreenLogicalWidth);
  const float down = height / static_cast<float>(Fast::Oot3d::kNativeTopScreenLogicalHeight);
  const float scene =
      fill == Oot3dNativeGame::SplitScreenProbeOptions::Fill::Zoom ? std::max(across, down) : std::min(across, down);
  const float previewScale = width / Fast::Oot3d::kSplitPauseCanvasUnits / scene;
  return previewScale;
}

void NativeA32WindowSession::UpdateSplitHudLayout() {
  if (!sariaInterface) return;
  const bool onHalf = splitRegionsPlaced.load(std::memory_order_relaxed);
  const auto fill = splitPlayerOneFill.Shown();
  if (onHalf == sariaHudOnHalf && fill == sariaHudFill) return;
  if (onHalf != sariaHudOnHalf) {
    sariaHudOnHalf = onHalf;
    sariaHud.SetLayout(SplitHudSariaLayout(onHalf));
    // The HUD pass's copy of the page title (at the HUD canvas's scale,
    // left of the half) stays hidden; the header's is drawn.
    sariaPause.SetSplitHalf(SplitPagesOnHalf(onHalf));
  }
  // Player 2's follow its scene on its thread (SplitScreenPlayerTwo).
  sariaHudFill = fill;
  sariaPause.SetPreviewViewScale(SplitPreviewViewScale(onHalf, fill));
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
  namespace Join = Oot3dNativeGame::SplitScreenJoin;
  nativeControlPollingState.PadOverride = nullptr;
  splitPlayerOnePad = {};
  splitPlayerOneRumble = Join::PadBit(1U);
  if (splitSeats == nullptr) return;
#if defined(__SWITCH__)
  // Player 1's controller when it is not controller 1 (the full controller
  // used on the title: Offer::PlayerOne), with the console's own controls,
  // from its npad. Else controller 1 a candidate (pad=1: once player 1 is in
  // gameplay), player 2's, not player 1's while another plays
  // (Offer::ControllerAway), theirs that just left with − still held, or a
  // lone Joy-Con: player 1 reads the console's own controls alone, not SDL's
  // pad 0 (controller 1 and the handheld together). Joy-Cons: player 1's own
  // npad from the start.
  std::uint8_t away = splitOffer.ControllerAway() | Join::PadBit(splitLeftPad.Number()) | splitLoneJoyCons;
  if (splitJoin.Current() != Join::Phase::Waiting) away |= Join::PadBit(splitPlayerTwoPad);
  const auto controls = Join::ResolvePlayerOneControls(splitOffer.PlayerOne(), away, splitHandheld);
  // Rumble follows the same choice (player 1's controller, never player 2's).
  splitPlayerOneRumble = Join::PlayerOneRumbleControllers(controls);
  if (!splitSeats->PlayerOneReadsNpad(controls)) return;
  splitPlayerOnePad = splitSeats->PlayerOnePad(controls.Controllers);
  nativeControlPollingState.PadOverride = &splitPlayerOnePad;
#endif
}

void NativeA32WindowSession::UpdateSplitScreenMenu() {
  if (splitSeats == nullptr) return;
  namespace Join = Oot3dNativeGame::SplitScreenJoin;
  // Player 1 on SDL (no npad): SDL's L3+R3 as before; on its own controller
  // (the pad override, UpdateSplitScreenPads), its chord. Player 2: its
  // chord while it plays.
  const bool playerOneNpad = nativeControlPollingState.PadOverride != nullptr;
  const bool oneChord = playerOneNpad && splitPlayerOnePad.Menu;
  const bool twoChord = splitJoin.Current() != Join::Phase::Waiting && splitPlayerTwoButtons.Pad.Menu;
  const bool wasOpen = Fast::Oot3d::DebugMenuOpen();
  const auto seatBefore = splitMenuOwner.Seat();
  if (splitMenuOwner.Step(wasOpen, oneChord, twoChord)) {
    Fast::Oot3d::ToggleDebugMenu();
    const auto by = wasOpen ? seatBefore : splitMenuOwner.Seat();
    // Opening the shared pause (a real player 2) stops the guest's DSP
    // straight away: flush the host audio then, so the held note dies in
    // clean silence instead of the stretcher looping it, the queue
    // draining and SDL's underrun re-prime clicking on resume.
    if (!wasOpen && SplitScreenMenuPauses() && hostAudioStream != nullptr) hostAudioStream->Flush();
    WriteSplitScreenLine(std::string("splitscreen_probe: settings menu ") + (wasOpen ? "closed" : "opened") +
                         " by player " + (by == Join::MenuSeat::PlayerTwo ? "2" : "1") +
                         "'s chord; the games " +
                         (Fast::Oot3d::DebugMenuOpen()
                              ? (SplitScreenMenuPauses() ? "pause" : "go on behind the menu")
                              : "go on"));
  }
  const auto seat = splitMenuOwner.Seat();
#if defined(__SWITCH__)
  nativeControlPollingState.SdlMenuCombo = !playerOneNpad && seat != Join::MenuSeat::PlayerTwo;
#endif
  // The seat's controller drives the menu (as SDL reports a pad).
  if (Fast::Oot3d::DebugMenuOpen() && seat != Join::MenuSeat::None) {
    const auto pad = Oot3dNativeGame::SplitScreenMenuPad(seat == Join::MenuSeat::PlayerOne ? splitPlayerOnePad
                                                                                          : splitPlayerTwoButtons.Pad);
    ThreeDsRecomp::Input::PhysicalInputState state;
    Oot3dNativeGame::SampleNativeSwitchPad(pad, state);
    const auto down = [](int16_t up) { return static_cast<int16_t>(-up); };
    Fast::Oot3d::DebugMenuPad().Publish(state.ControllerButtons,
                                        {pad.LeftX, down(pad.LeftY), pad.RightX, down(pad.RightY)});
  } else {
    Fast::Oot3d::DebugMenuPad().Clear();
  }
  // Both games stop while it is open; Exit game speaks for both players.
  if (splitScreenProbe != nullptr) splitScreenProbe->SetPaused(Fast::Oot3d::DebugMenuOpen());
  Fast::Oot3d::DebugMenuTwoPlayersFlag().store(splitScreenProbe != nullptr, std::memory_order_relaxed);
  // Panels with a setting per player (Tunic colours) show the seat's.
  Fast::Oot3d::DebugMenuPlayerTwoFlag().store(Fast::Oot3d::DebugMenuOpen() && seat == Join::MenuSeat::PlayerTwo,
                                              std::memory_order_relaxed);
}

bool NativeA32WindowSession::SplitScreenMenuPauses() const {
  // Only a real second player needs the shared pause: with the menu open
  // both games stop so neither runs on behind the one menu and the seat
  // owner's sticks drive the menu. A solo player (drop-in armed, nobody
  // joined - splitJoin Waiting) keeps the pre-split-screen behaviour: the
  // menu over the running game, whose audio never drains (the pause froze
  // the guest clock, the DSP produced nothing and the device underran:
  // the click on resume).
  namespace Join = Oot3dNativeGame::SplitScreenJoin;
  return splitSeats != nullptr && Fast::Oot3d::DebugMenuOpen() &&
         splitJoin.Current() != Join::Phase::Waiting;
}

double NativeA32WindowSession::SplitScreenSeconds() const {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - splitClockStart).count();
}

void NativeA32WindowSession::WriteSplitScreenLine(const std::string &text) {
  Oot3dNativeGame::WriteGameLog(text);
  OpenSplitLog();
  char head[32];
  std::snprintf(head, sizeof(head), "t=%.1f ", SplitScreenSeconds());
  splitLog->Push(head + text + '\n');
}

void NativeA32WindowSession::UpdateSplitScreenJoin(bool hostGuiVisible) {
  if (!splitDropIn) return;
  namespace Join = Oot3dNativeGame::SplitScreenJoin;
  const double now = SplitScreenSeconds();
  char text[224];
  // The last layout change's (or fill switch's) timing, once its frames
  // are over (render thread).
  const uint32_t timed = splitLayoutTiming.Serial.load(std::memory_order_acquire);
  if (timed != splitLayoutLogged) {
    splitLayoutLogged = timed;
    const auto &timing = splitLayoutTiming;
    std::string change;
    if (timing.FillSwitch) {
      for (std::size_t half = 0U; half < timing.Fills.size(); ++half) {
        if (timing.Fills[half] == timing.FillsBefore[half]) continue;
        if (!change.empty()) change += ", ";
        change.append(half == 0U ? "player 1's half " : "player 2's half ")
            .append(Oot3dNativeGame::SplitScreenFillName(timing.FillsBefore[half]))
            .append(" -> ")
            .append(Oot3dNativeGame::SplitScreenFillName(timing.Fills[half]));
      }
      change = "fill switch (" + change + ")";
    } else {
      change = timing.ToHalves ? "layout full screen -> halves" : "layout halves -> full screen";
    }
    std::snprintf(text, sizeof(text),
                  "splitscreen_probe: %s: targets dropped in %.2f ms at the frame begin; next frame "
                  "%.1f ms, longest of the next %u %.1f ms",
                  change.c_str(), timing.RebuildMs, timing.FirstFrameMs, kSplitLayoutFrames, timing.LongestFrameMs);
    WriteSplitScreenLine(text);
  }
  // Player 2's half's fill switches (its thread picks at its scene loads).
  if (splitPlayerTwo != nullptr) {
    using SplitFill = Oot3dNativeGame::SplitScreenProbeOptions::Fill;
    const auto switches = splitPlayerTwo->FillSwitchesSoFar();
    if (switches.Count != splitPlayerTwoFillsLogged) {
      splitPlayerTwoFillsLogged = switches.Count;
      const SplitFill shown = splitPlayerTwo->Zoomed() ? SplitFill::Zoom : splitFill;
      WriteSplitScreenLine(Oot3dNativeGame::SplitScreenFillSwitchLine(
          2U, switches.Scene, shown == SplitFill::Zoom ? splitFill : SplitFill::Zoom, shown, splitHalves));
    }
  }
  const bool on = splitJoinControl->DropIn.load(std::memory_order_acquire);
  const auto before = splitJoin.Current();
  const bool waiting = before == Join::Phase::Waiting;
  // Player 1 in gameplay, its scene changes included: their frames between
  // two scenes are not the title's (else every door took the offer back,
  // gave controller 1 to player 1 and let a press there make the waiting
  // controller player 1's).
  splitPlayerOneInGameplay = Oot3dNativeGame::StaysInNativeGameplay(
      splitPlayerOneInGameplay, Oot3dNativeGame::ReadNativeGuestView(processStorage->Memory()));
  if (!on && waiting) {
    // Off, nobody plays: no controller is read, nothing offered, the lone
    // Joy-Cons back to dual assignment; the layout back to full screen if a
    // leave just ended.
    splitLeftPad.Clear();
    splitPlayerTwoButtons = {};
    splitLoneJoyCons = 0U;
    if (splitSeats != nullptr) splitSeats->ReleaseJoyCons();
    if (splitOffer.Candidates() != 0U || splitOffer.ControllerAway() != 0U) {
      splitOffer.Clear();
      WriteSplitScreenLine("splitscreen_probe: drop-in off: nothing offered");
    }
    splitHalves = splitDip.Step(now, false);
    return;
  }
  if (splitSeats == nullptr) {
    SplitScreenSeats::Config seats;
    seats.JoyCons = splitOptions.Holding == Oot3dNativeGame::SplitScreenProbeOptions::Controllers::JoyCons;
    seats.JoyConTest = splitOptions.JoyConTest;
    seats.Log = [this](const std::string &line) { WriteSplitScreenLine(line); };
    splitSeats = std::make_unique<SplitScreenSeats>(seats);
  }
  // While nobody plays: every candidate's buttons (their join buttons),
  // controller 1's while it may still be player 1's and the one that just
  // left; then player 2's controller alone (the others are ignored).
  const bool inGameplay = waiting && splitPlayerOneInGameplay;
  const auto pads = splitSeats->Poll(now,
                                     waiting ? splitOffer.Watched(inGameplay) | Join::PadBit(splitLeftPad.Number())
                                             : Join::PadBit(splitPlayerTwoPad),
                                     waiting);
  splitHandheld = pads.Handheld;
  splitLoneJoyCons = pads.Lone;
  // Player 2's controller this frame (its pad sample, shift layer and menu
  // chord), nothing while nobody plays.
  splitPlayerTwoButtons = waiting ? SplitScreenSeats::Buttons{} : splitSeats->Read(splitPlayerTwoPad);
  // While the settings menu is open its A and − are the menu's.
  const bool menu = hostGuiVisible || Fast::Oot3d::DebugMenuOpen();
  std::uint8_t candidates = 0U;
  uint32_t joining = 0U;
  if (waiting) {
    splitLeftPad.Step(pads);
    const std::uint8_t previous = splitOffer.Candidates();
    candidates = splitOffer.Step(now, pads, inGameplay);
    if (candidates != previous) {
      std::string numbers;
      for (uint32_t number = 1U; number <= 8U; ++number)
        if (candidates & Join::PadBit(number)) numbers += (numbers.empty() ? "" : ", ") + std::to_string(number);
      if (candidates != 0U)
        std::snprintf(text, sizeof(text), "splitscreen_probe: drop-in: controllers %s may join (toast)%s",
                      numbers.c_str(),
                      (candidates & Join::PadBit(1U)) && pads.Handheld ? "; player 1 reads the handheld alone" : "");
      else
        std::snprintf(text, sizeof(text), "splitscreen_probe: drop-in: no controller may join");
      WriteSplitScreenLine(text);
    }
    // The first candidate whose join button is freshly pressed.
    std::uint8_t joinHeld = 0U;
    for (uint32_t number = 1U; number <= 8U; ++number)
      if ((candidates & Join::PadBit(number)) && splitSeats->Read(number).Join) joinHeld |= Join::PadBit(number);
    joining = splitOffer.Joining(candidates != 0U && !menu, joinHeld);
  }
  Join::Input in;
  in.Now = now;
  in.Ready = candidates != 0U && !menu;
  in.JoinHeld = joining != 0U;
  in.LeaveHeld = !waiting && !menu && splitSeats->Read(splitPlayerTwoPad).Leave;
  in.Disconnected = !waiting && !(pads.Connected & Join::PadBit(splitPlayerTwoPad));
  in.Off = !on;
  in.MenuLeave = splitJoinControl->LeaveRequested.exchange(false, std::memory_order_acq_rel);
  // Active-save joins must stay covered even past the generic reveal timeout.
  // Their title and file menu are loading steps, not choices for the player.
  in.Shown = splitScreenProbe != nullptr &&
             (splitOptions.PlayerTwoFile == 0U || splitScreenProbe->InScene()) &&
             splitReveal.Ready(in.Now, splitViewStats.Frames.load(std::memory_order_relaxed) > splitViewFramesAtJoin,
                               splitScreenProbe->InScene(),
                               splitViewStats.TexturesSettled.load(std::memory_order_relaxed));
  in.Stopped = splitScreenProbe != nullptr && splitScreenProbe->Finished();
  if (before == Join::Phase::Closing) in.Released = AdvanceSplitScreenClose();
  if (!waiting && in.Disconnected != splitPlayerTwoGone) {
    splitPlayerTwoGone = in.Disconnected;
    std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: controller %u %s", splitJoin.Joins(),
                  splitPlayerTwoPad,
                  in.Disconnected ? "disconnected; player 2 leaves in 10 s unless it comes back" : "back");
    WriteSplitScreenLine(text);
  }
  const auto action = splitJoin.Step(in);
  const auto after = splitJoin.Current();
  splitJoinControl->Current.store(after, std::memory_order_release);
  // Performance mode's High clocks from the join until player 2 has left,
  // handheld only (oot3d_switch_performance.h SplitScreenClocks).
  Oot3dNativeGame::UpdateSplitScreenClocks(after != Join::Phase::Waiting);
  if (action == Join::Action::Boot) {
    // Player 2 plays with the controller that pressed its join button, on
    // the file the menu says now; the other candidates are ignored until
    // they leave.
    splitPlayerTwoPad = joining;
    splitPlayerTwoGone = false;
    splitOffer.Joined(joining);
    splitOptions.Pad = joining;
    splitOptions.PlayerTwoFile = splitJoinControl->PlayerTwoFile.load(std::memory_order_acquire);
    splitJoinStartedAt = in.Now;
    // The steady clock too: logs/spikes.txt's t= (player 1's frames around the join).
    std::snprintf(text, sizeof(text),
                  "splitscreen_probe: join %u: controller %u pressed A; the screen splits (clock %.3f)",
                  splitJoin.Joins(), joining,
                  std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
    WriteSplitScreenLine(text);
    BootSplitScreenPlayerTwo();
  } else if (action == Join::Action::Close) {
    std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: instance 2 closing%s", splitJoin.Joins(),
                  in.Stopped ? " (its thread stopped)" : "");
    WriteSplitScreenLine(text);
    if (splitScreenProbe != nullptr) splitScreenProbe->RequestStop();
  }
  if (after != before) {
    static constexpr const char *kReasons[] = {"", "held - 2 s", "menu", "controller disconnected 10 s",
                                               "drop-in turned off", "its thread stopped"};
    if (after == Join::Phase::Revealing) {
      std::snprintf(text, sizeof(text),
                    "splitscreen_probe: join %u: its scene %.2f s after A; the panel fades out (draws that waited "
                    "for their textures behind it: %llu)",
                    splitJoin.Joins(), in.Now - splitJoinStartedAt,
                    static_cast<unsigned long long>(splitViewStats.DeferredDraws.load(std::memory_order_relaxed) -
                                                    splitViewDeferredAtJoin));
      WriteSplitScreenLine(text);
    } else if (after == Join::Phase::Playing) {
      std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: player 2 plays", splitJoin.Joins());
      WriteSplitScreenLine(text);
    } else if (after == Join::Phase::Covering || (after == Join::Phase::Closing && before == Join::Phase::Booting)) {
      std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: player 2 leaves (%s)", splitJoin.Joins(),
                    kReasons[static_cast<size_t>(splitJoin.Reason())]);
      WriteSplitScreenLine(text);
      // Its gyro sensor stops with its rumble (the panel covers its game).
      if (splitPlayerTwo != nullptr) splitPlayerTwo->Leaving();
    } else if (after == Join::Phase::Waiting) {
      splitLeftPad.Left(splitPlayerTwoPad);
      splitPlayerTwoPad = 0U;
      std::snprintf(text, sizeof(text), "splitscreen_probe: join %u: closed; back to full screen", splitJoin.Joins());
      WriteSplitScreenLine(text);
    }
  }
  splitHalves = splitDip.Step(now, splitJoin.Halves());
}

void NativeA32WindowSession::UpdateSplitLockThirty() {
  // Player 2 in: drop-in from the join until the closing is done (as the
  // clocks, UpdateSplitScreenClocks); headless and scripted input while its
  // instance runs.
  const bool playerTwo = splitDropIn ? splitJoin.Current() != Oot3dNativeGame::SplitScreenJoin::Phase::Waiting
                                     : splitScreenProbe != nullptr;
  const bool joined = playerTwo != splitLockPlayerTwo;
  splitLockPlayerTwo = playerTwo;
  const bool lock = playerTwo && splitJoinControl->LockThirty.load(std::memory_order_acquire);
  if (lock == splitLockThirty) return;
  // EffectiveFrameRateMode presents 30 from the next frame boundary (RunFrame),
  // the player's own choice again once it ends; neither is written.
  splitLockThirty = lock;
  if (lock) {
    WriteSplitScreenLine(joined ? "split lock30: on (player 2 joined)" : "split lock30: on (turned on in the menu)");
    return;
  }
  WriteSplitScreenLine("split lock30: off, back to " +
                       Oot3dNativeGame::SplitLockThirtyModeName(ChosenFrameRateMode(),
                                                                interpolationPacingOptions.Fps60Mode.Mode) +
                       (joined ? " (player 2 left)" : " (turned off in the menu)"));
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
      ForgetSplitViewPairs();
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
  if (!splitDropIn) return;
  namespace Join = Oot3dNativeGame::SplitScreenJoin;
  using Fast::Oot3d::UiI18n::Tr;
  using Fast::Oot3d::UiI18n::TrFormat;
  const double now = SplitScreenSeconds();
  const bool placed = splitRegionsPlaced.load(std::memory_order_relaxed);
  const auto phase = splitJoin.Current();
  const float dip = splitDip.Alpha(now);
  // The toast over the full screen, not over the settings menu.
  const float toast = placed || Fast::Oot3d::DebugMenuOpen() ? 0.0F : splitOffer.ToastAlpha(now);
  const float alpha = placed ? splitJoin.PanelAlpha(now) : 0.0F;
  const float leave = placed ? splitJoin.LeaveProgress(now) : 0.0F;
  const float leaveHint = placed ? splitJoin.LeaveHintAlpha(now) : 0.0F;
  const bool joined = phase == Join::Phase::Booting || phase == Join::Phase::Revealing || phase == Join::Phase::Playing;
  const double gone = placed && joined ? splitJoin.DisconnectedFor(now) : 0.0;
  if (dip <= 0.003F && toast <= 0.003F && alpha <= 0.003F && leave <= 0.0F && leaveHint <= 0.0F && gone <= 0.0)
    return;
  const ImGuiViewport *viewport = ImGui::GetMainViewport();
  // Under the settings menu's windows, over the pictures.
  ImDrawList *draw = ImGui::GetBackgroundDrawList(const_cast<ImGuiViewport *>(viewport));
  ImFont *font = ImGui::GetFont();
  const float left = std::floor(viewport->Size.x * 0.5F);
  const Join::Rect half{viewport->Pos.x + left, viewport->Pos.y, viewport->Size.x - left, viewport->Size.y};
  const auto colour = [](int r, int g, int b, float a) {
    return IM_COL32(r, g, b, static_cast<int>(std::lround(std::clamp(a, 0.0F, 1.0F) * 255.0F)));
  };
  const std::string_view labelText = Tr(Join::kLabel.data());
  const std::string_view pressText = Tr(Join::kPress.data());
  const std::string_view toJoinText = Tr(Join::kToJoin.data());
  const std::string_view toastLabelText = Tr(Join::kToastLabel.data());
  const std::string_view toastPressText = Tr(Join::kToastPress.data());
  const auto width = [&](std::string_view s, float size) {
    if (s == Join::kLabel) s = labelText;
    else if (s == Join::kPress) s = pressText;
    else if (s == Join::kToJoin) s = toJoinText;
    else if (s == Join::kToastLabel) s = toastLabelText;
    else if (s == Join::kToastPress) s = toastPressText;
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
  if (toast > 0.003F) {
    // "Player 2: press (A) to join" in a dark pill at the bottom, centred.
    const Join::Rect window{viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y};
    const auto t = Join::LayoutToast(window, width);
    const ImVec2 from(t.Box.X, t.Box.Y), to(t.Box.X + t.Box.Width, t.Box.Y + t.Box.Height);
    const float rounding = t.Box.Height * 0.5F;
    draw->AddRectFilled(from, to, colour(8, 18, 22, toast * 0.8F), rounding);
    draw->AddRect(from, to, colour(150, 200, 185, toast * 0.45F), rounding, 0, 1.5F);
    text(t.TextSize, t.LabelX, t.TextY, toastLabelText, 170, 215, 195, toast);
    text(t.TextSize, t.PressX, t.TextY, toastPressText, 255, 255, 255, toast);
    if (splitSeats != nullptr && splitSeats->ReadSideways(splitOffer.Shown())) {
      // A sideways Joy-Con joins with its button at the right
      // (kSplitScreenJoinFace): its four buttons as a diamond on the light
      // face, that one filled (as the Switch pictures a sideways Joy-Con's).
      const float cx = t.GlyphX, cy = t.GlyphY, radius = t.GlyphRadius;
      draw->AddCircleFilled(ImVec2(cx + radius * 0.08F, cy + radius * 0.08F), radius, colour(0, 0, 0, toast * 0.55F),
                            40);
      draw->AddCircleFilled(ImVec2(cx, cy), radius, colour(236, 236, 236, toast), 40);
      const ImU32 ink = colour(40, 40, 40, toast);
      const float spread = radius * 0.5F, dot = radius * 0.2F;
      // Left, top, right, bottom (NativeSidewaysFace's order).
      constexpr std::array<std::array<float, 2>, 4> kAt{{{-1.0F, 0.0F}, {0.0F, -1.0F}, {1.0F, 0.0F}, {0.0F, 1.0F}}};
      for (std::size_t at = 0U; at < kAt.size(); ++at) {
        const ImVec2 centre(cx + kAt[at][0] * spread, cy + kAt[at][1] * spread);
        if (at == static_cast<std::size_t>(Oot3dNativeGame::kSplitScreenJoinFace))
          draw->AddCircleFilled(centre, dot * 1.15F, ink, 16);
        else
          draw->AddCircle(centre, dot, ink, 16, std::max(1.0F, radius * 0.07F));
      }
    } else {
      button(t.GlyphX, t.GlyphY, t.GlyphRadius, "A", toast);
    }
    text(t.TextSize, t.JoinX, t.TextY, toJoinText, 255, 255, 255, toast);
  }
  const float centreX = half.X + half.Width * 0.5F;
  if (alpha > 0.003F) {
    // The dark tinted panel: deep teal over a darker blue-green, a soft glow
    // behind the line breathing, the line between the halves.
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
    const bool joining = phase == Join::Phase::Booting || phase == Join::Phase::Revealing;
    const std::string hint = joining && splitSeats != nullptr ? splitSeats->Name(splitPlayerTwoPad) : std::string();
    const auto layout = Join::LayoutPanel(half, hint, width);
    text(layout.LabelSize, layout.LabelX, layout.LabelY, labelText, 170, 215, 195, alpha * 0.9F);
    // "Joining..." centred on its whole width so the dots do not move it;
    // "See you!" while leaving. The English model and its dots stay in
    // JoiningText (tested); only the drawn text is translated.
    const std::string_view joiningFull = Tr("Joining...");
    const auto dots = static_cast<std::size_t>(std::fmod(std::max(now, 0.0) * 2.5, 3.0)) + 1U;
    const std::string_view joiningLine =
        joiningFull.size() >= 3U ? joiningFull.substr(0, joiningFull.size() - 3U + dots) : joiningFull;
    const std::string_view line = joining ? joiningLine : std::string_view(Tr("See you!"));
    const float x = centreX - width(joining ? joiningFull : line, layout.PromptSize) * 0.5F;
    text(layout.PromptSize, x, layout.PromptY, line, 255, 255, 255, alpha);
    if (!hint.empty()) text(layout.HintSize, layout.HintX, layout.HintY, hint, 170, 190, 185, alpha * 0.75F);
  }
  if (gone > 0.0) {
    // Player 2's controller gone: their game goes on with nothing held;
    // the half dimmed with the countdown to the leave.
    const float a = static_cast<float>(std::clamp(gone / 0.3, 0.0, 1.0));
    draw->AddRectFilled(ImVec2(half.X, half.Y), ImVec2(half.X + half.Width, half.Y + half.Height),
                        colour(4, 10, 14, a * 0.6F));
    const float size = half.Height * 0.04F, small = size * 0.62F;
    const std::string countdown = TrFormat("Reconnect it, or player 2 leaves in %d s",
                                           static_cast<int>(std::ceil(std::max(0.0, Join::kDisconnectLeaveSeconds - gone))));
    const std::string_view title = Tr("Controller disconnected");
    const float boxWidth = std::max(width(title, size), width(countdown, small)) + size * 2.0F;
    const float boxHeight = size * 3.4F;
    const float boxX = centreX - boxWidth * 0.5F, boxY = half.Y + (half.Height - boxHeight) * 0.5F;
    draw->AddRectFilled(ImVec2(boxX, boxY), ImVec2(boxX + boxWidth, boxY + boxHeight), colour(8, 18, 22, a * 0.85F),
                        size * 0.6F);
    text(size, centreX - width(title, size) * 0.5F, boxY + size * 0.6F, title, 255, 255, 255, a);
    text(small, centreX - width(countdown, small) * 0.5F, boxY + size * 2.0F, countdown, 170, 215, 195, a);
  }
  if (phase == Join::Phase::Playing && (leave > 0.0F || leaveHint > 0.0F)) {
    // Over player 2's game: the leave hold's progress, or for a while after
    // the reveal how to leave.
    // A lone Joy-Con's own button by its side: the right one's +, else −.
    const std::string_view key = splitSeats != nullptr ? splitSeats->LeaveKey(splitPlayerTwoPad) : "-";
    const float size = half.Height * 0.03F, radius = size * 0.6F, pad = size * 0.5F, gap = size * 0.3F;
    const bool leaving = leave > 0.0F;
    const float a = leaving ? 1.0F : leaveHint;
    // "(−) Leaving [bar]" while held, else "Hold (−) to leave".
    const std::string_view before = leaving ? std::string_view() : std::string_view(Tr("Hold"));
    const std::string_view after = leaving ? std::string_view(Tr("Leaving")) : std::string_view(Tr("to leave"));
    const float beforeWidth = before.empty() ? 0.0F : width(before, size) + gap;
    const float afterWidth = width(after, size), barW = size * 4.0F;
    const float boxWidth =
        pad * 2.0F + beforeWidth + radius * 2.0F + gap + afterWidth + (leaving ? gap + barW : 0.0F);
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
  // The layout change's dip, over everything above.
  if (dip > 0.003F)
    draw->AddRectFilled(viewport->Pos, ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y),
                        colour(0, 0, 0, dip));
}

void NativeA32WindowSession::DrawSplitScreenShiftHints() {
  if (splitSeats == nullptr || Fast::Oot3d::DebugMenuOpen()) return;
  const bool playerOne = nativeControlPollingState.PadOverride != nullptr && splitPlayerOnePad.Shift;
  const bool playerTwo = splitPlayerTwoButtons.Pad.Shift && splitScreenProbe != nullptr &&
                         splitJoin.Current() == Oot3dNativeGame::SplitScreenJoin::Phase::Playing;
  if (!playerOne && !playerTwo) return;
  const ImGuiViewport *viewport = ImGui::GetMainViewport();
  // Under the settings menu's windows, over both pictures.
  ImDrawList *draw = ImGui::GetBackgroundDrawList(const_cast<ImGuiViewport *>(viewport));
  ImFont *font = ImGui::GetFont();
  const bool halves = splitRegionsPlaced.load(std::memory_order_relaxed);
  const float left = halves ? std::floor(viewport->Size.x * 0.5F) : viewport->Size.x;
  const auto colour = [](int r, int g, int b, int a) { return IM_COL32(r, g, b, a); };
  // A pill under that half's item buttons (the HUD's top-right corner), for
  // the shift layer's buttons the HUD did not show their actions on
  // (TopScreenShiftFace; the HUD hidden: all six): where each sits on the
  // Joy-Con (a diamond of four, that one lit; SL/SR: the rail, that end lit)
  // and what it does: item I, item II, the Ocarina, View, the D-pad's left
  // and right.
  const auto hint = [&](float halfX, float halfWidth, std::uint8_t turned) {
    constexpr std::array<std::uint8_t, 6> kFaces{
        Oot3dNativeGame::kTopScreenShiftFaceY,  Oot3dNativeGame::kTopScreenShiftFaceX,
        Oot3dNativeGame::kTopScreenShiftFaceA,  Oot3dNativeGame::kTopScreenShiftFaceB,
        Oot3dNativeGame::kTopScreenShiftFaceSl, Oot3dNativeGame::kTopScreenShiftFaceSr};
    std::size_t shown = 0U;
    for (const auto face : kFaces) shown += (turned & face) == 0U ? 1U : 0U;
    if (shown == 0U) return;
    const float size = viewport->Size.y * 0.034F;
    const float cell = size * 2.3F, pad = size * 0.45F;
    const float width = pad * 2.0F + cell * static_cast<float>(shown), height = size * 1.5F;
    const float x0 = halfX + halfWidth - width - halfWidth * 0.03F;
    const float y0 = viewport->Pos.y + viewport->Size.y * 0.30F;
    draw->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + width, y0 + height), colour(8, 18, 22, 190), height * 0.5F);
    const float cy = y0 + height * 0.5F;
    // Left (Y), top (X), right (A), bottom (B), as the D-pad's offsets.
    constexpr std::array<std::array<float, 2>, 4> kAt{{{-1.0F, 0.0F}, {0.0F, -1.0F}, {1.0F, 0.0F}, {0.0F, 1.0F}}};
    std::size_t slot = 0U;
    for (std::size_t entry = 0U; entry < kFaces.size(); ++entry) {
      if ((turned & kFaces[entry]) != 0U) continue;
      const float cellX = x0 + pad + cell * static_cast<float>(slot++);
      const float dx = cellX + size * 0.45F, dot = size * 0.13F, spread = size * 0.27F;
      if (entry < kAt.size()) {
        // The diamond.
        for (std::size_t at = 0U; at < kAt.size(); ++at) {
          const ImVec2 centre(dx + kAt[at][0] * spread, cy + kAt[at][1] * spread);
          if (at == entry) {
            draw->AddCircleFilled(centre, dot * 1.25F, colour(255, 255, 255, 255), 12);
          } else {
            draw->AddCircle(centre, dot, colour(200, 210, 205, 150), 12, std::max(1.0F, size * 0.04F));
          }
        }
      } else {
        // The rail (the Joy-Con's top, held sideways), SL's or SR's end lit.
        const float half = spread * 1.3F, thick = dot * 1.4F;
        draw->AddRect(ImVec2(dx - half, cy - thick), ImVec2(dx + half, cy + thick), colour(200, 210, 205, 150),
                      thick, 0, std::max(1.0F, size * 0.04F));
        const float from = entry == 4U ? dx - half : dx;
        draw->AddRectFilled(ImVec2(from, cy - thick), ImVec2(from + half, cy + thick), colour(255, 255, 255, 255),
                            thick);
      }
      const ImVec2 icon(cellX + size * 1.45F, cy);
      const float r = size * 0.48F;
      if (entry < 2U) {
        // Item I / II: the HUD's round item button with its numeral.
        draw->AddCircleFilled(icon, r, colour(30, 60, 70, 235), 24);
        draw->AddCircle(icon, r, colour(240, 210, 90, 255), 24, std::max(1.5F, size * 0.08F));
        const char *label = entry == 0U ? "I" : "II";
        const float textSize = size * 0.72F;
        const float w = font->CalcTextSizeA(textSize, FLT_MAX, 0.0F, label).x;
        draw->AddText(font, textSize, ImVec2(icon.x - w * 0.5F, icon.y - textSize * 0.52F),
                      colour(255, 245, 210, 255), label);
      } else if (entry == 2U) {
        // The Ocarina: a round blue body, its mouthpiece and two holes.
        draw->AddCircleFilled(ImVec2(icon.x - r * 0.1F, icon.y + r * 0.1F), r * 0.72F, colour(80, 150, 235, 255),
                              24);
        draw->AddRectFilled(ImVec2(icon.x + r * 0.35F, icon.y - r * 0.75F), ImVec2(icon.x + r * 0.75F, icon.y - r * 0.15F),
                            colour(80, 150, 235, 255), r * 0.12F);
        draw->AddCircleFilled(ImVec2(icon.x - r * 0.35F, icon.y + r * 0.05F), r * 0.12F, colour(20, 40, 80, 255), 10);
        draw->AddCircleFilled(ImVec2(icon.x + r * 0.05F, icon.y + r * 0.35F), r * 0.12F, colour(20, 40, 80, 255), 10);
      } else if (entry == 3U) {
        // View: an eye.
        const float thick = std::max(1.5F, size * 0.08F);
        constexpr float kPi = 3.14159265F;
        draw->PathArcTo(ImVec2(icon.x, icon.y + r * 0.9F), r * 1.3F, kPi * 1.22F, kPi * 1.78F, 16);
        draw->PathStroke(colour(235, 235, 235, 255), 0, thick);
        draw->PathArcTo(ImVec2(icon.x, icon.y - r * 0.9F), r * 1.3F, kPi * 0.22F, kPi * 0.78F, 16);
        draw->PathStroke(colour(235, 235, 235, 255), 0, thick);
        draw->AddCircleFilled(icon, r * 0.32F, colour(235, 235, 235, 255), 16);
      } else {
        // The D-pad's left or right: a cross, that arm lit.
        const float arm = r * 0.6F;
        const ImU32 dim = colour(150, 160, 155, 200), lit = colour(255, 255, 255, 255);
        draw->AddRectFilled(ImVec2(icon.x - arm * 0.5F, icon.y - arm * 1.5F),
                            ImVec2(icon.x + arm * 0.5F, icon.y + arm * 1.5F), dim);
        draw->AddRectFilled(ImVec2(icon.x - arm * 1.5F, icon.y - arm * 0.5F),
                            ImVec2(icon.x + arm * 1.5F, icon.y + arm * 0.5F), dim);
        const float armX = entry == 4U ? icon.x - arm * 1.5F : icon.x + arm * 0.5F;
        draw->AddRectFilled(ImVec2(armX, icon.y - arm * 0.5F), ImVec2(armX + arm, icon.y + arm * 0.5F), lit);
      }
    }
  };
  if (playerOne)
    hint(viewport->Pos.x, left, uiLifecycleBridgeStorage.has_value() ? uiLifecycleBridgeStorage->ShiftFacesShown() : 0U);
  if (playerTwo && halves)
    hint(viewport->Pos.x + left, viewport->Size.x - left, splitPlayerTwo != nullptr ? splitPlayerTwo->ShiftFacesShown() : 0U);
}

void NativeA32WindowSession::PresentSplitView() {
  namespace Join = Oot3dNativeGame::SplitScreenJoin;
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
  // Its pause page up: its in-between frames show the step image, as player
  // 1's menu at 60 FPS (oot3d_top_screen_menu_cadence.h).
  const bool menuHold =
      splitPlayerTwo != nullptr &&
      Oot3dNativeGame::HoldTopScreenMenuInBetween(
          {.TopScreenProfile = launch.UiProfile == Oot3dNativeGame::Oot3dUiProfile::TopScreen,
           .Interpolation = guestInterpolationEnabled,
           .MenuInterpolation = interpolationPacingOptions.MenuInterpolation,
           .PausePageActive = splitPlayerTwo->PausePageUp()});
  renderStream.Submit([&, frames, hud, gameplayCanvas, left, width, height, menuHold,
                       serial = presentationFrameCount] {
    if (renderStream.ShutdownRequested()) return;
    const auto started = std::chrono::steady_clock::now();
    const size_t prepared = hud != nullptr ? hud->Prepared.size() : 0U;
    if (hud != nullptr) {
      // Its textures are staged whether or not this frame draws (each is
      // prepared once); those prepared ahead are made now in a frame.
      hud->Renderer->Stage(std::move(hud->Prepared));
      if (rendererFrameSkipped)
        hud->Renderer->Stage(std::move(hud->Ahead));
      else
        hud->Renderer->Upload(std::move(hud->Ahead));
      if (hud->Gameplay.has_value()) {
        splitHudGameplay = std::move(*hud->Gameplay);
        splitHudGameplayCanvas = gameplayCanvas;
      }
      if (hud->Ocarina.has_value()) splitHudOcarina = std::move(*hud->Ocarina);
    }
    // Not before the halves are set (a join's dip places them first): its
    // scanout would fill the whole window over player 1.
    if (rendererFrameSkipped || !splitRegionsSet) return;
    const auto replayStarted = std::chrono::steady_clock::now();
    auto &api = *apiPointer;
    // Where a slow replay goes: the scheduler's parts and the backend's
    // (only player 2's draws are timed).
    if (!splitViewScheduler.Timings().Enabled) splitViewScheduler.SetTimingEnabled(true);
    const auto schedulerBefore = splitViewScheduler.Timings();
    (void)api.TakeNativePicaDrawTimes();
    api.SetNativePicaDrawTiming(true);
    // Its pack images are not listed for player 1's scene (the texture
    // pack's scene lists follow player 1; its scene may be another).
    api.SetNativePicaSceneListing(false);
    // Its half still covered at a join: its new textures spread over a few
    // presents (each made with the fallback until its turn, behind the
    // panel), not all in one of player 1's frames.
    const bool covered = splitJoinControl->Current.load(std::memory_order_acquire) == Join::Phase::Booting;
    if (covered)
      api.SetNativePicaNewTextureCap(Join::kCoveredNewTexturesPerPresent, Join::kCoveredNewTextureNanoseconds);
    splitViewScheduler.BeginPresentation(serial);
    auto &closed = frames->Closed;
    if (!closed.empty()) splitViewCopyReferences = std::move(frames->CopyReferences);
    std::string error;
    bool executed = true;
    // fps60 (player 1's in-between frames, x2): its frames in the delayed
    // presentation (oot3d_split_view_cadence.h), which keeps the newest pair.
    const bool delayed = visualInterpolationEnabled && visualSampleCadence.FixedSampleMultiplier() == 2U;
    // config/offload_split: the plans of the frames drawn, taken from player
    // 2's plan worker (core 2) or built here where it has not reached them.
    for (size_t index = delayed && closed.size() > 2U ? closed.size() - 2U : 0U;
         executed && index < closed.size(); ++index)
      executed = Oot3dNativeGame::ResolveOot3dPicaDeferredVisualFrame(closed[index], &error);
    if (executed && delayed) {
      executed = PresentSplitViewDelayed(closed, menuHold, &error);
    } else if (executed) {
      if (splitViewLatest.has_value()) ForgetSplitViewPairs();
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
    }
    if (!executed) {
      // Player 1 goes on: the view starts over at its next frame (after a
      // renderer reset its snapshot is gone, for instance).
      if (splitViewStats.Failures.fetch_add(1U, std::memory_order_relaxed) < 8U)
        Oot3dNativeGame::WriteGameLog("splitscreen_probe: view replay failed: " + error);
      splitViewScheduler.Reset();
      splitViewShown.reset();
      ForgetSplitViewPairs();
    }
    if (covered) api.SetNativePicaNewTextureCap(UINT32_MAX, UINT64_MAX);
    api.SetNativePicaDrawTiming(false);
    api.SetNativePicaSceneListing(true);
    const auto backend = api.TakeNativePicaDrawTimes();
    if (executed && !closed.empty()) {
      splitViewStats.TexturesSettled.store(backend.TexturesDeferred == 0U, std::memory_order_relaxed);
      splitViewStats.DeferredDraws.fetch_add(backend.TexturesDeferred, std::memory_order_relaxed);
    }
    const auto &scheduler = splitViewScheduler.Timings();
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
    // While covered, one that made or left textures too (the cap's spread).
    const bool slow = nanoseconds >= 20'000'000;
    const bool coveredWork =
        covered && backend.TexturesCreated + backend.PackUploads + backend.TexturesDeferred != 0U;
    if ((slow && splitViewStats.SlowPresents.fetch_add(1U, std::memory_order_relaxed) < 32U) ||
        (!slow && coveredWork && splitViewStats.CoveredPresentLines.fetch_add(1U, std::memory_order_relaxed) < 64U)) {
      const auto ms = [](std::chrono::steady_clock::time_point from, std::chrono::steady_clock::time_point to) {
        return std::chrono::duration<double, std::milli>(to - from).count();
      };
      const auto part = [](double after, double before) { return (after - before) * 1000.0; };
      const auto nsMs = [](uint64_t ns) { return static_cast<double>(ns) / 1.0e6; };
      char text[1024];
      std::snprintf(
          text, sizeof(text),
          "splitscreen_probe: %s view present %.1f ms: stage %.1f (%zu textures), replay %.1f (%zu frames: "
          "validate %.1f, prepare %.1f, uniforms %.1f, views %.1f, backend %.1f, transfers %.1f, existing %.1f; "
          "%llu draws: frame %.1f, target %.1f, overlay %.1f, program %.1f, prepare %.1f, record %.1f, "
          "transfers %.1f; made: targets %llu, displays %llu, stages %llu, textures %llu (predecoded %llu, "
          "decoded %llu in %.1f ms (content on the GPU under another key %llu), reused %llu, pack %llu; left "
          "for later %llu), memory blocks %llu in %.1f ms), hud %.1f",
          slow ? "slow" : "covered", ms(started, finished), ms(started, replayStarted), prepared,
          ms(replayStarted, hudStarted), closed.size(),
          part(scheduler.ValidationSeconds, schedulerBefore.ValidationSeconds),
          part(scheduler.DrawPreparationSeconds, schedulerBefore.DrawPreparationSeconds),
          part(scheduler.DrawUniformPackingSeconds, schedulerBefore.DrawUniformPackingSeconds),
          part(scheduler.DrawViewConstructionSeconds, schedulerBefore.DrawViewConstructionSeconds),
          part(scheduler.DrawBackendSubmissionSeconds, schedulerBefore.DrawBackendSubmissionSeconds),
          part(scheduler.SnapshotTransferSeconds + scheduler.PresentTransferSeconds + scheduler.MemoryFillSeconds,
               schedulerBefore.SnapshotTransferSeconds + schedulerBefore.PresentTransferSeconds +
                   schedulerBefore.MemoryFillSeconds),
          part(scheduler.PresentExistingSeconds, schedulerBefore.PresentExistingSeconds),
          static_cast<unsigned long long>(backend.Draws), nsMs(backend.FrameNs), nsMs(backend.TargetNs),
          nsMs(backend.OverlayNs), nsMs(backend.ProgramNs), nsMs(backend.PrepareNs), nsMs(backend.RecordNs),
          nsMs(backend.TransferNs), static_cast<unsigned long long>(backend.TargetsCreated),
          static_cast<unsigned long long>(backend.DisplaysCreated),
          static_cast<unsigned long long>(backend.StagesLoaded),
          static_cast<unsigned long long>(backend.TexturesCreated),
          static_cast<unsigned long long>(backend.TexturesPredecoded),
          static_cast<unsigned long long>(backend.TexturesDecoded), nsMs(backend.TextureDecodeNs),
          static_cast<unsigned long long>(backend.TexturesDecodedHeld),
          static_cast<unsigned long long>(backend.TexturesDecodeReused),
          static_cast<unsigned long long>(backend.PackUploads),
          static_cast<unsigned long long>(backend.TexturesDeferred),
          static_cast<unsigned long long>(backend.MemoryBlocks),
          nsMs(backend.MemoryBlockNs), ms(hudStarted, finished));
      WriteSplitScreenLine(text);
    }
  });
}

void NativeA32WindowSession::ForgetSplitViewPairs() {
  splitViewPrevious.reset();
  splitViewLatest.reset();
  splitViewTransition.Reset();
  splitViewContinuity = {};
  splitViewInBetweenDue = false;
}

// Render thread, fps60: one picture of player 2's game per present, as
// player 1's delayed presentation shows its own. A new frame shows the pair's
// previous frame (alpha 0); the next present without one shows the pair at
// 1/2, or the last picture again where player 1's in-between frame would
// (oot3d_split_view_cadence.h). Frames that closed together keep only the
// newest pair; the older ones are never drawn, as player 1's superseded
// frames in its presented namespace.
bool NativeA32WindowSession::PresentSplitViewDelayed(std::vector<Oot3dNativeGame::Oot3dPicaVisualFrame> &closed,
                                                     bool menuHold, std::string *error) {
  namespace Cadence = Oot3dNativeGame::SplitViewCadence;
  using Kind = Oot3dNativeGame::Oot3dPicaPresentationExecutionKind;
  auto &api = *apiPointer;
  Cadence::Inputs inputs{.Interpolation = true, .NewFrame = !closed.empty()};
  if (inputs.NewFrame) {
    for (auto &frame : closed) {
      if (splitViewLatest.has_value()) splitViewPrevious = std::move(splitViewLatest);
      splitViewLatest = std::move(frame);
    }
    if (!splitViewTransitionOptionsSet) {
      // Player 1's sample rules (config/interp_exact_step, interp_carry_unmatched).
      splitViewTransition.SetOptions(preparedVisualTransition.Options());
      splitViewTransitionOptionsSet = true;
    }
    inputs.ContinuousPair = splitViewPrevious.has_value() &&
                            splitViewTransition.Prepare(*splitViewPrevious, *splitViewLatest) &&
                            splitViewContinuity.Accept(splitViewTransition.Stats());
  } else {
    inputs.InBetweenDue = splitViewInBetweenDue && splitViewTransition.Ready() &&
                          splitViewPrevious.has_value() && splitViewLatest.has_value();
    // A recovery probe must time both interpolated halves, not just player
    // 1 with player 2 held. Explicit split lock30 uses the direct path.
    const bool recoveryProbe =
        renderFrameKind == static_cast<uint8_t>(Oot3dNativeGame::RenderFrameKind::Full);
    inputs.Hold = menuHold || (cadenceGovernor.DropsInBetween() && !recoveryProbe) ||
                  interpolationPacing.Level() == Oot3dNativeGame::InterpolatedSampleLevel::Dropped;
  }
  auto show = Cadence::Resolve(inputs);
  const auto run = [&](Kind kind) {
    PinGpuCopyResources(splitViewSample);
    if (!splitViewScheduler.Execute(api, splitViewSample, kSplitViewRenderTargetNamespace, kind, true, error))
      return false;
    splitViewShown = splitViewSample.TopTransfer;
    return true;
  };
  if (show == Cadence::Show::Step) {
    if (splitViewTransition.Sample(*splitViewPrevious, *splitViewLatest, 0.0F, splitViewSample)) {
      splitViewInBetweenDue = true;
      splitViewStats.Frames.fetch_add(1U, std::memory_order_relaxed);
      return run(Kind::InterpolatedFrame);
    }
    show = Cadence::Show::Direct;
  }
  if (show == Cadence::Show::Direct) {
    splitViewTransition.Reset();
    splitViewInBetweenDue = false;
    if (!Oot3dNativeGame::ViewOot3dPicaVisualFrame(*splitViewLatest, splitViewSample)) return true;
    splitViewStats.Frames.fetch_add(1U, std::memory_order_relaxed);
    return run(Kind::CurrentFrame);
  }
  if (show == Cadence::Show::InBetween) {
    splitViewInBetweenDue = false;
    if (splitViewTransition.Sample(*splitViewPrevious, *splitViewLatest, Cadence::kInBetweenAlpha,
                                   splitViewSample)) {
      splitViewStats.InBetweens.fetch_add(1U, std::memory_order_relaxed);
      return run(Kind::RepeatedFrame);
    }
  } else if (inputs.InBetweenDue) {
    // Held: this pair's in-between frame is the step image again.
    splitViewInBetweenDue = false;
    splitViewStats.InBetweensHeld.fetch_add(1U, std::memory_order_relaxed);
  }
  if (!splitViewShown.has_value() ||
      !splitViewScheduler.HasSnapshot(*splitViewShown, kSplitViewRenderTargetNamespace))
    return true;
  if (!splitViewScheduler.PresentExisting(api, *splitViewShown, kSplitViewRenderTargetNamespace, error))
    return false;
  splitViewStats.Repeats.fetch_add(1U, std::memory_order_relaxed);
  return true;
}

} // namespace Oot3dA32Window
