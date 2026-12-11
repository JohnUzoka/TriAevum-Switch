// SariaUI pause pages (oot3d_saria_pause.h): the route through the upper
// pass, a page's quad moved in its upload slot, the routed view, the slot
// row's cursor steps, the gear panels, the authored layout, the shared
// slide and the close that waits for it, the shadows, the cards' pressed
// looks, the arrow chooser's dim, the closing preview and the description;
// the save menu routed with them (oot3d_saria_save.h): its parts, backdrop,
// prompts, the native tint, the quit blackout and the throbber
// (oot3d_saria_save_loading.h); the Game Over menu (oot3d_saria_death.h):
// its route at the native upper draw, its parts' places, fades and box, and
// its hooks.
#include "oot3d_saria_death.h"
#include "oot3d_saria_pause_prompts.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace Oot3dNativeGame;
using SariaPauseGuest::kItems;
using SariaPauseGuest::kUi;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

bool Near(float value, float expected) { return std::abs(value - expected) < 1e-4F; }

struct FakeMemory {
  std::map<std::uint32_t, std::uint32_t> Words;
  bool Read32(std::uint32_t address, std::uint32_t *value) {
    const auto it = Words.find(address);
    if (it == Words.end()) return false;
    *value = it->second;
    return true;
  }
  bool Write32(std::uint32_t address, std::uint32_t value) {
    Words[address] = value;
    return true;
  }
  void PutFloat(std::uint32_t address, float value) { Words[address] = std::bit_cast<std::uint32_t>(value); }
  float Float(std::uint32_t address) const { return std::bit_cast<float>(Words.at(address)); }
};

constexpr std::uint32_t kPlay = 0x08500000U;
constexpr std::uint32_t kMesh = 0x08400000U;
constexpr std::uint32_t kDescriptor = 0x08410000U;
constexpr std::uint32_t kBuffer = 0x08420000U;
constexpr std::uint32_t kSource = 0x08430000U;
constexpr std::uint32_t kModel = 0x08440000U;
constexpr std::uint32_t kView = 0x08600000U;

// The pause up in a gameplay scene, its Items page open (state 2).
FakeMemory PauseMemory() {
  FakeMemory m;
  for (const auto &word : kSariaPauseCode) m.Words[word.Address] = word.Word;
  for (const auto &word : kSariaMapsCode) m.Words[word.Address] = word.Word;
  for (const auto &word : SariaSave::kCode) m.Words[word.Address] = word.Word;
  for (const auto &word : GuestUi::kGuestUiCode) m.Words[word.Address] = word.Word;
  m.Words[kUi + 0xCU] = kPlay;
  m.Words[kUi + 0x14U] = 1U;
  m.Words[kUi + 0x20U] = 0U;
  m.Words[kUi + 0x24U] = 1U;
  m.Words[kPlay + 0x100U] = 3U;
  m.Words[kItems + 0x34U] = 2U;
  return m;
}

// The Items controller's model owns `kMesh`, whose next upload slot (two
// buffers, current 0, four vertices) is kBuffer.
void AddItemsMesh(FakeMemory &m) {
  m.Words[kItems + 0x20U] = kModel;
  m.Words[kModel] = SariaPauseGuest::kModelVtable;
  m.Words[kModel + 4U] = kMesh;
  m.Words[kModel + 0x10U] = 0U;
  m.Words[kModel + 0x1E0U] = 0U;
  m.Words[kMesh] = kDescriptor;
  m.Words[kDescriptor + 0xCU] = 4U;
  m.Words[kDescriptor + 0x1CU] = 0U;
  m.Words[kMesh + 0x124U] = 0U;
  m.Words[kMesh + 0x128U] = 2U;
  m.Words[kMesh + 0x1A0U + 4U] = kBuffer;
  for (std::uint32_t i = 0; i < 12U; ++i) m.Words[kBuffer + 4U * i] = 0U;
}

void TestRoute() {
  auto m = PauseMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  std::uint32_t blocks = 0U;
  Require(pause.CodeMatches(m), "the EUR words match");
  Require(pause.Routable(m), "the Items page routes");
  Require(!pause.ExecuteRoute(m, state, &result, &blocks), "no route before the upper target");
  pause.ObserveTarget(0x401U, true);
  Require(!pause.ExecuteRoute(m, state, &result, &blocks), "the lower target does not arm");
  pause.ObserveTarget(0x400U, true);
  state.r[13] = 0x0FFFF000U;
  Require(pause.ExecuteRoute(m, state, &result, &blocks) && result.pc == kSariaPauseQueueCall &&
              state.r[14] == kSariaPauseRoutePc && blocks == 1U,
          "the queue's own call first, returning to the route");
  Require(!pause.Drawing(), "not drawing during the queue");
  Require(pause.ExecuteRoute(m, state, &result, &blocks) && result.pc == kSariaPauseUiDraw &&
              state.r[14] == kSariaPauseRouteResumePc,
          "then PauseUi_Draw, returning past the queue's call");
  Require(pause.Drawing(), "drawing the routed page");
  pause.EndRoute();
  Require(!pause.Drawing(), "the draw returned");
  Require(!pause.ExecuteRoute(m, state, &result, &blocks), "once a frame");
  Require(pause.TakeRoutedDraw() && !pause.TakeRoutedDraw(), "the lower pass skips its draw once");
  // The save menu is routed with the pages.
  m.Words[SariaPauseGuest::kSaveMenu + 0x28U] = 2U;
  Require(pause.Routable(m), "with the save menu open");
  pause.ObserveTarget(0x400U, pause.Routable(m));
  Require(pause.ExecuteRoute(m, state, &result, &blocks) && result.pc == kSariaPauseQueueCall,
          "the save menu routes too");
  // Other code: nothing.
  auto other = PauseMemory();
  other.Words[0x0036759CU] = 0U;
  SariaPauseRuntime differs;
  Require(!differs.Routable(other) && differs.CodeDiffers(), "another module is left alone");
}

void TestItemsQuad() {
  auto m = PauseMemory();
  AddItemsMesh(m);
  const std::array<float, 12> quad{10, 10, 0, 52, 10, 0, 10, 52, 0, 52, 52, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kSource + 4U * i, quad[i]);
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kMesh, state.r[1] = 48U, state.r[2] = kSource;
  Require(!pause.Execute(kSariaPausePositionsPc, state, m, true), "the upload continues natively");
  Require(state.r[1] == 0U, "its tail copy copies nothing");
  const auto layout = SariaPause::DefaultLayout();
  // Before any routed frame the slide is out: the parts sit off to the left.
  const auto motion = pause.CurrentMotion(m);
  Require(motion.X < -400.0F && motion.Slots < 0.0F && motion.Bottom > 0.0F, "the slide starts out of view");
  for (unsigned v = 0; v < 4U; ++v) {
    const auto p = SariaPause::AnimatedMove(quad[v * 3U], quad[v * 3U + 1U], SariaPause::Items,
                                            layout.Parts[SariaPause::Items], motion);
    Require(Near(m.Float(kBuffer + v * 12U), p[0]) && Near(m.Float(kBuffer + v * 12U + 4U), p[1]),
            "the grid quad moved with the Items pose and the slide into the slot");
  }
  // A slot icon (right column) to its place in the slot row.
  const std::array<float, 12> slot{271, 7, 0, 313, 7, 0, 271, 49, 0, 313, 49, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kSource + 4U * i, slot[i]);
  state.r[1] = 48U;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  const auto point = SariaPause::SlotPoint(271, 7, 0, layout);
  const auto expected =
      SariaPause::AnimatedMove(point[0], point[1], SariaPause::Slots, layout.Parts[SariaPause::Slots], motion);
  Require(Near(m.Float(kBuffer), expected[0]) && Near(m.Float(kBuffer + 4U), expected[1]),
          "the slot icon moved into the slot row, from above");
  // Larger than the slot: native.
  m.PutFloat(kBuffer, 0.0F);
  state.r[1] = 96U;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  Require(state.r[1] == 96U && m.Float(kBuffer) == 0.0F, "an upload past the slot's capacity is native");
  // An unowned mesh: native.
  m.Words[kModel + 4U] = kMesh + 0x1000U;
  state.r[1] = 48U;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  Require(state.r[1] == 48U, "another mesh is left alone");
}

// Native 0x0046B554's slot letters: the type-8 quad group at Items + 0x30
// (X, Y, I, II from table 0x004D2630) owning kLetterMesh, whose next upload
// slot (two buffers, 16 vertices) is kLetterBuffer; its model's matrix the
// identity, its alpha 0.5, its quads' colours white at alpha 0.5.
constexpr std::uint32_t kGroup = 0x08450000U, kLetterModel = 0x08460000U, kLetterMesh = 0x08470000U;
constexpr std::uint32_t kLetterDescriptor = 0x08471000U, kLetterBuffer = 0x08480000U, kLetterHelper = 0x08490000U;
constexpr std::uint32_t kLetterColors = 0x084A0000U, kLetterSource = 0x084C0000U, kMaterial = 0x084D0000U;
constexpr std::array<std::array<float, 4>, 4> kNativeLetters{{{270, 67, 11, 11}, {260, 119, 11, 11},
                                                              {270, 8, 13, 13}, {270, 192, 13, 13}}};
void AddLetterGroup(FakeMemory &m) {
  m.Words[kItems + 0x30U] = kGroup;
  m.Words[kGroup] = kLetterMesh;
  m.Words[kGroup + 4U] = kLetterModel;
  m.Words[kGroup + 8U] = kLetterHelper;
  m.Words[kGroup + 0xCU] = 4U;
  m.Words[kGroup + 0x10U] = 0U;
  m.Words[kLetterModel] = SariaPauseGuest::kModelVtable;
  m.Words[kLetterModel + 4U] = kLetterMesh;
  const std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kLetterModel + 0xCU + 4U * i, identity[i]);
  m.PutFloat(kLetterModel + 0xFCU, 0.5F);
  m.Words[kLetterModel + 0x1DCU] = kMaterial;
  m.Words[kLetterModel + 0x1E0U] = 0U;
  m.Words[kLetterHelper] = 4U;
  m.Words[kLetterHelper + 0x18U] = kLetterColors;
  for (std::uint32_t i = 0; i < 64U; ++i) m.PutFloat(kLetterColors + 4U * i, i % 4U == 3U ? 0.5F : 1.0F);
  m.Words[kLetterMesh] = kLetterDescriptor;
  m.Words[kLetterDescriptor + 0xCU] = 16U;
  m.Words[kLetterDescriptor + 0x1CU] = 0U;
  m.Words[kLetterMesh + 0x124U] = 0U;
  m.Words[kLetterMesh + 0x128U] = 2U;
  m.Words[kLetterMesh + 0x1A0U + 4U] = kLetterBuffer;
  for (std::uint32_t i = 0; i < 48U; ++i) m.Words[kLetterBuffer + 4U * i] = 0U;
  for (std::uint32_t q = 0; q < 4U; ++q) {
    const auto r = kNativeLetters[q];
    const std::array<float, 12> v{r[0], r[1], 0, r[0] + r[2], r[1], 0, r[0], r[1] + r[3], 0, r[0] + r[2], r[1] + r[3], 0};
    for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kLetterSource + q * 48U + 4U * i, v[i]);
  }
}
std::array<float, 12> BufferQuad(const FakeMemory &m, std::uint32_t q) {
  std::array<float, 12> v{};
  for (std::uint32_t i = 0; i < 12U; ++i) v[i] = m.Float(kLetterBuffer + q * 48U + 4U * i);
  return v;
}
bool Collapsed(const std::array<float, 12> &v) {
  for (unsigned i = 3; i < 12U; ++i)
    if (v[i] != v[i % 3U]) return false;
  return true;
}

// The slot bar's I and II read R and L (oot3d_saria_pause_slot_letters.h):
// their quads collapsed in the letters' upload and kept, the HUD's art drawn
// in their place after the Items draw; X and Y and other players untouched.
void TestSlotLetters() {
  using namespace SariaSlotLetters;
  const auto layout = SariaPause::DefaultLayout();
  // The texture: custom_ui01's ZR and ZL windows, row 0 the top.
  Require(MakeTexture(kAtlasFormat, kAtlasWidth, kAtlasHeight, std::vector<std::uint8_t>(kAtlasWords * 4U - 4U)).Words.empty() &&
              MakeTexture(4U, kAtlasWidth, kAtlasHeight, std::vector<std::uint8_t>(kAtlasWords * 4U)).Words.empty(),
          "only a 512x256 ETC1A4 custom_ui01");
  // Opaque only the 4x4 block holding texel (54, 235), the R's top left.
  std::vector<std::uint8_t> atlas(kAtlasWords * 4U, 0U);
  const std::size_t block = (std::size_t(235U / 8U) * (kAtlasWidth / 8U) + 54U / 8U) * 64U + ((235U % 8U) / 4U * 2U + (54U % 8U) / 4U) * 16U;
  for (unsigned i = 0; i < 8U; ++i) atlas[block + i] = 0xFFU;
  const auto art = MakeTexture(kAtlasFormat, kAtlasWidth, kAtlasHeight, atlas);
  const auto &texture = art.Words;
  Require(texture.size() == std::size_t(kWidth) * kHeight && art.Scale == 1U, "a 256x128 RGBA8 texture at 1x");
  Require((texture[TiledOffset(54U - 43U, 235U - 227U)] & 0xFFU) == 0xFFU &&
              (texture[TiledOffset(52U - 43U, 232U - 227U)] & 0xFFU) == 0xFFU &&
              (texture[TiledOffset(56U - 43U, 235U - 227U)] & 0xFFU) == 0U &&
              (texture[TiledOffset(54U - 43U, 240U - 227U)] & 0xFFU) == 0U && (texture[TiledOffset(32U, 0U)] & 0xFFU) == 0U,
          "custom_ui01's texels at their place in the ZR window, nothing else");
  // TopScreen's HD UI atlas (3x, top-down RGBA8): the same windows at 3x, the
  // art the HUD's R and L are drawn from (cut from custom_ui01 alone they
  // were 9 texel rows on a 31-pixel glyph at 720p).
  Require(MakeHdTexture(std::vector<std::uint8_t>(1536U * 700U * 4U), 1536U, 700U).Words.empty() &&
              MakeHdTexture(std::vector<std::uint8_t>(16U), 2560U, 1280U).Words.empty(),
          "only a whole multiple of 512x256, up to 4x");
  std::vector<std::uint8_t> hd(1536U * 768U * 4U, 0U);
  const auto put = [&](unsigned x, unsigned y, std::uint8_t r) {
    auto *p = &hd[(std::size_t(y) * 1536U + x) * 4U];
    p[0] = r, p[3] = 0xFFU;
  };
  put(54U * 3U + 1U, 235U * 3U + 2U, 0xC8U); // in the R
  put(253U * 3U, 231U * 3U, 0x64U);          // in the L
  const auto hdArt = MakeHdTexture(hd, 1536U, 768U);
  Require(hdArt.Scale == 3U && hdArt.Words.size() == std::size_t(kWidth) * kHeight, "the HD atlas: art at 3x");
  Require(hdArt.Words[TiledOffset((54U - 43U) * 3U + 1U, (235U - 227U) * 3U + 2U)] == 0xC80000FFU &&
              hdArt.Words[TiledOffset(32U * 3U + (253U - 241U) * 3U, (231U - 223U) * 3U)] == 0x640000FFU &&
              hdArt.Words[TiledOffset((54U - 43U) * 3U, (235U - 227U) * 3U + 2U)] == 0U,
          "the HD atlas's texels at their place in the 3x windows");
  for (const unsigned scale : {1U, 3U, kMaxScale})
    for (unsigned slot = 0; slot < 2U; ++slot)
      for (const bool swapped : {false, true}) {
        const auto c = TextureCell(slot, swapped, scale);
        const float s = float(scale), left = float(kWindows[slot].X) * s;
        Require(c.X >= left + s && c.X + c.Width <= left + float(kWindowSize) * s - s && c.Y >= s &&
                    c.Y + c.Height <= float(kWindowSize) * s - s && c.X + c.Width <= float(kWidth) &&
                    c.Y + c.Height <= float(kHeight),
                "each cell inside its window with a texel of its neighbours around, at every scale");
      }

  // Their upload with the names shown: X and Y moved, I and II collapsed.
  auto m = PauseMemory();
  AddLetterGroup(m);
  SariaPauseRuntime pause;
  pause.SetSlotLetterArt({std::vector<std::uint32_t>(std::size_t(kWidth) * kHeight, 0U), 1U});
  Require(pause.HasSlotLetterArt(), "the art set");
  pause.SetSlotLetters(true, {false, false});
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kLetterMesh, state.r[1] = 4U * 48U, state.r[2] = kLetterSource;
  Require(!pause.Execute(kSariaPausePositionsPc, state, m, true) && state.r[1] == 0U, "the letters' upload is ours");
  const auto motion = pause.CurrentMotion(m);
  const auto moved = [&](unsigned q, float x, float y) {
    const auto r = kNativeLetters[q];
    const auto p = SariaPause::SlotPoint(x, y, SariaPause::Slot(r[1] + r[3] * 0.5F), layout);
    return SariaPause::AnimatedMove(p[0], p[1], SariaPause::Slots, layout.Parts[SariaPause::Slots], motion);
  };
  for (unsigned q = 0; q < 2U; ++q) {
    const auto v = BufferQuad(m, q);
    const auto p = moved(q, kNativeLetters[q][0], kNativeLetters[q][1]);
    Require(!Collapsed(v) && Near(v[0], p[0]) && Near(v[1], p[1]), "X and Y moved with the slot art");
  }
  Require(Collapsed(BufferQuad(m, 2U)) && Collapsed(BufferQuad(m, 3U)), "I and II collapsed");

  // The same upload through the detail: the moved quads kept, then drawn
  // as R and L, each glyph as tall as the letter it replaces.
  SariaPauseDetail::SlotLetterCapture capture;
  capture.Replace = true;
  Require(SariaPauseDetail::CopyPositions(m, layout, kLetterMesh, kLetterBuffer, kLetterSource, 4U * 48U, motion,
                                          std::array<float, 8>{1, 1, 1, 1, 1, 1, 1, 1}, &capture) &&
              capture.Found == 3U && capture.Mesh == kLetterMesh,
          "both kept");
  m.PutFloat(kLetterModel + 0xCU + 12U, 5.0F); // the model's x translation
  const auto letters = SariaPauseDetail::SlotLettersNow(m, capture);
  Require(letters && letters->Found == 3U, "drawn from the live group");
  const auto g = MakeGeometry(*letters, {false, false}, 1U);
  const auto g3 = MakeGeometry(*letters, {false, false}, 3U);
  Require(g.Count == 2U && g3.Count == 2U, "R and L");
  const float w = float(kWidth), h = float(kHeight);
  for (unsigned i = 0; i < 2U; ++i) {
    const auto r = kNativeLetters[2U + i];
    const auto a = moved(2U + i, r[0], r[1]), b = moved(2U + i, r[0] + r[2], r[1] + r[3]);
    const float scale = (b[1] - a[1]) / kGlyphRows;
    const Cell c = TextureCell(i, false, 1U);
    const float width = c.Width * scale, x = (a[0] + b[0] - width) * 0.5F + 5.0F;
    const float *p = &g.Positions[i * 12U];
    Require(Near(p[0], x) && Near(p[1], a[1] - kGlyphTop * scale) && Near(p[9], x + width) &&
                Near(p[10], a[1] - kGlyphTop * scale + 16.0F * scale),
            "centred on the letter, its glyph rows over the letter's height, through the model's matrix");
    Require(Near(p[1] + kGlyphTop * scale, a[1]) && Near(p[1] + (kGlyphTop + kGlyphRows) * scale, b[1]),
            "the glyph's top and bottom on the letter's");
    const float *uv = &g.Uvs[i * 8U];
    Require(Near(uv[0], c.X / w) && Near(uv[1], 1.0F - c.Y / h) && Near(uv[6], (c.X + c.Width) / w) &&
                Near(uv[7], 1.0F - (c.Y + c.Height) / h),
            "its cell, v 1 at the texture's top row");
    Require(Near(g.Colors[i * 16U + 3U], 0.25F) && Near(g.Colors[i * 16U], 1.0F), "the letter's colour and the model's alpha");
    // The HD art: the same place and size, its cell three times larger.
    const float *p3 = &g3.Positions[i * 12U], *uv3 = &g3.Uvs[i * 8U];
    for (unsigned k = 0; k < 12U; ++k) Require(Near(p3[k], p[k]), "the HD art's R / L: the same place and size");
    Require(Near(uv3[0], 3.0F * c.X / w) && Near(uv3[1], 1.0F - 3.0F * c.Y / h) &&
                Near(uv3[6], 3.0F * (c.X + c.Width) / w) && Near(uv3[7], 1.0F - 3.0F * (c.Y + c.Height) / h),
            "the HD art's R / L: its 3x cell");
  }
  Require(Near(TextureCell(0, false, 1U).X, 54.625F - 43.0F) &&
              Near(TextureCell(1, false, 1U).X, 32.0F + 253.0F - 241.0F) && Near(TextureCell(0, true, 1U).X, 4.0F) &&
              Near(TextureCell(1, true, 1U).Width, 16.0F),
          "R of ZR and L of ZL; the whole ZR / ZL after the swap");
  const auto swapped = MakeGeometry(*letters, {true, false}, 1U);
  Require(Near(swapped.Uvs[0], 4.0F / w) && Near(swapped.Uvs[8], TextureCell(1, false, 1U).X / w),
          "Swap shoulders / triggers: ZR for item I");

  // Drawn after the Items draw, with the letters' material.
  pause.ObserveTarget(0x400U, true);
  oot3d::recomp::a32::ExecutionResult result{};
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  state.r[4] = 0x77U;
  Require(pause.Execute(kSariaPauseGearPanelPc, state, m, true) == GuestUi::kLinearAllocate &&
              state.r[14] == kSariaPauseGearPanelPc,
          "its mesh between the Items and Gear draws");
  state.r[0] = 0U;
  Require(!pause.Execute(kSariaPauseGearPanelPc, state, m, true) && state.r[4] == 0x77U,
          "a failed allocation ends it, the block runs with its registers");

  // A sideways Joy-Con (or no custom_ui01): the bar's own I and II.
  pause.SetSlotLetters(false, {false, false});
  state.r[0] = kLetterMesh, state.r[1] = 4U * 48U, state.r[2] = kLetterSource;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  Require(!Collapsed(BufferQuad(m, 2U)) && !Collapsed(BufferQuad(m, 3U)), "I and II stay");
  Require(!pause.Execute(kSariaPauseGearPanelPc, state, m, true), "nothing drawn over them");
  SariaPauseRuntime bare;
  bare.SetSlotLetterArt({});
  bare.SetSlotLetters(true, {false, false});
  state.r[0] = kLetterMesh, state.r[1] = 4U * 48U, state.r[2] = kLetterSource;
  (void)bare.Execute(kSariaPausePositionsPc, state, m, true);
  Require(!bare.HasSlotLetterArt() && !Collapsed(BufferQuad(m, 2U)), "no art: I and II stay");
  // Player 2 takes player 1's art.
  SariaPauseRuntime two;
  two.ShareArt(pause);
  Require(two.HasSlotLetterArt(), "player 2 shares the texture");
  // The HUD's swap rule.
  using B = ThreeDsRecomp::Input::GamepadButton;
  Require(SariaSwappedSlots(B::LeftTrigger, B::RightTrigger) == std::array{false, false} &&
              SariaSwappedSlots(B::LeftShoulder, B::RightShoulder) == std::array{true, true},
          "ZR / ZL where the game's ZR / ZL sit on the shoulder buttons");
}

void PutIdentityView(FakeMemory &m) {
  const std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kView + 4U * i, identity[i]);
}

void TestModelView() {
  auto m = PauseMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  PutIdentityView(m);
  Require(!pause.TransformModelView(m, kView, kModel), "no page model outside the routed draw");
  pause.ObserveTarget(0x400U, true);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  Require(pause.TransformModelView(m, kView, kModel), "a routed model's view");
  // 0.8 of a native pixel on 400 units (x 0.64 of the 320-unit page), 18 down.
  Require(Near(m.Float(kView), 0.64F) && Near(m.Float(kView + 20U), 0.8F) &&
              Near(m.Float(kView + 12U), 160.0F * 0.36F) && Near(m.Float(kView + 28U), 18.0F + 120.0F * 0.2F),
          "the routed page's view");
  pause.EndRoute();
  // The page title keeps its pose while the pages are open.
  PutIdentityView(m);
  m.Words[SariaPauseGuest::kAction + 0x28U] = kModel;
  Require(pause.TransformModelView(m, kView, kModel), "the page title");
  const auto titles = SariaPause::DefaultLayout().Parts[SariaPause::Titles];
  Require(Near(m.Float(kView), titles.Scale) && Near(m.Float(kView + 12U), titles.X + 200.0F * (1.0F - titles.Scale)),
          "the page title's pose about its anchor");
  // In a split half the HUD view has the half's HUD scale, not the page's:
  // the HUD pass's title is collapsed (the header draws it in the page pass).
  pause.SetSplitHalf(true);
  PutIdentityView(m);
  Require(pause.TransformModelView(m, kView, kModel) && m.Float(kView) == 0.0F && m.Float(kView + 20U) == 0.0F,
          "no HUD-pass page title in a split half");
  pause.SetSplitHalf(false);
  PutIdentityView(m);
  Require(pause.TransformModelView(m, kView, kModel) && Near(m.Float(kView), titles.Scale),
          "the HUD-pass page title back on a full screen");
}

void TestNavigationAndPanels() {
  using namespace SariaPauseDetail;
  Require((HorizontalItemStep(0, 0, 0x40U) == std::array<std::uint32_t, 2>{5U, 0U}), "up from the grid to the slots");
  Require((HorizontalItemStep(4, 0, 0x40U) == std::array<std::uint32_t, 2>{5U, 3U}), "up from the last column");
  Require((HorizontalItemStep(5, 1, 0x80U) == std::array<std::uint32_t, 2>{1U, 0U}), "down from a slot to the grid");
  Require((HorizontalItemStep(5, 3, 0x10U) == std::array<std::uint32_t, 2>{5U, 0U}), "along the slot row");
  Require((HorizontalItemStep(2, 1, 0x20U) == std::array<std::uint32_t, 2>{1U, 1U}), "left in the grid");
  const auto layout = SariaPause::DefaultLayout();
  Require(SariaPause::Valid(layout), "the authored layout is valid");
  const auto panel = SariaPause::MakeGearPanel(layout.GearPanel);
  Require(panel.Count == 9U, "nine slices a panel");
  Require(Near(panel.Positions[8][9] - panel.Positions[0][0], 320.0F * layout.GearPanel.Width),
          "the panel's width");
  for (SariaPause::Part part : {SariaPause::Items, SariaPause::Slots, SariaPause::GearLeft}) {
    const auto pose = layout.Parts[part];
    const auto moved = SariaPause::Move(100, 60, part, pose);
    const auto back = SariaPause::Unmove(moved[0], moved[1], part, pose);
    Require(Near(back[0], 100) && Near(back[1], 60), "Unmove inverts Move");
  }
  // Gear's nearest target to the right.
  GearPoints points{};
  for (unsigned i = 0; i < points.size(); ++i) points[i] = {float(i) * 10.0F, 0.0F};
  points[1] = {10.0F, 0.0F};
  Require(GearNeighbor(points, 0U, 0x10U) == 1U, "right to the nearest target");
  Require(GearNeighbor(points, 0U, 0x20U) == 0xFFFFFFFFU, "an outer edge keeps the selection");
}

// pause_header.h's shared slide: travels past the parts' edges, eased.
void TestSlide() {
  using namespace SariaPause;
  const auto layout = DefaultLayout();
  const auto t = SlideTravels(layout);
  // SariaUI's defaults: the dungeon's right stone reaches farthest (494.2,
  // past the 16:9 view's edge at -13.3), the slot row 72, the cards 50.8.
  Require(std::abs(t.Panels - (494.235F + 40.0F / 3.0F + 1.0F)) < 0.01F, "the panels' travel");
  Require(std::abs(t.Slots - 71.98F) < 0.01F && std::abs(t.Bottom - 50.776F) < 0.01F,
          "the slot row's and cards' travels");
  const auto out = SlideMotion(t, 0.0F, false, false, -40.0F), rest = SlideMotion(t, 1.0F, false, false, 0.0F);
  Require(Near(out.X, -t.Panels) && Near(out.Slots, -t.Slots) && Near(out.Bottom, t.Bottom), "out of view at 0");
  Require(rest.X == 0.0F && rest.Slots == 0.0F && rest.Bottom == 0.0F, "at rest at 1");
  Require(Near(Remaining(0.5F), 0.5F) && SlideMotion(t, 0.0F, true, true, 0.0F).X == 0.0F &&
              SlideMotion(t, 0.0F, true, true, 0.0F).Bottom == 0.0F,
          "smoothstep; the map pages' art stays");
  Require(PartMotion(Items, out)[0] == out.X && PartMotion(GearLeft, out)[0] == out.X &&
              PartMotion(Slots, out)[1] == out.Slots && PartMotion(ItemsTab, out)[1] == out.Bottom &&
              PartMotion(Titles, out)[1] == -40.0F && PartMotion(Preview, out)[0] == 0.0F,
          "each part's share");
}

// pause_shadow.h: the texture, the pieces and their clipping.
void TestShadowGeometry() {
  namespace S = SariaPauseShadow;
  Require(S::kTexture[0] == 255U && S::kTexture[7U * 64U + 63U] == 0U, "opaque at x 0, clear at x 63");
  Require(S::kTexture[1] < 255U && S::kTexture[2] == 255U, "the falloff across, uniform down");
  GuestUi::QuadGeometry<16> g;
  S::Perimeter(g, {100, 100, 200, 150}, 8.0F, 0.45F);
  Require(g.Count == 8U, "four edges and four corners");
  Require(Near(g.Positions[1], 158.0F) && Near(g.Positions[4], 150.0F) && Near(g.Colors[3], 0.45F), "the bottom edge");
  GuestUi::QuadGeometry<1> band;
  S::Add(band, {0, 0, 100, 10}, 0.5F, false, true);
  GuestUi::QuadGeometry<4> cut;
  S::ClipShadow(cut, band, 0U, {40, -5, 60, 20});
  Require(cut.Count == 2U && Near(cut.Positions[6], 40.0F) && Near(cut.Positions[12], 60.0F), "cut around the panel");
  const auto header = S::HeaderShadow(SariaPause::DefaultLayout(), 29.0F, -120.0F, 520.0F);
  Require(header.Count == 1U && Near(header.Positions[4], SariaPause::TopToPage(0.0F, 29.0F)[1]) &&
              Near(header.Positions[1], SariaPause::TopToPage(0.0F, 37.0F)[1]),
          "the header's shadow, eight deep, in page units");
  GuestUi::QuadGeometry<S::kPanelQuads> gear;
  S::GearPanels(gear, SariaPause::DefaultLayout(), 1.0F, 0.0F);
  // Each ring's edge over the other panel keeps its gap's strip only.
  Require(gear.Count == 16U, "the gear rings, cut where the panels meet");
  GuestUi::QuadGeometry<S::kTabQuads> tabs;
  std::array<float, 16> color{};
  color.fill(1.0F);
  S::TabCopies(tabs, {0, 0, 0, 10, 0, 0, 0, 10, 0, 10, 10, 0}, {}, color, {});
  Require(tabs.Count == 16U && tabs.Colors[0] == 0.0F && tabs.Colors[3] > 0.0F && tabs.Colors[3] < 0.05F,
          "sixteen faint black copies a stone");
}

// The Items page's panel shadows from its brown background.
void TestPanelShadows() {
  auto m = PauseMemory();
  constexpr std::uint32_t kBg = 0x08700000U, kBgMesh = 0x08710000U, kBgDesc = 0x08720000U, kLive = 0x08730000U;
  m.Words[kUi + 0x10U] = kBg;
  m.Words[kBg + 4U] = kBgMesh;
  const std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kBg + 0xCU + 4U * i, identity[i]);
  m.Words[kBgMesh] = kBgDesc;
  m.Words[kBgDesc + 0xCU] = 4U;
  m.Words[kBgMesh + 0x124U] = 0U;
  m.Words[kBgMesh + 0x1A0U] = kLive;
  const std::array<float, 12> screen{0, 0, 0, 320, 0, 0, 0, 240, 0, 320, 240, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kLive + 4U * i, screen[i]);
  const auto layout = SariaPause::DefaultLayout();
  const auto g = SariaPauseDetail::PanelShadows(m, layout, {}, 1.0F);
  // The gradient's pieces either side of the panel, the panel's edge and shade.
  Require(g.Count == 4U, "gradient, edge and shade");
  const auto bg = layout.Parts[SariaPause::Background];
  const auto brown = SariaPauseShadow::ToTop({0, 0, 320, 240}, bg);
  const auto shade = SariaPause::TopToPage(brown.Right, brown.Bottom);
  Require(Near(g.Positions[3U * 12U + 6U], shade[0]) && Near(g.Positions[3U * 12U + 7U], shade[1]) &&
              Near(g.Colors[3U * 16U + 3U], layout.BackgroundDarkness),
          "the brown panel's shade in page units");
  // The map page: the two backgrounds' shades only.
  m.Words[kItems + 0x34U] = 0U;
  Require(SariaPauseDetail::PanelShadows(m, layout, {}, 1.0F).Count == 2U, "the map backgrounds' shades");
}

// The accepted close waits for the slide; the cards' pressed looks rest;
// the arrow chooser keeps the page's colours.
void TestCloseAndCards() {
  auto m = PauseMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  m.Words[SariaPauseGuest::kMenuCounter] = 0x01000000U; // open
  pause.ObserveTarget(0x400U, true);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  pause.EndRoute();
  Require(pause.HeaderProgress() > 0.0F, "the slide came in");
  Require(!pause.Execute(kSariaPauseItemsClosePc, state, m, true), "no hold while open");
  m.Words[SariaPauseGuest::kMenuCounter] = 0U; // the accepted close
  state.r[0] = 7U;
  Require(pause.Execute(kSariaPauseItemsClosePc, state, m, true) == std::optional<std::uint32_t>{0x00433E64U} &&
              state.r[0] == 0U,
          "the exit waits while the slide is in");
  for (int i = 0; i < 20 && pause.HeaderProgress() > 0.0F; ++i) {
    // The slide runs on the clock.
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    pause.ObserveTarget(0x400U, true);
    (void)pause.ExecuteRoute(m, state, &result, nullptr);
    (void)pause.ExecuteRoute(m, state, &result, nullptr);
    pause.EndRoute();
  }
  Require(pause.HeaderProgress() == 0.0F, "the slide left");
  Require(result.pc == kSariaPauseRouteResumePc && state.r[15] == kSariaPauseRouteResumePc,
          "then the pages are no longer drawn");
  Require(pause.Execute(kSariaPauseGearClosePc, state, m, true) == std::optional<std::uint32_t>{0x00424A24U} &&
              state.r[0] == 1U,
          "then the exit is done");
  // The cards.
  auto open = PauseMemory();
  state.r[5] = kItems, state.r[1] = 5U;
  Require(pause.Execute(kSariaPauseItemsTabPressPcs[1], state, open, true) == std::optional<std::uint32_t>{0x00445438U} &&
              state.r[1] == 2U,
          "a pressed Items card rests");
  state.r[5] = SariaPauseGuest::kGear;
  Require(!pause.Execute(kSariaPauseItemsTabPressPcs[0], state, open, true), "another controller's is left alone");
  Require(pause.Execute(kSariaPauseGearTabPressPcs[2], state, open, true) == std::optional<std::uint32_t>{0x00438CB0U},
          "a pressed Gear card rests");
  // The arrow chooser's dim.
  open.Words[kItems + 0x34U] = 12U;
  open.Words[kItems + 0x38U] = 1U;
  open.Words[kItems + 0x24U] = 0x08800000U;
  state.r = {};
  state.r[0] = 0x08800000U, state.r[1] = 37U, state.r[8] = kItems, state.r[14] = 0x004459ECU;
  Require(pause.Execute(kSariaPauseDimPc, state, open, true) == std::optional<std::uint32_t>{0x004459ECU},
          "the chooser's dim returns at once");
  state.r[14] = 0x00400000U;
  Require(!pause.Execute(kSariaPauseDimPc, state, open, true), "other callers dim");
}

// pause_menu.h sites 15/16: the item preview leaves with the close.
void TestClosingPreview() {
  auto m = PauseMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  constexpr std::uint32_t kOwner = 0x08900000U, kPreview = 0x08910000U, kEntries = 0x08920000U;
  m.Words[SariaPauseGuest::kAction + 0x34U] = kOwner;
  m.Words[kOwner + 0xFCU] = kPreview;
  m.Words[kPreview] = SariaPauseGuest::kPreviewVtable;
  m.Words[kEntries + 8U] = kPreview;
  state.r[8] = kEntries, state.r[4] = 1U;
  Require(!pause.Execute(kSariaPauseOpaqueQueuePc, state, m, true), "drawn while open");
  m.Words[SariaPauseGuest::kMenuCounter] = 0U;
  pause.ObserveTarget(0x400U, true);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  pause.EndRoute();
  state.r[8] = kEntries, state.r[4] = 1U;
  Require(pause.Execute(kSariaPauseTranslucentQueuePc, state, m, true) == std::optional<std::uint32_t>{0x002FAD9CU} &&
              state.r[5] == 0U && state.r[0] == kEntries + 8U,
          "skipped as an empty entry while closing");
  state.r[4] = 0U;
  Require(!pause.Execute(kSariaPauseOpaqueQueuePc, state, m, true), "other models are drawn");
}

// The preview's matrix: moved and scaled by its pose; in a split screen
// half also scaled about the view's middle to the page's scale.
void TestPreviewViewScale() {
  constexpr std::uint32_t kOwner = 0x08900000U, kPreview = 0x08910000U, kMatrix = 0x08930000U;
  const auto matrix = [&](float viewScale) {
    FakeMemory m;
    m.Words[SariaPauseGuest::kAction + 0x34U] = kOwner;
    m.Words[kOwner + 0xFCU] = kPreview;
    const std::array<float, 12> v{1, 0, 0, 10, 0, 1, 0, 5, 0, 0, 1, -100};
    for (unsigned i = 0; i < 12U; ++i) m.PutFloat(kMatrix + i * 4U, v[i]);
    Require(SariaPauseDetail::PreviewMatrix(m, kOwner, kPreview, kMatrix, {20.0F, 10.0F, 0.5F}, viewScale),
            "preview matrix written");
    std::array<float, 12> out{};
    for (unsigned i = 0; i < 12U; ++i) out[i] = m.Float(kMatrix + i * 4U);
    return out;
  };
  const float units = 100.0F * 2.0F * 0.5773502692F / 240.0F;
  const auto whole = matrix(1.0F);
  Require(Near(whole[3], 10.0F + 20.0F * units) && Near(whole[7], 5.0F - 10.0F * units) && Near(whole[0], 0.5F) &&
              Near(whole[11], -100.0F),
          "full screen: the pose alone");
  const auto half = matrix(0.5F);
  Require(Near(half[3], whole[3] * 0.5F) && Near(half[7], whole[7] * 0.5F) && Near(half[0], 0.25F) &&
              Near(half[5], 0.25F) && Near(half[10], 0.25F) && Near(half[11], -100.0F),
          "split zoom: offset and size halved at the same depth");
}

// oot3d_saria_maps.h: the world map page with the location banner held back
// for after the header, tinted and faded; the banner's early setup; the
// maps' exits waiting for the slide; the dungeon entrance; the world map's
// colours.
FakeMemory WorldMapMemory() {
  auto m = PauseMemory();
  m.Words[kItems + 0x34U] = 0U;
  m.Words[SariaPauseGuest::kGear + 0x18U] = 0U;
  m.Words[SariaPauseGuest::kMap + 0x38U] = 1U;
  m.Words[SariaPauseGuest::kMinimap + 0x50U] = 0U;
  m.Words[SariaPauseGuest::kMenuCounter] = 0x01000000U;
  m.Words[0x00587964U] = 0x8000U; // noon: no tint
  return m;
}
void TestMaps() {
  for (const auto pc : kSariaMapsHookPcs) Require(IsSariaMapsHookPc(pc) && !IsSariaPauseHookPc(pc), "the maps' own hooks");
  constexpr std::uint32_t kBannerOwner = 0x08700000U, kBanner = 0x08710000U, kCaller = 0x00123450U;
  auto m = WorldMapMemory();
  m.Words[SariaPauseGuest::kAction + 0x38U] = kBannerOwner;
  m.Words[kBannerOwner + 4U] = kBanner;
  m.Words[kBanner] = SariaPauseGuest::kModelVtable;
  for (std::uint32_t at = 0; at < 0x1E4U; at += 4U) m.Words.try_emplace(kBanner + at, 0U);
  for (std::uint32_t c = 0; c < 4U; ++c) m.PutFloat(kBanner + 0xF0U + c * 4U, 0.5F);
  const auto layout = SariaPause::DefaultLayout();
  SariaMaps maps;
  oot3d::recomp::a32::GuestState state{};
  maps.Advance(m, layout, 1.0F, true, false, 1.0F / 60.0F);
  maps.BeginFrame();
  state.r[0] = kBanner, state.r[14] = kCaller, state.r[5] = 55U;
  const SariaMapsFrame upper{layout, false, true, 1.0F, {}};
  Require(maps.Execute(kSariaMapsModelDrawPc, state, m, upper) == std::optional<std::uint32_t>{kCaller},
          "the upper queue's banner is held back");
  state.r[0] = kModel;
  Require(!maps.Execute(kSariaMapsModelDrawPc, state, m, upper), "other models draw");
  // After the header: the banner drawn, tinted by half the clock's tint and
  // its fade, then everything as it was.
  const SariaMapsFrame routed{layout, true, true, 1.0F, {}};
  state.r[0] = 1U, state.r[14] = SariaMaps::kHeaderPc;
  Require(maps.BeginForeground(state, m, routed) == std::optional<std::uint32_t>{kSariaMapsModelDrawPc} &&
              state.r[0] == kBanner && state.r[14] == SariaMaps::kHeaderPc,
          "the banner's draw returns to the header hook");
  Require(Near(m.Float(kBanner + 0xF0U), 0.5F) && Near(m.Float(kBanner + 0xFCU), 0.5F), "no tint at noon");
  Require(!maps.Execute(kSariaMapsModelDrawPc, state, m, routed), "our own draw runs natively");
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kView + i * 4U, i % 5U == 0U ? 1.0F : 0.0F);
  Require(maps.TransformModelView(m, kView, kBanner, layout), "the banner's view");
  const auto p = layout.Parts[SariaPause::LocationBanner];
  Require(Near(m.Float(kView), p.Scale * SariaPause::kScale) && Near(m.Float(kView + 20U), p.Scale) &&
              Near(m.Float(kView + 28U), p.Y + 200.0F * (1.0F - p.Scale)),
          "at its pose, 0.8 wide in the page's projection");
  m.Words[0x00587964U] = 0U; // midnight
  Require(!maps.Resume(state, m, routed) && state.r[0] == 1U && state.r[5] == 55U, "the header's registers back");
  Require(Near(m.Float(kBanner + 0xF0U), 0.5F), "its material back");
  // Midnight tints the next one.
  maps.BeginFrame();
  state.r[0] = kBanner, state.r[14] = kCaller;
  (void)maps.Execute(kSariaMapsModelDrawPc, state, m, upper);
  (void)maps.BeginForeground(state, m, routed);
  Require(Near(m.Float(kBanner + 0xF8U), 0.5F * (1.0F + 0.72F) * 0.5F) && Near(m.Float(kBanner + 0xFCU), 0.5F),
          "the night's blue, half strength");
  (void)maps.Execute(kSariaMapsModelDrawPc, state, m, routed);
  (void)maps.Resume(state, m, routed);
  // Not on another page: dropped.
  m.Words[kItems + 0x34U] = 2U;
  maps.BeginFrame();
  state.r[0] = kBanner, state.r[14] = kCaller;
  Require(maps.Execute(kSariaMapsModelDrawPc, state, m, upper) == std::optional<std::uint32_t>{kCaller},
          "a stale banner on the Items page is not drawn");
  Require(!maps.BeginForeground(state, m, routed), "and not held");

  // The dungeon's icon group (boss key, compass, map and the banner's
  // Skulltula) is held back in the routed draw and drawn after the header
  // in the page's own view, above the side blocks.
  {
    constexpr std::uint32_t kIcons = 0x08900000U, kIconModel = 0x08910000U, kIconMesh = 0x08920000U,
                            kIconDesc = 0x08930000U;
    auto d = WorldMapMemory();
    d.Words[SariaPauseGuest::kMinimap + 0x50U] = 1U;
    d.Words[SariaPauseGuest::kMap + 0x20U] = kIcons;
    for (std::uint32_t at = 0; at < 0x228U; at += 4U) d.Words.try_emplace(kIcons + at, 0U);
    d.Words[kIcons + 8U] = kIconModel;
    d.Words[kIcons + 0x224U] = 4U;
    for (std::uint32_t at = 0; at < 0x1E4U; at += 4U) d.Words.try_emplace(kIconModel + at, 0U);
    d.Words[kIconModel] = SariaPauseGuest::kModelVtable;
    d.Words[kIconModel + 4U] = kIconMesh;
    for (std::uint32_t at = 0; at < 0x1A8U; at += 4U) d.Words.try_emplace(kIconMesh + at, 0U);
    d.Words[kIconMesh] = kIconDesc;
    d.Words[kIconDesc + 0xCU] = 16U;
    SariaMaps icons;
    icons.BeginFrame();
    icons.BeginRoute();
    state = {};
    state.r[0] = kIconModel, state.r[14] = kCaller;
    Require(icons.Execute(kSariaMapsModelDrawPc, state, d, routed) == std::optional<std::uint32_t>{kCaller},
            "the icon group is held back in the routed draw");
    state.r[14] = SariaMaps::kHeaderPc;
    Require(icons.BeginForeground(state, d, routed) == std::optional<std::uint32_t>{kSariaMapsModelDrawPc} &&
                state.r[0] == kIconModel,
            "and drawn after the header");
    Require(!icons.TransformModelView(d, kView, kIconModel, layout), "in the routed page's view");
  }

  // The banner's setup during the world map's entrance (state 9).
  auto entry = WorldMapMemory();
  SariaPauseRuntime pause;
  entry.Words[SariaPauseGuest::kMap + 0x38U] = 9U;
  entry.Words[SariaPauseGuest::kAction + 0x38U] = 0U;
  entry.Words[kPlay + 0x104U] = 0x51U;
  state = {};
  state.r[6] = kPlay, state.r[4] = 77U, state.vfp[3] = 99U;
  Require(pause.Execute(kSariaMapsLocationSetupPc, state, entry, true) ==
                  std::optional<std::uint32_t>{kSariaMapsLocationSetupCall} &&
              state.r[0] == kPlay && state.r[14] == kSariaMapsLocationSetupPc,
          "the game's banner setup, returning to the hook");
  state.r[4] = 0U, state.vfp[3] = 0U;
  Require(!pause.Execute(kSariaMapsLocationSetupPc, state, entry, true) && state.r[4] == 77U && state.vfp[3] == 99U,
          "then every register as it was");
  entry.Words[kPlay + 0x104U] = 0x10U;
  Require(!pause.Execute(kSariaMapsLocationSetupPc, state, entry, true), "not in a dungeon scene");

  // The exits wait for the slide: closing with the slide out, done.
  auto closing = WorldMapMemory();
  closing.Words[SariaPauseGuest::kMenuCounter] = 0U;
  state = {};
  Require(pause.Execute(kSariaMapsDungeonClosePc, state, closing, true) ==
                  std::optional<std::uint32_t>{kSariaMapsDungeonClosePc + 8U} &&
              state.r[0] == 1U,
          "the dungeon's exit helper reports done");
  closing.Words[kSariaMapsWorldCloseLiteral] = 0x3F800000U;
  Require(pause.Execute(kSariaMapsWorldClosePc, state, closing, true) ==
                  std::optional<std::uint32_t>{kSariaMapsWorldCloseDonePc} &&
              state.vfp[16] == 0x3F800000U,
          "the world's exit loop goes on, its vldr done");
  auto open = WorldMapMemory();
  Require(!pause.Execute(kSariaMapsWorldClosePc, state, open, true), "not while open");

  // The dungeon map's entrance clears its offsets at once.
  auto dungeon = WorldMapMemory();
  dungeon.Words[SariaPauseGuest::kMinimap + 0x50U] = 1U;
  dungeon.Words[SariaPauseGuest::kMap + 0x38U] = 7U;
  dungeon.Words[SariaPauseGuest::kMap + 0x44U] = 3U;
  Require(!pause.Execute(kSariaMapsDungeonEntryPc, state, dungeon, true) &&
              dungeon.Words[SariaPauseGuest::kMap + 0x44U] == 0U,
          "the dungeon entrance's last step");

  // The world map's colours: the location panel by its fade.
  auto colors = WorldMapMemory();
  constexpr std::uint32_t kHelper = 0x08800000U, kUvs = 0x08810000U, kSrc = 0x08820000U, kDst = 0x08830000U;
  colors.Words[SariaPauseGuest::kMap] = kMesh;
  colors.Words[SariaPauseGuest::kMap + 4U] = kModel;
  colors.Words[SariaPauseGuest::kMap + 0x10U] = kHelper;
  colors.Words[kModel] = SariaPauseGuest::kModelVtable;
  colors.Words[kModel + 4U] = kMesh;
  colors.Words[kHelper] = 30U;
  colors.Words[kHelper + 0x14U] = kUvs;
  colors.Words[kHelper + 0x18U] = kSrc;
  for (std::uint32_t i = 0; i < 30U * 16U; ++i) colors.PutFloat(kSrc + i * 4U, 1.0F), colors.Words[kDst + i * 4U] = 0U;
  for (std::uint32_t i = 0; i < 30U * 8U; ++i) colors.PutFloat(kUvs + i * 4U, 0.0F);
  Require(SariaMapsDetail::CopyWorldMapColors(colors, layout, kMesh, kDst, kSrc, 30U * 64U, 0.25F) &&
              Near(colors.Float(kDst + (12U * 16U + 3U) * 4U), 0.25F) && Near(colors.Float(kDst + 3U * 4U), 1.0F),
          "the panel fades, the rest keeps its alpha");
  Require(!SariaMapsDetail::CopyWorldMapColors(colors, layout, kMesh, kDst, kSrc, 30U * 64U, 1.0F),
          "nothing to change at rest at noon");
}

// oot3d_saria_maps.h Prepared: a worker's value is found once done, waited
// for by a draw that needs its key, and another key is made at the draw.
void TestPreparedArt() {
  using Art = SariaMapsDetail::Prepared<int, int>;
  Art art;
  Require(art.Startable(1) && art.Find(1) == nullptr && art.Kept() == nullptr, "nothing yet");
  art.Start(1, [] {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    return std::optional<int>{10};
  });
  Require(!art.Startable(2), "one worker at a time");
  bool made = false;
  const auto *value = art.Get(1, [&] { made = true; return std::optional<int>{11}; }, "test");
  Require(value != nullptr && *value == 10 && !made, "the draw waits for the worker's");
  Require(art.Find(1) != nullptr && !art.Startable(1) && art.Startable(2), "kept, the next key free");
  value = art.Get(2, [] { return std::optional<int>{20}; }, "test");
  Require(value != nullptr && *value == 20 && *art.Kept() == 20, "another key made at the draw");
  Require(art.Get(3, [] { return std::optional<int>{}; }, "test") == nullptr && *art.Kept() == 20,
          "nothing made: nothing drawn, the last kept");
  art.Start(4, [] { return std::optional<int>{40}; });
  for (int i = 0; i < 200 && art.Find(4) == nullptr; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  Require(art.Find(4) != nullptr && *art.Find(4) == 40, "a finished worker's found without waiting");
  // A worker of another key still composing when the draw makes its own:
  // its value never replaces the draw's (english.9).
  art.Start(5, [] {
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    return std::optional<int>{50};
  });
  value = art.Get(6, [] { return std::optional<int>{60}; }, "test");
  Require(value != nullptr && *value == 60, "the draw's own made while a worker composes another key");
  for (int i = 0; i < 200 && !art.Startable(7); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  Require(art.Startable(7) && art.Find(6) != nullptr && *art.Find(6) == 60 && art.Find(5) == nullptr,
          "the older worker's value is dropped, the draw's kept");
}

// The game log's lines from here on (the maps' holds and compositions).
std::mutex gLogMutex;
std::vector<std::string> gLog;
void KeepLogLine(const std::string &line) {
  const std::lock_guard<std::mutex> lock(gLogMutex);
  gLog.push_back(line);
}
unsigned LogLines(const char *text) {
  const std::lock_guard<std::mutex> lock(gLogMutex);
  return unsigned(std::count_if(gLog.begin(), gLog.end(), [&](const std::string &l) { return l.find(text) != l.npos; }));
}
void ClearLog() {
  const std::lock_guard<std::mutex> lock(gLogMutex);
  gLog.clear();
}

// oot3d_saria_maps.h ObserveClouds `drawn` and Prefetch: the clouds composed
// ahead (on another page) are those the world map's first draw shows, and
// the page never composes them again while open. Until that draw the meshes
// hold their constructors' geometry, every cloud out (english.8, int.2: the
// first open composed them again and held the page 38-50 ms). The draw
// parks the visited areas' clouds and both its uploads pass through the
// pages' CopyPositions (the Map pose, the parked clouds collapsed): a
// prediction without them never matched, and english.9 composed the draw's
// and the prediction's in turn every ~150 ms while the page was open.
void TestMapCloudsAhead() {
  using SariaPauseGuest::kMap;
  constexpr std::uint32_t kOwner = 0x08A00000U, kCloudMesh = 0x08A10000U, kCloudModel = 0x08A20000U,
                          kHelper = 0x08A30000U, kDesc = 0x08A40000U, kLive = 0x08A50000U, kBase = 0x08A60000U,
                          kOut = 0x08A70000U, kOffsets = 0x08A80000U, kTexture = 0x14B00000U,
                          kMapModel = 0x08B00000U, kMapMesh = 0x08B10000U, kMapDesc = 0x08B20000U,
                          kMapHelper = 0x08B30000U, kMapLive = 0x08B40000U, kMapBase = 0x08B50000U,
                          kMapOffsets = 0x08B60000U, kMapOut = 0x08B70000U, kSave = 0x00587958U,
                          kCaller = 0x00123450U;
  // The EUR tables 0x004FAEC4 (each cloud's area), 0x004FAEA4 (its bit),
  // 0x004D2448 and 0x004D24C8 (left edges and widths).
  constexpr std::array<std::uint16_t, 16> kAreaOf{2, 8, 7, 4, 3, 14, 13, 12, 15, 11, 10, 6, 9, 0, 5, 1};
  constexpr std::array<std::uint16_t, 16> kAreas{5, 0, 19, 14, 15, 1, 2, 16, 18, 3, 7, 8, 9, 12, 11, 6};
  constexpr std::array<float, 16> kLeft{136, 175, 180, 146, 136, 0, 38, 51, 84, 264, 272, 225, 213, 239, 189, 96};
  constexpr std::array<float, 16> kWidth{42, 38, 72, 48, 68, 80, 72, 68, 104, 56, 48, 48, 96, 40, 48, 160};
  // Visited: the areas of clouds 0 (bit 19) and 6 (bit 12).
  const std::uint32_t visited = (1U << 19) | (1U << 12);
  const auto parked = [&](std::uint32_t q) { return (visited & (1U << kAreas[kAreaOf[q]])) != 0U; };
  const auto putQuads = [](FakeMemory &m, std::uint32_t at, std::uint32_t q, const std::array<float, 12> &p) {
    for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(at + q * 48U + 4U * i, p[i]);
  };
  // The pause on the Items page, the world controller built: its map (quad
  // 0, 320x240, offset 4 down) and 16 clouds hold their constructors'
  // geometry, each cloud at its left edge, out; both models at rest.
  const auto make = [&] {
    auto m = WorldMapMemory();
    m.Words[kItems + 0x34U] = 2U;
    for (const auto &word : kSariaMapsCloudDrawCode) m.Words[word.Address] = word.Word;
    for (std::uint32_t i = 0; i < 8U; ++i) {
      m.Words[0x004FAEC4U + 4U * i] = kAreaOf[2U * i] | (std::uint32_t(kAreaOf[2U * i + 1U]) << 16);
      m.Words[0x004FAEA4U + 4U * i] = kAreas[2U * i] | (std::uint32_t(kAreas[2U * i + 1U]) << 16);
    }
    for (std::uint32_t i = 0; i < 20U; ++i) m.Words[0x0053CB24U + 4U * i] = 1U << i;
    for (std::uint32_t q = 0; q < 16U; ++q) {
      m.PutFloat(0x004D2448U + 4U * q, kLeft[q]);
      m.PutFloat(0x004D24C8U + 4U * q, kWidth[q]);
    }
    m.Words[kSave + 0xF50U] = visited;
    const std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kMapModel + 0xCU + 4U * i, identity[i]);
    for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kCloudModel + 0xCU + 4U * i, identity[i]);
    m.Words[kMap] = kMapMesh, m.Words[kMap + 4U] = kMapModel, m.Words[kMap + 0x10U] = kMapHelper;
    m.Words[kMapModel] = SariaPauseGuest::kModelVtable, m.Words[kMapModel + 4U] = kMapMesh;
    m.Words.try_emplace(kMapModel + 0x1E0U, 0U);
    m.Words[kMapMesh] = kMapDesc, m.Words[kMapDesc + 12U] = 120U, m.Words[kMapMesh + 0x124U] = 0U;
    m.Words[kMapMesh + 0x1A0U] = kMapLive;
    m.Words[kMapHelper] = 30U, m.Words[kMapHelper + 0xCU] = kMapBase, m.Words[kMapHelper + 0x10U] = kMapOut;
    m.Words[kMapHelper + 0x1CU] = kMapOffsets;
    m.PutFloat(kMapOffsets, 0.0F), m.PutFloat(kMapOffsets + 4U, 4.0F);
    for (std::uint32_t q = 0; q < 30U; ++q) {
      const auto uv = q == 0U ? std::array<float, 8>{0, 1, 320.0F / 512, 1, 0, 16.0F / 256, 320.0F / 512, 16.0F / 256}
                              : std::array<float, 8>{.8F, .9F, .9F, .9F, .8F, .8F, .9F, .8F};
      for (std::uint32_t i = 0; i < 8U; ++i) m.PutFloat(kMapLive + 120U * 12U + q * 32U + 4U * i, uv[i]);
      const auto p = q == 0U ? std::array<float, 12>{0, 0, 0, 320, 0, 0, 0, 240, 0, 320, 240, 0} : std::array<float, 12>{};
      putQuads(m, kMapLive, q, p), putQuads(m, kMapBase, q, p), putQuads(m, kMapOut, q, p);
    }
    m.Words[kMap + 0x28U] = kOwner;
    m.Words[kOwner] = kCloudMesh, m.Words[kOwner + 4U] = kCloudModel, m.Words[kOwner + 8U] = kHelper;
    m.Words[kOwner + 0xCU] = 0U, m.Words[kOwner + 0x10U] = 0U;
    m.Words[kHelper] = 16U, m.Words[kHelper + 0xCU] = kBase, m.Words[kHelper + 0x10U] = kOut;
    m.Words[kHelper + 0x1CU] = kOffsets;
    m.Words[kCloudModel] = SariaPauseGuest::kModelVtable, m.Words[kCloudModel + 4U] = kCloudMesh;
    m.Words.try_emplace(kCloudModel + 0x1E0U, 0U);
    m.Words[kCloudMesh] = kDesc, m.Words[kDesc + 12U] = 64U, m.Words[kDesc + 0x1CU] = 0x1E4U;
    m.Words[kCloudMesh + 0x124U] = 0U, m.Words[kCloudMesh + 0x1A0U] = kLive, m.Words[kCloudMesh + 0x158U] = kTexture;
    m.Words[kCloudMesh + 0x15CU] = 256U | (256U << 16), m.Words[kCloudMesh + 0x164U] = 13U;
    for (std::uint32_t i = 0; i < 16384U; ++i) m.Words[kTexture + 4U * i] = i * 2654435761U;
    for (std::uint32_t q = 0; q < 16U; ++q) {
      const float x = kLeft[q], y = 10.0F + 8.0F * float(q);
      const std::array<float, 12> p{x, y, 0, x + kWidth[q], y, 0, x, y + 30.0F, 0, x + kWidth[q], y + 30.0F, 0};
      putQuads(m, kBase, q, p), putQuads(m, kOut, q, p), putQuads(m, kLive, q, p);
      m.PutFloat(kOffsets + 8U * q, 0.0F), m.PutFloat(kOffsets + 8U * q + 4U, 0.0F);
      const std::array<float, 8> uv{0, 1, 1, 1, 0, 0, 1, 0};
      for (std::uint32_t i = 0; i < 8U; ++i) m.PutFloat(kLive + 64U * 12U + q * 32U + 4U * i, uv[i] * 0.25F + 0.0625F * float(q % 4U));
      for (std::uint32_t i = 0; i < 16U; ++i) m.PutFloat(kLive + 64U * 20U + q * 64U + 4U * i, 1.0F);
    }
    return m;
  };
  // The Map page entered: the world draw (0x0042CEEC) writes the map quad's
  // X, the cloud draw (0x002F0E08) each cloud's X and the visited areas'
  // offsets (320 right), 0x002F9A1C adds the offsets, and each upload
  // (0x0036759C) goes through the pages' hook with `upload` (the slide's
  // motion is none on the map page whatever its other parts'). `hook`
  // false: the native copy alone.
  const auto drawWorld = [&](FakeMemory &m, bool mirrored, const SariaPause::Layout &upload, bool hook) {
    m.Words[kItems + 0x34U] = 0U;
    const float left = mirrored ? 320.0F : 0.0F, right = 320.0F - left;
    std::array<float, 12> map{left, 0, 0, right, 0, 0, left, 240, 0, right, 240, 0};
    putQuads(m, kMapBase, 0U, map);
    for (std::uint32_t i = 0; i < 4U; ++i) map[3U * i + 1U] += 4.0F;
    putQuads(m, kMapOut, 0U, map);
    for (std::uint32_t q = 0; q < 16U; ++q) {
      const float d = (160.0F - kLeft[q]) * 2.0F, park = parked(q) ? 320.0F : 0.0F;
      const float x0 = mirrored ? kLeft[q] + d : kLeft[q], x1 = mirrored ? kLeft[q] + (d - kWidth[q]) : kLeft[q] + kWidth[q];
      const float y = 10.0F + 8.0F * float(q);
      putQuads(m, kBase, q, {x0, y, 0, x1, y, 0, x0, y + 30.0F, 0, x1, y + 30.0F, 0});
      m.PutFloat(kOffsets + 8U * q, park);
      putQuads(m, kOut, q, {x0 + park, y, 0, x1 + park, y, 0, x0 + park, y + 30.0F, 0, x1 + park, y + 30.0F, 0});
    }
    if (!hook) {
      for (std::uint32_t i = 0; i < 16U * 12U; ++i) m.Words[kLive + 4U * i] = m.Words[kOut + 4U * i];
      for (std::uint32_t i = 0; i < 30U * 12U; ++i) m.Words[kMapLive + 4U * i] = m.Words[kMapOut + 4U * i];
      return;
    }
    const SariaPause::Motion motion{0.0F, 6.0F, 9.0F, 2.0F, 3.0F};
    Require(SariaPauseDetail::CopyPositions(m, upload, kCloudMesh, kLive, kOut, 16U * 48U, motion, {}) &&
                SariaPauseDetail::CopyPositions(m, upload, kMapMesh, kMapLive, kMapOut, 30U * 48U, motion, {}),
            "the clouds' and the map's uploads go through the pages' hook");
  };
  const auto out = [](const SariaMapsDetail::CloudScene &s) {
    return std::count_if(s.Quads.begin(), s.Quads.end(), [](const auto &q) { return q.P[3] > q.P[0]; });
  };
  const auto layout = SariaPause::DefaultLayout();

  // The keys: the constructors' geometry, the prediction, the native copy
  // alone (what english.9 predicted) and the drawn one.
  auto m = make();
  const auto ahead = SariaMapsDetail::ObserveClouds(m, layout, kCloudModel, true);
  const auto stale = SariaMapsDetail::ObserveClouds(m, layout, kCloudModel, false);
  Require(ahead && stale && out(*stale) == 16 && out(*ahead) == 14 && stale->Key != ahead->Key,
          "before the page's draw the meshes show every cloud; the prediction parks the visited two");
  auto native = make();
  drawWorld(native, false, layout, false);
  const auto unmoved = SariaMapsDetail::ObserveClouds(native, layout, kCloudModel, false);
  auto drawn = make();
  drawWorld(drawn, false, layout, true);
  Require(drawn.Float(kLive + 48U) != native.Float(kLive + 48U), "the upload moves the clouds to the Map pose");
  const auto shown = SariaMapsDetail::ObserveClouds(drawn, layout, kCloudModel, false);
  Require(unmoved && shown && unmoved->Key != shown->Key,
          "the Map pose changes the drawn key (english.9's prediction never matched)");
  Require(shown->Key == ahead->Key && out(*shown) == 14 && !shown->Reflected, "the composition made ahead is the one drawn");
  const auto again = SariaMapsDetail::ObserveClouds(drawn, layout, kCloudModel, true);
  Require(again && again->Key == shown->Key, "after the draw the prediction is unchanged");
  // A mirrored save (+0xE 1): the clouds' and the map's X mirrored by the draw.
  auto mirrored = make();
  mirrored.Words[kSave + 0xCU] |= 1U << 16;
  const auto mirroredAhead = SariaMapsDetail::ObserveClouds(mirrored, layout, kCloudModel, true);
  drawWorld(mirrored, true, layout, true);
  const auto mirroredShown = SariaMapsDetail::ObserveClouds(mirrored, layout, kCloudModel, false);
  Require(mirroredAhead && mirroredShown && mirroredShown->Reflected && mirroredAhead->Key == mirroredShown->Key,
          "a mirrored save's map and clouds predicted");
  auto otherCode = make();
  otherCode.Words[0x002F0E6CU] = 0U;
  Require(!SariaMapsDetail::ObserveClouds(otherCode, layout, kCloudModel, true) &&
              SariaMapsDetail::ObserveClouds(otherCode, layout, kCloudModel, false),
          "another cloud draw: nothing made ahead, the draw still composes its own");

  // The pause, frame by frame: each routed frame's prefetch (Advance) and
  // the clouds' draw on the Map page. Frames go on while `until` holds (at
  // most ~20 s), then `more` frames.
  GameLog().Attach(KeepLogLine);
  oot3d::recomp::a32::GuestState state{};
  const SariaMapsFrame routed{layout, true, true, 1.0F, {}};
  const auto frames = [&](SariaMaps &maps, FakeMemory &mem, bool draw, const std::function<bool()> &until, int more) {
    for (int i = 0; i < 2000 && (until() || more-- > 0); ++i) {
      maps.Advance(mem, layout, 1.0F, true, false, 1.0F / 60.0F);
      if (draw) {
        maps.BeginFrame();
        maps.BeginRoute();
        state.r[0] = kCloudModel, state.r[14] = kCaller;
        (void)maps.Execute(kSariaMapsModelDrawPc, state, mem, routed);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
  };
  const auto composing = [] { return LogLines("clouds composed ahead") == 0U; };
  const auto never = [] { return false; };
  // english.11: made ahead on the Items page, its tint too; the Map page's
  // first frame and every later one draw it.
  {
    ClearLog();
    auto mem = make();
    SariaMaps maps;
    frames(maps, mem, false, composing, 30);
    drawWorld(mem, false, layout, true);
    frames(maps, mem, true, never, 30);
    Require(LogLines("clouds composed ahead in") == 1U && LogLines("(14 of 16 out)") == 1U,
            "the clouds composed ahead once, the visited two parked");
    Require(LogLines("held the page") == 0U, "the first open draws the clouds made ahead: nothing held");
  }
  // A draw the prediction misses (its upload moved by a pose the prediction
  // does not know), the page entered while the prediction composes: the
  // draw composes its own once and keeps it, through a page change too
  // (english.9: 263 holds in 39 s).
  {
    ClearLog();
    auto mem = make();
    auto other = layout;
    other.Parts[SariaPause::Map].Y += 6.0F;
    SariaMaps maps;
    frames(maps, mem, false, never, 1);
    drawWorld(mem, false, other, true);
    const auto predicted = SariaMapsDetail::ObserveClouds(mem, layout, kCloudModel, true);
    const auto missed = SariaMapsDetail::ObserveClouds(mem, layout, kCloudModel, false);
    Require(predicted && missed && predicted->Key != missed->Key, "the draw's key is not the prediction's");
    frames(maps, mem, true, composing, 30);
    mem.Words[kItems + 0x34U] = 2U;
    frames(maps, mem, false, never, 10);
    mem.Words[kItems + 0x34U] = 0U;
    frames(maps, mem, true, never, 10);
    Require(LogLines("clouds composed ahead in") == 1U, "the prediction composed once");
    Require(LogLines("clouds held the page") == 1U && LogLines("clouds tint held the page") == 1U,
            "the draw composed its own once and kept it");
  }
}

// pause_description.h: built and revealed in one update.
void TestDescription() {
  using SariaPauseGuest::kMessage;
  auto m = PauseMemory();
  m.Words[kMessage] = 0x004ED0A0U;
  m.Words[kMessage + 0xCU] = 1U;
  m.Words[kMessage + 0xF40U] = 0x705U;
  m.Words[kMessage + 0xF38U] = 3U;
  m.Words[kMessage + 0xEB4U] = 0U;
  m.Words[kMessage + 0xFA4U] = 3U;
  m.Words[kMessage + 0xFC8U] = 0x0101U;
  m.Words[kMessage + 0xFCCU] = 5U;
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kMessage, state.r[13] = 0x0FFFF000U;
  Require(!pause.Execute(kSariaDescriptionUpdatePc, state, m, true), "the update runs natively");
  state.r[4] = kMessage, state.r[13] -= 24U;
  state.r[0] = kMessage + 0xEACU, state.r[1] = 2U;
  (void)pause.Execute(kSariaDescriptionRevealPc, state, m, true);
  Require(state.r[1] == 4096U, "the whole text a reveal tick");
  Require(pause.Execute(kSariaDescriptionEpiloguePc, state, m, true) ==
              std::optional<std::uint32_t>{kSariaDescriptionDispatchPc},
          "preparation runs again in this update");
  m.Words[kMessage + 0xF38U] = 13U;
  (void)pause.Execute(kSariaDescriptionDispatchPc, state, m, true);
  Require(m.Words[kMessage + 0xFA4U] == 1U, "the replacement wait cut to one update");
  Require(pause.Execute(kSariaDescriptionCleanupPc, state, m, true) ==
                  std::optional<std::uint32_t>{kSariaDescriptionCleanupCall} &&
              state.r[14] == kSariaDescriptionEpiloguePc && state.r[0] == kMessage + 0x44U &&
              m.Words[kMessage + 0xFC8U] == 0x0100U && m.Words[kMessage + 0xFCCU] == 0U,
          "the cleanup called with the frame kept");
  m.Words[kMessage + 0xF38U] = 5U;
  Require(!pause.Execute(kSariaDescriptionEpiloguePc, state, m, true), "a waiting text returns");
  state.r[0] = kMessage + 0xEACU, state.r[1] = 2U;
  (void)pause.Execute(kSariaDescriptionRevealPc, state, m, true);
  Require(state.r[1] == 2U, "the next update's reveal is its own");
  // Dialogue keeps its pace.
  m.Words[kMessage + 0xF40U] = 0x1000U;
  state.r[0] = kMessage, state.r[13] = 0x0FFFF000U;
  (void)pause.Execute(kSariaDescriptionUpdatePc, state, m, true);
  state.r[0] = kMessage + 0xEACU, state.r[1] = 2U;
  (void)pause.Execute(kSariaDescriptionRevealPc, state, m, true);
  Require(state.r[1] == 2U, "other messages type out");
}

} // namespace

// pause_input.h: R from Items touches the hidden Map tab, the outward R on
// the map is swallowed; remapped (the default bindings with Bumpers) the
// controller's L/R are the pages' and its ZL/ZR the I (3DS ZR) / II (3DS ZL)
// slots.
void TestMenuInput() {
  using In = SariaPauseMenuInput;
  // The default bindings' bits of the controller's buttons.
  constexpr std::uint32_t kL = In::Zl, kR = In::Zr, kZl = In::L, kZr = In::R;
  auto m = PauseMemory();
  In input;
  // The pages open with the shoulders up (a shoulder held as the mapping
  // changes is held from the guest and does not page).
  std::uint32_t buttons = kR;
  Require(!input.Filter(m, buttons, true, true) && buttons == 0U, "a shoulder held as the pages open");
  buttons = 0U;
  input.Filter(m, buttons, true, true);
  buttons = kR;
  auto touch = input.Filter(m, buttons, true, true);
  Require(touch == std::optional<std::uint16_t>{170U} && buttons == 0U, "R from Items touches the Map tab");
  for (int i = 0; i < 9; ++i) buttons = kR, touch = input.Filter(m, buttons, true, true);
  Require(touch && buttons == 0U, "the touch holds ten polls, R kept from the guest");
  m.Words[kItems + 0x34U] = 0U;  // the map is open
  buttons = kR;
  Require(!input.Filter(m, buttons, true, true) && buttons == 0U, "the map swallows an outward R");
  buttons = 0U;
  input.Filter(m, buttons, true, true);
  buttons = kL;
  Require(input.Filter(m, buttons, true, true) == std::optional<std::uint16_t>{220U}, "L from the map touches Items");
  In slots;
  buttons = 0U;
  slots.Filter(m, buttons, true, true);
  buttons = kZl;
  Require(!slots.Filter(m, buttons, true, true) && buttons == In::Zr, "ZL is slot I's (3DS ZR)");
  buttons = 0U;
  slots.Filter(m, buttons, true, true);
  buttons = kZr;
  Require(!slots.Filter(m, buttons, true, true) && buttons == In::Zl, "ZR is slot II's (3DS ZL)");
  m.Words[kUi + 0x14U] = 0U;
  buttons = kZr;
  Require(!slots.Filter(m, buttons, true, true) && buttons == 0U, "closing holds the moved shoulder");
  buttons = 0U;
  slots.Filter(m, buttons, true, true);
  buttons = kZr;
  Require(!slots.Filter(m, buttons, true, true) && buttons == kZr, "gameplay keeps its buttons");
  In custom;
  m.Words[kUi + 0x14U] = 1U;
  m.Words[kItems + 0x34U] = 2U;
  buttons = In::R;
  Require(custom.Filter(m, buttons, true, false) == std::optional<std::uint16_t>{170U},
          "other bindings: the 3DS R pages");
}

// pause_header.h: the tiled header across the wide view, in the routed
// page's units, tinted; its slide.
void TestHeader() {
  GuestUi::QuadGeometry<SariaPauseDetail::kHeaderQuads> g;
  const std::array<float, 8> atlas{0.5F, 0.25F, 0.75F, 0.25F, 0.5F, 0.5F, 0.75F, 0.5F};
  Require(SariaPauseDetail::HeaderGeometry(g, -11.0F, atlas) && g.Count == SariaPauseDetail::kHeaderQuads,
          "the header's tiles");
  // (left, bottom) of the first tile: upper-screen (-120, 29).
  Require(Near(g.Positions[0], 160.0F + (-120.0F - 200.0F) / 0.8F) &&
              Near(g.Positions[1], 120.0F + (29.0F - 138.0F) / 0.8F),
          "the first tile in page units");
  const unsigned last = (SariaPauseDetail::kHeaderQuads - 1U) * 12U;
  Require(Near(g.Positions[last + 6], 160.0F + (520.0F - 200.0F) / 0.8F), "the last tile ends at 520");
  Require(Near(g.Colors[0], SariaPauseDetail::kHeaderTint[0]) && Near(g.Colors[3], 1.0F), "tinted, opaque");
  Require(Near(SariaPauseDetail::HeaderOffset(0.0F), -40.0F) && Near(SariaPauseDetail::HeaderOffset(1.0F), 0.0F),
          "the slide's travel");
}

// oot3d_saria_pause_buttons.h: which controller pair pages, on the Switch
// (SDL's shoulders are ZL/ZR) and elsewhere.
void TestPauseButtons() {
  using B = ThreeDsRecomp::Input::GamepadButton;
  using Choice = SariaPauseButtons;
  // The game's L, R, ZL, ZR on the Switch defaults (L/R on ZL/ZR, ZL/ZR on L/R).
  constexpr std::array<B, 4> defaults{B::LeftShoulder, B::RightShoulder, B::LeftTrigger, B::RightTrigger};
  constexpr std::array<B, 4> swapped{B::LeftTrigger, B::RightTrigger, B::LeftShoulder, B::RightShoulder};
  const auto labels = [](const SariaPauseControls &c) {
    return std::array{SwitchButtonLabel(c.PageLeft, c.ShouldersAreZlZr), SwitchButtonLabel(c.PageRight, c.ShouldersAreZlZr),
                      SwitchButtonLabel(c.EquipI, c.ShouldersAreZlZr), SwitchButtonLabel(c.EquipII, c.ShouldersAreZlZr)};
  };
  using L4 = std::array<std::string_view, 4>;
  auto c = ResolveSariaPauseControls(defaults, Choice::Triggers, true);
  Require(!c.Remap && labels(c) == L4{"ZL", "ZR", "R", "L"}, "default: the triggers page, R/L equip to I/II");
  c = ResolveSariaPauseControls(defaults, Choice::Bumpers, true);
  Require(c.Remap && labels(c) == L4{"L", "R", "ZL", "ZR"}, "Bumpers: SariaUI's L/R pages, ZL/ZR I/II");
  c = ResolveSariaPauseControls(swapped, Choice::Triggers, true);
  Require(c.Remap && labels(c) == L4{"ZL", "ZR", "L", "R"}, "swapped bindings, Triggers: still the triggers page");
  c = ResolveSariaPauseControls(swapped, Choice::Bumpers, true);
  Require(!c.Remap && labels(c) == L4{"L", "R", "ZR", "ZL"}, "swapped bindings, Bumpers: native");
  // Elsewhere a shoulder is L/R and a trigger ZL/ZR.
  constexpr std::array<B, 4> pc{B::LeftTrigger, B::RightTrigger, B::LeftShoulder, B::RightShoulder};
  c = ResolveSariaPauseControls(pc, Choice::Triggers, false);
  Require(!c.Remap && labels(c) == L4{"ZL", "ZR", "R", "L"}, "PC defaults: the triggers page");
  // Other bindings: whatever is on the game's L/R pages, either choice.
  constexpr std::array<B, 4> custom{B::X, B::Y, B::LeftTrigger, B::RightTrigger};
  for (const auto choice : {Choice::Triggers, Choice::Bumpers}) {
    c = ResolveSariaPauseControls(custom, choice, true);
    Require(!c.Remap && labels(c) == L4{"X", "Y", "R", "L"}, "other bindings keep the game's L/R");
  }

  // The Triggers default through the input: no remap, the 3DS L/R (ZL/ZR)
  // page and the 3DS ZR (R) reaches the guest as slot I's.
  using In = SariaPauseMenuInput;
  auto m = PauseMemory();
  In input;
  std::uint32_t buttons = In::R;
  Require(input.Filter(m, buttons, true, false) == std::optional<std::uint16_t>{170U} && buttons == 0U,
          "ZR from Items touches the Map tab");
  In slots;
  buttons = In::Zr;
  Require(!slots.Filter(m, buttons, true, false) && buttons == In::Zr, "R is slot I's (3DS ZR)");
  buttons = 0U;
  slots.Filter(m, buttons, true, false);
  buttons = In::Zl;
  Require(!slots.Filter(m, buttons, true, false) && buttons == In::Zl, "L is slot II's (3DS ZL)");
  // Switching to Bumpers while R is held: held until released.
  buttons = In::Zl;
  Require(!slots.Filter(m, buttons, true, true) && buttons == 0U, "a changed choice holds the shoulders");

  // The file: "bumpers"; none, or anything else, the default.
  const auto dir = std::filesystem::temp_directory_path() / "oot3d_saria_pause_buttons_test";
  std::filesystem::remove_all(dir);
  Require(ReadSariaPauseButtons(dir) == Choice::Triggers, "no file: Triggers");
  Require(SaveSariaPauseButtons(dir, Choice::Bumpers) && ReadSariaPauseButtons(dir) == Choice::Bumpers,
          "Bumpers saved");
  Require(SaveSariaPauseButtons(dir, Choice::Triggers) &&
              !std::filesystem::exists(dir / kSariaPauseButtonsConfigName) &&
              ReadSariaPauseButtons(dir) == Choice::Triggers,
          "Triggers removes the file");
  Require(ParseSariaPauseButtons("x") == Choice::Triggers, "an unknown word is the default");
  std::filesystem::remove_all(dir);
}

void TestPrompts() {
  using namespace SariaPausePrompts;
  using B = ThreeDsRecomp::Input::GamepadButton;
  auto m = PauseMemory();
  Require(CurrentPage(m) == Page::Items, "the Items page's prompts");
  const auto triggers = ResolveSariaPauseControls(
      {B::LeftShoulder, B::RightShoulder, B::LeftTrigger, B::RightTrigger}, SariaPauseButtons::Triggers, true);
  const auto items = LayoutFor(Page::Items, triggers);
  Require(items.RowCount == kRowCount && items.Arrow == 1 && items.ArrowText == "Map" &&
              items.ArrowButton.Shape == Glyph::Shoulder && items.ArrowButton.Label == "ZR",
          "Items: the row, ZR > Map");
  const auto &tabs = items.Row[0];
  Require(tabs.Text == "Change tab" && tabs.Buttons[0].Shape == Glyph::Shoulder && tabs.Buttons[0].Label == "ZL" &&
              tabs.Buttons[1].Label == "ZR",
          "ZL / ZR Change tab");
  Require(items.Row[3].Buttons[0].Label == "R" && items.Row[3].Text == "- Equip to I" &&
              items.Row[4].Buttons[0].Label == "L" && items.Row[4].Text == "- Equip to II",
          "R - Equip to I, L - Equip to II: the slot bar's names");
  const auto map = LayoutFor(Page::Map, triggers);
  Require(map.RowCount == 0U && map.ColumnCount == 2U && map.Arrow == -1 && map.ArrowButton.Label == "ZL",
          "Map: the column, < ZL Items");
  Require(LayoutFor(Page::Gear, triggers).Arrow == 0, "Gear: no arrow");
  const auto bumpers = ResolveSariaPauseControls(
      {B::LeftShoulder, B::RightShoulder, B::LeftTrigger, B::RightTrigger}, SariaPauseButtons::Bumpers, true);
  const auto original = LayoutFor(Page::Gear, bumpers);
  Require(original.Row[0].Buttons[0].Label == "L" && original.Row[0].Buttons[1].Label == "R" &&
              original.Row[3].Buttons[0].Label == "ZL" && original.Row[3].Text == "- Equip to I" &&
              original.Row[4].Buttons[0].Label == "ZR" && original.Row[4].Text == "- Equip to II",
          "Bumpers: L / R Change tab, ZL - Equip to I, ZR - Equip to II");
  Require(LayoutFor(Page::Items, bumpers).ArrowButton.Label == "R" && LayoutFor(Page::Map, bumpers).ArrowButton.Label == "L",
          "Bumpers: R > Map, < L Items");
  // Swap shoulders / triggers: the buttons follow the swap, the slots stay I / II.
  const auto swapped = LayoutFor(Page::Items, ResolveSariaPauseControls({B::LeftTrigger, B::RightTrigger, B::LeftShoulder,
                                                                          B::RightShoulder},
                                                                         SariaPauseButtons::Triggers, true));
  Require(swapped.Row[3].Buttons[0].Label == "L" && swapped.Row[3].Text == "- Equip to I" &&
              swapped.Row[4].Buttons[0].Label == "R" && swapped.Row[4].Text == "- Equip to II",
          "swapped: the swapped buttons, Equip to I / II");
  const auto face = ResolveSariaPauseControls({B::X, B::Y, B::LeftTrigger, B::RightTrigger}, SariaPauseButtons::Triggers, true);
  Require(LayoutFor(Page::Items, face).Row[0].Buttons[0].Shape == Glyph::Round, "a face button's glyph");

  // The slots named as on the HUD and the slot bar (its R / L art there):
  // one prompt, the buttons as text.
  auto named = triggers;
  named.ShoulderSlots = true;
  const auto shoulders = LayoutFor(Page::Items, named);
  Require(shoulders.RowCount == kRowCount - 1U && shoulders.Row[3].Buttons[0].Shape == Glyph::None &&
              shoulders.Row[3].Buttons[0].Label == "R" && shoulders.Row[3].Buttons[1].Label == "L" &&
              shoulders.Row[3].Text == "- Equip to R / L" && shoulders.Row[2].Text == "Return",
          "R / L - Equip to R / L");
  auto namedBumpers = bumpers;
  namedBumpers.ShoulderSlots = true;
  const auto bumperNames = LayoutFor(Page::Gear, namedBumpers);
  Require(bumperNames.Row[3].Buttons[0].Label == "ZL" && bumperNames.Row[3].Buttons[1].Label == "ZR" &&
              bumperNames.Row[3].Text == "- Equip to R / L",
          "Bumpers: ZL / ZR - Equip to R / L");
  named.SwappedSlots = {true, true};
  Require(LayoutFor(Page::Items, named).Row[3].Text == "- Equip to ZR / ZL" &&
              ShoulderEquipText({true, false}) == "- Equip to ZR / L" &&
              ShoulderEquipText({false, true}) == "- Equip to R / ZL",
          "Swap shoulders / triggers: the slots read ZR / ZL as on the HUD");
  auto namedSideways = triggers;
  namedSideways.ShoulderSlots = namedSideways.Sideways = true;
  Require(LayoutFor(Page::Items, namedSideways).Row[3].Text == "Equip to I", "a sideways Joy-Con keeps I / II");

  // A sideways Joy-Con (no R/L, no D-pad): its own buttons, never R or L.
  auto sideways = triggers;
  sideways.Sideways = true;
  const auto joyCon = LayoutFor(Page::Items, sideways);
  const auto is = [](const Button &b, Glyph shape, std::string_view label, bool held) {
    return b.Shape == shape && b.Label == label && b.Held == held;
  };
  Require(is(joyCon.Row[0].Buttons[0], Glyph::Shoulder, "SL", false) &&
              is(joyCon.Row[0].Buttons[1], Glyph::Shoulder, "SR", false) && is(joyCon.ArrowButton, Glyph::Shoulder, "SR", false),
          "sideways: SL / SR Change tab, SR > Map");
  Require(is(joyCon.Row[3].Buttons[0], Glyph::Round, "Y", true) && joyCon.Row[3].Text == "Equip to I" &&
              is(joyCon.Row[4].Buttons[0], Glyph::Round, "X", true) && joyCon.Row[4].Text == "Equip to II",
          "sideways: stick click + Y Equip to I, stick click + X Equip to II (MapSidewaysJoyCon)");
  Require(is(LayoutFor(Page::Map, sideways).ArrowButton, Glyph::Shoulder, "SL", false), "sideways: < SL Items");
  for (const auto &p : joyCon.Row)
    for (const auto &b : p.Buttons)
      Require(b.Label != "R" && b.Label != "L" && b.Label != "ZR" && b.Label != "ZL", "sideways: no R/L/ZR/ZL button");
  auto sidewaysBumpers = bumpers;
  sidewaysBumpers.Sideways = true;
  const auto joyConBumpers = LayoutFor(Page::Gear, sidewaysBumpers);
  Require(is(joyConBumpers.Row[0].Buttons[0], Glyph::Round, "X", true) &&
              is(joyConBumpers.Row[0].Buttons[1], Glyph::Round, "Y", true) &&
              is(joyConBumpers.Row[3].Buttons[0], Glyph::Shoulder, "SL", false) &&
              joyConBumpers.Row[3].Text == "Equip to I" &&
              is(joyConBumpers.Row[4].Buttons[0], Glyph::Shoulder, "SR", false),
          "sideways, Bumpers: stick + X / Y Change tab, SL Equip to I, SR Equip to II");
  m.Words[kItems + 0x34U] = 0U;
  Require(CurrentPage(m) == Page::None, "no page while the next builds");
}

// The save question open (page 2, state 3: selectable, Save chosen), its
// atlas mesh (78 quads) with every quad at the origin but the Save stone
// (quad 6), the Options button (18) and a parked Don't Save stone (10).
FakeMemory SaveMemory() {
  using SariaSave::kOwner;
  auto m = PauseMemory();
  m.Words[kItems + 0x34U] = 0U;
  m.Words[kOwner + 0x28U] = 2U;
  m.Words[kOwner + 0x24U] = 3U;
  m.Words[kOwner + 0x2CU] = 9U;
  m.Words[kOwner + 0x34U] = 1U;
  m.Words[kOwner + 0x38U] = 0U;
  m.Words[kOwner] = kMesh;
  m.Words[kMesh] = kDescriptor;
  m.Words[kDescriptor + 0xCU] = 78U * 4U;
  m.Words[kDescriptor + 0x1CU] = 0U;
  m.Words[kMesh + 0x124U] = 0U;
  m.Words[kMesh + 0x128U] = 2U;
  m.Words[kMesh + 0x1A0U + 4U] = kBuffer;
  for (std::uint32_t i = 0; i < 78U * 28U; ++i) m.Words[kBuffer + 4U * i] = 0U;
  for (std::uint32_t i = 0; i < 78U * 12U; ++i) m.PutFloat(kSource + 4U * i, 0.0F);
  const auto put = [&](unsigned q, float x0, float y0, float x1, float y1) {
    const std::array<float, 12> v{x0, y0, 0, x1, y0, 0, x0, y1, 0, x1, y1, 0};
    for (unsigned i = 0; i < 12U; ++i) m.PutFloat(kSource + q * 48U + i * 4U, v[i]);
  };
  put(6U, 164, 96, 284, 144);
  put(10U, 400, 96, 520, 144);
  put(18U, 100, 200, 220, 236);
  return m;
}

void TestSaveMenu() {
  using SariaSave::kOwner;
  auto m = SaveMemory();
  SariaPauseRuntime pause;
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kMesh, state.r[1] = 78U * 48U, state.r[2] = kSource;
  Require(!pause.Execute(kSariaPausePositionsPc, state, m, true) && state.r[1] == 0U, "the save atlas is ours");
  // Save stone: its pose (0, -12.7, 0.91) about (224, 120); the y offset is
  // in upper-screen units (/0.8 in the page's).
  Require(Near(m.Float(kBuffer + 6U * 48U), 224.0F - 60.0F * 0.91F) &&
              Near(m.Float(kBuffer + 6U * 48U + 4U), 120.0F - 24.0F * 0.91F - 12.7F / 0.8F),
          "the Save stone moved with its pose");
  const auto collapsed = [&](unsigned q) {
    return m.Float(kBuffer + q * 48U + 12U) == m.Float(kBuffer + q * 48U) &&
           m.Float(kBuffer + q * 48U + 36U) == m.Float(kBuffer + q * 48U);
  };
  Require(collapsed(18U), "the Options button is hidden");
  Require(collapsed(10U), "a parked stone stays hidden");
  Require(!collapsed(6U), "the Save stone is drawn");
  // Opening (state 0, first tick): the stones start 18 lower and transparent.
  m.Words[kOwner + 0x24U] = 0U;
  m.Words[kOwner + 0x2CU] = 1U;
  state.r[0] = kMesh, state.r[1] = 78U * 48U, state.r[2] = kSource;
  (void)pause.Execute(kSariaPausePositionsPc, state, m, true);
  Require(Near(m.Float(kBuffer + 6U * 48U + 4U), 120.0F - 24.0F * 0.91F - 12.7F / 0.8F + 18.0F),
          "the stones rise from 18 below");
  const auto animation = SariaSave::CurrentAnimation(m);
  Require(animation.Buttons == 0.0F && animation.Prompt == 0.0F, "and fade in with the prompt");
  Require(Near(SariaSave::BackdropOpacity(m, SariaSave::DefaultLayout()), 0.0F), "the backdrop fades in with them");
  m.Words[kOwner + 0x24U] = 3U;
  m.Words[kOwner + 0x2CU] = 9U;
  Require(Near(SariaSave::BackdropOpacity(m, SariaSave::DefaultLayout()), 1.0F - 0.3F * 0.55F),
          "the settled backdrop: the native tint and the darkness in one");
  Require(pause.Routable(m) && SariaPausePrompts::CurrentPage(m) == SariaPausePrompts::Page::Save &&
              SariaPausePrompts::Opacity(m, SariaPausePrompts::Page::Save) == 1.0F,
          "A Select / B Back");
  Require(SariaPausePrompts::LayoutFor(SariaPausePrompts::Page::Save, SariaPauseControls{}).ColumnCount == 2U,
          "stacked at the bottom right");
  m.Words[kOwner + 0x24U] = 8U;
  Require(SariaPausePrompts::Opacity(m, SariaPausePrompts::Page::Save) == 0.0F, "no prompts while saving");
  m.Words[kOwner + 0x24U] = 3U;

  // In the routed draw: the brown background collapsed, the prompt's text
  // scaled with its box about (160, 24).
  oot3d::recomp::a32::ExecutionResult result{};
  pause.ObserveTarget(0x400U, true);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  Require(pause.Drawing(), "the save menu is drawn");
  constexpr std::uint32_t kBackground = 0x08A00000U, kText = 0x08A10000U, kTextModel = 0x08A20000U;
  m.Words[kUi + 0x10U] = kBackground;
  PutIdentityView(m);
  Require(pause.TransformModelView(m, kView, kBackground) && m.Float(kView) == 0.0F && m.Float(kView + 20U) == 0.0F,
          "no brown background under the save menu");
  m.Words[kOwner + 0x1CU] = kText;
  m.Words[kText + 0x40U] = 1U;
  m.Words[kText + 0x10U] = kTextModel;
  PutIdentityView(m);
  Require(pause.TransformModelView(m, kView, kTextModel), "the prompt's text");
  Require(Near(m.Float(kView), 0.64F * 0.84F) && Near(m.Float(kView + 20U), 0.8F * 0.84F), "at the prompt box's scale");
  pause.EndRoute();
  // No page title over it.
  m.Words[SariaPauseGuest::kAction + 0x28U] = kModel;
  PutIdentityView(m);
  Require(pause.TransformModelView(m, kView, kModel) && m.Float(kView) == 0.0F, "no page title");

  // The pause's native tint returns at once while the backdrop stands for it.
  state = {};
  state.r[14] = SariaSave::kNativeTintReturn;
  Require(pause.Execute(SariaSave::kFullscreenRect, state, m, true) == SariaSave::kNativeTintReturn,
          "the native tint is skipped");
  state.r[14] = 0x00300624U;
  Require(!pause.Execute(SariaSave::kFullscreenRect, state, m, true), "other fullscreen rectangles are drawn");

  // Quit: the controller gone (state 16) while the scene fades out; before
  // the scene's own rectangle, one of the settled darkness is queued.
  constexpr std::uint32_t kRect = 0x08B00000U;
  m.Words[kOwner + 0x28U] = 0U;
  m.Words[kOwner + 0x24U] = 16U;
  m.Words[SariaSave::kSceneFade] = 1U;
  m.Words[kPlay + 0x100U] = 0x203U;
  m.Words[kPlay + 0x5C2CU] = 20U << 8;
  m.Words[kPlay + 0x5C74U] = 2U << 16;
  m.Words[SariaSave::kQueue + 8U] = 0U;
  m.Words[SariaSave::kQueue + 0x14U + 16U] = 0U;
  m.Words[SariaSave::kQueue + 0x24U] = 0U;
  m.Words[SariaSave::kQueue + 0xF4U] = kRect;
  m.Words[kRect] = SariaSave::kModelVtable;
  for (std::uint32_t at = 0x0FFFEFF0U; at < 0x0FFFF000U; at += 4U) m.Words[at] = 0U;
  Require(SariaSave::QuitTransition(m), "quitting");
  // Its routed draw (the backdrop) keeps the brown background collapsed: with
  // no save page, Items or Gear open, its pose was the map page's left
  // background, a full-size panel at the lower left (user, 0.2.9).
  m.Words[SariaPauseGuest::kMenuCounter] = 0U;
  for (const bool half : {false, true}) {
    pause.SetSplitHalf(half);
    pause.ObserveTarget(0x400U, pause.Routable(m));
    (void)pause.ExecuteRoute(m, state, &result, nullptr);
    (void)pause.ExecuteRoute(m, state, &result, nullptr);
    Require(pause.Drawing(), "the quit blackout's backdrop is drawn");
    PutIdentityView(m);
    Require(pause.TransformModelView(m, kView, kBackground) && m.Float(kView) == 0.0F && m.Float(kView + 20U) == 0.0F,
            "no brown background in a corner after Quit");
    pause.EndRoute();
  }
  pause.SetSplitHalf(false);
  state = {};
  state.r[0] = SariaSave::kQueue, state.r[13] = 0x0FFFF000U, state.r[7] = 77U;
  Require(pause.Execute(SariaSave::kQuitUpdatePc, state, m, true) == SariaSave::kFullscreenRect,
          "a fullscreen rectangle queued first");
  Require(state.r[1] == 4U && state.r[2] == 0x0FFFEFF0U && state.r[14] == SariaSave::kQuitUpdatePc &&
              Near(m.Float(0x0FFFEFFCU), 1.0F - 0.3F * 0.55F),
          "in pass 4, black at the settled darkness, returning to the update");
  Require(!pause.Execute(SariaSave::kQuitUpdatePc, state, m, true) && state.r[13] == 0x0FFFF000U &&
              state.r[0] == SariaSave::kQueue && state.r[7] == 77U,
          "then the update runs with its own state");
  // Once the scene fade's own rectangle is queued, it carries the darkness.
  m.Words[SariaSave::kQueue + 8U] = 1U;
  m.Words[SariaSave::kQueue + 0x14U + 16U] = 1U;
  m.Words[SariaSave::kQueue + 0x214U + 4U * 0x60U] = kRect;
  const std::array<float, 6> rect{200, 120, 0, 400, 240, 1};
  for (unsigned i = 0; i < 6U; ++i) m.PutFloat(kRect + 0x3CU + i * 4U, rect[i]);
  for (unsigned i = 0; i < 4U; ++i) m.PutFloat(kRect + 0xF0U + i * 4U, i == 3U ? 0.5F : 0.0F);
  Require(!pause.Execute(SariaSave::kQuitUpdatePc, state, m, true), "the scene's rectangle is reused");
  const float base = 1.0F - 0.3F * 0.55F;
  Require(Near(m.Float(kRect + 0xFCU), base + (1.0F - base) * 0.5F), "continuing from the menu's darkness");
}

// save_loading.h: the throbber's art, its three layers and its fade; the
// save menu draws it while it writes.
void TestThrobber() {
  using namespace SariaSaveLoading;
  std::vector<std::uint8_t> file(72U + 64U * 64U * 2U, 0U);
  const auto put = [&](std::size_t at, std::uint32_t v) {
    for (unsigned i = 0; i < 4U; ++i) file[at + i] = std::uint8_t(v >> (8U * i));
  };
  put(0, 0x62787463U), put(4, std::uint32_t(file.size())), put(8, 1U), put(20, 72U);
  put(44, 64U | (64U << 16)), put(48, 0x80336752U), put(72, 0xA1B2C3D4U);
  const auto pixels = MakePixels(file);
  Require(pixels.size() == 2048U && pixels[0] == 0xA1B2C3D4U, "the throbber's RGBA4 words");
  file.pop_back();
  Require(MakePixels(file).empty(), "another file is refused");
  const auto g = Draw(0, 1.0F, {});
  Require(g.Count == 3U && Near(g.Positions[0], 372.0F) && Near(g.Positions[1], 212.0F) && Near(g.Positions[3], 388.0F) &&
              Near(g.Positions[7], 228.0F),
          "three layers over the game's icon rectangle");
  Require(Near(g.Colors[3], 1.0F) && Near(g.Colors[16U + 3U], 0.0F) && Near(g.Colors[32U + 3U], 0.0F),
          "staggered pulses");
  Require(Near(g.Uvs[0], 0.5F / 64.0F) && Near(g.Uvs[1], 63.5F / 64.0F), "the small icon's cell");
  const auto posed = Draw(0, 1.0F, {25.8F, 5.0F, 0.87F});
  Require(Near(posed.Positions[0], 380.0F + 25.8F - 8.0F * 0.87F), "at the HUD layout's LoadingIcon pose");
  Fade f;
  Require(f.Advance(0, 1U, true, true) == 0.0F && Near(f.Advance(40000, 1U, true, true), 0.5F) &&
              Near(f.Advance(80000, 1U, true, true), 1.0F),
          "in over 80 ms");
  Require(Near(f.Advance(130000, 1U, true, false), 0.5F) && f.Advance(140000, 1U, false, false) == 0.0F,
          "out over 100 ms, gone with the menu");
  // The save menu writing: the throbber in its routed page pass.
  auto m = SaveMemory();
  m.Words[SariaSave::kOwner + 4U] = kModel;
  m.Words[kModel] = SariaPauseGuest::kModelVtable;
  m.Words[kModel + 4U] = kMesh;
  m.Words[kModel + 0x1DCU] = 0x084B0000U;
  m.Words[SariaSave::kOwner + 0x24U] = 8U;
  SariaPauseRuntime pause;
  pause.SetThrobber(std::vector<std::uint32_t>(2048U, 0U), {});
  oot3d::recomp::a32::GuestState state{};
  oot3d::recomp::a32::ExecutionResult result{};
  pause.ObserveTarget(0x400U, true);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  (void)pause.ExecuteRoute(m, state, &result, nullptr);
  state.r[4] = 0x77U;
  Require(!pause.Execute(kSariaPauseHeaderPc, state, m, true), "its fade starts at nothing");
  std::this_thread::sleep_for(std::chrono::milliseconds(5));
  Require(pause.Execute(kSariaPauseHeaderPc, state, m, true) == GuestUi::kLinearAllocate &&
              state.r[14] == kSariaPauseHeaderPc,
          "then its mesh, its calls returning after the page draws");
  state.r[0] = 0U;
  Require(!pause.Execute(kSariaPauseHeaderPc, state, m, true) && state.r[4] == 0x77U,
          "a failed allocation ends it, the block runs with its registers");
}

// The Game Over menu (death_menu.h): the controller open in `menuState`
// with the Save stone (pane 25), the message (90) and the title.
constexpr std::uint32_t kDeathOwner = 0x08700000U, kDeathPlay = 0x08780000U, kTitlePane = 0x08790000U;
constexpr std::uint32_t kStone = 0x08710000U, kText = 0x08711000U, kBox = 0x08712000U;
constexpr std::uint32_t kStoneModel = 0x08720000U, kStoneMesh = 0x08721000U, kRenderer = 0x08722000U;
constexpr std::uint32_t kBoxModel = 0x08723000U, kAsset = 0x08730000U;
void PutDeathPane(FakeMemory &m, unsigned index, std::uint32_t at) {
  using namespace SariaDeath;
  m.Words[kDeathOwner + kPanes + index * 4U] = at;
  m.Words[at + 4U] = kDeathOwner + kPaneResources;
  m.Words[at + 0x6CU] = 1U;
}
FakeMemory DeathMemory(std::uint32_t menuState) {
  using namespace SariaDeath;
  FakeMemory m;
  for (const auto &word : SariaDeath::kCode) m.Words[word.Address] = word.Word;
  for (const auto &word : GuestUi::kGuestUiCode) m.Words[word.Address] = word.Word;
  m.Words[kControllerPointer] = kDeathOwner;
  m.Words[kDeathOwner + 4U] = kDeathPlay;
  m.Words[kDeathPlay + 0x100U] = 3U;
  m.Words[kDeathOwner + 8U] = menuState | (1U << 16);
  m.Words[kDeathOwner + 0xCU] = 0U;
  m.Words[kDeathOwner + 0x10U] = 0U;
  m.Words[kDeathOwner + kLayout + 4U] = 1U;
  PutDeathPane(m, 25U, kStone);
  PutDeathPane(m, 90U, kText);
  m.Words[kStone + 0x64U] = kStoneModel;
  m.Words[kStone + 0x68U] = 0U;
  m.Words[kStoneModel] = SariaDeath::kModelVtable;
  m.Words[kStoneModel + 4U] = kStoneMesh;
  m.Words[kStoneMesh + 0x13CU] = 0U;
  m.Words[kStoneMesh + 0x140U] = 0U;
  m.PutFloat(kStoneModel + 0xFCU, 1.0F);
  const std::array<float, 12> matrix{1, 0, 0, 224, 0, 1, 0, 120, 0, 0, 1, 0};
  for (std::uint32_t i = 0; i < 12U; ++i) m.PutFloat(kStoneModel + 0xCU + 4U * i, matrix[i]);
  m.PutFloat(kStone + 0x80U, 224.0F);
  m.PutFloat(kStone + 0x84U, 120.0F);
  m.PutFloat(kStone + 0x18U, 3.0F);  // the stones' clock
  m.Words[kDeathOwner + kTitle] = kTitlePane;
  m.Words[kTitlePane + 4U] = kDeathOwner + kPaneResources;
  m.Words[kTitlePane + 0x6CU] = 0x101U;
  m.Words[kRenderer + 0x354U] = kStoneModel;
  return m;
}

void TestDeathLayout() {
  using namespace SariaDeath;
  const auto save = SariaSave::DefaultLayout();
  const auto stone = SharedTransform(25U, 0U, save, {1.0F, 1.0F});
  Require(Near(stone.X, 40.0F - 12.8F) && Near(stone.Y, 18.0F - 12.7F) && Near(stone.ScaleX, 0.8F * 0.91F) &&
              stone.Anchored && stone.AnchorX == 224.0F && stone.AnchorY == 120.0F,
          "the Save stone at the save menu's pose, in upper-screen units");
  // The same composite as the save menu: 0.8 about (200, 138), then its pose.
  const auto box = SharedTransform(5U, 0U, save, {1.0F, 1.0F});
  const auto at = [](const Transform &t, float x, float y) {
    return std::array<float, 2>{t.AnchorX + (x - t.AnchorX) * t.ScaleX + t.X, t.AnchorY + (y - t.AnchorY) * t.ScaleY + t.Y};
  };
  const auto corner = at(box, 12.0F, 4.0F);
  const auto p = save.Parts[SariaSave::Prompt];
  const auto page = SariaSave::Move(12.0F, 4.0F, SariaSave::Prompt, p);
  Require(Near(corner[0], 200.0F + 0.8F * (page[0] - 160.0F)) && Near(corner[1], 138.0F + 0.8F * (page[1] - 120.0F)),
          "the box where the save menu has its prompt");
  // The focus is indexed like the save menu's stones: Don't Save, Save.
  const auto focused = SharedTransform(30U, 1U, save, {1.05F, 1.0F});
  Require(Near(focused.ScaleX, 0.8F * 0.91F * 1.05F), "the focused Don't Save stone grows");
  Require(PaneTransform(40U, 0U, SharedLayout(save, {1.0F, 1.0F})).X == 40.0F, "other panes are only centred");
  Require(RoutedPane(60U, 0U) && !RoutedPane(60U, 2U) && !RoutedPane(34U, 0U), "corners while a stone is chosen; no Visions");
  // The box from the atlas' nine slices, with the save atlas' seams.
  const auto short_ = MakePrompt(false), tall = MakePrompt(true);
  Require(short_.Count == 6U && tall.Count == 9U, "short and tall boxes");
  Require(Near(short_.Positions[0], -148.0F) && Near(short_.Positions[1], -20.0F) && Near(tall.Positions[1], -32.0F),
          "centred on the pane");
  Require(Near(short_.Uvs[1], 1.0F - 0.5F / 256.0F) && Near(short_.Uvs[2], 119.5F / 256.0F),
          "the caps sampled inside their cells");
  Require(Near(tall.Uvs[3U * 8U + 1U], 1.0F - 19.5F / 256.0F), "the middle row's one-texel caps");
  // Fades and rise over 4 updates.
  const auto opening = Animation(3U, 2.0F);
  Require(Near(opening.Buttons, 0.875F) && Near(opening.Prompt, 0.875F) && Near(opening.Rise, 2.25F), "opening");
  Require(Animation(4U, 0.0F).Buttons == 1.0F && Animation(7U, 4.0F).Buttons == 0.0F, "chosen, then saving");
  Require(PromptResource(3U, false, 0U) == 200U && PromptResource(6U, true, 0U) == 201U &&
              PromptResource(6U, false, 0U) == 204U && PromptResource(10U, false, 205U) == 205U,
          "the state's message");
  Require(SariaPausePrompts::DeathLayout().ColumnCount == 1U &&
              SariaPausePrompts::DeathLayout().Column[0].Text == std::string_view("Select"),
          "A Select only");
}

void TestDeathRoute() {
  using namespace SariaDeath;
  auto m = DeathMemory(3U);
  SariaDeathRuntime death;
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kDeathOwner, state.r[1] = kDeathPlay, state.r[4] = 0x4444U, state.r[13] = 0x0FFFF000U;
  state.r[14] = kTopReturn;
  Require(death.CodeMatches(m), "the EUR words match");
  Require(death.ExecuteTop(m, state, 1000) == kTopPc && state.r[14] == kTopPc, "the native draw first, returning here");
  state.r[0] = 0x55U, state.r[2] = 0x66U;  // the native draw's scratch
  Require(death.ExecuteTop(m, state, 2000) == kPaneDraw && state.r[0] == kStone && state.r[14] == kTopPc &&
              state.r[1] == kDeathPlay && state.r[4] == 0x4444U,
          "then the Save stone, from the entry's registers");
  Require(m.Words[kStoneMesh + 0x13CU] == 1U && m.Words[kStoneMesh + 0x140U] == 3U, "linearly filtered");
  PutIdentityView(m);
  Require(death.TransformModelView(m, kView, kStoneModel), "the stone's view");
  const auto t = SharedTransform(25U, 0U, SariaSave::DefaultLayout(), {1.0F, 1.0F});
  const float rise = 18.0F * 0.125F;  // the clock's 2 updates of 4
  Require(Near(m.Float(kView), t.ScaleX) && Near(m.Float(kView + 12U), t.X + 224.0F * (1.0F - t.ScaleX)) &&
              Near(m.Float(kView + 20U), t.ScaleY) &&
              Near(m.Float(kView + 28U), t.Y + rise * t.ScaleY + 120.0F * (1.0F - t.ScaleY)),
          "at its place, rising");
  death.MaterialEntry(m, kRenderer);
  Require(Near(m.Float(kStoneModel + 0xFCU), 0.875F), "fading in");
  death.MaterialEnd(m, kRenderer);
  Require(Near(m.Float(kStoneModel + 0xFCU), 1.0F), "its own alpha back after the upload");
  Require(death.ExecuteTop(m, state, 3000) == kPaneDraw && state.r[0] == kText, "then the message");
  Require(m.Words[kStoneMesh + 0x13CU] == 0U && (m.Words[kText + 0x6CU] & 0x100U) != 0U,
          "the stone's sampler back; the message shown with its box");
  Require(death.ExecuteTop(m, state, 4000) == kTopReturn && state.r[15] == kTopReturn && state.r[14] == kTopReturn &&
              state.r[0] == kDeathOwner && state.r[2] == 0U && state.r[4] == 0x4444U,
          "then the caller's return with its registers");
  Require(m.Words[kText + 0x6CU] == 1U && Near(death.PromptOpacity(), 0.875F), "A Select with the stones");
  Require(!death.TransformModelView(m, kView, kStoneModel), "no pose outside the route");
  // Closed: only the native draw.
  m.Words[kDeathOwner + 8U] = 0U;
  Require(death.ExecuteTop(m, state, 5000) == kTopPc && death.ExecuteTop(m, state, 6000) == kTopReturn &&
              death.PromptOpacity() == 0.0F,
          "the native draw alone while the menu is closed");
  // The box: its mesh, or the native pieces when that fails.
  auto boxed = DeathMemory(4U);
  PutDeathPane(boxed, 5U, kBox);
  boxed.Words[kBox + 0x78U] = 5U;
  boxed.Words[kBox + 0x6CU] = 0x101U;
  boxed.Words[kBox + 0xB0U] = 3U;
  boxed.Words[kBox + 0x64U] = kBoxModel;
  boxed.Words[kBoxModel] = SariaDeath::kModelVtable;
  boxed.Words[kBoxModel + 4U] = kMesh;
  boxed.Words[kMesh] = kDescriptor;
  boxed.Words[kBoxModel + 0x1DCU] = 0x084B0000U;
  SariaDeathRuntime box;
  state.r[0] = kDeathOwner, state.r[1] = kDeathPlay, state.r[14] = kTopReturn;
  Require(box.ExecuteTop(boxed, state, 1000) == kTopPc, "native first");
  Require(box.ExecuteTop(boxed, state, 2000) == GuestUi::kLinearAllocate && state.r[14] == kTopPc,
          "the box's mesh, its calls returning to the entry");
  state.r[0] = 0U;
  Require(box.ExecuteTop(boxed, state, 3000) == kPaneDraw && state.r[0] == kBox, "a failed box keeps the native piece");
  // Another module: Single Screen's route.
  auto other = DeathMemory(3U);
  other.Words[kSaveQuestionPc] = 0U;
  SariaDeathRuntime differs;
  Require(!differs.ExecuteTop(other, state, 0) && differs.CodeDiffers() &&
              !differs.Execute(kVisionsPc, state, other, true),
          "a differing EUR word leaves the Game Over native");
}

void TestDeathHooks() {
  using namespace SariaDeath;
  auto m = DeathMemory(1U);
  SariaDeathRuntime death;
  oot3d::recomp::a32::GuestState state{};
  state.r[4] = kDeathOwner, state.r[13] = 0x0FFFF000U;
  m.Words[0x0FFFF000U] = 0U;
  Require(death.Execute(kTitleNextPc, state, m, true) == kTitleNextCall && state.r[3] == 0x13U &&
              state.r[2] == 1U && state.r[1] == 0U && state.r[0] == kDeathOwner + kLayout &&
              state.r[14] == kTitleNextReturn && m.Words[0x0FFFF000U] == 1U,
          "the title leaves with its exit animation");
  m.Words[kDeathOwner + 8U] = 2U | (1U << 16);
  m.Words[kTitlePane + 0xCU] = 1U;
  m.PutFloat(kTitlePane + 0x18U, 5.0F);
  m.PutFloat(kTitlePane + 0x1CU, 10.0F);
  state.r[0] = 0U;
  Require(death.Execute(kStoneEntrancePc, state, m, true) == kStoneEntranceSkip && state.r[0] == kDeathOwner,
          "the stones wait for it");
  m.PutFloat(kTitlePane + 0x18U, 10.0F);
  Require(!death.Execute(kStoneEntrancePc, state, m, true) && (m.Words[kTitlePane + 0x6CU] & 255U) == 0U,
          "then enter, the finished title hidden");
  Require(!death.Execute(kTitleNextPc, state, m, false), "outside compiled code the native animation");
  // The routed panes' evaluated channels.
  m.Words[kDeathOwner + 8U] = 4U | (1U << 16);
  state.r[4] = kStone;
  m.Words[kStone + 0x24U] = 0xFFFFU;
  (void)death.Execute(kPaneAnimationPc, state, m, true);
  Require(m.Words[kStone + 0x24U] == 0xE000U, "a stone keeps neither its moves nor its grey");
  state.r[4] = kText;
  m.Words[kText + 0x24U] = 0xFFFFU;
  (void)death.Execute(kPaneAnimationPc, state, m, true);
  Require(m.Words[kText + 0x24U] == 0xFC00U, "the message keeps its colour channels");
  // Visions off.
  state.r[6] = kDeathOwner, state.r[0] = 1U;
  Require(!death.Execute(kVisionsPc, state, m, true) && state.r[0] == 0U, "Visions unavailable");
  // B declines saving.
  state.r[4] = kDeathOwner, state.r[6] = 1U, state.r[1] = 2U;
  m.Words[kDeathOwner + 0x113CU + 0x18U] = 0x10100U;
  m.Words[kDeathOwner + 0x24U] = 0U;
  Require(death.Execute(kSaveQuestionPc, state, m, true) == kSaveQuestionAccept && m.Words[kDeathOwner + 0x10U] == 1U,
          "B on the save question is Don't Save");
  m.Words[kDeathOwner + 0x10U] = 0U;
  state.r[1] = 3U;
  Require(!death.Execute(kSaveQuestionPc, state, m, true) && m.Words[kDeathOwner + 0x10U] == 0U, "A stays native");
  // The message bound before the layout's evaluation.
  m.Words[kDeathOwner + 8U] = 3U | (1U << 16);
  m.Words[kText + 0x78U] = 204U;
  m.Words[kText + 0x64U] = kStoneModel;
  m.Words[kText + 0x68U] = kStoneModel;
  m.Words[kStoneModel + 8U] = kRenderer;
  m.Words[kDeathOwner + kPaneResources + 4U * 200U] = kAsset;
  m.Words[kAsset + 4U] = kDescriptor;
  m.Words[kAsset + 0x1BCU] = kDescriptor;
  state = {};
  state.r[4] = kDeathOwner, state.r[5] = 0x5555U;
  Require(death.Execute(kLayoutUpdatePc, state, m, true) == kRebind && state.r[0] == kText && state.r[1] == 200U &&
              state.r[14] == kLayoutUpdatePc,
          "Save your progress? bound by the game's helper");
  state.r[1] = 0U;
  Require(!death.Execute(kLayoutUpdatePc, state, m, true) && state.r[5] == 0x5555U && state.r[4] == kDeathOwner &&
              state.r[1] == 0U,
          "then the evaluation runs with the block's registers");
}

// 0.3.2 (SariaUI, handheld): a tap in the pause inventory selected another
// item on every page. The touch still went through Single Screen's page
// layout while SariaUI draws each part elsewhere. Every element's rectangle
// is uploaded through the pages' CopyPositions (mid-slide), and touch must
// find it where that draw put it (oot3d_saria_pause_touch.h).
void TestTouchFollowsTheDraw() {
  using namespace SariaPause;
  const auto layout = DefaultLayout();
  const auto travels = SlideTravels(layout);
  std::array<float, 8> grown{};
  grown.fill(1.0F);
  constexpr std::uint32_t kKeys = 0x08C00000U, kAtlasHelper = 0x08C10000U, kAtlasDst = 0x08C20000U,
                          kAtlasSrc = 0x08C30000U;
  constexpr unsigned kFloorRows = 0b10110U; // floors 1, 2 and 4
  struct Page {
    TouchPage Kind;
    const char *Name;
  };
  for (const Page page : {Page{TouchPage::Items, "Items"}, Page{TouchPage::Gear, "Gear"},
                          Page{TouchPage::WorldMap, "world map"}, Page{TouchPage::DungeonMap, "dungeon map"}}) {
    auto m = page.Kind == TouchPage::Items ? PauseMemory() : WorldMapMemory();
    AddItemsMesh(m);
    if (page.Kind == TouchPage::Gear) m.Words[SariaPauseGuest::kGear + 0x18U] = 2U;
    if (page.Kind == TouchPage::DungeonMap) {
      m.Words[SariaPauseGuest::kMinimap + 0x50U] = 1U;
      // The dungeon items' own model, the floors in the 50-quad atlas.
      m.Words[SariaPauseGuest::kMap + 0x18U] = kKeys;
      m.Words[kKeys + 0x10U] = kModel;
      m.Words[SariaPauseGuest::kMap + 0x14U] = kAtlasHelper;
      m.Words[kAtlasHelper] = 50U;
      m.Words[SariaPauseGuest::kMap + 8U] = kMesh;
      m.Words[SariaPauseGuest::kMap + 0xCU] = kModel;
      for (std::uint32_t row = 0; row < 5U; ++row) m.Words[0x0055B638U + 4U * row] = (kFloorRows >> row) & 1U;
      for (std::uint32_t i = 0; i < 50U * 12U; ++i) m.PutFloat(kAtlasSrc + 4U * i, 0.0F), m.Words[kAtlasDst + 4U * i] = 0U;
    }
    SariaPauseRuntime pause;
    const auto view = pause.TouchView(m);
    Require(view && view->Page == page.Kind && view->Poses == &pause.Layout() &&
                view->FloorRows == (page.Kind == TouchPage::DungeonMap ? kFloorRows : 0U),
            "the routed page is the touch page");
    auto touch = *view;
    touch.Slide = SlideMotion(travels, 0.5F, page.Kind == TouchPage::WorldMap || page.Kind == TouchPage::DungeonMap,
                              page.Kind == TouchPage::DungeonMap, 0.0F);
    const auto elements = PageTouchElements(touch);
    Require(elements.Count == (page.Kind == TouchPage::Items      ? 27U  // 24, Gear and Items cards, Back
                               : page.Kind == TouchPage::Gear     ? 31U  // 27, the Skulltula cut, cards, Back
                               : page.Kind == TouchPage::WorldMap ? 5U
                                                                  : 6U), // 3 items, 3 floors
            "every drawn element, no hidden card");
    for (unsigned i = 0; i < elements.Count; ++i) {
      const auto &e = elements.Items[i];
      // Back's card is the part of its rectangle in the cards' row.
      const TouchRect r = e.Owner == Back ? TouchRect{e.Native.X, 198.0F, e.Native.Width,
                                                      e.Native.Y + e.Native.Height - 198.0F}
                                          : e.Native;
      const std::array<float, 12> quad{r.X, r.Y, 0, r.X + r.Width, r.Y, 0, r.X, r.Y + r.Height, 0,
                                       r.X + r.Width, r.Y + r.Height, 0};
      std::array<float, 12> drawn{};
      if (e.Owner == DungeonFloors) {
        // Its label's place in the atlas (quads 31..35, after the stones).
        const std::uint32_t q = 31U + static_cast<std::uint32_t>((r.Y - 8.0F) / 46.0F);
        for (std::uint32_t k = 0; k < 12U; ++k) m.PutFloat(kAtlasSrc + q * 48U + 4U * k, quad[k]);
        Require(SariaPauseDetail::CopyPositions(m, layout, kMesh, kAtlasDst, kAtlasSrc, 50U * 48U, touch.Slide, grown),
                "the floor uploaded");
        for (std::uint32_t k = 0; k < 12U; ++k) drawn[k] = m.Float(kAtlasDst + q * 48U + 4U * k);
      } else {
        for (std::uint32_t k = 0; k < 12U; ++k) m.PutFloat(kSource + 4U * k, quad[k]);
        Require(SariaPauseDetail::CopyPositions(m, layout, kMesh, kBuffer, kSource, 48U, touch.Slide, grown),
                "the element uploaded");
        for (std::uint32_t k = 0; k < 12U; ++k) drawn[k] = m.Float(kBuffer + 4U * k);
      }
      for (unsigned v = 0; v < 4U; ++v) {
        const auto top = PageToTop(drawn[v * 3U], drawn[v * 3U + 1U]);
        const auto expected = DrawnTouchPoint(e, quad[v * 3U], quad[v * 3U + 1U], touch);
        if (std::abs(top[0] - expected[0]) > 1e-3F || std::abs(top[1] - expected[1]) > 1e-3F) {
          std::fprintf(stderr, "%s element %u corner %u: drawn %g,%g, touch has %g,%g\n", page.Name, i, v, top[0],
                       top[1], expected[0], expected[1]);
          Require(false, "touch places an element where the draw does not");
        }
      }
      // Its centre and its corners just inside: inside its rectangle, at
      // the same place.
      const auto a = PageToTop(drawn[0], drawn[1]), b = PageToTop(drawn[9], drawn[10]);
      for (const auto [fx, fy] : std::array<std::array<float, 2>, 3>{{{0.5F, 0.5F}, {0.02F, 0.02F}, {0.98F, 0.98F}}}) {
        const auto p = TouchPoint(a[0] + (b[0] - a[0]) * fx, a[1] + (b[1] - a[1]) * fy, touch);
        if (!e.Native.Contains(p[0], p[1]) || std::abs(p[0] - (r.X + r.Width * fx)) > 0.01F ||
            std::abs(p[1] - (r.Y + r.Height * fy)) > 0.01F) {
          std::fprintf(stderr, "%s element %u at %g,%g: touch %g,%g, rect %g,%g %gx%g\n", page.Name, i, fx, fy, p[0],
                       p[1], r.X, r.Y, r.Width, r.Height);
          Require(false, "a tap on a drawn element missed its rectangle");
        }
      }
    }
  }
}

// Points over nothing the page draws reach none of the game's rectangles;
// the Items grid's gaps (and the arrow chooser over the grid) are taken
// back through the grid's pose; the default layout's slot row.
void TestTouchOffTheElements() {
  using namespace SariaPause;
  const auto layout = DefaultLayout();
  // The page's own rectangles, the cards and the corner buttons.
  const auto onGameRect = [](TouchPage page, std::array<float, 2> p) {
    const auto on = [&](const TouchRect &r) { return r.Contains(p[0], p[1]); };
    bool hit = std::any_of(kCardTouchRects.begin(), kCardTouchRects.end(), on) ||
               std::any_of(kCornerTouchRects.begin(), kCornerTouchRects.end(), on);
    if (page == TouchPage::Items)
      for (unsigned i = 0; i < 24U; ++i) hit = hit || on(ItemTouchRect(i));
    if (page == TouchPage::Gear) hit = hit || std::any_of(kGearTouchRects.begin(), kGearTouchRects.end(), on);
    if (page == TouchPage::WorldMap) hit = hit || std::any_of(kWorldTouchRects.begin(), kWorldTouchRects.end(), on);
    if (page == TouchPage::DungeonMap) {
      hit = hit || std::any_of(kDungeonItemTouchRects.begin(), kDungeonItemTouchRects.end(), on);
      for (unsigned i = 0; i < 5U; ++i) hit = hit || on(DungeonFloorTouchRect(i));
    }
    return hit;
  };
  for (const auto page : {TouchPage::Items, TouchPage::Gear, TouchPage::WorldMap, TouchPage::DungeonMap})
    Require(!onGameRect(page, kTouchNowhere), "nowhere is on none of the game's rectangles");
  for (const auto page : {TouchPage::Items, TouchPage::Gear, TouchPage::WorldMap, TouchPage::DungeonMap}) {
    const TouchView view{page, &layout, {}, page == TouchPage::DungeonMap ? 0b11111U : 0U};
    const auto elements = PageTouchElements(view);
    for (float x = -13.0F; x <= 413.0F; x += 1.0F)
      for (float y = 0.0F; y < 240.0F; y += 1.0F) {
        bool drawn = false;
        for (unsigned i = 0; i < elements.Count && !drawn; ++i) {
          const auto &e = elements.Items[i];
          const auto a = DrawnTouchPoint(e, e.Native.X, e.Native.Y, view);
          const auto b = DrawnTouchPoint(e, e.Native.X + e.Native.Width, e.Native.Y + e.Native.Height, view);
          drawn = x >= a[0] && x <= b[0] && y >= a[1] && y <= b[1];
        }
        if (drawn) continue;
        const auto p = TouchPoint(x, y, view);
        if (onGameRect(page, p) || !(p[0] >= 0.0F && p[0] < 320.0F && p[1] >= 0.0F && p[1] < 240.0F)) {
          std::fprintf(stderr, "page %u: %g,%g over nothing -> touch %g,%g\n", unsigned(page), x, y, p[0], p[1]);
          Require(false, "a tap over nothing reached one of the game's rectangles");
        }
      }
  }
  // Between two grid cells: the grid's own gap, not nowhere.
  const TouchView items{TouchPage::Items, &layout, {}, 0U};
  const auto gap = PagePoint(56.0F, 28.0F, Items, layout, {});
  const auto top = PageToTop(gap[0], gap[1]);
  const auto p = TouchPoint(top[0], top[1], items);
  Require(std::abs(p[0] - 56.0F) < 0.01F && std::abs(p[1] - 28.0F) < 0.01F, "the grid's gaps are the grid's");
  // The slots a row above the grid, I to II left to right.
  const auto slot = [&](unsigned s) {
    return DrawnTouchPoint({ItemTouchRect(s * 6U + 5U), Slots, s}, kSlotCenters[s][0], kSlotCenters[s][1], items);
  };
  const auto cell = DrawnTouchPoint({ItemTouchRect(0U), Items}, 32.0F, 28.0F, items);
  Require(slot(0)[1] < cell[1] && slot(0)[0] < slot(1)[0] && slot(1)[0] < slot(2)[0] && slot(2)[0] < slot(3)[0],
          "the slot row above the grid");
}

int main() {
  TestRoute();
  TestItemsQuad();
  TestSlotLetters();
  TestModelView();
  TestNavigationAndPanels();
  TestMenuInput();
  TestPauseButtons();
  TestHeader();
  TestPrompts();
  TestSlide();
  TestShadowGeometry();
  TestPanelShadows();
  TestCloseAndCards();
  TestClosingPreview();
  TestPreviewViewScale();
  TestDescription();
  TestMaps();
  TestPreparedArt();
  TestMapCloudsAhead();
  TestSaveMenu();
  TestThrobber();
  TestDeathLayout();
  TestDeathRoute();
  TestDeathHooks();
  TestTouchFollowsTheDraw();
  TestTouchOffTheElements();
  std::puts("oot3d_saria_pause_tests: ok");
  return 0;
}
