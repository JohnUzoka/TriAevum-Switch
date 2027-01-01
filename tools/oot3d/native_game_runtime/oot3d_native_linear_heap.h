#pragma once

// Free space of the guest's linear heap (vertex buffers, textures; SDK
// allocator 0x002A8BDC). When an allocation there fails, the game's
// glBufferData returns without an error and the next upload writes to a null
// pointer (issue #76, pc 0x00371750): these numbers tell a leak (the total
// falls) from fragmentation (only the largest block does). Read only, between
// guest runs or after a fault.
//
// The heap object is at 0x005B4F64, its SDK expanded heap at +0x18, whose
// free list head is at +0x24 (walked by 0x004360E8). A free block: u16
// signature 0x4652, +0x4 size, +0xC next (written by 0x0044A2C0).

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

namespace Oot3dNativeGame {

inline constexpr uint32_t kLinearHeapFreeListHead = 0x005B4F64U + 0x18U + 0x24U;
inline constexpr uint32_t kLinearHeapFreeSignature = 0x4652U;
inline constexpr uint32_t kLinearHeapMaxFreeBlocks = 16384U; // a damaged list ends here

struct LinearHeapFree {
  uint32_t Blocks = 0U;
  uint32_t TotalBytes = 0U;
  uint32_t LargestBytes = 0U;
};

// Nothing when the list cannot be read or is damaged.
template <typename Memory> [[nodiscard]] std::optional<LinearHeapFree> ReadLinearHeapFree(Memory &memory) {
  LinearHeapFree heap;
  uint32_t block = 0U;
  if (!memory.Read32(kLinearHeapFreeListHead, &block)) return std::nullopt;
  while (block != 0U) {
    uint32_t header = 0U, size = 0U;
    if (heap.Blocks == kLinearHeapMaxFreeBlocks || !memory.Read32(block, &header) ||
        (header & 0xFFFFU) != kLinearHeapFreeSignature || !memory.Read32(block + 4U, &size) ||
        !memory.Read32(block + 0xCU, &block))
      return std::nullopt;
    ++heap.Blocks;
    heap.TotalBytes += size;
    heap.LargestBytes = std::max(heap.LargestBytes, size);
  }
  return heap;
}

[[nodiscard]] inline std::string FormatLinearHeapFree(const std::optional<LinearHeapFree> &heap) {
  if (!heap) return "linear_free_kb=- linear_largest_kb=- linear_free_blocks=-";
  char text[96];
  std::snprintf(text, sizeof(text), "linear_free_kb=%u linear_largest_kb=%u linear_free_blocks=%u",
                heap->TotalBytes / 1024U, heap->LargestBytes / 1024U, heap->Blocks);
  return text;
}

} // namespace Oot3dNativeGame
