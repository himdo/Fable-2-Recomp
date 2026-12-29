# Title bar FPS read too high with VSync on

**Status:** merged · **Commits:** 5162170 (#291) · **Last checked against:** 36d2191

## What players saw

With **Vertical Synchronization** on (the launcher's default), the title bar's
FPS was the monitor's refresh rate *plus* the guest's frame rate. On a 60 Hz
screen the game reported about 90 FPS while loading (the guest runs at 30 there)
and 120 FPS at the main menu (the guest runs at 60). It looked as if VSync did
nothing, when in fact the picture was already updating 60 times a second.

## What caused it

Two different things were being drawn into the same window every second:

- the game's own frames (30 or 60 per second), and
- the recomp's overlay repaint, once per monitor refresh (60 per second).

VSync's *present gate* keeps the screen at most one update per refresh, so the
extra paints were dropped — the display was correct. But the counter the title
bar reads counted every paint that reached the presentation step, dropped ones
included. That is why the number was refresh + guest.

## What's different now

The counter only counts frames the display actually received, so the title bar
now reports what the monitor sees:

| 60 Hz screen | before | now |
| --- | --- | --- |
| loading (guest 30 FPS) | `90/30` | `60/30` |
| main menu (guest 60 FPS, VSync on) | `120/60` | `60/60` |

With **VSync off** the numbers are the paints themselves (nothing is dropped),
so they can still be higher than the refresh rate — that is the real rate the
window is being updated at.

## What players need to do

Nothing. No setting changed.
