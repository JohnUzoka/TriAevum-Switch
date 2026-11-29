#pragma once

// Split screen (config/splitscreen_probe mode=view, oot3d_splitscreen_probe.h):
// what makes the second instance player 2, on the probe's thread
// (Oot3dNativeGame::SplitScreenProbeClient).
//
// Its HUD. On the 3DS the hearts, magic, rupees, keys and item buttons are
// the lower screen's (PauseTouchButtons); the upper screen has only the A/B
// atlas. Player 1's TopScreen compositor (Oot3dNativeUiLifecycleBridge,
// BuildTopScreenPresentation) draws them on the upper screen from the
// game's memory, so instance 2 gets its own: a bridge on its memory with its
// own SariaUI HUD state, fed by player 1's projection policy with this
// object's own state at the five UI hook PCs it needs (the input boundary's
// touch-copy latch and View icon, the A atlas and Quest model sites, SariaUI's
// model-view and loading-icon sites; and the frustum with fill=tall). After a
// refresh that closed a frame, its GameplayHud and ocarina lane are built and
// their textures read (its own UI texture provider over its memory, its own
// N64 UI renderer); the session's render thread draws the newest over its
// half (TakeHud). Its other TopScreen hooks (lower-screen pages on the upper
// screen, item I/II and D-pad items, the free camera) are player 1's only.
//
// Its pad (input=pad). Player 2 is controller pad= (default 2), read from
// its npad directly (SDL's pad 0 is controller 1 and the handheld together),
// with player 1's bindings; the left stick is the circle pad (the right
// stick drives only the TopScreen free camera, which instance 2 lacks).
// pad=1 is a test mode for sys-autopilot's virtual controller (controller
// 1): player 1's until player 1 is in gameplay (HandOff), then player 2's
// only, and player 1 keeps the handheld controls (PlayerOneHandheld).

#include "oot3d_n64_ui_renderer.h"
#include "oot3d_native_a32_input.h"
#include "oot3d_native_a32_window_shared.h"
#include "oot3d_native_ui_lifecycle_bridge.h"
#include "oot3d_native_ui_texture_provider.h"
#include "oot3d_saria_hud.h"
#include "oot3d_splitscreen_probe.h"
#include "oot3d_top_screen_config.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace Oot3dA32Window {

class SplitScreenPlayerTwo final : public Oot3dNativeGame::SplitScreenProbeClient {
  public:
    struct Config {
        // Its HUD: player 1's TopScreen settings (none: no HUD).
        bool Hud = false;
        Oot3dNativeGame::TopScreenUiConfig TopScreen;
        bool UiAtlasAvailable = false;
        // SariaUI's layout while that interface is on.
        std::optional<Oot3dNativeGame::SariaHud::Resolved> Saria;
        const Oot3dNativeGame::TopScreenTextureOverridePack* TexturePack = nullptr;
        Oot3dNativeGame::Oot3dNativeUiCustomTextureSource CustomTextures;
        oot3d::ui::Fast3dUiRenderBackend* UiBackend = nullptr;
        // fill=tall: its frustum takes the half's 8:9 shape.
        std::optional<Fast::Oot3d::ScenePresentationPolicy> TallPresentation;
        float FovMultiplier = 1.0F;
        // input=pad: its controller number (1-8) and player 1's bindings.
        bool Pad = false;
        uint32_t PadNumber = 2U;
        std::shared_ptr<Oot3dNativeGame::NativeControlConfigRuntime> Controls;
    };

    explicit SplitScreenPlayerTwo(Config config);
    ~SplitScreenPlayerTwo() override;
    SplitScreenPlayerTwo(const SplitScreenPlayerTwo&) = delete;
    SplitScreenPlayerTwo& operator=(const SplitScreenPlayerTwo&) = delete;

    // For NativeHeadlessInstanceConfig::BlockEntry (none without a HUD or
    // fill=tall).
    [[nodiscard]] Oot3dNativeGame::NativeHeadlessInstanceConfig::BlockEntryHook BlockEntry();

    void Attach(Oot3dNativeGame::NativeHeadlessInstance& instance,
                Oot3dNativeGame::NativeGuestPicaView* view) override;
    Oot3dNativeGame::NativeA32HidState PadInput() override;
    void AfterRefresh(Oot3dNativeGame::NativeHeadlessInstance& instance, bool frameClosed) override;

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
    };
    // Game thread, once per host frame.
    [[nodiscard]] Hud TakeHud();

    // pad=1 (game thread): whether player 1 still owns controller 1, and
    // the hand-off once player 1 is in gameplay.
    [[nodiscard]] bool PadTestMode() const noexcept { return mConfig.Pad && mConfig.PadNumber == 1U; }
    [[nodiscard]] bool HandedOff() const noexcept { return mHandedOff.load(std::memory_order_acquire); }
    void HandOff() noexcept { mHandedOff.store(true, std::memory_order_release); }
    // pad=1 after the hand-off (game thread): the handheld controls, which
    // player 1 reads instead of SDL's pad 0.
    [[nodiscard]] Oot3dNativeGame::NativeSwitchPadSample PlayerOneHandheld();

  private:
    struct Npad;

    Config mConfig;
    // Probe thread: its hook state, bridge, SariaUI HUD and textures.
    NativeWidescreenProjectionState mProjection;
    Oot3dNativeGame::TopScreenExtendedInputFrame mTopScreenInput;
    Oot3dNativeGame::TopScreenInputCadence mTopScreenInputClock;
    Oot3dNativeGame::SariaHudRuntime mSariaHud;
    std::optional<Oot3dNativeGame::Oot3dNativeUiLifecycleBridge> mBridge;
    Oot3dNativeGame::NativeGuestPicaView* mView = nullptr;
    std::optional<Oot3dNativeGame::Oot3dNativeA32UiTextureProvider> mTextures;
    std::optional<oot3d::ui::N64UiFast3dRenderer> mRenderer;
    uint32_t mHudFrames = 0U;
    // Probe thread: its pad and the stick filters of its mapping.
    std::unique_ptr<Npad> mPad;
    Oot3dNativeGame::NativeRightStickProfileState mRightStick;
    ThreeDsRecomp::Input::VirtualMotionState mMotion;
    // Game thread: the handheld (pad=1).
    std::unique_ptr<Npad> mHandheld;
    std::atomic<bool> mHandedOff{false};

    std::mutex mHudMutex;
    Hud mHud;
};

} // namespace Oot3dA32Window
