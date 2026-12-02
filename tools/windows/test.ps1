# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

$reportPath = Join-Path $RepoPath "windows-test-report.txt"

Push-Location $RepoPath
try {
    Invoke-Bazel test //... --test_output=errors --test_summary=short | Tee-Object -FilePath $reportPath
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
