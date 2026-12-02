#pragma once
#include "fast/oot3d/graphics_settings_window.h"
#include "oot3d_split_screen_join.h"
#include <filesystem>
#include <memory>
namespace Oot3dNativeGame {
// L3+R3 > Game > Split screen: drop-in split screen on or off, player 2's
// file and Steady 30 FPS while split (oot3d_splitscreen_probe.h), all live
// through `join` (this run's drop-in, oot3d_split_screen_join.h: off,
// nothing is offered and a player 2 leaves; the file at the next join; the
// lock at the session's next frame) and written to config/split_screen in
// `config` (the folder of the config/ files) for the next start. Also
// player 2's state and the "Player 2 leaves" button.
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateSplitScreenPanel(std::filesystem::path config, std::shared_ptr<SplitScreenJoin::Control> join);
}
