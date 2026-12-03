# Key-id string localization

**Status:** open PR · **Commits:** — · **Last checked against:** 7863041 (master, before this PR)

The recomp uses one `locales.txt` file for its strings: one section per key, English always visible and always the fallback, lines for each locale together, with `#`/`;` comments and a `[game-locales]` section listing the game's known locales (`cs-cz`, `de-de`, `en-uk`, `es-es`, `fr-fr`, `hu-hu`, `it-it`, `ja-jp`, `ko-kr`, `pl-pl`, `ru-ru`, `sk-sk`, `zh-cht`, `es-la`, `pt-br`). `Launcher_...` keys are for the launcher, `Game_...` keys are for the game-side text added by this project (wired in `src/menu/game_locales.h`, read once at startup) -- the menu labels, the window title, the photo mode toasts, the photo mode dialog (pages, items, pose and filter names, prompts, hints) and the startup error dialogs.

## What changed

- **Top bar selector.** Choose a language from the dropdown in the top bar and the launcher's buttons and section titles update immediately. English remains the default and the fallback for any string a locale does not translate.
- **Full panel coverage.** The graphics/keybinds/mouse/patches/performance/photo-mode panels — field labels, descriptions and bold labels, static preset/option/button captions and the dynamically built patch rows (names, descriptions and the unstable tag) — are all rendered through the same lookup, so switching languages re-renders the whole chrome in place, without rebuilding the window or losing checkbox state.
- **Per-string credit and human tracking.** Each translation line carries its own `(credit: Who, human)` suffix — per locale string, not per file. English lines stay plain and default to the project's credit; other locales name their maker. Machine-translated lines are marked `machine` or `human=false`. The launcher deliberately does not surface a credit line — the file is the place where contributors credit and mark translations; `tools/locale_coverage.py` prints which keys each locale is missing, who made them and whether they are machine-translated.
- **Game catalogue.** The `[game-locales]` section records the game's known locales so the file is the single source of truth for both the launcher's renderable strings and the game's locale list.

## What is not covered yet

The English-only patch keys currently translate nothing outside English (a locale without the key falls back to English). The recomp's menus and window title resolve through `src/menu/game_locales.h` (`Game_*` keys, guest language from the locale table, English fallback, raw-id last resort); the title swaps to the live locale on each menu rebuild. The menus do not yet distinguish the launcher's per-launcher locale from the guest's in-game one, and free-form messages (extraction progress, the PT-BR pack flow, update messages) remain in English.
