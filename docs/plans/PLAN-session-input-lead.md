# PLAN-session-input-lead: a joined client stamps its inputs a whole round trip past the newest snapshot

Status: ready
Pair: normal
Backlog source: docs/issues/high-26-11-05-01-session-input-lead-short-by-one-way-trip.md ("Done when a joined client behind a 100 ms round trip ... shows the server's late-controls counter near zero, by a corrected rule shared with the stress client, or when a measurement shows the shortfall does not occur"). Developer, 2026-11-05: fix it before the session-split series' plan 1.
Concept sources: none (netcode timing; TARGET/GUIDELINES "netcode: ... optimal zero-ping feel through ... local forward simulation").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A joined client (`runClientThread`) stamps each input for the tick it predicts. The host applies it only if it arrives before the host produces that tick. The newest snapshot is already half a round trip old when it arrives, and the input needs the other half on the way up. So the stamp must lead the snapshot's tick by the whole round trip. Today it leads by only half the round trip plus 2 ticks, so above about 40 ms round trip the host coasts on stale controls and the player's keys stop reaching the server on time.

The stress client already stamps by the corrected rule. This plan moves that rule into `client:input_lead` as one shared function, and the session and the stress client both call it.

## Scope

- In:
  - `client/input_lead.{hpp,cpp}`:
    - `snapshotAgeTicks` (the half-round-trip rounding, now written once);
    - `stampTicksAfterSnapshot` (age plus lead);
    - `inputLeadTicks` reuses `snapshotAgeTicks`, with values unchanged.
  - `app/session.cpp`, `runClientThread`: the lead target set at a Welcome and floored at each applied snapshot uses `stampTicksAfterSnapshot`; the runaway upper bound never falls below the floor.
  - `app/session.hpp`: one contract paragraph in `runClientThread`'s `\detail`.
  - `tests/stress/stress_client.{hpp,cpp}`: `buildInput` calls `stampTicksAfterSnapshot`; same stamps as today.
  - Close issue 26-11-05-01 (file and its one code link).
- Out:
  - Local play's simulated-ping path (`runPhysicsThread`, `k_client_lead_ticks`, `session.cpp` l.1343-1352, 1447). It stamps from the in-process server's own present, `server.state().tick`, plus the one-way latency plus one tick. That is already the corrected condition, so it is not touched.
  - Steering the lead by the late counter (issue 26-07-06-00 item (b)).
  - The redundancy count (8), the ping cadence (500 ms), the EWMA weight, `k_lead_margin_ticks`, `k_lead_cap_ticks`, `k_initial_lead_ticks`.
  - Any wire, snapshot or kernel change.
  - `GameServer::lateControlsDropped` semantics. It also counts redundant copies of inputs that already arrived; see "Current state" and the follow-ups.

## Current state

At `main` 338363f.

- `src/unbound/client/input_lead.hpp`, target `//src/unbound/client:input_lead`, deps `//unbound/kinematics:tuning`:
  - `k_initial_lead_ticks = 6`, `k_lead_margin_ticks = 2`, `k_min_lead_ticks = 2`, `k_lead_cap_ticks = 20`;
  - `nextRttEwmaNs(ewma_ns, sample_ns)`;
  - `inputLeadTicks(ewma_ns)`: `k_initial_lead_ticks` while `ewma_ns < 0`, else `(int64(ewma_ns) / 2 + k_physics_tick_ns - 1) / k_physics_tick_ns + k_lead_margin_ticks` clamped to `[k_min_lead_ticks, k_lead_cap_ticks]`.
  - Tests: `input_lead_test.cc`, suites `NextRttEwmaNs`, `InputLeadTicks`.
- `src/unbound/app/session.cpp`, `runClientThread`:
  - l.2701 `// ISSUE 26-11-05-01 ...`, then the comment l.2702-2709;
  - l.2710 `constexpr std::int64_t k_max_lead_ticks = 30;`;
  - l.2713 `std::int64_t lead_ticks = k_initial_lead_ticks;`;
  - l.2716 `target_ns = toNanos(client->tick()) + lead_ticks * k_tick_ns;`;
  - in `apply_authoritative` l.2817-2821: `target_ns = std::clamp(target_ns, snapshot_ns + lead_ticks * k_tick_ns, snapshot_ns + k_max_lead_ticks * k_tick_ns);`;
  - at an adopted k_welcome l.2999: `target_ns = world_ns + lead_ticks * k_tick_ns;`;
  - at k_pong l.3141-3142: `rtt_ewma_ns = nextRttEwmaNs(...)`; `lead_ticks = inputLeadTicks(rtt_ewma_ns);`;
  - predict loop l.3425-3428: `target_ns += k_tick_ns;`, then up to `k_max_predict_steps_per_loop = 4` predicted steps while `client->tick() < target_ns`. Each predicted step's controls carry the tick it produces (`GameClient::predict`). The last 8 (`k_input_redundancy`, l.2740) go out in every `k_inputs` datagram.
- `tests/stress/stress_client.cpp` l.51-60 (`buildInput`): `in.controls.tick = tickFromNanos(m_server_tick_ns + (ticks_since_sync + snapshot_age_ticks + inputLeadTicks(m_rtt_ewma_ns)) * k_tick_ns)`, with `snapshot_age_ticks = m_rtt_ewma_ns < 0 ? 0 : (int64(m_rtt_ewma_ns) / 2 + k_tick_ns - 1) / k_tick_ns`. `k_tick_ns` there is `10'000'000` (l.20), equal to `k_physics_tick_ns`. Its header doc is `stress_client.hpp` l.136-139.
- Server side:
  - `GameServer::queueControls` (`game_server.cpp` l.674) drops and counts a tag at or before its current tick.
  - `GameServer::authoredInput` (l.752-767), called from `tick()` with `produced_ns` = the tick being produced, applies the queued controls tagged exactly `produced_ns`. Otherwise the agent coasts on its previous controls, whose `tick` is older.
  - `tick()` (l.806-821) builds `WorldInput::agent_inputs` parallel to `m_world.agents`. `GameHost::lastAppliedInput()` (`game_host.hpp` l.585-589) returns that WorldInput for the most recent `tick()`.
  - So after `host.tick()`, a joiner's controls were on time exactly when its entry's `controls.tick` equals `host.state().tick`.
- `lateControlsDropped()` counts every redundant copy whose tick has passed, on-time inputs' later copies included. With 8 copies per input and a correct lead of about 2 ticks, about 6 copies per input still count. The counter cannot tell a correct lead from a short one, so the probe below uses the applied tag instead.
- Evidence for the corrected rule: the stress-input-lead run (`docs/reports/2026-11-04-net-series.md` D9 and O4). Stress agents stamping from the snapshot tick plus `inputLeadTicks` stayed frozen at a 100 ms LinkConditioner ping; stamping by the rule above, they move. The session's own shortfall is from code reading. The smoke test below measures it before and after.
- Joined-client tests (`session_test.cc`, e.g. `JoinFunnelBypassRegressionTest.RemoteJoinerSpawnsOnTheLoadoutsDefaultSlotNotMelee` l.1381) build a `GameHost` on a `UdpChannel(0)` and run `runClientThread` against `127.0.0.1:localPort()`. The test thread pumps `host.poll()`/`host.tick()` and skips when loopback UDP is unavailable. `GameHost` takes a `Channel*` (`net/channel.hpp`: virtual `sendTo`, `broadcast`, `receive`, `disconnect`).
- STATUS.md "Netcode and prediction", reliable-stream bullet: "the session does not yet: issue 26-11-05-01".

## Design

The condition the rule must meet: an input stamped `T` from a snapshot of tick `S` reaches the host before it produces `T`. The snapshot arrives about `rtt/2` after the host produced `S`, and the input needs about `rtt/2` more. So `T - S` in time must be at least `rtt`, and the margin is what lies above that. The rule: `T - S = snapshotAgeTicks + inputLeadTicks = ceil(rtt/2) + ceil(rtt/2) + k_lead_margin_ticks` while the lead is below its cap. That is at least `rtt + k_lead_margin_ticks` ticks for a smoothed round trip up to `2 · (k_lead_cap_ticks − k_lead_margin_ticks)` ticks (360 ms), and at least `rtt` up to `2 · k_lead_cap_ticks` ticks (400 ms).

### `client:input_lead`

- `snapshotAgeTicks` holds the rounding that `inputLeadTicks` and the stress client both write out today. `inputLeadTicks` becomes `clamp(snapshotAgeTicks(e) + k_lead_margin_ticks, k_min_lead_ticks, k_lead_cap_ticks)` for `e >= 0`; its value is unchanged for every input.
- `stampTicksAfterSnapshot(e) = snapshotAgeTicks(e) + inputLeadTicks(e)`. It equals `k_initial_lead_ticks` while `e < 0`.
- No new constant; no new dep.

### Session (`runClientThread`)

- `lead_ticks` is renamed `stamp_ticks` and holds `stampTicksAfterSnapshot(rtt_ewma_ns)`:
  - initialised `stampTicksAfterSnapshot(-1.0)` (`== k_initial_lead_ticks`);
  - set after every RTT sample, at l.3142.
- Every use of `lead_ticks` at l.2716, 2820 and 2999 uses `stamp_ticks`.
- The resync becomes `target_ns = std::clamp(target_ns, snapshot_ns + stamp_ticks * k_tick_ns, snapshot_ns + std::max(stamp_ticks, k_max_lead_ticks) * k_tick_ns);`. Above about 280 ms round trip `stamp_ticks` exceeds 30, and `std::clamp` with a low bound above its high bound is undefined.
- The comment block l.2701-2709 is replaced by one comment, with the `ISSUE` line deleted: "The predicted tick, and so every input's stamp, leads the newest applied snapshot's tick by stampTicksAfterSnapshot(smoothed round trip) (client/input_lead.hpp): the snapshot is half a round trip old on arrival and the input needs the other half to reach the host before it produces its tick. Floored at each applied snapshot and set at each Welcome; bounded above by k_max_lead_ticks (or the stamp, when larger) against a stall or clock drift."
- `docs/issues/high-26-11-05-01-session-input-lead-short-by-one-way-trip.md` is deleted.

### Stress client

- `buildInput`: `in.controls.tick = tickFromNanos(m_server_tick_ns + (ticks_since_sync + stampTicksAfterSnapshot(m_rtt_ewma_ns)) * k_tick_ns);`. The local `snapshot_age_ticks` goes. The stamps are bit-identical to today's.
- `stress_client.hpp` l.136-139 becomes: "The next tick's controls. Stamped `m_server_tick_ns` (the newest snapshot) plus the ticks since that snapshot plus `stampTicksAfterSnapshot(m_rtt_ewma_ns)`."

### Effects a player sees

- On a joined client the predicted present moves about half a round trip further ahead of the newest snapshot. At 100 ms round trip, that is about 5 more ticks.
- Wanted: the own agent's keys, look and actions apply at the predicted tick, with no coasting, rubber-banding or late-applied actions.
- Cost: remotes are extrapolated (with their carried controls) about 5 ticks further, so a remote that changes direction is corrected a little more visibly, and the reconcile replays about 5 more ticks per snapshot.
- LAN (round trip under about 20 ms) changes by at most one tick.

### Public API sketch

```cpp
// src/unbound/client/input_lead.hpp  (additions; existing declarations unchanged)

/// \brief How old the newest server snapshot is when it arrives, in whole ticks: half the
///   smoothed round trip, rounded up. 0 while `ewma_ns < 0` (no sample yet), else
///   `(int64(ewma_ns) / 2 + k_physics_tick_ns - 1) / k_physics_tick_ns` (the integer half of
///   the truncated round trip, rounded up to whole ticks). Not capped. Pure.
/// \pre `ewma_ns` is finite and at most 1e18.
/// \detail Non-decreasing in `ewma_ns`. For a whole number k of ticks, `ewma_ns = 2·k·tick`
///   gives k, and `2·k·tick + 2` (ns) gives k + 1.
[[nodiscard]] std::int64_t snapshotAgeTicks(double ewma_ns);

/// \brief How many ticks ahead of the newest received snapshot's tick a networked client stamps
///   its inputs: `snapshotAgeTicks(ewma_ns) + inputLeadTicks(ewma_ns)`; `k_initial_lead_ticks`
///   while `ewma_ns < 0`. Pure.
/// \pre `ewma_ns` is finite and at most 1e18.
/// \detail The condition it serves: the server applies controls stamped T only when they arrive
///   before it produces T. The snapshot is about half a round trip old on arrival and the input
///   needs about the other half, so the stamp must lead the snapshot's tick by the whole round
///   trip. Let `r = 2 · (int64(ewma_ns) / 2)`, the round trip truncated to whole, even ns. For
///   `0 <= ewma_ns <= 2·(k_lead_cap_ticks − k_lead_margin_ticks)` ticks, the result times
///   `k_physics_tick_ns` is at least `r + k_lead_margin_ticks · k_physics_tick_ns`. Up to
///   `2·k_lead_cap_ticks` ticks it is still at least `r`. Above that it falls short of the round
///   trip, the regime `k_lead_cap_ticks` calls a broken link. Non-decreasing in `ewma_ns`.
[[nodiscard]] std::int64_t stampTicksAfterSnapshot(double ewma_ns);

/// (changed doc only) \brief ... otherwise `snapshotAgeTicks(ewma_ns) + k_lead_margin_ticks`,
///   clamped to [k_min_lead_ticks, k_lead_cap_ticks]. Pure.  -- values unchanged
[[nodiscard]] std::int64_t inputLeadTicks(double ewma_ns);
```

Added to `runClientThread`'s `\detail` in `src/unbound/app/session.hpp`, after the hit-marker sentence:

```cpp
///   Every predicted tick's controls are stamped with the tick they produce, and the predicted
///   tick leads the newest applied snapshot's tick by `stampTicksAfterSnapshot(<the smoothed
///   round trip of the 500 ms pings>)` (client/input_lead.hpp), set at each adopted Welcome and
///   floored at each applied snapshot. So behind a link that adds half the round trip in each
///   direction, the host applies each tick's controls at that tick (`GameHost::lastAppliedInput`
///   carries them with `controls.tick` equal to the tick produced) once the first round-trip
///   sample has arrived and the predicted tick has caught up (at most 4 predicted steps per
///   iteration).
```

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `client/input_lead.hpp` | `//src/unbound/client:input_lead` | 38 (the 34 of `app:session`, the 3 stress targets, its own test) |
| `app/session.hpp` (doc only) | `//src/unbound/app:session` | 34 |
| `tests/stress/stress_client.hpp` (doc only) | `//tests/stress:stress_client` | 3 |

- Neither header is widely shared, so there is no separate step for them.
- Size: 7 files (`input_lead.hpp/.cpp`, `session.hpp/.cpp`, `stress_client.hpp/.cpp`, the issue file); modules `client`, `app`, `tests/stress`. Coder about 25 turns.
- Overlap with PLAN-session-split-0-package, which is running now: it changes one include line in `session.cpp`, a comment in `session.hpp` l.117-118, an include line in `session_test.cc`, and `tests/stress/BUILD.bazel` deps. This plan touches none of those lines. The second to merge rebases without conflict, or with a one-line one in `session_test.cc` if the tester's new test sits next to the include block.

### Derived data

- None: no wire or snapshot format change, no kernel hash change, no replay format change.
- Recorded replays carry the stamped controls, so a client recording now shows on-time stamps. Old recordings still play (format unchanged).

### Docs (orchestrator, on landing)

- STATUS.md "Netcode and prediction", reliable-stream bullet: the input lead sentence becomes "every networked client stamps `stampTicksAfterSnapshot` ticks past the newest snapshot (`client:input_lead`: half the smoothed round trip for the snapshot's age plus `ceil(rtt/2)` plus 2 ticks)". Drop "(the session does not yet: issue 26-11-05-01)".
- PLAYTEST.md: P-NET-34 below.

## Acceptance criteria

- `src/unbound/client/input_lead.hpp` declares `snapshotAgeTicks` and `stampTicksAfterSnapshot` with the Doxygen of the sketch. `input_lead.cpp` writes the half-round-trip rounding once, in `snapshotAgeTicks`, and `inputLeadTicks` calls it.
- The existing `input_lead_test.cc` passes with no change to any of its lines.
- `grep -n 'inputLeadTicks\|lead_ticks' src/unbound/app/session.cpp` prints nothing.
  - `stampTicksAfterSnapshot` is called where the RTT sample is taken and in the initialiser.
  - The resync's high bound is `std::max(stamp_ticks, k_max_lead_ticks)` ticks after the snapshot.
- `grep -n 'snapshot_age_ticks\|inputLeadTicks' tests/stress/stress_client.cpp` prints nothing; `buildInput` calls `stampTicksAfterSnapshot`.
- `runClientThread`'s `\detail` in `session.hpp` contains the paragraph of the sketch.
- `docs/issues/high-26-11-05-01-session-input-lead-short-by-one-way-trip.md` does not exist, and `grep -rn '26-11-05-01' src tests tools scripts` prints nothing.
- The tester's smoke test (Test contract) passes. Its commit message gives the on-time fraction measured with the parent commit's `session.cpp` and with this branch's: expected near 0 before, at least 0.8 after.
- `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`tick` below is `k_physics_tick_ns`. Assert relations, not the values of the constants.

- `snapshotAgeTicks(e)`:
  - `e < 0` (e.g. -1.0) gives 0.
  - `e = 0` gives 0.
  - For one whole k ≥ 1: `e = 2·k·tick` gives k, and `e = 2·k·tick + 2` gives k + 1.
  - Non-decreasing over a sweep of `e` from 0 to `2·(k_lead_cap_ticks + 5)` ticks in 1 ms steps. The function is not capped, so the sweep's end is above the lead cap.
- `inputLeadTicks(e)`: for `e >= 0` over the same sweep, it equals `std::clamp(snapshotAgeTicks(e) + k_lead_margin_ticks, k_min_lead_ticks, k_lead_cap_ticks)`. Its existing tests stay.
- `stampTicksAfterSnapshot(e)`:
  - `e < 0` gives `k_initial_lead_ticks`.
  - It equals `snapshotAgeTicks(e) + inputLeadTicks(e)` over the sweep.
  - The condition: for every `e` in the sweep up to and including `2·(k_lead_cap_ticks − k_lead_margin_ticks)·tick`, `result · tick >= e + k_lead_margin_ticks · tick`. The sweep's values are whole even nanoseconds, so `r = e`.
  - For every `e` up to and including `2·k_lead_cap_ticks·tick`, `result · tick >= e`.
  - One odd value, `e = 2·k·tick + 1` for one whole k ≥ 1, gives `result · tick >= (e − 1) + k_lead_margin_ticks · tick`. This is the truncation the `\detail` states, not a defect.
  - At `e = 2·(k_lead_cap_ticks + 1)·tick`, `result · tick < e` (the documented broken-link regime).
  - Non-decreasing over the sweep.
- Preconditions: NaN, infinities and values above 1e18 are undefined; do not test them.
- Smoke (in `src/unbound/app/session_test.cc`, the joined-client test pattern; skip when loopback UDP is unavailable):
  - The host's link is the test's own delaying `Channel`. It wraps a `UdpChannel(0)`, holds every received datagram for 50 ms before `receive()` returns it, and holds every `sendTo`/`broadcast` for 50 ms before passing it on (released by a flush the test calls each host iteration).
  - A `GameHost` on a flat map with an empty initial world (so the joiner is `agents[0]`, as in the existing joiner tests).
  - `runClientThread` connecting to the inner channel's port, with a `RespawnRequest` published up front so it spawns. Default input.
  - The test thread runs the host at one `poll()` + `tick()` + flush per 10 ms of wall time (sleep_until pacing, never faster).
  - Once the joiner has a body, wait 1 s. Then over the next 200 host ticks, count the ticks after which `host.lastAppliedInput()->agent_inputs[0].controls.tick == host.state().tick`.
  - Assert the count is at least 0.8 of 200. The bound is an engineering choice: the rule's margin is about 2 ticks over this link, and the old rule's stamps land about 3 ticks late, so near 0.
  - Record in the commit message the fraction with the parent commit's `session.cpp` and with this branch's.
- Do not test:
  - the values of `k_lead_margin_ticks`, `k_lead_cap_ticks`, `k_initial_lead_ticks`, `k_max_lead_ticks`;
  - the session's `target_ns`;
  - `lateControlsDropped()` (it counts redundant copies of inputs that arrived on time);
  - the stress client's stamps (no public seam; the code review covers the one-line change).

## Playtest steps

- P-NET-34 A joined client's keys behind a real round trip (unphotographed: needs a networked join). Machine A runs `./play --host` on `drop`; machine B runs `./play --connect <A's address>` over the Internet with an 80 ms or larger round trip (the HUD ping shows it). If only a LAN is available, add the delay with `tc qdisc add dev <if> root netem delay 50ms` on one machine. On B: run, strafe, jet, jump and dash for a minute, fire the disc launcher at a wall while moving, and switch weapons. Then watch A's agent run past while A changes direction.
  - Correct: B's own agent answers every key at once with no snap-back. Shots leave from where B's agent is. Weapon switches and dashes happen when pressed. A's agent moves smoothly, with occasional small corrections when A turns sharply.
  - Wrong: B's agent ignores keys for a moment, then snaps (rubber-banding). Jumps or dashes come late or not at all. Shots are refused or appear from a stale position.
  - Over-corrected: A's agent visibly overshoots each of A's turns by a long way and snaps back on every turn, which means remotes are extrapolated much further than half a round trip.

## Sequencing

1. `client/input_lead.{hpp,cpp}`: add `snapshotAgeTicks` and `stampTicksAfterSnapshot` with their Doxygen, and route `inputLeadTicks` through `snapshotAgeTicks` (doc as sketched). Builds; `input_lead_test` passes unchanged.
2. `tests/stress/stress_client.{hpp,cpp}`: `buildInput` calls `stampTicksAfterSnapshot`; header doc as in the Design. Builds.
3. `app/session.cpp`:
   - `stamp_ticks` replaces `lead_ticks` at the initialiser, Welcome, resync and pong;
   - the resync's high bound takes `std::max`;
   - the comment block is replaced and the `ISSUE` line deleted.
   - `app/session.hpp`: the `\detail` paragraph.
   - Delete the issue file.
   - Builds; `tools/run_tests.sh` passes.

Parallel runs:
- Runs alongside the step-split series (`physics/` only) and alongside PLAN-session-split-0-package (see Blast radius).
- It must merge before session-split plan 1 (developer decision).

## Out of scope / follow-ups

- `GameServer::lateControlsDropped` counts redundant copies of inputs that already arrived on time, so it cannot show a short lead (about 6 of 8 copies count either way). It would become the diagnostic its Doxygen promises if it counted only inputs that are never applied, i.e. ticks an authored agent coasts on older controls. Worth a small issue for the orchestrator to file when this lands; it is the signal 26-07-06-00 (b) would steer by.
- Local play's simulated-ping path keeps its own constant lead (`k_client_lead_ticks`). It is correct because it reads the in-process server's present. It would only need the shared rule if it ever stamped from a delivered snapshot.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (360 ms = 2·(20 − 2) ticks; 400 ms = 2·20 ticks; at 2·21 ticks: 21 + 20 = 41 < 42. At 100 ms: half 5 or 6 → stamp 12 to 14 ticks against a needed 10 to 12.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (The rule was probed by the stress-input-lead run; the session's before and after fractions are the smoke test's recorded measurement.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps. (P-NET-34 is the next free id; 26-11-05-01 exists.)
- [x] No new dependency edge violates MAP.md; no include cycle. (No new edge.)
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold. (No sim code touched.)
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
