#pragma once

// Save writes off the guest's thread (NativeA32CtrHostConfig::AsyncSaveWrites).
// A save on the SD (the journal's backup and temporary copy, the write, the
// fsync and the three renames of the atomic swap,
// oot3d_native_a32_ctr_save_safety.h) blocked the thread running the guest
// for 70-110 ms. With the writer, FSFILE_Write/SetSize/Flush/Close and
// svcCloseHandle of a save file post that work here and reply at once; one
// host thread runs the posted jobs in order, each exactly as the synchronous
// path did, so the journal's atomic swap, backups and failed-transaction rule
// are unchanged. Every other save access (Read, GetSize, OpenFile, the
// archive's commands, savestates) first waits for the posted jobs (Drain),
// so the guest never sees the disk behind its own writes.
//
// What changes for the guest: a write the SD refuses after the reply is not
// reported to it (it was told the write succeeded); the journal still never
// installs that transaction (the previous save stays, the temporary goes to
// <save>-backups/incompleto-*) and the writer logs it.

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace Oot3dNativeGame {

class CtrSaveWriter {
  public:
    struct Stats {
        uint64_t Jobs = 0U;
        double JobMs = 0.0;     // writer thread time in the jobs
        double MaxJobMs = 0.0;
        uint64_t Failures = 0U; // jobs that returned false
        uint64_t Drains = 0U;   // Drain calls that had to wait
        double DrainMs = 0.0;   // time those calls waited (on the guest's thread)
    };

    CtrSaveWriter() = default;
    // Runs what is still posted, then joins.
    ~CtrSaveWriter();
    CtrSaveWriter(const CtrSaveWriter&) = delete;
    CtrSaveWriter& operator=(const CtrSaveWriter&) = delete;

    // Runs `job` on the writer thread after every job posted before it (the
    // thread starts at the first post). False from the job counts a failure.
    void Post(std::function<bool()> job);
    // Returns once every posted job has run.
    void Drain();
    // A journal writer id for a save handle that writes through the writer
    // (CtrSaveJournal::BeginWrite keeps a nonzero id): far above the ids the
    // journal hands out itself.
    uint64_t NewWriterId() noexcept { return mNextWriter++; }
    [[nodiscard]] Stats ReadStats() const;

  private:
    void Run();

    mutable std::mutex mMutex;
    std::condition_variable mWake;
    std::condition_variable mIdle;
    std::deque<std::function<bool()>> mJobs;
    bool mBusy = false;
    bool mStop = false;
    Stats mStats;
    uint64_t mNextWriter = 1ULL << 48U;
    std::thread mThread;
};

} // namespace Oot3dNativeGame
