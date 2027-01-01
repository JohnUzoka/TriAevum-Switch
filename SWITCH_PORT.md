> Português (Brasil): [SWITCH_PORT.pt-BR.md](SWITCH_PORT.pt-BR.md)

# Ocarina of Time 3D on Nintendo Switch — port notes

This repository is a **fork** of [TriAevum / Echoes of Time](https://github.com/coccofresco/TriAevum),
by **coccofresco**: the native AOT recompilation of *The Legend of Zelda: Ocarina of Time 3D*. All of
the recompilation, runtime, renderer and tooling work belongs to the original project and to the projects
it credits (see [README.md](README.md) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)).
Here are the changes made so the **Switch homebrew** (`.nro`) runs and is playable on a
real console, on the `switch-port` branch.

> **Reusable guide:** the recipe for porting other 3DS games with the same techniques (pipeline,
> native replacements, generator optimizations, runtime, measurement and checklist) is in
> [docs/PORTING_GUIDE_3DS_SWITCH.md](docs/PORTING_GUIDE_3DS_SWITCH.md).

> **No ROM, game code, C++ generated from the game, or asset is distributed here.**
> You need your own decrypted dump of the cartridge. License: GPL-3.0, like the original.

## Status (2026-10-16)

- Runs on the console (Erista, Atmosphère, launched from Sphaira in title mode), tested for hours.
- Correct game speed; 30 FPS in light scenes; heavy scenes still CPU-bound
  (the translated logic costs ~25–30 ms per step at 1785 MHz). CPU work in progress.
- Recommended in sys-clk: CPU 1785 MHz and memory 1600 MHz.

## Navi wings report in 0.2.10 (2026-12-04; unresolved)

- **Evidence:** all 151 decoded frames of `2026120412462601.mp4` were inspected. The scene is
  the Deku Tree boss room beside the blue exit warp; the close wings have bright segmented
  feather-like strips. At 23 s in `2026120320032200-C6B0FC078008A5EE27F5C921D850E88D.mp4`,
  Lon Lon Ranch has a long pale streak from beside Link's head across the path. Its ownership
  is not established by the compressed clip; do not count it as grass geometry or as a
  confirmed Navi draw. The recording's 30 Hz is not a measurement of game FPS.
- **Release scope:** `386f9737` (0.2.9) to `c52dab3b` (released 0.2.10) changes Fine grass
  and the HD HUD, not the native PICA draw, texture decoder or temporal interpolation.
  The HD B change keeps a host `UiPrimitive` with owner `0x005D4A8C`, quad 35 and role
  `TouchControl` (`IsSariaSwordCopy`); it does not select a world draw by quad count.
  The removed guest sword mesh borrowed the HUD's material/sampler, not an actor's.
  This delta alone does not establish when the wing defect began.
- **Canonical asset facts:** locally extracted EUR `zelda_keep.zar` contains
  `elf/model/elf_fly_mdl_info.cmb` and `elf/Anim/elf_fly_soft_anim_tbl_info.csab`.
  Its wings are four rigid quads attached to bones 4, 8, 12 and 16 of a 17-bone skeleton.
  `acto_navi_feath` is a 32x64 L8 texture, not an alpha-mask texture; the material has
  linear/repeat sampling, additive RGB `SRC_ALPHA + ONE`, depth test `LESS`, depth writes
  off and alpha test off. Forcing an alpha cutoff, ordinary alpha blending or depth writes
  would change this intentional native material rather than prove a correction.
- **Renderer tracing:** after `DrawGrass`, `RecordPicaDraw` binds both native shader stages,
  vertex/fragment uniform blocks, texture handles, every vertex attribute/buffer, blend,
  color/depth/stencil state and raster/viewport/scissor state. No skipped cached rebind or
  release-specific HUD selection of these wing quads was established. The canonical
  `EnElf_Draw` entry is `0x001D6EC4`. Binary tracing now works on the retained
  `canonical-eur-analysis.elf`: the callback supplies actor offset `0x920` times
  255 (narrowed to signed 16 bits) to `SkelAnime_DrawWithTevOverride` at `0x00341D5C`.
  That helper normalizes the opacity by 1/255, enables TEV constant override slot 4,
  writes its color, then calls `SkelAnime_DrawOpa`. This establishes native opacity
  handling, not the affected draw's TEV/fog/palette or replacement image. It does
  not justify converting the L8 feather into an alpha-mask texture or claiming a fix.
  The earlier PyGhidra prerequisite failure no longer blocks this targeted trace.
- **Minimal tester evidence:** provide the affected install's `logs/` zipped (especially
  `oot3d_native_game.log`, `deko3d.txt`, `perf.txt` and `deko3d_shaders/`), its `config/`
  files and texture pack name/version/source. L3+R3 > Save states > **Save state + settings**
  can retain this game moment in a new `savestates/` file without using the game's Save.
  Current savestates deliberately do not retain the presented previous/latest visual frames.
  At the same camera, turn **HD textures (texture pack)** off in Video; then restore it and
  try **FPS: 30**. The first narrows replacement-image involvement; the second removes the
  in-between samples but also changes dynamic resolution and grass reach, so neither is a
  root-cause proof. Restore the player's settings afterwards. Grass **Off** requires a
  close/reopen; **Fine/Default** style changes live. No console check was run here.
- **Deeper capture:** the existing `--pica-semantic-trace <path.jsonl>` launch option records
  native draw actor identity, shader sources, texture hashes/formats/samplers, geometry
  samples and output-merger registers. It is not a config-file switch. On Switch, any custom
  launch arguments replace the automatic argument list, so adding that option alone is not
  a valid diagnostic launch. Retain the normal manifest/resource/UI/control/timing arguments
  and append it only in a separately prepared diagnostic launch. The trace omits complete
  vertex/index/texture bytes and generated in-between draw uniforms. If those are required,
  a temporary one-shot gate can use the existing `EncodeOot3dPicaVisualReplayState` serializer
  on the renderer's previous/latest frames after draining: one flagged copy/write, not
  continuous logging or a new hook. This was not implemented; it would intentionally hitch
  once, with memory/I/O proportional to those two frames. No speculative runtime correction
  or fabricated regression was made.
- **Targeted private console session (12/05):** enabled the existing developer tools in
  `0.2.11-warp.1`, without changing the normal NRO. The warp catalog's Ranch entrance
  `0x0157` reached `0x63:spot20`; Gohma entrance `0x040F` reached `0x11:ydan_boss`.
  Captured Fine grass near the Ranch entrance and walked/turned there. No long pale
  streak was reproduced in those samples; the Malon/Epona camera from the report was
  not matched. In Gohma's room, reached the blue exit warp and captured gameplay near
  it, but Navi's reported close-up wing pose was not obtained. These observations do
  not resolve the wing corruption or prove the Ranch streak fixed. Evidence is in
  `~/oot3d-work/warp-check/evidence/`. Never use the paused developer menu's FPS as
  gameplay evidence. Warp settings live beside the launch configuration, at the
  install root (`developer-tools.json`), not in `config/`. Remember save location was
  temporarily disabled to avoid a competing file-load warp during the diagnostic boot.

## Remaining legacy-60 Field drops: measured workload (2026-12-05)

- This investigation is complete for the retained Field captures; it is not a fix
  for all remaining frame drops or proof of a release regression. At stock
  1020/307/1331 MHz, `regression-evidence/fine-stationary-perf.txt:9` records
  46.07 presents/s but 28.87 new pictures/s: 94 native steps, no drawn in-between
  pictures, and 57 dropped samples. The estimated full pair is 36.693 ms and the
  reduced pair is 37.581 ms, both above the 33.333-ms legacy-60 pair budget.
- `warp-check/evidence/ab10-perf.txt:120-127` records a settled 29.96-picture/s
  interval with 150 steps and no in-between samples. Guest-thread execution is
  27.48 ms/host frame, versus 17.34 ms GPU busy time and 0.00125 ms CPU fence wait;
  actor updates remain active. Substantial guest/game work is measured, not a
  GPU-fence stall or 150 governor-dropped in-between pictures.
- A later interval (`ab10-perf.txt:176`) has a 32.849-ms estimated reduced pair.
  That fits the 33.333-ms sustain threshold but not the 97% recovery threshold
  (32.333 ms). A dropped level there is consistent with documented hysteresis,
  not proof of failed recovery. `est_step_ms` is learned tagged GPU/render CPU
  work, not guest CPU time; `level` is an end-of-window state, not a frame count.
- The performance-clock adaptive captures use a different workload/configuration.
  `open-field-perf.txt` even has zero actor updates. Neither establishes that
  stock legacy gameplay should sustain 60, nor ranks releases or interfaces.
  Old captures lack completed `ui_render_ms`; `ui_submit` includes build and
  preparation, and GPU tail time is not UI-only. A release/interface comparison
  still requires the same active gameplay viewpoint, effective settings and clocks,
  complete version-owned bundles, and settled intervals without menus/loading.
- Evidence paths above are relative to `~/oot3d-work/`; budget/counter semantics
  are in `oot3d_native_interpolation_pacing.h`, `oot3d_native_rate_pacing.h`, and
  `oot3d_native_a32_window_frame.cpp`. No new runtime pacing defect is established.




## Kokiri stock-clock release comparison (2026-12-05)

- Published 0.2.6, 0.2.8, 0.2.9 and 0.2.10 were each installed with their own
  NRO, both shader packs and resources, with every upload hash-verified.
  The same retained Kokiri state (`state-2026-12-05_12-08-16.oot3dsav`, SHA-256
  `093fef3e76dbf67ced9269a2851f38dcd5e5abb87f7dfcea3027201f2b71bf6f`) was loaded
  without settings. Native player position is (-546.308, 67.987, 57.581), scene
  `0x55:spot04`, room 0. The shared conditions were Single Screen, Default grass,
  legacy 60 and actual 1020/307/1331 MHz clocks. The shared interface fields were
  retained; only the newer `free_camera_zoom_percent` key was omitted for 0.2.6's
  strict parser, after preserving the original JSON for restoration.
- Each row selects the final four active-gameplay 150-host-frame windows, excluding
  menu/loading intervals. Times are per host frame; `ui_submit` includes UI build,
  preparation and queue work, not completed UI rendering.

| Release | New pictures/s | Full / reduced / dropped in-between pictures | Guest ms | UI submit ms |
|---|---:|---:|---:|---:|
| 0.2.6 | 60.01 | 1 / 299 / 0 | 12.66 | 0.681 |
| 0.2.8 | 59.99 | 1 / 299 / 0 | 12.63 | 0.711 |
| 0.2.9 | 60.00 | 1 / 299 / 0 | 12.55 | 0.715 |
| 0.2.10 | 59.98 | 2 / 298 / 0 | 12.56 | 0.738 |

- Every row also contains 300 native steps. Presentation FPS was likewise about
  60. These are mostly reduced in-between pictures, not full-quality interpolated
  60. This stationary view does not establish a release FPS regression or a
  causal millisecond improvement from the small timing differences.
- Evidence: `~/oot3d-work/warp-check/evidence/kokiri-final{06,08,09,10}-single.jpg`
  and matching `-perf.txt` files. Different-view, startup and paused-menu captures
  from the earlier attempts are not used in this comparison.
- The exact-view SariaUI comparison is not complete. The retained Saria-compatible
  state (`11-59-24`) is actually Hyrule Field (`0x51`); the Kokiri state's RomFS
  service view is rejected under SariaUI. Neither bypassing that check nor counting
  title-screen/other-scene FPS is valid. A Saria-compatible Kokiri state with matching
  position/camera is required before assigning this view's cost to the interface.
- Console cleanup completed: original NRO (`8f331723...`), shader/resource assets,
  settings including the original interface JSON and empty `fps60` marker, imgui.ini
  and savestate preferences restored/hash-verified; all three saves verified unchanged.
  Temporary state folder archived locally and removed from SD, app closed, input
  cleared without detach/pairing, console lock released.

## Same-point interface cost attribution (2026-12-07)

The retained `warp-check/evidence/ui-point-{saria,single}-gameplay-perf.txt` captures use the
same native Kokiri warp point and stock clocks. Means below use each capture's final four
150-host-frame windows; times are milliseconds per host frame unless stated otherwise.

| Metric | SariaUI | Single Screen |
|---|---:|---:|
| Host presentations/s | 43.49 | 60.00 |
| Guest refreshes/s | 59.56 | 60.00 |
| Guest CPU ms per guest refresh | 13.569 | 12.608 |
| Host UI build | 1.056 | 0.344 |
| Host UI texture preparation | 0.680 | 0.325 |
| Host UI submission, including build/preparation/queue | 1.777 | 0.680 |
| Completed host UI rendering | 0.200 | 0.110 |
| Host UI backend calls/frame | 21 | 8 |

Guest CPU per refresh is `guest_ms * fps / guest_fps`; comparing unnormalized guest ms per
presentation would conflate execution cost with the different refresh/presentation ratios.
The extra measured host-overlay work is primarily build/preparation, not completed rendering
or kernel-lock contention (`ui_lock_waits=0` in these windows). Guest-drawn SariaUI bubbles and
world work are outside `ui_render_ms`; this is not attribution of the entire FPS difference.
Consecutive quad batching and texture-key/resolve deduplication are already implemented; this
comparison is not a before/after speedup measurement. Further shortcuts need a narrower
build/preparation profile rather than assuming all SariaUI work is redundant.

## Retained hard-hang and wall-impact evidence (2026-12-07)

- The HOME/screenshot failure remains unresolved. `warp-check/evidence/freeze-game-final.log`
  stops at 00:31:22.304, but `freeze-splitscreen_probe.txt` retains P2 refreshes through
  `t=524.6`, then a normal runner end and instance closure in 13.5 ms. [INFERENCE, aligning
  the shared join clock with runner elapsed time] P2 continued roughly 16 seconds beyond
  the game-log cutoff. That cutoff is not proof that every thread stopped then, and does
  not contradict the user's observed HOME failure.
- The tail of `freeze-stalls.txt` IS the hang session (base `0xd8b3f2000`, uptimes to
  `1,061,620 ms` = the full ~17-minute run to 00:31:3x): game-thread stalls at `frame_end`
  reaching `4,565 ms` with the fp chain entering `binderTransactParcel` (libnx nvdisp),
  concurrent 740/342 ms render-thread stalls at `render_command`, and one sample whose
  chain alternates two SavestateLibrary offsets. Offsets were resolved against the retained
  0.3.0-test.3 ELF, whose `.text` differs from the hung session's (test.2 join-fix `34ef9e3a`);
  that build's ELF was not retained, so symbol attribution is [INFERENCE]. The structure
  (both game and render blocked inside display/GPU binder transactions) matches the final
  perf window's `acquire_wait_ms=23.5` and is the prime suspect: a display-server wedge,
  not a lock owner/waiter chain in our code. The hung build still contained the old broken
  shared-enemy transfer (copied hits replaced it only afterward, in test.3), and the settled
  `ambiguous=1` warning fired ~43/s for the five minutes before death; neither has a logged
  exception at death, and the stall shape is a blocked binder wait, not an enemy throw.
  Exact attribution needs the hung build's ELF (rebuild `34ef9e3a` keeps only a stamp delta).
- The last completed performance window records GPU busy time separately from acquire wait;
  the combined `gpu_ms` is not GPU execution. Existing logs establish heavy guest/CPU work,
  not a terminal GPU fault or a lock owner/waiter chain. Rate-limiting rejected block messages
  reduces logging work but does not diagnose the hard hang.
- Both normal finish and exception teardown stop the watchdog before destroying the split
  probe and rendering. The missing final watchdog report therefore cannot exclude a teardown
  failure; the retained data does not establish one either. Attribution needs a contemporaneous
  game/render/logger/watchdog PC and wait-ownership capture, including teardown state, that
  remains retrievable if SD logging fails.
- Historical sword-wall slowdown windows show guest/frontend pressure, but contain no
  timestamped impact markers. The native wall-impact hook is `0x002BA158`; an event-correlated
  profile is needed to distinguish impact collision/effects/audio from concurrent guest work.
  Join warm-up measurements and the successful copied-hit test do not answer that question.
  A 2026-12-08 console attempt under the reported conditions (room 3 plus HD pack) could not
  run: the console was unreachable (no route to host).
- Extended-diagnostic launches (`--extended-diagnostics`, retaining the normal launch arguments)
  now capture native melee-wall events at `0x002BA158` for each instance independently of the
  rumble setting. The existing rumble log stops after 64 requests and retains only the last
  request per host frame; it cannot reliably mark repeated impacts.
  `wall impacts:` lines carry player number, P1 guest-refresh count at drain time, impact count,
  and first/last monotonic-clock microseconds. The hook records fixed-size counters/timestamps
  under the existing mixer mutex; the host drains them after rendering, with no hook-side
  allocation or file I/O. Multiple impacts between drains remain counted, but only their
  first/last times survive; the refresh label is not a GPU frame ID or P2 refresh count.
  Capture logs can perturb host timing and should be compared with diagnostics-off runs.
  `oot3d_splitscreen_probe_tests::TestWallImpactDiagnostics` covers capture with vibration off,
  more than 64 impacts, per-instance isolation, rejected actors/code, and preserved vibration.
  The focused host test passes, as do Switch-toolchain syntax checks of window setup/frame.
  No new Switch executable or console capture has yet verified these lines.
- Once the console was available, the unchanged installed NRO was hash-matched to retained
  `0.3.0-test.4` (`2fa1ac8b...`), not the public 0.3.0 package. With the HD pack on, P1 idle
  in Deku room 0 and P2 hitting solid scenery outside (scene `0x55`), a controlled run used
  30 seconds idle, 30 seconds of rapid B taps, then 30 seconds idle. There were 121 attack
  taps and 24 logged `melee wall` contacts during the attack interval. Five complete
  150-host-frame windows per interval, excluding the boundary window, averaged
  29.9999/30.0001/30.0004 presentations per second and 10.7609/10.7902/10.7631 ms GPU busy.
  Clocks stayed 1224/461/1600 MHz. This did not reproduce a sustained slowdown; it does not
  rule out a P1-only or room-specific problem, nor quantify input latency. The new diagnostic
  code above was not installed. Evidence: `warp-check/live-20261208/wall-test/`, including
  `intervals.json`, raw performance snapshots, logged contacts, and `summary.json`.
  System Close returned to HOME; all 75 captured save/config/preference files were byte-identical.

### Ground/water flicker reports (updated 2026-12-08; unresolved)

- The older five `water-blinking-*.jpg` stills did not isolate the reported temporal event.
  Similar average pixel values do not exclude localized flicker, and the game log does not
  contain the per-frame texture-decode telemetry needed to exclude texture involvement.
  Do not describe the surface as proven stable from those stills or equate it with the older
  0.2.5 effect-quad/ripple report.
- The user supplied two Album recordings, preserved read-only with session logs/settings in
  `warp-check/live-20261208/`: `2026120803504500-...mp4` (874 frames) and
  `2026120803513400-...mp4` (891 frames). The console's installed test.4 NRO was unchanged.
  Captured settings: legacy 60 FPS, Fine grass, HD pack on at cap 2x, Native lighting.
- Ground recording: all frames were inspected. A large brown foreground shape briefly
  occludes the lower view at frame 673, PTS 22.866356 s, between frames 672/674
  (22.833011/22.899700 s). Its soft silhouette suggests a close object, but the actor and
  cause are unproven. Moving ground/grass shows fine-detail changes; no conclusive ground-only
  geometry, replacement-texture, or lighting failure was isolated. Evidence and full PTS map:
  `ground-analysis/`, especially `occluder-f672-f673-f674.png`.
  The user subsequently identified this brown flash as the likely reported symptom after
  landing in the water/onto the ground, while noting that faster flashes may be absent from
  the video. Full-frame inspection of 672/673/674 confirms foreground coverage over both
  floor and part of the nearby plant for one captured frame, not an isolated floor-texture
  change. A small leaf-like object is also visible near the right edge in nearby frames;
  its identity and relationship to the large flash are not established. No native draw or
  effect-batch identity has been captured, so a particle-interpolation code change would
  be speculative. The 30 FPS recording cannot exclude additional events between its frames.
- Water recording: sharp polygon-like contrast boundaries remain anchored relative to the
  shoreline while fine surface patterns animate (frames 0/30/60, 74-76, 600/607/614).
  These are visible spatial shading discontinuities, not a proven whole-pool or ripple-ring
  disappearance. Actual mesh topology and renderer cause are not established. Evidence:
  `water-analysis/water-seam-time-separated.png` and the shoreline comparison strips.
  Both Album recordings sample at about 30 FPS while gameplay reports about 60 FPS; missing
  alternation between recorded frames cannot be excluded. These observations do not resolve
  the user's reported flicker or justify a speculative rendering change.




## Private 0.3.0-rc.1 qualification (2026-12-07)

- Local artifacts: `~/oot3d-work/release-candidate/0.3.0-rc.1/`, with matching NRO/ELF,
  shader/resources, build provenance and `console-verification.json`. The normal-root NRO is
  SHA-256 `488574b9e29f746fc817774395802f9c609967d60a9fd650ee5b3d6a84c8137a`.
  Only CMake version and developer capability changed from test.4; developer tools are OFF.
  The existing whole-AOT archive/closure was retained. This is build 0, not public OTA metadata;
  nothing was published and the normal console install was not replaced.
- The console ran an isolated derivative in `/switch/ootrc01`: all 125 root-literal changes were
  confined to `.rodata`, executable text and unrelated bytes were identical to the candidate.
  Its manifest read the existing game data, while save/config/cache writes stayed private.
  Cold boot, copied file 3 and active-save P2 joining reached gameplay. Two actual P2 slingshot
  hits on scene 0/room 0, row 13 reached idle P1 as native HP `2 -> 1 -> 0`.
- HOME responded with both guests active; system Close returned to HOME. That system-close run
  did not leave a native runner shutdown receipt, so it is not proof of graceful worker teardown.
  The earlier test.4 session separately exited through its own menu and recorded P2 closure in
  1.4 ms. Neither observation establishes the old hard hang's root cause or proves it fixed.
- A controlled RC input window was recorded at 1224/461/1600 MHz, split lock30 on, without a
  world HD pack. Means use complete interior 150-frame windows:

  | Phase | Host FPS | Guest CPU ms/host frame |
  |---|---:|---:|
  | Idle before | 30.000 | 25.25 |
  | Repeated attack requests | 29.999 | 25.02 |
  | Idle after | 30.000 | 24.94 |

  An initial native wall-contact spark was observed; 22 attack requests were timestamped, but
  subsequent impact callbacks were not counted. Automatic camera/recoil changed the view.
  These windows do not reproduce the historical lag or clear its room-3/HD-texture conditions.
- All 23 real save/backup files, 49 config payloads and four root preferences were verified
  byte-identical after restoration. Sphaira config/playlog were restored byte-for-byte, all 74
  owned test entries were removed, input was cleared, and the console was left at HOME with no
  title running and the lock released. No controller pairing/detach or new title installation.
  Evidence: `~/oot3d-work/warp-check/unattended-20261207-135605/` and `evidence/unattended-rc-*`.
- Still unverified: physical P2 gyro/rumble, tester-dependent visual reports, the old hard hang,
  and final public-release metadata/source qualification. Do not describe those as fixed.

## Released: 0.3.0, build 64 (2026-12-07)

Published as the latest stable (PR #29, merge `fe0b280d`; the NRO rebuilt from that commit with
dev tools OFF: `143,996,479` bytes, whole-AOT closure of `1f02fdf9`; shader packs regenerated in
the release build: 3,082 shaders, 0 failures). The rc.1 console checks qualified that candidate,
not the released executable: the release rebuild changed AOT optimization settings and code
size. OTA offers it to 0.2.10 (build 63). Open after release: the old hard hang,
physical P2 gyro/rumble reports, issue #28 (Forest Temple face artifact, Fire Temple texture
loss; likely an oversized raw pack - needs the reporter's logs/settings), and re-verifying the
shrink script on Henriko's 6.0 pack (6.0 keeps the 5.0a layout, so the 2x/3x shrink should work;
the shipped instructions and textures-switch copy are still 5.0a).

## 0.3.0 release performance regression (2026-12-08)

- The user reports a significant slowdown after updating from test.4. The installed release
  hash matches the published NRO (`3688905e...`). This report is the reproduction; the current
  captured Hyrule Field window records 21.39 host FPS / 42.79 guest refreshes per second and
  43.68 ms guest execution per presentation at stock 1020/307/1331 MHz.
- Test.4's ELF `.text` is 111,569,424 bytes; the released ELF's is 132,026,000 bytes. Generated
  guest function symbol sizes grow by 20,641,176 bytes, while other text symbols shrink by
  123,352 bytes. The release wrapper omitted the tested `--sparse-block-entries` and
  `--fold-vfp-literals` generator flags and reset GCC PGO from `use` to `none`.
  Release-generated source contains 169,956 block-entry callbacks versus 827 gated callbacks
  in the test.4-associated source. Native VFP, lean stack and lean statistics were retained.
  The generator source is unchanged; the new generator tree key reflects census/manifests.
- The renderer's Dec 2 versus Dec 6 log date is not a source rollback: inspected renderer
  code/constant sections match apart from the timestamp string; grass renderer sections match.
  The settings snapshots differ independently: earlier `grass` absent / `grass_style=fine`
  means grass Off, while the regression snapshot has `grass=draw` / default style. The updater
  does not install configuration files. Neither the date nor settings explains away the AOT
  build regression; their individual performance contributions are not yet quantified.
- `workshop-OOT/scripts/build-fork.sh` now defaults to both tested generator flags.
  `release-fork.sh` requires explicit PGO use and audits the configured generation before
  packaging. Four existing sparse-entry/VFP-folding tests pass; guard probes reject non-PGO
  and dense-entry release configurations. The corrected candidate restores the matching
  retained `profile2` PGO configuration and verified generator alias `432c798dde`.
  The PGO cache's sibling program had become stale; it was restored from the retained
  copied-hit program whose SHA matches the generated C++ manifest before regeneration.
- A matched executable comparison now uses file 1 at the Hyrule Field entrance, no camera
  movement, the current grass/texture settings unchanged, and stock 1020/307/1331 MHz.
  The last four complete 150-host-frame windows give release/test.4 presentation rates
  22.3043/59.9998 FPS, guest CPU per refresh 21.0413/11.8195 ms, and GPU busy
  9.4126/10.0503 ms. Guest CPU is normalized per window as `guest * fps / guest_fps`.
  This supports an executable/AOT regression rather than attributing it to grass being enabled.
  Both runs loaded the same save and retained the same settings; the corrected candidate must
  still be checked independently. Raw windows and result: `regression-030/matched/`.
- The corrected `0.3.1-rc.2` candidate was built and console-qualified at that same viewpoint:
  59.9835 host/guest FPS, 11.8154 ms guest CPU per refresh, and 9.8216 ms GPU busy, with settings
  and clocks unchanged. Its NRO is 122,869,311 bytes (`704933c1...`); all 12,672 translated
  function-symbol sizes match test.4, totaling 94,437,392 bytes. Four existing sparse-entry/VFP
  tests and the configured release-optimization audit pass. This restores the tested profile;
  it does not separately quantify PGO, sparse entry checks and VFP folding.
  System Close returned to HOME; all 77 captured save/settings/preference files were unchanged.
- Final `0.3.1` / build 65 retained that profile: only the build-version object recompiled
  before relinking, with zero-residual AOT audit passing. The installed final NRO is
  122,869,311 bytes (`1adc5ef8...`); NACP version and updater build 65 were observed.
  Final gameplay at the same Hyrule Field viewpoint averaged 60.0046 FPS and 11.7116 ms
  guest CPU per refresh at stock clocks. System Close reached HOME; all 77 captured
  save/settings/preference files were byte-identical. No public release had been published at qualification time.
  Final NRO/ELF/provenance: `~/oot3d-work/release-regression/0.3.1/`; matched measurements and
  preservation results: `warp-check/regression-030/`. Do not repeat the earlier claim that
  release and rc.1 differ only by their build stamp.

  The verified profile build used `PGO=use`, `PGO_PROFILE=~/workshop-OOT/pgo/profile2`,
  `AOT_GENERATOR=432c798dde`, `AOT_GEN_FLAGS='--sparse-block-entries --fold-vfp-literals'`,
  and developer tools OFF. The generator alias is justified by byte-identical generated C++
  and matching code/program/selection hashes; it must not be reused blindly after generator
  or program changes. Final version/build metadata are `0.3.1` / `65`.

## Play-session fixes and investigations (2026-12-10)

Evidence pulled read-only from the Switch Lite to `~/oot3d-work/warp-check/session-20261209/`
(logs, config, Album clips) and verified on console in a data-isolated root (`/switch/ootv210`,
120 `.rodata` root literals, executable `.text` identical to the normal-root NRO `0ea47c2cb049...`;
evidence `~/oot3d-work/build-verify-20261210/`). Normal install NRO (`1adc5ef8`, 0.3.1 build 65)
was left untouched; all 55 snapshotted real save, backup, config, and preference files verified
byte-identical after cleanup.

### Fixed and verified

- **Ocarina shoulder hints showing `L`/`R` instead of `ZL`/`ZR`**: `gfx_deko3d_pica_resources.cpp`
  and `message_button_glyphs.h` now identify the localized 512x256 ETC1A4 `menu_okarina_parts00`
  atlas (`IsOcarinaPartsAtlas`, transparent separator rows `y=159` and `y=175`) and rewrite cells
  `(208,160)` and `(224,160)` to `ZL`/`ZR` on both native and HD pack paths. Console-verified on
  Song of Time (`41-song-of-time-zl-zr.jpg`: `Y`, `ZL`, `ZR` rendered on the staff).
- **Water Temple D-pad boots refusal / faded boots icon while holding Hookshot**:
  `oot3d_top_screen_gameplay_action_consumer.cpp` gated `Equipment.Eligible` on `heldActor == 0`,
  which rejected D-pad boots whenever Link had the Hookshot/Longshot armed (`Arms_Hook`,
  `heldItemAction` 16/17). Allowed `heldActor != 0` for `heldItemAction == 16 || 17`.
  Console-verified at Lake Hylia (`46-lake-hookshot-armed.jpg` / `47-lake-hookshot-boots-toggled.jpg`:
  boots icon stays active while Hookshot is armed).
- **SariaUI ocarina overlay overlapping dialogue-owned ocarina menus**:
  `SariaSongs::State` in `oot3d_saria_songs.h` now stands down during dialogue-owned ocarina
  actions (`play + 0x2B80` in `2..27`, `40`, `42..45`, matching `ReadTopScreenOcarinaUiActive`).
  Covered by `TestDialogueOcarinaStanddown` in `oot3d_saria_songs_tests`; not yet exercised in a
  live NPC song-teaching cutscene on console.
- **Fine grass flicker at Lon Lon Ranch**: `grass_draw_memo.cpp`, `grass_async_placement_builder.cpp`,
  `grass_switch_profile.cpp`, and `gfx_deko3d_grass.cpp` stabilize placement/cull handoff and
  instance memoization for Fine style (`oot3d_grass_switch_tests` 0 failures; Lake Hylia grass
  observed steady at 60 FPS in `46-lake-hookshot-armed.jpg`, Lon Lon Ranch Fine-grass clip not yet
  re-recorded).
- **PICA submission allocation / geometry front-cache overhead**:
  `oot3d_native_pica_submission.{h,cpp}` raises `kGeometryFrontSlots` to 4096 (heap-allocated in
  `std::vector` to stay off Switch's 1 MiB main thread stack after an initial `std::array` boot
  overflow in `Setup()`), skips redundant LRU relinks when already newest, and reserves the exact
  active loader + enabled texture count per draw. Lake Hylia isolated run held 60.00 FPS
  (`guest=13.18 ms`, `gpu_busy=13.22 ms`, `oot3d_native_pica_submission_tests` ok).

### Investigated — no speculative fix applied

- **Area-entry HD texture pop-in**: the user confirmed that the native-to-HD swap itself is
  the reported glitch, not corruption. Describing it as normal did not address the report.
  See the measured first-draw loading changes below.
- **Link mouth texture**: matching static combiners and decodable textures did not rule out
  the reported artifact. Animated textures, geometry and V3's out-of-range UVs differ;
  targeted comparisons and the still-unresolved reproduction are recorded below.
- **Persistent water flicker**: Lake Hylia / Water Temple recordings remain unresolved (30 FPS
  Album capture cannot rule out 60 FPS frame alternation; no speculative PICA/interpolation change).
- **Area slowdowns (Fishing Pond / Zora's Domain)**: the original exact audio budget-exit
  diagnosis was not established by the profile. Native audio and translated interior blocks
  both ran, but the profile did not record the exhaustion PC. The sparse-budget contract
  correction and targeted console measurements below supersede that diagnosis.

## HD entry loading, mouth isolation and audio scheduling (2026-12-10)

Evidence: `~/oot3d-work/entry-mouth-perf-20261210/verification.json`, raw logs, matching
`baseline.{nro,elf}` / `candidate.{nro,elf}`, and `preservation.json`. Screenshots are in
`~/oot3d-work/build-verify-20261210/` with `baseline-`, `candidate-` and `mouth-` prefixes.
This is a private development build, not a public release or a replacement of the installed NRO.

### HD entry pop-in

- `PicaResources::TextureHandle` waits for a pending world replacement before its first draw,
  including cached pending natives. Waits share the existing `config/texture_pack_hold` budget:
  default 1000 ms per entry, maximum 2500 ms, disabled by `0`/`off`, and only in the first 60
  frames. Time spent waiting is still excluded from the pacing governor's work estimate.
- `NoteRoom` / `EntrySerial` reopen that bounded window at primary-player room changes without
  discarding scene preloads or invalidating scene jobs. Player-two unlisted draws do not wait.
  Live HD settings changes still do not acquire a loading hold.
- Entry world uploads have a bounded 64 MiB allowance instead of the gameplay 16 MiB allowance;
  ordinary gameplay and menu uploads keep the existing policy. This is not an unlimited upload
  or a guarantee against pop-in after the time/window/memory budget is exhausted.
- The new test root `/switch/ootv211` explicitly pointed its HD pack at the real texture folder
  and copied the actual Better Link v3 mod. Startup confirmed `romfs_mods=active:6` and the pack
  logs confirmed HD loads. The earlier `/switch/ootv210` qualification lacked those assets and
  was not proof of HD-pack or Better Link behavior.
- Same copied file 2, original scene-list snapshot, Forest Temple entrance (scene 3): baseline
  first draws were `ready=0 native=16`, with 16 start swaps. Candidate was `ready=16`, with
  zero start swaps. Hold time increased from 189 to 337 ms. A later camera sweep still caused
  one late native-to-HD swap in both runs; complete elimination is not claimed. Title-scene
  native-first draws also fell from 21 to zero.
- Three focused texture-runtime tests pass, including room changes retaining decoded images
  for unseen rooms and unchanged-room notifications not reopening the entry window.

### Mouth artifact: unresolved, no appearance workaround shipped

- Retained Water Temple close-ups show the reported black mouth rectangle. New private-root
  near-wall/idle/attack views did not reproduce that rectangle, with original V3 and HD both
  on and off. These are negative reproductions, not evidence that the original report is fixed.
- V3's adult mouth has 22 vertices with V in `1.03119..1.96867`; Vanilla+'s is inside `0..1`.
  Both require REPEAT. Inspected native/HD sampler and shader paths retain that wrapping.
  V3's animated `m00` differs from its static mouth; matching static combiners did not rule out
  animated material, geometry or draw-state problems. The other three animated mouth textures
  match Vanilla+ byte-for-byte; the textures themselves contain detail, not a black rectangle.
- A private diagnostic actor changed only 22 signed-16 V coordinates (44 bytes), shifting V by
  `-0.9999544682868873` because exact -1 is not representable at the original UV scale. Its
  near-wall view also did not reproduce the rectangle. It is retained as `v3-mouth-vminus1.zar`
  for diagnosis, was removed from the console, and is not a production mod/fix.
- A useful positive capture must identify actual mouth draw state while the rectangle is
  present. Existing `--pica-semantic-trace` can filter content IDs `0x6b304d4b572f7a03`,
  `0x6eb512251ed0dc77`, `0x0e0cede2d09a267f`, `0x57b22a01a6e3f518`, `0x6b90105b334ba989`.
  Compare sampler, dynamic TEV state, shader and geometry, not only the source texture image.

### Audio optimization and slowdown measurements

- Delay/reverb native kernels previously charged every basic block even in sparse-generated
  builds. Generated override prologues now derive/pass the actual charged-block mask (current
  sparse delay `0x19`, reverb `0x0D`). Validated native continuations at `0x004A0298` and
  `0x004A03A0` resume sample loops after a scheduling exit. No budget widening, refund or
  clamping: short-budget exits retain the translated code's exact intermediate state.
- Current sparse full calls cost 645 / 323 units, not the earlier quoted legacy-native
  1932 / 2247..2887. Both fit a fresh 2048-unit slice. The aggregate profile attributed 14.83%
  of sampled time to listed audio blocks (including profiling overhead), not specifically to
  Fishing Pond or Zora's Domain.
- Differential checks pass for all four full-function/continuation PCs in both full and sparse
  generation: 20,000 randomized trials per PC/mode, plus scheduler-checkpoint regression cases.
  Generator tests pass (3); Switch build passes its zero-residual audit; 758 source guards pass.
  Two obsolete source-layout guards were removed, not re-pinned to new implementation text.
- Console comparison: same private copied adult save, entrance, HD/mod/settings and high clocks
  (1224/460.8/1600 MHz). Means of four complete final performance windows, stationary views:

  | View | Baseline guest ms | Candidate guest ms | Candidate UI build ms |
  |---|---:|---:|---:|
  | Fishing Pond, SariaUI | 11.905 | 11.943 | 0.340 |
  | Zora's Domain, adult | 10.689 | 10.649 | 0.298 |

  Both builds stayed around 60 FPS in these views. This does not demonstrate a meaningful
  idle CPU/FPS gain or resolve the reported worst-case slowdown. Candidate Fishing Pond with
  Single Screen measured 11.947 ms guest / 0.369 ms UI build, also about 60 FPS: no SariaUI
  overhead reproduced at that view. No claim is made about active fishing or another camera.
- Historical pond timings below were originally quoted per host presentation and combined
  neighboring windows. The normalized, frame-matched analysis in the follow-up below supersedes
  those numbers. No speculative GSP/UI change was applied.
- Only private save copies had entrance/scene/checksum changes for native scene loading.
  All 81 backed-up real save/backup/config/preference/launcher files were byte-identical after
  cleanup; no real save was written or rolled back. Private root removed, launcher metadata
  restored, HOME observed, inputs neutral and lock released. The virtual controller was not
  detached, following the shared-console rule.

## Fishing Pond slowdown follow-up (2026-12-10)

- Issue 28 model-mod question posted after reading the reporter's HD-off confirmation:
  https://github.com/JohnUzoka/TriAevum-Switch/issues/28#issuecomment-7592771140 . The reply
  corrects the earlier oversized-pack assumption and does not blame a Link mod for Ingo/ice.
- Historical raw capture: `warp-check/session-20261209/logs/tail-perf.txt:1663-1670`, window
  ending at host frame 256500, is 23.8722 host FPS / 47.7445 guest refreshes/s. Its 35.5527 ms
  guest time is per host presentation: **17.776 ms per guest refresh**, not 35.55 ms per step.
  Normalize host-based times/counts by `fps / guest_fps`. Actor update/draw timers already use
  update steps/draw passes and must not be divided by that ratio again.
- The exact matching SVC/GPU values are 10.650 ms per host / 9.628 ms GPU busy. The previously
  quoted 10.385 / 9.291 pair belongs to host frame 256350, not the worst-FPS window.

  | Historical pond window | Host FPS | Guest ms/refresh | SVC ms/refresh | 0x32 calls/refresh |
  |---|---:|---:|---:|---:|
  | 252450, fast | 59.99 | 11.94 | 2.30 | 6.11 |
  | 256500, slow | 23.87 | 17.78 | 5.33 | 6.11 |

- This is a sustained slowdown: roughly 100 seconds below 30 host FPS, not just entrance
  loading. Main-thread guest execution and host-service time both increase after normalization.
  No syscall-count storm: `0x32` frequency is unchanged; average latency rises 341.4 to 831.6 us.
- Strongest workload correlation: actor draw time rises 1.66 to 3.69 ms/pass, captured draws
  about 111 to 218 per real step, and command-list words about 49k to 97k per real step. Fishing
  instance count stays 17 and actor updates do not increase comparably. The actor category
  label (`Fishing/prop` vs `Fishing/npc`) is the last instance's category, not evidence that
  the player started a minigame or dialogue.
- GPU busy decreases, frame-slot/drain waits are zero, and renderer idle is 22.27 ms/host in
  the worst window. No clock drop or deliberate adaptive-30 lock occurred: clocks remained
  1224/461/1600, legacy mode locked at 60. Missed deadlines lead to two guest refreshes per
  presentation and loss of cheap in-between presentations, amplifying the workload.
- Total `0x32` time includes all IPC services, not just GSP. Matching PICA list execution is
  5.699 ms/host, including 3.224 ms capture, so those must not be added together. Index/vertex
  capture is 2.420 ms, mostly the residual category rather than measured copying or mapping.
  Existing logs do not attribute the remaining IPC time by service/command. A GSP optimization
  would therefore still be speculative.
- Other correlations are not proven causes: grass source observation grows to 4.44..6.24 ms
  despite no grass draws; the asynchronous hitch writer spends much of the window in SD I/O.
  Writer wall time is not a per-frame stall. The aggregate guest profile has no scene/time
  bounds linking it specifically to the pond interval.

### New console experiments and limits

- Evidence: `~/oot3d-work/pond-stalls-20261210/`, including per-view logs, screenshots,
  `camera-intervals.json`, a private diagnostic savestate and `preservation.json`. The local
  state file retains guest memory but not the host free-camera angles; a camera pitch input
  must be reapplied after loading it. No model change or state load across model variants.
- The supplied clip immediately preceding pond entry shows **child Link**, not adult Link.
  Used a copy of the real child slot, changing only the private copy's entrance/scene/CRC,
  with the reported legacy60/Fine/3x/HD2x/high-clock settings and actual Better Link v3.
- Child shoreline/orbit views stayed near 60 FPS. Swimming and pitching the camera toward
  the pond floor reproduced a smaller live slowdown: windows 9900..10350 were about
  47.95..49.68 FPS, 13.29..13.35 ms guest per refresh. This is not the historical 17.78-ms
  worst workload, and does not prove that the deep plateau is fixed.
- Retained that guest moment, then compared the earlier and current development executables
  in the same private root. With guest/actor profiling disabled and `offload_perf=0` (no
  per-hitch writer; perf windows use the synchronous path), the matched camera recovered to
  around 60 FPS after transient misses on both builds. Re-enabling the original diagnostics
  on the earlier executable also held around 60 FPS. Thus neither the audio change nor
  profiling alone is established as the cause of the initial slowdown. Loading the state
  resets some host/camera/cache history, so it is not an exact preservation of that plateau.
- Underwater/dive sampling likewise did not reproduce the historical 24-FPS workload. No
  additional performance code change was justified in this pass. Remaining attribution needs
  a positive heavy-draw capture with IPC elapsed time split by stable service/original command
  and consistent guest-refresh/real-step denominators, not another idle entrance benchmark.
- Removed `/switch/ootv212`, restored Sphaira metadata, closed to HOME and cleared inputs.
  All 81 fresh save/backup/config/preference/launcher snapshots were byte-identical afterward;
  no real save writes/restoration, normal NRO replacement, controller detach or publication.
  Console lock released; the diagnostic state remains local only.

## Service-specific IPC timing and sustained pond capture (2026-12-10)

- Added `oot3d_native_ipc_profile.h`, a 64-group fixed-storage profiler keyed by service,
  original request header and guest thread. The CTR dispatcher labels the request before
  writing its response; the process reuses the existing SVC timer. No extra per-call clock
  sample, heap allocation, event-string construction or unbounded map in the probe.
- `perf.txt` now includes `guest_ipc: host_frames=N frames=W calls=... total_ms=...` followed
  by service/header/thread groups with calls per host presentation, elapsed ms per host
  presentation, average us/call and window maximum us/call. All groups are emitted in elapsed
  time order; counters/maxima reset per window. Overflow calls/time are explicit and included
  in totals. The scope matches `guest_kernel`'s game-thread dispatcher SVC totals, not separate
  second-core exits or invoke-only services outside that dispatcher.
- Focused process and CTR host tests pass, including group separation, full-table accounting,
  window reset and preserving request `0x00080082` rather than response `0x00080040`. The
  Switch build passes its zero-residual audit. Two existing generated true-AOT process-test
  cases are unavailable in the host build; they are not reported as exercised.
- Actual HD pack and Better Link v3, copied child save, original high clocks/legacy60/Fine/3x
  settings, private root only. Camera orbit while swimming produced a sustained 40..43-FPS
  interval; `07-held-slow-orientation.jpg` and the input intervals record the view. This is
  a positive sustained slowdown, though not the historical 24-FPS worst case.
- Evidence: `~/oot3d-work/ipc-stalls-20261210/`, including raw per-view/final logs,
  `ipc-windows.json`, candidate NRO/ELF, screenshots, diagnostic state, build/test output and
  `preservation.json`. Seventy pond windows were checked: IPC counts match the existing SVC
  `0x32` counts; group elapsed sums and existing per-immediate elapsed times agree within
  printed rounding. No group overflow in the captured steady slow windows.

  | Same-process window | Fast orientation, 7500 | Slow orientation, 9300 |
  |---|---:|---:|
  | Host FPS | 60.00 | 40.63 |
  | Guest ms/refresh | 12.14 | 13.84 |
  | All IPC ms/refresh | 1.640 | 2.313 |
  | GSP queue, thread 0, ms/refresh | 1.228 | 1.842 |
  | GSP queue, thread 0, average us/call | 409.3 | 631.1 |

- Attribution is now measured rather than assumed: **over 99% of steady IPC elapsed time is
  `gsp::Gpu`, request `0x000C0000` (TriggerCmdReqQueue)**. At window 9300, per-host IPC time
  is 3.408 ms: thread-0 GSP 2.714 ms, thread-4 GSP 0.687 ms, DSP 0.006 ms (printed rounding).
  No filesystem IPC appears in that window. RomFS reads do contribute to entrance/loading
  windows separately; one startup read reached about 101 ms, not the held plateau.
- Inside the matching graphics work, command-list execution rises 1.199 to 2.334 ms/host;
  capture is included in it (0.644 to 1.285 ms/host), not additive. List walking excluding sink
  work rises 0.512 to 0.970 ms/host. The slow window's renderer still has 14.07 ms idle/host.
  This identifies CPU-side graphics submission, not GPU saturation, DSP IPC or steady asset
  reads, as the IPC-heavy path in this reproduction. It does not show IPC alone accounts for
  the entire FPS loss, nor identify all cost inside each GSP packet.
- No timing suppression, guest-budget widening or speculative rendering change was applied.
  The probe is ready for deeper command-list/geometry work; this pass does not claim a
  performance fix or proof that the historical 24-FPS plateau has precisely the same split.
- A newly captured private guest state is retained locally. Host camera/cadence history is
  still not fully represented by a savestate. Removed the test root after closing to HOME,
  restored launcher metadata and neutralized inputs; all 81 fresh real-file snapshots match,
  with no real game save writes/restoration, normal NRO replacement or controller detach.

## Graphics submission optimization and reversal test (2026-12-10)

- Retained changes in `oot3d_native_pica_frontend.{h,cpp}` batch grouped plain-register writes
  (bulk copies/full mask, tight merges/partial mask, dirty-line updates per run), decode full-mask
  Float32/Float24 uniforms vector-at-a-time, walk composition/pass spans monotonically within
  each command list, and avoid sorting already sorted composition spans. Trigger/sink order,
  register wrapping, masked writes, pending/stale uniform queue state and composition ownership
  remain covered by differential packet/state checks. `BatchedWords` now counts grouped plain
  extras too; it is not evidence that fewer guest commands or GPU draws were executed.
- `oot3d_native_a32_ctr_host_gsp.cpp` keeps an owned command-list snapshot but allocates its
  words without value-initialization: the complete guest read overwrites them before submission.
  Failed reads do not submit the buffer; empty lists allocate no word storage. This removes
  redundant zero-filling without aliasing mutable guest command memory or adding buffer caches.
- Rejected an experimental geometry certificate/address shortcut. It skipped translation/view
  setup for unchanged snapshots and passed correctness checks, but extra certificate checks on
  misses did not produce a consistent total capture gain. Production submission `.h/.cpp` were
  restored to their pre-experiment contents; meaningful new behavioral regressions were kept.
- Focused checks pass: submission capture (again after rollback), vertex snapshot replay,
  offload capture/plan/LRU, frontend, CTR host, and list walking. The latter covers all 777
  registers x 16 masks, grouped boundaries/truncation, both uniform formats and queue states,
  a composition oracle and 100 lists x 16 option combinations (1,600 lists). An initial oracle
  fixture incorrectly expected a same-owner hole across different renderer-instance IDs; its
  temporal identity/packet address were corrected, preserving the packet/state/counter assertions
  and strengthening the `SameOwnerHole` check. The production logic was not weakened for it.
- Final Switch build passed its zero-residual audit and ran in the private root after the
  geometry rollback. Evidence: `~/oot3d-work/gsp-opt-20261210/verification.json`, matching final
  NRO/ELF, baseline/experimental/reversal/final logs and screenshots, input intervals and tests.

  | Command-walk cost, ns/word | Baseline reversal | Final retained changes | Reduction |
  |---|---:|---:|---:|
  | Pond orientation A | 22.022 | 21.513 | 2.3% |
  | Pond orientation B | 22.034 | 21.140 | 4.1% |

- Means use the last three complete windows per captured view, with the same copied child
  save/state, camera clamp/offset/turn sequence, HD/V3, legacy60/3x/Fine and high clocks. Runtime
  animation/culling/cache history still varies, so per-word work is the narrower comparison.
  An initial baseline A held 48..49 FPS while the experimental build reached 60; reversing to
  the old NRO also reached 60. That **does not establish an FPS improvement**. Final A included
  a 54-FPS transient before returning near 60; B stayed around 60. The historical 24-FPS plateau
  remains unresolved; these are modest CPU-path reductions, not a claim that the slowdown is fixed.
- The Debug host benchmark compares fast walking against the old per-word reference and includes
  earlier fast-mode improvements. Its roughly 3x synthetic ratio is not this task's incremental
  speedup and must not be presented as a Switch performance gain.
- The shared console was released with launcher metadata restored during offline checks. Horizon
  used its own slot; no lock was overridden. On reacquisition, fresh shared/real-file snapshots
  matched the originals, and final verification/cleanup preserved all 81 files. Removed the owned
  `/switch/ootv212` fixture, closed to HOME and cleared inputs; no real save writes/restoration,
  normal-install replacement, controller detach or publication. Changes remain local/uncommitted.

## Fine grass ground-colour blend (2026-12-10)

- The user requested improving the dark appearance of Fine grass before release. Earlier
  guesses about issue 34's style were not established by its phone photos; those are not used
  as a reference preset. The user's captured Fine preset had zero ground influence.
- Fine now blends 55% sampled terrain colour with the preset root/tip greens, retaining the
  existing root/tip brightness gains and native lighting. Default remains 85%. Fine's height,
  width, density, curved blade geometry, LOD, culling and draw distance are unchanged.
- Removed the obsolete optional/inherited colour setting and the deko3d preset-colour reset
  field: both Switch styles now explicitly supply their blend, including during live switches.
- The full grass host suite passes, including live switching and unchanged Fine shape/density
  checks; 757 source guards pass. Removed the obsolete source-layout guard that required the
  inherited-colour reset, rather than re-pinning it to a new implementation.
- Private Switch A/B used the same copied child save/entrance at Lon Lon Ranch, actual HD/V3,
  and the user's settings. `12-grass-baseline-ranch.jpg` / `13-grass-baseline-ranch-steady.jpg`
  show the old blend; `14-grass-ground-blend-ranch-steady.jpg` shows the new one. The user
  observed the closer match and accepted keeping it. Logs confirm ground influence 0.00 to
  0.55 while the 100 tufts/m2, height/width and 15+9 vertices/blade parameters stay unchanged.
- Evidence: `~/oot3d-work/release-032/grass-colour/`, associated screenshots in its parent,
  and host build/test logs. Preview closed, shared launcher metadata restored, 82 real-file
  snapshots unchanged (including environment profile), lock released. The private root remains
  only for final release qualification. No real saves or normal installation were written.
- This host-side appearance change does not alter the instrumented whole-AOT target or its
  generator tree; the current-source GCC training remains applicable. The release package
  must be built and qualified after this change; no earlier preview is a published release.

## Released: 0.3.2, build 66 (2026-12-10)

Published as the latest stable (PR #35, merge `58e163a1`; its tree is identical to the built
source `71fc47af`). Release build: GCC PGO `use` (profile032), sparse block entries, folded VFP
literals, native VFP, lean stack, dev tools OFF; NRO `123,217,471` bytes (`34da45b0...`), shader
packs 3,141 shaders with 0 failures. The exact packaged NRO and packs were qualified in a private
root (`/switch/ootr032`, removed afterwards): boot to `runtime_running` with 0 residual A32,
0.3.2 stamp in the L3+R3 menu, 60.0 FPS in night and day Castle Town alley views at stock
1020/307/1331 MHz (guest ~10.6 ms/frame), in-app exit and HOME close both returned to HOME, no
`hang.txt`. The Hookshot-armed boots shortcut was pressed but the first-person view did not show
the result, so that fix rests on the earlier preview check. 82 real files byte-identical, Sphaira
config/playlog restored. Evidence: `~/oot3d-work/release-032/final032-*`.

Open after release: the severe sustained slowdowns (Fishing Pond and similar; next target is
which geometry-capture operations and GSP packet types grow in the heavy view), ground/water
flashes and face/ice texture artifacts (#28), the old full-app hard hang, and shop crash #22.

## 0.3.2 play-session fixes (2026-12-10)

- **Full-app hard hang: dismissed.** Closed at the user's call; reopen only if it recurs with a
  fresh `hang.txt`/log. Older sections keep its evidence.
- **Room-change frame drop and audio skip (0.3.2 regression).** The user's 0.3.2 logs (read-only
  copy `~/oot3d-work/play-032/`) show Water Temple holds growing mid-visit (scene 5: 1234 ms over
  9 frames at frame 8515, 2478 ms over 19 frames by 26515, against a 1000 ms per-entry budget),
  `stalls.txt` render stalls in `PicaResources::WaitForPackImages` <- `TextureHandle` (addr2line
  on the released ELF), the game thread blocked in `wait_frames_in_flight` (up to 300 ms) and 68
  audio conceal events / 5.26 s concealed in the session. Cause: 0.3.2's `NoteRoom`/`EntrySerial`
  reopened the 1000 ms hold at every room change, and first draws then waited for their decode
  in live play. Fix: removed `NoteRoom`, `EntrySerial` and the renderer's entry counter; the hold
  and first-draw waits apply only in a scene's first 60 frames again. First-visit room textures
  can pop in once more; listed images still preload at scene entry. Console A/B (`/switch/ootr033`,
  Water Temple save load, two runs each): scene-entry holds 20-72 ms, entry concealment ~200 ms
  in both 0.3.2 and the fix (scene load itself, not the hold). A live room change could not be
  driven remotely, so the room path is verified by code removal and the user's logs only.
- **Ocarina "7L" with the HD pack.** The pack's L plate has a dark shaded bottom edge inside the
  letter window; the old box included it, measured the stem as 1 px and drew a 1 px Z (no
  bottom bar). `RewriteShoulderCell` now takes the box from the heaviest 4-connected ink run and
  zeroes other strong pixels. Reproduced and fixed offline on the shipped pack image
  (`tex1_512x256_439913BD09FA2671_13_mip0.png`); regression `OcarinaShadedPlateEdge` (fails on the
  old header). Console: Song of Time shows `ZL`/`ZR` with HD textures.
- **SariaUI inventory touch selected the wrong item.** Touch inverted the Single Screen page
  layout while SariaUI draws pages with its own per-part poses. `oot3d_saria_pause_touch.h` maps a
  tap through the same `PagePoint`/`SlotPoint`/`UprightGearIcon`/`DungeonRowShift`/`PageToTop`
  the draw uses into the game's native rectangles (Items 42x42 grid and slot column, 27 Gear
  rectangles, world map actions, dungeon items/floors, tabs and corner buttons); off-element taps
  land on no rectangle. `SariaPauseRuntime::TouchView` gates it; Single Screen is unchanged.
  Host tests `TestTouchFollowsTheDraw`, `TestTouchOffTheElements`,
  `TestSariaPauseTapLandsOnTheDrawnElement` (old mapping hit 0/27 Items, 0/31 Gear). Not
  console-verified (no touch injection); the SariaUI save menu still uses the old mapping.

## Grass styles: shape x height (Straight / Curved, Short / Medium / Tall) (0.3.5, 2026-12-21)

- User request after trying Fine: Fine's curved dense blades are right but
  half the height they show in the other ports. `GrassSwitchStyle` grows to
  a family by blade height, all terrain-blended: **Fine Small** = Gustavo's
  Fine unchanged (tuft 7.68-12.51, `HeightFactor` 0.5, blend 0.55); **Fine
  Medium** = the same tuft at the PC's own `HeightFactor` 1.0 (7.68-12.51);
  **Fine Tall** = the Fine blade at Default's tall band (tuft 14-30) with
  Default's own blend 0.85. Same widths, density (100/m2), curved 3-seg
  near / 2-seg far blade programs, distance and instance budgets through-
  out; the Generation numbers key the placement cache, so switching
  re-places without rebuilding the SD cache.
- Colour by user comparison: "pure upstream green" (blend 0.0, tried as a
  fourth entry "Fine PC" and console-tested) reads badly against the
  terrain; Default's heavier ground blend matches best in most areas while
  Fine's 0.55 suits others - blend is per-area, so the family keeps 0.55
  on the short blades and Default's 0.85 on the tall band. The blend works
  per vertex in the blade fragment shader (`grass_shader_sources.cpp`
  211-213): root and tip each `mix(preset, surface_colour x brightness,
  w)` with w = `TextureColorInfluence`, then root->tip by height; the
  surface colour is the ground texture under the tuft.
- config/grass_style words: the style is shape x height (the user,
  12/21: "straight and curved with 3 heights"). "curved_short",
  "curved_medium", "curved_tall", "straight_short", "straight_medium"
  (straight tall = the default, the absent file); the older words still
  parse ("small", "medium", "tall", "fine", "fine_tall", "fine_pc" -> the
  curved bands). The menu shows two pickers, "Grass shape" (Straight, one
  flat blade / Curved, bent blades) and "Grass height" (Short, Medium,
  Tall); they compose the saved style. The Straight bands are this port's
  blade at Default's density, widths and 0.85 blend, at the same effective
  heights as the curved bands (tuft 7.68-12.51 x HeightFactor 0.5 / 1.0).
  `GrassSwitchStyleShape/Height/ComposeGrassSwitchStyle` and
  `GrassLodVerticesPerBlade` read the shape, not the enum value, so the
  curved programs (15/9 vertices per near/far blade) go only to curved
  styles.
- The menu's Grass detail option (config/grass_lod) was removed (the user,
  12/21: "does it really do anything?"): Levels is the shipped behaviour and
  the "Every blade (test.9)" choice was a comparison build, not a look.
  The parser, the renderer's off path and a saved "0" stay (a file written
  before this release keeps working; it is read at configure time). The
  live publish path went in the same release (audit: with no menu control,
  nothing published it - `PublishGrassSwitchLod`/`PublishedGrassSwitchLod`,
  their atomic and the `GrassEndFrame` block cut, their test roundtrip
  with them). The "test.9" wording in the remaining grass hints ("Grows
  in") now says what it does.
- `Oot3dGrassStyle.FineMediumIsFineAtThePcBladeHeight`,
  `FineTallIsTheFineBladeAtTheTallBand`, `StraightBandsAreThePortBladeAtTheOtherHeights` (profile equality to Small except
  height/blend, 15/9 vertices per near/far blade, applied heights) and the
  two style guards updated; `ConfigFileMeaning` extended (new and old
  words, unknown words stay Default). 761/761 guards.
- Console: preview NRO for the user to judge (the style is a look choice;
  fill cost is the height, unmeasured in this pass). The toolchain images
  were lost with the docker daemon mid-session and rebuilt from
  `bevy-horizon/Containerfile`, `workshop-OOT/retuned/Containerfile` and
  `workshop-OOT/docker/switch-prep-ccache`; `oot3d-host-tests:local` was
  rebuilt as `host-image/Dockerfile.rebuilt` (ubuntu:26.04 + the deps of
  the old Dockerfile; host-deps kept).
- The dials (the user, same session: "make the height and blend adjustable
  in some way... I want to be able to play around with the values"):
  L3+R3 > Video > Grass grew two sliders over any style.
  `config/grass_blend` (0..100: the percent of the ground's colour each
  blade takes; absent = the style's own 55 on Fine Small/Medium, 85 on
  Tall and Default) and `config/grass_density` (25..200 percent of the
  style's own tufts per m2; absent = 100; moving a dial back to its
  default removes the file). `SelectGrassSwitchProfile` takes both as
  optionals: blend sets `TextureColorInfluence` outright (0 = the preset's
  own greens, the console-rejected look); density scales the tuft count
  with the same rules the Fine block uses (spacing 1/sqrt,
  `MaxVisibleInstances` and `RetainedBytes` by the ratio, the cap at the
  stream's 65536 slots, so past it (any density over 100 at Whole area;
  past ~120 for a Fine style at Near 30) the thinning stays even instead
  of a short index). Both apply live through the style's own path
  (`PublishedGrassSwitchBlend/Density`): a density change re-keys the
  placements (grounds regrow), a blend change only recolours. Height stays
  the style's own (it already spans Small->Tall); the blade count is the
  density dial. `Oot3dGrassStyle.BlendAndDensityDialsOverrideTheStyle`
  (parse/read/save roundtrip, out-of-range and garbage stay absent, the
  scaling math, publish/read live); one more guard pins the dial path.
- Live Grass on/off (the user, same session: "if we can do grass on/off we
  should try for this release"): L3+R3 > Video > Grass no longer needs a
  restart. The combo publishes the mode (`PublishGrassSwitchMode`, the
  published-atomic pattern again); the render thread consumes it at the top
  of `GrassEndFrame`: with a state, `state->Mode` swaps and
  `gGrassWantsColliders` follows (Off: grass is gone the same frame, and
  `UpdatePlacements` and `GrassObserveDraw` return at once, so no placement
  work and no source publishing; the state and its instance memory stay
  until the game closes - no reclaim, the state is deliberately leaked as
  before); without one (grass off at this start), `Deko3dConfigureGrass`
  remembers its preset JSON and FPS (`gGrassPresetJson/gGrassPresetFps60`,
  `gGrassPresetFps60` kept current by `Deko3dSetGrassFrameRate`) and
  `BuildGrassState` runs host-side only, with the programs and instance
  memory coming at the first draw exactly as at a start (a failed build
  latches, one log line per session; it never retries per frame). The
  renderer's `mGrassDraws` re-reads `GrassDrawEnabled()` per frame already,
  so On starts drawing with no extra wiring; grounds grow in over about a
  second (the placement worker and the SD cache, warm in areas visited
  before). Steady-state cost after On equals a start-with-grass session.
  Collider re-keying resumes with the next area change. `mGrassBoot` and
  the "Close and reopen the game" hint are gone. Two guards pin the live
  swap and the Off short-circuits; the publish roundtrip extends
  `BlendAndDensityDialsOverrideTheStyle`.

## The grass no longer covers the aim bars or Link under the menu (0.3.5, 2026-12-21/22)

- User (12/21, console RC): with grass on, blades drew over the aim-mode black
  bars, and with the inventory up the grass stood in front of the whole paused
  world (Link included), while the inventory UI itself stayed correct. The
  grass takes its viewport, scissor and depth compare from `RememberGrassScene`
  (gfx_deko3d_pica_draw.cpp), recorded from the LAST Scene/OpaqueWorld draw of
  the frame with depth test and write; the aim letterbox bars (`ShrinkWindow`,
  drawn by `FUN_004228CC`/`PauseRenderer_DrawViewPass`, return PC 0x002FEA68/74
  - a CMB mesh, so OpaqueWorld attribution, not Ui) and the pause redraw's late
  opaque quads come after the grounds and replaced the real scene's record.
- The first fix (first-writer per target and frame) did NOT work: the user
  retested build 69 RC2 on the console (12/22) and both symptoms persisted,
  identical. deko3d.txt says why: `depth (frame): always=1 full=1 ... first
  none/full/partial/tested=0.00/1.00/0.00/0.00` - the frame's FIRST depth-
  writing draw is a full-target always-compare write (the `reset draw:` line
  is one instance: `test always, z 1.00000001..1.00000001 x -1..1 y -1..1`).
  For first-writer to leave the symptoms identical, that draw must be one of
  the qualifying opaque world draws (a ground first would have fixed the aim
  case), and it carries a full-target viewport and an Always compare: Always
  makes every blade pass the depth test (grass in front of the whole paused
  world, Link included) and the full viewport spreads blades over the bar
  rows however the world was shrunk. Normal play hid this because there the
  first and last qualifying draws are both grounds. No writer order can tell
  such a quad from a real ground (reasoned from the logs, not captured).
- Fix attempt 2 (RC3, PR #44, merged d1c14f87): the record comes ONLY from a
  draw that is a grass SOURCE (a ground whose textures matched the grass
  rules; `GrassObserveDraw` returns whether the draw published one, and
  `RecordPicaDraw` passes it to `RememberGrassScene`, which ignores
  non-sources for the state record). First-writer within the frame and
  target is kept, and the draw-POINT gate still marks every qualifying
  opaque world draw. Two guards pin the record body and the flag's trip
  through RecordPicaDraw. This fixed the depth compare (a source's compare
  is the scene's, Less, not the reset's Always), which is what put the grass
  in front of the paused world: the user's 12/22 Items-menu photos show the
  world and its grass layered correctly behind the menu. The bars were NOT
  fixed: the user's fresh 12/22 photos still show green tips inside the
  black rows.
- What the bars really are (measured, not reasoned): a diagnostic build
  (branch grass-diag, PR #45, one log line a window with the recorded
  viewport/scissor/compare and the counts of the skipped non-source draws)
  on the console's aim frames printed `record viewport 0,0 720x1280 scissor
  0,0 720x1280 compare 2 | source 543 (full 543, Always 0) | skipped 20899
  (full 20899, Always 0)`. Every single grass source draws with a
  full-target viewport while the bars are up: the game never shrinks a
  viewport for the letterbox. It projects the picture into a band (Shrink-
  Window scales the frustum) and fills the freed rows with bar quads, inside
  the opaque block that runs before the grass (the draw-point gate puts the
  grass at the first draw point after the frame's opaque world draws). So no
  writer order could ever have fixed this: the source state was always
  correct, and the grass's own full-target projection simply reaches into
  the bar rows and paints over them. The Always-compare fear (the reset's
  state reaching the record) was also unfounded at the gate: Always 0 in the
  whole window.
- The fix: record the frame's bar quads themselves and clip the grass to the
  band between them. `NotePicaLetterboxBar` (gfx_deko3d_grass.cpp, called
  for every draw of 16 vertices or fewer from RecordPicaDraw; ground draws
  are far above that count) projects the quad (PicaDrawGeometryNdcBounds,
  the same geometry the tall rule uses) and takes its inner edge along the
  presented vertical when it matches the bar shape (ClassifyPicaLetterbox-
  Bar: full width, from one edge to at most the middle; a full-target cover
  like the depth reset is no edge). `DrawGrass` clips its scissor to the
  band between the two inner edges (PlanPicaLetterboxBandScissor) - the
  viewport stays whole, so the picture is not squeezed, only clipped. Only
  a PAIR of equal-height bands counts (ShrinkWindow's bars are symmetric):
  one lone edge, an unequal pair (a menu header and a footer are different
  heights) or a strip inside leave the grass whole. Split screen keeps its
  canvas placement (tall, zoom), the rule is fullscreen-only. The log grows
  one line a window: `band clipped n/m draws | bar pairs p, full covers c`.
  oot3d_deko3d_backend_tests (TestLetterboxBandScissor) pins the console's
  720x1280 target and the photos' 40-row bars (the band is rows 40..680),
  the rejections, and the tall exclusion.
- The Grass menu combo hides "Measure only" in stable builds: the check is
  `Oot3dNativeGame::BuildNumber() == 0` (the "0.1.0-dev" development
  identity, oot3d_build_version.h; a shipped build is 69). A config/grass =
  placements written by a dev build still reads (the stable combo shows it
  as On, its closest look); the renderer's placements mode is unchanged.
- Curved blade tips keep one pixel (the user, 12/21, album screenshot): the
  Fine blade narrows to nothing at the tip (`1 - 0.75 t` on the near single
  blades and the tuft cards), and with no AA anywhere in this backend a far
  tip lands as a one-pixel dash, sawtoothing along the blade. `grass_lod_scale.w`
  (the unused slot, now 1.0 in `GrassLodUniforms.Scale`) carries the screen-
  space tip floor in pixels on a 1200x720 target. RC2 (12/22, console): the
  floor was on `grass_near_blade_point` only and the aliasing persisted - the
  far tuft cards are the majority of what is seen (deko3d.txt frame 599:
  near 3102 blades against 2302 tufts, l5 2030 + l3 193 + l1 80, and l5 is
  5 blades to l1's 1), and their cards' tips still tapered to nothing. The
  floor now covers both: `grass_near_blade_point` (world units, the blade's
  own root distance) and `grass_tuft_xy` through a new `tipFloor` argument the
  Fine LOD vertex shader computes in card units (`floorPx x distance / (focal
  x cardWidth x halfBase)`, the side term's world half width). Both cap the
  result at the blade's root width (min with 1.0, not clamp: GLSL clamp with
  min > max is undefined, and past a blade's base distance the floor stands
  above 1) so a base that is itself under a pixel stays a sliver rather than
  inflating. The card floor widens tips by up to one pixel of overlap on the
  card; the "summed width stays 0.84 of the card" morph test runs with
  tipFloor 0 (scale.w = 0 in every host test) and keeps the PC curve exactly.
  dksh regenerated (gen.py): FineLodNear 6912 B, FineLodFar 3328 B, digests
  in test_grass_lod.py.
- The third symptom, and what the menu screens actually draw (12/22, the
  user's photos): on the Items and Gear screens the grass was bright, flat
  and in front of Link and of the geometry that hides it; the pause screen
  looked right. The log explains the difference. Those frames re-render the
  world behind the menu (`grass: frame ... draw points: before an overlay
  300/300`: the grass draws on every menu frame) and they hold TWO full-
  target always-compare depth writes (`depth (frame): always=2 full=2`,
  against `always=1 full=1` in normal play, whose one write is the frame's
  FIRST depth write - `first .../full`). The second one is a full-target
  world cover drawn after the grounds (a reset of the depth buffer, and a
  blended variant: the backdrop dim), and it overwrites the depth the world
  drew. The grass, drawn at its old points, came after it: no depth left to
  fail, so every blade won every test - flat, saturated, on top of the dim
  and of Link. The pause screen draws no grounds at all, so the gate's
  sources rule already refused grass there; that is the whole of why one
  screen looked right and the other did not.
- The fix (PR #47): a fourth draw point, `GrassDrawPoint::Cover`. The note
  that already recognizes the bar quads now says what each small
  (16 vertices or fewer) draw's projected geometry was: a bar edge, a full-
  target opaque-world COVER (the whole presented vertical and width), or
  nothing. A Cover asks the same once-a-frame gate at the top of
  `RecordPicaDraw`, before that draw binds any state: the grass rebinds the
  whole pipeline, so the point has to fire first and the cover's own binds
  then follow. The gate grants it only once the frame's grounds have been
  drawn, which is exactly what keeps normal play untouched: its single cover
  precedes the grounds, so the point never opens. The pause screen is
  unchanged. The same pass fixed a log bug: the note ran from two sites
  (the vertex-count gate and the depth gate), so `bar pairs` and the cover
  counts were double-counted in the window. The band line now splits the
  covers by blend and by place (`covers n opaque (m after the grounds), p
  blended (q after) | at a cover r`), which is what identified the second
  write in the first place. Host test
  `AFullTargetCoverAfterTheGroundsTakesTheGrass`: the Items-shaped frame
  (reset, grounds, actors, second cover, HUD, transfer) puts the grass
  before the second cover; the ordinary frame's reset opens nothing; a
  groundless frame (pause) stays refused.

- The console rounds that followed (12/22, three retests, each read from the
  log rather than reasoned about): the mechanism needed the console's own
  shape to get right. (a) The note's fullscreen test must plan the viewport
  Y by `Extent.ScaleY`, not `Scale`: the console's top target is the 16/15
  widescreen one (extent 720x1280, Scale 3.0, ScaleY 3.2), and the wide
  branch plans the presented axis by TargetScaleY (`ResolveG-
  lWidescreenPresentedAxis`). Planning by Scale made every fullscreen test
  fail (1200 < 1280) - covers 0, bar pairs 0, the band clip dead with it
  (PR #50). (b) The cover predicate is the depth one, not the composition:
  the reset and the dim come attributed Scene/Atmosphere (the first-draw
  dump: `comp 1/3`), so a Scene/OpaqueWorld filter rejected all of them; the
  trigger now asks exactly what `depth (frame): always=N full=N` counts - a
  whole-target depth write with an Always compare (PR #51). (c) The screen's
  dim is often the full-frame backdrop COPY drawn as a mesh, past the
  16-vertex projection cap: with the trigger capped there, grass went before
  the dim on 215 of 336 menu frames and stayed bright on the rest (the user:
  "right place but not the right color"); the trigger now opens for any
  Always-compare whole-target depth write, small quads still classified by
  projection so the bars are unaffected (PR #53). Each round the counters said
  where the classification died (`note seen/entered/viewport/uniform/bounds/
  width/cover/bar` in the band line); they stay until the fix is confirmed,
  then come out of the release build. (Confirmed on the console 12/22 evening:
  the user's Items/Gear look right, `at a cover` fires on the menu windows and
  nowhere else, and the aim window keeps `bar pairs 252 | band clipped
  252/252` - no regression. The stage counters are stripped; the band line
  keeps the cover split, which is the standing measurement of this rule.)
- Menu screens step at the guest's logic rate (asked 12/22: "why is the menu
  fps lower with more input latency?"). First answer given from the counters
  (guest code, 30 Hz logic tick) was right about the page content but missed
  the host's own part, which the 12/23 investigation pinned: at fps60 the
  step frame presents the PREVIOUS guest frame (the exact-step delayed
  sample, oot3d_native_frame_rate.h) and the in-between blends the pair; the
  TopScreen pause pages additionally force every in-between to re-show that
  delayed step image (oot3d_top_screen_menu_cadence.h, on by default), so a
  menu runs at the guest's 30 Hz AND one full step behind, and the pieces
  the frontend draws from the newest guest state (hearts, minimap) led the
  page by one step. The 30 Hz page animation and its input sampling are the
  guest's own tick (not cheap to change: translated code, per screen); the
  step of staleness is not. Fix: with a held page there is no 60 Hz blend to
  feed, so the step frame now presents the guest frame it just drew
  (ViewOot3dPicaVisualFrame of the current frame instead of the pair's
  alpha-0 sample; the pair is still prepared for the continuity tracking and
  the first blended in-between after the page closes). Each step is still
  shown exactly twice; the page arrives 33 ms earlier, input answers one step
  sooner, and the leading pieces match the page. A/B: config/
  interp_menu_fresh = "0". The world outside a held page keeps the delayed
  pair exactly as before.

## The console's overlays get our frame rate (SaltyNX's NX-FPS block, 2026-12-23)

- Status Monitor and its forks showed no frame rate over the port (asked 12/23: "the fps thing
  that fh2 does"). Their FPS is not measured by the overlay: it comes from the NX-FPS block that
  SaltyNX's core writes inside retail games by hooking their egl/NVN present. SaltyNX never
  injects into a homebrew NRO (its attach is gated on a retail title id) and our present is
  `dkQueuePresentImage`, which NX-FPS has no hook for. The homebrew that solved this write the
  block themselves (the FH2-recompiled Switch fork, Ounce2NX's `fpsblock.c`, SwitchWakerHD's
  `docs/saltynx-plan.md`): map the shared page SaltyNX's own port hands out (SaltySD command 7
  returns the handle, command 6 reserves the block, command 0 closes the session; the port serves
  one session at a time and the overlays need it back, so it is never held), create the 174-byte
  block (magic `0x465053`, Status Monitor's `NxFpsSharedBlock` layout; a magic from an earlier run
  is reused - the service never gives its reservations back to homebrew), and fill it at every
  frame the game swaps: the 10-entry tick ring, the per-second present count, the frame number,
  `PluginActive` (the overlay drops the numbers after 100 ms without it), `Api=1` (NVN), and the
  render/viewport tables once the overlay asks (its `0xFFFF` write in `RenderCalls[0].Calls`).
  The session the port needs has to be made room for: the process' own session cap is raised
  (SVC 0x7E, honoured only when the NPDM hints it) or, failing that, the name-service session is
  released for the attempt and restored. Without SaltyNX installed the port does not exist: one
  `saltynx:` line in `deko3d.txt`, and nothing else runs. The rate is measured whether or not a
  block exists, so a block found late (the overlay opened minutes into play) is seeded at once
  instead of showing `inf` until the next second. Code: `gfx_deko3d_saltynx.h` (the block, the
  math; host-tested by `oot3d_deko3d_backend_tests` `TestSaltynxFpsBlock`), `gfx_deko3d_saltynx.cpp`
  (the port, the page, the session room), and three lines in `gfx_deko3d_device.cpp` (start, the
  frame-swap note on all three present paths, shutdown).

## Single Screen came back after every reboot (2026-12-23)

- The user switched to Single Screen ("it doesn't change on reboot even when I select save
  TopScreen, and it shouldn't be save TopScreen, it should just be Save"): the interface choice
  was lost at every start. Two things, found on the card:
  - `config/defaults_applied` (oot3d_config_defaults.h) listed every default except
    `interface_saria`, while the game log repeated `config defaults: seeded=interface_saria` at
    three boots that morning. The seeding is by the record: a name absent from it is seeded
    again whenever its file is missing, so the deletion never stuck. The record is written by
    `SeedConfigDefaults` itself, and a pre-0.2.9 NRO (build 60, seen in `update.txt` and in the
    log: two 12-06 boots seeded it, and the record's mtime is shared with a `fps60_mode` edit)
    held the old default list without `interface_saria` and rewrote the record without it.
    A per-version record is correct - a build that never ships a default must not record it -
    so nothing in the game changed; the card was repaired (the name put back in
    `defaults_applied`, the file left deleted; the next boot logged no seeding and Single
    Screen held).
  - The HUD panel's save button read "Save TopScreen" under a panel whose Interface combo
    saves itself when changed - it read as if the button saved the interface choice. Renamed
    to "Save HUD" (`oot3d_top_screen_settings_panel.cpp`; `f1_settings_panel_smoke.cpp` finds
    it by the new name).
- What SariaUI does and does not adapt (asked 12/23: "check if SariaUI adapts the hints
  interface for single screen"): SariaUI is a skin over the Single Screen (TopScreen) profile
  (oot3d_saria_interface.h); each screen ported so far (the title's PRESS START, the gameplay
  HUD with SariaUI's own button bubbles) draws its way, the rest stay Single Screen. The
  Items hint piece (oot3d_top_screen_items_hint.h) is the TopScreen mod's own overlay, and it
  is skipped while SariaUI's pause presentation is up (`!mSariaPausePresentation` in
  oot3d_native_ui_lifecycle_bridge.cpp:682): "Render Items hint" therefore only takes effect
  in Single Screen - correct behaviour (SariaUI shows its own button bubbles instead), but
  the HUD panel's text does not say so; it only names the scale, margins and magic bar as
  Single-Screen-only. Noted here rather than expanded in the panel text for now.

## Preparing 0.4.0: issues #52 and #33 (2026-12-23)

- **#33, "Inverted controls on master quest unmirrored" - root cause pinned from the code.**
  `code.bin` (the EUR game, read on the card 12/23) at `0x0041AB34` in
  `Input_UpdateGlobalStateAndCopySnapshot`'s stick pass:

  ```
  0x0041AB34: ldrb  r0, [fp, #0xE]     ; gSaveContext.masterQuestFlag
  0x0041AB38: cmp   r0, #0
  0x0041AB3C: vnegne.f32 s0, s0        ; Master Quest: negate the stick's x
  0x0041AB44: vstrne s0, [r5, #0x24]
  ```

  The game negates the analog stick's x in Master Quest because the world is mirrored; Unmirrored
  takes the world mirror away but that input compensation is one of the two reads the header says
  are "left as the mod leaves them" (oot3d_master_quest_mirror.h), so with the option on the stick
  still inverts while the world does not: exactly the report. The negation is not a separate read
  to keep - it is conditional on the flag register this very instruction loads, and the hook
  design (clear the register after the load) covers it. The fix: table entry
  `{0x0041AB38U, 0U}` (the hook after the load; sorted between `0x00419904` and `0x0042AE20`),
  observed_sites + hook_gates updated with it, and the whole-AOT title module regenerated - the
  window refuses a hook its title module does not gate, and the product refuses a title module
  without a block start at it, so the table alone would brick product builds. The 33-hook
  regeneration of 11/14 ("the next release needs the whole-AOT code regenerated with both files",
  "Unmirrored Master Quest") is the precedent for the pipeline. The mod's own input hook at
  `0x00416350` (D-pad-as-stick, adds its stick after the negation and negates it by the mod's
  flag copy) is not patched here, so with the mod installed the D-pad half follows the mod's own
  flag - unchanged behaviour, worth noting in the console check: stick first, then D-pad.
- **#52, "Entering the Sheikah Stone" - mechanism confirmed, decision deferred.** The Sheikah
  Stone's vision menu is lower-screen content; the Switch build hard-codes the TopScreen profile
  (oot3d_native_game.cpp: `--ui-profile topscreen`) and that profile never presents the bottom
  screen (`ShouldPresentNativeBottomFrontend`: the native bottom path is the `Oot3d` profile's
  only), so the player has no way to choose. Three of the hint-movie renderer submissions are
  additionally skipped by contract (`hint_movie_skip_renderer_4e4/4e8/4ec`,
  oot3d_top_screen_mod_profile_internal.h:613-619), and the upstream fix (`0046239c`, vision
  lists on the upper screen) is on the not-ported list ("large features on code this branch does
  not have", 11/21) - it sits on the 3.x profile this port does not carry. 0.4.0 options, in
  cost order: (a) known-issues note with the blind-press workaround; (b) un-skip the three
  contract submissions and see what lands where (cheap probe: the offsets are renderers at
  +0x4E4/4E8/4EC, not yet mapped to screens); (c) port the vision-list-to-upper-screen behaviour
  for 2.1.1 (its own project, upstream had it for 3.x). Console test first: enter the stone and
  press A blindly - if a vision starts, the content works and only its menu is invisible, which
  (b)/(c) fix; if not, more is missing.
- **#52 guest spike capture (12/23, diagnostic build).** The release NRO cannot host the spike
  profiler (it refuses on `--sparse-block-entries`, setup.cpp:535), so a one-off diagnostic NRO
  was built `AOT_GEN_FLAGS='--fold-vfp-literals'` (no sparse entries, `68c11975` cache, audit
  green, product not pinned to the flag) as `0.3.5-spike`/690 and installed. In the Stone
  (scene `0x55`): 751 frames, 672 spikes, guest_ms median 53 / mean 47 (= 21.9 FPS, matching
  hitches.txt dt 45.6 and the NX-FPS overlay). No single culprit: the top entry is
  `FUN_0047f978` at 3.2% of spike time (`FUN_004a39a0` 3.0, `LightEvent_Wait` 2.3,
  `FUN_003f96bc` 2.1, `UpdateParams` 1.5, `CmbRenderer_UpdateMeshTransforms`,
  `CmbRenderState_PrepareLights`, `PicaMaterialState_Emit{Lighting,TevStage,FramebufferAccess}`,
  `CsabCurve_SampleRotation`, `Runtime_Memcpy` follow). Each is present in ~280-309 of 309
  spike frames at a steady per-frame cost, not as hitches; `LightEvent_Wait` ~10.6 ms/frame is
  the guest spinning on its lighting sync. That is Sheikah's Vision re-rendering the whole
  scene each frame: inherent guest cost, in the same class as the Fire Temple lag (#19), not
  recoverable with a hook or a contract skip. The perf half of #52 is a known-issues note, not
  a fix. The black-room half (top screen shows nothing because the vision menu is bottom-screen
  content the TopScreen profile never presents) is a separate question; console blind-press
  test decides (b)/(c) vs (a) below. Diagnostic build only - it is not the shipping NRO and
  its guest_ms carries every-block entry overhead (the release 21.9 FPS stands on its own).
- **#52 black room, contract-skip anatomy (12/23, disassembly).** The three skipped `bl`s
  (0x004848F0/44/B0, all in the vision draw function 0x00483D10) call `0x00328350` =
  `RendererSubmissionGroup_PushPair`, each pushing renderers `r4+0x4E4/0x4E8/0x4EC` into
  submission lane 6 (`r1=6, r3=2`), each followed by `RendererSubmissionGroup_InsertLastPairSorted`
  (0x0030FDA8). So the skips gate real renderer submissions, not cheap setters - the earlier
  "the skips cost nothing" reading is corrected. The mod (2.1.1 -> 3.x TopScreen lineage) skipped
  them because its 3.x profile redraws the vision lists on the upper screen (fix `0046239c`);
  this port carries the skips but not that redraw, so the submission never happens and nothing
  is drawn where native would draw it. Option (b) is better motivated than it looked: removing
  the three contracts restores native flow - the renderers join the same submission groups the
  port already presents on the top screen. Cost: 3 contract entries + test pins
  (mod_profile_tests:3760), one fork build, one console round; outcome uncertain until seen.
- **#52 console blind-press test (12/23, user): a vision starts.** Enter the Stone (black),
  press A: the vision plays. The game's logic, input and movie playback at
  `0x00483D10` are intact; only the menu page's renderer submissions are skipped. The user
  found the film slow; I inferred "~73% speed" from the room's measured ~21.9 steps/s
  (45.6 ms a step) with the movie advancing per step. **Withdrawn 12/24:** the user's
  screenshot of the film playing shows the overlay at 60 FPS, max 34.7 ms, speed 100%, so the
  film runs at full speed and the slow look is most likely how the film is animated; the
  ~22 steps/s is the room with the list open (the list screenshot reads 19 FPS, 52.4 ms,
  speed 65%). The known-issues workaround ("press A in the dark") was confirmed. Decision
  status: user chose (a) with (c) next, then withdrew (a) pending this test; pick pending.
  (a) costs nothing and the key stays `28dc325a3a`; (b) drops three contract entries, moves
  observed sites/census/manifest counts, one regen + fork build (~1 h), and if chosen must
  land before the PGO generate round.
- **#52 (b) un-skip landed (12/24, 57b9b0ef, merge 5b58bf8e).** The three
  `hint_movie_skip_renderer_*` contracts are gone: the vision menu's native
  `RendererSubmissionGroup_PushPair` calls (0x004848F0/44/B0, lane 6) run again and their
  renderers join the top screen's submission groups. The contracts came from mirroring the
  mod's IPS records (104-110) whose 3.x companions carry the upper-screen vision redraw
  (`0046239c`); the port had the NOP half only. Gates as predicted: census 805 -> 802,
  observed sites minus three, manifest 162987/162978 -> 162984/162975 (audit-computed),
  generator key `28dc325a3a` -> `e3e0625045` (regen 859 s), configure refused the stale cache
  before the bump as designed. Off-PGO link build green (NRO d63c9076, 123,156,031 B).
  **Console look on that NRO 12/24: NEGATIVE - the Stone room is still black.** (A journal
  line and a GitHub comment claiming the menu drew and scrolled were posted in error before
  any such test ran; the comment is corrected on the issue, this replaces the journal line.)
  The un-skip restores the three PushPair calls, but their renderers land where the
  TopScreen profile does not present: the menu composes on the lower 240x320 PICA
  framebuffer, which the `--ui-profile topscreen` build never shows
  (`ShouldPresentNativeBottomFrontend` is the `Oot3d` profile's only path). That is exactly
  why 3.x pairs the NOPs with the `0046239c` copy-to-upper redraw instead of leaving them.
  (b) cannot work as a display fix on this profile; revert decision next.
  Also settled the slowdown attribution while waiting: shaders ruled out (3,141 pre-compiled,
  GPU busy 13.5 ms with headroom), cold-code ruled out (every Stone hot function sits in
  profile032's 4,032-entry hot list - `FUN_0047f978` 11.0M, `CmbRenderer_UpdateMeshTransforms`
  9.7M, `CsabCurve_SampleRotation` 9.0M, `LightEvent_Wait` 1.6M entries): the PGO release
  already optimizes the scene. The 22 FPS is the menu's 3D-preview machinery plus the
  render-sync spin (`LightEvent_Wait` ~10.6 ms/frame), the #19/#18 family. The 0.4.0 coverage
  tour must enter the Stone (30 s, beside Link's house) so the un-skipped menu code is in
  the new profile.
- **#52 attempt 3: port of upstream 0046239c, and why its first console test was inert
  (12/24).** Upstream has the fix after all: `TopScreenVisionsRuntime` (186 lines, all stock
  EUR addresses) runs the game's OWN lower list handler with the upper viewport (0,40,480,320)
  at the two hint-movie dispatch entries `0x00471F60` (upper pass) and `0x00477E30` (lower
  pass), after `PauseUi_Draw` with the six pause words cleared, then the edges; L/R page by
  three. Plus the submode-4 transfer branch at `0x0041952C`. The un-skip alone (the revert
  above) could not show the menu because it restores the draws without that routing. Ported
  as commit `1a7cf678` with our tree's drift resolved by hand (upstream's gameplay-runtime,
  object-bank and rain-adapter neighbours were not part of the commit and stay out); the three
  `hint_movie_skip` contracts stay, as upstream keeps them. Host tests (new visions test,
  mod-profile, hook list), census (805, both PCs already gates and block starts, no
  observed-site or manifest bump), guards, unittest all green; fork build linked clean at key
  `4ab62b9b71`.
  **First console look (NRO ce5b6c9a): still black, ~20 FPS: inert.** Cause: in the product
  build the TopScreen hook only receives PCs in `BuildTopScreenHookBlocks().Product`
  (`oot3d_native_a32_window_top_screen_input.cpp`; `candidate_dispatch.cpp` returns early for
  any other pc), and the two Visions PCs were registered only in the census list
  (`oot3d_native_block_entry_hooks.cpp`). `Visions->Execute` was never called; every host test
  passed because they do not run the product dispatch. Fixed by adding them to
  `sourcePort`, with a guard (`check_top_screen_hooks_reach_product`, 771 guards) that fails
  when a `top_screen_source_port` census PC is missing from that builder (checked both ways:
  passes with the fix, names the two PCs without it). The lesson is the same as the
  `ProductTopScreenBlocks` note: a hook has THREE places, the census, the observed sites if
  mid-block, and the product block list.
  **Second console look (NRO 94df2a1d, card hash-verified, 12/24, user): the UI now shows** on
  the top screen in the Stone. Two console screenshots (retained in
  `workshop-OOT/logs/issue52-vision/`): the "Select a location." list (Hyrule / Bonus / Ice
  Cavern, full width, grey stone pillars either side, overlay 19 FPS, max 52.4 ms, speed 65%),
  and the Desert Journey film playing (overlay 60 FPS, max 34.7 ms, speed 100%, the pillars
  still over its edges). Also reported: the list does not use the HD texture pack (the
  screenshot shows low-resolution textures), and the side bars stay up during the film. Not
  reported either way (unverified): D-pad movement, L/R paging by three, starting a vision
  from the list. Reading: (1) the room with the list open is ~19-22 steps/s (the measured
  guest cost); the film itself runs at 60 FPS / 100% speed, so the earlier "films at ~73%
  speed" is withdrawn (see the blind-press entry), and a slow-looking film is most likely how
  it is animated; (2) the bars: `HintMovie_StartPlayback` (`0x001CEF3C`) stores 2 in `+0x104`
  and `HintMovie_FinishPlayback` stores 3 then 4, so submode 2 IS the film (the callback
  tables at `0x00534C80`/`0x00534C94` hold a 4-byte stub for it, `0x0028932C`, the film being
  drawn through the lane-6 pushes). Upstream's runtime owns submodes 0..2 and draws the edges
  in that upper pass, so the pillars over the film are 3.1's design; the user asked to hide
  them during the film, so `TopScreenVisionsRuntime` now reports the list as drawn (which is
  what makes the dispatch set the edge geometry) for submodes 0 and 1 only (visions runtime
  test: the film's upper pass still runs its five calls, `TakeUpperDrawn()` is false); (3) the
  HD textures: the lists are guest-drawn native draws, the pack path covers only what it has
  entries for. **Console, release candidate (12/24, user): the pillars are gone during the film
  and the Stone ran at 60 FPS in the last run.** The earlier 19-22 FPS readings came from the
  black room on 0.3.5/69 (also a profiled build, so profiling alone does not explain the
  change) and from the list screenshot on the off-PGO test build `94df2a1d`. Why the candidate
  holds 60 is not established (candidates: the visible list changing what the game waits on,
  or a loading transient in that earlier screenshot; nothing measured), so the notes make no
  performance claim about the Stone. HD textures: the pack in use is Henriko Magnifico's 4K
  pack v5.0.0
  (Citra-style `tex1_WxH_HASH_fmt_mip0.png`, hash-matched; its `UI` folder holds 116 files, 53
  of them 256x32 strips); the Stone list showed low-resolution textures, most likely because
  the pack has no images for these panels (inference; the Stone textures' hashes were not
  computed).
- **0.4.0 build 70 release candidate and pre-release audit (12/24).** Built with the 0.3.x
  profile `profile032`: only ONE function's generated code differs from the code it was
  collected on (`FUN_00416f48`, +block `0x0041AB38`, shard_140, plus the dispatcher tables in
  `generated.cpp`), so 255 of 256 shards still take their profile, and
  `-Wno-error=coverage-mismatch` makes the one changed function simply lose its counts. Because
  a profile's file names embed the generated path, the current generation was put under the old
  key's name (`AOT_GENERATOR=a33592eb24`, the old caches kept as `.pre-alias`): the documented
  alias, with a regeneration (the plain alias would compile the OLD cache and fail the product
  audit on the missing 34th block). No console coverage tour was needed. Artifacts
  (`releases/0.4.0`): nro `48aa5a196716`, `deko3d.pack` `756e329640fb`, `deko3d_reference.pack`
  `e9ce19a43b45`, `resources.o2r` `fc862cdf57cb`, built from `44974740` (tree identical to
  `english`), all verified on the card by fresh download (an earlier installer re-read its own
  stale temp file after failed GETs; fixed to delete it first and use `curl -f`). Audit by a
  read-only reviewer over every commit after `2bcde86c`, reading the code and the EUR
  disassembly: **no blockers** (the Visions state machine, the `0x0041952C` upper-transfer
  branch, the #33 hook, the un-skip's net-zero revert, the NX-FPS page writes all hold). Fixed
  in this round (no binary change): `oot3d_top_screen_visions_runtime_tests` added to the
  suite runner's `UNIT_TESTS`, the "Unmirrored Master Quest" reference section (the stick is the
  34th hook since #33; 38 hooks, 34 mirror hooks), the Visions doc (edges not over the film),
  a stale guard comment. **Deferred, would change the binary (post-0.4.0 cleanup):**
  `ResetAfterStateLoad` does not reset `mTopScreenVisionsEdgeGeometry` (stale pillars for one
  frame after a state load made in the Stone menu: the next `0x0041952C` clears it);
  `TopScreenVisionsRuntime::Reset` leaves `mControllerArgument`; the viewport, queue-6, play-sound
  and six-pause-word constants are duplicated between the runtime and the dispatch
  (`oot3d_native_a32_window_guest_pcs.h` has most); `kLowerBackdropDraw` is named for 3.1's
  backdrop but is the submode-3/4 handler; `SaltynxFps::Presented()` and `SaltynxLink::Fps()`
  are never called; `NotePresent` sits inside the present timing window (inflates
  `PresentMs` only while SaltyNX is absent and `TryAttach` retries); the panel's sibling
  button still reads "Reload TopScreen" beside "Save HUD"; `dc445fcd` also carries an
  equivalent restructuring of the grass cover predicate unrelated to its title.
  **Full regression runner** (`tests/switch/run.sh` inside `oot3d-host-tests:local`, 17 min,
  host tree `build-host-english`): 106 passed, 1 skipped (`oot3d_native_audio_tests`), 1
  failed: `oot3d_native_audio_dsp_mix_aarch64`, which needs devkitA64 AND `qemu-aarch64`; the
  host-test image has no devkitA64, and neither it nor the Switch toolchain image
  (`retuned-switch-prep:local`, devkitA64 present) nor the WSL host has qemu, so the script
  exits before building. Environment gap, not a regression: no audio source changed in the
  audited range, and the one audio change of this release (`2c4af39c`, the 60 ms DSP gap)
  shipped in the 0.3.5 work; its DSP digests were NOT re-checked in this round (install
  `qemu-user-static` to close it). The runner also ran the guards (771), the census check, the
  whole-AOT PGO tests and the grass LOD test, all green.
- **Product contract when adding a hook site (again, 12/23):** the pinned closure counts in
  `whole_aot_product_manifest.json` are the third gate an observed-site change must pass (after
  `whole_aot_observed_sites.json` and the regenerated `whole_aot_hook_gates.json`): configure's
  product audit refused the regenerated program ("block count mismatch", "dispatcher entry count
  mismatch") until 162,986/162,977 became 162,987/162,978, exactly what the audit itself
  computes - run `audit_whole_aot_product.audit_product` on the fresh cache to get them rather
  than arithmetic. And note the manifest lives inside `tools/oot3d/native_a32_runtime`, so
  touching it moves the generator cache key once more (one 866 s regen per site-round:
  fork-gen-f86e0ced8d -> 28dc325a3a). Precedents: 29d03751 (47 TopScreen sites), 02006a24 (the
  33 mirror hooks).
- **0.4.0 build side:** version 0.4.0, build 70 (stable channel, the updater compares build
  numbers only); RELEASE_VERSION/RELEASE_BUILD are arguments, nothing to change in the tree.
  PGO: `profile032` no longer applies as-is - the #33 change lands inside
  `tools/oot3d/native_a32_runtime`, so build-fork.sh's generator key moves, a fresh whole-AOT
  cache regenerates, and the old profile's `.gcda` files are named after the old key (PGO=use
  refuses the mismatch by design, checked at configure). `release-fork.sh` requires `PGO=use`,
  so a fresh console generate round is mandatory before the 0.4.0 cut: build-fork.sh
  `PGO=generate` at the new key, play a coverage session on the console (the streams land in
  `sdmc:/switch/oot3dre/pgo/`, 516 gcda once converted for profile032), then the release build
  `PGO=use PGO_PROFILE=<new profile>`. The off-PGO link check (12/23: fork build at the new
  key, product audit green, NRO links) validates the pipeline only - it is not releasable.
  Sequencing: the #52 work lands before the generate round, not after - if its fix adds an
  observed site (another hook round), the key moves again and the profile is thrown away with
  it. Same reason the 0.3.5 profile was collected after the grass rounds settled.
- **0.3.5's console verification of the NX-FPS counter: passed 12/23** (deko3d.txt: session cap
  raised 1 -> 5, block created, "overlays get the frame rate (API NVN)"; Status Monitor read
  21.9 FPS inside the Sheikah Stone room, matching hitches.txt's dt 45.6 ms exactly - the
  counter is live and the room really runs that slow).

## Split-screen rewards, Gohma on the ceiling, linear heap log (issues #76, #77; 2027-01-01)

- **A boss's reward did not reach the other player (#77).** The game gives the stone or medallion in
  the frame that starts the warp (`Item_Give` at `0x003F582C`, then the transition at `0x003F5840`).
  `LanMultiplayer::SyncProgress` returns early while a transition is pending, and the next
  `ProgressSync::Detect`, in the new scene, took the save as its baseline: the gain was never sent.
  A scene change now sends what was gained since the last look (`UnionEvents`: no losses; the new
  scene's own flags left out). A reset, a file load and a savestate still only take the baseline.
  Test: `oot3d_lan_progress_tests` (TestRewardAtSceneChange).
- **Gohma's heart and blue warp on the ceiling (#77).** `BossGoma_UpdateHit` only damages her in
  `BossGoma_FloorStunned` (`0x003E11EC`), but a copied lethal hit ran her death in any action, and
  `BossGoma_Defeated` spawns the warp (`0x5D`) and the heart (`0x5F`) at her height. `PrepareDeath`
  now answers `PendingNativePhase` outside her nine floor actions: the death waits and is retried
  each refresh. No new hook. Test: `oot3d_copied_enemy_hits_tests` (GohmaDiesOnTheFloor).
- **Crash at `0x00371750` (#76): cause not established, now measured.** The three faults in the
  report are uploads to a vertex buffer whose memory is null: the SDK's `glBufferData`
  (`0x002C150C`) returns without an error when its allocation (`0x0044D798`) fails.
  `oot3d_native_linear_heap.h` reads that heap's free list (head `0x005B4FA0`):
  `linear_free_kb= linear_largest_kb= linear_free_blocks=` in each perf.txt window, in the fault
  report, and in the game log at each scene change. A falling total is a leak; a falling largest
  block alone is fragmentation. Test: `oot3d_native_guest_fault_report_tests` (TestLinearHeap).
- **Not solved (#77):** the Deku Tree push block (room 5 has one ObjOshihiki, a supported type; the
  12/07 `ambiguous=1` lines were logged with a player in room 3, which has none in its file).
- **Toolchain image.** The Docker images were gone again. `workshop-OOT/retuned/Containerfile` now
  pins devkitA64 r30 / GCC 16.1.0: the current base has GCC 16.2, whose profile stamp (`B62*`)
  differs from `profile032`'s (`B61*`), so a release built with it would ignore the profile.
- **Area-load audio gap (not changed).** Host audio already has its own thread. DSP frames are
  handed out once per guest refresh (`TakePendingDspAudioFrames`), so a refresh that loads a scene
  for 0.2-1 s makes no sound to play. `config/second_core` moves the sound thread to another core
  but its frames still come from the same refresh clock; closing the gap also needs DSP frames
  paced by real time during a long refresh [INFERENCE, from the code; not tried].
- **HD textures after the originals: fewer repeats.** The saved 0.3.x console logs
  (`oot3d-work/warp-check`): an image takes about 20 ms to decode, Hyrule Field's 136 took 3.0 s
  against a hold of at most 1 s. 1531 of 2729 pack images (56%) were uploaded a second time, their
  surface showing the native texture meanwhile; 6791 of 7243 evictions were textures idle for 1800
  frames (`PicaGlResidency::Policy::MaxIdleFrames`), not the 96 MiB budget. `PicaResources::Evict`
  now keeps idle pack images until the budget needs their room, least recently used first. Native
  textures and substitutions keep the 30 s rule (their count would fill the 4096 image
  descriptors). Memory: `live=` in deko3d.txt `resources` now settles near the budget instead of
  13-60 MiB. A first visit still decodes, and so does what the budget took;
  `config/gl_texture_budget_mb` raises it. Test: `gfx_opengl_pica_residency_tests`
  (KeepIdleEntriesGoOnlyForTheBudget). Console check: `pack images=N (again M` should fall against N.
- **Grass gone while the density slider moves, and late in the next area.** The user (0.4.0): the
  grass pops in and out. Their log (12/24, `deko3d.txt`, frames 12600-13620): each step of the
  slider re-keys every ground, and the one builder worker made every step's grounds in turn: 69
  builds, about 20 s of work, Hyrule Field bare for 17 s. Leaving the field did not stop it: the
  next area spent its whole 1500 ms `grass_hold` and still drew 8 points bare. A density or style
  change and a scene change now drop what is queued (`GrassAsyncPlacementBuilder::DropPending`);
  the one build under way ends and is discarded. The grass is still gone from a change until its
  own build is done (up to ~1 s a ground in Hyrule Field). Every other arrival of that log drew 1-2
  points bare. Test: DropPendingLeavesOnlyWhatIsRequestedAgain.
- **Textures and grass pop in when walking between two rooms: both were keyed by address (01/01).**
  The user on 0.4.1-test.1 (the two changes above): still pops. Clips and log
  (`oot3d-work/grass-pull/run2`), Kokiri Forest, back and forth between rooms 0 and 1: the game loads
  the room again at other guest addresses at each crossing. 77 pack images popped in with `again 0`
  (`PicaTextureKey` holds the address, so the image on the GPU was missed and its file decoded again,
  and copies of one image filled the 96 MiB budget), and every ground was read from the SD card again
  (`loaded 4 in 556 ms, 4 of another address`): ~0.25 s of bare ground.
  - A pack image's key has no address (`PicaPackImageKey`). Native textures keep theirs.
  - With `grass_placement_reuse`, the builder takes the same ground (the stored file's key and
    transform rules) from memory before the SD card (`FindResident`), and `KeptGroundBytes` keeps
    twice the profile's grounds, at least 32 MiB. The grass can still miss the few frames of its copy
    and first cull. Log: `kept in memory N`.
  - Tests: `oot3d_deko3d_backend_tests` (TestSamplerAndTextureKeys),
    ARoomEnteredAgainTakesItsGroundFromMemory. A first visit still decodes and builds.
- **Grass still popped in at the first crossing (0.4.1-test.2, 01/01).** The user's second clip: the
  textures held (0 pop-ins, 77 before), the ground ahead was bare for a moment. Its grounds were on the
  SD card but read only once their room was drawn (`loaded 4 in 244 ms`).
  - `shadercache/grass_placements_v1/scene_grounds` lists the grounds each scene drew, with the
    settings they were made with. Entering a scene, or changing density or style, loads that list into
    memory while nothing requested waits (`PreloadScene`), at most half of `KeptGroundBytes`.
  - A ground in memory is taken by the request itself, in the same frame, not by the worker.
  - `CatchUpCull`: a ground the newest cull does not know is culled at the draw point, waiting at most
    8 ms. Past that it shows a frame later, as before.
  - The list starts empty: the first visit with this build still reads each ground when drawn.
    Log: `preloaded N`, `culled at the draw point N in .. ms`.
  - Test: ASceneVisitedBeforeHasItsGroundReadyAtTheFirstDraw. Console check not done.
- **Grass changed its layout at a room crossing (0.4.1-test.3, 01/01).** The user's clip: at 9.9 s the
  ground is bare for 6 frames (`without a shared placement 6, gaps 1`), then back with other tufts. Two
  rooms each hold the ground around their border in a mesh of their own, and a tuft was seeded by its
  mesh and triangle. In the two stored files (13138 and 22423 tufts), 2020 tufts of the first have
  ground of the second within 40 units; 5 stand in the same spot.
  - `GrassGenerationSettings::WorldAnchored` (set by the Switch profile; off on the PC): one tuft per
    cell of a grid over the world's x/z, more on slopes, seeded by the cell. The minimum spacing keeps
    the tuft with the lower id, not the one of the earlier triangle.
  - Part of the rule version: every stored ground is made once more with this build.
  - The bare frames: the second room's grounds were read at that crossing (`loaded 3 in 226 ms`), its
    first with the list. The first room's ground was missing from the list: a ground was listed for
    the scene known when it was asked for [INFERENCE: asked for before the game named the scene]. It is
    now listed when it is used (`ListGround`).
  - Tests: GroundOfTwoRoomsIsPlantedTheSame, ASceneVisitedBeforeHasItsGroundReadyAtTheFirstDraw.
    Console check not done.

## The settings menu, solo, no longer pauses the game (0.3.5, 2026-12-21)

- User report: L3+R3 gave a black screen with the game paused, and audio
  came back with a click when the menu closed; the same click on entering a
  new area. "Before we would have the menu up while the game is still
  running... why does it also apply in single player."
- Cause (verified): the split-screen shared settings menu (d73c9e79)
  pauses the guests - RunFrame returns through the `SplitScreenMenuPauses()`
  branch before the guest-refresh loop, so the guest's clock does not run
  and the DSP produces nothing. `SplitScreenMenuPauses()` was
  `splitSeats != nullptr && DebugMenuOpen()`, and `splitSeats` exists as
  soon as drop-in split is configured (the console has config/split_screen,
  nobody joined): so a solo player got the shared pause too. The host audio
  stream keeps ~125 ms queued (DesiredBuffered clamped to 4096 frames at
  the console's device rate, setup.cpp: "the console crackled whenever a
  frame ran long");
  with no Submit the queue drains, the stretcher loops the last period and
  fades (the crackle), the SDL queue empties and re-primes ("SDL audio
  queue underrun #N; re-priming", 4 such lines in the console log) - the
  click on resume. Before 0.3.0 the menu was a guest-side pause: refreshes
  and DSP delivery continued, so audio never drained.
- Fix: `SplitScreenMenuPauses()` also requires a joined player 2
  (`splitJoin.Current() != Join::Phase::Waiting`). Solo (drop-in armed,
  nobody joined) keeps the pre-split-screen behaviour: the menu over the
  running game, no black frame, audio continuous. With a real player 2 the
  shared pause stays (one menu edits both games; the seat owner's sticks
  drive it), and the host audio now Flushes when that pause opens, so the
  held note dies in clean silence instead of looping then underrunning.
- Area entry keeps its concealment (the guest genuinely stops producing
  DSP frames for ~0.2-1 s), but the crackle shortened (the user, 12/21:
  "the crackle was a bigger issue, it also happened loading into areas -
  and earlier when the game slowed down without the shaders"): the
  stretcher looped the last ~10 ms period at FULL level for ~40 ms, then
  faded ~80 ms - a long gap heard as a held-note buzz. ConcealFullFrames
  1300 -> 650 (~20 ms) and ConcealFadeFrames 2600 -> 1300 (~40 ms): a
  real gap goes quiet in ~60 ms total; ordinary refresh jitter (under
  ~20 ms) still crosses seamlessly at full level, and the synthetic
  session tests are unchanged (200 ms drops: 0 re-primes; 72% scenes:
  stretch, not conceal). The queue target stays ~52 ms so ocarina
  strumming keeps its latency. Guard pins the numbers.
- The frame-loop pause branch and instance 2's pause keep their guards;
  one new guard pins the joined-player-2 condition and one the concealment
  numbers. The probe's log line now says what actually happened ("the
  games pause" / "go on behind the menu"). 764/764 guards.

## SariaUI song list over the ocarina instruction box (0.3.4, 2026-12-11)

- User clip (Water Temple Triforce spot, Zelda's Lullaby check): opening the SariaUI song list
  with + drew its stones, staff and name box over the game's "Play with ..." box (message
  `0x86E`) and its staff. SariaUI hides that box during continuous play (its `ocarina_input.h`
  site 7, message draw `0x42cba8` USA / `0x0042CBCC` EUR); the port had not taken that part.
- `oot3d_saria_songs.h`: `kSariaSongsMessageDrawPc` (`0x0042CBCC`, the leaf message draw, already a
  `pica_composition` gate, so no AOT gate change) returns to `lr` while the list is drawn this
  frame (`Advance` sets `mListShown`), the message context is `0x005C1878` with class `0x004ED0A0`
  and id `+0xF40 == 0x86E`, and the ocarina owner is active. Result messages (`0x86F`), other
  contexts and the notes are unchanged; the message keeps updating natively. Code words
  `0x0042CBCC/D0` join `kCode`. SariaUI's hidden box during the notes and its rolling recognizer
  remain unported.
- `TestInstructionBoxUnderList` in `oot3d_saria_songs_tests`; 760/760 guards. The user ran the
  preview NRO from the normal install and confirmed the overlap is gone. The gyro drift report
  was withdrawn by the user (no change).

## Released: 0.3.3, build 67 (2026-12-10)

Published as the latest stable (PR #37, merge `55ed2992`; tree identical to the built source
`03ce39a7`). Same release optimization settings as 0.3.2 (PGO `use` profile032, sparse blocks,
folded VFP literals, native VFP, lean stack, dev tools OFF); NRO `123,229,759` bytes, 3,141
shaders / 0 failures. Exact package qualified in `/switch/ootr033` with the user's own settings:
boot with 0 residual A32, 60 FPS in the Water Temple, `0.3.3` stamp, `ZL`/`ZR` song guide with the
HD pack, SariaUI pause drawn, in-app exit and HOME close to HOME, no `hang.txt`; 83 real files
byte-identical. Evidence `~/oot3d-work/release-033/` (`final033-console-verification.json`).

### Fishing Pond pass on 0.3.3

- The user's 0.3.2 logs contain no pond visit; only the historical sessions (incl. window
  256500, 23.87 FPS) exist. Its diff against the fast window 252450: draws per step ~112 -> 220,
  list kwords 24 -> 99 per host frame, `Fishing` draw 1.53 -> 3.82 ms per pass (x17 instances,
  category label flips `prop` -> `npc`), guest 11.94 -> 17.78 ms/refresh. In legacy60 each step
  is two refreshes, so the step costs ~41.6 ms against 33.3: the game runs at ~80% speed and
  interpolation frames are dropped (24 presentations/s).
- 0.3.3 in the private root with the user's current settings (legacy60, Fine, 3x, HD 2x, high
  clocks), child save copy routed to the pond: house 60.0 FPS (9.9 ms), shore/water 60.0
  (10.5-12.1 ms), swimming camera orbit 57.4-60.1 (10.0-11.9 ms). No plateau reproduced.
- Open hypothesis: the heavy draw is the fishing minigame (rod rented, line/lure active), which
  could not be driven remotely. The user will fish on 0.3.3; read their `logs/perf.txt` pond
  windows (scene 0x49) next. Evidence `~/oot3d-work/pond-033/`.

## What was fixed / added

Bugs that kept the Switch from running (they only showed up on the console; Eden hid several):

| Problem | Cause | Fix |
|---|---|---|
| Build without Vulkan broken | DLSS/NGX and iMMERSE/MXAO modules included `vulkan.h` | excluded without `THREE_DS_RECOMP_ENABLE_VULKAN` |
| Crash on startup | `-ffast-math` at link time puts `crtfastmath.o` after `crtend.o` and ld drops the `.eh_frame` terminator; every C++ exception aborted | link with `-fno-fast-math` |
| Crash on startup | devkitA64 newlib's `pthread_detach` returns `ENOSYS` | no `detach()` on Switch |
| Black screen / shader failing | parallel presentation ran GL on a thread without a context | GL context moved to the render thread (`Submit`+`Drain`) |
| Game in slow motion (½ speed) | 60 refreshes/s expected, but 1 per presentation at 30 Hz | up to 4 refreshes per presentation |
| Settings not saving | Horizon FS does not rename over an existing file | old file aside, new file in place, recovery on load (see "Saving a file again on the SD card") |
| Crash with warm-up on a thread | nvc0 contexts share a push buffer without a lock | warm-up on the render thread |
| A crash or power loss while saving could leave a half-written save; a deleted slot was gone for good | the host wrote the save in place, chunk by chunk, with no copy | atomic save writes and rotating backups in `savedata-backups/` (Gustavo's save safety; see "Saves that survive a crash") |
| Game closed when erasing a file on the file select screen | the host's DeleteFile made the save root `sdmc:/switch/oot3dre/savedata` canonical; std::filesystem treats devoptab paths as relative and put the cwd in front, so every delete failed and the game called its fatal-error handler | delete `save root / path`, as OpenFile and CreateFile do (`oot3d_native_a32_ctr_fs_tests`) |

Performance and usability:

- **On-disk shader cache**: devkitPro Mesa rebuilt with the cache patches from centollOS's Wind Waker
  ports (`MESA_SHADER_CACHE_DIR=sdmc:/switch/oot3dre/mesacache`); already-seen shaders
  load in ~12 ms instead of 1–3 s. See `docs/OOT3D_SWITCH_WHOLE_AOT_PORT.md`.
- **Threads**: game alone on core 0; render thread, plan worker and audio with their own role;
  other threads as service (0x3B, cores 1|2), 4 MiB stack (`oot3d_switch_threads.cpp`,
  `--wrap=pthread_create`; policy in `oot3d_switch_thread_layout.h`, A/B in `config/thread_layout`).
- **Render thread** (optional): file `config/parallel_presentation` on the SD.
- **Internal resolution** (optional): file `config/resolution_scale` on the SD with `1`, `2` or `3`
  (absent = 2 on Switch, 1 on PC). PICA targets, depth/stencil, shadows and display
  transfer images become N× larger; viewport/scissor/blits scaled; GPU-only cost. 3 = 1200×720
  (1:1 fit in handheld). On desktop: `TRIAEVUM_GL_RESOLUTION_SCALE=2`.
- **GL post-processing** (optional, all off without the files; read once, GPU only), in
  `config/` on the SD (desktop: variable `TRIAEVUM_GL_<NAME>`):
  `antialiasing` = `fxaa` or `smaa` (same shaders/preset as the PC NRI path);
  `upscaler` = `fsr` (AMD FSR 1: EASU upscales the image N× to the window, RCAS sharpens);
  `sharpen` = `0.0`–`1.0` (linear RCAS strength; with `fsr` the default is `0.2`, `0` disables RCAS);
  `anisotropy` = `2`/`4`/`8`/`16` (only PICA textures with linear filter and mipmaps).
  Order: render N× → AA → EASU → RCAS → window. Top screen only (opaque presentation).
  OpenGL renderer only: deko3d (`config/renderer`) has no EASU/RCAS step, so L3+R3 > Video >
  "Upscaling" is shown disabled there with the note "no effect with the deko3d renderer"
  (`VideoSettings::UpscalerApplies`, `oot3d_video_settings_tests`).
- **16:9 widescreen** (on by default on the console): `config/widescreen` = `0` disables (back to 5:3
  with bars), `1` enables. Only the top-screen target is widened (400→427 logical; 853 px at scale 2,
  1280 at scale 3) and the horizontal FOV grows by the same ratio through the projection hook the PC
  already uses; HUD, menus and text stay in a centered 5:3 frame, as in the PC Vulkan path. Desktop GL:
  `TRIAEVUM_GL_WIDESCREEN=1`.
  - **Menus in widescreen** (`config/widescreen_menus`, on by default; `0` restores the previous
    behavior; desktop `TRIAEVUM_GL_WIDESCREEN_MENUS`): previously only the `Ui` domain (HUD, text, pause)
    went into the 5:3 frame; title screen, file select, name entry and the normal/Master
    Quest choice (`Unknown`/`Scene` domain) were stretched ~6.7%. Now they also go into the frame, via
    PICA state: a viewport that does not cover the presented width (the bottom menu that TopScreen
    relocates, Y 40..360) and an orthographic projection in c0-c3 with square pixels whose geometry
    does not cover the viewport (panels, text, logo). Full-screen fades/washes, frame-copy redraws and
    the atmosphere layer stay stretched with the scene. Perspective 3D models placed in the frame
    whose frustum the hook widened (measured anisotropy = 1/factor) get their viewport widened by the
    same factor around the center, clipped to the frame (so they are not squeezed). Policy and tests:
    `gl_widescreen_menu_policy.h`, `tests/gl_widescreen_menu_policy_tests.cpp`.
- **Touch screen**: read from HID (libnx `hidGetTouchScreenStates`), since SDL reports no fingers
  without a window (deko3d). Touch works where the mouse works on PC (title/file select screen and
  TopScreen's Items/Map/Equipment pause pages). A tap on those pages lands on the element under the
  finger: TopScreen draws the 320-wide lower-screen pages one pixel per pixel on the 400-wide top
  screen at X + 40 (the widened Items grid at X + 63, its sixth column at X + 80), and the touch
  inverts that (`oot3d_top_screen_page_layout.h`, which the page target plans and the widened Items
  draw also read; test `oot3d_native_a32_input_tests`). Until 0.1.0 the touch scaled 400 to 320
  instead, so on the left of the Items page a tap selected the item to the right (first column:
  native X 76 instead of 32). During gameplay a tap on a TopScreen HUD control
  presses the control it pictures while the finger is down: X, Y, Item I (labelled R), Item II
  (labelled L), B, and the D-pad direction of the action icons around the cross (View/Navi,
  Ocarina, boots...).
  Each finger hit-tests where it lands (several fingers at once). The first finger that lands
  outside every control aims by dragging (bow, slingshot, hookshot, first-person view), added to
  the right stick and the gyro like PC mouse aim: `aim.touch_enabled` (default on) and
  `aim.touch_degrees_per_pixel` (default 0.14: half the screen, 640 px, turns about 90°) in
  `oot3d_controls.json`, also in L3+R3 → Controls → Aiming; `aim.invert_x`/`invert_y` apply. It
  feeds the game's gyro, which the game reads only while aiming, so a drag in third-person play
  does nothing. Other fingers outside a control are ignored. Short taps are held until the game
  reads them. While the L3+R3 menu (or another ImGui window) is open, the first finger that lands
  is an ImGui touch-screen mouse: tap buttons, checkboxes, tabs and combo items, drag sliders and
  scrollbars, drag empty space to scroll; the controller keeps navigating. A tap (a finger that
  lifts within 16 px at 720p) always clicks where it landed, however short: the pressed pointer
  holds still until the finger leaves that slop, so a finger rolling as it lifts can't carry the
  release off a small button. A finger landing within 24 px of a window's title-bar X (17 px, under
  2 mm on a Lite) presses the X, which closes the menu as L3+R3 does. That finger never reaches
  the game, and fingers that landed before the menu opened stay out of it. Hit-test, fit and
  ownership: `oot3d_top_screen_hud_touch.h`, `oot3d_top_screen_hud_touch_tests.cpp`; the menu
  gesture: `oot3d_host_menu_touch.h`, `oot3d_host_menu_touch_tests.cpp`.
- **AOT generator**: hot helpers with an inline fast path and cold slow path; per-block LDM/STM;
  PC-relative literals folded; shards without `-ffast-math` (VFP exactness).
- **Block budget** 2048 (was 128) on Switch.
- **On-console profile**: `logs/perf.txt` every 150 frames (ms per phase + Mesa counters).
- **Gyro aiming**: the console's own six-axis sensor feeds the controller motion that devkitPro's
  SDL does not report (`oot3d_switch_motion.cpp`): player 1's Pro Controller, else the right Joy-Con
  of a dual pair (left if only it is connected), else Handheld (the Switch Lite). Player 1 never
  reads a single sideways Joy-Con; split screen's player 2 does (its own controller's sensor, below
  "Player 2's gyro aim"). With `aim.source` `automatic` (the default) tilting the console aims
  in first person; `aim.invert_x`/`invert_y` and the gyro sensitivity apply as on PC, and
  "Calibrate controller motion" (L3+R3 menu, Controls) removes drift. The sensor is stopped out of
  focus and restarted on return (HOME, sleep) or when its data stalls.
  Stick, touch and gyro add up in the same aim; turning with the stick or a touch drag never
  changes how the gyro maps afterwards (it used to invert pitch after ~180° of stick/touch turn).
  The game log's `motion:` line says what happened (below, "Gyro not working (a 0.2.3 test build report)").
- **TopScreen 3.x**: 2.1.1 was removed from GameBanana; the importer now accepts the 3.0, 3.2.1 and
  3.2.2 packages, and the Switch build downloads 3.2.2 and builds the pack itself (below).
- **USA ROM** accepted in the build (the project's own canonical USA→EUR adapter).
- **Input paths** configurable via `OOT3D_OPERATIONAL_<variable>` (previously hardcoded to the author's Windows).
- Original icon for the `.nro` (`res/switch/icon.jpg`).

### Game data from the player's own dump (first launch)

No PC tools are needed for `game/`: copy a **decrypted** cartridge dump (`.3ds` or `.cci`) to
`sdmc:/switch/oot3dre/`, or `code.bin` (decompressed), `exheader.bin` and `romfs.bin` (IVFC, as
`ctr_rom.py` extracts them) to `sdmc:/switch/oot3dre/import/`, and start the game. Before anything
reads `game/`, `main()` calls `RunSwitchRomImport()` (`oot3d_switch_rom_import.cpp`, libnx console
screen), which:

- identifies the revision by the hashes of the decompressed `.code`, the ExHeader and the RomFS,
  exactly as TriAevum's recipes do. Supported: USA Rev 1 (En,Fr,Es), converted to the EUR layout
  with the project's adapter, and EUR (original and Rev 1, plus the project baseline dump). Anything
  else, encrypted dumps and `.cia` files are rejected with the list of supported revisions;
- writes `game/code.bin`, `exheader.bin`, `romfs.bin` and `oot3d_native_process_manifest.json`
  through `*.partial` files, checks the source and output hashes while streaming the RomFS (4 MB
  chunks, never the whole image in memory), re-reads the written files and checks them again, and
  only then replaces the previous files (the old manifest goes first, so an interrupted commit
  imports again on the next boot). `game/rom_import.json` records the source (name, size, time)
  so later boots skip the import; a different or re-copied dump imports again;
- asks afterwards whether to keep the dump (A, the default) or delete it (Y). Logs go to
  `logs/rom_import.txt`.

The core (`oot3d_rom_import.cpp`, standard C++ only) is a port of `ctr_rom.py`,
`input_copy_adapter.py`, `oot3d_region_assets.py` (`oot3d_usa_resources_to_eur_v2`) and
`build_process_manifest.py`. The USA code recipe is compiled in as offsets only
(`oot3d_rom_import_usa_copies.inc`, regenerated by `generate_rom_import_copies.py` from
`input_coverage/recipes/adapters/oot3d-usa-ef210566-copies.json`). Why the USA RomFS differs from
the canonical one: the output is the Level-3 view without the 4 KB IVFC superblock, `message/us` and
`misc/us` become `eu`, `us.qm` becomes `eu.qm`, the hint movies `hint182/186/188` become
`hint183/185/187`, the hash chains are rebuilt and the QM language slots 2/4/6 point at the USA
English/French/Spanish payloads; no payload changes. On the PC, `oot3d_rom_import_tests --import
<dump> <dir>` produced files byte-identical to the PC pipeline's for the USA Rev 1 cartridge in
about 9 s; on the console expect roughly 30-60 s, bound by the SD card.

### HUD textures from the TopScreen mod (first launch)

The HUD and menu art comes from "OoT3D: Single Screen Experience" by M-1
([GameBanana 695893](https://gamebanana.com/mods/695893), CC BY-NC-ND 4.0): it may be downloaded
and installed but not redistributed, so releases never contain it or anything built from it. The
console downloads it and builds `config/atlas_overrides.o3tu` itself, as upstream's Forge does on
the PC (`docs/TRIAEVUM_TOPSCREEN_INSTALLATION.md`). Right after the game data import, before the
launch arguments look for the pack, `main()` calls `RunSwitchTopScreenImport()`
(`oot3d_switch_topscreen_import.cpp`; the libnx console screen, shared with the import in
`oot3d_switch_console_screen.h`, puts stdout and stderr back on exit).

- When the pack is missing, or exists without `config/topscreen_ui_atlas_hd.png` (an install
  from before the HD UI atlas), `game/romfs.bin` exists and `config/topscreen_offer` is not
  `never`, the screen names the mod, its author, page and license and offers **A** download (56 MB) and
  start the game, **B** not now (asked again at the next start), **X** never ask again
  (`config/topscreen_offer` = `never`). For an existing install the text says the download adds the
  mod's HD HUD art; everything is rebuilt from the archive and the old files stay until the new ones
  are written. L3+R3 > Updates > HUD textures > "Offer the download at the
  next start" writes `ask` for players who skipped; it takes effect at the next start.
- A downloads `https://gamebanana.com/dl/1879915` (version 3.2.2; GameBanana redirects to its CDN)
  on a worker thread with the updater's HTTPS code (`oot3d_switch_network.{h,cpp}`: sockets and
  libcurl only while it runs, HTTPS only, certificates checked by the system), to
  `singlescreen_322.zip.partial`, with a progress bar, B to cancel and auto-sleep off. The body may
  not exceed 56,493,832 bytes and is hashed while it streams; size and SHA-256
  (`d07f5ae7…fda31aa0`) must match. The archive is then read for three entries only, the pack,
  the font coverage and the HD UI atlas are built from `game/romfs.bin`, and the download is deleted.
- An official archive the player copied to `sdmc:/switch/oot3dre/` (`singlescreen_322.zip`, 3.2.1's
  `singlescreen_321.zip` or 3.0's `singlescreen_30.zip`; the newest when there are several) is
  verified and used without network or question, and left there.
  With a pack already installed it is only used to add a missing HD UI atlas, and only a release
  that carries one (3.2.x; 3.0's is not pinned, so a 3.0 install is offered the 3.2.2 download).
- Written to `config/`, each through `<name>.partial`, read back and compared, then moved over
  the old file (removed first: Horizon cannot rename over a file): `font_coverage.zip`,
  `topscreen_import.json` (mod, author, page, license, archive/pack/font SHA-256 and the HD UI
  atlas's source and output SHA-256 and scale), `topscreen_ui_atlas_hd.png` and
  `atlas_overrides.o3tu` last, since it is what the game looks for. Log:
  `logs/topscreen_import.txt`.
- Failures leave nothing installed and the game starts as before, without the pack: no network,
  an HTTP error ("the server answered HTTP 404"), a stalled transfer (30 s below 1 KiB/s), too
  little free space, or a different file from GameBanana. If the mod is updated and the link
  serves a new archive, it is cut off at the expected length or fails the SHA-256 check ("GameBanana
  sent a different file than the 3.2.2 release this game knows"); supporting it needs a new
  release with the new pin and, if the layout changed, builder changes. The failure screen offers
  A try again, B start without the textures, X never ask again, and explains how to copy the
  archive from a PC.
- HD font: the runtime loads `font_coverage.zip` from beside the pack
  (`oot3d_native_a32_window_setup.cpp`) and uses it from 480 output pixels high, so the Switch
  (720p) uses it: the mod's 64x64 Latin `ltn16.qbf` covers the native 16x16 glyphs, paired by
  character. Its `sys8.qbf` uses an encoding the pairing does not support and is not imported.
- HD UI atlas: the archive's `SingleScreen_3.2.x/<region>/Emulator/load/textures/<title>/UI/
  tex1_512x256_1FAF9B5B2ADF6038_13_mip0.png` (Azahar's name for `custom_ui01`, 4096x2048,
  7,007,958 bytes, SHA-256 `082582da…d4fde71e`, byte-identical in the EUR, USA and JPN folders) is
  checked, decoded (8-bit RGBA PNG, own zlib decoder), reduced to 3x the native 512x256 atlas
  (1536x768: the HUD is drawn at 3x on 720p) with `azahar_texture_scale`'s area-weighted,
  alpha-aware filter and written as `config/topscreen_ui_atlas_hd.png` (about 1.3 MB). Peak memory
  of the step about 45 MB (the 32 MB decode), 1 s on the PC. The Switch launch passes
  `--topscreen-ui-atlas-hd` when the file exists beside the pack; the window setup decodes it
  (`stbi_load`) and requires a whole multiple of the pack's `oot3d/topscreen/3.0/ui_atlas`, else it
  logs `topscreen: HD UI atlas unused: ...` and keeps the native atlas. The HUD's UI texture
  provider replaces the exact native atlas bytes with it (`ChooseUiCustomTexture`).
- What draws from it: the HUD now draws its 3.x art from `custom_ui01` itself, as upstream's
  `oot3d_top_screen_mod_profile_hud.cpp` does: the four button circles and the A circle, the D-pad
  cross, the ZR/ZL and X/Y/B labels, the View eye/Navi/camera prompt, the L/R tab hints and their
  backings, the Ocarina arrows, the Items "SELECT ?" hint and the D-pad cycle marks. Before, they came
  from the painted `menu_top_parts00`/`menu_cursor00` replacements and the composed 2.1.1
  `menu_atlas`, all native size; those textures stay in the pack (the native touch copies, hearts,
  magic meter and pause pages still use `menu_top_parts00`'s native art). Without the pack's
  `ui_atlas` these elements are left out.
- Core (`oot3d_topscreen_import.{h,cpp}`, standard C++ and zlib, host-buildable): a port of the 3.x
  path of `build_topscreen_texture_override_pack.py` (ZIP reader, Level-3/IVFC RomFS reader,
  ETC1A4/RGBA4/RGBA8 codecs, hash-matched `menu_top_parts00`/`menu_cursor00` replacements, O3TU
  v2) and of `prepare_qbf_font_pack.py`. `oot3d_topscreen_import_tests --build <archive>
  <romfs.bin> <pack> <fonts>` matches both Python tools byte for byte on the real archive: canonical
  EUR RomFS, pack `6e79f87d…22ea7f` (2,949,460 bytes, also p7b's 3.0-built file) and fonts
  `f625baf7…7ed5289`; raw USA Rev 1 RomFS, the same pack and fonts `5be4041b…6d00267`. On the PC
  the build takes 0.03 s after a 0.3 s archive hash. With a sixth argument it also writes the HD UI
  atlas: 1536x768, pixels SHA-256 `f8be9f0e…f807998be`; its coverage (alpha >= 128, reduced to 1x)
  differs from the native `custom_ui01` on 16% of texels (50% upside down: the redraw has sharper
  edges and lighter shadows).
- Without the pack (B, X, or a failed download) the game runs with the game's own HUD art: the
  bridge leaves out the elements drawn from `custom_ui01` (`SetTopScreenUiAtlasAvailable`), and any
  other request for a pack-only profile texture (`oot3d/topscreen/2.1.1/*`, `oot3d/topscreen/3.0/*`)
  resolves to one transparent texel in `Oot3dNativeA32UiTextureProvider::Resolve`
  (`profile_asset_absent`). Before 0.1.1-test.2 the Items hint and the D-pad cycle badges asked
  for `menu_atlas`, the lookup failed with "OoT3D UI semantic is not a native localized texture",
  the UI frame threw and the game closed (logs7, 05/11).
- A fatal error (any exception that reaches `main`) shows the system's error dialog with the
  message and the log's path, then closes the application through AM (`__nx_applet_exit_mode = 1`,
  as Exit game does). Returning to the homebrew loader made it abort (`hbl + 0x3810`, 2001-0106).

### TopScreen 3.2.2 and the mod's HD HUD images (07/11)

- **Download.** GameBanana deleted 3.2.1 (file 1875895: `dl/1875895` now redirects to the mod page)
  when 3.2.2 replaced it, so the console download failed. The console now downloads 3.2.2
  (`https://gamebanana.com/dl/1879915`, `singlescreen_322.zip`, 56,493,832 bytes, SHA-256
  `d07f5ae7a77b83951836d80a000a9625a5e2da52ae0fa262d9b44409fda31aa0`); 3.2.1 and 3.0 zips copied to
  `switch/oot3dre/` still build (the newest is used). The 7,007,958 bytes in the 3.2.1 entry were
  never a download: they are the HD UI atlas PNG's size. Against the archived 3.2 (`dl/1873594`), 3.2.2
  only changes the six `code.ips`; `custom_ui01.ctxb`, `ltn16.qbf` and the PNGs are byte-identical.
  From the canonical EUR and raw USA Rev 1 RomFS, 3.2.2 builds pack `6e79f87d…22ea7f` (as 3.0/3.2.1)
  and HD atlas pixels `f8be9f0e…`, C++ and Python alike.
- **The mod's other HD images.** 3.2 and 3.2.2 ship three Azahar PNGs per region, all byte-identical
  across EUR/USA/JPN: `tex1_512x256_1FAF9B5B2ADF6038_13_mip0.png` (custom_ui01, already imported),
  `tex1_512x256_BB00B25B152582B6_4_mip0.png` (8,970,114 bytes, `1237d061…`) and
  `tex1_128x128_8064FDFB5065B51D_4_mip0.png` (478,849 bytes, `baf550ec…`). The names are Azahar's
  legacy hash (detiled, rows flipped) of the game's own English `menu_top_parts00.ctxb` (hearts, magic
  meter, B label and icon, touch buttons, pause pages) and of `menu_cursor00.ctxb`; TopScreen 3.x leaves
  both CTXBs unchanged, so on Azahar they replace them. The import now also extracts these two, reduces
  them to 3x (1536x768, 384x384; coverage against the RomFS textures 4.3% and 7.8% off, about 47-50%
  upside down, so not flipped) and writes `config/topscreen_hd/<same name>`; the Switch launch passes
  `--topscreen-hd-textures` beside the pack, and the HUD draws an image when Azahar's legacy hash of
  the request matches its name and the player's texture pack has no image of it (the pack wins; while
  it decodes, the image stands in). 3.2.1's images are not pinned (its archive cannot be checked).
  "HD art installed" is now the atlas plus these images (`HdArtInstalled`): older installs are offered
  the download again.
- **Identity of overridden textures.** This port's O3TU rewrites `menu_top_parts00`/`menu_cursor00`
  (the 2.1.1 sprites in their 2.1.1 rectangles), and the HUD looked texture-pack images up by the
  rewritten bytes (English `menu_top_parts00`: legacy hash `6C570A11…` instead of the game's
  `BB00B25B…`), so neither HenrikoMagnifico's nor the mod's image ever applied: hearts (lavender empty
  hearts), the B label and the cursor kept the game's 1x art. The UI texture provider now names the
  request after the game's own bytes (decoding them too for formats 5 and up), while the override's
  pixels stay the stand-in.
- What the screenshots on the mod page show: the Kokiri Forest one (blue-grey empty hearts, white
  D-pad outline) is the HD art (custom_ui01 HD atlas and the `BB00B25B` image); the Epona one (lavender
  hearts, dark D-pad outline with tick marks) is the 1x art (the native `menu_top_parts00` and the 1x
  `custom_ui01` rect 3 (385,108,29,29)). The D-pad's centre is transparent in both; its colour is the
  scene. The archive has no other art sets: only `<region>/<Emulator|3DS Hardware>`, no optional
  folders; "Project Restoration HUD style" is a layout option of the mod's code, drawn from the same
  atlas (the port offered it until hud18, see "HUD: Restoration removed, R/L labels, no press
  motion"). Item icons and rupee digits (`num_all00`, legacy hash `FABD759BB95C1C6A`) have no image in the
  mod; a texture pack that has them (HenrikoMagnifico's does) applies as before.

### HUD: Restoration removed, R/L labels, no press motion (hud18, test.10 report)

- **Restoration HUD removed.** Its layout was wrong (report). L3+R3 > HUD has no layout choice; the
  `TopScreenHudLayout` enum, `TopScreenUiConfig::HudLayout`, the ZR+X/ZR+Y chords
  (`TopScreenExtendedInputFrame::RestorationLayout`, its X/Y fields, the X/Y slot suppression), the
  Item I/II placements and counters under ZR, the I/II labels, the right-lane A button and the
  untappable Item I/II lanes are gone, and so is `config/topscreen_ui.restoration.example.json`. A
  saved `"hud_layout"` (normal or restoration) is still read and ignored, so an old file loads and
  draws the Normal HUD; the config no longer writes the key, nor does the summary JSON.
- **Labels R/L.** The Item I/II lanes said ZR/ZL, but on the Switch the items are on the physical R/L
  (ZL/ZR do the game's Z-target/shield; `ConnectedPhysicalDeviceManager.cpp`). Neither
  `custom_ui01` (HD atlas; yellow labels A, ZR, I, II, ZL, X, Y, ZL, B, START, SELECT) nor the game's
  own `menu_top_parts00` has an R or L label; the atlas's white R and L are text-font letters of
  another style. So the lanes draw the second letter of the existing labels: the R of ZR (rect 15,
  from x +7.625, 7.75 wide: the R and its outline start at HD column 61 of 128, the Z ends at 60)
  and the L of ZL (rect 14, from x +8, 6.375 wide), 16 high, at the label's 1:1 atlas scale, each
  centred where its two-letter label was (x 372 and 347.7; y 31 and 55). Same art, colour and
  outline as X/Y/B (`BuildTopScreenTouchLabelsGeometry`). Controls are not swapped.
- **Press motion.** Report: R moved the ZR circle and the Y circle, L only ZL, X/Y/B/A never. The
  2.1.1 logic lowered a lane by 2 px while its PauseTouchButton field (+0x4C X, +0x50 Y, +0x44
  Item I held, +0x48 Item II held) was set or ZR/ZL were held, and the item icons read those four
  offsets by item region (0 Item I, 1 X, 2 Y, 3 Item II) instead of by lane, so lane 2 (Item I,
  ZR) moved region 2, the Y item; ZL's lane 3 matched region 3. X/Y never moved because nothing sets
  +0x4C/+0x50 from a button. No HUD element moves on a press now: `ReadTopScreenTouchDynamicState`
  reads only the fade, and the circles, labels, icons and counters take no offsets. Not a
  Restoration leak: it was in Normal.
- **Tests:** `oot3d_top_screen_mod_profile_tests` (saved `hud_layout` loads, R/L label rects and
  centres, ZR/ZL use Item I/II alone, icons and counters stay put with the X press field set),
  `oot3d_top_screen_hud_touch_tests` (Item I/II lanes take taps, every icon in one circle, labels
  over icons), `oot3d_top_screen_item_dispatch_tests` (ZR leaves the X/Y slots native). Guards
  `hud18: …`.

### Fixes from upstream after beta.1c (07/11)

Triage of the 125 commits that upstream `coccofresco/TriAevum` `main` (`8f69a26f`, 22/10, GPL-3.0-or-later)
has after this fork's merge base with it (`23eac6b`, beta.1c r12). Ported commits are cherry-picked with
`-x` (the source sha is in each message).

**Ported**

| Upstream | Here | What |
|---|---|---|
| `657e3d0f` (#104) | `bcf1f8ad` | The process faulted shortly before the end credits: the game invalidates DSP-shared buffers with dsp::DSP command 0x14 (header `0x00140082`), which the host left unserved (`TRIAEVUM_HOST_REQUEST_UNSERVED … detail=0x140082`). FlushDataCache (0x13) and InvalidateDataCache (0x14) are now validated and acknowledged like their gsp::Gpu counterparts (guest memory is coherent on the host). Test: `oot3d_native_a32_ctr_host_tests`. |
| `034405bd` | `faf59da1` | Leaving a hint-stone vision closed the game: when the running guest thread called ExitThread and no other thread was ready, `NativeA32Process::Run` reported Terminated although the others only waited, and the window loop (`oot3d_native_a32_window.cpp`, `oot3d_native_a32_window_frame.cpp`) ended. Run reports Waiting until every thread has exited (`ResolveStoppedThreadRunKind`). Tests: `oot3d_native_a32_process_tests` (`TestStoppedThreadRunKind`, `TestThreadExitWhileOthersWait`). |
| `e6f2ff67` | `153207ec` | Diagnostics only: "renderer reached guest state while the guest was running" names the access (memory read/write, raw copy, PPF interrupt, deferred writes). |

Both fixes have guards in `tests/switch/test_bug_guards.py`.

**Already in this branch**

- `a4582abb` (one log per launch, null grass ActiveRects) as `05e09969`; `cf84b46b` (#80, SELECT opens
  Save/Quit) as `06885227`.
- `5704e15a` (#89, dungeon map floors take the D-pad and stick): fixed here on 04/11 (`311d8fd7`) the other
  way round: `PauseDungeonMap_HandleCursorInput` (0x00442F38) is not intercepted at all, so the native floor
  and item navigation always runs (guards forbid the hook). Upstream re-intercepts it only to keep B with the
  mod; nothing observed here needs that.
- `68d527c6` (#73, texture packs replace the TopScreen HUD textures): this branch's own `7f943738` (and the
  07/11 HUD identity work above) lets packs reach the HUD.

**Not ported**

- SingleScreen 3.0/3.1 source port and its follow-ups (`5acf8138`, `14edc1eb`, `1c4e9f06`, `ecda6605`,
  `898dfd11`, `379276ac`, `b0ca70f9`, `be6bf208`, `f181ec69`, `ac63eb21`, `54fe8edf`, `10366406`,
  `46ce35d4`), Roll Dash (`4b88e124`, `a3eeb1e2`), the Navi
  hat redirect (`5b34bd61`, `3c2ed0f3`), the vision lists on the upper screen (`0046239c`) and Ocarina
  Reframed (`f7b5637f`, `96fb3438`, `98a1f30a`, `669e7f98`): large features on code this branch does not
  have (its TopScreen is the 2.1.1 port with 3.x art). The fixes in the list only repair that code. A
  port of the 3.x profile would be its own project. Five of the 3.0 HUD fixes were ported on 08/11
  (see "SingleScreen 3.0 HUD fixes from coccofresco").
- Grass default rules 26 and 27 (`186b1a00`): the Switch grass reads the same rules
  (`triaevum_product_graphics.inc`), but this adds grass on two more surfaces, so it costs GPU time on the
  console. Worth a measured round of its own.
- Fixed x2/x3 interpolation samples (0.5, 1) instead of (0, 0.5) (`830902e7`): this branch's fps60 path
  relies on alpha 0 being the exact previous game frame (`config/interp_exact_step`,
  `config/interp_carry_unmatched`), so the change needs its own design and test.
- Input-latency work for the PC's SDL/swapchain presentation (`9299fc31`, `2af66a68`), the PC window
  (`c9b6e000`), the clang 22 developer build (`d8df14f8`), diagnostics for PC investigations (`4a8709dd`),
  the file-select environment identity (`9be3444d`, `7d19ce99`), the in-game settings menu and photo mode
  (`91a06ca5`), the Link remodel overlay (`9c90abb9`).
- PC-only renderer and tooling: Vulkan/NRI and Vulkan PICA (`b830df28`, `cf2eaca3`, `7943a0a0`,
  `b43f76a2`, `e91ee5e4`, `80d9a50b`, `45d542e2`, `1c07ff0c`, `7541876c`), shadows (`3d5e2ae1`), the
  Enhanced shader corpus (`4d7febdf`, `cb8c5665`, `c958bb01`, `dace75f1`, `3d786374`, `0952b590`,
  `c2ffa2d4`, `a0b3a838`, `e2f2ffa3`, `e71efe89`, `4f7250d0`, `fbcd5c6a`, `8247e9b2`, `58815b7f`,
  `50a399d2`, `2e161cf4`), the GPU grass (`d277df25`, `cc4ebfe7`, `72514cea`, `da1177dc`, `eb5857b8`,
  `589de532`, `74ef7bdc`, `8e84f519`, `5a4bdd4d`, `fd3a3398`, `c34dd7b0`, `14ed0534`, `8d988c02`,
  `eb4a70c1`, `0bdc0f9d`, `3948b846`, `940bc7eb`, `93c2e14d`, `33c9e31d`, `c5707462`, `92412701`,
  `680d148c`, `4963cc1e`, `2ebf9eec`, `28b21c0b`; the Switch grass is its own deko3d path), reflections and
  MXAO (`b20ff67e`, `ef7dbb28`).
- Windows, Forge, release, AppImage, docs and licence files (`eb1aef24`, `0947435e`, `f048fc2a`,
  `f637990e`, `5701149a`, `8ab04c75`, `d67c7e7b`, `d78398ed`, `da5bec5d`, `7655c7b4`, `399ef12e`,
  `32855408`, `a4b881da`, `1ec489b8`, `c291e707`, `17218b0c`, `0d1c5637`, `a56f9649`, `f3524220`,
  `13a95dcc`, `16befec8`, `e53ac808`, `a741eda6`, `6fed40ae`, `48590372`, `8f69a26f`) and the merge
  `b9f248bb`.

### SingleScreen 3.0 HUD fixes from coccofresco (08/11, 0.2.0)

coccofresco compared upstream's SingleScreen 3.0 port with the original 3.0 mod running in Azahar on
17/10 and fixed what differed (upstream `main`, GPL-3.0-or-later). These are his findings and his code;
the commits keep his authorship (`git cherry-pick -x`). Each message says what was adapted here, because
this branch has the 2.1.1 HUD with 3.x art, not upstream's 3.0 profile.

| Upstream | Here | What the player sees |
|---|---|---|
| `fc5ddfa6` | `58d2b998` | The D-pad cross takes 3.0's group alpha (0x005CCF6C): the first visible R/L item lane, else 0.3 while Link has a nested owner, else 1. Ported: the cross only. Not applicable here: the View Model and picker parts. |
| `5da8aa7c` | `d8fde56a` | The A ring is 32 px like the B circle, not about 36 px; the action text ("Check", "Faster"…) takes 0.68 instead of 0.95; in alternate HUD mode 1/4 the text is hidden. It is still centred on (288, 24). Not ported: button-group size/offset (no such option here) and the developer entrance warp. |
| `d8ffc8f1` | `be368d28` | The B item icon and its ammo digits are drawn above the B circle; before, the circle's translucent fill washed them out (most visible on Epona against the sky). At the Quest draw the native quads near (248, 24) are copied for the host HUD and moved off screen. |
| `6f478bcc` | `374ca6ef` | No lower-screen controls (circles, rupees, D-pad) during cutscenes or while Link takes out the ocarina: the HUD gate adds Gameplay_InCsMode (0x0037577C), as 3.0's 0x005DA570 does. Not ported: the pause-title skip at 0x0042B9F4 and the scene-dim branch at 0x0041EB40. |
| `94b293ea` | `4ab3b31f` | D-pad icons without a lane alpha of their own (boots, tunic, sword…) and their cycle marks take the same group alpha; on Epona the boots are half transparent as in 3.0. |

- **Not ported: `ac63eb21`** only corrects the Quest-draw exit from `6f478bcc`, which is not ported.
  That exit and the dim branch add whole-AOT control-flow exits on the pause path. Upstream had not run
  them in the product build, and the window setup here differs. For a release they are cosmetic: the
  "ITEMS"/"GEAR" title during the pause opening, and an undimmed Save page.
- **Later upstream commits:** none of them reverts or changes these fixes. `0046239c` only adds to the
  list of the dim branch, which is not ported.
- **Prelude of Light report (Gustavo's notes, 06/11):**
  - None of the five fixes touches the START open gates (`TopScreenPauseTransactionRuntime::ReadOpenGates`
    and `Begin`, `native_game_runtime/oot3d_top_screen_pause_transaction.cpp`). The only upstream commit
    on that file since the merge base is `cf84b46b` (#80, SELECT opens Save/Quit), already here.
  - `6f478bcc` adds one more reason to hide the HUD, the cutscene mode; it does not remove any.
  - `5da8aa7c` changes only the size of what the 330–398 / y>150 branch moves to (288, 24); a B icon in
    that region would still land on the A.
  - `d8ffc8f1` copies the B icon only while the HUD gate is open, so it does nothing in the reported state.
  - These are code readings, not a reproduction.
- **Tests:** `oot3d_top_screen_mod_profile_tests` (cross alpha, A normalization and hidden label, B copies,
  cutscene gate, D-pad group alpha). Guards: the seven under "coccofresco's SingleScreen 3.0 HUD fixes".

### Saving a file again on the SD card (08/11, test.12 report)

- **Symptom:** saving a setting showed "cannot replace TopScreen UI config: File exists". This
  happened with L3+R3 > HUD > Save TopScreen, and with L3+R3 > Controls > Save controls after a
  camera or C-stick change. The HUD, camera and C-stick settings were not saved.
- **Cause:** every writer writes a temporary file and renames it onto the real one. POSIX and Windows
  replace the old file in that rename; Horizon's FS (the SD card) refuses with `EEXIST` ("File
  exists"). `ed3e6418` (04/11) taught the controls, dev warp and save-state writers to remove the old
  file and rename again, and `8e68d030` did it for `Ship::WriteConfigFileAtomically`. The TopScreen
  UI writer (`SaveTopScreenUiConfig`, `config/topscreen_ui.json`, from the public snapshot `034820ca`)
  was missed. The release ships that file, so its first save already failed. "Save controls" writes the
  controls first, then the TopScreen file, so the controls were saved and the camera/HUD settings were
  not. The renderer cache writer (`WriteCacheFileAtomically`) had the same gap.
- **Fix:** one replace for every writer, `ship/config/FileReplace.h` (header-only, so the small
  controls and TopScreen libraries use it without the ship runtime). `ReplaceFileWithTemporary`
  renames first. If that fails with `EEXIST`, it moves the old file to `<file>.bak`, moves the
  temporary into place, then deletes the backup. If the second move fails, the old file goes back.
  It is used by `SaveTopScreenUiConfig`, `SaveNativeControlConfig`, `Ship::WriteConfigFileAtomically`
  (settings, dev warps, game language, save-state preferences, environment profiles, PBR descriptors)
  and `WriteCacheFileAtomically`. On Windows the existing `MoveFileExW` paths stay as they were.
- **Cut-off save:** if the console loses power or the game is closed between the two moves, the file
  is missing and its `.bak` holds the last complete version. Before reading, each loader calls
  `RestoreInterruptedReplace`, which moves the `.bak` back when the file is missing. The loaders that
  do this are start-up (TopScreen and controls, before the existence checks), `LoadTopScreenUiConfig`,
  `LoadNativeControlConfig`, `Ship::Config::Reload`, dev warp, game language, save-state preferences
  and `LoadSceneEnvironmentFile`. The setting being saved at that moment is lost, and the one before
  it stays. PBR descriptors are found by the texture-pack scan, which does not restore them: after a
  cut-off PBR save the `.json.bak` sits beside the missing descriptor, to be renamed by hand.
- **Unchanged:** save states (`ReplaceStateFile`), the ROM and TopScreen imports, the updater, the PGO
  dumps and the grass and PICA caches already remove the old file and then rename, or move it aside
  themselves, so they work on Horizon.
- **Test:** `oot3d_config_file_replace_tests` (Linux host) defines its own `rename()`.
  libstdc++'s `std::filesystem::rename` calls it, and in Horizon mode it uses `renameat2` with
  `RENAME_NOREPLACE`, so a rename onto an existing file gets `EEXIST` like the console. The test
  checks that the old single rename fails with "File exists". It then saves twice through the
  TopScreen, controls, Ship config and cache writers, makes the move aside and the move into place
  fail, and loads after a cut-off save. Guards: `11/08` in `tests/switch/test_bug_guards.py`.
- **Console check:** in L3+R3 > HUD, change the HUD scale and press Save TopScreen twice. Then, in
  L3+R3 > Controls, change a free-camera option and press Save controls. No error should appear, and
  both changes should still be there after a restart. `sdmc:/switch/oot3dre/config/` should have no
  `topscreen_ui.json.bak`, `topscreen_ui.json.tmp` or `oot3d_controls.json.bak`.

### Saves that survive a crash (Gustavo's save safety, ported 11/08)

Ported from GustavoHenriqueRocha/TriAevum-Switch `47c00ee2` and `699144ae` (with their
prerequisites `8a5ec74e`, GetFormatInfo/FormatSaveData, and `d6c0b894`, ExtSaveData). His research
note is `docs/SAVE_SAFETY.pt-BR.md`; the code is `oot3d_native_a32_ctr_save_safety.{h,cpp}`.

- **Before:** the game's save went straight into `savedata/save0N.bin` in 1 KiB pieces. A crash or
  power loss in the middle left a file half new, half old. Erasing a file slot removed the only copy.
- **Atomic writes.** The first write of a save file copies it to `<name>.triaevum-tmp`, and the
  game's reads and writes use that copy. The save is installed when the last handle that wrote
  flushes or closes, or when the game commits the archive (`ControlArchive`, which OoT3D does after
  every save). Installing goes `tmp -> <name>.triaevum-new -> <name>`. Horizon refuses a rename over
  a file, so the old file first becomes `<name>.triaevum-old` and is deleted only after the new one is
  in place. A failed write (full SD) is never installed.
- **Recovery** at the first save access of a run (or a save-state restore): a leftover
  `.triaevum-new` is installed, an orphan `.triaevum-old` is put back, and an unconfirmed
  `.triaevum-tmp` moves to `savedata-backups/incompleto-<date>/`. Nothing is deleted.
- **Backups.** Before the first write (or erase) of each file in a run, the previous version is
  copied to `sdmc:/switch/oot3dre/savedata-backups/<YYYYMMDD-HHMMSS>/`. The copy is checked
  (size + checksum) before it counts. An erased slot that was also written in the same run is kept
  as `<name>.apagado`. 20 generations are kept, in the creation order recorded in
  `savedata-backups/.triaevum-geracoes` (the console clock can go back). A generation holding the
  only copy of a file is never pruned, and neither is the newest. `incompleto-*` and `format-*` are
  never pruned. To restore, copy files from a generation folder back into `savedata/`.
- **Space:** a generation holds only the files written in that run: the slot's `save0N.bin`
  (5340 bytes) and often `system.dat` (34 bytes). 20 generations is about 110–220 KB of data. On
  exFAT every file takes a whole cluster (128 KiB on large cards), so allow up to ~5 MB.
  [INFERENCE: cluster size from the SD format, not measured.]
- **Format:** a FormatSaveData moves the folder to `savedata-backups/format-<date>/` instead of
  deleting it. An existing save without `.format` (all OoT3D saves) reports a synthesized format
  (`TRIAEVUM_FS_SAVE_ADOPTED`) instead of NotFormatted. [INFERENCE: OoT3D never formats; Gustavo's
  note says no OoT3D path changes.]
- **Save states:** open save files and archives are stored relative to the save folder
  (`file_path_base`/`root_base`), so a state restores with another save folder. States from test.15
  and earlier (absolute paths) still load. The journal belongs to the run, not to the state: a restore
  keeps the pending writes and backups and forgets writer handles the state does not have. A run
  that starts by loading a state runs the recovery first.
  The snapshot restores the title's active file number and quest from guest memory. It does not
  load or overwrite a normal save file. Save/load notices and `logs/oot3d_native_game.log` show
  the captured or restored quest and file slot while in gameplay.
- **This branch:** no per-title save folders (english runs only OoT3D); DeleteFile keeps
  `bce4b02e`'s per-component walk after Gustavo's lexical check; `TRIAEVUM_SAVE_*` lines also go to
  `logs/oot3d_native_game.log` (stderr is a null device on the Switch), with one
  `TRIAEVUM_SAVE_BACKUP <file> -> <copy>` per backed-up file. On-disk names are Gustavo's, so an
  SD card used with both builds shares one backup history.
- **Updater and release zip:** the updater refuses any `savedata*` or `savestates/` path in a
  `release.json` (`IsManagedInstallPath`, `oot3d_update_release_tests`). It writes only the listed
  runtime files, as before. The ROM and TopScreen imports write only `game/` and `config/`.
- **Tests:** `oot3d_native_a32_ctr_fs_tests` (26 cases: 24 of Gustavo's as they are, his title-folder test cut to the sibling paths, and our slot-erase test; his two system-archive tests are not taken), `oot3d_native_a32_ctr_host_tests`
  (the old write-through check now runs after Flush), guards `11/05` in `tests/switch/test_bug_guards.py`.
- **Console check:** save in game (any slot). `sdmc:/switch/oot3dre/savedata-backups/` now has a
  dated folder with the slot's previous `save0N.bin`. The game log has `TRIAEVUM_SAVE_BACKUP`.
  `savedata/` has no `*.triaevum-*` files. After an OTA update, both folders are unchanged.

### RomFS mods: Link models and other asset mods (11/09)

Files the player puts in `sdmc:/switch/oot3dre/mods/<name>/romfs/` replace the game's RomFS files
of the same path, as Luma's LayeredFS does on a 3DS. Example: Vanilla+ (Link remodel 1.9 by
HugAMuffin, GameBanana 705890) is `mods/vanilla_plus_link/romfs/actor/*.zar` and
`mods/vanilla_plus_link/romfs/misc/menu_link.zar` (26 files). The port ships and downloads no mod
content (the Link mods on GameBanana are CC BY-NC-ND 4.0).

- **Runtime (upstream coccofresco/TriAevum `9c90abb9`):** `oot3d_native_a32_romfs_overlay.{h,cpp}`
  and its tests, the CTR host hunks (`RomFsServiceViewSize`, `RomFsBackingFile` reads through the
  overlay), `--romfs-overlay` and the window setup. An O3RO v1 overlay never moves the base bytes:
  only each replaced file's 16-byte payload offset/size field in the Level-3 file table changes, and
  the payloads are appended 16-byte aligned after the service view. Every patch carries the
  original bytes, checked against `game/romfs.bin` when the overlay loads. Upstream's Forge half
  (Python, downloads) is not taken; nothing under `tools/oot3d/native_a32_runtime` changes.
- **Switch differences:** `--romfs-overlay` keeps `sdmc:/` paths (like `--controls-config`). An
  overlay that does not load is not fatal: the game starts without mods and the log says
  `romfs mods: overlay rejected, starting without mods: ...` (upstream stops with an error).
- **Composer (`oot3d_romfs_mods.{h,cpp}`):** a start-up step after the HUD texture import. Mod
  folders apply in name order; a later mod's file wins over an earlier one's (logged as
  overridden). Paths match the view the import made: a EUR dump keeps its IVFC image (view at
  0x1000), a USA dump became a converted view at 0 with `message/us`, `misc/us` renamed to `eu`
  (`us.qm` → `eu.qm`, three hint movies renumbered). A USA mod's path goes to the name the EUR
  game reads (11/10, below). Ignored, with a reason in the log: files the
  game's RomFS does not have (adding files is not supported), `exefs/` and `*.ips` (the game's code
  is compiled ahead of time, a code patch cannot apply), files outside `romfs/`, empty files and
  files over 64 MiB. The output is `game/romfs_mods.o3ro` and its receipt `game/romfs_mods.json`
  (every file under `mods/` with size and mtime, `romfs.bin`'s size and mtime, the view, and the
  report): an unchanged start reuses the overlay. `game/romfs.bin` is never written, so the
  import's start-up check (`ImportIsCurrent`, sizes and receipt) is unaffected.
- **Option:** L3+R3 > Game > Gameplay > "Mods (RomFS)", `config/no_romfs_mods` (present = off; on
  by default). It is read at start-up, so a change applies at the next start. Off, or without a
  `mods/` folder, there is no scan, no overlay and no argument: the launch is 0.2.0's (a leftover
  overlay is deleted when the folder is gone). Rolling back to 0.2.0's NRO ignores both files.
- **Log and boot-status:** `romfs mods: 26 files from 1 mod (vanilla_plus_link), 0 ignored`, then
  `romfs mods: overlay built in ... s (16.1 MB appended, ...)` or `overlay reused`, up to 12 notes
  (renamed, overridden, ignored files), and the window setup's `romfs mods: overlay active (26
  metadata patches, ... appended bytes)`. `boot-status.txt` has `romfs_mods=` `off`, `none`,
  `active:<files>`, `failed` or `rejected`. The panel shows the same summary.
- **Save states** made with other mods (or none) are refused: the guest-visible RomFS size includes
  the appended payloads, and the restore checks it (and rolls back).
- **Shaders:** a mod material whose fragment shader is not in `deko3d.pack` draws with the
  parametric fallback (slower) and the shader is saved to `logs/deko3d_shaders/`; nothing compiles
  on the console. Add those shaders to the pack after a console session with the mod.
- **Memory:** the guest keeps the 3DS's 64 MiB linear heap; mods made for a real 3DS fit by
  construction.
- **Real data (host smoke, throwaway):** Vanilla+ 1.9's 26 files over the converted USA view
  (`canonical-eur-exec/romfs.bin`, offset 0) and over the raw USA IVFC image (`usa-rev1/romfs.bin`,
  offset 0x1000): 26 metadata patches, 16,857,572 bytes appended, 16,859,300-byte overlay file.
  All 26 files read back byte-identical through the overlay, and the other 1918 of the 1944 files
  read back unchanged. Built in 0.02 s and reused in 0.001 s on the PC (the SD card is slower).
- **Tests:** `oot3d_native_a32_romfs_overlay_tests` (upstream's three), `oot3d_romfs_mods_tests`
  (replace, two mods on one file, USA paths on both layouts, ignored files, receipt reuse and
  rebuild, failure, the start-up step), guards `11/09` in `tests/switch/test_bug_guards.py`.
- **Console check:** copy Vanilla+ as above and start. The first start shows "Applying the mods..."
  for a moment; `logs/oot3d_native_game.log` has the summary line and `overlay active (26 metadata
  patches`; Link has the new model. Restart: `overlay reused`. Turn the option off, restart: no
  `romfs mods:` overlay line and `romfs_mods=off` in `boot-status.txt`.
- **N64 models (ReTuned's PAK Importer, not ported):** Ocarina ReTuned converts ModLoader64
  `.pak`/`.zobj` human-rig models by rewriting the body `.cmb` inside `actor/zelda_link_boy_new.zar`
  or `zelda_link_child_new.zar` (`tools/native/player_models/`, Python + NumPy; no native hooks).
  Its code has no licence (only its vendored F3DEX2/N64 texture readers are MIT), so the port ships
  none of it; the README sends players to ReTuned's own importer and has them copy its
  `player-models/<id>/converted.zar` into a mod folder under the archive's name. A replace-only
  mod, so nothing else is needed here.
- **Texture-only Link mods** (Art-Accurate Link, Most Faithful Link, Enhanced HD Link) are Citra
  packs with no `pack.json`, whose defaults (legacy hash, flipped PNGs, no mips) equal the 4K pack's
  `pack.json`. The index keeps the first file per hash in sorted path order (`IndexTexturePack`,
  `try_emplace`), so the pack's `LINK/` beats loose files and lowercase folders; a folder starting
  with `0` sorts first (checked with `std::sort` over `std::filesystem::path`).

### RomFS mods: USA language mods (11/10)

The public Portuguese 3DS translation (v1.2 by E4T and others, a USA mod: `message/us/us.qm` and
`ltn16.qbf`, `menu/01_US_ENGLISH/*`, `misc/us/english/*`, area-name and boss-title textures)
stopped 0.2.1 right after "Applying the mods...": `native A32 dispatch exited unexpectedly: kind=4
pc=0x002C5074 detail=4`, a read of address 4 in `RendererModelResource_Construct`.

- **Cause:** both dumps run the EUR executable. It opens a message's text in the EU language slot
  of `eu.qm` (English 2, German 3, French 4, Spanish 6, Italian 8; picked in
  `oot3d_load_message_resources` 0x00419E18; the lookup at 0x002CD388 tries message 0x600 when
  the slot is empty, then gives up) and the EU menu folder of that language (folder tables such as
  0x004D3D10 are indexed by the slot). A USA `us.qm` fills the US slots 1, 5 and 7 only. The import
  copies them for the game's own file (`AdaptQmTable`), but the composer put the mod's table raw at
  `eu.qm`, so no message had text. Of the three callers of `RendererResourceRecord_BindAttachment`
  (which hands a missing record + 4 to the constructor), the textbox's
  (`MessageContext_PreparePage` → `RendererGlyphMesh_BindResourceAttachments`) matches
  [INFERENCE: the player's log has the backtrace]. The translated `menu/01_US_ENGLISH` files did
  nothing either: a USA RomFS has all nine menu folders (US and EU English identical), and the
  game reads `02_EU_ENGLISH`.
- **Fix (`oot3d_romfs_mods.cpp`):** a mod's `message/us/us.qm` that lands on `message/eu/eu.qm`
  gets the import's copy (1 → 2, 5 → 4, 7 → 6), then German and Italian (a EUR dump offers them)
  take the English text; a table `AdaptQmTable` rejects is ignored ("USA message table the game
  cannot read: ..."). A USA path goes to its EU name whenever the view has it, even when the US
  name exists too: besides the import's renames, `menu/01_US_ENGLISH` → `02_EU_ENGLISH`,
  `05_US_FRENCH` → `04_EU_FRENCH`, `07_US_SPANISH` → `06_EU_SPANISH`; an EU file in the same mod
  wins (overridden note). The log note says "(the name the EUR game reads)". Receipt format 2: a
  0.2.1 overlay is rebuilt at the first start.
- **The translation in game:** it replaces US English only (French and Spanish are the original
  texts), so the player keeps English and gets Portuguese text and menus. Its
  `menu_top_parts00.ctxb` must still be deleted: it now reaches the game's English pause page,
  whose TopScreen HUD art matches the game's own file by hash.
- **Real data (host smoke, throwaway):** the translation over `canonical-eur-exec/romfs.bin`: 112
  files applied, 85 ignored (`scene/fazer/`), 35.9 MB built in 0.05 s, then reused. `eu.qm` equals
  the expected adaptation byte for byte: 2508 of 2510 messages have text in every EU slot (the
  other two have none in any slot), English slot 2 starts "Obrigado por salvar meus filhos". The
  other 111 files are byte-exact at their EU names; the 1832 other files and the 23
  `01_US_ENGLISH` files read back unchanged.
- **Test:** `oot3d_romfs_mods_tests` `TestUsaPaths`: the text each EU language finds, the menu
  folder, EU over US, a broken table. It fails 13 checks on 0.2.1's composer.
- **Console check:** USA dump, `mods/portugues/romfs/` without `menu/01_US_ENGLISH/menu_top_parts00.ctxb`
  and `scene/fazer/`, game language English. The log has `romfs mods: 111 files from 1 mod
  (portugues), 0 ignored` and `overlay built` (not reused, also where 0.2.1 built one); talking to
  anyone shows Portuguese text; the menus are translated. Seen on the user's console with
  0.2.2-test.1 (11/10): the game runs, the file select's Start button reads "Iniciar".

### deko3d is the default renderer (11/11)
- **Before:** deko3d ran only with `config/renderer` = `deko3d`; without the file (or with an empty one) the
  game used the OpenGL renderer, much slower and without the deko3d-only options (grass, Simple shadow,
  per-pixel lighting, the shader pack). The release zip ships the file, so only a deleted `config/` or a
  hand-made install fell back, without a word.
- **Now (`gfx_deko3d_selection.cpp`, `Deko3dRendererConfigSelects`):** no file, an empty one or any other
  first line means deko3d; only `gl` or `opengl` (any case, blanks ignored) chooses OpenGL. No menu writes the
  file. A deko3d start failure is not caught: `GfxRenderingAPIDeko3d::Init` throws (device, shader or
  descriptor memory), and the game stops with a fatal error from `oot3d_native_game.cpp`. OpenGL is used only
  when the file is missing or names `gl`/`opengl` (`Fast3dWindow.cpp`).
- **Test:** `oot3d_deko3d_backend_tests` `TestRendererConfigSelection`.

### RomFS mods: a mod folder without files says so (issue #12, 11/11)
- **Seen:** a player put the Portuguese translation in `mods/ptbr/romfs/` (`actor`, `menu`, `message`,
  `misc`, `scene`, `sound`; the screenshot's path suggests a USB (MTP) copy from a PC) and the game did not
  use it. Their log, three starts in a row: `romfs mods: no file applies, 0 ignored`.
- **What it means:** the scan found the `mods` folder but not one file in it. `ScanMods` kept regular files
  only and passed over everything else in silence: empty folders, entries the console reads as neither a file
  nor a folder, read errors. Folders without their files are what an interrupted copy leaves (the folders are
  made first) [INFERENCE: the player's card was not checked].
- **Change (`oot3d_romfs_mods.cpp`):** the scan keeps a note for a mod folder without any file ("no files in
  this folder (an interrupted copy leaves its folders empty: copy the mod again)"), for an entry that is
  neither a file nor a folder (with the system's error) and for a folder that could not be read to the end.
  They count as ignored (`romfs mods: no file applies, 1 ignored`), each has its log line
  (`romfs mods: ptbr/ ignored: ...`), and with nothing applied the Mods line in L3+R3 > Game > Gameplay adds
  the first reason. They are added after the receipt is written, so a reused overlay does not count them twice.
- **Test:** `oot3d_romfs_mods_tests` `TestUnread` (empty mod folders, the panel line, a dangling link beside
  a mod that applies, a reuse). Not compiled yet (11/11).

### Chamber of Sages slowdown (logs29, 11/10)
- **Report (Switch Lite handheld):** "more slowdowns in the sages realm place". Last session
  (23:09-23:30, Better Link v3 mod): Lighting Per-pixel, **Resolution at 60 FPS Full** for most of
  it (Dynamic in the earlier sessions), Performance mode switched on and off in the scene.
- **`kenjyanoma` (0x44, 25 windows, host frames 52350-56100):** 46.7 FPS on average, 23-34 in the
  worst windows. GPU-bound: `busy_ms` 28-44 against 9-16 in its good windows, `fs_px` 4.5-6.6
  against 3-4, at 3.00 held by Full. The five windows under Dynamic (53550-54150, 2.25) ran 59-60
  FPS with the effects on screen (frame 54000: 3 parametric draws, 1.56M px). Performance mode
  (461 MHz) at Full still fell to 25-27 FPS.
- **Missing texts:** `562dcee0cdaf903f` and `f130a86f197d43a0` on entering (frame ~52400),
  `52aadb8e186857ff` at ~55200: 2-4 parametric draws a frame over 1.4-3.7M px, `fragdepth` 5-10
  (2-3 elsewhere), the logs26 room-14 pattern. `8b0c5080fdbe9298` comes from an earlier session
  (no `deko3d.txt` covers it). All four are in `workshop-OOT/shaders/console-missing/` (43 files)
  for the next pack.
- **Expected [INFERENCE]:** with them packed, the scene holds 60 at Dynamic; at Full 3.00 its
  heaviest moments may still drop (32 translucent draws lit per-pixel over 16-30M px a frame).

### Raw texture copies out of a GPU target on deko3d (player report, 0.2.2, 11/10)
- **Seen:** a cutscene late in the game closed it every time, 18-22 s after loading the save
  (USA, handheld, no mods, sys-clk): `[critical] oot3d_native_game: native PICA copy retention
  failed: rendering backend does not pin native PICA texture copies`, four sessions in a row.
  `hang.txt` holds only earlier stalls that recovered (game thread at `frame_end` for 3-15 s).
- **Cause:** the scene copies a region of a GPU render target into a texture with a raw GSP
  TextureCopy. GPU-backed transfers are on (`deferGpuBackedDisplayTransfers`), so the frontend
  defers the copy to the backend, skips the guest-memory copy, registers a raw copy producer and
  gives every texture over the destination zeros there plus a `PicaTextureCopyReference`
  (`CaptureTextureResources`). Each frame `PinGpuCopyResources` hands the references to
  `SetPinnedPicaTextureCopies`, which only Vulkan implements: the base refuses a non-empty set
  and the session throws. Next in line, deko3d's `PlanPicaTransfer` rejects TextureCopy mode
  (flag bit 3), and nothing raised the copy's PPF (the frame code leaves raw copies to the
  backend's `mPhysicalMemoryComplete`), so the guest would have waited for ever.
- **Fix (`gfx_deko3d_pica_copies.h`, `SubmitPicaTextureCopy`):** a TextureCopy no longer goes
  through the display transfer path. deko3d walks its spans (Vulkan's walk), picks FindColor's
  target among those holding the whole input, reads back the colour rows the encoder samples
  (`PicaTargets::ReadCopyRows`, one GPU wait; see "Cost" below), encodes them with
  `EncodePicaFramebuffer` and keeps the
  destination bytes per `CompletionId`. The real execution (`MaterializeGuest`, a dependency
  flush) writes them into guest memory (`mPhysicalMemoryCommit`) and raises PPF; replays reuse
  the version. `Prepare` fills a texture's copy references from it (`PicaCopyStore::Fill`), so
  the effect samples what the GPU drew. The pin set keeps the versions it names and releases
  the rest. A copy that cannot be captured still completes (logged as `texture copy not
  captured: ...`), leaving the guest's bytes and the textures' zeros: the game never stops on it.
- **Log:** `pica: first texture copy (... bytes in ... spans, ..., ... ms)`, and in `pica (...)`
  `texture_copies=N (reused, failed, sampled, ... ms each, max ...)`: the captures' mean and longest
  time since the start.
- **Not covered:** a destination overlapping a live render target (the GPU target is not
  updated), and copy versions across a savestate restore (textures keep zeros until the next
  copy).
- **Test:** `oot3d_deko3d_backend_tests` `TestRawTextureCopy` (walk, source choice, encoded
  bytes, texture fill, pin release).
- **Seen on the console:** the player who reported it got past that cutscene with 0.2.3-test.2
  (built from `e1198bac`, 11/10).
- **Cost (player report on 0.2.3-test.2, 11/11):** the final boss then lagged badly at each of its
  light attacks. Every new copy version stalled the render thread: `WaitPresentIdle` polled until
  the mailbox present thread had taken the last frame (up to one display refresh), then
  `ReadTarget` made a staging block for the whole target, colour and depth (7 MiB at scale 3,
  720x1280), waited for the GPU, copied all of it out of uncached memory and freed the block,
  while the encoder samples 192,000 of its 921,600 pixels. Now `PicaTargets::ReadCopyRows` has
  the copy engine read only the colour rows `EncodePicaFramebuffer` samples
  (`PlanPicaCopyRowReads`: 400 rows of 720 pixels, 1.1 MiB) into staging kept between copies, and
  the mailbox is not waited for: its present thread has a queue of its own
  (`Device::CreateMailbox`). The other present modes still wait. The encoded bytes are the same
  (`TestRawTextureCopy`). What remains is the GPU wait: a capture still waits for everything the
  frame drew before it. [INFERENCE: the gain is not measured; the player's logs with this build
  give the capture time.]
- **Cost, part 2 (issue #19, build 57, 11/18):** Zelda's flashback copies the whole top screen into a
  texture every frame for its sepia filter and ran at 15 FPS: `texture_copies ... 38.5 ms each`, one copy
  a frame, `pica_submit` ~50 ms, dkperf `gpu_ms` ~70. The capture held the guest (a dependency flush)
  while `dkQueueWaitIdle` drained everything queued before the read-back; dkperf's 70 ms is the span
  between the frame's top and scene-end timestamps around that stall, not GPU work. Now
  `PicaTargets::BeginCopyRows` submits the row reads with a fence, the guest's bytes are deferred to its
  first read of the destination (`PhysicalMemoryDefer`, as Vulkan) and PPF is raised at once;
  `ResolvePicaTextureCopy` takes the read-back before a draw that samples the copy, at a deferred guest
  read, before the next copy, and before resets and shutdown. A refused deferral keeps the eager path.
  Log: `deferred N` and `read-back wait / encode` in `texture_copies`. Remaining cost: the scene before the
  copy is drawn twice a frame (dependency namespace and presentation). The sepia filter itself was the
  missing `frag_8edf3b189196514f` (uber path, one draw per copy), now in console-missing. Test:
  `TestRawTextureCopy`.
- **Retest (issue #19, build 59, 11/19):** clean `spot00` windows still run at 14.09–14.43 FPS (build
  57: 14.23–14.91 FPS, at higher clocks). The shaders are present (`missing=0`, `uber=0`), and 696
  guest copies successfully deferred. The same 1,393 raw-copy calls now capture 1,380 times and reuse
  13, versus 696 captures and 697 reuses on build 57. `pica_submit` still costs 45–47 ms/frame. Before
  changing the copy strategy again, trace completion IDs, pin eviction, replay namespace and the
  read-back trigger to identify why previously reused copies are captured again.
- **Final battle report (#19, 11/20):** the weakest `ganon_demo` window averaged 3.82 FPS and
  262.2 ms of GPU busy time, of which 61.1 ms was opaque rendering; it was not idle waiting
  for the CPU. The next window recovered to 7.77 FPS, still with 128.9 ms of GPU work.
  Separately, the courtyard ran at 11.4–11.7 FPS with 67–70 ms in PICA submission.
  Added precompiled variants from the new logs; sustained finale and copy costs are not
  verified fixed. Retest with the same settings for comparison, or try native lighting and
  a lower handheld render scale to lower GPU load.

### Remember save location (Ship of Harkinian's option, 12/01)
- **Asked:** a player coming from Ship of Harkinian, where *Remember Save Location* spawns a loaded file
  at the entrance of the area it was saved in. OOT3D, like N64, spawns child Link in his house and adult
  Link in the Temple of Time, except in dungeons.
- **Setting:** L3+R3 > Game > Gameplay > *Remember save location* (`config/remember_save_location`,
  present = on; off by default, as in SoH). Applies at the next file load.
- **How:** the first gameplay frame after the file menu (SaveContext `gameMode` `+0x14E4` 2 → 0; a
  game over or a void-out does not pass through it) reads the loaded file's saved entrance (`+0x00`)
  and scene (`+0x7E`) from `savedata/saveNN.bin`, because the game has already replaced the entrance
  in memory. The file is the one picked in the file menu (see *Which file was loaded* below).
  SoH's rule (`z_sram.c`, `Sram_OpenSave`) decides: dungeons, boss rooms and Ganon's areas (scenes
  `0x00..0x1A`, `0x4F`), the fairy fountain (`0x3C`), grottos (`0x3E`) and Link's house keep the game's
  spawn; any other scene warps when code.bin's entrance table (`0x00543BB8`) leads the saved entrance
  to the saved scene. The warp is the developer warp's scene-entrance request (`DevWarpRuntime`,
  `respawnFlag` 0, `FUN_003348E8` trigger 20); age and time of day are unchanged. Product builds now
  compile `oot3d_dev_warp.cpp` and `oot3d_dev_warp_process.cpp` without the F1 panel or warp points.
- **Console (0.2.7 base, Mariko, EUR Rev 1):** two loads logged `matches no single save file`. The
  mismatch log (first differing byte per file) showed the save count `+0x36` going from 0 in the file
  to 1 in memory on load, and Z-targeting `+0x2D` is a setting, so both are left out of the identity.
  Then `save00.bin entrance 0x013D scene 0x60 (table 0x60), spawned at 0x00BB: warp`: the file saved
  on Death Mountain Trail loaded in Link's house and transitioned to Death Mountain Trail.
- **Test:** `oot3d_remember_save_location_tests` (39 checks: SoH's scene rules, file matching and the
  mismatch log, the setting file, and the runtime against a fake guest: one request of the saved
  entrance after the file menu, none when off, none for a dungeon save).
- **What the player sees:** two loads. The game's own spawn (Link's house, the Temple of Time) shows
  for a moment, then the warp's transition fades to the saved entrance. The warp is requested on the
  first gameplay frame after the file menu; the game's spawn has already loaded by then.
- **Master Quest:** the game keeps the three Master Quest files in `save03.bin`..`save05.bin` (slots
  3–5, see *Master Quest without beating the game*), so all six files are read; a Master Quest file
  warps like the others.
- **Split screen:** player 1 only. Player 2's game (`savedata-p2`) has no Remember save location
  runtime: its file loads where the game puts it.
- **Cost (12/01, PR #23 follow-up):** the window creates the runtime the first time the option is on
  (`RememberSaveLocationService`); off, nothing is read from the guest each frame. On, it watches the
  file menu from then on, so turning it on mid-game catches the next file load; turning it off drops
  the runtimes, and a warp requested for a load in progress with them.
- **Release:** a `TRIAEVUM_DEVELOPER_TOOLS=OFF` build reports `developer_tools` 0 in `--product-info`
  (`TRIAEVUM_PRODUCT_DEVELOPER_TOOLS`) and compiles neither the F1 panel nor the
  `TRIAEVUM_DEVELOPER_TOOLS` define. Its warp runtime has an empty path: no `developer-tools.json` is
  read or written, and the `TRIAEVUM_DEV_WARP` stderr report is written only by a runtime with a path.
- **Test (follow-up):** `oot3d_remember_save_location_tests` (49 checks: the 39 above, and the window's
  gate: no guest read while off, on mid-game then a Master Quest slot's load warps, off mid-load
  leaves no warp).
- **Which file was loaded (12/02, 0.2.9 follow-up):** on the player's console, file 3 saved in Hyrule
  Field kept Link's house: `the loaded file matches no single save file ... save00.bin matches,
  save01.bin 0xBC mem 61 file 60, save02.bin matches`. `save00.bin` was an older save of the same
  playthrough (entrance `0x0088`, scene `0x09`, adult, save count 116; `save02.bin`: `0x0185`, `0x51`,
  child, 121): same name, inventory and quest bytes, 24 bytes apart. Copies like this are common, so
  the identity bytes no longer decide alone. In order:
  1. The slot picked in the file menu: SaveContext `fileNum` `+0x14DC` (0..2, OoT3D Randomizer
     `z3D.h` `file_no`; the randomizer's ext save number is `fileBaseIndex + fileNum`, 3 more for a
     Master Quest file, the digit of the `saveNN.bin` the game writes). `saveNN.bin` is that slot, or
     slot + 3, whichever matches the identity bytes; both matching, the Master Quest byte `+0x0E`
     picks.
  2. The only file whose identity bytes match.
  3. Among the matches, the one whose bytes differ least from the SaveContext, one alone closest.
     Left out: what a load changes or can (`kSaveFileLoadChanges`: entrance, time of day, options and
     motion bytes, save count, health, Navi timer, scene, checksum). The player's two files differ
     outside those in age `+0x04`, adult equips `+0x64`/`+0x68`, current equips `+0x80..0x8A` and
     `+0x13C0..0x13CC`.
  4. The first match when every match was saved at the same entrance and scene.
  Otherwise the spawn is kept, the log naming `fileNum` and each file's first differing identity
  byte. The success line names the file and how it was found; the player's file 3 now logs
  `remember save location: save02.bin entrance 0x0185 scene 0x51 (table 0x51), spawned at 0x00BB:
  warp (the file picked: fileNum 2, 2 of 6 files match)`. The files are read from the game's own
  `--save-data` folder (`sdmc:/switch/oot3dre/savedata`; on PC no longer a guess beside the config).
- **Test (12/02):** `oot3d_remember_save_location_tests` (65 checks): the player's `save00.bin` and
  `save02.bin` embedded (`oot3d_remember_save_location_user_saves.h`), each loaded with the load's
  changes applied, found by its slot and, with no or a wrong slot, as the closest match; file 3's load
  logs the line above and requests `0x0185`. Copies saved at one place take the first; copies saved
  at different places with no slot keep the spawn; slot 1 is `save01.bin` or `save04.bin` by the
  Master Quest byte. No console run of this change yet.

### Fish and Blue Fire purchases crash (#22, 11/20)
- Four faults on build 56 in scenes `0x2F` and `0x30`, all at EUR `0x004C30C0`: the
  player talk action reaches the textbox-close branch and dereferences a null actor loaded
  from `Player+0x172C`. Faults occur with Simple Shadow off. The logs do not establish why
  the actor pointer was null. Do not skip the action or synthesize an actor; a regular save
  just before the purchase would let us compare the same transaction with stock OoT3D.

### D-pad items for child and adult Link (SingleScreen 3.2.2 buttons 6..9, 11/10)
- **Asked:** the Single Screen photos show items on the D-pad. 3.2.2 lets each direction hold
  any item, on top of X, Y, ZR and ZL; the port only had the 14 fixed shortcut actions.
- **Setting:** L3+R3 > Controls > Shortcuts, per age and direction: the new action "Item" and the
  item under it (21 inventory slots: sticks to trade items, the four bottles; never the magic
  arrows, which 3.2.2 refuses at `0x005D15F0`). Or 3.0's way, "Assign any item to the D-pad from
  the ITEMS screen (Hold A)" (the mod's changelog): hold A over an item on the Items page and
  press a direction. The port reads the hovered position `0x00506748` (3.2.2 records it after the
  grid update, `0x005D3358`) through the age's grid (SaveContext `+0x138A` child, `+0x13A2`
  adult, as `PauseItemsPage_CanSwapSelectedSlots`); A over such an item is kept from the game, as
  3.2.2 takes the native A action (`0x0050AF18` bit 0, `0x005D3394`), and the D-pad from the
  cursor while A is held. An item already on another direction of that age moves. The picker
  saves like the menu, with a UI sound; 3.2.2's picker drawing is not ported.
- **Files:** `topscreen_ui.json` keeps only what earlier builds accept, because they reject unknown
  fields and actions and stop at launch (`LoadTopScreenUiConfig` throws in
  `oot3d_native_game_bootstrap.cpp`): an Item direction is written there as `none`, and the slots
  go to `topscreen_ui_dpad_items.json` next to it (`oot3d_topscreen_dpad_items_v1`, slot names
  per age). Earlier builds never read it; a broken one is ignored rather than stopping a launch.
- **How 3.2.2 does it (EUR code with the 3.2.2 patch, `issue8/scratch/eur_sse322.bin`):** the
  D-pad is buttons 6..9 (Up, Down, Left, Right) of `Player_UpdateUpperBody`. Its press scan and
  hold scan end at 6 without a native button; `0x005D2050` then returns the D-pad button (fresh
  presses, not while an arrow is nocked or the pause controller is in states 7..9 or past 11;
  the hold scan keeps the button the held item came from). The slot resolver `0x002C3970` is
  replaced (`0x005D2178`): 6..9 resolve through `0x005D1748`. `Inventory_UpdateBottleItem` is
  replaced (`0x005D05D8`): for 6..9 the direction's bottle slot gets the content, checked against
  the bottle action (table `0x0060DF8A`). The held-item put-away (`0x0034D104`) and the mask
  removal (`0x0034CF78`) keep an item a D-pad direction holds.
- **Port (`oot3d_top_screen_dpad_items.h`, hooks in `oot3d_top_screen_item_dispatch.cpp`):** the
  same six sites. The scan exits (`0x0034D1EC`, `0x0034D268`) set r4 to 6..9 and resume in place;
  the resolver answers 6..9 only to the button a scan exit just chose, called from `0x0034D1F8`
  or `0x0034D274` (its only two callers). The bottle update never runs natively for 6..9, which
  would index the button slots out of range. The rules are 3.2.2's: the slot's item (bottle
  slots a bottle item, trade slots a trade item other than SOLD OUT), the age table
  `0x00506C58`, climbing, hanging, crawling and Epona, the ocarina-only mode (`0x00588EE2`),
  Y/X/I/II all disabled by Link's state, and `0x005CAEC4`'s scene restrictions (bottles, trade
  items, Hookshot, Farore's Wind, Din's Fire and Nayru's Love, all items except the Lens in the
  Treasure Chest Shop; swimming, and deep water where only the Hookshot works from the floor in
  Iron Boots). Aiming from a D-pad bow keeps the arrow chosen. Presses reach the game through
  `TopScreenInputCadence`, once per native update. One addition over 3.2.2: a bottle update also
  rewrites Y/X/I/II set to the same bottle, so an old copy of the content cannot be used again.
- **HUD:** an Item direction draws its slot's item (bottle content, Longshot, trade item) with the
  other D-pad icons, at 0.3 while the rules refuse it (`ReadTopScreenDpadItemUsability`, the same
  rules as the hooks); sticks, nuts, bombs, the bow, the slingshot, bombchus and beans show their
  ammo (SaveContext `+0xA6`) at the icon's bottom right with the NumberGlyphs digits, grey at 0.
  The digits' place and size are the port's: 3.2.2's D-pad drawing is not read.
- **Boomerang and Slingshot:** D-pad item buttons too, as 3.2.2's `0x005D16B0` makes actions 10
  and 11 (the child only, slots 12 and 6). The frame no longer gives them to 2.1.1's direct item
  on button I, whose code is unused for the D-pad until the console confirms the new path.
- **Build:** four new hook pcs (`whole_aot_hook_gates.json`); the sites are already block starts,
  so the observed-sites list is unchanged, but the game code must be regenerated.
- **Test:** `oot3d_top_screen_mod_profile_tests` (`oot3d_top_screen_dpad_items_tests.cpp`: config,
  slot items, rules, scans, bottles; the press scan, resolver, held item and bottle hooks on mapped
  memory, whose code the hold scan and mask hooks share; both files on disk; the HUD's grey and
  ammo; the picker's slot and assignment). Console check: Deku Nuts and a bottle on the child
  D-pad, the hammer and the Hookshot on the adult D-pad; a fairy released and a bug caught from
  the D-pad; Lens of Truth toggled once per press; a bow on the D-pad switching arrows while
  aiming; nothing on Epona or while swimming, and the icons greyed there; the Boomerang and
  Slingshot as a child; hold A on the Items page and press a direction; then start 0.2.2 once
  with the same `config/` to see it still launches.

### Ocarina song menu at ocarina spots, ZR/ZL labels after the swap (playtest, 11/11)
- **Seen:** at the Great Fairy's Triforce and at a stone on Death Mountain the ocarina showed the
  game's "play with ..., stop with B" prompt but not the song menu.
- **Cause:** `ReadTopScreenOcarinaUiActive` was 2.1.1's rule: the menu hides for any ocarina
  action past free play and for the Player's flag 0x01000000, which an ocarina spot sets.
  3.2.2's `0x005CD63C` has three modes and its callers (`0x005D04F4`, `0x005E2D88`) hide only
  mode 1: no gameplay state, teaching and playback (actions 2..27), actions 40 and 42..45, the
  Skull Kid (NPC actor 0x115) at a spot, other actions past 1 and a pending song result. At a spot
  (mode 2) the menu stays. Ported as such.
- **Labels:** the text says L/R for the game's Z-target and shield, which the Switch defaults
  put on ZL/ZR. Controls > Bindings > "Swap shoulders / triggers" moves them to L/R, so the
  text is right; the touch labels then read 3.0's whole ZR/ZL for a lane whose item binding is a
  shoulder (`SetTopScreenSwappedItemLabels`, from the controller bindings each refresh).
- **Test:** `oot3d_top_screen_mod_profile_tests` (spot, Skull Kid, teaching; swapped labels) and
  `oot3d_top_screen_ocarina_tests`. Console check: the Triforce in a Great Fairy Fountain and the
  Death Mountain stone with the ocarina out; the swap, then a Navi tip and the ocarina prompt.

### Joy-Cons reconnected or removed while the game runs (issue #11, 11/12)
- **Seen:** reconnecting the Joy-Cons from the HOME menu while the game ran (after sleep) froze
  the image and the audio (issue #11); removing a Joy-Con froze the whole console until the power
  button was held for 15 s (reported twice). Reconnecting before launch worked.
- **Cause:** devkitPro's SDL (switch-sdl2 2.28.5, `SDL_sysjoystick.c`) compares each open pad's npad
  device type and style set at every `SWITCH_JoystickUpdate`; on any change it calls
  `SWITCH_UpdateControllerSupport`, which for a pad that is not handheld calls
  `hidLaShowControllerSupportForSystem`: libnx's `libappletLaunch` creates the Controllers library
  applet (`appletCreateLibraryApplet` first waits for the launchable event, no timeout), starts it
  and waits for it to close (`appletHolderJoin`, no timeout). That runs
  inside `SDL_PumpEvents` on the game thread (`GfxWindowBackendSDL2::HandleEvents`), with SDL's
  joystick lock held, so the frame loop, and with it the audio feed, stopped. The port never
  launched the applet itself.
- **Fix:** the game NRO links with `-Wl,--wrap=hidLaShowControllerSupportForSystem`
  (`CMake/oot3d/game.cmake`); `oot3d_switch_controller_applet.cpp` returns success without
  launching anything, fills the result with the players HID reports, and counts the request. SDL
  then refreshes its pads as after a closed applet. The input poll writes one game log line per
  poll that finds requests: `controllers: SDL asked for the Controllers applet after a controller
  change (skipped: launching it from the game loop froze the game, issue #11); requests=..
  player1_style=.. player1_device=.. handheld_style=..`.
- **What the player sees now:** the game shows no Controllers applet. Removing or attaching a
  Joy-Con keeps the game running; pair or reorder controllers through HOME > Controllers, which
  the system runs while the game is suspended, and the game reads them when it is back.
- **Other reactions to a controller change, checked:** the six-axis provider stops and starts the
  sensor (`hidStopSixAxisSensor`/`hidStartSixAxisSensor`, one short hid IPC each) only when the
  source changes; Ship's `ConnectedPhysicalDeviceManager` sees no device events after start-up
  (the driver has 8 fixed pads, `SWITCH_JoystickDetect` is empty); `FeedDeko3dGamepad` reopens a pad
  only when SDL reports it detached, which this driver never does. None of them waits.
- **Check [console]:** in game, detach a Joy-Con from the console, attach it again, then reconnect
  the Joy-Cons from HOME > Controllers after a sleep: the game keeps running each time and the log
  has one `controllers:` line per change.
- **Guards:** "reconnecting or removing a Joy-Con ..." in `tests/switch/test_bug_guards.py`.

### Gyro not working (a 0.2.3 test build report, 11/12)
- **Seen:** a player, the same one who reported the Joy-Con removal freeze (so not on a Switch Lite):
  "gyro seems to no longer work on the latest build". No log with motion lines from them yet.
- **Switch Lite, handheld, build 35 (logs38, 11/12):** the gyro works end to end: `sensor=handheld`,
  `start_rc=0x0`, about 200 samples a second, `physical_aim` on every poll, `guest_gyro=on`, and up to
  4933 of 5956 gyro samples a minute reaching the game's ring with non-zero rates.
- **Checked:** the host's motion path (`oot3d_switch_motion.cpp`, `oot3d_native_a32_window_input.cpp`,
  `tools/three_ds/input`, `oot3d_native_a32_ctr_host_hid.cpp`, the control config) is unchanged
  since 0.1.0 except the config file replace (11/08). The 0.2.3 title module differs from 0.2.2's
  only by the 33 Master Quest mirror block starts; the split at `0x00416370` (after `ldrb r0,
  [fp, #0x0E]` at `0x0041636C`, before the flag store at `[r8, #0xA0]` and the call to `0x00417648`)
  translates the same instructions, and its hook does nothing while Unmirrored Master Quest is off.
  No cause in the code; handheld works (logs38), so a log from the reporter's own setup decides [INF: a
  console with detachable Joy-Cons, so detached Joy-Cons or a Pro Controller are the untested sources].
- **Log:** game log line `motion: reason=start|change|interval pad=<SDL pad> wanted=<0|1>
  available=<none|fullkey|joy-dual-left|joy-dual-right|handheld> sensor=<running sensor>
  start_rc=<hidStartSixAxisSensor result> window_s=.. polls=.. wanted_polls=.. samples=<new six-axis
  samples> valid=<polls with a gyro> restarts=<stall restarts> physical_aim=<polls whose aim used the
  physical gyro> guest_gyro=<on|off: the game's EnableGyroscopeLow> guest_ring=<gyro samples written
  to the game's HID ring> guest_nonzero=<of them, not all zero>` (`SwitchMotionLog`,
  `oot3d_switch_motion.h`; enable state and counts come from that player's own CTR host). At the first
  poll, on a change of pad, wanted, available or running sensor, start result or the game's gyro
  enable (at most one a second), and every 60 s while the sensor is wanted or the game's ring moves.
- **Reading it:** `wanted=0` with `pad` other than 0: gameplay reads another SDL pad, which has no
  sensor; `wanted=0` on pad 0: `aim.source` is not a controller-motion source or the controller is
  disabled; `available=none`: HID reports no supported sensor; `start_rc` not 0 or `samples=0` with
  restarts: the sensor does not answer; `valid` but `physical_aim=0`: the aim used virtual motion;
  `guest_gyro=off` while aiming in first person: the game never asked for the gyro; `guest_ring`
  moving with `guest_nonzero=0`: zero rates reached the game.
- **Test:** `oot3d_switch_motion_tests` (TestMotionLog).
- **P2 fault isolation:** `motion: player=2 controller=<joined controller>` records raw six-axis,
  converted, mapped, final and that instance's guest-ring rates, with sensor handle/start results,
  sampling number/attributes, baseline/stale/empty reads, motion ownership and View eligibility.
  Startup/state-change receipts and five-second active windows are bounded; existing reads supply
  the diagnostics. P1/P2 counters and gyro enable state are independent, including savestate restore.
  This corrects telemetry attribution; it does not claim the reported physical aiming failure is fixed.

### Gyro with detached Joy-Cons (player log, 0.2.5, 11/13)
- **Seen:** the player of the 11/12 gyro report sent `logs/oot3d_native_game.log` (sessions 11/08-11/13; official
  Joy-Cons detached, also owns NYXI Joy-Cons; `workshop-OOT/logs/gyro-report/`). Reading note: the counts of a
  `motion:` change line cover the state of the line before it, so `available=joy-dual-left ... samples=0 valid=0`
  is the `none` window before it.
- **Gyro ignored after a hand-over:** every sensor change that went through `none` (detaching the pair: handheld,
  1-2 s of `none`, then a Joy-Con; or a Joy-Con reconnecting) left `physical_aim=0` while the new sensor gave valid
  samples (10:30 0/196 right; 10:54 0/332; 11:56 0/298; 22:08 0/95 left; 10:50 handheld 0 for 4 minutes);
  hand-overs without a gap and sessions launched with the Joy-Cons detached aimed on every poll. Cause: in the gap
  Automatic aim used its virtual pose (`VirtualMotionState::Active`); the next change called `ResetController`,
  which dropped the controller's ownership, and the owner was re-derived as Mouse from `Active`, so the physical
  gyro was not read until a button or stick moved. **Fix:** a sensor change of the same pad calls
  `VirtualMotionState::ResetSensor` (pose re-aligned, owner kept); `ResetController` stays for another pad.
- **Left hand aiming:** with the right Joy-Con reported gone (`player1_device=0x10`) the sensor moved to the left
  one: 1.6 s while the pair connected after detaching (left first), and 30.6 s at 22:09:50 (the pair's device
  bits changed 8 times in 38 s). **Fix:** `SwitchMotionSourceSelector`: Pro Controller, then the chosen Joy-Con
  of the pair (`aim.gyro_joycon`, right by default, L3+R3 > Controls > Camera > Aiming > Gyro Joy-Con (detached)),
  the other one only after the chosen one has been missing for 3 s (nothing is read meanwhile), then handheld.
- **Not the cause:** `start_rc=0x0` and `restarts=0` everywhere; ~160 samples/s from the right Joy-Con, ~199/s
  left, ~200/s handheld. Axes: one conversion for every source (HOS reports a Joy-Con of a dual pair in its
  on-rail frame [INF]); the log cannot show their direction, the player is asked.
- **Log:** the motion line ends with `gyro_joycon=<right|left>` and a change of it writes a line.
- **Tests:** `three_ds_recomp_input_tests` (TestSensorChangeKeepsGyroAim), `oot3d_switch_motion_tests`
  (TestSourceSelector, TestMotionLog), `oot3d_native_a32_input_tests` (aim.gyro_joycon).

### Hold A on the Items page did nothing (issue #13, 11/12)
- **Seen:** "Pressing and holding the A button to assign objects to the D-pad does not work" (no log,
  no build named; 0.2.3 is the first with the picker). Not reproduced: no host build of the game here.
- **Checked against the game's code:** the picker reads the Items page state `0x0050672C` (2 while
  browsing; the 2.1.1 ZR/ZL selection works on the same rule) and the position `0x00506748`, which the
  unmodified game resets to -1 when the menu opens (`0x002EB070`) and reads as a 0..23 index into the
  same age grids (`SaveContext + 0x13A2` adult, `+ 0x138A` child; `0x00446A70`, `0x00446B44`); 3.2.2's
  `0x005D3358` copies it each update except in page states 8, 9 and 12. Nothing found wrong.
- **Log (0.2.4-test.2 on):** a game log line on the A press and on each D-pad direction while A is
  held, on any page state but 0, at most 30 a session: `dpad picker: <A held|up|down|left|right>
  page_state=.. position=.. other_position=.. age=.. slot=.. item=0x.. item_age=..: takes it | refused: <not browsing
  the Items page | no hovered position | no slot at that position | no item a D-pad direction can
  hold | the item is for the other age>` (`DescribeTopScreenDpadItemPicker`).
- **Console, 11/13 (user, 0.2.3):** holding A over an item and pressing a direction moved the cursor:
  the picker refused the item and let the D-pad through. `other_position` is the game's second Items
  position (`0x0050674C`, which the 2.1.1 ZR/ZL selection writes and the game reads with `0x00506748`
  at `0x00446A70`): the log tells which of the two follows the cursor.
- **Console, 11/13 (logs41, 0.2.4-test.2):** 47 `dpad picker:` lines. On the A press the page is in
  state 2 with `position=-1 other_position=-1`; the press then reaches the game, which moves the page
  to state 8 with `position=1` (the Deku Nuts it picked up, to rearrange it), and every D-pad press
  after that moves the item (`page_state=8 ... refused: not browsing the Items page`). So
  `0x00506748` is the picked-up item, not the hovered one, and while browsing neither position is set.
- **Fix:** the picker works on the game's own pick-up: in state 8, while A is still held, a direction
  takes the item at `0x00506748` (same slot and age rules) and is kept from the game, so its cursor
  stays on the item; when A is released the port sends one A press of its own a frame later, which
  drops the item where it was, and the page browses again (if the page left state 8 or the position
  changed meanwhile, nothing is sent). A is no longer kept from the game.
- **Test:** `oot3d_top_screen_mod_profile_tests` (TestPicker, the log lines).

### Settings kept across updates (user, 11/13)
- **Seen:** "default settings are applied on top of users' settings, like someone claimed they need to turn off
  grass on every update".
- **Cause:** every release zip (0.2.0 .. 0.2.6-test.2) carried 19 files in `switch/oot3dre/config/`: renderer,
  fps60, fps60_mode, resolution_scale(_docked), upscaler, sharpen, anisotropy, dynamic_resolution, the deko3d
  present files, early_frame_slot, pacer_vsync, parallel_presentation, skip_bottom_screen, unlock_master_quest,
  oot3d_controls.json and topscreen_ui.json. Players who update by copying the whole zip got all of them back,
  including the on/off files whose Off is the file's absence (fps60, unlock_master_quest, dynamic_resolution...).
  The in-game updater never touches `config/` (`IsManagedInstallPath`).
- **Grass:** not reset by any update: `config/grass` absent = Off since it was added, the panel removes it for Off,
  no zip ever had it, and the updater cannot write it. [INFERENCE] The report is the other video settings coming
  back after a zip copy, or the game's own grass models.
- **Fix:** the zip has no `config/` (`release-fork.sh` refuses a `config/` member and an NRO without the seeding
  code). The defaults are compiled in (`oot3d_config_defaults.cpp`, byte-identical to the old zip's) and `main`
  writes them before anything reads `config/`: a default only when its file is missing and
  `config/defaults_applied` does not list it; every default written or found is recorded, so a removal the player
  made stays. An install without the record that has any file of the old zip came from such a zip: those
  defaults count as received and none is written back. A default a later release adds is written once where
  missing; unknown files are never touched; deleting `config/` starts over. Log: `config defaults: seeded=...
  record=new|kept legacy=0|1`.
- **Tests:** `oot3d_config_defaults_tests` (fresh install, choices kept, unknown files, legacy installs, later
  default, failure, zip tree copied over an install). Console check: on a 0.2.x install with fps60 removed,
  extract the new zip over it: 30 FPS stays; the log shows `record=new legacy=1` once, then nothing at later starts;
  on an empty SD the first start writes the 19 files and `defaults_applied` (20 since 0.2.9: `interface_saria`,
  the SariaUI default, also written once into older installs; see the SariaUI section).

### Update-available notice without opening the menu (user, 11/13)
- **Seen:** "it shows in the debug menu but there is no popup if you don't open it": the launch update check
  found the new version (L3+R3 > Updates had it), but the "Version X is available: L3+R3 > Updates" notice never
  showed. Savestate notices didn't show either.
- **Cause:** the host notice window (`Oot3dHostNoticeWindow`, Fast3dGui.cpp) was registered for the Vulkan
  backend only. On the Switch ImGui runs every frame anyway, so the window was the only missing piece. Two more
  problems would have hidden or broken it: the window made itself "visible" while a notice was active, so
  Ship::Gui counted it as open host UI and the game would lose the controller, touch and motion for the
  notice's seconds; and the notice's time ran from the post, while the check ends about 1 s after start under
  the opaque renderer preparation screen, so 10 s could pass unseen.
- **Fix:** the window is registered for Vulkan and the Switch (deko3d and GL) and stays not visible to Ship::Gui
  (its flags already take no input, focus or navigation); on the Switch it draws at the debug menu's font
  scale. `HostNoticeTimer` (fast/oot3d/host_notice.h) starts a notice's time at the first frame that shows it;
  `RunFrame` marks notices as covered while `NativePreparationScreen::CoversFrame()`. With no notice the cost
  is one lock and a check per frame, and nothing is drawn.
- **Tests:** `oot3d_host_notice_tests`. Console check: launch with a newer release on the channel; the notice
  shows after the preparation screen for 10 s, top left, and the controller keeps working meanwhile.

### Items put on the D-pad with Hold A froze the game when used (issue #13, 11/13)
- **Seen (reporter, 0.2.4):** "the items can be attached to the d-pad holding A but the game freezes when using those
  items; mapping items to the d-pad from the port menu works fine". No log, no item or age named.
- **Checked:** the picker stores what Controls > Shortcuts stores: the inventory slot with the action Item, read
  through the same age grid the game swaps (`0x00434658`: `SaveContext + 0x13A2` when `linkAge == 0`, `+0x138A` for
  the child; position = row * 6 + column). logs46's `position=16 age=adult slot=1 item=0x01 item_age=9` is the Deku
  Nuts slot; `item_age=9` is `0x00506C58[1]`, both ages. After the assignment the hooks see the same config either
  way. The freeze is not explained: not reproduced (no host build of the game, no log from the reporter).
- **Found and fixed (picker only):** in Items state 8 the game moves its cursor (`0x005066F8 +0x78` column, `+0x7C`
  row) with the D-pad (`0x002ED11C..`: Left from column 0 wraps to column 5, the X/Y/I/II cells 5, 11, 17, 23), and A
  drops the lifted item at the cursor (`0x002EC438`: same cell back in place, another a swap, column 5 re-equips
  X/Y/I/II). The D-pad was kept from the game only while A was held, so a direction still held at A's release moved
  the cursor and the port's drop A put the item elsewhere; the put-back check read only `0x00506748`. Now
  (`StepTopScreenDpadItemPicker`) each direction held while A takes items stays kept until it is released, and the
  drop is sent only with the cursor on the item; otherwise the item stays lifted for the player's own A.
- **Log:** the picker line gains `cursor=` and a line when the drop is sent or refused. New, at most 40 a session:
  `dpad item: <dir> pressed slot=.. slot_item=0x.. age=.. item_age=.. ... : item=0x.. button=.. (the press scan
  takes it|refused)` on each D-pad item press in gameplay (pause state 2), and `dpad item: button=.. press scan
  resolved item=0x..` when the slot resolver answered. The last line before a freeze shows whether the game
  reached the item.
- **Test:** `oot3d_top_screen_mod_profile_tests` (TestPickerMatchesShortcuts, TestPickerHold, TestDispatch, TestPicker).
  Console check: hold A on an item in column 0, press Left, release A before Left: the item stays in its cell and
  X/Y/I/II are unchanged; then use it from the D-pad and read the `dpad item:` lines.

### Simple shadow flashing back to the foot spots (logs39 and three captures, 11/13)
- **Seen:** "the shadow is pretty glitchy" (user, three clips at 21:27-21:28, Shadow method Texture;
  logs39 from 0.2.3 build 36). In the clips the dark area under Link loses about 1,800 pixels on one
  captured frame in three (the gap between dropouts is three 30 FPS frames in 50 of 63 cases), its
  centre jumping up and left, then comes back; the same area at the left of the screen does not flash.
  logs39's renderer counted a shadow on 101 of 150 frames in nine windows in a row at a steady 60 FPS
  (half of them in-between frames), and on 49-61 of 150 in windows whose in-between frames were all
  dropped: about one game step in three had no shadow, both its frames.
- **Cause:** `SimpleShadowRuntime` handed its decision over once (`TakeFrame`, `std::exchange`) to the
  completed visual frame published next. A frame completes when its display transfer arrives, which
  can be after the next step's `Player_DrawFeetShadow` (that frame took the next step's decision) or
  together with another (one host step finishing two), so the following frame was published with
  nothing: no body shadow, and the hook had not set Link's alpha to 0, so the game's foot spots were
  drawn there. [INFERENCE: from the one-in-three pattern and the code; no per-frame record of it.]
- **Fix:** `FrameForPublish`: Link's latest decision, a refusal included (it now replaces the last
  one), serves every completed frame until the next decision, at most
  `kSimpleShadowFrameLifetime` (2) frames without Link drawn (first person, a scene change).
- **Log:** the renderer's `shadow:` line in `deko3d.txt` ends with `game frames N, with a shadow N,
  samples without their frame N` (`PlayerShadowBridge::Counters`).
- **Test:** `oot3d_simple_shadow_tests` (TestHook: a decision serves two completed frames, a refusal
  replaces it); guard "logs39: the simple shadow dropped out ...".
- **Console, 11/13 (logs41, 0.2.4-test.2, Texture):** "a bit better"; every published game frame had
  a shadow (900 of 900 between each pair of `shadow:` lines, no sample without its frame).
- **Then (user):** "glitchy when it goes under meshes" and "glitchy when time of day changes, it needs a
  better transition".
  - *Time of day:* the shadow took the scene's directional lights every frame, and the game swaps its
    day and night lights in one frame. The renderer now eases the scene light toward the new one
    (`PlayerShadowEaseLight`, time constant 0.6 s on the steady clock; a gap over 0.5 s, a menu or a
    load, takes it at once); opposite directions pass through the vertical. Link's rise and floor are
    applied after (`PlayerShadowSceneLightOf`, then `PlayerShadowLightDirection(scene, ...)`).
  - *Under meshes:* the flattened body lay 0.75 units above the plane of the floor polygon under
    Link, so terrain bumping above that plane nearby could hide parts of it. 0.2.4-test.3 raised
    `kPlayerShadowLift` to 3 units; on the console (logs42, 11/13) the shadow then "sits above the
    ground" and "doesn't quite line up" (his feet, at the floor, land 3 units toward the light at
    45 degrees), so it is 0.75 again. A depth bias would keep it on the ground, but its sign depends
    on the game's depth direction, not settled from the code.
  - Test: `oot3d_player_shadow_tests` (TestLightEasing; TestRegion's margin follows the lift).

### Simple shadow, method Decal: cast on the ground, steps and walls (user, logs42, 11/13)
- **Seen:** "half of his shadow goes under the ground", and "his shadow doesn't cut off or wrap around
  ... floors or walls" (with clips, `Images/13/`; the user: it never wrapped). The first four methods
  flatten Link onto one plane through the floor point under him: rising ground covers part of it,
  and it cannot bend over a step or a wall nor end at a ledge. Raising the plane (0.2.4-test.3) only
  made it float.
- **What games do cheaply:** a projected decal. `L3+R3 > Video > Shadow method > Decal (follows the
  ground and walls)` (`config/simple_shadow_method` `decal`): the Texture method's silhouette (256x256,
  Link flattened along the light), then one triangle over the screen rectangle of the region's box
  (its footprint from 60 below the plane to 110 above, `PlayerShadowDecalScreenRect`), whose fragment
  stage (`player_shadow_decal_fsh.glsl`, 2 KB) reads the scene's depth at the pixel, takes it back to
  the world point (`ClipToWorld = inverse(WorldToClip)`, PICA depth = -z/w with the -1..1 depth mode),
  and darkens it by the silhouette where the light takes that point onto the plane. Rules
  (`PlayerShadowDecalLookup`, the same on the host): only points 60 below to 110 above the plane, with
  a 10-unit fade at both ends (so the shadow stops past a ledge); none on the light's side of his
  middle (25 above him), which keeps it off things between him and the light; none on Link himself (a
  cylinder of radius 18 from 1 to 80 above his position).
- **Depth on deko3d:** the targets' Z24S8 images are compressed (`DkImageFlags_HwCompression`):
  `dkCmdBufResolveDepthValues` first, a fragment barrier invalidating images and descriptors, then
  only the colour is bound while the triangle samples a `DkDsSource_Depth` view of the same image
  (one texture slot per target, `PlayerShadowDepthSlot`), and a fragment barrier before the next draw
  writes depth again. Not seen on a console yet [the pieces exist in deko3d; whether the resolve is
  enough for this image is the open question].
- **Test:** `oot3d_player_shadow_tests` (TestDecal: depth back to the world point, the floor, a step
  and a wall behind him, nothing between him and the light, not on him, nothing past the range, the
  fade); guards "logs42 (user): the flat shadow ..." and "method decal's shader ...".

### Simple shadow: the decal only, drawn after the translucent world, cheaper (user, logs43, 11/13)
- **Seen (0.2.4-test.5):** "decal looks pretty good", "some minor issues where it would go under meshes in
  areas" (clips in `Images/13/`); "if you can get it good we will be good to release and you can remove the
  other non decal options".
- **Under meshes:** the shadow was drawn at the frame's first translucent world draw, so the game's
  translucent pass (paths, grass and flower patches, puddles, foliage cards laid on the ground) was drawn
  over it. It is now drawn at the first overlay (HUD, minimap, title card), after the translucent world,
  or before a copy reads the target (`gfx_deko3d_pica_draw.cpp`). Translucent effects without depth that
  cross the silhouette's area (dust, smoke) are darkened with what is behind them.
- **Cost (logs43, 307 MHz):** decal 1.46 ms a frame (p90 2.0, max 3.6) against texture 0.23 there; most of
  it is the pixels of the decal's rectangle, the screen box of the region from below to above the plane.
  The box is smaller: its footprint radius 45 instead of 60 (`kPlayerShadowBodyRadius`, Link with a sword
  out stays within it), receivers from 45 below to 70 above the plane instead of 60 and 110
  (`kPlayerShadowDecalBelow/Above`; his head is about 50 up). The shadow line in `deko3d.txt` now writes
  the average pixels a frame and the frames without a decal.
- **Softness (user: "could it be adjusted for sharpness", "if that makes it more expensive leave it out"):**
  the same four bilinear taps, spread from 0.75 silhouette texels where the shadow meets his feet to 2.25
  texels 60 units along the plane and beyond (the shader's `length(flat_point)`), so it is crisp at the
  feet and softer farther, at no extra texture reads (the DKSH stays 2048 B). Wider, four taps double the edge.
  **Removed in 0.2.5-test.5** (user: "the edges of the shadows look a bit weird at the top like there's 2
  shaded layers, could we remove the effects and make the shadow cheaper", "I don't think they add anything"):
  one bilinear tap of the silhouette, a quarter of the texture reads (decal DKSH 3840 -> 3584 B).
- **One method:** Two passes, One pass, Mark then cover and Texture are gone with their menu, their
  stencil bookkeeping and the floor-quad shaders; `config/simple_shadow_method` is not read (a file left
  by 0.2.3 is ignored) and the gameplay log line has no `shadow_method=`. The dkperf key stays
  `shadow_decal_ms`.
- **Test:** `oot3d_player_shadow_tests` (TestDecal with the new range), `oot3d_gameplay_options_log_tests`
  (no `shadow_method`), `oot3d_simple_shadow_tests`; guards for the decal, its silhouette barriers and the
  overlay draw point.

### 0.2.4 defaults: Simple shadow on, Preserve scene brightness on (user, logs44, 11/13)
- **Asked:** "you can remove the other shadow options and set shadow on by default also set preserve scene
  brightness to default for everyone and release". The other shadow options are the methods, already gone
  since the decal-only change above; "Shadow in cutscenes" stays, off by default.
- **Simple shadow:** `config/simple_shadow` is `off` = off; absent, empty (what 0.2.3 and the test builds
  wrote for on) or anything else = on. Turning it off writes `off`, on removes the file. Turning it off
  before 0.2.4 removed the file, so those players get it on again once.
- **Preserve scene brightness:** the release defaults in `runtime/triaevum_resources/environments/`
  (every scene resolves to one of them: the four groups, day and night, and four scene files) have
  `"preserveSceneBrightness": true`; the per-pixel ambient then keeps the native reference (gain 1)
  instead of `nativeAmbientStrength`. A profile the player saved in `config/` keeps its own choice.
  `BaseSceneEnvironmentProfile()` (the editor's starting point, not reached by a shipped scene) is unchanged.
- **logs44 (0.2.4-test.5):** decal 1.22 ms a frame (max 1.28 ms) at 307 MHz; one photo of the Kokiri
  treehouse balcony with part of the shadow under the moss on the planks. test.5 drew the decal at the
  first translucent draw; the overlay draw point above may cover it [not seen on a console]. Left as a
  known issue at the user's call.
- **Test:** `oot3d_simple_shadow_tests` (TestConfig: absent and empty = on, `off` = off, on removes the
  file), `oot3d_gameplay_options_log_tests`; guard "Simple shadow: on by default since 0.2.4 ...".

### Simple shadow: a circle around Link's feet had none (user, 0.2.4 and 0.2.5-test.3, 11/13)
- **Seen:** on his treehouse balcony part of the shadow went "under the floor" (photo 2026111303360700:
  lit planks next to his boots, the shadow starting about 16 units away with a sharp curved corner); at
  Zora's Fountain (0.2.5-test.3, clip 2026111314261700 at 2 and 7 s) "a circle around Link's feet masking
  a part of the shadow".
- **Cause:** the decal keeps off Link himself with a cylinder of radius 18 from 1 to 80 above his
  position, which is the collision floor the game gives. The floor is drawn a little above it: his
  balcony's planks at y 101.08, its collision at 100 (spot04 room 0 against spot04_info.zsi). Within 18
  units of him the planks counted as his body. RomFS survey (depth-writing room meshes, a disc of 18 around
  points of the floor): 8.8% of it lost in Kokiri Forest, 19% in Kakariko, 20% in the Lost Woods, 3.6% at
  Zora's Fountain. The 0.2.4 draw-point change (after the translucent world) did not touch this.
- **Fix:** in the cylinder a receiver up to 6 above his position whose surface faces along the floor
  normal (cosine 0.9) is that floor (`PlayerShadowDecalRaisedFloor`): 2.8%, 3.2%, 5.1%, 0.5% left. The
  shader takes the surface from the next pixels' world points, their depths along the scene depth's screen
  derivatives (`PlayerShadowDecalFacing`, exact on a plane); every pixel pays two derivatives, only the
  cylinder's pixels the two points (DKSH 2048 -> 3328 B; cost not measured, expected well under 0.1 ms).
  His upright body still takes none; the tops of his toes now take his shadow.
- **Test:** `oot3d_player_shadow_tests` (TestDecal: the balcony's planks at 1.08, upright and tilted
  surfaces there, the facing from neighbouring pixels); its TestScreenRect expectations follow the radius 45.
  Console check: the balcony and the Zora's Fountain ledge, the shadow reaching his boots; `shadow_decal_ms`.

### Simple shadow: off Link's own pixels, by a stencil mask (user, 0.2.6-test.3, 11/14)
- **Seen:** "the shadow still sits just on Link's toes": the known side effect of the raised-floor rule (4afe34cd):
  inside his "not Link" cylinder an up-facing receiver up to 6 above him counts as floor, and his boot tops are one.
- **Fix: his pixels are masked.** His opaque draws (those the silhouette captures) set stencil bit 0x80
  (`kPlayerShadowMaskBit`) where they pass the depth test, when the draw leaves the stencil alone. The frame's depth
  reset draw writes the bit to 0 on the words it rewrites anyway (the reset clear with `config/deko3d_clear_draw`,
  a fill or a clear zeroing the stencil count too). The decal samples the target's stencil through a
  `DkDsSource_Stencil` view and darkens none of his pixels, whatever their height or facing, except the translucent
  floor's points in front of them (water at his legs). With the mask the cylinder and the raised-floor rule are off,
  so the floor beside his boots and a step up to his knees take the shadow. They remain the fallback: a frame where
  a game draw uses bit 0x80 (none did in logs34-43), no reset cleared the bit on that target, or no descriptor slot
  was free. deko3d.txt's `shadow:` line counts the decals drawn with the mask. Opaque things drawn in front of him
  after him keep the bit at his pixels (they take no shadow there).
- **Cost:** no pass added; a stencil write on his ~18 draws and on the reset draw, one stencil read in the decal
  (DKSH 3840 B). Not measured. [INFERENCE] the stencil half of the compressed Z24S8 is readable after
  `dkCmdBufResolveDepthValues`: if his boots darken again or holes appear in the ground shadow next to him, that
  read is the suspect.
- **Test:** `oot3d_player_shadow_tests` (TestDecal: the toe with and without the mask, his body, the planks, a step
  beside his feet, the water's point). Console check: Kokiri Forest standing, walking, jumping (no shadow on his
  boots, the shadow meeting his soles); the treehouse planks by his feet shaded; the masked count close to the
  frame count.

### Simple shadow: Link took his own shadow while running (player report, 0.2.5, 11/13)
- **Seen:** "Link's shadow casts on himself" (two screenshots, Kokiri Forest). Running, everything below his
  cap is at 0.4-0.5 of its colour, the decal's darkness; in the air in the other shot he is normal. The cap,
  above his middle on the light's side, is spared by the "between him and the light" rule.
- **Cause:** the shadow frame was published from the render command. On the Switch that command runs on the
  render worker while the guest runs the next step, and it read the hook's decision by reference: the renderer
  got Link's position from a later step than the frame's meshes whenever the guest had already drawn that step.
  The 18-unit "not Link" cylinder then led his body by a step of his motion, and his back took his own shadow.
  It was also a race on `SimpleShadowRuntime`. [INFERENCE from the screenshots' colour ratios and the code.]
- **Fix:** the frame's decision is taken on the game thread when the frame completes (as the grass colliders
  are) and handed to the render command by value. No change to the decal, no GPU cost.
- **Check:** run and jump in Kokiri Forest and Hyrule Field at 60 FPS: his back and boots keep their colour; the
  ground shadow stays at his feet. If his back still darkens in some frames, the follow-up is a capsule from his
  previous frame's position.

### Kokiri Forest: native boot clearance at a low camera angle
- The collision heights in both Switch saves match the stock Kokiri collision polygons.
  At the second spot the visible road is at Y 0.026 while the collision floor is at Y 0.932.
  The animated soles also clear the road with Simple Shadow off. The low camera and the edge
  of the directional decal make the clearance easier to see; the decal does not alter collision.
- Removed the experimental contact spots, grazing fade, model drop and test selectors. Keep
  the native pose and collision and the existing Simple Shadow decal and self-mask.

### Simple shadow: the Temple of Time's marble had none (user, 0.2.5-test.4, 11/13)
- **Seen:** "in the Temple of Time Link's shadow is not showing on the floor, only the carpet" (no clip; logs48 has
  scene 0x43 rooms 0 and 1).
- **Cause:** the marble is drawn translucent without writing depth (tokinoma rooms 0 and 1: `toki_yuka_01` and
  `toki_yuka_02x` at y -40, blended, depth write off) over a reflection built as geometry: walls, pillars, glass
  and altar mirrored down to y -1018. The carpet (`toki_yuka_04`, y -40) writes depth. The decal takes each
  pixel's point from the scene's depth, which under the marble is the mirrored geometry far below or nothing,
  out of its range (45 below the plane). RomFS survey of every scene's floor (collision normal y over 0.7)
  against its room meshes: floor with no depth-writing surface from 45 below to 5 above it is 31% of
  tokinoma's area and 20% of the courtyard before it (shrine, shrine_n: `shr_water_01` at y 60 over the mirrored
  temple front); no other scene over 0.5%. Not the draw point, not a second pass, not the cylinder (the marble is
  1 under his collision floor).
- **Fix:** the shadow frame names the game's scene (PlayState +0x104, `ReadNativeArea`);
  `PlayerShadowTranslucentFloorOf` gives those floors (height, box in world x and z). With the camera above it,
  a pixel whose scene point is more than 1 under that floor and whose ray crosses it inside the box takes the
  floor's point (`PlayerShadowDecalReceiverAt`, the shader the same; it faces up for the raised-floor rule), also
  where the scene drew nothing (depth 1). Elsewhere nothing changes; the shadow still ends past a ledge. No draw
  or pass is added; DKSH 3328 -> 3840 B, uniforms 224 -> 256 B. General alternatives (a stencil bit for
  translucent room draws, a depth-only re-draw, forcing depth writes) cost more or change the game's rendering.
- **Test:** `oot3d_player_shadow_tests` (TestDecal: the marble, the carpet, outside the box, a camera under the
  floor, nothing drawn), `oot3d_simple_shadow_tests` (TestScene). Console check: Temple of Time, Link on the
  marble beside the carpet and on the steps toward it; the courtyard outside; `shadow_decal_ms` against logs48
  (0.50-0.67 ms median in tokinoma).

### Simple shadow: the Temple of Time's side aisles, and on the water (user, 0.2.5-test.5, 11/13)
- **Seen:**
  - "in the Temple of Time when I go to the side walls my shadow warps" (clip 2026111316421500, logs49): by
    the walls a long shadow toward the wall, a step away a short one the other way.
  - At Zora's Fountain (2026111314590300, 2026111316372400) "a weird thing with the shadow on the ice": it
    ended at the floes' edges. In the air above a floe the whole shadow was past the edge. Every cut in the
    clips is at a floe/water edge, none inside a floe top.
- **The Temple of Time's light:** the hall's floor polygons carry light settings (SurfaceType word 1 bits
  6..10). The game blends to the one under Link, and the shadow takes its two directional lights: the diamond
  floor and carpet (0, 17) from above, 76 degrees; the aisles between the pillars (13, 15) the window light at 45
  degrees; the aisles by the walls (14, 16) that light black, only a blue one from below the floor. Clamped up
  to the minimum elevation, the light from below threw a long shadow toward the wall, the other way from the
  next aisle's. Now a scene light below the horizon casts no shadow, as the renderer's directional shadows
  already rule (`PicaSceneShadowCandidateEnergy`). By the walls the shadow is straight down, and it shortens
  there without flipping. Sky lights keep their rule. [INFERENCE] 344 light-setting records in 95 scenes change
  more than 5 degrees, all ones where a light from below counted.
- **Water:** its surface is drawn without depth, like the marble. Under the water the scene's depth is the
  lake bed, out of range, so the shadow stopped at a floe's edge. The game keeps the water under every actor
  (Actor_UpdateBgCheckInfo 0x003766EC, the player's 0x00316040: +0x88 yDistToWater, -32000 without a box; +0x8C
  waterSurfaceY). The shadow frame carries that surface, narrowed to the game's water box (the first of his
  room holding him, PlayState +0xA98). The decal takes it as its translucent floor when the scene has none, at
  half the shadow's opacity (user: "I like that idea"), and its points are never his body. Swimming or in the
  air over open water, his floor is the lake bed and the surface is out of range: no shadow, as the game's foot
  shadows. No pass added; decal DKSH 3584 B; `Shade[1]` is the translucent floor's opacity (water 0.5, marble 1).
- **Test:** `oot3d_player_shadow_tests` (TestLightDirection, TestDecal), `oot3d_simple_shadow_tests` (TestWater).
- **Console check:** Temple of Time: walk from the diamond floor across both aisles to each side wall; the
  shadow stays under him by the wall and turns only between the bands. Zora's Fountain: on a floe toward its
  edge, and a jump between floes; the shadow continues onto the water, lighter. Wade at Zora's River: a lighter
  shadow on the surface. Swim: none.

### Water ripples blinking at 60 FPS: the game's effect quads paired by shape (user, logs48, 0.2.5-test.4, 11/13)
- **Seen:** "the water circle textures blinking" (clips 2026111314590300, Zora's Fountain, and
  2026111315004400, Zora's River). In clip A at 10.667-10.80 s the newest ripple at Link's feet is present,
  present, gone, present, gone while the older one stays, at a steady capture rhythm (floe edge 20-23 px a frame).
  After the duplicated frame at 16.70 s (the capture now takes the other kind of 60 FPS frame) the rings are
  steady. Game frames are the game's own (`exact_step=1`): the blink is in the in-between frames.
- **Cause:** ripples, splashes, dust, sparks, shield particles, rain and snow and the point-light glows are one
  quad batch per effect type that the game rebuilds on the CPU every frame (RendererQuad, EUR 0x00332A14 adds an
  instance, 0x003FC2F8 builds the batch). Each instance is transformed, the instances are sorted by depth, and the
  batch gets 4 corners and 6 indices per quad. A ripple is two instances at one centre, one turned half a turn
  (for the view from under the water), 1 unit above the water. The in-between frame blended vertex k with
  vertex k, so a re-sorted ripple landed halfway to another one or folded onto its turned copy (a line). A batch
  whose quad count changed (any ripple starting or ending) had no partner: it was drawn as the new frame drew it
  while the water was half a step behind. Not new in test.4, not the shadow; 30 FPS has no in-between frames.
- **Fix** (`oot3d_native_pica_visual_frame.cpp`): a quad list (each group of 6 indices over vertices 4q..4q+3,
  up to `kOot3dPicaVisualQuadBatchMaximumQuads` = 256 quads) is paired with its previous batch also across quad
  counts. With a native key, the layout match ignores `VertexCount`; without one, a last stage pairs one batch
  per strict identity without the count. Each current quad takes the nearest free previous quad, corner by
  corner, facing the same way, nearest pairs first. A pair whose centre moved, beyond the batch's median motion,
  by more than the larger quad's radius is not a pair. Matched quads blend corner by corner, new quads are drawn
  as they are, expired ones are left out. When every quad is paired with its own slot, the old slot-wise blend
  stands. Every other draw, and the game frames, are unchanged.
- **perf.txt** (`interp:` block, window totals): `quad_batches quad_paired quad_count_changed quad_rematched
  quad_new quad_dropped`.
- **Test:** `oot3d_native_pica_visual_quad_batch_tests` (re-sorted, count changed, turned copy at the same centre,
  unchanged draws bit for bit, the cap). Guards "water ripple rings blinked at 60 FPS ...".
- **Console check:** wade and swim at Zora's Fountain and Zora's River at 60 FPS; the rings should no longer
  vanish or tint on alternate frames. In perf.txt there, `quad_batches` and `quad_paired` should be non-zero and
  `quad_count_changed` / `quad_rematched` should rise while wading. If `quad_batches` is non-zero but
  `quad_paired` stays 0, the batches did not pair (neither key matched) and the blink will remain.
- **0.2.5-test.5 (logs49): still blinking.** Every `quad_*` counter was 0 in all 109 windows (45 at Zora's
  Fountain), so no ripple batch was recognised. The game draws a batch (0x003FB5EC) as a **triangle strip**
  (GL mode 5; mode 4, a list, only with header flag 0x20) of six 16-bit indices per quad: its corners and two
  degenerate joins. The batch is **double-buffered** (header flag 0x100: two vertex and index buffers,
  0x00348C18; each build writes the other, 0x003FCB00), so all its geometry addresses alternate every frame.
  It has no native key (drawn outside the hooked CMB submit 0x0030F4D0).
- **Fix 2:** a quad batch may be a strip: each group of six holds 4q..4q+3, and the two joins lie within the
  neighbouring quads. The key that pairs batches across frames leaves out the vertex count and every geometry
  address. Batches of one key pair in draw order (an effect type's model[0], then its overflow model[1]), in a
  stage before the structural ones so equal quad counts cannot cross-pair them.
- **Test:** `oot3d_native_pica_visual_quad_batch_tests` (TestGameStrip, TestDoubleBuffered,
  TestSameKeyBatchesInOrder, TestRejectReasons).
- **perf.txt:** `quad_reject_corners quad_reject_join quad_reject_cap quad_reject_unreadable`, window totals of
  indexed lists and strips of 6n indices not taken as quad batches (or taken but without readable corners).
  If `quad_batches` is still 0, the `quad_reject_*` field that rises names the rule the game's batches miss.

### Ocarina song menu over the notes being played (user, 11/13)
- **Seen:** "the ocarina menu overlaps with the dialogue box weirdly, if anything in those cases we
  should have one or the other". In the clip the menu's white preview notes and the notes the
  player plays share the staff of the "Play with ..." box, column for column, until the played
  notes drop. After the first fix (0.2.5-test.1..3): "the ocarina menu disappears even when there's
  no dialogue box" (free play).
- **Cause:** the menu draws its notes at 122 + 24n, the columns of the game's own staff (native
  `0x002F67D4` uses 0x52 + 24n, +40 in the port). 3.2.2 does the same: its melody draw
  (`0x005E2D70`) and browser (`0x005D7574`) never read the game's staff. The first fix hid the
  menu whenever the staff held a note, but the staff fills in free play too, where no box is
  drawn.
- **Fix (port rule, not 3.2.2's):** the menu (bands, notes, markers, arrows, title) yields only
  while the game draws its ocarina box on the upper screen and that box's staff holds a played
  note; it returns when the game empties the staff or the box goes away. The message context
  `0x005C1878` (play + 0x32C0) draws the box through `0x0042CBCC`, only with +0xC, +0xD and +0xE
  set and the box state +0xF38 not 0, 1, 0xE or 0xF; the ocarina start (`0x00343BCC`) clears +0xD
  for free play (action 1) and actions 0x2F/0x30 and sets it for the others (ocarina spots, NPC
  prompts, lessons). The staff (+0x44) keeps the played notes in eight slots at +0x954 (stride 8,
  0xFF empty): `0x00494DE0` fills one per note (`0x002D038C`, from `0x00474270`), `0x002C0CA4`
  empties them once the notes drop (`0x00474B74`) and at every ocarina start (`0x0033F2D8`).
  `TopScreenOcarinaState::StaffNotes`; while it is set the menu does not browse or toggle, and the
  ocarina keeps the D-pad. The other hide rules (`ReadTopScreenOcarinaUiActive`, `0x005CD63C`)
  are unchanged. In the box, played notes stay until eight have dropped, a song is recognised or
  the ocarina closes, and the menu stays hidden that long. (Addresses from the 3.2.2 EUR code by
  disassembly; the meaning of +0xC/+0xE and box states 1/0xF is copied from the draw rule, not
  understood.)
- **Test:** `oot3d_top_screen_mod_profile_tests` (`oot3d_top_screen_ocarina_tests.cpp`: free play
  with or without notes shows the menu; the box with an empty staff shows it; the box with a note
  in slot 0 or 7 hides it; box states 0, 1, 0xE, 0xF and a cleared +0xC/+0xE keep it; no browsing
  or toggle while hidden; it returns when the slots are empty again). Console check: free play,
  a few notes (menu stays); an ocarina spot or NPC prompt, a few notes (menu hides), eight wrong
  notes (menu returns after the drop), B and reopen, a recognised song.

### Message button icons: ZL/ZR for the game's L/R (user, 0.2.4, 11/13)
- **Seen:** "our dialogue boxes around the game still say L instead of ZL" (screenshot
  `Images/13/2026111310285900-*.jpg`: the ocarina prompt "Play with L, Y, X, A, and R").
- **Cause:** a message shows a button icon with `7F 24 n` (eu.qm: the prompt is `\x7F$\x0A` ... `\x7F$\x0B`;
  10 = L, 11 = R): sprite 100 + n of `message/sprite.qsp`, a 16x16 cell of `message/parts.ctxb` (256x128 RGBA4;
  L at (192,32), R at (208,32), a second L/R pair at (0,48)/(16,48)). No font is involved (ltn16/sys8 have no button
  glyphs) and the atlas has no ZL/ZR. EUR and USA have the same file; Henriko 5.0a replaces it (L/R in the same cells).
- **Change:** the deko3d renderer rewrites those cells when it makes the atlas's texture, from the pixels at hand
  (native or the pack image): the plate and its letter stay, the letter narrower behind a "Z" in its ink
  (`fast/oot3d/message_button_glyphs.h`). The atlas is recognised by its encoded bytes (FNV-1a 64
  `1A6286E6EC1FF273`); a relabelled atlas is a texture of its own (key salt), so a binding change makes it
  again, and the pack is still looked up by the game's bytes. Which icons: `MessageShoulderGlyphsForBindings`
  (ZL when the game's L is bound to the button labelled ZL; on the Switch the SDL shoulders, crossed on purpose),
  published every refresh beside `SetTopScreenSwappedItemLabels`. Defaults: ZL/ZR; after "Swap shoulders /
  triggers": the game's L/R. The HUD and other renderers are unchanged.
- **Not changed:** Henriko's pack draws the Item I/II message icons (codes 28/29) as ZR/ZL, while the Switch
  defaults put the items on L/R.
- **Test:** `oot3d_message_button_glyphs_tests` (bindings, key salt, identity, rewrite at 1x/3x/4x). Console check:
  a Navi Z-target tip and the ocarina prompt with the defaults (ZL/ZR), pack on and off; then the swap (L/R).

### D-pad items blinking while Link held an item (player report, 0.2.4, 11/13)
- **Seen:** "blinking in the D-pad menu ... while I was aiming or something". Clip 2026111310222100 (child,
  Hyrule Field at night): from frame 566, with an item in Link's hand ("Put Away"), the Beans and Deku Nuts
  on the D-pad and their ammo go grey on one captured frame in three, very regularly, until the clip ends;
  the cross, the View eye, the Ocarina and the game's Y/X/I/II icons (dim since frame 551) stay steady.
- **Cause:** two threads write the Y/X/I/II statuses (`0x00588EC8..CB`) every frame.
  `Interface_UpdateButtonRestrictions` (`0x00475CA8`, game thread, `Gameplay_Update`) enables them again
  (`0x00476B5C..0x00476C40`, bottles `0x00476418..`, the Ocarina `0x004767C4`); `PauseTouchButtons_Update`
  (`0x0042DF3C`, Graph thread, `PauseUi_Update` `0x0041E968`) disables them for some Player states
  (`Player_QueryInteractionState` `0x00374BE8`, `0x0042E2F0..0x0042E564`; the Ocarina alone in the air,
  `0x0042E274`) and never enables. The touch buttons are drawn from the Graph thread's statuses
  (`0x00444AB0`: alpha 0.5 and a bit in `0x0050AF34 + 0x68`), so they stayed grey; the HUD's
  `ReadTopScreenDpadItemUsability` read the live bytes at host time, sometimes between the two writes, and
  the "Y/X/I/II all disabled" rule (3.2.2 `0x005D17F8`) let the items through.
- **Fix:** the HUD reads the touch flags word too (`SettleTopScreenDpadItemHudState`): a button disabled
  there (Y `0x00800000`, X `0x01000000`, I `0x04000000`, II `0x02000000`) counts as disabled, and an
  Ocarina in an Item direction greys while the touch Ocarina is not usable (`0x08000000`). The flags never
  enable a status. The press hooks keep the live statuses, as 3.2.2 reads them inside the step.
- **Test:** `oot3d_top_screen_mod_profile_tests` (TestSettledStatuses; TestDispatch: the HUD greys with the
  touch screen's disabled buttons). Console check: Beans and Deku Nuts on the child D-pad; take an item in
  hand (Put Away), aim the slingshot, Z-target: the D-pad items stay grey with the game's Y/X/I/II, without
  blinking, and are usable again when the item is put away.

### Issue #20: quick map taps, ocarina labels and independent zoom (11/17)
- **Touch:** native-page taps previously lasted one consuming 60 Hz refresh, so a short contact could expire
  before a 30 Hz menu update. Page and HUD taps now both last at least two consuming refreshes. Real map
  placement/tracker/native-mapper smoke covers both update phases; ownership and map coordinates are unchanged.
  Game Over still needs the exact save/continue prompt and a clip: its native page gate and source-payload
  coordinate suppression in phases 3-6 are not safely changed from this report alone.
- **Song guide:** `menu_okarina_parts00.ctxb` uses different shoulder cells from the dialogue atlas. The UI
  texture provider relabels (208,160)/(224,160), 16x16, from current binding bits after native/HD pack selection.
  Defaults show ZL/ZR; swapping shoulders/triggers restores L/R. Binding changes invalidate the provider's
  revision; shared pack art is immutable. Actual EUR ETC1A4 provider/guide smoke verifies cells, alpha and UVs.
- **Zoom:** Controls > Camera now has Regular camera zoom and Free camera zoom, independently applied to the
  native Camera_Normal1 scalar and free orbit distance. `free_camera_zoom_percent` is saved in the UI config;
  older v1/v2 combined values initially supply both distances. The ordinary zoom hook/chord remains ordinary
  zoom. Host parse/save/orbit/scalar checks prove changing one does not change the other; no console check yet.
- **HD text stall:** source trace does not establish a performance cause without matching hardware logs. QBF
  coverage loads at startup; changed native text atlases incur generation/decode/upload. No guessed cache or
  timing change. To isolate fonts, close the game, rename `config/font_coverage.zip` to
  `font_coverage.zip.disabled`, restart, and repeat the same dialogue. Restore the name and restart to undo.
  HUD art remains installed; HD texture size/internal scene resolution do not control QBF coverage. A HUD
  reimport can recreate the file. Request each run's logs, NPC/location and clip. Keep #20 open.

### Issue #20 follow-up: Game Over and dungeon Map touch, song ZR glyph (0.2.8-test.2, 11/18)
- **Touch:** the TopScreen touch helper (record 28) blanks the native touch state during the Game Over
  phases and on the Map page inside a dungeon, two screens the 3DS mod removes from the touch screen. This
  port draws both on its one screen, so the Game Over clause now lifts once the choices are drawn
  (`TopScreenGameOverChoicesPresented`; they own the touch screen through `TopScreenNativeTouchPageActive`
  although they are not a pause page), and the dungeon Map clause is not ported. The dungeon Map's side
  columns are drawn 40 pixels outwards while their native touch rectangles stay, so taps on the item and
  floor columns are mapped back (`TopScreenWideDungeonMapPage`). Assumes centred Game Over choices (issue 46
  capture); not measured on console. Tests: input and mod profile suites.
- **ZR glyph:** the relabel draws the Z with the stroke width of the letter's stem, now the lower quartile of
  the stem runs over the middle rows (`message_button_glyphs.h`). The median picked up the song list's small
  R crossbar/leg (3.38 px), drawing the Z as a solid dark block. Dialogue icons change by 200 bytes,
  visually identical. Test: provider song-atlas ZL/ZR pixels at 1x/3x.

### Issue #16 follow-up: recorded boots requests succeed (0.2.8-test.1, 11/17)
- Reporter confirms whirlpools no longer slow down and supplies a boots log/clip. All 13 recorded requests
  are eligible (seven equip, six remove); all 12 checkable later snapshots have the requested save/live boots.
  The clip does not isolate a failed press followed by native-button success. Native boots side effects
  match our consumer. No restriction bypass or speculative persistent-state reset added. Request the precise
  failed timestamp and adult shortcut bindings before the reassignment workaround; if not captured, a fresh
  launch and same-room failed D-pad/native-button comparison. Keep boots open; no new fix claimed.

### New issue triage: shader coverage, boots diagnostics and startup failures (issues #16-19, 11/17)
- **Shaders (#18/#19):** the Barinade/Royal Family Tomb upload contains 24 fragment texts absent from 0.2.7;
  the Fire Temple/Zelda upload contains 138 texts, 85 absent. Four overlap: 105 unique new source texts, retained
  in `$OOT3D_WORK/shaders/console-missing/`. Their recorded keys match the source hashes. Compilation with
  the existing lighting-variant tool yields 525 new stages, no failures or scratch use. The resulting pack
  should retain all 2271 prior keys and cover every file in both uploads. Frame-rate recovery needs a console
  retest; the performance logs span old sessions, including a 30 FPS configuration in #18.
- **Zelda cutscene (#19):** the final uploaded attempt still ends with `native PICA copy retention failed:
  rendering backend does not pin native PICA texture copies`. Its backend identifies a Nov-9 build, before
  the existing `e1198bac` fix. Current copy-retention/submission host checks pass; no exception suppression or
  speculative renderer change. Request a current-release retry, fresh logs and the pre-scene save if it fails.
- **HUD/startup (#17):** crash build ID matches released 0.2.6. Symbolication, after verifying the relevant
  instruction ranges against the retained ELF, identifies a failed 32 MiB shader-code backing allocation in
  `ShaderStore::Init`, deko3d result 0x767 (module 359, OutOfMemory). Process is Album-applet hbloader. Ask for
  an R-held installed-game/title-override launch, not another reinstall or deleting saves. The photograph is a
  different HOME Menu failure (2144-0001); request its matching report. Actual HUD Build/Install/reinstall smoke
  with official 3.2.2 inputs passed on host for EUR and USA; this does not reproduce the Switch memory limit.
- **Iron Boots (#16), diagnostic test only:** native boots dispatch precedes ordinary item-action equality
  checks, while the D-pad shares equipment eligibility gates. SSE has distinct equip/removal restrictions;
  without the failing state, bypassing them would be speculative. Keep gameplay unchanged. Log up to 40
  `dpad boots:` attempts per process before consumption: real eligibility/planner result, equipment, held actor,
  item actions, pause/age/health, water/player flags and native-button restrictions. No extra reads after the cap
  or logs on unrelated actions. Host fixtures exercise underwater attempts and actual rejection without writes.
  Ask for one failed D-pad press immediately followed by successful native-button use in the same room/run,
  whether equipping/removing, and the full log/clip. Whirlpool shaders need a same-run log; no coverage claim
  for unvisited/unrecorded effects. Release as a test while the boots report remains unconfirmed.

### Lens of Truth slowdown: missing shaders (issue #15, 0.2.6, 11/16)
- **Report:** Lens of Truth drops to 15-20 FPS even at high clocks. The attached `logs.zip` is kept at
  `workshop-OOT/logs/issue15-lens/`. The player updated to build 55 and loaded the 2234-stage pack.
- **Evidence:** Hyrule Field slow windows show 23-29 FPS, GPU 32-43 ms even at CPU 1785 / GPU 614;
  `deko3d.txt` records the fallback shader and ends with missing fragment `17cde0467b02f7ca`.
  The archive contains 16 fragment texts, nine absent from 0.2.6's pack (seven are already covered).
- **Fix:** retain those nine sources in `$OOT3D_WORK/shaders/console-missing/`; the existing release pipeline
  compiles them and their supported lighting variants into both packs. No renderer or gameplay changes.
- **Verification:** all 16 source hashes match their recorded keys; offline compilation with lighting variants
  produces 62 stages, zero failures and zero scratch, including 37 stages not in 0.2.6. Fragment
  `17cde0467b02f7ca` compiles to 9728 B. The built release must cover every uploaded key and retain every
  prior pack entry. Console performance with the Lens remains for the reporter to confirm.

### Ice Cavern and Zora's River slowdowns: 21 missing shaders (user, logs45, 0.2.4, 11/13)
- **Seen:** "more drops in the ice cavern", "a drop at the waterfall". Ice Cavern rooms 1 and 9: 8-15 FPS
  with `gpu_ms` 65-116 at CPU 1224 / GPU 461; `programs (frame)` there: 58-77 parametric (uber) draws a frame
  over 53-71 M pixels. Zora's River room 1: 28-34 FPS, `gpu_ms` 29-36.
- **Cause:** fragment texts not in the pack (`shaders: fragment ... not in the pack`): 8 in the Ice Cavern,
  3 in Zora's River, 5 in Hyrule Field, 3 in Zora's Fountain, 1 in Zora's Domain, and one older file.
- **Fix:** the 21 texts of `logs/deko3d_shaders/` went to `shaders/console-missing/` (86 files); uam compiles
  all of them, no scratch. The release build adds them and their lighting variants to the pack.

### Idle animations: L3+R3 > Game > Gameplay (`config/idle_animations`, user 11/13, N64 and 3DS at random by default)
- **Request:** "bring back the old unused N64 idle animation". TCRF (OoT3D/Unused Link Animations): "Link's unarmed
  stretching and shield fidget idle animations are disabled".
- **Cause (EUR code.bin, Capstone):** `Player_Action_Idle` (`0x004BA538`) inlines N64's `Player_CheckForIdleAnim` and
  `Player_ChooseNextIdleAnim` with the same selection (Rand_ZeroOne `0x003759D0` × 5.0, shield hand `+0x1B5 == 10`,
  `0x0033100C` / `0x0035D260`, the environment type at play `+0x4C32`). The fidget table `0x0053AB38` (15 pairs of u32
  animation ids: N64's 14 and ca_wait_typeA; the first with modelAnimType `+0x1B3 == 1`) is unchanged, but the block
  after its load swaps two entries: `0x1A` waitF_typeD_20f (unarmed stretch, rooms of environment type 4-6) → `0x1C`
  waitF_itemA_20f, and `0x15` wait_itemC_20f (shield fidget) → `0x14` wait_itemD1_20f (`0x004BA8E8..0x004BA8F8`).
  Animation id = csab index of `zelda_link_boy_new.zar` / `zelda_link_child_new.zar` (both still have 0x1A, 137
  frames, and 0x15, 92 frames, the same bytes in both); their sounds are still in the fidget sound tables
  (`0x0053BFCC`). wait_itemD2_20f (`0x13`) stays unused as on N64 (unreachable selection, zeldaret/oot "@bug").
- **Fix (no generated-code change):** block-entry hook `0x004BA8CC` (table load): when the entry is 0x1A or 0x15 the
  policy leaves the whole-AOT graph at `0x004BA8FC` (after the swap) with the block's own r0/r1/r6
  (`RestoreN64IdleFidget`, `oot3d_n64_idle_animations.h`); every other fidget runs the game's block. Both PCs are block
  starts and dispatch entries of `fork-gen-432c798dde-674182a5-pgo` (shard 102) and are in
  `Oot3dGameplayOptionBlockPcs`. `whole_aot_hook_gates.json`: 377 PCs (one new); the release build's C++
  regeneration (`generate_whole_aot_cpp.py --sparse-block-entries`) reads it, no program regeneration needed.
- **Option and log:** "Idle animations" under "Landing roll (N64)", applied at once: **N64 and 3DS, at random**
  (default, no file: each choice of one of the two fidgets skips the swap at even odds, from a host xorshift so the
  game's own random state is untouched; user: "could we have N64 animations but then also random N64+3DS option?",
  then "n64+3ds should be default"), **3DS** (`3ds`: the swap stays) and **N64** (`n64`: always skipped). Game log
  `gameplay: ... idle_animations=mixed|3ds|n64 ...`.
  Cost: one hook per fidget choice (every other idle cycle).
- **Check [not done on the console]:** child, Link's house, stand still unarmed for ~1 minute: besides the look-around,
  tunic and foot-tap fidgets, Link stretches with the relax voice (OoT3D: the tunic instead). Same as adult in
  Kakariko. Sword and shield drawn, stand still: Link adjusts his shield with the shield sounds (OoT3D: the sword
  swing); with only a sword drawn (no shield owned) N64 also shows it. 3DS: the old OoT3D fidgets; at random: both.
- Tests: `oot3d_n64_idle_animations_tests` (every fidget type × modelAnimType against a model of the game's block with
  and without the swap; the two animations; refusals; the three settings and the coin; the config file).

### TAS shader corpus: 81 texts from a Citra replay with this fork's generator (user, 11/13)
- **Why:** missing shaders were found one area at a time from players' logs. Upstream (coccofresco) ships a
  TAS-recorded SPIR-V corpus (`forge/shader-corpus/portable.o3ps`, 7,567 entries) that can't be turned into our
  texts (no source or PICA state; its generator drifted, 0 of 107 console texts identical), so its method was
  repeated with our generator.
- **How (`oot3d-work/tas-corpus/`):** Citra Nightly 1796 (b05b5b3) replays the TASVideos all-dungeons movie 6281M
  (repaired with `repair_ctm_repeated_pair.py`) on the USA initial-revision ROM, 1x, hardware shaders, ~68 min;
  its transferable cache (384 records) goes through `oot3d_native_pica_cache_inventory --dialect
  citra-legacy-v1`, the deko3d translation and `ShaderTextKey` (`collect.sh`): 336 fragment texts, 0 failures,
  255 already in the pack (byte-identical keys), 81 new → `$OOT3D_WORK/shaders/tas-corpus/`, which
  `build-fork.sh` compiles with the console texts. 38 of the 63 console-missing texts the upstream corpus covers came
  out with the exact key; the others are register states Citra's cache folds together or areas the route skips
  (the Ice Cavern, Zora's River and Fountain barely), so players' logs still matter.

### Free camera below the ground in the Forest Temple (user, after 0.2.3, 11/12)
- **Seen:** "the camera does not stop at the ground sometimes as it does for the walls, it can go
  underground" in the Forest Temple.
- **Cause:** the free camera's only collision is the game's `Camera_BGCheckInfo` (`0x003553FC`) on the
  line from Link's head to the eye, and the game's camera line test skips polygons whose first vertex
  index has the ignore-camera flag (`0x2000`; `0x4000` entities, `0x8000` projectiles). The game's own
  camera rarely looks from below the floor; the free camera does when it is tilted down. Floors with
  the flag, from the scene files (`scene/<name>_info.zsi`, command 0x03; 20-byte polygons, 6-byte
  vertices): the Forest Temple 78 (3.2% of its floor area; most of it one floor at height 309 around a
  264x242 opening, at x -217..455, z 116..868), Spirit Temple 1.0%, Kokiri Forest 0.6%, Jabu-Jabu
  0.4%, Shadow Temple 0.3%, Hyrule Field 0.3%, Fire Temple 0.2%, Water Temple 0.1%; the Deku Tree,
  Dodongo's Cavern and the Temple of Time none. The Forest Temple's moving rooms (`zelda_mori_hineri*`)
  have none.
- **Fix (`CommitTopScreenFreeCameraCollision`):** the static collision (GlobalContext + 0xA98, laid out
  as in the file with its lists relocated, as the camera data read at +0x24 already assumes) is decoded
  once per scene into its ignore-camera floors (normal y above 0.5, every vertex within 2 units of the
  polygon's plane, else left out: `DecodeTopScreenCameraIgnoredFloors`). Where the line from Link's
  head passes down through one, the eye stops one unit above it, as `Camera_BGCheckInfo` places it for
  other surfaces (`ClipTopScreenFreeCameraToFloors`): first the intended eye, then the eye drawn after
  smoothing. Crossing from below (Link under a ledge) or beside a floor stops nothing. On the real
  Forest Temple data the decoder finds the 78 floors and stops an eye at height 310 over the big
  floor, not over its opening.
- **Log:** one game log line per scene the free camera works in, `free camera: scene 0x.., N floors
  the game's camera test passes through now stop it`; the summary has
  `topscreen_camera_ignored_floors` and `topscreen_camera_ignored_floor_stops`.
- **Test:** `oot3d_top_screen_mod_profile_tests` (ignore-camera floors: decoding, the clip, and a free
  camera update with the eye tilted 45 degrees below a flagged floor). Guards "free camera sank below
  some floors ..." and "free camera floors ...".

### Controls > Shortcuts: Item R / Item L (user, after 0.2.3, 11/12)
- **Seen:** the Shortcuts D-pad list said "Item ZR" and "Item ZL" (SingleScreen's names) while the
  items are on R and L and the HUD says R and L.
- **Change:** `DrawTopScreenActionBindings` takes the same rule as `SetTopScreenSwappedItemLabels`,
  from the bindings being edited: "Item R" / "Item L", or "Item ZR" / "Item ZL" once "Swap shoulders /
  triggers" has moved the items to ZR / ZL. The config words (`item_zr`, `item_zl`) are unchanged.

### SariaUI interface: L3+R3 > HUD > Interface (`config/interface_saria`, user, 11/28)
- **Asked:** SariaUI (tgacquin/oot3d-sariaui, an Azahar fork for the USA game) as a second look
  that players can switch to, keeping Single Screen.
- **Shape:** a skin over the TopScreen profile, not a third `--ui-profile`: its controls, camera,
  gyro and settings stay, and each screen ported from SariaUI is drawn its way instead. The choice is
  a file read once at window setup (`oot3d_saria_interface.h`; the hooks are fixed then), so the
  panel says "Restart required". Game log line `interface: saria|single_screen`.
- **Default since 0.2.9 (user, 12/01):** `interface_saria` (empty) is a compiled default in
  `oot3d_config_defaults.cpp` with `InLegacyZip` false, so `SeedConfigDefaults` writes it once into
  every install that has no record of it: new installs start in SariaUI and 0.2.8 or older installs
  (record or legacy zip files) switch once; Single Screen chosen afterwards (file removed) stays,
  since `config/defaults_applied` lists it. Seeding runs in `main` before the TopScreen import and
  the window, so a first start already has SariaUI's hooks (no restart). Without the TopScreen pack
  (custom_ui01 not downloaded yet, or declined) SariaUI still runs: the bridge leaves out the
  custom_ui01 draws (`mTopScreenUiAtlasAvailable`), items I and II keep the game's I / II letters
  (`oot3d_saria_hud_buttons.h`), and the Items slot bar
  keeps I / II (`saria_pause: slot bar I / II (no custom_ui01)`). Test:
  `oot3d_config_defaults_tests` (`TestSariaInterfaceDefault`, `TestLegacyInstall`).
- **Ported so far, the title prompt** (`oot3d_saria_title.h`, from SariaUI's `title_hooks.h`):
  OmoteUraSelector queues PRESS START on render target 6, the lower screen, which this port never
  shows. After its `mov r1, #6` (0x002E7AA8) the hook sends only that sprite (the owner's +0x10C
  record, 208x32) to target 5, 70 units lower and 40 to the right (the 320-wide layout centred on
  400), at 0.55 times its size about its centre: SariaUI shows its own textbox-font PRESS START
  (`title_prompt.h`, 86 units of ink at 0.75 units per pixel), and the native lettering spans 158
  units, so 0.55 gives it SariaUI's width. The draw at 0x0043FE14 (reached by fall-through, so hooked
  at 0x0043FE18) scales its alpha by the copyright's, and both returns (0x0044016C, 0x00440194)
  restore the native word. SariaUI's layout-editor offsets for the logo (its sites 0-2, identity at
  the default layout) and its font-drawn prompt mesh are not ported.
- **Hooks:** 4 gates (`saria_title`), only with the interface on; 0x002E7AAC and 0x0043FE18 are
  observed sites (mid-block). The product refuses a title module without those block starts while
  the interface is on. The hooks check 12 EUR words (`kSariaTitleCode`) once and stay off if any
  differs.
- **Addresses:** SariaUI's USA Rev 1 literals were translated with
  `tools/oot3d/sariaui/usa_to_eur_map.py` (1,020 of 1,021 data addresses, no mismatched hook site);
  the porting inventory is `~/workshop-OOT/sariaui/porting_inventory.md`.
- **Test:** `oot3d_saria_title_tests` (prompt moved, other sprites and other code untouched, fade and
  restore), `oot3d_native_block_entry_hooks_tests`, census.
- **Console (11/28, sys-autopilot):** PRESS START shows under the logo and pulses with the
  copyright; Start reaches file select as before.
- **Ported next, the gameplay HUD and D-pad** (`oot3d_saria_hud.h`, `oot3d_saria_hud_layout.h`; from
  SariaUI's `hud_hooks.h`, `hud_layout.h`, `hud_fade.h`, `hud_buttons_layout.h`, `hud_defaults.h`,
  `user_hud*.h`, `screen_model_hooks.h`, `minimap_control.h`, `minimap_bounds.h`, `heart_pulse.h`,
  `atlas_seams.h`, `dpad_layout.h`, `dpad_hud.h`):
  - **Design (decided):** SariaUI's placement is applied through the Single Screen compositor.
    SariaUI queues the lower-screen HUD model (PauseTouchButtons, 0x0050AF34) a second time on the
    upper screen, moves its fresh upload per element, and its Vulkan rasterizer drops each screen's
    other triangles (`HUD::KeepTriangle`). This port has no such filter, but Single Screen already
    draws that HUD on the upper screen as host primitives. Under SariaUI the same native quads
    (hearts 63-82, magic 59-62, rupee 26, key 27, carrots 86-91) and the native rupee and key
    counters are copied with SariaUI's own per-element math (`MoveQuad`, its `Quads`: anchor, scale,
    `TopPose` routing offsets, heart spacing, magic row); the Single Screen button circles, item
    icons, labels and counts are moved and sized onto SariaUI's button diamond and B, and the D-pad
    (our `custom_ui01` cross and icons) is moved into SariaUI's D-pad slot (`RelocateSariaHudControls`)
    at Single Screen's on-screen size: cross 28 and icons 14 at Single Screen's HUD scale
    (`topscreen_ui.json`, 0.75: a 63-pixel cross cell at 720p), times the player's D-pad and overall
    scale over SariaUI's default (`saria_hud.ini`), grown right and down from the top-left corner of
    SariaUI's group (its icon slots 20 out, 20 wide) so it keeps SariaUI's margin to the screen edge
    and the magic meter. Before, it took SariaUI's own D-pad size (a 19-pixel cross against Single
    Screen's 48). The guest-drawn
    parts keep SariaUI's guest edits: its HUD site 1 at the Single Screen A-atlas hook 0x0042B884
    (A, special B, Navi's label, map arrows, clock, minigame quad), its model-view site 0x003FB918
    (minimap and markers with the visible-corner lock, timer, minigame, Shard of Agony, targeting;
    hooked at its block start 0x003FB910, `[r4+0x354]` and `sp+0x20` read there) and its loading-icon
    site 0x0041F29C (hooked at its block start 0x0041F280, the rectangle already at `sp+0x44`).
    **Rejected:** porting SariaUI's routing (HUD sites 0, 3, 4, 6-8: the second queue entry, the
    staged counter preparation, the material alpha) plus a triangle filter in the PICA backend; it
    needs renderer work for the same picture and would duplicate the Single Screen compositor.
  - **Layout:** SariaUI's shipped one (`presentation.ini` [HUD]: padding -2/-3/-3/-4, overall scale
    0.9446, its poses), resolved as its `GetEffectiveLayout`. The player's own offsets are its
    UserHUD keys in `config/saria_hud.ini` (flat `UserHUD/hearts/x=4` or a `[UserHUD]` section),
    read at start; no editor. SariaUI draws its upper screen at 16:9 with the 400-unit UI centred
    and its layout reaches 40/3 units past either side (the D-pad's left icon, II's rim, the
    minimap corner). The game's HUD view (the UI scope of the HUD draw at 0x0042B9F4: A, the
    minimap, SariaUI's guest-drawn bubbles) is presented the same way in the deko3d backend
    (`Fast::Oot3d::GlWideHudView`: its draws that would sit on the centred canvas are stretched over
    the widened target like the scene, their projection's clip-y row divided by the widescreen
    factor, as SariaUI's `clip_scale_y`; covers of the whole target keep stretching as before), and
    the host HUD goes on the 16:9 UI canvas moved 40/3 units right (`PlaceSariaHudOnWideCanvas`):
    one space for bubbles and icons, II whole inside the right edge. The HUD touch targets keep the
    400-unit canvas. Only deko3d presents the HUD view that way; with the GL renderer
    (`config/renderer`) the SariaUI HUD stays on the 400-unit canvas, and with Single Screen nothing
    changes.
  - **Behaviour kept from SariaUI:** the HUD fades with A's drawn opacity at 1/150 ms and with
    fullscreen covers (`hud_fade.h`; A's material alpha is captured since the next slice), half the
    native heartbeat, the magic meter's seam UVs, Navi's call pulse on the D-pad (speed 1.66), no
    buttons, D-pad or native HUD in its minigame mode 4, the native special B (modes 1-5) instead of
    ours. Our input layer, minimap toggle (map hidden: arrows collapse, Single Screen's +3000 stays)
    and D-pad mapping stay; Single Screen's minimap relocation (`ApplyTopScreenPauseProjection`,
    now `relocateMinimap`), HUD scale and margins, A-atlas transform, timer relocation and special-B
    copies are off under SariaUI. The pause pages and their layout patches stay Single Screen's
    (`kVerifiedLayoutPatches` are all pause-page values; none is a HUD one).
  - **Not ported in that slice** (done in the next one, below): the renderer styling, SariaUI's own
    bubbles and sword, `hud_return.h`, the minimap's ocarina exit fade, rumble. Still not ported:
    SariaUI's D-pad icon assignment (Navi/ocarina/boots: our D-pad mapping keeps its icons, in
    SariaUI's slots).
  - **Hooks:** 2 gates (`saria_hud`: 0x003FB910, 0x0041F280), both existing block starts, so no
    observed site, program regeneration or product-count change; the product refuses a module
    without them while the interface is on. 41 EUR words (`kSariaHudCode`) are checked once; if any
    differs, the Single Screen HUD stays.
  - **Test:** `oot3d_saria_hud_tests` (layout numbers, ini offsets, copied quads per element, A
    atlas, model views, loading icon, control anchors, 16:9 canvas, fade, differing code changes
    nothing), `oot3d_top_screen_mod_profile_tests` (projection without relocation),
    `oot3d_native_block_entry_hooks_tests`, census, guards.
- **HUD, second slice** (branch `saria-hud2`): the rest of SariaUI's HUD.
  - **Renderer styling** (`oot3d_saria_hud_style.h`, `oot3d_saria_hud_textures.{h,cpp}`; from
    `magic_meter.h`, `heart_contour.h`, `ammo_backdrop.h`, `carrot_animation.h`, `magic_lens_pulse.h`,
    `hd_rupee_font.cpp` and the HUD parts of its `glsl_fs_shader_gen.cpp`). SariaUI does this in its
    Vulkan HUD shader; our host HUD backends only sample a texture and multiply a colour, so the
    same per-texel results are computed into textures, asked for by a `saria/...` semantic name of a
    provider placed in front of the UI renderer's only under SariaUI (a texture it cannot build
    draws as nothing). Hearts: tint (1, .09, .09) x1.03 and the outline/double-defence rim, a padded
    copy of each atlas cell (`QuantizeUvPerUnit`: a pulsing heart reuses a few sizes). Rupee gem: its
    faint drop shadow. Magic meter: shadow, white contour ring (grey/white Lens pulse), 0.75 black
    backdrop and the fill clipped by the rounded corners (a solid fill colour; SariaUI keeps the
    fill texel's highlight). HD numbers: SariaUI's thin and bold glyphs (digits and colon only,
    `oot3d_saria_number_glyphs_data.h`, `tools/oot3d/sariaui/extract_number_glyphs.py`) in padded
    cells so the outline is not cut; rupees and keys thin with shadow and outline, ammo bold with
    shadow and the soft backdrop, with the [HDNumbers] text poses and spacing. Carrots: spend bounce
    after 0.22 s, fade with the riding HUD, drop shadow.
  - **The game's own number draws** (timer, scores, Skulltula tokens): `PublishHdNumbers` builds the
    HD digits in num_all00's own layout at 4x (timer look: thin, outlined, red bank) and publishes it
    with the atlas' exact base-level bytes (`oot3d/renderer/texture_substitution.h`); the deko3d PICA
    backend draws that image for a texture with those bytes, before the texture pack. One look for
    all of them (SariaUI varies it per counter); the outline stays inside each native cell.
  - **Bubbles and sword** (`oot3d_guest_ui_mesh.h`, reusable for pause/maps; `oot3d_saria_hud_buttons.h`;
    from `guest_ui_mesh.h`, `guest_texture_transfer.h`, `hud_buttons.h`): meshes built in the SDK
    linear heap and drawn by the game, a chain of native calls (allocate 0x002A8BDC, mesh 0x00348F34,
    model 0x0034897C, uploads 0x0036759C/0x00317D1C/0x002F9934, draw 0x003F9680) each returning to
    the hook pc, the render queue's pass draw 0x002FEA30 (pass 5; SariaUI's HUD site 4 is 0x002FEA38),
    handled before every other observer so they see the entry once. B/X/Y/I/II bubbles from the A
    model's hud_all00 tiles and B's sword from the lower HUD's quad 35 (since 12/03 the sword is
    Single Screen's host copy instead, *B's sword and letter in HD* below). When they drew, the Single
    Screen circles and labels of the button lanes are hidden; its item icons and ammo counts stay,
    above them, and the letters are drawn by the host after those (see *Letters, R/L* below).
  - **Letters, R/L (11/30, hud-overlap)**: the letters were a guest mesh of menu_cursor00 and every
    host primitive draws over the game's, so the item icons covered them (english.8: the bomb's
    fuse over I, the bottle's cork over II, the boomerang touching X). They are host primitives now
    (`SariaHudButtons::AppendLetters`, layer 14, menu_cursor00 asked for ahead), appended after the
    item icons, ammo counts, the shift layer's faces and SL/SR, as SariaUI draws its text after its
    items and counters; the icons keep their size and place. Items I and II read R and L, the
    Switch shoulders they are on (as Single Screen's lanes, *Labels R/L*): custom_ui01's R of ZR
    and L of ZL (the whole ZR/ZL after Swap shoulders / triggers) as high as a letter cell, centred
    where SariaUI centres its I and II (its own I/II cells without the TopScreen atlas). A half
    whose controller is a sideways Joy-Con (no D-pad, no R/L: `SetShoulderItemsShown(mDpadShown)`)
    draws no R/L bubbles, labels, icons or counts: B, A, X and Y only. Its shift layer (L3 held)
    turns Y to item I, X to item II, A to the Ocarina and B to View as before, and puts SL and SR
    (the D-pad's left and right) in R's and L's places in the rail's order held sideways
    (`PlaceSariaShiftSides`; SL, the left shoulder, where item I was, SR where item II was, SL left of
    SR) at the lanes' size, turning in with the faces; before, they were
    moved with Y and item I and sat behind X's and II's bubbles (int.2 e-11). The Items page's
    slot bar reads R and L too since *Slot bar R/L* (below). Tests: `oot3d_saria_hud_tests`
    (TestLetters, TestShiftSides: no overlap with any circle
    or letter and inside the canvas, full screen and 320x360 / 853x240 halves).
  - **Letter outline (11/30, letter-outline)**: over a light icon the yellow letters were hard to
    read (english.9 screenshot #10: the bottle's orange cork under L). SariaUI's art has no outline,
    so `AppendLetters` draws one from each letter's own glyph: 8 black copies (85% of the HUD's
    fade) half a screen unit around it (1.5 px at 720p full screen), all appended before
    the letters on the letters' layer, so above the item icons and ammo counts and under every
    letter. The letters keep their size, place and colour; on a plain circle only a thin dark rim
    is added. Tests: `oot3d_saria_hud_tests` (TestLetters: the outline copies are the letter's
    glyph, black, all around within half a unit, drawn after the icon and before the letters).
  - **Shift-layer items as native (11/30, hud-match)**: on a sideways Joy-Con's half (int.3
    h-02-L3) the bomb flipped into Y and the jar into X kept item I's and II's native frames, which
    fill their 32-unit circles (X's and Y's icons are 22 units: payload table 0x005D33C8 moves each
    slot's corner, so `TopScreenNativeItemSlotFrame` is twice the lane centre's distance from it);
    they sat 5 units down-right and larger than an item equipped there. The flip now draws the source
    icon in the target button's own native quad (its frame from the region when the game parks it),
    with its own colour (the item's usability); the counts already moved lane to lane, where a
    native count draws (`TopScreenNativeAmmoDigitRect`). SL/SR under SariaUI
    (`TopScreenShiftSideSize::FaceItem`) are an item in X's circle: its icon size and its count's
    digits (AmmoCounter, so SariaUI's HD numbers at the circle count's size; they were the D-pad's
    small native digits), lit with the face buttons' alpha and dimmed only when refused (they took
    the D-pad cross's group alpha and the moving-camera View alpha, so drew faint). Single Screen
    keeps its 18-unit sides clear of its circles. Tests: `oot3d_top_screen_hud_touch_tests`
    (TestShiftLayerFaces: real per-slot sizes, the flipped icon's rect equals a native Y/X item's,
    a parked Y, item I's count digit for digit on a native Y count),
    `oot3d_top_screen_mod_profile_tests` (D-pad sides: lit, FaceItem size and ammo),
    `oot3d_saria_hud_tests` (TestShiftSides: X-circle icon size, HD digits equal to X's count, full
    opacity, still no circle/letter overlap at full screen and both halves).
  - **SL/SR and D-pad count colours (11/30, ammo-color)**: english.9's SL showed a full 20 Deku
    Nuts grey (the D-pad's counts were only grey/white) while the circles' full counts are green.
    `TopScreenAmmoCountColor` applies the game's rule (OoT's Interface_DrawAmmoCount): grey (100)
    empty, green (120,255,0) at the capacity of the save's upgrade level (upgrades +0xB8: sticks,
    nuts, bomb bag, quiver, bullet bag; bombchus 50, beans 15), else white. Tests:
    `oot3d_top_screen_mod_profile_tests` (D-pad sides: full/partial/empty on SL).
  - **A's flip at 60 FPS, and its action word (12/02, abutton)**: user, last check before 0.2.9:
    "there's a HUD issue when the A button swaps from Attack", then "the attack button becomes a
    squished circle LOWER, below the HUD". The flip is the game's own (EUR 0x0042B1B8, A owner+0x54
    counting 0-8 from the change at 0x0041DF8C): circle 38, 18, 0, 18 units tall, word 18, 12, 4, 12
    (switching at step 3), then a widening pop (x ±2/±4/±2), about the circle's centre (368,214).
    **Cause:** `MoveQuad` (as SariaUI's `Quads`) leaves a quad with zero height or width where the
    game put it, so at step 2 the 0-tall circle stayed at the native (368,214), bottom right, while
    steps 1 and 3 were on SariaUI's A. Its 30 FPS frame shows nothing (0 tall), but the 60 FPS
    in-between frames on either side blend the circle's corners between SariaUI's A and (368,214):
    a squashed circle about halfway down the screen, under the HUD. The capture (clips42, 30 FPS)
    holds only game frames, where the squash is centred on A. **Fix:** only a point (an unused
    sprite) is left; a line is routed with its element, so every flip step squashes about
    SariaUI's A centre. Single Screen's transform routes every quad and never had this.
    **Word:** the native word is a 64x18 cell of hud_all00 over the 38-unit circle; the 3DS has
    nothing beside A, but under SariaUI it ran past the circle under B ("Attack" 108 px over a
    70 px circle at 720p). It is now drawn at Single Screen's 0.68 (`SariaHud::kActionLabelScale`,
    `ScaleQuad` about its own centre before the layout's transform), about the circle's width. The
    circle is drawn while a word shows: its rim profile is the same with and without "Attack" (luma
    93 inner shadow, about 140 rim on 115-130 of ice), only faint on light ice. Player 2's half goes
    through the same hook (its own bridge). Tests: `oot3d_saria_hud_tests` (TestActionLabel: at
    each of the 9 steps the circle is routed and its centre is SariaUI's A centre, not the native
    one; the word at 0.68 of its size, centred, within 1.15 circle widths; a parked word not scaled).
    Console check, SariaUI at 60 FPS: draw and sheathe the sword (Attack / Put Away / none). The
    circle should squash and pop in place, never below the HUD, and the word should sit inside it.
  - **B's sword and letter in HD (12/03, sariahd)**: user, 0.2.9: "we don't have HD HUD textures on
    the SariaUI: the sword and the B are SD" (clips42 hud01: the sword pixelated, the B and A letters
    tiny next to X/Y; "Attack", from the same hud_all00 as the bubbles, crisp).
    **Cause, sword:** it was a guest mesh (SariaUI's IconQuad) of the lower HUD's quad 35 drawn with
    that HUD's sampler: the game's menu_top_parts00, which TopScreen's override
    (`TopScreenTextureOverrideRuntime`, `atlas_overrides.o3tu`) rewrites in the PICA draw's payload,
    so the PICA path hashed the rewritten bytes and no pack image matched (the HenrikoMagnifico
    `BB00B25B` image and TopScreen's `topscreen_hd/` image are found only by the UI renderer, by the
    game's own bytes): a ~25-texel 1x sprite in a 24.3-unit box, 73 px at 720p handheld (~2.9 px a
    texel), 109 px at 1080p docked (~4.4). Single Screen draws the same quad 35 as a host copy
    (`AppendTopScreenNativeTouchCopies`) through the UI renderer: the 1536x768 (3x) image, ~1 px
    a texel. **Fix:** under SariaUI that copy stays: `RelocateSariaHudControls` fits it where
    SariaUI fitted its sword (`SariaHudButtons::ItemPlace`, 30 units at the item offset, its longer
    side), hidden for a native special B or hidden items; the shift layer's View squeezes it as
    Single Screen's. The guest sword mesh (and `GuestUi::Mesh::OverrideSampler`, its only user) is
    gone. Without packs the copy shows the game's own sprite, as the mesh did.
    **Cause, letter:** B's letter was hud_all00's own (the B tile has it; the pack's 3x hud_all00
    applies), a 7-row glyph: 4.3 units, 13 px at 720p / 19 px at 1080p, minified with no mipmaps,
    while X's and Y's letters are 8.3-unit menu_cursor00 cells (25 px) and Single Screen's B label
    (menu_top_parts00's B, the same 11-row art) ~25 px. **Fix:** with TopScreen's HD art
    (`mTopScreenUiAtlasAvailable` and menu_cursor00 loaded; `SetHostBLetter`) the B bubble is drawn
    without it (the tile's lower half, the top one mirrored, as X's from A's tile; 10 bubble quads)
    and `AppendLetters` draws menu_cursor00's B cell (96,48) in its bubble as X's letter is in X's
    (8.6 units: 26 px at 720p, 39 px at 1080p; the HD image's 45 texels a cell), outlined, after
    the icons. Without the TopScreen pack B keeps its own letter. Item icons (X/Y/I/II, D-pad, the
    L3 layer) were already Single Screen's host copies; player 2's half goes through the same
    bridge code (its own `mTopScreenUiAtlasAvailable`); the Items slot bar's R / L now come from the
    HD atlas (*Slot bar R/L*, below). Tests: `oot3d_saria_hud_tests` (TestHdB: the copy kept,
    placed and fitted, hidden for a native B; the letterless B's UVs; B's letter cell, size and
    place; fails without the fix), `oot3d_saria_pause_tests` (TestSlotLetters: the 3x art), guards.
    Console check (both interfaces, HD textures and TopScreen pack on): B's sword should look as
    smooth as Single Screen's (no visible texel steps), and the B letter as crisp and as large as
    SariaUI's X and Y; the Items page's R / L on the slot bar as sharp as the HUD's.
  - **Return after menus** (`hud_return.h`): one 150 ms envelope from A's first draw after the pause
    menu, ocarina or save prompt; A's material alpha is set at the model draw's entry 0x003FB9AC (its
    colour is copied from model+0xF0) and put back at its upload's return 0x003FBA10 (SariaUI edits the
    stack copy at 0x003FBA04). The fade target is A's material x vertex alpha as captured in that
    frame's HUD draw, 0 when the draw leaves A out (as `hud_fade.h` Begin): with A's vertex alpha as a
    fallback, the console showed our icons, hearts and magic for a few frames after the pause menu
    before A and the bubbles came back. Hearts and magic do not slide in; the parked rupee number
    shows where it returns to.
  - **Minimap ocarina fade** (`minimap_control.h` InstrumentFade): when the ocarina opens the map is
    submitted once more from the HUD draw's entry 0x0042B9F4 (its fade site 2 is 0x0042B9F8; the call
    returns there), the native gate's draw is skipped at 0x0042BB28 (to 0x0042BBB8), submissions are
    seen at 0x00441F28 (its fade site 1, 0x00441F44, is past the loading gate, re-checked), and the
    map models' material alpha fades out and back in.
  - **Rumble** (`oot3d_saria_rumble.h`, `oot3d_saria_rumble_output.cpp`; from `rumble.h`,
    `rumble_hooks.h`, `fishing_rumble.h`): L3+R3 > Controls > Rumble (P1 and P2),
    `config/saria_rumble` retained, live in Single Screen and SariaUI. Its 22 event sites: 13 are past their block start in EUR, each hooked
    at its block start (straight-line blocks; the values the site reads computed from the block-start
    state: the stored r7 of the bomb, the action and 120.0 literals, the fish hook's
    s0 = 120 + length x s20/s28); damage at Health_ChangeBy. Motors: libnx
    `hidInitializeVibrationDevices`/`hidSendVibrationValues` (handheld, player 1 Pro Controller,
    Joy-Con pair; 160/320 Hz), changes only; `rumble:` lines in the game log (devices, first 64
    events). As in SariaUI, the Shard of Agony's sound and HUD icon stay off while it is on. A Switch
    Lite has no motor: verified by host tests and the log.
    *Player 1's controller (11/30, `smallfixes`, english.11):* the motors were the handheld's and
    controller 1's whatever player 1 played with: player 2 on controller 1 felt player 1's hits and
    player 1's Pro Controller on 2 nothing. Now the handheld and the controllers of
    `SplitScreenJoin::PlayerOneRumbleControllers` (controller 1 on SDL's pad 0, else player 1's own
    controller chosen by use on the title, none when controller 1 is kept from player 1), each as a
    Pro Controller, a pair (or one side of it) and a lone Joy-Con (`NpadJoyLeft/Right`, one motor)
    (`SariaRumble::VibrationDevices`); a change stops the old motors and sets up the new
    (`rumble: player 1's controllers (bits) N: D vibration device(s) ready, R refused`). Test:
    `oot3d_splitscreen_probe_tests` (TestPlayerOneRumble); guards.
    *Player 2's rumble (11/30, `p2rumble`):* player 2 had none (its instance ran no rumble hooks).
    Instance 2 now installs the rumble group and Health_ChangeBy independently of its interface
    (gameplay_options' gate, for damage) into its own `SariaRumble::Runtime`
    (`SplitScreenPlayerTwo::Rumble`), reading its own guest memory on its thread; the damage
    multiplier stays player 1's there (`ScaleDamage` false: player 2's damage unchanged). The session
    samples it each frame into `sariaRumbleTwoOutput` (`Output{2}`: no handheld) for
    `SplitScreenJoin::PlayerTwoRumbleControllers` (the controller that joined, while Booting,
    Revealing, Playing; none from Covering on, which stops its motors; a new join sets them up again).
    Player 1's never reaches player 2's controller and vice versa; the Controls rumble toggle
    covers both without requiring P1's SariaUI. Log: `rumble: player 2's controllers (bits) N: D vibration device(s) ready, R
    refused` when motor targets initialize/release, `rumble: player 2: <event> amplitude A ... to controller N` (first 64
    events of each join). Census unchanged (no new PC). Test: `oot3d_splitscreen_probe_tests`
    (TestPlayerTwoRumble); guards.
    *Controls cutover (12/06):* the old Interface-only checkbox and P1-interface output gate are
    removed. Cold zero-amplitude output does not initialize motors. `TestPlayerTwoRumble` passed;
    the real ImGui Controls widget passed off→on→off with matching live state and persisted flag
    (`triaevum_f1_settings_smoke --controls`, 271 assertions). Physical Switch motor acceptance
    remains pending; host output counters are not tactile proof.
  - **Hooks:** 27 more gates, all existing block starts (census 410): no observed site, the program
    unchanged. 63 EUR words for the HUD, 8 for the guest meshes, 25 for rumble are checked.
  - **Tests:** `oot3d_saria_hud_tests` (styling textures and geometry, HD cells and native-layout
    atlas, texture substitution match, bubble geometry, rumble cues), hook lists, census, guards.
- **HUD entry timing** (branch `hud-delay`, 11/30): the game log has one `hud entry:` line per scene
  entry (`oot3d_hud_entry_timing.h`): from the first picture frame, when the picture is full, when
  SariaUI's GameplayReady (`+0x5C2D`, `+0x7F12`) holds, when the game's A and our HUD first draw and
  are full, then a trace of every change of the states that can hold them back (hud_return
  Hidden/Seen/Returning, paused, ready, A's draw and alpha, save menu, ocarina, pause pages,
  minigame, and the parts of the compositor gate `ReadTopScreenHudCompositorGate`).
  - **Measured (hud.1-3, file 3 in Link's house):** `+0x7F12` clears 33 ms after the picture is
    full; it is not what holds the HUD. On both interfaces the game draws A, and the compositor gate
    opens, in the same frame, when Gameplay_InCsMode ends (the spawn's cutscene state, gate part `c`);
    our HUD follows within 2-4 ms and fades in 150 ms. Leaving the house: the game's A at 433-589 ms,
    ours full at 600-758 ms, the same on both interfaces.
  - **The ~2.5 s on a file load is a freeze**, not the HUD: `hitches.txt` shows a 690 ms render
    frame then a 1.23 s logic frame (game_ms ~720, guest_ms ~15: host work on the game thread) at
    the same game frame in every SariaUI load (4/4, also with `config/texture_pack` off) and in 1 of 3
    Single Screen loads (another had a 1 s render hold). Under SariaUI it lands after the picture is
    up (the spawn sparkles stand still on screen), just as the cutscene state ends, so the HUD shows
    after it; the HUD code itself adds nothing.
  - **Found (hud.4, `host stall:` lines and `logs/stalls.txt`):** the freeze is SariaUI's HD digits,
    built on the game thread at the HUD's first frame: the HD numbers image for the game's own number
    draws (`PublishHdNumbers`, 715 ms, in `ui build`) and the rupee (892 ms) and ammo (250 ms) digit
    atlases (`BuildNumberAtlas`, first Resolve in `ui prepare`, 1.2 s). Every stall sample was inside
    `BuildNumberAtlas`. Leaving the house reused them, so only a load froze.
  - **Fix:** both are made with `std::async` ahead of the HUD: the digit atlases are asked for with the
    HUD textures from the title screen (`HudTexturesAhead`, `SariaHudTextureProvider::RequestAhead` /
    `PollAhead`, kept by variant and base pixels, so another address or a second load reuses them) and
    the HD numbers image every frame from the title screen (`PrepareSariaHudAhead`). A Resolve before an
    atlas is made holds those digits (provisional, the game's art standing in) and never waits. Never
    `std::thread::detach` on the Switch: libnx has no `__syscall_thread_detach`, so detach throws and
    the joinable temporary terminates the game (hud.5 closed ~1 s after launch).
  - **Diagnostics kept:** `host stall: <what> N ms` game log lines past 20 ms (UI ahead/build/prepare/
    queue/render, each UI texture resolve, `oot3d_host_stall_scope.h`), and the hang watchdog samples a
    game or busy render thread stalled 150 ms+ every 100 ms into `logs/stalls.txt` (PC, LR, return
    chain; `aarch64-none-elf-addr2line -f -C -e oot3d_native_game.elf <+offsets>`).
  - **The HUD's first frame after a file load** (english.8, 11/30): `host stall: ui prepare 58.0 ms`
    and `ui render 39.9 ms (gameplay_hud)`, ~0.1 s, at every first HUD of a boot (int2: 56.8-58.6 +
    39.5-53.8 ms; Single Screen 37.5 + 21.1 ms). That frame resolved (read, decoded, identified in the
    pack) and uploaded (deko3d image + staging block, uncached copy) every HUD texture at once: the
    asked-for-ahead ones (`HudTexturesAhead`: the HUD atlas, item icons, number glyphs, SariaUI's two
    1584x624 digit atlases, menu_cursor00, custom_ui01, the item and ocarina pages) and SariaUI's styled
    ones (`saria/sprite|meter|oval`).
  - **Fix:** once all are asked for, `N64UiFast3dRenderer::PrepareAhead` resolves one per frame (title
    screen on) as its first sight would and a render task uploads it (`Upload`: staged, then made
    resident in that frame), so the HUD's first frame finds them prepared and resident. Only final
    pixels are handed: a pack image or digit atlas still being made is polled every
    `kUiProvisionalPollInterval` calls, up to `kUiHoldPolls` polls, and a failed one is left to its first
    draw (which reports it). Player 2 does the same on its game's thread (`SplitScreenPlayerTwo::
    AfterRefresh`, its own revision; uploaded in the split view's render task), which also asks its pack
    ahead now. The game log says `ui ahead: HUD textures uploaded before its first frame, N so far
    (player 1|2)` when a revision's are all done.
  - **SariaUI's styled textures** (hearts, rupee gem, magic meter: ~21 ms of a desktop core for five
    heart cells, the gem and three meter shapes) cannot be asked for ahead: their names come from the
    HUD's placed geometry (cells and canvas scale, the meter's size), known once the compositor gate
    opens. While the HUD fades in (`SariaHudFadingIn`, its fade below 0.99 at the last presentation)
    `SariaHudTextureProvider` makes a styled texture's first sight on a worker (`std::async`, one each)
    and holds it (provisional, as the digits; the renderer polls a held one at every call), so they show
    a frame or two into the 150 ms fade; the native parts draw from its first frame. Once the HUD shows,
    a new one (a heart's pulse size, a new heart cell) is made at once as before, never held, and one
    still being made is waited for. Both players (`SetBuildStyledOnWorkers` from each one's bridge).
  - **Expected log (console):** at the HUD's first frame after a load no `host stall: ui prepare` /
    `ui render (gameplay_hud)` lines (both under 20 ms) [INFERENCE: not measured on the console].
  - **Tests:** `oot3d_n64_ui_renderer_tests` (`TestPrepareAhead`), `oot3d_saria_hud_tests`
    (`TestStyledOnWorkers`), guards.
- **Pause pages, first slice** (branch `saria-pause`; `oot3d_saria_pause.h`,
  `oot3d_saria_pause_layout.h`, from SariaUI's `pause_menu.h`, `gear_panel.h`, `atlas_seams.h`).
  - **Design:** SariaUI's route, not Single Screen's swap: the pages (PauseUi_Draw) are drawn in the
    upper pass at the UI queue's end (0x0030055C issues the queue's call, then PauseUi_Draw
    returning to 0x00300560), over the frozen gameplay, the preview model and the description; the
    lower pass's PauseUi_Draw then returns at once. Each part is moved in its fresh vertex upload
    (the upload entries write the slot themselves and copy 0 bytes), the page view is scaled 0.8 and
    moved 18 down at the model-view hook, and the routed span is presented over the 16:9 view like
    the HUD (`IsGlWideHudView`, the span's native value 0x00300560). Layout: SariaUI's
    presentation.ini [PauseScreen] (slot row above the items, stacked background, upright lower gear
    panels, its green gear panels as a guest mesh, slot tint, the preview, title and description
    poses, Items/Gear cursor steps for the moved layout).
  - **Single Screen stands down while the pages are routable** (the save menu too): no target swap,
    page suppression, wide Items page, dungeon icon shift, System redraw or page hints; its pause
    layout patches (`IsTopScreenPausePageLayoutPatch`) and page texture overrides are not applied
    under SariaUI. With the interface off nothing changes.
  - **Hooks:** 29 `saria_pause` gates and 0x00300560 (a UI view), all existing block starts (census
    439): no observed site or program change.
  - **Controls** (`SariaPauseMenuInput`, its `pause_input.h`): the game's L/R step Gear <-> Items <-> Map
    without wrapping by a short touch of the native tab (the Map tab stays hidden, R from Items opens the
    map); its ZR equips to I, its ZL to II. L3+R3 > Controls > Shortcuts > "SariaUI pause buttons"
    (`oot3d_saria_pause_buttons.h`, `config/saria_pause_buttons` = `bumpers`, no file = triggers;
    applied at once): **Triggers** (default, as in Single Screen) ZL/ZR change pages, R equips to I and
    L to II (the slots the bumpers use in play); **Bumpers** (SariaUI's original) L/R change pages, ZL
    equips to I and ZR to II. The choice swaps the open pages' roles of the game's L/R and ZL/ZR
    (`Remap`) only while those sit on the controller's two shoulder pairs (the defaults or "Swap
    shoulders / triggers"); with other bindings whatever is bound to the game's L/R changes pages.
    A shoulder held across a changed mapping neither reaches the game nor pages until released.
  - **Header** (`pause_header.h`): after the page draws (0x0041EECC, inside the routed span) the green
    header (the Items atlas's crop, tiled across the 16:9 view, header_overlay tint) is a guest mesh,
    then the page title is drawn again over it; it slides in on opening and out on closing. The
    Items draw's entrance counter and icon delay (its sites 12/13, 0x00434CA4 / 0x00434CB0) no longer
    hide the routed page's contents.
  - **Prompts** (`oot3d_saria_pause_prompts.h`, its `pause_prompts.h`): host UI over the game image
    with our font and drawn Switch glyphs, from the buttons in use: Items/Gear "ZL / ZR Change tab, A
    Choose, B Return, R - Equip to I, L - Equip to II" by default (Bumpers: "L / R Change tab, ...,
    ZL - Equip to I, ZR - Equip to II"), Map "Move cursor, Return", the page arrows (Items "ZR > Map",
    Map "< ZL Items"; Bumpers R / L).
  - **A sideways Joy-Con's prompts (11/30, pause-labels)**: a player whose controller is a sideways
    Joy-Con (the HUD's signal, `NativeA32InputFrame::NoDpad`; player 2's own pad in split screen) has
    no R, L, ZL or ZR: its prompts name its own buttons (`SidewaysGlyphOf`, as `MapSidewaysJoyCon`
    maps them): "SL / SR Change tab", "<stick> + Y Equip to I", "<stick> + X Equip to II", the arrows
    "SR > Map" and "< SL Items" (Bumpers: stick + X / Y change tabs, SL and SR equip). A held button
    is drawn as the stick glyph, "+", then the button. The slots keep the slot bar's names I and II
    (`EquipText`): its R/L (below) are a full controller's. Tests: `oot3d_saria_pause_tests`
    (TestPrompts).
  - **Slot bar R/L (11/30, slotbarrl, for english.11)**: the Items page's slot bar showed the game's
    I, X, Y, II while the HUD says R / L for items I / II. Those letters are not page art: native
    PauseItemsPage_Init (0x0046B554) builds a type-8 quad group (0x002F2448, 4 quads from table
    0x004D2630) at Items + 0x30 with menu_cursor00's cells: X (270,67) 11x11, Y (260,119) 11x11,
    I (270,8) 13x13, II (270,192) 13x13 (found offline in the EUR code.bin; the 37-quad Items atlas
    has no letters). CopyPositions moves them with the slot art. With the TopScreen pack's
    custom_ui01 (the HUD's R/L art) and a controller that has R and L (not a sideways Joy-Con,
    whose HUD draws neither), quads 2 and 3 are collapsed in their upload and their moved quads
    kept; after the Items draw (0x0041EE78, an existing hook) a guest UI mesh
    (`oot3d_saria_pause_slot_letters.h`) draws the HUD's cells there: custom_ui01's R of ZR and L of
    ZL (the whole ZR / ZL after Controls > "Swap shoulders / triggers", the HUD's rule,
    `SariaSwappedSlots`), each glyph (9 of its cell's 16 rows) as tall as the I or II glyph it
    replaces, centred on it, through the group model's matrix, with its colours and alpha. Its
    texture (the ZR and ZL cells with 4 texels around) is cut at start, since 12/03 (sariahd)
    from TopScreen's HD UI atlas when it is installed (`MakeHdTexture`, 3x: the HUD's own R and
    L art; any whole multiple up to 4x) into 256x128 RGBA8, else from the pack's native 512x256
    ETC1A4 custom_ui01 at 1x (before, always: 9 texel rows on a ~31-pixel glyph at 720p, as the
    mesh's own texture no texture pack image replaces it); `saria_pause: slot bar R / L from the
    HD UI atlas (3x)` in the game log. Shared
    with player 2. Being the page's own mesh it is placed by the page's view in full screen and
    in split halves (`kSplitPauseCanvasUnits`) alike. The help line then names the slots the same
    way in one prompt: "R / L - Equip to R / L" (Bumpers "ZL / ZR - Equip to R / L", swapped
    "Equip to ZR / ZL"). Without custom_ui01 or on a sideways Joy-Con: I and II as before. Tests:
    `oot3d_saria_pause_tests` (TestSlotLetters: collapse and capture, geometry, texture windows,
    the draw's calls; TestPrompts), `oot3d_saria_hud_tests` (TestSlotBarCells: the HUD's cells).
  - **Kept:** Single Screen's `pause_quad_group_*` and `quest_auxiliary_*` patches (the quest page's
    heart pieces and counters stay on the page as drawn, which matches SariaUI's Gear shot). The
    dungeon floor stones are hidden behind the floor line since the maps' step (below).
  - **Slide** (`pause_header.h`'s shared one, `SlideMotion` in `oot3d_saria_pause_layout.h`): on
    opening the panels come in from the left, the slot row from above and the page cards from below
    over transition_seconds (0.108 s, smoothstep), and leave the same way on the accepted close; a
    page change shows them at rest, the map pages' art stays. The travels reach past every part's
    edge in the 16:9 view (panels 508, slot row 72, cards 51 units). The motion is added in the
    parts' uploads (SariaUI re-animates them at its tick; ours uses the last routed frame's, one
    frame), the background's pose and the gear panels. On the accepted close the Items and Gear
    exits' native helpers (0x00433E5C / 0x00424A1C, `nop; bl`) report done only when the slide has
    left (at most 60 updates), then the routed draw stops (an open map's art stays to the end).
  - **Shadows** (`oot3d_saria_pause_shadow.h`, its `pause_shadow.h` and `assets/panel_shadow.h`, the
    64x8 procedural falloff texture, no game art): after the background (0x0041EE54) one guest mesh
    with the bottom gradient (cut around the brown panel), the panel's shade and right edge, the gear
    panels' rings (each cut where the other panel covers it) or the Items plate's ring and the slot
    row's bottom shadow; the map pages get their backgrounds' shades. The header's shadow before the
    header (0x0041EECC). The page cards' stones as 16 soft black copies from the live buffer, before
    the Items draw (0x0041EE68) or after the gear panels (0x0041EE78). Not ported: the arrow
    chooser's shadow (SariaUI draws it at the model draw just before the chooser's panel, inside the
    Items draw; no hook there), the dungeon pages' (the maps' step), the gradient's cut around the
    description plate (drawn over it anyway).
  - **Description** (`SariaPauseDescription`, its `pause_description.h`): Items/Gear descriptions
    (0x700..0x7FF) built and revealed in the selecting update: entry 0x00480818 marks it, the
    replacement wait (state 13) is cut to one update at the dispatch 0x00480830, the retired text's
    cleanup (0x00480BA0) is called keeping the frame, returning to the epilogue 0x00480BBC, which
    runs preparation and reveal again (8 passes at most), and the reveal loop (0x0048B5D8) gets a
    4096-character budget. Dialogue keeps its pace.
  - **Mid-block sites done at block starts:** the tab press states (its 17/18): the jump-table
    cases of the pressed states (Items 0x004454D8/0x004455F8/0x00445598, Gear 0x00438D50/0x00438E10/
    0x00438E70) continue as the resting case with r1 = 2; the arrow chooser's dim (its 20, the call
    at 0x004459E8): the batch colour helper's entry 0x002F8B80 returns at once for that caller; the
    closing preview (its 15/16): the model queues' loop heads 0x002FAE28 / 0x002FAD44 skip the
    preview's entry while closing.
  - **Not yet:** none here; the map pages' art is the maps' step below.
  - **Tests:** `oot3d_saria_pause_tests` (slide, shadows, close hold, cards, dim, closing preview,
    description), hook lists, census, guards.
- **Maps** (branch `saria-maps`; `oot3d_saria_maps.h`, the artwork in `oot3d_saria_map_art.{h,cpp}`;
  from SariaUI's `world_map*.h`, `dungeon_sides.h`, `dungeon_parchment.h`, `dungeon_floor_line.h`,
  `map_top_fade.h`, `map_location.h`, `map_time_tint.h` and the maps' parts of `pause_header.h`,
  `pause_shadow.h`, `pause_menu.h`, `pause_prompts.h`; the pause pages' guest helpers moved to
  `oot3d_saria_pause_detail.h`).
  - **Hook:** the UI model draw's entry 0x003F9680 (SariaUI's own site there). In the routed page draw
    the world map's 30-quad model becomes its composed artwork (the map inside SariaUI's outline on
    its three parchment stacks, top fade and time-of-day tint; one 1024x512 RGBA8 guest texture) and
    then its other quads; the cloud model its composed copy; the dungeon atlas, key and cursor models
    are split (parchment with SariaUI's three extra pieces, stones and map now; items, floors and
    banner later). The paper is menu_map_parts00's (builtin texture 6), the map and clouds the live
    textures. The art is ready before the page shows (SariaUI's world_map_assets.cpp Load/Warmup):
    at start a worker thread reads the boot language's `menu/<EU folder>/menu_map_parts00/01.ctxb`
    and composes the world map (plain and mirrored) and the dungeon paper for the native placements;
    a draw uses them when its key is the same and the guest's textures hold the files' tiles. Each
    routed pause frame starts worker threads for the world map under the pause's clock tint and,
    once the world controller holds them, the clouds. Art that is not ready is made in the draw
    (rows over three threads; a worker's is waited for), the page holding for it: it never shows
    the native art first (with a worker the draw did not wait for, the native map showed for ~0.5 s
    on a session's first open, smaps.6, user report). Each hold is logged (`saria_maps:`).
    Our own calls of the draw (meshes, held-back models) run natively (one flag per call).
  - **Clouds made ahead (english.9, fixed for english.11):** every session's first world map open
    logged `clouds composed ahead in 52-70 ms` and `clouds held the page 38-50 ms (waited for its
    worker)`, then `clouds tint held the page 8-9 ms` (english.8, int.2, split-int): the clouds made
    ahead at the pause's opening (170-460 ms, all 16 clouds) were not the ones drawn. The cloud
    geometry is written only by the world draw (cloud draw 0x002F0E08, only once the page is
    entered): X from its tables at 0x004D2448/0x004D24C8 (or 0x004D2488/0x004D2508 when the
    controller's +0xC is set; mirrored about 160 when the save's +0xE is 1) and the clouds of visited
    areas (save +0xF50, bits through 0x004FAEC4, 0x004FAEA4, 0x0053CB24) parked 320 to the right
    through the helper's offsets (0x002F9A1C); it writes the map quad's X the same way (0x0042CEEC).
    Before that draw the meshes hold the constructors' geometry, every cloud out. The prefetch reads
    the geometry the next draw gives (`SariaMapsDetail::DrawnClouds`, `DrawnMap`, their code words
    checked; another code makes nothing ahead and the draw composes as before).
    english.9 (d12ccee5, reverted) predicted only the game's writes: both uploads (0x0036759C) pass
    through the pages' position hook (`SariaPauseDetail::CopyPositions`), which moves the map and the
    clouds to the Map pose (default scale 1.28) and collapses the parked clouds, so the predicted key
    never matched the drawn one. The prefetch, running every routed frame, composed the prediction
    again whenever the draw's was kept, and its worker's value replaced the draw's: `clouds held the
    page 52 ms (made in the draw)`, `clouds tint held the page 8 ms`, `clouds composed ahead in 55 ms
    (3 of 16 out)` every ~150 ms for as long as the page was open (263 times, 47 fps). Now the
    prediction moves its quads as the hook does (`WorldPageQuad`; the hook and it share `PagePart`,
    `PageHidden`, `PagePoint`; the slide moves nothing on the map page), the clouds are made ahead
    once per predicted key (`mCloudAhead`), and a worker's value never replaces one the draw made
    after the worker started (`Prepared`, `mJobStale`): should a prediction miss again, the page
    composes its own once and keeps it. Console check: per session one `saria_maps: clouds composed
    ahead in N ms (K of 16 out)`, K the unvisited clouds; on the first map open no `clouds held the
    page` nor `clouds tint held the page` line, and none while the page stays open (60 fps there).
    Test: `oot3d_saria_pause_tests` (TestMapCloudsAhead: the real upload hook, the prediction's key
    against the drawn one, the frame-by-frame prefetch and draw converging to one composition, a
    missed prediction composing once in the draw; TestPreparedArt: the older worker dropped).
  - **At the header hook 0x0041EECC:** before the header the dungeon's side blocks, the paper's top
    fade and top shadow, the floor line (the floor stones are hidden), the held-back controls and the
    stones' and paper's edge shadows; after the title the held-back models and the map prompts'
    corner shade. The blocks' and the shadows' falloff is in the vertex alphas of 16 solid black
    bands per quad (`SolidShadow`): with the 64x8 shadow texture (bytes checked in guest memory) the
    console drew white and teal stripes along the paper's sides and under the header (smaps.3x).
  - **Hook cost** (smaps.3x, a timer round the whole block-entry handler at 0x003F9680): ~630
    calls/s in gameplay with the pause closed, ~1.3 us each, 0.84 ms/s (Dodongo's Cavern 1.02 ms/s),
    i.e. ~0.03 ms per 30 Hz frame.
  - **Location banner:** held back from the upper UI queue (the routed page covered it) and drawn
    after the header at SariaUI's pose, tinted by half the clock's tint, rising and fading with the
    slide on a direct opening; the world map's location panel rises and fades with it; created during
    the map's entrance (0x0042D388 calls 0x00441688, every register kept). The dungeon item
    descriptions (messages 0x774..0x776) are held back the same way.
  - **Also:** the dungeon entrance's atlas offsets cleared at once (0x0042D350); the dungeon and world
    map exits wait for the shared slide (0x0042D55C, 0x0042D574, the world loop's `vldr s16` done in
    the hook); the selected floor grows (1.13, `GrowFloor`); the minimap arrows follow a loading room
    map's alpha and the map opacity (`CopyArrows`, in `oot3d_saria_hud.h`).
  - **Hooks:** 5 `saria_maps` gates, all existing block starts (census 448 with the save menu and file
    select): no observed site.
  - **Not ported:** off in SariaUI's defaults (map frame, extension, side shadows, dungeon
    particles, dungeon brightness); the dungeon location paper and title (its art is in the scene
    archives, RomFS); the maps' carry and floor holds through unpause (mid-block sites 0x0042CD6C,
    0x0042DA1C, 0x0042C30C, 0x0042C564).
  - **Tests:** `oot3d_saria_map_art_tests` (ETC1A4, paper, parchments, world compose, outline, tint,
    fades, geometry, growth), `oot3d_saria_pause_tests` (TestMaps: the banner held back, drawn,
    tinted and restored; the banner setup; the exits; the dungeon entrance; the world map colours).

- **File select and name entry** (branch `saria-files`; `oot3d_saria_file_select.h`,
  `oot3d_saria_file_select_layout.h`, `oot3d_saria_file_particles.h`,
  `oot3d_saria_file_select_assets.h`; from SariaUI's `file_select.h`, the exchanges of
  `file_select_timing.h`, `stone_focus.h`, `file_particles.h`, presentation.ini [FileSelect]).
  - **Design:** not SariaUI's route. Single Screen's frontend swap already shows the lower menu
    centred on the upper screen; the menu is laid out there in place. The board (184 quads:
    stones grouped 0.78 and spaced 1.22 about the middle one, prompt box 0.7, actions 0.76,
    confirmation stones 0.73, focused part +5%) is written in its fresh upload (the pause pages'
    upload hooks; written slot, native copy of 0 bytes), Back's red tab left out. Its text and
    cursor models get the part's pose at the model view 0x003FB910; the prompt box is widened to
    its text. Name entry's two atlases (keyboard, box/keys) are posed per part with the slide in,
    its letters placed in their name slots, its cursor on its part.
  - **Upper pass:** at the scene-7 call 0x00300520 (Single Screen's; skipped there in the file
    select) guest meshes returning to it: SariaUI's backdrop (the player's
    `menu/02_EU_ENGLISH/common_bg01.ctxb`, two stacks, 40% bright), corner vignette, motes
    (`tex/acto_huyuchu1.ctxb` from `actor/zelda_keep.zar`, read from the RomFS at start; a
    transparent cover quad keeps the draw stretched over 16:9) and the stones' or keyboard's soft
    shadows. The menu's CommonBackground00 is then omitted from the relocated canvas. The title
    scene's logo and caption are queued after that call: their blocks 0x0045DA60 / 0x0045DB0C
    continue at their call's return while the menu shows (new gates, existing block starts;
    census 441, no observed site).
  - **Exchanges:** actions out / erase confirmation in, copy rows, overwrite, the actions' entrance
    and the other files' exit, eased on a 60 Hz presentation clock from the observed state changes.
  - **Prompts:** host UI as the pause pages': "Select A / Back B". Name entry now shows
    "OK +", "A Choose / confirm" and "B Clear". The original EUR keyboard's
    Start handler (`0x0043E644`) selects its OK row (5); A then performs native name
    validation/confirmation. It does not save merely by pressing +.
  - **Name confirmation visibility (12/05 report):** the native Cancel/OK row was below
    the 240-unit canvas after SariaUI's inherited layout offsets (top about 245 units).
    Move that row below the keyboard but inside the canvas, including its 5% focus
    enlargement. Keep input and native confirmation/save semantics unchanged.
    `TestName` checks the row against the keyboard bottom and screen bounds; the old
    offsets fail. This also leaves the controls visible without the optional HD HUD pack.
  - **Console proof (12/05):** a private build used an isolated temporary save folder.
    Both buttons and the lower-right shortcut were visible; + highlighted OK, A opened
    the native "Is this name OK?" dialog, and A on Yes created only the temporary file.
    Screenshots are in `~/oot3d-work/warp-check/evidence/name-*.jpg`. The initial tested
    hint included "(then A)"; the final shorter "OK +" wording was requested afterwards.
  - **Not ported:** SariaUI's alphabetical name keyboard (own key grid in the game font, navigation
    and cursor at eight input sites, most mid-block) - the native keyboard is posed instead, without
    the box's edge fade; its 60 Hz menu timing and skipped second erase confirmation (behaviour);
    the Master Quest choice cards; the save-return entrance; touch remapped to moved parts.
  - **Tests:** `oot3d_saria_file_select_tests`, hook lists, census, guards.

- **Save menu** (branch `saria-save`; `oot3d_saria_save.h`, from SariaUI's `save_menu.h`,
  `save_quit_backdrop.h`, `stone_focus.h` and the save parts of `atlas_seams.h`; layout its shipped
  presentation.ini [SaveMenu]).
  - **Design:** SariaUI's: the save menu is a page of PauseUi_Draw, so it is routed with the pages
    (`SariaPauseDetail::Routable` is the pause being up) and drawn on the upper screen over the frozen
    gameplay at 0.8; Single Screen's swap stands down for it as for the pages. Its parts are moved in
    the same fresh uploads (the atlas' fixed quad groups: prompt box, Save / Don't Save stones, the
    Game Card warning, Options' controls), the pages' edits standing down: parked widgets, B Back and
    the Options button hidden, the native horizontal slide removed; the stones rise 18 and fade in with
    the prompt over the native clock's 8 ticks (`CurrentAnimation`), the selected one grows 5% in 0.1 s.
    The prompt's text models get the box's pose at the model view (0x003FB910).
  - **Backdrop:** one black rectangle over the 16:9 view after the background (0x0041EE54) at
    1 - 0.3 x (1 - darkness): the native 0.7 tint and the layout's 0.45 in one, fading with the
    prompt on opening and closing. The brown background's draw is collapsed at its model view, the
    header and page title are not drawn (hide_header), and the pause's native tint (`bl 0x003339E8`
    at 0x0041EC0C, mid-block) returns at once at the callee's entry for that caller while the
    backdrop stands for it or the menu prepares (main state 14).
  - **Quit blackout** (its pause site 21, 0x00300624, mid-block; hooked at the queue update's entry
    0x00300620 before its push): after Quit the upper screen's blackout continues from the menu's
    darkness: the scene fade's own pooled rectangle in pass 4 gets base + (1 - base) x its alpha, or
    before it exists one is queued (0x003339E8 with four floats in scratch below sp, returning to the
    entry, where the whole guest state is put back and the update runs).
  - **No brown panel after Quit (12/02, quitbg):** user, before 0.2.9: "when I quit the game into
    menu there's a small background in the corner of a black screen" (clips42 `2026120212174500`,
    screenshot `2026120212192700`). For ~0.6 s after Quit, then black, a dim brown pause background
    (Hylian crest, Triforce, vines) sat at x -130..640, y 172..748 of 1280x720. **Cause:** Quit
    (save controller state 16, EUR 0x0043AAE4: game mode 1, fade trigger 20, type 2, then
    0x002E9920 closes the menu) tears the save controller down (page 0) while the pause stays up, and
    the routed page draw keeps running through the fade for the save backdrop (`BackdropActive` =
    `Active` or `QuitTransition`). The brown background's collapse tested only `Active` (page 1-3),
    so its native draw came back; with no save page, Items or Gear open, `MapPage` reads true and
    `BackgroundPose` gave it the map page's left background (-128, 15.1, x1.0): the full 256x192-unit
    panel at 0.8, left and down, under the 0.835 backdrop (dim). Same for Save > Quit (same state 16)
    and for player 2 in split screen (its own pause runtime). Single Screen (code reading) has no
    routed draw: it presents the lower screen's pages only while a page gate is set (Gear
    0x00504484, Items 0x0050672C, Map 0x00506CE8, System 0x0050A530), all 0 after Quit, so the
    lower screen (where the native 3DS keeps the brown background until the title [inferred]) is
    not shown there either. **Fix:** the brown background is collapsed whenever the backdrop stands
    (`BackdropActive`), Quit's fade included.
    Tests: `oot3d_saria_pause_tests` TestSaveMenu (the routed draw in the quit transition, full
    screen and split half, collapses the background); guard. Console check (SariaUI): pause > B >
    Don't Save > Quit, and pause > B > Save > Quit (on a spare file): the screen darkens to black
    with no panel, then the title.
  - **Prompts:** host UI as the pages': "A Select" over "B Back" at the bottom right, "A OK" /
    "B Cancel" on Options, fading with the box, none while the save is written.
  - **Hooks:** 2 `saria_save` gates (0x00300620, 0x003339E8), existing block starts (census 441); 13
    more EUR words checked with the pages'.
  - **Not ported:** the Options page's help message ordering (pause_header.h foreground);
    SariaUI's `returning_from_options` (its own options screen); the editor.
  - **Tests:** `oot3d_saria_pause_tests` TestSaveMenu.
- **Throbber while saving** (branch `saria-death`; `oot3d_saria_save_loading.h`, from SariaUI's
  `save_loading.h` and `loading_icon_assets.h`): the game's own `misc/throbber.ctxb` (64x64 RGBA4,
  read from the player's RomFS at start; log line `saria_save_loading: throbber ...`) as a guest UI
  mesh, its three layers pulsing once per 0.4 s a third apart over one rectangle at the game's
  upper-screen icon place (380, 220, half 8) moved by the HUD layout's LoadingIcon pose, fading in
  over 80 ms while the menu writes and out over 100 ms. The save menu draws it in its routed page
  pass after the pages (0x0041EECC, x scaled 0.8 for the page projection) while on its question,
  in while states 8/9 write; the Game Over menu after its routed parts (below), in while states
  5..7 write. SariaUI anchors it where the game's icon last was (its HUD site 5); here the icon's
  usual place. **Console:** not seen: it shows only while a save is written, which is never done
  on the user's files; host tests only (`oot3d_saria_pause_tests` TestThrobber).
- **Loading Triforce on the HUD's wide view** (branch `triforceload`, 11/30): english.11 showed the
  loading screen's Triforce half off the right edge (user screenshot 2026113022285500, full screen,
  SariaUI). The game sets its upper icon at (368, 214), half 16 (0x0041A778 / 0x00416E7C ->
  0x00301680), queues it in the renderer's upper UI queue 5 (0x0041F2A4), and DrawViewPass draws
  that queue last (bl 0x004228D4 at 0x0030055C). That call was in no UI view, so the icon was
  stretched with the scene (the screenshot's Triforce is 7% too wide: edge slope 0.614 against the
  art's 0.571), and SariaUI's LoadingIcon pose (+25.8, +5, x0.87, plus the HUD scale and margins)
  put its right part past x=400, the screen's edge when stretched. SariaUI draws it on its wide HUD
  view, where up to 413.3 units show. Now (0x004228D4, 0x00300560) is a UI view
  (`oot3d_native_pica_composition.cpp`) and its spans are a wide HUD view
  (`kGlWideLoadingViewSourcePc` in `IsGlWideHudView`; in split screen on the HUD's scale,
  `IsGlWideHudScaleView`): at native proportions with its right edge at ~410 of 413.3 units on a
  full screen, beside the HUD in a split half. Single Screen: the icon is placed on the canvas
  (native proportions) instead of stretched. SariaUI's and TopScreen's queue-5 routes call it
  returning to 0x0030055C and are not matched. Hook: 0x004228D4, an existing block start (no
  observed site). **Tests:** `oot3d_native_pica_composition_tests`, `oot3d_deko3d_backend_tests`
  (loading icon), `gl_widescreen_menu_policy_tests` WideHudViewSpans.
- **Game Over menu** (branch `saria-death`; `oot3d_saria_death.h`, from SariaUI's `death_menu.h`;
  the EUR `misc/eu/english/gameover_*.qly` and `gameover.qan` are byte-identical to the USA ones,
  so its pane, resource and animation numbers hold).
  - **Design:** the native upper draw 0x00427A3C (called at 0x00300544; Single Screen's product
    hook, where its Game Over route moves the whole lower screen into the upper one) is SariaUI's
    route instead while the interface is on: the native draw runs (the Game Over title), then the
    lower layout's routed panes are drawn one by one with the pane draw 0x002F1280, each call
    returning to the entry, then the caller's registers come back and it returns to 0x00300548.
    Single Screen's fade, renderer migration and auxiliary PauseUi_Draw are not run (its touch
    clause keeps the Game Over touch blanked). Routed: the box (one guest UI mesh of the pane's nine
    atlas slices with the save atlas' seams, short or tall from the bound resource; the native
    pieces if the mesh fails), the message, the Save / Don't Save (Continue / Quit) stones and the
    selection corners; not the brown page, the Visions stone or the pressed stone's border. Places:
    the save menu's [SaveMenu] poses composed with its 0.8 about (200, 138) in upper-screen units
    (the selected stone 5% larger in 0.1 s); poses at the model view (0x003FB910), opacity in the
    material upload (0x003FB9AC / 0x003FBA10, the model's alpha set and put back): box and text
    fade in, the stones fade in rising 18 over 4 native updates; linear filtering for each pane's
    draw. The span (source 0x00427A3C) is presented over the wide view like the HUD
    (`IsGlWideHudView`). "A Select" is host UI with the stones' fade.
  - **SariaUI's other sites**, each at its block start (no observed site): 0x0041C97C (its site 2 at
    0x0041C984: the title's exit animation 0x13, the block's call 0x00307840 made by the hook),
    0x0041C9AC (site 3: the stones' entrance waits for it, then the title stays hidden), 0x00494EDC
    (site 4 at 0x00494EF4: the routed panes' evaluated position/scale/rotation/UV/resource channels,
    and the stones' grey, dropped in the evaluation's output before its copy), 0x0041CE38 (site 5 at
    0x0041CE40: the box's pieces and the message bound to the state's text by 0x00344670, calls
    returning to the block start), 0x00426AE0 (site 12: Visions unavailable), 0x00426FF4 (site 11:
    B on the save question is Don't Save).
  - **Not ported:** its sites 7-10 (A answered through the stones' touch callbacks; the Boss
    Challenge's), 1 (the lower screen's own draw of the routed panes: not shown here), 6 (its 120 Hz
    menu pacing and randomizer death count); touch on the moved stones; the layout editor and the
    quit blackout's widescreen stretch (the wide view's covers already stretch).
  - **Hooks:** 6 `saria_death` gates, all existing block starts (census 449): no observed site or
    program change; 38 EUR words checked (a differing word leaves Single Screen's route).
  - **Tests:** `oot3d_saria_pause_tests` TestDeathLayout, TestDeathRoute, TestDeathHooks;
    `gl_widescreen_menu_policy_tests` WideHudViewSpans; hook lists, census.

- **Song list** (branch `saria-songs`; `oot3d_saria_songs.h`, from SariaUI's `ocarina.h`,
  `ocarina_layout.h`, `ocarina_input.h` and the song parts of `atlas_seams.h`; layout its shipped
  presentation.ini [Ocarina]: two columns of stones at 0.63 in a left panel 107.8 wide, the staff
  and name box at the bottom).
  - **Design:** SariaUI's route. The game's song list (owner 0x005093E4: twelve stones, the selected
    song's staff and name box in one 108-quad atlas of menu_okarina_parts00, a cursor, the name's
    lettering) is on the 3DS lower screen; Single Screen draws its own song lane and melody browser
    instead. Under SariaUI that lane, its D-pad browse and guide sound, its song text and its D-pad
    take-over stand down, and with the ocarina out Start no longer opens the pause menu.
  - **Input** (its `ocarina_input.h`): Start (Plus) in the playable notes enters the native list
    branch (0x0042642C), B in the list returns to the notes (0x004261B4), at the update's dispatch
    0x00425B2C; Start is never the game's while the ocarina is out, B in the notes still puts it
    away. The list's D-pad moves through SariaUI's two columns (0x00425CC8, past the native left step
    at 0x00425CFC after the move sound) and the native 4x3 cursor follows. The native entrance from
    the right is skipped (0x00426640 / 0x00426664: its pose evaluated once, then the list at rest
    and the native refresh 0x002F663C).
  - **Drawing:** at the UI queue's end 0x0030055C (the pause pages' route, when they are not open)
    the queue's call returns there, then the native list draw 0x0042676C is called returning to
    0x00300560; that span is a UI view presented over the 16:9 view like the pages
    (`IsGlWideHudView`: source 0x0042676C, native value 0x00300560; a new composition UI view, so
    0x0042676C is a `pica_composition` hook in every configuration). At its entry one guest UI mesh
    (the atlas model's material and texture, 170 quads): SariaUI's side panel (the right cap's
    translucent fill and border texels) from the 16:9 view's left edge, the learned stones' soft
    shadows (five black taps of their silhouettes), then the atlas laid out its way (parked quads
    hidden, placeholders under learned stones hidden, the staff and name box seam texels). The panel
    and stones slide in from the left and the staff and name box rise from below over 180 ms (cubic
    ease), out the same way. At 0x00426780 the native atlas draw is skipped; the cursor and the
    name's lettering follow, posed at the model view 0x003FB910 (the cursor on its stone, parked or
    moving cursors hidden). The lower pass's call of the list draw (from 0x0041EE98) returns at once
    on a routed frame.
  - **Prompts:** host UI as the pages': "Songs +" over "Back B" in the list ("Cancel B" in the
    notes), "Songs" only while the toggle is available, fading over 150 ms, over SariaUI's corner
    vignette (a 12x12 grid of black alphas, strength 0.53, 156x109 units, softness 0.76).
  - **Hooks:** 7 `saria_songs` gates plus the model view and the route's return (existing block
    starts), one composition view (census 452 with the shops' 2): no observed site or program
    change; 30 EUR words checked. The interface off changes nothing.
  - **Not ported:** its free-play changes (the hidden "Play with ..." box and its rolling
    recognizer, sites 7/8: the box and notes stay the game's), the ocarina camera's lens easing
    (site 9), its 120 FPS slide capture (`ocarina_slide.h` interpolation routes), the title kept
    through the Back slide (`back_title`: the name goes with the native exit), the cover/material
    fade; `song_widescreen.h` is for its wider FOV, not needed.
  - **Tests:** `oot3d_saria_songs_tests`, hook lists, census, guards.

- **Shop prompts** (branch `saria-songs`; `oot3d_saria_shops.h`, the presentation part of SariaUI's
  `shop_controls.h`, values its [HUD] shop_prompts and area_titles).
  - The shared sprite rectangle 0x00347790 (its site 2, the call at 0x0034785C, hooked at that
    call's block 0x0034783C where the float rectangle is at sp+0x14): a shop's left/right arrow and
    stick prompts (the eight calls 0x0035DE38..0x0035E02C of 0x0032CECC; the mirrored set swaps sides)
    move 9 units outwards; area titles (caller 0x00479524) at y 192 are drawn 74 higher at 0.94 of
    their size.
  - The gold bracket 0x0035E04C (its site 16): while a shelf pans, at the hand-over and on a settled
    shelf the item's position routine 0x0034E27C runs first (bracket shown), returning there, so the
    bracket follows the new item at once.
  - **Hooks:** 2 `saria_shops` gates, existing block starts; 28 EUR words checked.
  - **Not ported** (controls): its shelf pans, faster camera approach, stick/D-pad shelf input and
    description timing.

### LAN multiplayer: L3+R3 > Game > Multiplayer (user, 11/28)
- **Asked:** a simple LAN mode: search the network, join a Switch or PC, a Switch can host;
  shared progress and seeing the other players as Link.
- **Session** (`oot3d_lan_session.h`, `oot3d_lan_socket.h`): UDP, up to 4 players, star through
  the host. Hosts beacon on UDP 47130 every second (searchers list them, 4 s expiry); the game
  port is 47131. Join by a found game or an address (four sliders; no on-screen keyboard). Reliable
  ordered channel (acks, resends, fragments up to 256 KiB) for progress; latest-wins channel for
  poses. Version check and refusals (full, other version). Unreliable payloads do not postpone
  the 1 s keepalive, so a network that drops large datagrams keeps the link (found with WSL's
  1280-byte MTU). The socket driver is refcounted with the updater's `NetworkSession`.
- **Shared progress** (`oot3d_lan_progress.h`): a per-frame diff of the SaveContext (0x00587958,
  0x14DC bytes) with the current scene's live flags (PlayState +0x2228..) in place of its save
  copy. Grow-only bits (equipment, quest items 0-23, dungeon items, gold skulltula flags with a
  token each, world map, rooms/floors) and toggling bits (chest, switch, clear, collectible per
  scene; eventChkInf, itemGetInf, infTable, with the randomizer's ignore list); item slots 0-17
  (gained, or Fairy Ocarina -> Ocarina of Time, Hookshot -> Longshot) through `Item_Give`
  (0x00376A78), which also fills the item menu; upgrades by the higher level. Never shared:
  health, magic, ammo, keys, equips and buttons, heart pieces, Farore's Wind, bottles,
  trade items. Scene flags apply in any gameplay frame (save and live copies); the rest only with
  the pause closed and `Gameplay_InCsMode` 0. A join (or a file load, or a savestate) sends a
  snapshot; each receiver merges the union.
- **One shared rupee wallet** (`oot3d_lan_wallet.h`, `oot3d_native_wallet.h`): the host seeds it
  from its CURRENT native balance when sharing starts; joining/copying a saved P2 slot adopts
  that balance, never adds the copied wallet. Native rupee events are host-authoritative
  epoch/player-generation/connection-nonce/sequence transactions on the reliable channel (protocol 2), or the
  same per-session mutex-protected authority for linked worlds. Reservations guard native
  affordability and shop can-buy workflows BEFORE reward side effects; competing last-money
  purchases use the title's normal insufficient-money branch. Both native HUD/save halfwords
  project the committed balance; the signed animation accumulator is retired, not income.
  Read-only shop previews never reserve money. Accepted prices remain reserved across native
  resource waits; only verified native price-owner returns cancel unused reservations. Standard
  shop and En_Dns can-buy results commit before item offers, preserving native refusal workflows.
  Wallet upgrades retain native 99/200/500 caps. An explicit host file/world/savestate reset
  starts a NEW epoch from its restored, already-debited balance; all linked peers adopt that
  reset. A peer-local reload adopts the live authority, never reseeds/donates a copied wallet.
  Small versioned `runtime.wallet_prepaid_rupees` receipts retain epoch/player/sequence and
  native purchase source: matching delayed callbacks cannot charge twice, and unrelated minigame
  charges cannot consume their receipts. Receipts use the actual accepted transaction identity
  even when a newer epoch arrives in the same poll. Session closure projects the last committed
  number once; copied/queued HUD fields are never another earning. Persistent chest/collectible
  currency uses verified flags, not ghost pickup physics. Old ambiguous states without wallet
  metadata are refused while sharing; peer receipts from old epochs are refused before guest
  restore. Departures cancel reservations; rejoining gets a new generation. P2's writer stays
  independent; active-saved-slot joins still use the LAST SAVED disk copy.
- **Mido gate completion:** a remote event or join snapshot that applies the native Kokiri
  completion bit (`SaveContext +0xEEC`, bit4) queues a checked actor refresh. Only the initial child
  Kokiri branch is eligible; the refresh waits through dialogue, cutscenes, targeting and other
  Player interaction references. A natively initialized completed-state replacement is validated
  before retiring the old NPC and its validated owned fairy. Unsafe/read-failure frames retain pending work;
  world/scene/load resets discard stale work. Worn equipment is untouched. This reproduces native
  re-entry placement at a safe boundary, not shared walking or a synchronized cutscene. Logs
  distinguish completion application from successful native re-entry initialization.
  Sword/shield ownership alone is not the native gate-completion event and does not change the
  other player's worn equipment. The old cached blocking branch explains why a room re-entry
  could help after completion; the checked replacement explicitly reproduces that initialization.
  Source and existing consumer regressions cover this distinction; this is not a new console
  acceptance claim for Mido.
- **Bounded native puzzles** (`oot3d_lan_puzzles.h`; console status below):
  - Cobwebs (`BgYdanSp`, actor `0x0036`) support floor subtype 0 and wall subtype 1, preserving
    their decoded removal/control switches and original modifier bits. Native init rewrites params;
    matching therefore uses scene/setup/room and validated original spawn/home/rotation/decoded-params
    identity, never an actor pointer, list order, ghost/world position or switch flag alone. Ambiguous
    identities defer explicitly; a floor web made global (`room=-1`) retains its original-room lifetime.
  - A sequenced, actually observed native burn start is distinct from completed removal and join
    reconciliation. Native ignition sets the removal flag immediately, initializes the 45-update burn,
    and leaves animation, collision and destruction to native code. A removal snapshot cannot replace
    a queued ignition with an immediate generic kill. Mid-burn joins initialize a new native owner
    when needed and reconcile the remaining timer; locally completed lifetimes are not resurrected
    by late starts. Floor breaking is distinguished from burning, not replayed as burning/physics.
  - Floor buttons (`ObjSwitch`, actor `0x012A`) support ordinary/rusty physical types 0/1 and native
    behaviors 0–3, including the retail Deku water button `0xC200`. Timed, silent and camera bits
    remain native; eye/crystal types and floor behavior 4 are not claimed as button consumers.
    Console follow-up (12/07): the user confirmed the eye-marked door was already unlocked
    despite different eye appearances. Shared scene flags and native eye presentation are distinct:
    `Supported` excludes eye types, and `ReadActors` admits only the verified floor action graph.
    Unification needs a separately verified native-eye consumer of the shared switch flag, not
    replayed projectiles, another unlock or treating eye actors as floor buttons. No eye-visual fix
    has been implemented or verified.
    LQv2 carries real local contact and cutscene-hold reports per peer/lifetime. The native update
    receives their combined contact only within its verified scope; the floor return restores local
    collision input. Ghost poses never create occupancy, and projected input is never reported as
    local contact. One player leaving cannot release another's hold; final release keeps native
    nine-update grace. Combined edge history prevents a second occupant from toggling twice.
  - Timed physical phase is independent of its flag: native delay starts the water switch, and a
    down button can remain down after water resets. Joining that clear-flag/down state cannot
    rearm another interval. Native press/release initialization owns collision and presentation;
    no forced scale or permanent pinning. Peer room/scene/death departure removes its contacts.
  - Switches 0–31 are durable scene progress. Switches 32–63 use `PlayState +0x222C` as live-only
    room/world state, never OR-ed into durable save snapshots. Native puzzle state is separately
    sequenced and lifetime-bound across room/scene changes, death/load, duplicate/reordered messages
    and joins. An unsequenced progress union does not reassert a supported consumer's reset.
    Safe lower-screen/cutscene and Player-interaction boundaries remain in place; existing chest,
    item, door and Mido refreshes remain separate. Continuous moving-block physics (shared pushing,
    riders) is not implemented. Deterministic host regressions passed (`oot3d_lan_puzzles_tests`).
    On Switch (12/07), the user confirmed the Deku water-button path worked with both players
    in the water room. Other button families and rejoin/death variants were not separately verified.
- **Settled moving blocks** (`oot3d_lan_settled_blocks.h`, `oot3d_native_settled_*.h`, 0.3.0): a
  block one player finishes moving (push, fall, slide, lift/land, rise) commits its settled
  transform; the host's first proposal per revision wins (`LB` v1, reliable). Each receiver applies
  it only at native idle, rebuilds its own dynamic collision (vertices, planes, query lists), model
  matrix and previous transform; sender pointers, collision slots and models never cross worlds.
  Families: ObjOshihiki 0–7, BgGndIceblock, BgIceObjects, BgHeavyBlock (incl. scene-100 fixed
  landing, Init-suppressed retirement), all 12 BgSpot15Rrbox crates, ObjHsblock type 1, BgYdanHasi
  type 2. Static, bobbing, sensor and song-visibility actors are classified, not shared. Identity
  is the original spawn row, kept across native home mutation; savestates carry
  `runtime.settled_block_provenance` v2, and an older state without it is refused while sharing.
  Tests: `oot3d_lan_settled_blocks_tests` and the four `oot3d_native_settled_*_tests`.
  The block hook reports ineligible (failed/ambiguous/unsupported) identities on every block update;
  the game log now gets that line only for a new non-zero result. On the console (12/07, Deku B1
  room 3, one ObjOshihiki with `ambiguous=1`) it was written 30/s per player in the room, each line
  opening, writing and closing the SD log, for ~5 minutes before a full app hang (HOME dead,
  screenshots failing, no `hang.txt` record). The hang's cause is not established; evidence:
  `~/oot3d-work/warp-check/evidence/freeze-*`.
- **Copied accepted enemy hits** (`oot3d_copied_enemy_hits.h`, LAN protocol 4): local native
  damage and death proceed unchanged; accepted player-origin hits are copied over the reliable lane to a
  matching original scene/room/quest/setup/spawn-row enemy in the recipient's loaded room.
  Hits while away are missed: there is no catch-up, shared HP/death ledger, or reward gate.
  Each world keeps native drops and rupee pickups independently; AI, movement, stuns and
  enemy-generated collateral damage stay local. Ambiguous runtime spawns, mixed/unknown attack
  origins and unsupported matches stay native/unshared, without aborting.
  Received hits use native damage/death continuations, not generic actor deletion. Session endings
  discard pending hits but retain valid original spawn bindings for drop-in joins. Savestate loads
  also invalidate bindings; a native room reload is needed before those restored enemies can share
  hits again. Saves carry no enemy receipt.
  Focused host checks passed: `oot3d_copied_enemy_hits_tests`, `oot3d_splitscreen_probe_tests`,
  `oot3d_lan_session_tests`, `oot3d_native_a32_savestate_tests`.
  Initial room population is also an original-spawn source: native `0x452240` calls
  Actor_Spawn at `0x4522C0` with row r4, next row r5, index r6 and Play r9. The original
  UpdateAll queue uses another ABI; recognizing only that queue left initial Deku Babas
  unshareable. The caller, table bounds, row ID/params and exact row pointer are validated;
  no home/position or actor-list matching is used. A regression covers both spawn paths.
  Console proof (12/07, `0.3.0-test.3`, NRO `50cfe427…`): P2 sword hits on scene 0/room 0,
  original row 13 (Deku Baba), reached idle P1 as native HP `2 -> 1 -> 0`, with native death
  in both views. P2 moved afterward and HOME responded; no copied native failure or crash
  was observed. Evidence: `~/oot3d-work/warp-check/evidence/copied3e-*`. This is not a
  hardware claim for every boss or a diagnosis of the earlier HOME-blocking freeze.
  Follow-up water-room proof (12/07, scene 0/room 5, original row 0): P1's spider hits at
  13:06:44 and 13:06:53 reached P2 as native HP `2 -> 1 -> 0` through continuation
  `0x001BA45C`, while P2 stayed in the room. Evidence: `~/oot3d-work/warp-check/evidence/water4-button-spider.log`.
  The user also reported seeing the box move; its collision was not separately measured.
- **Ghosts** (`oot3d_link_ghost.h`): an EnSda actor (0x013A, empty functions; its init data made
  NPC, 0x73C bytes) driven from existing hooks: spawn and `SkelAnime_InitLink` from Player_Update
  (0x001E1B54), `SkelAnime_DrawOpa` at the actor draw return (0x002D6314), `SkelAnime_Free2` at
  Actor_Destroy (0x002D644C); no new gates. Same scene and age only, 3 at most, none in the title
  demo or cutscenes. Pose wire v2 is 988 bytes (joint rotations as s16 under a per-joint scale).
  L3+R3 > Game > Gameplay > "Echo ghost (test)" (`config/echo_ghost`) replays your own Link 60
  frames late beside you.
- **Culling (12/02, ghost-cull):** split screen (logs42) drew each player's ghost of the other in
  every step, behind the camera too: about 16-18 more draws and 2 ms more per step on player 1.
  EnSda's init data (`0x0052EABC` +0x04) holds 0x30 in our image: always update (0x10) and
  always draw (0x20); Actor_Spawn copies it to the actor (0x00373A20) and Actor_DrawAll
  (0x00461904) draws an actor flagged 0x20 or 0x40, the in-view bit its culling test sets from
  the projected position and the uncull zone (+0xFC forward, +0x100 scale, +0x104 downward;
  Actor_Init 0x004A31E0 sets 1000, 350, 700). The patch now writes 0x10, and each spawned or
  adopted ghost gets the zone 20000 / 200 / 300: never culled by distance (1000 would hide a
  player 1350 units ahead), Link's reach kept inside the edges, culled when more than about 200
  units behind the camera or past a side. The presented-width extension widens the test as for
  every actor. No lighter in-view draw: Actor_Draw's only other pass after the callback is the
  shadow (+0xC8), which the ghost never had (Actor_Init clears it, EnSda's init is empty), and
  its draws are the mesh groups Link shows. The `link_ghost:` line gains `shown=` (steps a
  ghost was posed to draw; `shown - draws` were culled). Tests: `oot3d_link_ghost_tests`
  (Culling: init data patched only in category, flags and size; spawned and adopted ghosts'
  flags and zone; foreign flags refused; a state saved after the patch loads).
  **Console check.** Echo ghost (solo, `config/echo_ghost` or L3+R3 > Game > Gameplay): it
  replays Link 60 game frames (2 s, about 360 units at a run) late, 60 units to his side, so with
  the camera about 250-300 behind him it stays in view (within 200 of the frustum) while he
  stands or runs: per step (x 150 / `interp: step_frames`) `offload: pica_capture_draws` and
  `ms/frame: guest=` match the old build, `actors:` shows `En_Sda/npc:..x1`. To see it culled,
  run straight ahead, stop and look ahead in first person: until it has walked to within about
  200 of the camera (about 1 s) it is behind it and not drawn; the `link_ghost:` line (logged
  when the echo is turned off) then has `draws` under `shown` by those steps. Split screen (the
  case that pays): player 2 out of player 1's view (more than about 200 behind player 1's camera
  or past a side) for a whole perf window, against a window with player 2 beside player 1:
  player 1's draws per step (`pica_capture_draws` x 150 / `step_frames`) should differ by about
  16-18 and its guest per step by about 2 ms (logs42: 103 draws per step before the ghost came,
  118.5-120 with it),
  `En_Sda` absent from player 1's `actors: top=` in the out-of-view window; the same holds the
  other way round on player 2's lines.
- **Test peer:** `oot3d_lan_peer_tool <host>` joins without the game, mirrors the host's poses
  (`--mirror DX`) and sends progress events (`--give SLOT:ITEM@T`, `--set OFFSET:BIT@T`).
- **Console (11/28, sys-autopilot):** echo ghost follows Link in his house; hosting shows the
  console's address; the peer joined, got the 5,344-byte snapshot, and its Megaton Hammer
  (`--give 15:11`) appeared in the Switch's item menu. First build: the ghost passed the address
  of its model context to `SkelAnime_InitLink` and crashed in the title demo; fixed with the
  gameplay gate and pre-draw checks. With `--mirror 60` from a PC (through WSL's NAT) a ghost
  walked beside Link in step for 70 s at 60 poses/s each way; log `spawns=1 inits=1 draws=2007
  frees=1 kills=1 missed_frees=0` after the peer left.
- **Tests:** `oot3d_lan_session_tests`, `oot3d_lan_progress_tests`, `oot3d_link_ghost_tests`.
- **Not yet:** play with SariaUI in Azahar (it only shares randomizer files); Ryujinx cannot run
  the deko3d build (MME upload) and is too slow with GL to be a test peer.

#### Finding games without an address (user, 11/28: "you shouldn't have to type the IP")
- **Panel** (`oot3d_lan_panel.cpp`, `oot3d_lan_lobby.h`): opening Multiplayer starts the search
  (it runs while the tab is drawn and stops 2 s after); the games found are listed live, each a
  one-press "Join <name> (n/4 players)". **Play together** joins the game with the most players,
  or hosts when nothing shows up within 2.5 s of searching plus a 0-1.5 s jitter; for 12 s after
  such a host, a game with a lower session id that appears (someone who pressed at the same moment)
  makes the newer host leave and join it. Host a game and the name stay; Join by address is a
  folded section.
- **Discovery where broadcasts are dropped** (`oot3d_lan_session.h`): besides the hosts' beacons, a
  searcher sends 12-byte probes (packet type 10) from its own socket to the game port: every second
  to the broadcasts, the remembered hosts and the hosts it lists; and a sweep of each local subnet
  (the /24 around it when larger; 16 probes per 50 ms, a /24 in 0.8 s, again every 10 s, at most
  1,024 addresses). A host answers a probe with its beacon to the asker only (at most 64 answers a
  second); probes of listed hosts keep them listed without beacons. Traffic: about 25 probes a
  second on average. Remembered hosts: `config/lan_known_hosts` (8, newest first: hosts joined and
  players who joined you; a typed `lan_last_host` seeds it), which also reach a host on another
  subnet. Old builds ignore probes (the protocol version is unchanged).
- **Subnets** (`oot3d_lan_socket.h` `LocalSubnets`): Switch nifm address and mask; POSIX
  getifaddrs; Windows `GetAdaptersAddresses` (adapters that are up; links `iphlpapi`), so Windows
  now also sends directed broadcasts.
- **Chests and floor items** (`oot3d_lan_actors.h`): when another player's chest or collectible
  flag of this player's scene arrives, once the game is idle, a closed En_Box with that flag is
  spawned again in place (same params, room and home position/rotation, `Actor_Spawn` 0x003738D0
  called from the frame loop with its stack arguments) so its init starts it open, as a room load
  would, and the closed one is killed; an En_Item00 with that collectible flag (+0x1A8; a heart
  piece or small key) is killed. The item is not there to take a second time. No new hook site.
- **PC:** the fork's PC build (Windows/Linux, `oot3d_native_game`) compiles the same LAN sources
  unconditionally; the panel is F1 > Game > Multiplayer there. Not run as a game here (no PC game
  build or GPU in this setup); the LAN layer was run natively on Windows instead:
  `oot3d_lan_session_tests` (mingw exe) passes on Windows 11, and the Windows test peer hosted,
  searched and joined against the console. If Windows Firewall asks when a PC hosts, the player
  must allow it on Private networks (inbound UDP 47131); here no rule was added and the console
  reached the PC's game on 47131 (a prompt on the PC's desktop could not be seen from here).
- **Test peer:** `oot3d_lan_peer_tool find` (search, list, join the first game, nothing typed;
  `--known A.B.C.D`, `--list-only 1`), `host` (host a game for the console to find), `--clear`;
  prints each player's scene and room. Windows build: mingw (`x86_64-w64-mingw32-g++-posix
  -std=c++20 -static ... -lws2_32 -liphlpapi`), run from `C:\Users\John Uzoka\lan-find`.
- **Console (11/28, 0.2.8-lan.1, sys-autopilot):** with the PC peer hosting (`host --mirror 60`),
  opening Multiplayer listed "Join PCPeer (1/4 players) 192.168.1.172:47131" by itself within
  seconds; one A press joined, the mirrored ghost stood beside Link in his house (sheathed sword
  and shield drawn from the mesh groups). Then Play together on the Switch with nobody hosting:
  "no game found nearby, so you are hosting"; the PC peer's `find` listed and joined it 0.19 s
  after starting, nothing typed (snapshot 5,344 bytes, poses both ways). Log: spawns=2 frees=2
  missed_frees=0. Not tested on the console: the chest refresh (no chest near the save's spot),
  a sword drawn in hand (indoors), Switch to Switch (one console).

### Tunic colours: L3+R3 > Game > Tunic colours (user, 11/29)
- **Asked:** a cosmetic option for Link's tunic colours that carries into LAN multiplayer, each
  player's ghost in that player's colours.
- **Setting** (`oot3d_tunic_colors_panel.cpp`, `config/tunic_colors`, no file = the game's): per
  tunic (Kokiri, Goron, Zora) Default, a palette of 20 (the N64's three, black, white, gray,
  purples, pinks, orange, yellow, gold, reds, blues, teal, dark green, silver) or Custom (three
  0-255 sliders); applied at once. Lines `kokiri=RRGGBB` or `kokiri=default`.
- **How the game colours the tunic:** not with TEV constants. Adult Link's tunic is a texture
  palette: `link_body.cmab` (ZAR_GetCMABByIndex(zarInfo, 2)) carries three 128x128 ETC1 textures
  (`link_01g/r/b`) and its frame picks one. `MaterialAnimation_Init` (0x00372D94) copies the
  archive's count, keys and texture addresses (cmabMan +0x10/+0x14/+0x18) into the model
  instance's material (+0x118/+0x11C/+0x120, material index and channel from the CMAB track); the
  instance's renderer (0x00452B40) binds `values[key]` (a virtual address, `osConvertVirtToPhys`)
  into the instance's command list when the material's channel flag (+7 + channel) is set. Child
  Link has no tunic CMAB: his tunic is the model's own textures (`childlink_01`, and the collar
  band of `childlink_00`), bound when his model is made.
- **Per Link** (`oot3d_link_ghost.h`, `oot3d_tunic_colors.h`): the archive is shared, so editing
  it would recolour every Link. Instead each Link wearing a custom colour gets, in one block of the
  SDK linear heap (allocator 0x002A8BDC, called from the ghosts' Player_Update hook 0x001E1B54
  like their other native steps; 0x680 + 3 x 8 KiB, kept for the session, checked by a cookie
  after state loads), his own address list and the recoloured textures; his material's +0x120
  points at it and the channel is flagged each frame. Default colours write nothing (the
  archive's list is put back once when a colour is turned off). Local Link: Player +0x2704
  (`tunicTexAnim`), also in the title demo; ghosts: their skeleton's material animation.
- **Child Link** (the Kokiri colour): the renderer takes a flagged channel's texture from the
  material's list whatever the material (0x00452B40: key `keys[s16 at +0xD0 + 0x18 * channel]`,
  looked up in the list by 0x0046B9C0), so his tunic materials (found by texture name in his
  model's cmb file, the file at cmbMan +0) get a list of one (count 1, a key 0, index +0xD0 = 0)
  pointing at the recoloured texture, flagged each frame. The GL draws a copy of each cmb texture
  (0x0031FF64: glTexImage2D, then glGetTexParameteriv 0x6790 into cmbMan +0x28); the file's data
  stays where the archive was loaded. On the console (tunic.3d): the data in the heap
  (`0x089956B0`), the copy in VRAM (`0x1F46C680`); tunic.2 required the data in the linear heap,
  never found the tunic, so it stayed green. The recolouring reads the file's data; turned off,
  the list points at the GL's copy (cmbMan +0x28) for a frame (rebound), then count, lists and
  flag go back to 0. The cloth there is what is greener than red and blue (16 to 48). The
  `link_ghost:` log line ends with `child_tunic=found materials=N source=… bound=…` (or why not:
  `no_cmb`, `no_textures`, `no_materials`) once the local child was looked at.
- **Console (11/29, tunic.3d, dev tools, Kokiri = 953080, better_link_v3 and the HD pack on):**
  child Link purple in Link's house; adult purple in Hyrule Field (dev warp); the PC peer
  (`--mirror 60 --tunic E07940`) an orange ghost next to the purple Link, adult and child; Kokiri
  back to Default in the menu: the child's green at once, `config/tunic_colors` removed.
- **Recolouring** (`RecolorTunicTexture`): from the three textures the game loaded (so a Link
  model mod is recoloured too), per ETC1 block: texels whose three tunics differ are cloth
  (blended from a difference of 16 to 48), shaded by brightness over the cloth's mean, whose mean
  becomes the chosen colour; belt and buckle (the same in all three) are kept bit for bit. Own
  ETC1 encoder (both splits, individual and differential modes, every table). A texture-pack
  replacement of `link_01*` is matched by content, so a recoloured tunic shows the native texture.
- **Multiplayer:** the pose's `Color` word (in wire v2 since the start, unused) carries the worn
  tunic's colour, 0 the game's: the pose stays 988 bytes, one datagram. Older peers send 0 and
  ignore ours. The echo ghost carries the local colours. Test peer: `--tunic RRGGBB|default`
  rewrites the colour of the poses it mirrors.
- **Hooks:** none new, no observed site (the ghosts' existing Player_Update gate).
- **Tests:** `oot3d_tunic_colors_tests` (config file, ETC1 codec, recolouring on synthetic
  textures, ETC1A4 alpha kept, child green cloth), `oot3d_link_ghost_tests` (allocation call,
  local and ghost lists, flags, refusal, state load, non-tunic archives untouched, the child's
  list of one and its two-frame undo).
- **Split screen, player 2's own (12/02, p2tunic):** player 1 and player 2 wore the same colours
  (player 2's game took `config/tunic_colors` too). Now each player has a file:
  `config/tunic_colors` player 1's (and the only player's, unchanged), `config/tunic_colors_p2`
  player 2's (same lines; no file = the game's colours, not player 1's). Both are read when the
  panel is made at start (`LoadTunicColorsConfig`) into one setting per player
  (`TunicColorSettings(TunicPlayer)`); player 2's game wears its own from its join and each change
  at once (player 2's thread gives them to its ghost runtime each frame, the window player 1's).
  The panel edits the colours of the player whose menu chord opened the menu (`MenuOwner`'s seat,
  published as `Fast::Oot3d::DebugMenuPlayerTwoFlag`), with a "Player 2's tunic" heading for
  player 2; a change (`StoreTunicColor`) writes that player's file only. The pose sent over the
  link carries the colours of the game's own Link (`LinkGhostRuntime::LocalTunicColors`, no longer
  the process-wide setting), so player 1's ghost of player 2 wears player 2's colours and the
  other way round. Player 2 with `link=off` has no ghost runtime and wears the game's colours,
  as before. Tests: `oot3d_tunic_colors_tests` (PlayerTwoConfig: the two files, loading, a change
  for one player leaves the other's colours and file alone, the panel's player),
  `oot3d_lan_multiplayer_tests` (SplitScreenTunicColors: over the in-process link, each game's
  ghost of the other player in the other's colours, changes on either side, player 2's Kokiri
  tunic not in player 1's Kokiri colour).
- **Player 2's own default colours (user, 12/02, p2tunic-default):** "the second Link by default
  a different colour tunic that is not blue or green or red". With no `config/tunic_colors_p2`,
  or a tunic not listed (or not readable) in it, player 2 wears `kPlayerTwoDefaultTunicColors`:
  Kokiri Purple `953080`, Goron Orange `E07940`, Zora Pink `FF90B3` (palette entries); player 1
  (and the only player) keeps the game's (`TunicColorDefaults(TunicPlayer)`). `ParseTunicColors`
  takes the player's defaults for unset tunics; `default` in the file stays the game's colour, so
  player 2 choosing the game's colour writes `kokiri=default` (every tunic listed) and keeps it
  after a restart; player 2's file is removed only when all three are player 2's defaults (player
  1's when all three are the game's, as before). Panel, player 2 only: the first choice is
  "Player 2 default (Purple)" / "(Orange)" / "(Pink)" with its swatch, then "Game's (green)" /
  "(red)" / "(blue)" (`kChoiceGame`, skipped for player 1), then the palette and Custom; player
  1's panel is unchanged. The colours are real colours in the settings, so the pose's `Color`
  carries them and player 1's ghost of player 2 shows them; LAN between consoles is unaffected
  (each console's player 1 sends its own). Player 2 with `link=off` still wears the game's (no
  ghost runtime). Tests: `oot3d_tunic_colors_tests` (PlayerTwoDefaults: no file, unlisted and
  unreadable tunics, explicit `default` across a reload, file removed only at player 2's
  defaults, player 1 untouched), `oot3d_lan_multiplayer_tests` (SplitScreenTunicColors: with no
  files player 1's ghost of player 2 in orange, pink and purple per tunic worn, then the game's
  after player 2 picks it).

## How to build (Linux)

1. devkitPro (`switch-dev switch-sdl2 switch-mesa switch-glad switch-zlib`), `cmake`, Python 3 with `capstone`.
2. Extract the ROM with `tools/triaevum_release/ctr_rom.py` and, if it is USA, apply the adapter
   (`input_adapters.adapt_extracted_inputs` with the recipe `oot3d-usa-input-canonical-eur-ef210566`).
3. Generate the program and the C++:
   ```sh
   export OOT3D_OPERATIONAL_oot3dExtractRoot=/path/extract   # exefs/code.bin, ncch0/exheader.bin
   cd tools/oot3d/native_a32_runtime
   python generate_whole_aot.py --output $W/gen/aot_program.json --inventory-output $W/gen/inventory.csv
   python generate_whole_aot_cpp.py --program $W/gen/aot_program.json --selection whole_aot_functions.json \
     --code $OOT3D_OPERATIONAL_oot3dExtractRoot/exefs/code.bin --output $W/gen/cpp --shards 256 --shard-strategy affinity
   ```
4. Configure and build (~1h30 on 4 cores):
   ```sh
   cmake -S . -B build-switch -G Ninja -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake \
     -DCMAKE_BUILD_TYPE=Release -DOOT3D_ENABLE_VULKAN_RENDERER=OFF \
     -DOOT3D_WHOLE_AOT_PRODUCT_MODE=ON -DOOT3D_REQUIRE_WHOLE_AOT=ON -DOOT3D_REBUILD_WHOLE_AOT=ON \
     -DOOT3D_REGENERATE_WHOLE_AOT=OFF -DOOT3D_WHOLE_AOT_GENERATED_DIR=$W/gen/cpp \
     -DOOT3D_WHOLE_AOT_PROGRAM=$W/gen/aot_program.json \
     -DOOT3D_WHOLE_AOT_CODE_BIN=... -DOOT3D_WHOLE_AOT_EXHEADER=...
   cmake --build build-switch --target oot3d_native_game_nro
   ```
   (For Mesa with the cache, see the corresponding section in `docs/OOT3D_SWITCH_WHOLE_AOT_PORT.md`.)
5. Stage the SD with `scripts/switch/stage-product.sh` and copy `switch/oot3dre/` to the card.
   Launch from the Homebrew Menu **in title mode** (holding R on a game), not from the album.

### PGO: collecting a profile on the console

GCC profile-guided optimization of the 256 whole-AOT shards (`OOT3D_WHOLE_AOT_PROFILE_MODE`,
`CMake/oot3d/native_runtime.cmake`), following nfsmw-nx and sa2-nx (sa2-nx measured ~15% from one
session). The workshop wrapper is `~/workshop-OOT/scripts/build-fork.sh` (env `PGO`, `PGO_PROFILE`,
`BUILD_DIR`); with plain CMake, add the `-D` options it passes (below).

**How the counts are kept.** The instrumented shards are compiled with
`-fprofile-generate=sdmc:/switch/oot3dre/pgo -fprofile-prefix-path=<build dir> -fprofile-update=single
-fno-profile-values -fprofile-info-section=gcov_info`. libgcov writes nothing by itself:
`oot3d_whole_aot_pgo.cpp` streams the whole session (the counts only grow) with
`__gcov_info_to_gcda` into `sdmc:/switch/oot3dre/pgo/oot3d_pgo_<N>.stream`, a new `<N>` per session,
every 3 minutes, when the game loses focus (HOME, sleep) and at exit. The writer is a service
thread (priority 0x3B, cores 1-2), never the game thread. Each dump goes to `.stream.tmp` and
replaces the stream only when complete, so closing the game mid-dump keeps the previous one. Every
dump appends `oot3d_pgo_<N>.stream <why> bytes= ms=` to `pgo/dumps.txt`, and the game log says where
the counts go (`pgo: instrumented build, <n> objects streamed to …`, one object per shard). `-fno-profile-values` keeps
libgcov's value profilers out (shared lists that need atomics; the indirect-call one read
`tpidr_el0`).

**Indirect call census (since 11/08).** The instrumented build also counts every whole-AOT
indirect call (`BLX reg`, computed `ADD pc` calls) per return address and target for the whole
session (`oot3d_native_indirect_profile.h`, installed by `Oot3dWholeAotPgoStart` before guest code
runs; lock-free, both guest cores record). Each dump writes it beside the stream as
`sdmc:/switch/oot3dre/pgo/oot3d_pgo_<N>.indirect.txt` (same session number, same `.tmp` → remove →
rename steps; `dumps.txt` lines gain `indirect_bytes=`): a `# oot3d indirect census v1` header with
`calls= pairs= dropped= threads=`, then one `return target count` row per pair (hex, hex, decimal),
most calls first. `return` is the guest LR at the call (call pc + 4 for `BLX`, the resume pc for
computed calls). It costs ~1.5 MiB plus 512 KiB per recording thread. The census is data for a
later round of guarded direct calls (N2); this round promotes nothing, so the generate and use
builds compile the same dispatcher.

**Size and cost (measured on shard 064, devkitA64 GCC 16.1).** 35 functions, 342 KB of code
without instrumentation: 570 KB instrumented (x1.67) and 90.8 KB of counters (0.27 byte per byte of
code). Over the 133.8 MB `.text`: about 36 MB of counters at most (`.bss`, RAM) and a `.text` of about
220 MB (the linker adds branch veneers past 128 MB; the 2 MB-page copy then takes ~230 MB of the
~3 GB heap). A stream holds every counter of the functions that ran and 8 bytes for each untouched
counter array, so one session file is at most ~36 MB (one file per session, rewritten in place);
at 15-25 MB/s that is 1.5-2.5 s of SD writing per dump on the service thread [estimate: check
`ms=` in `dumps.txt`]. The game thread does not wait for it; other SD reads in that window can.
The instrumented game runs slower (every branch counts): play it for coverage, not for frame rate.

**Steps for the integrator.**
1. Instrumented build, in its own build directory (the product's `build-switch-deko3d` keeps its
   objects):
   ```sh
   PGO=generate scripts/build-fork.sh        # ~/workshop-OOT; BUILD_DIR defaults to build-switch-pgo-gen
   ```
   It compiles the generated C++ from `aot-cache/fork-gen-<tree>-pgo/cpp` (a copy of the normal
   generation; the `.gcda` files are named after that path, so the use build must compile the same
   path) with `-DOOT3D_WHOLE_AOT_PROFILE_MODE=generate`; no `CMAKE_ARGS` needed. All 256 shards
   compile instrumented (more memory per shard: keep `AOT_JOBS` at 4-6). Install
   `build-switch-pgo-gen/oot3d_native_game.nro` in place of the normal NRO (same
   `switch/oot3dre/`, so the game data and settings are used); keep the release NRO to put back.
   A round with extra generator flags (11/08: `--sparse-block-entries --fold-vfp-literals`, see
   "Generator round of 11/08") passes them to both generations through the wrapper's
   `AOT_GEN_FLAGS`; the generate and the use build must get the same value (the flags are part of
   the cache key, so the use build would otherwise look for another `-pgo` path).
2. Play 20-30 minutes, in one or several sessions (each makes its own stream; they add up), with the
   default settings (no `config/fps60`): title and file select, Kokiri Forest, Hyrule Field by day and
   night, Market/Kakariko, a dungeon with fights (the Forest Temple Wolfos, the slowest spot of the
   logs), one boss, the pause menu (items, map, quest), an ocarina song, swimming and a cutscene. End
   with Exit game (L3+R3) for the final dump; after a HOME press wait ~5 s before closing (the focus
   loss dump; `dumps.txt` shows it). Profile only the build that will be optimized: a regenerated
   shard or an edited runtime header loses the profile of the functions it changes.
3. Bring the counts back: copy `sdmc:/switch/oot3dre/pgo/` (FTP or USB) to
   `~/workshop-OOT/pgo/streams/`, then merge them into `.gcda` files with devkitA64's gcov-tool:
   ```sh
   docker run --rm --name pgo-merge -v $HOME:$HOME -w $HOME/triaevum-switch/tools/oot3d/native_a32_runtime \
     retuned-switch-prep:local python3.12 whole_aot_pgo_merge.py \
     --streams ~/workshop-OOT/pgo/streams --output ~/workshop-OOT/pgo/profile
   ```
   (`gcov-tool merge-stream` per session, then each file's summary gets runs = sessions and
   sum_max = the largest count: the stream API writes zeros, which would make every block hot.) It
   refuses an `--output` that already has `.gcda` files (merging adds); lone `.stream.tmp` files are
   skipped. Then empty `pgo/` on the SD card. Keep `~/workshop-OOT/pgo/profile` with the release.
   The `.indirect.txt` files in the same folder (ignored by the merge) are added up with
   ```sh
   python3 tools/oot3d/native_a32_runtime/whole_aot_indirect_census.py ~/workshop-OOT/pgo/streams \
     --program ~/workshop-OOT/aot-cache/fork-gen-<key>/aot_program.json \
     --output ~/workshop-OOT/pgo/indirect_census.json
   ```
   which prints the calls, the share of calls from single-target sites, the share the 1/2/3
   hottest targets of each site cover and the hottest sites (N2 candidates), and writes every site
   with its targets as JSON.
4. Optimized build:
   ```sh
   PGO=use PGO_PROFILE=~/workshop-OOT/pgo/profile scripts/build-fork.sh   # BUILD_DIR defaults to build-switch-deko3d
   ```
   It lists the functions the collection ran (`whole_aot_hot_from_gcda.py`), regenerates the `-pgo`
   C++ in place with `--hot-functions` (the giant functions that ran keep sched1/gcse-after-reload;
   the attribute changes no profile checksum) and configures `-DOOT3D_WHOLE_AOT_PROFILE_MODE=use
   -DOOT3D_WHOLE_AOT_PROFILE_FILE=<profile> -DOOT3D_WHOLE_AOT_HOT_FUNCTIONS=<list>`: the shards get
   `-fprofile-use -fprofile-partial-training -fprofile-correction -fno-profile-values`
   (`-fprofile-correction`: counters updated without atomics by several threads, and read while
   running, are not flow-consistent) and, since test.8, `--param=max-inline-insns-auto=64
   --param=inline-unit-growth=12`: recompiled code marks no function inline, so GCC's default limit
   of 30 decided every call; sa2-nx measured 41 % fewer executed calls at +2 % size with these
   values. Every Switch build also compiles the shards with `-fomit-frame-pointer` (devkitA64's GCC
   sets up x29 in every non-leaf function by default). Neither changes a profile checksum: inlining
   and the frame layout come after the profile is read. With plain CMake and an empty `OOT3D_WHOLE_AOT_HOT_FUNCTIONS`,
   the configure derives the list itself (`<build>/whole_aot_hot_from_gcda.txt`) and warns when
   pre-generated C++ was not generated with it. All 256 shards rebuild (new generated path). A plain
   `scripts/build-fork.sh` afterwards goes back to `PROFILE_MODE=none` and the normal C++.
5. Measure: the same spots and save as a 0.1.1 session (Forest Temple Wolfos, Hyrule Field);
   compare `guest` and `game_pair_ms` per `perf.txt` window.

## On-console diagnostics

- `sdmc:/switch/oot3dre/boot-status.txt` — startup stage and readable error; in game, a heartbeat
  (`host_frames`/`guest_frames`) every 600 frames, written by a service thread
  (`config/async_status_writes`, "boot-status.txt heartbeat off the game thread").
- `logs/perf.txt` — FPS and ms per phase, the area of each window and, with `config/actor_profile`,
  the cost of the actors (format below, "Area ids and actor costs"); `logs/hitches.txt` — one line
  per late presentation, with its area; `logs/oot3d_native_game.log` (with a guest fault report,
  below, "Guest fault report"); `logs/glthread.txt`.
- Crashes: `atmosphere/crash_reports/` (the `.nro` is loaded by hbloader; the base can be
  found by aligning the return addresses with `bl/blr` instructions in the ELF).
- Hangs (frozen image, no crash report): `logs/hang.txt`, from the hang watchdog
  (below). Disable with `config/no_hang_watchdog`.

### Freeze at the Normal/Master Quest choice and hang watchdog (2026-10-17)
Symptom (integ5, `fps60` legacy, `parallel_presentation`, `config/heap_check_windows=1`): ~5 s
after opening, the image froze on the animating cards; no crash report and no error in the log.
`switch-logs/crash1/perf.txt`, session 68: windows 150 and 300 and nothing more.

**Where the game thread stopped (probable, from file evidence).** The last line (window
300) ends mid-way, at `... present_4p=0 hold_`, without `\n`. The line is built by a
`std::ofstream` opened and closed every window; the libstdc++ buffer on devkitA64 is `BUFSIZ` =
1024 bytes and, when a string does not fit, `xsputn` writes buffer + string at once: the file
only receives the line in ~1 KiB chunks and, if the window finishes, the destructor closes and writes the rest.
The 2060 bytes written are two such chunks; the third would come out around byte ~3083, which in a
complete line falls inside `mesa:`. So the game thread entered the window-300 block and never
reached `close`: it stopped between `hold_` and the end of `mesa:`. In that stretch there is no wait on the render
thread, the pacer or the stream (`GetWaitStats` and the `interpolationPerf` mutex come before
`hold_`); sys-clk had already answered (`clocks: ... clk_ipc_us=16` is in the line); the backend and Mesa
statistics (`mesa_switch_get_stats`, `cache_status`) only read atomics/a static vector.
What remains: the **`mallinfo()`** from `config/heap_check_windows=1` (every window) and the write of the
chunk to the SD. newlib's `mallinfo()` (`__malloc_update_mallinfo`, checked in the disassembly of
`libc.a`) holds the global malloc lock and walks each bin via `bk` until it returns to the header, with no
limit or check: with a corrupted free list (a double free leaves `p->bk == p`; a
use-after-free writes into `fd/bk`) the loop never ends, the lock stays held and any thread that
allocates stops — the whole process freezes without a crash. Heap corruption had already been found by
`mallinfo` (crash at the 21st window, `interp_scale=1.5`, interpolation section), and the config was
enabled precisely to hunt the next one. Probable cause: **heap corruption (origin still
unknown) + `mallinfo` in an infinite loop holding the malloc lock**; not proven (the thread's PC is
missing), and the SD write is not ruled out. The watchdog below answers this next time.
Three other sessions in the same file also end mid-line (3150, 13650, 34950;
34950 also at `hold_`): they may be HOME exits during the block, nothing can be concluded from them.

**Hypotheses revisited and ruled out for this case:**
- *Lost wakeup in `NativeRenderCommandStream`* (signal only when someone is waiting, 9b45d8e6): all
  predicate state and the waiter counters (`mWorkerWaiting`, `mProgressWaiters`) change
  under `mMutex`; the waiter increments the counter under the lock before `wait`, which releases the lock
  atomically; the signaler tests the counter under the same lock after changing the state. Either the
  signaler sees the counter > 0 and signals, or it changed the state first and the predicate (tested under the
  lock before sleeping) already sees it. `BeginShutdown` changes `mShutdown` under the lock and always signals both
  condvars. There is no lost signal. Stress proof:
  `oot3d_native_render_command_stream_stress_tests` (1 and 2 frames in flight, mixed Run/Drain,
  empty/yield/sleep commands, concurrent reader with `try_lock` like the watchdog, stop requested from
  inside a command; a sentinel aborts if nothing advances for 20 s): clean under TSan (100 thousand and 300
  thousand commands per configuration) and, without TSan, 4 million commands (2 M with 1 and 2 M with 2 frames
  in flight: 952 thousand submitter waits, 436 thousand worker waits, 2.19 M skipped signals) plus 1050
  stops from inside a command, with no hang at all. TSan found only a new race in the reader itself (`StartWorker`
  wrote `mStop` outside the lock): fixed.
- *PICA plan resolves with the build mutex every up to 32 draws*: a single build mutex,
  never held together with the queue's; the batch pool (`BatchPool::Mutex`) is only taken alone
  or inside the build one (never the reverse): acyclic lock graph. The atomic stop
  (`mStopRequested`) is only a shortcut; the worker's wait uses `mStop` under the queue mutex.
- *sys-clk*: the window-300 call answered (16 us). The session is opened once, at window 1.
- *Pacer/cadence and chunked menus/16:9 fade*: they run on the render thread or outside the
  `perf.txt` block; they do not explain the game thread stopped inside it.

**Fix: bounded walk instead of `mallinfo()`** (`oot3d_heap_bin_check.h`). Same sum
(free = bins + top; `heap_used_mb` = arena − free, i.e. `uordblks`), with the malloc lock, but
each link is checked (pointer inside `[fake_heap_start, fake_heap_end)` and aligned, plausible
size, `p->bk->fd == p` and `p->fd->bk == p`), cycle detected (Brent) and a step cap. A
corrupted list becomes `heap_corrupt=<reason> bin=… chunk=… size=… fd=… bk=…` in `perf.txt` and a
"HEAP CORRUPTED" report in `hang.txt` with the state of all threads; the walk then stops
for this session. New field `heap_free_chunks`. Tests: `oot3d_hang_watchdog_tests` (synthetic heap
in the newlib layout: sum equal to `mallinfo`'s, double free, self-loop, cycle, pointers outside the
heap/misaligned, absurd sizes and 3000 heaps with random links — always terminates and never
reads outside the heap, ASan/UBSan). The corruption itself remains: the report gives the chunk and the threads.

**The corruption was a one-off event (fixed on 10/26).** The report (`bin=10 chunk=0x27fe173a0
size=0x51 fd=0x2805553e0 bk=0xed53910000001a`: free chunk of 0x50, requests of 57 to 72, `fd` intact and
only `bk` changed, looks like a write after free) appears in the folders of tours 16 to 27, but the
Switch `perf.txt` accumulates sessions: it is the same line (10887, session 96 = tour16, pgo5o/Mesa)
copied along. In the next 17 sessions with the walk enabled and in the 4 with the guard (p6r-p6u) it did not
come back. Before concluding that something "repeats", check which session of the accumulated file the line
is in.

**Guard pages (`config/guard_alloc`, `oot3d_switch_guard_alloc.h/.cpp`).** The link wraps
newlib's `_malloc_r`, `_memalign_r`, `_free_r`, `_realloc_r`, `_calloc_r` and `_malloc_usable_size_r` (each one
in its own object, so it catches malloc/new/delete for the whole process). devkitA64's `malloc()` sends
every request of 32 bytes or more to `_memalign_r(32, n)`: without wrapping that one, nothing would get a guard;
that is why the object stays 32-aligned. With the file on the SD and from the start of the game session
(`GuardAlloc::Arm()` alongside `HangWatch::Start`), requests in the range get 2 pages: header and
object at the end of page 0 and page 1 as slack (the header of newlib's next chunk sits 16
bytes before its aligned pointer and cannot land on a closed page). On free, page 0 loses
access and the block sits in a FIFO quarantine before returning to malloc. An access to a freed block
becomes an exception immediately. File: `min max quarantine live`, empty = `57 72 4096 32768` (quarantine of
32 MiB; above 32768 live blocks, 256 MiB, requests go to the normal malloc).

*p6r (10/26) did not open*: with the guard from the constructor, every small boot object cost 12 KiB
and boot ran out of memory (`boot-status.txt`: `status=failed detail=Not enough space`; Atmosphère crash
report = User Break in hbl). Fix: enabled only in the session, 2 pages instead of 3 (no
guard page for overflow: the corruption is use-after-free) and the live cap.

*p6s, 2nd run (10/26)*: with the quarantine at 32768 the game crashed on the first frame of the session inside
`SWITCHAUDIO_PlayDevice` (SDL audio thread), and the handler did not even write `hang.txt`: each
closed page splits a kernel memory block and tens of thousands exhaust the process. The 1st
run (quarantine 4096) completed the whole tour: 1.1 million guarded blocks, no fault, but the
game frees ~2900 blocks of 57-72 bytes per second, so 4096 only watches ~1.4 s.

**Canary mode (default since p6t).** The file gained a 5th field `canary|page`; empty =
`57 72 131072 32768 canary`. In canary mode the block is the object with a 256-byte header in front
(ordinary allocation, no kernel call). On free the object becomes 0xFD and sits in a quarantine of
131072 blocks (~45 MiB, ~45 s); when it leaves, the bytes are checked and, if any changed,
`hang.txt` gets "USE AFTER FREE (canary)" with serial, size, how long it lived, how long ago it was
freed, the changed ranges with the bytes, and the allocation and free stacks. A double free becomes
"DOUBLE FREE (canary)" (the second free returns nothing). It does not give the PC of the write, but it gives the
object's owner; then page mode can target only it. Page mode stays capped at 4096 in quarantine.
`perf.txt`: `guard_canary=1 guard_canary_hits guard_double_frees`.

*p6t (10/26) froze the whole console*: the canary filled the object with 0xFD on free. The
`hang.txt` showed "EXCEPTION" in `__wrap__free_r` (game thread, `vector<Oot3dPicaDrawSubmission>`
reallocating): free read `ptr - 256` to find the header and the address was not mapped (`far`
= ptr − 0x100, `esr=0x92000007`). Fixes in p6u: a mark at `ptr - 8` (in an ordinary block that is
newlib's chunk size, always readable) before reading the rest of the header, and free keeps a
**copy** of the object (384-byte header, range up to 128) instead of filling with 0xFD: reads
after free keep seeing the old data, as without the guard, and only writes are flagged
(report with the from/to bytes).

*p6u (10/26)*: whole tour (44 warps, 32400 frames) with the canary: 1.55 million blocks of 57-72
bytes, each checked ~45 s after free, no write after free, no double free and
244 heap walks without corruption. `config/guard_alloc` was removed from the SD; the exception handler stays
(always on) and so does the walk (`config/heap_check_windows`), to catch the next occurrence.

The libnx exception handler (always on, writes and returns, so the Atmosphère crash report
still comes out) writes "EXCEPTION" to `hang.txt`: `far`, PC/LR/chain of the faulting thread, `USE
AFTER FREE` with serial, size, offset in the object, how long ago it was freed and the allocation
and free stacks (`addr2line` on the offsets), plus the other threads. `perf.txt` gains `guard_alloc=1
guard_made guard_live guard_quarantine guard_fallbacks guard_skipped`. Cost: 8 KiB per block in the
range and a kernel call on free; diagnostics only. Test: `oot3d_switch_guard_alloc_tests`.
Guard-page idea: Chronicle PR #205.

**Hang watchdog** (`oot3d_hang_watchdog.h/.cpp`, on by default on Switch,
`config/no_hang_watchdog` disables):
- Cheap markers: each thread with a role (game, render, plans, host audio, SDL audio)
  gets a slot in `PlaceSwitchThread`. Stage = one relaxed store (`frame_begin`, `guest_refresh`,
  `present_visual`, `ui_submit`, `present_submit`, `frame_end`, `perf_window`, `perf_clocks`,
  `perf_heap_walk`, `perf_file_close`, `wait_frames_in_flight`, `wait_drain`, `sync_command`,
  `render_idle`, `render_command`, `render_pacer`, `render_swap`, `render_resolve_plans`);
  progress = load + store by the owner (one per host frame on the game, one per command on the render thread).
  Nothing per draw; the stream waits only mark when they actually block.
- A service thread (0x3B, cores 1|2) wakes every ~1 s. If the game or the render thread
  (not idle) goes > 3 s without progress with the app in focus, it writes **once**
  `logs/hang.txt` (append, `FsWriteOption_Flush`), via the libnx FS API directly — no `fopen`,
  no float `printf`, no allocation at all: the hang may be the malloc lock itself.
  When everything moves again, it writes `--- recovered after N ms` and re-arms (at most 8
  reports per run). Out of focus (HOME) and jumps of > 2.5 s in the watchdog itself (console
  sleep) reset the count.
- Contents: stage, progress (= game `host_frames` / render-thread commands), stall time
  and, for each registered thread (including service ones: Mesa, spdlog…), **PC, LR, SP, FP, x0–x2,
  x19, the frame-pointer chain (16) and a stack scan** for code addresses. The
  thread is paused for an instant with `svcSetThreadActivity` (the pause waits for it to leave the core),
  read with `svcGetThreadContext3` (only works with the thread paused; the same way a
  debugger does) and resumed; only if the NPDM allows it (`envIsSyscallHinted(0x32/0x33)`), otherwise the
  report says so and keeps to the markers. Addresses inside the NRO come out with the offset
  `(+0x…)` for `aarch64-none-elf-addr2line -e oot3d_native_game.elf`. Also: the last service
  call (`sm:AtmosphereHasService(sys:clk)`, `sm:GetService(sys:clk)`, `sys:clk GetApiVersion`,
  `sys:clk GetCurrentContext`; `IN_PROGRESS` if it did not return), the stream state read with
  `try_lock` (`queued`, `frames_queued`, `busy`, `worker_waiting`, `progress_waiters`,
  `submitted/executed`, waits and `signals_skipped`; `mutex=BUSY` if stuck) and the pacer.
- `perf.txt` (`threads:`) gained `hang_wd=1 hang_reports=N`.
- How to read: game in `perf_heap_walk` with PC in malloc/`__libc_lock_acquire_recursive` = malloc
  lock stuck; look in the other threads for whoever is inside `malloc/free`. Game in
  `wait_frames_in_flight` + render in `render_swap`/`render_pacer` = render thread stuck in
  swap/pacer. `last_service_call=… IN_PROGRESS` = IPC with no response.

### Update (2026-10-16, night)
- Real on-console profile (`config/guest_profile` → `logs/guest_profile.txt`): the most expensive
  functions were audio effects (reverb/echo) and `Runtime_Memcpy`; rewritten in native C as exact
  replacements (millions of cases, zero differences) — estimated gain ~4% of logic.
- Native ARM64 VFP enabled (`--native-vfp-aarch64`), validated with 193 million checks under qemu.
- Text literals rewritten by TopScreen excluded from constant folding.
- Builds done on a Ryzen 5 5600G machine (WSL2) with ccache: full ~30–60 min, incremental ~1 min.
- Switch controls: buttons by label, as on the 3DS (A/B/X/Y in the right places; devkitPro's SDL2
  mapped by position, Xbox style). ZL/ZR do the game's L/R (aim/shield) and physical L/R do
  ZL/ZR. Mapping in `ConnectedPhysicalDeviceManager.cpp`.
- Switch defaults (no files on SD): render thread on, 2× resolution (3× = 720p made the GPU the bottleneck: 23.4 vs 28.5 FPS measured), FSR 1 and 4× anisotropic.
  Disable with `config/serial_presentation`, `config/resolution_scale`=1, `config/upscaler`=linear, `config/anisotropy`=1.
- HUD fixed: the PICA VAO leaked into the host-drawn UI (hearts, rupees, icons), which
  inherited instance divisors and sampled a single texel. Audio: larger audio queue ceiling,
  high-quality resampling and render thread below audio priority (residual crackle under study).

### Native replacements and the guest profile (2026-10-17)
- The profile footer's "refusals" were an artifact: in measured frames the profile installs the
  callback on all blocks and `Hooked()` refused every replacement (block ones at loop top, on every
  iteration). The measured time of those functions was the translated code's. Now the profile
  registers itself (`Oot3dGuestOverrideProfileHook`), replacements only refuse if the profile would
  forward a PC from the range, and native time is attributed to the entry block.
- Reading the profile: ~180 ns per block entry is the profile's own; a block's real cost is
  `ns/entry - 180`. Short, heavily executed blocks (audio loops, mutex) cost almost nothing.
- Largest real cost in Kokiri Forest: `Mtx3x4_Multiply` (0x36C174, ~440 calls/frame, manual
  external call). New exact kernel (`oot3d_native_mtx3x4_kernel.h`, native VFP with the guest's
  FPCR): ~4.7x fewer instructions; the old double path got IXC/UFC and the sign of flushed zeros
  wrong (~10% of test matrices diverged from software).
- New prologues use `"inline": true` in `guest_overrides.json`: they don't shift shard lines, and
  PGO for the shard's other functions stays valid (only the function with the prologue loses its profile).
- Systemic bottleneck of generated VFP: `Oot3dVfpNative*` falls back to software on every zero
  result, including exact zeros (x*0, a-a), common in rotation/scale matrices. Solved in the
  header round (below, `--vfp-zero-aware`).

### Header and generator round (2026-10-17)
Changes that recompile all 256 shards and require a new PGO collection, bundled into a single round.
Each has a switch for A/B; without the generator flags the generated C++ is byte-for-byte the previous one.

**Final C++ generation command** (from `tools/oot3d/native_a32_runtime`; `--guest-overrides`
already applies the replacements, so `apply_guest_overrides.py` afterwards is idempotent and changes
nothing):
```sh
python generate_whole_aot_cpp.py --program ~/oot3d-work/gen/aot_program.json \
  --selection whole_aot_functions.json --code ~/oot3d-work/extract/exefs/code.bin \
  --output ~/oot3d-work/gen/cpp-lean --shards 256 --shard-strategy affinity \
  --native-vfp-aarch64 --vfp-zero-aware --lean-stack --guest-overrides \
  --giant-function-instructions 1000
python apply_guest_overrides.py --generated ~/oot3d-work/gen/cpp-lean
```
(Without `--vfp-zero-aware --lean-stack` the output is exactly the current `cpp-lean`; checked file by file.)

1. **VFP with exact zero in native** (`--vfp-zero-aware`, requires `--native-vfp-aarch64`). All
   arithmetic operations (VADD/VSUB/VMUL/VNMUL/VDIV/VSQRT/VMLA/VMLS/VNMLA/VNMLS) use
   `Oot3dVfpZeroAware*` (`oot3d_native_a32_vfp_aarch64.h`). Hot path identical to
   `Oot3dVfpNative*` (one instruction and one test); a zero/NaN result calls the cold half
   `ZeroAwareSlow<Op>`, which keeps the native zero when it is exact in both models (finite,
   non-subnormal operands; exact cancellation `x == -y`, two zeros, or a zero factor; in VMLA and
   family the native product must also match the software one) and otherwise runs software as before.
   FZ case: a sum/product of normals giving a flushed subnormal is NOT exact (ARMv8 keeps the
   sign, software gives +0, and there is UFC/IXC): goes to software. The Mtx3x4 kernel uses the same
   predicates. Proof: `run_vfp_aarch64_tests_qemu.sh` (Switch devkitA64 -O3 under qemu, 16 modes
   RMode×FZ×DN, value and flags) with 299 million checks: 3.6 million exact zeros stayed native
   and 1.5 million inexact zeros were recomputed, zero divergences; Mtx3x4 (230
   million operations) and vfp_fast pass. `run_vfp_zero_aware_mutations.sh`: 9 mutations of the
   criterion (accept subnormal in sum or product, accept flushed product, accept any
   zero in each operation) are all detected.
2. **Stack traffic.**
   - 16-byte `Oot3dWholeAotFlow` (`OOT3D_WHOLE_AOT_FLOW_IN_REGISTERS`, default 1; 0 restores the
     12-byte layout, always program-wide). With 12 bytes (one byte, padding and two
     words) GCC built the flow in a stack temporary on every return and every call
     (store, reload, store again before the common epilogue), including the hot path of every
     guest call. With a fourth `Reserved` field (always 0) it goes straight into x0/x1.
   - `--lean-stack`: the destination of a guest read is no longer initialized to 0 (`ReadFast`
     always writes when it returns true; with false the value is dead) and LDM with a single-page
     path doesn't pass the address of `spanWords` to the word-by-word path (which reads into its own
     temporaries): the array stays in registers and the words go from load straight into state. The
     `str wzr, [sp]` before each load and the LDM words' round trip through the stack vanish from the
     hot path; the cold path (page-crossing/MMIO) gets slightly bigger.
   - Spills around cold calls: they stay only on cold paths (GCC already splits live
     ranges); the ones left on the hot path are the `frame`/`context`/`state` pointers around
     each guest call, which cost the same in callee-saved. Not touched.
3. **Generation counter `mRangeGeneration`: evaluated, no change** (replaced on 2026-11-05 by
   store cards, "Recompiled-code overhead" below). The fast write does load,
   add, store of the counter and store of the page stamp. Generations are observable (exclusive
   monitor LDREX/STREX via `WriteGeneration()`, GPU cache page stamps,
   `CaptureState`), so they can't be eliminated. Reordering (read before the guest store, write the
   counter last) didn't change any instruction in the measured shards: after each write the
   fast and slow paths (`WriteFastSlow`, which changes the counter) merge, and at the merge GCC
   reloads. Batching would require a per-function local counter, written before every slow
   path, call, hook and exit (the same problem as register promotion); not done.
4. **Register promotion** (`--promote-registers`, evaluation commit integrated; off,
   it only adds `Oot3dAotRunBlockEntryHook` at the end of the header): future rounds don't need a
   full build just for it.

Static measurement (devkitA64 GCC 16.1 with the shards' real flags, no PGO; instructions / loads /
stores / stack loads / stack stores; "all" = new header + `--vfp-zero-aware
--lean-stack`):

| shard | before | Flow 16 B | all |
|---|---|---|---|
| 000 | 157339 / 30343 / 27669 / 4505 / 13287 | 157204 / 29464 / 18464 / 3622 / 4080 | 160288 / 28969 / 17239 / 2950 / 2277 |
| 091 | 84854 / 16718 / 14211 / 1864 / 6479 | 87987 / 16569 / 9986 / 1722 / 2258 | 87840 / 16690 / 9334 / 1826 / 1586 |
| 150 | 116001 / 28857 / 22997 / 10189 / 14011 | 116861 / 28229 / 18800 / 9527 / 9809 | 123776 / 30679 / 19965 / 11559 / 10481 |
| 243 | 114658 / 28978 / 20779 / 10090 / 11973 | 115653 / 27833 / 18886 / 8957 / 10102 | 124378 / 30696 / 19982 / 11171 / 10490 |

The static count mixes hot and cold paths: both generator flags grow cold code
(call to `ZeroAwareSlow`; one `ReadFast` per word in word-by-word LDM) and shrink the
hot code. The dynamic count under qemu is in the next table.

Dynamic count (qemu-aarch64 with one instruction per TB, executed PCs × objdump; differential
harness with the same code on both sides, 32 cases × 40 attempts, same inputs; translated
code only, in millions; instructions / loads / stores / stack loads / stack stores):

| variant | instr | ld | st | stack ld | stack st |
|---|---|---|---|---|---|
| before | 1459.85 | 362.05 | 197.71 | 32.13 | 40.53 |
| Flow 16 B | 1459.81 | 362.00 | 197.70 | 32.08 | 40.52 |
| `--lean-stack` | 1451.42 (−0.58%) | 362.05 | 189.28 (−4.3%) | 32.13 | 32.10 (−20.8%) |
| all | 1451.38 (−0.58%) | 362.00 | 189.27 (−4.3%) | 32.08 | 32.09 (−20.8%) |

The harness functions (replacements and their closure: reverb, memcpy, curves, matrices) are
loops with few calls: the Flow gain barely shows here; it is at call and return sites
(static above), proportional to the game's number of guest calls. Inputs are
random and barely exercise VFP with FZ=1 (54 thousand software VFP instructions in 1.46
billion), so the `--vfp-zero-aware` effect only shows in the game; the Mtx3x4 kernel, which uses the
same criterion, measured ~4.7x fewer instructions with exact zeros native.

Round proofs (scripts in the repository; run on the Ryzen and the notebook):
- `run_register_promotion_equivalence.py --baseline <current cpp-lean> --promoted <generated with
  --vfp-zero-aware --lean-stack>`: the same 314 real functions (replacements, functions with
  block replacement and the call closure) from both generators in two namespaces, equal state,
  memory, generations, budget, hooks and tracing: host 32 cases × 100 thousand, qemu-aarch64
  (Switch -O3, native VFP) 32 cases × 20 thousand, zero failures.
- `run_guest_override_equivalence.py --qemu-aarch64` on the new output: 20 of 21 cases OK. The failure,
  `Math_SmoothStepToF` (0x36E168, attempt 140844: FPSCR with extra OFC in the native replacement,
  FZ=0/RN), **already existed**: it repeats identically with the current `cpp-lean`. It belongs to the
  replacement, not this round (the translated side uses software in this mode); to be fixed in the replacement itself.
  **Fixed (2026-10-18):** the replacement used `Oot3dVfpAdd/Subtract/Multiply`
  (`oot3d_native_a32_vfp_fast.h`), whose fast path does host float math. On console and
  under qemu they run inside `Oot3dGuestFpScope` (guest FPCR, FPSR folded into the guest FPSCR on
  exit), so flags from auxiliary computations leak to the guest: in the TwoSum of `s0 - s4`
  (0x36E1C0) with `s4 = FLT_MAX` and `s0 = 0x7EC70697`, `sum - a` overflows (OFC, and IOC from inf - inf)
  although the subtraction itself doesn't overflow. Now the replacement uses the same `Oot3dVfpNative*` as the
  generated code (guest instruction with FZ=1, full software in other cases; the first
  comparison, before the last refusal, stays in software). The differential test gained edges for
  this function (near FLT_MAX, inf, NaN, subnormals, all RMode×FZ×DN) and 16 fixed regression
  cases (attempt 140844 in the 16 modes; the old version fails on the first). Proof:
  host 20 million and qemu-aarch64 4 million attempts, zero failures.
  **The others (2026-10-18):** 0x00372070, 0x002CDE90, 0x003325F0 and 0x003727F0 also used the
  fast path inside the guest scope. Two real leaks, found by the new edges under qemu:
  - `oot3d_translate_mtx3x4_local` (attempt 9019, FZ=0/RN): `m[7] += 2^-24 * -0x0C7FFFFF`. The
    exact product lies just below 2^-126 and rounds to -2^-126; the fast path's double -> float
    conversion detects tininess before rounding (ARMv8) and raises UFC, which
    software doesn't raise;
  - `Math3D_CylOutsideCylDist` (attempt 7766, FZ=1): the TwoSum of `dx = x0 - x1` with `x1` near
    FLT_MAX overflows (extra OFC/IOC).
  `FUN_002cde90` (just `s0 * 0.1f`) and `Math_SinF` (inputs bounded by |x| < 12867) didn't leak in
  4 million attempts with edges, but had the same mechanism.
  Fix: all replacements do VFP arithmetic through the `Vfp` namespace of
  `oot3d_native_guest_overrides.cpp`. On AArch64 it calls the generated C++'s `Oot3dVfpZeroAware*`/`Native*`
  (`--native-vfp-aarch64 --vfp-zero-aware`): one instruction with FZ=1, full software in
  other cases. On other hosts (no guest FP scope) it uses the host float fast path.
  The differential test gained `EdgeFloat`/`NearMinNormalFactor`/`EdgeFpscr` (near ±FLT_MAX,
  high exponents, inf, quiet and signaling NaN, subnormals, minimum normals, products just
  below 2^-126, the 16 RMode×FZ×DN modes with accumulated flags) in the VFP functions (the 5 above,
  `FUN_003094cc`, `Math3D_CirSquareVsTriSquare`, the two curves and `Mtx3x3_Multiply`). It also gained
  fixed cases: 0x00372070 with both cases in the 16 modes (32) and 0x003325F0 with 16. The old
  versions fail on the first; without the fixed cases, random edges find both failures.
  Proof (Ryzen): qemu-aarch64 with 4 million attempts per VFP function (10 functions; two seeds
  on the 5 main ones) and 200 thousand on all; host with 20 million per VFP function and 1 million on all.
  Zero failures. New measurement knobs in the test: `OOT3D_QEMU_FPSCR`, `OOT3D_QEMU_CLEAN` and
  `OOT3D_NO_REGRESSION`.
  Mtx3x4 kernel (`Mtx3x4MultiplyFast`): the `HostFloat` path (FZ=0) runs in an external call,
  under `Oot3dGuestFpHostCallScope`, with host FPCR and FPSR discarded on return, so it doesn't leak. The
  native path saves and restores FPSR. `Mtx3x3_Multiply` already used `Oot3dVfpZeroAware*`.
  **Cost and decision:** instructions executed under qemu (`-one-insn-per-tb`), game FPSCR
  (0x03000000), no hooks or short budget, 2000 attempts, per call and with refusals
  included:

  | function | translation | new | old |
  |---|---|---|---|
  | 0x00372070 mtx3x4_local | 1410 | 1606 | 2470 |
  | 0x002CDE90 | 569 | 664 | 684 |
  | 0x003325F0 CylOutsideCylDist | 917 | 1521 | 1794 |
  | 0x003727F0 Math_SinF | 37197 | 37270 | 37649 |
  | 0x0036E168 SmoothStepToF | 807 | 1032 | 981 |

  The new version is cheaper than the old in 4 of 5, but none beats the current translation (which already
  has `--vfp-zero-aware --lean-stack`). So the 5 were marked `"disabled"` in
  `guest_overrides.json`: they are not enabled in the generated C++ (`load_manifest` skips them) and remain in the
  differential test (`include_disabled=True`). This takes effect at the next C++ generation. Instruction
  count is not time on the A57; to re-enable any, measure on console.
- `test_whole_aot_cpp.py` (44 tests, including those for the new flags: optional, dropped from the manifest
  when off, identical C++ without them).

### Generator round of 11/08: N4, VFP literals, indirect census
Changes for the next PGO collection (they change every shard, so the old profile no longer applies).
Each is a generator flag; without them the shards are byte for byte the previous ones (the registry
gains `Oot3dWholeAotHookGates()`, which says "every block").

**Generation command** (from `tools/oot3d/native_a32_runtime`; the wrapper passes the two new
flags through `AOT_GEN_FLAGS`):
```sh
python3.12 generate_whole_aot_cpp.py --program <aot_program.json> --selection whole_aot_functions.json \
  --code <code.bin> --output <cpp> --shards 256 --shard-strategy affinity \
  --native-vfp-aarch64 --vfp-zero-aware --lean-stack --guest-overrides \
  --giant-function-instructions 1000 --sparse-block-entries --fold-vfp-literals
python3.12 apply_guest_overrides.py --generated <cpp>
```

1. **N4: budget and hook gate only where needed (`--sparse-block-entries`, `--hook-gates`).**
   Every block used to run `Oot3dAotEnterBlock` (budget decrement and hook gate test). Now
   (credit: ReXGlue/XenonRecomp-style loop barriers only at loop headers; sa2-nx's pruning):
   - the **budget** stays at each function entry and at every target of a DFS back edge of the
     function's `goto` graph (every directed cycle contains a back edge, so every loop, irreducible
     ones too, passes a decrement; the generator re-proves it with a topological sort of the rest);
     a block without its own decrement is charged by its dispatch (`switch (entryPc)`: resumes,
     indirect calls into a block, the registry's re-dispatch). Every nested call enters a callee at
     a charged entry, so the native call depth is still bounded by the budget (the 2048 of the
     Switch keeps its stack bound), and a run executes at most budget × largest function blocks;
   - the **hook gate** stays only at the PCs of `whole_aot_hook_gates.json` (330 PCs), the union
     of every runtime hook list, written by the host tool `oot3d_block_entry_hook_census` from
     `Oot3dNativeBlockEntryHookPcs()` (`oot3d_native_block_entry_hooks.{h,cpp}`, the only place
     that builds the list; `tests/switch/run.sh` checks the file is current). A gated block charges
     too, so a run's first block is always charged and "first block" stays `BlocksConsumed() == 1`;
   - every block stays a dispatch entry (resumable anywhere; the product audit is unchanged);
   - **refusal**: under sparse code, setup throws (fatal screen, boot status) when a hook PC has
     no gate or a mode wants every block (`--trace-a32-blocks`, `--profile-a32-blocks`), the
     dispatch throws for any later ungated list, `config/guest_profile` and `config/guest_spike_ms`
     are refused with a `TRIAEVUM_GUEST_PROFILE refused:` line (the game continues), and the
     title plugin refuses sparse code (its ABI has no gate list).
   - **What changes for the guest:** nothing in state; `BlockLimit` exits (the cooperative thread
     switches and the core-0 kernel-lock retakes) come only at charged blocks. Measured on the
     last PGO session's real block counts (16 hottest shards, half of guest time, 1.30 G block
     entries, `.gcda` paired with rebuilt notes): 73.7 % of block entries now run no entry code,
     25.8 % only the decrement, 0.5 % the gate; 3.8 block entries per budget unit. With the
     unchanged Switch budget of 2048 a slice runs ~3.8× as many blocks (about 0.7 → 2.5 ms of guest
     code), so `BlockLimit` exits per step drop ~3.8× and a thread readied by core 1 or by host
     events may wait up to ~2.5 ms more at worst (SVCs still switch as before). World stops wait
     correspondingly longer for core 1 to leave guest code.
   - Static (devkitA64 16.1, Switch shard flags, no PGO; shards 077/091/180/217, the hottest):
     instructions 454,854 → 389,835 (−14.3 %), loads 118,552 → 101,351 (−14.5 %), stores
     69,102 → 53,778 (−22.2 %), `.text` 1.82 → 1.56 MB; all 256 shards: 169,729 entry sites →
     314 gated + 20,862 budget-only + 10,236 dispatch charges, C++ 349 → 325 MB.
   - A pre-existing gap found on the way: 29 hook PCs start no block in the whole-AOT code, so their
     hooks never run in either lowering (`hook_gates_without_block` in the manifest): 26 typed-gameplay
     exits (developer builds) and 3 player-temporal PCs (0x0023C8A4, 0x0023C8F0, 0x0023CAB0).
2. **Loads without the page-flag check (`--fold-vfp-literals`).** `VLDR Sd/Dd, [pc, #imm]` reads
   the read-only text segment like `LDR [pc]`, which was already folded: it becomes a constant
   (same `LiteralImage`, same host-written exclusions; text is mapped read-only for the whole
   process, so the read always returns the `code.bin` bytes and can never fault; only the
   diagnostic read-watch counters stop seeing it, as for `LDR`). 30,246 sites (27,755 addresses,
   11 % of the `ReadFast` sites); 0.073 per block entry in the real profile. Every other load keeps
   its check: a page without `kGuestPageLoadFast` means unmapped (a guest fault), window off,
   write tracing, a watch or a deferred GPU readback, and none of those is static. The next
   provable subset, one check for consecutive loads from the same unmodified base on one page,
   would remove 0.22 checks per block entry (static: 13,473 of ~270k sites); not done this round
   (~0.03 ms per step [estimate]). Stores are unchanged.
3. **Indirect call census** for a later N2 round: see "PGO: collecting a profile on the console".
4. **Fix:** `apply_guest_overrides.py` found no definition for overrides inside a giant function
   marked `GIANT_COLD_ATTRIBUTE`, which a generation without a hot list (every `PGO=generate`
   build) produces: the mirror natives of 0x0046C204 made that generation fail.

Tests: `test_whole_aot_cpp.py` (N4 shape, irreducible loop, refused combinations, VFP literals,
byte-identical when off), `test_apply_guest_overrides.py`, `oot3d_native_block_entry_hooks_tests`
(the 64 option combinations against the previous inline list), the census `--check`,
`oot3d_native_perf_diagnostics_tests` (concurrent recording, also under TSan),
`test_whole_aot_indirect_census.py`, and the A/B of `run_register_promotion_equivalence.py
--n4` (`OOT3D_N4_EQUIVALENCE`: base vs sparse on 259 real functions (the 34 override cases, the
top 60 of the guest profile and the 175 other functions owning a real gate), 2,648 functions per
side with the call closure and the registry owner of every dispatch entry; each side runs to
completion through every `BlockLimit` resume, half the trials with 1-48-block slices; hooks at
the 330 real gates plus test hooks, incl. hooks that change state and skip-first; half the inputs
shaped (registers and stack in a fake heap with plausible words, plausible `.data`/`.bss`);
guest state, memory, write generations, write trace and the hook sequence must be equal, the
budget counters are free). Host g++ -O2, 20k trials per case for N4 and for N4 + VFP literals:
259/259 each, 5.15 M trials compared, 523.5 M hooks, zero differences (30.5 % of shaped trials
return, 25.4 % unshaped; `0046C204`, `003F96BC`, `003FC2F8`, `00300328`, `0041E968` were
only covered up to their early exits on the host). qemu-aarch64 (devkitA64 -O3), 16 hot cases ×
2k: 16/16, zero differences. Budget used, N4 / base: 0.92 overall, 0.17-0.75 in the branchy hot
functions, ~1.0 where every block is a loop header.

### Audio off the game thread (2026-10-17)
- The DSP HLE (mixing) stays on the game thread: each audio frame reads the DSP shared regions,
  writes status/aux/final_samples to guest memory and signals the guest, which runs right
  after and writes the next frame's configuration (including the reverb/echo aux buffers). It is a
  strictly sequential chain with the guest; moving it to another thread would parallelize nothing.
  Only the 2 × 64 KiB copies zeroed every frame were eliminated (persistent buffers).
- The host side (stretch, 32728→48000 resampling, SDL queue) runs on its own thread
  (core 1/2, priority 0x2B), woken on every game submission and every 4 ms.
- In normal play the stream edits nothing: only fine rate adjustment (±0.5%, inaudible) holds the queue
  at target (100 ms). Whole pitch periods are inserted only with the queue nearly empty (below
  ~37 ms) or during a measured sustained slowdown (game below 93% speed: tempo follows
  speed, up to 1.5×, without changing pitch); removed only near SDL's discard ceiling (2.6× target).
  If the game lags and the queue reaches the critical level, the last period is repeated (40 ms full, then
  80 ms fade) and the return is continuous, without the re-prime pause. One period (~12 ms) is always kept
  pending for this.
- 1st version (6c0012f) sounded grainy: the stretch credit was signed and an insertion overshooting
  the request turned into a removal right after (and vice versa), editing all the time (26 min on console:
  153 s inserted and 346 s removed). The high queue (min_queued=10396, target 4800) indicates the
  device drained below 48 kHz: SDL's audren backend has only 2 wave buffers and waits, in
  5 ms frames, for the just-queued buffer to start playing; with 512 frames (10.7 ms) only
  ~1 ms was left to queue the next one and the voice ran dry between buffers (grain). Simulation with a 5% slower
  drain reproduces the console numbers. Device buffer now 1024 frames
  (`config/audio_device_frames`, 256–4096; `512` restores the previous).
- `logs/perf.txt`, `audio:` line (per 150-frame window): `min_queued avg_queued device_hz`
  (real device drain; should be ~48000) `input_hz` (game delivery; ~32728 at 100%)
  `trim_pct game_speed`, and accumulated `inserted_ms removed_ms concealed_ms conceal_events starved
  pump_ms_*` (in ms of DSP audio).
- A/B: `config/audio_thread` = `0` (host mixing goes back to the game thread, stretch stays) and
  `config/audio_stretch` = `0`; both `0` = identical old path. Desktop: `TRIAEVUM_AUDIO_THREAD=1`,
  `TRIAEVUM_AUDIO_STRETCH=1`.

### Per-source interpolation in the DSP (2026-10-17)
- Where: `third_party/azahar_audio/audio_core/interpolate.cpp`, called by
  `hle/source.cpp` (`Source::GenerateFrame`), which resamples each voice (game rate) to 32728 Hz.
  The original follows Citra/Azahar: None = hold, Linear and "Polyphase" = linear.
- `config/audio_interpolation` (desktop: `TRIAEVUM_AUDIO_INTERPOLATION`): absent/`original` =
  old code, bit for bit; `cubic` = 4-point Catmull-Rom (no delay); `sinc` = polyphase sinc-Kaiser
  (β 8) Q15, 256 phases with linear blending between phases, 16 taps up to rate 1 and widened
  up to 32 taps with cutoff at 1/rate for sped-up voices (anti-aliasing). Fixed delay of 14
  voice input samples (0.43 ms at 32728 Hz). None stays hold in both modes.
- The stepping (positions, consumed samples, xn1/xn2, fposition, status, loops) is the same code as the
  original; only the sample value changes. The stream is continuous across chained buffers and loops
  (`State::history`, 32 samples, serialized into the savestate only when non-zero).
- Tests: `oot3d_native_audio_interpolation_tests` (`--bench` measures 24 voices). SNR sinc 79–94 dB
  vs 13–45 dB for linear; aliasing −81/−84 dB vs −4/0 dB. Estimated cost on Switch
  (llvm-mca A57 of the NEON loop): ~+0.3 ms per step with 24 voices always active, half sped up.

### Cheaper DSP mixing, bit-for-bit identical (2026-10-17)
- Mixing (`dsp_mix` in `perf.txt`) stays on the game thread; it got cheaper without changing any
  byte of what the guest sees or of the PCM (interpolation mode `original`). Where the time went (an
  OoT3D-like scene: 18 voices, sequenced music in ADPCM loops, PCM16 stream, effects, reverb on aux 0):
  ~1/3 ADPCM decoding (the whole buffer on every loop iteration, with allocation + zeroing), ~1/4
  linear interpolation, ~1/4 `MixInto` (3 mixes per voice, even with zero gain), the rest copies of the
  shared regions (4 × 32 KiB per frame), mixers and output.
- What changed:
  1. `DecodedSampleQueue` reuses storage (no `new`/zeroing/`free` per buffer) and
     remembers which ADPCM decode it holds: a loop that comes back with the same address, size,
     coefficients, initial predictor state and identical encoded bytes (`memcmp`) reuses the
     samples and final state, which are exactly what decoding would give. Host only, not in
     the savestate; encoded buffers > 64 KiB are not remembered. (Replaced on 05/11 by the
     decodes shared between sources, below.)
  2. ADPCM: 14-sample frame without the clamp on the feedback path (multiply-add + shift, ~5
     cycles/sample on A57 vs ~9); if any value leaves s16 the frame is redone by the original
     code. One 32-bit write per sample (both channels).
  3. None/Linear interpolation (`original`): the number of outputs whose index reads straight from the buffer is
     computed beforehand; the loop doesn't test a virtual index per output. On AArch64 Linear uses NEON on
     both channels (saturating subtraction = the clamp, exact 64-bit product, shift 24): ~6.6 vs
     ~14.6 cycles per output (llvm-mca A57). Absurd steps (rate > 65536) use the original loop.
  4. Mix with all 4 gains zero is skipped in `MixInto` and in the mixers (adding zero changes nothing).
  5. Output copied via `memcpy` (final_samples and host PCM); only the ungenerated tail of the
     source's frame is zeroed.
- Measured on host (i3-8130U, -O3 -ffast-math): 0.0506 → 0.0288 ms per DSP frame (−43%).
  Estimated on A57 at 1785 MHz (llvm-mca per loop × scene counts): ~0.6 → ~0.33 ms per step.
  The 4 × 32 KiB copies per frame remain (`Read`/`Write` need the same ranges for
  write-generation accounting) and become ~1/4 of the cost. (Removed on 05/11, below.)
- Proof: `oot3d_native_audio_dsp_mix_tests` runs 4 random titles × 3000 frames through the
  whole `ProcessFrame` (24 sources, all formats, loops, resets, filters, extreme gains and
  denormals, aux with guest effect, output formats, sample data rewritten during the loop,
  absurd rates, savestate every ~150 frames with msgpack in the digest) and compares the digest of both
  regions after each frame + PCM + savestates against the old code's: identical on x86-64 and on
  AArch64 with Switch flags under qemu (`run_audio_dsp_mix_tests_qemu.sh`, devkitA64 16.1).
  `oot3d_native_audio_interpolation_tests` (original digest) and the storage tests pass.
  Note: the `DspStatus` padding is copied from an uninitialized variable since the
  original (stack garbage); the test ignores those 28 bytes and the code was not changed there.

### DSP mixing in battles: in place, shared decodes, two outputs per step (05/11)
- Seen on the console (logs8, Forest Temple, two Wolfos): `dsp_mix` 0.45 → 1.3–1.6 ms per host
  frame. Part of that is the window measure: at ~33 fps a host frame holds ~6 DSP frames instead of
  ~3.4, so per DSP frame it went ~0.15 → ~0.25 ms, i.e. ~1.0 → ~1.7 ms per 30 Hz step.
- Where the AArch64 instructions went (qemu, Switch flags, `oot3d_native_audio_dsp_mix_tests`
  scenes, per DSP frame): linear interpolation 42–48%, the shared-region copies 15–31% (memmove,
  and on the console those 128 KiB also cost memory bandwidth), `MixInto` 17–19%, ADPCM decoding
  0–15% (sound effects and notes decoded again on every trigger).
- What changed (the guest sees the same bytes; same PCM):
  1. The shared regions are processed in the guest's bytes: `NativeDspMemoryAccess` is now
     `BeginUpdate`/`EndUpdate` (`NativeA32Memory::BeginHostUpdate`/`EndHostUpdate`), with the
     accounting of `ReadBytes` of both regions and `WriteBytes` of each one back, in the same order
     (deferred device writes resolved, watch counters, write generations, write observers).
     `EndHostUpdate` must keep `WriteBytes`' bookkeeping exactly (guard in `test_bug_guards.py`).
  2. `AdpcmDecodeCache` (`audio_core/adpcm_decode_cache.h`, one per `NativeA32DspHle`): a decode
     is shared by every source that dequeues the same address, length, coefficients and starting
     predictor state while the encoded bytes are identical (compared in full: the guest may
     rewrite them). The queue holds a reference, no copy. Least recently used decodes go beyond
     2 M samples (8 MiB); buffers over 128 KiB encoded are decoded but not kept. Host only, never
     in the savestate. It replaces the per-queue memo of 10/17.
  3. Linear (AArch64): two outputs per iteration (both x0/x1 pairs gathered with TRN, one
     fraction register per output): ~4.6 vs ~6.6 cycles per output (llvm-mca A57).
  - Tried and dropped: mixing the three intermediate mixes in one pass (llvm-mca: 6.1 vs 5.0
    cycles per sample with one mix, the common case).
- Measured, per DSP frame (base → now):
  - AArch64 instructions (qemu, 30 frames after 150): quiet (10 voices) 70.8k → 41.7k (−41%),
    music (18 voices) 116.3k → 81.6k (−30%), battle (24 voices, a note or effect every 3
    frames from 12 samples) 147.9k → 89.9k (−39%).
  - Host x86-64 (Ryzen 5 5600G, -O3 -ffast-math, no NEON paths): quiet 0.0245 → 0.0188 ms,
    music 0.040 → 0.031 ms, battle 0.0527 → 0.0417 ms.
  - Console expectation: ~−30–40% of `dsp_mix`, about −0.5 ms per 30 Hz step in the logs8
    battle (1.3–1.6 → ~0.9–1.1 ms per host frame at the same fps); the shared decodes count
    for as much as titles retrigger the same samples, the copies on every frame.
- Proof: the `run_audio_dsp_mix_tests_qemu.sh` digests (AArch64, Switch flags) are unchanged;
  the test now also checks the region access order. `oot3d_native_audio_storage_tests`
  compares an in-place update with read + write back (bytes, generations, watch counters,
  observers, deferred writes) and covers shared queues.

### Save states on deko3d (05/11)
- Seen on the console: every save state ended in "Save state failed: native PICA color capture
  failed: rendering backend does not capture native PICA color targets". A save writes the game's
  render targets into the saved copy of guest memory (`SaveState`, graphics-free states) and asks
  the backend for them with `CapturePicaColorTargets`; only Vulkan implemented it, deko3d kept the
  interface default, which refuses. The load side (`RestorePicaColorTargets`) had the same default.
- Now deko3d implements both with Vulkan's contract (`gfx_vulkan_pica_state.cpp`):
  - Capture (`gfx_deko3d_pica_draw.cpp`): at the savestate boundary (render thread drained), the
    open frame's commands are submitted and waited for, as is the present thread
    (`Device::WaitPresentIdle`). Every target, in `FindColor`'s key order, one at a time: the copy
    engine reads its drawn extent (colour RGBA8, depth/stencil Z24S8; the images are block-linear,
    the depth one compressed) into a CPU-visible staging block, which is copied once into cached
    memory and freed. The snapshot is at the guest framebuffer extent
    (`kPicaGuestExtentRenderScalePermille`): colour area-averaged (`ResamplePicaRgba8`), depth and
    stencil nearest (`ResamplePicaNearest`), namespace, addresses, formats as the target key.
    W-buffering and resolved scene effects stay false: deko3d has neither (Vulkan sets
    W-buffering again at the target's next draw).
  - Restore: requires the reset renderer (no target), validates like Vulkan (scales, extents,
    sizes, depth in [0, 1], unique identities) and creates each target at this renderer's scale
    (the top target widened by widescreen), with the colour bilinear and depth/stencil nearest
    from the snapshot. A legacy snapshot (saved at a renderer's scale) is resampled from its own
    extent; its guide images are not read (deko3d has none). The copy engine writes the images,
    then Zcull is invalidated (the creation clear told it depth 1 everywhere). A failure removes
    every target restored so far.
  - The Z24S8 word layout the copy engine gives is probed once per run (first save or load): a
    256×256 compressed target cleared to depth 0.25 / stencil 0x5A is read back, then a pattern is
    written and read back. `logs/deko3d.txt` says which layout came out (`savestate: Z24S8 words
    read as ...`); an unrecognised word or a write that does not round-trip fails the save with
    the words in the message, instead of storing swapped depth and stencil.
  - The pure parts (word layout, snapshot fields, resampling, validation, restore pixels) are in
    `gfx_deko3d_pica_snapshot.h`, tested by `oot3d_deko3d_backend_tests` through SaveState's
    encode into guest memory and LoadState's decode.
- Memory: only the guest-extent snapshots accumulate (1.7 MiB for a 480×400 target); one
  target's staging and full-size copy (a few MiB at 2–3× scale) live at a time and are freed
  before the next. The frame path is unchanged: nothing runs without a save or a load request.
- The native namespace replay stays skipped on deko3d (`PicaNativeNamespaceObservable` false):
  a state keeps what that namespace holds; the presented scene (visual namespace) is never in a
  state, on any backend, and the first frame after a load draws it again.
- Using it: L3+R3 → Game → Save states. "Save state" / "Save state + settings" save, "Load last
  state" / "Load last state + settings" load (the folder is at the top of the tab; states listed
  below can be picked). The result shows as a notice.


### PICA planning off the game thread (2026-10-17)
- The plan for each draw (shaders, uniforms, bindings, texture hashes; `pica_plan`, ~2.5 ms per
  step) was built on the game thread while draining the queue. Now the game thread puts only a
  *placeholder* into the accumulator (id, decoded state, copy producers) and the plan is built from
  the same immutable snapshot of the submission (vertex/index/texture bytes already copied at
  submission time) by a plan worker (priority 0x2E, cores 1/2) or, at the latest, by the render
  command that executes the frame / by the dependency flush (`Run`, guest stopped). Fills and display
  transfers are still captured immediately; execution order does not change.
- A/B on SD: `config/serial_pica` reverts to the old path; `config/pica_plan_render_thread` builds the
  plans on the render thread without the worker. Only applies with the render thread enabled (no
  `config/serial_presentation`). Semantic trace and extended diagnostics use the serial path.
- `perf.txt` gained `pica_plan_deferred`, `plan_worker`, `plan_worker_ms`, `plan_late_ms`
  (built by the consumer because the worker had not got there yet), `plan_late_draws` and
  `plan_serial_ms` (ms per host frame).
- Desktop: `TRIAEVUM_DEFERRED_PICA_PLAN=1` (worker) or `=render`. Test: `oot3d_native_pica_deferred_plan_tests`.
- Fix (the first version degraded with play time on the console: worker 3.9 → 89 ms per frame
  in 3 min, 30 → 9 FPS): after building each plan the worker did `submission = {}`, and a default
  PICA packet allocates and zeroes four 16 KiB shader areas (64 KiB per draw); in addition each
  pass allocated submission and plan vectors of several MB. That was ~118 KiB of extra heap per
  draw (152 KiB vs 34 KiB on the serial path), in large blocks freed by other threads:
  memory bandwidth and newlib heap fragmentation, which weighed on all threads. Now the
  batches are recycled (vectors keep their capacity, the drained vector comes back by swap) and only
  the submission's resources are freed: heap traffic equals the serial path. `perf.txt` shows
  `plan_batches_live/queued/allocated` (should stay small and constant). Long-running test:
  `oot3d_native_pica_deferred_plan_soak_tests` (2400 frames × 160 draws, in all three modes).
- Pinned cores (`PlaceSwitchThread`, `oot3d_switch_threads.h`; only applies if the process mask
  allows): render thread on core 2; PICA plan worker and audio thread on core 1. Previously the
  creation order put the render thread and the worker on the same core, with the other nearly idle.

### Thread scheduling (2026-10-17)
Horizon rules (confirmed by StevensND/nfsmw-nx): only priority 0x3B time-slices; at
any other, a busy thread blocks those of equal/lower priority on the same core, even with
other cores idle; a single-core mask never migrates.

| Thread | Before (core, prio) | Now `fixed` (default) | `float` | Wait |
|---|---|---|---|---|
| Game (main: guest CPU, DSP HLE, submission) | 0, 0x2C | 0, 0x2C | 0, 0x2C | condvar (frames in flight, Drain) |
| Render thread (`NativeRenderCommandStream`) | 2, 0x2D | 2, 0x2D | 1\|2 (ideal 2), 0x2D | condvar; pacer: sleep + spin 500 us → sleep only |
| PICA plan worker | 1, 0x2E | 1, 0x2E | 1\|2 (ideal 1), 0x2E | condvar; build mutex |
| Host audio (`HostAudioStream`) | 1, 0x2B | 1, 0x2B | 1, 0x2B | condvar with 4 ms timeout |
| SDL audio (audren, TIME_CRITICAL) | creation core (1 or 2), 0x2B | 1, 0x2B | 1, 0x2B | audren (blocking) |
| spdlog (async writer) | 1 or 2, **0x2C** | 1\|2, 0x3B; full queue drops the oldest | same | condvar |
| Mesa: disk shader cache queue (util_queue) | 1 or 2, **0x2C** | 1\|2, 0x3B | same | condvar |
| ResourceManager (BS::thread_pool), room shadows, texture pack, inner sun prebuild | 1 or 2, **0x2C** | 1\|2, 0x3B | same | condvar |
| SDL joystick/events | — (no thread on Switch: polling on the game thread) | — | — | — |

Without glthread, Mesa compiles shaders on the render thread (no compile thread of its own).
Previously every service pthread was born at the game's priority (0x2C) and preempted the render thread
(0x2D) and the worker (0x2E) whenever it had work (log writing, Mesa cache compaction,
loads).

- **`config/thread_layout`** (first word; absent = `fixed`): `fixed`, `float` (render thread
  and worker with mask 1|2 — nfsmw-nx saw the worst case get worse with the render thread pinned) or
  `legacy` (exact previous behavior, including the 500 us spin). Option `pacer_spin_us=N`
  (0–4000) after the mode, e.g. `float pacer_spin_us=200`.
- **Busy waiting**: the pacer no longer spins before the deadline (`svcSleepThread` wakes on time); the
  `NativeRenderCommandStream` only signals the condvar when someone is waiting (each signal is a
  kernel call); the plan worker checks the stop request via an atomic, with no lock per draw.
- **Per-draw atomics** (A57 without LSE): placeholder counter per batch (summed in `Publish`),
  worker counters per batch; resolves on the render thread take the build mutex once per
  run of up to 32 draws from the same batch (the run ends right after a draw built
  there, so the worker does not wait).
- **`perf.txt`**: `plan_lock_wait_render_ms/_worker_ms` (build mutex contention),
  `plan_resolve_locks`, `plan_worker_idle_ms`; `sync: guest_wait_frames_ms` (game waiting on the render
  thread), `guest_wait_drain_ms`, `render_idle_ms` (render thread waiting on the game),
  `signals_skipped`, `pacer_spin_ms`, `pacer_oversleep_ms/_max_ms`; `threads: layout=… <role>_cpu=%
  @c0:c1:c2` (CPU of each role via `svcGetInfo(ThreadTickCount)` and where the render thread/worker
  were seen running).
- **How to measure (A/B)**: same scene and same save, 2–3 min per mode, writing `config/thread_layout`
  with `fixed`, `float` and `legacy`; compare `fps`, worst frame, `guest_wait_frames_ms` (drops = render
  thread less behind), `pacer_oversleep_max_ms` (if above ~0.5 ms, try `pacer_spin_us=200`)
  and, in `float`, how often `render@…` appears on core 1.

### Guest threads: time per thread and the requested core (06/11)
All guest threads run cooperatively on the game thread (`NativeA32Process::Run`, core 0), unless
`config/second_core` moves the processor-1 threads to their own host thread (next section). To
see whether work (the game's sound engine, for instance) has its own guest thread and could move
off the game thread, two things are always on:
- **Game log**, one line per guest `svcCreateThread`, at warning level (the release logger drops
  info): `guest_thread: id=<n> entry=0x… prio=0x… processor=<r4, signed> stack_top=0x…`.
  `processor` is what the game asked the 3DS kernel for: -2 = the process default (the core the
  main thread uses), -1 = any core, 0/1 = that core. A thread that asked for core 1 ran beside the
  main thread on the 3DS.
- **`perf.txt`**, its own line per window after the main one:
  `guest_threads: host_frames=<n> run_ms=<x> switches=<y> <id>:<entry>:<prio>:<proc>=<ms> …`.
  Times are host ms per host frame (same unit as `guest=`), only threads that ran in the window;
  id 0 is the main thread (`proc=-2`), `?` = a thread a save-state restore brought in, `other=` =
  ids ≥ 31. `run_ms` = all time inside `Run()` and equals the sum of the threads; `switches` =
  guest thread switches per host frame.
- **What a thread's time includes**: its recompiled code, the host services its SVCs run inline
  (IPC, GSP/DSP commands, waits that return at once) and the scheduler. Work outside `Run()` (DSP
  mixing `dsp_mix`, PICA submission/plan, presentation) is not in any thread.
- **Cost**: one system-counter read (`cntpct_el0`) at `Run()` entry, one per thread switch and one
  at exit, into a fixed array (no allocation); the line is built once per window. It replaced
  `thr_<entry>_us/_n` (`config/gpu_timing`/`config/thread_timing`), which read `steady_clock` twice
  per dispatch and twice per SVC. Test: `oot3d_native_a32_process_tests` (two threads switching:
  totals equal the time inside `Run()`; the line and log formats).

### Second guest core: `config/second_core` (06/11, off by default)
The game creates 7 threads; thread 6 (prio 0x18, the sound engine: reverb 0x4A0338, delay
0x4A022C) asks for **processor 1**, the 3DS's second core, and took 3.4–4.5 ms per 60 Hz host
frame (7–9 ms per 30 Hz step, ~25% of guest time) cooperatively on core 0. With the file
`config/second_core` (desktop: `TRIAEVUM_SECOND_CORE=1`) every thread that asks for processor 1
runs on its own host thread, pinned to Switch core 1, concurrently with the cooperative
scheduler. Absent = the previous single-thread code paths exactly (nothing below takes a lock).
- **Kernel lock** (`oot3d_native_a32_second_core.h`): one recursive lock for the guest kernel and
  the host emulation — SVCs and scheduling of both cores, thread records, waits, handles, the host
  services, the DSP HLE, savestates and every out-of-line `NativeA32Memory` path (slow paths, byte
  and pointer APIs, page table, deferred writes, observers). The game thread holds it for its
  host work and releases it around guest code (`Run`'s dispatch), while blocked on the render
  stream, and around the frame loop's host work that touches no kernel, thread or host-service
  state (`HostWaitRelease`, frame-loop level only): the host frame start after the menus'
  `StartDraw` (overlay, input polling, savestate requests, settings schedule, renderer frame
  begin) and the UI submission plus presentation hand-off; their guest memory reads take the
  lock themselves. The PICA submission is not released: its draw loop signals GSP interrupts
  through the host services between draws, and `PresentVisualFrame` reads the GSP framebuffer
  state. The second core (`NativeA32Process::RunSecondCore`) takes it for its SVCs, scheduling
  and DSP frames and sleeps on its condition variable while it has nothing to do;
  `ResumeThread` (signals, arbitration, timers, DSP/GSP interrupts from either side) wakes it.
- **Guest memory** is shared; plain loads and stores stay plain (inline header paths unchanged).
- **Exclusive monitor** (`memory.cpp`): with the switch on, LDREX marks the core's 8-byte granule
  and returns the value as the token; STREX succeeds only while the mark survives (another core's
  exclusive store clears it) and a host compare-and-swap still finds the value (dynarmic's
  ExclusiveMonitor). Pages without a fast entry take the same steps through the checked paths.
  A context switch on a core clears its reservation. `ArbitrateAddress` reads (and for
  DecrementAndWaitIfLessThan decrements) the word with an exclusive pair. `WriteGeneration` and
  `RangeWriteGeneration` take store cards with an atomic exchange.
- **Barriers**: the 3DS's ARMv6K code uses the CP15 DMB/DSB, which the generator lowers to a
  seq_cst fence; ARMv7 `dmb/dsb/isb` encodings are no-ops (the game cannot contain them). Every
  STREX/LDREX/SWP is a seq_cst host atomic and every SVC crosses the kernel mutex
  (acquire/release), so the orderings the game builds on (barrier, exclusive pair, kernel object)
  hold on the host.
- **World stop**: page-table rebuilds (`MapRegion`, TLS page of a 9th thread, assignments) and
  savestates wait until the other core is at a dispatch boundary (it then holds no page pointer)
  and outside an SVC; one core owns a stop at a time.
- **DSP** (since 06/11 b; logs13sc: core 0 waited 6-7 ms per frame in the Forest Temple's rooms
  for the sound thread to park before each frame, and the time-stretch fill and conceals went
  up): with the host audio stream (the console's default) the **second core delivers the DSP
  frames itself**, as its idle work (`NativeA32Process::SetSecondCoreIdleWork`,
  `DeliverDspAudioFrameOnSecondCore`): one frame each time it has nothing else ready — the
  sound thread back in its wait, no thread above the main thread's priority ready or running on
  core 0, a frame pending — so the in-place HLE mix never meets the sound thread and each
  frame's interrupt is consumed before the next (a frame waits, never drops). It mixes, signals
  the DSP interrupt, updates the DSP statistics and submits to the host audio stream with the
  kernel lock held throughout with `config/kernel_retake` `0`; by default the mix and the submit
  run with it released (section "Kernel-lock retake: the DSP mix without the lock" below); a
  mix error becomes the game thread's next `Run()` fault. The game thread only adds
  the refresh's frames and notifies (no pump, no flush, no wait: `dsp_wait_ms` 0); a core-0
  thread above the main thread's priority that waits or exits notifies too. The frames go out as
  soon as they are pending, where the switch-off path delivers them at the same point (or, with
  `config/audio_deferred`, after the presentation). Without the host audio stream (SDL player
  and its resampler on the game thread) the previous pump stays: frames delivered between the
  game thread's `Run()` calls once the second core is idle, the rest at the deferred points
  after a bounded (50 ms) wait (`dsp_late` counts the timeouts).
- **Per thread**: each host thread builds its own `Oot3dWholeAotContext`; the compiled-function
  and whole-AOT stats are `thread_local` (the game thread's are reported). The second core runs
  with no block-entry hook, product mod or native-function callback: the projection policy, the
  guest profiler, TopScreen routing and `--profile-a32-runtime` stay on core 0 (the guest profile
  no longer includes thread 6). Faults on the second core are returned by the next `Run()`.
- **Placement** (`oot3d_switch_thread_layout.h`, role `guest_core1`): core 1 at **0x2D**, below
  host and SDL audio (0x2B), above the PICA plan worker (0x2E: it was preempting the sound thread,
  whose wall time on core 1 was 8.0-8.4 ms per frame for ~4.2 ms of CPU time, while the plan
  worker idles 26-31 ms per frame), at render's priority (on core 2), above the time-sliced
  service threads (0x3B). Game 0/0x2C, render 2/0x2D, plan 1/0x2E, audio 1/0x2B unchanged.
- **Savestates** made with the switch on carry `processor_id` per thread (others unchanged); a
  thread saved inside an SVC restarts it.
- **perf.txt**: `guest_threads:` charges thread 6's host-thread time (guest code + its SVCs) to
  its id and adds `core1_ms=` (all second-core time) and `core1_lock_ms=` (its waits for the
  kernel lock); `run_ms` stays the game thread's time inside `Run()`. Own line
  `second_core: dsp_pumped= dsp_flushed= dsp_late= dsp_wait_ms= dsp_core1= dsp_core1_ms=
  core1_lock_wait_ms= core1_preempted_ms= core0_saved_ms=` per host frame: `dsp_core1` the
  frames the second core delivered and their ms; `core1_lock_wait_ms` every wait of its host
  thread for the kernel lock (after dispatches, in SVCs and memory paths); `core1_preempted_ms`
  its busy wall time minus those waits minus its thread CPU time (`svcGetInfo`
  `InfoType_ThreadTickCount`, sampled each time it goes to sleep; `CLOCK_THREAD_CPUTIME_ID` on the
  host; `na` where unknown or in the first window): time other threads of core 1 took from it;
  `core0_saved_ms` its CPU time minus `dsp_wait_ms`, the work taken off core 0.
- **One kernel per process** (split screen B1, 11/29): the lock, its condition, the world-stop
  state, the in-guest/in-kernel counts, `QuietWakes` and the lock counters are a
  `SecondCore::Kernel` owned by each guest image (`NativeA32Memory::Kernel()`,
  `NativeA32Process::Kernel()`), not process-wide globals. Each kernel keeps its owner and depth,
  so a thread may hold two instances' locks; `HostWaitRelease` releases the one the thread took
  first (`tHeldKernel`); `tProcessor` (host core index) stays per thread. A split-screen second
  instance then never waits for the game's lock or world stops, and the probe runs with
  `config/second_core` on (it was refused). The kernel sits in `oot3d_native_a32_memory.h`: one
  full shard rebuild, no generator or cache change. Test: `TestTwoKernels` (two processes, each
  with its second core, on their own game threads; instance 2 runs to the end while instance 1
  holds a world stop).
- **Not made safe** (inline header paths, no shard rebuild): a page-pointer flip on core 0
  (`ObserveWrites`, `DeferWrites`) can meet a second-core store through the old pointer; store
  marks from both cores share the `mWritten` byte (plain stores, cache-line traffic); the guest
  override call counters are not atomic (diagnostics only). (`config/indirect_profile` records
  safely from both cores since the generator round of 11/08.)
- **Tests**: `oot3d_native_a32_second_core_tests` (monitor rules and two host threads, guest
  LDREX/STREX counter, event ping-pong, arbitration, sleep timeout, fault, savestate, scheduler
  exclusion, switch absent; DSP frames on the second core: never with the sound thread running,
  each consumed (none merged), the game thread running guest code meanwhile; cadence: with a slow
  main thread and host work in each refresh, what each frame waits for besides the sound thread's
  own work (delay after its refresh minus that work) stays within 5 ms of the switch-off
  schedule's (measured 0.2-0.7 ms; a frame held behind the main thread or the host work would
  wait 30 ms or more); switch absent the idle work never runs; an idle-work error reaches `Run()`;
  the `second_core:` line); `--stress` for the long runs. TSan: configure a host tree with
  `-DCMAKE_CXX_FLAGS='-fsanitize=thread -O1' -DCMAKE_C_FLAGS=… -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread`
  and run the target with `--stress` under `setarch "$(uname -m)" -R` (TSan rejects the
  high-entropy ASLR mappings; in a container that needs `--security-opt seccomp=unconfined`).

### Guest kernel: time per thread split, quiet wakes, cheaper SVCs (`config/kernel_wake`, `config/kernel_svc`, 11/07)
The test.10 guest profile (`logs18b`) charged 11–27 µs to each SVC stub (ArbitrateAddress
`0x0030E280` 19.5 µs, WaitSynchronizationN 27 µs, SleepThread `0x004221C8` 11.7 µs, LightEvent's
inline ArbitrateAddress `0x0030B384` 11.5 µs), several times what the host services do, and with
the second core on `core1_lock_ms` was ~5 ms per host frame.
- **Cause** (second core on): every guest exit of the game thread (`LeaveGuest`: each SVC, block
  limit and fallback) and every `ResumeThread` notified the kernel condition, on which the idle
  second core sleeps most of the frame. It woke, queued for the kernel lock the game thread holds
  through the SVC, got it when the game thread released it to re-enter guest code (Horizon
  mutexes hand ownership to the waiter), so the game thread's next exit waited for core 1 to be
  scheduled, re-test its predicate and sleep again. Host test (`TestQuietWakes`, Debug, 4 runs):
  218–348 such wakes per 2000 game-thread SVCs and 9.5–18.4 µs per SVC round trip off, 0 wakes
  and 3.9–4.9 µs on.
- **`config/kernel_wake`** (absent = on, `0` = the previous path; desktop
  `TRIAEVUM_KERNEL_WAKE=1` or `TRIAEVUM_KERNEL_FAST=1`; only matters with `config/second_core`):
  a core's guest exit and the end of a second-core SVC notify only while a `WorldStop` waits
  (`gStopWaiters`; only its predicates read `gInGuest`/`gInKernel`), and the game thread readying
  one of its own threads does not notify (no waiter's predicate becomes true by it: the second
  core's idle work only waits longer). Everything else still notifies: a second-core thread
  readied, DSP frames queued, a core-0 thread above the main thread parking, stop requests,
  faults. Notifications only make a host thread re-test its predicate, so the guest sees the same
  scheduling and results. `perf.txt` `second_core:` gains `core1_wakes=` and
  `core1_empty_wakes=` (wakes of its idle wait per host frame, and those that found nothing).
- **`config/kernel_svc`** (absent = on): ArbitrateAddress and SleepThread no longer build their
  SVC event's name per call (4–6 allocations): the event keeps its numbers and the history writes
  the same text when read (`NativeA32CtrSvcEventName`, also in the unserved-request fault);
  `LookupHandle` goes through an 8-entry cache valid only while the handle table is unchanged
  (every create/close moves its version on), so it returns the scan's first match. Always:
  WaitSynchronizationN builds its name in place and keeps its handles on the stack.
- **`perf.txt` `guest_kernel:`** (always, after `guest_threads:`), per host frame:
  `svc_calls= svc_ms= lock_ms=` (the game thread's SVCs and kernel-lock retakes), then for each
  thread that ran `<id>:guest=,svc=,lock=,sched=,calls=` (ms in its guest code, in its SVCs' host
  services, retaking the kernel lock after guest code, the scheduler's rest; on the second core
  `svc` is the whole exit and `lock` lies outside its `guest_threads` time), then
  `top=<imm>:<calls>x<us per call>us,…` (the game thread's six costliest SVCs). Cost: two or
  three `cntpct_el0` reads per dispatch and two per SVC.
- **Guest thread 4 stays on the game thread.** It is most likely nngx's GSP interrupt receiver
  (`ReceiverThreadFunc` 0x00401C00: its stack top 0x005B6108 is the thread setup's
  `object + 0x1078` for the nngx object next to 0x005B50B0; it waits on the interrupt event,
  clears it, drains the queue with LDREX/STREX and runs the registered callbacks under a
  recursive lock, then signals waiters with ArbitrateAddress). Moving it to core 1 was not done:
  - it asked for processor -2, the process's own core: on the 3DS it never runs beside the main
    thread, it preempts it. Run concurrently, every piece of game state its callbacks share with
    the main thread could interleave in ways the game never met; the result would depend on host
    timing and could not be shown identical (thread 6 asked for processor 1 and was written for
    that);
  - the second core runs without block-entry hooks, product mod and native-function callbacks
    (projection policy, TopScreen routing, PICA composition hooks, guest profile); renderer code
    reached through its callbacks would skip them;
  - its work is SVC-dense (wait, clear, signal per interrupt, GSP requests from callbacks) and on
    the main thread's critical path (the main thread waits for its signals), while core 0 holds
    the kernel lock for all its host work: core 1 already waits ~5 ms per frame for it.
  The `guest_kernel:` line shows its guest/SVC split on the console.
- **Tests**: `oot3d_native_a32_second_core_tests` runs every two-core test with
  `kernel_wake` off and on (same guest results) plus `TestQuietWakes` (2000 game-thread SVCs: 0
  idle wakes of the second core with it on); `oot3d_native_a32_ctr_host_tests` runs every test
  with `kernel_svc` off and on, and `TestFastSvcEquivalence` drives the same random sequence
  (ArbitrateAddress of every type and invalid ones, sleeps, WaitSynchronizationN, events, handles
  closed and created between lookups) through both and compares results, registers, guest state,
  kernel state and the SVC history after every call; `oot3d_native_a32_process_tests` checks the
  split and the `guest_kernel:` line.

### Guest profile written off the game thread (`config/guest_profile`, 11/07)
`logs18b`: every 900 host frames the guest profile's report (walk of ~1 M code slots, sort,
formatting, SD write) ran on the game thread right after the `FrameEnd` mark: 0.41–0.47 s
frames, and one of 3.36 s that tripped the hang watchdog (`hang.txt`, `progress=6301` = the
7th dump). Now:
- At a dump the game thread swaps its counters with the writer's zeroed set (two vector swaps),
  copies the frame-level totals and formats the override counters' appendix, then hands over.
  The **writer thread** (a pthread, so a service thread at 0x3B on cores 1–2) folds the counters
  into its totals (`window=0`; with `window=1` it reports them alone), zeroes them for the next
  swap, sorts and writes the same report as before.
- While the writer is still on the previous report (a slow SD write) the dump waits for a later
  frame instead of blocking (`try_lock`); the session's end writes the last counters.
- The function map is read once at `Start` (boot), shared read-only by the writer and the spike
  profile. Memory: one more counter set (12 MB) while the profile is on.
- Test: `oot3d_native_guest_profile_tests` (cumulative and window reports, the appendix, the last
  report at the end; a report stuck on a FIFO nobody reads: the next dump returns at once and
  goes out later).

### fastmem window, phase 1: `config/fastmem_window` (11/06; on by default since phase 2)
Phase 1 of fastmem (one load or store into a flat window instead of the page-table walk; ~11
AArch64 instructions and three chained loads per guest load today). Phase 1 only lays the window
down, **with no shard-visible change** (`oot3d_native_a32_memory.h`, the whole-AOT runtime header,
generated headers, `upstream/` and the generator untouched: the 256 shards and the PGO profile
stay valid) and **no speed gain expected**: the inline paths still walk the page table.
- **Window** (`oot3d_switch_guest_window.{h,cpp}`): `virtmemFindAslr` + `virtmemAddReservation` of
  4 GiB + 2 MiB, base rounded up to 2 MiB. Every region of the process's image (text, read-only
  data, data+bss, heap and linear commits, primary stack, GSP/HID shared memory, VRAM, DSP RAM,
  config memory, shared page, TLS pages) lives at `base + guest address`, backed by 2 MiB slabs
  mapped on demand and never unmapped: `memalign(2 MiB)` heap lent with
  `svcMapProcessCodeMemory` straight to the window address, then `svcSetProcessMemoryPermission`
  RW; if the kernel refuses, the shadow route of libnx's `JitType_CodeMemory`
  (`svcMapProcessCodeMemory` to a code-region shadow, `svcMapProcessMemory` of it RW at the
  window address). The first slab's route sticks (`route=` in the log line). Lent heap cannot go
  back to hbloader, so the first slab sets `__nx_applet_exit_mode = 1` (as the code pages do).
- **`Region::Bytes` stays a `std::vector`**: `GuestWindow::Reserve` arms one placement (thread,
  size, address) and calls `reserve(size)`; the newlib wrappers in `oot3d_switch_guard_alloc.cpp`
  (`_malloc_r`/`_memalign_r`) hand the armed window address to exactly that allocation, and
  `_free_r`/`_realloc_r`/`_malloc_usable_size_r` recognise window buffers (the slab stays, the
  placement ends). A placement never overlaps a live one: an image holding window buffers
  (moved out of the owner) makes the owner's new region an ordinary heap buffer (`conflicts=`).
- **Owner**: the newest `NativeA32Process` claims its image; a bare `NativeA32Memory` (tests)
  claims the window with its first region while no buffer lives there. Copies of the owner
  (savestate snapshots, `CreatePrimaryThread`'s staged image) are ordinary heap images.
  **Re-homing**: the owner's copy assignment copies straight into the window, its move
  assignment (from `CreatePrimaryThread`, `RestoreState`, the process savestate restore) copies
  every buffer that arrived from elsewhere to `base + address` and rebuilds the page table. All
  of it and every new slab happen under the second core's world stop (`MapRegion`, the
  assignments), so two host threads stay safe.
- **Flat tables** (phase 1 only; phase 2 replaced them with per-image tables in
  `NativeA32Memory`, next section): page flags derived from the typed page entries at every
  rebuild and pointer flip, and cards set wherever `memory.cpp` set a group card, under the
  invariant "flat dirty implies group dirty". The file's text `verify` re-derives the flag table
  after every change and at each savestate capture (`verify checks= mismatches=` in the log line).
- **Switches**: `config/fastmem_window` (desktop/host: `TRIAEVUM_FASTMEM_WINDOW=1|verify`, honoured
  only where the allocator hook is linked). In phase 1 the file turned it on; since phase 2 the
  window is on by default on Switch and the file's text `off` (or `0`) turns it off. Off = no
  reservation, no hook fires, every region allocated exactly as before. No process handle
  (emulators), no 4 GiB of address space, or any refused slab mapping: off (or no new placement
  from then on), and the reason is logged.
- **Log line** (game log, warning level, once the image is mounted):
  `fastmem_window: on base=0x… regions=N mapped_kb=… slabs=… region_kb=… route=direct|shadow
  access=window` or `fastmem_window: off (reason) access=slow` (`access=` since phase 2: whether
  the game's image takes the inline window paths).
- **Memory**: the regions move into the slabs (no second copy); the overhead is the 2 MiB rounding
  of each slab group (~8–12 MiB with the game's layout: code/data 3 slabs, heap and linear commits,
  1 slab for a 16 KiB stack, the shared memory, VRAM, the DSP/config/TLS slab) plus the two 1 MiB
  tables; the 4 GiB reservation is address space only. Transient copies (savestate, primary
  thread staging) are as before.
- **Tests**: `oot3d_switch_guest_window_tests` (host backend: `mmap` reservation, `MAP_FIXED` slabs,
  operator new/delete hook in `oot3d_switch_guest_window_host_alloc.cpp`): the game's layout at
  `base + address` (15 slabs), re-homing after copy, move and `RestoreState`, conflicts with a
  moved-out image, a refused slab (today's allocation, reason in the line), the flat tables
  through observe/defer/watch/trace/cards with 0 mismatches, the process (staging, a ninth
  thread's TLS page, savestate restore), two host threads counting with LDREX/STREX while the
  game thread maps new slabs and restores a savestate after every run (no update lost),
  switch absent; `--stress` for the long two-core run. The memory, process, CTR host, second-core,
  savestate, FS and PICA submission tests link the host hook and pass with
  `TRIAEVUM_FASTMEM_WINDOW` unset, `1` and `verify` (each prints `fastmem_window at exit:
  placed=…`); the second-core and window tests also under TSan `--stress` with the window on.
- **Console proof**: `fastmem_window: on …` in the log; a save state and its load (no fault, same
  game); `config/second_core` on and off; `verify` once (mismatches=0).

### fastmem window, phase 2: the inline paths access the window (11/06, ABI 5)
Phase 2 changes the shard-visible memory header (`oot3d_native_a32_memory.h`,
`WriteObservationAbiVersion` 5): **every one of the 256 shards and every runtime object that
includes the header must be rebuilt** (no regeneration). **Without the window every typed guest
access takes the slow path**, so on Switch the window is now on by default: no file, or any text
but `off`/`0`, turns it on; `verify` adds the flag-table checks.
- **Inline load/store** (`ReadFast`/`WriteFast`/`ReadWordsFast`/`WriteWordsFast`): one flag byte
  per 4 KiB guest page in a flat table of the image (`GuestPageFlag`, own alias set like
  `GuestCard`; `kGuestPageLoadFast`, `kGuestPageStoreFast`), the page-crossing test of 2/4/8-byte
  accesses, then the access itself at `mWindowBase + address`. No page-table walk. A flag allows an
  access only when the page entry's own pointer is the page's window address
  (`DerivePageFlags`), so every page the page table traps (unmapped, read-only for stores,
  observed, deferred, watched, traced) traps inline too and reaches the unchanged slow body
  (`ReadFastSlow`/`WriteFastSlow`: page table, then the checked path). An image that is not in
  the window (file says `off`, emulator, refused mapping, savestate snapshots and other copies)
  points at `sNoFastPages`, a shared table of zeros: everything traps.
- **AArch64 per access** (shard 064, devkitA64 -O3, Cortex-A57 tuning), word load:
  phase 1 `and, cmp, b.hi, mov #80, lsr #20, add, ldr group, cbz, ubfx, add, ldr entry, cbz,
  ldr value` (13, three chained loads); phase 2 `and, cmp, b.hi, ldr flags, lsr #12, ldrb flag,
  tbz #0, ldr base, ldr value` (9; the value hangs on two loads, the flag on a predicted branch).
  Word store: phase 1 the same walk to `Write` + `str` + `strb` card + `strb` written mark (15);
  phase 2 `and, cmp, b.hi, ldr flags, lsr, ldrb flag, tbz #1, ldp base+cards, str value, ldrb
  card, cmp #3, b.ne` (12; the card store is out of line). Byte accesses drop the crossing test.
- **Cards** (`GuestCardState`, two bits): one flat byte per page and image (1 MiB, allocated
  with the first region). Bit 0 is taken by `RangeWriteGeneration` (the page's certificate), bit 1
  by `WriteGeneration` (the architectural generation), each with an atomic and-fetch, so a racing
  store's mark survives. A store makes the card `Dirty` only when it is not already: after the
  first store of a page the card line is only read (shared by the two cores, no bouncing).
  `mWritten`, the memory-wide written byte every store wrote, is gone; `WriteGeneration()` scans
  the cards of the mapped pages instead (8 bytes at a time; savestates and copies only).
- **Exclusives**: LDREX/STREX/SWP always use the global exclusive monitor
  (`oot3d_native_a32_second_core.h`), with the second core on or off: the token is the loaded
  value, STREX a compare-and-swap on the guest word. A guest context switch drops the reservation
  (`ClearExclusive`), every savestate restore resets the monitor. The difference from the
  single-core path of phase 1: a plain store between LDREX and STREX that leaves the word's value
  unchanged no longer fails the STREX (as with the second core since it exists); a write anywhere
  else no longer fails it either.
- **Window off = slow path.** With the file saying `off`, on PC builds (the allocator hook is
  linked only into the host tests) and on emulators, every typed access calls `ReadFastSlow`/
  `WriteFastSlow` (a call, the page-table walk, then the access). See the measurements below.
- **Measurements.** Shard 064 (same flags): 82,526 → 83,175 AArch64 instructions (+0.8%, cold
  code: 1,327 → 1,500 slow-path calls and the out-of-line card stores of its 618 store sites; the
  hot path of each access is shorter); `ldr*` 16,389 → 18,797 (flag byte, base and card loads),
  `str*` 9,434 → 9,159 (no written mark), `ldp` 332 → 803 (base and cards in one pair). Host
  micro-benchmark of the real `NativeA32Memory` (x86, -O3, median of 3; phase 1 / phase 2 window
  on / phase 2 window off):
  64 word stores 117.7 / 61.3 / 259.7 ns, 64 independent word loads 84.4 / 36.3 / 328.2 ns, 64
  dependent loads on new pages 378 / 152 / 561 ns, `VPUSH {d8-d15}` word by word 39.1 / 28.2 /
  69.6 ns, as one span 8.1 / 6.0 / 80.2 ns, `VPOP` word by word 33.7 / 24.5 / 90.0 ns, as one
  span 7.1 / 6.2 / 87.9 ns. With the window on, guest loads and stores cost about half of
  phase 1; off, two to twelve times phase 1 (spans never take the inline path off).
  **Expected on the console** (an estimate, not measured): the page-walk sequences are ~19% of
  shard 064's instructions; if they are 15–20% of guest time in heavy rooms, halving them saves
  ~7–10%, about 2–3 ms of the 25–30 ms of guest logic per 30 Hz step. With the window off the
  same arithmetic costs +20–50% of guest time, hence on by default.
- **Log line**: `fastmem_window: … access=window` (the game's image takes the inline window
  paths) or `access=slow`.
- **Exactness**: `memory_lean_diff/run_store_sequence_diff.sh` (the generated-code store
  sequences against phase 1 e4280d76, whose exclusives run with its second core active; host and
  `TARGET=switch` under qemu-aarch64 with `qemu_mman.cpp`, `WINDOW=1` and `0`),
  `run_memory_lean_diff.sh` (2,000,000 random operations, window on and off) and
  `run_guest_override_equivalence.py` (the translated side in the window); the memory, process,
  CTR host, second-core, savestate, FS, PICA submission and window tests with
  `TRIAEVUM_FASTMEM_WINDOW` unset, `1` and `verify`; the second-core and window tests under TSan
  `--stress`, window off and on.
- **Rebuild**: the 256 `oot3d_whole_aot_shard_*.o` and the 61 other objects that include the
  header (among them `oot3d_whole_aot_generated.o`, the guest overrides, the process and memory,
  the CTR host services, savestate, the window/setup objects, PICA submission and transfer, the
  typed bridges and the top-screen UI), plus `oot3d_switch_guest_window.o` (its source changed);
  a PGO build needs a new collection (the inline paths of every function changed).
- **Console proof**: rooms 0, 2 and 8 of a heavy scene with the file present, `access=window` in
  the log; `config/second_core` on and off; a save state and its load; `guest_ms` in `perf.txt`
  against the same rooms without the file (`access=slow`) and against phase 1.

### Real fps60 and GPU savings in the GL backend (2026-10-17)
- **fps60 did not present at 60 Hz**: the pacer and sample cadence come from the `FrameRate` mode of the
  graphics settings (default `Original30`, chosen in the PC F1 menu); `--presentation-rate 60`
  only entered the contract and never reached the pacer. With `config/fps60` the console kept presenting
  30 frames/s with two 60 Hz refreshes each and never drew the interpolated sample. Now, on
  Switch, `ResolveLaunchFrameRateMode` (`oot3d_native_launch_frame_rate.h`) converts the launch
  timing+rate into the pacing mode (`native30_interpolated`+60 → `Interpolated2x`; +30 →
  `Original30`, same as the previous default). Since 06/11 the 30 FPS launch is also
  `native30_interpolated` (see "FPS: L3+R3 > Video, applied at once"). Test:
  `oot3d_native_frame_rate_tests.cpp` (`triaevum_presentation_clock_tests`).
  Caution: the interpolated sample redraws the whole frame (twice the GPU); at 720p it does not fit.
- **`config/gl_lean`** (on by default; `0` disables for A/B), exact GL backend savings:
  1. the display transfer copy that presentation resends (the sample already executed the same copy)
     is skipped when the source target has not changed (per-target version); at 720p it avoids reading+writing
     ~3.7 MB per presented frame;
  2. clearing the window before scanout is skipped when the scanout covers the whole window
     (16:9 widescreen);
  3. the Shadow2D image (R32UI, target-sized) is only cleared when a shadow producer/consumer
     uses it — previously each color fill cleared ~3.7 MB (top) + ~2.8 MB (bottom screen) per
     frame at 720p even without shadows;
  4. uniform blocks equal to the previous one are not resent (nvc0 pushes the constant
     buffer upload through the FIFO, word by word) and the unit 5 image is only rebound when it changes.
- **Bounded GPU memory** (crash after ~8 min with fps60: nouveau failed to map a
  buffer and Mesa copied a draw's uniforms to NULL inside `glBufferData`):
  1. the PICA texture cache (by content) never evicted — each animated texture created a
     new GL texture every frame. Now anything unused for 1800 frames is evicted and, above the
     budget (`config/gl_texture_budget_mb`, default 96, 16–2048), the least recently used
     (never one used by the current/previous frame). Lighting LUTs follow the same idleness
     rule;
  2. per-draw uniforms, vertices and indices go to 8/4/1 MB rings (unsynchronized map,
     ranges that never overlap within a generation), orphaning only when the ring wraps — previously
     it was one `glBufferData` (reallocation) per draw;
  3. allocation/mapping failure (`GL_OUT_OF_MEMORY`, null map) is no longer fatal: it evicts all
     idle textures and skips the draw (counted in `gl_oom`/`gl_draws_skipped` in perf.txt;
     stderr with `TRIAEVUM_GL_OUT_OF_MEMORY` does not reach the console log);
  4. `logs/perf.txt` shows `gl_textures_live`, `gl_tex_mb`, `gl_tex_created/evicted`,
     `gl_luts_live`, `gl_programs`, `gl_targets`, `gl_buffers_live`, `gl_buffer_mb`,
     `gl_ring_orphans`, `gl_oom`, `gl_draws_skipped`, `heap_used_mb` and `proc_used_mb`/`proc_total_mb`:
     all should stay stable over a long session. Test:
     `runtime/three_ds_recomp/tests/gfx_opengl_pica_residency_tests.cpp` (30 simulated min).
- **Fractional scale**: `config/resolution_scale` accepts `2.5` (or `2,5`; multiples of 0.25). The
  targets become 1000×600 (1067×600 with widescreen) and FSR EASU+RCAS upscales to 1280×720: ~69% of the
  pixels of 3×. Viewport/scissor/copy edges = round(native edge × scale), so neighboring
  rectangles still fit together; with an integer scale the math is the same as before. Tests:
  `runtime/three_ds_recomp/tests/gfx_opengl_pica_scale_tests.cpp`.
- At 3× EASU was already skipped (1:1 output); only RCAS runs (`config/sharpen` `0` swaps it for a simple
  copy). `config/anisotropy` `2` reduces texture cost on oblique surfaces.

### GL state cache in the PICA draw path (2026-10-17)
- Each draw resent all fixed state (~27 calls: framebuffer + draw buffer, VAO, program,
  4 texture units with `glActiveTexture`, color mask, blend/logic op, depth, stencil, cull,
  viewport, scissor) and then rebound the legacy path's VAO. Mesa filters almost all
  repeats, but each one still pays dispatch + context + enum validation on the render thread; and the
  VAO back-and-forth was not a repeat: it made the state tracker rebuild the vertex arrays on every
  draw (twice on the interpolated frame).
- `PicaGlStateCache` (`gfx_opengl_pica_state_cache.h`, no GL, tested in
  `gfx_opengl_pica_state_cache_tests`) keeps the last value of each state and only emits the call that
  changes something. The legacy VAO is now rebound on demand (`RestoreLegacyVertexArray`, in the
  legacy functions that use vertex arrays). Draw order, values and draw calls do not change.
- The cache only holds between consecutive PICA draws: it is forgotten at the start of each execution list
  (`PublishPicaCompositionSequence`), on any PICA entry that is not a draw (transfer, fill,
  clear, presentation/post), on any legacy path call (`MarkPicaGlStateForeign`) and
  when the legacy caches show it has drawn. Within the draw, creating program/target/texture,
  fills and Shadow2D clears forget only the state they touch.
- Side effect fixed: the new lighting LUT was created (bound) on unit 3 after
  binding the textures, replacing the slot 2 texture with it for that draw; now it is fetched beforehand.
- A/B: `config/gl_state_cache` with `0` reverts to the old behavior (all calls + rebinding the
  legacy VAO). `config/gl_stats` (file exists, even empty) enables in `perf.txt`, per host
  frame: `gl_draws`, `gl_presents`, `gl_state_calls` (emitted), `gl_state_skipped`,
  `gl_state_calls_per_draw`, `gl_program_binds`, `gl_texture_binds`, `gl_vao_binds`, `gl_fb_binds`,
  `gl_ubo_uploads`, `gl_draw_ms` (render thread time inside `SubmitPicaDraw`) and
  `gl_us_per_draw`. The counters run in both modes, so the same build measures before and after.
- Synthetic 400-draw frame (test): 27.5 → 2.7 state calls per draw.

### Per-stage GPU/CPU profile: `config/gpu_timing` (2026-10-17)
- File `sdmc:/switch/oot3dre/config/gpu_timing` (optional content: N, sample the GPU 1 frame
  every N; default 30). Desktop: `TRIAEVUM_GL_GPU_TIMING=30`. Without the file nothing is installed: each
  marker point costs one atomic load and a branch.
- Each 150-frame window of `perf.txt` gains a `glperf host_frames=... ` line with averages per
  host frame type: `step` (runs a new game frame), `interp` (only the repeated /
  interpolated fps60 sample) and `hold` (re-presentation). Keys `<type>_gpu_<stage>` (ms per sampled
  frame), `<type>_gpu_ms` (frame start → after swap), `<type>_cpu_<stage>` (render
  thread ms per frame) and `<type>_n_<counter>` (per frame; `*_kb` in KiB).
- Stages: `begin`, `clear` (window, PICA targets, fills), `pica_top`/`pica_bottom`/`pica_off` (PICA draws
  of the displayed sample per target: top screen, bottom screen, others such as shadows/RTT), `pica_canon`
  (canonical, non-displayed execution of a new frame), `transfer` (display transfers), `post_aa`,
  `post_easu`, `scanout` (last pass to the window: RCAS, direct EASU/FXAA or copy), `ui` (HUD/menus
  TopScreen), `present` (EndFrame + swap); CPU only: `other`, `pacing`, `idle`.
- GPU: `glQueryCounter(GL_TIMESTAMP)` at each stage change in the sampled frame (pool of 4×128
  queries); read 2+ frames later with `GL_QUERY_RESULT_AVAILABLE`, never blocks (no result,
  the sample is discarded: `gpu_dropped`). Difference between timestamps = GPU execution **plus**
  waiting for CPU commands within the frame: if the render thread is the bottleneck, `gpu_*` includes
  idle time.
- Counters (hooks on the glad pointers, installed only with the file): draws, clears,
  `fbo_binds/fbo_changes`, `tex_binds`, `prog_binds/prog_changes`, VAO/UBO binds, loose uniforms,
  bytes sent (`buf_upload_kb`, `map_kb`, `tex_upload_kb`), `buf_reallocs` (glBufferData),
  blits, `barriers` (glMemoryBarrier), `syncs`, `finish`, `flush`, `get_error`, `gets`
  (glGet*/glIsEnabled/glCheckFramebufferStatus), `readbacks`, `gen_delete`, `enables`.
- Cost when enabled: one indirect call + increment per counted GL call, one clock read per
  stage change and ~20–60 timestamps in the sampled frame.
- Memory: `mallinfo()` (locks newlib's malloc, shared with Mesa, while it walks the
  free lists) now only every 20 windows (`heap_used_mb` appears only in those); `heap_arena_mb` and
  `heap_arena_peak_mb` come from the totals malloc itself maintains (no lock) in every window.
- Summary: `python3 tools/oot3d/perf_report.py perf.txt [--session -1] [--skip 2] [--windows]` —
  fps per session, clocks, phases, memory and, with `glperf`, top GPU stages, render thread CPU and
  counters per frame type.

### Clocks in each `perf.txt` window (2026-10-17)
- Each `host_frames=` line gains `clocks: cpu_mhz= gpu_mhz= mem_mhz= clk_src= op_mode=
  perf_mode= sysclk_profile= sysclk_enabled= sysclk_api= clk_ipc_us= req_cpu= req_gpu= req_mem= split_high=
  cpu_reapply= cpu_override= cpu_err=` (the last seven since 08/11 and 12/01: see "Performance mode")
  (`oot3d_switch_clocks.cpp`). Always compare measurements at the same clock; `perf.txt` now
  records which clock each window was measured at.
- MHz source: sys-clk public IPC (`sys:clk`, command `GetCurrentContext`, the same one the
  overlay uses), `realFreqs` (measured) when API ≥ 2, otherwise the target (`clk_src=sysclk`). The session is
  opened on the first window and kept; beforehand, Atmosphère's sm is queried
  (`AtmosphereHasService`, 65100) because `smGetService` on an unregistered service blocks waiting.
  Without sys-clk: the stock clocks of the performance configuration HOS applied
  (`appletGetCurrentPerformanceConfiguration`, AM, 7.0.0+), mapped by the switchbrew table
  (PTM services, PerformanceConfiguration) in `oot3d_switch_clocks.h`: `clk_src=stock
  perf_cfg=0x00020003` (an ID missing from the table keeps MHz -1); `clk_src=none` only if that also
  fails. sys-clk is retried once a minute. Cost: the reads run on the clock reader thread (one per
  perf window, plus one per half second while the overlay is on); the game thread only copies the
  last result.
- The reader opens no clkrst/pcv itself (SwitchWakerHD issue #33: CPU 1224 MHz set through clkrst from
  the game hung Erista consoles on wake from sleep). With CPU High on (L3+R3 > Video, "Performance
  mode") the MHz are the rates clkrst reports (`clk_src=clkrst`), read by `oot3d_switch_performance.cpp`
  with one short session per read; with CPU Standard (the default) the app opens neither.
- `op_mode` (handheld/docked) and `perf_mode` come from `appletGetOperationMode`/`appletGetPerformanceMode`
  (values cached by libnx, no IPC) and work even without sys-clk.
- `perf_report.py` shows each session's clock; if it changes midway, it warns (window, before → after) and
  splits fps/`total_ms` by clock; `--windows` lists `cpu/gpu/mem mode` per window.

### Area ids and actor costs in `perf.txt` and `hitches.txt` (2026-11-05)
- **Area, always on.** Once per host frame the game thread reads the current game state
  (`0x005043E0`); when it is the PlayState (u8 `+0x100` = 3) it reads the scene id (s16 `+0x104`)
  and the current room (s8 `+0x4C30`) (`oot3d_native_area.h`). Cost: four guest reads per frame.
  - Each `hitches.txt` line ends with the area of its frame:
    `frame=8123 t=271.204 dt_ms=58.4 late_ms=41.7 cause=logic guest_ms=29.8 game_ms=31.0 tex_new=0
    prog_new=0 scene=0x51:spot00 room=0`.
  - Each `host_frames=` line gains, after `total_ms`, the window's area and its scene changes:
    `scene=0x51:spot00 room=0 scene_changes=0`. The area is the scene with the most frames in the
    window (frames outside gameplay count as `scene=-`) and that scene's most frequent room;
    `scene_changes` counts switches between two gameplay scenes, including one at the window's
    start.
  - Format: the scene id in hex, then `:` and the scene's file stem when the title's scene table
    names it (`kNativeSceneStems`, the table of `tools/triaevum_release/scene_lights.py`):
    `0x00:ydan` Deku Tree, `0x0D:ganontika` Ganon's Castle, `0x20:market_day` Market, `0x2A:kakariko`
    Kakariko Village, `0x51:spot00` Hyrule Field, `0x55:spot04` Kokiri Forest, `0x05:mizusin` Water
    Temple. `room=-` without a room, `scene=- room=-` outside gameplay (title, file select).
- **Actor costs, `config/actor_profile` (file exists, content ignored; off by default).** Times
  game-logic calls with the host counter (`cntpct_el0`, 19.2 MHz; `oot3d_native_actor_profile.h`)
  at block-entry hooks of the policy (`oot3d_native_a32_projection_policy.cpp`), added to the hook
  list only when the file exists:
  - Actor_UpdateAll `0x00461344` until its return `0x002E4058` in Gameplay_Update; each actor's
    update from block `0x00461784` (r4 = actor; the block calls `Actor+0x13C`) to `0x004617B4`;
    CollisionCheck_AT `0x00460548` → `0x002E401C` and CollisionCheck_OC `0x0045DC34` → `0x002E4028`;
    Actor_DrawAll `0x00461904` → `0x002E2CE0`; each actor's draw at Actor_Draw `0x002D5F68` (r1 =
    actor) → `0x00461BB8` (or `0x00461D2C`, lens pass). Every PC is an emitted whole-AOT block label;
    an entry whose return address is another caller is not timed.
  - Each window gains a line after the `host_frames=` line:
    `actors: scene=0x51:spot00 room=0 steps=75 draws=75 n=41.0 update_ms=6.12 actor_update_ms=5.30
    collide_ms=2.05 at_ms=0.61 oc_ms=1.44 draw_ms=3.80 actor_draw_ms=3.02 hooks=172 overhead_ms=0.015
    dropped=0 by_cat=enemy:3.10,player:2.40,prop:0.90 top=Player/player:2.40x1,En_Skb/enemy:1.20x4,...`
    (example values).
  - Fields: `steps` Actor_UpdateAll calls (one per game step), `draws` Actor_DrawAll calls, `n` actor
    updates per step. `update_ms`, `actor_update_ms` (the sum of the actors' own updates),
    `collide_ms` (`at_ms` + `oc_ms`) are ms per step; `draw_ms` and `actor_draw_ms` ms per draw pass.
    `by_cat` sums update + draw per actor category (`switch bg player explosive npc enemy prop
    itemaction misc boss door chest`), `top` the 8 actor ids with the most time:
    `name/category:ms x instances per step`. Names come from the decomp's actor ids
    (`oot3d_native_actor_names.h`); unnamed ids print as `0x01D7`, ids past the table as `other`.
  - Cost: `hooks` per step (~4 per actor) and `overhead_ms`, the profile's own time per step. Each
    hook also costs the guest register flush/reload and the policy call, which `overhead_ms` does
    not include; measure the whole cost by comparing `guest` with and without the file at the same
    spot. `dropped` counts intervals that could not be paired or took over 250 ms.
- **Other fixes.** `guest_in_pica` is now ms per host frame of the window like the other phases
  (it was the running total in seconds since the start). `threads:` CPU shares are measured from each
  thread's registration, so the first window of a session no longer shows `na`.

### Guest fault report in the game log (2026-11-05)
- **Why.** A player's game closed in the final battle with only `native A32 dispatch exited
  unexpectedly: kind=4 pc=0x004C0A8C detail=268439552`: a memory fault (kind 4) of a store to
  `0x10001000` in `TextTokenUtf8_ParseNext` (`0x004C08C0`). That store is the loop that copies a
  text code's argument bytes, one word each, into the 0x28-byte token on the stack; the count comes
  from the game's table of codes `0x00-0x2F` (`0x004D6708`, at most 5). Reaching `0x10001000` takes
  thousands of words, so the text had `7f` followed by a byte past the table (from `0x30` the table
  is other data, e.g. counts of `0x006F0072`): the loop overwrote the rest of the stack, the
  shared-memory page the game maps at `0x10000000` and faulted on the unmapped page after it. Which
  text, which thread and which caller the log could not say.
- **What the log now has.** On any guest fault (memory fault, unsupported exit, unserved host
  request), before the usual one-line error, `NativeA32Process::Fault` writes a report
  (`oot3d_native_guest_fault_report.h`, host side only, nothing the whole-AOT shards compile):
  the thread id and entry, exit kind/pc/detail and what the fault address is mapped as;
  r0-r15, cpsr, fpscr, TLS; which stack sp is in; a backtrace (pc, lr and the return addresses
  found on the stack, i.e. words in code right after a `bl`/`blx`); the area as numbers
  (`scene=0x.. room=..`, never a name); the other threads' pc/lr/sp; 64 bytes (hex and ASCII)
  around the fault address and around every register that points into mapped data, each with its
  mapping (`primary_stack rw [0FFFC000-10000000)`, `heap`, `shared memory`, ...); 128 bytes from
  sp; and the last three perf windows (`fps`, `guest_ms`, `present_ms`, `total_ms`,
  `gpu_busy_ms`, `gpu_fence_ms`). For this crash the registers hold the text pointers (r1 the
  code byte, r2 the read position, r8 the token start in `TextCommandStream_ExecuteUtf8`), the
  stack dump holds that function's frame (text start and length at sp+0x2C/+0x30) and the
  backtrace names its caller. Cost: none until a fault; the perf trail is one copy per perf window.
- **PT-BR patch tools.** `tools/oot3d/ptbr/msgs.py` guessed 6 argument bytes for `7f0e` (sound) and
  none for `7f0d`; the game reads 5 for both. A PT-BR sound code then took the `7f` of the next
  English code as its sixth byte, and the game read the following letter as a code past its table:
  the crash above, for any message where that happens. The table is now the game's, `7f06` takes its
  argument from the 3DS message like the other codes the N64 text lacks, and `assemble.py` refuses
  to write a message the game cannot parse (`grammar_error`; every message of the original eu.qm
  passes). Whether the player used a PT-BR romfs is unknown; the report above shows the text bytes.
- Tests: `oot3d_native_guest_fault_report_tests`, `oot3d_native_a32_process_tests`
  (TestFallbackBoundary), `tools/oot3d/ptbr/test_ptbr.py`; guards in `tests/switch/test_bug_guards.py`.

### Game code on 2 MB pages (`config/no_code_hugepages`, 2026-11-05)
- **What.** Adapted from sa2-nx (`sdk/src/ui/switch_code_blocks.cpp`, from kameo-nx and the Torchlight
  port; BSD-3-Clause as part of sa2-nx's SDK, notice in `LICENSES/sa2-nx-SDK-BSD-3-Clause.txt`):
  `oot3d_switch_code_pages.cpp`. hbloader maps the NRO at a random
  address whose virtual and physical addresses do not line up modulo 2 MB, so the kernel maps the
  133.8 MB `.text` with 4 KB pages and the game thread misses the instruction TLB constantly
  (Torchlight measured +115 ns per instruction-fetch TLB miss on 4 KB pages, +7 ns on 2 MB blocks;
  data reads +81 / +5 ns; combat 2-4% faster). The first constructor copies text and read-only data
  to heap that lines up modulo 2 MB and swaps the mapping at the same virtual address
  (`svcUnmapProcessCodeMemory` / `svcMapProcessCodeMemory` / `svcSetProcessMemoryPermission`) from a
  code page of its own, so no pointer changes.
- **Order.** The swap is constructor priority 101; the TLS mirror (`oot3d_switch_threads.cpp`) and
  guard_alloc's early start (`oot3d_switch_guard_alloc.cpp`) moved from 101 to 102. Only libstdc++'s
  iostream set-up (90) runs earlier (checked in the linked `.init_array`); it starts no thread. The
  PGO-instrumented build registers its counters in a section, not with libgcov constructors. Text and read-only data are swapped in two
  calls: a refused data swap leaves the text on blocks.
- **Exit.** After the text moved, hbloader's own unmap would fail if the NRO returned to it (hbl
  error 24). A successful swap therefore sets `__nx_applet_exit_mode = 1` for the whole process: every
  return from `main` (including declining the game data import or the HUD offer) and every `exit()`
  closes the application through AM, as Exit game and the fatal error dialog already did. Back to the
  HOME menu, not to hbmenu.
- **Cost.** The loader's copy cannot be given back (start of the heap, `.data` after it): about
  138 MB more memory (the heap peaked at 892 MB of ~3 GB in the 0.1.1 logs). It is skipped when less
  than 1.5 GB would stay free (an applet). The copy takes tens of ms at start-up.
- **Kill switch.** `sdmc:/switch/oot3dre/config/no_code_hugepages` (exists = off). Read directly in
  the constructor: libnx's `__appInit` mounts sdmc (`fsdevMountSdmc`) before `__libc_init_array` runs
  the constructors.
- **Log.** One line in `logs/oot3d_native_game.log` (warning level: the release logger drops info):
  `code_pages: remapped text_kb=… rodata_kb=… blocks_2mb=65+1 copy_ms=… swap_ms=… code=0x… copy=0x…`,
  or `code_pages: off (config/no_code_hugepages)`, or `code_pages: left on 4 KB pages: <reason>
  (<value>)`. Under an emulator (no hbloader, no process handle) the code stays put and the swap is
  tested on two pages of its own: `code_pages: no loader (emulator) … self-test passed`. Each
  `perf.txt` window has `code_2mb=1|0` in its `threads:` part.
- **Measure.** Same save, same spot (e.g. Forest Temple, the two Wolfos), one session with and one
  without `config/no_code_hugepages`; compare `guest` and `game_pair_ms` of the windows with
  `code_2mb=1` against `code_2mb=0`. Expected 2-4% of guest time or more (the text is 3.4x sa2's).
- Tests: `oot3d_switch_code_pages_tests` (alignment of the copy, block count, heap check, log line);
  guards in `test_bug_guards.py` (constructor order, exit mode, stub page, log line).

### Recompiled-code overhead (2026-11-05)
- **Flat dispatch table.** Every whole-AOT indirect call (`BLX reg`, computed `ADD pc` calls; 2,099
  sites) and every dispatcher re-entry looked its target up with `FindDispatchEntry`: a 4 KiB page
  bucket, then `std::lower_bound` over the 162,757 entries (about 168 per page, so about 8
  unpredictable compare-and-branch steps). The registry (`_render_registry_source`,
  `whole_aot_cpp.py`) now has one `uint32_t` slot per guest code word from the first entry to the
  last (`0x00100000..0x004C97AC`: 992,748 slots, 3.79 MiB of `.bss`, filled once at static
  initialization, no relocations): the slot holds one plus the entry's index, zero when there is
  none. The lookup is a subtract, a rotate (a pc that is not word aligned rotates its low bits
  above the bound), one compare and two loads, with the same entries and the same external-call
  fallback. Host check over the real entries: identical results for every byte address from
  64 KiB below to 64 KiB above the range; 66.7 → 3.5 ns per lookup over 64 hot targets and
  110 → 5.8 ns over random entries (x86 host). On AArch64 the lookup is inlined:
  `ExecuteOot3dWholeAotIndirect` reaches its tail call in 27 instructions with no stack frame,
  where it used to call the search (19 instructions, then 10 per bisection step, about 7 steps for
  the ~168 entries of a page: about 120 instructions per call with the wrapper) with spills around
  the call. Changes only `oot3d_whole_aot_generated.cpp`.
- **Indirect call profile, `config/indirect_profile` (file exists, content ignored; off by
  default).** While it is on, the dispatcher counts calls per site and target
  (`oot3d_native_indirect_profile.h`); off, it costs one load and one predicted branch per indirect
  call. The counts cover the whole session (lock-free: keys claimed by CAS, counts in per-thread
  single-writer tables, so both guest cores may record); each `perf.txt` window gains a line
  `indirect: calls=N pairs=K dropped=D top=002E4058>00461344:3000,...`, the difference from the
  previous window: the calls in the window, the distinct pairs, the calls whose pair found no slot
  (65,536), and the 16 hottest `return>target:count`.
  `return` is the guest LR at the call: the call pc + 4 for `BLX`, the resume pc for computed calls.
  It is meant to pick the targets worth a guarded direct call. A `PGO=generate` build always
  records and writes the session census beside its PGO stream (see "PGO: collecting a profile on
  the console").
- **VFP multiple transfers: one page walk.** `VLDM`/`VSTM`/`VPUSH`/`VPOP` of two or more words
  (8,062 sites in the 256 shards: 5,060 loads, 3,002 stores) walked the two-level page table once
  per word. They now take `ReadWordsFast`/`WriteWordsFast` first, like `LDM`/`STM`: one page check
  and one copy when the whole range lies on one untraced fast page (the same bytes, generation
  steps and page stamp as the word-by-word path); otherwise the previous word-by-word lowering
  runs unchanged (fault order, partial stores, lane updates). Host micro-benchmark of the real
  `NativeA32Memory`, `VPUSH {d8-d15}`: 47.7 → 8.5 ns, `VPOP {d8-d15}`: 35.8 → 7.5 ns (x86 host).
  Shard 064: 85,045 → 84,548 AArch64 instructions. Changes the generated shards.
- **Store cards instead of the global store counter.** Every guest store did load, add and store of
  `mRangeGeneration`, stored it into the page's stamp and tested it for wrap-around; consecutive
  stores were chained through that counter in memory. Now each 1 MiB page group starts with one
  card byte per page (`FastPageGroup`, `oot3d_native_a32_memory.h`) and a store does two byte stores
  of a constant: its page's card (`strb w1, [group, page]`) and the memory-wide written mark. No
  load, no branch. `GuestCard` is a one-member union of an `enum class`, so GCC gives it its own
  alias set: guest registers held in host registers are not reloaded after a card store (checked
  in the AArch64 output).
  - `RangeWriteGeneration` turns the set cards of the range into one fresh certificate (larger
    than every earlier one) when asked; a page nobody wrote keeps its certificate. Every slow or
    host write path (`WriteSized`, `WriteBytes`, `WriteHostBytes`, `Fill`, `GetWritePointer`,
    `DeferWrites`) marks the cards of every page it covers (`NoteWrite`), so a store crossing a
    page boundary marks both. Copies, moves, restores and page-table rebuilds restamp every page.
  - `WriteGeneration()` steps once when it sees the written mark: two observations differ exactly
    when something was written in between, which is all the LDREX/STREX token compares, so the
    exclusive monitor behaves exactly as before (a write anywhere, by any thread or service,
    between LDREX and STREX loses the reservation; a thread switch without writes does not). The
    value counts observations with writes instead of writes; savestates still round-trip it.
  - Guest overrides and `NativeA32UnobservedMemory` call `NoteWrite` for what they wrote;
    generated code no longer commits a region store count. `WriteObservationAbiVersion` is 4.
  - Per store on AArch64: 5 bookkeeping instructions (`ldr`/`add`/`str` of the counter, `str` of
    the stamp, `cbz`) become 2 `strb` (plus a `mov #1` that GCC shares). Shard 064:
    84,548 → 82,526 instructions. Host micro-benchmark (x86): 64 stores 191 → 162 ns,
    `VPUSH {d8-d15}` word by word 47 → 42 ns, loads unchanged. Changes the memory header: every
    shard, the guest overrides and the runtime must be rebuilt (no regeneration needed for the
    product shards).

### Performance overlay: L3+R3 > Video (`config/fps_counter`)
- "Performance overlay" checkbox in the Video tab; applies in the same frame and creates/removes
  `config/fps_counter` (present = on, the same file as the old FPS counter). Two lines in the
  top-left corner, shadowed yellow ImGui text at 1/32 of the window height:
  `59.9 FPS  max 18.2 ms  speed 100%` and `CPU 1785  GPU 768  MEM 1600  sys-clk` (MHz; `stock`
  without sys-clk, `clkrst` with CPU High on, `--` when unknown).
- FPS = new images per 0.5 s window: a game step's frame or an fps60 in-between frame, each counted once
  however many refreshes it stays (a dropped in-between, which repeats the step image, is not one); `max`
  = longest time one image stayed on screen in the window (a held frame at 60 Hz reads 33.3 ms; an image
  still up at the window's end counts its time so far); `speed` = guest refreshes run / refreshes owed
  (run plus dropped by the presentation scheduler), `--` when none was owed (loading screens). Text formatted only
  when a window closes (`oot3d_fps_counter.h`, tests in `oot3d_fps_counter_tests.cpp`).
- Needs ImGui on the window: with deko3d and `config/serial_presentation` nothing ImGui draws shows.

#### FPS = new images, not refreshes (07/11, `fpstruth`)
- Before, FPS counted presented refreshes, so a held image counted twice: logs16b session 2, Sacred Forest
  Meadow (`spot05`, host frames 18150-25050) read 60 with `level=dropped step_frames=75 interp_frames=1
  interp_dropped=74` per 150 refreshes (about 30 new images/s); log16 Kokiri Forest read a median 54.4
  against about 37.
- Now the render thread counts Step/Full/Reduced frames (`newImagesPresented`, in
  `FinishRenderFrameCost`); the overlay takes the count since the previous host frame
  (`PerfOverlay::ObserveFrame(now, newImages)`). 30 FPS setting reads 30, 60 with in-betweens 60, 60 with
  in-betweens dropped ~30.
- `perf.txt` interp section: new key `new_fps` = (step + full + reduced frames) / window seconds; `fps`
  still counts refreshes, so old and new logs compare.
- Tests: `FpsCounterWindows` (30 setting, full 60, hitch, frozen picture) and `DroppedInBetweens` (the
  spot05 pattern reads 30.0 on the overlay, 30.4 over the 150-refresh window).
- Console check: overlay on, 60 FPS, Sacred Forest Meadow: reads about 30-35 FPS, `max 33.3 ms`
  (read 60.0 before); `perf.txt` there has `new_fps` ≈ 30 next to `fps=60`.

### Performance mode: L3+R3 > Video (`config/cpu_performance`, `gpu_performance`, `memory_performance`, 08/11, off by default)
- Rows in the Video tab: **Performance mode** Off / On (reads **Custom** when the three below differ),
  then **CPU clock** Standard (1020 MHz) / High (1224 MHz), **GPU clock** Standard (307 MHz) / High
  (460.8 MHz) and **Memory clock** Standard (1331 MHz) / High (1600 MHz). On sets the three to High, Off
  to Standard. Each row is one file under `config/`, present = High (`gpu_performance` keeps its meaning
  from 07/11); the mode is derived, it has no file. Everything applies at once and at start (the Video
  panel is created at window setup). One line of help: more battery use; CPU High is above the clock
  Nintendo gives games, GPU High and Memory High are official handheld settings.
- Code: `oot3d_switch_performance.h` (files, configurations, restore rules, `CpuClockKeeper`, the
  `perf.txt` fields; plain code, host-tested), `oot3d_switch_performance.cpp` (apm, clkrst, the applet
  hook and the follow-up thread), the rows in `oot3d_video_settings_panel.cpp`.
- **GPU and memory: one official configuration through apm.** The application's own apm session
  (`apmInitialize`, kept open for the run) and `apmSetPerformanceConfiguration(ApmPerformanceMode_Normal,
  id)` with GPU × memory → id (switchbrew PTM services, PerformanceConfiguration):

  | GPU | Memory | Configuration | CPU / GPU / memory (MHz) |
  |---|---|---|---|
  | Standard | Standard | what apm reported before the first change (0x00020003, the handheld default) | 1020 / 307.2 / 1331.2 |
  | Standard | High | 0x00020001 | 1020 / 307.2 / 1600 |
  | High | Standard | 0x92220008 | 1020 / 460.8 / 1331.2 |
  | High | High | 0x92220007 | 1020 / 460.8 / 1600 |

  Restore rule: Standard/Standard puts back what `apmGetPerformanceConfiguration(Normal)` reported
  before the first change, or 0x00020003 if that read nothing or one of the game's own three (a previous
  run's choice HOS kept). apm is only called when GPU or memory changed; all Standard with no prior High
  opens no apm session (the default build behaves as before). Only the handheld (Normal) configuration is
  touched: docked already runs 768 / 1600 MHz, so GPU and memory High do nothing docked.
- **CPU: a direct clock request.** No official configuration has CPU 1224 MHz outside SDEV units
  (0x00010002 and 0x00020002; 0x10001 and 0x20000 exist only docked), so CPU High asks clkrst
  (8.0.0+: `clkrstOpenSession(PcvModuleId_CpuBus, 3)` + `clkrstSetClockRate(1224000000)`) or pcv
  (`pcvSetClockRate(PcvModule_CpuBus)`) before 8.0.0. Only two rates are ever requested: 1224 MHz and the
  rate read before the first change (1020 MHz if that read failed or found 1224 left over). Applies docked
  and handheld. Access: the NRO runs with hbloader's NPDM under Atmosphère, whose `service_access` is `*`
  (nx-hbloader `hbl.json`), so clkrst opens like any service.
- **Why it is built this way (sleep).** SwitchWakerHD shipped CPU 1224 MHz through clkrst from the game
  and Erista consoles then did not wake from sleep (issue #33; commit `8d9a643e`: "Putting the stock
  clocks back from an appletHook focus callback did not help: the program is suspended before the hook
  runs"; its clkrst sessions stayed open for the whole run). With libnx's default focus handling
  (`SuspendHomeSleep`) AM suspends the application for HOME and sleep without telling it (yuzu-lineage
  AM: the focus state stays InFocus and `SetFocusHandlingMode` re-evaluates suspension at once). So:
  - every clkrst/pcv access opens the service and one session, does one read or write and closes both
    (sys-clk's and RetroArch's pattern): nothing of clkrst stays open while the game may be suspended;
  - while CPU High is on (only then) the focus handling is `NoSuspend`, as RetroArch does with its CPU
    clock, so HOME and sleep reach the applet hook as FocusState Background. The hook puts the earlier
    CPU rate back first, then sets `SuspendHomeSleep` again, which lets AM suspend the game as always.
    When that call returns after ≥ 200 ms the game was suspended and is in focus again: the follow-up
    thread sets `NoSuspend` and CPU High again at once (after 1 s if it returned sooner);
  - exit (`atexit` and the ExitRequest hook) puts the earlier rate back; CPU Standard puts it back at once
    and returns to the default focus handling.
  A crash leaves 1224 MHz until HOS applies a configuration again (the next title's start).
- **Keeping 1224 MHz (`CpuClockKeeper`).** HOS sets the CPU of the applied configuration (1020 MHz)
  again on focus changes, sleep and wake, dock changes and apm changes, ours included, sometimes with a
  delay. Wake (`OnResume`), dock (`OnOperationMode`), performance mode (`OnPerformanceMode`), focus back
  and our own apm change start read-backs at 0, 0.25, 1, 2 and 4 s on the follow-up thread; finding
  1020 MHz within 5 s of such an event sets 1224 again. The cheap check: once per `perf.txt` window the
  clock reader thread reads the rate back and sets 1224 again if it differs.
- **Other tools.** A rate other than 1224 that is not HOS's 1020 right after an event (sys-clk with a CPU
  target for this title sets its rate back within its polling interval) counts; 3 such checks in a row
  and the game stops (`action=override`, menu: "another tool (sys-clk?) keeps setting N MHz"), leaves the
  rate alone at HOME and exit and returns to the default focus handling. Choosing Standard, then High
  again, retries. 3 failed requests in a row (or clkrst refusing to open) stop it as unavailable (menu:
  "CPU High unavailable: … refused (0x…)").
- **Logs.** Game log (`logs/oot3d_native_game.log`, through `oot3d_game_log.h`; see "Start-up lines in
  the game log" below): `TRIAEVUM_PERF_APM gpu_high=1 mem_high=1 available=1 rc=0x0 failed=-
  requested=0x92220007 standard=0x00020003 op_mode=handheld` per apm change, then, from the follow-up
  thread once HOS applied it, `TRIAEVUM_PERF_APM_EFFECTIVE requested=0x92220007 effective=0x92220007
  match=1 after_ms=100 gpu_mhz=461 mem_mhz=1600 op_mode=handheld` (`ApmReadback`: AM
  `GetCurrentPerformanceConfiguration` every 100 ms until it equals the request, at most 1 s; test.15
  logs23 read it at once and all 7 lines showed the previous request's). If it never matches: `match=0
  after_ms=1000` with what HOS reported and why (`docked: HOS runs the docked configuration` or `HOS still
  reports another configuration after 1 s`); a new request before that logs the old one `superseded=1`.
  `TRIAEVUM_PERF_CPU event=<choose_high|choose_standard|focus|resume|wake|dock_change|
  perf_mode_change|apm_change|perf_window|background|exit_request|exit|atexit> action=<set_high|restore|override>
  mhz_before= requested_mhz= mhz_after= rc= failed= reapply= focus_mode= op_mode=` per request (read-backs
  that find 1224 log nothing), plus `event=focus_mode` and `event=background ... waited_ms=` lines.
  The lines of a start with the files present come from the Video panel, created before the logger:
  they are kept and written right after it, behind `kernel_fast:`. A normal exit restores and logs
  `event=exit` before the host context (and its logger) goes; `event=atexit` is the safety net and
  is not in the file.
  `perf.txt`: with CPU High the `clocks:` MHz are the rates clkrst reports (`clk_src=clkrst`, also the
  overlay's `clkrst`); every window adds `req_cpu= req_gpu= req_mem=` (the clocks requested: the settings, or
  High while split screen raises them), `split_high=` (1 while it does, see below), `cpu_reapply=` (CPU
  requests after the first), `cpu_override=` and `cpu_err=<step>:0x<Result>` (`-` when none failed).
- Effect: GPU High up to −33% on GPU-clock-bound work [estimate]: Forest Temple room 8 step frames
  14.9 ms → about 10-11.5 ms [estimate]; CPU High +20% CPU clock for the CPU-bound areas [estimate, not
  measured]; memory High [not measured].
- Tests: `oot3d_switch_performance_tests` (the files, the mode, GPU × memory → configuration, the restore
  rules, the keeper against a fake clock: HOS resets, sys-clk fight, HOME, exit, failures; the `perf.txt`
  fields; `ApmReadbackSettles`: the apm readback matching late, timing out at 1 s, restarting),
  `oot3d_fps_counter_tests` (the `clkrst` overlay line) and the guards under "08/11: L3+R3 >
  Video > Performance mode".
- Risks: the self-suspend through `SetFocusHandlingMode` follows emulator reimplementations of AM, not a
  console trace [INFERENCE]; if AM suspended later, the game would run up to 1 s in the background
  (logged as a short `waited_ms`). Sleep entered before the game's next event pump (a long load) keeps
  1224 MHz into sleep, as sys-clk does with short sessions.
- Console check (1 minute, without sys-clk, handheld): overlay on, Performance mode On: the overlay reads
  `CPU 1224  GPU 461  MEM 1600  clkrst`; `perf.txt` windows show `cpu_mhz=1224 gpu_mhz=461 mem_mhz=1600
  clk_src=clkrst req_cpu=1 req_gpu=1 req_mem=1`. Press HOME: the game log has `event=background
  action=restore`; back in the game, `event=resume action=set_high`. Sleep and wake once: the console
  wakes and the overlay reads 1224 again. Performance mode Off: `CPU 1020  GPU 307  MEM 1331  stock`
  at once. Exit the game: the log's last `TRIAEVUM_PERF_CPU` line is `event=exit action=restore`.

#### Performance mode while split (12/01, `SplitScreenClocks`; on, no setting)
- **Why:** splitperf2 (both players outdoors in Kokiri Forest, standard clocks 1020 / 307 MHz): ~29 FPS, player
  1's game thread 94-96% of core 0, player 2's 87% of core 1 at only 41 Hz. Split screen is CPU-bound.
- **What:** from player 2's join (the session's `Join::Action::Boot`: the phase leaves `Waiting`) until they
  have left (back to `Waiting`: instance 2 closed), and only **handheld**, the game requests Performance mode
  On's clocks (CPU 1224, GPU 460.8, memory 1600). Docked runs GPU 768 / memory 1600 already and the CPU is
  the player's: the player's own choice stays. Undocking while split raises them, docking gives the
  player's choice back. Then the player's own choice again, exactly (Off, On or the Custom mix).
- **Same code paths as the menu:** `ApplyPerformance` (the menu, the files at start) stores the player's
  choice and requests `SplitScreenClocks::Requested` of it; `UpdateSplitScreenClocks(playerTwo)` (every
  frame of the split session, game thread; returns at once unless `playerTwo` or the cached
  `appletGetOperationMode` changed) runs `SplitScreenClocks::Step` and the same `ApplyRequested`: apm for GPU
  and memory, `CpuClockKeeper` for the CPU with its NoSuspend focus handling, HOME/sleep restore,
  dock/wake read-backs, exit restore and override detection. The menu's rows show the player's choice;
  changed while split, it is kept for the leave (the raise stays). A menu line says "Split screen: High
  clocks while player 2 plays".
- **Rules:** the player's High parts are never touched: with Performance mode On nothing is requested at
  the join and nothing restored at the leave. What the game found it cannot raise stays as it is: the CPU
  once another tool (sys-clk?) overrode it (the keeper's `Overridden`, kept across joins: a split never
  clears it, only the player choosing CPU High again) or clkrst refused (`Unavailable`), GPU and memory once
  apm refused. Player 2 leaving during HOME or sleep: the keeper already put the earlier rate back, the
  leave requests nothing more on the CPU, and back in focus nothing is set (the keeper no longer wants
  High); left after the return, 1224 was set again and the leave restores it once.
- **Log** (game log): `split clocks: high (player 2 joined)` (`(handheld)` after an undock while split;
  suffixes `; Performance mode already On: nothing changed`, `; CPU left to another tool (sys-clk?)`,
  `; CPU High unavailable`, `; GPU and memory unavailable`), `split clocks: restored (<choice>; player 2
  left)` or `(<choice>; docked)` with `; nothing changed` when nothing was requested (`<choice>` = `Off`,
  `On` or `Custom: CPU High, GPU Standard, memory High`), `split clocks: unchanged (player 2 joined; docked:
  <choice>)`; then the usual `TRIAEVUM_PERF_APM` / `TRIAEVUM_PERF_CPU event=choose_high|choose_standard`
  lines. `perf.txt`: `split_high=1` and `req_*=1` while raised.
- **Cost:** the join and the leave run the apm and clkrst requests on the game thread (one request each, as a
  menu change does), behind the join's and the leave's layout dip.
- **Tests:** `oot3d_switch_performance_tests` `SplitFromOff`, `SplitUserAlreadyHigh`, `SplitUserCustom` (and
  the menu while split), `SplitDocked` (docked join, undock and dock while split, HOS's dock read-back),
  `SplitLeaveInBackground` (both orders), `SplitOverriddenOrUnavailable`; the `perf.txt` fields; guards
  "split screen clocks".
- **Console check (not run yet):** handheld, Performance mode Off, overlay on, both players in Kokiri Forest:
  the overlay reads `CPU 1224  GPU 461  MEM 1600  clkrst` while split; the game log has `split clocks: high
  (player 2 joined)`, then `split clocks: restored (Off; player 2 left)` and the overlay back at 1020 / 307 /
  1331; FPS against splitperf2's ~29.

### Start-up lines in the game log (`oot3d_game_log.h`, 08/11, after test.14)
- **What was lost (test.14, logs22 and 22a).** On the Switch the game log is spdlog's async logger
  made by `Ship::Context::InitLogging` inside `InitContextForDemo` (window setup), warning level, file
  sink `logs/oot3d_native_game.log` written on the logger's own thread. Before it exists `SPDLOG_*`
  goes to spdlog's default console logger, and stdout/stderr are libnx's null device (no nxlink): the
  `kernel_fast:` start line (logged before `InitContextForDemo`) and every `fprintf(stderr)` line, such
  as the GPU clock's `TRIAEVUM_GPU_PERF` that this section used to promise, reached no file.
- **Now.** `WriteGameLog(line)` keeps lines written before the logger (at most 64, in order; more adds
  one `game_log: N start-up lines dropped` line) and the window setup attaches the logger right after
  `InitContextForDemo`: the kept lines are written first, later lines go straight to it. Writing only
  queues the line for the logger's thread (no SD write on the caller's thread), under one small mutex,
  so the HOME/sleep applet hook and the clock threads may log. Routed: `kernel_fast:`,
  `TRIAEVUM_PERF_APM` and `TRIAEVUM_PERF_CPU`.
- Other `fprintf(stderr)` lines of the window setup (`audio:`, `topscreen:`, `TRIAEVUM_DRS_60`,
  `TRIAEVUM_SECOND_CORE`, the developer and profile lines) still go nowhere on the console; nothing
  here promises them in the game log.
- Tests: `oot3d_game_log_tests` (kept until attached, in order; bounded with the dropped count; four
  threads writing while the logger is attached) and three guards ("08/11 (test.14 logs22)").
- Console check: the game log's first lines after the start-up warnings include `kernel_fast: wake=…
  svc=… ui_lock=… retake=…`.

### Free camera smoothing: L3+R3 > Controls > Camera (`config/free_camera_smoothing`, 11/09, on by default)
- **Report (issue #7):** with the free camera, the view kept turning for a moment after the right
  stick was released.
- **Cause:** the free camera only gradually reaches where the stick and collision put it. Each 30 Hz
  step, `CommitTopScreenFreeCameraCollision` (`oot3d_top_screen_camera_guest.cpp`) covers 30% of the
  way to the orbit's look-at point and eye, and `BuildTopScreenFreeCameraOrbit` half the way to its
  distance (`kTopScreenFreeCameraFollowStep`, `kTopScreenFreeCameraDistanceStep`). The angle stops on
  the step the stick returns to the centre, but the camera keeps closing the gap: 0.7ⁿ, about 8 steps
  (0.27 s) to come within 5% and 13 (0.43 s) within 1%. The C-stick aiming "Smoothing"
  (`free_camera_smoothing` in `topscreen_ui.json`, despite its name) only filters aiming and plays no
  part.
- **Option:** "Smoothing" under Free camera: On (default, as before) or Off. Off covers the whole way
  each step, so the camera stops on the step the stick is released; it also follows Link and collision
  corrections without lag. Applied and saved at once, outside Save/Revert.
- **Its own file:** `config/free_camera_smoothing` = `off`; no file = on. Not a `topscreen_ui.json`
  field: builds up to 0.2.0 refuse to start on a `topscreen_ui.json` with a field they don't know
  (`oot3d_native_game_bootstrap.cpp`), so a new field would break rolling back with
  `oot3d_native_game.nro.old`.
- **Code:** `oot3d_free_camera_smoothing_config.h` (file and live value), the row in the Controls
  panel, and `oot3d_native_a32_candidate_dispatch.cpp`, which copies the live value into the camera
  state before each update.
- **Tests:** `oot3d_top_screen_mod_profile_tests` runs two staged camera updates, a turn and then the
  stick released: the eye moves on with smoothing on and holds still with it off. It also checks the
  file's parsing and round trip. Guards "11/09 (issue #7)".
- **Console check:** Controls > Camera > Free camera > Smoothing Off, turn the camera with the right
  stick and let go: the view stops at once. With On it eases to a stop, as before.

### Draw distance: L3+R3 > Video (`config/draw_distance`, 11/08, Original by default)
- **Cause of the pop-in (test.12 report, item 2).** The title culls each actor in Actor_DrawAll
  (EUR 0x00461A18..0x00461AC0): visible only while its view depth z < `uncullZoneForward` (actor+0xFC) +
  `uncullZoneScale` (+0x100), and inside the projected square grown by the scale; beyond the forward
  range the state is "far" (actor+0x120 = 2) and the 10-step fade at actor+0x19E runs out. Actor_Init
  (0x004A3290) sets 1000 / 350 / 700 (forward, scale, downward), as N64 OoT, so most actors (signs,
  bushes, Kokiri, many enemies) appear about 1350 units ahead. The same pass sets flag 0x40, which gates
  their update (`tst flags, #0x50` at 0x00461750: 0x10 "always update" or 0x40): culled actors do not
  move. Hyrule Field room 0 places 27 En_Wood02 (6 large trees, 5 tree groups, 10 bush groups, ...), 7
  Obj_Mure2 rings and 7 Peahats; Kokiri Forest room 0 places 8 signs, 8 Kokiri and 12 bushes (scene ZSI
  actor lists). Trees have larger ranges (SoH z_en_wood02.c: forward 4000), but **tree and bush groups**
  spawn the trees around their parent only when the parent updates and the child passes the spawn test
  (0x0034E7B4..0x0034E874). That test takes |1 / stored| of +0xF8, which the projection helper
  (0x00368CC0) already stores as 1 / W, so it multiplies by W and its sides seldom pass; children then
  come from the fallback |z| + offset < forward × s16 near the camera. Video `2026110806510900`
  (logs20a, Hyrule Field at night towards the Kokiri bridge): a tree appears beside an already drawn
  tree at frames 421-423 (faint, faint, full), as a group child does. Not the cause: the widescreen policy
  (it already widens the sides to the presented view). Left to the title: Obj_Mure/Obj_Mure2 rings
  (bushes, rocks, fish, insects) and the night Stalchildren (En_Encount1), which spawn near Link.
- **The option.** "Draw distance" combo: **Original (default)** (file absent), **Far (2x)**, **Farther
  (3x)**, **Maximum (5x)** (file `far`, `farther`, `maximum`). Applies at once: the panel publishes
  the choice (`LiveActorDrawDistance`, `oot3d_draw_distance_config.h`), `UpdateScenePresentation`
  copies it each host frame into `NativeActorVisibilityState::DistanceMultiplier` (the larger of it and
  the PC's F1 Extended draw distance, 5x) and `ExtendGroups` (any choice but Original, unless
  `config/draw_distance_native_groups` exists: the A/B switch for the groups, read at start).
- **How.** The existing actor visibility hooks (`oot3d_native_a32_actor_visibility.cpp`, all in the gate
  list under `actor_visibility`; no new hook PC, no regeneration): Ship of Harkinian's extended culling
  (`Ship_CalcShouldDrawAndUpdate` in soh/src/code/z_actor.c, HarbourMasters/Shipwright; same rule: a
  forward range under 500 gains 1000, then times the multiplier, plus the scale) decides, at the culling
  result (0x00461AC4), whether a natively culled actor is drawn. Unlike SoH it is **draw only**: the
  title's culling state, flag 0x40, fade and isDrawn are restored after the draw
  (`RestoreNativeCulling`), so the drawn actor updates and despawns exactly as in Original. Limits: at
  most 32 extensions per culling walk at Original (F1's option) and Far, 48 at Farther and 64 at
  Maximum (nearest first, incumbents first; "Limit per choice" below), and the light arena budget from
  #69/#74 (120 of 128 records), unchanged. Excluded: En_Viewer and Gold Skulltulas (En_Sw types 1 and 2, whose
  draw places the hitbox; SoH's "exclude glitch-useful actors" also skips them).
- **New: no fade dip at the old boundary.** When the title takes over an actor the extension already
  shows, it restarts its own fade from 0 (alpha 0.1 for one step, 10 steps back to full). For actors
  with the distance-fade flag (0x80000000, read by Actor_Draw at 0x002D6254) the hook at Actor_Draw's
  entry (0x002D5F68) writes the extension's continued fade for that draw and puts the title's back after
  it (`ActorHandoffFade`), until the title's catches up; a draw callback's own write is kept.
- **Tree and bush groups** (`ExtendGroups`, hook 0x0034E854, existing): when the title's spawn test fails
  and the child's projection (spawner +0xEC..+0xF4, 1 / W at +0xF8) is inside the extended volume with
  the correct 1 / W, the result passes and the child spawns, as SoH's extended culling does in
  EnWood02_SpawnZoneCheck. Only while the parent updates (within its own range), so children are added
  only around groups the title already runs; the children are ordinary En_Wood02 (flags 0x80000000:
  distance fade, no "always update"), culled and drawn natively within their own range and by the
  budgeted extension beyond. a556c0d7 had turned this off with the rest of the group spawns; the light
  arena argument there was the unbudgeted pre-a556c0d7 extension, and a child can be natively drawn only
  inside its own range, where the title would also have spawned it on reaching it. The children persist
  as in Original (a culled En_Wood02 does not update, so it never despawns).
- **Gameplay.** By design no update, collision or fade state differs, with one exception: tree and bush
  group children exist sooner (farther) than in Original. They do nothing until Link is near (no update
  while culled); a bush child drops items only when Link runs through it, as in Original. What can
  differ: work done inside the extra draws themselves (an actor's draw callback can update body-part
  positions or consume random numbers) [inference: not observed]. Visible difference: distant actors
  that the title does not update stand still until Link is within the original range (actors flagged
  "always update" keep moving). The Kokiri, Mido and Saria fade stays: removing it (the PC's F1
  Extended draw distance, `NoKokiriFade`) also changes when they can be targeted (SoH z_en_ko.c: alpha
  under 10 clears the attention flag).
- **Cost [estimate].** Per extra actor draw, from logs20a-e `actors:` lines (draws per pass = (hooks −
  8 − 2n) / 2): Kokiri Forest 2.2 ms for 21.7 draws (0.10 ms each), Hyrule Field 1.05 ms for 16.7 (0.06
  ms each), game-thread time per step. Extra actors from the scene actor lists (default ranges, 8 view
  directions at every placed actor): Hyrule Field 2x +0.9 (p95 4), 3x +1.8 (p95 6), 5x +4.6 (p95 11);
  Kokiri Forest is small, so every choice adds about the same, +3.7 (p95 17, capped at 32). So Field at
  3x: about +0.1 ms per step (p95 +0.4); Kokiri Forest: +0.4 ms (p95 +1.7 ms), where the game thread
  is already the limit (52-58 FPS in logs20a-e). GPU: far actors are small on screen, a few PICA draws
  each. Light arena: extension draws bounded by the budget (120 of 128 records); group children add
  native draws only inside their own range, as when the title spawns them. Recommended setting: Farther
  (3x), where the Field cost stays small; the default stays Original until the console check below
  passes (the extension path, written for #69/#74, has not run on the Switch before).
- **Logs (11/08, after test.16).** test.16's logs could not show the setting (logs24: Hyrule Field draws
  per pass 15.4, the same as Original in logs20a-e, so the report most likely came from Original
  [inference]; the user then confirmed Maximum looked right). logs24b (Maximum, new save, walking up
  to Mido): Hyrule Field draws per pass up to 45 (Original 15-17), so the extension runs on the console.
  Mido (En_Md) and the Kokiri (En_Ko) appear late by their own distance fade, which the option keeps:
  `Actor_UpdateAlphaByDistance` sets or clears their targeting flag with the same distance (SoH
  z_actor.c), so it is game logic, not drawing. Their fairies (En_Elf, flags 0x2000030: "always draw")
  are drawn at any distance by the game itself. The placed Kokiri bushes (12 En_Kusa, flags 0x80800010,
  range 1200 + 100 [SoH]) are ordinary extension candidates; whether the 32 nearest or the light budget
  held them back is not in test.16's logs (the counts below are new).
- **Limit per choice (0.2.1, from 0.2.0's logs25 at Maximum).** The 32 limit held back far objects in
  Kokiri Forest: its busiest window had 2,854 candidates in 70 walks (about 41 a step) and 998 capped
  (about 14 a step); its other windows lost 0.3 a step, the Lost Woods and Hyrule Field 0.1. The light
  budget was not the limit there (`light_denied=0`, `peak_lights` up to 63 of 128).
  `ActorExtensionLimit` now gives 32 at Original and Far, 48 at Farther and 64 at Maximum; the light
  budget still refuses what would not fit. Cost [estimate: 0.06–0.10 ms of game thread per extra
  object per step]: about +1.4 ms per step in that busiest Kokiri Forest view at Maximum, near 0
  elsewhere.
  - Game log, at start and on each change of the effective settings (`UpdateScenePresentation`,
    `TakeNativeActorVisibilitySettingsLine`): `draw_distance: choice=farther multiplier=3 groups=extended
    kokiri_fade=native limit=48 (L3+R3 > Video > Draw distance, config/draw_distance)`. `groups=native` with
    `config/draw_distance_native_groups`; `kokiri_fade=off` only with the PC's F1 option.
  - `perf.txt`, every window (`TakeNativeActorVisibilityPerfLine`): `actor_visibility: multiplier=3
    groups=1 walks=75 culled=.. extended=.. candidates=.. capped=.. light_denied=.. denied=..
    limited_walks=.. invalid_walks=.. peak_lights=.. limit=..`: culling walks, natively culled actors,
    culled actors drawn anyway (the extension, or the presented width at Original), extension
    candidates, candidates past the `limit` nearest, selected ones the light budget refused, every
    refusal, walks with a refusal, walks left native (custom-light draws, a bad arena), the window's
    peak light records (of 128), and the choice's limit.
  - Removed: the stderr `[actor-visibility]` stats (`OOT3D_ACTOR_VISIBILITY_DIAGNOSTICS`) and
    `TRIAEVUM_ACTOR_VISIBILITY_BUDGET` lines, which reached no file on the Switch; the perf line carries
    their counts. The unknown Obj_Mure constant note goes to the game log.
- Tests: `oot3d_actor_visibility_policy_tests` (multipliers, words, the config file, 2x/3x ranges,
  exclusions, handoff fade) and `oot3d_native_a32_actor_visibility_tests` (each choice's depth with the
  title's state restored, exclusions, the handoff with and without the fade flag, immediate and lens
  draws, no light record, the Kokiri fade only with `NoKokiriFade`, group children only with
  `ExtendGroups` and inside the extended volume, the perf line's window counts and the settings line
  only on change).
- Console check (1 minute): L3+R3 > Video > Draw distance > Farther (3x). Hyrule Field from the Kokiri
  bridge towards the castle: the trees far ahead, and the trees beside them, are drawn and do not appear
  as Link walks; no blink when he comes near them (rings of bushes and rocks still appear near him, as in
  Original). Kokiri Forest: the signs across the village are drawn. Walk into Kokiri Forest and back, save
  the game: no freeze. Back to Original: the old distances return at once. A/B for the tree groups:
  create `config/draw_distance_native_groups` and restart. Logs: the game log has `draw_distance:
  choice=farther multiplier=3`; in Hyrule Field `perf.txt` shows `actor_visibility:` lines with
  `extended=` above 0 and `peak_lights=` within the arena's 128.

### FPS: L3+R3 > Video, applied at once (`config/fps60`, 06/11)
- **Was a bug, not a limit.** "30 FPS" and "60 FPS (interpolated)" both run the game at 30 steps a
  second (60 guest refreshes, the A32 update rate 2, the same gameplay clock); only the presentation
  differs (30 Hz `Original30`, or 60 Hz `Interpolated2x` with an interpolated picture between steps).
  `Enhanced60` (60 Hz simulation) is a different mode, never chosen by the Switch launch. The pacing
  mode was fixed at launch (`launchFrameRateMode`) and the 30 FPS launch used the
  `native30_no_interpolation` contract, which forbids interpolation, so the menu could only write
  `config/fps60`. The PC's F1 menu already changed the same mode while the game runs.
- **Now:** the Switch launches `native30_interpolated` at both rates (30 → `Original30`, nothing
  interpolated). The Video tab still creates/removes `config/fps60` and publishes the choice
  (`LiveFrameRate`, `oot3d_native_launch_frame_rate.h`); `RunFrame` takes it at the next frame boundary,
  before the pacing policy is resolved, and the change goes through the path the F1 menu uses:
  - pacer (render thread): new target rate, deadline restarted (the switch frame is shown at once,
    then one new period apart; nothing owed from the old rate). With `config/pacer_vsync` (the release
    zip ships it, so it is on) the deadlines sit on the display's vsync grid and a presentation now
    lasts as many display periods as the target asks (`VsyncPeriodsPerPresentation`: 2 at 30 FPS, 1
    at 60, read at every wait). It was always one period: a 30 FPS target on the anchored pacer
    presented every vsync. Test: `oot3d_frame_spike_tests` (`TestAnchoredPacerHonoursTargetRate`:
    2 periods at 30, 1 after the switch to 60, 2 again after switching back);
  - composition and visual sample cadence; turning interpolation on or off clears the interpolation
    history (previous/latest visual frame, prepared transition, continuity tracker), as a start does;
  - `EnsureInterpolationPacing` sees the new rate and calls `ConfigureRatePacing`
    (`oot3d_native_rate_pacing.h`): in-between governor (pair budget 33.3 ms at 60, 66.7 at 30; learned
    step cost and ratios forgotten), dynamic resolution (same pair budget; a switch to 60 begins at
    the scale 60 last ran at in the session, or the floor, a switch to 30 at the top: see "Dynamic
    resolution on deko3d" below; render-busy average reset), cadence governor (`config/fps60_mode`
    at 60, legacy at 30; lock, miss window, game pairs and the last present forgotten). Only the
    cumulative perf counters carry on;
  - grass (deko3d, `config/grass`): the other rate's profile (`Deko3dSetGrassFrameRate`: distances and
    visible cap, through the same code as the start). The instance stream is sized for the larger
    cap (22000, 2.75 MiB in 4 slots, was 1 MiB at 60).
- **Unchanged by the switch:** the guest refresh clock (`NativePresentationScheduler`, 60 refreshes a
  second at both rates, at most two per host frame: no catch-up burst), audio (DSP per guest refresh;
  the stretch follows the queue, not the presentation), the A32 frame pacing writes, the save-state
  timing field (`native30_interpolated`; a state loads at either FPS, only a 30/60 Hz simulation
  mismatch is refused, as before).
- **Logs:** a `TRIAEVUM_FRAME_RATE rate_hz= pair_budget_ms= decision_budget_ms= fps60_mode=
  interpolation=` line at each switch; perf.txt windows show the new `pair_budget_ms`/
  `decision_budget_ms` and, in `cadence:`, `fps60_mode` (the mode in effect: legacy at 30) and the new
  `rate_hz`; hitches and spikes already use the live rate. `boot-status.txt` follows the current
  `presentation_rate_hz`/`visual_interpolation`. A perf window that contains the switch mixes both rates.
- Tests: `oot3d_native_cadence_governor_tests` (`TestLiveRateSwitchMatchesFreshStart`: a session that
  ran heavy at one rate, switched, decides exactly as a fresh start at the other, given the same
  start scale, for light and heavy loads, both ways; `TestLiveRateSwitchKeepsSixtyScale`;
  `TestLiveRateSwitchFirstPresents`), `triaevum_presentation_clock_tests` (the
  choice, the simulation contract at both rates, no catch-up refreshes, pacer restart),
  `oot3d_grass_switch_tests` (`FrameRateSwitchesLiveAsAStartWould`) and the `FPS in L3+R3 > Video`
  guards.
- To check on the console: switch back and forth in Kokiri Forest and in the first room of the Forest
  Temple: the picture changes rate within a frame, no speed-up or stutter of the game or the music;
  perf.txt windows after the switch show `decision_budget_ms` 33.3 (60) / 66.7 (30) and `rate_hz` 60/30.

### Steady 30 FPS while split (`config/split_screen` `lock30=`, 12/02)
- **Why (logs42, final session at 1224 MHz handheld):** at 60 FPS player 1's step plus its in-between
  frame needs 34-37 ms (`game_pair_ms` 34.7, p90 37.9) of the 33.3 ms pair once player 2 plays (player
  2's ghost Link adds ~16-18 draws a step, core 1 contention, the render core over its budget:
  `rt_ms_step` + `rt_ms_full` 34-36 ms). Steps come late (`late_steps` 128-145 a window), the
  in-between frames drop one here and one there and both halves show 31-35 FPS with pictures held 1, 2
  or 3 refreshes (24-44 `cadence_switches` a window). The game still takes 30 steps a second.
- **Now:** L3+R3 > Game > Split screen > "Steady 30 FPS while split" (on by default; the panel writes
  `lock30=on|off` into `config/split_screen` beside `split=`/`p2file=`, live; no word: on). From
  player 2's join until the closing is done (headless/scripted: while instance 2 runs), the session
  presents as L3+R3 > Video > FPS = 30 does (`Original30`: every picture held two refreshes, no
  in-between host frames or renders, player 2's half shows each of its frames once). The player's own
  choice is never touched: `EffectiveFrameRateMode` = `SplitLockThirtyFrameRateMode(ChosenFrameRateMode,
  …)` (`oot3d_native_launch_frame_rate.h`), so `launchFrameRateMode`, `config/fps60` and
  `config/fps60_mode` stay as they were (an FPS change in the menu while split is kept and applied at the
  leave), and the leave reconfigures the pacing at the player's rate and cadence mode (60 legacy, 60
  adaptive, 30) through the live-rate path above. `enhanced60` (60 Hz simulation) is never locked.
- **Expected (from the logs42 analysis, not yet measured):** player 1's game thread ~0.3-0.5 ms a step lighter (no
  in-between host frames), the render core 1.2-2.5 ms a present lighter (no in-between renders), a flat
  30 FPS with every picture held two refreshes instead of 31-35 with mixed holds. It does not make the
  step itself cheaper (~31.7 ms, p90 above 33.3): occasional three-refresh holds remain in heavy spots.
- **Logs:** `split lock30: on (player 2 joined)` and `split lock30: off, back to <60 FPS adaptive|60 FPS
  legacy|30 FPS|…> (player 2 left)` (or `(turned on/off in the menu)`) in the game log and
  `logs/splitscreen_probe.txt`; the start line shows `lock30=`; perf.txt `cadence:` has
  `split_lock30=0|1` beside `rate_hz=` (30 while locked) and `lock=`.
- Tests: `triaevum_presentation_clock_tests` (`TestSplitLockThirty`: alone, join, leave for 60 legacy, 60
  adaptive and 30, setting on and off, a menu change while split, enhanced60), `oot3d_splitscreen_probe_tests`
  (`lock30=` parse and the panel's text) and the `Steady 30 FPS while split` guards.

### HD texture packs: L3+R3 > Video (`config/texture_pack`, `config/texture_pack_scale`)
- **HUD:** while HD textures are on, the HUD's textures (drawn by the UI renderer, not PICA) resolve
  the pack too, with the same hash, as `AzaharTextureRequest::UserInterface` requests: reduced to 3x
  native (`kUiTextureMaxScale`) whatever "HD texture size" says, no mip chain, cached apart from
  world textures. The pack wins over TopScreen's HD UI atlas; while the pack is indexing or decoding
  the HD atlas stands in, and a texture with only its native art is not drawn yet (held, see "HUD
  art without the old art first" below). Turning HD textures off changes the pack
  generation, which the UI provider reports as its `Revision`, so the UI renderer resolves its
  textures again on the next frame and the HUD replacements go at once. The HD UI atlas is not a
  pack: it is used whenever the file exists. The UI path's memory is its own: a resident texture per
  UI texture key (`gfx_deko3d_ui.cpp`, any size; a superseded texture is retired after the frames in
  flight); the HD atlas costs 4.5 MiB of GPU memory and 4.5 MiB of RAM (the decoded copy the
  provider hands out again after a revision change), plus a transient 4.5 MiB staging block and
  4.5 MiB copy at each upload.
- **Which pack:** Azahar/Citra packs load as they are. For HenrikoMagnifico's *Ocarina of Time 3D 4K*
  pack use the **1080p** download (`OOT3D 4K 5.0a (1080p).zip`, 1.8 GB; its images are 4x the native
  textures); the game reduces it to 2x. The 4K download (8x, 3.7 GB) works too but takes twice the SD
  space and four times the decode work for the same result.
- **Install:** in the zip, copy the *contents* of `user/load/textures/0004000000033500/` (the
  `CHARACTERS`, `CREATURES`, `EFFECTS`, `ENVIRONMENT`, `LINK`, `MAPS` and `UI` folders and
  `pack.json`) to `switch/oot3dre/textures/` on the SD card, so that `pack.json` ends up at
  `switch/oot3dre/textures/pack.json`. Then L3+R3 → Video → "HD textures". The region folder name
  does not matter: the game reads `switch/oot3dre/textures/` whatever the dump, and the pack's
  texture names are hashes of the texture data, which is the same in a USA Rev 1 dump and in the
  converted game files (checked: the 5,039 distinct textures of the RomFS's models and menus hash the
  same; 1,943 of the pack's 2,161 images match one of them, the rest are textures this check does
  not reach or that only exist with the pack's own mods). `user/load/mods/` (code patches and RomFS
  files of other mods) and the ReShade files are not used.
- **Smaller copy** (`tools/switch/shrink_texture_pack.py`, Python 3 + Pillow, on the PC): reads the
  zip or an extracted folder, keeps only `load/textures/<title id>/`, and writes each texture at
  most `--world` (2), `--models` (as `--world`; `CHARACTERS`, `CREATURES`, `LINK`) or `--hud` (3,
  the `UI` and `MAPS` folders) times its native size, the caps
  the console applies anyway, so the SD card holds less and the Switch decodes smaller PNGs.
  Area-averaged (`BOX`) with premultiplied alpha; textures already within their size are copied
  byte for byte; `mipN` files, other-language `UI/<folder>`s (`--language`, default English, whose
  art is in `UI` itself) and non-texture files are left out, and a kept language folder's texture
  replaces the same name elsewhere. `--parts hud,models,world` selects folders (models =
  `CHARACTERS`, `CREATURES`, `LINK`). Measured on chubbycubby's Vanilla UI/HUD 3.2 (8x HUD art,
  64 HUD textures, 398.8 MiB): 97.9 MiB at 4x, 58.7 MiB at 3x, 27.9 MiB at 2x, about 5 s on 16
  cores. On Henriko's 1080p pack 5.0a (2,161 PNGs, extracted) the default run writes 2,009 files,
  352 MiB, in 11 s: HUD and maps 231.8 to 43.7 MiB, models 82.3 to 21.2 MiB (38.3 MiB with
  `--models 3`, which needs "HD texture size" 3x on the console), world 1,250 to 287
  MiB, 153 other-language textures left out. That "1080p" pack is not uniformly 4x: its HUD images
  run 4x to 16x and some world images 8x to 32x the native size.
  `tools/switch/test_shrink_texture_pack.py` covers sizes, alpha edges, parts and languages.
- **`pack.json`** is read from the folder's root: `use_new_hash` (Henriko's pack: `false`, Azahar's
  legacy hash of the decoded texture), `flip_png_files` and the `textures` name map are honoured.
  `skip_mipmap` is not needed: mipmaps are always made from the image (what Azahar does with
  `skip_mipmap: true`, the pack's setting); `mipN` files are not read. The scan is recursive and
  only `.png` is decoded.
- **Settings:** `config/texture_pack` present = HD textures on (first line, optional: another
  folder). `config/texture_pack_scale`: the size cap as a multiple of the native texture, `0` = no
  cap, `1`–`8`; absent = 2. The Video tab writes both ("HD textures", "HD texture size": 1x, 2x
  default, 3x, 4x, No limit, or only the sizes the pack has once it is measured: see "HD texture
  size: only the sizes the pack has" below) and says when `switch/oot3dre/textures/` (or the configured folder)
  does not exist. Turning HD textures off deletes `config/texture_pack`; a custom folder line comes
  back when they are turned on again in the same session, but not after a restart while off.
- **Applies at once:** the tab publishes the values (`LiveTexturePackSettings`), and the deko3d
  renderer applies them at the start of its next frame (`PicaResources::ApplyTexturePackSettings`):
  every cached texture becomes an earlier "epoch". Off: draws use native textures from that frame
  on (made from the draw's own bytes where missing), pack images leave GPU memory once no frame in
  flight can read them (two frames, the eviction rule), and the pack worker drops its decoded
  images and queued decodes. On: each native texture is retired and made again on its next draw,
  so it resolves through the pack; the pack is scanned again and images decode lazily, as at start.
  Textures drawn while that scan runs have no hash yet and are made again once it is done (08/11;
  before, the textures in view stayed native: see "HD textures applied at once, also to the
  textures in view" below). Another size only: the index is kept and only the images the new size
  draws otherwise are made again (see "HD texture size changes: nothing on the game thread, the
  index kept"). Only the deko3d renderer loads packs.
- **Size cap (pack worker):** after the PNG decode, an image wider or taller than native x N is
  reduced to at most native x N on each axis (`azahar_texture_scale.cpp`): every output texel is
  the area-weighted average of the source texels it covers (any ratio, e.g. 3 → 2, not only
  halving), colour weighted by alpha so transparent texels do not leave dark fringes on cut-out art,
  plain colour average where nothing is opaque. Values are averaged as stored, like the GPU's own
  filtering of these UNORM textures. Never enlarged; cap 0 keeps the file's size.
- **Mipmaps (pack worker):** the full chain is made from the reduced image with the same filter.
  The renderer uploads levels only for textures the game samples with mipmaps: the native chain
  plus the levels the larger image adds (one at 2x), with the native sampler's LOD range moved down
  by those levels. Textures without native mipmaps stay single-level. Cost: +33% memory and upload
  for mipmapped textures; in exchange distant surfaces read small levels instead of the full 2x
  image, which saves texture bandwidth on a GPU that is already at its limit and stops shimmering.
- **Memory:** pack images count against the texture budget (`config/gl_texture_budget_mb`, default
  96 MiB) like native ones, and a native texture is retired as soon as its pack image is uploaded.
  A 2x image is 16 bytes per native texel (4x a native texture, +33% with mipmaps); the 1080p pack
  uncapped would be 64. From the RomFS (models of each scene, all rooms together, every texture the
  pack replaces): Jabu-Jabu's Belly 35.6 MiB at 2x (142 MiB at 4x), Deku Tree 25.2 (101), Forest
  Temple 21.9 (88), Kokiri Forest 15.5 (62), Hyrule Field 11.5 (46), Link 2.2 (8.9); with mipmaps at
  most a third more. A scene at 2x plus actors, effects and the HUD fits in 96 MiB, so the default
  stays. With "No limit" or 4x a dungeon no longer fits: textures not drawn for two frames are
  evicted and decoded from the SD again when seen (pop-in); raise `gl_texture_budget_mb` (e.g. 256)
  for those sizes. Decoded images are kept in RAM only until the renderer uploads them
  (`AzaharTexturePackRuntime::ReleaseDecoded`; an evicted image is decoded again,
  `PollOrQueue`); before, every image decoded in a session stayed in RAM (the whole matched pack is
  806 MiB at 2x, 3.2 GiB at 4x, for a ~3.1 GiB heap).
- **Expected cost:** more GPU memory traffic per texture (2x = 4x the texels of a native texture),
  the pack worker's PNG decodes (on its own thread; a 512x512 image of the 1080p pack is decoded and
  reduced to 256x256), and uploads capped at 16 MiB per frame (a texture shows native for a few
  frames before its pack image). `logs/deko3d.txt` reports `pack images=` (uploaded; `(again N)`:
  uploaded again after an eviction), `uploaded=` and `live=` MiB in each `resources (frame)` line,
  and `evicted=N (budget M)` the textures the budget took. Not yet measured on the console.
- Logic: `azahar_texture_scale.{h,cpp}`, `azahar_texture_pack_settings.h`; host tests
  `oot3d_texture_pack_scale_tests` (sizes, ratios, alpha, cap 0, mip chain, settings files, the
  on/off cache rule) and the runtime's `CapsMipmapsAndReleasesReplacementsOnTheWorker`.

### HUD art without the old art first (07/11)
- **Symptom (test.7):** with the HD pack and the TopScreen HUD, "it always shows the old one for a
  second then pops in the new". Video `2026110706055900` (start, Temple of Time): at 13.30 s the
  X/Y/ZR/B item icons and their counters are the game's own art, at 13.85 s the pack's; hearts,
  rings and labels (HD UI atlas, no decode) do not change. About 0.5 s, at every start.
- **Cause:** the TopScreen HUD is drawn by the UI renderer (`oot3d_n64_ui_renderer.cpp`), and its
  pack images (`AzaharTextureRequest::UserInterface`) were decoded on first sight by the single pack
  worker, in one queue with the world images. The HUD first appears as a scene fades in, when that
  scene's world PNGs are queued (logs15p: 143 pack images in the first minute; the 1080p pack's UI
  images are 4x-16x, a 512x256 atlas is a 6.7 MB PNG). Until its turn the native pixels stood in,
  polled every 8 frames. Not eviction: HUD images have their own cache, untouched by the texture
  budget and `ReleaseDecoded` (the 73 budget evictions and `again 20` of logs15p are world
  textures), and the UI renderer keeps a resident texture per key; once decoded, a HUD image does
  not fall back in the session (a guest address change of the same image finds it cached by hash).
  A HUD image whose content was never seen this session (an item equipped for the first time)
  decoded late too.
- **Fix, three parts:**
  - HUD images have their own worker thread (`UiWorkerMain`, own queue `mUiLoadJobs`): a HUD
    texture waits only for other HUD images, never for a world PNG.
  - `config/texture_pack_hud` (`azahar_hud_image_list.h`): each HUD image decoded on first sight
    adds a line `<hash> <native width> <native height>` (256 lines at most); when the pack's index
    is ready (title screen), the listed images the pack has are queued on the HUD worker in that
    order, so from the second start the HUD's first draw has its pack art. Lines of a pack no
    longer installed are dropped. HD textures off: nothing read, the file is kept.
  - A HUD texture seen while its pack image decodes, with only its native pixels to show
    (`UiTexturePixels::native_stand_in`; not with the HD UI atlas as stand-in, which is new art), is
    not drawn: its primitives are skipped, it is polled at every frame and drawn as soon as the
    image is ready, for `kUiHoldPolls` (30) frames at most, then the native pixels as before. A
    texture already resident for the key (HD textures turned on again) keeps drawing meanwhile.
- **Start-up cost:** no game-thread work; the HUD worker decodes during the title screen. Measured
  on the PC (WSL host, -O2) for 9 UI images of one size, Henriko 5.0a 1080p as installed / shrunk
  by `shrink_texture_pack.py --hud 3`: 512x256 atlases 3.26 s / 0.32 s, 256x256 1.90 s / 0.14 s,
  128x128 (8) 0.37 s / 0.03 s, 256x32 0.13 s / 0.015 s; RAM 4.5 MiB per 512x256 at the 3x cap (as
  much as decoding it later). The console's A57 is several times slower [not measured]; the
  `hud pack` line of `logs/deko3d.txt` gives the real figures (fields below, "HUD art from the
  first frame, first start included").
- **Memory:** unchanged in total (HUD images were already kept for the session); they are decoded
  earlier.
- Tests: `oot3d_azahar_texture_pack_tests` (`HudImagesDoNotWaitBehindWorldImages`,
  `HudImagesSeenOnceAreDecodedAtTheNextStart`, in the runtime's foundation tests; checked with a
  standalone build since host GCC 12 cannot link that target), `oot3d_n64_ui_renderer_tests`
  (`TestHeldFirstDraws`), `oot3d_native_ui_texture_provider_tests`, `oot3d_texture_pack_scale_tests`
  (list format, damaged lines, limit, pruning); three guards.

### HUD art from the first frame, first start included (07/11, test.8)
- **Symptom (test.8):** "the HUD textures still make a quick noticeable update". `log16/deko3d.txt`,
  the first start with test.8: `hud pack (frame): listed=2 preloaded=0/0 in 0 ms (0 KiB); first
  sight=2 (wait max 263 ms)`, later `listed=3 … first sight=3`. The list was empty (first start), so
  nothing was decoded ahead: the two HUD images were first asked for when the HUD appeared, held
  (not drawn) up to 263 ms, about 16 frames at 60 FPS: the elements appeared late.
- **Cause:** a HUD image was only asked for at its first draw (`N64UiFast3dRenderer::PrepareTextures`)
  or, from the second start, from `config/texture_pack_hud`. The HUD's textures are fixed, though:
  the TopScreen HUD draws pause_top_page (hearts, rupees, button art), item_icons (every item icon
  is a region of this one 512x512 atlas, `AppendTopScreenNativeItemIconCopies`) and number_glyphs,
  plus custom_ui01, item_page (pause edge) and ocarina_page (ocarina lane); the game loads them with
  the pause UI (`PauseUi_LoadSharedTextureAssets`, from `PauseUi_Init`; the pause UI's Omote/Ura
  selector already runs on the title screen). Also, the UI renderer's provider is the ocarina text
  runtime, which did not pass the pack's generation through (`Revision()` stayed 0), so the
  renderer never re-resolved its textures when the index became ready or HD textures changed.
- **Fix:**
  - Every frame until done, `Oot3dNativeUiLifecycleBridge::HudTexturesAhead` lists those textures
    the game has loaded, in the order the player first sees them, and
    `N64UiFast3dRenderer::RequestAhead` asks the provider for one of them per frame
    (`UiTextureProvider::RequestAhead`), once per UI texture revision: a revision is the pack's
    generation, which changes when its index is ready, so a request made while the pack was still
    indexing is made again. A texture the HUD already drew at this revision is not asked for.
  - The native provider identifies the texture as for a draw (guest CTXB, after the TopScreen
    override) but does not decode it: the pack request is marked `Ahead`
    (`AzaharTextureRequest::Ahead`), copies the encoded base level and returns. The HUD worker
    hashes it (decoding it first for a legacy-hash pack such as Henriko's, formats 5 and up) and
    queues its image, counted as decoded ahead, and listed in `config/texture_pack_hud` as before.
  - `TopScreenOcarinaTextRuntime` passes `Revision()` and `RequestAhead` through to the native
    provider (also makes turning HD textures on or off refresh the HUD at once, as documented).
  - An item equipped for the first time is another region of the item_icons atlas: no new texture.
- **Which images (USA ROM, Henriko 5.0a 1080p):** all six are in the pack (hashed from the RomFS's
  `menu/01_US_ENGLISH/*.ctxb` with the runtime's own code): menu_top_parts00 `BB00B25B152582B6`,
  icon_item_menu00 `CF461E58E637A97A`, num_all00 `FABD759BB95C1C6A`, menu_item_parts00
  `18DDBB03B81C1D60`, menu_okarina_parts00 `439913BD09FA2671` (custom_ui01 is TopScreen's: not in
  that pack, the HD UI atlas stands in).
- **Start-up cost:** game thread: one texture per frame, a guest read of its encoded bytes (at most
  256 KiB), the TopScreen override check and a copy; no decode [sub-millisecond: INFERENCE, not
  measured on the console]. HUD worker (PC, WSL host, -O2), shrunk pack (`--hud 3`) / as installed:
  pause_top_page 61 / 516 ms, item_icons 102 / 880 ms, number_glyphs 5 / 64 ms, item_page 23 / 786
  ms, ocarina_page 50 / 449 ms, i.e. 0.24 s / 2.7 s, plus 2-10 ms each to identify (ETC1A4
  decode and hash of item_icons: 10 ms). The console is several times slower [not measured]; the
  title screen lasted ~90 s in log16. RAM at the 3x cap: 4.5 + 9 + 1.1 MiB for the HUD's own
  three, 2.25 + 4.5 MiB for item_page and ocarina_page (21.4 MiB): the same images the session
  decoded anyway when first shown (the HUD's image cache is kept for the session), now from the
  title screen on; the last two are held earlier than before (until the first pause / ocarina).
- **Log:** `hud pack (…): listed=N ahead=D/Q in T ms (K KiB); first sight=S (wait max W ms)`:
  `ahead=` images queued (Q) and decoded (D) ahead of the HUD's first frame, from the list and
  the requests above; `T` the time from the index to the last of them; `first sight=` HUD images
  the HUD asked for before they were ready (held), with the longest wait. Expected on a fresh start:
  `first sight=0`.
- Tests: `oot3d_azahar_texture_pack_tests` (`HudImagesAskedAheadAreReadyAtFirstSight`: empty list,
  ready on the HUD's first request, listed; a first sight during the ahead decode counts as late;
  `HudImagesAskedAheadMatchALegacyHashPack`: ETC1A4 hashed on the worker matches the HUD's own
  request; standalone build as above), `oot3d_n64_ui_renderer_tests` (`TestRequestAhead`: one per
  call, again at a new revision, the HUD's first frame not held and the pack's size, a first equip
  resolves nothing, and the same HUD without ahead requests held), `oot3d_native_ui_texture_provider_tests`
  (ahead requests not decoded, overridden bytes), `oot3d_native_ui_lifecycle_bridge_tests` (the
  list, its order and completeness), `oot3d_top_screen_ocarina_text_runtime_tests` (pass-through);
  three guards.

### Pause pages without the old art first (`config/texture_pack_menu`, 07/11, test.10)
- **Symptom (test.9):** "the menu textures still swap". `logs17/deko3d.txt`: `hud pack (frame):
  listed=5 ahead=5/5 in 1289 ms (21888 KiB); first sight=0 (wait max 0 ms)` all session: the HUD (UI
  renderer) was right. Video `2026110713005300-…`: every pause page opens with the game's tab bar
  ("GEAR MAP ITEMS", capitals) and changes to the pack's ("Gear Map Items") in view: Items frames
  711-719 (0.3 s), Map 752-759, Gear 780-784 (frames of the 29.76 fps capture; the item icons and page
  art were already the pack's).
- **Cause:** the pause pages are not the UI renderer's: TopScreen moves the game's lower screen onto
  the top one and deko3d draws it from the PICA stream (`Ui` composition domain). Its textures took
  the world path: decoded on first sight on the world worker (the native texture drawn meanwhile),
  released from RAM after the upload (`ReleaseDecoded`), keyed by guest address. The tab bar is
  `menu_item_parts00` (Henriko 5.0a `18DDBB03B81C1D60`): the very image the HUD decodes ahead at the
  title screen (item_page), but into the HUD's own cache, which the PICA path never asked. Each page
  draws it at another address, a new texture, and its image had been released: decoded again, the old
  art shown meanwhile. `again 75` re-uploads in the session.
- **Fix:** a colour texture without mip levels of a `Ui` draw (`PicaTextureIsMenuArt`,
  `gfx_deko3d_pica_plan.h`) asks for its pack image as a HUD image (`AzaharTextureRequest::UserInterface`
  + `Menu`): the HUD cache, so the images the HUD asked for ahead (`menu_item_parts00`, the item icons
  `icon_item_menu00`, the digits `num_all00`, `menu_okarina_parts00`) are ready at a page's first draw
  from the first start on; kept for the session (not released after the upload: another address finds
  it at once); decoded on the HUD worker, never behind world PNGs; listed in `config/texture_pack_hud`,
  so the other page textures (map, gear and option parts, item names) are decoded at the title screen
  of the next start. A texture asked for at its draw (HUD or menu) now goes to the front of the HUD
  worker's queue, also when it was queued ahead further back (a long list does not delay it). 3x cap and
  no mip chain, as HUD images; mipmapped textures (3D models in menus) and the world keep the world path.
- **A/B:** `config/texture_pack_menu` = `0` (read at start) gives the world path back.
- **Cost:** RAM for the menu images seen, kept for the session and decoded at each start once listed
  (list limit 256): 256x32 item names 0.3 MiB each, a 256x256 page 2.25 MiB, a 512x256 one 4.5 MiB at
  the 3x cap (Henriko 5.0a: all of `UI` and `MAPS` at 3x would be 216 MiB; a playthrough sees a part of
  it). Start-up: the HUD worker decodes them during the title screen (logs17: the HUD's 5 in 1.3 s).
- **Log:** `menu pack (…): textures ready at first draw=R, native first=N; decoded on sight=S (wait max W
  ms)`: `N` is the swaps in view (expected: 0 for the tab bar from the first start, 0 for every page from
  the second); `hud pack` `listed=` counts the menu lines too, `first sight=` stays the HUD's.
  `resources: texture pack on (…), menu textures as HUD images on` at start.
- Tests: `oot3d_azahar_texture_pack_tests` (`MenuTexturesShareTheHudImagesAndStayDecoded`,
  `TexturesOnScreenGoBeforeHudImagesAskedAhead`; standalone build as above), `oot3d_deko3d_backend_tests`
  (`TestMenuArt`). `deko3d.pack` unchanged (no shader change).

### The pause menu at the game's own cadence at 60 FPS (`config/interp_menu`, 11/09, 0.2.1)
- **Report (0.2.1 candidate, TopScreen, 60 FPS):** "single screen looks great but the menu animates a
  little janky and doesn't look native".
- **What a menu frame was (code):** the pause pages are the game's own lower-screen draws, moved onto the
  upper screen (target and viewport rewrite, `oot3d_native_a32_projection_policy.cpp`), changed by the game
  30 times a second over a still world. At 60 FPS the picture is one step behind: the step frame is the
  previous guest frame (`config/interp_exact_step`), the in-between frame a blend at 1/2 of the last two
  (`oot3d_native_pica_visual_frame.cpp`). Page draws are UI draws: no temporal identity, paired by structure
  and order only. Blended: matched positions and uniform fades; held at the newer frame: the vertex alpha
  (u8), the UVs, the pieces that appear; gone: the pieces only in the older frame. So in a page animation
  the motion ran at 60 and the fades, atlas frames and appearing pieces at 30, and two alike pieces paired
  by order could swap places for a frame.
- **Drops at each opening (logs):** logs28 window 4650 (pause opened near frame 4506, a 65 ms render hitch):
  `step_frames=75 interp_frames=44 interp_dropped=31 hold_2=31 stale_probes=1 level_changes=2`; logs27
  session 2 window 1050 (23 drops), window 18750 (15). After the first sample with only lower-screen draws
  the lower screen is drawn for 60 samples (`kept_menu`, `oot3d_native_bottom_screen_skip.h`), the pair
  goes over, the governor drops, and the full-frame ratio it learnt in that spike holds it until the stale
  probe (30 decisions, ~1 s; measured after it: 0.87-1.09). The menu opened at 30 and went to 60 inside;
  each opening also had 2 resyncs (`discontinuities=2`).
- **Not the cause:** menu textures (logs27/28: `menu pack (…) native first=0` all session; the
  `native first=9` line is logs26, the build before); page redraw skips (their conditions do not change
  while a page is up: no steady-state skip).
- **Fix (`oot3d_top_screen_menu_cadence.h`):** TopScreen at 60 FPS with a pause page owner active (Gear,
  Items, Map or System, the words that also hide the HUD and route touch to the page): the in-between frame
  shows the step image again (the dropped frame's path, no replay) without asking the governor. The menu
  changes 30 times a second, each picture held two refreshes, as the 3DS draws it. The step frames keep the
  delayed presentation, so entering or leaving the menu neither skips nor repeats a picture. The governor
  neither decides nor learns these frames (kind `other`): it leaves the menu with the costs it had.
  Unchanged: 30 FPS, the other UI profiles, gameplay, the file select. One replay less per step in menus.
- **A/B:** `config/interp_menu` = `1` (read at start; desktop `TRIAEVUM_INTERP_MENU`) interpolates the menu
  as before.
- **Log:** perf.txt `menu_held=` (part of `other_frames`): in-between frames of the menu shown as the step
  image. Expected with a page up for the whole window: `menu_held` ~75, `interp_frames` and
  `interp_dropped` ~0, `new_fps` ~30; gameplay windows as before (`menu_held=0`).
- **Still open (no change in 0.2.1):** the host-drawn pieces (stone edges, L/R tab hints, SELECT hint, the
  HUD's cut) follow the newest guest state at every refresh, while the page is drawn after the top
  transfer (one step late) and presented one step behind at 60 FPS: at an opening the HUD goes and the
  edges/hints appear ~2-3 steps (70-100 ms) before the page, at a close the HUD comes back before the page
  leaves (1-2 steps at 30 FPS). Options: a per-step delay of those pieces matched to the picture's age
  (game thread, the bridge's edge/hint/HUD state in a small ring; medium, the close and page changes need
  care), or the page composed in its own step's frame as the frontend screens are
  (`ComposeTopScreenFrontendFrame`; larger, capture and composition).
- Tests: `oot3d_top_screen_menu_cadence_tests` (the hold needs TopScreen, 60 FPS, no `interp_menu` and a
  page owner read from guest memory; each of the four owners, not the backdrop/touch words; the menu's step
  image is `other`, the governor's and the locked cadence's stay `dropped`; a modelled opening with the
  logs' cost spike: two cadences without the hold, one picture per step with it, the governor untouched and
  60 right after), guard.
- **To check on the console (60 FPS, TopScreen):** open and close the pause menu, switch pages with L/R,
  move the cursor: the menu moves evenly, as at 30 FPS; perf.txt windows with the menu up show `menu_held`
  ~75 and `interp_dropped=0`.

### Save/Quit: nothing beside the System page (11/09, 0.2.1)
- **Report:** "in the pause menu when I click Save or Quit I can still see the button from the last menu
  to the left, a piece of it."
- **Cause (code; the quads were not identified on a console):** System was the only pause page drawn in
  the full (0, 0, 480, 400) viewport (2.1.1's wide predicate, projection 0.8: page X + 40) with nothing over
  the 40 columns beside it: Gear and World Map use the centred (0, 40, 480, 320) and are clipped there,
  Items has the stone edge over 0..40, the dungeon Map moves its own left column there. What the System
  menu draws left of its 320 columns (page X -40..0) showed at top-screen X 0..40; on the 3DS it is off
  screen. The System menu moves its button groups by per-quad offsets when Save or Quit opens its prompt
  (its save/options flows) [inferred: which quads]. Not the host pieces: HUD, edges and tab hints are off
  while System (0x0050A530) is set (`oot3d_native_ui_lifecycle_bridge_tests`).
- **Fix:** `TopScreenSystemPageRuntime` draws System as the centred pages: viewport (0, 40, 480, 320)
  before `PauseUi_Draw`, the page's own projection (the 0x0041EE1C upload is not widened during the System
  draw, `oot3d_native_a32_candidate_dispatch.cpp`), (0, 0, 480, 400) back for the scene pass after. Same
  placement (page X + 40; touch already used the centred layout), clipped to the page. Deviation from
  2.1.1, which kept the full width for its Mod Options button (not drawn here;
  `docs/OOT3D_TOPSCREEN_2_1_1_PORT.md`).
- **Side effects:** System's draws are now partial-viewport menu draws on deko3d/GL, like the centred
  pages: nearest sampling at integer scales; an untextured fill over the whole page would cover the whole
  screen (as Gear's fades do).
- Tests: `oot3d_top_screen_pause_transaction_tests` (the page viewport before the draw, the scene's after),
  `oot3d_top_screen_wide_items_runtime_tests` (a page not on top is not widened, Items wrapper unused),
  guards.
- **To check on the console:** from the pause menu open the System page (B on a page, or SELECT) and
  choose Save, then Quit: nothing at the left edge; the System page at the same place, its texts and
  buttons whole.

### File select, world textures and grass without pop-in (07/11, after test.10)
- **Reports (test.10):** the file-select texture still pops from plain to HD on later runs; right after
  loading into an area textures pop in; in Hyrule Field the grass pops in together with the textures.
- **File select** (videos `2026110714541100` frames 312-318, `2026110715172100` frames 258-262: the file
  cards are the game's cream art, then the pack's stone): the relocated bottom screen (cards, header,
  background) comes in the title scene's atmosphere layer, Scene domain (see "File select in
  widescreen"), so `PicaTextureIsMenuArt` never saw a menu draw: world path, decoded on sight behind the
  title scene's images, released after the upload, every start. No `menu pack` line before the first
  pause in logs18a/b/c; the first `resources (frame)` window (title and file select) has `pack images=36
  (at frame top 36)`, all native first. **Fix:** a piece of the relocated bottom screen
  (`GlRelocatedMenuDraw`: partial viewport, square-pixel orthographic, textured; the predicate the GL
  nearest sampling already used) is a menu draw too (`RelocatedMenuDraw`, `gfx_deko3d_pica_resources.cpp`):
  its textures resolve as HUD images (HUD worker, kept for the session, listed in `config/texture_pack_hud`,
  decoded at the title screen of the next start). First start: decoded on sight at the front of the HUD
  queue. Name entry and the version choice benefit too. `config/texture_pack_menu` = `0` turns it off with
  the pause pages. RAM: the file-select images stay for the session (3x cap, a few MiB).
- **World textures** (video `2026110714581200` frames 734-742: the market's walls and Link go from the
  game's art to the pack's during the fade-in; `2026110714541100` frames 438-442 the Temple of Time
  pedestal): world images were decoded only when a draw first asked, on one worker, behind the scene
  before's queued decodes (logs18c: 313 of 342 pack images at frame top). **Fix**, three parts:
  - *Scene lists* (`config/texture_pack_scenes`, `azahar_scene_image_list.h`): each world image a scene's
    draws ask for (or draw from the GPU, `NoteSceneImage`) is listed for that scene, `<scene> <hash> <w> <h>`
    (512 per scene, 16384 in all; lines of a pack no longer installed dropped at start). The game thread
    hands the scene over at each change through the render stream (`NoteScene`, in frame order); the
    listed images then decode on the world workers, now two (`kWorldDecodeWorkers`), so the first frames
    find them. Images a draw asks for go before those decoded ahead. The scene before's queued decodes are
    dropped at the change (a draw that still needs one asks again). `config/texture_pack_preload` = `0`:
    no lists, no preload. Split screen (11/30, `smallfixes`, english.11): player 2's draws are not
    listed (its scene is not player 1's, which `NoteScene` follows): its replay runs with
    `SetNativePicaSceneListing(false)` (`AzaharTextureRequest::Unlisted`, `PollOrQueue`'s `listed`,
    no `NoteSceneImage`; a pack image it uploaded is noted at player 1's next draw). Test:
    `oot3d_graphics_foundation_tests` (UnlistedDrawsAreNotListedForTheScene); guards.
  - *Hold* (`config/texture_pack_hold`, ms per scene, default 1000, `0`/`off` = never, at most 2500): in a
    scene's first 60 frames the renderer waits at frame start for the pack images of the world textures
    drawn native the frame before (`WaitForImages`, which moves them to the front), within the budget;
    the game follows once the frame queue is full, so the fade-in starts that much later. Covers first
    visits (no list yet). Only a scene the game entered with HD textures on: a change in the Video tab never
    holds (see "HD texture changes without a freeze").
  - *RAM:* images decoded ahead stay until their first draw uploads them (then released as every world
    image), those never drawn go at the next scene change, and no more are decoded while the unused ones
    hold 128 MiB (`kScenePreloadBudgetBytes`; a dungeon's whole list at 3x with mips is ~65 MiB).
    Nothing else stays resident; the list file is a few hundred KiB at most.
- **Grass:** it does not wait for HD images: `pica_grass_source.cpp` decodes the ground's native base level
  itself and `PicaGrassPlacements::Update` gates on that native observation. The lag is the placement
  build: one builder worker, built again at every visit (logs18c frame 7199: `queued 4`, `no result 60`
  entering Hyrule Field; other scenes 3-15), on the same service cores as the PNG decodes. **Fix:** the
  PC's placement disk cache on the Switch (`config/grass_placement_cache`, default on;
  `shadercache/grass_placements_v1`, at most 256 MiB / 96 files, least recently used out; one write per
  new ground, 2 s after its build, on the builder worker): a ground of an earlier visit or session loads
  instead of building. The key holds the geometry identity (guest addresses), so a scene loaded at other
  addresses builds again `[INFERENCE]`. The key also held the exact transform the first camera rounds (Hyrule
  Field was built again in 2 of 5 test.12 sessions): see "Grass at a scene's start".
- **Log** (`deko3d.txt`): `resources: ... scene lists on (config/texture_pack_preload), hold N ms per scene`;
  at each scene change and with the frame statistics `world pack (scene S left|now, F frames): first draws
  ready=R native=N; swapped at start=A later=L (pop-ins); hold W ms over H frames (T with images left);
  preload listed= queued= decoded= in ms (KiB) used= on GPU= unused= over budget=; on sight=, listed now=,
  dropped=`. `later` is the pop-ins left in view; `native` at a second visit should be near 0. Grass:
  `grass: placement cache on|off`, and the first `grass:` line ends `built B in X ms (longest M ms this
  session), loaded L in Y ms, written W`.
- Tests: `oot3d_azahar_texture_pack_tests` (`SceneImagesSeenOnceAreDecodedWhenTheSceneStarts`,
  `SceneChangesDropTheBacklogAndTheHoldWaitsForImagesOnScreen`; standalone build), `oot3d_texture_pack_scale_tests`
  (list format, damaged lines, limits, settings), `gl_widescreen_menu_policy_tests`
  (`FileSelectPiecesAreRelocatedMenuDrawsInEitherDomain`), `oot3d_grass_async_placement_builder_tests`
  (load/build split, limits), `oot3d_grass_switch_tests` (`Oot3dGrassPlacementCache`). No shader change:
  `deko3d.pack` unchanged.

### HD textures applied at once, also to the textures in view (`config/texture_pack_reresolve`, 08/11)
- **Report (test.12):** "texture settings, I don't think they apply in real time" (tried in an older run),
  and "does 2x/3x/4x work automatically based on the files available?".
- **Cause:** turning HD textures on, or choosing another "HD texture size", reconfigures the pack runtime,
  and any change of its configuration (the size cap included) throws the index away and scans the pack
  again (`AzaharTexturePackRuntime::Configure`: `mIndexReady = false`). The renderer applies the change at
  the top of a frame and retires every texture of the earlier settings; that same frame, every texture in
  view is made again and asks the runtime, whose index is not ready: the answer is `Pending` with no hash
  (`ResolveOrQueue`, `{Pending, 0U, nullptr}`). The texture kept hash 0; once the index was ready, the frame
  top's poll asked for hash 0, got `Missing`, and the texture was drawn native for good, until 30 s
  unused or the texture budget evicted it. So after "on" or another size, everything in view at the time
  stayed (or went back to) native; Link, the pause pages' art and anything drawn in every scene kept it
  across scene changes; only textures first drawn after the scan got pack images. Off worked (natives are
  made from the draw's bytes; pack images released after two frames). The HUD (UI renderer) was right: it
  resolves again at every pack generation, and the index's completion is one. The same race exists at
  start, for textures drawn before the first index is ready. In the code since the toggle came in
  (`1ea23809`, build 5, `0.1.1-test.1`).
- **Old logs:** the only live changes are `logs6/deko3d.txt:45` (`texture pack on (cap 2x)`) and
  `logs7/deko3d.txt:41` (`off (cap 3x)`), both build 5. `pack images=0` there before and after: no pack was
  installed yet (logs7 had the pack on from its start and also 0; from logs8 on the same title screen
  gives `pack images=36 … uploaded=13 MiB`), so those logs cannot show the bug. No later log has a live
  change.
- **Fix:** a texture made while the index is being built (`Pending` without a hash,
  `AzaharTextureResolveResult::NativeHashAvailable` false) is marked `PackUnindexed`: drawn native, never
  polled with hash 0, left out of the hold. The renderer asks `AzaharTexturePackRuntime::IndexReady()` once
  per frame until it is ready (after a change or at start), and from then on such a texture is made again at
  its next draw (`TexturePackEntryActionFor`: `Rebuild`), which resolves it with its hash and queues its
  image as a texture on screen. Cost: one more native decode per texture in view, once, when the scan ends.
- **A/B:** `config/texture_pack_reresolve` = `0` (read at start) gives the old behaviour back.
- **Log** (`deko3d.txt`), once per change, when it has taken effect on screen (no pack image of the earlier
  settings left; with HD textures on, the index ready and none of the textures drawn last frame still
  waiting for its image): `resources: texture pack change took effect (on|off, cap Nx) after T ms, F frames:
  index ready after I ms; resolved again at their draw R (made while the index was being built U, again once
  it was ready A); pack images uploaded P (M MiB), earlier ones released E; drawn last frame: X pack images,
  Y native (W waiting for their pack image)`. The same line with `start, ` for the configuration at start;
  `still incomplete` after 1800 frames, `superseded` when another change came first. Expected after "on" in
  a scene: `A` close to `U`, `X` most of the textures in view, `Y` those the pack has no image for. With
  `texture_pack_reresolve` = `0` the line still comes, with `A` 0 and the stuck textures in `Y`.
- **2x/3x/4x and the files:** "HD texture size" is a cap, not a choice of files: each PNG is decoded and,
  when wider or taller than native x N, reduced to native x N (`CappedReplacementSize`, applied after the
  decode in `DecodeReplacement`); a smaller file is used at its own size, never enlarged; No limit keeps
  every file's size. HUD and menu images stay at most 3x whatever the setting (`kUiTextureMaxScale`). The
  pack has one file per texture, so a bigger setting only shows more where the files are bigger: with the
  copy `shrink_texture_pack.py` writes by default (world and models at most 2x, HUD 3x), 3x, 4x and No
  limit draw the same world images as 2x (each change decodes them again: native in view for the scan
  and the decodes, then the same art). The test.12 logs point to that copy on the user's SD [INFERENCE]:
  the HUD's five images decode on the console in 1289 ms (`logs17/deko3d.txt:39`, `hud pack … ahead=5/5 in
  1289 ms (21888 KiB)`, the five at 3x) and 533 ms (`logs18a`), against 2.7 s for the 1080p files on the
  PC (0.24 s shrunk); `logs20a:49` decodes 26 in 1521 ms. The title screen's 36 pack images take 13 MiB
  (`logs20a:48`, the same since logs8) where its natives took about 3 MiB (`logs6:25` `live=3 MiB`
  without a pack): about 4x the bytes, i.e. 2x per side (a 3x file would give 9x at the 3x cap).
  Bigger world or model images need a copy made with
  `--world 3`/`--models 3` (or the 1080p pack itself) and, for 4x or No limit in dungeons, a larger
  `config/gl_texture_budget_mb`.
- Tests: `oot3d_texture_pack_scale_tests` (`ToggleCache`: the rule for textures made while indexing, the
  took-effect rule, the setting), `oot3d_azahar_texture_pack_tests`
  (`TexturesDrawnWhileThePackIndexesResolveOnceItIsReady`: pack.json is a FIFO, so the scan waits for the
  test; a resolve meanwhile has no hash, its poll after the scan answers Missing, the second resolve finds
  the image at the 2x cap, and again after a change to No limit at the file's size; standalone build). The
  renderer's wiring (`gfx_deko3d_pica_resources.cpp`, Switch only) is checked by compiling it; three guards.
- **Console check:** in Kokiri Forest, L3+R3 > Video: HD textures off, then on. Within a few seconds the
  ground, Link and the houses are the pack's again (before: native until another area), and `deko3d.txt`
  has `texture pack change took effect (on, cap 3x)` with `again once it was ready` > 0 and `W` 0. Then
  "HD texture size" 2x: the same line with `cap 2x`.

### HD texture size: only the sizes the pack has (`config/texture_pack_sizes`, 08/11)
- **Report (test.13):** "if we have 3x textures max, the setting shouldn't show 4." The cap only reduces
  (above), so a size above the pack's largest world/model image draws the same as that largest one.
- **What the user's SD has [INFERENCE]:** world at 2x, models at 3x (the default shrunk copy with the
  `--models 3` overlay copied over it). `logs21/deko3d.txt:695-712` toggles the cap with the same 21 pack
  images drawn: 1x `uploaded 21 (3 MiB)`, 2x `(6 MiB)`, 3x `(8 MiB)`, 4x and No limit `(8 MiB)`: some of
  them are bigger than 2x, none bigger than 3x (to the MiB). Menu textures are HUD images (3x whatever the
  cap), so the change comes from world/model images. The local copies (`textures-switch`,
  `textures-switch-models-3x`) measure 2x and 3x; the 1080p pack 32x (17 world images at 32x).
- **Measure (pack worker, `azahar_pack_scale.h`):** once the index is ready, the files the index uses,
  without the `UI` and `MAPS` folders (HUD and menu art, capped at 3x apart; the folders
  `shrink_texture_pack.py` treats as the HUD). The native size comes from the Azahar name,
  `tex1_<W>x<H>_<hash>_<fmt>_mip0.png`: a `mipN` file above 0 or a name that only `pack.json`'s
  `textures` map gives has none and is left out (counted). Each PNG's size is read from its IHDR header (24
  bytes, unbuffered, no decode). An image's scale is the smallest cap that keeps it whole,
  `max(ceil(W / w), ceil(H / h))`; the pack's is the largest.
- **Never before HD textures:** the measure runs one step at a time (plan, one folder listed, the record,
  16 headers) on the pack worker, and only while no decode is queued or running on any worker, no dump, no
  index, no scene list write (`ImageScaleScanRunnableLocked`); while the other workers decode, it looks
  again every 100 ms. A decode queued meanwhile waits for at most one step, on the pack worker only (the
  other world worker takes it). The index itself only copies the paths it found (about 2,000).
- **Remembered:** `config/texture_pack_sizes`, one line `<sum> <files> <bytes> <largest> <measured>`:
  the pack's fingerprint (every file below the folder, path and size, summed in any order) and the result.
  At the next start the folder is listed and, with the same fingerprint, the result is taken without
  reading a header. On the Switch the listing reads the sizes from the directory reads themselves
  (`fsDirRead`; a `stat` would open every file); elsewhere `std::filesystem`. A pack copied again at other
  sizes (same names) changes sizes, so it is measured again. A size cap change indexes the same folder
  again: the result stays (the menu does not flicker) and is not logged again; another folder, or HD
  textures off, forgets it until measured.
- **Menu:** 1x up to the largest (labelled `the largest in this pack`), No limit only when an image is
  larger than 4x (`No limit (up to Nx in this pack)`): the 2x copy offers 1x and 2x, the 1080p pack every
  size. A saved cap above the largest (or 0) shows the largest selected; choosing it again writes nothing,
  so `config/texture_pack_scale` keeps its value and its meaning. Before the first result, and with HD
  textures off, the five sizes as before. A cap of 5–7 under a larger pack stays "Custom".
- **Cost:** the index lists the same ~2,000 files in 1282 ms at start and 322–436 ms after a change
  (`logs21/deko3d.txt:27`, `:695-712`, `:760`, `:764`). The listing here is the same walk without the
  index work, and the first measure opens ~1,800 files [INFERENCE: about 0.5–1 ms each on the SD card, so
  1–2 s of the pack worker's idle time once per pack; later starts only list]. On the PC (WSL, ext4):
  2,009 files listed in 14 ms, 1,812 headers in 40 ms in all; remembered 20 ms; the 1080p pack 52 ms.
  Logged once per result: `resources: texture pack sizes: world and model images up to Nx native (M
  measured; left out: H HUD/menu in UI and MAPS, U without a native size in their name); R PNG headers read
  (B unreadable) | remembered in config/texture_pack_sizes; F files listed in L ms; ready T ms after the
  index, pack worker busy W ms`.
- **Shrink script:** not changed. A size recorded by it would describe one run: the `--models 3` overlay
  brings its own `pack.json` over the base copy's, and a cap is not the size the files reached, so the
  console would measure anyway; the record above makes later starts as quick.
- Tests: `oot3d_texture_pack_scale_tests` (`PackImageScales`: IHDR, names, mips, odd names, HUD
  folders, scale against `CappedReplacementSize`, plan with a mapped file twice, fingerprint, record;
  `ScaleMenu`: unknown, 1x/2x/3x/4x/32x packs, caps above the largest), `oot3d_azahar_texture_pack_tests`
  (`MeasuresThePacksLargestImageScaleAndRemembersIt`: 3x with a mip 1, a mapped name and an 8x HUD image
  left out; kept through a cap change; 0 when off; remembered at the next start; measured again after a
  file changed size; standalone build). Guards.
- **Console check:** L3+R3 > Video with HD textures on: "HD texture size" offers 1x, 2x, 3x on the SD
  above (3x labelled the largest), and `deko3d.txt` has `texture pack sizes: … up to 3x` once; the next
  start says `remembered`.
- **With HD textures off (user, 11/09, before 0.2.1):** the menu still offered 3x and 4x for a 2x pack,
  and dropped them once HD textures were on and the pack worker had measured. The Video tab now reads
  `config/texture_pack_sizes` once when it starts (`ReadPackScaleRecord`) and offers the sizes of this
  start's measure, else the remembered one, else all of them (`TexturePackMenuLargest`,
  `azahar_pack_scale.h`). The remembered record is not checked against the pack's fingerprint there (that
  needs the listing the worker does): a pack swapped while HD textures are off shows the old sizes until
  HD textures are on and the worker measures it. Test `RememberedSizes`; guards "size menu".

### HD texture changes without a freeze (08/11, test.13 logs21)
- **Report (Perf21 §3):** each change of HD textures in L3+R3 > Video (on, off, another size; off at another
  size too) gave a burst of 5–15 game-thread frames 23–87 ms above guest time: the Forest Temple at
  39768–44676 (11 bursts for 12 changes, `hitches.txt:1528-1687`; changes `deko3d.txt:641-716`), the
  meadow at 46854–48685 (8 bursts for 8 changes, `hitches.txt:1729-1869`; changes `deko3d.txt:758-793`).
  Each burst opens with one 128–171 ms frame whose game time is its guest time (the render thread's change
  frame). One frame took 613 ms (`hitches.txt:1735`).
- **Causes, from the logs:**
  - *HUD textures resolved again on the game thread.* `ui_prepare` (game thread,
    `N64UiFast3dRenderer::PrepareTextures`) is 0.002–0.5 ms per frame without a change and 2.6–8.3 ms per frame
    averaged over the 150-frame windows holding the changes (`perf.txt:2121,2128,2142,2149,2163,2289-2338`):
    [INFERENCE: that is the 25–50 ms extra of the burst frames]. Every change bumps the pack's generation twice (at the change and when
    the index is ready); each bump made the UI renderer resolve every HUD texture again in one call: read
    it from guest memory, decode it, identify it in the pack (Azahar's legacy hash for Henriko's pack:
    flip and hash the decoded pixels). Those whose image was still decoding (the HUD worker decodes the 27
    HUD images again: `hud pack … 27/27 in 2462 ms`, `deko3d.txt:788`) came back with only the game's
    pixels, were held, and held textures were polled at every call for up to 30 calls, although they
    still had an earlier texture drawing. With the pack off the runtime answered Pending until the index
    (the pack is indexed when off too [INFERENCE: as long as an index on, 322–436 ms]), so off did the same.
  - *The scene hold re-armed by the change.* The hold follows the runtime's scene serial only while the
    pack is on; the meadow was entered with it off, so turning it on looked like a scene start
    (`deko3d.txt:758-759`: `texture pack on`, then the scene before logged as left) and held 558 ms in one
    frame (`deko3d.txt:790` `hold 558 ms over 1 frames`; `perf.txt:2289`): the 613 ms frame.
  - *The render thread resolved the whole view at once,* at the change and again at the index (62–86
    textures: `resolved again at their draw 62`, `deko3d.txt:695-712,760`): decode, identify, upload each.
    That is the first frame of each burst [INFERENCE: the change frame's 128–171 ms has game time ≈
    guest time, i.e. the game thread waited for the render thread].
  - Not the cause: the index runs on the pack worker with the lock taken only to publish; the image
    scale measure (`texture_pack_sizes`) runs only when every pack worker is idle and is not in test.13.
- **Change:**
  - *HUD (`oot3d_n64_ui_renderer.cpp`):* after a new revision a texture that draws already keeps drawing
    and is resolved again at most `kUiResolvesPerPrepare` (6) per call together with the provisional
    polls; while only the game's pixels stand in for its replacement it keeps its earlier texture and is
    polled every `kUiProvisionalPollInterval` (8) calls, round robin, instead of being held and polled at
    every call. First sights (nothing drawn yet) behave as before (held up to `kUiHoldPolls`). Off: ~30
    HUD textures are back to the game's art in ~5 calls (one each frame).
  - *Runtime:* with HD textures off (and no dump) `ResolveOrQueue` answers Disabled at once, also while
    the index is built; the hash for authoring comes once it is.
  - *Render thread (`gfx_deko3d_pica_resources.cpp`):* at most `kTexturePackRebuildsPerFrame` (6) textures
    a frame are resolved again after a change (`TexturePackRebuildBudget`); the others keep drawing their
    native texture or the earlier cap's pack image until a later frame (they count as waiting, so `took
    effect` comes after them). Pack images still upload within 16 MiB a frame. Turning the pack off is not
    spread: from that frame on no pack image is drawn and natives are made from the draw's bytes, as before.
  - *Hold:* a settings change sets the hold budget to 0 and follows a scene entered while the pack was
    off without one (`TexturePackSceneHoldMicros`); only a scene the game entered with the pack on holds.
- **Counters:** the change's line gains `draws kept on their earlier texture for a later frame D (F
  frames at the budget of 6), longest render frame start S ms; game thread: longest frame G ms, longest HUD
  texture preparation P ms`. G is from one UI submission to the next on the game thread (waits for the
  render thread included), P its `PrepareTextures` time (`TexturePackChangeGameWatch`, from the change to
  its line). The UI renderer's `deferred_resolves` counts what calls left for later.
- **Expected on the console** [INFERENCE]: P ≤ ~6 ms (six resolves of ~1 ms), G ≤ ~50 ms, no frame held
  by the change; the swap takes a few frames more (62 textures at 6 a frame: 11 frames).
- Tests: `oot3d_n64_ui_renderer_tests` (`TestRevisionResolvesAreSpread`: 20 HUD textures, on: six per call,
  never held, never more than six; off: all within four calls; `TestHeldFirstDraws`: a drawing texture is
  polled every 8 calls), `oot3d_texture_pack_scale_tests` (`PackChangeSpread`: 62 resolves in 11 frames,
  the hold rule, the game-thread watch), `oot3d_azahar_texture_pack_tests`
  (`TexturesDrawnWhileThePackIndexesResolveOnceItIsReady`: off while indexing answers Disabled at once).
  Five guards; three existing guards' patterns follow the new code.
- **Console check:** in a field, L3+R3 > Video: HD textures off, on, then 2x and 3x. No stall; `deko3d.txt`
  `texture pack change took effect` lines show `game thread: longest frame` under ~50 ms and `longest HUD
  texture preparation` a few ms, and no `hold` in the next `world pack` line.

### HD texture changes: the HUD without decodes (08/11, test.14 logs22/22a)
- **Report (Perf22 §3, §7):** test.14 removed the hold, but each change still stuttered for about half a
  second, with audio repeats (~35 conceal events, ~1 s over seven changes): after every change, every 4th
  frame the game thread took 66–108 ms with ~20 ms of guest time, for 20–45 frames
  (`logs22a/hitches.txt:805-944`, e.g. 18841, 18845, 18849, 18854, 18858, 18862: 71–77 ms game, 19–24 ms guest;
  `logs22/hitches.txt:15-67`). The change lines give `game thread: longest frame` 59–112 ms
  (`logs22a/deko3d.txt:350-382`, `logs22/deko3d.txt:103`); render frame starts stayed ≤ 33 ms. The line's tail
  (`longest HUD texture preparation`) was lost: `Log()` formatted into 512 bytes (the lines are 511
  characters).
- **Cause [INFERENCE from the code and the cadence]:** the HUD's polls and refreshes decoded.
  - The TopScreen HUD calls `PrepareTextures` twice per frame (GameplayHud and TouchControls,
    `oot3d_native_a32_window_frame.cpp`), so its budget of 6 resolves per call is 12 per frame, and the
    provisional polls (every 8 calls per texture, all polled together after a change) come every 4 frames:
    the cadence of the spikes.
  - Each resolve read the texture from guest memory, **decoded it** (`DecodePicaTextureRgba8`), hashed the
    decode for Azahar's legacy identity (Henriko's pack) and, once ready, **copied** the 3x pack image into
    the pixels handed to the renderer. Measured on the PC (Ryzen 7 3700X, `-O2`, one core): decode of a
    256x256 ETC1A4 2.1 ms, 512x256 ETC1A4 6.3 ms, 512x512 ETC1 6.1 ms, 512x512 A8 4.5 ms; legacy hash 0.4–1.2 ms; copy of a 3x image 0.2–1.2
    ms. The A57 at 1020 MHz is several times slower [INFERENCE]: a few such resolves make the 45–85 ms.
  - `ui_prepare` 2.7–3.3 ms per frame in the change windows against 0.24–0.5 normally, and `ui_submit`
    3.3–4.2: the preparation is the growth.
  - Not the cause: render frame starts stay ≤ 33 ms (the world's re-resolves are spread); the pack lock is held
    only briefly by the game thread's resolves.
  - HUD first sights waited up to 702 ms (`hud pack … ahead=11/28 … first sight=3`, menu 684 ms,
    `logs22a/deko3d.txt:373-374`): every change, even of the size only, dropped the HUD images, and the HUD
    worker decoded them all again.
- **Change:**
  - *Identity cache (`oot3d_native_ui_texture_provider`):* the decode of each HUD texture and its legacy hash
    are kept by its encoded bytes (their modern Azahar hash) and shape, at most 64 MiB, least recently used
    first. A texture resolved again (a change, a poll, a hold) is read from guest memory and hashed (CityHash
    of the encoded base level), not decoded; the source gets both hashes (`modern_hash`, `legacy_hash` →
    `AzaharTextureRequest::KnownModernHash`/`KnownLegacyHash`), so the pack hashes nothing either. Only a
    texture's first resolve decodes (as before the change).
  - *No copies:* `UiTexturePixels::shared_rgba8` hands the pack image, the HD stand-in or the cached decode
    to the renderer without copying (`Data()`).
  - *Budget:* besides the 6 per call, the deferrable resolves stop once a call has spent
    `kUiResolveTimeBudget` (1.5 ms).
  - *HUD images kept across a size change:* they are reduced to 3x whatever the size
    (`kUiTextureMaxScale`); `Configure` keeps them when only the cap changes (`mUiValidFromGeneration`).
    Off clears them, as before.
  - *`Log()`:* a 1024-byte stack buffer; a longer line formats again into a string of its length
    (`gfx_deko3d_log_line.h`). The queue held a string per line already: no new allocation for lines that fit.
- **Counters (the change's line, now whole):** `game thread: N frames, longest frame G ms, longest HUD texture
  preparation P ms (K frames over 4.0 ms), HUD textures resolved R (decoded D)`. P is the HUD preparation of
  one frame including the ahead requests; K counts frames over `kTexturePackChangeGamePrepareBudgetMicros`;
  D > 0 means the identity cache missed (a texture first seen, or evicted). The provider's
  `identity_hits`/`identity_decodes`/`identity_evictions` count the same.
- **Expected on the console** [INFERENCE]: P ≤ 3–4 ms and K = 0 for changes of textures seen before, D = 0,
  G close to a normal frame; HUD and menu textures drawn with their pack image at once after a size change.
  Off still draws the world's natives from that frame on; the HUD's game art comes back within a few
  frames, from the cache.
- Tests: `oot3d_native_ui_texture_provider_tests` (identity cache: the second resolve of the same bytes is not
  decoded, gets both hashes, shares the pixels; other bytes are decoded), `oot3d_azahar_texture_pack_tests`
  (`CapsHudTexturesAtThreeTimesWithoutMipmaps`: a cap change keeps the HUD image, ready with no decode; known
  hashes), `oot3d_texture_pack_scale_tests` (`PackChangeSpread`: the budget counters; `LogLines`: lines at,
  over and far over 1024 bytes kept whole), `oot3d_n64_ui_renderer_tests`. Five guards; two existing guards
  follow the new code.
- **Console check:** in a field, L3+R3 > Video: HD textures 3x, 2x, 3x, off, on. No stutter; each `texture
  pack change took effect` line in `deko3d.txt` ends with `HUD textures resolved R (decoded 0)` and `0 frames
  over 4.0 ms`; the HUD keeps its pack art through the size changes; `hitches.txt` has no frames with game time
  40+ ms over guest time.

### HD texture size changes: nothing on the game thread, the index kept (08/11, test.15 logs23)
- **Report (Perf23 §3):** with the HUD fixed (`decoded 0` on every line), 9 of 10 size changes still made one
  game-thread frame of 117–157 ms (`texture pack change … game thread: … longest frame 117.0–156.7 ms`,
  `logs23/deko3d.txt:310-353`; hitches `logs23/hitches.txt:313-510`), then 0.3–0.5 s of 30–67 ms frames, and
  1–4 audio concealments per change (`conceal_events` 45 → 67 over the ten, `min_queued` 267–396 against
  ~3,300; `perf.txt:751-849`). Every change also queued the scene's whole list again: `decoded=825` =
  11 × 75.
- **Where the game thread was:**
  - *Not in the guest:* the hitch lines show `game_ms` 21–22, but `game_ms` is the frame before:
    `oot3d_native_a32_window_frame.cpp` computes the busy time of the previous host frame at the next frame's
    start and hands it to the render thread, whose hitch sample prints it with the present that follows
    (`busyMs = frameMs - waitMs` of `previous.Start`…`presentationTime`). The long frame's own time comes with
    the next present, which was not a hitch. So the game thread may well have been busy, not blocked.
  - *Not the HUD:* `longest HUD texture preparation` 5.6–18.6 ms on those lines, all from the identity cache.
  - *In the Video tab* [INFERENCE from the code; no counter split it]: the tab is drawn by
    `gui->StartDraw()` on the game thread, and a size change saved there: `create_directories`, rewriting
    `config/texture_pack` (even when unchanged), writing or removing `config/texture_pack_scale`, and probing
    the pack folder (`is_directory`). SD writes measured 10–60 ms each elsewhere (`perf_writer_ms`): two of
    them and the probes make the 100–130 ms the frame had beyond its usual work; change 10 (46 ms) had quick
    writes.
  - *Behind the render thread:* `longest render frame start` 17.7–53.8 ms on the change frames (only 1.2 at
    start): the change frame's apply (`Configure`), the release of ~56 pack images at once (`earlier ones
    released 56`) and the uploads. A render frame that long makes the game thread wait at its next
    submission [INFERENCE]. The new detail line splits it.
  - Ruled out by the code: the index (pack worker; the lock is only taken to publish), `Publish` (three atomics),
    the HUD's revision (lock-free), `texture_pack_sizes` (written on the pack worker).
- **Change:**
  - *Settings writer (`fast/oot3d/config_writer.h`):* every file of the Video tab (video settings, overlay,
    performance clocks, draw distance, HD textures, grass ×4, lighting) is written on one service thread; the
    tab only queues the write (a newer write of the same file replaces a queued one) and publishes the value
    as before. The pack folder is probed there too. A failed write still shows "Could not write config/…"
    (`ConfigWriter::Failed`). Queued writes are done before the writer ends.
  - *Index kept on a size change (`AzaharTexturePackRuntime::Configure`):* with the pack on before and after
    and only the cap different, the runtime keeps its index, HUD images and HUD revision (`UiRevision`, now
    the HUD provider's revision; only HD textures on/off, another folder or a rebuilt index bump it). World
    images of the old cap are dropped (generation).
  - *Only the images that change:* each world image's PNG size is kept at its decode
    (`AzaharTextureReplacement::SourceWidth/SourceHeight`). A size change queues again only the scene's listed
    images the new cap draws at another size (`TexturePackCapChangesImage`); the others are decoded when drawn.
    The renderer keeps every pack image the new cap draws at the same size, the HUD/menu images, and natives
    without a pack image (their epoch is moved on), so they are neither released nor uploaded again.
  - *Releases spread:* at most `kTextureReleasesPerFrame` (12) textures are destroyed a frame (retired ones and
    pack images of earlier settings).
  - *Off* is as before: the world draws its natives from that frame on.
- **Counters** (a second line after each change, `texture pack change detail`): `size only, index kept` or
  `HD textures on or off`; pack images and natives kept; scene images decoded again and left; render frame
  start parts (apply, releases, uploads, longest each); settings files written off the game thread (count,
  failures, longest); and the audio stream's concealments during the change. With the main line's `game
  thread: … longest frame G ms`, G near a normal frame and `conceal events … 0` show that no game-thread frame
  drained the audio queue (~3,300 frames: about 70 ms at the 48 kHz device rate, 100 ms at the DSP's 32,728 Hz).
- **Expected on the console** [INFERENCE]: a size change has G ≈ 20–35 ms, render frame start parts of a few
  ms, `decoded again` only for images whose size differs (for the user's pack, 2x ↔ 3x: the 3x model images),
  0 concealments; the settings file writes show their 10–60 ms on the writer instead.
- Tests: `oot3d_texture_pack_scale_tests` (`SettingsWriter`: Submit does not wait, a newer write of a file
  replaces the queued one, failures per file, a queued write done before the writer ends; `CapChanges`: which
  images a cap change changes, concealments during a change), `oot3d_azahar_texture_pack_tests`
  (`ASizeChangeKeepsTheIndexAndDecodesOnlyTheImagesItChanges`: 3x→2x keeps the index and HUD revision and
  queues 1 of 3 scene images, 2x→1x 2 of 3; off bumps the HUD revision; and
  `TexturesDrawnWhileThePackIndexesResolveOnceItIsReady`, whose No limit step now keeps the index). Six new
  guards; five existing guards follow the writer and the frame-start timing.
- **Console check:** in Kokiri, L3+R3 > Video: HD texture size 2x, 1x, 3x, 2x. No stall or sound repeat; each
  change gives `texture pack change took effect` with `game thread: … longest frame` near 33 ms and a `detail`
  line `size only, index kept … audio conceal events during the change 0`.

### HUD against the mod's screenshots (07/11, test.9 report)
- **Report:** two images (`2026110713043700-…` and `2026110713045100-…`), "the normal looks better but
  they still don't look quite like the images from the mod website" (GameBanana 695893, Kokiri Forest
  `ss05`, Epona `ss06`). `…043700` is the Normal layout (B and A in a row, X/Y/ZR/ZL cluster, bomb on ZR),
  `…045100` Restoration (X/Y/A/B diamond, no ZR/ZL lanes). `logs17/topscreen_import.txt`: 3.2.2
  downloaded (status 200, SHA-256 `d07f5ae7…`), HD UI atlas and both HD images installed.
- **What differs, and why:**
  - *Scale:* the mod's screenshots are at HUD scale ~0.70 (1.85 px per HUD unit on a 640-pixel-high
    image: X-to-ZL 91 px for 48 units, heart pitch 21 px); the Switch default is 0.90
    (`config/topscreen_ui.switch.json`, the mod's own default), 2.71 px per unit on 720p (Y-to-ZR
    130 px). Setting: L3+R3 > HUD > HUD scale (0.70 or 0.75 for the screenshots' look).
  - *Default now 0.75 (hudscale75):* `config/topscreen_ui.switch.json` (staged as
    `config/topscreen_ui.json`) and the Switch code default when no config exists
    (`kTopScreenHudScaleDefault`, `#ifdef __SWITCH__`; PC stays 0.80) are 0.75. The menu has no
    reset-to-default. The release zip ships the author's reference `config/topscreen_ui.json`
    (`release-fork.sh` copies `$reference/config/*`), which must say 0.75 too. An existing install
    keeps its saved scale (0.90 or whatever it chose): the in-app updater never writes `config/`
    (`oot3d_update_release.cpp` protected roots). Only extracting the release zip by hand over the
    install replaces `config/topscreen_ui.json` (and every other HUD setting in it); the menu changes
    the scale at any time. Guards: `hudscale75` in `tests/switch/test_bug_guards.py`.
  - *Labels under icons:* the X/Y/B/ZR/ZL labels and the item icons were both layer 13 and the icons
    came after, so a larger icon covered its label (the bomb over the R of ZR, the bow over Y); on the
    mod's screenshots the labels are on top. Now `kTopScreenButtonLabelLayer` (14) puts them over the
    icons (`oot3d_top_screen_hud_touch_tests` `TestLabelsOverItemIcons`).
  - *Item icons and counts:* the player's texture pack (Henriko's `icon_item_menu00`, `num_all00`); the
    mod has no images for them and its screenshots show the game's own. Larger, rounder art.
  - *Hearts, magic meter, B and View/Back:* the pack's `menu_top_parts00` (`BB00B25B…`) wins over the
    mod's image of the same name; both are the same art (the mod's is Henriko's with the View/Back
    captions kept), so hearts look the same either way.
  - *Circles, D-pad cross, labels:* the mod's HD UI atlas, as on `ss05` (translucent disc, 20% black:
    hard to see on a dark scene). D-pad left/right items: the Switch D-pad maps boots (adult) and
    boomerang/slingshot (child), shown only when owned; `ss05` shows sticks and nuts.
  - *Perf overlay:* the FPS lines are drawn over the hearts in both images.
  - Upscaling and OC do not touch the HUD (the UI renderer draws at the output resolution).

### Toon and per-pixel lighting (deko3d): L3+R3 > Video > Lighting (`config/lighting`, per-pixel by default since 0.2.3)
- **Switch:** `sdmc:/switch/oot3dre/config/lighting`, first word `native` (or `off`), `toon` or `perpixel`;
  absent, empty or anything else = per-pixel (the default since 0.2.3, the user's call on 11/12: whatever
  lags with per-pixel lags with native too; before 0.2.3 no file meant native, so players who had chosen
  Native get per-pixel once and choose Native again, which now writes `native`; choosing Per-pixel
  removes the file). **The model lives in the graphics settings**
  (one source of truth, the one Lighting > Scene lights reads): per-pixel *is* the Modern lighting model
  (`Effects.SurfaceLighting` PerPixel, validated to PerPixelPbr), toon is `Effects.Toon` PicaMaterial,
  off is Native (`Deko3d::WithLightingMode` / `LightingModeOf`). At start deko3d reports the
  `NativeSurfaceLighting` capability (available when `deko3d.pack` loaded) and applies the file to the
  settings; a mode moves an Authentic preset to Custom (the Switch starts from the Custom preset anyway:
  no settings file, no F2 override). The Video tab's "Lighting" combo (Native, Toon bands, Per-pixel (Modern model, default)) applies the model and writes the file; the renderer reads the model and the
  scene environment from `SnapshotForRendering()` each frame. Off: the variant code is not reached
  (`ResolvePicaProgram` checks the mode once per draw), the native shader keys and the pack's existing
  entries are unchanged, and nothing new runs on the game thread.
- **Kokiri performance, 12/06:** the reporter's current newer build showed about 30 new pictures/s
  with either interface, versus about 60 in 0.2.0. The captured newer trace stayed at 60 Hz/normal
  simulation speed but dropped every in-between image; `split_lock30=0`, Step GPU about 25.6 ms.
  The reporter then changed the newer build to Native lighting and reported about 60 at the same
  spot. This identifies the optional per-pixel workload as the limiting factor in that comparison,
  not the earlier Saria-only sample. The Native result is user-reported FPS; no newer Native GPU
  timing was captured. Keep the reporter's Native preference; do not restore an older Per-pixel
  backup over it. This is a diagnostic finding, not a measured per-pixel optimization gain.
- **Toon:** upstream's Toon "PICA material" banding (`pica_toon_shader.cpp`, default style: 4 bands,
  shadow tint, rim) as a text mutation of the draw's GLSL 4.3 fragment text: the toon declarations
  (constants baked in, no extra uniform block) before `main()` and one banding line before the depth.
  Only opaque scene draws that test and write depth and write RGB (`ClassifyPicaToonDraw`); the vertex
  stage stays native. Meant to fit at 60 fps at stock clocks.
- **Per-pixel:** a trimmed copy of upstream's per-pixel surface lighting: the draw's native lights,
  ambient, the sun (scene and environment directionals), at most 4 scene point lights (Navi, fairies,
  flames; the first 4 the selector keeps) and the baked-surface branch (outdoor vertex colour
  redistributed by the light, a horizontal face keeps its native colour), plus upstream's rim light and
  the environment's fog contribution. No placed lights, water optics, GI or shadows. Admission is
  upstream's (`surfaceCandidate`: scene domain, world layer, perspective, relightable appearance, a typed
  surface vertex program). The vertex variant adds upstream's surface normal and tint outputs
  (`BuildPicaVertexSurfaceShader`, locations 9 and 10); the fragment variant reads upstream's 2992-byte
  `PicaSurfaceLighting` block, member for member, bound at fragment slot **5** instead of upstream's 16
  (deko3d has 0-15; slot 4 is the PICA fragment uniforms). The block is built per draw on the render
  thread (`BuildPicaSurfaceLightingUniforms`, `TrimSurfaceLighting`, then `AssignPicaSurfaceRim` on the
  draws `PicaDrawReceivesRimLight` admits) and streamed like the PICA uniforms (an equal block is bound
  again). The release profiles (`runtime/triaevum_resources/environments/`) ship inside `resources.o2r`
  (`environments/`, `scripts/switch/stage-product.sh`) and are read from it only while the Modern model
  is on under deko3d (`SceneEnvironmentRuntime::SetDefaultsReader`). Nothing ties it to `config/fps60`:
  it runs at 30 or 60 fps. **Kept native for cost:** draws that write no depth (`PerPixelCostAdmits`;
  the blend flag alone does not exclude a draw: the game blends most solid geometry, and the first
  version of this rule left per-pixel 0 lit draws in logs14), in both modes, draws whose base
  fragment program spills (none in the pack now; their variants would spill too), and under per-pixel
  the draws that fell back to the parametric (uber) program because the pack lacks their text
  (`RefuseLightingBase`, logs26: see "Forest Temple and Phantom Ganon frame drops"). The Scene lights tab says so. Every
  optional term (native lights, points, directionals, rim) sits behind its own uniform branch, and the
  shipped profiles' blocks use a specialized path variant (see "Cheaper per-pixel lighting").
- **Lighting > Scene lights under per-pixel (0.1.2-test.2 said "needs the Modern lighting model"):**
  active by one rule (`SceneEnvironmentActive`: capability, Modern model, not Authentic, no native
  override). Live through the published environment: Use scene environment, Preserve scene
  brightness, ambient colour and intensity, native scene direct, local and ambient contributions,
  native fog contribution, rim light (all its controls), key and fill lights (colour, intensity,
  direction modes), and the Navi / fairy / flame / architecture point-light groups (on, intensity,
  radius, tint; at most 4 per surface, said in the tab). Marked unavailable on the Switch renderer:
  placed lights (kept in the profile, not drawn) and shadows (caster faces). No other reachable Switch
  menu names the lighting model (the built-in Lighting & GI / Shadows panels are not in L3+R3).
- **Variants come from the pack:** a variant is the deterministic mutation of the text the native draw
  uses (specialized or parametric), looked up by its own `ShaderTextKey`. Offline,
  `oot3d_deko3d_lighting_variants` (the console's own mutation code) writes the toon and per-pixel
  variants (the three per-pixel paths) of every known fragment text and `tools/oot3d/deko3d_shader_pack.py --lighting-variants
  <tool>` compiles them with the other texts. A variant the pack lacks is recorded like any missing
  stage (`logs/deko3d_shaders/{vert,frag}_<key>.glsl`) and that draw keeps both native shaders (never
  a mixed pair). The per-pixel **vertex** variant depends on the draw's vertex hooks, which exist only
  at run time: the first per-pixel run records it (one title vertex program, a few skinning layouts),
  `deko3d_shader_pack.py --glsl logs/deko3d_shaders --pack deko3d.pack -o deko3d.pack` adds it, and the
  second run draws per-pixel. Both mutations are idempotent, so recorded variant texts can go back
  through the tool unchanged.
- **Pack (06/11, lighting3: reference p7b + six bases + console-missing):** 288 fragment texts, 288 toon
  and 288 per-pixel variants, 0 uam failures, **no stage uses scratch** (before: 3 per kind at 4096
  bytes per warp, 105-106 GPRs); 14.5 MB merged. Bases: the parametric (uber) programs no longer copy
  their TEV and lighting programs into locals (the lighting copy's light table, indexed by the light
  loop, went to scratch) and pick TEV sources/operands with if chains; lit 105 → 73 GPRs, unlit 97 →
  65; same output (lavapipe comparison of both texts over random uniform blocks, bit for bit). The
  sixth base is the lit family without lookup tables, which the console recorded in the Forest Temple
  as `frag_08743ed174a0fce1` (now `frag_251773f35edd5102`, dumped by `oot3d_deko3d_parametric_glsl_dump`):
  drop the old file from `console-missing/`. Specialized texts are unchanged (their keys are the
  reference pack's; fingerprints in `oot3d_native_pica_program_descriptor_tests`).
- **Log (`logs/deko3d.txt`):** `lighting: mode <off|toon|perpixel> (config/lighting)` at start and on
  each change, and with every `programs (frame)` line while a mode is on (or was):
  `lighting (frame): mode=… variants found=… missing=… unsupported=…; draws lit=… native=…
  ineligible=… (spilling base=… parametric base=… no depth write=…)` (variants: distinct shaders resolved; draws: cumulative),
  then `per frame lit opaque=… translucent=… points 0/1/2/3/4=… rim=… paths g/e/b=… px=…M | avg of N …` (lit draws of the
  last frame, then the average since the previous line; points: per-pixel draws by scene point lights; paths:
  per-pixel draws and their pixels by fragment variant path, generic/environment/baked).
  `programs (frame)` ends with `per frame spill=D/L px=P/LP M parametric=… normal=… | avg of N …`: draws
  and lit draws by base fragment program class (spilling, parametric, specialized) and their pixels
  (viewport inside scissor, millions; an upper bound). `missing` > 0 means the pack did not cover the
  scene: the texts are in `logs/deko3d_shaders/`.
- **Expected cost [not measured]:** game thread 0 (the per-draw work runs in `SubmitPicaDraw` on the
  render thread; only the rare dependency flushes run it on core 0). Toon: about 0.2-0.5 ms of GPU per
  frame at the 2.25x floor. Per-pixel: about 1-2.5 ms of GPU per frame, plus about 0.3-0.8 ms of render
  thread (the block per lit draw, 3 KB streamed each). Measure: `busy_ms` in the `dkperf` lines of
  `logs/perf.txt` and `rt_ms_*`, same scene and save, mode off against on.
- **Forest Temple room 8 (lighting3) [expected, not measured]:** before, 16.7 ms `busy_ms` off and 38.4
  ms per-pixel at 60 fps / 2.25x, against 10-11 ms off in rooms 0-2: its large surfaces are drawn by the
  parametric lit program (105 GPRs, scratch), and per-pixel added its spilling variant. Now that program
  has 73 GPRs and no scratch (about 1.4x the warps per SM): off should fall toward the 11-13 ms of
  other rooms, per-pixel to off + 1-4 ms (the rooms 0-2 increment). Check in room 8, off then per-pixel:
  `programs (frame)` `parametric=` draws and `px=` (who pays), `spill=0/0`, `missing=0` once the pack
  holds the new texts, `lighting (frame)` `translucent=0` and `spilling base=0`, then `busy_ms`.
- Code: `gfx_deko3d_lighting.{h,cpp}` (mode, mutations, lookup and fallback), `gfx_deko3d.cpp`
  (`ApplyPicaLighting`, `BuildSurfaceLighting`), `gfx_deko3d_pica_draw.cpp` (binding),
  `tools/oot3d/deko3d_lighting_variants.cpp`. Host tests `oot3d_deko3d_lighting_tests` (config, both
  mutations stable/idempotent/only the intended lines, off = native, lookup and fallback, block layout
  against upstream's and binding); guards in `tests/switch/test_bug_guards.py`.

### ZCULL on deko3d (`config/deko3d_zcull`, 07/11, off by default)
- **Default unchanged:** the queue keeps `DkQueueFlags_DisableZcull` ("lost tiles of decals in Aurora's
  renderer"). With `sdmc:/switch/oot3dre/config/deko3d_zcull` present (content ignored) it is created without
  it; deko3d then allocates the channel's ZCULL context and configures the region per depth target
  (`gfx_deko3d_device.cpp`). Log at start: `deko3d: zcull on (config/deko3d_zcull)` / `deko3d: zcull off`.
- **How the game resets depth:** it never clears or fills it (`fills=0 clears=0` in every logs15 line), so the
  reset is a draw. Which draw cannot be read from the code; a new `logs/deko3d.txt` line, written with the
  `programs` line in both modes, measures it:
  `depth (frame): zcull=0 per frame always=N full=N fragdepth=N first none/full/partial/tested=... | avg of N ...`
  - `always`: depth-writing draws that pass every fragment (compare ALWAYS or test off); `full`: those
    covering the whole target.
  - `first`: frames by the kind of their first depth-writing draw. `first ... full` near 1.00 means the reset
    is a full-target ALWAYS draw; then turning it into a real `dkCmdBufClearDepthStencil` (what ZCULL needs to
    start from a known state: deko3d updates ZCULL on `ZcullClearDepth` in its clear) is the next step. It is
    not done yet: a clear is only identical if that draw writes one constant depth everywhere, which the
    counters cannot show.
  - `fragdepth`: depth-tested draws whose program writes `gl_FragDepth`
    (`PicaDrawWritesFragDepth`, the generator's rule: anything but z-buffering with scale -1 and offset 0;
    decals with a depth offset). **Likely cause of the lost decal tiles** [inference]: deko3d 0.5 writes
    `ZcullTestMask = 0` once and never changes it, while Mesa's nvc0 sets `ZCULL_TEST_MASK = 0x11` for
    programs that write depth; ZCULL then tests such a decal at its raster depth, not the depth it writes.
- **Stats:** with ZCULL on, `dkperf` gains `zcull_stats=a/b/c/d`: deko3d's `DkCounter_ZcullStats` (the four
  raw hardware counters ZcullStats0-3), reset at each frame top and reported at frame end, averaged per
  frame. deko3d does not document their meaning: compare runs; all zero means ZCULL rejected nothing.
  Every `dkperf` line also has `zcull=0|1`.
- Saving: 0 to −1 ms per frame [estimate; nfsmw-nx measured about 2 ms]. Without a clear, ZCULL may start
  each frame unknown and cull little.
- Tests: `oot3d_deko3d_backend_tests` (`TestDepthBreakdown`; `TestFrameBreakdown` was never called and now
  is); guard "ZCULL: off unless config/deko3d_zcull exists".
- Console check (1 minute each): (a) without the file, Forest Temple room 8: `logs/deko3d.txt` `depth` line
  says how depth is reset. (b) Create the file, restart, same room: `deko3d: zcull on` in deko3d.txt, `dkperf
  zcull=1 zcull_stats=...` and `scene_ms` against (a); look at decals (floor markings, shadows' blobs,
  Deku Tree spider webs) for missing square tiles. Delete the file if any tile is missing.
- **Decals with ZCULL on (07/11, depthclear):** since deko3d cannot set `ZcullTestMask`, every draw whose
  program writes `gl_FragDepth` and tests or writes depth is wrapped in two ZCULL invalidations
  (`dkCmdBufBarrier(None, DkInvalidateFlags_Zcull)` = `InvalidateZcullNoWfi`, in order, no wait): ZCULL
  cannot reject the decal by its raster depth, nor keep a view of the tiles that the decal's written depth
  made wrong. The cost [inference]: ZCULL culls little or nothing after the frame's first such draw until the
  next depth clear (`config/deko3d_clear_draw`). `dkperf zcull_invalidates=` counts them per frame. Restored save states
  already invalidated ZCULL (`WriteTarget`); a change of depth target invalidates it in deko3d itself.
  Grass drawn with `gl_FragDepth` (w-buffered meshes; `grass: ... depth-writing 0` in every log so far) is
  not wrapped. **Stays opt-in:** ZCULL needs a depth clear to start from a known state, and the clear only
  exists where `reset draw:` says `plan depth_clear`/`full_clear`; the decal guard is correct by
  construction [inference from deko3d 0.5's source] but untested on the console.

### Depth reset as fast clears, overdraw counters (`config/deko3d_clear_draw`, 07/11, off by default)
The game never clears depth; every frame starts with a full-target draw with depth test ALWAYS (`depth (frame):
... first ... full=1.00`). `gfx_deko3d_clear_draw.h` decides, per such draw, whether it provably writes one
depth and one colour; `config/deko3d_clear_draw` (present, content not `0`) applies the decision. Absent, the
draw is only described. Log at start: `pica: clear draw on (config/deko3d_clear_draw)` / `pica: clear draw off`.
- **Plans:** `depth_clear`: the draw provably writes depth 0 or 1 at every pixel of the target, so the depth
  is cleared to it (`dkCmdBufClearDepthStencil`, deko3d's fast ZCULL clear) and the draw runs with depth
  writes off. `full_clear`: its colour is provably one constant too (or it writes no colour), so the colour
  is cleared to it under the draw's colour mask and the draw is skipped. The target's version moves once,
  as for the draw. Anything not provable keeps the draw unchanged.
- **What "provable" means** (all host-tested on synthetic draw states, `oot3d_deko3d_clear_draw_tests`):
  - Depth: only the explicit form of the specialized program (`gl_FragDepth = -z * depth_scale +
    depth_offset`) with scale 0 is constant (w-buffered: only offset 0). The raster form (scale -1, offset 0)
    writes the rasterized depth, which the CPU cannot reproduce bit for bit: never converted. Only 0 and 1
    are cleared to (exact in any depth conversion).
  - Colour: every TEV input the program reads is a constant (TEV constants, buffer colour; disabled
    textures, lighting and procedural texture read 0). The six stages run in double precision and every
    8-bit rounding must be at least 0.01 (in 1/255 steps) from a boundary, else "rounding boundary". Checked
    against 200,000 random constant programs in eight float32 models (division or reciprocal, fused or
    separate fma, two mix forms) and, in `tests/switch/test_clear_draw_tev.py`, by running the generator's own
    TEV expressions through `glsl_eval.py` in binary32: every proven program stores the predicted bytes.
  - Coverage: the frontend's typed model-view-projection transform projects the vertices (with a float32
    error bound); one triangle or two forming a convex quad must contain every pixel centre of the viewport
    (a quarter pixel inside its edges); no vertex within rounding of a clip plane (the vertex wrapper's
    near/far snapping included: a quad exactly on the far plane is **not** provable, float32 may clip it);
    with culling, the covering triangles front-facing by the GL rule `PlanPicaCull` reproduces.
  - No discard (alpha test off, ALWAYS, or provably passing on the constant alpha, with `int(a * 255)`
    truncation), no fog, no fragment lighting, no Toon/Per-pixel variant, the specialized program; for the
    colour clear also no blending (or ONE/ZERO add), logic op COPY, no stencil writes.
- **`reset draw:` line** (`logs/deko3d.txt`, at each change of plan, at most 64, and once per periodic log):
  vertices, topology, triangles, culling, `coverage proven|...`; `depth raster|frag <constant>|frag scale ..
  offset ..`, `test always|off`, the vertices' raster depth range `z a..b` and NDC `x`/`y` ranges; `colour
  constant rrggbbaa|vertex_colour|texture|lighting|proctex at stage N`, mask, blend, logic op, fog, lighting,
  `alpha_test enabled/function passes|discards|unknown`, stencil; `plan draw (reason)|depth_clear[, colour
  kept (reason)]|full_clear`. The plan is computed (and logged) with the file absent too.
- **dkperf (perf.txt):** `fs_px=` fragment shader runs and `passed_px=` samples passing depth/stencil, frame top
  to scene end, per pixel of the presented top scene (`top_w x top_h`; every target of the scene counts);
  `opaque_ms=` frame top to the first translucent world draw (before grass); `clear_draw=0|1 resets= depth_clears=
  full_clears=` per frame (`resets` counts the depth resets whether converted or not).
- **Saving** [estimate]: the reset covers 921,600 pixels at 3.0. Skipped (`full_clear`): its constant-TEV
  shader (six byte-rounded stages) and the colour/depth writes, about 0.5–1.2 ms at 307 MHz (less once
  pass-through stages are skipped in the pack), and a known ZCULL state each frame. `depth_clear` alone: the
  depth writes, about 0.1 ms, and the ZCULL state. Nothing if the console's `reset draw:` says `plan draw`.
- **Risks:** the coverage proof trusts the frontend's typed transform (as the widescreen coverage does) and
  the GL culling model of `PlanPicaCull`; the clears trust deko3d's clear to respect the scissor (the extent)
  as `ApplyPicaFill` does. Nothing changes the generated game code; `deko3d.pack` is unchanged.
- Guards: "clear draw: the depth reset becomes clears only with config/deko3d_clear_draw", "clear draw: a
  constant colour only away from 8-bit rounding boundaries", "ZCULL: draws whose program writes
  gl_FragDepth invalidate ZCULL around them".
- Console check (one minute each, full resolution, 60 FPS: the Temple of Time, Forest Temple room 8, Sacred
  Forest Meadow): (a) without the file, read `reset draw:` (its `plan` and reason) and `dkperf fs_px passed_px
  opaque_ms busy_ms`; (b) with `config/deko3d_clear_draw`, restart, same places: `pica: clear draw on`,
  `dkperf clear_draw=1 depth_clears full_clears`, `busy_ms`/`scene_ms`/`fs_px` against (a), and the picture
  unchanged (sky, background colour, far geometry); (c) only if (b) shows `full_clears` or `depth_clears`
  near 1: add `config/deko3d_zcull`, compare `zcull_stats`, `zcull_invalidates`, `scene_ms`, and look at decals.

### Fewer deko3d barriers (07/11)
Checked against deko3d 0.5.0's source (`source/maxwell/gpu_base.cpp`, `dk_queue.cpp`, `gpu_transfer.cpp`):
- `dkCmdBufBarrier(Full)` = semaphore WFI + a gpfifo entry with NoPrefetch: everything before finishes and
  command prefetch stops. `DkInvalidateFlags_Shader` invalidates the shader *instruction, global-data and
  constant (uniform)* caches. Every `dkQueueFlush` (the backend flushes at each `Device::Submit`, twice a
  frame) appends `postSubmitFlush`: a barrier with no wait that invalidates image, shader, descriptor and
  L2 caches ahead of the next submitted commands.
1. **No barrier at every frame's first draw.** `PicaResources::BeginFrame` set the upload flag every frame,
   so the first draw paid a Full barrier with Image|Descriptors|Shader. The cache part is what
   `postSubmitFlush` already does (CPU writes of the new frame, uniforms in recycled stream memory included:
   the slot's fence was waited and an invalidation follows that frame's work). The wait part guards
   nothing: the GPU-written images read later (the display copy, save-state/target copies) have their own
   Full barriers before and after, uploads set the flag themselves. `config/deko3d_barrier` gains the word
   `frame` to bring it back (A/B; e.g. `full image descriptors shader frame` = the old behaviour).
2. **Uploads no longer invalidate shader caches.** Default flags are Image|Descriptors (was |Shader): texture
   uploads and descriptor writes touch no code, global memory or uniform (those are fresh stream memory per
   draw and in steady state never had a per-draw invalidation anyway); new shader code still adds Shader
   through `ShaderStore::TakeCodeWritten`. The barrier stays Full: the texture copy runs on the copy engine
   (`BlitCopyEngine`, `LaunchDma` non-pipelined) and must land before the 3D engine samples it.
3. **Pack images batched at frame top.** The flag is consumed lazily at the next draw, so all uploads
   recorded before one draw already shared one barrier; the per-texture drains came from pack images
   finishing while a frame draws (each polled and uploaded at the draw that used it). Now a native texture
   whose pack image is still decoding is not polled mid-frame: `UploadReadyReplacements` (end of
   `BeginFrame`) polls every such texture drawn last frame and uploads all finished ones together, under the
   16 MiB per-frame cap (the rest stays pending). The HD image appears one frame later at most. Natives seen
   for the first time (and pack images already decoded then) still upload at their draw.
- Logs: `dkperf image_barriers_per_frame=` (Full barriers issued for uploads/descriptors, per frame),
  deko3d.txt `resources` line `pack images=N (again N, at frame top N)`.
- Saving: −0.05 to −0.2 ms per frame steady (one Full barrier and the Shader invalidation per frame),
  more while pack images stream [estimate].
- Guards: the Full + Image|Descriptors default, every submit flushed, pack images only at frame top.
- Console check (1 minute): HD textures on, walk into a new area: `image_barriers_per_frame` well under 1 in
  steady windows (was at least 1), `at frame top` grows while loading; no texture briefly showing stale or
  garbage contents. If anything looks wrong, `config/deko3d_barrier` with `full image descriptors shader
  frame` restores the old barriers for comparison.

### Colour compression on deko3d (`config/deko3d_compression`, 07/11, on by default)
- The scene's colour target, the display images and the mailbox images now get `DkImageFlags_HwCompression`
  (deko3d then maps them with a compressible memory kind); depth already had it. `config/deko3d_compression`
  whose first character is `0` turns it off (A/B). Log at start: `deko3d: colour compression on|off`.
- Every reader is a GPU engine, which reads through the compression-aware L2:
  - the display copy (2D engine `dkCmdBufBlitImage`) and the edge bands; the scanout samples the display image;
  - save-state capture/restore: copy engine (`dkCmdBufCopyImageToBuffer`/`dkCmdBufCopyBufferToImage`), the
    same calls that already read and write the compressed depth; the CPU only touches the linear staging
    buffers (dynamic resolution copies nothing: it clears and redraws);
  - the mailbox: the present queue's `dkCmdBufCopyImage` into the window image.
  - Screenshots capture the window images, which stay as before: compressed only without the present
    thread, where `dkQueuePresentImage` decompresses them (`SurfaceDecompress`); with it they go to nwindow
    uncompressed (the display controller cannot read compressed memory).
- Saving: −0.1 to −0.4 ms per frame [estimate]: less memory traffic for blending (most scene draws blend),
  the 2D copy and the scanout.
- Guards: window images keep the `!mPresentThreaded` rule; targets and displays follow the setting.
- Console check (1 minute): `deko3d: colour compression on` in deko3d.txt; the picture looks as before
  (no blocks, no garbage after a room change or a DRS step); save a state and load it: the restored frame is
  right; take an album screenshot. `dkperf busy_ms`/`scene_ms` against a run with `deko3d_compression` = `0`.

### Pass-through TEV stages skipped in the pack (`config/deko3d_pack`, 07/11, on by default)
- **Why:** the fragment generator writes all six combiner stages, each rounded to 8 bits (`byteround3`/
  `byteround1`: four `floor` = `F2F` per stage, a quarter-rate instruction on Maxwell). Most stages only pass
  the previous result on: of the 1412 fragment texts the pack compiles (271 recorded `.src`, 11 console-missing,
  1130 toon/per-pixel variants), every one has 4-10 pass-through channels (colour or alpha of stages 1-5);
  315 have all five stages pass-through.
- **What:** `tools/oot3d/deko3d_shader_pack.py` (`skip_tev_passthrough`), just before uam: a stage N ≥ 1 whose
  colour is `byteround3(clamp(combiner_output.rgb, vec3(0.0), vec3(1.0)))` (alpha: `byteround1(clamp(
  combiner_output.a, 0.0, 1.0))`) with scale 1 becomes `vec3 color_output_N = combiner_output.rgb;` and its
  `combiner_output` line uses it unclamped. Only when the line before is the previous stage's generator line
  (or its buffer lines): anything a variant inserts between stages ends the chain. Stage 0 is never touched.
  The DKSH is stored under the key of the **unmodified** text, so the console's lookup, the lighting variants
  and the texts consoles record as missing are unchanged; no generator change, no shard-visible change.
  Same rule as the fork author's light uber shader (`6884c113`, trailing stages), credited in the tool.
- **Exact:** a stage's input is the previous stage's 8-bit result `fl(k/255)` (uam emits `* 0x3B808081`,
  `fl(1/255)`) times 1, 2 or 4, clamped; rounding and clamping it again gives the same float.
  `tests/switch/test_tev_passthrough.py`: every byte × scale × (division, reciprocal) × (separate, fused
  multiply-add) in binary32 (a reciprocal one ulp off would fail: checked); and the stages of real texts
  (12 in `tests/switch/data/tev_passthrough/`, the 137 boot/title/Kokiri profile texts, and with
  `TEV_PASSTHROUGH_TEXTS=<dir>` all 1412 pack texts, 237 distinct changed chains) run by `glsl_eval.py`
  before/after with four byteround forms on random inputs: the same bits for every stage's output and the
  combiner buffer. The copies are deliberately **not** `precise`: a precise copy made the earlier stages'
  clamps exact through `combiner_output`, uam then stopped folding them into the multiply's `.sat` (two
  `FMNMX` per channel, +24 instructions on some texts); what remains for the compiler (`x * 1.0`, clamp →
  `.sat`, powers of two times 1/255) is exact [INFERENCE: from the SASS, not a GPU run].
- **Measured offline** (uam `-r` + envydis gm107 of all 1412 texts, `~/oot3d-work/tevskip`): static
  instructions per program, median (the TEV code is straight-line):

  | texts | instructions | `F2F` floor | registers |
  |---|---|---|---|
  | recorded (271) | 206 → 138 (−67, −32%; min −16, max −81) | 32 → 15 | 13 → 13 |
  | console-missing (11) | 200 → 131 (−75) | 32 → 13 | 12 → 12 |
  | toon/per-pixel variants (1130) | 632 → 567 (−67, −11%) | 34 → 17 | 22 → 22 |

  By pass-through channels: 4 → −16, 6 → −48, 8 → −63, 10 → −80 instructions (median).
- **Expected saving** [INFERENCE, not measured]: counting `F2F` at 4 issue slots, a Native-lit pixel costs
  ~39% fewer shader cycles, a Per-pixel one ~23%; if shader ALU is 30-60% of `scene_ms`, that is about
  1.5-4 ms per frame at 3.0 and 307 MHz (8-20% of the scene).
- **A/B:** the build makes `deko3d.pack` (rewrite) and `deko3d_reference.pack` (same keys, `--keep-tev-
  passthrough`). `config/deko3d_pack`, first line a file name in `shadercache/` (`[A-Za-z0-9._-]`, ending
  `.pack`), picks the pack at start; missing or bad falls back to `deko3d.pack`. Pack header word 3 and each
  entry's last word carry flag 1 (`kShaderPackFlagTevPassthroughSkip`; 0 in older packs). `deko3d.txt` at start:
  `shaders: pack deko3d.pack flags=1 tev_passthrough=skip (1412 stages compiled with pass-through TEV stages
  skipped)` or `... deko3d_reference.pack flags=0 tev_passthrough=keep (0 ...)`. The pack is read in one
  call (fork `a7424d3b`, credited) instead of byte by byte.
- **Console check (1 minute, full resolution, 60 FPS):** Temple of Time, Forest Temple room 8, Sacred Forest
  Meadow, 20 s still each; then write `deko3d_reference.pack` into `config/deko3d_pack`, restart, repeat. Compare
  `dkperf busy_ms`/`scene_ms` and `perf.txt gpu_ms_step`; the picture must not change (screenshot the same
  spot with each pack).
- Code: `deko3d_shader_pack.py`, `gfx_deko3d_shader_pack.h`, `gfx_deko3d_shaders.cpp`; tests
  `test_tev_passthrough.py`, `oot3d_deko3d_backend_tests` (TestShaderPack); guards "tevskip: ...".

### Per-pixel dots: 8x4-pixel tiles of wrong lighting (0.1.2-test.7, Per-pixel only)
- **Seen:** dark, white or coloured (cyan, blue, magenta) dashes on Link's trousers and face, the Temple
  of Time platform, the Forest Temple and Hyrule Field's ground; gone on Native; flickering.
- **They are warps, not pixels:** the dashes sit on a screen grid of 8 render pixels horizontally
  (10.67 display pixels at the 2.25x scale of the Temple of Time, Hyrule Field and face shots, 8.0 at the
  3.0x scale of the Forest Temple shot; phase-locked fit over ~700 detected dashes) and 4 render rows
  (2.67 display rows in the Hyrule Field shot): 32 pixels, one Maxwell fragment warp. A numeric fault
  (NaN, Inf, `pow`, a division) is per pixel. CPU evaluation of the test.7 text (`tests/switch/glsl_eval.py`,
  binary32, Maxwell min/max) over zero/opposite/infinite/NaN normals, the eye at the fragment, a light at
  the surface, a zero radius and grazing angles: every output finite and in [0, 1]. The math is upstream's
  (no `saturate`, `max` or epsilon lost in the trim).
- **What the compiled variants do that native shaders do not** (uam `-r` + envytools `envydis -m gm107`
  over the 271 p7b texts, the console-missing texts and the six parametric bases): scoreboard RAW/WAR,
  predicate latency (13 cycles) and register counts are all correct; no local memory; sync-stack depth 5-7
  (16 on chip). But the per-pixel code interpolated its inputs at every use: 184 `IPA` per variant against
  20-25 in the base (`pica_view` 52 times, inside the light loops; the tint ~3000 instructions in), and it
  had 8 lane-dependent branches (the rim's `dot(n, n) < 0.5`/`dot(l, l) < 0.5` early returns, the rim
  side ternary); specialized native texts have none. [INFERENCE] the warp-level fault comes from those
  late/lane-dependent interpolations or branches (nothing else in the variant differs from native code;
  uniform-buffer streaming is fenced and identical in reuse rules to the PICA uniforms).
- **Fix (shader text, `deko3d.pack` must be rebuilt):** `pica_surface_fragment()` reads the normal, view
  and tint once at the top of the body, before any branch (a clamp to the finite range keeps them computed
  values: a plain copy is propagated back to every use) and passes them down; the per-fragment early
  returns and the rim side ternary are selects. Same bytes as test.7 on valid inputs and on finite degenerate
  inputs. A variant now has 22 `IPA`, none after a branch, no lane-dependent control flow, ~15% fewer
  instructions (3469 -> 2975 on `frag_3555e8fa561f9ca5`), 43 GPRs instead of 37.
- **Tests:** `tests/switch/test_perpixel_lighting.py` (run.sh): the current text against
  `tests/switch/data/perpixel_lighting_test7.glsl` on 300 random blocks over every path, degenerate inputs,
  interpolants read only in `pica_surface_fragment()`, every branch condition uniform. Guard "per-pixel dots".
- **Check (one minute):** after the pack rebuild, Per-pixel, stand on the Temple of Time platform (or look
  at Link's legs up close): no dashes. If they remain, the cause is outside the shader structure (next
  suspects: the per-draw surface block's memory, texture uploads racing slow draws).

### Per-pixel blink on fps60 in-between frames (0.1.2-test.7 videos, `logs15`, 07/11)
- **Seen:** Temple of Time, Per-pixel, HD pack, scale 3.00, `exact_step=1 carry_unmatched=1`: every 2-3 s
  one frame shades differently. Geometry is right (leg silhouettes lie between the neighbours'); Link's
  trousers go from cool grey with rim and the per-pixel dots (RGB 69,73,70) to warm beige without rim or
  dots (99,90,74); windows ~1.4x and far surfaces brighter. Crops: `~/oot3d-work/blink/evidence/`.
- **Which frames:** the scene costs ~20.5 ms of GPU per step, so the pacing governor sits at
  `level=dropped` and draws one probe in-between frame every couple of seconds (`probes=1-2` per 150
  frames); the transients match that rate. In a scene that holds 60 FPS every other frame is an
  in-between frame [INFERENCE: a 30 Hz shading flicker].
- **What is ruled out (host test `oot3d_deko3d_inbetween_lighting_tests`):** the backend's per-pixel
  decision now lives in `Deko3d::BuildPerPixelSurface` / `AdmitPerPixelDraw`
  (`gfx_deko3d_lighting_draw.cpp`, the same code `ApplyPicaLighting` runs). Two real frames of a lit CMB
  draw (camera turning, Navi moving: the light binding is interpolated) go through the prepared
  transition, its samples at 0, 1/2 (and 1/4) and the next real frame, the bridge's draw view and that
  decision: every frame kind is admitted, keeps the rim, the environment and the branches (`control`),
  and the in-between block lies between the two real blocks. The same test built with `-ffast-math` on
  the visual-frame, bridge, surface-lighting and decision sources (as the Switch builds them,
  `~/oot3d-work/blink/fastmath/run.sh`) passes too. And `logs15` measures the probe in-between frames at the
  step's GPU cost (`gpu_ms_full` ~20.5 = `gpu_ms_step`) while per-pixel covers ~49 of 64 Mpx per step: the
  in-between frames do bind the per-pixel variant. So it is not the draw selection falling back to native
  (H1). Open: what the in-between frame's variant receives (a block with the environment or rim off, or
  the variant's own inputs) [not proved on the host].
- **Counters (next console run decides it):** after each `lighting (frame)` line, `logs/deko3d.txt` has
  `lighting real (frame): ...` and `lighting in-between (frame): ...` since the previous line: `frames`
  (temporal samples of that kind; deko3d learns the kind from `PublishPicaFrameTemporalSample`'s
  `Synthetic`), `lit=L (no env E, no rim R)` (lit draws whose block has the scene environment off or no
  rim), `native`, `ineligible`, `first=<reason>` and the refusals by reason (`not_scene_world`,
  `no_surface_program`, `no_depth_write`, `fragment_operation`, `no_uniforms`, `not_perspective`,
  `not_relightable`, `native_lights`, `no_camera`, `block`), then `block control=a/b/c/d env=E rim=R baked=B`
  of the first lit draw. Any change of the scene environment the blocks are built with (on/off, scope,
  rim) is logged as `lighting: scene environment on|off, scope S, rim on|off (frame N, after an
  in-between|real sample)` (at most 64 lines).
- **Reading them:** in-between `ineligible` with a `first` reason = H1 (that rule); in-between `no env`/`no
  rim` close to its `lit` while real ones are 0, or a `scene environment off` line at the blink = the block
  (environment) side; both like the real line = the GPU side (what the variant reads at run time).
- **Check (one minute):** Per-pixel, 60 FPS, Temple of Time, Link close up for ~30 s, then
  `logs/deko3d.txt`: compare the `lighting real` and `lighting in-between` lines (and any `scene
  environment` line). No `deko3d.pack` rebuild needed for this change.
- Code: `gfx_deko3d_lighting_draw.cpp`, `gfx_deko3d_lighting.h` (`PerPixelRefusal`, `FrameKindLighting`),
  `gfx_deko3d.cpp` (`ApplyPicaLighting`, `ApplyLightingSettings`, `LogLightingCounters`),
  `gfx_deko3d_grass.cpp` (`PublishPicaFrameTemporalSample`). Guard "lighting by frame kind".

### Cheaper per-pixel lighting: path variants (0.1.2-test.8 report, `logs16`, 07/11)
- **Seen:** Per-pixel at 60 FPS is the GPU limit in busy rooms. Forest Temple room 8 (`bmori1 room=8`):
  `dkperf busy_ms` median 14.0 ms at `drs_scale` 2.25, whole windows saturated at 16.7 ms (host frames
  32400-34200), 25.7 ms per frame at 30 FPS / 3.00; 305 of its 380 late frames are render-caused. Its lit
  draws (38-55 per frame, every one blended) cover 63% of the frame's viewport pixels (`px=25.92/40.82M`,
  an upper bound), all with the same block shape: `control=1/x/0/0 env=1 rim=0.4 baked=0`, 0, 1 or 3 points.
  The audit's "+32 ms" was test.7 (184 interpolations per variant, fixed in test.8) at two samples per line
  [INFERENCE: not measurable again, no Native run of room 8 since].
- **What a pixel executed** (uam `-r` + envydis of the per-pixel variants of 29 pack texts, and a partial
  evaluator of the SASS that follows the warp-uniform branches for a given block, `~/oot3d-work/ppcost/tools`):
  test.8 added 269 issued instructions per pixel on room 8's path to a 198-instruction base (median; 340 with
  1 point, 486 with 3), and 43 registers (13 in the base). About 85 of the 269 were branch bookkeeping
  (`SSY`/`SYNC`/`BRA` and their tests) of block tests whose answer never changes in the shipped profiles:
  every profile in `environments/` has native direct 0, only the key directional, rim `independent`. The
  loops (points, directionals, native and environment lights) also loaded their members by computed index.
- **Fix (shader text and one hook; output the same floats as test.8):**
  - loops written out with constant slots (no loop control, no indexed loads), count tests nested; the
    rim's view and Fresnel terms once per pixel behind the rim's branch (were per light); each shared term
    computed in the one path that uses it; a baked fill light without gain (all profiles) skipped (it added
    zeros).
  - `const uint pica_surface_path` in the text: 0 (generic, any block), 1 (environment: environment on, no
    native direct light, no scene directionals, no scene-light rim, not baked, lit through the environment
    model), 2 (the same, baked). The constant settles those tests at compile time. `Deko3d::
    ClassifyPerPixelSurface` picks the path from the draw's built block; `ApplyPicaLighting` then uses that
    path's variant when the pack has it, else the generic one (a missing path variant is recorded like any
    missing stage). The offline tool writes all three per text.
- **Numbers (median over the pack texts; added issued instructions per pixel on each path):**

  | | test.8 | now, generic | now, path |
  |---|---|---|---|
  | static instructions / GPRs | 2803 / 43 | 1827 / 38 | 595 / 22 (environment), 667 / 28 (baked) |
  | branches (`BRA` / `SSY`) | 42 / 51 | 12 / 43 | 3 / 8, 4 / 8 |
  | room 8, 0 / 1 / 3 points | 269 / 340 / 486 | 243 / 295 / 405 | 159 / 206 / 306 |
  | baked (Hyrule Field), 0 / 1 point | 308 / 379 | 249 / 301 | 214 / 261 |
  | rim from scene lights, 3 native lights, 2 points (generic only) | 967 | 727 | — |

  `frag_3555e8fa561f9ca5` (Link): 516 → 402 issued per pixel in room 8, 43 → 22 GPRs.
- **Expected [estimate, not measured]:** room 8's lit pixel 575 → 430 instructions (its 0/1/3-point mix),
  about −21% of the frame's fragment ALU; 22 registers instead of 43 allow 64 warps per SM instead of 42.
  `busy_ms` in room 8 at 2.25: 14.0 → about 11.5-12.5 ms, and the saturated windows below 16.7 ms.
- **Tests:** `tests/switch/test_perpixel_lighting.py` evaluates the text against the frozen test.8 text
  (`tests/switch/data/perpixel_lighting_test8.glsl`): the same floats on 1500 random blocks over every path,
  on 1500 blocks through the path variant their classification picks (the Python mirror of
  `ClassifyPerPixelSurface`), and on the degenerate inputs; still the same bytes as test.7.
  `oot3d_deko3d_lighting_tests` (`TestPerPixel`, `TestPerPixelPaths`: classification and path texts),
  `oot3d_deko3d_backend_tests` (`TestFrameBreakdown`: the per-path counters). Guards "per-pixel cost".
- **`deko3d.pack` must be rebuilt** (`deko3d_shader_pack.py --lighting-variants`): 864 per-pixel texts
  (three per fragment text); the path variants are small, so the pack grows about 10% [estimate].
- **Risk:** the evaluator checks GLSL semantics; the GPU compiler may fuse multiply-adds differently in
  the generic and the path texts (folded constants), so a channel may differ by one step of 255 now and
  then [INFERENCE]. Draws whose block leaves the shipped shape (Scene lights tab: native direct light, rim
  from scene lights, environment off) use the generic variant, which is still cheaper than test.8.
- **Check (one minute):** after the pack rebuild, Per-pixel, 60 FPS, Forest Temple room 8 for about a
  minute. `logs/deko3d.txt`: `lighting (frame)` shows `paths g/e/b=0/N/0` (the environment path for the
  lit draws) and `missing=0`; `logs/perf.txt`: `dkperf busy_ms` in the `bmori1 room=8` windows against
  logs16 (14.0 median at 2.25, windows stuck at 16.7), and fewer render-late frames in `hitches.txt`. The
  picture must look the same.
- Code: `gfx_deko3d_lighting.cpp` (text, `ClassifyPerPixelSurface`, `PerPixelFragmentVariant(text, path)`),
  `gfx_deko3d_lighting.h`, `gfx_deko3d.cpp` (`ResolveLightingFragment`, `ApplyPicaLighting`),
  `gfx_deko3d_programs.h` (counters), `tools/oot3d/deko3d_lighting_variants.cpp`.
### Per-pixel blink at 30 and 60 FPS: what `log16` says, and the per-frame watch (0.1.2-test.8, 07/11)
- **Seen (test.8):** with Per-pixel, models still "blink" now and then, at 30 FPS too: one frame shaded like
  native lighting (warm, no rim).
- **What the `log16` counters show** (`deko3d.txt`, 21 windows of 1800 frames; scenes from `perf.txt`):
  - **Title screen (scene 0x6B, frames 300-3600):** `no env 8616` of 44731 and `no env 15300` of 57777 lit draws,
    11-17 per frame in both frame kinds. These are the title logo's draws: the composition tracker marks the
    logo actor `IsolatedLighting` (`IsTitleLogoActor`, `oot3d_native_pica_composition.cpp:345/482`), and
    `BuildPerPixelSurface` lights it with its own lights, no scene environment and no rim, by design (upstream's
    rule). Not a blink.
  - **The 32-146 `no env` draws of the other windows** are the area changes: every `scene environment off`
    line is followed by `on` two device frames later, and each window's count is the number of changes times one
    frame's lit draws, the same in both kinds (5400-7200: changes at 6362 and 7016, 88 = 2 x 44; 7200-9000: 90 =
    2 x 45; 18000-19800: three changes, 146). For those two frames the scene-view capture has no scene
    (`NativeA32SceneViewProbe::Capture`: the new PlayState's View is not set yet), so the environment publishes
    none. [INFERENCE] the new scene is still under its fade from black then.
  - **`native=`** (1386/237, 4853/4362, 4889/2358) appears only in the windows through the Castle Town ruins and
    its entrance, after `shaders: fragment de28aff122da114a not in the pack` (frame ~7018): `variants missing=1`.
    The draws of that program keep native shaders every frame they appear (a steady fallback of one material, not a
    flip). The text is already in `~/workshop-OOT/shaders/console-missing/`: the next `deko3d.pack` build covers it.
  - **Steady windows** (Temple of Time at 30 FPS, 21600-25200; Hyrule Field; Forest Temple room 8): `no env 0, no
    rim 0, native=0` in both kinds, lit draws per frame equal across kinds (47.0 vs 47.2). So in the frames that
    blink, the per-draw decision either refuses Link's draws (`ineligible`, which the window totals cannot place in
    one frame) or the GPU draws something other than what the CPU decided.
- **One mechanism the code allows** (not yet seen on the console): a world model is refused as `not_scene_world`
  when its draw arrives without its composition. The frontend tags every draw of a command list submitted in the
  HUD phase as UI (`oot3d_native_pica_frontend.cpp`, `resolveComposition` returns nothing when the list's domain is
  `Ui`; the domain flips at `kTopScreenGameplayCompositionPrefix` and returns to Scene at each guest refresh). A
  scene piece the game's graphics library submits late (a speculative or completion-driven split) would then lose
  its world layer, its light binding and per-pixel lighting for that frame. Spans can also be dropped when they
  cross a submission (`PartiallyOverlappingSubmissions`) or rejected over an unconsumed span
  (`OverlappingPacketSpans`).
- **New per-frame watch (decides it on the next run):** `Deko3d::LightingTransientWatch`
  (`gfx_deko3d_lighting_draw.cpp`) keeps the last three presented samples (one per
  `PublishPicaFrameTemporalSample`; draws of another render-target namespace, the dependency flushes, are not
  counted). A sample that differs from both neighbours, where both light at least 4 draws, is a transient: under
  3/4 of their lit draws, or more lit draws without environment or rim, more native draws, or more world models lost
  to their composition. `logs/deko3d.txt` gets one line per transient (at most 48):
  `lighting transient: frame F (real|in-between) lit b/s/a, no env b/s/a, no rim b/s/a, native b/s/a, lost world
  b/s/a (class=count ...; first domain=D layer=L provenance=P pc=X actor=X list=X+N)` (before/sample/after).
  - Lost world model: refused `not_scene_world`, yet with a typed surface program and depth write
    (`ClassifyLostWorldComposition`). Classes: `ui_list` (a list submitted in the HUD phase: UI lifecycle, no source
    PC), `ui_span` (a UI scope's span), `no_span` (no span at all), `control_flow` (a primitive packet outside a CMB
    pass), `atmosphere`, `other`. Domain 0 unknown, 1 scene, 2 UI; layer 0 unknown, 1 opaque, 2 transparent, 3
    atmosphere, 4 UI; provenance 0 unknown, 1 CMB pass, 2 control flow, 3 UI lifecycle.
  - `lighting real/in-between` lines gain `lost world=W (class=count ...) transients=T`.
  - `perf.txt` gains `composition: spans_consumed spans_partial spans_overlapping spans_unattributed spans_evicted
    cmb_invalid` (per window): the composition tracker's losses.
- **Reading the next run:** a blink with a `lighting transient` line at that moment and `lost world` > 0 = the
  composition (the class says which path; `ui_list` = the HUD-phase submission); with `no env`/`no rim` = the
  environment; with `native` = a variant; with only `lit` lower = draws missing from the frame. A blink with no
  transient line = the GPU side (the variant drew with a block it did not receive, or the presented image is not the
  one drawn).
- **Cost:** a few counters per lit draw and a three-sample comparison per frame; nothing on the game thread except
  six subtractions per `perf.txt` window.
- **Check (one minute):** Per-pixel, Temple of Time, Link close up: 30 s at 60 FPS, then 30 s at 30 FPS. Note
  roughly when a blink is seen. Then `logs/deko3d.txt`: `lighting transient` lines (frame, class), the `lost world` and
  `transients` counts of the `lighting real/in-between` lines; `logs/perf.txt`: the `composition:` group in the
  same windows. No `deko3d.pack` rebuild needed for this change (one is pending for `frag_de28aff122da114a`).
- Code: `gfx_deko3d_lighting.h` (`LostWorldComposition`, `LightingSample`, `LightingTransientWatch`),
  `gfx_deko3d_lighting_draw.cpp`, `gfx_deko3d.cpp` (`ApplyPicaLighting`, `BeginLightingSample`),
  `gfx_deko3d_grass.cpp` (`PublishPicaFrameTemporalSample`), `oot3d_native_a32_window_frame.cpp` (perf line).
  Tests: `oot3d_deko3d_inbetween_lighting_tests` (`TestLostWorldComposition`, `TestLightingTransients`). Guards
  "per-pixel blink (test.8)".

### Per-pixel blink in test.9: late command lists and a watch that missed 60 FPS (`logs17`, 07/11)
- **Seen (test.9):** "the general flickers were still happening", with and without upscaling and OC.
- **What `logs17` says** (`deko3d.txt`, `perf.txt`; device frames mapped to wall time by `hitches.txt` `t=`):
  - The 48 `lighting transient` lines were used up by device frame 19203, before both videos. All are real
    frames with `lit N/N-1/N` and `lost world 1/2/1 (no_span=1 atmosphere=1 ...)`: one lit draw without any span
    for one game frame. Their `first` was the atmosphere draw every frame has (kankyo primitive, pc `003fb5ec`),
    not the lost draw.
  - `no_span` costs 16-45 world draws per window of ~900 real frames in every scene, and the same number in the
    in-between kind (18/18, 45/45, 25/25). In 60 FPS windows `transients` stays 0-2: an in-between frame repeats
    its real frame's draws, so the loss sits in both presented frames of a game frame and each had a neighbour
    that agreed. The watch was blind to every 60 FPS blink; the 30 FPS windows show 9-19.
  - `ui_list` (world models in a list the frontend tagged UI) appears only in the Forest Temple: 11, then 98/49,
    88/85 and 32/30 (real/in-between) in the windows 25200-27000, 27000-28800, 37800-39600 and 39600-41400.
    About two whole frames of lit world draws each (~50 per frame). The two videos (13:00:53 and 13:04:26) are
    device frames 25560-27339 and 37674-39452: both inside those windows. Second video, frame ~640 (21.4 s,
    device ~38950): the large pillar in front of Link is drawn light and textured for one frame between two dark
    ones.
  - `composition:` is zero for partial, overlapping, unattributed, evicted and invalid CMB spans in every window.
- **Cause of `ui_list`:** the frontend tags every draw of a list submitted while the domain is `Ui` (UI
  lifecycle, spans ignored). The domain turns `Ui` at `0x002E278C` inside Gameplay_Draw (and at the GameplayHud
  presentation entries) and back to Scene/Unknown at the guest refresh; the scene lists are normally kicked after
  the refresh [INFERENCE: world draws are Scene-domain in every steady window]. A list kicked after the next
  Gameplay_Draw passed `0x002E278C` (when the GPU queue runs a queued request on the previous one's completion
  [INFERENCE]) came through as UI: its world models lose per-pixel
  lighting, grass (`gfx_deko3d_pica_draw.cpp` keeps grass to Scene-domain draws) and get the UI widescreen
  placement evidence, for one game frame.
- **Fix:** `Oot3dNativePicaCompositionTracker` numbers each Gameplay_Draw (`CurrentWriteGeneration`) and stamps
  every span with the generation its bytes were written in (`WriteGeneration`). At a SubmitCommandList the GSP
  glue gives the frontend the last refresh's domain and the current generation (`SetCommandListTiming`). A list
  submitted in the `Ui` domain whose spans all predate the current Gameplay_Draw (`IsLateCompositionCommandList`)
  is an earlier frame's scene: it gets the on-time domain, so its spans and draws resolve exactly as when it is
  kicked on time. A list with any span of the current Gameplay_Draw (this frame's HUD, the pause screen) or
  without spans is unchanged. `config/late_lists_as_ui` (file present) restores the old attribution (A/B).
- **Not settled: `no_span`.** `CmbRenderer_SubmitDrawHandle` (`0x0030F4D0`) tail-calls `0x00452808`, which
  issues every visible mesh through `MeshCommandPacket_Submit` (`0x00466E2C`, a copy of the packet's `+0x10`
  bytes at `0x0054CC4C`; EUR code.bin, objdump), so a CMB draw's trigger lies in its mesh span; the draw without
  span is something else. New counters decide it next run (below).
- **Diagnostics (for the next run):**
  - `LightingTransientWatch` compares each frame kind with its own kind: a real frame with the real frames
    around it, an in-between frame with the in-between frames around it (at 60 FPS both report a lost game
    frame). `first` names the first draw lost to its composition (`ui_list`, `ui_span`, `no_span`,
    `control_flow`), never the atmosphere draw, with `vertices=` and `geometry=`. At most 96 lines.
  - `perf.txt` `composition:` gains `spans_invalid` (mesh/primitive packets whose range could not be recorded:
    misaligned, read failures, nested/unmatched primitive packets, invalid atmosphere ranges), `late_lists`,
    `late_draws`, `ui_world_draws` (draws left UI inside a world span: HUD-phase lists that are not late),
    `no_span_draws` (scene draws in no span of a list that has spans), `owner_holes` (of them, between two spans of
    one CMB renderer) and `bare_list_draws` (scene draws of a list without spans).
  - `perf.txt` lines `composition note: window_end=F <kind> list=X+size draw=+N domain=a->b spans=S
    generations=oldest..newest/current draws=D world=W` (at most 64): `late_list`, `ui_list_world` (a HUD-phase
    list with world spans that is not late) and `same_owner_hole` (with the spans before and after).
- **Reading the next run:** `late_lists` > 0 and `ui_list` gone from `lighting real/in-between` = fixed; with
  `config/late_lists_as_ui` the `ui_list` counts come back. `ui_world_draws` > 0 with `ui_list_world` notes whose
  generations equal the current one = a mid-frame kick within one Gameplay_Draw (not covered). For `no_span`: the
  transient's `list=X+N` against `bare_list_draws`/`no_span_draws`/`owner_holes`/`spans_invalid` in the same
  window says whether the draw's list had no spans, fell between two spans of one model, or lost a packet range.
- **Check (one minute):** Per-pixel, 60 FPS, Forest Temple (the rooms of `logs17`) for a minute, then 30 s at
  30 FPS in Hyrule Field. `logs/deko3d.txt`: `ui_list` in `lighting real/in-between` and the `lighting transient`
  lines; `logs/perf.txt`: the `composition:` group and `composition note:` lines. For the A/B, create
  `config/late_lists_as_ui` and repeat. No `deko3d.pack` rebuild needed.
- Code: `oot3d_native_pica_frontend.{h,cpp}` (`IsLateCompositionCommandList`, `SetCommandListTiming`,
  `Oot3dPicaCompositionResolveStats`, notes), `oot3d_native_pica_composition.{h,cpp}` (`WriteGeneration`),
  `oot3d_native_a32_ctr_host_gsp.cpp`, `oot3d_native_a32_window_{setup,frame}.cpp`, `gfx_deko3d_lighting{.h,_draw.cpp}`,
  `gfx_deko3d.cpp`. Tests: `oot3d_native_pica_frontend_tests`, `oot3d_native_pica_composition_tests`
  (`TestWriteGeneration`), `oot3d_deko3d_inbetween_lighting_tests` (`TestLightingTransients`). Guards "blink17".

### Per-pixel blink in test.10: draws a CMB renderer writes outside its mesh packets (`logs18`, 07/11)
- **Seen (test.10 video `2026110714542300`, Temple of Time, logs18a):** frame 102 of 363 (about 14:54:14.4) differs
  from both neighbours while they agree: the room's pillar and walls lighter, the left windows brighter and warmer,
  the chandelier darker; Link unchanged. Crops: `~/oot3d-work/flicker18/vid/` (`crop3b.png`, `win3b.png`). The
  other three test.10 videos show no such frame in the scene (fast camera turns, pause menu and file select only).
- **What `logs18` says:**
  - `ui_list` is gone: every `lighting transient` line in 18a/b/c (96 each) is `lost world 1/2/1 (no_span=1
    atmosphere=1)`, one scene draw in no span for one game frame, in both frame kinds. `late_lists` is about 75 per
    150 frames, one per game frame (13 draws in gameplay, 4 on the title screen): the fix moves them back every frame.
  - The video's blink maps (hitches.txt `t=` between frames 3597 and 3893) to host frame about 3750 ± 60; the
    transients there are frames 3739/3740 (`list=1458fa80+17712 vertices=1161`) and 3805/3806
    (`list=144af360+7540 vertices=8700`, a whole room mesh), each `lit 48/47/48`: one lit draw falls back to native
    lighting, which is what the frame shows.
  - The no-span draws are game-deterministic: the title demo loses the same draws at the same frames in all three
    sessions (frames 207/261/337/375/387/397: offsets +15894, +936, +2280, +5416, +4968, +19110).
  - `perf.txt`: `no_span_draws` 0-12 per window in every scene, `owner_holes` about half of them; `bare_list_draws`,
    `ui_world_draws`, `spans_partial/overlapping/unattributed/evicted` 0; `spans_invalid` only at scene loads. The 64
    `composition note:` lines were all `late_list` of the first 300 frames, so no `same_owner_hole` note was logged.
- **Ruled out (EUR code.bin):** the mesh span is exact (`0x00466E2C` reads the cursor through `0x002F9CA0` case
  `0x208` = `[0x0054CC4C]`, copies `[packet+0x10]` bytes and commits them through `0x002F9C88`); the only draw
  trigger the code emits (`0x000F022F` at `0x003135A0`) is in the primitive builder `0x00313444`, whose three callers
  are all tracked. The product build runs every slice with `skipFirstBlockEntry=false` (`DispatchWholeAotProduct`),
  so the mesh hook is not skipped. Between two mesh packets `0x00452808` calls `0x0032471C` (a command writer on
  the cursor), the material vcalls `+0x24/+0x20/+0x14` and `0x002F9C74`: bytes inside the pass that no span covers.
  Which of them carries the lost draw is not proved [INFERENCE: an owner hole lies between two mesh spans of one
  renderer and pass, so inside that pass].
- **Fix:** `Oot3dNativePicaCompositionTracker` records each scene CMB pass, from `CmbRenderer_SubmitDrawHandle`'s
  entry to its return (`[0x0054CC4C]` at both), as a pass span: the pass attribution (layer, actor, projected
  shadow), the light binding of its last mesh span, no temporal identity. Passes inside a UI or atmosphere scope are
  not recorded. `TakeCommandListPassSpans` hands the passes of a submitted list to the frontend
  (`SetNextCommandListPassSpans`); a scene draw in none of the list's spans but inside a pass resolves to the pass.
  `config/no_pass_span_fallback` (file present) restores the old behaviour (A/B). A draw outside any pass is
  unchanged.
- **Diagnostics:** `perf.txt` `composition:` gains `passes passes_consumed passes_lost` (tracker) and `pass_draws`
  (no-span draws resolved to their pass). Every no-span draw is noted (`no_span` or `same_owner_hole`) with
  `vertices=`, the spans before and after it and `pass=` (the pass holding it, or `none`); `late_list` notes are
  capped at 8 so these reach the log.
- **Reading the next run:** `pass_draws` equal to `no_span_draws` and no `lighting transient` lines (or only with
  `pass=none` notes) = fixed. `pass=none` notes name the remaining writers (the spans around the draw and the
  renderer). With `config/no_pass_span_fallback` the transients come back.
- **Check (one minute):** Per-pixel, 60 FPS, Temple of Time, stand still and turn the camera slowly over the pillars
  and windows for 30 s. No one-frame brightening of the room. `logs/perf.txt`: `pass_draws` against `no_span_draws`,
  the `composition note: ... no_span|same_owner_hole ... pass=` lines; `logs/deko3d.txt`: `lighting transient` lines.
  No `deko3d.pack` rebuild needed.
- **Risk:** a resolved draw has no temporal identity, so in an in-between frame it is drawn like a draw that has no
  match [INFERENCE: at most a one-frame position step of that draw instead of a lighting change]. One more cursor
  read per CMB pass entry and exit and a vector of passes per list.
- Code: `oot3d_native_pica_composition.{h,cpp}` (pass spans), `oot3d_native_pica_frontend.{h,cpp}`
  (`SetNextCommandListPassSpans`, `SetPassSpanFallback`, notes), `oot3d_native_a32_ctr_host_gsp.cpp`,
  `oot3d_native_a32_window_{setup,frame}.cpp`. Tests: `oot3d_native_pica_composition_tests` (`TestPassSpans`),
  `oot3d_native_pica_frontend_tests`. Guards "flicker18".

### Forest Temple and Phantom Ganon frame drops (logs26, 11/09)
- **Report (0.2.0, Switch Lite handheld):** "the lava drops fps" in the Forest Temple, and "the lighting
  effects in the boss battle". Settings in the logs: 60 FPS (`fps60_mode=legacy`), Lighting Per-pixel in 106
  of 107 deko3d reports, draw distance Original, HD pack. **Resolution at 60 FPS was Full** (`drs_mode=full`,
  3.00 held) from session 2 window 3450 to session 3 window 46350 (rooms 7 and 8, Sacred Forest Meadow, the
  first seconds of room 14); Dynamic (floor 2.25) after that. Performance mode (461 MHz) at 103200-157650.
  The CPU is not the limit anywhere here (`game_pair_ms` 16-25 of the 33.3 ms pair). `deko3d.txt` covers
  only the last session (12:09-14:08, its frames = `perf.txt` `host_frames`); rooms 7 and 8 are from the
  session before it (`perf.txt` only).
- **Per room** (`perf.txt` windows of every session; `busy` = `dkperf busy_ms` median and the 90th
  percentile of the windows' `busy_max_ms`; lit = `lighting (frame)` translucent per-pixel draws per frame,
  px = their viewport-inside-scissor upper bound; parametric = `programs (frame)` draws per frame and
  `depth (frame)` `fragdepth`, averages of the reports whose 1800 frames the room fills):

  | scene / room | windows | new_fps (windows < 55) | busy ms | `fs_px` | DRS | lit / px | parametric (fragdepth) | cause |
  |---|---|---|---|---|---|---|---|---|
  | Forest Temple 14 | 145 | 43.6 (90) | 12.0 / 43.1 | 2.41 | Full 3.00 (4), then Dynamic, mostly 2.25 | 20 / 13.7M | 2.1 (4) | 3 missing texts → parametric |
  | Forest Temple 7 | 150 | 46.4 (87) | 12.5 / 20.1 | 4.18 | Full 3.00: 44.4 FPS; Dynamic (21 windows, 2.61): 58.7 | 49 / 32.6M | 0 (3) | Full at 3.00 |
  | Forest Temple 8 | 91 | 43.3 (66) | 11.7 / 21.0 | 3.64 | Full 3.00 | — | — | Full at 3.00 |
  | Sacred Forest Meadow 0 | 139 | 43.5 (84) | 10.9 / 19.9 | 2.96 | Full 3.00 | 26 / 24.0M | 0 (2) | Full at 3.00 (+ grass 1.0-1.7 ms) |
  | Phantom Ganon 1 | 104 | 54.4 (24) | 9.3 / 86.7 | 2.35 | Dynamic, mostly 2.25 | 64 / 38.1M (23 parametric) | 22.5 (24) | 10 missing texts → parametric, 23 per-pixel |
  | Forest Temple 13 / 20 / 2 | 109 / 142 / 217 | 59.8 / 59.9 / 59.1 | 6.4 / 9.4 / 10.5 | 2.3-2.6 | mostly 3.00 | 28 / 30 / 47 | 0 (2-3) | — |

- **"Lava" is room 14** [INFERENCE]: the worst room, the user's three visits there are where the settings
  were tried (Full → Dynamic at 46350, Performance mode at 103200, 30 FPS at 103500, Lighting off, toon,
  per-pixel at 154800-156600), and the only Forest Temple room with parametric draws: the console recorded
  three fragment texts on entering it (`e51e6800eb7a9726`, `dc19e64021b4a337`, `77f1a18c5e1d256f`), blended
  layers of two or three scrolling textures times the vertex colour (a glowing animated surface).
- **Room 14's cost is the parametric fallback, not per-pixel:** room 2 lights more than twice the
  per-pixel draws and pixels (47, 41.4M) and holds 59.1 FPS mostly at 3.00; room 14's step frames cost
  36.7 ms at 307 MHz and 25.4 ms at 461 MHz at 2.25 (median `busy_max_ms` of its dropped windows), and
  Lighting off (154800-156600) did not lower them (`busy_max` 28-29.6 ms, as with per-pixel). Its three
  draws use the unlit parametric program instead of their specialized ones: 41216 bytes of code and 65
  registers against 2048-2304 bytes and 14-16 (uam, the pack build below), and it always writes
  `gl_FragDepth`, so nothing it draws is rejected before shading.
- **Phantom Ganon:** ten texts missing (four at the intro, six at 179400-180000): the boss's models (a
  tint stage `x * c.a + c.rgb`) and effects. 22-28 parametric draws a frame, 23 of them lit per-pixel (the
  per-pixel variant of the parametric program: its environment path adds 4096 bytes of code to the 41-111
  KB, the same registers), `fragdepth` 24-30 against 2-3 elsewhere. Frames of 80-182 ms GPU during the
  attacks (`busy_max_ms`), and 77-100 ms a frame for the whole defeat (191400-191550, `fs_px` 4.3-5.7):
  these are the "lighting effects".
- **Rooms 7, 8 and the Meadow** have no parametric draws in the reports that cover them (room 7, the
  Meadow; room 8 has no `deko3d.txt` report and may own the two earlier-session texts below) and held 3.00
  by the Full setting: 16.4-16.9 ms step frames (`gpu_ms_step`), over the 16.7 ms of a 60 Hz frame, so the
  governor dropped to 30. The same room 7 under Dynamic (session 3, 21 windows, mean scale 2.61) ran 58.7
  FPS. Nothing in code: Full is the setting that holds 3.00 on purpose ("Resolution at 60 FPS"); use Dynamic.
- **Missing texts (`deko3d_shaders/`, 22 files; `deko3d.txt` names 20, the other two come from the earlier
  sessions, rooms 8, 9, 10 or 21: the only ones the last session did not visit):** Forest Temple room 14 (entry, 45599-46800): `e51e6800eb7a9726`,
  `dc19e64021b4a337`, `77f1a18c5e1d256f`; room 15/16 (75000): `4ff575860e2f3e50`; room 16 (82800-83400):
  `281548a59b9adfe2`, `926df6990bc2f53e`, `98936ee295fc5727`, `01da50bdf3ddefd3`; room 3 (89400):
  `1abe55adbe205c3c`; room 2 (108000): `d0270dfbb73bf933`; Phantom Ganon intro (176011): `e3d45baa55b67ec4`,
  `5b75bf512fff28e7`, `8e24edf0da3277d4`, `e03d7dba77d9d9ac`; fight (179400-180000): `99c5e3410572fc4f`,
  `11fd783ad9dbc279`, `3b46fb5911cb510f`, `48ede4ee07076664`, `b2e6ca7ae08bf7b9`, `878f01211b4678fc`;
  earlier sessions: `809b2476a1844bb3`, `d933e35830f58c70`. The six ~20 KB ones (rooms 16, 3, 2) are generic
  per-pixel variants (`lighting ... missing=6`) of specialized texts the pack has as compiled stages only
  [INFERENCE: from the reference pack, whose texts are not all in its shadercache]; their draws were drawn
  natively (`native=134061`), and are lit per-pixel once packed (their path variants come from the same
  text). All 22 are in `workshop-OOT/shaders/console-missing/` for the next build.
- **Pack, offline (the build's step, `retuned-switch-prep:local`, perf26 tree):** `own.pack` 1545 stages
  compiled, 0 failures, no stage uses scratch; merged with the reference `deko3d.pack`: 1604 stages (0.2.0:
  1506), 14.4 MB. All 22 texts and their 82 lighting variants are in it (room 14's at 2048-2304 bytes,
  14-16 registers; the boss's 1280-2304 bytes, 7-14).
- **Code: per-pixel keeps the parametric fallback native** (`Deko3d::RefuseLightingBase`,
  `gfx_deko3d_lighting.h`, used by `ResolvePicaProgram`): a draw whose specialized text the pack lacks
  shades natively under Per-pixel, as one whose variant is missing already does, until the pack has the
  text. Toon and Native are unchanged, as are specialized draws and 30 FPS. Counted:
  `lighting (frame) ... ineligible=… (spilling base=… parametric base=… no depth write=…)`, and
  `programs (frame)` `parametric=D/0` under Per-pixel (lit parametric draws 0).
- **Expected [INFERENCE, not measured]:** room 14 with the pack: no parametric draw, its layers on
  2.3 KB programs with early depth; step frames from 25-37 ms at 2.25 to the 6-12 ms of rooms 13/20/2,
  60 FPS, DRS climbing to 2.75-3.00. Phantom Ganon: `parametric` 22-28 → 0, `fragdepth` 24 → 2-3, the
  80-182 ms frames gone, `busy_ms` median 9.3 → 6-9 at 2.25-2.5. Rooms 16/3/2: the six variant draws lit
  per-pixel (a few tenths of a ms more). Rooms 7, 8 and the Meadow change only with Dynamic. The code rule
  changes nothing where the pack covers the scene; in a scene it does not cover, each lit fallback draw
  loses its per-pixel body (about 4-10% of its program).
- Tests: `oot3d_deko3d_lighting_tests` (`TestLightingBase`); guards "logs26".
- **Console check (2 minutes, Per-pixel, 60 FPS, Resolution at 60 FPS = Dynamic, Performance mode off):**
  Forest Temple room 14 30 s (look across the glowing surface), rooms 7 and 8 20 s each, Sacred Forest
  Meadow 20 s, Phantom Ganon (a save before the boss door) 30 s of attacks. Then send `logs/`:
  `deko3d.txt` has no `not in the pack` line for these places, `programs (frame)` `missing=0` and
  `parametric=0/0`, `depth (frame)` `fragdepth` 2-3 in the boss; `perf.txt` room 14 and `moriboss` windows
  at `level=full`, `new_fps` ~60, `busy_max_ms` under 16; rooms 7/8/Meadow at `drs_scale` 2.5-2.75 and ~60.

### Landing roll (N64): L3+R3 > Game > Gameplay (`config/no_landing_roll`, 07/11, on by default)
- **Seen (OoT3D since 2011, GameFAQs "Link no longer rolls after jumping off a high cliff"):** after a run
  jump off a ledge, Link never rolls on landing, even with the stick held forward; he still rolls after
  walking or dropping off a ledge.
- **Cause (EUR code.bin, Capstone):** the N64 roll branch is still in the fall action `FUN_004bba4c`
  (`Player_Action_8084411C`): `0x004BC0E8..0x004BC160` (fallDistance `<= 80` short landing, `< 800` with
  stick forward and nothing carried → `Player_SetupAction(Player_Action_Roll 0x00492A5C)` + the landing-roll
  animation at 1.25, then the exit, without the fall-damage call `FUN_002bc420` at `0x004BC16C`). What
  OoT3D dropped is the mid-air `LinkAnimation_Change(normal_landing)` (N64 `z_player.c:9604`): at
  `0x004BBE10` it stores only actionVar2 = -1. A run jump keeps its animation (id `0x6B`) to the ground and
  the run-jump-end check at `0x004BC080` (`ldr r0,[r4,#0x284]; cmp r0,#0x6B`) wins over lock-on, short
  landing and roll. Player fields: animation `+0x284`, stateFlags1 `+0x1710` (carrying `0x800`, hostile
  lock-on `0x10`, = `Player_CheckHostileLockOn` `0x003518CC`), stick ring index `+0x222A` (u8) and
  directions `+0x2231` (s8[4], forward 0), actionVar2 `+0x2238`, fallDistance `+0x2282` (s16).
- **Fix (no generated-code change, shards and PGO profile untouched):** `0x004BC080` is a block-entry hook
  (`oot3d_native_a32_window_setup.cpp`); the policy (`oot3d_native_a32_projection_policy.cpp`) reads the
  player at r4 and, when `DecideLandingRoll` (`oot3d_landing_roll.h`) says Roll, leaves the whole-AOT graph
  with the block's registers and resumes at `0x004BC120`, the game's own roll setup in the same function
  and stack frame. Roll = run-jump animation, actionVar2 < 0 (the fall passed the point where N64 changed
  the animation; a jump that lands before it keeps the run-jump end on both), no hostile lock-on,
  80 < fallDistance < 800, stick forward, not carrying. Everything else runs the game's own landing; falls
  of 800 or more still hurt. Both PCs are block starts and dispatch entries of the title module
  (`fork-gen-7baf1fde8b-pgo`, shard 033); the hook only diverts under whole-AOT execution (always on in
  the product).
- **Option:** L3+R3 > Game > Gameplay > "Landing roll (N64)", applied at once; off writes
  `config/no_landing_roll` (`oot3d_gameplay_settings_panel.cpp`). Cost: one hook per landing.
- **Check (one minute) [INFERENCE: heights not measured]:** Kakariko Village, climb the lookout tower ladder
  and run off the top platform (Link auto-jumps): stick held forward → roll, no damage, no stun; stick
  released in the air → the game's landing with the small fall damage (N64: half a heart) and the stun.
  Any drop that costs the small damage without the stick is in the 400-800 range (800 or more costs the
  big one, and never rolls). With the option off, holding forward gives the old OoT3D landing (no roll,
  damage).
- Tests: `oot3d_landing_roll_tests` (falls 80/81/400/799/800, stick forward/released/back/side, carrying,
  lock-on, run-jump end, walked off; the same cases through guest reads at each stick-ring slot; the
  config file). Guards "Landing roll".

### Roll Dash (11/09, issue #6)
- **What:** L3+R3 > Game > Gameplay > "Roll dash" (`config/roll_dash`, present = on; **off by default**, so
  0.2.0's behaviour is unchanged until the player turns it on). Keep A held after a roll and Link dashes
  out of it, faster than his run (adult 1.425x, child 1.35x, heavy boots 1.25x, airborne after two
  updates 1.18x), until A is released, one of 3.0's cancel bits is set in stateFlags1 (`0x08A02000`) or
  `FUN_0037577c` (Gameplay_InCsMode) says no. With the mod's animations Link plays the dash run
  (`nml_dash`, `ft_dash_long`, ... answered for his archive) and the roll is slowed to 0.8/1.0/0.685 to
  match them; without them the roll and the run are sped up on the native animations (roll 1.425x).
  Applied at once (the hooks read the flag at each host frame).
- **Where from:** "OoT3D: Single Screen Experience" 3.0/3.1 by M-1, as coccofresco ported it to typed host
  code in upstream TriAevum (GPL-3.0-or-later): `5acf8138` (the dash state at `Player_Update`, the speed
  sites, the roll animation site, the CSAB answer from `zelda_link_ext.zar` in a host-reserved guest
  region), `54fe8edf` (3.1's cross-fade between the dash and the run: the pose fades over six 30 Hz
  updates through `AnimationContext_AddEntry` / `AnimationEntry_DecodeFrame` /
  `AnimationEntry_InitInterpAll` into a joint page, the speed eases between the two rates), `5b34bd61` +
  `3c2ed0f3` (Navi's follow action `FUN_00129474`: her reach-timer expiry during a dash sends her into the
  hat, block `0x00129680`, instead of the native give-up that leaves her out; upstream #91 #95 #99) and
  `a3eeb1e2` (while A is held the dash calls `FUN_0037577c` from the `Player_Update` entry and the call
  returns there with the query's registers: the PlayState/player probes must observe only the title's
  call, or the scene view loses its scene, camera and environment for as long as A is held). The fork
  keeps only the dash: `oot3d_roll_dash_runtime.{h,cpp}` is upstream's `TopScreenGameplayRuntime` without
  its other options; `oot3d_top_screen_link_ext.{h,cpp}` (the ZAR v1 image builder) is upstream's file.
- **Hooks (block-entry hooks, `oot3d_roll_dash.h` `kRollDashHookPcs`, source `roll_dash` of
  `oot3d_native_block_entry_hooks.cpp`):** `0x001E1B54` Player_Update (dash state; already gated as `base`),
  `0x0012966C` Navi's reach-timer expiry, `0x00251B40` / `0x00251D34` the run's turn and move speed loads,
  `0x002BE8B0` FUN_002be660's roll animation call (scale + cross-fade), `0x0034807C` ZAR_GetCSABByIndex.
  Upstream ran them from its candidate dispatch; here the window's block-entry policy
  (`oot3d_native_a32_projection_policy.cpp`, after the landing roll) calls `RollDashRuntime::Execute` and,
  when it redirects, leaves the whole-AOT graph at the target with the registers it set
  (`Oot3dWholeAotExitAt`, as the landing roll does). A native call sets r14 to the hook PC, so its return
  re-enters the hook, which restores the caller (dash query) or issues the next call (cross-fade). Off,
  `ShouldObserve` is false at every PC: the hooks are always in the list (the menu turns the option on at
  once), so the block-entry callback runs at them, but nothing is read, written or redirected. Outside a
  dash the roll site keeps the native block (no exit). The window refuses a hook its linked whole-AOT code
  does not gate (`Oot3dWholeAotHookGatesError`): **0.2.1 needs whole-AOT code generated with
  `--sparse-block-entries` and this `whole_aot_hook_gates.json` (335 PCs, five new).**
- **Guest regions:** the image of `zelda_link_ext.zar` at `0x06000000` (slots `[age][16]` whose address
  stands for a native archive entry; Link's archive table stays native, its destructor frees every entry)
  and the cross-fade joint page at `0x06210000`, both outside every CTR mapping. A mapping rebuilds the page
  table, which guest code must not be running for: `UpdateRollDash` maps them at the host frame start
  (`oot3d_native_a32_window_frame.cpp`, after the TopScreen config) and after a state load, never from a
  hook. Savestates defer while a dash native call is in flight; a load resets the host state
  (`RollDashRuntime::Reset`, `oot3d_native_a32_window_savestate.cpp`) and the next `Prepare` maps the
  regions again or refreshes a foreign image (magic + content hash). Upstream's `RestoreLinkArchive` (archive
  entries patched by its builds before `5acf8138`) is not ported: this fork never patched them.
- **Animations on the console:** the TopScreen import (`oot3d_topscreen_import.cpp`) now also extracts
  `SingleScreen_3.2.2/<EUR|USA>/Emulator/load/mods/<title id>/romfs/actor/zelda_link_ext.zar` (the RomFS's
  region; the 3DS-hardware folder as fallback), checks it (186,404 bytes, SHA-256 `06d60e05...5902`, the
  file upstream pins from 3.0, identical in all three region folders of 3.2.2) and installs it as
  `config/zelda_link_ext.zar` beside the HUD outputs (receipt `link_animations_sha256`). 3.0's and 3.2.1's
  copies are not pinned (no extraction from those archives).
- **0.2.0 installs** (pack and HD art present, archive deleted) are not asked anything at start while Roll
  dash is off. Turned on without the animations, the dash works on the native run, the option's help text
  says the animations are missing and how to get them, L3+R3 > Updates says so too, and the **next start**
  offers the 56 MB download with its own text (A download, B not now, X never; a "never" given before also
  stops it, and Updates > "Offer the download at the next start" turns it back on). A
  `singlescreen_322.zip` copied to `switch/oot3dre/` is used without asking. The rebuild is the usual one
  (pack, fonts, HD art and the animations), from the player's own RomFS.
- **Log:** game log line `gameplay: landing_roll=.. roll_dash=.. animations=ready|unavailable (reason)|-` at
  start and on each change; perf line `roll_dash: queries frames answers speed blends poses navi` per
  window while it is on.
- **Not ported:** quick put-away (ported on its own since: next section), aiming reticle, 3D rain, upstream's 3.0 landing-roll fix and floor-web
  fix (this fork keeps its own N64 landing roll at `0x004BC080`, independent of the dash), the standard
  TopScreen profile (`10366406`), the `TRIAEVUM_DASH_TRACE` / `TRIAEVUM_SCENE_VIEW_TRACE` diagnostics.
- **Check [not done on the console]:** Kokiri Forest, roll with A and keep A held → Link dashes (dash
  animation with the animations installed); release A → the pose fades back to the run; dash past Navi
  while she returns → she goes into the hat. With the option off, nothing changes.
- Tests: `oot3d_roll_dash_runtime_tests` (off observes nothing; the query and its register restore; the
  roll/run/airborne scales at the three speed sites; the idle word; a blocked query; Navi; the CSAB answer
  from a mapped image; the cross-fade's four native calls and a refused re-entry; a state load without the
  regions; the log lines; the config file), `oot3d_top_screen_link_ext_tests` (upstream's),
  `oot3d_topscreen_import_tests` (extraction pins, install, offer rules; `--link-animations
  singlescreen_322.zip` checks the real archive), `oot3d_native_block_entry_hooks_tests`, the census
  check. Guards "Roll dash".

### Damage taken, Quick put away, Unmirrored Master Quest, Simple shadow (11/10, issue #8)
- **What:** the four options of "OoT3D: Single Screen Experience" 3.2.2 by M-1 asked for in issue #8, in
  L3+R3 > Game > Gameplay, all **off by default** and applied at once (Unmirrored Master Quest at the game's
  next read of the flag, below):
  - "Damage taken" (`config/damage_multiplier`: `2` to `10` or `ohko`; no file = normal): Link's damage
    times 2 to 10, or any hit fatal. Healing is unchanged; Master Quest still doubles the result and the
    double defence still halves it, as in the mod.
  - "Quick put away" (`config/quick_put_away`, present = on): after Link uses his sword or an item, A offers
    Put Away one frame later instead of 30 (a second at 30 Hz).
  - "Unmirrored Master Quest" (`config/master_quest_unmirrored`, present = on): Master Quest's dungeons,
    enemies and switches in the unmirrored world.
  - "Simple shadow" (`config/simple_shadow`; since 0.2.4 `off` = off and on otherwise, see "0.2.4 defaults"; **Switch only**: the deko3d backend draws it):
    Link's whole body flattened onto the floor along the scene's light, instead of his two foot spots.
    Since 11/11 it is in L3+R3 > Video, after Grass, with the other renderer options (same file, still off
    by default until it has been seen on a console and its GPU cost measured). Since 11/12 two options
    follow it there: "Shadow method" (`config/simple_shadow_method`, below) and "Shadow in cutscenes"
    (`config/simple_shadow_cutscenes`, present = on, off by default). The methods are gone since 0.2.4.
- **Damage (EUR code.bin):** every change of Link's health goes through `Health_ChangeBy` (`0x00352DBC`,
  r1 = the change, a sign-extended s16, negative for damage; health in sixteenths of a heart at save context
  +0x44). After its entry the game doubles damage in Master Quest (flag read at `0x00352DCC`) and halves it
  with the double defence (+0x51). The hook at the entry multiplies a negative r1 before both, where the mod
  does: at most -0x3FFF, so the doubling still fits the s16; "one hit" is -1025, more than 20 hearts (320)
  after the halving (`oot3d_damage_multiplier.h`).
- **Quick put away:** `Player_UpdateContextActionAndSequenceState` (`0x003C45F4`) gives Link a 30-frame wait
  before the put-away action is offered: `mov r0, #30` at `0x003C49CC`, stored at player +0x21B by
  `0x003C4B00`, which counts it down. The hook sets r0 to 1 and leaves the whole-AOT graph at the store
  (`Oot3dWholeAotExitAt`), as upstream TriAevum's TopScreen gameplay option does (coccofresco,
  `oot3d_top_screen_gameplay_runtime`, after the mod's 3.0; 3.2.2 also stores 1). Whole-AOT execution only,
  always on in the product (`oot3d_quick_put_away.h`).
- **Unmirrored Master Quest:** the game reads Master Quest (save context +0x0E, `0x00587966`) in about 90
  places; most choose Master Quest's content, `Health_ChangeBy`'s doubling among them, the others mirror the
  world (the frame's and the scene uniforms' setup, the cull mode, the camera, Link's turn, cutscene
  transforms, three textbox paths, the pause maps, markers, cursors and icons, the motion sensors). The mod's
  3.2.2 `code.ips` for the EUR game patches 25 of those `ldrb rX, [rY, #0x0E]` (a branch to a stub that loads
  its copy of the flag into the same register), taken where `FileSelect_CopyActiveSaveBuffer` reads it (a
  file load, the pause menu's close). Here a hook at the instruction after each read clears the register it
  loaded (`kMasterQuestMirrorReads`, `oot3d_master_quest_mirror.h`), and the setting is taken at
  `0x002EAFBC`, the `FileSelect_CopyActiveSaveBuffer` block that reads the flag. A change at the pause menu's
  close takes effect whole: the reads that depend on the flag run every frame or every use, the cull mode
  too (`0x0054CC30`, 0x901 normal, 0x900 mirrored, read by `CmbRenderer_SetRenderState` and
  `PicaMaterialState_EmitCullMode`, written every frame by `GameRuntime_InitializeRenderSubsystemState`
  inside `Graph_ThreadEntry`'s frame loop, `0x004162CC..0x004163C8`). **The table adds 8 reads the mod
  leaves** (33 in all; the analog stick came later as the 34th, see below), each the same mirroring as a read the mod patches: the motion sensors
  (`Graph_ThreadEntry` stores the flag at `0x005C594C` +160 every frame, and
  `HidCalibration_UpdateMotionState` negates two of their axes when it is set: the Switch's gyro aim reaches
  the game through that path, so without it the aim would turn the wrong way in the unmirrored world) and
  seven pause reads that run the same arithmetic as the mod's read of their function on another branch
  (`PauseTouchButtons_UpdateActionGridGeometry` twice: (s17 - x)·s20 - s18 and 320 - x;
  `PauseRenderGroup_DrawAnimatedMask`: x reflected about 160; `PauseDetail_UpdateDungeonMapMarkers` twice:
  116 - x; `PauseQuestPage_UpdateCursorGeometry`: s21 - x for each corner; `PauseDungeonItemPanel_SubmitModels`:
  the left/right layout). The mirror of a view built on `Gameplay_Draw`'s own stack
  (`Gameplay_UpdateViewProjectionState`, `0x0046406C`: diag(-1, 1, 1) into its three matrices, as the mod's
  read `0x004790A8` does to another view) is left as the mod leaves it. **The analog stick's x negation
  (`0x0041AB34`, in the stick pass that `Input_UpdateGlobalStateAndCopySnapshot` tail-calls; the mod's input
  hook at `0x00416350` adds its D-pad-as-stick after it and negates that the same way) was left too until
  issue #33 (12/23): the game compensates the mirror in the stick itself, so unmirrored Master Quest turned
  Link the wrong way on left and right. It is now the 34th hook, `0x0041AB38`, which clears the loaded
  flag so the `vnegne` at `0x0041AB3C` does not run.** The port's own Master Quest readers follow what the game runs with
  (`MasterQuestMirrorShown`): the TopScreen free camera's horizontal inversion
  (`oot3d_top_screen_camera_guest.cpp`) and the pause map's inset (`oot3d_top_screen_mod_profile_quest.cpp`).
  The UI contract keeps the flag only as save content.
- **Hooks and the title module:** all 38 are always in the block-entry list (sources `gameplay_options` and
  `master_quest_mirror` of `oot3d_native_block_entry_hooks.cpp`), inert while their option is off:
  `0x00352DBC`, `0x003C49CC`, `0x002EAFBC`, `0x00297E04` and the 34 mirror hooks. `whole_aot_hook_gates.json`
  gates them (372 PCs, 37 new at the time; the census check passes). The damage, put-away, apply and shadow PCs, the
  put-away store and the shadow's return to Actor_Draw (`0x002D649C`) are already block starts and dispatch
  entries of the current title module (`fork-gen-432c798dde-674182a5-pgo`);
  the 34 mirror hooks fall inside blocks, so `whole_aot_observed_sites.json` lists them (80 sites, 33 new at the time; the 34th added one)
  for the generator to start a block at each. No guest override covers a hook. **The next release needs the
  whole-AOT code regenerated with both files:** the window refuses a hook its title module does not gate
  (`Oot3dWholeAotHookGatesError`), and product builds refuse a title module that does not start a block at
  every one of these PCs (`Oot3dGameplayOptionBlockPcs`, `oot3d_native_a32_window_setup.cpp`).
- **Log:** game log line `gameplay: quick_put_away=.. damage=.. master_quest_unmirrored=.. simple_shadow=..
  shadow_method=.. shadow_cutscenes=..` at start and on each change, beside the Landing roll / Roll dash line
  (`oot3d_gameplay_options_log.h`); "(applies at the next file load or pause menu close)" while the Master
  Quest setting waits for the game's read. `logs/deko3d.txt`: `shadow: frame .. <method>, N meshes opacity ..
  height .. | frames (per method), meshes, skipped, frames without the stencil bit, full stencil clears` at the
  first shadow frame and every 1800 after. `perf.txt` (dkperf): `shadow_<method>_ms`, `_max_ms` and `_frames`
  for each method that drew in the window ("Shadow method", below).
- **Check [not done on the console; needs the regenerated title module]:** Damage taken 2x, then one hit:
  an enemy's hit costs twice its usual damage, then any hit is fatal; a recovery heart still heals a heart.
  Quick put away: swing the sword, A offers Put Away at once instead of a second later. Unmirrored Master
  Quest: load a Master Quest file: the world and the pause maps unmirrored, the Deku Tree still Master
  Quest's; pushing the stick right walks Link right (the mod leaves the stick's negation: this is where it
  would show); aiming with the gyro turns the way the console turns; the pause screens'
  cursors, touch buttons and dungeon map markers on the same side as their maps and icons; the sky and the
  sun where they are in the normal game (the view the mod leaves); turning the option off in game mirrors the
  world again when the pause menu closes. Simple shadow: Hyrule Field by day, Link's shadow is his body's
  shape, away from the sun, and the sword's swing shows in it; jumping, it tilts under him and fades; on
  Epona, only Epona's shadow; with the 60 FPS mode, it moves with him on every frame.
- **Simple shadow, the game's side (`oot3d_simple_shadow.h`):** Link's shadow is `Player_DrawFeetShadow`
  (`0x00297E04`), called by Actor_Draw through shape.shadowDraw (`blx` at `0x002D6498`): unless he rides Epona
  (stateFlags1 `0x00800000`) it tail-calls `ActorShadow_DrawFeet` (`0x001D04F4`), the two foot spots below 200
  units over the floor and, over 20, the round shadow at 0.3 of his shadow scale (adult 90, child 60). The
  mod's 3.2.2 replaces that branch (payload `0x00600F88`): for the player, not on Epona, stateFlags2
  `0x20000000` clear, with a floor whose normal is at least 0.3 (CollisionPoly normal: s16 x, y, z at
  +0x0A/+0x0C/+0x0E in 1/32767, as the title's own readers load it), from 50 units under it to 1500 over it
  and a shadow alpha, it draws its body shadow and runs the foot shadows at alpha 0, which keeps their floor
  bookkeeping (feetFloorFlags). The hook at the entry decides the same, writes the alpha 0 and points r14 at
  itself: ActorShadow_DrawFeet returns into the hook, which puts the alpha back and leaves the graph at the
  caller (`0x002D649C`, a dispatch entry). It starts only from whole-AOT code and only while the renderer
  says it draws the body (`PlayerShadowBridge::RendererReady`, set by deko3d once its program loads; never on
  the PC renderers): otherwise the game keeps its foot shadows. A return that arrives outside compiled code
  (it should not) runs the block again with the call's arguments: the foot shadows once more, visible, then
  the caller. A new call while the hook still waits (r14 the caller's return, where the foot shadows' own
  calls leave it inside them) puts the alpha back first. Savestates wait for the return; a load resets the
  hook. The
  frame's shadow (actor, the floor point under him and its normal, his height, the opacity) goes with the
  native frame to the renderer (`PlayerShadowBridge`, as `GrassInteractionBridge` carries the grass
  colliders; a 60 FPS in-between frame blends its two frames). Opacity, the mod's (`0x005FDC4C`): 180 at its
  default darkness, times shadowAlpha/255, times the game's round-shadow fade 1 - min(h, 150)/350 that the
  rise (a smoothstep from 40 to 140 units, `0x005F96F8`) undoes, times max(1 - h/60, rise), times 0.8, with
  the payload's truncations (144/255 on the floor).
- **No body shadow in cutscenes (11/11, 0.2.3 candidate):** the hook also leaves the foot shadows while Link is
  in a cutscene (stateFlags1 `0x20000000`, `PLAYER_STATE1_IN_CUTSCENE` in the decomp; the TopScreen free camera
  stops on the same bit). Seen in logs34-36: a Temple of Time cutscene that faces Link as he plays the ocarina
  ran at 30 FPS with the body shadow and 60 without (Full resolution at scale 3, per-pixel lighting). The governor
  estimated 15.3-16.8 ms per frame without it and 16.2-17.9 ms with it, against 16.7, and dropped the in-between
  frames. Test: `oot3d_simple_shadow_tests` (TestDecision). Since 11/12, L3+R3 > Video > "Shadow in cutscenes"
  (`config/simple_shadow_cutscenes`) draws the body shadow there too, to measure the shadow methods in that
  cutscene; off by default.
- **Simple shadow, the renderer's side (deko3d, `gfx_deko3d_player_shadow.cpp`, `fast/oot3d/player_shadow.h`):**
  the mod renders his silhouette into a small texture laid on the floor (soft edges); by default his meshes
  are projected here (sharp edges), and "Shadow method" (below) draws them three more ways. Each opaque scene
  draw of his actor (NativeActorIdentity) that leaves depth to the rasterizer is captured with the state it
  bound and the target it went to (a frame can draw him into two:
  the native-dependency replay and the presented one); at each target's first grass draw point after them
  (before a translucent world draw, an overlay or the display transfer) they are drawn again with his own PICA vertex
  program, its view rows f[4..6] replaced by V·S·V⁻¹·f[4..6] (V the draw's world-to-view, S the projection
  along the light onto the floor plane lifted 0.75 units), in black at the opacity (`player_shadow_fsh.glsl`,
  compiled by `tools/oot3d/deko3d_shadow/gen.py`), with his depth test, no depth write and no culling. The
  light, the mod's: the scene's directional lights weighted by their energy (under 0.02 ignored), tilted
  toward the vertical when the strongest is under 0.35 and as he rises from 40 to 140 units; the port keeps it
  at least 0.3 over the floor (the mod has no bound). One light and floor serve all of a frame's meshes
  (taken at its first). Stencil bit `0x80` makes each pixel darken once: the shadow sets it where it lands, and a
  second pass over the same meshes (no colour, stencil op zero) puts it back to zero on exactly those pixels.
  Until 11/11 the bit was cleared over the whole target before and after the pass; clearing one stencil bit
  rewrites the whole depth and stencil image (720x1280 at scale 3), twice a frame. A whole-target clear is now
  made only once a game draw has used the bit or a savestate restored stencil, once per target until that
  happens again (`StencilClean`; the `shadow:` line counts them as `full stencil clears`, 0 in normal play). A
  frame whose own draws use that bit (the Lens of Truth may) keeps it, and the body is drawn without it
  (overlapping limbs darker; logged once). Not ported: the mod's handling of water depth (actor +0x88); the
  shadow lies on the floor under the water. Known: like the game's own round shadow, it is flat, so past a
  ledge it hangs at the floor's height; in first person and wherever the game does not draw Link, there is
  no body to project and the foot shadows stay hidden. The PC renderers do not draw it, so the menu has it
  only on the Switch.
- **Shadow method (11/12; `config/simple_shadow_method`, L3+R3 > Video > "Shadow method"):** the same
  projected meshes drawn four ways, to choose one by its GPU time (with two passes, the logs34-36 cutscene
  lost the 60 FPS frame). Default since 11/12: Mark, then cover (`kPlayerShadowDefaultMethod`; no file).
  - **Two passes** (`two_pass`): as above.
  - **One pass** (`one_pass`): the meshes darken without the stencil, so overlapping limbs darken twice or more.
  - **Mark, then cover** (`cover`): the meshes, without colour, set the stencil bit; one triangle over a
    screen rectangle then darkens where the bit is set and zeroes it (stencil equal, op zero), instead of the
    second pass over all the meshes. The rectangle is the screen box of the floor region
    (`PlayerShadowFloorRegion`): the rectangle of the shadow plane that a box about Link covers once projected
    along the light (60 units around him, 110 over his position, 60 under it but never under the floor), its
    long side along the shadow. The meshes mark only inside that rectangle (their scissor cut to it), so the
    cover zeroes every bit they set; a pose leaving the box is cut at its edge. When a corner of the region is
    behind the camera, the rectangle is the draws' scissor.
  - **Texture** (`texture`, the mod's way): the meshes, with their projection rows f[0..3] replaced too (T·V⁻¹,
    T taking the floor region to x, y = -1..1 and z = -w/2) and the viewport flip off, go flat into a 256x256
    RGBA8 silhouette (white on clear; a texel of border stays clear for the clamping sampler). After a
    fragment barrier, one quad over the floor region (its corners through the draw's projection rows and V,
    with the dialect's depth) samples it with four bilinear taps (soft edges) and darkens the floor with his
    depth test. A second target in the same frame waits for the first quad's reads before the silhouette is
    drawn again. Programs: `player_shadow_cover_vsh.glsl`, `player_shadow_floor_vsh.glsl` and
    `player_shadow_floor_fsh.glsl`; `tools/oot3d/deko3d_shadow/gen.py` compiles all four into
    `gfx_deko3d_player_shadow_dksh.h`.
  - Cover and texture fall back to two passes when the region or his camera is unknown, or a program or the
    silhouette did not load. In a frame whose own draws use the stencil bit, two passes and cover draw in one
    pass (above).
  - **GPU time:** timestamps around the frame's first shadow draw point, by the method that drew it: dkperf
    `shadow_<method>_ms` (mean), `shadow_<method>_max_ms` and `shadow_<method>_frames`, only for the methods
    seen in the window. The `gameplay:` line logs each change of method.
  - **Measured (logs37, build 34, Switch Lite handheld, Temple of Time facing Link, Full 3x, Per-pixel):**
    per frame at 307 MHz two passes 0.96-1.02 ms (max 1.67), texture 0.63-0.89 (max 1.57), cover 0.52-0.58
    (max 1.53), one pass 0.50-0.51; at 460.8 MHz (GPU clock High) 0.67, 0.44-0.49, 0.39 and 0.33-0.34.
    That cutscene still went between 30 and 60 FPS at 307 MHz with every method and also without the
    shadow (`est_full_ms` 15.9-17.6): the scene itself sits on the budget (see "Full, in-between frames
    one step lower").
- Tests: `oot3d_damage_multiplier_tests` (normal, 2x, 10x and above, healing, one hit, the clamp; with the
  game's Master Quest doubling and double defence; the config file), `oot3d_quick_put_away_tests` (the
  default, the config file), `oot3d_master_quest_mirror_tests` (the table sorted, found by its hook and not
  by the read, `Health_ChangeBy`'s doubling not in it; the setting before and after the game's read; the
  config file),   `oot3d_simple_shadow_tests` (the mod's conditions, in cutscenes with the option on or off,
  the actor and floor reads, the foot shadows at alpha 0 and their return, a change of option between the
  two, nothing started outside compiled code, a return outside it, a new call before the return, a reset, the
  config files and the method's word), `oot3d_player_shadow_tests` (the opacity at known heights, the light
  direction, the projection onto flat and sloped floors, the view-row patch with the camera in the rows or in
  the bones, the floor region standing and hanging, its screen rectangle, the silhouette rows, his camera's
  gl_Position, the frame bridge), `oot3d_gameplay_options_log_tests`, `oot3d_native_block_entry_hooks_tests`
  (the hooks in every configuration), the census check. Guards "Damage taken", "Quick put away", "Unmirrored
  Master Quest", "Simple shadow" (two passes, cover and texture among them), "Gameplay options" and the
  observed-sites check of the 34 mirror hooks.

### Version, Exit game and OTA updates: L3+R3 > Updates
- Version: CMake cache variables `OOT3D_RELEASE_VERSION` (semver, at most 15 characters, the NACP
  field; default `0.1.0-dev`) and `OOT3D_RELEASE_BUILD` (monotonic integer; default 0). Both go
  into `oot3d_build_version.cpp` only. Players see the version alone (NACP `VERSION`, the first
  line of the L3+R3 menu, the Updates tab); the build number orders releases across channels for
  the updater and appears only in `release.json` and `logs/update.txt`.
- "Exit game" (end of the menu's first line) asks for confirmation ("Progress since your last save
  will be lost.") and then closes the window from the game thread, the path HOME > Close takes:
  the render stream discards queued frames and `Finish` runs. `main` then sets libnx's
  `__nx_applet_exit_mode = 1` and returns, so libnx's exit closes the application through AM
  (`ISelfController::Exit`) instead of returning to the homebrew loader: on return hbl maps the
  next NRO into memory this process's services still hold and aborts (crash report on the console:
  `hbl + 0x3810`, 2001-0106 InvalidCurrentMemory). Ending the process with `svcExitProcess`
  (1.0.0-test.2) avoided that, but the console still reported a crash on exit.
- Updates tab: installed version; channel Stable (releases only) or Test (also
  pre-releases), saved in `config/update_channel` (default: Test for a pre-release build);
  repository `JohnUzoka/TriAevum-Switch`, or `config/update_repo` (`owner/name`). "Check for
  updates" reads `GET /repos/{repo}/releases` (unauthenticated: 60 requests an hour per address)
  and offers the highest-version release tagged `v<version>` whose `release.json` is valid and
  whose files are all assets of the listed size (and of GitHub's `digest`, when listed). A newer
  build is "Download and install", the same build "Reinstall (repair)", an older one "Install this
  older version". Release notes are the release body.
- **Check at launch** (11/10; on by default, tab checkbox "Check at launch", `config/no_update_check`
  present = off, read at launch): the tab is made once the game starts and runs the same check on
  the saved channel in the background (`SwitchUpdater::Check` with a completion callback on the
  worker). A newer build posts a host notice for 10 s, top left: "Version X is available: L3+R3 >
  Updates"; nothing downloads, and the tab shows the offer. The same or an older build, no
  network or a failed check: no notice (the tab and `logs/update.txt` say why). Cost: the listing
  and one `release.json` per launch.
- `release.json`: `{"format": "oot3dre_switch_release_v1", "version", "build" (> 0), "channel"
  ("stable" for a full release, "test" for a pre-release), "files": [{"path", "size", "sha256"}]}`.
  Paths are relative to `sdmc:/switch/oot3dre/`, `[A-Za-z0-9._-]` components, never under
  `game/`, `savedata/` or any other `savedata*` name (`savedata-backups/`, `savedata.format`),
  `savestates/`, `logs/`, `config/`, `update/`, `lab/`, `bench/`, never
  `game_language.json`, `.new`/`.old`/`.tmp`; `oot3d_native_game.nro` is required; each file's
  asset is named after its last component.
- Install (worker thread; sockets and libcurl only while it runs; libcurl follows the redirect to
  GitHub's CDN, HTTPS only, certificates checked by the system's SSL service): checks free space,
  downloads each file to `<file>.new` with its SHA-256 (mbedcrypto) and size, checks the NRO's NACP
  version, then journals the files other than the NRO in `update/pending.json` and swaps the NRO
  (`.nro` → `.nro.old`, `.nro.new` → `.nro`; Horizon cannot rename over a file). The others may
  be open (`resources.o2r` is), so the next start swaps them before anything opens them
  (`FinishPendingUpdate` in `main`; a journal for another build is dropped). Cancel or any failure
  removes the `.new` files and leaves the installed version as it was. Log: `logs/update.txt`.
- Before downloading, `SwitchUpdater` compares the original loader `argv[0]` to the managed NRO.
  Issue #19 launched a different file (`/switch/oot3dre/oot3dre.nro`), which would stay unchanged
  even after a successful install to the shipped path. Checks still work from a renamed copy; the
  Updates tab then shows the instructions in place of the install button (launch the shipped NRO
  directly or recreate the forwarder), and `Install` refuses as well. A launch without `argv[0]`
  keeps installs available, as before. Paths compare after removing `sdmc:`, quotes, case and
  `.`/`..`/repeated slashes. The launch argument never selects a write destination.
- After an install the tab offers "Close game" (confirmation), which exits like Exit game; the new
  version runs at the next launch. The loader cannot start it directly (see Exit game). Rollback:
  rename `oot3d_native_game.nro.old` back to `oot3d_native_game.nro`.
- The first-launch screens (`oot3d_switch_console_screen.h`) put stdout and stderr back after
  `consoleExit`: libnx left them on the freed console, so the game's first log line crashed
  (`ConsoleSwRenderer_drawChar`, null write) right after the import.
- Without `config/atlas_overrides.o3tu` (built on the console from the third-party TopScreen mod,
  CC BY-NC-ND, not shippable; see "HUD textures from the TopScreen mod") the game starts without
  TopScreen texture overrides instead of refusing.
- Logic and install steps: `oot3d_update_release.{h,cpp}`, tests `oot3d_update_release_tests`.

### Stable heap and less phantom work per frame (2026-10-17)
Measured (`switch-logs/interp1`, fps60, scale 2, 8.5 min): `heap_arena_mb` 631 → 1659 MB with
`heap_used_mb` ~700 MB (fragmentation of newlib's malloc, which Mesa/nouveau also use: devkitPro's
`libdrm_nouveau` allocates each BO with `memalign`).
- **Plan vector per visual frame**: a draw plan is ~16 KiB; each game frame built
  a new vector of ~200 plans (3–4 MB) for the visual frame and another for pending draws (which
  still grew by doubling), and freed those of old frames on the render thread: large blocks of
  varying sizes at 30/s. Now `Oot3dPicaVisualFrame::Draws` is an `Oot3dPicaPlanVector`, whose
  memory returns cleared to a pool (up to 6) when the frame dies; the accumulator takes from there and the
  pending vector keeps its capacity.
- **Interpolation palettes** (`ShareVisualPaletteMotions`, ~1.7 KiB per draw) were allocated on every
  sample: now a scratch buffer in the prepared transition, reused.
- **Sample views**: vertex bindings are no longer cleared between frames (without
  `HasVertexBindingOverrides` they are ignored), so the interpolated copy reuses the bytes.
- Long-running host test: `oot3d_native_pica_visual_frame_soak_tests` (1800 frames,
  180–220 draws, matching + 2 samples per frame, counted `operator new`): before 12 MB and 4.8
  allocations ≥ 256 KiB per frame; now ~0.24 MB and 0 large, constant over time.
- **Visual frame preparation (fps60) without maps or per-draw hashing**: matching between the previous
  and the new frame uses sorted lists (identity, index) with a merge join instead of
  `unordered_map`/`std::map` (compact native key of 13 × u64, no padding), and all
  scratch (marks, keys, monotonic DP table, identities) lives in the prepared transition.
  `ShareVisualPaletteMotions` uses groups and bones in reused flat vectors and runs once
  per transition (does not depend on alpha). `CmbPaletteSlots` validates the bone attribute once and
  remembers the result of the per-draw vertex scan, keyed by the shared bytes
  (immutable, held in the memo) and by the layout: in steady state the scan does not run.
  `NormalizedVertexUniformDelta` and uniform interpolation skip equal rows (exact,
  including -0.0). `perf.txt` gained `rt_prepare_ms` (matching + analysis), `rt_match_ms` and
  `rt_sample_ms` per host frame. Proof of equivalence:
  `oot3d_native_pica_visual_frame_equivalence_tests` compares against a frozen copy of the previous
  code (`..._reference.inc`) matched pairs, statistics and samples bit for bit over thousands of
  random frames (also with `-O3 -ffast-math`, ASan/UBSan and TSan `--threads`); `--bench`
  measures the cost per game frame (Prepare + samples at 0 and 1/2).
- **PICA upload rings ≤ 2 MiB** (were 8/4 MiB): nouveau suballocates buffers up to 2 MiB from slabs
  it maintains (`nouveau_mm`); above that each ring orphan was a new 8/4 MiB `memalign`
  (1610 orphans in the session).
- **ImGui without a GL context**: with the render thread, `ImGui_ImplOpenGL3_NewFrame/RenderDrawData`
  ran on the game thread, where the context is not current: everything went to Mesa's null dispatch,
  and the backend rebuilt shaders, buffers and the font atlas upload (~1 MB) every frame. That was the
  `tex_upload_kb` ≈ 1 MB and part of `gen_delete`/`gets`/`buf_reallocs` even on hold frames (the
  glperf hooks count calls from any thread). Now without a current context only the atlas is
  kept built on the CPU; nothing from ImGui appeared on screen before and that remains so.
- **Legacy UI (TopScreen HUD)**: triangles go to a 1 MiB ring via unsynchronized map
  (orphan only on wrap) instead of one `glBufferData` per draw (~29 per frame);
  the UI renderer no longer allocates per frame (insertion sort instead of `stable_sort`, quad
  in `std::array`, texture key and scratch vectors retained).

### Consecutive UI quad batching (2026-12-05)
- `oot3d_n64_ui_renderer.cpp` submits consecutive quads of the same finalized texture (or solid
  state) together, at most 16 quads/96 vertices in 3 KiB of stack scratch. Stable layer sorting and
  painter order are unchanged; layer does not select raster state in the UI backend contract.
  Tint/alpha remain per vertex, with no HUD layout, shader, texture-quality or backend API changes.
- Quad vertices are written directly into the batch span, without building and copying a temporary
  six-vertex quad. The two repeated triangle corners reuse the four computed corner vertices.
  Batching adds no heap allocation; the existing retained ordering/key scratch and texture preparation
  are unchanged. Texture resolves/cache-hit counters still record actual lookups.
- Flush before a different guest/semantic texture identity or provider revision is looked up, before
  solid/textured transitions, and at held/failed textures. Provisional quads submit immediately rather
  than remaining queued through a later resolve. Prepared replacement payloads invalidate old texture
  IDs before rendering starts. Backend draw failures propagate; `draw_calls` counts backend calls
  (including a failed call), while primitive/triangle counts cover successfully submitted quads.
- Consumer regressions in `oot3d_n64_ui_renderer_tests`: translucent overlap pixels and stable layers,
  A/B/A texture order, held/failed boundaries, relocated guest surfaces, no deleted texture used during
  provisional/final/revision replacement, exact viewport/UV/quarter-turn geometry with both framebuffer
  Y directions, nine outlined-glyph quads in one submission, and 257 glyph quads losslessly in bounded
  batches. Existing texture tests count consumed quads instead of pinning one backend call per quad.
- Operational count proof: one finalized outlined glyph still supplies 54 vertices/18 triangles but
  uses one submission instead of nine, removing eight per-draw parameter uploads and state/shader
  bindings. Vertex bytes are unchanged. This is not a measured millisecond/FPS gain; console comparison
  belongs to integration, with the same view and version-owned texture/shader bundle.
- `perf.txt` now separates completed host-overlay rendering from enqueue work:
  `ui_render_ms` is elapsed time inside `N64UiFast3dRenderer::Render` per host frame,
  including uploads or waits on that render thread; `ui_draw_calls` is actual backend
  calls per host frame. The collector reuses the
  existing render-cost clock sample, adding no clock reads or heap allocation.
  Relaxed atomic counters cross the render/game-thread boundary; work completing near
  a window boundary can be attributed to the adjacent window. These fields exclude
  guest-drawn bubbles and world rendering, so they are not the whole SariaUI cost.
  Final JSON also exposes `renderer_draw_calls` and `renderer_triangles` alongside
  existing renderer totals. `ui_submit` remains build/preparation/queue time; GPU
  `tail_ms` and queue submission counts are not UI-only render measurements.


### Discrete native light controls in interpolated pictures (2026-12-05)
- Report: brief black flashes of Link, chests and grass while targeting a Big Skulltula
  in the Deku Tree's first area and charging a spin attack. The reporter could not
  provide a 60 Hz capture; this scenario is sufficient to guide console testing.
- Proven defect: recovered CMB light-direction W lanes are equality selectors, not
  continuous values. Interpolating a handoff `(1,0) -> (0,1)` produces `(0.5,0.5)`;
  neither matches the enable reference, so both direct and ambient contributions
  disappear between lit endpoints. Native shader recognition follows MOV/CMP
  instructions; the reconstruction makes the same equality test.
- `oot3d_native_pica_visual_frame.cpp` now uses matching, available recovered surface
  metadata rather than fixed register numbers. Selectors and their equality reference
  remain discrete. Direction/diffuse/ambient tuples interpolate only when enabled at
  both endpoints; otherwise the current tuple is retained because disabled payloads
  may be zero or stale. Selector-only preservation was insufficient for that case.
  Exact endpoints are preserved. Native 30 Hz rendering, shaders, fragment LUT rules,
  hooks, cadence and user settings are unchanged; the reference semantic contract
  receives the same correction.
- Consumer regressions cover activation/removal, equally lit handoffs, changing
  references, zero/stale inactive data, relocated layouts and metadata admission,
  unrelated lanes, endpoints, direct/full/prepared paths and randomized equivalence.
- Attribution limit: no console evidence yet ties the reported Skulltula/spin flashes
  to an actual enable transition. Native cuttable CMB bushes may share the corrected
  mesh path. Generated deko3d grass instead decodes independent native XYZ/RGB light
  records and does not test W; it cannot inherit the reader's lost ambient/reference.
  Do not claim the entire grass/Navi report fixed. Test 30 versus 60 and Native versus
  Per-pixel at the same action; correlate actual draw/frame kinds and light tuples.
- Console test (12/05, private `0.2.11-warp.2`): Normal Quest Deku Tree room 0,
  upper walkway near an `En_St` Big Skulltula. Actual lock-on, sword charging and
  released spin effects were captured. At 1224/461/1600 MHz, 60 Hz windows contained
  75 native steps plus 75 full in-between frames per 150 presents, with no reduced or
  dropped samples. The 30 Hz reference contained 150 steps and no in-between samples.
  No black flash appeared in the limited screenshots. This is not a continuous 60 Hz
  recording, a pre-fix hardware comparison, or proof that every reported flash is gone.
  Host-overlay render duration was about 0.16 ms per host frame with 21 backend calls;
  that is not total SariaUI cost and has no measured unbatched comparator here.
  Evidence: `~/oot3d-work/warp-check/evidence/black-*.jpg` and `black-spin{60,30}-perf.txt`.
  Original NRO/settings restored, all three saves verified unchanged, empty `fps60`
  marker restored after the 30 Hz test, input cleared without detach, console released.


### Per-GL-program heap on Mesa 26 (2026-10-17)
- With Mesa 26 the heap grows ~6–8 MB per new PICA program (20.1: ~1.5 MB). Mesa 26 converts the
  GLSL to NIR already in `glCompileShader` and keeps that NIR in the shader object; since the shaders
  stayed attached to the program, `glDeleteShader` only flagged them and the NIR lived along with the program.
  `LinkPicaGlProgram` and the scanout program now do `glDetachShader` before deleting.
  Measured on the host (Mesa 26.2.2, iris and llvmpipe, real 30 KB PICA VS): −2.0 MB per program
  (iris 8.6 → 6.6 MB).
- The rest is the driver's: Mesa 26's nvc0 keeps the whole NIR (`nvc0_program::nir`, only used to
  retranslate when the number of clip planes changes) in addition to st/mesa's serialized NIR; 20.1
  kept only TGSI tokens. Reducing this requires a Mesa patch (serialize `prog->nir` after
  `nvc0_program_translate` and deserialize only on retranslation).

### GPU: ZCULL/early-Z on nvc0 and exact savings `config/gl_gpu_lean` (2026-10-17)
**What Mesa 20.1 (nvc0) does** (source in `mesa-cache/work/mesa-20.1.0-rc3`):
- **ZCULL never turns on.** `nvc0_screen.c` writes `ZCULL_REGION = 0x3f` ("deactivate ZCULL") at screen
  creation and `nvc0_validate_zcull` is under `#if 0`; no path reactivates it. devkitPro's
  `libdrm_nouveau` even does `nvGpuChannelZcullBind`, but with no region configured the hardware doesn't use it. Depth
  format, clears or state don't change that: ZCULL (nfsmw-nx's ~2 ms) only with a Mesa patch
  (port deko3d's region/storage/invalidation configuration, which enables ZCULL by default)
  or with deko3d/NVK.
- **Per-pixel early-Z is automatic** on Maxwell, unless the fragment program header says
  it kills pixels (`discard` anywhere in the GLSL → `usesDiscard` → `hdr[0] |= 0x8000`),
  writes depth (`gl_FragDepth` → `hdr[19] |= 0x2`, and Mesa also sets `ZCULL_TEST_MASK = 0x11`) or
  writes memory (image/atomics → `hdr[0]` bit 26). Depth function, blend or logic op don't disable
  early-Z.
- Depth compression: devkitPro's libdrm reports version `0x01000202` (≥ `0x01000101`), so
  nvc0 picks compressed memory types for Z24S8; clearing depth **and** stencil of the whole
  buffer is the case the hardware can resolve by just marking the tiles.
- The PICA programs were already right for early-Z: in specialized mode (the only one used on GL; the
  parametric/uber one is Vulkan-only) `discard` only exists with PICA alpha test enabled (function ≠
  ALWAYS) and `gl_FragDepth` only outside the "raster depth" form (`Oot3dPicaFragmentDepthIsRasterDepth`:
  scale -1, offset 0, z-buffering). That's why the shaders were **not** touched (changing the source
  invalidates Mesa's shader cache with no proven gain). The remaining cases are counted (below).

**`config/gl_gpu_lean`** (on by default; `0` disables for A/B; desktop `TRIAEVUM_GL_GPU_LEAN=0`),
`gfx_opengl_pica_gpu_lean.h` (no GL, tested in `gfx_opengl_pica_gpu_lean_tests`):
1. **Logic op COPY with blend off → logic op off.** Every opaque PICA draw reached the
   hardware with `LOGIC_OP_ENABLE = 1` (Mesa doesn't filter COPY), a ROP operation that may read the
   destination. COPY = s per the spec.
2. **Blend ADD with source ONE and destination ZERO (color and alpha) → blend off** (s·1 + d·0 = s).
3. **A draw with no effect is not emitted**: empty color mask, or blend that keeps the destination
   (ZERO/ONE/ADD), or logic op NOOP; and no depth write, no stencil that changes, no image
   (Shadow2D producer is never skipped). Prior state and uploads stay the same.
4. **Depth fill on a target without stencil in PICA (D16/D24)** also clears the stencil of the D24S8
   renderbuffer: the frontend only enables the stencil test with format 3 (D24S8), so that plane is never read
   or written; the clear becomes a full depth+stencil one instead of masked.
- Proof of identical image: the unit test compares the GL per-fragment operations model
  (all 256 destination colors × dense source sweep, including outside [0,1]); and a pixel
  check on real GL (windowless EGL, Intel UHD 620 and llvmpipe, 20 random scenes of 300
  triangles per case, 257×193): 0 color bytes and 0 depth values differing in all four cases (the
  same check flags millions of differences with XOR instead of COPY or without the depth clear).
- **On the console**: same still scene (market, fixed camera, frame paused via the menu), one album
  screenshot with `gl_gpu_lean` absent and another with `0`; compare pixel by pixel on the PC (the
  album capture is JPEG: compare with tolerance or use the homebrew's PNG captures, if any).
  To measure: `config/gpu_timing` with and without `gl_gpu_lean`, same scene, `step_gpu_pica_top`.
- Expected gain: uncertain without measuring. (1) hits nearly all opaque draws in the scene — if the Maxwell
  ROP reads the destination with logic op on, that's ~4 B per opaque pixel drawn (≈ 3.3 MB per overdraw
  layer at 960×853), something like 0.2–0.6 ms on the full frame; if it doesn't read, ~0. (2)/(3) depend on
  how many draws the game sends that way (counted). (4) ≤ 0.1–0.2 ms per clear.

**New counters in glperf** (`config/gpu_timing`, per host frame and type): `n_fs_discard`,
`n_fs_depth`, `n_fs_image` (draws whose program disables early-Z), `n_blended`, `n_logic_copy_off`,
`n_blend_identity_off`, `n_noeffect_skipped`, `n_full_depth_clears`. With them we can decide whether it's worth
specializing further (e.g. replacing `gl_FragDepth` with `glDepthRange` — not done: depth rounding
in hardware × shader may differ in the last bit and change LEQUAL/EQUAL tests).

**glperf sampling fixed**: with fps60 step and intermediate frames alternate, and
`FrameSerial % 30 == 0` always landed on the same type — no `perf.txt` had `step_gpu_*`. Now the
sample advances one frame every block of N (one per block, alternating parity).

**Evaluated and not done (no proof of identical image or no gain):**
- Reordering draws / "sky last": without ZCULL, sorting only helps per-pixel early-Z when
  opaque comes front to back; PICA requires the game's order for blend, depth EQUAL and stencil, and the
  backend has no safe marker in PICA state saying "this draw is the sky" (only heuristics by
  texture/state, which can be wrong and change the image). High risk, uncertain gain.
- "Copy-less resolve" of the display transfer: the copy (0.2–0.8 ms measured) would have to be deferred until the
  target is rewritten, and it is rewritten every frame (the display image is re-presented on
  hold frames/reused EASU): the copy would just move elsewhere.
- Full-screen passes: the window clear and the repeated copy are already skipped (`gl_lean`); RCAS
  (~1.9 ms) and the UI (~1.5 ms) change the image if removed.
- Shaders: the specialized one already has branches resolved at generation; without per-program measurement it's
  not worth invalidating the shader cache.

### Game Over without the "Continue?/Save?" prompt (2026-10-17)
- Symptom: on dying, "GAME OVER" appears (with the fade running too fast) and the choices never
  appear (one frame at most); the Game Over controller layer disappears. It didn't depend on Mesa.
- Cause: OoT3D's Game Over is drawn by the bottom-screen controller; TopScreen migrates the
  choices to the top screen after 60 draws of delay + 24 fade steps (2.1.1
  `005CF75C`/`005CFB38`) and composites them into the frame (viewport 0,40,480,320, auxiliary `PauseUi_Draw`, then
  the native draw `0x00427A3C`; `docs/TRIAEVUM_ISSUES_45_46.md`). In the product this is done by the hook
  at the `0x00427A3C` entry. Since the upstream commit that enabled the whole source port in
  product builds (80ef0f6), the `0x00300544` call also ran the mod route with the SAME state: delay and
  fade advanced twice per frame and, once the fade finished, the call suppressed the native draw, so the
  `0x00427A3C` hook (which draws the choices) never ran again.
- Fix: with the `0x00427A3C` hook active (product), the `0x00300544` call only diverts to the
  native draw in scene 3 (Game Over); scene 7 and development builds keep the mod route.
  Policy in `TopScreenRendererVisibilityCallDefersToGameOverDraw`
  (`oot3d_top_screen_mod_profile_pause.cpp`); test in `oot3d_top_screen_mod_profile_tests`
  (simulates the frames: before ≤ 1 composited frame, now every frame from the 84th on).
- **Console test** (`config/debug_force_game_over`, off without the file): zeroes health once
  after N seconds of normal play (file text = N; empty = 10; `0`/`off` disables),
  via SaveContext memory (`0x0058799C`); death, Game Over and the choices are the native ones.
  Desktop: `TRIAEVUM_DEBUG_FORCE_GAME_OVER=10`. Load a save, wait, and check: "GAME OVER",
  then "Save?" Yes/No centered, then "Continue?"; No/Yes must return to the game with 3
  hearts or go to the title. Delete the file afterwards (fires once per session).

### Giant polygon in 1st-person aim: clipping at the near plane (2026-10-17)
- Symptom (since the 1st Switch version): when aiming the slingshot, a huge brown polygon came out of the
  top-left corner and covered half the screen for an instant ("the textures jump and come back").
  It persisted with `config/no_guest_overrides`, with `fps60_mode=legacy` and didn't depend on interpolation.
- Cause: `GfxRenderingAPIOGL::Init` enables `GL_DEPTH_CLAMP` (for the legacy renderer) and never
  disables it; the PICA path drew with it. With clamp GL doesn't clip at the near/far planes: a
  triangle with a vertex between the eye and the near plane (arm, sleeve or slingshot stuck to the camera in
  1st person; PICA z > 0 with w > 0) was rasterized whole, with depth pinned to near, instead of
  clipped as on PICA (and on the PC's Vulkan, `depthClampEnable = false`; the GL dialect
  `z_gl = -2z - w` already assumes clipping).
- Fix: PICA draws run with `GL_DEPTH_CLAMP` off (`PicaGlStateCache::DepthClamp`, one
  toggle per PICA → legacy transition, not per draw); legacy gets it back in
  `RestoreLegacyVertexArray` (before every legacy draw) and in `ShutdownNativePica`.
- Tests: `gfx_opengl_pica_near_clip_tests` (real GL context via surfaceless EGL, skipped without it):
  shader through the real GL dialect, "sleeve" triangle with one vertex 0.2 from the eye (near = 1);
  with clamp on it covers 9295 px versus 4334 px of the PICA clip (CPU reference), and a
  triangle entirely inside near covers 17280 px instead of 0; with the backend sequence, 4325 px and 0.
  `gfx_opengl_pica_state_cache_tests` (`PicaGlDepthClamp`): every PICA draw without clamp, every legacy one with.

### File select in widescreen: BACK tab, transition fade (2026-10-17)
- Symptoms (console screenshots, widescreen and `widescreen_menus` on): the "B BACK" tab sits at the
  menu corner (x=128 instead of 160, of 1280); the card sliding in appears up to x=1152; the
  black fade when picking the save (and the darkening of the Normal/Master Quest choice) covers only the
  menu's 4:3 rectangle and the sky stays on the sides.
- Evidence: Linux product build with OpenGL on the host (Xvfb/llvmpipe, 1280x720, TopScreen, scale
  2, `TRIAEVUM_GL_WIDESCREEN=1`) reproduces the console screenshot; the diagnostic log below showed the
  classification of each draw.
- Cause 1 (BACK/cards): the draws of the relocated bottom menu (viewport 0,40,480,320, orthographic
  320x240, square pixels) come attributed to the atmosphere layer (Scene domain, layer 3: the menu
  runs inside the environment queue of the title screen's `Gameplay_Draw`), and the 111c86e policy
  left atmosphere stretched with the scene. The whole menu stretched 6.7% (viewport 40..360 -> x
  128..1152): the cards only looked in-frame; the BACK tab (flush with the bottom
  screen's corner) and the sliding card, near the edges, gave it away. Fix: in the relocated viewport the
  atmosphere layer doesn't count (no environment effect uses Y 40..360); on the full screen it stays
  tied to the scene.
- Cause 2 (fade): the black is a Ui-domain quad, untextured, with the top screen's 400x240 orthographic
  drawn in the menu viewport; it went to the frame and covered only the 4:3 (x 160..1120), with the scene
  (the sky, which the frontend composition keeps behind the menu, `TRIAEVUM_TOPSCREEN_FRONTEND_SKY.md`)
  in the 16:9. Fix: a draw in the relocated viewport, untextured, without game scissor and whose geometry
  provably covers the native viewport (coverage proof now computed for it too; with a
  widened frustum the native edge sits at 1/factor, `PicaDrawGeometryNdcBounds`) covers the whole widened
  target. Textures, buttons, bars and the Game Over panels (Ui domain, same viewport)
  stay in the frame.
- Compensated perspective draws (viewport widened around the center) are now clipped to
  their native viewport: the widened viewport only restores proportions, it doesn't show what on the 3DS is
  off-screen.
- **Bottom corners of the menu at the screen corners** (user request: BACK at the corner of the 16:9 screen,
  not at the corner of the menu's 4:3): the BACK tab comes in the SAME draw as cards, header and text (1104
  vertices), so the relocated menu draw is emitted in cutouts: the middle in place and each bottom
  corner (64 px x 40 lines of the native menu) shifted by the margin to the edge of the widened target
  (`ResolveGlWidescreenCornerPasses`). Touch follows: a touch in a bottom corner of the window outside the
  menu goes to the equivalent corner of the menu (`RemapGlWidescreenCornerPointer`, only with the
  TopScreen frontend active in GL widescreen; the tab's old spot still touches BACK). Disable with
  `config/widescreen_menu_corners` = `0` (desktop `TRIAEVUM_GL_WIDESCREEN_MENU_CORNERS=0`). Ui domain
  (Game Over), full-screen fades and compensated models are not split.
- The presented axis (viewport/scissor: frame, stretched, fade, compensation) moved out of the backend to
  `ResolveGlWidescreenPresentedAxis` (`gl_widescreen_menu_policy.h`), tested on the host
  (`gl_widescreen_menu_policy_tests`, 21/21, also with ASan/UBSan).
- **Console diagnostics** (`config/widescreen_menus_log`, off without the file; desktop
  `TRIAEVUM_GL_WIDESCREEN_MENUS_LOG=<file>`): `logs/widescreen_menus.txt` with one line per
  distinct draw on the widened target: decision (`FRAME`, `FRAME+COMP`, `STRETCH`, `SCREEN`), viewport, scissor,
  domain/layer, projection c0-c3, anisotropy, coverage, texture. Delete the file afterwards.
- The 3D Link, the "...adventure through time itself!" box and the logo behind the cards and the thin
  header lines: see the next section.

### Relocated menus over their own background; atlas seams (2026-10-17)
- Symptoms (console screenshots, MQ unlocked): in file select the top screen's 3D Link and its
  text box appear behind and through the cards; in the Normal/Master Quest choice the title
  logo and the "© 1998-2011 Nintendo / Codeveloped..." appear between the cards and through the
  Master Quest card (semi-transparent); thin light vertical lines in the "Please select a file." header
  (and in the name-entry one), ~28 px from each edge.
- Host reproduction: Linux product build on the Ryzen (`/root/agentes/menus-visual`, Xvfb/llvmpipe,
  1280x720, TopScreen, scale 2, widescreen) with `TRIAEVUM_UNLOCK_MASTER_QUEST=1`: the path through the version
  choice shows exactly the screenshots (without it the Link and the box don't appear in file select).
- Cause 1 (scene behind the menu): the port's frontend composition (`TRIAEVUM_TOPSCREEN_FRONTEND_SKY.md`)
  removed the menu's own background (CommonBackground00 of file select/name entry, common_bg01 of the version
  choice) to show the top scene behind. On the 3DS the menu and that background (brown stone with ornaments)
  make up the bottom screen, which the mod moves whole to the top screen (swap of targets 0x400/0x401); the
  top scene (logo, copyright, 3D Link and the file-select box) is not behind the menu. Fix: the menu
  background is drawn again; only the opaque clear of the menu canvas stays removed, so the scene's sky
  stays on the sides of the 4:3 in widescreen (as on the sides of the 320 menu on the 400 screen).
  `OmitTopScreenFrontendMenuDraw` (`oot3d_top_screen_frontend_composition.h`); `config/topscreen_menu_backdrop`
  = `0` restores the old composition (desktop `TRIAEVUM_TOPSCREEN_MENU_BACKDROP=0`).
- Cause 2 (header lines): seam between menu atlas pieces at N× internal resolution. The menu is
  assembled from pieces drawn texel per native pixel; on the 3DS each pixel lands at the center of a texel and
  linear returns the exact texel, but at 2× or 3× the fragments at a piece's edge sit 1/(2N) of a
  texel from the boundary and blend in the neighboring atlas texel. Proof: at scale 1 the line vanishes, at 2 and 3
  it appears; with nearest it vanishes. Fix: the pieces of the relocated bottom screen (viewport that doesn't cover the
  presented width, square-pixel orthographic, textured; in both domains, which includes
  name entry and the Game Over panels) use a GL_NEAREST sampler for magnification when the scale is an
  integer ≥ 2: reproduces the native result pixel by pixel and doesn't read outside the piece. Minification keeps
  the texture's filter; fractional scale (1.5×) stays linear. HUD, Items, Map and System (full
  width) don't change. `GlRelocatedMenuNearestSampling` (`gl_widescreen_menu_policy.h`), sampler in
  `gfx_opengl_pica.cpp`; `config/menu_nearest` = `0` disables (desktop `TRIAEVUM_GL_MENU_NEAREST=0`).
- Known residue: after the version choice, the top scene's 3D text box is wider than
  the 4:3 and a strip of it (~25 px) shows on the sides, next to the sky, at the bottom of file select.
- Tests: `gl_widescreen_menu_policy_tests` (22/22, ASan/UBSan) and
  `oot3d_top_screen_frontend_composition_tests` (compile together with `oot3d_native_pica_visual_frame.cpp`).
  Host captures checked: version choice, file select, file 1, name entry, copy, fade until
  entering the game, BACK tab in the corner.

### Grass on deko3d: `config/grass` (05/11)

Off by default: without `config/grass` nothing below runs (each hook returns at its first test,
the game thread does not change). L3+R3 > Video > "Grass" writes the file; it applies at the next start.

| `config/grass` | What happens |
|---|---|
| absent, `0`, `off` | nothing (default) |
| empty or `placements` | as before: sources and placements are built and logged, nothing is drawn |
| `draw` | the tufts are drawn too |

- **Placements** (`grass_surface_extractor.cpp`): a cap that bites no longer depends on the index
  buffer order. Camera-independent placements sample up to 4x the cap, then keep the anchors with the
  smallest rank key (a hash of the stable id, not of the position): the density drops evenly and the
  cap is filled even when the mask rejects most candidates (`ThinGrassAnchorsToLimit`).
  View-focused placements (PC) keep their exact quotas.
- **Switch profile** (`grass_switch_profile.h`): tufts (a 4-vertex card cut into 5 blades in the
  fragment shader) at 40/m2, 14-30 units tall; within 4 m (400 units) the tuft is drawn as its 5
  blades, one segment each. At most 96k tufts per placement and 12 MiB of placements kept (the least
  recently drawn go first; Hyrule Field at 40/m2 is ~11 MB).
  - 60 FPS: at most 8000 visible; full density to 700 units, then thinning with distance
    (a tuft stays while its stable visibility value is below (700 / distance)², about the same count
    per screen area) to none at 3000, shrinking from 2400.
  - 30 fps: at most 22000 visible; full density to 1200, thinning to 4000, shrinking from 3200.
    The FPS in L3+R3 > Video switches the profile at once (the stream holds 22000 at both rates).
  - (0.1.2-test.2 cut at 1200/2000 units: the title demo's far camera drew nothing at 60 fps.)
- **Threads:** sources are read on the render thread (as before). Placements build on one service
  worker. Culling per cluster and writing the 32-byte instances straight into GPU memory runs on
  a second service worker (`grass_instance_stream.cpp`; cores 1|2). Its result is drawn from the next
  frame on, with the current frame's projection; the cluster spheres grow by 64 units + 6% of the
  distance so the one frame of lag never shows an edge. The game thread reads only Link's and Epona's
  colliders, and only with `draw` (`CollectNativeGrassColliders`: the player list head and the first 16
  background actors).
- **Drawing** (`gfx_deko3d_grass.cpp`): instanced draws into the scene target, before its first
  translucent world draw or overlay (HUD, minimap, title card) after this frame's grass sources were
  drawn into it, or else before its display transfer (after test.16: see "Grass over the HUD, the
  minimap and the title card"). In 0.1.2-test.2 any non-opaque scene draw (the sky, unknown layers)
  triggered it, often before the ground was drawn: the placements of that frame were matched while
  still empty and the frame drew nothing (`drawn 0/600` at 60 fps, 374/600 at 30). A placement is now
  also kept per render target, so the same ground drawn into two targets keeps both cameras.
- **Hand-off** (`grass_stream_handoff.h`): every draw point draws the newest finished cull; a late or
  skipped worker reuses the previous one (counted as `stale`), never an empty frame. The worker writes
  only a slot no frame in flight reads. They use the viewport, scissor
  (dynamic resolution, widescreen) and depth compare of that target's opaque world draws.
  The camera is each source draw's own model-to-clip, so interpolated frames match. Fog comes
  from the draw's PICA fog LUT and light from its decoded PICA vertex lights, per vertex.
  Depth follows the source draw's PICA mapping: without w-buffering it is linear in z/w, so the vertex
  program puts it into clip z and the rasterizer produces it (early depth testing stays on). Only
  w-buffered draws use the fragment variant that writes `gl_FragDepth`. (0.1.2-test.2 used that
  variant whenever the mapping was not the identity, and the fragment program hashed every blade with
  `sin()` per pixel: 5.2 ms of GPU for ~3.4k tufts at 3.0x. The blade cut now reads per-tuft values
  computed in the vertex program.) Wind and the bend away from Link and Epona are computed in the vertex shader.
- **Round 3 (after test.3):**
  - *Foreign grass:* in the temple entrance, grass from the title demo was drawn. Every cull now
    carries the area (scene, room) it was made in; the game thread hands the area over once per host
    frame (`Deko3dSetGrassArea`, only with `draw`). A scene or room change drops the drawn cull, the
    sources' memo and the frame's placements. A cull of another area, or of none of this frame's
    placements, is dropped before drawing (`GrassCullFitsFrame`), counted as `foreign culls dropped`.
    (After test.8 only a scene change drops them, and only a cull of another scene is forgotten; see
    below.)
  - *60 fps flicker:* in-between frames interpolate the view in the vertex uniforms but not the
    light binding's camera, so the world transform the source memo checks drifted and those frames lost
    their sources (no draw point: ~40% of frames). A memoized source now keeps its world transform and
    takes only the frame's model-to-clip (`GrassRigidModelToClip`), so every frame draws, with its own
    camera.
  - *Look:* full density to 1000 units at 60 fps (1600 at 30), thinning to 4000 (5000). Thinned tufts
    are drawn wider, by 1/sqrt(the share kept), at most 3x, so a field reads as covered at distance
    with about the same fill cost.
  - *Log:* the third `grass:` line ends with `area drawn scene S room R, changes C, foreign culls dropped
    F | empty placements E` (built placements with no tuft: mask, slope or size left nothing).
- **Round 4 (after test.5):**
  - *60 fps:* round 3's memo still lost sources on in-between frames (`drawn` well under 600/600).
    An in-between (synthetic) frame now publishes no sources at all: the deko3d backend learns which
    frames are in-between from the temporal sample (`PublishPicaFrameTemporalSample` ->
    `GrassNoteSample`), and each draw that was a source of the last real frame gives its target's
    camera (`GrassInBetweenCameras`, `grass_stream_handoff.h`, at most `kGrassInBetweenReach` frames
    on). The frame draws the last real frame's placements with that camera. Placements are found by
    identity on every frame (`GrassFramePlacements`), not by target.
  - *Grass distance* (`config/grass_distance`, L3+R3 > Video, applies at once): Near (default; the
    round-3 distances, at most 8k visible at 60 fps, 22k at 30), Far (full density to twice that,
    thinning to 6000 (8000), at most 16k (40k)) and Whole area (every tuft of the area, no thinning,
    at most 65,536: the stream holds that cap for every mode, 4 slots of 32 bytes each, 8 MiB). The
    log's profile line and the third `grass:` line show `distance=near|far|area`. (Far was removed
    after test.15: see "Grass distance: Near and Whole area".)
  - *Tufts:* blade triangles, no `discard` (early depth stays on for every fragment variant).
  - *Log:* the second line splits `gpu` into `blades` and `tufts`; the third ends with
    `foreign culls dropped F (other area A, no shared placement P)` and
    `in-between frames I (without a camera W)`.
  - *GPU cost:* test.5 measured ~0.5 µs per tuft at 3.0x (5.5 ms for ~10k at 30 fps); cost is per
    tuft drawn, so the visible cap bounds it: Near ≤4 ms (60 fps) / ≤11 ms (30 fps), Far ≤8 / ≤20 ms,
    Whole area ≤33 ms `[INF]`. Whole area in Hyrule Field exceeds a 60 fps frame: the menu says so
    and recommends 30 FPS.
- **After test.6 (a save that starts in an area):** a ground without a rule of its own takes the rule of
  its twin texture (`GrassTwinRules`), which needs the rule texture's signature. deko3d kept none, so
  a save that starts in the Forest Temple drew no grass at its entrance until Sacred Forest Meadow
  had been visited in that session (logs15/15sc: `rules_seen` 4, 0 sources published, then 6 after
  the meadow). Rule textures' signatures are now kept in
  `shadercache/grass_texture_signatures.bin` (`SetSignatureStore`, as on PC; one ~4 KiB record per
  rule texture, written once) and the log says `grass: N rule texture signatures kept from earlier
  sessions`. The first session after an update still needs one visit to the area that draws the
  rule's texture. deko3d decodes a grass texture once per session even when its signature is kept
  (`Contains`, not `Find`): the placement samples its pixels and deko3d decodes them nowhere else.
- **After test.7 (a first load-in, nothing kept yet):** the user still had no grass at the Forest
  Temple entrance on loading a save there: the kept signature needs the rule texture drawn once,
  in that session or an earlier one. The twins of the preset's 25 rule textures are now built in
  (`GrassKnownTwins`, generated `grass_texture_twin_table.cpp`): 11 rows for 5 grounds, among them the
  Forest Temple entrance's (`d885db352c997c7b`, bmori1 room 0) taking rule 10 (Sacred Forest
  Meadow's ground, score 0.97); the others are grottos (kakusiana), Zora's River (spot03), a Lost
  Woods room (spot10_1) and Ganon's Castle room 16. `GrassTwinRules::Resolve` uses a row when
  either signature is missing, and the signatures when both exist (the same result: the rows are
  made with the same code). A row counts only for a configured rule with that texture and channel.
  - *Made offline:* `tools/oot3d/deko3d_grass/make_twin_table.py <romfs.bin> <work dir>` (in the host-tests
    container) hashes every CMB texture of the RomFS as the runtime does (FNV-1a of the encoded base
    level; all 25 rule hashes are found), then `twin_table_tool.cpp` decodes them with
    `DecodePicaTextureRgba8` and scores them with `ComputeGrassTextureSignature`/`GrassTextureTwinScore`
    against the preset's rules (`triaevum_product_graphics.inc`). Only hashes, the channel, the score
    and the sample mapping are written: no pixels, no signatures. The EUR and USA (rev 1) RomFS have
    the same 4009 textures. Rerun it when the preset's rules or the signature/score code change.
  - *Memo:* the sources' memo keeps negatives (`cacheable` at `Resolve`'s early returns in
    `pica_grass_source.cpp`) only under a key that holds the source cache's `Generation()` (bumped
    by every new texture and by the store) and the rules' version; the other early returns depend
    only on keyed draw state. A rule found later re-resolves the draw; nothing else to fix there.
  - *Log:* `grass: N rule texture signatures kept from earlier sessions (...), 11 built-in twins of the
    rule textures`.
  - Tests: `oot3d_grass_switch_tests` (`Oot3dGrassTwinsAtLoad`: a fresh process, no store, no area
    before, with the preset's rules: the entrance's ground has rule 10 at the first ask; every row is
    of a preset rule with its channel and the best row wins) and two guards.
- **After test.8 (07/11, a flicker on entering the Forest Temple):** the user saw the grass flicker
  once on walking from Sacred Forest Meadow into the temple. log16's window of the entry (frames
  27000-27599): `area drawn scene 3 room 1, changes 5, foreign culls dropped 4 (other area 2, no
  shared placement 2)`, `no result 15`, worker max 5.51 ms; `hitches.txt` puts room 1 at frame
  27573 (`scene=0x03:bmori1 room=1`), and the next window still draws the entrance's grass in room 1
  (`drawn 273/600`, `area drawn scene 3 room 1`).
  - *Cause:* round 3 treated a room change like a scene change: it dropped the drawn cull, the
    sources' memo and the placements of this and the last real frame. The entrance's ground (room 0)
    stays drawn from room 1 (both rooms are loaded across a room transition), so the frame of the
    change had no cull; a cull still in flight from room 0 was dropped on arrival as another area's
    (`other area`), so the next frame had none either, and an fps60 in-between frame right after the
    change lost its placements and camera. A drawn frame, one or two without grass, drawn again: the
    flicker. A cull without a shared placement (`no shared placement`, frames drawn before the
    temple's own culls, render lag) was also forgotten, costing the frame after it its grass.
  - *Fix* (`grass_stream_handoff.h`): `ClassifyGrassAreaChange` tells a room change from a scene
    change; `CheckGrassArea` drops everything only on a scene change (leaving gameplay counts as one).
    A room change keeps the cull, the memo and the placements: the memo's key holds the geometry's
    content version, so a room loaded into another room's memory never finds an old entry, and
    the placements are found by identity, so a cull draws only the grounds the frame drew.
    `GrassCullFitsFrame` compares scenes: a cull of another scene is dropped and forgotten (the title
    demo's grass in the temple entrance stays fixed). `GrassCullForDrawPoint` leaves a cull without
    any of the frame's placements out of that frame only and keeps it for the next. So once the
    grass has appeared in a scene, every draw point has a cull: `no result` counts only the start
    of a scene, before its first cull, where the grass appears once.
  - *Log:* the third `grass:` line now ends with `area drawn scene S room R, changes C (scene N),
    foreign culls dropped F (other scene), without a shared placement P, gaps G, ...`. `gaps` counts
    draw points without a cull right after one that drew grass, in the same scene (a flicker); it
    should be 0.
  - Tests: `oot3d_grass_switch_tests` (`Oot3dGrassAreaChange`: the entry as a frame sequence, the
    meadow, its fade-out outside gameplay, the load, the entrance's placement being built, room 0
    -> 1 -> 0 -> 1 with a late worker at each change. test.8's rules give frames without a cull after
    the grass appeared, the new ones none, with every frame from each scene's first cull drawn and no
    cull of another scene drawn) and guards.
- **After test.8 (07/11, less grass around Link in Hyrule Field):** at Near the grass reached the
  whole field, but the user saw less of it near Link than a few metres further out, changing as he
  walked (videos `2026110709434700`/`09402400`, frames 150-750: sparse tufts around Link, a dense carpet
  from a few hundred units past him).
  - *Cause:* the placements keep one density in the world: Hyrule Field's ground placement is capped
    and thinned evenly (`logs10a/deko3d.txt:32`: 3 placements of 34886 tufts, then 130886 with the 4th,
    which is the cap of 96000). Past `FullDensityDistance` the thinning keeps the screen coverage
    (fewer, wider tufts), but nearer than that the same tufts per m2 cover less of the screen the
    nearer they are (coverage ~ density x distance): around Link, ~250 units from the camera, about a
    quarter of the band at 1000. Host reproduction (`AroundLinkTheGrassCoversAsMuchAsFurtherOut`, a
    field of the profile's tufts at ~11 per m2, the field camera): coverage 0.87 at 180-320 units
    against 2.60 at 600-1000 and 3.21 at 1000-1600. Two changes as Link walks: tufts crossing 400
    units switched at once from camera-facing tufts to single blades of random facing (~3/4 of the
    screen width), and a tuft the distance thinning keeps appeared at full height (696 tufts changed
    by more than a quarter of their size in one 4-unit step over 400 units of walking, host test).
  - *Fix* (`grass_instance_stream.cpp`): nearer than `FillDistance` (Near and Far: their
    `FullDensityDistance`; Whole area: Near's) each kept tuft on screen brings up to 8 fill tufts on
    its ground plane within `FillRadius` (18 units), FillDistance / distance tufts in all
    (`GrassStreamFillMultiplier`, at most 9x). A fill tuft has a stable spot, height, facing and phase
    of its own (`PackGrassFillInstance`), the tuft's ground colour, and grows out of the ground over
    25% of its distance; a tuft the thinning keeps grows over the last 10% of its distance
    (`kGrassThinGrowth`). Single blades turn into tufts between 400 and 600 units in the vertex shader
    (every vertex moves from its blade place to its tuft place; a single blade is 1.32x wider, the
    average screen width of a tuft's blade). The stream's kinds only split the draws (GPU split).
    Per tuft, the cluster's frustum test leaves out the tufts of a visible cluster that are off the
    screen (about a quarter of the instances in the host field), which pays for most of the fill.
  - *After:* coverage 3.10 around Link, 3.04 at 600-1000, 2.95 at 1000-1600 (30 fps: 4.89, 4.78,
    4.99); walking 400 units, no tuft changes by more than 12% of its size in a step. Host field at
    60 fps: 5020 instances before, 5250 after (1547 fill, 1317 off-screen tufts left out).
  - *Cost* `[INF]`: the log16 Hyrule windows spend ~0.16 us of GPU per tuft (far tufts, a few pixels)
    and ~0.23 us per near blade, so the cost is per instance; with about as many instances and twice
    the grass screen area near the camera, Near's 0.55-0.63 ms should become ~0.6-0.75 ms. Worker: one
    frustum test per kept tuft. Whole area draws fewer instances (off-screen tufts left out).
  - *Log:* the profile line adds `(tufts from 600), fill to F`; the third `grass:` line adds
    `fill F off screen O` after `thinned` and `fill F` after `max`. `visible` counts the fill tufts:
    `visible - fill + off screen` compares with earlier logs.
  - Tests: `oot3d_grass_switch_tests` (`Oot3dGrassNearDensity`: coverage around Link against the
    full-density and thinned bands, walking without pops, the multiplier, a fill tuft's place, fill
    only near and on screen).
- **Shaders:** `tools/oot3d/deko3d_grass/gen.py` compiles `grass_vsh.glsl` and the two fragment
  variants with uam into `gfx_deko3d_grass_dksh.h` (not in `deko3d.pack`). Rerun it after editing a
  shader.
- **Measuring** (`logs/deko3d.txt`, every 600 frames):
  - `grass: frame N draw fps60 | ... placements P queued Q tufts T (max) retained X MiB | sources ms
    placements ms`: the render-thread cost of finding sources and matching placements.
  - `grass: frame N drawn D/600 frames | visible V (max, budget) tufts blades draws clusters
    visible/tested over_budget | worker W ms/cull | render draw R ms/frame | gpu G ms/frame (max)`.
    `gpu` is the time between GPU timestamps around the grass draws, approximate; `blades` and
    `tufts` split it (the instances nearer than the single-blade distance first, then the rest).
  - `grass: frame N fragment raster R draws, depth-writing D | culls fresh F stale S (frames that
    redrew an older cull), no result X, nothing drawn E | cull instances I (max) thinned T fill L off
    screen O | distance full A max B fill C | area ... gaps G`. `fill` counts the fill tufts among the
    instances, `off screen` the kept tufts of visible clusters left out by the per-tuft frustum test.
    `depth-writing` should be 0 unless the scene uses w-buffering;
    `nothing drawn` counts draw points that had a cull result but drew none of it (should be 0);
    `no result` counts draw points before a scene's first cull and `gaps` draw points without a cull
    right after grass (should be 0).
  - The third line ends with `draw points: before translucent T, before an overlay O, at the transfer
    X; after an overlay A, sources after the grass S` (after test.16): where each frame's grass went;
    `after an overlay` and `sources after the grass` should be 0.
  - The game thread's cost shows in `perf.txt` (`guest`/`game_pair_ms`) as before; the GPU's in
    `dkperf` `busy_ms`.
- Budget estimates `[INF]`: GPU 0.6-1.2 ms per frame at the 2.25 floor at 60 fps, 1.5-3 ms at 30 fps
  (first console run, before the depth and fragment fixes: 5.2 ms at 3.0x for ~3.4k tufts).
  Worker 0.3-1 ms per cull. Render thread well under 0.1 ms per frame for the draw plus the existing
  `sources`/`placements` cost. Game thread: a few guest reads per step.
- Tests: `oot3d_grass_switch_tests` (thinning, profile budgets, config file, culling and the instance
  stream) and the `grass` guards in `test_bug_guards.py`.
- To check on the console (Kokiri Forest, Hyrule Field, Lon Lon Ranch, Kakariko Village): grass
  stands on the grass textures and sinks into the ground at the same depth as the native ground, in
  front of and behind Link correctly; fog colours it like the ground at a distance; it bends away
  from Link and Epona; no popping at the screen edges when the camera turns; DRS and widescreen keep
  it aligned; the two `grass:` lines appear.

### Grass on deko3d: cost per tuft, `config/grass_lod` (07/11)

Test.9 drew every tuft as 15 unindexed vertices (5 blade triangles, one instance per tuft) and each
vertex repeated the whole tuft's work: wind and gust (2 `sin`), the bend away from Link and Epona
(a loop over up to 4 capsules), the camera-facing card, 3 `sin` hashes, the ground normal decode,
3 lights and fog. log16/logs16b: about 0.17 us of GPU per tuft at 307 MHz, near and far alike, so
the cost is per vertex, not per pixel (Whole area 3.3/7.0/10.6 ms for 20.6k/41.8k/63.1k tufts).

| `config/grass_lod` | What happens |
|---|---|
| absent, any other word (default) | on: a tuft pass, then the blades, far tufts with fewer blades |
| `0`, `off`, `false` | test.9's grass exactly (`grass_vsh.glsl`, instanced, 5 blades everywhere) |

L3+R3 > Video > "Grass detail" writes the file and publishes the choice: the next cull job culls for
it and every cull is drawn the way it was culled, so it switches live (one session, A/B).

- **Tuft pass** (`grass_tuft_vsh.glsl`): one point per tuft, the rasterizer off; it does the shared
  work of `grass_vsh.glsl` once and writes a 64-byte `GrassTuft` (base, height, the card's
  camera-facing half width, the bend, the lit root and tip colours, the blades' seed, the level
  coordinate). A `DkBarrier_Primitives` (plus the texture/L1 invalidate) then orders it before the
  blade draws. Every frame, in-between frames included, at the draw point, with this frame's
  camera, wind time and colliders. *Why not the cull worker:* its instances are drawn for several
  frames (stale culls, fps60 in-between frames with another camera), so wind, Link's bend, the
  camera-facing card and fog written by it would move at the cull rate, one frame late.
  *Why not a compute dispatch:* the device's queue is created graphics-only
  (`gfx_deko3d_device.cpp`); a vertex program with storage writes needs no queue change and runs in
  the same place. Two tuft buffers (2 x 65536 x 64 B = 8 MiB, GPU only, made at the first cull
  with levels) are taken in turn by the draw points that run the pass: the one written was last
  read before the previous pass's barrier.
- **Blade draws** (`grass_lod_vsh.glsl`): no instancing; vertex v is corner v % 3 of blade
  (v / 3) % n of tuft v / 3n, so the vertices of several tufts fill a warp (an instance of 15, 9 or
  3 vertices would otherwise leave lanes idle if the hardware gives each instance its own warp).
  `v / 3n` is one float multiply, exact for every vertex of a 65536-tuft draw (checked
  exhaustively). The tuft's colour is `mix(root, tip, y)` (test.9's colour is linear in the height
  y, checked by running its lines); fog stays per vertex.
  - *Near draw* (`GRASS_LOD_NEAR`): single blades within 400 units and their turn into tufts to
    600, as `grass_vsh.glsl` (per-blade facing and light per vertex), with the cull margin (the
    current camera's distance decides the turn). Near Link the grass looks as in test.9.
  - *Far draws:* 5, 3 or 1 blades per tuft. Between levels the blades that stay move to and widen
    into their slot of the next layout and the others narrow to nothing where they stand; the card
    keeps its width and the blades' summed width (so the covered area) stays 0.84 of the card at
    every step. At the end of a morph the layout is the next level's, so the draw a tuft is in
    changes where both draw the same triangles (no pop; `test_grass_lod.py`).
- **Levels:** the level coordinate runs 0 (5 blades) -> 1 (3) -> 2 (1) as the projected width of a
  5-blade slot (2 x the packed half width, so the thinning's widening counts) on a 1200x720 target
  falls from 2.4 to 1.8 px, then from 1.2 to 0.9 px (`kGrassLodPixels`; `GrassLodFocal` takes the
  focal length from the frame's world-to-clip matrix, so it follows the camera's field of view, not
  the dynamic resolution). It is 0 up to 800 units (`GrassLodMinimumDistance`: past the single-blade
  turn and twice the cull margin there) and reaches 2 at most at 1200. The tuft pass computes it
  per frame; the cull worker (`GrassLodKind`) puts a tuft in the draw its coordinate needs at its
  distance less the cull margin (64 + 6%), so a camera that comes that much nearer before the next
  cull still finds every blade it needs. Host field (`Oot3dGrassLod`), instances near / 5 / 3 / 1
  blades: with the game's 60 degrees at 5:3 (focal 624 px), Near 5958 -> 2377/2331/1250/0, Far
  16000 -> 4285/2179/6559/2977, Whole area 34273 -> 2377/1124/3228/27544 (blade vertices 514095 ->
  164199); with a 45 degree 16:9 camera (focal 815 px) Near 5250 -> 2172/2947/131/0.
- **Integer hash:** lowbias32 (Chris Wellons, hash-prospector, public domain), the same mix as
  `MixGrassBits`; one hash per blade gives its 3 random values (10, 11 and 11 bits put into a
  float's mantissa, no conversion). The blades' jitter therefore differs from test.9's (another
  random layout, the same distribution).
- **Cost per tuft** `[INF]` (uam + envydis, gm107 instructions per program; quarter-rate =
  `mufu`/conversions, weighted x4): test.9 536 instructions (45 quarter-rate) x 15 vertices ~ 10.1k;
  with levels: tuft pass 336 (26) once ~ 0.41k, far blade program 193 (6) per vertex ~ 0.21k, near
  program 456 (27) ~ 0.54k. Per tuft: near ~ 8.5k (0.84x test.9), 5 blades ~ 3.6k (0.36x),
  3 blades ~ 2.3k (0.23x), 1 blade ~ 1.0k (0.10x), plus 5/3/1 triangles. Scaled from 0.17 us per
  tuft: about 0.14 / 0.06 / 0.04 / 0.02 us. Host field, 60 degrees: Near ~ 1.0 -> 0.5 ms (the near
  draw is two thirds of what is left); Whole area ~ 5.8 -> 1.0 ms for 34k tufts (63k tufts: ~10.6
  -> ~2 ms). If test.9 was limited by instances of 15 vertices per 32-lane warp (an instance per
  warp), the saving is larger.
- **What changes on screen** (60 degrees, 1200x720): from ~9-12 m from the camera (where a test.9
  blade is under ~2 px wide) tufts turn into 3 blades, 5/3 wider; in Far and Whole area from ~14-19 m
  into 1 blade, 5x wider (the same covered area, fewer sub-pixel slivers). Thinned tufts at Near
  (already wider) stay at 1.4-2.2 px slots: 3 blades or part way there. Every blade's random jitter
  differs from test.9's (another layout, the same distribution); colours may differ by under 1/255
  from rounding. Single blades and their turn into tufts (within ~6-7 m), so the grass around Link,
  are test.9's.
- **Log** (`deko3d.txt`): at start and on each switch `grass: lod on (config/grass_lod): ...` or
  `grass: lod off (config/grass_lod = 0): ...`; the second `grass:` line ends with `gpu G ms/frame
  (max, samples; blades B tufts T pass P) | lod on|off (L/D drawn frames) near N l5 A l3 B l1 C
  vertices V pass_points Q`: instances per drawn frame per draw (off: near = test.9's blades, l5 =
  its tufts), blade vertices per drawn frame (3 x blades x instances) and tuft-pass points; `pass`
  is the tuft pass's GPU time, `blades`/`tufts` the near and far draws. `LOD OFF (setup failed)`
  means the tuft memory or a shader was missing: test.9's grass is drawn then.
- **Shaders:** `gen.py` builds `grass_tuft_vsh.glsl` and the two variants of `grass_lod_vsh.glsl`
  (pasting `grass_lod_common.glsl` at their `#include` lines) into `gfx_deko3d_grass_dksh.h`; test.9's
  three stages come out byte for byte as before. `deko3d.pack` is not involved (no rebuild).
- Tests: `tests/switch/test_grass_lod.py` (`glsl_eval.py` runs `grass_lod_common.glsl`: level
  changes show the same blades, the covered width through a morph, 5 blades unmorphed are test.9's
  tuft, the coordinate equals the cull worker's, lowbias32 and the blade randoms, the vertex index
  division for every vertex, the colour ramp); `oot3d_grass_switch_tests` (`Oot3dGrassLod`: config
  file, coordinate samples, focal length, the levels regroup exactly the instances of test.9 and
  each draw holds for a camera up to the cull margin nearer); `grass_lod` guards.
- Console A/B (full resolution, 60 FPS, Grass On): in Hyrule Field at Near and Whole area, Kokiri
  Forest and Sacred Forest Meadow, switch "Grass detail" every ~20 s and compare the second
  `grass:` line's `gpu` (and `pass`/`tufts`) and `l3`/`l1`/`vertices`, and `dkperf` `busy_ms`.
  Watch for pops 8-20 m away while walking and riding.

### Grass on deko3d: nothing grows near Link, `config/grass_fill`; the temple entry flicker (07/11, after test.9)

The user after test.9: "now the grass grows around Link, which we don't want" and "grass still
flickered when I went in the temple" (Whole area, 60 FPS; logs17, videos `2026110713005300` and
`2026110713042600`).

**What grows** (video `2026110713005300`, 30 fps capture of the 60 fps output): frames 112-140, on
the ledge at the top of Sacred Forest Meadow's stairs, the patch in front of Link fills with new
short tufts along its near edge that grow taller as he walks to the temple door; frames 0-8, the
camera low in the meadow's grass, a wall of tall blades fills the screen (test.9's fill is 9x the
placement's density right in front of the camera).

- *Cause:* test.9's fill (GrassFull) put FillDistance / distance tufts per tuft near the camera:
  fill tuft c of a tuft appears at FillDistance / (c + v) and grows out of the ground over a quarter
  of that distance, so at Near (1000) children 2-4 grow in between 250 and 500 units, right around
  Link (~250 units from the field camera), and children 5-8 in front of the camera, as he walks.
  A tuft the thinning keeps grows over the last 10% (past FullDensityDistance; Near and Far only).
  GrassLod's level morphs (from 800 units) and the single blade -> tuft turn (400-600) slide blades;
  nothing there grows.
- *Fixed fill* (`grass_instance_stream.cpp`, `GrassFixedFillRank`): every kept tuft nearer than
  `kGrassFixedFillNear` (450 units) brings the same fill tufts wherever the camera is: test.9's
  multiplier at `kGrassLinkDistance` (250 units: Near and Whole area 3.56 at 60 fps, 5.69 at 30;
  Far 7.1 / 9). The multiplier then falls to test.9's (or 1) by `GrassFixedFillFar` (one fill tuft
  per `kGrassFixedFillPerRank` = 120 units: 757 at Near 60 fps, 1183 at Far), never past
  FullDensityDistance. Fill tuft c with stable value v is drawn at width clamp(rank - (c - 1 + v), 0,
  1) of its own (the widths add up to the multiplier less one), always at its full height: a
  transition narrows or widens a tuft where it stands (`PackGrassFillInstance`'s width scale), far
  from Link, about 3% of a tuft's width per 4 units walked. A tuft the thinning keeps widens in
  over the same 10% instead of growing. Nearer than 250 units there are fewer fill tufts than test.9
  had (no wall of blades in front of a low camera). CPU only: no shader change.
- *Host field* (`Oot3dGrassNearDensity`, `Oot3dGrassNearLink`; Near, 45 degrees 16:9):
  coverage around Link 2.97 (test.9 3.10), 600-1000 units 3.52 (3.04), 1000-1600 2.95 (2.95);
  instances 5633 (5250; fill 1930 against 1547), drawn screen area +16%. 30 fps: 4.70 (4.89),
  12499 instances (11085), screen area +23%. With levels and the game's 60 degrees: 6447 instances
  (test.9's fill 5958), 86523 blade vertices. Walking 400 units in steps of 4: within 450 units no
  instance changes at all in 35283 tuft-steps (test.9: 5687 of 27559 changed), no instance below
  full height (test.9: 92397), past 450 at most 6% of a tuft per step. Cost `[INF]`: about +8% grass
  instances at Near; the near draw's single blades are within 600 units either way.

| `config/grass_fill` | What happens |
|---|---|
| absent, any other word (default) | fixed: the same fill tufts near Link at full height, narrowing away past 450 units |
| `0`, `off`, `false` | test.9's fill exactly (fill tufts growing in, thinned tufts growing in) |

L3+R3 > Video > "Grass near Link" writes the file and publishes the choice: the next cull job takes
it (A/B in one session). `deko3d.txt`: `grass: fill fixed (config/grass_fill): 3.56 tufts per tuft to
450 units wherever the camera is, narrowing to test.9's by 757; nothing grows` (or `grass: fill grows
(config/grass_fill = 0) ...`) at start and on each switch of fill, FPS or distance; the third
`grass:` line's `distance=... fill F` ends with `fixed` or `grows`.

**The temple entry flicker** (logs17 `deko3d.txt`): the window of the entry from the meadow (frames
25800-26399; `hitches.txt` puts `scene=0x03:bmori1 room=0` at frame 25883) reads `area drawn scene 3
room 0, changes 4 (scene 2), foreign culls dropped 2 (other scene), without a shared placement 6,
gaps 2`; the room change after it (26400-26999, room 1 at 26661) is clean (`changes 1 (scene 0)`,
`gaps 0`): test.9's room-change fix holds. No other scene entry of the session (Hyrule Field,
Lost Woods, Kokiri Forest, the meadow) has a draw point without a shared placement; logs16b's
temple entry had `no shared placement 2` too.

- *Cause:* the entrance's ground is the only grass grown from an inherited rule (a twin of the
  meadow's rule 10, `GrassTwinRules`). Its entry stays incomplete while some rule textures have no
  signature (15 of 25 in this session), and `GrassTwinRules::Sync` erased incomplete entries
  whenever any texture was first decoded (the source cache's generation). A texture first drawn
  after the ground in a frame (a Wolfos', an effect's) erased it between the ground's draw (a memo
  hit: the rules are not asked) and the draw point, where `PicaGrassPlacements::Update` lists
  `AllInherited`: the ground matched no rule, the frame had no placement, the cull none of the
  frame's placements, and that frame and the fps60 in-between frame after it drew no grass. The
  next frame's memo missed (its key holds the generation) and resolved the ground again: two
  frames without grass, once per new texture seen. `rules_seen` 11 -> 10 in the next window is the
  entry erased while the ground was not drawn (room 1). The 30 fps videos show no missing grass
  frame (the darker whole frames 215 and 227-228 of `2026110713005300` keep their grass: lighting).
- *Fix* (`grass_texture_twins.cpp`): new signatures mark incomplete entries stale instead of erasing
  them; a stale entry keeps its rule (`AllInherited` lists it) and is resolved again at the
  texture's next `Resolve` (its next memo miss), as before.
- *Not this:* world draws attributed to UI lists (`lighting real ... lost world ... ui_list=11` in
  the 25200-26999 lighting window, 88-98 later in bmori1) lose the ground as a grass source for a
  frame, which makes no draw point and is not counted as a gap; that is fixed on its own
  (`config/late_lists_as_ui`).

- Tests: `oot3d_grass_switch_tests`: `Oot3dGrassTempleEntry` (the preset's rules, a fresh session,
  the entrance's ground and textures first seen after it, as frames with fps60 in-between frames:
  12 gaps in 240 frames before the fix, none after), `Oot3dGrassNearLink` (fill config file, the
  multiplier and widths, nothing within 450 units changes and nothing grows walking at Near 60/30,
  Far and Whole area, test.9's off exactly), `Oot3dGrassNearDensity` (both fills); guards.
- `deko3d.pack`: not involved (no rebuild); the grass shaders are unchanged.
- Console check: Hyrule Field at Near and Whole area, walk and run with the camera behind Link,
  then look down at the grass around him: nothing should grow or appear within a few metres; switch
  "Grass near Link" to "Grows in (test.9)" to compare. Then Sacred Forest Meadow -> Forest Temple:
  the entrance's grass stays through the Wolfos fight; the third `grass:` line of the entry window
  should read `without a shared placement 0, gaps 0`.

### Grass at a scene's start: stored grounds reused, then a hold (`config/grass_placement_reuse`, `config/grass_hold`, 08/11, after test.12)
- **Report (test.12):** the Hyrule Field grass still briefly pops in.
- **What the logs and the video show** (logs20a-e, the same route every session: scenes 107, 67, 37,
  34, 29, then Hyrule Field 81): the pop is the scene's first frames. It is not the LOD (`lod off`),
  and it is not the edge at 4000 units (`distance=area`; after the arrival window every window has `no
  result 0` and `over_budget 0`).
  - Arrival window (the first `grass:` line, then the third line's `no result`): 20a `loaded 4 in 327
    ms`, 8 draw points without grass; 20b `built 4 in 1086 ms ... written 4`, 44 draw points; 20c
    `built 4 in 1194 ms`, 53; 20d `loaded 4 in 391 ms`, 8; 20e `loaded 4 in 374 ms`, 8. Builds and
    loads both run on the one builder worker while the fade-in plays. The first cull then takes 26-28
    ms (65536 visible looking across the field).
  - Video `2026110807130400` (logs20c) ends on the fade-in with a bare ground. In
    `2026110807131300`, frames 0-7 (30 fps) show bare ground with the HUD already up, and the grass
    appears at frame 8.
- **Cause 1: the disk cache missed in 2 of 5 sessions.** The file name (`GrassPlacementPersistentKey`)
  held the exact bits of the ground's model-to-world. `pica_grass_source.cpp` derives that matrix from
  the scene's first drawn frame as inverse(light-binding world-to-view) x view x model, in float.
  Different first cameras round it differently: Link walks in, so the first resolved frame varies.
  `GrassSceneBridge` keeps the matrix for the session, but not across sessions. The name also held
  the geometry identity, which contains guest physical addresses. Which of the two differed in 20b
  and 20c is not logged `[INFERENCE: the transform]`; the new counters below will show it.
- **Cause 2: even a hit is late.** The load (330-390 ms for 4 files) and the first cull run while
  the fade-in plays. A build takes about 1.1 s.
- **Fix 1: `config/grass_placement_reuse`** (on by default; `0`/`off` gives the exact matching of
  test.11, which the PC also uses):
  - Disk format v2 (`kGrassPlacementDiskVersion`; v1 files are rejected, built again once, and
    evicted as least recently used). The file name holds the ground's payload and bake settings, with
    the model-to-world rounded: rotation to 1/64, translation to 16 units, with offsets that keep
    round values off the step edges. The header holds the geometry identity and the exact
    model-to-world, both in the checksum.
  - `GrassPersistentPlacementCache::Load` with a `GrassPlacementDiskMatch` accepts a transform at
    most `1e-4` per rotation element and 0.5 units per translation element away. It also accepts the
    same ground under another geometry identity. Otherwise it reports `OtherTransform` or
    `OtherGeometry`, and the ground is built again.
  - The loaded placement keeps the transform it was made with (`GrassWorldPlacement::ModelToWorld`),
    and `PicaGrassPlacements::Update` draws with it. The anchors therefore go back to model space
    exactly, and the tufts sit where they were made on the ground.
  - **What changes visually:** with a reused ground, the world frame used for culling distances and
    for Link's collider is off by the rounding (at most ~0.5 units). A ground reused from other
    addresses shows the tufts of that earlier build: the geometry identity seeds them, so the pattern
    differs, but the density and look are the same. Exact matching (switch off) keeps test.11's
    behaviour.
- **Fix 2: `config/grass_hold`** (ms per scene, default 1500, `0`/`off` = never, at most 2500;
  `grass_scene_hold.h`). At frame start, after the texture hold, `Deko3d::GrassBeginFrame` waits in
  the scene's first 120 frames:
  - for placements the last frame requested and not made yet (`GrassAsyncPlacementBuilder::WaitForPending`;
    writes left aside);
  - then for their first cull (`GrassCullWorker::WaitIdle`);
  - within what is left of the budget, until the scene's first grass draw.
  As with the texture hold, the game follows once the frame queue is full, so the fade-in starts that
  much later: about 0.35 s with a stored ground, up to 1.2 s for a first build of Hyrule Field. The
  first frames of the fade-in then show the grass.
- **Log** (`deko3d.txt`):
  - Start: `grass: placement reuse on|off (...), hold N ms per scene for its first grass`.
  - First `grass:` line: `loaded L in Y ms (reused R of another transform, up to r / t; G of another
    address), written W | not loaded: no file M, other transform T (nearest r / t), other address A,
    damaged D`. Offsets are the largest or nearest of the session.
  - Third `grass:` line: `... | hold H ms over F frames (X timed out)`.
  - At each scene's first grass: `grass: scene S first drawn at its frame F (draw points without grass
    before: N) | hold W ms over H frames (placements P, cull C, timed out T; budget B ms)`.
    With the fix, Hyrule Field should read `draw points without grass before: 0`.
- Tests: `oot3d_grass_switch_tests`:
  - `Oot3dGrassPlacementCache` (`TwoFirstCamerasRoundTheGroundsTransformWithinReuse`,
    `TheNextSessionReusesTheGroundOfAnotherFirstCamera`: exact builds again with `other transform 1`;
    reuse loads the same anchors with the stored transform; another address; `ReuseConfigFileMeaning`);
  - `Oot3dGrassSceneHold` (the logs20c arrival as a frame sequence, budget, window, config).
  The target now builds the placement builder and the disk cache. `oot3d_graphics_foundation_tests`
  (`StoredGroundMatchesItsTransformAndIdentityExactlyOrWithReuse`,
  `BuilderReusesAGroundOfAnotherFirstCameraAndCountsWhyNot`, `WaitForPendingEndsWhenTheRequestedPlacementsAreMade`;
  the old key tests moved to the v2 name) is not built in the host image (no gtest).
- No shader change: `deko3d.pack` is unchanged.
- Console check: enter Hyrule Field from the market twice (two sessions). The second time the first
  `grass:` window should say `loaded 4` (possibly `reused 4 of another transform`), and the scene line
  should say `draw points without grass before: 0`. The grass should be there as the picture fades
  in, with no pop. For an A/B, write `0` to `config/grass_hold` and `config/grass_placement_reuse`.

### Grass distance: Near and Whole area (Far removed, 08/11, after test.15)
- **Report (test.16):** "Near and Whole area look the same for grass, so we can remove one of these
  options and leave the other, or rename".
- **Measured** (`logs23/deko3d.txt:403-491`, Grass detail on; `logs18a/deko3d.txt:398-399`):

  | Setting | Kokiri Forest | Hyrule Field |
  |---|---|---|
  | Near | 7.8k visible (its 8,000 cap), 0.68-0.73 ms GPU per frame | 3.3-4.7k visible, 0.58 ms |
  | Far | 16,000 (its cap in 597 of 600 culls), fill doubled near the camera (10.9k), 1.43 ms | - |
  | Whole area | 21.1k, 1.07 ms | 65.3k (the cap), 2.16 ms |

  In Kokiri Forest the extra grass of Whole area is mostly single blades thinner than a pixel, so it
  looks like Near there. In open areas the distant slopes past 4,000 units make the difference.
  Far cost the most in Kokiri Forest and added nothing that Whole area doesn't.
- **Change:** Far is gone from L3+R3 > Video > "Grass distance" (`Near (default)`, `Whole area`),
  from `GrassSwitchDistance` and from `SelectGrassSwitchProfile`. The 30 fps profiles follow the
  same rule: one per distance and rate.
  - A help line under the option says: Whole area adds distant grass in open places like Hyrule Field;
    in small areas like Kokiri Forest it looks the same as Near; in Hyrule Field it costs up to about
    1.5 ms more GPU time per frame.
  - `config/grass_distance` keeps its name and format (absent = Near, `area`).
  - A saved `far` reads as Whole area: the player chose grass far away. The file is not rewritten
    until the option is changed (`ParseGrassSwitchDistance`/`ReadGrassSwitchDistance` report it,
    `retiredFar`), and `deko3d.txt` says it once at start: `grass: config/grass_distance says "far",
    an option removed after test.15: drawn as Whole area (...)`.
- Tests: `oot3d_grass_switch_tests` (`GrassDistanceModes`, `GrassDistanceConfigFile`: `far` reads
  as Whole area with the flag, and the file is left as it is until a save). Guards: two options, and
  `far` maps to Whole area. No shader change.
- Console check: with `far` in `config/grass_distance` (test.15), the Video menu shows Whole area and
  `deko3d.txt` has the line above. Pick Near, then Whole area again: the file now says `area`, and
  Hyrule Field's distant slopes have grass at Whole area only.

### Grass over the HUD, the minimap and the title card: an overlay is a draw point (08/11, after test.16)
- **Report (test.16):** "the grass would overlap the map and the location name popup sometimes."
- **Seen:** video `2026110816393700` (logs23; the console clock runs ~22 min behind the log's: the
  Lost Woods entry is `hitches.txt` frame 7986, 17:01:52), frames 338-440: the "Lost Woods" title
  card and the TopScreen minimap with its markers lie under the grass blades in most frames. The
  Hyrule Field (`2026110807131300`, logs20c) and Kokiri Forest (`2026110816443700`) videos show the
  grass under the translucent minimap and title card, as it should be.
- **Where each thing is drawn:** one top-screen target (`logs23/deko3d.txt`: `targets: 720x1280
  (native 480x400, ns 2, colour 182447c0, depth 185447c0)`). The scene goes in first. Then the HUD
  phase's lists go into the same target: hearts, the TopScreen minimap (the guest's TopScreen
  layout), the title card and messages. The frontend tags these draws UI. They have no depth test.
  The display transfer comes last.
- **Cause:** the grass was drawn before the frame's first translucent world draw after its sources,
  or else at the display transfer. A frame with no translucent world draw after its ground drew its
  grass at the transfer, which is after the HUD. The grass depth-tests against the world's depth,
  and the HUD leaves that depth unchanged. So every blade in front of the ground covered the HUD
  pixels over it. `[INFERENCE: the logs do not say which point drew; the Lost Woods frames cover the
  HUD in nearly every frame, Kokiri Forest and Hyrule Field in none of the frames checked]`. "Sometimes": it
  depends on the area (and its effects), not on chance.
  - Not the in-between frames: an fps60 in-between frame repeats its real frame's draws, so it has the
    same draw point. The real frame's placements and an older (`stale`) cull change what is drawn,
    not where it is drawn.
  - Not test.10's late lists: a late scene list has the Scene domain, and `ui_world_draws` is 0 in
    logs21-23.
- **Upstream:** the PC's grass (coccofresco's interactive pass) draws at the end of the target's
  first run of opaque world draws (`mPublishedGeometryAnchors`, `pica_composition_schedule.cpp`),
  so it comes before any other draw, UI included. `git log english..upstream/main` (125 commits) does
  not change that. `7541876c` makes the title logo an overlay for the PC's effects. Upstream has no
  deko3d.
- **Fix** (`grass_draw_point.h`, `GrassDrawPointGate`): a UI or screen draw into the target is also
  a draw point (`GrassDrawPointOf`: Translucent, Overlay, then Transfer). The grass goes in once per
  target and frame, at the first point after that frame's opaque world and sources. So it is drawn
  before the first HUD draw that comes after the world. The domain is the one the frontend resolved,
  so test.10's classification holds: a late scene list stays Scene. With `config/late_lists_as_ui`,
  its first draw is the point. The sky and the atmosphere are still no point (test.2). Nothing else
  changes: the sources, placements, culls, hold and in-between frames work as before.
  - One case is counted rather than changed: a UI draw into the target after its first opaque draw
    but before the ground (`after an overlay`; none is expected). The grass cannot go in before the
    ground, so it is drawn at the next point.
- **Log:** the third `grass:` line ends with `draw points: before translucent T, before an overlay O,
  at the transfer X; after an overlay A, sources after the grass S`. `before an overlay` counts the
  frames whose grass test.16 drew after the HUD. `sources after the grass` counts grounds drawn after
  the frame's grass, which miss that frame's grass; it should stay 0.
- Tests: `oot3d_grass_switch_tests` (`Oot3dGrassDrawPoint`):
  - the points' classification;
  - the Lost Woods frame: test.16's rule covers 3 overlays, the new one none;
  - a translucent draw before the HUD keeps its point; one after the HUD moves the grass before it;
  - UI before the world or in the bottom screen is not an overlay;
  - an overlay before the ground is counted;
  - 600 frames at 60 FPS draw once each;
  - late lists, both ways.
- Guards: two new (the overlay point, the gate), three updated (the draw hook, the sources check,
  the transfer point). No shader change; `deko3d.pack` is unchanged.
- Console check (Grass On, 60 FPS, TopScreen minimap on): enter the Lost Woods from Kokiri Forest
  (the hollow log on the ledge) while the title card shows, then leave Kokiri Forest over the bridge
  into Hyrule Field. Stand where the minimap lies over tall grass. The title card and the minimap
  should stay over the blades in every frame. In `deko3d.txt`, the Lost Woods window's third `grass:`
  line should have `before an overlay` close to its drawn frames, and `after an overlay 0`.

### Grass style: Default and Fine, `config/grass_style` (12/03, issue #26)
- **Report (#26, @darkblues33-code):** the size and shape of the grass in GustavoHenriqueRocha's
  TriAevum-Switch looks better; change it, or add an option.
- **What differs** (our `english` a01cc9eb against his v1.0.3 release, `bba20ce7`; our fork never
  changed its grass after the merge base `3c9d3058`: his release has 11 grass commits we lack,
  12-13/11). The look comes from the PC grass of upstream TriAevum (coccofresco): its preset's blade
  (`grass_blade_shape.h`, `graphics_settings_persistence.cpp` "Grass") and `evaluate_wind`
  (`grass_shader_sources.cpp`), which Gustavo ported to the deko3d shaders:

  | | Default (ours) | Fine (his v1.0.3) | his commit |
  |---|---|---|---|
  | Tuft height (before HeightScale 1.0) | 14-30 | 3.84-6.26 (PC preset 7.68-12.51 x 0.5) | e65d9a30, 7826c82d |
  | Blade width | 2-3.5 | 1.8-1.94 (PC preset) | e65d9a30 |
  | Tufts per m² (5 blades each) | 40, spacing 6 | 100, spacing 3.79 | e65d9a30, 740353e4 |
  | Visible cap Near 60/30 fps, Area | 8,000 / 22,000 / 65,536 | 20,000 / 55,000 / 65,536 | e65d9a30 |
  | Near single blade | 1 straight triangle (3 vertices) | PC curve, droop, twist, 3 segments (15) | f0ce6d09 |
  | Far tuft blade | 1 triangle (3) | PC curve on the card, 2 segments (9) | 0d83b373 |
  | Blade top in a tuft | 0.7-1.0 of the tuft | 0.85-1.15 | 740353e4 |
  | Single blades to | 400 (tufts from 600) | 730 (tufts from 1095) | 740353e4 |
  | Ground colour influence | 0.85 (grass takes the ground's colour) | the preset's: 0 on the console (the product preset holds only Sources), so the root-to-tip green | 740353e4 |
  | Wind | ours (0.6 wave + gust) | PC's (0.55 lean, gust, turbulence, random phase, bend profile t(0.65+0.35t)) | 740353e4 |

  The wind changes nothing on the console in either style: the product preset's `WindStrength` is 0.
  No grass texture differs: the blades are untextured in both (the "texture" is the colour above).
  His release ships `config/grass = off`: without turning grass on, his port shows the game's own
  ground only, which our Off also gives. Not taken: his covering-overlay mask (c66c97b0, ebdce471:
  no grass on paths and cement, same in both styles, and a separate render cost he had to fix in
  5132a006) and his `config/grass_density`; the style uses its default, 100.
- **Change:** L3+R3 > Video > "Grass style" under "Grass": `Default (tall tufts, ground-coloured)`
  and `Fine (short, dense, curved green blades)`. `config/grass_style`: absent (or any other word)
  = Default, `fine` = Fine; the menu removes the file for Default. Applies at once: the next frame
  takes the new profile (`ApplyProfile`) and stages, the placement keys change with the generation,
  so each ground grows its grass again as at an area entry (from the SD card's placement cache once
  built). One `GrassState` for the renderer, so both split-screen views follow it.
  - Shaders: `grass_fine_common.glsl` (his additions to `grass_lod_common.glsl`),
    `grass_lod_fine_vsh.glsl` (his `grass_lod_vsh.glsl`), and `grass_tuft_vsh.glsl` with
    `GRASS_FINE` (his wind). `gen.py` compiles three more stages; they are byte for byte the
    `kGrassTuftVertexDksh`, `kGrassLodFarVertexDksh` and `kGrassLodNearVertexDksh` of his release
    header, and Default's six stages are unchanged. `GrassLodVerticesPerBlade(kind, style)` gives
    the draw's vertex count and index divisor. With Grass detail = Every blade (test.9's
    `grass_vsh.glsl`), Fine changes only the sizes, density and colour, as in his build.
  - The frame uniforms' unused `TipColor.w`/`Brightness.z` carry the wind turbulence and
    randomness (read by Fine only).
- **Cost:** on the host field (`FineCostOnTheHostField`): Near 5,633 → 14,154 tufts and 81k → 887k
  blade vertices (x10.9); Whole area 32k → 65.5k (the cap) tufts, 174k → 1.52M vertices (x8.7).
  Gustavo's console tour of his final build (tour27, one run) measured the grass at 1.29 ms GPU per
  frame on average and 7.6 ms at its peak (Hyrule Castle 42 FPS min, Hyrule Field 46 FPS min),
  against 0.58-0.73 ms for our Default at Near (logs23). [INFERENCE] Expect Fine to cost about
  2-4 times Default's grass GPU time, and drops below 60 in open areas at Near; Whole area is the
  heaviest.
- Tests: `oot3d_grass_switch_tests` (`Oot3dGrassStyle`: the file, Default unchanged, Fine's values
  = his release's, the product preset's look, a live switch = a start, the cost line);
  `tests/switch/test_grass_lod.py` (`GrassFine*`: his shader checks on the Fine files, and the
  stages' sha256 against his release). Guards: four `grass_style` entries.
- Console check (Grass On, Grass detail Levels): in Kokiri Forest and in Hyrule Field near the
  Kokiri bridge, switch Grass style both ways while standing still. Fine: ankle-high grass (4-6
  units), thin curved blades, many more of them, dark to light green from root to tip whatever the
  ground; Default: tufts three to five times taller (14-30 units), straight, in the ground's
  colour. Each switch regrows the grass around Link within a moment; `deko3d.txt` has a
  `grass: style=...` line. Compare the performance overlay at the same spot.

#### Fine collision geometry correction (12/04, 0.2.10 reports)
- Reports include visual glitches with Fine on the castle approach and Lon Lon Ranch.
  The Ranch clip at 23 s also contains a long pale polygon across the path near Link's
  head; this geometry correction is **not proof of a fix for that separate streak**.
- A concrete Fine-only geometry regression is in `grass_fine_common.glsl`:
  `grass_near_blade_point` combined the PC curve's `y = t - 0.35 t³` with test.9's
  straight-blade sag `-0.3 |lean|² t²`. A single collider contributes bend 1.5; at
  the tip this makes height `0.65 - 0.3 × 1.5² = -0.025` of the blade, below its
  root and therefore depth-occluded by the opaque ground. Random near-blade lean can
  deepen it. Default's undrooped tip at that bend is still 0.325 of its height.
- Restore the PC's `grass_blade_position` semantics: the curve alone controls y;
  wind/interaction bend displaces xz. Fine tuft vertices likewise no longer add a
  second sag, and use the row parameter t for `grass_bend_profile`, not the already
  drooped card height. No clamp, input special case, per-frame allocation, or extra
  render pass. Fine's density, blade dimensions, curve/twist and interaction reach
  stay; Default's six compiled stages and the Fine tuft stage stay byte-identical.
  Regenerate `gfx_deko3d_grass_dksh.h` with the existing `deko3d_grass/gen.py`/uam.
- `test_grass_lod.py` executes the near blade function and the tuft consumer's
  position expressions for every near/far mesh row at the real Fine heights and
  collider bends. It checks nonnegative root-relative height, bend-invariant y and
  PC xz displacement. The old sag fails those height checks, and its drooped-y bend
  fails the tuft displacement check; regenerated-stage snapshots also protect Default.
- Scope limits: this does not add surface collision for blades leaning into a slope
  or wall, or masks for road overlays (not present in the initial Fine port). PICA
  draws after grass rebind shaders, all vertex attributes/buffers and native uniforms,
  blend/depth/rasterizer/viewport/scissor; inspection found no missing cached-state
  restoration in that path. The pale path streak still needs its own causal diagnosis.
- Console scenario: Fine + Grass detail Levels, walk slowly around Link's feet on
  the castle grass and next to Epona at the Ranch; collided blades should retain their
  PC droop above the root instead of folding through the ground. Separately check the
  reported pale streak/Navi wings and camera turns by the planter. Host geometry
  checks are not console/GPU verification.
- Console check (12/04, `0.2.11-int.1`): loaded the workshop console's file 3 into
  Hyrule Field (`0x51`) near the Kokiri entrance, with Fine and the installed HD pack.
  Walked over the nearby grass and retained screenshots/perf tails in
  `~/oot3d-work/regression-evidence/`. This did not reproduce the reported Ranch streak
  or reach the Deku Tree boss-room camera. It is not verification that those defects
  are fixed. Fine/Default comparison runs restarted the save and had different
  elapsed game time; do not treat them as a controlled old/new performance benchmark.
  No in-game save was made; all three save files were verified unchanged afterward.

#### Grass blinking: snapshot-only reference loss (12/05)
- **Video evidence, distinct from blade bend and Navi:** successive decoded frames of
  `2026120412470301.mp4` show the castle approach grass losing whole patches at
  frames 147–148 (4.90–4.93 s), then returning. The Ranch recording
  `2026120320032200-C6B0FC078008A5EE27F5C921D850E88D.mp4` similarly loses the
  floor grass at frames 691–692 and 698–699 (about 23.03–23.30 s). This is not
  merely a change in blade curvature. These 30 FPS recordings do not identify
  the underlying 60 Hz presentation kinds, cull slots or cameras; they do not
  prove which source fault produced those particular missing patches.
- **Established source fault:** a dropped in-between frame calls `PresentExisting`,
  not `ExecuteVisualSample`, so it publishes no temporal sample and draws no new
  grass sources. `GrassEndFrame` nevertheless treated every device frame not marked
  synthetic as real: it replaced `RealFrame` with empty placement scratch and
  cleared the source-camera reference via `EndRealFrame`. A later Full or Reduced
  sample without an intervening Step therefore lost its grass even with an
  unchanged camera and a finished, nonempty asynchronous cull. Cull lateness alone
  does not empty the current slot; losing the frame's reference makes it unmatchable.
- **Fix:** `GrassSampleFrames` distinguishes an executed real sample, an executed
  synthetic sample and a snapshot-only presentation. Only an executed real sample
  replaces the reference. A real empty Step still clears it, and scene changes
  still discard placements, cameras and the old cull. Default and Fine share this
  bookkeeping; their shaders, budgets, draw distances, FPS and gameplay semantics
  do not change. The new sample bookkeeping allocates nothing.
- **Age:** the faulty predicate arrived in `4bff1219` (2026-11-06) and is present
  unchanged in the 0.2.8 (`8d9ff2a3`), 0.2.9 (`386f9737`) and 0.2.10
  (`c52dab3b`) trees. It is not evidence of a new 0.2.10 regression.
- **Host regression:** `SnapshotOnlyFramesKeepGrassAcrossLateCullsAndFullReducedSamples`
  consumes actual cull instance bytes/ranges through the current placement/camera
  lookup, with previous/later slots, three-frame worker latency, Full/Reduced/Dropped
  samples, both styles, a real empty Step and a scene change. The old predicate
  produces zero visible grass after drops; the sample-aware predicate retains the
  same visible grass. This is CPU consumer coverage, not a GPU or console result.
- **Manual limit:** no console validation of this fix has been performed. To attribute
  the reported blinking, retain a synchronized frame-by-frame capture of the exact
  planter/Ranch-floor camera with presentation kind, source/placement availability,
  cull frame/slot/area, matching identities and range counts. Check Full and Reduced
  recovery after a dropped snapshot, plus a real empty Step and scene transition.
  Do not label the user-visible blinking or the separate pale Navi streak resolved
  from the host regression alone.


### Mirror natives for the render loops (Profile18 items 2 and 5, 11/07)
Guest replacements for the hottest loops of the game's CPU renderer, in the existing mechanism
(`guest_overrides.json`, `apply_guest_overrides.py`, `oot3d_native_guest_overrides.cpp`), all with
`"inline": true` single-line prologues, so only the functions that receive one lose their PGO profile.
- **Kind: "mirror".** Each one is the translated blocks of its range transcribed one for one: the same
  `ReadFast`/`WriteFast`/`ReadWordsFast`/`WriteWordsFast` calls in the same order, the same lazy-flag
  updates with the same liveness masks, one budget unit per block. The guest registers, flags and
  budget live in locals for the whole loop (the translation writes them back and reloads them around
  every guest store through the window's byte pointer and every budget decrement, which may alias
  them), and the per-block hook gate is a single `Hooked()` test. The exits are the translation's own,
  at the same point and with the same state: budget exhausted at block X → block limit at X; a failing
  access at instruction P → memory fault at P with the registers the earlier instructions left; leaving
  the range → resume at the translated block. Nothing is validated ahead and, after the hook test,
  nothing declines. Blocks that call translated functions stay translated (the replacement resumes
  there). The body lambdas are `always_inline`: out of line, the registers went back to the stack and
  the gain disappeared.
- **Enabled** (logs18b block entries; real time per 30 Hz step with the profile's ~200 ns per entry
  removed, over the profiled session):

  | Block | Function | Entries | Translated ms/step | Loop bench |
  |---|---|---:|---:|---:|
  | 0x00452DA4 | `CmbRenderer_UpdateTextureTransforms`, coordinator loop (call-free path) | 3.11 M | 0.43 | 1.44–1.67x |
  | 0x0046E140 | 0x0046C204 nngx state validation: emit dirty registers | 2.04 M | 0.24 | 1.33–1.53x |
  | 0x0046E048 | same loop, second register list | 0.13 M | 0.02 | 1.35x |
  | 0x0046D734 | same function: mark registers dirty | 0.68 M | 0.08 | 1.26x |
  | 0x0046DA6C | same function: runs of uniform words | 0.48 M | 0.06 | 1.28x |

- **Written, proven and disabled** (no gain in the bench; they stay in the differential test and a
  guard keeps them off): 0x00477D60 arena free-list walk (0.98x), 0x003FCA08 quad corner copy
  (0.74x), 0x00466F78 `MeshCommandPacket_PatchBoneUniforms` whole (0.83x: 17.7 blocks per call, the
  state copy in and out costs more than the block entries it saves) and 0x00368D94 unsigned divide
  (1.03x, 4 blocks per typical call). Like the five math natives of 2026-10-18: short bodies lose.
- **Left translated:** 0x003F96BC (straight line; its cost is three external `Mtx3x4_Multiply` calls
  per call, 1.4–2.0 µs each in the profile, which a replacement would still make the same way),
  0x003F9D9C (a translated call in each of its 6 iterations), 0x0047FE44 (one block and a tail call),
  0x00452934 (calls in every mesh iteration; the skip path is 2 blocks), 0x00350820 `Array_Construct`
  (an indirect constructor call per element), 0x002DC370 (double-precision `pow`, 1,921 calls in the
  whole session from `AudioPitchTable_Generate`, software binary64 in the translation).
- **Exactness:** `run_guest_override_equivalence.py`, 200 thousand trials per replacement, zero
  differences: host with the fastmem window on (all 33 entries) and off (the nine new ones), and
  qemu-aarch64 (devkitA64, Switch flags, native VFP) for the five enabled ones (`--only` now takes a
  comma-separated list). The five do no floating point: in the Switch build (`-ffp-contract=off`, as
  the shards) four use no FP/SIMD register at all and 0x0046DA6C only moves integer state through
  SIMD registers (no arithmetic, no FPCR). Under qemu, the older 0x0046700C case takes hours at 200
  thousand trials (1,106 s on the host: two thirds of its trials run to the 1 M-block budget), so a
  full 33-entry qemu run needs a lower trial count for that case. The harness gained scenarios for the nine new entries, a stub for indirect
  calls in the call closure (both sides take the same exit), the renamed translation in patched copies
  that call a function with its own override, and a loop-only benchmark.
- **Benchmark:** `GUEST_OVERRIDE_BENCH=loop TRIAEVUM_FASTMEM_WINDOW=1`: both sides on the window
  (the console's memory path); the replacement runs alone and the translation runs from the same block
  with a budget of exactly the blocks the replacement consumed, so it stops at the same resume block;
  TSC cycles per guest block on the Ryzen. (`GUEST_OVERRIDE_BENCH=1`, the old mode, measures the
  replacement on a heap image, the slow path, against the translation on the window: with the window
  on it is not a fair comparison. In the loop bench the older 0x0046700C copy measures 0.82x and
  0x003563E0 1.03x.)
- **Expected effect** [INFERENCE: x86 ratios applied to the console profile]: −0.2 to −0.3 ms per 30 Hz
  step on the profiled mix, more where draws rise (room 8 attacks, bush cutting), since both functions
  run per draw.
- **A/B on the console:** `config/guest_overrides_disable` (text: hex entries and/or `mirror` for this
  round's replacements); `config/no_guest_overrides` still turns every replacement off.
  `logs/perf.txt` gets a `natives:` line per window: `overrides=on|off calls= declined= disabled=` and
  `entry=calls/declines` for each mirror replacement that ran.
- **Build:** `build-fork.sh` with `PGO=use` regenerates the `-pgo` C++ in place with the checkout's
  `generate_whole_aot_cpp.py --guest-overrides` and `apply_guest_overrides.py`, both reading the
  checkout's `guest_overrides.json`; with `AOT_GENERATOR=7baf1fde8b` the path (and so the `.gcda`
  names) is unchanged. Checked on a copy of `fork-gen-7baf1fde8b-pgo/cpp`: only shards 091 and 180
  change, both keep their line count (only the five block-label lines change; both already had the
  include), and both compile for the Switch. The functions that receive a prologue lose their
  profile: 0x0046C204 (3,528 instructions, still in the hot list) and 0x00452B40. Note for later
  rounds: a function prologue and a block prologue cannot share a function (`find_definition` needs
  the unmodified signature line), so a whole-function replacement of a function that already has a
  block replacement goes on its entry block (as the disabled 0x00466F78 does).

## Next steps

- Future ideas (user request, 2026-10-17):
  - "Light grass" for the Switch: done on deko3d (see "Grass on deko3d" above).
  - Other PC effects (toon shading, outlines, wider FOV) adapted to GL, if they fit on the GPU.
  - Mods: test community HD texture packs (Citra/Azahar format) in the texture
    replacement system (`.o3tu`/PICA), after the video memory fix; replacement of data files
    (models/text) by the runtime; code mods require regenerating the AOT per mod.

### Frame generation: options evaluated (2026-10-22, notes only, nothing implemented)
1. **Eden on PC with LSFG.** The code already exists in Eden (`src/video_core/frame_gen` and
   `renderer_vulkan/present/lsfg_*`), but only compiles on Android (`ENABLE_LSFG` via
   `cmake_dependent_option "ANDROID"`), and the Qt UI hides the options (`IsAndroidOnly` in
   `src/yuzu/configuration/shared_widget.cpp`). There is a local patch, not yet compiled or tested
   (`~/projetos/eden-framegen-pc/framegen-pc.patch`, based on `BASE_COMMIT`). It enables `ENABLE_LSFG` on
   all platforms, shows frame_gen, multiplier, target_rate and flow_scale in the UI and adds the
   translations in `src/qt_common/config/shared_translation.cpp`. It needs the user's own `Lossless.dll`
   in `%APPDATA%\eden\lossless\`; Eden only reads the file, no login.
   - Pending on the Ryzen: update Eden to Nightly PGO v3, store `Lossless.dll` in
     `D:\Ferramentas`, build with the patch and test. The GPU is the integrated Vega, so the
     cost must be measured.
2. **Frame gen in the port (Switch): not recommended for now.** Eden's LSFG is Vulkan (shaders
   DXBC→SPIR-V), and the port is OpenGL/Mesa. The Switch GPU is already the bottleneck: 3× scale stalled and we went back to
   2×. The preferred path is the native 60 FPS interpolation already on the roadmap
   (`native30_interpolated`). A simplified version should only be reconsidered if the cost measured in Eden
   on the PC (Vega) is low. The repository is public and Eden's code is GPL-3: first, check
   license compatibility and require the user to bring their own `Lossless.dll`.
3. **Frame gen directly on the Switch (sysmodule): nothing known exists.** The alternative is Switch Frame
   Tap, a homebrew that streams over USB to the PC at 1080p60 (https://gbatemp.net/posts/10917720/),
   combined with Lossless Scaling on the PC. It works with any game, including the port, but adds
   latency. Compatibility with AMS 1.11.1 / FW 22.1.0 has not been verified yet.
### Cheaper, paced 60 FPS interpolation (2026-10-17)
- **Native replay skipped on GL** (`config/native_replay` = `1` restores the old behavior). Each step frame
  was drawn twice: in the native namespace (1), which exists to return pixels to guest memory
  (read-backs, savestate), and in the visual one (2), which is what gets presented. The GL backend never reads namespace 1
  (textures always come from the guest bytes; no read-back nor savestate capture), so the whole
  scene was drawn for nothing: half the GPU at 30 FPS, a third with `config/fps60`. The backend reports this
  via `PicaNativeNamespaceObservable()` (Vulkan stays `true`). The only thing crossing namespaces: the
  shadow consumer (Shadow2D) took the image from namespace 1 (the first in the map); now it prefers the
  one from its own namespace. At 30 FPS the image is the same; with fps60 the shadow no longer runs one step ahead
  of the geometry (a fix). `perf.txt`: `native_replay_skipped`.
- **"Keep game speed" pacing** (`config/interp_pacing`, on; `0` draws every
  intermediate as before). A governor on the render thread
  (`oot3d_native_interpolation_pacing.h`) learns the recent cost of each frame type (max of
  GPU time and render thread time) and, for each intermediate, picks the best level whose pair
  (step + intermediate) fits in two refreshes (33.3 ms): full, reduced or **dropped**
  (re-presents the step image: only the already-made copy + RCAS, no scene replay). Starts at full and only
  goes down on real measurement: the current level must have been measured and the pair exceed 100% of the budget in
  3 consecutive decisions; goes up when the better level's pair fits in 97%. Probes every 60 decisions below
  the preferred one. (1st version, bug on console: 95%/90%, probes every 150 and, before the GPU clock
  calibration, cost = render thread + swap — swap includes the vsync wait —; the first seconds
  dropped due to inflated costs and a ~16+16 ms pair, which fits, never got back below 90%: stuck
  in `dropped`, ~30 real frames presented irregularly. Without a GPU clock the cost is now only
  the render thread's.) The cost of an undrawn level is estimated
  as the step cost × the last measured ratio (both are a replay of the same scene), so it
  comes back by itself when the scene gets light; probes (one at a time, never-measured level or every 150
  intermediates below the preferred one) refresh the ratio. Spikes count at most 2× the average
  (SwitchWakerHD `interp_pacing.h`). The step frame never changes; logic never depends on the
  intermediates (the scheduler still coalesces refreshes).
- **Reduced resolution for the intermediate** (`config/interp_scale`, e.g. `1.5` with scale 2; multiples
  of 0.25 below the scale; absent = off). An intermediate that doesn't fit at full is drawn in its own
  namespace (3) with targets at the smaller scale (`SetPicaNamespaceResolutionScale`; viewport,
  scissor, copies and presentation use the target's scale) and FSR EASU upscales as always.
  `config/interp_scale_mode` = `always` reduces every intermediate. Only applies if the sample clears (memory
  fill) each target before the first draw (color; depth/stencil if used), because namespace 3
  only sees some frames; otherwise goes full (`reduced_refused`). Refused with `antialiasing` on (the
  AA images would have to be reallocated every frame).
- Console crash with `interp_scale=1.5` (2026-10-17, mallinfo found the heap corrupted at the 21st window):
  in the session's perf.txt the reduced level never drew (`interp_reduced=0` in all windows,
  `gl_targets=2`: no namespace 3 targets); only in the last window were there 11 "reduced" decisions, all
  refused (`reduced_refused=11`) by the CPU check. That check had function-`static` vectors;
  it now uses session scratch (`oot3d_native_reduced_replay.h`) and
  `oot3d_native_reduced_replay_stress_tests` (worker generating real frames, render thread with the
  governor alternating full/reduced/dropped ~200 times in 6000 frames, guest thread reading the
  counters) passes clean under ASan and TSan. `SetPicaNamespaceResolutionScale` no longer deletes live images
  (refuses if the namespace already has targets). `config/heap_check_windows` (1–1000, default 20) controls the
  mallinfo frequency: `1` finds a corruption ~5 s after it happens.
- **Stall-free GPU time** (`oot3d_native_gpu_frame_timer.h`): `glQueryCounter(GL_TIMESTAMP)` at the
  start and end of each frame, read only when available (ring of 8). The switch-mesa GPU clock
  is not in ns (SwitchWakerHD measured 1.63 real ns per "ns"): the factor is calibrated against the
  CPU clock over a base of ≥ 3 s and nothing is used before that (`gpu_timer=0`; the governor uses render
  thread + swap time).
- **Reused EASU** (part of `gl_lean`): re-presenting the same image (dropped intermediate,
  presentation without a new frame) skips EASU and only runs RCAS from the stored upscaled image.
- Bottom screen/HUD: in the TopScreen profile the bottom screen is already recomposed onto the top one and the HUD (N64 UI) is
  cheap and may change every refresh; nothing to reuse. Shadows: depend on actor matrices
  (interpolated), can't be reused in the intermediate.
- `logs/perf.txt`, `interp:` block (per 150-frame window): `pacing interp_scale level
  step_frames interp_frames interp_reduced interp_dropped other_frames reduced_refused repeat_fallbacks
  native_replay_skipped probes level_changes gpu_timer gpu_ns_per_tick`, `gpu_ms_<type>` and `rt_ms_<type>`
  (average GPU and render thread ms per type: step/full/reduced/dropped/other) and the estimates
  `est_step_ms est_full_ms est_reduced_ms pair_budget_ms`.
- Test: `oot3d_native_interpolation_pacing_tests` (governor, measurement latency, hysteresis, spikes,
  GPU queue simulation: with dropping the steps stay on time, without dropping >100 late).
- A/B on console: `native_replay` = `1`; `interp_pacing` = `0`; `interp_scale` = `1.5` (and
  `interp_scale_mode` = `always` to see the cost/quality of reduced on every intermediate).
- Probes after an area entry, failed probes and the render-thread holds: see "60 FPS back sooner after
  entering an area" below (`config/pacer_entry_recover`).

### 60 FPS back sooner after entering an area (`config/pacer_entry_recover`, 08/11, test.13)
- **Report (test.12):** "we still have the frame drops, but if I stay in the area it stabilizes to 60".
- **What the logs show** (logs20a-e, `perf.txt` 150-frame windows, `hitches.txt`, `deko3d.txt`):
  - The first 1-1.5 s in an area carry one-off work: the HD pack decodes the scene's images (69-73
    images, 1.1-1.35 s on the workers) and the render thread uploads them (slow fences, up to 16 ms),
    and grass placements are loaded or built (0.3-1.2 s). The pair goes over 33.3 ms, and after 3
    decisions in a row the in-between frames drop: 30 FPS.
  - 20a Kokiri: entered at frame 11982 and decoded until about 12055; render-bound frames
    (`hitches.txt:80-96`) until 12065; dropped from about 12040. The window at 12150 (`perf.txt:625`)
    shows 16 full and 55 dropped in-between frames. The window at 12300 (`:632`) shows 5 dropped, then
    `probes=1 level_changes=1`. In total 60 dropped decisions, so the first probe brought 60 back, about
    1.6 s after the work had ended.
  - The same pattern at 20b 6900/7050 (74 dropped; the work had ended at about 6858, before the
    drop) and at 20d 9300 (60 dropped, the probe recovered).
  - Why the estimate did not bring 60 back by itself: the full in-between frame's ratio learnt while
    the work ran stayed high (`est_full_ms` 19.3 against `est_step_ms` 16.2). Nothing is drawn while
    dropped, so only a probe refreshes it. Settled, the Kokiri pair is 16 + 16 = 32.0 ms, under the
    97 % recovery threshold of 32.3 ms; the stale estimate said 35.5.
- **Changes** (`oot3d_native_interpolation_pacing.h`, on by default):
  - **Entry window.** The game thread hands each scene change to the render thread (`NoteEntry`).
    The next 300 in-between decisions (10 s) are the entry window.
  - **Probing after the work.** On deko3d the render thread tells the governor whether entry work
    is still running (`Deko3dEntryWorkPending`: HD pack decodes queued or running, or grass placements
    requested and not yet made). Once it ends, the first probe comes 3 decisions later, then every 10
    decisions (1/3 s). This applies only while the estimated pair is within 1.10 × the budget.
    - Kokiri's estimate at the drop was 1.05-1.07 × the budget. The Hyrule Field entrance with its grass
      at the cap was 1.14-1.25, so it gets no entry probes.
    - Without the signal (another renderer), entry probes start at the entry.
  - **Back-off.** A probe whose measured pair does not fit is a *failed probe*. Each failed probe in a
    row doubles the interval: 10 → 20 → 40 → 60 inside an entry window, and 60 → 120 → 240 (8 s)
    elsewhere. A return to full, or a probe that fits, resets it. A view that really is too heavy
    therefore sees fewer probes (each one a late in-between frame), not more.
  - **Holds are not work.** The texture pack hold (`config/texture_pack_hold`) and the grass hold
    (`config/grass_hold`) report their wait (`Deko3dNoteRenderHold`). The frame's render-thread cost
    leaves the wait out, so a held frame neither counts towards a drop nor inflates the ratio.
- **`config/pacer_entry_recover`:** absent or `1` = on; `0` = the former pacer (a probe every 60
  decisions, holds counted as work).
  - The entry and failed-probe counters are kept either way, for A/B.
  - Desktop: `TRIAEVUM_PACER_ENTRY_RECOVER`.
  - Start line: `TRIAEVUM_INTERP_PACING ... entry_recover=1 entry_probe_interval=10
    entry_decisions=300 max_probe_interval=240`.
- **`perf.txt`, `interp:` block** (per window): `entry_recover`, `failed_probes`, `entry_probes`,
  `entries`, `entry_30_s`, `probe_interval`, `held_frames`, `held_ms`, `entry_work_frames`.
  - `entry_30_s` is the time below full inside entry windows: the in-between decisions × the pair.
  - `probe_interval` is the outside-entry interval now (60, doubled per failed probe in a row).
  - `entry_work_frames` counts the frames whose entry work was still running.
- **Estimate on the recorded entries** (`[INFERENCE]`: the windows are 2.5 s wide). Assumptions:
  - the work ends where the pack's preload ends;
  - a probe before the last render-bound hitch of the entry fails.

  | Entry | Before | After |
  |---|---|---|
  | 20a Kokiri | 2.0 s at 30 | 1.0 s (0.35 s if the first probe fits), +1 failed probe |
  | 20b Kokiri | 2.5 s | about 0.4 s |
  | 20d Kokiri | 2.0 s | about 0.4 s |
  | 20e Kokiri (enemies, CPU-bound too; first probe at 2 s failed) | 3.7 s, flapping | about the same (the estimate recovers it), +1-2 failed probes |
  | 20a/20b/20d/20e Hyrule Field entrance (estimate over 1.10 or hopeless) | — | no entry probes; same stay; back-off only (20b 4 → 2 probes) |
  | 20c Hyrule Field entrance (461 MHz, Full, 1.01) | 2 failed probes before 60 | 4 failed probes before 60; same stay |
  | Heavy runs without an entry, all five sessions | 38 probes | about 28 (back-off) |

  - Over all runs of at least 60 dropped decisions the totals are 38 probes before and about 28 after.
  - Not one more level change: a failed probe never changes the level.
- **Tests:** `oot3d_native_interpolation_pacing_tests`.
  - `TestEntrySpikeThenRecovery`: 20a's numbers. With the signal, back at full 2 pairs after the work
    ends (formerly 19-49). Without it, within 30.
  - `TestSustainedHeavyViewDoesNotOscillate`: 18 + 18 ms and 19.5 + 21 ms held for 20 s give 1 level
    change. Failed probes: 5 in the entry window against 4 before, and 6 against 9 over 20 s. None in
    the 1.22 view.
  - `TestFailedProbeBacksOff`: gaps of 120, 240, 240; reset by a return to full or by a probe that fits.
  - `TestProbesHappenWhileDropped` now checks both settings.
  - Guards: `tests/switch/test_bug_guards.py` ("08/11 (test.13)").
- **Console check:** enter Kokiri Forest from the Lost Woods, then:
  - The window after the entry has `entries=1` and `entry_work_frames` > 0, and `entry_30_s` is
    around 0.4-1 s (before: 2 s).
  - `held_frames` is 1-2 with `held_ms` matching the `world pack ... hold` line in `deko3d.txt`.
  - In the Hyrule Field grove at Full, `failed_probes` per window falls to 0-1 as `probe_interval`
    climbs to 240.
- **Stale ratio (09/11, test.15; logs22a, Perf21 §1, Perf22 §7).** At 30, no full in-between frame is
  drawn, so the full frame's ratio stays whatever it last measured.
  - **What the logs show:**
    - 22a's Hyrule Field entry learnt 1.24 (`est_full_ms` 26.2 against `est_step_ms` 21.1,
      `perf.txt:352`). Then 150+ decisions passed with nothing drawn and no probe (pair 42–47 ms, beyond
      the 1.25 × budget probe limit; `:359,366` show `probes=0`).
    - At 6600 the step was down to 14.43 ms, but 14.43 × 2.24 = 32.37 missed the 32.33 return
      threshold (`:366`). Measured in the next window, the ratio was 1.12 (`:373`).
    - The Kokiri entry's 1.19 (`:422,429`) came with a hopeless pair; the probe at 8100 measured 0.94.
    - Steady scenes measure 0.94–1.12 (Perf21: 0.98–1.10).
  - **Change** (`StaleRatio`, part of `config/pacer_entry_recover`; `0` turns it off with the rest):
    - **When it fires:** the step is down far enough that a pair with ratio 1.10 would return to full
      (step ≤ 0.97 × 33.33 / 2.10 = 15.4 ms at 60 FPS), while the full frame's ratio is above 1.10 and
      has gone unmeasured for 30 decisions (1 s).
    - **What it does:** probes the full level at once, ignoring the probe interval, the back-off and
      the 1.25 limit.
    - **Back-off:** a failed stale probe doubles its own wait (30 → 60 → … → 240 decisions). Failed
      regular probes don't count towards it, because they were measured in the heavier view the falling
      step has left.
    - **Why heavy views are unaffected:** above 15.4 ms of step it never fires, whatever the ratio.
      That covers every heavy view in Perf21 and Perf22: 15.9–22.3 ms per step frame. A probe never
      changes the level by itself; only its measurement can bring 60 back.
  - **Counter:** `stale_probes` in the `interp:` block (probes made early for a stale ratio).
  - **Estimate** (`[INFERENCE]`, from window ends only):
    - **22a 6600:** going back to 60 needs the step at ≤ 15.25 ms with the fresh 1.12, against ≤ 14.43
      with the stale 1.24. If the step fell evenly through that window (gS 18.3 → est 14.43), that
      gap is about 13 decisions, so about 0.45 s less at 30.
    - **A step that settles between 14.4 and 15.4 ms:** before, it stayed at 30 until the next regular
      probe: up to 2 s, or up to 8 s once the back-off had grown. Now it returns within about 1 s.
  - **Tests:**
    - `TestStaleRatioRecoversWithinOneProbe`, fall case: the step falls from 19.5 to 11 ms with a real
      ratio of 1.12. At every phase of the probe schedule it is back at full after one probe (worst 32
      pairs, against 37).
    - Same test, plateau case: a 15.0 ms plateau after the back-off had reached 240 returns within 22
      pairs, against 52 before.
    - `TestStaleRatioHeavyViewsDoNotFlap`: steps of 16.0 ms with noise, 16.8, 17.4 and 20.4 ms give no
      stale probe and no extra level change. A view whose ratio really is 1.2 (15 ms) gets 3 stale
      probes in 20 s and no level change, against 10 regular probes before.

### Texture/object flicker when turning the camera fast (fps60, 2026-10-24)
- **Symptom** (pgo5o, `config/fps60`, `dynamic_resolution`, `fps60_mode=adaptive`): when turning the
  camera fast, a texture/object "flickers" for under 1 s. At pure 30 FPS it practically doesn't happen.
- **Cause** (`oot3d_native_pica_visual_frame.cpp`): fps60 presentation stays one step behind and,
  for each game step, shows the step frame (alpha 0, instant of the previous step) and the
  intermediate (alpha 1/2). Both were sampled over the **draw list of the new frame**. The game
  culls with each step's camera; turning fast, each step removes pieces at one screen edge and
  adds pieces at the other. So: (1) a piece the game culled in the new step vanished in both refreshes
  (~33 ms) — a hole at the trailing edge; (2) a piece the game added was drawn with the new step's
  camera: a whole step out of place in the step frame, half a step in the intermediate. At 30 FPS
  the game frame is drawn as-is, so it doesn't show. Paired draws only swap uniforms and
  stay correct.
- **Fix** (on by default; `0` in the file restores the old behavior for A/B):
  1. `config/interp_exact_step`: the step frame (alpha 0) is exactly the previous game frame
     (`ViewOot3dPicaVisualFrame(previous)`: its draws, uniforms and textures).
  2. `config/interp_carry_unmatched`: in the intermediate, the camera is measured on paired world draws
     (static, no skinning, top target): Δ = VM_prev × VM_cur⁻¹, by voting (moving actors
     disagree and lose). A draw only in the new frame starts where the previous camera saw it (view
     rows × Δ, interpolated like the paired ones); a draw only in the previous frame is kept (right after
     the previous neighbor's pair, same target, after the clear) and moves to the new camera (Δ⁻¹). Works
     with the camera in the view rows or embedded in the model. Without a camera measurement: old behavior.
- **Diagnostics in perf.txt** (`interp:` block, per window): `exact_step carry_unmatched transitions
  trans_unmatched unmatched_prev unmatched_cur carried_cur inserted_prev unmatched_no_camera
  camera_measured discontinuities` (averages per transition). If `unmatched_no_camera` is high and
  `camera_measured` low, the camera wasn't measured and the intermediate fix didn't act.
- **Ruled out** (`[decision]` guards): DRS (the depth fill clears the whole attachment without
  scissor; the scale changes at most once per FrameSerial, so step and intermediate use the same one);
  texture cache (key by content hash; an evicted entry is decoded again from the
  plan's bytes: delay, never a wrong pixel — and it would apply at 30 FPS too); hold (the dropped intermediate
  re-presents the whole last presented frame).
- Test: `oot3d_native_pica_visual_cull_tests` (camera turning 9°/step in a ring of pieces culled
  as in the game, camera in the view and embedded in the model): old 288 missing + 144 displaced + 144
  extra in 160 samples; with the fix 0. Still camera: sample identical to the old one.

### Floor shimmer on deko3d: the PICA LOD bias applied twice (2026-11-06)
- **Symptom** (0.1.2-test.6, `logs15`/`logs15sc`, Forest Temple; reported as "some flicker" on
  deko3d since test.3): "square pixels flickering on the floor texture", with the HD pack on, scale
  3.00, fps60. Not on PC (Vulkan).
- **Cause:** the generated fragment shaders apply the PICA LOD bias themselves:
  `textureLod(pica_textureN, coord, lod + fragment_uniforms.texture_lod_bias[N])`
  (`oot3d_native_pica_fragment_shader_gen.cpp`, `pica_sample_texture0..2`). The deko3d sampler
  carried the same bias again (`sampler.lodBias = LodBiasRaw / 256`, `PicaResources::SamplerSlot`),
  copied from the GL backend's `GL_TEXTURE_LOD_BIAS`; a sampler bias adds to an explicit LOD too
  (Vulkan spec, LOD operation: λ' = λbase + sampler.bias + shaderOp.bias, λbase = the shader's Lod;
  GL: `TEXTURE_LOD_BIAS` likewise; deko3d writes it into the TSC). The Vulkan backend keeps
  `mipLodBias` 0 (`gfx_vulkan_pica_textures.cpp`, `SamplerState.LodBias = 0`). The Forest Temple's
  room models (RomFS `scene/bmori1_*_info.zsi`, texture bindings at material + 0x10, bias float at
  + 0x10 of each) use −1.7 on 372 of 424 mipmapped bindings (−1.0 on 48), floors included
  (`frs_yuka_02`, `frs_k_yuka_01/02` in room 8, `frs_jutan_*`). deko3d sampled them at −3.4: level 0
  stays until a pixel covers 2^3.4 ≈ 10.6 texels (3.2 on PC and on the 3DS), so a floor seen at a
  distance or a grazing angle undersamples its full-size level, and each texel square blinks as the
  camera (or an fps60 in-between frame) moves. The pack's larger images make it worse.
- **Fix:** the sampler has no LOD bias (`dkSamplerDefaults`' 0), and the bias left
  `PicaSamplerKey` and `PicaTextureKey`: one sampler, one texture and one pack upload per image
  whatever the bias (room 8's `frs_water_01` is sampled with −1.0 and −1.7 by one material: two
  textures and two pack uploads before). No shader change, no `deko3d.pack` rebuild.
- **Expected on the console** (estimate, not measured): far and grazing floors and walls as stable
  as on PC; distant surfaces read smaller levels, a little less texture bandwidth. `resources
  (frame)` in `deko3d.txt`: `samplers=` lower than test.6's 24–27 for the same route, `textures
  created=` slightly lower.
- **Other leads, checked against the code and logs15:** in-flight reuse (evictions and slot frees only
  for entries idle 2 frames, right after the fence wait of a 2-frame ring; uploads before a full
  barrier with image/descriptor invalidation), block decode (the shared `DecodePicaTextureRgba8`,
  like Vulkan; a decode error would not blink), fps60 (`exact_step=1 carry_unmatched=1` in every
  `interp:` window; in-between frames draw the same textures), depth (Z24S8, the PICA's 24 bits;
  z-fighting makes bands, not texel squares). Native/pack swaps: `live=` never passed the 96 MiB
  budget at the log points (max 68 MiB) and `created=` grew 13–100 per 30 s, so each swap is a
  one-time pop, not a flicker. Two counters say it directly in the next logs:
  `evicted=N (budget M)` (M: textures evicted for the budget, not after 30 s idle) and
  `pack images=N (again M)` (M: pack images uploaded again under the same settings, evicted
  meanwhile; the surface showed its native texture for the frames in between). Both should stay 0
  in one area at the default budget; if they grow, raise `config/gl_texture_budget_mb`.
- The GL backend (`gfx_opengl_pica.cpp`, not used on the Switch) still sets `GL_TEXTURE_LOD_BIAS` on
  top of the shader's; Vulkan's pack images are uploaded single-level (no mips).
- Tests: `oot3d_deko3d_backend_tests` (`TestSamplerAndTextureKeys`: a −1.7 bias gives the same
  sampler and texture key as none); guards "the PICA LOD bias is applied once" (no `.lodBias =` in
  `gfx_deko3d_pica_resources.cpp`) and "the shader is where the PICA LOD bias is applied".

### Texture filter: Linear or Nearest, `config/texture_filter` (12/02, issue #25)
- **Request** (@akmal037, #25): L3+R3 > Video > "Texture filter", Linear (default, the current look) or
  Nearest (sharp, blocky texels, especially with the original textures).
- **Before:** each PICA texture's sampler follows its own config bits: `MakePicaSamplerKey` takes the
  min/mag LINEAR/NEAREST and mip bits of the texture unit (`PicaTextureView::MinLinear`, `MagLinear`,
  `MipLinear`), so the game's own NEAREST textures were already sampled nearest. Pack images
  (`UploadReplacement`) use the native texture's key with the LOD range moved down. The handle of a
  draw is (image slot, sampler slot), built at every `Prepare` in `PicaResources::TextureHandle`.
- **Change** (`gfx_deko3d_texture_filter.h`, deko3d only; the GL backend is not used on the Switch):
  each cached texture keeps its sampler key; under Nearest a world draw's game texture is bound with
  a twin sampler, the same key with min and mag NEAREST (`FilteredPicaSamplerKey`), made at its
  first such draw (`PicaResources::Handle`). Linear binds exactly the sampler it always did (no twin
  is made, the descriptor count is unchanged). The mip filter stays the game's: a linear chain
  becomes nearest-mipmap-linear, sharp texels with no visible band where the level changes; the
  LOD range and wrap are unchanged, and the shader still applies the PICA LOD bias once.
- **Not changed:** draws in the Ui domain or layer (HUD, pause pages, text boxes), the relocated
  bottom screen (`RelocatedMenuDraw`, asked under Nearest), HUD images and SariaUI's substitutions
  (`PackMenu`), textures over a rendered copy (`CopyReferences`: render targets), Shadow2D and the
  lighting LUTs, and every sampler outside the PICA draws (scanout, upscaling, the simple shadow's
  `mLinearClampSampler`, the TopScreen art and fonts in `gfx_deko3d_ui.cpp`).
- **Live:** the Video tab publishes the choice and writes the file on the settings writer's thread
  (`"nearest"`; Linear removes it); `PicaResources::BeginFrame` takes the published choice, so it
  shows from the next frame. One `PicaResources` draws both halves of split screen: both follow it.
  `deko3d.txt`: `resources: ... texture filter linear|nearest (config/texture_filter)` at start,
  `resources: texture filter nearest (Video tab)` at a change; `samplers=` grows by the twins.
- **Console check:** Kokiri Forest (ground, grass texture, house walls) and Link's face up close
  (first person or a talk camera): Nearest shows square texels, Linear the smooth look; the HUD
  hearts, rupee counter, buttons and the pause menu pages stay smooth under both. Toggle in place.
- Tests: `oot3d_deko3d_backend_tests` (`TestTextureFilter`: the file, publish, the twin key for linear,
  mag-only and PICA-nearest textures, which draws follow it, UI samplers untouched); guards "Texture
  filter Linear binds the game's own sampler", "Texture filter leaves HUD draws and rendered copies",
  "the renderer takes the Video tab's published texture filter", "Nearest clears only min/mag
  linear" and "the Video tab publishes the texture filter".

### Top screen at one sample per presented line on deko3d: `config/deko3d_line_samples` (07/11)
- **Waste** (GpuScout audit, Forest Temple room 8): the game renders its 240 presented lines
  twice (the 480 columns of its 480x400 top target) and its display transfer averages each pair.
  deko3d kept both samples at host resolution: 1440x1280 at 3x for 720 lines; at the DRS floor
  2.25, 1080x960 averaged down to 540x960, then stretched to 720p. The PC Vulkan backend already
  renders one sample per presented line (`render_resolution_policy.h`).
- **Now** (default): the same policy on deko3d. `PicaTargetSamplingX` asks
  `Oot3d::NativeTopScreenStorageSamplingX` with the extent the allocation scale presents: 0.5 for
  the top target from scale 2 (at least the game's 480 samples), 1 below it, for the bottom screen
  and every other target. A target's X (the presented vertical axis) scales by
  `ScaleX = Scale * SamplingX`; Y (presented width, widescreen) is unchanged. The display
  transfer's 2:1 filter becomes a 1:1 copy (`PlanPicaTransfer`, as Vulkan's
  `SourceAtPresentedDensity`); the display image, its content and the scanout keep their extents.

  | scale | test.7 (two samples) | now (one) | lines |
  | --- | --- | --- | --- |
  | 3.00 | 1440x1280, 1.84 Mpx | 720x1280, 0.92 Mpx | 720 |
  | 2.75 | 1320x1173, 1.55 Mpx | 660x1173, 0.77 Mpx | 660 |
  | 2.50 | 1200x1067, 1.28 Mpx | 600x1067, 0.64 Mpx | 600 |
  | 2.25 | 1080x960, 1.04 Mpx | 540x960, 0.52 Mpx | 540 |

- **What follows the target:** viewport and scissor scale X by `ScaleX` (`PlanPicaViewport`,
  `PlanPicaScissor`, the widened path's X edges); placed UI and the widescreen canvas keep their
  Y-axis rules (`Scale`, `ScaleY`), so proportions hold. Dynamic resolution keeps the
  allocation's sampling at every level (`PlanPicaDynamicExtent`), the copy fills the content
  corner and the two-texel edge bands work as before. Grass draws with the scene's viewport and
  scissor (`RememberGrassScene`); fps60 in-between frames replay into the same target. Save states
  resample each axis to the guest extent and back (`MakeGuestExtentSnapshot`, `PlanRestorePixels`),
  so a state loads under either setting.
- **Scale range, chosen on purpose:** unchanged (`config/resolution_scale` 3, DRS floor three
  steps below: 2.25). The ceiling 3 is now a true 720p, one rendered line per panel line; the floor
  is test.7's heavy-room sharpness (540 lines) at half its pixels, so no level is blurrier than
  test.7. The controller's pixel model still holds (area ∝ scale², both axes linear in the scale);
  its fixed part (`FixedFraction` 0.35) is now relatively larger, which only makes up-steps more
  cautious. (test.8 showed the controller never climbed at 60 FPS at all, for another reason: see
  "Dynamic resolution on deko3d: its own calibration" below.) Every level spends less GPU than
  test.7 at the same level. Lost: the game's own vertical
  2:1 averaging (Vulkan already drops it).
- **Expected** (estimates, not measured; scene time taken as 60-75% pixel work): room 8,
  lighting off, 60 FPS: `busy_ms` 14.9 → about 9-11 at 2.25; the controller should settle at 2.5
  (600 lines) at about 11-11.5 ms, with the in-between frames fitting. At 30 FPS (scale 3) about
  13-14 ms where test.7 would draw 1.84 Mpx. Per-pixel lighting (47 ms at 2.25) roughly halves
  its pixel part: about 25-27 ms.
- **Log:** `deko3d.txt` at start: `targets: resolution scale 3.00, widescreen factor 1.067, top
  screen one sample per presented line (config/deko3d_line_samples 1)`, and the created target
  `targets: 720x1280 (native 480x400 …, wide)`. Every `perf.txt` window's `dkperf` line ends with
  `top_w= top_h= top_line_samples=`: the drawn extent of the last presented top scene (DRS level
  included) and 1 or 2.
- **Back to test.7:** `config/deko3d_line_samples` containing `2` (read at start).
- **Console check (1 minute):** room 8, 60 FPS, lighting off, 30 s standing still: `dkperf`
  `top_w` 540-720 with `top_line_samples=1`, `top_h` 960-1280, and `busy_ms` against test.7's 14.9
  at the window's `drs_scale`; the picture no softer than test.7. With the `2` file: `top_w` twice as
  large, as test.7.
- Tests: `oot3d_deko3d_backend_tests` (`TestTopScreenLineSamples`: config parse, policy agreement
  with Vulkan, both settings at 3 to 1.5 with and without widescreen, transfer copy against
  average, display extents, edge bands, scanout, viewport tiling, area ∝ scale²;
  `TestSavestateRoundTrip`: a one-sample target saved and restored), `oot3d_native_a32_input_tests`
  (touch on the 720x1280 target); five guards "deko3d top screen at one sample per line". No shader
  change, no `deko3d.pack` rebuild.

### Dynamic resolution on deko3d: its own calibration (07/11)
- **Seen** (0.1.2-test.8, `log16`, Per-pixel, HD pack, grass Near): "30 FPS looks sharper than 60".
  In `perf.txt` 232 of the 234 windows at 60 FPS show `drs_scale=2.25` (540 lines; the other two
  2.5), title screen and Temple of Time included; all 25 at 30 FPS show 3.00 (720 lines).
- **Cause: thresholds from the GL timer.** The controller (`oot3d_native_dynamic_resolution.h`) was
  calibrated in tour17/tour19 on GL: 3 ms of GPU per pair the GL timer misses (`HiddenGpuMs`), down
  when the pair + 3 passes 85% of 33.3 ms (a step frame over 12.7 ms), up when the pair predicted one
  level up + 3 fits 80% (from 2.25: a step frame of at most 10.1 ms). On deko3d the device times its
  own frames (busy = scene + tail) and nothing is hidden: room 8 held 60.0 FPS with no in-between frame
  dropped and no late step at `busy_ms` 16.8 (windows 32400-34200, `drs_pair_ms` 36.2 = 2 x 16.6 + 3),
  and the governor drops exactly where the timed pair passes 33.3. The title (step frame 10.4-11.4 ms,
  windows 300-900) and the Temple of Time (10.5-11.9, windows 4950-6150 and 22500-23250) use 67-71% of
  the pair and never met the up test. Neither CPU nor GPU held them there: the controller's own
  thresholds did. The one climb (window 24750, step 9.7) fell back at 12.6 (window 25050).
- **What 3.00 costs at 60:** the same spots at 30 FPS give the real cost per scale. The Temple of Time
  at 3.00 takes 16.0-20.3 ms of GPU a frame (windows 21600-22200, 23700-24300; `scene_ms` 10.8 → 19.5
  against 2.25: x1.81 for x1.78 the area, all pixel work with Per-pixel lighting); room 8 25.8
  (x1.55, about 0.3 fixed). A 60 Hz frame has 16.7 ms, so 3.00 cannot hold 60 FPS in those places
  at stock clocks with Per-pixel; the reachable level there is 2.5 (600 lines), 2.75 in lighter shots.
- **Fix:** `UseDeko3dDynamicResolutionTiming` when `config/renderer` selects deko3d
  (`EnsureInterpolationPacing`): no hidden part, down when the pair passes 92% (30.7 ms, 2.7 ms before
  the governor drops in-between frames), up when the pair predicted at the next level fits 82%
  (27.3 ms; from 2.25 a step frame of at most 11.9 ms, from 2.5 about 12.0 at 2.5). The cost model
  keeps its 0.35 fixed part: against the measured 0-0.3 it predicts one step up at most ~7% low,
  inside the 82 → 92% band. GL keeps the old calibration. No change at 30 FPS (the pair is one frame
  in 66.7 ms: always 3.00).
- **Expected** (replay of log16's windows, not measured on the console): title and Temple of Time
  at 2.5 (2.75 when the step frame at 2.25 is under ~10.4 ms, 3.00 under ~8.5), room 8 and the other
  heavy stretches (13-21 ms at 2.25) at 2.25 as before; whole session 2.31-2.33 mean instead of 2.25;
  about 40 scale changes in 11 minutes (most in the title's changing shots); pairs over budget (an
  in-between frame the governor drops) 29-40 more step frames than at the fixed 2.25, of 17839.
- **Switching 30 → 60 (L3+R3 > Video > FPS):** the controller used to start over at 3.00 on every
  switch, as at a session start, and step down from there. In room 8 (25.8 ms a frame at 3.00) that
  descent took 3 downs and dropped 16 and 23 in-between frames, with 12 and 6 late steps (windows 32250
  and 34800, `drs_downs=3`). Now `RatePacingResolutionMemory` (`oot3d_native_rate_pacing.h`) keeps the
  scale 60 FPS used when the session left it, and a switch to 60 begins there
  (`DynamicResolutionController::Configure` start scale, rounded down to a level). If the session never
  ran at 60, the switch begins at the floor. From there the controller climbs as usual when there is
  room. A switch to 30 and the session's first start (at either rate) still begin at the top.
- **Log:** `drs_pair_ms` in `perf.txt` no longer includes the 3 ms on deko3d: about twice
  `gpu_ms_step` (log16: twice plus 3). The stderr start line (not in the console's log files)
  `TRIAEVUM_DYNAMIC_RESOLUTION ... timing=deko3d down=0.92 up=0.82 hidden_ms=0.0`.
- Tests: `oot3d_native_dynamic_resolution_tests`: `TestLog16GlCalibrationStaysAtFloor` (the bug,
  replayed), `TestLog16Deko3dReplay` (every 60 FPS window of log16, `oot3d_native_dynamic_resolution_log16.inc`,
  at its step frames with jitter and its `busy_max`, real fixed share 0 and 0.3: title and Temple
  of Time ≥ 2.45 mean, room 8 at 2.25, at most 50 more over-budget steps, at most 6 bounces),
  `TestDeko3dSteadyAreasHoldOneLevel` (steady areas 8-17 ms, fixed share 0-0.5, ±4-8% jitter and
  spikes: at most one change after 20 s, no bounce, the level held fits);
  `oot3d_native_cadence_governor_tests` `TestLiveRateSwitchKeepsSixtyScale` (room 8 standing at
  15 ms, 60 → 30 → 60: back at 2.25 at once with no pair over budget, where the old start at 3.00
  gave at least 10; an area left at 2.5 comes back at 2.5 and still climbs to 3.00 when light; a
  session started at 30 enters 60 at the floor; start scales round down). Three guards "log16
  (test.8)". No shader change, no `deko3d.pack` rebuild.
- **Console check (1 minute, 60 FPS, Per-pixel):** title screen 20 s,
  the Temple of Time standing 20 s, Forest Temple room 8 20 s. `perf.txt`: Temple of Time windows
  `drs_scale` 2.5 (2.75 at times) with `dkperf top_w=600` (660), `level=full`, `interp_dropped` 0-2;
  title the same in its light shots (its heavier shots, 13-18 ms at 2.25 in log16, stay at 2.25);
  room 8 `drs_scale=2.25`, `interp_dropped`/`late_steps` no higher than log16's room 8 windows.
  Then, still in room 8, switch to 30, wait 10 s and switch back to 60: the window with the switch
  back shows `drs_downs=0` (log16: 3), `drs_scale=2.25`, and few `interp_dropped` (log16: 16 and 23).

### Resolution at 60 FPS: Dynamic or Full, `config/drs_60` (11/07)
- **Why:** to compare the GPU clock options (Standard 307 MHz, High 460.8 MHz) at the full
  resolution at 60 FPS, where dynamic resolution would otherwise hide the difference by stepping down.
- **Option:** L3+R3 > Video > "Resolution at 60 FPS", next to FPS. Dynamic (default) is the
  controller above. Full: at 60 FPS the controller is configured with `MinScale == MaxScale`
  (`ApplyDynamicResolutionSixtyMode`, `oot3d_native_dynamic_resolution.h`, called by
  `ConfigureRatePacing`), so it holds the boot's full scale (handheld 3.0, docked the docked setting)
  and never steps down. 30 FPS is unchanged. The cadence governor still drops in-between frames
  whose pair does not fit; `new_fps` in `perf.txt` (and the overlay) then shows the real rate.
- **Full, in-between frames one step lower (11/12, logs37):** at the Standard GPU clock (307 MHz,
  handheld, Full, Per-pixel), the Temple of Time cutscene that faces Link cost 16.1-17.0 ms a frame
  with or without the body shadow (`est_full_ms` 15.9-18.4, `level=dropped` in most windows): the pair
  sat on the 33.3 ms budget and the governor alternated draw and drop, so the real rate jumped between
  30 and 60. deko3d has no namespace scales (`SetPicaNamespaceResolutionScale` is GL's), so its
  reduced in-between frame (`InterpolatedSampleLevel::Reduced`) is now one dynamic-resolution step
  for that frame alone: `EnsureInterpolationPacing` picks the scale (`DynamicStepReducedScale`,
  `oot3d_native_interpolation_pacing.h`), and the in-between path sets `PicaGlDynamicScale::gState.Requested`
  to it with a new `FrameSerial`; the top-screen target moves to it at the frame's first draw
  (`ApplyDynamicScale`, which clears the colour) and back with the next step frame, or with a full
  in-between frame before it (`reducedStepScale`). The same namespace's targets are used, so no
  target only some frames draw (`SampleSuitsReducedReplay`'s concern) is involved. Default without
  `config/interp_scale`: where the scene is held at the full scale at 60 FPS (Full, or no
  `config/dynamic_resolution`), the scale 0.25 below the full one (handheld 2.75, docked 2.25): about
  84% of the pixels, an in-between frame of about 14 ms there, a pair of about 30.5 ms. Dynamic keeps
  none (its controller steps the whole scene down). `config/interp_scale` with a number sets the
  scale; `0` or `off` turns the level off. `TRIAEVUM_INTERP_PACING ... reduced_route=dynamic_step` at
  start; `perf.txt` `interp_scale=`, `interp_reduced=`, `gpu_ms_reduced=`, and `drs_scale_avg` below
  3 when in-between frames were drawn lower. Test: `oot3d_native_interpolation_pacing_tests`
  (`TestDynamicStepReducedScale`; the governor's choice of the reduced level is
  `TestHeavyLoadReducesWhenTheReducedFrameFits`). **Console check:** the same cutscene, Full,
  Standard clock: `interp_reduced` instead of `interp_dropped` in its windows, `new_fps` near 60; look
  for flicker between sharper and softer frames on Link and the floor.
- **Persistence and live switch:** `config/drs_60` = `full` (absent = Dynamic), written by the panel
  through `VideoSettings` like `fps60`; read at start (`TRIAEVUM_DRS_60` on the PC). The panel
  publishes `LiveDynamicResolutionSixty()`; `EnsureInterpolationPacing` sees the new revision at the
  next frame and reconfigures the pacing as a rate change does. A 30 → 60 switch under Full starts
  at the full scale (the remembered 60 FPS scale only applies under Dynamic), and a held full scale
  is not remembered (`RatePacingResolutionMemory::Leave` skips a controller with no levels).
- **Logs:** start-up `TRIAEVUM_DRS_60 mode=`, and `drs_60=`/`held_full=` on the
  `TRIAEVUM_DYNAMIC_RESOLUTION` line, `drs_60=` on `TRIAEVUM_FRAME_RATE`; every `perf.txt` window
  has `drs_mode=full|dynamic` after `drs_min` (under Full at 60, `drs_min` equals `drs_scale`).
- Tests: `oot3d_native_dynamic_resolution_tests` `TestFullAtSixty` (3.0 and 4.5 held under a pair
  1.5x the budget, shedding or not, no change; Dynamic goes to its floor; 30 untouched; the parser);
  `oot3d_native_cadence_governor_tests` `TestLiveRateSwitchFullStartsAtFull` (heavy room 8 at 60:
  3.0, no downs, the cadence governor sheds; 60 → 30 → 60 and Dynamic → Full switches start at 3.0;
  back to Dynamic resumes at the remembered scale); `oot3d_video_settings_tests` (`drs_60` round trip).
- **Console check (1 minute):** 60 FPS, Resolution at 60 FPS = Full, GPU clock Standard: stand in
  the Temple of Time 20 s; switch GPU clock to High, 20 s more. `perf.txt`: `drs_scale=3`
  `drs_min=3` `drs_mode=full` in every window at 60; compare `new_fps` between the Standard and High
  windows. Switch FPS to 30 and back to 60: the window after shows `drs_scale=3`.

### fps60 cadence: regularity before average, `config/fps60_mode` (2026-10-17)
- **Diagnosis** (`switch-logs/integ2b`, CPU 1785, 4.5 min at 60, 52 FPS average): in the
  heavy stretches (host_frames 9450–14250) the game thread spends 27–31 ms of each 33.3 ms step pair
  (`game_cpu` 80–95%) and the GPU ~16.5 ms per replay (`est_step`≈`est_full`≈16.5: pair 33.0–33.2 of 33.3).
  Frame by frame, window 12150 (fps 54.6, 2.75 s) had 165 refreshes in 150 host frames:
  ~15 host frames with **two refreshes** (the game was late: the step goes out with no intermediate frame) and,
  in the others, step + dropped intermediate (81 steps, 67 drops, 1 intermediate). That is, ~30
  new images/s with the "fps" counting the repeats, and ~5 steps per second holding the image 3
  refreshes instead of 2. In window 10650 (fps 45, 3.33 s): 200 refreshes in 150 frames → 50 frames
  of 2 refreshes (step alone) + 50 pairs (26 with intermediate, 24 dropped): images of 1 and 2
  refreshes mixed several times per second. Mechanism (reproduced in the simulator): a delay puts
  two refreshes in one host frame — a whole step (~23 ms) at once — which delays the next one;
  the loop falls into an irregular rhythm of 1- and 2-refresh frames and stays there; at the same time the per-frame
  governor alternates draw/drop with the GPU pair at the limit (33.2 > 97% of 33.3).
- **New policy** (`oot3d_native_cadence_governor.h`, default `adaptive`):
  1. at 60, one refresh per host frame: a late frame carries **one refresh of debt** instead of
     running two (the image stays one refresh behind; a second debt is discarded; stalls of 2.5+
     refreshes — loading — recover as before); the intermediate is drawn (full/reduced),
     never dropped here and there;
  2. 3 presentations of 2+ refreshes among the last 60 images → **locks at 30**: the game runs both
     refreshes of the step in one host frame (the intermediate frame and its cost on the game
     thread disappear), the pacer waits 2 periods and a late step re-anchors the clock (hold 3,2,2… and not 3,1);
  3. stays at 30 for at least 2 s (doubles up to 16 s if 60 fails again within 10 s) and only returns with
     proven headroom: game thread pair p90 ≤ 90% of 33.3 ms, estimated GPU/render pair ≤ 90% and
     no late step in the last 2 s.
- **A/B** (`config/fps60_mode`, desktop `TRIAEVUM_FPS60_MODE`): `legacy` (default, see below), `adaptive`, `strict60` (every
  intermediate drawn, old loop; = `interp_pacing=0`, which without the new file becomes `strict60`),
  `legacy` (exactly the previous behavior). Options after the mode: `adaptive misses=3 window=60
  hold=2 max_hold=16 relapse=10 game=0.9 gpu=0.9`.
- **perf.txt**, new `cadence:` block (at the end of the line before `gl_textures_live`, without touching the
  existing fields): `fps60_mode lock present_1/2/3/4p` (presentations N refreshes after the previous one;
  since 06/11 `fps60_mode` is the mode in effect, legacy at 30, followed by `rate_hz`)
  `hold_1/2/3/4p` (refreshes each new image stayed on screen) `repeats cadence_switches` (hold
  changes between consecutive images) `late_steps superseded_frames` (steps never shown) `lock_changes
  lock30_ms hold_s game_pair_ms game_pair_p90_ms`. `perf_report.py` summarizes the cadence and shows
  step/interp/drop, hold and lock per window in `--windows`.
- **Host simulation** (`oot3d_native_cadence_sim.h`; `oot3d_native_cadence_governor_tests --report`):
  console pipeline (game → render thread → GPU → pacer → swap on vblank) with the production
  governors and perf.txt costs. Blocking swap (as the console measures) / with a 1-frame queue:
  | scenario | legacy: hold 1/2/3, switches/s, judder | adaptive: hold 1/2/3, switches/s, judder |
  |---|---|---|
  | heavy (game 21±3 ms, GPU 16.5) | 332/1624/6, 11.2/s, 8.6 ms | 1/1799/0, 0.03/s, 0.7 ms (locked 30) |
  | v. heavy (24 ms, GPU 17) | 75/1661/66, 4.6/s, 4.9 ms | 0/1799/0, 0/s, 0.6 ms |
  | normal (18 ms, GPU 14) | 3408/95/0, 3.2/s, 2.9 ms | 3584/7/0, 0.23/s, 0.7 ms (60) |
  | 220 s session (like integ2b) | 5.2 switches/s, judder 4.1 ms, 95 holds of 3 | 0.22/s, 0.9 ms, 0 holds of 3 |
  | session, queued swap | 0.36/s, deviation 5.7 ms | 0.07/s, deviation 3.4 ms |
  (judder = RMS of shown interval − content interval between consecutive images; game at 60
  refreshes/s in all). The average drops little or not at all; what disappears are the cadence switches.
- Tests: `oot3d_native_cadence_governor_tests` (parser, refresh plans, hold histogram,
  lock/return/relapse, game pair estimate, per-frame governor without dropping, simulation; clean
  under ASan/UBSan) and `triaevum_presentation_clock_tests` (`AdvancePlanned`, borrowing outside the saved
  state, 2-period pacer with re-anchoring).
- What to watch on console: `cadence_switches` and `hold_3` per window (should drop to ~0 in the heavy
  stretches), `lock`/`lock30_ms`, `game_pair_p90_ms` (near 30 = the game is the limit; below 28 with
  `lock=30` = the GPU is the limit) and `guest_fps` ~60 (game speed).

- **Console result (integ4, CPU 1785) and fix**: the 1st `adaptive` stayed locked at 30 83.7%
  of the time (18 switches), FPS 53.7 → 38.5, and even locked it wasn't regular (hold 1/2/3 =
  28/63/8.7%, 983 late steps). Logic didn't get worse (12.25 vs 11.9 ms/step); the game pair
  (30.6 ms) stayed above the return threshold (30) and never unlocked, and the 30 loop (two refreshes per
  host frame) serialized the game thread and the GPU. Simulating with the integ4 numbers, locked 30
  with the 60 loop is also no more regular than legacy, and the debt at 60 (`PlanSixtyRefreshes`)
  delayed the game (52 of 60 refreshes/s). Now: **default `legacy`**; `adaptive` no longer uses the 30
  loop nor the debt (the scheduler plans like legacy in every mode), doesn't drop intermediates one by one and
  only locks at 30 under real overload (average game pair or GPU pair > 1.15 × 33.3 ms, option `lock=`);
  returns with average pair ≤ 92%. In practice, today `adaptive` ≈ `strict60`. The `cadence:` counters stay.
  "Textures jump and come back" defect: not reproduced; candidates were the 18 lock switches and the host
  frames with two refreshes or with zero (repeat) from the 30 loop, which no longer exist.

- **Transition recovery (12/04, 0.2.10 report; latent adaptive bug, not yet identified in tester logs):**
  the 0.2.9 → 0.2.10 delta does not change cadence or interpolation pacing. A scene entry opens
  `InterpolationPacingGovernor::NoteEntry`, but deliberately retains the measured step/Full ratios;
  only a presentation-rate/split-rate reconfiguration resets budgets and learned costs. Under
  `adaptive`, a transition can teach a high Full/Step ratio and lock the cadence. The render consumer
  then skipped `Decide` and all full in-between draws: neither ratio age nor probes advanced. A light
  steady step of 14 ms with a retained 1.3 ratio predicts a 32.2 ms pair forever, over adaptive's
  30 ms return limit, even if the actual steady pair is 14 + 14 = 28 ms. The separate legacy entry/stale
  probes cannot run inside that skip branch. Additional rendering/entry cost can expose this old bug;
  without the reporter's logs it is not established as their release-specific cause.
  - `DecideRatePacingInBetween` now keeps the cadence locked while `DecideCadenceLocked` re-measures
    one actual full in-between replay. The hold, calm period and game-thread budget must already fit,
    entry work must be finished, and two equal-cost step replays must fit both the cadence GPU margin
    and interpolation return budget. A successful measured pair permits the existing unlock; a failed
    pair leaves 30 intact and backs off from 2 to 4 to at most 8 seconds with default settings. Only
    one probe awaits GPU feedback at a time. Known entry-work status continues to update during a
    lock even after the 300-decision entry window expires. At interpolated split 60 with `lock30=off`,
    a probe draws both interpolated halves so the cost includes player 2; split's normal steady30
    direct path is unchanged. No allocations or extra scene matching are added to held frames.
  - **Modes:** default/selected `legacy` never enters the cadence lock and keeps its existing
    full/reduced/drop recovery; `strict60` never locks. `Enhanced60` is a separate 60 Hz simulation,
    not the Switch menu's interpolated60 and not this in-between consumer. Explicit30 and split's
    `lock30=on` remain Original30 with legacy cadence; no user FPS setting is changed. Pause-held
    frames bypass both decision paths, do not probe, and do not age the pacing entry/ratio clock.
  - **Legitimate30 counterexamples:** a sustained game pair above 92% of 33.3 ms, a step whose
    equal-cost pair exceeds the 90% GPU return limit, or an actually expensive full replay (14 ms
    step + 24 ms full = 38 ms) must not be forced to60. The last case gets bounded failed probes,
    not continuous interpolation; once it genuinely becomes 14 + 14 ms it can recover without a toggle.
  - **Deterministic coverage:** `oot3d_native_cadence_governor_tests` drives the shared render-consumer
    branch through transition → lock → pause → pending entry work beyond its window → light steady
    workload, with full GPU feedback two pairs late; exactly one locked probe restores sustainable60.
    Sustained game/GPU overload never probes, an expensive full replay stays30 with bounded backed-off
    probes, and later real headroom still recovers. Existing `triaevum_presentation_clock_tests` covers
    selected30, split join/leave restoring the player's unchanged choice, and Enhanced60;
    `oot3d_top_screen_menu_cadence_tests` covers pause source routing. The source guard ties the tested
    decision to the real window consumer and the post-window pending-work signal.
  - **Tester evidence needed:** retain the complete `logs/perf.txt`, `oot3d_native_game.log`, `hitches.txt` and
    `spikes.txt` (when enabled) from before the transition through at least 20 seconds of a light
    stationary view, without toggling FPS. Record CPU/GPU clocks and the unchanged FPS, grass,
    resolution/`drs_60`, interpolation settings and `config/fps60_mode` text. In perf windows compare
    `cadence: fps60_mode`, `rate_hz`, `split_lock30`, `lock`, `lock_changes`, `lock30_ms`, `hold_s`,
    `late_steps`, `game_pair_ms`, `game_pair_p90_ms`; `fps` versus `new_fps`, `guest_fps`,
    `step_frames`, `interp_frames`, `interp_reduced`, `interp_dropped`, `menu_held`; `est_step_ms`,
    `est_full_ms`, `pair_budget_ms`, `decision_budget_ms`, `gpu_timer`, `gpu_ms_step/full`,
    `rt_ms_step/full`, `rt_wait_ms_step/full`, `probes`, `failed_probes`, `probe_interval`,
    `entries`, `entry_work_frames`, `held_frames` and `held_ms`, together with the logged scene/room.
    `fps60_mode=legacy` or `rate_hz=30 split_lock30=1` rules out this adaptive deadlock; real busy
    costs or recurring late steps justify continued30. The old logs42 and compressed video cadence
    cannot identify this tester's current governor state. Manual console check (not run here): keep
    the reporter's settings, traverse their level transition, then hold a demonstrably light view
    for 20 seconds; verify new pictures and the measured estimates recover, and verify selected30,
    pause, and steady30 split still hold their intended cadence.
  - **Console observations (12/04, `0.2.11-int.1`):** the installed NRO hash matched the
    test build. The original setup was Fine, legacy60, 3.00 resolution, `drs_60=full`,
    and stock 1020/307/1331 MHz CPU/GPU/memory, not the reporter's overclocked setup.
    Captured Hyrule Field windows retained `lock=60` while dropping/repeating pictures:
    one window presented at 60.25 Hz but had `new_fps=30.12`. Other windows measured
    about 17.2 ms each for step/full GPU work and 34.8 ms game pairs, exceeding a
    33.3 ms pair budget. This is not the adaptive recovery deadlock.
    Temporarily selecting adaptive and the game's Performance mode (1224/461/1600)
    produced about 60 new pictures/s at the tested entrance, with 75 full in-between
    frames per 150-present window and no locks/probes. It did not exercise a locked
    recovery or reproduce the reporter's transition; the recovery fix's proof remains
    the deterministic consumer regression. A later movement attempt reached Game Over;
    its paused save-prompt FPS was excluded from gameplay evidence. No Save was selected.
    Restored original FPS/grass/performance files, defaults ledger and `imgui.ini`;
    verified all saves and the NRO against backups, closed the game and detached the
    virtual controller. Overclocked reporter logs and a matched old/new scene are still
    needed to identify a 0.2.10-specific slowdown.


### Lighter core 0: `config/offload_*` (2026-10-17)
Diagnosis (`switch-logs/integ5`, session 67, CPU 1785, fps60): the game thread is the bottleneck
(`game_cpu` 68/81/85% in stretches at 57–60 / 45–57 / <45 fps; render 39%, plans 20%). Outside the
guest it spent per host frame `pica_submit` 1.62 ms (which **includes** the guest resumed inside
the drain: `guest_in_pica` ≈ 0.6 ms/frame in the session), `visual_present` 0.91, `dsp_mix` 0.50,
`pica_plan` 0.28 (inside `pica_submit`) and `frame_start` 0.25.

Where the time went: a PICA plan is **15.7 KiB** (`sizeof(Oot3dPicaVulkanDrawPlan)`: fragment shader
and uber uniforms with the fog LUT, 6 KiB each) and a draw packet 11 KiB. With the deferred plan,
each draw's *placeholder* was still constructed zeroed twice (the loop's `plan` variable and the
return of `MakeDeferredPlan`), copied by assignment and moved three times (`Capture` →
`Append` → `push_back`); closing the frame (`FinishFrames`, in `visual_present`) moved each plan once
more. Moving a `std::array` is copying it: ~6 copies of 15.7 KiB per draw on the game thread. The
packet was assembled in the frontend and copied again into the queue (2 × 11 KiB per draw, inside the guest).

What changed (each part can be disabled, `0` in the file restores the old path; no file = on
on Switch; desktop: `TRIAEVUM_OFFLOAD=1` or `TRIAEVUM_OFFLOAD_<PART>=0/1`, off by default):
- **`config/offload_plan`**: the placeholder is written in place where the accumulator stores it
  (`CaptureInPlace` + `FillDeferredPlan`): one construction per draw, no copy. `FinishFrames`
  hands the whole pending vector to the frame when a single game frame closes (the common case) instead
  of moving plan by plan; with several frames (host late) it follows the old path. Same frames,
  same order, same resolved plans.
- **`config/offload_capture`** (inside the guest, in GX commands): the packet is built directly in the
  queue submission from the frontend state (`SubmitDrawPacketSource`, one 11 KiB copy
  less); texture hashes in a single pass (FNV-1a is sequential: the base mip hash is the state after
  its bytes, and without transformation the source hash is the content's — it used to be up to 3 passes); geometry
  hash only when a savestate asks (`CaptureState` computes it; the savestate is the same document);
  min/max index range remembered with the cached index bytes (same bytes, same range).
- **`config/offload_perf`**: the `perf.txt` line is assembled in memory and written by a service
  thread (`AsyncLineWriter`, priority 0x3B, cores 1|2): opening/writing to SD leaves the game
  thread. Queue of 32 lines; when full, drops (never waits) and counts in `perf_dropped`.
- **`config/offload_actors`**: the actor scan for the grass colliders
  (`CollectNativeActorInteractions`, up to 255 actors per category read from guest memory + one
  `unordered_set` per frame) is only done when the backend can use it: GL never reads the grass bridge
  (only Vulkan/NRI). On Switch the image doesn't change.
- **`config/offload_split`** (12/01): split screen's player 2 (its game thread on core 1): its
  plans and texture decode on a worker of their own on core 2, and the audio threads on core 2
  while it plays ("Player 2's core 1 freed" under Split-screen probe).
- No key: the DSP sample vector of each refresh is reused (no `malloc` per refresh).

What did **not** leave core 0, and why:
- `dsp_mix`: each DSP frame reads the configuration the guest wrote in response to the previous
  frame and writes status, aux buffers and `final_samples` to guest memory before the signal; the
  guest stays stopped waiting for that signal. Nothing to overlap without speculating (or changing the
  observable order); resampling/stretch is already on the audio thread. Only the buffer was reused.
- State decoding and vertex/index/texture copies: must be done at the moment of
  submission (the guest rewrites the memory right after); the per-write-generation cache already avoids
  repeated copies.
- Input (SDL polling): would change which frame the game sees the button in.

`perf.txt`, new `offload:` block (before `mesa:`, without touching existing fields):
`offload_capture/plan/perf/actors` (modes), `pica_capture_ms` (game thread time inside
draw submissions: part of `guest`), `pica_capture_draws`, `capture_copy_kb`, `capture_hash_kb`,
`index_range_reuses` (per host frame), `pica_submit_host_ms` (`pica_submit` without the guest
resumed inside it), `perf_line_ms` (cost of the previous line on the game thread),
`perf_writer_ms`/`perf_dropped` (service thread). Nothing new waits on a lock: the perf queue only
holds the mutex to push/pop. `perf_report.py` summarizes the block.

Equivalence proof (`oot3d_native_offload_tests`, also clean under ASan/UBSan and TSan): old ×
lean capture (+ packet from source) on thousands of random draws over synthetic memory with
guest writes (with and without write generations, rewrites with the same value, with payload
transformation): submissions, snapshots, hashes, index ranges and the savestate (`CaptureState`, also
after restoring) identical; frontend copying × building from source on random command
lists (with composition spans and light binding): identical packets; accumulator moving ×
handing over the vector with draws, fills, transfers, raw copies, superseded frames, draws of the next
frame and continuation screens: identical frames and pending items; placeholders moved × in place,
with the plan worker on and dependency flushes: identical frames before and after
resolving; perf writer: all lines, in order. Run on the Ryzen (g++ 15.2, -O2, ASan/UBSan,
TSan): offload, deferred plan (unit and soak), visual frame (soak and equivalence, also
`--threads`), vulkan plan, submission, frontend, command stream (including the stress) and shutdown
pass. The deferred plan soak in worker mode measures heap traffic/live batches and failed once with the
machine loaded by another build; alone it passed 4/4 with `TRIAEVUM_SOAK_MOVE_FREE=1` and 4/4 with `=0`
(old path), base and ASan. The 8 changed TUs compile with the Switch flags (devkitA64 16.1).

Estimated gain on the game thread. `oot3d_native_offload_tests --bench` (Ryzen 5 5600G, -O2, 200
draws per frame, median of 3): old path 2.08 µs/draw in the placeholder (of which 0.68 µs in the
stretch `pica_plan` measures) + 0.78 µs/draw in `FinishFrames` = 2.86 µs/draw; new path
1.20 + 0.006 = 1.21 µs/draw. Scaling by the `pica_plan` measured on console (0.28 ms/frame ↔ 0.68
µs/draw): before ~0.86 ms in `pica_submit` (fits in the ~1.0 ms of `pica_submit` without guest) + ~0.32 ms in
`visual_present`; after ~0.49 ms. **Estimated gain ≈ 0.7 ms per host frame** (~4% of the
16.7 ms budget), plus the capture (one fewer 11 KiB copy per draw and ~75% fewer hashed bytes in the
tests; the real console cost shows up in `pica_capture_ms`, which wasn't measured) and the
perf.txt write (one SD open+write every 150 frames, which could stall the game thread: see the
freeze analyzed in the watchdog). The `bench capture` is not usable as an estimate: synthetic memory
with random addresses fills the geometry cache (4096 entries) and the cost is dominated by
LRU eviction via linear scan (`std::min_element`), which already existed and doesn't change here.

A/B on console: create `config/offload_plan`, `config/offload_capture`, `config/offload_perf` or
`config/offload_actors` with `0` (one at a time) and compare `pica_submit`, `pica_plan`,
`visual_present`, `pica_submit_host_ms`, `pica_capture_ms` and `game_cpu` in the same scene and clock.
With `offload_perf` on, the perf.txt line is written whole at once (no longer cut off in the
middle); to find where the game thread stopped, use the watchdog's `logs/hang.txt`.

### Game-thread host work outside the guest (2026-11-06)
Logs `logs15`/`logs15sc` (test.6, CPU 1020, Forest Temple room 8): in each `perf.txt` window, the
`ms/frame:` fields nest as follows. `frame_start` = `host_frame_start` + `input` + `renderer_frame_start`
(`oot3d_native_a32_window_frame.cpp`, RunFrame). `pica_submit` (RunGuestRefresh) contains `pica_plan`
(placeholders, `FillDeferredPlan`) and `guest_in_pica`: the guest resumed after each completion
signal. That time is also counted in `guest`, so `pica_submit_host_ms` = `pica_submit` − `guest_in_pica`.
`pica_capture_ms` (the GX command's packet build, decode and snapshots) is inside `guest`. In room 8
with the second core on, the game thread's work outside the guest is about 0.9 ms
(`pica_submit_host_ms`, of which 0.56 is `pica_plan`) + 0.83 ms (`frame_start`, of which 0.66 is
`input`) + 0.48 ms (`visual_present`), plus 2.44 ms of capture inside `guest` (24.7 µs per draw).

- **Second core: no lock handoff at each render submission**
  (`oot3d_native_render_command_stream.cpp`, Enqueue). Every `renderStream.Submit` from the frame loop
  released and retook the kernel lock. With the second core waiting, Horizon's unlock hands the lock
  to the waiting thread, so the game thread then waited for that core's whole SVC or DSP frame. This
  happened in `visual_present` (two submits), in each drain pass's `PublishNativeSceneView`, and in
  the two submits at the start of RunFrame. The lock is now released only when the submit actually
  waits for a frame slot. Test: `oot3d_native_render_command_stream_tests` (TestKernelLockKeptUnlessWaiting).
  A probe thread never gets the lock across 20000 submits with free slots, and does get it while a
  submit waits for a slot. The old code fails the test.
- **Geometry snapshot cache: O(1) LRU eviction** (`oot3d_native_pica_submission.cpp`). A miss
  with the cache full (4096 entries) scanned every entry to find the oldest one (`std::min_element`
  on an `unordered_map`). The cache now keeps an intrusive list in its own nodes and evicts the same
  entry (the smallest `last_used_sequence`). The list is rebuilt after a savestate restore. Host -O2
  bench, miss-heavy: 53.7 → 5.2 µs per draw, about 85 µs per eviction removed. Test:
  `oot3d_native_offload_tests` (TestGeometryLru: across a draw, the evicted keys are exactly the oldest
  of those the draw did not touch, also after a savestate round trip). New `offload:` fields:
  `geometry_misses`, `geometry_evictions` per host frame.
- **Procedural and fog tables shared copy-on-write** (`oot3d_native_pica_frontend.h`). Every draw
  packet copied the 3.5 KiB procedural texture tables and the 0.5 KiB fog table, 4 of its ~10.6 KiB.
  They are now `Oot3dPicaSharedArray` objects, like the shader programs: draws share one copy until
  the game writes a table, and a write never reaches a packet already submitted. Test:
  `oot3d_native_pica_frontend_tests` (draws share the tables; a later write leaves the earlier
  snapshot intact). Host steady-state bench (`oot3d_native_offload_tests --bench-steady`, the same
  100 draws every frame): building the packet is 32% of the capture.
- **`perf.txt` `untimed:` block**: game-thread time outside every phase, ms per host frame:
  `frame_head` (RunFrame before `host_frame_start`), `refresh_prep` (per refresh: input sampling and
  service update), `ui_submit` (HUD/touch UI build and submit), `kernel_reacquire` (taking the kernel
  lock back after the frame start and the presentation hand-off, which is a wait for the second core),
  and `input_poll` (PollNativeA32Input alone, inside `input`). In logs15, `total_ms` exceeds the sum of
  the phases by 0.7 ms (second core on) and 1.1 ms (second core off) per frame; this block names where
  that time goes.

Estimates for the console (not measured; scale factor ×5–10 from host to A57 at 1020 MHz,
calibrated on `pica_plan` and `pica_capture_ms`): no lock handoff, 0.2–0.5 ms per step with the second
core on, in `visual_present`, `pica_submit_host_ms` and `total_ms`; shared tables, ~0.3 ms per step
in `pica_capture_ms`/`guest`; the LRU change saves ~0.4 ms per eviction, which shows up only where
`geometry_evictions` is non-zero (room changes, effects at new addresses).

### ui_submit and frame_head split, `config/kernel_ui_lock` (08/11)
From test.10 to test.11, `untimed:` `frame_head` / `ui_submit` grew 0.2–0.75 ms per host frame
(Kokiri 0.48/0.55 → 0.76/0.90). What the logs show (`logs19`, `logs19b`, `logs18a`):
- `ui_submit` grew where the HUD is drawn, also in calm 60 FPS windows: Temple of Time
  0.5 → 0.8–1.1 ms, Hyrule Field 0.5 → 0.6–0.75. Without the HUD (title, room changes) it stays at
  0.04–0.07 in both builds. The second start (HUD pack decoded ahead) shows the same values, so it is
  not the HUD pack's provisional polling. The HUD code itself only lost work in test.11.
- `frame_head` and `input` grew only in game-bound windows (Kokiri at 42 FPS: 0.48 → 0.76 and
  0.27 → 0.44), where `render_idle_ms` also rose (8–12 → 12–14): the render thread waits more, so
  more submissions wake it. Calm windows are unchanged.
- The UI submission reads guest memory with the kernel lock released (`HostWaitRelease`), so each of
  its reads is one lock acquisition. On Horizon an unlock with the second core waiting hands it
  the lock, and the next read waits for that core's whole SVC or DSP frame.

The logs cannot split the two fields further, so `perf.txt` now does (`untimed:` block, ms or
counts per host frame):
- `head_policy` (PrepareNextWindowDemoFrame, a frame-rate change), `head_area` (the pacer's
  presentation submit, the area read, the pack's `NoteScene`), `head_cadence` (cadence report,
  refresh plan), `head_ui` (`ApplyTopScreenConfigSnapshot` .. `UpdateScenePresentation`);
- `ui_ahead` (HUD textures asked for ahead), `ui_build` (the presentation build: guest memory reads),
  `ui_prepare` (`PrepareTextures`: keys, provider resolves), `ui_queue` (the render-stream submit);
- `ui_lock_takes` / `ui_lock_waits` / `ui_lock_wait`: game-thread kernel-lock acquisitions inside
  `ui_submit`, those that found the lock taken, and their wait; `start_lock_*` the same for the
  frame start's released region (host frame start, input). The game thread's acquisitions now
  `try_lock` first and time only a failed one (`Kernel::Core0Lock*`);
- `sync:` `render_wakes`: submissions that woke the idle render thread.

**`config/kernel_ui_lock`** (absent = on, `0` = the previous path; desktop
`TRIAEVUM_KERNEL_UI_LOCK`; logged in the `kernel_fast:` start line and as `ui_lock=` in each
window): the UI submission keeps the kernel lock the frame loop holds, and the release starts at the
presentation hand-off. The second core then waits at most the submission instead of the game thread
waiting at every read. Guest-visible behaviour is unchanged: the reads were each atomic before and
now read one consistent state; the second core's SVCs only move later within the frame, which the
release never ordered. Test: `oot3d_native_a32_second_core_tests` (TestUiLockHandOff: 600 reads
against a core that keeps taking the lock for 20 µs units; released, one acquisition per read,
4.3 of them waited, 2.38 ms per submission on the host; kept, no acquisition, 3.3 µs, same values).
The host's 80 % lock duty is a worst case; the console's share is what `ui_lock_wait` shows with
the switch off.

Expected on the console [not measured]: `ui_submit` loses the `ui_lock_wait` it shows with the
switch off. Up to the 0.25–0.5 ms per host frame it grew by where the second core waits for the lock
(Temple of Time, Kokiri); nothing where `ui_lock_waits` is 0.

**A/B (one minute, Kokiri Forest, walking in the grass):** run 30 s as is, then create
`config/kernel_ui_lock` containing `0`, restart, run 30 s on the same path. Compare `ui_submit`,
`ui_lock_wait`, `ui_lock_waits`, `ui_build`, `game_pair_ms` and `fps` (`perf_report.py` prints the
split under "outside the phases"). If `frame_head` stays high, `head_*` names the part and
`render_wakes` shows whether wake-ups follow it; `start_lock_wait` shows whether the frame start's
reads (input) wait for the second core as well.

### Kernel-lock retake: the DSP mix without the lock, `config/kernel_retake` (08/11)
Perf19 item 6: in test.11 the game thread spends 0.8–1.6 ms per step retaking the kernel lock, and
core 1 waits 1.5–7 ms per host frame for it.

**Where the game thread drops and retakes the lock** (second core on):
- `Run()` releases it around each guest dispatch and retakes it at each exit (SVC, block limit,
  fallback). This is `guest_kernel:` `lock=`. In Kokiri (`logs19/perf.txt:1041`), thread 0 spends
  1.10 ms per host frame there (1.58 ms per step) over 13.5 SVCs. Threads 4 and 7 make 19.8 and 9.6
  SVCs but spend only 0.008 and 0.013 ms.
- The frame loop's released regions (`HostWaitRelease`: host frame start and input, presentation
  hand-off) show `kernel_reacquire` 0.0013 ms per host frame, so nothing waits there. The UI
  submission keeps the lock since `kernel_ui_lock`, and a render-stream submit releases it only
  when it waits for a slot.
- Out-of-line guest memory paths inside guest code each take the lock. Their waits fall inside
  `guest`; there was no field for them until `core0_lock_wait_ms` below.

**Why core 1 needs it:**
- the SVC exits of the sound thread (thread 6): 45 per host frame, 0.23 ms;
- its scheduling;
- the DSP frames: 4.8 per host frame, 1.36 ms (`dsp_core1_ms`). Each frame mixes, signals the
  interrupt, updates the statistics and submits to the host audio stream, all with the lock held.
  The submit wakes the audio worker (0x2B, on core 1, above core 1's 0x2D), which then ran while
  the guest-core thread still held the lock.

Core 1 itself waits for the game thread's long holds (GSP IPC: 8.5 calls × 595 µs per host frame).

**The pattern:**
1. Core 1 queues for the lock during a GSP SVC.
2. When the game thread re-enters guest code, Horizon's unlock hands the lock to core 1.
3. Core 1 handles the sound thread's SVC. The sound thread is then parked, so core 1 runs the whole
   DSP frame without releasing the lock.
4. The game thread's next exit waits for the rest of that frame.

Evidence from the 200 test.11 windows: thread 0's `lock` follows `dsp_core1_ms` (correlation 0.96,
median ratio 0.72). Threads 4 and 7 stay at about 0.01 ms, because a DSP frame never starts while
either is ready or running (`AuxiliaryWorkPending`).

**`config/kernel_retake`** (absent = on, `0` = the previous path; desktop `TRIAEVUM_KERNEL_RETAKE`;
logged as `retake=` in the `kernel_fast:` start line) changes the DSP frame on the second core
(`DeliverDspAudioFrameOnSecondCore`):
1. With the lock held, it claims the frame and resolves both shared regions (`BeginFrame`, the only
   step that can fail, still before anything the guest can see). Then it signals the DSP
   interrupt.
2. The mix (`MixFrame`) and the host-audio submit then run with the lock released
   (`NativeA32Process::RunSecondCoreIdleWorkAfterEffect`). The sample reads take the lock
   themselves.
3. With the lock held again, it accounts the regions as written back (`EndFrame`) and updates the
   statistics.

`ProcessFrame` is now these three steps in a row: same bytes, samples, memory traffic and order.

The mix keeps the lock (the previous timing, with the interrupt first) when the interrupt readied
a game-thread thread (`Core0ThreadWakes`), or when a game-thread thread already waits on it
(`DspAudioInterruptHasCore0Waiter`: any wait listing it, also a wait-all the signal did not
satisfy).

While the mix runs released:
- the second core counts as inside an SVC (`gInKernel`), so a world stop (savestate, page-table
  rebuild) waits for the frame;
- the game thread does not dispatch a thread above the main thread's priority
  (`WaitOutReleasedIdleWork`, then it chooses again), because no such thread ever ran during a DSP
  frame;
- a game-thread wait SVC that lists the interrupt (0x24/0x25, `SvcWaitsOnDspAudioInterrupt`)
  starts only once the mix is over (`WaitOutReleasedIdleWorkForSvc`, in `Run` and in host-driven
  guest calls), before any of it runs;
- the game thread's other SVCs, memory paths and host work go on.

**Test.13 never released (logs21).** `dsp_released` was 0.00 in every window and `dsp_held_ms`
equalled `dsp_core1_ms`. The first rule also kept the lock when the interrupt event stayed signaled
after the signal. The game creates that event **sticky**: in `code.bin`, `svcCreateEvent` with reset
type 1 at `0x002FA2C4`, registered for the audio pipe (type 2, channel 2) at `0x002FA308`. The sound
thread's wait does not take it, and the thread clears it itself after it wakes, which is after the
mix. The host tests had modelled a one-shot event. They now use the game's: sticky, cleared by the
sound thread. On test.13's code they fail with 0 releases.

The new rule does not need the event taken. A signaled event can only be seen through a wait, and a
game-thread wait that lists it during the mix now starts after the mix. That is what it found when
the interrupt came after the mix.

**Why the guest sees the same:**
- **The interrupt's position is invisible.** Before, no kernel operation ran between the mix and
  the interrupt (the lock was held across both). A thread observes the interrupt only by being
  woken by it, or by a wait that finds it signaled.
  - The thread it wakes is the sound thread, on this same host thread, so it runs only once the mix
    is done.
  - A woken game-thread thread, or one already waiting, keeps the held path.
  - A game-thread wait that lists the interrupt starts after the mix.
  - Clearing, signaling or closing it during the mix is what happened after the frame before. The
    sound thread was already woken at the signal.
- **SVCs see the state after the whole frame.** The game thread's other SVCs during the mix see the
  kernel exactly as after the whole frame (the effect is already applied), which is what they saw
  when they waited for it. Its guest code already ran alongside the mix before.
- **The region pointers stay valid.** They are only replaced under a world stop, which waits.

As with `kernel_ui_lock`, what moves is when the game thread's SVCs run relative to the mix's
memory traffic, which nothing ordered. The DSP regions and sample buffers are touched only by the
sound thread (parked) and the mix [INFERENCE for the game's own SVC targets: no SVC of the game
writes DSP RAM or a playing sound buffer].

**`perf.txt` `second_core:`** gains, per host frame:
- `dsp_released`: frames mixed released;
- `dsp_held_ms`: the rest of `dsp_core1_ms`, the part the game thread can still wait for;
- `dsp_held_woken` / `dsp_held_waiter`: frames that kept the lock because the interrupt woke a
  game-thread thread / one waited on it. With the switch on, `dsp_core1` = `dsp_released` + both;
- `core0_gated`: game-thread waits for a released frame before a thread above the main thread's
  priority;
- `core0_svc_gated`: game-thread wait SVCs on the interrupt held until the frame was mixed;
- `core0_lock_waits` / `core0_lock_wait_ms`: every game-thread acquisition of the kernel lock that
  found it taken, and the time waited. This covers the retakes, the guest memory paths and the
  released regions; minus `guest_kernel:` `lock_ms`, it gives the memory paths' share.

**Tests:**
- `oot3d_native_audio_dsp_mix_tests`: every other frame goes through the three steps, with the
  same digests.
- `oot3d_native_a32_ctr_host_tests`: `SvcWaitsOnDspAudioInterrupt` for single and list waits, other
  handles, other SVCs and an over-long list; no waiter.
- `oot3d_native_a32_second_core_tests` (both `kernel_wake` modes):
  - `TestReleasedIdleWork` checks:
    - the work stays held after a game-thread wake or with a game-thread waiter, and the reason is
      counted;
    - a world stop waits for the released work;
    - the main thread runs during it;
    - a thread above the main thread's priority runs only after it.
  - `TestReleasedIdleWorkWaitGate` uses the game's sticky interrupt, signaled before a released
    mix:
    - a game-thread wait listing it returns only after the mix, and is counted once;
    - a wait on another event does not wait;
    - a game-thread wait-all on it and another event keeps the next frame held.
  - `TestRetakeSchedule` runs 100 DSP frames of 300 µs with the game's event (sticky, cleared by the
    sound thread) against a game thread making an SVC every ~400 blocks.
    - The sound thread sees the same frames in the same order, never a half-mixed one (same
      checksum).
    - `dsp_released` is 0 off and 1.00 per frame on; test.13's code: 0.
    - Host (WSL2, RelWithDebInfo), game-thread waits for the lock per frame: 353 → 17 µs with
      `kernel_wake` on, 417 → 66 µs with it off.
  - The suite is also run under TSan.

**Expected on the console [not measured]:**
- Thread 0's `lock` in `guest_kernel:` falls from 0.5–1.4 ms per host frame to the share left by
  core 1's short holds (SVC exits, frame claim and accounting, sample reads): host 17 of 353 µs per
  frame.
- logs21 (test.13): `core0_lock_wait_ms` was 0.68–1.29 per host frame, 1.36–1.66 ms per step, with
  `dsp_held_ms` 1.8–1.9 per step. Expect about −1.0 to −1.4 ms per step in the busy Kokiri windows.
  A little more can come off `guest` where the memory paths waited for a frame.
- Core 1's mix may now wait for the lock at its sample reads (`core1_lock_wait_ms`), behind the
  game thread's GSP SVCs. That is time on core 1, which has the slack: a frame every 4.9 ms against
  ~0.3 ms of mix.

**A/B (one minute, Kokiri Forest, the same path):**
1. Run 30 s as is.
2. Create `config/kernel_retake` containing `0`, restart, and run 30 s again.
3. Compare `guest_kernel:` `lock_ms` and thread 0's `lock=`, `second_core:` `dsp_held_ms`,
   `core0_lock_wait_ms`, `dsp_released`, `core1_lock_wait_ms`, then `guest`, `game_pair_ms` and
   `fps`.
4. With it on, `dsp_released` should equal `dsp_core1`. If it does not, `dsp_held_woken` /
   `dsp_held_waiter` say why, and those frames keep the previous timing. `core0_svc_gated` counts
   the game-thread waits on the interrupt during a mix; 0 is expected for this game.

### Plan build cost per draw: `config/plan_*` (07/11)
When Link cuts bushes (`logs18a` `perf.txt` window 27300, 133 draws per step), the render thread
used 27.2 ms per step frame (`rt_ms_step`; 8.3 ms in the calm window just after). The plan fields
explain most of it: `plan_late_draws=10392` in 150 host frames (78 per step) built on the render
thread at `plan_late_ms` 6.41 ms per host frame, `plan_lock_wait_render_ms` 1.81 and
`plan_lock_wait_worker_ms` 7.59, with `plan_resolve_locks` ≈ `plan_late_draws` and the worker idle 55% of
the window (`plan_worker_idle_ms` 19.1). The whole step's draws arrive in one batch with the frame;
the worker and the render thread then walk the same slots in the same order under one build mutex,
taking turns: the builds are serial and each turn adds a mutex handoff. A plan build costs ~90–110 µs
per draw on the console (worker 6.59 ms per host frame, CPU-time from `plan_cpu`).

Host profile (callgrind on a warm cache, `oot3d_native_pica_plan_build_tests --bench` stream): 60% of
a build's instructions are `BuildOot3dPicaCanonicalDrawIdentity`, seven byte-serial FNV hashes over the
register file, 96 float uniforms, the fog table and the lighting registers; 14% is zeroing (`plan = {}`
builds a zeroed 9.5 KB temporary and moves it over the plan); 9% the fragment uniform state (256 float
divisions for the fog table). On the A57 an FNV byte is a dependent 64-bit multiply (~5 cycles).

- **Canonical identity only where it is read** (`Oot3dPicaPlanBuildOptions::CanonicalIdentity`). The
  identity is read by the Vulkan backend, the semantic trace and the scene-frame statistics; deko3d never
  reads it (guard), and a plan restored from a visual savestate already has none. On deko3d without the
  semantic trace or extended diagnostics it is left empty. The shader cache learns exactly what it
  learned before (its structural entries still carry the vertex program id). Kill switch:
  `config/plan_full_identity`.
- **In-place build** (`InPlace`): the plan is destroyed and value-initialised in place (what `plan = {}`
  leaves, one zeroing instead of a temporary and a move), both uniform states are written into the plan
  (`BuildOot3dPica{Vertex,Fragment}UniformStateInto`), and the converted fog table is reused from the
  thread's previous draw when the 128 raw words are equal. Kill switch: `config/plan_copy_build`.
- **Parallel builds** (`oot3d_native_pica_deferred_plan.cpp`). The build mutex now only claims a slot
  (`Building`) and publishes it; the build itself runs outside it, with a second mutex held around each
  shader-cache access (structural, vertex, fragment and uber, fixed binding). A frame resolve builds every
  pending slot itself while the worker builds others, then takes the slots the worker was building,
  waiting for them only at the end (`plan_slot_waits`). Each slot is still built exactly once.
  Kill switch: `config/plan_one_lock` (the previous single mutex and runs of 32).
- Cache order: with parallel builds the shader cache fills in the order builds reach it, not draw order,
  so a key must determine its program. `TestKeysDetermineSources` checks it over random streams
  (vertex, specialized and parametric fragment programs).
- **`perf.txt`**: `plan_identity`, `plan_in_place`, `plan_parallel` (options in use), `plan_worker_draws`
  (worker builds per host frame), `plan_us_draw` (mean build time per draw, worker and late builds),
  `plan_slot_waits` and `plan_slot_wait_ms` (resolve waited for a slot the worker was building). Startup
  line `TRIAEVUM_PLAN_BUILD canonical_identity= in_place= parallel=`. Desktop: `TRIAEVUM_PLAN_BUILD=legacy`
  turns all three off.
- **Exactness**: `oot3d_native_pica_plan_build_tests` builds random draw streams (TEV materials, lighting
  setups, fog changes, program uploads, textures with and without capture hashes or copy producers,
  refused draws) with a frozen copy of the previous builder (`oot3d_native_pica_vulkan_plan_reference.inc`)
  and with each of the 8 option sets, plan objects reused draw after draw, and compares every field of every
  plan, the build result and error, the consumed resources and the cache counters. Parallel resolves with
  the worker and 1–3 resolving threads must give the old plans (also under TSan). The deferred-plan and
  soak tests run the console options too (`parallel` in the soak test: heap bytes per draw 2084 vs 2071).
- Host bench (-O2, warm caches): build 12.3 → 5.4 µs per draw (identity −54%, in-place −5% more); a
  133-draw frame published at once and resolved beside the worker: 4.51 → 0.75 ms (85 draws: 3.02 → 0.46).
  Console estimate [inference, ×7–8 host → A57 from `plan_us_draw` 90–110]: ~50 µs less per plan build on
  core 1 and core 2, and in the bush case 6–7.5 ms less render-thread time per step frame
  (`rt_ms_step` 27 → ~20–21; `plan_late_ms` and the lock waits shrink, `plan_slot_wait_ms` stays small).
- Other per-draw render-thread costs found while tracing (not changed here): the deko3d backend streams
  every draw's vertices and indices again each frame (no geometry cache), packs, compares and copies the
  1.6 + 6.1 KB uniform blocks per draw (3.6 KB of the fragment block is unused by specialized programs),
  re-emits all vertex state, and the scheduler inserts each draw in two `unordered_set`s (two heap
  allocations per draw).

### Capture delta and capture sub-stages: `config/capture_delta` (2026-11-07)
logs18 (test.10): capturing each draw on the game thread (`pica_capture_ms`) costs 19–25 µs per draw,
2.1–3.4 ms per step, and grows with the draw count, which is what rises in Kokiri Forest, Forest Temple
room 8 and bush cutting. The bytes copied into snapshots are small (`capture_copy_kb` ≈ 8 KiB per
frame, `capture_hash_kb` ≈ 0), so the cost is per draw, not per byte of guest data.

**`perf.txt` `capture:` group** (same line, after `offload:`). µs per draw of the queue's part of
`pica_capture_ms`:
- `cap_regs_us`: the register file into the packet, or into the delta log.
- `cap_uniforms_us`: float uniforms and default attributes.
- `cap_packet_us`: the rest of the packet (shared tables, composition).
- `cap_decode_us`, `cap_vertex_us`, `cap_texture_us`, `cap_enqueue_us`: the other stages.
- `cap_hash_us`: content hashing inside the vertex and texture stages.

Also: `cap_state_kb` (KiB of register/uniform/attribute state written on the game thread per frame),
`cap_delta_draws`/`cap_keyframes` per frame, `cap_materialize_us`/`cap_materialized` (the replay off
the game thread, µs per draw and draws per frame), `cap_plan_us` (the placeholder plan, `pica_plan`, per
draw), `list_ms`/`lists`/`list_kwords` (the frontend's whole command-list walk, captures included),
`lut_ms`/`lut_hashes`/`lut_reuses`/`lut_copies` (lighting LUT: 24 KiB hashes and 24 KiB copy-on-write
copies), `table_copies` and `same_value_writes`. On the Switch the stages are timed with the system
counter (`cntpct_el0`, `oot3d_native_capture_clock.h`), seven reads per draw. `perf_report.py`
prints them under `offload`.

**Capture delta** (`config/capture_delta`: no file = on, `0` = off; desktop `TRIAEVUM_CAPTURE_DELTA=1`):
- The frontend marks the 64-byte lines it writes: 48 lines of registers, 24 per float-uniform file,
  4 of default attributes (`Oot3dPicaStateDirtyLines`). The queue builds the packet without those
  three arrays and appends only the dirty lines to a log (`oot3d_native_pica_capture_delta.{h,cpp}`).
  The first draw of every drain pass is a keyframe with all 100 lines. The draw state is decoded from
  the frontend's registers.
- The 6.4 KiB copy per draw leaves the game thread. Whoever consumes the draws first replays the log
  in draw order and writes the arrays: the plan builder under its build lock, before the slot it
  builds (worker on core 1, or the render thread for a late plan); the serial path at the drain; and
  every other take of the queue (`TakePendingDraws`, `TakePendingBatch`).
- Table writes of the value already present are skipped: shader program and swizzle words, fog and
  procedural tables, lighting LUT entries. There is no copy-on-write, and the LUT hash stays valid.
  Lighting LUT entries are skipped with the switch off too (Gustavo's `014e0dee`, as Azahar's
  `pica_core.cpp`): with `capture_delta` `0` a repeated entry no longer copies the 24 KiB table
  or forces a new hash. `logs23` (capture delta on in all 179 windows): `lut_copies=0` and
  `lut_hashes` 0 in 178 windows, `same_value_writes` 3400–8900 per frame across all tables.
- A lighting LUT whose uploads restored an earlier content takes that table object and its hash.
  The check is an incremental XOR fingerprint per entry plus a byte compare, against the last 8
  hashed tables, instead of hashing 24 KiB byte by byte again.
- Every packet keeps the same bytes and hashes as with the switch off. Only shared-table identities
  (`MutationIdentity`, LUT object) may be older objects with the same content.

**Exactness proof:** `oot3d_native_capture_delta_tests` (in `run.sh`).
- *Streams:* seeded command streams shaped like the game's. They contain:
  - material registers with byte masks and grouped bursts, and vertex-uniform bursts in float24 and
    float32;
  - geometry-shader mirroring toggles and default attributes;
  - lighting LUT uploads that repeat and alternate contents;
  - fog, procedural, program and swizzle uploads;
  - composition spans and failing draws;
  - guest memory writes between lists, through the store cards.
- *Runs:* each stream is replayed through the real frontend, queue and guest memory three times: off,
  on, and on with copied packets.
- *Compared byte for byte:* register file, both uniform files, default attributes, shader words,
  every table, LUT content and hash, decoded state, every snapshot with its hashes and versions. The
  frontend and queue savestates are also compared, and then restored mid-stream.
- *Delivery paths:* the queue's take, log replay in random prefixes, and the deferred plan builder.
  The builder runs with the worker on and off and resolves plans in random order. Its plans are
  compared with serial plans of the reference draws: visual identity, uniforms, shader sources, and
  identical errors.
- *Result:* 4 seeds × 400 lists, about 20,000 draws and 10,000 plans (about 90 % build), all identical.

**Host bench** (`oot3d_native_capture_delta_tests --bench`, Release, Ryzen, 87 draws per frame, steady
room). With the switch off → on:
- capture: 3.11 → 2.10–2.37 µs per draw;
- registers + uniforms: 0.58 → 0.11 µs;
- rest of the packet: 0.32 → 0.14–0.18 µs (fewer zeroed arrays);
- state written: 6.25 → 1.23 KiB per draw;
- the command-list walk: 11.8 → 4.2–4.6 µs per draw, nearly all of it the LUT hash (6.1 → 0.09 µs).
  This assumes the synthetic stream's LUT uploads: one draw in 5 uploads a table, from 3 contents per
  table.
- The replay costs 0.37–0.42 µs per draw on the consumer's thread.

Vertex and texture snapshots (about 0.9 + 0.5 µs) are now the largest stages.

**Estimate for the console** (×5–10 host → A57, not measured): about 3–6 µs per draw of the 20–25 µs
capture, so 0.3–0.5 ms per host frame or 0.6–1.0 ms per step at 90–130 draws. If the game re-uploads
lighting LUTs as the synthetic stream does, that saves another 30+ µs per hashed table, and `lut_ms`
shows whether it does.

**Console A/B (one minute):** create `config/capture_delta` with `0`, then remove it, at the same
place and clock: Kokiri Forest, room 8 with the Deku Babas, cutting bushes. Compare `pica_capture_ms`,
the `cap_*` stages, `list_ms`, `lut_ms`/`lut_hashes`, `game_pair_ms` and `guest`. With it on,
`cap_state_kb` falls about fivefold and `cap_materialize_us` appears; the image must be identical.

### Command-list walk: `config/list_walk_fast` (2026-11-08)
Perf19 (test.11, Kokiri Forest, `logs19/perf.txt:1039`): the GSP command-list walk outside the captures
(`list_ms` − `pica_capture_ms`) costs 1.81 ms per host frame, about 2.6 ms per step: 34.7 K words per
frame, about 450 words and 23 µs per draw, about 52 ns per word. The per-word walk ran every word
through a lambda that stored the register, marked its dirty line, called
`ApplyShaderRegisterSideEffects` (eight range checks and the mirror condition before it finds that
most registers have no side effect), checked the diagnostic history, both draw triggers and the
interrupt request. A float uniform word also went through the stage's offset checks and reloaded
the setup register.

**Fast walk** (`config/list_walk_fast`: no file = on, `0` = off; desktop `TRIAEVUM_LIST_WALK_FAST=1`).
Used when diagnostic history is off (always on the console). The writes keep their order:
- **Dispatch table** (`kRegisterKinds`, 0x300 bytes, built at compile time from the same constants):
  plain, side effect (LUT/fog/procedural data, default attributes, boolean/integer uniforms, program
  and swizzle data), trigger (0x22E/0x22F draws, 0x010 interrupt request), vertex/geometry float
  uniform data. A plain register is a store and a dirty bit, and a trigger or side-effect register
  goes to the same code as before.
- **Consecutive mode:** a plain register repeated by one command keeps the masked bits of the last
  word, (old & ~mask) | (last & mask), in one store. A float uniform burst goes through
  `WriteFloatUniformBurst`: one loop queues the words and decodes each vector. The setup register, the
  mode and the geometry mirror are read once, the queue count stays in a register, and the setup is
  written back at the end with its dirty line. If the queue already holds a whole vector for the
  current mode, the burst takes the per-word path. That only happens when the setup changes from
  float32 to float24 with 3 words queued, where both walks overrun the 4-word queue the same way.
- **Dirty register lines** are collected in a register and handed to `Oot3dPicaStateDirtyLines`
  before each trigger (the sink consumes them at a draw) and on every exit.
- The draw and interrupt code is shared by both walks (one `trigger` lambda). The per-word walk is
  unchanged and checks the three trigger ids inline before calling it.

**`perf.txt` `capture:` group:**
- `list_walk_fast`: whether the fast walk is on.
- `list_walk_ms`: the walk without the sink's draw and interrupt submissions, in ms per host frame.
  The frontend times those submissions (`SinkTicks`, lock included), so this is `list_ms` minus the
  sink. It is a little less than `list_ms` − `pica_capture_ms`, which also holds the queue lock.
- `list_walk_ns_word`: the same, per command word.
- `list_batched_kwords`: the K words per frame taken by a batched loop.

`perf_report.py` prints them under `offload`.

**Exactness proof:** `oot3d_native_pica_list_walk_tests` (in `run.sh`). Two frontends, per-word and
fast, get the same lists. Compared after every list:
- success and error text;
- every sink event: each packet with its register file, both shader states (float uniforms bit for
  bit), every table, LUT content and hash, default attributes, composition and light binding; the
  dirty lines handed along; interrupts after GPU work;
- the whole frontend savestate (registers, shader state, tables, the three packed queues);
- the pending interrupts, the composition statistics and notes, and the table/LUT counters.

What it runs:
- *Every register:* 777 ids (0–0x2FF, and ids past the register file and near 0xFFFF that wrap), each
  with all 16 byte masks, written alone, repeated in consecutive mode, and in a grouped run, each
  followed by a probe draw: 12,432 lists.
- *Streams:* 16 seeds × 400 lists, all 16 combinations of capture delta, in-place packets, pass-span
  fallback and late lists on time.
  - Game-shaped draws: material registers, TEV and light runs, texture units, float32/float24
    uniform bursts, bone matrices, attribute loaders.
  - Random commands over the whole register space, with masks, padding, bursts up to 256 words, draws
    in bursts and interrupt requests that stop the list.
  - Truncated lists, draws the sink refuses, and random composition and pass spans, domains and
    generations.
  - About 13 million words and 38,000 draws in all, identical.
- *Diagnostic history* keeps the per-word walk.

`oot3d_native_capture_delta_tests` now also walks its two capture-delta runs with the fast walk
against the per-word reference, through the real queue, guest memory, delta log and plan builder.

**Host bench** (`oot3d_native_pica_list_walk_tests --bench`, Release, Ryzen, shared machine, 100 draws
per frame in 4 lists). It times the walk without the sink and interleaves runs with the english
`af991bd7` walk (`base`). That walk measures the same as the per-word column, within ±10 % noise:

| Shape | Words/draw | Per-word walk, ns/word | Fast walk, ns/word | Batched words |
|---|---:|---:|---:|---:|
| game (material singles, runs, uniforms, skinning) | 390 | 9.7–16.5 | 3.1–4.8 | 20 % |
| single writes only | 402 | 7.3–11.2 | 2.6–4.2 | 0 % |
| uniform-heavy (60-vector float24 bursts) | 242 | 15.9–24.6 | 5.8–9.4 | 79 % |

Within each run the fast walk takes 2.3–3.9× less time (−56 to −79 %), and the game shape about 3×.

**Estimate for the console** [INFERENCE: the game's real register mix was not recorded, and the
A57/Ryzen ratio is assumed to be the same for both walks]:
- Kokiri's 2.6 ms per step outside the captures falls to about 0.8–1.3 ms;
- that is −1.2 to −1.8 ms per step at about 109 draws per step, and −0.7 to −1.2 ms in the 60 FPS
  places (1.7–2.4 ms there).
- `list_walk_ns_word` should fall from about 50 to about 15–25.

**Console A/B (one minute):** in Kokiri Forest, at the same place and clock, create
`config/list_walk_fast` with `0`, then remove it. Compare `list_walk_ms`, `list_walk_ns_word`,
`list_ms`, `guest`, `game_pair_ms` (mean and p90) and the GSP IPC part of `guest_kernel:`.
`pica_capture_ms` and the `cap_*` stages must not move, and the image must be identical.

### Vertex snapshot hit path: `config/vertex_snapshot_fast` (11/08)
Perf19 found that the index/vertex snapshot stage (`cap_vertex_us`) costs 10–18 µs per draw on core 0,
55–69 % of the capture. That stage copies only 2.5–18 KiB per frame and makes 1–12 new snapshots
per frame, so the time goes into the per-draw hit path. For the index buffer and every vertex loader
the hit path does the following:
- views the memory through three callbacks and two alias walks;
- takes the range's write certificate (`RangeWriteGeneration`): one atomic and-fetch per page, with
  acquire/release ordering on the A57;
- looks the range up in an `unordered_map` and relinks the LRU;
- runs a full `memcmp` whenever the certificate changed.

**`perf.txt` `vsnap:` group** (same line, after `capture:`). Fields per host frame:
- `vs_resources`: geometry resources looked up.
- `vs_version_hits` / `vs_version_misses`: resources proven unchanged by their certificate, and the
  rest (these are the queue's `GeometrySnapshotVersionHits/Misses`, now always counted).
- `vs_uncertified`: resources with no certificate (an escaped write pointer, or an alias that cannot
  be observed).
- `vs_unproven_kb`: KiB of the resources that had to be compared.
- `vs_compared_kb`: KiB actually compared.
- `vs_pages`: pages of certified multi-page ranges.
- `vs_dirty_pages`: pages whose certificate changed on a compared entry.
- `vs_fallbacks`: resources left to the previous path (aliased ranges).

Then µs per draw of `cap_vertex_us`:
- `vs_view_us`: the view and the certificate;
- `vs_compare_us`: page certificates and the comparison;
- `vs_copy_us`: new snapshot bytes;
- `vs_rest_us`: the rest (map lookup, LRU, index range, the snapshot list).

`perf_report.py` prints the group under `offload`. The three steps are timed in both modes, with two
system-counter reads per resource plus two per comparison or copy.

**`config/vertex_snapshot_fast`** (no file = on, `0` = off): the four changes below, all switched
together.
- **Direct view and certificate** (`Oot3dPicaPhysicalMemoryView::ViewCertified`). When a range lies in
  exactly one region, the view calls `NativeA32Memory::SynchronousReadView` and `RangeWriteGeneration`
  directly. It skips the `std::function` callbacks, their `IsMapped` checks and the two alias walks;
  the memory calls and their order are the same. An aliased range keeps the previous path
  (`vs_fallbacks`).
- **Page certificates.** When the certificate of a multi-page range changed, the certificate of each
  page is taken too (`GuestPageGenerations`) and kept with the cache entry. They are taken after the
  range's certificate and before any byte is compared or copied. On the next change, only the pages
  whose own certificate changed are compared with the cached bytes, adjacent ones in one `memcmp`.
  The other pages are proven unchanged by the same argument as a whole-range version hit: a new
  certificate is larger than every earlier one.
- **Front table of the cache.** A direct-mapped table of 1024 slots sits in front of the
  `unordered_map` and holds the node where a key was last found. A hit skips the bucket walk (modulo,
  bucket array, predecessor node and hash recomputation, each likely a cache miss). An eviction
  clears its slot; a restore clears them all.
- **Card peek** (`oot3d_native_a32_memory_peek.h`). `RangeWriteGeneration` reads each page's card
  before taking its bit, and the atomic and-fetch runs only when the bit is set. A clean card is not
  written, and a set bit is still taken by the same and-fetch. The setter is declared outside
  `oot3d_native_a32_memory.h`, so the whole-AOT product hash and the generated code stay unchanged;
  `oot3d_native_a32_memory.cpp` is runtime code with no profile.

The switch gives the same version hits, misses, snapshot bytes, content versions, evictions and
savestates. Only the bytes compared, and the time spent, differ.

**Exactness proof:** `oot3d_native_vertex_snapshot_tests` (in `run.sh`).
- *Runs:* three queues over three copies of the same guest-memory history: off, on, and the switch
  (with the card peek) toggled at random between draws.
- *Memory changes:* content changes, same-value rewrites, and same-value bytes in one page of many
  ranges. Escaped write pointers write raw bytes the cards never see. Deferred device writes and an
  aliased physical range (the fallback) are included too.
- *Checks on every draw:* the same success or error, index range and snapshots (bytes, versions,
  hashes) in all three runs. The bytes must also equal guest memory at the draw; a mirror kept by the
  test provides it.
- *Checks per frame:* the same counters. Savestates must be equal and are restored mid-stream. The
  write observation is rebound, and the cache overflows its 4096 entries.
- *Result:* 4 seeds × 400 frames, about 136,000 draws and 470,000 resources.
- *Mutation check:* ignoring the last dirty page of a range fails the test at the first affected
  draw.

**Host bench** (`oot3d_native_vertex_snapshot_tests --bench 400`, Release, Ryzen, shared machine,
4 runs). The scene has 90 indexed draws, each with an index buffer and 3 loaders of 0.5–32 KiB
(9 pages per draw). Vertex stage in µs per draw, off → on:

| Write pattern between frames | Vertex stage | of which view + certificate | compare | KiB compared per frame |
|---|---|---|---|---|
| none (steady) | 2.19–2.54 → 1.48–1.98 | 1.12–1.25 → 0.58–0.72 | 0 | 0 |
| one same-value byte in every vertex range | 6.24–7.84 → 4.11–5.54 | 1.15–1.44 → 0.66–0.90 | 3.3–4.7 → 2.1–2.8 | 3013 → 932 |
| every byte of every range rewritten (same values) | 6.40–7.83 → 5.90–8.29 | 1.11–1.47 → 0.65–0.95 | 3.3–4.5 → 3.6–5.3 | 3013 → 3013 |

In the worst case, every page of every range rewritten, the page certificates cost about 0.3–0.8 µs
per draw more in the compare. The other savings roughly cancel that. The card peek cannot be
measured on x86: a `lock and` on a cached line is cheap there. On the A57 it removes an exclusive
load/store pair per clean page.

**Estimate for the console** [INFERENCE, not measured]. Perf19's Kokiri window: 17.7 µs per draw,
about 109 draws per step, 1.93 ms per step in this stage.
- If the console is in the steady regime (host 2.2–2.5 µs ↔ console 10–18 µs, a factor of 5–8):
  −25 %, so −3 to −5 µs per draw, or −0.3 to −0.55 ms per step.
- If ranges share pages with data the game writes every frame: −30–35 %, so −0.55 to −0.7 ms per
  step.
- Add the card peek, worth roughly 30–40 cycles per clean page (several pages per resource).
- The kernel lock is held that much less in the GSP SVC, so core 1 waits less (`core1_lock_ms`).

**Console A/B (one minute):** create `config/vertex_snapshot_fast` with `0`, then remove it, at the
same place and clock (Kokiri Forest, near the shop and the bushes). Compare:
- `cap_vertex_us`, `pica_capture_ms`, `list_ms`, `guest`, `game_pair_ms` and `core1_lock_ms`;
- the `vsnap:` fields. With the switch off, `vs_compared_kb` equals `vs_unproven_kb`. With it on,
  `vs_compared_kb` falls by the share of clean pages.

`vs_version_misses`, `vs_uncertified` and `vs_unproven_kb` show which regime the game is in. The image
must be identical.

**Risks:**
- If a range is rewritten whole every frame, the page certificates only add cost.
- `vs_uncertified` shows ranges an escaped write pointer covers; those still compare every byte.

### Texture snapshot and packet stages: `config/texture_snapshot_fast` (11/08)
Perf19 candidate 5. On core 0, inside the GSP SVC, the texture stage (`cap_texture_us`) costs 2.6–3.7 µs
per draw and the packet stage (`cap_packet_us`) 2.1–2.6 µs. In Kokiri Forest (109 draws per step) that is
0.34 and 0.26 ms per step.

For every enabled texture, the texture stage did the following:
- views the memory through the callbacks and two alias walks (`View`, then `SnapshotWriteGeneration`);
- hashes a 13-field key and walks the bucket of an `unordered_map`;
- runs a full `memcmp` of the texture (often tens of KiB) whenever its certificate changed.

The packet stage builds the draw's packet in the queue. With capture delta, the register file, the float
uniforms and the default attributes are already left to the log. What is left still copies the eleven shared
tables, with one atomic reference increment each per draw: two shader programs, two swizzle tables, the fog
table, five procedural texture tables and the lighting LUTs. The slot it writes was last written frames ago,
often on another core (the plan worker frees the drained draws).

**`config/texture_snapshot_fast`** (no file = on, `0` = off). It switches the following together:
- **Direct view and certificate.** A texture that lies in exactly one region goes through
  `Oot3dPicaPhysicalMemoryView::ViewCertified`, the vertex path's direct calls. The memory calls and their
  order are the same. An aliased texture keeps the previous path (`tx_fallbacks`).
- **Front table** of the texture cache: 512 direct-mapped slots, each holding the map node where a key was
  last found. The cache only loses nodes when the whole map is replaced (a payload transform is set, or a
  restore), and both of those clear the table.
- **Page certificates.** When a multi-page texture's certificate changed, the certificate of each page is
  taken. That happens after the texture's own certificate and before any byte is compared or copied, and the
  page certificates are kept with the cache entry. Only the pages whose certificate changed are compared with
  the cached source bytes. This is the vertex path's proof, and the compare is now one function for both
  (`ComparePageRuns`). Observation resets clear the page certificates.
- **Deferred tables.** A capture-delta draw's packet leaves its shared tables empty
  (`Oot3dPicaStateTablesDeferred`; `Oot3dPicaSharedArray` gains a storage-less constructor). The delta log
  takes one reference to each set of tables, and only when one of them is a different storage than at the
  previous recorded draw (`SharesStorageWith`). Its replay sets them together with the arrays.
  - A storage the log holds is shared, so the frontend's copy-on-write never writes it in place. The
    replayed tables are therefore the draw's.
  - Everything that reads the tables (plan builds, shader generation, diagnostics) also needs the register
    file, so it already runs after the replay. The placeholders read only identity, composition and decoded
    state.
  - The comparison and recording are counted in `cap_packet_us`. The increments move to the replay on the
    plan worker (`cap_materialize_us`).
- **Prefetch.** After each draw, the parts of the next packet slot that the constructor and the decoder will
  write are prefetched for writing. The register file, the uniforms and the attributes are not.

The switch gives the same snapshots, hashes, base-level hashes, misses, copied and hashed bytes, materialized
packets and savestates. Only the bytes compared, the references taken on core 0, and the time spent differ.

**`perf.txt` `tsnap:` group** (after `vsnap:`). Fields per host frame:
- `texture_snapshot_fast`;
- `tx_resources`: textures looked up;
- `tx_copy_referenced`: textures with GPU copy references (their CPU gaps are read every draw; unchanged);
- `tx_version_hits` / `tx_version_misses`;
- `tx_uncertified`;
- `tx_unproven_kb`, `tx_compared_kb`;
- `tx_pages`, `tx_dirty_pages`;
- `tx_fallbacks`;
- `tx_misses`: new snapshots.

Then µs per draw of `cap_texture_us`:
- `tx_view_us`: copy-reference check, view, certificate, lookup;
- `tx_compare_us`: page certificates and comparison;
- `tx_copy_us`: new snapshot with its copy, payload transform and hashes;
- `tx_rest_us`: snapshot list, HD-font resolve and the copy-referenced textures.

`perf_report.py` prints the group under `offload`.

**Exactness proof**
- **`oot3d_native_texture_snapshot_tests`** (in `run.sh`)
  - *Runs:* three queues over three copies of one guest-memory history: off, on, and toggled at random
    between draws.
  - *Textures:* every format, 8–256 texels per side, mip chains and type 2. They live in the heap, in VRAM
    and behind a second alias (the fallback). Invalid formats and unmapped textures produce the same errors.
  - *Memory changes:* content changes, same-value rewrites, escaped write pointers and deferred device
    writes.
  - *Mid-stream events:* a payload transform is set and removed, the write observation is rebound, and
    savestates are compared and restored.
  - *Checks on every draw:*
    - the same success or error, packet and snapshots in all three runs;
    - the bytes and both hashes equal guest memory at the draw, through the transform when one is set.
  - *Result:* 4 seeds × 400 frames, about 133,000 draws and 267,000 textures. The fast run compares
    28–57 % of the bytes the reference compares.
- **`oot3d_native_capture_delta_tests`.** The two capture-delta runs now start with the switch on and toggle
  it between lists, so the logs mix deferred and copied tables.
  - Before the replay, a deferred draw must have all eleven tables empty.
  - After every consumer path (queue takes, prefix replays, the plan builder with its worker and concurrent
    resolvers), every table must equal the reference's.
  - About 960 deferred draws are checked per seed.
- **Mutation checks:** treating a texture's last page as clean fails the texture test at the first affected
  draw. Not recording a lighting-LUT change fails the delta test with "lighting LUT".

**Host bench** (`oot3d_native_texture_snapshot_tests --bench`, Release, Ryzen, shared machine).
- *Scene:* 110 draws per frame from the frontend state with capture delta, 1–2 of 120 textures of 4–64 KiB
  each, a 390-word walk between draws, and a consumer thread that replays and frees the drained draws through
  4 recycled vectors.
- *Texture stage, µs per draw, off → on:*

| Write pattern between frames | Texture stage | of which view + lookup | KiB compared per frame |
|---|---|---|---|
| none (steady) | 0.64–0.89 → 0.51–0.61 | 0.43–0.63 → 0.29–0.36 | 0 |
| one same-value byte in every texture | 1.11–1.38 → 0.90–1.11 | 0.49–0.59 → 0.32–0.40 | 799 → 308 |
| every byte of every texture rewritten | 1.05–1.33 → 0.94–1.24 | 0.47–0.61 → 0.30–0.38 | 799 → 799 |

- *Packet constructor alone* (hot, single thread), ns per draw: 158–161 → 86–89. Destruction: 78 → 23.
- *Full packet stage:* 0.30–0.53 → 0.31–0.45 µs. That is within the noise: on the Ryzen the slot's cache
  lines come from the 32 MiB L3 and a `lock xadd` costs about 6 ns.

**Estimate for the console** [INFERENCE, not measured]
- *Texture stage:* if Kokiri is in the steady regime, −25 to −30 %, so −0.8 to −0.95 µs per draw, or
  about −0.1 ms per step.
- *Packet stage:*
  - Each of the eleven increments is an exclusive load/store pair with acquire/release ordering on the A57
    (no LSE). That is 25–40 cycles in L1 and more when the plan worker on core 1 last wrote the line:
    −0.3 to −1.1 µs per draw, or −0.03 to −0.12 ms per step.
  - The prefetch is worth something only if the slot misses the 2 MiB L2. The drained-draw ring is about
    3 MiB, so it probably does.
- *Total:* about −0.1 to −0.25 ms per step on core 0, all inside the GSP SVC, so the kernel lock is held
  that much less.
- *Cost on core 1:* `cap_materialize_us` rises by the moved increments, about 0.1–0.5 µs per draw.

**Console A/B (one minute):** in Kokiri Forest, at the same place and clock, create
`config/texture_snapshot_fast` with `0`, then remove it. Compare:
- `cap_texture_us`, `cap_packet_us`, `pica_capture_ms`, `list_ms`, `guest`, `game_pair_ms` (mean and p90),
  `core1_lock_ms` and `cap_materialize_us`;
- the `tsnap:` fields. With the switch off, `tx_compared_kb` equals `tx_unproven_kb`.

The image must be identical.

**Risks:**
- A texture rewritten whole every frame only pays for its page certificates.
- A table read from an unreplayed capture-delta packet would dereference an empty storage. Every reader
  found also reads the register file, which is already under the replay rule.

### boot-status.txt heartbeat off the game thread: `config/async_status_writes` (11/08)
**Symptom:** a 30–100 ms stutter about every 10 s, already in test.11. The game thread is busy, but
not in game code.

**Cause (confirmed from the logs):** on deko3d the game thread rewrote `boot-status.txt` every 600
host frames (`oot3d_native_a32_window_frame.cpp`, the `runtime_running` heartbeat added for p5,
DEKO3D_PROGRESS.md). That is one SD open, truncate, write and close inside the frame.
- **Hitches line up with it.** In `hitches.txt`, take every line whose `game_ms` is more than 8 ms
  above its `guest_ms`. Across logs19–logs20f, 187 of the 201 such lines are at present 600k−3, and
  every hitch line at 600k−3 is one of them. The present counter runs 3 behind `runFrameCount`.
  The excess averages 43–51 ms per session, with a maximum of 77 ms.
- **The SD write costs that much.** `perf_writer_ms` shows that one append to `perf.txt` costs
  10–60 ms on the service thread.
- **The two writes collide at frame 600k.** The `perf.txt` line written then takes about 3 times
  longer. In the windows that end at 600k+150 the mean is 41.8–46.2 ms, against 14.3–32.4 ms in the
  others (logs20a, 20d, 20f).
- **Nothing else on these threads runs at that cadence.** Every other periodic SD write already goes
  through a queue and a service thread: the `perf.txt` line every 150 frames (`offload_perf`),
  `hitches.txt`, `deko3d.txt` (including its 600-frame `grass:` and 1800-frame `pica` lines) and the
  game log (spdlog async). The perf window itself costs 0.7–1.5 ms (`perf_line_ms`) and hitches at
  none of its other three windows. The other writes run only on a config switch or a user action:
  guest spike log, PGO dumps, settings files, savestates and the game's own save.

**Who reads `boot-status.txt`:**
- **People after a crash or a hang:** the last stage, `host_frames`/`guest_frames` (is the game still
  advancing?) and `status=failed detail=...`.
- **`tests/switch/eden_smoke.sh`, `eden_deko3d.sh`:** `status=failed` and its `detail=`.
- **`scripts/switch/run-product-eden.sh` (GL product):** the receipt fields after the timeout kill.
- **Neither the launcher nor the next boot reads it.** The updater skips it
  (`oot3d_update_release.cpp`). HangWatch writes its own `logs/hang.txt`.

All of this is still written. Only the thread that writes the heartbeat changes.

**Change** (`oot3d_native_status_file.h`):
- **The writer.** `StatusFileWriter` keeps the latest text, and a service thread replaces the file.
  - `Post` hands the text over and never waits for the SD. A text that is still waiting is
    superseded by the newer one.
  - `WriteNow` writes on the calling thread, after the write in flight. It drops a posted text that
    has not been written yet.
  - The text is taken from the queue only under the file lock, so a later `WriteNow` always wins.
- **One writer for the whole file.** Every write of `boot-status.txt` goes through
  `SwitchBootStatusFile()`: the boot stages (`WriteSwitchBootStage`, synchronous as before), the
  heartbeat (`PostSwitchBootStage`), `runtime_window_closed`/`runtime_guest_terminated`, and
  `launching`/`completed`/`failed` (`oot3d_native_game.cpp`). A heartbeat still queued can never
  replace a final state.
- **Same text, same frames.** The heartbeat is still formatted on the game thread, so it has the same
  counters at the same frames. If the game thread stops, the file stops advancing, as before.
- **The switch.** `config/async_status_writes`: absent means on; `0` writes the heartbeat on the game
  thread, as before.

**Log** (`perf.txt`, `offload:` block, after `perf_writer_ms`):
- `status_async`: the switch.
- `status_updates`: heartbeats so far.
- `status_game_ms`: game-thread time spent on the heartbeat in the window. That is the formatting and
  the post, or the whole SD replace with the switch at `0`.
- `status_writer_ms`: the service thread's write time.
- `status_superseded`: heartbeats replaced before they were written.
- `hitch_writer_ms`: the `hitches.txt` writer's time. The render thread only queues its lines.

**Tests and guards:**
- `oot3d_native_status_file_tests`:
  - **TestLatestWins:** the file always ends as the newest text.
  - **TestWriteNowWins:** a synchronous write is never overwritten by an earlier post, over 300
    rounds.
  - **TestPostNeverWaits:** posts return at once while the writer is blocked in `open` on a FIFO.
    The in-flight text is written, then only the newest post.
  - **TestStop:** stopping writes what was still waiting.
  - **TestSwitch:** the switch's default and `0`.
- Guards: 11/08 boot-status in `tests/switch/test_bug_guards.py`.

**Risks:**
- **A torn file is now possible.** The SD write runs while the game runs, so a host crash in the
  ~30–60 ms of a write every 10 s can leave the file truncated or partly written. Before, the game
  thread was inside the write and could not crash elsewhere at that moment. The boot stages and the
  final state are still written synchronously.
- **One more service thread,** idle between heartbeats.

**Console check (1 minute):** play about a minute in a quiet spot at 60 FPS.
- **In `hitches.txt`:** there should be no more lines at presents 600k−3 whose `game_ms` is about
  45 ms above `guest_ms`.
- **In `perf.txt`:** `status_async=1`, `status_game_ms` below 0.1, and `status_writer_ms` at 10–80 in
  one window out of four.
- **In `boot-status.txt`:** `host_frames` still advances.
- **To compare:** create `config/async_status_writes` containing `0`. The 600k−3 lines come back,
  and `status_game_ms` takes the size of the write.

### Forwarders and the launch record in boot-status.txt (11/09, issue #5)
- **Report:** an NSP forwarder made with the nsp-forwarder website (TooTallNate/switch-tools) opens the
  game for a few seconds, then it closes with no error; the same website's forwarders for other NROs
  work, and so does a forwarder made with Sphaira. Two players, no logs yet.
- **What the two forwarders give the NRO (checked in their files, not on a console):**

  | | Website (`apps/nsp-forwarder/public/template/exefs`) | Sphaira (`hbl/hbl.json`, `hbl/source/main.c`) | hbl under a title takeover |
  |---|---|---|---|
  | Loader | nx-hbloader "v2.4.5-v3.0.0-4-g1aa1175", NRO path and argv from its RomFS | nx-hbloader fork | Atmosphère's hbl |
  | Allowed SVCs | all 192 | all 192 | all 192 |
  | Threads | priority 28–59, cores 0–2 | same | same |
  | Address space, system resource | 36-bit, 0 | same | same |
  | Program type, pool | Application, application pool | Application | the game's (Atmosphère copies them) |
  | Debug flags | force_debug_prod | force_debug_prod | force_debug (Atmosphère's fix-up) |
  | Filesystem | all permissions | all, plus content owner 0x0100000000001000 | same as Sphaira |
  | argv | the NRO path only (`generate.client.ts`: `nextArgv = nextNroPath`) | the NRO path | the NRO path |
  | Applet type passed | SystemApplication + ApplicationOverride when it runs as an application (disassembly: `stp x3, x4, [x0, #56]`, 4 and 1) | SystemApplication + ApplicationOverride | same |
  | Heap | everything left (96 MB less only with automatic video capture, off in its NACP) | everything left minus 96 MB | everything left (96 MB less if the borrowed game records automatically) |

  Nothing here explains a silent close: the forwarder's process has the same rights as hbl's and is
  started the same way. The NRO is large (114.5 MiB plus 5.2 MiB BSS) but fits the heap of both.
- **What the game now records:** before anything else, `boot-status.txt` is `status=starting` with
  `loader=` (the loader's notice text), `applet_type=`, `program_id=`, `heap_mib=`,
  `memory_mib=used/total`, `argc=` and every `argvN=`; the game log gets the same on a `launch:` line.
  Before, a launch that ended before the game window left the previous run's `status=completed` in
  the file. A launch argument the game does not understand now ends with the error dialog
  (`status=failed`, the arguments listed) instead of a silent exit, and arguments that only repeat the
  NRO's path (quoted or not) or are empty are dropped, so the default launch applies.
- **Code:** `oot3d_switch_launch_environment.h` (the record and the argument filter),
  `oot3d_native_game.cpp` (reads the values with libnx: `envGetLoaderInfo`, `appletGetAppletType`,
  `svcGetInfo` ProgramId/memory, `envGetHeapOverrideSize`).
- **Tests:** `oot3d_switch_launch_environment_tests` (the argument filter, both formats); guards
  "11/09 (issue #5)". The analysis files are not in the repository (`~/oot3d-work/forwarder/npdm`).
- **Next report:** right after a forwarder closes the game, `switch/oot3dre/boot-status.txt`,
  `switch/oot3dre/logs/oot3d_native_game.log` and any new file in `atmosphere/crash_reports/`.

### Split-screen probe: `config/splitscreen_probe` (11/28)
- **Goal:** step 1 of split-screen co-op (two full game instances in one NRO, each with its own
  Link, world and camera, linked through the LAN multiplayer in process). Does a second instance run
  in the same process, and what does it cost? Audit of every single-instance assumption:
  `~/workshop-OOT/splitscreen/audit.md` (not in the repository).
- **The second instance** (`oot3d_native_headless_instance.h`): its own guest memory, kernel, CTR
  host services, save folder and DSP HLE. `NativeA32Process` takes `NativeA32GuestWindowClaim`:
  the game's process claims fastmem window 0 as before (before the probe, the newest process stole
  the one window), and the second instance claims window 1, a second 4 GiB reservation made at its
  first claim, so its guest code takes the same inline window paths as the game's
  (`oot3d_switch_guest_window.h`: one slot per window, placements, slabs and owner per window; each
  image derives its flags and base from the window its buffers live in). Each image also has its
  own exclusive monitor (`NativeA32Memory::ClearExclusive`/`ResetExclusiveMonitor`, granules and
  lock as members instead of process-wide globals), so the two instances never share a reservation
  or a lock. The member changes `oot3d_native_a32_memory.h`, so every shard is rebuilt once; the
  generator, the generated code and the AOT cache are unchanged.
  `HeadlessPicaBridge` is its GPU: command lists complete at once, with the frontend's P3D rule
  (IRQ request 0x010 against compare 0x020, auto-stop 0x034); fills run on the CPU; transfers raise
  PPF without a copy. One `RunRefresh` is one 3DS vblank: guest clock, HID sample, DSP frames (mixed
  and dropped), VBlank.
- **The probe:** the file's text holds `minutes=N` (default 5; 0 = until exit), `core=1|2|any`
  (default 1), `priority=N` (0x2C-0x3B, hex with `0x` or decimal; default the role's),
  `input=idle|menu` (menu taps START and A in turn every 1.5 s), `log_s=N` and
  `save=NAME` (default `savedata-p2`, beside `savedata`). Desktop: `TRIAEVUM_SPLITSCREEN_PROBE`.
  The instance runs on its own thread (role `guest_instance`: priority 0x2D, pinned to core 1
  above the plan worker and below the audio threads, so the render thread keeps core 2 and the
  game core 0) at 60 Hz, catching up at most 4 refreshes. From its boot to its close the plan
  worker's mask is cores 1|2 (ideal 1, its priority 0x2E kept: below the render thread, which
  it never preempts on core 2), then core 1 again (`ResolveSecondInstancePlacement`): the
  instance's title's first frame (a 44-56 ms refresh on core 1) kept the worker off core 1 while
  player 1's render thread waited for a plan slot the worker had started (`plan_slot_wait_ms`
  0.18-0.38 per frame in the join's perf window, 27-56 ms in all), one 50-67 ms frame of player
  1's ~1.8 s after A at every join (int2, split-int); with core 2 in its mask the kernel can run
  the worker there while the render thread waits (perf.txt `plan_cpu=…@c0:c1:c2` shows where it
  ran; not yet seen on a console). It writes `logs/splitscreen_probe.txt`
  (the boot line with `fastmem=window|slow`, the `fastmem_window_2:` status and `thread=` its
  priority, ideal core and mask as placed; per window: refreshes, Hz, guest
  ms avg/p95/max, late and skipped refreshes, `cores=` refreshes run on cores 0:1:2, DSP frames,
  command lists, heap arena, game mode/state/scene/room) and game-log lines `splitscreen_probe:`
  (boot time and heap, every change of its game state, the end). perf.txt's `threads:` line shows
  `game_cpu=…@c0:c1:c2` (the core of each host frame's start) and `guest_instance_cpu=…@c0:c1:c2`.
  With `config/second_core` on it runs too (until 11/29 it was refused): the game and the
  instance each have their own kernel lock and world stops ("One kernel per process" under
  Second guest core); the instance's own second core stays off.
- **Code:** `oot3d_native_headless_instance.*`, `oot3d_splitscreen_probe.*`,
  `oot3d_splitscreen_probe_runner.cpp` (thread, Switch heap), `StartSplitScreenProbe`
  (`oot3d_native_a32_window.cpp`), `oot3d_switch_guest_window.*` (window 1).
- **Tests:** `oot3d_splitscreen_probe_tests` (P3D rule, masks, grouped writes, auto-stop,
  transfers, options, scripted input, window line); `oot3d_switch_thread_layout_tests`
  (`guest_instance` on core 1); `oot3d_switch_guest_window_tests` (TestSecondWindow:
  window 1's base, flags, re-homing and status line; TestTwoInstances: two processes counting
  with LDREX/STREX on two host threads, one per window); `oot3d_native_a32_second_core_tests`
  (TestMonitorPerImage).
- **Console (11/28, 0.2.8-split.2):** instance 2 at 60.0 Hz in steady state (59.33 Hz over 300 s),
  4.6 ms per refresh on core 1 (p95 7.2 ms), against 41.7 Hz and 19.8 ms on the checked path.
  Player 1 unchanged: 13 hitches in the session against 11 without the probe (1458 before), guest
  6.46 ms against 6.50, game on core 0, render on core 2. Heap arena +143 MB. Open: one 73-84 ms
  refresh of instance 2 about every 5 s, and one 2.36 s stall while player 1 loaded a file.
- **Split screen, slice 1: `mode=view` (11/29).** Instance 2's picture in the right half of the
  screen, player 1's in the left, both letterboxed in their 640x720 half (player 1's widened 16:9
  image at 640x360; instance 2's game has no widening projection hook, so its targets keep the 3DS
  aspect, `PicaScanoutRegion::Widened = false`, and its 5:3 image shows at 640x384): an 8:9 crop
  would cut off the hearts, rupees and buttons at the image's sides, so each keeps its whole frame.
  Player 1's HUD and its touch targets take the left half's canvas once the renderer placed the
  halves (a backend without scanout regions keeps both full-window).
  - Instance 2 draws through `NativeGuestPicaView` (`oot3d_native_guest_pica_view.h`) instead of
    `HeadlessPicaBridge`: its own PICA frontend and submission queue, plans built on its thread
    (own shader-source cache) and one visual frame closed per new top-screen transfer, as player
    1's `RunGuestRefresh`/`PresentVisualFrame`. Its completions are numbered from 2^40: the
    renderer keys raw-copy versions by completion.
  - No dependency flush: the render thread replays each closed frame as a `CurrentFrame` in its
    own namespace (`kSplitViewRenderTargetNamespace` = 0x100: both games draw at the same PICA
    addresses), or shows the last one again. A raw TextureCopy makes its GPU version for the view's
    later draws but never writes the guest's memory, and its PPF goes out when it is drained, so
    the per-view guest-memory hook (`SetPicaPhysicalMemoryAccess`) is not needed in this slice.
    The view's copy versions are pinned together with player 1's.
  - deko3d: `SetPicaScanoutRegion(namespace, region)` fits, centres and clears a scanout inside
    its region (player 1's namespaces 2 and 3 left, 0x100 right), set at every frame begin.
  - Renderer singletons stay player 1's (grass colliders, player shadow, texture-pack scene, scene
    environment, emission follow set, DRS request, vsync clock): the view publishes none. The
    view shares the DRS scale of player 1's 400x240 targets.
  - perf.txt `split_view: frames= repeats= rt_ms= failures=`; the probe's window line adds
    `view: frames= frame_hz= draws= plan_ms= copies= dropped= drains=`.
  - **Console (11/29, 0.2.8-split.5, Link's house, both games idle):** both halves drawn
    (`runs/splitscreen/render/v60-04-both.jpg`). At 60 Hz: 60.00 fps, GPU busy 11.9 ms per frame
    (player 1 alone 7.6; instance 2's ~30 frames/s add ~8.4 ms each, in `tail_ms`), busy_max
    22.7 ms in a window, render thread 19.5% (16.8% alone), `split_view rt_ms` 0.56, player 1
    guest 6.45 ms, instance 2's thread 37% of core 1 (23% headless). At 30 Hz: 30.00 fps, busy
    15.3 ms per presented frame. The probe's 73-100 ms refreshes every 6.0 s (360 refreshes) are
    in the clock phase with 8 ms of CPU and no RomFS: blocked, not working. `input=menu` walks
    instance 2 into the pause menu's Save page (screenshot) and its save safety wrote backups in
    `savedata-p2-backups`: the synchronous save write (fsync) on its thread [INFERENCE].
- **Fill modes: `fill=letterbox|tall|zoom` (11/29, dev setting, with `mode=view`).** How each
  picture fills its 640x720 half (`oot3d_native_a32_window_split_view.cpp`):
  - `letterbox` (the first default): as above, the whole frame fitted with bars.
  - `tall`: both games' top-screen targets take the half's 8:9 shape
    (`PicaScanoutRegion::Fill::Tall`: `PicaTargets::TopShape` width factor 0.533, a 640x720
    target at scale 3, half the pixels of player 1's 1280x720) and both frustums get taller
    (Vert+: the 3DS's horizontal view, 1.875x the vertical one). Player 1's presentation policy
    is the half's (`SplitHalfPresentation`, its actor-culling extension too); instance 2's
    process gets `ApplyNativeWidescreenProjectionPolicy` at the frustum PC only
    (`NativeHeadlessInstanceConfig::BlockEntry`, own `NativeWidescreenProjectionState`), so its
    own actor culling stays native.
  - `zoom`: both draw the 3DS's 5:3 (the middle of the 16:9 picture is the same view) and the
    half shows its middle 8:9 (`Fill::Crop`: the scanout covers the region, `PlanPicaScanout`
    `cover`); scene draws are scissored to that band (`PicaShownBandY`), so the GPU draws
    640x720 per view too.
  - Under both, placed UI (UI-domain draws, orthographic panels: the games' own HUD, text boxes,
    menus) goes on the native canvas scaled whole into the half's width and centred
    (`PlanPicaCanvas`/`PlanPicaCanvasDraw`, 640x384); SariaUI's HUD and pause pages have their
    own canvas per half ("Split screen's HUD at the half's scale" below). The HUD touch targets
    still map the centred 400x240 canvas.
  - *The game's letterbox bars under tall (11/30, `tallbars`):* Z-targeting, aiming and
    cutscenes draw two black quads (ShrinkWindow: `FUN_002EA9E0`, first thing in Gameplay_Draw,
    through `0x002E74C0` -> `0x002D3F2C` into the renderer's slot-2 queue, drained by `0x004228CC`
    from DrawViewPass at `0x0030048C`; rect rows 0..N and 240-N..240 by 400 units, N the
    current ShrinkWindow value at `0x005495FC`, growing as they slide in). On the canvas they
    sat partway into the half (rows 168..190 and 530..552 of 720 at N=14, user english.11),
    with the extra tall view outside them. Now a placed-UI draw over the whole guest viewport
    whose projected geometry spans the full width and runs from one end of the picture to at
    most its middle (`ClassifyPicaTallEdgeBar`, NDC bounds through the draw's own transform,
    `ResolveTallEdgeBar`) has its canvas moved to that end of the half (`PlanPicaCanvasAtEdge`):
    rows 0..22.4 and 697.6..720 at N=14, the same thickness, the slide-in growing from the
    half's edge. Tall only (the target narrower than 5:3); zoom, letterbox and full screen keep
    the canvas. A draw whose transform the frontend can't type keeps the canvas (no change).
    Test: `oot3d_deko3d_backend_tests` (TestSplitScreenFill). Console check: split screen,
    tall, Z-target in Kokiri Forest on each half: the bars at the half's top and bottom edges,
    the scene between, HUD unchanged.
- **Save writes off the guest's thread (11/29).** `CtrSaveWriter`
  (`oot3d_native_a32_ctr_save_writer.h`, `NativeA32CtrHostConfig::AsyncSaveWrites`, on for the
  game and instance 2): a save file's Write/SetSize/Flush/Close, svcCloseHandle and
  ControlArchive's commit reply at once and run in order on one writer thread through the same
  journal (atomic swap, backups, a failed write never installed); every other fs:USER request,
  save read or size and savestate waits for it first. A write the SD refuses after the reply is
  logged (`save writer: … failed`) instead of returned to the game; the previous save stays.
  The probe's `input=menu` now stops once its game is in gameplay (it never reaches the Save
  page); `input=save` keeps the old taps as a save-path test on its own folder. Its window line
  adds `save_jobs= save_ms= save_ms_max= save_failures= save_waits= save_wait_ms=`.
- **Player 2: its HUD and its pad (11/29, `oot3d_native_a32_window_player_two.h`).**
  - *Why instance 2 showed only A:* on the 3DS the hearts, magic, rupees, keys and item buttons are
    the lower screen's (PauseTouchButtons); the upper screen has only the A/B atlas. Player 1's
    TopScreen compositor draws them on the upper screen from game memory; instance 2 had none.
  - *Its HUD:* its own `Oot3dNativeUiLifecycleBridge` on its memory (own SariaUI HUD state), fed
    by player 1's projection policy with its own state at the PCs it needs: the input boundary
    (`0x0041E988`, touch-copy latch and View icon), the A atlas and Quest model sites
    (`0x0042B884`, `0x0042B86C`, `0x0042B9F4`: SariaUI moves its A into the diamond), SariaUI's
    model-view and loading-icon sites, plus the frustum with `fill=tall` (all existing hook gates;
    no observable exits). After a refresh that closed a frame, its GameplayHud and ocarina lane
    are built and their textures prepared on its thread (own UI texture provider over the view's
    physical memory, the same texture pack/HD art source, own N64 UI renderer); the render
    thread stages every prepared texture and draws the newest HUD over its half after its
    scanout, placed as player 1's (`PlaceTopScreenHud`: SariaUI's on the 16:9 canvas, with
    tall/zoom over the whole half). perf.txt `split_view:` adds `hud_failures=`.
  - *The rest of TopScreen (split.8):* instance 2 now runs player 1's whole TopScreen profile
    with its own state (`SplitScreenPlayerTwo::Install`): the block-entry policy at player 1's
    `ui_lifecycle`, `top_screen*`, item dispatch, input boundary and SariaUI HUD hook groups
    (taken from `Oot3dNativeBlockEntryHookSources`, so always a subset of the hook gates; no new
    observed sites), the product hook (`ExecuteProductTopScreenHook`) with its own dispatcher
    and pause transaction, System page, item description, page projection and song text runtimes over
    the same block lists (`BuildTopScreenHookBlocks`), the layout patch after its image is mounted
    (`NativeHeadlessInstanceConfig::Mounted`), its own TopScreen texture pack transform on its
    view, and player 1's step before each refresh (`UpdateTopScreenGuestInput`, START's latch and
    routing first): its pause pages are drawn by its own game into its picture, item I/II and
    D-pad items, the View/Ocarina D-pad actions, the free camera on its right stick (player 1's
    aim settings) and the ocarina lane with its song text. It keeps a copy of player 1's
    TopScreen settings from the start; its Items page picker and minimap toggle change only its
    copy. The probe client's `Input(instance, scripted)` runs before every refresh (guest calls
    allowed).
  - *Its pad (`input=pad pad=N`):* player 2 is controller N (default 2) read straight from its
    npad through libnx (SDL's pad 0 is controller 1 and the handheld together), mapped as
    devkitPro's SDL with button labels reports it (`MapNativeSwitchPadHostInput`), with player 1's
    bindings; the left stick is the circle pad, the right stick its free camera. `pad=1` is the
    sys-autopilot test mode (its virtual Pro Controller is controller 1): controller 1 plays
    player 1 until player 1 is in gameplay, then player 2 only, and player 1 reads the handheld
    controls (`NativeControlPollingState::PadOverride`); the game log says
    `pad=1: player 1 is in gameplay`, and `logs/splitscreen_probe.txt` gets
    `pad live: player 2's controller` (readable while the game runs: session scripts wait for it).
  - *Joy-Con layouts (`controllers=separate|joycons`, 11/29):* `separate` (default) is the above:
    player 1 the handheld and controller 1 through SDL, player 2 controller `pad=`. `joycons` is
    one Joy-Con each, held sideways: from the start the Joy-Con pairs of controllers 1 and 2 are
    split into lone Joy-Cons (`hidSetNpadJoyAssignmentModeSingleByDefault`, hold type horizontal;
    joined again with `hidMergeSingleJoyAsDualJoy` and the old hold type when the session ends),
    player 1 reads controller 1 (the left Joy-Con) from its npad instead of SDL's pad 0
    (`PlayerOnePad`, the `PadOverride` of pad=1), player 2 `pad=` (the right Joy-Con, which Horizon
    puts on the next free number: 2 with one pair). `pad=1` is refused with it. Any npad that
    reports a lone Joy-Con (style JoyLeft or JoyRight), in either setting, is read sideways
    (`MapSidewaysJoyCon`, `oot3d_native_a32_input.h`; RetroArch's rotation): the stick turned a
    quarter is the circle pad (no right stick, so no free camera); the four buttons by where they
    sit sideways are A (right), B (bottom), X (top), Y (left); SL/SR are the game's L/R (Z-target,
    shield; labelled ZL/ZR, as player 1's SDL crosses the shoulders; under the shift layer the
    D-pad's left/right, below);
    its Minus or Plus is START. Then the player's bindings apply as to any pad. Any other
    controller is read as it is, so a Pro Controller per player works under either setting.
  - *Sideways Joy-Con shift layer and menu chord (11/30, branch split-joycon):* the stick click
    held is a shift layer (`NativeSwitchPadSample::Shift`): the four buttons become the 3DS
    touchscreen's buttons, Y (left) R (item I), X (top) L (item II), A (right) Ocarina, B
    (bottom) View. Ocarina and View are not D-pad directions but the D-pad *actions*
    (`NativeA32InputFrame::OcarinaHeld/ViewHeld`, run by `UpdateTopScreenGuestInput` as
    `TopScreenDpadAction::Ocarina/View`), so they work whatever the player put on the D-pad.
    Each press keeps the layer it began in until it is released (`NativeSidewaysJoyConState`:
    letting go of the stick first does not turn the Ocarina into an A press). The old mappings
    to the Joy-Con's own top trigger (item II), bumper (D-pad while held) and stick click (item
    I) are gone: awkward sideways. While a player holds the stick click their HUD's face buttons
    turn to the shifted actions (`TopScreenShiftFlip`, a 0.18 s card turn each way, per player:
    `NativeA32InputFrame::ShiftHeld` → `Oot3dNativeUiLifecycleBridge::SetShiftLayerHeld`): Y
    shows item I's icon and count, X item II's (`AppendTopScreenNativeItemIconCopies`,
    `ApplyTopScreenShiftFlipToAmmo`), A the Ocarina owned (its action word narrowed at the A
    atlas hook, `SqueezeTopScreenActionLabel`; the icon over A's ring) and B the touchscreen's
    View button (eye, Navi or camera; SariaUI's guest sword narrowed in
    `SariaHudButtons::Runtime`, Single Screen's B copies squeezed), both from
    `AppendTopScreenShiftFaces`, in SariaUI's HUD and Single Screen's. A small pill under that
    half's item buttons (`DrawSplitScreenShiftHints`, ImGui) shows only the buttons the HUD
    could not turn (no Ocarina owned, no HD UI atlas, the HUD hidden): a diamond with the
    button's position lit and its icon (I, II, an ocarina, an eye). The stick click + the
    Joy-Con's own + or − is the menu chord (`Menu`, no START); a full controller read from its
    npad (player 2's, or player 1's in pad=1/Joy-Con mode) has L3 + R3. Player 2's leave hold
    (`ResolveSplitScreenSeatButtons`) is that Joy-Con's + or − only as START, so the chord never
    starts it.
  - *A sideways Joy-Con's D-pad sides and HUD (11/30, split-int):* a lone Joy-Con has no D-pad, so
    an adult could not reach the boots on its left/right. Under the shift layer SL and SR are the
    D-pad's left and right (`MapSidewaysJoyCon` sets the pad's D-pad bits, so the player's
    bindings and then `UpdateTopScreenGuestInput`'s D-pad resolution run whatever their D-pad
    assignment holds there for Link's age: by default the child's ZR/ZL items, the adult's iron
    and hover boots); without it they stay the game's L/R, and each press keeps its layer as the
    face buttons' do. While the stick click is held the HUD shows those two actions' icons
    (`AppendTopScreenShiftDpadSides`: the D-pad's own left/right icons, dimming and ammo,
    `TopScreenDpadDraw::Sides`) beside the face buttons where the shoulders sit sideways: SL
    above-left (between Y and X), SR above-right (between X and item I), 18 units in Single
    Screen's 400-unit canvas before its HUD scale, turning in with the face buttons; on
    SariaUI's HUD, whose sideways half has no R/L bubbles, in R's and L's places (SL left of SR)
    (`PlaceSariaShiftSides`, *Letters, R/L*). The shift hint pill
    lists SL/SR (the rail with that end lit, a D-pad cross with that arm lit) when the HUD did not
    show them (HUD or D-pad icons off). The half of a player whose controller is a sideways
    Joy-Con draws no D-pad (cross, icons, ammo; `NativeA32InputFrame::NoDpad` →
    `Oot3dNativeUiLifecycleBridge::SetDpadShown`, `TopScreenDpadDraw::NaviOnly`: Navi's call
    still shows where View sits, as with the D-pad icons off), in SariaUI's HUD and Single
    Screen's; player 1 in Joy-Con mode alone (full screen) too. It follows the controller each
    frame: a full controller brings it back; Pro Controller and handheld halves keep it. Tests:
    `oot3d_native_a32_input_tests` (TestSidewaysJoyConDpadSides: both sides, with and without the
    shift, the latch, child/adult defaults and a custom assignment through the bindings and
    `ResolveTopScreenDpadActions`, a full controller unchanged), `oot3d_top_screen_mod_profile_tests`
    (D-pad presentation: Whole/NaviOnly/Sides, SL/SR placement, turn, dimming and ammo).
  - *The shared settings menu (11/30):* in split screen the menu is shared. A player's chord
    opens it for that player (`SplitScreenJoin::MenuOwner`); their controller then drives it
    (`Fast::Oot3d::DebugMenuPad`: the game thread publishes the seat's npad, mapped as SDL would
    report it, and `FeedDeko3dGamepad` reads it instead of SDL's first pad; a sideways Joy-Con
    has no D-pad and ImGui's stick only scrolls, so `SplitScreenMenuPad` gives the menu its stick
    as the D-pad, past a dead zone, to move the selection), and only their chord
    (or the window's X) closes it. SDL's own L3+R3 still opens it while player 1 is on SDL (no
    seat then); it is ignored while player 1 reads its npad or player 2 has the menu. While it is
    open both games pause: player 1's frame shows the menu on black with the guest clock held
    (`SplitScreenMenuPauses`, as the preparation screen), instance 2's thread runs no refresh
    (`SplitScreenProbeRunner::SetPaused`; `paused (settings menu)` / `goes on` in
    logs/splitscreen_probe.txt, `settings menu opened by player N's chord` in both logs). With
    player 2's game running, Exit game warns "Both players' progress since their last save will
    be lost." The test word `joycon_test=left|right` reads player 2's controller as a lone
    Joy-Con of that side whatever it is, so sys-autopilot's Pro Controller (pad=1) reaches the
    sideways path (left: its D-pad is the four buttons, L3 the shift, − START; no SL/SR). Tests:
    `oot3d_native_a32_input_tests` (TestSidewaysJoyCon: both sides, both layers, the latch;
    TestSplitScreenSeatButtons: join, leave hold vs the chord), `oot3d_splitscreen_probe_tests`
    (TestMenuOwner, TestOptions).
  - *fill=tall indoors:* left as it is. Rooms are modelled only inside the 3DS's vertical view, so
    any Vert+ shows the void (the scene's clear colour) above the walls; clamping the vertical
    view means cropping the sides instead, which is `zoom`, and a fill (mirror, blur, colour) is
    a per-scene guess. `zoom` is the mode to keep. (Superseded on 11/30: tall is the default and
    zooms in the surveyed rooms, "Tall as the default fill" below.)
  - *Console, split.9 (zoom):* the pad=1 hand-off runs from the log alone (`pad live` 50 s after
    launch, then START/A taps until `in gameplay`). Player 2's Items page is the centred native
    page, as Map (`TopScreenWideItemsRuntime(memory, false)`): its picture is the 3DS's 5:3, and
    the widened page (made for player 1's 16:9) filled it edge to edge, its item column at the
    picture's right edge. Item I/II work for player 2 outdoors (Kokiri Forest:
    ZR takes out a bomb, ZL the bottle): in Link's house the game greys out every item button
    (scene restriction), which is why X, R and L did nothing there. Its free camera turns around
    it outdoors on the right stick (indoors the house's camera stays put and the stick only turns
    Link's head). Instance 2's slow refreshes are RomFS reads and its own loads' CPU work, plus
    45-60 ms waits on core 1 while player 1 loads (~16 ms of its CPU time): below the plan worker
    (0x2F) it waited there. At 0x2D (now the role's priority) those waits are gone and player
    1's fps, hitches and GPU time are unchanged; `core=any` only shortened them (45 and 34 ms).
  - *In-process LAN link (`link=on|off`, default on with mode=view, 11/29):* the two games share
    progress and see each other's Link through the LAN multiplayer unchanged, over a wire inside
    the process instead of Wi-Fi. `Lan::CreateInProcessLink` (`oot3d_lan_socket.h`) makes two
    transports, machines 127.80.0.1 and 127.80.0.2: a socket's datagrams go into the queue of
    the socket bound to their address, under the wire's mutex (256 per queue, more are dropped
    like a full socket buffer); no subnets, so no beacons or searches. `LanMultiplayer::Link`
    runs a session over one side under a fixed name, hosting or joining, and again a second
    after it ends; panel commands, searches and remembered hosts are off meanwhile (player 1's
    Multiplayer panel shows the session). Player 1's session hosts as `P1`; player 2's
    (owned by `SplitScreenPlayerTwo`, ticked in `Input` before each instance-2 refresh, as
    player 1's in its frame loop) joins as `P2`. Instance 2 has its own `LinkGhostRuntime`
    (ghost hook PCs added to its block-entry list: base/pica_composition gates already, no new
    observed site; tunic colours; `player 2: link_ghost:` log lines). Names and feed are drawn
    per half (`DrawLanOverlayIn`, clipped): each name projected onto the picture as the half
    shows it (`LanOverlay::PlacePicture`: fitted for letterbox/tall, cropped for zoom) through
    that game's rendered frustum (player 1's presentation and FOV; player 2's own frustum, or
    the half's with tall). Test: `oot3d_lan_session_tests` (TestInProcessLink, a session per
    side on two threads), `oot3d_lan_overlay_tests` (TestPlacePicture).
  - *Console, split.12 (11/29):* both games in Link's house see each other's Link with its name
    tag in their own half (`runs/splitscreen/lan/c-ghost-07-both.jpg`, `kf1-09.jpg`). With player
    2 on a copy of file 2 (adult, elsewhere) the join set 10 flags in its room; player 1 60.00 fps
    over the last 60 s. Item give: player 1 on a copy of file 3 without Deku Nuts, player 2 on
    file 3: when player 2 loaded its file, player 1's game logged `feed: P2 got Deku Nuts!`
    (Item_Give into player 1's item menu, `give-04-*.jpg`). A chest opened by one player in the
    other's room was not tried: every chest near Link's house is already open in the user's files.
    In pad=1 the stick merge (No1 + handheld) moved player 1 with player 2's stick; fixed: no
    merge under PadOverride.
  - *Instance 2's thread, Kokiri Forest (player 1 walked out, 60 s windows):* second core off,
    0x2D: player 1 60.00 fps, +0 hitches, GPU 9.6 ms, instance 2 60.0 Hz, 3 wait refreshes;
    off, 0x2F: 60.00, +0, 10.1 ms, 8 waits; second core on, 0x2F: 60.00, +0/+4, 10.7 ms, 20 waits
    (max 105 ms); on, 0x2D (indoors only): 59.97, 3 waits; on, `core=2` (indoors): 53.9 fps,
    +246 logic/+992 render hitches, 185 waits. The default stays 0x2D on core 1.
- **The setting: L3+R3 > Game > Split screen (`oot3d_split_screen_panel.cpp`).**
  `config/split_screen`: `split=on|off` (default on), `p2file=active|own`
  (missing source defaults to `active`; explicit `own` is preserved; legacy `p2file=1|2|3` reads as
  `active` and the panel rewrites it so. 12/07, user request: the manual copy, three identical files on
  a file screen, is gone; P2 starts on P1's last-saved active file or plays its own files),
  `lock30=on|off`, and hidden `fill=`, `link=`, `controllers=` words. The panel keeps hidden/test words.
  At the accepted join on P1's thread, posted save writes are drained, then gameplay, game mode,
  SaveContext's **s32 active slot 0..2** and Normal/Master Quest bank are validated and captured.
  Active copy takes the **LAST SAVED disk file**, not unsaved gameplay serialization or a live process
  clone. Source and destination are independent bank-local slots: Normal source N maps to private
  Normal slot 0 (`save00.bin`); MQ source N maps to private MQ slot 0 (`save03.bin`); only that slot is
  written. P2's own files
  stay untouched; `savedata-p2-copy` has its own writer, never aliases P1's folder, and is refreshed at join.
  Missing/invalid slots, corrupt/unavailable files and boot failures stop the join with a visible
  settings-panel error and a detailed game-log reason, **never an own-file fallback**. Existing shared
  progress still applies; this does not create shared save/world authority or fix controller reconnection.
  `oot3d_native_saved_join.h` drives the original title/variant selector, asynchronous validated catalog,
  selected-file start/fade/cleanup and normal gameplay transition with guarded native HID. The canonical
  catalog ABI is `0x00447170()`; selected load is `0x0044737C(FileChoose*, bankLocalSlot)`. Native state 10
  calls selected load after UI cleanup; there are no gameMode/fileNum/PC/gameplay-pointer completion writes.
  The HID driver holds presses across four 60 Hz refreshes, then releases: the former
  one-refresh pulse could miss every 30 Hz menu poll. Active-save joins stay behind the
  joining cover until native gameplay, even past the generic reveal fallback timeout;
  title/file-menu loading remains native but is not shown as a player choice. Console proof
  (12/07): one A joined P2 from P1's file 3; `copied3d-join-*.jpg` shows Joining then gameplay.
  Own-file selection uses P2's **separate SariaFilesRuntime**, its own hooks, projection,
  dispatcher, guest memory, animation/call continuations, input and half-screen prompts. Only immutable
  art is shared with P1. Changes apply at the next join; controller seats and the existing in-process link
  remain unchanged. Behavioral regressions: `oot3d_splitscreen_probe_tests` (policy, active capture, MQ
  mapping, corrupt/unavailable copy, async one-shot boot) and `oot3d_saria_file_select_tests` (UI isolation).
  - *Console failure in 0.3.0-test.2 (12/07):* every active join stopped at once with `saved-file join
    stopped: copy directory is configured as P2's own files`. libnx's fsdev `stat` zeroes `st_dev` and
    `st_ino` for every path, so `std::filesystem::equivalent()` reported `savedata-p2` and
    `savedata-p2-copy` (and P1's `savedata`) as the same directory. `SameSaveDirectory`
    (`oot3d_splitscreen_probe.h`) compares the lexical sdmc paths on the Switch; the desktop also checks
    filesystem identity. Host tests cannot reproduce zero inodes; acceptance is a console join.
- **Drop-in join (11/29, `oot3d_split_screen_join.h`, `oot3d_native_a32_window_split_view.cpp`).**
  With split screen on and player 2's controller (`input=pad`, the default), the halves are placed
  from the start and player 2's half shows a dark tinted panel (deep teal over blue-black, a soft
  glow breathing behind the prompt, the line between the halves): "Player 2", "Press (A) to
  join" (a round Switch A glyph, our font, pulsing every 1.6 s) and the controller to use
  ("Controller 2", "The second Joy-Con, held sideways", or pad=1's test mode). Player 1 plays in
  the left half meanwhile; its names and feed stay in its half.
  - *Join:* A on player 2's controller (pad=N; with `controllers=joycons` the second Joy-Con,
    read sideways; with `pad=1` controller 1 after the hand-off) boots instance 2 then: a fresh
    press only (an A held through the hand-off, a leave or player 1's last file-select A does not
    join), not while the settings menu is open. "Joining..." shows until its game is worth
    revealing (`RevealGate`: its first scene, the title, loaded 1 s ago; or 8 s after its first
    frame without one), then the panel fades out over 0.6 s onto player 2's title. Booting at the
    join, not at launch: a leave must close the instance anyway (its memory, save writer, link),
    so a rejoin boots again either way, an instance booted at launch would cost ~130 MB and core 1
    while nobody plays, and the boot is short (below). The boot runs on the instance's own thread
    (the game thread only builds player 2's hooks and the link: `join N: player 2 joins (game
    thread X ms)`).
  - *Console, split.14 (11/30, pad=1, Link's house):* join panel `runs/splitjoin/j-01-panel.jpg`;
    A: game thread 6.8 ms (9.7 at the rejoin), instance 2 booted in 461 ms (469), heap arena
    1205.7 -> 1335.0 MB at the first boot and 1412.5 -> 1412.5 at the rejoin (no growth per
    join), first frame 0.62 s after A. split.14 faded out at that first frame, which is the
    boot's black, then the loading triangle; the title came ~2 s after A (`j-02-join-01..06`,
    `m-01-rejoin-02.jpg` mid-fade with "Joining..."), hence the RevealGate above (after
    split.14, host-tested only). Player 2's title and file select `j-03-p2-title.jpg`,
    `j-07-p2.jpg`. Player 1: 60.00 fps (GPU 14.7 ms, busy 5.7) before the join, 59.99 (min
    59.94; 15.6, 7.9) with player 2 at the title, 60.00 (14.7, 4.9) after the leave. − held:
    "Leaving" bar `n-01-leave-progress.jpg`; covered and closed 0.3-0.4 s after the 2 s hold
    (instance closed in 4.8 and 8.8 ms on its thread), panel back `k-03-panel-back.jpg`; leave,
    rejoin and leave again each worked; the link's "P1/P2 joined" came back at the rejoin.
  - *Leave:* − held 2 s on player 2's controller (a lone right Joy-Con has only +: + held 2 s),
    with a "Leaving" bar after 0.25 s, or L3+R3 > Game > Split screen > Player 2 leaves (the tab
    shows player 2's state). For 6 s after each join a pill "Hold (−) to leave" (split.14: "(−) Hold to leave")
    shows at the bottom of player 2's half. The panel fades in over 0.35 s, then instance 2's thread stops
    after its refresh and closes the instance itself (save writer drained; `join N: instance 2
    closed in X ms heap_arena_mb=`), the render thread forgets its frames (scheduler, snapshot,
    pinned copies) and releases its HUD's textures, and only then do player 2 (its LAN session
    leaves the link) and player 1's link end (`LanMultiplayer::Unlink`: Wi-Fi play back). Player
    2's captured copy save (`p2file=active`) is made again at each join; player 1's files are never written.
  - Each join's view numbers its completions from its own base (2^40 + (join − 1)·2^36), so copy
    versions an earlier join left in the renderer are never hit. `LanMultiplayer::Link` now
    leaves and closes any session before replacing its transport (the old session sent through
    the transport it replaced).
  - *Before player 2 joins: full screen*: done by drop-in (below, 11/30).
  - Headless and scripted input (`input=idle|menu|save`) boot with the game as before (no panel).
  - logs/splitscreen_probe.txt (now the session's writer, each join's runner appending): `join
    panel:`, `pad=1: player 1 is in gameplay`, `join N: player 2 joins`, `first frame X s after
    A`, `player 2 plays`, `player 2 leaves (held - 2 s|menu)`, `instance 2 closing`, the runner's
    `end` and `closed` lines, `closed; the join panel waits again`.
  - Tests: `oot3d_splitscreen_probe_tests` (TestJoinPhases: fresh press, hand-off, reveal, leave
    hold and its reset, rejoin; TestJoinMenuLeaveAndFailure: failed boot, menu leave, cancelled
    boot; TestJoinLayout: centred prompt, glyph between the words, label above, hint below,
    shrunk to fit a narrow half); guards in `test_bug_guards.py`.
- **Split screen's HUD at the half's scale (11/30, SariaUI, fill=tall/zoom).** The user (split.13):
  the pause pages cut off on the left, the item icons outside their bubbles, the HUD and D-pad
  small. Seen on the console (`runs/splithud/a-01-idle.jpg`, `b-05-pause-b.jpg`): the game's HUD
  and pause views went on the 400-unit placed-UI canvas (1.6 px a unit, 168 px down, SariaUI's
  16:9 parts past the 400 units clipped) while the host HUD took the 16:9 width at 1.5 px a unit
  from the top; player 2 had no hearts, magic, rupees or counts (its renderer lacked SariaUI's
  styled textures: "UI semantic is not a native localized texture"); player 1's pause prompts
  were placed on the whole window and ran into player 2's half.
  - One HUD canvas per half (`Fast::Oot3d::PlanSplitHudCanvas`): a full-height screen's scale
    where the half's width allows, else 320 units across (the longest heart row and the button
    diamond still apart): 2 px a unit, 320x360 units in a 640x720 half, centred on the native
    (200,120). The player's layout moves its corners there through SariaUI's own padding
    (`SplitHalfUserLayout`, `Padding` now float), so the game's parts (bubbles, A, minimap,
    timer) and ours move alike. Player 1's layout follows the halves (`UpdateSplitHudLayout`,
    placed or not); player 2's is always the half's.
  - deko3d (`PlanPicaSplitHudView`): the HUD view (0x0042B9F4) at that scale about the middle,
    its projection widened to reach the corners (`WidenGlProjectionView`); SariaUI's pause view
    (return 0x00300560) fits the 16:9 width whole. The host HUD lands on the same canvas
    (`PlaceSariaHudOnSplitHalf`); the pause prompts take player 1's half.
  - Single Screen (SariaUI off) is unchanged: its HUD and pages stay whole and aligned on the
    640x384 canvas (`runs/splithud/grid-c.jpg`), at 1.6 px a unit.
  - Tests: `oot3d_saria_hud_tests` (TestSplitHalf), `oot3d_deko3d_backend_tests` (HUD and pause
    views, projection rows).
- **Split screen with english merged (11/30, split.15).** `splitscreen` merged `split-hud` and
  `english` (SariaUI screens, D-pad at Single Screen's size, pause buttons, LAN, virtual stick).
  Player 2's TopScreen input step (`UpdateTopScreenGuestInput`, shared with player 1) leaves the
  D-pad to SariaUI's song list as english's inline copy did; the SariaUI prompts' area
  (`SariaPromptArea`: player 1's half in split screen) also places the song list's vignette.
  - *Player 2's PICA composition:* its game-drawn SariaUI bubbles, A "Check" and B were missing
    (shud.1): its HUD draws carried no composition (no tracker, domain Unknown), so the renderer
    could not tell SariaUI's HUD view (source pc 0x0042B9F4) and drew them on the old 400-unit
    canvas, above the half. Player 2 now runs player 1's `pica_composition` hooks (existing gates,
    no new sites) with its own `Oot3dNativePicaCompositionTracker`;
    `NativeHeadlessInstanceConfig::PicaCompositionDomain/Provider` reach its host as player 1's
    setup does. The domain is Unknown at each refresh and Ui from its HUD phase.
    `SplitScreenUiComposition` hands the renderer its UI spans only: the world effects
    (per-pixel lighting, shadows, grass) follow player 1's scene, so player 2's world stays
    unattributed as before.
  - *The item preview* (the red X on the Items page) drew larger and further right: it is a scene
    model, at the scene's scale in the half (zoom: 240 rows over 720 px, 3 px a unit; tall: 400
    units across, 1.6) while the page fits the half's 16:9 width (1.5). `PreviewMatrix` scales
    its view-space offset and size by page over scene (`SetPreviewViewScale`: 0.5 in zoom, 0.9375
    in tall at 640x720, 1 in letterbox and full screen).
  - *"GPU 14.7 ms before the join":* dkperf's `gpu_ms` is `busy_ms` plus `acquire_wait_ms` (the
    GPU waiting for the next swapchain image at 60 Hz). Every build reads 14-16 there, Single
    Screen too (`runs/splitscreen/baseline-perf-tail.txt`: 14.95 = busy 7.85 + wait 7.10;
    english hud-delay2: 13.99 = 7.25 + 6.74). The work is `busy_ms`: split.14 before the join
    6.7 (the zoom half draws fewer pixels than full screen's 7.3-7.9), so nothing regressed.
  - Tests: `oot3d_saria_pause_tests` (TestPreviewViewScale).
  - *Console, split.15 (11/30, `split=on p2file=3 input=pad pad=1`, then `input=menu` for player
    1's pages; SariaUI on; `runs/splitmerge/`):* join panel beside player 1 (`j-01-panel.jpg`);
    A: the fade lands on player 2's title, 2.05 s after A (2.15 at the rejoin; `grid-join.jpg`);
    p2file=3's copy reaches all three of player 2's slots (`j-04-p2-after-plus.jpg`). Both HUDs
    alike with SariaUI: bubbles, A "Check", B sword, X/Y/I icons in them, hearts, magic, rupees,
    D-pad (`j-06-p2-game.jpg`, `q-02-game.jpg`). Player 1's Items page whole with its prompts
    and the preview at the reference's place and size (`r-01-p1pause.jpg`, `r-02-...`), Map
    `grid-p1-tabs.jpg`; player 2's Single Screen page whole (`p-01-p2pause.jpg`). − held 2.6 s
    left at the first hold, rejoin and second leave worked (`grid-leave-rejoin.jpg`). Player 1:
    60.00 fps before (busy 5.68 ms, gpu_ms 14.73), 60.00 (min 59.98) with player 2 in Link's
    house (busy 9.07, gpu_ms 15.63), 60.00 after the leave (busy 5.99). Open: each join holds
    the game thread 84-92 ms (split.14: 6.8; now the p2file copy, written and read back there)
    and the rejoin had 86 + 109 ms render hitches; player 2's Single Screen page shows clipped
    bits of its left-side parts at the half's left edge; the SariaUI header title ("…S") is cut
    at player 1's half's left edge; the Map page's art spans the half's whole height.
- **Drop-in split screen (11/30, `split-dropin`).** The user: full screen while player 1 plays
  alone, nothing of split screen visible or running; a second controller is offered the join
  with a small note; its A splits the screen live, its leave makes it whole again; the setting
  becomes Drop-in on/off (default on) and player 2's file, both live.
  - *Which controller* (`SplitScreenJoin::Offer`, `oot3d_split_screen_join.h`; superseded by
    "One sideways Joy-Con for player 2; mixed controllers" below): never player 1's.
    Player 1 is SDL's pad 0 (the console's own controls and controller 1 together), so the
    console's controls are always player 1's, and controller 1 is when there are none (docked,
    tabletop) or when it gave any input before player 1 reached gameplay (whoever started the
    game with it; forgotten when it disconnects). The first other connected controller, from 1
    up, is offered once player 1 is in gameplay (the title and file select are player 1's). While
    controller 1 is offered to or played by player 2, player 1 reads the console's own controls
    alone (`PlayerOneHandheldOnly`, the npad PadOverride pad=1 used), and the join is decided
    before player 1's pad each frame, so its A never reaches player 1. Consequence: on a Lite,
    a controller paired mid-game to play player 1 alone is offered, not player 1's (turn drop-in
    off, or start the game with it). `SplitScreenSeats::Poll` (game thread) looks at the
    connections four times a second (`hidGetNpadStyleSet`, shared memory) and reads only the
    watched controllers' buttons each frame (the offered one; controller 1 before gameplay).
    `pad=N` (test word) pins the offer; `pad=1` is the sys-autopilot test mode: its virtual
    controller (controller 1 on the Lite) plays player 1 through the title and file select and
    is offered once player 1 is in gameplay.
  - *The toast:* "Player 2: press (A) to join" in a dark pill at the bottom centre, its bottom
    edge above the rupee row (206 of 240 HUD units) and at most 32% of the width: clear of every
    HUD element, SariaUI's and Single Screen's, with or without the minimap (it was at the top
    centre, over SariaUI's B, english.9), our font, the round A glyph (`LayoutToast`); in 0.25 s, 5 s, out
    0.6 s; shown again by any press of that controller and at each new offer (connect, after a
    leave); not over the settings menu. A on it joins whether shown or not (a fresh press).
  - *Live layout change* (`LayoutDip`): a 0.12 s dip to black, the layout changed at the
    darkest, held 0.07 s, back over 0.2 s. The game thread's layout (`splitHalves`) is captured
    by each frame's begin, which sets the three scanout regions or takes them away
    (`ApplySplitScreenRegions`). deko3d: `SetPicaScanoutRegion` plans the namespace's top-screen
    shape (`PlanPicaTopShape`: none for full screen, the 3DS's 5:3 with the half's canvas for
    zoom) and `PicaTargets::SetTopShape` drops its top-screen targets made in another shape
    (memory retired until the frames in flight are done, as display images are); the next draw
    makes each again, cleared, in the new shape. Everything else already followed
    `splitRegionsPlaced` (player 1's frustum, SariaUI HUD canvas and preview scale, touch
    targets, LAN names, pause prompts). Player 2's frames are replayed only once the halves are
    set. logs/splitscreen_probe.txt: `layout full screen -> halves: targets dropped in X ms at
    the frame begin; next frame Y ms, longest of the next 6 Z ms`.
  - *Leaving:* − held 2 s, the menu's Player 2 leaves, drop-in turned off, or player 2's
    controller gone for 10 s. Decision for a disconnect: player 2's game goes on with nothing
    held under a "Controller disconnected / Reconnect it, or player 2 leaves in N s" notice;
    back within 10 s they play on, else they leave and player 1 is in full screen again. Chosen
    over an open-ended pause: a Bluetooth drop or a battery swap shouldn't throw player 2's
    unsaved progress away, and a friend who took the controller home shouldn't leave player 1
    in half a screen until they find the menu; a real pause would need instance 2's clock and
    its in-process LAN session stopped (the link would time out anyway).
  - *Zero cost alone:* no instance, link, split log file or view until a join; the halves and
    their draw paths only between a join and the leave's end; drop-in off reads no controller.
    With drop-in on and nobody joined: four style-set reads a second and one npad read a frame
    for the offered controller, one clock read per frame begin.
  - *The setting:* L3+R3 > Game > Split screen: "Drop-in split screen" (split=, default on; no
    file = on) and "Player 2's file" (p2file=), both stored in `SplitScreenJoin::Control` at
    once (off: nothing is offered, a player 2 leaves; the file at the next join) and written to
    config/split_screen. fill=, link=, controllers= are hidden words the panel keeps; the
    "Applies at the next start" path is gone. Headless and scripted input (test words) still
    boot with the game in the halves. Its description also says how the halves are filled (tall,
    zooming in Link's house and the other small houses and shops as the room loads).
  - Tests: `oot3d_splitscreen_probe_tests` (TestJoinDisconnectAndOff, TestOffer, TestLayoutDip,
    TestToastLayout, TestSettingText, TestOptions), `oot3d_deko3d_backend_tests`
    (TestSplitScreenFill: PlanPicaTopShape); guards in `test_bug_guards.py`.
  - *The join's link step (split-int.1, 11/30):* `join N: player 2 joins (game thread ...)` was
    44.5/41.7 ms (link 41.4/38.9) against split.16's 8.9/7.8 (link 6.0/5.0); the split-dropin build
    had 42.5/40.3. The link step's code is the same in both: player 1's `Link` (its Wi-Fi session
    left: none in these runs, `Tick` drops an idle one) and player 2's `LanMultiplayer`, whose
    constructor read `config/lan_name`, `lan_last_host`, `lan_known_hosts` (none on the console)
    and the console's nickname (setsys). What changed is the SD card traffic around it: drop-in
    writes `join N: controller N pressed A; the screen splits` just before, so the split log's
    writer (open, append, close) and the game log's thread write to the SD card as those reads
    run, and (inferred, not timed on the console) the reads wait behind them. split.16 wrote
    nothing at that moment (link 5-6 ms); its one join made at start-up, among the boot's SD
    reads, also took 29.9 ms. Fix: player 2's session is
    `LanMultiplayer::CreateLinked` (linked for its whole life, Unlink does nothing): it never
    plays over Wi-Fi, so it reads no settings at all: no SD access and no system call on the game
    thread at the join. Player 1's link (Wi-Fi session left first), the link's pause-free clock
    and the rejoin's reused port are unchanged. Test: `oot3d_lan_multiplayer_tests` (player 2
    linked as P2 reading none of a config folder player 1 reads, both connected through `Tick`,
    a second join after the leave, no settings file written).
- **One sideways Joy-Con for player 2; mixed controllers (11/30, `lone-joycon`).** The user (a
  Lite): one right Joy-Con held sideways as player 2 "wasn't working". Cause: the code switched a
  Joy-Con to single assignment only with `controllers=joycons`; in the default dual assignment HOS
  puts a Joy-Con without its partner on its own controller number with the pair's style
  (`NpadJoyDual`, attribute `IsRightConnected` or `IsLeftConnected` alone), so `SplitScreenNpad`
  read it upright: a right Joy-Con's stick was the camera (stick 1), stick 0 was zero, Link
  could not move. SDL already makes the supported style set `NpadStandard` (JoyLeft/JoyRight
  included) and the hold type horizontal at its init. HOS does not rotate a lone Joy-Con's
  buttons or stick in either mode (libnx issue #206); `MapSidewaysJoyCon` does.
  - *Reading (`SplitScreenNpad`):* a lone Joy-Con is read sideways whether HOS reports it as
    `NpadJoyLeft/Right` (single) or as a one-sided `NpadJoyDual` in dual assignment
    (`hidGetNpadJoyAssignment`, `padGetAttributes`): its join button is the sideways right-hand
    one (the toast's glyph), the L3 layer its stick click, leave + held on a right one, the menu
    stick click + its +/−.
  - *Switching (`SplitScreenJoin::LoneJoyCons`, `SplitScreenSeats::Poll`):* a one-sided dual
    number that may join (nobody plays; controller 1 only beside the console's own controls) is
    switched to single assignment (`hidSetNpadJoyAssignmentModeSingle` with its own side, so it
    stays on its number) on a fresh button press (a stick tilt is not one) after 1.5 s alone.
    Not on connect: a pair connects one side a moment before the other, and switched at once it
    would be two players; until then its other side connecting makes it the pair (one
    controller, A, D-pad, R/L). While it waits its buttons join nothing; the switching press
    joins when it is the join button. A switched number goes back to dual when its Joy-Con
    disconnects (a pair connecting there later stays a pair), when drop-in is turned off and
    when the seats go (game exit); nothing is merged (none was a pair). A lone side switched and
    then its partner connecting: the partner lands on another number as a second lone Joy-Con.
    The seats set the hold type horizontal from the start and put the previous one back.
    `logs/splitscreen_probe.txt`: `controller N: a lone right Joy-Con used alone; single
    assignment, held sideways (rc=0x0)`, `controller N: dual assignment again`.
  - *Every connected controller may join (`Offer`):* before, only the first connected one was
    offered (a Pro Controller on 1 and a Joy-Con on 2: the Joy-Con's press did nothing). Now each
    candidate's join button is read and the first fresh press joins (`Offer::Joining`; the same
    frame: the lowest number); the toast pictures the join button of the candidate that last
    pressed anything, else the lowest one's. Once player 2 plays the others are not read (two
    players) and controller 1, unless player 1's, stays away from player 1.
  - *Player 1's controller (`Offer::PlayerOne`, `ResolvePlayerOneControls`):* the first full
    controller (Pro Controller, a pair) pressed on the title or file select, whatever its number,
    never offered; forgotten when it disconnects. A lone Joy-Con is player 1's only on a console
    without its own controls and until a full controller is pressed there (single player on one
    sideways Joy-Con is not built). Controller 1: SDL's pad 0 as before; another number: player 1
    reads that npad and the console's own controls (the session's pad override); controller 1
    kept from player 1 (a candidate, player 2's, a lone Joy-Con, the one that just left): the
    console's own controls alone. Only while drop-in is on (the seats read the controllers).
  - Tests: `oot3d_splitscreen_probe_tests` (TestLoneJoyCons: staggered pair, lone side after
    1.5 s, held/stick presses, second lone Joy-Con, disconnect/reconnect, release; TestOfferMixes:
    Pro 1 + Joy-Con 2 either first, same frame, held presses, menu, pair 1 + Joy-Con 3, the
    loser not read and kept from player 1; TestPlayerOneController: Pro 2 + Joy-Con 1 on a Lite
    and docked, pair 1 + Joy-Con 2, Lite + Joy-Con, docked Joy-Con then Pro; TestOffer,
    TestLeftPad); guards in `test_bug_guards.py`. Not run on the console: sys-autopilot cannot
    emulate a Joy-Con and `joycon_test` bypasses HID.
  - *By hand (the user):* (1) Lite, one right Joy-Con: it is offered with the sideways glyph;
    wait 2 s, press the sideways right-hand button (may take two presses), player 2 joins;
    Link moves with the stick, SL/SR are L/R, stick click + buttons the shift layer, + held
    leaves, stick click + + the menu; the log shows the single-assignment line. (2) A pair
    connected (both sides within a second, no press in between): one controller, A joins, D-pad
    and R/L work. (3) Pro Controller or pair used on the title + one Joy-Con: player 1 plays with
    the Pro/pair whatever its number, the Joy-Con joins as player 2, the Pro's presses never
    reach player 2. (4) Pro + Joy-Con both offered: either one's join press joins; the other is
    then ignored. (5) Disconnect the switched Joy-Con and reconnect the pair: still one
    controller. (6) Quit the game: the HOME menu's controller screen shows the Joy-Cons as before.
- **Player 1's controls through doors; player 1's controller's sticks (12/01, `p1-routing`).**
  Found tracing the english.11 split test (player 1 walked out of Link's house while the agent
  sent player 2 only −, D-pad down and L3: not routed input, see below).
  - *Doors:* `Offer` took "player 1 in gameplay" from the view each frame (`InNativeGameplay`),
    which a scene change's frames fail (no state between two states, the new PlayState before
    its scene). Each door was the title again for a few frames: the candidates dropped (the
    toast came back after it), controller 1 reached player 1 (SDL's pad 0), and a press or a
    tilt on a waiting controller then made it player 1's for good (never offered again; it
    played player 1). Now the session keeps the answer through those frames
    (`StaysInNativeGameplay`, `BetweenNativeScenes`): only the title and file select are
    before gameplay. Also pad=1 (before the join).
  - *Sticks:* player 1's npad (another number than 1: the handheld with that controller) was
    one libnx pad, whose `padUpdate` keeps the handheld's stick unless it rests at exactly
    (0, 0); a Lite's never does (`oot3d_switch_sticks.h`). A Pro Controller or pair on 2 used on
    the title pressed buttons but never moved Link or the camera. `SplitScreenNpad` reads the
    two apart for the sticks, each from the larger deflection (`MergeSwitchSticks`).
  - *The english.11 walk:* after the join player 1 reads the handheld alone (code: `away` holds
    controller 1, `PlayerOneHandheldOnly`); the same choice before lone-joycon kept 15 s of stick
    on controller 1 from player 1 (int.3) and the same taps (english.9); the taps sent (−, D-pad
    down twice, L3) hold no movement, yet player 1 walked out of the house and down the ladder, as
    in int.2 with only A taps. The walk came from the console's own controls or outside the input
    path.
  - Tests: `oot3d_splitscreen_probe_tests` TestPlayerOneAcrossScenes (the view sequence; Lite +
    lone Joy-Con, Pro 2 used on the title + Joy-Con 1 with the Lite's resting stick, Lite + Pro
    never used on the title pressed at a door, pad=1); guards in `test_bug_guards.py`.
- **Tall as the default fill (11/30, `oot3d_splitscreen_probe.h` `kSplitScreenZoomScenes`,
  `SplitScreenFillFollower`).** The user's decision after the tall survey
  (`~/workshop-OOT/runs/tall-survey/README-table.md`, 93 spots): `fill=tall` is the default, and
  in the ten rooms modelled only inside the 3DS's vertical view a half shows `zoom` instead:
  scenes 52 Link's house, 39 Twins' house, 40 Mido's house, 41 Saria's house, 50 Bombchu shop,
  47 Zora shop, 45 Kokiri shop, 51 Happy Mask shop, 38 Know-It-All brothers' house, 46 Goron shop
  (the survey's other minor-gap rooms stay tall). No separate Auto word: `fill=zoom` and
  `fill=letterbox` are unchanged and apply everywhere.
  - *Per player, at scene load only:* each half follows its own player's scene id, already read
    each frame (player 1: `PublishNativeSceneView`'s snapshot on the game thread; player 2: the
    runner's `ReadGuestView` after each refresh, now passed to `AfterRefresh`). The fill changes
    only when a new scene id appears (a scene load, the picture black from the transition); the
    same id again or no scene (between game states) never changes it, so nothing switches
    mid-scene and there is no per-frame cost beyond one compare. A change sets that player's
    frustum (player 1: `UpdateScenePresentation`; player 2: its hook's presentation, its game's
    own frustum and FOV in a zoom room as with `fill=zoom`), its SariaUI item preview scale, its
    LAN tags' placement, and the next frame begin's scanout region for that half only
    (`ApplySplitScreenRegions` takes each half's fill; `SetPicaScanoutRegion` remakes that
    namespace's top-screen targets at their next draw).
  - *Existing settings:* a config/split_screen without `fill=` (every file the panel wrote: it
    writes only split= and p2file=) now reads as tall; a hand-written `fill=zoom` or
    `fill=letterbox` stays as chosen and the panel's rewrite keeps it.
  - Tests: `oot3d_splitscreen_probe_tests` (TestTallFill: the list, the decision per fill, an
    existing file with and without `fill=`, two players' followers switching only at a new scene;
    TestOptions' default). Console: not yet (int.2).
- **Player 2's gyro aim (12/01, `p2gyro`).** Player 2 aimed with its stick only: its input
  (`SplitScreenPlayerTwo::ReadPad`) gave `MapNativeControlInput` a virtual motion state and no
  motion, and the six-axis provider read player 1's npads (No1 and the handheld) alone.
  - *Its sensor (`SwitchPlayerTwoMotion`, `oot3d_switch_motion.h`), on its thread:* made at the join
    with player 2's controller number; each input picks the sensor from what `SplitScreenNpad`
    read (`SelectPlayerTwoSensor`): a Pro Controller's (`NpadFullKey`), of a pair with both
    Joy-Cons the one of `aim.gyro_joycon` (as player 1's), a lone Joy-Con's own (`NpadJoyLeft/Right`
    in single assignment, or the one side of a pair's style in dual). Its handle is on player 2's
    npad only (`PlayerTwoSensorHandle`: No1 + N - 1, never the handheld; libnx style indices 3, 5
    with left 0 / right 1, 6, 7). Started at the first input of the join, stopped and started
    again when the controller changes (a side gone, single assignment, a disconnect), stopped out
    of focus, when `aim.source` reads no controller motion, when player 2 leaves (`Leaving` as
    the panel starts covering its game, with its rumble) and with its object; restarted when its
    data stalls (at most once a second), as player 1's.
  - *Sideways (`SwitchSixAxisHeldSideways`):* HID reports a Joy-Con's six-axis in its upright
    frame (as in a pair), so a lone one held sideways would aim a quarter turn off. Its vectors
    are turned as `MapSidewaysJoyCon` turns its stick (rail up, stick on the left): left
    `(x, y, z) -> (-y, x, z)`, right `(x, y, z) -> (y, -x, z)`, the same proper rotation for the
    accelerometer and the gyroscope, before the 3DS conversion. The turn follows how the
    controller is read (`joycon_test` included). Assumption to check by hand: HOS does not turn
    a single-assignment Joy-Con's sensor for the horizontal hold either (it does not turn its
    buttons or stick, libnx issue #206). If a lone Joy-Con aims a quarter turn off (pitching it up
    aims sideways), HOS turned it already and the turn must then be dropped for `JoyLeft/JoyRight`
    (`SelectPlayerTwoSensor`'s Sideways).
  - *Settings:* player 1's `aim.source` (gyro on/off), sensitivity, `aim.invert_x`/`invert_y` and
    `aim.gyro_joycon`; not player 1's calibration (the gyro bias measured on player 1's controller
    would be wrong for another; player 2 has no calibration of its own). Automatic aim keeps its owner on a
    sensor change (`VirtualMotionState::ResetSensor`), as player 1's.
  - *Routing:* player 1's never reads player 2's controller (b2cdac2c: with controller 1 kept from
    player 1, its sensor is the handheld's alone, `PlayerOneMotionDevices`); player 2's never reads
    player 1's (its handle is on its own npad). With player 1 on a controller other than 1 (the
    pad override) player 1's gyro stays the handheld's, as before.
  - *Log:* `motion: player 2 sensor=<fullkey|joy-dual-left|joy-dual-right|joy-left|joy-right> ready
    (controller N, held upright|sideways: left Joy-Con|sideways: right Joy-Con)` at the join and
    each change; `... start failed rc=0x..`, `... stopped (<why>)`, `... restarted (its data
    stopped)`, `motion: player 2 sensor=none (<why>)` (`SwitchPlayerTwoMotionLine`).
  - Tests: `oot3d_switch_motion_tests` (TestSidewaysJoyCon: both sides against the hold's frame and
    `MapSidewaysJoyCon`'s stick, one rotation for both sensors, aiming up/left as a Pro
    Controller, the accumulator's turn; TestPlayerTwoSensor: each style and side, the handles on
    player 2's npad only, player 1 on the handheld while controller 1 is player 2's;
    TestPlayerTwoMotionLine); guards in `test_bug_guards.py`. Console: not run (sys-autopilot has no
    six-axis sensor and cannot emulate a Joy-Con).
  - *By hand (the user; split screen, `aim.source` automatic, slingshot or bow in first person):*
    (1) one Joy-Con held sideways, a left one and a right one: pitching it up as a Pro Controller
    (the rail edge rising) aims up, turning it left aims left; (2) a Pro
    Controller or pair as player 2 aims upright; (3) tilting player 1's controls never moves
    player 2's aim and the reverse (player 2 on controller 1 too); (4) `aim.invert_y` and the
    sensitivity change both players; (5) leave and rejoin on another controller: `stopped (player
    2 leaves)`, then a new `ready` line for the new controller.
- **Player 2's half at 60 FPS (12/01, `splitperf`, `oot3d_split_view_cadence.h`).** The user (0.2.9):
  player 2 runs at a lower FPS than player 1.
  - *Cause, from the console logs (english.9, int.2):* player 2's game keeps its pace: its thread
    runs 59.8-60.2 refreshes/s on core 1 (`late=0 skipped=0` outside loads; 50-74% of core 1, the
    plan worker 10-11% more) and closes 30 frames/s (`frame_hz` 29.8-30.2, `dropped=0`), exactly
    as player 1's game (30 steps/s). Player 1's half presents 60 pictures/s (fps60: each step's
    frame and an interpolated in-between frame, `present_1=150`, `interp_dropped=0`); player 2's
    showed each closed frame once and then the same picture (`split_view frames=75 repeats=75` in
    every 150-present window): 30 beside 60. Neither the core, the priority, the plan worker, the
    in-process link, the GPU (busy 7.3-11 ms of 16.7, `gpu_mhz=461`) nor the 60 Hz refresh
    schedule limited it; the view had no in-between frames.
  - *Fix:* with player 1's in-between frames on (fps60, x2), player 2's frames go through the
    same delayed presentation (`PresentSplitViewDelayed`, render thread): a new frame shows the
    pair's previous frame exactly (alpha 0), the next present the pair at 1/2, each a replay in
    the view's namespace (its own `Oot3dPicaPreparedVisualTransition` and continuity tracker,
    player 1's transition options); a pair that is not continuous (scene change, first frame)
    shows the new frame as it is. The in-between frame shows the step image again where player
    1's would (cadence locked at 30, governor at `dropped`) and while player 2's pause page is up
    (`SplitScreenPlayerTwo::PausePageUp`, read after each closed frame on its thread, as
    `ResolveTopScreenMenuHold`). Its two frames' copy versions are pinned with player 1's. At 30
    FPS nothing changes. Player 2's picture is now one step behind its game, as player 1's.
    perf.txt `split_view:` adds `in_betweens=` and `held=`.
  - *Resolution while split:* each half is 640x720 at scale 3 (fill=tall, 1:1 on the screen;
    half of player 1's full-screen pixels), both share the DRS scale. Split screen now takes
    Resolution at 60 FPS as Dynamic (`EffectiveResolutionSixty`, `EnsureInterpolationPacing`):
    under Full, a pair with both halves' in-between frames that would not fit would drop player
    1's in-between frames (and so player 2's); Dynamic steps both halves' scale down instead (the
    deko3d controller: down past 30.7 ms a pair, up when the next level fits 27.3) and upscales.
    A split and its end begin at the top scale and leave the 60 FPS scale memory alone; Full
    again when player 2 leaves. No setting.
  - Tests: `oot3d_splitscreen_probe_tests` TestViewCadence (60 pictures/s from 30 frames, held,
    discontinuities, the effective mode); guards "player 2's half ran at 30" and "split screen
    ... Dynamic".
- **Player 2's core 1 freed: `config/offload_split` (12/01, `splitcores`).** With both players
  in Kokiri Forest (splitperf2, 0.2.9, standard clocks): ~29 fps, player 2's game thread at 41 Hz
  (should be 60) with 87% of core 1, 22.9 ms per refresh, p95 44 ms; its window lines showed
  `plan_ms` ~1040 per 5 s (~5 ms per refresh, 21% of core 1): the instance's thread built its
  view's plans and decoded their new textures serially. The audio threads (0x2B, ~2.8%) preempted
  it on core 1. Core 0 runs the game thread alone (every pthread goes through the
  `pthread_create` wrap, SDL's included; nothing else has core 0 in its mask); core 3 is the
  system's (hbloader's NPDM: cores 0-2).
  - *Change* (`config/offload_split`, absent = on, `0` = the previous placement; desktop
    `TRIAEVUM_OFFLOAD_SPLIT`): the view's plans are deferred placeholders built by a worker of
    their own (`Oot3dPicaDeferredPlanBuilder` with role `split_plan`: core 2 only, 0x2E, below
    the render thread and both games), which also decodes their new textures; the render
    thread resolves the frames it draws (`ResolveOot3dPicaDeferredVisualFrame` in
    `PresentSplitView`; at fps60 the newest pair) and builds what the worker has not reached.
    The frames handed out keep the builder alive (`Frames::Plans`). From player 2's boot to its
    close the audio threads run on core 2 at 0x2B (`ResolveSecondInstancePlacement`,
    `PlaceSwitchThreadsForSecondInstance`; threads placed meanwhile take it too); player 1
    alone is unchanged.

    | Thread | Split before | Split now (`offload_split`) |
    |---|---|---|
    | Player 1's game | 0, 0x2C | same |
    | Player 2's game (`guest_instance`) | 1, 0x2D; plans + decode inline | 1, 0x2D; capture only |
    | Render thread | 2, 0x2D | same; resolves player 2's plans |
    | Player 2's plan worker (`split_plan`) | — | 2, 0x2E |
    | Player 1's plan worker | 1\|2 ideal 1, 0x2E | same |
    | Host audio, SDL audio | 1, 0x2B | 2, 0x2B |
    | Service threads (log, Mesa, loaders…) | 1\|2, 0x3B | same (time-sliced, never preempt) |
  - *Expected* (from the logs, not measured): core 1 loses ~5 ms per refresh of plans and
    decode and ~3% of audio: player 2 at ~16 ms of CPU per refresh instead of ~21, about
    50-58 Hz instead of 41 (its frames ~25-29/s instead of 20.6). Core 2 takes it: render ~38%
    + player 1's worker ~13% + player 2's ~21% + audio ~3% ≈ 75%; where its worker falls
    behind, the render thread builds player 2's plans itself (`plan_render=`). Player 1 stays
    bound by core 0 (~95%).
  - *Measure:* both players in Kokiri Forest, 2-3 min each with `config/offload_split` absent
    and `0`: perf.txt `fps`, `threads:` (`guest_instance_cpu=`, `split_plan_cpu=…@c0:c1:c2`,
    `render_cpu=`, `plan_cpu=…@…`, `audio_cpu=`), `offload_split=`; splitscreen_probe.txt
    windows (`hz=`, `guest_ms_avg/p95=`, `skipped=`, `view: frame_hz= plan_ms= plan_worker=
    plan_render=`), slow refreshes' `cpu_ms=`, slow view presents, audio crackle, "view replay
    failed" lines.
  - Tests: `oot3d_switch_thread_layout_tests` (TestSplitPlan, TestSecondInstanceAudio,
    TestSecondInstanceInvariants), `oot3d_native_offload_tests` (TestParser); guards "player 2's
    game thread ran at 41 Hz", "player 2's frames reach the render thread holding deferred
    placeholders", "the audio threads (0x2B) preempted player 2's game thread".
- **Player 2's draws captured and planned as player 1's (12/01, `splitcpu`,
  `NativeGuestPicaViewOptions`).** The user (0.2.10, Performance mode on) wants split screen faster.
  - *Where player 2's thread goes (splitperf2 `base2`, standard clocks, both in Kokiri Forest):*
    41 refreshes/s on core 1 (needs 60), 87% busy, `guest_ms_avg` 22.9. Every other refresh runs
    a game frame: 39.6 ms (cpu 36.9) = input 0.15 + after 0.23 + dsp 1.41 (mix 0.33, 3.5 frames)
    + vblank 32-38 (the guest, its captures and the plans). The view's `plan_ms` is 1040 per 5 s
    window: 98 µs a draw, ~10 ms of each game frame on that thread. The view was built with every
    default: the per-word list walk, copied draw packets and three-pass texture hashes, callback
    snapshots, and the canonical identity hashed into every plan, while player 1's session runs
    the console paths (`plan_identity=0 plan_in_place=1 list_walk_fast=1 ...`).
  - *Change:* the session gives the view player 1's choices as read at its setup (config kill
    switches included: `offload_capture`, `list_walk_fast`, `vertex_snapshot_fast`,
    `texture_snapshot_fast`, `plan_full_identity`, `plan_copy_build`, `plan_one_lock`,
    `no_texture_predecode`), at construction, before the instance's thread runs (frontend and
    plan builder there, queue at Attach). With `offload_split` (merged with `splitcores`, int29)
    the view's `split_plan` worker builds with those options, parallel with the render thread's
    resolve as player 1's worker (`plan_one_lock`); without it the instance's thread builds them
    serially (no cache mutex). Capture delta stays off for the view: its consumer is its own
    thread, so the replay (`cap_materialize_us` 16-18 on the console) would be added, not moved.
  - *Estimate per player 2 game frame* [INFERENCE from player 1's console fields at 1020 MHz, not
    measured on player 2]: plans −3 to −5.5 ms (identity: −54% host bench, player 1's
    `plan_us_draw` 90-110 → 64-78 on the console); list walk −0.8 ms (~47 K words: 44.5 → 27 ns a
    word, logs20c/logs20f); vertex and texture snapshots and packets −0.5 to −0.7 ms (`cap_vertex_us`,
    `cap_texture_us`, `cap_packet_us`, logs19/20c/base2); lean capture ~−0.2 ms (one 11 KiB copy
    a draw). In all about −4.5 to −7 ms of the ~46 ms its two refreshes take, half that per
    refresh on average.
  - *Looked at and left (below 0.5 ms a refresh):* player 2's DSP mix (0.33 ms a refresh, output
    dropped; the status the guest waits on comes from the same source ticks, so a status-only mix
    would be a new audio path); its HUD and input steps (after 0.23, input 0.15); the in-process
    link; the probe's slow-refresh lines (~20 a second, one snprintf each); moving each plan into
    the accumulator (one 16 KiB copy a draw, ~0.2-0.4 ms a frame); player 1's split-only work
    (`frame_start`, `input` per refresh as alone; `visual_present` 0.25-0.63 ms per host frame
    against 0.02 alone, ~0.3 ms a refresh, cause not traced).
  - *Console check:* `splitscreen_probe.txt` window lines `hz`, `guest_ms_avg`, `guest_ms_p95`,
    `plan_ms` per window and `draws` (µs a draw = plan_ms × 1000 / draws; 98 before), the slow
    refresh lines' `vblank`; perf.txt `guest_instance_cpu`, `fps`, `game_pair_ms`. The image of
    player 2's half must be unchanged.
  - Tests: `oot3d_splitscreen_probe_tests` TestViewOptions (each option applied, the same draws
    through a legacy view and a console-path view); the paths' own exactness tests
    (`oot3d_native_pica_list_walk_tests`, `oot3d_native_capture_delta_tests`,
    `oot3d_native_pica_plan_build_tests`); guard "player 2's draws went through every legacy
    capture and plan path".
- **P2 frame-boundary checks without full statistics (12/05).** The runner now reads
  `NativeGuestPicaView::ReadClosedFrameCount` before/after its refresh instead of two
  full `ReadStats` snapshots. Each read is the existing relaxed atomic counter;
  no plan-pool/worker-queue mutexes or unrelated statistics are collected. Without
  a client, the unused pre-refresh read is skipped. Full diagnostic windows retain
  `ReadStats`. `oot3d_splitscreen_probe_tests` passed and the changed runner compiled
  for Switch. No measured FPS gain or attribution to shop/wall-impact lag is claimed.


### Status as of 2026-10-17 (best version so far)
- PGO (2nd collection) + lean mode + PICA plans on core 1 + render thread on core 2 + audio on its own thread.
- Measured at 30 FPS, 2× scale: 29.9 FPS average, 93% of the time at 30, logic ~11 ms per step.
- Audio without audible glitches (stretch only on real drops; audren buffer 1024). 720p + 60 FPS (`config/fps60`) reaches ~96% GPU.
- Pending: aliasing in generated code and native hot functions (agents in progress, require a new PGO collection);
  other ways to relieve the GPU for 720p/60 (2.5× scale, linear upscaler at 3×, lower anisotropic);
  `config/audio_interpolation` (`sinc`/`cubic`) not yet tested on console; unlock Master Quest.

- Master Quest without beating the game: file `config/unlock_master_quest` (content `0` disables; desktop:
  `TRIAEVUM_UNLOCK_MASTER_QUEST`). The unlock is byte 0 = `0xBE` of `savedata/system.dat`
  (34 bytes, CRC-16/ARC at +0x20); the host returns that byte to the game on read and never writes it to
  disk (`oot3d_native_master_quest_unlock.h`). Saves and system.dat stay intact; without the option everything
  goes back to how it was (the MQ saves, slots 3–5, remain on the card). Not yet tested on console.

Reference measurement (2026-10-16, console, CPU 1785 MHz, render thread on): game logic
costs ~17.5 ms per refresh (~35 ms per game step); the game runs at ~72% speed in heavy
scenes. Goal: ≤ 33 ms per step (real speed at 30 FPS), then 60 FPS via interpolation.

Performance (priority):
1. Validate on console the recompilation with hot/cold split, per-span LDM/STM and folded literals.
2. Native ARM64 VFP (generator option, exact against the ~86 M case oracle) — in progress.
3. PGO with GCC (instrumented build → play → .gcda via FTP → final build) — in preparation.
4. Partial decompilation: lightweight profiler on Switch + hot functions rewritten in native C with
   equivalence testing (overrides) — in progress.
5. "Lean mode": count write generations only on pages relevant to GPU/savestate, remove
   trace/statistics from the hot path.
6. Guest registers in locals: **evaluated and discarded** (2026-10-17). The old `--local-state`
   regressed because it saves/reloads the 15 GPRs on every call and at each of the thousands
   of exits (2× larger code, 318 MB module) and passes lambdas capturing the locals to
   non-inline functions (the locals escape and live on the stack). The new `--promote-registers`
   (exact dirty set per block, shared exit labels, local budget, nothing escapes;
   exact per the differential `run_register_promotion_equivalence.py`) also gets worse on the A57:
   shard 243 with +36% instructions, loads +77% and stores +89% (stack spills 2.4×), because
   with references `state` itself is each register's home and the cold calls of the
   slow memory paths force the locals into callee-saved/stack. It stays off.
7. Mesa glthread (compiled; enable behind config and measure).
8. Fastmem (reservation of the 3DS address space, unchecked access) — big.
9. Long term: deko3d instead of OpenGL/Mesa.

Image (GPU only, no CPU cost; each item behind a file in `config/`):
- Internal resolution 1×/2×/3× — done (`config/resolution_scale`).
- FSR 1 (EASU+RCAS) as upscaler, FXAA/SMAA, anisotropic filtering, sharpening — in progress.
- Interpolation to 60 FPS (`native30_interpolated`) once logic fits in 33 ms.
- Lightweight ambient occlusion only if there's GPU to spare in handheld.

Tools and distribution:
- ccache in builds (installed); use a stronger PC (Ryzen 5 5600G) as the build machine.
- "Forge for Switch": a single script that, from the user's ROM, extracts, adapts, generates the C++,
  compiles with devkitPro and assembles `switch/oot3dre/` (the `.nro` is never distributed).
- Long term: generic 3DS→Switch recompiler combining the function discovery of
  fearkov/3dsrecomp with TriAevum's Switch runtime.

## References and credits

- [coccofresco/TriAevum](https://github.com/coccofresco/TriAevum) — original project (GPL-3.0-or-later);
  [GustavoHenriqueRocha/TriAevum-Switch](https://github.com/GustavoHenriqueRocha/TriAevum-Switch) —
  the Switch port this English fork comes from (branch `deko3d`, base `311d8fd7`). Upstream work
  ported later names its commit in the source (`68d527c6`, `14edc1eb`; save safety `47c00ee2`,
  `699144ae`, `8a5ec74e`, `d6c0b894`; lighting LUT `014e0dee`).
- TopScreen / Single Screen Experience by M-1 — [GameBanana 695893](https://gamebanana.com/mods/695893)
  (CC BY-NC-ND 4.0): layouts and rules reimplemented from its `code.ips`, no code or art copied; the
  player's console downloads it.
- [sa2-nx](https://github.com/ChanseyIsTheBest/sa2-nx) (ChanseyIsTheBest) — code adapted: the 2 MB code
  pages (`sdk/src/ui/switch_code_blocks.cpp`, BSD-3-Clause, from kameo-nx and the Torchlight port's
  findings), the PGO stream dump (`app/src/sa2_pgo.cpp`, GPL-3.0) and the profile summary
  (`tools/pgo_summary.py`, GPL-3.0). Findings only: store cards, the flat dispatch table, the
  fastmem slack, the shard compiler settings.
- [nfsmw-nx](https://github.com/StevensND/nfsmw-nx) (StevensND), [usf4-nx](https://github.com/Thorhax/usf4-nx)
  and [masseffect-nx](https://github.com/nebadasSwifty/masseffect-nx) — findings only: the console PGO
  method, the fastmem window recipe (`guest_memory_switch`), the 460.8 MHz apm configuration, ZCULL
  and thread-placement measurements.
- [zeldaret/oot](https://github.com/zeldaret/oot) (no license) — the N64 landing-roll rule and the
  actor overlay names, behaviour and names only.
- Azahar (GPL-2.0-or-later) — the on-console dump import (`oot3d_rom_import.cpp`) ports TriAevum's
  `ctr_rom.py`/`oot3d_region_assets.py`, which adapt Azahar's NCCH LZSS and RomFS hash; the Switch
  changes to the Azahar audio files are listed in `docs/AZAHAR_AUDIO_PROVENANCE.md`.
- [centollOS/SwitchWaker](https://github.com/centollOS/SwitchWaker) and
  [SwitchWakerHD](https://github.com/centollOS/SwitchWakerHD) — Mesa cache patches,
  thread placement and the Switch performance study that guided several changes.
- [fearkov/3dsrecomp](https://github.com/fearkov/3dsrecomp) — reference for 3DS recompilation techniques.
- [TheMoonPeople/Chronicle PR #205](https://github.com/TheMoonPeople/Chronicle/pull/205) — guard
  pages with `svcSetMemoryPermission` (idea behind `config/guard_alloc`).
- devkitPro/libnx (ISC), deko3d (zlib) and the sys-clk IPC (Beer-Ware): see
  [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- Zelda3drecomp, Azahar, Ship of Harkinian / libultraship, NVIDIA NRI, devkitPro/libnx — via the original project.
