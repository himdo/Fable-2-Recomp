# Function naming for recent PRs: overview

**Status:** first round merged; second round in an open PR · **Commits:** f451b72 (#238) · **Last checked against:** 779aa24

## What it is

The recomp turns every function in the original game into C++. Most of them only have automatic names made of a prefix and a number, which say nothing about what they do. When a change relies on one of those functions, the project gives it a real name in its list of function names, so the next person reading the code knows what it is.

When the mouse aiming change (#183) was approved, the maintainer asked for this to be done for every recent change. This work named the 22 game functions that the last 40 changes on master used without a real name.

## What was named

- **Photo mode:** five game functions it calls. Three are the game's own Lua commands (hide the HUD, hide world icons, set the time of day). The other two rebuild the colour grading after a time-of-day change.
- **The texture morph fix:** the function that presents each frame, and the texture morph release that now runs after it.
- **Subtitles and HUD text every tick:** the per-tick game frame update, the menu and HUD update, and its timer.
- **Cloth smoothing:** the cloth update chain, the pose blend that draws characters, and the matrix helpers they share.
- **One wrong name fixed:** a function whose name said it computed a hash doesn't hash anything. It turns a rotation plus a scale into a matrix, and it is now named for that.

## Second round (December 2026)

Two pieces of work were set aside for now: changing how the job minigames judge a button press (#337), and finding out why some shooting range targets stay standing after a hit (#335, issue #270). Both taught us how parts of the game work, so this round keeps that knowledge by naming 25 more functions:

- **The job and expression meter,** used by blacksmithing, woodcutting and held expressions: how its marker moves, how a press is judged and how the scripts read the result.
- **Drawing moving objects:** how the game hands new positions to the thread that draws, and how some objects are drawn smoothly between two positions.
- **The shooting range and the Costume Party rock:** the commands the quests use to keep targets in view and to remove the rock.

## What players notice

Nothing. Only names, comments and docs changed; the game behaves exactly the same.

## For contributors

Open branches that touch the renamed functions need the new names after merging master. PR #71 is the one known case.
