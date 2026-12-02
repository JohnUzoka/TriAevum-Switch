#pragma once
#include "fast/oot3d/graphics_settings_window.h"
#include <filesystem>
#include <memory>
namespace Oot3dNativeGame {
// Debug menu tab "Video": resolution (dock and handheld) and frame rate,
// saved to `config` (oot3d_video_settings.h) for the next start, the
// performance overlay switch (config/fps_counter, applies at once), the
// performance mode and CPU/GPU/memory clocks (config/cpu_performance,
// gpu_performance, memory_performance; oot3d_switch_performance.h), the
// actor draw distance (config/draw_distance, oot3d_draw_distance_config.h)
// and the texture filter (config/texture_filter, gfx_deko3d_texture_filter.h).
// Loads the overlay flag, the draw distance and the texture filter and applies
// the clock settings when created.
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateVideoSettingsPanel(std::filesystem::path config);
}
