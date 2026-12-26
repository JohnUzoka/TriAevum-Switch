#include "oot3d_key_hint.h"
#include "oot3d_savestate_panel.h"
#include "fast/oot3d/ui_i18n.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

namespace Oot3dNativeGame {
namespace {

using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrLabel;

std::string PathText(const std::filesystem::path& path) {
  const auto text = path.u8string();
  return {text.begin(), text.end()};
}

std::filesystem::path PathFromText(const char* text) {
  const std::string value(text);
  return std::filesystem::path(std::u8string(value.begin(), value.end()));
}

std::string SizeText(std::uintmax_t bytes) {
  char text[32];
  if (bytes >= (1ULL << 30U)) {
    std::snprintf(text, sizeof(text), Tr("%.2f GB"), static_cast<double>(bytes) / (1ULL << 30U));
  } else {
    std::snprintf(text, sizeof(text), Tr("%.1f MB"), static_cast<double>(bytes) / (1ULL << 20U));
  }
  return text;
}

std::string TimeText(std::filesystem::file_time_type time) {
#if defined(__cpp_lib_chrono) && __cpp_lib_chrono >= 201907L
  const auto system = std::chrono::clock_cast<std::chrono::system_clock>(time);
#else
  const auto system = std::filesystem::file_time_type::clock::to_sys(time);
#endif
  const std::time_t seconds = std::chrono::system_clock::to_time_t(system);
  std::tm local{};
#if defined(_WIN32)
  localtime_s(&local, &seconds);
#else
  localtime_r(&seconds, &local);
#endif
  char text[32];
  std::strftime(text, sizeof(text), Tr("%Y-%m-%d %H:%M:%S"), &local);
  return text;
}

// The nearest existing folder at or above `path`, so a browser opens
// somewhere real even before the default folder exists.
std::filesystem::path ExistingFolder(std::filesystem::path path) {
  std::error_code error;
  while (!path.empty() && !std::filesystem::is_directory(path, error)) {
    const auto parent = path.parent_path();
    if (parent == path) break;
    path = parent;
  }
  return path.empty() ? std::filesystem::current_path(error) : path;
}

class SavestatePanel final : public Fast::Oot3d::GraphicsSettingsPanelTab {
 public:
  explicit SavestatePanel(std::shared_ptr<SavestateLibrary> library)
      : mLibrary(std::move(library)) {}

  const char* Label() const noexcept override { return Tr("Save states"); }
  const char* Group() const noexcept override { return Fast::Oot3d::kGameSettingsGroup; }

  void Draw() override {
    const bool fixedSlot = !mLibrary->FixedSlot().empty();
    ImGui::SeparatorText(Tr("Save"));
    if (ImGui::Button(TRIAEVUM_KEY_HINT(Tr("Save state"), Tr("Save state (F5)")))) {
      mLibrary->Request({SavestateRequestKind::Save, false, {}});
    }
    ImGui::SameLine();
    if (ImGui::Button(TRIAEVUM_KEY_HINT(Tr("Save state + settings"), Tr("Save state + settings (Shift+F5)")))) {
      mLibrary->Request({SavestateRequestKind::Save, true, {}});
    }
    ImGui::TextWrapped(Tr(
        "A save state holds the game moment and loads with any resolution and graphics "
        "settings, but needs the same game build, startup interface/game data/RomFS mods and simulation "
        "rate (30 or 60 Hz). "
        "\"+ settings\" also stores graphics, TopScreen, controls and language."));
    DrawFolder(fixedSlot);

    ImGui::SeparatorText(Tr("Load"));
    const auto last = mLibrary->LastState();
    ImGui::TextWrapped(Tr("Last state: %s"),
                       last.has_value() ? PathText(last->filename()).c_str() : Tr("none yet"));
    ImGui::BeginDisabled(!last.has_value());
    if (ImGui::Button(TRIAEVUM_KEY_HINT(Tr("Load last state"), Tr("Load last state (F8)")))) {
      mLibrary->Request({SavestateRequestKind::Load, false, {}});
    }
    ImGui::SameLine();
    if (ImGui::Button(TRIAEVUM_KEY_HINT(Tr("Load last state + settings"), Tr("Load last state + settings (Shift+F8)")))) {
      mLibrary->Request({SavestateRequestKind::Load, true, {}});
    }
    ImGui::EndDisabled();
    ImGui::TextWrapped(Tr(
        "\"+ settings\" applies the settings stored in the state, except the display "
        "mode (window, monitor, output size, refresh rate), which stays as it is."));
    ImGui::BeginDisabled(fixedSlot);
    if (ImGui::Button(Tr("Choose a state file..."))) {
      OpenBrowser(BrowseMode::File, last.has_value() ? last->parent_path()
                                                     : mLibrary->Directory());
    }
    ImGui::EndDisabled();

    DrawListing(fixedSlot, last);
    DrawStatus();
    DrawBrowser();
    if (mBrowseMode == BrowseMode::None) DrawDetails();
  }

  void EndPreview() override {
    mCloseBrowser = true;
    mDetailsOpen = false;
  }

 private:
  enum class BrowseMode : uint8_t { None, Folder, File };

  void DrawFolder(bool fixedSlot) {
    if (fixedSlot) {
      ImGui::TextWrapped(Tr("Fixed file (--quick-state): %s"),
                         PathText(mLibrary->FixedSlot()).c_str());
      return;
    }
    const std::string defaultSuffix =
        mLibrary->UsingDefaultDirectory() ? std::string(" ") + Tr("(default)") : std::string();
    ImGui::TextWrapped(Tr("Folder: %s%s"), PathText(mLibrary->Directory()).c_str(),
                       defaultSuffix.c_str());
    if (ImGui::Button(TrLabel("Browse...##SavestateFolder"))) {
      OpenBrowser(BrowseMode::Folder, mLibrary->Directory());
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(mLibrary->UsingDefaultDirectory());
    if (ImGui::Button(Tr("Use default folder"))) {
      mLibrary->SetDirectory({}, &mFolderError);
      mListedAt = {};
    }
    ImGui::EndDisabled();
    if (!mFolderError.empty()) {
      DrawMessage(Tr("Folder"), mFolderError, true);
    }
  }

  void RefreshListing(bool force) {
    const auto now = std::chrono::steady_clock::now();
    const auto directory = mLibrary->Directory();
    if (!force && directory == mListedDirectory &&
        now - mListedAt < std::chrono::seconds(2)) {
      return;
    }
    mEntries = mLibrary->List(&mListError);
    mListedDirectory = directory;
    mListedAt = now;
  }

  void DrawListing(bool fixedSlot, const std::optional<std::filesystem::path>& last) {
    if (fixedSlot) return;
    ImGui::SeparatorText(Tr("States in this folder"));
    RefreshListing(false);
    std::uintmax_t total = 0;
    for (const auto& entry : mEntries) total += entry.Bytes;
    ImGui::Text(Tr("%zu states, %s"), mEntries.size(), SizeText(total).c_str());
    ImGui::SameLine();
    if (ImGui::Button(Tr("Refresh"))) RefreshListing(true);
    if (!mListError.empty()) {
      DrawMessage(Tr("Listing"), mListError, true);
    }
    if (mEntries.empty()) return;
    ImGui::TextWrapped(TRIAEVUM_KEY_HINT(
        Tr("Select a state to make it the one \"Load last state\" loads."),
        Tr("Select a state to make it the one F8 loads.")));
    constexpr ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                      ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
    const float height = ImGui::GetTextLineHeightWithSpacing() *
                         static_cast<float>(std::min<size_t>(mEntries.size(), 8U) + 1U);
    if (ImGui::BeginTable("##SavestateList", 3, flags, ImVec2(0.0F, height))) {
      ImGui::TableSetupScrollFreeze(0, 1);
      ImGui::TableSetupColumn(Tr("File"), ImGuiTableColumnFlags_WidthStretch, 3.0F);
      ImGui::TableSetupColumn(Tr("Saved"), ImGuiTableColumnFlags_WidthStretch, 2.0F);
      ImGui::TableSetupColumn(Tr("Size"), ImGuiTableColumnFlags_WidthStretch, 1.0F);
      ImGui::TableHeadersRow();
      for (const auto& entry : mEntries) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        const auto name = PathText(entry.Path.filename());
        const bool selected = last.has_value() && *last == entry.Path;
        if (ImGui::Selectable(name.c_str(), selected,
                              ImGuiSelectableFlags_SpanAllColumns)) {
          mLibrary->SetLastState(entry.Path);
        }
        ImGui::TableSetColumnIndex(1);
        ImGui::TextUnformatted(TimeText(entry.Modified).c_str());
        ImGui::TableSetColumnIndex(2);
        ImGui::TextUnformatted(SizeText(entry.Bytes).c_str());
      }
      ImGui::EndTable();
    }
  }

  void DrawStatus() {
    const auto outcome = mLibrary->LastOutcome();
    const auto preferencesError = mLibrary->PreferencesError();
    if (!outcome.has_value() && preferencesError.empty()) return;
    ImGui::SeparatorText(Tr("Status"));
    if (outcome.has_value()) {
      if (mDetailsOpen && mDetailsIsOutcome && mDetailsOutcomeWhen != outcome->When) {
        mDetailsMessage = outcome->Message;
        mDetailsFailure = !outcome->Success;
        mDetailsOutcomeWhen = outcome->When;
        mDetailsResetScroll = true;
      }
      DrawMessage(Tr("Outcome"), outcome->Message, !outcome->Success, outcome->When);
    }
    if (!preferencesError.empty()) {
      DrawMessage(Tr("Preferences"), preferencesError, true);
    }
  }

  void DrawMessage(const char* id, const std::string& message, bool failure,
                   std::chrono::steady_clock::time_point outcomeWhen = {}) {
    ImGui::PushID(id);
    if (ImGui::Button(Tr("Details"))) {
      mDetailsMessage = message;
      mDetailsFailure = failure;
      mDetailsIsOutcome = outcomeWhen != std::chrono::steady_clock::time_point{};
      mDetailsOutcomeWhen = outcomeWhen;
      mDetailsOpen = true;
      mDetailsResetScroll = true;
      mDetailsPage = 0;
    }
    const float height = std::min(ImGui::GetTextLineHeightWithSpacing() * 3.0F,
                                  ImGui::GetMainViewport()->WorkSize.y * 0.15F);
    if (ImGui::BeginChild("##Message", ImVec2(0.0F, height), ImGuiChildFlags_Borders)) {
      if (failure) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.45F, 0.4F, 1.0F));
      ImGui::PushTextWrapPos(0.0F);
      ImGui::TextUnformatted(message.c_str());
      ImGui::PopTextWrapPos();
      if (failure) ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    ImGui::PopID();
  }

  void DrawDetails() {
    const char* title = Tr("Save-state details");
    if (!mDetailsOpen && !ImGui::IsPopupOpen(title)) return;
    if (mDetailsOpen && !ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title);
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x * 0.9F,
                                  viewport->WorkSize.y * 0.85F), ImGuiCond_Always);
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoSavedSettings |
                                               ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) return;
#if defined(__SWITCH__)
    ImGui::SetWindowFontScale(std::max(1.0F, viewport->WorkSize.y / 540.0F));
#endif
    if (!mDetailsOpen) {
      ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
      return;
    }
    ImGui::TextWrapped(Tr("Complete message. Use the scroll area or the page buttons to read every line."));
    const float footer = ImGui::GetFrameHeightWithSpacing() * 2.0F;
    float scroll = 0.0F, maximum = 0.0F;
    ImGui::BeginChild("##SavestateDetailsText", ImVec2(0.0F, -footer), ImGuiChildFlags_Borders);
    if (mDetailsResetScroll) {
      ImGui::SetScrollY(0.0F);
      mDetailsResetScroll = false;
    } else if (mDetailsPage != 0) {
      ImGui::SetScrollY(std::clamp(ImGui::GetScrollY() + mDetailsPage *
          std::max(ImGui::GetTextLineHeightWithSpacing(), ImGui::GetWindowHeight() -
                   ImGui::GetTextLineHeightWithSpacing()), 0.0F, ImGui::GetScrollMaxY()));
    }
    mDetailsPage = 0;
    if (mDetailsFailure) ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.45F, 0.4F, 1.0F));
    ImGui::PushTextWrapPos(0.0F);
    ImGui::TextUnformatted(mDetailsMessage.c_str());
    ImGui::PopTextWrapPos();
    if (mDetailsFailure) ImGui::PopStyleColor();
    scroll = ImGui::GetScrollY();
    maximum = ImGui::GetScrollMaxY();
    ImGui::EndChild();
    ImGui::BeginDisabled(scroll <= 0.0F);
    if (ImGui::Button(Tr("Previous page"))) mDetailsPage = -1;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(scroll >= maximum);
    if (ImGui::Button(Tr("Next page"))) mDetailsPage = 1;
    ImGui::EndDisabled();
    if (ImGui::Button(Tr("Close")) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      mDetailsOpen = false;
      ImGui::CloseCurrentPopup();
    }
    if (ImGui::IsWindowAppearing()) ImGui::SetItemDefaultFocus();
    ImGui::EndPopup();
  }


  void OpenBrowser(BrowseMode mode, const std::filesystem::path& start) {
    mBrowseMode = mode;
    mCloseBrowser = false;
    Navigate(ExistingFolder(start));
  }

  void Navigate(const std::filesystem::path& directory) {
    mBrowseDirectory = directory;
    const auto text = PathText(directory);
    std::snprintf(mBrowsePathInput.data(), mBrowsePathInput.size(), "%s", text.c_str());
    mBrowseEntries.clear();
    mBrowseError.clear();
    std::error_code error;
    for (std::filesystem::directory_iterator it(directory, error), end; !error && it != end;
         it.increment(error)) {
      std::error_code entryError;
      if (it->is_directory(entryError) ||
          (mBrowseMode == BrowseMode::File && it->is_regular_file(entryError) &&
           it->path().extension() == kSavestateExtension)) {
        mBrowseEntries.push_back(*it);
      }
    }
    if (error) mBrowseError = error.message();
    std::sort(mBrowseEntries.begin(), mBrowseEntries.end(), [](const auto& a, const auto& b) {
      std::error_code first, second;
      const bool aFolder = a.is_directory(first), bFolder = b.is_directory(second);
      return aFolder != bFolder ? aFolder : a.path().filename() < b.path().filename();
    });
  }

  void DrawBrowser() {
    if (mBrowseMode == BrowseMode::None) return;
    const char* title = mBrowseMode == BrowseMode::Folder ? Tr("Choose the save-state folder")
                                                          : Tr("Choose a save state");
    if (mCloseBrowser && !ImGui::IsPopupOpen(title)) {
      mBrowseMode = BrowseMode::None;
      mCloseBrowser = false;
      return;
    }
    if (!ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title);
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x * 0.9F,
                                  viewport->WorkSize.y * 0.85F), ImGuiCond_Always);
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoSavedSettings)) {
      mBrowseMode = BrowseMode::None;
      return;
    }
    if (mCloseBrowser) {
      mBrowseMode = BrowseMode::None;
      mCloseBrowser = false;
      ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
      return;
    }
#if defined(__SWITCH__)
    ImGui::SetWindowFontScale(std::max(1.0F, viewport->WorkSize.y / 540.0F));
#endif
    ImGui::SetNextItemWidth(-140.0F);
    const bool entered = ImGui::InputText("##SavestateBrowsePath", mBrowsePathInput.data(),
                                          mBrowsePathInput.size(),
                                          ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button(Tr("Go")) || entered) Navigate(PathFromText(mBrowsePathInput.data()));
    ImGui::SameLine();
    if (ImGui::Button(Tr("Up"))) Navigate(mBrowseDirectory.parent_path());
    if (!mBrowseError.empty()) {
      DrawMessage(Tr("Browser"), mBrowseError, true);
    }
    const float footer = ImGui::GetFrameHeightWithSpacing() * 1.5F;
    std::optional<std::filesystem::path> navigateTo;
    if (ImGui::BeginChild("##SavestateBrowseEntries", ImVec2(0.0F, -footer), true)) {
      for (const auto& entry : mBrowseEntries) {
        std::error_code error;
        const bool folder = entry.is_directory(error);
        const std::string prefix = folder ? std::string(Tr("[folder]")) + " " : std::string();
        const auto label = prefix + PathText(entry.path().filename());
        if (ImGui::Selectable(label.c_str())) {
          if (folder) {
            navigateTo = entry.path();
          } else {
            mLibrary->SetLastState(entry.path());
            mBrowseMode = BrowseMode::None;
            ImGui::CloseCurrentPopup();
          }
        }
      }
    }
    ImGui::EndChild();
    if (navigateTo.has_value()) Navigate(*navigateTo);
    if (mBrowseMode == BrowseMode::Folder && ImGui::Button(Tr("Use this folder"))) {
      if (mLibrary->SetDirectory(mBrowseDirectory, &mFolderError)) {
        mListedAt = {};
        mBrowseMode = BrowseMode::None;
        ImGui::CloseCurrentPopup();
      } else {
        mBrowseError = mFolderError;
      }
    }
    if (mBrowseMode != BrowseMode::None) {
      if (mBrowseMode == BrowseMode::Folder) ImGui::SameLine();
      if (ImGui::Button(Tr("Cancel")) || (!mDetailsOpen &&
          (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) ||
           ImGui::IsKeyPressed(ImGuiKey_Escape, false)))) {
        mBrowseMode = BrowseMode::None;
        ImGui::CloseCurrentPopup();
      }
    }
    if (mBrowseMode != BrowseMode::None) DrawDetails();
    ImGui::EndPopup();
  }

  std::shared_ptr<SavestateLibrary> mLibrary;
  std::vector<SavestateEntry> mEntries;
  std::string mListError;
  std::filesystem::path mListedDirectory;
  std::chrono::steady_clock::time_point mListedAt{};
  std::string mFolderError;
  BrowseMode mBrowseMode = BrowseMode::None;
  bool mCloseBrowser = false;
  std::filesystem::path mBrowseDirectory;
  std::array<char, 1024> mBrowsePathInput{};
  std::vector<std::filesystem::directory_entry> mBrowseEntries;
  std::string mBrowseError;
  std::string mDetailsMessage;
  std::chrono::steady_clock::time_point mDetailsOutcomeWhen{};
  bool mDetailsOpen = false;
  bool mDetailsFailure = false;
  bool mDetailsIsOutcome = false;
  bool mDetailsResetScroll = false;
  int mDetailsPage = 0;
};

} // namespace

std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateSavestatePanel(std::shared_ptr<SavestateLibrary> library) {
  return std::make_shared<SavestatePanel>(std::move(library));
}

} // namespace Oot3dNativeGame
