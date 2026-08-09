# Windows build-and-test machine setup

For a Windows x86-64 box whose only job is `bazel test //...` and playtests
(PLAN-packaging.md Phase 2). It is **not a dev machine** — no editor, no
day-to-day interactive use is assumed once OpenSSH is up. Written for someone
competent with a shell but who has never set up Bazel on Windows: the
individual steps are simple, but skipping any one of them produces a cryptic
failure hours later, which is the entire reason this document exists.

Two installs, four settings, then a spike that must pass before any porting
work starts. In order:

1. Visual Studio Build Tools (C++ workload)
2. LLVM/clang (`clang-cl.exe`)
3. Bazelisk + Git
4. Developer Mode
5. Long paths
6. Short Bazel output base
7. OpenSSH Server
8. **The mp-units spike** — gate before Phase 2 port work proceeds

`windows-setup.ps1` in this directory automates the scriptable parts of
1–3, 4, 5, and 7. Run it from an elevated PowerShell prompt, then come back
here to do step 6 by hand and run the step 8 spike.

---

## 1. Build Tools for Visual Studio — "Desktop development with C++"

Required even though we compile with `clang-cl`, **not** MSVC's `cl.exe`:
clang-cl targets Microsoft's STL and needs the Windows SDK headers/import
libs, both of which only Visual Studio's installer lays down. There is no way
to get a working Windows C++ toolchain without this, regardless of which
compiler frontend you use.

This is the biggest download of the whole setup — historically several GB for
the C++ workload alone (**verify this**: exact size varies by VS release and
was not confirmed against a live installer for this doc). Budget time/disk for
it; do not treat it as optional or skippable because "we use clang."

```
winget install --id Microsoft.VisualStudio.2022.BuildTools -e --override `
  "--wait --quiet --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

`Microsoft.VisualStudio.Workload.VCTools` is the "Desktop development with
C++" workload id; `--includeRecommended` pulls in the latest Windows SDK
alongside it. If you'd rather click through the GUI installer, select
**"Desktop development with C++"** on the workload screen and accept the
defaults — nothing else in this workload needs deselecting.

## 2. LLVM/clang — `clang-cl.exe`

```
winget install --id LLVM.LLVM -e --version <21.x.y>
```

**Do not run this without pinning a version.** The repo's Linux build is
pinned to clang-21 because clang-22 has a confirmed, currently-open regression
that breaks mp-units (`llvm/llvm-project#175831`, see `.bazelrc`). As of this
writing LLVM's current stable release line is already at 22.x, so an
unpinned `winget install LLVM.LLVM` will install exactly the version this
project avoids on Linux — the same regression is expected to reproduce on
Windows since it's a front-end/template-instantiation bug, not a codegen one.

Before installing, find the newest available 21.x build in winget's index and
use that exact version string:

```
winget show --id LLVM.LLVM --versions
```

(**verify this**: the winget package index changes over time; the command
above is the correct way to check, but no specific 21.x patch version is
hardcoded here because it could not be confirmed against a live winget index
while writing this doc. LLVM 21.1.x releases exist upstream — e.g.
`llvmorg-21.1.5` — pick whichever 21.x patch winget currently carries.)

After install, confirm the version and that `clang-cl` is what's on PATH:

```
clang-cl --version
```

It must report a 21.x release. If a Visual Studio install has already put a
different `clang-cl` earlier on PATH (VS optionally ships its own bundled
clang via the `Microsoft.VisualStudio.Component.VC.Llvm.Clang` component —
not installed by the workload override in step 1), reorder PATH so the
standalone LLVM install wins, since it's the one with pinned-version control.

## 3. Bazelisk and Git

```
winget install --id Bazel.Bazelisk -e
winget install --id Git.Git -e
```

Bazelisk is a single exe that reads `.bazelversion` (or defaults to the
latest release, since this repo does not currently check one in — **worth
flagging upstream**, see report) and fetches the matching real `bazel.exe`
on first run. It is what should be on PATH as `bazel`; do not install Bazel
directly. Git is needed to clone the repo and because Bazel's `http_archive`/
module-fetch paths shell out to it in some cases.

## 4. Enable Developer Mode

Bazel creates symlinks (its output tree is symlink-heavy — `bazel-bin`,
`bazel-out`, etc.). Creating symlinks on Windows normally requires the
`SeCreateSymbolicLinkPrivilege`, i.e. admin. Developer Mode grants that
privilege to unelevated processes, which is what lets a build-and-test
machine run `bazel test` from a non-admin, SSH-driven session (step 7)
without every invocation needing elevation.

GUI: **Settings → Privacy & security → For developers → Developer Mode → On**.

Scriptable (elevated PowerShell), and what `windows-setup.ps1` does:

```powershell
reg add "HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock" `
  /v AllowDevelopmentWithoutDevLicense /t REG_DWORD /d 1 /f
```

A sign-out/sign-in (or reboot) is needed for it to take full effect.

## 5. Enable long paths

Bazel's output tree nests deeply (`bazel-out/<platform>-fastbuild/bin/<full
package path>/...`) and routinely exceeds the legacy 260-character
`MAX_PATH` limit. When it does, the failure does **not** say "path too
long" — it surfaces as a file-not-found or a permission-denied deep in a
compiler or linker invocation, which is expensive to debug from scratch.
Enable this before the first build, not after chasing a mystery failure.

**Note:** Developer Mode (step 4) does **not** enable long paths — they are
unrelated settings that are easy to conflate.

GUI (Pro/Enterprise only): `gpedit.msc` → Computer Configuration →
Administrative Templates → System → Filesystem → **Enable Win32 long paths**
→ Enabled.

Registry (works on all editions, including Home — what the script uses),
elevated PowerShell:

```powershell
New-ItemProperty -Path "HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem" `
  -Name "LongPathsEnabled" -Value 1 -PropertyType DWORD -Force
```

Restart the machine afterward.

## 6. Short Bazel output base

Even with long paths enabled at the OS level, some older Windows tools in the
toolchain (parts of the MSVC/SDK chain in particular) still choke on paths
past 260 characters regardless of the registry setting — the OS-level fix
does not reach every consumer. The standard mitigation is to shorten the
*base* of Bazel's output tree so the deep, generated part of the path has
more headroom before it hits any limit.

Add this to **`%USERPROFILE%\.bazelrc`** (Bazel's per-user rc file, read
automatically in addition to the workspace's own `.bazelrc` — see
[bazel.build/run/bazelrc](https://bazel.build/run/bazelrc) for the read
order):

```
startup --output_user_root=C:/b
```

**Do this in the user rc, not the repo's checked-in `.bazelrc`.** The
checked-in file is shared with the Linux build (`build --repo_env=CC=...`,
the C++20/`-ffp-contract=off` flags) and `output_user_root` is a
machine-local path that would be meaningless — actively wrong — on Linux.
Keeping it in the per-user file also means each Windows machine can pick its
own drive/path without touching version control.

This is a manual step: `windows-setup.ps1` does not write to
`%USERPROFILE%\.bazelrc` on its own (see the script's own note on why).

## 7. Windows OpenSSH Server

Not required to build, but worth doing now rather than as an afterthought:
this machine is meant to need no day-to-day interactive use, driven instead
as `ssh winbox bazel test //...` from the Linux dev box.

```powershell
Add-WindowsCapability -Online -Name OpenSSH.Server~~~~0.0.1.0
Start-Service sshd
Set-Service -Name sshd -StartupType Automatic
```

Installing the capability creates and enables an inbound firewall rule
(`OpenSSH-Server-In-TCP`, port 22) automatically. Confirm with:

```powershell
Get-Service sshd
Get-NetFirewallRule -Name OpenSSH-Server-In-TCP
```

Then copy your Linux box's public key into
`C:\Users\<user>\.ssh\authorized_keys` (or the admin variant,
`C:\ProgramData\ssh\administrators_authorized_keys`, if the SSH user is a
local admin — that file needs specific ACLs; see Microsoft's OpenSSH docs if
key auth fails only for an admin account).

---

## 8. The mp-units spike — run this before any Windows port work

**This is the top risk in PLAN-packaging.md and the whole reason the machine
exists.** mp-units is header-heavy and templated, on a compiler
(`clang-cl`/MSVC STL) this project has never used, and the project already
has one confirmed compiler-version regression against it (clang-22 on
Linux). If clang-cl can't build it, the Windows port needs rethinking before
any of the platform-shim work in PLAN-packaging.md's Phase 2 is worth
starting. Do this spike **first**, standalone, before touching
`src/unbound/platform/` or any Windows-specific code.

### Procedure

From an OpenSSH session (or locally), in a fresh clone, on a shell with
`clang-cl.exe` and `bazel` (Bazelisk) on PATH:

```powershell
bazel build --output_user_root=C:/b `
  --repo_env=CC=clang-cl `
  --cxxopt=-std:c++20 `
  --copt=/clang:-ffp-contract=off `
  //src/unbound/physics:types //src/unbound/physics:sim
```

`//src/unbound/physics:types` and `:sim` are the real physics library targets
(`src/unbound/physics/BUILD.bazel`) — `:types` is the mp-units-heavy data layer
(pulls in `//src/unbound/core`, which is where the project's `UnitNameRepType`
quantity aliases live), `:sim` is the kernel that actually runs template
instantiations over those quantities in the hot collision/movement code.
Together they exercise mp-units and fmt (mp-units' formatting backend, see
`third_party/mp-units/BUILD.mp-units.bazel`) about as hard as this codebase
gets, without dragging in SDL/ImGui/render code that isn't the point of this
spike.

If that builds, run the test that instantiates the most mp-units surface —
`physics_world_test` links `//src/unbound/testing:quantity_matchers`, which
wraps gtest assertions directly around mp-units `quantity<...>` types:

```powershell
bazel test --output_user_root=C:/b `
  --repo_env=CC=clang-cl `
  --cxxopt=-std:c++20 `
  --copt=/clang:-ffp-contract=off `
  //src/unbound/physics:physics_world_test
```

Notes on the flags:
- `-ffp-contract=off` (repo-pinned in the checked-in `.bazelrc` for the
  Linux `clang` invocation, load-bearing for fixed-point determinism per
  GUIDELINES) carries over under clang-cl as `/clang:-ffp-contract=off` —
  the `/clang:` prefix passes a flag straight to the clang frontend clang-cl
  wraps, bypassing its MSVC-style option parser.
- The repo's checked-in `.bazelrc` currently hardcodes
  `build --repo_env=CC=/usr/lib/llvm21/bin/clang-21`, a Linux-only path. The
  spike command above overrides it on the command line
  (`--repo_env=CC=clang-cl`); a real Windows platform config (Bazel
  `--config=windows` block, or a `select()` on `@platforms//os:windows`) is
  Phase 2 work that comes *after* this spike passes, not before.
- `-std:c++20` is clang-cl's MSVC-style spelling of `-std=c++20`; the repo's
  `.bazelrc` uses the Unix spelling (`--cxxopt=-std=c++20`), which clang-cl
  does not accept directly.

### What success looks like

Both commands exit 0. `physics_world_test` reports `PASSED` for its gtest
cases. That's the signal Phase 2's platform-shim work is safe to start.

### What to capture and report if it fails

Do not try to work around a spike failure by weakening the build (e.g.
dropping `-ffp-contract=off`, switching optimization levels) — the point is
to find out whether the real configuration works. If it fails, capture and
report:

- The exact `clang-cl --version` output.
- The full compiler invocation and error output for the *first* failing
  translation unit (Bazel's `--verbose_failures` or `--sandbox_debug` helps
  isolate this — add `--verbose_failures` to the build command above if the
  default error is truncated).
- Whether the failure is a hard compile error (template instantiation
  failure, missing STL feature) versus a linker error (ABI/name-mangling
  mismatch) versus a Bazel toolchain-configuration error (wrong flag syntax,
  target platform not found) — these need very different follow-ups, and
  conflating them wastes the first triage pass.
- Whether an older/newer 21.x patch release of LLVM changes the outcome
  (quick to test since step 2 pins to a specific version already).

---

## First-run friction (for whoever runs the built `unbound-client.exe`)

Documentation only — nothing here is solved by engineering, it's what a
tester should expect and not be alarmed by (see PLAN-packaging.md's "Windows
first-run friction" section for the full rationale, including why v0 ships
unsigned):

- **Mark of the Web.** Anything downloaded via a browser — including a
  `.zip` — is tagged as internet-sourced, and the tag propagates to files
  extracted from that zip. Don't expect extraction alone to clear it.
- **SmartScreen.** Running a tagged, unsigned `.exe` pops "Windows protected
  your PC … prevented an unrecognized app from starting," defaulting to
  **Don't run**. Click **"More info"**, then **"Run anyway"** to proceed.
  This is expected for every fresh build until/unless the project signs
  binaries (not planned for v0).
- **Windows Firewall.** The first time the binary binds a UDP port (hosting
  or connecting), Firewall raises an allow/deny prompt for private/public
  networks. **Denying it silently breaks hosting** — no error, connections
  just never arrive — so click **Allow**, at minimum for private networks.
