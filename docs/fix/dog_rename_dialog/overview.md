# Dog rename dialog can't be confirmed: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf

## What players saw

When you rename your dog, a small window opens with a text box and OK and Cancel buttons. There's no mouse pointer, so you can't click OK.

**How much it hurts:** annoying, with a workaround. You can't finish renaming without knowing the trick.

## What caused it

The recomp hides the mouse pointer and holds it in the middle of the window so the mouse can turn the camera. It lets go of the pointer for its own settings menu (F4), but not for this naming window.

## What's different now

Nothing yet. It was reopened so it gets a proper fix: the pointer should appear by itself whenever such a window is open.

## What players need to do

- **Workaround:** after typing the name, press **Enter**. Or press **F4** to show the pointer, click OK, then press F4 again to hide it.
- **Controller-only players:** it isn't known yet whether a controller can confirm the window. Please report it if you get stuck.
