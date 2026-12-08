#pragma once

// One host-owned economy, not a union of saved counters. Native currency
// entry hooks submit events; HUD animation and authoritative projection never
// create events. A reservation precedes the native affordability branch and
// excludes competing purchasers until committed or cancelled.
#include <algorithm>
#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace Oot3dNativeGame::LanWallet {

inline constexpr std::uint32_t kSaveContext = 0x00587958U;
inline constexpr std::uint32_t kRupees = kSaveContext + 0x48U;
inline constexpr std::uint32_t kAccumulator = kSaveContext + 0x155CU;
inline constexpr std::uint32_t kUpgrades = kSaveContext + 0xB8U;
inline constexpr std::uint32_t kChangeBy = 0x00376A60U;
inline constexpr std::uint32_t kItemGive = 0x00376A78U;
inline constexpr std::uint32_t kInterfaceUpdate = 0x0045ACCCU;
inline constexpr std::array<std::uint16_t, 4> kCaps{99U, 200U, 500U, 500U};
inline constexpr std::array<std::uint16_t, 6> kRupeeItems{1U, 5U, 20U, 50U, 200U, 10U};
constexpr std::uint16_t Cap(std::uint32_t upgrades) noexcept { return kCaps[(upgrades >> 12U) & 3U]; }

enum class Op : std::uint8_t { Credit = 1, Reserve, Commit, Cancel, Upgrade, CheckReceipt, AdoptReceipt };
struct Request {
  std::uint64_t Epoch = 0U;
  std::uint32_t Generation = 0U, Sequence = 0U;
  Op Operation = Op::Credit;
  std::uint16_t Amount = 0U;
  // Zero for transient pickups. Persistent reward identity is scene/flag,
  // never a guest pointer (different worlds have different actor addresses).
  std::uint64_t Reward = 0U;
  std::uint32_t Connection = 0U;
  bool operator==(const Request &) const = default;
};
struct State {
  std::uint64_t Epoch = 0U, Revision = 0U;
  std::uint16_t Balance = 0U, Capacity = 99U;
  std::array<std::uint32_t, 4> Generation{}, Sequence{};
  std::array<std::uint32_t, 4> Connection{};
  std::array<std::uint16_t, 4> Reserved{};
  bool operator==(const State &) const = default;
  std::uint16_t Available(std::uint8_t player) const noexcept {
    unsigned reserved = 0U;
    for (std::size_t i = 0U; i < Reserved.size(); ++i) if (i != player) reserved += Reserved[i];
    return static_cast<std::uint16_t>(Balance > reserved ? Balance - reserved : 0U);
  }
};
struct Reply {
  State Wallet;
  std::uint8_t Player = 0U;
  std::uint32_t Sequence = 0U;
  bool Accepted = false;
  std::uint64_t RequestEpoch = 0U; // zero for unsolicited authority snapshots
};

struct Receipt {
  std::uint64_t Epoch = 0U;
  std::uint32_t Generation = 0U, Sequence = 0U, Source = 0U;
  std::uint16_t Amount = 0U;
  std::uint8_t Player = 0U;
  bool operator==(const Receipt &) const = default;
};
struct TransactionResult {
  bool Accepted = false;
  Receipt Payment;
  explicit operator bool() const noexcept { return Accepted; }
};
inline TransactionResult TransactionOutcome(const Request &request, std::uint8_t player, bool accepted) noexcept {
  TransactionResult result{accepted};
  if (accepted && (request.Operation == Op::Commit || request.Operation == Op::AdoptReceipt))
    result.Payment = {request.Epoch, request.Generation, request.Sequence,
                      static_cast<std::uint32_t>(request.Reward), request.Amount, player};
  return result;
}

class Authority final {
public:
  void Start(std::uint64_t epoch, std::uint16_t nativeBalance, std::uint16_t capacity, std::uint32_t hostConnection) {
    std::lock_guard lock(mMutex);
    mState = {.Epoch = epoch, .Revision = 1U, .Balance = std::min(nativeBalance, capacity), .Capacity = capacity};
    mState.Generation[0] = 1U;
    mState.Connection[0] = hostConnection;
    mGenerations = {};
    mGenerations[0] = 1U;
    mReplies = {};
    mRequests = {};
    mRewards = {};
    for (auto &payments : mPayments) payments.clear();
    mResetting = false;
  }
  State Snapshot() const { std::lock_guard lock(mMutex); return mState; }
  State Close() {
    std::lock_guard lock(mMutex);
    const State final = mState;
    mState.Epoch = 0U;
    mState.Reserved = {};
    mState.Sequence = {};
    mState.Generation = {};
    mState.Connection = {};
    mResetting = true;
    return final;
  }
  void BeginReset() { std::lock_guard lock(mMutex); mResetting = true; }
  bool HasReservations() const {
    std::lock_guard lock(mMutex);
    return std::any_of(mState.Reserved.begin(), mState.Reserved.end(), [](auto amount) { return amount != 0U; });
  }
  void RememberReward(std::uint64_t identity) {
    std::lock_guard lock(mMutex);
    ClaimReward(identity);
  }
  void Join(std::uint8_t player, std::uint32_t connection) {
    if (player >= 4U) return;
    std::lock_guard lock(mMutex);
    if (connection == 0U || (mState.Generation[player] != 0U && mState.Connection[player] == connection)) return;
    if (++mGenerations[player] == 0U) ++mGenerations[player];
    mState.Generation[player] = mGenerations[player];
    mState.Connection[player] = connection;
    mState.Sequence[player] = 0U;
    mState.Reserved[player] = 0U;
    mReplies[player].reset();
    mRequests[player].reset();
    mPayments[player].clear();
    ++mState.Revision;
  }
  void Leave(std::uint8_t player) {
    if (player >= 4U) return;
    std::lock_guard lock(mMutex);
    if (mState.Generation[player] == 0U) return;
    mState.Reserved[player] = 0U;
    mState.Generation[player] = 0U;
    mState.Connection[player] = 0U;
    mState.Sequence[player] = 0U;
    mReplies[player].reset();
    mRequests[player].reset();
    mPayments[player].clear();
    ++mState.Revision;
  }
  bool Paid(const Receipt &receipt) const {
    std::lock_guard lock(mMutex);
    if (receipt.Amount == 0U) return receipt == Receipt{};
    if (receipt.Player >= 4U || receipt.Epoch != mState.Epoch ||
        receipt.Generation != mState.Generation[receipt.Player]) return false;
    const auto &payments = mPayments[receipt.Player];
    const auto found = std::lower_bound(payments.begin(), payments.end(), receipt.Sequence,
        [](const Receipt &payment, std::uint32_t sequence) { return payment.Sequence < sequence; });
    return found != payments.end() && *found == receipt;
  }
  Receipt AdoptSeedReceipt(const Receipt &native) {
    std::lock_guard lock(mMutex);
    // The host's CURRENT native seed already includes this paid purchase.
    // Transfer only its outstanding native callback receipt, never its money.
    Receipt receipt{mState.Epoch, mState.Generation[0], ++mState.Sequence[0], native.Source, native.Amount, 0U};
    mPayments[0].push_back(receipt);
    ++mState.Revision;
    return receipt;
  }
  Reply Apply(std::uint8_t player, const Request &request) {
    std::lock_guard lock(mMutex);
    return ApplyLocked(player, request);
  }
  Reply ApplyLocal(std::uint8_t player, std::uint32_t connection, Op operation,
                   std::uint16_t amount, std::uint64_t identity) {
    std::lock_guard lock(mMutex);
    if (player >= 4U) return {mState, player, 0U, false, mState.Epoch};
    // The in-process native event linearizes here, not at an earlier frame's
    // projection. A concurrent host reset cannot make its genuine credit stale.
    const Request request{mState.Epoch, mState.Generation[player], mState.Sequence[player] + 1U,
                          operation, amount, identity, connection};
    return ApplyLocked(player, request);
  }
private:
  Reply ApplyLocked(std::uint8_t player, const Request &request) {
    Reply reply{mState, player, request.Sequence, false, request.Epoch};
    if (player >= 4U || mState.Epoch == 0U || request.Epoch != mState.Epoch || request.Generation == 0U ||
        request.Generation != mState.Generation[player] || request.Connection != mState.Connection[player]) return reply;
    if (mRequests[player] && *mRequests[player] == request) {
      reply.Accepted = mReplies[player]->Accepted;
      return reply; // current projection, original result; never execute a duplicate
    }
    if (request.Sequence == 0U || request.Sequence != mState.Sequence[player] + 1U) return reply;
    switch (request.Operation) {
    case Op::Credit:
      if (request.Amount != 0U) {
        if (request.Reward == 0U || ClaimReward(request.Reward))
          mState.Balance = static_cast<std::uint16_t>(std::min<unsigned>(mState.Capacity, mState.Balance + request.Amount));
        reply.Accepted = true; // an already-claimed persistent reward is a successful no-op
      }
      break;
    case Op::Reserve:
      if (!mResetting && request.Amount != 0U && request.Amount <= mState.Available(player)) {
        mState.Reserved[player] = request.Amount;
        reply.Accepted = true;
      }
      break;
    case Op::Commit:
      if (request.Amount != 0U && request.Amount == mState.Reserved[player] && request.Amount <= mState.Balance) {
        mState.Balance -= request.Amount;
        mState.Reserved[player] = 0U;
        mPayments[player].push_back({mState.Epoch, request.Generation, request.Sequence,
            static_cast<std::uint32_t>(request.Reward), request.Amount, player});
        reply.Accepted = true;
      }
      break;
    case Op::Cancel:
      mState.Reserved[player] = 0U;
      reply.Accepted = true;
      break;
    case Op::Upgrade:
      if (request.Amount == 99U || request.Amount == 200U || request.Amount == 500U) {
        mState.Capacity = std::max(mState.Capacity, request.Amount);
        reply.Accepted = true;
      }
      break;
    case Op::CheckReceipt: {
      const auto sequence = static_cast<std::uint32_t>(request.Reward >> 32U);
      const auto &payments = mPayments[player];
      const auto found = std::lower_bound(payments.begin(), payments.end(), sequence,
          [](const Receipt &payment, std::uint32_t value) { return payment.Sequence < value; });
      reply.Accepted = found != payments.end() && found->Sequence == sequence &&
          found->Source == static_cast<std::uint32_t>(request.Reward) && found->Amount == request.Amount;
      break;
    }
    case Op::AdoptReceipt:
      if (request.Amount != 0U && request.Amount <= 500U) {
        // A validated, already-paid native continuation crosses a join/reset
        // boundary without adding income or spending the host's seed again.
        mPayments[player].push_back({mState.Epoch, request.Generation, request.Sequence,
            static_cast<std::uint32_t>(request.Reward), request.Amount, player});
        reply.Accepted = true;
      }
      break;
    }
    mState.Sequence[player] = request.Sequence;
    ++mState.Revision;
    reply.Wallet = mState;
    mRequests[player] = request;
    mReplies[player] = reply;
    return reply;
  }
  bool ClaimReward(std::uint64_t identity) noexcept {
    const auto kind = identity >> 32U, scene = (identity & 0xFFFFFFFFU) >> 8U, flag = identity & 0xFFU;
    if (kind < 1U || kind > 2U || scene >= 124U || flag >= 32U) return false;
    auto &bank = mRewards[kind - 1U][scene];
    const bool fresh = (bank & (1U << flag)) == 0U;
    bank |= 1U << flag;
    return fresh;
  }
  mutable std::mutex mMutex;
  State mState;
  std::array<std::uint32_t, 4> mGenerations{};
  std::array<std::optional<Request>, 4> mRequests;
  std::array<std::optional<Reply>, 4> mReplies;
  std::array<std::array<std::uint32_t, 124>, 2> mRewards{};
  std::array<std::vector<Receipt>, 4> mPayments;
  bool mResetting = false;
};

namespace Wire {
template <std::size_t N>
inline void Put(std::array<std::uint8_t, N> &out, std::size_t &at, std::uint64_t value, unsigned bytes) {
  for (unsigned i = 0U; i < bytes; ++i) out[at++] = static_cast<std::uint8_t>(value >> (8U * i));
}
inline std::uint64_t Get(std::span<const std::uint8_t> bytes, std::size_t &at, unsigned count) {
  std::uint64_t value = 0U;
  for (unsigned i = 0U; i < count; ++i) value |= std::uint64_t(bytes[at++]) << (8U * i);
  return value;
}
inline bool Message(std::span<const std::uint8_t> bytes) {
  return bytes.size() >= 4U && bytes[0] == 'L' && bytes[1] == 'W' && bytes[2] == 1U;
}
inline std::array<std::uint8_t, 35> Encode(const Request &request) {
  std::array<std::uint8_t, 35> out{'L', 'W', 1U, 0U};
  std::size_t at = 4U;
  Put(out, at, request.Epoch, 8U); Put(out, at, request.Generation, 4U); Put(out, at, request.Sequence, 4U);
  Put(out, at, static_cast<std::uint8_t>(request.Operation), 1U); Put(out, at, request.Amount, 2U);
  Put(out, at, request.Reward, 8U); Put(out, at, request.Connection, 4U);
  return out;
}
inline std::optional<Request> DecodeRequest(std::span<const std::uint8_t> bytes) {
  if (!Message(bytes) || bytes[3] != 0U || bytes.size() != 35U) return std::nullopt;
  std::size_t at = 4U;
  Request request;
  request.Epoch = Get(bytes, at, 8U); request.Generation = Get(bytes, at, 4U); request.Sequence = Get(bytes, at, 4U);
  const auto op = Get(bytes, at, 1U);
  if (op < 1U || op > 7U) return std::nullopt;
  request.Operation = static_cast<Op>(op); request.Amount = Get(bytes, at, 2U); request.Reward = Get(bytes, at, 8U);
  request.Connection = static_cast<std::uint32_t>(Get(bytes, at, 4U));
  if (request.Amount > 32767U) return std::nullopt;
  return request;
}
inline std::array<std::uint8_t, 94> Encode(const Reply &reply) {
  std::array<std::uint8_t, 94> out{'L', 'W', 1U, 1U};
  std::size_t at = 4U;
  Put(out, at, reply.Wallet.Epoch, 8U); Put(out, at, reply.Wallet.Revision, 8U);
  Put(out, at, reply.Wallet.Balance, 2U); Put(out, at, reply.Wallet.Capacity, 2U);
  for (unsigned i = 0U; i < 4U; ++i) {
    Put(out, at, reply.Wallet.Generation[i], 4U); Put(out, at, reply.Wallet.Sequence[i], 4U);
    Put(out, at, reply.Wallet.Reserved[i], 2U); Put(out, at, reply.Wallet.Connection[i], 4U);
  }
  Put(out, at, reply.Player, 1U); Put(out, at, reply.Sequence, 4U); Put(out, at, reply.Accepted, 1U);
  Put(out, at, reply.RequestEpoch, 8U);
  return out;
}
inline std::optional<Reply> DecodeReply(std::span<const std::uint8_t> bytes) {
  if (!Message(bytes) || bytes[3] != 1U || bytes.size() != 94U) return std::nullopt;
  std::size_t at = 4U;
  Reply reply;
  auto &state = reply.Wallet;
  state.Epoch = Get(bytes, at, 8U); state.Revision = Get(bytes, at, 8U);
  state.Balance = Get(bytes, at, 2U); state.Capacity = Get(bytes, at, 2U);
  unsigned reserved = 0U;
  for (unsigned i = 0U; i < 4U; ++i) {
    state.Generation[i] = Get(bytes, at, 4U); state.Sequence[i] = Get(bytes, at, 4U);
    state.Reserved[i] = Get(bytes, at, 2U); reserved += state.Reserved[i];
    state.Connection[i] = static_cast<std::uint32_t>(Get(bytes, at, 4U));
    if ((state.Generation[i] == 0U) != (state.Connection[i] == 0U) ||
        (state.Generation[i] == 0U && (state.Sequence[i] != 0U || state.Reserved[i] != 0U))) return std::nullopt;
  }
  reply.Player = Get(bytes, at, 1U); reply.Sequence = Get(bytes, at, 4U);
  const auto accepted = Get(bytes, at, 1U);
  reply.RequestEpoch = Get(bytes, at, 8U);
  if ((state.Capacity != 99U && state.Capacity != 200U && state.Capacity != 500U) ||
      state.Balance > state.Capacity || reserved > state.Balance || reply.Player >= 4U || accepted > 1U) return std::nullopt;
  reply.Accepted = accepted != 0U;
  return reply;
}
} // namespace Wire

template <typename Memory> bool Project(Memory &memory, const State &state) {
  // Rupees_ChangeBy(short) queues a signed halfword. Interface_Update moves
  // that queue into the saved halfword (1/10 per frame), not new income.
  // Only committed event hooks reach this projection boundary; the queue is
  // retired here so native animation cannot apply a transaction a second time.
  return state.Epoch != 0U && memory.Write16(kRupees, state.Balance) && memory.Write16(kAccumulator, 0U);
}

} // namespace Oot3dNativeGame::LanWallet
