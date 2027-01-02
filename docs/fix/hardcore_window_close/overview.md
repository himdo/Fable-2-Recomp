# Closing the window on a Hardcore+ hero: overview

**Status:** no commit yet · **Commits:** none · **Last checked against:** 7a07bdb

## What players saw

On Linux, closing the window while playing a Hardcore+ hero saved the game and went back to the main menu, but the window stayed open for about 30 more seconds, unless you closed it a second time after 15.

## What caused it

The game waits for a new save on disk before it closes the window. On Linux it never recognised one as new.

## What's different now

The window closes as soon as the game has saved and is back at the main menu, about five seconds after you ask.

## What players need to do

Nothing.
