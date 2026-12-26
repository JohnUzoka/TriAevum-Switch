#include "oot3d_lan_panel.h"

#include "fast/oot3d/ui_i18n.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

namespace Oot3dNativeGame {
using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;

namespace {

const char *StateLabel(Lan::SessionState state) {
  switch (state) {
  case Lan::SessionState::Idle: return Tr("Not connected");
  case Lan::SessionState::Joining: return Tr("Joining...");
  case Lan::SessionState::Client: return Tr("In a game");
  case Lan::SessionState::Host: return Tr("Hosting");
  }
  return "";
}

class LanMultiplayerPanel final : public Fast::Oot3d::GraphicsSettingsPanelTab {
public:
  explicit LanMultiplayerPanel(std::shared_ptr<LanMultiplayer> multiplayer) : mMultiplayer(std::move(multiplayer)) {
    const auto status = mMultiplayer->Snapshot();
    if (const auto address = Lan::ParseAddress(status.LastHost, Lan::kDefaultGamePort)) {
      for (std::size_t octet = 0; octet < 4U; ++octet)
        mOctets[octet] = static_cast<int>((address->Ip >> (24U - 8U * octet)) & 0xFFU);
      mPort = address->Port;
    }
    std::snprintf(mName.data(), mName.size(), "%s", status.Name.c_str());
  }
  const char *Label() const noexcept override { return Tr("Multiplayer"); }
  const char *Group() const noexcept override { return Fast::Oot3d::kGameSettingsGroup; }

  void Draw() override {
    auto status = mMultiplayer->Snapshot();
    // Split screen links the two halves' games through this session: no
    // network search, no commands (oot3d_lan_multiplayer.h, Link).
    if (status.Linked) {
      ImGui::Text(Tr("Split screen: %s"), StateLabel(status.State));
      for (const auto &player : status.Players) ImGui::BulletText("%s", player.Name.c_str());
      ImGui::TextWrapped(Tr("The two halves' games share progress and see each other through this session. "
                            "Multiplayer over Wi-Fi is off until split screen is turned off (Game > Split "
                            "screen, at the next start)."));
      return;
    }
    // Drawn only while the tab shows: the search runs as long as it does.
    mMultiplayer->KeepSearching();
    status = mMultiplayer->Snapshot();
    ImGui::Text("%s", StateLabel(status.State));
    if (!status.Message.empty()) ImGui::TextWrapped("%s", status.Message.c_str());
    ImGui::Separator();
    switch (status.State) {
    case Lan::SessionState::Idle: DrawIdle(status); break;
    case Lan::SessionState::Joining:
      if (ImGui::Button(Tr("Cancel"))) mMultiplayer->RequestLeave();
      break;
    case Lan::SessionState::Client:
    case Lan::SessionState::Host: DrawSession(status); break;
    }
    ImGui::Separator();
    ImGui::TextWrapped(Tr("Shared: items, quest items (medallions, stones, songs), dungeon maps, compasses and boss "
                          "keys, upgrades, Gold Skulltulas, opened chests, switches, cleared rooms and the game's "
                          "event flags. A chest someone else opens opens for you too, and an item on the floor they "
                          "pick up goes away. Each player keeps their own hearts, magic, rupees, ammo, keys, equipped "
                          "items and position. Players in the same area at the same age see each other as Link."));
    ImGui::TextWrapped(Tr("Everyone needs this version of the game and the same network (a Switch or a PC). Games "
                          "are found by themselves; a network that keeps devices apart (some guest Wi-Fi) can "
                          "block play entirely."));
  }

private:
  void DrawIdle(const LanMultiplayer::Status &status) {
    const float width = ImGui::GetContentRegionAvail().x;
    if (status.PlayTogetherPending) {
      ImGui::TextUnformatted(Tr("Looking for a game to join..."));
      ImGui::SameLine();
      if (ImGui::Button(Tr("Cancel"))) mMultiplayer->CancelPlayTogether();
    } else if (ImGui::Button(Tr("Play together"), ImVec2(width * 0.6F, 0.0F))) {
      mMultiplayer->RequestPlayTogether();
    }
    ImGui::TextDisabled(Tr("Joins a game on this network, or hosts one when there is none."));

    ImGui::SeparatorText(Tr("Games on this network"));
    std::size_t listed = 0U;
    for (const auto &session : status.Sessions) {
      ImGui::PushID(static_cast<int>(session.SessionId));
      const std::string address = Lan::FormatAddress(session.Host);
      const std::string label = TrFormat("%s  (%u/%u players)", session.HostName.c_str(),
                                         static_cast<unsigned>(session.Players),
                                         static_cast<unsigned>(session.MaxPlayers));
      if (!session.Compatible) {
        ImGui::TextDisabled(Tr("%s  another version of the game"), label.c_str());
      } else if (session.Players >= session.MaxPlayers) {
        ImGui::TextDisabled(Tr("%s  full"), label.c_str());
      } else {
        const std::string button = TrFormat("Join %s", label.c_str());
        if (ImGui::Button(button.c_str(), ImVec2(width * 0.6F, 0.0F))) mMultiplayer->RequestJoin(address);
        ImGui::SameLine();
        ImGui::TextDisabled("%s", address.c_str());
      }
      ++listed;
      ImGui::PopID();
    }
    if (listed == 0U)
      ImGui::TextDisabled(status.Browsing ? Tr("Searching... no game yet. Games appear here as they start.")
                                          : Tr("Starting the search..."));

    ImGui::Spacing();
    if (ImGui::Button(Tr("Host a game"))) mMultiplayer->RequestHost();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(width * 0.35F);
    if (ImGui::InputText(Tr("Name"), mName.data(), mName.size(), ImGuiInputTextFlags_EnterReturnsTrue) ||
        ImGui::IsItemDeactivatedAfterEdit())
      mMultiplayer->SetName(mName.data());

    // A fallback for networks where the search finds nothing.
    if (!ImGui::CollapsingHeader(Tr("Join by address"))) return;
    for (std::size_t octet = 0; octet < mOctets.size(); ++octet) {
      ImGui::PushID(static_cast<int>(octet));
      ImGui::SetNextItemWidth(width * 0.2F);
      ImGui::SliderInt("##octet", &mOctets[octet], 0, 255);
      ImGui::PopID();
      if (octet + 1U < mOctets.size()) {
        ImGui::SameLine();
        ImGui::TextUnformatted(".");
        ImGui::SameLine();
      }
    }
    if (ImGui::Button(Tr("Join address"))) {
      char address[32];
      std::snprintf(address, sizeof(address), "%d.%d.%d.%d:%u", mOctets[0], mOctets[1], mOctets[2], mOctets[3],
                    static_cast<unsigned>(mPort));
      mMultiplayer->RequestJoin(address);
    }
  }

  void DrawSession(const LanMultiplayer::Status &status) {
    if (status.State == Lan::SessionState::Host) {
      // The console's addresses, read once per hosted game.
      if (mAddressesPort != status.Port) {
        mAddressesPort = status.Port;
        mAddresses.clear();
        for (Lan::Address address : Lan::LocalAddresses()) {
          address.Port = status.Port;
          if (!mAddresses.empty()) mAddresses += ", ";
          mAddresses += Lan::FormatAddress(address);
        }
      }
      ImGui::TextWrapped(Tr("Others on this network see this game in their Multiplayer list (Play together joins "
                            "it). This device: %s."),
                         mAddresses.empty() ? Tr("address unknown") : mAddresses.c_str());
    } else {
      mAddressesPort = 0U;
    }
    ImGui::SeparatorText(Tr("Players"));
    for (const auto &player : status.Players) {
      ImGui::BulletText("%s%s%s%s%s", player.Name.c_str(), player.Id == 0U ? "  " : "",
                        player.Id == 0U ? Tr("(host)") : "", player.Id == status.LocalPlayer ? "  " : "",
                        player.Id == status.LocalPlayer ? Tr("(you)") : "");
    }
    ImGui::Text(Tr("Progress: %llu sent, %llu received, %zu waiting, %llu items given"),
                static_cast<unsigned long long>(status.ProgressSent),
                static_cast<unsigned long long>(status.ProgressReceived), status.ProgressQueued,
                static_cast<unsigned long long>(status.ItemsGiven));
    ImGui::Text(Tr("In your room, by others: %u chests opened, %u doors unlocked, %u items taken"),
                static_cast<unsigned>(status.ChestsOpened), static_cast<unsigned>(status.DoorsUnlocked),
                static_cast<unsigned>(status.ItemsRemoved));
    ImGui::Text(Tr("Other players shown: %u"), static_cast<unsigned>(status.GhostsShown));
    if (ImGui::Button(status.State == Lan::SessionState::Host ? Tr("End the game") : Tr("Leave"))) mMultiplayer->RequestLeave();
  }

  std::shared_ptr<LanMultiplayer> mMultiplayer;
  std::array<int, 4> mOctets{192, 168, 1, 2};
  std::uint16_t mPort = Lan::kDefaultGamePort;
  std::array<char, 32> mName{};
  std::uint16_t mAddressesPort = 0U;
  std::string mAddresses;
};

} // namespace

std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateLanMultiplayerPanel(std::shared_ptr<LanMultiplayer> multiplayer) {
  return std::make_shared<LanMultiplayerPanel>(std::move(multiplayer));
}

} // namespace Oot3dNativeGame
