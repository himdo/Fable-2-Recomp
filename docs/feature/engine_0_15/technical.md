# ReXGlue SDK 0.15: technical notes

**Status:** open PR #353 · **Commits:** 5a6be31, dfaced4, 912ec42 · **Last checked against:** 1940984

## Goal

Run the game on ReXGlue SDK 0.15.0 with the features it had on the project's fork of SDK 0.10.

## Design

| SDK 0.10 | SDK 0.15 |
| --- | --- |
| `generated/rexglue.cmake` | `rexglue_project` and `rexglue_setup_target` from the SDK package |
| CMake target `fable_2_recomp` | `fable_2_recompiled` |
| Codegen, then a second configure on a fresh tree | One build: the generated `sources.cmake` is a configure dependency |
| `rexruntime` and the plugin `rexgpu-xenos` | Libraries, modules and drivers next to the exe (see Runtime files) |
| A separate Vulkan plugin build (`tools/build_sdk_vulkan.cmd`) | Every Windows build has both drivers; `gpu.driver` picks one |
| `REXCVAR_DEFINE_*` in `src/main.cpp`, flat names | `REX_SETTING` in `src/core/fable2_settings.h`, scoped names |
| SDK cvars set in `src/core/fable_2_app.h` | `ConfigureEngine` in `src/core/fable2_engine_settings.h` |
| Mouse look read how far the cursor moved | It reads the locked mouse's motion, with `SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE` on: the system's pointer speed and acceleration still apply |
| The global lock behind `mfmsr`/`mtmsrd` | Only a bit of `ctx.msr`, see `docs/reference/hotfunc_overrides.md` |

**Verified** in the SDK's sources, in the generated code and in the game, where nothing else is said.

A mid-asm hook that needs `r1` takes `ctx` instead of a register, because 0.15 does not pass `r1` to hooks.

**Manifest.** A function entry inside the body of another function splits that function in 0.15: the first half ends in a call to the second. 186 entries do this, all from the function-pointer scan. 168 are kept. The other 18 are gone from `fable_2_manifest.toml`, because codegen leaves a branch across the split unresolved, and the game stops when it reaches one: `0x82CA4DE4`, `0x82CA4DFC`, `0x82CA5004`, `0x82CA5064`, `0x82CA8128`, `0x82CAB2B8`, `0x82CAB2D4`, `0x82CB4938`, `0x82CB4974`, `0x82CB49B0`, `0x82CB49C0`, `0x82CB8ECC`, `0x82CB8F00`, `0x830033E0`, `0x83003414`, `0x83040FEC`, `0x8304100C`, `0x8304101C`. `0x82BE9F3C` is new: a branch lands on it and it belongs to no function.

The kept entries need two fixes in the SDK's codegen. Without them the first half of 8 functions called the wrong function (the game crashed at the start), and `0x830F0914` was cut after a debug print. The 9 branches codegen still reports as unresolved come from the trimmed `size` of the switch functions around `0x82C89840` and `0x82C99CB8`, and are the same on 0.10.

### Runtime files

`tools/package_release.py` lists them (`SDK_LIBRARIES`, `WINDOWS_LIBRARIES`), after "Runtime Files" in the SDK's `docs/site/pages/reference/cmake.md`:

- **Linked:** `rexbase`, `rexppc`, `rexkernel`, `rexapp`.
- **Modules, loaded by name at startup:** `rexfilesystem`, `rexhid`, `rexapu`, `rexui`, `rexgpu`, `rexxam`, `rexxbdm`. The game stops when one is missing.
- **Drivers:** `rexgpu-xenos-vulkan`, `rexgpu-xenos-null`, `rexapu-sdl3`, `rexhid-sdl3`, `rexui-sdl3`, and on Windows `rexgpu-xenos-d3d12` and `rexhid-xinput`.
- **SDL3:** `SDL3.dll`, or `libSDL3.so.0` on Linux.
- **`TracyClient`:** only when the SDK was built with Tracy, which `build.sh` and `tools/build_runtime_sdk.cmd` turn off.

### Settings

The last one wins: SDK default, what the game sets (`seed_cvar` and `ConfigureEngine`, from `Fable2App::OnConfigure`), `fable_2.toml`, `REX_*` environment, command line, runtime (F4 menu, console).

The environment variable is the full name in capitals with `_` for `.`: `REX_GPU_VSYNC`, `REX_FABLE2_MOUSE_LOOK`. The old names don't work there. They do on the command line and in `fable_2.toml`, except `disable_msaa`, `invert_camera` and `invert_aim`: they belong in `fable2_config.toml`, and on the command line they are `--fable2.disable_msaa`, `--fable2.invert_camera` and `--fable2.invert_aim`. The same goes for `hud_minimap` and `hud_minimap_zoom_percent`.

#### Settings map

| Old name | Setting | Note |
| --- | --- | --- |
| `game_data_root` | `title.game_root` | |
| `update_data_root` | `title.update_root` | The old name works on the command line only |
| `resolution`, `window_width`, `window_height`, `fullscreen`, `fullscreen_exclusive` | the same under `ui.` | |
| `vsync` | `gpu.vsync` | |
| `frame_limit` | `gpu.xenos.guest_frame_limit` | How many frames the game may finish |
| `frame_limit_vblank_sync`, `frame_limit_vblank_offset_ms`, `frame_limit_at_vdswap`, `hdr_output` | the same under `gpu.xenos.` | |
| `host_frame_limit` | `gpu.frame_limit` | How often a picture is shown. **Not** the old `frame_limit` |
| `guest_vblank_pacing` | `gpu.vblank_rate` | `false` is `1000`, `true` is `0` (the rate of the console's video mode) |
| `resolution_scale` | `gpu.resolution_scale_x`, `gpu.resolution_scale_y` | |
| `anisotropic_override` | `gpu.anisotropic_override` | |
| `swap_post_effect` | `gpu.xenos.swap_post_effect` | |
| `d3d12_adapter`, `vulkan_device` | `gpu.d3d12.adapter`, `gpu.vulkan.device` | |
| `render_target_path_d3d12`, `render_target_path_vulkan` | `gpu.d3d12.render_target_path`, `gpu.vulkan.render_target_path` | |
| `gpu_plugin` | `gpu.driver` | `xenos` is `any`, `xenos-vulkan` is `vulkan` |
| `user_language` | `kernel.user_language` | |
| `gpu_sync_at_frame_start`, `clear_memory_page_state` | the same under `gpu.xenos.` | |
| `frame_recorder` | `gpu.xenos.frame_recorder` | Records Vulkan's sections too. The session log turns it on |
| `log_guest_fps` | `gpu.xenos.log_guest_fps` | |
| `faster_loading`, `idle_boost`, `stall_boost` | the same under `runtime.` | |
| `idle_boost_window_s`, `stall_boost_max_s`, `load_timer`, `load_timer_start_mb`, `load_timer_quiet_s`, `diag_load_profile`, `diag_load_profile_sample`, `diag_stall_ms`, `diag_wait_min_ms` | the same under `runtime.` | No old name |
| `audio_output_channels` | `apu.force_stereo`, `apu.sdl.force_surround` | No old name. `stereo` turns the first on, `surround` the second |
| `audio_maxqframes`, `clock_no_scaling` | `apu.max_queued_frames`, `clock.no_scaling` | |
| `audio_volume_mask_yield`, `audio_worker_high_priority`, `xma_kick_wakes_worker` | the same under `runtime.` | No old name |
| `wait_reg_mem_poll_us` | `gpu.xenos.wait_reg_mem_poll_us` | No old name. The SDK's default is `1000`; the game sets the `200` it had |
| `skip_depth_clear_transfers` | `gpu.xenos.skip_overwritten_depth_transfers` | No old name |
| `edram_skip_layout_mismatch_transfers` | `gpu.xenos.skip_layout_mismatch_transfers` | No old name |
| `memexport_skip_cpu_computed`, `shared_memory_skip_unchanged_uploads`, `occlusion_query_enable`, `resolve_direct_to_texture`, `resolve_direct_skip_memory` | the same under `gpu.xenos.` | No old name |
| `rt_pipeline_prewarm` | `gpu.d3d12.rt_pipeline_prewarm` | No old name |
| `vulkan_reuse_texture_descriptor_sets`, `vulkan_merge_descriptor_set_binds` | `gpu.vulkan.reuse_texture_descriptor_sets`, `gpu.vulkan.merge_descriptor_set_binds` | No old name |
| `terrain_tess_simd` | `gpu.xenos.terrain_tess_simd` | No old name. On by default |
| `vulkan_pipeline_driver_cache`, `vulkan_skip_unchanged_constants`, `vulkan_reuse_index_buffer_binding`, `vulkan_batch_edram_dumps` | the same under `gpu.vulkan.`, without `vulkan_` | No old name. Off by default |
| `pace_to_guest_vblank` | none | 0.15 waits for a new frame of the game before it shows one, and repeats the last one only after 100 ms without any |
| `terrain_tess_cpu`, `skinning_cpu`, `async_pipeline_wait`, `async_pipeline_wait_timeout_ms`, `depth_bias_shader`, `depth_bias_shader_units`, `depth_float24_absolute_polygon_offset`, `pixel_shader_constant_overrides` | the same under `gpu.xenos.` | No old name |
| `readback_resolve_force_addresses`, `readback_resolve_force_delayed`, `readback_memexport_fast_wait` | the same under `gpu.xenos.` | No old name |
| `edram_forward_4x_clears`, `edram_merge_tiles`, `edram_merge_tiles_early`, `resolve_direct_hdr_depth`, `resolve_direct_mip_chains`, `skip_color_overwrite_transfers` | the same under `gpu.xenos.` | No old name |
| `vulkan_async_submit`, `vulkan_readback_memexport_per_occurrence`, `vulkan_shared_memory_upload_first`, `vulkan_skip_unused_index_address` | the same under `gpu.vulkan.`, without `vulkan_` | No old name |
| `shared_memory_protect_ahead`, `shared_memory_spare_textures` | the same under `gpu.xenos.` | No old name. They need a restart |
| `dxbc_clamp_relative_float_constants` | `gpu.d3d12.dxbc_clamp_relative_float_constants` | No old name. It needs a restart |
| `log_frame_dump`, `log_perf_file`, `log_perf_profile`, `log_perf_gpu_passes` | the same under `gpu.xenos.`, the last one under `gpu.vulkan.` | No old name |
| `user_data_root`, `cache_root` | `app.user_root`, `app.cache_root` | The old names work on the command line only. The game sets both to its own folders; on 0.10 it ignored these settings |
| the game's own (`mouse_look`, `f5_lua_path`, ...) | the same under `fable2.` | |

Some settings of the 0.10 fork have no counterpart:

- Always on: `texture_recheck_after_load`.
- `spirv_clamp_relative_float_constants` and `spirv_wrap_relative_float_constants`: on Vulkan a float constant index out of range always reads 0.
- Not needed: `vulkan_skip_placeholder_on_wait` (0.15 makes no placeholder pipelines), `vulkan_batch_vertex_buffer_requests` (a draw's buffers are always requested together) and `vulkan_skip_unchanged_upload_barrier` (unchanged pages are taken out before the upload).

`AddOldNames` maps the names one to one. `BindLegacySettings` passes on the three that need more (`resolution_scale`, `guest_vblank_pacing`, `gpu_plugin`).

#### Old and new name in one file

The launcher and `recomplauncher.json` write the old names. The F4 menu's "Save to config" writes the new ones, in tables, and removes the old ones. When the file has both, the name the menu does not write wins, because it was added after the last save.

- The launcher reads both forms (`LauncherConfigFile.ReadGameValues`, names in `GraphicsSettings.EngineNames`). `launcher-settings.toml` still wins over `fable_2.toml` there, so a graphics change made in the F4 menu lasts until the next save from the launcher.
- The game's own settings and `faster_loading` are saved under their old bare names (`SaveUnderAlias`), because `LauncherConfigFile.RemoveKeys` clears them only in that form.

## What changed

- `thirdparty/rexglue-sdk`: the merge of 0.15.0, the fork's features on top of it, then twelve fixes.
- `src/core/fable2_settings.h`, `src/core/fable2_engine_settings.h` and `src/input/input_driver.h` (new); the hooks, the overrides and the launcher follow the new SDK.
- `generated/rexglue.cmake` is gone, the SDK package brings its own.
- Gone, because 0.15 has what they did: `src/vulkan_smoke.cpp`, `tools/build_sdk_vulkan.cmd`, `tools/setup_sdk_src.cmd`, `tools/vulkan_sdk/`, `tools/prepare_renderer_mspack.py` (0.15 pins a public libmspack commit and compiles none of its links), `thirdparty/rexglue-sdk-local.patch`, `thirdparty/rexglue-sdk-submodule-pins.txt`, and the Vulkan headers of the smoke test in `thirdparty/vulkan/` and `thirdparty/vk_video/`.
- `build.sh`, `tools/build_runtime_sdk.cmd` and `tools/prepare_runtime_sdk.py` clean up a folder where SDK 0.10 was built: its spdlog setting in `CMakeCache.txt`, and the submodules git leaves in the SDK's `thirdparty` (not one with uncommitted changes). SDK 0.15 refuses to configure with either. After a switch to 0.10 and back they also restore the files of `libmspack`, which git leaves out.

## Verification

On Linux (Vulkan, GOTY Italy, 4K at 3x):

- `python -m pytest`, the native tests compiled by hand and the SDK's unit tests without a pad connected (`~[sdl3]`) pass, except a benchmark in the SDK's `test_memory.cpp` that can't measure itself, and `test_should_leave_no_appdir_behside_the_release`, which depends on the order the file system lists files in. The native tests of the 0.10 fork's own classes (clocked audio sink, frame limiter, present rate limiter, guest frame meter) are gone: 0.15 doesn't have those classes, but for the frame limiter, which is now internal to the SDK.
- Every one of the 168 kept entries: the function before it calls it, unless it ends in a branch, a return or a call that never returns.
- Every file in `tools/scenarios`, and all 18 places of `travel` in one six minute session.
- The first intro video starts 1.4 s after the log's first line in all of 10 starts (1.39 to 1.49 s). With `-fno-inline` for the whole SDK it takes 1.6 s (1.53 to 1.66 s), so the flag of the 0.10 fork against the [late first video](../../fix/release_white_screen/technical.md) is not carried over.
- The mouse camera follows the system's pointer acceleration on X11 and on Wayland: in a compositor of its own that doubled the accelerated motion, 600 counts of the mouse reached the game as 1200 and turned the camera by 72 degrees instead of 36.
- Without a usable audio driver (`SDL_AUDIO_DRIVER` set to a name that does not exist) the game starts, loads a save and closes cleanly.
- Saving, a clean exit and loading that save. Closing the game while the render thread waits for the GPU needed a stop check in the frame limiter override (`StopPoint` in `hotfunc_yield.h`).
- A virtual Xbox pad, resizing the window at 1x, and a round of each of the three pub games, Keystone with the mouse.
- With the 168 entries, in the game: the mouse camera (600 pixels turned it by 35.7 degrees, 36 expected), WASD and the pause menu, a setting changed in the F4 menu, the hero's position and the money in the F5 menu, photo mode with a 3840x2160 screenshot, and a level picked on the difficulty cards (F8).
- Speed at the start of a save with `FABLE2_FPS_METER=1`: 90 fps, 1% lows of 73 to 75, the same as without the entries. At another spot 0.10 and 0.15 both gave 85.5 fps, with 1% lows of about 71.
- Speed against the official 1.7.0, same save and settings, Vulkan, 4K at 3x, average of two or three runs, in a build that also had fixes and features of later pull requests. The last five rows were played by `tools/run_benchmark.py`, in a hidden window:

  | Scene | 1.7.0 fps (1% low) | 0.15 fps (1% low) |
  | --- | --- | --- |
  | Standing at the start of a save | 88.0 (74.8) | 90.1 (74.5) |
  | Standing in Bowerstone | 76.1 (56.6) | 82.0 (58.7) |
  | Standing in Brightwood | 64.8 (55.6) | 69.4 (58.4) |
  | Standing at Bower Lake | 69.2 (60.9) | 75.8 (66.4) |
  | Running through Bowerstone | 69.1 (50.7) | 78.4 (54.8) |
  | Camera film through Bowerstone | 77.8 (56.8) | 87.2 (62.6) |
  | Camera film through Old Town | 93.2 (71.9) | 98.2 (74.6) |
  | Camera film through Bloodstone | 87.2 (64.1) | 91.8 (65.6) |
  | A fight in Brightwood | 61.5 (53.8) | 68.3 (60.2) |

  Loads are not compared: in both builds they often stand still for 5, 10 or 15 seconds, which hides any difference.
- Stutter the first time an object fades, with an empty NVIDIA shader cache: before the fix in the SDK, a session with the camera films through Bowerstone and Old Town had seven frames of 117 to 331 ms, each waiting for one pipeline. With it there are none, and the same views look the same. What still stalls is a shader the game has never used before: 528 ms when the first bandits appear, and two frames of up to 97 ms in the fight with them.
- `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` passes.
- Every setting the 1.7.0 launcher writes is read, also with values of an earlier F4 save in the file.
- `./build.sh package`: the game starts from the unpacked `.tar.gz` and passes the scenarios. Its launcher finds the game, saves a setting and starts the game with **Play**.
- Co-op with two virtual Xbox pads: player 2 joins from the join screen, and both characters walk and fight for eight minutes, each with its own pad.
- The Guide button of either pad opens and closes photo mode with `hid.guide_button` on. It is off by default, as `guide_button` was on 0.10.
- An hour in one session, one place after the other out of eleven: fights, photo mode, the pause menu, other screen shapes and saves, and after each round a battle of the benchmark, a quit to the title and a load. All 263 steps passed. The memory in use went from 1.7 GB to 3.2 GB in the first 40 minutes and then stayed there, and the game closed with status 0.

On Windows 11 (GOTY Italy, 4K at 3x, RTX 5070 Ti):

- `build.cmd package`, `python -m pytest`, the launcher tests and `tests/run_native_tests.cmd` pass.
- With D3D12 and with Vulkan: start, loading a save, travel to Brightwood and Bowerstone, screenshots, and a clean exit.
- On 2026-12-28, with nothing but this change in the build, with D3D12 and with Vulkan, in a small window at 3x: every file in `tools/scenarios`, the sound (the system's level meter moves during the first videos and in the game), then one region load after the other, 54 in 12 minutes with D3D12 and for 10 minutes with Vulkan. The memory in use stayed the same, and the game closed with status 0.
- The same build, twelve fixed views, two in each of six regions, with both renderers: the pictures differ from those of 1.7.0 about as much as two pictures of one run taken a second apart.
- The same build in full screen against the official 1.7.0, average of two runs, fps (1% low):

  | Scene | D3D12 1.7.0 | D3D12 0.15 | Vulkan 1.7.0 | Vulkan 0.15 |
  | --- | --- | --- | --- | --- |
  | Camera film through Bowerstone | 69.8 (53.6) | 84.5 (67.8) | 67.5 (51.0) | 82.4 (64.3) |
  | Camera film through Wraithmarsh | 91.1 (78.7) | 94.0 (83.8) | 82.1 (72.8) | 90.2 (80.0) |
  | A battle in Wraithmarsh | 62.9 (53.5) | 68.1 (60.8) | 60.0 (51.4) | 67.3 (59.4) |

- An hour in one session with D3D12 and one with Vulkan, in a small window at 3x, the same round as the hour on Linux: all 247 steps passed in each, five battles of the benchmark among them. The memory in use went from 1.4 to 1.8 GB with D3D12 and from 3.6 to 3.9 GB with Vulkan, and the game closed with status 0.
- The launcher from the release zip: the render scale, VSync and the renderer changed and saved, **Play**, then `smoke.txt` and `settings.txt` in the game it started. **Benchmark** opens the list of tests.
- The launcher's in-place upgrade from 1.7.0 to this package stamped 1.8.0, as in `tests/README.md`, with a Debug build of the 1.7.0 launcher: every file of the release is replaced, the old DLLs are removed, saves and settings stay, an edited `F5.lua` is kept in `launcher-update-backup`, and with `fable_2.exe` in use nothing changes. **Restart launcher** closes the old launcher but doesn't open the new one: the 1.7.0 launcher ends with an unhandled exception there. (Inference) It loads `System.Diagnostics.Process` from its own exe, which is already the new file.
- Co-op with two virtual Xbox pads, with D3D12: player 2 joins from the join screen, and both characters walk and fight for eight minutes, each with its own pad. If the join screen stays open for more than a minute, player 2 is disconnected (`kPumpStaleMs` in `src/input/coop_gate.h`, unchanged from 0.10).
- The Guide button of either pad opens and closes photo mode. With `hid.guide_button` on and co-op on, player 2's Guide often does nothing: `on_pad_read` in `src/core/fable2_photo_mode.h` sees it once from XInput and once from the game, and toggles twice. That code is also unchanged from 0.10.
- `f2 bench run market` with D3D12, to its end. Closing the window during a run, with D3D12 and with Vulkan: the game ends within two seconds with status 0 (`Join` in `src/core/fable2_bench.h` waits for the run's thread).
- In a build that also had fixes and features of later pull requests: `tools/scenarios/benchmark_stage.txt` with D3D12, from a loaded save to its end. With Vulkan, the same picture with `gpu.vulkan.reuse_texture_descriptor_sets` on and off, and with `gpu.vulkan.merge_descriptor_set_binds` on.
- The session log (`[perf] session_log`), with D3D12 and with Vulkan, in the same kind of build: loading a save, travel to Brightwood, a frame limit changed on the way, closing the window. Both sessions are complete and keep the limit they started with. Every column of `frames.csv` is filled except `reg_wait_ms`, which stayed 0, and no frame has sections longer than itself.
- Speed against the official 1.7.0, measured before that, in a build that also had fixes and features of later pull requests, with `tools/run_benchmark.py`, same save and settings, average of two runs, fps (1% low):

  | Scene | D3D12 1.7.0 | D3D12 0.15 | Vulkan 1.7.0 | Vulkan 0.15 |
  | --- | --- | --- | --- | --- |
  | Camera film through Bowerstone | 74.3 (60.7) | 84.4 (68.3) | 73.9 (60.0) | 82.3 (68.0) |
  | Camera film through Old Town | 79.7 (66.7) | 89.9 (76.5) | 80.9 (67.4) | 89.1 (76.8) |
  | Camera film through Bloodstone | 82.8 (69.9) | 91.1 (78.3) | 83.9 (70.3) | 88.2 (75.0) |
  | Camera film at Bower Lake | 78.9 (67.8) | 81.2 (72.7) | 75.4 (66.8) | 79.1 (71.4) |
  | A battle at Bower Lake | 71.5 (59.8) | 75.6 (66.4) | 69.0 (60.8) | 75.6 (66.2) |
  | Camera film through Brightwood | 73.6 (63.4) | 73.8 (64.8) | 73.2 (64.6) | 76.0 (68.0) |
  | A battle in Brightwood | 69.7 (58.2) | 72.5 (60.6) | 70.4 (61.0) | 74.1 (64.2) |
  | Camera film through Wraithmarsh | 89.9 (78.3) | 92.1 (78.4) | 88.8 (78.0) | 89.4 (79.7) |
  | A battle in Wraithmarsh | 60.7 (51.7) | 66.6 (55.4) | 65.3 (56.0) | 66.5 (57.1) |

  A region loaded in 3.2 to 4.2 s on 1.7.0 and in 2.5 to 3.6 s on 0.15. In the first run with D3D12, with an empty shader cache, the film through Bowerstone had 23 frames over 50 ms, the longest 635 ms; in the later runs none.

The same as on 0.10: the left part of the HUD is cut off at 4:3; the dog is black with `realtime_texture_morphing` off; closing the window on a Hardcore+ hero saves, but the window stays open until it is closed again.

### Windows only and still open

The project's additions to the D3D12 driver of the old SDK are ported to 0.15. They have run in the game on Windows 11 with an RTX 5070 Ti, at 3x and at 1x with MSAA, most of them on a scene held still in photo mode, switched on and off with `cvar`:

- Seen to work, and to look the same as with Vulkan: screenshots (`shot`), the photo mode color grade (Sepia), the shader constant overrides (a 12 times wider shadow filter).
- Ran with the same picture on and off, and no error in the log: CPU terrain and skinning, the GPU sync at the start of a frame, the absolute float24 polygon offset, the occlusion queries, the forced readback of the hero and dog texture, and at 1x the direct resolves and the 4x clears. The wait for pipelines and the skip of unchanged uploads were on in every run.
- Occlusion queries at 1x, standing in Brightwood, with an SDK built with its perf counters: about 297 queries a frame were measured with D3D12 and 298 with Vulkan, and 64% of them were hidden with both.
- `rt_pipeline_prewarm`: the second start created 57 pipelines and 44 render targets from the file of the first. It ignores the files of the versions before 0.15.
- `hdr_output`: the frontbuffer is kept in float16 and the picture is the same. Values above 1 need a replaced final pass, which nobody has tried.
- `frame_limit_vblank_sync` and `frame_limit_at_vdswap`: 60.0 fps with a limit of 60 on a 240 Hz display. With the display asleep `WaitForVBlank` returns at once, so the software clock takes over.

Not seen yet: whether the dog fur depth bias stops the flicker in motion (on still pictures the fur looks right with and without it), `vsync` with a limit of the refresh rate, `frame_limit_vblank_offset_ms` on a display that is awake.

Only in the Vulkan driver: color blending as dynamic state and the pipelines prepared for the other alpha test setting, which stop the stutter when an object first fades. Direct3D 12 has no dynamic blend state. Of the 196 pixel shader variants met in a tour of the game with D3D12, the second would have prepared at most 30. The 0.10 fork had neither.

## Not tested

- On Windows: a real pad and the scripts in `tools` other than the scenario runner and the benchmark.
- `tools/repro/clean_pe.py` trims the exports of `rexruntime.dll` only, so it trims nothing now.
