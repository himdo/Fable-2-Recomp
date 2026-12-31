# Remote console: overview

**Status:** merged · **Commits:** 633728d (#267) · **Last checked against:** 50778ec

## What it does

Developer builds of the game have a remote-control connection that a script or an AI assistant on the same computer can use to press buttons and take screenshots. It can now also send developer-console commands over that connection, such as loading a save, showing the hero's gold, or checking a value in the game's memory. It gets back everything those commands printed, and whether any of them reported an error.

## What's different now

A tool that already drives the game over this connection can now also set it up and check the results, without anyone typing in the console. Tried in a developer build: over the connection it loaded the first save in under a minute, read the hero's gold and the time of day, and reported each kind of error it was sent as a failure.

Trying it in the game also improved it:

- A command that waits for a screen that never comes no longer leaves the tool waiting until its time runs out; it now gets an answer straight away.
- An earlier request that ran out of time no longer mixes its late replies into the next one.
- Replies that say a command was used wrongly, or that a game call didn't work, now count as errors, the same as in the scenario runner.

## What players need to do

Nothing. The remote-control connection only exists in developer builds; the builds players download don't have it.
