# CLAUDE.md

Guidance for Claude Code (and anyone else) working in this repository.

## What this is

A static recompilation of Fable II (Xbox 360) on the ReXGlue SDK. `rexglue codegen` turns the guest PowerPC code in `default.xex` into C++ under `generated/default/`, driven by `fable_2_manifest.toml`. This repo adds the host app, hooks, patches, input, diagnostics, an Avalonia launcher (Windows and Linux) and tooling.

Game content (`default.xex`, `data/`) is supplied by the user and never committed. `generated/` and `out/` are build output.

**The long-term goal is a readable decompilation that supports modding.** Every function, global and structure field someone works out is progress towards that, but only if it is written down. So the rule is: **name what you discover** (see Workflow step 3). Thousands of functions still have generic names (`sub_XXXXXXXX`, `ProcessAndProcessAndProcessN_XXXXXXXX`), so most PRs will touch at least one.

## Layout

| Path | What |
| --- | --- |
| `src/main.cpp`, `src/core/fable_2_app.h` | Host entry point, SDK lifecycle hooks |
| `src/core/fable2_settings.h`, `src/core/fable2_engine_settings.h` | Cvars; what the game sets in the SDK and the cvar names of earlier versions |
| `src/core/fable2_hooks.cpp` | Mid-asm hook bodies (declared in the manifest) |
| `src/core/hotfunc/<category>/` | Strong overrides of recompiled functions |
| `src/core/fable2_config.{h,cpp}`, `config/fable2_config.toml` | User config (`[patches]`, `[input]`, `[perf]`, ...) |
| `src/input/` | Keyboard/mouse pad, mouse look and aim |
| `src/lua/` | Recomp Lua scripts, staged into `data/scripts/recomp/` |
| `launcher/` | Avalonia launcher (.NET 8, Windows and Linux) |
| `thirdparty/rexglue-sdk` | The SDK fork (`himdo/rexglue-sdk`), the only SDK the build uses |
| `tools/` | Build, packaging and debugging scripts; `tools/playtest/` builds a branch on a tester's PC |
| `tests/` | Python, launcher and native tests (`tests/README.md`) |
| `docs/` | `fix/`, `feature/` and `reference/` docs (`docs/README.md`) |

## Build and test

| Command | What it does | Needs |
| --- | --- | --- |
| `build.cmd -release fable_2` | Release build in `out\build\win-amd64-release` (use for anything performance-related) | Windows, LLVM ≥ 22, Ninja, CMake ≥ 3.25, Python with `pefile`, VS Build Tools, game files |
| `build.cmd fable_2` | Debug build (much slower at runtime) | Same |
| `build.cmd -clean [target]` | Deletes `out\build\<config>`, **including saves and any files placed there by hand**. Back them up first | Windows |
| `build.cmd launcher` | Launcher only | .NET 8 |
| `build.cmd package` | Release + launcher + zip in `out\dist` | Same as the Release build |
| `./build.sh` | Linux Release build in `out/build/linux-amd64-release` (see `Linux.md`) | Linux, Clang 20 + lld, Ninja, CMake ≥ 3.25, game files |
| `./build.sh package` | Release + launcher + a tarball and an AppImage in `out/dist` (see `Linux.md`) | Same as the Linux build, plus .NET 8, and `appimagetool` for the AppImage |
| `python tools/generate_game_versions.py --check` | Checks the generated version constants | Python, any OS |
| `python tools/check_manifest_names.py --base origin/master` | Checks that the manifest entries a branch adds or renames follow the naming rules | Python, git, any OS |
| `python -m pytest` | Python tests (`pip install -r tests/requirements.txt` first) | Python 3.11+, any OS |
| `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` | Launcher logic tests | .NET 8 |
| `tests\run_native_tests.cmd` | Catch2 native tests (`FABLE2_COVERAGE=1` for coverage) | Windows, clang ≥ 22 on PATH, VS C++ tools, SDK submodule |
| `python tools/run_scenario.py --root <game root> tools/scenarios/<name>.txt` | Plays a scenario (console commands) in the running game and reports PASS or FAIL (`tests/README.md`) | A running build with the game files; local only |

None of the tests need game files; scenarios do, so they never run in CI. CI (`.github/workflows/tests.yml`) runs all five test commands on Windows for every PR. CI never builds the game.

## Workflow

1. **Branch.** All work goes on a branch named `fix/<short-name>` or `feature/<short-name>`, made from an up-to-date `master`. If the current branch doesn't follow this (for example `master` or `my-thing`), say so and suggest a name and the rename (`git branch -m <new-name>`) before changing anything.
2. **Run the tests before you change anything** and note the result (the baseline). Run the same commands after the change and compare, so a regression can't hide behind an already-failing test. Use `/run-tests`. It runs on Haiku and only reports: read `out/tests/run-tests-before.txt` and `run-tests-after.txt` yourself (they're short), make the call on any regression, and fix it in the main session.
3. **Name what you discover.** Every game function the change calls, hooks, overrides or mentions in a comment gets a real name in `fable_2_manifest.toml` in the same PR, with a comment above the entry saying what it does and how you know. Rename generic and wrong names too. Record what you learned about globals and structure offsets in that comment and in the docs. Use the names (not raw addresses or `sub_` names) in code, comments and docs. Use `/name-functions`, and list the new names in the PR description. This is part of every fix and feature, not a separate clean-up.
4. **Document the work.** Every fix or feature gets a folder `docs/fix/<slug>/` or `docs/feature/<slug>/` with a `technical.md` and an `overview.md`, plus a row in `docs/README.md`. Update an existing folder rather than creating a duplicate. Fill in the commit hash and PR number once the work is merged. Use `/work-doc`. Do this before reporting the work as done.
5. **Open the PR** against `master` on `origin` (`himdo/Fable-2-Recomp`; contributors push branches there directly). Merge `master` into the branch first if it is behind. In the description, say what was tested, on which machine, and what wasn't tested, and list the functions you named. If the change can be seen in the running game, consider a scenario in `tools/scenarios` that checks it with `tools/run_scenario.py` (see "Testing in the running game" in `tests/README.md`), and say whether one was added and run, or why not.
6. **Keep PRs small and focused.** The maintainer reviews each one by hand.

Commit subjects are sentence case and imperative, e.g. "Add a Disable MSAA option ([patches] disable_msaa)". PRs are squash-merged with `(#N)` appended.

## Conventions

**Changing guest behaviour**, in order of preference:

1. **Mid-asm hook.** Add `[[entrypoint.midasm_hook]]` (`address`, `name`, `registers`, `after_instruction = true`) to `fable_2_manifest.toml` and define the hook in `src/core/fable2_hooks.cpp` with plain C++ linkage (not `extern "C"`); registers arrive as `PPCRegister&`. Gate it on a `[patches]` key read through `fable2::config::Get()`.
2. **Hot-function override.** Recompiled functions are weak aliases of `__imp__<name>`. A strong definition of the same name in `src/core/hotfunc/<category>/` replaces it; call `__imp__<name>` for the original. A file whose first line is `// Hand-tuned override` is never regenerated by `tools/make_hotfunc_overrides.py`. See `docs/reference/hotfunc_overrides.md` and the `/hotfunc` and `/cleanuphotfunc` skills.
3. **Data patch** in `src/core/fable2_patches.cpp`, gated on the same kind of key.
4. **Never hand-edit `generated/`**; codegen overwrites it.

**Adding a setting.** A new key goes in four places that must agree: `config/fable2_config.toml`, the `kTemplate` string in `src/core/fable2_config.cpp` (plus its `Values` member and `Load()` read), `launcher/Fable2.Launcher/Fable2ConfigFile.cs`, and the cvar default in `src/core/fable2_settings.h`. `tests/config/test_config_template.py` checks they match.

**Strings are localized.** Every user-visible string this project adds — menu labels and descriptions, dialog titles and bodies, toasts, button and prompt labels, key hints, the window title, status and error text — lives in `locales.txt` (repo root; the build stages it next to both `fable_2.exe` and the launcher exe), never in an inline literal. Both projects read that one file; the key prefix picks the surface:

- **Launcher chrome** (`[Launcher_<IDSTRING>]`, e.g. `Launcher_SaveSettings`): resolve with `Localization.GetText(id, ...)` / `GetTranslation(id, ...)` in `launcher/Fable2.Launcher/Texts/Localization.cs`. `Localization.CurrentLocale` is the live locale; `Localization.GetMissing(locale)` reports what is not translated.
- **Game side** (`[Game_<IDSTRING>]`, e.g. `Game_QuitMenuItem`): resolve with `fable2::menu::ResolveGameText()` (UTF-16, for the guest wide-string slot), `ResolveGameTextNarrow()` (UTF-8) or `ResolveGameTextF()` (UTF-8, with `{0}`-style formatting) in `src/menu/game_locales.h`. The live locale is `fable2::menu::LastGuestLocale()` (updated by the menu-rebuild hook and `OnGuestLocaleSeen()`), never a hardcoded `"en"` after boot; menu labels use `fable2::menu::CurrentGuestLanguage(base)` read straight off the guest's language table. `InitializeGameLocales()` reads and parses the file once at startup in host context (`Fable2App::OnConfigurePaths`); every resolver after that is a pure in-memory lookup, which is what makes the call sites safe on the guest thread — keep resolvers I/O-free.

Rules:

- English is the fallback and always ships: every key gets an `en` line; other locales carry their own lines with an optional `(credit: ..., human)` suffix. A key missing a translation in the active locale resolves to `en`, then to the raw id.
- Multi-line values carry literal \n escapes (one line per value in the file); the resolvers decode them. Use `{0}`-style placeholders for interpolated values.
- Keys must match `^(Launcher|Game)_[A-Za-z0-9_]+$`; malformed ids pass through raw, so anything not matching is a bug, not a fallback.
- Values that are not prose stay English literals: ratios (`1.85 : 1`), controller-button combo names (`Guide`, `L3 + R3`), resource ids, keycap descriptions.
- Never add a hardcoded string to the launcher or the game — add the key and resolve it. If you only have `en`, add the `en` line and leave the other locales to later translations.
- After adding or editing a key, run `python tools/locale_coverage.py` to see the coverage move, and run the launcher and game tests (`dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release`, native `tests/native/test_game_locales.cpp`, plus `python -m pytest`).

**Naming functions** (details in the `/name-functions` skill):

- **Format:** `Subsystem_WhatItDoes_ADDRESS`, e.g. `Cloth_Step_8219ADD8`, `TextureMorph_ReleaseJobs_8235E0D8`. For a Lua binding, use its Lua name: `LuaDebug_SetDrawGUI_823AC520`.
- **Entry:** a comment block (what it does, its arguments such as `r3 = the timer`, who calls it, and whether that was read in the generated code or inferred), then `[entrypoint.functions."0xADDRESS"]` and `name = "..."`. If the address already has an entry, rename it in place: TOML keys must stay unique.
- **After renaming,** update every use of the old name (`git grep` in `src/`, `tools/`, `docs/` and the manifest's own comments). The next build reruns codegen.
- **Check the rules:** `python tools/check_manifest_names.py --base origin/master` checks that each entry the branch adds or renames has a real name in this format, a comment above it, an address suffix that matches and a unique name. CI runs it on every PR.
- **No clashes with the runtime:** a name must not equal an XAPI export of the runtime, or it silently shadows the kernel import (such functions get a `_Guest` suffix). Check with `python tools/check_manifest_collisions.py fable_2_manifest.toml out/tooling/runtime-sdk/win-amd64/bin/rexkernel.dll`. Pass the DLL path: the default search folders are out of date.

**Game versions.** After editing `constants/game_versions.json`, run `python tools/generate_game_versions.py` and commit the regenerated files in the same commit.

**The project's own description (`.recomp.json`).** A small JSON file at the repo root that lists of recomps and decomps read instead of guessing from the README: recomp.board (<https://recomp.fyi>), spec <https://recomp.fyi/spec>, schema <https://recomp.fyi/schema/v1.json>. It carries the game, the disc revisions the project accepts, the type, the status, where it runs, the toolchain, the maintainers and what the project would welcome help with. A stale file is worse than none, so a PR that changes what the project *is* or *where it runs* updates it in the same PR: a new status, a disc profile that becomes supported or is dropped (plus `PROFILE_REGIONS` in `tests/test_recomp_json.py`, which ties the two files together), a release package for another platform, a maintainer joining or leaving. See `docs/feature/recomp_board_file/`.

**The release's own description (`recomplauncher.json`).** The file RecompLauncher reads from the top of every release zip (`tools/package_release.py` stages it): the player's copy of the game, the setup step that copies the game files out of it, the program Play starts, the settings the game's page shows, and the saves folder. `tests/test_recomplauncher_json.py` keeps it in step with the code: every program it names is one the release ships, every key a setting writes is one the game or the launcher knows, and every path is under `{install}` or `{data}`. A new setting belongs in `config/fable2_config.toml`, `src/core/fable2_config.cpp`, the launcher's UI **and** this file; a program that joins the release belongs in `start`/`prepare`. See `docs/feature/recomplauncher_support/`.

**Files.**

- `.cmd` and `.bat` files are checked out with CRLF (`.gitattributes`). Many sources are CRLF in a Windows checkout too. Edit with tools that keep line endings; Git Bash `sed -i` silently converts CRLF to LF.
- `.gitignore` ignores `/*.ps1`, `/*.py`, `/*.sh` and `/*.png` in the repo root. A new root script needs a `!` exception.

## Gotchas

- **Guest memory is big-endian.** Use `__builtin_bswap32/64`, `read_be`/`write_be` (`src/core/fable2_console.h`) or `REX_LOAD_*`/`REX_STORE_*`.
- **An override of `sub_X` that calls `sub_X` calls itself.** Call `__imp__sub_X` (or `__imp__<name>`) instead.
- **The ~3856 `BaseHeap::AllocFixed attempting to reserve an already reserved range` errors at startup are expected.** The game relies on those reserves failing; don't "fix" them (`docs/fix/main_menu_crash/`).
- **Host `RunScript` only from the world-update service** (`console::service_world_thread`). Starting a game script from the render thread corrupts the Lua VM (the alt-tab crash fixed in #189 and `docs/fix/alt_tab_script_crash/`). `tests/core/test_world_thread_runscript.py` enforces this.
- **Never register host scripts with `GeneralScriptManager`.** It writes them into save games, and loading the save brings them back. `tests/lua/test_recomp_scripts.py` enforces this (only `F5.lua` may).
- **Hooks run on guest threads:** touch registers and guest memory only, no file I/O.
- **The debug remote-control server** (`FABLE2_REMOTE_CONTROL`, port 8791) must stay compiled out of Release builds.
- **The game also builds on Linux (Vulkan), which CI doesn't check.** Put Windows-only code (`windows.h`, `GetAsyncKeyState`, Win32 calls) behind `#ifdef _WIN32` with a working non-Windows branch, so the build doesn't break on other platforms.

## Never commit

- Game files, XEX dumps, saves, shader dumps, or game text, dialogue, scripts or asset data (paraphrase in docs instead).
- Logs that contain player or local paths, and local paths in general.
- Personal Claude files: `CLAUDE.local.md`, `.claude/settings.local.json`.
