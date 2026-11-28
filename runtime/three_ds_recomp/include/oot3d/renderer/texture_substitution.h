#pragma once

// A native texture drawn as a larger image of the same layout, chosen by its
// exact base-level bytes. The SariaUI interface (oot3d_saria_hud.h) publishes
// its HD number atlas here so the game's own timer, score and Skulltula digits
// draw with SariaUI's glyphs (its vk_rasterizer.cpp swaps that atlas the same
// way); nothing is published otherwise, and then every lookup is one load of an
// empty pointer. Published from the game thread, read by the render thread.

#include "oot3d/renderer/azahar_texture_pack.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <vector>

namespace Oot3d::Renderer {

struct TextureSubstitution {
    uint8_t NativeFormat = 0;
    uint16_t Width = 0;
    uint16_t Height = 0;
    // The native base level this replaces, byte for byte.
    std::vector<uint8_t> NativeBytes;
    AzaharTextureReplacement Replacement;
    // Changes with each publication: a new image is another texture.
    uint64_t Revision = 0;
};

namespace Detail {
inline std::atomic<std::shared_ptr<const TextureSubstitution>>& TextureSubstitutionSlot() {
    static std::atomic<std::shared_ptr<const TextureSubstitution>> slot;
    return slot;
}
} // namespace Detail

inline void PublishTextureSubstitution(std::shared_ptr<const TextureSubstitution> substitution) {
    Detail::TextureSubstitutionSlot().store(std::move(substitution), std::memory_order_release);
}

// The substitution for this texture, or null.
inline std::shared_ptr<const TextureSubstitution> FindTextureSubstitution(uint8_t nativeFormat, uint32_t width,
                                                                         uint32_t height,
                                                                         std::span<const uint8_t> nativeBytes) {
    auto substitution = Detail::TextureSubstitutionSlot().load(std::memory_order_acquire);
    if (substitution == nullptr || substitution->NativeFormat != nativeFormat || substitution->Width != width ||
        substitution->Height != height || nativeBytes.size() < substitution->NativeBytes.size() ||
        std::memcmp(nativeBytes.data(), substitution->NativeBytes.data(), substitution->NativeBytes.size()) != 0)
        return nullptr;
    return substitution;
}

} // namespace Oot3d::Renderer
