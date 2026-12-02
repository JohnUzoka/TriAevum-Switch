// Switch thread policy (oot3d_switch_thread_layout.h): role ->
// priority/cores per layout, parsing of config/thread_layout.
#include "oot3d_switch_thread_layout.h"

#include <cstdlib>
#include <iostream>

namespace {

using namespace Oot3dNativeGame;

void Require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "oot3d_switch_thread_layout_tests: " << message << '\n';
        std::exit(1);
    }
}

constexpr uint32_t kAllCores = 0x7U;

SwitchThreadPlacement Place(SwitchThreadLayout layout, SwitchThreadRole role,
                            uint32_t mask = kAllCores) {
    return ResolveSwitchThreadPlacement(layout, role, mask);
}

void TestParse() {
    auto config = ParseSwitchThreadLayoutConfig("");
    Require(config.Valid && config.Layout == SwitchThreadLayout::Fixed &&
                config.PacerSpinMicroseconds == 0,
            "empty file must be fixed with no pacer spin");
    config = ParseSwitchThreadLayoutConfig("float\n");
    Require(config.Valid && config.Layout == SwitchThreadLayout::Float, "float");
    config = ParseSwitchThreadLayoutConfig("legacy");
    Require(config.Valid && config.Layout == SwitchThreadLayout::Legacy &&
                config.PacerSpinMicroseconds == 500,
            "legacy must restore the 500 us pacer spin");
    config = ParseSwitchThreadLayoutConfig("float pacer_spin_us=200\r\n");
    Require(config.Valid && config.Layout == SwitchThreadLayout::Float &&
                config.PacerSpinMicroseconds == 200,
            "explicit spin after the mode");
    config = ParseSwitchThreadLayoutConfig("legacy,pacer_spin_us=0");
    Require(config.Valid && config.PacerSpinMicroseconds == 0,
            "explicit spin overrides the legacy default");
    config = ParseSwitchThreadLayoutConfig("pacer_spin_us=50");
    Require(config.Valid && config.Layout == SwitchThreadLayout::Fixed &&
                config.PacerSpinMicroseconds == 50,
            "spin alone keeps fixed");
    config = ParseSwitchThreadLayoutConfig("turbo");
    Require(!config.Valid && config.Layout == SwitchThreadLayout::Fixed,
            "unknown mode falls back to fixed, marked invalid");
    config = ParseSwitchThreadLayoutConfig("fixed pacer_spin_us=abc");
    Require(!config.Valid && config.PacerSpinMicroseconds == 0,
            "bad spin value is ignored");
    config = ParseSwitchThreadLayoutConfig("fixed pacer_spin_us=99999");
    Require(!config.Valid && config.PacerSpinMicroseconds == 0,
            "spin above 4 ms is refused");
}

// What must never happen in any layout: a service thread on the game's
// core or with a priority able to preempt render/plans/audio;
// render/plans above the game; audio below the render thread.
void TestInvariants() {
    for (const auto layout : {SwitchThreadLayout::Fixed, SwitchThreadLayout::Float,
                              SwitchThreadLayout::Legacy}) {
        const auto game = Place(layout, SwitchThreadRole::Game);
        const auto render = Place(layout, SwitchThreadRole::Render);
        const auto plan = Place(layout, SwitchThreadRole::PicaPlan);
        const auto audio = Place(layout, SwitchThreadRole::HostAudio);
        const auto sdlAudio = Place(layout, SwitchThreadRole::SdlAudio);
        const auto service = Place(layout, SwitchThreadRole::Service);
        Require(game.CoreMask == 0x1U && game.IdealCore == 0, "game owns core 0");
        Require((render.CoreMask & 0x1U) == 0U && (plan.CoreMask & 0x1U) == 0U &&
                    (audio.CoreMask & 0x1U) == 0U && (sdlAudio.CoreMask & 0x1U) == 0U &&
                    (service.CoreMask & 0x1U) == 0U,
                "no other thread may run on the game's core");
        Require(render.Priority > game.Priority && plan.Priority > render.Priority,
                "render below the game, plan worker below render");
        Require(audio.Priority < render.Priority && sdlAudio.Priority < render.Priority,
                "audio must preempt the render thread");
        Require(render.CoreMask != 0U &&
                    (render.CoreMask & (1U << render.IdealCore)) != 0U,
                "render ideal core inside its mask");
        if (layout != SwitchThreadLayout::Legacy) {
            Require(service.Priority == kSwitchServicePriority &&
                        service.Priority > plan.Priority,
                    "service threads below every thread that matters");
            Require(service.CoreMask == 0x6U, "service threads float on cores 1|2");
            Require(sdlAudio.CoreMask == 0x2U && sdlAudio.IdealCore == 1,
                    "SDL audio joins the host audio on core 1");
        }
    }
}

void TestLayouts() {
    auto render = Place(SwitchThreadLayout::Fixed, SwitchThreadRole::Render);
    Require(render.CoreMask == 0x4U && render.IdealCore == 2 &&
                render.Priority == 0x2D,
            "fixed: render pinned to core 2 at 0x2D");
    auto plan = Place(SwitchThreadLayout::Fixed, SwitchThreadRole::PicaPlan);
    Require(plan.CoreMask == 0x2U && plan.Priority == 0x2E, "fixed: plan on core 1");
    render = Place(SwitchThreadLayout::Float, SwitchThreadRole::Render);
    Require(render.CoreMask == 0x6U && render.IdealCore == 2,
            "float: render may run on cores 1|2, ideal 2");
    plan = Place(SwitchThreadLayout::Float, SwitchThreadRole::PicaPlan);
    Require(plan.CoreMask == 0x6U && plan.IdealCore == 1,
            "float: plan worker on cores 1|2, ideal 1");
    const auto audio = Place(SwitchThreadLayout::Float, SwitchThreadRole::HostAudio);
    Require(audio.CoreMask == 0x2U, "audio stays pinned in float");
    // Legacy = the previous code exactly.
    const auto service = Place(SwitchThreadLayout::Legacy, SwitchThreadRole::Service);
    Require(service.Priority == 0x2C && service.IdealCore == -2 && service.CoreMask == 0U,
            "legacy: new pthreads at the game's priority, alternating cores");
    const auto sdl = Place(SwitchThreadLayout::Legacy, SwitchThreadRole::SdlAudio);
    Require(sdl.Priority == 0x2B && sdl.IdealCore == -1 && sdl.CoreMask == 0U,
            "legacy: SDL audio keeps its creation core");
}

void TestProcessMask() {
    // Process without core 2: fixed leaves the render thread alone; float
    // keeps core 1.
    auto render = Place(SwitchThreadLayout::Fixed, SwitchThreadRole::Render, 0x3U);
    Require(render.CoreMask == 0U && render.IdealCore == -1,
            "fixed render without core 2: affinity left alone");
    render = Place(SwitchThreadLayout::Float, SwitchThreadRole::Render, 0x3U);
    Require(render.CoreMask == 0x2U && render.IdealCore == 1,
            "float render without core 2: core 1 is ideal");
    const auto game = Place(SwitchThreadLayout::Fixed, SwitchThreadRole::Game, 0x6U);
    Require(game.CoreMask == 0U && game.IdealCore == -1,
            "game without core 0: affinity left alone");
}

// config/second_core: the guest's second core never shares core 0 with the
// game thread, never preempts audio or render, preempts the plan worker of
// its core and stays above the time-sliced service threads, in every layout.
void TestGuestCore1() {
    for (const auto layout : {SwitchThreadLayout::Fixed, SwitchThreadLayout::Float,
                              SwitchThreadLayout::Legacy}) {
        const auto core1 = Place(layout, SwitchThreadRole::GuestCore1);
        Require(core1.CoreMask == 0x2U && core1.IdealCore == 1,
                "second guest core pinned to core 1");
        Require(core1.Priority > Place(layout, SwitchThreadRole::HostAudio).Priority &&
                    core1.Priority < Place(layout, SwitchThreadRole::PicaPlan).Priority &&
                    core1.Priority >= Place(layout, SwitchThreadRole::Render).Priority &&
                    core1.Priority < kSwitchServicePriority,
                "second guest core below audio and render, above the plan worker and services");
    }
    Require(std::string_view(SwitchThreadRoleName(SwitchThreadRole::GuestCore1)) ==
                "guest_core1",
            "second guest core is named in the threads: summary");
}

// config/split_screen: a second game instance never shares core 0 with
// the game thread nor core 2 with the render thread; it preempts the plan
// worker on core 1 (player 1's loads made it wait there), never the audio
// threads, and stays above the time-sliced service threads.
void TestGuestInstance() {
    for (const auto layout : {SwitchThreadLayout::Fixed, SwitchThreadLayout::Float,
                              SwitchThreadLayout::Legacy}) {
        const auto instance = Place(layout, SwitchThreadRole::GuestInstance);
        Require(instance.CoreMask == 0x2U && instance.IdealCore == 1,
                "second instance pinned to core 1 (core 2 stays the render thread's)");
        Require(instance.Priority < Place(layout, SwitchThreadRole::PicaPlan).Priority &&
                    instance.Priority > Place(layout, SwitchThreadRole::HostAudio).Priority &&
                    instance.Priority > Place(layout, SwitchThreadRole::SdlAudio).Priority &&
                    instance.Priority < kSwitchServicePriority,
                "second instance above the plan worker, below audio, above services");
    }
    Require(std::string_view(SwitchThreadRoleName(SwitchThreadRole::GuestInstance)) ==
                "guest_instance",
            "second instance is named in the threads: summary");
}

constexpr SwitchThreadLayout kLayouts[] = {SwitchThreadLayout::Fixed, SwitchThreadLayout::Float,
                                           SwitchThreadLayout::Legacy};

// A thread of `role` while a second instance runs (`offload`: config/offload_split).
SwitchThreadPlacement Split(SwitchThreadLayout layout, SwitchThreadRole role, bool offload,
                            uint32_t mask = kAllCores) {
    return ResolveSecondInstancePlacement(layout, role, mask, offload);
}

bool Same(const SwitchThreadPlacement& left, const SwitchThreadPlacement& right) {
    return left.Priority == right.Priority && left.IdealCore == right.IdealCore &&
           left.CoreMask == right.CoreMask;
}

// While a second instance holds core 1, the plan worker may also take core
// 2, still below the render thread there (which it never preempts) and with
// its own priority; without core 2 in the process, its role's cores.
void TestSecondInstancePlan() {
    for (const auto layout : kLayouts) {
        for (const bool offload : {false, true}) {
            const auto plan = Split(layout, SwitchThreadRole::PicaPlan, offload);
            Require(plan.CoreMask == 0x6U && plan.IdealCore == 1,
                    "second instance: plan worker on cores 1|2, ideal 1");
            Require(plan.Priority == Place(layout, SwitchThreadRole::PicaPlan).Priority &&
                        plan.Priority > Place(layout, SwitchThreadRole::Render).Priority &&
                        plan.Priority > Place(layout, SwitchThreadRole::GuestInstance).Priority,
                    "second instance: plan worker keeps its priority, below render and the instance");
        }
    }
    const auto withoutCore2 = Split(SwitchThreadLayout::Fixed, SwitchThreadRole::PicaPlan, true, 0x3U);
    Require(withoutCore2.CoreMask == 0x2U && withoutCore2.IdealCore == 1,
            "second instance without core 2: plan worker stays on core 1");
    const auto withoutCore1 = Split(SwitchThreadLayout::Fixed, SwitchThreadRole::PicaPlan, true, 0x5U);
    Require(withoutCore1.CoreMask == 0U && withoutCore1.IdealCore == -1,
            "second instance without core 1: plan worker's affinity left alone");
}

// Player 2's plan worker (split_plan): core 2 only, away from player 2's game
// thread on core 1, at the plan worker's priority: below the render thread
// it shares core 2 with (never preempts it) and below both games, above the
// time-sliced service threads. A second instance leaves it where it is.
void TestSplitPlan() {
    for (const auto layout : kLayouts) {
        const auto worker = Place(layout, SwitchThreadRole::SplitPlan);
        Require(worker.CoreMask == 0x4U && worker.IdealCore == 2, "split_plan: core 2 only");
        Require(worker.Priority == kSwitchPicaPlanPriority &&
                    worker.Priority > Place(layout, SwitchThreadRole::Render).Priority &&
                    worker.Priority > Place(layout, SwitchThreadRole::Game).Priority &&
                    worker.Priority > Place(layout, SwitchThreadRole::GuestInstance).Priority &&
                    worker.Priority < kSwitchServicePriority,
                "split_plan: below render and both games, above the service threads");
        for (const bool offload : {false, true}) {
            Require(Same(Split(layout, SwitchThreadRole::SplitPlan, offload), worker),
                    "split_plan: its own placement while split");
        }
    }
    const auto withoutCore2 = Place(SwitchThreadLayout::Fixed, SwitchThreadRole::SplitPlan, 0x3U);
    Require(withoutCore2.CoreMask == 0U && withoutCore2.IdealCore == -1,
            "split_plan without core 2: affinity left alone");
    Require(std::string_view(SwitchThreadRoleName(SwitchThreadRole::SplitPlan)) == "split_plan",
            "player 2's plan worker is named in the threads: summary");
}

// config/offload_split: while split the audio threads leave player 2's
// core 1 for core 2 at their priority (above the render thread there, as
// audio is above every thread on its core); without it, or without core 2 in
// the process, their role's cores; legacy's SDL audio keeps its creation core.
void TestSecondInstanceAudio() {
    for (const auto layout : kLayouts) {
        for (const auto role : {SwitchThreadRole::HostAudio, SwitchThreadRole::SdlAudio}) {
            const auto alone = Place(layout, role);
            Require(Same(Split(layout, role, false), alone),
                    "without offload_split the audio threads keep their cores");
            const auto moved = Split(layout, role, true);
            if (alone.CoreMask == 0U) {
                Require(Same(moved, alone), "legacy SDL audio: affinity left alone");
                continue;
            }
            Require(moved.CoreMask == 0x4U && moved.IdealCore == 2 && moved.Priority == alone.Priority,
                    "offload_split: audio on core 2 at its priority");
            Require(moved.Priority < Place(layout, SwitchThreadRole::Render).Priority,
                    "offload_split: audio still preempts the render thread");
            Require(Same(Split(layout, role, true, 0x3U), Place(layout, role, 0x3U)),
                    "offload_split without core 2: audio keeps its role's cores");
        }
    }
}

// Whatever a second instance moves: no thread but the game's on core 0;
// on core 1 nothing but the audio threads (without offload_split) preempts
// player 2's game thread; on core 2 nothing but the audio threads preempts
// the render thread; the roles it does not move keep their placement.
void TestSecondInstanceInvariants() {
    for (const auto layout : kLayouts) {
        const int render = Place(layout, SwitchThreadRole::Render).Priority;
        const int instance = Place(layout, SwitchThreadRole::GuestInstance).Priority;
        for (const bool offload : {false, true}) {
            for (uint8_t index = 0U; index < static_cast<uint8_t>(SwitchThreadRole::Count); ++index) {
                const auto role = static_cast<SwitchThreadRole>(index);
                const auto split = Split(layout, role, offload);
                const bool audio = role == SwitchThreadRole::HostAudio || role == SwitchThreadRole::SdlAudio;
                if (!SwitchRoleMovesForSecondInstance(role)) {
                    Require(Same(split, Place(layout, role)),
                            "a role the second instance does not move keeps its placement");
                }
                Require(role == SwitchThreadRole::Game || (split.CoreMask & 0x1U) == 0U,
                        "split: no thread but the game's on core 0");
                Require(split.CoreMask == 0U || (split.CoreMask & (1U << split.IdealCore)) != 0U,
                        "split: ideal core inside the mask");
                if (role != SwitchThreadRole::GuestInstance && !audio && (split.CoreMask & 0x2U) != 0U) {
                    Require(split.Priority >= instance,
                            "split: nothing but audio preempts player 2's game thread on core 1");
                }
                if (role != SwitchThreadRole::Render && !audio && (split.CoreMask & 0x4U) != 0U) {
                    Require(split.Priority > render,
                            "split: nothing but audio preempts the render thread on core 2");
                }
                if (audio && offload && split.CoreMask != 0U) {
                    Require((split.CoreMask & 0x2U) == 0U,
                            "offload_split: the audio threads leave player 2's core 1");
                }
            }
        }
    }
}

} // namespace

int main() {
    TestParse();
    TestInvariants();
    TestLayouts();
    TestProcessMask();
    TestGuestCore1();
    TestGuestInstance();
    TestSecondInstancePlan();
    TestSplitPlan();
    TestSecondInstanceAudio();
    TestSecondInstanceInvariants();
    std::cout << "oot3d_switch_thread_layout_tests: ok\n";
    return 0;
}
