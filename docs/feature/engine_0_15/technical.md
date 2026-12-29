# ReXGlue SDK 0.15: technical notes

**Status:** no commit yet · **Commits:** none · **Last checked against:** 1940984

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

**Manifest.** A function entry inside the body of another function splits that function in 0.15. The 186 entries that did this, all from the function-pointer scan, are gone from `fable_2_manifest.toml`. `0x82BE9F3C` is new: a branch lands on it and it belongs to no function.

### Runtime files

`tools/package_release.py` lists them (`SDK_LIBRARIES`, `WINDOWS_LIBRARIES`), after "Runtime Files" in the SDK's `docs/site/pages/reference/cmake.md`:

- **Linked:** `rexbase`, `rexppc`, `rexkernel`, `rexapp`.
- **Modules, loaded by name at startup:** `rexfilesystem`, `rexhid`, `rexapu`, `rexui`, `rexgpu`, `rexxam`, `rexxbdm`. The game stops when one is missing.
- **Drivers:** `rexgpu-xenos-vulkan`, `rexgpu-xenos-null`, `rexapu-sdl3`, `rexhid-sdl3`, `rexui-sdl3`, and on Windows `rexgpu-xenos-d3d12` and `rexhid-xinput`.
- **SDL3:** `SDL3.dll`, or `libSDL3.so.0` on Linux.
- **`TracyClient`:** only when the SDK was built with Tracy, which `build.sh` and `tools/build_runtime_sdk.cmd` turn off.

### Settings

The last one wins: SDK default, what the game sets (`seed_cvar` and `ConfigureEngine`, from `Fable2App::OnConfigure`), `fable_2.toml`, `REX_*` environment, command line, runtime (F4 menu, console).

The environment variable is the full name in capitals with `_` for `.`: `REX_GPU_VSYNC`, `REX_FABLE2_MOUSE_LOOK`. The old names don't work there. They do on the command line and in `fable_2.toml`, except `disable_msaa`, `invert_camera` and `invert_aim`: they belong in `fable2_config.toml`, and on the command line they are `--fable2.disable_msaa`, `--fable2.invert_camera` and `--fable2.invert_aim`.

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

## What changed

- `thirdparty/rexglue-sdk`: the merge of 0.15.0, the fork's features on top of it, then twelve fixes.
- `src/core/fable2_settings.h`, `src/core/fable2_engine_settings.h` and `src/input/input_driver.h` (new); the hooks, the overrides and the launcher follow the new SDK.
- `generated/rexglue.cmake` is gone, the SDK package brings its own.
- Gone, because 0.15 has what they did: `src/vulkan_smoke.cpp`, `tools/build_sdk_vulkan.cmd`, `tools/setup_sdk_src.cmd`, `tools/vulkan_sdk/`, `tools/prepare_renderer_mspack.py` (0.15 pins a public libmspack commit and compiles none of its links), `thirdparty/rexglue-sdk-local.patch`, `thirdparty/rexglue-sdk-submodule-pins.txt`, and the Vulkan headers of the smoke test in `thirdparty/vulkan/` and `thirdparty/vk_video/`.

## Verification

On Linux (Vulkan, GOTY Italy, 4K at 3x):

- `python -m pytest` passes, except `test_should_leave_no_appdir_behside_the_release`, which depends on the order the file system lists files in. The native tests of the 0.10 fork's own classes (clocked audio sink, frame limiter, present rate limiter, guest frame meter) are gone: 0.15 doesn't have those classes, but for the frame limiter, which is now internal to the SDK.
- Every file in `tools/scenarios` except `benchmark_stage.txt`, and a clean exit. Closing the game while the render thread waits for the GPU needed a stop check in the frame limiter override (`StopPoint` in `hotfunc_yield.h`).
- Speed at the start of a save with `FABLE2_FPS_METER=1`: 80 fps, 1% lows of 62 to 66.

On Windows 11 (GOTY Italy, 4K at 3x, RTX 5070 Ti):

- `build.cmd package`, `python -m pytest`, the launcher tests and `tests/run_native_tests.cmd` pass.
- With D3D12 and with Vulkan: start, loading a save, travel to Brightwood and Bowerstone, screenshots, and a clean exit.
- `f2 bench run market` with D3D12, to its end. Closing the window during a run, with D3D12 and with Vulkan: the game ends within two seconds with status 0 (`Join` in `src/core/fable2_bench.h` waits for the run's thread).
- In a build that also had fixes and features of later pull requests: `tools/scenarios/benchmark_stage.txt` with D3D12, from a loaded save to its end. With Vulkan, the same picture with `gpu.vulkan.reuse_texture_descriptor_sets` on and off, and with `gpu.vulkan.merge_descriptor_set_binds` on.
- The session log (`[perf] session_log`), with D3D12 and with Vulkan, in the same kind of build: loading a save, travel to Brightwood, a frame limit changed on the way, closing the window. Both sessions are complete and keep the limit they started with. Every column of `frames.csv` is filled except `reg_wait_ms`, which stayed 0, and no frame has sections longer than itself.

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

## Not tested

- On Windows: sound, a real pad, the launcher's window and the scripts in `tools` other than the scenario runner.
- `tools/repro/clean_pe.py` trims the exports of `rexruntime.dll` only, so it trims nothing now.
- A release archive, the Guide button, long play and co-op.
