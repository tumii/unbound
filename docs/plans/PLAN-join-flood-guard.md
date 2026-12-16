# PLAN-join-flood-guard: repeat Hellos are throttled and the server says who it refused

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-16.md ("a user used an old build, should be in the server logs of arx, first third somewhere. I got a lot of \"first datagram\", seems to not block repeat wrong messages. User did not get a good error message, I did not get a good error message. We found it when he tried to host and the server version was not shown. (current build seems to be smart enough not to try to connect to wrong version, but I think we need protection against repeat connect requests (ddos))"); developer in planning: "would be good to add some logging of server stats/errors then; I hoped we could also find the one netcode hickup (around the same time) in the logs".
Concept sources: none (netcode).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A client that keeps sending Hellos the server refuses (an old build, a script, a flood) costs the server at most a few slot admissions per 10 s and a few log lines, and the operator can read from the dedicated server's log who was refused and why, plus a periodic net summary to find hiccups later. The client side of the message is already right for builds with the handshake; a build without it cannot be fixed retroactively.

## Scope

- In: a per-(address, port) admission limit in `UdpChannel`; "first datagram" logged only for an admission the limit lets through as the first of its window; channel counters for admissions and drops; `GameHost` counts version refusals with the last refused version; the dedicated server prints one `net` line per tick-load window with traffic, admissions, drops and refusals.
- Out: socket-buffer overflow counters (`SO_RXQ_OVFL`), log files (stdout stays the log; the operator's service manager keeps it), the listen host's net line (follow-up), any client change.

## Current state

- `net/udp_channel.cpp` `receive()` (about lines 405-445): server side, a Hello (latch byte) carrying the valid address-bound token from an unknown (address, port) is admitted as a new `Peer` (up to `k_max_peers` = 72) and, with `setLogNewPeers(true)`, prints `[net] first datagram from a.b.c.d:port`. There is no limit on how often one (address, port) is admitted again after its peer was released.
- `server/game_host.cpp` `handleDatagram`: a Hello whose `decodeHelloVersion` (`net/messages.hpp`, `std::optional<GameVersion>`) is not `k_game_version` gets `encodeJoinRefused(k_version_mismatch)` and the peer is released or disconnected. Nothing is logged or counted.
- So a client that cannot read the refusal (a build from before the handshake, P-NET-50) or simply retries Hellos (`session/client_session.cpp`: `k_reconnect_hello_interval` = 1 s) is admitted, refused and disconnected once per Hello, with one "first datagram" line each: the reported log spam.
- The out-of-band query path already has a per-address limiter to copy: `admitQueryAnswer`, `k_query_answers_per_window` = 16 per `k_query_window` = 1 s, `k_query_limit_addresses` = 256 tracked addresses (`net/udp_channel.hpp`).
- `session/dedicated_server.cpp` logs to stdout only: start-up, joins and leaves, and every `k_tick_load_window_ticks` = 1000 ticks (10 s) a `[serve] tick ...` line (`session/tick_load.hpp` `tickLoadLine`) while a player is connected. `UdpChannel` exposes `bytesSent`, `bytesReceived`, `sendFailures`, `oversizeDrops`, `peerCount`. The dedicated server owns its `UdpChannel link` (line 59).
- The client already shows `versionMismatchText(server_version)` on a refusal (`shell/connect_progress.cpp`), and the browser filters servers of other versions (P-CFG-60).

## Design

Modules: `//src/unbound/net:net` (udp_channel), `//src/unbound/server:game_host`, `//src/unbound/session` (new leaf `:net_stats`, `dedicated_server.cpp`). No new cross-package edge (session already depends on net and server).

### Admission limit (UdpChannel)

- `k_admissions_per_window = 3`, `k_admission_window = std::chrono::seconds(10)`, `k_admission_limit_entries = 256`. Engineering choice: a legitimate client is admitted once per connection; 3 per 10 s leaves room for a reconnect and a retry, while an old client's 1 s retry loop drops from 10 admissions to 3 per window. Keyed by (address, port) so many players behind one NAT are never limited together.
- In `receive()`, at the point a new peer would be pushed (after the token check and the `k_max_peers` check): `admitNewPeer(addr, port)` decides like `admitQueryAnswer` (window per key starting at its first admission; table full of live windows -> refuse). A refused admission drops the datagram silently (no peer, no reply) and adds 1 to `admissionDrops()`. An allowed one adds 1 to `admissions()`.
- Logging: with `setLogNewPeers(true)`, the "first datagram" line prints only for the first admission of a key's window; later admissions in the same window print nothing. When a key's window ends with drops > 0, the next admission of that key prints `[net] a.b.c.d:port: <n> joins dropped by the rate limit` before its "first datagram" line. (The periodic net line carries the totals either way.)

### Version refusals (GameHost)

- `GameHost` counts each version-mismatch refusal and remembers the last refused Hello's version (nullopt for a Hello without one). `takeVersionRefusals()` returns and resets them.

### Net line (dedicated server)

- New leaf `session/net_stats.{hpp,cpp}`, target `//src/unbound/session:net_stats` (deps: `//unbound/common:game_version` for `formatGameVersion`, and `//src/unbound/server:game_host` for `VersionRefusals`): `NetWindowStats` and `netStatsLine`.
- `dedicated_server.cpp`, at each completed tick-load window: diff the channel's cumulative counters against the previous window's, take `host.takeVersionRefusals()`, and print `[serve] <netStatsLine>` when a player is connected or any of admissions, admission drops or version refusals is above 0 in the window. The window length is the tick-load window (`k_tick_load_window_ticks` ticks at 100 Hz).

### Public API sketch

```cpp
// net/udp_channel.hpp, UdpChannel
/// \brief New peers admitted per (address, port) within one k_admission_window; further
///   admissions from that pair are dropped (no peer, no reply) until its window ends.
/// \detail A window starts at the pair's first admission after its previous window ended. Up to
///   k_admission_limit_entries pairs are tracked; when all of them are inside their window a new
///   pair is dropped too. Only server-side admissions count (a connectTo channel admits nobody).
static constexpr std::size_t k_admissions_per_window = 3;
static constexpr std::chrono::milliseconds k_admission_window{10'000};
static constexpr std::size_t k_admission_limit_entries = 256;

/// \brief New peers admitted since construction.
[[nodiscard]] std::uint64_t admissions() const;
/// \brief Admissions refused by the k_admissions_per_window limit since construction.
[[nodiscard]] std::uint64_t admissionDrops() const;

/// setLogNewPeers \detail change: the "[net] first datagram from a.b.c.d:port" line prints for
///   the first admission of a pair's window only; when that pair's previous window ended with
///   drops, "[net] a.b.c.d:port: <n> joins dropped by the rate limit" prints first.

// server/game_host.hpp
/// \brief Version-mismatch refusals since the last take.
struct VersionRefusals {
    std::uint32_t count = 0;
    /// The game version of the last refused Hello; nullopt when it carried none (a build from
    /// before the handshake) or when count is 0.
    std::optional<GameVersion> last_version;
};
/// \brief The refusals counted since the last call, then resets them. Every Hello refused with
///   k_join_refused(k_version_mismatch) counts once.
[[nodiscard]] VersionRefusals takeVersionRefusals();

// session/net_stats.hpp
/// \brief One log window of a server socket.
struct NetWindowStats {
    double seconds = 0.0;             ///< window length
    std::uint64_t bytes_in = 0;       ///< received in the window
    std::uint64_t bytes_out = 0;      ///< sent in the window
    std::size_t peers = 0;            ///< peers at the window's end
    std::uint64_t admitted = 0;       ///< new peers admitted in the window
    std::uint64_t admit_drops = 0;    ///< admissions refused by the rate limit
    std::uint64_t send_failures = 0;  ///< sends the OS refused
    VersionRefusals refusals;         ///< version-mismatch refusals
};
/// \brief "net in=<i>kB/s out=<o>kB/s peers=<p> admitted=<a> admit_drops=<d>
///   send_failures=<f> version_refused=<r>", the rates bytes / 1000 / seconds with one decimal;
///   when refusals.count > 0 followed by " (last <formatGameVersion(v)>)" or " (last none)" for
///   a Hello without a version. Pure.
/// \pre seconds > 0.
[[nodiscard]] std::string netStatsLine(NetWindowStats const& stats);
```

`dedicated_server.hpp` Doxygen of the pacing/load paragraph gains: "Each completed window also logs `[serve] <netStatsLine>` with the window's channel deltas and `takeVersionRefusals()`, when a player is connected or the window admitted, dropped or refused anyone."

### Blast radius

- `//src/unbound/net:net` (udp_channel.hpp): 100 dependents; the header edit (constants, two getters, private table) is step 1 alone.
- `//src/unbound/server:game_host`: 85; step 2 alone.
- New `//src/unbound/session:net_stats`: 0 dependents before step 4; `//src/unbound/session:dedicated_server`: 14.
- Changed files: udp_channel.hpp/.cpp, game_host.hpp/.cpp, net_stats.hpp/.cpp (new), session/BUILD.bazel, dedicated_server.hpp/.cpp. Three modules, about 60 coder turns.

### Derived data

None: no wire format change (the refusal and Hello are unchanged), no snapshot or kernel change. `scripts/dependency_rules.txt`: the new target's edges (session -> common) are already allowed for the package.

## Acceptance criteria

- One (address, port) sending a valid-token Hello every 100 ms for 10 s to a latch-filtered `UdpChannel` whose peers the caller disconnects after each admission is admitted exactly 3 times; `admissionDrops()` counts the rest; a second port of the same address is admitted independently.
- After the window ends the pair is admitted again (3 more).
- With `setLogNewPeers(true)` the scenario prints one "first datagram" line per window and, on the next window's first admission, the dropped-count line.
- A `GameHost` fed Hellos with another version (and one with none) returns their count and the last one's version from `takeVersionRefusals()`, then 0.
- `netStatsLine` matches its documented format for: no refusals; refusals with a version; refusals without one.
- The dedicated server prints a `[serve] net ...` line every 10 s while a refused client keeps retrying with nobody playing.

## Test contract

- `UdpChannel` (loopback sockets, as the existing channel tests): admission limit per pair (3 admitted, 4th dropped, other port unaffected, window expiry re-admits; pass the window with a test clock if the existing tests have one, else the test waits `k_admission_window` once and is tagged `manual`/`smoke` per ORCHESTRATION's slow-test rule); counters; an admitted peer's further datagrams never count as admissions; the table-full case (k_admission_limit_entries pairs inside their window -> a new pair is dropped).
- `GameHost::takeVersionRefusals`: count, last version, nullopt for a version-less Hello, reset after take; a matching-version Hello is not counted.
- `netStatsLine`: the three format classes; `seconds` other than 10 scales the rates.
- Smoke: a dedicated-server-level test is not required; the channel scenario above is the smoke.
- Do not test: the exact limit numbers beyond "equals the constant"; log wording other than `netStatsLine`'s documented format.

## Playtest steps

- P-NET-57 Old build hammering a server (a build from before the version handshake, which cannot read the refusal and keeps retrying: `git worktree add generated/build-prehandshake 7f618361a` and build there; on one machine `./play --serve` from `main`, on another the old build `./play --connect <ip>`, left trying for one minute). Correct: the server's console shows at most 3 `[net] first datagram` lines for that client per 10 s, a `[serve] net ...` line every 10 s with `version_refused` above 0 and `(last none)`, and a client on the current build can join and play normally meanwhile. Wrong: one "first datagram" line per second, or no net line while nobody plays.

Supersedes: none (P-NET-50 stays: it checks the client's message).

## Sequencing

1. `udp_channel.hpp/.cpp`: constants, getters, `admitNewPeer`, logging rule. Build `//...`.
2. `game_host.hpp/.cpp`: counters and `takeVersionRefusals`. Build `//...`.
3. `session/net_stats.{hpp,cpp}` + BUILD target. Build `//src/unbound/session/...`.
4. `dedicated_server.{hpp,cpp}`: the net line. Build `//...`.

Disjoint files from every other plan of this backlog.

## Out of scope / follow-ups

- The same net line for a listen host (`session/host_session.cpp`).
- Kernel receive-buffer overflow counts, to tell a dropped-burst hiccup from a slow tick.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete.
- [x] Numbers sourced (3 / 10 s / 256: engineering, against the 1 s client retry and the query limiter).
- [x] Current state cited from code.
- [x] No geometric premise.
- [x] Playtest only a real two-build link.
- [x] P-NET-57 free.
- [x] No new edge outside allowed packages.
- [x] Blast radius; the two shared headers are steps of their own.
- [x] Simulation untouched.
- [x] Criteria cover the scope; open questions empty.
