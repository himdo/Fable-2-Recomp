# Renderer selector

**Status:** merged · **Commits:** 5162170 (#291) · **Last checked against:** c8e993b

## What people saw before

The renderer could only be changed by starting `fable_2.exe` with a command-line
argument (`--gpu_plugin=xenos-vulkan`) or by editing a config file by hand. The
launcher always started the default one, and nothing showed which backend the
game would use.

## What's different now

The launcher's footer has a **Renderer** dropdown next to the Save settings and
Play buttons:

- **Windows:** D3D12 (the default) or Vulkan.
- **Linux:** Vulkan — the only backend the Linux build ships.

The pick is saved with **Save settings** (and **Play**, which saves first) into
the game's `fable_2.toml` as the `gpu_plugin` cvar, which the game reads on
every start. So both the launcher and the game remember the choice, it survives
launcher updates, and no command-line argument is needed.

Nothing else changes: D3D12 stays the default wherever the key is missing.
