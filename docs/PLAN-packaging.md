# Plan: self-contained packaging & multi-platform distributables

How `fpsz` becomes downloadable artifacts. Feeds
[PLAN-ship-v0.md](PLAN-ship-v0.md) §1–2 (which owns *when* this gates the
ship); this plan owns *how*. Targets in priority order: **Linux x86-64**,
**Windows x86-64**, then evaluated-not-committed: Linux ARM64 and Android.

## What ships

**Two distributables per platform, from one build graph** (user-confirmed
2026-08-03: the headless server is its own Bazel target and its own
executable). The dedicated server has no business linking a GPU stack:

| Artifact | Contents | Links |
|---|---|---|
| `fpsz-client` | game + listen-server + browser launcher + config panel | SDL3, ImGui, shaders, everything |
| `fpsz-server` | dedicated headless authoritative server | sockets + sim only — **no SDL, no ImGui, no shaders** |

The client keeps its own `--serve` mode (it costs nothing — the code is
already linked) so the browser launcher's "start a server" button keeps
working unchanged. `fpsz-server` is for headless deploys: a VPS, a container,
a spare box, eventually an ARM SBC.

## What the code already gets right

Verified in this pass, and it makes packaging much cheaper than it looks:

- **Shaders are already embedded** as SPIR-V C++ arrays (`glsl_shader` →
  `k_<name>_spv[]`) — no shader files at runtime, and SPIR-V is what Vulkan
  *and* D3D12-via-SDL_GPU *and* Android consume.
- **The browser config panel is already embedded** as a raw string literal in
  `serve/config_server.cpp` — no web asset tree to ship.
- **No runtime asset files at all** beyond `maps/*.fpsmap` and `configs/*.cfg`
  — no fonts (ImGui's built-in), no textures, no meshes.
- **`app:session` is SDL-free in the build graph** (`bazel query
  'somepath(//src/fpsz/app:session, //third_party/sdl3)'` → empty), and
  `runDedicatedServer` lives in it. The server split is an extraction, not a
  rewrite.
- **Cross-machine bit-determinism is deliberately not required** (TARGET:
  snapshots are truth). This is the single biggest de-risker here — a Windows
  client and a Linux server interoperate **by design**, with no need to match
  floating-point behaviour across toolchains. Only same-binary replay
  determinism must hold, and that is per-binary by construction.

## The platform coupling, exhaustively

This is the entire port surface — five files:

| File | Coupling | Windows counterpart |
|---|---|---|
| `net/udp_channel.cpp` | BSD sockets, `fcntl` non-blocking | Winsock2: `SOCKET`, `closesocket`, `ioctlsocket`, `WSAStartup`, `WSAGetLastError` |
| `net/websocket_channel.cpp` | BSD sockets, `TCP_NODELAY` | same |
| `serve/config_server.cpp` | BSD sockets, `sys/time` | same |
| `app/net_launch.cpp` | `posix_spawn` + `environ` | `CreateProcessW` |
| `app/main.cpp` | `readlink("/proc/self/exe")`, `std::system("xdg-open")`, `SIGCHLD` ignore | `GetModuleFileNameW`, `ShellExecuteW`, n/a |

Everything else — threads, `std::filesystem`, chrono, the sim, the wire
format — is already standard C++20.

## Binding decisions

1. **A `src/fpsz/platform/` leaf package** holds the shims: `socket.hpp`
   (handle type, startup/shutdown, close, set-non-blocking, last-error),
   `process.hpp` (`spawnSelf`, `executablePath`, `openUrl`), `paths.hpp`
   (asset/config resolution). Per GUIDELINES: **no runtime polymorphism** —
   one header, one implementation `.cpp` per OS, chosen by a Bazel `select()`
   on `@platforms//os`. Data (handle types, error enums) stays in the leaf
   header apart from the algorithms, so `net`/`serve`/`app` name it without
   cycling.
2. **SDL *is* the "GPU/windowing driver layer"** TARGET.md exempts from
   static linking. Ship it **beside the binary** (`libSDL3.so.0` with
   `$ORIGIN` rpath on Linux, `SDL3.dll` on Windows) rather than statically —
   this is SDL's own recommendation, keeps the driver layer swappable, and
   avoids fighting SDL's CMake for a static build on Windows. Everything else
   (libstdc++, libgcc, mp-units, fmt, ImGui) links statically. *This resolves
   an ambiguity in TARGET.md's "static-link everything but the GPU/windowing
   driver layer" in favour of the reading that made it exempt — flagging
   rather than editing, since TARGET changes need explicit confirmation.*
3. **Assets resolve relative to the executable**, not the CWD. Search order:
   `<exe_dir>/maps`, then `./maps` (preserves today's repo-root workflow),
   then a compiled-in install prefix. Same for `configs/`, keeping the
   existing `--config-dir` > `FPSZ_CONFIG_DIR` > default chain in front.
   User-writable config should move to the OS location
   (`%APPDATA%`/`$XDG_CONFIG_HOME`) when the install dir is read-only —
   decide in Phase 3, not before.
4. **Split `app/net_launch` in two**: `cli_args` (pure argument parsing,
   portable, needed by *both* binaries) and `launch` (process spawning,
   platform-shimmed, client only). It currently holds both.
5. **Remote server admin is an SSH tunnel, not a network-exposed panel**
   (user asked; see "Remote administration" below). `ConfigServer` stays
   loopback-bound.
6. **No code signing for v0** (see "Windows first-run friction" below) —
   document the SmartScreen click-through instead. It is a recurring cost and
   an identity/paperwork question, not an engineering task.

## Remote administration of a headless server

Linking the panel into `fpsz-server` is **free** — `serve/ConfigServer` deps
are `config` + `net` + `net:messages`, no SDL. But two things stand in the
way of just exposing it, and the second is the important one:

- It binds `INADDR_LOOPBACK` explicitly (`config_server.cpp:662`, one line),
  is blocking, one-connection-at-a-time, plain HTTP, and has **no
  authentication of any kind**.
- Its `POST /start` endpoint **spawns processes**. Bound to a public
  interface, that is unauthenticated remote code execution — not a hardening
  detail, the whole point of the endpoint.

**Recommendation: keep the loopback bind and reach it over an SSH tunnel.**
`ssh -L 8080:127.0.0.1:8080 user@server`, then browse `localhost:8080`. Zero
new code, zero new attack surface, authentication and transport encryption
are SSH's problem, and it works identically on a Linux box and on Android
under Termux (which ships `sshd`). For a machine you control this is strictly
better than anything we would write.

What a genuinely network-exposed panel would need, if it is ever wanted: a
shared-secret token on every request, a non-loopback bind as an explicit
opt-in flag (never the default), a concurrent accept loop, and a
**server-flavoured action set** — the current `local | host | connect | serve`
start actions are a game front door; a dedicated server wants
start/stop/restart, change map, kick. That last part is real design work, not
plumbing. Out of scope for v0; the SSH tunnel covers the actual use case.

## Windows first-run friction (for a Linux/embedded reader)

Nothing here is engineering work, but it shapes what testers experience:

- **Mark of the Web.** A file downloaded by a browser gets tagged with an
  NTFS alternate data stream marking it as internet-sourced. The tag
  **propagates into files extracted from a downloaded `.zip`**, so shipping a
  zip does not dodge it.
- **SmartScreen.** Running a tagged, unsigned binary shows a full-screen
  modal — "Windows protected your PC … prevented an unrecognized app from
  starting" — whose default button is *Don't run*. Getting past it is
  "More info" → "Run anyway". Many non-technical users stop at the modal.
- **Signing does not immediately remove it.** SmartScreen reputation accrues
  per publisher by download volume, so a fresh standard (OV) certificate
  still warns for a while. Only an **EV** certificate carries instant
  reputation, and since 2023 all new code-signing certificates must keep
  their private key on FIPS hardware (USB token or cloud HSM), which
  complicates automated signing. Ballpark: OV ~$200–400/yr, EV ~$400–600/yr,
  EV typically requiring a registered organization.
- **There is no Linux equivalent** — nothing gates running a downloaded ELF.
  The nearest cousins are macOS Gatekeeper/notarization.
- **Unrelated but same bucket:** the first time the game binds a UDP port,
  Windows Firewall raises an allow/deny dialog (private vs public networks) —
  worth one line in the README, since denying it silently breaks hosting.
  Unsigned freshly-built binaries that open sockets also occasionally trip
  antivirus heuristics.

**For v0: don't sign, document the click-through.** Revisit if there is ever
a real audience.

## Phases — each ships alone, gated

### Phase 0 — platform seam + binary split (Linux only, verifiable today)

No new platforms. Do the whole restructuring where it can be tested now:

- Create `src/fpsz/platform/` with the three shim headers + a Linux
  implementation; repoint the five files above at it. Behaviour identical.
- Split `net_launch` into `cli_args` + `launch`.
- Add `app:server_main` → the **`fpsz-server`** binary (config load + map load
  + `runDedicatedServer`). Retire `server:server` (today a 1000-tick
  smoke/benchmark, not a real server) or demote it to a `cc_test` benchmark.
- Exe-relative asset resolution (decision 3).

*Acceptance:* `bazel test //...` green; `./play` and `--configure` behave
identically; `bazel query 'somepath(//src/fpsz/app:server_main,
//third_party/sdl3)'` is **empty**; `fpsz-server` runs from an arbitrary CWD
with a maps/ dir beside it; `ldd fpsz-server` names no SDL.

### Phase 1 — hermetic toolchain

Today a build needs system SDL3, system `glslc`, and `python3` on PATH.

- **SDL3 from source**: `http_archive` + `rules_foreign_cc`/CMake, exposed as
  a `cc_library`; keep the `//third_party/sdl3` label as an `alias` so no
  existing `deps` entry changes. Cache it (`--disk_cache`) — it is the long
  pole of a cold build.
- **Pinned `glslc`**: fetch a shaderc release and reference it as a tool
  instead of PATH.
- **Drop the `python3` dependency**: rewrite `tools/shaders/embed.py` as a
  tiny host `cc_binary`. Bazel builds it with the toolchain it already has,
  which is hermetic *and* removes a Windows prerequisite for free.
- **Convert `glsl_shader`'s two `genrule`s into a real Starlark rule using
  `ctx.actions.run`.** Not cosmetic: a `genrule`'s `cmd` is a *shell* command,
  and on Windows Bazel needs an MSYS2 bash to run one. `ctx.actions.run`
  invokes the tool directly with an argument list — no shell on any platform.
  This is the single change that stops the shader pipeline from being a
  Windows blocker, so it belongs here rather than in Phase 2.

*Acceptance:* a clean checkout builds `//...` with no system SDL, no `glslc`,
no `python3`, and no shell in the shader path. Closes the ISSUES entry
"Hermetic SDL3 + shader toolchain".

### Phase 2 — Windows

**Spike first, before any port work: build mp-units + fmt + the physics
targets with the intended Windows toolchain.** The repo is pinned to clang-21
because clang-22 regressed mp-units; mp-units is header-heavy and templated,
and it is by far the likeliest thing to break. **Recommendation: clang-cl
against the MSVC STL**, not MSVC proper — same compiler family as the Linux
build, so mp-units behaviour is far more predictable, and `-ffp-contract=off`
carries over as `/clang:-ffp-contract=off`. If that spike fails, everything
downstream needs rethinking, so it must not be discovered late.

**The Windows box is a build-and-test machine, not a dev machine** (user has
one available, currently bare — decided 2026-08-03). Dev stays on Linux; the
Windows box runs `bazel test //...` and the playtest. **No Docker**: Windows
containers need a Windows host, are multi-GB, and cannot exercise D3D12 at
all, so they defeat the one thing the machine exists for. Cross-compiling
from Linux (mingw-w64) is possible but exotic for the SDL_GPU/D3D12 path and
still leaves testing on real hardware — not the primary path.

Setup is genuinely small — four installs and three settings, well within a
junior dev's reach **given a written checklist**; without one, the
Bazel-on-Windows footguns below will eat a day. Write it as
`tools/toolchain/windows-setup.md` with a `winget` script beside it:

1. **Build Tools for Visual Studio** (the "Desktop development with C++"
   workload). Needed even when compiling with clang, because clang-cl uses
   Microsoft's STL and the Windows SDK headers/libs. Biggest download.
2. **LLVM/clang** (`winget install LLVM.LLVM`) — provides `clang-cl.exe`.
3. **Bazelisk** (single exe) and **Git**.
4. **Enable Developer Mode** so Bazel can create symlinks without admin.
5. **Enable long paths** — Bazel's output tree blows past the legacy 260-char
   limit and the failures are cryptic.
6. **Set a short output base** (`startup --output_user_root=C:/b` in
   `.bazelrc`), same reason.

Worth doing while setting it up: enable Windows' built-in **OpenSSH server**,
so builds can be driven from the Linux box (`ssh winbox bazel test //...`)
and the machine needs no day-to-day interaction.

Then:
- Bazel toolchain + `.bazelrc` platform config; `NOMINMAX` /
  `WIN32_LEAN_AND_MEAN` where Windows headers land.
- Windows implementations of the Phase 0 shims (Winsock2, `CreateProcessW`,
  `GetModuleFileNameW`, `ShellExecuteW`). Note `WSAStartup`/`WSACleanup` need
  a process-lifetime hook the POSIX path doesn't — put it in the shim's
  init, called by both binaries.
- **Verify the SDL_GPU y-up NDC claim on D3D12.** GUIDELINES states NDC is
  y-up on every backend because SDL flips internally; that has only ever been
  exercised on Vulkan. If it is wrong on D3D12 the image is mirrored — a
  loud, obvious failure, but budget for it.
- SmartScreen/firewall friction on first run — documented, not solved (see
  "Windows first-run friction" above).

*Acceptance:* both binaries build and run on Windows; `bazel test //...`
green there; **a Windows client joins a Linux `fpsz-server` and plays** —
which is also the first real proof of the snapshot-authority doctrine across
toolchains.

### Phase 3 — distribution artifacts

- **Linux client**: tarball with `fpsz-client`, `libSDL3.so.0`, `maps/`,
  `configs/`, `$ORIGIN` rpath. Build in an old-glibc container to set a sane
  version floor (this is the usual reason a Linux game binary won't start).
  AppImage is a reasonable second format once the tarball works.
- **Windows client**: zip with `fpsz-client.exe`, `SDL3.dll`, `maps/`,
  `configs/`. Installer only if wanted.
- **Server (both)**: same layout minus SDL and minus the map-authoring tools;
  a Dockerfile is then nearly free and is probably the primary way anyone
  runs it.
- **Version stamping**: GUIDELINES notes a release pipeline replaces the dev
  `.fpsmap` magic with a `VXYZ` stamp. This plan is that pipeline's first
  half — decide with the user whether v0 takes the stamp or ships dev-magic
  (dev-magic is fine if client and server always ship as a matched pair, and
  the wire format already requires that).

*Acceptance:* a fresh machine with no dev tools unzips and runs both
artifacts; the browser launcher configures, hosts and connects from the
shipped tree.

## Android (decided 2026-08-03)

**The server comes first** — it is both the cheapest and the one with an
immediate use: a local always-on box to test real over-the-network play
against, instead of two processes on one host.

**(a) Dedicated server on Android — in scope, after Phase 2.** Android is
Linux with bionic; after Phase 0 the server is sockets + `std::filesystem` +
threads, so it very likely cross-compiles as-is. Ship it as a cross-compiled
ARM64 binary run under **Termux** (**effort: small — mostly NDK/toolchain
setup, days not weeks**), *not* as an APK: a real APK needs a Java wrapper
plus a foreground service and then fights Android's background-execution
limits, for no gain on a machine you control. Termux also gives `sshd`, which
is exactly what decision 5's admin tunnel wants.

**Do Linux ARM64 first if both are wanted** — it shares nearly all the
toolchain work, needs no Android-specific anything, and covers cheap ARM VPS
hosting.

**(b) 2D client on Android — post-v0 stretch goal, tracked not scheduled.**
SDL3 supports Android natively, the 2D path is SDL_Renderer, ImGui works;
the port itself is modest (Bazel + NDK, an APK, a Java activity). The real
project is the **input model**: skiing, jetting, aiming and weapon switching
are a keyboard-and-mouse vocabulary, and mapping them to touch is game
design with no bounded end. **Scope and prototype the input design before any
port work** — that ordering is the whole recommendation.

**(c) 3D client on Android — dropped.** Not under consideration.

## Risks

- **mp-units on a Windows toolchain** — the top risk, mitigated only by
  spiking it first (Phase 2). A header-heavy C++20 library on a compiler the
  project has never used, with a known history of compiler-version
  sensitivity.
- **SDL3 via `rules_foreign_cc`** is the long pole of Phase 1 and is
  historically fiddly on Windows. Fallback: consume SDL's official prebuilt
  Windows development libraries there and build from source on Linux only.
  Ugly (two mechanisms) but unblocks; take it if the CMake path burns time.
- **glibc floor** — a binary built on an up-to-date Manjaro box will refuse
  to start on most users' distros. Non-obvious, and it only shows on someone
  else's machine. The old-distro build container is the fix, not a flag.
- **Toolchain drift between the two OSes** silently changing feel: physics is
  fixed-point with `-ffp-contract=off`, so the exposure is small and
  snapshots are authoritative anyway — but a Windows-only playtest of ski
  feel is worth one explicit gate.
- **Two distributables can desync in the field.** The wire format is
  unversioned dev-magic: a mismatched pair fails to parse. Ship them as a
  matched pair and say so in the download, or take the version stamp.

## Open questions

1. **Does `fpsz-server` link the config panel at all for v0?** Decision 5
   settles *how* it would be reached (SSH tunnel, loopback bind kept), but not
   whether the panel is worth linking before it has server-flavoured actions —
   today's `local | host | connect | serve` start actions are a game front
   door, and only "serve" means anything headless. The cheapest honest answer
   is to leave it out of `fpsz-server` until that action set exists; the
   server reads its `configs/` files either way.
2. **Version stamping vs. matched-pair shipping** (Phase 3): take the `VXYZ`
   stamp GUIDELINES anticipates, or keep the dev magic and state in the
   download that client and server must come from the same release?
