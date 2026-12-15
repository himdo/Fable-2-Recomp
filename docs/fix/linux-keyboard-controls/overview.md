# Linux keyboard and mouse controls: overview

**Status:** branch fix/linux-keyboard-controls, not merged yet · **Last checked against:** d67618c

## What players saw

On Windows the game plays fine with keyboard and mouse: the keys mapped in
the settings act like a controller, the mouse turns the camera, and the
shortcut keys (F4 console, F5 script runner, F8 difficulty, the photo-mode
keys) work. On Linux none of that did anything — the game ignored the
keyboard and the mouse entirely, and the documentation listed it as a known
limitation.

## What's different now

Keyboard and mouse work on Linux the same way they do on Windows:

- The `keyboard_gamepad_map` (and the player-2 map, and the pub game table
  map) work unchanged — the same key names in the config mean the same keys.
- Mouse look, mouse aim, the pub game cursor and photo-mode camera dragging
  work, including hiding the cursor while looking around.
- The host shortcuts work: F4 (console), F5 (run the external Lua script),
  F8 (difficulty cards), F9 (pause the console), and the photo-mode hotkeys.

One difference to be aware of: on Linux the game cannot see a controller
outside the SDK's own gamepad support, so the "controller priority" option
(ignore the mouse while a controller is being used) has no effect there —
everything else behaves as on Windows.

## What players need to do

Nothing. The same `fable2_config.toml` `[input]` settings apply; if a key map
worked on Windows it works on Linux now.