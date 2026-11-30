#include "oot3d_split_screen_panel.h"
#include "oot3d_split_screen_join.h"
#include "oot3d_splitscreen_probe.h"
#include <imgui.h>
#include <fstream>
#include <string>
#include <system_error>
namespace Oot3dNativeGame {
namespace {
using Options = SplitScreenProbeOptions;

class SplitScreenPanel final : public Fast::Oot3d::GraphicsSettingsPanelTab {
public:
  SplitScreenPanel(std::filesystem::path config, std::shared_ptr<SplitScreenJoin::Control> join)
      : mConfig(std::move(config)), mText(ReadSplitScreenConfig(mConfig).value_or(std::string())),
        mSetting(ParseSplitScreenProbeOptions(mText)), mStarted(mSetting), mJoin(std::move(join)) {}
  const char *Label() const noexcept override { return "Split screen"; }
  const char *Group() const noexcept override { return Fast::Oot3d::kGameSettingsGroup; }

  void Draw() override {
    Options setting = mSetting;
    ImGui::Checkbox("Split screen (two players)", &setting.On);
    ImGui::TextWrapped("Player 1 plays in the left half, player 2 in the right, each with their own game, "
                       "camera and HUD. With a controller each, player 1 keeps the console's controls and "
                       "controller 1, and player 2 plays with controller 2. Player 2 drops in at any time: "
                       "A on their controller joins, holding - for 2 seconds leaves (on a Joy-Con held "
                       "sideways: +).");
    DrawPlayerTwo();
    ImGui::BeginDisabled(!setting.On);
    static constexpr const char *kFiles[] = {"Its own files", "A copy of your file 1", "A copy of your file 2",
                                             "A copy of your file 3"};
    int file = setting.PlayerTwoFile;
    if (ImGui::Combo("Player 2's file", &file, kFiles, IM_ARRAYSIZE(kFiles)))
      setting.PlayerTwoFile = static_cast<uint8_t>(file);
    ImGui::TextWrapped("Its own files are kept apart from yours (savedata-p2). A copy of one of yours is "
                       "made again each time player 2 joins; player 2 never writes your files.");
    static constexpr const char *kFills[] = {"Whole picture, with bars", "Taller view", "Zoomed to fill (default)"};
    int fill = static_cast<int>(setting.Layout);
    if (ImGui::Combo("Picture", &fill, kFills, IM_ARRAYSIZE(kFills)))
      setting.Layout = static_cast<Options::Fill>(fill);
    ImGui::Checkbox("Play together (shared progress)", &setting.Link);
    ImGui::TextWrapped("The two games are linked as LAN multiplayer is, inside the console: items, chests and "
                       "quest progress are shared and each player sees the other's Link with their name. "
                       "Meanwhile Multiplayer over Wi-Fi is off.");
    static constexpr const char *kHolds[] = {"A controller each", "A Joy-Con each, held sideways"};
    int hold = static_cast<int>(setting.Holding);
    if (ImGui::Combo("Controllers", &hold, kHolds, IM_ARRAYSIZE(kHolds)))
      setting.Holding = static_cast<Options::Controllers>(hold);
    ImGui::TextWrapped("A Joy-Con held sideways: the stick moves, the four buttons are A, B, X and Y where "
                       "they sit, SL/SR are L (target) and R (shield), + or - is START. Hold the stick in "
                       "for the touchscreen's buttons: Y item I, X item II, A Ocarina, B View; stick in + "
                       "(+ or -) opens this menu, which pauses both games.");
    ImGui::EndDisabled();
    if (!SameSetting(setting, mSetting)) {
      mSetting = setting;
      mText = UpdateSplitScreenSettingText(mText, mSetting);
      std::error_code code;
      std::filesystem::create_directories(mConfig, code);
      std::ofstream out(mConfig / kSplitScreenConfigName, std::ios::trunc);
      mError = !(out << mText);
    }
    ImGui::Separator();
    if (!SameSetting(mSetting, mStarted))
      ImGui::TextWrapped("Applies at the next start of the game.");
    if (mError)
      ImGui::TextWrapped("Could not write config/%s.", kSplitScreenConfigName);
  }

private:
  // This run's player 2 (the join panel): where they are, and a way out.
  void DrawPlayerTwo() {
    if (mJoin == nullptr || !mJoin->Active.load(std::memory_order_acquire)) return;
    using Phase = SplitScreenJoin::Phase;
    const Phase phase = mJoin->Current.load(std::memory_order_acquire);
    const char *state = "waiting for A on their controller";
    if (phase == Phase::Booting || phase == Phase::Revealing) state = "joining";
    else if (phase == Phase::Playing) state = "playing";
    else if (phase == Phase::Covering || phase == Phase::Closing) state = "leaving";
    ImGui::Text("Player 2: %s", state);
    const bool in = phase == Phase::Booting || phase == Phase::Revealing || phase == Phase::Playing;
    ImGui::BeginDisabled(!in);
    if (ImGui::Button("Player 2 leaves")) mJoin->LeaveRequested.store(true, std::memory_order_release);
    ImGui::EndDisabled();
  }

  static bool SameSetting(const Options &a, const Options &b) {
    return a.On == b.On && a.PlayerTwoFile == b.PlayerTwoFile && a.Layout == b.Layout && a.Link == b.Link &&
           a.Holding == b.Holding;
  }

  std::filesystem::path mConfig;
  std::string mText;
  Options mSetting;
  const Options mStarted;
  bool mError = false;
  std::shared_ptr<SplitScreenJoin::Control> mJoin;
};
} // namespace
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateSplitScreenPanel(std::filesystem::path config, std::shared_ptr<SplitScreenJoin::Control> join) {
  return std::make_shared<SplitScreenPanel>(std::move(config), std::move(join));
}
} // namespace Oot3dNativeGame
