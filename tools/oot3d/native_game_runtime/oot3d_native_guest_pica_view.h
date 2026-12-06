#pragma once

// Split screen, slice 1 (config/split_screen mode=view): the GPU side
// of a further game instance (oot3d_native_headless_instance.h) that the
// session's one renderer draws beside player 1.
//
// The instance's thread runs the guest's command lists through the view's
// own PICA frontend and submission queue, makes the draw plans (with its own
// shader-source cache; player 1's capture and plan options,
// NativeGuestPicaViewOptions) and closes one visual frame per top-screen
// display transfer, as player 1's session does
// (oot3d_native_a32_window_frame.cpp, RunGuestRefresh and
// PresentVisualFrame). There is no dependency flush: the renderer replays a
// closed frame in the view's own render-target namespace as a CurrentFrame,
// so a raw TextureCopy makes its GPU version for the view's later draws and
// nothing is written back into the guest's memory; its PPF goes out when the
// copy is drained, as HeadlessPicaBridge does. Completions are numbered from
// a base of their own: the renderer keys copy versions by completion.
//
// Plans: with the plan worker (config/offload_split) each draw enters the
// frame as a deferred placeholder; the view's own worker (role split_plan,
// core 2) builds the plans and decodes their new textures, and the render
// thread resolves a closed frame before it draws it
// (ResolveOot3dPicaDeferredVisualFrame), building what the worker has not.
// Player 2's game thread on core 1 only captures (before: ~5 ms per refresh
// of plans and decode there, 21% of the core, both players in Kokiri Forest,
// splitperf2). Without it, the instance's thread builds them serially.
//
// Threads: TakeFrames, ReadClosedFrameCount and ReadStats are for any thread (the session's game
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
#include <memory>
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

// Player 1's capture and plan choices, which the view's thread repeats
// for player 2's draws (the session reads the config files once at its
// setup; the instance's thread reads no SD card). The defaults are the
// legacy paths, as every config/<name> set to 0. Each one leaves the
// packets, snapshots, hashes and plans the renderer reads unchanged
// (oot3d_native_pica_list_walk_tests, oot3d_native_capture_delta_tests,
// oot3d_native_pica_plan_build_tests); only the work on the thread differs.
// No capture delta: it moves the per-draw state copy to the consumer, and
// the view's consumer is its own thread (the drain takes materialized
// draws), so it would only add the replay.
struct NativeGuestPicaViewOptions {
    // config/offload_capture: draw packets built in place in the queue,
    // texture hashes in one pass, geometry hashes only for a savestate.
    bool LeanCapture = false;
    // config/list_walk_fast: the dispatch-table command-list walk.
    bool ListWalkFast = false;
    // config/vertex_snapshot_fast, config/texture_snapshot_fast: snapshots
    // viewed and certified directly, compared page by page.
    bool VertexSnapshotFast = false;
    bool TextureSnapshotFast = false;
    // The plan builder's options (config/plan_full_identity,
    // config/plan_copy_build, config/plan_one_lock): the canonical identity
    // only where the renderer reads it, plans built in place, and (with the
    // plan worker only) the worker and the render thread's resolve building
    // different slots at once. Serial builds take no cache mutex.
    bool PlanCanonicalIdentity = true;
    bool PlanInPlace = false;
    bool PlanParallel = false;
    // The new textures of its plans are decoded into the shared predecode
    // cache where they are built (the view's worker or the instance's
    // thread), so the render thread uploads them decoded
    // (config/no_texture_predecode).
    bool PredecodeTextures = false;
};

class NativeGuestPicaView {
  public:
    // A frame the renderer has not taken after this many more is dropped.
    static constexpr size_t kMaximumWaitingFrames = 8U;

    // `planWorker`: the plans are built by the view's worker (config/offload_split).
    NativeGuestPicaView(uint64_t firstCompletionId, const NativeGuestPicaViewOptions& options,
                        bool planWorker);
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
    // What the view applied of its options (the frontend's and the plan
    // builder's at construction, the queue's at Attach; null before).
    [[nodiscard]] const Oot3dNativePicaSubmissionQueue* Queue() const noexcept {
        return mQueue.has_value() ? &*mQueue : nullptr;
    }
    [[nodiscard]] const Oot3dPicaDeferredPlanBuilder& PlanBuilder() const noexcept { return mPlans->Builder; }
    // One drain pass of the work submitted since the last: plans and fills
    // and transfers into the open frame in native order, completions to the
    // guest. `signaled`: an interrupt went out (the guest runs again).
    bool Drain(NativeA32CtrHostServices& host, NativeA32Memory& memory, bool* signaled,
               std::string* error);
    // After a refresh: a new transfer into the guest's top framebuffer closes
    // the frames it completes.
    void CloseFrames(const NativeA32CtrHostServices& host);
    [[nodiscard]] uint64_t ReadClosedFrameCount() const noexcept {
        return mFramesClosed.load(std::memory_order_relaxed);
    }

    struct Frames {
        std::vector<Oot3dPicaVisualFrame> Closed;  // oldest first
        // Copy versions the view's draws may still sample when the newest
        // frame was closed: live producers and the open frame's plans (the
        // renderer keeps them pinned beside player 1's until the next frames).
        std::vector<Fast::Renderer3ds::PicaTextureCopyReference> CopyReferences;
        // With the plan worker: the plan builder that resolves Closed's
        // placeholders, kept alive with them (the view may close first).
        std::shared_ptr<const void> Plans;
    };
    // The frames closed since the last call (none: both empty).
    [[nodiscard]] Frames TakeFrames();

    struct Stats {
        uint64_t Draws = 0U;
        uint64_t DrainPasses = 0U;
        uint64_t FramesClosed = 0U;
        uint64_t FramesDropped = 0U;
        uint64_t TextureCopies = 0U;
        // The instance's thread's time making plans (with the plan worker:
        // placeholders only).
        double PlanMs = 0.0;
        // With the plan worker: plans its worker built, and those the render
        // thread built itself on resolving them (the worker had not reached
        // them yet).
        uint64_t WorkerBuilds = 0U;
        uint64_t RenderBuilds = 0U;
    };
    [[nodiscard]] Stats ReadStats() const;

  private:
    NativeGuestPicaViewOptions mOptions;
    Oot3dNativePicaFrontend mFrontend;
    uint64_t mFirstCompletionId;
    std::optional<Oot3dPicaPhysicalMemoryView> mMemoryView;
    std::optional<Oot3dNativePicaSubmissionQueue> mQueue;
    Oot3dNativePicaSubmissionQueue::TexturePayloadTransform mTexturePayloadTransform;
    // Shared with the frames handed out (Frames::Plans): the builder's
    // placeholders point back at it.
    struct PlanStage {
        Oot3dPicaVulkanShaderSourceCache ShaderCache;
        Oot3dPicaDeferredPlanBuilder Builder{ShaderCache};
    };
    std::shared_ptr<PlanStage> mPlans;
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
