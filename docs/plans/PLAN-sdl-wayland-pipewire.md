# PLAN-sdl-wayland-pipewire: Wayland, PipeWire and PulseAudio in the packaged SDL

Status: ready
Pair: low
Backlog source: docs/backlog/linux-dist-mvp.md item 5 (on branch `plan/linux-dist-mvp`, commit `1e97373`); docs/issues/low-26-09-03-06-sdl3-wayland-pulse-backends.md
Concept sources: none in `guidance/`. `docs/TARGET.md` "Self-contained packaging" (the windowing and audio driver layer stays outside the binary: SDL loads it at run time).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Prerequisite: PLAN-linux-dist-mvp is merged (`tools/package-linux.sh`, `dist/README-linux.txt` and `//third_party/sdl3:runtime_so` exist). If PLAN-linux-server-dist has landed too, keep its lines in the script.

## Goal

A tarball built by `tools/package-linux.sh` opens a native Wayland window and plays sound through PipeWire or PulseAudio, instead of depending on XWayland and the ALSA compatibility layer.
A machine whose SDL build silently lacks these backends is noticed at test time and at package time, not on a tester's desktop.

## Scope

- In:
  - The dev image gets the headers SDL's configure needs for Wayland, PipeWire and PulseAudio.
  - SDL's configure finds system `.pc` files on Debian/Ubuntu's multiarch path as well as on `/usr/lib/pkgconfig`.
  - The documented contract of `//third_party/sdl3:sdl3_linux` names the backends it carries; `tools/package-linux.sh` fails when the packaged library lacks one.
  - `dist/README-linux.txt` states the new requirements. Issue 26-09-03-06 is closed.
- Out (non-goals and follow-ups):
  - No change to SDL's version, its `cache_entries`, or to which driver SDL prefers at run time.
  - No change to `ENV SDL_VIDEO_DRIVER=x11,offscreen` in the Dockerfile (the scene viewer's hidden window in the image).
  - No C++ source change, no `SDL_HINT_*` in the game.
  - Hermetic system headers (issue 26-09-03-07).

## Current state

- `third_party/sdl3/BUILD.bazel`: `cmake(name = "sdl3_linux")` with `cache_entries` only, no `env`. Backends keep SDL's defaults (wanted ON, loaded with `dlopen` at run time).
- The configure runs Bazel's own pkg-config (`PKG_CONFIG=.../external/pkgconf+/pkg-config` in the generated `build_script.sh`), whose default search path is `/usr/lib/pkgconfig:/usr/share/pkgconfig` (`@pkgconf//:BUILD.bazel`, `pkg_config_dir`). Debian and Ubuntu keep `.pc` files in `/usr/lib/x86_64-linux-gnu/pkgconfig`, which is not on that path.
- Probe `generated/probe/sdl-wayland-pipewire-1/` (BASE `cfeef4b`), on the developer's Manjaro host with no source change: `SDL_WAYLAND`, `SDL_WAYLAND_LIBDECOR`, `SDL_PIPEWIRE`, `SDL_PULSEAUDIO`, `SDL_X11`, `SDL_ALSA` all ON; run-time lists `video: wayland x11 kmsdrm offscreen dummy evdev`, `audio: pipewire pulseaudio alsa sndio jack disk dummy`; `libSDL3.so.0` NEEDED is `libm.so.6`, `libc.so.6` only, and it contains each of the strings `libwayland-client.so.0`, `libpipewire-0.3.so.0`, `libpulse.so.0`, `libasound.so.2`, `libX11.so.6`, `libdecor-0.so.0`, `libxkbcommon.so.0` once. So the host build already has every backend; STATUS's "X11 + ALSA only" and the issue describe the Ubuntu image, not this host. (The probe's sanity line expected the backends off and therefore failed; the numbers above are the unpatched build's own.)
- The same probe with `env = {"PKG_CONFIG_PATH": "/usr/lib/x86_64-linux-gnu/pkgconfig:/usr/lib/pkgconfig:/usr/share/pkgconfig"}`: identical configure result and run-time lists on the host, NEEDED unchanged, client builds.
- `tools/docker/Dockerfile` (`FROM ubuntu:26.04`) installs only the X11 and ALSA headers (`libasound2-dev libx11-dev libxcursor-dev libxext-dev libxfixes-dev libxi-dev libxrandr-dev libxss-dev libxtst-dev`). `tools/docker/run.sh` tags the image by the Dockerfile's hash, so an edit rebuilds it on the next run.
- Issue 26-09-03-06 has no code link (`grep -rn 'ISSUE 26-09-03-06'` finds none outside docs).

Not established: docker is not reachable from the planner's or the agents' sandbox, so nobody has seen the configure inside the image. P-WIN-13 is the first run.

## Design

Files: `third_party/sdl3/BUILD.bazel`, `tools/docker/Dockerfile`, `tools/package-linux.sh`, `dist/README-linux.txt` (edit); `docs/issues/low-26-09-03-06-sdl3-wayland-pulse-backends.md` (delete).

1. `third_party/sdl3/BUILD.bazel`, in `cmake(name = "sdl3_linux")` after `cache_entries`:
   ```
   # Bazel's own pkg-config searches /usr/lib/pkgconfig and /usr/share/pkgconfig; Debian and
   # Ubuntu keep their .pc files in the multiarch directory.
   env = {
       "PKG_CONFIG_PATH": "/usr/lib/x86_64-linux-gnu/pkgconfig:/usr/lib/pkgconfig:/usr/share/pkgconfig",
   },
   ```
   Replace the comment above the rule with the contract in the API sketch.
2. `tools/docker/Dockerfile`: add `libwayland-dev libxkbcommon-dev libdecor-0-dev libpulse-dev libpipewire-0.3-dev` to the `apt-get install` list (`libwayland-dev` brings `wayland-scanner`), and change the comment's sentence "The X11 and ALSA headers are what SDL3's CMake configure needs" to name X11, Wayland, ALSA, PulseAudio and PipeWire. Nothing else in the file changes.
3. `tools/package-linux.sh`: inside the dev-image block, after the `cp`, check the packaged library and print one line per backend:
   ```bash
   sdl="$(bazel info "$symlinks" execution_root)/$(bazel cquery "$symlinks" --output=files //third_party/sdl3:runtime_so)"
   for lib in libwayland-client.so.0 libpipewire-0.3.so.0 libpulse.so.0 libasound.so.2 libX11.so.6; do
       if strings -a "$sdl" | grep -cx "$lib" >/dev/null; then
           echo "SDL backend: $lib"
       else
           echo "FAIL: libSDL3.so.0 was built without $lib (missing -dev headers in the image?)" >&2
           exit 1
       fi
   done
   ```
   (`cquery --output=files` prints a path relative to the execution root. `strings` is in the image through `build-essential`. `grep -c`, not `grep -q`: under `pipefail` an early-exiting `grep -q` would kill `strings` and fail the pipeline on a match.) Extend the script's header comment by "and fails if the packaged SDL lacks the Wayland, PipeWire, PulseAudio, ALSA or X11 backend". Check with `bash -n` only; do not try to run docker.
4. `dist/README-linux.txt`, requirements point: replace the X11/XWayland and ALSA sentences by: the window uses Wayland or X11, whichever the desktop offers; on GNOME install `libdecor` (`libdecor-0-0` on Debian/Ubuntu) if the window has no title bar; sound uses PipeWire, PulseAudio or ALSA; to force one, start with `SDL_VIDEO_DRIVER=x11 ./unbound` or `SDL_AUDIO_DRIVER=alsa ./unbound`.
5. Delete the issue file.

No threads, config keys, bindings, wire or map format are touched.

### Public API sketch

No C++ declaration changes. The contract the tester reads is the comment above `sdl3_linux`:

```
# SDL3 built from source by CMake into a shared libSDL3.so.0 (@sdl3_src in MODULE.bazel).
# Contract of the built library on Linux:
#  - Its only NEEDED entries are libm.so.6 and libc.so.6: every windowing and audio backend is
#    loaded with dlopen at run time, none is linked.
#  - It carries the video backends Wayland and X11 and the audio backends PipeWire, PulseAudio
#    and ALSA: the file contains each of the names libwayland-client.so.0, libX11.so.6,
#    libpipewire-0.3.so.0, libpulse.so.0 and libasound.so.2 as a string.
# The configure switches a backend off silently when its -dev headers are missing on the build
# machine (libwayland-dev, libxkbcommon-dev, libdecor-0-dev, libpulse-dev, libpipewire-0.3-dev,
# libasound2-dev and the X11 set in tools/docker/Dockerfile, or the distro's equivalents); such
# a machine does not meet this contract.
cmake(name = "sdl3_linux", ...)
```

### Blast radius

- `//third_party/sdl3:sdl3_linux`: 113 dependents. The `env` line reruns SDL's CMake build once (about 1.5 minutes on the host, measured by the probe) and relinks and retests its dependents; no first-party source recompiles. It is sequencing step 1, alone in its commit.
- Size: 4 edited files, 1 deleted, tester 2 files; no first-party module; about 20 coder turns.

### Derived data

None in the tree. Outside it: the dev image is rebuilt on the next `tools/docker/run.sh` (the tag follows the Dockerfile), and a tarball built before this plan lacks the backends.

## Acceptance criteria

- `bazel build --config=quiet //third_party/sdl3:sdl3_linux` succeeds; `readelf -d` on its `libSDL3.so.0` shows exactly the NEEDED entries `libm.so.6` and `libc.so.6`.
- `strings -a` on that file lists each of the five names of the contract.
- The Dockerfile diff adds exactly the five packages and the comment change.
- `tools/package-linux.sh` contains the backend loop inside the dev-image block and passes `bash -n`.
- `dist/README-linux.txt` names Wayland, X11, PipeWire, PulseAudio, ALSA, the `libdecor` hint and both override variables.
- `docs/issues/low-26-09-03-06-sdl3-wayland-pulse-backends.md` is gone and `grep -rn '26-09-03-06' src tools third_party scripts dist` finds nothing.
- `tools/run_tests.sh --config=quiet` and the three merge-gate scripts pass.

## Test contract

Tester adds `third_party/sdl3/backends_test.py` and a `py_test` `//third_party/sdl3:backends_test` (Linux-only, `legacy_create_init = False`, data `:runtime_so`), from the comment above `sdl3_linux`.

- Backend names: for each of the five names, the library's bytes contain the name. One case per name, so a failure says which backend is missing.
- Nothing linked: run `ldd` on the library (`LD_LIBRARY_PATH` removed); every output line names one of `linux-vdso`, `libm.so.6`, `libc.so.6`, `ld-linux-x86-64.so.2`, and none says "not found". (`ldd` lists transitive libraries, and the documented two bring only these.)
- Do not test: SDL's version, the library's size, the order of SDL's driver lists, `libdecor` or `libxkbcommon` (not in the contract), anything that needs a display, a sound server or docker.

This test fails on a build machine without the headers; that is its purpose.

## Playtest steps

- P-WIN-13 Package with backends (developer machine, docker running): `tools/package-linux.sh`. Correct: the image is rebuilt once, five `SDL backend: ...` lines are printed, then `OK: ...`. Wrong: `FAIL: libSDL3.so.0 was built without <name>`; then report the name and the lines for it in the image's `bazel-bin/third_party/sdl3/sdl3_linux_foreign_cc/CMake.log` (`tools/docker/run.sh bash`, build `//third_party/sdl3:sdl3_linux --output_groups=+CMake_logs`).
- P-WIN-14 Tarball on a Wayland desktop (GNOME or KDE Wayland session, PipeWire, from P-WIN-13's tarball): start `SDL_VIDEO_DRIVER=wayland SDL_AUDIO_DRIVER=pipewire ./unbound`, play a local game. Correct: window with a title bar, mouselook captures the pointer, fullscreen toggles, sound plays. Then start plain `./unbound`: same result. Wrong: "wayland not available" or "pipewire not available" on the console, no title bar (note whether `libdecor` is installed), a pointer that leaves the window during mouselook, or sound only with `SDL_AUDIO_DRIVER=alsa`.

## Sequencing

1. `third_party/sdl3/BUILD.bazel`: `env` and the contract comment. Build `//third_party/sdl3:sdl3_linux` and `//src/unbound/app:main`; check the two library criteria. Commit alone.
2. `tools/docker/Dockerfile`: packages and comment.
3. `tools/package-linux.sh`: backend loop, header comment; `bash -n`.
4. `dist/README-linux.txt`; delete the issue file. Run `//dist/...` tests (the README bytes are compared by `linux_layout_test` against the file, so no test edit is needed).
5. Whole tree: build, `tools/run_tests.sh --config=quiet`, merge gates.

Steps 2 to 4 touch disjoint files and do not depend on step 1.

Orchestrator after the merge: STATUS "Build, run, test" ("X11 + ALSA only" becomes the five backends and the header requirement), PLAYTEST P-WIN-13 and -14, README.md's Docker section if it lists the image's contents.

## Out of scope / follow-ups

- `libdbus-1-dev` and `libudev-dev` in the image (the host build has `SDL_DBUS` and `SDL_LIBUDEV` on; the image's will not): desktop portal settings and controller hotplug, neither used by the game today.
- Issue 26-09-03-07 (hermetic build inputs): the system headers stay a host dependency.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++; the BUILD comment carries the contract.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. (The image's configure is the stated exception.)
- [x] Premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the 113-dependent target is a step of its own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line (the image only through P-WIN-13).
- [x] Open questions empty.
