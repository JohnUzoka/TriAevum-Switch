// Split-screen step 1 (oot3d_native_headless_instance.h,
// oot3d_splitscreen_probe.h): the headless GPU's interrupts (the frontend's
// IRQ rule, masks, grouped writes, auto-stop, transfers without a copy), the
// options, the panel's text, player 2's file copy, the scripted input, the
// window line, and the drop-in join (oot3d_split_screen_join.h): its phases
// and the panel's layout.
#include "oot3d_native_headless_instance.h"
#include "oot3d_native_pica_frontend.h"
#include "oot3d_split_screen_join.h"
#include "oot3d_split_view_cadence.h"
#include "oot3d_saria_rumble.h"
#include "oot3d_splitscreen_probe.h"
#include "oot3d_switch_sticks.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <thread>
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
    Require(defaults.On && defaults.PlayerTwoFile == kSplitScreenActiveSavedFile && defaults.Minutes == 0U && defaults.LogSeconds == 5U &&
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
                bad.PlayerTwoFile == kSplitScreenActiveSavedFile && bad.Presentation == SplitScreenProbeOptions::Mode::View &&
                bad.Layout == SplitScreenProbeOptions::Fill::Tall,
            "malformed words keep the defaults and are named");
    rejected.clear();
    const auto on = ParseSplitScreenProbeOptions("split=on p2file=3", &rejected);
    Require(rejected.empty() && on.On && on.PlayerTwoFile == kSplitScreenActiveSavedFile &&
                UpdateSplitScreenSettingText("split=on p2file=3\n", on) == "split=on p2file=active lock30=on\n" &&
                ParseSplitScreenProbeOptions("p2file=2 p2file=own").PlayerTwoFile == 0U &&
                !ParseSplitScreenProbeOptions("split=on split=off").On,
            "split=on|off, p2file=active|own; legacy p2file=3 reads and is rewritten as active");
    rejected.clear();
    Require(defaults.LockThirty && ParseSplitScreenProbeOptions("split=on p2file=own").LockThirty &&
                ParseSplitScreenProbeOptions("lock30=on", &rejected).LockThirty &&
                !ParseSplitScreenProbeOptions("lock30=off", &rejected).LockThirty && rejected.empty() &&
                ParseSplitScreenProbeOptions("lock30=0", &rejected).LockThirty && rejected.size() == 1U &&
                rejected[0] == "lock30=0",
            "lock30=on|off: on by default and in a file without it");
    rejected.clear();
    Require(!defaults.JoyConTest.has_value() &&
                ParseSplitScreenProbeOptions("joycon_test=left", &rejected).JoyConTest == NativeJoyConSide::Left &&
                ParseSplitScreenProbeOptions("joycon_test=right", &rejected).JoyConTest == NativeJoyConSide::Right &&
                rejected.empty() && !ParseSplitScreenProbeOptions("joycon_test=up", &rejected).JoyConTest &&
                rejected.size() == 1U,
            "joycon_test=left|right (test word)");
    const auto explicitOwn = ParseSplitScreenProbeOptions("p2file=own fill=zoom");
    Require(explicitOwn.PlayerTwoFile == 0U &&
                ParseSplitScreenProbeOptions(UpdateSplitScreenSettingText("p2file=own fill=zoom", explicitOwn)).PlayerTwoFile == 0U &&
                ParseSplitScreenProbeOptions("split=on").PlayerTwoFile == kSplitScreenActiveSavedFile &&
                ParseSplitScreenProbeOptions("p2file=active").PlayerTwoFile == kSplitScreenActiveSavedFile,
            "missing source defaults active; explicit own survives");
}

// The panel's words (split=, p2file=, lock30=) replace theirs; the hidden
// words (fill=, link=, controllers=) and the test words stay as they are.
void TestSettingText() {
    SplitScreenProbeOptions setting;
    Require(UpdateSplitScreenSettingText("", setting) == "split=on p2file=active lock30=on\n",
            "the panel's words from nothing");
    setting.On = false;
    setting.PlayerTwoFile = 0U;
    setting.LockThirty = false;
    // Not the panel's: written as the file has them.
    setting.Layout = SplitScreenProbeOptions::Fill::Letterbox;
    setting.Link = true;
    const std::string text = UpdateSplitScreenSettingText(
        "minutes=0 mode=view fill=tall input=menu split=on\tpriority=0x2F link=off lock30=on controllers=joycons\n",
        setting);
    Require(text == "split=off p2file=own lock30=off minutes=0 mode=view fill=tall input=menu priority=0x2F link=off "
                    "controllers=joycons\n",
            "hidden and test words kept, the panel's replaced");
    std::vector<std::string> rejected;
    const auto parsed = ParseSplitScreenProbeOptions(text, &rejected);
    Require(rejected.empty() && !parsed.On && parsed.PlayerTwoFile == 0U && !parsed.LockThirty &&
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
    setting.PlayerTwoFile = 0U;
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

std::array<uint8_t, kJoinSavedBytes> SavedBytes(uint8_t marker = 1U) {
    std::array<uint8_t, kJoinSavedBytes> bytes{};
    bytes[0x2EU] = 2U;
    bytes[0x123U] = marker;
    const uint16_t crc = NativeSavedFileChecksum(bytes);
    bytes[0x14D8U] = crc & 0xFFU;
    bytes[0x14D9U] = crc >> 8U;
    return bytes;
}

struct SavedJoinMemory {
    std::map<uint32_t, uint32_t> Words;
    std::map<uint32_t, uint8_t> Bytes;
    bool Read32(uint32_t address, uint32_t* value) {
        const auto it = Words.find(address);
        if (it == Words.end()) return false;
        *value = it->second;
        return true;
    }
    bool Read8(uint32_t address, uint8_t* value) {
        const auto it = Bytes.find(address);
        if (it == Bytes.end()) return false;
        *value = it->second;
        return true;
    }
    void Bank(bool mq) {
        Bytes[kJoinQuestBank] = mq ? 0xBEU : 0U;
        Bytes[kJoinQuestBank + 0x1FU] = mq ? 0xEFU : 0U;
        Bytes[kJoinSaveContext + 0x0EU] = mq;
    }
    void Catalog(unsigned file, const auto& bytes) {
        Words[0x0055BEA8U + file * 4U] = 1U;
        for (unsigned i = 0U; i < bytes.size(); ++i) Bytes[0x0055BEC0U + file * kJoinCatalogStride + i] = bytes[i];
    }
};

SavedJoinMemory JoinMemory(bool mq = false) {
    SavedJoinMemory memory;
    // A canonical native image and completed FileChoose initialization,
    // used as input data, not assertions about source wiring.
    memory.Words = {{0x00447170U, 0xE92D4FF0U}, {0x0044737CU, 0xE92D47F0U},
        {0x0042FB0CU, 0xEB005D97U}, {0x004310B0U, 0xEB0058B1U},
        {0x00447360U, kJoinQuestBank}, {0x0044751CU, kJoinQuestBank},
        {0x00447378U, 0x0055BEA8U}, {0x00447520U, 0x0055BEA8U}, {0x00447374U, 0x571U},
        {0x08400004U, 0x0045D038U}, {0x00504FB0U, 3U}, {0x00504FB4U, 0U}, {0x00504FB8U, 0U},
        {kJoinSaveContext + 0x14DCU, 0U}, {kJoinSaveContext + 0x14E4U, 0U}};
    memory.Bank(mq);
    memory.Catalog(mq ? 3U : 0U, SavedBytes());
    return memory;
}

NativeHeadlessGuestView JoinGameplay() { return {0U, 0x08400000U, 3U, 85, 0, true}; }
NativeHeadlessGuestView JoinFileChoose() { return {1U, 0x08400000U, 5U, -1, -1, true}; }

void TestSavedJoinCapture() {
    auto memory = JoinMemory();
    const auto gameplay = JoinGameplay();
    for (uint32_t slot = 0U; slot < 3U; ++slot) {
        memory.Words[kJoinSaveContext + 0x14DCU] = slot;
        const auto captured = CaptureNativeSavedJoin(memory, gameplay);
        Require(captured && captured->SourceSlot == slot && captured->DestinationSlot == 0U &&
                    !captured->MasterQuest,
                "active zero-based saved slot captured, private slot 0 independent of source number");
    }
    memory.Bank(true);
    const auto mq = CaptureNativeSavedJoin(memory, gameplay);
    memory.Words[kJoinSaveContext + 0x14DCU] = 0U;
    Require(mq && mq->SourceFile() == 5U && mq->DestinationFile() == 3U && mq->SourceSlot == 2U,
            "immutable MQ source slot 2 -> MQ destination slot 0 survives later P1 slot changes");
    for (uint32_t invalid : {UINT32_MAX, 3U, 0xFFFFU, 0x80000000U}) {
        memory.Words[kJoinSaveContext + 0x14DCU] = invalid;
        Require(!CaptureNativeSavedJoin(memory, gameplay),
                "invalid or signed sentinel active slot never guesses file 1");
    }
    memory.Words[kJoinSaveContext + 0x14DCU] = 0U;
    Require(!CaptureNativeSavedJoin(memory, JoinFileChoose()),
            "file-select state is not an active gameplay save");
    memory.Bytes[kJoinSaveContext + 0x0EU] = 0U;
    Require(!CaptureNativeSavedJoin(memory, gameplay), "bank/quest disagreement refused");
    memory.Bank(false);
    memory.Bytes.erase(kJoinQuestBank);
    Require(!CaptureNativeSavedJoin(memory, gameplay), "unreadable bank refused");
    const std::array<uint8_t, 9> crcExample{'1','2','3','4','5','6','7','8','9'};
    Require(NativeSavedFileChecksum(crcExample) == 0xBB3DU && ValidNativeSavedFile(SavedBytes()),
            "native CRC16/IBM and valid version-2 saved file");
    auto badVersion = SavedBytes();
    badVersion[0x2EU] = 1U;
    Require(!ValidNativeSavedFile(badVersion) && !ValidNativeSavedFile(std::span<const uint8_t>(badVersion).first(16U)),
            "unsupported and truncated saved files rejected");
}

void TestSavedJoinNativeBoot() {
    auto memory = JoinMemory(true);
    const auto files = JoinFileChoose();
    NativeSavedJoinBoot boot({2U, 0U, true});
    memory.Words[0x00504FB0U] = 1U;
    for (uint64_t frame = 0U; frame < 600U; ++frame)
        Require(boot.Input(memory, files, {}, frame).Buttons == 0U && !boot.Requested() && boot.Error().empty(),
                "async native catalog load waits without duplicate load calls or input");
    memory.Words[0x00504FB0U] = 3U;
    Require(boot.Input(memory, files, {}, 600U).Buttons == 1U && !boot.Complete(),
            "validated private MQ slot selected with native input, not source slot 2");
    memory.Words[0x00504FB0U] = 7U;
    Require(boot.Input(memory, files, {}, 612U).Buttons == 0U, "native action animation allowed to finish");
    memory.Words[0x00504FB0U] = 8U;
    Require(boot.Input(memory, files, {}, 624U).Buttons == 1U, "native start action accepted");
    memory.Words[0x00504FB0U] = 10U;
    for (uint64_t frame = 625U; frame < 1000U; ++frame)
        Require(boot.Input(memory, files, {}, frame).Buttons == 0U && boot.Requested() && !boot.Complete(),
                "one-shot native fade/load transition stays neutral while asynchronous work completes");
    const auto beforeWords = memory.Words;
    const auto beforeBytes = memory.Bytes;
    Require(boot.Input(memory, JoinGameplay(), {}, 1000U).Buttons == 0U && boot.Complete() && boot.Error().empty() &&
                memory.Words == beforeWords && memory.Bytes == beforeBytes,
            "only observed normal gameplay completes boot; no gameMode/fileNum/pointer writes");

    auto corrupt = JoinMemory();
    corrupt.Bytes[0x0055BEC0U + 0x123U] ^= 1U;
    NativeSavedJoinBoot bad({1U, 0U, false});
    Require(bad.Input(corrupt, files, {}, 0U).Buttons == 0U && !bad.Error().empty() && !bad.Requested(),
            "corrupt catalog never requests a selected-file load");
    auto missing = JoinMemory();
    missing.Words[0x0055BEA8U] = 0U;
    NativeSavedJoinBoot unavailable({0U, 0U, false});
    Require(unavailable.Input(missing, files, {}, 0U).Buttons == 0U && !unavailable.Error().empty(),
            "unavailable native slot cannot start gameplay");
    auto differentBank = JoinMemory();
    NativeSavedJoinBoot wrongBank({2U, 0U, true});
    Require(wrongBank.Input(differentBank, files, {}, 0U).Buttons == 0U && !wrongBank.Error().empty(),
            "different quest bank does not silently load a Normal file");
    auto selectorMemory = JoinMemory(true);
    NativeSavedJoinBoot quest({2U, 0U, true});
    NativeOmoteUraSelectorState selector{true, 0x08500000U, 1U, 0U, 1U};
    Require(quest.Input(selectorMemory, files, selector, 0U).Buttons == 1U, "native title prompt accepted");
    selector.Phase = 3U;
    Require(quest.Input(selectorMemory, files, selector, 12U).Buttons == 0U, "quest panels animate normally");
    selector.Phase = 8U;
    Require(quest.Input(selectorMemory, files, selector, 24U).Buttons == (1U << 4U), "native right input selects MQ");
    selector.Selection = 1U;
    Require(quest.Input(selectorMemory, files, selector, 36U).Buttons == 1U, "native selected MQ panel confirmed");
    // Both possible 30 Hz polling phases must see a fresh title press and
    // its release; a one-refresh pulse at refresh%12==0 starves the odd phase.
    for (uint64_t phase = 0U; phase < 2U; ++phase) {
        NativeSavedJoinBoot cadence({0U, 0U, false});
        auto cadenceMemory = JoinMemory();
        NativeOmoteUraSelectorState title{true, 0x08500000U, 1U, 0U, 1U};
        bool held = false, accepted = false, released = false;
        for (uint64_t refresh = 0U; refresh < 120U; ++refresh) {
            const auto hid = cadence.Input(cadenceMemory, files, title, refresh);
            if (refresh % 2U != phase) continue;
            const bool down = (hid.Buttons & 9U) != 0U;
            accepted |= down && !held;
            released |= accepted && !down;
            held = down;
        }
        Require(accepted && released, "native 30 Hz title polling sees join presses and releases at either phase");
    }
    selector.Variant = 2U;
    NativeSavedJoinBoot noMq({2U, 0U, true});
    Require(noMq.Input(selectorMemory, files, selector, 0U).Buttons == 0U && !noMq.Error().empty(),
            "single-version title cannot pretend MQ is available");
    NativeSavedJoinBoot waiting({0U, 0U, false});
    auto waitingMemory = JoinMemory();
    Require(waiting.Input(waitingMemory, files, {}, 0U, false).Buttons == 0U && waiting.Error().empty(),
            "unreadable selector never drives title or file selection");
    waiting.Input(waitingMemory, files, {}, 1800U, false);
    Require(!waiting.Error().empty() && !waiting.Complete(), "unresolved asynchronous boot fails visibly, never fakes completion");
}

// Source/destination slots belong to their Normal/MQ bank, not to P1's
// numeric slot. Own files are untouched; unavailable/corrupt copies fail.
void TestFileCopy() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "oot3d_splitscreen_copy_test";
    fs::remove_all(root);
    fs::create_directories(root / "savedata");
    fs::create_directories(root / "savedata-p2");
    std::ofstream(root / "savedata-p2" / "save00.bin") << "own file";
    const auto save = [&](const char* name, const auto& bytes) {
        std::ofstream out(root / "savedata" / name, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    };
    const auto read = [&](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    const auto bytes = SavedBytes();
    save("save01.bin", bytes);
    std::string error;
    Require(!CopyPlayerOneFileForPlayerTwo(root / "savedata", root / "copy", {2U, 0U, false}, &error) &&
                !fs::exists(root / "copy"), "unavailable source: no copy or own-file fallback");
    Require(CopyPlayerOneFileForPlayerTwo(root / "savedata", root / "copy", {1U, 0U, false}, &error) &&
                read(root / "copy" / "save00.bin") ==
                    std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()) &&
                !fs::exists(root / "copy" / "save01.bin") && !fs::exists(root / "copy" / "save02.bin"),
            "active Normal source slot 1 copied only into private slot 0");
    const auto mq = SavedBytes(2U);
    save("save05.bin", mq);
    Require(CopyPlayerOneFileForPlayerTwo(root / "savedata", root / "copy", {2U, 0U, true}, &error),
            "active MQ source slot 2 copied into private MQ slot 0");
    Require(read(root / "copy" / "save03.bin") == std::string(reinterpret_cast<const char*>(mq.data()), mq.size()) &&
                !fs::exists(root / "copy" / "save00.bin") && !fs::exists(root / "copy" / "save01.bin") &&
                !fs::exists(root / "copy" / "save02.bin") && !fs::exists(root / "copy" / "save04.bin") &&
                !fs::exists(root / "copy" / "save05.bin") && read(root / "savedata-p2" / "save00.bin") == "own file",
            "active mapping follows destination bank/slot, clears old copied catalog, preserves own files");
    auto corrupt = mq;
    corrupt[0x123U] ^= 1U;
    save("save05.bin", corrupt);
    Require(!CopyPlayerOneFileForPlayerTwo(root / "savedata", root / "copy", {2U, 0U, true}, &error) &&
                read(root / "copy" / "save03.bin") == std::string(reinterpret_cast<const char*>(mq.data()), mq.size()),
            "corrupt saved source cannot overwrite a prior private copy");
    Require(!CopyPlayerOneFileForPlayerTwo(root / "savedata", root / "savedata", {1U, 0U, false}, &error) &&
                !CopyPlayerOneFileForPlayerTwo(root / "savedata", root / "copy", {255U, 0U, false}, &error),
            "aliased writers and invalid slots are refused");
    Require(read(root / "savedata" / "save01.bin") == std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()) &&
                read(root / "savedata-p2" / "save00.bin") == "own file",
            "P1 and explicit P2 own files remain unchanged after every copy and rejected writer alias");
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

// Which controllers may join: never player 1's (the handheld; controller 1
// docked or when it played player 1's title), every other one once player 1
// is in gameplay; pad=N pins it (pad=1: the test mode).
void TestOffer() {
    using namespace SplitScreenJoin;
    Pads lite;
    lite.Handheld = true;
    Offer offer;
    Require(offer.Step(0.0, lite, true) == 0U && offer.ToastAlpha(0.0) == 0.0F, "alone: nothing offered");
    // Controller 1 used at the title (it started the game): player 1's.
    Pads one = lite;
    one.Connected = PadBit(1U);
    offer.Step(0.05, one, false);
    Require((offer.Watched(false) & PadBit(1U)) != 0U, "controller 1 watched before gameplay");
    one.Pressed = PadBit(1U);
    Require(offer.Step(0.1, one, false) == 0U && offer.PlayerOne() == 1U, "nothing offered before gameplay");
    one.Pressed = 0U;
    Require(offer.Step(0.2, one, true) == 0U && offer.Watched(true) == 0U && offer.ControllerAway() == 0U &&
                ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway(), true).Sdl,
            "controller 1 claimed by player 1 (SDL's pad 0)");
    // Off and on again (or paired mid-game): offered once player 1 plays.
    offer.Step(0.3, lite, true);
    Require(offer.Step(0.4, one, true) == PadBit(1U) && offer.Shown() == 1U &&
                PlayerOneHandheldOnly(offer.ControllerAway(), lite.Handheld),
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
    Require(offer.Candidates() == 0U && offer.ControllerAway() == 0U && offer.ToastAlpha(faded + 1.0) == 0.0F,
            "cleared (drop-in off)");
    Require(offer.Step(faded + 2.0, one, true) == PadBit(1U) &&
                offer.ToastAlpha(faded + 2.0 + kToastInSeconds) == 1.0F,
            "offered again, the toast with it");
    // Docked (no console controls): controller 1 is player 1's; 2 is offered.
    Offer docked;
    Pads tv;
    tv.Connected = PadBit(1U) | PadBit(2U);
    Require(docked.Step(0.0, tv, true) == PadBit(2U) && docked.ControllerAway() == 0U &&
                ResolvePlayerOneControls(docked.PlayerOne(), docked.ControllerAway() | PadBit(2U), tv.Handheld).Sdl,
            "docked: controller 2 offered, player 1 keeps SDL's pad");
    tv.Connected = PadBit(1U);
    Require(docked.Step(0.1, tv, true) == 0U, "docked, controller 1 only: nothing offered");
    // pad=1 (sys-autopilot's controller): player 1's at the title, offered
    // once player 1 is in gameplay, whatever it pressed.
    Offer test(1U);
    Require(test.Watched(false) == 0U, "pad=1: not read before gameplay");
    one.Pressed = PadBit(1U);
    Require(test.Step(0.0, one, false) == 0U && test.PlayerOne() == 0U, "pad=1: player 1's at the title");
    Require(test.Step(0.1, one, true) == PadBit(1U), "pad=1: offered in gameplay");
    Offer pinned(3U);
    Pads two = lite;
    two.Connected = PadBit(2U);
    Require(pinned.Step(0.0, two, true) == 0U, "pad=3: controller 2 is not offered");
    two.Connected |= PadBit(3U);
    Require(pinned.Step(0.1, two, true) == PadBit(3U), "pad=3: offered when connected");
    Require(!PlayerOneHandheldOnly(PadBit(1U), false) && !PlayerOneHandheldOnly(PadBit(2U), true),
            "handheld alone only for 1");
}

// Player 1's controller is the full controller used on the title, whatever
// its number (the user: player 1 on a Pro Controller or an upright pair,
// player 2 on one sideways Joy-Con).
void TestPlayerOneController() {
    using namespace SplitScreenJoin;
    for (const bool handheld : {true, false}) {
        // A lone Joy-Con on 1, a Pro Controller on 2 (connected after it).
        Pads pads;
        pads.Handheld = handheld;
        pads.Connected = PadBit(1U) | PadBit(2U);
        pads.Lone = PadBit(1U);
        Offer offer;
        offer.Step(0.0, pads, false);
        Require(offer.Watched(false) == (PadBit(1U) | PadBit(2U)), "before gameplay: both read");
        pads.Pressed = PadBit(2U);
        offer.Step(0.1, pads, false);
        const auto controls = ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway(), handheld);
        Require(offer.PlayerOne() == 2U && !controls.Sdl && controls.Controllers == PadBit(2U),
                "Pro 2 used on the title: player 1's, read from its npad (with the handheld)");
        Require(offer.Watched(false) == 0U, "player 1's chosen: the others are not read before gameplay");
        pads.Pressed = 0U;
        Require(offer.Step(0.2, pads, true) == PadBit(1U), "the Joy-Con on 1 is offered to player 2, not the Pro");
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(1U)) == 1U, "the Joy-Con joins");
        offer.Joined(1U);
        const auto playing = ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway() | PadBit(1U), handheld);
        Require(!playing.Sdl && playing.Controllers == PadBit(2U), "player 1 keeps the Pro while player 2 plays");
        // The Pro disconnects: forgotten.
        pads.Connected = PadBit(1U);
        offer.Step(0.3, pads, true);
        Require(offer.PlayerOne() == 0U, "player 1's controller gone: forgotten");
    }
    {
        // A pair on 1 (one full controller) used on the title, a lone
        // Joy-Con on 2: player 1 on SDL's pad 0, the Joy-Con offered.
        Pads pads;
        pads.Handheld = true;
        pads.Connected = PadBit(1U) | PadBit(2U);
        pads.Lone = PadBit(2U);
        pads.Pressed = PadBit(1U);
        Offer offer;
        offer.Step(0.0, pads, false);
        pads.Pressed = 0U;
        Require(offer.PlayerOne() == 1U && offer.Step(0.1, pads, true) == PadBit(2U) &&
                    ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway(), true).Sdl,
                "pair 1 + Joy-Con 2: the pair is player 1's (SDL), the Joy-Con offered");
    }
    {
        // A Lite with a lone Joy-Con on 1 used on the title: the handheld is
        // player 1, the Joy-Con never is.
        Pads pads;
        pads.Handheld = true;
        pads.Connected = PadBit(1U);
        pads.Lone = PadBit(1U);
        pads.Pressed = PadBit(1U);
        Offer offer;
        offer.Step(0.0, pads, false);
        Require(offer.PlayerOne() == 0U, "Lite + Joy-Con: the Joy-Con is not player 1's");
        const auto title = ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway() | pads.Lone, true);
        Require(!title.Sdl && title.Controllers == 0U, "player 1 reads the handheld alone at the title");
        pads.Pressed = 0U;
        Require(offer.Step(0.1, pads, true) == PadBit(1U), "the Joy-Con is offered in gameplay");
    }
    {
        // Docked, a lone Joy-Con alone used on the title: player 1's, until
        // a full controller is used there.
        Pads pads;
        pads.Connected = PadBit(1U) | PadBit(2U);
        pads.Lone = PadBit(1U);
        pads.Pressed = PadBit(1U);
        Offer offer;
        offer.Step(0.0, pads, false);
        Require(offer.PlayerOne() == 1U, "docked, Joy-Con only: player 1's");
        pads.Pressed = PadBit(2U);
        offer.Step(0.1, pads, false);
        Require(offer.PlayerOne() == 2U, "a full controller used on the title takes over");
        pads.Pressed = PadBit(1U);
        offer.Step(0.2, pads, false);
        Require(offer.PlayerOne() == 2U, "and keeps it");
        pads.Pressed = 0U;
        Require(offer.Step(0.3, pads, true) == PadBit(1U), "the Joy-Con is offered");
    }
}

// SariaUI's rumble shakes player 1's controller (chosen by use on the title)
// and the console's own Joy-Cons, never player 2's: a Pro Controller, a pair
// and a lone Joy-Con each get their vibration devices.
void TestPlayerOneRumble() {
    using namespace SplitScreenJoin;
    using SariaRumble::VibrationDevice;
    using SariaRumble::VibrationDevices;
    constexpr std::uint32_t handheld = SariaRumble::kVibrationNpadHandheld;
    const auto targets = [](std::uint8_t controllers) {
        std::vector<std::uint32_t> npads;
        for (const auto& device : VibrationDevices(controllers, true)) npads.push_back(device.Npad);
        return npads;
    };
    // The devices: the handheld (two motors), then each controller as a
    // Pro Controller, a pair, a left and a right lone Joy-Con.
    const auto two = VibrationDevices(PadBit(2U), true);
    Require(two == std::vector<VibrationDevice>{{handheld, SariaRumble::kVibrationStyleHandheld, 2},
                                                {1U, SariaRumble::kVibrationStyleFullKey, 2},
                                                {1U, SariaRumble::kVibrationStyleJoyDual, 2},
                                                {1U, SariaRumble::kVibrationStyleJoyLeft, 1},
                                                {1U, SariaRumble::kVibrationStyleJoyRight, 1}},
            "controller 2: handheld + its Pro / pair / lone Joy-Con devices");
    Require(targets(0U) == std::vector<std::uint32_t>{handheld}, "no controller: the handheld alone");
    {
        // No drop-in choice (SDL's pad 0): controller 1 and the handheld.
        const PlayerOneControls sdl;
        Require(PlayerOneRumbleControllers(sdl) == PadBit(1U), "SDL: controller 1");
    }
    {
        // A Lite: a Pro Controller on 2 used on the title, a Joy-Con on 1
        // joins as player 2: rumble on the Pro (and the handheld), not 1.
        Pads pads;
        pads.Handheld = true;
        pads.Connected = PadBit(1U) | PadBit(2U);
        pads.Lone = PadBit(1U);
        pads.Pressed = PadBit(2U);
        Offer offer;
        offer.Step(0.0, pads, false);
        pads.Pressed = 0U;
        offer.Step(0.1, pads, true);
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(1U)) == 1U, "the Joy-Con on 1 joins");
        offer.Joined(1U);
        const auto rumble = PlayerOneRumbleControllers(
            ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway() | PadBit(1U), true));
        Require(rumble == PadBit(2U), "Pro 2 used on the title: player 1's rumble on controller 2");
        Require(targets(rumble) == std::vector<std::uint32_t>{handheld, 1U, 1U, 1U, 1U},
                "player 2's controller 1 never shakes");
    }
    {
        // A Lite, a pair on 1 joins as player 2 (player 1 on the handheld):
        // the handheld alone.
        Pads pads;
        pads.Handheld = true;
        pads.Connected = PadBit(1U);
        Offer offer;
        offer.Step(0.0, pads, false);
        offer.Step(0.1, pads, true);
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(1U)) == 1U, "the pair on 1 joins");
        offer.Joined(1U);
        const auto rumble = PlayerOneRumbleControllers(
            ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway() | PadBit(1U), true));
        Require(rumble == 0U && targets(rumble) == std::vector<std::uint32_t>{handheld},
                "player 2 on controller 1: player 1's rumble on the handheld alone");
    }
    {
        // Docked, a lone Joy-Con on 1 used on the title (player 1's): its
        // single-motor devices are among controller 1's.
        Pads pads;
        pads.Connected = PadBit(1U);
        pads.Lone = PadBit(1U);
        pads.Pressed = PadBit(1U);
        Offer offer;
        offer.Step(0.0, pads, false);
        const auto rumble =
            PlayerOneRumbleControllers(ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway(), false));
        Require(rumble == PadBit(1U), "docked lone Joy-Con: player 1's rumble on controller 1");
        const auto devices = VibrationDevices(rumble, true);
        Require(devices[3] == VibrationDevice{0U, SariaRumble::kVibrationStyleJoyLeft, 1} &&
                    devices[4] == VibrationDevice{0U, SariaRumble::kVibrationStyleJoyRight, 1},
                "a lone Joy-Con: one motor, its own style");
    }
}

// Player 2's rumble (p2rumble, 11/30): its instance's own mixer (its hooks on
// its guest memory) to its own controller alone, never the handheld or
// player 1's; player 1's never reaches it; leaving stops its motors and a
// new join sets them up again (another controller too); the setting off
// silences both.
void TestPlayerTwoRumble() {
    using namespace SplitScreenJoin;
    using SariaRumble::VibrationDevice;
    const auto npads = [](const std::vector<VibrationDevice>& devices) {
        std::vector<std::uint32_t> list;
        for (const auto& device : devices) list.push_back(device.Npad);
        return list;
    };
    auto& enabled = SariaRumbleEnabled();
    const bool wasOn = enabled.load();
    enabled.store(true);
    Require(SariaRumble::VibrationDevices(0U, false).empty(), "player 2 without a controller: no device");
    Require(npads(SariaRumble::VibrationDevices(PadBit(3U), false)) == std::vector<std::uint32_t>{2U, 2U, 2U, 2U},
            "player 2's devices: its controller's alone, no handheld");
    // Only while it plays.
    for (const auto phase : {Phase::Booting, Phase::Revealing, Phase::Playing})
        Require(PlayerTwoRumbleControllers(phase, 3U) == PadBit(3U), "player 2's controller while it plays");
    for (const auto phase : {Phase::Waiting, Phase::Covering, Phase::Closing})
        Require(PlayerTwoRumbleControllers(phase, 3U) == 0U, "none once it leaves");
    Require(PlayerTwoRumbleControllers(Phase::Playing, 0U) == 0U, "no controller number: none");

    // A Lite: player 1 on the handheld with a Pro Controller on 2 used on
    // the title, player 2 joined with controller 3.
    const auto oneBits = PlayerOneRumbleControllers(ResolvePlayerOneControls(2U, PadBit(3U), true));
    Require(oneBits == PadBit(2U), "player 1's rumble on its Pro Controller");
    SariaRumble::Runtime one, two;
    SariaRumble::Output oneOut{1U}, twoOut{2U};
    // Player 2 bonks: its source only.
    two.Add({{255, 20, 150}, false, SariaRumble::Bonk});
    Require(one.Sample() == 0 && two.Sample() == 255, "two sources: player 2's event in its mixer alone");
    oneOut.Present(one.Sample(), oneBits);
    twoOut.Present(two.Sample(), PlayerTwoRumbleControllers(Phase::Playing, 3U));
    Require(oneOut.Sends() == 0U && oneOut.Targets().empty(),
            "P2's bonk cannot initialize or vibrate P1's silent motors");
    const auto p2Targets = twoOut.Targets();
    Require(!p2Targets.empty() && std::all_of(p2Targets.begin(), p2Targets.end(),
                [](const VibrationDevice& target) { return target.Npad == 2U; }),
            "P2's bonk targets only its assigned controller");
    Require(twoOut.Amplitude() == 255, "P2's bonk reaches its own output");
    // Player 1 is hit: its controller, not player 2's (still shaking).
    two.Reset();
    one.Add({{180, 20, 100}, false, SariaRumble::EventCount});
    oneOut.Present(one.Sample(), oneBits);
    twoOut.Present(two.Sample(), PlayerTwoRumbleControllers(Phase::Playing, 3U));
    Require(oneOut.Amplitude() == 180 && twoOut.Amplitude() == 0, "player 1's hit shakes player 1's controller only");

    // Player 2 leaves (the panel covers its game): its motors stop (one
    // send of 0 each) and nothing more goes out, whatever its mixer holds.
    const auto sendsPlaying = twoOut.Sends();
    const auto devicesPlaying = twoOut.Targets().size();
    two.Add({{255, 20, 150}, false, SariaRumble::Bonk});
    twoOut.Present(two.Sample(), PlayerTwoRumbleControllers(Phase::Covering, 3U));
    Require(twoOut.Sends() == sendsPlaying + devicesPlaying && twoOut.Targets().empty(),
            "leaving stops every previously assigned vibration device");
    const auto sendsStopped = twoOut.Sends();
    twoOut.Present(two.Sample(), PlayerTwoRumbleControllers(Phase::Closing, 3U));
    Require(twoOut.Sends() == sendsStopped, "left: no further vibration sent");
    // The session drops the instance (Rumble gone) and presents 0 to none.
    twoOut.Present(0, 0U);
    Require(twoOut.Sends() == sendsStopped, "gone: no further vibration sent");

    // A new join with a lone Joy-Con on controller 1: its own new mixer,
    // its one-motor device among controller 1's.
    SariaRumble::Runtime again;
    again.Add({{150, 10, 150}, false, SariaRumble::Projectile});
    twoOut.Present(again.Sample(), PlayerTwoRumbleControllers(Phase::Booting, 1U));
    const auto targets = twoOut.Targets();
    Require(npads(targets) == std::vector<std::uint32_t>{0U, 0U, 0U, 0U} &&
                targets[2] == VibrationDevice{0U, SariaRumble::kVibrationStyleJoyLeft, 1},
            "rejoin: controller 1, a lone Joy-Con one motor");
    Require(twoOut.Amplitude() > 0, "rejoin: its events shake it");

    // Controls > Rumble off: both players' motors stop.
    enabled.store(false);
    oneOut.Present(one.Sample(), oneBits);
    twoOut.Present(again.Sample(), PlayerTwoRumbleControllers(Phase::Playing, 1U));
    Require(oneOut.Amplitude() == 0 && twoOut.Amplitude() == 0, "rumble off: no motor on either");
    enabled.store(wasOn);
}

void TestWallImpactDiagnostics() {
    using namespace SariaRumble;
    struct Memory {
        std::map<U32, U32> Words;
        bool Read32(U32 address, U32 *value) {
            const auto found = Words.find(address);
            if (found == Words.end()) return false;
            *value = found->second;
            return true;
        }
    } memory;
    for (const auto &site : kSites) {
        memory.Words[site.Pc] = site.Word;
        memory.Words[site.Pc + 4U] = site.Following;
    }
    memory.Words[0x0036F5D0U] = 0x0054AC24U;
    memory.Words[kBombLiteral] = kBombExplodeAction;
    memory.Words[kFishHookLiteral] = 0x42F00000U;
    oot3d::recomp::a32::GuestState state{};
    state.r[4] = 0x08001000U;
    memory.Words[state.r[4]] = 2U << 16U; // player actor category
    const auto pc = kSites[MeleeWall].Pc;
    const bool wasRumble = SariaRumbleEnabled().exchange(false);
    const bool wasDiagnostics = WallImpactDiagnosticsEnabled().exchange(false);
    Runtime one, two;
    one.Execute(pc, state, memory, true);
    Require(one.TakeWallImpacts().Count == 0U, "disabled diagnostics do not capture wall impacts");
    WallImpactDiagnosticsEnabled().store(true);
    for (unsigned i = 0; i < 100U; ++i) one.Execute(pc, state, memory, true);
    Require(one.Requests() == 0U && one.Sample() == 0,
            "capturing wall impacts with rumble off must not request vibration");
    // Another rumble event must not overwrite accumulated impact evidence.
    one.Add({{255, 20, 150}, false, Bonk});
    const auto impacts = one.TakeWallImpacts();
    Require(impacts.Count == 100U && impacts.FirstUs <= impacts.LastUs,
            "all impacts survive beyond the first 64 rumble requests and between host drains");
    Require(one.TakeWallImpacts().Count == 0U && two.TakeWallImpacts().Count == 0U,
            "draining clears only that instance's impact window");
    memory.Words[state.r[4]] = 0U;
    one.Execute(pc, state, memory, true);
    Require(one.TakeWallImpacts().Count == 0U, "non-player actors are not wall impacts");
    memory.Words[state.r[4]] = 2U << 16U;
    memory.Words[pc] ^= 1U;
    Runtime mismatched;
    mismatched.Execute(pc, state, memory, true);
    Require(mismatched.TakeWallImpacts().Count == 0U, "unverified guest code is not counted");
    memory.Words[pc] ^= 1U;
    SariaRumbleEnabled().store(true);
    two.Execute(pc, state, memory, true);
    const auto cue = two.TakeLast();
    Require(two.Requests() == 1U && cue && cue->Kind == MeleeWall && cue->Value.Amplitude == 180 &&
                two.TakeWallImpacts().Count == 1U,
            "diagnostics retain the original wall-hit rumble cue exactly once");
    WallImpactDiagnosticsEnabled().store(wasDiagnostics);
    SariaRumbleEnabled().store(wasRumble);
}

// Several controllers may join at once (the user: a Pro Controller and a
// lone Joy-Con, a pair and a lone Joy-Con): the first fresh join press
// wins, the toast pictures the last one pressed, the others are ignored
// (not read, kept from player 1) until player 2 leaves.
void TestOfferMixes() {
    using namespace SplitScreenJoin;
    Pads lite;
    lite.Handheld = true;
    // A Pro Controller on 1, a lone Joy-Con on 2.
    Pads both = lite;
    both.Connected = PadBit(1U) | PadBit(2U);
    both.Lone = PadBit(2U);
    {
        Offer offer;
        Require(offer.Step(0.0, both, true) == (PadBit(1U) | PadBit(2U)) &&
                    offer.Watched(true) == (PadBit(1U) | PadBit(2U)),
                "Pro 1 + Joy-Con 2: both may join, both read");
        Require(offer.Shown() == 1U && offer.ToastAlpha(kToastInSeconds) == 1.0F,
                "the toast pictures the lowest (A) at first");
        Require(offer.Joining(true, 0U) == 0U, "nothing pressed");
        Pads pressed = both;
        pressed.Pressed = PadBit(2U);
        offer.Step(0.1, pressed, true);
        Require(offer.Shown() == 2U, "the Joy-Con pressed something: the toast pictures its button");
        Require(offer.Joining(true, PadBit(2U)) == 2U, "Pro 1 + Joy-Con 2: the Joy-Con's press joins");
        offer.Joined(2U);
        Require(offer.Candidates() == 0U && offer.Watched(true) == 0U && offer.ToastAlpha(0.2) == 0.0F,
                "player 2 plays: the Pro Controller is not read, no toast");
        Require(PlayerOneHandheldOnly(offer.ControllerAway() | PadBit(2U), lite.Handheld),
                "and its presses do not reach player 1 (the handheld alone)");
    }
    {
        Offer offer;
        offer.Step(0.0, both, true);
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(1U)) == 1U, "Pro 1 + Joy-Con 2: the Pro Controller's A joins");
        offer.Joined(1U);
        Require(offer.Watched(true) == 0U && PlayerOneHandheldOnly(offer.ControllerAway(), lite.Handheld),
                "the Joy-Con is ignored; controller 1 is player 2's");
        // Player 2 left: both may join again (the toast shows again).
        Require(offer.Step(5.0, both, true) == (PadBit(1U) | PadBit(2U)) &&
                    offer.ToastAlpha(5.0 + kToastInSeconds) == 1.0F,
                "after the leave both may join again");
        Require(offer.Joining(true, PadBit(1U)) == 0U, "the − that left still held: no join until released");
    }
    {
        Offer offer;
        offer.Step(0.0, both, true);
        Require(offer.Joining(true, PadBit(2U)) == 0U, "held through its offer: no join");
        Require(offer.Joining(true, PadBit(2U)) == 0U, "still held: no join");
        Require(offer.Joining(true, PadBit(1U) | PadBit(2U)) == 1U, "the fresh press wins over the held one");
    }
    {
        Offer offer;
        offer.Step(0.0, both, true);
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(1U) | PadBit(2U)) == 1U, "the same frame: the lowest joins");
    }
    {
        Offer offer;
        offer.Step(0.0, both, true);
        offer.Joining(true, 0U);
        Require(offer.Joining(false, PadBit(2U)) == 0U, "the settings menu open: no join");
        Require(offer.Joining(true, PadBit(2U)) == 0U, "held as the menu closed: no join");
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(2U)) == 2U, "released and pressed: joins");
    }
    // A pair on 1 (one controller, A) and a lone Joy-Con on 3.
    {
        Pads pairAndLone = lite;
        pairAndLone.Connected = PadBit(1U) | PadBit(3U);
        pairAndLone.Lone = PadBit(3U);
        Offer offer;
        Require(offer.Step(0.0, pairAndLone, true) == (PadBit(1U) | PadBit(3U)), "pair 1 + Joy-Con 3: both may join");
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(1U)) == 1U, "the pair's A joins");
        offer.Joined(1U);
        Require(offer.Watched(true) == 0U, "the lone Joy-Con is ignored while the pair plays");
    }
    // Controller 1 played player 1's title; a lone Joy-Con on 2 joins.
    {
        Offer offer;
        Pads title = both;
        title.Lone = 0U;
        title.Pressed = PadBit(1U);
        offer.Step(0.0, title, false);
        Require(offer.Step(0.1, both, true) == PadBit(2U), "controller 1 is player 1's: only 2 may join");
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(2U)) == 2U, "2 joins");
        offer.Joined(2U);
        Require(offer.ControllerAway() == 0U, "controller 1 stays player 1's");
    }
}

// A lone Joy-Con to single assignment (LoneJoyCons): only once its side is
// used alone 1.5 s after it connected; a pair arriving staggered stays one
// controller.
void TestLoneJoyCons() {
    using namespace SplitScreenJoin;
    constexpr std::uint64_t kA = 1U, kX = 4U, kStickRRight = std::uint64_t{1} << 22U;
    const auto look = [](JoySide lone, std::uint64_t buttons = 0U, bool connected = true) {
        NpadLook l;
        l.Connected = connected;
        l.LoneDual = lone;
        l.Buttons = buttons;
        return l;
    };
    {
        // A pair whose right side connects 0.5 s before its left (pressed
        // to wake it): never switched, one controller.
        LoneJoyCons lone;
        Require(lone.Step(1U, 0.0, look(JoySide::Right, kA), true) == Assignment::Keep && lone.Pending(1U),
                "pair: its first side alone (pressed) waits");
        Require(lone.Step(1U, 0.3, look(JoySide::Right), true) == Assignment::Keep, "pair: released");
        Require(lone.Step(1U, 0.5, look(JoySide::None), true) == Assignment::Keep && !lone.Pending(1U),
                "pair: both sides: not alone");
        Require(lone.Step(1U, 2.0, look(JoySide::None, kA), true) == Assignment::Keep && lone.Switched() == 0U,
                "pair: its presses switch nothing");
    }
    {
        // A lone right Joy-Con: a press before 1.5 s alone waits; the next
        // fresh press after it switches it (and that press may join:
        // Pending is false on that frame).
        LoneJoyCons lone;
        lone.Step(2U, 0.0, look(JoySide::Right), true);
        Require(lone.Step(2U, 1.0, look(JoySide::Right, kX), true) == Assignment::Keep && lone.Pending(2U),
                "lone: a press at 1.0 s waits");
        Require(lone.Step(2U, 1.6, look(JoySide::Right, kX), true) == Assignment::Keep,
                "lone: held past 1.5 s is not a fresh press");
        Require(lone.Step(2U, 1.7, look(JoySide::Right, kStickRRight), true) == Assignment::Keep,
                "lone: a stick tilt is not a press");
        Require(lone.Step(2U, 1.8, look(JoySide::Right, kX), true) == Assignment::Single && !lone.Pending(2U) &&
                    lone.Switched() == PadBit(2U),
                "lone: a fresh press after 1.5 s alone switches it");
        // Its HID look once single: no longer dual, kept.
        Require(lone.Step(2U, 1.9, look(JoySide::None, kX), true) == Assignment::Keep && !lone.Pending(2U),
                "switched: kept");
        // Its other side connects (on 3, dual, alone): 2 stays as it is, 3
        // is a second lone Joy-Con once used alone.
        Require(lone.Step(2U, 3.0, look(JoySide::None), true) == Assignment::Keep, "switched: stays");
        lone.Step(3U, 3.0, look(JoySide::Left), true);
        Require(lone.Pending(3U) && lone.Step(3U, 3.5, look(JoySide::Left, kA), true) == Assignment::Keep,
                "its other side on 3: waits");
        lone.Step(3U, 4.5, look(JoySide::Left), true);
        Require(lone.Step(3U, 4.6, look(JoySide::Left, kA), true) == Assignment::Single &&
                    lone.Switched() == (PadBit(2U) | PadBit(3U)),
                "a second lone Joy-Con, switched on its own");
        // Disconnect: back to dual at once (a pair connecting there later
        // stays a pair); reconnected it waits again.
        Require(lone.Step(2U, 5.0, look(JoySide::None, 0U, false), true) == Assignment::Dual &&
                    lone.Switched() == PadBit(3U),
                "disconnected: dual again");
        Require(lone.Step(2U, 5.1, look(JoySide::None, 0U, false), true) == Assignment::Keep, "restored once");
        lone.Step(2U, 6.0, look(JoySide::Right), true);
        Require(lone.Step(2U, 6.5, look(JoySide::Right, kX), true) == Assignment::Keep, "reconnected: waits again");
        lone.Step(2U, 7.0, look(JoySide::Right), true);
        Require(lone.Step(2U, 7.6, look(JoySide::Right, kX), true) == Assignment::Single,
                "reconnected: switched again once used alone");
        // Exit (or drop-in off): every switched number back to dual, once.
        Require(lone.Release() == (PadBit(2U) | PadBit(3U)) && lone.Switched() == 0U, "released at exit");
        Require(lone.Step(2U, 8.0, look(JoySide::None, 0U, false), true) == Assignment::Keep,
                "released: nothing restored twice");
    }
    {
        // A Pro Controller (or a pair) is never switched.
        LoneJoyCons lone;
        lone.Step(4U, 0.0, look(JoySide::None), true);
        Require(lone.Step(4U, 3.0, look(JoySide::None, kA), true) == Assignment::Keep && !lone.Pending(4U),
                "a full controller: kept");
    }
    {
        // Not while it may not join (another plays; controller 1 docked):
        // its time alone counts from when it may.
        LoneJoyCons lone;
        lone.Step(1U, 0.0, look(JoySide::Right), false);
        Require(lone.Step(1U, 3.0, look(JoySide::Right, kX), false) == Assignment::Keep && !lone.Pending(1U),
                "may not: kept, not waiting");
        lone.Step(1U, 3.1, look(JoySide::Right), true);
        Require(lone.Step(1U, 3.5, look(JoySide::Right, kX), true) == Assignment::Keep, "may: counts from now");
        lone.Step(1U, 4.5, look(JoySide::Right), true);
        Require(lone.Step(1U, 4.7, look(JoySide::Right, kX), true) == Assignment::Single, "then switched");
    }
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
    Require(left.Step(lite) == 1U && PlayerOneHandheldOnly(PadBit(left.Number()), lite.Handheld),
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

// Player 1's scene changes are gameplay for the offer (StaysInNativeGameplay):
// their frames between two scenes (no state, or a PlayState without its
// scene) once took the offer back, so controller 1 reached player 1 there and
// a press on the waiting controller (a tilt counts) made it player 1's for
// good. The user's three set-ups and the pad=1 test mode, each through a door.
void TestPlayerOneAcrossScenes() {
    using namespace SplitScreenJoin;
    const auto view = [](uint32_t mode, uint32_t state, uint8_t type, int16_t scene, bool valid = true) {
        NativeHeadlessGuestView v;
        v.GameMode = mode;
        v.GameState = state;
        v.GameStateType = type;
        v.Scene = scene;
        v.Valid = valid;
        return v;
    };
    constexpr uint32_t kState = 0x0872C230U;
    // As player 1's probe lines show them: the boot, the title's demo (mode
    // 1), the file select (mode 2, then 0 once a file is chosen), its
    // PlayState before its scene, Link's house; a door (no state, then the
    // new PlayState before its scene), the forest; the title again.
    const NativeHeadlessGuestView boot = view(0U, 0U, 0U, -1);
    const NativeHeadlessGuestView demo = view(1U, kState, 3U, 107);
    const NativeHeadlessGuestView files = view(2U, kState, 5U, -1);
    const NativeHeadlessGuestView chosen = view(0U, kState, 5U, -1);
    const NativeHeadlessGuestView loading = view(0U, kState, 3U, -1);
    const NativeHeadlessGuestView house = view(0U, kState, 3U, 52);
    const NativeHeadlessGuestView between = view(0U, 0U, 0U, -1);
    const NativeHeadlessGuestView forest = view(0U, kState, 3U, 85);
    const NativeHeadlessGuestView unread = view(0U, kState, 3U, 52, false);
    Require(BetweenNativeScenes(loading) && BetweenNativeScenes(between) && !InNativeGameplay(loading) &&
                !InNativeGameplay(between),
            "a door's frames are not gameplay by the view alone");
    bool in = false;
    for (const auto& step : {boot, demo, files, chosen, loading})
        Require(!(in = StaysInNativeGameplay(in, step)), "the boot, title, file select and the first load: not yet");
    Require((in = StaysInNativeGameplay(in, house)), "Link's house: in gameplay");
    for (const auto& step : {between, loading, unread, forest})
        Require((in = StaysInNativeGameplay(in, step)), "a door, an unreadable view, the next scene: still in gameplay");
    Require(!(in = StaysInNativeGameplay(in, demo)) && !StaysInNativeGameplay(in, loading),
            "the title again: out, and its loads keep it out");

    // Frames of a door for an Offer: each one's inGameplay from the latch.
    const auto door = [&](Offer& offer, const Pads& pads, double now) {
        bool latched = true;
        for (const auto& step : {between, loading}) {
            latched = StaysInNativeGameplay(latched, step);
            offer.Step(now, pads, latched);
            now += 0.016;
        }
        latched = StaysInNativeGameplay(latched, forest);
        return offer.Step(now, pads, latched);
    };

    // (c) A Lite, a Pro Controller on 1 never used on the title: offered in
    // gameplay; pressed (or tilted) during player 1's door, still offered,
    // player 1 still on the handheld alone.
    {
        Pads pads;
        pads.Handheld = true;
        pads.Connected = PadBit(1U);
        Offer offer;
        offer.Step(0.0, pads, false);
        Require(offer.Step(0.1, pads, true) == PadBit(1U), "(c) the Pro is offered in gameplay");
        Pads pressed = pads;
        pressed.Pressed = PadBit(1U);
        Require(door(offer, pressed, 0.2) == PadBit(1U) && offer.PlayerOne() == 0U,
                "(c) pressed through player 1's door: still offered, never player 1's");
        const auto controls = ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway(), pads.Handheld);
        Require(!controls.Sdl && controls.Controllers == 0U, "(c) player 1 reads the handheld alone through the door");
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(1U)) == 1U, "(c) the Pro joins after it");
        // The view alone (before): the door's frames were the title's.
        Offer raw;
        raw.Step(0.0, pads, InNativeGameplay(house));
        raw.Step(0.1, pressed, InNativeGameplay(between));
        Require(raw.PlayerOne() == 1U && raw.Step(0.2, pads, InNativeGameplay(forest)) == 0U &&
                    ResolvePlayerOneControls(raw.PlayerOne(), raw.ControllerAway(), pads.Handheld).Sdl,
                "(c) by the view alone a press at the door made the Pro player 1's (SDL's pad 0), never offered");
    }
    // (a) A Lite, a lone Joy-Con on 1: never player 1's, a door included.
    {
        Pads pads;
        pads.Handheld = true;
        pads.Connected = PadBit(1U);
        pads.Lone = PadBit(1U);
        pads.Pressed = PadBit(1U);
        Offer offer;
        offer.Step(0.0, pads, false);
        Require(offer.PlayerOne() == 0U && offer.Step(0.1, pads, true) == PadBit(1U), "(a) the Joy-Con is offered");
        Require(door(offer, pads, 0.2) == PadBit(1U) && offer.PlayerOne() == 0U &&
                    PlayerOneHandheldOnly(offer.ControllerAway() | pads.Lone, pads.Handheld),
                "(a) through the door: offered, player 1 on the handheld alone");
        offer.Joining(true, 0U);
        Require(offer.Joining(true, PadBit(1U)) == 1U, "(a) it joins");
        offer.Joined(1U);
        Require(PlayerOneHandheldOnly(offer.ControllerAway() | PadBit(1U), pads.Handheld),
                "(a) player 2 plays it: player 1 on the handheld alone");
    }
    // (b) A Lite, a Pro Controller on 2 used on the title (connected after a
    // lone Joy-Con on 1): player 1's through the door, the Joy-Con offered.
    {
        Pads pads;
        pads.Handheld = true;
        pads.Connected = PadBit(1U) | PadBit(2U);
        pads.Lone = PadBit(1U);
        pads.Pressed = PadBit(2U);
        Offer offer;
        offer.Step(0.0, pads, false);
        pads.Pressed = PadBit(1U) | PadBit(2U);
        Require(offer.Step(0.1, pads, true) == PadBit(1U) && door(offer, pads, 0.2) == PadBit(1U) &&
                    offer.PlayerOne() == 2U,
                "(b) the Pro stays player 1's through the door, the Joy-Con offered");
        const auto controls = ResolvePlayerOneControls(offer.PlayerOne(), offer.ControllerAway() | pads.Lone, true);
        Require(!controls.Sdl && controls.Controllers == PadBit(2U), "(b) player 1 reads the handheld and the Pro's npad");
        // That npad's sticks: the Pro's over the Lite's resting stick (the
        // user's, game log 11/29), which libnx's merged npad had kept.
        const std::array<SwitchSticks, 2> sticks{SwitchSticks{{-1021, -301}, {0, 0}},
                                                 SwitchSticks{{0, 32767}, {-20000, 0}}};
        const auto merged = MergeSwitchSticks(sticks).Sticks;
        Require(merged.Left.Y == 32767 && merged.Right.X == -20000, "(b) the Pro's sticks move Link and the camera");
    }
    // pad=1 (sys-autopilot's controller 1): offered once player 1 plays,
    // kept from player 1 through a door before the join and after it.
    {
        Pads pads;
        pads.Handheld = true;
        pads.Connected = PadBit(1U);
        Offer test(1U);
        test.Step(0.0, pads, false);
        Require(test.Step(0.1, pads, true) == PadBit(1U), "pad=1: offered in gameplay");
        Pads pressed = pads;
        pressed.Pressed = PadBit(1U);
        Require(door(test, pressed, 0.2) == PadBit(1U) && PlayerOneHandheldOnly(test.ControllerAway(), pads.Handheld),
                "pad=1: through player 1's door controller 1 stays offered, player 1 on the handheld alone");
        test.Joining(true, 0U);
        Require(test.Joining(true, PadBit(1U)) == 1U, "pad=1: it joins");
        test.Joined(1U);
        Require(PlayerOneHandheldOnly(test.ControllerAway() | PadBit(1U), pads.Handheld),
                "pad=1: player 2 plays it, player 1 on the handheld alone");
    }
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

// The toast: a pill at the bottom, centred, its words and A glyph in order.
void TestToastLayout() {
    using namespace SplitScreenJoin;
    const auto width = [](std::string_view text, float size) { return static_cast<float>(text.size()) * size * 0.5F; };
    const Rect window{0.0F, 0.0F, 1280.0F, 720.0F};
    const auto t = LayoutToast(window, width);
    Require(std::abs(t.Box.X + t.Box.Width * 0.5F - 640.0F) < 0.5F && t.Box.Y > 720.0F * 0.75F &&
                std::abs(t.Box.Y + t.Box.Height - 720.0F * kToastBottom) < 0.5F,
            "centred at the bottom, above the rupee row");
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

// Player 2's half at 60 FPS (oot3d_split_view_cadence.h): its game closes a
// frame every other present (30 steps a second), as the english.9 logs show
// (split_view frames=75 repeats=75 per 150 presents).
void TestViewCadence() {
    using namespace SplitViewCadence;
    // One second of presents in steady play (every pair continuous); the
    // session's bookkeeping of InBetweenDue.
    const auto run = [](bool interpolation, bool hold, uint32_t everyN, uint32_t* pictures, uint32_t* inBetweens) {
        bool due = false;
        *pictures = 0U;
        *inBetweens = 0U;
        for (uint32_t present = 0U; present < 60U; ++present) {
            Inputs in{.Interpolation = interpolation, .NewFrame = present % everyN == 0U};
            if (in.NewFrame) {
                in.ContinuousPair = true;
            } else {
                in.InBetweenDue = due;
                in.Hold = hold;
            }
            const Show show = Resolve(in);
            due = show == Show::Step;
            *pictures += show == Show::Again ? 0U : 1U;
            *inBetweens += show == Show::InBetween ? 1U : 0U;
        }
    };
    uint32_t pictures = 0U, inBetweens = 0U;
    run(false, false, 2U, &pictures, &inBetweens);
    Require(pictures == 30U && inBetweens == 0U, "30 FPS: one picture a step (the english.9 30 beside 60)");
    run(true, false, 2U, &pictures, &inBetweens);
    Require(pictures == 60U && inBetweens == 30U, "60 FPS: a step and its in-between every two presents");
    run(true, true, 2U, &pictures, &inBetweens);
    Require(pictures == 30U && inBetweens == 0U, "held (player 1 dropped, its menu): the step image again");
    run(true, false, 3U, &pictures, &inBetweens);
    Require(pictures == 40U && inBetweens == 20U, "a slower game: one in-between per step, then the same picture");
    Require(Resolve({.Interpolation = true, .NewFrame = true}) == Show::Direct,
            "the first frame, or a pair not continuous (a scene change): the new frame as it is");
    Require(Resolve({.Interpolation = false, .NewFrame = true, .ContinuousPair = true}) == Show::Direct,
            "30 FPS: every frame as it is");
    Require(Resolve({.Interpolation = true, .NewFrame = true, .ContinuousPair = true}) == Show::Step,
            "a continuous pair: its previous frame (alpha 0)");
    Require(Resolve({.Interpolation = true, .InBetweenDue = false}) == Show::Again,
            "its in-between already shown: the same picture");
    Require(EffectiveResolutionSixty(DynamicResolutionSixtyMode::Full, true) == DynamicResolutionSixtyMode::Dynamic &&
                EffectiveResolutionSixty(DynamicResolutionSixtyMode::Full, false) == DynamicResolutionSixtyMode::Full &&
                EffectiveResolutionSixty(DynamicResolutionSixtyMode::Dynamic, false) ==
                    DynamicResolutionSixtyMode::Dynamic,
            "split screen at 60 FPS: Dynamic; the choice again after the leave");
}

// Player 2's draws captured and planned as player 1's (NativeGuestPicaViewOptions):
// the frontend's and the plan builder's options at construction, the queue's
// at Attach, and the same draws through a view on every legacy path, one on
// the console's paths and one on those with its plan worker (offload_split:
// the worker builds with the same options, parallel with the render thread's
// resolve only there). (The packets, snapshots and plans being the same is
// the list-walk, capture-delta and plan-build tests' proof.)
void TestViewOptions() {
    constexpr uint32_t kLinear = 0x14000000U;
    constexpr size_t kLinearBytes = 0x400000U;
    NativeA32ProcessImageManifest manifest;
    manifest.LinearHeapBaseAddress = kLinear;
    manifest.LinearHeapSize = kLinearBytes;
    // Two draws of one triangle: a vertex program of one END, one attribute
    // from the linear heap, no textures (the capture test's steady state).
    std::vector<uint32_t> list;
    const auto put = [&](uint32_t id, uint32_t value, uint32_t mask = 0xFU) { Command(list, id, value, mask); };
    put(0x117, 2U);
    put(0x04F, 1U);
    put(0x050, 0x03020100U);
    put(0x2BD, 1U);
    put(0x2BA, 0x7FFF0000U);
    put(0x200, 0x04000000U);  // vertex arrays from physical 0x20000000 (the linear heap)
    put(0x229, 0U);
    put(0x2CB, 0U);
    put(0x2CC, 0x88000000U);
    put(0x2D5, 0U);
    put(0x2D6, 0x88000000U);
    for (uint32_t draw = 0U; draw < 2U; ++draw) {
        put(0x040, 0U);
        put(0x065, 0U);
        put(0x100, 0U);
        put(0x101, 0U);
        put(0x116, 0U);
        put(0x11D, 0x18000000U >> 3U);
        put(0x11C, 0x18200000U >> 3U);
        put(0x11E, (239U << 12U) | 400U | (1U << 24U));
        put(0x113, 0xFU);
        put(0x115, 3U);
        put(0x041, 0x3F0000U);
        put(0x080, 0U);
        put(0x201, 0U);
        put(0x202, 0U);
        Command(list, 0x203U, 0x100000U + draw * 0x100U, 0xFU, {0U, (12U << 16U) | (1U << 28U)}, true);
        put(0x2B9, 0U);
        put(0x2BB, 0x76543210U);
        put(0x228, 3U);
        put(0x22A, 0U);
        put(0x25E, 0U, 0x2U);
        put(0x22E, 1U);
    }
    NativeA32CtrHostServices host;
    const auto drawThrough = [&](const NativeGuestPicaViewOptions& options, bool console, bool worker) {
        NativeA32Memory memory;
        std::string error;
        Require(memory.MapRegion({"linear", kLinear, kLinearBytes, true, false, {}}, &error), "linear heap mapped");
        std::vector<uint8_t> vertices(0x1000U);
        for (size_t index = 0; index < vertices.size(); ++index) vertices[index] = static_cast<uint8_t>(index * 7U);
        Require(memory.WriteBytes(kLinear + 0x100000U, vertices), "vertices written");
        NativeGuestPicaView view(1ULL << 40U, options, worker);
        Require(view.Queue() == nullptr, "no queue before Attach");
        Require(view.Frontend().ListWalkFast() == console && view.Frontend().InPlaceDrawPackets() == console,
                "the frontend's walk and in-place packets from the options");
        Require(view.PlanBuilder().Options().CanonicalIdentity == !console &&
                    view.PlanBuilder().Options().InPlace == console && view.PlanBuilder().Parallel() == worker &&
                    view.PlanBuilder().PredecodeTexturesEnabled() == console &&
                    view.PlanBuilder().Deferred() == worker && view.PlanBuilder().WorkerEnabled() == worker,
                "the plan builder's options from the options (its worker's, or serial builds)");
        view.Attach(memory, manifest);
        Require(view.Queue() != nullptr && view.Queue()->LeanCapture() == console &&
                    view.Queue()->VertexSnapshotFast() == console && view.Queue()->TextureSnapshotFast() == console &&
                    !view.Queue()->CaptureDelta(),
                "the queue's capture paths from the options at Attach (never capture delta)");
        Oot3dGspCommandPacket command{};
        command.Control = kSubmitList;
        command.Parameters[0] = kLinear + 0x10000U;
        command.Parameters[1] = static_cast<uint32_t>(list.size() * 4U);
        Require(view.Frontend().SubmitGspCommand(command, list, &error), error.c_str());
        bool signaled = true;
        Require(view.Drain(host, memory, &signaled, &error), error.c_str());
        Require(!signaled, "no completion asked, none signaled");
        if (worker) {
            // The published batch goes to the view's worker, which builds both plans.
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            while (view.ReadStats().WorkerBuilds < 2U && std::chrono::steady_clock::now() < deadline)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            Require(view.ReadStats().WorkerBuilds == 2U, "the view's worker built both plans");
        }
        return view.ReadStats();
    };
    NativeGuestPicaViewOptions console;
    console.LeanCapture = true;
    console.ListWalkFast = true;
    console.VertexSnapshotFast = true;
    console.TextureSnapshotFast = true;
    console.PlanCanonicalIdentity = false;
    console.PlanInPlace = true;
    console.PlanParallel = true;
    console.PredecodeTextures = true;
    const auto legacy = drawThrough({}, false, false);
    const auto fast = drawThrough(console, true, false);
    const auto offloaded = drawThrough(console, true, true);
    Require(legacy.Draws == 2U && fast.Draws == 2U && offloaded.Draws == 2U && legacy.DrainPasses == 1U &&
                fast.DrainPasses == 1U && offloaded.DrainPasses == 1U,
            "every view captures and plans the same two draws in one drain");
}

} // namespace

int main() {
    TestCommandListInterrupts();
    TestTransfers();
    TestOptions();
    TestSettingText();
    TestTallFill();
    TestFileCopy();
    TestSavedJoinCapture();
    TestSavedJoinNativeBoot();
    TestInput();
    TestWindowLine();
    TestJoinPhases();
    TestJoinMenuLeaveAndFailure();
    TestMenuOwner();
    TestJoinLayout();
    TestJoinReveal();
    TestJoinDisconnectAndOff();
    TestOffer();
    TestPlayerOneController();
    TestPlayerOneRumble();
    TestPlayerTwoRumble();
    TestWallImpactDiagnostics();
    TestOfferMixes();
    TestLoneJoyCons();
    TestLeftPad();
    TestPlayerOneAcrossScenes();
    TestLayoutDip();
    TestToastLayout();
    TestViewOptions();
    TestViewCadence();
    std::puts("oot3d_splitscreen_probe_tests: ok");
    return 0;
}
