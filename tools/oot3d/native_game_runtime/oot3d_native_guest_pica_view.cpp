#include "oot3d_native_guest_pica_view.h"

#include "oot3d_native_a32_ctr_host.h"
#include "oot3d_native_a32_memory.h"
#include "oot3d_native_a32_process_image.h"

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <utility>

namespace Oot3dNativeGame {
namespace {

void SetError(std::string* error, std::string text) {
    if (error != nullptr) *error = std::move(text);
}

} // namespace

std::vector<Oot3dPicaPhysicalMemoryRegion> BuildOot3dPicaMemoryRegions(
    const NativeA32ProcessImageManifest& manifest) {
    std::vector<Oot3dPicaPhysicalMemoryRegion> regions{
        {0x20000000U, manifest.LinearHeapBaseAddress, manifest.LinearHeapSize}};
    for (const auto& region : manifest.SystemRegions) {
        if (region.Name == "ctr_vram") {
            regions.push_back({0x18000000U, region.Address, region.MappedSize});
            break;
        }
    }
    return regions;
}

NativeGuestPicaView::NativeGuestPicaView(uint64_t firstCompletionId,
                                         const NativeGuestPicaViewOptions& options, bool planWorker)
    : mOptions(options), mFirstCompletionId(firstCompletionId), mPlans(std::make_shared<PlanStage>()) {
    mFrontend.SetDiagnosticHistoryEnabled(false);
    mFrontend.SetInPlaceDrawPackets(options.LeanCapture);
    mFrontend.SetListWalkFast(options.ListWalkFast);
    // Player 1's build options on whichever thread builds (its worker or,
    // serially, the instance's thread: no cache mutex there); before Configure.
    auto& builder = mPlans->Builder;
    builder.SetBuildOptions(options.PlanCanonicalIdentity, options.PlanInPlace,
                            planWorker && options.PlanParallel);
    builder.SetPredecodeTextures(options.PredecodeTextures);
    if (planWorker) builder.Configure(true, true, SwitchThreadRole::SplitPlan);
}

void NativeGuestPicaView::Attach(NativeA32Memory& memory,
                                 const NativeA32ProcessImageManifest& manifest) {
    auto& view = mMemoryView.emplace(memory, BuildOot3dPicaMemoryRegions(manifest));
    auto& queue = mQueue.emplace(view, true);
    queue.SetFirstCompletionId(mFirstCompletionId);
    // As the session (oot3d_native_a32_window_setup.cpp): guest writes reach
    // every physical alias and end the queue's ownership of copy bytes; raw
    // copy destinations are trapped.
    memory.SetWriteObserver([this, &memory](uint32_t address, size_t size) {
        if (!mMemoryView->SynchronizeGuestWrite(memory, address, size))
            throw std::runtime_error("cannot make a guest write visible through its physical aliases");
        mQueue->NotifyGuestWrite(address, size);
    });
    queue.BindGuestWriteObservation(
        [&memory](uint32_t address, size_t size) { return memory.ObserveWrites(address, size); });
    if (mTexturePayloadTransform) queue.SetTexturePayloadTransform(mTexturePayloadTransform);
    queue.SetLeanCapture(mOptions.LeanCapture);
    queue.SetVertexSnapshotFast(mOptions.VertexSnapshotFast);
    queue.SetTextureSnapshotFast(mOptions.TextureSnapshotFast);
    mFrontend.SetPacketSink(&queue);
}

bool NativeGuestPicaView::Drain(NativeA32CtrHostServices& host, NativeA32Memory& memory,
                                bool* signaled, std::string* error) {
    *signaled = false;
    auto& queue = *mQueue;
    queue.TakePendingDraws(mDrained);
    const auto completions = queue.TakePendingCompletions();
    const auto transfers = queue.TakePendingDisplayTransfers();
    const auto fills = queue.TakePendingMemoryFills();
    if (mDrained.empty() && completions.empty() && transfers.empty() && fills.empty()) return true;
    mDrainPasses.fetch_add(1U, std::memory_order_relaxed);
    const auto signal = [&](Oot3dPicaInterruptId interrupt) {
        if (!host.SignalPicaInterrupt(memory, interrupt)) {
            SetError(error, "a PICA completion could not enter the GSP relay queue");
            return false;
        }
        *signaled = true;
        return true;
    };
    const auto submitFill = [&](const Oot3dPicaMemoryFillSubmission& fill) {
        mAccumulator.Append(fill);
        if (fill.CompletionId == 0U) return true;
        if (!fill.Interrupt.has_value()) {
            SetError(error, "a PICA memory fill completion has no interrupt");
            return false;
        }
        return signal(*fill.Interrupt);
    };
    const auto submitTransfer = [&](const Oot3dPicaDisplayTransferSubmission& transfer) {
        mAccumulator.Append(transfer);
        mTransfersByOutput[transfer.Transfer.OutputAddress] = transfer;
        if (transfer.Transfer.TextureCopyBytes != 0U)
            mTextureCopies.fetch_add(1U, std::memory_order_relaxed);
        // Player 1's raw copy signals PPF once the renderer wrote the guest's
        // bytes; this view's copy is GPU-only, so it signals at once.
        return !transfer.SignalInterrupt || signal(Oot3dPicaInterruptId::Ppf);
    };
    size_t completionIndex = 0U;
    size_t fillIndex = 0U;
    size_t transferIndex = 0U;
    while (transferIndex < transfers.size() &&
           transfers[transferIndex].AfterDrawSubmissionId <= mLastDrawId) {
        if (!submitTransfer(transfers[transferIndex++])) return false;
    }
    // With the plan worker the submissions become a batch its worker builds
    // (the drained vector comes back empty with a recycled batch's capacity);
    // published when the pass ends, an error's included, so every
    // placeholder already in a frame can be resolved.
    auto& builder = mPlans->Builder;
    std::shared_ptr<Oot3dPicaDeferredPlanBatch> batch;
    if (builder.Deferred() && !mDrained.empty()) batch = builder.BeginBatch(mDrained);
    struct PublishAtEnd {
        Oot3dPicaDeferredPlanBuilder& Builder;
        std::shared_ptr<Oot3dPicaDeferredPlanBatch>& Batch;
        ~PublishAtEnd() { Builder.Publish(std::move(Batch)); }
    } publish{builder, batch};
    auto& draws = batch != nullptr ? batch->Submissions : mDrained;
    const auto planStart = std::chrono::steady_clock::now();
    for (size_t index = 0U; index < draws.size(); ++index) {
        const auto& draw = draws[index];
        while (fillIndex < fills.size() && fills[fillIndex].BeforeDrawSubmissionId <= draw.Id) {
            if (!submitFill(fills[fillIndex++])) return false;
        }
        if (batch != nullptr) {
            builder.FillDeferredPlan(batch, index, mAccumulator.EmplaceDraw());
        } else {
            Oot3dPicaVulkanDrawPlan plan;
            if (!builder.Build(draws[index], plan, error)) return false;
            // Its new textures decoded here, on the instance's thread, as
            // player 1's plan worker does (SetPredecodeTextures).
            builder.PredecodeTextures(plan);
            mAccumulator.Append(std::move(plan));
        }
        while (completionIndex < completions.size() &&
               completions[completionIndex].AfterDrawSubmissionId == draw.Id) {
            if (!signal(completions[completionIndex++].Interrupt)) return false;
        }
        mLastDrawId = draw.Id;
        while (transferIndex < transfers.size() &&
               transfers[transferIndex].AfterDrawSubmissionId == draw.Id) {
            if (!submitTransfer(transfers[transferIndex++])) return false;
        }
    }
    mPlanNanoseconds.fetch_add(
        static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                  std::chrono::steady_clock::now() - planStart)
                                  .count()),
        std::memory_order_relaxed);
    mDraws.fetch_add(draws.size(), std::memory_order_relaxed);
    mDrained.clear();
    if (completionIndex != completions.size()) {
        SetError(error, "a PICA completion did not match a submitted draw");
        return false;
    }
    while (fillIndex < fills.size()) {
        if (!submitFill(fills[fillIndex++])) return false;
    }
    if (transferIndex != transfers.size()) {
        SetError(error, "a PICA display transfer did not match a submitted draw");
        return false;
    }
    return true;
}

void NativeGuestPicaView::CloseFrames(const NativeA32CtrHostServices& host) {
    if (host.LcdForceBlack()) return;
    const auto top = host.TopFramebuffer();
    if (!top.has_value()) return;
    auto selected = mTransfersByOutput.find(top->AddressLeft);
    if (selected == mTransfersByOutput.end() && top->AddressRight != top->AddressLeft)
        selected = mTransfersByOutput.find(top->AddressRight);
    if (selected == mTransfersByOutput.end() ||
        selected->second.CompletionId == mLastSelectedCompletionId)
        return;
    const auto topTransfer = selected->second;
    mLastSelectedCompletionId = topTransfer.CompletionId;
    auto closed = mAccumulator.FinishFrames(topTransfer, mTopDisplayOutputs);
    if (std::find(mTopDisplayOutputs.begin(), mTopDisplayOutputs.end(),
                  topTransfer.OutputPhysicalAddress) == mTopDisplayOutputs.end()) {
        if (mTopDisplayOutputs.size() == 4U) mTopDisplayOutputs.erase(mTopDisplayOutputs.begin());
        mTopDisplayOutputs.push_back(topTransfer.OutputPhysicalAddress);
    }
    if (closed.empty()) return;
    mFramesClosed.fetch_add(closed.size(), std::memory_order_relaxed);
    std::vector<Fast::Renderer3ds::PicaTextureCopyReference> references;
    mQueue->CollectLiveCopyReferences(references);
    for (const auto& plan : mAccumulator.PendingDraws())
        CollectOot3dPicaPlanCopyReferences(plan, references);
    std::lock_guard lock(mFramesMutex);
    for (auto& frame : closed) mFrames.Closed.push_back(std::move(frame));
    if (mFrames.Closed.size() > kMaximumWaitingFrames) {
        const auto dropped = mFrames.Closed.size() - kMaximumWaitingFrames;
        mFrames.Closed.erase(mFrames.Closed.begin(),
                             mFrames.Closed.begin() + static_cast<std::ptrdiff_t>(dropped));
        mFramesDropped.fetch_add(dropped, std::memory_order_relaxed);
    }
    mFrames.CopyReferences = std::move(references);
}

NativeGuestPicaView::Frames NativeGuestPicaView::TakeFrames() {
    Frames frames;
    {
        std::lock_guard lock(mFramesMutex);
        frames = std::exchange(mFrames, {});
    }
    if (mPlans->Builder.Deferred() && !frames.Closed.empty()) frames.Plans = mPlans;
    return frames;
}

NativeGuestPicaView::Stats NativeGuestPicaView::ReadStats() const {
    const auto plans = mPlans->Builder.Stats();
    return {mDraws.load(std::memory_order_relaxed),
            mDrainPasses.load(std::memory_order_relaxed),
            mFramesClosed.load(std::memory_order_relaxed),
            mFramesDropped.load(std::memory_order_relaxed),
            mTextureCopies.load(std::memory_order_relaxed),
            static_cast<double>(mPlanNanoseconds.load(std::memory_order_relaxed)) / 1.0e6,
            plans.WorkerBuilds,
            plans.ConsumerBuilds};
}

} // namespace Oot3dNativeGame
