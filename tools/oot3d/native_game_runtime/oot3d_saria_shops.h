// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the shops' prompts. Ported
// from the presentation part of SariaUI's shop_controls.h (tgacquin/
// oot3d-sariaui 40703bf5, GPL-2.0-or-later) with its shipped
// presentation.ini [HUD] values; the EUR addresses equal the USA ones below
// 0x00419EC8 (the area title's caller moved +0x20).
//  - The shared sprite rectangle (0x00347790, its site 2 the call at
//    0x0034785C, hooked at that call's block 0x0034783C where the float
//    rectangle is already at sp+0x14): a shop's left/right arrow and stick
//    prompts (the eight calls of 0x0032CECC from 0x0035DE38..0x0035E02C)
//    move 9 units outwards; the area title (its caller 0x00479524) is drawn
//    74 units higher and at 0.94 of its size.
//  - The gold bracket of every shop (0x0035E04C, its site 16): while a
//    shelf pans and the moment it settles the native item's world position
//    routine (0x0034E27C) runs first with the bracket shown, so the bracket
//    follows the new item at once instead of an update later.
// Not ported (controls, not presentation): its shelf pans, faster camera
// approach, stick/D-pad shelf input and description timing.

#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace Oot3dNativeGame {

inline constexpr std::uint32_t kSariaShopsRectPc = 0x0034783CU;    // vmov.f32 s0, s16 before bl 0x002D04C0
inline constexpr std::uint32_t kSariaShopsBracketPc = 0x0035E04CU; // cmp r3, #0; bxeq lr
inline constexpr std::uint32_t kSariaShopsItemPosition = 0x0034E27CU;
inline constexpr std::array<std::uint32_t, 2> kSariaShopsHookPcs{kSariaShopsRectPc, kSariaShopsBracketPc};
inline bool IsSariaShopsHookPc(std::uint32_t pc) { return pc == kSariaShopsRectPc || pc == kSariaShopsBracketPc; }

namespace SariaShops {

using U32 = std::uint32_t;

inline constexpr U32 kPlayPointer = 0x005043E0U;
inline constexpr U32 kShopActorUpdate = 0x00103C70U;
inline constexpr U32 kPromptHelperReturn = 0x0032D144U; // the prompts' sprite call returns here
inline constexpr U32 kAreaTitleReturn = 0x00479524U;
inline constexpr U32 kAreaTitleOrigin = 0x0050C8E8U;
// The eight prompt calls (mirrored arrows then sticks, then normal ones).
inline constexpr std::array<U32, 8> kPromptCalls{0x0035DE38U, 0x0035DE80U, 0x0035DEC8U, 0x0035DF10U,
                                                 0x0035DF60U, 0x0035DFA4U, 0x0035DFE8U, 0x0035E02CU};

struct CodeWord {
  U32 Address, Word;
};
// The EUR words assumed (shop_controls.h CodeMatches' part for these
// sites, translated, and the hooks' blocks).
inline constexpr std::array<CodeWord, 28> kCode{{
    {0x0034783CU, 0xEEB00A48U}, {0x00347848U, 0xE28D3014U}, {0x0034785CU, 0xEBFE2317U},
    {0x00347860U, 0xE28DD024U}, {0x00347790U, 0xE92D43F0U}, {0x003477A0U, 0xED2D8B02U},
    {0x003477A4U, 0xE24DD024U}, {0x0032CECCU, 0xE92D40F0U}, {0x0032CED0U, 0xED2D8B06U},
    {0x0032CED4U, 0xE24DD05CU}, {0x0032D140U, 0xEB006992U}, {0x00479520U, 0xEBFB389AU},
    {0x00479548U, 0x0050C8E8U}, {0x0035E04CU, 0xE3530000U}, {0x0035E050U, 0x012FFF1EU},
    {0x0034E27CU, 0xE52D4004U}, {0x0034E280U, 0xE5D122FAU}, {0x00103C70U, 0xE92D47F0U},
    {0x0035DE38U, 0xEBFF3C23U}, {0x0035DE80U, 0xEBFF3C11U}, {0x0035DEC8U, 0xEBFF3BFFU},
    {0x0035DF10U, 0xEBFF3BEDU}, {0x0035DF60U, 0xEBFF3BD9U}, {0x0035DFA4U, 0xEBFF3BC8U},
    {0x0035DFE8U, 0xEBFF3BB7U}, {0x0035E02CU, 0xEBFF3BA6U}, {0x004792CCU, 0xE1A04001U},
    {0x00479484U, 0xE5932054U},
}};

inline bool Pointer(U32 address, U32 bytes) {
  return address >= 0x00100000U && (address & 3U) == 0U && address <= 0x3FFFFFFFU - bytes;
}
template <typename M> std::optional<U32> Read(M &m, U32 address) {
  U32 value = 0U;
  if (!m.Read32(address, &value)) return std::nullopt;
  return value;
}

// presentation.ini [HUD]: shop_prompts left/right x, area_titles.
struct Layout {
  std::array<std::array<float, 2>, 2> PromptOffsets{{{-9.0F, 0.0F}, {9.0F, 0.0F}}};
  bool RepositionAreaTitles = true;
  float AreaTitleY = -74.0F, AreaTitleScale = 0.94F;
};

// A shop keeper (actor 0x3D with its update).
template <typename M> bool Actor(M &m, U32 actor) {
  return Pointer(actor, 0x584U) && (Read(m, actor).value_or(~0U) & 0xFFFFU) == 0x3DU &&
         Read(m, actor + 0x228U) == kShopActorUpdate;
}

// user_hud.h AreaTitleY: area titles are drawn at y 192 (scenes up to 0x18
// and cutscenes use 120, kept).
inline int AreaTitleY(int nativeY, bool enabled, float offset) {
  if (nativeY != 192 || !enabled || !std::isfinite(offset)) return nativeY;
  return nativeY + int(std::lround(std::clamp(offset, -240.0F, 240.0F)));
}

// shop_controls.h PlaceAreaTitle: the title's fresh rectangle resized about
// its centre and moved (signed edges recovered from the saved r5..r7).
template <typename M> void PlaceAreaTitle(M &m, U32 sp, U32 rect, const Layout &l) {
  const U32 title = Read(m, sp + 0x2CU).value_or(0U);
  if (!Pointer(title, 8U)) return;
  const auto xy = Read(m, title + 4U);
  if (!xy) return;
  const int y = static_cast<std::int16_t>(*xy >> 16);
  const int dy = AreaTitleY(y, l.RepositionAreaTitles, l.AreaTitleY) - y;
  const float scale = l.AreaTitleScale;
  if ((scale == 1.0F && dy == 0) || !std::isfinite(scale)) return;
  const auto left = Read(m, sp + 0x30U), right = Read(m, sp + 0x34U), bottom = Read(m, sp + 0x38U);
  const auto originY = Read(m, kAreaTitleOrigin + 0x54U);
  if (!left || !right || !bottom || !originY) return;
  const auto pixels = [](U32 edge) { return float(std::bit_cast<std::int32_t>(edge)) * 0.25F; };
  const float bottomY = pixels(*bottom);
  // The native bottom is a quarter pixel inside the symmetric lower edge.
  const float topY = 2.0F * (float(y) + float(std::bit_cast<std::int32_t>(*originY))) - bottomY - 0.25F;
  const std::array bounds{topY, bottomY, pixels(*left), pixels(*right)};
  for (unsigned axis = 0; axis < 4U; axis += 2U) {
    const float center = (bounds[axis] + bounds[axis + 1U]) * 0.5F;
    const float radius = (bounds[axis + 1U] - bounds[axis]) * 0.5F * scale;
    const float position = center + (axis == 0U ? float(dy) : 0.0F);
    m.Write32(rect + 4U * axis, std::bit_cast<U32>(position - radius));
    m.Write32(rect + 4U * (axis + 1U), std::bit_cast<U32>(position + radius));
  }
}

// shop_controls.h PlaceSpriteRect, at 0x0034783C: the rectangle (top,
// bottom, left, right floats at sp+0x14) of a shop prompt or area title.
template <typename M> void PlaceSpriteRect(M &m, U32 sp, const Layout &l) {
  if (!Pointer(sp, 0x48U)) return;
  const U32 rect = sp + 0x14U;
  const auto caller = Read(m, sp + 0x44U);
  if (caller == kAreaTitleReturn) {
    PlaceAreaTitle(m, sp, rect, l);
    return;
  }
  if (caller != kPromptHelperReturn || !Pointer(sp, 0xD0U)) return;
  const auto call = Read(m, sp + 0xCCU);
  unsigned prompt = 0U;
  while (prompt < kPromptCalls.size() && call != kPromptCalls[prompt] + 4U) ++prompt;
  if (prompt == kPromptCalls.size() || !Actor(m, Read(m, sp + 0xBCU).value_or(0U))) return;
  const unsigned side = (prompt % 2U) ^ (prompt < 4U ? 1U : 0U);
  const auto offset = l.PromptOffsets[side];
  if (!std::isfinite(offset[0]) || !std::isfinite(offset[1])) return;
  std::array<float, 4> bounds{};
  for (unsigned i = 0; i < 4U; ++i) {
    const auto word = Read(m, rect + i * 4U);
    if (!word) return;
    bounds[i] = std::bit_cast<float>(*word);
    if (!std::isfinite(bounds[i])) return;
  }
  // Move the float rectangle (a negative edge would wrap in the fixed-point
  // API); size, UVs and alpha unchanged.
  for (unsigned i = 0; i < 4U; ++i) {
    const unsigned axis = i < 2U ? 1U : 0U;
    const float limit = axis ? 240.0F : 400.0F;
    m.Write32(rect + i * 4U, std::bit_cast<U32>(bounds[i] + std::clamp(offset[axis], -limit, limit)));
  }
}

} // namespace SariaShops

class SariaShopsRuntime {
public:
  using U32 = std::uint32_t;

  const SariaShops::Layout &Layout() const noexcept { return mLayout; }

  template <typename M> bool CodeMatches(M &m) {
    if (mCode == Code::Unchecked) {
      mCode = Code::Matches;
      for (const auto &word : SariaShops::kCode)
        if (SariaShops::Read(m, word.Address) != word.Word) mCode = Code::Differs;
    }
    return mCode == Code::Matches;
  }

  // At one of kSariaShopsHookPcs: the pc to leave the compiled graph at, or
  // nothing (the block runs natively with `state`).
  template <typename M>
  std::optional<U32> Execute(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    if (!CodeMatches(m)) return std::nullopt;
    if (pc == kSariaShopsRectPc) {
      SariaShops::PlaceSpriteRect(m, state.r[13], mLayout);
      return std::nullopt;
    }
    if (pc != kSariaShopsBracketPc || !compiled) return std::nullopt;
    return Bracket(m, state);
  }

  // A state load or a new session: nothing in flight survives.
  void Forget() noexcept {
    mPending = false;
    mPanActor = mPanPlay = 0U;
    mPanState = 0U;
  }

private:
  enum class Code : std::uint8_t { Unchecked, Matches, Differs };

  // shop_controls.h UpdateHook site 16, at the bracket draw's entry
  // (r0 the play context, r1 the shop, r2 shop+0x2D4, r3 shown).
  template <typename M> std::optional<U32> Bracket(M &m, oot3d::recomp::a32::GuestState &state) {
    using namespace SariaShops;
    if (mPending) {
      // The position routine returned: the caller's registers, its lr too.
      state = mSaved;
      mPending = false;
      return std::nullopt;
    }
    const U32 shop = state.r[1], context = state.r[0];
    const U32 shopState = Read(m, shop + 0x2A0U).value_or(~0U) & 0xFFFFU;
    const unsigned selected = (Read(m, shop + 0x2F8U).value_or(~0U) >> 16) & 255U;
    const U32 item = selected < 8U ? Read(m, shop + 0x2A4U + selected * 4U).value_or(0U) : 0U;
    const bool valid = Actor(m, shop) && Pointer(context, 0x20B0U) && Read(m, kPlayPointer) == context &&
                       state.r[2] == shop + 0x2D4U && selected < 8U && Pointer(item, 0x200U) &&
                       (Read(m, item).value_or(~0U) & 0xFFFFU) == 4U;
    const bool panning = valid && (shopState == 4U || shopState == 5U) && (shopState == 4U) == (selected >= 4U);
    if (panning) mPanActor = shop, mPanPlay = context, mPanState = shopState;
    // The pan hands over to state 6/7 before that state's first update shows
    // the native bracket: bridge only that.
    const bool handoff = valid && mPanActor == shop && mPanPlay == context && mPanState >= 4U &&
                         shopState == mPanState + 2U && (shopState == 6U) == (selected >= 4U) && state.r[3] == 0U;
    // A settled shelf positions the bracket before changing the selection:
    // refresh it here so this draw follows the new item.
    const bool browsing = valid && (shopState == 6U || shopState == 7U) && (shopState == 6U) == (selected >= 4U) &&
                          state.r[3] != 0U;
    if (!panning && !handoff) mPanActor = mPanPlay = 0U, mPanState = 0U;
    if (!panning && !handoff && !browsing) return std::nullopt;
    mSaved = state;
    if (!browsing) mSaved.r[3] = 1U;
    mPending = true;
    state.r[14] = kSariaShopsBracketPc;
    return kSariaShopsItemPosition;
  }

  Code mCode = Code::Unchecked;
  SariaShops::Layout mLayout;
  oot3d::recomp::a32::GuestState mSaved{};
  bool mPending = false;
  U32 mPanActor = 0U, mPanPlay = 0U, mPanState = 0U;
};

} // namespace Oot3dNativeGame
