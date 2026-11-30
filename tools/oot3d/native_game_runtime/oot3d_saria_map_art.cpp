// SPDX-License-Identifier: GPL-2.0-or-later
// SariaUI's pause-map artwork (oot3d_saria_map_art.h), host side.
#include "oot3d_saria_map_art.h"

#include "oot3d_tunic_colors.h"

#include <bit>
#include <thread>

namespace Oot3dNativeGame::SariaMapArt {

using SariaPause::kScale;

Color Etc1a4Texel(std::span<const U32> words, unsigned textureWidth, unsigned x, unsigned y) {
  const std::size_t at =
      (std::size_t(y / 8U) * (textureWidth / 8U) + x / 8U) * 64U + ((y % 8U) / 4U * 2U + (x % 8U) / 4U) * 16U;
  if (at / 4U + 4U > words.size()) return {};
  const auto word64 = [&](std::size_t byte) {
    return std::uint64_t(words[byte / 4U]) | std::uint64_t(words[byte / 4U + 1U]) << 32U;
  };
  const auto rgb = DecodeEtc1Block(word64(at + 8U))[4U * (x % 4U) + y % 4U];
  return {float(rgb[0]), float(rgb[1]), float(rgb[2]),
          float(((word64(at) >> (4U * (4U * (x % 4U) + y % 4U))) & 15U) * 17U)};
}

std::vector<Color> DecodeEtc1a4(std::span<const U32> words, unsigned textureWidth, unsigned left, unsigned top,
                                unsigned width, unsigned height) {
  std::vector<Color> out(std::size_t(width) * height);
  for (unsigned y = 0; y < height; ++y)
    for (unsigned x = 0; x < width; ++x) out[y * width + x] = Etc1a4Texel(words, textureWidth, left + x, top + y);
  return out;
}

void Paper::Set(std::vector<Color> image, unsigned w, unsigned h) {
  Original = std::move(image), Width = w, Height = h;
  Soft.assign(std::size_t(w) * h, Color{});
  // Separate the broad parchment colour from the fine grid and texture, so
  // overlapping papers share one fine layer and never double the ink.
  std::vector<Color> sum(std::size_t(w + 1U) * (h + 1U));
  for (unsigned y = 0; y < h; ++y)
    for (unsigned x = 0; x < w; ++x)
      for (unsigned c = 0; c < 4U; ++c)
        sum[(y + 1U) * (w + 1U) + x + 1U][c] = Original[y * w + x][c] + sum[y * (w + 1U) + x + 1U][c] +
                                               sum[(y + 1U) * (w + 1U) + x][c] - sum[y * (w + 1U) + x][c];
  constexpr unsigned radius = 12U;
  for (unsigned y = 0; y < h; ++y)
    for (unsigned x = 0; x < w; ++x) {
      const unsigned l = x > radius ? x - radius : 0U, t = y > radius ? y - radius : 0U;
      const unsigned r = std::min(x + radius + 1U, w), b = std::min(y + radius + 1U, h);
      for (unsigned c = 0; c < 4U; ++c)
        Soft[y * w + x][c] = (sum[b * (w + 1U) + r][c] - sum[t * (w + 1U) + r][c] - sum[b * (w + 1U) + l][c] +
                              sum[t * (w + 1U) + l][c]) /
                             float((r - l) * (b - t));
    }
  // Extend from an interior grid line (the lowest residual profile), not
  // the baked dark rim.
  const auto edge = [&](bool horizontal, bool far) {
    const unsigned n = horizontal ? w : h, across = horizontal ? h : w;
    const unsigned first = far ? n - std::min(32U, n / 3U) : 4U, last = far ? n - 5U : std::min(32U, n / 3U);
    float best = 1e9F;
    unsigned at = first;
    for (unsigned k = first; k <= last; ++k) {
      float score = 0.0F;
      for (unsigned t = across / 4U; t < across * 3U / 4U; ++t) {
        const unsigned index = horizontal ? t * w + k : k * w + t;
        for (unsigned c = 0; c < 3U; ++c) score += Original[index][c] - Soft[index][c];
      }
      if (score < best) best = score, at = k;
    }
    return float(at);
  };
  Grid = {edge(true, false), edge(false, false), edge(true, true), edge(false, true)};
}

namespace {

// world_map.h PreparedPaper: the separable paper coordinates, edge depths
// and mirrored fine coordinates, once per column and row.
struct PreparedPaper {
  struct Axis {
    AxisSample Sample;
    float Depth;
    bool Inside;
  };
  std::vector<std::array<Axis, kWidth>> Columns;
  std::vector<std::array<Axis, kHeight>> Rows;
  std::array<AxisSample, kWidth> FineX{};
  std::array<AxisSample, kHeight> FineY{};
  PreparedPaper(const Paper &paper, std::span<const Rect> pieces, Rect bounds)
      : Columns(pieces.size()), Rows(pieces.size()) {
    for (unsigned i = 0; i < pieces.size(); ++i) {
      const auto &b = pieces[i];
      const auto prepare = [&](auto &axis, auto &fine, float lo, float hi, float first, float last, unsigned size,
                               float gridLo, float gridHi) {
        for (unsigned k = 0; k < axis.size(); ++k) {
          const float p = std::lerp(lo, hi, (float(k) + 0.5F) / float(axis.size()));
          const float uv = (p - first) / (last - first) * float(size - 1U);
          axis[k] = {AxisSample::Make(uv, size), std::min(p - first, last - p), p >= first && p <= last};
          if (i == 0U) fine[k] = AxisSample::Make(gridLo + Mirror(uv - gridLo, gridHi - gridLo), size);
        }
      };
      prepare(Columns[i], FineX, bounds.Left, bounds.Right, b.Left, b.Right, paper.Width, paper.Grid.Left,
              paper.Grid.Right);
      prepare(Rows[i], FineY, bounds.Top, bounds.Bottom, b.Top, b.Bottom, paper.Height, paper.Grid.Top,
              paper.Grid.Bottom);
    }
  }
  Color At(const Paper &paper, unsigned x, unsigned y, float blend) const {
    Color color{};
    float weights = 0.0F, alpha = 0.0F;
    for (unsigned i = 0; i < Columns.size(); ++i) {
      const auto &cx = Columns[i][x];
      const auto &cy = Rows[i][y];
      if (!cx.Inside || !cy.Inside) continue;
      const auto broad = SamplePrepared(paper.Soft, paper.Width, cx.Sample, cy.Sample);
      const auto native = SamplePrepared(paper.Original, paper.Width, cx.Sample, cy.Sample);
      const float depth = std::min(cx.Depth, cy.Depth);
      const float t = blend > 0.0F ? std::clamp(depth / blend, 0.0F, 1.0F) : 1.0F;
      const float weight = std::max(0.00001F, t * t * (3.0F - 2.0F * t)) * native[3];
      for (unsigned c = 0; c < 3U; ++c) color[c] += weight * broad[c];
      weights += weight, alpha = std::max(alpha, native[3]);
    }
    if (weights <= 0.0F) return {};
    const auto fine = SamplePrepared(paper.Original, paper.Width, FineX[x], FineY[y]);
    const auto broad = SamplePrepared(paper.Soft, paper.Width, FineX[x], FineY[y]);
    for (unsigned c = 0; c < 3U; ++c) color[c] = std::clamp(color[c] / weights + fine[c] - broad[c], 0.0F, 255.0F);
    color[3] = alpha;
    return color;
  }
};

// Rows split over `workers` threads; each draws disjoint output rows.
template <class Draw> void ComposeRows(unsigned workers, const Draw &draw) {
  workers = std::clamp(workers, 1U, 16U);
  std::vector<std::thread> threads;
  for (unsigned i = 1; i < workers; ++i)
    threads.emplace_back([&, i] { draw(kHeight * i / workers, kHeight * (i + 1U) / workers); });
  draw(0U, kHeight / workers);
  for (auto &thread : threads) thread.join();
}

// world_map.h TopFade: page units.
float PageTopFade(float y, float top, const SariaPause::MapTopFade &fade) {
  return TopFadeOpacity(y * kScale, top * kScale, fade);
}

// world_map.h EdgeShadow: the blurred alpha of the retained map, padded so
// the shadow reaches past the atlas' edges.
struct EdgeShadow {
  static constexpr unsigned kPadding = 48U, kW = kMapWidth + 2U * kPadding, kH = kMapHeight + 2U * kPadding;
  std::vector<float> Values;
  void Build(const std::vector<Color> &map, Crop crop, float width) {
    Values.clear();
    if (!std::isfinite(width) || width <= 0.0F || map.size() != kMapWidth * kMapHeight) return;
    width = std::min(width, float(kPadding));
    const int radius = int(std::ceil(width));
    const float sigma = std::max(width / 3.0F, 0.35F);
    std::vector<float> kernel(std::size_t(2 * radius + 1));
    float total = 0.0F;
    for (int i = -radius; i <= radius; ++i) total += kernel[i + radius] = std::exp(-0.5F * float(i * i) / (sigma * sigma));
    for (auto &weight : kernel) weight /= total;
    std::vector<float> source(kW * kH), horizontal(kW * kH);
    Values.resize(kW * kH);
    for (int y = crop.Top; y < crop.Bottom; ++y)
      for (int x = crop.Left; x < crop.Right; ++x)
        source[(y + int(kPadding)) * kW + x + kPadding] = map[y * kMapWidth + x][3] / 255.0F;
    for (unsigned y = 0; y < kH; ++y)
      for (unsigned x = 0; x < kW; ++x) {
        float value = 0.0F;
        for (int i = -radius; i <= radius; ++i)
          if (int(x) + i >= 0 && int(x) + i < int(kW)) value += source[y * kW + x + i] * kernel[i + radius];
        horizontal[y * kW + x] = value;
      }
    for (unsigned y = 0; y < kH; ++y)
      for (unsigned x = 0; x < kW; ++x) {
        float value = 0.0F;
        for (int i = -radius; i <= radius; ++i)
          if (int(y) + i >= 0 && int(y) + i < int(kH)) value += horizontal[(y + i) * kW + x] * kernel[i + radius];
        Values[y * kW + x] = value;
      }
  }
  float At(float x, float y) const {
    x += float(kPadding), y += float(kPadding);
    if (Values.empty() || x < 0.0F || y < 0.0F || x >= float(kW - 1U) || y >= float(kH - 1U)) return 0.0F;
    const unsigned ix = unsigned(x), iy = unsigned(y);
    return std::lerp(std::lerp(Values[iy * kW + ix], Values[iy * kW + ix + 1U], x - float(ix)),
                     std::lerp(Values[(iy + 1U) * kW + ix], Values[(iy + 1U) * kW + ix + 1U], x - float(ix)),
                     y - float(iy));
  }
};

} // namespace

Pixels Compose(const Paper &paper, std::span<const Rect> pieces, float blend, Rect bounds, unsigned workers) {
  const PreparedPaper prepared(paper, pieces, bounds);
  Pixels out(std::size_t(kWidth) * kHeight);
  ComposeRows(workers, [&](unsigned first, unsigned last) {
    for (unsigned y = first; y < last; ++y)
      for (unsigned x = 0; x < kWidth; ++x) out[TiledOffset(x, kHeight - 1U - y)] = Pack(prepared.At(paper, x, y, blend));
  });
  return out;
}

DungeonRecipe::DungeonRecipe(const SariaPause::Layout &layout, Rect raw) {
  const auto add = [&](const SariaPause::Pose &pose) {
    const auto a = SariaPause::Move(raw.Left, raw.Top, SariaPause::DungeonMap, pose);
    const auto b = SariaPause::Move(raw.Right, raw.Bottom, SariaPause::DungeonMap, pose);
    Boxes[Count++] = {a[0], a[1], b[0], b[1]};
  };
  add(layout.Parts[SariaPause::DungeonMap]);
  for (const auto &extra : layout.DungeonParchments)
    if (extra.Enabled && SariaPause::Valid(extra.Place)) add(extra.Place);
  for (unsigned i = 0; i < Count; ++i)
    Key[4U * i] = Boxes[i].Left, Key[4U * i + 1U] = Boxes[i].Top, Key[4U * i + 2U] = Boxes[i].Right,
             Key[4U * i + 3U] = Boxes[i].Bottom;
  Key[16] = std::isfinite(layout.ParchmentBlend) ? std::clamp(layout.ParchmentBlend, 0.0F, 80.0F) : 18.0F;
}
Rect DungeonRecipe::Bounds() const {
  auto b = Union({Boxes.data(), Count});
  return {b.Left - 1.0F, b.Top - 1.0F, b.Right + 1.0F, b.Bottom + 1.0F};
}
Pixels DungeonRecipe::Render(const Paper &paper, unsigned workers) const {
  return Compose(paper, {Boxes.data(), Count}, Key[16] / kScale, Bounds(), workers);
}

std::vector<Rect> WorldPieces(const SariaPause::Layout &layout) {
  std::vector<Rect> out;
  for (const auto &stack : layout.WorldParchments) {
    if (!stack.Enabled || !SariaPause::Valid(stack.Place) || !std::isfinite(stack.Spacing)) continue;
    for (unsigned i = 0; i < 2U; ++i) {
      auto p = stack.Place;
      p.Y += (i ? 1.0F : -1.0F) * std::clamp(stack.Spacing, 0.0F, 240.0F) * p.Scale * 0.5F;
      const auto a = SariaPause::Move(56.0F, 32.0F, SariaPause::DungeonMap, p);
      const auto b = SariaPause::Move(264.0F, 208.0F, SariaPause::DungeonMap, p);
      out.push_back({a[0], a[1], b[0], b[1]});
    }
  }
  return out;
}

std::array<float, 3> TimeTint(std::uint16_t time) {
  // MM3D's nine world-map clock intervals (005967c4), gentler multipliers.
  constexpr std::array<std::array<float, 3>, 4> colors{
      {{1.0F, 0.90F, 0.82F}, {1.0F, 1.0F, 1.0F}, {1.0F, 0.82F, 0.72F}, {0.50F, 0.56F, 0.72F}}};
  struct Interval {
    unsigned End, From, To;
  };
  constexpr std::array<Interval, 9> intervals{{{0x2AAA, 3, 3},
                                               {0x3555, 3, 0},
                                               {0x4000, 0, 0},
                                               {0x5555, 0, 1},
                                               {0xAAAA, 1, 1},
                                               {0xB555, 1, 2},
                                               {0xC000, 2, 2},
                                               {0xCAAA, 2, 3},
                                               {0x10000, 3, 3}}};
  unsigned start = 0U;
  for (const auto &interval : intervals) {
    if (time < interval.End) {
      const float t = float(time - start) / float(interval.End - start);
      std::array<float, 3> result{};
      for (unsigned c = 0; c < 3U; ++c) result[c] = std::lerp(colors[interval.From][c], colors[interval.To][c], t);
      return result;
    }
    start = interval.End;
  }
  return {1.0F, 1.0F, 1.0F};
}

float TopFadeOpacity(float y, float top, const SariaPause::MapTopFade &fade) {
  if (!fade.Enabled || !std::isfinite(y + top + fade.Opacity + fade.Height + fade.Y + fade.Softness) ||
      fade.Height <= 0.0F)
    return 0.0F;
  const float t = std::clamp((y - top - fade.Y) / fade.Height, 0.0F, 1.0F);
  return std::clamp(fade.Opacity, 0.0F, 1.0F) * std::pow(1.0F - t * t * (3.0F - 2.0F * t), std::clamp(fade.Softness, 0.2F, 4.0F));
}

void LightingCache::Row(unsigned y, float shade, const std::array<float, 3> &color) {
  for (unsigned c = 0; c < 3U; ++c) {
    const float target = std::isfinite(color[c]) ? std::clamp(color[c], 0.0F, 1.0F) : 0.0F;
    Additive[y][c] = 255.0F * target * shade;
  }
}
Pixels LightingCache::Apply(const std::array<float, 3> &tint) const {
  Pixels result(std::size_t(kWidth) * kHeight);
  for (unsigned y = 0; y < kHeight; ++y)
    for (unsigned x = 0; x < kWidth; ++x) {
      auto color = Base[y * kWidth + x];
      for (unsigned c = 0; c < 3U; ++c) color[c] = color[c] * tint[c] + Additive[y][c];
      result[TiledOffset(x, kHeight - 1U - y)] = Pack(color);
    }
  return result;
}

const Outline &DefaultOutline() {
  static const Outline outline{
      {{141.70213317871094F, 204.8936309814453F},  {177.87234497070312F, 188.93617248535156F},
       {200.00001525878906F, 171.0638427734375F},  {222.97872924804688F, 157.87234497070312F},
       {241.70213317871094F, 148.51065063476562F}, {258.7234191894531F, 150.2127685546875F},
       {277.02130126953125F, 146.3829803466797F},  {291.9149169921875F, 136.5957489013672F},
       {304.2553405761719F, 128.08511352539062F},  {310.2127685546875F, 114.46808624267578F},
       {312.7659606933594F, 93.19149017333984F},   {316.17022705078125F, 71.27659606933594F},
       {317.8723449707031F, 47.87234115600586F},   {312.7659606933594F, 38.93617248535156F},
       {308.5106506347656F, 27.87234115600586F},   {288.5106506347656F, 24.04255485534668F},
       {265.8536682128906F, 7.804878234863281F},   {242.43902587890625F, 3.4146342277526855F},
       {217.07318115234375F, 2.4390244483947754F}, {168.78048706054688F, 7.804878234863281F},
       {133.1707305908203F, 19.512195587158203F},  {117.87234497070312F, 23.617021560668945F},
       {102.1276626586914F, 20.63829803466797F},   {65.95745086669922F, 21.063831329345703F},
       {35.319149017333984F, 22.340425491333008F}, {14.042553901672363F, 23.617021560668945F},
       {4.509803771972656F, 34.90196228027344F},   {5.490196228027344F, 54.90196228027344F},
       {19.45945930480957F, 105.9459457397461F},   {3.2432432174682617F, 124.86486053466797F},
       {2.702702760696411F, 174.05404663085938F},  {55.67567443847656F, 194.05404663085938F}},
      15.699999809265137F,
      62.79999923706055F};
  return outline;
}

bool Inside(const std::vector<Point> &p, float x, float y) {
  bool inside = false;
  for (std::size_t i = 0, j = p.size() - 1U; i < p.size(); j = i++) {
    const auto a = p[i], b = p[j];
    if ((a.Y > y) != (b.Y > y) && x < (b.X - a.X) * (y - a.Y) / (b.Y - a.Y) + a.X) inside = !inside;
  }
  return inside;
}

std::vector<Point> Boundary(const Outline &o) {
  if (o.Rounding <= 0.0F || !std::isfinite(o.Rounding)) return o.Points;
  std::vector<Point> points, out;
  for (const auto p : o.Points)
    if (points.empty() || std::hypot(p.X - points.back().X, p.Y - points.back().Y) > 0.0001F) points.push_back(p);
  if (points.size() > 1U && std::hypot(points.front().X - points.back().X, points.front().Y - points.back().Y) < 0.0001F)
    points.pop_back();
  if (points.size() < 3U) return points;
  for (std::size_t i = 0; i < points.size(); ++i) {
    const auto a = points[(i + points.size() - 1U) % points.size()], b = points[i], c = points[(i + 1U) % points.size()];
    const float incoming = std::hypot(a.X - b.X, a.Y - b.Y), outgoing = std::hypot(c.X - b.X, c.Y - b.Y);
    const float trim = std::min({o.Rounding, incoming * 0.5F, outgoing * 0.5F});
    const Point start{b.X + (a.X - b.X) * trim / incoming, b.Y + (a.Y - b.Y) * trim / incoming};
    const Point end{b.X + (c.X - b.X) * trim / outgoing, b.Y + (c.Y - b.Y) * trim / outgoing};
    const unsigned steps = std::clamp(unsigned(std::ceil(std::sqrt(trim) * 2.0F)), 2U, 16U);
    for (unsigned j = 0; j <= steps; ++j) {
      const float t = float(j) / float(steps), u = 1.0F - t;
      out.push_back({u * u * start.X + 2.0F * u * t * b.X + t * t * end.X, u * u * start.Y + 2.0F * u * t * b.Y + t * t * end.Y});
    }
  }
  return out;
}

float Alpha(const std::vector<Point> &boundary, float feather, float x, float y) {
  if (!Inside(boundary, x, y)) return 0.0F;
  if (feather <= 0.0F) return 1.0F;
  float distance = 1e9F;
  for (std::size_t i = 0; i < boundary.size(); ++i) {
    const auto a = boundary[i], b = boundary[(i + 1U) % boundary.size()];
    const float dx = b.X - a.X, dy = b.Y - a.Y, length = dx * dx + dy * dy;
    const float t = length > 0.0F ? std::clamp(((x - a.X) * dx + (y - a.Y) * dy) / length, 0.0F, 1.0F) : 0.0F;
    const float rx = x - a.X - t * dx, ry = y - a.Y - t * dy;
    distance = std::min(distance, rx * rx + ry * ry);
  }
  const float t = std::clamp(std::sqrt(distance) / feather, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

void OutlineRow::Prepare(const std::vector<Point> &points, float width, float y) {
  mCrossings.clear(), mNearby.clear(), mFeather = width;
  for (std::size_t i = 0; i < points.size(); ++i) {
    const auto a = points[i], b = points[(i + 1U) % points.size()];
    // Inside's ray from b toward a, the boundary included.
    if ((b.Y > y) != (a.Y > y)) mCrossings.push_back((a.X - b.X) * (y - b.Y) / (a.Y - b.Y) + b.X);
    if (width <= 0.0F || y < std::min(a.Y, b.Y) - width || y > std::max(a.Y, b.Y) + width) continue;
    const float dx = b.X - a.X, dy = b.Y - a.Y;
    mNearby.push_back({a.X, y - a.Y, dx, dy, dx * dx + dy * dy, std::min(a.X, b.X) - width, std::max(a.X, b.X) + width});
  }
  std::sort(mCrossings.begin(), mCrossings.end());
}
float OutlineRow::At(float x) const {
  const auto after = std::upper_bound(mCrossings.begin(), mCrossings.end(), x);
  if ((mCrossings.end() - after) % 2 == 0) return 0.0F;
  if (mFeather <= 0.0F) return 1.0F;
  float distance = mFeather * mFeather;
  for (const auto &e : mNearby) {
    if (x < e.Left || x > e.Right) continue;
    const float ax = x - e.X, ay = e.DyFromStart;
    const float t = e.Length > 0.0F ? std::clamp((ax * e.Dx + ay * e.Dy) / e.Length, 0.0F, 1.0F) : 0.0F;
    const float rx = ax - t * e.Dx, ry = ay - t * e.Dy;
    distance = std::min(distance, rx * rx + ry * ry);
  }
  const float t = std::clamp(std::sqrt(distance) / mFeather, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

WorldArtwork::WorldArtwork(const SariaPause::Layout &layout, std::vector<Rect> pieces, Rect map, Crop crop,
                           bool reflected, std::array<float, 3> base)
    : Map(map), MapCrop(crop), Reflected(reflected), MapBase(base), Pieces(std::move(pieces)) {
  ShadowOpacity = std::isfinite(layout.WorldMapShadowOpacity) ? std::clamp(layout.WorldMapShadowOpacity, 0.0F, 1.0F) : 0.0F;
  ShadowWidth = std::isfinite(layout.WorldMapShadowWidth) ? std::clamp(layout.WorldMapShadowWidth, 0.0F, 48.0F) : 0.0F;
  ShadowEnabled = ShadowOpacity > 0.0F && ShadowWidth > 0.0F;
  TopFade = layout.WorldMapTopFade;
  Blend = std::isfinite(layout.WorldParchmentBlend) ? std::clamp(layout.WorldParchmentBlend, 0.0F, 80.0F) : 18.0F;
  Brightness = MapBrightness(layout.WorldParchmentDarkness);
  Key = {Map.Left,          Map.Top,           Map.Right,     Map.Bottom, float(crop.Left), float(crop.Top),
         float(crop.Right), float(crop.Bottom), float(reflected), Blend,   Brightness,       MapBase[0],
         MapBase[1],        MapBase[2],        ShadowOpacity, ShadowWidth};
  Key.insert(Key.end(), {float(TopFade.Enabled), TopFade.Opacity, TopFade.Height, TopFade.Y, TopFade.Softness});
  Key.insert(Key.end(), TopFade.Color.begin(), TopFade.Color.end());
  for (const auto &p : Pieces) Key.insert(Key.end(), {p.Left, p.Top, p.Right, p.Bottom});
  Bounds = Map;
  if (ShadowEnabled) {
    const float dx = ShadowWidth * (Map.Right - Map.Left) / float(crop.Right - crop.Left);
    const float dy = ShadowWidth * (Map.Bottom - Map.Top) / float(crop.Bottom - crop.Top);
    Bounds = {Map.Left - dx, Map.Top - dy, Map.Right + dx, Map.Bottom + dy};
  }
  for (const auto &p : Pieces) {
    Bounds.Left = std::min(Bounds.Left, p.Left), Bounds.Top = std::min(Bounds.Top, p.Top);
    Bounds.Right = std::max(Bounds.Right, p.Right), Bounds.Bottom = std::max(Bounds.Bottom, p.Bottom);
  }
  // The fade starts at the paper itself, not the outline's shadow.
  FadeTop = Map.Top;
  if (!Pieces.empty()) {
    FadeTop = Pieces.front().Top;
    for (const auto &p : Pieces) FadeTop = std::min(FadeTop, p.Top);
  }
  Bounds = {Bounds.Left - 1.0F, Bounds.Top - 1.0F, Bounds.Right + 1.0F, Bounds.Bottom + 1.0F};
}

LightingCache WorldArtwork::Compose(const Paper &paper, const std::vector<Color> &map320x240, const Outline *outline,
                                    unsigned workers) const {
  LightingCache lighting;
  if (map320x240.size() != kMapWidth * kMapHeight) return lighting;
  auto masked = map320x240;
  if (outline) {
    const auto boundary = Boundary(*outline);
    OutlineRow row;
    for (unsigned y = 0; y < kMapHeight; ++y) {
      row.Prepare(boundary, outline->Feather, float(y) + 0.5F);
      for (unsigned x = 0; x < kMapWidth; ++x) masked[y * kMapWidth + x][3] *= row.At(float(x) + 0.5F);
    }
  }
  EdgeShadow shadow;
  if (ShadowEnabled) shadow.Build(masked, MapCrop, ShadowWidth);
  lighting.Reset();
  const bool hasPaper = !Pieces.empty() && paper.Width > 0U && paper.Height > 0U;
  const PreparedPaper prepared(paper, hasPaper ? std::span<const Rect>(Pieces) : std::span<const Rect>{}, Bounds);
  ComposeRows(workers, [&](unsigned first, unsigned last) {
    for (unsigned y = first; y < last; ++y) {
      const float py = std::lerp(Bounds.Top, Bounds.Bottom, (float(y) + 0.5F) / float(kHeight));
      const float shade = PageTopFade(py, FadeTop, TopFade);
      lighting.Row(y, shade, this->TopFade.Color);
      for (unsigned x = 0; x < kWidth; ++x) {
        const float px = std::lerp(Bounds.Left, Bounds.Right, (float(x) + 0.5F) / float(kWidth));
        const float mapX = (px - Map.Left) / (Map.Right - Map.Left);
        const float sx = std::lerp(float(MapCrop.Left), float(MapCrop.Right), Reflected ? 1.0F - mapX : mapX) - 0.5F;
        const float sy = std::lerp(float(MapCrop.Top), float(MapCrop.Bottom), (py - Map.Top) / (Map.Bottom - Map.Top)) - 0.5F;
        Color fg{};
        if (px >= Map.Left && px <= Map.Right && py >= Map.Top && py <= Map.Bottom) {
          fg = Sample(masked, kMapWidth, kMapHeight, sx, sy);
          for (unsigned c = 0; c < 3U; ++c) fg[c] *= MapBase[c];
        }
        // Opaque map art covers the papers and shadow: skip them.
        Color color = fg;
        if (fg[3] < 255.0F) {
          color = hasPaper ? prepared.At(paper, x, y, Blend / kScale) : Color{};
          for (unsigned c = 0; c < 3U; ++c) color[c] *= Brightness;
          if (ShadowEnabled) color = Over({0.0F, 0.0F, 0.0F, 255.0F * ShadowOpacity * shadow.At(sx, sy)}, color);
          color = Over(fg, color);
        }
        lighting.Store(x, y, color, shade);
      }
    }
  });
  return lighting;
}

LightingCache ComposeClouds(std::span<const CloudQuad> quads, const std::vector<Color> &atlas256x256, Crop crop,
                            bool reflected, float mapTop, float mapBottom, float fadeTop,
                            const SariaPause::MapTopFade &fade, float brightness, const Outline *outline,
                            unsigned workers) {
  LightingCache lighting;
  if (atlas256x256.size() != 256U * 256U) return lighting;
  std::vector<Color> raster(std::size_t(kWidth) * kHeight);
  lighting.Reset();
  const auto boundary = outline ? Boundary(*outline) : std::vector<Point>{};
  ComposeRows(workers, [&](unsigned first, unsigned last) {
    for (const auto &q : quads) {
      const float left = q.P[0], right = q.P[3], top = q.P[1], bottom = q.P[7];
      if (right <= left || bottom <= top) continue;
      // The sprites are packed edge to edge: keep bilinear taps inside this
      // one, flipped UVs included.
      const auto texels = [&](unsigned axis) {
        const auto coord = [&](unsigned v) {
          const float uv = q.Uv[2U * v + axis];
          return (axis == 0U ? uv : 1.0F - uv) * 256.0F;
        };
        const auto [lo, hi] = std::minmax({coord(0), coord(1), coord(2), coord(3)});
        return std::array{std::min(lo, (lo + hi) * 0.5F - 0.5F), std::max(hi - 1.0F, (lo + hi) * 0.5F - 0.5F)};
      };
      const auto u = texels(0), v = texels(1);
      const int x0 = int(std::clamp(std::floor(left * float(kWidth)), 0.0F, float(kWidth)));
      const int x1 = int(std::clamp(std::ceil(right * float(kWidth)), 0.0F, float(kWidth)));
      const int y0 = int(std::clamp(std::floor(top * float(kHeight)), 0.0F, float(kHeight)));
      const int y1 = int(std::clamp(std::ceil(bottom * float(kHeight)), 0.0F, float(kHeight)));
      for (int y = std::max(y0, int(first)); y < std::min(y1, int(last)); ++y)
        for (int x = x0; x < x1; ++x) {
          const float tx = ((float(x) + 0.5F) / float(kWidth) - left) / (right - left);
          const float ty = ((float(y) + 0.5F) / float(kHeight) - top) / (bottom - top);
          if (tx < 0.0F || tx > 1.0F || ty < 0.0F || ty > 1.0F) continue;
          const auto interpolate = [&](const auto &a, unsigned stride, unsigned c) {
            return std::lerp(std::lerp(a[c], a[stride + c], tx), std::lerp(a[2U * stride + c], a[3U * stride + c], tx), ty);
          };
          auto pixel = Sample(atlas256x256, 256U, 256U, std::clamp(interpolate(q.Uv, 2U, 0U) * 256.0F - 0.5F, u[0], u[1]),
                              std::clamp((1.0F - interpolate(q.Uv, 2U, 1U)) * 256.0F - 0.5F, v[0], v[1]));
          for (unsigned c = 0; c < 4U; ++c) pixel[c] *= interpolate(q.Rgba, 4U, c);
          raster[y * kWidth + x] = Over(pixel, raster[y * kWidth + x]);
        }
    }
    OutlineRow row;
    for (unsigned y = first; y < last; ++y) {
      if (outline)
        row.Prepare(boundary, outline->Feather,
                    std::lerp(float(crop.Top), float(crop.Bottom), (float(y) + 0.5F) / float(kHeight)));
      const float shade = PageTopFade(std::lerp(mapTop, mapBottom, (float(y) + 0.5F) / float(kHeight)), fadeTop, fade);
      lighting.Row(y, shade, fade.Color);
      for (unsigned x = 0; x < kWidth; ++x) {
        auto color = raster[y * kWidth + x];
        if (color[3] > 0.0F && outline) {
          const float t = (float(x) + 0.5F) / float(kWidth);
          color[3] *= row.At(std::lerp(float(crop.Left), float(crop.Right), reflected ? 1.0F - t : t));
        }
        for (unsigned c = 0; c < 3U; ++c) color[c] *= brightness;
        lighting.Store(x, y, color, shade);
      }
    }
  });
  return lighting;
}

std::vector<U32> MapPartsWords(std::span<const std::uint8_t> b) {
  constexpr std::size_t kHeader = 72U, kBytes = 512U * 256U;
  const auto le32 = [&](std::size_t at) {
    return U32(b[at]) | U32(b[at + 1U]) << 8U | U32(b[at + 2U]) << 16U | U32(b[at + 3U]) << 24U;
  };
  if (b.size() != kHeader + kBytes || le32(0U) != 0x62787463U || le32(4U) != b.size() || le32(8U) != 1U ||
      le32(20U) != kHeader || le32(44U) != (512U | (256U << 16U)) || le32(48U) != 0x675BU)
    return {};
  std::vector<U32> words(kBytes / 4U);
  for (std::size_t i = 0; i < words.size(); ++i) words[i] = le32(kHeader + 4U * i);
  return words;
}

bool SameTiles(std::span<const U32> a, std::span<const U32> b, Crop region) {
  // ETC1A4: 64 8x8 tiles a row, 16 words each.
  constexpr std::size_t kWords = 512U * 256U / 4U;
  if (a.size() != kWords || b.size() != kWords || region.Left < 0 || region.Top < 0 || region.Right > 512 ||
      region.Bottom > 256)
    return false;
  for (int ty = region.Top / 8; ty < (region.Bottom + 7) / 8; ++ty)
    for (int tx = region.Left / 8; tx < (region.Right + 7) / 8; ++tx) {
      const std::size_t at = (std::size_t(ty) * 64U + std::size_t(tx)) * 16U;
      if (!std::equal(a.begin() + at, a.begin() + at + 16U, b.begin() + at)) return false;
    }
  return true;
}

std::vector<float> DungeonKey(const DungeonRecipe &recipe, Crop crop) {
  std::vector<float> key(recipe.Key.begin(), recipe.Key.end());
  key.insert(key.end(), {float(crop.Left), float(crop.Top), float(crop.Right), float(crop.Bottom)});
  return key;
}

WarmArt MakeWarmArt(const SariaPause::Layout &layout, std::vector<U32> parts, std::vector<U32> map) {
  WarmArt warm;
  warm.Parts = std::move(parts), warm.Map = std::move(map);
  warm.Outline = layout.WorldMapOutline;
  constexpr std::size_t kWords = 512U * 256U / 4U;
  if (warm.Parts.size() != kWords) return warm;
  const auto w = unsigned(kPaperRegion.Right - kPaperRegion.Left), h = unsigned(kPaperRegion.Bottom - kPaperRegion.Top);
  Paper paper;
  paper.Set(DecodeEtc1a4(warm.Parts, 512U, unsigned(kPaperRegion.Left), unsigned(kPaperRegion.Top), w, h), w, h);
  const auto &pose = layout.Parts[SariaPause::Map];
  if (warm.Map.size() == kWords && SariaPause::Valid(pose)) {
    // USA Rev 1's world constructor 0x00480BB8 (EUR 0x00480BD8): the map
    // quad (0, 0)-(320, 240), moved by CopyPositions; its colour the
    // brightness (CopyWorldMapColors) over the clock's tint.
    const auto a = SariaPause::Move(0.0F, 0.0F, SariaPause::Map, pose);
    const auto b = SariaPause::Move(320.0F, 240.0F, SariaPause::Map, pose);
    const auto round = [](float x) { return std::round(x * 1024.0F) / 1024.0F; };
    const float brightness = std::round(MapBrightness(layout.MapDarkness) * 65536.0F) / 65536.0F;
    const auto pixels = DecodeEtc1a4(warm.Map, 512U, 0U, 0U, kMapWidth, kMapHeight);
    for (unsigned r = 0; r < 2U; ++r) {
      const WorldArtwork artwork(layout, WorldPieces(layout), {round(a[0]), round(a[1]), round(b[0]), round(b[1])},
                                 kWorldMapRegion, r != 0U, {brightness, brightness, brightness});
      warm.WorldKeys[r] = artwork.Key;
      warm.World[r] = std::make_shared<const LightingCache>(
          artwork.Compose(paper, pixels, warm.Outline ? &DefaultOutline() : nullptr));
    }
  }
  const bool extra = std::any_of(layout.DungeonParchments.begin(), layout.DungeonParchments.end(),
                                 [](const auto &p) { return p.Enabled && SariaPause::Valid(p.Place); });
  if (extra && SariaPause::Valid(layout.Parts[SariaPause::DungeonMap])) {
    const DungeonRecipe recipe(layout, {56.0F, 32.0F, 264.0F, 208.0F});
    warm.DungeonKey = DungeonKey(recipe, kPaperRegion);
    warm.Dungeon = std::make_shared<const Pixels>(recipe.Render(paper));
  }
  return warm;
}

GuestUi::QuadGeometry<33> TopFadeGeometry(const SariaPause::MapTopFade &fade, Rect paper, float alpha) {
  GuestUi::QuadGeometry<33> g;
  if (!fade.Enabled ||
      !std::isfinite(paper.Left + paper.Right + paper.Top + paper.Bottom + alpha + fade.Y + fade.Height + fade.Opacity +
                     fade.Softness) ||
      fade.Height <= 0.0F || alpha <= 0.0F || paper.Left >= paper.Right || paper.Top >= paper.Bottom)
    return g;
  for (const float c : fade.Color)
    if (!std::isfinite(c)) return g;
  const float start = paper.Top + fade.Y, a01 = std::clamp(alpha, 0.0F, 1.0F);
  const auto band = [&](float top, float bottom) {
    top = std::max(top, paper.Top), bottom = std::min(bottom, paper.Bottom);
    if (bottom <= top) return;
    const float a = TopFadeOpacity(top, paper.Top, fade) * a01, b = TopFadeOpacity(bottom, paper.Top, fade) * a01;
    if (a <= 0.0F && b <= 0.0F) return;
    g.Add(paper.Left, top, paper.Right - paper.Left, bottom - top, 0.5F, 0.5F, 0.5F, 0.5F);
    for (unsigned i = 0; i < 4U; ++i) {
      for (unsigned c = 0; c < 3U; ++c) g.Colors[(g.Count - 1U) * 16U + i * 4U + c] = std::clamp(fade.Color[c], 0.0F, 1.0F);
      g.Colors[(g.Count - 1U) * 16U + i * 4U + 3U] = i < 2U ? a : b;
    }
  };
  band(paper.Top, start);
  constexpr unsigned steps = 32U;
  for (unsigned i = 0; i < steps; ++i)
    band(start + fade.Height * float(i) / float(steps), start + fade.Height * float(i + 1U) / float(steps));
  return g;
}

GuestUi::QuadGeometry<33> FloorLineGeometry(const SariaPause::Layout &layout, float alpha, unsigned floorRows) {
  GuestUi::QuadGeometry<33> g;
  const auto &line = layout.FloorLine;
  const auto &floors = layout.Parts[SariaPause::DungeonFloors];
  if (!line.Enabled || !SariaPause::Valid(line.Place) || !SariaPause::Valid(floors) ||
      !std::isfinite(line.Width + line.Height + line.Opacity + line.Roundness + alpha))
    return g;
  const float scale = line.Place.Scale * floors.Scale;
  const float w = std::clamp(line.Width, 0.0F, 80.0F) * scale;
  const unsigned count = unsigned(std::popcount(floorRows & 31U));
  if (count == 0U) return g;
  const float spacing = layout.DungeonSpacing[1];
  const float factor = std::isfinite(spacing) ? std::clamp(spacing, 0.2F, 3.0F) : 1.0F;
  // The compacted rows' extent with the 44-unit well and 8 units of padding
  // at each end; the authored height a maximum.
  const float fitted = (46.0F * float(count - 1U) * factor + 44.0F + 16.0F) * kScale * floors.Scale;
  const float h = std::min(std::clamp(line.Height, 0.0F, 600.0F) * scale, fitted);
  const float opacity = std::clamp(line.Opacity, 0.0F, 1.0F) * std::clamp(alpha, 0.0F, 1.0F);
  if (w <= 0.0F || h <= 0.0F || opacity <= 0.0F) return g;
  const float x = 200.0F + (SariaPause::kAnchors[SariaPause::DungeonFloors][0] - 160.0F) * kScale + floors.X + line.Place.X;
  const float y = 120.0F + SariaPause::kOffsetY + floors.Y + line.Place.Y;
  const float radius = std::min(w, h) * 0.5F * std::clamp(line.Roundness, 0.0F, 1.0F);
  const auto band = [&](float top, float bottom, float insetTop, float insetBottom) {
    if (bottom <= top) return;
    const std::array<float, 12> p{x - w / 2.0F + insetTop,    top,    0.0F, x + w / 2.0F - insetTop,    top,    0.0F,
                                  x - w / 2.0F + insetBottom, bottom, 0.0F, x + w / 2.0F - insetBottom, bottom, 0.0F};
    std::copy(p.begin(), p.end(), g.Positions.begin() + g.Count * 12U);
    std::fill_n(g.Uvs.begin() + g.Count * 8U, 8U, 0.5F);
    for (unsigned i = 0; i < 16U; ++i) g.Colors[g.Count * 16U + i] = i % 4U == 3U ? opacity : 1.0F;
    ++g.Count;
  };
  // Non-overlapping trapezoids keep the opacity uniform at the caps.
  constexpr unsigned steps = 16U;
  const auto inset = [&](float t) { return radius * (1.0F - std::sqrt(std::max(0.0F, 1.0F - (1.0F - t) * (1.0F - t)))); };
  for (unsigned i = 0; i < steps && radius > 0.0F; ++i) {
    const float a = float(i) / float(steps), b = float(i + 1U) / float(steps);
    band(y - h / 2.0F + radius * a, y - h / 2.0F + radius * b, inset(a), inset(b));
    band(y + h / 2.0F - radius * b, y + h / 2.0F - radius * a, inset(b), inset(a));
  }
  band(y - h / 2.0F + radius, y + h / 2.0F - radius, 0.0F, 0.0F);
  return g;
}

GuestUi::QuadGeometry<4> DungeonBlocksGeometry(const SariaPause::Layout &layout, const std::array<Rect, 2> &backgrounds,
                                               float alpha) {
  GuestUi::QuadGeometry<4> g;
  for (unsigned side = 0; side < 2U; ++side) {
    const auto &s = layout.DungeonBlocks[side];
    if (!s.Enabled || !std::isfinite(s.X + s.Y + s.Width + s.Height + s.Fade + s.Opacity)) continue;
    const float width = std::clamp(s.Width, 0.0F, 600.0F), height = std::clamp(s.Height, 0.0F, 600.0F);
    const float fade = std::clamp(s.Fade, 0.0F, width), opacity = std::clamp(s.Opacity, 0.0F, 1.0F) * alpha;
    const float edge = (side ? backgrounds[side].Left : backgrounds[side].Right) + s.X;
    const Rect box{side ? edge - width : edge, s.Y, side ? edge : edge + width, s.Y + height};
    if (side) {
      SariaPauseShadow::Add(g, {box.Left, box.Top, box.Left + fade, box.Bottom}, opacity, false, false, true);
      SariaPauseShadow::Add(g, {box.Left + fade, box.Top, box.Right, box.Bottom}, opacity, false, true);
    } else {
      SariaPauseShadow::Add(g, {box.Left, box.Top, box.Right - fade, box.Bottom}, opacity, false, true);
      SariaPauseShadow::Add(g, {box.Right - fade, box.Top, box.Right, box.Bottom}, opacity, true);
    }
  }
  return g;
}

GuestUi::QuadGeometry<1> DungeonTopShadowGeometry(const SariaPause::Layout &layout, Rect paper, float alpha) {
  GuestUi::QuadGeometry<1> g;
  const auto &s = layout.DungeonMapTopShadow;
  if (!s.Enabled || !std::isfinite(s.Height + s.Opacity + s.Y + alpha) || s.Height <= 0.0F) return g;
  const float end = paper.Top + s.Y, start = end - std::clamp(s.Height, 0.0F, 240.0F);
  SariaPauseShadow::Add(g, {paper.Left, start, paper.Right, std::min(end, paper.Top)}, std::clamp(s.Opacity, 0.0F, 1.0F) * alpha);
  // Darkest against the paper's top edge, fading upward; a positive offset
  // clips at the paper rather than shading it.
  if (g.Count != 0U) {
    constexpr float nearU = 0.5F / 64.0F, farU = 63.5F / 64.0F;
    for (unsigned i = 0; i < 4U; ++i) g.Uvs[i * 2U] = std::lerp(nearU, farU, (end - g.Positions[i * 3U + 1U]) / (end - start));
  }
  return g;
}

GuestUi::QuadGeometry<6> DungeonEdgeShadowGeometry(const SariaPause::Layout &layout, std::optional<Rect> paper,
                                                   float mapAlpha, const std::array<std::optional<Rect>, 2> &stones,
                                                   const std::array<float, 2> &stoneAlpha) {
  GuestUi::QuadGeometry<6> g;
  for (unsigned side = 0; side < 2U; ++side)
    if (stones[side]) {
      const auto b = *stones[side];
      const auto &shadow = side ? layout.DungeonRightShadow : layout.DungeonLeftShadow;
      const auto part = side ? SariaPause::DungeonRight : SariaPause::DungeonLeft;
      const float depth = SariaPauseShadow::kDepth * SariaPause::ShadowWidth(shadow) * kScale * layout.Parts[part].Scale;
      const float alpha = SariaPause::ShadowOpacity(shadow) * stoneAlpha[side];
      if (side)
        SariaPauseShadow::Add(g, {b.Right, b.Top, b.Right + depth, b.Bottom}, alpha, true);
      else
        SariaPauseShadow::Add(g, {b.Left - depth, b.Top, b.Left, b.Bottom}, alpha, false, false, true);
    }
  if (paper && layout.DungeonEdgeShadows) {
    const auto b = *paper;
    const float depth = SariaPauseShadow::kDepth * SariaPause::ShadowWidth(layout.DungeonEdgeShadow);
    const float alpha = SariaPause::ShadowOpacity(layout.DungeonEdgeShadow) * mapAlpha;
    SariaPauseShadow::Add(g, {b.Left - depth, b.Top, b.Left, b.Bottom}, alpha, false, false, true);
    SariaPauseShadow::Add(g, {b.Right, b.Top, b.Right + depth, b.Bottom}, alpha, true);
  }
  return g;
}

GuestUi::QuadGeometry<144> PromptCornerGeometry(const SariaPause::PromptCorner &v, float screenWidth) {
  GuestUi::QuadGeometry<144> g;
  if (!v.Enabled || !std::isfinite(screenWidth) || screenWidth <= 0.0F || !std::isfinite(v.Strength) ||
      !std::isfinite(v.Width) || !std::isfinite(v.Height) || !std::isfinite(v.Softness) || !std::isfinite(v.X) ||
      !std::isfinite(v.Y) || !std::all_of(v.Color.begin(), v.Color.end(), [](float c) { return std::isfinite(c); }))
    return g;
  const float strength = std::clamp(v.Strength, 0.0F, 1.0F);
  if (strength <= 0.0F) return g;
  const float w = std::clamp(v.Width, 8.0F, 600.0F), h = std::clamp(v.Height, 8.0F, 240.0F);
  const float soft = std::clamp(v.Softness, 0.05F, 1.0F);
  const float right = 200.0F + screenWidth / 2.0F + std::clamp(v.X, -400.0F, 400.0F);
  const float bottom = 240.0F + std::clamp(v.Y, -240.0F, 240.0F);
  for (unsigned y = 0; y < 12U; ++y)
    for (unsigned x = 0; x < 12U; ++x) {
      g.Add(right - w + float(x) * w / 12.0F, bottom - h + float(y) * h / 12.0F, w / 12.0F, h / 12.0F, 0.5F, 0.5F, 0.5F, 0.5F);
      for (unsigned k = 0; k < 4U; ++k) {
        const float nx = 1.0F - float(x + (k & 1U)) / 12.0F, ny = 1.0F - float(y + (k >> 1U)) / 12.0F;
        const float t = std::clamp((std::hypot(nx, ny) - (1.0F - soft)) / soft, 0.0F, 1.0F);
        for (unsigned c = 0; c < 3U; ++c) g.Colors[(g.Count - 1U) * 16U + k * 4U + c] = std::clamp(v.Color[c], 0.0F, 1.0F);
        g.Colors[(g.Count - 1U) * 16U + k * 4U + 3U] = strength * (1.0F - t * t * (3.0F - 2.0F * t));
      }
    }
  return g;
}

void FloorGrowthAnimation::Update(float seconds, bool active, bool closing, unsigned selected, unsigned rows,
                                  const SariaPause::FloorGrowth &settings) {
  if (!active || !settings.Enabled) {
    *this = {};
    return;
  }
  if (Started && seconds < 0.0F) *this = {};
  const float dt = Started ? std::clamp(std::isfinite(seconds) ? seconds : 0.0F, 0.0F, 0.1F) : 0.0F;
  Started = true;
  if (closing) return;
  const float step = dt * (std::isfinite(settings.Speed) ? std::clamp(settings.Speed, 0.1F, 5.0F) : 1.0F) / 0.15F;
  for (unsigned row = 0; row < Progress.size(); ++row) {
    if (row < 5U && (rows & (1U << row)) == 0U)
      Progress[row] = 0.0F;
    else
      Progress[row] = std::clamp(Progress[row] + (row == selected ? step : -step), 0.0F, 1.0F);
  }
}
float FloorGrowthAnimation::ScaleFor(unsigned row, const SariaPause::FloorGrowth &settings) const {
  if (!settings.Enabled || row >= Progress.size() || !std::isfinite(settings.Size)) return 1.0F;
  const float t = Progress[row];
  return 1.0F + (std::clamp(settings.Size, 1.0F, 2.0F) - 1.0F) * t * t * (3.0F - 2.0F * t);
}

} // namespace Oot3dNativeGame::SariaMapArt
