<#
  Runs the full test suite and writes a report every time, pass or fail.

  Usage:
    .\test.ps1
#>

param(
    [string]$RepoPath = ""
)

$ErrorActionPreference = 'Stop'

# --- Locate the repo --------------------------------------------------------
# No -RepoPath: this script lives at <repo>\tools\windows\test.ps1, so two
# levels up from $PSScriptRoot is the checkout, wherever it was cloned.
if ($RepoPath -eq "") {
    $RepoPath = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
}
if (-not (Test-Path (Join-Path $RepoPath "MODULE.bazel"))) {
    Write-Host "No MODULE.bazel under '$RepoPath' -- pass -RepoPath pointing at the unbound checkout." -ForegroundColor Red
    exit 1
}

$reportPath = Join-Path $RepoPath "windows-test-report.txt"

Push-Location $RepoPath
try {
    bazel test //... --test_output=errors --test_summary=short 2>&1 | Tee-Object -FilePath $reportPath
    $exitCode = $LASTEXITCODE
} finally {
    Pop-Location
}

Write-Host ""
if ($exitCode -eq 0) {
    Write-Host "TESTS OK" -ForegroundColor Green
} else {
    Write-Host "TESTS FAILED - send $reportPath" -ForegroundColor Red
}
