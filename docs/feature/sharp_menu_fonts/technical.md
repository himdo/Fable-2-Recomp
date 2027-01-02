# Sharp menu fonts: technical notes

**Status:** open PR #373 · **Commits:** a79770c (#373) · **Last checked against:** 7a07bdb

## Goal

Sharp text above 720p, without changing the layout and without shipping the game's or anyone else's font.

## Design

1. `PrepareSharpFonts` (`src/core/fable_2_app.h`, called from `OnConfigureFonts`) reads the smaller of `gpu.resolution_scale_x` and `gpu.resolution_scale_y`. Below 2 nothing happens; above 4 it counts as 4, because the atlases sit in guest memory.
2. `FindTypeface` looks for `MAIAN.TTF` in `assets/fonts` next to the executable, then in the font folders of Windows, or in `~/.local/share/fonts` on Linux.
3. `Prepare` builds `gui_large.bft`, `gui_normal.bft` and `gui_small.bft` of every language on the disc into `<cache>/menu_fonts/x<scale>/data/language/...`, again at every start. A file it doesn't know is skipped, and a `MAIAN.TTF` that is cut short is refused: the game's own fonts stay.
4. `OnLoadXexImage` lays that folder over the game folder, together with the keycap texture bank. The game's files are not touched.

No game code changes: the file states the size of its atlas, and the glyph table holds fractions of it. No game function was hooked or named.

The log says what happened, in lines that start with `[sharp-fonts]`: the folder (`.../x3`) and the font file when the fonts are on, `MAIAN.TTF (Maiandra GD) not found` or `no font could be drawn` when they are not. At 1x there is no line.

### The .bft file

Big-endian. The part before the glyph table is also described in `src/core/photo_mode_font.h`.

| Offset | Content |
|---|---|
| 0 | u32 version (1), u32 line height (32, 27, 24), u32 400, 5 bytes, u32 28 / 23 / 21, u32 glyph count (307) at 21 |
| 25 | glyphs, 22 bytes each: f32 u0 v0 u1 v1, s16 bearing, width, advance |
| then | u16 0, u16 count (8483), one u16 glyph index per character code. 0x80 to 0x9F are Windows-1252 |
| then | 88-byte texture header: data size + 4 at 4, width at 16, height at 20, data size at 84 |
| then | the atlas, BC4, tiled, 16-bit byte-swapped |

### The match with Maiandra GD

- Found by comparing A to Z and 0 to 9 of `gui_large.bft` with the 372 fonts of a Windows system with Office. Each letter is drawn at the height of the game's and laid over it. The score is the ink that differs divided by all the ink of the two, averaged over the 36: 0 is the same letter, 1 is no overlap. Maiandra GD gets 0.11, the next font 0.18.
- The em is 25, 21 and 18 pixels for the three sizes; the baseline is read from the letter H.
- The original letters are hinted to whole pixels. Each new letter keeps the font's own width, centred on the ink of the old one.
- The game draws a glyph one 720p pixel larger than its cell and takes half an atlas pixel more on every side. In a larger atlas that is less, and the letters came out about 10% wider. The glyph table makes up for it. Measured on screen at 4K: the letters start within a pixel of the original ones and are 1 to 3 pixels wider, because their edges are sharp.

### The outline of place names

- **Verified:** two pixel shaders draw outlined text from the eight texels one atlas pixel around, a step they take from `c46.xy`: `94C373AB309F37DB`, seen on place names, and `B6DE6FCA418C4484`, the same with a coloured outline, not seen in the game.
- In a larger atlas that step is a fraction of a 720p pixel, so `OutlineOverrides` multiplies it by the scale of the atlas through the SDK setting `gpu.xenos.pixel_shader_constant_overrides`. A value the player sets there wins.
- Both drivers have the setting, and the outline has been seen on both.

### Photo mode, the difficulty cards and the benchmark

`OnConfigureFonts` reads the redrawn files before the game's own. `src/core/photo_mode_font.h` takes the size of the atlas from the file and keeps its glyph table in 720p pixels, so the layout does not depend on the scale.

## What changed

- `src/gui/sharp_menu_fonts.h` (new): finds the typeface and builds the files.
- `src/core/photo_mode_font.h`: reads atlases of any scale.
- `src/core/fable_2_app.h`: `PrepareSharpFonts` and the overlay.

## Verification

- `tests/native/test_sharp_menu_fonts.cpp` (new): a made-up font file at 2x, 3x and 4x, the photo mode reader on the result, the outline setting, two languages in one game folder, and files cut short or with wrong values. It passes on Windows 11 and Linux.
- One 512 x 256 atlas of the test takes 7 ms to draw at 2x, 11 ms at 3x and 22 ms at 4x (Windows 11, `-O2`). **Inference:** about 0.1 s at start for each language on the disc at 4x.
- In the game (Linux, Vulkan, GOTY Italy, 4K at 3x), next to the same screens with the game's own fonts: place name, photo mode, difficulty cards. With the new fonts only: pause menu, options, items, a book, a shop, a building for sale, a subtitle and the prompts over people.
- In the game on Windows 11 (GOTY Italy, Direct3D 12 and Vulkan, 2x and 4x): loading screen, pause menu and a message box. The text is where it was with the game's own fonts, and sharp. With a broken `MAIAN.TTF` in `assets/fonts` the log says so and the game's own fonts stay. Later, at 2x: options, items, a book, a shop, the prompt over a person and a place name with Direct3D 12, a subtitle and the quest texts with Vulkan. Photo mode and the difficulty cards with Direct3D 12, the benchmark's list with Vulkan.
- The same on Linux (Vulkan, 2x and 4x in a 1080p window), and photo mode too: at 4x, where its letters are reduced, they are as clean as at 2x.

## Not tested

- Discs with several languages.
