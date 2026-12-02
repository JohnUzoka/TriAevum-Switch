// L3+R3 > Video > Performance mode (oot3d_switch_performance.h): the three
// files, GPU x memory -> the official handheld configuration, the rules for
// what Standard puts back, the mode derived from the three choices, and the
// CPU clock keeper against a fake clock (HOS re-applying its configuration,
// sys-clk fighting, HOME, exit, failures).
#include "oot3d_switch_performance.h"
#include "oot3d_switch_clocks.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace {

using namespace Oot3dNativeGame;
using Action = CpuClockKeeper::Action;
using Step = CpuClockKeeper::Step;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

bool Same(const std::string &a, const char *b) {
  if (a == b) return true;
  std::fprintf(stderr, "  got \"%s\", expected \"%s\"\n", a.c_str(), b);
  return false;
}

void Files() {
  const auto dir = std::filesystem::temp_directory_path() / "oot3d_switch_performance_test";
  std::error_code error;
  std::filesystem::remove_all(dir, error);
  Require(ReadPerformanceChoice(dir) == PerformanceChoice{}, "no files = all Standard");
  Require(SavePerformanceChoice(dir, {true, true, true}) == nullptr, "On saved");
  Require(std::filesystem::exists(dir / "cpu_performance") && std::filesystem::exists(dir / "gpu_performance") &&
              std::filesystem::exists(dir / "memory_performance"),
          "On = the three files");
  Require(ReadPerformanceChoice(dir) == PerformanceChoice{true, true, true}, "On read back");
  Require(SavePerformanceChoice(dir, {false, true, false}) == nullptr, "GPU only saved");
  Require(ReadPerformanceChoice(dir) == PerformanceChoice{false, true, false}, "GPU only read back");
  Require(DerivePerformanceMode(ReadPerformanceChoice(dir)) == PerformanceMode::Custom, "one file = Custom");
  Require(SavePerformanceChoice(dir, {}) == nullptr && ReadPerformanceChoice(dir) == PerformanceChoice{},
          "Off removes the files");
  Require(SavePerformanceChoice(dir, {}) == nullptr, "removing absent files is fine");
  // The GPU clock file of earlier versions keeps its meaning.
  Require(SavePerformanceFlag(dir, kGpuPerformanceConfigName, true) &&
              ReadPerformanceChoice(dir) == PerformanceChoice{false, true, false},
          "config/gpu_performance alone = GPU High");
  std::filesystem::remove_all(dir, error);
}

void Mode() {
  static_assert(DerivePerformanceMode({}) == PerformanceMode::Off);
  static_assert(DerivePerformanceMode({true, true, true}) == PerformanceMode::On);
  static_assert(DerivePerformanceMode({true, false, false}) == PerformanceMode::Custom);
  static_assert(DerivePerformanceMode({false, true, true}) == PerformanceMode::Custom);
  static_assert(DerivePerformanceMode({true, true, false}) == PerformanceMode::Custom);
  Require(Same(PerformanceModeName(PerformanceMode::Off), "Off") &&
              Same(PerformanceModeName(PerformanceMode::On), "On") &&
              Same(PerformanceModeName(PerformanceMode::Custom), "Custom"),
          "mode names");
}

void Configurations() {
  constexpr uint32_t standard = kHandheldStandardConfiguration;
  static_assert(HandheldConfiguration(false, false, standard) == 0x00020003U);
  static_assert(HandheldConfiguration(false, true, standard) == 0x00020001U);
  static_assert(HandheldConfiguration(true, false, standard) == 0x92220008U);
  static_assert(HandheldConfiguration(true, true, standard) == 0x92220007U);
  // Both Standard puts back what was reported before.
  static_assert(HandheldConfiguration(false, false, 0x00020005U) == 0x00020005U);

  struct Row {
    uint32_t Id;
    int Cpu, Gpu, Mem;
  };
  const Row rows[] = {{0x00020003U, 1020, 307, 1331},
                      {0x00020001U, 1020, 307, 1600},
                      {0x92220008U, 1020, 461, 1331},
                      {0x92220007U, 1020, 461, 1600}};
  for (const Row &row : rows) {
    const SwitchClockReading reading = StockClockReading(row.Id);
    Require(reading.CpuMhz == row.Cpu && reading.GpuMhz == row.Gpu && reading.MemMhz == row.Mem,
            "the four handheld configurations' clocks");
  }
}

void RestoreRules() {
  static_assert(HandheldStandardConfiguration(0U) == kHandheldStandardConfiguration);
  static_assert(HandheldStandardConfiguration(0x92220008U) == kHandheldStandardConfiguration);
  static_assert(HandheldStandardConfiguration(0x92220007U) == kHandheldStandardConfiguration);
  static_assert(HandheldStandardConfiguration(0x00020001U) == kHandheldStandardConfiguration);
  static_assert(HandheldStandardConfiguration(0x00020003U) == 0x00020003U);
  static_assert(HandheldStandardConfiguration(0x00020005U) == 0x00020005U);
  static_assert(CpuRestoreRate(0U) == kCpuStandardHz);
  static_assert(CpuRestoreRate(kCpuHighHz) == kCpuStandardHz);
  static_assert(CpuRestoreRate(1785000000U) == 1785000000U);
  static_assert(CpuRestoreRate(kCpuStandardHz) == kCpuStandardHz);
  static_assert(kCpuHighHz == 1224000000U && kCpuStandardHz == 1020000000U);
}

// The console's CPU clock: the keeper's steps set it, HOS and sys-clk change
// it behind its back.
struct FakeClock {
  uint32_t Hz = kCpuStandardHz;
  unsigned Sets = 0;

  void Carry(Step step) {
    if (step.Do == Action::SetHigh) {
      Require(step.Hz == kCpuHighHz, "SetHigh asks for 1224 MHz only");
      Hz = step.Hz;
      ++Sets;
    } else if (step.Do == Action::Restore) {
      Hz = step.Hz;
      ++Sets;
    }
  }
};

constexpr uint64_t kOutsideGrace = CpuClockKeeper::kGraceMs + 1U;

void KeeperBasics() {
  FakeClock clock;
  CpuClockKeeper keeper;
  uint64_t t = 1000U;
  Require(keeper.Check(clock.Hz, t) == Step{}, "nothing before CPU High is chosen");
  Require(keeper.Exit() == Step{}, "nothing to restore before CPU High");

  Step step = keeper.Choose(true, clock.Hz, t);
  Require(step == Step{Action::SetHigh, kCpuHighHz} && keeper.PriorHz() == kCpuStandardHz,
          "High: 1224 MHz, the earlier 1020 kept");
  clock.Carry(step);
  Require(keeper.Check(clock.Hz, t + 250U) == Step{} && keeper.Reapplies() == 0U, "1224 held: nothing");

  // HOS applies a configuration (our apm change, wake, dock): CPU 1020 again.
  for (int round = 0; round < 10; ++round) {
    t += 60000U;
    keeper.HosEvent(t);
    clock.Hz = kCpuStandardHz;
    step = keeper.Check(clock.Hz, t + 250U);
    Require(step.Do == Action::SetHigh, "HOS's 1020 after an event: set again");
    clock.Carry(step);
    Require(keeper.Check(clock.Hz, t + 1000U) == Step{}, "then held");
  }
  Require(keeper.Reapplies() == 10U && !keeper.Overridden(), "HOS's own resets never count as an override");

  // HOME / sleep: the earlier rate first; nothing while out of focus.
  t += 60000U;
  step = keeper.Focus(false, 0U, t);
  Require(step == Step{Action::Restore, kCpuStandardHz}, "focus lost: 1020 back");
  clock.Carry(step);
  Require(keeper.Check(clock.Hz, t + 100U) == Step{}, "out of focus: no read-back action");
  Require(keeper.Exit() == Step{}, "already restored: exit does nothing more");
  step = keeper.Focus(true, clock.Hz, t + 30000U);
  Require(step.Do == Action::SetHigh, "back in focus: 1224 again");
  clock.Carry(step);
  Require(keeper.Reapplies() == 11U, "the focus return counts as a re-apply");

  // Exit restores once.
  step = keeper.Exit();
  Require(step == Step{Action::Restore, kCpuStandardHz}, "exit: 1020 back");
  clock.Carry(step);
  Require(keeper.Exit() == Step{}, "exit twice (ExitRequest, then atexit): once");
}

void KeeperStandard() {
  FakeClock clock;
  CpuClockKeeper keeper;
  clock.Carry(keeper.Choose(true, clock.Hz, 0U));
  const Step step = keeper.Choose(false, 0U, 10U);
  Require(step == Step{Action::Restore, kCpuStandardHz}, "Standard: the earlier rate at once");
  clock.Carry(step);
  Require(clock.Hz == kCpuStandardHz, "fake back at 1020");
  clock.Hz = 1785000000U;
  Require(keeper.Check(clock.Hz, kOutsideGrace * 3U) == Step{} && keeper.Focus(true, clock.Hz, 99999U) == Step{},
          "Standard: the keeper leaves the clock alone");
  Require(keeper.Choose(false, 0U, 100000U) == Step{}, "Standard twice: nothing more");
}

void KeeperPrior() {
  CpuClockKeeper fromSysClk;
  Require(fromSysClk.Choose(true, 1785000000U, 0U).Do == Action::SetHigh, "High from 1785");
  Require(fromSysClk.Exit() == Step{Action::Restore, 1785000000U}, "exit puts sys-clk's 1785 back");
  CpuClockKeeper leftOver;
  Require(leftOver.Choose(true, kCpuHighHz, 0U) == Step{}, "already 1224 (a previous run): no request");
  Require(leftOver.Exit() == Step{Action::Restore, kCpuStandardHz}, "a left-over 1224 restores to 1020");
  CpuClockKeeper unread;
  unread.Choose(true, 0U, 0U);
  Require(unread.PriorHz() == kCpuStandardHz, "unread earlier rate: 1020");
  // The earlier rate is the one before the first change, not a later read.
  Require(unread.Choose(false, 0U, 1U).Do == Action::Restore, "Standard");
  unread.Choose(true, kCpuHighHz, 2U);
  Require(unread.PriorHz() == kCpuStandardHz, "prior kept across Standard/High");
}

void KeeperOverride() {
  // sys-clk with a CPU target for this title: it sets 1785 back within its
  // polling interval after every request of ours.
  FakeClock clock;
  CpuClockKeeper keeper;
  uint64_t t = 0U;
  clock.Carry(keeper.Choose(true, clock.Hz, t));
  for (uint32_t window = 1; window <= CpuClockKeeper::kOverrideStreak; ++window) {
    clock.Hz = 1785000000U;  // sys-clk
    t += kOutsideGrace;      // one perf.txt window later, no HOS event
    const Step step = keeper.Check(clock.Hz, t);
    if (window < CpuClockKeeper::kOverrideStreak) {
      Require(step.Do == Action::SetHigh && !keeper.Overridden(), "a foreign rate: set again, counted");
      clock.Carry(step);
    } else {
      Require(step == Step{Action::GiveUp, 1785000000U} && keeper.Overridden() && keeper.ForeignHz() == 1785000000U,
              "three windows in a row: overridden, logged once");
    }
  }
  Require(keeper.Reapplies() == CpuClockKeeper::kOverrideStreak - 1U, "two re-applies before giving up");
  Require(keeper.Check(1785000000U, t + kOutsideGrace) == Step{}, "overridden: no more requests");
  keeper.HosEvent(t + 2U * kOutsideGrace);
  Require(keeper.Check(kCpuStandardHz, t + 2U * kOutsideGrace + 1U) == Step{}, "nor after HOS events");
  Require(keeper.Focus(false, 0U, t + 3U * kOutsideGrace) == Step{} &&
              keeper.Focus(true, 1785000000U, t + 4U * kOutsideGrace) == Step{},
          "overridden: HOME neither restores nor sets");
  Require(keeper.Exit() == Step{}, "overridden: exit leaves the other tool's rate");
  // Choosing High again (Standard, then High) starts over.
  Require(keeper.Choose(false, 0U, t) == Step{}, "Standard while overridden: nothing to put back");
  Require(keeper.Choose(true, 1785000000U, t).Do == Action::SetHigh && !keeper.Overridden(),
          "High again: the keeper tries again");

  // Even right after a HOS event, a rate other than HOS's 1020 is foreign.
  CpuClockKeeper fast;
  FakeClock fastClock;
  fastClock.Carry(fast.Choose(true, fastClock.Hz, 0U));
  for (uint32_t check = 1; check <= CpuClockKeeper::kOverrideStreak; ++check) {
    fast.HosEvent(check * 10U);
    const Step step = fast.Check(1785000000U, check * 10U + 1U);
    if (check < CpuClockKeeper::kOverrideStreak) Require(step.Do == Action::SetHigh, "foreign during grace: counted");
    else Require(step.Do == Action::GiveUp, "foreign during grace: overridden after the streak");
  }
}

void KeeperStreakResets() {
  // A stray change outside an event (unexplained 1020) is set again; it is
  // not an override while 1224 holds in between.
  FakeClock clock;
  CpuClockKeeper keeper;
  uint64_t t = 0U;
  clock.Carry(keeper.Choose(true, clock.Hz, t));
  for (int round = 0; round < 6; ++round) {
    t += kOutsideGrace;
    clock.Hz = kCpuStandardHz;
    Step step = keeper.Check(clock.Hz, t);
    Require(step.Do == Action::SetHigh, "unexplained 1020: set again");
    clock.Carry(step);
    t += kOutsideGrace;
    Require(keeper.Check(clock.Hz, t) == Step{}, "held in the next window");
  }
  Require(!keeper.Overridden(), "isolated changes never add up to an override");
  for (uint32_t window = 1; window <= CpuClockKeeper::kOverrideStreak; ++window) {
    t += kOutsideGrace;
    const Step step = keeper.Check(kCpuStandardHz, t);
    if (window == CpuClockKeeper::kOverrideStreak) Require(step.Do == Action::GiveUp, "1020 window after window");
  }
  Require(keeper.Overridden(), "a tool holding 1020 every window is an override too");
}

void KeeperFailures() {
  CpuClockKeeper keeper;
  Require(keeper.Choose(true, kCpuStandardHz, 0U).Do == Action::SetHigh, "High");
  keeper.Report(false);
  keeper.Report(true);
  keeper.Report(false);
  keeper.Report(false);
  Require(!keeper.Unavailable(), "failures not in a row: keep trying");
  keeper.Report(false);
  Require(keeper.Unavailable(), "three failed requests in a row: unavailable");
  Require(keeper.Check(kCpuStandardHz, 1U) == Step{} && keeper.Exit() == Step{},
          "unavailable: no more requests, nothing to restore");
  Require(keeper.Choose(false, 0U, 2U) == Step{} && keeper.Choose(true, kCpuStandardHz, 3U).Do == Action::SetHigh &&
              !keeper.Unavailable(),
          "choosing High again retries");
  CpuClockKeeper closed;
  closed.Choose(true, kCpuStandardHz, 0U);
  closed.MarkUnavailable();
  Require(closed.Unavailable() && closed.Exit() == Step{}, "clkrst refused: nothing to restore");
}

void KeeperChosenOutOfFocus() {
  CpuClockKeeper keeper;
  Require(keeper.Focus(false, 0U, 0U) == Step{}, "focus lost before any choice: nothing");
  Require(keeper.Choose(true, kCpuStandardHz, 1U) == Step{}, "chosen out of focus: wait");
  Require(keeper.Focus(true, kCpuStandardHz, 2U).Do == Action::SetHigh, "in focus: 1224");
}

// The apm request read back until HOS applies it (test.15 logs23: read at
// once it was still the previous request's).
void ApmReadbackSettles() {
  using Outcome = ApmReadback::Outcome;
  ApmReadback readback;
  Require(!readback.Active() && readback.Poll(0x92220007U, 0U) == Outcome::Pending,
          "nothing to read back before a request");

  readback.Start(0x92220007U, 1000U);
  Require(readback.Active() && readback.NextPollMs() == 1000U, "first read at once");
  Require(readback.Poll(0x92220008U, 1000U) == Outcome::Pending, "at once: still the previous request's");
  Require(readback.NextPollMs() == 1000U + ApmReadback::kPollMs, "next read kPollMs later");
  Require(readback.Poll(0U, 1100U) == Outcome::Pending && readback.LastEffective() == 0x92220008U,
          "a failed read keeps the last report");
  Require(readback.Poll(0x92220007U, 1200U) == Outcome::Matched && !readback.Active() &&
              readback.LastEffective() == 0x92220007U && readback.ElapsedMs(1200U) == 200U,
          "matched once HOS reports the request, after 200 ms");
  Require(readback.Poll(0x92220007U, 1300U) == Outcome::Pending, "settled: reported once");

  // Docked (or anything else that keeps another configuration): 1 s, then the mismatch.
  readback.Start(0x00020001U, 5000U);
  for (uint64_t t = 5000U; t < 5000U + ApmReadback::kSettleMs; t += ApmReadback::kPollMs)
    Require(readback.Poll(0x00010001U, t) == Outcome::Pending, "not yet 1 s");
  Require(readback.Poll(0x00010001U, 5000U + ApmReadback::kSettleMs) == Outcome::TimedOut && !readback.Active() &&
              readback.LastEffective() == 0x00010001U,
          "after 1 s: timed out with what HOS reported");

  // A read after a long pause (the game was suspended) still matches first.
  readback.Start(0x00020003U, 0U);
  Require(readback.Poll(0x00020003U, 60000U) == Outcome::Matched, "a late read that matches is a match");

  // A new request restarts the readback.
  readback.Start(0x92220008U, 0U);
  readback.Poll(0x00020003U, 0U);
  readback.Start(0x92220007U, 50U);
  Require(readback.Active() && readback.Requested() == 0x92220007U && readback.LastEffective() == 0U &&
              readback.ElapsedMs(50U) == 0U,
          "a new request starts over");
}

void PerfFields() {
  PerformanceStatus status;
  Require(Same(FormatPerformancePerfFields(status),
               " req_cpu=0 req_gpu=0 req_mem=0 split_high=0 cpu_reapply=0 cpu_override=0 cpu_err=-"),
          "default fields");
  status.Requested = {true, true, true};
  status.SplitHigh = true;
  status.CpuReapplies = 12U;
  status.CpuOverridden = true;
  status.CpuFailedStep = "clkrstSetClockRate";
  status.CpuResult = 0x1A3U;
  Require(Same(FormatPerformancePerfFields(status), " req_cpu=1 req_gpu=1 req_mem=1 split_high=1 cpu_reapply=12 "
                                                    "cpu_override=1 cpu_err=clkrstSetClockRate:0x1A3"),
          "fields with an error");
  const PerformanceStatus host = ApplyPerformance({true, false, true});
  Require(host.Requested == PerformanceChoice{true, false, true} && !host.ApmAttempted && !host.CpuUnavailable,
          "off the Switch: no apm, no clkrst");
}

// Split screen's clocks (SplitScreenClocks) driving the same requests as
// oot3d_switch_performance.cpp (ApplyPerformance and UpdateSplitScreenClocks)
// against fakes: the handheld apm configuration in effect and the CPU clock
// with its keeper.
struct SplitConsole {
  FakeClock Clock;
  CpuClockKeeper Keeper;
  SplitScreenClocks Split;
  PerformanceChoice User;
  PerformanceChoice Requested;
  uint32_t Apm = kHandheldStandardConfiguration;
  bool ApmRefused = false;
  bool ApmAttempted = false;
  unsigned ApmRequests = 0U;
  std::vector<std::string> Lines;
  uint64_t Now = 0U;

  PerformanceBlocks Blocks() const { return {Keeper.Overridden(), Keeper.Unavailable(), ApmAttempted && ApmRefused}; }
  // ApplyRequested: apm when GPU or memory changed (none for all Standard
  // before any request), the keeper when CPU changed.
  void Request(PerformanceChoice choice) {
    const bool apmChanged = choice.Gpu != Requested.Gpu || choice.Memory != Requested.Memory;
    if (apmChanged && (choice.Gpu || choice.Memory || ApmAttempted)) {
      ApmAttempted = true;
      ++ApmRequests;
      if (!ApmRefused) Apm = HandheldConfiguration(choice.Gpu, choice.Memory, kHandheldStandardConfiguration);
    }
    if (choice.Cpu != Keeper.Wanted()) Clock.Carry(Keeper.Choose(choice.Cpu, Clock.Hz, Now));
    Requested = choice;
  }
  // ApplyPerformance: the menu.
  void Choose(PerformanceChoice user) {
    User = user;
    Request(Split.Requested(user, Blocks()));
  }
  // UpdateSplitScreenClocks: a frame of the split screen session.
  void Frame(bool playerTwo, bool handheld = true) {
    const SplitScreenClocks::Update update = Split.Step(playerTwo, handheld, User, Requested, Blocks());
    if (update.Changed) Lines.push_back(update.Line);
    if (update.Apply) Request(update.Requested);
  }
  bool LastLine(const char *expected) const { return !Lines.empty() && Same(Lines.back(), expected); }
};

constexpr PerformanceChoice kOn{true, true, true};

void SplitFromOff() {
  SplitConsole console;
  console.Frame(false);
  Require(console.Lines.empty() && console.ApmRequests == 0U && console.Clock.Sets == 0U,
          "nobody joined: nothing requested, nothing logged");
  console.Frame(true);
  Require(console.LastLine("split clocks: high (player 2 joined)"), "join: the line");
  Require(console.Requested == kOn && console.Clock.Hz == kCpuHighHz && console.Apm == 0x92220007U &&
              console.Split.Raising(),
          "join: CPU 1224, GPU 460.8, memory 1600");
  console.Frame(true);
  Require(console.Lines.size() == 1U && console.ApmRequests == 1U, "while split: nothing more");
  console.Frame(false);
  Require(console.LastLine("split clocks: restored (Off; player 2 left)"), "leave: the line");
  Require(console.Requested == PerformanceChoice{} && console.Clock.Hz == kCpuStandardHz &&
              console.Apm == kHandheldStandardConfiguration && !console.Keeper.Wanted() &&
              !console.Split.Raising(),
          "leave: Off again, 1020 and the handheld default back");
}

void SplitUserAlreadyHigh() {
  SplitConsole console;
  console.Choose(kOn);
  const unsigned sets = console.Clock.Sets;
  const unsigned requests = console.ApmRequests;
  console.Frame(true);
  Require(console.LastLine("split clocks: high (player 2 joined; Performance mode already On: nothing changed)"),
          "On: the join line says nothing changed");
  console.Frame(false);
  Require(console.LastLine("split clocks: restored (On; player 2 left; nothing changed)"),
          "On: the leave line says nothing changed");
  Require(console.Clock.Sets == sets && console.ApmRequests == requests && console.Clock.Hz == kCpuHighHz &&
              console.Apm == 0x92220007U && console.Keeper.Wanted(),
          "On: no request at the join or the leave, nothing restored");
}

void SplitUserCustom() {
  SplitConsole console;
  console.Choose({false, true, false});
  Require(console.Apm == 0x92220008U, "Custom: GPU High alone");
  console.Frame(true);
  Require(console.Requested == kOn && console.Clock.Hz == kCpuHighHz && console.Apm == 0x92220007U,
          "Custom: raised to On");
  console.Frame(false);
  Require(console.LastLine("split clocks: restored (Custom: CPU Standard, GPU High, memory Standard; player 2 left)"),
          "Custom: the leave line names the choice");
  Require(console.Requested == PerformanceChoice{false, true, false} && console.Apm == 0x92220008U &&
              console.Clock.Hz == kCpuStandardHz && !console.Keeper.Wanted(),
          "Custom: exactly the choice again");

  // The menu while split: the choice is kept, the raise stays.
  console.Frame(true);
  const unsigned requests = console.ApmRequests;
  console.Choose({true, false, true});
  Require(console.Requested == kOn && console.ApmRequests == requests, "menu while split: still On");
  console.Frame(false);
  Require(console.Requested == PerformanceChoice{true, false, true} && console.Apm == 0x00020001U &&
              console.Clock.Hz == kCpuHighHz && console.Keeper.Wanted(),
          "leave: the choice made while split");
}

void SplitDocked() {
  SplitConsole console;
  console.Frame(true, false);
  Require(console.LastLine("split clocks: unchanged (player 2 joined; docked: Off)"), "docked join: the line");
  Require(console.ApmRequests == 0U && console.Clock.Sets == 0U && !console.Split.Raising(),
          "docked: the player's own clocks");
  console.Frame(true, true);
  Require(console.LastLine("split clocks: high (handheld)") && console.Requested == kOn &&
              console.Clock.Hz == kCpuHighHz,
          "undocked while split: raised");
  // The dock change makes HOS apply its configuration (CPU 1020): the
  // keeper sets 1224 again (wake/dock read-backs) while still handheld.
  console.Keeper.HosEvent(1000U);
  console.Clock.Hz = kCpuStandardHz;
  console.Clock.Carry(console.Keeper.Check(console.Clock.Hz, 1250U));
  Require(console.Clock.Hz == kCpuHighHz && !console.Keeper.Overridden(), "HOS's 1020 after a dock change: 1224 again");
  console.Frame(true, false);
  Require(console.LastLine("split clocks: restored (Off; docked)") && console.Requested == PerformanceChoice{} &&
              console.Clock.Hz == kCpuStandardHz && console.Apm == kHandheldStandardConfiguration,
          "docked while split: the player's Off again");
  const size_t lines = console.Lines.size();
  console.Frame(false, false);
  Require(console.Lines.size() == lines && console.Requested == PerformanceChoice{}, "leave while docked: nothing");
}

void SplitLeaveInBackground() {
  // HOME or sleep, then player 2 leaves (their controller's 10 s ran out)
  // before the game is back in focus.
  SplitConsole console;
  console.Frame(true);
  console.Clock.Carry(console.Keeper.Focus(false, 0U, 100U));
  Require(console.Clock.Hz == kCpuStandardHz, "HOME: 1020 back (background)");
  console.Frame(false);
  Require(console.Clock.Hz == kCpuStandardHz && !console.Keeper.Wanted() &&
              console.Apm == kHandheldStandardConfiguration,
          "leave in the background: nothing owed on the CPU, the configuration back");
  Require(console.Keeper.Focus(true, console.Clock.Hz, 200U) == Step{} && console.Keeper.Exit() == Step{},
          "back in focus after the leave: no 1224, nothing to restore at exit");

  // The other order: back in focus (1224 again), then the leave.
  SplitConsole late;
  late.Frame(true);
  late.Clock.Carry(late.Keeper.Focus(false, 0U, 100U));
  late.Clock.Carry(late.Keeper.Focus(true, late.Clock.Hz, 200U));
  Require(late.Clock.Hz == kCpuHighHz, "in focus while split: 1224 again");
  late.Frame(false);
  Require(late.Clock.Hz == kCpuStandardHz && !late.Keeper.Wanted() && late.Keeper.Exit() == Step{},
          "then the leave: 1020 back once");
}

void SplitOverriddenOrUnavailable() {
  // sys-clk with a CPU target for this title: the keeper gives up during
  // the split; the leave puts nothing back and later joins leave the CPU to it.
  SplitConsole console;
  console.Frame(true);
  for (uint32_t check = 0U; check < CpuClockKeeper::kOverrideStreak; ++check) {
    console.Clock.Hz = 1785000000U;
    console.Clock.Carry(console.Keeper.Check(console.Clock.Hz, kOutsideGrace * (check + 2U)));
  }
  Require(console.Keeper.Overridden() && console.Clock.Hz == 1785000000U, "overridden while split");
  console.Frame(false);
  Require(console.Clock.Hz == 1785000000U && console.Apm == kHandheldStandardConfiguration,
          "leave: sys-clk's rate stays, the configuration back");
  const unsigned sets = console.Clock.Sets;
  console.Frame(true);
  Require(console.LastLine("split clocks: high (player 2 joined; CPU left to another tool (sys-clk?))"),
          "next join: the line says why");
  Require(console.Requested == PerformanceChoice{false, true, true} && console.Clock.Sets == sets &&
              console.Keeper.Overridden() && console.Apm == 0x92220007U,
          "next join: GPU and memory only, the override kept");
  console.Frame(false);

  // clkrst refused and apm refused: the next join requests neither.
  SplitConsole refused;
  refused.ApmRefused = true;
  refused.Frame(true);
  refused.Keeper.MarkUnavailable();
  refused.Frame(false);
  const unsigned requests = refused.ApmRequests;
  refused.Frame(true);
  Require(refused.LastLine("split clocks: high (player 2 joined; CPU High unavailable; GPU and memory unavailable)"),
          "refused: the join line");
  Require(refused.Requested == PerformanceChoice{} && refused.ApmRequests == requests && refused.Keeper.Unavailable(),
          "refused: nothing requested again");
  refused.Frame(false);
  Require(refused.LastLine("split clocks: restored (Off; player 2 left; nothing changed)"), "refused: the leave line");
}

} // namespace

int main() {
  Files();
  Mode();
  Configurations();
  RestoreRules();
  KeeperBasics();
  KeeperStandard();
  KeeperPrior();
  KeeperOverride();
  KeeperStreakResets();
  KeeperFailures();
  KeeperChosenOutOfFocus();
  PerfFields();
  ApmReadbackSettles();
  SplitFromOff();
  SplitUserAlreadyHigh();
  SplitUserCustom();
  SplitDocked();
  SplitLeaveInBackground();
  SplitOverriddenOrUnavailable();
  std::puts("switch performance: PASS");
  return 0;
}
