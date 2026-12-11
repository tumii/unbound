# PLAN-server-hardening-a: the host answers repeated spawn requests safely, rate-limits team picks, times out Hello-only joiners, survives a failing send and kicks through the reliable stream

Status: ready
Pair: normal
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md (§3 developer decisions; area "timing" items #16, #17, #18 part b, #19, #21 part a, #22 host part) plus the audit docs/reports/2026-12-10-netcode-16v16-audit.md. The developer's standing rule: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth; the truth is with the server; remotes are NOT rewound and never shown in the past."
Concept sources: none (server robustness; no guidance row covers spawn, team or kick traffic).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part a of three. Part a (this file) is the host, module `server` only. Part b (`PLAN-server-hardening-b.md`) is the joined client: reliable spawn requests with a retry, the token challenge and raw refusals honoured only while unadmitted or re-handshaking (connection lost, or a map-wait re-Hello sent). Part c (`PLAN-server-hardening-c.md`) is the dedicated server's fatal-exception exit and the admin password. Part b needs part a merged first; part c is independent of both.

## Goal

A spawn click must never strand a player, and a repeated spawn request must never heal or teleport a living body. A modified client must not be able to flood team changes. A joiner whose only sign of life is Hellos must be released. One joiner whose send path throws must not take the whole server down. A kick must reach an admitted joiner even when its client (part b) stops trusting raw refusals. All of this is server truth, with no cost to an honest player's feel: an honest pick is applied at once and an honest double team pick is never delayed.

## Scope

- In:
  - Non-reserve spawn requests are rate limited per joiner (`k_spawn_request_min_interval_ns`, 250 ms): newest wins and is applied at a later tick.
  - A non-reserve request equal to the joiner's last recorded request (same loadout, position, direction and hold flag; `reserve_only` ignored), from a joiner whose agent has a live body (in the world, armor > 0), is answered by a Welcome re-send only. No `resetAgent`, no re-placement, no hold restart, whatever hold remains.
  - A different non-reserve request for a live body whose spawn hold has run out (`spawn_hold_remaining_ns == 0`) becomes a reservation: the spawn marker and `last_spawn_request` update, nothing else, no Welcome. A held body, a dead one or a joiner without an id behaves as today.
  - Team requests from a joiner with an agent id spend a per-joiner token bucket (burst 3, one token per second). Without a token the request is held (newest wins) and applied by the per-tick flush when a token is earned. Joiners without an id are exempt. While a team request is held, any spawn request from that joiner is held behind it and applied after it in the same flush.
  - A raw `k_hello` from an admitted joiner no longer resets its liveness counter (`ticks_without_traffic`).
  - The per-joiner send blocks of `tick()` (cadence snapshot and event batches, spawn markers, restate and reliable drain) and `poll()`'s per-joiner ack flush each run under a per-joiner catch. The memo is cleared after a throw in the snapshot encode. The first failure per joiner is logged, all failures are counted (`sendPathExceptions()`), and a joiner is released after `k_send_failure_release_count` (3) failures in a row. Other host sends (broadcasts, Welcomes, team and summary messages) stay unguarded; on the dedicated server part c's loop catch ends the process cleanly if one throws.
  - A kick (`kickAgent`, `kickBan`, a banned `k_player_info`) also puts `k_join_refused(k_kicked)` on the joiner's reliable stream and sends that stream's due datagrams at once, three times, before the release. The raw copies stay.
- Out (non-goals and follow-ups):
  - The client side (reliable spawn requests, retry timer, challenge and raw-refusal gating): part b.
  - The dedicated server's top-level catch and the admin password: part c.
  - Neutralising coasted controls (#18 part a): the developer said a clear no.
  - The leave message (#11): the later wire plan.
  - Authenticating server datagrams (per-session token or MAC on every datagram): not decided; the orchestrator may file it as a backlog-worthy issue.
  - The stress client keeps sending raw spawn requests (the host accepts both forms); no change to `tests/stress/`.
  - No `k_game_version` bump: no message layout changes.

## Current state

Cited on main at 89bfe67 (adaptive-resend a and b merged). The netcode plans written alongside this one (adaptive-resend c, own-shot-feedback, own-reconcile, correction-blending a/b, provisional-hit-marker) land before it and move lines; find code by function name.

- `src/unbound/server/game_host.cpp:1429-1510`, `handleDatagram`'s `k_spawn_request` case:
  - It sanitizes the loadout (`:1432-1439`).
  - A reserve-only request is rate limited by `last_reserve_ns`/`deferred_reserve` and `k_reserve_request_min_interval_ns` (`:1440-1450`). Any request that gets past that point clears `deferred_reserve`.
  - `placeSpawnRequest` (`:1374-1401`) records `joiner.last_spawn_request = request` unconditionally (`:1378`) and updates the spawn marker.
  - A non-reserve request then runs `spawnRefusalFor`. It either mints an id (`addAgent`, first spawn) or calls `m_server.resetAgent(*joiner->agent_id, ...)` for ANY joiner with an id (`:1500-1503`), which gives a living body full vitals at a new spot. Every non-reserve branch sends an unreliable full-world `encodeWelcome` (`:1456`, `:1470`, `:1505-1506`).
  - A first spawn may find a stale uid twin, which is released after the switch (`:1700-1701`).
- `game_host.hpp:120` `k_reserve_request_min_interval_ns` (100 ms); its doc says a non-reserve request discards a held reserve one. `game_host.hpp:337` is the class-contract bullet for that limit.
- `game_host.cpp:2187-2200`: the per-tick flush of `deferred_reserve`, after the cadence block.
- `game_host.cpp:1566-1612`: `k_team_request` is applied at once, with no limit. For a joiner with an id, `assignTeam` broadcasts a team change to everyone.
- `game_host.cpp:1704-1741` `poll()`:
  - Any datagram from a known peer sets `joiner->ticks_without_traffic = 0` (`:1712`), the Hello included.
  - `onHello` (`:1309-1372`) answers a known joiner's Hello at most every `k_hello_repeat_min_ticks` (25) host ticks and resets its reliable stream.
  - The liveness loop in `tick()` (`:1972-1996`) releases a joiner after `k_client_timeout_ticks` (500) of silence (`game_host.hpp:52-60`).
  - So a peer that sends only Hellos (one per second, the client's outage cadence, `client_session.cpp:1045-1052`) is never released, and its body coasts on its last controls.
- `game_host.cpp:2167-2184`, cadence block:
  - One `RecordDeltaMemo memo` is shared by every joiner's `sendSnapshotTo(joiner, memo)`. Event batches are encoded once per backlog start into `event_batches` via `try_emplace`, then filled.
  - `:2215-2225` sends each joiner its own spawn markers. `:2256-2263` runs `restateLostState` and `reliable.drainOutgoing(m_ticks_since_start)` per joiner.
  - Only `std::length_error` inside `sendSnapshotTo`'s encode is caught (`:1849`). Any other exception unwinds `GameHost::tick`.
- `game_host.cpp:1733-1740`, the end of `poll()` (adaptive-resend b): every joiner's owed ack goes out through `m_link->sendTo(joiner.peer, *ack)` outside any try, so a throwing send unwinds `poll()` as well. The per-datagram `handleDatagram` call above it is already guarded (`:1723-1730`).
- `game_host.cpp:760-766` `sendKickRefusal` sends three raw `k_join_refused(k_kicked)`. Its callers: `kickAgent` (`:768-777`), `kickBan` (`:779-790`) and the banned `k_player_info` (`:1555-1556`, released after the switch). Every one releases the joiner right after.
- `game_host.cpp:891-903`: the host stream config `hostJoinerStreamConfig()`, with `k_host_stream_max_rto_ticks = 100` (file-local, anonymous namespace). `ReliableStream::drainOutgoing` (`src/unbound/net/reliable_stream.hpp:141-175`) resends a payload when `now - last send >= min(rtoTicks() << shift, max_rto_ticks)`, at most `max_resends_per_drain` (default 16) timeout resends per call, oldest first. First sends are uncapped.
- `game_host.cpp:857-879` `resetTeamsForNewMode` and `:946-966` `changeMap` clear `last_spawn_request` and `deferred_reserve` per joiner.
- `Joiner` (`game_host.hpp:1063-1150`): `last_spawn_request` (`:1087`), `ticks_without_traffic` (`:1102`), `last_reserve_ns`/`deferred_reserve` (`:1125-1126`).
- `docs/status/network.md` line 13 (reserve-only limit) and line 25 (a re-pick during the countdown re-places and restarts it) describe the current behaviour.
- `ISSUE 26-08-04-11` links the `k_spawn_request` case. This plan neither closes nor moves it; keep the link on the case.

## Design

Module `server` only. The new leaf header `src/unbound/server/token_bucket.hpp` (header-only `cc_library :token_bucket`, std only) is a dependency of `:game_host`. No new cross-module edge.

### Spawn requests (handler and flush)

`Joiner::deferred_reserve` is renamed `deferred_spawn`: one held spawn request of either kind, newest wins. It gains `std::optional<std::int64_t> last_spawn_ns`, the host time of the last admitted non-reserve request.

The `k_spawn_request` case becomes:
1. Sanitize the loadout (unchanged).
2. If `deferred_team` is set: `deferred_spawn = request`; stop.
3. Admission by kind. Reserve-only uses `last_reserve_ns` and `k_reserve_request_min_interval_ns`; non-reserve uses `last_spawn_ns` and `k_spawn_request_min_interval_ns`. Inside the interval: `deferred_spawn = request`; stop. Otherwise stamp the kind's time with the host time (`m_ticks_since_start * k_physics_tick_ns`), clear `deferred_spawn` and go on.
4. `applySpawnRequest(joiner, request)` (private, new). It returns the stale uid twin to release, or nullopt.

`applySpawnRequest` is the case's current body after admission, with a front for non-reserve requests. `body` is the agent with `joiner.agent_id` in `m_server.state().agents`. `live` means the body exists and `body.live.vitals.armor > 0`. `held` means `body.live.vitals.spawn_hold_remaining_ns > 0`.
- `!reserve_only && live && sameSpawnPick(*joiner.last_spawn_request, request)`: re-send `encodeWelcome(*joiner.agent_id, m_server.state(), m_map_generation)` and return. `sameSpawnPick` is a file-local free function: equal `loadout.suit`, `loadout.weapons`, `x_mm`, `y_mm`, `dir_x_milli`, `dir_y_milli` and `hold_until_release`, ignoring `reserve_only`; false when there is no last request. Nothing else changes: no marker, no `last_spawn_request` write, no hold restart.
- `!reserve_only && live && !held` (different pick): set `request.reserve_only = true` and call `placeSpawnRequest(joiner, request)` alone. That updates the marker and `last_spawn_request`. No refusal check, no `resetAgent`, no Welcome. The 250 ms admission above is stricter than the reserve limit, so no second limit applies.
- Otherwise: today's body unchanged (placeSpawnRequest, pick-team-first line, refusal, `addAgent` or `resetAgent`, Welcome).

The `deferred_reserve` flush at `:2187-2200` becomes `flushDeferredRequests()` (private, new), called at the same place. For each joiner:
1. If `deferred_team` is set and `team_bucket.take(host_now_ns)` succeeds: `applyTeamRequest(joiner, *deferred_team)`, then clear it.
2. If `deferred_spawn` is set, `deferred_team` is not, and its kind's interval has passed since its kind's stamp (or there is no stamp): stamp the kind, clear `deferred_spawn` and call `applySpawnRequest`.
Stale twins found here are collected and released with `releaseJoinerByPeer` after the loop. Their `k_player_left` rides the next tick, as for poll-time twins.

`resetTeamsForNewMode` and `changeMap` clear `deferred_spawn` and `deferred_team` where they clear `deferred_reserve` today. `last_spawn_ns`, `last_reserve_ns` and the bucket stay with the slot.

Honest-client consequences, which the class contract must state:
- A loadout or spot re-pick during the countdown that differs from the last pick re-places the body and restarts the hold, as today.
- Re-sending the same pick during the countdown only re-sends the Welcome; the countdown goes on.
- A different re-pick that reaches the host after the host's hold has run out is kept as a reservation. An honest client sends a non-reserve request only while it sees a hold, and the host's hold outlasts the client's by the input lead, so only a late retransmit can land there.
- A retry for a Welcome that was lost after the hold ended is identical, so it gets the Welcome.

### Team requests

Move the `k_team_request` case body into `applyTeamRequest(Joiner&, TeamRequestData const&)` (private, new) without changing it. The case becomes:
- A joiner without an id: `applyTeamRequest` at once (exempt; it broadcasts nothing).
- A joiner with an id:
  - `deferred_team` set: replace it (newest wins).
  - Else `team_bucket.take(now_ns)` succeeds: `applyTeamRequest`.
  - Else: `deferred_team = request`.

`Joiner` gains `TokenBucket team_bucket{k_team_request_burst, k_team_request_refill_ns}` and `std::optional<TeamRequestData> deferred_team`.

### Hello-only liveness

In `poll()`, set `ticks_without_traffic = 0` only when the raw datagram does not start with the `k_hello` type byte: `raw.bytes.empty() || raw.bytes.front() != std::byte{static_cast<std::uint8_t>(MessageType::k_hello)}`. The test runs before `unwrap`. Everything else about the Hello (answer, stream reset) is unchanged. A joiner that sends nothing but Hellos is released `k_client_timeout_ticks` after its last other datagram, with its `k_player_left`. Its next Hello admits a fresh slot, and the client reconnects into the picker.

### Per-joiner send guard

`Joiner` gains `int send_failures = 0` and `bool send_failure_logged = false`. `GameHost` gains `std::uint64_t m_send_path_exceptions`.

Four per-joiner blocks each run in `try { ... } catch (std::exception const& e) { ... }`:
1. `tick()`'s cadence block's per-joiner body: `sendSnapshotTo` and its event batches. Its catch also calls `memo.clear()`, so later joiners never reuse a partial entry. Batch sets are encoded into a local vector first and inserted into `event_batches` only when the encode has returned, so a throw leaves no empty entry behind.
2. `tick()`'s per-joiner spawn-marker `sendTo`.
3. `tick()`'s `restateLostState` plus the drain loop.
4. `poll()`'s per-joiner ack flush (`drainAck` and its `sendTo`). Without it a peer whose send throws would unwind `poll()` every time it is owed an ack, which on the dedicated server ends the process (part c) before the release below can run.

Every catch:
- counts `++m_send_path_exceptions`;
- prints `[host] peer <peer> send failed: <what>` once per joiner (`send_failure_logged`);
- raises `send_failures` by one.

A cadence block that completes resets `send_failures` to 0. A failure in `poll()` counts like any other and waits for the next `tick()`'s release check. After the drain loop, every joiner with `send_failures >= k_send_failure_release_count` prints `[host] peer <peer> released: sending to it failed <n> times in a row` and is released with `releaseJoinerByPeer`. Its `k_player_left` rides the next tick's batch.

### Kick through the reliable stream

`sendKickRefusal(PeerId)` keeps its three raw `k_join_refused(k_kicked)` sends; they are for a client not yet admitted or re-handshaking (connection lost, or a map-wait re-Hello sent; part b), whose reliable stream is not delivering. When the peer has a `Joiner`:
- `joiner->reliable.send(refusal)` (a refused send is left alone);
- `drainOutgoing(static_cast<std::int64_t>(m_ticks_since_start) + k_host_stream_max_rto_ticks)`;
- every returned datagram is sent `k_kick_refusal_repeats` (3) times.

The clock `k_host_stream_max_rto_ticks` ahead makes every unacked payload due for a timeout resend: the oldest 16, per the cap, plus the refusal's first send. The client can then deliver the refusal in order. The clock jump is never seen again because every caller releases the joiner right after. State that precondition on the private declaration. Hoist `k_kick_refusal_repeats` out of the function body into the anonymous namespace.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_spawn_request_min_interval_ns` | 250 ms | analysis #16 step 4 (verifier-approved); caps full-world Welcomes at 4/s per joiner, above part b's 100 ms minimum retry | `game_host.hpp` beside `k_reserve_request_min_interval_ns` |
| `k_team_request_burst` | 3 | developer decision | `game_host.hpp` |
| `k_team_request_refill_ns` | 1 s | developer decision | `game_host.hpp` |
| `k_send_failure_release_count` | 3 | developer decision | `game_host.hpp` |
| kick flush clock | `m_ticks_since_start + k_host_stream_max_rto_ticks` (100) | every timeout is at most `max_rto_ticks` (`reliable_stream.hpp:159`) | `game_host.cpp` |
| `k_kick_refusal_repeats` | 3 | existing | `game_host.cpp` anonymous namespace |

### Public API sketch

`src/unbound/server/token_bucket.hpp` (new):

```cpp
/// \brief A token bucket over caller-supplied time: at most `capacity` takes at once, then one
///   more per `refill_ns`.
/// \detail Starts full. A token is earned for every whole `refill_ns` that passes while the bucket
///   holds fewer than `capacity`, counted from the take that first left it below capacity;
///   time spent full earns nothing, and earned tokens never exceed `capacity`. Example with
///   capacity 3 and refill 1 s: three takes at t = 0 succeed, a fourth at 0 or 0.999 s fails,
///   one at 1 s succeeds, another at 1 s fails, one at 2 s succeeds; after 10 s idle three
///   takes succeed again and the fourth fails.
class TokenBucket {
   public:
    /// \pre `capacity >= 1` and `refill_ns >= 1`; otherwise behaviour is unspecified.
    constexpr TokenBucket(int capacity, std::int64_t refill_ns);

    /// \brief Takes one token at `now_ns` when one is available; returns whether it did.
    /// \pre `now_ns` is at least the value of every earlier call. An earlier value earns
    ///   nothing (it is treated as no time passed) and is otherwise judged like any call.
    [[nodiscard]] constexpr bool take(std::int64_t now_ns);
};
```

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief A joiner's non-reserve-only spawn request closer than this (host time) to its last
///   admitted non-reserve one is held back; the newest held spawn request of either kind replaces
///   any earlier one and is applied at the first tick() once the interval has passed.
/// \detail Caps how often one client can make the host send its full-world Welcome. An honest
///   pick is a human action far rarer than this; a client's retry after a lost Welcome is
///   answered no sooner than this after the request it repeats.
inline constexpr std::int64_t k_spawn_request_min_interval_ns = 250'000'000;

/// \brief Team changes a joiner with an agent id may request at once before further requests
///   wait (see GameHost, "Team request limit").
inline constexpr int k_team_request_burst = 3;

/// \brief Host time that earns a joiner with an agent id one more team request, up to
///   k_team_request_burst.
inline constexpr std::int64_t k_team_request_refill_ns = 1'000'000'000;

/// \brief Failures in a row of a joiner's send path after which it is released (see GameHost,
///   "Send failures").
inline constexpr int k_send_failure_release_count = 3;
```

Update `k_reserve_request_min_interval_ns`'s doc to: "A joiner's reserve-only spawn request closer than this (host time) to its last admitted reserve-only one is held back, as k_spawn_request_min_interval_ns describes; a request of either kind admitted at once discards a held one." Update `k_client_timeout_ticks`'s `\brief`: "a joiner that has sent nothing but raw Hellos for this many ticks ...".

New class-contract bullets (replace the "Reserve-only spawn requests are rate limited" bullet at `:337`):

```cpp
///   - Spawn request limit: per joiner, a reserve-only request is admitted at most once per
///     k_reserve_request_min_interval_ns and any other at most once per
///     k_spawn_request_min_interval_ns (host time, each from its own kind's last admitted one).
///     One not admitted is held; a newer one of either kind replaces it; a request of either kind
///     admitted at once discards it. tick() applies the held one at the first tick its kind's
///     interval has passed, exactly as if it had just arrived.
///   - Repeated and live-body spawn requests: a non-reserve_only request equal to the joiner's
///     last recorded request (loadout, x_mm, y_mm, dir_x_milli, dir_y_milli,
///     hold_until_release; reserve_only ignored) while the joiner's agent has a body with armor
///     above 0 is answered by one k_welcome for its id and nothing else: the body, its hold, the
///     spawn marker and the recorded request stay as they are. Any other non-reserve_only request
///     while that body's spawn_hold_remaining_ns is 0 is applied as a reserve_only one (marker
///     and recorded request updated, the body untouched, no Welcome). A request for a body in its
///     hold that differs from the recorded one re-places it and restarts the hold, as do
///     requests from a joiner whose agent has no body or that has no id.
///   - Team request limit: a joiner with an agent id spends one token of its own TokenBucket
///     (k_team_request_burst, k_team_request_refill_ns, host time) per k_team_request applied.
///     Without a token, or while one is already held, the request is held, a newer one replacing
///     it, and tick() applies it when a token is earned. A joiner without an id is not limited.
///     While a team request is held, every spawn request of that joiner is held behind it and
///     applied (subject to the spawn request limit) in the same tick() that applies the team
///     request, after it. A map or mode change drops held team and spawn requests.
///   - Hello-only liveness: a datagram whose first byte is k_hello's type does not count as
///     traffic for the liveness timeout (k_client_timeout_ticks), so a joiner that only Hellos
///     is released like a silent one.
///   - Send failures: each joiner's snapshot and game-event send on the cadence, its spawn-marker
///     send and its reliable drain in tick(), and its ack flush at the end of poll(), run under a
///     catch of std::exception; neither poll() nor tick() lets such an exception out. Every caught exception
///     counts in sendPathExceptions(); a joiner's first one prints "[host] peer <peer> send
///     failed: <what>". Each one raises the joiner's failure count by one; a cadence send that
///     completes resets it to 0. At the end of a tick() every joiner whose count reached
///     k_send_failure_release_count is released as if timed out (its k_player_left on the next
///     tick()) with "[host] peer <peer> released: sending to it failed <n> times in a row".
///     The other joiners are served as usual in the same tick.
///   - Kick delivery: kickAgent, kickBan and a banned k_player_info send the joiner
///     k_join_refused(k_kicked) three times as a plain datagram and also queue it on the joiner's
///     reliable stream, whose outgoing datagrams (the refusal's first send, resends of up to the
///     16 oldest unacked payloads and the owed ack) go out three times each, before the release.
```

```cpp
    /// \brief Exceptions caught on the per-joiner send path since construction (see
    ///   "Send failures"); released joiners' included.
    [[nodiscard]] std::uint64_t sendPathExceptions() const { return m_send_path_exceptions; }
```

Private declarations (Doxygen required; not tested directly): `applySpawnRequest`, `applyTeamRequest`, `flushDeferredRequests`, and `sendKickRefusal`'s new `\pre` ("the caller releases this peer's joiner before the next poll() or tick(); its reliable stream's clock is advanced past every timeout").

### Blast radius

- `src/unbound/server/game_host.hpp` (`//src/unbound/server:game_host`): 61 rdeps. Edits are constants, Doxygen, private `Joiner` fields and private declarations, plus one getter. One commit of its own (step 2).
- `src/unbound/server/token_bucket.hpp` (new `//src/unbound/server:token_bucket`): 0 rdeps today, 1 (`:game_host`) after.
- No whole-tree header is touched.
- Size: about 7 files (`token_bucket.hpp`, `game_host.hpp`, `game_host.cpp`, `server/BUILD.bazel`, plus `token_bucket_test.cc`, a new `game_host_hardening_test.cc` and existing host tests adjusted). One module. About 60-90 coder turns.
- Existing tests that will need care (never weaken an assertion; name each in the hand-off):
  - a test that respawns a living, unheld body by a plain spawn request must kill it first (`killAgent`/`k_suicide_request`) or send while it is held;
  - a test that sends two non-reserve requests closer than 250 ms and reads the second's effect at once must advance the host `k_spawn_request_min_interval_ns / k_physics_tick_ns` ticks between them;
  - a test that sends more than three team requests for a joiner with an id inside one second must advance the host accordingly.

### Derived data

None. `GameServer`, `stepWorld` and every message layout are untouched. The kernel identity hash, the snapshot format and version, `k_game_version`, replay files and golden tests do not change.

## Acceptance criteria

- A `k_spawn_request` delivered inside a reliable envelope is handled exactly like a raw one.
- For a joiner whose agent has a body with armor > 0, a non-reserve request equal to its recorded one (fields listed above) changes neither the body's position, armor nor `spawn_hold_remaining_ns` trajectory, nor the spawn marker. It sends exactly one `k_welcome` naming the agent's id, held or not, respawn delay 0 included.
- For such a body with hold 0, a different non-reserve request leaves the body's position and armor unchanged and sends no `k_welcome`. The joiner's spawn marker moves to the new pick.
- For a body in hold, a different non-reserve request re-places it, restarts its hold and sends a `k_welcome`.
- A joiner with no body (dead, or never spawned) is spawned by a non-reserve request, including one equal to its last.
- Ten non-reserve requests from one joiner inside one `poll()` apply one at once and the newest one at the first tick at least `k_spawn_request_min_interval_ns` later. Nothing else from that burst applies.
- A joiner with an id applies its first `k_team_request_burst` team requests of a burst at once. The newest of the rest applies at the first tick at which a token is earned (`k_team_request_refill_ns` after the bucket first dropped below capacity), and none of the others ever apply.
- A joiner without an id is never held back on team requests.
- With a team request held, a following spawn request does not apply before it. The body is built on the held request's team in the same tick the team change applies.
- A map change and a mode change each drop a held team request and a held spawn request.
- A joiner that sends only raw `k_hello` datagrams (at least `k_hello_repeat_min_ticks` apart) after its last other datagram is released after `k_client_timeout_ticks`, with a `k_player_left` for its agent. A joiner whose Hello is followed by any other datagram within that window is not released.
- With a Channel whose `sendTo` throws for one peer, neither `GameHost::poll()` (that peer owed an ack included) nor `GameHost::tick()` throws. Every other joiner still gets its snapshot every cadence tick. `sendPathExceptions()` rises. The failing joiner is released by the end of its third failing guarded block, with `k_player_left` on the next tick.
- With a Channel whose `sendTo` throws for one peer exactly once, that joiner is not released and gets snapshots again from the next cadence tick.
- The per-joiner catch clears the shared `RecordDeltaMemo` (reviewer reads the code).
- `kickAgent`, `kickBan` and a banned `k_player_info` deliver `k_join_refused(k_kicked)` both as a raw datagram and through the joiner's reliable stream. A client-side `ReliableStream` fed every datagram the host sent that peer delivers it.
- The class-contract Doxygen in `game_host.hpp` carries the bullets above; `k_client_timeout_ticks` and `k_reserve_request_min_interval_ns` docs match the new behaviour.

## Test contract

`TokenBucket` (`token_bucket_test.cc`):
- Full start: `capacity` takes at one time succeed, the next fails.
- Refill: after the bucket first drops below capacity at t, a take before `t + refill_ns` fails once empty; at exactly `t + refill_ns` it succeeds; one token per further whole `refill_ns`.
- Cap: a long idle restores at most `capacity` tokens.
- Capacity 1: alternating success and failure at a cadence of `refill_ns`.
- An earlier `now_ns` than the last call earns nothing (precondition violation: documented outcome).

`GameHost` (new `src/unbound/server/game_host_hardening_test.cc`, LoopbackLink peers as the other host tests use). Use the named constants, never their values:
- Spawn request forms: raw vs reliable-wrapped (the peer's own `ReliableStream`), same outcome.
- Repeated identical request:
  - (a) body in hold: Welcome count +1, hold keeps counting down, position equal;
  - (b) `setRespawnDelay(0)`, live body damaged first the way existing host tests damage an agent (for example another joiner's round): armor stays reduced, position equal, Welcome +1 (where damaging is impractical, assert position and hold unchanged);
  - (c) dead body: spawns.
- Different request: (a) held → re-placed, hold restarted; (b) live unheld → body untouched, no Welcome, marker moved (`spawnMarkers()`).
- Rate limit: burst of 10 non-reserve requests; count applied effects and Welcomes; the newest applies at the documented tick. A reserve-only burst still behaves as before (existing tests cover it; keep them green).
- Team bucket:
  - a burst of 10 alternating team requests from a joiner with an id: 3 at once, newest applied once a token is earned, final team = newest;
  - an id-less joiner is unlimited (observe through the team its first spawn lands on);
  - held team request followed by a spawn request: body appears on the new team, never on the old one;
  - map change drops both held requests.
- Hello-only: a spawned joiner sends one Hello per second for `k_client_timeout_ticks` + 100 ticks and is released with `k_player_left`; a joiner whose Hello is followed by `k_inputs` within the window stays.
- Send guard: a test Channel decorator over LoopbackLink whose `sendTo` throws `std::runtime_error` for one chosen peer (always, or exactly once):
  - always: the failing peer keeps sending reliable payloads (so it is owed acks) and the test calls `poll()` and `tick()` every tick, neither throwing; the other joiner's cadence snapshots keep arriving, `sendPathExceptions() > 0`, the failing joiner is gone (`joinerCount`, `clientIds`) within three cadence periods;
  - once: it stays and resumes.
- Kick: `kickAgent` on an admitted, spawned joiner; the test feeds every datagram the host sent that peer into a client `ReliableStream::unwrap`; the delivered payloads include `k_join_refused` with `k_kicked`. Raw copies are also present. Same for `kickBan`.
- Smoke (`game_host_hardening_test.cc`, plain test): a joiner spawns over a LoopbackLink that drops the first `k_welcome` naming a real id. The test client re-sends the identical request through its reliable stream after 300 ms of host ticks and receives a `k_welcome` for the same id, with the body's hold not restarted.

Do not test: the values 250 ms, 3, 1 s, 3 failures (use the constants); the log text beyond the documented prefix; the internals of `applySpawnRequest`/`flushDeferredRequests`; how many resends the kick flush carries.

## Playtest steps

None of its own. Part b's P-NET-90 covers the spawn and kick path over a lossy real link once both parts are in. P-NET-15 (kick) still applies unchanged and is not superseded.

## Sequencing

1. `server/token_bucket.hpp` and its `cc_library` and test target in `server/BUILD.bazel`; `:game_host` gains the dep.
2. `game_host.hpp` alone: constants, docs, `Joiner` fields (rename `deferred_reserve` to `deferred_spawn`, add `last_spawn_ns`, `team_bucket`, `deferred_team`, `send_failures`, `send_failure_logged`), private declarations, `sendPathExceptions()`, `m_send_path_exceptions`. Rename the uses in `game_host.cpp` in the same commit so it builds.
3. `game_host.cpp`: spawn admission, `applySpawnRequest` with the live/identical front, `flushDeferredRequests` (spawn half).
4. `applyTeamRequest`, the team bucket and the team half of the flush; map/mode resets.
5. Hello-only liveness in `poll()`.
6. Kick through the reliable stream.
7. Per-joiner send guard (the three `tick()` blocks and `poll()`'s ack flush) and release.
8. Adjust existing host tests that relied on the old behaviour (see Blast radius).

Runs after the netcode plans already queued, which edit `game_host.cpp`. Part c can run in parallel (disjoint files). Part b must wait for this part's merge.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (no geometry); derived data listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
