# Playtest scripts: build and play a test version

These scripts let you build and play a version of Fable 2 Recompiled that hasn't been released yet, so you can help test it. You don't need to know how to program. You double-click two files and answer two questions.

A **branch** is one work-in-progress version of the game, usually one fix or feature being worked on. When someone asks you to test something, they'll tell you which branch to pick.

Test versions are unfinished. They can crash or behave strangely; finding that out is the point of testing them. They're installed in their own folder, so your normal game and its saves are never touched.

## What you need

- A Windows 10 or 11 PC.
- Your own Fable 2 Game of the Year disc image (`.iso`). Nothing from the game is ever downloaded; the scripts read the game files from your disc image.
- About **25 GB** of free space on drive C: about 10 GB for the build tools, about 5 GB for the code and the build, and about 7 GB for the game files.
- An internet connection.
- Permission to install programs on the PC (Windows asks once, in step 1).
- Time: step 1 takes 15 to 30 minutes. The first build in step 2 takes **1 to 2 hours**. Later builds are much faster.

## Get the files

Download these four files and put them **all in the same folder**, for example a new folder on your Desktop:

- `1_install_prerequisites.cmd`
- `1_install_prerequisites.ps1`
- `2_build_and_install_the_game.cmd`
- `2_build_and_install_the_game.ps1`

To download one from GitHub, click its name above the file list, then click the download button (**Download raw file**) at the top right of the file.

Each `.cmd` file only starts the `.ps1` file with the same name next to it, so all four must be in one folder. Windows may warn you that the files came from the internet. That's expected.

## Step 1: install the build tools (once)

1. Double-click **`1_install_prerequisites.cmd`**.
2. Click **Yes** when Windows asks for permission.
3. Wait. The window lists each tool as it installs it, and skips anything you already have. Visual Studio Build Tools is the biggest download.
4. When it says *All prerequisites are installed*, press Enter and **restart the PC**.

It installs Git, CMake, Ninja, LLVM, Python, the .NET 8 SDK and Visual Studio Build Tools (with its C++ part). You can run it again at any time; it only installs or updates what's missing.

## Step 2: build and install a branch

1. Double-click **`2_build_and_install_the_game.cmd`**.
2. A window lists the branches, newest first. Type part of the branch name you were given in **Filter**, select it and click **OK**. The **You built** column shows the one you built last time.
3. The first time only, choose your Fable 2 `.iso` in the window that opens. The script remembers it.
4. Wait while it builds. The window fills with text; that's normal. The first build takes 1 to 2 hours.
5. When it says *Finished*, it opens the game folder and puts a **Fable 2 playtest** shortcut on your Desktop. Press Enter to close the window.

Open **Fable 2 playtest** on your Desktop to start the launcher, then click **Play Fable II**.

## Testing another branch, or a newer version of the same one

Run step 2 again and pick the branch. It downloads the latest changes, rebuilds only what changed, and installs over the previous test version. Your test saves and settings are kept. The game files are copied from your disc image only the first time.

## Where everything goes

Everything is in the folder `Fable2Playtest` in your user folder (`C:\Users\<you>\Fable2Playtest`):

| Item | What it is |
| --- | --- |
| `Fable 2\` | The test game. Its `saves` folder holds your test saves, kept between builds |
| `Fable 2\playtest-build.txt` | Which branch and version you built, and when |
| `source\` | The code the game is built from. The script resets it to match GitHub every time, so don't change anything in it |
| `build-log.txt` | Everything the last build printed |
| `iso-path.txt`, `last-branch.txt` | Your disc image and your last branch, remembered for next time |

The **Fable 2 playtest** shortcut on your Desktop opens the launcher in `Fable 2\`.

## Reporting what you found

Say which branch you tested. The first line of `Fable 2\playtest-build.txt` has the branch and version. Then say what you tried and what happened, and your PC (graphics card, processor, Windows version). Post it where you were asked to test, for example the Discord.

**If a script stops with PROBLEM:** take a screenshot of the window, and send it together with `build-log.txt` from the `Fable2Playtest` folder.

## Removing everything

Delete the `Fable2Playtest` folder and the **Fable 2 playtest** shortcut. The build tools stay installed; you can remove them from **Settings > Apps** if you don't need them.

## For developers

The scripts automate the steps in the main README's [Building](../../README.md#building) section: `build.cmd package` in a fresh clone, with `default.xex` read from the tester's `.iso` by `tools/x360extract`. `tests/tools/test_playtest_scripts.py` checks that they still match the repo. Background and design notes: [docs/feature/tester_builds](../../docs/feature/tester_builds/technical.md).
