# `.recomp.json`: technical notes

**Status:** open (branch `feature/recomp-json`) · **Commits:** — · **Last checked against:** 3cd2ad3

Labels: **Verified** means read in the repo or measured with the tool. **Inference** means reasoned, not tested.

## Goal

[Issue #82](https://github.com/himdo/Fable-2-Recomp/issues/82): recomp.board (<https://recomp.fyi>) keeps a table of recomps, decomps and source ports, and one row is this repository. It reads what the repository says about itself, and for this project it found the release, the Windows build, ReXGlue and the title ID by scraping the README — but showed the status as **unknown**, because nothing in the repository stated it in a form a reader could take as the project's own word.

The proposed fix is a small open file, `.recomp.json`, at the root of the repository: the spec (<https://recomp.fyi/spec>) and JSON Schema (<https://recomp.fyi/schema/v1.json>), both CC BY 4.0, credit recomp.board. The board reads it daily; any other list or tool can read the same file. The spec's rule that shapes this change: **a stale file is worse than none**, because it speaks with the project's authority.

## Design

One new file at the root, `.recomp.json`, plus `tests/test_recomp_json.py` so the fields the repository also states elsewhere cannot drift away from it. Nothing else in the build changes: the file is read from the repository, not packaged (`tools/package_release.py` is untouched) and the game never reads it.

### The file

```json
{
  "$schema": "https://recomp.fyi/schema/v1.json",
  "game": "Fable II",
  "wikidata": "Q984024",
  "system": "Xbox 360",
  "type": "recomp",
  "original": [ ... ],
  "project": "Fable 2 Recompiled",
  "status": "released",
  "targets": ["Windows", "Linux"],
  "toolchain": "ReXGlue",
  "approach": "...",
  "maintainers": [{ "name": "himdo", "link": "https://github.com/himdo" }],
  "links": [{ "label": "Discord", "url": "https://discord.gg/8TQUZpPNeR" }],
  "launchers": [{ "path": "fable2_build.json", "in": "release" }],
  "help": [ ... ],
  "notes": "..."
}
```

Every field is optional to a reader; the ones set here and where each value came from:

| Field | Value | Where it came from |
| --- | --- | --- |
| `game` | `Fable II` | The title as it shipped. Wikidata's label for Q984024 is "Fable II" (also known as "Fable 2"), so the file uses the shipped spelling even though the repository is named `Fable-2-Recomp` (Verified) |
| `wikidata` | `Q984024` | The Wikidata item for the 2008 game (Verified: <https://www.wikidata.org/wiki/Q984024>) |
| `system` | `Xbox 360` | The platform of the original binary, per the spec. Spelling from the spec's own name list |
| `type` | `recomp` | Static recompilation of the guest binary (`README.md`: "`rexglue codegen`" turns the guest PowerPC code into C++ at build time) |
| `original` | Six GOTY revisions | One line per profile with `"compatible": true` in `constants/game_versions.json`: `goty-us-eu`, `goty-german`, `goty-french`, `goty-italy`, `goty-russia`, `goty-spain`. The same six `fable2_build.json` ships as `profiles` |
| `project` | `Fable 2 Recompiled` | The name both the game and the launcher use (`README.md`, "Windows launcher") |
| `status` | `released` | The spec's meaning: a public build, still maintained. Tag `1.6.1` released 2026-11-15, commits on master after it (Verified with `git tag` / `git log`) |
| `targets` | `["Windows", "Linux"]` | "Where the project's build runs". Windows is the packaged build; Linux builds and plays from source (`build.sh`, `Linux.md`: intro, new game, opening chapters, combat and saving tested on Nobara 44 and Linux Mint 22.3). The Linux gap is said in `notes` and `help`, not hidden |
| `toolchain` | `ReXGlue` | The SDK fork the build uses (`thirdparty/rexglue-sdk`), which is also the board's toolchain page for this row |
| `approach` | one line | `README.md`'s own description of the pipeline |
| `maintainers` | `himdo` | The repository owner, so the board's Maintainer column stops being empty |
| `links` | Discord | The project's Discord, from `README.md`. The spec rules out a game file or a download page here |
| `launchers` | `fable2_build.json` in the release | The one machine-readable setup file the package ships: the supported disc profiles and the version and checksums the launcher's in-place upgrade checks (`tools/package_release.py`, `stamped_build_info`) |
| `help` | Five phrases | The README's unchecked feature list and `locales.txt` coverage: function naming (5,226 of the 60,462 guest functions have a name in `fable_2_manifest.toml`; `FUNCTION_NAMES.md`'s "520" is the older first pass), higher resolution, Vulkan parity, a Linux release package, translations |
| `notes` | two sentences | What works today and what is next, kept in step with the README |

### Choices worth recording

- **`serial` only on the USA/Europe line.** The spec wants the product code on the disc, or the platform's title ID when a release has none. The repository names that release by its title ID (`4D5307F1`, in the save paths, the patch names and the docs), so that line carries it. The other five lines have no product code recorded anywhere in the repository — `constants/game_versions.json` stores a per-region *media ID* (`1D1F480C`, `1358B1A4`, ...), which is not a serial — so they say region and revision only rather than repeat a number that belongs to one disc (Verified).
- **`sha1` is the SHA-1 of `default.xex`, not of the disc image.** The spec asks for the hash "of the file the project expects, so users can check their own copy", and the file the build actually checks is `default.xex`: the launcher compares its SHA-256 against `constants/game_versions.json` before extracting anything. That SHA-1 (`eab36e9f...`) was computed from the `default.xex` in the checkout, whose SHA-256 is the `goty-us-eu` hash in `constants/game_versions.json`. The SHA-256 of the player's *ISO* stays in the README, where it has always been; the schema has no field for it (Inference: the board may show either hash in its "Game file hash" column, and whichever it shows is a check on a real file the player has).
- **`started`, `mirrors`, `moved`, `previously`, `tags` and `x-…` are left out.** `started` is only for a repository younger than the project, and the repository's own creation date is right here. There are no mirrors, and nothing has moved.
- **No `x-` extensions.** The spec allows them; nothing needs one yet.

### The test

`tests/test_recomp_json.py` (pytest, no game files, no GPU). It checks:

- the schema's hand-breakable rules — unknown field names (the schema allows none but `x-…`), the `status` and `type` enums, the `wikidata`/`sha1`/date patterns, `https://`-only links, the launcher entry shape;
- that `status` is set and is not `unknown`, which is the whole point of the file;
- **`original` against `constants/game_versions.json`**: every `compatible: true` profile has a line, and no line for a rejected one. The link between the two files is the `PROFILE_REGIONS` map in the test, and a profile id missing from that map fails its own test, so a newly supported region cannot slip through;
- the SHA-1 in the file against the `default.xex` in the checkout, skipping when the player's game files are absent or when that `default.xex` is a different region's;
- the file is tracked by git and carries no byte-order mark.

It does not fetch `schema/v1.json`: the checks are the subset a hand edit can break, and CI stays offline. The file was validated against the live schema with `jsonschema` once, when it was written (Verified: no errors).

### Keeping it fresh

The spec's one rule for maintenance: edit the file when the project changes, because a stale file is worse than none. The things that must be updated here:

| Change | Edit |
| --- | --- |
| A new status (a pause, a 1.0, a finished decomp) | `status` |
| A disc profile becomes supported or is dropped | `original` (and `PROFILE_REGIONS` in the test) |
| A release package for another platform | `targets` |
| A maintainer joins or leaves | `maintainers` |
| An ask stops being an ask | `help` |

`tests/test_recomp_json.py` catches the last two columns of drift for `original` only; the rest is a review question. `CLAUDE.md` points at the file so a contributor meets it before opening a PR that changes what the project is or where it runs.

## What was verified, and what wasn't

- **Verified:** the file parses and validates against the live `schema/v1.json`; the six profiles and their names; the SHA-1 and SHA-256 of the checkout's `default.xex`; the `1.6.1` tag and its release date; the Wikidata item; the whole Python suite before and after (705 passed, 1 skipped, 15 xfailed at 3cd2ad3 → 728 passed, 1 skipped, 15 xfailed with the new tests).
- **Not verified:** how recomp.board renders the row. It reads the file daily, so the change is only visible on the board after its next read; the status, the `targets` list and the `launchers` entry are the three a reader may disagree with.
- **Not tested:** the launcher, the game and the build are untouched, so no scenario was added.
