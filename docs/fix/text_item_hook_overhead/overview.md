# Wasted work in the UI text hooks: overview

**Status:** merged · **Commits:** 47645a4 (#309) · **Last checked against:** c9b4832

## What players saw

Nothing directly. Every piece of menu and HUD text cost a little more than it had to.

## What caused it

Some leftover debugging code ran for every piece of text the game drew. One part kept a list of
drawn text that nothing ever looked at. Another checked a developer setting from scratch each
time, instead of once when the game starts.

## What's different now

The unused list is gone, and the developer settings are checked once at startup.

## What players need to do

Nothing.
