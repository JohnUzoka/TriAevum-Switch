// Split screen: instance 2 as player 2, its TopScreen profile and its pad
// (oot3d_native_a32_window_player_two.h).
#include "oot3d_native_a32_window_player_two.h"

#include "fast/oot3d/gl_widescreen_menu_policy.h"
#include "oot3d_game_log.h"
#include "oot3d_message_button_glyphs.h"
#include "oot3d_native_block_entry_hooks.h"
#include "oot3d_switch_sticks.h"
#include "oot3d_top_screen_input_cadence.h"
#include "oot3d_top_screen_mod_profile.h"
#include "oot3d_tunic_colors.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <iterator>
#include <string_view>
#include <utility>

#if defined(__SWITCH__)
#include <switch.h>
#endif

namespace Oot3dA32Window {

namespace {
// A HUD build (AfterRefresh) of this long or more is logged with its parts.
constexpr double kSlowHudMs = 20.0;
} // namespace

// One npad (or the handheld) read straight through libnx; nothing elsewhere.
// A lone Joy-Con (single assignment, or dual with its other side absent),
// or any controller with the joycon_test word, is read sideways
// (ReadSplitScreenPad).
struct SplitScreenNpad {
    // joycon_test: read as a lone Joy-Con of that side whatever it is.
    std::optional<Oot3dNativeGame::NativeJoyConSide> TestSide;
    // Its controller number (1-8; 0: player 1's, the handheld with any).
    uint32_t Number = 0U;
    // The last Read: the buttons as the controller reports them (upright),
    // the side it was read sideways as (none: upright), whether HID says it
    // is a lone Joy-Con (not the test word), the side of one in dual
    // assignment (LoneJoyCons switches it) and whether it is connected.
    uint64_t RawButtons = 0U;
    std::optional<Oot3dNativeGame::NativeJoyConSide> Side;
    bool Lone = false;
    Oot3dNativeGame::SplitScreenJoin::JoySide LoneDual = Oot3dNativeGame::SplitScreenJoin::JoySide::None;
    bool Connected = false;
    Oot3dNativeGame::NativeSidewaysJoyConState JoyCon;
    // The last Read's motion sensors (player 2's gyro, SelectPlayerTwoSensor).
    Oot3dNativeGame::SwitchPlayerTwoDevice Motion;
    uint32_t Style = 0U;
    uint32_t Attributes = 0U;
#if defined(__SWITCH__)
    PadState State{};
    // Player 1's with a controller (the console's own controls and npad N
    // together): those two read apart again for the sticks, each stick from
    // the one deflecting it most (MergeSwitchSticks). libnx's padUpdate takes
    // each stick from the handheld unless it rests at exactly (0, 0), which a
    // Lite's never does (oot3d_switch_sticks.h): player 1's Pro Controller
    // on 2 never moved Link or the camera.
    bool Apart = false;
    PadState Handheld{};
    PadState Controller{};
    static Oot3dNativeGame::SwitchSticks Sticks(PadState& pad) {
        Oot3dNativeGame::SwitchSticks sticks;
        padUpdate(&pad);
        if (!padIsConnected(&pad)) return sticks;
        const auto stick = [&pad](u32 index) {
            const HidAnalogStickState state = padGetStickPos(&pad, index);
            return Oot3dNativeGame::SwitchStick{static_cast<int16_t>(std::clamp<s32>(state.x, -32767, 32767)),
                                                static_cast<int16_t>(std::clamp<s32>(state.y, -32767, 32767))};
        };
        sticks.Left = stick(0);
        sticks.Right = stick(1);
        return sticks;
    }
#endif
    SplitScreenNpad(uint64_t idMask, std::optional<Oot3dNativeGame::NativeJoyConSide> testSide)
        : TestSide(testSide),
          // libnx: bit 0x20 the handheld.
          Number(((idMask >> 0x20U) & 1U) == 0U && (idMask & 0xFFU) != 0U
                     ? static_cast<uint32_t>(__builtin_ctzll(idMask & 0xFFU)) + 1U
                     : 0U) {
#if defined(__SWITCH__)
        padInitializeWithMask(&State, idMask);
        Apart = ((idMask >> 0x20U) & 1U) != 0U && (idMask & 0xFFU) != 0U;
        if (Apart) {
            padInitializeWithMask(&Handheld, idMask & ~uint64_t{0xFFU});
            padInitializeWithMask(&Controller, idMask & 0xFFU);
        }
#endif
    }
    Oot3dNativeGame::NativeSwitchPadSample Read() {
        using Oot3dNativeGame::NativeJoyConSide;
        using Oot3dNativeGame::SplitScreenJoin::JoySide;
        Oot3dNativeGame::NativeSwitchPadSample sample;
        std::optional<NativeJoyConSide> side = TestSide;
        RawButtons = 0U;
        Lone = false;
        LoneDual = JoySide::None;
        Connected = false;
        Motion = {};
        Style = Attributes = 0U;
#if defined(__SWITCH__)
        padUpdate(&State);
        if (padIsConnected(&State)) {
            Connected = true;
            sample.Buttons = padGetButtons(&State);
            RawButtons = sample.Buttons;
            const auto clamp = [](s32 value) {
                return static_cast<int16_t>(std::clamp<s32>(value, -32767, 32767));
            };
            const HidAnalogStickState left = padGetStickPos(&State, 0);
            const HidAnalogStickState right = padGetStickPos(&State, 1);
            sample.LeftX = clamp(left.x);
            sample.LeftY = clamp(left.y);
            sample.RightX = clamp(right.x);
            sample.RightY = clamp(right.y);
            if (Apart) {
                const std::array<Oot3dNativeGame::SwitchSticks, 2> sources{Sticks(Handheld), Sticks(Controller)};
                const auto merged = Oot3dNativeGame::MergeSwitchSticks(sources).Sticks;
                sample.LeftX = merged.Left.X;
                sample.LeftY = merged.Left.Y;
                sample.RightX = merged.Right.X;
                sample.RightY = merged.Right.Y;
            }
            const u32 style = padGetStyleSet(&State);
            const u32 attributes = padGetAttributes(&State);
            Style = style;
            Attributes = attributes;
            Motion.FullKey = (style & HidNpadStyleTag_NpadFullKey) != 0U;
            if ((style & HidNpadStyleTag_NpadJoyDual) != 0U) {
                Motion.JoyDualLeft = (attributes & HidNpadAttribute_IsLeftConnected) != 0U;
                Motion.JoyDualRight = (attributes & HidNpadAttribute_IsRightConnected) != 0U;
            }
            Motion.JoyLeft = (style & HidNpadStyleTag_NpadJoyLeft) != 0U;
            Motion.JoyRight = (style & HidNpadStyleTag_NpadJoyRight) != 0U;
            if (style == HidNpadStyleTag_NpadJoyLeft || style == HidNpadStyleTag_NpadJoyRight) {
                Lone = true;
                side = style == HidNpadStyleTag_NpadJoyLeft ? NativeJoyConSide::Left : NativeJoyConSide::Right;
            } else if (Number != 0U && (style & HidNpadStyleTag_NpadJoyDual) != 0U &&
                       hidGetNpadJoyAssignment(static_cast<HidNpadIdType>(HidNpadIdType_No1 + Number - 1U)) ==
                           HidNpadJoyAssignmentMode_Dual) {
                // A Joy-Con without its partner in dual assignment: the
                // pair's style with one side connected. Its buttons and
                // stick are where a lone one's are (upright bits, its own
                // stick): read sideways already.
                const bool leftSide = (attributes & HidNpadAttribute_IsLeftConnected) != 0U;
                const bool rightSide = (attributes & HidNpadAttribute_IsRightConnected) != 0U;
                if (leftSide != rightSide) {
                    Lone = true;
                    LoneDual = leftSide ? JoySide::Left : JoySide::Right;
                    side = leftSide ? NativeJoyConSide::Left : NativeJoyConSide::Right;
                }
            }
        }
#endif
        Side = side;
        Motion.Sideways = side;
        return Oot3dNativeGame::ReadSplitScreenPad(sample, side, JoyCon);
    }
};

namespace {

// libnx HidNpadIdType: No1..No8 are 0..7, the handheld 0x20.
constexpr uint64_t kHandheldIdMask = 1ULL << 0x20U;
constexpr uint64_t kController1IdMask = 1ULL << 0U;

// Player 1's hook groups instance 2 runs (Oot3dNativeBlockEntryHookSources;
// the SariaUI ones exist only with that interface on): HUD, rumble, pause,
// maps, save, songs and the independent file-select/name-entry runtime.
constexpr std::array<std::string_view, 16> kPlayerTwoHookSources{
    "pica_composition",
    "ui_lifecycle",
    "top_screen",
    "top_screen_source_port",
    "top_screen_control_flow_contracts",
    "top_screen_float_load_contracts",
    "top_screen_map_icons",
    "top_screen_item_dispatch",
    "top_screen_input_boundary",
    "saria_hud",
    "saria_rumble",
    "saria_pause",
    "saria_maps",
    "saria_save",
    "saria_songs",
    "saria_files",
};

} // namespace

SplitScreenSeats::SplitScreenSeats(Config config) : mConfig(std::move(config)) {
#if defined(__SWITCH__)
    // Lone Joy-Cons are held sideways (SDL's init sets it too; put back when
    // the seats go).
    HidNpadJoyHoldType hold = HidNpadJoyHoldType_Vertical;
    if (R_SUCCEEDED(hidGetNpadJoyHoldType(&hold))) mHoldTypeBefore = static_cast<int>(hold);
    hidSetNpadJoyHoldType(HidNpadJoyHoldType_Horizontal);
#endif
    if (mConfig.JoyCons) {
        mPlayerOne = std::make_unique<SplitScreenNpad>(kController1IdMask, std::nullopt);
#if defined(__SWITCH__)
        // One Joy-Con per player: the pairs on controllers 1 and 2 become
        // lone Joy-Cons (the right one takes the next free number), held
        // sideways. Nothing happens to other controllers.
        hidSetNpadJoyAssignmentModeSingleByDefault(HidNpadIdType_No1);
        hidSetNpadJoyAssignmentModeSingleByDefault(HidNpadIdType_No2);
#endif
    } else {
        mPlayerOne = std::make_unique<SplitScreenNpad>(kHandheldIdMask, std::nullopt);
    }
}

SplitScreenSeats::~SplitScreenSeats() {
#if defined(__SWITCH__)
    // As at the game's start (what the HOME menu and the next application
    // expect): the lone Joy-Cons switched back to dual (nothing to merge:
    // none was a pair), with Joy-Cons the pairs joined again, the hold type.
    // Not logged: the split log goes before the seats.
    const uint8_t switched = mLoneJoyCons.Release();
    for (uint32_t index = 0U; index < 8U; ++index) {
        if (switched & (1U << index))
            hidSetNpadJoyAssignmentModeDual(static_cast<HidNpadIdType>(HidNpadIdType_No1 + index));
    }
    if (mConfig.JoyCons) {
        hidSetNpadJoyAssignmentModeDual(HidNpadIdType_No1);
        hidSetNpadJoyAssignmentModeDual(HidNpadIdType_No2);
        hidMergeSingleJoyAsDualJoy(HidNpadIdType_No1, HidNpadIdType_No2);
    }
    if (mHoldTypeBefore >= 0) hidSetNpadJoyHoldType(static_cast<HidNpadJoyHoldType>(mHoldTypeBefore));
#endif
}

void SplitScreenSeats::Switch(uint32_t number, Oot3dNativeGame::SplitScreenJoin::Assignment change,
                              Oot3dNativeGame::SplitScreenJoin::JoySide side) {
    using Oot3dNativeGame::SplitScreenJoin::Assignment;
    using Oot3dNativeGame::SplitScreenJoin::JoySide;
    if (change == Assignment::Keep) return;
    unsigned rc = 0U;
#if defined(__SWITCH__)
    const auto id = static_cast<HidNpadIdType>(HidNpadIdType_No1 + number - 1U);
    // Single: that side stays on this number (its other side is absent).
    rc = change == Assignment::Single
             ? hidSetNpadJoyAssignmentModeSingle(
                   id, side == JoySide::Left ? HidNpadJoyDeviceType_Left : HidNpadJoyDeviceType_Right)
             : hidSetNpadJoyAssignmentModeDual(id);
#endif
    if (!mConfig.Log) return;
    char text[192];
    if (change == Assignment::Single)
        std::snprintf(text, sizeof(text),
                      "splitscreen_probe: controller %u: a lone %s Joy-Con used alone; single assignment, held "
                      "sideways (rc=0x%X)",
                      number, side == JoySide::Left ? "left" : "right", rc);
    else
        std::snprintf(text, sizeof(text), "splitscreen_probe: controller %u: dual assignment again (rc=0x%X)", number,
                      rc);
    mConfig.Log(text);
}

void SplitScreenSeats::ReleaseJoyCons() {
    const uint8_t switched = mLoneJoyCons.Release();
    for (uint32_t index = 0U; index < 8U; ++index)
        if (switched & (1U << index))
            Switch(index + 1U, Oot3dNativeGame::SplitScreenJoin::Assignment::Dual,
                   Oot3dNativeGame::SplitScreenJoin::JoySide::None);
}

Oot3dNativeGame::SplitScreenJoin::Pads SplitScreenSeats::Poll(double now, uint8_t watched, bool offering) {
#if defined(__SWITCH__)
    // The connections: a style set per npad in HID's shared memory (no
    // service call), looked at four times a second.
    if (mLookedAt < 0.0 || now - mLookedAt >= 0.25) {
        mLookedAt = now;
        mPadsSeen.Handheld = hidGetNpadStyleSet(HidNpadIdType_Handheld) != 0U;
        uint8_t connected = 0U;
        for (uint32_t index = 0U; index < 8U; ++index) {
            if (hidGetNpadStyleSet(static_cast<HidNpadIdType>(HidNpadIdType_No1 + index)) != 0U)
                connected |= static_cast<uint8_t>(1U << index);
        }
        mPadsSeen.Connected = connected;
    }
#endif
    auto pads = mPadsSeen;
    pads.Pressed = 0U;
    pads.Lone = 0U;
    mButtons = {};
    for (uint32_t index = 0U; index < 8U; ++index) {
        const auto bit = static_cast<uint8_t>(1U << index);
        const uint32_t number = index + 1U;
        if (!(watched & bit)) {
            // Not read now (another plays, or player 1's): its time alone
            // starts again when it is; a switched one goes back to dual once
            // it is gone.
            Oot3dNativeGame::SplitScreenJoin::NpadLook look;
            look.Connected = (mPadsSeen.Connected & bit) != 0U;
            Switch(number, mLoneJoyCons.Step(number, now, look, false), Oot3dNativeGame::SplitScreenJoin::JoySide::None);
            continue;
        }
        auto &pad = mPads[index];
        // joycon_test: any controller that may be player 2's.
        if (pad == nullptr) pad = std::make_unique<SplitScreenNpad>(1ULL << index, mConfig.JoyConTest);
        auto &buttons = mButtons[index];
        buttons.Pad = pad->Read();
        // Each frame for the watched ones (a disconnect is seen at once).
        if (pad->Connected) mPadsSeen.Connected |= bit;
        else mPadsSeen.Connected &= static_cast<uint8_t>(~bit);
        pads.Connected = mPadsSeen.Connected;
        if (pad->RawButtons != 0U) pads.Pressed |= bit;
        if (pad->Lone && !mConfig.JoyCons) pads.Lone |= bit;
        // A lone side in dual assignment, used alone while it may join:
        // single assignment (controller 1 only beside the console's own
        // controls, else it is player 1's).
        Oot3dNativeGame::SplitScreenJoin::NpadLook look;
        look.Connected = pad->Connected;
        look.LoneDual = pad->LoneDual;
        look.Buttons = pad->RawButtons;
        const bool may = offering && (index != 0U || mPadsSeen.Handheld);
        Switch(number, mLoneJoyCons.Step(number, now, look, may), pad->LoneDual);
        // Until then its buttons join nothing (its switching press does).
        const bool pending = mLoneJoyCons.Pending(number);
        const auto seat = Oot3dNativeGame::ResolveSplitScreenSeatButtons(buttons.Pad, pad->Side.has_value());
        buttons.Join = seat.Join && !pending;
        buttons.Leave = seat.Leave && !pending;
    }
    return pads;
}

SplitScreenSeats::Buttons SplitScreenSeats::Read(uint32_t number) const noexcept {
    return number >= 1U && number <= 8U ? mButtons[number - 1U] : Buttons{};
}

Oot3dNativeGame::NativeSwitchPadSample SplitScreenSeats::PlayerOnePad(std::uint8_t controllers) {
    // The handheld with player 1's controller (made again when it changes).
    if (!mConfig.JoyCons && controllers != mPlayerOneControllers) {
        mPlayerOneControllers = controllers;
        mPlayerOne = std::make_unique<SplitScreenNpad>(kHandheldIdMask | controllers, std::nullopt);
    }
    return mPlayerOne->Read();
}

namespace {
// The side controller `number` was last read sideways as (none: upright or
// never read).
std::optional<Oot3dNativeGame::NativeJoyConSide> SeenSide(
    const std::array<std::unique_ptr<SplitScreenNpad>, 8> &pads, uint32_t number) {
    if (number < 1U || number > 8U || pads[number - 1U] == nullptr) return std::nullopt;
    return pads[number - 1U]->Side;
}
} // namespace

std::string SplitScreenSeats::Name(uint32_t number) const {
    if (SeenSide(mPads, number).has_value()) return "A Joy-Con (held sideways)";
    return "Controller " + std::to_string(number);
}

std::string_view SplitScreenSeats::LeaveKey(uint32_t number) const noexcept {
    // A lone Joy-Con's own button: the right one's +, the left one's −.
    return SeenSide(mPads, number) == Oot3dNativeGame::NativeJoyConSide::Right ? "+" : "-";
}

bool SplitScreenSeats::ReadSideways(uint32_t number) const noexcept { return SeenSide(mPads, number).has_value(); }

SplitScreenPlayerTwo::SplitScreenPlayerTwo(Config config)
    : mConfig(std::move(config)),
      mSariaHud(mConfig.Saria.value_or(Oot3dNativeGame::SariaHud::Resolve())) {
    if (mConfig.ActiveSavedJoin) mSavedBoot.emplace(*mConfig.ActiveSavedJoin);
    if (mConfig.Pad) {
        mPad = std::make_unique<Npad>(1ULL << (mConfig.PadNumber - 1U), mConfig.JoyConTest);
#if defined(__SWITCH__)
        mSixAxis.emplace(mConfig.PadNumber);
#endif
    }
    if (mConfig.Saria.has_value()) {
        // Its pages: player 1's art, the item preview at the half's scale,
        // the page title only over the header on a tall/zoom half.
        if (mConfig.SariaPauseArt != nullptr) mSariaPause.ShareArt(*mConfig.SariaPauseArt);
        mConfig.SariaPauseArt = nullptr;
        if (mConfig.SariaFilesArt != nullptr) mSariaFiles.ShareArt(*mConfig.SariaFilesArt);
        mConfig.SariaFilesArt = nullptr;
        mSariaPause.SetPreviewViewScale(mConfig.SariaPreviewViewScale);
        mSariaPause.SetSplitHalf(mConfig.SariaSplitHalf);
    }
    if (mConfig.TallPresentation.has_value()) {
        mProjection.Projection.Presentation = *mConfig.TallPresentation;
        mProjection.Projection.FovMultiplier = mConfig.FovMultiplier;
    }
    // The right stick as player 1's TopScreen aim (PollNativeA32Input's).
    const auto aim = Oot3dNativeGame::ResolveTopScreenCStickAimPolicy(mConfig.TopScreenSettings);
    mAim.RightStickScale = aim.SpeedMultiplier;
    mAim.RightStickSmoothingCoefficient =
        Oot3dNativeGame::ResolveTopScreenCStickSmoothingCoefficient(mConfig.TopScreenSettings.FreeCameraSmoothing);
    mAim.RightStickInvertX = aim.InvertX;
    mAim.RightStickInvertY = aim.InvertY;
    mTopScreenInput.LogPrefix = "player 2: ";
    mTopScreenInput.AssignDpadItem = [this](bool child, std::size_t direction, std::uint8_t slot) {
        Oot3dNativeGame::AssignTopScreenDpadItem(mConfig.TopScreenSettings, child, direction, slot);
        ApplyTopScreenSettings();
    };
    mTopScreenInput.ToggleMinimap = [this] {
        mConfig.TopScreenSettings.MinimapVisible = !mConfig.TopScreenSettings.MinimapVisible;
        ApplyTopScreenSettings();
    };
}

SplitScreenPlayerTwo::~SplitScreenPlayerTwo() {
#if defined(__SWITCH__)
    // Its instance's thread is over: the sensor, if still running, stops.
    if (mSixAxis.has_value()) {
        if (auto line = mSixAxis->Stop("player 2 left")) Oot3dNativeGame::WriteGameLog(std::move(*line));
    }
#endif
}

bool SplitScreenUiComposition::TakeCommandListCompositionSpans(
    uint32_t commandListAddress, uint32_t commandListSize,
    std::vector<Oot3dNativeGame::Oot3dPicaCommandListCompositionSpan>& spans, std::string* error) {
    if (!mTracker.TakeCommandListCompositionSpans(commandListAddress, commandListSize, spans, error)) return false;
    std::erase_if(spans, [](const Oot3dNativeGame::Oot3dPicaCommandListCompositionSpan& span) {
        return span.Attribution.Layer != Oot3dNativeGame::Oot3dPicaCompositionLayer::Ui;
    });
    return true;
}

bool SplitScreenUiComposition::TakeCommandListPassSpans(
    uint32_t commandListAddress, uint32_t commandListSize,
    std::vector<Oot3dNativeGame::Oot3dPicaCommandListCompositionSpan>& spans) {
    // The tracker's pass spans are consumed (else they pile up to its
    // limit) and none is handed on: they are world.
    mTracker.TakeCommandListPassSpans(commandListAddress, commandListSize, spans);
    spans.clear();
    return false;
}

void SplitScreenPlayerTwo::Install(Oot3dNativeGame::NativeHeadlessInstanceConfig& instance) {
#if defined(OOT3D_MM3D_BUILD)
    static_cast<void>(instance);
    return;
#else
    // Its frustum: the half's 8:9 shape (only the frustum PC; its actor
    // culling stays the game's own).
    if (mConfig.TallPresentation.has_value()) mBlockEntryPcs.push_back(kMtx4x4BuildFrustum);
    // Rumble belongs to the player's controller, not its selected interface.
    mProjection.SariaRumble = &mSariaRumble;
    mProjection.ScaleDamage = false;
    mBlockEntryPcs.push_back(Oot3dNativeGame::SariaRumble::kHealthChangePc);
    if (!mConfig.TopScreen) {
        const auto& rumblePcs = Oot3dNativeGame::SariaRumble::kHookPcs;
        mBlockEntryPcs.insert(mBlockEntryPcs.end(), rumblePcs.begin(), rumblePcs.end());
    }
    if (mConfig.TopScreen) {
        Oot3dNativeGame::Oot3dBlockEntryHookOptions options;
        options.TopScreen = true;
        options.SariaInterface = mConfig.Saria.has_value();
        for (const auto& hook : Oot3dNativeGame::Oot3dNativeBlockEntryHookSources(options)) {
            if (std::find(kPlayerTwoHookSources.begin(), kPlayerTwoHookSources.end(), hook.Source) !=
                kPlayerTwoHookSources.end())
                mBlockEntryPcs.push_back(hook.Pc);
        }
    }
    // The LAN link's ghosts: their hooks (player 1's base and
    // pica_composition hooks, already in the list).
    if (mConfig.Lan != nullptr) {
        mProjection.Wallet = mConfig.Lan.get();
        const auto walletPcs = Oot3dNativeGame::LanWallet::HookPcs();
        mBlockEntryPcs.insert(mBlockEntryPcs.end(), walletPcs.begin(), walletPcs.end());
        const auto& buttonPcs = Oot3dNativeGame::LanPuzzles::kButtonHookPcs;
        mBlockEntryPcs.insert(mBlockEntryPcs.end(), buttonPcs.begin(), buttonPcs.end());
        const auto blockPcs = Oot3dNativeGame::LanSettledBlocks::HookPcs();
        mBlockEntryPcs.insert(mBlockEntryPcs.end(), blockPcs.begin(), blockPcs.end());
        static const auto hitPcs = Oot3dNativeGame::CopiedEnemyHits::Runtime::HookPcs();
        mBlockEntryPcs.insert(mBlockEntryPcs.end(), hitPcs.begin(), hitPcs.end());
        const auto ghostPcs = Oot3dNativeGame::LinkGhostRuntime::HookPcs();
        mBlockEntryPcs.insert(mBlockEntryPcs.end(), ghostPcs.begin(), ghostPcs.end());
    }
    std::sort(mBlockEntryPcs.begin(), mBlockEntryPcs.end());
    mBlockEntryPcs.erase(std::unique(mBlockEntryPcs.begin(), mBlockEntryPcs.end()), mBlockEntryPcs.end());
    if (mBlockEntryPcs.empty()) return;
    instance.BlockEntry = {&ApplyNativeWidescreenProjectionPolicy, &mProjection, mBlockEntryPcs};
    if (!mConfig.TopScreen) return;
    // Its composition tracker on its hooks; the domain flips to Ui at its HUD
    // phase (the policy's UI lifecycle observation) and back before each
    // refresh (Input).
    mProjection.PicaCompositionTracker = &mComposition;
    mProjection.PicaCompositionDomain = &mCompositionDomain;
    instance.PicaCompositionDomain = &mCompositionDomain;
    instance.PicaCompositionProvider = &mUiComposition;
    auto blocks = BuildTopScreenHookBlocks();
#if defined(OOT3D_WHOLE_AOT_PRODUCT_MODE)
    // The product's source port (player 1's lists, checked against the title
    // module's block starts by player 1's setup).
    mObservableExitPcs = std::move(blocks.ObservableExits);
    std::sort(mObservableExitPcs.begin(), mObservableExitPcs.end());
    mObservableExitPcs.erase(std::unique(mObservableExitPcs.begin(), mObservableExitPcs.end()),
                             mObservableExitPcs.end());
    mDispatch.ProductTopScreenBlocks = std::move(blocks.Product);
    instance.NativeBlock = {&ExecuteProductTopScreenHook, &mDispatch};
#endif
    instance.Mounted = [this](Oot3dNativeGame::NativeA32Process& process, std::string* error) {
        return Mounted(process, error);
    };
#endif
}

void SplitScreenPlayerTwo::Attach(Oot3dNativeGame::NativeHeadlessInstance& instance,
                                  Oot3dNativeGame::NativeGuestPicaView* view) {
    mView = view;
    auto& memory = instance.Process().Memory();
    mProjection.TraceMemory = &memory;
    if (mConfig.Lan != nullptr) {
        mProjection.LinkGhost = &mGhosts.emplace(instance.Process().Memory());
        mConfig.Lan->AttachGhosts(&*mGhosts);
    }
    if (!mConfig.TopScreen || view == nullptr) return;
    auto& bridge = mBridge.emplace(memory);
    bridge.SetTopScreenConfig(mConfig.TopScreenSettings);
    bridge.SetTopScreenUiAtlasAvailable(mConfig.UiAtlasAvailable);
    bridge.SetVersionChoiceRevealRequired(true);
    bridge.SetSariaHud(mConfig.Saria.has_value() ? &mSariaHud : nullptr);
    // Its song list replaces Single Screen's song lane and browser.
    bridge.SetSariaSongs(mConfig.Saria.has_value() ? &mSariaSongs : nullptr);
    auto& pauseTransaction = mPauseTransaction.emplace(memory);
    auto& systemPage = mSystemPage.emplace(memory);
    auto& itemDescription = mItemDescription.emplace(memory);
    // The widened Items page, as player 1's: its pages go on the half's
    // 400-unit placed-UI canvas, where the widened page fits whole.
    auto& wideItems = mWideItems.emplace(memory);
    // Player 1's dispatcher wiring (oot3d_native_a32_window_setup.cpp) with
    // this object's state.
    mDispatch.BlockEntry = &ApplyNativeWidescreenProjectionPolicy;
    mDispatch.BlockEntryUser = &mProjection;
    mDispatch.BlockEntryPcs = mBlockEntryPcs;
    mDispatch.Memory = &memory;
    mDispatch.TopScreenUiProfile = true;
    mDispatch.TopScreenPausePageRedrawActive = &mProjection.TopScreenPausePageRedrawActive;
    mDispatch.UiLifecycleBridge = &bridge;
    mDispatch.TopScreenPauseProjection = &bridge.TopScreenPauseProjection();
    mDispatch.TopScreenConfig = &mConfig.TopScreenSettings;
    mDispatch.PauseTransaction = &pauseTransaction;
    mDispatch.SystemPage = &systemPage;
    mDispatch.ItemDescription = &itemDescription;
    mDispatch.WideItems = &wideItems;
    Oot3dNativeGame::ApplyTopScreenFreeCameraConfig(mDispatch.TopScreenCamera.Camera, mConfig.TopScreenSettings);
    mProjection.TopScreenUiProfile = true;
    mProjection.TopScreenConfig = mConfig.TopScreenSettings;
    mProjection.UiLifecycleBridge = &bridge;
    mProjection.TopScreenInput = &mDispatch.TopScreenInput;
    mProjection.TopScreenInputClock = &mDispatch.TopScreenInputClock;
    mProjection.TopScreenItems = &mDispatch.TopScreenItems;
    mProjection.ObservedExitPc = &mDispatch.ObservedExitPc;
    mProjection.TopScreenPauseTargetRoute = &mDispatch.TopScreenPauseRoute;
    mProjection.TopScreenTouchCoordinateRoute = &mDispatch.TopScreenTouchCoordinateRoute;
    mProjection.WholeAotObservableExitPcs = mObservableExitPcs;
    mProjection.PauseTransaction = &pauseTransaction;
    mProjection.SystemPage = &systemPage;
    mProjection.ItemDescription = &itemDescription;
    if (mConfig.Saria.has_value()) {
        // SariaUI's HUD, pages (routed at the System page's boundary) and
        // song list (at the same boundary when the pages are not open).
        mProjection.SariaHud = &mSariaHud;
        mProjection.SariaPause = &mSariaPause;
        mProjection.SariaSongs = &mSariaSongs;
        mProjection.SariaFiles = &mSariaFiles;
        mDispatch.SariaPause = &mSariaPause;
        mDispatch.SariaSongs = &mSariaSongs;
        mDispatch.SariaFiles = &mSariaFiles;
    }
    // Its pause textures through player 1's TopScreen texture pack, on this
    // thread's drains (the runtime is made once the view is attached).
    if (mConfig.TexturePack != nullptr)
        view->SetTexturePayloadTransform(
            [this](const Oot3dNativeGame::Oot3dPicaTextureState& texture, std::span<std::uint8_t> payload) {
                if (mTextureOverrides.has_value()) mTextureOverrides->Transform(texture, payload);
            });
}

bool SplitScreenPlayerTwo::Mounted(Oot3dNativeGame::NativeA32Process& process, std::string* error) {
    if (!mBridge.has_value()) return true;
    // As player 1's ApplySelectedUiProfile, before its guest runs.
    Oot3dNativeGame::TopScreenLayoutApplyStats layout;
    std::string patchError;
    // SariaUI's pause pages keep their native layout.
    if (!Oot3dNativeGame::ApplyTopScreenVerifiedLayout(process.Memory(), &layout, &patchError,
                                                       !mConfig.Saria.has_value()) ||
        (layout.WordsChanged != 0U &&
         !Oot3dNativeGame::RebindTopScreenVerifiedRuntimeGeometry(process.Memory(), nullptr, &patchError))) {
        if (error != nullptr) *error = "player 2's TopScreen layout: " + patchError;
        return false;
    }
    // Its UI textures and song text through the view's physical memory.
    const auto* memory = mView->MemoryView();
    if (memory == nullptr) {
        if (error != nullptr) *error = "player 2's view has no memory view";
        return false;
    }
    auto& textures = mTextures.emplace(*memory, mConfig.TexturePack);
    textures.SetCustomTextureSource(mConfig.CustomTextures);
    auto& ocarinaText = mOcarinaText.emplace(process.Memory(), textures);
    mDispatch.OcarinaText = &ocarinaText;
    mProjection.OcarinaText = &ocarinaText;
    // SariaUI's styled HUD textures in front, as player 1's (without them
    // its hearts, magic, rupees and counts drew nothing).
    const oot3d::ui::UiTextureProvider* uiTextures = &ocarinaText;
    if (mConfig.Saria.has_value()) {
        auto& styled = mSariaTextures.emplace(ocarinaText);
        styled.SetStyle(mConfig.Saria->Hud.Style);
        uiTextures = &styled;
    }
    if (mConfig.UiBackend != nullptr) mRenderer.emplace(*mConfig.UiBackend, uiTextures);
    if (mConfig.TexturePack != nullptr) mTextureOverrides.emplace(*mConfig.TexturePack, *memory);
    return true;
}

void SplitScreenPlayerTwo::ApplyTopScreenSettings() {
    if (mBridge.has_value()) mBridge->SetTopScreenConfig(mConfig.TopScreenSettings);
    mProjection.TopScreenConfig = mConfig.TopScreenSettings;
}

Oot3dNativeGame::NativeA32InputFrame SplitScreenPlayerTwo::ReadPad() {
#if defined(__SWITCH__)
    mMotionLogSample = {};
    mMotionLogSample.Diagnostics.emplace();
    mMotionLogSample.Diagnostics->State.Controller = mConfig.PadNumber;
#endif
    if (!PadLive()) return {};
    const auto pad = mPad->Read();
    auto config = mConfig.Controls != nullptr ? mConfig.Controls->Snapshot().Config
                                              : Oot3dNativeGame::NativeControlDefaults();
    // Player 1's aim settings; its gyro calibration is player 1's
    // controller's, not this one's.
    config.GyroscopeBiasDegreesPerSecond = {};
    auto host = Oot3dNativeGame::MapNativeSwitchPadHostInput(config, pad);
#if defined(__SWITCH__)
    // Its gyro: its own controller's sensor (never player 1's or the
    // handheld's), while aim.source reads controller motion, until it leaves.
    const char* off = mLeaving.load(std::memory_order_relaxed) ? "player 2 leaves"
                      : !config.ControllerEnabled             ? "controller input off"
                      : !Oot3dNativeGame::AimUsesControllerMotion(config.NativeAimSource)
                          ? "aim.source without controller motion"
                          : nullptr;
    const auto sensor = Oot3dNativeGame::SelectPlayerTwoSensor(mPad->Motion, config.GyroJoyCon);
    auto motion = mSixAxis->Read(sensor, off, true);
    for (auto& line : motion.Lines) Oot3dNativeGame::WriteGameLog(std::move(line));
    // Another sensor of the same controller: the pose re-aligned, the
    // automatic aim's owner kept (as player 1's).
    if (motion.SensorChanged) mMotion.ResetSensor();
    host.ControllerMotion = motion.Motion;
#endif
    auto frame = Oot3dNativeGame::MapNativeControlInput(config, host, mAim, &mRightStick, true, &mMotion);
#if defined(__SWITCH__)
    auto &sample = mMotionLogSample;
    auto &d = *sample.Diagnostics;
    auto &s = d.State;
    sample.Wanted = off == nullptr;
    sample.ControllerInstance = static_cast<int32_t>(mConfig.PadNumber);
    sample.Available = sensor.Source;
    sample.Running = motion.Running;
    sample.StartResult = motion.StartResult;
    sample.SamplesAdded = motion.Read.SamplesAdded;
    sample.GyroscopeValid = motion.Motion.GyroscopeValid;
    sample.Restarted = motion.Restarted;
    sample.PhysicalAim = motion.Motion.GyroscopeValid &&
        (config.NativeAimSource == Oot3dNativeGame::NativeMotionSource::ControllerGyroscope ||
         config.NativeAimSource == Oot3dNativeGame::NativeMotionSource::ControllerMotion ||
         (config.NativeAimSource == Oot3dNativeGame::NativeMotionSource::Automatic && !mMotion.Active));
    sample.GyroJoyCon = config.GyroJoyCon;
    s.Style = mPad->Style;
    s.PadAttributes = mPad->Attributes;
    s.Sideways = !mPad->Side ? -1 : *mPad->Side == Oot3dNativeGame::NativeJoyConSide::Left ? 0 : 1;
    s.ControllerEnabled = config.ControllerEnabled;
    s.AimSource = config.NativeAimSource;
    s.GyroscopeSensitivity = config.ControllerGyroscopeSensitivity;
    s.AccelerometerSensitivity = config.ControllerAccelerometerSensitivity;
    s.InvertX = config.NativeAimInvertX;
    s.InvertY = config.NativeAimInvertY;
    s.InFocus = motion.InFocus;
    s.HandleValid = motion.HandleValid;
    s.Handle = motion.Handle;
    s.HandleResult = motion.HandleResult;
    s.RestartStopResult = motion.RestartStopResult;
    s.RestartStartResult = motion.RestartStartResult;
    s.Stale = motion.Read.Stale;
    s.ReadPresent = motion.Read.Count != 0;
    s.Connected = motion.Read.Newest.Connected;
    s.ConvertedValid = motion.Motion.GyroscopeValid;
    s.MappedValid = frame.Hid.GyroscopeValid;
    s.Owner = mMotion.AutomaticOwner;
    s.VirtualActive = mMotion.Active;
    s.PhysicalBase = mMotion.Composition.Initialized && mMotion.Composition.PhysicalBase;
    d.Read = motion.Read;
    d.Converted = motion.Motion;
    d.Mapped = frame.Hid;
    d.Final = frame.Hid;
    s.FinalValid = frame.Hid.GyroscopeValid;
#endif
    // A sideways Joy-Con's shift layer: the touchscreen's View and Ocarina.
    frame.ViewHeld = pad.View;
    frame.OcarinaHeld = pad.Ocarina;
    frame.ShiftHeld = pad.Shift;
    frame.NoDpad = pad.Sideways;
    return frame;
}

Oot3dNativeGame::NativeA32HidState SplitScreenPlayerTwo::Input(Oot3dNativeGame::NativeHeadlessInstance& instance,
                                                               const Oot3dNativeGame::NativeA32HidState& scripted) {
    // Its LAN session's step (as player 1's, between refreshes): the link's
    // traffic, shared progress and ghost poses; its ghosts' settings and log.
    if (mConfig.Lan != nullptr) {
        // Player 2's own tunic colours (config/tunic_colors_p2, live).
        mGhosts->SetLocalTunicColors(
            Oot3dNativeGame::LoadTunicColorSettings(Oot3dNativeGame::TunicPlayer::Two));
        if (auto line = mGhosts->TakeLogLine()) Oot3dNativeGame::WriteGameLog("player 2: " + *line);
        mConfig.Lan->Tick(instance.Process());
    }
    Oot3dNativeGame::NativeA32InputFrame frame;
    if (mPad != nullptr) {
        frame = ReadPad();
    } else {
        frame.Hid = scripted;
    }
    if (mSavedBoot && !mSavedBoot->Complete()) {
        Oot3dNativeGame::NativeOmoteUraSelectorState selector;
        const bool readable = Oot3dNativeGame::ReadNativeOmoteUraSelectorState(instance.Process().Memory(), &selector);
        frame.Hid = mSavedBoot->Input(instance.Process().Memory(), instance.ReadGuestView(), selector,
                                      instance.Refreshes(), readable);
    }
    if (!mBridge.has_value()) return frame.Hid;
    // A new refresh: its lists are no longer in the last one's HUD phase.
    mCompositionDomain = Oot3dNativeGame::Oot3dPicaCompositionDomain::Unknown;
    // As player 1's SampleGuestRefreshInput and UpdateGuestServicesForRefresh
    // (oot3d_native_a32_window_frame.cpp), on its game: START's latch and
    // routing, the title's version choice, SariaUI's page and song list
    // buttons, then the TopScreen step.
    auto& process = instance.Process();
    auto& bridge = *mBridge;
    const bool pageOpen = ResolveNativeA32TouchInputEnabled(process.Memory(), bridge, mDispatch);
    uint32_t gameMode = UINT32_MAX;
    // With SariaUI's song list Start belongs to the ocarina (its list).
    const bool startRoutingEligible =
        bridge.NativeGameplayPresentationActive() &&
        process.Memory().Read32(kNativeGameMode, &gameMode) &&
        Oot3dNativeGame::IsTopScreenGameplayInputMode(gameMode) &&
        Oot3dNativeGame::IsTopScreenStartRoutingMode(gameMode) &&
        !(mConfig.Saria.has_value() && mSariaSongs.OcarinaOut(process.Memory()));
#if defined(__SWITCH__)
    if (mMotionLogSample.Diagnostics) {
        auto &s = mMotionLogSample.Diagnostics->State;
        s.GameMode = gameMode;
        s.PageOpen = pageOpen;
        s.ViewEligible = startRoutingEligible;
    }
#endif
    frame = ResolveNativeA32GuestInput(frame, mNoTimeline, 0U, 0U, pageOpen, startRoutingEligible, true,
                                       mDispatch.StartButtonLatch, mDispatch.TopScreenStartRouting);
    if (Oot3dNativeGame::ApplyTopScreenVersionChoiceReveal(frame, bridge.NativeVersionChoiceAwaitingReveal(),
                                                           bridge.NativeVersionChoicePrompting(),
                                                           mDispatch.TopScreenVersionChoiceReveal))
        bridge.RevealNativeVersionChoice();
    if (mConfig.Saria.has_value()) {
        // SariaUI's pages: the game's L/R step Gear <-> Items <-> Map by a
        // tab touch, its ZR/ZL the I/II slots, with player 1's bindings and
        // "SariaUI pause buttons" choice; its song list: Start opens the
        // list, B returns to the notes.
        using Oot3dNativeGame::NativeControlAction;
        const auto controls = mConfig.Controls != nullptr ? mConfig.Controls->Snapshot().Config
                                                          : Oot3dNativeGame::NativeControlDefaults();
        const auto gamepad = [&](NativeControlAction action) {
            return controls.Bindings[static_cast<std::size_t>(action)].Gamepad;
        };
        mSariaPauseControls = Oot3dNativeGame::ResolveSariaPauseControls(
            {gamepad(NativeControlAction::L), gamepad(NativeControlAction::R), gamepad(NativeControlAction::Zl),
             gamepad(NativeControlAction::Zr)},
            Oot3dNativeGame::LiveSariaPauseButtons().load(std::memory_order_relaxed),
            Oot3dNativeGame::kGamepadShouldersAreZlZr);
        // Its own controller: a sideways Joy-Con's prompts name its buttons.
        mSariaPauseControls.Sideways = frame.NoDpad;
        // Its slot bar and help line name items I and II as a HUD does (R / L,
        // ZR / ZL after the swap), not for a sideways Joy-Con.
        mSariaPauseControls.ShoulderSlots = mSariaPause.HasSlotLetterArt() && !frame.NoDpad;
        mSariaPauseControls.SwappedSlots =
            Oot3dNativeGame::SariaSwappedSlots(gamepad(NativeControlAction::Zl), gamepad(NativeControlAction::Zr));
        mSariaPause.SetSlotLetters(mSariaPauseControls.ShoulderSlots, mSariaPauseControls.SwappedSlots);
        if (const auto touchX = mSariaPauseMenuInput.Filter(process.Memory(), frame.Hid.Buttons,
                                                            !mSariaPause.CodeDiffers(), mSariaPauseControls.Remap)) {
            frame.Hid.TouchX = *touchX;
            frame.Hid.TouchY = Oot3dNativeGame::SariaPauseMenuInput::kTouchY;
            frame.Hid.TouchPressed = true;
        }
        mSariaSongs.FilterButtons(process.Memory(), frame.Hid.Buttons);
    }
    UpdateTopScreenGuestInput(process, mDispatch, bridge, mConfig.TopScreenSettings, startRoutingEligible,
                              false, mTopScreenInput, frame);
#if defined(__SWITCH__)
    if (mMotionLogSample.Diagnostics) {
        auto &d = *mMotionLogSample.Diagnostics;
        d.Final = frame.Hid;
        d.State.FinalValid = frame.Hid.GyroscopeValid;
        d.ViewActivations = mDispatch.TopScreenNaviViewActivations;
    }
#endif
    return frame.Hid;
}

void SplitScreenPlayerTwo::AfterRefresh(Oot3dNativeGame::NativeHeadlessInstance& instance, bool frameClosed,
                                        const Oot3dNativeGame::NativeHeadlessGuestView& view) {
#if defined(__SWITCH__)
    if (mPad != nullptr && mMotionLogSample.Diagnostics) {
        const auto hid = instance.HidProfile();
        auto &sample = mMotionLogSample;
        sample.GuestGyroscopeEnabled = instance.GyroscopeEnabled();
        sample.GuestGyroscopeSamples = hid.GyroscopeSamplesWritten;
        sample.GuestNonzeroGyroscopeSamples = hid.NonzeroGyroscopeSamplesWritten;
        sample.Diagnostics->State.RingMapped = hid.SharedMemoryMapped;
        sample.Diagnostics->LastRing = hid.LastGyroscope;
        sample.Diagnostics->RingIndex = hid.NextGyroscopeIndex;
        if (auto line = mMotionLog.Observe(sample, armTicksToNs(armGetSystemTick()) / 1000U))
            Oot3dNativeGame::WriteGameLog(std::move(*line));
    }
#endif
    // fill=tall: a new scene (its first frames black) picks tall or zoom;
    // zoom is its game's own frustum, as fill=zoom (no presentation, no FOV).
    if (mConfig.TallPresentation.has_value() && mFill.Observe(view.Valid ? view.Scene : -1)) {
        const bool zoom = mFill.Shown() == Oot3dNativeGame::SplitScreenProbeOptions::Fill::Zoom;
        mProjection.Projection.Presentation =
            zoom ? Fast::Oot3d::ScenePresentationPolicy{} : *mConfig.TallPresentation;
        mProjection.Projection.FovMultiplier = zoom ? 1.0F : mConfig.FovMultiplier;
        if (mConfig.Saria.has_value())
            mSariaPause.SetPreviewViewScale(zoom ? mConfig.SariaZoomPreviewViewScale : mConfig.SariaPreviewViewScale);
        mZoomed.store(zoom, std::memory_order_relaxed);
        mFillScene.store(view.Scene, std::memory_order_relaxed);
        mFillSwitches.fetch_add(1U, std::memory_order_release);
    }
    if (frameClosed) {
        Oot3dNativeGame::TopScreenPauseDrawInputs pause;
        mPausePageUp.store(Oot3dNativeGame::ReadTopScreenPauseDrawInputs(instance.Process().Memory(), &pause) &&
                               pause.AnyPageGateActive,
                           std::memory_order_relaxed);
    }
    if (!mBridge.has_value()) return;
    // Where a slow one goes (the runner's slow refresh after=): one game log
    // line past kSlowHudMs.
    using Clock = std::chrono::steady_clock;
    const auto started = Clock::now();
    // Player 1 observes once per host frame, before its refresh's draws
    // (SariaUI's pages keep the game's art).
    if (mTextureOverrides.has_value()) mTextureOverrides->Observe(*mBridge, !mConfig.Saria.has_value());
    const auto observed = Clock::now();
    // SariaUI's prompts of the closed frame (the session draws them).
    if (frameClosed && mConfig.Saria.has_value()) PublishSariaPrompts(instance.Process().Memory());
    if (!frameClosed || !mRenderer.has_value()) return;
    const auto prompted = Clock::now();
    auto& bridge = *mBridge;
    bridge.BeginHostFrame(++mHudFrames);
    const auto begun = Clock::now();
    // SariaUI's styled textures on workers while its HUD fades in (from its
    // last presentation), as player 1's.
    if (mSariaTextures.has_value()) mSariaTextures->SetBuildStyledOnWorkers(bridge.SariaHudFadingIn());
    auto gameplay = bridge.BuildTopScreenPresentation(oot3d::ui::UiSubsystem::GameplayHud);
    mShiftFaces.store(bridge.ShiftFacesShown(), std::memory_order_relaxed);
    Oot3dNativeGame::AppendTopScreenFreeCameraOptionPresentation(mDispatch.TopScreenCamera.Camera, gameplay);
    const auto built = Clock::now();
    auto ocarina = bridge.BuildTopScreenPresentation(oot3d::ui::UiSubsystem::TouchControls);
    mOcarinaText->Append(ocarina);
    const auto builtOcarina = Clock::now();
    // Its HUD textures asked for, resolved one per frame and uploaded ahead
    // of its HUD's first frame, as player 1's.
    oot3d::ui::PreparedUiTextures ahead;
    if (const auto revision = mTextures->Revision(); mHudTexturesAheadRevision != revision) {
        bool complete = false, preparedAll = false;
        const auto identities = bridge.HudTexturesAhead(true, &complete);
        if (mRenderer->RequestAhead(identities)) ahead = mRenderer->PrepareAhead(identities, &preparedAll);
        if (preparedAll && complete) {
            mHudTexturesAheadRevision = revision;
            Oot3dNativeGame::WriteGameLog("ui ahead: HUD textures uploaded before its first frame, " +
                                          std::to_string(mRenderer->Stats().ahead_prepared) + " so far (player 2)");
        }
    }
    auto prepared = mRenderer->PrepareTextures(gameplay);
    auto preparedOcarina = mRenderer->PrepareTextures(ocarina);
    const auto preparedAt = Clock::now();
    prepared.insert(prepared.end(), std::make_move_iterator(preparedOcarina.begin()),
                    std::make_move_iterator(preparedOcarina.end()));
    const auto ms = [](Clock::time_point from, Clock::time_point to) {
        return std::chrono::duration<double, std::milli>(to - from).count();
    };
    if (ms(started, preparedAt) >= kSlowHudMs) {
        char text[256];
        std::snprintf(text, sizeof(text),
                      "splitscreen_probe: player 2's HUD %u took %.1f ms: observe %.1f, prompts %.1f, begin %.1f, "
                      "gameplay %.1f, ocarina %.1f, prepare %.1f (%zu textures)",
                      mHudFrames, ms(started, preparedAt), ms(started, observed), ms(observed, prompted),
                      ms(prompted, begun), ms(begun, built), ms(built, builtOcarina), ms(builtOcarina, preparedAt),
                      prepared.size());
        Oot3dNativeGame::WriteGameLog(text);
    }
    // SariaUI's HUD on the wide canvas as player 1's (GlWideHudView).
    const bool saria = bridge.SariaHudActive() && Fast::Oot3d::GlWideHudView().load(std::memory_order_relaxed);
    const std::scoped_lock lock(mHudMutex);
    mHud.Renderer = &*mRenderer;
    mHud.Gameplay = std::move(gameplay);
    mHud.Ocarina = std::move(ocarina);
    mHud.Saria = saria;
    mHud.Prepared.insert(mHud.Prepared.end(), std::make_move_iterator(prepared.begin()),
                         std::make_move_iterator(prepared.end()));
    mHud.Ahead.insert(mHud.Ahead.end(), std::make_move_iterator(ahead.begin()),
                      std::make_move_iterator(ahead.end()));
}

SplitScreenPlayerTwo::Hud SplitScreenPlayerTwo::TakeHud() {
    const std::scoped_lock lock(mHudMutex);
    Hud hud = std::move(mHud);
    mHud = {};
    mHud.Renderer = hud.Renderer;
    mHud.Saria = hud.Saria;
    return hud;
}

void SplitScreenPlayerTwo::PublishSariaPrompts(Oot3dNativeGame::NativeA32Memory& memory) {
    namespace Prompts = Oot3dNativeGame::SariaPausePrompts;
    // As player 1's DrawSariaPausePrompts and DrawSariaSongsPrompts
    // (oot3d_native_a32_window_frame.cpp), read from its game here.
    SariaPrompts prompts;
    if (mSariaPause.CodeMatches(memory)) {
        const auto page = Prompts::CurrentPage(memory);
        prompts.Pause = Prompts::LayoutFor(page, mSariaPauseControls);
        prompts.PauseOpacity = Prompts::Opacity(memory, page);
    }
    prompts.Files = Prompts::LayoutFor(mSariaFiles.Prompts(memory));
    // The song list's fade advances in the upper pass; none once the
    // ocarina is away.
    if (const auto songs = mSariaSongs.Prompts(); songs.Alpha > 0.0F && mSariaSongs.OcarinaOut(memory)) {
        prompts.Vignette =
            Oot3dNativeGame::SariaSongs::PromptVignette(mSariaSongs.Layout().PromptVignette, songs.Alpha);
        prompts.Songs = Prompts::LayoutFor(songs);
        prompts.SongsOpacity = songs.Alpha;
    }
    const std::scoped_lock lock(mHudMutex);
    mSariaPrompts = prompts;
}

SplitScreenPlayerTwo::SariaPrompts SplitScreenPlayerTwo::NewestSariaPrompts() {
    const std::scoped_lock lock(mHudMutex);
    return mSariaPrompts;
}

} // namespace Oot3dA32Window
