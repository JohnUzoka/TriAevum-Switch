#include "oot3d_lan_panel.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

namespace Oot3dNativeGame {
namespace {

const char *StateLabel(Lan::SessionState state) {
  switch (state) {
  case Lan::SessionState::Idle: return "Not connected";
  case Lan::SessionState::Joining: return "Joining...";
  case Lan::SessionState::Client: return "In a game";
  case Lan::SessionState::Host: return "Hosting";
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
  const char *Label() const noexcept override { return "Multiplayer"; }
  const char *Group() const noexcept override { return Fast::Oot3d::kGameSettingsGroup; }

  void Draw() override {
    const auto status = mMultiplayer->Snapshot();
    ImGui::Text("%s", StateLabel(status.State));
    if (!status.Message.empty()) ImGui::TextWrapped("%s", status.Message.c_str());
    ImGui::Separator();
    switch (status.State) {
    case Lan::SessionState::Idle: DrawIdle(status); break;
    case Lan::SessionState::Joining:
      if (ImGui::Button("Cancel")) mMultiplayer->RequestLeave();
      break;
    case Lan::SessionState::Client:
    case Lan::SessionState::Host: DrawSession(status); break;
    }
    ImGui::Separator();
    ImGui::TextWrapped("Shared: items, quest items (medallions, stones, songs), dungeon maps, compasses and boss "
                       "keys, upgrades, Gold Skulltulas, opened chests, switches, cleared rooms and the game's "
                       "event flags. Each player keeps their own hearts, magic, rupees, ammo, keys, equipped "
                       "items and position. Players in the same area at the same age see each other as Link.");
    ImGui::TextWrapped("Everyone needs this version of the game and the same Wi-Fi network. Networks that keep "
                       "devices apart (some guest or mesh Wi-Fi) hide the game from searches: join by address.");
  }

private:
  void DrawIdle(const LanMultiplayer::Status &status) {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5F);
    if (ImGui::InputText("Name", mName.data(), mName.size(), ImGuiInputTextFlags_EnterReturnsTrue) ||
        ImGui::IsItemDeactivatedAfterEdit())
      mMultiplayer->SetName(mName.data());
    if (ImGui::Button("Host a game")) mMultiplayer->RequestHost();
    ImGui::SameLine();
    if (ImGui::Button(status.Browsing ? "Stop searching" : "Search the network"))
      mMultiplayer->RequestBrowse(!status.Browsing);
    if (status.Browsing) {
      if (status.Sessions.empty()) ImGui::TextDisabled("Looking for games on this network...");
      for (const auto &session : status.Sessions) {
        ImGui::PushID(static_cast<int>(session.SessionId));
        const std::string address = Lan::FormatAddress(session.Host);
        ImGui::Text("%s  (%u/%u players)  %s", session.HostName.c_str(), session.Players, session.MaxPlayers,
                    address.c_str());
        ImGui::SameLine();
        if (!session.Compatible) {
          ImGui::TextDisabled("other version");
        } else if (session.Players >= session.MaxPlayers) {
          ImGui::TextDisabled("full");
        } else if (ImGui::Button("Join")) {
          mMultiplayer->RequestJoin(address);
        }
        ImGui::PopID();
      }
    }
    ImGui::SeparatorText("Join by address");
    for (std::size_t octet = 0; octet < mOctets.size(); ++octet) {
      ImGui::PushID(static_cast<int>(octet));
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.2F);
      ImGui::SliderInt("##octet", &mOctets[octet], 0, 255);
      ImGui::PopID();
      if (octet + 1U < mOctets.size()) {
        ImGui::SameLine();
        ImGui::TextUnformatted(".");
        ImGui::SameLine();
      }
    }
    if (ImGui::Button("Join address")) {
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
      ImGui::TextWrapped("Others can find this game with Search, or join %s.",
                         mAddresses.empty() ? "by this console's address" : mAddresses.c_str());
    } else {
      mAddressesPort = 0U;
    }
    ImGui::SeparatorText("Players");
    for (const auto &player : status.Players) {
      ImGui::BulletText("%s%s%s", player.Name.c_str(), player.Id == 0U ? "  (host)" : "",
                        player.Id == status.LocalPlayer ? "  (you)" : "");
    }
    ImGui::Text("Progress: %llu sent, %llu received, %zu waiting, %llu items given",
                static_cast<unsigned long long>(status.ProgressSent),
                static_cast<unsigned long long>(status.ProgressReceived), status.ProgressQueued,
                static_cast<unsigned long long>(status.ItemsGiven));
    ImGui::Text("Other players shown: %u", static_cast<unsigned>(status.GhostsShown));
    if (ImGui::Button(status.State == Lan::SessionState::Host ? "End the game" : "Leave")) mMultiplayer->RequestLeave();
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
