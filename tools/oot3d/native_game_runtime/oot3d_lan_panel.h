#pragma once

#include "fast/oot3d/graphics_settings_window.h"
#include "oot3d_lan_multiplayer.h"

#include <memory>

namespace Oot3dNativeGame {

// L3+R3 > Game > Multiplayer (F1 > Game > Multiplayer on PC): while it shows,
// the network is searched and the games found are listed live, each joined
// with one press; Play together joins the game found or hosts; Host a game;
// Join by address folded away as a fallback; in a game, the players and what
// is shared (oot3d_lan_multiplayer.h, oot3d_lan_lobby.h).
std::shared_ptr<Fast::Oot3d::GraphicsSettingsPanelTab>
CreateLanMultiplayerPanel(std::shared_ptr<LanMultiplayer> multiplayer);

} // namespace Oot3dNativeGame
