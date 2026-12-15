# Linux startup message boxes: overview

**Status:** branch fix/linux-keyboard-controls (SDK commit on linux-message-box), not merged · **Last checked against:** d67618c

## What players saw

When something is wrong with the game files or the settings, Fable II shows
a message box at startup: "default.xex is missing" (the game was never
extracted), "the data folder is missing", "the disc version doesn't match",
"the content is incomplete or mixed", or "the config file could not be
parsed". On Windows these appear as a dialog you have to close. On Linux
they were silent: the message only went to the log, and starting the game
from a file manager showed nothing at all.

## What's different now

The startup messages now appear as a real dialog on Linux too, centred on
the screen, and the game waits for you to close it before exiting — the same
behaviour as Windows. The message text is the same localized text Windows
shows (it comes from the game's own language table), and the message is
still written to the log as well.

## What players need to do

Nothing. If a dialog appears at startup, read it and close it — it tells you
what is wrong with the game files or the settings.