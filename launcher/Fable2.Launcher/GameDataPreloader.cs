using System.Diagnostics;
using System.IO;

namespace Fable2Launcher;

/// [perf] preload_game_data: before Play starts the game, read every file the
/// game streams once, so Windows keeps it in its file cache and the game loads
/// from RAM instead of a slow disk (hard disk, USB drive).
public static class GameDataPreloader
{
    /// The files the game reads: everything under data\ plus default.xex.
    public static IReadOnlyList<string> Files(string gameRoot)
    {
        var files = new List<string>();
        string data = Path.Combine(gameRoot, "data");
        if (Directory.Exists(data))
        {
            files.AddRange(Directory.EnumerateFiles(data, "*", new EnumerationOptions
            {
                RecurseSubdirectories = true,
                IgnoreInaccessible = true,
                AttributesToSkip = 0
            }));
        }
        string xex = Path.Combine(gameRoot, "default.xex");
        if (File.Exists(xex)) files.Add(xex);
        return files;
    }

    /// Reads the files in order and reports (bytes done, bytes in total) about
    /// ten times a second. A file that can't be read is skipped: the preload
    /// only speeds the game up, the game doesn't depend on it.
    public static void Read(IReadOnlyList<string> files, Action<long, long> progress)
    {
        long total = 0;
        foreach (string file in files)
        {
            try { total += new FileInfo(file).Length; }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }
        byte[] buffer = new byte[8 << 20];
        long done = 0;
        var sinceReport = Stopwatch.StartNew();
        foreach (string file in files)
        {
            try
            {
                using var stream = new FileStream(file, FileMode.Open, FileAccess.Read,
                    FileShare.ReadWrite | FileShare.Delete, 1, FileOptions.SequentialScan);
                int read;
                while ((read = stream.Read(buffer, 0, buffer.Length)) > 0)
                {
                    done += read;
                    if (sinceReport.ElapsedMilliseconds >= 100)
                    {
                        progress(done, total);
                        sinceReport.Restart();
                    }
                }
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }
        progress(done, total);
    }
}
