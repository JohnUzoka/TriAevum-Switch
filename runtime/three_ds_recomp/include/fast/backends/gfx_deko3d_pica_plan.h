#pragma once

// Package 4 of the deko3d backend (docs/DEKO3D_PROGRESS.md): what a PICA
// draw uploads, as plain decisions free of deko3d so the host checks them
// (oot3d_deko3d_backend_tests). The console side (gfx_deko3d_pica_resources.cpp)
// turns them into DkImage/DkSampler descriptors, stream memory and vertex
// state.
//
// Every rule mirrors the GL backend (gfx_opengl_pica.cpp) so both backends
// sample and fetch the same values: ToPicaGlWrap, PicaGlMinFilter, the
// sampler LOD range, the vertex validation and glVertexAttribPointer with
// normalized = false. One exception, the PICA LOD bias: the generated
// fragment shaders add it to their explicit LOD (textureLod(..., lod +
// texture_lod_bias[n])), so the sampler carries none, as in the Vulkan
// backend (SamplerState.LodBias = 0). A sampler bias adds to an explicit LOD
// too (Vulkan: lambda' = lambda_base + sampler.bias; GL: TEXTURE_LOD_BIAS), so
// the GL backend, which also sets GL_TEXTURE_LOD_BIAS, applies it twice, and
// so did this backend: -1.7 became -3.4 on the Forest Temple's floors, which
// then shimmered (SWITCH_PORT.md "Floor shimmer on deko3d").

#include "fast/renderer3ds/pica_native_state.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace Fast::Deko3d {

// ---- samplers -------------------------------------------------------------

enum class PicaWrap : uint8_t {
    ClampToEdge,
    Repeat,
    MirroredRepeat,
    Unsupported, // clamp-to-border, asymmetric and invalid modes (GL throws)
};

[[nodiscard]] constexpr PicaWrap MapPicaWrap(uint8_t wrap) noexcept {
    switch (wrap) {
        case 0U: return PicaWrap::ClampToEdge;
        case 2U:
        case 6U:
        case 7U: return PicaWrap::Repeat;
        case 3U: return PicaWrap::MirroredRepeat;
        default: return PicaWrap::Unsupported;
    }
}

enum class PicaMipFilter : uint8_t { None, Nearest, Linear };

struct PicaSamplerKey {
    bool MinLinear = false;
    bool MagLinear = false;
    PicaMipFilter Mip = PicaMipFilter::None;
    PicaWrap WrapS = PicaWrap::ClampToEdge;
    PicaWrap WrapT = PicaWrap::ClampToEdge;
    // No LOD bias: the shader applies the PICA's (see the top of this file).
    uint8_t MinLevel = 0;   // GL_TEXTURE_BASE_LEVEL
    uint8_t MaxLevel = 0;   // GL_TEXTURE_MAX_LEVEL (clamped to the uploaded chain)

    bool operator==(const PicaSamplerKey&) const = default;
};

struct PicaSamplerKeyHash {
    size_t operator()(const PicaSamplerKey& key) const noexcept {
        uint64_t value = static_cast<uint64_t>(key.MinLinear) | (static_cast<uint64_t>(key.MagLinear) << 1U) |
                         (static_cast<uint64_t>(key.Mip) << 2U) | (static_cast<uint64_t>(key.WrapS) << 4U) |
                         (static_cast<uint64_t>(key.WrapT) << 6U) |
                         (static_cast<uint64_t>(key.MinLevel) << 24U) | (static_cast<uint64_t>(key.MaxLevel) << 32U);
        value *= 0x9E3779B97F4A7C15ULL;
        return static_cast<size_t>(value ^ (value >> 32U));
    }
};

// mipLevels: levels actually uploaded (PicaTextureMipCount).
[[nodiscard]] constexpr PicaSamplerKey MakePicaSamplerKey(const Renderer3ds::PicaTextureView& texture,
                                                          uint32_t mipLevels) noexcept {
    PicaSamplerKey key;
    key.MinLinear = texture.MinLinear;
    key.MagLinear = texture.MagLinear;
    key.Mip = mipLevels <= 1U ? PicaMipFilter::None
                              : (texture.MipLinear ? PicaMipFilter::Linear : PicaMipFilter::Nearest);
    key.WrapS = MapPicaWrap(texture.NativeWrapS);
    key.WrapT = MapPicaWrap(texture.NativeWrapT);
    const uint32_t top = mipLevels == 0U ? 0U : mipLevels - 1U;
    key.MaxLevel = static_cast<uint8_t>(std::min<uint32_t>(texture.MaxMipLevel, top));
    key.MinLevel = static_cast<uint8_t>(std::min<uint32_t>(texture.MinMipLevel, key.MaxLevel));
    return key;
}

// ---- textures -------------------------------------------------------------

// Same identity as the GL backend's PicaGlTextureKey: content, placement,
// format and sampler state (each texture owns its sampler), except the LOD
// bias, which is not sampler state here: draws of one texture with two biases
// (the Forest Temple's water: -1.0 and -1.7) share one image and one pack upload.
struct PicaTextureKey {
    uint64_t ContentHash = 0;
    uint32_t PhysicalAddress = 0;
    uint16_t Width = 0;
    uint16_t Height = 0;
    uint8_t Format = 0;
    uint8_t Type = 0;
    uint8_t WrapS = 0;
    uint8_t WrapT = 0;
    bool MinLinear = false;
    bool MagLinear = false;
    bool MipLinear = false;
    uint8_t MinMipLevel = 0;
    uint8_t MaxMipLevel = 0;

    bool operator==(const PicaTextureKey&) const = default;
};

struct PicaTextureKeyHash {
    size_t operator()(const PicaTextureKey& key) const noexcept {
        uint64_t value = key.ContentHash;
        const auto mix = [&](uint64_t part) {
            value ^= part + 0x9E3779B97F4A7C15ULL + (value << 6U) + (value >> 2U);
        };
        mix(key.PhysicalAddress);
        mix((static_cast<uint64_t>(key.Width) << 16U) | key.Height);
        mix((static_cast<uint64_t>(key.Format) << 24U) | (static_cast<uint64_t>(key.Type) << 16U) |
            (static_cast<uint64_t>(key.WrapS) << 8U) | key.WrapT);
        mix((static_cast<uint64_t>(key.MinLinear) << 2U) | (static_cast<uint64_t>(key.MagLinear) << 1U) |
            static_cast<uint64_t>(key.MipLinear));
        mix((static_cast<uint64_t>(key.MinMipLevel) << 8U) | key.MaxMipLevel);
        return static_cast<size_t>(value);
    }
};

[[nodiscard]] constexpr PicaTextureKey MakePicaTextureKey(const Renderer3ds::PicaTextureView& texture,
                                                          uint64_t contentHash) noexcept {
    return {contentHash,         texture.PhysicalAddress, texture.Width,     texture.Height,
            texture.NativeFormat, texture.NativeType,     texture.NativeWrapS, texture.NativeWrapT,
            texture.MinLinear,   texture.MagLinear,       texture.MipLinear, texture.MinMipLevel,
            texture.MaxMipLevel};
}

// A texture pack image's key: the native texture's, without its address. The
// game loads a room again at other addresses each time it is entered; the
// image on the GPU is the same.
[[nodiscard]] constexpr PicaTextureKey PicaPackImageKey(PicaTextureKey native) noexcept {
    native.ContentHash ^= 0x5245504C41434531ULL; // "REPLACE1"
    native.PhysicalAddress = 0U;
    return native;
}

enum class PicaTextureUse : uint8_t {
    Color,       // RGBA8 image from the decoded mips
    Shadow2D,    // integer Shadow2D image: not in the first version (fallback)
    Unsupported, // a type the GL backend rejects too
};

[[nodiscard]] constexpr PicaTextureUse ClassifyPicaTexture(const Renderer3ds::PicaTextureView& texture) noexcept {
    if (texture.NativeType == 0U) {
        return PicaTextureUse::Color;
    }
    if (texture.Slot == 0U && (texture.NativeType == 2U || texture.NativeType == 3U)) {
        return texture.NativeType == 2U ? PicaTextureUse::Shadow2D : PicaTextureUse::Color;
    }
    return PicaTextureUse::Unsupported;
}

// A texture of the game's own 2D menus (pause pages, text boxes): a colour
// texture without mip levels of a draw in the `Ui` composition domain or
// layer. With config/texture_pack_menu on (`menuImages`, the default) its
// texture pack image is resolved as a HUD image
// (AzaharTextureRequest::UserInterface + Menu): the cache the HUD's own pack
// images live in, so the pause pages share the images the HUD asked for
// ahead (menu_item_parts00's tabs, the item icons, the digits), kept for the
// session instead of decoded again for every new guest address, and listed
// for the next start (config/texture_pack_hud). Mipmapped textures (3D models
// in a menu) stay on the world path: HUD images have no mip chain.
[[nodiscard]] constexpr bool PicaTextureIsMenuArt(const Renderer3ds::PicaTextureView& texture, bool uiDraw,
                                                  bool menuImages) noexcept {
    return menuImages && uiDraw && texture.NativeType == 0U && texture.MaxMipLevel == 0U;
}

// config/texture_pack_menu: absent, empty or anything but a leading `0` = on.
[[nodiscard]] constexpr bool ParseTexturePackMenuSetting(std::string_view firstLine, bool exists) noexcept {
    return !exists || firstLine.empty() || firstLine.front() != '0';
}

constexpr uint32_t kMaxPicaMipLevels = 16U;

struct PicaMipPlan {
    uint32_t Width = 0;
    uint32_t Height = 0;
    uint32_t Offset = 0; // in the RGBA8 staging block
    uint32_t Bytes = 0;
};

// RGBA8 staging layout of a mip chain, each level `alignment`-aligned.
// Returns the total bytes (0 for an empty or oversized chain).
[[nodiscard]] inline uint32_t PlanPicaRgba8Mips(uint32_t width, uint32_t height, uint32_t levels,
                                                uint32_t alignment, std::array<PicaMipPlan, kMaxPicaMipLevels>& out) {
    if (width == 0U || height == 0U || levels == 0U || levels > kMaxPicaMipLevels || alignment == 0U) {
        return 0U;
    }
    uint64_t offset = 0U;
    for (uint32_t level = 0U; level < levels; ++level) {
        auto& mip = out[level];
        mip.Width = std::max(1U, width >> level);
        mip.Height = std::max(1U, height >> level);
        offset = (offset + alignment - 1U) / alignment * alignment;
        mip.Offset = static_cast<uint32_t>(offset);
        mip.Bytes = mip.Width * mip.Height * 4U;
        offset += mip.Bytes;
        if (offset > 0xFFFFFFFFULL) {
            return 0U;
        }
    }
    return static_cast<uint32_t>(offset);
}

// ---- descriptor slots -----------------------------------------------------

// Indices of a descriptor array. Slots below `reserved` are fixed (fallback
// images); freed slots are reused LIFO. A slot is freed only once nothing in
// flight can still read it (the caller's eviction keeps two frames).
template <uint32_t Capacity> class DescriptorSlots {
  public:
    explicit constexpr DescriptorSlots(uint32_t reserved = 0U) noexcept : mNext(std::min(reserved, Capacity)) {}

    // Capacity when full.
    [[nodiscard]] uint32_t Allocate() noexcept {
        if (mFreeCount != 0U) {
            return mFree[--mFreeCount];
        }
        return mNext < Capacity ? mNext++ : Capacity;
    }

    void Free(uint32_t slot) noexcept {
        if (slot < mNext && mFreeCount < Capacity) {
            mFree[mFreeCount++] = slot;
        }
    }

    [[nodiscard]] uint32_t Live() const noexcept {
        return mNext - mFreeCount;
    }

  private:
    std::array<uint32_t, Capacity> mFree{};
    uint32_t mFreeCount = 0;
    uint32_t mNext = 0;
};

// ---- texture memory -------------------------------------------------------

// Texture images placed in a few large memory blocks (chunks) instead of one
// dkMemBlockCreate each: a create maps its memory for the GPU (~0.9 ms on
// the console; split screen's join made 54 in one frame, 46 ms) and a
// destroy unmaps it. Offsets only: the console side owns the blocks. First
// fit in address order, free neighbours merged. A chunk left empty while
// another empty one exists is given back (Free returns true): one spare
// stays for the next textures. Ranges are freed only once nothing in flight
// reads them (the caller's eviction, as for DescriptorSlots).
class PicaTextureArena {
  public:
    static constexpr uint32_t kNoChunk = 0xFFFFFFFFU;
    struct Allocation {
        uint32_t Chunk = kNoChunk;
        uint32_t Offset = 0;
        uint32_t Bytes = 0;
    };

    explicit PicaTextureArena(uint32_t chunkBytes) noexcept : mChunkBytes(chunkBytes) {}

    [[nodiscard]] uint32_t ChunkBytes() const noexcept { return mChunkBytes; }
    // A new empty chunk's index (a released one's is reused).
    uint32_t AddChunk() {
        for (uint32_t index = 0U; index < mChunks.size(); ++index) {
            if (!mChunks[index].Live) {
                mChunks[index] = {true, 0U, {{0U, mChunkBytes}}};
                return index;
            }
        }
        mChunks.push_back({true, 0U, {{0U, mChunkBytes}}});
        return static_cast<uint32_t>(mChunks.size() - 1U);
    }
    // `bytes` at an offset aligned to `alignment` (a power of two) in the
    // first chunk with room; Chunk is kNoChunk when none has (AddChunk).
    [[nodiscard]] Allocation Allocate(uint32_t bytes, uint32_t alignment) {
        if (bytes == 0U || bytes > mChunkBytes || alignment == 0U || (alignment & (alignment - 1U)) != 0U) {
            return {};
        }
        for (uint32_t index = 0U; index < mChunks.size(); ++index) {
            Chunk& chunk = mChunks[index];
            if (!chunk.Live || mChunkBytes - chunk.Used < bytes) {
                continue;
            }
            for (size_t at = 0U; at < chunk.Free.size(); ++at) {
                const Range range = chunk.Free[at];
                const uint64_t start = (uint64_t{range.Offset} + alignment - 1U) & ~uint64_t{alignment - 1U};
                const uint64_t end = uint64_t{range.Offset} + range.Bytes;
                if (start + bytes > end) {
                    continue;
                }
                // The pad before and the rest after stay free, in order.
                const Range before{range.Offset, static_cast<uint32_t>(start - range.Offset)};
                const Range after{static_cast<uint32_t>(start + bytes), static_cast<uint32_t>(end - start - bytes)};
                chunk.Free.erase(chunk.Free.begin() + static_cast<std::ptrdiff_t>(at));
                if (after.Bytes != 0U) {
                    chunk.Free.insert(chunk.Free.begin() + static_cast<std::ptrdiff_t>(at), after);
                }
                if (before.Bytes != 0U) {
                    chunk.Free.insert(chunk.Free.begin() + static_cast<std::ptrdiff_t>(at), before);
                }
                chunk.Used += bytes;
                mUsedBytes += bytes;
                return {index, static_cast<uint32_t>(start), bytes};
            }
        }
        return {};
    }
    // The range back. True when its chunk is now empty and another empty
    // chunk exists: the caller destroys that chunk's block and releases it.
    bool Free(const Allocation& allocation) {
        if (allocation.Chunk >= mChunks.size() || !mChunks[allocation.Chunk].Live || allocation.Bytes == 0U) {
            return false;
        }
        Chunk& chunk = mChunks[allocation.Chunk];
        auto& free = chunk.Free;
        const auto next = std::lower_bound(free.begin(), free.end(), allocation.Offset,
                                           [](const Range& range, uint32_t offset) { return range.Offset < offset; });
        auto at = free.insert(next, Range{allocation.Offset, allocation.Bytes});
        if (at + 1 != free.end() && at->Offset + at->Bytes == (at + 1)->Offset) {
            at->Bytes += (at + 1)->Bytes;
            free.erase(at + 1);
        }
        if (at != free.begin() && (at - 1)->Offset + (at - 1)->Bytes == at->Offset) {
            (at - 1)->Bytes += at->Bytes;
            free.erase(at);
        }
        chunk.Used -= std::min(chunk.Used, allocation.Bytes);
        mUsedBytes -= std::min<uint64_t>(mUsedBytes, allocation.Bytes);
        if (chunk.Used != 0U) {
            return false;
        }
        for (uint32_t index = 0U; index < mChunks.size(); ++index) {
            if (index != allocation.Chunk && mChunks[index].Live && mChunks[index].Used == 0U) {
                return true;
            }
        }
        return false;
    }
    // Its block destroyed: the index is free for AddChunk.
    void ReleaseChunk(uint32_t index) noexcept {
        if (index < mChunks.size()) {
            mChunks[index].Live = false;
            mChunks[index].Used = 0U;
            mChunks[index].Free.clear();
        }
    }
    [[nodiscard]] uint32_t Chunks() const noexcept {
        return static_cast<uint32_t>(
            std::count_if(mChunks.begin(), mChunks.end(), [](const Chunk& chunk) { return chunk.Live; }));
    }
    [[nodiscard]] uint64_t UsedBytes() const noexcept { return mUsedBytes; }
    // Free ranges of a chunk (tests: merged, in order).
    [[nodiscard]] size_t FreeRanges(uint32_t index) const noexcept {
        return index < mChunks.size() ? mChunks[index].Free.size() : 0U;
    }

  private:
    struct Range {
        uint32_t Offset = 0;
        uint32_t Bytes = 0;
    };
    struct Chunk {
        bool Live = false;
        uint32_t Used = 0;
        std::vector<Range> Free; // by offset, never adjacent
    };
    uint32_t mChunkBytes;
    uint64_t mUsedBytes = 0;
    std::vector<Chunk> mChunks;
};

// Split screen: while player 2's half is still covered at a join, one
// present of its game makes at most MaxTextures new textures, and none once
// MaxNanoseconds have passed since its first (the first is always made);
// the draws of the others use the fallback, behind the panel, and make them
// at the next presents. The default lets everything through.
struct PicaNewTextureCap {
    uint32_t MaxTextures = 0xFFFFFFFFU;
    uint64_t MaxNanoseconds = ~0ULL;
    uint32_t Made = 0;
    uint64_t FirstAt = 0;

    [[nodiscard]] bool Limited() const noexcept { return MaxTextures != 0xFFFFFFFFU || MaxNanoseconds != ~0ULL; }
    // `now` (monotonic ns): true when one more may be made now (counted).
    bool Take(uint64_t now) noexcept {
        if (Made == 0U) {
            FirstAt = now;
        } else if (Made >= MaxTextures || now - FirstAt >= MaxNanoseconds) {
            return false;
        }
        ++Made;
        return true;
    }
};

// ---- vertices -------------------------------------------------------------

constexpr uint32_t kPicaVertexAttributeCount = 16U;
// Vertex buffer slot of the constant (0, 0, 0, 1) every absent attribute
// reads, like a disabled GL attribute array; PICA bindings stay below it.
constexpr uint32_t kPicaConstantVertexBinding = 15U;

// Words deko3d 0.5.0's dkCmdBufBindVtxBuffers writes past what it reserved
// (reserve(5 * n), two 3-word commands per buffer).
[[nodiscard]] constexpr uint32_t DekoBindVtxBuffersOverrunWords(uint32_t buffers) noexcept {
    return buffers * 6U - buffers * 5U;
}
// Left unused after every piece of command memory fed to the command buffer.
// deko3d 0.5.0's dkCmdBufBindVtxBuffers reserves 5 words per buffer and writes
// 6 (two 3-word commands), and a user DkCmdBuf has no reserved words: binding
// our 16 buffers near the end of a chunk wrote up to 16 words past it, into
// the start of the next chunk, which later commands then overwrote. The GPU
// read those (p6d-p6j: "GPU rejected command list", and a method error on
// VertexArrayLimit[14] whose value was an IndependentBlend header).
constexpr uint32_t kCommandGuardBytes = 4U << 10;
static_assert(kCommandGuardBytes >= DekoBindVtxBuffersOverrunWords(kPicaVertexAttributeCount) * 4U);

constexpr uint32_t kPicaVertexStreamAlignment = 16U;

enum class PicaAttributeKind : uint8_t {
    Constant, // absent: the constant buffer
    SignedByte,
    UnsignedByte,
    SignedShort,
    Float,
};

struct PicaAttributePlan {
    PicaAttributeKind Kind = PicaAttributeKind::Constant;
    uint8_t Components = 4;
    uint8_t Binding = kPicaConstantVertexBinding;
    uint16_t Offset = 0;
};

struct PicaVertexPlan {
    std::array<PicaAttributePlan, kPicaVertexAttributeCount> Attributes{};
    // Offset of each binding's bytes in the draw's stream block.
    std::array<uint32_t, kPicaVertexAttributeCount> BindingOffset{};
    std::array<uint16_t, kPicaVertexAttributeCount> BindingStride{};
    std::array<bool, kPicaVertexAttributeCount> BindingPerInstance{};
    uint16_t BindingMask = 0;
    uint16_t AttributeMask = 0;
    uint32_t StreamBytes = 0;
    const char* Error = nullptr;
};

[[nodiscard]] constexpr PicaAttributeKind ToPicaAttributeKind(Renderer3ds::PicaVertexFormat format) noexcept {
    switch (format) {
        case Renderer3ds::PicaVertexFormat::SignedByte: return PicaAttributeKind::SignedByte;
        case Renderer3ds::PicaVertexFormat::UnsignedByte: return PicaAttributeKind::UnsignedByte;
        case Renderer3ds::PicaVertexFormat::SignedShort: return PicaAttributeKind::SignedShort;
        case Renderer3ds::PicaVertexFormat::Float: return PicaAttributeKind::Float;
    }
    return PicaAttributeKind::Constant;
}

// False (with Error) on what the GL backend rejects as invalid.
[[nodiscard]] inline bool PlanPicaVertices(std::span<const Renderer3ds::PicaVertexBindingView> bindings,
                                           std::span<const Renderer3ds::PicaVertexAttributeView> attributes,
                                           PicaVertexPlan& plan) {
    plan = {};
    uint64_t offset = 0U;
    for (const auto& binding : bindings) {
        if (binding.Binding >= kPicaConstantVertexBinding || binding.ByteStride == 0U || binding.Bytes.empty()) {
            plan.Error = "PICA vertex binding is invalid";
            return false;
        }
        // A repeated binding keeps its last bytes, as in the GL backend.
        plan.BindingMask |= static_cast<uint16_t>(1U << binding.Binding);
        offset = (offset + kPicaVertexStreamAlignment - 1U) / kPicaVertexStreamAlignment * kPicaVertexStreamAlignment;
        plan.BindingOffset[binding.Binding] = static_cast<uint32_t>(offset);
        plan.BindingStride[binding.Binding] = binding.ByteStride;
        plan.BindingPerInstance[binding.Binding] = binding.PerInstance;
        offset += binding.Bytes.size();
        if (offset > 0x7FFFFFFFULL) {
            plan.Error = "PICA vertex streams too large";
            return false;
        }
    }
    plan.StreamBytes = static_cast<uint32_t>(offset);
    for (const auto& attribute : attributes) {
        if (attribute.Location >= kPicaVertexAttributeCount || attribute.Binding >= kPicaVertexAttributeCount ||
            attribute.ComponentCount == 0U || attribute.ComponentCount > 4U) {
            plan.Error = "PICA vertex attribute is invalid";
            return false;
        }
        if ((plan.BindingMask & (1U << attribute.Binding)) == 0U) {
            plan.Error = "PICA vertex attribute has no binding";
            return false;
        }
        // DkVtxAttribState::offset has 14 bits.
        if (attribute.ByteOffset >= (1U << 14U)) {
            plan.Error = "PICA vertex attribute offset too large";
            return false;
        }
        auto& slot = plan.Attributes[attribute.Location];
        slot.Kind = ToPicaAttributeKind(attribute.Format);
        slot.Components = attribute.ComponentCount;
        slot.Binding = attribute.Binding;
        slot.Offset = attribute.ByteOffset;
        plan.AttributeMask |= static_cast<uint16_t>(1U << attribute.Location);
    }
    return true;
}

// ---- uniforms -------------------------------------------------------------

// deko3d uniform buffers: 256-byte aligned addresses, at most 64 KiB bound.
constexpr uint32_t kDekoUniformAlignment = 0x100U;
constexpr uint32_t kDekoUniformMaxBytes = 0x10000U;

[[nodiscard]] constexpr uint32_t PicaUniformBindBytes(size_t bytes) noexcept {
    const uint64_t aligned = (static_cast<uint64_t>(bytes) + kDekoUniformAlignment - 1U) / kDekoUniformAlignment *
                             kDekoUniformAlignment;
    return static_cast<uint32_t>(std::min<uint64_t>(aligned, kDekoUniformMaxBytes));
}

} // namespace Fast::Deko3d
