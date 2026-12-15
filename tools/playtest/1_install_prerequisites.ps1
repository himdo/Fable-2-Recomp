# Installs everything needed to build Fable 2 Recompiled from source.
# Safe to run more than once: anything already installed is skipped.
# Started by "1_install_prerequisites.cmd" (double-click that file, not this one).

$ErrorActionPreference = 'Stop'

function Say($text, $color = 'Cyan') { Write-Host ""; Write-Host $text -ForegroundColor $color }

function Stop-WithError($text) {
    Say "PROBLEM: $text" 'Red'
    Say "Take a screenshot of this window and send it back. Press Enter to close." 'Yellow'
    [void][Console]::ReadLine()
    exit 1
}

# Run elevated, so Windows only asks for permission once.
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Say "Asking Windows for permission to install. Click Yes on the next popup."
    Start-Process powershell.exe -Verb RunAs -ArgumentList @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"")
    exit 0
}

if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
    Stop-WithError "winget is missing. Open the Microsoft Store, search for 'App Installer', install or update it, then run this script again."
}

# Id, friendly name, extra winget arguments
$packages = @(
    @('Git.Git',                  'Git (downloads the code)',          @()),
    @('Kitware.CMake',            'CMake (build tool)',                @()),
    @('Ninja-build.Ninja',        'Ninja (build tool)',                @()),
    @('LLVM.LLVM',                'LLVM / Clang (C++ compiler)',       @()),
    @('Python.Python.3.13',       'Python 3.13',                       @()),
    @('Microsoft.DotNet.SDK.8',   '.NET 8 SDK (builds the launcher)',  @()),
    @('Microsoft.VisualStudio.2022.BuildTools', 'Visual Studio Build Tools (Windows SDK and C++ libraries, the biggest download)',
        @('--override', '--wait --passive --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended'))
)

# True if any Visual Studio (Build Tools 2022, a newer one, or the full IDE) has the C++
# tools the build uses. The same check as step 2.
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
function Test-VcTools {
    if (-not (Test-Path $vswhere)) { return $false }
    $found = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    return [bool]$found
}

$step = 0
foreach ($p in $packages) {
    $step++
    $id, $name, $extra = $p
    Say "[$step/$($packages.Count)] $name"
    if ($id -like 'Microsoft.VisualStudio.*.BuildTools' -and (Test-VcTools)) {
        Write-Host "    A Visual Studio with the C++ tools is already installed, skipping." -ForegroundColor Green
        continue
    }
    $null = winget list --id $id --exact --accept-source-agreements 2>$null
    if ($LASTEXITCODE -eq 0) {
        Write-Host "    Already installed, skipping." -ForegroundColor Green
        continue
    }
    $wingetArgs = @('install', '--id', $id, '--exact', '--source', 'winget',
                    '--accept-package-agreements', '--accept-source-agreements', '--silent') + $extra
    & winget @wingetArgs
    # 0 = installed; 3010 = installed, restart needed;
    # -1978335189 / -1978335135 = already installed or nothing newer
    if (@(0, 3010, -1978335189, -1978335135) -notcontains $LASTEXITCODE) {
        Stop-WithError "Installing $name failed (code $LASTEXITCODE)."
    }
    Write-Host "    Done." -ForegroundColor Green
}

# Pick up the new PATH entries without logging out.
$env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')

# True if some dotnet.exe has a .NET SDK 8 or newer. winget can report the SDK as installed
# when only the .NET runtime works (from other apps), so check what dotnet itself sees.
function Test-DotNetSdk {
    $candidates = @((Join-Path $env:ProgramFiles 'dotnet\dotnet.exe')) +
                  @(Get-Command dotnet -All -CommandType Application -ErrorAction SilentlyContinue | ForEach-Object { $_.Source })
    foreach ($exe in ($candidates | Select-Object -Unique)) {
        if (-not (Test-Path $exe)) { continue }
        $sdks = @(& $exe --list-sdks 2>$null)
        if ($sdks | Where-Object { $_ -match '^(\d+)\.' -and [int]$Matches[1] -ge 8 }) { return $true }
    }
    return $false
}

Say "[check] .NET 8 SDK"
if (Test-DotNetSdk) {
    Write-Host "    Found." -ForegroundColor Green
} else {
    Write-Host "    Not found, reinstalling it..." -ForegroundColor Yellow
    & winget install --id Microsoft.DotNet.SDK.8 --exact --source winget --architecture x64 --force `
        --accept-package-agreements --accept-source-agreements --silent
    $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
    if (-not (Test-DotNetSdk)) {
        Stop-WithError "The .NET 8 SDK still cannot be found. Install the 'SDK 8.0' x64 Windows installer from https://dotnet.microsoft.com/download/dotnet/8.0 by hand, restart the PC, then run step 2."
    }
    Write-Host "    Done." -ForegroundColor Green
}

# winget reports Build Tools as installed even when its C++ part is missing (another app
# can install Build Tools without it), and the build needs that part.
Say "[check] C++ part of Visual Studio Build Tools"
if (Test-VcTools) {
    Write-Host "    Found." -ForegroundColor Green
} else {
    Write-Host "    Missing, adding it (another large download)..." -ForegroundColor Yellow
    $buildTools = if (Test-Path $vswhere) { & $vswhere -latest -products Microsoft.VisualStudio.Product.BuildTools -property installationPath }
    $setup = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\setup.exe'
    if (-not $buildTools -or -not (Test-Path $setup)) {
        Stop-WithError "Visual Studio Build Tools could not be found after installing them. Restart the PC and run this script again."
    }
    $proc = Start-Process -FilePath $setup -Wait -PassThru -ArgumentList @(
        'modify', '--installPath', "`"$buildTools`"",
        '--add', 'Microsoft.VisualStudio.Workload.VCTools', '--includeRecommended', '--passive', '--norestart')
    # 0 = done; 3010 = done, restart needed
    if (@(0, 3010) -notcontains $proc.ExitCode -or -not (Test-VcTools)) {
        Stop-WithError "Adding the C++ part failed (code $($proc.ExitCode)). Open 'Visual Studio Installer', click Modify on Build Tools, tick 'Desktop development with C++', click Modify, then run this script again."
    }
    Write-Host "    Done." -ForegroundColor Green
}

# The build needs LLVM 22 or newer; older ones fail with error STL1000. winget skips LLVM
# when any version is installed, so check the version. build.cmd uses the clang++ on PATH
# first, else the default install, so check that same one.
$MinLlvm = 22
function Get-Clang {
    $exe = Get-Command clang++ -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1 | ForEach-Object { $_.Source }
    if (-not $exe) { $exe = 'C:\Program Files\LLVM\bin\clang++.exe' }
    $major = 0
    if (Test-Path $exe) {
        $text = (& $exe --version 2>$null) -join "`n"
        if ($text -match 'clang version (\d+)') { $major = [int]$Matches[1] }
    }
    return [pscustomobject]@{ Path = $exe; Major = $major }
}

Say "[check] LLVM $MinLlvm or newer"
$clang = Get-Clang
if ($clang.Major -ge $MinLlvm) {
    Write-Host "    Found LLVM $($clang.Major)." -ForegroundColor Green
} else {
    Write-Host "    Found LLVM $($clang.Major) at $($clang.Path), updating it..." -ForegroundColor Yellow
    & winget upgrade --id LLVM.LLVM --exact --source winget --accept-package-agreements --accept-source-agreements --silent
    $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
    $clang = Get-Clang
    if ($clang.Major -lt $MinLlvm) {
        Stop-WithError "LLVM $MinLlvm or newer is needed, but $($clang.Path) is version $($clang.Major). Uninstall that LLVM in Settings > Apps (or remove it from PATH), then run this script again."
    }
    Write-Host "    Done, LLVM $($clang.Major)." -ForegroundColor Green
}

Say "[extra] Python package 'pefile'"
$py = Get-Command py -ErrorAction SilentlyContinue
if ($py) { & py -3 -m pip install --upgrade --quiet pefile }
else     { & python -m pip install --upgrade --quiet pefile }
if ($LASTEXITCODE -ne 0) { Stop-WithError "Installing the Python package 'pefile' failed." }
Write-Host "    Done." -ForegroundColor Green

Say "All prerequisites are installed. Restart the PC, then double-click '2_build_and_install_the_game.cmd'." 'Green'
Say "Press Enter to close this window." 'Yellow'
[void][Console]::ReadLine()
