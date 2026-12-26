#include "oot3d_gameplay_settings_panel.h"
#include "oot3d_damage_multiplier.h"
#include "oot3d_landing_roll.h"
#include "oot3d_master_quest_mirror.h"
#include "oot3d_link_ghost.h"
#include "oot3d_n64_idle_animations.h"
#include "oot3d_quick_put_away.h"
#include "oot3d_remember_save_location.h"
#include "oot3d_roll_dash.h"
#include "oot3d_romfs_mods.h"
#include "fast/oot3d/ui_i18n.h"
#include <cstdio>
#include <string>
#include <string_view>
#include <imgui.h>
namespace Oot3dNativeGame {
using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;
namespace {

std::string RomFsModsReasonText(std::string reason) {
  if (!reason.empty() && reason.back() == '.') reason.pop_back();
  const auto parenthesized = [](std::string_view prefix, const std::string &text) {
    std::string detail = text.substr(prefix.size());
    if (!detail.empty() && detail.back() == ')') detail.pop_back();
    return detail;
  };
  if (reason.starts_with("could not be read to the end (")) {
    return TrFormat("could not be read to the end (%s)",
                    parenthesized("could not be read to the end (", reason).c_str());
  }
  if (reason.starts_with("the mods folder could not be read (")) {
    return TrFormat("the mods folder could not be read (%s)",
                    parenthesized("the mods folder could not be read (", reason).c_str());
  }
  if (reason.starts_with("USA message table the game cannot read: ")) {
    const std::string detail = reason.substr(std::string_view("USA message table the game cannot read: ").size());
    return TrFormat("USA message table the game cannot read: %s", detail.c_str());
  }
  if (reason.starts_with("the console reads it as neither a file nor a folder (")) {
    return TrFormat("the console reads it as neither a file nor a folder (%s)",
                    parenthesized("the console reads it as neither a file nor a folder (", reason).c_str());
  }
  return Tr(reason.c_str());
}

// The tested RomFsModsReport::PanelLine stays English; the panel translates
// the sentence it composes when it is shown.
std::string RomFsModsPanelText(const std::string &line) {
  if (line.empty() || Fast::Oot3d::UiI18n::GetLanguage() == Fast::Oot3d::UiI18n::Language::English)
    return line;
  if (line == "Off at this start." || line == "No mods folder at this start.") return Tr(line.c_str());
  constexpr std::string_view kPrefix = "At this start: ";
  if (!line.starts_with(kPrefix)) return Tr(line.c_str());
  const std::string rest = line.substr(kPrefix.size());
  constexpr std::string_view kFailed = "failed, starting without mods: ";
  if (rest.starts_with(kFailed) && rest.back() == '.')
    return TrFormat("At this start: failed, starting without mods: %s.",
                    rest.substr(kFailed.size(), rest.size() - kFailed.size() - 1U).c_str());
  constexpr std::string_view kNoFile = "no file applies, ";
  if (rest.starts_with(kNoFile)) {
    const std::size_t dot = rest.find('.');
    if (dot == std::string::npos) return line;
    unsigned long long ignored = 0ULL;
    if (std::sscanf(rest.substr(0, dot).c_str(), "no file applies, %llu ignored", &ignored) != 1) return line;
    std::string out = TrFormat("At this start: no file applies, %llu ignored.", ignored);
    if (dot + 2U < rest.size()) {
      const std::string note = rest.substr(dot + 2U);
      const std::size_t colon = note.find(": ");
      if (colon != std::string::npos) {
        const std::string reason = note.substr(colon + 2U);
        out += " " + note.substr(0, colon) + ": " + RomFsModsReasonText(reason) + ".";
      }
    }
    return out;
  }
  const auto parseCount = [](std::string_view text, std::size_t &pos, std::size_t &value) {
    const std::size_t start = pos;
    std::size_t result = 0U;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
      result = result * 10U + static_cast<std::size_t>(text[pos] - '0');
      ++pos;
    }
    if (pos == start) return false;
    value = result;
    return true;
  };
  std::string_view text = rest;
  std::size_t pos = 0U, files = 0U, mods = 0U, ignored = 0U, overridden = 0U;
  if (!parseCount(text, pos, files)) return line;
  if (!text.substr(pos).starts_with(" file")) return line;
  pos += 5U;
  if (pos < text.size() && text[pos] == 's') ++pos;
  if (!text.substr(pos).starts_with(" from ")) return line;
  pos += 6U;
  if (!parseCount(text, pos, mods)) return line;
  if (!text.substr(pos).starts_with(" mod")) return line;
  pos += 4U;
  if (pos < text.size() && text[pos] == 's') ++pos;
  if (!text.substr(pos).starts_with(" (")) return line;
  pos += 2U;
  const std::size_t modsEnd = text.find("), ", pos);
  if (modsEnd == std::string_view::npos) return line;
  const std::string modList(text.substr(pos, modsEnd - pos));
  pos = modsEnd + 3U;
  if (!parseCount(text, pos, ignored)) return line;
  if (!text.substr(pos).starts_with(" ignored")) return line;
  pos += 8U;
  if (text.substr(pos).starts_with(", ")) {
    pos += 2U;
    if (!parseCount(text, pos, overridden)) return line;
    if (!text.substr(pos).starts_with(" overridden")) return line;
    pos += 11U;
  }
  if (pos + 1U != text.size() || text[pos] != '.') return line;
  if (overridden != 0U)
    return TrFormat("At this start: %zu files from %zu mods (%s), %zu ignored, %zu overridden.", files, mods,
                    modList.c_str(), ignored, overridden);
  return TrFormat("At this start: %zu files from %zu mods (%s), %zu ignored.", files, mods, modList.c_str(),
                  ignored);
}

class GameplaySettingsPanel final : public Fast::Oot3d::GraphicsSettingsPanelTab {
public:
  explicit GameplaySettingsPanel(std::filesystem::path config)
      : mConfig(std::move(config)), mDashAnimations(RollDashAnimationsInstalled(mConfig)) {
    LandingRollEnabled().store(ReadLandingRollEnabled(mConfig), std::memory_order_relaxed);
    IdleAnimationsSetting().store(ReadIdleAnimations(mConfig), std::memory_order_relaxed);
    RollDashEnabled().store(ReadRollDashEnabled(mConfig), std::memory_order_relaxed);
    QuickPutAwayEnabled().store(ReadQuickPutAwayEnabled(mConfig), std::memory_order_relaxed);
    DamageMultiplier().store(ReadDamageMultiplier(mConfig), std::memory_order_relaxed);
    MasterQuestUnmirrored().store(ReadMasterQuestUnmirrored(mConfig), std::memory_order_relaxed);
    EchoGhostEnabled().store(ReadEchoGhostEnabled(mConfig), std::memory_order_relaxed);
    ApplyMasterQuestUnmirrored();
    RememberSaveLocationEnabled().store(ReadRememberSaveLocationEnabled(mConfig), std::memory_order_relaxed);
  }
  const char *Label() const noexcept override { return Tr("Gameplay"); }
  const char *Group() const noexcept override { return Fast::Oot3d::kGameSettingsGroup; }
  // Applies at once (the hooks read the flags at every landing / host
  // frame); the files keep them for the next start.
  void Draw() override {
    bool roll = LandingRollEnabled().load(std::memory_order_relaxed);
    if (ImGui::Checkbox(Tr("Landing roll (N64)"), &roll)) {
      LandingRollEnabled().store(roll, std::memory_order_relaxed);
      mError = !SaveLandingRollEnabled(mConfig, roll);
    }
    ImGui::TextWrapped(Tr("After a run jump, holding the stick forward when landing from a fall of "
                          "80 to 800 units rolls with no fall damage, as on N64."));
    if (mError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kLandingRollOffConfigName);
    ImGui::Separator();
    bool remember = RememberSaveLocationEnabled().load(std::memory_order_relaxed);
    if (ImGui::Checkbox(Tr("Remember save location"), &remember)) {
      RememberSaveLocationEnabled().store(remember, std::memory_order_relaxed);
      mRememberError = !SaveRememberSaveLocationEnabled(mConfig, remember);
    }
    ImGui::TextWrapped(Tr("Loading a file starts at the entrance of the area where it was saved, instead of "
                          "Link's house or the Temple of Time: the game's own start shows for a moment, then "
                          "a transition takes Link there. Dungeons, fairy fountains and grottos keep the "
                          "game's own start (Ship of Harkinian's Remember Save Location). Master Quest files "
                          "too. In split screen, player 1's files only; player 2's load is unchanged."));
    if (mRememberError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kRememberSaveLocationConfigName);
    ImGui::Separator();
    const char *const idleLabels[] = {Tr("N64 and 3DS, at random (default)"), "3DS", "N64"};
    int idle = static_cast<int>(IdleAnimationsSetting().load(std::memory_order_relaxed));
    if (ImGui::Combo(Tr("Idle animations"), &idle, idleLabels, IM_ARRAYSIZE(idleLabels))) {
      const auto setting = static_cast<IdleAnimations>(idle);
      IdleAnimationsSetting().store(setting, std::memory_order_relaxed);
      mIdleError = !SaveIdleAnimations(mConfig, setting);
    }
    ImGui::TextWrapped(Tr("Standing still, Link can stretch (unarmed) and adjust his shield, as on N64, where the "
                          "3DS plays its tunic and sword fidgets. At random: either one, each time."));
    if (mIdleError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kIdleAnimationsConfigName);
    ImGui::Separator();
    bool dash = RollDashEnabled().load(std::memory_order_relaxed);
    if (ImGui::Checkbox(Tr("Roll dash"), &dash)) {
      RollDashEnabled().store(dash, std::memory_order_relaxed);
      mDashError = !SaveRollDashEnabled(mConfig, dash);
    }
    ImGui::TextWrapped(Tr("Keep A held after a roll: Link dashes out of it, faster than he runs, "
                          "until A is released (Single Screen Experience's Roll Dash)."));
    if (!mDashAnimations)
      ImGui::TextWrapped(Tr("Link's dash animations (config/%s, from the Single Screen Experience "
                            "download) are not installed, so he dashes with his normal run. With "
                            "Roll dash on, the next start offers the download (if you chose "
                            "\"never\", L3+R3 > Updates turns the offer back on), or copy "
                            "singlescreen_322.zip into switch/oot3dre/."),
                         kRollDashAnimationsName);
    if (mDashError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kRollDashConfigName);
    ImGui::Separator();
    bool putAway = QuickPutAwayEnabled().load(std::memory_order_relaxed);
    if (ImGui::Checkbox(Tr("Quick put away"), &putAway)) {
      QuickPutAwayEnabled().store(putAway, std::memory_order_relaxed);
      mPutAwayError = !SaveQuickPutAwayEnabled(mConfig, putAway);
    }
    ImGui::TextWrapped(Tr("A offers Put Away right after Link uses his sword or an item, instead of "
                          "a second later (Single Screen Experience's Quick put away)."));
    if (mPutAwayError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kQuickPutAwayConfigName);
    ImGui::Separator();
    const std::uint8_t damage = DamageMultiplier().load(std::memory_order_relaxed);
    if (ImGui::BeginCombo(Tr("Damage taken"), DamageMultiplierName(damage).c_str())) {
      for (const std::uint8_t choice : kDamageMultiplierChoices) {
        const bool selected = choice == damage;
        if (ImGui::Selectable(DamageMultiplierName(choice).c_str(), selected) && !selected) {
          DamageMultiplier().store(choice, std::memory_order_relaxed);
          mDamageError = !SaveDamageMultiplier(mConfig, choice);
        }
        if (selected) ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
    ImGui::TextWrapped(Tr("Multiplies the damage Link takes, or makes any hit fatal (Single Screen "
                          "Experience's Damage multiplier). Master Quest still doubles it and the "
                          "double defence still halves it. Healing is unchanged."));
    if (mDamageError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kDamageMultiplierConfigName);
    ImGui::Separator();
    bool unmirrored = MasterQuestUnmirrored().load(std::memory_order_relaxed);
    if (ImGui::Checkbox(Tr("Unmirrored Master Quest"), &unmirrored)) {
      MasterQuestUnmirrored().store(unmirrored, std::memory_order_relaxed);
      mUnmirroredError = !SaveMasterQuestUnmirrored(mConfig, unmirrored);
    }
    ImGui::TextWrapped(Tr("Master Quest without the mirrored world; its dungeons stay Master Quest "
                          "(Single Screen Experience's option). Takes effect when a file is loaded "
                          "or the pause menu closes."));
    if (mUnmirroredError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kMasterQuestUnmirroredConfigName);
    ImGui::Separator();
    bool echo = EchoGhostEnabled().load(std::memory_order_relaxed);
    if (ImGui::Checkbox(Tr("Echo ghost (test)"), &echo)) {
      EchoGhostEnabled().store(echo, std::memory_order_relaxed);
      mEchoError = !SaveEchoGhostEnabled(mConfig, echo);
    }
    ImGui::TextWrapped(Tr("A second Link replays yours 60 game frames late, to his side: the LAN "
                          "multiplayer ghost without a network. Same age and area only."));
    if (mEchoError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kEchoGhostConfigName);
#if defined(__SWITCH__)
    // RomFS mods (oot3d_romfs_mods.h): read once at start-up, so the change
    // applies at the next start.
    ImGui::Separator();
    if (ImGui::Checkbox(Tr("Mods (RomFS)"), &mRomFsMods))
      mRomFsModsError = !SaveRomFsModsEnabled(mConfig, mRomFsMods);
    ImGui::TextWrapped(Tr("Replaces game files with the ones in switch/oot3dre/mods/<name>/romfs/ "
                          "(e.g. a Link model). Applies at the next start."));
    const std::string &state = RomFsModsStartupState().PanelLine;
    if (!state.empty()) {
      const std::string shown = RomFsModsPanelText(state);
      ImGui::TextWrapped("%s", shown.c_str());
    }
    if (mRomFsModsError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kRomFsModsOffConfigName);
#endif
  }

private:
  std::filesystem::path mConfig;
  bool mDashAnimations = false;
  bool mError = false;
  bool mRememberError = false;
  bool mIdleError = false;
  bool mDashError = false;
  bool mPutAwayError = false;
  bool mDamageError = false;
  bool mUnmirroredError = false;
  bool mEchoError = false;
#if defined(__SWITCH__)
  bool mRomFsMods = ReadRomFsModsEnabled(mConfig);
  bool mRomFsModsError = false;
#endif
};
} // namespace
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateGameplaySettingsPanel(std::filesystem::path config) {
  return std::make_shared<GameplaySettingsPanel>(std::move(config));
}
} // namespace Oot3dNativeGame
