#!/usr/bin/env python3
"""Print per-locale coverage for locales.txt.

Reads the single-file translation format:

  [Launcher_SaveSettings]
    en = Save settings
    de-de = Einstellungen speichern (credit: ..., human)

  [game-locales]
    cs-cz
    de-de

Lines starting with '#' or ';' are comments. Per-translation "credit" and
"human" flags come from a trailing "(...)" suffix; English defaults to the
project. Reports, per locale, which keys are missing (English required), the
game-locales catalogue and its count, and any malformed lines. Exit code is 1
when a key is missing English.

Usage: python tools/locale_coverage.py [path-to-locales.txt]
"""
import re
import sys

KEY_RE = re.compile(r'^(Launcher|Game)_[A-Za-z0-9_]+$')
LOCALE_RE = re.compile(r'^[a-z0-9]+(-[a-z0-9]+)*$')
SECTION_RE = re.compile(r'^\[([^\]]+)\]$')
LINE_RE = re.compile(r'^([a-z0-9-]+)\s*=\s*(.*)$')
# The meta may hold parentheses of its own ("credit: Jane (github), human"),
# so one nested pair is allowed -- the same shape the launcher's
# MetaSuffixPattern uses. Without it a credit like that is read as part of the
# text and its maker comes out "unknown".
SUFFIX_RE = re.compile(r'^(?P<text>.*?)(?:\s*\((?P<meta>(?:[^()]|\([^()]*\))*)\))?\s*$')


def parse_suffix(meta):
    credit = None
    human = None
    for raw_item in meta.split(','):
        item = raw_item.strip()
        sep = item.find(':')
        if sep < 0:
            sep = item.find('=')
        if item.lower().startswith('credit') and sep > 0:
            value = item[sep + 1:].strip()
            if value:
                credit = value
            continue
        if item.lower().startswith('human'):
            value = item[sep + 1:].strip() if sep > 0 else 'true'
            human = True if value.lower() == 'true' else (False if value.lower() == 'false' else None)
            continue
        if item.lower() == 'machine':
            human = False
    return credit, human


def parse(path):
    entries = {}   # key -> {locale: {'text': str, 'credit': str|None, 'human': bool}}
    known = []
    display_names = {}
    section = None
    problem_lines = []
    with open(path, encoding='utf-8') as f:
        for raw in f:
            line = raw.strip()
            if not line or line.startswith('#') or line.startswith(';'):
                continue
            if line.startswith('[') and line.endswith(']'):
                name = line[1:-1].strip()
                if name.lower() == 'game-locales':
                    section = 'game-locales'
                elif name.lower() == 'display-names':
                    section = 'display-names'
                elif KEY_RE.match(name):
                    section = name
                else:
                    section = None
                    problem_lines.append(('unknown section', name))
                continue
            if not section:
                if line:
                    problem_lines.append(('outside a section', line[:120]))
                continue
            if section == 'game-locales':
                code = line.strip().lower()
                if not LOCALE_RE.match(code):
                    problem_lines.append(('bad game locale', code))
                    continue
                if code not in known:
                    known.append(code)
                continue
            if section == 'display-names':
                m = LINE_RE.match(line)
                if not m:
                    problem_lines.append(('bad line', line[:120]))
                    continue
                code = m.group(1).lower()
                name = m.group(2).strip()
                if not LOCALE_RE.match(code) or not name:
                    problem_lines.append(('bad display name', line[:120]))
                    continue
                if code not in display_names:
                    display_names[code] = name
                continue
            m = LINE_RE.match(line)
            if not m:
                problem_lines.append(('bad line', line[:120]))
                continue
            code = m.group(1).lower()
            rest = m.group(2).strip()
            if not LOCALE_RE.match(code):
                problem_lines.append(('bad locale', code))
                continue
            if not rest:
                continue
            suffix = SUFFIX_RE.match(rest)
            text = rest
            credit = None
            human = True
            if suffix and suffix.group('meta') and suffix.group('meta').strip():
                text = suffix.group('text').strip()
                parsed = parse_suffix(suffix.group('meta'))
                if parsed[0] is not None or parsed[1] is not None:
                    credit = parsed[0]
                    human = parsed[1] if parsed[1] is not None else True
                else:
                    text = rest
            if not text:
                continue
            if code == 'en' and credit is None:
                credit = 'Fable 2 Recompiled'
            entries.setdefault(section, {})[code] = {'text': text, 'credit': credit, 'human': human}
    return entries, known, problem_lines, display_names


def main():
    # The console encoding may not cover every locale name (e.g. Čeština);
    # print with replacement rather than fail.
    try:
        sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    except Exception:
        pass
    path = sys.argv[1] if len(sys.argv) > 1 else 'locales.txt'
    entries, known, problem_lines, display_names = parse(path)

    keys = list(entries)
    locales = {'en'}
    for texts in entries.values():
        locales |= set(texts)
    locales = sorted(locales, key=lambda c: (0 if c == 'en' else 1, c))

    print(f'{path}: {len(keys)} keys, {len(locales)} locales: {", ".join(locales)}')
    if known:
        present = [c for c in known if c in locales]
        print(f'game-locales: {len(known)} known — present in file: {", ".join(present) if present else "(none)"}')
    if display_names:
        names = ", ".join(code + "=" + display_names[code] for code in sorted(display_names))
        print(f'display-names: {len(display_names)} — {names}')

    print()
    for code in locales:
        entry_texts = [k for k in keys if code in entries[k]]
        missing = [k for k in keys if code not in entries[k]]
        label = 'complete' if not missing else f'{len(missing)} missing'
        print(f'  {code}: {label} ({len(entry_texts)} translated)')
        if missing and len(missing) <= 60:
            for k in missing:
                print(f'      - {k}')
        elif missing:
            print(f'      ... and {len(missing) - 60} more')

        if code != 'en':
            credits = sorted({entries[k][code]['credit'] or 'unknown' for k in entry_texts if code in entries[k]})
            if credits:
                print(f'      makers: {", ".join(credits)}')
            machine = [k for k in entry_texts if code in entries[k] and entries[k][code]['human'] is False]
            if machine:
                print(f'      machine-translated: {", ".join(machine)}')

    if problem_lines:
        print()
        print('Problem lines (skipped):')
        for reason, text in problem_lines:
            print(f'  - {reason}: {text}')

    missing_en = [k for k in keys if 'en' not in entries[k]]
    if missing_en:
        print()
        print('Keys missing English (required fallback):')
        for k in missing_en:
            print(f'  - {k}')
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
