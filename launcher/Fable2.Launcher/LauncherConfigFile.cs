using System.IO;
using System.Text;
using System.Text.RegularExpressions;

namespace Fable2Launcher;

public static class LauncherConfigFile
{
    public static Dictionary<string, string> ReadLauncherValues(string directory)
    {
        var values = ReadGameValues(Path.Combine(directory, "fable_2.toml"));
        foreach ((string key, string value) in ReadValues(Path.Combine(directory, "launcher-settings.toml")))
            if (GraphicsSettings.ManagedKeys.Contains(key)) values[key] = value;
        return values;
    }

    private static readonly Regex ValuePattern = new(
        @"^\s*([A-Za-z0-9_]+)\s*=\s*(.*?)\s*(?:#.*)?$",
        RegexOptions.Compiled);

    private static readonly Regex AssignmentPattern = new(
        @"^(\s*)([A-Za-z0-9_]+)(\s*=\s*)(.*?)(\s+#.*)?$",
        RegexOptions.Compiled);

    public static Dictionary<string, string> ReadValues(string path)
    {
        var values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        if (!File.Exists(path)) return values;

        foreach (string line in File.ReadLines(path))
        {
            // The launcher writes root keys. Do not mistake an unrelated table's
            // setting for a global option with the same name.
            if (line.TrimStart().StartsWith('[')) break;
            Match match = ValuePattern.Match(line);
            if (match.Success)
            {
                values[match.Groups[1].Value] = match.Groups[2].Value.Trim();
            }
        }
        return values;
    }

    /// <summary>
    /// Reads fable_2.toml as the launcher's settings. The game's F4 menu saves the
    /// SDK's own settings under their scoped names, in tables ([gpu] vsync), and
    /// removes the root keys the launcher wrote for them. A root key that is still
    /// there wins, as it does in the game.
    /// </summary>
    public static Dictionary<string, string> ReadGameValues(string path)
    {
        Dictionary<string, string> values = ReadValues(path);
        if (!File.Exists(path)) return values;

        string table = string.Empty;
        foreach (string line in File.ReadLines(path))
        {
            if (line.TrimStart().StartsWith('['))
            {
                table = line.Split('#')[0].Trim().Trim('[', ']') + ".";
                continue;
            }
            Match match = ValuePattern.Match(line);
            if (match.Success && GraphicsSettings.EngineNames.TryGetValue(table + match.Groups[1].Value, out string? key))
                values.TryAdd(key, GraphicsSettings.FromEngine(key, match.Groups[2].Value.Trim()));
        }
        return values;
    }

    /// <summary>
    /// Removes the given root-level keys from fable_2.toml (the ReXGlue SDK's own
    /// auto-generated cvar file), if present. The engine persists any cvar changed
    /// in the F4 menu into this file, and on every launch a value in it outranks
    /// the default that fable2_config.toml is seeded into for those same cvars --
    /// so once one of them is ever written here, it permanently outranks whatever
    /// fable2_config.toml / the launcher say afterwards. Call this right after
    /// saving fable2_config.toml for any key the launcher manages, so the choice
    /// just made there can't be silently overridden by a stale snapshot from an
    /// earlier run.
    /// </summary>
    public static void RemoveKeys(string path, IEnumerable<string> keys)
    {
        if (!File.Exists(path)) return;
        var toRemove = new HashSet<string>(keys, StringComparer.OrdinalIgnoreCase);
        List<string> lines = File.ReadAllLines(path).ToList();

        int rootEnd = lines.FindIndex(line => line.TrimStart().StartsWith('['));
        if (rootEnd < 0) rootEnd = lines.Count;

        var kept = new List<string>(lines.Count);
        bool changed = false;
        for (int i = 0; i < lines.Count; i++)
        {
            if (i < rootEnd)
            {
                Match match = AssignmentPattern.Match(lines[i]);
                if (match.Success && toRemove.Contains(match.Groups[2].Value))
                {
                    changed = true;
                    continue;
                }
            }
            kept.Add(lines[i]);
        }
        if (!changed) return;

        string backupPath = path + ".launcher-backup";
        if (!File.Exists(backupPath)) File.Copy(path, backupPath);

        string temporaryPath = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            File.WriteAllText(temporaryPath, string.Join(Environment.NewLine, kept) + Environment.NewLine,
                new UTF8Encoding(encoderShouldEmitUTF8Identifier: false));
            File.Move(temporaryPath, path, overwrite: true);
        }
        finally
        {
            if (File.Exists(temporaryPath)) File.Delete(temporaryPath);
        }
    }

    public static void WriteValues(string path, IReadOnlyDictionary<string, string> settings,
        IReadOnlyList<string> keyOrder)
    {
        string? directory = Path.GetDirectoryName(path);
        if (!string.IsNullOrEmpty(directory)) Directory.CreateDirectory(directory);

        string backupPath = path + ".launcher-backup";
        if (File.Exists(path) && !File.Exists(backupPath)) File.Copy(path, backupPath);

        List<string> lines = File.Exists(path)
            ? File.ReadAllLines(path).ToList()
            : new List<string> { "# Fable II Recomp Launcher configuration" };

        var updated = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        int rootEnd = lines.FindIndex(line => line.TrimStart().StartsWith('['));
        if (rootEnd < 0) rootEnd = lines.Count;
        for (int i = 0; i < rootEnd; i++)
        {
            Match match = AssignmentPattern.Match(lines[i]);
            if (!match.Success) continue;

            string key = match.Groups[2].Value;
            if (!settings.TryGetValue(key, out string? value)) continue;

            // Retain indentation, spacing and any existing inline explanation.
            lines[i] = match.Groups[1].Value + key + match.Groups[3].Value + value +
                       match.Groups[5].Value;
            updated.Add(key);
        }

        var appended = new List<string>();
        if (rootEnd > 0 && !string.IsNullOrWhiteSpace(lines[rootEnd - 1])) appended.Add(string.Empty);
        foreach (string key in keyOrder)
        {
            if (!updated.Contains(key) && settings.TryGetValue(key, out string? value))
            {
                appended.Add($"{key} = {value}");
            }
        }
        if (rootEnd < lines.Count && appended.Count > 0) appended.Add(string.Empty);
        lines.InsertRange(rootEnd, appended);

        string temporaryPath = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            File.WriteAllText(temporaryPath, string.Join(Environment.NewLine, lines) + Environment.NewLine,
                new UTF8Encoding(encoderShouldEmitUTF8Identifier: false));
            File.Move(temporaryPath, path, overwrite: true);
        }
        finally
        {
            if (File.Exists(temporaryPath)) File.Delete(temporaryPath);
        }
    }
}
