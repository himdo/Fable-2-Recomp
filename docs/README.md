# Docs

Every fix and feature has its own folder with two files:

- **`technical.md`** for developers: symptom or goal, root cause or design, what changed (with file paths), how it was verified and what wasn't tested.
- **`overview.md`** for players and non-developers: what people saw before, what's different now, and anything they need to do.

Both files start with the same header: `Status` (merged / open PR / no commit yet), `Commits` (short hash and PR number of the work on master) and `Last checked against` (the master commit the doc was last checked against). Fixes live in `fix/`, features in `feature/`. Guides and reference material that aren't tied to one change live in `reference/` and don't need a pair.

When you finish a fix or a feature, add or update its folder and its row below. Refer to game functions by their names in `fable_2_manifest.toml`, and name any you worked out that still have a generic `sub_` or `ProcessAndProcessAndProcessN_` name: the long-term goal is a readable decompilation that supports modding, so what you discover belongs in the manifest. Claude Code users can run `/work-doc`. Never paste game text, dialogue, scripts or asset data into a doc; paraphrase instead.

## Fixes

| Fix | Status | Commits | Summary |
| --- | --- | --- | --- |
| [alt_tab_script_crash](fix/alt_tab_script_crash/overview.md) | merged | c5c80ff (#189), 266f181 (#195) | Crash after alt-tab: the direct mouse camera started a game script from the render thread |
| [amd_gpu_hang](fix/amd_gpu_hang/overview.md) | merged | SDK 0fe6654 (rexglue-sdk#29), pin in 2df8825 (#158) | RX 7000/9000 GPU hang in Wraithmarsh: negative relative constant index read 4 GB away |
| [fortunes_tower_hint_overlap](fix/fortunes_tower_hint_overlap/overview.md) | open (branch fix/fortunes-tower-hint-overlap) | — | Fortune's Tower drew "Adjust Bet" under "Take Offer": a long fade-in on the hint outlived the deal's fade-out; the patched movie now lets the newest fade on a clip win |
| [fps_cap](fix/fps_cap/overview.md) | merged | 73d89b0, 62b4db2, d28da25 (#143), e0c69c0 (#135) | The game's 30 FPS lock, and vsync presenting at refresh + 30 |
| [gamble_minigames](fix/gamble_minigames/overview.md) | not merged yet | — | Pub gambling games on PC: kept 16:9, a mouse pointer with hover and click on the board, menus and dialogs, keycap prompts that switch with the device, table controls in `[input] pubgame_key_map` |
| [gui_lua_pending_race](fix/gui_lua_pending_race/overview.md) | open PR #308 | c6335af | The GUI hooks read the console's GUI Lua queue without its lock while a resize or a console command added to it; they now check a flag set under the lock (from PR #301) |
| [high_tick_rate_side_effects](fix/high_tick_rate_side_effects/overview.md) | no commit yet (research only) | — | Job minigames and other tick-counted timers run fast with High Tick Rate; per-system plan |
| [integrated_graphics_crash](fix/integrated_graphics_crash/overview.md) | merged for laptops with a graphics card; open for machines with only built-in graphics | 4d58a5f (#55) | Crash after the opening cutscene on integrated graphics |
| [linux-keyboard-controls](fix/linux-keyboard-controls/overview.md) | open (branch fix/linux-keyboard-controls) | — | Keyboard and mouse controls were Windows-only: the input bridge read Win32 directly. A Win32/SDL3 platform layer (src/input/host_keys.h) ports the keyboard-to-gamepad map, mouse look and the host hotkeys (F4/F5/F8/F9, photo mode) to Linux |
| [linux-startup-message-boxes](fix/linux-startup-message-boxes/overview.md) | open (branch fix/linux-keyboard-controls; SDK branch linux-message-box) | — | The startup error dialogs (missing default.xex or data/, hash mismatch, incomplete content, broken config) were stderr-only on Linux: ShowSimpleMessageBox now shows a native SDL3 message box, like MessageBoxW on Windows |
| [loading_quad_save_load_crash](fix/loading_quad_save_load_crash/overview.md) | open PR | — | A language change (after a save load) crashed in the game's language-record search; broken record links are now guarded |
| [main_menu_crash](fix/main_menu_crash/overview.md) | merged | afebcc5 | Source builds crashed at the main menu; repeated memory reserves must fail |
| [player_reports](fix/player_reports/overview.md) | no commit yet (research only) | — | Open reports: i7-3770 crash (master builds without AVX), slow menus, Android textures, AMD driver, notification black screen |
| [prologue_dialogue_silent](fix/prologue_dialogue_silent/overview.md) | open PR #276 (not reproduced; opt-in option; SDK [#51](https://github.com/himdo/rexglue-sdk/pull/51)) | 99e90d3, d96d8f1 (research), dcf8751 | #263: no audio for the balcony dialogue in the prologue; the game always mixes 5.1, and a device that reports surround but plays only front L/R loses the rear; new `[audio] output_channels` (launcher: Audio → Output) can force the stereo fold (SDK cvar `audio_output_channels`) |
| [pub_game_text_glitch](fix/pub_game_text_glitch/overview.md) | fixed, confirmed in game; open PR #290 (SDK part merged: [rexglue-sdk#58](https://github.com/himdo/rexglue-sdk/pull/58)) | SDK dadba2b | Letters in the pub games sometimes draw broken: a CPU write to a texture while it was being loaded was missed, so a new letter never reached the GPU (confirmed by an in-game A/B test) |
| [release_white_screen](fix/release_white_screen/overview.md) | open (branch fix/linux-wayland-whitescreen) | — | The Linux Release build held a white window for 10-40 s at startup while Debug/profiler started in 2-5 s: inlining in the runtime's rexcore+rexruntime delays the guest's first video; those two libraries now build -O3 without inlining (clang) |
| [rendering_and_performance](fix/rendering_and_performance/overview.md) | merged | #143, #148–#151, #158, SDK #25–#28 | 1.6 speed-ups and the tree flicker and logo flash they exposed |
| [runtime_fixes](fix/runtime_fixes/overview.md) | merged | 724495a, 359d3a1 (#148), e0c69c0 (#135) | Audio fallback, frame limits, async pipeline wait, dog fur depth bias, and how the SDK is built |
| [text_item_hook_overhead](fix/text_item_hook_overhead/overview.md) | open PR #309 | a2b767e | The UI text hooks stop keeping an unused list of drawn elements and read the text-probe and DEADBEEF switches once instead of per text item (from PR #301) |
| [title_bar_fps_overcount](fix/title_bar_fps_overcount/overview.md) | no commit yet (branch Feature/WindowVulkanRenderer) | — | With VSync on the title bar reported refresh + guest FPS (120 on a 60 Hz screen): the vsync present gate's skipped paints were counted as presents. New `PaintResult::kPresentSkipped` in the SDK, so `present_count()` counts what the display received |
| [two_controller_black_menu](fix/two_controller_black_menu/overview.md) | merged | a4b0274 | Black main menu when a second controller pressed A |
| [vulkan_green_glow](fix/vulkan_green_glow/overview.md) | open (branch fix/vulkan-green-glow; SDK branch fix/vulkan-green-glow) | — | Green dot grid and glow on glass and shiny surfaces in the Vulkan mode: the SPIR-V translator emitted a redundant predicated jump as a real branch, splitting 2x2 quads and corrupting explicit-gradient texture fetches |

## Features

| Feature | Status | Commits | Summary |
| --- | --- | --- | --- |
| [ai_assisted_naming](feature/ai_assisted_naming/overview.md) | no commit yet (research only) | — | What 2026 research says about AI agents naming functions, and the project's AI disclosure |
| [benchmark](feature/benchmark/overview.md) | bb79306, adbb4dc, f0d5a65, 53b665e (in progress; branches feature/benchmark and feature/benchmark-bowerstone) | — | An in-game benchmark ending in a current / previous / difference table: Memory Lane with 20 placed guards repeats within 1.6% (frozen) and 2.8% (living) across eight restarts, saves stay safe, and what the build has to respect |
| [brazilian_portuguese](feature/brazilian_portuguese/overview.md) | merged | 449a9f0 (#242) | Install or remove a Brazilian Portuguese text pack from the launcher and select it in the game |
| [console_commands](feature/console_commands/overview.md) | merged | 4f0afe5 (#127) | The `f2` developer console and its command reference |
| [console_screenshot](feature/console_screenshot/overview.md) | merged | 0c0593a (#265) | A console `shot` command that saves the game's frame as a PNG, in Release builds and in scenarios; all screenshots (photo mode too) now have the window's shape instead of a squeezed 16:9 |
| [cut_content](feature/cut_content/overview.md) | no commit yet (research only) | — | Cut-content leads ranked by evidence: the Singing Sword's scripts are on the disc; website and CE unlocks already ship |
| [difficulty_settings](feature/difficulty_settings/overview.md) | merged | d7b8f92 (#257) | Pick Easy, Medium, Hard or Hardcore on New Game (Hardcore+ saves on quit only), change it in Pause > Options > Game; gold, prices, enemy damage and health, and XP follow the level, shown on the Continue screen |
| [enable-coop](feature/enable-coop/overview.md) | open PR #272 | — | Two-player co-op: enable it and pick each player's device (keyboard or a gamepad) from the launcher; player 2 only connects once you are in the game, so the main menu can't go black, the join screen works instead of freezing, and the button prompts carry a key and a button at once when the two players are on different devices |
| [fit_window](feature/fit_window/overview.md) | merged | 4f0afe5 (#127) | Render at the window's aspect ratio, with the HUD and menus following |
| [function_mapping](feature/function_mapping/overview.md) | no commit yet (research only) | — | Proposed evidence levels E0–E5, session template, metrics and mapping priorities |
| [function_naming](feature/function_naming/overview.md) | merged | f451b72 (#238) | Manifest names for the 22 functions recent PRs relied on |
| [german_goty_support](feature/german_goty_support/overview.md) | merged | bfcc5d6, 77059af | Accept the German GOTY XEX alongside USA/Europe |
| [guest_patches](feature/guest_patches/overview.md) | merged | cab738b, #208, #210, #226, #228 | Xenia-style guest patches, mid-asm hook patches and their `[patches]` switches |
| [hardware_probe](feature/hardware_probe/overview.md) | no PR yet (branch feature/performance-tracking) | 5c65a74 | Launcher "Your PC" panel: GPUs (and which one the game uses), CPU with P/E cores, memory, display, SSD/HDD and Steam Deck, read with DXGI/DXCore and Win32 or sysfs; warns about power-saving GPU settings and built-in graphics only. Groundwork for recommended settings |
| [legal_and_distribution](feature/legal_and_distribution/overview.md) | research; its proposed test merged | 1a5bc57 (#250) | Late-2026 recomp takedowns, the no-game-data distribution rules, and the test that git tracks no game files |
| [localization](feature/localization/overview.md) | merged | 57dfcbf (#273) | Key-id based strings in a single `locales.txt`, with an English fallback, per-string credit/human tracking and a launcher top-bar selector |
| [lua_string_lookup](feature/lua_string_lookup/overview.md) | open PR | — | Search a world Lua string bucket once and stop at the first matching key |
| [linux-debug-profiler-builds](feature/linux-debug-profiler-builds/overview.md) | open (branch fix/linux-wayland-whitescreen) | — | `./build.sh -debug` and `./build.sh fable_2_profiler` work on Linux (mirroring build.cmd): the Debug build's state-probe crash and its Windows-only remote-control/JSON headers are fixed, and the profiler build (Release + symbols) gets its own directory |
| [linux-launcher](feature/linux-launcher/overview.md) | open (branch fix/linux-keyboard-controls) | — | The settings launcher unified on Avalonia for Windows and Linux (the WPF UI retired): graphics, presets, co-op, keybinds, patches, photo mode, ISO extraction, locale selector, PT-BR pack and updates, built by `build.cmd launcher` / `./build.sh launcher` into a double-clickable executable to move next to the game |
| [manifest_naming_check](feature/manifest_naming_check/overview.md) | merged | 2f46d83 (#249) | A CI check that new and renamed manifest names follow the naming rules and have a comment |
| [mouse_aim](feature/mouse_aim/overview.md) | merged | 49c70ab (#183) | The mouse moves the ranged aim reticle; highlight release |
| [mouse_camera](feature/mouse_camera/overview.md) | merged | 80e8361 (#177); follow-ups c5c80ff (#189), aae1116 (#227) | Direct mouse camera: a fixed angle per count, no stick top speed or coast |
| [perf_history_screen](feature/perf_history_screen/overview.md) | no PR yet (branch feature/performance-tracking) | 86979d5, ba9adf1 | The launcher's Performance window and last-session card: each recorded session's FPS, lows, stutters, pacing and what held it back, a frame-time chart and a slowest-frames curve, A-vs-B compare with the settings that differ, pin/delete, Copy summary and a scrubbed bug-report export |
| [perf_session_log](feature/perf_session_log/overview.md) | no PR yet (branch feature/performance-tracking) | 5c5e766 | `[perf] session_log`: every play session writes `perf/sessions/<date-time>/` (session.json with the PC, settings and a summary; frames.csv with every frame's time, sections, host work and gameplay/menu/loading/photo state; seconds.csv), from the SDK frame recorder's new incremental read; the data for the launcher's performance history |
| [performance_settings](feature/performance_settings/overview.md) | no PR yet (branch feature/performance-tracking) | adf5474 | Every setting that affects performance (with measured gains), what changed in 1.7, ranked optimizations, a tester protocol, and the plan for a per-session performance history and hardware-based recommended settings in the launcher |
| [player_complaints](feature/player_complaints/overview.md) | no commit yet (research only) | — | What players complained about in 2008–2009, and what the recomp already covers |
| [prefer_performance_cores](feature/prefer_performance_cores/overview.md) | merged | 431d23c (#260) | Keep the game on the performance cores of hybrid Intel CPUs (Windows 10 has no Thread Director) |
| [qol_candidates](feature/qol_candidates/overview.md) | no commit yet (research only) | — | Reasonable (R1–R19) and out-of-scope (U1–U10) fixes and features, with what each builds on; achievements and website items already work |
| [recomplauncher_support](feature/recomplauncher_support/overview.md) | open (branch feature/recomplauncher) | — | Issue #244: `recomplauncher.json` in every release (the player's disc, a windowless setup step that copies the game files out of it, the settings the game's page shows, the saves folder), one data path for saves, caches, settings and logs when RecompLauncher starts the game, no second updater beside it, and a Linux release (`./build.sh package`) that ships the folder as both a tarball and an AppImage |
| [recommended_settings](feature/recommended_settings/overview.md) | no PR yet (branch feature/performance-tracking) | 5ffc7c2 | Recommended settings replace Quick presets: Low/Medium/High/Ultra (+ Steam Deck) from `presets.json` (placeholder values), picked from the hardware probe, with machine fills (output, FPS cap, P-cores, preload), a change list before applying, Custom detection, Revert and a one-time first-launch question |
| [recomp_board_file](feature/recomp_board_file/overview.md) | open (branch feature/recomp-json) | — | `.recomp.json` at the root: what the project says about itself (game, original discs, type, status, targets, toolchain, help), for recomp.board and other lists to read instead of guessing from the README, with a test that keeps its disc list in step with `constants/game_versions.json` |
| [recomp_landscape](feature/recomp_landscape/overview.md) | no commit yet (research only) | — | Other Xbox 360 recomps and what Fable 2 Recomp can borrow from them |
| [renderer_selector](feature/renderer_selector/overview.md) | no commit yet | — | A Renderer dropdown next to the launcher's Save/Play buttons: D3D12 or Vulkan on Windows (D3D12 default), Vulkan only on Linux. The pick is written to the game's `gpu_plugin` cvar (`fable_2.toml`), so the game chooses its backend from config and remembers it — no command-line argument |
| [scenario_runner](feature/scenario_runner/overview.md) | merged | 75b4475 (#264) | Plays a list of console commands in the running game through `console\in.txt` and reports pass or fail |
| [shadow_bias](feature/shadow_bias/overview.md) | merged | 88ed080 (#268) | Sun shadow caster bias: four adjustable `[patches]` keys |
| [shadow_quality](feature/shadow_quality/overview.md) | merged | 50778ec (#253) | Sun shadow edges: fine grain at higher internal resolutions, and an adjustable filter radius |
| [test_suite](feature/test_suite/overview.md) | merged | 8957735 (#166), be11165 (#174), ffa15b3 (#196), c764cba (#197), 5cc6513 (#229), #249–#251 | Known bugs (strict xfails), coverage gaps and quirks of the test suite |
| [tester_builds](feature/tester_builds/overview.md) | open PR #275 (playtest scripts; the rest is a proposal) | 2a5723a, 6801b58, c01d29b | Playtest scripts that install the tools and build any branch from the tester's own disc image, and how testers could get PR builds without building |
| [title_bar_renderer_fps](feature/title_bar_renderer_fps/overview.md) | no commit yet | — | The window title bar carries the game's name, the selected renderer and a live rate pair (`FPS/Host: real/internal`): the real system's present rate and the guest's internal frame rate, sampled once a second by a background thread |

## Reference

| Doc | What it is |
| --- | --- |
| [hotfunc_overrides.md](reference/hotfunc_overrides.md) | How strong-symbol overrides of recompiled functions work, and the rules for hand-tuned ones |
| [gui_lua_bridge.md](reference/gui_lua_bridge.md) | The bridge into the GameFace GUI Lua state, with addresses |
| [lua_call_shapes.md](reference/lua_call_shapes.md) | Generated by `tools/lua_callshapes.py`: how many arguments the game's scripts pass to each engine function |
| [icon_button_a_notes.md](reference/icon_button_a_notes.md) | Research on where the A-button icon is loaded and drawn (the related branch isn't merged) |
| [research/](reference/research/README.md) | Index of the November 2026 research: summary, what to investigate next, and links to its fix and feature pairs |
| [analysis/](reference/analysis/) | Raw address lists from a function-seed scan |
| [screenshots/](reference/screenshots/) | Images used by other docs (the launcher README) |
