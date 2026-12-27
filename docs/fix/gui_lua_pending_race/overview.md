# GUI Lua queue read without its lock: overview

**Status:** open PR #308 (branch `fix/gui-lua-pending-race`) · **Commits:** c6335af · **Last checked against:** 86c7d0b

## What players saw

Nothing that anyone has reported. This fixes a hidden timing bug before it can cause trouble.

## What caused it

When the window is resized, or a developer types a menu command into the console, the game puts
a small job in a queue for the menus to pick up. The menus kept glancing at that queue without
waiting their turn. If the two happened at exactly the same moment, the menus could read the
queue while it was changing, which in rare cases can crash the game or lose the job.

## What's different now

The menus now check a simple "there is work" flag that is safe to read at any time. They open the
queue itself only after waiting their turn.

## What players need to do

Nothing.
