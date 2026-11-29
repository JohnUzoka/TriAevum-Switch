#include "oot3d_lan_lobby.h"

#include <algorithm>

namespace Oot3dNativeGame::Lan {

const SessionInfo *PickSession(std::span<const SessionInfo> sessions) {
  const SessionInfo *best = nullptr;
  for (const SessionInfo &session : sessions) {
    if (!session.Compatible || session.Players >= session.MaxPlayers) continue;
    if (best == nullptr || session.Players > best->Players) best = &session;
  }
  return best;
}

void RememberHost(std::vector<std::uint32_t> &hosts, std::uint32_t ip) {
  if (ip == 0) return;
  std::erase(hosts, ip);
  hosts.insert(hosts.begin(), ip);
  if (hosts.size() > kMaxKnownHosts) hosts.resize(kMaxKnownHosts);
}

std::vector<std::uint32_t> ParseKnownHosts(std::string_view text) {
  std::vector<std::uint32_t> hosts;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    std::string_view line = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    const auto address = ParseAddress(line, kDefaultGamePort);
    if (address && hosts.size() < kMaxKnownHosts &&
        std::find(hosts.begin(), hosts.end(), address->Ip) == hosts.end())
      hosts.push_back(address->Ip);
  }
  return hosts;
}

std::string FormatKnownHosts(std::span<const std::uint32_t> hosts) {
  std::string out;
  for (const std::uint32_t ip : hosts) {
    std::string address = FormatAddress(Address{ip, 0});
    address.resize(address.find(':'));
    out += address;
    out += '\n';
  }
  return out;
}

Lobby::Action Lobby::Update(std::uint64_t nowMs, const View &view) {
  if (!view.Browsing) mSearchStartMs.reset();
  if (view.State == SessionState::Host && mMergeUntilMs && nowMs < *mMergeUntilMs && view.Players <= 1U) {
    // Hosting after Play together found nobody: someone who pressed at the
    // same moment may be hosting too. The older game (the lower session id)
    // stays; the other host joins it.
    if (!view.Browsing) return {ActionType::StartSearch, {}};
    for (const SessionInfo &session : view.Sessions) {
      if (session.Compatible && session.Players < session.MaxPlayers && session.SessionId < view.SessionId) {
        mMergeUntilMs.reset();
        return {ActionType::Rejoin, session.Host};
      }
    }
    return {};
  }
  if (view.State != SessionState::Idle) {
    // In a game (or joining one): nothing to look for.
    mPlayTogetherMs.reset();
    mMergeUntilMs.reset();
    if (view.Browsing) return {ActionType::StopSearch, {}};
    return {};
  }
  const bool shown = mLeaseMs && nowMs - *mLeaseMs < kSearchLeaseMs;
  if (!shown && !mPlayTogetherMs) return view.Browsing ? Action{ActionType::StopSearch, {}} : Action{};
  if (!view.Browsing) {
    mSearchStartMs = nowMs;
    if (!mPlayTogetherMs || nowMs - *mPlayTogetherMs < mSettleMs) return {ActionType::StartSearch, {}};
  } else if (!mSearchStartMs) {
    mSearchStartMs = nowMs; // browsing started elsewhere
  }
  if (!mPlayTogetherMs) return {};
  if (const SessionInfo *session = PickSession(view.Sessions)) {
    mPlayTogetherMs.reset();
    return {ActionType::Join, session->Host};
  }
  // Searched long enough (a search already running counts from its start,
  // one that cannot start from the press; the jitter always from the press):
  // host.
  const std::uint64_t since = view.Browsing ? *mSearchStartMs : *mPlayTogetherMs;
  if (nowMs - since < kPlayTogetherSettleMs || nowMs - *mPlayTogetherMs < mSettleMs - kPlayTogetherSettleMs)
    return {};
  mPlayTogetherMs.reset();
  mMergeUntilMs = nowMs + kPlayTogetherMergeMs;
  return {ActionType::Host, {}};
}

} // namespace Oot3dNativeGame::Lan
