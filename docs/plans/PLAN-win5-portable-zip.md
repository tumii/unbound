# PLAN-win5-portable-zip: one Bazel target builds a portable Windows folder that runs by double-click

Status: ready
High pair: no
Run mode: unattended (Linux-verifiable parts are tested; the Windows build and first run are PLAN-win6).
Backlog source: docs/backlog/housekeeping.md ("Windows pipeline"); developer 2026-09-20: "we want the windows pc to be able to built the executables that basically work standalone and portable (without powershell scripts to execute and without installer necessary)"; artifact decision 2026-09-20: **portable zip folder**.
Concept sources: none in `csvs/`. `docs/TARGET.md` "Self-contained packaging"; PLAN-packaging.md binding decisions 2 (SDL beside the binary), 5 (no signing), 6 (no version stamp, matched pair); PLAN-ship-v0 "client only … with the browser-based configure/host/connect front end".
Owner of the plan: planner + developer.

This plan **supersedes the Windows half of PLAN-packaging.md Phase 3**. The Linux tarball and glibc floor stay there.

## Goal

On the Windows build PC, `bazel build //dist:unbound_windows_zip` produces `unbound-windows-x64.zip`. Unzipped anywhere on a PC with no developer tools, double-clicking `unbound.exe` opens the browser front door (configure / play / host / connect); settings are saved inside the folder, so the folder can be moved or copied to a USB stick. No installer, no script, no redistributable to install first.

## Scope

- In:
  1. `//dist` package with `rules_pkg`: the file layout as shared `pkg_files`, the Windows `pkg_zip`, a layout test that runs on Linux.
  2. Static MSVC runtime for Windows binaries, so the target PC needs no VC++ redistributable.
  3. "Portable" start behaviour: a marker file beside the executable makes a launch without any mode flag behave as `--configure`.
  4. `dist/README.txt` shipped in the zip (first run, SmartScreen, firewall, hosting, matched pair).
  5. `tools/windows/build.ps1 -Package`: builds the zip target and copies the zip to `<repo>\dist-out\`.
- Out: Linux tarball / glibc floor (PLAN-packaging Phase 3), `unbound-server` artifact, installer, signing, version stamp, single-file exe with embedded assets (follow-up, not planned), hiding the console window (kept on purpose for the alpha: it is the only place `[net]` diagnostics appear), `%APPDATA%` config location (PLAN-packaging decision 3 applies only to read-only installs; a portable folder is writable).

## Current state

- `src/unbound/app/BUILD.bazel`: `cc_binary(name = "main", data = ["//maps:all_fpsmaps"], …)`. `//maps:all_fpsmaps` is a public filegroup of the baked `maps/*.fpsmap`. `//configs:default_cfgs` = `glob(["default.*.cfg"])`. `configs/` also holds personal sets (`tester.*`, `mr_spec.*`) and an `active.cfg` selecting `tester` — none of those may ship.
- `platform/paths.hpp`: `runtimeSearchRoots()` = exe dir, runfiles, ".", install prefix; `resolveRuntimePath("configs")` and `("maps/x.fpsmap")` therefore already resolve beside an unzipped exe. `executableDir()` exists.
- `main.cpp` (~line 243): `parseNetConfig(argc, argv, 0)` early; config dir = `--config-dir` > `UNBOUND_CONFIG_DIR` > `resolveRuntimePath("configs")`; `ensureConfigDir(dir, "unbound.cfg")` is a no-op when `dir` exists; `early_net.configure_first` starts `config_server.servePanel(…)`, whose start actions re-spawn this same exe (`app/launch.hpp`, `platform/process_windows.cpp`).
- `app/cli_args.hpp`: `NetConfig { mode, host_address, port, configure_first, tutorial, config_dir, config_name }`; `parseNetConfig` is dependency-free.
- `third_party/sdl3/BUILD.sdl3_windows.bazel`: `cc_import` with `shared_library = "lib/x64/SDL3.dll"` (SDL's prebuilt; it does not depend on the VC runtime). The DLL is not exported as a file target today.
- `.bazelrc` `build:windows` block: clang-cl, `/std:c++20`, `/utf-8`, `/O2`, `/clang:-ffp-contract=off`. No CRT choice → dynamic CRT (`/MD`) → `VCRUNTIME140.dll`/`MSVCP140.dll` required on the target PC. That is the classic "works on the build machine only" failure.
- No `rules_pkg` in `MODULE.bazel`; no `dist/` directory.

## Design

Zip layout (top-level folder so an "Extract here" does not spray files):

```
unbound/
  unbound.exe            <- //src/unbound/app:main, renamed
  SDL3.dll
  unbound.portable       <- marker, one line of text
  README.txt
  maps/*.fpsmap          <- //maps:all_fpsmaps, flattened
  configs/default.*.cfg  <- //configs:default_cfgs only; no active.cfg
```

- `MODULE.bazel`: `bazel_dep(name = "rules_pkg", version = "1.1.0")` (newest 1.x on BCR if that one is gone; record it).
- `third_party/sdl3/BUILD.sdl3_windows.bazel`: add `filegroup(name = "sdl3_dll", srcs = ["lib/x64/SDL3.dll"], visibility public)`; `third_party/sdl3/BUILD.bazel`: `alias`/`select` `runtime_dll` with **no default arm**, marked `target_compatible_with = ["@platforms//os:windows"]`.
- `dist/BUILD.bazel`:
  - `pkg_files(name = "data_maps", srcs = ["//maps:all_fpsmaps"], prefix = "unbound/maps", strip_prefix = strip_prefix.from_pkg()…)` — flatten so files land as `unbound/maps/<name>.fpsmap`; verify the map loader's relative names (`maps/<name>.fpsmap`) match.
  - `pkg_files(name = "data_configs", srcs = ["//configs:default_cfgs"], prefix = "unbound/configs")`.
  - `pkg_files(name = "data_docs", srcs = ["README.txt", "unbound.portable"], prefix = "unbound")`.
  - `pkg_filegroup(name = "data", …)` of the three: OS-independent.
  - `pkg_files(name = "windows_bin", srcs = ["//src/unbound/app:main", "//third_party/sdl3:runtime_dll"], renames = {"//src/unbound/app:main": "unbound.exe"}, prefix = "unbound", target_compatible_with windows)`.
  - `pkg_zip(name = "unbound_windows_zip", srcs = [":data", ":windows_bin"], package_file_name = "unbound-windows-x64.zip", target_compatible_with = ["@platforms//os:windows"])`.
  - `pkg_zip(name = "data_zip", srcs = [":data"])` — buildable on Linux; input of the layout test.
  - `py_test` or `sh_test` `layout_test` (rules_python is already a dep; use `zipfile`): asserts the entry list of `data_zip`.
  - `//...` on Linux must stay green: incompatible targets are skipped by Bazel when matched by a wildcard.
- Static CRT: `.bazelrc` `build:windows --features=static_link_msvcrt` (Bazel's MSVC/clang-cl toolchain feature: `/MT`, links `libcmt`/`libvcruntime`/`libucrt`). Comment: "portable zip: the target PC has no VC++ redistributable". If a prebuilt dependency forces `/MD` and the link reports LNK2038 "RuntimeLibrary mismatch", stop and report — do not mix CRTs. SDL3 is a DLL with a C API and is unaffected.
- Portable start behaviour: new pure function in `app/cli_args.hpp` (below). `main.cpp`, right after the early parse: `bool const portable = std::filesystem::exists(executableDir() + "/unbound.portable")`; `early_net = applyPortableDefaults(early_net, portable, hasModeFlag(argc, argv))`; the later full `parseNetConfig` call gets the same treatment (one helper lambda, not two copies). Children spawned by the panel always carry a mode flag or are `k_local` started by the panel: `launchGameProcess` must add `--play` for `k_local` so the child does not reopen the panel. `--play` = "local game, explicitly": a new flag that only sets `explicit_mode`.
  - Therefore `NetConfig` gains `bool explicit_mode = false;` set by `--host`, `--connect`, `--serve`, `--configure`, `--tutorial`, `--play`. `hasModeFlag` is not needed as a separate function; use the field.
  - `app:server_main` ignores the marker (it has no panel).
- Config selection in a fresh folder: `configs/` exists with only `default.*.cfg` and no `active.cfg`. The coder verifies `readActiveSelection` yields "default" for every domain in that state (add the test if missing); if it does not, fix it in `config/`, not by shipping an `active.cfg`.
- `dist/README.txt` (plain text, CRLF, ≤ 60 lines), content fixed here:
  1. Start: unzip anywhere you can write (not `Program Files`), double-click `unbound.exe`; a browser tab opens; the black console window is normal, closing it quits.
  2. SmartScreen: "More info → Run anyway" (unsigned alpha). Tip: right-click the zip → Properties → Unblock **before** extracting.
  3. Firewall prompt: tick private **and** public, Allow — denying silently breaks hosting.
  4. Joining: you need the host's public IPv4 address and port (default 7777).
  5. Hosting: the console prints whether the router port was opened automatically (UPnP) and the address to share; otherwise forward UDP 7777 by hand. You cannot test your own public address from inside your own network.
  6. Everyone must run the same zip (no version check yet).
  7. Settings live in `configs\` inside this folder; delete the folder to uninstall.
  Lines 5's UPnP sentence is written as stated even if PLAN-win3 was deferred after PLAN-win2 — then drop that one sentence.
- `build.ps1`: `[switch]$Package` → after the normal build, `bazel build //dist:unbound_windows_zip`, copy `bazel-bin\dist\unbound-windows-x64.zip` to `<repo>\dist-out\`, print its path and size. Add `dist-out/` to `.gitignore`. WINDOWS.md gets a short "Make a zip for friends" step.
- Numbers: none beyond the default port quoted from `default.server.cfg`.

### Public API sketch

```cpp
// app/cli_args.hpp
struct NetConfig {
    // ... existing fields ...
    /// True when argv named what to do: --host, --connect, --serve, --configure, --tutorial
    /// or --play. False for a bare launch (and for option-only launches such as --port 7788).
    bool explicit_mode = false;
};

/// \brief The launch a portable folder gets: a bare start opens the browser panel first.
/// \detail Returns \p parsed unchanged when !portable_marker or parsed.explicit_mode.
///   Otherwise returns a copy with configure_first = true (mode stays k_local). Pure.
[[nodiscard]] NetConfig applyPortableDefaults(NetConfig parsed, bool portable_marker);
```

`parseNetConfig`'s Doxygen gains: "`--play` selects nothing beyond the k_local default; it only sets `explicit_mode`."
`launchGameProcess`'s Doxygen changes "none for k_local" to "`--play` for k_local".

## Acceptance criteria

- Linux: `bazel build //... && bazel test //...` green; `//dist:layout_test` passes; `//dist:unbound_windows_zip` is skipped as incompatible, not failed.
- `data_zip` contains exactly: `unbound/README.txt`, `unbound/unbound.portable`, every `unbound/maps/*.fpsmap` of `//maps:all_fpsmaps`, every `unbound/configs/default.*.cfg`; and **no** `active.cfg`, no `tester*`, `tester2*`, `mr_spec*`.
- `./play` behaviour on Linux unchanged (no marker beside a Bazel-built binary). With a marker file placed beside the binary by hand, a bare start opens the panel; `--play` and every mode flag do not.
- The panel's "local" start action spawns the child with `--play`.
- `.bazelrc` carries `static_link_msvcrt` in the windows block only; `--announce_rc` on Linux still shows `-O2` and `-ffp-contract=off`.
- No `#ifdef` above `platform/`; `cli_args` stays dependency-free (the filesystem check is in `main.cpp`).

## Test contract

- `parseNetConfig` / `explicit_mode`: true for each of the six flags alone; false for empty argv, for `--port N`, `--config-dir D`, `--config N` alone; true when combined with those. `--play` leaves `mode == k_local`, `configure_first == false`.
- `applyPortableDefaults`: four classes (marker × explicit). Only marker ∧ ¬explicit changes anything, and then only `configure_first`.
- `launchGameProcess`: through whatever seam its existing test uses, k_local now yields `--play`; other modes unchanged.
- Active selection with no `active.cfg` and only default files → "default" in all six domains.
- `layout_test`: set-equality on the entry list as in the acceptance line; derive the expected map names from the test's own `data` dep, not a hard-coded list.
- Smoke: none automatable for the zip itself; PLAN-win6.
- Must not test: README wording, zip compression, file timestamps.

## Playtest steps

PLAN-win6.

## Sequencing

1. `NetConfig::explicit_mode`, `--play`, `applyPortableDefaults` + tests.
2. `launch.cpp` `--play` + test; `main.cpp` marker check.
3. Active-selection test (and fix if needed).
4. `rules_pkg` dep; `sdl3_dll` filegroup + `runtime_dll`; `dist/` with README, marker, `pkg_*`, `layout_test`.
5. `.bazelrc` static CRT line.
6. `build.ps1 -Package`, `.gitignore`, WINDOWS.md step.

## Open questions

(none)

## Ready checklist (planner)

- [x] API has `\brief`; no real preconditions (pure, total functions).
- [x] No tuning numbers.
- [x] New edges: `//dist` → `app:main`, `maps`, `configs`, `third_party/sdl3` (a leaf package nothing depends on); `rules_pkg` module dep. No cycle.
- [x] Simulation invariants untouched.
- [x] Acceptance and tests cover every "In" line (items 2 and 5 only by inspection on Linux; run in win6).
- [x] Open questions empty.
- Not checked: `rules_pkg` 1.1.0 on BCR and its `renames`/`strip_prefix` spelling; that `static_link_msvcrt` links cleanly with clang-cl, mp-units and imgui; that a binary target inside `pkg_files` with `renames` keeps the `.exe` without dragging runfiles — if runfiles are dragged in, set `include_runfiles = False` explicitly.
