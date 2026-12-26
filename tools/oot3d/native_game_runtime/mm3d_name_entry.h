#pragma once

#include "three_ds_input.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace Oot3dNativeGame {

// The panel uses Switch touch coordinates. Drawing and hit testing share the
// same rectangles, including the gaps. A held selection must not type a key
// when the panel opens, or confirm a second dialog when the panel closes.
struct Mm3dNameEntry {
    enum class Result { Editing, Confirmed, Cancelled };
    enum Action { Case = 40, Space, Delete, Cancel, Done };
    struct Rect { int X, Y, W, H; };
    static constexpr Rect KeyRect(int key) {
        const int column = key < Case ? key % 10 : (key - Case) * 2;
        return {144 + column * 100, 212 + key / 10 * 78,
                key < Case ? 92 : 192, 68};
    }
    static constexpr int Hit(int x, int y) {
        for (int i = 0; i <= Done; ++i) {
            const auto r = KeyRect(i);
            if (x >= r.X && x < r.X + r.W && y >= r.Y && y < r.Y + r.H)
                return i;
        }
        return -1;
    }
    std::string_view Keys() const {
        return Upper ? "ABCDEFGHIJKLMNOPQRSTUVWXYZ-.'!1234567890"
                     : "abcdefghijklmnopqrstuvwxyz-.'!1234567890";
    }

    Result Poll(uint16_t limit, uint32_t held, bool touching, int x, int y) {
        using namespace ThreeDsRecomp::Input;
        if (!Armed || Closing != Result::Editing) {
            if (!held && !touching) {
                Armed = true;
                return Closing;
            }
            return Result::Editing;
        }
        const auto pressed = [&](Button b) { return (held & ~Previous & ButtonMask(b)) != 0; };
        int key = touching && !WasTouching ? Hit(x, y) : -1;
        if (key < 0) {
            if (pressed(Button::DpadLeft)) Cursor = Cursor / 10 * 10 + (Cursor + 9) % 10;
            if (pressed(Button::DpadRight)) Cursor = Cursor / 10 * 10 + (Cursor + 1) % 10;
            if (pressed(Button::DpadUp)) Cursor = (Cursor + 30) % 40;
            if (pressed(Button::DpadDown)) Cursor = (Cursor + 10) % 40;
            if (pressed(Button::A)) key = Cursor;
            else if (pressed(Button::B)) key = Text.empty() ? Cancel : Delete;
            else if (pressed(Button::Y)) key = Case;
            else if (pressed(Button::X)) key = Space;
            else if (pressed(Button::Select)) key = Cancel;
            else if (pressed(Button::Start)) key = Done;
        }
        Previous = held;
        WasTouching = touching;
        if (key == Cancel) Closing = Result::Cancelled;
        if (key == Done && !Text.empty()) Closing = Result::Confirmed;
        if (key == Case) Upper = !Upper;
        if (key == Delete && !Text.empty()) Text.pop_back();
        if (key == Space && !Text.empty() && Text.size() < limit) Text += ' ';
        if (key >= 0 && key < Case) {
            Cursor = key;
            if (Text.size() < limit) Text += Keys()[key];
        }
        return Result::Editing;
    }

    std::string Text;
    int Cursor = 0;
    bool Upper = true;
    bool Opened = false;
    bool Armed = false;
    bool WasTouching = false;
    uint32_t Previous = 0;
    Result Closing = Result::Editing;
};

} // namespace Oot3dNativeGame
