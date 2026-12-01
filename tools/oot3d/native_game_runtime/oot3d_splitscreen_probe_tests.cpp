// Split-screen step 1 (oot3d_native_headless_instance.h,
// oot3d_splitscreen_probe.h): the headless GPU's interrupts (the frontend's
// IRQ rule, masks, grouped writes, auto-stop, transfers without a copy), the
// options, the panel's text, player 2's file copy, the scripted input, the
// window line, and the drop-in join (oot3d_split_screen_join.h): its phases
// and the panel's layout.
#include "oot3d_native_headless_instance.h"
#include "oot3d_native_pica_frontend.h"
#include "oot3d_split_screen_join.h"
#include "oot3d_splitscreen_probe.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace Oot3dNativeGame;

void Require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

constexpr uint32_t kSubmitList = static_cast<uint32_t>(Oot3dGspCommandId::SubmitCommandList);
constexpr uint8_t kP3d = static_cast<uint8_t>(Oot3dPicaInterruptId::P3d);

// One PICA command: value, header (id, byte mask, extra words, grouped).
void Command(std::vector<uint32_t>& list, uint32_t id, uint32_t value, uint32_t mask = 0xFU,
             std::vector<uint32_t> extra = {}, bool grouped = false) {
    list.push_back(value);
    list.push_back(id | (mask << 16U) | (static_cast<uint32_t>(extra.size()) << 20U) |
                   (grouped ? 0x80000000U : 0U));
    list.insert(list.end(), extra.begin(), extra.end());
    if ((list.size() & 1U) != 0U) list.push_back(0U);
}

std::vector<uint8_t> Submit(HeadlessPicaBridge& bridge, const std::vector<uint32_t>& list,
                            uint32_t control = kSubmitList) {
    NativeA32CtrPicaSubmissionResult result;
    std::string error;
    Require(bridge.SubmitGspCommand(control, {}, list, &result, &error), "submission accepted");
    std::vector<uint8_t> interrupts;
    Require(bridge.TakePendingInterrupts(&interrupts, &error), "interrupts taken");
    return interrupts;
}

void TestCommandListInterrupts() {
    HeadlessPicaBridge bridge;
    // The game's list end: compare 0x12345678 (reset value), request with a
    // matching byte, auto-stop on (reset value): one P3D, nothing after it.
    std::vector<uint32_t> list;
    Command(list, 0x010U, 0x00000078U);
    Command(list, 0x010U, 0x00000078U);
    Require(Submit(bridge, list) == std::vector<uint8_t>{kP3d}, "auto-stop: one P3D per list");
    Require(bridge.Stats().CommandLists == 1U && bridge.Stats().P3dInterrupts == 1U, "counted");

    // No byte matches: no interrupt.
    list.clear();
    Command(list, 0x020U, 0xAAAAAAAAU);
    Command(list, 0x010U, 0x11111111U);
    Require(Submit(bridge, list).empty(), "no match, no P3D");

    // Auto-stop off: every matching request raises one.
    list.clear();
    Command(list, 0x034U, 0U);
    Command(list, 0x010U, 0x000000AAU, 0x1U);
    Command(list, 0x010U, 0x000000AAU, 0x1U);
    Require(Submit(bridge, list).size() == 2U, "without auto-stop each request raises P3D");

    // A grouped burst from 0x00F reaches 0x010 with its first extra word; the
    // mask keeps the request's other bytes.
    list.clear();
    Command(list, 0x034U, 1U);
    Command(list, 0x020U, 0x55000000U);
    Command(list, 0x00FU, 0U, 0x8U, {0x55000000U}, true);
    Require(Submit(bridge, list) == std::vector<uint8_t>{kP3d}, "grouped write reaches the request");

    // Truncated extra data is refused, like the frontend.
    list = {0U, 0x010U | (0xFU << 16U) | (4U << 20U)};
    NativeA32CtrPicaSubmissionResult result;
    std::string error;
    Require(!bridge.SubmitGspCommand(kSubmitList, {}, list, &result, &error) && !error.empty(),
            "truncated list refused");
}

void TestTransfers() {
    HeadlessPicaBridge bridge;
    NativeA32CtrPicaSubmissionResult result;
    std::string error;
    Require(bridge.SubmitGspCommand(static_cast<uint32_t>(Oot3dGspCommandId::DisplayTransfer), {}, {},
                                    &result, &error) &&
                result.DisplayTransferCpuCopySuppressed && !result.DisplayTransferDeferredToGpu,
            "display transfer: no copy, PPF from the host services");
    Require(bridge.SubmitGspCommand(static_cast<uint32_t>(Oot3dGspCommandId::MemoryFill), {}, {},
                                    &result, &error) &&
                !result.MemoryFillDeferredToGpu,
            "memory fill on the CPU, PSC from the host services");
    std::vector<uint8_t> interrupts;
    Require(bridge.TakePendingInterrupts(&interrupts, &error) && interrupts.empty(),
            "the bridge raises nothing for them itself");
    Require(bridge.Stats().Transfers == 1U && bridge.Stats().Fills == 1U, "counted");
}

void TestOptions() {
    const auto defaults = ParseSplitScreenProbeOptions("");
    Require(defaults.On && defaults.PlayerTwoFile == 0U && defaults.Minutes == 0U && defaults.LogSeconds == 5U &&
                defaults.HostCores == SplitScreenProbeOptions::Cores::Core1 &&
                defaults.Script == SplitScreenProbeOptions::Input::Pad &&
                defaults.SaveFolder == "savedata-p2" &&
                defaults.Presentation == SplitScreenProbeOptions::Mode::View &&
                defaults.Layout == SplitScreenProbeOptions::Fill::Tall && defaults.Pad == 0U &&
                defaults.Priority == 0U && defaults.Holding == SplitScreenProbeOptions::Controllers::Separate &&
                defaults.Link,
            "defaults: drop-in on, any second controller, player 2 in the right half, tall, linked");
    std::vector<std::string> rejected;
    const auto options = ParseSplitScreenProbeOptions(
        " minutes=12\tcore=2 input=menu log_s=10 save=savedata-p3 mode=view fill=tall\n", &rejected);
    Require(rejected.empty() && options.Minutes == 12U && options.LogSeconds == 10U &&
                options.HostCores == SplitScreenProbeOptions::Cores::Core2 &&
                options.Script == SplitScreenProbeOptions::Input::Menu &&
                options.SaveFolder == "savedata-p3" &&
                options.Presentation == SplitScreenProbeOptions::Mode::View &&
                options.Layout == SplitScreenProbeOptions::Fill::Tall,
            "every option");
    Require(ParseSplitScreenProbeOptions("fill=zoom input=save").Layout == SplitScreenProbeOptions::Fill::Zoom &&
                ParseSplitScreenProbeOptions("fill=zoom input=save").Script == SplitScreenProbeOptions::Input::Save &&
                ParseSplitScreenProbeOptions("fill=letterbox").Layout == SplitScreenProbeOptions::Fill::Letterbox,
            "fill=zoom, fill=letterbox, input=save");
    const auto pad = ParseSplitScreenProbeOptions("input=pad pad=1", &rejected);
    Require(rejected.empty() && pad.Script == SplitScreenProbeOptions::Input::Pad && pad.Pad == 1U &&
                ParseSplitScreenProbeOptions("pad=8").Pad == 8U,
            "input=pad, pad=1 (sys-autopilot's controller) to 8");
    rejected.clear();
    Require(ParseSplitScreenProbeOptions("priority=0x2D core=any", &rejected).Priority == 0x2DU &&
                ParseSplitScreenProbeOptions("priority=59").Priority == 0x3BU &&
                ParseSplitScreenProbeOptions("priority=0x2c").Priority == 0x2CU && rejected.empty(),
            "priority=, hex or decimal, 0x2C to 0x3B");
    rejected.clear();
    const auto joyCons = ParseSplitScreenProbeOptions("controllers=joycons input=pad pad=3", &rejected);
    Require(rejected.empty() && joyCons.Holding == SplitScreenProbeOptions::Controllers::JoyCons &&
                joyCons.Pad == 3U &&
                ParseSplitScreenProbeOptions("controllers=joycons controllers=separate").Holding ==
                    SplitScreenProbeOptions::Controllers::Separate,
            "controllers=joycons|separate");
    // Controller 1 is player 1's with Joy-Cons: pad=1 falls back to any.
    const auto clash = ParseSplitScreenProbeOptions("pad=1 controllers=joycons", &rejected);
    Require(clash.Pad == 0U && rejected.size() == 1U && rejected[0] == "pad=1",
            "pad=1 with controllers=joycons is refused (any controller)");
    rejected.clear();
    Require(!ParseSplitScreenProbeOptions("link=off", &rejected).Link &&
                ParseSplitScreenProbeOptions("link=off link=on", &rejected).Link && rejected.empty(),
            "link=on|off");
    rejected.clear();
    const auto bad = ParseSplitScreenProbeOptions(
        "minutes=x core=3 log_s=0 save=../savedata save=savedata input=walk loud mode=split fill=wide pad=0 pad=9 "
        "priority=0x2B priority=60 priority=0x priority= controllers=sideways link=yes split=yes p2file=4 p2file=0",
        &rejected);
    Require(rejected.size() == 20U && bad.Minutes == 0U && bad.SaveFolder == "savedata" + std::string("-p2") &&
                bad.Pad == 0U && bad.Priority == 0U &&
                bad.Holding == SplitScreenProbeOptions::Controllers::Separate && bad.Link && bad.On &&
                bad.PlayerTwoFile == 0U && bad.Presentation == SplitScreenProbeOptions::Mode::View &&
                bad.Layout == SplitScreenProbeOptions::Fill::Tall,
            "malformed words keep the defaults and are named");
    rejected.clear();
    const auto on = ParseSplitScreenProbeOptions("split=on p2file=3", &rejected);
    Require(rejected.empty() && on.On && on.PlayerTwoFile == 3U &&
                ParseSplitScreenProbeOptions("p2file=2 p2file=own").PlayerTwoFile == 0U &&
                !ParseSplitScreenProbeOptions("split=on split=off").On,
            "split=on|off, p2file=own|1|2|3");
    rejected.clear();
    Require(!defaults.JoyConTest.has_value() &&
                ParseSplitScreenProbeOptions("joycon_test=left", &rejected).JoyConTest == NativeJoyConSide::Left &&
                ParseSplitScreenProbeOptions("joycon_test=right", &rejected).JoyConTest == NativeJoyConSide::Right &&
                rejected.empty() && !ParseSplitScreenProbeOptions("joycon_test=up", &rejected).JoyConTest &&
                rejected.size() == 1U,
            "joycon_test=left|right (test word)");
}

// The panel's words (split=, p2file=) replace theirs; the hidden words
// (fill=, link=, controllers=) and the test words stay as they are.
void TestSettingText() {
    SplitScreenProbeOptions setting;
    Require(UpdateSplitScreenSettingText("", setting) == "split=on p2file=own\n", "the panel's words from nothing");
    setting.On = false;
    setting.PlayerTwoFile = 2U;
    // Not the panel's: written as the file has them.
    setting.Layout = SplitScreenProbeOptions::Fill::Letterbox;
    setting.Link = true;
    const std::string text = UpdateSplitScreenSettingText(
        "minutes=0 mode=view fill=tall input=menu split=on\tpriority=0x2F link=off controllers=joycons\n", setting);
    Require(text == "split=off p2file=2 minutes=0 mode=view fill=tall input=menu priority=0x2F link=off "
                    "controllers=joycons\n",
            "hidden and test words kept, the panel's replaced");
    std::vector<std::string> rejected;
    const auto parsed = ParseSplitScreenProbeOptions(text, &rejected);
    Require(rejected.empty() && !parsed.On && parsed.PlayerTwoFile == 2U &&
                parsed.Layout == SplitScreenProbeOptions::Fill::Tall && !parsed.Link &&
                parsed.Holding == SplitScreenProbeOptions::Controllers::JoyCons &&
                parsed.Script == SplitScreenProbeOptions::Input::Menu && parsed.Priority == 0x2FU,
            "the written text reads back");
}

// fill=tall (the default): zoom in the surveyed rooms, per player, decided
// only at a new scene id; fill=zoom and fill=letterbox as chosen everywhere.
void TestTallFill() {
    using Fill = SplitScreenProbeOptions::Fill;
    // The user's list (game-reported ids): Link's house, Twins', Mido's,
    // Saria's, Bombchu shop, Zora shop, Kokiri shop, Happy Mask shop,
    // Know-It-All brothers', Goron shop.
    for (const int scene : {52, 39, 40, 41, 50, 47, 45, 51, 38, 46})
        Require(SplitScreenSceneFill(Fill::Tall, scene) == Fill::Zoom, "a zoom room zooms under tall");
    Require(kSplitScreenZoomScenes.size() == 10U, "exactly the ten rooms");
    // The survey's minor-gap rooms left out of the list, and others.
    for (const int scene : {77, 66, 43, 16, 49, 85, 0, 81, 55})
        Require(SplitScreenSceneFill(Fill::Tall, scene) == Fill::Tall, "elsewhere tall");
    Require(SplitScreenSceneFill(Fill::Zoom, 85) == Fill::Zoom && SplitScreenSceneFill(Fill::Zoom, 52) == Fill::Zoom &&
                SplitScreenSceneFill(Fill::Letterbox, 52) == Fill::Letterbox &&
                SplitScreenSceneFill(Fill::Letterbox, 85) == Fill::Letterbox,
            "fill=zoom and fill=letterbox are kept in every scene");

    // An existing file: no fill word reads as tall (and the panel adds none);
    // a chosen fill=zoom stays zoom through the panel's rewrite.
    SplitScreenProbeOptions setting;
    setting.PlayerTwoFile = 1U;
    const std::string bare = UpdateSplitScreenSettingText("split=on p2file=own\n", setting);
    Require(bare.find("fill=") == std::string::npos && ParseSplitScreenProbeOptions(bare).Layout == Fill::Tall,
            "no fill word: tall, and none written");
    const std::string zoom = UpdateSplitScreenSettingText("split=on fill=zoom\n", setting);
    Require(ParseSplitScreenProbeOptions(zoom).Layout == Fill::Zoom, "fill=zoom kept");

    // Each player's half: from the title (no scene) tall; a scene load picks;
    // the same scene again (every frame) or no scene (between states)
    // never changes it; the two halves follow their own player.
    SplitScreenFillFollower playerOne(Fill::Tall), playerTwo(Fill::Tall);
    Require(playerOne.Shown() == Fill::Tall && !playerOne.Observe(-1), "tall at the title");
    Require(!playerOne.Observe(85) && playerOne.Shown() == Fill::Tall, "Kokiri Forest: tall, no change");
    Require(playerOne.Observe(52) && playerOne.Shown() == Fill::Zoom, "Link's house loads: zoom");
    Require(playerTwo.Shown() == Fill::Tall && !playerTwo.Observe(85) && playerTwo.Shown() == Fill::Tall,
            "player 2's half keeps its own fill");
    for (int frame = 0; frame < 120; ++frame)
        Require(!playerOne.Observe(frame % 2 == 0 ? 52 : -1) && playerOne.Shown() == Fill::Zoom,
                "no change within the scene (or between reads)");
    Require(!playerOne.Observe(45) && playerOne.Shown() == Fill::Zoom, "zoom room to zoom room: no change");
    Require(playerOne.Observe(85) && playerOne.Shown() == Fill::Tall, "back out: tall at the load");
    Require(playerTwo.Observe(47) && playerTwo.Shown() == Fill::Zoom && playerOne.Shown() == Fill::Tall,
            "player 2 in Zora shop: only their half zooms");
    SplitScreenFillFollower zoomed(Fill::Zoom), boxed(Fill::Letterbox);
    Require(!zoomed.Observe(85) && zoomed.Shown() == Fill::Zoom && !boxed.Observe(52) &&
                boxed.Shown() == Fill::Letterbox,
            "fill=zoom and fill=letterbox never switch");
    // The log line at a switch: player, scene (decimal and hex, as the game
    // log's hud entry), before -> now, and a note while full screen.
    Require(SplitScreenFillSwitchLine(2U, 52, Fill::Tall, Fill::Zoom, true) ==
                "splitscreen_probe: player 2's half: scene 52 (0x34) loads: tall -> zoom",
            "player 2 enters Link's house: its line");
    Require(SplitScreenFillSwitchLine(1U, 85, Fill::Zoom, Fill::Tall, false) ==
                "splitscreen_probe: player 1's half: scene 85 (0x55) loads: zoom -> tall (full screen now: the half "
                "shows it at the next join)",
            "player 1 alone leaves it: the line says full screen");
    Require(SplitScreenFillName(Fill::Letterbox) == "letterbox", "letterbox's word");
}

// p2file=N: player 1's file N as each of player 2's files, in its own folder.
void TestFileCopy() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "oot3d_splitscreen_copy_test";
    fs::remove_all(root);
    fs::create_directories(root / "savedata");
    {
        std::ofstream(root / "savedata" / "save01.bin", std::ios::binary) << "file two";
    }
    std::string error;
    Require(!CopyPlayerOneFileForPlayerTwo(root / "savedata", root / "copy", 3U, &error) &&
                error == "player 1 has no file 3" && !fs::exists(root / "copy"),
            "a file player 1 has not: nothing copied");
    Require(CopyPlayerOneFileForPlayerTwo(root / "savedata", root / "copy", 2U, &error), "file 2 copied");
    for (const char* name : {"save00.bin", "save01.bin", "save02.bin"}) {
        std::ifstream in(root / "copy" / name, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        Require(text == "file two", "each of player 2's files is the copy");
    }
    {
        std::ofstream(root / "savedata" / "save01.bin", std::ios::binary | std::ios::trunc) << "newer";
    }
    Require(CopyPlayerOneFileForPlayerTwo(root / "savedata", root / "copy", 2U, &error), "copied again");
    std::ifstream again(root / "copy" / "save02.bin", std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(again)), std::istreambuf_iterator<char>());
    Require(text == "newer", "each start copies again over player 2's changes");
    fs::remove_all(root);
}

void TestInput() {
    using Input = SplitScreenProbeOptions::Input;
    Require(SplitScreenProbeInput(Input::Idle, 700U).Buttons == 0U &&
                SplitScreenProbeInput(Input::Pad, 700U).Buttons == 0U,
            "idle and pad (the client's) script nothing");
    Require(SplitScreenProbeInput(Input::Menu, 599U).Buttons == 0U, "nothing while booting");
    const uint32_t start = NativeA32HidButtonMask(NativeA32HidButton::Start);
    const uint32_t a = NativeA32HidButtonMask(NativeA32HidButton::A);
    Require(SplitScreenProbeInput(Input::Menu, 600U).Buttons == start, "START first");
    Require(SplitScreenProbeInput(Input::Menu, 605U).Buttons == start, "held 6 refreshes");
    Require(SplitScreenProbeInput(Input::Menu, 606U).Buttons == 0U, "then released");
    Require(SplitScreenProbeInput(Input::Menu, 690U).Buttons == a, "A next");
    Require(SplitScreenProbeInput(Input::Menu, 780U).Buttons == start, "in turn");
    // input=menu stops in gameplay (never reaches the pause menu's Save
    // page); input=save goes on.
    Require(SplitScreenProbeInput(Input::Menu, 780U, true).Buttons == 0U, "menu stops in gameplay");
    Require(SplitScreenProbeInput(Input::Save, 780U, true).Buttons == start &&
                SplitScreenProbeInput(Input::Save, 690U, false).Buttons == a,
            "save keeps tapping");
}

void TestWindowLine() {
    SplitScreenProbeWindow window;
    for (int index = 0; index < 20; ++index) window.AddRefresh(index == 19 ? 9.0 : 2.0, index == 19);
    window.AddSkipped(3U);
    const std::string line = window.TakeLine(0.5);
    Require(line == "refreshes=20 hz=40.00 guest_ms_avg=2.350 guest_ms_p95=9.000 guest_ms_max=9.000 "
                    "late=1 skipped=3",
            "window line");
    Require(window.TakeLine(1.0).rfind("refreshes=0 hz=0.00", 0) == 0U, "cleared after the line");
}

// Drop-in join: one Step per 1/60 s frame from `from` to `to` with `in`.
SplitScreenJoin::Action RunFrames(SplitScreenJoin::Machine& machine, SplitScreenJoin::Input in, double from,
                                  double to) {
    SplitScreenJoin::Action last = SplitScreenJoin::Action::None;
    for (double now = from; now < to - 1.0e-9; now += 1.0 / 60.0) {
        in.Now = now;
        const auto action = machine.Step(in);
        if (action != SplitScreenJoin::Action::None) last = action;
    }
    return last;
}

void TestJoinPhases() {
    using namespace SplitScreenJoin;
    Machine machine;
    Input in;
    // A held from the start (or through the hand-off) does not join: only a
    // fresh press.
    in.JoinHeld = true;
    Require(RunFrames(machine, in, 0.0, 1.0) == Action::None && machine.Current() == Phase::Waiting,
            "held A does not join");
    Require(machine.PanelAlpha(1.0) == 1.0F, "the panel covers the half while waiting");
    // pad=1 before the hand-off: player 1's controller, A ignored.
    in.JoinHeld = false;
    in.Ready = false;
    RunFrames(machine, in, 1.0, 1.5);
    in.JoinHeld = true;
    Require(RunFrames(machine, in, 1.5, 2.0) == Action::None, "no join before the hand-off");
    in.Ready = true;
    Require(RunFrames(machine, in, 2.0, 2.5) == Action::None, "held through the hand-off: no join");
    in.JoinHeld = false;
    RunFrames(machine, in, 2.5, 3.0);
    in.JoinHeld = true;
    in.Now = 3.0;
    Require(machine.Step(in) == Action::Boot && machine.Current() == Phase::Booting && machine.Joins() == 1U,
            "a fresh A boots player 2");
    // Booting: the panel stays until its first frame is shown.
    Require(RunFrames(machine, in, 3.0 + 1.0 / 60.0, 6.0) == Action::None && machine.Current() == Phase::Booting &&
                machine.PanelAlpha(6.0) == 1.0F,
            "booting behind the panel");
    in.Shown = true;
    in.Now = 6.0;
    machine.Step(in);
    Require(machine.Current() == Phase::Revealing, "first frame: reveal");
    const float mid = machine.PanelAlpha(6.0 + kRevealSeconds * 0.5);
    Require(mid > 0.2F && mid < 0.8F && machine.PanelAlpha(6.0 + kRevealSeconds) == 0.0F, "the panel fades out");
    RunFrames(machine, in, 6.0, 6.0 + kRevealSeconds + 0.05);
    Require(machine.Current() == Phase::Playing && machine.PanelAlpha(7.0) == 0.0F, "player 2 plays");
    Require(machine.LeaveHintAlpha(7.0) == 1.0F && machine.LeaveHintAlpha(7.0 + kLeaveHintSeconds) == 0.0F,
            "the leave hint shows for a while");
    // A tap of − or a hold shorter than 2 s does nothing.
    const double start = 8.0;
    in.LeaveHeld = true;
    RunFrames(machine, in, start, start + 1.9);
    Require(machine.Current() == Phase::Playing, "a 1.9 s hold stays");
    const float progress = machine.LeaveProgress(start + 1.0);
    Require(progress > 0.45F && progress < 0.55F, "leave progress at 1 s");
    in.LeaveHeld = false;
    RunFrames(machine, in, start + 1.9, start + 2.0);
    Require(machine.LeaveProgress(start + 2.0) == 0.0F, "released: the hold starts over");
    in.LeaveHeld = true;
    RunFrames(machine, in, start + 2.0, start + 4.1);
    Require(machine.Current() == Phase::Covering, "a 2 s hold of − leaves");
    in.LeaveHeld = false;
    const auto closed = RunFrames(machine, in, start + 4.1, start + 4.1 + kCoverSeconds + 0.05);
    Require(closed == Action::Close && machine.Current() == Phase::Closing && machine.PanelAlpha(start + 5.0) == 1.0F,
            "covered, then closed");
    // Waiting again once the closing is done; A held meanwhile does not
    // rejoin until pressed again.
    in.Released = true;
    in.Shown = false;
    in.JoinHeld = true;
    RunFrames(machine, in, 13.0, 13.5);
    Require(machine.Current() == Phase::Waiting, "back to the join panel");
    Require(RunFrames(machine, in, 13.5, 14.0) == Action::None, "A held from before does not rejoin");
    in.JoinHeld = false;
    RunFrames(machine, in, 14.0, 14.1);
    in.JoinHeld = true;
    Require(RunFrames(machine, in, 14.1, 14.2) == Action::Boot && machine.Joins() == 2U, "joins again");
}

void TestJoinMenuLeaveAndFailure() {
    using namespace SplitScreenJoin;
    Machine machine;
    Input in;
    RunFrames(machine, in, 0.0, 0.1);
    in.JoinHeld = true;
    Require(RunFrames(machine, in, 0.1, 0.2) == Action::Boot, "join");
    // Its instance failed to boot: closed, back to waiting.
    in.Stopped = true;
    Require(RunFrames(machine, in, 0.2, 0.3) == Action::Close && machine.Current() == Phase::Closing,
            "a failed boot closes");
    in.Stopped = false;
    in.Released = true;
    in.JoinHeld = false;
    RunFrames(machine, in, 0.3, 0.4);
    Require(machine.Current() == Phase::Waiting, "waiting after a failed boot");
    in.Released = false;
    in.JoinHeld = true;
    RunFrames(machine, in, 0.4, 0.5);
    in.Shown = true;
    RunFrames(machine, in, 0.5, 2.0);
    Require(machine.Current() == Phase::Playing, "playing");
    // The menu's Player 2 leaves: covers at once, no hold.
    in.MenuLeave = true;
    in.Now = 2.0;
    machine.Step(in);
    Require(machine.Current() == Phase::Covering, "menu leave covers");
    in.MenuLeave = false;
    Require(RunFrames(machine, in, 2.0, 2.5) == Action::Close, "menu leave closes");
    // The menu leave while booting cancels the boot.
    in.Released = true;
    in.Shown = false;
    in.JoinHeld = false;
    RunFrames(machine, in, 2.5, 2.6);
    in.Released = false;
    in.JoinHeld = true;
    RunFrames(machine, in, 2.6, 2.7);
    Require(machine.Current() == Phase::Booting, "booting again");
    in.MenuLeave = true;
    in.Now = 2.8;
    Require(machine.Step(in) == Action::Close, "menu leave cancels a boot");
}

// The shared settings menu: a player's chord opens it for them, only their
// chord closes it, the other player's does nothing meanwhile; a menu opened
// elsewhere (SDL's L3+R3) has no seat.
void TestMenuOwner() {
    using namespace SplitScreenJoin;
    MenuOwner owner;
    bool open = false;
    const auto step = [&](bool one, bool two) {
        if (owner.Step(open, one, two)) open = !open;
    };
    step(false, true);
    Require(open && owner.Seat() == MenuSeat::PlayerTwo, "player 2's chord opens the menu for player 2");
    step(false, true);
    Require(open, "a held chord toggles once");
    step(false, false);
    step(true, false);
    step(false, false);
    Require(open && owner.Seat() == MenuSeat::PlayerTwo, "player 1's chord closed player 2's menu");
    step(false, true);
    Require(!open && owner.Seat() == MenuSeat::None, "player 2's chord closes it");
    step(false, false);
    step(true, true);
    Require(open && owner.Seat() == MenuSeat::PlayerOne, "both at once: player 1's");
    step(false, false);
    // Closed by the window's X: no seat, the next chord opens it again.
    open = false;
    step(false, false);
    Require(owner.Seat() == MenuSeat::None, "closed elsewhere keeps a seat");
    step(false, true);
    Require(open && owner.Seat() == MenuSeat::PlayerTwo, "reopened by player 2");
    // Opened elsewhere (SDL's L3+R3): no seat, no chord closes it.
    MenuOwner other;
    Require(!other.Step(true, true, false) && !other.Step(true, false, true) && other.Seat() == MenuSeat::None,
            "a chord closed a menu it did not open");
}

void TestJoinLayout() {
    using namespace SplitScreenJoin;
    // A font 0.5 of its size per character.
    const auto width = [](std::string_view text, float size) { return static_cast<float>(text.size()) * size * 0.5F; };
    const Rect half{640.0F, 0.0F, 640.0F, 720.0F};
    const std::string_view hint = "Controller 2";
    const Layout l = LayoutPanel(half, hint, width);
    const float centre = half.X + half.Width * 0.5F;
    const float lineEnd = l.JoinX + width(kToJoin, l.PromptSize);
    Require(std::abs((l.PressX + lineEnd) * 0.5F - centre) < 0.5F, "the prompt line is centred");
    Require(l.PressX > half.X && lineEnd < half.X + half.Width, "the prompt line inside the half");
    Require(l.PressX + width(kPress, l.PromptSize) < l.GlyphX - l.GlyphRadius &&
                l.GlyphX + l.GlyphRadius < l.JoinX,
            "Press, the A glyph, to join in order without overlap");
    Require(std::abs(l.GlyphY - (half.Y + half.Height * 0.5F)) < 0.5F &&
                std::abs(l.PromptY + l.PromptSize * 0.5F - l.GlyphY) < 0.5F,
            "the glyph centred on the line, the line on the half's middle");
    Require(std::abs(l.PromptSize - 720.0F * 0.055F) < 0.01F, "full size in a 640x720 half");
    Require(l.LabelY + l.LabelSize < l.PromptY && l.LabelSize < l.PromptSize, "the label above, smaller");
    Require(std::abs(l.LabelX + width(kLabel, l.LabelSize) * 0.5F - centre) < 0.5F, "the label centred");
    Require(l.HintY > l.PromptY + l.PromptSize && std::abs(l.HintX + width(hint, l.HintSize) * 0.5F - centre) < 0.5F,
            "the hint below, centred");
    // A narrow half: everything scaled down to fit.
    const Rect narrow{0.0F, 0.0F, 200.0F, 720.0F};
    const std::string_view longHint = "The second Joy-Con, held sideways (its own controller)";
    const Layout n = LayoutPanel(narrow, longHint, width);
    const float narrowEnd = n.JoinX + width(kToJoin, n.PromptSize);
    Require(n.PromptSize < l.PromptSize && narrowEnd - n.PressX <= narrow.Width * kPromptMaxWidth + 0.5F,
            "the prompt shrinks to fit");
    Require(width(longHint, n.HintSize) <= narrow.Width * kHintMaxWidth + 0.5F && n.HintX >= narrow.X,
            "the hint shrinks to fit");
    Require(JoiningText(0.0) == "Joining." && JoiningText(0.5) == "Joining.." && JoiningText(0.9) == "Joining...",
            "joining dots");
    Require(Machine::Pulse(0.0) < 0.01F && Machine::Pulse(kPulseSeconds * 0.5) > 0.99F, "pulse");
}

// The reveal waits for the title (its scene plus kSceneSettleSeconds), not
// the boot's first black frames, and for a present that made every texture
// it drew (the covered join's cap spreads the title's over a few); without a
// scene, after kRevealAnywaySeconds whatever is left.
void TestJoinReveal() {
    using namespace SplitScreenJoin;
    RevealGate gate;
    Require(!gate.Ready(0.0, false, false, true), "nothing drawn yet");
    Require(!gate.Ready(0.6, true, false, true), "first frame (black): not yet");
    Require(!gate.Ready(1.0, true, true, true), "scene loaded: not yet (the title fades in)");
    Require(!gate.Ready(1.0 + kSceneSettleSeconds - 0.05, true, true, true), "still settling");
    Require(gate.Ready(1.0 + kSceneSettleSeconds, true, true, true), "the title: reveal");
    gate.Reset();
    Require(!gate.Ready(0.0, false, true, true), "a scene without a frame on screen: not yet");
    Require(!gate.Ready(0.5, true, true, true), "first frame after the scene: settling from the scene's time");
    Require(gate.Ready(1.0, true, true, true), "settled since the scene");
    gate.Reset();
    Require(!gate.Ready(2.0, true, false, true) && !gate.Ready(2.0 + kRevealAnywaySeconds - 0.1, true, false, true),
            "no scene: waits");
    Require(gate.Ready(2.0 + kRevealAnywaySeconds, true, false, true), "no scene: revealed anyway");
    // The title's textures still being made behind the panel: it waits for
    // the present that left none over.
    gate.Reset();
    Require(!gate.Ready(0.6, true, true, false), "first frame");
    Require(!gate.Ready(0.6 + kSceneSettleSeconds, true, true, false), "settled, but textures left over: waits");
    Require(!gate.Ready(0.7 + kSceneSettleSeconds, true, true, false), "still some left");
    Require(gate.Ready(0.75 + kSceneSettleSeconds, true, true, true), "a present with none left: reveal");
    gate.Reset();
    Require(!gate.Ready(1.0, true, true, false), "never settling");
    Require(gate.Ready(1.0 + kRevealAnywaySeconds, true, true, false), "revealed anyway after kRevealAnywaySeconds");
    // The cap is a few presents' worth of the title's 28-50 textures.
    Require(kCoveredNewTexturesPerPresent >= 4U && kCoveredNewTexturesPerPresent * 8U >= 50U,
            "the title's textures within ~8 presents");
}

// Player 2's controller gone: 10 s with a countdown, then they leave; back
// in time, they play on. Drop-in turned off: they leave at once.
void TestJoinDisconnectAndOff() {
    using namespace SplitScreenJoin;
    Machine machine;
    Input in;
    Require(!machine.Halves(), "full screen while nobody plays");
    RunFrames(machine, in, 0.0, 0.1);
    in.JoinHeld = true;
    Require(RunFrames(machine, in, 0.1, 0.2) == Action::Boot && machine.Halves(), "A: the halves");
    in.JoinHeld = false;
    in.Ready = false;  // no longer offered once joined
    in.Shown = true;
    RunFrames(machine, in, 0.2, 1.0);
    Require(machine.Current() == Phase::Playing, "playing");
    in.Disconnected = true;
    RunFrames(machine, in, 1.0, 1.0 + kDisconnectLeaveSeconds - 0.1);
    Require(machine.Current() == Phase::Playing &&
                std::abs(machine.DisconnectedFor(1.0 + kDisconnectLeaveSeconds - 0.1) -
                         (kDisconnectLeaveSeconds - 0.1)) < 0.05,
            "gone 9.9 s: still playing, counting down");
    in.Disconnected = false;
    RunFrames(machine, in, 11.0, 11.1);
    Require(machine.Current() == Phase::Playing && machine.DisconnectedFor(11.1) == 0.0, "back in time: plays on");
    in.Disconnected = true;
    RunFrames(machine, in, 12.0, 12.0 + kDisconnectLeaveSeconds + 0.05);
    Require(machine.Current() == Phase::Covering && machine.Reason() == LeaveReason::Disconnected,
            "gone 10 s: player 2 leaves");
    Require(RunFrames(machine, in, 22.1, 22.1 + kCoverSeconds + 0.05) == Action::Close && machine.Halves(),
            "covered and closing, still in halves");
    in.Released = true;
    in.Disconnected = false;
    in.Shown = false;
    RunFrames(machine, in, 23.0, 23.1);
    Require(machine.Current() == Phase::Waiting && !machine.Halves(), "closed: full screen");
    // Drop-in turned off while playing: they leave (cover first).
    in.Released = false;
    in.Ready = true;
    RunFrames(machine, in, 23.1, 23.2);
    in.JoinHeld = true;
    RunFrames(machine, in, 23.2, 23.3);
    in.JoinHeld = false;
    in.Shown = true;
    RunFrames(machine, in, 23.3, 25.0);
    Require(machine.Current() == Phase::Playing && machine.Joins() == 2U, "rejoined");
    in.Off = true;
    in.Now = 25.0;
    machine.Step(in);
    Require(machine.Current() == Phase::Covering && machine.Reason() == LeaveReason::Off, "off: leaves");
    // Off while booting: closed at once.
    Machine booting;
    Input b;
    RunFrames(booting, b, 0.0, 0.1);
    b.JoinHeld = true;
    RunFrames(booting, b, 0.1, 0.2);
    b.Off = true;
    b.Now = 0.3;
    Require(booting.Step(b) == Action::Close && booting.Reason() == LeaveReason::Off, "off while booting: closed");
}

// Which controller is offered: never player 1's (the handheld; controller
// 1 docked or when it played player 1's title), the first other one once
// player 1 is in gameplay; pad=N pins it (pad=1: the test mode).
void TestOffer() {
    using namespace SplitScreenJoin;
    Pads lite;
    lite.Handheld = true;
    Offer offer;
    Require(offer.Step(0.0, lite, true) == 0U && offer.ToastAlpha(0.0) == 0.0F, "alone: nothing offered");
    // Controller 1 used at the title (it started the game): player 1's.
    Pads one = lite;
    one.Connected = PadBit(1U);
    Require((offer.Watched(false) & PadBit(1U)) != 0U, "controller 1 watched before gameplay");
    one.Pressed = PadBit(1U);
    Require(offer.Step(0.1, one, false) == 0U, "nothing offered before gameplay");
    one.Pressed = 0U;
    Require(offer.Step(0.2, one, true) == 0U && offer.Watched(true) == 0U, "controller 1 claimed by player 1");
    // Off and on again (or paired mid-game): offered once player 1 plays.
    offer.Step(0.3, lite, true);
    Require(offer.Step(0.4, one, true) == 1U && PlayerOneHandheldOnly(offer.Offered(), lite.Handheld),
            "a new controller 1 on a Lite is offered; player 1 reads the handheld alone");
    Require(offer.ToastAlpha(0.4 + kToastInSeconds) == 1.0F && (offer.Watched(true) & PadBit(1U)) != 0U,
            "the toast shows; its buttons are read");
    const double faded = 0.4 + kToastInSeconds + kToastHoldSeconds + kToastOutSeconds + 0.01;
    Require(offer.ToastAlpha(faded) == 0.0F, "the toast fades");
    one.Pressed = PadBit(1U);
    offer.Step(faded, one, true);
    Require(offer.ToastAlpha(faded + kToastInSeconds) == 1.0F, "a press shows it again");
    one.Pressed = 0U;
    Require(offer.ToastAlpha(faded + 1.0) == 1.0F, "and it holds");
    offer.Clear();
    Require(offer.Offered() == 0U && offer.ToastAlpha(faded + 1.0) == 0.0F, "cleared at a join");
    Require(offer.Step(faded + 2.0, one, true) == 1U && offer.ToastAlpha(faded + 2.0 + kToastInSeconds) == 1.0F,
            "offered again after the leave, the toast with it");
    // Docked (no console controls): controller 1 is player 1's; 2 is offered.
    Offer docked;
    Pads tv;
    tv.Connected = PadBit(1U) | PadBit(2U);
    Require(docked.Step(0.0, tv, true) == 2U && !PlayerOneHandheldOnly(2U, tv.Handheld),
            "docked: controller 2 offered, player 1 keeps SDL's pad");
    tv.Connected = PadBit(1U);
    Require(docked.Step(0.1, tv, true) == 0U, "docked, controller 1 only: nothing offered");
    // pad=1 (sys-autopilot's controller): player 1's at the title, offered
    // once player 1 is in gameplay, whatever it pressed.
    Offer test(1U);
    Require(test.Watched(false) == 0U, "pad=1: not read before gameplay");
    one.Pressed = PadBit(1U);
    Require(test.Step(0.0, one, false) == 0U, "pad=1: player 1's at the title");
    Require(test.Step(0.1, one, true) == 1U, "pad=1: offered in gameplay");
    Offer pinned(3U);
    Pads two = lite;
    two.Connected = PadBit(2U);
    Require(pinned.Step(0.0, two, true) == 0U, "pad=3: controller 2 is not offered");
    two.Connected |= PadBit(3U);
    Require(pinned.Step(0.1, two, true) == 3U, "pad=3: offered when connected");
    Require(!PlayerOneHandheldOnly(1U, false) && !PlayerOneHandheldOnly(0U, true), "handheld alone only for 1");
}

// After a leave, player 2's controller stays away from player 1 until its
// buttons are up: the − that left is still held (dropin.0 on the console:
// player 1's save screen opened).
void TestLeftPad() {
    using namespace SplitScreenJoin;
    LeftPad left;
    Pads lite;
    lite.Handheld = true;
    lite.Connected = PadBit(1U);
    Require(left.Step(lite) == 0U, "nobody left: nothing kept");
    left.Left(1U);
    lite.Pressed = PadBit(1U);
    Require(left.Step(lite) == 1U && PlayerOneHandheldOnly(left.Number(), lite.Handheld),
            "− still held: controller 1 kept from player 1");
    lite.Pressed = PadBit(2U);
    Require(left.Step(lite) == 0U, "its buttons up: player 1's again");
    left.Left(1U);
    lite.Connected = 0U;
    lite.Pressed = 0U;
    Require(left.Step(lite) == 0U, "gone: released");
    left.Left(1U);
    left.Clear();
    Require(left.Number() == 0U, "drop-in off: released");
}

// The live layout change: a dip to black, the layout changed at its darkest.
void TestLayoutDip() {
    using namespace SplitScreenJoin;
    LayoutDip dip;
    Require(!dip.Step(0.0, false) && dip.Alpha(0.0) == 0.0F, "full screen, no dip");
    Require(!dip.Step(1.0, true), "wanted: not yet");
    const float half = dip.Alpha(1.0 + kDipOutSeconds * 0.5);
    Require(half > 0.4F && half < 0.6F && !dip.Step(1.0 + kDipOutSeconds * 0.5, true), "darkening");
    Require(dip.Step(1.0 + kDipOutSeconds, true) && dip.Alpha(1.0 + kDipOutSeconds) == 1.0F && dip.Changes() == 1U,
            "the halves at the darkest");
    const double flipped = 1.0 + kDipOutSeconds;
    Require(dip.Alpha(flipped + kDipHoldSeconds * 0.9) == 1.0F, "held black while the targets are made again");
    const float back = dip.Alpha(flipped + kDipHoldSeconds + kDipInSeconds * 0.5);
    Require(back > 0.4F && back < 0.6F, "lightening");
    Require(dip.Step(flipped + kDipHoldSeconds + kDipInSeconds + 0.001, true) &&
                dip.Alpha(flipped + kDipHoldSeconds + kDipInSeconds + 0.001) == 0.0F,
            "over");
    // Wanted back before the change: no change, the dip lightens again.
    Require(dip.Step(5.0, false) && dip.Step(5.06, true), "wanted back halfway: still the halves");
    Require(dip.Alpha(5.06) > 0.4F && dip.Changes() == 1U, "from where it was");
    dip.Step(5.06 + kDipHoldSeconds + kDipInSeconds, true);
    Require(dip.Alpha(5.06 + kDipHoldSeconds + kDipInSeconds) == 0.0F && dip.Changes() == 1U, "no change made");
    Require(LayoutDip(true).Halves(), "headless/scripted: the halves from the start");
}

// The toast: a pill at the top, centred, its words and A glyph in order.
void TestToastLayout() {
    using namespace SplitScreenJoin;
    const auto width = [](std::string_view text, float size) { return static_cast<float>(text.size()) * size * 0.5F; };
    const Rect window{0.0F, 0.0F, 1280.0F, 720.0F};
    const auto t = LayoutToast(window, width);
    Require(std::abs(t.Box.X + t.Box.Width * 0.5F - 640.0F) < 0.5F && t.Box.Y > 0.0F &&
                t.Box.Y + t.Box.Height < 720.0F * 0.12F,
            "centred at the top");
    Require(t.Box.Width < 1280.0F * kToastMaxWidth && std::abs(t.TextSize - 720.0F * 0.032F) < 0.01F,
            "small: full size in 1280x720");
    Require(t.LabelX > t.Box.X && t.LabelX + width(kToastLabel, t.TextSize) < t.PressX &&
                t.PressX + width(kToastPress, t.TextSize) < t.GlyphX - t.GlyphRadius &&
                t.GlyphX + t.GlyphRadius < t.JoinX && t.JoinX + width(kToJoin, t.TextSize) < t.Box.X + t.Box.Width,
            "Player 2:, press, (A), to join in order inside the pill");
    Require(std::abs(t.GlyphY - (t.Box.Y + t.Box.Height * 0.5F)) < 0.5F &&
                t.GlyphRadius * 2.0F < t.Box.Height && t.TextY > t.Box.Y,
            "the glyph on the pill's middle, inside it");
    const Rect narrow{0.0F, 0.0F, 300.0F, 720.0F};
    const auto n = LayoutToast(narrow, width);
    Require(n.Box.Width <= 300.0F * kToastMaxWidth + 0.5F && n.TextSize < t.TextSize && n.Box.X >= 0.0F,
            "a narrow window: shrunk to fit");
}

} // namespace

int main() {
    TestCommandListInterrupts();
    TestTransfers();
    TestOptions();
    TestSettingText();
    TestTallFill();
    TestFileCopy();
    TestInput();
    TestWindowLine();
    TestJoinPhases();
    TestJoinMenuLeaveAndFailure();
    TestMenuOwner();
    TestJoinLayout();
    TestJoinReveal();
    TestJoinDisconnectAndOff();
    TestOffer();
    TestLeftPad();
    TestLayoutDip();
    TestToastLayout();
    std::puts("oot3d_splitscreen_probe_tests: ok");
    return 0;
}
