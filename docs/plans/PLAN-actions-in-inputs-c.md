# PLAN-actions-in-inputs-c: game events leave every tick, and snapshots report how early this client's inputs arrive

Status: ready
Pair: normal (host send-path change in one function, one class added to an existing leaf, one header field, a harness option; every decision written down)
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §3 S5 ("Fire and blast events every tick (after `wire-bump`)") and S6 ("the slack field rides in `wire-bump`"); §4 S5 (A) and S6. docs/reports/2026-12-10-netcode-16v16-audit.md §5 ("A full reliable outbox cannot fill at honest 16v16 rates") and §6 (P110 follow-up: the outbox overflow policy), which the per-tick events must re-measure.
Concept sources: guidance/unbound - netcode.csv row `(user),local filter gets updated continuously with local input and as often as possible by server data`. No deviation or under-playtest file touches it.
Depends on: `PLAN-timing-visibility-a` (`server/input_timing`: `inputArrivalSlackTicks`, the per-joiner log sample computed in the private `GameHost::noteInputSlack`); `PLAN-wire-transport-a`, `-b`, `-c`, `-d` (reliable bundles, the two `onHello` branches, the part header's flags byte and its extension rule; `-d` by file order in `net/messages.*` and `server/game_host.*`); `PLAN-wire-snapshot-b` (flags bit 1 of the part header); `PLAN-actions-in-inputs-a.md` (`InputsMessage::map_generation`, the generation filter in the guard of the `noteInputSlack` call). Series order: timing-visibility-a, timing-visibility-b, wire-snapshot-a, wire-transport-a, -b, -c, -d, wire-snapshot-b, actions-in-inputs-a, -b, this part, `PLAN-wire-renumber.md`, `PLAN-lead-shedding.md` (which consumes this part's field); this part has no code dependency on part b and lands after it by that order.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Two small host changes the feels-local work asked to ride the wire series. First, the host holds every fire, attach, explosion and despawn event until the next 50 ms snapshot cadence, so a remote disc or blast reaches a joined client 25 ms later than it could on average (up to 50 ms); sending each tick's events on the tick they happen cuts that from every remote round and blast, with no presentation lag (S5 A). Reliable bundles make that cheap: the tick's events share the datagram the tick's hit confirms already use. Second, the client's input lead never comes back down after a ping spike, because nothing tells it how early its inputs actually arrive; the snapshot now reports, per joiner, the smallest margin by which its newest controls beat their tick over the last second (S6's slack field, `uplink_slack_ticks`), which `PLAN-lead-shedding` uses to run the client 1 % slow while it may. Because the per-tick events raise each joiner's reliable message rate, this part re-measures the outbox headroom of a stalled joiner and lets game events give way first when it runs low.

## Scope

- In:
  - `GameHost::tick()`: each tick's game events go to every joiner's reliable stream in that tick, encoded once per tick; `m_cadence_events` and `Joiner::events_from` go.
  - Outbox policy: a joiner whose outbox room is at or below `k_event_outbox_reserve` gets no event batch that tick (counted in `GameHost::gameEventBatchesShed`); everything else keeps today's rule.
  - `server/input_timing` (timing-visibility-a's leaf): `UplinkSlackWindow` and its two constants.
  - `SnapshotPartHeader::uplink_slack_ticks` (flags bit 2 and a zigzag varint in wire-transport-c's header), `ReceivedSnapshot::uplink_slack_ticks`, both checked for agreement across a tick's parts.
  - `GameHost`: a per-joiner `UplinkSlackWindow` fed by the one slack sample per `k_inputs` (the same sample and filter as timing-visibility-a's log), reset in both `onHello` branches and in `changeMap`; every snapshot part carries its minimum.
  - Stress harness: `--stall-uplink <ms>` (client 0's uplink silent from second 10 for that long) and a summary line with the host's refused sends and shed event batches.
- Out (non-goals and follow-ups):
  - Shedding the lead, any client use of the field: `PLAN-lead-shedding`.
  - The game-version row: no playtest build is handed out until the wire series has merged; the orchestrator cuts one row after `PLAN-wire-renumber.md` (`docs/ORCHESTRATION.md` "Game version cut").
  - Releasing or re-Welcoming a joiner whose outbox overflows (audit §6 P110 follow-up, interacts with issue `26-11-04-15`): not needed once events give way first (Design "Outbox headroom").
  - An unordered lane for events or hit cues (S8, postponed until measured).
  - Shrinking the kill-cam's round-end slack (`k_killcam_round_end_slack_ns`, issue `26-10-11-05`), which exists because events arrived up to one cadence after the kill: the issue's premise changes with this part; the orchestrator updates it at merge.
  - Interest management, event relevance filters.

## Current state

- Events today (`src/unbound/server/game_host.cpp`): `tick_events = toNetEvents(m_server.events())` (`:2187`); appended to `m_cadence_events` when any joiner is connected (`:2262-2269`); on a cadence tick (`m_ticks_since_start % m_snapshot_period_ticks == 0`, `:2270-2271`) each joiner's suffix from `events_from` is encoded once per distinct start with `encodeGameEventBatches(..., m_map_generation, k_live_game_events_max_bytes)`, sent on its reliable stream under a per-joiner try, and only when that did not throw is the snapshot sent (`:2303-2338`); then `m_cadence_events.clear()` (`:2339`). With no joiner the backlog is dropped (`:2274-2277`). `onHello` sets `events_from = m_cadence_events.size()` (`:1382`); `changeMap` clears the backlog (`:999`) and every `events_from` (`:1018-1020`). Every tick ends with each joiner's `reliable.drainOutgoing` (`:2400-2412`). Members: `Joiner::events_from` (`src/unbound/server/game_host.hpp:1175-1178`), `m_cadence_events` (`:1447-1448`); the class Doxygen's "Game events" bullet (`:285-290`).
- Per-tick reliable sends already exist: match events, at most one hit confirm and one damage-taken message per joiner per tick (`game_host.cpp:2225-2253`), verdicts (`routeActionVerdicts`, `:2025-2042`; only late or refused actions get one, `unbound/state/controls.hpp:216-221`).
- Outbox: `ReliableStreamConfig::max_outbox` 1024 (`src/unbound/net/reliable_stream.hpp:73`); a send past it is refused and counted (`refusedSends`, `:233`; `GameHost::reliableSendsRefused`, `game_host.hpp:982-985`); the host restates owed lasting state once `k_reliable_restate_room` (16, `game_host.hpp:66`) slots are free; a joiner whose oldest unacked payload is older than `k_client_timeout_ticks` (500) is released (`docs/status/network.md` line 8). A refused event batch is lost for that joiner. Audit §5 claims a full outbox cannot fill at honest 16v16 rates; that was measured with events on the 20 Hz cadence.
- After wire-transport-c (`PLAN-wire-transport-c.md`, Design): the part header is `u8 type | u8 flags | varints ...`; flags bit k ≥ 1 marks optional field k, the optional fields follow `map_generation` in bit order, a set bit no plan has taken is rejected on decode; `k_snapshot_part_header_max_bytes` bounds it and `snapshotPartHeaderBytes(header)` is the exact size the host cuts parts by. Wire-snapshot-b takes bit 1 (`rounds_base_tick_ns`). `ReceivedSnapshot` (`src/unbound/net/snapshot_baselines.hpp:20-30`) carries `actions_received`; `decodeParts` requires all parts to agree on it (`snapshot_baselines.cpp:35`, copied at `:67`), and so does `SnapshotIntake::add` (`snapshot_intake.hpp:48`, `snapshot_intake.cpp:19-24`).
- Input arrival: the host reads `k_inputs` in `poll()`, which runs once before each `tick()` in both host loops (`src/unbound/session/dedicated_server.cpp:186-195`, `host_session.cpp:376-411`). After timing-visibility-a and part a, the `k_inputs` case adds one `inputArrivalSlackTicks(<largest controls.tick>, m_server.state().tick)` sample to `Joiner::input_timing.slack` per datagram from a joiner with an agent id, with at least one control and of the host's map generation: the private `GameHost::noteInputSlack(Joiner&, TickPoint newest_tag)` computes it, the only place a slack sample is computed, and its one call in the `k_inputs` case is guarded by that filter (`PLAN-timing-visibility-a.md` Design "Collecting per joiner" and "The sample filter"; `PLAN-actions-in-inputs-a.md` Design "Map generation fence"). That definition is clamped to ±1024 and is the only one (`server/input_timing.hpp`).
- After wire-transport-b, `onHello` for a known peer has two branches (same nonce: the stream is kept, the snapshot baselines are reset beside `last_acked_ns.reset()`; another nonce: everything is reset); part a's `Joiner::action_seq_taken` is reset in neither.
- Stress harness (`tests/stress/stress_harness.cpp`): options `:59-77`, the in-process host loop `:353-392`, the summary `:400-432`; every client datagram passes `StressClient::sendUp` (`tests/stress/stress_client.cpp:224-232`); clients start in `run()` (`:122-128`), `StressClientConfig::client_index` (`stress_client.hpp:61`).
- STATUS: `docs/status/network.md` line 8 ("game events go out on the snapshot cadence ...").

## Design

Modules: `server` (`input_timing.hpp/.cpp`, `game_host.hpp/.cpp`), `net` (`messages.hpp/.cpp`, `snapshot_baselines.hpp/.cpp`, `snapshot_intake.hpp/.cpp`), `tests/stress` (`stress_harness.cpp`, `stress_client.hpp/.cpp`). No new dependency edge (`:game_host -> :input_timing` exists after timing-visibility-a). No thread change.

### Events every tick

- In `tick()`, at the place of today's cadence event block: when `tick_events` is non-empty and any joiner is connected, encode it once (`encodeGameEventBatches(tick_events, m_map_generation, k_live_game_events_max_bytes)`), then for every joiner (spectators included, as today), inside the per-joiner try: when `joiner.reliable.outboxRoom() > k_event_outbox_reserve`, send each batch on its reliable stream; otherwise add the batch count to `m_event_batches_shed` and send none. Remember per joiner whether this tick's send threw.
- The cadence block keeps building the ring and sending snapshots; a joiner whose events of this tick threw gets no snapshot this cadence (today's rule, now about this tick's events). Shedding is not a throw: the snapshot goes out.
- `m_cadence_events`, `Joiner::events_from`, the backlog-start map and their resets in `onHello` and `changeMap` are deleted. A joiner that Hellos gets the events of every tick after its Hello (today: events after its Hello, from the next cadence); an old-map batch in flight still carries the old generation and the client drops it (`acceptsGameEvents`).
- All event kinds go every tick (fire, attach, explosion, despawn): sending only fire and blast events every tick would reorder them against attaches and despawns of the same rounds, which the reconstructor reads in order.
- Cost: the events are the same, their encode is once per tick instead of once per distinct backlog per cadence, and with wire-transport's bundles they share each joiner's tick datagram with the verdicts, hit confirms and damage cues that already go every tick.

### Outbox headroom (audit §5 re-measured, P110 policy)

Per joiner the reliable payload rate becomes: event batches at most one per tick with events (100/s; a second batch only when one tick's events exceed `k_live_game_events_max_bytes`), plus at most one hit confirm and one damage-taken message per tick, plus match events, chat, polls and verdicts. In an honest 16v16 fight that is about 100 + 25 + 50 + 5 ≈ 180 payloads/s, against about 100/s with the cadence (20 event batches/s). A joiner whose uplink is silent cannot ack; it is released after 5 s, so its outbox peaks at about 4.9 s × 180 ≈ 880 payloads: below `max_outbox` (1024), but no longer far below it.

Policy: events give way first. Once a joiner's outbox room is at or below `k_event_outbox_reserve` (256), its event batches are shed (not queued, counted) until the room recovers; every other payload keeps today's rule (refused only at a full outbox, counted, lasting state restated). A joiner with 768 unacked payloads has not acked for about 4 s; the remote rounds of those seconds are over by the time it recovers, while its kill feed, chat, hit confirms and owed state still fit. At the non-event rate (about 80/s) the remaining 256 slots last over 3 s, longer than the rest of the 5 s release. So `reliableSendsRefused()` stays 0 for an honest stalled joiner by construction, and the stress acceptance (32 clients, client 0's uplink silent 4.9 s) checks it and reports whether shedding started.

### The slack window

- Sample: the one value timing-visibility-a defines, `inputArrivalSlackTicks(<largest controls.tick of the datagram>, m_server.state().tick)`. `noteInputSlack` feeds both windows from its one sample: it computes the sample once and then calls `addSlackSample(&joiner.input_timing.slack, sample)` (the log, as now) and `joiner.uplink_slack.observe(m_ticks_since_start, sample)` (the wire). The filter (agent id, at least one control, the host's map generation) stays in the guard of its one call in the `k_inputs` case; the case body computes no sample of its own. No second definition exists: `UplinkSlackWindow::observe` only clamps the sample to ±`k_uplink_slack_wire_bound_ticks` (127) for the `i8` wire field.
- Window, per joiner: `UplinkSlackWindow` keeps the smallest sample of each host tick for the last `k_uplink_slack_window_ticks` (100, one second) host ticks; `minimum(now)` is the smallest kept sample of host ticks h with `now − h < 100`, nullopt when there is none. One second matches the 1 % shed rate (one tick per second): every report covers at least one full shed step, and a lost snapshot loses no sample.
- Resets: in both `onHello` branches (same nonce and another nonce; `uplink_slack.reset()` beside `last_acked_ns.reset()`, which both branches run): the lead restarts with the connection. In `changeMap` for every joiner (the world tick restarts). A Hello ignored as a repeat within `k_hello_repeat_min_ticks` resets nothing. The action watermark of part a is reset in neither branch.
- Report: `sendSnapshotTo` writes `joiner.uplink_slack.minimum(m_ticks_since_start)` into every part's header.
- The host gains no other use of it; GameServer is untouched.

### Wire

`SnapshotPartHeader` gains `std::optional<std::int8_t> uplink_slack_ticks`. Under wire-transport-c's extension rule it is optional field 2: flags bit 2 is set exactly when it is present, and the field, a zigzag varint of the value (1 byte within −64..63, 2 bytes otherwise up to ±127), follows `map_generation` and wire-snapshot-b's bit-1 field. Decode accepts bit 2 (bits 3-7 stay rejected), and rejects a present value outside ±127 or a missing varint. `k_snapshot_part_header_max_bytes` grows by 2 and `snapshotPartHeaderBytes` counts the field, so the host's part budget stays exact.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_uplink_slack_window_ticks` | 100 (1 s) | engineering choice: one shed step of S6's 1 % (report §3 S6) |
| `k_uplink_slack_wire_bound_ticks` | 127 | the `i8` range, symmetric |
| `k_event_outbox_reserve` | 256 | engineering: a quarter of `max_outbox` (1024, `reliable_stream.hpp:73`) left for non-event payloads, over 3 s at about 80/s |
| event batch size | `k_live_game_events_max_bytes` | `src/unbound/net/game_events.hpp:116`, unchanged |
| stall in the stress acceptance | 4.9 s | just under the 5 s release (`k_client_timeout_ticks` 500, `game_host.hpp:62`), the longest an honest joiner stays unacked |

### Public API sketch

`src/unbound/server/input_timing.hpp` (timing-visibility-a's leaf; added):

```cpp
/// \brief How many host ticks of samples an UplinkSlackWindow keeps.
inline constexpr std::int64_t k_uplink_slack_window_ticks = 100;
/// \brief The largest slack magnitude an UplinkSlackWindow reports, in ticks (the i8 wire field).
inline constexpr std::int64_t k_uplink_slack_wire_bound_ticks = 127;

/// \brief The smallest uplink slack (inputArrivalSlackTicks samples) of one joiner over the last
///   k_uplink_slack_window_ticks host ticks: what its snapshot parts report as
///   uplink_slack_ticks.
class UplinkSlackWindow {
   public:
    /// \brief Records `sample_ticks`, clamped to +-k_uplink_slack_wire_bound_ticks, as observed
    ///   at host tick `host_tick`; several samples of one host tick keep their smallest.
    /// \pre `host_tick` is at least every host_tick observed since construction or reset().
    void observe(std::uint64_t host_tick, std::int64_t sample_ticks);
    /// \brief The smallest sample observed at a host tick h with `now_host_tick - h <
    ///   k_uplink_slack_window_ticks`; nullopt when none (nothing observed, everything older, or
    ///   just reset).
    /// \pre `now_host_tick` is at least every observed host_tick.
    [[nodiscard]] std::optional<std::int8_t> minimum(std::uint64_t now_host_tick) const;
    /// \brief Forgets every sample.
    void reset();
};
```

`src/unbound/net/messages.hpp` (changed): `SnapshotPartHeader` gains, last,

```cpp
    /// The joiner's uplink slack (server/input_timing UplinkSlackWindow: the smallest margin, in
    /// whole ticks, by which its newest controls arrived before their tick over the host's last
    /// second, clamped to +-127); nullopt when the host has no sample in that second. Every part
    /// of one tick carries the same value.
    std::optional<std::int8_t> uplink_slack_ticks;
```

and `encodeSnapshotPart`'s Doxygen names it: "flags bit 2: uplink_slack_ticks present; then, after the bit-1 field, `zigzag varint uplink_slack_ticks`. \pre a present value lies in [-127, 127]". `decodeSnapshotPartHeader`: bit 2 clear gives nullopt; set, the varint's value; a value outside ±127 or a missing varint throws; bits 3-7 still throw. `k_snapshot_part_header_max_bytes` and `snapshotPartHeaderBytes` count the field (at most 2 bytes).

`src/unbound/net/snapshot_baselines.hpp` (changed): `ReceivedSnapshot` gains `std::optional<std::int8_t> uplink_slack_ticks;` ("the parts' header value"); `decodeParts`'s \detail and \throws add `uplink_slack_ticks` to the fields every part must agree on. `SnapshotIntake::add`'s \throws (`snapshot_intake.hpp:48`) adds it likewise.

`src/unbound/server/game_host.hpp` (changed):

```cpp
/// \brief A joiner whose reliable outbox has at most this many free slots gets no k_game_events
///   batch that tick (counted in gameEventBatchesShed); other payloads keep the full outbox.
inline constexpr std::size_t k_event_outbox_reserve = 256;

/// \brief k_game_events batches not queued for a joiner because its outbox room was at or below
///   k_event_outbox_reserve, since construction (released joiners included). Shedding is not a
///   refusal: reliableSendsRefused does not count it, and it owes no restate.
[[nodiscard]] std::uint64_t gameEventBatchesShed() const;
```

`GameHost` class Doxygen: the "Game events" bullet (`game_host.hpp:285-290`) becomes "every joiner (spectators included) gets each tick's `toNetEvents(events())` (never k_bounce) in that tick, through its reliable stream, as the k_game_events batches of `encodeGameEventBatches(the tick's events, map generation, k_live_game_events_max_bytes)`, encoded once per tick, unless its outbox room is at or below k_event_outbox_reserve (then that tick's batches are shed for it); a joiner gets the events of the ticks after its Hello; on a cadence tick the tick's events are queued before the snapshot, and a joiner whose event send threw gets no snapshot that cadence"; the snapshot bullet adds "and `uplink_slack_ticks`: the joiner's UplinkSlackWindow minimum at the current host tick, fed with the one inputArrivalSlackTicks sample of every k_inputs from it with an agent id, at least one control and the host's map generation (the sample its input-timing window also takes), reset in both branches of an answered Hello and at every map change".

`tests/stress/stress_client.hpp`: `StressClientConfig` gains `int stall_uplink_ms = 0;` ("from 10 s after run() starts, every datagram this client sends is dropped for this many ms"). `stress_harness`: `--stall-uplink <ms>` sets it on client 0 only; after the `Reliable host to clients:` line the summary prints `Reliable host refusals: refused=<host.reliableSendsRefused()> events_shed=<host.gameEventBatchesShed()>` (in-process host only).

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on main: `//src/unbound/net:messages` 212 (142 tests), `//src/unbound/server:game_host` 64 (45 tests), `//src/unbound/net:snapshot_baselines` 26, `//src/unbound/net:snapshot_intake` 24, `//tests/stress:stress_client` 3; `//src/unbound/server:input_timing` is new with timing-visibility-a and every `game_host` dependent depends on it. `messages.hpp` and `snapshot_baselines.hpp` change by one struct field each (step 2, alone, API-stable: no caller must change); `input_timing.hpp` gains one class (step 1); `game_host.hpp` loses two private members and gains one member, one constant and one accessor. Size: 13 files (`input_timing.hpp/.cpp`, `game_host.hpp/.cpp`, `messages.hpp/.cpp`, `snapshot_baselines.hpp/.cpp`, `snapshot_intake.hpp` (Doxygen) and `.cpp`, `stress_harness.cpp`, `stress_client.hpp/.cpp`), modules server and net plus the stress tool; about 75 coder turns.

### Derived data

- Kernel identity hashes: unchanged (no `stepWorld` or `GameServer` change).
- `k_snapshot_format_version`: unchanged (the world serialization is untouched; the part header is a net message).
- Net message layout: `k_snapshot_part` gains optional field 2 (up to 2 bytes); `k_game_events` timing changes, not its layout. This breaks cross-build play (a build before this part rejects a part with flags bit 2 set); no `k_game_versions` row is cut by this part: no playtest build is handed out until the wire series has merged, and the orchestrator cuts one row after `PLAN-wire-renumber.md`.
- Replay: unchanged (the record feed never took the cadence backlog).
- `docs/status/network.md` line 8 (events on the cadence, the outbox rule) and audit §5's claim: the orchestrator's, at merge, with the stress numbers of acceptance 7.

## Acceptance criteria

1. `game_host.hpp/.cpp` contain no `m_cadence_events` and no `events_from`; `tick()` calls `encodeGameEventBatches` at most once per tick.
2. A game event produced at a non-cadence tick is on the joiner's link before the next tick's `poll()` (it goes out in that tick's reliable drain).
3. `src/unbound/server/input_timing.hpp` declares the two constants and `UplinkSlackWindow` with the Doxygen above; no other slack formula exists (`grep` finds `inputArrivalSlackTicks` as the only computation of slack from a tag and a world tick).
4. `SnapshotPartHeader` and `ReceivedSnapshot` carry `uplink_slack_ticks`; `decodeParts` and `SnapshotIntake::add` reject parts of one tick that disagree on it; `k_snapshot_part_header_max_bytes` covers the new field.
5. `noteInputSlack` feeds both windows (`input_timing.slack` and `uplink_slack`) from its one sample, it has one caller (the `k_inputs` case, under the one filter), and no other code in `game_host.cpp` calls `inputArrivalSlackTicks`; `uplink_slack.reset()` runs in both answered-Hello branches and for every joiner in `changeMap`; `sendSnapshotTo` stamps its minimum into every part.
6. `k_event_outbox_reserve` and `gameEventBatchesShed` exist as sketched; event batches are the only payload the reserve withholds.
7. `bazel run //tests/stress:stress_harness -- --clients 32 --duration 30 --port 7791 --stall-uplink 4900` prints `refused=0`; the commit message of the harness step quotes that summary line and the `Reliable host to clients:` line.
8. `kernel_identity_test` passes unchanged; `unbound/common/game_version.hpp` is unchanged; `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`UplinkSlackWindow`: fresh → nullopt; one sample s at h → s for now in [h, h + 99], nullopt at h + 100; two samples in one host tick keep the smaller; samples at h (5) and h + 50 (2) → 2 until h + 149, then nullopt at h + 150; a larger later sample never raises the minimum while the smaller one is in the window; samples of ±128 and ±1024 report ±127; `reset` → nullopt.

`encodeSnapshotPart` / `decodeSnapshotPartHeader`: round trip with slack nullopt, 0, 63, −64 (1 byte), 64, −65 (2 bytes), 127, −127, each combined with the bit-1 field absent and present and the other fields' extreme test values; the slack's byte count equals `snapshotPartHeaderBytes` with it minus without it (0, 1 or 2); a present value of 128 or −128 on the wire throws; bit 2 set with the varint missing throws; bit 3 set still throws; the header with every field at its largest is at most `k_snapshot_part_header_max_bytes`.

`decodeParts` / `SnapshotIntake::add`: parts agreeing on the slack give it in `ReceivedSnapshot`; two parts of one tick with different slack (one nullopt, one present, and two different values) throw (as for `actions_received`).

`GameHost` (through `LoopbackLink`):
- A joiner sends `k_inputs` whose newest control is tagged world + 4 ticks before `poll()`: its next snapshot parts carry slack 3; after a later datagram tagged world + 1 tick, 0; after 101 host ticks with no `k_inputs`, nullopt.
- A `k_inputs` of another map generation, or with no controls, or from a joiner without an agent id, adds no sample to either window (the snapshot slack and `takeJoinerInputTimings` agree).
- After a re-Hello with the same nonce, after one with another nonce (each past `k_hello_repeat_min_ticks`), and after `changeMap`, the next snapshot carries nullopt until new samples arrive.
- A fire by another agent (a bot or the host's ego) at a non-cadence tick: the joiner receives the `k_game_events` batch holding it after that `tick()` and before the next, with the event's tick; at a cadence tick the batch precedes the tick's snapshot parts on the link.
- A joiner that Hellos between two ticks receives the events of the following tick and none of earlier ticks.
- Events after `changeMap` carry the new generation.
- Reserve: a joiner that never acks while events occur every tick: once its outbox room is at or below `k_event_outbox_reserve` no further `k_game_events` batch is queued for it, `gameEventBatchesShed()` rises, a chat line sent to it after that is still queued, and `reliableSendsRefused()` stays 0; a second, acking joiner on the same host keeps receiving every tick's events.
- Smoke: a joiner on a lossy `LoopbackLink` (seeded, 10 % loss) for 300 ticks while two bots fight: every fire event the host produced reaches the joiner exactly once and in production order (the reliable stream), and the joiner's mean delay from event tick to receipt is below half a cadence period plus the link delay (the batch leaves on its own tick).
- Not tested: the window, bound and reserve constants' values as such, host CPU, traffic; the stress harness line (acceptance 7, by its run).

## Playtest steps

None. A 25 ms average gain on remote rounds and blasts is not a human check (the test above holds it); P-NET-35's remote-round checks keep covering how remote rounds look. The slack field has no visible effect until `PLAN-lead-shedding`, whose steps check it. The stalled-joiner headroom is acceptance 7.

## Sequencing

1. `server/input_timing.hpp/.cpp`: `UplinkSlackWindow` and its constants. Rebuilds every `game_host` dependent; commit alone.
2. Net, one commit: `SnapshotPartHeader::uplink_slack_ticks` with flags bit 2, its varint and the header size bound, `ReceivedSnapshot::uplink_slack_ticks`, the agreement checks in `decodeParts` and `SnapshotIntake::add`. The shared-header step: only these fields. The host still writes nullopt (the default), so the tree is green.
3. `GameHost`: `Joiner::uplink_slack`, `noteInputSlack` feeding it beside `input_timing.slack` from its one sample, the resets in both `onHello` branches and `changeMap`, the header value in `sendSnapshotTo`.
4. `GameHost`: events every tick with the outbox reserve; delete `m_cadence_events`, `Joiner::events_from` and their resets; `k_event_outbox_reserve`, `gameEventBatchesShed`; the class Doxygen.
5. Stress: `StressClientConfig::stall_uplink_ms` (checked in `sendUp`), `--stall-uplink`, the summary line; run acceptance 7 and quote it in this step's commit message.

Steps 1 and 2 can run beside another plan that does not touch `server/input_timing.*`, `server/BUILD.bazel` or the net headers; 3-5 after part a.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none; the outbox headroom is held by construction (the reserve) and measured by acceptance 7.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in with `bazel query` counts.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
