#pragma once
// The Switch updater (L3+R3 > Updates): checks GitHub Releases and installs
// a release on a worker thread. The rules (which release, which files, how
// files are swapped) are in oot3d_update_release.h; this is the network,
// download and thread part. Sockets and libcurl are only up while a check
// or download runs.
#include "oot3d_update_release.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace Oot3dNativeGame {

inline constexpr std::string_view kLaunchedOtherNroMessage =
    "Updates can only replace switch/oot3dre/oot3d_native_game.nro. Launch that file from the Homebrew Menu, "
    "or recreate your HOME Menu forwarder to point to it, then check for updates. If the file is missing, "
    "extract the release ZIP over your existing installation without deleting the folder.";

class SwitchUpdater {
public:
  enum class Phase { Idle, Checking, Checked, Downloading, Installed, Failed };
  struct Status {
    Phase State = Phase::Idle;
    // Checked without an offer: why; Failed: the reason; Installed: what.
    std::string Message;
    std::optional<Update::QualifiedRelease> Offer;
    Update::OfferKind Kind = Update::OfferKind::Update;
    // Downloading.
    std::uint64_t BytesDone = 0;
    std::uint64_t BytesTotal = 0;
    std::string CurrentFile;
    bool Cancelling = false;
  };

  // `root` is sdmc:/switch/oot3dre; `nroLaunchPath` is the loader's argv[0].
  SwitchUpdater(std::filesystem::path root, std::string repository, std::uint64_t installedBuild,
                std::string_view nroLaunchPath);
  // Cancels what is running and waits for the thread.
  ~SwitchUpdater();
  SwitchUpdater(const SwitchUpdater &) = delete;
  SwitchUpdater &operator=(const SwitchUpdater &) = delete;

  // Start a check / install of the checked offer; false while busy. `done`
  // runs on the worker thread with the final status when the check ends.
  bool Check(Update::Channel channel, std::function<void(const Status &)> done = {});
  bool Install();
  void Cancel();
  // Back to Idle (e.g. the channel changed); false while busy.
  bool Reset();
  Status Snapshot() const;
  bool Busy() const;
  const std::string &Repository() const { return mRepository; }
  // False when the loader launched an NRO other than the one installs replace.
  bool CanInstall() const { return mLaunchedManagedNro; }

private:
  bool Start(Phase phase, void (SwitchUpdater::*job)());
  void RunCheck();
  void RunCheckSteps();
  void RunInstall();
  void Finish(Phase phase, std::string message);
  void Log(const std::string &line) const;

  std::filesystem::path mRoot;
  std::string mRepository;
  std::uint64_t mInstalledBuild;
  const bool mLaunchedManagedNro;
  Update::Channel mChannel = Update::Channel::Stable;
  std::function<void(const Status &)> mCheckDone; // set by Check while no worker runs
  mutable std::mutex mMutex;
  Status mStatus;
  std::atomic<bool> mCancel{false};
  std::atomic<bool> mRunning{false};
  std::atomic<std::uint64_t> mBytesDone{0};
  std::thread mWorker;
};

} // namespace Oot3dNativeGame
