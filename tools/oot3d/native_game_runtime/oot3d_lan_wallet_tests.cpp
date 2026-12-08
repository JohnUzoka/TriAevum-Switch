#include "oot3d_native_wallet.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <thread>

namespace {
using namespace Oot3dNativeGame::LanWallet;
void Require(bool value, const char *message) {
  if (!value) { std::fprintf(stderr, "wallet: %s\n", message); std::abort(); }
}
Request Next(const State &state, std::uint8_t player, Op operation, std::uint16_t amount = 0U,
             std::uint64_t reward = 0U) {
  return {state.Epoch, state.Generation[player], state.Sequence[player] + 1U, operation, amount, reward,
          state.Connection[player]};
}
struct Memory {
  std::map<std::uint32_t, std::uint32_t> Words;
  bool Read32(std::uint32_t address, std::uint32_t *value) { *value = Words[address]; return true; }
  bool Read16(std::uint32_t address, std::uint16_t *value) { *value = Words[address]; return true; }
  bool Write16(std::uint32_t address, std::uint16_t value) { Words[address] = value; return true; }
};
void TestCodecAndExactlyOnce() {
  Authority authority;
  authority.Start(12U, 20U, 99U, 11U); authority.Join(1U, 22U);
  const auto initial = authority.Snapshot();
  const auto a = Next(initial, 0U, Op::Credit, 5U), b = Next(initial, 1U, Op::Credit, 10U);
  Require(Wire::DecodeRequest(Wire::Encode(a)) == a, "complete request codec");
  Reply ra, rb;
  std::thread one([&] { ra = authority.Apply(0U, a); });
  std::thread two([&] { rb = authority.Apply(1U, b); });
  one.join(); two.join();
  Require(ra.Accepted && rb.Accepted && authority.Snapshot().Balance == 35U, "serialized concurrent credits");
  Require(authority.Apply(0U, a).Accepted && authority.Apply(1U, b).Accepted &&
      authority.Snapshot().Balance == 35U, "duplicate/retransmit has no second credit");
  const auto decoded = Wire::DecodeReply(Wire::Encode(authority.Apply(0U, a)));
  Require(decoded && decoded->Wallet == authority.Snapshot() && decoded->Sequence == a.Sequence,
      "duplicate returns current committed projection and original transaction identity");
  auto altered = a; altered.Amount = 50U;
  Require(!authority.Apply(0U, altered).Accepted && authority.Snapshot().Balance == 35U,
      "same sequence cannot be reused with another amount");
  auto early = Next(authority.Snapshot(), 0U, Op::Credit, 5U); ++early.Sequence;
  Require(!authority.Apply(0U, early).Accepted, "sequence gaps cannot execute");
  const auto truncated = Wire::Encode(a);
  Require(!Wire::DecodeRequest(std::span(truncated).first(truncated.size() - 1U)), "truncated request rejected");
  auto badReply = Wire::Encode(ra); badReply[badReply.size() - 9U] = 2U;
  Require(!Wire::DecodeReply(badReply), "noncanonical acceptance byte rejected");
}
void TestContentionAndEpochs() {
  Authority authority;
  authority.Start(20U, 20U, 99U, 11U); authority.Join(1U, 22U);
  const auto initial = authority.Snapshot();
  Reply a, b;
  const auto reserveOne = Next(initial, 0U, Op::Reserve, 20U);
  const auto reserveTwo = Next(initial, 1U, Op::Reserve, 20U);
  std::thread one([&] { a = authority.Apply(0U, reserveOne); });
  std::thread two([&] { b = authority.Apply(1U, reserveTwo); });
  one.join(); two.join();
  Require(a.Accepted != b.Accepted, "exactly one player reserves the shared last money");
  const std::uint8_t winner = a.Accepted ? 0U : 1U, loser = winner ^ 1U;
  Require(authority.Snapshot().Available(loser) == 0U && authority.Snapshot().Balance == 20U,
      "reservation protects native affordability without speculative HUD debit");
  const auto commit = Next(authority.Snapshot(), winner, Op::Commit, 20U);
  Require(authority.Apply(winner, commit).Accepted && authority.Apply(winner, commit).Accepted &&
      authority.Snapshot().Balance == 0U, "spend is committed once");
  const auto old = Next(authority.Snapshot(), loser, Op::Credit, 10U);
  authority.Leave(loser); authority.Join(loser, 33U);
  Require(!authority.Apply(loser, old).Accepted, "departed/rejoined player generation rejects old request");
  authority.Start(21U, 7U, 200U, 11U);
  Require(!authority.Apply(winner, commit).Accepted && authority.Snapshot().Balance == 7U,
      "host save/load reset rejects every old epoch without treating restored balance as income");
  authority.Join(1U, 22U);
  Require(authority.Apply(1U, Next(authority.Snapshot(), 1U, Op::Reserve, 7U)).Accepted, "rejoin can reserve");
  authority.Leave(1U);
  Require(authority.Snapshot().Reserved[1] == 0U && authority.Snapshot().Balance == 7U,
      "departure cancels reservation without donating or refunding committed income");
}
void TestCapsAndPersistentRewards() {
  Require(Cap(0U) == 99U && Cap(1U << 12U) == 200U && Cap(2U << 12U) == 500U &&
      Cap(3U << 12U) == 500U, "verified normal native wallet table");
  Authority authority; authority.Start(30U, 95U, 99U, 11U); authority.Join(1U, 22U);
  Require(authority.Apply(0U, Next(authority.Snapshot(), 0U, Op::Credit, 20U)).Accepted &&
      authority.Snapshot().Balance == 99U, "credit caps once at native capacity");
  Require(authority.Apply(1U, Next(authority.Snapshot(), 1U, Op::Upgrade, 200U)).Accepted &&
      authority.Apply(0U, Next(authority.Snapshot(), 0U, Op::Credit, 200U)).Accepted &&
      authority.Snapshot().Balance == 200U, "higher wallet upgrade is shared without overflowing");
  Require(authority.Apply(0U, Next(authority.Snapshot(), 0U, Op::Upgrade, 500U)).Accepted &&
      authority.Apply(1U, Next(authority.Snapshot(), 1U, Op::Upgrade, 99U)).Accepted &&
      authority.Snapshot().Capacity == 500U, "old copied upgrade cannot lower shared capacity");
  const std::uint64_t chest = (std::uint64_t(1U) << 32U) | (0x55U << 8U) | 3U;
  authority.RememberReward(chest);
  const auto before = authority.Snapshot().Balance;
  Require(authority.Apply(1U, Next(authority.Snapshot(), 1U, Op::Credit, 20U, chest)).Accepted &&
      authority.Snapshot().Balance == before, "previously saved/copied persistent chest is not fresh income");
  const auto pickup = (std::uint64_t(2U) << 32U) | (0x55U << 8U) | 4U;
  Require(authority.Apply(0U, Next(authority.Snapshot(), 0U, Op::Credit, 5U, pickup)).Accepted &&
      authority.Apply(1U, Next(authority.Snapshot(), 1U, Op::Credit, 5U, pickup)).Accepted &&
      authority.Snapshot().Balance == before + 5U, "same already-shared persistent pickup is credited once across worlds");
}
void TestNativeConsumers() {
  Authority authority; authority.Start(40U, 20U, 99U, 11U); authority.Join(1U, 22U);
  State state = authority.Snapshot();
  Memory memory;
  memory.Words[kRupees] = 80U; memory.Words[kAccumulator] = 10U;
  Require(Project(memory, state) && memory.Words[kRupees] == 20U && memory.Words[kAccumulator] == 0U &&
      authority.Snapshot().Balance == 20U, "queued native/copy balance is projection, never income");
  NativeEvents host, guest;
  const auto transact = [&](std::uint8_t player) {
    return [&, player](Op operation, std::uint16_t amount, std::uint64_t reward) {
      const auto request = Next(state, player, operation, amount, reward);
      const auto reply = authority.Apply(player, request);
      state = reply.Wallet; return TransactionOutcome(request, player, reply.Accepted);
    };
  };
  auto one = transact(0U), two = transact(1U);
  oot3d::recomp::a32::GuestState h{}, g{};
  h.r[0] = 20U; g.r[0] = 20U;
  Require(host.Observe(0x001CD160U, h, memory, state, 0U, one) &&
      guest.Observe(0x001CD160U, g, memory, state, 1U, two), "native minigame affordability guarded");
  Require(h.r[0] >= 20U && g.r[0] < 20U, "loser takes native insufficient-money branch before reward");
  h.r[0] = static_cast<std::uint32_t>(-20);
  Require(host.Observe(kChangeBy, h, memory, state, 0U, one) && state.Balance == 0U && h.r[0] == 0U,
      "native debit consumes reservation and cannot animate/echo twice");
  authority.Start(41U, 50U, 99U, 11U); authority.Join(1U, 22U); state = authority.Snapshot(); host.Reset(); guest.Reset();
  constexpr auto item = 0x08020000U;
  memory.Words[item + 0x1DCU] = 20U;
  h.r[1] = item;
  Require(host.Observe(kShopChecks[0], h, memory, state, 0U, one), "reserve before native can-buy callback");
  h.r[0] = 3U;
  Require(host.Observe(kShopResults[0], h, memory, state, 0U, one) && state.Balance == 50U && state.Reserved[0] == 0U,
      "native bottle/stock refusal cancels rather than spends");
  h.r[1] = item; host.Observe(kShopChecks[0], h, memory, state, 0U, one);
  h.r[0] = 1U;
  Require(host.Observe(kShopResults[0], h, memory, state, 0U, one) && state.Balance == 30U,
      "native shop success pays before its reward side effects");
  h.r[14] = 0x00113734U;
  h.r[0] = static_cast<std::uint32_t>(-20);
  Require(host.Observe(kChangeBy, h, memory, state, 0U, one) && state.Balance == 30U,
      "later native shop callback does not charge prepaid price twice");
  h.r[1] = item; host.Observe(kShopChecks[0], h, memory, state, 0U, one);
  h.r[0] = 0U; host.Observe(kShopResults[0], h, memory, state, 0U, one);
  h.r[14] = 0x00114C58U; h.r[0] = 30U; // native 50-prize minus 20-price
  Require(host.Observe(kChangeBy, h, memory, state, 0U, one) && state.Balance == 60U,
      "gambling shop separates genuine prize from already-paid price");
  constexpr std::uint32_t play = 0x08000000U, actor = 0x08030000U, stack = 0x08100000U;
  memory.Words[0x005043E0U] = play; memory.Words[play + 0x104U] = 0x55U;
  memory.Words[actor] = 0x15U; memory.Words[actor + 0x13CU] = 0x0022B71CU;
  memory.Words[actor + 0x1A8U] = 4U; memory.Words[stack + 0x5CU] = 0x0022BA0CU;
  memory.Words[stack + 0x40U] = actor; h.r[13] = stack; h.r[4] = 0x85U; h.r[0] = 42U;
  memory.Words[kAccumulator] = 37U; // queued animation is not a new 42-rupee earning
  Require(host.Observe(0x00377760U, h, memory, state, 0U, one) && state.Balance == 65U,
      "verified native collectible identifies only its new item award, not queued animation");
  g.r[13] = stack; g.r[4] = 0x85U; g.r[0] = 5U;
  Require(guest.Observe(0x00377760U, g, memory, state, 1U, two) && state.Balance == 65U,
      "second-world persistent reward has no duplicate currency but preserves native noncurrency path");
  h.r[0] = 5U; h.r[14] = 0U;
  Require(host.Observe(kChangeBy, h, memory, state, 0U, one) && state.Balance == 70U,
      "transient genuine earning does not borrow stale persistent interaction identity");
}
void TestReceiptResumeAndUnrelatedCharges() {
  Authority authority; authority.Start(60U, 80U, 99U, 11U); authority.Join(1U, 22U);
  State state = authority.Snapshot(); Memory memory; NativeEvents native;
  const auto transact = [&](Op operation, std::uint16_t amount, std::uint64_t identity) {
    const auto request = Next(state, 0U, operation, amount, identity);
    const auto reply = authority.Apply(0U, request);
    state = reply.Wallet; return TransactionOutcome(request, 0U, reply.Accepted);
  };
  constexpr std::uint32_t item = 0x08020000U;
  memory.Words[item + 0x1DCU] = 20U;
  oot3d::recomp::a32::GuestState guest{}; guest.r[1] = item;
  native.Observe(kShopChecks[0], guest, memory, state, 0U, transact);
  guest.r[0] = 0U; native.Observe(kShopResults[0], guest, memory, state, 0U, transact);
  const Receipt saved = native.SavedReceipt();
  Require(NativeEvents::ValidReceipt(saved) && authority.Paid(saved) && state.Balance == 60U,
      "saved receipt carries native source and committed epoch/player/sequence identity");
  guest.r[14] = 0x00206850U; guest.r[0] = static_cast<std::uint32_t>(-30);
  Require(native.Observe(kChangeBy, guest, memory, state, 0U, transact) && state.Balance == 30U &&
      native.SavedReceipt() == saved, "unrelated native minigame charge cannot consume prepaid shop receipt");
  native.Reset(); native.RestoreReceipt(saved);
  guest.r[14] = 0x0016CE44U; guest.r[0] = static_cast<std::uint32_t>(-20);
  Require(native.Observe(kChangeBy, guest, memory, state, 0U, transact) && state.Balance == 30U &&
      native.SavedReceipt() == Receipt{}, "matching delayed native charge after peer-local resume is not spent twice");
  authority.Start(61U, 60U, 99U, 11U); state = authority.Snapshot();
  const auto reseeded = authority.AdoptSeedReceipt(saved); state = authority.Snapshot();
  native.RestoreReceipt(reseeded); guest.r[0] = static_cast<std::uint32_t>(-20);
  Require(reseeded.Epoch == 61U && authority.Paid(reseeded) && !authority.Paid(saved) &&
      native.Observe(kChangeBy, guest, memory, state, 0U, transact) && state.Balance == 60U,
      "explicit host reset seeds already-debited balance and reconciles only saved native continuation");
  NativeEvents standalone; standalone.RestoreReceipt(saved);
  guest.r[14] = 0x00206850U; guest.r[0] = static_cast<std::uint32_t>(-30);
  standalone.ApplyStandalone(kChangeBy, guest, memory);
  Require(static_cast<std::int16_t>(guest.r[0]) == -30 && standalone.HasPrepaid(), "standalone unrelated charge remains native");
  guest.r[14] = 0x00113734U; guest.r[0] = static_cast<std::uint32_t>(-20);
  standalone.ApplyStandalone(kChangeBy, guest, memory);
  Require(guest.r[0] == 0U && !standalone.HasPrepaid(), "standalone saved native purchase is not charged twice");
  constexpr std::uint32_t merchant = 0x08030000U, info = 0x005223E0U;
  memory.Words[merchant + 0x208U] = info; memory.Words[info] = 20U;
  guest.r[0] = merchant;
  Require(native.Observe(0x001619CCU, guest, memory, state, 0U, transact), "En_Dns reserve before verified can-buy dispatch");
  guest.r[0] = 2U;
  Require(native.Observe(0x001619D0U, guest, memory, state, 0U, transact) && state.Balance == 40U,
      "En_Dns 2/4 success ABI pays before native item offer");
  guest.r[14] = 0x00100498U; guest.r[0] = static_cast<std::uint32_t>(-20);
  Require(native.Observe(kChangeBy, guest, memory, state, 0U, transact) && state.Balance == 40U,
      "merchant's verified tail-call charge consumes only its matching paid receipt");
}
void TestResetFence() {
  Authority authority; authority.Start(70U, 50U, 99U, 11U); authority.Join(1U, 22U);
  const auto reserve = Next(authority.Snapshot(), 1U, Op::Reserve, 20U);
  Require(authority.Apply(1U, reserve).Accepted, "old native charge authorized before reset");
  authority.BeginReset();
  Require(authority.HasReservations() && !authority.Apply(0U,
      Next(authority.Snapshot(), 0U, Op::Reserve, 10U)).Accepted, "reset fence admits no new purchase while old native charge drains");
  Require(authority.Apply(1U, Next(authority.Snapshot(), 1U, Op::Commit, 20U)).Accepted &&
      !authority.HasReservations(), "already-authorized native spend still commits during reset fence");
  authority.Start(71U, 7U, 99U, 11U);
  Require(!authority.Apply(1U, reserve).Accepted && authority.Apply(0U,
      Next(authority.Snapshot(), 0U, Op::Reserve, 7U)).Accepted, "new epoch resumes price checks and rejects old reservation");
}
void TestNativeCompletionAndConnection() {
  Authority authority; authority.Start(80U, 100U, 200U, 11U); authority.Join(1U, 22U);
  State state = authority.Snapshot(); Memory memory; NativeEvents native;
  const auto transact = [&](Op op, std::uint16_t amount, std::uint64_t identity) {
    const auto request = Next(state, 0U, op, amount, identity);
    const auto reply = authority.Apply(0U, request);
    state = reply.Wallet; return TransactionOutcome(request, 0U, reply.Accepted);
  };
  oot3d::recomp::a32::GuestState guest{}; guest.r[0] = 100U;
  Require(native.Observe(0x00161020U, guest, memory, state, 0U, transact) && !native.CaptureSafe(),
      "native affordability reserves money before a possibly asynchronous bottle query");
  for (unsigned frame = 0U; frame < 4U; ++frame)
    native.Observe(kInterfaceUpdate, guest, memory, state, 0U, transact);
  Require(state.Reserved[0] == 100U && state.Available(1U) == 0U,
      "native resource waits and frame boundaries cannot release an approved price");
  Require(native.ShouldObserve(0x00161068U) &&
      native.Observe(0x00161068U, guest, memory, state, 0U, transact) && native.CaptureSafe() &&
      state.Reserved[0] == 0U && state.Balance == 100U, "actual native bottle-refusal return cancels unused reservation");
  guest.r[0] = 100U; guest.r[1] = 100U;
  native.Observe(0x001041C4U, guest, memory, state, 0U, transact);
  Require(state.Reserved[0] == 0U && native.CaptureSafe(), "read-only shop previews do not reserve/spend currency");
  const auto final = authority.Close();
  Require(final.Balance == 100U && authority.Snapshot().Epoch == 0U &&
      !authority.ApplyLocal(0U, 11U, Op::Credit, 5U, 0U).Accepted, "closure invalidates the actual shared authority, not just its owner pointer");
  authority.Start(81U, 20U, 99U, 11U); authority.Join(1U, 22U); authority.Leave(1U); authority.Join(1U, 33U);
  auto forged = Next(authority.Snapshot(), 1U, Op::Credit, 5U); forged.Connection = 22U;
  Require(!authority.Apply(1U, forged).Accepted && !authority.ApplyLocal(1U, 22U, Op::Credit, 5U, 0U).Accepted,
      "an old transport connection cannot borrow a reused player's current generation");
  const auto stale = Next(authority.Snapshot(), 0U, Op::Credit, 5U);
  authority.Start(82U, 7U, 99U, 11U);
  const auto rejected = authority.Apply(0U, stale);
  const auto decoded = Wire::DecodeReply(Wire::Encode(rejected));
  Require(decoded && decoded->RequestEpoch == stale.Epoch && decoded->Wallet.Epoch == 82U && !decoded->Accepted,
      "old-epoch rejection remains correlated even with a newer wallet projection");
  Require(authority.ApplyLocal(0U, 11U, Op::Credit, 5U, 0U).Accepted && authority.Snapshot().Balance == 12U,
      "a synchronous genuine native credit linearizes in the actual current epoch");
  authority.Start(83U, 80U, 99U, 11U); state = authority.Snapshot(); native.Reset();
  constexpr std::uint32_t item = 0x08020000U;
  memory.Words[item + 0x1DCU] = 20U;
  const auto cutting = [&](Op op, std::uint16_t amount, std::uint64_t identity) {
    const auto request = Next(state, 0U, op, amount, identity);
    const auto reply = authority.Apply(0U, request);
    if (op == Op::Commit && reply.Accepted) authority.Start(84U, 7U, 99U, 11U);
    state = authority.Snapshot(); return TransactionOutcome(request, 0U, reply.Accepted);
  };
  guest.r[1] = item; native.Observe(kShopChecks[0], guest, memory, state, 0U, cutting);
  guest.r[0] = 1U; native.Observe(kShopResults[0], guest, memory, state, 0U, cutting);
  Require(native.SavedReceipt().Epoch == 83U && native.SavedReceipt().Sequence != 0U && state.Epoch == 84U,
      "paid receipt uses the actual accepted transaction, never a later snapshot's reset sequence");
}
} // namespace
int main() {
  TestCodecAndExactlyOnce(); TestContentionAndEpochs(); TestCapsAndPersistentRewards(); TestNativeConsumers();
  TestReceiptResumeAndUnrelatedCharges();
  TestResetFence();
  TestNativeCompletionAndConnection();
  std::puts("oot3d_lan_wallet_tests: ok");
}
