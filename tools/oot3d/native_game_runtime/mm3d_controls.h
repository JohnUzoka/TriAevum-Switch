#pragma once

#include "mm3d_items.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>

namespace Oot3dNativeGame {

// MM3D USA Rev 1 only. See PORT_NOTES.md for the live AOT trace and
// instruction checks. Never dispatch through the OoT camera or pause hooks.
struct Mm3dControls {
    static constexpr uint32_t PlayUpdate = 0x0014F550;
    static constexpr uint32_t CameraRequest = 0x00206A74;
    static constexpr uint32_t CameraCommit = 0x00206D68;
    static constexpr uint32_t FilePadCheck = 0x005BB854;
    static constexpr std::array Sites{PlayUpdate, CameraRequest, CameraCommit, FilePadCheck};
    static constexpr uint32_t Root = 0x0072F5C0;
    static constexpr uint32_t Active = Root + 4;
    static constexpr uint32_t Opening = Root + 8;
    static constexpr uint32_t Screens = 0x00656B00;
    static constexpr uint32_t FileSelect = 0x006F79DC;
    enum Page : uint8_t { Other, Main, Notebook, Gear, Items, Map, Masks, Ocarina, Files };

    bool Enabled = false;
    bool ItemsEnabled = false;
    Mm3dItems Binds;
    Mm3dItemTouch ItemTouch;
    uint32_t Cursor = ~0U;
    unsigned DragTick = 0, CellX = 0, CellY = 0, SlotY = 0;
    Page DragPage = Other;
    uint32_t FileChecks = 0;
    uint32_t StickUpdates = 0;
    int16_t X = 0, Y = 0;
    bool StartHeld = false;
    bool ConsumeStart = false;
    unsigned TapTicks = 0;
    unsigned CloseTicks = 0;
    uint32_t PreviousMenuButtons = 0;
    Page NextTab = Other;
    unsigned TabTimeout = 0, TabDelay = 0, SongTicks = 0;
    bool GearTap = false;
    bool ConsumeTab = false;

    template<class Memory>
    static uint32_t Read(Memory& memory, uint32_t address) {
        uint32_t word = 0;
        return memory.Read32(address, &word) ? word : 0;
    }

    template<class Memory>
    bool Verify(Memory& memory) {
        Enabled = Read(memory, PlayUpdate) == 0xe92d4070 &&
                  Read(memory, PlayUpdate + 4) == 0xe1a04000 &&
                  Read(memory, CameraRequest - 4) == 0xebff9df9 &&
                  Read(memory, CameraRequest) == 0xe3500001 &&
                  Read(memory, CameraRequest + 4) == 0x158da018 &&
                  Read(memory, CameraCommit - 4) == 0xebff9d3c &&
                  Read(memory, CameraCommit) == 0xe3500001 &&
                  Read(memory, CameraCommit + 8) == 0x0a000000 &&
                  Read(memory, FilePadCheck - 4) == 0xebf0ca81 &&
                  Read(memory, FilePadCheck) == 0xe3500001 &&
                  Read(memory, FilePadCheck + 8) == 0x0a000005 &&
                  Read(memory, Screens + Main * 4) == 0x006f6954 &&
                  Read(memory, Screens + Items * 4) == 0x006f42e0;
        // Verify the equipment initializer and the live slot accessor separately
        // so a layout mismatch never disables the existing camera controls.
        ItemsEnabled = Enabled &&
            Read(memory, 0x15e748) == 0xe59f00a4 &&
            Read(memory, 0x15e7f4) == Mm3dItems::Assignments - 1 &&
            Read(memory, 0x1b0f04) == 0xe59f033c &&
            Read(memory, 0x1b1248) == Mm3dItems::Common &&
            Read(memory, 0x1b0f10) == 0xe5d02026 &&
            Read(memory, 0x1b0f24) == 0xe5d2c740 &&
            Read(memory, 0x1b1258) == Mm3dItems::Usability - 1 &&
            Read(memory, 0x1b0f40) == 0x15d22152;
        return Enabled;
    }

    template<class Memory>
    void UpdateItems(Memory& memory, Page page) {
        Cursor = ~0U;
        if (ItemsEnabled && (page == Items || page == Masks) && !Read(memory, Opening)) {
            const auto menu = Read(memory, Screens + page * 4);
            if (menu >= 0x100000 && menu <= UINT32_MAX - 0x18 && Read(memory, Active) == menu)
                memory.Read32(menu + 0x18, &Cursor);
        }
        Binds = ItemsEnabled && page == Main && !Read(memory, Opening)
            ? Mm3dItems::Read(memory) : Mm3dItems{};
    }

    template<class Memory>
    Page CurrentPage(Memory& memory) const {
        if (!Enabled) return Other;
        const auto active = Read(memory, Active);
        if (active == FileSelect || Read(memory, Opening) == FileSelect) return Files;
        if (!active) return Other;
        for (unsigned page = Main; page <= Ocarina; ++page)
            if (active == Read(memory, Screens + page * 4)) return static_cast<Page>(page);
        return Other;
    }

    static constexpr bool Inventory(Page page) { return page >= Gear && page <= Masks; }

    // One press becomes a short tap of MM3D's own Items tab. Hold the
    // routing decision until release, including the menu opening animation.
    void Sample(ThreeDsRecomp::Input::InputFrame& frame, Page page, bool fullscreen) {
        using namespace ThreeDsRecomp::Input;
        auto& h = frame.Hid;
        X = page == Main ? frame.CStick.X : 0;
        Y = page == Main ? frame.CStick.Y : 0;
        const auto start = ButtonMask(Button::Start);
        const auto select = ButtonMask(Button::Select);
        const auto down = ButtonMask(Button::DpadDown);
        const auto back = ButtonMask(Button::B);
        const auto pressed = h.Buttons & ~PreviousMenuButtons;
        PreviousMenuButtons = h.Buttons;
        const bool held = (h.Buttons & start) != 0;
        // Gear is reached from Main. Close the current tab first and wait
        // for Main to finish opening before injecting its native tab touch.
        if (NextTab != Other) {
            if (!fullscreen || !TabTimeout || h.TouchPressed || (h.Buttons & (start | back)) ||
                (!Inventory(page) && page != Main && page != Other)) {
                NextTab = Other;
            } else {
                --TabTimeout;
                if (page == Main && Binds.Form != Mm3dItems::Empty && ++TabDelay >= 8) {
                    GearTap = NextTab == Gear;
                    TapTicks = 7;
                    NextTab = Other;
                }
            }
        }
        if (!(h.Buttons & select)) ConsumeTab = false;
        if (fullscreen && Inventory(page) && (h.Buttons & select)) ConsumeTab = true;
        if (ConsumeTab) {
            h.Buttons &= ~select;
            if (Inventory(page) && (pressed & select) && !held && !(h.Buttons & back) && !h.TouchPressed &&
                !DragTick && NextTab == Other) {
                NextTab = page == Gear ? Items : Gear;
                TabTimeout = 90;
                TabDelay = 0;
                CloseTicks = 4;
            }
        }
        if (page != Ocarina || h.TouchPressed || (h.Buttons & back)) SongTicks = 0;
        else {
            if (pressed & down) SongTicks = 7;
            h.Buttons &= ~down;
            if (SongTicks) {
                --SongTicks;
                h.TouchX = 292;
                h.TouchY = 222;
                h.TouchPressed = true;
            }
        }
        if (held && !StartHeld && fullscreen && (page == Main || Inventory(page))) {
            ConsumeStart = true;
            if (page == Main) { GearTap = false; TapTicks = 7; } // about 117 ms at 60 guest refreshes/s
            else CloseTicks = 4;
        }
        StartHeld = held;
        if (!held) ConsumeStart = false;
        if (ConsumeStart) h.Buttons &= ~start;
        if (!fullscreen || page != Main) TapTicks = 0;
        if (!fullscreen || !Inventory(page)) CloseTicks = 0;
        if (CloseTicks) {
            --CloseTicks;
            h.Buttons |= ButtonMask(Button::B);
        }
        if (TapTicks) {
            --TapTicks;
            h.TouchX = GearTap ? 27 : 220;
            h.TouchY = GearTap ? 120 : 222;
            h.TouchPressed = true;
        }
        // MM3D-PC's drag gesture, paced by guest refreshes rather than host time.
        const auto left = ButtonMask(Button::Zl), right = ButtonMask(Button::Zr);
        const auto press = h.Buttons & ~ItemTouch.Previous & (left | right);
        if (ItemsEnabled)
            ItemTouch.Sample(frame, Binds, page == Main && Binds.Form != Mm3dItems::Empty &&
                                           !ConsumeStart && !(h.Buttons & (start | select)));
        if (DragPage != page) DragTick = 0;
        if (ItemsEnabled && (page == Items || page == Masks)) {
            h.Buttons &= ~(left | right);
            const unsigned col = Cursor & 255, row = (Cursor >> 8) & 255;
            if (h.TouchPressed || (h.Buttons & (start | select | ButtonMask(Button::B))) || Cursor == ~0U) {
                DragTick = 0;
            } else if (!DragTick && press && col < (page == Items ? 5U : 6U) && row < 4) {
                CellX = page == Items ? 42 + 46 * col : 32 + 40 * col;
                CellY = page == Items ? 32 + 45 * row : 29 + 46 * row;
                SlotY = press & left ? 27 : 212;
                DragPage = page;
                DragTick = 1;
            }
            if (DragTick) {
                const unsigned t = std::clamp(DragTick, 6U, 23U) - 6;
                h.TouchPressed = true;
                h.TouchX = (CellX * (17-t) + 292*t) / 17;
                h.TouchY = (CellY * (17-t) + SlotY*t) / 17;
                if (++DragTick > 29) DragTick = 0;
            }
        }
        if (fullscreen && page == Main && (h.Buttons & select) && !ConsumeStart)
            h.Buttons = (h.Buttons & ~select) | start; // Minus keeps the Notebook available
    }

    template<class Memory>
    void OnBlock(uint32_t pc, uint32_t& result, uint32_t object, Memory& memory) {
        if (!Enabled) return;
        if (pc == FilePadCheck) {
            // Only this caller tests accessory status before entering play.
            // Take its existing continue path. Leave the save option alone.
            if (object == FileSelect && Read(memory, Active) == FileSelect) {
                result = 1;
                ++FileChecks;
            }
            return;
        }
        const bool camera = pc == CameraRequest || pc == CameraCommit;
        if (!camera && pc != PlayUpdate) return;
        if (CurrentPage(memory) != Main || Read(memory, Opening)) return;
        const uint32_t root = Read(memory, Root);
        if (root < 0x100000 || root > UINT32_MAX - 0x170) return;
        const uint32_t game = Read(memory, root + 0x16c);
        if (game != (camera ? object : result) || game < 0x100000 || game > UINT32_MAX - 0x140 || (game & 3) ||
            Read(memory, game + 0x104) != PlayUpdate || ((Read(memory, game + 0x13c) >> 8) & 255) != 4) return;
        if (camera) {
            // Both checks discard the requested mode when the accessory is absent.
            // Let the game choose the mode, including its own locks and recentering.
            result = 1;
            return;
        }
        // The camera reads pad (+0x28) plus the last raw stick pair (+0x58).
        // Without an accessory the game supplies (0.5, 0.5) even at rest.
        // Write a centered sample too so free look can come to a stop.
        if (!memory.IsWritable(game + 0x80, 8)) return;
        constexpr float maximum = ThreeDsRecomp::Input::kNativeStickMaximum;
        const float x = std::clamp(X / maximum, -1.f, 1.f);
        const float y = std::clamp(Y / maximum, -1.f, 1.f);
        const std::array axes{x * 60.f, y * 60.f};
        if (memory.WriteBytes(game + 0x80, std::bit_cast<std::array<uint8_t, 8>>(axes)) && (X || Y))
            ++StickUpdates;
    }
};

} // namespace Oot3dNativeGame
