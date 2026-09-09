# PLAN-organize-windows-test: a Windows box that builds and plays unbound

Status: ready
Backlog source: docs/backlog/organize-windows-test.md
Concept sources: none (build/tooling plan). Constraints from `docs/GUIDELINES.md`
"Architecture" — *"configurability via uniform web interface, runnable via linux
(primary development platform) and windows (test platform with highest user
count)"* — and `docs/TARGET.md` "Self-contained packaging".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A person who has never written a line of code, owns a clean Windows 11/10 x64
machine and a GitHub account with access to `tumii/unbound-ai`, can follow one
document, run three scripts, and end up playing `unbound` from a checkout they
compiled themselves. That requires the repo to actually *build* on Windows,
which it cannot today: `src/unbound/platform/` has no Windows arm, `.bazelrc`
hardcodes a Linux clang path, and roughly twenty socket call sites in
`net`/`serve` (plus three test files) are spelled against POSIX types that
Winsock does not accept. This plan delivers both halves — the port and the
tutorial — because a tutorial that ends in a compiler error delivers nothing.

It is the first time the simulation runs on a second toolchain, which is also
the point: a Windows client joining a Linux-hosted server is the cheapest real
proof that the fixed-point sim is toolchain-independent.

## Scope

- In: `platform/socket_windows.cpp`, `platform/process_windows.cpp` and the
  `select()` arms/linkopts that pick them; a new pure, cross-platform-testable
  `platform/windows_command_line.hpp` for `CreateProcessW` argument quoting;
  `platform::sendBuffer/recvBuffer/bufferLen` in `socket_types.hpp` and the
  portable respelling of every socket call site above `platform/`;
  a `.bazelrc` split into `build:linux` / `build:windows` (clang-cl, MSVC STL);
  `_USE_MATH_DEFINES` for the five tests that use `M_PI`;
  `//maps/tools:ter_to_source_test` marked Linux-only;
  `WINDOWS.md` at the repo root (the tutorial) and `tools/windows/setup.ps1`,
  `build.ps1`, `play.ps1`, `test.ps1`; deletion of the superseded
  `tools/toolchain/windows-setup.md` + `.ps1`; a README link.
- Out (non-goals and follow-ups):
  - Distributable artifacts — the zip/tarball, `$ORIGIN` rpath, glibc floor:
    PLAN-packaging Phase 3. Nothing here produces a redistributable build.
  - Code signing, installers, Mark-of-the-Web handling: documented as
    first-run friction only.
  - `unbound-server` on Windows as a shipped artifact; the dedicated server
    binary must *build* (it is in `//...`), nothing more.
  - Windows ARM64, Android, macOS.
  - CI on Windows. This is one human-driven box, not a pipeline.
  - Fixing `tests/stress/stress_harness.cpp`'s `#ifdef __linux__` blocks
    (pre-existing violation of "no `#ifdef` above `platform/`") — leave them,
    they already compile out.
  - Replacing `M_PI` with `std::numbers::pi` in the five test files.
  - Pinning a Bazel version (`.bazelversion` / `USE_BAZEL_VERSION`). Decided
    against: Bazelisk takes the newest stable release on Windows, and a
    version-shaped failure is one of the things the tester reports back.
  - Any change to `stepWorld`, the wire format, `.fpsmap`, config keys or key
    bindings. This plan changes no game behaviour whatsoever.

## Current state

- `src/unbound/platform/` is the OS seam (MAP.md "platform"; STATUS.md "Build &
  run"): `socket.hpp` + `socket_types.hpp`, `process.hpp`, `paths.hpp`, one
  `.cpp` per OS picked by a `select()` on `@platforms//os` **with no default
  arm**. Only `socket_posix.cpp` and `process_posix.cpp` exist, so a Windows
  build fails at analysis naming the missing file. `paths.cpp` is portable
  `std::filesystem` and needs no arm.
- `socket_types.hpp` already carries the Windows halves of the type surface
  (`SocketHandle`, `k_invalid_socket`, `SocketLen`, `k_send_no_signal`,
  `SocketSSize`, `SocketError`) behind `#ifdef _WIN32`, and already includes
  `<winsock2.h>`/`<ws2tcpip.h>` on that arm. Its header comment states the
  deliberate decision that the BSD-compatible half of the API is **not**
  wrapped and stays spelled out at the call site. That decision stands; what is
  missing is that three of those "identical" spellings are not in fact
  identical (buffer pointer type, buffer length type, `setsockopt` value type).
- Call sites that will not compile against Winsock (exhaustive, verified by
  reading the files):
  - `net/udp_channel.cpp`: `::sendto` L160, L240, L271 and `::recvfrom` L196 —
    all pass `std::byte*`/`std::byte const*` buffers and `size_t` lengths.
  - `net/websocket_channel.cpp`: `::setsockopt(..., &on, sizeof(on))` L137,
    L222, L325 (`int const on`); `::send` L256, L357, L510 and `::recv` L275,
    L338, L436 (L510's buffer is `std::vector<std::byte>`).
  - `serve/config_server.cpp`: `::setsockopt` L1406; `::recv` L1059, L1081;
    `::send` L1097.
  - `net/udp_channel_test.cc`, `net/websocket_channel_test.cc`,
    `serve/config_server_test.cc`: four POSIX includes each, raw `int` socket
    handles, `::close`, `ssize_t`, and (udp) a `timeval` `SO_RCVTIMEO`.
  Everything else (`socket`/`bind`/`listen`/`accept`/`connect`/`getsockname`/
  `htons`/`ntohs`/`inet_pton`/`sockaddr_in`/`SO_REUSEADDR`/`TCP_NODELAY`, and
  the `< 0` error tests, which hold for Winsock's `SOCKET_ERROR`) is genuinely
  identical and must be left alone.
- `.bazelrc` sets `--cxxopt=-std=c++20`, `--host_cxxopt=-std=c++20`,
  `--copt=-O2`, `--copt=-ffp-contract=off` (load-bearing for determinism,
  GUIDELINES "Simulation invariants"), `--repo_env=CC=/usr/lib/llvm21/bin/clang-21`
  and `--disk_cache=~/.cache/bazel/disk_cache`, all unconditionally. Every one
  of those is Linux-shaped.
- `//third_party/sdl3:sdl3` already selects `@sdl3_windows//:sdl3` (a
  `cc_import` of SDL's prebuilt VC zip: `SDL3.lib` + `SDL3.dll`) on
  `@platforms//os:windows`; `MODULE.bazel` already fetches it lazily. Shaders
  are checked-in SPIR-V, so no `glslc` is needed. `rules_foreign_cc` (and hence
  CMake/Ninja) is only on the Linux SDL arm.
- `tools/toolchain/windows-setup.md` + `windows-setup.ps1` exist. They target a
  *developer-competent* operator setting up a remote build-and-test box (SSH,
  the mp-units spike, triage instructions). They are the wrong audience for
  this plan and are superseded by it.
- `docs/plans/PLAN-packaging.md` Phase 2 describes exactly this port work at
  bullet level and gates it on the mp-units spike. That gate is being spent
  here: the tutorial's build step *is* the spike, run against the whole tree
  instead of two targets. When this plan lands, PLAN-packaging Phase 2 reduces
  to the D3D12 y-up confirmation and the cross-play acceptance line.
- No ISSUES.md entry covers this area.

## Design

### Decisions taken (do not re-litigate)

1. **Compiler: `clang-cl` from a pinned LLVM 21.x, against the MSVC STL and the
   Windows SDK from VS Build Tools.** Same front end as the pinned Linux
   clang-21, so mp-units template instantiation has the best chance of behaving
   identically; clang-22 is avoided on both platforms for the same open
   regression (`llvm/llvm-project#175831`, see `.bazelrc`). MSVC's `cl.exe` is
   not used. If clang-cl turns out to fail on mp-units, that is a re-plan, not
   a workaround — see "Playtest steps", failure branch.
2. **`-ffp-contract=off` carries over as `/clang:-ffp-contract=off`.** It is a
   determinism requirement, not an optimisation preference; it is never dropped
   to make a build go through.
3. **No `#ifdef` above `src/unbound/platform/`.** Every call-site fix is a
   *single portable spelling* that compiles on both platforms, never a
   conditional. New spellings live behind three trivial adapters in
   `socket_types.hpp` (below), which is inside the seam.
4. **Machine-local settings go in `%USERPROFILE%\.bazelrc`, written by the
   setup script; repo-wide settings go in the checked-in `.bazelrc`.**
   `--output_user_root`, `--windows_enable_symlinks` and the Windows disk cache
   are machine choices and must never enter version control.
5. **The tutorial and its scripts live outside `docs/`** (`WINDOWS.md` at the
   repo root, `tools/windows/*.ps1`), because the coder agent is denied write
   access to `docs/` and this material must ship in the same commit as the code
   it describes. README.md gains one link.
6. **The tester runs `bazel run`, not a bare `.exe`.** It sets `RUNFILES_DIR`,
   so `platform::resolveRuntimePath` finds `maps/` and the DLL search starts in
   the directory Bazel copied `SDL3.dll` into. Chasing a hand-assembled run
   tree is Phase 3 packaging work, not this plan.

### Modules touched

| Path | Change |
|---|---|
| `.bazelrc` | split into `build:linux` / `build:windows`, `common --enable_platform_specific_config` |
| `src/unbound/platform/socket_types.hpp` | + `sendBuffer`, `recvBuffer`, `bufferLen` |
| `src/unbound/platform/socket_windows.cpp` | new |
| `src/unbound/platform/process_windows.cpp` | new |
| `src/unbound/platform/windows_command_line.hpp/.cpp` | new, pure, built everywhere |
| `src/unbound/platform/windows_command_line_test.cc` | new |
| `src/unbound/platform/BUILD.bazel` | select arms, linkopts, `defines`, new target |
| `src/unbound/net/udp_channel.cpp`, `websocket_channel.cpp` | portable spellings |
| `src/unbound/serve/config_server.cpp` | portable spellings |
| the three socket test files + their BUILD deps | portable spellings |
| `maps/tools/BUILD.bazel` | `target_compatible_with` linux |
| `WINDOWS.md`, `tools/windows/*.ps1`, `README.md` | new / edited |
| `tools/toolchain/windows-setup.md`, `windows-setup.ps1` | deleted |

No package-level dependency edge changes: `net -> platform` and
`serve -> platform` are already in `scripts/dependency_rules.txt` (lines 34,
289); `platform:windows_command_line` is a new target *inside* the `platform`
package. `scripts/dependency-graph.sh --check` must stay green.

No thread, ownership, config-key, binding, wire-format or map-format change.
`stepWorld` is not touched; determinism is preserved by keeping
`-ffp-contract=off` on both arms.

### `.bazelrc`, exactly

```
common --enable_platform_specific_config

build:linux --cxxopt=-std=c++20
build:linux --host_cxxopt=-std=c++20
build:linux --copt=-O2
build:linux --copt=-ffp-contract=off
build:linux --repo_env=CC=/usr/lib/llvm21/bin/clang-21
build:linux --disk_cache=~/.cache/bazel/disk_cache

build:windows --compiler=clang-cl
build:windows --cxxopt=/std:c++20
build:windows --host_cxxopt=/std:c++20
build:windows --copt=/O2
build:windows --copt=/clang:-ffp-contract=off
build:windows --copt=/D_USE_MATH_DEFINES
build:windows --host_copt=/D_USE_MATH_DEFINES
build:windows --enable_runfiles

try-import %workspace%/.bazelrc.local
```

Keep the existing explanatory comment block above the `repo_env` line. Rules
and reasons, one per flag that is not a straight translation:

- `--enable_platform_specific_config` makes Bazel auto-apply `build:linux` /
  `build:windows` by host OS. Nothing else selects them; there is no
  `--config=windows` for a human to remember.
- `--compiler=clang-cl` selects the clang-cl toolchain that Bazel's
  `local_config_cc` autoconfiguration generates when it finds LLVM. The setup
  script points it at the install with a `BAZEL_LLVM` user environment
  variable; `BAZEL_VC` and `BAZEL_SH` likewise.
- `/D_USE_MATH_DEFINES` is required because the MSVC CRT only declares `M_PI`
  under it, and five test files use `M_PI`
  (`physics/cave_sim_test.cc`, `physics/volume_contact_test.cc`,
  `render/terrain_mesh_test.cc`). One flag beats editing test files the tester
  owns.
- `--enable_runfiles` is required on Windows for the `<exe>.runfiles` tree to
  be materialised; without it `platform::resolveRuntimePath` finds no `maps/`
  and the game exits complaining about a missing map.
- `--disk_cache` moves under `build:linux` because `~` expansion on Windows is
  not something to rely on; the Windows disk cache is set per-machine in
  `%USERPROFILE%\.bazelrc` (`build --disk_cache=C:/b/disk_cache`).
- `startup` options cannot live under a `--config`, which is the second reason
  `--output_user_root` and `--windows_enable_symlinks` are written to the
  per-user rc by the setup script rather than checked in.

### Public API sketch

Three adapters in `src/unbound/platform/socket_types.hpp`, inside the existing
`#ifdef _WIN32` structure, added below `SocketSSize`:

```cpp
/// \brief The buffer length type send/recv take: std::size_t on POSIX, int on
/// Winsock.
using SocketBufferLen = std::size_t;  // int on the _WIN32 arm

/// \brief Reinterprets an outgoing payload as the character buffer
/// send/sendto want.
/// \detail POSIX takes `void const*` and Winsock `char const*`; one spelling
/// that compiles as both keeps the call sites free of #ifdef. Accepts any
/// object pointer (`std::byte const*`, `char const*`, ...) through the
/// implicit conversion to `void const*`.
[[nodiscard]] inline char const* sendBuffer(void const* data);

/// \brief Reinterprets a receive buffer as the character buffer recv/recvfrom
/// want. The counterpart of sendBuffer.
[[nodiscard]] inline char* recvBuffer(void* data);

/// \brief Narrows a byte count to the length type send/recv take.
/// \detail Identity on POSIX. On Winsock the parameter is `int`, so a count
/// above INT_MAX is clamped to INT_MAX rather than wrapping negative -- every
/// caller in this repo sends at most a 64 KiB datagram, so the clamp is a
/// guard against a future caller, not a live path. A short send is already
/// handled by every call site.
[[nodiscard]] constexpr SocketBufferLen bufferLen(std::size_t bytes);
```

One new leaf, `src/unbound/platform/windows_command_line.hpp` — compiled on
**every** platform (it is pure text manipulation and includes no Windows
header) so that the one piece of the Windows port with real logic can be tested
on the Linux dev box:

```cpp
/// \brief Builds the single command-line string CreateProcessW takes, from an
/// executable path and its arguments.
/// \pre exe_path is not empty; an empty exe_path yields an empty result, which
/// CreateProcessW would reject.
/// \detail Windows passes one string, and the child splits it again with the
/// CommandLineToArgvW/MSVCRT rules -- so an argument holding a space, a quote
/// or a trailing backslash corrupts the split unless it is escaped here.
/// Every element (the executable included) is unconditionally wrapped in
/// double quotes; inside the quotes a run of N backslashes immediately before
/// a double quote, or immediately before the closing quote, is emitted as 2N
/// backslashes, a literal double quote is emitted as \" and any other
/// character is copied verbatim. Elements are joined with a single space, the
/// executable first, and the result carries no trailing separator. An empty
/// argument therefore becomes "" and survives the round trip.
[[nodiscard]] std::string windowsCommandLine(std::string const& exe_path,
                                             std::vector<std::string> const& args);
```

The declarations in `platform/socket.hpp` and `platform/process.hpp` do **not**
change. Their Doxygen gains the Windows specifics that a caller can observe:

```cpp
/// \brief Brings the process's socket stack up. A no-op on POSIX, WSAStartup
/// (Winsock 2.2) on Windows; idempotent and thread-safe, so every socket owner
/// calls it in its constructor rather than any one caller having to remember to.
/// \detail There is deliberately no counterpart: the stack is torn down when
/// the process exits, and a WSACleanup racing a live socket in another thread
/// is a worse bug than leaking a refcount at exit.
void initSockets();

/// \brief Absolute path of the running executable, or empty when the OS will
/// not say (the caller falls back to argv[0]).
/// \detail UTF-8 on both platforms; on Windows the separators are backslashes
/// as GetModuleFileNameW reports them, which std::filesystem accepts.
[[nodiscard]] std::string executablePath();

/// \brief Runs `exe_path` with `args` as argv[1..] as an INDEPENDENT, detached
/// child: it outlives this process and nothing ever waits on it. Returns the
/// child's process id, or nullopt if it could not be started.
/// \detail On Windows the child is created with CREATE_NEW_CONSOLE |
/// CREATE_NEW_PROCESS_GROUP and no inherited handles, so a spawned dedicated
/// server keeps a console of its own and neither process can kill the other
/// with a Ctrl-C; the command line is built by windowsCommandLine().
[[nodiscard]] std::optional<std::uint64_t> spawnSelf(std::string const& exe_path,
                                                     std::vector<std::string> const& args);
```

### Windows implementations, specified

`platform/socket_windows.cpp` — mirrors `socket_posix.cpp` function for
function:

- `initSockets()`: a function-local `static bool const` initialiser calling
  `WSAStartup(MAKEWORD(2, 2), &data)`; the magic-static gives idempotence and
  thread safety. No `WSACleanup`.
- `closeSocket(s)`: `if (isValidSocket(s)) ::closesocket(s);`
- `setNonBlocking(s)`: `u_long mode = 1; return ::ioctlsocket(s, FIONBIO, &mode) == 0;`
- `setReceiveTimeout(s, timeout)`: a `DWORD` of milliseconds, clamped to
  `[0, MAXDWORD]`, passed through `sendBuffer(&ms)` with
  `static_cast<SocketLen>(sizeof(ms))`.
- `lastSocketError()`: `switch (::WSAGetLastError())` — `0` → `k_none`,
  `WSAEWOULDBLOCK` → `k_would_block`, `WSAEINTR` → `k_interrupted`,
  `WSAEINPROGRESS`/`WSAEALREADY` → `k_in_progress`, `WSAENOTCONN` →
  `k_not_connected`, default → `k_other`. (`WSAEWOULDBLOCK` is also what a
  non-blocking `connect` reports; `websocket_channel.cpp` already accepts both
  `k_in_progress` and `k_would_block` there — leave that alone.)
- `lastSocketErrorText()`: `FormatMessageA` with
  `FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS`,
  `LocalFree` the buffer, strip trailing CR/LF/spaces; fall back to
  `"socket error " + std::to_string(code)` when `FormatMessageA` yields
  nothing.

`platform/process_windows.cpp`:

- A file-local `std::wstring widen(std::string const&)` /
  `std::string narrow(std::wstring const&)` pair over
  `MultiByteToWideChar`/`WideCharToMultiByte` with `CP_UTF8`.
- `executablePath()`: `GetModuleFileNameW` into a buffer starting at `MAX_PATH`
  wide chars, doubling while `GetLastError() == ERROR_INSUFFICIENT_BUFFER` up
  to 32768; return `narrow(...)`, or `{}` on failure.
- `spawnSelf(exe, args)`: `std::wstring cmd = widen(windowsCommandLine(exe, args));`
  into a mutable buffer (`CreateProcessW` may write to `lpCommandLine`),
  `CreateProcessW(widen(exe).c_str(), cmd.data(), nullptr, nullptr, FALSE,
  CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi)`;
  on success `CloseHandle` both handles and return `pi.dwProcessId`, else
  `std::nullopt`.
- `openUrl(url)`: initialise COM once per process with
  `CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)`
  (a magic static; treat `RPC_E_CHANGED_MODE` as success), then
  `ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL)`.
  Return value ignored, as the header's contract already says.

`platform/BUILD.bazel`:

- `:socket_types` gains
  `defines = select({"@platforms//os:windows": ["NOMINMAX", "WIN32_LEAN_AND_MEAN"], "//conditions:default": []})`.
  It must be on this target, not on `:socket`: `socket_types.hpp` pulls in
  `<winsock2.h>` (and thus `<windows.h>`) and `defines` propagate to every
  dependent, which is exactly the set of translation units that need
  `min`/`max` not to be macros.
- `:socket` gains the `socket_windows.cpp` arm and
  `linkopts = select({"@platforms//os:windows": ["-DEFAULTLIB:ws2_32.lib"], "//conditions:default": []})`.
- `:process` gains the `process_windows.cpp` arm, a dep on
  `:windows_command_line`, and
  `linkopts = select({"@platforms//os:windows": ["-DEFAULTLIB:shell32.lib", "-DEFAULTLIB:ole32.lib"], "//conditions:default": []})`.
- New `cc_library(name = "windows_command_line", srcs/hdrs, visibility public)`
  with **no** `select()` — it builds and is tested everywhere — and
  `cc_test(name = "windows_command_line_test")`.
- Keep every `select()` without a `//conditions:default` **arm for sources**
  (the no-default rule in the package comment stays: an unsupported OS must
  still fail at analysis naming the missing `.cpp`). The `//conditions:default`
  arms above are for `defines`/`linkopts` only, where an empty list is the
  right answer for every other OS.

### Call-site respellings

Mechanical and uniform — apply the same shape everywhere, including where the
current expression would already compile, so a reviewer can check it by eye:

- `::setsockopt(s, level, name, &on, sizeof(on))`
  → `::setsockopt(s, level, name, platform::sendBuffer(&on), static_cast<platform::SocketLen>(sizeof(on)))`
- `::send(fd, X.data(), X.size(), flags)`
  → `::send(fd, platform::sendBuffer(X.data()), platform::bufferLen(X.size()), flags)`
- `::sendto(fd, X.data(), X.size(), flags, addr, addr_len)` — same treatment of
  the first two payload arguments; the address arguments are untouched.
- `::recv(fd, buf, sizeof(buf), 0)`
  → `::recv(fd, platform::recvBuffer(buf), platform::bufferLen(sizeof(buf)), 0)`
- `::recvfrom(fd, buf.data(), buf.size(), ...)` — same.

In the three test files additionally: drop the four POSIX includes in favour of
`#include "src/unbound/platform/socket_types.hpp"` and
`#include "src/unbound/platform/socket.hpp"`; call `platform::initSockets()`
before the first raw socket in each test; `int const fd` →
`platform::SocketHandle const fd`; `if (fd < 0)` → `if (!platform::isValidSocket(fd))`;
`::close(fd)` → `platform::closeSocket(fd)`; `ssize_t` →
`platform::SocketSSize`; and in `udp_channel_test.cc` the `timeval`
`SO_RCVTIMEO` becomes
`platform::setReceiveTimeout(fd_a, std::chrono::milliseconds{...})` with the
same timeout the `timeval` expressed. Add `//src/unbound/platform:socket` to
those three `cc_test` targets' `deps` (`:socket_types` arrives transitively;
name it too, per the layering convention in STATUS.md).

`maps/tools/BUILD.bazel`: the `py_test` gains
`target_compatible_with = ["@platforms//os:linux"]`. `bazel test //...` skips
incompatible targets instead of failing them, so the Windows box needs no
Python. The converter is a Linux-side authoring tool.

### The tutorial: `WINDOWS.md`

Audience: competent Windows *user*, zero developer knowledge. Their job is to
execute and then playtest. Rules for how it is written:

- One numbered step per action, each with the exact text to paste, on its own
  line, and one sentence of what it does and what "it worked" looks like.
- No branching prose, no "you may want to". Where a step can take a long time,
  state the range ("first build: 30–90 minutes; the last line will say `BUILD
  OK`").
- Every failure route ends in the same place: a named file to send back.
- Never explain Bazel, C++ or compilers. Explain what to click.

Contents, in order:

1. **What you need** — Windows 10 22H2 or Windows 11, 64-bit; ~40 GB free disk
   (VS Build Tools + LLVM + the Bazel output tree); a GPU that runs Direct3D 12
   with current drivers; a GitHub account that can open
   `https://github.com/tumii/unbound-ai`.
2. **Open PowerShell** — Start → type `powershell` → Enter. And the elevated
   variant: right-click → *Run as administrator*. State plainly which steps
   need which; every step below says so.
3. **Get the code** (normal PowerShell):
   - `winget install --id Git.Git -e`
   - `winget install --id GitHub.cli -e`
   - close and reopen PowerShell (PATH)
   - `gh auth login` — choose *GitHub.com*, *HTTPS*, *Login with a web
     browser*, and copy the one-time code into the page that opens.
   - `gh repo clone tumii/unbound-ai C:\unbound`
   - If `winget` is not recognised: install *App Installer* from the Microsoft
     Store, then reopen PowerShell.
4. **Install the build tools** (administrator PowerShell):
   `powershell -ExecutionPolicy Bypass -File C:\unbound\tools\windows\setup.ps1`
   — say that this is the long one, that it downloads several gigabytes, and
   that it ends with `SETUP OK`.
5. **Restart the computer.** Not optional: Developer Mode, long paths and the
   new environment variables all need it.
6. **Build** (normal PowerShell):
   `powershell -ExecutionPolicy Bypass -File C:\unbound\tools\windows\build.ps1`
   — ends with `BUILD OK`. On failure: send `C:\unbound\windows-build-log.txt`.
7. **Play**: `...\play.ps1` (local game),
   `...\play.ps1 -Connect <address>` (join a server),
   `...\play.ps1 -Configure` (the browser launcher).
   Point at `docs/KEYS.md` for the controls.
8. **Run the test suite**:
   `...\test.ps1` — ends with `TESTS OK` or a count of failures, and always
   writes `C:\unbound\windows-test-report.txt`. Send that file either way.
9. **Get the latest version later**: `...\build.ps1 -Update`.
10. **Things Windows will ask you** — the friction list, each with the exact
    button to press:
    - *Windows protected your PC* (SmartScreen): **More info → Run anyway**.
      Expected for an unsigned build.
    - *Windows Defender Firewall* on the first hosted game or server: click
      **Allow access**, at least for *Private networks*. **Denying it breaks
      hosting silently** — no error, connections simply never arrive.
    - A console window opening behind the game: normal.
11. **If something goes wrong** — the three files to attach (the build log, the
    test report, a screenshot of the PowerShell window), plus
    `winget list --id LLVM.LLVM` and `bazel --version` output. State that a
    failure here is expected information, not a mistake on their part: this is
    the first time the project has been built on Windows.

Fold in from the deleted `tools/toolchain/windows-setup.md`, in the tutorial's
own voice: why LLVM must be a 21.x, why long paths and a short output root
matter, and the first-run-friction list. Drop the SSH/remote-drive section and
the mp-units spike procedure — the full build supersedes the spike, and nothing
in this plan needs a remote shell.

### The scripts: `tools/windows/`

All four are PowerShell 5.1-compatible (no `pwsh` dependency),
`$ErrorActionPreference = 'Stop'`, safe to re-run, and each prints a single
final line that the tutorial quotes verbatim.

**`setup.ps1`** — `#Requires -RunAsAdministrator`. Parameters:
`-LlvmVersion <string>` (default empty → auto-detect),
`-RepoPath <string>` (default `C:\unbound`).
1. Refuse to continue on a non-x64 or pre-10-22H2 Windows, naming what it found.
2. `winget install --id Microsoft.VisualStudio.2022.BuildTools -e --override
   "--wait --quiet --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"`.
3. LLVM: when `-LlvmVersion` is empty, run `winget show --id LLVM.LLVM --versions`,
   take the highest entry matching `^21\.\d+\.\d+$`, and install that with
   `--version`. If no 21.x exists in the index, stop with an explicit message
   naming what was found — never silently install 22.x, which is the version
   the project avoids.
4. `winget install --id Bazel.Bazelisk -e`.
5. Registry: `AllowDevelopmentWithoutDevLicense = 1` (Developer Mode, so Bazel
   may create symlinks unelevated) and
   `HKLM:\SYSTEM\CurrentControlSet\Control\FileSystem\LongPathsEnabled = 1`.
6. User environment variables (`[Environment]::SetEnvironmentVariable(..., 'User')`),
   each detected and verified to exist, failing loudly if not:
   `BAZEL_LLVM` (LLVM root, default `C:\Program Files\LLVM`),
   `BAZEL_VC` (from `vswhere.exe -products * -latest -property installationPath`
   plus `\VC`), `BAZEL_SH` (`<Git install>\usr\bin\bash.exe`, needed because
   Bazel runs genrule commands — the map bakes — through Bash on Windows).
7. `%USERPROFILE%\.bazelrc`: append only the lines that are not already there —
   `startup --output_user_root=C:/b`, `startup --windows_enable_symlinks`,
   `build --disk_cache=C:/b/disk_cache`. Never rewrite the file.
8. Print `SETUP OK - restart the computer, then run build.ps1`.

**`build.ps1`** — `-RepoPath` (default `C:\unbound`), `-Update` switch.
Verifies `bazel`, `git` and `$env:BAZEL_LLVM\bin\clang-cl.exe` exist (naming
the missing one and pointing back at setup.ps1); with `-Update` runs
`git -C <repo> pull --ff-only`; runs
`bazel build //src/unbound/app:main` from the repo root with all output teed to
`<repo>\windows-build-log.txt`; prints `BUILD OK` plus the reminder that
`play.ps1` is next, or `BUILD FAILED - send windows-build-log.txt`.

**`play.ps1`** — `-Connect <address>`, `-HostGame`, `-Serve`, `-Configure`,
`-Port <int>`, `-RepoPath`. Exactly one mode; default is a local game. Runs
`bazel run //src/unbound/app:main -- --config-dir <repo>\configs <mode args>`.
The explicit `--config-dir` keeps the player's settings in the checkout instead
of inside the Bazel output tree, where the next build would bury them.
(`-HostGame`, not `-Host`: `$Host` is a PowerShell automatic variable.)

**`test.ps1`** — `-RepoPath`. Runs
`bazel test //... --test_output=errors --test_summary=short`, tees to
`<repo>\windows-test-report.txt`, prints `TESTS OK` or
`TESTS FAILED - send windows-test-report.txt`.

## Acceptance criteria

1. `bazel build //...` and `bazel test //...` are green on Linux, with no test
   removed, skipped or weakened.
2. `scripts/dependency-graph.sh --check` is green; `scripts/dependency_rules.txt`
   is unchanged.
3. `.bazelrc` carries no unconditional compiler flag any more: every
   `--copt`/`--cxxopt`/`--host_cxxopt`/`--repo_env`/`--disk_cache` sits under
   `build:linux` or `build:windows`, and `common --enable_platform_specific_config`
   is present. `bazel build --announce_rc //src/unbound/app:main` on Linux still
   shows `-std=c++20`, `-O2`, `-ffp-contract=off` and the clang-21 `repo_env`.
4. No `#ifdef` on the OS is added anywhere outside `src/unbound/platform/`.
   `grep -rn "_WIN32\|__linux__" src/unbound --include=*.cpp --include=*.hpp`
   names only files under `platform/`.
5. `src/unbound/platform/socket_windows.cpp` and `process_windows.cpp` exist and
   define every function declared in `socket.hpp` and `process.hpp`, with no
   extra public symbol.
6. `platform/BUILD.bazel`'s `srcs` selects still have no `//conditions:default`
   arm; the `defines`/`linkopts` selects do.
7. `platform:windows_command_line` builds and its test runs on Linux (it is in
   `bazel test //...`), with no `select()` and no Windows header included.
8. Every `send`/`recv`/`sendto`/`recvfrom`/`setsockopt` call in
   `src/unbound/net`, `src/unbound/serve` and their tests goes through
   `platform::sendBuffer`/`recvBuffer`/`bufferLen` (or `SocketLen` for
   `setsockopt`'s length). No raw `int` socket handle, `ssize_t`, `::close` or
   POSIX socket include remains in those three test files.
9. `//maps/tools:ter_to_source_test` still runs on Linux and is marked
   incompatible elsewhere.
10. `WINDOWS.md` exists at the repo root, README.md links it, and the four
    scripts exist under `tools/windows/`. `tools/toolchain/windows-setup.md`
    and `windows-setup.ps1` are deleted and nothing references them
    (`grep -rn "windows-setup" .` finds nothing outside git history).
11. Every command quoted in `WINDOWS.md` appears verbatim in a script or is a
    single documented `winget`/`gh`/`powershell` invocation; the doc never asks
    the reader to edit a file or improvise a path.
12. No change to `stepWorld`, wire messages, `.fpsmap`, config keys or key
    bindings; `docs/KEYS.md` needs no edit.

## Test contract

**`windowsCommandLine(exe_path, args)`** — the only new logic, and the only new
unit test. Assert exact strings: the escaping rule is a documented format, not
a tuning value.

- *Executable only, no arguments* (`args` empty): `"C:\unbound\main.exe"` →
  `"C:\unbound\main.exe"` (quoted, no trailing space).
- *Plain arguments*: `{"--host"}` → `... "--host"`; two arguments are joined by
  exactly one space.
- *Argument containing a space*: `{"--config-dir", "C:\\my games\\cfg"}` — the
  space survives inside the quotes and produces no extra element.
- *Empty argument*: `{""}` → the element is `""`.
- *Embedded double quote*: `a"b` → `"a\"b"`.
- *Trailing backslash*: `C:\dir\` → `"C:\dir\\"` (the run before the closing
  quote is doubled).
- *Backslash run before an embedded quote*: `a\\"b` (two backslashes then a
  quote) → four backslashes then `\"`.
- *Backslashes not adjacent to a quote*: `C:\a\b` is copied verbatim inside the
  quotes — this is the case that must **not** be over-escaped.
- *Executable path containing a space*: quoted like any other element.
- *Precondition violation*: `exe_path` empty → the function returns an empty
  string (documented outcome, not UB, not a throw). With a non-empty `args` it
  still returns empty.
- Boundary: an argument that is a single backslash; an argument that is a
  single quote.

**Smoke scenario (Linux, existing suites).** `bazel test //...` is the smoke
test for the respelling work: `udp_channel_test`, `websocket_channel_test`,
`config_server_test`, `net_session_test` and `paths_test` exercise every touched
call site through a real loopback socket. They must pass unchanged in
*behaviour* — a diff that only changes how a buffer pointer is spelled must not
change a single assertion.

**Not tested, deliberately:**
- `socket_windows.cpp` and `process_windows.cpp`. They cannot be compiled, let
  alone run, on the Linux dev box; their verification is the playtest below.
  Do not add a fake seam, a mock or a compile-time stub to make them
  "testable" — that would test the mock.
- `bufferLen`, `sendBuffer`, `recvBuffer`: type-adaptation shims whose only
  interesting branch (`int`, and the INT_MAX clamp) does not exist on the test
  platform. A Linux test would pin the identity function and nothing else.
- `.bazelrc` contents, the PowerShell scripts, `WINDOWS.md`, winget package
  availability, the LLVM patch version, and the D3D12 y-up question. All of
  these are checked by a human running the tutorial.
- The exact `lastSocketErrorText()` string for any error code.

## Playtest steps

Two stages. Stage A is the developer's own smoke of the tutorial's *content*
where it can be checked on Linux; stage B is the whole point and is executed by
the non-developer tester on their own PC.

**Stage A (Linux, developer, before handing the doc over).** Read `WINDOWS.md`
top to bottom against this plan: every command it quotes exists in a script;
`gh repo clone tumii/unbound-ai C:\unbound` is the right remote; no step asks
the reader to edit a file. Confirm `bazel test //...` is green and
`bazel build --announce_rc //src/unbound/app:main` still shows `-O2` and
`-ffp-contract=off`.

**Stage B (Windows, the tester).** Settings: a clean Windows 11 (or 10 22H2)
x64 install, 40 GB free, a GPU with current drivers, no dev tools of any kind,
a GitHub account with read access to the repo. Run the steps of `WINDOWS.md` in
order and report after each of these checkpoints:

1. **Steps 1–3 (get the code).** Correct: `C:\unbound` exists and contains
   `WINDOWS.md`. Wrong: `winget` unknown (→ App Installer from the Store), or
   `gh auth login` never opens a browser.
2. **Step 4 (`setup.ps1`).** Correct: ends with `SETUP OK`, and afterwards
   `winget list --id LLVM.LLVM` shows a **21.x** version. Wrong and worth
   stopping for: it installed a 22.x — the project avoids that compiler
   version, so report before building.
3. **Step 6 (`build.ps1`).** This is the mp-units gate that PLAN-packaging
   Phase 2 was waiting on. Correct: `BUILD OK` after 30–90 minutes. Report the
   wall-clock time either way. On failure send `windows-build-log.txt`; the
   first failing translation unit and whether it is a compile error, a link
   error or a Bazel toolchain error is the whole message — do **not** try to
   make it build by dropping `-ffp-contract=off` or changing the optimisation
   level.
4. **Step 7, local game (`play.ps1`).** Correct: a window opens on the default
   map, WASD moves, the jetpack lifts, the weapon fires, the HUD is legible.
   Wrong in the specific way this port risks: the 3D view is **mirrored or
   upside down** — that is the Direct3D 12 NDC-orientation risk from
   PLAN-packaging; screenshot it and report, do not try to fix it by flipping a
   camera. Over-corrected looks the same as correct here, so also confirm that
   text in the HUD reads left-to-right and the sky is up.
5. **Step 7, browser launcher (`play.ps1 -Configure`).** Correct: the default
   browser opens on `127.0.0.1:<port>` (this is `openUrl` → `ShellExecuteW`),
   the page shows the settings, and pressing *start a local game* opens a new
   console window plus the game (this is `spawnSelf` → `CreateProcessW` and
   `windowsCommandLine`). Wrong: the browser never opens, or the started game
   comes up with default settings / on the wrong map — the latter means the
   argument quoting is dropping or mangling arguments; report the exact
   settings chosen.
6. **Step 7, joining (`play.ps1 -Connect <linux box address>`)** against
   `./bazel-bin/src/unbound/app/server_main` running on the developer's Linux
   machine on the same LAN. Correct: the client connects, both players see each
   other move smoothly, and shots register on both sides. This is the
   cross-toolchain determinism proof; report any rubber-banding, or a player
   who visibly desyncs after ~30 seconds of movement. Also confirm the Windows
   Firewall prompt appeared and was allowed.
7. **Step 8 (`test.ps1`).** Correct: `TESTS OK`, with
   `//maps/tools:ter_to_source_test` reported as skipped/incompatible. Send
   `windows-test-report.txt` either way; a per-target failure list is the
   backlog for the next round.

Anything reported from stage B becomes ISSUES.md entries or a follow-up plan;
this plan does not promise a green Windows build, it promises the first honest
attempt at one plus everything needed to reproduce it.

## Sequencing

Buildable, green on Linux after every step. Steps 1–7 are code; step 8 is the
documentation and can be written in parallel by the same coder once step 5 has
fixed the exact flag names.

1. `platform/socket_types.hpp`: add `SocketBufferLen`, `sendBuffer`,
   `recvBuffer`, `bufferLen` on both arms, with the Doxygen from the API
   sketch. `platform/BUILD.bazel`: add the `defines` select to `:socket_types`.
   Nothing uses them yet.
2. Respell the call sites in `net/udp_channel.cpp`, `net/websocket_channel.cpp`
   and `serve/config_server.cpp`. `bazel test //src/unbound/net/...
   //src/unbound/serve/...` must be green with no assertion changed.
3. Respell the three test files and add `//src/unbound/platform:socket` (+
   `:socket_types`) to their `deps`.
4. New `platform/windows_command_line.hpp/.cpp`, its BUILD target and its
   `cc_test`. This is the step the tester can act on; it lands before anything
   that depends on it.
5. `platform/socket_windows.cpp` and `process_windows.cpp`, the `srcs` select
   arms, the `linkopts` selects, and `:process`' dep on
   `:windows_command_line`. Also the Doxygen additions in `socket.hpp` and
   `process.hpp`. Still a no-op on Linux.
6. `.bazelrc` restructure. Verify with
   `bazel build --announce_rc //src/unbound/app:main` that the Linux flag set is
   unchanged, then `bazel test //...`.
7. `maps/tools/BUILD.bazel`: `target_compatible_with`.
8. `WINDOWS.md`, `tools/windows/setup.ps1`, `build.ps1`, `play.ps1`,
   `test.ps1`, the README link, and the deletion of
   `tools/toolchain/windows-setup.md` + `windows-setup.ps1`.

Parallelism: this plan touches `src/unbound/net`, `src/unbound/serve`,
`src/unbound/platform`, `.bazelrc`, `maps/tools/BUILD.bazel` and the repo root.
It **cannot** run beside a plan that edits `net` or `serve`; it can run beside
any plan confined to `physics`, `render`, `ui`, `world` or `app`, with the one
caveat that `.bazelrc` is a shared file and a second plan must not touch it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (`windowsCommandLine`; the socket shims have no real precondition — `bufferLen`'s clamp is documented as `\detail`, not a `\pre`, because it has a defined outcome).
- [x] Every number has a source: `MAKEWORD(2, 2)` (Winsock 2.2, the version SDL and every modern app requests), `32768` (`GetModuleFileNameW`'s long-path ceiling), `INT_MAX` (the `int` parameter of Winsock `send`), `C:/b` (a short output root, from the deleted `windows-setup.md`'s step 6 rationale), LLVM `21.x` (the pin in `.bazelrc`'s comment and `llvm/llvm-project#175831`), `40 GB` / `30–90 minutes` (engineering estimates, flagged as such in the doc). No game-tuning constants are introduced.
- [x] No new dependency edge violates MAP.md; no include cycle. `net -> platform` and `serve -> platform` already exist in `scripts/dependency_rules.txt`; `windows_command_line` is a new target inside `platform`.
- [x] Simulation invariants in GUIDELINES.md hold: `stepWorld` is untouched, no fixed-point or `TickPoint` change, and `-ffp-contract=off` is carried to the Windows arm as `/clang:-ffp-contract=off` rather than dropped.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

**Checks the planner could not perform**, stated plainly because a coder will
hit them and must not think they are settled:

- Nothing in the Windows half of this plan has been compiled. There is no
  Windows machine in reach; the `.bazelrc` `build:windows` block, the
  `--compiler=clang-cl` toolchain selection, the `BAZEL_LLVM`/`BAZEL_VC`/
  `BAZEL_SH` environment triple, the `-DEFAULTLIB:` linkopt spelling and the
  `NOMINMAX` placement are all best-effort first approximations derived from
  Bazel's Windows documentation and the Win32 API contracts. Playtest step B3
  is what turns them into facts.
- Whether mp-units 2.5.0 instantiates cleanly under clang-cl against the MSVC
  STL is unknown and is the top risk in the whole plan (it is the risk
  PLAN-packaging's Phase-2 gate exists for). A failure there is a re-plan, not
  a fix inside this one.
- Whether Bazel copies `SDL3.dll` next to `main.exe` such that `bazel run`
  finds it has not been verified. If step B4 fails with a missing-DLL dialog,
  the workaround to report is a manual copy of the DLL beside the exe; the
  proper fix belongs to PLAN-packaging Phase 3.
- Whether `winget`'s index currently carries an LLVM 21.x build was not checked
  against a live index; `setup.ps1` fails loudly rather than guessing.
