# Specs, settings guidance and FAQ: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What it does

A proposal for three things players keep asking for: a minimum and recommended spec, a guide to which settings suit which hardware, and a short FAQ. Players also found the README's settings descriptions hard to follow.

## Draft FAQ

These answers reflect the state on 2 Dec 2026.

- **What PC do I need?** There's no official minimum or recommended spec yet. The team is collecting reports to write one. When you report a problem, include your hardware.
- **Why are the textures blurry?** They're the original textures from 2008, made for 720p. Raising the internal render scale and output resolution in the launcher makes things sharper, but it can't add detail that isn't there.
- **Why does it stutter in the first few minutes?** The game is preparing its graphics effects for your card the first time it sees each one. It settles after 5 to 10 minutes. See [shader stutter](../../fix/shader_compile_stutter/overview.md).
- **Does co-op work?** Not in 1.6: every controller is player 1. It worked in 1.5.1, with a black-screen bug on the title screen. A fix is in review. See [co-op](../../fix/coop_all_player_one/overview.md).
- **Is there an Android or Linux version?** An Android port exists, made by a separate project. A native Linux build is in progress, and some players already build it themselves. The Windows version also runs through Proton, a little slower.
- **The game crashed or looks wrong. What should I do?** Update your graphics driver first. If it still happens, report it with your hardware and the files listed below.

## Settings guide (to write)

To be written once enough reports are in: for a few typical PCs, which render scale, frame cap and options to start from, and what each setting costs.

## Reporting a problem

Include:

- the game version;
- your operating system, processor, graphics card, driver version and memory;
- your launcher settings (resolution, render scale, frame cap, display mode, vsync);
- from the game folder: the **logs** folder, and **fable2_crash.log** or **fable2_stall_dump.log** if there is one.

A bug report form on GitHub that asks for all of this is planned.

## What players need to do

Nothing yet. Your reports with hardware details are what the spec and the settings guide will be built from.
