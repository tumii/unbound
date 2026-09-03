# PLAN-packaging: Windows port + distributables

Status: draft (Phase 2 needs the developer at the Windows box for the mp-units spike before a coder can be briefed; Phase 3's prerequisite PLAN-hermetic-toolchain landed 2026-09-02)
Backlog source: none (developer, 2026-08-03; re-cut 2026-09-02 — the hermetic toolchain moved to PLAN-hermetic-toolchain.md)
Concept sources: `docs/TARGET.md` "Self-contained packaging", "Client / server split"; `docs/GUIDELINES.md` "runnable via linux (primary development platform) and windows (test platform with highest user count)"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`unbound` becomes downloadable artifacts for **Linux x86-64 and Windows x86-64** — for v0 the **client only** (developer 2026-09-02): the client carries `--host` / `--serve`, so hosting needs no second download. The dedicated `unbound-server` artifact is post-v0 (see "Server artifact", below). Feeds PLAN-ship-v0 §1–2.

## Scope

- In (Phase 2): the Windows build-and-test machine, the mp-units spike, the Windows arms of `src/unbound/platform/`, a Bazel Windows platform/toolchain config, the D3D12 y-up check, first-run friction documented.
- In (Phase 3): a Linux tarball and a Windows zip of the client with `maps/`, `configs/`, SDL beside the binary; a glibc floor via an old-distro build container; the README lines for SmartScreen and the firewall prompt.
- Out: `unbound-server` artifacts, the web-configurable standalone server (needs a server-flavoured action set — its own backlog draft, see below), code signing, installers, AppImage, Android/ARM64 (evaluated, below), the version stamp (decision below).

## Landed (summary only — detail in STATUS.md)

Phase 0: `src/unbound/platform/` seam (`socket.hpp` + `socket_types.hpp`, `process.hpp`, `paths.hpp`; POSIX arms; `select()` on `@platforms//os` with no default arm), `app:server_main` linking no SDL, assets resolved relative to the executable, `app/net_launch` split into `cli_args` + `launch`. Phase 1 (hermetic toolchain) is **PLAN-hermetic-toolchain.md**; `tools/toolchain/windows-setup.md` + `windows-setup.ps1` (the Phase 2 checklist) exist.

## Binding decisions

1. Platform shims: one header, one `.cpp` per OS, `select()` with no default arm, no `#ifdef` above `platform/` (landed; Phase 2 adds `*_windows.cpp` only).
2. SDL ships **beside the binary** — `libSDL3.so.0` with `$ORIGIN` rpath on Linux (built shared by PLAN-hermetic-toolchain), `SDL3.dll` on Windows (SDL's prebuilt). Everything else static. This is the reading of TARGET's "static-link everything but the GPU/windowing driver layer" that exempts SDL; TARGET is not edited.
3. User-writable config moves to the OS location (`%APPDATA%` / `$XDG_CONFIG_HOME`) **only** when the install dir is read-only — Phase 3; today's "seed `configs/` in the working directory" stays right for a dev checkout.
4. Remote admin of a headless server = SSH tunnel to the loopback-bound panel. No network-exposed panel.
5. **No code signing for v0**; document the SmartScreen click-through.
6. **Version stamp: not for v0.** Dev magic stays; the download page states that client and server must come from the same release (the wire format already requires it). Revisit when a second release exists.
7. **Server artifact (post-v0): `unbound-server` links the browser config panel** (developer 2026-09-02: "standalone server should be configurable via web interface"). Linking `serve:config_server` is free (its deps are `config` + `net`, no SDL), but the panel's start actions are the client's front door (`local | host | connect | serve`); a headless server wants start/stop/restart, change map, kick — that action set is a design item and needs a backlog draft before it is planned. Until then the server reads `configs/` and is administered over the tunnel of decision 4.

## Phase 2 — Windows

**Gate: the mp-units spike** (`tools/toolchain/windows-setup.md` step 8) must pass before any port work: build mp-units + fmt + `//src/unbound/physics/...` with **clang-cl against the MSVC STL** (`/clang:-ffp-contract=off` carries over). If it fails, everything downstream is re-planned; nothing else in this phase is started. The developer runs it on the Windows box (set up per the checklist; OpenSSH server so `ssh winbox bazel test //...` works from Linux). Outcome recorded in STATUS by the orchestrator; only then does this phase get a coder brief with an API sketch and test contract for the shims.

Then, in one plan revision:
- Bazel Windows platform + toolchain config in `.bazelrc` (`--config=windows`), `NOMINMAX` / `WIN32_LEAN_AND_MEAN` where Windows headers land.
- `platform/socket_windows.cpp` (`WSAStartup`/`WSACleanup` in `initSockets`, `closesocket`, `ioctlsocket(FIONBIO)`, `DWORD` ms `SO_RCVTIMEO`, `WSAGetLastError`), `process_windows.cpp` (`GetModuleFileNameW`, `CreateProcessW`, `ShellExecuteW`; no SIGCHLD counterpart needed), `socket_types.hpp` arms already written. Added to the existing `select()`s.
- Verify SDL_GPU NDC is y-up on D3D12 (GUIDELINES claims every backend; only Vulkan has been exercised) — a mirrored image is the failure mode.
- Acceptance: both binaries build and run on Windows; `bazel test //...` green there; **a Windows client joins a Linux `unbound-server` and plays** (first cross-toolchain proof of snapshot authority).

## Phase 3 — distribution artifacts (after PLAN-hermetic-toolchain)

- `rules_pkg` (on BCR): `pkg_tar` Linux client (`unbound-client`, `libSDL3.so.0`, `maps/*.fpsmap`, `configs/default.*.cfg`, `-Wl,-rpath,$ORIGIN` on the client link), `pkg_zip` Windows client (`unbound-client.exe`, `SDL3.dll`, same data).
- glibc floor: build the Linux artifact in an old-distro container (the usual reason a Linux game binary refuses to start elsewhere); record the floor in the README.
- README: SmartScreen "More info → Run anyway", Windows Firewall allow prompt on first UDP bind, matched-pair rule (decision 6).
- Acceptance: a fresh machine with no dev tools unzips and runs the client; the browser launcher configures, hosts and connects from the shipped tree.

## Android / ARM64 (decided 2026-08-03, unchanged)

Server first (a Termux-run cross-compiled ARM64 binary, days not weeks, after Phase 2; Linux ARM64 before it if both are wanted); 2D client a post-v0 stretch goal gated on a touch input design; 3D client dropped.

## Windows first-run friction (reference for Phase 3's README)

Mark of the Web propagates into files extracted from a downloaded zip; SmartScreen's modal defaults to "Don't run"; signing (OV ~$200–400/yr, EV ~$400–600/yr, hardware-key requirement since 2023) does not remove it immediately except EV; no Linux equivalent; the firewall prompt on first UDP bind silently breaks hosting if denied.

## Risks

- mp-units on clang-cl (top risk; the spike is the mitigation).
- D3D12 NDC orientation (loud failure; budget for it).
- glibc floor (only shows on someone else's machine; the container is the fix).
- A matched pair desyncing in the field (decision 6 documents it).

## Open questions

- Phase 2's coder brief (API sketch for the two Windows `.cpp` arms, test contract, `.bazelrc` config) is written **after** the spike result; until then this plan stays `draft`. Nothing else is open.
