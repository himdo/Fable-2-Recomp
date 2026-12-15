# Texture Export Tool

Exports a PNG per version (`gui::PromptMode`) of every GUI texture modified by
the keycap prompts (`PlanKeycaps` and `DrawPromptImages` in
`src/gui/prompt_textures.h`), using the default key map.

## What It Does

Reads the game's texture and header banks from `data/art/gui/`, decodes each
modified texture, applies the same keycap replacements the game would use, and
writes side-by-side PNG comparisons to `tools/texture_export/out/`. This is how
a change to the prompt art is checked without launching the game.

Textures exported:

| Texture | Size | What changes |
|---|---|---|
| 45 controller icons | 64×64 / 32×32 | Full keycap replacement |
| `abyx.tex` | 256×256 | A/B/Y/X face buttons (top + second row) |
| `frames_elements.tex` | 512×512 | B keycap at (46,193), A keycap at (13,372) |

Output naming: `<folder>_<leaf>_<version>.png` per texture, where `<version>`
is `original` (the game's own art), `edited` (the keycap) or `dual` (the keycap
with the art as a corner badge, which is what co-op shows when one player is on
the keyboard and the other on a pad). For example `Controller_icon_button_a`,
`24x24_leftbutton` or `frames_frames_elements`, so the 64×64 and 32×32 icon
tiers don't collide.

## Prerequisites

1. **Build the main project first** (the tool links against the prebuilt
   `z-ng.lib` from the zlib-ng CMake dependency):

   ```
   build.cmd -release fable_2
   ```

2. **Game data** must be present at `data/art/gui/gui_textures.bnk` and
   `data/art/gui/gui_texture_headers.bnk` (relative to the repo root).

3. **clang++** on PATH or at `C:\clang+llvm-23.1.2-x86_64-pc-windows-msvc\bin\`.

## Build

```
tools\texture_export\build.cmd
```

Produces `tools\texture_export\texture_export.exe`.

## Run

Both paths the tool reads are relative to the **current directory**, not to the
exe: the banks at `data/art/gui/`, and the font the keycap text is drawn with,
at `assets/fonts/Google Sans/GoogleSans-VariableFont_GRAD,opsz,wght.ttf`. A
staged game root has both, so run it from there:

```
cd out\build\win-amd64-release
..\..\..\tools\texture_export\texture_export.exe
```

Without the banks the tool stops and says so; without the font it carries on
and every keycap comes out blank, which is worth knowing before reading the
output as a regression.

Output goes to `tools/texture_export/out/` under that directory (created
automatically). A bank an earlier run of the game has already rewritten still
works — it keeps the controller version — but the untouched pair is
`gui_textures.bnk.orig` / `gui_texture_headers.bnk.orig` next to it, and
copying those two over the plain names in a scratch folder is the way to be
sure the "original" column really is the game's own art.

## Keyboard Mapping

The tool uses the default keyboard-to-gamepad mapping:

| Game button | Key |
|---|---|
| A | E |
| B | B |
| X | LMB |
| Y | RMB |
| LB | Z |
| RB | Tab |
| LT | Q |
| RT | R |
| Start | Esc |
| Back | M |
| Stick up/down/left/right | W / S / A / D |
| D-pad up/down/left/right | Up / Down / Left / Right |

To change the mapping, edit the `addLabel` calls in `main.cpp`.
