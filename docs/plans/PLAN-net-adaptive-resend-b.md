# PLAN-net-adaptive-resend-b: the host measures each joiner's round trip and acks at once

Status: done
Pair: high
Backlog source: docs/reports/2026-12-10-netcode-16v16-audit.md (finding #1, plan A step 1) plus the netcode feels-local work; analysis items NEW-c (host RTT invisible to operators) and the two host findings it missed (acks wait for the tick's simulation; host RTT samples one tick low). The developer's standing rule: "Resends must adapt to the RTT (more latency only for lost packets, no flooding)."
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data`. No deviation file touches it.
Depends on: `PLAN-net-adaptive-resend-a.md` merged first (it provides `ReliableStream::addRttSample`, `drainAck`, `rttEstimate`, `RttEstimate` and the host joiner config initial 5, min 3, max 100).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After part a the host's joiner streams time resends from a round-trip estimate, but the host has almost no samples: at an RTT above 50 ms every payload is resent before its ack returns, so Karn's rule throws every ack sample away and the timeout stays at its initial 5 ticks. This part feeds each joiner's stream about 20 clean samples per second from the snapshot acks it already receives, sends owed acks right after `poll()` instead of after the whole tick's simulation, and shows operators each joiner's round trip in the 10-second `[serve]` line. On a clean link every host payload then goes out once, at any ping.

## Scope

- In:
  - `SentSnapshot` records the host tick it was sent at and whether it has been sampled; a `k_snapshot_ack` for a tick the joiner was sent feeds that joiner's stream one sample, once per sent entry.
  - `GameHost::poll()` ends with an ack-only flush per joiner (`ReliableStream::drainAck`).
  - Every host-side sample counts the poll as the coming tick (`m_ticks_since_start + 1`), so a reply that arrives in the very next poll measures 1 tick, not 0.
  - `GameHost::joinerRtts()`: each joiner's estimate.
  - `tickLoadLine` gains the joiners' RTT p50 and p95; the dedicated server passes them.
  - The stress harness prints the host-to-client envelopes per delivered reliable message.
- Out (non-goals and follow-ups):
  - The client side (early schedule, ping samples, drain suppression): part c.
  - Using the host RTT for anything but resends and telemetry (lead margin, lag compensation).
  - Any wire change.
  - The listen host's UI: no RTT display there.

## Current state

- `src/unbound/server/game_host.hpp:1025-1029` private `SentSnapshot { tick_ns, full, viewer }`; a joiner keeps up to `k_max_cached_snapshots` in `Joiner::sent` (a deque).
- `src/unbound/server/game_host.cpp:1848-1852` pushes a `SentSnapshot` after a cadence snapshot's parts go out; snapshots are sent from `tick()` after `++m_ticks_since_start` (`:1958`; the cadence test is at `:2093`).
- `game_host.cpp:1515-1525` `k_snapshot_ack`: `std::ranges::any_of(joiner->sent, ...)` on `tick_ns == acked`; the ack only advances `last_acked_ns`. No RTT is taken.
- `game_host.cpp:1509-1513` `k_ping` is echoed as `k_pong`; the host keeps no RTT.
- `game_host.cpp:1683-1711` `GameHost::poll()` unwraps each datagram on the sender's stream and dispatches it; it sends nothing on the reliable streams. The owed ack leaves only at the end of `tick()` (`:2213-2219`, `drainOutgoing(m_ticks_since_start)`), after the simulation and every joiner's snapshot encode.
- `game_host.cpp:1316-1322` a Hello clears `joiner->sent` and resets `joiner->reliable` (part a makes that reset clear the estimate too).
- Callers of `poll()` then `tick()`: `src/unbound/session/dedicated_server.cpp:181-185`, `src/unbound/session/host_session.cpp:372, :407`, `tests/stress/stress_harness.cpp:345-346`; tests call them directly.
- `src/unbound/session/tick_load.hpp:58-60` / `tick_load.cpp:38-46` `tickLoadLine(report, players)` formats `"tick avg=... players=<n>"` into a 160-char buffer; `dedicated_server.cpp:215-226` prints it as `[serve] <line>` every `k_tick_load_window_ticks` (1000) iterations when players are on or the loop is behind. `src/unbound/session/tick_load_test.cc:85-95` pins the two-argument line.
- `tests/stress/stress_client.cpp:357-375` counts every received datagram by type (`traffic.by_type`) and every inner datagram the reliable stream delivers (`traffic.inner_by_type`); `tests/stress/stress_harness.cpp:171-208` `printTrafficSummary` prints both tables but no ratio.
- STATUS: `docs/status/network.md` line 8 (reliable stream). No issue is closed by this part.

## Design

Modules: `server` (`game_host.hpp/.cpp`), `session` (`tick_load.hpp/.cpp`, `dedicated_server.cpp`), `tests/stress` (`stress_harness.cpp`). No new target, no new dependency edge (`tick_load` takes a `std::span`; `dedicated_server` already depends on `game_host` and uses `k_physics_tick_ns`).

### Host clock for samples

`poll()` runs between two ticks: it reads `m_ticks_since_start == T`, the value the last end-of-tick drain used, and the next `tick()` raises it to `T + 1` before its drain. Every host-side sample and every host clocked call made from `poll()` uses `T + 1` ("the coming tick"):
- `drainAck(T + 1)` at the end of `poll()`; the end-of-tick `drainOutgoing(T + 1)` keeps the clock non-decreasing (part a's precondition).
- The snapshot-ack sample is `(T + 1) - sent_host_tick`, where `sent_host_tick` is the post-increment value at which `tick()` sent the snapshot (the same clock the drain uses).
So a reply that the client sends at once and that reaches the very next poll measures 1 tick: the one-tick-low bias of a plain `m_ticks_since_start` sample is gone.

### Snapshot-ack samples

- `SentSnapshot` gains `std::int64_t sent_host_tick = 0;` and `bool rtt_sampled = false;`; `sendSnapshot` sets `.sent_host_tick = static_cast<std::int64_t>(m_ticks_since_start)` at `:1848-1849`.
- `k_snapshot_ack`: replace the `any_of` by a `find_if` over `joiner->sent`. When the entry exists and `!rtt_sampled`: `joiner->reliable.addRttSample(static_cast<std::int64_t>(m_ticks_since_start) + 1 - entry.sent_host_tick)`, then `rtt_sampled = true`. The `last_acked_ns` rule is unchanged. A repeated or reordered ack of an already-sampled tick feeds nothing; an ack of a tick not in `sent` feeds nothing.
- Why clean: each snapshot is sent once (Karn's rule holds trivially), and the client acks a complete tick right after its receive (`client_session.cpp:989-991`), on the same path and loop as its reliable ack (`:993`), so the sample measures exactly the delay a reliable ack takes. At the 20 Hz cadence that is about 20 samples per second per joiner.

### Ack-only flush after poll

At the end of `GameHost::poll()`, after the receive loop: for every joiner, `if (std::optional<std::vector<std::byte>> ack = joiner.reliable.drainAck(now)) m_link->sendTo(joiner.peer, std::move(*ack));` with `now = m_ticks_since_start + 1`. The ack no longer waits for the tick's simulation and snapshot encodes (under 16v16 load several ms), which tightens the client's ack samples and removes copies the client would send while waiting. It is lossless: the ack value is the same one the end-of-tick drain would send, only earlier, and the end-of-tick drain then owes none (nothing arrives between `poll()` and the drain). Joiners released during `poll()` (stale-uid takeover) are already gone from `m_joiners`.

### Telemetry

- `GameHost::joinerRtts()`: one `JoinerRtt { peer, agent_id, estimate }` per joiner whose stream has an estimate, in `m_joiners` order.
- `tickLoadLine(report, players, joiner_rtt_ms)`: when `joiner_rtt_ms` is non-empty it appends `" rtt p50=<a>ms p95=<b>ms"`, each `%.0f`, nearest-rank percentiles (ascending sort, element `ceil(q * n) - 1`, q = 0.5 and 0.95). Empty: the line is exactly today's. Enlarge the buffer to 200 chars.
- `dedicated_server.cpp:221`: build `std::vector<double>` of `rtt.estimate.srtt_ticks * k_physics_tick_ns / 1e6` from `host.joinerRtts()` and pass it.
- `stress_harness.cpp` `printTrafficSummary`, before the `if (!tally) return;`: `"Reliable host to clients: envelopes=<e> messages=<m> envelopes/message=<e/m %.2f>"` with `e = all.by_type[k_reliable].messages` and `m` the sum of `all.inner_by_type[*].messages` (0.00 when m is 0).

### Numbers

| Value | Source |
|---|---|
| `+ 1` tick on every host sample | the poll-before-tick order (`game_host.cpp:1958`, `:2217`); analysis MISSED item "host RTT samples are one tick low" |
| about 20 samples/s per joiner | snapshot cadence 5 ticks (`m_snapshot_period_ticks`) |
| p50 / p95, nearest rank | developer decision (NEW-c); same rank rule as `tests/stress/traffic_tally.hpp:87` |
| ratio acceptance 1.05 | 1.0 is ideal; the join burst before the first sample (loadouts and the Welcome under the initial 5-tick timeout) adds well under 5 % over 30 s |

### Public API sketch

```cpp
// src/unbound/server/game_host.hpp, namespace scope next to GameHost

/// \brief One joiner's round-trip estimate in host ticks, as its reliable stream holds it.
struct JoinerRtt {
    /// \brief The joiner's transport peer.
    PeerId peer = PeerId::k_none;
    /// \brief Its agent id; nullopt while it has not spawned.
    std::optional<std::uint64_t> agent_id;
    /// \brief srtt and rttvar in host ticks.
    RttEstimate estimate;
};

// GameHost, public

/// \brief Every joiner whose reliable stream holds a round-trip estimate, in join order.
/// \detail Samples come from two sources, each measured to the coming tick (the poll that takes
///   the reply counts as m_ticks_since_start + 1):
///   - a k_snapshot_ack for a tick this joiner was sent: once per sent snapshot, the host ticks
///     from that snapshot's send to the poll that took the ack; a second ack of the same tick, or
///     an ack of a tick never sent to it, feeds nothing;
///   - an ack of reliable payloads that each went out once (ReliableStream's Karn rule).
///   A joiner with no sample yet (just joined, or just reset by its Hello) is absent. Read-only.
[[nodiscard]] std::vector<JoinerRtt> joinerRtts() const;

/// \brief Handle everything queued on the client link (join / spawn / inputs).
/// \detail (existing sentences unchanged) After every datagram is handled, each joiner that is
///   owed a reliable ack gets it at once, as one k_reliable_ack datagram (ReliableStream::drainAck
///   at m_ticks_since_start + 1); no reliable payload goes out from poll(). The end of the next
///   tick() then owes no ack for what this poll() received.
void poll();
```

```cpp
// src/unbound/session/tick_load.hpp

/// \brief "tick avg=<a>ms max=<m>ms over=<o>/<ticks> late=<l> backlog=<b> players=<players>", the
///   times in ms with two decimals, `backlog` the worst backlog in ticks; when `joiner_rtt_ms` is
///   non-empty, followed by " rtt p50=<p>ms p95=<q>ms" with no decimals. Pure.
/// \detail p50 and p95 are nearest-rank percentiles of `joiner_rtt_ms`: sorted ascending, the
///   element at index `ceil(q * n) - 1` for q = 0.5 and 0.95 (n = 1: both the one value; n = 2:
///   p50 the smaller, p95 the larger). Order of `joiner_rtt_ms` does not matter.
/// \pre Every value in `joiner_rtt_ms` is finite and non-negative.
[[nodiscard]] std::string tickLoadLine(TickLoadReport const& report, std::size_t players,
                                       std::span<double const> joiner_rtt_ms = {});
```

### Blast radius

- `src/unbound/server/game_host.hpp` (`//src/unbound/server:game_host`): 61 reverse dependencies. Its edits (a private struct's two fields, one namespace-scope struct, one accessor, one Doxygen paragraph) are step 1, a commit of their own.
- `src/unbound/session/tick_load.hpp` (`//src/unbound/session:tick_load`): 13 reverse dependencies (the server binaries, `dedicated_server`, its own test). The defaulted parameter keeps every existing call compiling.
- Size: 6 files (`game_host.hpp`, `game_host.cpp`, `tick_load.hpp`, `tick_load.cpp`, `dedicated_server.cpp`, `stress_harness.cpp`); modules `server`, `session`, `tests/stress`. About 40-60 coder turns.

### Derived data

None changes, and each must be shown unchanged:
- Kernel identity: no sim file changes; `bazel test //src/unbound/physics:kernel_identity_test` passes with its hashes untouched.
- Wire: `src/unbound/net/messages.{hpp,cpp}` and `unbound/common/game_version.hpp` are not in the diff; `k_snapshot_ack`, `k_reliable_ack` and every snapshot part keep their layouts (the ack-only flush sends the existing `k_reliable_ack`).
- Snapshot format and replays: `SentSnapshot` is host bookkeeping, never encoded; `src/unbound/sync/` and `src/unbound/replay/` are not in the diff. The record feed and replay recording are unaffected.
- `tick_load_test.cc:93`'s expected string stays valid (empty span).

## Acceptance criteria

- `SentSnapshot` holds `sent_host_tick` and `rtt_sampled`; `sendSnapshot` sets the send tick from `m_ticks_since_start`.
- A `k_snapshot_ack` of a sent, unsampled tick calls `addRttSample(m_ticks_since_start + 1 - sent_host_tick)` once; a repeat of the same tick and an ack of an unsent tick do not.
- `GameHost::poll()` ends with `drainAck(m_ticks_since_start + 1)` per joiner and sends what it returns; `poll()` sends no reliable payload.
- Over a `LoopbackLink` with latency D ticks each way and no jitter or loss, a joiner that acks its snapshots and reliable payloads at once has `joinerRtts()` srtt within `[2D, 2D + 2]` after 300 ticks.
- In the same rig, for D in {2, 6, 12}: let E be the first tick at which `joinerRtts()` lists the joiner; every reliable seq whose first envelope reaches the client end after tick E + D (so it was first sent with the estimate in place) reaches it exactly once. Seqs first seen earlier are excluded: copies sent under the initial 5-tick timeout may still be in flight at E.
- A joiner that has acked nothing is absent; it appears after its first sample (a snapshot ack, or a Karn-clean reliable ack, whichever comes first); after a Hello that resets its stream (one sent at least `k_hello_repeat_min_ticks` after the previous Hello answered for that peer) it is absent until the next sample.
- An envelope a joiner sent is acked by the `poll()` that received it (the `k_reliable_ack` is on the link before `tick()` is called).
- `tickLoadLine(report, players)` returns today's string; with values it appends the nearest-rank p50 and p95 as documented.
- The dedicated server's `[serve] tick` line carries `rtt p50=... p95=...` whenever a joiner has an estimate.
- The stress harness prints the `Reliable host to clients` ratio line.
- `bazel test //...` passes; `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `GameHost::joinerRtts` (in `src/unbound/server/game_host_test.cc` or a new `game_host_rtt_test.cc`, using a `LoopbackLink` and a test-side client stream that unwraps, acks snapshots via `encodeSnapshotAck` for each complete tick and drains its stream every tick):
  - equivalence classes: no joiner; a joiner whose client end has acked nothing yet, neither snapshots nor reliable payloads (absent; a reliable payload sent once and acked is also a sample, so "before the first snapshot ack" alone is not an absent class); after acks (present, srtt in `[2D, 2D + 2]`); after a Hello from the same peer sent at least `k_hello_repeat_min_ticks` (25) host ticks after the previous one (absent until the next sample; a quicker repeat Hello is ignored whole and leaves the entry);
  - a duplicate snapshot ack of an already-sampled tick, sent much later, leaves srtt unchanged;
  - an ack of a tick never sent to that joiner leaves it absent / unchanged;
  - `agent_id` nullopt before spawn, the id after.
- Exactly-once (same rig, D in {2, 6, 12}, 600 ticks, lossless, with host traffic that keeps queueing reliable payloads, for example a chat line every 10 ticks through `postLocalChat`): record E, the first tick `joinerRtts()` lists the joiner; decode every `k_reliable` the client end receives (`decodeReliable`) and count envelopes per seq; every seq first seen after tick E + D is seen exactly once, and there are at least 30 such seqs.
- Ack-only flush: the client sends one reliable payload; after `host.poll()` (and the link step the rig needs), the client end receives a `k_reliable_ack` covering it before `host.tick()` runs.
- `tickLoadLine`: empty span gives the exact two-argument string; one value 37.4 gives `" rtt p50=37ms p95=37ms"`; two values; twenty values in shuffled order give the nearest-rank elements; the result does not depend on input order.
- Smoke scenario: the stress harness run of P-NET-51 (manual, not a unit test).
- Do not test: the snapshot cadence, the host's config numbers, exact srtt values beyond the documented band, the `[serve]` line through the dedicated server binary.

## Playtest steps

- P-NET-51 Host resends follow the round trip (stress measurement, needs a and b merged). Run from the repo root, once per ping:
  `bazel run //tests/stress:stress_harness -- --clients 16 --duration 30 --ping 60 --tally`, then `--ping 100`, then `--ping 150` (`--ping` is the added round trip; jitter and loss 0).
  Read the line `Reliable host to clients: envelopes=... messages=... envelopes/message=...`.
  Correct: envelopes/message at most 1.05 at all three pings (the audit measured 2.10 at 60 ms before this work). Then once more with `--ping 100 --loss 5`: every client keeps playing to the end, no `[host] peer ... released: reliable messages unacked for 5 s` line appears, and envelopes/message stays below 1.3.
  Wrong: a ratio above 1.1 at 0 % loss (resends still fire before the ack can return), or growing with ping.
  Over-corrected: at 5 % loss a released peer, or a ratio of 1.00 together with fewer messages than the 0 % run of the same length (lost payloads not recovered).
- P-NET-52 The `[serve]` line shows each joiner's round trip. Start `./play --serve` on one machine and join with `./play --connect <IP>` from a second machine on the LAN and from a third over a slower link (or the same LAN with `sudo tc qdisc add dev <iface> root netem delay 50ms` on the joining machine; remove it afterwards with `sudo tc qdisc del dev <iface> root`). Wait 20 s.
  Correct: the `[serve] tick ...` line ends with `rtt p50=<a>ms p95=<b>ms`; p95 is within about 20 ms of the slower client's in-game ping display, p50 within about 20 ms of the lower one (with two joiners p50 is the smaller).
  Wrong: the fields are missing with joiners on, read 0 ms for the slow client, or stay at the first values while the delay is changed.
  Over-corrected: the line is printed on an empty server (it must not change when it prints).

## Sequencing

1. `game_host.hpp`: `JoinerRtt`, `joinerRtts()` declaration, `SentSnapshot` fields, `poll()` Doxygen. A commit of its own (61 rdeps); `game_host.cpp` gets a stub `joinerRtts()` returning an empty vector in the same commit so the tree builds.
2. `game_host.cpp`: send tick, snapshot-ack sample, ack-only flush, `joinerRtts()`.
3. `tick_load.hpp/.cpp`: the third parameter and percentiles; then `dedicated_server.cpp`.
4. `stress_harness.cpp`: the ratio line.
5. `tools/run_tests.sh` and the merge-gate scripts.

Parallel: after part a merges, this part and part c touch disjoint files (`game_host.*`, `tick_load.*`, `dedicated_server.cpp`, `stress_harness.cpp` here; `joiner_link.*`, `session/BUILD.bazel`, `client_session.cpp`, `stress_client.*` there) and may run in parallel. If both testers add targets to `src/unbound/session/BUILD.bazel`, the second merge resolves that one file.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; derived data listed (none changes).
- [x] Playtest IDs P-NET-51 and P-NET-52 are free (PLAYTEST.md ends at P-NET-50); no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the `game_host.hpp` edit is a step of its own; 6 files, 3 modules.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
