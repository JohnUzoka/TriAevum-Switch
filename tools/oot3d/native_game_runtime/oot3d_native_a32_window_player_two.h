#pragma once

// Split screen (config/split_screen, oot3d_splitscreen_probe.h):
// what makes the second instance player 2, on the probe's thread
// (Oot3dNativeGame::SplitScreenProbeClient).
//
// Its TopScreen profile (player 1's UI profile; SWITCH_PORT.md "TopScreen").
// On the 3DS the hearts, magic, rupees, item buttons and the pause pages are
// the lower screen's; player 1's session moves them to the upper screen with
// the TopScreen block-entry policy, its product hook (the source port) and
// a step before each refresh. Instance 2 runs the same, with its own state:
// - the policy (ApplyNativeWidescreenProjectionPolicy) at the TopScreen,
//   UI-lifecycle and SariaUI HUD, pause page, map, save menu and song list
//   hook PCs of player 1's list (Oot3dNativeBlockEntryHookSources: a subset
//   of the whole-AOT hook gates) and the frustum with fill=tall;
// - the product hook (ExecuteProductTopScreenHook) with its own dispatcher
//   and pause, System page, item description, page projection (Items
//   widened as player 1's) and song text runtimes, over the same block
//   lists (BuildTopScreenHookBlocks);
// - the layout patch on its memory before its guest runs;
// - before each refresh: START routing and its pause transactions, item
//   I/II and D-pad items, the View/Ocarina D-pad actions, the free camera's
//   right stick and the ocarina lane's D-pad (UpdateTopScreenGuestInput);
// - after a refresh that closed a frame: its HUD (GameplayHud with the free
//   camera option, the ocarina lane with its song text), textures read on
//   this thread; the session's render thread draws the newest over its half
//   (TakeHud). The pages are its own game's draws, in its picture.
// With SariaUI on, its own SariaUI pause pages (maps and save menu
// included) and song list, as player 1's (oot3d_saria_pause.h,
// oot3d_saria_songs.h): routed by its dispatcher and policy, the pages' L/R
// and the song list's Start/B filtered in its input step, the item preview
// at the half's scale; their art (the save throbber's pixels, the maps'
// composed images) is player 1's, shared at the start (ShareArt), nothing
// read from RomFS again. Their button prompts and the song list's corner
// vignette are host UI: made on this thread after each closed frame and
// drawn by the session's ImGui pass on its half (SariaPrompts).
// It keeps its copy of player 1's TopScreen settings from the start: its
// Items page picker and minimap toggle change its own copy only.
//
// Its pad. Player 2 plays with the controller that joined (the drop-in's
// offer, oot3d_split_screen_join.h Offer), read from its npad directly (SDL's
// pad 0, player 1's, is controller 1 and the handheld together), with player
// 1's bindings: left stick the circle pad, right stick the free camera; a
// lone Joy-Con is read sideways (MapSidewaysJoyCon). Its gyro aim is that
// controller's own six-axis sensor (SwitchPlayerTwoMotion, from the join
// until it leaves), a lone Joy-Con's turned to the sideways hold, with
// player 1's aim settings (source, sensitivity, inversion) but none of
// player 1's calibration (that is player 1's controller's).
//
// Player 2 drops in (oot3d_split_screen_join.h): this object is made at each
// join, with its instance, and goes when player 2 leaves. What lasts the
// whole run (from drop-in's first use) is SplitScreenSeats: the console's
// controllers, read for the offer, the join and leave buttons and the
// disconnects, and player 1's npad when SDL's pad 0 would mix controller 1
// in (controller 1 a candidate, played by player 2 or a lone Joy-Con; pad=1,
// the test mode for sys-autopilot's virtual controller, is that case once
// player 1 is in gameplay). From the start the hold type is horizontal (put
// back when the seats go). A lone Joy-Con (dual assignment, its other side
// absent) is read sideways, and switched to single assignment once used
// alone while it may join (SplitScreenJoin::LoneJoyCons; back to dual at its
// disconnect, drop-in off and when the seats go): HOS then reports it as a
// lone Joy-Con. controllers=joycons: one Joy-Con per player, held sideways.
// From the start the Joy-Con pairs of controllers 1 and 2 are split (single
// assignment) and joined again when the seats go; player 1 reads controller
// 1 from its npad as well (PlayerOnePad), sideways when it is a lone
// Joy-Con, instead of SDL's pad 0.
//
// The in-process LAN link (link=on, the default with mode=view): player 2's
// LAN session (oot3d_lan_multiplayer.h) joins player 1's over
// Lan::CreateInProcessLink, run before each refresh as player 1's runs in its
// frame loop, with its own Link ghosts (oot3d_link_ghost.h: their hook PCs on
// its block-entry policy): progress, item gives and poses flow as between two
// consoles, and each player sees the other's Link, named, in their half.

#include "oot3d_lan_multiplayer.h"
#include "oot3d_link_ghost.h"
#include "oot3d_n64_ui_renderer.h"
#include "oot3d_native_a32_input.h"
#include "oot3d_native_a32_window_shared.h"
#include "oot3d_native_ui_lifecycle_bridge.h"
#include "oot3d_native_ui_texture_provider.h"
#include "oot3d_saria_hud.h"
#include "oot3d_saria_hud_textures.h"
#include "oot3d_saria_pause.h"
#include "oot3d_saria_file_select.h"
#include "oot3d_saria_pause_buttons.h"
#include "oot3d_saria_pause_prompts.h"
#include "oot3d_saria_songs.h"
#include "oot3d_split_screen_join.h"
#include "oot3d_splitscreen_probe.h"
#include "oot3d_switch_motion.h"
#include "oot3d_top_screen_config.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Oot3dA32Window {

// One npad (or the handheld) read straight through libnx.
struct SplitScreenNpad;

// Split screen's controllers (game thread): what the drop-in offer sees,
// the join and leave buttons and player 1's npad.
class SplitScreenSeats {
  public:
    struct Config {
        // controllers=joycons.
        bool JoyCons = false;
        // joycon_test=left|right: player 2's controller read as a lone
        // Joy-Con of that side (sys-autopilot's Pro Controller).
        std::optional<Oot3dNativeGame::NativeJoyConSide> JoyConTest;
        // Where a lone Joy-Con's assignment switches are logged.
        std::function<void(const std::string&)> Log;
    };
    explicit SplitScreenSeats(Config config);
    ~SplitScreenSeats();
    SplitScreenSeats(const SplitScreenSeats&) = delete;
    SplitScreenSeats& operator=(const SplitScreenSeats&) = delete;

    // One host frame: which controllers are connected (looked at four times
    // a second; each frame for the `watched` ones, whose buttons are read).
    // `offering` (nobody plays): a watched lone Joy-Con may be switched to
    // single assignment (LoneJoyCons; controller 1 only with the console's
    // own controls).
    Oot3dNativeGame::SplitScreenJoin::Pads Poll(double now, uint8_t watched, bool offering);
    // Drop-in off: the lone Joy-Cons switched go back to dual assignment.
    void ReleaseJoyCons();
    // The join and leave buttons of controller `number` (1-8) as the last
    // Poll read them (none unless it was watched): A (sideways on a lone
    // Joy-Con; none while it waits to be used alone), and − (a lone right
    // Joy-Con has only +).
    struct Buttons {
        bool Join = false;
        bool Leave = false;
        Oot3dNativeGame::NativeSwitchPadSample Pad;
    };
    // Pad: the controller's sample as the last Poll read it (ReadSplitScreenPad:
    // sideways when a lone Joy-Con, its shift layer and menu chord); Join and
    // Leave from it (ResolveSplitScreenSeatButtons).
    [[nodiscard]] Buttons Read(uint32_t number) const noexcept;
    // The leave button controller `number`'s pill shows: a sideways Joy-Con's
    // own button by its side ("+" right, "-" left), else "-".
    [[nodiscard]] std::string_view LeaveKey(uint32_t number) const noexcept;
    // Controller `number` is read as a sideways Joy-Con (a lone one, or the
    // joycon_test word): the join toast pictures its button at the right
    // (kSplitScreenJoinFace), not A.
    [[nodiscard]] bool ReadSideways(uint32_t number) const noexcept;
    // Player 1's controls read from their npad (the session's pad override):
    // controller 1 with Joy-Cons (sideways when a lone Joy-Con), else the
    // console's own controls and `controls.Controllers` (player 1's
    // controller when it is not controller 1, or none: controller 1 is kept
    // from player 1; ResolvePlayerOneControls).
    [[nodiscard]] bool PlayerOneReadsNpad(
        const Oot3dNativeGame::SplitScreenJoin::PlayerOneControls& controls) const noexcept {
        return mConfig.JoyCons || !controls.Sdl;
    }
    [[nodiscard]] Oot3dNativeGame::NativeSwitchPadSample PlayerOnePad(std::uint8_t controllers);
    [[nodiscard]] const Config& Settings() const noexcept { return mConfig; }
    // The panel's words for controller `number`: "Controller 2", "A Joy-Con
    // (held sideways)" for a lone one.
    [[nodiscard]] std::string Name(uint32_t number) const;

  private:
    Config mConfig;
    // Controllers 1-8, made when first watched.
    std::array<std::unique_ptr<SplitScreenNpad>, 8> mPads;
    std::array<Buttons, 8> mButtons{};
    // Player 1's npad (Joy-Cons: controller 1; else the handheld with
    // mPlayerOneControllers).
    std::unique_ptr<SplitScreenNpad> mPlayerOne;
    std::uint8_t mPlayerOneControllers = 0U;
    // The last look at every controller's connection (Poll).
    Oot3dNativeGame::SplitScreenJoin::Pads mPadsSeen;
    double mLookedAt = -1.0;
    // Lone Joy-Cons switched to single assignment.
    Oot3dNativeGame::SplitScreenJoin::LoneJoyCons mLoneJoyCons;
    // The hold type to put back.
    int mHoldTypeBefore = -1;
    void Switch(uint32_t number, Oot3dNativeGame::SplitScreenJoin::Assignment change,
                Oot3dNativeGame::SplitScreenJoin::JoySide side);
};

// Player 2's composition spans as its renderer sees them: its UI views only
// (the HUD, pause and other 2D views: the split HUD canvas and SariaUI's
// bubbles, A and B need their source PC, PlanPicaSplitHudView). Its world
// spans (CMB passes, atmosphere, light bindings) are dropped: the
// renderer's world effects (per-pixel lighting, shadows, grass) follow
// player 1's scene, so player 2's world stays unattributed as before.
class SplitScreenUiComposition final : public Oot3dNativeGame::Oot3dPicaCommandListCompositionProvider {
  public:
    explicit SplitScreenUiComposition(Oot3dNativeGame::Oot3dNativePicaCompositionTracker& tracker)
        : mTracker(tracker) {}
    bool TakeCommandListCompositionSpans(uint32_t commandListAddress, uint32_t commandListSize,
                                         std::vector<Oot3dNativeGame::Oot3dPicaCommandListCompositionSpan>& spans,
                                         std::string* error = nullptr) override;
    bool TakeCommandListPassSpans(uint32_t commandListAddress, uint32_t commandListSize,
                                  std::vector<Oot3dNativeGame::Oot3dPicaCommandListCompositionSpan>& spans) override;
    [[nodiscard]] uint32_t CurrentWriteGeneration() const noexcept override {
        return mTracker.CurrentWriteGeneration();
    }

  private:
    Oot3dNativeGame::Oot3dNativePicaCompositionTracker& mTracker;
};

class SplitScreenPlayerTwo final : public Oot3dNativeGame::SplitScreenProbeClient {
  public:
    struct Config {
        // Its TopScreen profile (player 1's is TopScreen, mode=view): with
        // player 1's TopScreen settings at the start.
        bool TopScreen = false;
        Oot3dNativeGame::TopScreenUiConfig TopScreenSettings;
        bool UiAtlasAvailable = false;
        // SariaUI's layout while that interface is on.
        std::optional<Oot3dNativeGame::SariaHud::Resolved> Saria;
        // SariaUI's pause pages: player 1's runtime, whose art (the save
        // throbber, the maps' composed images) they share at construction
        // (game thread; not kept), the item preview's scale on the half
        // (SariaPauseRuntime::SetPreviewViewScale; the second in fill=tall's
        // zoom rooms) and whether the half is fill=tall/zoom's
        // (SetSplitHalf: the page title only over the header).
        const Oot3dNativeGame::SariaPauseRuntime* SariaPauseArt = nullptr;
        const Oot3dNativeGame::SariaFilesRuntime* SariaFilesArt = nullptr;
        // Active-copy only: captured source/bank and actual private slot.
        std::optional<Oot3dNativeGame::NativeSavedJoinSelection> ActiveSavedJoin;
        float SariaPreviewViewScale = 1.0F;
        float SariaZoomPreviewViewScale = 1.0F;
        bool SariaSplitHalf = false;
        const Oot3dNativeGame::TopScreenTextureOverridePack* TexturePack = nullptr;
        Oot3dNativeGame::Oot3dNativeUiCustomTextureSource CustomTextures;
        oot3d::ui::Fast3dUiRenderBackend* UiBackend = nullptr;
        // fill=tall: its frustum takes the half's 8:9 shape (its game's own
        // in the zoom rooms, SplitScreenFillFollower).
        std::optional<Fast::Oot3d::ScenePresentationPolicy> TallPresentation;
        float FovMultiplier = 1.0F;
        // input=pad: its controller number (1-8) and player 1's bindings.
        bool Pad = false;
        uint32_t PadNumber = 2U;
        // joycon_test: read as a lone Joy-Con of that side (SplitScreenSeats).
        std::optional<Oot3dNativeGame::NativeJoyConSide> JoyConTest;
        std::shared_ptr<Oot3dNativeGame::NativeControlConfigRuntime> Controls;
        // The in-process LAN link: player 2's session, its link set up
        // (LanMultiplayer::CreateLinked); null without the link.
        std::unique_ptr<Oot3dNativeGame::LanMultiplayer> Lan;
    };

    explicit SplitScreenPlayerTwo(Config config);
    ~SplitScreenPlayerTwo() override;
    SplitScreenPlayerTwo(const SplitScreenPlayerTwo&) = delete;
    SplitScreenPlayerTwo& operator=(const SplitScreenPlayerTwo&) = delete;

    // Its hooks on the instance's config (the instance's thread, before it
    // is made): the block-entry policy, the TopScreen product hook and the
    // layout patch (none without TopScreen or fill=tall).
    void Install(Oot3dNativeGame::NativeHeadlessInstanceConfig& instance) override;

    void Attach(Oot3dNativeGame::NativeHeadlessInstance& instance,
                Oot3dNativeGame::NativeGuestPicaView* view) override;
    Oot3dNativeGame::NativeA32HidState Input(Oot3dNativeGame::NativeHeadlessInstance& instance,
                                             const Oot3dNativeGame::NativeA32HidState& scripted) override;
    [[nodiscard]] bool PadLive() const noexcept override { return mPad != nullptr; }
    [[nodiscard]] std::string_view BootError() const noexcept override {
        return mSavedBoot ? mSavedBoot->Error() : std::string_view{};
    }
    // Also follows its scene for fill=tall (its thread): a new scene in or
    // out of the zoom rooms switches its frustum and item preview at once
    // (its picture is black at a scene load) and Zoomed for the render
    // thread's next frame begin.
    void AfterRefresh(Oot3dNativeGame::NativeHeadlessInstance& instance, bool frameClosed,
                      const Oot3dNativeGame::NativeHeadlessGuestView& view) override;

    struct Hud {
        // Null until its first frame (the render thread draws nothing).
        oot3d::ui::N64UiFast3dRenderer* Renderer = nullptr;
        // The newest HUD, if built since the last call: its GameplayHud and
        // its ocarina lane (TouchControls), as player 1's subsystems.
        std::optional<std::vector<oot3d::ui::UiPrimitive>> Gameplay;
        std::optional<std::vector<oot3d::ui::UiPrimitive>> Ocarina;
        bool Saria = false;
        // Every texture prepared since the last call (each only once: the
        // renderer must stage all of them).
        oot3d::ui::PreparedUiTextures Prepared;
        // Its HUD textures prepared ahead of their first draw since the last
        // call: uploaded at once (N64UiFast3dRenderer::Upload).
        oot3d::ui::PreparedUiTextures Ahead;
    };
    // Game thread, once per host frame.
    [[nodiscard]] Hud TakeHud();
    // Its HUD's face buttons the shift layer turns (TopScreenShiftFace bits,
    // any thread): the shift hint shows the others.
    [[nodiscard]] std::uint8_t ShiftFacesShown() const noexcept {
        return mShiftFaces.load(std::memory_order_relaxed);
    }
    // A pause page owner of its game (Gear, Items, Map, System) was active
    // at its last closed frame (any thread): its half's in-between frames
    // show the step image, as player 1's menu (oot3d_split_view_cadence.h).
    [[nodiscard]] bool PausePageUp() const noexcept { return mPausePageUp.load(std::memory_order_relaxed); }

    // Its HUD's renderer (null before its first frame), for the session to
    // release on the render thread once the instance's thread is over.
    [[nodiscard]] oot3d::ui::N64UiFast3dRenderer* HudRenderer() noexcept {
        return mRenderer.has_value() ? &*mRenderer : nullptr;
    }

    // Player 2's LAN session (its overlay is read from any thread), or null.
    [[nodiscard]] Oot3dNativeGame::LanMultiplayer* Lan() const noexcept { return mConfig.Lan.get(); }
    // Its frustum as drawn now: fill=tall's shape and FOV, else (null) its
    // game's own.
    [[nodiscard]] const Fast::Oot3d::ScenePresentationPolicy* ShownTallPresentation() const noexcept {
        return mConfig.TallPresentation.has_value() && !Zoomed() ? &*mConfig.TallPresentation : nullptr;
    }
    // fill=tall in one of the zoom rooms: its half is shown as fill=zoom's.
    [[nodiscard]] bool Zoomed() const noexcept { return mZoomed.load(std::memory_order_relaxed); }
    // Its half's fill switches so far (a new scene in or out of the zoom
    // rooms, AfterRefresh) and the scene id of the last one: the session
    // logs each (SplitScreenFillSwitchLine). Any thread.
    struct FillSwitches {
        std::uint32_t Count = 0U;
        int Scene = -1;
    };
    [[nodiscard]] FillSwitches FillSwitchesSoFar() const noexcept {
        const std::uint32_t count = mFillSwitches.load(std::memory_order_acquire);
        return {count, mFillScene.load(std::memory_order_relaxed)};
    }
    [[nodiscard]] float FovMultiplier() const noexcept { return mConfig.FovMultiplier; }

    // SariaUI's host-drawn prompts as its game shows them (made on its
    // thread after each closed frame): its pages' (or save menu's) with
    // their opacity, its song list's with the corner vignette. Empty
    // layouts without SariaUI or with nothing open.
    struct SariaPrompts {
        Oot3dNativeGame::SariaPausePrompts::Layout Pause;
        float PauseOpacity = 0.0F;
        Oot3dNativeGame::SariaPausePrompts::Layout Files;
        Oot3dNativeGame::SariaPausePrompts::Layout Songs;
        float SongsOpacity = 0.0F;
        Oot3dNativeGame::SariaSongs::VignetteGrid Vignette;
    };
    // Game thread, each host frame: the newest (kept until the next).
    [[nodiscard]] SariaPrompts NewestSariaPrompts();

    // SariaUI's rumble of its game (with SariaUI on): requested by its hooks
    // on its thread from its own guest memory, sampled by the session on the
    // game thread for its controller (Runtime's lock).
    [[nodiscard]] Oot3dNativeGame::SariaRumble::Runtime& Rumble() noexcept { return mSariaRumble; }
    // Player 2 leaves (the panel starts covering its game; game thread):
    // its gyro sensor stops at its next input.
    void Leaving() noexcept { mLeaving.store(true, std::memory_order_relaxed); }

  private:
    using Npad = SplitScreenNpad;

    // Its memory is mounted and its view attached: the layout patch, its
    // UI textures, song text, renderer and texture pack.
    bool Mounted(Oot3dNativeGame::NativeA32Process& process, std::string* error);
    // Its own TopScreen settings changed (picker, minimap).
    void ApplyTopScreenSettings();
    Oot3dNativeGame::NativeA32InputFrame ReadPad();
    // SariaUI's prompts of this frame for the session (SariaPrompts).
    void PublishSariaPrompts(Oot3dNativeGame::NativeA32Memory& memory);

    Config mConfig;
    // Probe thread: its hook state, dispatcher, bridge, runtimes, SariaUI
    // HUD and textures.
    std::vector<uint32_t> mBlockEntryPcs;
    std::vector<uint32_t> mObservableExitPcs;
    NativeWidescreenProjectionState mProjection;
    Oot3dNativeGame::SplitScreenFillFollower mFill;
    std::atomic<bool> mZoomed{false};
    std::atomic<int> mFillScene{-1};
    std::atomic<std::uint32_t> mFillSwitches{0U};
    std::atomic<bool> mPausePageUp{false};
    // Its PICA composition (player 1's tracker and hooks, TopScreen only):
    // the domain its command lists go out in (Unknown, Ui from its HUD
    // phase) and its UI spans for the renderer.
    Oot3dNativeGame::Oot3dNativePicaCompositionTracker mComposition;
    SplitScreenUiComposition mUiComposition{mComposition};
    Oot3dNativeGame::Oot3dPicaCompositionDomain mCompositionDomain = Oot3dNativeGame::Oot3dPicaCompositionDomain::Unknown;
    NativeCandidateDispatchState mDispatch;
    TopScreenGuestInputPlayer mTopScreenInput;
    Oot3dNativeGame::SariaHudRuntime mSariaHud;
    Oot3dNativeGame::SariaRumble::Runtime mSariaRumble;
    // SariaUI's pages and song list (with SariaUI on), their L/R and Start/B
    // filters and the pages' buttons of its last input step (the prompts').
    Oot3dNativeGame::SariaPauseRuntime mSariaPause;
    Oot3dNativeGame::SariaSongsRuntime mSariaSongs;
    Oot3dNativeGame::SariaFilesRuntime mSariaFiles;
    std::optional<Oot3dNativeGame::NativeSavedJoinBoot> mSavedBoot;
    Oot3dNativeGame::SariaPauseMenuInput mSariaPauseMenuInput;
    Oot3dNativeGame::SariaPauseControls mSariaPauseControls;
    std::optional<Oot3dNativeGame::Oot3dNativeUiLifecycleBridge> mBridge;
    std::optional<Oot3dNativeGame::TopScreenPauseTransactionRuntime> mPauseTransaction;
    std::optional<Oot3dNativeGame::TopScreenSystemPageRuntime> mSystemPage;
    std::optional<Oot3dNativeGame::TopScreenItemDescriptionRuntime> mItemDescription;
    std::optional<Oot3dNativeGame::TopScreenWideItemsRuntime> mWideItems;
    Oot3dNativeGame::NativeGuestPicaView* mView = nullptr;
    std::optional<Oot3dNativeGame::Oot3dNativeA32UiTextureProvider> mTextures;
    std::optional<Oot3dNativeGame::TopScreenOcarinaTextRuntime> mOcarinaText;
    // SariaUI's HUD styling (hearts, magic meter, HD numbers), as player 1's.
    std::optional<Oot3dNativeGame::SariaHudTextures::SariaHudTextureProvider> mSariaTextures;
    std::optional<Oot3dNativeGame::TopScreenTextureOverrideRuntime> mTextureOverrides;
    std::optional<oot3d::ui::N64UiFast3dRenderer> mRenderer;
    // Its Link ghosts (with the LAN link).
    std::optional<Oot3dNativeGame::LinkGhostRuntime> mGhosts;
    uint32_t mHudFrames = 0U;
    // The UI texture revision at which its HUD textures were all asked for
    // and uploaded ahead (N64UiFast3dRenderer::PrepareAhead); none yet: empty.
    std::optional<std::uint64_t> mHudTexturesAheadRevision;
    // Probe thread: its pad, the stick filters of its mapping and the
    // TopScreen aim (right stick) of player 1's settings.
    std::unique_ptr<Npad> mPad;
    Oot3dNativeGame::NativeAimProfileTransform mAim;
    Oot3dNativeGame::NativeRightStickProfileState mRightStick;
    ThreeDsRecomp::Input::VirtualMotionState mMotion;
#if defined(__SWITCH__)
    // Its controller's six-axis sensor (with its pad).
    std::optional<Oot3dNativeGame::SwitchPlayerTwoMotion> mSixAxis;
    Oot3dNativeGame::SwitchMotionLog mMotionLog{5'000'000};
    Oot3dNativeGame::SwitchMotionLogSample mMotionLogSample;
#endif
    std::atomic<bool> mLeaving{false};
    // No input timeline: START's latch and routing only.
    Oot3dNativeGame::NativeA32InputTimeline mNoTimeline;

    std::mutex mHudMutex;
    Hud mHud;
    std::atomic<std::uint8_t> mShiftFaces{0U};
    SariaPrompts mSariaPrompts;
};

} // namespace Oot3dA32Window
