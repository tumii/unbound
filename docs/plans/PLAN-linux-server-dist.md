# PLAN-linux-server-dist: Linux dedicated-server tarball

Status: ready
Pair: low
Backlog source: developer request in the planning session of PLAN-linux-dist-mvp ("a dedicated-server only distribution"); it lifts "`unbound-server` artifact" out of the Out list of docs/backlog/linux-dist-mvp.md (branch `plan/linux-dist-mvp`, commit `1e97373`)
Concept sources: none in `guidance/`. `docs/TARGET.md` "Self-contained packaging", "Client / server split". docs/backlog/ship-v0-and-packaging.md binding decision 7 (a server with the browser panel) is not touched: this artifact is configured through `configs/` only.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Prerequisite: PLAN-linux-dist-mvp is merged (`dist/BUILD.bazel` loads `pkg_attributes` and `pkg_tar`, `tools/package-linux.sh` exists).

## Goal

`bazel build //dist:unbound_server_linux_tar` produces `unbound-server-linux-x64.tar.gz`: the headless server with maps and default configs, for someone who hosts on a machine without a display and does not want the client, its SDL library or its sounds.
`tools/package-linux.sh` builds and checks it together with the client tarball.

## Scope

- In:
  - `//dist:unbound_server_linux_tar`: `unbound-server/unbound-server` (`//src/unbound/app:server_main`), `maps/`, `configs/`, an empty `replays/`, `README.txt`.
  - `dist/README-server.txt`.
  - `tools/package-linux.sh` builds, copies and checks both tarballs.
- Out (non-goals and follow-ups):
  - A Windows server zip.
  - The browser config panel in the server, start/stop/kick actions (binding decision 7 needs its own draft).
  - A lower glibc floor, a static binary, a container image, a systemd unit.
  - Any C++ change, any change to `:data`, the client tarball or the Windows zip.

## Current state

- `//src/unbound/app:server_main` (`src/unbound/app/server_main.cpp`, `BUILD.bazel` target `server_main`): links no SDL; data deps `//maps:all_fpsmaps`, `//maps:internal_maps`. It resolves `configs`, `config.map_path` and `replays` through `platform::resolveRuntimePath` (executable's directory first; a path found under no root is created in the working directory, `platform/paths.hpp`). It reads `--port`, `--config-dir`, `--config <name>` (`app/cli_args.hpp`) and does not read `unbound.portable`.
- `configs/default.server.cfg`: `map_path = maps/drop.fpsmap`, `net_port = 7777`, `record_replays = true`, `upnp = true`. `//configs:default_cfgs` holds the `default.*.cfg` files and the presets `rabbit.server.cfg`, `ftdm.server.cfg`.
- `dist/BUILD.bazel` after PLAN-linux-dist-mvp: `data_maps` and `data_configs` carry the fixed prefix `unbound/...`, so the server's folder needs its own two `pkg_files`.
- Probe `generated/probe/linux-server-dist-1/` (BASE `cfeef4b`, sanity line passed, no fixes), with the BUILD blocks below:
  - Tarball entries besides maps and configs: `unbound-server/README.txt` (0644), `unbound-server/replays/` (directory, 0755), `unbound-server/unbound-server` (0755); no duplicate.
  - The binary's NEEDED: `libstdc++.so.6`, `libm.so.6`, `libgcc_s.so.1`, `libc.so.6`, `ld-linux-x86-64.so.2`; no RUNPATH; `ldd` resolves all.
  - Started from an empty foreign working directory: `[server] map '<folder>/maps/drop.fpsmap'`, `[serve] 'unbound server' on udp/<port> -- ...`, `[serve] recording replays to <folder>/replays (low)`; no `[config]` seeding note; a `.ubreplay` appeared in `<folder>/replays`; the working directory stayed empty. Without the shipped `replays/` directory the recordings would go to the working directory (the `resolveRuntimePath` rule above).
  - `--config rabbit`: loads `maps/rabbit_hole.fpsmap`, prints one fallback note per domain without a `rabbit.<domain>.cfg`, writes `configs/active.cfg` (all domains `= rabbit`) and `configs/rabbit.player.cfg` inside the folder. The selection therefore persists for later starts.
- The server built on the developer's machine needs `GLIBC_2.43`, like the client; the dev image (`ubuntu:26.04`) is the build environment (developer decision in PLAN-linux-dist-mvp, kept here).
- STATUS "Build, run, test" and MAP "dist" describe the package; no issue is touched.

## Design

Files: `dist/BUILD.bazel`, `tools/package-linux.sh` (edit); `dist/README-server.txt` (new). `dist` gains the edge to `app:server_main`; nothing depends on `dist`.

1. `dist/BUILD.bazel`: add `"pkg_mkdirs"` to the `mappings.bzl` load and append the blocks of the API sketch.
2. `dist/README-server.txt`, plain text, numbered like `dist/README.txt`, in this order:
   1. Start: `tar -xzf unbound-server-linux-x64.tar.gz`, then `./unbound-server/unbound-server` (any working directory; it reads and writes only inside its folder, which must be writable). It runs in the foreground and prints `[serve] '<name>' on udp/<port>`; Ctrl-C stops it. Keep it running with `tmux` or a service of your own.
   2. Requirements: x86-64; glibc 2.43 or newer (Ubuntu 26.04, Fedora 44, current Arch); no GPU, display or sound. On an older distro run it in a container: `docker run --rm -it --network host -v "$PWD/unbound-server:/srv/unbound-server" ubuntu:26.04 /srv/unbound-server/unbound-server`.
   3. Network: UDP 7777 must reach the machine (`ufw allow 7777/udp`, `firewall-cmd --add-port=7777/udp`, or the provider's firewall). `--port N` picks another port. At home the server asks the router to open the port (UPnP) and prints whether that worked.
   4. Settings: `configs/default.server.cfg` lists every key (map, mode, player limit, bots, limits). To change them, copy it to `configs/<name>.server.cfg`, edit the copy and start once with `--config <name>`; the choice is remembered in `configs/active.cfg`, and `--config default` goes back. Shipped presets: `--config rabbit`, `--config ftdm`.
   5. Replays: every match is recorded into `replays/`; set `record_replays = false` to stop that, and delete old files when the folder grows.
   6. Players need the client build from the same commit; there is no version check.
   7. Uninstall: delete the folder.
3. `tools/package-linux.sh` becomes (the whole file; if PLAN-sdl-wayland-pipewire landed first, keep its backend loop after the `cp` loop):
   ```bash
   #!/usr/bin/env bash
   # Builds the Linux playtest tarballs (client and dedicated server) in the dev image
   # (tools/docker/Dockerfile), so their glibc and libstdc++ floor is that image's and not the
   # host's, copies them to dist-out/, then unpacks them in the stock image the dev image is built
   # from (no dev packages) and fails if either executable has an unresolved library.
   #
   #   tools/package-linux.sh   # -> dist-out/unbound-linux-x64.tar.gz
   #                            #    dist-out/unbound-server-linux-x64.tar.gz
   #
   # Needs docker. Bazel's convenience symlinks in the checkout are left alone, so the host's
   # bazel-bin and ./play keep pointing at the host build.
   set -euo pipefail
   root="$(cd "$(dirname "$0")/.." && pwd)"
   names=(unbound-linux-x64.tar.gz unbound-server-linux-x64.tar.gz)
   stock_image="$(sed -n 's/^FROM //p' "$root/tools/docker/Dockerfile" | head -n 1)"

   "$root/tools/docker/run.sh" bash -euo pipefail -c '
       symlinks=--experimental_convenience_symlinks=ignore
       bazel build "$symlinks" //dist:unbound_linux_tar //dist:unbound_server_linux_tar
       bin="$(bazel info "$symlinks" bazel-bin)"
       mkdir -p dist-out
       for name in "$@"; do cp -f "$bin/dist/$name" dist-out/; done
       for exe in main server_main; do
           printf "glibc floor (%s): %s\n" "$exe" "$(objdump -T "$bin/src/unbound/app/$exe" | grep -o "GLIBC_[0-9.]*" | sort -uV | tail -n 1)"
       done
   ' package "${names[@]}"

   docker run --rm -v "$root/dist-out:/pkg:ro" "$stock_image" bash -euo pipefail -c '
       cd /tmp
       for name in "$@"; do tar -xzf "/pkg/$name"; done
       for exe in unbound/unbound unbound-server/unbound-server; do
           test -x "$exe"
           ldd "$exe" | tee ldd.txt
           if grep -q "not found" ldd.txt; then echo "FAIL: unresolved library in $exe" >&2; exit 1; fi
       done
   ' verify "${names[@]}"
   for name in "${names[@]}"; do echo "OK: $root/dist-out/$name"; done
   ```
   Docker is not reachable from the agents' sandbox: check with `bash -n` only, do not try to run it or work around that.

Numbers: 7777 is `net_port` in `configs/default.server.cfg`; 2.43 is the dev image's glibc, confirmed by the script's "glibc floor" lines in P-WIN-11.

### Public API sketch

No C++ declaration changes. The contract the tester reads is the comment above each target in `dist/BUILD.bazel`; write the comments as given.

```
# The dedicated server's own data, in its own folder (the :data_* rules carry the client
# folder's prefix): every baked map with internal_maps.txt, and the default configs with the
# shipped server presets.
pkg_files(
    name = "server_maps",
    srcs = [
        "//maps:all_fpsmaps",
        "//maps:internal_maps",
    ],
    prefix = "unbound-server/maps",
    strip_prefix = strip_prefix.from_pkg(),
)

pkg_files(
    name = "server_configs",
    srcs = ["//configs:default_cfgs"],
    prefix = "unbound-server/configs",
    strip_prefix = strip_prefix.from_pkg(),
)

# The server README, shipped as unbound-server/README.txt.
pkg_files(
    name = "server_docs",
    srcs = ["README-server.txt"],
    prefix = "unbound-server",
    renames = {"README-server.txt": "README.txt"},
)

# An empty replays directory beside the server, so recordings land in the unpacked folder
# whatever the working directory is (a runtime path found under no root is created in the
# working directory).
pkg_mkdirs(
    name = "server_dirs",
    dirs = ["unbound-server/replays"],
)

# The headless server as unbound-server/unbound-server, mode 0755. It links no SDL, so no
# library ships beside it.
pkg_files(
    name = "server_bin",
    srcs = ["//src/unbound/app:server_main"],
    attributes = pkg_attributes(mode = "0755"),
    include_runfiles = False,
    prefix = "unbound-server",
    renames = {
        "//src/unbound/app:server_main": "unbound-server",
    },
    target_compatible_with = ["@platforms//os:linux"],
)

# `bazel build //dist:unbound_server_linux_tar` writes
# bazel-bin/dist/unbound-server-linux-x64.tar.gz, a gzip tar. Its file entries are exactly:
#   unbound-server/unbound-server,
#   unbound-server/README.txt (the bytes of dist/README-server.txt),
#   unbound-server/maps/<file> for each file of //maps:all_fpsmaps and //maps:internal_maps,
#   unbound-server/configs/<file> for each file of //configs:default_cfgs.
# It also holds the directory entry unbound-server/replays/ with nothing under it. It holds no
# sounds, no unbound.portable and no libSDL3. No entry appears twice. Unpacked anywhere,
# `ldd unbound-server/unbound-server` reports nothing "not found" on a machine with the build
# machine's glibc and libstdc++ or newer, and names no libSDL3.
# tools/package-linux.sh builds it in the dev image for a defined glibc floor.
pkg_tar(
    name = "unbound_server_linux_tar",
    srcs = [
        ":server_bin",
        ":server_configs",
        ":server_dirs",
        ":server_docs",
        ":server_maps",
    ],
    extension = "tar.gz",
    package_file_name = "unbound-server-linux-x64.tar.gz",
    target_compatible_with = ["@platforms//os:linux"],
)
```

### Blast radius

- `//src/unbound/app:server_main`: 1 dependent today (itself), 3 after (`server_bin`, the tarball). Not edited; nothing recompiles.
- No header changes. Size: 3 coder files, 2 tester files (`dist/server_layout_test.py`, `dist/BUILD.bazel`), one package; about 20 coder turns.

### Derived data

None. The client tarball, the Windows zip and `:data` are unchanged.

## Acceptance criteria

- `bazel build --config=quiet //dist:unbound_server_linux_tar` succeeds on Linux and writes `bazel-bin/dist/unbound-server-linux-x64.tar.gz`.
- `tar -tvzf` on it shows `unbound-server/unbound-server` as `-rwxr-xr-x`, `unbound-server/README.txt`, the directory `unbound-server/replays/`, no `sounds/`, no `libSDL3.so.0`, no `unbound.portable`, no duplicate path.
- `dist/README-server.txt` covers the seven points of Design item 2 in order.
- `tools/package-linux.sh` equals the script in Design item 3 (plus the backend loop if that plan landed), is executable, and `bash -n` accepts it.
- The diff touches no file outside `dist/` and `tools/package-linux.sh`; the existing `dist` targets are unchanged apart from the load line.
- `tools/run_tests.sh --config=quiet`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tester adds `dist/server_layout_test.py` and a `py_test` `//dist:server_layout_test` (Linux-only, `legacy_create_init = False`, data: `:unbound_server_linux_tar`, `README-server.txt`, `//maps:all_fpsmaps`, `//maps:internal_maps`, `//configs:default_cfgs`), from the comments in `dist/BUILD.bazel`.

- Entry list: the set of non-directory entries equals the documented set, the data part derived from the test's own data deps (never a literal file list). Classes: server, README, maps, configs; each non-empty. The exact set already excludes sounds, the marker and SDL; no separate negative cases.
- Replays: a directory entry `unbound-server/replays` exists and no entry lies under it.
- No path occurs twice in the member list.
- Mode: `unbound-server/unbound-server` has the owner-execute bit.
- README: the entry's bytes equal `dist/README-server.txt`.
- Smoke: extract into `TEST_TMPDIR`, run `ldd` on the extracted server with `LD_LIBRARY_PATH` removed; no line contains "not found" and none contains "libSDL3".
- Do not test: starting the server (it binds a UDP port and never exits; the start from a foreign directory is the probe's and P-WIN-12's), README wording, the number of maps or configs, sizes, the glibc number, mtimes or owners, `tools/package-linux.sh`.

## Playtest steps

- P-WIN-11 Both tarballs (developer machine, docker running): `tools/package-linux.sh`. Correct: two `glibc floor (...): GLIBC_2.43` lines, two `ldd` listings without "not found" (the server's without `libSDL3`), two `OK:` lines. Wrong: a missing tarball in `dist-out/`, a different floor, or `FAIL: unresolved library in ...`.
- P-WIN-12 Server tarball on a headless machine (Ubuntu 26.04 VM or VPS, or the README's container line on an older distro; UDP 7777 open): unpack in the home folder, `cd /` and start it by its full path. Correct: `[server] map '.../unbound-server/maps/drop.fpsmap'`, a client from the same commit joins by address and plays, after the match a `.ubreplay` is in `unbound-server/replays/`, and nothing was created in `/`. Stop it, start with `--config rabbit`: the rabbit map loads; start again without flags: still rabbit; `--config default`: back to `drop`. Wrong: "Failed to load map", a `replays` or `configs` folder outside `unbound-server/`, or a client that cannot join although the port is open.

## Sequencing

1. `dist/README-server.txt` and the `dist/BUILD.bazel` blocks (one commit). Build `//dist:all`; check the `tar -tvzf` criterion.
2. `tools/package-linux.sh`; `bash -n`.
3. Whole tree: `bazel build --config=quiet //...`, `tools/run_tests.sh --config=quiet`, the three merge-gate scripts.

`dist/BUILD.bazel` and `tools/package-linux.sh` are also edited by PLAN-linux-dist-mvp (before this plan) and `tools/package-linux.sh` by PLAN-sdl-wayland-pipewire: run the three one after another, not in parallel.

Orchestrator after the merge: STATUS "Build, run, test" (the server tarball), MAP "dist" (`server_*` targets, `:unbound_server_linux_tar`), PLAYTEST P-WIN-11 and -12.

## Out of scope / follow-ups

- The client folder has the same replay rule: without a `replays/` directory beside `unbound` (or `unbound.exe`), recordings go to the working directory. Ship the empty directory in the client tarball and the Windows zip too.
- A server that runs on older LTS distros without a container (static libstdc++ and an older build image).
- Binding decision 7: the browser panel and admin actions in the server.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++; the BUILD comments carry the contract.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edits; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line (the script only through P-WIN-11).
- [x] Open questions empty.
