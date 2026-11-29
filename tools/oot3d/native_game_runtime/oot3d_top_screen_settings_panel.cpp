#include "oot3d_top_screen_settings_panel.h"
#include "oot3d_saria_interface.h"
#include "oot3d_saria_rumble.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace Oot3dNativeGame {
namespace {

constexpr std::array<const char *, 13> kHudScaleLabels{
    "0.60x", "0.65x", "0.70x", "0.75x", "0.80x", "0.85x", "0.90x",
    "0.95x", "1.00x", "1.05x", "1.10x", "1.15x", "1.20x",
};

int HudScaleIndex(float scale) {
  return std::clamp(
      static_cast<int>(std::lround(
          (scale - kTopScreenHudScaleMinimum) / kTopScreenHudScaleStep)),
      0, static_cast<int>(kHudScaleLabels.size()) - 1);
}

class TopScreenSettingsPanel final
    : public Fast::Oot3d::GraphicsSettingsPanelTab {
public:
  TopScreenSettingsPanel(std::shared_ptr<TopScreenUiConfigRuntime> runtime,
                         std::filesystem::path config, bool bootSaria)
      : mRuntime(std::move(runtime)), mConfig(std::move(config)),
        mBootSaria(bootSaria), mSaria(ReadSariaInterface(mConfig)) {}

  // The TopScreen 2.1.1 HUD and layout.
  [[nodiscard]] const char *Label() const noexcept override {
    return "HUD";
  }

  void Draw() override {
    const auto snapshot = mRuntime->Snapshot();
    if (!mInitialized ||
        snapshot.Revision != mObservedRevision) {
      mDraft = snapshot.Config;
      mObservedRevision = snapshot.Revision;
      mInitialized = true;
    }
    const TopScreenUiConfig frameStartDraft = mDraft;

    ImGui::BeginChild("##HudContent", ImVec2(0.0F, std::max(
        80.0F, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 4.0F)));
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.45F);
    DrawInterface();
    DrawHud();
    ImGui::PopItemWidth();
    ImGui::SeparatorText("Credits");
    ImGui::TextWrapped("HUD and layout from the TopScreen mod by M-1 (gamebanana.com/mods/695893). "
                       "Thanks to the author.");
    ImGui::TextWrapped("SariaUI interface ported from tgacquin's SariaUI "
                       "(github.com/tgacquin/oot3d-sariaui, GPL-2.0-or-later). Thanks to the author.");
    ImGui::EndChild();
    if (mDraft != frameStartDraft) {
      mRuntime->Preview(mDraft);
      const auto preview = mRuntime->Snapshot();
      mDraft = preview.Config;
      mObservedRevision = preview.Revision;
      mDirty = true;
      mStatus = "Live preview";
    }

    if (!mRuntime->Persistent()) {
      ImGui::BeginDisabled();
    }
    if (ImGui::Button("Save TopScreen")) {
      std::string error;
      if (mRuntime->Apply(mDraft, &error)) {
        mObservedRevision = mRuntime->Snapshot().Revision;
        mDirty = false;
        mStatus = "Saved";
      } else {
        mStatus = std::move(error);
      }
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ImGui::SetTooltip("%s", mRuntime->Path().string().c_str());
    ImGui::SameLine();
    if (ImGui::Button("Reload TopScreen")) {
      std::string error;
      if (mRuntime->Reload(&error)) {
        const auto reloaded = mRuntime->Snapshot();
        mDraft = reloaded.Config;
        mObservedRevision = reloaded.Revision;
        mDirty = false;
        mStatus = "Reloaded";
      } else {
        mStatus = std::move(error);
      }
    }
    if (!mRuntime->Persistent()) {
      ImGui::EndDisabled();
      ImGui::TextDisabled(
          "Live preview only; no configuration path is active");
    }

    if (mDirty) {
      ImGui::TextDisabled("Unsaved changes");
    }
    if (!mStatus.empty()) {
      ImGui::TextWrapped("%s", mStatus.c_str());
    }
  }

private:
  // A file, read when the window starts (oot3d_saria_interface.h).
  void DrawInterface() {
    static constexpr const char *kInterfaceLabels[] = {"Single Screen", "SariaUI"};
    ImGui::SeparatorText("Interface");
    int choice = mSaria ? 1 : 0;
    if (ImGui::Combo("Interface", &choice, kInterfaceLabels, IM_ARRAYSIZE(kInterfaceLabels)) &&
        (choice == 1) != mSaria) {
      mSaria = choice == 1;
      mInterfaceError = !SaveSariaInterface(mConfig, mSaria);
    }
    ImGui::TextWrapped("SariaUI is being ported one screen at a time; so far, the title's PRESS START and "
                       "the gameplay HUD (its layout, styling, HD numbers and own button bubbles; your own "
                       "offsets: config/saria_hud.ini, SariaUI's UserHUD keys). Its other screens stay as in "
                       "Single Screen; with SariaUI the HUD scale, margins and magic bar Y below apply to "
                       "Single Screen only. Applies at the next start.");
    if (mSaria != mBootSaria) ImGui::TextUnformatted("Restart required.");
    if (mInterfaceError)
      ImGui::TextWrapped("Could not write config/%s.", kSariaInterfaceConfigName);
    // SariaUI's rumble (oot3d_saria_rumble.h): live once SariaUI is running.
    bool rumble = ReadSariaRumble(mConfig);
    if (ImGui::Checkbox("Rumble (SariaUI)", &rumble)) {
      mRumbleError = !SaveSariaRumble(mConfig, rumble);
      if (mBootSaria) SariaRumbleEnabled().store(rumble);
    }
    ImGui::TextWrapped("Bonks, hits, landings, the Shard of Agony (its icon and sound then stay off), bombs and "
                       "fishing, on a Pro Controller or Joy-Con (a Switch Lite has no motor).");
    if (mRumbleError) ImGui::TextWrapped("Could not write config/%s.", kSariaRumbleConfigName);
  }
  void DrawHud() {
    ImGui::SeparatorText("HUD");
    mDirty |= ImGui::Checkbox("Render HUD", &mDraft.RenderHud);
    mDirty |=
        ImGui::Checkbox("Render D-pad icons", &mDraft.RenderDpadIcons);
    mDirty |=
        ImGui::Checkbox("Render Items hint", &mDraft.RenderItemsHint);
    int scaleIndex = HudScaleIndex(mDraft.HudScale);
    if (ImGui::Combo("HUD scale", &scaleIndex, kHudScaleLabels.data(),
                     static_cast<int>(kHudScaleLabels.size()))) {
      mDraft.HudScale =
          kTopScreenHudScaleMinimum +
          static_cast<float>(scaleIndex) * kTopScreenHudScaleStep;
      mDirty = true;
    }
    if (ImGui::Checkbox("Show minimap", &mDraft.MinimapVisible)) {
      mDirty = true;
    }

    int marginX = mDraft.HudMarginX;
    int marginY = mDraft.HudMarginY;
    int magicBarY = mDraft.MagicBarY;
    if (ImGui::SliderInt("Horizontal margin", &marginX,
                         kTopScreenHudMarginMinimum,
                         kTopScreenHudMarginMaximum)) {
      mDraft.HudMarginX = static_cast<std::int8_t>(marginX);
      mDirty = true;
    }
    if (ImGui::SliderInt("Vertical margin", &marginY,
                         kTopScreenHudMarginMinimum,
                         kTopScreenHudMarginMaximum)) {
      mDraft.HudMarginY = static_cast<std::int8_t>(marginY);
      mDirty = true;
    }
    if (ImGui::SliderInt("Magic bar Y", &magicBarY, 0, 10)) {
      mDraft.MagicBarY = static_cast<std::uint8_t>(magicBarY);
      mDirty = true;
    }

  }
  std::shared_ptr<TopScreenUiConfigRuntime> mRuntime;
  std::filesystem::path mConfig;
  bool mBootSaria = false;
  bool mSaria = false;
  bool mInterfaceError = false;
  bool mRumbleError = false;
  TopScreenUiConfig mDraft;
  std::uint64_t mObservedRevision = 0U;
  bool mInitialized = false;
  bool mDirty = false;
  std::string mStatus;
};

} // namespace

std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateTopScreenSettingsPanel(
    std::shared_ptr<TopScreenUiConfigRuntime> runtime,
    std::filesystem::path config, bool bootSaria) {
  return std::make_shared<TopScreenSettingsPanel>(std::move(runtime), std::move(config),
                                                  bootSaria);
}

} // namespace Oot3dNativeGame
