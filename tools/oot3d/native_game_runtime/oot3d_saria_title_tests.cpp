// SariaUI title (oot3d_saria_title.h): the prompt moved to the upper target
// and placed under the logo, other sprites untouched, the copyright fade for
// one draw with the native alpha restored, and nothing on other code.
#include "oot3d_saria_title.h"

#include <cstdio>
#include <cstdlib>
#include <map>

namespace {

using namespace Oot3dNativeGame;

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

constexpr std::uint32_t kOwner = 0x08100000U;
constexpr std::uint32_t kPlay = 0x08200000U;
constexpr std::uint32_t kActor = 0x08300000U;
constexpr std::uint32_t kOtherActor = 0x08310000U;
constexpr std::uint32_t kModel = 0x08320000U;
constexpr std::uint32_t kRect = 0x0FFFFF28U; // sp + 0x28

FakeMemory TitleMemory() {
  FakeMemory memory;
  for (const auto &word : kSariaTitleCode) memory.Words[word.Address] = word.Word;
  memory.Words[kSariaTitleOwner] = kOwner;
  const std::uint32_t record = kOwner + kSariaTitlePromptRecordOffset;
  memory.PutFloat(record + 8U, 208.0F);
  memory.PutFloat(record + 12U, 32.0F);
  const std::array<float, 4> bounds{180.0F, 212.0F, 56.0F, 264.0F};
  for (std::uint32_t index = 0; index < bounds.size(); ++index)
    memory.PutFloat(kRect + 4U * index, bounds[index]);
  // Category 6: another actor, then EnMag with its copyright at alpha 102.
  memory.Words[kOwner] = kPlay;
  memory.Words[kPlay + 0x20CCU] = kOtherActor;
  memory.Words[kOtherActor] = 0x00060004U;
  memory.Words[kOtherActor + 0x140U] = 0x00200000U;
  memory.Words[kOtherActor + 0x130U] = kActor;
  memory.Words[kActor] = 0x00060171U;
  memory.Words[kActor + 0x140U] = 0x001DA4F4U;
  memory.Words[kActor + 0x1ACU] = kModel;
  memory.PutFloat(kActor + 0x1D8U, 102.0F);
  memory.Words[kActor + 0x130U] = 0U;
  return memory;
}

oot3d::recomp::a32::GuestState PromptState(std::uint32_t record) {
  oot3d::recomp::a32::GuestState state;
  state.r[1] = 6U;
  state.r[3] = kRect;
  state.r[4] = record;
  return state;
}

void TestPrompt() {
  auto memory = TitleMemory();
  SariaTitleRuntime title;
  auto state = PromptState(kOwner + kSariaTitlePromptRecordOffset);
  title.Execute(kSariaTitlePromptTargetPc, state, memory);
  Require(state.r[1] == kSariaTitleUpperTarget, "the prompt is queued on the upper screen");
  // Bounds 180..212 x 56..264: centre (196, 160), 32x208 scaled by 0.55.
  Require(Near(memory.Float(kRect), 257.2F) && Near(memory.Float(kRect + 4U), 274.8F),
          "the prompt sits 70 units under its native centre, 0.55 times as tall");
  Require(Near(memory.Float(kRect + 8U), 142.8F) && Near(memory.Float(kRect + 12U), 257.2F),
          "the 320-wide layout is centred on the 400-wide screen, 0.55 times as wide");

  // The background and the version cards share the renderer and stay below.
  auto other = TitleMemory();
  auto background = PromptState(kOwner + 0x200U);
  title.Execute(kSariaTitlePromptTargetPc, background, other);
  Require(background.r[1] == 6U && other.Float(kRect) == 180.0F, "another record keeps target and bounds");
  other.PutFloat(kOwner + kSariaTitlePromptRecordOffset + 8U, 64.0F);
  auto resized = PromptState(kOwner + kSariaTitlePromptRecordOffset);
  title.Execute(kSariaTitlePromptTargetPc, resized, other);
  Require(resized.r[1] == 6U && other.Float(kRect + 8U) == 56.0F, "a record that is not the 208x32 prompt stays");
}

void TestFade() {
  auto memory = TitleMemory();
  SariaTitleRuntime title;
  const std::uint32_t alpha = kOwner + kSariaTitlePromptAlphaOffset;
  // The native oscillator overshoots 1 by a step; its word must come back exactly.
  memory.PutFloat(alpha, 1.0F + 1.0F / 30.0F);
  const std::uint32_t original = memory.Words[alpha];
  oot3d::recomp::a32::GuestState draw;
  draw.r[0] = kOwner;
  title.Execute(kSariaTitleDrawPc, draw, memory);
  Require(Near(memory.Float(alpha), 0.4F), "the prompt takes the copyright's alpha for the draw");
  oot3d::recomp::a32::GuestState ret;
  ret.r[4] = kOwner;
  title.Execute(kSariaTitleDrawReturnPcB, ret, memory);
  Require(memory.Words[alpha] == original, "the return restores the native alpha word");

  // A pulse at half: the copyright scales it.
  memory.PutFloat(alpha, 0.5F);
  title.Execute(kSariaTitleDrawPc, draw, memory);
  Require(Near(memory.Float(alpha), 0.2F), "the copyright scales the native pulse");
  title.Execute(kSariaTitleDrawReturnPcA, ret, memory);
  Require(memory.Float(alpha) == 0.5F, "the other return restores it too");

  // Without the copyright actor the prompt keeps its own alpha.
  memory.Words[kOtherActor + 0x130U] = 0U;
  title.Execute(kSariaTitleDrawPc, draw, memory);
  Require(memory.Float(alpha) == 0.5F, "no EnMag: no fade");
  title.Execute(kSariaTitleDrawReturnPcA, ret, memory);
  Require(memory.Float(alpha) == 0.5F, "no EnMag: nothing to restore");
}

void TestOtherCode() {
  auto memory = TitleMemory();
  memory.Words[0x002E7AA8U] = 0xE3A01005U;
  SariaTitleRuntime title;
  auto state = PromptState(kOwner + kSariaTitlePromptRecordOffset);
  title.Execute(kSariaTitlePromptTargetPc, state, memory);
  Require(title.CodeDiffers(), "a different word disables the hooks");
  Require(state.r[1] == 6U && memory.Float(kRect) == 180.0F, "other code is left alone");
  for (const std::uint32_t pc : kSariaTitleHookPcs) Require(IsSariaTitleHookPc(pc), "every hook pc is recognised");
  Require(!IsSariaTitleHookPc(0x002E7AA8U), "the mov itself is not a hook");
}

} // namespace

int main() {
  TestPrompt();
  TestFade();
  TestOtherCode();
  std::puts("oot3d_saria_title_tests: ok");
  return 0;
}
