#include "oot3d_native_a32_ctr_save_writer.h"

#include <algorithm>
#include <utility>

namespace Oot3dNativeGame {

CtrSaveWriter::~CtrSaveWriter() {
    {
        const std::lock_guard<std::mutex> lock(mMutex);
        mStop = true;
    }
    mWake.notify_all();
    if (mThread.joinable()) mThread.join();
}

void CtrSaveWriter::Post(std::function<bool()> job) {
    {
        const std::lock_guard<std::mutex> lock(mMutex);
        mJobs.push_back(std::move(job));
        if (!mThread.joinable()) mThread = std::thread([this] { Run(); });
    }
    mWake.notify_one();
}

void CtrSaveWriter::Drain() {
    std::unique_lock<std::mutex> lock(mMutex);
    if (mJobs.empty() && !mBusy) return;
    const auto begin = std::chrono::steady_clock::now();
    mIdle.wait(lock, [&] { return mJobs.empty() && !mBusy; });
    ++mStats.Drains;
    mStats.DrainMs +=
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
}

CtrSaveWriter::Stats CtrSaveWriter::ReadStats() const {
    const std::lock_guard<std::mutex> lock(mMutex);
    return mStats;
}

void CtrSaveWriter::Run() {
    std::unique_lock<std::mutex> lock(mMutex);
    while (true) {
        mWake.wait(lock, [&] { return mStop || !mJobs.empty(); });
        if (mJobs.empty()) return; // stopping with nothing left
        auto job = std::move(mJobs.front());
        mJobs.pop_front();
        mBusy = true;
        lock.unlock();
        const auto begin = std::chrono::steady_clock::now();
        const bool ok = job();
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
        lock.lock();
        mBusy = false;
        ++mStats.Jobs;
        mStats.JobMs += ms;
        mStats.MaxJobMs = std::max(mStats.MaxJobMs, ms);
        mStats.Failures += ok ? 0U : 1U;
        if (mJobs.empty()) mIdle.notify_all();
    }
}

} // namespace Oot3dNativeGame
