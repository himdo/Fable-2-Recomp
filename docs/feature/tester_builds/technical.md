# Test builds for PRs and features: technical notes

**Status:** open PR #275 (the playtest scripts; the rest is a proposal) · **Commits:** 2a5723a, 6801b58, c01d29b (#275) · **Last checked against:** 0c0593a

Claims are labelled **Verified** (checked in this repo, in GitHub's API or in the named public source), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). The request comes from the project's Discord (25 Nov 2026), as summarised on 2 Dec 2026. The deep dive was done on 2 Dec 2026 on a Mac without game files: nothing was built, run or uploaded. GitHub's docs and other recomps' workflows were read the same day.

## Goal

- **Reported (himdo):** the next patch won't be soon. Several PRs are open and need a lot of testing.
- **Reported:** community members offered to test. The aim is to make testing simpler, for master and for single feature branches, without testers needing the C++ toolchain.

## Summary

- **Only codegen needs game files**, and only `default.xex`. The SDK DLLs and the launcher build without any.
- **Releases are built and uploaded by hand** today. CI never builds the game.
- **Installed launchers never see pre-releases**, so a GitHub pre-release is a safe place for a test build.
- The big recomps (UnleashedRecomp, Zelda64Recomp) build every PR in CI **by keeping the game files in a private GitHub repo**. That works, but it puts the game on GitHub, which this project has avoided so far.
- A **self-hosted runner** on this public repo is what GitHub advises against, and anyone with write access could run code on that machine.
- **Suggested first step** (himdo's call, nothing agreed): hand-built test pre-releases, plus CI-built launcher artifacts per PR, plus a build label in the log and a test-report form. Automate later only if testing becomes frequent.
- **Done in the meantime:** option (c) is scripted. `tools/playtest/` installs the toolchain and builds any branch on the tester's own PC from their own `.iso`, so testers need no developer knowledge (see "What changed").

## What a build needs

- **Verified:** `fable_2_manifest.toml` `[entrypoint]` has `file_path = "default.xex"` and `out_directory_path = "generated/default"`. Its only include, `fable2_switch_tables.toml`, is tracked in the repo. Codegen reads nothing else from the disc.
- **Verified:** `build.cmd:139-150` runs `rexglue codegen fable_2_manifest.toml` on a fresh clone, then CMake, which can only list the generated sources after codegen. README:563-564: codegen re-runs when the manifest or `default.xex` change, and a clean build compiles ~291 generated translation units (60,462 guest functions).
- **Verified:** `CMakeLists.txt:213-217`: the build never copies `data/` (~6.5 GB). It's only needed to run the game.
- **Verified:** `tools/build_runtime_sdk.cmd` (the SDK fork: runtime, D3D12 plugin, codegen tool) and `launcher/build-launcher.cmd` (a `dotnet publish`) use no game files.
- **Verified:** `tools/package_release.py:17-19,59-77` packages an allowlist: `fable_2.exe`, `rexruntime.dll`, `rexgpu-xenos.dll`, `fable2_build.json`, the launcher, README, config template, `locales.txt`, licences, the recomp Lua scripts and the keycap font. Symbols go into a second zip, and `SHA256SUMS` covers both. `tests/tools/test_package_release.py` checks the exact list ([legal_and_distribution](../legal_and_distribution/technical.md#what-a-release-contains)).
- **Verified:** the game reads and hash-checks the player's own `default.xex` at every start (`src/core/fable_2_app.h:635-680`, the `[xex-verify]` lines). A build is useless without the player's disc.
- **Inference:** `fable_2.exe` holds the recompiled game code, as every public release already does. A test build changes how often that is published, not what is published. `generated/` (the recompiled C++ source) is never distributed.
- **Verified:** api.github.com lists releases 1.0.0 to 1.6.1, all published by `himdo`, each with one `*_windows.zip` (~100 MB since 1.5.0) and a GitHub SHA-256 digest. 1.1.1 and 1.4.1 were marked pre-release. The repo's only workflow is `tests.yml`, so releases come from `build.cmd package` on the maintainer's PC (README, "Packaging a release").
- **Inference:** build time isn't documented. A cold build also compiles the SDK fork and its submodules, so expect well over an hour on a 4-vCPU hosted runner without a compiler cache (the job limit is 6 h).

## Build labels today

- **Verified:** `src/core/fable_2_app.h:426` logs `[native-build] configuration=… linked_sdk=…`. It holds no version, branch or commit.
- **Verified:** `tools/package_release.py:129-132` stamps `git describe --tags` into `fable2_build.json` unless `--version` is given, so a package built off a tag reads like `1.6.1-23-gabc1234`. The game doesn't log it; the launcher shows it (`MainWindow.xaml.cs:281`).
- **Verified:** `UpdateChecker.ParseVersion` (`launcher/Fable2.Launcher/UpdateChecker.cs:151-158`) keeps only the leading `major.minor[.patch]`: `1.6.1-23-g…` counts as 1.6.1, `1.6.2-test.1` as 1.6.2, and `test-pr272` as no version at all.

## The launcher's updater and pre-releases

- **Verified:** `UpdateChecker.cs:16,88` asks `GET /repos/himdo/Fable-2-Recomp/releases/latest`. **Reported (GitHub REST docs):** "The latest release is the most recent non-prerelease, non-draft release." So pre-releases are never offered as updates.
- **Verified:** `UpdateChecker.cs:57-73`: the in-place upgrade needs exactly one `Fable_2_recomp_v*_windows.zip` with a GitHub digest, from this repo's release downloads.
- **Verified:** `UpdateChecker.cs:48-51`: no update is offered when the installed version doesn't parse or isn't lower than the latest release.
- **Inference, naming hazards** that follow from the three points above:
  - A test build stamped `1.6.2-test.1` counts as 1.6.2, so the real 1.6.2 would **not** be offered to that folder.
  - A stamp such as `test-pr272` doesn't parse, so that folder would **never** be offered updates.
  - `git describe` on a branch (`1.6.1-N-g<sha>`), or a tag like `1.6.1-test.N`, is safe: it counts as the last release.
- **Inference:** a "test builds" channel in the launcher would need a setting, a call to the release *list* filtered on `prerelease`, a picker, and care that the in-place upgrade would overwrite the stable install's program files. A separate folder is simpler until testing is regular.

## Running a test build next to the normal install

- **Verified:** saves go next to the exe (`src/core/fable_2_app.h:772`, `exe_dir / "saves"`), and so does the shader cache (README:99-100). A test build in its own folder has its own saves and an empty cache.
- **Verified:** README:82-84: the launcher's game-folder setting can point at game files elsewhere (it passes `--game_data_root`), so a test folder needs no second extraction.
- **Verified:** README:100: the recomp Lua scripts are copied from next to the exe into the content tree at every start, and the exe's copies win. **Inference:** sharing game files between a stable and a test install is fine, but a test build that adds a new script leaves it, and its `dir.manifest` line, in the shared `data/`.
- **Inference:** a test build starts with an empty shader cache, so it stutters more at first unless the tester copies `cache/` across ([shader_compile_stutter](../../fix/shader_compile_stutter/technical.md)). Copying (not moving) `saves/` keeps the main saves safe.

## Options compared

| Option | Game files on GitHub? | Who can run code where | Effort | Notes |
|---|---|---|---|---|
| a) Self-hosted runner on the maintainer's PC | No | Anyone with write access, on that PC | A few hours | GitHub advises against it for public repos |
| b) Private asset repo + GitHub-hosted runners | **Yes** (private) | GitHub's VMs only | A day | What UnleashedRecomp and Zelda64Recomp do |
| c) Bring your own XEX (testers build) | No | Testers' own PCs | None | Keeps the toolchain barrier the feature is meant to remove |
| d) Hand-built test pre-releases | No | The builder's PC, as today | 1–2 h to script, then a build per test | Uses existing tools; no new trust boundary |
| e) CI builds of the parts without game files | No | GitHub's VMs only | About an hour for the launcher | Covers launcher-only changes; SDK DLLs need a compatibility check |

### a) Self-hosted runner

- **Reported (GitHub Docs, "Secure use reference"):** "self-hosted runners should almost never be used for public repositories on GitHub, because any user can open pull requests against the repository and compromise the environment". Environments with required reviews don't isolate a run on a self-hosted runner.
- **Verified:** the repo is public and owned by a user account (api.github.com). **Reported (GitHub Docs):** runner groups, which restrict which workflows may use a runner, are an organization feature.
- **Verified (CLAUDE.md, Workflow step 5):** contributors push branches to origin directly. **Inference:** any of them could change a workflow on their branch to run on that runner. Fork PRs can be held for approval, but branch pushes by collaborators can't. The runner's machine holds the XEX, and on a personal PC, everything else on it.
- **If chosen anyway:** a dedicated VM holding only the XEX and the toolchain, triggered only by `workflow_dispatch`, ephemeral (JIT) runners, and the runner offline except while building.

### b) Private asset repo on GitHub-hosted runners

- **Verified (their public workflows):**
  - `hedge-dev/UnleashedRecomp` `validate.yml` checks out a private repo (`secrets.ASSET_REPO`, `secrets.ASSET_REPO_TOKEN`) and copies it into `UnleashedRecompLib/private`. Its `docs/BUILDING.md` says that folder holds `default.xex`, `default.xexp` and `shader.ar` from the game.
  - Fork PRs run through `pull_request_target` behind an `external` environment that needs approval (`validate-external.yml`).
  - `Zelda64Recomp` `validate.yml` clones a private repo the same way (`secrets.ZRE_REPO_WITH_PAT`). Its `update-pr-artifacts.yml` adds download links for each PR's builds to the PR description.
- **Inference, legal:** this keeps a copy of the game executable on GitHub. **Reported (GitHub Acceptable Use Policies):** users may not post content that "infringes any proprietary right of any party". It's private, it's common in the scene and it has been tolerated, but it goes against this project's clean-distribution stance ([legal_and_distribution](../legal_and_distribution/technical.md)) in the current DMCA climate. It needs an explicit decision by himdo.
- **Inference:** `pull_request_target` with secrets is a known risk of its own, because the run has the base repo's secrets. Unleashed gates it with an approval environment.

### c) Bring your own XEX

- Testers with the toolchain can already build any branch: `git fetch origin <branch>`, check it out, `build.cmd -release fable_2` (LLVM ≥ 22, Ninja, CMake, VS Build Tools, Python with pefile; CLAUDE.md, "Build and test").
- **Now scripted** for testers without the toolchain: `tools/playtest/` installs it and builds a chosen branch (see "What changed"). The barrier left is time (1–2 h for the first build) and disk space (about 25 GB), not knowledge.
- Shipping `generated/` instead would publish a translation of the game's code as source, the same legal class as the exe but easier to redistribute. Not recommended.

### d) Hand-built test pre-releases

- `build.cmd package` on a branch, then `gh release create <tag> --prerelease` with the zip, the symbols zip and `SHA256SUMS`.
- **Verified:** installed launchers ignore pre-releases, and the project has used pre-releases before.
- Needs a tag per test build that stays below the next release (`1.6.1-test.N` or `1.6.1-pr272.N`; see the naming hazards above), and clean-up after the branch merges.

### e) CI builds of the parts without game files

- **Launcher per PR (Inference: safe and cheap):** `build.cmd launcher` needs only .NET 8, which the tests job already installs. Uploading `Fable2Launcher.exe` with `locales.txt` as an artifact covers launcher-only fixes, such as the vsync fix proposed in [vsync_option_no_effect](../../fix/vsync_option_no_effect/technical.md).
- **SDK DLLs per PR (Inference: risky):** they build without game files, and a tester could put them next to an existing `fable_2.exe`. But the post-build PE cleaning trims `rexruntime.dll`'s exports to what the exe imports (`CMakeLists.txt:552-560`). A DLL from a different SDK commit can fail to load or misbehave, so this is only safe with a compatibility check between exe and DLLs.
- **Reported (GitHub Docs):** artifact attestations give signed provenance for CI-built files without a certificate. Artifacts are kept 90 days by default (configurable per upload), and downloading them needs read access to the repo. Pre-release assets stay until they're deleted.

## Distribution and safety

- **Checksums:** `package_release.py` already writes `SHA256SUMS`, and GitHub publishes a digest for every release asset (seen on all releases).
- **Signing:** `plans/av-clean-builds.md:27` records "no code-signing certificate". Builds are made byte-stable instead (`tools/repro/clean_pe.py`). **Inference:** each test build is a new, unsigned file to antivirus and SmartScreen, so testers should expect warnings.
- **Symbols:** ship the symbols zip with every test build. Crash-log offsets need the matching `fable_2.pdb` to turn into names ([player_reports](../../fix/player_reports/technical.md)), and the 1.6.1 release has no symbols zip attached.
- **Build label (proposed):** stamp the branch and PR number into `fable2_build.json` next to the `git describe` version, and log that line at startup next to `[native-build]`, so every log names its build.
- **Reports (proposed):** an issue form "Test report" asking for the build label, what was tested and the result, hardware (GPU, driver, CPU, memory, OS), graphics mode and display mode, and the `logs` folder. The same fields as the bug template proposed in [player_faq](../player_faq/technical.md).

## Proposed path (for himdo to decide)

1. **Launcher artifacts per PR** (about 1 h): a job that runs `build.cmd launcher` and uploads the launcher with `locales.txt`, kept ~14 days. No game files.
2. **Hand-built test pre-releases** (1–2 h to script): a small packaging option that stamps branch, commit and PR into `fable2_build.json`, names the zip `Fable_2_recomp_v<last release>-test.<N>_windows.zip`, and prints the `gh release create --prerelease` command. Branches on origin only.
3. **Build label in the log** (about 30 min plus a test): log the version from `fable2_build.json` at startup.
4. **Test-report form** in `.github/ISSUE_TEMPLATE/`, and a "How to test" list in each PR or docs pair (most fix docs here already have one under Verification).
5. **Tester instructions:** unzip into a new folder, point the launcher's game folder at the existing game files, copy (don't move) `saves/` and `cache/`, report with the build label.
6. **Only if testing becomes frequent:** automate, choosing between an isolated self-hosted VM triggered by himdo only (a) and a private asset repo on hosted runners (b), with the legal question decided explicitly.

### Open decisions

- Who may build and publish test builds.
- Public pre-releases, or links shared only on Discord.
- Whether game files may ever sit on GitHub, even privately (option b).
- Whether a self-hosted runner is acceptable at all (option a).
- How long test pre-releases stay up, and who deletes them.
- Whether every test build ships its symbols.

## What changed

The playtest scripts, kept outside the repo since 21 Nov 2026, are now in `tools/playtest/`, with a guide for testers. The rest of this page is still a proposal.

- `tools/playtest/1_install_prerequisites.cmd` and `.ps1`:
  - Restarts itself elevated, so Windows asks once.
  - Installs with winget, skipping what's already listed: Git, CMake, Ninja, LLVM, Python 3.13, the .NET 8 SDK, and VS 2022 Build Tools with the `VCTools` workload.
  - Checks that `dotnet --list-sdks` really has an SDK 8 or newer (a runtime alone isn't enough) and reinstalls the x64 SDK if not.
  - Installs `pefile`.
- `tools/playtest/2_build_and_install_the_game.cmd` and `.ps1`, all under `%USERPROFILE%\Fable2Playtest`:
  - Checks the tools from step 1.
  - Clones the repo into `source\`, or fetches if it's already there.
  - Lists the origin branches with `git for-each-ref --sort=-committerdate` in an `Out-GridView` picker, falling back to a numbered list.
  - Force-resets `source\` to `origin/<branch>` and updates the SDK submodule.
  - Asks for the `.iso` once (`iso-path.txt`) and reads `default.xex` from it with `tools/x360extract` (built with `build.cmd dev`, `--files default.xex`).
  - Writes a small `run-build.cmd` that calls `vcvars64.bat`, puts the found .NET SDK and Python first on PATH and runs `build.cmd package`, logging to `build-log.txt`.
  - Unzips the newest `out\dist\*_windows.zip` over the play folder `Fable 2\`, which keeps saves, settings and game files, and writes `playtest-build.txt` (branch and commit).
  - Extracts the whole disc into the play folder once, if `default.xex` or `data\levels.bnk` is missing.
  - Makes a "Fable 2 playtest" desktop shortcut to the launcher.
- Fixed while porting (`1_install_prerequisites.ps1`, and the LLVM check in step 2):
  - **Build Tools without the C++ part.** winget lists Build Tools as installed even when its C++ workload is missing, so step 1 skipped it. Step 2 then said to run step 1 again, which skipped it again. Step 1 now runs the same `vswhere -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64` check as step 2, and if that fails it adds the `VCTools` workload with the Visual Studio Installer's `setup.exe modify`.
  - **LLVM older than 22.** Step 1 skipped LLVM when any version was installed, but the build needs 22 or newer (older ones fail with STL1000; README, "Building"). Both scripts now read the major version of the clang++ that `build.cmd` would use (the one on PATH first, else `C:\Program Files\LLVM\bin`). Step 1 runs `winget upgrade LLVM.LLVM` when it's too old, and stops with what to do if that doesn't help. Step 2 stops and says to run step 1 again.
  - **VS 2022 Build Tools on a PC with a newer Visual Studio.** Step 1 now skips the Build Tools package when any Visual Studio already has the C++ tools (`vswhere -products *`), instead of downloading VS 2022 Build Tools again.
- `tools/playtest/README.md`: the tester's guide (what you need, the four files, both steps, where everything goes, what to report, removing it).
- `tests/tools/test_playtest_scripts.py`: checks the scripts against the repo, because they never run in CI.
  - Each `.cmd` starts its own `.ps1`, and the files are ASCII (Windows PowerShell 5.1 reads a BOM-less `.ps1` as ANSI).
  - The repo URL is right, and the winget list covers the README's prerequisites.
  - The LLVM minimum matches README's "LLVM 22 or newer".
  - What step 2 relies on still exists: `build.cmd package`, `x360extract`'s `build.cmd dev`, `--files` and `-o`, `package_release.py`'s `*_windows.zip` in `out/dist` with `Fable2Launcher.exe`, and the disc layout it checks for.
  - On Windows, both scripts parse in PowerShell.
- README "Playing the game", CLAUDE.md's layout table and `tests/README.md` point to them.
- No game functions are involved, so nothing was named in the manifest.

**Disk space**, measured on the PC that ran the checks:

- **Toolchain:** about 10 GB. LLVM 3.0 GB, Build Tools 3.6 GB, Windows Kits 1.8 GB, plus Git, Python, .NET and CMake.
- **Code and build:** about 5 GB. A clone with the SDK submodule about 2.2 GB, `generated/` 0.3 GB, and `out/` with the SDK and Release builds about 2.2 GB.
- **Game files:** about 7 GB.
- The guide therefore asks for about 25 GB.

## Verification

- `python -m pytest`: 539 passed, 1 skipped, 15 xfailed before. After the change, the new `test_playtest_scripts.py` adds 30 tests, all passing on Windows, including the PowerShell parse.
- The parse check fails on a deliberately broken `.ps1` ("Unexpected token '{'").
- Launcher tests and `generate_game_versions.py --check` were unchanged before and after.
- `check_manifest_names.py --base origin/master` reports three placeholder names both before and after. The branch is behind master and doesn't touch the manifest, so these are master's later renames seen in reverse.
- On the Windows PC used for the port, the new checks were run on their own:
  - The LLVM check found clang++ 23 in `C:\Program Files\LLVM\bin`.
  - `vswhere` found the C++ tools in VS 18 Build Tools, so step 1 would now skip VS 2022 Build Tools there.

## Not tested

- The edited scripts weren't run end to end: neither step 1 from start to finish nor a full step 2 build. The originals were in use outside the repo before the port (Reported).
- The new install paths weren't exercised: adding the C++ workload to an existing Build Tools, and upgrading an old LLVM. A fresh PC or Windows Sandbox would cover them.
- Nothing was built, run or uploaded for the pre-release and CI options.
- Build times on a hosted runner, the artifact download experience and swapping SDK DLLs are all untested.
- The naming hazards were read from the launcher code and GitHub's docs, not tried with a real pre-release.

## Follow-ups

- **Easier delivery of the scripts.** Testers download four files one by one from GitHub today. Better options:
  - `package_release.py` also writes a small `Fable_2_playtest_scripts.zip` that can go on a release or the Discord.
  - Step 2 could keep itself up to date from its own clone.
- **One disc copy per PC.** Each play folder gets a full copy of the game files (about 7 GB). The launcher's game-folder setting could point at an existing extraction instead.
- **The build label** from "Proposed path" step 3 would let `playtest-build.txt` come from the game's own log instead.

## Sources

1. GitHub Docs, read 2 Dec 2026: "Secure use reference" (hardening for self-hosted runners); "Approving workflow runs from forks"; "Managing access to self-hosted runners using groups"; "Workflow artifacts"; "Storing and sharing data from a workflow"; "Downloading workflow artifacts"; REST API "Get the latest release"; "GitHub Acceptable Use Policies".
2. [hedge-dev/UnleashedRecomp](https://github.com/hedge-dev/UnleashedRecomp): `.github/workflows/validate.yml`, `validate-external.yml`, `validate-internal.yml`, `docs/BUILDING.md`.
3. [Zelda64Recomp/Zelda64Recomp](https://github.com/Zelda64Recomp/Zelda64Recomp): `.github/workflows/validate.yml`, `update-pr-artifacts.yml`.
4. [Releases · himdo/Fable-2-Recomp](https://github.com/himdo/Fable-2-Recomp/releases), via api.github.com.
