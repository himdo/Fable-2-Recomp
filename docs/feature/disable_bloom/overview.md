# Disable Bloom: overview

**Status:** open PR · **Commits:** — · **Last checked against:** 1940984

## What it does

Bloom is the soft glow the game puts around bright light: the sky, windows, lamps, spells. This option turns it off. It was asked for in issue #295.

## What's different now

There is a new **Disable Bloom** option. It is off by default, so the game looks the same as before unless you turn it on.

## What players need to do

In the launcher, open **Advanced Options → Patches**, tick **Disable Bloom**, save and restart the game.

To edit the file by hand, set this key in the `[patches]` section of `fable2_config.toml` and restart the game:

```toml
disable_bloom = true
```

## Known issues

- While the option is on, the Bloom slider in photo mode has no effect.
- Motion blur, sun beams and depth of field are separate effects and stay as they are. Motion blur has its own option, **Disable Motion Blur**.
