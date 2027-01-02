#pragma once

// Where the deko3d grass goes in a frame (gfx_deko3d_pica_draw.cpp,
// gfx_deko3d_grass.cpp). Pure bookkeeping, unit-tested on the host
// (oot3d_grass_switch_tests, Oot3dGrassDrawPoint).
//
// The grass is drawn once per frame into the target that frame's opaque world
// was drawn to, after that frame's grass sources (its grounds) were drawn
// there, at the first draw point reached:
// - Translucent: before a translucent world draw of the scene;
// - Overlay: before a UI or screen draw into that target (the HUD, the
//   TopScreen minimap, the area title card, messages). They are drawn over the
//   finished scene without depth, so grass drawn after one covers it
//   (0.1.2-test.16: the Lost Woods title card and minimap under the blades);
// - Effect: before an effect of the scene (GrassEffectDraw: fireflies, dust,
//   rain), once every ground of the frame is drawn. It tests the world's depth
//   but leaves none, so grass drawn after one covers it, in front or behind;
// - Transfer: before the display transfer copies the target out.
// A point reached before the target's opaque world or before its sources of
// the frame draws nothing, and the next point is tried. Other sky and
// atmosphere draws are no point: in 0.1.2-test.2 they came before the ground,
// and the frame's placements were matched while still empty.

#include "fast/renderer3ds/pica_composition.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Fast::Oot3d {

// Translucent, Overlay and Transfer are points by composition alone. Cover
// is the fourth: the frame's full-target world COVER (an always-compare
// depth write over the whole target, whatever its vertex count: the
// predicate of the depth diagnostic's `full`, `depth (frame): always=N
// full=N`) that arrives AFTER the frame's grounds - the Items/Gear screen's
// dim over its re-rendered backdrop (its frames hold two of them, normal
// play one: the reset, before the grounds). The grass goes BEFORE that dim,
// so it is dimmed exactly like the world it stands in: the user's target
// look (12/22) is the save/pause screen's - "the same as the game but just
// looks like its paused with a dark overlay", grass visible and normal, not
// grass removed (their words asking for the inventory menu to look that
// way). Drawing after the dim left the blades a second, un-dimmed layer
// (user: "right place but not the right color"): bright saturated blades
// over a dark world.
enum class GrassDrawPoint : uint8_t { Translucent, Overlay, Cover, Transfer, Effect };
inline constexpr size_t kGrassDrawPointKinds = 5U;

// What the backend's small-draw pass (gfx_deko3d_grass.cpp,
// NotePicaLetterboxBar) recognised a small (16 vertices or fewer) draw as,
// by its PROJECTED geometry:
// - Bar: one of the aim/cutscene letterbox's edge quads (the whole presented
//   width, from one edge to at most the middle along the presented vertical).
// - Cover: an opaque-world quad spanning the whole presented vertical AND
//   width (the depth reset; after the frame's grounds, the Items screen's
//   second full-target write). Counted per blend and per place in the frame
//   in the `band clipped` log line, so the console shows what the screen
//   actually draws.
// - None: anything else.
enum class GrassCoverKind : uint8_t { None, Bar, Cover };

// Drawn over the finished scene in screen space: the frontend's UI (lists of
// the HUD phase, UI spans) and screen content. The domain is the one the
// frontend resolved: a late scene list (IsLateCompositionCommandList, test.10)
// is Scene; with config/late_lists_as_ui it is UI and its first draw is a point.
[[nodiscard]] constexpr bool GrassOverlayDraw(Renderer3ds::PicaCompositionDomain domain,
                                              Renderer3ds::PicaCompositionLayer layer) noexcept {
    return domain == Renderer3ds::PicaCompositionDomain::Ui || domain == Renderer3ds::PicaCompositionDomain::Screen ||
           layer == Renderer3ds::PicaCompositionLayer::Ui;
}

// An effect in the scene: blended over the world it is depth-tested against,
// writing no depth. The frontend tags these atmosphere (Object_Kankyo, the
// effect batches) or leaves them unknown; a sky or a fog cover is not tested.
[[nodiscard]] constexpr bool GrassEffectDraw(Renderer3ds::PicaCompositionDomain domain,
                                             Renderer3ds::PicaCompositionLayer layer, bool blended, bool depthTested,
                                             bool depthWritten) noexcept {
    return domain == Renderer3ds::PicaCompositionDomain::Scene &&
           (layer == Renderer3ds::PicaCompositionLayer::Atmosphere ||
            layer == Renderer3ds::PicaCompositionLayer::Unknown) &&
           blended && depthTested && !depthWritten;
}

// The draw point a PICA draw is (reached before it is drawn), if any.
[[nodiscard]] constexpr std::optional<GrassDrawPoint> GrassDrawPointOf(Renderer3ds::PicaCompositionDomain domain,
                                                                       Renderer3ds::PicaCompositionLayer layer) noexcept {
    if (domain == Renderer3ds::PicaCompositionDomain::Scene &&
        layer == Renderer3ds::PicaCompositionLayer::TransparentWorld) {
        return GrassDrawPoint::Translucent;
    }
    if (GrassOverlayDraw(domain, layer)) return GrassDrawPoint::Overlay;
    return std::nullopt;
}

// Whether a frame's grounds are all drawn: as many as the last frame of its
// kind had (an fps60 in-between frame can have fewer than a real one). An
// effect can come between two grounds, and a ground drawn after the grass is
// bare in that frame; with fewer grounds the effect is no point and the next
// point is tried, as before.
class GrassSourceCount {
  public:
    void Drawn(uint64_t frame, bool inBetween) noexcept {
        auto& kind = mKinds[inBetween ? 1U : 0U];
        if (kind.Frame != frame) kind = {frame, 0U, kind.Count};
        ++kind.Count;
    }
    [[nodiscard]] bool Complete(uint64_t frame, bool inBetween) const noexcept {
        const auto& kind = mKinds[inBetween ? 1U : 0U];
        return kind.Frame == frame && kind.Previous != 0U && kind.Count >= kind.Previous;
    }

  private:
    struct Kind {
        uint64_t Frame = ~0ULL;
        uint32_t Count = 0U;
        uint32_t Previous = 0U;
    };
    std::array<Kind, 2> mKinds{};
};

struct GrassDrawPointReach {
    bool Draw = false;         // draw the grass now
    bool AfterOverlay = false; // an overlay already went over this frame's opaque world in the target
};

// Per render thread: the target and frame of the last opaque world draw, the
// grass drawn, the overlay drawn. `Target` is the backend's target handle.
template <typename Target>
class GrassDrawPointGate {
  public:
    // An opaque world draw with depth test and write into `target`: the grass
    // of this frame goes there, with its viewport and depth test.
    void Scene(Target target, uint64_t frame) noexcept { mScene = {target, frame}; }

    // A draw point into `target`; `sources`: this frame's grass sources were
    // drawn into it. Draws once per target and frame, into the target of this
    // frame's opaque world. An overlay point marks the target after its
    // decision: a later point would draw over that overlay (`AfterOverlay`;
    // only when the overlay came before the sources).
    [[nodiscard]] GrassDrawPointReach Reach(GrassDrawPoint point, Target target, uint64_t frame,
                                            bool sources) noexcept {
        const Mark here{target, frame};
        GrassDrawPointReach reach;
        if (mScene == here && mDrawn != here && sources) {
            mDrawn = here;
            reach.Draw = true;
            reach.AfterOverlay = mOverlay == here;
        }
        if (point == GrassDrawPoint::Overlay && mScene == here) mOverlay = here;
        return reach;
    }

  private:
    struct Mark {
        Target Handle{};
        uint64_t Frame = ~0ULL;
        bool operator==(const Mark&) const = default;
    };
    Mark mScene;
    Mark mDrawn;
    Mark mOverlay;
};

// The window's draw points (deko3d.txt, third `grass:` line).
struct GrassDrawPointCounts {
    std::array<uint64_t, kGrassDrawPointKinds> Drawn{};
    uint64_t AfterOverlay = 0;
    // Grass sources drawn into the target after its grass this frame: those
    // grounds were not matched to placements in that frame (should be 0).
    uint64_t SourcesAfter = 0;

    void Count(GrassDrawPoint point, const GrassDrawPointReach& reach) noexcept {
        ++Drawn[static_cast<size_t>(point)];
        if (reach.AfterOverlay) ++AfterOverlay;
    }
    [[nodiscard]] uint64_t At(GrassDrawPoint point) const noexcept { return Drawn[static_cast<size_t>(point)]; }
};

} // namespace Fast::Oot3d
