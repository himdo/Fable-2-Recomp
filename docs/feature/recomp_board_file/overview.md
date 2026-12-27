# `.recomp.json`: overview

**Status:** open (branch `feature/recomp-json`) · **Commits:** — · **Last checked against:** 3cd2ad3

## What it does

[recomp.board](https://recomp.fyi) is a table of recomps, decomps and source ports in progress, so people can see who is working on what before they start a game. One of its rows is this project, and it builds that row by reading what the repository says about itself.

Until now it had to guess. It found the release, the Windows build, ReXGlue and the title ID by reading the README, and it left the project's status blank: nothing in the repository stated it in a way a reader could trust as the project's own word.

The repository now has a small file that says it plainly: `.recomp.json`, at the root. It names the game (Fable II, and its Wikidata entry), the platform the project works from (Xbox 360), that this is a static recompilation on ReXGlue, which disc revisions it accepts (the six GOTY editions), where it runs (Windows, and Linux from source), who maintains it, where to find it, and what it would welcome a hand with. Its status is stated too: **released** — a public build, still maintained.

## What's different now

The board, and any other list that reads the same file, shows what the project says about itself instead of a guess. The row on recomp.fyi fills in the columns it left empty.

The file is meant to follow the project: when the status changes, when a new disc edition is supported, or when the project pauses, editing that one file updates every list that reads it. A test now checks that the disc editions listed there are the ones the game build actually accepts, so the file can't quietly go stale on that point.

## What players need to do

Nothing. The file isn't packaged with the game and the game never reads it — it is for the sites and tools that list projects.
