#pragma once

#include "oot3d_native_headless_instance.h"
#include "oot3d_native_omote_ura_selector.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace Oot3dNativeGame {

inline constexpr uint8_t kSplitScreenActiveSavedFile = 4U;
inline constexpr uint32_t kJoinSaveContext = 0x00587958U;
inline constexpr uint32_t kJoinQuestBank = 0x00587934U;
inline constexpr uint32_t kJoinSavedBytes = 0x14DCU;
// Loaders multiply slot by 0x571 words: full cached SaveContext stride,
// distinct from the 0x14DC persistent bytes read/copied/checksummed.
inline constexpr uint32_t kJoinCatalogStride = 0x15C4U;

// Captured on P1's thread at the accepted join. Slots are zero based and
// local to their bank; the private copy need not have the source's slot number.
struct NativeSavedJoinSelection {
    uint8_t SourceSlot = 0U;
    uint8_t DestinationSlot = 0U;
    bool MasterQuest = false;
    [[nodiscard]] uint8_t SourceFile() const noexcept { return SourceSlot + (MasterQuest ? 3U : 0U); }
    [[nodiscard]] uint8_t DestinationFile() const noexcept { return DestinationSlot + (MasterQuest ? 3U : 0U); }
};

template <typename M>
std::optional<bool> ReadNativeSavedJoinBank(M& memory) {
    uint8_t first = 0U, last = 0U;
    if (!memory.Read8(kJoinQuestBank, &first) || !memory.Read8(kJoinQuestBank + 0x1FU, &last)) return std::nullopt;
    // Native IsUra (0x002E63C8), used by both catalog and selected loaders.
    return first == 0xBEU && last == 0xEFU;
}

template <typename M>
std::optional<NativeSavedJoinSelection> CaptureNativeSavedJoin(
    M& memory, const NativeHeadlessGuestView& view) {
    if (!InNativeGameplay(view)) return std::nullopt;
    uint32_t mode = UINT32_MAX, slot = UINT32_MAX;
    uint8_t quest = 0U;
    const auto bank = ReadNativeSavedJoinBank(memory);
    if (!memory.Read32(kJoinSaveContext + 0x14E4U, &mode) || mode != 0U ||
        !memory.Read32(kJoinSaveContext + 0x14DCU, &slot) || static_cast<int32_t>(slot) < 0 || slot > 2U ||
        !memory.Read8(kJoinSaveContext + 0x0EU, &quest) || quest > 1U || !bank || *bank != (quest != 0U))
        return std::nullopt;
    return NativeSavedJoinSelection{static_cast<uint8_t>(slot), 0U, *bank};
}

// The native catalog checks version 2 and CRC16/IBM over 0x14DC bytes with
// the stored checksum at 0x14D8 zeroed (0x004472BC..0x004472EC; CRC 0x002FAF90).
inline uint16_t NativeSavedChecksumByte(uint16_t crc, uint8_t byte) noexcept {
    crc ^= byte;
    for (unsigned bit = 0; bit < 8U; ++bit)
        crc = static_cast<uint16_t>((crc >> 1U) ^ ((crc & 1U) ? 0xA001U : 0U));
    return crc;
}
inline uint16_t NativeSavedFileChecksum(std::span<const uint8_t> bytes) noexcept {
    uint16_t crc = 0U;
    for (size_t i = 0; i < bytes.size(); ++i)
        crc = NativeSavedChecksumByte(crc, i == 0x14D8U || i == 0x14D9U ? 0U : bytes[i]);
    return crc;
}
inline bool ValidNativeSavedFile(std::span<const uint8_t> bytes) noexcept {
    return bytes.size() == kJoinSavedBytes && bytes[0x2EU] == 2U &&
           NativeSavedFileChecksum(bytes) == (bytes[0x14D8U] | (uint16_t{bytes[0x14D9U]} << 8U));
}

// Drives the original title / quest selector / catalog / file-start workflow
// with HID, never a process-state shortcut or a synchronous call containing
// async waits. Canonical EUR ABI: LoadAllSlots(0x00447170) takes no arguments,
// posts three bank reads and waits in the guest; FileSelect_Update state 1
// calls it at 0x0042FB0C. States 2/3 only follow completion and resource setup.
// State 10 performs the native fade and UI cleanup, then calls
// LoadSelectedSlot(0x0044737C, r0=FileChoose GameState, r1=bank-local slot) at
// 0x004310B0. That loader enters 0x00449E0C's normal transition. Calling it
// directly from state 3 would skip owned UI cleanup, so we do not do that.
class NativeSavedJoinBoot {
  public:
    explicit NativeSavedJoinBoot(NativeSavedJoinSelection selection) : mSelection(selection) {}
    [[nodiscard]] bool Complete() const noexcept { return mComplete; }
    [[nodiscard]] bool Requested() const noexcept { return mRequested; }
    [[nodiscard]] std::string_view Error() const noexcept { return mError; }

    template <typename M>
    NativeA32HidState Input(M& memory, const NativeHeadlessGuestView& view,
                           const NativeOmoteUraSelectorState& selector, uint64_t refresh,
                           bool selectorReadable = true) {
        NativeA32HidState input;
        if (mComplete || !mError.empty()) return input;
        if (!mCheckedCode) {
            mCheckedCode = true;
            constexpr std::array<std::array<uint32_t, 2>, 9> code{{
                {0x00447170U, 0xE92D4FF0U}, {0x0044737CU, 0xE92D47F0U},
                {0x0042FB0CU, 0xEB005D97U}, {0x004310B0U, 0xEB0058B1U},
                {0x00447360U, kJoinQuestBank}, {0x0044751CU, kJoinQuestBank},
                {0x00447378U, 0x0055BEA8U}, {0x00447520U, 0x0055BEA8U},
                {0x00447374U, 0x00000571U}}};
            uint32_t word = 0U;
            for (const auto& expected : code)
                if (!memory.Read32(expected[0], &word) || word != expected[1]) {
                    mError = "Automatic saved-file join: native loader code differs";
                    return input;
                }
            if (mSelection.SourceSlot > 2U || mSelection.DestinationSlot > 2U) {
                mError = "Automatic saved-file join: invalid slot mapping";
                return input;
            }
        }
        if (InNativeGameplay(view)) {
            uint32_t slot = UINT32_MAX;
            uint8_t quest = 0U;
            if (!mRequested || !memory.Read32(kJoinSaveContext + 0x14DCU, &slot) || slot != mSelection.DestinationSlot ||
                !memory.Read8(kJoinSaveContext + 0x0EU, &quest) || quest != unsigned(mSelection.MasterQuest))
                mError = "Automatic saved-file join: loaded file or quest differs";
            else mComplete = true;
            return input;
        }
        if (refresh >= 1800U) {
            mError = "Automatic saved-file join timed out before gameplay";
            return input;
        }
        if (!view.Valid || !selectorReadable) return input;
        // The guest refreshes at 60 Hz but title/file-menu logic may sample
        // HID at 30 Hz. A one-refresh pulse at a fixed parity can be missed
        // forever. Hold across both parities, then release before the next press.
        const bool press = refresh % 12U < 4U;
        if (selector.LaneEnabled && selector.Owner != 0U) {
            if (mRequested) return input;
            if (selector.Variant == 2U && mSelection.MasterQuest) {
                mError = "Automatic saved-file join: Master Quest is unavailable";
            } else if (press && (selector.Phase == 1U || selector.Phase == 2U)) {
                input.Buttons = 1U; // native A / START title acceptance
            } else if (press && selector.Phase == 8U && selector.Variant == 1U) {
                input.Buttons = selector.Selection == unsigned(mSelection.MasterQuest) ? 1U
                    : mSelection.MasterQuest ? (1U << 4U) : (1U << 5U);
            }
            return input;
        }
        // GameState table record 0x00531BF8 has FileChoose_Init and type 5;
        // GameState_Run (0x00416208) writes that type at instance +0x100.
        if (view.GameStateType != 5U || view.GameState == 0U) {
            if (!mRequested && view.GameMode != 0U && press) input.Buttons = 1U;
            return input;
        }
        uint32_t callback = 0U, state = 0U, selected = UINT32_MAX, action = UINT32_MAX;
        if (!memory.Read32(view.GameState + 4U, &callback) || callback != 0x0045D038U ||
            !memory.Read32(0x00504FA0U + 0x10U, &state)) return input;
        if (state == 10U) {
            if (!memory.Read32(0x00504FA0U + 0x14U, &selected) || selected != mSelection.DestinationSlot)
                mError = "Automatic saved-file join: native start selected another file";
            else mRequested = true;
            return input;
        }
        if (mRequested) {
            if (state == 3U || state == 8U) mError = "Automatic saved-file join: native load did not start gameplay";
            return input;
        }
        // These interactive states certify catalog waits and initialization
        // have completed. The selected loader's own validity table remains
        // authoritative; verify the cached bytes again without modifying them.
        if (state != 3U && state != 8U) return input;
        const auto bank = ReadNativeSavedJoinBank(memory);
        if (!bank || *bank != mSelection.MasterQuest) {
            mError = "Automatic saved-file join: quest bank differs";
            return input;
        }
        uint32_t available = 0U;
        const uint32_t file = mSelection.DestinationFile();
        if (!memory.Read32(0x0055BEA8U + file * 4U, &available) || available != 1U) {
            mError = "Automatic saved-file join: saved file is corrupt or unavailable";
            return input;
        }
        if (!mValidatedCatalog) {
            uint16_t crc = 0U, savedCrc = 0U;
            uint8_t byte = 0U, low = 0U, high = 0U;
            const uint32_t at = 0x0055BEC0U + file * kJoinCatalogStride;
            for (uint32_t i = 0U; i < kJoinSavedBytes; ++i) {
                if (!memory.Read8(at + i, &byte)) {
                    mError = "Automatic saved-file join: cannot read native catalog";
                    return input;
                }
                if (i == 0x2EU && byte != 2U) {
                    mError = "Automatic saved-file join: saved file version differs";
                    return input;
                }
                if (i == 0x14D8U) low = byte;
                if (i == 0x14D9U) high = byte;
                crc = NativeSavedChecksumByte(crc, i == 0x14D8U || i == 0x14D9U ? 0U : byte);
            }
            savedCrc = low | (uint16_t{high} << 8U);
            if (crc != savedCrc) {
                mError = "Automatic saved-file join: saved file checksum differs";
                return input;
            }
            mValidatedCatalog = true;
        }
        if (!press) return input;
        if (state == 3U) {
            if (!memory.Read32(0x00504FA0U + 0x14U, &selected)) return input;
            if (selected == mSelection.DestinationSlot) input.Buttons = 1U;
            else {
                input.TouchPressed = true;
                input.TouchX = 32U;
                input.TouchY = 70U + 52U * mSelection.DestinationSlot;
            }
        } else if (memory.Read32(0x00504FA0U + 0x18U, &action)) {
            if (action == 0U) input.Buttons = 1U;
            else {
                input.TouchPressed = true;
                input.TouchX = 160U;
                input.TouchY = 130U;
            }
        }
        return input;
    }

  private:
    const NativeSavedJoinSelection mSelection;
    bool mCheckedCode = false;
    bool mValidatedCatalog = false;
    bool mRequested = false;
    bool mComplete = false;
    std::string_view mError;
};

} // namespace Oot3dNativeGame
