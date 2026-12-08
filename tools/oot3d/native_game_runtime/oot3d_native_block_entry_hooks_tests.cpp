// Tests of the block-entry hook list (oot3d_native_block_entry_hooks.h) and
// of the hook-gate check of sparse whole-AOT code (Oot3dWholeAotHookGatesError).

#include "oot3d_native_block_entry_hooks.h"

#include "oot3d_damage_multiplier.h"
#include "oot3d_landing_roll.h"
#include "oot3d_master_quest_mirror.h"
#include "oot3d_n64_idle_animations.h"
#include "oot3d_quick_put_away.h"
#include "oot3d_roll_dash.h"
#include "oot3d_saria_death.h"
#include "oot3d_saria_hud.h"
#include "oot3d_saria_title.h"
#include "oot3d_simple_shadow.h"
#include "oot3d_native_a32_window_guest_pcs.h"
#include "oot3d_native_compiled_functions.h"
#include "oot3d_native_whole_aot_runtime.h"
#include "oot3d_top_screen_input_cadence.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int gFailures = 0;

void Expect(bool condition, const char *message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    ++gFailures;
  }
}

using Oot3dNativeGame::Oot3dBlockEntryHookOptions;


Oot3dBlockEntryHookOptions OptionsFromBits(unsigned bits) {
  Oot3dBlockEntryHookOptions options;
  options.PlayerTemporal = (bits & 1U) != 0U;
  options.TypedGameplayObservableExits = (bits & 2U) != 0U;
  options.TopScreen = (bits & 4U) != 0U;
  options.ExtendedDiagnostics = (bits & 8U) != 0U;
  options.ActorProfile = (bits & 16U) != 0U;
  options.HdFonts = (bits & 32U) != 0U;
  options.SariaInterface = (bits & 64U) != 0U;
  return options;
}
constexpr unsigned kOptionCombinations = 128U;

void TestHookEligibility() {
  for (unsigned bits = 0U; bits < kOptionCombinations; ++bits) {
    const auto options = OptionsFromBits(bits);
    const auto list = Oot3dNativeGame::Oot3dNativeBlockEntryHookPcs(options);
    Expect(std::is_sorted(list.begin(), list.end()) &&
               std::adjacent_find(list.begin(), list.end()) == list.end(),
           "the hook list must be sorted and unique");
  }
  // Snapshots of the product (TopScreen, Enhanced60, HD fonts) and default
  // developer configurations.
  Oot3dBlockEntryHookOptions product;
  product.PlayerTemporal = true;
  product.TopScreen = true;
  product.HdFonts = true;
  const auto productList = Oot3dNativeGame::Oot3dNativeBlockEntryHookPcs(product);
  Expect(std::binary_search(productList.begin(), productList.end(),
                            Oot3dNativeGame::kLandingRollHookPc),
         "the landing roll hook is in the product list");
  for (const uint32_t pc : Oot3dNativeGame::kRollDashHookPcs)
    Expect(std::binary_search(productList.begin(), productList.end(), pc),
           "every Roll dash hook is in the product list");
  const auto minimalList = Oot3dNativeGame::Oot3dNativeBlockEntryHookPcs({});
  for (const uint32_t pc : Oot3dNativeGame::kRollDashHookPcs)
    Expect(std::binary_search(minimalList.begin(), minimalList.end(), pc),
           "the Roll dash hooks are in every configuration (the menu turns it on at once)");
  std::vector<uint32_t> gameplayOptions{Oot3dNativeGame::kDamageMultiplierHookPc,
                                        Oot3dNativeGame::kQuickPutAwayHookPc,
                                        Oot3dNativeGame::kMasterQuestMirrorApplyPc,
                                        Oot3dNativeGame::kSimpleShadowHookPc,
                                        Oot3dNativeGame::kN64IdleAnimationsHookPc};
  for (const auto &read : Oot3dNativeGame::kMasterQuestMirrorReads)
    gameplayOptions.push_back(read.HookPc);
  for (const uint32_t pc : gameplayOptions)
    Expect(std::binary_search(minimalList.begin(), minimalList.end(), pc) &&
               std::binary_search(productList.begin(), productList.end(), pc),
           "the gameplay option hooks are in every configuration (the menu turns them on at once)");
  Expect(std::binary_search(productList.begin(), productList.end(),
                            Oot3dNativeGame::kTopScreenInputUpdateBoundary),
         "the TopScreen input boundary is in the product list");
  Expect(!std::binary_search(productList.begin(), productList.end(),
                             Oot3dA32Window::kEnMagInit),
         "extended diagnostics stay out of the product list");
  Expect(!std::binary_search(productList.begin(), productList.end(),
                             Oot3dNativeGame::kSariaTitlePromptTargetPc) &&
             !std::binary_search(productList.begin(), productList.end(),
                                 Oot3dNativeGame::kSariaHudModelViewPc) &&
             !std::binary_search(productList.begin(), productList.end(),
                                 Oot3dNativeGame::kSariaHudLoadingIconPc) &&
             !std::binary_search(productList.begin(), productList.end(),
                                 Oot3dNativeGame::SariaDeath::kLayoutUpdatePc),
         "the SariaUI hooks exist only with the SariaUI interface");
  Expect(!std::binary_search(productList.begin(), productList.end(), 0x00442F38U),
         "0x00442F38 (dungeon map cursor) is never a hook");
}

void TestUnionCoversEveryConfiguration() {
  const auto all = Oot3dNativeGame::Oot3dNativeAllBlockEntryHookPcs();
  std::vector<uint32_t> unionOfAll;
  for (unsigned bits = 0U; bits < kOptionCombinations; ++bits) {
    const auto list = Oot3dNativeGame::Oot3dNativeBlockEntryHookPcs(OptionsFromBits(bits));
    unionOfAll.insert(unionOfAll.end(), list.begin(), list.end());
  }
  std::sort(unionOfAll.begin(), unionOfAll.end());
  unionOfAll.erase(std::unique(unionOfAll.begin(), unionOfAll.end()), unionOfAll.end());
  Expect(all == unionOfAll, "the census union equals the union over every configuration");
  Expect(all == Oot3dNativeGame::Oot3dNativeBlockEntryHookPcs(
                    OptionsFromBits(kOptionCombinations - 1U)),
         "every option on gives the union");
  for (const uint32_t pc : all) Expect((pc & 3U) == 0U, "hook PCs are word aligned");
  const auto sources = Oot3dNativeGame::Oot3dNativeBlockEntryHookSources(
      Oot3dNativeGame::Oot3dAllBlockEntryHookOptions());
  for (const auto &source : sources)
    Expect(!source.Source.empty() &&
               std::binary_search(all.begin(), all.end(), source.Pc),
           "every census source names a PC of the union");
}

void TestHookGateCheck() {
  using Oot3dNativeGame::Oot3dWholeAotHookGateSet;
  using Oot3dNativeGame::Oot3dWholeAotHookGatesError;
  const auto all = Oot3dNativeGame::Oot3dNativeAllBlockEntryHookPcs();
  const Oot3dWholeAotHookGateSet everyBlock{};
  Expect(Oot3dWholeAotHookGatesError(everyBlock, {}).empty(),
         "the default lowering accepts the every-block callback");
  Expect(Oot3dWholeAotHookGatesError(everyBlock, all).empty(),
         "the default lowering accepts any hook list");
  const Oot3dWholeAotHookGateSet sparse{false, all};
  for (unsigned bits = 0U; bits < kOptionCombinations; ++bits) {
    const auto list = Oot3dNativeGame::Oot3dNativeBlockEntryHookPcs(OptionsFromBits(bits));
    Expect(Oot3dWholeAotHookGatesError(sparse, list).empty(),
           "gates from the census cover every configuration");
  }
  const std::string everyBlockError = Oot3dWholeAotHookGatesError(sparse, {});
  Expect(everyBlockError.find("every block") != std::string::npos &&
             everyBlockError.find("--trace-a32-blocks") != std::string::npos,
         "sparse gates refuse the every-block callback, naming the modes that need it");
  // A gate list without the landing roll hook: the error names it.
  std::vector<uint32_t> withoutLandingRoll;
  for (const uint32_t pc : all)
    if (pc != Oot3dNativeGame::kLandingRollHookPc) withoutLandingRoll.push_back(pc);
  const Oot3dWholeAotHookGateSet missingOne{false, withoutLandingRoll};
  const std::string missingError = Oot3dWholeAotHookGatesError(missingOne, all);
  Expect(missingError.find("0x004BC080") != std::string::npos &&
             missingError.find("whole_aot_hook_gates.json") != std::string::npos,
         "an ungated hook is refused by PC with the file to regenerate");
  uint32_t missing = 0U;
  Expect(!Oot3dNativeGame::Oot3dWholeAotHookGatesCover(missingOne, all, &missing) &&
             missing == Oot3dNativeGame::kLandingRollHookPc,
         "the cover check reports the first ungated hook");
}

void TestLinkedGatesCoverTheCensus() {
  // Whatever whole-AOT code this binary links (none, the default lowering or
  // --sparse-block-entries code) gates every hook of every configuration.
  const auto gates = Oot3dNativeGame::Oot3dLinkedWholeAotHookGates();
  Expect(Oot3dNativeGame::Oot3dWholeAotHookGatesError(
             gates, Oot3dNativeGame::Oot3dNativeAllBlockEntryHookPcs())
             .empty(),
         "the linked whole-AOT code gates every hook of the census");
}

} // namespace

int main() {
  TestHookEligibility();
  TestUnionCoversEveryConfiguration();
  TestHookGateCheck();
  TestLinkedGatesCoverTheCensus();
  if (gFailures != 0) {
    std::fprintf(stderr, "%d failure(s)\n", gFailures);
    return EXIT_FAILURE;
  }
  std::printf("oot3d_native_block_entry_hooks_tests passed\n");
  return EXIT_SUCCESS;
}
