// SariaUI pause-map artwork (oot3d_saria_map_art.h): the ETC1A4 texels, the
// parchment's grid, the dungeon and world compositions, the outline, the
// time tint, the top fade and each geometry builder.
#include "oot3d_saria_map_art.h"

#include <cstdio>
#include <cstdlib>

namespace {

using namespace Oot3dNativeGame;
using namespace Oot3dNativeGame::SariaMapArt;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}
bool Near(float value, float expected, float tolerance = 1e-3F) { return std::abs(value - expected) < tolerance; }
bool Same(const Color &a, const Color &b) {
  for (unsigned c = 0; c < 4U; ++c)
    if (!Near(a[c], b[c])) return false;
  return true;
}
bool Same(const Rect &a, const Rect &b) {
  return Near(a.Left, b.Left) && Near(a.Top, b.Top) && Near(a.Right, b.Right) && Near(a.Bottom, b.Bottom);
}

void TestEtc1a4() {
  // One 8x8 tile; its first 4x4 block: alpha 15 but texel (1, 2) at 10,
  // individual colours 0x8 left and 0x4 right, table 0 (+2), texel (1, 2)
  // negated.
  std::vector<U32> words(16, 0U);
  const std::uint64_t alpha = ~(std::uint64_t{0x5} << (4U * (4U * 1U + 2U)));
  const std::uint64_t colour = 0x8484840000400000ULL;
  words[0] = U32(alpha), words[1] = U32(alpha >> 32U), words[2] = U32(colour), words[3] = U32(colour >> 32U);
  Require(Same(Etc1a4Texel(words, 8U, 0U, 0U), {138, 138, 138, 255}), "ETC1A4 left half");
  Require(Same(Etc1a4Texel(words, 8U, 3U, 0U), {70, 70, 70, 255}), "ETC1A4 right half (texel 4x + y)");
  Require(Same(Etc1a4Texel(words, 8U, 1U, 2U), {134, 134, 134, 170}), "ETC1A4 negated texel and alpha nibble");
  Require(Same(Etc1a4Texel(std::span<const U32>(words).first(4), 8U, 4U, 0U), {0, 0, 0, 0}), "ETC1A4 bounds");
  const auto decoded = DecodeEtc1a4(words, 8U, 1U, 0U, 3U, 3U);
  Require(decoded.size() == 9U && Same(decoded[2 * 3 + 0], {134, 134, 134, 170}), "ETC1A4 region");
}

Paper UniformPaper(Color c, unsigned w = 16U, unsigned h = 16U) {
  Paper p;
  p.Set(std::vector<Color>(std::size_t(w) * h, c), w, h);
  return p;
}

void TestPaperGrid() {
  constexpr unsigned w = 64U, h = 48U;
  std::vector<Color> image(w * h, Color{200, 190, 160, 255});
  for (unsigned y = 0; y < h; ++y)
    for (unsigned x = 0; x < w; ++x)
      if (x == 10U || x == 54U || y == 8U || y == 40U) image[y * w + x] = {120, 110, 90, 255};
  Paper paper;
  paper.Set(image, w, h);
  Require(Same(paper.Grid, {10, 8, 54, 40}), "paper grid lines");
  Require(paper.Soft.size() == w * h && paper.Soft[20 * w + 30][0] < 200.0F, "paper soft layer");
}

void TestDungeonRecipe() {
  const auto layout = SariaPause::DefaultLayout();
  const DungeonRecipe recipe(layout, {56, 32, 264, 208});
  Require(recipe.Count == 4U, "dungeon parchments");
  // Move about (160, 120) at scale 1: x + X / 0.8, y + Y / 0.8.
  Require(Same(recipe.Boxes[0], {-45.25F, 71.75F, 162.75F, 247.75F}), "dungeon map box");
  Require(Same(recipe.Boxes[1], {157.5F, 72.0F, 365.5F, 248.0F}), "first extra box");
  Require(Same(recipe.Boxes[2], {-45.25F, -53.25F, 162.75F, 122.75F}), "second extra box");
  Require(Same(recipe.Boxes[3], {157.5F, -54.0F, 365.5F, 122.0F}), "third extra box");
  Require(Same(recipe.Bounds(), {-46.25F, -55.0F, 366.5F, 249.0F}), "dungeon bounds");
  Require(Near(recipe.Key[16], 31.4F) && Near(recipe.Key[0], -45.25F), "dungeon key");
  const auto pixels = recipe.Render(UniformPaper({100, 150, 200, 255}));
  Require(pixels.size() == std::size_t(kWidth) * kHeight, "dungeon texture size");
  Require(pixels[TiledOffset(512U, kHeight - 1U - 256U)] == 0x6496C8FFU, "dungeon opaque centre");
  Require(pixels[TiledOffset(1023U, kHeight - 1U - 511U)] == 0U, "dungeon empty corner");
  // The rows split over threads (the maps compose in the draw) are the same.
  Require(recipe.Render(UniformPaper({100, 150, 200, 255}), 3U) == pixels, "dungeon rows over three workers");
}

void TestWorldArtwork() {
  const auto layout = SariaPause::DefaultLayout();
  const auto a = SariaPause::Move(0, 0, SariaPause::Map, layout.Parts[SariaPause::Map]);
  const auto b = SariaPause::Move(320, 240, SariaPause::Map, layout.Parts[SariaPause::Map]);
  const auto pieces = WorldPieces(layout);
  Require(pieces.size() == 6U, "world pieces");
  const WorldArtwork art(layout, pieces, {a[0], a[1], b[0], b[1]}, {}, false, {0.5F, 0.5F, 0.5F});
  const std::vector<Color> map(kMapWidth * kMapHeight, Color{100, 120, 140, 255});
  auto lighting = art.Compose(UniformPaper({200, 180, 150, 255}), map, nullptr, 2U);
  const auto pixels = lighting.Apply({1, 1, 1});
  for (const unsigned y : {200U, 256U, 400U}) {
    constexpr unsigned x = 512U;
    const float px = std::lerp(art.Bounds.Left, art.Bounds.Right, (x + 0.5F) / kWidth);
    const float py = std::lerp(art.Bounds.Top, art.Bounds.Bottom, (y + 0.5F) / kHeight);
    Require(px > art.Map.Left && px < art.Map.Right && py > art.Map.Top && py < art.Map.Bottom, "sample inside map");
    const float shade = TopFadeOpacity(py * SariaPause::kScale, art.FadeTop * SariaPause::kScale, layout.WorldMapTopFade);
    U32 expected = 0xFFU;
    const std::array<float, 3> rgb{100, 120, 140};
    for (unsigned c = 0; c < 3U; ++c)
      expected |= U32(std::lround(rgb[c] * 0.5F * (1.0F - shade) + 255.0F * layout.WorldMapTopFade.Color[c] * shade))
                  << (24U - 8U * c);
    Require(pixels[TiledOffset(x, kHeight - 1U - y)] == expected, "world map colour * base under the top fade");
  }
  Require(TopFadeOpacity(art.FadeTop * SariaPause::kScale, art.FadeTop * SariaPause::kScale, layout.WorldMapTopFade) > 0.0F,
          "world fade starts at the papers");
  // The outline is accepted and cuts the corners of the map.
  auto outlined = art.Compose(UniformPaper({200, 180, 150, 0}), map, &DefaultOutline());
  Require(outlined.Base.size() == std::size_t(kWidth) * kHeight, "outlined world");
}

void TestClouds() {
  CloudQuad q;
  q.P = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0};
  q.Uv = {0, 1, 1, 1, 0, 0, 1, 0};
  q.Rgba.fill(1.0F);
  const std::vector<Color> atlas(256U * 256U, Color{40, 80, 120, 255});
  SariaPause::MapTopFade off{};
  auto lighting = ComposeClouds(std::span(&q, 1), atlas, {}, false, 0, 100, 0, off, 0.5F, nullptr, 3U);
  const auto pixels = lighting.Apply({1, 1, 1});
  Require(pixels[TiledOffset(300U, kHeight - 1U - 300U)] == 0x14283CFFU, "cloud sprite colour * brightness");
}

// The files' art (MakeWarmArt) is what a draw composes for the native
// placements, and the tile check sees only the map's own tiles.
void TestWarmArt() {
  std::vector<std::uint8_t> file(72U + 512U * 256U);
  const auto put = [&](std::size_t at, U32 v) {
    for (unsigned i = 0; i < 4U; ++i) file[at + i] = std::uint8_t(v >> (8U * i));
  };
  put(0U, 0x62787463U), put(4U, U32(file.size())), put(8U, 1U), put(20U, 72U), put(44U, 512U | (256U << 16));
  put(48U, 0x675BU);
  for (U32 i = 0; i < 32768U; ++i) put(72U + 4U * i, i * 2654435761U);
  const auto words = MapPartsWords(file);
  Require(words.size() == 32768U && words[5] == 5U * 2654435761U, "menu_map_parts words");
  auto other = file;
  other[48] = 0x5A;
  Require(MapPartsWords(other).empty(), "an ETC1 texture is not one");

  auto changed = words;
  changed[(30U * 64U + 40U) * 16U] ^= 1U; // tile (40, 30): x 320.., y 240..
  Require(SameTiles(words, changed, kWorldMapRegion), "a label tile is not the map's");
  changed[(29U * 64U + 39U) * 16U + 3U] ^= 1U; // tile (39, 29): x 312..319, y 232..239
  Require(!SameTiles(words, changed, kWorldMapRegion) && SameTiles(words, changed, kPaperRegion),
          "a map tile is the map's, not the paper's");

  const auto layout = SariaPause::DefaultLayout();
  const auto warm = MakeWarmArt(layout, words, words);
  Paper paper;
  paper.Set(DecodeEtc1a4(words, 512U, 256U, 0U, 208U, 176U), 208U, 176U);
  const DungeonRecipe recipe(layout, {56, 32, 264, 208});
  Require(warm.Dungeon && warm.DungeonKey == DungeonKey(recipe, kPaperRegion) && *warm.Dungeon == recipe.Render(paper, 3U),
          "the files' dungeon paper");
  const auto a = SariaPause::Move(0, 0, SariaPause::Map, layout.Parts[SariaPause::Map]);
  const auto b = SariaPause::Move(320, 240, SariaPause::Map, layout.Parts[SariaPause::Map]);
  const auto round = [](float x) { return std::round(x * 1024.0F) / 1024.0F; };
  const WorldArtwork mirrored(layout, WorldPieces(layout), {round(a[0]), round(a[1]), round(b[0]), round(b[1])}, {},
                              true, {1, 1, 1});
  Require(warm.Outline && warm.World[0] && warm.World[1] && warm.WorldKeys[1] == mirrored.Key &&
              warm.WorldKeys[0] != warm.WorldKeys[1],
          "the files' world keys");
  const auto composed = mirrored.Compose(paper, DecodeEtc1a4(words, 512U, 0U, 0U, 320U, 240U), &DefaultOutline(), 3U);
  Require(warm.World[1]->Apply({1.0F, 0.9F, 0.8F}) == composed.Apply({1.0F, 0.9F, 0.8F}), "the files' world map");
  Require(!MakeWarmArt(layout, {}, words).World[0], "no paper, no art");
}

void TestBoundary() {
  const Outline square{{{0, 0}, {100, 0}, {100, 100}, {0, 100}}, 0.0F, 20.0F};
  const auto points = Boundary(square);
  Require(points.size() == 4U * 10U, "rounded corner steps");
  for (const auto &p : points) Require(p.X >= 0.0F && p.X <= 100.0F && p.Y >= 0.0F && p.Y <= 100.0F, "rounded point inside");
  Require(!Inside(points, 1.0F, 1.0F) && Inside(points, 50.0F, 50.0F), "corner cut, centre kept");
  Require(Near(Alpha(points, 0.0F, 50.0F, 50.0F), 1.0F), "unfeathered alpha");
  OutlineRow row;
  row.Prepare(points, 10.0F, 50.0F);
  Require(Near(row.At(50.0F), 1.0F) && Near(row.At(2.0F), 0.104F) && row.At(-1.0F) == 0.0F, "outline row");
  Require(DefaultOutline().Points.size() == 32U && Near(DefaultOutline().Feather, 15.7F) &&
              Near(DefaultOutline().Rounding, 62.8F),
          "default outline");
}

void TestTintAndFade() {
  const auto near3 = [](std::array<float, 3> a, std::array<float, 3> b) {
    return Near(a[0], b[0]) && Near(a[1], b[1]) && Near(a[2], b[2]);
  };
  Require(near3(TimeTint(0x0000), {0.5F, 0.56F, 0.72F}), "night tint");
  Require(near3(TimeTint(0x4000), {1.0F, 0.9F, 0.82F}), "morning tint");
  Require(near3(TimeTint(0x8000), {1.0F, 1.0F, 1.0F}), "noon tint");
  Require(near3(TimeTint(0xC000), {1.0F, 0.82F, 0.72F}), "evening tint");
  const auto fade = SariaPause::DefaultLayout().WorldMapTopFade;
  Require(Near(TopFadeOpacity(10.0F, 10.0F, fade), 0.65F) && Near(TopFadeOpacity(66.0F, 10.0F, fade), 0.0F),
          "top fade endpoints");
  Require(TopFadeOpacity(10.0F, 10.0F, SariaPause::MapTopFade{}) == 0.0F, "top fade off");
}

void TestGeometry() {
  const auto layout = SariaPause::DefaultLayout();
  const auto fade = TopFadeGeometry(layout.WorldMapTopFade, {0, 0, 100, 200}, 1.0F);
  Require(fade.Count == 32U && fade.Positions[0] == 0.0F && fade.Positions[1] == 0.0F && Near(fade.Colors[3], 0.65F),
          "top fade bands");
  const auto line = FloorLineGeometry(layout, 1.0F, 0b111U);
  // Centre (342.6, 135.2); height min(184 * 0.676, (92 * 1.03 + 60) * 0.52).
  Require(line.Count == 33U && Near(line.Positions[1], 135.2F - 80.4752F / 2.0F), "floor line");
  Require(FloorLineGeometry(layout, 1.0F, 0U).Count == 0U, "floor line without floors");
  const auto blocks = DungeonBlocksGeometry(layout, {{{0, 0, 100, 240}, {300, 0, 400, 240}}}, 1.0F);
  Require(blocks.Count == 4U && Near(blocks.Positions[0], -64.2F) && Near(blocks.Positions[1], 240.4F), "dungeon blocks");
  const auto top = DungeonTopShadowGeometry(layout, {10, 50, 110, 150}, 1.0F);
  Require(top.Count == 1U && Near(top.Positions[1], 50.0F) && Near(top.Positions[4], 41.7F) &&
              Near(top.Uvs[0], 0.5F / 64.0F) && Near(top.Uvs[2], 63.5F / 64.0F),
          "dungeon top shadow");
  const auto edges = DungeonEdgeShadowGeometry(layout, Rect{50, 20, 250, 200}, 1.0F,
                                               {Rect{0, 0, 40, 100}, Rect{260, 0, 300, 100}}, {1.0F, 1.0F});
  Require(edges.Count == 4U && Near(edges.Positions[0], -7.04F) && Near(edges.Positions[12 * 2], 42.0F),
          "dungeon edge shadows");
  const auto corner = PromptCornerGeometry(layout.WorldPromptVignette, 400.0F);
  Require(corner.Count == 144U && Near(corner.Positions[0], 400.0F - 114.2F) && Near(corner.Positions[1], 168.0F),
          "prompt corner");
  Require(kWhite8x8[0] == 0xFFFFFFFFU && kBlack8x8[63] == 0x000000FFU, "solid textures");
}

void TestFloorGrowth() {
  const auto settings = SariaPause::DefaultLayout().DungeonFloorGrowth;
  FloorGrowthAnimation growth;
  growth.Update(0.05F, true, false, 1U, 0b11U, settings);
  Require(growth.Progress[1] == 0.0F, "first update has no step");
  for (unsigned i = 0; i < 10U; ++i) growth.Update(1.0F, true, false, 1U, 0b11U, settings);
  Require(growth.Progress[1] == 1.0F && Near(growth.ScaleFor(1U, settings), 1.13F) && growth.ScaleFor(0U, settings) == 1.0F,
          "selected floor grown");
  growth.Update(-1.0F, true, false, 1U, 0b11U, settings);
  Require(growth.Progress[1] == 0.0F, "clock going back resets");
}

// The shadows as solid bands: the texture's falloff in the vertex alphas,
// cut along the axis the U runs on.
void TestSolidShadow() {
  GuestUi::QuadGeometry<2> g;
  SariaPauseShadow::Add(g, {0.0F, 0.0F, 16.0F, 4.0F}, 0.5F, true); // fades to the right
  SariaPauseShadow::Add(g, {0.0F, 10.0F, 2.0F, 26.0F}, 1.0F);      // fades downward
  const auto s = SolidShadow(g);
  Require(s.Count == 2U * kShadowBands, "solid shadow: bands per quad");
  const auto alpha = [&](unsigned q, unsigned v) { return s.Colors[q * 16U + v * 4U + 3U]; };
  const auto x = [&](unsigned q, unsigned v) { return s.Positions[q * 12U + v * 3U]; };
  const auto y = [&](unsigned q, unsigned v) { return s.Positions[q * 12U + v * 3U + 1U]; };
  Require(std::abs(x(0, 0)) < 1e-4F && std::abs(x(0, 2) - 1.0F) < 1e-4F && std::abs(y(0, 1)) < 1e-4F &&
              std::abs(y(0, 0) - 4.0F) < 1e-4F,
          "solid shadow: horizontal band corners");
  Require(std::abs(alpha(0, 0) - 0.5F) < 1e-4F && alpha(0, 2) < 0.5F && alpha(0, 2) == alpha(0, 3),
          "solid shadow: opaque end and falloff across");
  Require(alpha(kShadowBands - 1U, 2) < 1e-4F, "solid shadow: transparent end");
  const unsigned d = kShadowBands;
  Require(std::abs(y(d, 0) - 26.0F) < 1e-4F && std::abs(y(d, 1) - 25.0F) < 1e-4F && std::abs(x(d, 2) - 2.0F) < 1e-4F,
          "solid shadow: vertical bands from the bottom");
  Require(alpha(2U * d - 1U, 1) > 0.99F && alpha(d, 0) < 1e-4F, "solid shadow: downward fade from the top edge");
  for (unsigned i = 0; i < s.Count * 16U; ++i)
    if (i % 4U != 3U) Require(s.Colors[i] == 1.0F, "solid shadow: colour from the black texture");
  Require(std::abs(ShadowFalloff(0.5F / 64.0F) - 1.0F) < 1e-6F && ShadowFalloff(63.5F / 64.0F) < 1e-6F,
          "solid shadow: the texture's ends");
}

} // namespace

int main() {
  TestEtc1a4();
  TestPaperGrid();
  TestDungeonRecipe();
  TestWorldArtwork();
  TestClouds();
  TestWarmArt();
  TestBoundary();
  TestTintAndFade();
  TestGeometry();
  TestFloorGrowth();
  TestSolidShadow();
  std::puts("oot3d_saria_map_art_tests: ok");
  return 0;
}
