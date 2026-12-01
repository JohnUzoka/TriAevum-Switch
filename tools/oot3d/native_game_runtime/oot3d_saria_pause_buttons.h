// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface: which of the controller's shoulder pairs change the
// pause pages. L3+R3 > Controls > Shortcuts > "SariaUI pause buttons"
// (config/saria_pause_buttons: "bumpers"; no file = triggers):
//  - Triggers (default): as in Single Screen, the game's L/R stay on the
//    triggers (our default bindings) and change pages; the bumpers keep the
//    I/II slots they use in play (R: I, L: II) and equip to them;
//  - Bumpers (SariaUI's original): the bumpers change pages, ZL equips to I
//    and ZR to II (SariaUI's "L / R Change tab, ZL - Equip to I, ZR - Equip
//    to II").
// The choice swaps the open pages' roles of the game's L/R and ZL/ZR
// (SariaPauseMenuInput::Remap) only while the two pairs sit on the
// controller's two shoulder pairs (the defaults or "Swap shoulders /
// triggers"); with other bindings whatever is bound to the game's L/R
// changes pages. A file of its own, applied at once: the Controls panel
// publishes it, the window reads it on its next input poll.

#include "three_ds_input.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

namespace Oot3dNativeGame {

enum class SariaPauseButtons : std::uint8_t { Triggers, Bumpers };

inline constexpr const char *kSariaPauseButtonsConfigName = "saria_pause_buttons";

inline SariaPauseButtons ParseSariaPauseButtons(const std::string &word) noexcept {
  return word == "bumpers" ? SariaPauseButtons::Bumpers : SariaPauseButtons::Triggers;
}

inline SariaPauseButtons ReadSariaPauseButtons(const std::filesystem::path &config) {
  std::ifstream file(config / kSariaPauseButtonsConfigName);
  std::string word;
  if (file) file >> word;
  return ParseSariaPauseButtons(word);
}

// Writes the choice (removes the file for the default); false if that failed.
inline bool SaveSariaPauseButtons(const std::filesystem::path &config, SariaPauseButtons buttons) {
  std::error_code error;
  if (buttons == SariaPauseButtons::Triggers) {
    std::filesystem::remove(config / kSariaPauseButtonsConfigName, error);
    return !error;
  }
  std::filesystem::create_directories(config, error);
  std::ofstream file(config / kSariaPauseButtonsConfigName, std::ios::trunc);
  file << "bumpers\n";
  return static_cast<bool>(file);
}

// The choice in use; the Controls panel stores it, the input poll reads it.
inline std::atomic<SariaPauseButtons> &LiveSariaPauseButtons() {
  static std::atomic<SariaPauseButtons> buttons{SariaPauseButtons::Triggers};
  return buttons;
}

// The open pages' controls: the controller buttons that change pages (left,
// right) and equip to I / II, and whether the game's L/R and ZL/ZR swap
// roles for that.
struct SariaPauseControls {
  using Button = ThreeDsRecomp::Input::GamepadButton;
  bool Remap = false;
  Button PageLeft = Button::None, PageRight = Button::None, EquipI = Button::None, EquipII = Button::None;
  // SDL's shoulders are the buttons labelled ZL/ZR (oot3d_message_button_glyphs.h).
  bool ShouldersAreZlZr = false;
  // The player's controller is a sideways Joy-Con (NativeA32InputFrame::
  // NoDpad, as the HUD): the prompts name its own buttons.
  bool Sideways = false;
  // The I/II slots read as items I and II on the HUD (the slot bar's R / L,
  // oot3d_saria_pause_slot_letters.h): R and L, or ZR / ZL where
  // `SwappedSlots` (SariaSwappedSlots).
  bool ShoulderSlots = false;
  std::array<bool, 2> SwappedSlots{};
};

// Items I and II's HUD names (SWITCH_PORT.md "Labels R/L", the HUD's
// SetTopScreenSwappedItemLabels): R and L, ZR (I) where the game's ZR is on
// the right shoulder button and ZL (II) where its ZL is on the left one
// (Controls > "Swap shoulders / triggers"). `zl`, `zr`: their bindings.
constexpr std::array<bool, 2> SariaSwappedSlots(ThreeDsRecomp::Input::GamepadButton zl,
                                                ThreeDsRecomp::Input::GamepadButton zr) noexcept {
  using Button = ThreeDsRecomp::Input::GamepadButton;
  return {zr == Button::RightShoulder, zl == Button::LeftShoulder};
}

// `bindings`: the controller buttons of the game's L, R, ZL and ZR. The
// game's ZR is slot I, its ZL slot II.
constexpr SariaPauseControls ResolveSariaPauseControls(const std::array<ThreeDsRecomp::Input::GamepadButton, 4> &bindings,
                                                       SariaPauseButtons choice, bool shouldersAreZlZr) noexcept {
  using Button = ThreeDsRecomp::Input::GamepadButton;
  const Button zl = shouldersAreZlZr ? Button::LeftShoulder : Button::LeftTrigger;
  const Button zr = shouldersAreZlZr ? Button::RightShoulder : Button::RightTrigger;
  const Button l = shouldersAreZlZr ? Button::LeftTrigger : Button::LeftShoulder;
  const Button r = shouldersAreZlZr ? Button::RightTrigger : Button::RightShoulder;
  const auto on = [&](Button pl, Button pr, Button sl, Button sr) {
    return bindings[0] == pl && bindings[1] == pr && bindings[2] == sl && bindings[3] == sr;
  };
  // The pair the game's L/R are on is the other one than chosen.
  const bool remap = choice == SariaPauseButtons::Triggers ? on(l, r, zl, zr) : on(zl, zr, l, r);
  if (remap) return {true, bindings[2], bindings[3], bindings[0], bindings[1], shouldersAreZlZr};
  return {false, bindings[0], bindings[1], bindings[3], bindings[2], shouldersAreZlZr};
}

// A controller button's Switch label.
constexpr std::string_view SwitchButtonLabel(ThreeDsRecomp::Input::GamepadButton button,
                                             bool shouldersAreZlZr) noexcept {
  using Button = ThreeDsRecomp::Input::GamepadButton;
  switch (button) {
  case Button::A: return "A";
  case Button::B: return "B";
  case Button::X: return "X";
  case Button::Y: return "Y";
  case Button::Back: return "-";
  case Button::Guide: return "HOME";
  case Button::Start: return "+";
  case Button::LeftStick: return "LS";
  case Button::RightStick: return "RS";
  case Button::LeftShoulder: return shouldersAreZlZr ? "ZL" : "L";
  case Button::RightShoulder: return shouldersAreZlZr ? "ZR" : "R";
  case Button::LeftTrigger: return shouldersAreZlZr ? "L" : "ZL";
  case Button::RightTrigger: return shouldersAreZlZr ? "R" : "ZR";
  case Button::DpadUp: return "Up";
  case Button::DpadDown: return "Down";
  case Button::DpadLeft: return "Left";
  case Button::DpadRight: return "Right";
  case Button::None: break;
  }
  return "";
}

} // namespace Oot3dNativeGame
