#pragma once

#include "oot3d_lan_wallet.h"
#include "recomp/a32_runtime.h"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace Oot3dNativeGame::LanWallet {

// EUR instructions verified in canonical-eur-analysis.elf. Each site is the
// CMP AFTER the signed native money load and price calculation. Changing the
// money operand here leaves the title's own failure branch, messages, bottle,
// stock and minigame checks intact. It never grants an item then rejects its
// payment. Immediate shops are guarded around their native can-buy callback;
// delayed offer/entry charges are committed before their native reward offer.
struct PriceCheck {
  std::uint32_t Pc;
  std::uint8_t Money, Price; // Price == 0xFF: immediate Amount
  std::uint16_t Amount;
  bool Deferred;
};
inline constexpr std::array<PriceCheck, 27> kPriceChecks{{
    {0x00103238U, 0U, 1U, 0U, false}, {0x001041C4U, 0U, 1U, 0U, false},
    {0x00111A10U, 0U, 0xFFU, 10U, false}, {0x001141C8U, 0U, 1U, 0U, false},
    {0x001495B0U, 1U, 0U, 0U, false}, {0x0014EE98U, 0U, 1U, 0U, true},
    {0x00161020U, 0U, 0xFFU, 100U, false}, {0x0016C998U, 0U, 0xFFU, 200U, true},
    {0x0016D390U, 2U, 0U, 0U, false}, {0x001714D4U, 0U, 0xFFU, 50U, true},
    {0x00171500U, 0U, 0xFFU, 10U, true}, {0x00171574U, 0U, 0xFFU, 50U, true},
    {0x001865ECU, 0U, 0xFFU, 10U, false}, {0x00195A30U, 0U, 0xFFU, 50U, true},
    {0x001CD160U, 0U, 0xFFU, 20U, false}, {0x00206838U, 0U, 0xFFU, 30U, false},
    {0x00206FE4U, 0U, 0xFFU, 10U, false}, {0x00239818U, 0U, 0xFFU, 20U, false},
    {0x00274530U, 0U, 0xFFU, 10U, false}, {0x003C2BD8U, 0U, 0xFFU, 20U, false},
    {0x003C2F78U, 0U, 0xFFU, 10U, false}, {0x003CD364U, 0U, 0xFFU, 30U, false},
    {0x003CD40CU, 0U, 0xFFU, 10U, false}, {0x003CD5ACU, 0U, 6U, 0U, false},
    {0x003CEB60U, 0U, 1U, 0U, false}, {0x003F94FCU, 0U, 0xFFU, 200U, false},
    {0x001C3708U, 0U, 0xFFU, 20U, false},
}};
inline constexpr std::array<std::uint32_t, 5> kShopChecks{
    0x0016CD90U, 0x00190DC0U, 0x00190F9CU, 0x00191354U, 0x00191390U};
inline constexpr std::array<std::uint32_t, 5> kShopResults{
    0x0016CD94U, 0x00190DC4U, 0x00190FA0U, 0x00191358U, 0x00191394U};
// Verified AL native workflow returns. A frame boundary is NOT a failed
// purchase: reservations survive native resource waits and are cancelled
// only when the price owner actually returns without consuming them.
inline constexpr std::array<std::array<std::uint32_t, 2>, 34> kPriceReturns{{
    {0x0011174CU, 0x00111A10U},
    {0x0016103CU, 0x00161020U},
    {0x00161068U, 0x00161020U},
    {0x0016D374U, 0x0016D390U},
    {0x0016D3F0U, 0x0016D390U},
    {0x0016D448U, 0x0016D390U},
    {0x0018663CU, 0x001865ECU},
    {0x00186674U, 0x001865ECU},
    {0x001C3574U, 0x001C3708U},
    {0x001C3664U, 0x001C3708U},
    {0x001C3904U, 0x001C3708U},
    {0x001C3D7CU, 0x001C3708U},
    {0x001C3FA0U, 0x001C3708U},
    {0x001C3FD0U, 0x001C3708U},
    {0x001C4038U, 0x001C3708U},
    {0x001C4054U, 0x001C3708U},
    {0x001CD1BCU, 0x001CD160U},
    {0x0020682CU, 0x00206838U},
    {0x002068A4U, 0x00206838U},
    {0x002068ECU, 0x00206838U},
    {0x0020690CU, 0x00206838U},
    {0x00206FD8U, 0x00206FE4U},
    {0x00207030U, 0x00206FE4U},
    {0x00207054U, 0x00206FE4U},
    {0x0023989CU, 0x00239818U},
    {0x002398A8U, 0x00239818U},
    {0x0027456CU, 0x00274530U},
    {0x003C2CA0U, 0x003C2BD8U},
    {0x003C2F6CU, 0x003C2F78U},
    {0x003C2FB4U, 0x003C2F78U},
    {0x003CD35CU, 0x003CD364U},
    {0x003CD35CU, 0x003CD40CU},
    {0x003CD5A0U, 0x003CD5ACU},
    {0x003F9564U, 0x003F94FCU},
}};
inline constexpr std::size_t kPriceReturnPcCount = [] {
  std::size_t count = 0U;
  std::uint32_t previous = 0U;
  for (const auto &site : kPriceReturns) if (site[0] != previous) { ++count; previous = site[0]; }
  return count;
}();
inline constexpr std::array<std::uint32_t, 5> kReadOnlyCanBuy{
    0x00103238U, 0x001041C4U, 0x001141C8U, 0x001495B0U, 0x003CEB60U};
inline constexpr auto kHookPcs = [] {
  std::array<std::uint32_t, 43U + kPriceReturnPcCount> pcs{};
  std::size_t index = 0U;
  for (auto pc : {kChangeBy, kInterfaceUpdate, 0x00377760U, 0x0042ED80U, 0x001619CCU, 0x001619D0U}) pcs[index++] = pc;
  for (const auto &check : kPriceChecks) pcs[index++] = check.Pc;
  for (auto pc : kShopChecks) pcs[index++] = pc;
  for (auto pc : kShopResults) pcs[index++] = pc;
  std::uint32_t previous = 0U;
  for (const auto &site : kPriceReturns) if (site[0] != previous) { pcs[index++] = site[0]; previous = site[0]; }
  std::sort(pcs.begin(), pcs.end());
  return pcs;
}();
inline std::vector<std::uint32_t> HookPcs() { return {kHookPcs.begin(), kHookPcs.end()}; }
inline bool HookPc(std::uint32_t pc) { return std::binary_search(kHookPcs.begin(), kHookPcs.end(), pc); }

// Persistent currency rewards use the same verified identities as the shared
// progress consumers: En_Box params&31 and En_Item00 collectibleFlag (1..31).
// No identity is assigned to cosmetic ghosts or unflagged world drops.
template <typename Memory> std::uint64_t RewardIdentity(Memory &memory, const oot3d::recomp::a32::GuestState &state) {
  std::uint32_t play = 0U, player = 0U;
  std::uint16_t scene = 0U;
  if (!memory.Read32(0x005043E0U, &play) || play == 0U || !memory.Read16(play + 0x104U, &scene)) return 0U;
  const auto actorKey = [&](std::uint32_t actor) -> std::uint64_t {
    if (actor < 0x00100000U || actor > 0x3FFFFD00U || (actor & 3U) != 0U) return 0U;
    std::uint16_t id = 0U, flag = 0U;
    std::uint32_t update = 0U;
    if (!memory.Read16(actor, &id) || !memory.Read32(actor + 0x13CU, &update) || update == 0U) return 0U;
    if (id == 0x000AU && memory.Read16(actor + 0x1CU, &flag))
      return (std::uint64_t(1U) << 32U) | (std::uint64_t(scene) << 8U) | (flag & 31U);
    if (id == 0x0015U && memory.Read16(actor + 0x1A8U, &flag) && flag != 0U && flag < 32U)
      return (std::uint64_t(2U) << 32U) | (std::uint64_t(scene) << 8U) | flag;
    return 0U;
  };
  // Item_Give's verified prologue saves r0/r1/r4..r11/lr, then subtracts
  // 0x34. En_Item00_Update keeps its actor in r5 (saved at sp+0x40).
  std::uint32_t caller = 0U, actor = 0U;
  if (!memory.Read32(state.r[13] + 0x5CU, &caller)) return 0U;
  for (auto source : {0x0022B9F4U, 0x0022BA0CU, 0x0022BA24U, 0x0022BA3CU, 0x0022BA54U})
    if (caller == source && memory.Read32(state.r[13] + 0x40U, &actor)) return actorKey(actor);
  // Player's native get-item routine grants chest rupees here. Other sources
  // (minigames, random drops) do not borrow a stale interaction identity.
  if (caller == 0x00354ABCU && memory.Read32(play + 0x20ACU, &player) && player != 0U) {
    for (auto offset : {0x1740U, 0x16F8U, 0x172CU}) {
      if (memory.Read32(player + offset, &actor)) if (auto key = actorKey(actor)) return key;
    }
  }
  return 0U;
}

class NativeEvents final {
public:
  void Reset() noexcept { CancelTransient(); mPrepaid = {}; }
  Receipt SavedReceipt() const noexcept { return mPrepaid; }
  void RestoreReceipt(const Receipt &receipt) noexcept { Reset(); mPrepaid = receipt; }
  bool HasPrepaid() const noexcept { return mPrepaid.Amount != 0U; }
  bool CaptureSafe() const noexcept { return !mShop && mReserved == 0U; }
  void CancelTransient() noexcept { mShop = false; mShopReserved = false; mReserved = 0U; mReservationSource = 0U; }
  bool ShouldObserve(std::uint32_t pc) const noexcept {
    auto site = std::lower_bound(kPriceReturns.begin(), kPriceReturns.end(), pc,
        [](const auto &entry, auto value) { return entry[0] < value; });
    if (site == kPriceReturns.end() || (*site)[0] != pc) return true;
    if (mShop || mReserved == 0U) return false;
    for (; site != kPriceReturns.end() && (*site)[0] == pc; ++site)
      if ((*site)[1] == mReservationSource) return true;
    return false;
  }
  static bool PrepaidSource(std::uint32_t pc) noexcept {
    if (pc == 0x001619D0U) return true;
    for (auto site : kShopResults) if (site == pc) return true;
    for (const auto &check : kPriceChecks) if (check.Pc == pc && check.Deferred) return true;
    return false;
  }
  static bool ValidReceipt(const Receipt &receipt) noexcept {
    return receipt.Amount == 0U ? receipt == Receipt{} :
        receipt.Amount <= 500U && receipt.Player < 4U && receipt.Epoch != 0U && receipt.Generation != 0U &&
        receipt.Sequence != 0U && PrepaidSource(receipt.Source);
  }
  static bool MatchesCharge(std::uint32_t source, std::uint32_t nativeReturn) noexcept {
    switch (source) {
    case 0x001619D0U: return nativeReturn == 0x00100498U; // En_Dns table's tail-call charge
    case 0x0014EE98U: return nativeReturn == 0x0014EDACU;
    case 0x0016C998U: return nativeReturn == 0x0016C920U;
    case 0x00195A30U: return nativeReturn == 0x001345C8U;
    case 0x001714D4U:
    case 0x00171574U: return nativeReturn == 0x001C02B8U;
    case 0x00171500U: return nativeReturn == 0x00171484U || nativeReturn == 0x00171610U;
    default: break;
    }
    bool shop = false;
    for (auto site : kShopResults) shop = shop || source == site;
    if (!shop) return false;
    // Native ShopItem give/charge thunks either BL Rupees_ChangeBy or
    // tail-call it with the keeper's indirect-callback return still in lr.
    for (auto pc : {0x00113734U, 0x00113764U, 0x00114C58U, 0x00114C6CU, 0x001167CCU,
                    0x0012E0ECU, 0x00130CA0U, 0x003C41A8U, 0x003CE918U,
                    0x0016CE44U, 0x00190E34U, 0x0019104CU, 0x001913FCU,
                    0x0016D24CU, 0x00185484U}) if (nativeReturn == pc) return true;
    return false;
  }
  template <typename Memory>
  void ApplyStandalone(std::uint32_t pc, oot3d::recomp::a32::GuestState &state, Memory &memory) noexcept {
    if (pc == 0x00377760U && state.r[4] >= 0x84U && state.r[4] <= 0x89U) {
      std::uint16_t queued = 0U;
      if (memory.Read16(kAccumulator, &queued))
        state.r[0] = static_cast<std::uint16_t>(queued + kRupeeItems[state.r[4] - 0x84U]);
      return;
    }
    if (pc != kChangeBy || !HasPrepaid() || !MatchesCharge(mPrepaid.Source, state.r[14])) return;
    const auto delta = static_cast<std::int16_t>(state.r[0]);
    if (delta < 0 || (delta > 0 && state.r[14] == 0x00114C58U)) {
      state.r[0] = static_cast<std::uint32_t>(static_cast<int>(delta) + mPrepaid.Amount);
      mPrepaid = {};
    }
  }
  template <typename Memory, typename Transact>
  bool Observe(std::uint32_t pc, oot3d::recomp::a32::GuestState &state, Memory &memory,
               const State &wallet, std::uint8_t player, Transact &&transact) {
    for (const auto &site : kPriceReturns) if (site[0] == pc && !mShop && mReserved != 0U &&
        site[1] == mReservationSource) {
      if (!transact(Op::Cancel, 0U, 0U)) return false;
      mReserved = 0U; mReservationSource = 0U;
      return true;
    }
    if (pc == 0x001619CCU) {
      std::uint32_t info = 0U;
      std::uint16_t price = 0U;
      if (!memory.Read32(state.r[0] + 0x208U, &info) || !memory.Read16(info, &price)) return false;
      mShop = true;
      mShopReserved = price == 0U || transact(Op::Reserve, price, 0U);
      mReserved = mShopReserved ? price : 0U;
      return true;
    }
    if (pc == 0x001619D0U && mShop) {
      // En_Dns's verified table ABI: 2/4 accept, 0/1/3 refuse. This common
      // return precedes its message, item offer and delayed table charge.
      const bool nativeAccept = state.r[0] == 2U || state.r[0] == 4U;
      const auto payment = nativeAccept && mShopReserved && mReserved != 0U ?
          transact(Op::Commit, mReserved, pc) : TransactionResult{};
      if (nativeAccept && (!mShopReserved || (mReserved != 0U && !payment))) {
        state.r[0] = 0U;
      } else if (nativeAccept) {
        mPrepaid = payment.Payment;
      } else if (mReserved != 0U && !transact(Op::Cancel, 0U, 0U)) return false;
      mReserved = 0U;
      mShop = false;
      mShopReserved = false;
      return true;
    }
    for (auto site : kShopChecks) if (pc == site) {
      std::uint16_t price = 0U;
      if (!memory.Read16(state.r[1] + 0x1DCU, &price)) return false;
      mShop = true;
      mShopReserved = price == 0U || transact(Op::Reserve, price, 0U);
      mReserved = mShopReserved ? price : 0U;
      // The can-buy callback sees the exact authority-available amount, but
      // only in its native comparison operand below; HUD memory stays committed.
      return true;
    }
    for (auto site : kShopResults) if (pc == site) {
      if (mShop) {
        const bool nativeAccept = state.r[0] <= 1U;
        const auto payment = nativeAccept && mShopReserved && mReserved != 0U ?
            transact(Op::Commit, mReserved, pc) : TransactionResult{};
        if (nativeAccept && (!mShopReserved || (mReserved != 0U && !payment))) {
          state.r[0] = 4U; // native "not enough rupees" result, before reward offer
        } else if (nativeAccept) {
          mPrepaid = payment.Payment;
        } else if (mReserved != 0U) {
          if (!transact(Op::Cancel, 0U, 0U)) return false;
        }
        mShop = false;
        mShopReserved = false;
        mReserved = 0U;
      }
      return true;
    }
    for (const auto &check : kPriceChecks) if (check.Pc == pc) {
      const auto amount = check.Price == 0xFFU ? check.Amount : static_cast<std::uint16_t>(state.r[check.Price]);
      if (mShop) {
        state.r[check.Money] = mShopReserved ? wallet.Available(player) : 0U;
        return true;
      }
      if (std::find(kReadOnlyCanBuy.begin(), kReadOnlyCanBuy.end(), pc) != kReadOnlyCanBuy.end()) {
        state.r[check.Money] = wallet.Available(player);
        return true;
      }
      const bool accepted = amount == 0U || transact(Op::Reserve, amount, 0U);
      state.r[check.Money] = accepted ? wallet.Available(player) : 0U;
      mReserved = accepted ? amount : 0U;
      mReservationSource = mReserved != 0U ? pc : 0U;
      if (accepted && check.Deferred && amount != 0U) {
        const auto payment = transact(Op::Commit, amount, pc);
        if (!payment) return false;
        mPrepaid = payment.Payment;
        mReserved = 0U;
        mReservationSource = 0U;
      }
      return true;
    }
    if (pc == kChangeBy || pc == 0x00377760U) {
      if (pc == 0x00377760U && (state.r[4] < 0x84U || state.r[4] > 0x89U)) return false;
      // This store's r0 is amount PLUS the old animation queue, not income.
      // Item_Give's verified item id/table identifies only the new award.
      const auto delta = pc == 0x00377760U ? static_cast<std::int16_t>(kRupeeItems[state.r[4] - 0x84U]) :
          static_cast<std::int16_t>(state.r[0]);
      if (delta > 0) {
        const bool gamblingPayment = pc == kChangeBy && state.r[14] == 0x00114C58U &&
            MatchesCharge(mPrepaid.Source, state.r[14]);
        const auto credit = static_cast<std::uint16_t>(delta + (gamblingPayment ? mPrepaid.Amount : 0U));
        if (!transact(Op::Credit, credit, pc == 0x00377760U ? RewardIdentity(memory, state) : 0U)) return false;
        if (gamblingPayment) mPrepaid = {};
      } else if (delta < 0) {
        auto debit = static_cast<std::uint16_t>(-static_cast<int>(delta));
        // These unconditional native dialogue fees have no reward/second
        // price branch and clamp at zero in the original wallet workflow.
        if ((!HasPrepaid() || !MatchesCharge(mPrepaid.Source, state.r[14])) &&
            (state.r[14] == 0x00171484U || state.r[14] == 0x00171610U))
          debit = std::min(debit, wallet.Available(player));
        if (HasPrepaid() && MatchesCharge(mPrepaid.Source, state.r[14])) {
          // Gambling shop's native callback queues prize-minus-price. The
          // already-committed price is not spent twice; only its prize remains.
          if (mPrepaid.Amount > debit && !transact(Op::Credit, mPrepaid.Amount - debit, 0U)) return false;
          if (debit > mPrepaid.Amount && (!transact(Op::Reserve, debit - mPrepaid.Amount, 0U) ||
              !transact(Op::Commit, debit - mPrepaid.Amount, pc))) return false;
          mPrepaid = {};
        } else if (debit != 0U) {
          if (mReserved != debit && !transact(Op::Reserve, debit, 0U)) return false;
          if (!transact(Op::Commit, debit, pc)) return false;
        }
        mReserved = 0U;
      }
      // Preserve the original leaf function/Item_Give's noncurrency work;
      // suppress only its queued addition/store. Projection retires animation.
      state.r[0] = 0U;
      return true;
    }
    if (pc == 0x0042ED80U) {
      // Native pause-save flushes the queue directly before writing the file.
      // Every queued addition was already committed at its event hook.
      return Project(memory, wallet);
    }
    return true;
  }
private:
  bool mShop = false, mShopReserved = false;
  Receipt mPrepaid;
  std::uint16_t mReserved = 0U;
  std::uint32_t mReservationSource = 0U;
};

} // namespace Oot3dNativeGame::LanWallet
