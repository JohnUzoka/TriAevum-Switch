#pragma once

#include <cstdint>

namespace Oot3dNativeGame::Mm3dDisplay {

// Toggle on release so L3+R3 can still open the host menu in either order.
struct Layout {
    bool Enabled = false;
    bool Dual = false;
    bool Held = false;
    bool Armed = false;
    uint8_t InventoryPage = 0;

    // Automatic file selection never changes the player's R3 preference.
    bool FileMenu = false;
    constexpr bool ShowBoth() const { return Enabled && (FileMenu || Dual); }
    constexpr bool Menu() const { return Enabled && !ShowBoth() && InventoryPage != 0; }

    constexpr bool Poll(bool left, bool right, bool available) {
        if (!Held && right) Armed = true;
        if (left || !available || !Enabled || FileMenu) Armed = false;
        const bool toggle = Held && !right && Armed;
        Held = right;
        if (toggle) Dual = !Dual;
        return toggle;
    }
};

// Both LCDs use the same RGBA8 target. The lower viewport begins at
// (0,0) in renderer coordinates, but GSP addresses it from the other end
// of the 400-row target. Keep the guest command intact and match only
// the observed lower-screen display transfer to its preceding draw.
constexpr uint32_t LowerSource(uint32_t base, uint32_t physical,
                               uint32_t input, uint32_t output,
                               uint32_t flags, uint32_t copyBytes) {
    constexpr uint32_t pitch = 512U;
    constexpr uint32_t rows = 400U;
    constexpr uint32_t lowerRows = 320U;
    constexpr uint32_t offset = (rows - lowerRows) * pitch * 4U;
    if (base != 0 && copyBytes == 0 && flags == 0x1004U &&
        input == (pitch | (rows << 16)) && output == (240U | (lowerRows << 16)) &&
        physical >= offset && physical - offset == base)
        return base;
    return physical;
}

// Give the touch grid 720x540 at 720p, with the upper LCD preview to its right.
constexpr uint32_t InventoryWidth(uint32_t width) {
    return static_cast<uint32_t>((uint64_t{width} * 9U + 8U) / 16U);
}

// Equal logical heights for the 400x240 and 320x240 screens. The renderer
// and pointer mapping each centre-fit inside the same right-hand region.
constexpr uint32_t TopWidth(uint32_t width) {
    return static_cast<uint32_t>((uint64_t{width} * 5U + 4U) / 9U);
}

} // namespace Oot3dNativeGame::Mm3dDisplay
