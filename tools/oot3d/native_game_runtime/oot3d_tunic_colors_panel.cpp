#include "oot3d_tunic_colors_panel.h"
#include "oot3d_tunic_colors.h"
#include <imgui.h>
#include <array>
#include <string>
namespace Oot3dNativeGame {
namespace {

// A combo row: the game's colour, then the palette, then a custom colour.
constexpr int kChoiceDefault = 0;
constexpr int kChoiceCustom = static_cast<int>(kTunicPresets.size()) + 1;
// The custom colour's start: the game's colours, as the N64 had them.
constexpr std::array<std::uint32_t, kTunicCount> kCustomStart{0x1E691BU, 0x641400U, 0x003C64U};

int ChoiceOf(TunicColor color) {
  if (!TunicColorCustom(color)) return kChoiceDefault;
  for (std::size_t preset = 0; preset < kTunicPresets.size(); ++preset)
    if (kTunicPresets[preset].Rgb == TunicColorRgb(color)) return static_cast<int>(preset) + 1;
  return kChoiceCustom;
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
    const TunicColors colors = ReadTunicColors(mConfig);
    for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic) {
      TunicColorSettings()[tunic].store(colors[tunic], std::memory_order_relaxed);
      mChoices[tunic] = ChoiceOf(colors[tunic]);
      mCustom[tunic] = TunicColorCustom(colors[tunic]) ? TunicColorRgb(colors[tunic]) : kCustomStart[tunic];
    }
  }
  const char *Label() const noexcept override { return "Tunic colours"; }
  const char *Group() const noexcept override { return Fast::Oot3d::kGameSettingsGroup; }

  void Draw() override {
    for (std::size_t tunic = 0; tunic < kTunicCount; ++tunic) {
      ImGui::PushID(static_cast<int>(tunic));
      DrawTunic(tunic);
      ImGui::PopID();
    }
    ImGui::Separator();
    ImGui::TextWrapped("Adult Link's tunic in the colour chosen, at once; the belt and buckle keep theirs. "
                       "Child Link wears the Kokiri tunic's colour. In multiplayer the other players see your Link in your "
                       "colours and you see theirs (players on a version without tunic colours show the game's).");
    if (mError) ImGui::TextWrapped("Could not write config/%s.", kTunicColorsConfigName);
  }

private:
  void DrawTunic(std::size_t tunic) {
    const TunicColor color = TunicColorSettings()[tunic].load(std::memory_order_relaxed);
    const std::string label = std::string(kTunicNames[tunic]) + " tunic";
    const auto name = [](int choice) -> const char * {
      if (choice == kChoiceDefault) return "Default (the game's)";
      if (choice == kChoiceCustom) return "Custom";
      return kTunicPresets[static_cast<std::size_t>(choice - 1)].Name;
    };
    int &choice = mChoices[tunic];
    if (TunicColorCustom(color)) {
      Swatch(TunicColorRgb(color));
    }
    if (ImGui::BeginCombo(label.c_str(), name(choice))) {
      for (int option = kChoiceDefault; option <= kChoiceCustom; ++option) {
        const bool selected = option == choice;
        if (option > kChoiceDefault && option < kChoiceCustom) {
          Swatch(kTunicPresets[static_cast<std::size_t>(option - 1)].Rgb);
        }
        ImGui::PushID(option);
        if (ImGui::Selectable(name(option), selected) && !selected) {
          choice = option;
          Store(tunic, option == kChoiceDefault  ? kTunicDefault
                       : option == kChoiceCustom ? MakeTunicColor(mCustom[tunic])
                                                 : MakeTunicColor(kTunicPresets[static_cast<std::size_t>(option - 1)].Rgb));
        }
        ImGui::PopID();
        if (selected) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    if (choice != kChoiceCustom) return;
    std::array<int, 3> rgb{static_cast<int>(mCustom[tunic] >> 16U & 0xFFU),
                           static_cast<int>(mCustom[tunic] >> 8U & 0xFFU), static_cast<int>(mCustom[tunic] & 0xFFU)};
    bool changed = false;
    static constexpr std::array<const char *, 3> kChannels{"Red", "Green", "Blue"};
    for (std::size_t channel = 0; channel < rgb.size(); ++channel)
      changed |= ImGui::SliderInt(kChannels[channel], &rgb[channel], 0, 255);
    if (!changed) return;
    mCustom[tunic] = static_cast<std::uint32_t>(rgb[0]) << 16U | static_cast<std::uint32_t>(rgb[1]) << 8U |
                     static_cast<std::uint32_t>(rgb[2]);
    Store(tunic, MakeTunicColor(mCustom[tunic]));
  }

  void Store(std::size_t tunic, TunicColor color) {
    TunicColorSettings()[tunic].store(color, std::memory_order_relaxed);
    mError = !SaveTunicColors(mConfig, LoadTunicColorSettings());
  }

  std::filesystem::path mConfig;
  std::array<int, kTunicCount> mChoices{};
  std::array<std::uint32_t, kTunicCount> mCustom{};
  bool mError = false;
};

} // namespace
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab> CreateTunicColorsPanel(std::filesystem::path config) {
  return std::make_shared<TunicColorsPanel>(std::move(config));
}
} // namespace Oot3dNativeGame
