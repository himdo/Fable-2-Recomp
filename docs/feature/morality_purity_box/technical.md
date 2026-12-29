# F5 Morality / Purity box: technical notes

**Status:** merged · **Commits:** 71ed504 (#341) · **Last checked against:** a3e822d

## Goal

Keep the last choice selected when the box opens again, so that one more A doesn't change it.

## Design

`GUI.DisplayMenuBox` takes only the title and the labels, and always highlights the first one. (Verified) So the choice has to be the first label: `run` in `src/lua/modifyMoralityPurity.lua` rotates `ITEMS` until it is. The other presets keep their cyclic order. Opening the box from the F5 menu starts again with "Max Evil Morality" on top.

## What changed

`src/lua/modifyMoralityPurity.lua`. No game function was hooked or named.

## Verification

- `python -m pytest`: 855 passed, 3 skipped, 14 xfailed, before and after. The tests don't cover this script's menu.
- The script in Lua 5.1, with a stand-in for the box that always opens on its first entry: in all 625 sequences of four choices, the value set is the one of the label chosen, and the next box starts with it.
- In the game (Windows 11, Direct3D 12), from the F5 menu: "Max Good Morality" and one more A, then "Max Good Purity", one more A and "Neutral". Every value matches the choice, with `high_tick_rate` and `higher_hf_tick_rate` on too. With the old script, one more A replaces the choice.

## Not tested

A real pad: the buttons were pressed by the console's `pad` command.
