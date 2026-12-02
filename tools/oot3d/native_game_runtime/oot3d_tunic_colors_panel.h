#pragma once
#include "fast/oot3d/graphics_settings_window.h"
#include <filesystem>
#include <memory>
namespace Oot3dNativeGame {
// L3+R3 > Game > Tunic colours: for each tunic the game's colour, a colour of
// the palette or a custom one (oot3d_tunic_colors.h), applied at once and
// kept in config/tunic_colors; in split screen, opened with player 2's chord,
// player 2's (config/tunic_colors_p2), whose default is
// kPlayerTwoDefaultTunicColors (the game's colour a choice of its own).
// `config` is the folder of the config/ files.
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab> CreateTunicColorsPanel(std::filesystem::path config);
} // namespace Oot3dNativeGame
