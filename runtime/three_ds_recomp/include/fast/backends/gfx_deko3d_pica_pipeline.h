#pragma once

// Package 5 of the deko3d backend (docs/DEKO3D_PROGRESS.md): render targets,
// pipeline state, display transfers and the scanout, as plain decisions free
// of deko3d so the host checks them (oot3d_deko3d_backend_tests). The console
// side (gfx_deko3d.cpp, gfx_deko3d_pica_targets.cpp) turns them into
// DkImage/Dk*State and command-buffer calls.
//
// Every rule mirrors the GL backend (gfx_opengl_pica.cpp): the target key,
// the PICA fill decode, the scaled viewport/scissor edges, the cull state,
// the display-transfer extents and the scanout placement. The enum values
// returned here are the deko3d ones (DkCompareOp, DkStencilOp, DkLogicOp,
// DkBlendOp, DkBlendFactor, DkPrimitive); gfx_deko3d.cpp static_asserts them.

#include "fast/oot3d/render_resolution_policy.h"
#include "fast/renderer3ds/pica_native_state.h"
#include "fast/renderer3ds/pica_render_backend.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string_view>
#include <utility>

namespace Fast::Deko3d {

// ---- enum values (deko3d.h) -------------------------------------------------

[[nodiscard]] constexpr uint8_t DekoCompareOp(Renderer3ds::PicaCompareFunction compare) noexcept {
    using C = Renderer3ds::PicaCompareFunction;
    switch (compare) {
        case C::Never: return 1U;          // DkCompareOp_Never
        case C::Less: return 2U;           // DkCompareOp_Less
        case C::Equal: return 3U;          // DkCompareOp_Equal
        case C::LessOrEqual: return 4U;    // DkCompareOp_Lequal
        case C::Greater: return 5U;        // DkCompareOp_Greater
        case C::NotEqual: return 6U;       // DkCompareOp_NotEqual
        case C::GreaterOrEqual: return 7U; // DkCompareOp_Gequal
        case C::Always: break;
    }
    return 8U; // DkCompareOp_Always
}

[[nodiscard]] constexpr uint8_t DekoStencilOp(Renderer3ds::PicaStencilAction action) noexcept {
    using A = Renderer3ds::PicaStencilAction;
    switch (action) {
        case A::Keep: return 1U;
        case A::Zero: return 2U;
        case A::Replace: return 3U;
        case A::Increment: return 4U;
        case A::Decrement: return 5U;
        case A::Invert: return 6U;
        case A::IncrementWrap: return 7U;
        case A::DecrementWrap: return 8U;
    }
    return 1U;
}

// DkLogicOp follows GL's order (Clear, And, AndReverse, Copy, AndInverted,
// NoOp, Xor, Or, Nor, Equivalent, Invert, OrReverse, CopyInverted,
// OrInverted, Nand, Set); the PICA enum does not.
[[nodiscard]] constexpr uint8_t DekoLogicOp(Renderer3ds::PicaLogicOperation operation) noexcept {
    using L = Renderer3ds::PicaLogicOperation;
    switch (operation) {
        case L::Clear: return 0U;
        case L::And: return 1U;
        case L::AndReverse: return 2U;
        case L::Copy: return 3U;
        case L::AndInverted: return 4U;
        case L::NoOp: return 5U;
        case L::Xor: return 6U;
        case L::Or: return 7U;
        case L::Nor: return 8U;
        case L::Equivalent: return 9U;
        case L::Invert: return 10U;
        case L::OrReverse: return 11U;
        case L::CopyInverted: return 12U;
        case L::OrInverted: return 13U;
        case L::Nand: return 14U;
        case L::Set: return 15U;
    }
    return 3U;
}
constexpr uint8_t kDekoLogicOpCopy = 3U;

[[nodiscard]] constexpr uint8_t DekoBlendOp(Renderer3ds::NativeBlendEquation equation) noexcept {
    using E = Renderer3ds::NativeBlendEquation;
    switch (equation) {
        case E::Add: return 1U;
        case E::Subtract: return 2U;
        case E::ReverseSubtract: return 3U;
        case E::Min: return 4U;
        case E::Max: return 5U;
    }
    return 1U;
}

[[nodiscard]] constexpr uint8_t DekoBlendFactor(Renderer3ds::NativeBlendFactor factor) noexcept {
    using F = Renderer3ds::NativeBlendFactor;
    switch (factor) {
        case F::Zero: return 1U;
        case F::One: return 2U;
        case F::SourceColor: return 3U;
        case F::OneMinusSourceColor: return 4U;
        case F::SourceAlpha: return 5U;
        case F::OneMinusSourceAlpha: return 6U;
        case F::DestAlpha: return 7U;
        case F::OneMinusDestAlpha: return 8U;
        case F::DestColor: return 9U;
        case F::OneMinusDestColor: return 10U;
        case F::SourceAlphaSaturate: return 11U;
        case F::ConstantColor: return 1U | 0x20U;
        case F::OneMinusConstantColor: return 2U | 0x20U;
        case F::ConstantAlpha: return 3U | 0x20U;
        case F::OneMinusConstantAlpha: return 4U | 0x20U;
    }
    return 2U;
}

[[nodiscard]] constexpr uint8_t DekoPrimitive(Renderer3ds::PicaTopology topology) noexcept {
    using T = Renderer3ds::PicaTopology;
    switch (topology) {
        case T::TriangleStrip: return 5U; // DkPrimitive_TriangleStrip
        case T::TriangleFan: return 6U;   // DkPrimitive_TriangleFan
        case T::TriangleList:
        case T::GeometryShader: break;
    }
    return 4U; // DkPrimitive_Triangles
}

// ---- cull -----------------------------------------------------------------

struct PicaCullPlan {
    bool Enabled = false;
    bool CullFront = false; // else back (DkFace_Front / DkFace_Back)
    bool FrontCcw = true;   // DkFrontFace_CCW, else CW
};

// GL: front face CCW for KeepCounterClockwise (else CW), cull FRONT on a
// flipped framebuffer (else BACK). deko3d with OriginUpperLeft rasterizes
// with window Y pointing down, which reverses the window-space winding of
// the GL convention (the Vulkan backend compensates the same way:
// ToPicaSceneFrontFace). `invertWinding` (config/deko3d_cull_invert) flips
// it back without a rebuild if the console shows inside-out geometry.
[[nodiscard]] constexpr PicaCullPlan PlanPicaCull(Renderer3ds::NativeCullMode mode, bool framebufferFlipped,
                                                  bool invertWinding) noexcept {
    PicaCullPlan plan;
    if (mode == Renderer3ds::NativeCullMode::KeepAll) {
        return plan;
    }
    plan.Enabled = true;
    plan.CullFront = framebufferFlipped;
    const bool glCcw = mode == Renderer3ds::NativeCullMode::KeepCounterClockwise;
    plan.FrontCcw = invertWinding ? glCcw : !glCcw;
    return plan;
}

// ---- render targets ---------------------------------------------------------

// Same identity as the GL backend's PicaGlTargetKey.
struct PicaTargetKey {
    uint64_t Namespace = 0;
    uint32_t ColorAddress = 0;
    uint32_t DepthAddress = 0;
    uint16_t Width = 0;
    uint16_t Height = 0;
    uint8_t ColorFormat = 0;
    uint8_t DepthFormat = 0;

    bool operator==(const PicaTargetKey&) const = default;
};

struct PicaTargetKeyHash {
    size_t operator()(const PicaTargetKey& key) const noexcept {
        uint64_t value = key.Namespace * 0x9E3779B97F4A7C15ULL;
        value ^= (static_cast<uint64_t>(key.ColorAddress) << 32U) | key.DepthAddress;
        value *= 0xBF58476D1CE4E5B9ULL;
        value ^= (static_cast<uint64_t>(key.Width) << 32U) | (static_cast<uint64_t>(key.Height) << 16U) |
                 (static_cast<uint64_t>(key.ColorFormat) << 8U) | key.DepthFormat;
        value *= 0x94D049BB133111EBULL;
        return static_cast<size_t>(value ^ (value >> 31U));
    }
};

[[nodiscard]] constexpr PicaTargetKey MakePicaTargetKey(const Renderer3ds::PicaDrawView& draw) noexcept {
    return {draw.RenderTargetNamespace,
            draw.FramebufferColorPhysicalAddress,
            draw.FramebufferDepthPhysicalAddress,
            static_cast<uint16_t>(draw.FramebufferWidth),
            static_cast<uint16_t>(draw.FramebufferHeight),
            draw.FramebufferColorFormat,
            draw.FramebufferDepthFormat};
}

// PicaGlScale::ScaledEdge / ScaledExtent (gfx_opengl_pica_scale.h).
[[nodiscard]] inline int32_t ScaledEdge(int64_t native, float scale) noexcept {
    return static_cast<int32_t>(std::llround(static_cast<double>(native) * static_cast<double>(scale)));
}

[[nodiscard]] inline uint32_t ScaledExtent(uint32_t native, float scale) noexcept {
    return static_cast<uint32_t>(std::max<int32_t>(native == 0U ? 0 : 1, ScaledEdge(native, scale)));
}

// Top LCD target (Oot3d::kNativeTopScreenPhysicalWidth/Height): 480x400
// stored rotated (its 400-pixel axis is the presented width); the only one
// widescreen widens.
constexpr uint32_t kTopScreenPhysicalWidth = 480U;
constexpr uint32_t kTopScreenPhysicalHeight = 400U;

// Samples per presented line of the top screen (config/deko3d_line_samples).
// The game samples its 240 presented lines twice (480 native columns) and
// its display transfer averages each pair. Kept (2), the host renders both
// samples at the resolution scale: 1440x1280 at 3x for 720 lines. One sample
// (the Vulkan backend's policy, render_resolution_policy.h) renders the
// presented density, 720x1280 at 3x, and the transfer becomes a 1:1 copy:
// the same lines at every scale, half the pixels, without the game's
// vertical averaging.
enum class TopScreenLineSamples : uint8_t { One, Two };

// "2" keeps the game's two samples; absent or anything else: one.
[[nodiscard]] inline TopScreenLineSamples ParseTopScreenLineSamples(std::string_view text) noexcept {
    for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            continue;
        }
        return c == '2' ? TopScreenLineSamples::Two : TopScreenLineSamples::One;
    }
    return TopScreenLineSamples::One;
}

// The unwidened 400x240 top screen at a resolution scale: the output the
// allocation presents, in Oot3d::RenderExtent terms.
[[nodiscard]] inline Oot3d::RenderExtent PresentedTopScreenExtent(float scale) noexcept {
    return {static_cast<uint32_t>(std::max<int64_t>(1, std::llround(Oot3d::kNativeTopScreenLogicalWidth * double{scale}))),
            static_cast<uint32_t>(std::max<int64_t>(1, std::llround(Oot3d::kNativeTopScreenLogicalHeight * double{scale})))};
}

// Host samples per native sample along X of a target allocated at
// allocScale: 0.5 for the top screen at one sample per line when the
// allocation presents at least the game's 480 samples
// (Oot3d::NativeTopScreenStorageSamplingX, scale >= 2), otherwise 1. Fixed per
// allocation, so every dynamic-resolution level keeps the same sampling.
[[nodiscard]] inline float PicaTargetSamplingX(uint32_t width, uint32_t height, float allocScale,
                                               TopScreenLineSamples lines) noexcept {
    if (lines == TopScreenLineSamples::Two) {
        return 1.0F;
    }
    return Oot3d::NativeTopScreenStorageSamplingX({width, height}, PresentedTopScreenExtent(allocScale));
}

struct PicaTargetExtent {
    uint32_t Width = 0;
    uint32_t Height = 0;
    float Scale = 1.0F;     // resolution scale (dynamic resolution's level): host pixels per native pixel along Y
                            // before widescreen, and along X for a target at its native sampling
    float SamplingX = 1.0F; // host samples per native sample along X (PicaTargetSamplingX)
    float ScaleX = 1.0F;    // host pixels per native pixel along X (Scale * SamplingX)
    float ScaleY = 1.0F;    // along Y (wider on a widescreen top target)
    bool Wide = false;
    float WideFactor = 1.0F;
    // Split screen (fill=tall/zoom): placed UI (HUD, menus) on the native
    // canvas scaled by this along both axes and centred (PlanPicaCanvas), so
    // it stays whole and undistorted inside the half; 1 = the usual rule.
    float CanvasFactor = 1.0F;
};

// GetPicaGlTarget's extent: the native extent times the scale (X times the
// sampling too); a top-screen target wider by the widescreen factor (> 1
// only when enabled and the window is wider than 5:3), or narrower (< 1:
// split screen's fill=tall, the half's 8:9 shape). canvasFactor < 1 (split
// screen's fill=tall and fill=zoom) shrinks the top target's placed-UI canvas.
[[nodiscard]] inline PicaTargetExtent PlanPicaTargetExtent(uint32_t width, uint32_t height, float scale,
                                                           float widescreenFactor, uint32_t topWidth,
                                                           uint32_t topHeight, float samplingX = 1.0F,
                                                           float canvasFactor = 1.0F) noexcept {
    PicaTargetExtent extent;
    extent.Scale = scale;
    extent.SamplingX = samplingX;
    extent.ScaleX = scale * samplingX;
    extent.Width = ScaledExtent(width, extent.ScaleX);
    extent.Height = ScaledExtent(height, scale);
    extent.ScaleY = scale;
    if (width == topWidth && height == topHeight && (widescreenFactor != 1.0F || canvasFactor < 1.0F) &&
        widescreenFactor > 0.0F) {
        extent.Height = std::max<uint32_t>(
            1U, static_cast<uint32_t>(std::lround(static_cast<float>(extent.Height) * widescreenFactor)));
        extent.ScaleY = static_cast<float>(extent.Height) / static_cast<float>(height);
        extent.Wide = true;
        extent.WideFactor = widescreenFactor;
        extent.CanvasFactor = std::clamp(canvasFactor, 0.05F, 1.0F);
    }
    return extent;
}

// Dynamic resolution (gl_pica_dynamic_scale.h): the drawn extent of a target
// allocated as `alloc` when drawn at `scale`, its bottom-left sub-rectangle
// (PicaGlScale::DynamicSubRectangle) with the allocation's sampling and
// widening. Never larger than the allocation; the allocation's own scale
// gives the allocation.
[[nodiscard]] inline PicaTargetExtent PlanPicaDynamicExtent(uint32_t width, uint32_t height, float scale,
                                                            const PicaTargetExtent& alloc) noexcept {
    if (scale == alloc.Scale) {
        return alloc;
    }
    PicaTargetExtent extent = alloc;
    extent.Scale = scale;
    extent.ScaleX = scale * alloc.SamplingX;
    extent.Width = std::min(alloc.Width, ScaledExtent(width, extent.ScaleX));
    uint32_t scaledHeight = ScaledExtent(height, scale);
    if (alloc.Wide) {
        scaledHeight = static_cast<uint32_t>(std::lround(static_cast<float>(scaledHeight) * alloc.WideFactor));
    }
    extent.Height = std::min(alloc.Height, std::max<uint32_t>(1U, scaledHeight));
    extent.ScaleY = static_cast<float>(extent.Height) / static_cast<float>(height);
    return extent;
}

// Split screen (SetPicaScanoutRegion): the top-screen shape of a namespace's
// targets in its region: its presented-width factor (1 = the 3DS aspect;
// < 1 narrower than 5:3, Tall) and its placed-UI canvas factor
// (PicaTargetExtent::CanvasFactor). Nothing: the backend's widescreen (no
// region, or a widened Fit). A namespace whose shape changes has its
// top-screen targets made again in the new one (the live switch between
// full screen and the halves).
struct PicaTopShape {
    float WidthFactor = 1.0F;
    float CanvasFactor = 1.0F;

    bool operator==(const PicaTopShape&) const = default;
};

[[nodiscard]] inline std::optional<PicaTopShape> PlanPicaTopShape(
    const std::optional<Renderer3ds::PicaRenderBackend::PicaScanoutRegion>& region) noexcept {
    using Fill = Renderer3ds::PicaRenderBackend::PicaScanoutRegion::Fill;
    if (!region.has_value() || region->Width == 0U || region->Height == 0U) {
        return std::nullopt;
    }
    const float aspect = static_cast<float>(region->Width) / static_cast<float>(region->Height) /
                         Oot3d::kNativeTopScreenAspect;
    switch (region->Mode) {
    case Fill::Stretch:
    case Fill::Fit:
        if (region->Widened) {
            return std::nullopt;
        }
        return PicaTopShape{};
    case Fill::Tall:
        return PicaTopShape{aspect, std::min(aspect, 1.0F)};
    case Fill::Crop:
        return PicaTopShape{1.0F, std::min(aspect, 1.0F)};
    }
    return std::nullopt;
}

struct PicaRect {
    int32_t X = 0;
    int32_t Y = 0;
    int32_t Width = 0;
    int32_t Height = 0;

    bool operator==(const PicaRect&) const = default;
};

// Viewport of a draw on a target that is not widened: both edges of the
// guest rectangle (truncated to integers first) scaled, as the GL backend;
// X by the target's ScaleX (half the scale on a top screen at one sample
// per line), Y by its Scale.
[[nodiscard]] inline PicaRect PlanPicaViewport(float x, float y, float width, float height, float scaleX,
                                               float scaleY) noexcept {
    const auto vx = static_cast<int64_t>(static_cast<int32_t>(x));
    const auto vy = static_cast<int64_t>(static_cast<int32_t>(y));
    const auto vw = static_cast<int64_t>(static_cast<int32_t>(width));
    const auto vh = static_cast<int64_t>(static_cast<int32_t>(height));
    return {ScaledEdge(vx, scaleX), ScaledEdge(vy, scaleY), ScaledEdge(vx + vw, scaleX) - ScaledEdge(vx, scaleX),
            ScaledEdge(vy + vh, scaleY) - ScaledEdge(vy, scaleY)};
}

// Scissor (mode 3 = inclusive rectangle; anything else = the whole target).
[[nodiscard]] inline PicaRect PlanPicaScissor(uint8_t mode, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2,
                                              float scaleX, float scaleY, uint32_t targetWidth,
                                              uint32_t targetHeight) noexcept {
    if (mode != 3U) {
        return {0, 0, static_cast<int32_t>(targetWidth), static_cast<int32_t>(targetHeight)};
    }
    const int64_t width = x2 >= x1 ? static_cast<int64_t>(x2) - x1 + 1 : 0;
    const int64_t height = y2 >= y1 ? static_cast<int64_t>(y2) - y1 + 1 : 0;
    const auto sx = static_cast<int64_t>(x1);
    const auto sy = static_cast<int64_t>(y1);
    return {ScaledEdge(sx, scaleX), ScaledEdge(sy, scaleY), ScaledEdge(sx + width, scaleX) - ScaledEdge(sx, scaleX),
            ScaledEdge(sy + height, scaleY) - ScaledEdge(sy, scaleY)};
}

// Split screen (fill=tall/zoom, PicaTargetExtent::CanvasFactor < 1): the
// placed-UI canvas of a top-screen target, the native framebuffer scaled by
// CanvasFactor on both axes (at the drawn resolution scale) and centred.
struct PicaCanvas {
    float ScaleX = 1.0F; // target pixels per native pixel, X (presented vertical)
    float ScaleY = 1.0F; // and Y (presented horizontal)
    float OffsetX = 0.0F;
    float OffsetY = 0.0F;
    PicaRect Area;       // the canvas in target pixels
};

[[nodiscard]] inline PicaCanvas PlanPicaCanvas(const PicaTargetExtent& extent, uint32_t framebufferWidth,
                                               uint32_t framebufferHeight) noexcept {
    PicaCanvas canvas;
    canvas.ScaleX = extent.ScaleX * extent.CanvasFactor;
    canvas.ScaleY = extent.Scale * extent.CanvasFactor;
    // Whole pixels, never past the target (float error must not move it).
    const auto width = std::min<int32_t>(static_cast<int32_t>(extent.Width),
                                         static_cast<int32_t>(std::lround(framebufferWidth * canvas.ScaleX)));
    const auto height = std::min<int32_t>(static_cast<int32_t>(extent.Height),
                                          static_cast<int32_t>(std::lround(framebufferHeight * canvas.ScaleY)));
    const int32_t x = (static_cast<int32_t>(extent.Width) - width) / 2;
    const int32_t y = (static_cast<int32_t>(extent.Height) - height) / 2;
    canvas.OffsetX = static_cast<float>(x);
    canvas.OffsetY = static_cast<float>(y);
    canvas.Area = {x, y, width, height};
    return canvas;
}

// A placed-UI draw on the canvas: its viewport and its scissor (the game's,
// mode 3, inside the canvas; the canvas otherwise).
inline void PlanPicaCanvasDraw(const PicaCanvas& canvas, float viewportX, float viewportY, float viewportWidth,
                               float viewportHeight, uint8_t scissorMode, uint32_t x1, uint32_t y1, uint32_t x2,
                               uint32_t y2, PicaRect& viewport, PicaRect& scissor) noexcept {
    const auto edgeX = [&](float native) {
        return static_cast<int32_t>(std::lround(canvas.OffsetX + native * canvas.ScaleX));
    };
    const auto edgeY = [&](float native) {
        return static_cast<int32_t>(std::lround(canvas.OffsetY + native * canvas.ScaleY));
    };
    const int32_t vx0 = edgeX(viewportX);
    const int32_t vy0 = edgeY(viewportY);
    viewport = {vx0, vy0, std::max(0, edgeX(viewportX + viewportWidth) - vx0),
                std::max(0, edgeY(viewportY + viewportHeight) - vy0)};
    int32_t sx0 = canvas.Area.X;
    int32_t sy0 = canvas.Area.Y;
    int32_t sx1 = canvas.Area.X + canvas.Area.Width;
    int32_t sy1 = canvas.Area.Y + canvas.Area.Height;
    if (scissorMode == 3U) {
        sx0 = std::max(sx0, edgeX(static_cast<float>(x1)));
        sy0 = std::max(sy0, edgeY(static_cast<float>(y1)));
        sx1 = std::min(sx1, x2 >= x1 ? edgeX(static_cast<float>(x2) + 1.0F) : sx0);
        sy1 = std::min(sy1, y2 >= y1 ? edgeY(static_cast<float>(y2) + 1.0F) : sy0);
    }
    scissor = {sx0, sy0, std::max(0, sx1 - sx0), std::max(0, sy1 - sy0)};
}

// Split screen's fill=tall: the game's letterbox bars (ShrinkWindow, drawn
// by FUN_002EA9E0 first thing in Gameplay_Draw while Z-targeting, aiming
// and in cutscenes): two solid quads across the whole 400 units, rows 0..N
// and 240-N..240 of the 3DS picture, N growing from 0 as they slide in. The
// half shows more picture above and below the canvas, so on the canvas they
// sat partway in (user, english.11). Such a quad goes to the half's own edge
// at the canvas's scale instead: the same thickness, the extra view between
// the bars. Recognised by its projected geometry (NDC bounds, axis 0 the
// presented vertical, -1 the target's X 0): across the whole presented width
// and from one end of the presented height to at most its middle. Only
// under tall (the target narrower than 5:3); zoom and letterbox keep it on
// the canvas.
enum class PicaEdgeBar : uint8_t { None, Start, End };

[[nodiscard]] inline PicaEdgeBar ClassifyPicaTallEdgeBar(const PicaTargetExtent& extent,
                                                         const std::array<float, 2>& ndcMin,
                                                         const std::array<float, 2>& ndcMax) noexcept {
    constexpr float kEdge = 1.0F - 1.0e-3F;
    if (!extent.Wide || !(extent.WideFactor < 1.0F) || !(extent.CanvasFactor < 1.0F) ||
        !(ndcMin[1] <= -kEdge) || !(ndcMax[1] >= kEdge) || !(ndcMax[0] > ndcMin[0]) ||
        !(ndcMax[0] - ndcMin[0] <= 1.0F + 1.0e-3F)) {
        return PicaEdgeBar::None;
    }
    const bool start = ndcMin[0] <= -kEdge;
    const bool end = ndcMax[0] >= kEdge;
    if (start == end) {
        return PicaEdgeBar::None;
    }
    return start ? PicaEdgeBar::Start : PicaEdgeBar::End;
}

// The same bar quads on the full-screen wide target (not tall split screen,
// which moves the canvas instead): the game never shrinks the viewports
// while aiming or in cutscenes (DIAG lines in deko3d.txt: every grass
// source draws with viewport 0,0 720x1280), it projects the picture into a
// band and fills the freed rows with these quads. Same projected shape as
// the tall rule; returned is the bar's INNER edge along the presented
// vertical (axis 0, the target's X), in NDC. The grass draws its own
// full-target projection, so its scissor gets clipped to the band between
// the two bars' inner edges (grass.cpp, NotePicaLetterboxBar).
struct PicaLetterboxBar {
    PicaEdgeBar Edge = PicaEdgeBar::None;
    float InnerNdc = 0.0F;
};

[[nodiscard]] inline std::optional<PicaLetterboxBar> ClassifyPicaLetterboxBar(const PicaTargetExtent& extent,
                                                                              const std::array<float, 2>& ndcMin,
                                                                              const std::array<float, 2>& ndcMax) noexcept {
    constexpr float kEdge = 1.0F - 1.0e-3F;
    // Split screen (tall, zoom) places its own bars through the canvas; only
    // the plain full-screen top target needs this rule. Same NDC axes as the
    // tall rule: axis 0 along the target's X (the stored-rotated top target's
    // presented vertical), axis 1 the whole presented width.
    if (extent.WideFactor < 1.0F || extent.CanvasFactor < 1.0F ||
        !(ndcMin[1] <= -kEdge) || !(ndcMax[1] >= kEdge) || !(ndcMax[0] > ndcMin[0]) ||
        !(ndcMax[0] - ndcMin[0] <= 1.0F + 1.0e-3F)) {
        return std::nullopt;
    }
    const bool start = ndcMin[0] <= -kEdge;
    const bool end = ndcMax[0] >= kEdge;
    if (start == end) {
        return std::nullopt;
    }
    return PicaLetterboxBar{start ? PicaEdgeBar::Start : PicaEdgeBar::End, start ? ndcMax[0] : ndcMin[0]};
}

// The scissor a letterbox pair leaves (grass.cpp): the band along X between
// the two bars' inner edges, the bars' own NDC (the deepest start bar and
// the shallowest end bar of the frame). A pair of different-height bands (a
// menu header and a footer) is not the letterbox - ShrinkWindow draws its
// bars equal - and returns nothing, leaving the draw whole. The band
// missing the scissor entirely gives width 0: nothing drawn.
[[nodiscard]] inline std::optional<PicaRect> PlanPicaLetterboxBandScissor(const PicaTargetExtent& extent,
                                                                          const PicaRect& scissor, float startInnerNdc,
                                                                          float endInnerNdc) noexcept {
    const auto topBar = startInnerNdc + 1.0F;
    const auto bottomBar = 1.0F - endInnerNdc;
    if (!(endInnerNdc > startInnerNdc) || !(topBar > 1.0e-3F) || !(bottomBar > 1.0e-3F) ||
        std::fabs(topBar - bottomBar) > 0.15F * std::max(topBar, bottomBar)) {
        return std::nullopt;
    }
    const auto width = static_cast<float>(extent.Width);
    const auto begin = std::max<int32_t>(scissor.X, static_cast<int32_t>(std::lround(topBar * 0.5F * width)));
    const auto end = std::min<int32_t>(scissor.X + scissor.Width,
                                       static_cast<int32_t>(std::lround((endInnerNdc + 1.0F) * 0.5F * width)));
    PicaRect clipped = scissor;
    clipped.X = end > begin ? begin : scissor.X;
    clipped.Width = end > begin ? end - begin : 0;
    return clipped;
}

// The canvas moved along the presented vertical (X) to the target's edge a
// bar touches (PlanPicaCanvasDraw then places the bar and clips it there).
[[nodiscard]] inline PicaCanvas PlanPicaCanvasAtEdge(const PicaCanvas& canvas, const PicaTargetExtent& extent,
                                                     PicaEdgeBar edge) noexcept {
    if (edge == PicaEdgeBar::None) {
        return canvas;
    }
    PicaCanvas moved = canvas;
    moved.Area.X = edge == PicaEdgeBar::Start ? 0 : static_cast<int32_t>(extent.Width) - canvas.Area.Width;
    moved.OffsetX = static_cast<float>(moved.Area.X);
    return moved;
}

// The rows of a top-screen target's presented width (Y) its region shows:
// all of them, except under split screen's fill=zoom, which shows the
// middle CanvasFactor / WideFactor of them (the crop).
[[nodiscard]] inline std::pair<int32_t, int32_t> PicaShownBandY(const PicaTargetExtent& extent) noexcept {
    const float shown = std::min(1.0F, extent.CanvasFactor / std::max(extent.WideFactor, 1.0e-3F));
    const auto height = static_cast<int32_t>(extent.Height);
    const auto band = static_cast<int32_t>(std::lround(static_cast<float>(height) * shown));
    const int32_t begin = (height - band) / 2;
    return {begin, begin + band};
}

// Split screen (fill=tall/zoom): SariaUI's HUD and pause views
// (Oot3d::IsGlWideHudView) on a top-screen target at their own scale,
// `units` native units across the shown width (Oot3d::PlanSplitHudCanvas
// for the HUD, Oot3d::kSplitPauseCanvasUnits for the pages), centred on the
// native screen's middle as the placed-UI canvas. What lies past the native
// screen (the HUD's corners moved out to the half's) comes into the view by
// its projection, divided by WidenX/WidenY (Oot3d::WidenGlProjectionView),
// and the viewport grows about its centre to match. The scissor is the
// shown band, or the game's inside it unless the game's covers its whole
// framebuffer.
struct PicaSplitHudView {
    float WidenX = 1.0F; // presented vertical (projection row 0)
    float WidenY = 1.0F; // presented horizontal (row 1)
    PicaRect Viewport;
    PicaRect Scissor;
};

[[nodiscard]] inline PicaSplitHudView PlanPicaSplitHudView(const PicaTargetExtent& extent, uint32_t framebufferWidth,
                                                           uint32_t framebufferHeight, float units, float viewportX,
                                                           float viewportY, float viewportWidth,
                                                           float viewportHeight, uint8_t scissorMode, uint32_t x1,
                                                           uint32_t y1, uint32_t x2, uint32_t y2) noexcept {
    PicaSplitHudView view;
    const PicaCanvas canvas = PlanPicaCanvas(extent, framebufferWidth, framebufferHeight);
    const float magnify = static_cast<float>(framebufferHeight) / std::max(units, 1.0F);
    const float scaleX = canvas.ScaleX * magnify;
    const float scaleY = canvas.ScaleY * magnify;
    const float middleX = static_cast<float>(extent.Width) * 0.5F;
    const float middleY = static_cast<float>(extent.Height) * 0.5F;
    const auto [bandBegin, bandEnd] = PicaShownBandY(extent);
    view.WidenX = std::max(1.0F, static_cast<float>(extent.Width) / scaleX / static_cast<float>(framebufferWidth));
    view.WidenY = std::max(1.0F, static_cast<float>(bandEnd - bandBegin) / scaleY /
                                     static_cast<float>(framebufferHeight));
    const auto edgeX = [&](float native) {
        return static_cast<int32_t>(
            std::lround(middleX + (native - static_cast<float>(framebufferWidth) * 0.5F) * scaleX));
    };
    const auto edgeY = [&](float native) {
        return static_cast<int32_t>(
            std::lround(middleY + (native - static_cast<float>(framebufferHeight) * 0.5F) * scaleY));
    };
    const float centreX = viewportX + viewportWidth * 0.5F;
    const float centreY = viewportY + viewportHeight * 0.5F;
    const int32_t vx0 = edgeX(centreX - viewportWidth * view.WidenX * 0.5F);
    const int32_t vy0 = edgeY(centreY - viewportHeight * view.WidenY * 0.5F);
    view.Viewport = {vx0, vy0, std::max(0, edgeX(centreX + viewportWidth * view.WidenX * 0.5F) - vx0),
                     std::max(0, edgeY(centreY + viewportHeight * view.WidenY * 0.5F) - vy0)};
    int32_t sx0 = 0;
    int32_t sy0 = bandBegin;
    int32_t sx1 = static_cast<int32_t>(extent.Width);
    int32_t sy1 = bandEnd;
    const bool wholeFramebuffer = x1 == 0U && y1 == 0U && x2 + 1U >= framebufferWidth && y2 + 1U >= framebufferHeight;
    if (scissorMode == 3U && !wholeFramebuffer) {
        sx0 = std::max(sx0, edgeX(static_cast<float>(x1)));
        sy0 = std::max(sy0, edgeY(static_cast<float>(y1)));
        sx1 = std::min(sx1, x2 >= x1 ? edgeX(static_cast<float>(x2) + 1.0F) : sx0);
        sy1 = std::min(sy1, y2 >= y1 ? edgeY(static_cast<float>(y2) + 1.0F) : sy0);
    }
    view.Scissor = {sx0, sy0, std::max(0, sx1 - sx0), std::max(0, sy1 - sy0)};
    return view;
}

// Split screen (fill=tall/zoom): a SariaUI page's covering art (the maps'
// world and paper, the save backdrop: textured, over the whole framebuffer)
// on its page band. On a full screen it stretches over the 16:9 target like
// the scene (not narrowed, so the page's 16:9 is its whole picture); here
// over the pages' `units` x 240 band at their scale (PlanPicaSplitHudView's,
// centred alike): the guest framebuffer's height (presented width) across
// the band's `units`, its width down the band's 240 rows. The projection is
// left as it is; the scissor is the band inside the shown band, or the
// game's inside it unless the game's covers its whole framebuffer.
[[nodiscard]] inline PicaSplitHudView PlanPicaSplitPageCover(const PicaTargetExtent& extent, uint32_t framebufferWidth,
                                                             uint32_t framebufferHeight, float units, float viewportX,
                                                             float viewportY, float viewportWidth,
                                                             float viewportHeight, uint8_t scissorMode, uint32_t x1,
                                                             uint32_t y1, uint32_t x2, uint32_t y2) noexcept {
    PicaSplitHudView view;
    const PicaCanvas canvas = PlanPicaCanvas(extent, framebufferWidth, framebufferHeight);
    const float height = std::max(static_cast<float>(framebufferHeight), 1.0F);
    // Down: the pages' scale (the canvas's magnified to `units` across);
    // across: the framebuffer's presented width stretched over those
    // `units`, which the canvas already spans.
    const float scaleX = canvas.ScaleX * height / std::max(units, 1.0F);
    const float scaleY = canvas.ScaleY;
    const float middleX = static_cast<float>(extent.Width) * 0.5F;
    const float middleY = static_cast<float>(extent.Height) * 0.5F;
    const auto edgeX = [&](float native) {
        return static_cast<int32_t>(
            std::lround(middleX + (native - static_cast<float>(framebufferWidth) * 0.5F) * scaleX));
    };
    const auto edgeY = [&](float native) {
        return static_cast<int32_t>(std::lround(middleY + (native - height * 0.5F) * scaleY));
    };
    const int32_t vx0 = edgeX(viewportX);
    const int32_t vy0 = edgeY(viewportY);
    view.Viewport = {vx0, vy0, std::max(0, edgeX(viewportX + viewportWidth) - vx0),
                     std::max(0, edgeY(viewportY + viewportHeight) - vy0)};
    const auto [bandBegin, bandEnd] = PicaShownBandY(extent);
    int32_t sx0 = std::max(0, edgeX(0.0F));
    int32_t sy0 = std::max(bandBegin, edgeY(0.0F));
    int32_t sx1 = std::min(static_cast<int32_t>(extent.Width), edgeX(static_cast<float>(framebufferWidth)));
    int32_t sy1 = std::min(bandEnd, edgeY(height));
    const bool wholeFramebuffer = x1 == 0U && y1 == 0U && x2 + 1U >= framebufferWidth && y2 + 1U >= framebufferHeight;
    if (scissorMode == 3U && !wholeFramebuffer) {
        sx0 = std::max(sx0, edgeX(static_cast<float>(x1)));
        sy0 = std::max(sy0, edgeY(static_cast<float>(y1)));
        sx1 = std::min(sx1, x2 >= x1 ? edgeX(static_cast<float>(x2) + 1.0F) : sx0);
        sy1 = std::min(sy1, y2 >= y1 ? edgeY(static_cast<float>(y2) + 1.0F) : sy0);
    }
    view.Scissor = {sx0, sy0, std::max(0, sx1 - sx0), std::max(0, sy1 - sy0)};
    return view;
}

// A deko3d scissor is unsigned: clip a rectangle to the target (an empty
// one stays empty, at the origin).
[[nodiscard]] inline PicaRect ClipPicaRect(const PicaRect& rect, uint32_t width, uint32_t height) noexcept {
    const int64_t x0 = std::clamp<int64_t>(rect.X, 0, width);
    const int64_t y0 = std::clamp<int64_t>(rect.Y, 0, height);
    const int64_t x1 = std::clamp<int64_t>(static_cast<int64_t>(rect.X) + std::max(0, rect.Width), 0, width);
    const int64_t y1 = std::clamp<int64_t>(static_cast<int64_t>(rect.Y) + std::max(0, rect.Height), 0, height);
    if (x1 <= x0 || y1 <= y0) {
        return {};
    }
    return {static_cast<int32_t>(x0), static_cast<int32_t>(y0), static_cast<int32_t>(x1 - x0),
            static_cast<int32_t>(y1 - y0)};
}

// ---- fills (ApplyPicaFill / DecodePicaClearColor of the GL backend) --------

[[nodiscard]] constexpr uint32_t PicaColorBytesPerPixel(uint8_t format) noexcept {
    return format == 0U ? 4U : (format == 1U ? 3U : 2U);
}

[[nodiscard]] constexpr uint32_t PicaDepthBytesPerPixel(uint8_t format) noexcept {
    return format == 0U ? 2U : (format == 2U ? 3U : 4U);
}

[[nodiscard]] constexpr uint32_t PicaFillElementSize(uint16_t control) noexcept {
    return (control & (1U << 9U)) != 0U ? 4U : ((control & (1U << 8U)) != 0U ? 3U : 2U);
}

[[nodiscard]] constexpr uint8_t PicaFillByte(const Renderer3ds::PicaMemoryFillView& fill, uint32_t index) noexcept {
    const uint32_t shift = (index % PicaFillElementSize(fill.Control)) * 8U;
    return static_cast<uint8_t>(fill.Value >> shift);
}

struct PicaFillCoverage {
    bool Color = false;
    bool Depth = false;
};

[[nodiscard]] constexpr PicaFillCoverage PicaFillCovers(const Renderer3ds::PicaMemoryFillView& fill,
                                                        const PicaTargetKey& key) noexcept {
    const uint64_t pixels = static_cast<uint64_t>(key.Width) * key.Height;
    const uint64_t colorEnd = static_cast<uint64_t>(key.ColorAddress) + pixels * PicaColorBytesPerPixel(key.ColorFormat);
    const uint64_t depthEnd = static_cast<uint64_t>(key.DepthAddress) + pixels * PicaDepthBytesPerPixel(key.DepthFormat);
    PicaFillCoverage coverage;
    coverage.Color = fill.StartPhysicalAddress <= key.ColorAddress && fill.EndPhysicalAddress >= colorEnd;
    coverage.Depth = key.DepthAddress != 0U && fill.StartPhysicalAddress <= key.DepthAddress &&
                     fill.EndPhysicalAddress >= depthEnd;
    return coverage;
}

// A guest fill writes an address range. Each cached target owns its own
// attachments, even when several targets use the same guest depth buffer.
template <typename Targets, typename Apply>
uint32_t VisitPicaFillTargets(Targets& targets, const Renderer3ds::PicaMemoryFillView& fill, Apply apply) {
    uint32_t count = 0;
    targets.ForEach([&](const PicaTargetKey& key, auto& target) {
        if (key.Namespace != fill.RenderTargetNamespace) return;
        const auto coverage = PicaFillCovers(fill, key);
        if (coverage.Color || coverage.Depth) {
            apply(key, target, coverage);
            ++count;
        }
    });
    return count;
}

[[nodiscard]] inline float PicaUnorm(uint32_t value, uint32_t maximum) noexcept {
    return static_cast<float>(value) / static_cast<float>(maximum);
}

[[nodiscard]] inline std::array<float, 4> DecodePicaClearColor(const Renderer3ds::PicaMemoryFillView& fill,
                                                               uint8_t format) noexcept {
    const uint8_t b0 = PicaFillByte(fill, 0U);
    const uint8_t b1 = PicaFillByte(fill, 1U);
    const uint8_t b2 = PicaFillByte(fill, 2U);
    const uint8_t b3 = PicaFillByte(fill, 3U);
    if (format == 0U) {
        return {PicaUnorm(b3, 0xFFU), PicaUnorm(b2, 0xFFU), PicaUnorm(b1, 0xFFU), PicaUnorm(b0, 0xFFU)};
    }
    if (format == 1U) {
        return {PicaUnorm(b2, 0xFFU), PicaUnorm(b1, 0xFFU), PicaUnorm(b0, 0xFFU), 1.0F};
    }
    const uint16_t packed = static_cast<uint16_t>(b0 | (b1 << 8U));
    if (format == 2U) {
        return {PicaUnorm((packed >> 11U) & 0x1FU, 0x1FU), PicaUnorm((packed >> 5U) & 0x3FU, 0x3FU),
                PicaUnorm(packed & 0x1FU, 0x1FU), 1.0F};
    }
    if (format == 3U) {
        return {PicaUnorm((packed >> 11U) & 0x1FU, 0x1FU), PicaUnorm((packed >> 6U) & 0x1FU, 0x1FU),
                PicaUnorm((packed >> 1U) & 0x1FU, 0x1FU), static_cast<float>(packed & 1U)};
    }
    return {PicaUnorm((packed >> 12U) & 0xFU, 0xFU), PicaUnorm((packed >> 8U) & 0xFU, 0xFU),
            PicaUnorm((packed >> 4U) & 0xFU, 0xFU), PicaUnorm(packed & 0xFU, 0xFU)};
}

[[nodiscard]] inline std::pair<float, uint8_t> DecodePicaClearDepthStencil(const Renderer3ds::PicaMemoryFillView& fill,
                                                                           uint8_t format) noexcept {
    const uint32_t b0 = PicaFillByte(fill, 0U);
    const uint32_t b1 = PicaFillByte(fill, 1U);
    const uint32_t b2 = PicaFillByte(fill, 2U);
    const uint32_t depth = format == 0U ? b0 | (b1 << 8U) : b0 | (b1 << 8U) | (b2 << 16U);
    return {PicaUnorm(depth, format == 0U ? 0xFFFFU : 0xFFFFFFU),
            format == 3U ? PicaFillByte(fill, 3U) : static_cast<uint8_t>(0U)};
}

// GL backend's DepthFillClearsStencil with GPU lean on (its default): a D24S8
// fill clears the stencil plane; without one nothing reads the stencil, so
// clearing it too (to the decoded 0) makes it a full depth/stencil clear.
[[nodiscard]] constexpr bool PicaDepthFillClearsStencil(uint8_t depthFormat) noexcept {
    (void)depthFormat;
    return true;
}

// ---- display transfer -------------------------------------------------------

struct PicaTransferPlan {
    bool Valid = false;
    const char* Error = nullptr;
    uint32_t OutputWidth = 0;  // native, in source pixels' terms
    uint32_t OutputHeight = 0;
    bool Linear = false;       // a 2:1 box filter the source still holds (scaling 1 or 2)
    uint32_t SourceWidth = 0;  // host pixels read from the target
    uint32_t SourceHeight = 0;
    uint32_t AllocWidth = 0;   // display image
    uint32_t AllocHeight = 0;
    uint32_t ContentWidth = 0; // host pixels written into it
    uint32_t ContentHeight = 0;
    bool Flip = false;         // scanout reads the image upside down
};

// SubmitPicaDisplayTransfer of the GL backend: the extents of the copy into
// the display image (keyed by namespace and output address) and the scanout
// flip. `drawn` is the source target's extent now, `alloc` its allocation
// (below it while dynamic resolution lowers the scale). A source at one
// sample per presented line (SamplingX 0.5) already holds what the game's
// horizontal 2:1 filter makes: that filter becomes a 1:1 copy
// (Oot3d::BuildPicaDisplayTransferPlan's SourceAtPresentedDensity).
[[nodiscard]] inline PicaTransferPlan PlanPicaTransfer(const Renderer3ds::PicaDisplayTransferView& transfer,
                                                       uint32_t sourceNativeWidth, uint32_t sourceNativeHeight,
                                                       const PicaTargetExtent& drawn,
                                                       const PicaTargetExtent& alloc) noexcept {
    PicaTransferPlan plan;
    const auto fail = [&](const char* why) {
        plan.Error = why;
        return plan;
    };
    if (transfer.InputPhysicalAddress == 0U || transfer.OutputPhysicalAddress == 0U || transfer.InputWidth == 0U ||
        transfer.InputHeight == 0U || transfer.OutputWidth == 0U || transfer.OutputHeight == 0U) {
        return fail("PICA display transfer is incomplete");
    }
    const uint32_t scaling = (transfer.Flags >> 24U) & 3U;
    if ((transfer.Flags & 8U) != 0U || (transfer.Flags & 0x10000U) != 0U || scaling > 2U) {
        return fail("PICA display transfer mode is unsupported");
    }
    if (transfer.InputWidth > sourceNativeWidth || transfer.InputHeight > sourceNativeHeight) {
        return fail("PICA display transfer exceeds its source");
    }
    plan.OutputWidth = std::max<uint32_t>(
        1U, static_cast<uint32_t>((static_cast<uint64_t>(transfer.OutputWidth) * sourceNativeWidth +
                                   transfer.InputWidth / 2U) /
                                  transfer.InputWidth));
    plan.OutputHeight = std::max<uint32_t>(
        1U, static_cast<uint32_t>((static_cast<uint64_t>(transfer.OutputHeight) * sourceNativeHeight +
                                   transfer.InputHeight / 2U) /
                                  transfer.InputHeight));
    const uint32_t horizontalSamples = scaling != 0U ? 2U : 1U;
    const uint32_t verticalSamples = scaling == 2U ? 2U : 1U;
    if (static_cast<uint64_t>(plan.OutputWidth) * horizontalSamples > sourceNativeWidth ||
        static_cast<uint64_t>(plan.OutputHeight) * verticalSamples > sourceNativeHeight) {
        return fail("PICA display transfer samples out of bounds");
    }
    const auto scaledY = [&](uint32_t native) {
        return static_cast<uint32_t>(std::lround(static_cast<float>(native) * drawn.ScaleY));
    };
    const uint32_t collapsedH = drawn.SamplingX < 1.0F ? horizontalSamples : 1U;
    plan.Linear = horizontalSamples / collapsedH == 2U || verticalSamples == 2U;
    // Dynamic resolution (gl_pica_dynamic_scale.h): the source may be drawn
    // below its allocation scale. The display image keeps the allocation's
    // extent (never reallocated as the scale moves) and the copy fills its
    // bottom-left part, the content the scanout reads.
    plan.AllocWidth = ScaledExtent(plan.OutputWidth * collapsedH, alloc.ScaleX);
    plan.AllocHeight = std::max<uint32_t>(
        1U, static_cast<uint32_t>(std::lround(static_cast<float>(plan.OutputHeight) * alloc.ScaleY)));
    plan.ContentWidth = std::min(plan.AllocWidth, ScaledExtent(plan.OutputWidth * collapsedH, drawn.ScaleX));
    plan.ContentHeight = std::min(plan.AllocHeight, std::max<uint32_t>(1U, scaledY(plan.OutputHeight)));
    plan.SourceWidth = std::min<uint32_t>(ScaledExtent(plan.OutputWidth * horizontalSamples, drawn.ScaleX), drawn.Width);
    plan.SourceHeight = std::min<uint32_t>(scaledY(plan.OutputHeight * verticalSamples), drawn.Height);
    const bool inputLinear = (transfer.Flags & (1U << 1U)) != 0U;
    const bool dontSwizzle = (transfer.Flags & (1U << 5U)) != 0U;
    plan.Flip = (!inputLinear != (inputLinear != dontSwizzle)) ^ ((transfer.Flags & 1U) != 0U);
    plan.Valid = true;
    return plan;
}

// MM3D's screen effects use a tiled 2x2 downsample and then alternate
// between two pairs of small RGBA8 render targets. These dimensions and
// flags come from the guest command stream. Addresses vary between loads.
[[nodiscard]] constexpr bool PicaEffectTransfer(const Renderer3ds::PicaDisplayTransferView& t) noexcept {
    return !t.Present && t.TextureCopyBytes == 0 && t.Flags == 0x02000020U &&
           ((t.InputWidth == 512 && t.InputHeight == 400 && t.OutputWidth == 256 && t.OutputHeight == 200) ||
            (t.InputWidth == 64 && t.InputHeight == 128 && t.OutputWidth == 32 && t.OutputHeight == 64));
}

[[nodiscard]] constexpr bool PicaEffectTarget(uint32_t width, uint32_t height) noexcept {
    return (width == 32 && height == 64) || (width == 16 && height == 32);
}

[[nodiscard]] constexpr uint32_t PicaEffectTextureHeight(uint32_t height) noexcept {
    // The next draw addresses the 200 packed rows as a 256-row texture.
    return height == 200 ? 256 : height;
}

[[nodiscard]] inline bool PicaEffectTexture(const Renderer3ds::PicaTextureView& t) noexcept {
    return t.NativeFormat == 0 && t.NativeType == 0 && t.MaxMipLevel == 0 && t.CopyReferences.empty() &&
           ((t.Width == 256 && t.Height == 256) || PicaEffectTarget(t.Width, t.Height));
}

struct PicaScanoutPlacement {
    PicaRect Viewport;
    bool CoversWindow = false;
};

// Presentation of a portrait display image on the window (GL scanout): the
// transposed logical extent, widened like its target, fitted and centred;
// `cover` (split screen's fill=zoom) scales it to cover the window instead,
// cropping what is past it (the caller's scissor). `allocScale` is the
// source target's allocation scale.
[[nodiscard]] inline PicaScanoutPlacement PlanPicaScanout(uint32_t outputWidth, uint32_t outputHeight,
                                                          uint32_t displayAllocHeight, float allocScale,
                                                          uint32_t windowWidth, uint32_t windowHeight,
                                                          bool cover = false, bool stretch = false) noexcept {
    if (stretch) {
        return {{0, 0, static_cast<int>(windowWidth), static_cast<int>(windowHeight)}, true};
    }
    PicaScanoutPlacement placement;
    const float presentedWidth = static_cast<float>(outputHeight) * static_cast<float>(displayAllocHeight) /
                                 (static_cast<float>(outputHeight) * allocScale);
    const float presentedHeight = static_cast<float>(outputWidth);
    const float widthScale = static_cast<float>(windowWidth) / presentedWidth;
    const float heightScale = static_cast<float>(windowHeight) / presentedHeight;
    const float scale = cover ? std::max(widthScale, heightScale) : std::min(widthScale, heightScale);
    int width = std::max(1, static_cast<int>(std::lround(presentedWidth * scale)));
    int height = std::max(1, static_cast<int>(std::lround(presentedHeight * scale)));
    const int ww = static_cast<int>(windowWidth);
    const int wh = static_cast<int>(windowHeight);
    if (std::abs(width - ww) <= 2) {
        width = ww;
    }
    if (std::abs(height - wh) <= 2) {
        height = wh;
    }
    placement.Viewport = {(ww - width) / 2, (wh - height) / 2, width, height};
    placement.CoversWindow = placement.Viewport.X <= 0 && placement.Viewport.Y <= 0 &&
                             placement.Viewport.X + width >= ww && placement.Viewport.Y + height >= wh;
    return placement;
}

} // namespace Fast::Deko3d
