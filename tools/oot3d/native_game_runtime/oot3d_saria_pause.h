// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the pause pages. Ported from
// SariaUI's pause_menu.h, gear_panel.h, pause_header.h, pause_shadow.h,
// pause_description.h, atlas_seams.h and the pause parts of
// screen_model_hooks.h (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later)
// to the EUR code, with the layout of oot3d_saria_pause_layout.h.
//
// SariaUI draws the lower screen's pause pages (PauseUi_Draw) in the upper
// screen's pass over the frozen gameplay, at 0.8 of their size, and moves
// each part (item grid, slot bar, background, tabs, gear panels, map
// pieces) in its fresh vertex upload. Single Screen instead swaps the two
// screens' passes so the page fills the upper screen; while these pages are
// open (Routable) that machinery stands down:
//  - the upper pass's UI queue end 0x0030055C (Single Screen's System page
//    boundary) issues the queue's own call returning there, then
//    PauseUi_Draw returning to 0x00300560 (SariaUI's site 0 there, whose
//    own return pc 0x00300564 is mid-block), armed by the upper target
//    (0x400) only; that return is a UI view of its own, presented over the
//    wide 16:9 view like the HUD (Fast::Oot3d::IsGlWideHudView);
//  - PauseUi_Draw from the lower pass (0x0041982C, its site 2) returns at
//    once after a routed draw;
//  - the target swaps, page suppression, wide Items page, dungeon map icon
//    shifts, layout patches, page texture overrides and host page hints
//    are Single Screen's only.
// Every hook is an existing block start (no observed site):
//  - 0x0036759C / 0x00317D1C / 0x002F9934, the position / UV / colour
//    uploads' entries (its sites 3, 10 and 9 sit before their tail copies):
//    the transformed words are written to the stream slot the native copy
//    would fill and its byte count set to 0;
//  - 0x0041EE54 after the brown background's draw (its site 5): the
//    stacked background copies, then the panels' shadows (a guest UI mesh
//    with SariaUI's own shadow texture); 0x0041EE68 the gameplay HUD's draw
//    in the page pass (its site 11), skipped while routed, the Items tabs'
//    shadows drawn there; 0x0041EE78 between the Items and Gear draws (its
//    site 14 at 0x0041EE7C, both nops): the slot bar's R / L over its
//    collapsed I / II (oot3d_saria_pause_slot_letters.h), the gear's green
//    panels, then the Gear tabs' shadows, guest UI meshes;
//  - 0x00425878, the item preview's fresh matrix (its site 4 one
//    instruction later: the model is [r6+0xFC], the matrix r8);
//  - 0x002ECB00 / 0x002ED124 the Items cursor's directions (its sites 6/7
//    one instruction later, a tst and a nop) and 0x0043874C Gear's (site 8);
//  - 0x0041EECC after the page draws (pause_header.h at its 0x00300564,
//    mid-block here): the header's shadow, the green header, then the page
//    title again over it, still inside the routed span;
//  - 0x00434CA4 / 0x00434CB0, the Items draw's entrance counter and icon
//    delay (its sites 12/13);
//  - 0x00433E5C / 0x00424A1C, the Items and Gear exits' calls of their
//    native exit helpers (pause_header.h CloseSites): on the accepted close
//    the helper waits for the shared slide instead (0x00433E64/0x00424A24);
//  - the tab cards' visual dispatch cases of the pressed states (its sites
//    17/18 at 0x00445404 / 0x00438C74, mid-block): Items 4..6 at
//    0x004454D8 / 0x004455F8 / 0x00445598 and Gear 5..7 at 0x00438D50 /
//    0x00438E10 / 0x00438E70 continue as the resting case 2 (0x00445438 /
//    0x00438CB0);
//  - 0x002F8B80, the batch colour helper's entry (its site 20 is the call
//    at 0x004459E8): called from the arrow chooser's opening it returns at
//    once (0x004459EC), the Items page keeps its colours;
//  - 0x002FAE28 / 0x002FAD44, the opaque / translucent model queues' loop
//    heads (its sites 15/16 one instruction later): while closing the item
//    preview's entry is skipped (0x002FAE80 / 0x002FAD9C);
//  - the description's message update (pause_description.h, its sites 0..4):
//    SariaPauseDescription;
//  - the HUD's model-view hook 0x003FB910 (oot3d_saria_hud.h): the routed
//    page's view, the page title, the description and the dungeon rooms.
// The shared slide (pause_header.h) moves the parts in their uploads, the
// background's pose and the gear panels; once it has left on a close the
// routed draw stops. The L/R page input is SariaPauseMenuInput
// (pause_input.h), the prompts oot3d_saria_pause_prompts.h. Not ported (the
// maps' step or later): the arrow chooser's shadow (drawn just before its
// panel inside the Items draw: no hook there). The save menu is routed with
// the pages and laid out by oot3d_saria_save.h (its parts in the same
// uploads, its backdrop instead of the background and the panels' shadows,
// no header; at 0x0041EECC, while it writes, SariaUI's throbber,
// oot3d_saria_save_loading.h).

#include "oot3d_saria_maps.h"
#include "oot3d_saria_pause_detail.h"
#include "oot3d_saria_pause_touch.h"
#include "oot3d_saria_save_loading.h"

#include <algorithm>
#include <atomic>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace Oot3dNativeGame {

// pause_description.h: the Items and Gear pages' description (messages
// 0x700..0x7FF) built and revealed in the update that selects it instead of
// typing out. At the message update's entry (0x00480818) the update is
// marked; the replacement wait (state 13) is cut to one update at the
// dispatch (0x00480830); the retired text's cleanup (0x00480BA0) is called
// with the update's frame kept, returning to its epilogue (0x00480BBC),
// which runs the preparation and reveal states again, at most eight passes;
// the reveal loop's character budget (0x0048B5D8) is 4096 (the parser still
// stops at page and control codes). Dialogue keeps its pace; SariaUI's
// opening speed, close and dialogue bootstrap are the textbox step's.
struct SariaPauseDescription {
  using U32 = std::uint32_t;
  bool Updating = false;
  U32 Stack = 0U;
  unsigned Passes = 0U;

  template <typename M> static bool Description(M &m) {
    using namespace SariaPauseDetail;
    if (!PauseActive(m) || !Is(m, kMessage, 0x004ED0A0U) || Byte(m, kMessage + 0xCU) == 0U) return false;
    const U32 page = Read(m, kItems + 0x34U).value_or(0U), gear = Read(m, kGear + 0x18U).value_or(0U);
    const U32 id = Read(m, kMessage + 0xF40U).value_or(~0U);
    // Items (0x002EB9D8) and Gear (0x00438964) select 0x700 + the item, in
    // their opening, selection and equip states.
    const bool items = page == 1U || page == 2U || page == 8U || page == 13U;
    const bool equipment = page == 0U && (gear == 1U || gear == 2U || gear == 3U || gear == 9U);
    return (items || equipment) && id >= 0x700U && id < 0x800U;
  }

  template <typename M>
  std::optional<U32> Execute(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    if (pc == kSariaDescriptionUpdatePc) {
      // Before its push {r4, r5, lr} and sub sp, #0xC.
      Updating = compiled && state.r[0] == kMessage && Description(m);
      Stack = state.r[13] - 24U;
      Passes = 0U;
      return std::nullopt;
    }
    if (pc == kSariaDescriptionRevealPc) {
      if (Updating && state.r[0] == kMessage + 0xEACU && Description(m)) state.r[1] = std::max(state.r[1], 4096U);
      return std::nullopt;
    }
    const bool active = Updating && compiled && state.r[4] == kMessage && state.r[13] == Stack && Description(m);
    if (pc == kSariaDescriptionDispatchPc) {
      if (active && Byte(m, kMessage + 0xF38U) == 13U && Read(m, kMessage + 0xFA4U).value_or(0U) != 0U)
        m.Write32(kMessage + 0xFA4U, 1U);
      return std::nullopt;
    }
    if (pc == kSariaDescriptionCleanupPc) {
      if (!active) return std::nullopt;
      // The block's own stores, then its tail call as a call.
      m.Write32(kMessage + 0xFC8U, Read(m, kMessage + 0xFC8U).value_or(0U) & ~0xFFU);
      m.Write32(kMessage + 0xFCCU, 0U);
      state.r[0] = kMessage + 0x44U;
      state.r[14] = kSariaDescriptionEpiloguePc;
      return kSariaDescriptionCleanupCall;
    }
    if (pc == kSariaDescriptionEpiloguePc) {
      if (active) {
        const U32 step = Byte(m, kMessage + 0xF38U), text = Byte(m, kMessage + 0xEB4U);
        if ((step == 3U || (step == 4U && (text == 1U || text == 2U))) && ++Passes < 8U) return kSariaDescriptionDispatchPc;
      }
      Updating = false;
    }
    return std::nullopt;
  }
};

// pause_input.h MenuInput: L/R step the non-wrapping Gear <-> Items <-> Map
// order by a short touch of the native (hidden) tab, so native transitions
// own setup, sound and cleanup; outward presses at the ends are swallowed so
// the native handlers cannot wrap. Select stays our input layer's.
// SariaUI reads the 3DS L/R for the pages and ZL/ZR for the I/II slots, as
// its prompts say (L / R Change tab, ZL - Equip to I, ZR - Equip to II).
// Our Switch defaults put the 3DS L/R on ZL/ZR (the triggers change pages,
// as in Single Screen) and the slots' ZR (I) / ZL (II) on R/L. `remap`
// (oot3d_saria_pause_buttons.h, L3+R3 > Controls > "SariaUI pause buttons")
// swaps the two pairs' roles on the open pages: with the defaults and
// Bumpers the controller's L/R are the 3DS L/R, its ZL the 3DS ZR (I) and
// its ZR the 3DS ZL (II).
struct SariaPauseMenuInput {
  using U32 = std::uint32_t;
  enum class Target { None, Map, Items, Gear };
  static constexpr U32 R = 0x100U, L = 0x200U, Zl = 0x4000U, Zr = 0x8000U, B = 2U, Start = 8U;
  static constexpr U32 kShoulders = L | R | Zl | Zr;
  static constexpr std::uint16_t kTouchY = 220U;
  U32 Previous = 0U, Consumed = 0U;
  unsigned Ticks = 0U;
  Target Pending = Target::None;
  bool Remapped = false;

  // The game's ZL/ZR become its L/R and its L/R its ZR (I) / ZL (II).
  static constexpr U32 Remap(U32 buttons) {
    return (buttons & ~kShoulders) | ((buttons & Zl) >> 5) | ((buttons & Zr) >> 7) | ((buttons & L) << 6) |
           ((buttons & R) << 6);
  }
  void Cancel() noexcept { Ticks = 0U, Pending = Target::None; }
  // Filters the guest's buttons; the native tab touch x while one is held.
  template <typename M> std::optional<std::uint16_t> Filter(M &m, U32 &buttons, bool live, bool remap) {
    using namespace SariaPauseDetail;
    const bool tabs = live && PauseActive(m) && !SaveMenuActive(m);
    // A changed mapping holds the shoulders down until they are released.
    if ((tabs && remap) != Remapped && (buttons & kShoulders) != 0U) Consumed |= kShoulders;
    Remapped = tabs && remap;
    if (Remapped) buttons = Remap(buttons);
    const U32 raw = buttons, edges = raw & ~Previous;
    Previous = raw;
    Consumed &= raw;
    buttons &= ~Consumed;
    if (!tabs) {
      Cancel();
      return std::nullopt;
    }
    const U32 items = Read(m, kItems + 0x34U).value_or(0U), gear = Read(m, kGear + 0x18U).value_or(0U);
    const bool map = items == 0U && gear == 0U;
    if ((raw & (B | Start)) != 0U || Closing(m)) {
      Cancel();
      return std::nullopt;
    }
    if ((Pending == Target::Map && (map || gear != 0U)) || (Pending == Target::Gear && (gear != 0U || map)) ||
        (Pending == Target::Items && items != 0U))
      Cancel();
    // A shoulder held from before a changed mapping does not page.
    const U32 shoulder = raw & ~Consumed & (L | R);
    if ((gear == 2U && items == 0U && shoulder == L) || (map && shoulder == R)) Consumed |= shoulder;
    if (Ticks == 0U) {
      if (items == 2U && gear == 0U && shoulder == R && (edges & R) != 0U) Pending = Target::Map, Consumed |= R;
      else if (items == 2U && gear == 0U && shoulder == L && (edges & L) != 0U) Pending = Target::Gear, Consumed |= L;
      else if (gear == 2U && items == 0U && shoulder == R && (edges & R) != 0U) Pending = Target::Items, Consumed |= R;
      else if (map && shoulder == L && (edges & L) != 0U) Pending = Target::Items, Consumed |= L;
      if (Pending != Target::None) Ticks = 10U;
    }
    buttons &= ~Consumed;
    if (Ticks == 0U) return std::nullopt;
    const std::uint16_t x = Pending == Target::Map ? 170U : Pending == Target::Gear ? 100U : 220U;
    if (--Ticks == 0U) Pending = Target::None;
    return x;
  }
};

// The gear panels' guest mesh: nine slices each, the gear atlas borrowed.
using SariaPauseGearPanelGeometry = GuestUi::QuadGeometry<18>;
using SariaPauseGearPanelMesh = GuestUi::Mesh<SariaPauseGearPanelGeometry, 512U, 256U, 0U, true, true>;
// The header's: the Items atlas borrowed, its own (identity) pose, the
// Items model's moving one would carry it off with the page.
using SariaPauseHeaderGeometry = GuestUi::QuadGeometry<SariaPauseDetail::kHeaderQuads>;
using SariaPauseHeaderMesh = GuestUi::Mesh<SariaPauseHeaderGeometry, 256U, 256U, 0U, true, true, false>;
// The shadows: SariaUI's own shadow texture (RGBA8) and identity poses; the
// tabs' borrow their page's atlas.
using SariaPausePanelShadowMesh =
    GuestUi::Mesh<SariaPauseDetail::PanelShadowGeometry, SariaPauseShadow::kTextureWidth,
                  SariaPauseShadow::kTextureHeight, 0U, false, true, false>;
using SariaPauseHeaderShadowMesh = GuestUi::Mesh<GuestUi::QuadGeometry<1>, SariaPauseShadow::kTextureWidth,
                                                 SariaPauseShadow::kTextureHeight, 0U, false, true, false>;
using SariaPauseTabShadowMesh = GuestUi::Mesh<SariaPauseDetail::TabShadowGeometry, 1U, 1U, 0U, true, true, false>;

class SariaPauseRuntime {
public:
  using U32 = std::uint32_t;

  void SetLayout(const SariaPause::Layout &layout) {
    mLayout = layout;
    mTravels = SariaPause::SlideTravels(layout);
  }
  // Split screen: the page's pixels a unit over the scene's in the half (1
  // elsewhere): the item preview, a scene model, is drawn at the page's
  // scale (PreviewMatrix). Set on the game thread, read in its hooks.
  void SetPreviewViewScale(float scale) noexcept { mPreviewViewScale.store(scale, std::memory_order_relaxed); }
  // Split screen (fill=tall/zoom): the HUD view takes the half's HUD scale
  // (Fast::Oot3d::PlanSplitHudCanvas, 2 px a unit in a 640x720 half), not
  // the pages' (kSplitPauseCanvasUnits, 1.5), so the page title the HUD pass
  // draws (under the header on a full screen) would sit above and left of
  // the page: it is then drawn only over the header (HeaderTitle). Set on
  // the game thread, read in its hooks.
  void SetSplitHalf(bool split) noexcept { mSplitHalf.store(split, std::memory_order_relaxed); }
  const SariaPause::Layout &Layout() const noexcept { return mLayout; }
  // The save menu's throbber (oot3d_saria_save_loading.h): its art and pose.
  void SetThrobber(std::vector<U32> pixels, SariaSaveLoading::Pose pose) { mThrobber.SetArt(std::move(pixels), pose); }
  // The maps' art from the files `load` reads (SariaMaps::Warm), composed on
  // a worker thread from the start.
  template <class Load> void WarmMaps(Load load) { mMaps.Warm(mLayout, std::move(load)); }
  // Split screen: player 2's pages take player 1's art (the throbber's pixels
  // and pose, the maps' composed art). Game thread, before player 2's guest
  // runs.
  void ShareArt(const SariaPauseRuntime &from) {
    mThrobber.SetArt(from.mThrobber.Pixels(), from.mThrobber.ArtPose());
    mMaps.ShareWarm(from.mMaps);
    mSlotLetterArt = from.mSlotLetterArt;
  }
  // The slot bar's R / L (oot3d_saria_pause_slot_letters.h): its texture,
  // cut at start from the player's HD UI atlas or custom_ui01 (none: the bar
  // keeps its I and II).
  void SetSlotLetterArt(SariaSlotLetters::Art art) {
    mSlotLetterArt = art.Words.size() == std::size_t(SariaSlotLetters::kWidth) * SariaSlotLetters::kHeight &&
                             art.Scale >= 1U && art.Scale <= SariaSlotLetters::kMaxScale
                         ? std::make_shared<const SariaSlotLetters::Art>(std::move(art))
                         : nullptr;
  }
  bool HasSlotLetterArt() const noexcept { return mSlotLetterArt != nullptr; }
  // Its art's scale over custom_ui01 (0: none).
  unsigned SlotLetterArtScale() const noexcept { return mSlotLetterArt != nullptr ? mSlotLetterArt->Scale : 0U; }
  // Whether items I and II read as on the HUD (`shoulders`: the player's
  // controller has R and L) and which of them moved to ZR / ZL (Swap
  // shoulders / triggers). Set on the game thread, read in its hooks.
  void SetSlotLetters(bool shoulders, std::array<bool, 2> swapped) noexcept {
    mSlotLetterNames.store(static_cast<std::uint8_t>((shoulders ? 1U : 0U) | (swapped[0] ? 2U : 0U) |
                                                     (swapped[1] ? 4U : 0U)),
                           std::memory_order_relaxed);
  }

  template <typename M> bool CodeMatches(M &m) {
    if (mCode == Code::Unchecked) {
      mCode = Code::Matches;
      for (const auto &word : kSariaPauseCode)
        if (!SariaPauseDetail::Is(m, word.Address, word.Word)) mCode = Code::Differs;
      for (const auto &word : kSariaMapsCode)
        if (!SariaPauseDetail::Is(m, word.Address, word.Word)) mCode = Code::Differs;
      if (!GuestUi::CodeMatches(m)) mCode = Code::Differs;
      for (const auto &word : SariaSave::kCode)
        if (!SariaPauseDetail::Is(m, word.Address, word.Word)) mCode = Code::Differs;
    }
    return mCode == Code::Matches;
  }
  bool CodeDiffers() const noexcept { return mCode == Code::Differs; }

  // The pages are open and drawn SariaUI's way (Single Screen stands down).
  template <typename M> bool Routable(M &m) { return CodeMatches(m) && SariaPauseDetail::Routable(m); }
  // The routed draw is running (its models get the page's view).
  bool Drawing() const noexcept { return mDrawing; }

  // At the renderer's target set (0x00300588), r1 the target: the upper
  // screen's (0x400) starts a frame's upper pass, the one that routes the
  // pages (once).
  void ObserveTarget(U32 command, bool routable) noexcept {
    if (command != 0x400U) return;
    mArmed = routable;
    mRouted = false;
    mMaps.BeginFrame();
    if (!routable) ResetHeader();
  }

  // At 0x0030055C (product hook): the UI queue's call returning here, then
  // PauseUi_Draw returning to 0x00300560 as that call would have (r0-r3 and
  // the flags are dead there), where EndRoute is observed. False: not
  // routing (the block runs natively).
  template <typename M>
  bool ExecuteRoute(M &m, oot3d::recomp::a32::GuestState &state, oot3d::recomp::a32::ExecutionResult *result,
                    std::uint32_t *blocksConsumed) {
    const auto branch = [&](U32 entry, U32 returnPc) {
      state.r[14] = returnPc;
      state.r[15] = entry;
      *result = {oot3d::recomp::a32::ExitKind::Branch, entry, oot3d::recomp::a32::FallbackReason::None,
                 kSariaPauseRoutePc};
      if (blocksConsumed != nullptr) *blocksConsumed = 1U;
      return true;
    };
    if (!mQueueCalled) {
      if (!mArmed || !Routable(m)) return false;
      mArmed = false;
      mQueueCalled = true;
      // The original call, with its arguments, exactly once.
      return branch(kSariaPauseQueueCall, kSariaPauseRoutePc);
    }
    mQueueCalled = false;
    mRouted = true;
    mBackgroundIndex = 0U;
    mBackgroundCopy = false;
    AdvanceHeader(m);
    AdvanceSaveFocus(m);
    // The slide has left on a close: nothing more of the pages is drawn
    // while the native close finishes (pause_header.h ShowContents). An open
    // map's art stays at rest through it (its exit holds); the save menu
    // keeps its own fades.
    if (mClosing && mHeaderProgress <= 0.0F && !SariaSave::BackdropActive(m) &&
        !(SariaPauseDetail::MapPage(m) && SariaPauseDetail::Read(m, SariaPauseGuest::kMap + 0x38U).value_or(0U) != 0U))
      return branch(kSariaPauseRouteResumePc, kSariaPauseRouteResumePc);
    mDrawing = true;
    mMaps.BeginRoute();
    return branch(kSariaPauseUiDraw, kSariaPauseRouteResumePc);
  }
  // At 0x00300560: the routed draw returned.
  void EndRoute() noexcept { mDrawing = false; }

  // At PauseUi_Draw from the lower pass (r14 0x00419830): the pages were
  // drawn on the upper screen this frame, so this draw returns at once.
  bool TakeRoutedDraw() noexcept {
    const bool routed = mRouted;
    mRouted = false;
    return routed;
  }

  // At one of kSariaPauseHookPcs, before the block's first instruction. The
  // pc to leave the compiled graph at, or nothing (the block runs natively
  // with `state`). `compiled`: the hook runs in whole-AOT code.
  template <typename M>
  std::optional<U32> Execute(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    if (IsSariaMapsHookPc(pc)) {
      if (!CodeMatches(m)) return std::nullopt;
      return mMaps.Execute(pc, state, m, MapsFrame(m, compiled));
    }
    if (pc == kSariaDescriptionUpdatePc || pc == kSariaDescriptionDispatchPc || pc == kSariaDescriptionCleanupPc ||
        pc == kSariaDescriptionEpiloguePc || pc == kSariaDescriptionRevealPc)
      return mDescription.Execute(pc, state, m, compiled && CodeMatches(m));
    if (pc == kSariaPauseOpaqueQueuePc || pc == kSariaPauseTranslucentQueuePc) return ClosingPreview(pc, state, m, compiled);
    if (pc == SariaSave::kQuitUpdatePc)
      return mQuitBackdrop.Execute(state, m, mSaveLayout, compiled && CodeMatches(m));
    if (pc == SariaSave::kFullscreenRect) return NativeTint(state, m, compiled);
    if (pc == kSariaPauseDimPc) return ArrowChooserDim(state, m, compiled);
    if (pc == kSariaPauseBackgroundPc && mPanelShadow.Pending()) return mPanelShadow.Resume(m, state);
    if (pc == kSariaPauseBackgroundPc && mBackgroundPending) return Background(state, m, compiled);
    if (pc == kSariaPauseHudDrawPc && mTabShadow.Pending()) {
      if (const auto next = mTabShadow.Resume(m, state)) return next;
      return kSariaPauseHudSkipPc;
    }
    if (pc == kSariaPauseHeaderPc) return Header(state, m, compiled);
    if (pc == kSariaPauseGearPanelPc && mTabShadow.Pending()) return mTabShadow.Resume(m, state);
    if (pc == kSariaPauseGearPanelPc && mGearPanel.Pending()) return GearPanelResume(state, m);
    if (pc == kSariaPauseGearPanelPc && mSlotLetters.Pending()) return mSlotLetters.Resume(m, state);
    if (!Routable(m)) return std::nullopt;
    switch (pc) {
    case kSariaPausePositionsPc:
    case kSariaPauseUvsPc:
    case kSariaPauseColorsPc: {
      // r0 the mesh, r1 the bytes, r2 the source.
      const U32 mesh = state.r[0], bytes = state.r[1], src = state.r[2];
      const auto stream = pc == kSariaPausePositionsPc ? Stream::Positions
                          : pc == kSariaPauseUvsPc     ? Stream::Uvs
                                                       : Stream::Colors;
      const auto slot = SlotOf(m, mesh, stream);
      if (!slot || bytes == 0U || bytes > slot->Capacity) return std::nullopt;
      bool copied = false;
      if (SaveMenuActive(m)) {
        // The save menu's parts (save_menu.h); the pages' edits stand down.
        if (stream == Stream::Positions)
          copied = SariaSave::CopyPositions(m, mSaveLayout, mSaveFocus.Scale, mesh, slot->Destination, src, bytes);
        else if (stream == Stream::Uvs)
          copied = SariaSave::CopySeams(m, mesh, slot->Destination, src, bytes);
        else
          copied = SariaSave::CopyColors(m, mesh, slot->Destination, src, bytes);
      } else if (stream == Stream::Positions) {
        mSlotCapture.Replace = SlotLettersShown();
        copied = CopyDungeonMarkers(m, mesh, slot->Destination, src, bytes) ||
                 CopyPositions(m, mLayout, mesh, slot->Destination, src, bytes, CurrentMotion(m),
                               mMaps.FloorScales(mLayout), &mSlotCapture);
      } else if (stream == Stream::Uvs)
        copied = CopyPanelUvs(m, mesh, slot->Destination, src, bytes) ||
                 CopySeams(m, mesh, slot->Destination, src, bytes);
      else
        copied = CopyColors(m, mLayout, mesh, slot->Destination, src, bytes) ||
                 SariaMapsDetail::CopyWorldMapColors(m, mLayout, mesh, slot->Destination, src, bytes,
                                                     mMaps.LocationAlpha());
      // Ours is in the slot: the native tail copy copies nothing.
      if (copied) state.r[1] = 0U;
      return std::nullopt;
    }
    case kSariaPauseBackgroundPc:
      return Background(state, m, compiled);
    case kSariaPauseHudDrawPc:
      // The gameplay HUD in the page pass: not in the routed one. The Items
      // tabs' shadows there, before the Items draw.
      if (!mDrawing || !compiled) return std::nullopt;
      if (ItemPage(m))
        if (const auto first = BeginTabShadow(state, m, true, kSariaPauseHudDrawPc)) return first;
      return kSariaPauseHudSkipPc;
    case kSariaPauseGearPanelPc:
      // After the Items and before the Gear draw: the slot bar's R / L, or
      // the gear's panels and its tabs' shadows.
      if (!mDrawing || !compiled) return std::nullopt;
      if (const auto first = SlotLettersBegin(state, m)) return first;
      if (const auto first = GearPanelBegin(state, m)) return first;
      return BeginTabShadow(state, m, false, kSariaPauseGearPanelPc);
    case kSariaPausePreviewPc:
      PreviewMatrix(m, state.r[4], Read(m, state.r[6] + 0xFCU).value_or(0U), state.r[8],
                    mLayout.Parts[SariaPause::Preview], mPreviewViewScale.load(std::memory_order_relaxed));
      return std::nullopt;
    case kSariaPauseItemsNavPc:
    case kSariaPauseEquipNavPc:
      return ItemsDirection(pc, state, m, compiled);
    case kSariaPauseGearNavPc:
      return GearDirection(state, m, compiled);
    case kSariaPauseEntranceDelayPc:
    case kSariaPauseEntranceIconPc:
      return Entrance(pc, state, m, compiled);
    case kSariaPauseItemsClosePc:
    case kSariaPauseGearClosePc:
      return CloseStep(pc, state, m, compiled);
    default:
      return TabPress(pc, state, compiled);
    }
  }

  // At the model draw's view (0x003FB910; the view is the fresh copy at
  // `view`): the routed page's models get its 0.8 scale and offset (the
  // background its pose), and, while the pages are open, the page title and
  // the description theirs. True: handled (the HUD's transform is not
  // applied).
  template <typename M> bool TransformModelView(M &m, U32 view, U32 model) {
    using namespace SariaPauseDetail;
    using namespace SariaPause;
    if (!CodeMatches(m)) return false;
    if (mThrobber.Drawing()) {
      // Upper-screen units in the page pass, whose projection spans 320
      // units over the 400 (save_loading.h's bottom projection).
      Apply(m, view, {0.0F, 0.0F, kScale, 1.0F, 0.0F, 0.0F});
      return true;
    }
    if (mDrawing && mTitleRedraw && Is(m, kAction + 0x28U, model)) {
      // The title again over the header, in the page pass: its projection
      // spans 320 units over the 400 the title is placed in.
      TitleView(m, view);
      ScaleViewX(m, view, kScale);
      return true;
    }
    const bool save = SariaSave::Active(m);
    if (mDrawing) {
      // The location banner and the dungeon descriptions drawn after the
      // header.
      if (mMaps.TransformModelView(m, view, model, mLayout)) return true;
      // The save menu's backdrop replaces the brown background (pause_header.h
      // NativeDraw): its draw is collapsed to nothing, through Quit's blackout
      // too (QuitTransition: the controller is gone, so no save page, Items or
      // Gear reads as open and BackgroundPose would take the map page's left
      // background, a full-size panel at the screen's lower left).
      if (SariaSave::BackdropActive(m) && Is(m, kUi + 0x10U, model)) return HideModel(m, view);
      Pose pose{};
      if (Is(m, kUi + 0x10U, model)) pose = BackgroundPose(m);
      Apply(m, view, {kScale * pose.X, kOffsetY + pose.Y, kScale * kScale * pose.Scale, kScale * pose.Scale, 160.0F, 120.0F});
      if (DungeonContentModel(m, model)) {
        const auto p = mLayout.Parts[DungeonContents];
        if (Valid(p)) Apply(m, view, {p.X / kScale, p.Y / kScale, p.Scale, p.Scale, 160.0F, 120.0F});
      }
      // The save prompt's text with its box (save_menu.h PromptPart).
      if (save)
        if (const auto part = SariaSave::PromptPart(m, model)) {
          const auto p = SariaSave::ControlPose(*part, mSaveLayout, mSaveFocus.Scale);
          const auto anchor = SariaSave::kAnchors[*part];
          if (SariaSave::Valid(p) && SariaSave::Valid(mSaveLayout.Parts[SariaSave::Prompt]))
            Apply(m, view, {p.X / kScale, p.Y / kScale, p.Scale, p.Scale, anchor[0], anchor[1]});
        }
      return true;
    }
    if (!SariaPauseDetail::Routable(m)) return false;
    if (Is(m, kAction + 0x28U, model)) {
      // No page title over the save menu (its hide_header); in a split half
      // only the header's (SetSplitHalf).
      if (SariaSave::HideHeader(m, mSaveLayout) || mSplitHalf.load(std::memory_order_relaxed))
        return HideModel(m, view);
      TitleView(m, view);
      return true;
    }
    if (save) return false;
    const auto box = mLayout.Parts[DungeonPage(m) ? DungeonDescription : Description];
    if (const auto t = DescriptionTransform(m, model, box, mLayout.DescriptionWidth)) {
      Apply(m, view, *t);
      return true;
    }
    return false;
  }

  // A state load or a new session: nothing in flight survives.
  void Forget() noexcept {
    mGearPanel.Forget();
    mHeader.Forget();
    mPanelShadow.Forget();
    mHeaderShadow.Forget();
    mTabShadow.Forget();
    mSlotLetters.Forget();
    mSlotCapture = {};
    mDescription = {};
    mQuitBackdrop.Forget();
    mThrobber.Forget();
    mSaveFocus = {};
    mSaveClock.reset();
    mMaps.Forget();
    mArmed = mRouted = mDrawing = mQueueCalled = mBackgroundPending = mBackgroundCopy = false;
    mTitlePending = mTitleRedraw = false;
    mBackgroundIndex = 0U;
    ResetHeader();
  }
  float HeaderProgress() const noexcept { return mHeaderProgress; }
  // The shared slide's offsets for the page open now.
  template <typename M> SariaPause::Motion CurrentMotion(M &m) const {
    auto motion = SariaPause::SlideMotion(mTravels, mHeaderProgress, SariaPauseDetail::MapPage(m),
                                          SariaPauseDetail::DungeonPage(m), HeaderShift());
    motion.Panel = mMaps.PanelY();
    return motion;
  }
  // The open page for touch (oot3d_saria_pause_touch.h): nothing while the
  // pages are not drawn SariaUI's way or the save menu (oot3d_saria_save.h's
  // layout) is up.
  template <typename M> std::optional<SariaPause::TouchView> TouchView(M &m) {
    using namespace SariaPauseDetail;
    using SariaPause::TouchPage;
    if (!Routable(m) || SaveMenuActive(m)) return std::nullopt;
    const TouchPage page = ItemPage(m)      ? TouchPage::Items
                           : GearPage(m)    ? TouchPage::Gear
                           : DungeonPage(m) ? TouchPage::DungeonMap
                                            : TouchPage::WorldMap;
    return SariaPause::TouchView{page, &mLayout, CurrentMotion(m), page == TouchPage::DungeonMap ? DungeonFloorRows(m) : 0U};
  }

private:
  enum class Code : std::uint8_t { Unchecked, Matches, Differs };
  enum class Page : std::uint8_t { None, Items, Gear, Map };
  // An accepted close waits for the slide at most this many exit updates.
  static constexpr unsigned kCloseHoldLimit = 60U;

  void ResetHeader() noexcept {
    mHeaderProgress = 0.0F;
    mHeaderPage = Page::None;
    mHeaderClock.reset();
    mClosing = false;
    mCloseHolds = 0U;
    mMaps.Rest();
  }
  // pause_header.h Update: the header slides in on opening and out on the
  // accepted close; a page change shows it at rest. Once per routed frame.
  template <typename M> void AdvanceHeader(M &m) {
    using namespace SariaPauseDetail;
    const auto now = std::chrono::steady_clock::now();
    const float elapsed =
        mHeaderClock ? std::chrono::duration<float>(now - *mHeaderClock).count() : 1.0F / 30.0F;
    mHeaderClock = now;
    const bool open = !Closing(m);
    const Page page = ItemPage(m)   ? Page::Items
                      : GearPage(m) ? Page::Gear
                      // Both controllers idle while the next page builds.
                      : Read(m, kMap + 0x38U).value_or(0U) != 0U ? Page::Map
                                                                 : Page::None;
    bool pageChanged = false;
    if (open && page != Page::None) {
      if (mHeaderPage != Page::None && page != mHeaderPage) mHeaderProgress = 1.0F, pageChanged = true;
      mHeaderPage = page;
    }
    const float step = std::clamp(elapsed, 0.0F, 0.05F) / TransitionSeconds(mLayout);
    mHeaderProgress = std::clamp(mHeaderProgress + (open ? step : -step), 0.0F, 1.0F);
    mClosing = !open;
    mMaps.Advance(m, mLayout, mHeaderProgress, open, pageChanged, elapsed);
  }
  template <typename M> SariaMapsFrame MapsFrame(M &m, bool compiled) const {
    return {mLayout, mDrawing, compiled, mHeaderProgress, mDrawing ? CurrentMotion(m) : SariaPause::Motion{}};
  }
  float HeaderShift() const noexcept { return SariaPauseDetail::HeaderOffset(mHeaderProgress); }
  template <typename M> void TitleView(M &m, U32 view) {
    using namespace SariaPause;
    const auto p = mLayout.Parts[Titles];
    if (Valid(p)) SariaPauseDetail::Apply(m, view, {p.X, p.Y + HeaderShift(), p.Scale, p.Scale, 200.0F, 24.0F});
  }
  template <typename M> static void ScaleViewX(M &m, U32 view, float scale) {
    for (U32 i = 0; i < 4U; ++i) {
      U32 word = 0U;
      if (m.Read32(view + i * 4U, &word))
        m.Write32(view + i * 4U, std::bit_cast<U32>(std::bit_cast<float>(word) * scale));
    }
  }

  // pause_header.h Hook: after the page draws (0x0041EECC, still inside the
  // routed PauseUi_Draw, so its span is the pages'), the maps' shadows and
  // held-back controls (oot3d_saria_maps.h), the header's shadow and the
  // header mesh, the page title drawn again over it, then the maps'
  // held-back models; each call returns here.
  template <typename M> std::optional<U32> Header(oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    if (mThrobber.Pending()) return mThrobber.Resume(m, state);
    if (mMaps.Pending()) {
      const bool finish = mMaps.InFinish();
      if (const auto next = mMaps.Resume(state, m, MapsFrame(m, compiled))) return next;
      return finish ? HeaderStart(state, m) : std::nullopt;
    }
    if (mHeaderShadow.Pending()) {
      if (const auto next = mHeaderShadow.Resume(m, state)) return next;
      return HeaderBanner(state, m);
    }
    if (mHeader.Pending()) {
      if (const auto next = mHeader.Resume(m, state)) return next;
      return HeaderTitle(state, m);
    }
    if (mTitlePending) {
      state.r = mTitleSaved;
      mTitlePending = mTitleRedraw = false;
      return mMaps.BeginForeground(state, m, MapsFrame(m, true));
    }
    // The save menu's throbber while it writes (save_loading.h), then the
    // block runs.
    if (mDrawing && compiled && Routable(m))
      if (const auto first = SaveThrobber(state, m)) return first;
    if (!mDrawing || !compiled || !Routable(m) || SariaSave::HideHeader(m, mSaveLayout)) return std::nullopt;
    if (const auto first = mMaps.BeginFinish(state, m, MapsFrame(m, compiled))) return first;
    return HeaderStart(state, m);
  }
  template <typename M> std::optional<U32> HeaderStart(oot3d::recomp::a32::GuestState &state, M &m) {
    using namespace SariaPauseDetail;
    if (mHeaderProgress > 0.0F) {
      const auto shadow = SariaPauseShadow::HeaderShadow(mLayout, kHeaderY + HeaderShift() + kHeaderHeight, kHeaderLeft,
                                                         kHeaderRight);
      if (const auto first = mHeaderShadow.Begin(m, state, kSariaPauseHeaderPc, shadow, SariaPauseShadow::kTexture,
                                                 Read(m, kItems + 0x20U).value_or(0U)))
        return first;
    }
    return HeaderBanner(state, m);
  }
  // save_loading.h Begin for the save menu: shown on its question, in while
  // the save is written (states 8 and 9), with the atlas' material.
  template <typename M> std::optional<U32> SaveThrobber(oot3d::recomp::a32::GuestState &state, M &m) {
    const auto now = std::chrono::duration_cast<std::chrono::microseconds>(
                         std::chrono::steady_clock::now().time_since_epoch())
                         .count();
    const U32 sub = SariaSave::SubState(m);
    return mThrobber.Begin(m, state, kSariaPauseHeaderPc, now, SariaSave::kOwner, SariaSave::Page(m) == 2U,
                           sub == 8U || sub == 9U, SariaPauseDetail::Read(m, SariaSave::kOwner + 4U).value_or(0U));
  }
  template <typename M> std::optional<U32> HeaderBanner(oot3d::recomp::a32::GuestState &state, M &m) {
    using namespace SariaPauseDetail;
    const U32 source = Read(m, kItems + 0x20U).value_or(0U), helper = Read(m, kItems + 0x24U).value_or(0U);
    const U32 uvs = Read(m, helper + 0x14U).value_or(0U);
    std::array<float, 8> atlas{};
    SariaPauseHeaderGeometry geometry;
    if (!IsModel(m, source) || !Pointer(helper, 0x18U) || !Is(m, helper, 37U) || !Pointer(uvs, 37U * 32U) ||
        !ReadFloats(m, uvs + 12U * 32U, atlas) || !HeaderGeometry(geometry, kHeaderY + HeaderShift(), atlas))
      return HeaderTitle(state, m);
    if (const auto first = mHeader.Begin(m, state, kSariaPauseHeaderPc, geometry, {}, source)) return first;
    return HeaderTitle(state, m);
  }
  template <typename M> std::optional<U32> HeaderTitle(oot3d::recomp::a32::GuestState &state, M &m) {
    using namespace SariaPauseDetail;
    const U32 title = Read(m, kAction + 0x28U).value_or(0U);
    if (!IsModel(m, title)) return mMaps.BeginForeground(state, m, MapsFrame(m, true));
    mTitleSaved = state.r;
    mTitlePending = mTitleRedraw = true;
    state.r[0] = title;
    state.r[14] = kSariaPauseHeaderPc;
    return kSariaPauseModelDraw;
  }

  // pause_menu.h sites 12/13: the Items draw's entrance counter and icon
  // delay hide contents the routed page already shows at rest; drawn at
  // once (the delay still counts down, so its last frame cannot return).
  template <typename M>
  std::optional<U32> Entrance(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    const U32 page = Read(m, kItems + 0x34U).value_or(0U);
    const bool delay = pc == kSariaPauseEntranceDelayPc;
    if (!compiled || !mDrawing || state.r[6] != kItems ||
        !(page == 13U || page == 14U || (page == 1U && !delay)))
      return std::nullopt;
    if (delay) return kSariaPauseEntranceIconPc;
    const U32 icon = Read(m, kItems + 0x84U).value_or(0U);
    if (icon > 0U && icon < 0x80000000U) m.Write32(kItems + 0x84U, icon - 1U);
    return kSariaPauseEntranceDrawPc;
  }

  template <typename M> SariaPause::Pose BackgroundPose(M &m) const {
    using namespace SariaPause;
    auto p = SariaPauseDetail::MapPage(m) ? mLayout.MapBackgrounds[std::min(mBackgroundIndex / 2U, 1U)]
                                          : mLayout.Parts[SariaPause::Background];
    if (SariaPauseDetail::MapPage(m) ? (mBackgroundIndex % 2U) != 0U : mBackgroundCopy)
      p.Y -= 240.0F * kScale * p.Scale;
    p.X += CurrentMotion(m).X;
    return p;
  }

  // pause_menu.h site 5: the background drawn again for each further copy
  // (the map page's two, each stacked; the stacked one elsewhere), each
  // draw returning here.
  template <typename M>
  std::optional<U32> Background(oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    if (!mBackgroundPending) {
      mBackgroundIndex = 0U;
      mBackgroundCopy = false;
      if (!mDrawing || !compiled) return std::nullopt;
      mBackgroundSaved = state.r;
    }
    // The save menu draws no copies (its backdrop covers the screen).
    const unsigned count = SariaSave::BackdropActive(m) ? 1U : MapPage(m) ? 4U : mLayout.StackBackground ? 2U : 1U;
    const U32 model = Read(m, kUi + 0x10U).value_or(0U);
    if (mDrawing && compiled && mBackgroundIndex + 1U < count && IsModel(m, model)) {
      ++mBackgroundIndex;
      mBackgroundCopy = true;
      mBackgroundPending = true;
      state.r[0] = model;
      state.r[14] = kSariaPauseBackgroundPc;
      return kSariaPauseModelDraw;
    }
    if (mBackgroundPending) state.r = mBackgroundSaved;
    mBackgroundPending = false;
    mBackgroundCopy = false;
    mBackgroundIndex = 0U;
    if (!mDrawing || !compiled) return std::nullopt;
    return PanelShadowBegin(state, m);
  }

  // pause_shadow.h Panels after the background (its site 5), each call
  // returning here; the Items model's material with our texture.
  template <typename M> std::optional<U32> PanelShadowBegin(oot3d::recomp::a32::GuestState &state, M &m) {
    using namespace SariaPauseDetail;
    // The save menu's dark backdrop instead (pause_shadow.h Panels).
    const auto geometry = SariaSave::BackdropActive(m)
                              ? SaveBackdrop(SariaSave::BackdropOpacity(m, mSaveLayout))
                              : PanelShadows(m, mLayout, CurrentMotion(m), mHeaderProgress);
    if (geometry.Count == 0U) return std::nullopt;
    return mPanelShadow.Begin(m, state, kSariaPauseBackgroundPc, geometry, SariaPauseShadow::kTexture,
                              Read(m, kItems + 0x20U).value_or(0U));
  }
  // pause_shadow.h TabHook: the page cards' shadows before the page's own
  // draw, with its atlas; each call returns to `returnPc`.
  template <typename M>
  std::optional<U32> BeginTabShadow(oot3d::recomp::a32::GuestState &state, M &m, bool items, U32 returnPc) {
    using namespace SariaPauseDetail;
    if (!(items ? ItemPage(m) : GearPage(m))) return std::nullopt;
    const auto geometry = TabShadows(m, mLayout, items);
    if (geometry.Count == 0U) return std::nullopt;
    return mTabShadow.Begin(m, state, returnPc, geometry, {}, Read(m, items ? kItems + 0x20U : kGear + 4U).value_or(0U));
  }

  // oot3d_saria_pause_slot_letters.h: items I and II read as on the HUD.
  bool SlotLettersShown() const noexcept {
    return mSlotLetterArt != nullptr && (mSlotLetterNames.load(std::memory_order_relaxed) & 1U) != 0U;
  }
  // After the Items draw: the R / L (or ZR / ZL) where its I and II were
  // collapsed, with the letters' material, in the page's units.
  template <typename M> std::optional<U32> SlotLettersBegin(oot3d::recomp::a32::GuestState &state, M &m) {
    using namespace SariaPauseDetail;
    if (!SlotLettersShown() || !ItemPage(m)) return std::nullopt;
    const auto letters = SlotLettersNow(m, mSlotCapture);
    const auto model = SlotLetterModel(m);
    if (!letters || !model) return std::nullopt;
    const U32 names = mSlotLetterNames.load(std::memory_order_relaxed);
    const auto geometry = SariaSlotLetters::MakeGeometry(*letters, {(names & 2U) != 0U, (names & 4U) != 0U},
                                                         mSlotLetterArt->Scale);
    if (geometry.Count == 0U) return std::nullopt;
    return mSlotLetters.Begin(m, state, kSariaPauseGearPanelPc, geometry, mSlotLetterArt->Words, *model);
  }

  // gear_panel.h: the two green panels in the gear atlas, coloured as the
  // gear's own background.
  template <typename M> std::optional<U32> GearPanelBegin(oot3d::recomp::a32::GuestState &state, M &m) {
    using namespace SariaPauseDetail;
    if (!GearPage(m)) return std::nullopt;
    const U32 helper = Read(m, kGear + 0xCU).value_or(0U);
    if (!Is(m, helper, 41U)) return std::nullopt;
    std::array<float, 4> color{};
    if (!ReadFloats(m, Read(m, helper + 0x18U).value_or(0U), color)) return std::nullopt;
    SariaPauseGearPanelGeometry geometry;
    for (auto rect : {mLayout.GearPanel, mLayout.GearPanelLower}) {
      rect.X += CurrentMotion(m).X;
      const auto quads = SariaPause::MakeGearPanel(rect);
      for (unsigned q = 0; q < quads.Count; ++q) {
        const unsigned at = geometry.Count;
        geometry.Add(0, 0, 0, 0, 0, 0, 0, 0);
        std::copy(quads.Positions[q].begin(), quads.Positions[q].end(), geometry.Positions.begin() + at * 12U);
        std::copy(quads.Uvs[q].begin(), quads.Uvs[q].end(), geometry.Uvs.begin() + at * 8U);
        for (unsigned i = 0; i < 16U; ++i) geometry.Colors[at * 16U + i] = color[i % 4U];
      }
    }
    if (geometry.Count == 0U) return std::nullopt;
    return mGearPanel.Begin(m, state, kSariaPauseGearPanelPc, geometry, {}, Read(m, kGear + 4U).value_or(0U));
  }
  // The panels drawn: the Gear tabs' shadows next.
  template <typename M> std::optional<U32> GearPanelResume(oot3d::recomp::a32::GuestState &state, M &m) {
    if (const auto next = mGearPanel.Resume(m, state)) return next;
    return BeginTabShadow(state, m, false, kSariaPauseGearPanelPc);
  }

  // pause_header.h CloseSites (Items, Gear): on the accepted close the
  // native exit helper's call (`bl` at pc + 4) reports done only once the
  // shared slide has left, so the panels are not parked under it; r0 the
  // helper's result, resumed at its compare (pc + 8).
  template <typename M>
  std::optional<U32> CloseStep(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    if (!compiled || !SariaPauseDetail::Closing(m)) {
      mCloseHolds = 0U;
      return std::nullopt;
    }
    const bool finished = mHeaderProgress <= 0.0F || ++mCloseHolds > kCloseHoldLimit;
    state.r[0] = finished ? 1U : 0U;
    return pc + 8U;
  }
  // pause_menu.h sites 17/18: the cards' pressed looks (Items 4..6, Gear
  // 5..7) drawn as resting (2): the page touches of the L/R input are
  // visual only. r5 the page's controller, r1 its state.
  std::optional<U32> TabPress(U32 pc, oot3d::recomp::a32::GuestState &state, bool compiled) const {
    using namespace SariaPauseGuest;
    const auto in = [pc](const auto &pcs) { return std::find(pcs.begin(), pcs.end(), pc) != pcs.end(); };
    const bool items = in(kSariaPauseItemsTabPressPcs);
    if (!compiled || !(items || in(kSariaPauseGearTabPressPcs)) || state.r[5] != (items ? kItems : kGear))
      return std::nullopt;
    state.r[1] = 2U;
    return items ? kSariaPauseItemsTabRestPc : kSariaPauseGearTabRestPc;
  }
  // pause_menu.h site 20: the arrow chooser's opening (state 12, phase 1)
  // dims the whole Items atlas (the helper with r0 its UV helper, r1 37, r2
  // 0); that call returns at once, the page keeps its colours.
  template <typename M>
  std::optional<U32> ArrowChooserDim(oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    if (!compiled || state.r[14] != kSariaPauseArrowDimReturn || state.r[8] != kItems || state.r[1] != 37U ||
        state.r[2] != 0U || !Routable(m) || !Is(m, kItems + 0x34U, 12U) || !Is(m, kItems + 0x38U, 1U) ||
        !Is(m, kItems + 0x24U, state.r[0]))
      return std::nullopt;
    return kSariaPauseArrowDimReturn;
  }
  // pause_menu.h sites 15/16: while closing, the model queues skip the item
  // preview's entry (r8 the entries, r4 the index) as the loop skips an
  // empty one; the queue and the model's own update are untouched.
  template <typename M>
  std::optional<U32> ClosingPreview(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    if (!mClosing || !compiled) return std::nullopt;
    const U32 entry = state.r[8] + (state.r[4] << 3U);
    if (!PreviewModel(m, Read(m, entry).value_or(0U)) || !Closing(m) || !CodeMatches(m)) return std::nullopt;
    state.r[0] = entry;
    state.r[5] = 0U;
    return pc == kSariaPauseOpaqueQueuePc ? kSariaPauseOpaqueQueueNextPc : kSariaPauseTranslucentQueueNextPc;
  }

  // pause_menu.h sites 6/7: the Items cursor's step in the slot-row layout;
  // the native movement sound and refresh follow (0x002ED1CC, r4 moved).
  template <typename M>
  std::optional<U32> ItemsDirection(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    const U32 page = Read(m, kItems + 0x34U).value_or(0U);
    const U32 x = Read(m, kItems + 0x78U).value_or(6U), y = Read(m, kItems + 0x7CU).value_or(4U);
    if (!compiled || !mLayout.Horizontal || state.r[5] != kItems || page != (pc == kSariaPauseItemsNavPc ? 2U : 8U) ||
        x >= 6U || y >= 4U)
      return std::nullopt;
    const auto next = HorizontalItemStep(x, y, state.r[0] & 0xF0U);
    m.Write32(kItems + 0x78U, next[0]);
    m.Write32(kItems + 0x7CU, next[1]);
    state.r[4] = (next[0] != x || next[1] != y) ? 1U : 0U;
    return kSariaPauseItemsNavResumePc;
  }

  // pause_menu.h site 8: Gear's cursor to the nearest target in the moved
  // layout; the native selection sound, refresh and A/B follow (0x00438870).
  template <typename M> std::optional<U32> GearDirection(oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    const U32 selected = Read(m, kGear + 0x20U).value_or(27U);
    if (!compiled || !GearNavigationChanged(mLayout) || !Is(m, kGear + 0x18U, 2U) || selected >= 27U)
      return std::nullopt;
    const auto points = GearFocusPoints(m, mLayout);
    if (!points) return std::nullopt;
    state.r[4] = GearNeighbor(*points, selected, state.r[0]);
    state.r[5] = kGear;
    state.r[6] = 0U;
    return kSariaPauseGearNavResumePc;
  }

  // A model's draw collapsed to nothing at its fresh view.
  template <typename M> static bool HideModel(M &m, U32 view) {
    SariaPauseDetail::Apply(m, view, {0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F});
    return true;
  }
  // stone_focus.h: once per routed frame, the selected stone's growth.
  template <typename M> void AdvanceSaveFocus(M &m) {
    const auto now = std::chrono::steady_clock::now();
    const float dt = mSaveClock ? std::clamp(std::chrono::duration<float>(now - *mSaveClock).count(), 0.0F, 0.1F)
                                : 1.0F / 30.0F;
    mSaveClock = now;
    std::optional<SariaSave::Part> selected;
    if (SariaSave::Active(m) && SariaSave::CurrentInputPage(m) == SariaSave::InputPage::Save)
      selected = SariaSave::SelectedSaveControl(m);
    mSaveFocus.Advance(mSaveLayout, selected, dt);
  }
  // pause_header.h Backdrop: the pause's native fullscreen tint (the call
  // returning to 0x0041EC10) returns at once while the save menu's backdrop
  // stands for it or the menu prepares.
  template <typename M>
  std::optional<U32> NativeTint(oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    if (!compiled || state.r[14] != SariaSave::kNativeTintReturn || !CodeMatches(m) ||
        !SariaSave::SkipNativeTint(m, SariaPauseDetail::PauseActive(m)))
      return std::nullopt;
    return SariaSave::kNativeTintReturn;
  }

  SariaPause::Layout mLayout = SariaPause::DefaultLayout();
  std::atomic<float> mPreviewViewScale{1.0F};
  std::atomic<bool> mSplitHalf{false};
  SariaSave::Layout mSaveLayout = SariaSave::DefaultLayout();
  SariaSave::StoneFocus mSaveFocus;
  std::optional<std::chrono::steady_clock::time_point> mSaveClock;
  SariaSave::QuitBackdrop mQuitBackdrop;
  SariaSaveLoading::Throbber mThrobber;
  SariaPause::Travels mTravels = SariaPause::SlideTravels(SariaPause::DefaultLayout());
  Code mCode = Code::Unchecked;
  bool mArmed = false, mRouted = false, mDrawing = false, mQueueCalled = false;
  bool mBackgroundPending = false, mBackgroundCopy = false;
  unsigned mBackgroundIndex = 0U;
  std::array<std::uint32_t, 16> mBackgroundSaved{};
  SariaPauseGearPanelMesh mGearPanel;
  SariaPauseHeaderMesh mHeader;
  SariaPausePanelShadowMesh mPanelShadow;
  SariaPauseHeaderShadowMesh mHeaderShadow;
  SariaPauseTabShadowMesh mTabShadow;
  // The slot bar's R / L: its texture, the names in use (bit 0 shown, bits
  // 1/2 item I/II on ZR/ZL), the letters' last upload and the mesh.
  std::shared_ptr<const SariaSlotLetters::Art> mSlotLetterArt;
  std::atomic<std::uint8_t> mSlotLetterNames{0U};
  SariaPauseDetail::SlotLetterCapture mSlotCapture;
  SariaSlotLetters::Mesh mSlotLetters;
  SariaPauseDescription mDescription;
  SariaMaps mMaps;
  std::array<std::uint32_t, 16> mTitleSaved{};
  bool mTitlePending = false, mTitleRedraw = false;
  float mHeaderProgress = 0.0F;
  Page mHeaderPage = Page::None;
  std::optional<std::chrono::steady_clock::time_point> mHeaderClock;
  // The last routed frame saw an accepted close; exit updates held for it.
  bool mClosing = false;
  unsigned mCloseHolds = 0U;
};

} // namespace Oot3dNativeGame
