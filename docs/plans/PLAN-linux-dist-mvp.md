# PLAN-linux-dist-mvp: Linux playtest tarball

Status: ready
Pair: low
Backlog source: docs/backlog/linux-dist-mvp.md (on branch `plan/linux-dist-mvp`, commit `1e97373`; not on `main`)
Concept sources: none in `guidance/` (packaging is not a game-concept row). `docs/TARGET.md` "Self-contained packaging": "Ship one binary (static-link everything but the GPU/windowing driver layer)"; SDL beside the binary is the accepted reading (docs/backlog/ship-v0-and-packaging.md, binding decision 2).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`bazel build //dist:unbound_linux_tar` produces `unbound-linux-x64.tar.gz`: a folder a playtester unpacks anywhere writable and starts with `./unbound`, getting the same browser front door as the Windows zip.
`tools/package-linux.sh` builds it in the dev image so the glibc floor is the image's, not the developer's rolling distro.
It is for a small playtest group on current distros, not a release.

## Scope

- In:
  - `//dist:unbound_linux_tar` (client, `libSDL3.so.0`, maps, sounds, default configs, portable marker, a Linux README).
  - The client finds `libSDL3.so.0` beside itself (`$ORIGIN` in its RUNPATH).
  - The Windows `README.txt` leaves the shared `:data` group and stays in the Windows zip; the tarball carries the Linux text as `unbound/README.txt`.
  - `tools/package-linux.sh`: build in the dev image, copy to `dist-out/`, check the unpacked client's libraries in a stock image.
- Out (non-goals and follow-ups):
  - A lower glibc floor (older build image). Developer decision: the floor is the Ubuntu 26.04 dev image's.
  - `-static-libstdc++ -static-libgcc` (draft item 3): dropped, the image sets the libstdc++ floor together with glibc's.
  - Native Wayland, PulseAudio and PipeWire backends in SDL: issue 26-09-03-06 stays open. Do not touch the `cmake()` rule in `third_party/sdl3/BUILD.bazel`.
  - A server artifact (the client carries `--host` / `--serve`), AppImage/Flatpak, a version stamp, ARM64, XDG config locations, any change to `tools/docker/Dockerfile` or `tools/docker/run.sh`.
  - No C++ source changes. `STATUS.md`, `MAP.md`, `PLAYTEST.md` are the orchestrator's.

## Current state

- `dist/BUILD.bazel`: `pkg_files` `data_maps`, `data_sounds`, `data_configs`, `data_docs` (`README.txt` + `unbound.portable`), all with prefix `unbound`, grouped as `pkg_filegroup` `:data`; `:windows_bin` and `pkg_zip` `:unbound_windows_zip` are `target_compatible_with` Windows; `:data_zip` and `py_test` `:layout_test` (`dist/layout_test.py`) check the data half on Linux. `dist/README.txt` is Windows-only text ("double-click unbound.exe", SmartScreen).
- `//src/unbound/app:main` (`src/unbound/app/BUILD.bazel`, the `cc_binary` named `main`) has no `linkopts`. Its RUNPATH holds only Bazel's `_solib_k8` entries, so a copied binary does not look beside itself.
- `third_party/sdl3/BUILD.bazel`: `cmake(name = "sdl3_linux", out_shared_libs = ["libSDL3.so.0"])`. `rules_foreign_cc` 0.16.0 gives every output file an output group named by its basename (`foreign_cc/private/framework.bzl`, `_declare_output_groups`). The Windows DLL is exposed as `:runtime_dll`; there is no Linux counterpart.
- `rules_pkg` 1.1.0 (`MODULE.bazel`): `pkg_files` defaults every file to mode 0644 (`pkg/mappings.bzl`), so the client needs an explicit 0755; `pkg_tar` takes `extension` and `package_file_name` (`pkg/private/tar/tar.bzl`).
- Runtime lookup needs no change: `platform::runtimeSearchRoots()` (`src/unbound/platform/paths.cpp`) tries the executable's directory first; `main.cpp` reads `unbound.portable` beside the executable and then opens the panel, printing `[config] launcher at http://127.0.0.1:<port>/` and calling `xdg-open` (`platform/process_posix.cpp`, `openUrl`).
- Measured on the client built on the developer's machine (Manjaro, glibc 2.44, GCC 16): needs `GLIBC_2.43` and `GLIBCXX_3.4.35`, so it starts only on rolling distros. Hence the container build.
- `tools/docker/run.sh <command>` runs a command in the dev image (`FROM ubuntu:26.04`, clang-21) with the checkout mounted at its host path and Bazel's output base in a docker volume. `/dist-out/` is already in `.gitignore`. No `.bazelrc.local` exists in the checkout.
- STATUS "Build, run, test" describes binaries and SDL ("X11 + ALSA only"); MAP "dist (top level, no C++)" describes the package. Issue 26-09-03-06 (SDL backends) is related and stays open; no issue is closed by this plan.

## Design

Files: `src/unbound/app/BUILD.bazel`, `third_party/sdl3/BUILD.bazel`, `dist/BUILD.bazel`, `dist/layout_test.py` (edit); `dist/README-linux.txt`, `tools/package-linux.sh` (new). No new first-party C++ edge; `dist` already depends on `app:main` and nothing depends on `dist`.

The BUILD blocks below were built and measured by probe `generated/probe/linux-dist-mvp-1/` (BASE `342fa72`, sanity line passed, no fixes): the tarball's non-data entries are `unbound/README.txt` (0644), `unbound/libSDL3.so.0` (0755), `unbound/unbound` (0755), `unbound/unbound.portable` (0644), no duplicate entries; the client's RUNPATH ends in a literal `$ORIGIN`; `ldd` on the unpacked client resolves `libSDL3.so.0` to the file beside it even though that host also has `/usr/lib/libSDL3.so.0` (RUNPATH is searched before the default paths); the dev `bazel-bin` binary still resolves SDL through `_solib_k8`.

1. `src/unbound/app/BUILD.bazel`, in `cc_binary(name = "main")`, after `srcs`:
   ```
   # A packaged client looks for libSDL3.so.0 in its own directory.
   linkopts = select({
       "@platforms//os:linux": ["-Wl,-rpath,$$ORIGIN"],
       "//conditions:default": [],
   }),
   ```
2. `third_party/sdl3/BUILD.bazel`, appended (the Linux counterpart of `:runtime_dll`):
   ```
   filegroup(
       name = "runtime_so",
       srcs = [":sdl3_linux"],
       output_group = "libSDL3.so.0",
       target_compatible_with = ["@platforms//os:linux"],
       visibility = ["//visibility:public"],
   )
   ```
3. `dist/BUILD.bazel`:
   - Load `pkg_attributes` from `mappings.bzl` and `pkg_tar` from `@rules_pkg//pkg:tar.bzl`.
   - `data_docs`: `srcs = ["unbound.portable"]` only. Update the comments above `data_docs` and `:data` (no README in it any more).
   - New `pkg_files(name = "windows_docs", srcs = ["README.txt"], prefix = "unbound")` with no `target_compatible_with` (so it is analysed on Linux); add `":windows_docs"` to `unbound_windows_zip`'s `srcs`.
   - New `pkg_files(name = "linux_docs", srcs = ["README-linux.txt"], prefix = "unbound", renames = {"README-linux.txt": "README.txt"})`.
   - New `linux_bin` and `unbound_linux_tar` as in the API sketch.
4. `dist/layout_test.py`: `unbound/README.txt` leaves the expected set and the docstring (an existing test following the plan's contract change; its intent, "exactly the data layout", stays).
5. `dist/README-linux.txt`, plain text in the numbered style of `dist/README.txt`. It must say, in this order:
   1. Start: `tar -xzf unbound-linux-x64.tar.gz` somewhere writable (not `/opt`), then `./unbound` from a terminal in the `unbound` folder. A browser tab opens with the configure / play / host / connect front door. If none opens (no `xdg-open`), copy the address from the terminal line `[config] launcher at http://127.0.0.1:...`.
   2. Requirements: x86-64; glibc 2.43 or newer (Ubuntu 26.04, Fedora 44, current Arch/Manjaro or newer); a Vulkan driver (Mesa or NVIDIA), no Vulkan means no game; the window uses X11, on a Wayland desktop through XWayland; sound uses ALSA, on PipeWire or PulseAudio through their ALSA layer (`pipewire-alsa` / `pulseaudio-alsa`).
   3. Firewall: hosting needs UDP 7777 open (`ufw allow 7777/udp`, or `firewall-cmd --add-port=7777/udp`).
   4. Joining: the host's public IPv4 address and port (default 7777).
   5. Hosting: the same UPnP paragraph as `README.txt` section 5.
   6. Playing together: everyone needs the build from the same commit, tarball or Windows zip; there is no version check.
   7. Settings and uninstalling: settings live in `configs/` inside the folder; delete the folder to uninstall.
   Numbers: 7777 is `net_port` in `configs/default.server.cfg`; 2.43 is the glibc of the dev image's `ubuntu:26.04`, confirmed by the script's "glibc floor" line in P-WIN-08.
6. `tools/package-linux.sh`, executable (`chmod +x`), verbatim. Docker is not reachable from the agents' sandbox: do not try to run it or work around that; check it with `bash -n tools/package-linux.sh` only. Its first real run is playtest step P-WIN-08.
   ```bash
   #!/usr/bin/env bash
   # Builds the Linux playtest tarball in the dev image (tools/docker/Dockerfile), so its glibc and
   # libstdc++ floor is that image's and not the host's, copies it to dist-out/, then unpacks it in
   # the stock image the dev image is built from (no dev packages) and fails if the client has an
   # unresolved library.
   #
   #   tools/package-linux.sh        # -> dist-out/unbound-linux-x64.tar.gz
   #
   # Needs docker. Bazel's convenience symlinks in the checkout are left alone, so the host's
   # bazel-bin and ./play keep pointing at the host build.
   set -euo pipefail
   root="$(cd "$(dirname "$0")/.." && pwd)"
   name=unbound-linux-x64.tar.gz
   stock_image="$(sed -n 's/^FROM //p' "$root/tools/docker/Dockerfile" | head -n 1)"

   "$root/tools/docker/run.sh" bash -euo pipefail -c '
       symlinks=--experimental_convenience_symlinks=ignore
       bazel build "$symlinks" //dist:unbound_linux_tar
       bin="$(bazel info "$symlinks" bazel-bin)"
       mkdir -p dist-out
       cp -f "$bin/dist/'"$name"'" dist-out/
       printf "glibc floor: %s\n" "$(objdump -T "$bin/src/unbound/app/main" | grep -o "GLIBC_[0-9.]*" | sort -uV | tail -n 1)"
   '

   docker run --rm -v "$root/dist-out:/pkg:ro" "$stock_image" bash -euo pipefail -c '
       cd /tmp
       tar -xzf /pkg/'"$name"'
       test -x unbound/unbound
       ldd unbound/unbound | tee ldd.txt
       if grep -q "not found" ldd.txt; then echo "FAIL: unresolved library" >&2; exit 1; fi
   '
   echo "OK: $root/dist-out/$name"
   ```

No threads, config keys, bindings, wire or map format are touched.

### Public API sketch

No C++ declaration changes. The contract the tester reads is the comment above each target in `dist/BUILD.bazel`; write these comments as given (they replace Doxygen here).

```
# The Linux client and its SDL library, placed the way the unpacked folder expects:
# unbound/unbound (the client, mode 0755) and unbound/libSDL3.so.0 (mode 0755). The client's
# RUNPATH contains $ORIGIN, so it loads the libSDL3.so.0 beside itself before any system copy.
# Linux-only: //third_party/sdl3:runtime_so does not exist elsewhere.
pkg_files(
    name = "linux_bin",
    srcs = [
        "//src/unbound/app:main",
        "//third_party/sdl3:runtime_so",
    ],
    attributes = pkg_attributes(mode = "0755"),
    include_runfiles = False,
    prefix = "unbound",
    renames = {
        "//src/unbound/app:main": "unbound",
    },
    target_compatible_with = ["@platforms//os:linux"],
)

# `bazel build //dist:unbound_linux_tar` writes bazel-bin/dist/unbound-linux-x64.tar.gz, a gzip
# tar (not a zip: a zip loses the executable bit). Its file entries are exactly:
#   unbound/unbound, unbound/libSDL3.so.0,
#   unbound/README.txt (the bytes of dist/README-linux.txt),
#   unbound/unbound.portable,
#   and everything :data holds: unbound/maps/<file> for each file of //maps:all_fpsmaps and
#   //maps:internal_maps, unbound/sounds/<path> for each file of //sounds:voice_samples (path
#   relative to sounds/), unbound/configs/<file> for each file of //configs:default_cfgs.
# No entry appears twice. Unpacked anywhere, `ldd unbound/unbound` (LD_LIBRARY_PATH unset)
# resolves libSDL3.so.0 to the unpacked unbound/libSDL3.so.0 and reports nothing "not found" on
# a machine with the build machine's glibc and libstdc++ or newer.
# tools/package-linux.sh builds it in the dev image for a defined glibc floor.
pkg_tar(
    name = "unbound_linux_tar",
    srcs = [
        ":data",
        ":linux_bin",
        ":linux_docs",
    ],
    extension = "tar.gz",
    package_file_name = "unbound-linux-x64.tar.gz",
    target_compatible_with = ["@platforms//os:linux"],
)
```

Comment for `:data` (changed contract): "The OS-independent half of the portable folder: maps, sounds, default configs and the unbound.portable marker. Each package adds its own README.txt."
Comment for `:windows_docs`: "The Windows README, shipped as unbound/README.txt in the zip."
Comment for `:linux_docs`: "The Linux README, shipped as unbound/README.txt in the tarball."

### Blast radius

- `//src/unbound/app:main`: 3 dependents today (itself, `//dist:windows_bin`, `//dist:unbound_windows_zip`), 5 after. The `linkopts` line relinks the client only.
- `third_party/sdl3/BUILD.bazel`: `:sdl3_linux` has 113 dependents and is not edited; the appended `:runtime_so` has 3 (itself, `linux_bin`, the tarball). Nothing recompiles.
- `//dist:data`: 4 dependents (`data`, `data_zip`, `layout_test`, `unbound_windows_zip`).
- No header changes. Size: 6 coder files, 2 tester files (`dist/linux_layout_test.py`, `dist/BUILD.bazel`), modules `dist` plus one-line BUILD edits in `app` and `third_party/sdl3`; about 30 coder turns.

### Derived data

None: no hold tables, layouts, baked maps, kernel hash, snapshot or replay version are touched. The Windows zip's content is unchanged (README moves between two of its `srcs`), but that cannot be built on Linux: P-WIN-10.

## Acceptance criteria

- `bazel build --config=quiet //dist:unbound_linux_tar` succeeds on Linux and writes `bazel-bin/dist/unbound-linux-x64.tar.gz`.
- `tar -tvzf` on it shows `unbound/unbound` and `unbound/libSDL3.so.0` as `-rwxr-xr-x`, `unbound/README.txt` and `unbound/unbound.portable`, and no duplicate path.
- `readelf -d bazel-bin/src/unbound/app/main | grep RUNPATH` shows a bare `$ORIGIN` entry besides the `_solib_k8` ones.
- `bazel query 'deps(//dist:unbound_windows_zip, 1)'` lists `//dist:windows_docs`, and `dist/README.txt` is in no other target's `srcs`.
- `dist/README-linux.txt` covers the seven points of Design item 5 in order.
- `tools/package-linux.sh` equals the script in Design item 6, is executable, and `bash -n` accepts it.
- `tools/docker/Dockerfile`, `tools/docker/run.sh` and the `cmake()` rule in `third_party/sdl3/BUILD.bazel` are unchanged in the diff.
- `tools/run_tests.sh --config=quiet`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tester adds `dist/linux_layout_test.py` and a `py_test` `//dist:linux_layout_test` (Linux-only, `legacy_create_init = False`, data: `:unbound_linux_tar`, `README-linux.txt`, and the four label deps `:layout_test` uses), from the comments in `dist/BUILD.bazel`.

- Entry list: the set of non-directory entries equals the documented set, with the data part derived from the test's own data deps as `layout_test.py` does (never a literal file list). Classes: client, library, README, marker, maps, sounds, configs; each class non-empty.
- No path occurs twice in the archive's member list.
- Mode: the `unbound/unbound` entry has the owner-execute bit set. Boundary: `unbound/README.txt` does not need it and is not asserted either way.
- README: the `unbound/README.txt` entry's bytes equal `dist/README-linux.txt`.
- Smoke (end to end): extract into `TEST_TMPDIR`, run `ldd` on the extracted `unbound/unbound` with `LD_LIBRARY_PATH` removed from the environment; the `libSDL3.so.0` line names a path inside the extracted folder and no line contains "not found". `ldd` belongs to glibc and is on the host and in the dev image.
- `:layout_test` keeps passing with the coder's edit: `:data_zip` holds no `unbound/README.txt`.
- Do not test: README wording, the number of maps, sounds or configs, file sizes, the glibc number, the other RUNPATH entries, mtimes or owners in the tar, `tools/package-linux.sh` (needs docker).

## Playtest steps

- P-WIN-08 Linux tarball build (developer machine, docker running): `tools/package-linux.sh`. Correct: ends with `OK: .../dist-out/unbound-linux-x64.tar.gz`, prints `glibc floor: GLIBC_2.43`, the `ldd` listing has no "not found", and afterwards `./play` still starts (host `bazel-bin` untouched). Wrong: a build error in the container (report the first error line), a different floor (then the README's number is wrong; report it), or `bazel-bin` now pointing into `/home/dev`.
- P-WIN-09 Linux tarball on a fresh desktop (a VM or machine with Ubuntu 26.04 or Fedora 44, no dev tools, Vulkan driver present): unpack `dist-out/unbound-linux-x64.tar.gz` in the home folder, run `./unbound` in a terminal. Correct: the browser panel opens; "play" starts a local game with picture and sound; settings changed in the panel are in `unbound/configs/` afterwards. Then host from it and join with a Windows zip client built from the same commit, and the other way round. Wrong: "cannot open shared object file", no window on a Wayland session, no sound (report the desktop and whether `pipewire-alsa` is installed), or a join that fails only across the two OSes.
- P-WIN-10 Windows zip after the README move (Windows build PC): `bazel build //dist:unbound_windows_zip`. Correct: the zip still holds `unbound/README.txt` with the Windows text, once. Wrong: no README, or a duplicate-entry error.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green; all steps touch files no other open plan names.

1. `src/unbound/app/BUILD.bazel`: the `linkopts` select. Build `//src/unbound/app:main`; check the RUNPATH criterion.
2. `third_party/sdl3/BUILD.bazel`: append `:runtime_so`. Build it.
3. `dist/`: add `README-linux.txt`; in `BUILD.bazel` the loads, `data_docs` without README, `windows_docs` (and its place in the zip's `srcs`), `linux_docs`, `linux_bin`, `unbound_linux_tar`, the comments; update `layout_test.py` in the same commit. Build `//dist:all`, run `//dist:layout_test`, check the `tar -tvzf` criterion.
4. `tools/package-linux.sh`, mode 0755, `bash -n`.
5. Whole tree: `bazel build --config=quiet //...`, `tools/run_tests.sh --config=quiet`, the three merge-gate scripts.

Orchestrator after the merge: STATUS "Build, run, test" (the tarball, `tools/package-linux.sh`, floor = dev image), MAP "dist" (`:linux_bin`, `:unbound_linux_tar`, `:data` without README, `//third_party/sdl3:runtime_so`), PLAYTEST P-WIN-08 to -10.

## Out of scope / follow-ups

- Issue 26-09-03-06: native Wayland and PulseAudio/PipeWire in the packaged SDL.
- A lower glibc floor (an older package image) if a tester's distro needs it.
- `docs/backlog/ship-v0-and-packaging.md` row 6 and the draft on branch `plan/linux-dist-mvp` are the developer's to update or archive once this lands.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++; the BUILD comments carry the contract.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edits; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line (the script only through P-WIN-08).
- [x] Open questions empty.
