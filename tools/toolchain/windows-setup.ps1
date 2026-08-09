#Requires -RunAsAdministrator
<#
  Automates the scriptable parts of windows-setup.md (steps 1-5 and 7):
  Visual Studio Build Tools' C++ workload, LLVM/clang, Bazelisk, Git,
  Developer Mode, long paths, and OpenSSH Server.

  What this script deliberately does NOT do (must be done by hand — see
  windows-setup.md for each):
    - Step 6, the short --output_user_root: it edits a per-user file
      (%USERPROFILE%\.bazelrc) whose right *value* (which drive, which
      short path) is a machine-local choice, not something safe to assume
      unattended, and the file may already contain other user settings this
      script has no business overwriting.
    - Step 8, the mp-units spike: it's a build you need to read the output
      of, not a toggle.
    - Copying an SSH public key into authorized_keys, for the same reason
      this script shouldn't be trusted with key material.
    - Rebooting. Long paths and Developer Mode both want one before they
      fully take effect; this script tells you to, but does not do it for
      you, so you can finish reviewing its output first.

  Usage: open an elevated PowerShell prompt, then:
    .\windows-setup.ps1
  Re-running is safe (winget installs are idempotent; the registry writes
  just set the same value again).
#>

param(
    # A 21.x version string from `winget show --id LLVM.LLVM --versions`
    # (the script prints that list and tells you to re-run with this set;
    # see step 2 below). Left unset, the LLVM install step is skipped
    # rather than guessing a version.
    [string]$LlvmVersion
)

$ErrorActionPreference = 'Stop'

function Section($title) {
    Write-Host ""
    Write-Host "=== $title ===" -ForegroundColor Cyan
}

# --- 1. Visual Studio Build Tools: "Desktop development with C++" ---------
Section "1/7 Visual Studio Build Tools (C++ workload)"
Write-Host "This is the largest download in this script. It can take a while." -ForegroundColor Yellow
winget install --id Microsoft.VisualStudio.2022.BuildTools -e --override `
    "--wait --quiet --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"

# --- 2. LLVM/clang (clang-cl.exe) ------------------------------------------
Section "2/7 LLVM/clang"
Write-Host @"
The repo pins clang-21 on Linux (clang-22 has a confirmed mp-units
regression -- llvm/llvm-project#175831). Do NOT let this install grab an
unpinned 'latest' -- as of this writing that would be a 22.x release, i.e.
exactly the version the project avoids.

Checking available LLVM.LLVM versions in winget's index now. Pick a 21.x
entry from the list below and re-run this script with:
    .\windows-setup.ps1 -LlvmVersion <the version you picked>
"@ -ForegroundColor Yellow

winget show --id LLVM.LLVM --versions

if (-not $LlvmVersion) {
    Write-Host "No -LlvmVersion given -- skipping LLVM install. Re-run with a 21.x version from the list above." -ForegroundColor Red
} else {
    if ($LlvmVersion -notmatch '^21\.') {
        Write-Host "WARNING: '$LlvmVersion' is not a 21.x release. This project's Linux build specifically avoids clang-22; installing anything else is off the documented, tested path -- proceeding anyway since you asked explicitly." -ForegroundColor Red
    }
    winget install --id LLVM.LLVM -e --version $LlvmVersion
}

# --- 3. Bazelisk + Git ------------------------------------------------------
Section "3/7 Bazelisk + Git"
winget install --id Bazel.Bazelisk -e
winget install --id Git.Git -e

# --- 4. Developer Mode ------------------------------------------------------
Section "4/7 Developer Mode (lets Bazel create symlinks without admin)"
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock" `
    /v AllowDevelopmentWithoutDevLicense /t REG_DWORD /d 1 /f

# --- 5. Long paths -----------------------------------------------------------
Section "5/7 Long paths (Bazel's output tree exceeds the legacy 260-char MAX_PATH)"
New-ItemProperty -Path "HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem" `
    -Name "LongPathsEnabled" -Value 1 -PropertyType DWORD -Force | Out-Null

# --- 6. Short output base: manual, see windows-setup.md step 6 -------------
Section "6/7 Short Bazel output base -- SKIPPED, manual step"
Write-Host @"
Not automated. Add this line to %USERPROFILE%\.bazelrc yourself (create the
file if it doesn't exist) -- NOT the repo's checked-in .bazelrc, which is
shared with the Linux build:

    startup --output_user_root=C:/b

See windows-setup.md section 6 for why this is separate from long-paths
support at the OS level.
"@ -ForegroundColor Yellow

# --- 7. OpenSSH Server -------------------------------------------------------
Section "7/7 OpenSSH Server (so this machine can be driven from the Linux box)"
Add-WindowsCapability -Online -Name OpenSSH.Server~~~~0.0.1.0
Start-Service sshd
Set-Service -Name sshd -StartupType Automatic
Write-Host "sshd running. Firewall rule OpenSSH-Server-In-TCP is created automatically." -ForegroundColor Green
Write-Host "Remaining manual step: copy your Linux box's public key into this machine's authorized_keys (see windows-setup.md step 7)." -ForegroundColor Yellow

# ---------------------------------------------------------------------------
Section "Done -- reboot required"
Write-Host @"
Developer Mode and long-paths support both want a reboot (or at minimum a
sign-out/sign-in) to fully take effect. Reboot before running the mp-units
spike in windows-setup.md section 8.

After reboot:
  1. Confirm 'clang-cl --version' reports a 21.x release.
  2. Do step 6 above by hand.
  3. Run the mp-units spike (windows-setup.md section 8) before any
     Windows-specific port code is written.
"@ -ForegroundColor Cyan
