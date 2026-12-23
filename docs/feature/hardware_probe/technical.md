# Hardware probe ("Your PC"): technical notes

**Status:** no commit yet (branch `feature/hardware-probe`) · **Commits:** — · **Last checked against:** 86c7d0b

Phase 2a of the performance project (`docs/feature/performance_settings/`, on branch `feature/performance-research`). The recommended settings that replace Quick Presets (Phase 2b) need to know the machine; this PR adds that knowledge and shows it, and changes no setting.

## Goal

- Find out, in the launcher and on Windows and Linux, what the game will run on: the GPUs and which one the game uses, the CPU (with performance and efficiency cores), memory, the main display's mode, whether the game folder is on an SSD or a hard disk, and whether this is a Steam Deck.
- Show it in a "Your PC" panel, with a Copy details button for bug reports.
- Warn about the two configurations known to hurt: a hybrid laptop where Windows is told to run `fable_2.exe` on the power-saving GPU, and a machine with only built-in graphics (`docs/fix/integrated_graphics_crash/`).
- Unknown values show "?". An unknown is never a warning.

## Design

### Files

| File | What |
| --- | --- |
| `launcher/Fable2.Launcher/HardwareProbe.cs` | The report records (`HardwareReport`, `GpuInfo`, `CpuInfo`, `DisplayInfo`), the rules (`ChooseGameGpu`, `GuessGpuKind`, `WarningKeys`), every parser, and the text formatting. Platform-neutral and unit-tested |
| `launcher/Fable2.Launcher/HardwareProbe.Windows.cs` | P/Invoke and COM-vtable calls. No WMI, which caps VRAM at 4 GB, and no COM interop types, so it compiles on Linux and in the `net8.0` test project |
| `launcher/Fable2.Launcher/HardwareProbe.Linux.cs` | sysfs, `/proc`, `pci.ids`; `nvidia-smi` and `xrandr` when installed (2 s timeout each) |
| `MainWindow.axaml(.cs)` | The panel under "Effective quality"; `ProbeHardwareAsync` runs on `Loaded`, off the UI thread, alongside the update check |

`HardwareProbe.Probe(gameExecutable, gameRoot)` never throws. Each part runs inside `Safe(...)`, so a failing call only leaves its value unknown.

### Windows sources

| Value | Source |
| --- | --- |
| GPUs, fastest first | `CreateDXGIFactory1` → `IDXGIFactory6::EnumAdapterByGpuPreference(HIGH_PERFORMANCE)`, or `IDXGIFactory1::EnumAdapters1` before Windows 10 1803. Software adapters and the Microsoft Basic Render Driver are skipped |
| Name, vendor/device, VRAM | `IDXGIAdapter1::GetDesc1` (64-bit `DedicatedVideoMemory`) |
| Driver version | `IDXGIAdapter::CheckInterfaceSupport(IID_IDXGIDevice)` (the UMD version). NVIDIA versions are shown NVIDIA's way: 32.0.15.6094 → 560.94 |
| Integrated or dedicated | DXCore: `IDXCoreAdapterFactory::GetAdapterByLuid` → `IDXCoreAdapter::GetProperty(IsIntegrated)` (Windows 10 2004+). Without DXCore, `GuessGpuKind` is used instead |
| Per-app GPU setting | `HKCU\Software\Microsoft\DirectX\UserGpuPreferences`, value named by the exe's full path, data `GpuPreference=0/1/2;` |
| CPU name | `HKLM\HARDWARE\DESCRIPTION\System\CentralProcessor\0\ProcessorNameString` |
| Cores, threads, P/E | `GetSystemCpuSetInformation`: distinct `(Group, CoreIndex)` are cores, and the highest `EfficiencyClass` marks performance cores. This is the same API `src/core/fable2_cpu_affinity.h` (`[perf] prefer_performance_cores`) uses, so the panel and the game agree |
| Memory | `GetPhysicallyInstalledSystemMemory` (16 GB, not the 15.8 GB usable); `GlobalMemoryStatusEx` as a fallback |
| Display | `EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS)`: the main display |
| SSD/HDD | `GetVolumePathNameW` on the game folder → `\\.\X:` opened with no access rights → `IOCTL_STORAGE_QUERY_PROPERTY(StorageDeviceSeekPenaltyProperty)`. No administrator needed. Network shares and mounted folders stay unknown |
| Steam Deck | `HKLM\HARDWARE\DESCRIPTION\System\BIOS` maker `Valve` and product `Jupiter` or `Galileo`, or the APU's device id (1002:163F or 1002:1435) |
| AVX2/FMA3 | `System.Runtime.Intrinsics.X86` (shown only in Copy details) |

### Linux sources

| Value | Source |
| --- | --- |
| GPUs | `/sys/class/drm/cardN/device/{vendor,device}`, with the PCI address from the device link. Dedicated GPUs are listed first |
| Name | `pci.ids` (`/usr/share/hwdata`, `/usr/share/misc` or `/usr/share`); the bracketed product name is kept ("GA106 [GeForce RTX 3060]" → "GeForce RTX 3060") |
| VRAM | amdgpu `mem_info_vram_total`; NVIDIA from `nvidia-smi` |
| Driver | NVIDIA only: `nvidia-smi`, else `/sys/module/nvidia/version` |
| Kind | `GuessGpuKind` |
| CPU | `/proc/cpuinfo` model name; cores are the distinct `thread_siblings_list` sets of online CPUs; P/E cores from `/sys/devices/cpu_core/cpus` and `/sys/devices/cpu_atom/cpus` (Intel hybrid) |
| Memory | `/proc/meminfo` `MemTotal` |
| Display | `xrandr --current`, using the primary output's current mode (`*`) or else the first connected one. Pure Wayland without XWayland gives "?" |
| SSD/HDD | `/proc/self/mountinfo` (longest mount-point prefix) → `/sys/dev/block/MAJ:MIN` → `queue/rotational`, or the parent disk's for a partition. Btrfs subvolumes (anonymous device 0:N) stay unknown |
| Steam Deck | `SteamDeck=1` (SteamOS), or DMI `sys_vendor`/`product_name` |

### Which GPU the game uses

**Verified** in the code:

- The D3D12 provider takes the first hardware adapter from `IDXGIFactory::EnumAdapters1` (`thirdparty/rexglue-sdk/src/ui/d3d12/d3d12_provider.cpp`, unless the `d3d12_adapter` cvar says otherwise).
- The Vulkan provider takes the first physical device unless the feature scores differ (`vulkan_provider.cpp`, cvar `vulkan_device`).
- `fable_2.exe` exports `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance` (`src/main.cpp`; also the SDK's `graphics_system.cpp`). That is the fix from #55 in `docs/fix/integrated_graphics_crash/`.

**Inference:** on Windows the game gets the fast GPU, so `ChooseGameGpu` picks the first in high-performance order. The exception is a per-app setting of power saving, which overrides the exports; then it picks the integrated GPU and the panel warns. On Linux nothing tells the game which device to use, and the loader often lists the integrated GPU first. So a hybrid Linux machine gets a hint (prime-run / `DRI_PRIME=1`) rather than a claim.

### Integrated or dedicated without DXCore

`GuessGpuKind(vendor, dedicatedBytes, name)`:

- **NVIDIA:** always dedicated.
- **Intel:** dedicated only for an Arc A or B model number ("Arc A770", "Arc(TM) B580") or at least 4 GB of dedicated memory. The Meteor Lake "Arc Graphics" with no model number is integrated.
- **AMD:** under 2 GB of dedicated memory is integrated.
  - Otherwise `RX`/`Pro`/`VII`/`R9`/`FirePro`/`Instinct` in the name means dedicated.
  - `NNNM`/`NNNNS`, "Custom GPU", a trailing "Graphics" or "Vega N" means integrated (780M, 8060S, the Steam Deck). This holds even with a large UMA carve-out.
  - Any other name is dedicated if the memory is known, else unknown.
- **Other vendors:** unknown.

The test table in `HardwareProbeTests.Rules` covers each case.

### Warnings (`HardwareReport.WarningKeys`)

| Key | When |
| --- | --- |
| `Launcher_HwWarnPowerSaving` | Windows, hybrid graphics, and the per-app setting for `fable_2.exe` is power saving |
| `Launcher_HwWarnHybridLinux` | Linux with hybrid graphics |
| `Launcher_HwWarnIntegratedOnly` | Every GPU found is integrated, and it is not a Steam Deck |

## What changed

- New: `launcher/Fable2.Launcher/HardwareProbe.cs`, `HardwareProbe.Windows.cs`, `HardwareProbe.Linux.cs`.
- `launcher/Fable2.Launcher/MainWindow.axaml`: the "Your PC" panel. `MainWindow.axaml.cs`: `ProbeHardwareAsync`, `RenderHardware`, `AddHardwareRow`, `YourPcCopyClicked`, and the localized title and button text in `RefreshLocalizedText`.
- `locales.txt`: 26 `Launcher_Hw*` keys, English only.
- `tests/Fable2.Launcher.ConfigTests/HardwareProbeTests.cs`, linked into the test project and run from `Program.cs`.
- Functions named in the manifest: none. No game code is touched.

## Verification

- **Baseline before the change** (master 86c7d0b):
  - `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release`: all passed.
  - `python -m pytest`: 750 passed, 1 skipped, 15 xfailed.
  - `tests\run_native_tests.cmd`: all passed.
- **After the change:**
  - The same three commands give the same results, plus the new "Hardware probe" line.
  - `HardwareProbeTests` covers:
    - the game-GPU choice and every warning;
    - the GPU-kind table;
    - the user GPU preference format and the NVIDIA version;
    - CPU lists, sibling counting on an i7-12700 layout and a Ryzen layout, cpuinfo and meminfo;
    - `pci.ids` lookup, including subsystem lines and the class section;
    - `nvidia-smi` lines, two-output `xrandr`, and `mountinfo` (including `\040`);
    - the display text;
    - that every `Launcher_Hw*` key used in code has an English line.
  - A smoke test runs the real probe on the test machine.
- **On a Windows 11 desktop** (GTX 1080 Ti, i5-8600K, 32 GB, 3440×1440 at 60 Hz, SSD), the probe took 50–70 ms.
  - Every value matched the machine, the driver showed as 582.78, and DXCore answered `IsIntegrated = 0`. This was checked with a probe build that logs the DXCore call.
  - The registry key's format (`Name=value;`) was read on the same PC.
- **Off-screen render** (Avalonia.Headless) of the real main window:
  - with this PC's report;
  - with a made-up hybrid laptop set to power saving, to check the warning and wrapping at 1100 px.
- `dotnet build -r linux-x64` of the launcher succeeds with no new warnings.

## Not tested

- A real hybrid laptop, the power-saving registry value read for real, and the DXCore `true` answer.
- The DXGI fallback for Windows before 1803 and the `GuessGpuKind` path on Windows without DXCore.
- **Any Linux machine:** sysfs, pci.ids, nvidia-smi, xrandr, mountinfo and the Steam Deck. Only the parsers are tested, on samples.
- Windows on a Steam Deck.
- A game folder on a hard disk (the IOCTL path for `IncursSeekPenalty = true`).
- Clicking through the launcher by hand (the panel was checked in off-screen renders).

## Follow-ups

- **Phase 2b:** `presets.json` and the picker use `HardwareReport`.
  - Integrated graphics caps the preset at Low with 1x scale.
  - A hybrid CPU turns on `prefer_performance_cores`.
  - A hard disk with ≥16 GB of RAM turns on `preload_game_data`.
  - The refresh rate sets the frame limit.
- Ask Linux and Steam Deck testers for their Copy details text, and add their formats to the tests.
- The performance session log (`feature/perf-session-log`) records only the GPU vendor on D3D12. The launcher's card name could be shown with a session.
