# Enable co-op: technical notes

**Status:** open PR #272 · **Commits:** 0e66663, 7f204a0, d6941be, f2e3c65, 692ace9, cd6f344, bf8abbb, 3aee3d3, 5efa5b7, cfc0a1d, 9046ce4, c68058f · **Last checked against:** 431d23c

## Goal

Let player 1 and player 2 each use an independently chosen device (keyboard &
mouse, or any of up to four gamepads), picked from the launcher, instead of
every controller always driving player 1.

## Design

### Config and launcher

Four new/changed `[input]` keys in `fable2_config.toml` (`src/core/fable2_config.h`/`.cpp`, `config/fable2_config.toml`, `launcher/Fable2.Launcher/Fable2ConfigFile.cs`):

- `enable_coop` (bool, default `false`): master switch. The launcher's
  **Enable co-op** checkbox (`MainWindow.xaml`'s `EnableCoopCheck`) writes
  this; unchecked, the rest of this feature is inert and behaviour is
  unchanged from before.
- `device_assignment` (string, default `"P1:keyboard,P2:gamepad1"`): which
  device each player uses — `keyboard`, or `gamepad1`-`gamepad4` (1-based,
  in controller connection order). Written by the launcher's
  `Player1DeviceCombo`/`Player2DeviceCombo` as `P1:<device>,P2:<device>`
  (`MainWindow.xaml.cs`, `SaveAdvancedClicked`).
- `keyboard_gamepad_map_p2` (string, default `""`): player 2's keyboard map,
  same `Key:Button,...` format as `keyboard_gamepad_map`. Empty disables
  keyboard for player 2.

### Device routing (`src/input/device_routing.h`, new)

The ReXGlue SDK's input system (`rex::input::InputSystem`) assigns physical
and synthetic devices to guest users through a `rex::input::DeviceAssignment`
policy. The SDK ships one, `SlotAssignment`: every synthetic device (keyboard,
NOP) feeds guest user 0, and physical pad ordinal *N* feeds guest user *N*.
That's the right default for single-player (keyboard and the first pad both
drive the one player), but it can't split the keyboard across two players or
let a player use a pad other than the one matching their user index.

`fable2::CoopDeviceAssignment` is a second policy, implementing the same
`DeviceAssignment` interface, that instead routes strictly by the
`device_assignment` cvar: `DevicesForUser(user_index, ...)` looks up that
player's `ParsePlayerDevice()` result and returns either the matching
synthetic keyboard device id or the physical device whose ordinal matches
`gamepadN`'s 0-based index — exactly one device per player, so nothing needs
merging. It's installed in place of `SlotAssignment` only when `enable_coop`
is true (`Fable2App::OnPreSetup`, `fable_2_app.h`):

```cpp
if (fable2::config::Get().enable_coop) {
  system->SetDeviceAssignment(std::make_unique<fable2::CoopDeviceAssignment>());
}
```

### Player 2's keyboard pad (`src/input/keyboard_gamepad.h`)

`KeyboardGamepadDriver` previously enumerated one synthetic device
(`kKeyboardDeviceIdP1`, unchanged id, so single-player behaviour is
byte-for-byte the same). It now also enumerates a second
(`kKeyboardDeviceIdP2`) when co-op is on and `keyboard_gamepad_map_p2` has at
least one binding. `GetDeviceState` dispatches `kKeyboardDeviceIdP2` to a new
`GetP2DeviceState()`: buttons, triggers and the left stick only, polled the
same way as player 1's but without the mouse-look, aim-swap or photo-mode
logic that stays player-1-only (there's one mouse on the desk).

### A setting changed in the launcher can get silently stuck (`fable_2.toml`)

The ReXGlue SDK persists any cvar whose value differs from its compiled
default into `fable_2.toml` (`rex::cvar::SaveConfig`,
`thirdparty/rexglue-sdk/src/core/cvar.cpp`), and reloads that file (setting
the cvar's *source* to `kConfig`) before `Fable2App::OnPostInitLogging` seeds
the same cvars from `fable2_config.toml` — but that seeding only happens
while the cvar is still at its compiled-default *source*. So once any of the
`[input]` keys the launcher manages (`keyboard_gamepad_map`,
`keyboard_gamepad_map_p2`, `device_assignment`, `mouse_look`,
`mouse_look_scale`, `mouse_look_mode`, `mouse_aim_mode`, `mouse_aim_sens` —
`Fable2ConfigFile.SeededCvarKeys`) is ever set away from its default, it gets
pinned into `fable_2.toml` and permanently outranks `fable2_config.toml` /
the launcher from then on, however it's changed later. This is how an
earlier test session reproduced "player 1 is set to keyboard but only the
gamepad works" — `device_assignment` had been pinned to an old value.

Fixed on the launcher side only (no SDK change needed):
`LauncherConfigFile.RemoveKeys()` strips those specific keys out of
`fable_2.toml` whenever Advanced Options is saved
(`MainWindow.xaml.cs`'s `SaveAdvancedClicked`), so a choice just made there
can never be shadowed by a stale snapshot from an earlier run. Scoped to the
keys the launcher actually exposes; the remaining seeded cvars (mouse-look
smoothing/window/diag, direct-mode sensitivity/invert, the aim keys the
launcher doesn't show) keep their existing "fable_2.toml / console wins"
behaviour, since the launcher never offers to set them in the first place.

### Connected-gamepad names in the device dropdowns

`Player1DeviceCombo`/`Player2DeviceCombo`'s "Gamepad 1"-"Gamepad 4" entries
are relabelled with the actual connected controller's name (e.g. "Gamepad 1
— Xbox Wireless Controller"), via `ConnectedGamepads.GetNames()`
(`Windows.Gaming.Input.Gamepad.Gamepads` + `RawGameController.FromGameController(...).DisplayName`).
Refreshed when the Advanced Options page loads and whenever either dropdown
opens.

This needed bumping the launcher's `TargetFramework` to
`net8.0-windows10.0.19041.0` (from the unversioned `net8.0-windows`) so the
`Windows.Gaming.Input` WinRT APIs are visible.

**Known caveat:** `Gamepad.Gamepads`' order isn't guaranteed to match the
ordinal order the game's SDL input backend assigns to "gamepad1"-"gamepad4"
(see `src/input/device_routing.h` in the main project) when several
different-brand controllers are connected at once — the two subsystems
enumerate independently. With one controller, or several identical ones,
they agree in practice. This is a best-effort label for picking the right
device in the dropdown, not something the game itself reads.

### SDK dependency — **not yet mergeable without an SDK-side fix**

`InputSystem::SetDeviceAssignment` exists in the pinned `rexglue-sdk`
submodule's source (`include/rex/input/input_system.h`,
`src/input/input_system.cpp`) but was never added to the hand-maintained
export list `src/system/rexruntime.def`, so `rexruntime.dll` doesn't export
it. Linking `fable_2.exe` against the SDK as currently pinned fails with an
unresolved external symbol for that method.

Verified locally by adding one line to `rexruntime.def`

```
?SetDeviceAssignment@InputSystem@input@rex@@QEAAXV?$unique_ptr@VDeviceAssignment@input@rex@@U?$default_delete@VDeviceAssignment@input@rex@@@std@@@std@@@Z
```

(exact mangled name taken from the linker's undefined-symbol list) and
rebuilding `rexruntime.dll` via `tools/build_runtime_sdk.cmd`: with that one
line, `fable_2.exe` links and runs. This local edit is **not** committed
here — it lives in the `thirdparty/rexglue-sdk` git submodule
(`himdo/rexglue-sdk`), a separate repository this PR can't change. Opened as
its own PR there: himdo/rexglue-sdk#50. This repo's `rexglue-sdk` submodule
pin needs bumping to a commit that includes it before `enable_coop` can
actually be turned on
in a build made from a fresh checkout.

## What changed

| File | Change |
| --- | --- |
| `src/core/fable2_config.h` / `.cpp` | `enable_coop`, `device_assignment`, `keyboard_gamepad_map_p2` members, defaults and `Load()` reads |
| `config/fable2_config.toml` | Documented the three keys, defaults matching `Values` |
| `src/main.cpp` | `device_assignment` / `keyboard_gamepad_map_p2` cvars, seeded from config at startup |
| `src/core/fable_2_app.h` | `FABLE2_PRIMARY_SLOT_REMAP=0` when `enable_coop`; installs `CoopDeviceAssignment` on the input system when `enable_coop` |
| `src/input/device_routing.h` (new) | `PlayerDevice`/`ParsePlayerDevice()`, `kKeyboardDeviceIdP1`/`P2`, `CoopDeviceAssignment` |
| `src/input/keyboard_gamepad.h` | Second synthetic device for player 2; `GetP2DeviceState()`; capability/vibration checks cover both ids |
| `launcher/Fable2.Launcher/Fable2ConfigFile.cs` | `EnableCoop`, `DeviceAssignment` properties; read/write for all three `[input]` keys; `SeededCvarKeys` |
| `launcher/Fable2.Launcher/MainWindow.xaml` / `.xaml.cs` | **Enable co-op** checkbox, Player 1/2 device dropdowns, load/save wiring, gamepad-name refresh |
| `launcher/Fable2.Launcher/LauncherConfigFile.cs` | `RemoveKeys()` (clears stale `fable_2.toml` cvar pins) |
| `launcher/Fable2.Launcher/ConnectedGamepads.cs` (new) | `GetNames()` via `Windows.Gaming.Input` |
| `launcher/Fable2.Launcher/Fable2.Launcher.csproj` | `TargetFramework` → `net8.0-windows10.0.19041.0` (for `Windows.Gaming.Input`) |
| `tests/config/test_config_template.py` | Extracts `KeyboardGamepadMap2`'s default from its own constant (the test only handled `KeyboardGamepadMap`'s before) |
| `tests/Fable2.Launcher.ConfigTests/Program.cs` | Covers `LauncherConfigFile.RemoveKeys()` |

No game functions were named or renamed; this is entirely host-side.

## Verification

Baseline and after-change runs of every suite listed in `tests/README.md` on
this Windows machine (clang 23.1.6, VS 2022 Build Tools, .NET 8 SDK):

| Suite | Before | After |
| --- | --- | --- |
| `python tools/generate_game_versions.py --check` | up to date | up to date |
| `python tools/check_manifest_names.py --base origin/master` | OK, 0 new/renamed | OK, 0 new/renamed |
| `python -m pytest -q` | 531 passed, 1 skipped, 15 xfailed (7 pre-existing config-template failures from earlier commits on this branch) | 538 passed, 1 skipped, 15 xfailed — all failures fixed, no new ones |
| `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` | all passed | all passed |
| `tests\run_native_tests.cmd` | all passed | all passed (`test_keyboard_gamepad_map.cpp` covers the unchanged `ParseMap`/`ParseKey`/`FillGuestTarget` helpers `device_routing.h` now also uses) |

Also, with the local SDK export fix described above: a Release build
(`build.cmd -release fable_2`, `build.cmd launcher`, `build.cmd package`)
succeeds end to end and the game starts.

## Not tested

- Actual two-controller (or keyboard + controller) co-op gameplay in a
  running game session — needs the SDK-side export fix merged and the
  submodule pin bumped first (see above); not possible from this checkout
  alone.
- The black-menu bug's behaviour with `enable_coop` + the new device
  assignment together (only the pre-existing `enable_coop`-only path was
  previously noted as carrying this risk).
- Assigning a gamepad ordinal that isn't currently connected, or the same
  gamepad to both players.

## Follow-ups

- Get himdo/rexglue-sdk#50 (the `SetDeviceAssignment` export) merged, then
  bump this repo's submodule pin to a commit that includes it.
- Consider a small UI guard for picking the same device for both players.
