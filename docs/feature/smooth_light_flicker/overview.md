# Smoother flickering lights overview

**Status:** open PR · **Commits:** — · **Last checked against:** c9b4832

The light around a fireplace or lantern can change rapidly, especially near the edge of the illuminated area. This option lets each light ease toward a new target every two to three seconds. It also halves the variation of the light's brightness and variable radius around their normal values. Flames and sparks keep their original animation.

## Enabling it

In fable2_config.toml, set the following key in the existing [patches] section and restart the game.

```toml
smooth_light_flicker = true
```

Set it to false or remove the key to restore the original effect. The default is false. The option affects all lights using this update path, including any deliberately fast effects. Lights can resume at a different point in their cycle after a pause.
