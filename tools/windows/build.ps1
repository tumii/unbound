<#
  Builds unbound's client binary. Verifies the toolchain from setup.ps1 is on
  PATH/in the environment, optionally pulls the latest checkout, then runs
  `bazel build //src/unbound/app:main`, teeing all output to
  <repo>\windows-build-log.txt.

  Usage:
    .\build.ps1              # build the current checkout
    .\build.ps1 -Update      # git pull --ff-only first, then build
#>

param(
    [string]$RepoPath = "",
    [switch]$Update
)

$ErrorActionPreference = 'Stop'

function Fail($message) {
    Write-Host "BUILD FAILED: $message" -ForegroundColor Red
    exit 1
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

$logPath = Join-Path $RepoPath "windows-build-log.txt"
Push-Location $RepoPath
try {
    bazel build //src/unbound/app:main 2>&1 | Tee-Object -FilePath $logPath
    if ($LASTEXITCODE -ne 0) {
        Fail "bazel build exited $LASTEXITCODE - send $logPath"
    }
} finally {
    Pop-Location
}

Write-Host ""
Write-Host "BUILD OK - next: play.ps1" -ForegroundColor Green
