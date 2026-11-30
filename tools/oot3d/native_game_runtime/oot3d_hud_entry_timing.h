#pragma once

// The HUD's entry into each scene, for the game log: from the first frame
// of the scene's picture (the game running, its pass-4 fullscreen cover
// lifting) to the game's own HUD (A's drawn opacity on SariaUI, the
// controls' fade on Single Screen) and to ours, first drawn and fully
// opaque. One line per scene entry.
#include <cstdint>
#include <cstdio>
#include <optional>
#include <utility>
#include <vector>
#include <string>

namespace Oot3dNativeGame {

class HudEntryTiming final {
public:
  struct Sample {
    std::uint32_t Play = 0U, Scene = 0U;
    std::int64_t NowUs = 0;
    float Picture = 0.0F; // the scene's visibility (0: covered or not running)
    bool Ready = false;   // SariaUI's GameplayReady
    float Native = 0.0F;  // the game's own HUD opacity
    float Hud = 0.0F;     // our HUD's opacity (0: not drawn)
    std::string Flags;    // states that can hold the HUD back, traced on change
  };

  // A finished entry's line: both HUDs at full opacity, or kTimeoutUs after
  // the picture.
  std::optional<std::string> Observe(const Sample &s) {
    // The trace starts with the cover (or the scene) and keeps the frames
    // before the picture: their times are negative.
    if (s.Play != mPlay || s.Scene != mScene || (s.Picture <= 0.0F && mLastPicture > 0.0F)) mTrace.clear();
    mLastPicture = s.Picture;
    if (s.Flags != mLastFlags && mTrace.size() < kTraceMax) mTrace.emplace_back(s.NowUs, s.Flags);
    mLastFlags = s.Flags;
    if (s.Play != mPlay || s.Scene != mScene || s.Picture <= 0.0F) {
      mPlay = s.Play;
      mScene = s.Scene;
      mArmed = true;
      mPicture = mPictureFull = mReady = mNativeFirst = mNativeFull = mFirst = mFull = std::nullopt;
    }
    if (!mArmed || s.Picture <= 0.0F) return std::nullopt;
    if (!mPicture) mPicture = s.NowUs;
    const auto mark = [&](std::optional<std::int64_t> &at, bool reached) {
      if (!at && reached) at = s.NowUs - *mPicture;
    };
    mark(mPictureFull, s.Picture >= kFull);
    mark(mReady, s.Ready);
    mark(mNativeFirst, s.Native > 0.0F);
    mark(mNativeFull, s.Native >= kFull);
    mark(mFirst, s.Hud > 0.0F);
    mark(mFull, s.Hud >= kFull);
    if (!(mNativeFull && mFull) && s.NowUs - *mPicture < kTimeoutUs) return std::nullopt;
    mArmed = false;
    const auto ms = [](const std::optional<std::int64_t> &at) {
      return at ? std::to_string(*at / 1000) + " ms" : std::string("never");
    };
    char scene[16];
    std::snprintf(scene, sizeof scene, "0x%02X", static_cast<unsigned>(s.Scene));
    std::string line = std::string("hud entry: scene ") + scene + ", from the first picture frame: picture full " +
                       ms(mPictureFull) + ", ready " + ms(mReady) + ", game HUD " + ms(mNativeFirst) + " / full " +
                       ms(mNativeFull) + ", our HUD " + ms(mFirst) + " / full " + ms(mFull);
    if (!mTrace.empty()) {
      line += "; trace";
      for (const auto &[at, flags] : mTrace) line += " " + std::to_string((at - *mPicture) / 1000) + ":" + flags;
    }
    mTrace.clear();
    return line;
  }

private:
  static constexpr float kFull = 0.99F;
  static constexpr std::int64_t kTimeoutUs = 8000000;
  static constexpr std::size_t kTraceMax = 48U;
  std::uint32_t mPlay = 0U, mScene = 0U;
  bool mArmed = false;
  float mLastPicture = 0.0F;
  std::string mLastFlags;
  std::vector<std::pair<std::int64_t, std::string>> mTrace;
  std::optional<std::int64_t> mPicture, mPictureFull, mReady, mNativeFirst, mNativeFull, mFirst, mFull;
};

} // namespace Oot3dNativeGame
