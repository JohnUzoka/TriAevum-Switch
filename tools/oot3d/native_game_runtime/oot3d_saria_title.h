// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (L3+R3 > HUD > Interface, oot3d_saria_interface.h): the
// title screen's "PRESS START". Ported from SariaUI's src/oot3d/title_hooks.h
// (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later) to the EUR code and
// this runtime's block-entry hooks, which run before the block's first
// instruction instead of in place of it.
//
// OmoteUraSelector (owner 0x0050BB50) queues its prompt sprite on render
// target 6, the 3DS's lower screen, which the Switch never shows. The hook
// right after that `mov r1, #6` (0x002E7AA8) moves the prompt alone (the
// owner's +0x10C record, a 208x32 atlas sprite) to the upper target 5, below
// the logo and centred on the 400-wide screen, scaled about its centre as
// SariaUI's pose scale does. The title UI draw (0x0043FE14, entered by
// fall-through, so hooked at its `mov r4, r0`) fades the prompt with the
// copyright line, EnMag's alpha, for that draw only, and both of its returns
// put the owner's own alpha back for its next update.
//
// SariaUI's layout editor offsets (title_layout.h) are not ported: its
// default layout is used, so the logo matrices (its sites 0-2, identity at
// that layout) are untouched.

#include "recomp/a32_runtime.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace Oot3dNativeGame {

inline constexpr std::uint32_t kSariaTitlePromptTargetPc = 0x002E7AACU; // stm sp, {r5, r6}
inline constexpr std::uint32_t kSariaTitleDrawPc = 0x0043FE18U;         // mov r4, r0
inline constexpr std::uint32_t kSariaTitleDrawReturnPcA = 0x0044016CU;  // add sp, sp, #0x50
inline constexpr std::uint32_t kSariaTitleDrawReturnPcB = 0x00440194U;  // add sp, sp, #0x50
inline constexpr std::array<std::uint32_t, 4> kSariaTitleHookPcs{
    kSariaTitlePromptTargetPc, kSariaTitleDrawPc, kSariaTitleDrawReturnPcA, kSariaTitleDrawReturnPcB};

inline constexpr std::uint32_t kSariaTitleOwner = 0x0050BB50U;
inline constexpr std::uint32_t kSariaTitlePromptRecordOffset = 0x10CU;
inline constexpr std::uint32_t kSariaTitlePromptAlphaOffset = 0x144U;
inline constexpr std::uint32_t kSariaTitleUpperTarget = 5U;
// SariaUI's default placement: the 320-wide layout centred on the 400-wide
// upper screen, the prompt 70 units under its native centre.
inline constexpr float kSariaTitlePromptOffsetX = 40.0F;
inline constexpr float kSariaTitlePromptOffsetY = 70.0F;
// The prompt SariaUI shows (title_prompt.h MakeGeometry) is "PRESS START" in
// the textbox font (ltn16.qbf) at 0.75 units per pixel: 86 units of ink, 15
// units tall. The native sprite's lettering spans 158 of its 208 units; this
// scale gives it SariaUI's width. SariaUI's text sits 28 units lower, where a
// texture pack's two-line copyright has its second line, so the prompt keeps
// the native sprite's place.
inline constexpr float kSariaTitlePromptScale = 0.55F;

struct SariaCodeWord {
  std::uint32_t Address;
  std::uint32_t Word;
};

// The EUR words the hooks assume (SariaUI's CodeMatches, translated with
// tools/oot3d/sariaui/usa_to_eur_map.py): each site and the word after it,
// the copyright actor's profile (id 0x0171, category 6) and draw function,
// and the prompt's sprite submission.
inline constexpr std::array<SariaCodeWord, 12> kSariaTitleCode{{
    {0x002E7AA8U, 0xE3A01006U}, // mov r1, #6
    {0x002E7AACU, 0xE88D0060U},
    {0x002E7AB0U, 0xEB007AC6U}, // bl 0x003065D0
    {0x0043FE14U, 0xE92D4070U}, // push {r4, r5, r6, lr}
    {0x0043FE18U, 0xE1A04000U},
    {0x0043FE1CU, 0xE59F137CU},
    {0x0044016CU, 0xE28DD050U},
    {0x00440170U, 0xECBD8B02U},
    {0x00440194U, 0xE28DD050U},
    {0x00440198U, 0xECBD8B02U},
    {0x0052C328U, 0x00060171U},
    {0x0052C344U, 0x001DA4F4U}, // EnMag_Draw
}};

constexpr bool IsSariaTitleHookPc(std::uint32_t pc) noexcept {
  return pc == kSariaTitlePromptTargetPc || pc == kSariaTitleDrawPc || pc == kSariaTitleDrawReturnPcA ||
         pc == kSariaTitleDrawReturnPcB;
}

constexpr bool SariaGuestPointer(std::uint32_t address, std::uint32_t bytes) noexcept {
  return address >= 0x00100000U && (address & 3U) == 0U && address <= 0x3FFFFFFFU - bytes;
}

template <typename Memory> bool SariaCodeMatches(Memory &memory, const auto &words) {
  for (const auto &word : words) {
    std::uint32_t value = 0U;
    if (!memory.Read32(word.Address, &value) || value != word.Word) return false;
  }
  return true;
}

template <typename Memory> std::optional<float> ReadSariaFloat(Memory &memory, std::uint32_t address) {
  std::uint32_t word = 0U;
  if (!memory.Read32(address, &word)) return std::nullopt;
  const float value = std::bit_cast<float>(word);
  if (!std::isfinite(value) || std::abs(value) > 100000.0F) return std::nullopt;
  return value;
}

// Moves the prompt's bounds {top, bottom, left, right} to the upper screen,
// scaled about its centre; false (nothing written) for any other sprite of
// the same renderer.
template <typename Memory>
bool PlaceSariaTitlePrompt(Memory &memory, std::uint32_t record, std::uint32_t rect) {
  std::uint32_t owner = 0U, width = 0U, height = 0U;
  if (!memory.Read32(kSariaTitleOwner, &owner) || !SariaGuestPointer(owner, 0x49CU) ||
      record != owner + kSariaTitlePromptRecordOffset || !memory.Read32(record + 8U, &width) ||
      !memory.Read32(record + 12U, &height) || width != std::bit_cast<std::uint32_t>(208.0F) ||
      height != std::bit_cast<std::uint32_t>(32.0F) || !SariaGuestPointer(rect, 16U))
    return false;
  std::array<float, 4> bounds{};
  for (std::uint32_t index = 0; index < bounds.size(); ++index) {
    const auto value = ReadSariaFloat(memory, rect + 4U * index);
    if (!value) return false;
    bounds[index] = *value;
  }
  const float centreY = (bounds[0] + bounds[1]) * 0.5F + kSariaTitlePromptOffsetY;
  const float centreX = (bounds[2] + bounds[3]) * 0.5F + kSariaTitlePromptOffsetX;
  const float halfHeight = (bounds[1] - bounds[0]) * 0.5F * kSariaTitlePromptScale;
  const float halfWidth = (bounds[3] - bounds[2]) * 0.5F * kSariaTitlePromptScale;
  bounds = {centreY - halfHeight, centreY + halfHeight, centreX - halfWidth, centreX + halfWidth};
  for (std::uint32_t index = 0; index < bounds.size(); ++index)
    memory.Write32(rect + 4U * index, std::bit_cast<std::uint32_t>(bounds[index]));
  return true;
}

// The copyright's alpha (0..1), from the live EnMag actor in the play
// state's category 6 list: no actor pointer survives a title restart.
template <typename Memory> std::optional<float> SariaTitleCopyrightAlpha(Memory &memory, std::uint32_t owner) {
  std::uint32_t current = 0U, play = 0U, actor = 0U;
  if (!SariaGuestPointer(owner, 0x49CU) || !memory.Read32(kSariaTitleOwner, &current) || current != owner ||
      !memory.Read32(owner, &play) || !SariaGuestPointer(play, 0x20D0U) || !memory.Read32(play + 0x20CCU, &actor))
    return std::nullopt;
  for (unsigned count = 0; count < 128U && SariaGuestPointer(actor, 0x1E0U); ++count) {
    std::uint32_t identity = 0U, draw = 0U, model = 0U, alpha = 0U, next = 0U;
    if (!memory.Read32(actor, &identity)) return std::nullopt;
    if ((identity & 0x00FFFFFFU) == 0x00060171U && memory.Read32(actor + 0x140U, &draw) && draw == 0x001DA4F4U) {
      if (!memory.Read32(actor + 0x1ACU, &model) || !SariaGuestPointer(model, 4U) ||
          !memory.Read32(actor + 0x1D8U, &alpha))
        return std::nullopt;
      const float value = std::bit_cast<float>(alpha);
      if (!std::isfinite(value) || value < 0.0F || value > 255.0F) return std::nullopt;
      return value * (1.0F / 255.0F);
    }
    if (!memory.Read32(actor + 0x130U, &next) || next == actor) return std::nullopt;
    actor = next;
  }
  return std::nullopt;
}

class SariaTitleRuntime final {
public:
  // At one of kSariaTitleHookPcs, before the block's first instruction.
  // Does nothing when the code is not the EUR code it was translated for.
  template <typename Memory> void Execute(std::uint32_t pc, oot3d::recomp::a32::GuestState &state, Memory &memory) {
    if (mCode == Code::Unchecked)
      mCode = SariaCodeMatches(memory, kSariaTitleCode) ? Code::Matches : Code::Differs;
    if (mCode != Code::Matches) return;
    if (pc == kSariaTitlePromptTargetPc) {
      // r4 the sprite record, r3 its bounds, r1 the target just set to 6.
      if (PlaceSariaTitlePrompt(memory, state.r[4], state.r[3])) state.r[1] = kSariaTitleUpperTarget;
    } else if (pc == kSariaTitleDrawPc) {
      BeginFade(memory, state.r[0]);
    } else if (pc == kSariaTitleDrawReturnPcA || pc == kSariaTitleDrawReturnPcB) {
      EndFade(memory, state.r[4]);
    }
  }
  bool CodeDiffers() const noexcept { return mCode == Code::Differs; }

private:
  // The copyright sets the envelope; the game's pulse and the Start flash
  // stay in the native opacity, clamped for this draw only (its oscillator
  // overshoots both ends by one step).
  template <typename Memory> void BeginFade(Memory &memory, std::uint32_t owner) {
    if (mFadeOwner != 0U) return;
    const auto alpha = SariaTitleCopyrightAlpha(memory, owner);
    std::uint32_t original = 0U;
    if (!alpha || !memory.Read32(owner + kSariaTitlePromptAlphaOffset, &original)) return;
    const float native = std::bit_cast<float>(original);
    if (!std::isfinite(native)) return;
    mFadeOwner = owner;
    mOriginalAlpha = original;
    memory.Write32(owner + kSariaTitlePromptAlphaOffset,
                   std::bit_cast<std::uint32_t>(*alpha * std::clamp(native, 0.0F, 1.0F)));
  }
  template <typename Memory> void EndFade(Memory &memory, std::uint32_t owner) {
    if (mFadeOwner == 0U || owner != mFadeOwner) return;
    std::uint32_t current = 0U, unused = 0U;
    if (memory.Read32(kSariaTitleOwner, &current) && current == mFadeOwner &&
        memory.Read32(mFadeOwner + kSariaTitlePromptAlphaOffset, &unused))
      memory.Write32(mFadeOwner + kSariaTitlePromptAlphaOffset, mOriginalAlpha);
    mFadeOwner = 0U;
  }

  enum class Code : std::uint8_t { Unchecked, Matches, Differs };
  Code mCode = Code::Unchecked;
  std::uint32_t mFadeOwner = 0U;
  std::uint32_t mOriginalAlpha = 0U;
};

} // namespace Oot3dNativeGame
