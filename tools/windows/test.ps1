<#
  Runs the full test suite and writes a report every time, pass or fail.

  Usage:
    .\test.ps1
#>

param(
    [string]$RepoPath = "C:\unbound"
)

$ErrorActionPreference = 'Stop'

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
