# Asks which branch of Fable 2 Recompiled to test, downloads its newest commit, builds it
# and puts a ready-to-play copy in %USERPROFILE%\Fable2Playtest\Fable 2, with a desktop
# shortcut. Run "1_install_prerequisites.cmd" first. Safe to run again, on the same or
# another branch: only what changed is rebuilt. Saves and game files are kept.
# Started by "2_build_and_install_the_game.cmd" (double-click that file, not this one).

$ErrorActionPreference = 'Continue'

$RepoUrl = 'https://github.com/himdo/Fable-2-Recomp.git'
$Work    = Join-Path $env:USERPROFILE 'Fable2Playtest'
$Source  = Join-Path $Work 'source'
$Play    = Join-Path $Work 'Fable 2'
$Log     = Join-Path $Work 'build-log.txt'

function Say($text, $color = 'Cyan') { Write-Host ""; Write-Host $text -ForegroundColor $color }

function Stop-WithError($text) {
    Say "PROBLEM: $text" 'Red'
    Say "Send back a screenshot of this window and the file $Log (if it exists). Press Enter to close." 'Yellow'
    [void][Console]::ReadLine()
    exit 1
}

function Need($command, $what) {
    if (-not (Get-Command $command -ErrorAction SilentlyContinue)) {
        Stop-WithError "$what is not installed. Run '1_install_prerequisites.cmd' first, restart the PC, then try again."
    }
}

# Pick up PATH changes from the installer without logging out.
$env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
New-Item -ItemType Directory -Force $Work | Out-Null

# Finds a dotnet.exe that has a .NET SDK 8 or newer, not just the runtime. Many PCs have
# the runtime from other apps, and a 32-bit dotnet earlier on PATH hides the 64-bit SDK.
function Find-DotNetSdk {
    $candidates = @((Join-Path $env:ProgramFiles 'dotnet\dotnet.exe')) +
                  @(Get-Command dotnet -All -CommandType Application -ErrorAction SilentlyContinue | ForEach-Object { $_.Source })
    foreach ($exe in ($candidates | Select-Object -Unique)) {
        if (-not (Test-Path $exe)) { continue }
        $sdks = @(& $exe --list-sdks 2>$null)
        if ($sdks | Where-Object { $_ -match '^(\d+)\.' -and [int]$Matches[1] -ge 8 }) { return $exe }
    }
    return $null
}

Say "Checking the tools from step 1..."
Need git    'Git'
Need cmake  'CMake'
$dotnet = Find-DotNetSdk
if (-not $dotnet) {
    Stop-WithError "The .NET 8 SDK is not installed (the .NET runtime alone is not enough). Run '1_install_prerequisites.cmd' again, restart the PC, then try again."
}
# Put that dotnet first so the disc reader and launcher builds use it.
$dotnetDir = Split-Path $dotnet
$env:Path = "$dotnetDir;$env:Path"

# Python: use the real install, not the Microsoft Store shortcut.
$python = $null
if (Get-Command py -ErrorAction SilentlyContinue) { $python = (& py -3 -c "import sys; print(sys.executable)" 2>$null) }
if (-not $python -and (Get-Command python -ErrorAction SilentlyContinue)) { $python = (& python -c "import sys; print(sys.executable)" 2>$null) }
if (-not $python -or -not (Test-Path $python)) { Stop-WithError "Python is not installed. Run step 1 first." }
$pythonDir = Split-Path $python
& $python -c "import pefile" 2>$null
if ($LASTEXITCODE -ne 0) {
    & $python -m pip install --user --quiet pefile
    if ($LASTEXITCODE -ne 0) { Stop-WithError "Could not install the Python package 'pefile'." }
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { Stop-WithError "Visual Studio Build Tools are not installed. Run step 1 first." }
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vcvars = if ($vsPath) { Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat' }
if (-not $vcvars -or -not (Test-Path $vcvars)) { Stop-WithError "The C++ part of Visual Studio Build Tools is missing. Run step 1 again." }
# The build needs LLVM 22 or newer (older ones fail with error STL1000). build.cmd uses the
# clang++ on PATH first, else the default install, so check that same one.
$MinLlvm = 22
$clangExe = Get-Command clang++ -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1 | ForEach-Object { $_.Source }
if (-not $clangExe) { $clangExe = 'C:\Program Files\LLVM\bin\clang++.exe' }
if (-not (Test-Path $clangExe)) { Stop-WithError "LLVM is not installed. Run step 1 first." }
$clangMajor = 0
if (((& $clangExe --version 2>$null) -join "`n") -match 'clang version (\d+)') { $clangMajor = [int]$Matches[1] }
if ($clangMajor -lt $MinLlvm) {
    Stop-WithError "LLVM $MinLlvm or newer is needed, but $clangExe is version $clangMajor. Run step 1 again, which updates it."
}
Write-Host "    All tools found." -ForegroundColor Green

# --- Get the code --------------------------------------------------------------
if (-not (Test-Path (Join-Path $Source '.git'))) {
    Say "Downloading the code (first time only, a few minutes)..."
    & git clone $RepoUrl $Source
    if ($LASTEXITCODE -ne 0) { Stop-WithError "Downloading the code failed. Check the internet connection and try again." }
} else {
    Say "Checking GitHub for new changes..."
    & git -C $Source fetch --tags --prune origin
    if ($LASTEXITCODE -ne 0) { Stop-WithError "Updating the code failed. Check the internet connection and try again." }
}

# --- Choose the branch -----------------------------------------------------------
# Each branch is one version of the game, usually one feature being worked on.
$LastBranchNote = Join-Path $Work 'last-branch.txt'
$lastBranch = if (Test-Path $LastBranchNote) { Get-Content $LastBranchNote -TotalCount 1 } else { '' }
$branches = @(& git -C $Source for-each-ref refs/remotes/origin --sort=-committerdate `
    --format='%(refname:lstrip=3)|%(committerdate:short)|%(subject)' |
    Where-Object { $_ -and -not $_.StartsWith('HEAD|') } |
    ForEach-Object {
        $name, $date, $subject = $_ -split '\|', 3
        [pscustomobject]@{
            'Branch'        = $name
            'Last change'   = $date
            'Latest change' = $subject
            'You built'     = if ($name -eq $lastBranch) { 'last time' } else { '' }
        }
    })
if ($branches.Count -eq 0) { Stop-WithError "Could not list the branches." }

Say "Choose the branch you were asked to test in the window that opens, then click OK."
$choice = $null
try {
    $choice = $branches | Out-GridView -Title 'Which branch do you want to build? (type part of its name in Filter)' -OutputMode Single
} catch {
    # No list window available: fall back to a numbered list.
    for ($i = 0; $i -lt $branches.Count; $i++) {
        Write-Host ("  {0,2}. {1}  ({2})" -f ($i + 1), $branches[$i].Branch, $branches[$i].'Last change')
    }
    $number = Read-Host 'Type the number of the branch and press Enter'
    if ($number -match '^\d+$' -and [int]$number -ge 1 -and [int]$number -le $branches.Count) {
        $choice = $branches[[int]$number - 1]
    }
}
if (-not $choice) { Stop-WithError "No branch was chosen." }
$Branch = $choice.Branch
Set-Content -Path $LastBranchNote -Value $Branch

Say "Switching to $Branch..."
# This folder is only used by this script, so it is always reset to match GitHub exactly.
& git -C $Source checkout --force -B $Branch "origin/$Branch"
if ($LASTEXITCODE -ne 0) { Stop-WithError "Switching to $Branch failed." }
& git -C $Source submodule update --init thirdparty/rexglue-sdk
if ($LASTEXITCODE -ne 0) { Stop-WithError "Downloading the SDK failed. Check the internet connection and try again." }
$commit = (& git -C $Source log -1 --format='%h %s')
Write-Host "    Building: $commit" -ForegroundColor Green

# --- Disc image helpers ----------------------------------------------------------
$IsoNote   = Join-Path $Work 'iso-path.txt'
$extractor = Join-Path $Source 'out\tooling\x360extract\x360extract.exe'

# Asks for the .iso once and remembers it for later runs.
function Get-Iso {
    if (Test-Path $IsoNote) {
        $saved = (Get-Content $IsoNote -TotalCount 1)
        if ($saved -and (Test-Path $saved)) { return $saved }
    }
    Say "Choose your Fable 2 disc image (.iso) in the window that opens."
    Add-Type -AssemblyName System.Windows.Forms
    $dialog = New-Object System.Windows.Forms.OpenFileDialog
    $dialog.Title  = 'Choose your Fable 2 disc image'
    $dialog.Filter = 'Disc images (*.iso)|*.iso|All files (*.*)|*.*'
    if ($dialog.ShowDialog() -ne [System.Windows.Forms.DialogResult]::OK) { Stop-WithError "No disc image was chosen." }
    Set-Content -Path $IsoNote -Value $dialog.FileName
    return $dialog.FileName
}

function Get-Extractor {
    if (-not (Test-Path $extractor)) {
        Write-Host "    Building the disc reader (first time only)..."
        & cmd.exe /d /c (Join-Path $Source 'tools\x360extract\build.cmd') dev | Tee-Object -FilePath $Log
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $extractor)) { Stop-WithError "Building the disc reader failed." }
    }
}

# --- default.xex from the disc image (the build needs it) ----------------------
if (-not (Test-Path (Join-Path $Source 'default.xex'))) {
    $iso = Get-Iso
    Say "Reading default.xex from the disc image..."
    Get-Extractor
    & $extractor $iso --files default.xex -o $Source
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $Source 'default.xex'))) {
        Stop-WithError "Could not read default.xex from $iso. Is it a Fable 2 disc image?"
    }
}

# --- Build ----------------------------------------------------------------------
Say "Building the game. The first time takes 1 to 2 hours; the window fills with text, that is normal." 'Yellow'
$bat = Join-Path $Work 'run-build.cmd'
@"
@echo off
call :main 2>&1
exit /b %errorlevel%
:main
call "$vcvars" >nul || exit /b 1
set "PATH=$dotnetDir;$pythonDir;$pythonDir\Scripts;%PATH%"
cd /d "$Source"
call build.cmd package
"@ | Set-Content -Path $bat -Encoding ASCII

$started = Get-Date
& cmd.exe /d /c $bat | Tee-Object -FilePath $Log
$code = $LASTEXITCODE
$minutes = [int]((Get-Date) - $started).TotalMinutes
if ($code -ne 0) { Stop-WithError "The build failed after $minutes minutes." }

$zip = Get-ChildItem (Join-Path $Source 'out\dist') -Filter '*_windows.zip' -ErrorAction SilentlyContinue |
       Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $zip) { Stop-WithError "The build finished but no game zip was made." }

# --- Install into the play folder (keeps saves, settings and game files) --------
Say "Installing the game into $Play ..."
$temp = Join-Path $Work 'unzip-temp'
if (Test-Path $temp) { Remove-Item -Recurse -Force $temp }
Expand-Archive -Path $zip.FullName -DestinationPath $temp
$inner = Get-ChildItem $temp -Directory | Select-Object -First 1
New-Item -ItemType Directory -Force $Play | Out-Null
Copy-Item -Path (Join-Path $inner.FullName '*') -Destination $Play -Recurse -Force
Remove-Item -Recurse -Force $temp
Set-Content -Path (Join-Path $Play 'playtest-build.txt') -Value "Built $(Get-Date -Format 'yyyy-MM-dd HH:mm') from $Branch at $commit"

# The game needs the whole disc (default.xex + data\) next to fable_2.exe. Only done once.
if (-not (Test-Path (Join-Path $Play 'default.xex')) -or -not (Test-Path (Join-Path $Play 'data\levels.bnk'))) {
    $iso = Get-Iso
    Say "Copying the game files from your disc image (about 7 GB, 5 to 10 minutes)..."
    Get-Extractor
    & $extractor $iso -o $Play
    if ($LASTEXITCODE -ne 0) { Stop-WithError "Copying the game files from $iso failed. Is there enough free disk space?" }
}

$shortcutPath = Join-Path ([Environment]::GetFolderPath('Desktop')) 'Fable 2 playtest.lnk'
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($shortcutPath)
$shortcut.TargetPath = Join-Path $Play 'Fable2Launcher.exe'
$shortcut.WorkingDirectory = $Play
$shortcut.Save()

Say "Finished in $minutes minutes. Built: $commit" 'Green'
Say "Next: open 'Fable 2 playtest' on your Desktop. Press Enter to close this window." 'Yellow'
Start-Process explorer.exe $Play
[void][Console]::ReadLine()
