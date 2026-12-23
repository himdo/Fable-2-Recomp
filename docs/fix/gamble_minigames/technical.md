# Gambling minigames on PC: technical notes

**Status:** in progress (branch `fix/gamble-minigames`) · **Commits:** — · **Last checked against:** f80eb74

Labels: **Verified** (read in the code or the game files), **Reported** (seen by a tester, not
reproduced here), **Inference** (reasoned, not checked).

The pub games (Keystone, Spinnerbox, Fortune's Tower) were made for a controller and a 16:9 TV.
On PC they had three problems:

1. The screen is stretched on wide windows.
2. Choosing things with the mouse and keyboard is hard; moving the mouse changes the bet.
3. The button prompts still show the Xbox controller layout.

This branch fixes all three by patching the games' Flash movies at startup (written beside the
originals, which are never changed) and by giving the mouse a cursor mode while a table is open.

## What the minigames are

- **Verified:** each game is a Scaleform GFx 2.1 movie (SWF 8, ActionScript 2, zlib-compressed
  `CWS`): `data/pubgames/{keystone,magedice,wizardstower}/game.swf`. `magedice` is Spinnerbox,
  `wizardstower` is Fortune's Tower. The stage is 1800x1300 in all three.
- **Verified:** the pub game code is a separate library linked into the game ("FablePub"). Per frame
  `PubGame_Update_82EEC088` reads the pad (`PubGame_ReadPad_830EB810`, which calls
  `InputGetPadState_822B2D60`) and `PubGame_SendPadToMovie_82EEAF60` passes it to the movie as one
  ActionScript call, `pubGame.SetPadValue(...)`, through `PubGameMovie_Invoke_82EEEFE0`. Nothing
  sends GFx mouse or key events, so the movies only ever see a pad.
- **Verified:** Bloodstone is a mode of the Keystone movie (`Keystone.bloodstone`), not a separate
  movie: it bets through the same `GameLoop` → `Navigate`, and `NextBetLocation` is a fixed angle
  map with no skipped spaces, so the hover covers all 46 spaces in both modes.
- **Verified:** during Keystone betting, A held raises the bet on the chosen space and B held lowers
  it (alongside the right stick). Fortune's Tower opens its bank menu with Y; B closes menus.
- **Verified:** the movies have no mouse handlers at all. Keystone moves its board selection by the
  left stick's angle (looked up per space), which is why diagonals are hard with WASD. The bet
  changes with the right stick, which is where mouse look sends the mouse.
- **Verified:** every movie draws its prompts with one icon sprite whose frames are labelled
  `a b x y ls rs lt rt lb rb`; the code picks one with `gotoAndStop(label)`. A/B/X/Y and the sticks
  are a glyph over a shared round background. Fortune's Tower also places the same glyph
  characters in its own big button sprites. The keycap texture swap
  (`src/core/fable2_keycap_swap.h`) never reaches these: they are vector art inside the SWF.
- `PubGameHost_LoadMovie_82EE6530` formats `"<folder>\game.swf"` with `StringPrintf_82EE4808`
  (the call at 0x82EE65BC) and opens it.

## The fix

### Patched movies (`src/gui/swf_patch.h`, `src/gui/pubgame_swf.h`, `src/gui/pubgame_movies.*`)

At startup (`Fable2App::OnPreSetup`, before the dir.manifest heal so the new files are listed)
`pubgame::BuildMovies` reads each `game.swf`, inflates it, and writes two uncompressed movies in
the same folder:

| File | Contents |
| --- | --- |
| `pads.swf` | the movie + the recomp script (cursor and 16:9 fit) |
| `keys.swf` | the same + keycap prompts for the current key map |

- **Keycaps.** `PlanIcons` finds the icon sprite by its labels (no fixed ids) and works out, for
  each label, the glyph character and the box its keycap fills: the glyph's own bounds for the
  triggers and bumpers, and for the glyphs drawn over the round background a square of the
  triggers' keycap size (the median, in the sprite's coordinates) centred on it, 0.7 of the
  background with no trigger to match. (Filling the whole background made those caps about 1.4x
  the trigger caps, and a three-letter label ran into the prompt text.) `ApplyKeycaps`
  turns each glyph character (by id, so every use in the movie changes) into a sprite holding a
  copy of the original glyph (instance `pad`) and a `DefineShape3` filled with a
  `DefineBitsLossless2` keycap from `RenderKeycapRgba` (`key`); the round background becomes a
  sprite holding its copy as `pad` (only when every glyph over it got a keycap). A frame script
  in those sprites (`onEnterFrame`) shows `key` while `_global.recompCursor.keys` is true
  (`kFlagKeys`: keyboard and mouse are the active device) and `pad` otherwise, so one movie
  follows a device change mid-game (a first version replaced the glyphs, and plugging in a
  controller kept the keycaps until the table was reopened). The parts are named `recompKey` /
  `recompPad`, each in a sprite of its own: **Reported (round 7):** with the parts as plain
  shapes only the Xbox art (itself a sprite) answered the script, and the keycap and the round
  background stayed. In AS2 only movie clips are scriptable, a named shape isn't (with each part in a
  sprite, **Reported:** the prompts switch with the device). Labels come from
  `IconKeyLabels`: with the cursor on, the table key map's keys (below; a button the table map
  names shows that key even over a regular key, so B shows RMB), else the key map's; `W A / S D`
  for the left stick, `Wheel` for the right stick when the cursor is on (`Mouse` with mouse look).
- **Pointer.** `AddPointer` adds an original arrow picture (`src/gui/pubgame_pointer.h`: gold
  gradient, dark brown outline, soft shadow, drawn in code) as a `DefineBitsLossless2`, a
  `DefineShape3` with its tip at (0, 0), a one-frame sprite (`swf::SpriteOf`) and an
  `ExportAssets` naming it `recompPointer`.
- **Script.** One DoAction is added to frame 1, after the movie's own code. It defines
  `_global.recompCursor` (also on `_root`) with `Update(x, y, sx, sy, ox, oy, flags)`, which sets
  `_root`'s scale and position and stores the cursor, and with `kFlagPointer` attaches the pointer
  to `_root` once (`attachMovie`, depth 1048000, above the games' own clips), moves it to the
  cursor and shows it (hidden without the flag). Inside `_root` it gets the same 16:9 squeeze as
  the board. In Keystone the script also wraps
  `Keystone.prototype.Navigate`: when the mouse moved, the space under the cursor (hit-tested
  against the board's per-space focus clips) gets the focus through the game's own
  `JumpToNewLocation`; otherwise the original runs. Only spaces the game's own stick
  navigation can reach from `current` take the focus (`recompCursor.Reach`, a walk over
  `angleMap`, the map `NextBetLocation` steps through). **Verified:** the map is split, the
  arch spaces (`OUT3`..`OUT18`) only lead to each other and the inside spaces (`IN3`..`IN18`,
  `LOW`, `HIGH`, `PAIR`, `TRIPS`, ...) only to each other, and nothing else checks the space
  when a bet is placed (`Bet`, `ChangeBet`), so a first version, which let the cursor focus any
  space, allowed inside bets during arch betting and arch bets during inside betting
  (**Reported**; with `Reach`, **Reported:** each phase keeps to its own spaces). In all three games it also wraps the bank
  menu, which lives in the shared `OverlayManager` package (**Verified**: same code in the three
  movies). `BankingMenu(ticks, pad, depth)` keeps its state on `this` (`bankOption` between
  `bankOptionFirst` and `bankOptionLast`, `bankInputEnabled`, `bankOptionShowTime`, the clip
  `overlays.overlay_bank` with `line0..3`); W/S change a local index and the end of the function
  redraws through `SelectBankingOption(select, option, enabled, time, clip)`. `enabled` comes
  from a local array, so the wrap of `SelectBankingOption` notes it per option in
  `this.recompBankEnabled` (the game calls it for every option when the bank opens). The wrap of
  `BankingMenu`, when the mouse moved over a line (bounding-box `hitTest`), selects that option
  the same way (new option on, old off, `bankOption`, the `G_moveSelector` sound) before the
  original runs. Disabled options can be selected, as with the keys (A on one plays the error
  sound).
- **Clicks in dialogs.** Every paper dialog is an `OverlayManager` overlay in
  `overlayManager.overlays` (quit, bank, bank submenu, cash-out, help, star rating, need chips, …);
  each prompt is a child `buttonN` holding the icon (`button`, sent to frame `a`/`b`/`x`/`y`) and
  its `label` (**Verified**). `overlayManager.AbsorbedInput()` is true while one is open. The
  host's pad reaches the game through `PubGame.SetPadValue(…, buttons)` every frame (XInput bits:
  A 4096, B 8192, X 16384, Y 32768), so the script wraps it: on the press of the mouse's A
  (`kFlagMouseA`, sent by the host while a mouse button that the table key map sends to A is held)
  with a dialog open, `recompCursor.Pick` decides what it means and that holds until release:
  - over a visible prompt (bounding box): that prompt's button, from the icon's `_currentframe`
    through `frameBits` (the icon sprite's frame numbers, from `PlanIcons`);
  - over a line of an open list menu: A (hover has selected it);
  - over the bank submenu's slider bar: no button, and the drag starts;
  - else nothing (a click on the paper does nothing).
  On the table (no dialog open) the press goes to `recompCursor.PickHint` instead: over one of
  the hints at the bottom, that hint's button; anywhere else the mouse's A stays A (place a bet,
  hold to raise). The hints are **Verified** in the three movies' code: Keystone and Spinnerbox
  show them with `ShowLegend` as `_root["button" + n]` (n = 1..5, icon child `button` sent to a
  frame label, words in `label`), and Fortune's Tower as `_root[N + "button"]` beside
  `_root[N + "ButtonText"]` (its own big button sprites, N in A B X Y LT RT LS, words in
  `StatusText`). A hint is hit over its icon (bounding box) or over its words only:
  `recompCursor.OverWords(clip, field)` maps the pointer (`gx/gy`) through `clip.globalToLocal`
  and tests `textWidth` (+4 gutters, at the field's `_xscale`) placed by the field's
  `getTextFormat().align` (a localized string can set it), within the field's `_y`/`_height`.
  **Reported:** a first version hit-tested the whole hint clip, whose text field is much wider
  than its word, so Odds lit up and took clicks over most of Place Bet beside it. All three fade
  them with `_alpha` and leave `_visible` alone, so a hint counts
  from `_alpha` 50 up. Keystone and Spinnerbox map the icon's frame through `frameBits`; Fortune's
  Tower maps the name. LS (Adjust Bet) is never picked: it is no single press, and the wheel does
  it. `frameBits` now also maps the `lt` and `rt` frames to `kPickLeftTrigger` /
  `kPickRightTrigger` (above the button bits), and the `SetPadValue` wrap turns those into the
  trigger pulled to 255 (the movies' `TRIGGER_THRESHOLD` is 30) instead of a button bit, so
  Payouts / odds (LT) and Stats (RT) work, in dialogs too. The hint under the pointer takes the
  same red as a dialog prompt (`pickHint`; for Fortune's Tower an object `{label: StatusText}`
  made once per hint as `recompHint`). While the pointer shows, the
  dialogs' prompts are words only (`recompCursor.ShowIcons` hides each `buttonN.button`; keys or a
  controller bring the icons back), and the word of the prompt under the pointer takes the
  dialogs' title red (`label.textColor`; a first version scaled the prompt, which grew it from
  its left edge). "The mouse
  is the way in" is `kFlagWords` from the host (`MouseWords`: keyboard and mouse active, no
  controller priority, the mouse used since the last key), so focus and idling don't flip it
  (an earlier version keyed it off the pointer being shown, which flipped on unfocus). In the
  list menus the A prompt (select) is hidden as a whole with the mouse, since clicking a line
  does its job, and in the pause menu the B prompt too (its first line resumes); a prompt left
  alone is moved to the middle of the pair (word centres from the left-aligned `label`:
  `_x + label._x + label.textWidth / 2`; the original `_x` is kept in `recompX`). A first version gave a click on anything but a prompt or a bank line no meaning, which
  broke clicking the first menu's items (round 4); round 5 added the other list menus.
- **Fades (Fortune's Tower).** The script also wraps `Fade.Init` and Fade's `IncrementTime` so
  the newest fade on a clip wins; it kept "Adjust Bet" under "Take Offer". See
  `docs/fix/fortunes_tower_hint_overlap/technical.md`.
- **List menus.** Four `OverlayManager` menus share the bank's shape (**Verified**): lines
  `line0..N` in their overlay, an option index between first and last, an input flag, redraw
  through `SelectBankingOption`, the `G_moveSelector` sound:

  | Method | Overlay | Option | Input flag |
  | --- | --- | --- | --- |
  | `BankingMenu` | `overlay_bank` | `bankOption` | `bankInputEnabled` |
  | `ShimMenu` (first menu) | `overlay_shim` | `shimOption` | `shimInputEnabled` |
  | `ShimPauseMenu` (Esc) | `overlay_shim_pause` | `shimPauseOption` | `shimInputEnabled` |
  | `ShimMergeMenu` | `overlay_shim_merge` | `shimMergeOption` | `shimMergeInputEnabled` |

  `kListMenus` lists them; each gets the same hover wrap, and `SelectBankingOption` records
  `enabled` on the menu clip (`clip.recompEnabled`), since the menus share option indices. For this the override now calls `Update` *before* the original, so the flags are
  this frame's when `SetPadValue` runs.
- **Chip slider.** `BankingSubMenu` places `thumb` from `bankSliderDelta` (0 … `bankSliderMax`)
  between the markers `thumb0` and `thumb1` each frame, and moves it with left/right (**Verified**).
  The wrap sets `bankSliderDelta` from `recompCursor.Slider(clip)` (where the cursor is along the
  bar, 0 at `thumb0`, 1 at `thumb1`) while a press that began on the bar is held, and steps it by
  `max(1, ceil(max / 20))` on each wheel notch (the wheel is the right stick, unused there).
  The bar's ends are `thumb0._x` and `thumb1._x` (**Verified** in the movie: the same 13×35
  marker sprite as `thumb`, at x 643.6 and 1153.6 in the overlay). `Slider` takes the pointer's
  point through `overlay_banksub.globalToLocal`. Two earlier versions (the cursor's stage point
  straight into `globalToLocal`, then `getBounds(_root)`) put the drag ahead of the mouse on a
  wide window (**Reported**).
- **Where the pointer is.** `Update` places the pointer in `_root` at the cursor's `_root`-local
  point (the stage point with the 16:9 fit undone), and stores `recompCursor.gx/gy` =
  `_root.localToGlobal` of it; the slider pairs that with `globalToLocal` (**Reported:** works).
  `hitTest` takes yet another space in GFx 2.1 (**Reported:** the stage point puts the board's
  hover about ×1.45 towards the centre on a 21:9 window, the same as the slider's first
  version; the `localToGlobal` point broke hover entirely). So `recompCursor.Calibrate`
  measures it: a hidden copy of the pointer (`_alpha` 0) is stretched into a half-plane whose
  edge is at a known `_root` position (`getBounds(_root)`), a binary search with `hitTest` finds
  that edge in hit space, and two edge positions per axis give `hx = ax·lx + bx` (y alike). It
  runs when the 16:9 fit changes and every 300 updates; every `hitTest` uses `hx/hy`, and the
  stage point when the measurement fails.
  The bytecode is written by `As2Writer`;
  `tools/swf_as2_dump.py` disassembles it (and the games' own code, into a scratch folder only).
- The movies are rebuilt each start and only written when they change.

### Loading them (`fable2_hook_pubgame_movie_path`, 0x82EE65BC)

Right after the path is formatted, the hook rewrites `game.swf` in place (same length) to
`keys.swf` while the keyboard and mouse are the active device, else `pads.swf`, and records the
stage size. A game whose movies weren't written keeps `game.swf`.

`keys.swf` holds both arts (see the keycaps below), so it is loaded for every device.

For checks, the debug cvar `pubgame_movie` (not in the config file; `cvar pubgame_movie <value>`
in the `~` console, read each time a table opens) forces the pick: `auto` (default), `game` (the
original), `pads` or `keys`. (A `pubgame_debug` readout made with `createTextField` drew an
empty box: the games' fonts come from the font library, so a field made at run time has no
glyphs. It was removed.)

### Each frame (`src/core/hotfunc/pubgame/PubGame_SendPadToMovie_82EEAF60.cpp`)

After the original, the override stamps "a pub game is running" and, for a patched movie, calls
`recompCursor.Update` with seven numbers, built like the original's arguments (an array of GFx
values made with `ProcessLoopVcall_8221FC28` + `GFxValue_Init_82EED730`, filled with
`GFxValue_SetNumber_82EEEF90`). `pubgame::ComputeFrameView` gives:

- the cursor in stage coordinates: the movie is shown "show all", so a 16:9 frame shows the full
  1300 height and a wider strip of stage, centred;
- the 16:9 fit: the frame is stretched over the window by the fit-window code, so `_root` is
  squeezed by the inverse (across for wide windows, up and down for narrow ones) around the
  middle. With fit-window off (the game's aspect float 0x8209FE7C stays 16/9) the presenter
  letterboxes instead, and only the cursor is mapped into the box.

**Letterbox after a resize.** **Reported** (himdo, then reproduced): start at 16:9, sit at a table,
maximize to a wide window: the movie is fitted right, but the picture beside it is stretched, and
getting up and sitting down again doesn't fix it; a game started wide is fine. So something the
pub game draws behind the board takes its shape from the game's aspect once, at startup. Which
game code caches it is not traced (the same open question as the frozen-scene snapshots in
`docs/feature/fit_window/technical.md`). Instead, the fit-window code records its first aspect
(`pubgame::NoteStartupAspect`, from `fitwindow::ApplySize`), and while the aspect differs from it
(`pubgame::NeedsBars`, 0.01 apart) a table is shown as the original game shows it: the override
passes `fit = false, letterboxed = true` (board not squeezed, cursor mapped into the box) and sets
`pubgame::State().bars`; `fitwindow::ui::TickVideo`, which already letterboxes Bink videos, turns
`present_letterbox` on while `pubgame::Active()` and `bars`, and off when the table closes. Once on,
the bars stay until the player leaves (`KeepBars`): **Reported:** forcing `ws aspect 21:9` at a
table and going back to `auto` while seated left a thin strip of old picture at each side until the
table was reopened, so the table also keeps something from when it opened.

### Input (`src/input/pubgame_cursor.h`, `keyboard_gamepad.h`, `mouse_wheel_listener.h`)

While the stamp is fresh (250 ms) and `[input] pubgame_mouse_cursor` is on:

- mouse look stops, so the cursor is free; the mouse no longer moves the right stick;
- the keys follow the table key map, `TableKeyMap(keyboard_gamepad_map, pubgame_key_map)`: the
  `pubgame_key_map` entries first, then every normal entry whose key it doesn't name, so a key
  listed there loses its normal jobs (E stops being A). Default `LMB:A,RMB:B,E:X,Q:Y,F:LT`: left
  click places a bet, right click lowers it or backs out, Q is the bank, E the inside bets, F the
  odds (Q's normal job). Mouse buttons count only while the cursor is over the window. A first
  version hard-wired LMB = A and RMB = B and dropped the map's mouse buttons, which left X and Y
  with no key in the default map (no bank in Fortune's Tower);
- the Windows cursor is hidden while it's over the window and the movie is a patched one (the movie
  draws the pointer); it is not recentred;
- the cursor's position in the window is published for the override, with the time it last moved;
  the override sets `kFlagPointer` while it moved in the last 5 s and no controller has priority
  (`PointerShown`), so keyboard or pad play doesn't leave an arrow on the board;
- each wheel notch becomes a short right-stick push (3 polls on, 3 off), which the games read as one
  bet step.

## Testing

- `tests/native/test_swf_patch.cpp`: SWF round trip, icon plan and keycap size, keycap
  replacement, script placement, branch offsets, stored zlib, the window-to-stage mapping and fit,
  labels (normal and table), the table key map, the pointer picture, its tags and script, when it
  shows, the board, bank, pad and slider wraps in the script, the prompt frame bits, wheel pulses,
  the clickable table hints (PickHint, OverWords, trigger picks) and the letterbox rule
  (NeedsBars, KeepBars, the first startup aspect).
- `tests/Fable2.Launcher.ConfigTests`: the launcher writes and reads back `pubgame_mouse_cursor`
  and `pubgame_key_map`; `tests/config/test_config_template.py` checks the launcher's
  `DefaultPubgameKeyMap` against the staged config.
- **Reported (first in-game test):** the patched movies load, hover chooses Keystone spaces and the
  16:9 fit works on a wide window; the Windows arrow, the big keycaps and the missing bank key led to
  the pointer, the keycap size rule and the table key map.
- **Reported (second in-game test, Keystone):** the pointer, hover and the new keycaps work; the
  bank menu answered only to W/S (led to the bank wrap). Some letters of the bank menu's
  highlighted line and of the exit confirmation drew broken or missing.
- **Reported (third in-game test, Fortune's Tower and Keystone):** bank hover works. The quit
  dialog had nothing to hover and a left click anywhere confirmed (even on Cancel); clicking the
  chip slider's marker confirmed the amount. That led to clickable prompts and the slider drag.
  Broken glyphs also showed in Fortune's Tower and in a Keystone chip-stack badge (a digit).
- **Reported (fourth in-game test):** the Esc menu and the first menu had no hover, and the first
  menu's items could no longer be clicked; the clickable prompts led to the request for words
  instead of keycaps in dialogs.
- **Reported (review round, Release build, 3440x1440, Keystone):** the launcher's Pub games panel
  shows, edits and saves both keys. The table hints are clickable, and after the words-only hit
  test only the hint under the pointer turns red. Windowed 16:9 then maximized: bars, a normal
  board, the world filling the window again after leaving; `ws aspect 21:9` at a table gives bars
  with the cursor on the space it points at. Not checked: the hints in Fortune's Tower, a
  non-English locale's hint words.
- **Not yet checked in game:** the list menus' hover and clicks, words-only prompts, the prompt grow, the slider drag and wheel,
  bank hover in Spinnerbox, the table keys in all three games,
  and the stage mapping at 21:9 and 4:3. If the cursor and the highlighted space disagree, the
  mapping assumption ("show all", 16:9 frame) is the first suspect.

## Known gaps

- The help pages' "Controls" picture of a controller stays as it is.
- Spinnerbox and Fortune's Tower have no spaces to hover; they get click = A, wheel = bet, the
  clickable hints and the keycaps.
- After the window's shape changes from the one the game started with, the tables are
  letterboxed at 16:9 instead of filling the window (see "Letterbox after a resize"), until the
  game is restarted at the new shape. The HUD's placement after such a resize is a fit-window
  matter, not this fix.
- The coin toss and card games testers mentioned may be other movies; not looked at.
- **Broken letters: not this fix.** **Reported:** with `cvar pubgame_movie game` (the original
  movie, no recomp changes) the letters break as well, worse in places; it comes and goes between
  sessions, and redrawing the text (hover) can clear it. So the cause is outside the patched
  movies (renderer side); see `docs/fix/pub_game_text_glitch/technical.md`. Earlier notes: Only text drawn at a size not drawn before breaks (the selected bank
  line grows; the confirmation text is large), and the broken letters show pieces of other
  pictures. The patched movies don't touch fonts or text (new ids are above the movie's highest;
  only the icon sprite's glyph shapes change). **Inference:** the Flash player draws each letter
  into a glyph-cache texture the first time it's needed at a size, and the renderer may miss that
  update. Next step: compare `pubgame_movie game` with `pads` / `keys`.

## Test material

Two saves from himdo (a chest save and a save in front of the travelling game master) are kept
outside the repo, never committed.
