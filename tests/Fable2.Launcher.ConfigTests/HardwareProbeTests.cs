using System.Globalization;
using System.Text.RegularExpressions;
using Fable2Launcher;

/// <summary>
/// HardwareProbe (the main window's "Your PC" panel): the rules that read a
/// report, and the parsers for what Windows and Linux hand back, fed with
/// samples of the real formats. The native calls themselves only get a smoke
/// test here (Probe must not throw on whatever machine runs the tests); they
/// were checked by hand on real PCs (docs/feature/hardware_probe/technical.md).
/// </summary>
internal static class HardwareProbeTests
{
    private static void Check(bool condition, string message)
    {
        if (!condition) throw new InvalidOperationException("HardwareProbe: " + message);
    }

    private const ulong GiB = 1024UL * 1024 * 1024;

    private static readonly GpuInfo Dedicated = new("NVIDIA GeForce RTX 3060 Laptop GPU", 0x10DE, 0x2560, 6 * GiB, "560.94", GpuKind.Discrete);
    private static readonly GpuInfo Integrated = new("Intel(R) UHD Graphics", 0x8086, 0x9A68, 128UL << 20, "31.0.101.5186", GpuKind.Integrated);

    private static HardwareReport Report(bool windows, GpuPreference preference, params GpuInfo[] gpus) =>
        new("test", windows, gpus, preference, new CpuInfo("CPU", 16, 8, null, null, true, true), 16 * GiB, null, DriveKind.Unknown, false);

    private static string Text(string id, object[] args) => args.Length == 0 ? id : id + "(" + string.Join("|", args) + ")";

    public static void Run()
    {
        CultureInfo saved = CultureInfo.CurrentCulture;
        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        try
        {
            Rules();
            WindowsParsers();
            LinuxParsers();
            Describe();
            LocaleKeys();
            Smoke();
        }
        finally
        {
            CultureInfo.CurrentCulture = saved;
        }
        Console.WriteLine("Hardware probe (GPU kind, game GPU, warnings, Windows and Linux parsers) passed.");
    }

    private static void Rules()
    {
        Check(HardwareProbe.ChooseGameGpu([], GpuPreference.NotSet) is null, "no GPU must give no game GPU");
        Check(HardwareProbe.ChooseGameGpu([Dedicated, Integrated], GpuPreference.NotSet) == Dedicated, "the game asks for the fast GPU");
        Check(HardwareProbe.ChooseGameGpu([Dedicated, Integrated], GpuPreference.HighPerformance) == Dedicated, "high performance");
        Check(HardwareProbe.ChooseGameGpu([Dedicated, Integrated], GpuPreference.LetWindowsDecide) == Dedicated, "let Windows decide");
        Check(HardwareProbe.ChooseGameGpu([Dedicated, Integrated], GpuPreference.PowerSaving) == Integrated, "power saving sends the game to the iGPU");
        Check(HardwareProbe.ChooseGameGpu([Dedicated], GpuPreference.PowerSaving) == Dedicated, "power saving with one GPU");

        Check(Report(true, GpuPreference.PowerSaving, Dedicated, Integrated).WarningKeys.SequenceEqual(["Launcher_HwWarnPowerSaving"]),
            "power saving on a hybrid laptop must warn");
        Check(Report(true, GpuPreference.NotSet, Dedicated, Integrated).WarningKeys.Count == 0, "a hybrid laptop on defaults is fine");
        Check(Report(true, GpuPreference.PowerSaving, Integrated).WarningKeys.SequenceEqual(["Launcher_HwWarnIntegratedOnly"]),
            "only an iGPU: the integrated-graphics warning, not the power-saving one");
        Check((Report(false, GpuPreference.NotSet, Integrated) with { SteamDeck = true }).WarningKeys.Count == 0,
            "the Steam Deck is not warned about");
        Check(Report(true, GpuPreference.NotSet).WarningKeys.Count == 0, "no GPU found is unknown, not a warning");
        Check(Report(false, GpuPreference.NotSet, Dedicated, Integrated).WarningKeys.SequenceEqual(["Launcher_HwWarnHybridLinux"]),
            "a hybrid Linux laptop gets the PRIME hint");
        Check(Report(false, GpuPreference.NotSet, Dedicated).WarningKeys.Count == 0, "one GPU on Linux");
        Check(Report(true, GpuPreference.NotSet, Dedicated, Integrated).HybridGraphics, "hybrid");
        Check(!Report(true, GpuPreference.NotSet, Dedicated, Dedicated).HybridGraphics, "two cards are not hybrid");

        // Integrated or dedicated, when the system does not say.
        (uint Vendor, ulong? Memory, string Name, GpuKind Kind)[] kinds =
        [
            (0x10DE, 8 * GiB, "NVIDIA GeForce RTX 4060", GpuKind.Discrete),
            (0x10DE, null, "GeForce GTX 1080 Ti", GpuKind.Discrete),
            (0x8086, 128UL << 20, "Intel(R) UHD Graphics 630", GpuKind.Integrated),
            (0x8086, 128UL << 20, "Intel(R) Arc(TM) Graphics", GpuKind.Integrated),     // Meteor Lake iGPU
            (0x8086, 16 * GiB, "Intel(R) Arc(TM) A770 Graphics", GpuKind.Discrete),
            (0x8086, null, "Arc B580", GpuKind.Discrete),                              // pci.ids bracket name
            (0x8086, null, "Iris Xe Graphics", GpuKind.Integrated),
            (0x1002, 512UL << 20, "AMD Radeon(TM) Graphics", GpuKind.Integrated),
            (0x1002, 1 * GiB, "AMD Custom GPU 0405", GpuKind.Integrated),               // Steam Deck
            (0x1002, 4 * GiB, "AMD Radeon 780M Graphics", GpuKind.Integrated),          // 4 GB carve-out
            (0x1002, null, "Radeon 680M", GpuKind.Integrated),
            (0x1002, 8 * GiB, "AMD Radeon(TM) 8060S Graphics", GpuKind.Integrated),
            (0x1002, 16 * GiB, "AMD Radeon RX 7800 XT", GpuKind.Discrete),
            (0x1002, 8 * GiB, "AMD Radeon RX 7600M XT", GpuKind.Discrete),               // laptop card
            (0x1002, null, "Radeon RX 6800/6800 XT / 6900 XT", GpuKind.Discrete),
            (0x1002, 32 * GiB, "AMD Radeon Pro W7800", GpuKind.Discrete),
            (0x1002, 8 * GiB, "Navi 23", GpuKind.Discrete),
            (0x1002, null, "Navi 23", GpuKind.Unknown),
            (0x1414, 0, "Microsoft Basic Render Driver", GpuKind.Unknown),
        ];
        foreach (var (vendor, memory, name, kind) in kinds)
            Check(HardwareProbe.GuessGpuKind(vendor, memory, name) == kind, $"GPU kind of \"{name}\" should be {kind}");

        Check(HardwareProbe.IsSteamDeckDmi("Valve", "Jupiter") && HardwareProbe.IsSteamDeckDmi("Valve\n", "Galileo"), "Steam Deck DMI");
        Check(!HardwareProbe.IsSteamDeckDmi("Valve", "Index") && !HardwareProbe.IsSteamDeckDmi(null, "Jupiter"), "other Valve hardware");
        Check(HardwareProbe.IsSteamDeckGpu(new GpuInfo("x", 0x1002, 0x163F, null, null, GpuKind.Integrated)), "Van Gogh");
        Check(!HardwareProbe.IsSteamDeckGpu(new GpuInfo("x", 0x10DE, 0x163F, null, null, GpuKind.Discrete)), "wrong vendor");
    }

    private static void WindowsParsers()
    {
        Check(HardwareProbe.ParseUserGpuPreference("GpuPreference=1;") == GpuPreference.PowerSaving, "1 is power saving");
        Check(HardwareProbe.ParseUserGpuPreference("SwapEffectUpgradeEnable=1;GpuPreference=2;") == GpuPreference.HighPerformance, "2 among others");
        Check(HardwareProbe.ParseUserGpuPreference("GpuPreference=0;") == GpuPreference.LetWindowsDecide, "0");
        Check(HardwareProbe.ParseUserGpuPreference("VRROptimizeEnable=0;") == GpuPreference.NotSet, "other settings only");
        Check(HardwareProbe.ParseUserGpuPreference(null) == GpuPreference.NotSet, "no value");

        ulong packed = (32UL << 48) | (0UL << 32) | (15UL << 16) | 6094;
        Check(HardwareProbe.FormatWindowsDriverVersion(packed) == "32.0.15.6094", "packed driver version");
        Check(HardwareProbe.NvidiaDriverVersion("32.0.15.6094") == "560.94", "NVIDIA 560.94");
        Check(HardwareProbe.NvidiaDriverVersion("31.0.15.3699") == "536.99", "NVIDIA 536.99");
        Check(HardwareProbe.NvidiaDriverVersion("27.21.14.5671") == "456.71", "NVIDIA 456.71");
        Check(HardwareProbe.NvidiaDriverVersion("32.0.15.8278") == "582.78", "NVIDIA 582.78");
        Check(HardwareProbe.NvidiaDriverVersion("1.2.3") is null, "not a Windows version");
    }

    private static void LinuxParsers()
    {
        Check(HardwareProbe.ParseCpuList("0-3,8,10-11").SetEquals([0, 1, 2, 3, 8, 10, 11]), "CPU list");
        Check(HardwareProbe.ParseCpuList("5\n").SetEquals([5]) && HardwareProbe.ParseCpuList("").Count == 0, "single CPU and empty");

        // An i7-12700: 8 performance cores with two threads each (CPUs 0-15) and 4 efficiency cores (16-19).
        var siblings = Enumerable.Range(0, 16).Select(cpu => $"{cpu & ~1}-{cpu | 1}")
            .Concat(Enumerable.Range(16, 4).Select(cpu => cpu.ToString(CultureInfo.InvariantCulture)));
        Check(HardwareProbe.CountLinuxCores(siblings, "0-15", "16-19") == (12, 8, 4), "hybrid Intel cores");
        // A Ryzen 7 5800X: CPUs n and n+8 share a core, and there are no hybrid lists.
        var ryzen = Enumerable.Range(0, 16).Select(cpu => $"{cpu % 8},{cpu % 8 + 8}");
        Check(HardwareProbe.CountLinuxCores(ryzen, null, null) == (8, null, null), "Ryzen cores");

        Check(HardwareProbe.ParseCpuInfoModelName("processor\t: 0\nvendor_id\t: AuthenticAMD\nmodel name\t: AMD Ryzen 7 5800X  8-Core Processor\n")
              == "AMD Ryzen 7 5800X 8-Core Processor", "cpuinfo model name");
        Check(HardwareProbe.ParseCpuInfoModelName("processor : 0\n") is null, "no model name (ARM)");
        Check(HardwareProbe.ParseMemTotal("MemTotal:       32763800 kB\nMemFree:  1 kB\n") == 32763800UL * 1024, "MemTotal");

        const string pciIds =
            "# comment\n" +
            "10de  NVIDIA Corporation\n" +
            "\t1b06  GP102 [GeForce GTX 1080 Ti]\n" +
            "\t\t1462 3602  MSI subsystem\n" +
            "\t2504  GA106 [GeForce RTX 3060 Lite Hash Rate]\n" +
            "1002  Advanced Micro Devices, Inc. [AMD/ATI]\n" +
            "\t15bf  Phoenix1\n" +
            "\t163f  VanGogh [AMD Custom GPU 0405]\n" +
            "8086  Intel Corporation\n" +
            "\t56a0  DG2 [Arc A770]\n" +
            "C 03  Display controller\n" +
            "\t00  VGA compatible controller\n";
        Check(HardwareProbe.LookupPciName(pciIds, 0x10DE, 0x2504) == "GeForce RTX 3060 Lite Hash Rate", "bracket name");
        Check(HardwareProbe.LookupPciName(pciIds, 0x1002, 0x15BF) == "Phoenix1", "name without a bracket");
        Check(HardwareProbe.LookupPciName(pciIds, 0x8086, 0x56A0) == "Arc A770", "last vendor");
        Check(HardwareProbe.LookupPciName(pciIds, 0x10DE, 0x1462) is null, "a subsystem line is not a device");
        Check(HardwareProbe.LookupPciName(pciIds, 0x8086, 0x0000) is null, "unknown device stops at the classes");

        var smi = HardwareProbe.ParseNvidiaSmiLine("00000000:01:00.0, NVIDIA GeForce RTX 3060, 12288, 560.35.03");
        Check(smi is { BusId: "0000:01:00.0", Name: "NVIDIA GeForce RTX 3060", Driver: "560.35.03" } && smi.Value.MemoryBytes == 12 * GiB,
            "nvidia-smi line");
        Check(HardwareProbe.ParseNvidiaSmiLine("garbage") is null, "nvidia-smi garbage");
        Check(HardwareProbe.NormalizePciBusId("0000:0A:00.0") == HardwareProbe.NormalizePciBusId("00000000:0a:00.0"), "bus ids");

        const string xrandr =
            "Screen 0: minimum 320 x 200, current 4480 x 1440, maximum 16384 x 16384\n" +
            "HDMI-1 connected 1920x1080+0+0 (normal left inverted right x axis y axis) 527mm x 296mm\n" +
            "   1920x1080     60.00*+  50.00    59.94  \n" +
            "DP-1 connected primary 2560x1440+1920+0 (normal left inverted right x axis y axis) 597mm x 336mm\n" +
            "   2560x1440     59.95 +  143.97*   120.00  \n" +
            "   1920x1080     60.00  \n" +
            "DP-2 disconnected (normal left inverted right x axis y axis)\n";
        Check(HardwareProbe.ParseXrandr(xrandr) == new DisplayInfo(2560, 1440, 144), "xrandr primary output");
        Check(HardwareProbe.ParseXrandr(xrandr.Replace(" primary", "")) == new DisplayInfo(1920, 1080, 60), "xrandr first output");
        Check(HardwareProbe.ParseXrandr("Can't open display\n") is null, "no display");

        const string mountinfo =
            "22 1 259:2 / / rw,relatime shared:1 - ext4 /dev/nvme0n1p2 rw\n" +
            "35 22 8:17 / /mnt/games rw,relatime shared:2 - ext4 /dev/sdb1 rw\n" +
            "36 22 8:33 / /mnt/my\\040drive rw,relatime shared:3 - ext4 /dev/sdc1 rw\n";
        Check(HardwareProbe.FindMountDevice(mountinfo, "/mnt/games/Fable 2") == "8:17", "game on the second disk");
        Check(HardwareProbe.FindMountDevice(mountinfo, "/mnt/gamesx/Fable 2") == "259:2", "a prefix that is not a folder");
        Check(HardwareProbe.FindMountDevice(mountinfo, "/home/me/Fable 2") == "259:2", "root disk");
        Check(HardwareProbe.FindMountDevice(mountinfo, "/mnt/my drive/f2") == "8:33", "space in the mount point");
    }

    private static void Describe()
    {
        Check(HardwareProbe.FormatMemory(16 * GiB) == "16 GB" && HardwareProbe.FormatMemory(8_375_000_000) == "7.8 GB" &&
              HardwareProbe.FormatMemory(512UL << 20) == "512 MB", "memory sizes");
        Check(HardwareProbe.DescribeGpu(Dedicated, Text) ==
              "NVIDIA GeForce RTX 3060 Laptop GPU · Launcher_HwVram(6 GB) · Launcher_HwDriver(560.94) · Launcher_HwDiscrete", "dedicated GPU line");
        Check(!HardwareProbe.DescribeGpu(Integrated, Text).Contains("Launcher_HwVram"), "an iGPU's carve-out is not video memory");
        Check(HardwareProbe.DescribeCpu(new CpuInfo("i7", 20, 12, 8, 4, true, true), Text) == "i7 · Launcher_HwCoresHybrid(8|4|20)", "hybrid CPU");
        Check(HardwareProbe.DescribeCpu(new CpuInfo(null, 12, 6, null, null, true, true), Text) == "Launcher_HwCores(6|12)", "plain CPU");
        Check(HardwareProbe.DescribeCpu(new CpuInfo(null, null, null, null, null, false, false), Text) == "?", "unknown CPU");
        Check(HardwareProbe.DescribeDisplay(null, Text) == "?" && HardwareProbe.DescribeDrive(DriveKind.Unknown, Text) == "?", "unknowns show ?");

        string text = HardwareProbe.ToText(Report(true, GpuPreference.PowerSaving, Dedicated, Integrated), Text);
        Check(text.Contains("Launcher_HwGpu: Intel(R) UHD Graphics") && text.Contains("Launcher_HwOtherGpu: NVIDIA"),
            "copied details name the game's GPU");
        Check(text.Contains("[8086:9A68]") && text.Contains("FMA3 yes") && text.Contains("! Launcher_HwWarnPowerSaving"), "copied details");
    }

    /// <summary>Every Launcher_Hw* key the probe and the main window use has its English line.</summary>
    private static void LocaleKeys()
    {
        string? root = AppContext.BaseDirectory;
        while (root is not null && !(File.Exists(Path.Combine(root, "locales.txt")) && Directory.Exists(Path.Combine(root, "launcher"))))
            root = Path.GetDirectoryName(root.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
        Check(root is not null, "repository root not found");
        string locales = File.ReadAllText(Path.Combine(root!, "locales.txt"));
        string launcher = Path.Combine(root!, "launcher", "Fable2.Launcher");
        var used = new[] { "HardwareProbe.cs", "HardwareProbe.Windows.cs", "HardwareProbe.Linux.cs", "MainWindow.axaml.cs" }
            .SelectMany(file => Regex.Matches(File.ReadAllText(Path.Combine(launcher, file)), @"""(Launcher_Hw\w+)""").Select(m => m.Groups[1].Value))
            .ToHashSet();
        Check(used.Count >= 20, "expected the Launcher_Hw keys in the code");
        foreach (string key in used)
            Check(Regex.IsMatch(locales, @"^\[" + key + @"\]\r?\n\s+en = \S", RegexOptions.Multiline), $"{key} has no en line in locales.txt");
    }

    /// <summary>Whatever this machine is (a CI runner has no real GPU), the probe answers and does not throw.</summary>
    private static void Smoke()
    {
        string missing = Path.Combine(Path.GetTempPath(), "no-such-folder-" + Guid.NewGuid(), "fable_2.exe");
        HardwareReport report = HardwareProbe.Probe(missing, Path.GetDirectoryName(missing));
        Check(report.Os.Length > 0, "no OS description");
        Check(report.Cpu.Threads is null or > 0, "thread count");
        Check((report.GameGpu is null) == (report.Gpus.Count == 0), "game GPU");
        _ = HardwareProbe.ToText(report, Text);
        Console.WriteLine($"  this machine: {report.Gpus.Count} GPU(s), {report.Cpu.Threads} threads, drive {report.GameDrive}");
    }
}
