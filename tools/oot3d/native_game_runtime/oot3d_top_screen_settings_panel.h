#pragma once

#include "fast/oot3d/graphics_settings_window.h"
#include "oot3d_top_screen_config.h"

#include <filesystem>
#include <memory>

namespace Oot3dNativeGame {

// L3+R3 > HUD: the Interface choice, written to `config`
// (oot3d_saria_interface.h; `bootSaria`, the one this start runs with), and
// the TopScreen HUD settings.
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateTopScreenSettingsPanel(
    std::shared_ptr<TopScreenUiConfigRuntime> runtime,
    std::filesystem::path config, bool bootSaria);

} // namespace Oot3dNativeGame
