# PLAN-windows-branch-intake: take the hermetic page-generator fix, keep Windows macros out of the headers

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "there is a fix on claude/clever-hypatia-1dim0t for windows, apply it"; branch `origin/claude/clever-hypatia-1dim0t` (fetched by the developer), merge base `4b4a979`, two commits.
Concept sources: docs/GUIDELINES.md "Architecture" (Linux primary, Windows the test platform with the highest user count); STATUS "Build, run, test" ("No `#ifdef` on the OS above `platform/`"); ISSUE 26-09-03-07 (hermetic build inputs). Decided with the developer: review and include the branch; the variable rename is a Windows artefact.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The Windows build needed two fixes on the branch. The first is right and is taken as is: the serve page generators ran a bare `python3` in their genrules, which Windows does not have. They become `py_binary` tools with the rules_python interpreter. The second only treats a symptom. A local named `far` in `app/main.cpp` broke because `<windows.h>` defines `far` and `near` as empty macros, and that header reaches `main.cpp` through `platform/socket_types.hpp`, which includes `<winsock2.h>` in a public header. So does every TU that includes a net or serve header. The rename is dropped. Instead the OS socket headers move into a header that only `.cpp` files include, and a merge-gate assertion keeps both kinds of leak (OS headers in public headers, bare host tools in genrules) from coming back.

## Scope

- In:
  - Cherry-pick `6095ab8` "Run the serve page generators as py_binary tools" (`MODULE.bazel` comment, `src/unbound/serve/BUILD.bazel`: `:make_info_page` and `:embed_html` `py_binary`s, genrules call `$(execpath ...)`).
  - Do not take `b69b491` ("farfarfarfaraway", renames `far` -> `farfar` in `app/main.cpp` `ownLookAim`).
  - Split `platform/socket_types.hpp`: the OS-free handle surface stays; the OS includes and the OS-typed helpers move to a new `platform/socket_os.hpp`, included only by `.cpp` files.
  - Two new assertions in `scripts/check_structural_deps.sh`: OS headers only in `src/unbound/platform/`, never in a header other than `socket_os.hpp`, and `socket_os.hpp` only from `.cpp`; no genrule `cmd` starting with a bare interpreter.
- Out (non-goals and follow-ups):
  - A Windows build inside the merge gate (cross-compiling with clang-cl, lld-link and a fetched Windows SDK/CRT as a Bazel repository). That is the real guard against Windows-only breakage; it belongs with ISSUE 26-09-03-07 as a follow-up. Note it there.
  - The hermetic C++ toolchain (ISSUE 26-09-03-07 (a)).
  - Renaming any other `near`/`far` identifiers (tests use them freely; they are safe once `<windows.h>` stays out of their TUs).

## Current state

- `git log main..origin/claude/clever-hypatia-1dim0t`: `6095ab8` (Claude, py_binary tools) and `b69b491` (developer's teammate, the rename). `git show 6095ab8` is the full diff (24 lines); `src/unbound/serve/BUILD.bazel` genrules `info_page` (~line 84) and `config_page` (~line 100) still run `python3 $(location ...)` on main.
- `src/unbound/platform/socket_types.hpp`: under `#ifdef _WIN32` includes `<winsock2.h>`, `<ws2tcpip.h>`, else `<arpa/inet.h>`, `<netinet/in.h>`, `<netinet/tcp.h>`, `<sys/socket.h>`. It declares `SocketHandle`, `k_invalid_socket`, `SocketLen`, `k_send_no_signal` (`MSG_NOSIGNAL` on POSIX), `SocketBufferLen`, `SocketSSize`, `sendBuffer`, `recvBuffer` and a length-narrowing helper (read the rest of the file). Target `//src/unbound/platform:socket_types` carries `defines = NOMINMAX, WIN32_LEAN_AND_MEAN` on Windows, propagating to every dependent.
- Includers of `socket_types.hpp`: `platform/socket.hpp`, `net/udp_channel.hpp`, `net/websocket_channel.hpp`, `serve/config_server.hpp`. Those three public headers use only `platform::SocketHandle` and `platform::k_invalid_socket`. The BSD calls (and so the OS types) are in `platform/socket_{posix,windows}.cpp`, `net/udp_channel.cpp`, `net/websocket_channel.cpp`, `serve/config_server.cpp`. BUILD deps: `src/unbound/net/BUILD.bazel` (~lines 45, 59, 189, 363), `src/unbound/serve/BUILD.bazel` (~lines 43, 172).
- No other header under `src/` or `unbound/` includes an OS header; `platform/process_windows.cpp` includes `<windows.h>` itself (a `.cpp`, fine).
- `scripts/check_structural_deps.sh`: structural assertions run by `scripts/dependency-graph.sh --check`; the header comment says each assertion is one `bazel query`.
- `MODULE.bazel`: `rules_python` 2.3.2 is already a dep (py_tests); its comment claims "uses the system python3 found on PATH, no hermetic interpreter fetched". Whether a `py_binary` used as a genrule tool fetches an interpreter repository on first build is to be observed in step 1.

## Design

- Step 1, cherry-pick: `git cherry-pick 6095ab8` onto the work branch (keep its message and trailers). If `src/unbound/serve/BUILD.bazel` conflicts because main moved, resolve to main's genrule arguments with the `$(execpath ...)` tool and `tools = [":make_info_page"]` / `[":embed_html"]`. Check that `bazel build //src/unbound/serve/...` works in the agent sandbox with the existing disk cache. If it needs a host not yet allowed (an interpreter download), do not work around it: record the host in ISSUE 26-09-03-07 (b) and say so in the hand-over. Also correct the `MODULE.bazel` comment to what is true (system or hermetic interpreter).
- Step 2, header split (`src/unbound/platform/`):
  - `socket_types.hpp` keeps exactly `SocketHandle` and `k_invalid_socket` (`std::uintptr_t` / `~0` on Windows, `int` / `-1` elsewhere, under `#ifdef _WIN32` with no include besides `<cstdint>`). Its target loses `defines`.
  - New `socket_os.hpp` + target `//src/unbound/platform:socket_os` (header-only, deps `:socket_types`, visibility the three packages): `#ifdef _WIN32` first `#ifndef NOMINMAX` / `#define NOMINMAX` and the same for `WIN32_LEAN_AND_MEAN`, then `<winsock2.h>`, `<ws2tcpip.h>`; else the four POSIX headers. Then everything else that was in `socket_types.hpp` (`SocketLen`, `k_send_no_signal`, `SocketBufferLen`, `SocketSSize`, `sendBuffer`, `recvBuffer`, the narrowing helper) with their Doxygen. The macros are set in the header itself, so the TU that includes it is protected whatever its BUILD target's defines.
  - `socket.hpp` includes `socket_types.hpp` only (check that its declarations need nothing else; if one needs an OS type, move that declaration's use behind `SocketHandle` or into `socket_os.hpp`).
  - `.cpp` files that call the BSD API include `src/unbound/platform/socket_os.hpp` and their targets depend on `:socket_os`: `platform/socket_posix.cpp`, `platform/socket_windows.cpp`, `net/udp_channel.cpp`, `net/websocket_channel.cpp`, `serve/config_server.cpp`. Headers keep `socket_types.hpp`.
- Step 3, guards in `scripts/check_structural_deps.sh` (update its header comment: "most assertions are one `bazel query`; the include and genrule assertions are greps over the tracked sources"):
  - "os-headers-in-platform": `git ls-files 'src/**' 'unbound/**'` files that `#include` one of `windows.h`, `winsock2.h`, `ws2tcpip.h`, `iphlpapi.h`, `sys/socket.h`, `netinet/in.h`, `netinet/tcp.h`, `arpa/inet.h` must be under `src/unbound/platform/` and be a `.cpp`, or `src/unbound/platform/socket_os.hpp`.
  - "socket-os-from-cpp-only": every file including `socket_os.hpp` ends in `.cpp` or `.cc`.
  - "no-bare-interpreter-in-genrule": no tracked `BUILD.bazel` or `.bzl` line matches `cmd *= *"(python3?|bash|sh|perl) ` (tools run through a `py_binary`/`sh_binary` or a toolchain).
  - Each failing assertion prints its name and the offending lines, then exits 1, like the existing ones.
- `app/main.cpp` keeps `double const far = ...` unchanged; with step 2, `<windows.h>` no longer reaches it.
- No sim, wire, snapshot or kernel-hash change.

### Public API sketch

```cpp
// src/unbound/platform/socket_types.hpp
/// \brief A socket handle as the transports store it, free of OS headers so a public header can
///   name it without pulling <winsock2.h> (and its `near`/`far`/`min`/`max` macros) into every
///   includer. The BSD-style calls on it, and their OS types, are in socket_os.hpp.
#ifdef _WIN32
using SocketHandle = std::uintptr_t;                                ///< SOCKET
inline constexpr SocketHandle k_invalid_socket = ~SocketHandle{0};  ///< INVALID_SOCKET
#else
using SocketHandle = int;
inline constexpr SocketHandle k_invalid_socket = -1;
#endif

// src/unbound/platform/socket_os.hpp
/// \brief The OS socket headers and the types and helpers whose spelling differs per OS
///   (SocketLen, k_send_no_signal, SocketBufferLen, SocketSSize, sendBuffer, recvBuffer, the
///   length narrowing). Include from .cpp files only; on Windows it defines NOMINMAX and
///   WIN32_LEAN_AND_MEAN before <winsock2.h> when the TU has not.
/// \detail (moved Doxygen of each helper unchanged)
```

## Acceptance criteria

- `git log` of the merged branch contains `6095ab8`'s change (cherry-picked) and not `b69b491`'s; `app/main.cpp` still names the local `far`.
- No genrule in the repo runs a bare `python3`; `bazel build //src/unbound/serve:config_page //src/unbound/serve:info_page` works on Linux.
- No file under `src/` or `unbound/` other than `platform/*.cpp` and `platform/socket_os.hpp` includes an OS socket or windows header; `socket_os.hpp` is included only from `.cpp`/`.cc` files.
- `scripts/dependency-graph.sh --check` runs the three new assertions; each fails on a deliberately bad line (checked by hand, not committed) and passes on the tree.
- Windows (developer machine, clang-cl): `bazel build //src/unbound/app:main //src/unbound/app:server_main` succeeds with `far` unrenamed.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` (the moved deps), `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` green on Linux.

## Test contract

- No behaviour changes, so no new gtests. The existing `platform/socket*_test`, `net/udp_channel*_test`, `net/websocket*_test`, `serve/config_server_test` must stay green: they are the regression net for the split.
- The new script assertions are the guard; the reviewer checks each by running the gate.
- Do not test: header contents, macro presence.
- Smoke: `//:smoke` (loopback session through the channels) stays green.

## Playtest steps

- P-WIN: on Windows, from a clean checkout of main after the merge: `bazel build //src/unbound/app:main //src/unbound/app:server_main //dist:unbound_windows_zip` with the documented Windows flags (`tools/windows/`). Correct: builds with no python3 on PATH (only `py.exe`) and without editing `main.cpp`. Then `./play --configure`: the browser panel and the info page load (the generated pages are embedded). Wrong: a genrule error about `python3`, or a `far`/`near` syntax error anywhere.

## Sequencing

1. Cherry-pick `6095ab8`, fix the `MODULE.bazel` comment, build serve on Linux. Builds alone.
2. Header split: `socket_types.hpp`, new `socket_os.hpp` + target, the five `.cpp` includes and BUILD deps. Builds alone (one commit: the header move and its users together).
3. The three assertions in `scripts/check_structural_deps.sh`. Builds alone; run the gate.

Disjoint from every other ready plan. After the merge, the orchestrator deletes the branch reference from its notes; the remote branch belongs to the developer.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
