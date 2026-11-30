// SariaUI dialogue (oot3d_saria_text.h, oot3d_saria_messages.h): the labels
// from the bindings, a message rendered from its edits, the table built over
// eu.qm (fail closed per language), the guest copy rendered again at the
// lookup, the opening step, the textbox's pose, the compiled catalogs, and
// the RomFS overlay that carries the table (oot3d_native_a32_romfs_overlay.h).
#include "oot3d_native_a32_romfs_overlay.h"
#include "oot3d_saria_text.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace {

using namespace Oot3dNativeGame;
using namespace Oot3dNativeGame::SariaMessages;
using U32 = std::uint32_t;

void Require(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}
bool Near(float value, float expected) { return std::abs(value - expected) < 1e-3F; }

struct FakeMemory {
  std::map<U32, U32> Words;
  bool Read32(U32 address, U32 *value) {
    const auto it = Words.find(address);
    if (it == Words.end()) return false;
    *value = it->second;
    return true;
  }
  bool Write32(U32 address, U32 value) {
    Words[address] = value;
    return true;
  }
  void Load(U32 address, std::span<const std::uint8_t> bytes) {
    for (std::size_t at = 0; at < bytes.size(); at += 4U) {
      U32 word = 0U;
      for (std::size_t i = 0; i < 4U && at + i < bytes.size(); ++i) word |= U32(bytes[at + i]) << (8U * i);
      Words[address + U32(at)] = word;
    }
  }
  std::vector<std::uint8_t> Bytes(U32 address, std::size_t size) const {
    std::vector<std::uint8_t> out(size);
    for (std::size_t i = 0; i < size; ++i)
      out[i] = std::uint8_t(Words.at((address + U32(i)) & ~3U) >> (8U * ((address + U32(i)) & 3U)));
    return out;
  }
  void PutFloat(U32 address, float value) { Words[address] = std::bit_cast<U32>(value); }
  float Float(U32 address) const { return std::bit_cast<float>(Words.at(address)); }
};

std::string Text(const LabelText &label) { return std::string(label.View()); }
std::string Text(const std::vector<std::uint8_t> &bytes) { return {bytes.begin(), bytes.end()}; }
std::vector<std::uint8_t> Bytes(std::string_view text) { return {text.begin(), text.end()}; }

void TestLabels() {
  using Button = ThreeDsRecomp::Input::GamepadButton;
  const auto defaults = SariaText::DefaultLabels();
  Require(Text(defaults[Index(Label::Item1)]) == "R" && Text(defaults[Index(Label::Item2)]) == "L",
          "the Switch defaults use the items with R / L");
  Require(Text(defaults[Index(Label::Equip1)]) == "R" && Text(defaults[Index(Label::Equip2)]) == "L",
          "and assign with R / L on the Items page");
  Require(Text(defaults[Index(Label::PagePrev)]) == "ZL" && Text(defaults[Index(Label::PageNext)]) == "ZR",
          "the triggers change pages");
  Require(Text(defaults[Index(Label::Pause)]) == "+", "+ opens the pages");
  Require(defaults[Index(Label::View)] == IconLabel(kIconDpadUp) &&
              defaults[Index(Label::Ocarina)] == IconLabel(kIconDpadDown),
          "View on D-pad Up, Ocarina on Down, as icons");
  Require(defaults[Index(Label::Minimap)].Size == 0U, "no minimap button by default");

  SariaText::LabelInputs in;
  in.ShouldersAreZlZr = true;
  // Swap shoulders / triggers, SariaUI's bumpers: the items on ZR / ZL,
  // the bumpers page.
  in.Item1 = Button::RightShoulder;
  in.Item2 = Button::LeftShoulder;
  in.Pause = Button::Start;
  in.Select = Button::Back;
  in.PauseControls = ResolveSariaPauseControls(
      {Button::LeftTrigger, Button::RightTrigger, Button::LeftShoulder, Button::RightShoulder},
      SariaPauseButtons::Bumpers, true);
  in.SelectAction = TopScreenSelectAction::MinimapToggle;
  in.Dpad = {TopScreenDpadAction::Ocarina, TopScreenDpadAction::None, TopScreenDpadAction::View,
             TopScreenDpadAction::MinimapToggle};
  const auto swapped = SariaText::ResolveLabels(in);
  Require(Text(swapped[Index(Label::Item1)]) == "ZR" && Text(swapped[Index(Label::Item2)]) == "ZL",
          "swapped: the items on ZR / ZL");
  Require(Text(swapped[Index(Label::PagePrev)]) == "L" && Text(swapped[Index(Label::PageNext)]) == "R",
          "swapped: the bumpers change pages");
  Require(Text(swapped[Index(Label::Minimap)]) == "-", "SELECT toggles the minimap: -");
  Require(swapped[Index(Label::View)] == IconLabel(kIconDpadLeft) &&
              swapped[Index(Label::Ocarina)] == IconLabel(kIconDpadUp),
          "the D-pad's own directions");
  in.SelectAction = TopScreenSelectAction::SaveScreen;
  Require(SariaText::ResolveLabels(in)[Index(Label::Minimap)] == IconLabel(kIconDpadRight),
          "else the D-pad direction toggling it");
  in.Item1 = Button::DpadRight;
  Require(SariaText::ResolveLabels(in)[Index(Label::Item1)] == IconLabel(kIconDpadRight),
          "a D-pad binding reads as its icon");
}

// "Press A, or B." -> "Press <Pause>{ then <View>| alone}!" over 13 bytes.
constexpr Piece kInsert[]{
    {PieceKind::Label, Label::Pause, 0, 0, {}},
    {PieceKind::IfBound, Label::View, 2, 1, {}},
    {PieceKind::Text, Label::Item1, 0, 0, " then "},
    {PieceKind::Label, Label::View, 0, 0, {}},
    {PieceKind::Text, Label::Item1, 0, 0, " alone"},
};
constexpr Piece kBang[]{{PieceKind::Text, Label::Item1, 0, 0, "!"}};
constexpr Edit kEdits[]{{6, 7, kInsert}, {13, 1, kBang}};
constexpr std::string_view kOriginal = "Press A, or B.";

Message TestMessage(std::uint32_t id) {
  return {id, Fingerprint(std::span(reinterpret_cast<const std::uint8_t *>(kOriginal.data()), kOriginal.size())),
          static_cast<std::uint32_t>(kOriginal.size()), kEdits};
}

void TestRender() {
  const auto message = TestMessage(0x10);
  const auto original = Bytes(kOriginal);
  Labels labels{};
  labels[Index(Label::Pause)] = TextLabel("+");
  std::vector<std::uint8_t> out;
  Require(Render(original, message, labels, out) && Text(out) == "Press + alone!", "an unbound View: the else text");
  labels[Index(Label::View)] = IconLabel(kIconDpadUp);
  Require(Render(original, message, labels, out) && Text(out) == "Press + then \x7F\x24\x02!",
          "a bound View: its icon");
  Require(MaxRenderedSize(message) >= out.size() && MaxRenderedSize(message) == 6U + 4U + (6U + 4U) + 1U,
          "the longest rendering: every label 4 bytes, the longer branch");
  labels[Index(Label::Pause)] = {};
  Require(!Render(original, message, labels, out), "an unbound label outside a branch keeps the game's text");
  Require(!Render(Bytes("Press A, or C"), message, labels, out), "another text is refused");
}

// A QM table: `count` records, each text "Press A, or B." in slots 2/4.
std::vector<std::uint8_t> Qm(std::uint32_t count) {
  std::vector<std::uint8_t> qm(16U + count * 96U, 0U);
  const auto put = [&](std::size_t at, std::uint32_t value) {
    for (unsigned i = 0; i < 4U; ++i) qm[at + i] = std::uint8_t(value >> (8U * i));
  };
  put(0, 0x4D51U);
  put(4, 4U);
  put(8, count);
  for (std::uint32_t i = 0; i < count; ++i) {
    put(16U + i * 96U, 0x10U + i);
    for (std::uint32_t slot : {2U, 4U}) {
      put(16U + i * 96U + 16U + slot * 8U, std::uint32_t(qm.size()));
      put(16U + i * 96U + 20U + slot * 8U, std::uint32_t(kOriginal.size()));
      qm.insert(qm.end(), kOriginal.begin(), kOriginal.end());
      while (qm.size() % 4U) qm.push_back(0U);
    }
  }
  return qm;
}

std::uint32_t Get32(std::span<const std::uint8_t> b, std::size_t at) {
  return U32(b[at]) | (U32(b[at + 1]) << 8U) | (U32(b[at + 2]) << 16U) | (U32(b[at + 3]) << 24U);
}

void TestBuildTable() {
  const auto qm = Qm(3U);
  const Message english[]{TestMessage(0x11)};
  Message french[]{TestMessage(0x11)};
  french[0].Fingerprint ^= 1U; // another text
  const Catalog catalogs[]{{"english", 2U, english}, {"french", 4U, french}};
  Labels labels = SariaText::DefaultLabels();
  std::string error;
  const auto table = BuildTable(qm, catalogs, labels, &error);
  Require(table.has_value(), "the matching catalog applies");
  Require(table->Applied == std::vector<std::string>{"english"} && table->Skipped.size() == 1U &&
              table->Skipped[0] == "french: 0x0011 differs",
          "a language whose text differs keeps it");
  Require(table->Bytes.size() > qm.size(), "the table grows");
  // Only record 1's slot 2 moved; every original byte else stays.
  for (std::size_t at = 0; at < qm.size(); ++at) {
    const bool field = at >= 16U + 96U + 16U + 16U && at < 16U + 96U + 16U + 24U;
    if (!field) Require(table->Bytes[at] == qm[at], "the rest of the file is the game's");
  }
  const auto &slot = table->Slots.at(0);
  Require(table->Slots.size() == 1U && slot.Id == 0x11U && slot.Record == 1U && slot.Language == 2U &&
              slot.Offset >= qm.size() && slot.Offset % 4U == 0U && slot.Capacity >= MaxRenderedSize(english[0]),
          "one slot past the file");
  const std::uint32_t field = 16U + 96U + 16U + 16U;
  Require(Get32(table->Bytes, field) == slot.Offset, "the record points at the slot");
  const std::string rendered = "Press + then \x7F\x24\x02!";
  Require(Get32(table->Bytes, field + 4U) == rendered.size() &&
              std::equal(rendered.begin(), rendered.end(), table->Bytes.begin() + slot.Offset),
          "the slot holds the rendering");
  Require(Get32(table->Bytes, table->Signature) == kSignature0 &&
              Get32(table->Bytes, table->Signature + 4U) == kSignature1 &&
              table->Signature + 8U == table->Bytes.size(),
          "the signature ends the file");
  Require(!BuildTable(qm, std::span(catalogs).subspan(1), labels, &error) && !error.empty(),
          "no catalog matching: nothing");
  Require(!BuildTable(std::vector<std::uint8_t>(12U), catalogs, labels, &error), "not a QM table");
  labels[Index(Label::Pause)] = {};
  const auto unbound = BuildTable(qm, catalogs, labels, &error);
  Require(unbound && Get32(unbound->Bytes, field + 4U) == kOriginal.size(),
          "an unbound label: the slot holds the game's text");
}

constexpr U32 kTableObject = 0x08100000U;
constexpr U32 kFile = 0x08200000U;

void TestRefresh() {
  const auto qm = Qm(3U);
  const Message english[]{TestMessage(0x11)};
  const Catalog catalogs[]{{"english", 2U, english}};
  auto table = BuildTable(qm, catalogs, SariaText::DefaultLabels(), nullptr);
  Require(table.has_value(), "table");
  FakeMemory m;
  for (const auto &word : SariaText::kCode) m.Words[word.Address] = word.Word;
  m.Load(kFile, table->Bytes);
  m.Words[kTableObject + 4U] = kFile;
  m.Words[kTableObject + 8U] = kFile + 16U;
  m.Words[SariaText::kSaveContext + 4U] = 1U; // child
  const U32 slotOffset = table->Slots[0].Offset, field = kFile + 16U + 96U + 16U + 16U;
  SariaTextRuntime runtime;
  runtime.Install(std::move(*table));
  auto child = SariaText::DefaultLabels(), adult = child;
  child[Index(Label::Pause)] = TextLabel("-");
  child[Index(Label::View)] = {};
  runtime.SetLabels(child, adult);
  oot3d::recomp::a32::GuestState state{};
  state.r[0] = kTableObject;
  state.r[1] = 0x10U;
  const auto before = m.Words;
  runtime.Execute(SariaText::kMessageLookupPc, state, m);
  Require(m.Words == before, "another message: nothing written");
  state.r[1] = 0x11U;
  runtime.Execute(SariaText::kMessageLookupPc, state, m);
  Require(m.Words.at(field + 4U) == 14U && Text(m.Bytes(kFile + slotOffset, 14U)) == "Press - alone!",
          "the child's bindings rendered in the guest's copy");
  m.Words[SariaText::kSaveContext + 4U] = 0U;
  runtime.Execute(SariaText::kMessageLookupPc, state, m);
  Require(Text(m.Bytes(kFile + slotOffset, m.Words.at(field + 4U))) == "Press + then \x7F\x24\x02!",
          "the adult's");
  m.Words[kTableObject + 4U] = kFile + 4U;
  const auto other = m.Words;
  runtime.Execute(SariaText::kMessageLookupPc, state, m);
  Require(m.Words == other, "a table without the signature (another file) is left alone");
}

void TestPaneStep() {
  FakeMemory m;
  for (const auto &word : SariaText::kCode) m.Words[word.Address] = word.Word;
  constexpr U32 kPane = 0x08300000U;
  m.Words[SariaText::kMessage] = SariaText::kMessageVtable;
  m.Words[SariaText::kMessage + 0xCU] = 1U;
  m.Words[SariaText::kMessage + 0xF38U] = 2U;
  m.Words[SariaText::kMessage + 0x56CU] = kPane;
  SariaTextRuntime runtime;
  oot3d::recomp::a32::GuestState state{};
  state.r[4] = kPane;
  state.vfp[17] = std::bit_cast<U32>(1.0F);
  runtime.Execute(SariaText::kPaneStepPc, state, m);
  Require(Near(std::bit_cast<float>(state.vfp[17]), 1.3F), "the opening plate steps 1.3 times");
  state.vfp[17] = std::bit_cast<U32>(1.0F);
  m.Words[SariaText::kMessage + 0xF38U] = 5U;
  runtime.Execute(SariaText::kPaneStepPc, state, m);
  Require(std::bit_cast<float>(state.vfp[17]) == 1.0F, "an open box keeps its pace");
  m.Words[SariaText::kMessage + 0xF38U] = 2U;
  state.r[4] = kPane + 0x100U;
  runtime.Execute(SariaText::kPaneStepPc, state, m);
  Require(std::bit_cast<float>(state.vfp[17]) == 1.0F, "other panes keep theirs");
  FakeMemory changed = m;
  changed.Words[SariaText::kPaneStepPc] = 0U;
  SariaTextRuntime other;
  state.r[4] = kPane;
  other.Execute(SariaText::kPaneStepPc, state, changed);
  Require(std::bit_cast<float>(state.vfp[17]) == 1.0F, "other code: nothing");
}

constexpr U32 kPlate = 0x08400000U, kBackground = 0x08410000U, kArrow = 0x08420000U, kArrowModel = 0x08430000U,
              kView = 0x08500000U;

// The box open (state 5): pane 1 the plate (its background model), pane 2
// the advance icon; the plate centred at (200, 180), the icon at (330, 205).
FakeMemory BoxMemory() {
  FakeMemory m;
  for (const auto &word : SariaText::kCode) m.Words[word.Address] = word.Word;
  using SariaText::kMessage;
  m.Words[kMessage] = SariaText::kMessageVtable;
  m.Words[kMessage + 0xF38U] = 5U;
  m.Words[kMessage + 0xF48U] = 0U;
  for (U32 i = 0; i < 256U; ++i) m.Words[kMessage + 0x568U + i * 4U] = 0U;
  m.Words[kMessage + 0x56CU] = kPlate;
  m.Words[kMessage + 0x570U] = kArrow;
  for (const auto [pane, model] : {std::pair{kPlate, kBackground}, std::pair{kArrow, kArrowModel}}) {
    m.Words[pane] = 0x004ED234U;
    m.Words[pane + 4U] = kMessage + 0x168U;
    m.Words[pane + 0x64U] = model;
    m.Words[pane + 0x68U] = 0U;
    m.Words[model] = SariaPauseGuest::kModelVtable;
  }
  for (U32 i = 0; i < 12U; ++i) {
    m.PutFloat(kBackground + 0xCU + i * 4U, i % 5U == 0U ? 1.0F : 0.0F);
    m.PutFloat(kArrowModel + 0xCU + i * 4U, i % 5U == 0U ? 1.0F : 0.0F);
  }
  m.PutFloat(kBackground + 0xCU + 12U, 200.0F);
  m.PutFloat(kBackground + 0xCU + 28U, 180.0F);
  m.PutFloat(kArrowModel + 0xCU + 12U, 330.0F);
  m.PutFloat(kArrowModel + 0xCU + 28U, 205.0F);
  m.Words[kMessage + 0x974U] = 0U;
  return m;
}
void IdentityView(FakeMemory &m) {
  for (U32 i = 0; i < 12U; ++i) m.PutFloat(kView + i * 4U, i % 5U == 0U ? 1.0F : 0.0F);
}

void TestTextboxPose() {
  FakeMemory m = BoxMemory();
  SariaTextRuntime runtime;
  IdentityView(m);
  Require(runtime.TransformModelView(m, kView, kBackground), "the plate is posed");
  // x' = sx * x + tx about the plate's centre: width 1.05 * scale 0.83.
  const float sx = 1.05F * 0.83F, sy = 0.83F;
  Require(Near(m.Float(kView), sx) && Near(m.Float(kView + 20U), sy), "0.83 of its size, 1.05 wide");
  Require(Near(m.Float(kView + 12U), 200.0F * (1.0F - sx)) && Near(m.Float(kView + 28U), -4.6F + 180.0F * (1.0F - sy)),
          "about its centre, 4.6 up");
  IdentityView(m);
  Require(runtime.TransformModelView(m, kView, kArrowModel), "the advance icon is posed");
  const float isx = 1.1F * 0.83F;
  const float x = 0.83F * (-168.7F + (1.0F - 1.1F) * (330.0F - 200.0F));
  Require(Near(m.Float(kView), isx) && Near(m.Float(kView + 12U), x + 200.0F * (1.0F - isx)),
          "1.1 its size, under the text's middle");
  IdentityView(m);
  m.Words[SariaText::kMessage + 0xF48U] = 1U;
  Require(runtime.TransformModelView(m, kView, kBackground) &&
              Near(m.Float(kView + 28U), -4.6F - 77.5F + 180.0F * (1.0F - sy)),
          "a wooden sign's box goes 77.5 up");
  IdentityView(m);
  m.Words[SariaText::kMessage + 0xF38U] = 0U;
  Require(!runtime.TransformModelView(m, kView, kBackground), "a closed box is not posed");
  m.Words[SariaText::kMessage + 0xF38U] = 5U;
  Require(!runtime.TransformModelView(m, kView, kView), "another model is not posed");
}

void TestCatalogs() {
  const auto catalogs = Catalogs();
  Require(catalogs.size() == 3U && catalogs[0].Name == "english" && catalogs[0].Slot == 2U &&
              catalogs[1].Name == "french" && catalogs[1].Slot == 4U && catalogs[2].Name == "spanish" &&
              catalogs[2].Slot == 6U,
          "English, French and Spanish in their EUR slots");
  for (const auto &catalog : catalogs) {
    Require(catalog.Messages.size() == 78U, "78 messages each");
    for (std::size_t i = 0; i < catalog.Messages.size(); ++i) {
      const auto &message = catalog.Messages[i];
      Require(message.Id == catalogs[0].Messages[i].Id, "the same messages in each language");
      std::uint32_t cursor = 0U;
      for (const auto &edit : message.Edits) {
        Require(edit.Offset >= cursor && edit.Offset + edit.Remove <= message.Size, "edits in order, inside");
        cursor = edit.Offset + edit.Remove;
      }
      Require(MaxRenderedSize(message) < 4096U, "a bounded slot");
    }
  }
  // 0x1036 names the slots' buttons; 0x103F calls Navi with View.
  const auto uses = [&](std::uint32_t id, Label label) {
    for (const auto &message : catalogs[0].Messages)
      if (message.Id == id)
        for (const auto &edit : message.Edits)
          for (const auto &piece : edit.Insert)
            if (piece.Kind != PieceKind::Text && piece.Name == label) return true;
    return false;
  };
  Require(uses(0x1036U, Label::Item1) && uses(0x1036U, Label::Equip2) && uses(0x103FU, Label::View) &&
              uses(0x1039U, Label::Minimap) && uses(0x10C7U, Label::Ocarina) && uses(0x2065U, Label::PageNext),
          "the labels where the controls are named");
}

// A Level-3 RomFS: root / message / eu / {a.bin, eu.qm}.
std::vector<std::uint8_t> RomFs(std::span<const std::uint8_t> qm) {
  std::vector<std::uint8_t> dirs, files, data;
  const auto put32 = [](std::vector<std::uint8_t> &b, std::uint32_t v) {
    for (unsigned i = 0; i < 4U; ++i) b.push_back(std::uint8_t(v >> (8U * i)));
  };
  const auto name = [](std::vector<std::uint8_t> &b, std::string_view n) {
    for (char c : n) b.insert(b.end(), {std::uint8_t(c), 0U});
    while (b.size() % 4U) b.push_back(0U);
  };
  constexpr std::uint32_t kNone = 0xFFFFFFFFU;
  // Directories at 0 (root), 24 (message), 24 + 24 + 16 (eu).
  for (const auto [parent, child, file, label] :
       {std::tuple{0U, 24U, kNone, std::string_view{}}, std::tuple{0U, 64U, kNone, std::string_view{"message"}},
        std::tuple{24U, kNone, 0U, std::string_view{"eu"}}}) {
    put32(dirs, parent);
    put32(dirs, kNone);
    put32(dirs, child);
    put32(dirs, file);
    put32(dirs, kNone);
    put32(dirs, std::uint32_t(label.size() * 2U));
    name(dirs, label);
  }
  Require(dirs.size() == 24U + 40U + 28U, "directory table layout");
  const std::vector<std::uint8_t> other{1, 2, 3, 4, 5, 6, 7, 8};
  for (const auto [label, payload, next] :
       {std::tuple{std::string_view{"a.bin"}, std::span<const std::uint8_t>(other), 44U},
        std::tuple{std::string_view{"eu.qm"}, qm, kNone}}) {
    put32(files, 64U);
    put32(files, next);
    put32(files, std::uint32_t(data.size()));
    put32(files, 0U);
    put32(files, std::uint32_t(payload.size()));
    put32(files, 0U);
    put32(files, kNone);
    put32(files, std::uint32_t(label.size() * 2U));
    name(files, label);
    data.insert(data.end(), payload.begin(), payload.end());
    while (data.size() % 16U) data.push_back(0U);
  }
  Require(files.size() == 44U + 44U, "file table layout");
  std::vector<std::uint8_t> view;
  const std::uint32_t dirOffset = 0x28U, fileOffset = dirOffset + std::uint32_t(dirs.size()),
                      dataOffset = (fileOffset + std::uint32_t(files.size()) + 15U) & ~15U;
  for (std::uint32_t v : {0x28U, 0U, 0U, dirOffset, std::uint32_t(dirs.size()), 0U, 0U, fileOffset,
                          std::uint32_t(files.size()), dataOffset})
    put32(view, v);
  view.insert(view.end(), dirs.begin(), dirs.end());
  view.insert(view.end(), files.begin(), files.end());
  view.resize(dataOffset, 0U);
  view.insert(view.end(), data.begin(), data.end());
  return view;
}

void TestOverlay() {
  const auto qm = Qm(2U);
  const auto view = RomFs(qm);
  const NativeA32RomFsOverlay::BaseReader image = [&](uint64_t offset, std::span<std::uint8_t> bytes) {
    if (offset > view.size() || bytes.size() > view.size() - offset) return false;
    std::memcpy(bytes.data(), view.data() + offset, bytes.size());
    return true;
  };
  const auto file = FindRomFsFile(image, view.size(), "message/eu/eu.qm");
  Require(file && file->Size == qm.size() &&
              std::equal(qm.begin(), qm.end(), view.begin() + std::ptrdiff_t(file->Payload)),
          "the file found by its path");
  Require(!FindRomFsFile(image, view.size(), "message/us/us.qm") &&
              !FindRomFsFile(image, view.size(), "message/eu/eu.qmx"),
          "other paths are not");
  const std::vector<std::uint8_t> payload{9, 8, 7, 6, 5, 4, 3, 2, 1};
  const auto overlay = NativeA32RomFsOverlay::WithFile(nullptr, view.size(), *file, payload);
  Require(overlay && overlay->BaseViewSize() == view.size() && overlay->ViewSize() >= view.size() + payload.size(),
          "an overlay over the image");
  const NativeA32RomFsOverlay::BaseReader composed = [&](uint64_t offset, std::span<std::uint8_t> bytes) {
    return overlay->Read(offset, bytes, image);
  };
  const auto moved = FindRomFsFile(composed, overlay->ViewSize(), "message/eu/eu.qm");
  std::vector<std::uint8_t> read(payload.size());
  Require(moved && moved->Size == payload.size() && moved->Field == file->Field &&
              composed(moved->Payload, read) && read == payload,
          "the file reads as the payload");
  const auto a = FindRomFsFile(composed, overlay->ViewSize(), "message/eu/a.bin");
  std::vector<std::uint8_t> rest(8U);
  Require(a && composed(a->Payload, rest) && rest == std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6, 7, 8},
          "the other files stay");
  std::vector<std::uint8_t> old(qm.size());
  Require(composed(file->Payload, old) && old == qm, "the old payload's bytes stay where they were");
  // Over another overlay: the inner view is read through it.
  const std::vector<std::uint8_t> second{42};
  const auto layered = NativeA32RomFsOverlay::WithFile(overlay, view.size(), *a, second);
  const NativeA32RomFsOverlay::BaseReader both = [&](uint64_t offset, std::span<std::uint8_t> bytes) {
    return layered->Read(offset, bytes, image);
  };
  std::vector<std::uint8_t> one(1U);
  const auto qmAgain = FindRomFsFile(both, layered->ViewSize(), "message/eu/eu.qm");
  const auto aAgain = FindRomFsFile(both, layered->ViewSize(), "message/eu/a.bin");
  Require(layered && layered->BaseViewSize() == view.size() && qmAgain && aAgain && both(qmAgain->Payload, read) &&
              read == payload && both(aAgain->Payload, one) && one[0] == 42U,
          "layered over the mods' overlay, both files replaced");
}

} // namespace

int main() {
  TestLabels();
  TestRender();
  TestBuildTable();
  TestRefresh();
  TestPaneStep();
  TestTextboxPose();
  TestCatalogs();
  TestOverlay();
  std::puts("oot3d_saria_text_tests: ok");
  return 0;
}
