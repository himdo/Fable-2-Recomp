# Option to turn off the UI text shadow: technical notes

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

Claims are labelled **Verified** (checked in this repo), **Reported** (a source says so, not checked here) or **Inference** (reasoned, not tested). Source: issue #245, as summarised on 2 Dec 2026. The issue wasn't re-read from this machine (`gh` wasn't signed in).

## Goal

- **Reported (#245, monostract):** a config option, for example `text_shadow = false`, that turns off the drop shadow under UI text. At high PC resolutions the shadow makes HUD text, quest titles and subtitles look blurry or heavy.
- **Reported:** delta4o will look at it after other bugs.

## Design

### What the reporter already ruled out (Reported; don't repeat it)

- **GUI layouts:** all GameFace screens were unpacked. Their text records hold only an ID, size, position, alignment and one colour. No shadow colour, offset or flag. The "shadow" names in the layout files belong to a page-frame sprite and arrow decorations, not text.
- **GUI Lua:** no script mentions a text shadow.
- **Fonts:** the font headers hold only line height, glyph count and metrics. The glyph atlas is single-channel BC4 coverage, tinted by the text colour, so the shadow can't be baked into the glyphs.
- **The XEX:** no named setting for it.
- **Lead:** the game's shader bank contains a pixel-shader constant `g_FontTextureResolution`. That suggests the font pixel shader samples the atlas at a texel offset and draws the shadow in the same pass.

### Two approaches

1. **Second draw pass (try first, it's cheap).** **Verified (manifest comments):** `UIText_RenderCurrentObject` (0x82C0ACD0) checks the object's visible flag, then calls `UIText_RenderSegment` (0x82C0A8F8) three times, for three text segments at +0, +12 and +24. Each segment's elements are drawn by `UIText_RenderElement` (0x82C0A6A0). **Inference:** one of the three segments may be the shadow. Skip each in turn and look:
   - **Verified:** an `FABLE2_UIR_SKIP`-style switch for this existed in probe commit 1021995 (19 Sep 2026), which isn't on master; port or rewrite it as a temporary override of `UIText_RenderCurrentObject`.
   - If one segment is the shadow, the fix is a mid-asm hook or override that skips it when the option is off.
2. **Shader (the reporter's preference).** Detect the font pixel shader (the one with `g_FontTextureResolution`) in the SDK's shader translation and skip or zero the offset sample when the option is off. Harder: it needs a reliable way to identify that shader (hash or constant name) and a change in the SDK fork.

Either way, check that non-text UI that might share the path or shader is unchanged.

### The setting

A new key, `[patches] text_shadow` (default true, so nothing changes unless a player opts out), added in all four places: `config/fable2_config.toml`, `kTemplate` and `Values`/`Load()` in `src/core/fable2_config.cpp`, `launcher/Fable2.Launcher/Fable2ConfigFile.cs` and the cvar default in `src/main.cpp`. `tests/config/test_config_template.py` checks they match.

### Naming

`UIText_RenderCurrentObject`, `UIText_RenderSegment` and `UIText_RenderElement` have names without the address suffix the naming rules now want. Rename them (`UIText_RenderCurrentObject_82C0ACD0` and so on) in the PR that touches them, with `/name-functions`.

## What changed

Nothing yet.

## Verification

How to test it: screenshots of the HUD, a quest title, subtitles and a menu with the option on and off, at 1080p and 4K. Check nothing else in the UI changes, and that the default looks exactly like master.

## Not tested

- Neither approach was tried. The reporter's findings weren't repeated.
