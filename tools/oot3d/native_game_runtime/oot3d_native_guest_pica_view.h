#pragma once

// Split screen, slice 1 (config/split_screen mode=view): the GPU side
// of a further game instance (oot3d_native_headless_instance.h) that the
// session's one renderer draws beside player 1.
//
// The instance's thread runs the guest's command lists through the view's
// own PICA frontend and submission queue, builds the draw plans (serially,
// with its own shader-source cache) and closes one visual frame per
// top-screen display transfer, as player 1's session does
// (oot3d_native_a32_window_frame.cpp, RunGuestRefresh and
// PresentVisualFrame). There is no dependency flush: the renderer replays a
// closed frame in the view's own render-target namespace as a CurrentFrame,
// so a raw TextureCopy makes its GPU version for the view's later draws and
// nothing is written back into the guest's memory; its PPF goes out when the
// copy is drained, as HeadlessPicaBridge does. Completions are numbered from
// a base of their own: the renderer keys copy versions by completion.
//
// Threads: TakeFrames and ReadStats are for any thread (the session's game
// thread takes the frames once per host frame and hands them to its render
// thread); everything else belongs to the instance's thread.

#include "fast/renderer3ds/pica_native_state.h"
#include "oot3d_native_pica_deferred_plan.h"
#include "oot3d_native_pica_frontend.h"
#include "oot3d_native_pica_submission.h"
#include "oot3d_native_pica_visual_frame.h"
#include "oot3d_native_pica_vulkan_plan.h"

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace Oot3dNativeGame {

class NativeA32CtrHostServices;
class NativeA32Memory;
struct NativeA32ProcessImageManifest;

// The physical ranges the PICA reads (FCRAM linear heap, VRAM) and where the
// image maps them.
std::vector<Oot3dPicaPhysicalMemoryRegion> BuildOot3dPicaMemoryRegions(
    const NativeA32ProcessImageManifest& manifest);

class NativeGuestPicaView {
  public:
    // A frame the renderer has not taken after this many more is dropped.
    static constexpr size_t kMaximumWaitingFrames = 8U;

    explicit NativeGuestPicaView(uint64_t firstCompletionId);
    NativeGuestPicaView(const NativeGuestPicaView&) = delete;
    NativeGuestPicaView& operator=(const NativeGuestPicaView&) = delete;

    // The host services' PicaFrontend.
    [[nodiscard]] Oot3dNativePicaFrontend& Frontend() noexcept { return mFrontend; }
    // After the image is mounted, before the guest runs: the physical memory
    // view, the submission queue and the guest-write observation.
    void Attach(NativeA32Memory& memory, const NativeA32ProcessImageManifest& manifest);
    // The physical memory view Attach made (null before): the instance's
    // thread reads its HUD textures through it.
    [[nodiscard]] const Oot3dPicaPhysicalMemoryView* MemoryView() const noexcept {
        return mMemoryView.has_value() ? &*mMemoryView : nullptr;
    }
    // Before Attach: texture payloads pass through this on their way to the
    // renderer (split screen: player 2's TopScreen texture pack, as player
    // 1's submission queue's).
    void SetTexturePayloadTransform(Oot3dNativePicaSubmissionQueue::TexturePayloadTransform transform) {
        mTexturePayloadTransform = std::move(transform);
    }
    // Any thread (as player 1's plan builder's setting): its drains decode
    // the new textures of their plans into the shared predecode cache on the
    // instance's thread, so the render thread uploads them decoded.
    void SetPredecodeTextures(bool enabled) noexcept { mPlanBuilder.SetPredecodeTextures(enabled); }
    // One drain pass of the work submitted since the last: plans and fills
    // and transfers into the open frame in native order, completions to the
    // guest. `signaled`: an interrupt went out (the guest runs again).
    bool Drain(NativeA32CtrHostServices& host, NativeA32Memory& memory, bool* signaled,
               std::string* error);
    // After a refresh: a new transfer into the guest's top framebuffer closes
    // the frames it completes.
    void CloseFrames(const NativeA32CtrHostServices& host);

    struct Frames {
        std::vector<Oot3dPicaVisualFrame> Closed;  // oldest first
        // Copy versions the view's draws may still sample when the newest
        // frame was closed: live producers and the open frame's plans (the
        // renderer keeps them pinned beside player 1's until the next frames).
        std::vector<Fast::Renderer3ds::PicaTextureCopyReference> CopyReferences;
    };
    // The frames closed since the last call (none: both empty).
    [[nodiscard]] Frames TakeFrames();

    struct Stats {
        uint64_t Draws = 0U;
        uint64_t DrainPasses = 0U;
        uint64_t FramesClosed = 0U;
        uint64_t FramesDropped = 0U;
        uint64_t TextureCopies = 0U;
        double PlanMs = 0.0;
    };
    [[nodiscard]] Stats ReadStats() const;

  private:
    Oot3dNativePicaFrontend mFrontend;
    uint64_t mFirstCompletionId;
    std::optional<Oot3dPicaPhysicalMemoryView> mMemoryView;
    std::optional<Oot3dNativePicaSubmissionQueue> mQueue;
    Oot3dNativePicaSubmissionQueue::TexturePayloadTransform mTexturePayloadTransform;
    Oot3dPicaVulkanShaderSourceCache mShaderCache;
    Oot3dPicaDeferredPlanBuilder mPlanBuilder{mShaderCache};
    Oot3dPicaVisualFrameAccumulator mAccumulator;
    std::vector<Oot3dPicaDrawSubmission> mDrained;
    std::map<uint32_t, Oot3dPicaDisplayTransferSubmission> mTransfersByOutput;
    // Output addresses of selected top-screen transfers (the display
    // framebuffers), as the session's topDisplayOutputs.
    std::vector<uint32_t> mTopDisplayOutputs;
    uint64_t mLastSelectedCompletionId = 0U;
    uint64_t mLastDrawId = 0U;

    std::mutex mFramesMutex;
    Frames mFrames;

    std::atomic<uint64_t> mDraws{0U};
    std::atomic<uint64_t> mDrainPasses{0U};
    std::atomic<uint64_t> mFramesClosed{0U};
    std::atomic<uint64_t> mFramesDropped{0U};
    std::atomic<uint64_t> mTextureCopies{0U};
    std::atomic<uint64_t> mPlanNanoseconds{0U};
};

} // namespace Oot3dNativeGame
