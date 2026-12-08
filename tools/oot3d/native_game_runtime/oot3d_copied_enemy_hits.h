#pragma once

#include "recomp/a32_runtime.h"
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace Oot3dNativeGame {
class NativeA32Memory;
class NativeA32Process;
namespace Lan { class Session; struct Event; }
namespace CopiedEnemyHits {

// Owns only local original-spawn provenance and transient copied accepted hits.
// There is no shared HP, death history, reward ownership or room catch-up.
class Runtime final {
public:
  Runtime();
  ~Runtime();
  Runtime(const Runtime &) = delete;
  Runtime &operator=(const Runtime &) = delete;
  void Tick(NativeA32Process &process, Lan::Session *session);
  void Handle(const Lan::Event &event);
  std::optional<std::uint32_t> Hook(std::uint32_t pc,
      oot3d::recomp::a32::GuestState &state, NativeA32Memory &memory);
  // Connection teardown retains original native births, including offline ones.
  void EndSession();
  // Memory replacement invalidates provenance until the next original room load.
  void Reset();
  bool CaptureSafe() const noexcept;
  static std::vector<std::uint32_t> HookPcs();
private:
  struct Impl;
  std::unique_ptr<Impl> m;
};

} // namespace CopiedEnemyHits
} // namespace Oot3dNativeGame
