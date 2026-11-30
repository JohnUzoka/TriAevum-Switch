#pragma once
#include "fast/oot3d/graphics_settings_window.h"
#include "oot3d_split_screen_join.h"
#include <filesystem>
#include <memory>
namespace Oot3dNativeGame {
// L3+R3 > Game > Split screen: two players on one console, each in their own
// half with their own game (oot3d_splitscreen_probe.h). Writes
// config/split_screen in `config` (the folder of the config/ files); the game
// reads it at start, so a change applies at the next start. `join`: this
// run's drop-in join (oot3d_split_screen_join.h): player 2's state and the
// "Player 2 leaves" button.
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateSplitScreenPanel(std::filesystem::path config, std::shared_ptr<SplitScreenJoin::Control> join);
}
