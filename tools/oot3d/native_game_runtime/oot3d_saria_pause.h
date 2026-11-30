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
//    site 14 at 0x0041EE7C, both nops): the gear's green panels, then the
//    Gear tabs' shadows, guest UI meshes;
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
// panel inside the Items draw: no hook there) and the dungeon pages'
// shadows. The save menu is routed with the pages and laid out by
// oot3d_saria_save.h (its parts in the same uploads, its backdrop instead of
// the background and the panels' shadows, no header; at 0x0041EECC, while it
// writes, SariaUI's throbber, oot3d_saria_save_loading.h).

#include "oot3d_guest_ui_mesh.h"
#include "oot3d_saria_pause_layout.h"
#include "oot3d_saria_pause_shadow.h"
#include "oot3d_saria_save.h"
#include "oot3d_saria_save_loading.h"
#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Oot3dNativeGame {

inline constexpr std::uint32_t kSariaPauseRoutePc = 0x0030055CU;      // bl 0x004228D4 (UI queue 5)
inline constexpr std::uint32_t kSariaPauseRouteResumePc = 0x00300560U;
inline constexpr std::uint32_t kSariaPauseQueueCall = 0x004228D4U;
inline constexpr std::uint32_t kSariaPauseUiDraw = 0x0041EC50U;       // PauseUi_Draw
inline constexpr std::uint32_t kSariaPauseLowerDrawReturn = 0x00419830U;
inline constexpr std::uint32_t kSariaPausePositionsPc = 0x0036759CU;
inline constexpr std::uint32_t kSariaPauseUvsPc = 0x00317D1CU;
inline constexpr std::uint32_t kSariaPauseColorsPc = 0x002F9934U;
inline constexpr std::uint32_t kSariaPauseBackgroundPc = 0x0041EE54U;
inline constexpr std::uint32_t kSariaPauseHudDrawPc = 0x0041EE68U;
inline constexpr std::uint32_t kSariaPauseHudSkipPc = 0x0041EE6CU;
inline constexpr std::uint32_t kSariaPauseGearPanelPc = 0x0041EE78U;
inline constexpr std::uint32_t kSariaPausePreviewPc = 0x00425878U;
inline constexpr std::uint32_t kSariaPauseItemsNavPc = 0x002ECB00U;
inline constexpr std::uint32_t kSariaPauseEquipNavPc = 0x002ED124U;
inline constexpr std::uint32_t kSariaPauseItemsNavResumePc = 0x002ED1CCU;
inline constexpr std::uint32_t kSariaPauseGearNavPc = 0x0043874CU;
inline constexpr std::uint32_t kSariaPauseGearNavResumePc = 0x00438870U;
inline constexpr std::uint32_t kSariaPauseModelDraw = 0x003F9680U;
inline constexpr std::uint32_t kSariaPauseHeaderPc = 0x0041EECCU;
inline constexpr std::uint32_t kSariaPauseEntranceDelayPc = 0x00434CA4U;
inline constexpr std::uint32_t kSariaPauseEntranceIconPc = 0x00434CB0U;
inline constexpr std::uint32_t kSariaPauseEntranceDrawPc = 0x00434CBCU;
inline constexpr std::uint32_t kSariaPauseItemsClosePc = 0x00433E5CU;  // nop; bl 0x004452B8 (exit helper)
inline constexpr std::uint32_t kSariaPauseGearClosePc = 0x00424A1CU;   // nop; bl 0x00438600
inline constexpr std::uint32_t kSariaPauseItemsTabRestPc = 0x00445438U;
inline constexpr std::array<std::uint32_t, 3> kSariaPauseItemsTabPressPcs{0x004454D8U, 0x004455F8U, 0x00445598U};
inline constexpr std::uint32_t kSariaPauseGearTabRestPc = 0x00438CB0U;
inline constexpr std::array<std::uint32_t, 3> kSariaPauseGearTabPressPcs{0x00438D50U, 0x00438E10U, 0x00438E70U};
inline constexpr std::uint32_t kSariaPauseDimPc = 0x002F8B80U;          // batch colour helper
inline constexpr std::uint32_t kSariaPauseArrowDimReturn = 0x004459ECU; // after the arrow chooser's call
inline constexpr std::uint32_t kSariaPauseOpaqueQueuePc = 0x002FAE28U;
inline constexpr std::uint32_t kSariaPauseOpaqueQueueNextPc = 0x002FAE80U;
inline constexpr std::uint32_t kSariaPauseTranslucentQueuePc = 0x002FAD44U;
inline constexpr std::uint32_t kSariaPauseTranslucentQueueNextPc = 0x002FAD9CU;
// The message update (pause_description.h).
inline constexpr std::uint32_t kSariaDescriptionUpdatePc = 0x00480818U;   // push {r4, r5, lr}
inline constexpr std::uint32_t kSariaDescriptionDispatchPc = 0x00480830U; // ldrb r0, [r4, #0xF38]
inline constexpr std::uint32_t kSariaDescriptionCleanupPc = 0x00480BA0U;  // retired text, tail call
inline constexpr std::uint32_t kSariaDescriptionEpiloguePc = 0x00480BBCU; // add sp, #0xC; pop
inline constexpr std::uint32_t kSariaDescriptionCleanupCall = 0x00487CD8U;
inline constexpr std::uint32_t kSariaDescriptionRevealPc = 0x0048B5D8U;   // reveal loop: r1 the budget
// Block-entry hooks (the route and the lower draw are Single Screen's
// 0x0030055C and 0x0041EC50).
inline constexpr std::array<std::uint32_t, 29> kSariaPauseHookPcs{
    kSariaPausePositionsPc,         kSariaPauseUvsPc,
    kSariaPauseColorsPc,            kSariaPauseBackgroundPc,
    kSariaPauseHudDrawPc,           kSariaPauseGearPanelPc,
    kSariaPausePreviewPc,           kSariaPauseItemsNavPc,
    kSariaPauseEquipNavPc,          kSariaPauseGearNavPc,
    kSariaPauseHeaderPc,            kSariaPauseEntranceDelayPc,
    kSariaPauseEntranceIconPc,      kSariaPauseItemsClosePc,
    kSariaPauseGearClosePc,         kSariaPauseItemsTabPressPcs[0],
    kSariaPauseItemsTabPressPcs[1], kSariaPauseItemsTabPressPcs[2],
    kSariaPauseGearTabPressPcs[0],  kSariaPauseGearTabPressPcs[1],
    kSariaPauseGearTabPressPcs[2],  kSariaPauseDimPc,
    kSariaPauseOpaqueQueuePc,       kSariaPauseTranslucentQueuePc,
    kSariaDescriptionUpdatePc,      kSariaDescriptionDispatchPc,
    kSariaDescriptionCleanupPc,     kSariaDescriptionEpiloguePc,
    kSariaDescriptionRevealPc};

// The pages' hooks and the save menu's (oot3d_saria_save.h), both run by
// SariaPauseRuntime::Execute.
constexpr bool IsSariaPauseHookPc(std::uint32_t pc) noexcept {
  return std::find(kSariaPauseHookPcs.begin(), kSariaPauseHookPcs.end(), pc) != kSariaPauseHookPcs.end() ||
         std::find(SariaSave::kHookPcs.begin(), SariaSave::kHookPcs.end(), pc) != SariaSave::kHookPcs.end();
}

struct SariaPauseCodeWord {
  std::uint32_t Address;
  std::uint32_t Word;
};
// The EUR words the pages assume (SariaUI's PauseMenu and GearPanel
// CodeMatches, translated with tools/oot3d/sariaui/usa_to_eur_map.py, and
// the hooks' own blocks).
inline constexpr std::array<SariaPauseCodeWord, 90> kSariaPauseCode{{
    {0x0030055CU, 0xEB0488DCU}, // route: bl 0x004228D4
    {0x00300560U, 0xE1A00005U},
    {0x00300564U, 0xE320F000U},
    {0x0041982CU, 0xEB001507U}, // the lower pass's bl PauseUi_Draw
    {0x00419830U, 0xE320F000U},
    {0x0041EC50U, 0xE92D40F0U}, // PauseUi_Draw and its UI literal
    {0x0041EEECU, 0x005043D4U},
    {0x0036759CU, 0xE92D4070U}, // position upload: entry, slot, copy
    {0x003675CCU, 0xE5940124U},
    {0x003675E4U, 0xE59001A0U},
    {0x00317D1CU, 0xE92D41F0U}, // UV upload
    {0x00317D58U, 0xE5940124U},
    {0x00317D7CU, 0xE59111A0U},
    {0x002F9934U, 0xE92D41F0U}, // colour upload
    {0x002F9970U, 0xE5940124U},
    {0x002F9994U, 0xE59111A0U},
    {0x00368D94U, 0xE1903001U}, // the slot's modulo
    {0x0041EE54U, 0xE320F000U}, // after the background draw
    {0x0041EE58U, 0xEB002E59U},
    {0x0041EE68U, 0xEB0041CEU}, // bl 0x0042F5A8, the HUD
    {0x0041EE6CU, 0xE320F000U},
    {0x0041EE74U, 0xEB005781U}, // bl Items, nop, nop, bl Gear
    {0x0041EE78U, 0xE320F000U},
    {0x0041EE7CU, 0xE320F000U},
    {0x00425878U, 0xE59600FCU}, // preview: ldr r0, [r6, #0xfc]; mov r1, r8
    {0x0042587CU, 0xE1A01008U},
    {0x002ECB00U, 0xE3100010U}, // Items directions: tst r0, #0x10; nop
    {0x002ECB04U, 0xE320F000U},
    {0x002ED124U, 0xE3100010U},
    {0x002ED128U, 0xE320F000U},
    {0x002ED1CCU, 0xE3540000U}, // their movement: cmp r4, #0
    {0x0043874CU, 0xE59F421CU}, // Gear directions: ldr r4/r5 literals
    {0x00438750U, 0xE59F521CU},
    {0x00438970U, 0x00504A74U},
    {0x00438974U, 0x0050446CU},
    {0x00438870U, 0xE3740001U}, // its selection: cmn r4, #1
    {0x003F9680U, 0xE59F1030U}, // model draw
    {0x004EBD6CU, 0x003F9680U},
    {0x0041EECCU, 0xE5940020U}, // after the page draws: ldr r0, [r4, #0x20]
    {0x00434CA4U, 0xE5960060U}, // Items draw: entrance counter, icon delay
    {0x00434CA8U, 0xE3500000U},
    {0x00434CB0U, 0xE5960084U},
    {0x00434CB4U, 0xE3500000U},
    {0x00434CBCU, 0xE596003CU},
    {0x00433E5CU, 0xE320F000U}, // Items exit: nop; bl 0x004452B8; cmp r0, #0
    {0x00433E60U, 0xEB004514U},
    {0x00433E64U, 0xE3500000U},
    {0x00424A1CU, 0xE320F000U}, // Gear exit: nop; bl 0x00438600; cmp r0, #0
    {0x00424A20U, 0xEB004EF6U},
    {0x00424A24U, 0xE3500000U},
    {0x00445414U, 0x379FF101U}, // Items tab cards: the state's jump table
    {0x00445424U, 0x00445438U},
    {0x0044542CU, 0x004454D8U},
    {0x00445430U, 0x004455F8U},
    {0x00445434U, 0x00445598U},
    {0x00445438U, 0xE320F000U},
    {0x004454D8U, 0xEDCD0A01U},
    {0x004455F8U, 0xEDCD0A01U},
    {0x00445598U, 0xEDCD0A01U},
    {0x00438C84U, 0x379FF101U}, // Gear tab cards
    {0x00438C94U, 0x00438CB0U},
    {0x00438CA0U, 0x00438D50U},
    {0x00438CA4U, 0x00438E10U},
    {0x00438CA8U, 0x00438E70U},
    {0x00438CB0U, 0xE320F000U},
    {0x00438D50U, 0xEDCD0A01U},
    {0x00438E10U, 0xEDCD0A01U},
    {0x00438E70U, 0xEDCD0A01U},
    {0x002F8B80U, 0xE92D4FF0U}, // batch colour helper; the arrow chooser's call
    {0x004459E8U, 0xEBFACC64U},
    {0x004459ECU, 0xE3A00002U},
    {0x002FAE28U, 0xE0880184U}, // model queues: add r0, r8, r4, lsl #3; ldr r5, [r0]
    {0x002FAE2CU, 0xE5905000U},
    {0x002FAE80U, 0xE2844001U},
    {0x002FAD44U, 0xE0880184U},
    {0x002FAD48U, 0xE5905000U},
    {0x002FAD9CU, 0xE2844001U},
    {0x00480818U, 0xE92D4030U}, // message update: entry, dispatch, states 3 and 13
    {0x00480830U, 0xE5D40F38U},
    {0x0048084CU, 0x00480904U},
    {0x00480874U, 0x00480AD0U},
    {0x00480BA0U, 0xE3A00000U}, // retired text: mov r0, #0; strb; str; ...; b 0x00487CD8
    {0x00480BA4U, 0xE5C40FC8U},
    {0x00480BA8U, 0xE5840FCCU},
    {0x00480BB8U, 0xEA001C46U},
    {0x00480BBCU, 0xE28DD00CU}, // its epilogue
    {0x00480BC0U, 0xE8BD8030U},
    {0x00487CD8U, 0xE92D4010U},
    {0x0048B5D8U, 0xE92D4FF0U}, // the reveal loop
    {0x0048B5DCU, 0xE1A04000U},
}};

namespace SariaPauseGuest {
using U32 = std::uint32_t;
inline constexpr U32 kUi = 0x005043D4U;
inline constexpr U32 kItems = 0x005066F8U;   // Items page controller
inline constexpr U32 kGear = 0x0050446CU;    // Gear page controller
inline constexpr U32 kMap = 0x00506CB0U;     // world / dungeon map controller
inline constexpr U32 kSong = 0x005093E4U;
inline constexpr U32 kSaveMenu = 0x0050A508U;
inline constexpr U32 kOptions = 0x005077F0U;
inline constexpr U32 kAction = 0x004FC648U;  // upper HUD: titles, preview owner
inline constexpr U32 kMinimap = 0x004FDA6CU;
inline constexpr U32 kMessage = 0x005C1878U;
inline constexpr U32 kSave = 0x00587958U;
inline constexpr U32 kDeathPointer = 0x005C588CU;
inline constexpr U32 kModelVtable = 0x004EBD60U;
inline constexpr U32 kPreviewVtable = 0x004EC018U;
inline constexpr U32 kMenuCounter = 0x0054AC4CU;
} // namespace SariaPauseGuest

namespace SariaPauseDetail {

using U32 = std::uint32_t;
using namespace SariaPauseGuest;
using namespace SariaPause;

inline bool Pointer(U32 address, U32 bytes) {
  return address >= 0x00100000U && (address & 3U) == 0U && address <= 0x3FFFFFFFU - bytes;
}
template <typename M> std::optional<U32> Read(M &m, U32 address) {
  U32 value = 0U;
  if (!m.Read32(address, &value)) return std::nullopt;
  return value;
}
template <typename M> bool Is(M &m, U32 address, U32 expected) { return Read(m, address) == expected; }
template <typename M, std::size_t N> bool ReadFloats(M &m, U32 address, std::array<float, N> &values) {
  if (!Pointer(address, static_cast<U32>(N * 4U))) return false;
  for (std::size_t i = 0; i < N; ++i) {
    const auto word = Read(m, address + static_cast<U32>(i * 4U));
    if (!word) return false;
    values[i] = std::bit_cast<float>(*word);
    if (!std::isfinite(values[i]) || std::abs(values[i]) > 100000.0F) return false;
  }
  return true;
}
template <typename M> U32 Byte(M &m, U32 at) { return (Read(m, at & ~3U).value_or(0U) >> ((at & 3U) * 8U)) & 255U; }
template <typename M> bool IsModel(M &m, U32 model) { return Pointer(model, 0x1E4U) && Is(m, model, kModelVtable); }
template <typename M> bool ModelOf(M &m, U32 model, U32 mesh) { return IsModel(m, model) && Is(m, model + 4U, mesh); }

// death_menu.h Active: the Game Over controller is resident; open is a
// state 1..17 with its visibility byte set.
template <typename M> bool DeathMenuActive(M &m) {
  const U32 owner = Read(m, kDeathPointer).value_or(0U);
  if (!Pointer(owner, 0x1180U)) return false;
  const U32 flags = Read(m, owner + 8U).value_or(0U), state = flags & 255U;
  return state >= 1U && state <= 17U && ((flags >> 16) & 255U) != 0U;
}
template <typename M> bool SaveMenuActive(M &m) { return SariaSave::Active(m); }
// pause_menu.h Active: the pause UI is up in a gameplay scene.
template <typename M> bool PauseActive(M &m) {
  const U32 play = Read(m, kUi + 0xCU).value_or(0U);
  return !DeathMenuActive(m) && Pointer(play, 0x104U) && Is(m, kUi + 0x14U, 1U) && Is(m, kUi + 0x20U, 0U) &&
         Is(m, kUi + 0x24U, 1U) && (Read(m, play + 0x100U).value_or(0U) & 255U) == 3U;
}
// The pages SariaUI's layout covers here, the save menu with them.
template <typename M> bool Routable(M &m) { return PauseActive(m); }
template <typename M> bool ItemPage(M &m) { return Read(m, kItems + 0x34U).value_or(0U) != 0U; }
template <typename M> bool GearPage(M &m) { return Read(m, kGear + 0x18U).value_or(0U) != 0U; }
template <typename M> bool MapPage(M &m) { return !SaveMenuActive(m) && !ItemPage(m) && !GearPage(m); }
template <typename M> bool DungeonPage(M &m) {
  return MapPage(m) && Read(m, kMap + 0x38U).value_or(0U) != 0U && Is(m, kMinimap + 0x50U, 1U);
}
template <typename M> bool Closing(M &m) {
  const auto menu = Read(m, kMenuCounter);
  return PauseActive(m) && menu && (*menu >> 24) == 0U;
}
// The address can be a flag word: read it only where it is mapped.
template <typename M> bool Candidate(M &m, U32 address, U32 bytes) {
  if (!Pointer(address, bytes)) return false;
  U32 value = 0U;
  return m.Read32(address, &value) && m.Read32(address + bytes - 4U, &value);
}

// pause_ammo.h FindItemCounter: the item sprites' ammunition renderers.
template <typename M> bool OwnedItemCounter(M &m, U32 mesh) {
  for (U32 off : {0x3CU, 0x40U, 0x44U, 0x48U}) {
    const U32 owner = Read(m, kItems + off).value_or(0U);
    if (!Candidate(m, owner, 0x534U)) continue;
    const U32 icon = Read(m, owner + 8U).value_or(0U), count = Read(m, owner + 0x224U).value_or(0U);
    if (!Candidate(m, icon, 0x1E4U) || !Is(m, icon, kModelVtable) || count == 0U || count > 64U) continue;
    for (U32 i = 0; i < count; ++i) {
      const U32 counter = Read(m, owner + 0xCU + 4U * i).value_or(0U);
      if (!Candidate(m, counter, 0x14U)) continue;
      const U32 model = Read(m, counter + 0x10U).value_or(0U);
      if (Candidate(m, model, 0x1E4U) && Is(m, model, kModelVtable) && Is(m, model + 4U, mesh)) return true;
    }
  }
  return false;
}
// Vertex-buffer owners through the native pause controllers, never by a
// texture shared with gameplay.
template <typename M> bool Owned(M &m, U32 mesh) {
  for (U32 root : {kItems, kGear, kMap, kSong, kSaveMenu, kOptions}) {
    for (U32 off = 0; off < 0xC0U; off += 4U) {
      const U32 p = Read(m, root + off).value_or(0U);
      if (!Candidate(m, p, 0x14U)) continue;
      const auto matches = [&](U32 model) {
        return Candidate(m, model, 0x1E4U) && Is(m, model, kModelVtable) && Is(m, model + 4U, mesh);
      };
      if (matches(p)) return true;
      for (U32 slot : {4U, 8U, 0x10U})
        if (matches(Read(m, p + slot).value_or(0U))) return true;
    }
  }
  return OwnedItemCounter(m, mesh);
}

// Native 0x0044281C publishes the five selectable floor rows here.
template <typename M> unsigned DungeonFloorRows(M &m) {
  unsigned mask = 0U;
  for (unsigned row = 0; row < 5U; ++row) {
    const auto available = Read(m, 0x0055B638U + 4U * row);
    if (!available || *available > 1U) return 0U;
    if (*available != 0U) mask |= 1U << row;
  }
  return mask;
}
// World-map constructor 0x00480BD8: quads 12..14 the location panel, 15 its
// name, 16 the key and 17 the Skulltula.
template <typename M> bool WorldLocationQuad(M &m, U32 mesh, unsigned q, unsigned count) {
  if (count != 30U || q < 12U || q > 17U || !MapPage(m) || DungeonPage(m)) return false;
  const U32 model = Read(m, kMap + 4U).value_or(0U), helper = Read(m, kMap + 0x10U).value_or(0U);
  return Is(m, kMap, mesh) && Is(m, model, kModelVtable) && Is(m, model + 4U, mesh) && Is(m, helper, 30U);
}
// The dungeon's 50-quad atlas (constructor 0x00480EB8). PartCount: a card or
// rail, hidden on the map page.
constexpr Part DungeonAtlasPart(unsigned q) {
  if (q == 0U) return DungeonMap;
  if (q == 1U) return DungeonLeft;
  if (q == 2U) return DungeonRight;
  if ((q >= 13U && q <= 15U) || (q >= 17U && q <= 19U)) return DungeonItems;
  if (q >= 21U && q <= 37U) return DungeonFloors;
  if (q == 16U || q == 20U) return DungeonBanner;
  return PartCount;
}
template <typename M> std::optional<Part> DungeonQuadPart(M &m, U32 mesh, unsigned q, unsigned count) {
  if (!DungeonPage(m)) return std::nullopt;
  const U32 helper = Read(m, kMap + 0x14U).value_or(0U);
  if (count == 50U && Is(m, helper, 50U) && Is(m, kMap + 8U, mesh) &&
      ModelOf(m, Read(m, kMap + 0xCU).value_or(0U), mesh))
    return DungeonAtlasPart(q);
  const U32 icons = Read(m, kMap + 0x20U).value_or(0U);
  if (Pointer(icons, 0x228U) && ModelOf(m, Read(m, icons + 8U).value_or(0U), mesh) && count == 4U &&
      Is(m, icons + 0x224U, 4U))
    return q == 3U ? DungeonSkulltula : DungeonItems;
  const U32 keys = Read(m, kMap + 0x18U).value_or(0U);
  if (Pointer(keys, 0x14U) && ModelOf(m, Read(m, keys + 0x10U).value_or(0U), mesh)) return DungeonItems;
  const U32 cursor = Read(m, kMap + 0x1CU).value_or(0U);
  if (Pointer(cursor, 8U) && ModelOf(m, Read(m, cursor + 4U).value_or(0U), mesh)) {
    const U32 selected = Read(m, kMap + 0x30U).value_or(8U);
    return selected < 5U ? std::optional(DungeonFloors) : selected < 8U ? std::optional(DungeonItems)
                                                                         : std::optional(PartCount);
  }
  return std::nullopt;
}
template <typename M> bool DungeonCursorMesh(M &m, U32 mesh) {
  if (!DungeonPage(m)) return false;
  const U32 cursor = Read(m, kMap + 0x1CU).value_or(0U);
  return Pointer(cursor, 8U) && ModelOf(m, Read(m, cursor + 4U).value_or(0U), mesh);
}
// The rooms and markers are their own models: their view gets the contents
// pose. Gameplay marker owners are excluded.
template <typename M> bool DungeonContentModel(M &m, U32 model) {
  if (!DungeonPage(m) || !IsModel(m, model)) return false;
  const U32 floor = Read(m, kMinimap + 0x38U).value_or(0xFFFFFFFFU);
  if (floor < 16U && Is(m, 0x0055B450U + 4U * floor, model)) return true;
  for (U32 off : {0x24U, 0x2CU}) {
    const U32 owner = Read(m, kMinimap + off).value_or(0U);
    if (Pointer(owner, 8U) && Is(m, owner + 4U, model)) return true;
  }
  return false;
}
template <typename M> bool PreviewModel(M &m, U32 model) {
  const U32 owner = Read(m, kAction + 0x34U).value_or(0U);
  return Pointer(model, 0xB0U) && Is(m, model, kPreviewVtable) && Pointer(owner, 0x120U) &&
         (Is(m, owner + 0xFCU, model) || Is(m, owner + 0x100U, model));
}
// The arrow popup's own models.
template <typename M> bool ArrowChooserMesh(M &m, U32 mesh) {
  for (const auto [offset, slot] : std::array<std::array<U32, 2>, 3>{{{0x28U, 4U}, {0x40U, 8U}, {0x4CU, 4U}}}) {
    const U32 owner = Read(m, kItems + offset).value_or(0U);
    if (!Candidate(m, owner, slot + 4U)) continue;
    const U32 model = Read(m, owner + slot).value_or(0U);
    if (Candidate(m, model, 0x1E4U) && Is(m, model, kModelVtable) && Is(m, model + 4U, mesh)) return true;
  }
  return false;
}
// Gear's own green background (the panel mesh replaces it).
template <typename M> bool GearBackground(M &m, U32 mesh, unsigned q, unsigned count) {
  if (count != 41U || (q != 0U && q != 5U && q != 8U && q != 15U)) return false;
  const U32 model = Read(m, kGear + 4U).value_or(0U), helper = Read(m, kGear + 0xCU).value_or(0U);
  return Is(m, kGear, mesh) && Is(m, model, kModelVtable) && Is(m, model + 4U, mesh) && Is(m, helper, 41U);
}
// The three-piece borders of a held-down page card.
template <typename M> bool PressedTabQuad(M &m, U32 mesh, unsigned q, unsigned count) {
  const bool items = count == 37U && q >= 28U && q <= 36U;
  const bool gear = count == 41U && q >= 32U && q <= 40U;
  if (!items && !gear) return false;
  const U32 root = items ? kItems : kGear;
  const U32 model = Read(m, root + (items ? 0x20U : 4U)).value_or(0U);
  const U32 helper = Read(m, root + (items ? 0x24U : 0xCU)).value_or(0U);
  return Is(m, root + (items ? 0x1CU : 0U), mesh) && Is(m, model, kModelVtable) && Is(m, model + 4U, mesh) &&
         Is(m, helper, count);
}
// The native entrance offsets of the plate and slot rail (the panels enter
// with the shared slide instead).
template <typename M> void RestingQuad(M &m, U32 mesh, unsigned q, std::array<float, 12> &v) {
  const bool items = Is(m, kItems + 0x1CU, mesh);
  const bool gear = Is(m, kGear, mesh);
  const U32 state = Read(m, items ? kItems + 0x34U : kGear + 0x18U).value_or(0U);
  if ((items && state == 13U) || (gear && state == 9U)) {
    const U32 helper = Read(m, items ? kItems + 0x24U : kGear + 0xCU).value_or(0U);
    const U32 count = items ? 37U : 41U;
    const U32 offsets = Read(m, helper + 0x1CU).value_or(0U);
    std::array<float, 2> d{};
    if (q < count && Is(m, helper, count) && ReadFloats(m, offsets + q * 8U, d) && std::abs(d[0]) <= 200.0F &&
        std::abs(d[1]) <= 50.0F) {
      for (unsigned i = 0; i < 12U; i += 3U) v[i] -= d[0], v[i + 1] -= d[1];
      return;
    }
  }
  const U32 helper = Read(m, kItems + 0x24U).value_or(0U);
  if (!Is(m, kItems + 0x1CU, mesh) || !Is(m, helper, 37U) || !(q < 2U || (q >= 12U && q <= 24U))) return;
  const U32 offsets = Read(m, helper + 0x1CU).value_or(0U);
  std::array<float, 2> d{};
  if (!ReadFloats(m, offsets + (q < 2U ? 0U : 12U * 8U), d) || std::abs(d[0]) > 256.0F || d[1] != 0.0F) return;
  for (unsigned i = 0; i < 12U; i += 3U) v[i] -= d[0];
}

struct ItemFlight {
  std::array<float, 2> NativeCenter{}, Center{};
  float Scale = 1.0F;
};
// State 9 halves the remaining distance each update (0x004343A8); state 10
// is its last. Both endpoints are remapped; the icon is never classified by
// its current X.
template <typename M> std::optional<ItemFlight> Flight(M &m, U32 mesh, unsigned quad, const Layout &l) {
  const auto state = Read(m, kItems + 0x34U).value_or(0U);
  if (state != 9U && state != 10U) return std::nullopt;
  const auto first = Read(m, kItems + 0x50U), second = Read(m, kItems + 0x54U);
  if (!first || !second || *first >= 24U || *second >= 24U || first == second) return std::nullopt;
  const U32 owner = Read(m, kItems + 0x3CU).value_or(0U);
  if (!Pointer(owner, 0x534U) || !Is(m, owner + 0x224U, 24U)) return std::nullopt;
  int direction = -1;
  if (ModelOf(m, Read(m, owner + 8U).value_or(0U), mesh)) {
    if (quad == *first) direction = 0;
    else if (quad == *second) direction = 1;
  } else {
    // The selection glow follows the outbound icon; the ammunition digits
    // have their own meshes and follow the same flight.
    const U32 glow = Read(m, kItems + 0x44U).value_or(0U);
    if (quad == 0U && Pointer(glow, 0x534U) && ModelOf(m, Read(m, glow + 8U).value_or(0U), mesh)) direction = 0;
    for (unsigned i = 0; i < 2U && direction < 0; ++i) {
      const U32 counter = Read(m, owner + 0xCU + 4U * (i ? *second : *first)).value_or(0U);
      if (Pointer(counter, 0x14U) && ModelOf(m, Read(m, counter + 0x10U).value_or(0U), mesh))
        direction = static_cast<int>(i);
    }
  }
  if (direction < 0) return std::nullopt;
  std::array<std::array<float, 2>, 3> points{};
  for (unsigned i = 0; i < 3U; ++i) {
    const auto packed =
        Read(m, kItems + (i == 2U ? 0x14U + 4U * U32(direction) : 0xCU + 4U * (i ^ U32(direction))));
    if (!packed) return std::nullopt;
    const unsigned x = *packed & 0xFFFFU, y = *packed >> 16;
    if (x >= 320U || y >= 240U) return std::nullopt;
    points[i] = {float(x) + 21.0F, float(y) + 21.0F}; // native 42-pixel icons' centre
  }
  const std::array<unsigned, 2> indices{direction ? *second : *first, direction ? *first : *second};
  ItemFlight flight;
  flight.NativeCenter = points[2];
  std::array<std::array<float, 2>, 2> targets{};
  std::array<float, 2> scales{};
  for (unsigned i = 0; i < 2U; ++i) {
    const bool slot = indices[i] % 6U == 5U;
    const Part part = slot ? Slots : Items;
    auto p = points[i];
    if (slot) p = SlotPoint(p[0], p[1], indices[i] / 6U, l);
    targets[i] = Move(p[0], p[1], part, l.Parts[part]);
    scales[i] = l.Parts[part].Scale * (slot ? l.SlotContentScale : 1.0F);
  }
  const float dx = points[1][0] - points[0][0], dy = points[1][1] - points[0][1];
  const float length = dx * dx + dy * dy;
  if (length < 0.001F) return std::nullopt;
  const float t =
      std::clamp(((points[2][0] - points[0][0]) * dx + (points[2][1] - points[0][1]) * dy) / length, 0.0F, 1.0F);
  flight.Scale = scales[0] + t * (scales[1] - scales[0]);
  for (unsigned i = 0; i < 2U; ++i) flight.Center[i] = targets[0][i] + t * (targets[1][i] - targets[0][i]);
  return flight;
}
// The bow chooser's own flight and growing copy (0x0044689C/0x0044697C).
template <typename M> std::optional<ItemFlight> ArrowFlight(M &m, U32 mesh, unsigned quad, const Layout &l) {
  if (quad != 0U || !Is(m, kItems + 0x34U, 12U)) return std::nullopt;
  const auto phase = Read(m, kItems + 0x38U);
  if (phase != 3U && phase != 4U) return std::nullopt;
  const U32 glow = Read(m, kItems + 0x44U).value_or(0U);
  if (!Candidate(m, glow, 12U)) return std::nullopt;
  const U32 model = Read(m, glow + 8U).value_or(0U);
  if (!Candidate(m, model, 0x1E4U) || !Is(m, model, kModelVtable) || !Is(m, model + 4U, mesh)) return std::nullopt;
  const unsigned index = Read(m, kItems + 0x50U).value_or(24U);
  if (index >= 24U) return std::nullopt;
  ItemFlight f;
  const Part to = index % 6U == 5U ? Slots : Items;
  const auto dest = to == Slots ? SlotCenter(index / 6U, l)
                                : std::array{32.0F + 48.0F * float(index % 6U), 28.0F + 48.0F * float(index / 6U)};
  f.Center = Move(dest[0], dest[1], to, l.Parts[to]);
  f.Scale = l.Parts[to].Scale * (to == Slots ? l.SlotContentScale : 1.0F);
  if (phase == 3U) {
    // The popup origins at 0x004D4ABC, then the arrows' local offsets.
    constexpr std::array<float, 6> xs{55, 103, 151, 55, 103, 151};
    constexpr std::array<float, 4> ys{0, 48, 96, 137};
    const auto col = Read(m, kItems + 0x78U).value_or(6U), row = Read(m, kItems + 0x7CU).value_or(4U);
    const auto arrow = Read(m, kItems + 0x90U).value_or(0U), tick = Read(m, kItems + 0x80U).value_or(6U);
    if (col >= xs.size() || row >= ys.size() || tick > 5U || (arrow != 3U && (arrow < 0x38U || arrow > 0x3AU)))
      return std::nullopt;
    const auto start = Move(xs[col] + 21.0F + (arrow == 0x38U || arrow == 0x3AU ? 52.0F : 7.0F),
                            ys[row] + 21.0F + (arrow >= 0x39U ? 53.0F : 7.0F), Items, l.Parts[Items]);
    const float progress = 1.0F - std::ldexp(1.0F, -static_cast<int>(tick));
    for (unsigned i = 0; i < 2U; ++i) f.Center[i] = std::lerp(start[i], f.Center[i], progress);
    f.Scale = std::lerp(l.Parts[Items].Scale, f.Scale, progress);
  }
  return f;
}
// State 11's landing glows around their destination slots.
template <typename M> std::optional<ItemFlight> LandingGlow(M &m, U32 mesh, unsigned quad, const Layout &l) {
  if (quad != 0U || !Is(m, kItems + 0x34U, 11U)) return std::nullopt;
  for (unsigned i = 0; i < 2U; ++i) {
    const U32 owner = Read(m, kItems + 0x44U + 4U * i).value_or(0U);
    if (!Pointer(owner, 0x534U) || !ModelOf(m, Read(m, owner + 8U).value_or(0U), mesh)) continue;
    const unsigned index = Read(m, kItems + 0xB8U + 4U * i).value_or(24U);
    if (index >= 24U) return std::nullopt;
    const bool slot = index % 6U == 5U;
    const Part part = slot ? Slots : Items;
    ItemFlight f;
    auto p = slot ? kSlotCenters[index / 6U]
                  : std::array{32.0F + 48.0F * float(index % 6U), 28.0F + 48.0F * float(index / 6U)};
    if (slot) p = SlotPoint(p[0], p[1], index / 6U, l);
    f.Center = Move(p[0], p[1], part, l.Parts[part]);
    f.Scale = l.Parts[part].Scale * (slot ? l.SlotContentScale : 1.0F);
    return f;
  }
  return std::nullopt;
}

template <typename M> void WriteQuad(M &m, U32 at, const std::array<float, 12> &v) {
  for (unsigned i = 0; i < 12U; ++i) m.Write32(at + i * 4U, std::bit_cast<U32>(v[i]));
}
inline void Collapse(std::array<float, 12> &v) {
  for (unsigned i = 3; i < 12U; i += 3U) v[i] = v[0], v[i + 1] = v[1], v[i + 2] = v[2];
}
inline std::array<float, 4> Bounds(const std::array<float, 12> &v) {
  return {std::min({v[0], v[3], v[6], v[9]}), std::min({v[1], v[4], v[7], v[10]}),
          std::max({v[0], v[3], v[6], v[9]}), std::max({v[1], v[4], v[7], v[10]})};
}

// Native 0x0044C96C parks unused chest markers at (400,0) and 0x002F1444
// the boss marker at (400,240): cull them before a pose brings them back.
template <typename M> bool CopyDungeonMarkers(M &m, U32 mesh, U32 dst, U32 src, U32 bytes) {
  if (!DungeonPage(m) || bytes == 0U || bytes % 48U != 0U || bytes > 256U * 48U || !Pointer(src, bytes) ||
      !Pointer(dst, bytes))
    return false;
  U32 helper = 0U;
  for (U32 off : {0x24U, 0x2CU}) {
    const U32 owner = Read(m, kMinimap + off).value_or(0U);
    if (!Pointer(owner, 0x10U)) continue;
    const U32 model = Read(m, owner + 4U).value_or(0U), candidate = Read(m, owner + 8U).value_or(0U);
    if (ModelOf(m, model, mesh) && Is(m, candidate, bytes / 48U)) helper = candidate;
  }
  if (helper == 0U) return false;
  const U32 offsets = Read(m, helper + 0x1CU).value_or(0U);
  if (!Pointer(offsets, bytes / 6U)) return false;
  std::vector<std::array<float, 12>> quads(bytes / 48U);
  for (unsigned q = 0; q < quads.size(); ++q) {
    std::array<float, 2> offset{};
    if (!ReadFloats(m, src + q * 48U, quads[q]) || !ReadFloats(m, offsets + q * 8U, offset)) return false;
    if (offset[0] >= 400.0F || offset[1] >= 240.0F) Collapse(quads[q]);
  }
  for (U32 off = 0; off < bytes; off += 4U)
    if (!Read(m, dst + off)) return false;
  for (unsigned q = 0; q < quads.size(); ++q) WriteQuad(m, dst + q * 48U, quads[q]);
  return true;
}

// The pages' parts moved in their fresh upload, then the shared slide's
// `motion` (pause_menu.h CopyPositions; the dungeon floors' growth is the
// maps step's). Applied at the upload: the motion is the last routed
// frame's, the deferred re-animation SariaUI does at its tick is not needed
// for that one frame.
template <typename M>
bool CopyPositions(M &m, const Layout &l, U32 mesh, U32 dst, U32 src, U32 bytes, const Motion &motion) {
  if (bytes == 0U || bytes % 48U != 0U || bytes > 256U * 48U || !Pointer(src, bytes) || !Pointer(dst, bytes) ||
      !Owned(m, mesh))
    return false;
  std::vector<std::array<float, 12>> quads(bytes / 48U);
  for (unsigned q = 0; q < quads.size(); ++q)
    if (!ReadFloats(m, src + q * 48U, quads[q])) return false;
  for (U32 off = 0; off < bytes; off += 4U)
    if (!Read(m, dst + off)) return false;
  if (!Valid(l)) return false;
  const auto &poses = l.Parts;
  const unsigned count = static_cast<unsigned>(quads.size());
  const unsigned floorRows = DungeonPage(m) ? DungeonFloorRows(m) : 0U;
  const bool itemPage = ItemPage(m), gearPage = GearPage(m);
  const bool arrowChooser = itemPage && ArrowChooserMesh(m, mesh);
  const bool dungeonCursor = DungeonCursorMesh(m, mesh);
  const U32 cursor = Read(m, kGear + 0x14U).value_or(0U);
  const bool gearCursor = gearPage && Pointer(cursor, 0x38U) && Is(m, cursor, mesh);
  for (unsigned q = 0; q < count; ++q) {
    auto &v = quads[q];
    if (WorldLocationQuad(m, mesh, q, count)) {
      // The world map's entrance (state 9, 0x0042D374) offsets every
      // non-map quad by timer*18: the panel rests in place.
      if (Is(m, kMap + 0x38U, 9U)) {
        const U32 helper = Read(m, kMap + 0x10U).value_or(0U);
        const U32 offsets = Read(m, helper + 0x1CU).value_or(0U);
        std::array<float, 2> native{};
        if (ReadFloats(m, offsets + q * 8U, native) && native[0] == 0.0F && native[1] >= 0.0F && native[1] <= 90.0F)
          for (unsigned i = 1; i < 12U; i += 3U) v[i] -= native[1];
      }
      const auto b = Bounds(v);
      const bool hidden = b[0] >= 320.0F || b[1] >= 240.0F || b[2] <= 0.0F || b[3] <= 0.0F;
      if (hidden) {
        Collapse(v);
      } else {
        for (unsigned i = 0; i < 12U; i += 3U) {
          const auto p = MoveWorldLocation(v[i], v[i + 1], l);
          v[i] = p[0], v[i + 1] = p[1];
        }
      }
      WriteQuad(m, dst + q * 48U, v);
      continue;
    }
    if (const auto part = DungeonQuadPart(m, mesh, q, count)) {
      const auto b = Bounds(v);
      // Native 0x0044283C: 21..25 the stone surrounds, 26..30 their faces.
      const bool floorStone = l.HideDungeonFloorStones && count == 50U && *part == DungeonFloors && q >= 21U && q <= 30U;
      const bool hidden = *part == PartCount || floorStone || b[0] >= 320.0F || b[1] >= 240.0F || b[2] <= 0.0F ||
                          b[3] <= 0.0F;
      // The cursor corners share the selected row; markers 36/37 follow
      // their own floor.
      const unsigned selected = Read(m, kMap + 0x30U).value_or(8U);
      const unsigned row = dungeonCursor ? (*part == DungeonFloors ? selected : selected - 5U)
                                         : DungeonRow(*part, (b[1] + b[3]) * 0.5F);
      const float dy = DungeonRowShift(*part, row, l, floorRows);
      if (hidden) {
        Collapse(v);
      } else {
        for (unsigned i = 0; i < 12U; i += 3U) {
          const auto p = *part == DungeonSkulltula ? MoveDungeonSkulltula(v[i], v[i + 1], l)
                                                   : Move(v[i], v[i + 1] + dy, *part, poses[*part]);
          v[i] = p[0], v[i + 1] = p[1];
        }
        // The floor cursor is drawn smaller about its row.
        if (dungeonCursor && ((*part == DungeonFloors && row < 5U) || (*part == DungeonItems && row < 3U)) &&
            std::isfinite(l.DungeonCursorScale)) {
          const float scale = std::clamp(l.DungeonCursorScale, 0.25F, 3.0F);
          const auto center = Move(*part == DungeonFloors ? 290.0F : 32.0F,
                                   (*part == DungeonFloors ? 28.0F + 46.0F * float(row) : DungeonRowCenter(*part, row)) + dy,
                                   *part, poses[*part]);
          for (unsigned i = 0; i < 12U; i += 3U) {
            v[i] = center[0] + (v[i] - center[0]) * scale;
            v[i + 1] = center[1] + (v[i + 1] - center[1]) * scale;
          }
        }
        const auto d = PartMotion(*part, motion);
        for (unsigned i = 0; i < 12U; i += 3U) v[i] += d[0] / kScale, v[i + 1] += d[1] / kScale;
      }
      WriteQuad(m, dst + q * 48U, v);
      continue;
    }
    RestingQuad(m, mesh, q, v);
    const auto b = Bounds(v);
    const float minX = b[0], minY = b[1], maxX = b[2], maxY = b[3];
    if (itemPage && minX < 320.0F && minY < 240.0F && maxX > 0.0F && maxY > 0.0F && maxX > minX && maxY > minY) {
      auto flight = Flight(m, mesh, q, l);
      if (!flight) {
        flight = ArrowFlight(m, mesh, q, l);
        if (!flight) flight = LandingGlow(m, mesh, q, l);
        // The native rectangle helper truncates half pixels: recentre the
        // landing copy before the slot layout.
        if (flight) flight->NativeCenter = {(minX + maxX) * 0.5F, (minY + maxY) * 0.5F};
      }
      if (flight) {
        for (unsigned i = 0; i < 12U; i += 3U) {
          v[i] = flight->Center[0] + (v[i] - flight->NativeCenter[0]) * flight->Scale;
          v[i + 1] = flight->Center[1] + (v[i + 1] - flight->NativeCenter[1]) * flight->Scale;
        }
        WriteQuad(m, dst + q * 48U, v);
        continue;
      }
    }
    // The grey rail behind the three cards is not a fourth card.
    const bool rail = minY == 202.0F && maxY == 240.0F &&
                      ((minX == 64.0F && maxX == 72.0F) || (minX == 72.0F && maxX == 248.0F) ||
                       (minX == 248.0F && maxX == 256.0F));
    const float cx = (minX + maxX) * 0.5F, cy = (minY + maxY) * 0.5F;
    const Part part = arrowChooser                 ? Items
                      : itemPage && minX >= 256.0F ? Slots
                      : minY >= 198.0F             ? (cx < 64.0F ? Back : cx < 140.0F ? GearTab : cx < 198.0F ? MapTab : ItemsTab)
                      : gearPage ? (cy < 152.0F ? (cx < 160.0F ? GearLeft : GearRight)
                                                : (cx < 160.0F ? GearBottomLeft : GearBottomRight))
                                 : (itemPage ? Items : Map);
    const bool hidden = minX >= 320.0F || minY >= 240.0F || maxX <= 0.0F || maxY <= 0.0F || rail ||
                        !TabVisible(part, itemPage, gearPage) || PressedTabQuad(m, mesh, q, count) ||
                        (gearPage && GearBackground(m, mesh, q, count));
    if (hidden) {
      Collapse(v);
      WriteQuad(m, dst + q * 48U, v);
      continue;
    }
    const auto original = v;
    for (unsigned i = 0; i < 12U; i += 3U) {
      float x = original[i], y = original[i + 1];
      if (part == Slots) {
        if (maxY - minY > 100.0F) {
          if (l.Horizontal) x = 288.0F + (original[i + 1] - 120.0F), y = 120.0F - (original[i] - 288.0F);
        } else {
          const auto point = SlotPoint(x, y, Slot(cy), l);
          x = point[0], y = point[1];
        }
      }
      if (IsLowerGear(part) && l.GearVertical[part - GearBottomLeft]) {
        const auto a = kAnchors[part];
        // Turn the long strips; move each icon and its cursor as a group so
        // their art stays upright.
        if (gearCursor || maxX - minX > 60.0F) {
          x = a[0] - (original[i + 1] - a[1]), y = a[1] + original[i] - a[0];
        } else {
          const float center = GearSlotX(part, GearSlot(part, cx));
          x += a[0] - center, y += center - a[0];
        }
      }
      auto p = Move(x, y, part, poses[part]);
      if (IsTab(part)) p = Move(p[0], p[1], Tabs, poses[Tabs]);
      const auto d = PartMotion(part, motion);
      v[i] = p[0] + d[0] / kScale, v[i + 1] = p[1] + d[1] / kScale;
    }
    WriteQuad(m, dst + q * 48U, v);
  }
  return true;
}

// The item plate's mirrored halves met at U=124/256 with a bright crease,
// and the slot stones border other art: sample inside each crop.
template <typename M> bool CopyPanelUvs(M &m, U32 mesh, U32 dst, U32 src, U32 bytes) {
  if (bytes != 37U * 32U || !Pointer(src, bytes) || !Pointer(dst, bytes)) return false;
  const U32 model = Read(m, kItems + 0x20U).value_or(0U), helper = Read(m, kItems + 0x24U).value_or(0U);
  if (!Is(m, model, kModelVtable) || !Is(m, model + 4U, mesh) || !Is(m, helper, 37U) || !Is(m, helper + 0x14U, src))
    return false;
  std::array<U32, 37U * 8U> uv{};
  for (unsigned i = 0; i < uv.size(); ++i) {
    const auto word = Read(m, src + 4U * i);
    if (!word || !Read(m, dst + 4U * i)) return false;
    uv[i] = *word;
  }
  constexpr std::array<float, 16> plate{0,           1, 124.0F / 256, 1, 0, 56.0F / 256, 124.0F / 256, 56.0F / 256,
                                        124.0F / 256, 1, 0,           1, 124.0F / 256, 56.0F / 256, 0, 56.0F / 256};
  for (unsigned i = 0; i < plate.size(); ++i)
    if (uv[i] != std::bit_cast<U32>(plate[i])) return false;
  for (unsigned i : {2U, 6U, 8U, 12U}) uv[i] = std::bit_cast<U32>(123.5F / 256);
  // Native 0x0046B554: 13..16 stone surrounds, 17/18 faces, 19..24 rounds.
  for (unsigned q = 13; q <= 24U; ++q)
    for (unsigned axis = 0; axis < 2U; ++axis) {
      float lo = 1, hi = 0;
      for (unsigned v = 0; v < 4U; ++v) {
        const float f = std::bit_cast<float>(uv[q * 8U + v * 2U + axis]);
        if (!std::isfinite(f)) return false;
        lo = std::min(lo, f), hi = std::max(hi, f);
      }
      constexpr float half = 0.5F / 256;
      if (lo < 0 || hi > 1 || hi - lo < 2 * half) continue;
      for (unsigned v = 0; v < 4U; ++v) {
        auto &word = uv[q * 8U + v * 2U + axis];
        word = std::bit_cast<U32>(std::clamp(std::bit_cast<float>(word), lo + half, hi - half));
      }
    }
  for (unsigned i = 0; i < uv.size(); ++i) m.Write32(dst + 4U * i, uv[i]);
  return true;
}

// atlas_seams.h Copy for the pause pages: sprites whose crops border other
// art in the shared atlases (gear decorations, the world map's location
// plate, the dungeon's key and floor labels, the map cursors and markers,
// the location banner's parchment, the dungeon rooms).
inline bool GearDecoration(unsigned q) {
  return q == 1U || q == 2U || q == 3U || q == 6U || q == 7U || (q >= 9U && q <= 14U) || q == 16U || q == 17U ||
         q == 28U;
}
template <typename M> bool CopyDungeonRooms(M &m, U32 mesh, U32 dst, U32 src, U32 bytes) {
  if (bytes == 0U || bytes % 32U != 0U || bytes > 256U * 32U || !Pointer(src, bytes) || !Pointer(dst, bytes) ||
      (src < dst + bytes && dst < src + bytes))
    return false;
  U32 helper = 0U;
  for (unsigned floor = 0; floor < 8U; ++floor) {
    const U32 model = Read(m, 0x0055B450U + floor * 4U).value_or(0U);
    const U32 h = Read(m, 0x0055B470U + floor * 4U).value_or(0U);
    if (ModelOf(m, model, mesh) && Pointer(h, 0x20U) && Is(m, h, bytes / 32U) && Is(m, h + 0x14U, src)) {
      helper = h;
      break;
    }
  }
  if (helper == 0U) return false;
  std::array<float, 2> dimensions{};
  if (!ReadFloats(m, helper + 4U, dimensions)) return false;
  for (float d : dimensions)
    if (d < 8.0F || d > 2048.0F || std::floor(d) != d) return false;
  std::vector<U32> uv(bytes / 4U);
  for (unsigned i = 0; i < uv.size(); ++i) {
    const auto word = Read(m, src + 4U * i);
    if (!word || !Read(m, dst + 4U * i) || !std::isfinite(std::bit_cast<float>(*word))) return false;
    uv[i] = *word;
  }
  for (unsigned q = 0; q < bytes / 32U; ++q)
    for (unsigned axis = 0; axis < 2U; ++axis) {
      float lo = 1, hi = 0;
      for (unsigned v = 0; v < 4U; ++v) {
        const float value = std::bit_cast<float>(uv[q * 8U + v * 2U + axis]);
        lo = std::min(lo, value), hi = std::max(hi, value);
      }
      if (lo < 0 || hi > 1 || hi <= lo) return false;
      const float inset = std::min((hi - lo) * 0.5F, 0.5F / dimensions[axis]);
      for (unsigned v = 0; v < 4U; ++v) {
        auto &word = uv[q * 8U + v * 2U + axis];
        word = std::bit_cast<U32>(std::clamp(std::bit_cast<float>(word), lo + inset, hi - inset));
      }
    }
  for (unsigned i = 0; i < uv.size(); ++i) m.Write32(dst + 4U * i, uv[i]);
  return true;
}
template <typename M> bool CopySeams(M &m, U32 mesh, U32 dst, U32 src, U32 bytes) {
  if (CopyDungeonRooms(m, mesh, dst, src, bytes)) return true;
  if (bytes == 0U || bytes % 32U != 0U || bytes > 108U * 32U || !Pointer(src, bytes) || !Pointer(dst, bytes) ||
      (src < dst + bytes && dst < src + bytes))
    return false;
  const auto owned = [&](U32 model, U32 helper, unsigned count) {
    return bytes == count * 32U && ModelOf(m, model, mesh) && Is(m, helper, count) && Is(m, helper + 0x14U, src);
  };
  const bool world = owned(Read(m, kMap + 4U).value_or(0U), Read(m, kMap + 0x10U).value_or(0U), 30U);
  const bool dungeon = owned(Read(m, kMap + 0xCU).value_or(0U), Read(m, kMap + 0x14U).value_or(0U), 50U);
  const bool gear = owned(Read(m, kGear + 4U).value_or(0U), Read(m, kGear + 0xCU).value_or(0U), 41U);
  // The map controllers' cursor frame (0x002D1AF8) and markers (0x002D1E30)
  // share menu_cursor00 (128x128).
  const auto mapOwned = [&](U32 offset, unsigned count) {
    const U32 owner = Read(m, kMap + offset).value_or(0U);
    return Pointer(owner, 0x10U) && Is(m, owner, mesh) && Is(m, owner + 0xCU, 0U) &&
           owned(Read(m, owner + 4U).value_or(0U), Read(m, owner + 8U).value_or(0U), count);
  };
  const auto mapCursor = [&](U32 offset) {
    const U32 cursor = Read(m, kMap + offset).value_or(0U);
    return Pointer(cursor, 0x38U) && Is(m, cursor, mesh) && Is(m, cursor + 0xCU, 8U) && Is(m, cursor + 0x24U, 0U) &&
           owned(Read(m, cursor + 4U).value_or(0U), Read(m, cursor + 8U).value_or(0U), 8U);
  };
  const bool mapSprites = mapOwned(0x50U, 8U) || mapOwned(0x2CU, 25U) || mapCursor(0x1CU) || mapCursor(0x4CU);
  const U32 banner = Read(m, kAction + 0x38U).value_or(0U);
  const bool parchment = Pointer(banner, 0x18U) &&
                         owned(Read(m, banner + 0x10U).value_or(0U), Read(m, banner + 0x14U).value_or(0U), 3U);
  if (!world && !parchment && !dungeon && !mapSprites && !gear) return false;
  std::vector<U32> uv(bytes / 4U);
  for (unsigned i = 0; i < uv.size(); ++i) {
    const auto word = Read(m, src + 4U * i);
    if (!word || !Read(m, dst + 4U * i) || !std::isfinite(std::bit_cast<float>(*word))) return false;
    uv[i] = *word;
  }
  bool changed = false;
  for (unsigned q = 0; q < bytes / 32U; ++q) {
    if (parchment && q < 2U) {
      // 0x0044BD54: two mirrored 144x64 halves; column 144 is the next sprite.
      for (unsigned c = 0; c < 8U; c += 2U)
        if (uv[q * 8U + c] == std::bit_cast<U32>(144.0F / 256)) uv[q * 8U + c] = std::bit_cast<U32>(143.5F / 256), changed = true;
    } else if (mapSprites || (world && q >= 12U && q <= 17U) || (dungeon && (q == 19U || (q >= 21U && q <= 35U))) ||
               (gear && GearDecoration(q))) {
      for (unsigned axis = 0; axis < 2U; ++axis) {
        float lo = 1, hi = 0;
        for (unsigned v = 0; v < 4U; ++v) {
          const float f = std::bit_cast<float>(uv[q * 8U + v * 2U + axis]);
          lo = std::min(lo, f), hi = std::max(hi, f);
        }
        const float half = 0.5F / (mapSprites ? 128.0F : (axis ? 256.0F : 512.0F));
        if (lo < 0 || hi > 1 || hi - lo < 2 * half) continue;
        for (unsigned v = 0; v < 4U; ++v) {
          auto &u = uv[q * 8U + v * 2U + axis];
          const auto clamped = std::bit_cast<U32>(std::clamp(std::bit_cast<float>(u), lo + half, hi - half));
          changed |= u != clamped;
          u = clamped;
        }
      }
    }
  }
  if (!changed) return false;
  for (unsigned i = 0; i < uv.size(); ++i) m.Write32(dst + 4U * i, uv[i]);
  return true;
}

// Tints of the fresh colour upload: the item slot rail (quad 12) and the
// dungeon map's stone backings (quads 1/2; 0 the parchment by brightness).
inline bool TintColors(std::span<U32> colors, unsigned quad, const std::array<float, 3> &tint) {
  for (unsigned v = 0; v < 4U; ++v)
    for (unsigned c = 0; c < 3U; ++c) {
      auto &word = colors[quad * 16U + v * 4U + c];
      const float value = std::bit_cast<float>(word);
      if (!std::isfinite(value)) return false;
      word = std::bit_cast<U32>(value * tint[c]);
    }
  return true;
}
template <typename M> bool CopyColors(M &m, const Layout &l, U32 mesh, U32 dst, U32 src, U32 bytes) {
  if (!Pointer(src, bytes) || !Pointer(dst, bytes)) return false;
  std::array<std::array<float, 3>, 3> tints{};
  unsigned quads = 0U, first = 0U;
  if (bytes == 37U * 64U) {
    const U32 model = Read(m, kItems + 0x20U).value_or(0U), helper = Read(m, kItems + 0x24U).value_or(0U);
    if (!Is(m, model, kModelVtable) || !Is(m, model + 4U, mesh) || !Is(m, helper, 37U) || !Is(m, helper + 0x18U, src))
      return false;
    tints[0] = OverlayTint(l.SlotBackground);
    if (tints[0] == std::array{1.0F, 1.0F, 1.0F}) return false;
    quads = 1U, first = 12U;
  } else if (bytes == 50U * 64U) {
    if (DungeonQuadPart(m, mesh, 1U, 50U) != DungeonLeft) return false;
    if (!Is(m, Read(m, kMap + 0x14U).value_or(0U) + 0x18U, src)) return false;
    const float b = std::isfinite(l.DungeonBrightness) ? std::clamp(l.DungeonBrightness, 0.0F, 1.0F) : 1.0F;
    tints = {std::array{b, b, b}, OverlayTint(l.DungeonLeftOverlay), OverlayTint(l.DungeonRightOverlay)};
    if (tints[0] == std::array{1.0F, 1.0F, 1.0F} && tints[1] == tints[0] && tints[2] == tints[0]) return false;
    quads = 3U, first = 0U;
  } else {
    return false;
  }
  std::vector<U32> colors(bytes / 4U);
  for (unsigned i = 0; i < colors.size(); ++i) {
    const auto value = Read(m, src + i * 4U);
    if (!value || !Read(m, dst + i * 4U)) return false;
    colors[i] = *value;
  }
  for (unsigned q = 0; q < quads; ++q)
    if (!TintColors(std::span<U32>(colors), first + q, tints[q])) return false;
  for (unsigned i = 0; i < colors.size(); ++i) m.Write32(dst + i * 4U, colors[i]);
  return true;
}

// A stream's upload slot, as the upload functions compute it: the mesh's
// next rotating buffer ((+0x124 + 1) % +0x128) at +0x1A0, the descriptor's
// vertex count ([[mesh]] + 0xC, 0 meaning 4) and flags (+0x1C): positions
// first, then UVs unless flag 0x80, then colours unless 0x10 is set for UVs.
enum class Stream : std::uint8_t { Positions, Uvs, Colors };
struct UploadSlot {
  U32 Destination = 0U;
  U32 Capacity = 0U;
};
template <typename M> std::optional<UploadSlot> SlotOf(M &m, U32 mesh, Stream stream) {
  const U32 descriptor = Read(m, mesh).value_or(0U);
  if (!Pointer(mesh, 0x1A8U) || !Pointer(descriptor, 0x20U)) return std::nullopt;
  const auto countWord = Read(m, descriptor + 0xCU), flags = Read(m, descriptor + 0x1CU);
  const auto current = Read(m, mesh + 0x124U), buffers = Read(m, mesh + 0x128U);
  if (!countWord || !flags || !current || !buffers || *buffers == 0U || *buffers > 8U ||
      static_cast<std::int32_t>(*current) < -1)
    return std::nullopt;
  const U32 index = static_cast<U32>((static_cast<std::int32_t>(*current) + 1) % static_cast<std::int32_t>(*buffers));
  const U32 base = Read(m, mesh + 0x1A0U + index * 4U).value_or(0U);
  if (base == 0U) return std::nullopt;
  const U32 count = *countWord == 0U ? 4U : *countWord;
  UploadSlot slot;
  switch (stream) {
  case Stream::Positions:
    slot = {base, count * 12U};
    break;
  case Stream::Uvs:
    slot = {base + count * 12U + ((*flags & 0x80U) != 0U ? 0U : count * 12U), (*flags & 0x10U) != 0U ? 0U : count * 8U};
    break;
  case Stream::Colors:
    slot = {base + count * 12U + ((*flags & 0x80U) != 0U ? 0U : count * 12U) + ((*flags & 0x10U) != 0U ? 0U : count * 8U),
            (*flags & 0x08U) != 0U ? 0U : count * 16U};
    break;
  }
  return slot;
}

// screen_model_hooks.h: the description's elements of the message.
template <typename M> std::optional<unsigned> MessageElement(M &m, U32 model) {
  if (!IsModel(m, model) || !Is(m, kMessage, 0x004ED0A0U)) return std::nullopt;
  const U32 state = Read(m, kMessage + 0xF38U).value_or(0U) & 255U;
  if (state == 0U || state == 1U || state == 14U || state == 15U) return std::nullopt;
  for (unsigned i = 0; i < 256U; ++i) {
    const U32 pane = Read(m, kMessage + 0x568U + i * 4U).value_or(0U);
    if (!Pointer(pane, 0xB4U) || !Is(m, pane, 0x004ED234U) || !Is(m, pane + 4U, kMessage + 0x168U)) continue;
    if (!Is(m, pane + 0x64U, model) && !Is(m, pane + 0x68U, model)) continue;
    return i;
  }
  const U32 text = Read(m, kMessage + 0x974U).value_or(0U);
  if (!Pointer(text, 0x534U) || Is(m, kMessage + 0x978U, 0xFFFFFFFFU)) return std::nullopt;
  if (Is(m, text + 8U, model)) return 256U;
  const U32 count = Read(m, text + 0x224U).value_or(0U);
  if (count > 128U) return std::nullopt;
  for (unsigned i = 0; i < count; ++i) {
    const U32 entry = Read(m, text + 0xCU + i * 4U).value_or(0U);
    if (Pointer(entry, 0x14U) && Is(m, entry + 0x10U, model)) return 256U;
  }
  return std::nullopt;
}

struct Transform {
  float X = 0.0F, Y = 0.0F, ScaleX = 1.0F, ScaleY = 1.0F, AnchorX = 0.0F, AnchorY = 0.0F;
};
// screen_model_hooks.h Apply: composed into the draw's fresh view copy.
template <typename M> bool Apply(M &m, U32 view, const Transform &t) {
  std::array<float, 12> v{};
  if (!ReadFloats(m, view, v)) return false;
  const float tx = t.X + t.AnchorX * (1.0F - t.ScaleX), ty = t.Y + t.AnchorY * (1.0F - t.ScaleY);
  for (unsigned row = 0; row < 3U; ++row) {
    const unsigned i = row * 4U;
    v[i + 3] += v[i] * tx + v[i + 1] * ty;
    v[i] *= t.ScaleX;
    v[i + 1] *= t.ScaleY;
  }
  for (unsigned i = 0; i < 12U; ++i) m.Write32(view + i * 4U, std::bit_cast<U32>(v[i]));
  return true;
}
// screen_model_hooks.h Select + ScaleBox for the description (its pose,
// the textbox width): the plate scaled about the background's centre.
template <typename M> std::optional<Transform> DescriptionTransform(M &m, U32 model, const Pose &box, float width) {
  if (!Valid(box) || !std::isfinite(width) || width < 1.0F || width > 3.0F) return std::nullopt;
  if (box.X == 0.0F && box.Y == 0.0F && width == 1.0F && box.Scale == 1.0F) return std::nullopt;
  const auto element = MessageElement(m, model);
  if (!element) return std::nullopt;
  if (*element == 256U && box.X == 0.0F && box.Y == 0.0F && box.Scale == 1.0F) return std::nullopt;
  std::array<float, 12> origin{};
  if (!ReadFloats(m, model + 0xCU, origin)) return std::nullopt;
  Transform t{box.X, box.Y, 1.0F, 1.0F, origin[3], origin[7]};
  if (*element == 1U) t.ScaleX = width;
  if (box.Scale == 1.0F) return t;
  const U32 plate = Read(m, kMessage + 0x56CU).value_or(0U);
  if (!Pointer(plate, 0xB4U) || !Is(m, plate, 0x004ED234U) || !Is(m, plate + 4U, kMessage + 0x168U))
    return std::nullopt;
  const U32 background = Read(m, plate + 0x64U).value_or(0U);
  if (!IsModel(m, background)) return std::nullopt;
  std::array<float, 12> center{};
  if (!ReadFloats(m, background + 0xCU, center)) return std::nullopt;
  t.X = box.X + box.Scale * (t.X - box.X + (1.0F - t.ScaleX) * (origin[3] - center[3]));
  t.Y = box.Y + box.Scale * (t.Y - box.Y + (1.0F - t.ScaleY) * (origin[7] - center[7]));
  t.ScaleX *= box.Scale;
  t.ScaleY *= box.Scale;
  t.AnchorX = center[3];
  t.AnchorY = center[7];
  return t;
}

// The preview's freshly composed matrix (a perspective view down -Z):
// moved and scaled, its rotation and animation kept. Master Quest mirrors
// the projection, so its X offset is reversed.
template <typename M> bool PreviewMatrix(M &m, U32 owner, U32 model, U32 matrix, const Pose &p) {
  if (!Valid(p) || !Is(m, kAction + 0x34U, owner) || !Pointer(owner, 0x120U) ||
      (!Is(m, owner + 0xFCU, model) && !Is(m, owner + 0x100U, model)))
    return false;
  std::array<float, 12> v{};
  if (!ReadFloats(m, matrix, v)) return false;
  const float units = std::abs(v[11]) * 2.0F * 0.5773502692F / 240.0F;
  const bool mirrored = ((Read(m, kSave + 0xCU).value_or(0U) >> 16) & 255U) != 0U;
  v[3] += (mirrored ? -p.X : p.X) * units;
  v[7] -= p.Y * units;
  for (unsigned row = 0; row < 3U; ++row)
    for (unsigned col = 0; col < 3U; ++col) v[row * 4U + col] *= p.Scale;
  for (unsigned i = 0; i < 12U; ++i) m.Write32(matrix + i * 4U, std::bit_cast<U32>(v[i]));
  return true;
}

// Gear's cursor targets in the moved layout (their native boxes at
// 0x00504BD4.. carry a seven-pixel inset), and the nearest one along a
// direction (HID bits after the native key repeat).
using GearPoints = std::array<std::array<float, 2>, 27>;
template <typename M> std::optional<GearPoints> GearFocusPoints(M &m, const Layout &l) {
  GearPoints points{};
  constexpr std::array<U32, 4> tables{0x00504BD4U, 0x00504C40U, 0x00504CACU, 0x00504D18U};
  for (unsigned i = 0; i < points.size(); ++i) {
    std::array<float, 4> box{};
    for (unsigned k = 0; k < 4U; ++k) {
      const auto word = Read(m, tables[k] + i * 4U);
      if (!word) return std::nullopt;
      box[k] = std::bit_cast<float>(*word);
      if (!std::isfinite(box[k])) return std::nullopt;
    }
    if (box[0] < 0 || box[0] > 320 || box[1] < 0 || box[1] > 240 || box[2] <= 0 || box[2] > 100 || box[3] <= 0 ||
        box[3] > 100)
      return std::nullopt;
    float x = box[0] + box[2] / 2 + 7, y = box[1] + box[3] / 2 + 7;
    const Part part = i < 9U ? GearRight : i >= 19U && i <= 21U ? GearBottomLeft : i >= 22U && i <= 25U ? GearBottomRight : GearLeft;
    if (IsLowerGear(part) && l.GearVertical[part - GearBottomLeft]) {
      const auto a = kAnchors[part];
      const float oldX = x;
      x = a[0] - (y - a[1]), y = a[1] + oldX - a[0];
    }
    points[i] = Move(x, y, part, l.Parts[part]);
  }
  return points;
}
inline U32 GearNeighbor(const GearPoints &points, U32 selected, U32 keys) {
  if (selected >= points.size()) return 0xFFFFFFFFU;
  float dx = float((keys & 0x10U) != 0U) - float((keys & 0x20U) != 0U);
  float dy = float((keys & 0x80U) != 0U) - float((keys & 0x40U) != 0U);
  const float length = std::sqrt(dx * dx + dy * dy);
  if (length == 0.0F) return 0xFFFFFFFFU;
  dx /= length, dy /= length;
  float best = 1e9F;
  U32 next = 0xFFFFFFFFU;
  for (U32 i = 0; i < points.size(); ++i) {
    if (i == selected) continue;
    const float x = points[i][0] - points[selected][0], y = points[i][1] - points[selected][1];
    const float forward = x * dx + y * dy, side = std::abs(x * dy - y * dx);
    if (forward <= 0.5F || side > 2.0F * forward) continue;
    const float score = forward + 2.0F * side + side * side / forward;
    if (score < best) best = score, next = i;
  }
  return next; // at an outer edge the selection stays
}
inline bool GearNavigationChanged(const Layout &l) {
  if (l.GearVertical[0] || l.GearVertical[1]) return true;
  for (Part p : {GearLeft, GearRight, GearBottomLeft, GearBottomRight})
    if (l.Parts[p].X != 0.0F || l.Parts[p].Y != 0.0F || l.Parts[p].Scale != 1.0F) return true;
  return false;
}
// The Items cursor in the slot-row layout: the slots are a row above the
// five-column grid.
inline std::array<U32, 2> HorizontalItemStep(U32 x, U32 y, U32 direction) {
  U32 nx = x, ny = y;
  if (x == 5U) {
    if ((direction & 0x80U) != 0U) nx = (y * 4U + 1U) / 3U, ny = 0U;
    else if ((direction & 0x20U) != 0U) ny = (y + 3U) % 4U;
    else if ((direction & 0x10U) != 0U) ny = (y + 1U) % 4U;
  } else {
    if ((direction & 0x40U) != 0U) {
      if (y != 0U) --ny;
      else nx = 5U, ny = (x * 3U + 2U) / 4U;
    } else if ((direction & 0x80U) != 0U) ny = (y + 1U) % 4U;
    else if ((direction & 0x20U) != 0U) nx = (x + 4U) % 5U;
    else if ((direction & 0x10U) != 0U) nx = (x + 1U) % 5U;
  }
  return {nx, ny};
}

// pause_header.h: the green header, the Items atlas's rotated 240x64 crop
// (its UV helper's entry 12) tiled 40 high across the upper screen at
// `top`, tinted by header_overlay. Built in upper-screen units, then given in
// the routed page's units (its view adds kScale and kOffsetY back), and
// wider than 400 so the 16:9 view is covered too.
inline constexpr float kHeaderHeight = 40.0F, kHeaderTile = 240.0F * kHeaderHeight / 64.0F;
inline constexpr float kHeaderLeft = -120.0F, kHeaderRight = 520.0F;
inline constexpr unsigned kHeaderQuads = 5U;  // ceil((520 + 120) / 150)
inline constexpr std::array<float, 3> kHeaderTint{0.5607843F, 0.6705883F, 0.2627451F};
inline constexpr float kHeaderY = -11.0F;
template <unsigned Capacity>
bool HeaderGeometry(GuestUi::QuadGeometry<Capacity> &g, float top, const std::array<float, 8> &atlas) {
  static_assert(Capacity >= kHeaderQuads);
  std::array<float, 2> lo{1, 1}, hi{0, 0};
  for (unsigned v = 0; v < 4U; ++v)
    for (unsigned a = 0; a < 2U; ++a) {
      if (!std::isfinite(atlas[v * 2U + a])) return false;
      lo[a] = std::min(lo[a], atlas[v * 2U + a]);
      hi[a] = std::max(hi[a], atlas[v * 2U + a]);
    }
  const auto page = [](float x, float y) {
    return std::array<float, 2>{160.0F + (x - 200.0F) / kScale, 120.0F + (y - 120.0F - kOffsetY) / kScale};
  };
  constexpr float halfTexel = 0.5F / 256.0F;
  g.Count = 0U;
  for (unsigned q = 0; q < kHeaderQuads; ++q) {
    const float x = kHeaderLeft + float(q) * kHeaderTile, right = std::min(x + kHeaderTile, kHeaderRight);
    const auto bl = page(x, top + kHeaderHeight), tl = page(x, top);
    const auto br = page(right, top + kHeaderHeight), tr = page(right, top);
    // Its vertex order: (left, bottom), (left, top), (right, bottom), (right, top).
    const std::array<float, 12> v{bl[0], bl[1], 0, tl[0], tl[1], 0, br[0], br[1], 0, tr[0], tr[1], 0};
    const float fraction = std::clamp((right - x) / kHeaderTile, 0.0F, 1.0F);
    auto uv = atlas;
    for (unsigned i = 0; i < 4U; ++i) uv[4U + i] = atlas[i] + (atlas[4U + i] - atlas[i]) * fraction;
    // Texel centres of the crop: no neighbouring sprite at the seams.
    for (unsigned i = 0; i < 8U; ++i)
      if (hi[i % 2U] - lo[i % 2U] >= 2.0F * halfTexel)
        uv[i] = std::clamp(uv[i], lo[i % 2U] + halfTexel, hi[i % 2U] - halfTexel);
    std::copy(v.begin(), v.end(), g.Positions.begin() + q * 12U);
    std::copy(uv.begin(), uv.end(), g.Uvs.begin() + q * 8U);
    for (unsigned i = 0; i < 16U; ++i) g.Colors[q * 16U + i] = i % 4U == 3U ? 1.0F : kHeaderTint[i % 4U];
    ++g.Count;
  }
  return true;
}
// Its slide: the shared one's easing, the whole travel above.
inline constexpr float kHeaderTravel = kHeaderHeight;
inline float HeaderOffset(float progress) { return -kHeaderTravel * Remaining(progress); }
inline float TransitionSeconds(const Layout &l) {
  return std::isfinite(l.TransitionSeconds) ? std::clamp(l.TransitionSeconds, 0.02F, 2.0F) : 0.108F;
}

// pause_shadow.h Bounds: `count` vertices through a model's matrix (page
// units).
template <typename M>
std::optional<SariaPauseShadow::Rect> ModelBounds(M &m, U32 vertices, U32 count, U32 model) {
  if (count == 0U || count > 256U || !Pointer(vertices, count * 12U)) return std::nullopt;
  std::array<float, 12> matrix{};
  if (!ReadFloats(m, model + 0xCU, matrix)) return std::nullopt;
  SariaPauseShadow::Rect b{1e9F, 1e9F, -1e9F, -1e9F};
  for (U32 i = 0; i < count; ++i) {
    std::array<float, 3> v{};
    if (!ReadFloats(m, vertices + i * 12U, v)) return std::nullopt;
    const float x = matrix[0] * v[0] + matrix[1] * v[1] + matrix[2] * v[2] + matrix[3];
    const float y = matrix[4] * v[0] + matrix[5] * v[1] + matrix[6] * v[2] + matrix[7];
    b.Left = std::min(b.Left, x), b.Right = std::max(b.Right, x);
    b.Top = std::min(b.Top, y), b.Bottom = std::max(b.Bottom, y);
  }
  return b;
}
// The vertex buffer the GPU draws this frame (a descriptor's own positions
// can point to expired stack).
template <typename M> U32 LiveVertices(M &m, U32 mesh) {
  const U32 current = Read(m, mesh + 0x124U).value_or(2U);
  return current < 2U ? Read(m, mesh + 0x1A0U + 4U * current).value_or(0U) : 0U;
}

// The Items plate's ring and the slot row's bottom shadow (pause_shadow.h
// ItemPanel and the slots' edge), from the native vertices at rest moved
// as their uploads are.
template <typename M, unsigned N>
void ItemShadows(M &m, GuestUi::QuadGeometry<N> &g, const Layout &l, const Motion &motion) {
  namespace S = SariaPauseShadow;
  const U32 helper = Read(m, kItems + 0x24U).value_or(0U), model = Read(m, kItems + 0x20U).value_or(0U);
  const U32 vertices = Read(m, helper + 0x10U).value_or(0U), colors = Read(m, helper + 0x18U).value_or(0U);
  const U32 mesh = Read(m, model + 4U).value_or(0U);
  std::array<float, 12> matrix{};
  if (!Is(m, helper, 37U) || !ReadFloats(m, model + 0xCU, matrix)) return;
  const auto transform = [&](std::array<float, 2> p, float z) {
    return std::array{matrix[0] * p[0] + matrix[1] * p[1] + matrix[2] * z + matrix[3],
                      matrix[4] * p[0] + matrix[5] * p[1] + matrix[6] * z + matrix[7]};
  };
  const auto onScreen = [](const std::array<float, 4> &b) {
    return b[0] < 320.0F && b[1] < 240.0F && b[2] > 0.0F && b[3] > 0.0F && b[2] > b[0] && b[3] > b[1];
  };
  const auto extend = [](S::Rect &r, std::array<float, 2> p) {
    r.Left = std::min(r.Left, p[0]), r.Right = std::max(r.Right, p[0]);
    r.Top = std::min(r.Top, p[1]), r.Bottom = std::max(r.Bottom, p[1]);
  };
  // The plate, quads 0 and 1.
  S::Rect plate{1e9F, 1e9F, -1e9F, -1e9F};
  float alpha = 1.0F;
  bool valid = true;
  for (unsigned q = 0; q < 2U && valid; ++q) {
    std::array<float, 12> v{};
    std::array<float, 16> rgba{};
    valid = ReadFloats(m, vertices + q * 48U, v) && ReadFloats(m, colors + q * 64U, rgba);
    if (!valid) break;
    RestingQuad(m, mesh, q, v);
    valid = onScreen(Bounds(v));
    for (unsigned i = 0; valid && i < 4U; ++i) {
      alpha = std::min(alpha, std::clamp(rgba[i * 4U + 3U], 0.0F, 1.0F));
      extend(plate, transform(AnimatedMove(v[i * 3U], v[i * 3U + 1U], Items, l.Parts[Items], motion), v[i * 3U + 2U]));
    }
  }
  if (valid)
    S::Perimeter(g, S::ToTop(plate), S::kDepth * ShadowWidth(l.ItemsShadow) * kScale * l.Parts[Items].Scale,
                 ShadowOpacity(l.ItemsShadow) * alpha);
  // The slot row's rail, quad 12: a shadow under its bottom edge.
  std::array<float, 12> v{};
  std::array<float, 16> rgba{};
  if (!ReadFloats(m, vertices + 12U * 48U, v) || !ReadFloats(m, colors + 12U * 64U, rgba)) return;
  RestingQuad(m, mesh, 12U, v);
  if (!onScreen(Bounds(v))) return;
  const float railAlpha = std::clamp((rgba[3] + rgba[7] + rgba[11] + rgba[15]) * 0.25F, 0.0F, 1.0F);
  S::Rect rail{1e9F, 1e9F, -1e9F, -1e9F};
  for (unsigned i = 0; i < 12U; i += 3U) {
    float x = v[i], y = v[i + 1U];
    if (l.Horizontal) x = 288.0F + (v[i + 1U] - 120.0F), y = 120.0F - (v[i] - 288.0F);
    extend(rail, transform(AnimatedMove(x, y, Slots, l.Parts[Slots], motion), 0.0F));
  }
  const auto box = S::ToTop(rail);
  S::Add(g, {box.Left, box.Bottom, box.Right, box.Bottom + S::kDepth * ShadowWidth(l.SlotsShadow) * kScale * l.Parts[Slots].Scale},
         ShadowOpacity(l.SlotsShadow) * railAlpha);
}

// pause_shadow.h Panels: the map pages' background shades; elsewhere the
// bottom gradient, the brown panel's shade and edge, the gear panels' rings
// or the Items plate's and the slot row's shadows. `visibility` the slide's
// progress. In the routed page's units. (SariaUI also cuts the gradient
// where the description's plate covers it; the plate is drawn later over
// it, so that is left out.)
using PanelShadowGeometry = GuestUi::QuadGeometry<SariaPauseShadow::kPanelQuads>;
template <typename M>
PanelShadowGeometry PanelShadows(M &m, const Layout &l, const Motion &motion, float visibility) {
  namespace S = SariaPauseShadow;
  PanelShadowGeometry g;
  const U32 background = Read(m, kUi + 0x10U).value_or(0U), mesh = Read(m, background + 4U).value_or(0U);
  const U32 descriptor = Read(m, mesh).value_or(0U);
  const auto bounds = ModelBounds(m, LiveVertices(m, mesh), Read(m, descriptor + 0xCU).value_or(4U), background);
  if (MapPage(m)) {
    if (bounds) {
      const bool dungeon = DungeonPage(m);
      for (unsigned side = 0; side < 2U; ++side) {
        const auto &pose = l.MapBackgrounds[side];
        auto box = S::ToTop(*bounds, pose);
        box.Top -= 240.0F * kScale * pose.Scale;
        S::Add(g, box, dungeon ? l.DungeonBackgroundDarkness[side] : l.MapBackgroundDarkness[side], false, true);
      }
    }
    S::ToPage(g);
    return g;
  }
  S::Rect brown{};
  if (bounds) {
    auto pose = l.Parts[Background];
    pose.X += motion.X;
    brown = S::ToTop(*bounds, pose);
    if (l.StackBackground) brown.Top -= 240.0F * kScale * pose.Scale;
  }
  S::BottomGradient(g, l, kHeaderLeft, kHeaderRight, visibility, brown);
  S::BrownPanel(g, l, brown);
  if (GearPage(m)) {
    const U32 helper = Read(m, kGear + 0xCU).value_or(0U);
    std::array<float, 4> color{};
    if (Is(m, helper, 41U) && ReadFloats(m, Read(m, helper + 0x18U).value_or(0U), color))
      S::GearPanels(g, l, std::clamp(color[3], 0.0F, 1.0F), motion.X);
  }
  if (ItemPage(m)) ItemShadows(m, g, l, motion);
  S::ToPage(g);
  return g;
}

// pause_shadow.h Panels under the save menu: one dark rectangle over the
// whole 16:9 view at `opacity`. In the routed page's units.
inline PanelShadowGeometry SaveBackdrop(float opacity) {
  PanelShadowGeometry g;
  SariaPauseShadow::Add(g, {kHeaderLeft, 0.0F, kHeaderRight, 240.0F}, opacity, false, true);
  SariaPauseShadow::ToPage(g);
  return g;
}

// pause_shadow.h TabHook: the page cards' stones (Items quads 9 and 11,
// Gear 21 and 23) as soft black copies from the live buffer, so they follow
// their moved, sliding cards. In the routed page's units.
using TabShadowGeometry = GuestUi::QuadGeometry<SariaPauseShadow::kTabQuads>;
template <typename M> TabShadowGeometry TabShadows(M &m, const Layout &l, bool items) {
  TabShadowGeometry g;
  const U32 root = items ? kItems : kGear, count = items ? 37U : 41U;
  const U32 mesh = Read(m, root + (items ? 0x1CU : 0U)).value_or(0U);
  const U32 model = Read(m, root + (items ? 0x20U : 4U)).value_or(0U);
  const U32 helper = Read(m, root + (items ? 0x24U : 0xCU)).value_or(0U);
  if (!ModelOf(m, model, mesh) || !Is(m, helper, count)) return g;
  const U32 live = LiveVertices(m, mesh);
  std::array<float, 12> matrix{};
  if (!Is(m, Read(m, mesh).value_or(0U) + 0xCU, count * 4U) || !Pointer(live, count * 144U) ||
      !ReadFloats(m, model + 0xCU, matrix))
    return g;
  for (const unsigned q : items ? std::array{9U, 11U} : std::array{21U, 23U}) {
    std::array<float, 12> p{};
    std::array<float, 8> uv{};
    std::array<float, 16> color{};
    if (!ReadFloats(m, live + q * 48U, p) || !ReadFloats(m, live + count * 48U + q * 32U, uv) ||
        !ReadFloats(m, live + count * 80U + q * 64U, color))
      return {};
    const auto b = Bounds(p);
    if (b[2] <= b[0] || b[3] <= b[1]) continue; // a parked card, collapsed
    for (unsigned i = 0; i < 12U; i += 3U) {
      const float x = matrix[0] * p[i] + matrix[1] * p[i + 1U] + matrix[2] * p[i + 2U] + matrix[3];
      const float y = matrix[4] * p[i] + matrix[5] * p[i + 1U] + matrix[6] * p[i + 2U] + matrix[7];
      p[i] = x, p[i + 1U] = y, p[i + 2U] = 0.0F;
    }
    SariaPauseShadow::TabCopies(g, p, uv, color, l.PageTabShadow);
  }
  return g;
}

} // namespace SariaPauseDetail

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
  const SariaPause::Layout &Layout() const noexcept { return mLayout; }
  // The save menu's throbber (oot3d_saria_save_loading.h): its art and pose.
  void SetThrobber(std::vector<U32> pixels, SariaSaveLoading::Pose pose) { mThrobber.SetArt(std::move(pixels), pose); }

  template <typename M> bool CodeMatches(M &m) {
    if (mCode == Code::Unchecked) {
      mCode = Code::Matches;
      for (const auto &word : kSariaPauseCode)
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
      } else if (stream == Stream::Positions)
        copied = CopyDungeonMarkers(m, mesh, slot->Destination, src, bytes) ||
                 CopyPositions(m, mLayout, mesh, slot->Destination, src, bytes, CurrentMotion(m));
      else if (stream == Stream::Uvs)
        copied = CopyPanelUvs(m, mesh, slot->Destination, src, bytes) ||
                 CopySeams(m, mesh, slot->Destination, src, bytes);
      else
        copied = CopyColors(m, mLayout, mesh, slot->Destination, src, bytes);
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
      if (!mDrawing || !compiled) return std::nullopt;
      if (const auto first = GearPanelBegin(state, m)) return first;
      return BeginTabShadow(state, m, false, kSariaPauseGearPanelPc);
    case kSariaPausePreviewPc:
      PreviewMatrix(m, state.r[4], Read(m, state.r[6] + 0xFCU).value_or(0U), state.r[8],
                    mLayout.Parts[SariaPause::Preview]);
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
      // The save menu's backdrop replaces the brown background (pause_header.h
      // NativeDraw): its draw is collapsed to nothing.
      if (save && Is(m, kUi + 0x10U, model)) return HideModel(m, view);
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
      // No page title over the save menu (its hide_header).
      if (SariaSave::HideHeader(m, mSaveLayout)) return HideModel(m, view);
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
    mDescription = {};
    mQuitBackdrop.Forget();
    mThrobber.Forget();
    mSaveFocus = {};
    mSaveClock.reset();
    mArmed = mRouted = mDrawing = mQueueCalled = mBackgroundPending = mBackgroundCopy = false;
    mTitlePending = mTitleRedraw = false;
    mBackgroundIndex = 0U;
    ResetHeader();
  }
  float HeaderProgress() const noexcept { return mHeaderProgress; }
  // The shared slide's offsets for the page open now.
  template <typename M> SariaPause::Motion CurrentMotion(M &m) const {
    return SariaPause::SlideMotion(mTravels, mHeaderProgress, SariaPauseDetail::MapPage(m),
                                   SariaPauseDetail::DungeonPage(m), HeaderShift());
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
    if (open && page != Page::None) {
      if (mHeaderPage != Page::None && page != mHeaderPage) mHeaderProgress = 1.0F;
      mHeaderPage = page;
    }
    const float step = std::clamp(elapsed, 0.0F, 0.05F) / TransitionSeconds(mLayout);
    mHeaderProgress = std::clamp(mHeaderProgress + (open ? step : -step), 0.0F, 1.0F);
    mClosing = !open;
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
  // routed PauseUi_Draw, so its span is the pages'), the header's shadow and
  // the header mesh, then the page title drawn again over it; each call
  // returns here.
  template <typename M> std::optional<U32> Header(oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    using namespace SariaPauseDetail;
    if (mThrobber.Pending()) return mThrobber.Resume(m, state);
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
      return std::nullopt;
    }
    // The save menu's throbber while it writes (save_loading.h), then the
    // block runs.
    if (mDrawing && compiled && Routable(m))
      if (const auto first = SaveThrobber(state, m)) return first;
    if (!mDrawing || !compiled || !Routable(m) || SariaSave::HideHeader(m, mSaveLayout)) return std::nullopt;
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
    if (!IsModel(m, title)) return std::nullopt;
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
  SariaPauseDescription mDescription;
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
