#include "oot3d_game_language_panel.h"
#include <imgui.h>
namespace Oot3dNativeGame {
namespace {
class LanguagePanel final : public Fast::Oot3d::GraphicsSettingsPanelTab {
public:
  explicit LanguagePanel(std::shared_ptr<GameLanguageSettings> settings,
                         std::shared_ptr<UiLanguageSettings> uiSettings)
      : mSettings(std::move(settings)), mUiSettings(std::move(uiSettings)) {}
  const char *Label() const noexcept override { return "Language"; }
  const char *Group() const noexcept override {
    return Fast::Oot3d::kGameSettingsGroup;
  }
  void Draw() override {
    const char *label = mSettings->Selected().c_str();
    for (const auto &lang : mSettings->Available())
      if (lang.Code == mSettings->Selected())
        label = lang.Label.c_str();
    if (ImGui::BeginCombo("Game language", label)) {
      for (const auto &lang : mSettings->Available()) {
        const bool selected = lang.Code == mSettings->Selected();
        if (ImGui::Selectable(lang.Label.c_str(), selected))
          mSettings->Select(lang.Code);
        if (selected)
          ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    ImGui::TextWrapped("Language changes apply on the next full game start, "
                       "not when loading a save state.");
    if (mSettings->Selected() != mSettings->BootLanguage())
      ImGui::TextUnformatted("Restart required.");
    if (!mSettings->Error().empty())
      ImGui::TextWrapped("Could not save language: %s",
                         mSettings->Error().c_str());
    if (mUiSettings) {
      ImGui::Separator();
      const auto current = mUiSettings->Selected();
      static constexpr Fast::Oot3d::UiI18n::Language kUiLanguages[] = {
          Fast::Oot3d::UiI18n::Language::English,
          Fast::Oot3d::UiI18n::Language::SpanishSpain};
      if (ImGui::BeginCombo(Fast::Oot3d::UiI18n::Tr("Interface language"),
                            UiLanguageDisplayName(current))) {
        for (const auto language : kUiLanguages) {
          const bool selected = language == current;
          if (ImGui::Selectable(UiLanguageDisplayName(language), selected))
            mUiSettings->Select(language);
          if (selected)
            ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
      }
      ImGui::TextWrapped("Interface language changes apply on the next full "
                         "game start, not when loading a save state.");
      if (mUiSettings->Selected() != mUiSettings->BootLanguage())
        ImGui::TextUnformatted(
            Fast::Oot3d::UiI18n::Tr("Restart required."));
      if (!mUiSettings->Error().empty())
        ImGui::TextWrapped("Could not save interface language: %s",
                           mUiSettings->Error().c_str());
    }
  }

private:
  std::shared_ptr<GameLanguageSettings> mSettings;
  std::shared_ptr<UiLanguageSettings> mUiSettings;
};
} // namespace
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateGameLanguagePanel(std::shared_ptr<GameLanguageSettings> settings,
                        std::shared_ptr<UiLanguageSettings> uiSettings) {
  return std::make_shared<LanguagePanel>(std::move(settings),
                                         std::move(uiSettings));
}
} // namespace Oot3dNativeGame
