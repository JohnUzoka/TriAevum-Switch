// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Guest UI meshes: SariaUI's guest_ui_mesh.h and guest_texture_transfer.h
// (tgacquin/oot3d-sariaui 40703bf5, GPL-2.0-or-later) for this runtime. A
// mesh of up to `Quads` independent quads, drawn by the game's own UI model
// code with a borrowed native model's material: its vertex block, sampler
// and (unless borrowed) linear texture are allocated once from the SDK
// linear heap and kept; each frame the geometry is uploaded and the model
// drawn. The work is a sequence of native calls issued from a block-entry
// hook: each call returns to the hook pc (r14), where the hook calls Resume
// for the next one; when the sequence ends the caller's registers are back
// and the hooked block runs natively. A call is a pc to leave the compiled
// graph at (Oot3dWholeAotExitAt) with `state` holding its arguments.
//
// EUR functions (identical to USA Rev 1 below 0x376A60; 0x003F9680 checked
// with tools/oot3d/sariaui/usa_to_eur_map.py):
//   0x002A8BDC SDK linear allocator (r0=0x10000, r1=0x101, r2=0, r3=bytes)
//   0x00348F34 mesh setup from a vertex descriptor
//   0x0034897C model creation (r1=mesh, r2=material)
//   0x0036759C / 0x00317D1C / 0x002F9934 position / UV / colour upload
//   0x003F9680 model draw
// Reusable for the HUD's bubbles (oot3d_saria_hud_buttons.h) and, later, the
// pause pages and maps.

#include "recomp/a32_runtime.h"

#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Oot3dNativeGame::GuestUi {

using U32 = std::uint32_t;

inline constexpr U32 kLinearAllocate = 0x002A8BDCU;
inline constexpr U32 kMeshSetup = 0x00348F34U;
inline constexpr U32 kModelCreate = 0x0034897CU;
inline constexpr U32 kUploadPositions = 0x0036759CU;
inline constexpr U32 kUploadUvs = 0x00317D1CU;
inline constexpr U32 kUploadColors = 0x002F9934U;
inline constexpr U32 kModelDraw = 0x003F9680U;
inline constexpr U32 kBoardModelVtable = 0x004EBD60U;
inline constexpr U32 kLinearHeapBase = 0x14000000U, kLinearHeapEnd = 0x1C000000U;

// The EUR words the engine assumes: the function entries and the model
// vtable's draw slot.
struct CodeWord {
  U32 Address, Word;
};
inline constexpr std::array<CodeWord, 8> kGuestUiCode{{
    {0x002A8BDCU, 0xE1A02000U},
    {0x00348F34U, 0xE92D4070U},
    {0x0034897CU, 0xE92D41F0U},
    {0x0036759CU, 0xE92D4070U},
    {0x00317D1CU, 0xE92D41F0U},
    {0x002F9934U, 0xE92D41F0U},
    {0x003F9680U, 0xE59F1030U},
    {0x004EBD6CU, 0x003F9680U},
}};

inline bool Pointer(U32 address, U32 bytes) {
  return address >= 0x00100000U && (address & 3U) == 0U && address <= 0x3FFFFFFFU - bytes;
}

template <typename M> std::optional<U32> Read(M &m, U32 address) {
  U32 value = 0U;
  if (!m.Read32(address, &value)) return std::nullopt;
  return value;
}
template <typename M> bool Is(M &m, U32 address, U32 expected) { return Read(m, address) == expected; }

template <typename M> bool CodeMatches(M &m) {
  for (const auto &word : kGuestUiCode)
    if (!Is(m, word.Address, word.Word)) return false;
  return true;
}

// guest_texture_transfer.h: every word readable before any is written.
template <typename M> bool WriteTextureWords(M &m, U32 address, std::span<const U32> words) {
  for (std::size_t i = 0; i < words.size(); ++i)
    if (!Read(m, address + U32(i * 4U))) return false;
  for (std::size_t i = 0; i < words.size(); ++i) m.Write32(address + U32(i * 4U), words[i]);
  return true;
}

// pause_prompts.h QuadGeometry: screen-space quads (top-left, top-right,
// bottom-left, bottom-right), their UVs and RGBA colours.
template <unsigned Capacity> struct QuadGeometry {
  std::array<float, Capacity * 12U> Positions{};
  std::array<float, Capacity * 8U> Uvs{};
  std::array<float, Capacity * 16U> Colors{};
  unsigned Count = 0U;
  static constexpr unsigned kCapacity = Capacity;
  void Add(float x, float y, float width, float height, float u0, float v0, float u1, float v1) {
    if (Count == Capacity) return;
    const std::array<float, 12> v{x, y, 0, x + width, y, 0, x, y + height, 0, x + width, y + height, 0};
    const std::array<float, 8> uv{u0, v0, u1, v0, u0, v1, u1, v1};
    std::copy(v.begin(), v.end(), Positions.begin() + Count * 12U);
    std::copy(uv.begin(), uv.end(), Uvs.begin() + Count * 8U);
    std::fill_n(Colors.begin() + Count * 16U, 16U, 1.0F);
    ++Count;
  }
};

// One generated mesh. `Geometry` is a QuadGeometry; TextureFormat 0 (RGBA8),
// 4 (RGBA4), 12 (ETC1) or 13 (ETC1A4); BorrowTexture: the source model's
// sampler and texture instead of an own one; ActiveRange: only Count quads
// are drawn; SourcePose (with BorrowTexture): the source's pose each frame,
// else the mesh keeps the identity.
template <class Geometry, unsigned TextureWidth, unsigned TextureHeight, unsigned TextureFormat = 0U,
          bool BorrowTexture = false, bool ActiveRange = false, bool SourcePose = true>
class Mesh {
  static_assert(TextureFormat == 0U || TextureFormat == 4U || TextureFormat == 12U || TextureFormat == 13U);

public:
  static constexpr U32 Quads = Geometry::kCapacity;
  static constexpr U32 Descriptor = 0x1C0U, Positions = 0x2E0U, Uvs = Positions + Quads * 48U,
                       Colors = Uvs + Quads * 32U, Indices = Colors + Quads * 64U,
                       Cookie = (Indices + Quads * 12U + 15U) & ~15U, AllocationSize = (Cookie + 16U + 63U) & ~31U,
                       TextureBytes = TextureFormat == 13U   ? TextureWidth * TextureHeight
                                      : TextureFormat == 12U ? TextureWidth * TextureHeight / 2U
                                                             : TextureWidth * TextureHeight * (TextureFormat == 4U ? 2U : 4U);
  static constexpr U32 kMagic = 0x4F554931U;
  enum class Stage : std::uint8_t { Idle, Allocate, TextureAllocate, Setup, Model, Positions, Uvs, Colors, Draw };

  bool Pending() const noexcept { return mStage != Stage::Idle; }
  bool Drawing() const noexcept { return mStage == Stage::Draw; }
  // The last sequence reached its draw call's return.
  bool Drew() const noexcept { return mDrew; }
  U32 Model() const noexcept { return mModel; }
  U32 Block() const noexcept { return mBlock; }
  U32 Texture() const noexcept { return mTexture; }
  // Creations that failed (a stage's checks), kept for a log line.
  std::uint64_t Failures() const noexcept { return mFailures; }
  // A state load or a new session: the guest memory is someone else's now.
  void Forget() noexcept { *this = Mesh{}; }

  // Starts this frame's draw with `geometry` (and `image`, the texture's
  // words, when the texture is the mesh's own), borrowing `sourceModel`'s
  // material. Returns the first call's pc, or nothing (nothing to do; the
  // registers are untouched). `returnPc`: the hook pc the calls return to.
  template <typename M>
  std::optional<U32> Begin(M &m, oot3d::recomp::a32::GuestState &state, U32 returnPc, const Geometry &geometry,
                           std::span<const U32> image, U32 sourceModel) {
    if (Pending() || geometry.Count == 0U || geometry.Count > Quads ||
        (!BorrowTexture && image.size() * 4U != TextureBytes))
      return std::nullopt;
    if (!Pointer(sourceModel, 0x1E4U) || !Is(m, sourceModel, kBoardModelVtable)) return std::nullopt;
    // A menu can expose a model before its descriptor and material exist.
    const U32 material = Read(m, sourceModel + 0x1DCU).value_or(0U);
    const U32 descriptor = Read(m, Read(m, sourceModel + 4U).value_or(0U)).value_or(0U);
    if (!Pointer(material, 0x234U) || !Pointer(descriptor, 0x120U)) return std::nullopt;
    if (mCreationFailed && mFailedStage != Stage::Allocate && mFailedStage != Stage::TextureAllocate &&
        mFailedStage != Stage::Setup)
      return std::nullopt;
    mSource = sourceModel;
    mGeometry = geometry;
    mReturn = returnPc;
    mDrew = false;
    mSaved = state.r;
    if (mCreationFailed) {
      // Retry the failed stage with the resources already kept.
      mCreationFailed = false;
      mPixels.assign(image.begin(), image.end());
      mStage = mFailedStage;
      if (mStage != Stage::Allocate && !SetGeometry(m)) {
        mCreationFailed = true;
        mStage = Stage::Idle;
        return std::nullopt;
      }
      if (mStage == Stage::TextureAllocate || (mStage == Stage::Allocate && mBlock == 0U))
        return Call(state, mStage, kLinearAllocate, 0x10000U, 0x101U, 0U,
                    mStage == Stage::Allocate ? AllocationSize : TextureBytes);
      // As if the failed call had just returned: the kept block is prepared
      // again, or the setup's result is used.
      state.r[0] = mBlock;
      return Resume(m, state);
    }
    if (!Owned(m)) {
      // The 512 KiB C++ heap is too small for these: the SDK linear heap.
      mPixels.assign(image.begin(), image.end());
      mBlock = mModel = mTexture = mRenderer = 0U;
      return Call(state, Stage::Allocate, kLinearAllocate, 0x10000U, 0x101U, 0U, AllocationSize);
    }
    // Ours from an earlier frame: rebind to this frame's source and draw.
    if (!BorrowTexture && image.size() == mPixels.size() && !std::equal(image.begin(), image.end(), mPixels.begin())) {
      mPixels.assign(image.begin(), image.end());
      if (!WriteTextureWords(m, mTexture, mPixels)) return Abandon(state);
    }
    if (!RefreshModel(m) || !SetGeometry(m)) return Abandon(state);
    return Call(state, Stage::Positions, kUploadPositions, mBlock, DrawQuads() * 48U, mBlock + Positions);
  }

  // At the hook pc while Pending(): the last call returned (its result in
  // r0). The next call's pc, or nothing: the sequence ended and the
  // registers are the caller's again.
  template <typename M> std::optional<U32> Resume(M &m, oot3d::recomp::a32::GuestState &state) {
    switch (mStage) {
    case Stage::Allocate: {
      mBlock = state.r[0];
      if (mBlock < kLinearHeapBase || mBlock > kLinearHeapEnd - AllocationSize || (mBlock & 127U) != 0U || !Prepare(m))
        return Finish(m, state);
      if constexpr (BorrowTexture)
        return Call(state, Stage::Setup, kMeshSetup, mBlock, mBlock + Descriptor, 0U);
      // GPU-addressable linear memory for the texture too.
      return Call(state, Stage::TextureAllocate, kLinearAllocate, 0x10000U, 0x101U, 0U, TextureBytes);
    }
    case Stage::TextureAllocate: {
      mTexture = state.r[0];
      if (mTexture < kLinearHeapBase || mTexture > kLinearHeapEnd - TextureBytes || (mTexture & 127U) != 0U ||
          !WriteTextureWords(m, mTexture, mPixels))
        return Finish(m, state);
      return Call(state, Stage::Setup, kMeshSetup, mBlock, mBlock + Descriptor, 0U);
    }
    case Stage::Setup: {
      if constexpr (BorrowTexture) {
        const U32 mesh = Read(m, mSource + 4U).value_or(0U);
        for (U32 i = 0; i < 0x60U; i += 4U) {
          const auto word = Read(m, mesh + 0x13CU + i);
          if (!word) return Finish(m, state);
          m.Write32(mBlock + 0x13CU + i, *word);
        }
      } else {
        // Own sampler: linear, clamped, no mipmaps.
        for (U32 i = 0; i < 0x60U; i += 4U) m.Write32(mBlock + 0x13CU + i, 0U);
        m.Write32(mBlock + 0x13CU, 1U);
        m.Write32(mBlock + 0x140U, 3U);
        m.Write32(mBlock + 0x158U, mTexture);
        m.Write32(mBlock + 0x15CU, TextureWidth | (TextureHeight << 16));
        m.Write32(mBlock + 0x164U, TextureFormat);
      }
      const U32 material = Read(m, mSource + 0x1DCU).value_or(0U);
      if (!Pointer(material, 0x234U)) return Finish(m, state);
      return Call(state, Stage::Model, kModelCreate, 0U, mBlock, material);
    }
    case Stage::Model: {
      mModel = state.r[0];
      if (!Pointer(mModel, 0x1E4U) || !Is(m, mModel, kBoardModelVtable)) return Finish(m, state);
      mRenderer = Read(m, mModel + 8U).value_or(0U);
      if (!RefreshModel(m)) return Finish(m, state);
      m.Write32(mBlock + Cookie, kMagic);
      m.Write32(mBlock + Cookie + 4U, mRenderer);
      m.Write32(mBlock + Cookie + 8U, mModel);
      m.Write32(mBlock + Cookie + 12U, mTexture);
      return Call(state, Stage::Positions, kUploadPositions, mBlock, DrawQuads() * 48U, mBlock + Positions);
    }
    case Stage::Positions: return Call(state, Stage::Uvs, kUploadUvs, mBlock, DrawQuads() * 32U, mBlock + Uvs);
    case Stage::Uvs: return Call(state, Stage::Colors, kUploadColors, mBlock, DrawQuads() * 64U, mBlock + Colors);
    case Stage::Colors: {
      const U32 count = Read(m, mBlock + 0x128U).value_or(0U), current = Read(m, mBlock + 0x124U).value_or(0U);
      if (count < 1U || count > 2U || current >= count) return Finish(m, state);
      if constexpr (BorrowTexture) {
        // The source's pose, tint and sampler each frame, fades included.
        if constexpr (SourcePose)
          for (U32 at = 0xCU; at <= 0x38U; at += 4U) m.Write32(mModel + at, Read(m, mSource + at).value_or(0U));
        for (U32 at = 0xF0U; at <= 0xFCU; at += 4U) m.Write32(mModel + at, Read(m, mSource + at).value_or(0U));
        const U32 mesh = Read(m, mSource + 4U).value_or(0U);
        for (U32 at = 0x13CU; at < 0x19CU; at += 4U) m.Write32(mBlock + at, Read(m, mesh + at).value_or(0U));
      }
      // The vertex colours carry the fade: the borrowed material's alpha
      // (the source's own fade) must not multiply it again.
      m.Write32(mModel + 0xFCU, std::bit_cast<U32>(1.0F));
      if (mSamplerOverride) {
        for (U32 i = 0; i < mSampler.size(); ++i) m.Write32(mBlock + 0x13CU + i * 4U, mSampler[i]);
      }
      m.Write32(mBlock + 0x124U, (current + 1U) % count);
      return Call(state, Stage::Draw, kModelDraw, mModel, 0U, 0U);
    }
    case Stage::Draw:
    case Stage::Idle: break;
    }
    return Finish(m, state);
  }

  // hud_buttons.h BindIconSampler: draw with another native model's sampler
  // and texture binding (an icon atlas) instead of the source's.
  void OverrideSampler(const std::optional<std::array<U32, 0x60U / 4U>> &sampler) {
    mSamplerOverride = sampler.has_value();
    if (sampler) mSampler = *sampler;
  }

private:
  U32 DrawQuads() const noexcept { return ActiveRange ? mGeometry.Count : Quads; }

  std::optional<U32> Call(oot3d::recomp::a32::GuestState &state, Stage next, U32 function, U32 a, U32 b, U32 c,
                          U32 d = 0U) {
    mStage = next;
    state.r[0] = a, state.r[1] = b, state.r[2] = c, state.r[3] = d;
    state.r[14] = mReturn;
    state.r[15] = function;
    return function;
  }

  std::optional<U32> Abandon(oot3d::recomp::a32::GuestState &state) {
    state.r = mSaved;
    mStage = Stage::Idle;
    return std::nullopt;
  }

  template <typename M> std::optional<U32> Finish(M &m, oot3d::recomp::a32::GuestState &state) {
    // A creation that failed keeps what it built (retried from that stage
    // next frame) instead of allocating another set every frame.
    if (mStage != Stage::Draw && mBlock != 0U && !Owned(m)) {
      mCreationFailed = true;
      mFailedStage = mStage;
      ++mFailures;
    }
    mDrew = mStage == Stage::Draw;
    return Abandon(state);
  }

  template <typename M> bool Owned(M &m) const {
    return Pointer(mBlock, AllocationSize) && Pointer(mModel, 0x1E4U) && Is(m, mBlock + Cookie, kMagic) &&
           Is(m, mBlock + Cookie + 4U, mRenderer) && Is(m, mBlock + Cookie + 8U, mModel) &&
           Is(m, mModel, kBoardModelVtable) && Is(m, mModel + 4U, mBlock) && Pointer(mRenderer, 0x35CU) &&
           Is(m, mModel + 8U, mRenderer) &&
           (BorrowTexture || (mTexture >= kLinearHeapBase && mTexture <= kLinearHeapEnd - TextureBytes &&
                              (mTexture & 127U) == 0U && Is(m, mBlock + Cookie + 12U, mTexture) &&
                              Is(m, mBlock + 0x158U, mTexture) && Is(m, mBlock + 0x164U, TextureFormat)));
  }

  // BoardModel +0x1DC owns a material; the renderer's +0x358 only borrows
  // one. Never take the source's ownership.
  template <typename M> bool RefreshModel(M &m) {
    std::array<U32, 0x1E4U / 4U> copy{};
    for (U32 i = 0; i < copy.size(); ++i) {
      const auto value = Read(m, mSource + i * 4U);
      if (!value || !Read(m, mModel + i * 4U)) return false;
      copy[i] = *value;
    }
    copy[1] = mBlock;
    copy[2] = mRenderer;
    copy[0x174U / 4U] = DrawQuads() * 6U;
    copy[0x178U / 4U] &= ~0x60U;
    copy[0x1DCU / 4U] = 0U;
    constexpr std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    for (U32 i = 0; i < identity.size(); ++i) copy[3U + i] = std::bit_cast<U32>(identity[i]);
    for (U32 i = 0; i < copy.size(); ++i) m.Write32(mModel + i * 4U, copy[i]);
    const U32 material = Read(m, mSource + 0x1DCU).value_or(0U);
    if (!Pointer(mRenderer, 0x35CU) || !Pointer(material, 0x234U)) return false;
    m.Write32(mModel + 0x1DCU, 0U);
    m.Write32(mRenderer + 0x358U, material);
    return true;
  }

  template <typename M> bool SetGeometry(M &m) {
    const auto write = [&](U32 at, std::span<const float> values) {
      for (std::size_t i = 0; i < values.size(); ++i) m.Write32(mBlock + at + U32(i * 4U), std::bit_cast<U32>(values[i]));
    };
    if (!Pointer(mBlock, AllocationSize)) return false;
    write(Positions, std::span<const float>(mGeometry.Positions).first(DrawQuads() * 12U));
    write(Uvs, std::span<const float>(mGeometry.Uvs).first(DrawQuads() * 8U));
    write(Colors, std::span<const float>(mGeometry.Colors).first(DrawQuads() * 16U));
    return true;
  }

  // The vertex descriptor (the source mesh's, with our streams), indices and
  // the first geometry.
  template <typename M> bool Prepare(M &m) {
    const U32 descriptor = Read(m, Read(m, mSource + 4U).value_or(0U)).value_or(0U);
    if (!Pointer(mBlock, AllocationSize) || !Pointer(descriptor, 0x120U)) return false;
    std::array<U32, 0x120U / 4U> copy{};
    for (U32 i = 0; i < copy.size(); ++i) {
      const auto value = Read(m, descriptor + i * 4U);
      if (!value) return false;
      copy[i] = *value;
    }
    for (U32 i = 0; i < AllocationSize; i += 4U)
      if (!Read(m, mBlock + i)) return false;
    copy[0] = mBlock + Positions;
    copy[1] = mBlock + Uvs;
    copy[2] = mBlock + Colors;
    copy[3] = Quads * 4U;
    copy[4] = mBlock + Indices;
    copy[5] = Quads * 6U;
    // Independent indexed triangle pairs (a strip donor would join panels)
    // with our UV and colour streams enabled.
    copy[7] = (copy[7] | 0x120U) & ~0x18U;
    for (U32 i = 0; i < copy.size(); ++i) m.Write32(mBlock + Descriptor + i * 4U, copy[i]);
    for (U32 q = 0; q < Quads; ++q) {
      const U32 b = q * 4U, at = mBlock + Indices + q * 12U;
      m.Write32(at, b | ((b + 2U) << 16));
      m.Write32(at + 4U, (b + 1U) | ((b + 1U) << 16));
      m.Write32(at + 8U, (b + 2U) | ((b + 3U) << 16));
    }
    return SetGeometry(m);
  }

  Stage mStage = Stage::Idle;
  bool mCreationFailed = false, mDrew = false;
  Stage mFailedStage = Stage::Idle;
  std::uint64_t mFailures = 0U;
  U32 mBlock = 0U, mModel = 0U, mSource = 0U, mReturn = 0U, mTexture = 0U, mRenderer = 0U;
  std::array<U32, 16> mSaved{};
  std::vector<U32> mPixels;
  Geometry mGeometry{};
  bool mSamplerOverride = false;
  std::array<U32, 0x60U / 4U> mSampler{};
};

} // namespace Oot3dNativeGame::GuestUi
