#pragma once

// Split screen (L3+R3 > Game > Split screen, oot3d_split_screen_panel.h;
// config/split_screen; SWITCH_PORT.md "Split-screen probe"): a second game
// instance (oot3d_native_headless_instance.h) boots beside the game and runs
// on its own host thread at the 3DS's 60 Hz refresh, with its own save
// folder (savedata-p2) and no sound, drawn by the game's renderer in the
// right half of the screen (player 1 in the left half) with player 2's own
// controller. With that controller (input=pad, mode=view: the default)
// player 2 drops in: player 1 plays in full screen with nothing of split
// screen running; another controller is offered the join (a toast), its A
// splits the screen live and boots the instance, and it closes when player 2
// leaves, the screen whole again (oot3d_split_screen_join.h); one runner per
// join. Headless and scripted input (test words) boot it with the game.
// logs/splitscreen_probe.txt gets one line per window (guest ms per refresh,
// pacing, heap, where its game is), the offers, joins, layout changes and
// leaves, the game log the start, every change of its game state and the
// end. Desktop: TRIAEVUM_SPLITSCREEN_PROBE, when set, replaces the file's
// text.
//
// The file's text, words separated by spaces (all optional; no file: the
// defaults). The panel writes split=, p2file= and lock30= (all live) and
// keeps every other word (the hidden and test words below):
//   split=on|off  drop-in split screen (default on); headless and scripted
//                 input: player 2 starts with the game
//   p2file=active|own  default: copy P1's active LAST SAVED slot and
//                 start it normally, in its Normal/MQ bank; own: P2's own
//                 files (legacy 1|2|3 read as active). Copies use savedata-p2-copy and a
//                 private writer, never P1's files or unsaved process state.
//   lock30=on|off  Steady 30 FPS while split (default on): from the join
//                 until player 2 has left both halves present as 30 FPS
//                 does, then the player's own FPS (config/fps60,
//                 config/fps60_mode) again (oot3d_native_launch_frame_rate.h
//                 SplitLockThirtyFrameRateMode); off: the player's FPS
//                 while split too
// Hidden words (kept, not in the panel): fill=, link=, controllers=.
// Test words (sys-autopilot sessions, measurements):
//   minutes=N     stop after N minutes (default 0 = until the game exits)
//   core=1|2|any  the host cores it may run on (default 1, as the
//                 guest_instance thread role; any = 1 or 2)
//   priority=N    its host thread's priority, 0x2C-0x3B (hex with 0x, or
//                 decimal; default the guest_instance role's)
//   input=idle|menu|save|pad  pad (default): player 2's own controller
//                 (pad=), sticks included, with player 1's button bindings;
//                 idle; menu: START and A taps in turn every
//                 1.5 s, which walk the title and file select into the
//                 first file, and stop once its game is in gameplay (so it
//                 never reaches the pause menu's Save page); save: the same
//                 taps without the stop, which go on into the pause menu and
//                 save into its own folder about every 6 s (a save-path
//                 test; never on the player's folder); pad: player 2's own
//                 controller (pad=), sticks included, with player 1's
//                 button bindings
//   pad=N         input=pad: pins the controller offered to player 2 to
//                 number N (default any: the first controller that is not
//                 player 1's, oot3d_split_screen_join.h Offer). 1 is the
//                 test mode for sys-autopilot's virtual controller, which is
//                 controller 1 on the Lite: it plays player 1 until player 1
//                 is in gameplay, then it is the second controller (offered,
//                 player 2's after its A) and player 1 keeps the handheld
//                 controls alone (not with controllers=joycons, where
//                 controller 1 is player 1's)
//   controllers=separate|joycons  how the two players hold their
//                 controllers. separate (default): player 1 has the handheld
//                 and controller 1 (through SDL), player 2 the other one.
//                 joycons: one Joy-Con each, held sideways: each detached
//                 pair of controllers 1 and 2 is split into two lone Joy-Cons
//                 (single assignment; joined again at exit), player 1 reads
//                 controller 1 (the left Joy-Con of the first pair) and
//                 player 2 the right one (which Horizon puts on the next
//                 free controller number: 2 with one pair). A
//                 lone Joy-Con of either player is read sideways
//                 (MapSidewaysJoyCon, oot3d_native_a32_input.h); any other
//                 controller as it is, so a Pro Controller per player works
//                 too. With either setting a lone Joy-Con as player 2's
//                 controller is read sideways.
//   joycon_test=left|right  test word: player 2's controller (pad=) is read
//                 as a lone Joy-Con of that side, whatever it is, so
//                 sys-autopilot's virtual Pro Controller (pad=1) reaches the
//                 sideways mapping, its shift layer and the menu chord: the
//                 left side's D-pad is the four buttons, its stick click the
//                 shift and its Minus START (no SL/SR)
//   link=on|off   mode=view: the in-process LAN link (default on): player
//                 1's LAN session hosts as "P1" and player 2's joins it as
//                 "P2" over Lan::CreateInProcessLink, so progress, item
//                 gives and Link ghosts flow between the two games as
//                 between two consoles, each player seeing the other's Link
//                 with its name in their half. Player 1's Multiplayer panel
//                 shows that session and takes no commands meanwhile.
//   log_s=N       seconds per logs/splitscreen_probe.txt line (default 5)
//   save=NAME     its save folder beside savedata (default savedata-p2;
//                 p2file= copies go to savedata-p2-copy instead)
//   mode=headless|view  view (default): its GPU work through its own PICA
//                 frontend and queue into the right half
//                 (oot3d_native_guest_pica_view.h); headless: no picture
//   fill=letterbox|tall|zoom  mode=view: how each picture fills its 640x720
//                 half. letterbox: the whole frame fitted, bars above and
//                 below. tall (default): an 8:9 picture, the 3DS's
//                 horizontal view and more above and below (both games'
//                 frustums taller, Vert+), except in the small rooms that
//                 are modelled only inside the 3DS's view
//                 (kSplitScreenZoomScenes), shown with zoom; each half
//                 follows its own player's scene (SplitScreenFillFollower).
//                 zoom: the middle 8:9 of the 16:9 picture (cropped at the
//                 sides) everywhere. In tall and zoom the games' placed UI
//                 keeps its shape inside the half.
//
// With config/second_core on, the game and the instance each have their own
// kernel lock and world stops (one per guest image,
// oot3d_native_a32_second_core.h): the instance's own second core stays off.

#include "oot3d_native_a32_input.h"
#include "oot3d_native_headless_instance.h"
#include "oot3d_native_saved_join.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Oot3dNativeGame {

struct SplitScreenProbeOptions {
    enum class Cores : uint8_t { Any, Core1, Core2 };
    enum class Input : uint8_t { Idle, Menu, Save, Pad };
    enum class Mode : uint8_t { Headless, View };
    enum class Fill : uint8_t { Letterbox, Tall, Zoom };
    // split=: drop-in on (input=pad); player 2 starts with the game
    // (headless, scripted input).
    bool On = true;
    // p2file=: 0 own, 4 P1's active last-saved slot.
    uint8_t PlayerTwoFile = kSplitScreenActiveSavedFile;
    // Immutable join capture, not a config word. No source is guessed.
    std::optional<NativeSavedJoinSelection> SavedJoin;
    // Session-owned status, outliving the runner; not a config word.
    std::atomic<bool>* SaveFailed = nullptr;
    // lock30=: both halves at a steady 30 FPS while player 2 is in.
    bool LockThirty = true;
    uint32_t Minutes = 0U;
    Cores HostCores = Cores::Core1;
    Input Script = Input::Pad;
    uint32_t LogSeconds = 5U;
    std::string SaveFolder = "savedata-p2";
    Mode Presentation = Mode::View;
    Fill Layout = Fill::Tall;
    // input=pad: the controller offered to player 2 (1-8), 0 = any.
    uint32_t Pad = 0U;
    // Its host thread's priority; 0 = the guest_instance role's.
    uint32_t Priority = 0U;
    // controllers=: one controller each, or one Joy-Con each held sideways.
    enum class Controllers : uint8_t { Separate, JoyCons };
    Controllers Holding = Controllers::Separate;
    // mode=view: the in-process LAN link between the two games.
    bool Link = true;
    // joycon_test=: player 2's controller read as a lone Joy-Con.
    std::optional<NativeJoyConSide> JoyConTest;
    // Not a word of the file: the session's config/offload_split
    // (oot3d_native_offload.h). Player 2's plans and texture decode on a
    // worker on core 2 (mode=view), the audio threads on core 2 while it
    // runs (ResolveSecondInstancePlacement).
    bool Offload = false;
};

// Unknown or malformed words are left at their default and named in
// `rejected` (the start log line shows them).
SplitScreenProbeOptions ParseSplitScreenProbeOptions(std::string_view text,
                                                     std::vector<std::string>* rejected = nullptr);

// fill=tall's rooms shown with zoom (the game's scene ids; the 3DS models
// them only inside its own vertical view, so a taller one shows the void
// above or below: ~/workshop-OOT/runs/tall-survey): Know-It-All brothers'
// house, Twins', Mido's and Saria's houses, Kokiri shop, Goron shop, Zora
// shop, Bombchu shop, Happy Mask shop, Link's house.
inline constexpr std::array<int16_t, 10> kSplitScreenZoomScenes{38, 39, 40, 41, 45, 46, 47, 50, 51, 52};

// What a half shows in scene `scene` with fill `configured`: tall's zoom
// rooms zoom, anything else as configured.
[[nodiscard]] SplitScreenProbeOptions::Fill SplitScreenSceneFill(SplitScreenProbeOptions::Fill configured,
                                                                  int scene) noexcept;

// One player's half: its fill follows the player's scene, decided only when
// the game reports a new scene id (a scene load, while its picture is still
// black from the transition), never within a scene. Fed the scene id its
// owner already reads each frame (no read of its own).
class SplitScreenFillFollower {
  public:
    using Fill = SplitScreenProbeOptions::Fill;
    explicit SplitScreenFillFollower(Fill configured = Fill::Tall) noexcept
        : mConfigured(configured), mShown(configured) {}
    // `scene`: the scene id its game reports now, < 0 for none (between
    // game states, the title). True when the half's fill changed.
    bool Observe(int scene) noexcept;
    [[nodiscard]] Fill Shown() const noexcept { return mShown; }

  private:
    Fill mConfigured;
    Fill mShown;
    int mScene = -1;
};

// The log's word for a fill: "letterbox", "tall", "zoom".
[[nodiscard]] std::string_view SplitScreenFillName(SplitScreenProbeOptions::Fill fill) noexcept;

// logs/splitscreen_probe.txt's line when player `player`'s half switches
// fill at a scene load (SplitScreenFillFollower::Observe true): the scene id
// that picked it, the fill before and now; `halves`: the screen is split
// now (else player 1 plays alone and the half shows it at the next join).
[[nodiscard]] std::string SplitScreenFillSwitchLine(unsigned player, int scene, SplitScreenProbeOptions::Fill from,
                                                    SplitScreenProbeOptions::Fill to, bool halves);

// The scripted input of refresh `refresh` (0-based); `inGameplay`: its game
// has reached gameplay (input=menu stops pressing from then on).
NativeA32HidState SplitScreenProbeInput(SplitScreenProbeOptions::Input script, uint64_t refresh,
                                        bool inGameplay = false);

// One logs/splitscreen_probe.txt window: per refresh, the host time of
// NativeHeadlessInstance::RunRefresh, and the refreshes that started late.
class SplitScreenProbeWindow {
  public:
    void AddRefresh(double milliseconds, bool late);
    void AddSkipped(uint64_t refreshes) { mSkipped += refreshes; }
    [[nodiscard]] uint64_t Refreshes() const noexcept { return mSamples.size(); }
    // "refreshes=N hz=R guest_ms_avg=A guest_ms_p95=P guest_ms_max=M late=L skipped=S"
    // over `seconds` of wall time; then clears the window.
    std::string TakeLine(double seconds);

  private:
    std::vector<double> mSamples;
    uint64_t mLate = 0U;
    uint64_t mSkipped = 0U;
};

// config/split_screen (the panel's file), beside the game's other settings.
inline constexpr const char* kSplitScreenConfigName = "split_screen";
// p2file=active: the copy of player 1's last-saved active file, beside savedata.
inline constexpr const char* kSplitScreenFileCopyFolder = "savedata-p2-copy";

// The file's text in `configDirectory` (desktop: the variable's, when set),
// or nothing when there is none.
std::optional<std::string> ReadSplitScreenConfig(const std::filesystem::path& configDirectory);

// `text` with the panel's words (split=, p2file=, lock30=) set from
// `setting`; every other word kept as it is.
std::string UpdateSplitScreenSettingText(std::string_view text, const SplitScreenProbeOptions& setting);

// Whether two save directories are the same writer. Lexical on every
// platform; the desktop also checks filesystem identity (links). The
// Switch's fsdev reports st_dev = st_ino = 0 for every path, so there
// std::filesystem::equivalent() calls any two existing paths the same.
bool SameSaveDirectory(const std::filesystem::path& first, const std::filesystem::path& second);

// Copy the captured bank/slot into private slot 0 of that bank. Refuses unavailable,
// corrupt or aliased source/destination files; never falls back to own files.
bool CopyPlayerOneFileForPlayerTwo(const std::filesystem::path& saveDirectory,
                                   const std::filesystem::path& copyDirectory,
                                   const NativeSavedJoinSelection& selection, std::string* error);

// The game's side of the instance (the session, mode=view), called on the
// probe's thread; it outlives the runner's thread.
class SplitScreenProbeClient {
  public:
    virtual ~SplitScreenProbeClient() = default;
    // Before the instance is made (its thread, off the game thread): its
    // hooks on the instance's config.
    virtual void Install(NativeHeadlessInstanceConfig& instance) = 0;
    // The instance is made and not started yet: hooks on its memory and
    // view (the view's own, before it attaches).
    virtual void Attach(NativeHeadlessInstance& instance, NativeGuestPicaView* view) = 0;
    // Before every refresh, between refreshes (it may call into the guest):
    // the input the refresh runs with. `scripted`: the script's
    // (input=idle|menu|save; none with input=pad, where the client reads
    // player 2's controller).
    virtual NativeA32HidState Input(NativeHeadlessInstance& instance, const NativeA32HidState& scripted) = 0;
    // Automatic saved-file boot failure, surfaced by the runner as a stopped
    // join. Empty during boot or after successful normal gameplay loading.
    [[nodiscard]] virtual std::string_view BootError() const noexcept = 0;
    // input=pad: player 2's controller drives the instance (pad=1: from the
    // hand-off on). The runner writes logs/splitscreen_probe.txt's
    // "pad live" line when it first does.
    [[nodiscard]] virtual bool PadLive() const noexcept = 0;
    // After every refresh; `frameClosed`: its view closed a new frame;
    // `view`: its game's state after it (the runner's read).
    virtual void AfterRefresh(NativeHeadlessInstance& instance, bool frameClosed,
                              const NativeHeadlessGuestView& view) = 0;
};

class AsyncLineWriter;

// The probe's host thread (oot3d_splitscreen_probe_runner.cpp, game only):
// boots the instance there, runs it until the minutes are over, it stops,
// RequestStop or the runner's destruction (which joins it), and writes its
// lines to `log` (logs/splitscreen_probe.txt, the session's: it outlives the
// runner). `join`: player 2's join this run (1 for the first; the drop-in
// panel boots one instance per join): each join's view numbers its
// completions from its own base. `client` may be null (headless, scripted
// input). `playerOneSaves`: P1's save folder; copy mode uses the immutable
// SavedJoin captured after draining already-posted P1 writes. Copy/validation
// failure stops this join, never switches to P2's own files. `viewOptions`:
// P1's capture and plan choices. Only the game thread starts the runner.
class SplitScreenProbeRunner {
  public:
    SplitScreenProbeRunner(SplitScreenProbeOptions options, NativeHeadlessInstanceConfig instance,
                           AsyncLineWriter& log, uint32_t join, SplitScreenProbeClient* client,
                           std::filesystem::path playerOneSaves, const NativeGuestPicaViewOptions& viewOptions);
    ~SplitScreenProbeRunner();
    SplitScreenProbeRunner(const SplitScreenProbeRunner&) = delete;
    SplitScreenProbeRunner& operator=(const SplitScreenProbeRunner&) = delete;

    // mode=view: the instance's GPU work for the session's renderer (alive
    // as long as the runner); null when headless.
    [[nodiscard]] NativeGuestPicaView* View() noexcept { return mView.get(); }
    // Any thread: the instance stops after its current refresh (its thread
    // writes its end line, closes the instance and its save writer, and
    // ends; the destructor then joins at once).
    void RequestStop() noexcept { mStop.store(true, std::memory_order_release); }
    // Any thread: while paused (split screen's settings menu) it runs no
    // refresh, and after it goes on from the current time (no catch-up).
    void SetPaused(bool paused) noexcept { mPaused.store(paused, std::memory_order_release); }
    // Its thread is over (stopped, out of minutes or failed to boot): the
    // client is no longer called and the instance is gone.
    [[nodiscard]] bool Finished() const noexcept { return mFinished.load(std::memory_order_acquire); }
    // Its displayable scene is ready. Active-save joins wait for gameplay so
    // the joining cover hides the automatically driven title and file menu.
    [[nodiscard]] bool InScene() const noexcept { return mInScene.load(std::memory_order_acquire); }

  private:
    void Run();

    SplitScreenProbeOptions mOptions;
    uint32_t mJoin;
    // Before the thread: the instance it runs draws through it.
    std::unique_ptr<NativeGuestPicaView> mView;
    NativeHeadlessInstanceConfig mInstanceConfig;
    AsyncLineWriter& mLog;
    SplitScreenProbeClient* mClient;
    std::filesystem::path mPlayerOneSaves;
    std::atomic<bool> mStop{false};
    std::atomic<bool> mFinished{false};
    std::atomic<bool> mPaused{false};
    std::atomic<bool> mInScene{false};
    std::thread mThread;
};

} // namespace Oot3dNativeGame
