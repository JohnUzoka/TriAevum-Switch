// Split screen: instance 2 as player 2, its HUD and its pad
// (oot3d_native_a32_window_player_two.h).
#include "oot3d_native_a32_window_player_two.h"

#include "oot3d_game_log.h"
#include "oot3d_top_screen_input_cadence.h"

#include <algorithm>
#include <iterator>
#include <utility>

#if defined(__SWITCH__)
#include <switch.h>
#endif

namespace Oot3dA32Window {

// One npad (or the handheld) read straight through libnx; nothing elsewhere.
struct SplitScreenPlayerTwo::Npad {
#if defined(__SWITCH__)
    PadState State{};
    explicit Npad(uint64_t idMask) { padInitializeWithMask(&State, idMask); }
#else
    explicit Npad(uint64_t) {}
#endif
    Oot3dNativeGame::NativeSwitchPadSample Read() {
        Oot3dNativeGame::NativeSwitchPadSample sample;
#if defined(__SWITCH__)
        padUpdate(&State);
        if (!padIsConnected(&State)) return sample;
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
#endif
        return sample;
    }
};

namespace {

// libnx HidNpadIdType: No1..No8 are 0..7, the handheld 0x20.
constexpr uint64_t kHandheldIdMask = 1ULL << 0x20U;

} // namespace

SplitScreenPlayerTwo::SplitScreenPlayerTwo(Config config)
    : mConfig(std::move(config)),
      mSariaHud(mConfig.Saria.value_or(Oot3dNativeGame::SariaHud::Resolve())) {
    if (mConfig.Pad) mPad = std::make_unique<Npad>(1ULL << (mConfig.PadNumber - 1U));
    if (PadTestMode()) mHandheld = std::make_unique<Npad>(kHandheldIdMask);
    if (mConfig.TallPresentation.has_value()) {
        mProjection.Projection.Presentation = *mConfig.TallPresentation;
        mProjection.Projection.FovMultiplier = mConfig.FovMultiplier;
    }
}

SplitScreenPlayerTwo::~SplitScreenPlayerTwo() = default;

Oot3dNativeGame::NativeHeadlessInstanceConfig::BlockEntryHook SplitScreenPlayerTwo::BlockEntry() {
    std::vector<uint32_t> pcs;
    // Its frustum: the half's 8:9 shape (only the frustum PC; its actor
    // culling stays the game's own).
    if (mConfig.TallPresentation.has_value()) pcs.push_back(kMtx4x4BuildFrustum);
    if (mConfig.Hud) {
        pcs.insert(pcs.end(), {Oot3dNativeGame::kTopScreenInputUpdateBoundary,
                               Oot3dNativeGame::kTopScreenQuestSubmitModelsHook,
                               Oot3dNativeGame::kTopScreenQuestMaterializedHook,
                               Oot3dNativeGame::kTopScreenQuestDrawHook});
        if (mConfig.Saria.has_value())
            pcs.insert(pcs.end(), Oot3dNativeGame::kSariaHudHookPcs.begin(),
                       Oot3dNativeGame::kSariaHudHookPcs.end());
    }
    if (pcs.empty()) return {};
    return {&ApplyNativeWidescreenProjectionPolicy, &mProjection, std::move(pcs)};
}

void SplitScreenPlayerTwo::Attach(Oot3dNativeGame::NativeHeadlessInstance& instance,
                                  Oot3dNativeGame::NativeGuestPicaView* view) {
    mView = view;
    if (!mConfig.Hud || view == nullptr) return;
    auto& memory = instance.Process().Memory();
    auto& bridge = mBridge.emplace(memory);
    bridge.SetTopScreenConfig(mConfig.TopScreen);
    bridge.SetTopScreenUiAtlasAvailable(mConfig.UiAtlasAvailable);
    bridge.SetSariaHud(mConfig.Saria.has_value() ? &mSariaHud : nullptr);
    // Player 1's policy, at this object's PCs only (BlockEntry): no
    // observable exits (no product hook resumes them here), no pages.
    mProjection.TopScreenUiProfile = true;
    mProjection.TopScreenConfig = mConfig.TopScreen;
    mProjection.TraceMemory = &memory;
    mProjection.UiLifecycleBridge = &bridge;
    mProjection.TopScreenInput = &mTopScreenInput;
    mProjection.TopScreenInputClock = &mTopScreenInputClock;
    if (mConfig.Saria.has_value()) mProjection.SariaHud = &mSariaHud;
}

Oot3dNativeGame::NativeA32HidState SplitScreenPlayerTwo::PadInput() {
    if (mPad == nullptr || (PadTestMode() && !HandedOff())) return {};
    const auto pad = mPad->Read();
    const auto config = mConfig.Controls != nullptr ? mConfig.Controls->Snapshot().Config
                                                    : Oot3dNativeGame::NativeControlDefaults();
    const auto host = Oot3dNativeGame::MapNativeSwitchPadHostInput(config, pad);
    return Oot3dNativeGame::MapNativeControlInput(config, host, {}, &mRightStick, true, &mMotion).Hid;
}

void SplitScreenPlayerTwo::AfterRefresh(Oot3dNativeGame::NativeHeadlessInstance&, bool frameClosed) {
    if (!mBridge.has_value() || !frameClosed) return;
    if (!mRenderer.has_value()) {
        // Its textures through the view's physical memory (made at Start).
        const auto* memory = mView->MemoryView();
        if (memory == nullptr || mConfig.UiBackend == nullptr) return;
        auto& textures = mTextures.emplace(*memory, mConfig.TexturePack);
        textures.SetCustomTextureSource(mConfig.CustomTextures);
        mRenderer.emplace(*mConfig.UiBackend, &*mTextures);
    }
    auto& bridge = *mBridge;
    bridge.BeginHostFrame(++mHudFrames);
    auto gameplay = bridge.BuildTopScreenPresentation(oot3d::ui::UiSubsystem::GameplayHud);
    auto ocarina = bridge.BuildTopScreenPresentation(oot3d::ui::UiSubsystem::TouchControls);
    auto prepared = mRenderer->PrepareTextures(gameplay);
    auto preparedOcarina = mRenderer->PrepareTextures(ocarina);
    prepared.insert(prepared.end(), std::make_move_iterator(preparedOcarina.begin()),
                    std::make_move_iterator(preparedOcarina.end()));
    const bool saria = bridge.SariaHudActive();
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

Oot3dNativeGame::NativeSwitchPadSample SplitScreenPlayerTwo::PlayerOneHandheld() {
    return mHandheld != nullptr ? mHandheld->Read() : Oot3dNativeGame::NativeSwitchPadSample{};
}

} // namespace Oot3dA32Window
