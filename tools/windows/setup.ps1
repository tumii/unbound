#Requires -RunAsAdministrator
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

<#
  Installs everything a clean Windows 10 22H2 / 11 x64 box needs to build and
  play unbound: Visual Studio Build Tools (C++ workload), a pinned LLVM 21.x
  (clang-cl), Bazelisk, Developer Mode, long paths, the BAZEL_LLVM/BAZEL_VC/
  BAZEL_SH user environment variables, and a short Bazel output root. Safe to
  re-run: winget installs are idempotent and %USERPROFILE%\.bazelrc only ever
  gains lines that are not already there.

  Usage (elevated PowerShell):
    .\setup.ps1
    .\setup.ps1 -LlvmVersion 21.1.5   # pin a specific LLVM patch instead of
                                       # auto-detecting the newest 21.x
    .\setup.ps1 -BazelRoot D:\b       # pin the Bazel output root instead of
                                       # deriving it from the repo's drive
    .\setup.ps1 -NoShortcutPrompt     # skip the desktop shortcut question,
                                       # for unattended re-runs
#>

param(
    [string]$LlvmVersion = "",
    [string]$RepoPath = "",
    [string]$BazelRoot = "",
    [switch]$NoShortcutPrompt
)

$ErrorActionPreference = 'Stop'

# --- Locate the repo --------------------------------------------------------
# No -RepoPath: this script lives at <repo>\tools\windows\setup.ps1, so two
# levels up from $PSScriptRoot is the checkout, wherever it was cloned.
if ($RepoPath -eq "") {
    $RepoPath = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
}
if (-not (Test-Path (Join-Path $RepoPath "MODULE.bazel"))) {
    Write-Host "No MODULE.bazel under '$RepoPath' -- pass -RepoPath pointing at the unbound checkout." -ForegroundColor Red
    exit 1
}
# 40: engineering headroom under MAX_PATH once the short "\b" Bazel output
# root (below) is joined to a deep bazel-out path; not a hard Windows limit.
if ($RepoPath.Length -gt 40) {
    Write-Host "Warning: the checkout path '$RepoPath' is $($RepoPath.Length) characters long. Long paths have broken Bazel builds on Windows before; a short path such as D:\unbound is safer." -ForegroundColor Yellow
}

function Section($title) {
    Write-Host ""
    Write-Host "=== $title ===" -ForegroundColor Cyan
}

function Fail($message) {
    Write-Host "SETUP FAILED: $message" -ForegroundColor Red
    exit 1
}

# --- 0. Windows version and architecture -----------------------------------
Section "Checking Windows version"
$os = Get-CimInstance Win32_OperatingSystem
$isX64 = [Environment]::Is64BitOperatingSystem
$buildNumber = [int]$os.BuildNumber
Write-Host "Found: $($os.Caption), build $buildNumber, 64-bit=$isX64"
if (-not $isX64) {
    Fail "this is not a 64-bit Windows install. unbound needs Windows 10 22H2 or Windows 11, 64-bit."
}
# Windows 10 22H2 is build 19045; every Windows 11 build is 22000 or higher,
# so one floor covers both minimums.
if ($buildNumber -lt 19045) {
    Fail "Windows build $buildNumber is older than Windows 10 22H2 (build 19045). Update Windows first."
}

# --- 1. Visual Studio Build Tools: "Desktop development with C++" ----------
Section "Visual Studio Build Tools (C++ workload)"
Write-Host "This is the largest download in this script. It can take a while." -ForegroundColor Yellow
winget install --id Microsoft.VisualStudio.2022.BuildTools -e --override `
    "--wait --quiet --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"

# --- 2. LLVM/clang (clang-cl.exe), pinned to 21.x ---------------------------
Section "LLVM/clang"
if (-not $LlvmVersion) {
    Write-Host "No -LlvmVersion given; auto-detecting the newest 21.x in winget's index."
    $versionLines = winget show --id LLVM.LLVM --versions | Out-String
    $versionMatches = [regex]::Matches($versionLines, '^\s*(21\.\d+\.\d+)\s*$', 'Multiline')
    if ($versionMatches.Count -eq 0) {
        Fail "no 21.x release of LLVM.LLVM was found in winget's index. Found instead:`n$versionLines`nDo NOT install a 22.x build -- clang-22 has a confirmed mp-units regression (llvm/llvm-project#175831). Re-run with -LlvmVersion once a 21.x build is available."
    }
    $LlvmVersion = ($versionMatches | ForEach-Object { [version]$_.Groups[1].Value } | Sort-Object -Descending | Select-Object -First 1).ToString()
    Write-Host "Selected LLVM $LlvmVersion"
}
if ($LlvmVersion -notmatch '^21\.') {
    Fail "'$LlvmVersion' is not a 21.x release. This project avoids clang-22 (llvm/llvm-project#175831); pass a 21.x version."
}
winget install --id LLVM.LLVM -e --version $LlvmVersion

# --- 3. Bazelisk -------------------------------------------------------------
Section "Bazelisk"
winget install --id Bazel.Bazelisk -e

# --- 4. Developer Mode (lets Bazel create symlinks without admin) ----------
Section "Developer Mode"
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock" `
    /v AllowDevelopmentWithoutDevLicense /t REG_DWORD /d 1 /f

# --- 5. Long paths -----------------------------------------------------------
Section "Long paths"
New-ItemProperty -Path "HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem" `
    -Name "LongPathsEnabled" -Value 1 -PropertyType DWORD -Force | Out-Null

# --- 6. BAZEL_LLVM / BAZEL_VC / BAZEL_SH user environment variables ---------
Section "Bazel toolchain environment variables"

$bazelLlvm = "C:\Program Files\LLVM"
if (-not (Test-Path $bazelLlvm)) {
    Fail "expected LLVM at '$bazelLlvm' but it is not there. Check the LLVM install in the previous step."
}
[Environment]::SetEnvironmentVariable('BAZEL_LLVM', $bazelLlvm, 'User')
Write-Host "BAZEL_LLVM = $bazelLlvm"

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    Fail "vswhere.exe not found at '$vswhere'. The Visual Studio Build Tools install may have failed."
}
$vsInstall = & $vswhere -products * -latest -property installationPath
if (-not $vsInstall) {
    Fail "vswhere.exe found no Visual Studio Build Tools installation."
}
$bazelVc = Join-Path $vsInstall "VC"
if (-not (Test-Path $bazelVc)) {
    Fail "expected the VC directory at '$bazelVc' but it is not there."
}
[Environment]::SetEnvironmentVariable('BAZEL_VC', $bazelVc, 'User')
Write-Host "BAZEL_VC = $bazelVc"

$gitInstall = $null
try {
    $gitInstall = (Get-ItemProperty -Path 'HKLM:\SOFTWARE\GitForWindows' -ErrorAction Stop).InstallPath
} catch {
    Fail "could not find Git for Windows' install path in the registry (HKLM:\SOFTWARE\GitForWindows). Is Git installed?"
}
$bazelSh = Join-Path $gitInstall "usr\bin\bash.exe"
if (-not (Test-Path $bazelSh)) {
    Fail "expected bash.exe at '$bazelSh' but it is not there. Bazel runs genrule commands (the map bakes) through it."
}
[Environment]::SetEnvironmentVariable('BAZEL_SH', $bazelSh, 'User')
Write-Host "BAZEL_SH = $bazelSh"

# --- 7. %USERPROFILE%\.bazelrc: machine-local settings only ----------------
Section "Per-user .bazelrc"
$userRc = Join-Path $env:USERPROFILE ".bazelrc"
if (-not (Test-Path $userRc)) {
    New-Item -Path $userRc -ItemType File | Out-Null
}
$existing = Get-Content -Path $userRc -ErrorAction SilentlyContinue

# Same drive as the repo, so the disk cache and bazel-out never cross a
# drive letter; "\b" keeps the root short (see the MAX_PATH warning above).
if ($BazelRoot -eq "") {
    $BazelRoot = (Split-Path -Qualifier $RepoPath) + "\b"
}
$bazelRootFwd = $BazelRoot -replace '\\', '/'

# ISSUE 26-09-21-10 tools/windows/setup.ps1 fixes
$outputUserRootLine = "startup --output_user_root=$bazelRootFwd"
$existingOutputUserRoot = $existing | Where-Object { $_ -match '^startup --output_user_root=' } | Select-Object -First 1
if ($existingOutputUserRoot) {
    if ($existingOutputUserRoot -eq $outputUserRootLine) {
        Write-Host "Already present in $userRc : $outputUserRootLine"
    } else {
        Write-Host "$userRc already has '$existingOutputUserRoot' -- leaving it (this run would have chosen '$outputUserRootLine'). Delete the line by hand to switch." -ForegroundColor Yellow
    }
} else {
    Add-Content -Path $userRc -Value $outputUserRootLine
    Write-Host "Added to $userRc : $outputUserRootLine"
}

$wanted = @(
    "startup --windows_enable_symlinks",
    "build --disk_cache=$bazelRootFwd/disk_cache"
)
foreach ($line in $wanted) {
    if ($existing -notcontains $line) {
        Add-Content -Path $userRc -Value $line
        Write-Host "Added to $userRc : $line"
    } else {
        Write-Host "Already present in $userRc : $line"
    }
}

# --- 8. Desktop shortcut -----------------------------------------------------
if (-not $NoShortcutPrompt) {
    Section "Desktop shortcut"
    $answer = Read-Host "Create a desktop shortcut 'unbound (configure)'? [y/N]"
    if ($answer -match '^[Yy]$') {
        $desktop = [Environment]::GetFolderPath('Desktop')
        $shortcutPath = Join-Path $desktop "unbound (configure).lnk"
        $wshShell = New-Object -ComObject WScript.Shell
        $shortcut = $wshShell.CreateShortcut($shortcutPath)
        $shortcut.TargetPath = "powershell.exe"
        $shortcut.Arguments = "-ExecutionPolicy Bypass -File `"$RepoPath\tools\windows\play.ps1`" -Configure"
        $shortcut.WorkingDirectory = $RepoPath
        $shortcut.Save()
        Write-Host "Created $shortcutPath"
    } else {
        Write-Host "No shortcut created. Re-run setup.ps1 any time to create one."
    }
}

# ---------------------------------------------------------------------------
Write-Host ""
Write-Host "SETUP OK - restart the computer, then run build.ps1" -ForegroundColor Green
