#pragma once

// L3+R3 > HUD > Interface: "Single Screen" (default) or "SariaUI"
// (config/interface_saria present). SariaUI is a skin over the Single Screen
// (TopScreen) profile: its controls, camera and settings stay, and each
// screen SariaUI has been ported for (oot3d_saria_*.h) is drawn its way
// instead. Its hooks are fixed when the window starts, so a change applies at
// the next start.

#include <filesystem>
#include <fstream>
#include <system_error>

namespace Oot3dNativeGame {

inline constexpr const char *kSariaInterfaceConfigName = "interface_saria";

inline bool ReadSariaInterface(const std::filesystem::path &config) {
  std::error_code error;
  return std::filesystem::exists(config / kSariaInterfaceConfigName, error);
}

// Creates (SariaUI) or removes (Single Screen) the file; false if that failed.
inline bool SaveSariaInterface(const std::filesystem::path &config, bool saria) {
  std::error_code error;
  if (!saria) {
    std::filesystem::remove(config / kSariaInterfaceConfigName, error);
    return !error;
  }
  std::filesystem::create_directories(config, error);
  std::ofstream file(config / kSariaInterfaceConfigName, std::ios::trunc);
  return static_cast<bool>(file);
}

} // namespace Oot3dNativeGame
