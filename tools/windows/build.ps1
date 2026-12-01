# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

<#
  Builds unbound's client binary. Verifies the toolchain from setup.ps1 is on
  PATH/in the environment, optionally pulls the latest checkout, then runs
  `bazel build //src/unbound/app:main`, teeing all output to
  <repo>\windows-build-log.txt.

  Usage:
    .\build.ps1              # build the current checkout
    .\build.ps1 -Update      # git pull --ff-only first, then build
    .\build.ps1 -Package     # also build the portable zip into <repo>\dist-out\
    .\build.ps1 -Package -Config playtest   # both builds with --config=playtest
#>

param(
    [string]$RepoPath = "",
    [switch]$Update,
    [switch]$Package,
    [string]$Config = ""
)

$ErrorActionPreference = 'Stop'

function Fail($message) {
    Write-Host "BUILD FAILED: $message" -ForegroundColor Red
    exit 1
}

# Runs bazel with its stderr (where it writes all its INFO/progress lines)
# merged into the pipeline as plain text. Under $ErrorActionPreference = 'Stop',
# Windows PowerShell 5.1 turns every redirected stderr line of a native command
# into a terminating error, so the first "INFO:" line would abort the script;
# the preference is relaxed for this call only. The exit code stays in
# $LASTEXITCODE.
function Invoke-Bazel {
    $saved = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & bazel @args 2>&1 | ForEach-Object { "$_" }
    } finally {
        $ErrorActionPreference = $saved
    }
}

# --- Locate the repo --------------------------------------------------------
# No -RepoPath: this script lives at <repo>\tools\windows\build.ps1, so two
# levels up from $PSScriptRoot is the checkout, wherever it was cloned.
if ($RepoPath -eq "") {
    $RepoPath = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
}
if (-not (Test-Path (Join-Path $RepoPath "MODULE.bazel"))) {
    Write-Host "No MODULE.bazel under '$RepoPath' -- pass -RepoPath pointing at the unbound checkout." -ForegroundColor Red
    exit 1
}

if (-not (Get-Command bazel -ErrorAction SilentlyContinue)) {
    Fail "'bazel' is not on PATH. Run setup.ps1 first."
}
if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    Fail "'git' is not on PATH. Run setup.ps1 first."
}
if (-not $env:BAZEL_LLVM) {
    Fail "the BAZEL_LLVM environment variable is not set. Run setup.ps1 first, then restart the computer."
}
$clangCl = Join-Path $env:BAZEL_LLVM "bin\clang-cl.exe"
if (-not (Test-Path $clangCl)) {
    Fail "clang-cl.exe not found at '$clangCl'. Run setup.ps1 first."
}

if ($Update) {
    Write-Host "Updating $RepoPath ..."
    git -C $RepoPath pull --ff-only
}

$configArgs = @()
if ($Config -ne "") { $configArgs = @("--config=$Config") }

$logPath = Join-Path $RepoPath "windows-build-log.txt"
Push-Location $RepoPath
try {
    Invoke-Bazel build @configArgs //src/unbound/app:main | Tee-Object -FilePath $logPath
    if ($LASTEXITCODE -ne 0) {
        Fail "bazel build exited $LASTEXITCODE - send $logPath"
    }

    if ($Package) {
        Write-Host ""
        Write-Host "Building the portable zip ..."
        # ISSUE 26-09-21-08 Windows-only code never compiled or run
        Invoke-Bazel build @configArgs //dist:unbound_windows_zip | Tee-Object -FilePath $logPath -Append
        if ($LASTEXITCODE -ne 0) {
            Fail "bazel build //dist:unbound_windows_zip exited $LASTEXITCODE - send $logPath"
        }
        $zipSrc = Join-Path $RepoPath "bazel-bin\dist\unbound-windows-x64.zip"
        if (-not (Test-Path $zipSrc)) {
            Fail "expected zip not found at '$zipSrc'"
        }
        $distOut = Join-Path $RepoPath "dist-out"
        New-Item -ItemType Directory -Force -Path $distOut | Out-Null
        $zipDest = Join-Path $distOut "unbound-windows-x64.zip"
        Copy-Item -Path $zipSrc -Destination $zipDest -Force
        $zipSize = (Get-Item $zipDest).Length
        Write-Host ""
        Write-Host "PACKAGE OK - $zipDest ($zipSize bytes)" -ForegroundColor Green
    }
} finally {
    Pop-Location
}

if (-not $Package) {
    Write-Host ""
    Write-Host "BUILD OK - next: play.ps1" -ForegroundColor Green
}
