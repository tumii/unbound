# PLAN-version-handshake-client: the connecting box says "server is X, you are Y"; hosts log their version

Status: ready (blocked until `PLAN-version-handshake-wire.md` is merged)
Pair: low
Backlog source: `docs/backlog/ZZZ-housekeeping.md`, RUNWAY "next" (versioning), via the follow-ups of the landed game-version plan:
> - Carry the game version in the connect handshake, so a mismatched client gets "server is 2650A, you are 2649A" instead of a decode error (the wire has no protocol version today).
> - Show the version in the config page, the info page and the dedicated server's start-up log.

Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: part 2 of 3.
- Part 1 (`PLAN-version-handshake-wire.md`) provides `JoinRefusalReason::k_version_mismatch` and `decodeJoinRefusedVersion`.
- Part 3 (`PLAN-version-pages.md`) has files disjoint from this part and may run in parallel with it.

## Goal

A playtester who joins a host of another version sees "server is 2650B, you are 2650A" in the connecting box and on the console, instead of "the server is full" or an endless wait. A host (`--host` or `--serve`) prints its version in its first start-up line, so a tester can compare builds from the console.

## Scope

- In:
  - `ConnectRefusal::k_version_mismatch` and `ConnectProgress::server_version`.
  - `versionMismatchText`, and `connectHintLines` for the new refusal.
  - `client_session.cpp` maps reason 3 and reads the server's version from the refusal; its console line names both versions.
  - `printHostingBanner` names the version.
- Out (non-goals; do not add):
  - Any wire change (part 1).
  - The config page and info page (part 3).
  - Rewording the 5-second checklist line "host running and on the same release".
  - A version check in the stress client or in `tools/` binaries.

## Current state (at part 1's merge)

- `src/unbound/shell/connect_progress.hpp`: `enum class ConnectRefusal : std::uint8_t { k_none, k_server_full, k_kicked }`. `struct ConnectProgress { connected, hellos_sent, seconds_waiting, refusal }`. `connectBoxTitle` and `connectHintLines` follow, with the refusal rule at 33–43.
  - `connect_progress.cpp:19-23`: any refusal gives two lines, `k_kicked ? "you were kicked" : "the server is full"` and then "close the window to quit".
  - `//src/unbound/shell:connect_progress` has no deps (`shell/BUILD.bazel:40-45`).
- `src/unbound/session/client_session.cpp`:
  - `connectRefusalFor` (97–100) maps `k_kicked` to `k_kicked` and every other reason to `k_server_full`. After part 1 this wrongly maps `k_version_mismatch` to full.
  - `joinRefusalText` (104–106) gives the console wording.
  - The pre-Welcome loop handles `k_join_refused` at 343–352: it prints `"[net] %s:%u refused the join -- %s"`, sets `connect_progress.refusal`, publishes and returns.
  - The in-session switch does the same at 904–915, with "ended the session".
  - Both handlers sit inside a `try` whose `catch` drops the datagram as garbage.
- `app/main.cpp:1840` shows the connecting box whenever `view->connect.refusal != k_none`, and `app/shell_panels.hpp` `drawConnectingBox` draws title and lines. Neither needs a change.
- `src/unbound/session/hosting.{hpp,cpp}`: `printHostingBanner(port)` prints `"[net] hosting on udp/%u; LAN addresses: %s\n"`. It is called by `host_session.cpp:109` (`--host`) and `dedicated_server.cpp:49` (`--serve`), before the `[serve] '<name>' on udp/...` line. The `:hosting` deps are `platform:socket` and `replay:settings` (`session/BUILD.bazel:740-748`). No test or script matches the banner text (`grep -rn 'hosting on udp'`).
- `client_session_test.cc:1068-` `ConnectProgressSmokeTest` drives a real `runClientThread` against a bound UdpChannel nobody polls. It is the precedent for this part's smoke test.
- `unbound/common/game_version.hpp`: `formatGameVersion`, `k_game_version`, `k_game_versions`. `* -> common` is allowed.

## Design

| File | Change |
|---|---|
| `src/unbound/shell/connect_progress.hpp` | enum value, field, `versionMismatchText`, `connectHintLines` Doxygen |
| `src/unbound/shell/connect_progress.cpp` | implement |
| `src/unbound/shell/BUILD.bazel` | `:connect_progress` gains `//unbound/common:game_version` |
| `src/unbound/session/client_session.cpp` | both `k_join_refused` handlers (below) |
| `src/unbound/session/hosting.hpp`, `hosting.cpp` | banner text |
| `src/unbound/session/BUILD.bazel` | `:hosting` gains `//unbound/common:game_version`. `:client_session` gains no dep: it names `GameVersion` only through `messages.hpp` and `connect_progress.hpp` and does not include `game_version.hpp` |

`client_session.cpp`, in both handlers:
- `connectRefusalFor` maps each reason to its own `ConnectRefusal` (`k_server_full`, `k_kicked`, `k_version_mismatch`).
- For `k_version_mismatch` the handler sets `connect_progress.server_version = decodeJoinRefusedVersion(datagram)` before publishing.
  - If that throws, the existing `catch` drops the datagram, the refusal is not applied and the client keeps Helloing. This is accepted, since a versioned server always sends 5 bytes.
- Console line: `[net] <host>:<port> refused the join -- <text>` (or `ended the session -- <text>`). `<text>` is `versionMismatchText(server_version)` for the new reason and today's `joinRefusalText` for the others.

Banner: `"[net] hosting version <V> on udp/<port>; LAN addresses: <list>"` with `V = formatGameVersion(k_game_version)`. This one line covers `--host` and `--serve`, so the dedicated server's start-up log names the version without touching `dedicated_server.cpp`.

### Public API sketch

```cpp
// src/unbound/shell/connect_progress.hpp

/// \brief Why the host ended a connect attempt or a session; final once set.
enum class ConnectRefusal : std::uint8_t { k_none, k_server_full, k_kicked, k_version_mismatch };

struct ConnectProgress {
    // connected, hellos_sent, seconds_waiting, refusal: unchanged
    /// \brief The host's game version from its refusal; meaningful only when refusal is
    ///   k_version_mismatch (default-constructed otherwise).
    GameVersion server_version{};
};

/// \brief "server is <S>, you are <C>", with S = formatGameVersion(server) and
///   C = formatGameVersion(k_game_version). Example: "server is 2650B, you are 2650A".
/// \detail Also used for the client's console line. Pure.
/// \pre `isValidGameVersion(server)`; otherwise undefined.
[[nodiscard]] std::string versionMismatchText(GameVersion server);

/// \brief The lines the connecting box shows under its title.
/// \detail refusal other than k_none: exactly two lines whatever the other fields hold: the
///   reason line, then "close the window to quit". The reason line is "the server is full"
///   (k_server_full), "you were kicked" (k_kicked) or versionMismatchText(progress.server_version)
///   (k_version_mismatch). refusal k_none: unchanged (connected: empty; seconds_waiting < 5.0:
///   one line "waiting for the host (N s)"; otherwise that line plus the four checklist lines).
/// \pre progress.seconds_waiting >= 0; with refusal k_version_mismatch,
///   isValidGameVersion(progress.server_version).
[[nodiscard]] std::vector<std::string> connectHintLines(ConnectProgress const& progress,
                                                        std::uint16_t port);
// connectBoxTitle: unchanged (any refusal: "<host>:<port> refused the join" when not connected,
// "... ended the session" when connected).
```

```cpp
// src/unbound/session/hosting.hpp
/// \brief Prints the one-line "[net] hosting version <V> on udp/<port>; LAN addresses: a, b"
///   banner (V = formatGameVersion(k_game_version)), for both host paths (--host and --serve).
/// \detail "none found" when platform::localIpv4Addresses() is empty (a sandbox, or an
///   unreachable OS query): the port still listens, this is diagnostic only.
void printHostingBanner(std::uint16_t port);
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/shell/connect_progress.hpp` | `//src/unbound/shell:connect_progress` | 112 |
| `src/unbound/session/hosting.hpp` | `//src/unbound/session:hosting` | 15 (comment only) |
| `client_session.cpp` | `//src/unbound/session:client_session` | 9 (source only) |

`connect_progress.hpp` reaches 112 targets through `shell:session_datums`. Its edit is the first step, alone and API-compatible: a new enum value at the end, a new defaulted field, and a new function.
Size: 7 files, 2 modules (`shell`, `session`), about 20 coder turns.

### Derived data

None: no wire, sim, snapshot or replay change. Series cut: see part 1. The series is cut at whichever of parts 2 and 3 merges second.

## Acceptance criteria

- `ConnectRefusal` has `k_version_mismatch`, and `ConnectProgress` has `server_version`.
- `connectHintLines` and `versionMismatchText` match their Doxygen.
- `connectRefusalFor` in `client_session.cpp` maps all three reasons one-to-one, and no reason falls to `k_server_full` by default.
- Both `k_join_refused` handlers set `server_version` from `decodeJoinRefusedVersion` for reason 3, and their console line uses `versionMismatchText`.
- `printHostingBanner` prints `[net] hosting version <V> on udp/...`. `dedicated_server.cpp` and `host_session.cpp` are unchanged.
- The four merge-gate checks and `tools/run_tests.sh` are green.

## Test contract

"Another version" means `k_game_versions.end()[-2].version`.

- `versionMismatchText`:
  - With `k_game_version` it gives "server is V, you are V", where V = `formatGameVersion(k_game_version)`.
  - With another version it gives "server is " + that version's text + ", you are " + V.
  - Do not test an invalid version (undefined).
- `connectHintLines`:
  - `k_version_mismatch` gives exactly two lines, `versionMismatchText(server_version)` and "close the window to quit". This holds for connected true and false and for seconds_waiting 0, 4.9 and 100.
  - The existing `k_server_full` and `k_kicked` lines are unchanged.
  - With refusal `k_none`, a non-default `server_version` changes nothing.
- `connectBoxTitle` with `k_version_mismatch`: "refused the join" when not connected, "ended the session" when connected.
- Smoke (in `client_session_test.cc`, modelled on `ConnectProgressSmokeTest`):
  - Bind a `UdpChannel` on port 0 with `setLatchFilter(k_hello)` and run a real `runClientThread` against it.
  - On every received datagram whose type is `k_hello`, answer `encodeJoinRefused(JoinRefusalReason::k_version_mismatch, another version)`.
  - Expect the published `SessionView::connect` to reach `refusal == k_version_mismatch` with `server_version == another version` and `connected == false` within a few seconds. Expect the client thread to end on its own.
  - Skip, as the precedent does, when loopback UDP is unavailable.
- Do not test: the banner (stdout only), the current version's text, the box's drawing.

## Playtest steps

- P-NET-44 Version mismatch on connect (two builds: `main` after this series, and a worktree whose newest `k_game_versions` row is another version; the simplest is `main` before the series cut versus after it).
  - Host with one build (`./play --host`). Its console's first `[net] hosting version <V> on udp/7777` line names its version.
  - Join from the other build (`./play --connect 127.0.0.1`, or a second machine).
  - Correct: within about a second the connecting box reads "127.0.0.1:7777 refused the join", then "server is <host's V>, you are <yours>", then "close the window to quit". The console prints the same text after `refused the join --`.
  - Wrong: "the server is full", the waiting checklist, a hang, or a crash.
  - Repeat with the dedicated server (`./play --serve`): its first `[net]` line names the version, and the joiner sees the same box.
  - Same-version join still works.

## Sequencing

1. `connect_progress.{hpp,cpp}` and its BUILD dep. This commit stands alone and rebuilds about 112 targets once.
2. `client_session.cpp` handlers and `connectRefusalFor`. One commit.
3. `hosting.{hpp,cpp}` banner and the `:hosting` dep. One commit.

Each step builds and tests green on its own. Part 3 has disjoint files and can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
