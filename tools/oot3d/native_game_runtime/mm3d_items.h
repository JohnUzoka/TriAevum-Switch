#pragma once

#include "three_ds_input.h"

#include <array>
#include <cstdint>

namespace Oot3dNativeGame {

// USA Rev 1 CommonData. Only B varies by form. The four item bytes are
// shared and contain item IDs (not inventory indices), in Y, X, I, II order.
struct Mm3dItems {
    static constexpr uint32_t Common = 0x007751D8;
    static constexpr uint32_t Assignments = Common + 0x152 + 1;
    static constexpr uint32_t Usability = Common + 0x13740 + 1;
    static constexpr uint32_t FormAddress = Common + 0x26;
    static constexpr uint8_t Empty = 0xff;
    std::array<uint8_t, 4> Id{Empty, Empty, Empty, Empty};
    std::array<uint8_t, 4> Disabled{};
    uint8_t Form = Empty;
    uint16_t Rupees = 0;

    template<class Memory>
    static Mm3dItems Read(Memory& memory) {
        Mm3dItems items;
        if (!memory.Read8(FormAddress, &items.Form) || items.Form > 4 ||
            !memory.ReadBytes(Assignments, items.Id) || !memory.ReadBytes(Usability, items.Disabled))
            return {};
        memory.Read16(Common + 0x140, &items.Rupees);
        return items;
    }

    bool Available(unsigned slot) const {
        return Id[slot] != Empty && Disabled[slot] != 0xff;
    }

    static const char* Name(uint8_t id) {
        static constexpr const char* names[] = {
            /* 00 */ "Ocarina", "Bow", "Fire Arrow", "Ice Arrow", "Light Arrow", "Fairy Ocarina",
                     "Bomb", "Bombchu", "Deku Stick", "Deku Nut", "Magic Bean", "Slingshot",
                     "Powder Keg", "Pictograph", "Lens of Truth", "Hookshot",
            /* 10 */ "Fairy Sword", "Hookshot", "Bottle", "Red Potion", "Green Potion", "Blue Potion",
                     "Fairy", "Deku Princess", "Milk", "Half Milk", "Fish", "Bugs", "Blue Fire",
                     "Poe", "Big Poe", "Water",
            /* 20 */ "Hot Water", "Zora Egg", "Gold Dust", "Mushroom", "Seahorse", "Chateau",
                     "Mystery Milk", "Spoiled Milk", "Moon's Tear", "Land Deed", "Swamp Deed",
                     "Mountain Deed", "Ocean Deed", "Room Key", "Letter to Mama", "Letter to Kafei",
            /* 30 */ "Pendant", "Map", "Deku Mask", "Goron Mask", "Zora Mask", "Fierce Deity",
                     "Mask of Truth", "Kafei's Mask", "All-Night", "Bunny Hood", "Keaton Mask",
                     "Garo's Mask", "Romani Mask", "Troupe Leader", "Postman's Hat", "Couple's Mask",
            /* 40 */ "Fairy Mask", "Gibdo Mask", "Don Gero", "Kamaro", "Captain's Hat", "Stone Mask",
                     "Bremen Mask", "Blast Mask", "Mask of Scents", "Giant's Mask", "Fire Arrow",
                     "Ice Arrow", "Light Arrow", "Kokiri Sword", "Razor Sword", "Gilded Sword"
        };
        static_assert(std::size(names) == 0x50);
        if (id < std::size(names)) return names[id];
        if (id == 0x5c) return "Fishing Rod";
        return id == Empty ? "-" : "?";
    }
};

// The Switch profile routes physical L/R through the extra HID channels.
// Use one real guest touch at a time. Never move a held touch between slots.
struct Mm3dItemTouch {
    uint32_t Previous = 0;
    uint32_t Owner = 0;
    uint8_t PressedItem = Mm3dItems::Empty;
    unsigned Ticks = 0;

    void Sample(ThreeDsRecomp::Input::InputFrame& frame, const Mm3dItems& items, bool gameplay) {
        using namespace ThreeDsRecomp::Input;
        constexpr auto left = ButtonMask(Button::Zl);
        constexpr auto right = ButtonMask(Button::Zr);
        constexpr auto music = ButtonMask(Button::DpadLeft);
        constexpr auto shortcuts = left | right | music;
        auto& hid = frame.Hid;
        const auto held = hid.Buttons & shortcuts;
        const auto pressed = held & ~Previous;
        Previous = held;
        if (gameplay) hid.Buttons &= ~shortcuts;
        if (!gameplay || hid.TouchPressed) {
            Owner = Ticks = 0;
            return;
        }
        // The native Ocarina button is independent of the four item slots.
        if (!Owner && (pressed & music)) {
            Owner = music;
            Ticks = 7;
        }
        if (Owner == music) {
            hid.TouchPressed = true;
            hid.TouchX = 27;
            hid.TouchY = 208;
            if (!--Ticks) Owner = 0;
            return;
        }
        if (!Owner && pressed) {
            Owner = (pressed & left) ? left : right;
            PressedItem = items.Id[Owner == left ? 2 : 3];
            Ticks = 4; // Even a quick tap must reach the 30 Hz game update.
        }
        if (!Owner) return;
        const unsigned slot = Owner == left ? 2 : 3;
        if ((!Ticks && !(held & Owner)) || !items.Available(slot) || items.Id[slot] != PressedItem) {
            Owner = Ticks = 0;
            return;
        }
        if (Ticks) --Ticks;
        hid.TouchPressed = true;
        hid.TouchX = 292;
        hid.TouchY = Owner == left ? 27 : 212;
    }
};

} // namespace Oot3dNativeGame
