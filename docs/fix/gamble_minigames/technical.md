# Gambling minigames on PC: technical notes

**Status:** no commit yet (research only) · **Commits:** — · **Last checked against:** 431d23c

Branch: `fix/gamble-minigames`. Labels: **Verified** (read in the code or the game files),
**Reported** (seen by a tester, not reproduced here), **Inference** (reasoned, not checked).

The pub games (gambling minigames) were made for a controller and a 16:9 TV. On PC they
have three problems, each tracked below:

1. The screen is stretched on wide windows.
2. Choosing things with the mouse and keyboard is hard.
3. The button prompts still show the Xbox controller layout.

## What the minigames are

- **Verified:** the pub games are separate Scaleform (Flash) movies, not GUI book pages:
  `data/pubgames/{keystone,magedice,wizardstower}/game.swf` (compressed `CWS`, SWF version 8).
  They share `common/fonts_*.swf` and have their own localization XML.
- **Verified:** all three movies export `overlay_controller` and `__Packages.GamePad`.
  `wizardstower` also exports `buttonAG`, `buttonBG`, `buttonXG`, `buttonYG` and `buttonLS`.
- **Verified:** winnings are paid by `PubGame_PayResult_825ABDC0` (see
  `docs/feature/qol_candidates/technical.md`).
- **Open:** which in-game names match `magedice` and `wizardstower` (Fortune's Tower and
  Spinnerbox are the candidates), and whether the coin toss and the card-speed game the
  testers mention are these movies or something else.

## 1. Stretched screen

- **Reported (himdo):** on a widescreen display the gambling screen scales oddly.
- **Verified:** `src/core/fable2_fit_window.h` renders at the window's aspect and stretches the
  frame to fill the window. The game's own 2D quads and text are squeezed back by
  `fit_window_quad_power` / `fit_window_text_power`, and loading screens keep 16:9
  (`fit_window_native_16x9`). See `docs/feature/fit_window/technical.md`.
- **Inference:** the Scaleform movie is drawn by a path the fit-window squeeze doesn't cover,
  so it is stretched to the window. The likely fix keeps the movie 16:9 in the middle, the way
  loading screens are handled.
- **Next:** capture the screen at 16:9 and 21:9 with `shot` and find where the movie's
  viewport or stage size is set.

## 2. Hard to select with mouse and keyboard

- **Reported (himdo):** choosing the board uses WASD. In one game the mouse raises and lowers
  the bet instead of selecting. The coin toss (Hook Coast) uses a small circle to place a bet,
  and the card-speed game (Knothole Glade) uses the circle to pick cards.
- **Reported (delta4o, unsure):** keys 1 and 3 may once have made the mouse act as a hover
  selector. Nobody has confirmed this.
- **Inference:** the movies read the pad through ActionScript (`__Packages.GamePad`), so the
  mouse reaches them only as a virtual stick or as mouse-look. A fix either maps the mouse
  to the cursor the movie draws, or gives clear keys for each action.
- **Next:** find how pad input reaches the movie (host input → game → Scaleform), and log which
  mouse and keyboard actions currently reach each game.

## 3. Xbox button prompts

- **Reported (himdo):** Keystone doesn't show keyboard and mouse buttons, though every controller
  icon was replaced.
- **Verified:** the keycap swap (`src/core/fable2_keycap_swap.h`, `src/gui/prompt_textures.h`)
  only rewrites textures in `data/art/gui/gui_textures.bnk`: every `Art\GUI\Controller\...` icon
  that `IconLabel` (`src/gui/prompt_labels.h`) knows, plus the `abyx.tex` and
  `frames_elements.tex` atlases. That bank holds no pub game textures.
- **Inference:** the button art is drawn inside each SWF (vector shapes or sprites), so the
  texture swap never sees it. Options: patch the SWFs at load time, set the button
  symbols from the host, or hook what `GamePad` uses to choose an icon.
- **Next:** find how the game loads these SWFs (the Scaleform player entry points), and whether
  the icon choice is made in ActionScript or in native code.

## Test material

Two saves from himdo (a chest save and a save in front of the travelling game master) are kept
outside the repo, never committed.
