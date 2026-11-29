// Player 1's stick merge over the handheld and npad No1 (oot3d_switch_sticks.h).
#include "oot3d_switch_sticks.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {

using namespace Oot3dNativeGame;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "oot3d_switch_sticks_tests: %s\n", message);
    std::exit(1);
  }
}

bool Equal(const SwitchStick &a, const SwitchStick &b) { return a.X == b.X && a.Y == b.Y; }

// The bug: a Switch Lite whose stick rests a little off centre, and
// sys-autopilot's virtual Pro Controller on No1 pushing its stick fully
// right. libnx's padUpdate kept the handheld's stick; the merge takes No1's.
void TestControllerStickBeatsRestingHandheld() {
  const std::array<SwitchSticks, 2> sources{
      SwitchSticks{{-120, 85}, {40, -60}},
      SwitchSticks{{32767, 0}, {0, 0}},
  };
  const auto merge = MergeSwitchSticks(sources);
  Require(Equal(merge.Sticks.Left, {32767, 0}), "a held No1 stick wins over a resting handheld stick");
  Require(merge.LeftSource == 1, "left stick reports No1 as its source");
  Require(Equal(merge.Sticks.Right, {40, -60}), "each stick merges on its own");
  Require(merge.RightSource == 0, "right stick stays on the handheld");
}

// Handheld play is unchanged: the Lite's own stick moves Link while a
// connected controller rests (also a drifting one).
void TestHandheldStickBeatsRestingController() {
  const std::array<SwitchSticks, 2> sources{
      SwitchSticks{{0, -30000}, {-20000, 20000}},
      SwitchSticks{{150, -90}, {0, 0}},
  };
  const auto merge = MergeSwitchSticks(sources);
  Require(Equal(merge.Sticks.Left, {0, -30000}), "the handheld stick wins while No1 rests");
  Require(Equal(merge.Sticks.Right, {-20000, 20000}), "the handheld right stick wins while No1 rests");
  Require(merge.LeftSource == 0 && merge.RightSource == 0, "both sticks report the handheld");
}

void TestDiagonalComparesMagnitude() {
  // (20000, 20000) deflects more than (25000, 0).
  const std::array<SwitchSticks, 2> sources{
      SwitchSticks{{25000, 0}, {}},
      SwitchSticks{{20000, 20000}, {}},
  };
  Require(Equal(MergeSwitchSticks(sources).Sticks.Left, {20000, 20000}), "the larger deflection wins, not the larger axis");
  const std::array<SwitchSticks, 2> extremes{
      SwitchSticks{{-32767, -32767}, {}},
      SwitchSticks{{32767, 32767}, {}},
  };
  const auto merge = MergeSwitchSticks(extremes);
  Require(Equal(merge.Sticks.Left, {-32767, -32767}) && merge.LeftSource == 0,
          "a tie keeps the first source, without overflow at full deflection");
}

void TestRestAndNoSources() {
  const std::array<SwitchSticks, 2> resting{};
  const auto merge = MergeSwitchSticks(resting);
  Require(Equal(merge.Sticks.Left, {}) && Equal(merge.Sticks.Right, {}), "both at rest: centred");
  Require(merge.LeftSource == 0 && merge.RightSource == 0, "both at rest: the handheld");
  const auto none = MergeSwitchSticks({});
  Require(Equal(none.Sticks.Left, {}) && Equal(none.Sticks.Right, {}), "no sources: centred");
}

} // namespace

int main() {
  TestControllerStickBeatsRestingHandheld();
  TestHandheldStickBeatsRestingController();
  TestDiagonalComparesMagnitude();
  TestRestAndNoSources();
  std::puts("oot3d_switch_sticks_tests: ok");
  return 0;
}
