# Performance settings, tracker and recommended settings: overview

**Status:** merged · **Commits:** 779aa24 (#318) · **Last checked against:** c9b4832

## Why

Players have told us the game runs slower than it should, and for at least one of them 1.7.0 didn't help. Many PC games and GPU apps (NVIDIA's "optimal settings", for example) offer recommended settings for your PC and show how well the game ran. This project brings both to the Fable II Recomp launcher, and uses what they measure to make the game itself faster.

## What is planned

1. **A performance history.**
   - Every time you play, the game quietly saves how it ran: average FPS, the slowest moments (the "1% lows"), stutters, and which settings you used.
   - Loading screens and menus are left out.
   - In the launcher you'll see your last session and a list of earlier ones.
   - You can compare two sessions to see what a change did. It also tells you when a difference is too small to mean anything.
   - The history says what held the game back: the frame-rate cap, your graphics card, the game's own processing, or shaders being prepared.
   - One button makes a file for bug reports, with your user name taken out.
2. **Recommended settings for your PC.**
   - The launcher looks at your graphics card, processor, memory, screen and drive.
   - It suggests Low, Medium, High or Ultra settings, marks one "Recommended for your PC", and says why for each choice.
   - It shows exactly what will change before applying anything.
   - You can still change any setting yourself; the preset then shows as Custom.
   - You can always go back to your previous settings.
   - These replace today's Quick Presets, which only change the resolution and texture filtering.
3. **A faster game.** The measurements point at what to fix first. Each fix is measured before and after.

## What we know already

- **Internal resolution is the biggest cost.**
  - The launcher currently starts at 2x, which is too much for many laptops and older cards.
  - On a PC with only integrated graphics (no separate graphics card), 1x is the starting point.
- **Turning off MSAA anti-aliasing** gave about 15% more FPS in testing. Edges get a little more jagged.
- **Leave the "Unlimited" frame rate alone.** It is experimental. A 30 or 60 FPS cap that matches your screen is smoother.
- **Several speed-ups only work with the D3D12 renderer**, so on Windows, D3D12 is usually the better choice.
- **Hybrid Intel processors** (12th generation and later) can run smoother with "Prefer Performance Cores", especially on Windows 10.
- **If the game is on a hard disk or USB drive**, "Preload Game Data" can remove hitches when new areas load, if you have 16 GB of memory or more.

## How you can help now

If the game runs badly for you, we'd love numbers from your PC. Before the history screen exists, the test steps are in [the technical notes](technical.md#test-protocol). In short:

1. Note your processor, graphics card, memory, screen, and whether the game is on an SSD or a hard disk.
2. Start the game. Versions after 1.7.0 record every session by themselves. On 1.7.0 and older, open the console with `~` and type `log_guest_fps true`.
3. Stand and walk for a minute in Bowerstone Market, in a tavern and out in the countryside.
4. Close the game and send us the newest folder in `perf\sessions`, or on 1.7.0 and older the newest file from the `logs` folder.

If 1.7.0 was not faster for you than 1.6.1, the same steps on both versions help most of all.

## What you need to do

Nothing yet. This is the research stage. The new screens will come in later versions, and nothing changes for you until then.
