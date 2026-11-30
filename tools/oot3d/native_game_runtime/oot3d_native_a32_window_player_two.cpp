// Split screen: instance 2 as player 2, its TopScreen profile and its pad
// (oot3d_native_a32_window_player_two.h).
#include "oot3d_native_a32_window_player_two.h"

#include "fast/oot3d/gl_widescreen_menu_policy.h"
#include "oot3d_game_log.h"
#include "oot3d_message_button_glyphs.h"
#include "oot3d_native_block_entry_hooks.h"
#include "oot3d_top_screen_input_cadence.h"
#include "oot3d_top_screen_mod_profile.h"
#include "oot3d_tunic_colors.h"

#include <algorithm>
#include <iterator>
#include <string_view>
#include <utility>

#if defined(__SWITCH__)
#include <switch.h>
#endif

namespace Oot3dA32Window {

// One npad (or the handheld) read straight through libnx; nothing elsewhere.
// A lone Joy-Con (single assignment), or any controller with the
// joycon_test word, is read sideways (ReadSplitScreenPad).
struct SplitScreenNpad {
    // joycon_test: read as a lone Joy-Con of that side whatever it is.
    std::optional<Oot3dNativeGame::NativeJoyConSide> TestSide;
    // The last Read read a Joy-Con sideways.
    bool Sideways = false;
    Oot3dNativeGame::NativeSidewaysJoyConState JoyCon;
#if defined(__SWITCH__)
    PadState State{};
    SplitScreenNpad(uint64_t idMask, std::optional<Oot3dNativeGame::NativeJoyConSide> testSide)
        : TestSide(testSide) {
        padInitializeWithMask(&State, idMask);
    }
#else
    SplitScreenNpad(uint64_t, std::optional<Oot3dNativeGame::NativeJoyConSide> testSide) : TestSide(testSide) {}
#endif
    Oot3dNativeGame::NativeSwitchPadSample Read() {
        Oot3dNativeGame::NativeSwitchPadSample sample;
        std::optional<Oot3dNativeGame::NativeJoyConSide> side = TestSide;
#if defined(__SWITCH__)
        padUpdate(&State);
        if (padIsConnected(&State)) {
            sample.Buttons = padGetButtons(&State);
            const auto clamp = [](s32 value) {
                return static_cast<int16_t>(std::clamp<s32>(value, -32767, 32767));
            };
            const HidAnalogStickState left = padGetStickPos(&State, 0);
            const HidAnalogStickState right = padGetStickPos(&State, 1);
            sample.LeftX = clamp(left.x);
            sample.LeftY = clamp(left.y);
            sample.RightX = clamp(right.x);
            sample.RightY = clamp(right.y);
            const u32 style = padGetStyleSet(&State);
            if (style == HidNpadStyleTag_NpadJoyLeft) side = Oot3dNativeGame::NativeJoyConSide::Left;
            else if (style == HidNpadStyleTag_NpadJoyRight) side = Oot3dNativeGame::NativeJoyConSide::Right;
        }
#endif
        Sideways = side.has_value();
        return Oot3dNativeGame::ReadSplitScreenPad(sample, side, JoyCon);
    }
};

namespace {

// libnx HidNpadIdType: No1..No8 are 0..7, the handheld 0x20.
constexpr uint64_t kHandheldIdMask = 1ULL << 0x20U;
constexpr uint64_t kController1IdMask = 1ULL << 0U;

// Player 1's hook groups instance 2 runs (Oot3dNativeBlockEntryHookSources;
// the SariaUI ones exist only with that interface on): SariaUI's HUD, pause
// pages, maps, save menu (routed with the pages) and song list.
constexpr std::array<std::string_view, 14> kPlayerTwoHookSources{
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
    "saria_pause",
    "saria_maps",
    "saria_save",
    "saria_songs",
};

} // namespace

SplitScreenSeats::SplitScreenSeats(Config config) : mConfig(config) {
    mPlayerTwo = std::make_unique<SplitScreenNpad>(1ULL << (mConfig.PadNumber - 1U), mConfig.JoyConTest);
    if (mConfig.JoyCons) {
        mPlayerOne = std::make_unique<SplitScreenNpad>(kController1IdMask, std::nullopt);
        mHint = "The second Joy-Con, held sideways";
#if defined(__SWITCH__)
        // One Joy-Con per player: the pairs on controllers 1 and 2 become
        // lone Joy-Cons (the right one takes the next free number), held
        // sideways. Nothing happens to other controllers.
        HidNpadJoyHoldType hold = HidNpadJoyHoldType_Vertical;
        if (R_SUCCEEDED(hidGetNpadJoyHoldType(&hold))) mHoldTypeBefore = static_cast<int>(hold);
        hidSetNpadJoyHoldType(HidNpadJoyHoldType_Horizontal);
        hidSetNpadJoyAssignmentModeSingleByDefault(HidNpadIdType_No1);
        hidSetNpadJoyAssignmentModeSingleByDefault(HidNpadIdType_No2);
#endif
    } else if (PadTestMode()) {
        mPlayerOne = std::make_unique<SplitScreenNpad>(kHandheldIdMask, std::nullopt);
        mHint = "Controller 1 (test mode: once player 1 plays)";
    } else {
        mHint = "Controller " + std::to_string(mConfig.PadNumber);
    }
}

SplitScreenSeats::~SplitScreenSeats() {
#if defined(__SWITCH__)
    if (!mConfig.JoyCons) return;
    // The pairs joined again (as at the game's start: what the HOME menu and
    // the next application expect).
    hidSetNpadJoyAssignmentModeDual(HidNpadIdType_No1);
    hidSetNpadJoyAssignmentModeDual(HidNpadIdType_No2);
    hidMergeSingleJoyAsDualJoy(HidNpadIdType_No1, HidNpadIdType_No2);
    if (mHoldTypeBefore >= 0) hidSetNpadJoyHoldType(static_cast<HidNpadJoyHoldType>(mHoldTypeBefore));
#endif
}

Oot3dNativeGame::NativeSwitchPadSample SplitScreenSeats::PlayerOnePad() {
    return mPlayerOne != nullptr ? mPlayerOne->Read() : Oot3dNativeGame::NativeSwitchPadSample{};
}

SplitScreenSeats::Buttons SplitScreenSeats::ReadPlayerTwo() {
    Buttons buttons;
    buttons.Pad = mPlayerTwo->Read();
    const auto seat = Oot3dNativeGame::ResolveSplitScreenSeatButtons(buttons.Pad, mPlayerTwo->Sideways);
    buttons.Join = seat.Join;
    buttons.Leave = seat.Leave;
    return buttons;
}

std::string_view SplitScreenSeats::LeaveKey() const noexcept {
    // A lone Joy-Con's own button: the right one's +, the left one's −.
    if (mConfig.JoyConTest.has_value())
        return *mConfig.JoyConTest == Oot3dNativeGame::NativeJoyConSide::Right ? "+" : "-";
    return mConfig.JoyCons ? "+" : "-";
}

SplitScreenPlayerTwo::SplitScreenPlayerTwo(Config config)
    : mConfig(std::move(config)),
      mSariaHud(mConfig.Saria.value_or(Oot3dNativeGame::SariaHud::Resolve())) {
    if (mConfig.Pad) mPad = std::make_unique<Npad>(1ULL << (mConfig.PadNumber - 1U), mConfig.JoyConTest);
    if (mConfig.Saria.has_value()) {
        // Its pages: player 1's art, the item preview at the half's scale,
        // the page title only over the header on a tall/zoom half.
        if (mConfig.SariaPauseArt != nullptr) mSariaPause.ShareArt(*mConfig.SariaPauseArt);
        mConfig.SariaPauseArt = nullptr;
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

SplitScreenPlayerTwo::~SplitScreenPlayerTwo() = default;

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
    // Its frustum: the half's 8:9 shape (only the frustum PC; its actor
    // culling stays the game's own).
    if (mConfig.TallPresentation.has_value()) mBlockEntryPcs.push_back(kMtx4x4BuildFrustum);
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
}

void SplitScreenPlayerTwo::Attach(Oot3dNativeGame::NativeHeadlessInstance& instance,
                                  Oot3dNativeGame::NativeGuestPicaView* view) {
    mView = view;
    if (mConfig.Lan != nullptr) {
        mProjection.LinkGhost = &mGhosts.emplace(instance.Process().Memory());
        mConfig.Lan->AttachGhosts(&*mGhosts);
    }
    if (!mConfig.TopScreen || view == nullptr) return;
    auto& memory = instance.Process().Memory();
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
    mProjection.TraceMemory = &memory;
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
        mDispatch.SariaPause = &mSariaPause;
        mDispatch.SariaSongs = &mSariaSongs;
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
    if (!PadLive()) return {};
    const auto pad = mPad->Read();
    const auto config = mConfig.Controls != nullptr ? mConfig.Controls->Snapshot().Config
                                                    : Oot3dNativeGame::NativeControlDefaults();
    const auto host = Oot3dNativeGame::MapNativeSwitchPadHostInput(config, pad);
    auto frame = Oot3dNativeGame::MapNativeControlInput(config, host, mAim, &mRightStick, true, &mMotion);
    // A sideways Joy-Con's shift layer: the touchscreen's View and Ocarina.
    frame.ViewHeld = pad.View;
    frame.OcarinaHeld = pad.Ocarina;
    frame.ShiftHeld = pad.Shift;
    return frame;
}

Oot3dNativeGame::NativeA32HidState SplitScreenPlayerTwo::Input(Oot3dNativeGame::NativeHeadlessInstance& instance,
                                                               const Oot3dNativeGame::NativeA32HidState& scripted) {
    // Its LAN session's step (as player 1's, between refreshes): the link's
    // traffic, shared progress and ghost poses; its ghosts' settings and log.
    if (mConfig.Lan != nullptr) {
        mGhosts->SetLocalTunicColors(Oot3dNativeGame::LoadTunicColorSettings());
        if (auto line = mGhosts->TakeLogLine()) Oot3dNativeGame::WriteGameLog("player 2: " + *line);
        mConfig.Lan->Tick(instance.Process());
    }
    Oot3dNativeGame::NativeA32InputFrame frame;
    if (mPad != nullptr) {
        frame = ReadPad();
    } else {
        frame.Hid = scripted;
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
    return frame.Hid;
}

void SplitScreenPlayerTwo::AfterRefresh(Oot3dNativeGame::NativeHeadlessInstance& instance, bool frameClosed) {
    if (!mBridge.has_value()) return;
    // Player 1 observes once per host frame, before its refresh's draws
    // (SariaUI's pages keep the game's art).
    if (mTextureOverrides.has_value()) mTextureOverrides->Observe(*mBridge, !mConfig.Saria.has_value());
    // SariaUI's prompts of the closed frame (the session draws them).
    if (frameClosed && mConfig.Saria.has_value()) PublishSariaPrompts(instance.Process().Memory());
    if (!frameClosed || !mRenderer.has_value()) return;
    auto& bridge = *mBridge;
    bridge.BeginHostFrame(++mHudFrames);
    auto gameplay = bridge.BuildTopScreenPresentation(oot3d::ui::UiSubsystem::GameplayHud);
    mShiftFaces.store(bridge.ShiftFacesShown(), std::memory_order_relaxed);
    Oot3dNativeGame::AppendTopScreenFreeCameraOptionPresentation(mDispatch.TopScreenCamera.Camera, gameplay);
    auto ocarina = bridge.BuildTopScreenPresentation(oot3d::ui::UiSubsystem::TouchControls);
    mOcarinaText->Append(ocarina);
    auto prepared = mRenderer->PrepareTextures(gameplay);
    auto preparedOcarina = mRenderer->PrepareTextures(ocarina);
    prepared.insert(prepared.end(), std::make_move_iterator(preparedOcarina.begin()),
                    std::make_move_iterator(preparedOcarina.end()));
    // SariaUI's HUD on the wide canvas as player 1's (GlWideHudView).
    const bool saria = bridge.SariaHudActive() && Fast::Oot3d::GlWideHudView().load(std::memory_order_relaxed);
    const std::scoped_lock lock(mHudMutex);
    mHud.Renderer = &*mRenderer;
    mHud.Gameplay = std::move(gameplay);
    mHud.Ocarina = std::move(ocarina);
    mHud.Saria = saria;
    mHud.Prepared.insert(mHud.Prepared.end(), std::make_move_iterator(prepared.begin()),
                         std::make_move_iterator(prepared.end()));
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
