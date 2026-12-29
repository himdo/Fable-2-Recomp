using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using Microsoft.Win32;
using Microsoft.Win32.SafeHandles;

namespace Fable2Launcher;

// The Windows half of HardwareProbe. Everything here is plain P/Invoke or a COM
// call through the object's vtable (no WMI: it caps VRAM at 4 GB, and no COM
// interop types, so the file compiles unchanged on Linux and in the tests).
public static partial class HardwareProbe
{
    [SupportedOSPlatform("windows")]
    private static HardwareReport ProbeWindows(string os, string gameExecutable, string? gameRoot, bool avx2, bool fma3)
    {
        IReadOnlyList<GpuInfo> gpus = Safe(WindowsGpus, []);
        return new HardwareReport(os, true, gpus,
            Safe(() => WindowsGpuPreference(gameExecutable), GpuPreference.NotSet),
            Safe(() => WindowsCpu(avx2, fma3), new CpuInfo(null, null, null, null, null, avx2, fma3)),
            Safe<ulong?>(WindowsMemory, null),
            Safe<DisplayInfo?>(WindowsDisplay, null),
            gameRoot is null ? DriveKind.Unknown : Safe(() => WindowsDrive(gameRoot), DriveKind.Unknown),
            Safe(() => WindowsSteamDeck() || gpus.Any(IsSteamDeckGpu), false))
        {
            WindowsBuild = Environment.OSVersion.Version.Build,
        };
    }

    // ---- GPUs: DXGI, plus DXCore for "integrated" ----

    private static readonly Guid IID_IDXGIFactory1 = new("770aae78-f26f-4dba-a829-253c83d1b387");
    private static readonly Guid IID_IDXGIFactory6 = new("c1b6694f-ff09-44a9-b03c-77900a0a1d17");
    private static readonly Guid IID_IDXGIAdapter1 = new("29038f61-3839-4626-91fd-086879011a05");
    private static readonly Guid IID_IDXGIDevice = new("54ec77fa-1377-44e6-8c32-88fd5f44c84c");
    private static readonly Guid IID_IDXCoreAdapterFactory = new("78ee5945-c36e-4b13-a669-005dd11c0f06");
    private static readonly Guid IID_IDXCoreAdapter = new("f0db4c7f-fe5a-42a2-bd62-f2a6cf6fc83e");

    private const int DXGI_ERROR_NOT_FOUND = unchecked((int)0x887A0002);
    private const uint DXGI_ADAPTER_FLAG_SOFTWARE = 2;
    private const int DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE = 2;
    private const uint DXCoreAdapterProperty_IsIntegrated = 12;

    // vtable slots (IUnknown 0-2, IDXGIObject 3-6, then each interface in turn).
    private const int SlotRelease = 2;
    private const int SlotQueryInterface = 0;
    private const int SlotFactory1EnumAdapters1 = 12;
    private const int SlotFactory6EnumAdapterByGpuPreference = 29;
    private const int SlotAdapterCheckInterfaceSupport = 9;
    private const int SlotAdapter1GetDesc1 = 10;
    private const int SlotDXCoreFactoryGetAdapterByLuid = 4;
    private const int SlotDXCoreAdapterIsPropertySupported = 5;
    private const int SlotDXCoreAdapterGetProperty = 6;

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct DXGI_ADAPTER_DESC1
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)] public string Description;
        public uint VendorId, DeviceId, SubSysId, Revision;
        public nuint DedicatedVideoMemory, DedicatedSystemMemory, SharedSystemMemory;
        public Luid AdapterLuid;
        public uint Flags;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct Luid { public uint LowPart; public int HighPart; }

    [DllImport("dxgi.dll")]
    private static extern int CreateDXGIFactory1(in Guid riid, out IntPtr factory);

    [DllImport("dxcore.dll")]
    private static extern int DXCoreCreateAdapterFactory(in Guid riid, out IntPtr factory);

    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int QueryInterfaceFn(IntPtr self, in Guid riid, out IntPtr result);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate uint ReleaseFn(IntPtr self);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int EnumAdapters1Fn(IntPtr self, uint index, out IntPtr adapter);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int EnumAdapterByGpuPreferenceFn(IntPtr self, uint index, int preference, in Guid riid, out IntPtr adapter);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int GetDesc1Fn(IntPtr self, out DXGI_ADAPTER_DESC1 desc);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int CheckInterfaceSupportFn(IntPtr self, in Guid riid, out long umdVersion);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int GetAdapterByLuidFn(IntPtr self, in Luid luid, in Guid riid, out IntPtr adapter);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    [return: MarshalAs(UnmanagedType.U1)]
    private delegate bool IsPropertySupportedFn(IntPtr self, uint property);
    [UnmanagedFunctionPointer(CallingConvention.StdCall)]
    private delegate int GetPropertyFn(IntPtr self, uint property, nuint bufferSize, out byte value);

    private static T Method<T>(IntPtr comObject, int slot) where T : Delegate
    {
        IntPtr vtable = Marshal.ReadIntPtr(comObject);
        return Marshal.GetDelegateForFunctionPointer<T>(Marshal.ReadIntPtr(vtable, slot * IntPtr.Size));
    }

    private static void Release(IntPtr comObject)
    {
        if (comObject != IntPtr.Zero) Method<ReleaseFn>(comObject, SlotRelease)(comObject);
    }

    /// <summary>
    /// The hardware GPUs, fastest first: IDXGIFactory6's high-performance order
    /// (Windows 10 1803 and later), or the plain adapter order before that.
    /// The software rasterizer is left out.
    /// </summary>
    [SupportedOSPlatform("windows")]
    private static IReadOnlyList<GpuInfo> WindowsGpus()
    {
        var gpus = new List<GpuInfo>();
        if (CreateDXGIFactory1(IID_IDXGIFactory1, out IntPtr factory1) < 0) return gpus;
        IntPtr factory6 = IntPtr.Zero, dxcore = IntPtr.Zero;
        try
        {
            Method<QueryInterfaceFn>(factory1, SlotQueryInterface)(factory1, IID_IDXGIFactory6, out factory6);
            try { DXCoreCreateAdapterFactory(IID_IDXCoreAdapterFactory, out dxcore); }
            catch (DllNotFoundException) { }
            catch (EntryPointNotFoundException) { }

            for (uint index = 0; index < 16; index++)
            {
                IntPtr adapter;
                int hr = factory6 != IntPtr.Zero
                    ? Method<EnumAdapterByGpuPreferenceFn>(factory6, SlotFactory6EnumAdapterByGpuPreference)(
                        factory6, index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_IDXGIAdapter1, out adapter)
                    : Method<EnumAdapters1Fn>(factory1, SlotFactory1EnumAdapters1)(factory1, index, out adapter);
                if (hr == DXGI_ERROR_NOT_FOUND || hr < 0) break;
                try
                {
                    if (Method<GetDesc1Fn>(adapter, SlotAdapter1GetDesc1)(adapter, out DXGI_ADAPTER_DESC1 desc) < 0) continue;
                    if ((desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0) continue;
                    // Microsoft Basic Render Driver, when there is no real driver.
                    if (desc.VendorId == VendorMicrosoft && desc.DeviceId == 0x8C) continue;

                    string? driver = null;
                    if (Method<CheckInterfaceSupportFn>(adapter, SlotAdapterCheckInterfaceSupport)(adapter, IID_IDXGIDevice, out long umd) >= 0)
                    {
                        driver = FormatWindowsDriverVersion((ulong)umd);
                        if (desc.VendorId == VendorNvidia && NvidiaDriverVersion(driver) is string nvidia)
                            driver = nvidia;
                    }
                    string name = CleanName(desc.Description);
                    ulong dedicated = desc.DedicatedVideoMemory;
                    GpuKind kind = DXCoreIsIntegrated(dxcore, desc.AdapterLuid) switch
                    {
                        true => GpuKind.Integrated,
                        false => GpuKind.Discrete,
                        null => GuessGpuKind(desc.VendorId, dedicated, name),
                    };
                    gpus.Add(new GpuInfo(name, desc.VendorId, desc.DeviceId, dedicated, driver, kind));
                }
                finally { Release(adapter); }
            }
        }
        finally
        {
            Release(dxcore);
            Release(factory6);
            Release(factory1);
        }
        return gpus;
    }

    /// <summary>DXCore's own answer to "integrated?" (Windows 10 2004 and later); null when it has none.</summary>
    private static bool? DXCoreIsIntegrated(IntPtr dxcoreFactory, Luid luid)
    {
        if (dxcoreFactory == IntPtr.Zero) return null;
        if (Method<GetAdapterByLuidFn>(dxcoreFactory, SlotDXCoreFactoryGetAdapterByLuid)(
                dxcoreFactory, luid, IID_IDXCoreAdapter, out IntPtr adapter) < 0)
            return null;
        try
        {
            if (!Method<IsPropertySupportedFn>(adapter, SlotDXCoreAdapterIsPropertySupported)(adapter, DXCoreAdapterProperty_IsIntegrated))
                return null;
            if (Method<GetPropertyFn>(adapter, SlotDXCoreAdapterGetProperty)(adapter, DXCoreAdapterProperty_IsIntegrated, 1, out byte value) < 0)
                return null;
            return value != 0;
        }
        finally { Release(adapter); }
    }

    /// <summary>Windows' per-app graphics setting for the game; its key is the exe's full path.</summary>
    [SupportedOSPlatform("windows")]
    private static GpuPreference WindowsGpuPreference(string gameExecutable)
    {
        using RegistryKey? key = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\DirectX\UserGpuPreferences");
        if (key is null) return GpuPreference.NotSet;
        string full = Path.GetFullPath(gameExecutable);
        foreach (string name in key.GetValueNames())
            if (string.Equals(name, full, StringComparison.OrdinalIgnoreCase))
                return ParseUserGpuPreference(key.GetValue(name) as string);
        return GpuPreference.NotSet;
    }

    // ---- CPU: the same efficiency classes src/core/fable2_cpu_affinity.h reads ----

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GetSystemCpuSetInformation(IntPtr information, uint bufferLength, out uint returnedLength, IntPtr process, uint flags);

    [SupportedOSPlatform("windows")]
    private static CpuInfo WindowsCpu(bool avx2, bool fma3)
    {
        string? name = null;
        using (RegistryKey? key = Registry.LocalMachine.OpenSubKey(@"HARDWARE\DESCRIPTION\System\CentralProcessor\0"))
            if (key?.GetValue("ProcessorNameString") is string value && value.Trim().Length > 0)
                name = CleanName(value);

        GetSystemCpuSetInformation(IntPtr.Zero, 0, out uint length, IntPtr.Zero, 0);
        if (length == 0) return new CpuInfo(name, Environment.ProcessorCount, null, null, null, avx2, fma3);
        IntPtr buffer = Marshal.AllocHGlobal((int)length);
        try
        {
            if (!GetSystemCpuSetInformation(buffer, length, out length, IntPtr.Zero, 0))
                return new CpuInfo(name, Environment.ProcessorCount, null, null, null, avx2, fma3);
            // SYSTEM_CPU_SET_INFORMATION: Size (0), Type (4), then CpuSet: Id (8),
            // Group (12), LogicalProcessorIndex (14), CoreIndex (15),
            // LastLevelCacheIndex (16), NumaNodeIndex (17), EfficiencyClass (18).
            var coreClass = new Dictionary<(ushort Group, byte Core), byte>();
            int threads = 0;
            for (uint offset = 0; offset + 19 <= length;)
            {
                IntPtr entry = buffer + (int)offset;
                uint size = (uint)Marshal.ReadInt32(entry, 0);
                if (size == 0) break;
                if (Marshal.ReadInt32(entry, 4) == 0) // CpuSetInformation
                {
                    threads++;
                    var core = ((ushort)Marshal.ReadInt16(entry, 12), Marshal.ReadByte(entry, 15));
                    coreClass[core] = Marshal.ReadByte(entry, 18);
                }
                offset += size;
            }
            byte max = coreClass.Values.DefaultIfEmpty().Max(), min = coreClass.Values.DefaultIfEmpty().Min();
            int? performance = null, efficiency = null;
            if (max != min)
            {
                performance = coreClass.Values.Count(value => value == max);
                efficiency = coreClass.Count - performance;
            }
            return new CpuInfo(name, threads, coreClass.Count, performance, efficiency, avx2, fma3);
        }
        finally { Marshal.FreeHGlobal(buffer); }
    }

    // ---- Memory ----

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GetPhysicallyInstalledSystemMemory(out ulong totalMemoryInKilobytes);

    [StructLayout(LayoutKind.Sequential)]
    private struct MEMORYSTATUSEX
    {
        public uint dwLength, dwMemoryLoad;
        public ulong ullTotalPhys, ullAvailPhys, ullTotalPageFile, ullAvailPageFile, ullTotalVirtual, ullAvailVirtual, ullAvailExtendedVirtual;
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GlobalMemoryStatusEx(ref MEMORYSTATUSEX buffer);

    /// <summary>The installed memory (16 GB, not the 15.8 GB Windows can use), else what Windows can use.</summary>
    private static ulong? WindowsMemory()
    {
        if (GetPhysicallyInstalledSystemMemory(out ulong kilobytes) && kilobytes > 0) return kilobytes * 1024;
        var status = new MEMORYSTATUSEX { dwLength = (uint)Marshal.SizeOf<MEMORYSTATUSEX>() };
        return GlobalMemoryStatusEx(ref status) ? status.ullTotalPhys : null;
    }

    // ---- Display: the main display's current mode ----

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct DEVMODEW
    {
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string dmDeviceName;
        public ushort dmSpecVersion, dmDriverVersion, dmSize, dmDriverExtra;
        public uint dmFields;
        public int dmPositionX, dmPositionY;
        public uint dmDisplayOrientation, dmDisplayFixedOutput;
        public short dmColor, dmDuplex, dmYResolution, dmTTOption, dmCollate;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string dmFormName;
        public ushort dmLogPixels;
        public uint dmBitsPerPel, dmPelsWidth, dmPelsHeight, dmDisplayFlags, dmDisplayFrequency;
        public uint dmICMMethod, dmICMIntent, dmMediaType, dmDitherType, dmReserved1, dmReserved2, dmPanningWidth, dmPanningHeight;
    }

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern bool EnumDisplaySettingsW(string? deviceName, int modeNum, ref DEVMODEW devMode);

    private static DisplayInfo? WindowsDisplay()
    {
        var mode = new DEVMODEW { dmDeviceName = "", dmFormName = "", dmSize = (ushort)Marshal.SizeOf<DEVMODEW>() };
        const int ENUM_CURRENT_SETTINGS = -1;
        if (!EnumDisplaySettingsW(null, ENUM_CURRENT_SETTINGS, ref mode) || mode.dmPelsWidth == 0) return null;
        // 0 and 1 mean "the hardware's default rate", which says nothing.
        if (mode.dmDisplayFrequency <= 1) return null;
        return new DisplayInfo((int)mode.dmPelsWidth, (int)mode.dmPelsHeight, (int)mode.dmDisplayFrequency);
    }

    // ---- Game drive: does it incur a seek penalty (a spinning disk)? ----

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool GetVolumePathNameW(string fileName, [Out] char[] volumePathName, uint bufferLength);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern SafeFileHandle CreateFileW(string fileName, uint desiredAccess, uint shareMode, IntPtr securityAttributes,
        uint creationDisposition, uint flagsAndAttributes, IntPtr templateFile);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool DeviceIoControl(SafeFileHandle device, uint ioControlCode, in StoragePropertyQuery inBuffer, uint inBufferSize,
        out DeviceSeekPenaltyDescriptor outBuffer, uint outBufferSize, out uint bytesReturned, IntPtr overlapped);

    [StructLayout(LayoutKind.Sequential)]
    private struct StoragePropertyQuery { public int PropertyId, QueryType; public int AdditionalParameters; }

    [StructLayout(LayoutKind.Sequential)]
    private struct DeviceSeekPenaltyDescriptor { public uint Version, Size; [MarshalAs(UnmanagedType.U1)] public bool IncursSeekPenalty; }

    [SupportedOSPlatform("windows")]
    private static DriveKind WindowsDrive(string path)
    {
        var volume = new char[512];
        if (!GetVolumePathNameW(Path.GetFullPath(path), volume, (uint)volume.Length)) return DriveKind.Unknown;
        string root = new string(volume).TrimEnd('\0').TrimEnd('\\');
        // A drive letter only: network shares and mounted folders stay unknown.
        if (root.Length != 2 || root[1] != ':') return DriveKind.Unknown;

        const uint FILE_SHARE_READ_WRITE = 3, OPEN_EXISTING = 3;
        // No access rights asked: the property query needs none, and so no administrator.
        using SafeFileHandle device = CreateFileW(@"\\.\" + root, 0, FILE_SHARE_READ_WRITE, IntPtr.Zero, OPEN_EXISTING, 0, IntPtr.Zero);
        if (device.IsInvalid) return DriveKind.Unknown;
        const uint IOCTL_STORAGE_QUERY_PROPERTY = 0x002D1400;
        const int StorageDeviceSeekPenaltyProperty = 7, PropertyStandardQuery = 0;
        var query = new StoragePropertyQuery { PropertyId = StorageDeviceSeekPenaltyProperty, QueryType = PropertyStandardQuery };
        if (!DeviceIoControl(device, IOCTL_STORAGE_QUERY_PROPERTY, query, (uint)Marshal.SizeOf<StoragePropertyQuery>(),
                out DeviceSeekPenaltyDescriptor result, (uint)Marshal.SizeOf<DeviceSeekPenaltyDescriptor>(), out uint returned, IntPtr.Zero) ||
            returned < 9)
            return DriveKind.Unknown;
        return result.IncursSeekPenalty ? DriveKind.Hdd : DriveKind.Ssd;
    }

    // ---- Steam Deck running Windows ----

    [SupportedOSPlatform("windows")]
    private static bool WindowsSteamDeck()
    {
        using RegistryKey? bios = Registry.LocalMachine.OpenSubKey(@"HARDWARE\DESCRIPTION\System\BIOS");
        return IsSteamDeckDmi(bios?.GetValue("SystemManufacturer") as string, bios?.GetValue("SystemProductName") as string);
    }
}
