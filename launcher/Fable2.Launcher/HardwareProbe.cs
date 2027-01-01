using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace Fable2Launcher;

// "Your PC": what the launcher can find out about the machine the game will run
// on, for the main window's panel and, later, for the recommended settings
// (docs/feature/hardware_probe/). This file is the platform-neutral part: the
// report, the rules that read it, and the parsers for what the operating system
// hands back. HardwareProbe.Windows.cs and HardwareProbe.Linux.cs do the asking.
//
// Every value is optional. A probe that fails or does not apply leaves its value
// null (or Unknown), the panel shows "?", and nothing treats an unknown as bad.

public enum GpuKind { Unknown, Integrated, Discrete }

public enum DriveKind { Unknown, Ssd, Hdd }

/// <summary>
/// Windows' per-app graphics setting (Settings > System > Display > Graphics)
/// for fable_2.exe. It overrides the game's own request for the fast GPU.
/// </summary>
public enum GpuPreference { NotSet, LetWindowsDecide, PowerSaving, HighPerformance }

public sealed record GpuInfo(
    string Name,
    uint VendorId,
    uint DeviceId,
    ulong? DedicatedMemoryBytes,
    string? DriverVersion,
    GpuKind Kind);

public sealed record CpuInfo(
    string? Name,
    int? Threads,
    int? Cores,
    int? PerformanceCores,
    int? EfficiencyCores,
    bool Avx2,
    bool Fma3)
{
    /// <summary>Performance and efficiency cores, as Windows' efficiency classes or Linux's cpu_core/cpu_atom tell them apart.</summary>
    public bool Hybrid => PerformanceCores > 0 && EfficiencyCores > 0;
}

public sealed record DisplayInfo(int Width, int Height, int RefreshHz);

public sealed record HardwareReport(
    string Os,
    bool IsWindows,
    // Fastest first: the order Windows gives for "high performance".
    IReadOnlyList<GpuInfo> Gpus,
    GpuPreference GamePreference,
    CpuInfo Cpu,
    ulong? MemoryBytes,
    DisplayInfo? Display,
    DriveKind GameDrive,
    bool SteamDeck)
{
    /// <summary>Windows' build number (Windows 11 starts at 22000); null elsewhere.</summary>
    public int? WindowsBuild { get; init; }

    /// <summary>The GPU the game most likely runs on (HardwareProbe.ChooseGameGpu).</summary>
    public GpuInfo? GameGpu => HardwareProbe.ChooseGameGpu(Gpus, GamePreference);

    /// <summary>An integrated and a dedicated GPU in one machine, as in most gaming laptops.</summary>
    public bool HybridGraphics =>
        Gpus.Any(gpu => gpu.Kind == GpuKind.Integrated) && Gpus.Any(gpu => gpu.Kind == GpuKind.Discrete);

    /// <summary>Launcher_* keys of the warnings the panel shows, most important first.</summary>
    public IReadOnlyList<string> WarningKeys
    {
        get
        {
            var keys = new List<string>();
            // The game exports NvOptimusEnablement / AmdPowerXpressRequestHighPerformance
            // (the SDK adds them), so it asks for the dedicated GPU. Only the player's
            // own Windows setting can send it to the integrated one.
            if (IsWindows && HybridGraphics && GamePreference == GpuPreference.PowerSaving)
                keys.Add("Launcher_HwWarnPowerSaving");
            // On Linux the game's Vulkan device is the first one the loader lists,
            // which on a hybrid laptop is often the integrated GPU.
            if (!IsWindows && HybridGraphics)
                keys.Add("Launcher_HwWarnHybridLinux");
            // Built-in graphics alone: most such chips crash after the opening
            // cutscene or run far too slowly (docs/fix/integrated_graphics_crash/).
            // The Steam Deck is the exception the settings are tuned for.
            if (!SteamDeck && Gpus.Count > 0 && Gpus.All(gpu => gpu.Kind == GpuKind.Integrated))
                keys.Add("Launcher_HwWarnIntegratedOnly");
            return keys;
        }
    }
}

public static partial class HardwareProbe
{
    public const uint VendorNvidia = 0x10DE;
    public const uint VendorAmd = 0x1002;
    public const uint VendorIntel = 0x8086;
    public const uint VendorMicrosoft = 0x1414;

    private const ulong GiB = 1024UL * 1024 * 1024;

    /// <summary>
    /// Looks at this machine. Never throws: each part that fails is left unknown.
    /// <paramref name="gameExecutable"/> is fable_2.exe's full path (the key of
    /// Windows' per-app GPU setting); <paramref name="gameRoot"/> is the folder
    /// with the game's data, whose drive is checked for SSD or HDD.
    /// </summary>
    public static HardwareReport Probe(string gameExecutable, string? gameRoot)
    {
        bool avx2 = System.Runtime.Intrinsics.X86.Avx2.IsSupported;
        bool fma3 = System.Runtime.Intrinsics.X86.Fma.IsSupported;
        string os = Safe(() => System.Runtime.InteropServices.RuntimeInformation.OSDescription.Trim(), "?");
        if (OperatingSystem.IsWindows())
            return ProbeWindows(os, gameExecutable, gameRoot, avx2, fma3);
        if (OperatingSystem.IsLinux())
        {
            IReadOnlyList<GpuInfo> gpus = Safe(LinuxGpus, []);
            return new HardwareReport(os, false, gpus, GpuPreference.NotSet,
                Safe(() => LinuxCpu(avx2, fma3), new CpuInfo(null, null, null, null, null, avx2, fma3)),
                Safe<ulong?>(LinuxMemory, null),
                Safe<DisplayInfo?>(LinuxDisplay, null),
                gameRoot is null ? DriveKind.Unknown : Safe(() => LinuxDrive(gameRoot), DriveKind.Unknown),
                Safe(() => LinuxSteamDeck() || gpus.Any(IsSteamDeckGpu), false));
        }
        return new HardwareReport(os, false, [], GpuPreference.NotSet,
            new CpuInfo(null, Environment.ProcessorCount, null, null, null, avx2, fma3), null, null, DriveKind.Unknown, false);
    }

    private static T Safe<T>(Func<T> probe, T fallback)
    {
        try { return probe(); }
        catch { return fallback; }
    }

    // ---- Rules ----

    /// <summary>
    /// The GPU the game most likely uses. The game asks the NVIDIA and AMD
    /// drivers for the fast GPU, so it is the first of <paramref name="gpus"/>
    /// (fastest first), unless Windows' per-app setting says power saving: then
    /// the integrated one.
    /// </summary>
    public static GpuInfo? ChooseGameGpu(IReadOnlyList<GpuInfo> gpus, GpuPreference preference)
    {
        if (gpus.Count == 0) return null;
        if (preference == GpuPreference.PowerSaving)
            return gpus.FirstOrDefault(gpu => gpu.Kind == GpuKind.Integrated) ?? gpus[0];
        return gpus[0];
    }

    /// <summary>
    /// Integrated or dedicated, from the vendor, the dedicated memory and the
    /// name, for when the system does not say (Linux, or Windows without
    /// DXCore). Integrated GPUs reserve little memory of their own; the names
    /// settle the rest.
    /// </summary>
    public static GpuKind GuessGpuKind(uint vendorId, ulong? dedicatedBytes, string name)
    {
        switch (vendorId)
        {
            case VendorNvidia:
                return GpuKind.Discrete;
            case VendorIntel:
                // Arc A- and B-series cards; the integrated "Arc Graphics" of
                // Meteor Lake has no model number.
                if (Regex.IsMatch(name, @"\bArc(\(TM\))?\s+[AB]\d{3}", RegexOptions.IgnoreCase)) return GpuKind.Discrete;
                if (dedicatedBytes >= 4 * GiB) return GpuKind.Discrete;
                return GpuKind.Integrated;
            case VendorAmd:
                if (dedicatedBytes is < 2 * GiB) return GpuKind.Integrated;
                // Radeon RX / Pro / VII / R9 and FirePro are cards; the APUs are
                // "Radeon Graphics", "Radeon 780M", "Radeon 8060S", "Vega 8 Graphics"
                // and the Steam Deck's "Custom GPU".
                if (Regex.IsMatch(name, @"\b(RX|Pro|VII|R9|FirePro|Instinct)\b", RegexOptions.IgnoreCase)) return GpuKind.Discrete;
                if (Regex.IsMatch(name, @"\b\d{3,4}[MS]\b|Custom GPU|Graphics\s*$|Vega\s+\d+\s", RegexOptions.IgnoreCase)) return GpuKind.Integrated;
                return dedicatedBytes is null ? GpuKind.Unknown : GpuKind.Discrete;
            default:
                return GpuKind.Unknown;
        }
    }

    /// <summary>The Steam Deck's APU: Van Gogh (LCD) and Sephiroth (OLED).</summary>
    public static bool IsSteamDeckGpu(GpuInfo gpu) =>
        gpu.VendorId == VendorAmd && gpu.DeviceId is 0x163F or 0x1435;

    /// <summary>A Steam Deck's firmware names Valve and the board: Jupiter (LCD) or Galileo (OLED).</summary>
    public static bool IsSteamDeckDmi(string? vendor, string? product) =>
        string.Equals(vendor?.Trim(), "Valve", StringComparison.OrdinalIgnoreCase) &&
        (product?.Trim() is { } p &&
         (p.Equals("Jupiter", StringComparison.OrdinalIgnoreCase) || p.Equals("Galileo", StringComparison.OrdinalIgnoreCase)));

    public static string VendorName(uint vendorId) => vendorId switch
    {
        VendorNvidia => "NVIDIA",
        VendorAmd => "AMD",
        VendorIntel => "Intel",
        VendorMicrosoft => "Microsoft",
        _ => $"0x{vendorId:X4}",
    };

    // ---- Windows parsers ----

    /// <summary>
    /// The value Windows stores for an app under
    /// HKCU\Software\Microsoft\DirectX\UserGpuPreferences, such as
    /// "SwapEffectUpgradeEnable=1;GpuPreference=1;".
    /// </summary>
    public static GpuPreference ParseUserGpuPreference(string? data)
    {
        if (string.IsNullOrEmpty(data)) return GpuPreference.NotSet;
        foreach (string part in data.Split(';', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
        {
            int eq = part.IndexOf('=');
            if (eq < 0 || !part[..eq].Trim().Equals("GpuPreference", StringComparison.OrdinalIgnoreCase)) continue;
            return part[(eq + 1)..].Trim() switch
            {
                "0" => GpuPreference.LetWindowsDecide,
                "1" => GpuPreference.PowerSaving,
                "2" => GpuPreference.HighPerformance,
                _ => GpuPreference.NotSet,
            };
        }
        return GpuPreference.NotSet;
    }

    /// <summary>A driver's version as Windows packs it (four 16-bit parts), e.g. 32.0.15.6094.</summary>
    public static string FormatWindowsDriverVersion(ulong packed) =>
        $"{packed >> 48}.{(packed >> 32) & 0xFFFF}.{(packed >> 16) & 0xFFFF}.{packed & 0xFFFF}";

    /// <summary>
    /// NVIDIA's own version number from the Windows one: the last five digits,
    /// so 32.0.15.6094 is 560.94. Null when it does not look like an NVIDIA version.
    /// </summary>
    public static string? NvidiaDriverVersion(string windowsVersion)
    {
        string[] parts = windowsVersion.Split('.');
        if (parts.Length != 4 ||
            !int.TryParse(parts[2], NumberStyles.None, CultureInfo.InvariantCulture, out int third) ||
            !int.TryParse(parts[3], NumberStyles.None, CultureInfo.InvariantCulture, out int fourth) ||
            fourth > 9999)
            return null;
        string digits = (third % 10).ToString(CultureInfo.InvariantCulture) + fourth.ToString("D4", CultureInfo.InvariantCulture);
        return digits[..3].TrimStart('0').PadLeft(1, '0') + "." + digits[3..];
    }

    // ---- Linux parsers ----

    /// <summary>A kernel CPU list such as "0-7,16,18-19", as a set of CPU numbers.</summary>
    public static HashSet<int> ParseCpuList(string? text)
    {
        var cpus = new HashSet<int>();
        if (string.IsNullOrWhiteSpace(text)) return cpus;
        foreach (string range in text.Trim().Split(',', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
        {
            string[] ends = range.Split('-');
            if (!int.TryParse(ends[0], NumberStyles.None, CultureInfo.InvariantCulture, out int first)) continue;
            int last = first;
            if (ends.Length == 2 && !int.TryParse(ends[1], NumberStyles.None, CultureInfo.InvariantCulture, out last)) continue;
            for (int cpu = first; cpu <= last && cpu - first < 4096; cpu++) cpus.Add(cpu);
        }
        return cpus;
    }

    /// <summary>
    /// Cores and their kinds from each online CPU's thread_siblings_list (CPUs
    /// that share one core list the same siblings) and, on an Intel hybrid CPU,
    /// the cpu_core and cpu_atom lists of performance and efficiency CPUs.
    /// </summary>
    public static (int Cores, int? Performance, int? Efficiency) CountLinuxCores(
        IEnumerable<string> siblingLists, string? performanceCpus, string? efficiencyCpus)
    {
        var cores = new List<HashSet<int>>();
        var seen = new HashSet<string>();
        foreach (string list in siblingLists)
        {
            HashSet<int> core = ParseCpuList(list);
            string id = string.Join(',', core.Order());
            if (core.Count > 0 && seen.Add(id)) cores.Add(core);
        }
        HashSet<int> pCpus = ParseCpuList(performanceCpus), eCpus = ParseCpuList(efficiencyCpus);
        if (pCpus.Count == 0 || eCpus.Count == 0) return (cores.Count, null, null);
        return (cores.Count, cores.Count(core => core.Overlaps(pCpus)), cores.Count(core => core.Overlaps(eCpus)));
    }

    /// <summary>The first "model name" in /proc/cpuinfo.</summary>
    public static string? ParseCpuInfoModelName(string cpuinfo)
    {
        foreach (string line in cpuinfo.Split('\n'))
        {
            int colon = line.IndexOf(':');
            if (colon > 0 && line[..colon].Trim() == "model name")
                return CleanName(line[(colon + 1)..]);
        }
        return null;
    }

    /// <summary>MemTotal from /proc/meminfo, in bytes.</summary>
    public static ulong? ParseMemTotal(string meminfo)
    {
        Match match = Regex.Match(meminfo, @"^MemTotal:\s+(\d+)\s*kB", RegexOptions.Multiline);
        return match.Success ? ulong.Parse(match.Groups[1].Value, CultureInfo.InvariantCulture) * 1024 : null;
    }

    /// <summary>
    /// A vendor:device name from the pci.ids database. Device names there are
    /// chip names with the product in brackets ("GA106 [GeForce RTX 3060]"):
    /// the bracket is kept when there is one.
    /// </summary>
    public static string? LookupPciName(string pciIds, uint vendorId, uint deviceId)
    {
        string vendor = vendorId.ToString("x4", CultureInfo.InvariantCulture);
        string device = deviceId.ToString("x4", CultureInfo.InvariantCulture);
        bool inVendor = false;
        foreach (string raw in pciIds.Split('\n'))
        {
            string line = raw.TrimEnd('\r');
            if (line.Length == 0 || line[0] == '#') continue;
            if (line[0] != '\t')
            {
                // A vendor line; the device classes at the end of the file start with "C ".
                if (inVendor) return null;
                inVendor = line.StartsWith(vendor + "  ", StringComparison.OrdinalIgnoreCase);
                continue;
            }
            if (!inVendor || line.StartsWith("\t\t", StringComparison.Ordinal)) continue;
            if (!line.StartsWith("\t" + device + "  ", StringComparison.OrdinalIgnoreCase)) continue;
            string name = line[(device.Length + 3)..].Trim();
            Match bracket = Regex.Match(name, @"\[([^\]]+)\]");
            return bracket.Success ? bracket.Groups[1].Value.Trim() : name;
        }
        return null;
    }

    /// <summary>
    /// One line of nvidia-smi --query-gpu=pci.bus_id,name,memory.total,driver_version
    /// --format=csv,noheader,nounits: the bus id (as sysfs names it), the name,
    /// the memory in bytes and the driver version.
    /// </summary>
    public static (string BusId, string Name, ulong? MemoryBytes, string? Driver)? ParseNvidiaSmiLine(string line)
    {
        string[] fields = line.Split(',', StringSplitOptions.TrimEntries);
        if (fields.Length < 4 || fields[1].Length == 0) return null;
        ulong? memory = ulong.TryParse(fields[2], NumberStyles.None, CultureInfo.InvariantCulture, out ulong mib) ? mib * 1024 * 1024 : null;
        return (NormalizePciBusId(fields[0]), fields[1], memory, fields[3].Length == 0 ? null : fields[3]);
    }

    /// <summary>"00000000:01:00.0" (nvidia-smi) and "0000:01:00.0" (sysfs) as one form.</summary>
    public static string NormalizePciBusId(string busId)
    {
        string[] parts = busId.Trim().Split(':');
        if (parts.Length != 3 || !uint.TryParse(parts[0], NumberStyles.HexNumber, CultureInfo.InvariantCulture, out uint domain))
            return busId.Trim().ToLowerInvariant();
        return $"{domain:x4}:{parts[1].ToLowerInvariant()}:{parts[2].ToLowerInvariant()}";
    }

    /// <summary>
    /// The current mode of the primary output (or the first connected one) from
    /// xrandr --current: "2560x1440 143.97*+" is 2560 × 1440 at 144 Hz.
    /// </summary>
    public static DisplayInfo? ParseXrandr(string output)
    {
        DisplayInfo? first = null;
        bool inConnected = false, primary = false;
        foreach (string raw in output.Split('\n'))
        {
            string line = raw.TrimEnd('\r');
            if (line.Length == 0) continue;
            if (!char.IsWhiteSpace(line[0]))
            {
                inConnected = line.Contains(" connected", StringComparison.Ordinal);
                primary = inConnected && line.Contains(" connected primary", StringComparison.Ordinal);
                continue;
            }
            if (!inConnected || !line.Contains('*')) continue;
            Match mode = Regex.Match(line, @"^\s*(\d+)x(\d+)\S*\s");
            Match rate = Regex.Match(line, @"(\d+(?:\.\d+)?)\*");
            if (!mode.Success || !rate.Success) continue;
            var display = new DisplayInfo(
                int.Parse(mode.Groups[1].Value, CultureInfo.InvariantCulture),
                int.Parse(mode.Groups[2].Value, CultureInfo.InvariantCulture),
                (int)Math.Round(double.Parse(rate.Groups[1].Value, CultureInfo.InvariantCulture)));
            if (primary) return display;
            first ??= display;
        }
        return first;
    }

    /// <summary>
    /// The "major:minor" of the device behind <paramref name="path"/>, from
    /// /proc/self/mountinfo: the mount whose mount point is the longest prefix.
    /// </summary>
    public static string? FindMountDevice(string mountinfo, string path)
    {
        string? best = null;
        int bestLength = -1;
        foreach (string line in mountinfo.Split('\n'))
        {
            string[] fields = line.Split(' ');
            if (fields.Length < 5) continue;
            // Spaces in mount points are written as \040.
            string mountPoint = fields[4].Replace("\\040", " ", StringComparison.Ordinal);
            bool under = path == mountPoint || mountPoint == "/" ||
                         path.StartsWith(mountPoint.TrimEnd('/') + "/", StringComparison.Ordinal);
            if (under && mountPoint.Length > bestLength)
            {
                best = fields[2];
                bestLength = mountPoint.Length;
            }
        }
        return best;
    }

    // ---- Shared ----

    /// <summary>Firmware and driver names come padded and with (R)/(TM) marks; trim the spacing only.</summary>
    public static string CleanName(string name) => Regex.Replace(name.Trim(), @"\s{2,}", " ");

    /// <summary>A memory size for the panel: 16 GB, 7.8 GB, 512 MB.</summary>
    public static string FormatMemory(ulong bytes)
    {
        if (bytes < GiB) return $"{Math.Round(bytes / (1024.0 * 1024)).ToString(CultureInfo.CurrentCulture)} MB";
        double gb = Math.Round(bytes / (double)GiB, 1);
        return (gb >= 10 ? Math.Round(gb).ToString(CultureInfo.CurrentCulture) : gb.ToString("0.#", CultureInfo.CurrentCulture)) + " GB";
    }

    /// <summary>The report as plain text for a bug report (the panel's Copy details).</summary>
    public static string ToText(HardwareReport report, Func<string, object[], string> text)
    {
        var sb = new StringBuilder();
        sb.AppendLine(text("Launcher_HwOs", []) + ": " + report.Os);
        GpuInfo? gameGpu = report.GameGpu;
        foreach (GpuInfo gpu in report.Gpus)
        {
            string label = text(ReferenceEquals(gpu, gameGpu) ? "Launcher_HwGpu" : "Launcher_HwOtherGpu", []);
            sb.AppendLine($"{label}: {DescribeGpu(gpu, text)} [{gpu.VendorId:X4}:{gpu.DeviceId:X4}]");
        }
        if (report.Gpus.Count == 0) sb.AppendLine(text("Launcher_HwGpu", []) + ": ?");
        if (report.GamePreference != GpuPreference.NotSet)
            sb.AppendLine("UserGpuPreference: " + report.GamePreference);
        sb.AppendLine(text("Launcher_HwCpu", []) + ": " + DescribeCpu(report.Cpu, text) +
                      $" [AVX2 {(report.Cpu.Avx2 ? "yes" : "no")}, FMA3 {(report.Cpu.Fma3 ? "yes" : "no")}]");
        sb.AppendLine(text("Launcher_HwMemory", []) + ": " + (report.MemoryBytes is ulong memory ? FormatMemory(memory) : "?"));
        sb.AppendLine(text("Launcher_HwDisplay", []) + ": " + DescribeDisplay(report.Display, text));
        sb.AppendLine(text("Launcher_HwGameDrive", []) + ": " + DescribeDrive(report.GameDrive, text));
        if (report.SteamDeck) sb.AppendLine(text("Launcher_HwDevice", []) + ": Steam Deck");
        foreach (string key in report.WarningKeys) sb.AppendLine("! " + text(key, []));
        return sb.ToString().TrimEnd();
    }

    public static string DescribeGpu(GpuInfo gpu, Func<string, object[], string> text)
    {
        var parts = new List<string> { gpu.Name };
        if (gpu.DedicatedMemoryBytes is ulong memory && gpu.Kind != GpuKind.Integrated)
            parts.Add(text("Launcher_HwVram", [FormatMemory(memory)]));
        if (gpu.DriverVersion is string driver)
            parts.Add(text("Launcher_HwDriver", [driver]));
        if (gpu.Kind != GpuKind.Unknown)
            parts.Add(text(gpu.Kind == GpuKind.Integrated ? "Launcher_HwIntegrated" : "Launcher_HwDiscrete", []));
        return string.Join(" · ", parts);
    }

    public static string DescribeCpu(CpuInfo cpu, Func<string, object[], string> text)
    {
        var parts = new List<string>();
        if (cpu.Name is string name) parts.Add(name);
        string threads = cpu.Threads?.ToString(CultureInfo.CurrentCulture) ?? "?";
        if (cpu.Hybrid)
            parts.Add(text("Launcher_HwCoresHybrid", [cpu.PerformanceCores!.Value, cpu.EfficiencyCores!.Value, threads]));
        else if (cpu.Cores is int cores)
            parts.Add(text("Launcher_HwCores", [cores, threads]));
        else if (cpu.Threads is int)
            parts.Add(text("Launcher_HwThreads", [threads]));
        return parts.Count == 0 ? "?" : string.Join(" · ", parts);
    }

    public static string DescribeDisplay(DisplayInfo? display, Func<string, object[], string> text) =>
        display is null ? "?" : text("Launcher_HwDisplayValue", [display.Width, display.Height, display.RefreshHz]);

    public static string DescribeDrive(DriveKind drive, Func<string, object[], string> text) => drive switch
    {
        DriveKind.Ssd => text("Launcher_HwDriveSsd", []),
        DriveKind.Hdd => text("Launcher_HwDriveHdd", []),
        _ => "?",
    };
}
