# Enable co-op: technical notes

**Status:** open PR #272 · **Commits:** 0e66663, 7f204a0, d6941be, f2e3c65, 692ace9, cd6f344, bf8abbb, 3aee3d3, 5efa5b7, cfc0a1d, 9046ce4, c68058f, 36c3d66, 89266e4, 43d609e, c9634ff, e651d13, 71006e7 · **Last checked against:** 431d23c

## Goal

Let player 1 and player 2 each use an independently chosen device (keyboard &
mouse, or any of up to four gamepads), picked from the launcher, instead of
every controller always driving player 1 — and without reintroducing the
black main menu the old remap-everything-to-player-1 workaround existed to
avoid.

## Design

### Config and launcher

Five `[input]` keys in `fable2_config.toml` (`src/core/fable2_config.h`/`.cpp`,
`config/fable2_config.toml`, `launcher/Fable2.Launcher/Fable2ConfigFile.cs`):

- `enable_coop` (bool, default `false`): master switch. The launcher's
  **Enable co-op** checkbox (`MainWindow.xaml`'s `EnableCoopCheck`) writes
  this; unchecked, the rest of this feature is inert and behaviour is
  unchanged from before.
- `device_assignment` (string, default `"P1:keyboard,P2:gamepad1"`): which
  device each player uses — `keyboard`, or `gamepad1`-`gamepad4` (1-based,
  in controller connection order). Written by the launcher's
  `Player1DeviceCombo`/`Player2DeviceCombo` as `P1:<device>,P2:<device>`.
- `coop_join_in_game_only` (bool, default `true`): keep player 2's device
  disconnected until gameplay is running (see the gate below).
- `keyboard_gamepad_map_p2` (string): player 2's keyboard map, same
  `Key:Button,...` format as `keyboard_gamepad_map`. Empty disables the
  keyboard for player 2. The default is **numpad-only** on purpose, because it
  has to coexist with player 1's map on one keyboard; `NumpadEnter` is Start,
  which is the button player 2 presses to join.

`enable_coop` and `coop_join_in_game_only` deliberately have **no cvar**:
`enable_coop` is read in `OnPreSetup`, before the console exists, and a knob
that looks live but is not would be worse than none. `Fable2App::LogCoopState()`
logs the resolved state instead (see "Diagnosability").

### Device routing (`src/input/device_routing.h`)

The ReXGlue SDK's input system (`rex::input::InputSystem`) assigns physical
and synthetic devices to guest users through a `rex::input::DeviceAssignment`
policy. The SDK ships one, `SlotAssignment`: every synthetic device (keyboard,
NOP) feeds guest user 0, and physical pad ordinal *N* feeds guest user *N*.
That's the right default for single-player (keyboard and the first pad both
drive the one player), but it can't split the keyboard across two players or
let a player use a pad other than the one matching their user index.

`fable2::CoopDeviceAssignment` is a second policy, implementing the same
interface, that instead routes strictly by the `device_assignment` cvar:
`DevicesForUser(user_index, ...)` returns either the matching synthetic
keyboard device id or the physical device whose ordinal matches `gamepadN`'s
0-based index — exactly one device per player, so nothing needs merging. It's
installed in place of `SlotAssignment` only when `enable_coop` is true
(`Fable2App::OnPreSetup`, `fable_2_app.h`).

`"P1:keyboard,P2:keyboard"` is a supported setup, not a clash: the two players
get different synthetic ids (`kKeyboardDeviceIdP1`/`P2`) driven by different
maps. Two players on the same *gamepad ordinal* is the only real clash, and
the launcher swaps the two players' devices rather than allowing it.

`ParseAssignment()` splits entry by entry (`,` then the first `:`) and is
case- and whitespace-insensitive. It deliberately does **not** search for
`"P1:"` anywhere in the text, which an earlier version did: `"XP1:gamepad2"`
was then read as player 1's entry. An unrecognized device token (`gamepad5`,
`pad1`, empty) keeps that player's default rather than becoming some other
device silently.

`CurrentAssignment()` caches the parse and re-does it only when the cvar's
text changes, so the guest input path — which calls it once per poll per
player — doesn't allocate. It **copies** the cvar's text into the cache
rather than holding a `string_view` into the cvar's live storage, which the
console can rewrite from another thread.

### The gameplay gate (`src/input/coop_gate.h`) — what fixes the black menu

The black main menu is Fable 2's front end being driven by a non-primary guest
user. The SDK's primary-slot remap (`FABLE2_PRIMARY_SLOT_REMAP`,
`thirdparty/rexglue-sdk/src/kernel/xam/xam_input.cpp`) prevents that by
swapping whichever pad just pressed a button into guest user 0 — which is
exactly what per-player routing must not do, so co-op switches it off. That
left the black menu as a documented hazard with a "don't press anything yet"
warning.

Instead, player 2 is simply **not connected until a game is running**.
`CoopDeviceAssignment::DevicesForUser(1, ...)` returns empty unless
`fable2::coop::GameplayActive()`, so the guest sees
`X_ERROR_DEVICE_NOT_CONNECTED` for user 1 in the front end and a press there
is impossible. Player 1 is never gated — they drive the menu.

The signal is photo mode's own `detail::world_is_top()` predicate: the world
state is on top of the game-state stack, i.e. not the front end, not a menu,
not a loading screen (the same test as `0x821D4430..0x821D4498`). It is
sampled from the `GameWorldState_Update_821D43D8` override in
`fable2_photo_mode.h`, every 250 ms, before the hook runs (while `r3` is still
the `GameWorldState` `this`) with `ctx` saved and restored around it, because
`world_is_top()` calls two guest virtuals. It is sampled whenever co-op is on,
not only when the gate is, because the same signal decides whether player 2 is
reported as signed in (below).

**What the sample must not be read as.** The first version treated the sample
as live state: `GameplayActive()` was "a world-on-top sample arrived in the
last 2 s". That is wrong for everything that legitimately covers the world —
and the co-op join screen is one of those things. Two seconds after it opened,
player 2's pad reported not connected, which from the guest's side is
indistinguishable from unplugging it: the screen asking player 2 to choose a
profile could not be operated by player 2 at all. The pause menu, the map, the
inventory, dialogue, cutscenes and region loads had the same problem.

So the first world-on-top sample now **latches** "a game is running", and only
two things clear it:

- `Game_QuitToFrontEnd_8233CAC8`, whose hand-tuned override calls
  `coop::NoteLeftGameplay()`. It is the game's single entry into the front-end
  transition (Quit and Save-and-Quit from the pause menu, the frame loop's
  timer, the difficulty feature's Hardcore window), so it is the right place
  for "player 2 stops existing". That is the only line added to the override;
  it touches no guest state.
- the world update going quiet for `kPumpStaleMs` (60 s). This is the backstop
  for any other route back to the menu, and it is deliberately much longer
  than a region load or a long cutscene, because none of those may disconnect
  player 2.

`coop_join_in_game_only = false` opts out of the device gate entirely, for the
case where the latch never closes — the one failure mode of this design, and
the reason the escape hatch and the startup log exist.

### Player 2's profile, and the freeze on the co-op join screen

Pressing Start on player 2's pad does open Fable 2's own join screen, which
offers the joining player their own profile or player 1's heroes. Picking the
profile row froze the game. Why, end to end:

1. `CoopProfile_HandleInput_82479F18` is that screen's input handler (reached
   from `sub_82479BF0` with event code `r5 == 2`). It asks
   `CoopProfile_NeedsSignIn_8247B510`, which reads the joining player's user
   index from the screen's `+300` and asks
   `Xam_GetSigninState_82CBC150` — the game's `XamUserGetSigninState` thunk.
2. The runtime hosts exactly one Xbox profile, so that answers 0 ("not signed
   in") for guest user 1, always
   (`thirdparty/rexglue-sdk/src/kernel/xam/xam_user.cpp`). The only thing the
   screen can then offer player 2 is an Xbox sign-in.
3. So it calls `Xam_EnsureUserSignedIn_828867C0`, which calls
   `XamShowSigninUI` and then busy-waits on the guest thread:
   `while (!System_UiIsUp_82378CA0()) { sleep 1 ms; pump; }` followed by
   `while (System_UiIsUp_82378CA0()) { ... }` — wait for the system overlay to
   open, then wait for it to close.
4. `System_UiIsUp_82378CA0` reports the guest flag at `0x834968E4`, which
   `System_PumpXamNotifications_82184968` writes from `XN_SYS_UI`
   notifications. The runtime's `XamShowSigninUI` opens nothing and broadcasts
   `XN_SYS_SIGNINCHANGED` and then `XN_SYS_UI(off)` — never `on`. The first
   loop therefore never ends. (The SDK's own dialog dispatcher,
   `xeXamDispatchDialog`, does broadcast `on` before `off`; `XamShowSigninUI`
   is the one that doesn't.)

The fix is to answer the question the screen actually asks. Three wrapper
overrides in `src/core/hotfunc/coop/CoopSignIn.cpp`, all gated on
`enable_coop`:

- **`Xam_GetSigninState_82CBC150`**: guest user 1 is reported as *signed in
  locally* (state 1, no Live account) while `coop::Player2SignedIn()`. The
  screen then never needs an overlay, so step 3 never happens. Player 2 shares
  player 1's single profile, which is also what the screen's other option
  ("use player 1's heroes") means anyway, and is the only answer this runtime
  can give honestly.
- **`Xam_ShowSigninUI_82CBC5F8`**: arms one host-side "the overlay is up"
  reply, so that any path that still reaches a sign-in wait completes it
  instead of hanging. The answer then comes from the signed-in-user mask at
  `0x834968D8`, which `System_PumpXamNotifications_82184968` rebuilds through
  the thunk above — so a join either succeeds or is refused, but never hangs.
- **`System_UiIsUp_82378CA0`**: consumes that one reply (`true` once, then
  `false`), which is exactly what the two loops need. Nothing else in the game
  calls this predicate — its only three callers are the game's three
  `XamShowSigninUI` wrappers — so no other code can take the pulse, and a
  pulse nobody collects goes stale after a second rather than leaving the
  guest believing an overlay is open.

`Player2SignedIn()` (`src/core/coop_signin.h`) is
`enable_coop && coop_player2_profile && GameplayActive()`. The gameplay
condition keeps the front end byte-for-byte as it was: the main menu is
single-player, it is the one place a second guest user is known to cause
trouble, and it never asks about player 2. `coop_player2_profile = false` is
the escape hatch, and leaves the freeze fixed either way (step 3 then
completes and refuses the join instead of hanging).

### Host keys no longer depend on the device assignment

`KeyboardGamepadDriver::GetDeviceState` was the host's whole per-frame keyboard
pump: window focus, F5 (`f5lua::poll_f5`), the keycap prompt swap
(`keycap::UpdatePromptMode`, `UpdateFromActiveDevice` at the time), the
debug-console toggle (F4), the photo-mode hotkeys (`PollPhotoModeKeys`) and
the in-game difficulty cards (F8,
`difficulty::RequestInGameDialog`) all lived in the player-1 branch.

`InputSystem::GetState` only calls `GetDeviceState` for the ids the assignment
returned (`src/input/input_system.cpp`), so with co-op on and **both players on
gamepads** — the most ordinary co-op setup — nothing was ever routed to the
keyboard pad, that function was never called, and F4, F5, photo mode, the
difficulty cards and the keycap swap silently stopped working.

Those pieces moved to `PollHostHotkeys()`, called from `EnumerateDevices()` —
which the SDK runs on every poll for every guest user, whatever the assignment
says — as well as from `GetDeviceState`, so single-player ordering is
unchanged. Everything in it is edge-detected against a stored previous state,
so a repeat call with the same key state does nothing; a 1 ms latch stops the
photo-mode menu's time-based auto-repeat from counting one frame twice when the
SDK polls both guest users back to back. `host_focused_` and `unlock_vk_` are
published for the pad-assembly path to reuse.

Mouse look and the cursor lock stay in `GetDeviceState`: they are only
meaningful when a player is actually using the mouse, and that player is
whoever was assigned `keyboard`.

### Player 2's keyboard pad (`src/input/keyboard_gamepad.h`)

`KeyboardGamepadDriver` enumerates a second synthetic device
(`kKeyboardDeviceIdP2`) when co-op is on and `keyboard_gamepad_map_p2` has at
least one binding; `kKeyboardDeviceIdP1` keeps the id it always had, so
single-player resolution is byte-for-byte the same. `GetP2DeviceState()` reads
buttons, triggers and **both** sticks, sharing `host_focused_` and
`console_open_` with player 1's path (recomputing them locally meant player 2's
keys ignored F4 whenever nothing updated `console_open_`).

The right stick is new to the map format: `axis = 3/4` and the names
`RStickUp`/`RStickDown`/`RStickLeft`/`RStickRight` (aliases `RU`/`RD`/`RL`/`RR`).
Player 1 gets the right stick from the mouse, but player 2 has no mouse, so
keys are the only camera they can have. Player 1 can use them too: they are
accumulated into `key_rx`/`key_ry` and merged after the mouse path, which
*assigns* `rx`/`ry` rather than adding to them.

Choosing the keyboard for player 2 with an empty map leaves that player with
no device at all, which from the game's side is indistinguishable from an
unplugged controller. `WarnOnceIfPlayer2KeyboardIsEmpty()` says so in the log
once; the launcher ships a default map so the UI route can't reach it.

### Launcher

- **Co-op** panel: the **Enable co-op** checkbox, the two device dropdowns, a
  **Connect player 2 only once you are in the game** checkbox
  (`coop_join_in_game_only`), and a live hint line naming both devices and the
  key player 2 joins with.
- **Player 2 Keyboard** panel: a second press-a-key editor, shown whenever
  player 2 is on the keyboard. The row-building code was generalized from
  fixed fields to a `KeybindEditor` (the panel plus its index-aligned capture
  fields and button combos), so both lists share one implementation.
- Picking the other player's gamepad swaps the two players' devices instead of
  assigning one pad to both — what the click actually meant.
- A warning lists any key both keyboard maps bind, since both are polled with
  `GetAsyncKeyState` and a shared key moves both heroes at once.
- `DeviceLabel()` keeps internal tokens out of the UI; an earlier version
  printed "Controls (gamepad1)". Another earlier bug put the XAML entity
  `&amp;` in a C# string, so the panel title rendered literally as
  "Keyboard &amp;amp; Mouse Controls".

### The merge that kept both save lines (review of #272)

Review could not build the launcher:

```
MainWindow.xaml.cs(2010,40): error CS7036: There is no argument given that
corresponds to the required parameter 'editor' of
'MainWindow.CollectKeybinds(MainWindow.KeybindEditor?)'
```

It was a merge artifact, and it was on the branch, not in the reviewer's tree.
This branch replaced master's one line

```csharp
_advanced.KeyboardGamepadMap = CollectKeybinds();
```

with two guarded ones, one per player. Master then gained #261 (Preload Game
Data), which adds its own line to the same part of `CollectAdvanced`, and the
merge of master into this branch (`a95f05c`) resolved that region by **keeping
both sides**: the branch's two calls *and* master's old one, now four lines
below. `CollectKeybinds` no longer takes no arguments, so the launcher stopped
compiling. Everything else that merge added is #261's own and correct --
checked by diffing it against the branch's pre-merge state, where that one line
is the only addition that is not #261's.

The fix is to delete that line. It was already done, twice, four lines above.

**Not** by passing `null`, which is what the error invites: `null` means "there
is no editor for this player", which collects to `""`, and `""` written over
`KeyboardGamepadMap` is how player 1's keyboard stops working -- exactly what
the review saw when it tried. That is also why a no-argument overload
forwarding to player 1 would be the wrong repair: it would make a future
re-merge of this region compile and then silently wipe the map whenever the
keybind editor had not been built, which is the same bug with the alarm
switched off. A build error is the right behaviour here; what was missing was
something to hear it.

**Why CI did not.** `tests/Fable2.Launcher.ConfigTests.csproj` compiles the
launcher's plain C# files one by one, and `MainWindow.xaml.cs` is not among
them because it is WPF; no step built the launcher project itself. So CI was
green on a branch whose launcher did not compile, and the first person to find
out was the reviewer. `.github/workflows/tests.yml` now runs
`dotnet build launcher/Fable2.Launcher/Fable2.Launcher.csproj -c Release`
before the launcher tests -- it needs nothing the workflow had not already set
up for the tests, and it fails on exactly this.

### One keyboard player is *the* keyboard player

Review feedback: with player 1 on a pad and player 2 on the keyboard, the
mouse never hid when you clicked into the window, the launcher opened a second
"Player 2 Keyboard" editor, and that player was stuck on the numpad map.

The rule now is `fable2::KeyboardIsShared()` (`src/input/device_routing.h`):
player 2 has a map of their own **only when both players picked the
keyboard**. With a single keyboard player, whichever of the two it is, there
is nothing to share, so that player gets the ordinary
`keyboard_gamepad_map`, the mouse look, the cursor hiding and the aim swap,
exactly as in single-player.

In the driver (`src/input/keyboard_gamepad.h`) that is one branch:
`GetDeviceState(kKeyboardDeviceIdP2)` falls through into player 1's path
instead of `GetP2DeviceState` unless the keyboard is shared, and the
enumeration of that device follows the same rule (the map that has to carry a
binding is `keyboard_gamepad_map` or `keyboard_gamepad_map_p2` accordingly).
The empty-map warning is likewise only about the shared case.

The mouse was the visible half of this: the whole mouse path (cursor
recentering, hiding, the right-stick mapping) lives in that player 1 branch,
so a keyboard player routed to guest user 1 never reached it.

In the launcher, the "Player 2 Keyboard" panel now appears only when both
players are on the keyboard; with player 2 alone on it, the ordinary keyboard
panel says so (`Launcher_DescriptionPlayer2UsesTheseBindings`), and the join
hint names the key from the map that player actually drives. When both are on
the keyboard the first panel is titled "Player 1 Keyboard & Mouse", so the two
editors can be told apart.

**Not changed:** picking the keyboard for player 1 while player 2 is on it
does not push player 2 back to a pad. Two players on one keyboard is a
supported setup (that is what the second map is for), so there is nothing to
resolve; the swap only exists for the one case that cannot work, both players
on the *same pad ordinal*.

### Button prompts when the two players are on different devices

With one player on the keyboard and the other on a pad, the prompts were
whatever player 1 had: the swap read guest user 0's last device
(`ActiveDeviceIsSynthetic(0)` in `src/core/fable2_keycap_swap.h`) and patched
the one copy of each prompt texture in guest memory. Player 1 on the keyboard
meant the pad player read "Space" and "Tab"; player 1 on a pad meant the
keyboard player got no keycaps at all.

There is nothing per-player to patch here: Fable 2's co-op shares one screen
and the game draws both players' prompts from the same texture, which is why
the answer is a third *version* of each texture rather than a second mode.

`gui::PromptMode` (`src/gui/prompt_texture.h`) now has three entries, and
`PromptTexture` carries a payload and a live surface for each:

| Mode | Shows | Chosen when |
| --- | --- | --- |
| `kPromptController` | the game's own art | nobody is on the keyboard |
| `kPromptKeycap` | the key that drives that button | nobody is on a pad |
| `kPromptDual` | the keycap with the art as a corner badge | one player on each |

`gui::PromptModeForPlayers(p1_keyboard, p2_keyboard)` is that table, and
`KeycapSwap::TargetMode()` feeds it the launcher's assignment
(`fable2::CurrentAssignment()`) whenever `enable_coop` is set. It deliberately
does **not** follow whoever pressed something last: each change of mode
rewrites every prompt in guest memory and rescans the 512 MB physical view for
any texture whose address isn't cached (`ApplyModeChange`), so two players
with different devices would have flipped the whole HUD back and forth, and
paid for it, every time control passed between them. Outside co-op nothing
changes: the mode still follows the keyboard player's last device.

#### Drawing the dual version (`src/gui/prompt_textures.h`)

`DrawPromptImages` builds `rgba[kPromptDual]` the same way it builds the
keycap version, then `DrawDualBadge` shrinks the game's own art for that
button into the region's bottom-right corner (`DualBadgeRect`: 7/16 of the
region's smaller side, so 28x28 on a 64x64 icon and 14x14 on a 32x32 one).

Three details make the badge readable at that size:

- **The art is cropped to what it draws.** The icons leave a wide transparent
  margin and a soft glow around the button, so `OpaqueBoundsTiled` takes the
  bounding box of the pixels above alpha 24 and `FitSquare` fits that into the
  badge without stretching it. Without the crop the button would be about half
  the badge.
- **The shrink is a box filter** (`ShrinkTiledRegionLinear`), not the bilinear
  sampling `RenderKeycapLinear` uses, because it averages the whole footprint:
  a 52 px crop into the 14 px badge of a 32x32 icon is a 3.7x shrink, where
  bilinear reads 4 of the ~14 source pixels behind each output one and the
  badge aliases into noise.
- **A crowded cap gets out of the way.** A label with two rows (the d-pad and
  stick grids) or more than two characters ("Tab", "RMB") reaches the corner
  the badge wants, so `DrawDualKeycap` draws that cap inset and pushed up and
  to the left (`RenderKeycapInset`, which now takes a vertical offset and a
  size so it can do this for the 32x32 icons too). A whole smaller label beats
  a bigger one with its last character behind a badge.

The badge stays strictly inside its region, which is not a free choice: a cap's
rounded corner is transparent, so letting the badge overhang it looks tempting,
but on an atlas that lands in the *neighbouring cell* (`abyx.tex` packs A, B, Y
and X 64 px apart) and on a lone icon the tile edge simply clips it.

What a pad player reads off a 28 px badge is mostly colour and shape: the face
buttons are the green A, red B, yellow Y and blue X of the game's own art, and
those stay apart from each other long after the letter inside them stops being
legible.

#### A latent bug in the blend this uncovered

`CompositeLinearRegion` (`src/gui/keycap_compose.h`) composited a partly
transparent pixel as `orp * 255 / oa`, where `orp` is already colour x alpha
and `oa` that same alpha: the quotient is the straight-alpha result and the
extra factor of 255 overflowed the `uint8_t` cast, turning every soft edge
into random colours. Nothing had hit it, because the only thing composited
until now was a keycap whose every pixel is fully opaque or fully transparent
— the comment above `RenderKeycapLinear`'s "solid opaque ring" describes this
fringe and works around it. The badge's edges are soft, so it showed at once.
Fixed to `orp / oa`, with a regression test.

#### The in-game cards follow the keyboard player too

`fable2::PromptPlayerIndex()` (`src/input/device_routing.h`) is the guest user
whose last-used device the host's own prompts ask about: the keyboard player,
which is player 2 when player 1 took the pad, and player 1 otherwise. The
difficulty cards (`difficulty_dialog.h` `KeyboardActive()`) used user 0, so
with player 2 on the keyboard they showed a pad prompt to the person holding
the keys. The key they *name* still comes from `keyboard_gamepad_map`, which
is correct: a single keyboard player always drives that map (see "One keyboard
player is *the* keyboard player" above).

### The console's own pad has to keep working

`CoopDeviceAssignment` hands each player exactly the device they picked, which
left nothing for the synthetic pad the developer console injects through
(`pad`, `boot`, and so `tools/run_scenario.py`). With `enable_coop = true` the
console silently stopped driving the game: `boot slot 1` reported "the main
menu did not take Down".

Guest user 0 now also gets every synthetic device that is not one of the two
keyboard pads -- the console's pad (`1 << 62`, registered in
`Fable2App::OnPreSetup`) and, in debug builds, the remote-control pad
(`1 << 61`). Matching on "synthetic and not a keyboard pad" rather than on an
id keeps that true if another is added. They report nothing unless a command
is injecting, so they cannot fight the player's own device, and
`InputSystem::GetState` merges them into player 1 the same way the keyboard
and a pad merge in single-player.

### Localization

Every user-visible string the co-op and Player 2 Keyboard panels add goes
through `locales.txt` and `Localization.GetText` (`launcher/Fable2.Launcher/Texts/Localization.cs`),
like the rest of the launcher: 21 new `Launcher_*` keys, assigned in
`RefreshLocalizedText()` so a locale change re-applies them. The XAML keeps
the English text as the designer's placeholder, which is what the existing
panels do.

Three of them carry placeholders rather than being glued together in C#, so a
translation can reorder them: `Launcher_HintCoopDevices` (`{0}`/`{1}` the two
devices, `{2}` the key player 2 joins with), `Launcher_WarningSharedKey` and
`Launcher_WarningSharedKeys`. The shared-keyboard sentence is its own key
(`Launcher_HintCoopSharedKeyboard`) appended to the hint, rather than a
trailing placeholder that would be empty most of the time. "Start" and
"Gamepad N"'s number stay literals: a controller button name is not prose.

Brazilian Portuguese came with it: every `Launcher_*` key now carries a
`pt-br` line (145 of them), each crediting its translator
(`(credit: Matheus Lima)`). Only the product name and the "RECOMP LAUNCHER"
subtitle stay English. The two `pt-br` lines that came from master -- the
`display-names` entry and `Game_QuitMenuItem`, which credits lguscouto -- are
left exactly as they are: they are someone else's work.
`python tools/locale_coverage.py` reports 383 keys, English complete, pt-br
at 146 and both makers named.

#### A credit with brackets of its own used to leak onto the screen

`Game_QuitMenuItem`'s `pt-br` line is `Sair (credit: lguscouto (github),
human)`, and the main menu drew it as **"Sair (credit: lguscouto"**.
`StripMetaSuffix` (`src/menu/game_locales.h`) took `rfind('(')` -- the *last*
opening bracket -- so on a credit that contains brackets it cut at the inner
one, saw "human" in what was left and stripped from there. It now finds the
bracket that matches the closing one by counting depth from the right, which
is the rule the launcher's `MetaSuffixPattern` already followed (it allows one
nested pair), and the native test's fixture carries the nested form so the
shape that shipped is the shape under test.

`tools/locale_coverage.py` had the same gap in its own `SUFFIX_RE`
(`[^)]*` cannot hold a nested pair): it read that whole suffix as part of the
text and reported the line's maker as "unknown". Same fix, same rule.

### Connected-gamepad status in the device dropdowns

`Player1DeviceCombo`/`Player2DeviceCombo`'s "Gamepad 1"-"Gamepad 4" entries
are marked "(connected)" or "(not connected)" from
`ConnectedGamepads.GetConnectedCount()`
(`Windows.Gaming.Input.Gamepad.Gamepads.Count`). It returns `int?`: `null`
means Windows.Gaming.Input could not be reached at all, and the items then keep
a plain "Gamepad N" rather than asserting "not connected" about pads nothing
was able to look for. `ConnectedGamepads.TrySubscribe()` follows
`GamepadAdded`/`GamepadRemoved` (dispatched to the UI thread), so the labels
stay honest while the page is open.

This needed bumping the launcher's `TargetFramework` to
`net8.0-windows10.0.19041.0` (from the unversioned `net8.0-windows`) so the
`Windows.Gaming.Input` WinRT APIs are visible.

An earlier version labelled each slot with the connected controller's actual
name (e.g. "Gamepad 1 — Xbox Wireless Controller") via
`RawGameController.FromGameController(...).DisplayName`. Dropped: that requires
matching `Windows.Gaming.Input`'s per-device enumeration *order* to the game's
own SDL-backed order for `gamepad1`-`gamepad4`, and the two subsystems
enumerate independently — with several different-brand controllers connected
there's no way to guarantee they agree, and a wrong per-slot name would point a
player at the wrong physical controller. A plain count only needs the two to
agree on *how many*, so there is nothing to mislabel by identity. The one thing
it can still get wrong is the total: a non-XInput pad the game's SDL/HIDAPI
backend sees (e.g. a DualSense over native Bluetooth) is invisible to
`Windows.Gaming.Input.Gamepad`. Fixing that fully would mean enumerating with
the game's own SDL3 build — out of scope here.

### A setting changed in the launcher can get silently stuck (`fable_2.toml`)

The ReXGlue SDK persists any cvar whose value differs from its compiled default
into `fable_2.toml` (`rex::cvar::SaveConfig`,
`thirdparty/rexglue-sdk/src/core/cvar.cpp`), and reloads that file (setting the
cvar's *source* to `kConfig`) before `Fable2App::OnPostInitLogging` seeds the
same cvars from `fable2_config.toml` — but that seeding only happens while the
cvar is still at its compiled-default *source*. So once any of the `[input]`
keys the launcher manages is ever set away from its default, it gets pinned into
`fable_2.toml` and permanently outranks `fable2_config.toml` from then on. This
is how an earlier test session reproduced "player 1 is set to keyboard but only
the gamepad works" — `device_assignment` had been pinned to an old value.

Fixed on the launcher side only: `LauncherConfigFile.RemoveKeys()` strips those
keys (`Fable2ConfigFile.SeededCvarKeys`) out of `fable_2.toml` whenever Advanced
Options is saved, so a choice just made there can't be shadowed by a stale
snapshot. Scoped to the keys the launcher exposes; the rest keep their existing
"fable_2.toml wins" behaviour. The backup it writes (`.launcher-backup`) is
created once and then left alone, so it stays a snapshot of the file as the
launcher first found it.

### Diagnosability

`Fable2App::LogCoopState()` logs one line at startup with the resolved state:
the master switch, both players' devices as parsed from the cvar that actually
took effect, whether the gate is on, and whether player 2's map is empty. The
feature has four moving parts spread across a config file the launcher writes
and a cvar file the engine writes, and a bug report is unreadable without it.

### SDK dependency — needs a submodule pin bump

`InputSystem::SetDeviceAssignment` existed in the `rexglue-sdk` source but was
never added to the hand-maintained export list `src/system/rexruntime.def`, so
`rexruntime.dll` didn't export it. The call in `fable_2_app.h` is
unconditional, so **no** checkout links without the fix, co-op enabled or not.

Fixed upstream: himdo/rexglue-sdk#50 is **merged** (`b8ed2b9` on the SDK's
`main`). What remains is bumping this repo's `thirdparty/rexglue-sdk` pin,
which `master` has not done — both `master` and this branch still pin
`22ef700`.

That bump is deliberately **not** part of this branch. The export only exists
on the SDK's `main`, and `22ef700..b8ed2b9` is nine commits: besides the
export it brings the HDR output path (#42), per-shader float constant
overrides (#41), a per-frame time recorder (#39), the Vulkan colour-grade
swap (#37), two SPIR-V/vexptefp fixes (#36, #38), a Steam Deck build fix
(#40) and a lint format (#35) — renderer changes with nothing to do with
co-op. Rolling them into a co-op PR would make it an SDK upgrade in
disguise, so the pin bump belongs in its own change.

Locally this was built against `22ef700` plus the export commit alone, which
is what the verification below covers.

## What changed

| File | Change |
| --- | --- |
| `src/core/fable2_config.h` / `.cpp` | `enable_coop`, `coop_join_in_game_only`, `device_assignment`, `keyboard_gamepad_map_p2` members, defaults and `Load()` reads |
| `config/fable2_config.toml` | Documented the five keys, defaults matching `Values` |
| `src/main.cpp` | `device_assignment` / `keyboard_gamepad_map_p2` cvars, seeded from config at startup |
| `src/core/fable_2_app.h` | `FABLE2_PRIMARY_SLOT_REMAP=0` when `enable_coop` (now `#ifdef _WIN32` + `setenv`, so Linux still builds); installs `CoopDeviceAssignment`; `LogCoopState()` |
| `src/input/coop_gate.h` (new) | `NoteWorldSample()`/`NoteLeftGameplay()`/`GameplayActive()`: the latched "a game is running" gate |
| `src/core/coop_signin.h` (new) | `Player2SignedIn()` and the one-shot sign-in-overlay pulse |
| `src/core/hotfunc/coop/CoopSignIn.cpp` (new) | Four wrapper overrides: player 2's sign-in state, the overlay wait that can now finish, and player 2's gamertag |
| `src/core/hotfunc/entity/Game_QuitToFrontEnd_8233CAC8.cpp` | One host-side line: `coop::NoteLeftGameplay()` |
| `src/input/device_routing.h` | `ParseAssignment()` (entry-by-entry), `CurrentAssignment()` (cached), `KeyboardP1IsRouted()`/`KeyboardP2IsRouted()`/`KeyboardIsShared()`, `DescribeDevice()`, `PromptPlayerIndex()`, `CoopDeviceAssignment` with the player-2 gate and the console pad |
| `src/gui/prompt_texture.h` | `PromptMode` (controller / keycap / dual), `PromptModeForPlayers()`, a payload and live surface per mode |
| `src/gui/prompt_textures.h` | Builds the dual version: `DrawDualKeycap` (inset cap for a crowded label), `DrawDualBadge`, `GlyphCount` |
| `src/gui/keycap_compose.h` | `OpaqueBoundsTiled`, `ShrinkTiledRegionLinear`, `DualBadgeRect`, `FitSquare`; `RenderKeycapInset` takes `dy` and a cap size; fixed the overflow in `CompositeLinearRegion`'s partly transparent blend |
| `src/core/fable2_keycap_swap.h` | `UpdatePromptMode()` (was `UpdateFromActiveDevice`) and `TargetMode()`: the assignment picks the mode in co-op |
| `src/core/difficulty_dialog.h` | `KeyboardActive()` asks `PromptPlayerIndex()` instead of user 0 |
| `tools/texture_export/main.cpp` | Writes a `_dual.png` beside the original and edited ones |
| `src/core/fable2_photo_mode.h` | Samples `world_is_top()` into the gate from the `GameWorldState_Update` override, whenever co-op is on |
| `src/input/keyboard_gamepad.h` | `PollHostHotkeys()` (host keys independent of the assignment); right-stick axes 3/4 and the `RStick*` names; player 2 reads both sticks and shares focus/console state; a single keyboard player takes player 1's full path, mouse included; `WarnOnceIfPlayer2KeyboardIsEmpty()` |
| `launcher/Fable2.Launcher/Fable2ConfigFile.cs` | `CoopJoinInGameOnly`; numpad default for `KeyboardGamepadMap2`; `RStick*` in `ButtonNames`; read/write for all five keys; `SeededCvarKeys` |
| `launcher/Fable2.Launcher/MainWindow.xaml` / `.xaml.cs` | Co-op panel, Player 2 Keyboard panel (shown only when both players are on the keyboard), `KeybindEditor` generalization, device swap, hint and shared-key warning, `&amp;`/label fixes; every string resolved through `Localization.GetText` |
| `locales.txt` | 21 `Launcher_*` keys for the co-op and Player 2 Keyboard panels, plus a `pt-br` line per `Launcher_*` key, each crediting its translator |
| `src/menu/game_locales.h` | `StripMetaSuffix` finds the suffix by its matching bracket, so a credit that contains brackets no longer leaks onto the screen |
| `tools/locale_coverage.py` | `SUFFIX_RE` allows one nested pair, so such a credit is read as a credit and not as text |
| `tests/native/test_game_locales.cpp` | The fixture carries the nested credit that ships |
| `launcher/Fable2.Launcher/LauncherConfigFile.cs` | `RemoveKeys()` (clears stale `fable_2.toml` cvar pins) |
| `launcher/Fable2.Launcher/ConnectedGamepads.cs` | `GetConnectedCount()` returns `int?`; `TrySubscribe()` for add/remove events |
| `launcher/Fable2.Launcher/Fable2.Launcher.csproj` | `TargetFramework` → `net8.0-windows10.0.19041.0` |
| `tests/native/test_coop_routing.cpp` (new) | The parser, the gate (latching, the quit signal, the stale backstop), the sign-in helpers and `CoopDeviceAssignment`, including the front-end gating |
| `tests/native/test_keycap_textures.cpp` | The dual badge's crop, shrink, placement and fit, the blend regression, and `PromptModeForPlayers` |
| `tests/run_native_tests.cmd` | Builds and runs the new native test |
| `tests/config/test_config_template.py` | `keyboard_gamepad_map_p2` added to `STRING_CVARS` (its real default lives in the config, like `keyboard_gamepad_map`'s) |
| `tests/Fable2.Launcher.ConfigTests/Program.cs` | Covers `RemoveKeys()`, the co-op keys' round trip, and that the shipped player 2 default shares no key with player 1's and binds Start |

Named in `fable_2_manifest.toml` for the join-screen work (comments there say
what each does and how it is known):

| Address | Name | Was |
| --- | --- | --- |
| `0x82479F18` | `CoopProfile_HandleInput_82479F18` | (unnamed) |
| `0x8247B510` | `CoopProfile_NeedsSignIn_8247B510` | (unnamed) |
| `0x828867C0` | `Xam_EnsureUserSignedIn_828867C0` | (unnamed) |
| `0x82378CA0` | `System_UiIsUp_82378CA0` | (unnamed) |
| `0x82CBC150` | `Xam_GetSigninState_82CBC150` | `ProcessAndProcessAndProcess479_82CBC150` |
| `0x82CBC148` | `Xam_GetUserName_82CBC148` | (unnamed) |
| `0x82CBC5F8` | `Xam_ShowSigninUI_82CBC5F8` | (unnamed) |
| `0x82184968` | `System_PumpXamNotifications_82184968` | `ProcessAndProcessAndProcess1284_82184968` |
| `0x82184D38` | `System_XamFrameTick_82184D38` | `ProcessAndProcessAndProcess1286_82184D38` |

Globals worked out with them: `0x834968D8` the signed-in-user mask,
`0x834968DC` the signed-in count, `0x834968E0` the signed-in-to-Live mask,
`0x834968E4`/`0x834968E8` the "a system overlay is up" flags, `0x83319528` the
first signed-in user (-1 for none). On the co-op profile screen object, `+300`
is the joining player's guest user index and `+297`/`+298` are its ready
flags; on the game object, `+284` is 2 while a second player is joining
(Inference) and `+256` is set once a quit to the front end has started.

`GameWorldState_Update_821D43D8` and `InputGetPadState_822B2D60`, which this
work also reads and hooks, already carried real names and comments.

## Verification

On this Windows machine (clang 23.1.6, VS 2022 Build Tools 17.14, Windows SDK
10.0.26100, .NET 8 SDK), before and after the change:

| Suite | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, 0 new/renamed | OK, 0 new/renamed |
| `python -m pytest -q` | 538 passed, 1 skipped, 15 xfailed | 538 passed, 1 skipped, 15 xfailed |
| `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` | all passed | all passed (+ the new co-op section) |
| `tests\run_native_tests.cmd` | all passed | all passed (+ `test_coop_routing.cpp`, 64 assertions) |
| `build.cmd -release fable_2` | — | succeeds |

The join-screen fix on top of that (same machine, with the MSVC 14.42 toolset
the existing build directory was made with):

| Suite | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, 0 new/renamed | OK, 8 new/renamed |
| `python tools/check_manifest_collisions.py fable_2_manifest.toml out/.../rexruntime.dll` | — | no collision |
| `python -m pytest -q` | 539 passed, 1 skipped, 15 xfailed | 539 passed, 1 skipped, 15 xfailed |
| `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` | all passed | all passed (+ `coop_player2_profile`) |
| `tests\run_native_tests.cmd` | all passed | all passed, 16 suites (`test_coop_routing.cpp` now 79 assertions in 6 cases) |
| `build.cmd -release fable_2` | — | codegen + every object compile; see below |

The Release build regenerated the eight renamed functions and compiled
everything, including the new override. The final **link** could not overwrite
`out/build/win-amd64-release/fable_2.exe` because the game was running at the
time, so it was verified by linking the same objects to a scratch
`fable_2_linkcheck.exe` instead (exit 0, and the override's log strings are in
the image). Re-running `build.cmd -release fable_2` with the game closed is
what produces the real exe.

### Played through, in the game

The co-op join was then driven end to end in a real session on this machine.
A script cannot press a gamepad button, so the test ran with
`device_assignment = "P1:keyboard,P2:keyboard"` (both players on the one
keyboard, player 2 on the shipped numpad map) and `coop_join_in_game_only =
true`, with synthetic key presses (`keybd_event`, which is what the driver's
`GetAsyncKeyState` polling reads) and a screenshot after each step. The user's
`fable2_config.toml`, `fable_2.toml` and `saves/` were backed up first and
restored afterwards, byte for byte.

| Step | Result |
| --- | --- |
| Boot, front end, load the save (Bower Lake, straight after the castle) | reached the world |
| Player 2 presses Start (NumpadEnter) | the co-op join screen opens |
| Player 2 presses right (Numpad6) twice | the henchman preset changes (Good Female -> Neutral Male): **player 2 can operate the screen** |
| Player 2 picks the profile/save row (Numpad3) | **no freeze**: the save picker opens, the process keeps responding and the log keeps flowing. `XamShowSigninUI` was never called -- the log line the thunk override prints on its first answer for user 1 is there, the one the sign-in thunk prints is not |
| Player 2 accepts (Numpad0) | "pick a save or continue without one?" -> continue -> a storage warning -> player 2's side locks in |
| Player 1 accepts (E) | **the join completes**: the henchman spawns next to the hero |
| Player 2 walks (Numpad8 / Numpad5) | the henchman walks away and back: **player 2 controls their character** |

Two things the run found that are not fixed here, both on the "use my own
profile" side (see "Known issues" in `overview.md`):

- the save picker player 2 reaches from that row lists no usable save ("this
  saved game is corrupted"), and **nothing exits it** -- not player 2's A/B,
  not player 1's A/B, not Start. The session has to be restarted. It is no
  longer a freeze (the game renders and responds), but it is still a trap, and
  the row should simply do nothing for player 2 while the runtime has one
  profile. Doing that means finding which action code the row sends in
  `CoopProfile_HandleInput_82479F18`'s 28-39 jump table and swallowing it when
  `coop::Player2SignedIn()`;
- the storage warning on the way through names player 2's gamertag as garbage,
  because `XamUserGetName` answers `X_E_NO_SUCH_USER` for user 1 and the game
  prints its uninitialised buffer. `Xam_GetUserName_82CBC148` now answers that
  one out of player 1's profile.

## Not tested

- **Two real gamepads.** The in-game run above drove both players from one
  keyboard, because synthetic input cannot press a physical pad. The routing
  for `gamepadN` is covered by the native tests but was not exercised in game
  in this round (earlier rounds of this feature were).
- **A whole co-op session.** The run ends a minute after the join: combat, a
  region change, the pause menu, a quit to the main menu and the gold/XP share
  on the way out were not played through.
- **`Xam_GetUserName_82CBC148`'s effect on the warning dialog.** The override
  was added after the in-game run, from what the run found, and the front end
  stopped accepting synthetic menu navigation afterwards (the menu's remembered
  selection is what the earlier runs rode in on), so the dialog was not seen
  again with a sane gamertag in it. The change itself is one register rewrite
  on the one call that was failing.
- **What else the game asks about player 2.** It may also ask for that user's
  XUID or profile settings, which still answer `X_E_NO_SUCH_USER` for user 1.
  Nothing seen so far waits on those. To check: run with `FABLE2_XAM_TRACE=1`
  (see `thirdparty/rexglue-sdk/src/kernel/xam/xam_diag.h`) and read
  `fable2_xam_trace.log` for the `XamUser*` calls with `user=1`. The same
  thunk-override pattern can answer any of them from player 1's profile
  (`sub_82CBD0D0` is the sign-in-info wrapper).
- **That the latch closes on every route back to the front end.** The opening
  half was watched in game (player 2's Start did nothing in the front end and
  worked in the world). The closing half was not: it closes on
  `Game_QuitToFrontEnd_8233CAC8`, which is the only entry into the front-end
  transition in the generated code, and otherwise after 60 s without a world
  update. If some path misses both, player 2 would stay connected in the main
  menu, which is the old black-menu hazard; `coop_join_in_game_only = false`
  and `enable_coop = false` are the escape hatches and the startup log says
  which state was in effect.
- Photo mode's mouse camera while player 1 is on a gamepad (mouse look is only
  polled for whoever holds the keyboard device).

## Follow-ups

- Bump `thirdparty/rexglue-sdk` to a commit that carries the
  `SetDeviceAssignment` export (himdo/rexglue-sdk#50, merged as `b8ed2b9`) in
  its own change, as its own review of the eight unrelated SDK commits that
  come with it. Until then co-op cannot be built from a clean checkout.
- Replace the `FABLE2_PRIMARY_SLOT_REMAP` environment variable with a proper
  SDK entry point (`rex::input::SetPrimarySlotRemapEnabled(bool)`). An env var
  read through a `static const bool` in another DLL is a fragile way to pass a
  flag inside one process; the SDK is being patched for this feature anyway.
- **SDK: `XamShowSigninUI` should broadcast `XN_SYS_UI(on)` before
  `XN_SYS_UI(off)`** (`thirdparty/rexglue-sdk/src/kernel/xam/xam_user.cpp`),
  the way `xeXamDispatchDialog` already does for every other overlay
  (`xam_ui.cpp`). Any title that waits for the overlay to open before waiting
  for it to close hangs on the current stub — Fable II's co-op join is one, and
  the host-side pulse in `CoopSignIn.cpp` is a workaround for a runtime bug
  that belongs upstream. The pulse can stay afterwards (it is harmless once the
  notification arrives) or be dropped with the SDK bump.
- **SDK: a guest/second-profile stub.** Reporting user 1 as signed in from the
  guest side is the cheapest honest answer available to this repo, but the real
  fix is for the runtime to host a second local (guest) user, with its own
  `XamUserGetSigninState`, name and XUID. That would also let player 2 bring
  their own hero instead of sharing player 1's profile.
