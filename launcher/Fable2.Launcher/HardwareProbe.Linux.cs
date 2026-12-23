using System.Diagnostics;
using System.Globalization;
using System.Text.RegularExpressions;

namespace Fable2Launcher;

// The Linux half of HardwareProbe: sysfs and /proc, the pci.ids database for
// GPU names, and two optional tools (nvidia-smi, xrandr) that are simply
// skipped when they are not installed.
public static partial class HardwareProbe
{
    private static readonly string[] PciIdsPaths =
        ["/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids", "/usr/share/pci.ids"];

    private static string? ReadText(string path)
    {
        try { return File.Exists(path) ? File.ReadAllText(path).Trim() : null; }
        catch { return null; }
    }

    private static uint? ReadHex(string path) =>
        ReadText(path) is string text &&
        uint.TryParse(text.StartsWith("0x", StringComparison.OrdinalIgnoreCase) ? text[2..] : text,
            NumberStyles.HexNumber, CultureInfo.InvariantCulture, out uint value)
            ? value : null;

    /// <summary>Runs a tool and returns what it printed, or null if it is missing, fails or takes over two seconds.</summary>
    private static string? Run(string file, params string[] arguments)
    {
        try
        {
            var start = new ProcessStartInfo(file)
            {
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                UseShellExecute = false,
                CreateNoWindow = true,
            };
            foreach (string argument in arguments) start.ArgumentList.Add(argument);
            using Process? process = Process.Start(start);
            if (process is null) return null;
            Task<string> output = process.StandardOutput.ReadToEndAsync();
            if (!process.WaitForExit(2000))
            {
                try { process.Kill(); } catch { }
                return null;
            }
            return process.ExitCode == 0 ? output.Result : null;
        }
        catch { return null; }
    }

    /// <summary>
    /// The GPUs under /sys/class/drm (card0, card1, ...; the connectors such as
    /// card0-DP-1 are skipped), dedicated ones first, as the Windows list is.
    /// </summary>
    private static IReadOnlyList<GpuInfo> LinuxGpus()
    {
        const string drm = "/sys/class/drm";
        if (!Directory.Exists(drm)) return [];
        string? pciIds = PciIdsPaths.Select(ReadText).FirstOrDefault(text => text is not null);
        Dictionary<string, (string BusId, string Name, ulong? MemoryBytes, string? Driver)>? nvidia = null;

        var gpus = new List<GpuInfo>();
        var seenDevices = new HashSet<string>();
        foreach (string card in Directory.GetDirectories(drm).Where(path => Regex.IsMatch(Path.GetFileName(path), @"^card\d+$")).Order())
        {
            string device = Path.Combine(card, "device");
            if (ReadHex(Path.Combine(device, "vendor")) is not uint vendor || ReadHex(Path.Combine(device, "device")) is not uint id)
                continue;
            // The PCI address, as the device link's target names it (../../../0000:01:00.0).
            string busId = NormalizePciBusId(Path.GetFileName(
                new DirectoryInfo(device).ResolveLinkTarget(true)?.FullName ?? device));
            if (!seenDevices.Add(busId)) continue;

            string? name = pciIds is null ? null : LookupPciName(pciIds, vendor, id);
            ulong? memory = ReadText(Path.Combine(device, "mem_info_vram_total")) is string vram &&
                            ulong.TryParse(vram, NumberStyles.None, CultureInfo.InvariantCulture, out ulong bytes) ? bytes : null;
            string? driver = null;
            if (vendor == VendorNvidia)
            {
                nvidia ??= LinuxNvidiaSmi();
                // By bus id; a single NVIDIA GPU matches its single line whatever the id.
                if (!nvidia.TryGetValue(busId, out var smi) && nvidia.Count == 1) smi = nvidia.Values.First();
                if (smi.Name is not null)
                {
                    name = smi.Name;
                    memory ??= smi.MemoryBytes;
                    driver = smi.Driver;
                }
                driver ??= ReadText("/sys/module/nvidia/version");
            }
            name = name is null ? $"{VendorName(vendor)} GPU ({vendor:x4}:{id:x4})"
                 : name.StartsWith(VendorName(vendor), StringComparison.OrdinalIgnoreCase) ? name
                 : VendorName(vendor) + " " + name;
            gpus.Add(new GpuInfo(CleanName(name), vendor, id, memory, driver, GuessGpuKind(vendor, memory, name)));
        }
        return gpus.OrderBy(gpu => gpu.Kind == GpuKind.Discrete ? 0 : gpu.Kind == GpuKind.Unknown ? 1 : 2).ToList();
    }

    private static Dictionary<string, (string BusId, string Name, ulong? MemoryBytes, string? Driver)> LinuxNvidiaSmi()
    {
        var result = new Dictionary<string, (string, string, ulong?, string?)>();
        string? output = Run("nvidia-smi", "--query-gpu=pci.bus_id,name,memory.total,driver_version", "--format=csv,noheader,nounits");
        if (output is null) return result;
        foreach (string line in output.Split('\n', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
            if (ParseNvidiaSmiLine(line) is { } gpu)
                result[gpu.BusId] = gpu;
        return result;
    }

    private static CpuInfo LinuxCpu(bool avx2, bool fma3)
    {
        string? name = ReadText("/proc/cpuinfo") is string cpuinfo ? ParseCpuInfoModelName(cpuinfo) : null;
        HashSet<int> online = ParseCpuList(ReadText("/sys/devices/system/cpu/online"));
        int threads = online.Count > 0 ? online.Count : Environment.ProcessorCount;
        var siblings = online.Order()
            .Select(cpu => ReadText($"/sys/devices/system/cpu/cpu{cpu}/topology/thread_siblings_list"))
            .OfType<string>()
            .ToList();
        if (siblings.Count == 0) return new CpuInfo(name, threads, null, null, null, avx2, fma3);
        var (cores, performance, efficiency) = CountLinuxCores(siblings,
            ReadText("/sys/devices/cpu_core/cpus"), ReadText("/sys/devices/cpu_atom/cpus"));
        return new CpuInfo(name, threads, cores, performance, efficiency, avx2, fma3);
    }

    private static ulong? LinuxMemory() => ReadText("/proc/meminfo") is string meminfo ? ParseMemTotal(meminfo) : null;

    private static DisplayInfo? LinuxDisplay() =>
        Run("xrandr", "--current") is string output ? ParseXrandr(output) : null;

    /// <summary>
    /// The block device behind the game folder (/proc/self/mountinfo), then its
    /// queue/rotational flag; a partition keeps the flag on its parent disk.
    /// </summary>
    private static DriveKind LinuxDrive(string path)
    {
        string full = Path.GetFullPath(path);
        if (new DirectoryInfo(full).ResolveLinkTarget(true) is FileSystemInfo target) full = target.FullName;
        if (ReadText("/proc/self/mountinfo") is not string mountinfo || FindMountDevice(mountinfo, full) is not string device)
            return DriveKind.Unknown;
        string block = $"/sys/dev/block/{device}";
        if (!Directory.Exists(block)) return DriveKind.Unknown; // btrfs subvolumes, tmpfs, network shares
        string resolved = new DirectoryInfo(block).ResolveLinkTarget(true)?.FullName ?? block;
        string? rotational = ReadText(Path.Combine(resolved, "queue", "rotational"))
                             ?? ReadText(Path.Combine(resolved, "..", "queue", "rotational"));
        return rotational switch { "1" => DriveKind.Hdd, "0" => DriveKind.Ssd, _ => DriveKind.Unknown };
    }

    /// <summary>SteamOS sets SteamDeck=1 for games; the firmware names the board either way.</summary>
    private static bool LinuxSteamDeck() =>
        Environment.GetEnvironmentVariable("SteamDeck") == "1" ||
        IsSteamDeckDmi(ReadText("/sys/class/dmi/id/sys_vendor") ?? ReadText("/sys/class/dmi/id/board_vendor"),
            ReadText("/sys/class/dmi/id/product_name"));
}
