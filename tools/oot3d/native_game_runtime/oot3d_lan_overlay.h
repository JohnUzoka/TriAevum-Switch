#pragma once

// LAN multiplayer on screen (as SariaUI's multiplayer shows it): each other
// player's name over their Link ghost, and a short-lived feed at the left
// ("Player2 got the Fairy Bow!", joins and leaves). The window draws both
// with ImGui over the game image (oot3d_native_a32_window_frame.cpp); this
// header is the part tested on the host (oot3d_lan_overlay_tests): the item
// names, the feed's timing and the projection of a ghost's head onto the
// scene rectangle with the game's own camera.
//
// The camera is the view-projection the title culls actors with (play +
// 0x5BB4, row-major, native 5:3 frustum): clip = M * (x, y, z, 1), x/w and
// y/w in [-1, 1] across the native view. The host widens the rendered
// frustum by the FOV and widescreen scales (ResolvePerspectiveFov), so the
// presented position is the native one divided by them.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dNativeGame::LanOverlay {

// What shared progress gives through Item_Give: the items of slots 0-17
// (OoT ItemId 0x00-0x13), as the game's own text names them. nullptr for any
// other id.
inline const char *ItemName(std::uint8_t item) noexcept {
  static constexpr std::array<const char *, 0x14> kNames{
      "Deku Sticks",     "Deku Nuts",         "Bombs",           "the Fairy Bow",
      "the Fire Arrows", "Din's Fire",        "the Fairy Slingshot", "the Fairy Ocarina",
      "the Ocarina of Time", "Bombchus",      "the Hookshot",    "the Longshot",
      "the Ice Arrows",  "Farore's Wind",     "the Boomerang",   "the Lens of Truth",
      "Magic Beans",     "the Megaton Hammer", "the Light Arrows", "Nayru's Love"};
  return item < kNames.size() ? kNames[item] : nullptr;
}

// "Player2 got the Fairy Bow!" (an unnamed item: "Player2 got an item!").
inline std::string ItemLine(std::string_view player, std::uint8_t item) {
  const char *name = ItemName(item);
  return std::string(player) + " got " + (name != nullptr ? name : "an item") + "!";
}

// The feed: the newest kFeedLines lines, each shown kFeedShowMs and fading
// out over its last kFeedFadeMs.
inline constexpr std::size_t kFeedLines = 5U;
inline constexpr std::uint64_t kFeedShowMs = 6000U;
inline constexpr std::uint64_t kFeedFadeMs = 1000U;

struct FeedLine {
  std::string Text;
  float Alpha = 1.0F;
  bool operator==(const FeedLine &) const = default;
};

class Feed final {
public:
  void Push(std::string text, std::uint64_t nowMs) {
    mEntries.push_back({std::move(text), nowMs});
    while (mEntries.size() > kFeedLines) mEntries.pop_front();
  }
  // Oldest first; expired lines are dropped.
  std::vector<FeedLine> Visible(std::uint64_t nowMs) {
    while (!mEntries.empty() && nowMs - mEntries.front().PostedMs >= kFeedShowMs) mEntries.pop_front();
    std::vector<FeedLine> lines;
    lines.reserve(mEntries.size());
    for (const Entry &entry : mEntries) {
      const std::uint64_t left = kFeedShowMs - (nowMs - entry.PostedMs);
      lines.push_back({entry.Text, left >= kFeedFadeMs ? 1.0F : static_cast<float>(left) / kFeedFadeMs});
    }
    return lines;
  }
  void Clear() noexcept { mEntries.clear(); }

private:
  struct Entry {
    std::string Text;
    std::uint64_t PostedMs = 0U;
  };
  std::deque<Entry> mEntries;
};

// A name over a ghost: the world point above its head.
struct Tag {
  std::string Name;
  std::array<float, 3> Position{};
  bool operator==(const Tag &) const = default;
};

// How far above the ghost's feet its name sits (adult, child).
inline constexpr float kTagHeightAdult = 72.0F;
inline constexpr float kTagHeightChild = 52.0F;

using Matrix = std::array<float, 16>;

// The rows' spatial norms: the native frustum's inverse half-extent tangents
// (x, y), as ResolvePerspectiveFov's input wants them.
inline std::array<float, 2> FrustumScales(const Matrix &m) noexcept {
  return {std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]), std::sqrt(m[4] * m[4] + m[5] * m[5] + m[6] * m[6])};
}

struct Rect {
  float X = 0.0F, Y = 0.0F, Width = 0.0F, Height = 0.0F;
};
struct Point {
  float X = 0.0F, Y = 0.0F;
};

// The rectangle a picture `aspect` wide (per unit of height) takes in `area`,
// centred: whole inside it (`cover` false: bars beside or above and below),
// or covering it and cut at the sides or top and bottom (`cover` true; split
// screen's fill=zoom).
inline Rect PlacePicture(const Rect &area, float aspect, bool cover) noexcept {
  const bool widthBound = (area.Width / area.Height < aspect) != cover;
  const float width = widthBound ? area.Width : area.Height * aspect;
  const float height = widthBound ? area.Width / aspect : area.Height;
  return {area.X + (area.Width - width) * 0.5F, area.Y + (area.Height - height) * 0.5F, width, height};
}

// The pixel of `world` in `scene` (the rectangle the game image fills), or
// nothing when it is behind the camera (w below 1, where the title stops
// dividing) or outside the presented view.
inline std::optional<Point> Project(const Matrix &m, const std::array<float, 3> &world, float horizontalScale,
                                    float verticalScale, const Rect &scene) noexcept {
  const auto row = [&](std::size_t r) {
    return m[r * 4U] * world[0] + m[r * 4U + 1U] * world[1] + m[r * 4U + 2U] * world[2] + m[r * 4U + 3U];
  };
  const float w = row(3U);
  if (!std::isfinite(w) || w < 1.0F || !(horizontalScale > 0.0F) || !(verticalScale > 0.0F)) return std::nullopt;
  const float x = row(0U) / (w * horizontalScale), y = row(1U) / (w * verticalScale);
  if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 1.0F || std::abs(y) > 1.0F) return std::nullopt;
  return Point{scene.X + (0.5F + 0.5F * x) * scene.Width, scene.Y + (0.5F - 0.5F * y) * scene.Height};
}

} // namespace Oot3dNativeGame::LanOverlay
