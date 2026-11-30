// LAN multiplayer on screen (oot3d_lan_overlay.h): the item names of the
// activity feed, the feed's limit, order and fade, and the name tags'
// projection with the game's camera (in view, behind, outside, the FOV and
// widescreen scales, a pillarboxed game image).
#include "oot3d_lan_overlay.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

using namespace Oot3dNativeGame::LanOverlay;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

bool Near(float a, float b) { return std::abs(a - b) < 0.01F; }

void TestItemNames() {
  Require(ItemLine("Player2", 0x03U) == "Player2 got the Fairy Bow!", "the bow, as SariaUI words it");
  Require(ItemLine("Saria", 0x08U) == "Saria got the Ocarina of Time!", "the ocarina upgrade");
  Require(ItemLine("Mido", 0x0BU) == "Mido got the Longshot!", "the hookshot upgrade");
  Require(ItemLine("Mido", 0x13U) == "Mido got Nayru's Love!", "the last slot item");
  Require(ItemName(0x14U) == nullptr && ItemLine("Mido", 0x14U) == "Mido got an item!", "a bottle has no name here");
  for (unsigned item = 0; item < 0x14U; ++item) Require(ItemName(static_cast<std::uint8_t>(item)) != nullptr, "every slot item is named");
}

void TestFeed() {
  Feed feed;
  Require(feed.Visible(0U).empty(), "empty at first");
  for (int line = 0; line < 7; ++line) feed.Push("line " + std::to_string(line), 1000U);
  auto lines = feed.Visible(1000U);
  Require(lines.size() == kFeedLines && lines.front().Text == "line 2" && lines.back().Text == "line 6",
          "the newest lines, oldest first");
  Require(lines.front().Alpha == 1.0F, "opaque while fresh");
  feed.Push("late", 3000U);
  lines = feed.Visible(1000U + kFeedShowMs - kFeedFadeMs / 2U);
  Require(lines.size() == kFeedLines && Near(lines.front().Alpha, 0.5F) && lines.back().Alpha == 1.0F,
          "a line fades over its last second");
  lines = feed.Visible(1000U + kFeedShowMs);
  Require(lines.size() == 1U && lines[0].Text == "late", "expired lines go");
  feed.Clear();
  Require(feed.Visible(3000U).empty(), "cleared");
}

// A camera at the origin looking down -z: x and y scaled by 1/tan of the
// half extents (5:3 native: tan 0.5 across, 0.3 up), w = -z.
Matrix Camera() {
  Matrix m{};
  m[0] = 1.0F / 0.5F;
  m[5] = 1.0F / 0.3F;
  m[10] = -1.0F;
  m[11] = -2.0F;
  m[14] = -1.0F;
  return m;
}

void TestProjection() {
  const Matrix m = Camera();
  const auto scales = FrustumScales(m);
  Require(Near(scales[0], 2.0F) && Near(scales[1], 1.0F / 0.3F), "the frustum scales are the rows' norms");
  const Rect scene{0.0F, 0.0F, 1280.0F, 720.0F};
  auto at = Project(m, {0.0F, 0.0F, -100.0F}, 1.0F, 1.0F, scene);
  Require(at && Near(at->X, 640.0F) && Near(at->Y, 360.0F), "straight ahead is the centre");
  at = Project(m, {25.0F, 15.0F, -100.0F}, 1.0F, 1.0F, scene);
  Require(at && Near(at->X, 960.0F) && Near(at->Y, 180.0F), "right and up: half way to the corner");
  Require(!Project(m, {0.0F, 0.0F, 100.0F}, 1.0F, 1.0F, scene), "behind the camera: hidden");
  Require(!Project(m, {0.0F, 0.0F, -0.5F}, 1.0F, 1.0F, scene), "nearer than w 1: hidden");
  Require(!Project(m, {60.0F, 0.0F, -100.0F}, 1.0F, 1.0F, scene), "outside the native view: hidden");
  // Widescreen: the rendered frustum is 4/3 wider (5:3 to 20:9); a point at
  // the native edge lands three quarters of the way out.
  at = Project(m, {50.0F, 0.0F, -100.0F}, 4.0F / 3.0F, 1.0F, scene);
  Require(at && Near(at->X, 640.0F + 0.75F * 640.0F), "the widened frustum brings it inward");
  Require(Project(m, {60.0F, 0.0F, -100.0F}, 4.0F / 3.0F, 1.0F, scene).has_value(), "and shows what it adds");
  // A 5:3 image pillarboxed in a 16:9 window.
  const Rect pillar{40.0F, 0.0F, 1200.0F, 720.0F};
  at = Project(m, {0.0F, 0.0F, -100.0F}, 1.0F, 1.0F, pillar);
  Require(at && Near(at->X, 640.0F), "the pillarboxed image keeps the centre");
  Require(!Project(m, {0.0F, 0.0F, -100.0F}, 0.0F, 1.0F, scene), "no scale, no tag");
}

// Split screen: each player's picture in its 640x720 half.
void TestPlacePicture() {
  const Rect right{640.0F, 0.0F, 640.0F, 720.0F};
  const auto near = [](const Rect &r, float x, float y, float w, float h) {
    return Near(r.X, x) && Near(r.Y, y) && Near(r.Width, w) && Near(r.Height, h);
  };
  Require(near(PlacePicture(right, 5.0F / 3.0F, false), 640.0F, 168.0F, 640.0F, 384.0F),
          "letterbox: 5:3 whole at 640x384, bars above and below");
  Require(near(PlacePicture(right, 5.0F / 3.0F, true), 360.0F, 0.0F, 1200.0F, 720.0F),
          "zoom: 5:3 at the half's height, cut at the sides");
  Require(near(PlacePicture(right, 640.0F / 720.0F, false), 640.0F, 0.0F, 640.0F, 720.0F) &&
              near(PlacePicture(right, 640.0F / 720.0F, true), 640.0F, 0.0F, 640.0F, 720.0F),
          "tall: the half's own shape fills it either way");
  const Rect whole{0.0F, 0.0F, 1280.0F, 720.0F};
  Require(near(PlacePicture(whole, 5.0F / 3.0F, false), 40.0F, 0.0F, 1200.0F, 720.0F),
          "5:3 in 16:9: pillarboxed");
  // A tag at the native view's middle lands at the half's middle when cropped.
  const Matrix m = Camera();
  const auto at = Project(m, {0.0F, 0.0F, -100.0F}, 1.0F, 1.0F, PlacePicture(right, 5.0F / 3.0F, true));
  Require(at && Near(at->X, 960.0F) && Near(at->Y, 360.0F), "zoom keeps the centre");
}

} // namespace

int main() {
  TestItemNames();
  TestFeed();
  TestProjection();
  TestPlacePicture();
  std::puts("oot3d_lan_overlay_tests: ok");
  return 0;
}
