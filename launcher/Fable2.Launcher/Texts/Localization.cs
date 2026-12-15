using System.IO;
using System.Text;
using System.Text.RegularExpressions;

namespace Fable2Launcher;

/// <summary>
/// Key-id based strings for the launcher and the game added through it.
/// Strings live in a single plain-text file <c>locales.txt</c> at the repo root
/// (copied next to the launcher exe by the build). One section per key:
/// <code>
/// [Launcher_SaveSettings]
///   en = Save settings
///   de-de = Einstellungen speichern (credit: ..., human)
/// </code>
/// Lines starting with "#" or ";" are comments. A key missing from the active
/// locale falls back to English, then to the raw id. Each translation carries its
/// own credit and human flag in a trailing "(...)" suffix:
/// <code>
/// [Launcher_SaveSettings]
///   en = Save settings
///   de-de = Einstellungen speichern (credit: ..., human)
/// </code>
/// Suffix keys: "credit" (who did the translation) and "human" (default true;
/// set false for machine-translated). English lines usually stay plain. The
/// game's known locales live in a single "[game-locales]" section.
/// Keys use the "&lt;Project&gt;_&lt;IDSTRING&gt;" syntax where Project is Launcher
/// or Game (e.g. Launcher_SaveSettings, Game_QuitMenuItem).
/// </summary>
internal static class Localization
{
    internal const string DefaultLocale = "en";

    private static readonly Regex KeyPattern = new(@"^(Launcher|Game)_[A-Za-z0-9_]+$", RegexOptions.Compiled);
    private static readonly Regex LocalePattern = new(@"^[a-z0-9]+(-[a-z0-9]+)*$", RegexOptions.Compiled);
    // The suffix meta may contain nested parentheses (e.g. "credit: Jane (github)"):
    // plain text with no suffix (e.g. "Foo Bar (Baz)") is still left alone.
    private static readonly Regex MetaSuffixPattern = new(@"^(?<text>.*?)(?:\s*\((?<meta>(?:[^()]|\([^()]*\))*)\))?\s*$", RegexOptions.Compiled);

    // Test seam: when set, the service reads this file instead of auto-detecting.
    private static string? _localeFile;

    private static List<string>? _available;
    private static string? _current;
    private static ParsedFile? _parsed;

    /// <summary>One parsed translation: display text plus optional credit and human flag.</summary>
    public sealed class Translation
    {
        public string Text = "";
        public string? Credit = null;
        public bool Human = true;
    }

    /// <summary>One parsed entry: a key and its per-locale texts. English is always present.</summary>
    public sealed class Entry
    {
        public string Id = "";
        public Dictionary<string, Translation> ByLocale = new(StringComparer.OrdinalIgnoreCase);
    }

    /// <summary>Locale codes that have at least one Launcher_* key translated in
    /// a non-English locale. "en" is always present and first. A locale that only
    /// carries Game_* lines has no effect on the launcher's own text, so it is
    /// not offered.</summary>
    public static IReadOnlyList<string> AvailableLocales
    {
        get
        {
            _available ??= LoadAvailable();
            return _available;
        }
    }

    /// <summary>Locale codes the file lists under [game-locales] — the game's known locales.</summary>
    public static IReadOnlyList<string> KnownGameLocales
    {
        get
        {
            var parsed = Parse();
            return parsed.KnownGameLocales;
        }
    }

    /// <summary>The active locale: whatever SetLocale set, persisted from the exe
    /// folder or English by default.</summary>
    public static string CurrentLocale
    {
        get
        {
            if (_current is not null) return _current;
            string? persisted = ReadPersistedLocale();
            _current = persisted is not null && AvailableLocales.Contains(persisted, StringComparer.OrdinalIgnoreCase)
                ? persisted.ToLowerInvariant()
                : DefaultLocale;
            return _current;
        }
    }

    /// <summary>Sets the active locale and persists it next to the exe. Returns false
    /// (without changing it) when the locale is not available.</summary>
    public static bool SetLocale(string? locale)
    {
        locale = locale?.ToLowerInvariant().Trim();
        if (string.IsNullOrEmpty(locale) || !AvailableLocales.Any(code => string.Equals(code, locale, StringComparison.OrdinalIgnoreCase)))
            return false;
        _current = locale;
        try
        {
            File.WriteAllText(Path.Combine(AppContext.BaseDirectory, "launcher-locale.txt"), locale,
                new UTF8Encoding(encoderShouldEmitUTF8Identifier: false));
        }
        catch
        {
            // Best effort: a read-only folder must not break the launcher.
        }
        return true;
    }

    /// <summary>The display name of a locale, read from the file's [display-names]
    /// section (e.g. "Deutsch (Deutschland)"). Falls back to the raw code when the
    /// file has no name for it.</summary>
    public static string GetDisplayName(string locale)
    {
        string code = locale.ToLowerInvariant().Trim();
        var parsed = Parse();
        if (parsed.DisplayNames.TryGetValue(code, out string? name) && !string.IsNullOrWhiteSpace(name))
            return name;
        return locale;
    }

    /// <summary>Looks up a key in the active locale (English fallback, then the raw id).</summary>
    public static string GetText(string id, params object[] args) => GetText(id, CurrentLocale, args);

    /// <summary>Looks up a key in the given locale (English fallback, then the raw id).
    /// An empty locale parameter falls back to the current locale. Strings with
    /// "{0}"-style placeholders are formatted with args.</summary>
    public static string GetText(string id, string? locale, params object[] args)
        => GetTranslation(id, locale, args).Text;

    /// <summary>Looks up a key in the given locale and returns text plus credit and
    /// human flag for the translation actually used (falls back to English, and
    /// reports FromEnglish = true when English was needed).</summary>
    public static TranslationView GetTranslation(string id, string? locale, object[]? args)
    {
        if (!KeyPattern.IsMatch(id)) return new TranslationView(id, id, null, true, false);
        var parsed = Parse();
        string code = string.IsNullOrWhiteSpace(locale) ? CurrentLocale : locale.ToLowerInvariant().Trim();
        string? text = null;
        Translation? translation = null;
        bool fromEnglish = false;
        if (parsed.Entries.TryGetValue(id, out Entry? entry))
        {
            if (entry.ByLocale.TryGetValue(code, out Translation? used) && !string.IsNullOrWhiteSpace(used.Text))
                translation = used;
            else if (entry.ByLocale.TryGetValue(DefaultLocale, out Translation? fallback) && !string.IsNullOrWhiteSpace(fallback.Text))
            {
                translation = fallback;
                fromEnglish = !string.Equals(code, DefaultLocale, StringComparison.OrdinalIgnoreCase);
            }
            if (translation is not null) text = Format(translation.Text, args ?? Array.Empty<object>());
        }
        if (text is null) return new TranslationView(id, id, null, false, false);
        return new TranslationView(id, text, translation?.Credit, translation?.Human ?? true, fromEnglish);
    }

    /// <summary>The keys missing a translation in the given locale (everything that
    /// would fall back to English, or have no English at all).</summary>
    public static IReadOnlyList<string> GetMissing(string locale)
    {
        var parsed = Parse();
        string code = locale.ToLowerInvariant().Trim();
        var missing = new List<string>();
        foreach (Entry entry in parsed.Entries.Values)
        {
            if (entry.ByLocale.TryGetValue(code, out Translation? used) && !string.IsNullOrWhiteSpace(used.Text)) continue;
            missing.Add(entry.Id);
        }
        return missing;
    }

    /// <summary>All keys present in the file, in file order.</summary>
    public static IReadOnlyList<string> GetKeys()
    {
        var parsed = Parse();
        return parsed.Entries.Keys.ToList();
    }

    /// <summary>Parses the file if it changed or was never read.</summary>
    private static ParsedFile Parse()
    {
        string file = ResolveLocaleFile();
        if (_parsed is not null && _parsed.File == file && _parsed.Mtime == File.GetLastWriteTimeUtc(file))
            return _parsed;
        var parsed = new ParsedFile { File = file, Mtime = File.Exists(file) ? new FileInfo(file).LastWriteTimeUtc : DateTime.MinValue };
        if (File.Exists(file))
        {
            foreach (string raw in File.ReadAllLines(file, Encoding.UTF8))
            {
                ParseLine(raw, parsed);
            }
        }
        _parsed = parsed;
        return parsed;
    }

    internal static void UseLocaleFileForTest(string? file)
    {
        _localeFile = file;
        ResetCacheForTest();
    }

    internal static void ResetCacheForTest()
    {
        _available = null;
        _current = null;
        _parsed = null;
    }

    // ---- parsing ----

    private sealed class ParsedFile
    {
        public string File = "";
        public DateTime Mtime;
        public string Section = "";
        public Dictionary<string, Entry> Entries = new(StringComparer.OrdinalIgnoreCase);
        public List<string> KnownGameLocales = new();
        public Dictionary<string, string> DisplayNames = new(StringComparer.OrdinalIgnoreCase);
    }

    private static List<string> LoadAvailable()
    {
        var parsed = Parse();
        var codes = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { DefaultLocale };
        foreach (Entry entry in parsed.Entries.Values)
        {
            if (!entry.Id.StartsWith("Launcher_", StringComparison.OrdinalIgnoreCase)) continue;
            foreach (KeyValuePair<string, Translation> pair in entry.ByLocale)
            {
                if (!LocalePattern.IsMatch(pair.Key)) continue;
                if (string.Equals(pair.Key, DefaultLocale, StringComparison.OrdinalIgnoreCase)) continue;
                if (string.IsNullOrWhiteSpace(pair.Value.Text)) continue;
                codes.Add(pair.Key.ToLowerInvariant());
            }
        }
        var codesList = new List<string> { DefaultLocale };
        foreach (string code in codes.Where(c => !string.Equals(c, DefaultLocale, StringComparison.OrdinalIgnoreCase)).OrderBy(c => c, StringComparer.OrdinalIgnoreCase))
            codesList.Add(code);
        return codesList;
    }

    private static void ParseLine(string raw, ParsedFile parsed)
    {
        string line = raw.Trim();
        if (line.Length == 0 || line.StartsWith('#') || line.StartsWith(';')) return;
        // Section header.
        if (line.StartsWith('[') && line.EndsWith(']'))
        {
            string name = line[1..^1].Trim();
            if (name.Equals("game-locales", StringComparison.OrdinalIgnoreCase)) parsed.Section = "game-locales";
            else if (name.Equals("display-names", StringComparison.OrdinalIgnoreCase)) parsed.Section = "display-names";
            else if (KeyPattern.IsMatch(name)) parsed.Section = name;
            else parsed.Section = "";
            return;
        }
        if (string.IsNullOrEmpty(parsed.Section)) return;
        if (parsed.Section == "game-locales")
        {
            string code = line.Trim().ToLowerInvariant();
            if (LocalePattern.IsMatch(code) && !parsed.KnownGameLocales.Contains(code, StringComparer.OrdinalIgnoreCase))
                parsed.KnownGameLocales.Add(code);
            return;
        }
        if (parsed.Section == "display-names")
        {
            int namesEquals = line.IndexOf('=');
            if (namesEquals <= 0) return;
            string code = line[..namesEquals].Trim().ToLowerInvariant();
            string name = line[(namesEquals + 1)..].Trim();
            if (LocalePattern.IsMatch(code) && !string.IsNullOrWhiteSpace(name))
                parsed.DisplayNames[code] = name;
            return;
        }
        // A key section: "<locale> = <text> [(credit: Who, human)]".
        int equals = line.IndexOf('=');
        if (equals <= 0) return;
        string code_ = line[..equals].Trim().ToLowerInvariant();
        string rest = line[(equals + 1)..].Trim();
        if (!LocalePattern.IsMatch(code_) || string.IsNullOrWhiteSpace(rest)) return;
        Translation translation = new() { Text = rest, Human = true };
        var suffix = MetaSuffixPattern.Match(rest);
        if (suffix.Success && suffix.Groups["meta"].Success)
        {
            (string? credit, bool? human)? parsed_suffix = ParseSuffix(suffix.Groups["meta"].Value);
            if (parsed_suffix is not null && !string.IsNullOrWhiteSpace(suffix.Groups["text"].Value.Trim()))
            {
                translation = new Translation
                {
                    Text = suffix.Groups["text"].Value.Trim(),
                    Human = parsed_suffix.Value.human ?? true,
                    Credit = parsed_suffix.Value.credit
                };
            }
        }
        // English lines default to the project's credit.
        if (string.Equals(code_, DefaultLocale, StringComparison.OrdinalIgnoreCase) && translation.Credit is null)
            translation.Credit = "Fable 2 Recompiled";
        if (!parsed.Entries.TryGetValue(parsed.Section, out Entry? entry))
        {
            entry = new Entry { Id = parsed.Section };
            parsed.Entries[entry.Id] = entry;
        }
        entry.ByLocale[code_] = translation;
    }

    /// <summary>Parses a trailing "(credit: Who, human)" suffix. Returns null when
    /// the suffix holds no usable credit or human key.</summary>
    private static (string? credit, bool? human)? ParseSuffix(string meta)
    {
        string? credit = null;
        bool? human = null;
        foreach (string rawItem in meta.Split(',', StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries))
        {
            string item = rawItem.Trim();
            int sep = item.IndexOf(':');
            if (sep < 0) sep = item.IndexOf('=');
            if (item.StartsWith("credit", StringComparison.OrdinalIgnoreCase) && sep > 0)
            {
                string value = item[(sep + 1)..].Trim();
                if (!string.IsNullOrWhiteSpace(value)) credit = value;
                continue;
            }
            if (item.StartsWith("human", StringComparison.OrdinalIgnoreCase))
            {
                string value = sep > 0 ? item[(sep + 1)..].Trim() : "true";
                if (string.Equals(value, "true", StringComparison.OrdinalIgnoreCase)) human = true;
                else if (string.Equals(value, "false", StringComparison.OrdinalIgnoreCase)) human = false;
                continue;
            }
            if (string.Equals(item, "machine", StringComparison.OrdinalIgnoreCase)) human = false;
        }
        return credit is not null || human is not null ? (credit, human) : null;
    }

    private static string Format(string template, object[] args)
    {
        if (args.Length == 0) return template;
        try { return string.Format(System.Globalization.CultureInfo.InvariantCulture, template, args); }
        catch (FormatException) { return template; }
    }

    private static string ResolveLocaleFile()
    {
        if (_localeFile is not null) return _localeFile;
        string start = AppContext.BaseDirectory;
        for (int i = 0; i < 8 && !string.IsNullOrEmpty(start); i++)
        {
            string candidate = Path.Combine(start, "locales.txt");
            if (File.Exists(candidate)) return candidate;
            start = Path.GetDirectoryName(start) ?? string.Empty;
        }
        return Path.Combine(AppContext.BaseDirectory, "locales.txt");
    }

    private static string? ReadPersistedLocale()
    {
        try
        {
            string file = Path.Combine(AppContext.BaseDirectory, "launcher-locale.txt");
            if (!File.Exists(file)) return null;
            string locale = File.ReadAllText(file).Trim().ToLowerInvariant();
            return string.IsNullOrEmpty(locale) ? null : locale;
        }
        catch { return null; }
    }
}

/// <summary>A resolved translation (text plus credit/human/fallback info).</summary>
internal sealed record TranslationView(string Id, string Text, string? Credit, bool Human, bool FromEnglish);
