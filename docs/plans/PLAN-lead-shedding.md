# PLAN-lead-shedding: the joined client sheds input lead it no longer needs by running 1 % slow

Status: ready
Pair: normal (5 files, one new leaf; no sim, wire or threading change, but it wires a control loop into the joined session's pacing and consumes two sibling plans' outputs)
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md §3 "S6 (shedding the lead): yes, at 1 %. The client sheds excess input lead by running its simulation 1 % slow while the server-reported uplink slack allows; the slack field rides in `wire-bump`." and §4 S6 ("One spike raises how far ahead your client runs, and the lead never comes down for the rest of the life. Every later correction is larger, and remotes are extrapolated further. ... Cost: your own motion runs 1 % slow for a few seconds after a spike."); docs/reports/2026-12-10-netcode-16v16-audit.md finding #13 ("the input lead only ratchets up after a ping spike, to at most 30 ticks ... Up to 24 ticks (240 ms) more latency than the link needs") and plan F ("the lead tracks the link down as well as up").
Concept sources: guidance/unbound - netcode.csv rows `(user),local filter gets updated continuously with local input and as often as possible by server data` and `movement,"no instantanious movement (warping) possible due to approach, ..."` (why the lead is shed by stretching the loop, never by dropping a tick). No deviation or under-playtest file touches them.
Depends on:
- `PLAN-timing-visibility-a` (the slack definition `inputArrivalSlackTicks`, `server/input_timing.hpp`) and `PLAN-timing-visibility-b` (the stamp lead rule in `client/input_lead.hpp`: `stampTicksAfterSnapshot(std::optional<RoundTripNs>)`, `anchoredLeadTargetNs`, `k_max_lead_ticks`) merged.
- `PLAN-actions-in-inputs-c` merged (`ReceivedSnapshot::uplink_slack_ticks`).
- Series order: timing-visibility-a, timing-visibility-b, wire-snapshot-a (any time before wire-snapshot-b), wire-transport-a, -b, -c, -d, wire-snapshot-b, actions-in-inputs-a, -b, -c, wire-renumber, lead-shedding. This plan lands last, after `PLAN-wire-renumber`. Step 1 (the new leaf) touches no shared file and may land earlier; step 2 needs the slack field and timing-visibility-b on `main`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

After a ping spike the joined client keeps predicting as far ahead as the spike needed, until its next respawn: every later correction is larger and every remote is extrapolated further than the link needs.
This plan brings the lead back down within one life. While the predicted tick sits at least a whole tick above the stamp lead's floor in every snapshot of the last second, and the host reports at least two ticks of uplink slack in each, the session runs its loop 1 % longer (10.1 ms instead of 10 ms). It so sheds one tick of lead per second without dropping a tick or making an input late.
The stamp lead (round trip plus timing-visibility-b's 2-6 tick jitter margin) stays the hard floor; the host's slack report is the second guard that stops shedding early on a jittery uplink. The same mechanism removes the lead a jitter burst added through timing-visibility-b's margin once the burst is over.

## Scope

- In:
  - A new leaf `src/unbound/client/lead_shedding.hpp/.cpp` (target `//src/unbound/client:lead_shedding`): the constants, `leadHeadroomTicks` and the `LeadShedder` decision class.
  - `src/unbound/session/client_session.cpp`: one `LeadShedder` per joined session; one `observe` per applied snapshot (headroom measured before the anchor, plus the snapshot's uplink slack report); a `reset` wherever a Welcome re-sets `target_ns`; the main loop's pacing stretched by `k_lead_shed_stretch_ns` on a loop where `sheds()` holds; one `[net]` stdout line at the end of each shedding run of at least 100 loops; the lead comment updated.
  - `src/unbound/session/BUILD.bazel`: `//src/unbound/client:lead_shedding` added to `:client_session`.
- Out (non-goals and follow-ups):
  - Raising the lead when the host reports late input (the upward half of issue 26-07-06-00 (b)): the orchestrator files it as its own issue; this plan only sheds, and the round-trip floor still raises the lead as today.
  - Any change to the stamp lead (`client/input_lead`, timing-visibility-b), the anchor's floor or ceiling, `k_max_lead_ticks` (30), `k_max_predict_steps_per_loop` (4), or the ping cadence.
  - The shed rate: 1 % is fixed by the feels-local report's S6; the durations below are information, not a question.
  - The stress client (`tests/stress/stress_client.cpp`): it re-derives its stamp from the newest snapshot every loop, so its lead never ratchets and needs no shedding.
  - Any wire field, encoder, decoder or host code (the slack report is actions-in-inputs-c's), `unbound/common/game_version.hpp`.
  - A HUD or net-graph readout of the lead.
  - The listen host's own ego and local play (no network lead).

## Current state

Read at `main` b6b9387 (before timing-visibility and actions-in-inputs land; the coder takes the names those plans leave):

- `src/unbound/session/client_session.cpp:452-467`: the lead model. `k_max_lead_ticks = 30` (`:461`, "runaway clamp (stall/drift)"), `stamp_ticks = stampTicksAfterSnapshot(-1.0)` (`:464`), `rtt_ewma_ns` (`:465`), `target_ns = toNanos(client->tick()) + stamp_ticks * k_tick_ns` (`:467`). timing-visibility-b replaces the EWMA with `std::optional<RoundTripNs>` and moves `k_max_lead_ticks` into `client/input_lead.hpp`; the session keeps a current stamp lead in a variable.
- `client_session.cpp:576-610` `apply_authoritative`: applies the newest snapshot only (`:583` returns for `snapshot_ns <= last_applied_snapshot_ns`), sets `last_applied_snapshot_ns` (`:602`), then (`:605-609`) clamps `target_ns` to `[snapshot_ns + stamp·tick, snapshot_ns + max(stamp, k_max_lead_ticks)·tick]`; timing-visibility-b turns that clamp into `target_ns = anchoredLeadTargetNs(target_ns, snapshot_ns, stamp_ticks)`. The floor only raises the target; nothing lowers it below the ceiling. That is the ratchet (audit #13).
- `client_session.cpp:926-941` `k_pong`: each ping sample (every 500 ms, `k_ping_interval_ns` `:463`, sent at `:1128-1132`) updates the round trip and the stamp. The host answers a ping in `poll()` (`server/game_host.cpp:1674-1678`), and the client reads the pong at its next loop, so a sample reads the link's round trip plus about one tick.
- `client_session.cpp:790`: every adopted Welcome (spawn, respawn, reconnect, map change) sets `target_ns = world_ns + stamp_ticks * k_tick_ns`. So the excess lasts for the rest of the life, as S6 says.
- `client_session.cpp:1243-1262`: each loop does `target_ns += k_tick_ns` (`:1251`), then predicts while `client->tick() < target_ns` (at most 4 steps) and sends one `k_inputs` datagram whose newest control is stamped with the newest predicted tick.
- `client_session.cpp:1468-1469`: the loop paces itself with `next_tick += std::chrono::nanoseconds(k_tick_ns); sleep_until(next_tick)`. The no-client branch paces the same way at `:1097`.
- Host order: both host loops call `poll()` then `tick()` (`src/unbound/session/dedicated_server.cpp:186-195`); `tick()` increments `m_ticks_since_start` (`server/game_host.cpp:2136`) before its cadence block (`:2270-2271`) builds and sends snapshots. So a datagram that arrives while tick k is the newest produced tick is read at the poll before tick k + 1, and the snapshot of tick n reflects the datagrams that arrived before tick n was produced.
- The client sends a Hello only at join, at a reconnect and as a map-wait re-Hello (`client_session.cpp:401`, `:1091`, `:1123`); a respawn is a SpawnRequest and gets a Welcome without a Hello. So the host's slack window (reset at every answered Hello, `GameHost::onHello` `game_host.cpp:1354-1375`) survives a respawn, while the client's `target_ns` is re-set.
- The render interpolates the newest published tick over wall time: `shell/frame_assembly.cpp:113-117` stamps a new `world_tick`'s arrival, `:229-238` `advanceSubTick` → `unbound/common/interp.hpp:31-39` `subTickFraction`, clamped to [0, 1] over `tick_wall_ns` (10 ms at time scale 1). A loop 0.1 ms longer holds the last pose for 0.1 ms; a loop with no new tick would hold it for a whole 10 ms frame.
- `net/snapshot_baselines.hpp:19-31` `ReceivedSnapshot` (what `apply_authoritative` receives) has no slack field on `main` today.
- `docs/status/network.md` line 8 ends with the stamp-lead sentence; issue `docs/issues/low-26-07-06-00-netcode-input-timing.md` item (b) ("Steer the client lead by the server's late-input counter in addition to the measured RTT") is the only issue on this. This plan does its downward half and does not close it.

## Sibling contracts

The coder takes exact spellings from `main`. A difference in meaning on `main` is a planner question, not a coder choice.

- **timing-visibility-a:** uplink slack is `inputArrivalSlackTicks(newest_tag, world_tick) = floor((newest_tag − world_tick − 1 tick) / tick)` in whole ticks (`server/input_timing.hpp`), one sample per `k_inputs` datagram from its newest control tag; `world_tick` is the newest produced tick when `poll()` reads the datagram. 0 means "arrived just in time", negative means "coasted".
- **timing-visibility-b (the 2·rttvar margin):**
  - `stampTicksAfterSnapshot(round_trip) = min(⌈srtt / tick⌉ + clamp(⌈2·rttvar / tick⌉, 2, 6), 40)`, `k_initial_lead_ticks` (6) before the first sample;
  - `anchoredLeadTargetNs(target_ns, snapshot_ns, stamp_ticks) = clamp(target_ns, snapshot_ns + stamp·tick, snapshot_ns + max(stamp, k_max_lead_ticks)·tick)`, called in `apply_authoritative`;
  - the session holds its current stamp lead in a variable (today `stamp_ticks`); `target_ns` advances one tick per loop; `target_ns` and every snapshot tick stay whole ticks.
- **actions-in-inputs-c:**
  - every snapshot part the joiner receives, lean and full, carries the host's report, and it reaches `apply_authoritative` as `ReceivedSnapshot::uplink_slack_ticks`, `std::optional<std::int8_t>`;
  - the report is the minimum of the joiner's `inputArrivalSlackTicks` samples (clamped to ±127 for the wire) over a sliding window of the last 100 host ticks, sampled from every `k_inputs` with an agent id, at least one control and the current map generation; nullopt when no sample fell in that window;
  - the window resets at every answered Hello (both `onHello` branches) and at map change.

## Design

### What "excess lead" and "the slack allows" mean

At each applied snapshot with tick S, with `T` the session's `target_ns` before the anchor:

- **headroom** = `leadHeadroomTicks(T, S, stamp)` = `floor((T − S) / tick) − stamp`. 0 means the target sits exactly on the anchor's floor; ≥ 1 means at least one whole tick of lead beyond the stamp lead; negative means the anchor is about to raise it.
- **slack report**: the snapshot's `uplink_slack_ticks` (passed to `observe` as is: `std::optional<std::int8_t>` converts implicitly to `std::optional<std::int64_t>`).

`LeadShedder` keeps one sample (S, headroom, slack report) per applied snapshot. It keeps a sample while its tick is above the newest sample's tick minus `k_lead_shed_window_ticks` (100, one second). The loop sheds (`sheds()`) exactly when all four hold:

1. **armed**: the newest sample's tick is at least `k_lead_shed_window_ticks` after the first sample's tick since the last reset. This gives a full second of evidence after every Welcome.
2. **fresh**: at most `k_lead_shed_stale_loops` (20, 200 ms, four snapshot intervals) loops have passed since the last accepted sample. A snapshot outage stops shedding at once instead of acting on old evidence.
3. **headroom**: every kept sample's headroom is ≥ `k_lead_shed_min_headroom_ticks` (1). Shedding never takes the lead below the stamp lead, so the anchor never has to raise it back. Without this gate the lead would oscillate: shed, then a catch-up burst on the next snapshot.
4. **slack**: every kept sample carries a report and each report is ≥ `k_lead_shed_min_slack_ticks` (2). A missing report means the host received no input datagram in a whole second, so it blocks shedding.

### How the shed is made (1 % slow)

On a loop where `sheds()` holds, the pacing at `client_session.cpp:1468` becomes `next_tick += k_tick_ns + k_lead_shed_stretch_ns` (100 000 ns). Otherwise it stays `k_tick_ns`. `target_ns` still advances exactly one tick per loop, and every predicted step and every stamped tag stays consecutive. In one wall second the client predicts 99 ticks while the host produces 100, so the lead falls by one tick per 100 shedding loops (1.01 s).

Why not skip a tick: a loop with no `target_ns` advance publishes no new tick, and the renderer holds the pose for a whole 10 ms frame once a second (`subTickFraction` clamps at 1). Stretching the loop holds it for 0.1 ms per tick. That is what "1 % slow" means, and it never warps (the movement concept row).

Everything else in the loop is tick- or loop-counted and runs 1 % slower with it while shedding: the reliable stream's loop clock and its early schedule, predicted sounds, the remote catch-up clocks. Shedding runs only while the lead is at least one tick above the stamp lead. So an action's effective late-window margin is then at least one tick above the one `k_joined_client_early_resend_offsets` was sized for, which more than covers the at most 0.23 ticks by which the stretch delays its 23rd-loop copy.

### Why the thresholds hold without compensation

- **The report lags.** The report of snapshot S holds datagrams the host read up to the poll before it produced S; such a datagram left the client at most one uplink plus one tick before S, and the snapshot reaches the client one downlink later. At the lead cap regime (round trip ≤ 400 ms) that is ≤ 450 ms including the 50 ms snapshot interval, so ≤ 0.45 ticks of shedding that no report shows yet.
- **Why the minimum is the newest sample.** While shedding, slack and headroom only fall, so both the host's one-second minimum and the shedder's window minimum are their newest samples. The windows add no lag while shedding; they only keep a second of jitter in view.
- **What a single late datagram costs.** The host reports it for 100 host ticks (20 snapshots), and the client keeps each of those samples for 100 snapshot ticks. One late datagram therefore pauses shedding for 190 loops, about 1.9 s (probe `lead-shedding-1`: 190 loops for a late datagram sent at 3 s, 4 s or 6 s of scenario D). That is the intended price of seeing a second of jitter on both sides.
- **Where shedding stops.** It stops when a report reads 1 (no longer ≥ 2). At that point the worst datagram of the last second still had ≥ 1 − 0.45 ticks to spare, so no input becomes late through shedding. The headroom gate is local and lags by at most one snapshot interval (5 loops, 0.05 ticks).
- **Which gate binds.** On a steady link the headroom gate closes first: at headroom h the newest datagram's slack is the stamp's margin over the round trip plus h, at least 2 + h with timing-visibility-b's margin floor of 2 (the snapshot's downlink age cancels, so asymmetry does not matter). Under uplink jitter the slack gate closes first and keeps the lead the jitter needs. Probe `lead-shedding-1` shows both: on a steady 60 ms link shedding ends at headroom 0 with the smallest datagram slack 2; with the uplink alternating 30 ms and 60 ms it ends at headroom 2 when the report reads 1, the smallest datagram slack being 1.
- **After a Welcome.** The Welcome sets the target to world + stamp, so there is no excess to shed. The catch-up steps after it (at most 4 per loop) send tags behind the target, which the host may report as low or late slack for the next second; and after a respawn following more than a second without a body the host's window is empty (nullopt). Both only delay the first shed after a Welcome by up to about 2 s, when there is nothing to shed.

### How long it takes (information for the developer, S6)

Measured by probe `lead-shedding-1` (`probes/lead-shedding-1/`, BASE b6b93876): a closed-loop model of this plan's `LeadShedder` against the host's sliding 100-host-tick slack minimum, timing-visibility-b's stamp rule fed by modelled pings every 500 ms, a 60 ms round trip (30 ms each way) outside the spikes, spikes symmetric. Times are from the end of the spike. These are tuning figures, not a contract.

- **Rate.** One tick per 100 shedding loops. Steady 60 ms link with 10 ticks of excess: 1000 shedding loops from 1.03 s to 11.12 s, lead 16 → 6 ticks. Jittery uplink (30 ms and 60 ms alternating): 812 loops, lead 16 → 8 ticks, stopped by the slack gate.
- **2 s spike to a 300 ms round trip (S1).** Stamp 9 → 23 ticks; the lead goes from 7 to 21 ticks 30 ms after the spike. Shedding starts at +2.13 s and runs as one run of 1302 loops (13 ticks) to about +15.3 s; the stamp is back to 10 from +11.2 s and the lead within one tick of its value before the spike from +15.3 s. Five more single shedding loops occurred later in the 100 s run (the last at +71.2 s) with the lead steady at 8; such runs are below the log line's 100-loop threshold. Without shedding the lead stays at 21 for the remaining 78 s.
- **10 s spike to a 400 ms round trip (S2), the worst case.** The stamp reaches its cap of 40 and the lead peaks at 38 ticks; without shedding it ends at 28, held by the anchor's 30-tick ceiling once the stamp falls. Shedding runs from +3.53 s to +24.77 s, 2104 loops (21 ticks); the lead is within one tick of before from +23.7 s.
- **0.5 s spike to a 300 ms round trip (S3).** One ping sample inside the spike is enough: stamp 9 → 16, lead 7 → 14. Shedding runs from +2.53 s to +9.62 s, 703 loops (7 ticks); the lead is back within one tick from +8.6 s. A spike no ping sample falls in does not move the stamp, so nothing is anchored up and nothing needs shedding.
- **No late input from shedding.** In S1-S3 no datagram sent from one second after the spike's end on arrived late (the spikes themselves make 50-545 datagrams late, with or without shedding).
- Not measured: a stall without a spike is held by the runaway ceiling (30 ticks above the snapshot), about 20 ticks of excess, about 20 s of shedding.

### Log line

`client_session.cpp` counts the loops of the current shedding run. On the first loop where `sheds()` is false after a run of at least 100 loops, it prints:
`[net] input lead shed by <x> ticks over <y> s (headroom <h>, slack <s>)`
- `x` = loops / 100, two decimals;
- `y` = loops × (k_tick_ns + k_lead_shed_stretch_ns) / 1e9, one decimal;
- `h` and `s` = `minHeadroomTicks()` and `minUplinkSlackTicks()` at that loop, `-` when nullopt.

Shorter runs are silent, so gates that flicker near a threshold do not spam. The line is for the playtest and for diagnosis; it is not a tested contract.

### Modules, dependencies, threads

- New `cc_library` `//src/unbound/client:lead_shedding`: `hdrs = ["lead_shedding.hpp"]`, `srcs = ["lead_shedding.cpp"]`, deps `//unbound/common:units` (TickPoint) and `//unbound/kinematics:tuning` (`k_physics_tick_ns`), visibility public. Edges `client -> common` (`scripts/dependency_rules.txt:14`, `* -> common`) and `client -> kinematics` (`:603`) exist.
- `:client_session` gains the dep; `session -> client` exists (`:655`). No include cycle: the leaf includes nothing from `client` or `session`.
- Threads: the shedder lives on the joined session's physics thread, the only one that touches `target_ns` and the pacing; no sharing.
- No config key, binding, wire field or map format change. KEYS.md unaffected.

### Numbers

| Constant | Value | Source |
|---|---|---|
| `k_lead_shed_stretch_ns` | `k_physics_tick_ns / 100` (100 000 ns) | S6: "1 % slow (1 tick per second)"; `static_assert(k_lead_shed_stretch_ns * 100 == k_physics_tick_ns)` |
| `k_lead_shed_window_ticks` | 100 | engineering: one second of server ticks, 20 snapshots at 20 Hz; the host's slack window has the same span; long enough to see uplink jitter, short against the 1 tick/s rate |
| `k_lead_shed_min_headroom_ticks` | 1 | engineering: shed only a whole tick above the floor, so the anchor never raises the target after a shed |
| `k_lead_shed_min_slack_ticks` | 2 | engineering: 1 tick kept at the window minimum plus up to 0.45 ticks of report lag (Design); probe `lead-shedding-1` scenario B: smallest datagram slack 1 under a 30 ms uplink jitter |
| `k_lead_shed_stale_loops` | 20 | engineering: 200 ms, four snapshot intervals |
| log run threshold | 100 loops | engineering: one whole tick shed; written in `client_session.cpp` as `100` next to the print, from `k_physics_tick_ns / k_lead_shed_stretch_ns` |

### Public API sketch

`src/unbound/client/lead_shedding.hpp` (new, target `//src/unbound/client:lead_shedding`):

```cpp
/// \file
/// Sheds the input lead a joined client no longer needs: while every applied snapshot of the
/// last second shows the predicted target at least a whole tick above the stamp lead's floor and
/// the host reported enough uplink slack in each, the session's loop runs
/// k_lead_shed_stretch_ns longer, so the target falls one tick behind the host per 100 loops.

/// \brief How much longer a loop runs while the lead sheds: 1 % of a tick.
inline constexpr std::int64_t k_lead_shed_stretch_ns = k_physics_tick_ns / 100;
static_assert(k_lead_shed_stretch_ns * 100 == k_physics_tick_ns);
/// \brief The span of snapshot ticks whose samples decide shedding (one second).
inline constexpr std::int64_t k_lead_shed_window_ticks = 100;
/// \brief Shedding needs every kept sample's headroom at least this.
inline constexpr std::int64_t k_lead_shed_min_headroom_ticks = 1;
/// \brief Shedding needs every kept sample's uplink slack report at least this.
inline constexpr std::int64_t k_lead_shed_min_slack_ticks = 2;
/// \brief Loops after the last accepted sample beyond which shedding stops.
inline constexpr std::int64_t k_lead_shed_stale_loops = 20;

/// \brief How far the predicted `target` leads `snapshot` beyond the stamp lead, in whole ticks:
///   `floor((toNanos(target) − toNanos(snapshot)) / k_physics_tick_ns) − stamp_ticks`. Pure.
/// \pre `toNanos(target)` and `toNanos(snapshot)` lie within ±2^62 ns.
/// \detail 0: the target sits exactly on the session's floor (snapshot + stamp lead); k > 0: k
///   whole ticks above it; negative: below it (the session's anchor raises it). A difference that
///   is not a whole number of ticks rounds toward the earlier tick.
[[nodiscard]] std::int64_t leadHeadroomTicks(TickPoint target, TickPoint snapshot,
                                             std::int64_t stamp_ticks);

/// \brief Decides, loop by loop, whether a joined client runs its loop k_lead_shed_stretch_ns
///   longer to shed input lead it no longer needs.
/// \detail Keeps one sample per accepted observe(). A sample is kept while its tick is above the
///   newest kept sample's tick minus k_lead_shed_window_ticks (so at most
///   k_lead_shed_window_ticks samples). sheds() is true exactly when all of these hold:
///   1. armed: the newest kept sample's tick is at least k_lead_shed_window_ticks after the tick of
///      the first sample accepted since construction or the last reset();
///   2. fresh: advanceLoop() was called at most k_lead_shed_stale_loops times since the last
///      accepted observe();
///   3. every kept sample's headroom is >= k_lead_shed_min_headroom_ticks;
///   4. every kept sample carries an uplink slack report, and every report is
///      >= k_lead_shed_min_slack_ticks.
///   Plain state, not thread-safe; one per joined session.
class LeadShedder {
public:
    /// \brief Forgets every sample, the arming and the loop count: sheds() is false until a
    ///   full window has been observed again.
    void reset();

    /// \brief Adds the sample of one applied snapshot: its tick, the target's headroom over it
    ///   (leadHeadroomTicks, measured before the session anchors the target) and the host's
    ///   uplink slack report it carried (nullopt when it carried none).
    /// \detail A sample whose tick is not above the newest kept sample's tick is ignored entirely:
    ///   no sample, no arming and no change to the loop count. An accepted sample drops every kept
    ///   sample whose tick is at or below `snapshot_tick − k_lead_shed_window_ticks` and sets the
    ///   loop count since the last accepted sample to 0. The first sample accepted after
    ///   construction or reset() starts the arming span.
    void observe(TickPoint snapshot_tick, std::int64_t headroom_ticks,
                 std::optional<std::int64_t> uplink_slack_ticks);

    /// \brief One session loop passed: the loop count since the last accepted sample rises by 1
    ///   (saturating; it never wraps).
    void advanceLoop();

    /// \brief Whether this loop runs k_lead_shed_stretch_ns longer (the four conditions above).
    [[nodiscard]] bool sheds() const;

    /// \brief The smallest headroom among the kept samples; nullopt with none kept.
    [[nodiscard]] std::optional<std::int64_t> minHeadroomTicks() const;

    /// \brief The smallest uplink slack report among the kept samples; nullopt when no kept
    ///   sample carries one.
    [[nodiscard]] std::optional<std::int64_t> minUplinkSlackTicks() const;
};
```

Members are the coder's choice (a deque of samples, the first accepted tick, the loop count). The class needs no other public entry point.

`client_session.cpp` wiring (no header change):

- Declare `LeadShedder lead_shedder;` and `std::int64_t shed_run_loops = 0;` next to `target_ns`.
- In `apply_authoritative`, after `last_applied_snapshot_ns = snapshot_ns;` and before the anchor: `lead_shedder.observe(snapshot.tick, leadHeadroomTicks(tickFromNanos(target_ns), snapshot.tick, stamp_ticks), received.uplink_slack_ticks);` (the stamp variable under its name on `main`).
- At every `target_ns = world_ns + stamp_ticks * k_tick_ns;` in the Welcome handler (`:790` today): `lead_shedder.reset();`.
- At the end-of-loop pacing (`:1468` today):
  - `bool const shedding = lead_shedder.sheds();`
  - the run count and the log line (Design);
  - `next_tick += std::chrono::nanoseconds(k_tick_ns + (shedding ? k_lead_shed_stretch_ns : 0));`
  - `lead_shedder.advanceLoop();`
  The no-client branch (`:1097`) is unchanged.
- The lead comment above the stamp declarations (`:454-460` today) gains one sentence: "Above the floor, LeadShedder (client/lead_shedding.hpp) sheds the excess one tick per second by running this loop 1 % slow while the host's uplink slack report allows."

### Blast radius

`bazel query` at a0a4c04 (no file under `src/unbound/client`, `src/unbound/session`, `src/unbound/server`, `src/unbound/net`, `src/unbound/shell`, `unbound/common` or `scripts/dependency_rules.txt` changed between a0a4c04 and b6b9387):

| File | Target | Dependents (`rdeps`, incl. itself) | Edit |
|---|---|---|---|
| `client/lead_shedding.hpp` | `//src/unbound/client:lead_shedding` (new) | after this plan: `:client_session`'s 9 plus itself and its tests | new leaf |
| `session/client_session.cpp` | `//src/unbound/session:client_session` | 9: itself, `:client_session_test`, `:poll_session_smoke_test`, `//src/unbound/app:main`, five `//dist` targets | `.cpp` only: one file recompiles, the rest relink |
| `session/BUILD.bazel` | `:client_session` | as above | one dep line |
| `client/BUILD.bazel` | new target | none | one `cc_library` |

No shared header changes. Size: 5 files (2 new), modules `client` and `session`, about 30-50 coder turns.

### Derived data

- Kernel identity hash: unchanged (no `stepWorld`, physics, world-format or server change).
- Snapshot format, net messages, `k_snapshot_format_version`, replay layout: unchanged; this plan only reads a field actions-in-inputs-c adds. It triggers no "Game version cut" (`docs/ORCHESTRATION.md:263-268`) and cuts no row: the orchestrator cuts the series' one row after `PLAN-wire-renumber`, the last net-layout change, and this plan lands after it without changing any layout. It does not break cross-build compatibility (a client without it reads the same messages).
- Docs at merge (orchestrator): `docs/status/network.md` line 8 gains the shedding sentence; `docs/MAP.md` client entry gains `lead_shedding.hpp`; issue 26-07-06-00 (b) is rewritten to its upward half ("raise the lead on reported late input"); PLAYTEST P-NET-56 gains the sub-step below.
- No hold tables, layouts, maps or relation tests involved.

## Acceptance criteria

1. `src/unbound/client/lead_shedding.hpp/.cpp` exist as `//src/unbound/client:lead_shedding` with exactly the sketch's declarations and Doxygen; deps `//unbound/common:units` and `//unbound/kinematics:tuning` only; the `static_assert` on the stretch is in the header.
2. `client_session.cpp` calls `lead_shedder.observe` once per snapshot that `apply_authoritative` applies (after its early returns). It passes the headroom from `leadHeadroomTicks` on `target_ns` as it was before that call's anchor, and the snapshot's `uplink_slack_ticks`.
3. `client_session.cpp` calls `lead_shedder.reset()` at each place a Welcome re-sets `target_ns`.
4. The main loop's pacing adds `k_tick_ns + k_lead_shed_stretch_ns` on a loop where `sheds()` is true and `k_tick_ns` otherwise; `advanceLoop()` runs once per main-loop iteration; the no-client branch's pacing is unchanged.
5. `target_ns += k_tick_ns` per loop, the anchor call, `k_max_lead_ticks` and `k_max_predict_steps_per_loop` are unchanged in meaning (the diff around them adds only the observe call).
6. The `[net] input lead shed ...` line is printed only at the end of a run of at least 100 shedding loops, in the format of Design "Log line".
7. No file under `src/unbound/net/`, `src/unbound/server/`, `src/unbound/physics/`, `src/unbound/client/input_lead.*`, `tests/stress/` or `unbound/common/game_version.hpp` changes; every kernel-identity and replay test passes unchanged.
8. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`leadHeadroomTicks(target, snapshot, stamp)`:
- Target exactly `(stamp + k)` ticks after the snapshot gives k, for k in {−3, 0, 1, 22} and stamp in {0, 8}.
- A non-whole difference floors: `(stamp + 1)` ticks minus 1 ns gives 0; `(stamp + 1)` ticks plus 1 ns gives 1; `stamp` ticks minus 1 ns gives −1.
- A target before the snapshot gives `−(ticks) − stamp` with the same floor rule.
- Precondition violations (values beyond ±2^62 ns) are undefined; do not test them.

`LeadShedder` (ticks as `tickFromNanos(n · k_physics_tick_ns)`; constants by name, never by value; "good" means headroom `k_lead_shed_min_headroom_ticks` and slack `k_lead_shed_min_slack_ticks`, exactly at the bounds):
- Fresh object and after `reset()`: `sheds()` false, both minima nullopt.
- Arming:
  - good samples every 5 ticks from tick 0 up to tick `k_lead_shed_window_ticks − 5` → false;
  - one more at `k_lead_shed_window_ticks` → true;
  - after `reset()` the same sequence starting at any tick behaves the same way.
- Headroom bound: one kept sample with `k_lead_shed_min_headroom_ticks − 1` → false; all at the bound → true.
- Slack bound: one kept sample with `k_lead_shed_min_slack_ticks − 1` → false; one kept sample with nullopt → false; all at the bound → true.
- Window expiry:
  - a bad sample at tick t blocks shedding while the newest tick is below `t + k_lead_shed_window_ticks`;
  - a good sample at exactly `t + k_lead_shed_window_ticks` drops it → true, other samples good;
  - `minHeadroomTicks`/`minUplinkSlackTicks` follow the kept samples (the bad value leaves the minima at the same moment).
- Ignored samples: a sample with a tick equal to or below the newest kept one changes neither `sheds()` nor the minima nor the loop count. A bad sample at an old tick does not stop shedding, and a re-observe of the same tick does not refresh staleness.
- Staleness:
  - after an accepted sample with all conditions met, `k_lead_shed_stale_loops` calls of `advanceLoop()` → still true; one more → false;
  - a new accepted good sample → true again.
- Minima: `minHeadroomTicks` is the smallest kept headroom, `minUplinkSlackTicks` the smallest kept report (nullopt when every kept report is nullopt, while `minHeadroomTicks` still has a value).
- `observe` accepts an `std::optional<std::int8_t>` report directly (it converts to the parameter type).

Smoke (`client/lead_shedding_smoke_test.cc`): a closed-loop link model in integer nanoseconds that drives `LeadShedder` and `leadHeadroomTicks` exactly as `client_session.cpp` does, against a model of the host's report; no sockets, no `GameClient`, no server code. Probe `lead-shedding-1` ran this model against a reference implementation of the sketch; the value it measured follows each bound in parentheses.
- **Host.** It produces tick n at time `n · 10 ms`. Just before producing tick n it reads every datagram that arrived in `[(n − 1) · 10 ms, n · 10 ms)`: a datagram arriving at time a with newest tag g yields the sample `g − (floor(a / 10 ms) + 1)` ticks, clamped to ±127, recorded under host tick `floor(a / 10 ms)`. At every n divisible by 5 it builds a snapshot whose report is the smallest sample recorded under a host tick h with `n − h < 100`, nullopt when there is none; the snapshot reaches the client `down` ns after `n · 10 ms`.
- **Client.** Loop i starts at time `t_i` (`t_0 = 0`), with `stamp = 8` ticks and `target = 15` ticks at `t_0`. Each loop, in order:
  1. it applies the newest snapshot that arrived at or before `t_i` and is newer than the last applied one: `observe(S, leadHeadroomTicks(target, S, stamp), report)`, then clamps `target` into `[S + stamp, S + max(stamp, 30)]` ticks;
  2. `target += 1 tick`;
  3. it sends one datagram with newest tag `target`, arriving at `t_i + up_i`;
  4. `shedding = sheds()`, then `t_{i+1} = t_i + 10 ms + (shedding ? k_lead_shed_stretch_ns : 0)`, then `advanceLoop()`.
- "lead" below is `target − (newest produced host tick)` in ticks, read after step 2.
- **Scenario A, steady link** (`up = down = 30 ms`), 30 s of model time:
  - every datagram's sample is ≥ 0 (probe: smallest 2);
  - no applied snapshot has negative headroom (the clamp never raises the target);
  - the lead has fallen by at least 9 ticks between the first applied snapshot and 15 s (probe: 10);
  - from 15 s on, every applied snapshot's headroom is 0 or 1 (probe: 0).
- **Scenario B, jittery uplink** (`down = 30 ms`, `up` alternating 30 ms and 60 ms per datagram, 30 ms first), 30 s:
  - every datagram's sample is ≥ 0 (probe: smallest 1);
  - the lead has fallen by at least 7 ticks between the first applied snapshot and 15 s (probe: 8);
  - from 15 s on, every applied snapshot's headroom is ≥ 1 (the slack gate, not the floor, stopped the shed; probe: 2).
- **Scenario C, snapshot outage:** scenario A in which no snapshot built at or after 4.97 s arrives (the last one applied is the one built at 4.95 s, while shedding); `sheds()` is false from the `(k_lead_shed_stale_loops + 1)`-th loop after the loop that applied it, and stays false.
- **Scenario D, one late datagram:** scenario A in which the first datagram sent at or after 4 s takes 200 ms instead of 30 ms. `sheds()` is true on the loop before the one that applies the first snapshot whose report is below `k_lead_shed_min_slack_ticks`, false from that loop on for at least `k_lead_shed_window_ticks` loops, and true again within `2 · k_lead_shed_window_ticks` loops of that loop (the host's second plus the client's second; probe: 190 loops).

Do not test: the constants' values, the members of `LeadShedder`, the `client_session.cpp` wiring or its log line (checked by reading, criteria 2-6, and by P-NET-56), the stress client, the shed durations after a spike (information, Design "How long it takes").

## Playtest steps

Folded into P-NET-56 as one sub-step (no new top-level step); it supersedes nothing. It runs on the build after the whole feels-local series has merged.

- P-NET-56, new sub-step "Lead comes back down after a spike":
  - Setup: the step's host config and loopback setup; start the joiner from a terminal so its stdout is visible; medium suit.
  - `sudo tc qdisc add dev lo root netem delay 30ms` (60 ms round trip). Play 20 s.
  - `sudo tc qdisc change dev lo root netem delay 150ms` for 2 s while running, then `sudo tc qdisc change dev lo root netem delay 30ms`.
  - Keep running, skiing, jetting and turning for 40 s, then `sudo tc qdisc del dev lo root`.
  - Correct:
    - within the 40 s the joiner's terminal prints one or more `[net] input lead shed by <x> ticks over <y> s` lines whose x add up to at least 7.8;
    - throughout, own motion and turning are smooth: no stutter or hitch about once a second, no visible slow motion;
    - jumps and dashes act at the press.
  - Wrong: no such line within 40 s, or a hitch about once a second while lines are being printed.
  - Over-corrected:
    - a shed line with the delay left at 30 ms for a whole minute (repeat once without the spike);
    - after a shed line, jumps or dashes pulled back a moment after the press, or own shots vanishing mid-flight.

The 7.8 is 60 % of the 13.07 ticks probe `lead-shedding-1` shed after this spike (row S1), leaving room for where the 500 ms ping samples fall in the 2 s spike.

## Sequencing

1. `src/unbound/client/lead_shedding.hpp/.cpp` and the `:lead_shedding` `cc_library` in `src/unbound/client/BUILD.bazel`. Builds alone; touches no shared file and can land before the siblings.
2. `src/unbound/session/BUILD.bazel` (`//src/unbound/client:lead_shedding` in `:client_session`'s deps) and `client_session.cpp` (the declarations, the observe in `apply_authoritative`, the resets at the Welcome, the pacing, the run count and log line, the comment). Needs `ReceivedSnapshot::uplink_slack_ticks` (actions-in-inputs-c) and timing-visibility-b's anchor on `main`.

Each step builds on its own. Disjoint from every other netcode plan's files except `client_session.cpp`, which timing-visibility-b, the wire plans and actions-in-inputs also edit: step 2 runs after `PLAN-wire-renumber` has merged. One plan builds at a time.

## Open questions

None. S6 fixed the rate at 1 %, and the durations in Design are measured information.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (steady link: headroom h ↔ newest slack 2 + h, start at h = 10, so 10 ticks shed by about 11.1 s; jittery uplink: the slow datagrams' slack h − 1, so the slack gate stops at h = 2, about 8 ticks shed; one late datagram: reported by snapshots 425-515 of a datagram read at host tick 420, kept until the snapshot of tick 615 is applied, 190 loops), and each matches probe `lead-shedding-1`.
- [x] Every "Current state" claim is cited from code read for this plan (`main` b6b9387).
- [x] Probe `lead-shedding-1` (`probes/lead-shedding-1/`, BASE b6b93876d6804baa4b1d667b3b9c88da297e1a6f): all four sanity lines pass (today's stamp 8 for 60 ms and 14 for 105 ms; the reference of timing-visibility-b's stamp 13/14/8; reference srtt equal to the production EWMA; lead 16 without shedding), no fixes to the probe code. Decision rule fixed before the run: A (fall 10 ≥ 10, headroom from 15 s in [0, 0], slack ≥ 2, no negative headroom) keeps its bounds; B (headroom from 15 s 2 ≥ 1, slack ≥ 1, fall 8) keeps `k_lead_shed_min_slack_ticks` at 2 and its bounds; C (offset 21) holds; D (190 loops in [100, 200] at three dip times) holds; S1-S3 make no input late after the spike, and their figures replace the hand-derived durations and set the playtest's 7.8.
- [x] Playtest steps hold only what a human must see, in absolute terms, folded into P-NET-56; supersede nothing.
- [x] Playtest and issue IDs exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius from `bazel query` (client_session: 9).
- [x] Simulation invariants hold (no `stepWorld` change; the shedder is session pacing only).
- [x] Acceptance criteria and test contract cover every "In" scope line (the wiring and the log line by reading).
- [x] Open questions empty.
