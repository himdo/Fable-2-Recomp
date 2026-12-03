# Hit objects stay visible: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 0c0593a (SDK 22ef700)

Claims are labelled **Verified** (checked in this repo, in the SDK at the pinned commit, in the game's compiled scripts, or in the named public source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Issue #270 and its comments were re-read through the public GitHub API on 2 Dec 2026.

The first pass (2 Dec) was done on a Mac without game files. The second pass (3 Dec) was done on a Windows machine with the game files, `generated/` and a Release build. On that machine the game's compiled Lua was read with `tools/bnk.lua` and a throwaway disassembler built on `tools/lua_callshapes.py`. The scripts are only paraphrased here. SDK paths are relative to `thirdparty/rexglue-sdk/`.

## Symptom

- **Reported (#270, roguestick, 1 Dec 2026):** in the Westcliff shooting-range minigame, targets that have been shot stay standing. Shooting one again scores nothing, so the game has registered the hit. The player can't tell which targets are still live.
- **Reported (same author, a later comment):** in the *Costume Party* quest, a rock blown up with a Hobbe stays visible, but the player can walk through it.
- **Reported environment:** Windows 11 26H2 (build 26300.10075), Ryzen 9 7950X, 64 GB RAM, **NVIDIA RTX 4070** with driver 621.47. The game version, graphics backend and `[patches]`/`[perf]` settings weren't given.
- **Not reproduced (delta4o, 3 Dec):** on an AMD Radeon RX 9070 XT (driver 32.0.32029.2010), D3D12, current master (0c0593a) Release build, shot targets fall as they should. This was checked twice: once with `high_tick_rate = true` and `higher_hf_tick_rate = true` (both off by default), and again after a restart with both off (the log shows both patches skipped). The other options were at their defaults both times. Release 1.6.1 (SDK c26d8b6), built on the same machine and run with both tick-rate options off, behaves the same: the targets fall.

## Summary

- In both reports the game's state changed (the hit counted, the collision went away) but the picture didn't.
- **The game scripts rule out a script-side failure for the targets.** The fall animation is requested *before* the hit is scored, so a counted hit means the fall was requested (see "How the minigame works").
- **The two reports don't share a mechanism.** A target falls by playing an animation. The rock disappears because its layer is switched off, with no animation. A cause that fits both has to sit between the game's world state and what the GPU draws, not in animation or skinning.
- **It doesn't reproduce on an AMD GPU, on master or on release 1.6.1, with the tick-rate options on or off.** That leaves the GPU vendor or driver as the likely difference.
- **Suspects, in order:** (1) the SDK's real host occlusion queries, a GPU-dependent path; (2) a stale GPU copy of guest memory; (3) CPU skinning, which fits the targets only. All three are SDK cvars that a player can set in `fable_2.toml`, and the renderer reads them every frame.

## How the minigame works (from the game's scripts)

**Verified** by reading the compiled bytecode of the `QO540_WestcliffShootingRange` quest and `utils` (miscellaneous) scripts:

- At the start of the minigame the quest builds a table of the targets: bandit targets `QO540_R<round>BanditTarget_<n>`, villager targets `QO540_R<round>VillagerTarget_<n>` and two hollow-man targets. It starts an entity thread on each: `QO540_BanditTarget` or `QO540_VillagerTarget`.
- `TurnAllTargetsOn` and `TurnAllTargetsOff` call `GraphicAppearance.SetAsAlwaysInView(target, true/false)` on every target. **Inference:** the engine normally stops updating props it considers out of view, and the minigame turns that off for its targets.
- Each target thread loops:
  1. it waits until the round has picked it and `Action.IsPerformingAnyAction` is false;
  2. it plays `Action.SetCurrentAction(target, ActionPlayAnim("PopUp"))` and starts a pop-up timer;
  3. it waits for a `MESSAGE_EVENT_CREATURE_SHOT` sent to the target, or for the timer to run out. It tells a head hit from a body hit by comparing the hit's height with the target's `Prop.Focal.RangedWeaponTarget` dummy objects;
  4. it waits until `Action.IsPerformingAnyAction` is false, then plays `ActionPlayAnim("GoodHit")`: the fall;
  5. **only then** does it change the score (+1/+3 for bandits, −1/−3 for villagers), the on-screen counter and the floating score icon;
  6. it waits for the animation to end and marks the target `Down` in the quest's table. A target marked `Down` ignores further shots until a new round, which is why a second shot scores nothing.
- `ActionPlayAnim` (defined in the `utils` script) only builds a table `{Anim, Priority, OverrideLooking, CanBeOverridenBySamePriority}`. The native `Action.SetCurrentAction` binding does the work.
- **Inference:** because step 5 comes after step 4, the reporter's counted hits show that `SetCurrentAction(GoodHit)` was called. Either the animation didn't play, or it played and the drawn picture didn't follow.

## How the rock is removed (from the game's scripts)

**Verified** in `QO870_CostumeQuests` (`QD070_CostumeQuests` is the DLC copy with the same logic): when the bomber Hobbe reaches the rock, the script spawns an `FX_Explosion_Rock` effect at the rock with `Debug.CreateEntityAtEntitysPosition`, shakes the camera and calls `Layers.DeactivateLayer("QD070_RockBlockage")` (or `QD070_RockBlockage2` for the second rock). No animation is involved: the rock and its collision are removed with the layer. In the report the collision went and the mesh stayed.

## Root cause

Unknown. Suspects and what each one predicts:

### The recomp's options and overrides on this path

| Option or override | Default | Could it cause this? | Evidence |
| --- | --- | --- | --- |
| SDK cvar `occlusion_query_enable` (real host occlusion queries, D3D12) | `true` | **Yes, new lead.** See suspect 1. | **Verified:** SDK `src/graphics/command_processor.cpp:54`, `src/graphics/d3d12/command_processor.cpp:170-238` |
| `[perf] refresh_gpu_memory_each_frame` → SDK `clear_memory_page_state` | `false` (SDK default `true`) | **Yes.** See suspect 2. | **Verified:** `src/core/fable_2_app.h:259-263`, `config/fable2_config.toml:377-383`; read every frame by both backends (SDK `src/graphics/d3d12/command_processor.cpp:3659`, `src/graphics/vulkan/command_processor.cpp:5513`) |
| `[patches] skinning_cpu` → SDK `skinning_cpu` | `true` | Targets only; it can't explain the rock. See suspect 3. | **Verified:** `src/core/fable_2_app.h:264-275`; SDK `src/graphics/fable2_skinning.cpp`, `src/graphics/d3d12/command_processor.cpp:2457-2470` |
| `[patches] high_tick_rate`, `higher_hf_tick_rate` | `false` | **No.** On the AMD machine the targets fall with both on and with both off. | **Verified** (3 Dec, game logs of both runs) |
| `[patches] terrain_tess_cpu` | `true` | Unlikely: it only matches the terrain tessellation shader by hash. | **Verified:** SDK `src/graphics/d3d12/command_processor.cpp:2465-2467` |
| `[patches] faster_render_targets` | `true` | Unlikely: it narrows render-target copies and doesn't drop draws of individual objects. | **Inference** from [rendering_and_performance](../rendering_and_performance/technical.md) |
| `[patches] interpolation` | `true` | **No.** It only blends cloth colliders between poses. | **Verified:** `src/core/fable2_hooks.cpp:593-602` |
| `MemCpy_SdkRuntime_82CA2C60`, `MemSet_SdkRuntime_82CA3190` and friends | always on | **No.** They write through `REX_RAW_ADDR`, the same host address as an ordinary recompiled store. | **Verified:** `src/core/hotfunc/memory/NativeMemory.cpp:30-60` |

### Suspect 1: host occlusion queries

- **Verified:** the SDK runs the guest's occlusion queries (`PM4_EVENT_WRITE_ZPD`) as real D3D12 queries and writes the measured sample counts back to guest memory. It falls back to a fake count (`query_occlusion_fake_sample_count`, 1000) only when queries are off or unavailable. This came with the rexglue backend port (SDK commits 0bd3521, e6407f3).
- **Inference:** the minigame forcing its targets "always in view" shows that the engine decides per prop whether to keep it up to date. If that decision, or the decision to keep or drop a draw, reads occlusion results, a wrong count could freeze or keep a prop's drawn state. Query results depend on the GPU and driver, which fits a bug seen on NVIDIA and not on AMD.
- **Predicts:** `occlusion_query_enable = false` fixes it on the affected machine; Vulkan behaves differently; AMD doesn't show it.

### Suspect 2: a stale GPU copy of guest memory

- **Verified:** with `clear_memory_page_state = false`, the SDK keeps its GPU copy of each guest page until the page's write watch fires. The fable_2 config comment calls the per-frame refresh "a safety net for CPU writes the page protection cannot see".
- **Verified (history):** turning the refresh off (#151) exposed the Lionhead logo flash; SDK #28 fixed that class ([rendering_and_performance](../rendering_and_performance/technical.md), "Bug 2").
- **Reported (xenia-canary/game-compatibility#74):** xenia-canary players turn `clear_memory_page_state = true` on for flicker and stale textures in Fable II. Nobody there mentions the shooting range or the rock.
- **Against:** the same defaults work on this AMD machine. Whether a page watch fires shouldn't depend on the GPU, though a timing difference could matter.
- **Predicts:** `refresh_gpu_memory_each_frame = true` fixes it.

### Suspect 3: CPU skinning

- **Verified:** for the vertex shader with hash `F6C546D6C2645541`, `ComputeFable2Skinning` skins on the CPU from fresh guest data and keeps no cache (SDK `src/graphics/fable2_skinning.cpp:84-200`). A CPU-vs-GPU comparison matched 1180 of 1180 draws after SDK #27.
- **Against:** the rock disappears without any animation, so this can explain the targets only, and it works on this machine.
- **Predicts:** `skinning_cpu = false` fixes the targets but not the rock.

### Ruled out: tick rate and build version

- **Verified:** the targets fall on the AMD machine with the tick-rate options on and off.
- **Verified:** they also fall on release 1.6.1. Its defaults for the three suspect options match master's, and its SDK (c26d8b6) is one commit behind master's pin (22ef700, which only changes Linux and Vulkan code), so on D3D12 the GPU side is the same.
- **Inference:** unless the reporter runs a release older than 1.6.1 or non-default options, the difference is the GPU or its driver.

## Proposed fixes

1. **Here:** the tick rate and release 1.6.1 are ruled out (done). Nothing more can be checked on this machine unless the reporter is on an older release. If it ever breaks here, A/B the cvars live with the console's `cvar <name> <value>` (all three are read every frame) and trace a shot with `FABLE2_FUNC_TRACE`.
2. **Reporter:** ask for the version, backend and settings, and for these, one at a time with a restart each: `refresh_gpu_memory_each_frame = true` under `[perf]`; `occlusion_query_enable = false` in `fable_2.toml` (the SDK cvar file next to the exe); `skinning_cpu = false` under `[patches]`.
3. **If occlusion queries:** find why the counts are wrong in `D3D12CommandProcessor::BeginGuestOcclusionQuery`/`EndGuestOcclusionQuery` and fix that in the SDK fork. If that can't be done quickly, turn host queries off for Fable II through a `[patches]` key (config in four places, plus a launcher string in `locales.txt`).
4. **If stale memory:** find the guest write the page watch misses, as was done for the logo flash. Turning the refresh back on by default is the fallback.
5. **If skinning:** run the CPU-vs-GPU comparison at the range and fix `fable2_skinning.cpp`.
6. **If none of these:** find the native bodies of `Action.SetCurrentAction`, `GraphicAppearance.SetAsAlwaysInView` and `Layers.DeactivateLayer` through their registration tables (method in [difficulty_settings](../../feature/difficulty_settings/technical.md)), name them and trace them around a shot.

### Reaching the spots

- **Verified:** the console's `ent <name>` prints a named entity and its position, and `gotoent <name>` moves the hero there (`src/lua/console_cmds.lua:290-312`). The target names are listed above. **Not tested:** whether a target can be animated directly from the console with `Action.SetCurrentAction` outside the minigame.

## Names needed

None yet. Lua bindings are named here by their Lua names only. Once the failing path is found, the native bodies of `Action.SetCurrentAction`, `GraphicAppearance.SetAsAlwaysInView` and `Layers.DeactivateLayer` (as `LuaAction_SetCurrentAction_<ADDR>` and so on) and any guest function the fix touches need names in `fable_2_manifest.toml`.

## What changed

Nothing yet (research only).

## Verification

- 3 Dec, AMD RX 9070 XT, D3D12, master 0c0593a Release, `high_tick_rate` and `higher_hf_tick_rate` on: shot targets fall. The bug doesn't reproduce.
- Same machine and build, after a restart with both tick-rate options off (the log shows both patches skipped): shot targets still fall.
- Same machine, release 1.6.1 built from its tag with its pinned SDK, both tick-rate options off, D3D12: shot targets fall.

How to test a fix: shoot every target in all three rounds and check each one falls; shoot a fallen target and check it still scores nothing; blow up the *Costume Party* rock and check it disappears. Repeat on NVIDIA and AMD, on D3D12 and Vulkan, and with the tick-rate options on and off.

## Not tested

- The Vulkan backend, releases older than 1.6.1, and any NVIDIA GPU.
- The *Costume Party* rock on any machine.
- Whether any of the cvars changes the result on the reporter's machine.

## Missing info to request

- The game version, the graphics backend (default or Vulkan) and the `[patches]` and `[perf]` sections of `fable2_config.toml`.
- Which of the three settings above makes the targets fall.
- Whether other NVIDIA players see it.

## Sources

1. [Westcliff shooting range persistant targets · Issue #270 · himdo/Fable-2-Recomp](https://github.com/himdo/Fable-2-Recomp/issues/270)
2. [4D5307F1 - Fable 2 · Issue #74 · xenia-canary/game-compatibility](https://github.com/xenia-canary/game-compatibility/issues/74)
