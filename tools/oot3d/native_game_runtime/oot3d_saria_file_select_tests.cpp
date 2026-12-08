// SariaUI file select (oot3d_saria_file_select.h): the board laid out in its
// upload slot (stones grouped and spaced, Back's tab left out), the
// lettering's poses, the page exchanges, the name entry's poses, the upper
// pass's layers, the title scene's skipped logo, the prompts, the motes and
// the RomFS assets.
#include "oot3d_saria_file_select_assets.h"
#include "oot3d_saria_pause_prompts.h"

#include <cstdio>
#include <cstdlib>
#include <map>

namespace {

using namespace Oot3dNativeGame;
using namespace Oot3dNativeGame::SariaFiles;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}
bool Near(float value, float expected, float tolerance = 1e-3F) { return std::abs(value - expected) < tolerance; }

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

constexpr std::uint32_t kModel = 0x08400000U, kMesh = 0x08410000U, kDescriptor = 0x08420000U, kHelper = 0x08430000U;
constexpr std::uint32_t kPositions = 0x08440000U, kUvs = 0x08450000U, kColors = 0x08460000U;
constexpr std::uint32_t kBuffer = 0x08470000U, kView = 0x08480000U, kController = 0x08490000U, kText = 0x084A0000U;

void PutQuad(FakeMemory &m, unsigned q, float left, float top, float right, float bottom) {
  const std::array<float, 12> v{left, top, 0, right, top, 0, left, bottom, 0, right, bottom, 0};
  for (unsigned i = 0; i < 12U; ++i) m.PutFloat(kPositions + q * 48U + i * 4U, v[i]);
  const std::array<float, 8> uv{0.1F, 0.9F, 0.2F, 0.9F, 0.1F, 0.8F, 0.2F, 0.8F};
  for (unsigned i = 0; i < 8U; ++i) m.PutFloat(kUvs + q * 32U + i * 4U, uv[i]);
  for (unsigned i = 0; i < 16U; ++i) m.PutFloat(kColors + q * 64U + i * 4U, 1.0F);
  m.PutFloat(kRestPositions + q * 8U, left);
  m.PutFloat(kRestPositions + q * 8U + 4U, top);
}

// The file list (state 3): three stones, the prompt box, Back's tab and
// the action stones parked off the canvas; the code words in place.
FakeMemory FilesMemory(std::uint32_t state = 3U) {
  FakeMemory m;
  for (const auto &word : kSariaFilesCode) m.Words[word.Address] = word.Word;
  for (const auto &word : GuestUi::kGuestUiCode) m.Words[word.Address] = word.Word;
  m.Words[kOwner + 0x10U] = state;
  m.Words[kOwner + 4U] = kMesh;
  m.Words[kOwner + 8U] = kModel;
  m.Words[kOwner + 0x14U] = 0U;
  m.Words[kOwner + 0x30U] = kHelper;
  m.Words[kModel] = GuestUi::kBoardModelVtable;
  m.Words[kModel + 4U] = kMesh;
  m.Words[kHelper] = kQuadCount;
  m.Words[kHelper + 0x10U] = kPositions;
  m.Words[kHelper + 0x14U] = kUvs;
  m.Words[kHelper + 0x18U] = kColors;
  for (unsigned q = 0; q < kQuadCount; ++q) PutQuad(m, q, 500, 0, 510, 10);
  for (unsigned q = 0; q < 6U; ++q) PutQuad(m, q, 40.0F + 40.0F * float(q), 8, 80.0F + 40.0F * float(q), 40);
  for (unsigned i = 0; i < 3U; ++i) {
    const float top = 48.0F + 52.0F * float(i);
    for (unsigned k = 0; k < 3U; ++k) PutQuad(m, 6U + 37U * i + k, 16.0F + 96.0F * float(k), top, 112.0F + 96.0F * float(k), top + 48.0F);
    m.PutFloat(kStoneX + 4U * i, 16.0F);
    m.PutFloat(kStoneY + 4U * i, top);
    m.PutFloat(kStoneVelocityX + 4U * i, 0.0F);
    m.PutFloat(kStoneVelocityY + 4U * i, 0.0F);
  }
  for (unsigned q = 118U; q <= 120U; ++q) PutQuad(m, q, 0, 210, 60, 240);
  // Start/Copy/Erase at rest on the action page.
  PutQuad(m, 122, 98, 120, 130, 150), PutQuad(m, 123, 130, 120, 190, 150), PutQuad(m, 124, 190, 120, 222, 150);
  // The upload slot (positions, UVs, colours of 184 quads).
  m.Words[kMesh] = kDescriptor;
  m.Words[kDescriptor + 0xCU] = kQuadCount * 4U;
  m.Words[kDescriptor + 0x1CU] = 0U;
  m.Words[kMesh + 0x124U] = 0U;
  m.Words[kMesh + 0x128U] = 2U;
  m.Words[kMesh + 0x1A0U + 4U] = kBuffer;
  return m;
}

void TestLayout() {
  const Layout l;
  // presentation.ini [FileSelect]: stones 0.78 x 1.22, the prompt at 0.7.
  Require(Near(l.Stones.Scale, 0.78F) && Near(l.StoneSpacing, 1.22F) && Near(l.Parts[Prompt].Scale, 0.7F),
          "the authored stone group and prompt");
  Require(QuadPart(0) == Prompt && QuadPart(6) == Stone1 && QuadPart(43) == Stone2 && QuadPart(116) == Stone3 &&
              QuadPart(122) == Start && QuadPart(171) == CopyArrow && QuadPart(118) == Count && BackQuad(118),
          "the board's parts");
  PartRects bounds{};
  bounds[Stone1] = {16, 48, 304, 96};
  bounds[Stone2] = {16, 100, 304, 148};
  const Presentation pr;
  const auto t1 = PartTransform(l, pr, Stone1, bounds), t2 = PartTransform(l, pr, Stone2, bounds);
  Require(Near(t1.ScaleX, 0.78F) && t1.Anchored, "a stone is scaled with its group");
  // Grouped about the middle stone (160,122): stone 2 keeps (nearly) its place,
  // stone 1 moves to (72 - 122) * 1.22 * 0.78 from it.
  Require(Near(t2.X, 40.0F) && Near(t2.Y + bounds[Stone2].Y(), 122.0F + (124.0F - 122.0F) * 1.22F * 0.78F),
          "the middle stone");
  Require(Near(t1.Y + bounds[Stone1].Y(), 122.0F + (72.0F - 122.0F) * 1.22F * 0.78F), "the first stone's spacing");
  Require(Near(EasePosition(250, 500, 0, 2), 500.0F * 0.125F) && Near(EasePosition(600, 500, 0, 2), 600),
          "the ease-out");
  Require(ExchangeFor(8, 34) == Exchange::Erase && ExchangeFor(8, 12) == Exchange::Copy &&
              ExchangeFor(37, 38) == Exchange::BackErase && ExchangeFor(3, 34) == Exchange::None &&
              ExchangeState(Exchange::Erase, 36) && !ExchangeState(Exchange::Erase, 37),
          "the exchanges the state stores start");
  Require(TransitionPromptSlot(3, false, 3) == 6U && TransitionPromptSlot(8, false, 3) == 7U &&
              TransitionPromptSlot(36, false, 3) == 19U,
          "the prompt slots");
  // The backdrop: two stacks of two copies, 40% bright, covering 16:9.
  const auto g = Backgrounds(l);
  Require(g.Count == 4U && Near(g.Colors[0], 0.4F) && Near(g.Colors[3], 1.0F), "the darkened backdrop");
  const auto b = Bounds(g, 0, 3);
  Require(b.Left < -13.0F && b.Right > 413.0F && b.Top <= 0.0F && b.Bottom >= 240.0F, "the backdrop covers the 16:9 view");
  const auto v = CornerVignette(l.Vignette, 400);
  Require(v.Count == 576U && v.Colors[3] > 0.4F && Near(v.Colors[(5 * 12 + 11) * 16 + 15], 0.0F),
          "the vignette's corners");
}

void TestAtlas() {
  auto m = FilesMemory();
  const Layout l;
  Presentation pr;
  PartRects bounds{};
  const auto g = Atlas(m, l, pr, &bounds);
  Require(g.Count == kQuadCount, "the board is laid out");
  // Back's red tab is left out (the B prompt replaces it).
  const auto back = Bounds(g, 118, 120);
  Require(back.Left == 0 && back.Right == 0, "Back's tab hidden");
  // The first stone, grouped: its centre and width scaled 0.78.
  const auto stone = Bounds(g, 6, 8);
  Require(Near(stone.Right - stone.Left, 288.0F * 0.78F, 0.01F) && Near(stone.X(), 160.0F, 0.01F),
          "the first stone scaled about the middle");
  Require(Near(stone.Y(), 122.0F + (72.0F - 122.0F) * 1.22F * 0.78F, 0.01F), "the first stone spaced");
  // The prompt box at 0.7 about its centre, 3.8 up.
  const auto prompt = Bounds(g, 0, 5);
  Require(Near(prompt.Right - prompt.Left, 240.0F * 0.7F, 0.01F) && Near(prompt.Y(), 24.0F - 3.8F, 0.01F),
          "the prompt box");
  // Parked quads stay where the game parked them (off the canvas: hidden).
  Require(Bounds(g, 150, 150).Right == 0.0F, "parked quads hidden");
  // The prompt caps sample their last interior texel.
  auto capped = FilesMemory();
  capped.PutFloat(kUvs + 0U * 32U, 288.0F / 512.0F);
  const auto c = Atlas(capped, l, pr);
  Require(Near(c.Uvs[0], 287.5F / 512.0F), "the prompt cap's crease");
  // Erase's exchange: the actions leave on the clock (half way: eased).
  auto erase = FilesMemory(34U);
  pr.Exchanging = Exchange::Erase;
  pr.ExchangeFrames = 5.0F;
  PartRects eraseBounds{};
  const auto e = Atlas(erase, l, pr, &eraseBounds);
  const float outgoing = EasePosition(-250.0F, 0.0F, -500.0F, 2.0F);
  Require(Near(eraseBounds[Start].Left, 98.0F + outgoing, 0.01F) && eraseBounds[Start].Moving, "the actions leave");
  (void)e;
}

void TestUploadAndViews() {
  auto m = FilesMemory();
  SariaFilesRuntime runtime;
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kMesh, state.r[1] = kQuadCount * 48U, state.r[2] = kPositions;
  Require(!runtime.Execute(kSariaPausePositionsPc, state, m, true), "the upload continues natively");
  Require(state.r[1] == 0U, "ours is in the slot: the native copy copies nothing");
  const float left = std::min({m.Float(kBuffer + 6U * 48U), m.Float(kBuffer + 6U * 48U + 12U)});
  Require(Near(left, 160.0F - 288.0F * 0.78F / 2.0F, 0.01F), "the slot holds the laid-out board");
  // Another mesh is not touched.
  oot3d::recomp::a32::GuestState other{};
  other.r[0] = kMesh + 0x1000U, other.r[1] = 48U, other.r[2] = kPositions;
  runtime.Execute(kSariaPausePositionsPc, other, m, true);
  Require(other.r[1] == 48U, "other meshes upload natively");
  // The first stone's name text gets the stone's pose, 40 units back.
  m.Words[kControllers] = kController;
  m.Words[kController + 0x40U] = 0U;
  m.Words[kController + 0x10U] = kText;
  for (unsigned i = 0; i < 12U; ++i) m.PutFloat(kText + 0xCU + i * 4U, i % 5U == 0U ? 1.0F : 0.0F);
  const std::array<float, 12> identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
  for (unsigned i = 0; i < 12U; ++i) m.PutFloat(kView + i * 4U, identity[i]);
  Require(runtime.TransformModelView(m, kView, kText), "the stone's text is posed");
  Require(Near(m.Float(kView), 0.78F) && Near(m.Float(kView + 12U), 160.0F * (1.0F - 0.78F), 0.01F),
          "the text scaled with its stone in the lower canvas's units");
  // Models of nobody's are left alone.
  Require(!runtime.TransformModelView(m, kView, kText + 0x1000U), "other models");
  // The title scene's logo and caption are not queued while it shows.
  Require(runtime.Execute(kSariaFilesLogoPc, state, m, true) == kSariaFilesLogoResumePc &&
              runtime.Execute(kSariaFilesCaptionPc, state, m, true) == kSariaFilesCaptionResumePc,
          "the logo and caption skipped");
  auto title = FilesMemory(0U);
  Require(!runtime.Execute(kSariaFilesLogoPc, state, title, true), "the title screen keeps its logo");
  // Prompts.
  Require(runtime.Prompts(m) == SariaFilesPrompts::Files, "Select / Back on the file list");
  Require(SariaPausePrompts::LayoutFor(SariaFilesPrompts::Files).ColumnCount == 2U &&
              SariaPausePrompts::LayoutFor(SariaFilesPrompts::None).ColumnCount == 0U,
          "the prompts' column");
  // A differing code word: nothing changes.
  auto differs = FilesMemory();
  differs.Words[kSariaFilesCode[0].Address] = 0U;
  SariaFilesRuntime unchanged;
  oot3d::recomp::a32::GuestState s2{};
  s2.r[0] = kMesh, s2.r[1] = kQuadCount * 48U, s2.r[2] = kPositions;
  unchanged.Execute(kSariaPausePositionsPc, s2, differs, true);
  Require(s2.r[1] == kQuadCount * 48U && !unchanged.ExecuteTop(differs, s2, SariaFilesRuntime::Clock::now()) &&
              unchanged.Prompts(differs) == SariaFilesPrompts::None &&
              !unchanged.Execute(kSariaFilesLogoPc, s2, differs, true),
          "a differing EUR word leaves the file select native");
}

void TestTop() {
  auto m = FilesMemory();
  m.Words[kModel + 0x1DCU] = 0x084B0000U; // its material
  SariaFilesRuntime runtime;
  runtime.SetAssets(std::vector<std::uint32_t>(512U * 256U / 8U, 0U), std::vector<std::uint32_t>(128U * 64U, 0U));
  oot3d::recomp::a32::GuestState state{};
  state.r[4] = 0x1234U;
  const auto first = runtime.ExecuteTop(m, state, SariaFilesRuntime::Clock::now());
  Require(first == GuestUi::kLinearAllocate && state.r[14] == kSariaFilesTopPc && state.r[3] > 0U,
          "the backdrop's first call returns to the scene-7 call");
  // A failed allocation: that layer is dropped, the next begins, and in the
  // end the caller's registers are back.
  for (unsigned i = 0; i < 8U && runtime.ExecuteTop(m, state, SariaFilesRuntime::Clock::now()); ++i) state.r[0] = 0U;
  Require(state.r[4] == 0x1234U && state.r[14] != kSariaFilesTopPc, "the registers restored after the layers");
  Require(!runtime.ReplacesBackdrop(), "no backdrop drawn: the menu keeps its own");
  // Not on the file select: nothing.
  auto title = FilesMemory(0U);
  SariaFilesRuntime idle;
  Require(!idle.ExecuteTop(title, state, SariaFilesRuntime::Clock::now()), "outside the file select");
}

void TestInstanceIsolation() {
  auto firstMemory = FilesMemory(), secondMemory = FilesMemory(0U);
  firstMemory.Words[kModel + 0x1DCU] = 0x084B0000U;
  secondMemory.Words[kModel + 0x1DCU] = 0x084B0000U;
  SariaFilesRuntime first, second;
  first.SetAssets(std::vector<std::uint32_t>(512U * 256U / 8U, 0U),
                  std::vector<std::uint32_t>(128U * 64U, 0U));
  second.ShareArt(first);
  Require(second.HasBackground() && second.HasParticles(), "P2 shares immutable artwork without another RomFS load");
  oot3d::recomp::a32::GuestState firstState{}, secondState{};
  firstState.r[4] = 0x1111U;
  secondState.r[4] = 0x2222U;
  Require(first.ExecuteTop(firstMemory, firstState, SariaFilesRuntime::Clock::now()) == GuestUi::kLinearAllocate &&
              !second.ExecuteTop(secondMemory, secondState, SariaFilesRuntime::Clock::now()) &&
              secondState.r[4] == 0x2222U && first.Prompts(firstMemory) == SariaFilesPrompts::Files &&
              second.Prompts(secondMemory) == SariaFilesPrompts::None,
          "P1 pending guest draw does not lend its continuation, memory or prompts to P2");
  secondMemory.Words[kOwner + 0x10U] = 3U;
  Require(second.ExecuteTop(secondMemory, secondState, SariaFilesRuntime::Clock::now()) == GuestUi::kLinearAllocate &&
              secondState.r[4] == 0x2222U && second.Prompts(secondMemory) == SariaFilesPrompts::Files,
          "P2 file UI starts its own guest draw and prompts while P1 draw remains pending");
  first.SetAssets({}, {});
  Require(!first.HasBackground() && second.HasBackground() && second.HasParticles(),
          "shared art lifetime is independent of P1's runtime/assets replacement");
  auto differs = FilesMemory();
  differs.Words[kSariaFilesCode[0].Address] = 0U;
  SariaFilesRuntime third;
  third.ShareArt(second);
  Require(!third.CodeMatches(differs) && second.CodeMatches(secondMemory),
          "shared artwork does not share mutable per-instance code validation");
}

void TestName() {
  const Layout l;
  const Presentation pr;
  const auto keyboard = NameTransform(l, pr, Keyboard, 1.0F);
  Require(Near(keyboard.X, 40.0F - 6.4F) && Near(keyboard.ScaleX, 0.8F) && Near(keyboard.AnchorX, 160.0F),
          "the keyboard's pose");
  const auto entering = NameTransform(l, pr, Keyboard, 0.0F);
  Require(entering.X > 400.0F, "the keyboard slides in from the right");
  const auto ok = NameTransform(l, pr, Okay, 0.0F);
  Require(ok.Y > 48.0F, "OK rises from below");
  Require(NameQuadPart(0) == Keyboard && NameQuadPart(8) == Cancel && NameQuadPart(12) == Okay &&
              NameQuadPart(30) == ConfirmYes && NameQuadPart(60) == NameCount,
          "the name atlas's parts");
  // The native keyboard finishes with its Cancel/OK row. Both choices
  // must remain on the 320x240 canvas, including their focus enlargement.
  Presentation focused;
  focused.Focus.fill(1.0F);
  for (const auto &presentation : {pr, focused}) {
    const auto keyboardEnd = NameTransform(l, presentation, Keyboard);
    const auto kb = kNameBounds[Keyboard];
    const float keyboardBottom = keyboardEnd.Y + kb.Y() +
                                 (kb.Bottom - kb.Y()) * keyboardEnd.ScaleY;
    for (const unsigned part : {Cancel, Okay}) {
      const auto transform = NameTransform(l, presentation, part);
      const auto bounds = kNameBounds[part];
      const float top = transform.Y + bounds.Y() +
                        (bounds.Top - bounds.Y()) * transform.ScaleY;
      const float bottom = transform.Y + bounds.Y() +
                           (bounds.Bottom - bounds.Y()) * transform.ScaleY;
      Require(top >= keyboardBottom && bottom <= 240.0F,
              "name Cancel/OK must stay below the keyboard and inside the screen");
    }
  }
}

void TestParticles() {
  const SariaFiles::ParticleSettings s;
  const auto g = SariaFileParticles::Draw(s, 12.0, 3.0, 400.0F);
  Require(g.Count == SariaFileParticles::Geometry::kCapacity, "the motes' fixed slots");
  const unsigned cover = g.Count - 1U;
  Require(g.Positions[cover * 12U] == 0.0F && g.Positions[cover * 12U + 9U] == 400.0F && g.Colors[cover * 16U + 3U] == 0.0F,
          "the transparent cover of the canvas");
  bool visible = false;
  for (unsigned q = 0; q < cover; ++q) visible = visible || g.Colors[q * 16U + 3U] > 0.0F;
  Require(visible, "some motes visible");
  SariaFiles::ParticleSettings off;
  off.Enabled = false;
  Require(SariaFileParticles::Draw(off, 1.0, 1.0, 400.0F).Count == 0U, "off draws nothing");
}

void Put32(std::vector<std::uint8_t> &b, std::size_t at, std::uint32_t v) {
  if (b.size() < at + 4U) b.resize(at + 4U);
  for (unsigned i = 0; i < 4U; ++i) b[at + i] = std::uint8_t(v >> (8U * i));
}
void PutName(std::vector<std::uint8_t> &b, std::size_t at, std::string_view name) {
  if (b.size() < at + name.size() * 2U) b.resize(at + name.size() * 2U);
  for (std::size_t i = 0; i < name.size(); ++i) b[at + 2U * i] = std::uint8_t(name[i]), b[at + 2U * i + 1U] = 0U;
}

void TestAssets() {
  // A Level-3 RomFS: menu/02_EU_ENGLISH/common_bg01.ctxb.
  std::vector<std::uint8_t> ctxb(72U + 512U * 256U / 2U, 0U);
  Put32(ctxb, 0, 0x62787463U), Put32(ctxb, 4, std::uint32_t(ctxb.size())), Put32(ctxb, 8, 1U), Put32(ctxb, 20, 72U);
  Put32(ctxb, 44, 512U | (256U << 16)), Put32(ctxb, 48, 0x675AU), Put32(ctxb, 72, 0xA5A5A5A5U);
  std::vector<std::uint8_t> dirs, files, image;
  const auto dir = [&](std::uint32_t parent, std::string_view name) {
    const std::size_t at = dirs.size();
    Put32(dirs, at, parent), Put32(dirs, at + 4, 0xFFFFFFFFU), Put32(dirs, at + 8, 0xFFFFFFFFU);
    Put32(dirs, at + 12, 0xFFFFFFFFU), Put32(dirs, at + 16, 0xFFFFFFFFU), Put32(dirs, at + 20, std::uint32_t(name.size() * 2U));
    PutName(dirs, at + 24, name);
    dirs.resize((dirs.size() + 3U) & ~std::size_t(3));
    return std::uint32_t(at);
  };
  dir(0, "");
  const auto menu = dir(0, "menu");
  const auto eu = dir(menu, "02_EU_ENGLISH");
  Put32(files, 0, eu), Put32(files, 4, 0xFFFFFFFFU), Put32(files, 8, 0U), Put32(files, 12, 0U);
  Put32(files, 16, std::uint32_t(ctxb.size())), Put32(files, 20, 0U), Put32(files, 24, 0xFFFFFFFFU);
  Put32(files, 28, std::uint32_t(std::string_view("common_bg01.ctxb").size() * 2U));
  PutName(files, 32, "common_bg01.ctxb");
  files.resize((files.size() + 3U) & ~std::size_t(3));
  const std::uint32_t dirAt = 40U, fileAt = dirAt + std::uint32_t(dirs.size()), dataAt = (fileAt + std::uint32_t(files.size()) + 15U) & ~15U;
  image.assign(40U, 0U);
  Put32(image, 0, 40U), Put32(image, 12, dirAt), Put32(image, 16, std::uint32_t(dirs.size()));
  Put32(image, 28, fileAt), Put32(image, 32, std::uint32_t(files.size())), Put32(image, 36, dataAt);
  image.insert(image.end(), dirs.begin(), dirs.end());
  image.insert(image.end(), files.begin(), files.end());
  image.resize(dataAt);
  image.insert(image.end(), ctxb.begin(), ctxb.end());
  const auto path = std::filesystem::temp_directory_path() / "saria_files_romfs.bin";
  {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(image.data()), std::streamsize(image.size()));
  }
  const auto assets = SariaFilesAssets::Load(path, 0U, 0U);
  std::filesystem::remove(path);
  Require(assets.Background.size() == 512U * 256U / 8U && assets.Background[0] == 0xA5A5A5A5U,
          "common_bg01 read from the RomFS");
  Require(assets.Particles.empty(), "no zelda_keep.zar: no motes");
  Require(SariaFilesAssets::BackgroundPixels(std::span<const std::uint8_t>(ctxb).first(100)).empty(), "a short file is refused");
  // The motes' sprite from a ZAR1 archive.
  std::vector<std::uint8_t> sprite(72U + 64U * 64U, 0x40U);
  Put32(sprite, 0, 0x62787463U), Put32(sprite, 4, std::uint32_t(sprite.size())), Put32(sprite, 8, 1U);
  Put32(sprite, 16, 24U), Put32(sprite, 20, 72U), Put32(sprite, 24, 0x20786574U), Put32(sprite, 32, 1U);
  Put32(sprite, 36, 64U * 64U), Put32(sprite, 44, 64U | (64U << 16)), Put32(sprite, 48, 0x14016757U);
  std::vector<std::uint8_t> zar(72U, 0U);
  Put32(zar, 0, 0x0152415AU);
  zar[10] = 1U;
  Put32(zar, 16, 32U), Put32(zar, 20, 40U);
  const std::string_view name = "tex/acto_huyuchu1.ctxb";
  Put32(zar, 32, std::uint32_t(sprite.size())), Put32(zar, 36, 44U), Put32(zar, 40, 72U);
  for (std::size_t i = 0; i < name.size(); ++i) zar[44U + i] = std::uint8_t(name[i]);
  zar[44U + name.size()] = 0U;
  zar.resize(72U);
  zar.insert(zar.end(), sprite.begin(), sprite.end());
  const auto motes = SariaFileParticles::MakePixels(zar);
  Require(motes && motes->size() == 128U * 64U && ((*motes)[0] & 0xFFU) == 0x40U && ((*motes)[0] >> 8) == 0xFFFFFFU,
          "the native glint, white with its intensity as alpha");
}

} // namespace

int main() {
  TestLayout();
  TestAtlas();
  TestUploadAndViews();
  TestTop();
  TestInstanceIsolation();
  TestName();
  TestParticles();
  TestAssets();
  std::puts("oot3d_saria_file_select_tests: ok");
  return 0;
}
