#pragma once

#include "fast/oot3d/graphics_settings_window.h"
#include "oot3d_lan_multiplayer.h"

#include <memory>

namespace Oot3dNativeGame {

// L3+R3 > Game > Multiplayer: host, search the network, join a found game or
// an address, the players and what is shared (oot3d_lan_multiplayer.h).
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateLanMultiplayerPanel(std::shared_ptr<LanMultiplayer> multiplayer);

} // namespace Oot3dNativeGame
