// Split-screen step 1 (oot3d_native_headless_instance.h,
// oot3d_splitscreen_probe.h): the headless GPU's interrupts (the frontend's
// IRQ rule, masks, grouped writes, auto-stop, transfers without a copy), the
// options, the panel's text, player 2's file copy, the scripted input and the
// window line.
#include "oot3d_native_headless_instance.h"
#include "oot3d_native_pica_frontend.h"
#include "oot3d_splitscreen_probe.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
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
    Require(!defaults.On && defaults.PlayerTwoFile == 0U && defaults.Minutes == 0U && defaults.LogSeconds == 5U &&
                defaults.HostCores == SplitScreenProbeOptions::Cores::Core1 &&
                defaults.Script == SplitScreenProbeOptions::Input::Pad &&
                defaults.SaveFolder == "savedata-p2" &&
                defaults.Presentation == SplitScreenProbeOptions::Mode::View &&
                defaults.Layout == SplitScreenProbeOptions::Fill::Zoom && defaults.Pad == 2U &&
                defaults.Priority == 0U && defaults.Holding == SplitScreenProbeOptions::Controllers::Separate &&
                defaults.Link,
            "defaults: off; when on, player 2 on controller 2 in the right half, zoomed, linked");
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
    // Controller 1 is player 1's with Joy-Cons: pad=1 falls back to 2.
    const auto clash = ParseSplitScreenProbeOptions("pad=1 controllers=joycons", &rejected);
    Require(clash.Pad == 2U && rejected.size() == 1U && rejected[0] == "pad=1",
            "pad=1 with controllers=joycons is refused");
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
                bad.Pad == 2U && bad.Priority == 0U &&
                bad.Holding == SplitScreenProbeOptions::Controllers::Separate && bad.Link && !bad.On &&
                bad.PlayerTwoFile == 0U && bad.Presentation == SplitScreenProbeOptions::Mode::View &&
                bad.Layout == SplitScreenProbeOptions::Fill::Zoom,
            "malformed words keep the defaults and are named");
    rejected.clear();
    const auto on = ParseSplitScreenProbeOptions("split=on p2file=3", &rejected);
    Require(rejected.empty() && on.On && on.PlayerTwoFile == 3U &&
                ParseSplitScreenProbeOptions("p2file=2 p2file=own").PlayerTwoFile == 0U &&
                !ParseSplitScreenProbeOptions("split=on split=off").On,
            "split=on|off, p2file=own|1|2|3");
}

// The panel's words replace theirs; the test words stay.
void TestSettingText() {
    SplitScreenProbeOptions setting;
    Require(UpdateSplitScreenSettingText("", setting) ==
                "split=off p2file=own fill=zoom link=on controllers=separate\n",
            "the panel's words from nothing");
    setting.On = true;
    setting.PlayerTwoFile = 2U;
    setting.Layout = SplitScreenProbeOptions::Fill::Letterbox;
    setting.Link = false;
    setting.Holding = SplitScreenProbeOptions::Controllers::JoyCons;
    const std::string text = UpdateSplitScreenSettingText(
        "minutes=0 mode=view fill=zoom input=menu split=off\tpriority=0x2F link=on\n", setting);
    Require(text == "split=on p2file=2 fill=letterbox link=off controllers=joycons minutes=0 mode=view input=menu "
                    "priority=0x2F\n",
            "test words kept, the panel's replaced");
    std::vector<std::string> rejected;
    const auto parsed = ParseSplitScreenProbeOptions(text, &rejected);
    Require(rejected.empty() && parsed.On && parsed.PlayerTwoFile == 2U &&
                parsed.Layout == SplitScreenProbeOptions::Fill::Letterbox && !parsed.Link &&
                parsed.Holding == SplitScreenProbeOptions::Controllers::JoyCons &&
                parsed.Script == SplitScreenProbeOptions::Input::Menu && parsed.Priority == 0x2FU,
            "the written text reads back");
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

} // namespace

int main() {
    TestCommandListInterrupts();
    TestTransfers();
    TestOptions();
    TestSettingText();
    TestFileCopy();
    TestInput();
    TestWindowLine();
    std::puts("oot3d_splitscreen_probe_tests: ok");
    return 0;
}
