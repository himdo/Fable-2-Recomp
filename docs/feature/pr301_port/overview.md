# Porting PR #301 ("N7" performance work): overview

**Status:** in progress, 10 PRs open (4 here, 6 on rexglue-sdk) · **Commits:** see the technical notes · **Last checked against:** 86c7d0b

## What this is

A community member, NSA88, offered a large set of speed-ups for the game in one big change. It
was too big to review in one go, so the project couldn't accept it as it was. NSA88 said anyone
may use the parts that help. This work takes those parts one at a time and makes each one a
small change the project can check and accept on its own. NSA88 is credited on every one.

## What's done so far

These are written and waiting for review. None of them is in a release yet.

- **A hidden timing bug in the menus:** fixed. When the window was resized or a developer
  command was typed, the menus could read a list while it was being changed. Nobody had
  reported a crash from it.
- **Text drawing:** some leftover debugging code that ran for every piece of on-screen text is
  gone.
- **Faster menus (optional):** a new setting lets the menus remember how they are laid out instead
  of working it out again many times a second. The person who wrote it measured a big saving in
  the menus.
- **Safer and faster memory copying (optional):** the game's own memory copying now plays it safe
  in a few unusual cases, and two experimental speed-ups can be turned on.
- **Picture recovery:** with the Vulkan renderer, the picture should keep updating after things
  like minimizing or alt-tabbing out of full screen, instead of sometimes freezing until the
  window is resized.
- **Sound:** five separate fixes aimed at fewer dropouts and less delay. One stops the sound
  system pausing for half a second when it had nothing to do. One stops a failed step from
  muting the game for good. One adds a short fade so a gap doesn't click.

## What players need to do

Nothing yet. The optional settings are off by default. Once these changes are accepted and have
been tested in the game, they will come in a normal update.

## What's left

- **Testing in the game.** Every change above still has to be built and played on Windows (and
  Linux, for the picture and sound fixes) before it can be accepted.
- **More speed-ups to bring over:** character animation, particle effects, graphics card uploads,
  loading from disc, and frame timing. Some of these need a Windows machine to do. Some wait on
  other people's changes that are already in review.
- **Parts that won't be brought over:** a second launcher, a two-controller menu (the game already
  has co-op), and a change to how villagers behave. They don't fit the project, or they change
  your saved games.

## Known issues

None yet. None of these changes has been played in the game.
