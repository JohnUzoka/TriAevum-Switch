# MM3D Switch port audit

**Run 21.** Run 20 worked on hardware. This revision adds D-pad prompts for Ocarina and Song list, Minus for Gear and a controller-accessible instrument layout. Keep the Run 18 pack. Hardware verification pending.

The SD root is `/switch/mm3d`. Build with `OOT3D_MM3D_BUILD=ON`, whole-AOT product mode off, Vulkan off, and no guest overrides. The generated C++ stays outside the repository at `~/mm3d-switch/cpp`. The PC reference at `~/Downloads/MM3D-PC-Linux` stays read-only. The earlier run notes below are historical.

The initial task 4 build regenerated 19,004 MM3D functions (1,541,302 instructions) into 256 shards. Its historical logs are in `build-switch/mm3d-build-logs/20261225-161401-wB3jk6/`. Run 10 reached title audio and run 11 produced a visible image.

The generated Ninja compile commands include `OOT3D_MM3D_BUILD=1` and contain no `OOT3D_GUEST_OVERRIDES=1`. The build log reaches `[30/31] Building NRO executable target oot3d_native_game_nro` and the script confirmed both output files are non-empty.

The first Switch logs are in `SWITCHTESTINGLOGS/mm3d/`. ROM import completed with the expected USA v1.1 code, ExHeader, and RomFS SHA-256 values. Startup stopped at `manifest_loaded` with `No complete OOT3D menu/message language found in RomFS`. That check expected OoT's `menu/01_US_ENGLISH/...` and `.qm` layout. The supplied MM3D RomFS instead contains English/French/Spanish `layout/US_*` GARs, `message/us/use.gmsg`, `usf.gmsg`, `uss.gmsg`, and matching `menu/daytelop/us-*` assets. `oot3d_game_language.cpp` now checks those observed MM3D paths, and startup logs bracket language detection with its own stages.

The MM3D language adaptation rebuilt on 2026-12-25. The first test bundle omitted the runtime log; later bundles include it. The eighth run records `game_language_detection_started`, `game_languages_detected`, and `process_image_mounted` before reaching `initial_guest_wait`, so the earlier language-detection failure is resolved.

## Evidence from the PC MM3D reference

The import gate is tied to the read-only PC install's USA v1.1 files and ExHeader: guest program ID `0004000000125500`; decompressed `code.bin` is 5,967,872 bytes, SHA-256 `6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d`; `exheader.bin` is 2,048 bytes, SHA-256 `6e90d807a7df5ec16ffd7d46e8039dd0907dfa1deb23c52114312d5088217adf`; `romfs.bin` is 650,424,320 bytes, SHA-256 `7b64a50a303eb4b9ec0939630d5e77b8e89a92ea129ea06f73b67d20a1ec024a`. Cartridge and extracted-input paths both end up checked against those identities. RomFS is hashed during import before the new manifest is accepted.

- `/home/faxxshell/Downloads/MM3D-PC-Linux/setup/TriAevum/tools/mm3d/package/mm3d_setup.py` identifies the MM3D title as `id=mm3d`, `program_id=0004000000125500`. Treat that as an input identity to check against the user's USA v1.1 dump; the title ID by itself does not prove the version.
- The same setup pipeline uses `aot_program.json`, `mm3d_functions.json`, and `code_thumbfree.bin`. The Switch C++ manifest's recorded SHA-256 values for program, selection, and code match these three files. The selected MM3D function list has 19,004 entries, ranging from `0x00100000` through `0x0080AB90`.
- `tools/mm3d/thumb_to_a32.py` keeps Thumb code based at `0x00100000` and emits the converted A32 image at synthetic base `0x00800000`. `work/thumb_map.json` records 938 converted functions and 938 Thumb dispatch aliases; the image is 43,940 bytes. For example, Thumb entry `0x00100048` has callable alias `0x00100049` and converted target `0x00800000`. The Switch generator already emits an `ExecuteAlias_...` entry that dispatches this alias to the generated C++ body at the synthetic target. The Switch execution plan is to map the original code according to MM3D's ExHeader and keep the synthetic conversion in generated C++ dispatch; it does not add an unverified `0x00800000` guest memory segment. `code_thumbfree.bin` stays a build input and is not needed on the SD card.
- `mm3d_setup.py` passes an executable size of `0x51d000` to the MM3D structural-program builder. This is a PC pipeline input, not a replacement for reading the Switch process segments from MM3D's own ExHeader.
- The PC implementation has MM3D-specific code such as `mm3d_hud_buttons.h`, `mm3d_f1_panels.h`, and `mm3d_cheats.h`. Its title builder compiles a title plugin through the shared PC runtime. That is evidence that the PC runtime has explicit MM3D adaptations; it does not establish that this Switch runtime's OoT-addressed UI hooks are compatible.

The initial audit approved no MM3D guest hooks. Run 16 verifies four MM3D input sites separately, as documented below. The task 4 MM3D build returns an empty OoT block-hook list, clears block-entry callbacks, and routes the native-block callback only to generated whole-AOT code. It also skips the second-player instance, whose independent callbacks install fixed PCs. Before any address-specific hook is enabled later, verify its instruction bytes, containing block, register/stack contract, and resume/call targets against the MM3D USA v1.1 code image and PC conversion map.

## Findings

| Item and files | What it does now | Dangerous if left on for MM3D? | Decision |
|---|---|---|---|
| **Guest overrides:** `CMake/oot3d/native_runtime.cmake`; `oot3d_native_a32_window_setup.cpp` | The normal OoT rebuild still defines its override macro. With `OOT3D_MM3D_BUILD=ON`, the CMake path omits that define and setup forces the runtime override switch off, regardless of config sentinels. | **Yes if enabled:** the compiled override table and generated call sites are OoT-specific. | **Disabled for MM3D.** The MM3D generator remains without `--guest-overrides`. |
| **Always-installed and optional fixed-PC hooks:** `oot3d_native_block_entry_hooks.cpp`; `oot3d_native_a32_window_setup.cpp`; `oot3d_native_a32_candidate_dispatch.cpp`; `oot3d_native_a32_window.cpp` | The regular OoT target installs hook groups, a projection block-entry callback, and native candidate paths. The MM3D target returns no hook PCs, installs no block-entry callback, routes the candidate callback only to generated whole-AOT code, and does not create the secondary player instance. | **Yes if any OoT callback runs:** it can read or write MM3D state based on a numeric PC collision. | **Disabled for MM3D.** Any future hook needs instruction and calling-convention verification against the exact dump. |
| **PICA composition and lighting hook set:** `oot3d_native_pica_composition.{h,cpp}`; `oot3d_native_a32_lighting.h`; wiring in `oot3d_native_a32_window_setup.cpp` | Collects a fixed set of guest PCs and applies OoT-oriented native PICA composition/lighting work. It is added outside the optional TopScreen/SariaUI groups. | **Yes.** The hook PCs and their meaning come from OoT code. Renderer-side PICA decoding is separate and can remain available without applying these guest callbacks. | **Disable the hook set for bring-up; adapt only after MM3D instruction and draw-path evidence.** Keep the low-level PICA command/state renderer. |
| **Guest profiling/code-range assumptions:** `oot3d_native_a32_window_setup.cpp`; `oot3d_native_compiled_functions.cpp` | Guest and actor profilers have fixed OoT assumptions. MM3D startup disables guest profile/spike, actor profile, indirect profile, all-block tracing, and extended diagnostics. | **Yes if active:** reported ranges and hooks would describe OoT. | **Disabled for first bring-up.** Revisit after the base process runs. |
| **Literal-fold exclusions in the C++ generator:** `tools/oot3d/native_a32_runtime/whole_aot_cpp.py` (`HOST_WRITTEN_TEXT_RANGES`) | Prevents folding literal loads at eight OoT code addresses that OoT host hooks rewrite. | **Low direct correctness risk, possible performance cost.** Excluding a literal from folding keeps a memory read; it does not inject the OoT write. But the addresses and their reason are OoT-specific. | **Adapt after checking MM3D writes.** Keep the exclusions only if the MM3D runtime writes those exact code words; otherwise remove them for the MM3D generation. Do not infer writes from address overlap. |
| **ROM import and revision validation:** `oot3d_switch_rom_import.cpp`; `oot3d_rom_import.{h,cpp}` | Under `OOT3D_MM3D_BUILD`, the only accepted revision is program ID `0004000000125500` plus exact decompressed code, ExHeader, and RomFS hashes/sizes verified against the read-only PC USA v1.1 installation. The recipe is copy-only; no OoT USA-to-EUR asset adaptation runs. Source RomFS is hashed during import and output files are rechecked. | **Yes if identity validation is removed or incomplete:** a wrong revision could produce invalid code/data or a misleading manifest. | **Adapted with exact identity checks.** Unsupported revisions remain rejected. |
| **Process image manifest and A32 setup:** `build_process_manifest.py`; `oot3d_native_a32_process_image.{h,cpp}`; `oot3d_native_a32_window_setup.cpp`; `oot3d_rom_import.cpp` | Import writes a standard process manifest from the verified MM3D ExHeader and source code. The normal image remains at its ExHeader-described addresses. Converted Thumb bodies are reached through generated C++ aliases derived from the PC converter map. | **A guessed extra segment would be dangerous.** We have not verified a Switch guest-memory contract that requires bytes at `0x00800000`. | **Keep the ordinary ExHeader segment layout and use generated dispatch aliases.** No new fixed address or guest mapping is guessed. |
| **Title/app identity:** `CMake/oot3d/game.cmake`; `oot3d_native_game_bootstrap.cpp`; `oot3d_rom_import.cpp` | NACP and NRO name identify MM3D. MM3D startup forces its own application/config identity, manifest, resource root, controls config, save directory, and renderer cache under `/switch/mm3d`. The MM3D revision gate uses guest ProgramId `0004000000125500`; it does not confuse this with the Switch NRO's `svcGetInfo` ProgramId. The TopScreen import is skipped. | **Yes if paths or guest identity fall back to OoT.** | **Adapted and isolated.** The exact imported game fingerprint still gates entry. |
| **Install, config, save, cache, and log paths:** `scripts/switch/stage-product.sh`; `oot3d_native_game.cpp`; `oot3d_native_status_file.h`; `oot3d_hang_watchdog.cpp`; `oot3d_romfs_mods.cpp`; `oot3d_switch_rom_import.cpp`; `oot3d_switch_topscreen_import.cpp`; `oot3d_update_release.{h,cpp}`; `oot3d_whole_aot_gcov.h`; `CMake/oot3d/native_runtime.cmake` | Runtime reads and writes, SD install staging, ROM import, save/config/log/cache/PGO paths, updater state, and package NRO path use `sdmc:/switch/mm3d`. MM3D startup forces its own paths even if a forwarder supplies different values. | **No shared-root collision remains in active MM3D runtime paths.** | **Keep the new root.** |
| **HUD/UI startup and imported textures:** `oot3d_native_game.cpp`; `oot3d_switch_topscreen_import.cpp`; `oot3d_topscreen_import.cpp`; `oot3d_native_block_entry_hooks.cpp` | MM3D startup skips the TopScreen import, selects the standard UI profile, and strips TopScreen pack/config arguments. MM3D controls and host configuration use separately named files under `/switch/mm3d/config`. | **Yes if OoT texture assumptions or UI hooks run.** | **The TopScreen importer and fixed-PC UI hooks are disabled.** Basic SDL input and native PICA rendering remain. |
| **Widescreen and projection edits:** `oot3d_native_a32_window_setup.cpp`; `oot3d_native_a32_projection_policy.cpp`; `oot3d_native_a32_window_shared.h` | The host viewport remains available; `ApplyNativeWidescreenProjectionPolicy` is not installed as an MM3D block-entry callback. | **Guest projection edits are unsafe without MM3D evidence.** | **OoT projection hooks are disabled; host presentation remains.** |
| **Simulation timing and visual interpolation:** `oot3d_native_game.cpp`; `oot3d_native_a32_window_setup.cpp`; `oot3d_native_pica_visual_frame.{h,cpp}` | The MM3D launch forces native 30 Hz with no visual interpolation and ignores the OoT `config/fps60` marker. Enhanced60's player-temporal callbacks are not selected. | **Interpolated output and temporal hooks were unverified.** | **Disabled for the first bring-up.** |

## Task 4 launch/log slice

The MM3D build path now has exact USA v1.1 identity checks, no OoT guest override define, no OoT block-entry callback, and no second-player callback path. The native candidate callback calls only generated whole-AOT bodies. It keeps the normal process image derived from MM3D's ExHeader and uses the generated alias table to route Thumb aliases to converted C++ functions at synthetic `0x00800000` targets. It does not map a guessed synthetic guest segment.

`logs/startup_stages.txt` is truncated at process start, then records each changed startup stage beginning with `startup_entered`. `boot-status.txt` includes the stage that was active when startup failed, plus the error detail. Stage records cover launch environment, config defaults, thread placement, PGO, ROM import, skipped TopScreen import, RomFS mods, pending updates, argument parsing, resource setup, host context substeps, process manifest and mount, renderer, UI, callback setup, audio, initial guest dispatch/wait, runtime loop, and guest termination/window close. The game log remains at `logs/mm3d_switch.log` under the MM3D root.

The build script also creates `build-switch/resources.o2r` from the OpenGL default shader and shipped environment profiles. On the SD card, that archive sits at `/switch/mm3d/resources.o2r` beside `mm3d_switch.nro`. Keep `code_thumbfree.bin` and generated C++ on the build machine; the NRO contains the generated dispatch code.

Copy `build-switch/mm3d_switch.nro` to `sdmc:/switch/mm3d/mm3d_switch.nro` and `build-switch/resources.o2r` to `sdmc:/switch/mm3d/resources.o2r`. Create `sdmc:/switch/mm3d/shadercache/` and copy `build-switch/shadercache/deko3d.pack` there. Put a user-owned decrypted USA v1.1 `.3ds` or `.cci` directly in `sdmc:/switch/mm3d/`, or the extracted `code.bin`, `exheader.bin`, and `romfs.bin` under `sdmc:/switch/mm3d/import/`. The importer writes the prepared files and process manifest under `sdmc:/switch/mm3d/game/`. The startup status files are `sdmc:/switch/mm3d/boot-status.txt`, `sdmc:/switch/mm3d/logs/startup_stages.txt`, and `sdmc:/switch/mm3d/logs/mm3d_switch.log`.

Use the latest run section for current hardware status and what to copy. No hook address should be added until its MM3D USA v1.1 bytes and calling convention are inspected.

## Second Switch run: first guest SVC failure

`SWITCHTESTINGLOGS/mm3d/boot-status2ndrun.txt` reports `stage=initial_guest_wait` and `TRIAEVUM_HOST_REQUEST_UNSERVED svc=0x2 pc=0x10fdfc`. Its startup stage log reached `game_languages_detected`, `process_image_mounted`, `opengl_renderer_initialized`, `guest_callbacks_initialized`, `audio_runtime_initialized`, and `initial_guest_dispatch`. The Deko3D log shows renderer setup completed; it records zero PICA draws because guest execution failed before rendering. No `oot3d_native_game.log` was included in this run bundle.

The USA v1.1 imported `code.bin` and read-only PC `code_thumbfree.bin` both contain little-endian bytes `02 00 00 ef` at file offset `0x0fdfc`, which decode to ARM `SVC #2` at guest PC `0x0010fdfc`. The corresponding generated MM3D body returns `Oot3dAotSvc(..., 0x0010FDFC, 2)`. Its caller at `0x001080dc` passes `r0=sp+0x10` for `MemoryInfo`, `r1=sp` for `PageInfo`, and `r2=0x0fffffff`. The manifest's primary stack is `0x0ffc0000` with size `0x40000`, ending at `0x10000000`, so the queried byte is mapped stack memory at the heap boundary, not a free heap byte. `NativeA32Process::CreatePrimaryThread` maps it as `primary_stack`. These bytes and arguments were checked in the imported USA v1.1 image, generated body, and manifest, not inferred from an OoT address.

`svc #2` is 3DS `svcQueryMemory`. For this query, the handler reports the mapped `primary_stack` range with read/write permission and `MEMSTATE_PRIVATE` (5), fills `MemoryInfo` (`base`, `size`, `permission`, `state`) and `PageInfo`, and returns the same fields in `r1`–`r5`. The page's `CHANGED` flag comes from the guest memory write certificate. The memory helper also finds contiguous free gaps inside the configured heap or linear-heap apertures for free-address queries. Other mapped region types remain unsupported and are reported as SVC failures rather than receiving invented attributes. The 3DS ABI and structures are documented by [libctru's SVC declarations](https://github.com/devkitPro/libctru/blob/master/libctru/include/3ds/svc.h), [the 3DS kernel ABI](https://3dbrew.org/wiki/Kernel_ABI), and [3DS memory management](https://3dbrew.org/wiki/Memory_Management).

The handler change and manifest plumbing are in `oot3d_native_a32_ctr_host.cpp`, `oot3d_native_a32_ctr_host.h`, `oot3d_native_a32_window_setup.cpp`, and `oot3d_native_headless_instance.cpp`. No generated C++, ROM data, or test files were changed. The build completed on 2026-12-25; `build-switch/mm3d_switch.nro` is 220,038,719 bytes with SHA-256 `cbcb3a0ffd06d3856fc574b6f41cf4fb153f1386e33ef4e9f24688cc0b78f7b0`. `resources.o2r` is 11,863 bytes with SHA-256 `38ac0560dc994e2ba8bda3c1d3bd751cafe0e6fe243bc1bec4a74a37a500b8b2`. After the hardware retest, send the new `boot-status.txt`, `logs/startup_stages.txt`, and `logs/mm3d_switch.log` (plus `logs/deko3d.txt` if it still stops during early guest dispatch).

## Third Switch run: GetThreadId SVC failure

`SWITCHTESTINGLOGS/mm3d/boot-status3rdrun.txt` reached `stage=initial_guest_wait` after all startup stages through `initial_guest_dispatch`. It reports `svc=0x37`, `pc=0x10fde4`, guest thread 0, and `request="unimplemented"`. Renderer initialization completed; this is another guest kernel-service gap, not the earlier import or renderer failure.

The supplied USA v1.1 `game/code.bin` has bytes `37 00 00 ef` at file offset `0x0fde4` (guest PC `0x0010fde4`), which are ARM `SVC #0x37`. The generated MM3D body at `Execute_FUN_0010fde0_0010FDE0` saves `r0` on the guest stack, issues that SVC, resumes at `0x0010FDE8`, then loads the saved pointer into `r2` and stores `r1` through it. That establishes this call's output convention: the SVC returns the thread ID in `r1`; the guest wrapper performs the output-pointer store. Its caller passes the output pointer in `r0` and a thread handle in `r1`.

The 3DS SVC table identifies `0x37` as `GetThreadId(u32* threadId, Handle thread)`; libctru documents the same signature. The host handler now resolves `CUR_THREAD_HANDLE` (`0xFFFF8000`) from the active process thread context, or resolves a created thread handle from the existing handle table, returns the ID in `r1`, and sets `r0` to success. Invalid/non-thread handles return 3DS `BAD_HANDLE` (`0xD8E007F7`) as a normal SVC result. The handle constant is named `kInvalidHandle`, with the existing session-specific name retained as an alias. ABI references: [libctru SVC declarations](https://github.com/devkitPro/libctru/blob/master/libctru/include/3ds/svc.h) and [3dbrew SVC table](https://www.3dbrew.org/wiki/SVC).

The change is in `oot3d_native_a32_ctr_host.cpp` and `oot3d_native_a32_ctr_host_internal.h`. No guest hook or guessed address was added. The build completed with `cmake --build build-switch --target oot3d_native_game_nro -j 12`; a second invocation reported `ninja: no work to do`. `build-switch/mm3d_switch.nro` is 220,042,815 bytes with SHA-256 `5385c98a6d546970c1c2d24c403a95a57e6cee4c09ed64bfa20e759f07d39945`. `resources.o2r` is unchanged at 11,863 bytes with SHA-256 `38ac0560dc994e2ba8bda3c1d3bd751cafe0e6fe243bc1bec4a74a37a500b8b2`. Copy the updated NRO to `sdmc:/switch/mm3d/mm3d_switch.nro`; the resource archive does not need replacing. For the next run, provide `boot-status.txt`, `logs/startup_stages.txt`, and `logs/mm3d_switch.log`, plus `logs/deko3d.txt` if guest execution still stops before a frame.

## Fourth Switch run: WaitSynchronization1 SVC failure

`SWITCHTESTINGLOGS/mm3d/boot-status4thrun.txt` again reached `initial_guest_wait`, now on guest thread 1, and reported unhandled `svc=0x24` at `pc=0x00114c2c`. Startup reached the same renderer and guest-dispatch stages. This is later guest progress than the third run's thread-0 `svc #0x37` stop.

The supplied USA v1.1 `game/code.bin` contains `24 00 00 ef` at file offset `0x0014c2c` (guest PC `0x00114c2c`), the ARM instruction `SVC #0x24`. The generated body `Execute_FUN_00114c20_00114C20` loads its handle from guest address `0x007c43a4`, sets `r2:r3` to `0xffffffffffffffff`, and issues the SVC. That is the `WaitSynchronization1(handle, timeout)` ABI with timeout `-1` (infinite). The 3DS SVC table assigns `0x24` to `WaitSynchronization1`; its arguments and service number are documented in [3dbrew's SVC table](https://www.3dbrew.org/wiki/SVC).

The host handler now resolves the supplied handle, acquires it immediately if its kernel object is already ready, or registers the guest thread in the existing synchronization-waiter queue for an infinite wait. Finite waits that need an actual timeout are left explicitly unsupported rather than being treated as infinite. Invalid handles return `BAD_HANDLE`. A wake resumes the thread with `r0=0` through the same waiter mechanism used by `WaitSynchronizationN`. This uses the observed guest SVC and existing host handle model; no fixed-address hook or invented guest address was added. The change is in `oot3d_native_a32_ctr_host.cpp`. The build completed with `cmake --build build-switch --target oot3d_native_game_nro -j 12`; a repeat reported `ninja: no work to do`. `build-switch/mm3d_switch.nro` is 220,042,815 bytes, SHA-256 `54b7c06ff785cee5a7d9c7d2cbc305753babcd0da99e2cebefa26e9c4d028a3a`. `resources.o2r` is unchanged at 11,863 bytes, SHA-256 `38ac0560dc994e2ba8bda3c1d3bd751cafe0e6fe243bc1bec4a74a37a500b8b2`. Replace `sdmc:/switch/mm3d/mm3d_switch.nro`; no resource archive change is needed. Hardware retest is pending. Send the next `boot-status.txt`, startup stages, and game log.

## Fifth Switch run: APT:A service lookup

`SWITCHTESTINGLOGS/mm3d/boot-status5thrun.txt` reached initial guest execution and failed at `svc #0x32` on guest thread 0. The event is `SendSyncRequest:srv::GetServiceHandle:APT:A`, with SRV request header `0x00050100`. This run got beyond the prior `WaitSynchronization1` stop.

The supplied MM3D USA v1.1 `game/code.bin` has bytes `32 00 00 ef` at file offset `0x002ec64` (guest PC `0x0012ec64`), which is `SVC #0x32` (`SendSyncRequest`). The SRV command header and requested service name came from the guest IPC buffer; the handler's current SRV allowlist admitted `APT:U` but omitted `APT:A`. libctru's APT client selects among `APT:S`, `APT:A`, and `APT:U` depending on which service is available, and normal CTRSDK applications use `APT:A` on newer system versions ([libctru APT source](https://github.com/devkitPro/libctru/blob/master/libctru/source/services/apt.c), [3dbrew APT notes](https://www.3dbrew.org/wiki/APT%3AA)).

The host SRV handler now creates an `APT:A` client session, SendSyncRequest routes both `APT:A` and `APT:U` sessions to the existing APT command handler, and IPC profiling classifies both as APT. The APT handler already covers the startup operations implemented for `APT:U`; this adaptation accepts MM3D's observed service name without fabricating guest data. Changes are in `oot3d_native_a32_ctr_host.cpp`, `oot3d_native_a32_ctr_host_system.cpp`, and `oot3d_native_ipc_profile.h`. The build completed with `cmake --build build-switch --target oot3d_native_game_nro -j 12`; a repeat reported `ninja: no work to do`. `build-switch/mm3d_switch.nro` is 220,042,815 bytes, SHA-256 `51f837027cd251193b96c6d9dd741b5739553ac76e9a6288c6bb88d7777ccc87`. `resources.o2r` is unchanged at 11,863 bytes, SHA-256 `38ac0560dc994e2ba8bda3c1d3bd751cafe0e6fe243bc1bec4a74a37a500b8b2`. Replace `sdmc:/switch/mm3d/mm3d_switch.nro`, then provide the next boot status, startup stages, game log, and any additional failure detail.

## Sixth Switch run: APT GlanceParameter

`SWITCHTESTINGLOGS/mm3d/boot-status6.txt` passed the prior SRV `GetServiceHandle("APT:A")` request and failed on guest thread 2 at `svc #0x32`, with event `SendSyncRequest:APT:A` and request header `0x000E0080`. Startup again reached guest dispatch after renderer initialization.

The 3DS APT command table identifies `0x000E0080` as `GlanceParameter`. Its request contains app ID and buffer size, plus an output static-buffer descriptor in thread TLS. Its response header is `0x000E0104`; the response contains sender app ID, parameter command, actual size, an optional handle, and the output static-buffer descriptor and pointer. `APT:GlanceParameter` has the same response shape and parameter data as `APT:ReceiveParameter`, but it must leave the pending parameter available for a later receive ([3dbrew GlanceParameter](https://3dbrew.org/wiki/APT%3AGlanceParameter), [libctru APT wrappers](https://github.com/devkitPro/libctru/blob/master/libctru/source/services/apt.c)).

The host now accepts `0x000E0080` when its startup Wakeup parameter is pending, validates the app ID, size, and output static buffer using the same checks as `ReceiveParameter`, clears the output buffer, and returns the existing Wakeup response with the `0x000E0104` header. It leaves `mAptWakeupPending` set for the later `ReceiveParameter`. This is grounded in the logged IPC header and the documented request/response format. Changes are in `oot3d_native_a32_ctr_host_internal.h` and `oot3d_native_a32_ctr_host_system.cpp`. The build completed with `cmake --build build-switch --target oot3d_native_game_nro -j 12`; a repeat reported `ninja: no work to do`. `build-switch/mm3d_switch.nro` is 220,042,815 bytes, SHA-256 `0536c7659e47691e072ab4b652f5bf98d4f6277a0330ebfee3d3b4f5ba551f3e`. `resources.o2r` is unchanged at 11,863 bytes, SHA-256 `38ac0560dc994e2ba8bda3c1d3bd751cafe0e6fe243bc1bec4a74a37a500b8b2`. Replace `sdmc:/switch/mm3d/mm3d_switch.nro`, then provide the next boot status, startup stages, game log, and any additional failure detail.

## Seventh Switch run: APT screen-capture permission

`SWITCHTESTINGLOGS/mm3d/boot-status7.txt` passed APT:A service lookup and the preceding GlanceParameter request, then failed on guest thread 0 at `svc #0x32` with request header `0x00550040`. The SVC is at guest PC `0x00108cb0`, file offset `0x0008cb0`; `game/code.bin` contains `32 00 00 ef` there (`SVC #0x32`). The event already names the accepted service `APT:A`.

APT command header `0x00550040` is `SetScreenCapturePostPermission`; it takes one permission word and returns a success result. Its paired getter is `0x00560000` and returns success plus the current permission. The documented permission values are 1 (no explicit setting), 2 (posting allowed), and 3 (posting disabled) ([3dbrew SetScreenCapturePostPermission](https://www.3dbrew.org/wiki/APT%3ASetScreenCapturePostPermission), [3dbrew APT command table](https://www.3dbrew.org/wiki/NS_and_APT_Services)).

The APT host now accepts `0x00550040`, stores the low permission nibble, and returns the success response `0x00550040`; it handles `0x00560000` with response `0x00560040` and the stored permission. The saved host state includes this value and defaults it to 1 when reading an older state file. There is no Miiverse integration, so this tracks the APT contract without invoking an external posting service. Changes are in `oot3d_native_a32_ctr_host_internal.h`, `oot3d_native_a32_ctr_host.h`, `oot3d_native_a32_ctr_host_system.cpp`, and `oot3d_native_a32_ctr_host_state.cpp`. The build completed with `cmake --build build-switch --target oot3d_native_game_nro -j 12`; a repeat reported `ninja: no work to do`. `build-switch/mm3d_switch.nro` is 220,042,815 bytes, SHA-256 `8ed9c1a9782c20f14cb8631f8222b7c372061151950f83b1407a473527b3fe28`. `resources.o2r` is unchanged at 11,863 bytes, SHA-256 `38ac0560dc994e2ba8bda3c1d3bd751cafe0e6fe243bc1bec4a74a37a500b8b2`. Replace `sdmc:/switch/mm3d/mm3d_switch.nro` and send the next boot status and `logs` folder.

## Eighth Switch run: NDM daemon configuration

The eighth-run files are still under `SWITCHTESTINGLOGS/mm3d/boot-status.txt` and `SWITCHTESTINGLOGS/mm3d/logs/`. The boot status says `stage=initial_guest_wait`, then reports an unserved `SendSyncRequest:ndm:u` at guest PC `0x00122ba8`, thread 0, with request header `0x00140040`. In the supplied USA v1.1 `game/code.bin`, file offset `0x0022ba8` contains `32 00 00 ef`, so this is `SVC #0x32` (`SendSyncRequest`). The startup-stage log confirms language detection, process image mount, host context, renderer, UI, guest callback setup, and initial guest dispatch all completed before this request.

The MM3D whole-AOT output verifies the command path instead of relying on a guessed address. In `oot3d_whole_aot_shard_139.cpp`, the call site at guest PC `0x001087a0` sets `r0=0xF` and calls the body beginning at `0x00122b88`. That body puts header `0x00140040` and the daemon mask into TLS, then issues `SVC #0x32` at `0x00122ba8`. After it returns, the caller sets `r0=0x6` and enters the `0x00122b4c` body, which constructs the next NDM command (`0x00060040`) and issues its SVC at `0x00122b6c`. Thus the next request on this exact path is `SuspendDaemons` for mask `0x6` (BOSS and NIM). The command IDs and daemon-mask bit values match the [3dbrew NDM service table](https://3dbrew.org/wiki/NDM_Services); libctru's NDM wrappers also document `SuspendDaemons` and `ResumeDaemons` as one-mask-word calls ([SuspendDaemons](https://rust3ds.github.io/ctru-rs/crates/ctru_sys/fn.NDMU_SuspendDaemons.html), [ResumeDaemons](https://rust3ds.github.io/ctru-rs/crates/ctru_sys/fn.NDMU_ResumeDaemons.html)).

The host NDM handler now implements `OverrideDefaultDaemons` (`0x00140040`), `SuspendDaemons` (`0x00060040`), and `ResumeDaemons` (`0x00070040`). It keeps those masks in the guest's virtual NDM state and returns normal success responses; it does not control Switch system daemons. It also handles `ResetDefaultDaemons` (`0x00150000`) and `GetDefaultDaemons` (`0x00160000`); the initial default mask is `0x9` (CEC and Friends). The new suspended mask is included in host savestates and defaults to zero when loading older states. Changes are in `oot3d_native_a32_ctr_host_internal.h`, `oot3d_native_a32_ctr_host.h`, `oot3d_native_a32_ctr_host_system.cpp`, and `oot3d_native_a32_ctr_host_state.cpp`.

The build completed with `cmake --build build-switch --target oot3d_native_game_nro -j 12`. `build-switch/mm3d_switch.nro` is 220,051,007 bytes, SHA-256 `9afc746a08d1910a00963d03117c277d9b6d17be2fd95eaf7f933b69dbcb99b9`. `resources.o2r` is unchanged at 11,863 bytes, SHA-256 `38ac0560dc994e2ba8bda3c1d3bd751cafe0e6fe243bc1bec4a74a37a500b8b2`. Replace only `sdmc:/switch/mm3d/mm3d_switch.nro`; then provide the next `boot-status.txt` and `logs/` bundle. This successful build is not proof that the game launches.


## Ninth Switch run and local startup tests

The latest hardware files are `SWITCHTESTINGLOGS/mm3d/boot-status9.txt` and `logs9/`. The unsuffixed files still belong to run 8. The final session in `logs9/mm3d_switch.log` reports the failed connection to `err:f` at guest PC `0x0011D86C`. The renderer log has zero game draws. The SDK was trying to report an earlier error.

### Cause and evidence

All guest PCs below were checked against the supplied USA v1.1 `game/code.bin` using the manifest's code base of `0x00100000`. The probe used the whole-AOT C++ generated from this revision. No new address hook was added.

* The log dumps the report at `r6 = 0x007B2940`. Its little-endian words at offsets 4 and 8 are `0xD8C047F4` (the host's `kFsNotImplemented`) and `0x00107E18`. The code at `0x00192E1C` builds those fields, and `0x00121BFC` retains the pointer in r6. This agrees with the [ERR report layout](https://3dbrew.org/wiki/ERR%3AThrow).
* The call at `0x00107E0C` sends priority zero through `0x001131A0`. The wrapper loads header `0x08620040` from `0x001131CC` and invokes SVC 0x32 at `0x001131B8`. The next instruction reads ARM PC as `0x00107E18`, exactly the reported value. The earlier SDK initialization at `0x00121268` uses `0x08610042`, version `0x070101C8` and the calling-PID descriptor. The SDK ignores that call's failure. Both wrappers are also in generated shard 192. See [libctru FS](https://github.com/devkitPro/libctru/blob/master/libctru/source/services/fs.c).
* The Linux run after correcting FS revealed a hang at `0x00160EB8`. Thread 0 repeatedly issued `SleepThread(0)` while thread 3 was ready at the same priority. The scheduler always selected thread 0 again. The scheduler now hands the turn to the next ready peer on that call. The original priority order still applies.
* The next hang was in the graphics completion loop at `0x00148A40`. The guest queue pointed to by the literal at `0x00148AAC` and offset 0xA0 had 24 entries and 22 completions (offsets 0x20 and 0x28). Live register traces showed two grouped writes ending at register 0x23C without a local IRQ. These are jumps into another command buffer, with channel 1 providing the return. The host now follows the two channels, checks linear memory ranges and limits the chain. It waits for actual IRQ requests from the command lists. See [PICA command-buffer register definitions](https://github.com/azahar-emu/azahar/blob/master/src/video_core/pica/regs_pipeline.h#L179-L200).
* Simulated Start and A presses reached save-slot checks and the keyboard at refresh 551. The guest loads applet ID `0x401` from `0x005D02B4`, issues ReplySleepQuery at `0x0013FB44`, prepares the keyboard at `0x005D0CB4`, saves guest VRAM state at `0x001541B8`, and sends a 0x400-byte configuration through `0x005D0C44`. The game requests eight UTF-16 units. The PC reference header also models a pending keyboard request and APT parameter delivery. The Switch uses libnx for the keyboard and returns the name through the guest shared buffer. See [APT signals](https://github.com/devkitPro/libctru/blob/master/libctru/include/3ds/services/apt.h) and [keyboard configuration](https://github.com/azahar-emu/azahar/blob/master/src/core/hle/applets/swkbd.h#L108-L156).

### Files and limits

* In `tools/oot3d/native_game_runtime/`, the `oot3d_native_a32_ctr_host*` files implement the service changes. FS tracks priorities and supports independent linked file sessions. The guest uses GetPriority at `0x0015160C` and OpenLinkFile at `0x005C6D14`. MM3D skips the OoT Master Quest system.dat edit. Unsupported FS replies go to the game log. Generic fatal reports now show the original result and PC. The host also handles zero-duration event polls seen at `0x001CACE4` and `0x001CAFC4` using the [CTR timeout result](https://github.com/azahar-emu/azahar/blob/master/src/core/hle/kernel/errors.h#L101-L102). Positive finite waits on unsignaled objects remain unsupported.
* Two optional paths were identified by disassembly. The [PTM step history](https://www.3dbrew.org/wiki/PTM_Services) request at `0x0017ADB0` returns empty hours. The [IR initialization](https://3dbrew.org/wiki/IRUSER%3AInitializeIrnopShared) at `0x001D5E48` reports the accessory unavailable using the result explicitly checked by MM3D at `0x001D545C` (literal at `0x001D5514`). Neither represents real accessory support.
* `oot3d_native_a32_process.*` handles yielding. `tools/oot3d/native_pica_frontend/` handles both command decoders. `oot3d_native_a32_window_setup.cpp` connects the keyboard, logs up to 16 recent IPC calls on initial dispatch failure, and writes `initial_guest_wait` only after reaching a wait. The normal and headless paths use [USA region 1](https://github.com/devkitPro/libctru/blob/master/libctru/include/3ds/services/cfgu.h). `CMake/oot3d/host_services.cmake` enables MM3D-specific code on both relevant targets.

### Verification and next run

The local Linux probe under ignored `build-switch/run9-native/` mounts the supplied process image, runs the generated guest with simulated display timing, sends controller input and counts graphics submissions. The sink acknowledges GPU work without rendering pixels. The probe substitutes a test input callback for libnx. All saves are isolated in that build directory. This is neither an NRO execution nor a visual or audio test.

| Linux scenario | Simulated refreshes | Draw commands | Display transfers | Outcome |
|---|---:|---:|---:|---|
| Empty save directory | 950 | 23,565 | 1,472 | Name accepted and save0.bin written |
| Restart with that save | 1,600 | 38,154 | 2,122 | Opened save0.bin successfully and continued submitting draws |
| Cancel and retry with a new directory | 1,100 | 25,857 | 1,622 | Keyboard called twice, then save0.bin written |

The logs are `build-switch/mm3d-build-logs/run9-{newsave,reopen,cancel}.log`. The Linux CTR host, process and PICA frontend suites passed, including regression tests for priority, linked files, polling, scheduling and both command decoders. The process suite reported two generated true-AOT cases unavailable. The separate boot probe exercised the actual MM3D whole-AOT bodies.

The final `cmake --build build-switch --target oot3d_native_game_nro -j 12` completed. See `build-switch/mm3d-build-logs/run9-final.log`. The NRO is 220,075,583 bytes with SHA-256 `7e1f4038cf854c49b234904f76dfcd81914d0b1150fb093c8bb0ac64bc2f19d0`. The supplied SD archive and local archive have different ZIP hashes but identical names and contents for all 14 members.

Replace only `sdmc:/switch/mm3d/mm3d_switch.nro`. Keep the existing resources, imported game and saves. Check the first visible game frame, title, file select and keyboard on Switch. If it stops, preserve `boot-status.txt` and the complete `logs/` folder, including `startup_stages.txt`, `mm3d_switch.log` and `deko3d.txt`. Performance work is deferred.

## Run 10 — title audio and black screen

The hardware tester heard the opening laugh and music. `SWITCHTESTINGLOGS/mm3d/boot-status10.txt` reached `runtime_running`. In `logs10/deko3d.txt`, line 10 reports that `sdmc:/switch/mm3d/shadercache/deko3d.pack` is missing. The first 300-frame report shows 288 scanouts but zero draws issued, 21,785 skipped and 21,785 missing a vertex shader. The Switch was presenting frames without drawing game geometry. The previous SD instructions omitted the pack.

`ResolvePicaProgram` in `runtime/three_ds_recomp/src/fast/backends/gfx_deko3d.cpp` looks up the vertex shader first. It only checks the fragment shader when that succeeds. This explains why the hardware dumped two vertex shaders and no fragment shaders. The embedded display shaders can still present an empty image.

### Rebuild and verification

`scripts/switch/build-mm3d.sh` now builds the shader pack after the NRO and resources. To build only the pack, run `python3 scripts/switch/build-mm3d-shaders.py`. It uses host C++, the PC reference's `data/shader_corpus/all_shaders.json`, the renderer's GLSL translation and stage keys, six fallback fragment shaders and devkitPro's `uam`. An incremental build keeps previously captured stages. Pass additional hardware `deko3d_shaders` directories as arguments to add new stages. The existing pack is replaced only after verification.

The local run 10 build included the following two capture directories.

```sh
python3 scripts/switch/build-mm3d-shaders.py \
  SWITCHTESTINGLOGS/mm3d/logs10/deko3d_shaders \
  build-switch/run9-native/run10-stages
```

Both vertex sources match the Switch dumps byte for byte. The PC inventory supplied 980 fragment shaders. A local Linux run through name entry using the Switch project's PICA generator supplied 27 more specialized fragment shaders with different source text. The six fallback shaders cover all fragment fallback keys seen during this test. A clean build without captures produces the 988 base stages. The local capture directories and compiled pack stay out of Git.

The final `build-switch/shadercache/deko3d.pack` contains 1,015 stages (2 vertex and 1,013 fragment), 4,116,480 bytes, SHA-256 `3a320c241efee5ca88f8ea120424a5a9f1d6d5ee6bf7decbaf8af41858dbc9ba`. Compilation had zero failures. The renderer's pack reader verified all generated and captured sources. Every one of the 21,637 local draw records in `build-switch/run9-native/run10-keys.txt` matched a vertex shader, specialized fragment shader and fallback fragment shader. An incremental rebuild preserved the hash. See `build-switch/mm3d-build-logs/run10-shaders.log` and `run10-incremental.log`. These checks establish shader availability. They do not test GPU output.

### Next hardware test

Only the shader pack needs copying for this test. Leave the NRO, resources, imported game and saves in place. Check for a visible opening and title screen. In `logs/deko3d.txt` look for `1015 precompiled stages in the pack`, nonzero `draws issued` and `no_vertex=0`. If graphics are missing or incorrect, preserve `boot-status.txt` and the entire `logs/` directory including any `deko3d_shaders/` dumps.

## Run 11 — visible top screen, missing lower screen and stutter

The tester reported a visible title and file-select background, missing buttons and audio stuttering with graphics. Use `SWITCHTESTINGLOGS/mm3d/logs11/`. The unnumbered boot status and logs in this copy are older. The latest session in the cumulative performance log starts at the last reset to 150 host frames. The first deko3d report recorded 21,789 draws issued and zero skipped. The pack loaded all 1,015 entries. There was no 240×320 display image in the log.

### Lower screen

A local run through name entry logged each decoded framebuffer, viewport, transfer and GSP screen selection in `build-switch/mm3d-build-logs/run11-layout.log`. For example, after VBlank 400, draws 15738–15756 use a 240×320 viewport at (0,0). The lower transfer follows draw 15756. Draws 15757–15759 use a 480×400 viewport on the same target and the top transfer follows draw 15759.

Both sets of draws target the same 512×400 RGBA8 surface. The observed lower GSP source was 0x1f25ffc0. The manifest's ctr_vram region at 0x1f000000 and `BuildOot3dPicaMemoryRegions` in `oot3d_native_guest_pica_view.cpp` translate that to 0x1825ffc0. The draw target in the trace and hardware log was 0x18237fc0. The difference is 0x28000, exactly (400 − 320) × 512 × 4 bytes. These addresses serve as evidence only. The match uses the live target, viewport, pitch, dimensions and transfer flags. No guest hooks or fixed guest addresses were added.

- `mm3d_display.h` and `oot3d_native_pica_submission.{h,cpp}` match this lower transfer to the preceding lower draw. Previously only exact target base addresses entered GPU rendering. Exact matches retain priority, CPU copies and raw texture copies retain their existing handling outside this case. The original GSP command stays intact.
- `gfx_deko3d_pica_targets.h` and `gfx_deko3d_pica_draw.cpp` remember the lower transfer's completion ID. When presenting it again, reuse the captured pixels because upper-screen draws have already overwritten the source.
- `oot3d_native_a32_window_{setup,frame,input}.cpp` and `oot3d_native_a32_window_session.h` place the top screen on the left and lower screen on the right in deko3d. MM3D can display the lower screen without OoT file-select callbacks. The right panel maps touch to 320×240. This is a first layout for hardware testing. The hardware keyboard, touch accuracy and menu visuals still need confirmation.

### Build and checks

Rebuild with `cmake --build build-switch --target oot3d_native_game_nro -j 12`. Add the captures with `python3 scripts/switch/build-mm3d-shaders.py SWITCHTESTINGLOGS/mm3d/logs11/deko3d_shaders` on top of the run 10 pack. For a clean build include the run 10 capture directories described above. The pack grew by 26 fragment shaders to 1,041 stages. The pack reader matched all 28 files in the run 11 SD dump and all 32 local sources. Host PICA submission tests passed, including the new synthetic lower transfer and negative cases. The trace check matched all 292 lower transfers following lower draws. Eleven earlier transfers preceded any lower drawing and remained on the original path. The layout checks verified panel centre and out-of-bounds touch mapping at 1280×720 and 1920×1080. See `build-switch/mm3d-build-logs/run11-*.log`.

| Run 12 file under `build-switch/run12/mm3d/` | SHA-256 |
| --- | --- |
| `mm3d_switch.nro` | `2e351589d9132f14bf5cdcd189d4db5cdcfa7b5c635274745d56952a599a353a` |
| `shadercache/deko3d.pack` | `4e1f768fcb9220c5ded335bd495ed8e9da315c8fef5e1b6f2eeb00165775a732` |

### Run 12 hardware check

Merge just these two files into the existing `sdmc:/switch/mm3d/` tree. Check the right LCD for file slots, cursor movement and touch. Avoid blind selections. The new `MM3D lower LCD` lines in `mm3d_switch.log` report transfer hits and presentations. Collect the entire logs directory, including `perf.txt`, `deko3d.txt`, shader captures and a photo if possible.

In run 11 the latest 150-frame interval ended at host frame 1050 with 2.31 FPS, GPU scene time 432.3 ms, guest time 31.9 ms and audio input about 2,523 samples/s. This is consistent with GPU stalls slowing game audio. The precise GPU cost and effect of the added shaders are unknown. Keep existing settings for the first test. If it still stutters handheld, back up `config/resolution_scale` and try the separate `build-switch/run12/optional-1x/config/resolution_scale` at the same SD path, then restart. This reduces pixel count at the cost of sharpness. Restore the backup after comparison. No clock or audio settings changed.

## Run 12 — freeze at the name prompt

The user had to power off the console. `SWITCHTESTINGLOGS/mm3d/Switch-MM3D-NameSave-Bug.jpg` shows the name prompt on the left and three dimmed file slots on the right. The new `logs12/mm3d_switch.log` appends to Run 11, starts the session at 20:14:54 and records 300 lower LCD presentations. `logs12/deko3d.txt` reports the 1,041-stage pack and 23,066 draws issued with zero skipped. The early `boot-status12.txt` frame counter is stale. `logs12/hang.txt` is new and captures the actual stall.

At uptime 20,022 ms the watchdog found the game thread stalled at guest refresh 395 for 3,001 ms. The render worker was idle and had completed all 5,315 submitted commands. Before rebuilding, I resolved offsets in the watchdog's game thread stack against the matching Run 12 ELF with `aarch64-none-elf-addr2line -fCe build-switch/oot3d_native_game.elf`.

| Run 12 NRO offset | Resolved function |
| --- | --- |
| 0x415368 | NativeA32CtrHostServices::HandleAptRequest |
| 0x9c1f0 | keyboard callback in NativeA32WindowSession::Setup |
| 0xdf4b14 | swkbdShow |
| 0xde2bfc | appletHolderWaitInteractiveOut |
| 0xde08c8 | _waitObjectsImpl |
| 0xdfbfd0 | svcWaitSynchronization |

The system keyboard launch waited inside the 3DS service call. The trace does not explain why the Switch applet never appeared or why HOME was unavailable. The offsets above refer only to the old host binary. No MM3D guest addresses or hooks were added.

### Run 13 candidate

- `oot3d_native_a32_window_setup.cpp` opts MM3D into deferred keyboard input. `oot3d_native_a32_ctr_host.h`, `oot3d_native_a32_ctr_host_system.cpp` and `oot3d_native_a32_ctr_host_state.cpp` keep the validated keyboard request and shared output address until the user chooses. The host then writes bounded UTF-16 text, signals the APT reply once and wakes the guest. Existing synchronous host callers retain their callback.
- `mm3d_name_entry.h`, `oot3d_native_a32_window_session.h` and `oot3d_native_a32_window_frame.cpp` draw the keyboard and poll the controller and touchscreen while the guest clock is paused. Input must be released on entry and exit. D-pad moves, A types, Y switches case, X inserts a space, B deletes or cancels when empty, Minus cancels and Plus confirms. This first panel supports English letters, digits, a space and limited punctuation. MM3D requests up to eight characters. The log records opening and the outcome without the name.
- `oot3d_native_a32_ctr_host_tests.cpp` exercises controller holds, cancel, confirm, case, length limits and touch hit boxes. The host suite passed including 3,088 fast SVC comparisons. In a Linux run of the supplied AOT, the first request at VBlank 551 was cancelled and the next at 641 accepted. The run reached 1,100 VBlanks and 25,857 draws. I verified the dummy UTF-16 name in the 79,384-byte `build-switch/run9-native/run12-test-save/save0.bin`. The probe used its own save directory. It does not render the Switch panel.
- `cmake --build build-switch --target oot3d_native_game_nro -j 12` succeeded. The new ELF has no `swkbdShow` symbol. The verified Run 13 NRO is 220,079,679 bytes, SHA-256 `1d9f198c63af4aba5e953763e7dd07365774783c7bf5dd5a27cb33b96ef5b609`. Logs are under `build-switch/mm3d-build-logs/run12-{build,host-final,probe}.log`.

### Next hardware test

Use the Run 13 NRO only. Select an unused file and release A. Verify the panel opens, cancel once, then reopen, enter a name and press Plus. Check the file confirmation and whether play starts. If it stalls again, preserve the complete logs folder and boot status. Look for `MM3D name entry opened`, `cancelled` or `confirmed` in the current session. Check the timestamps and stack offsets before attributing an older hang report to this build. Hardware name entry, save creation and gameplay are still unconfirmed.

## Run 13 — very slow first scene and intermittent audio

The test files are under `build-switch/run13/mm3d/`. Use the latest session in the appended logs. Name confirmation at 20:32:27 and the user's report confirm progress past the keyboard and loading. The copy of `hang.txt` is byte-identical to Run 12. It describes the old keyboard wait.

- In `logs/perf.txt`, the last completed 150-frame window ending at host frame 2100 averaged 1.3993 FPS and 714.643 ms/frame. The GPU took 713.734 ms, including 712.349 ms drawing the scene. The CPU waited 707.654 ms for GPU completion. That wait overlaps the GPU work. The guest also took 46.7 ms, so GPU changes alone may still leave slow frames.
- The controller requested 2.25×, but `drs_applied=0` and `top_w=0`. The 3× target in `logs/deko3d.txt` was 1536×1200. The renderer recognized a 480×400 top screen. MM3D puts both screens into a padded 512×400 buffer, as seen in the earlier display trace.
- At frame 1800, 52,476 draws used specialized shaders and 4,998 used the general fallback. All 57,474 were issued, with zero texture failures. There were 17 unique missing fragment shaders by the end of the log. The detailed counters stop before the last slow window. The logs cannot identify which visible elements were missing or prove a shader caused that problem.
- The game supplied roughly 1,526 audio frames per second in the last window, far below its normal 32,728. The output device ran near 48 kHz. Repeating a short audio period to fill long gaps could explain the beeps. No audio recording was available to verify that.

### Run 14 changes

- `gfx_deko3d_pica_draw.cpp` recognizes the shared target after a real 240×400 upper screen presentation. The next draw can use the requested resolution. The lower screen uses the same buffer without counting a second upper presentation. The renderer keeps the original buffer layout and sampling. No guest addresses or new game hooks were used.
- `scripts/switch/build-mm3d-shaders.py` adds offline candidates from matching PC shader stages and lighting code captured on Switch. The pack still selects each compiled shader by the full source and stage key. All Run 13 captures were supplied directly. `gfx_deko3d.cpp` reports cumulative draw, fallback, skip and texture failure counts every 150 renderer frames.
- `oot3d_host_audio_stream.h` and `oot3d_host_audio_stream.cpp` add an option enabled for Switch MM3D in `oot3d_native_a32_window_setup.cpp`. Below half speed when the queue is running out with no input, play held samples once, fade out and ramp back up on recovery. Silence is still possible during stalls. `oot3d_native_audio_tests.cpp` exercises this case.

From the repository root, the shader rebuild and incremental NRO build used

```sh
python3 -B scripts/switch/build-mm3d-shaders.py build-switch/run9-native/run10-stages build-switch/run13/mm3d/logs/deko3d_shaders
cmake --build build-switch --target oot3d_native_game_nro -j 12
```

Both succeeded. Logs are in `build-switch/mm3d-build-logs/run13-{pack,build}.log`. The new pack has 1,939 stages, including 898 newly compiled with zero failures. All 1,041 prior entries are unchanged. The packer self-test passed, the C++ verifier found all 45 Switch and 32 native captures, and all 17 missing keys from Run 13 are present. Host controller tests and both screen transfer size checks passed at 1×, 1.25× and 1.5×. The standalone host audio tests passed, including stall and recovery. The separate OoT archive tests skipped for lack of extracted OoT assets. Linux menu probes did not reproduce the gameplay scene. Visual correctness, hardware frame rate and sound are still unverified.

### Run 14 hardware test

Back up `config/resolution_scale`, `config/resolution_scale_docked` and `config/dynamic_resolution` from the SD first. Merge `build-switch/run14/mm3d/` into `sdmc:/switch/mm3d/`, replacing only those three files, `mm3d_switch.nro` and `shadercache/deko3d.pack`. These test settings cap both modes at 1.50× (768×600) and allow a 1.00× floor (512×400). This reduces the pixel count at the cap by 75% versus Run 13. Restore the saved config files to revert the settings.

| Staged file | SHA-256 |
| --- | --- |
| `mm3d_switch.nro` | `cd50b76835fdd6ce80ccb9eeafbe1f8ab03db2fcd6761b9a64b9bb1fb904062c` |
| `shadercache/deko3d.pack` | `f0f5edd61216b653b1e184d1f18df74782e050315090bb89520a1e3506afa43f` |

Repeat the same scene after loading. Save `logs/` including `deko3d_shaders/` if present and `boot-status.txt` under `build-switch/run14/mm3d/`. Include a photo if the scene is incomplete. Check the current session for 1,939 loaded stages, the shared target scaling message, `drs_applied`, `top_w`, `gpu_ms`, audio input rate and the change in `draw totals` across loading. Note any beeping or silence.

## Run 14 — opening cutscene on Switch

`build-switch/run14/debug.mov` is a 33-second recording. The upper picture occupies the left region with the other LCD dark. Around 13–20 seconds, parts of the trees disappear against pale blue and white blocks. The audio track ran through the clip. The matching `logs/deko3d.txt` shows a 1280×720 window, 1.50× internal allocation and the 1,939-stage pack. At renderer frame 9900 it reports 1,090,003 issued, zero skipped draws, zero texture failures and 15 fallback draws. Only one fragment key was missing, late in the run. The checkerboard is unlikely to be explained by missing shaders alone.

### Run 15 changes

- **Viewport.** The host was deliberately reserving 5/9 of the width for the upper LCD. The existing fit operation reduced it to about 711×427 in handheld mode. The window setup, frame and input code now use `Mm3dDisplay::Layout`. The new `PicaScanoutRegion::Fill::Stretch` mode in `pica_render_backend.h`, `gfx_deko3d_pica_pipeline.h` and `gfx_deko3d_pica_draw.cpp` fills the whole framebuffer without cropping. It stretches 5:3 to 16:9 horizontally by about 6.7%. R3 toggles the fitted dual view on release, retaining the L3+R3 host menu. Touch on the lower LCD is active in dual mode. The name panel handles touch separately.
- **Depth.** The captured GL vertex shader maps PICA clip Z to `-2*z-w`. With `DkDeviceFlags_DepthMinusOneToOne` and a 0–1 viewport this gives window depth `-z/w`, matching the PC Vulkan shader. The renderer preserves guest comparisons, W buffering, alpha discard, blend factors and the depth-based fog lookup. No generic inversion or fog override was needed. The six logged targets use the same guest depth address. `ApplyPendingPicaFills` previously erased a clear at the first match. `VisitPicaFillTargets` now applies a guest fill to every fully covered live attachment in the same namespace. An unmatched fill waits for creation. Clears cover the allocation so increasing the scale cannot reveal stale depth. A local command trace showed transparent black color fills and D24S8 depth 1, stencil 0.
- **Screen effects.** A local run of the supplied AOT showed two downsample transfers with flags `0x02000020` and successive RGBA8 draws sampling the results. Previously a valid CPU decode could return old pixels for images rendered on the GPU. `gfx_deko3d_pica_draw.cpp` now resolves those copies and the subsequent 32×64 and 16×32 passes into sampleable GPU images. Native row order follows `pica_framebuffer_encode.h`. The 256×200 scene occupies the first rows of a 256×256 texture with clear padding. `gfx_deko3d_pica_targets.cpp` checks namespace, address, format, dimensions and age before selecting that image. Raw copies, other formats and ordinary texture bindings retain their previous paths. The default white texel is uniform and matches the GL backend. No guest addresses were hardcoded. The added GPU copies and barriers could affect timing.
- **Shader pack.** Compiled the captured fragment `ba78cbfbbba9d8ef`. All 1,939 earlier entries were checked unchanged. All 46 Run 14 sources verified against the 1,940-stage pack.

### Verification and next test

Built `oot3d_native_game_nro` with `cmake --build build-switch --target oot3d_native_game_nro -j 12`. Logs are in `build-switch/mm3d-build-logs/run14-{build,effects,final,host-audio}.log`. The native deko3d tests now cover both window sizes, R3/menu handling, six depth aliases, partial coverage and effect selection. Those tests, the resolution tests and the host audio tests passed. A Linux probe with a disposable save recorded 14,804 draws and 1,481 DSP signals over 440 VBlanks. Trace analysis matched 8,370 effect texture uses to their producers. This probe exercised guest commands and audio signaling, not Switch GPU execution or a replay of the forest cutscene.

| File relative to both `build-switch/run15/mm3d/` and `sdmc:/switch/mm3d/` | SHA-256 |
| --- | --- |
| `mm3d_switch.nro` | `65d690332d1862d591980a29bc86e14d1781dff1cc84710c02e69f10d5c5b879` |
| `shadercache/deko3d.pack` | `69243c2c2afda86ffa59ab85d9f9a79117cf99fd870948c6008c62ae39ea17b0` |

Keep the existing game, saves and 1.00–1.50× settings. Check the file slots in dual mode, switch back to full, then play the same opening with sound. Save `logs/`, `boot-status.txt` and a short recording under `build-switch/run15/`. Look for `upper LCD viewport=1280x720+0,0` in handheld mode, `shared fill`, increasing `effect_samples` and any shader misses. Compare the trees, background and audio with Run 14. The extent of the visual fixes and playback continuity still need a hardware test.

## Run 16 — Fullscreen controls and the Run 15 effects capture

### Controls

- In fullscreen gameplay, Plus opens the native Items page. Plus on an inventory page sends Back. Minus carries the original Start action for the Notebook. Start keeps its normal meaning on the title screen, during file selection, in name entry and in dual mode. R3 still toggles the two LCDs. L3+R3 still opens host settings.
- `mm3d_controls.h` turns one Plus press into seven guest refreshes of touch at (220, 222), the Items tab in [MM3D-PC's button mapping](https://github.com/Volpe34/MM3D-PC/blob/dac9dd78b397eeb15c0c20c8e25533aa38060ae5/tools/oot3d/native_game_runtime/oot3d_native_a32_window.cpp#L3321-L3368). Back lasts up to four refreshes. Holding Plus across a transition cannot trigger a second action. Scripted input keeps its own button mapping.
- `mm3d_display.h`, `oot3d_native_a32_window_frame.cpp` and `oot3d_native_a32_window_input.cpp` use the active MM3D page to present the live lower LCD on the left and the upper LCD on the right. At 720p the grid occupies 720×540 from y=90. Touch uses the same fitted rectangle. Gear, Items, Map and Masks share the layout. The guest owns equipment, item descriptions, tab changes and saves. No OoT pause code or inventory data is used.
- Right stick uses the existing mapped C-stick sample and dead zone. The Switch supplies the two camera axes directly. No physical Circle Pad Pro, pairing, save edit, IR device or guessed screen tap is needed. Existing aim motion, audio, timing and graphics settings stay in place. Free look and first-person item aiming need separate hardware checks.

### USA v1.1 verification

The new callbacks are limited to four sorted whole-AOT block entries in `oot3d_native_a32_candidate_dispatch.cpp`. The session in `oot3d_native_a32_window_session.h` owns their state. Setup checks the mounted instructions and screen table first and logs failure with controls disabled on mismatch. The OoT callback list stays empty. `oot3d_native_a32_window.cpp` reports the verified count after mounting. No generated C++ edits or regeneration are needed.

Checked each address in the local `work/code_thumbfree.bin` by ARM disassembly, matched the generated block entry and traced live registers on Linux using a disposable save. The relevant local probes and logs are under `build-switch/run9-native/` and `build-switch/run15-check/`.

| Guest PC | Evidence and action |
| --- | --- |
| `0x005BB854` | After slot selection, the call at `0x005BB850` returns from `0x001EE25C`. The guest compares R0 to 1. The other branch leads through the file state machine to the extra-pad dialog at `0x00602800`. At refresh 544 both R4 and the active screen were `0x006F79DC`. Only then supply 1 for this comparison. The trace reached the normal continuation at `0x005BB878`. |
| `0x0014F550` | Play update entry. Live R0 matched `*(*0x0072F5C0 + 0x16C)`, the play object's callback at +0x104 matched the entry and its type byte at +0x13D was 4. Require Main with no transition. Only write the float pair at +0x80 and +0x84, scaled to ±60. The guest passes play +0x28 to `0x002183B8` which reads the pair at +0x58. This also matches [MM3D-PC's camera measurements](https://github.com/Volpe34/MM3D-PC/blob/dac9dd78b397eeb15c0c20c8e25533aa38060ae5/tools/oot3d/native_game_runtime/oot3d_native_a32_window.cpp#L2024-L2064) and the [pad layout](https://github.com/leoetlino/project-restoration/blob/dcb583cd41d61ed8636fe29f65110a4fdac40059/source/game/pad.h#L38-L76). |
| `0x00206A74` | The stick magnitude check requests free camera mode 0x1F. The first accessory comparison would restore the old mode at `0x00206A78`. Supply R0=1 here only for the live play context in R6. |
| `0x00206D68` | A second comparison would discard the selected mode at `0x00206D74`. Same guard. Both calls target `0x001EE25C`, both returned 0 in the probe and both used the same R6 as play. The global accessory function remains unchanged. The game still chooses camera mode and handles target locks. |

The active and pending screen pointers at `0x0072F5C4` and `0x0072F5C8` follow the [screen context and page table](https://github.com/leoetlino/project-restoration/blob/dcb583cd41d61ed8636fe29f65110a4fdac40059/source/game/ui.cpp#L14-L35) at `0x0072F5BC` and `0x00656B00`. The trace matched Main `0x006F6954`, Items `0x006F42E0` and the pending pointer during transitions. A signature failure keeps the R3 path available.

### Why effects can slow this build down

The final session in `build-switch/run15/logs/perf.txt` has a GPU-heavy interval. At host frame 12,750 the GPU averaged 9.62 ms busy with 24.41 FPS. At 13,350 it averaged 94.53 ms busy with 10.62 FPS even at 1.00× resolution. A 30 FPS frame has 33.33 ms. Other intervals still show substantial guest work with an idle GPU. The log lacks location labels, so it cannot identify a particular spell or light.

The last `deko3d.txt` report counted 106 missing stages and 588,066 fallback draws out of 2,500,874. The optional OoT per-pixel lighting path counted zero eligible lit draws. A missing specialized shader makes the GPU run a larger general program for each affected draw. The original port documented this in [the Forest Temple and Phantom Ganon investigation](SWITCH_PORT.md#L7450-L7519). It compiled captured shaders offline and used dynamic resolution. Run 15 already used dynamic resolution. The Run 16 pack includes all 106 previously missing keys, plus 288 other variants. All 1,940 previous entries matched byte for byte. The pack reader verified all 152 Run 15 captures in 2,334 stages, with zero compile failures. The effect on frame rate still needs measurement.

To reproduce from the previous pack, start with Run 15's pack in `build-switch/shadercache/` and run `python3 -B scripts/switch/build-mm3d-shaders.py build-switch/run15/logs/deko3d_shaders`. The local build cache already contains the new pack. No shader files are tracked.

### Run 16 verification and SD install

The Switch build passed with `cmake --build build-switch --target oot3d_native_game_nro -j 12`. The Linux CTR host suite and deko3d layout tests passed, including signature rejection, button routing, axis limits, neutral input, camera guards and inventory grid fit at 720p and 1080p. See `build-switch/mm3d-build-logs/run16-{build,host,pack}.log`.

The early camera probe measured zero yaw change with stick input alone. With both camera checks handled, the final four-site probe (`build-switch/run15-check/final.log`) ran 1,530 guest VBlanks and 68,381 draws on a disposable save. The game entered Main at 547, selected free camera mode 0x1F, turned in both directions, opened Items at 1,014 and returned to Main at 1,083. Vertical input moved the camera eye Y from about 106 to 259. The game still rotated slightly after release, about 0.66 degrees from refresh 1,401 to 1,521. Explicit zero and the guest default gave the same result. The trace samples guest axes before injection. Check for sustained drift on a stationary Switch before attributing this to controller calibration or camera movement. The probes do not exercise Switch GPU presentation, physical touch, weapon aiming or audible playback.

Copy just these files from `build-switch/run16/mm3d/` to the same relative paths under `sdmc:/switch/mm3d/`. Keep the game data, saves and all settings. To compare shader performance independently use the Run 15 NRO with the Run 16 pack first. Both old files remain under `build-switch/run15/mm3d/`.

| Relative path | SHA-256 |
| --- | --- |
| `mm3d_switch.nro` | `9afba9d71f817e97d97d0cd879099a64ff0c79ac2ec1e849c146e3c96ce1df6b` |
| `shadercache/deko3d.pack` | `604f9175f7dbc4e92c461aff0886ec8cbf214de7130e18722250f2099fa931f9` |

Load the same slot in fullscreen. Check for the extra-pad prompt, pan and release both axes, aim an item, open Items with Plus, select a tab by touch, back out with Plus, and toggle R3. Repeat the slow effects scene with sound. Capture `boot-status.txt` and `logs/` in `build-switch/run16/`. Look for the controls verification, file-select continuation, first C-stick sample and inventory page lines. Compare `missing`, `uber` and GPU `busy_ms` for the same scene and settings.

## Run 17 — File selection and graphics preparation

### Run 16 evidence

- `build-switch/run16/boot-status.txt` shows four verified hooks and native 30 FPS timing. The last session in `logs/perf.txt` reached 19.66 FPS in the 150-frame window ending at host frame 450, around file selection and loading. The game thread spent 49.04 ms in the guest and the GPU averaged 6.1 ms busy. The 20.05 ms of guest execution nested inside PICA submission already counts toward guest time. There were zero fallback draws through frame 450. The old log does not identify the exact first and last menu frames.
- The Linux command trace shows two 819,200-byte color clears and two equally sized depth clears per typical file-select frame. The host reproduces the clears in guest memory even for GPU-deferred fills. The old loop allocated a temporary and performed a remainder operation per byte across all 3,276,800 bytes.
- The window ending at 6,000 reached 19.8 FPS and 48.6 ms GPU busy. During frames 5,101–6,150 `deko3d.txt` recorded 5,643 additional fallback draws and 47,112 additional effect samples. The log has no area names, so this cannot identify the fountain specifically. The final program report counted 20 missing shaders and 6,245 fallback draws.

### What changed

- `mm3d_controls.h` recognizes the same USA v1.1 FileSelect object verified in Run 16, in either the active or pending screen pointer. No new guest address or callback. `mm3d_display.h` overrides the layout while selecting a file and keeps the manual R3 preference. `oot3d_native_a32_window_frame.cpp` and `oot3d_native_a32_window_input.cpp` use the same layout for presentation, native touch on the right LCD and button routing. The log includes `MM3D file select opened` and `closed` with host frame and screen count.
- `oot3d_native_pica_transfer.cpp` uses the guest memory's bulk fill for repeated bytes. It reuses an immutable 800 KiB pattern for the observed full-size 32-bit depth clear. Other fills use doubling copies with partial elements preserved. Observers, write tracking, bounds checks, GPU clears and interrupt delivery remain active. The watched path retains byte-write accounting.
- `gfx_deko3d.cpp`, `gfx_deko3d_shaders.{h,cpp}` and `gfx_deko3d_shader_pack.h` prepare the packed stages in GPU code memory after scanout and UI setup. The program checks aligned size first and reserves 2 MiB for later embedded stages. Oversized packs keep first-use loading. The CPU copy is released after complete preparation. The renderer logs counts, code size and elapsed time. An empty `sdmc:/switch/mm3d/config/deko3d_lazy_shaders` file restores on-demand loading for comparison. Leave it absent for the normal test.
- This prepares the PC inventory, generated variants and known Switch captures without playing the game or changing saves. It cannot anticipate every material or effect. New misses still save GLSL for the offline compiler. Starting with the Run 16 pack in `build-switch/shadercache/`, run `python3 -B scripts/switch/build-mm3d-shaders.py build-switch/run16/logs/deko3d_shaders`. The current build cache and staged pack already include this update. All 2,334 previous entries matched exactly. All 172 captured keys are present, including the 20 previously missing. The pack uses 10,470,144 aligned code bytes, with no scratch required by any stage.

### Verification and next hardware run

Built `oot3d_native_game_nro` with `cmake --build build-switch --target oot3d_native_game_nro -j 12`. Logs are under `build-switch/mm3d-build-logs/run17-*`. Native CTR host, deko3d backend and PICA transfer tests passed. The transfer tests cover 16/24/32-bit fills, repeated and partial elements, bounds, observers and watched writes. Four representative clears measured about 5.76 ms before and 0.07 ms after on Linux with optimized transfer code. This measures only the clear routine on the host.

The disposable Linux replay recorded automatic dual display at refresh 355, Main and fullscreen at 547, Items at 1,014, and Main again at 1,083. Across 1,530 refreshes it issued 68,381 draws with a byte-identical fill and transfer command trace to Run 16. A host test using a simulated deko3d device checked all 2,354 lookups after preparation and with the optional lazy flag. Actual Switch shader initialization, performance, touch alignment and audio still need hardware verification. See `build-switch/run17-check/` for local checks.

Copy only these files, keeping all data, saves and settings. The prior pair is under `build-switch/run16/mm3d/`.

| Relative to both `build-switch/run17/mm3d/` and `sdmc:/switch/mm3d/` | SHA-256 |
| --- | --- |
| `mm3d_switch.nro` | `de71c188e87cd340b4920438e8db19b903c35424255f29f12441a44bc1626cc0` |
| `shadercache/deko3d.pack` | `079429a00fc1ec551fb3b36009b23f82e996ba49b9ea86b9be722dbb93125b06` |

Start in fullscreen and leave file select visible for several seconds. Check the selected slot by touch, automatic return to fullscreen, Plus inventory and camera. Revisit the fountain twice in one session and note approximate times for comparison. Save `logs/` and `boot-status.txt` under `build-switch/run17/`. Check `shaders: prepared 2354/2354`, fallback counts and GPU busy time. Compare menu timing using the new host-frame markers.

## Run 18 · Item binds and Deku Mask slowdown

### Controls and revision evidence

- `mm3d_items.h` reads the four item IDs and availability flags each guest refresh. `mm3d_controls.h` checks the guest instructions and their literal values separately from the four existing hooks. A mismatch disables the new item features. No extra hook, save writes or equipment patch.
- Verified in the local USA v1.1 `work/code_thumbfree.bin`. The equipment initializer at `0x15e748` loads `0x77532a` from `0x15e7f4`. The slot accessor at `0x1b0f04` loads CommonData `0x7751d8` from `0x1b1248`. The loads at `0x1b0f10`, `0x1b0f24` and `0x1b0f40` give the form at +0x26, usability at +0x13740 plus slot and equipment at +0x152 plus slot. The second usability literal at `0x1b1258` is `0x788918`. The code around `0x1b1270` and `0x1b12a8` applies the form row only to B. The shared bytes at `0x77532b..0x77532e` are Y, X, I and II. An ID of 0xff means empty and a usability flag of 0xff means disabled.
- Cross-checked the layout and item names in the local Project Restoration reference `build-switch/run15-check/ui-ref/source/game/{common_data,items}.h` and CommonData against the PC port's `mm3d_cheats.cpp`. The two touch points (292, 27) and (292, 212) follow the PC port's `oot3d_native_a32_window.cpp` around line 3366. The local replay verified both by actually changing form.
- The controller preset maps Switch L/R to the two extra HID channels and ZL/ZR to the regular 3DS shoulders. Only the extra channels become bottom-screen touches during play. The first shoulder owns the touch until release, with a four-refresh minimum for quick taps. Real touch and inventory take priority. Leaving play, a disabled slot or a changed item cancels the touch. Releasing and pressing again uses the new item.
- `oot3d_native_a32_window_input.cpp` gets the actual button labels from the active profile. `oot3d_native_a32_window_frame.cpp` draws a small upper-right panel with the existing ImGui font atlas in top-only play. Unavailable items are dim, empty slots show a dash and a fully empty panel hides. Dual screen, file select, inventory and host menus keep their own UI. Form changes log the host frame so the next performance trace can be aligned with actual transformations.

### Measurements and renderer changes

Run 17's `perf.txt` contains multiple sessions. Use the last session matching `deko3d.txt` through host frame 6450. The 150-frame window ending at 4650 ran at 21.67 FPS with 36.35 ms average GPU busy time, a 137.19 ms peak, 23.36 ms average CPU fence wait, 5,130 fallback draws and 103 effect samples. The window ending at 6300 had 21.72 FPS, 36.72 ms GPU busy, 6,243 fallback draws and 101 effect samples. At 6450 the rate recovered to 30.02 FPS, 5.63 ms GPU busy and zero new fallbacks. These are correlations. Run 17 had no form marker or individual pass timings.

A disposable local whole-AOT run logged the shader requested for every draw and each framebuffer operation. The baseline used touch directly. The second run used the new controls, with the Deku Mask moved from I to II in test RAM between presses. The two runs had identical fill and transfer traces in both windows. The first sampled form changes were Deku to human at refresh 760 and human to Deku at 1170.

| Guest refresh interval in touch baseline | Draws | Draws missing a specialized shader in Run 17 | Missing in Run 18 | 512×400 to 256×200 copies |
| --- | ---: | ---: | ---: | ---: |
| 660–749 before | 4,770 | 0 | 0 | 0 |
| 750–969 mask off | 11,265 | 2,553 | 0 | 63 |
| 1160–1439 mask on | 16,344 | 5,626 | 0 | 105 |

- The existing pack lacked 27 replay stages and 48 of the Switch's 220 captured stages, with 11 in common. Run 18 has 4,341 stages including related lighting variants. All 2,354 prior entries are byte-identical. The new pack contains every captured key. Only exact matches are used. This measures coverage, not the resulting FPS. The canonical pack in `build-switch/shadercache/` was updated too. To refresh it, run `python3 -B scripts/switch/build-mm3d-shaders.py build-switch/run9-native/run18-stages build-switch/run17/logs/deko3d_shaders` with any additional capture directories appended.
- `gfx_deko3d_pica_draw.cpp` now resolves the existing GPU effect first and passes the selected handles to `gfx_deko3d_pica_resources.cpp`. This avoids preparing a CPU texture that would be overwritten. The image age, namespace, format and size checks still apply. The original scene copy, blur passes, barriers, blending, lighting, resolution and audio path remain intact.
- `gfx_deko3d_device.cpp` collects GPU timestamps after the existing frame fence. In `perf.txt`, look for `fx_copy`, `fx_draw`, `lit_draw` and `fallback_draw` with suffixes `_ms`, `_max_ms`, `_frames`. These time the first matching command group per frame, with composite taking precedence over fallback, then lighting. They do not measure the total cost of all draws. No extra CPU wait or framebuffer readback.

### Checks and installation

Built `oot3d_native_game_nro` with 12 jobs. Host control and renderer tests passed. A separate controller-preset test checked physical L, R, ZL, ZR, X and Y. Headless ImGui tests at 1280×720 and 1920×1080 verified panel bounds, one draw command and no draw when empty. Host audio resampler, stretcher and stream tests passed. A simulated shader device loaded all 4,341 entries in eager and lazy modes. Local probes are under `build-switch/run18-check/`. Switch GPU timing, visual quality, controls and audible playback still need a hardware check.

Copy just the two files below. Leave config, saves and game data in place. The Run 17 pair remains under `build-switch/run17/mm3d/`.

| Relative to both `build-switch/run18/mm3d/` and `sdmc:/switch/mm3d/` | SHA-256 |
| --- | --- |
| `mm3d_switch.nro` | `42f46deeeeb7fe56437a489e7bcbdac11e1f7fe543941d7dcd6b171134374add` |
| `shadercache/deko3d.pack` | `943570f282919283c8a7e54fa7fc13eafec1be820e482ce409d38d84540b33ae` |

On Switch, check the four labels after reassigning an item, targeting and shield, both directions of the mask transition twice, and audio through the effect. Keep `boot-status.txt` and `logs/` in `build-switch/run18/`. Check for `MM3D item controls verified`, `prepared 4341/4341` with default settings, the form markers and the GPU samples.

## Run 19 · Wallet, item icons and Ocarina

- The fullscreen overlay in `oot3d_native_a32_window_frame.cpp` puts a green gem and live rupee count at bottom left even when no items are assigned. `mm3d_items.h` reads the unsigned 16-bit value at CommonData + 0x140 (`0x775318`), checked against the PC port's `mm3d_cheats.cpp` kRupees and the PlayerData rupee field. Same USA v1.1 guards as Run 18. No guest writes.
- `mm3d_item_icons.h` uses original ImGui shapes keyed by the same live item IDs as the old labels. These are simplified pictograms. Similar items share base shapes and differ in color or details. No textures to install or framebuffer reads. The panel retains physical button letters and dims unavailable items.
- In gameplay D-pad Left sends one seven-refresh touch to (27,208), verified against the PC shortcut in `oot3d_native_a32_window.cpp`. The game controls ownership and usability. A held button cannot repeat the tap. Directional input remains native on the instrument screen and in menus. R3 still toggles both screens.
- Host controls and renderer tests passed including a wallet change from 999 to zero, Ocarina hold and release routing. The headless ImGui test checked IDs 0 through 95 at 1280×720 and 1920×1080 with one draw command. No changes to audio, deko3d or shader pack.
- Built `oot3d_native_game_nro` with 12 jobs. Copy `build-switch/run19/mm3d/mm3d_switch.nro` to `sdmc:/switch/mm3d/mm3d_switch.nro`. SHA-256 `dd0c2bce87ac43dbc273c8a77431dc5fbc9774b3bb02c7432ad537b4989920de`. Keep Run 18's pack, saves and settings. Check the wallet, icons after a swap and Ocarina during normal play.
- Local whole-AOT replay in build-switch/run19-check/owned.log entered the native Ocarina page at refresh 1218 after D-pad Left at 1160. Only the disposable replay supplied the instrument in test RAM, using inventory slot zero from HasOcarina in the local reference. The original replay without it remained in gameplay.

## Run 20 · Docked assignment and game icons

- In Items or Masks, highlight a cell with the controller and tap L to assign I or R to assign II. Wait for the short drag to finish. Gameplay shortcuts are unchanged. `mm3d_controls.h` uses the verified active page object from the existing screen table and reads its packed cursor at +0x18. Source evidence is the local MM3D-PC `oot3d_native_a32_window.cpp` around lines 7030–7036 and 3413–3423. The replay confirmed the page, cursor and resulting assignment. The Items grid is 5×4 and Masks is 6×4. The game handles ownership, swapping and save changes.
- As in PC `triaevum_screen_layout.cpp`, the touch holds the cell, moves to the slot and releases. The Switch version counts 29 guest refreshes so a frame drop cannot skip the gesture. Real touch, page changes and backing out cancel the drag. Invalid cells and held buttons do not start another one.
- `oot3d_native_a32_window_frame.cpp` requests an existing lower LCD snapshot in top-only play for populated slots. `PicaScanoutRegion::ItemSlots` selects which crops to draw. `gfx_deko3d_pica_draw.cpp` uses MM3D-PC's kMm3dSlotButtons rectangles (around line 5465), reordered to Y, X, I, II. The renderer draws only those rectangles using the existing scanout shader and scissor, without clearing the scene or downloading pixels. These are live crops of the complete LCD, so some frame art or slot backgrounds can appear. The separate simplified icon header is no longer used. Button letters and the wallet stay in ImGui.
- Host tests passed for both grids, release timing, invalid columns, holding and cancellation. Headless ImGui bounds checks passed at 720p and 1080p. These tests do not display deko3d output. On hardware, check crop alignment with all four slots populated and check swapping while docked. No audio or shader pack changes.
- Built with 12 jobs. Copy `build-switch/run20/mm3d/mm3d_switch.nro` to `sdmc:/switch/mm3d/mm3d_switch.nro`. SHA-256 `e5b867a38a1385c3aa535b5bc4b7e5d46664f27f665487aca72a060bf53ec375`.
- Disposable AOT probes under `build-switch/run20-check/` confirmed L assigned item 0x06 to I by refresh 990 (test.log). R assigned 0x09 to II, then replaced it with mask 0x3e by refresh 1240 (verify.log). The test inventory was supplied only in replay RAM.

## Run 21 · Ocarina, song list and Gear

- `oot3d_native_a32_window_frame.cpp` adds a D-pad graphic with Left highlighted beside the fullscreen wallet. The instrument uses the inventory split with both LCDs live, a Down prompt for Song list and B for Back. Leaving the instrument restores the player's layout. Manual dual screen stays dual. The inventory footer shows Minus for Gear or Items and Plus to leave.
- `mm3d_controls.h` maps Minus in the fullscreen inventory to Gear, and Minus in Gear back to Items. A direct Gear touch while Items was open did nothing in the first local probe. The shortcut now backs out, waits for Main, then taps the requested tab. Holding Minus across that transition cannot trigger the gameplay notebook. A manual touch, Back, Plus or timeout cancels the pending transition. The D-pad remains available to move the inventory cursor.
- On the Ocarina page, Down sends one seven-refresh tap at (292,222) per press. The local MM3D-PC reference in `oot3d_native_a32_window.cpp` around lines 3366–3368 and 3397–3401 supplies the Gear (27,120), Items (220,222) and song-list coordinates. No new guest hooks or memory addresses in the runtime.
- Disposable whole-AOT probes in `build-switch/run21-check/` confirmed Items at refresh 785, Gear at 930 and Items again at 1165. During instrument play, Down at 1310 and 1450 reproduced the native touch transition and reversed it. The page remained Ocarina throughout. The probe observed the screen state at offset 0x40 changing from 1 to 0 and back. The runtime leaves that state to the game. No audio, shader or deko3d changes.
- The Switch build, host control tests including held Minus, backend tests and headless ImGui checks passed. Replace only `sdmc:/switch/mm3d/mm3d_switch.nro` with `build-switch/run21/mm3d/mm3d_switch.nro`. Check prompt visibility, both toggles and the return to fullscreen on hardware.
85ed776ec95ee8198fc3498c4fa8f13966dc66d5a9d493e9915537fa29c06f6e  build-switch/run21/mm3d/mm3d_switch.nro
