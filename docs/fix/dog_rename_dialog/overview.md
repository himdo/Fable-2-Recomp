# Dog rename dialog can't be confirmed: overview

**Status:** no commit yet (research only) · **Commits:** none · **Last checked against:** 57dfcbf (SDK 22ef700)

## What players saw

When you rename your dog, a small window opens with a text box and OK and Cancel buttons. There's no mouse pointer, so you can't click OK.

**How much it hurts:** annoying, with a workaround. You can't finish renaming without knowing the trick.

## What caused it

The recomp hides the mouse pointer and keeps pulling it back to the middle of the window, so the mouse can turn the camera. It lets go of the pointer when you press F4, in photo mode, and when you switch to another window, but it doesn't know when the game opens one of these system windows, such as the naming box. So the pointer stays hidden and stuck.

Two smaller problems were found on the same path:

- While the naming box is open, the keys you type (and the mouse click on OK) are still passed on to the game as controller buttons. It isn't known yet whether the game reacts to them while the box is open.
- The naming box can't be used with a controller at all: its buttons only respond to a mouse or the keyboard.

This affects the Windows version, including when it's played through Proton on Linux. The native Linux version doesn't hide the pointer, so the box should be clickable there, but it still can't be used with a controller.

## What's different now

Nothing yet. A fix has been worked out but not made: the recomp would free the pointer whenever one of these system windows is open, and stop passing your typing on to the game. That needs a one-line change in the SDK the recomp is built on, plus a small change in the recomp. Letting a controller use the box would be a separate change.

## What players need to do

- **Workaround:** press **F4** to show the pointer, click OK, then press F4 again to hide it. This was confirmed in the issue.
- **Also likely to work:** after typing the name, press **Enter**. The code treats Enter like OK, but nobody has tried it in game yet.
- **Controller-only players:** you'll probably need a keyboard (Enter) or a mouse (F4, then click OK) to finish the rename. If you use Steam Input, a button mapped to Enter should also work.
- **You can help by saying:** whether the hero moves or does anything while you type the name, and whether you play the Windows version, the Windows version through Proton, or the native Linux version.
