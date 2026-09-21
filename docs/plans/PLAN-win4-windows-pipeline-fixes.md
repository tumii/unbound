# PLAN-win4-windows-pipeline-fixes: scripts find the repo themselves, the Bazel fixes are explained, optional desktop shortcut

Status: ready
High pair: no
Run mode: unattended (nothing here compiles C++; the scripts are confirmed on Windows in PLAN-win6).
Backlog source: docs/backlog/housekeeping.md
Concept sources: none in `csvs/`. `docs/backlog/organize-windows-test.md`: "The user can be assumed to have good practical knowledge as a windows user, but none as a developer."
Owner of the plan: planner + developer.

Draft lines (quoted, housekeeping.md "Windows pipeline"):

> • we fixed some bazel issues (see commit), make sure to don't run into similar trouble next time!
> • default path to C is bad, assumed multiple times: rewrite to detect or query the repo path.
> • add shortcut to the configure launcher which the user could place on their desktop (can we determine the desktop location from the script and ask the user if he wants one and then add it (or not))

## Goal

The Windows build machine must keep working from wherever the checkout lives, and the three fixes the tester had to make by hand in `8ac26bc` must be understandable to the next person who touches the Bazel files. This is the build-machine half of the Windows series; players get the portable zip of PLAN-win5 and never see these scripts.

## Scope

- In:
  1. `tools/windows/{setup,build,play,test}.ps1`: `-RepoPath` defaults to the checkout the script sits in; no literal `C:\unbound` remains in any script.
  2. `setup.ps1`: the Bazel output root and disk cache default to `<drive of the repo>:\b` instead of literal `C:/b`, overridable with `-BazelRoot`.
  3. `WINDOWS.md`: the clone target is the reader's choice (suggest a short path, explain why), every quoted command works from the repo folder with a relative script path, and a new "What went wrong before" section.
  4. Comments in `.bazelrc`, root `BUILD.bazel`, `MODULE.bazel` explaining the `8ac26bc` fixes; root `BUILD.bazel` gets a `load`-free header comment and a trailing newline.
  5. `setup.ps1` asks once whether to create a desktop shortcut "unbound (configure)" and creates it on "y".
- Out: packaging (PLAN-win5), CI, a Windows `doctor` script, changing toolchain versions, touching `main.cpp`.

## Current state

- `tools/windows/*.ps1` each declare `[string]$RepoPath = "C:\unbound"`; `setup.ps1` writes `startup --output_user_root=C:/b`, `startup --windows_enable_symlinks`, `build --disk_cache=C:/b/disk_cache` into `%USERPROFILE%\.bazelrc` (idempotent append). `WINDOWS.md` quotes `C:\unbound` 14 times (lines 53–152).
- `8ac26bc` (tester, 2026-09-17) changed: `.bazelrc` `build:windows --compiler=clang-cl` → `--extra_toolchains=@local_config_cc//:cc-toolchain-x64_windows-clang-cl` + `--extra_execution_platforms=//:x64_windows_clang`, added `/utf-8` for target and host; new root `BUILD.bazel` with `platform(name = "x64_windows_clang", …)`; `MODULE.bazel` `cc_configure_extension` + `use_repo(…, "local_config_cc")`, `rules_foreign_cc` 0.15.1 → 0.16.0 with `cmake_3.31.12` / `ninja_1.13.2` toolchain repos; `main.cpp` local `near` → `near_var`; `third_party/stb/BUILD.bazel`.
- STATUS "Build & run" still says the Windows build was never compiled on a Windows box; the orchestrator corrects that when this lands.

## Design

- Repo detection (same four lines in each script, no shared module — a tester may run any script first):
  `param([string]$RepoPath = "")`; if empty: `$RepoPath = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path`; then fail with a clear message unless `Test-Path (Join-Path $RepoPath "MODULE.bazel")`.
- Bazel root: `param([string]$BazelRoot = "")`; if empty: `(Split-Path -Qualifier $RepoPath) + "\b"`. Written into the user `.bazelrc` with forward slashes. If the user `.bazelrc` already holds an `--output_user_root=` line with a different value, leave it and print both values (do not rewrite a machine that works).
- Path-length guard: if `$RepoPath.Length -gt 40`, print a yellow warning that long paths have broken Bazel on Windows before; do not fail. (40: engineering choice; leaves headroom under MAX_PATH for `bazel-out` paths given the short `\b` root.)
- Shortcut: at the end of `setup.ps1`, `Read-Host "Create a desktop shortcut 'unbound (configure)'? [y/N]"`; on `y`/`Y`: `$desktop = [Environment]::GetFolderPath('Desktop')` (handles OneDrive-redirected desktops), `WScript.Shell` `CreateShortcut("$desktop\unbound (configure).lnk")`, `TargetPath = powershell.exe`, `Arguments = -ExecutionPolicy Bypass -File "<RepoPath>\tools\windows\play.ps1" -Configure`, `WorkingDirectory = <RepoPath>`. New switch `-NoShortcutPrompt` skips the question (for unattended re-runs). Any other answer: nothing created, one line saying how to get it later (`setup.ps1` is idempotent).
- `WINDOWS.md`: clone step becomes `gh repo clone tumii/unbound-ai` run from a folder the reader picks, with the advice "short path, no spaces, e.g. `D:\unbound`"; later commands become `powershell -ExecutionPolicy Bypass -File .\tools\windows\build.ps1` preceded once by "open PowerShell in the repo folder (Shift+right-click → Open PowerShell window here)". Log paths are described as "in the repo folder".
- "What went wrong before" (WINDOWS.md, ≤ 15 lines) and the matching comments next to the code, one reason each:
  - `--compiler=clang-cl` stopped selecting a toolchain under Bazel's platform-based resolution; the working spelling is the execution platform with the `clang-cl` constraint plus `--extra_toolchains`. Do not revert to `--compiler`.
  - `/utf-8`: MSVC-mode compilers read sources in the system code page without it; the tree has UTF-8 literals.
  - `rules_foreign_cc` and its `cmake_*`/`ninja_*` repo names move together; bumping one without the `use_repo` names fails at load time on every OS.
  - `near`/`far` are macros in `<windows.h>`; never use them as identifiers. Add that sentence to the comment above the renamed variable's function in `main.cpp`? No — `main.cpp` is out of scope; the sentence goes into WINDOWS.md only and the orchestrator adds it to GUIDELINES if the developer agrees.

### Public API sketch

None (scripts and comments).

## Acceptance criteria

- `grep -rn 'C:\\unbound\|C:/b' tools/windows WINDOWS.md` finds nothing except the WINDOWS.md example sentence for a short path, if `C:` is used there at all.
- Each script run with no arguments from any working directory resolves the repo it lives in; with a wrong `-RepoPath` it fails naming the missing `MODULE.bazel`.
- `setup.ps1 -NoShortcutPrompt` asks nothing new; without the switch it asks exactly once, at the end.
- Root `BUILD.bazel`, `.bazelrc` windows block and the `MODULE.bazel` `cc_configure` / foreign_cc blocks carry the explanatory comments; files end with a newline.
- `bazel build //... && bazel test //...` unchanged on Linux (comments only in Bazel files).
- PLAYTEST §BD steps that quote `C:\unbound` are listed in the coder's hand-off so the orchestrator can reword them.

## Test contract

No C++ and no PowerShell test runner exists in the tree; do not add one. The tester's job here is a static review: parse each script with `pwsh -NoProfile -Command "[scriptblock]::Create((Get-Content -Raw <file>))"` **if** `pwsh` is on the Linux box (it is not required; skip and say so), and the grep in the acceptance list. Behaviour is confirmed in PLAN-win6.

## Playtest steps

In PLAN-win6 step 1 (fresh clone into `D:\games\unbound-src`, scripts run without `-RepoPath`, shortcut prompt answered `y`, shortcut opens the browser panel).

## Sequencing

1. Four scripts: repo detection. 2. `setup.ps1`: Bazel root, length warning, shortcut. 3. Bazel-file comments. 4. `WINDOWS.md` rewrite of paths + new section.

## Open questions

(none)

## Ready checklist (planner)

- [x] No API. [x] Numbers sourced (40-char warning). [x] No dependency change. [x] Sim untouched.
- [x] Acceptance covers every "In" line. [x] Open questions empty.
- Not checked: none of the PowerShell was executed (no Windows, no `pwsh` assumed in the sandbox).
