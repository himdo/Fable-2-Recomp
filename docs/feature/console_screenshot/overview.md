# Console screenshot: overview

**Status:** merged · **Commits:** 0c0593a (#265) · **Last checked against:** 0c0593a

## What it does

The developer console gets a new command, `shot`, that saves a picture of what the game is showing at that moment. It uses the same capture as photo mode, but works at any time, not just in photo mode. Pictures go into a `shots` folder inside the game's `console` folder unless a file name is given.

Because `shot` is a console command, it can also be part of a scripted test: load a save, do something, take a picture. That lets an AI assistant running on the same computer look at the result of each step, not only read numbers. Tried in the game: Claude Code opened the full-size pictures without trouble.

## What's different now

- `shot` works in the normal (Release) game: on the title screen and in play, with a name of your own (spaces and folders allowed) or a dated one. Each picture takes about half a second.
- **Screenshots now have the shape you see.** With the game filling a wider (or narrower) window than 16:9, its screenshots used to come out squeezed: on an ultrawide 21:9 screen, people and buildings looked about a third too narrow. This affected photo mode's screenshots too. Pictures are now saved at the window's shape, for example 3840x1607 on a 3440x1440 screen, and are smaller files as a result.

## What players need to do

Nothing. Photo mode's screenshots simply come out the right shape on wide or narrow windows. `shot` is only for people using the developer console.
