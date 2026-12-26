#include "oot3d_tunic_colors_panel.h"
#include "oot3d_tunic_colors.h"
#include "fast/oot3d/debug_menu.h"
#include "fast/oot3d/ui_i18n.h"
#include <imgui.h>
#include <array>
#include <string>
namespace Oot3dNativeGame {
namespace {

using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;

// A combo row: the player's default (TunicColorDefaults: player 1's the
// game's colour), for player 2 the game's colour, then the palette, then a
// custom colour.
constexpr int kChoiceDefault = 0;
constexpr int kChoiceGame = 1;
constexpr int kChoiceFirstPreset = 2;
constexpr int kChoiceCustom = kChoiceFirstPreset + static_cast<int>(kTunicPresets.size());
// The custom colour's start: the game's colours, as the N64 had them.
constexpr std::array<std::uint32_t, kTunicCount> kCustomStart{0x1E691BU, 0x641400U, 0x003C64U};
constexpr std::array<const char *, kTunicCount> kGameColorNames{"green", "red", "blue"};

int ChoiceOf(TunicColor color, TunicColor unset) {
  if (color == unset) return kChoiceDefault;
  if (!TunicColorCustom(color)) return kChoiceGame;
  for (std::size_t preset = 0; preset < kTunicPresets.size(); ++preset)
    if (kTunicPresets[preset].Rgb == TunicColorRgb(color)) return static_cast<int>(preset) + kChoiceFirstPreset;
  return kChoiceCustom;
}

const char *PresetName(std::uint32_t rgb) {
  for (const TunicPreset &preset : kTunicPresets)
    if (preset.Rgb == rgb) return Tr(preset.Name);
  return "custom";
}

// A colour square on the line (drawn, not a widget: the pad's navigation
// never stops on it).
void Swatch(std::uint32_t rgb) {
  const float size = ImGui::GetFrameHeight();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(size, size));
  ImGui::GetWindowDrawList()->AddRectFilled(
      ImVec2(at.x + 2.0F, at.y + 2.0F), ImVec2(at.x + size - 2.0F, at.y + size - 2.0F),
      IM_COL32(rgb >> 16U & 0xFFU, rgb >> 8U & 0xFFU, rgb & 0xFFU, 0xFFU));
  ImGui::SameLine();
}

class TunicColorsPanel final : public Fast::Oot3d::GraphicsSettingsPanelTab {
public:
  explicit TunicColorsPanel(std::filesystem::path config) : mConfig(std::move(config)) {
    LoadTunicColorsConfig(mConfig);
    for (const TunicPlayer player : {TunicPlayer::One, TunicPlayer::Two}) {
      Edits &edits = mEdits[static_cast<std::size_t>(player)];
      const TunicColors colors = LoadTunicColorSettings(player);
      for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic) {
        edits.Choices[tunic] = ChoiceOf(colors[tunic], TunicColorDefaults(player)[tunic]);
        edits.Custom[tunic] = TunicColorCustom(colors[tunic]) ? TunicColorRgb(colors[tunic]) : kCustomStart[tunic];
      }
    }
  }
  const char *Label() const noexcept override { return Tr("Tunic colours"); }
  const char *Group() const noexcept override { return Fast::Oot3d::kGameSettingsGroup; }

  void Draw() override {
    // Split screen: the colours of the player whose chord opened the menu.
    const TunicPlayer player =
        TunicPanelPlayer(Fast::Oot3d::DebugMenuPlayerTwoFlag().load(std::memory_order_relaxed));
    if (player == TunicPlayer::Two) ImGui::SeparatorText(Tr("Player 2's tunic"));
    ImGui::PushID(static_cast<int>(player));
    for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic) {
      ImGui::PushID(static_cast<int>(tunic));
      DrawTunic(player, tunic);
      ImGui::PopID();
    }
    ImGui::PopID();
    ImGui::Separator();
    ImGui::TextWrapped(Tr("Adult Link's tunic in the colour chosen, at once; the belt and buckle keep theirs. "
                          "Child Link wears the Kokiri tunic's colour. In multiplayer the other players see your Link in your "
                          "colours and you see theirs (players on a version without tunic colours show the game's). In "
                          "split screen each player has their own (player 2's purple, orange and pink until changed): the "
                          "menu opened with a player's chord shows theirs."));
    if (mEdits[static_cast<std::size_t>(player)].Error)
      ImGui::TextWrapped(Tr("Could not write config/%s."), TunicColorsConfigName(player));
  }

private:
  // A player's choices in the panel.
  struct Edits {
    std::array<int, kTunicCount> Choices{};
    std::array<std::uint32_t, kTunicCount> Custom{};
    bool Error = false;
  };

  void DrawTunic(TunicPlayer player, std::size_t tunic) {
    Edits &edits = mEdits[static_cast<std::size_t>(player)];
    const TunicColor color = TunicColorSettings(player)[tunic].load(std::memory_order_relaxed);
    const TunicColor unset = TunicColorDefaults(player)[tunic];
    const std::string label = std::string(Tr(kTunicNames[tunic])) + " tunic";
    const auto name = [&](int choice) -> std::string {
      if (choice == kChoiceDefault)
        return TunicColorCustom(unset)
                   ? TrFormat("Player 2 default (%s)", PresetName(TunicColorRgb(unset)))
                   : std::string(Tr("Default (the game's)"));
      if (choice == kChoiceGame) return TrFormat("Game's (%s)", Tr(kGameColorNames[tunic]));
      if (choice == kChoiceCustom) return Tr("Custom");
      return Tr(kTunicPresets[static_cast<std::size_t>(choice - kChoiceFirstPreset)].Name);
    };
    const auto colorOf = [&](int option) -> TunicColor {
      if (option == kChoiceDefault) return unset;
      if (option == kChoiceGame) return kTunicDefault;
      if (option == kChoiceCustom) return MakeTunicColor(edits.Custom[tunic]);
      return MakeTunicColor(kTunicPresets[static_cast<std::size_t>(option - kChoiceFirstPreset)].Rgb);
    };
    int &choice = edits.Choices[tunic];
    if (TunicColorCustom(color)) {
      Swatch(TunicColorRgb(color));
    }
    if (ImGui::BeginCombo(label.c_str(), name(choice).c_str())) {
      for (int option = kChoiceDefault; option <= kChoiceCustom; ++option) {
        // The game's colour is a choice of its own only where it is not the
        // default (player 2).
        if (option == kChoiceGame && !TunicColorCustom(unset)) continue;
        const bool selected = option == choice;
        if (option != kChoiceCustom && TunicColorCustom(colorOf(option))) {
          Swatch(TunicColorRgb(colorOf(option)));
        }
        ImGui::PushID(option);
        if (ImGui::Selectable(name(option).c_str(), selected) && !selected) {
          choice = option;
          edits.Error = !StoreTunicColor(mConfig, player, tunic, colorOf(option));
        }
        ImGui::PopID();
        if (selected) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    if (choice != kChoiceCustom) return;
    std::uint32_t &custom = edits.Custom[tunic];
    std::array<int, 3> rgb{static_cast<int>(custom >> 16U & 0xFFU), static_cast<int>(custom >> 8U & 0xFFU),
                           static_cast<int>(custom & 0xFFU)};
    bool changed = false;
    static constexpr std::array<const char *, 3> kChannels{"Red", "Green", "Blue"};
    for (std::size_t channel = 0; channel < rgb.size(); ++channel)
      changed |= ImGui::SliderInt(Tr(kChannels[channel]), &rgb[channel], 0, 255);
    if (!changed) return;
    custom = static_cast<std::uint32_t>(rgb[0]) << 16U | static_cast<std::uint32_t>(rgb[1]) << 8U |
             static_cast<std::uint32_t>(rgb[2]);
    edits.Error = !StoreTunicColor(mConfig, player, tunic, MakeTunicColor(custom));
  }

  std::filesystem::path mConfig;
  std::array<Edits, kTunicPlayers> mEdits{};
};

} // namespace
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab> CreateTunicColorsPanel(std::filesystem::path config) {
  return std::make_shared<TunicColorsPanel>(std::move(config));
}
} // namespace Oot3dNativeGame
