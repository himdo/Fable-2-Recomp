# Key-id string localization

**Status:** open PR · **Commits:** — · **Last checked against:** 7863041 (master, before this PR)

## Goal

Give the recomp a single, key-id based way to fetch strings — for the launcher and for the game-side UI text added by this project — where locales live in plain text on the system and a missing key falls back to English. The launcher currently has no way to change its language, so it gains a selector in the top bar.

## Design

- **File.** `locales.txt` at the repo root (copied next to the game exe by `CMakeLists.txt` and next to the launcher exe by `Fable2.Launcher.csproj`). One section per key; lines starting with `#` or `;` and blank lines are ignored. English is always present (it is the fallback); a key missing from English is never rendered (the raw id is shown).
- **Format.** One section per key, one line per locale:

  ```
  [Launcher_SaveSettings]
    en = Save settings
    pt-br = Salvar configurações (credit: Dio Carvalho, human)
  ```

  Each translation line optionally carries its own credit and human flag in a trailing `(...)` suffix with `credit: <Who>` and `human` (default true) or `human=false` / `machine`). English lines usually stay plain — the source text defaults to `Fable 2 Recompiled`, human. Keys use the `<Project>_<IDSTRING>` syntax where Project is `Launcher` or `Game` and IDSTRING is a descriptive token (e.g. `Launcher_SaveSettings`, `Game_QuitMenuItem`). The regex `^(Launcher|Game)_[A-Za-z0-9_]+$` guards the format; malformed ids are returned unchanged so they stand out in the UI.
- **Game catalogue.** A single `[game-locales]` section lists the game's known locales (`cs-cz`, `de-de`, `en-uk`, `es-es`, `fr-fr`, `hu-hu`, `it-it`, `ja-jp`, `ko-kr`, `pl-pl`, `ru-ru`, `sk-sk`, `zh-cht`, `es-la`). It is informational — not a list of renderable strings — and keeps the game's locale catalogue in the same file. The coverage tool prints it, and the `Localization.KnownGameLocales` API exposes it.
- **Credit and human tracking.** Per translation line, not per file. Every locale line carries its own `(credit: Who, human)` suffix; English is the only project-written source text and defaults to `Fable 2 Recompiled`. The per-translation `GetTranslation` API reports the actual credit/human of a resolved string — the file stays the place where contributors credit and mark translations; the launcher does not surface it.
- **Fetching.** `Localization.GetText(id, locale = null)` — the default locale is the current one (`Localization.CurrentLocale`, set by the top-bar selector and persisted to `launcher-locale.txt` beside the exe, gitignored). The second parameter can be skipped. `GetText` falls back from the active locale to `en`, then to the raw id, and formats `{0}` placeholders with an invariant-culture `string.Format`. `Localization.GetTranslation(id, locale, args)` additionally reports the credit, human flag and whether English was needed; `Localization.GetMissing(locale)` lists the keys missing a translation in that locale (for `tools/locale_coverage.py` and the tests); `Localization.AvailableLocales` is the union of locales present in the file (`en` first).
- **Loader.** `launcher/Fable2.Launcher/Texts/Localization.cs`. It auto-detects `locales.txt` (exe folder, then the repo root), re-parses when the file changes, and tolerates malformed lines (they are skipped and counted by the coverage tool).
- **Launcher UI.** The top bar (`MainWindow.xaml`) gains a `LocaleSelector` ComboBox on the right, next to the Merge Locales menu. Selecting a locale applies `Localization.SetLocale` immediately and re-renders: window title, brand subtitle, version line, menu headers, section titles, field labels and descriptions of every graphics/keybinds/mouse/patches/performance/photo-mode panel, the bold labels (Vertical synchronization, Mouse look, Enable photo mode) and the static dropdown options (display mode, camera mode, aim mode), the preset buttons and their descriptions, the overlay buttons and the footer buttons, plus the state/status texts set in code. `MainWindow.xaml.cs` sets `VersionText`, `PresetDescription`, the presets and the panel chrome through the same lookup, so switching languages re-renders the whole chrome without rebuilding the window. There is deliberately no per-locale credit line in the launcher — the `locales.txt` file stays the place where contributors credit and mark translations. Number/value combo items (resolutions, scale factors, anisotropic factors), keycap-related dynamic UI and runtime-set status lines are not translated — they are values, not prose.
- **Coverage.** `tools/locale_coverage.py` reads the same file and prints, per locale, how many keys are missing plus the distinct makers and machine-translated keys, the `[game-locales]` catalogue and its count, and any malformed lines. Run it after adding a locale or a key.
- **Game side (not wired yet).** The same `locales.txt` and the `Game_*` key syntax are the contract for the game side (`src/menu/menu_labels.h` and the menus added by this project). The build stages the file next to `fable_2.exe` so the C++ loader can read it beside the exe; the second `GetText` parameter can be skipped in game by reading the guest language (the locale table in the manifest, or the host config). Out of scope for this PR.

## Verification

`tests/Fable2.Launcher.ConfigTests/LocalizationTests.cs` covers parsing (comments, blanks, unmatched lines, invalid keys, empty values, paren-in-text suffixes), en-first locale discovery, SetLocale validation and persistence, active-locale-over-English, English fallback, raw-id passthrough, `{0}` formatting, per-string credit/human tracking, missing-ness reporting per locale, and the shipped `locales.txt` (every key has English; Graphics and Quit keys in both locales; per-line credit/human; `[game-locales]` contains the 14 catalogue codes). `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` and `python -m pytest -q` pass. Full Launcher UI was not re-tested visually in this PR.

## Coverage limits

Only launcher chrome and a handful of dynamic state texts are translated; combo-box items, `StatusText` free-form messages, the PT-BR pack install flow and the game side stay English. The locale file is checked into the repo (it is text, not game data). `launcher-locale.txt` is a launcher-generated file beside the exe and must not be committed. The credits are per translation; a locale line with no suffix has no explicit credit (English defaults to the project).
