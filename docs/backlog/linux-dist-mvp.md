# Linux tarball for playtesters (MVP)

Draft for a small playtest group, not a release: no updates, no version check, no installer.
The Linux half of PLAN-packaging Phase 3, cut down to what a friend needs to unpack and play.

## Goal

`bazel build //dist:unbound_linux_tar` produces `unbound-linux-x64.tar.gz`.
A tester on a current desktop distro with no dev tools unpacks it anywhere writable, runs `./unbound`, and gets the same browser front door (configure / play / host / connect) as the Windows zip.

## What goes in

- `unbound/unbound` (the client, `//src/unbound/app:main` renamed), executable bit kept.
- `unbound/libSDL3.so.0` beside it (`//third_party/sdl3:sdl3_linux`).
- `//dist:data` unchanged: `maps/`, `configs/default.*.cfg`, `unbound.portable`, plus a Linux README.
- Tarball (`pkg_tar`), not zip: zip loses the executable bit.

## Known work

1. `dist/BUILD.bazel`: `linux_bin` pkg_files + `pkg_tar`, `target_compatible_with` Linux, mirroring the Windows rules.
2. The client finds SDL beside itself: `-Wl,-rpath,$ORIGIN` on the Linux link of `//src/unbound/app:main` (today the rpath only points into Bazel's `_solib_k8`, so a copied binary fails with "libSDL3.so.0: cannot open shared object file"). A `LD_LIBRARY_PATH` launcher script is the fallback.
3. `-static-libstdc++ -static-libgcc` on the client link, so a tester's older libstdc++ does not matter.
4. glibc floor: the binary needs at least the builder's glibc. A build on Arch or in the `ubuntu:26.04` dev image will not start on Ubuntu 22.04/24.04 or Debian 12. Build the package in an Ubuntu 22.04 container (glibc 2.35) with clang-21 from apt.llvm.org.
5. SDL backends: SDL3 is built from source and compiles in only the backends whose `-dev` headers are on the build machine. The dev image has X11 and ALSA only. The package container also needs `libwayland-dev libxkbcommon-dev libdecor-0-dev libpulse-dev libpipewire-0.3-dev`, so testers get native Wayland and PulseAudio/PipeWire sound.
6. `dist/README-linux.txt` (or a Linux section in README.txt): Vulkan driver required, folder must be writable, UDP 7777 for hosting (ufw/firewalld), same build for everyone.
7. A one-command script (`tools/package-linux.sh`) that runs the container build and copies the tarball to `dist-out/`, like `build.ps1 -Package`.
8. `dist/layout_test.py` (or a sibling) asserts the tarball's entry list and that `unbound` is executable.

## Acceptance

- `ldd unbound` inside a stock `ubuntu:22.04` container (no dev packages) resolves everything except the Vulkan/X11/Wayland/audio libraries SDL dlopens.
- A fresh Linux desktop (VM is fine) unpacks, runs, opens the browser panel, plays a local game with sound.
- A Linux tarball client joins a Windows zip host from the same commit and vice versa.

## Caveats testers live with

- Vulkan only (SPIR-V shaders): Mesa or the NVIDIA driver must provide it; no Vulkan, no game.
- x86-64 only.
- Settings live inside the unpacked folder (portable marker), so not `/opt` or another read-only place.
- The browser panel opens via `xdg-open`; a bare window manager without it needs the URL copied from the console.
- No version check: every player needs the tarball/zip from the same commit.

## Decide first

- glibc floor: build in the Ubuntu 22.04 container (works on every current distro), or skip it because all testers run a rolling/new distro (then build on the dev machine and drop item 4)?
- Package the dedicated server too, or client only as in PLAN-packaging (the client already carries `--host` / `--serve`)?

## Out

AppImage/Flatpak, code signing, a version stamp, ARM64, XDG config locations, `unbound-server` artifact. The hermetic toolchain (issue 26-09-03-07) is not a prerequisite: the container pins the compiler for this artifact.
