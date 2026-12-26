#include "oot3d_split_screen_panel.h"
#include "oot3d_split_screen_join.h"
#include "oot3d_splitscreen_probe.h"
#include "fast/oot3d/ui_i18n.h"
#include <imgui.h>
#include <fstream>
#include <string>
#include <system_error>
namespace Oot3dNativeGame {
namespace {
using Fast::Oot3d::UiI18n::Tr;
using Options = SplitScreenProbeOptions;

class SplitScreenPanel final : public Fast::Oot3d::GraphicsSettingsPanelTab {
public:
  SplitScreenPanel(std::filesystem::path config, std::shared_ptr<SplitScreenJoin::Control> join)
      : mConfig(std::move(config)), mText(ReadSplitScreenConfig(mConfig).value_or(std::string())),
        mSetting(ParseSplitScreenProbeOptions(mText)), mJoin(std::move(join)) {}
  const char *Label() const noexcept override { return Tr("Split screen"); }
  const char *Group() const noexcept override { return Fast::Oot3d::kGameSettingsGroup; }

  void Draw() override {
    Options setting = mSetting;
    ImGui::Checkbox(Tr("Drop-in split screen"), &setting.On);
    ImGui::TextWrapped(Tr("A second player joins at any time: when another controller is connected, a note at the "
                          "top of the screen asks them to press A on it. The screen then splits in two, you on the "
                          "left and player 2 on the right with their own game, camera and HUD. Each half shows the "
                          "game's full width with more above and below; in Link's house and the other small houses "
                          "and shops, whose walls end at the 3DS's view, that half zooms in instead, switching as "
                          "the room loads. Holding - for 2 seconds on their controller (a Joy-Con held sideways: +) "
                          "leaves, and the screen is whole again. Off: other controllers are never offered the join."));
    DrawPlayerTwo();
    ImGui::BeginDisabled(!setting.On);
    const char *kFiles[] = {Tr("Copy your active saved file (default)"), Tr("Their own files")};
    int file = setting.PlayerTwoFile == 0U ? 1 : 0;
    if (ImGui::Combo(Tr("Player 2's file"), &file, kFiles, IM_ARRAYSIZE(kFiles)))
      setting.PlayerTwoFile = file == 0 ? kSplitScreenActiveSavedFile : 0U;
    ImGui::TextWrapped(Tr("Default: copy your active Normal/Master Quest slot's LAST SAVED disk file, then start it "
                          "without another file choice. Already-posted saves finish first. Unsaved position and "
                          "gameplay are not cloned or saved for this join; existing shared progress still applies. "
                          "Copies use a private folder and writer; player 2 never writes your files. Their own "
                          "files stay untouched (savedata-p2); they choose one on the file screen. Next join only."));
    if (mJoin && mJoin->SaveFailed.load(std::memory_order_acquire))
      ImGui::TextWrapped(Tr("Saved-file join could not complete. No own-file fallback was used. Check that your active "
                            "file has been saved and is available; the game log names the failure."));
    ImGui::Checkbox(Tr("Steady 30 FPS while split"), &setting.LockThirty);
    ImGui::TextWrapped(Tr("While player 2 plays, both halves show a steady 30 frames a second, every picture held "
                          "the same time, instead of 60 that comes and goes; the game's speed is the same. Your FPS "
                          "setting (L3+R3 > Video) is not changed and comes back when player 2 leaves. Off: split "
                          "screen runs at your FPS setting."));
    ImGui::TextWrapped(Tr("A Joy-Con held sideways: the stick moves, the four buttons are A, B, X and Y where "
                          "they sit, SL/SR are L (target) and R (shield), + or - is START. Hold the stick in "
                          "for the touchscreen's buttons and the D-pad's sides: Y item I, X item II, A Ocarina, "
                          "B View, SL and SR the D-pad's left and right (an adult's boots by default); stick in "
                          "+ (+ or -) opens this menu, which pauses both games. A Joy-Con has no D-pad, so that "
                          "player's HUD shows none."));
    ImGui::EndDisabled();
    if (setting.On != mSetting.On || setting.PlayerTwoFile != mSetting.PlayerTwoFile ||
        setting.LockThirty != mSetting.LockThirty) {
      mSetting = setting;
      // Live: the session reads all three (drop-in and the lock at its next
      // frame, the file at the next join); the file keeps them for the next
      // start.
      if (mJoin != nullptr) {
        mJoin->DropIn.store(mSetting.On, std::memory_order_release);
        mJoin->PlayerTwoFile.store(mSetting.PlayerTwoFile, std::memory_order_release);
        mJoin->LockThirty.store(mSetting.LockThirty, std::memory_order_release);
      }
      mText = UpdateSplitScreenSettingText(mText, mSetting);
      std::error_code code;
      std::filesystem::create_directories(mConfig, code);
      std::ofstream out(mConfig / kSplitScreenConfigName, std::ios::trunc);
      mError = !(out << mText);
    }
    if (mError)
      ImGui::TextWrapped(Tr("Could not write config/%s."), kSplitScreenConfigName);
  }

private:
  // This run's player 2: where they are, and a way out.
  void DrawPlayerTwo() {
    if (mJoin == nullptr || !mJoin->Active.load(std::memory_order_acquire)) return;
    using Phase = SplitScreenJoin::Phase;
    const Phase phase = mJoin->Current.load(std::memory_order_acquire);
    const char *state = mSetting.On ? Tr("not playing") : Tr("off");
    if (phase == Phase::Booting || phase == Phase::Revealing) state = Tr("joining");
    else if (phase == Phase::Playing) state = Tr("playing");
    else if (phase == Phase::Covering || phase == Phase::Closing) state = Tr("leaving");
    ImGui::Text(Tr("Player 2: %s"), state);
    const bool in = phase == Phase::Booting || phase == Phase::Revealing || phase == Phase::Playing;
    ImGui::BeginDisabled(!in);
    if (ImGui::Button(Tr("Player 2 leaves"))) mJoin->LeaveRequested.store(true, std::memory_order_release);
    ImGui::EndDisabled();
  }

  std::filesystem::path mConfig;
  std::string mText;
  Options mSetting;
  bool mError = false;
  std::shared_ptr<SplitScreenJoin::Control> mJoin;
};
} // namespace
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateSplitScreenPanel(std::filesystem::path config, std::shared_ptr<SplitScreenJoin::Control> join) {
  return std::make_shared<SplitScreenPanel>(std::move(config), std::move(join));
}
} // namespace Oot3dNativeGame
