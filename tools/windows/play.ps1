<#
  Runs unbound via `bazel run`, not a bare .exe: that sets RUNFILES_DIR, so
  platform::resolveRuntimePath finds maps/ and the DLL search starts in the
  directory Bazel copied SDL3.dll into.

  Exactly one mode; the default (no switch) is a local single-player game.
  --config-dir keeps settings in the checkout instead of inside the Bazel
  output tree, where the next build would bury them.

  Usage:
    .\play.ps1                       # local game
    .\play.ps1 -HostGame             # listen-server: play locally AND serve joiners
    .\play.ps1 -Connect 10.1.2.3     # join a host
    .\play.ps1 -Serve                # dedicated headless server (no window)
    .\play.ps1 -Configure            # browser config panel first
    .\play.ps1 -Connect 10.1.2.3 -Port 7788
#>

param(
    [string]$Connect = "",
    [switch]$HostGame,
    [switch]$Serve,
    [switch]$Configure,
    [int]$Port = 0,
    [string]$RepoPath = "C:\unbound"
)

$ErrorActionPreference = 'Stop'

$modeCount = @($Connect -ne "", $HostGame.IsPresent, $Serve.IsPresent) | Where-Object { $_ } | Measure-Object | Select-Object -ExpandProperty Count
if ($modeCount -gt 1) {
    Write-Host "Choose only one of -Connect / -HostGame / -Serve." -ForegroundColor Red
    exit 1
}

$modeArgs = @()
if ($Connect -ne "") {
    $modeArgs += @("--connect", $Connect)
} elseif ($HostGame.IsPresent) {
    $modeArgs += "--host"
} elseif ($Serve.IsPresent) {
    $modeArgs += "--serve"
}
if ($Configure.IsPresent) {
    $modeArgs += "--configure"
}
if ($Port -ne 0) {
    $modeArgs += @("--port", $Port)
}

$configDir = Join-Path $RepoPath "configs"

Push-Location $RepoPath
try {
    bazel run //src/unbound/app:main -- --config-dir $configDir @modeArgs
} finally {
    Pop-Location
}
