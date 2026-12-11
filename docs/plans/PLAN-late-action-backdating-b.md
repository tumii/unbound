# PLAN-late-action-backdating-b: Late rounds judged against the produced worlds (server and client replay)

Status: ready
Pair: high
Backlog source: docs/reports/2026-12-11-netcode-feels-local.md (section 3, developer decision S2: "a late round is judged against where players were at each tick of its catch-up"; S4: no rewind of other players for presentation) plus the audit docs/reports/2026-12-10-netcode-16v16-audit.md (item N59, "late-round catch-up against history capsules")
Concept sources: guidance/unbound - netcode.csv row "hit-dection: based on uncertainties; preliminary by client but ground-truth is the server's state". No guidance/deviation-*.md touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

This is part b of two. Part a (`PLAN-late-action-backdating-a.md`, landed first) taught `stepWorld` to back-date a late action's impulses on its author and to judge a late round against `LateJudgeFrame`s it is given. This part gives it those frames: the server hands its recorded history, the client's reconciliation replay hands its own worlds, so both judge the same late action the same way.

## Goal

A late shot (its datagram reached the server after its tick) is today caught up without hitting anyone, so a hit the player saw land can pass through its target on the server. After this part the server judges every catch-up tick of a late round against the agents of the world it produced at that tick, so a late shot hits what it would have hit in time, with damage and knock at the applied tick; the client's replay of the same action judges it against its own worlds, so a correct prediction reconciles without a correction. This is the second half of the developer's rule "shots fired fire exactly when and where I press them". Remotes are not rewound for presentation.

## Scope

- In:
  1. `GameServer::tick` passes every recorded history entry (tick and agents) as `stepWorld`'s `late_frames`.
  2. `GameClient::applySnapshot` passes, to every replayed step whose action list holds a late action, the client's own worlds as `late_frames`: the predicted history before the call (the last `k_action_late_window_ticks - 1` ticks before the snapshot tick S), the replay's start world at S and every replayed tick before the step.
  3. Issue 26-11-19-11 closes (a late round's launch is now cleared from the author's body at the action's tick on the server and in the replay).
- Out (non-goals and follow-ups):
  - Any kernel change (part a), wire, snapshot, `WorldInput`, replay or serialization change.
  - Frames for the client's `predict()` (it never steps a late action) or for any other `stepWorld` caller (tools, bench, scene runner, route follow, model shot, session sounds keep none).
  - Making the client's pre-snapshot frames match the server's history: they are the client's own predicted ticks (see Design, residual).
  - Logging or counting late actions per agent.

## Current state

Read on current `main` for this plan; PLAN-own-reconcile, PLAN-own-shot-feedback, PLAN-correction-blending-b and part a land before this part and move the client lines below; find the code by the names given.

- `src/unbound/server/game_server.cpp` (`//src/unbound/server:game_server`): `GameServer::tick` (:971-1023) assembles the `WorldInput` (:976-993), calls `stepWorld(m_world, input, m_map, timing_out, &events, debug_out)` (:996), and records `m_history.record(m_world, input)` after the step (:1022), so during the call the history holds the worlds up to the previous tick. `queueActions` (:833-919): a late list (tick T already produced, lateness `L = state().tick - T < k_action_late_window_ticks`) is judged against the history at `T - 1` and `T` (:879-901) and scheduled for the next tick with `applied_at = m_world.tick + 1 tick` (:903, :911-914); `authoredInput` appends it after the tick's own actions (:943-948).
- `src/unbound/server/game_server.hpp`: `k_server_history_capacity = k_action_late_window_ticks + 1` (:48-54) with its reason ("the oldest readable entry is `state().tick - k_action_late_window_ticks ticks`"); `history()` (:832); `tick()` doc (:792-806); `queueActions` doc (:388-414). `src/unbound/sync/state_history.hpp:18-66`: `HistoryEntry { WorldState state; WorldInput input; }`, record-ordered iteration.
- Catch-up range: a late action of tick `T` applied at `P` is caught up over ticks `T .. P - 1` (part a). With `L <= k_action_late_window_ticks - 1` at queue time and `P = state().tick + 1`, `T >= P - k_action_late_window_ticks`, so every needed frame (`T .. P - 1`) is in the server's history (it holds `P - 21 .. P - 1`). No capacity change.
- `src/unbound/client/game_client.cpp` (`//src/unbound/client:game_client`), `applySnapshot` (on today's main :175-294; PLAN-own-reconcile rewrites it): logs pruned by S (:213-225), `in_flight` (no-verdict actions at/before S above `actions_received`, :226-234, passed late at S + 1, :255-257), applied-late actions passed at `applied_at` (:258-262), the replay loop calls `stepWorld(m_world, buildInput(...), *m_map, nullptr, &events)` (:266-267). After PLAN-own-reconcile it also passes `prejudged_agent = m_local_agent_id`, keeps a predicted history (`m_history`, private `PredictedFrame { tick, agents, projectiles }`, written after every predict and replayed step) and clears that history before the replay loop, appending each replayed step.
- `src/unbound/client/game_client.hpp`: `applySnapshot` doc (:114-164, rewritten by PLAN-own-reconcile).
- Tests that build the expected replay with plain `stepWorld` and may change with this part: `src/unbound/client/client_actions_test.cc` `ClientActionsTest.AnAppliedLateShotIsReplayedAtItsAppliedTick` (:156-190) and `AnActionAboveTheMarkerIsReplayedLateAtTheTickAfterTheSnapshot` (:249). If the late round meets the remote in their scenes, the expected chain must pass its own worlds as frames by the server rule; the coder updates the expected computation, never the assertion.
- Server tests that exercise late actions and should pass unchanged: `src/unbound/server/authored_agent_test.cc` `ALateActionWithinTheWindowIsAppliedNextTickWithAnAppliedLateVerdict` (:159), `ALateJumpOpenAtItsTickIsAppliedAfterTheAuthorLeftTheGround` (:276).
- Issue `docs/issues/low-26-11-19-11-*.md` ("A late round's launch is cleared from the produced tick's body"; done when a late round is cleared from the author's body at `action.tick`, with a test of a shooter that moved past a wall within the late window); its only code link is the `// ISSUE 26-11-19-11` line above the fire loop's `clearLaunchStart` in `src/unbound/physics/world_step.cpp` (:314 on today's main).
- Status: `docs/status/network.md` line 6 (late actions); the orchestrator records that late rounds are judged against the produced worlds.

## Design

Modules touched: server, client (logic and header docs); physics only for deleting one issue comment line. No new dependency edge: both targets already depend on `//src/unbound/physics:types` and `:sim` (client BUILD :14-15, server BUILD :28-29), which hold `late_action.hpp`.

### Server

- In `GameServer::tick`, right before `stepWorld`: build `std::vector<LateJudgeFrame> frames` with one `{entry.state.tick, entry.state.agents}` per `m_history` entry, in record order (at most `k_server_history_capacity`, 21), and pass it as `late_frames`, the call's last argument: `prejudged_agent = std::nullopt` before it, and PLAN-knock-tolerant-basis's `blind_windows` between them when that plan merged first (keep whatever that call passes today). The spans point into the history, which is not modified until the record after the step. Building 21 spans per tick costs nothing measurable; the kernel reads them only for late rounds.
- `resetWorld`, a map change and anything else that clears the history leaves fewer or no frames: those catch-up ticks are simply not judged (part a's fallback), never wrong.
- Thread: unchanged (the sim thread owns `GameServer`).

### Client

- In `applySnapshot`, decide `replays_late` before anything is cleared: true when some replayed step will be passed an action whose tick is before that step's produced tick, i.e. the in-flight list the replay passes (after PLAN-own-reconcile's rule that a local agent seeded from the history passes none) is non-empty and S + 1 is a replayed tick, or the replay passes an applied-late action at its `applied_at` in (S, now] (PLAN-own-reconcile's seeded-agent rule likewise leaves out those whose own tick is at or before S). Compute it from the same lists the replay loop passes, so the two cannot disagree. When false, nothing below happens (no copies on the common path).
- When `replays_late`: before the predicted history is cleared, copy out the agents of every predicted-history frame with a tick in `[S - (k_action_late_window_ticks - 1) ticks, S)` into a local `std::deque<std::pair<TickPoint, std::vector<PlayerState>>> judge` in tick order. Right before the replay loop (after the start world is complete: loadouts, overrides, seeded and uncovered agents), append `{S, m_world.agents}`; after each replayed step, append `{m_world.tick, m_world.agents}`. Each replayed step whose action list holds an action with `tick` before the produced tick gets `late_frames` = one `LateJudgeFrame` per `judge` entry (stepWorld ignores entries at or after its produced tick); every other step gets none.
- Range: a late action the replay passes has a tick at or after `S - (k_action_late_window_ticks - 1)` ticks (an in-flight action leaves the log once `S >= tick + k_action_late_window_ticks`; an applied-late one has `applied_at - tick <= k_action_late_window_ticks` and `applied_at > S`), so `judge` covers every catch-up tick the client has a world for.
- Residual (accepted, documented in the header): the frames before S are the client's own prediction, which already holds the action's in-time effects. This happens whenever a snapshot falls between the action's tick and its applied tick, which is common for a late action, but what differs is small: on the author, its own in-time jump, dash or recoil displacement over the ticks before S (at most `dv * lag`, a few centimetres to 18 cm), against which only a self-contact, self-blast or launch clearance is judged; on a target, the knock of a round that already hit it, which is in the frames only from the tick after that round's hit, when the round's catch-up has already ended there. Remote agents in those frames are the client's prediction of them, not the server's history. The replay's judgement then differs from the server's by that, and the first snapshot at or after the applied tick corrects it like any ego correction. Frames at and after S are the snapshot and the replay's own worlds, which never contain the late action before it is applied. A history miss (no predicted frames) leaves those ticks unjudged, like the server after a reset.

### Public API sketch

No new declaration. Doc changes only.

`src/unbound/server/game_server.hpp`, `tick()` gains:

```cpp
///   The step judges late actions against this server's own past: stepWorld receives as
///   `late_frames` every history entry (its tick and its world's agents), so a late round's
///   catch-up step at a tick the history holds is judged against the agents of the world this
///   server produced at that tick, and a late action's impulses are back-dated (see stepWorld).
```

and `k_server_history_capacity`'s `\detail` gains: "The same entries, `T` to `state().tick`, are the frames a late round's catch-up is judged against when the action is applied at the next tick."

`src/unbound/client/game_client.hpp`, `applySnapshot` gains:

```cpp
/// \detail Late judgement: every replayed step whose action list holds an action with a tick
///   before the step's produced tick (an in-flight action at S + 1, an applied-late action at its
///   `applied_at`) passes stepWorld's `late_frames`: the agents of the predicted history before
///   the call at every tick from `S - (k_action_late_window_ticks - 1)` ticks up to S (exclusive)
///   that it holds, the replay's start world at S, and the world of every replayed tick before
///   the step. Every other replayed step passes none. So the replay judges a late round and
///   back-dates a late impulse as the server does against its history; when the prediction was
///   exact (every frame equals the server's world at that tick) the replay reproduces the
///   server's world. Frames before S are the client's own prediction, which may already show the
///   action's in-time effect; the result then differs from the server's until a snapshot at or
///   after the applied tick.
```

### Blast radius

Measured with `bazel query 'rdeps(//..., <target>)' | wc -l` on current main:
- `//src/unbound/server:game_server` (`game_server.hpp`, doc lines only): 113.
- `//src/unbound/client:game_client` (`game_client.hpp`, doc lines only): 33.

Neither header is tree-wide; both edits are comments and go in the same commits as their `.cpp` changes. Expected size: 4 production files (game_server.hpp/.cpp, game_client.hpp/.cpp) plus one comment line in `world_step.cpp` and the issue file deletion; two modules (server, client) plus that line; about 40-60 coder turns.

### Derived data

- Kernel identity hash: unchanged (no physics code changes; the scenario steps no late action and passes no frames). `git diff main -- src/unbound/physics/kernel_identity_test.cc unbound/common/game_version.hpp` stays empty.
- Snapshot format, wire, `WorldInput`, server history contents and capacity, replay format: unchanged.
- Pinned tests: the two client tests named in Current state may need their expected chains to pass frames; nothing else.

## Acceptance criteria

- `GameServer::tick` passes one `LateJudgeFrame` per history entry, in record order, to `stepWorld`; no other server path changes.
- Server, late jump: two servers from the same world and inputs, one receiving an author's jump before its tick and one receiving it L ticks late (L in {3, 10}): at the applied tick the late server's author position lies within `0.1 * |dv| * L * k_physics_tick + 5 mm` of the in-time server's (dv the in-time jump's velocity gain).
- Server, late shot: an author fires at a target that crosses the line of fire; one server receives the shot in time, a twin receives it late with L such that at the applied tick the live target stands more than two capsule radii off the round's straight path: the twin's target takes a `DamageEvent` from the author at the applied tick (its armour plus shield at that tick below a third server's that never got the shot), and the in-time server's target is hit too.
- Server, launch clearance: a late shot by an author who moved past a wall between the shot's tick and the applied tick starts where the in-time server's round started (same round position at the applied tick on both servers).
- Client: with a late action in the replay, `applySnapshot` passes the frames described; a replay with no late action calls `stepWorld` without frames (results byte-identical to before this part).
- Client, exact prediction: for a lone author (late jump) and for an author whose late shot hits a remote that stands still (prediction exact), after `applyVerdicts` with `k_applied_late` and `applySnapshot` of a snapshot at a tick before the action's own tick (so no frame comes from the prediction), `state()` is byte-identical (`serializeWorldState`) to the world the server rule produces (the same chain stepped with `stepWorld` and its own worlds as frames).
- `docs/issues/low-26-11-19-11-*.md` and the `// ISSUE 26-11-19-11` line in `world_step.cpp` are gone.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass; `bazel test //src/unbound/physics:kernel_identity_test` passes untouched.

## Test contract

- `GameServer` (`src/unbound/server/authored_agent_test.cc`, its `Rig`/`Author` helpers): classes: late jump L in {3, 10} against an in-time twin (bound above); late direct shot on a crossing target against an in-time twin and a no-shot twin; a late shot whose catch-up meets nobody behaves as before (the existing late-shot tests pass unchanged); a late shot after `resetWorld` cleared the history (no frames) still applies (`k_applied_late`, round present) without judging the catch-up; launch clearance after the author moved past a wall. Observable: `state()` agents (position, armour, shield, velocity), `hasRound`, verdicts.
- `GameClient` (`src/unbound/client/client_actions_test.cc`): classes: applied-late jump of a lone author (byte equality with the server-rule chain); applied-late shot hitting a still remote, snapshot before the shot's tick (byte equality, remote damaged); in-flight late shot (seq above the marker) replayed at S + 1: its catch-up ticks before S are judged against the client's predicted worlds at those ticks (byte equality with a chain stepped from S whose frames before S are those predicted worlds); replay without late actions unchanged (existing `APerfectPredictionWithActionsReconcilesAsANoOp` and lean/partial tests pass).
- Smoke scenario: `GameServer` plus `GameClient` as the app drives them: the client predicts a shot at a still remote and keeps predicting; the server ticks past the shot's tick before `queueActions` receives it (L = 5) and applies it late; the client applies the verdict and the server's world at the tick before the shot's tick (so every catch-up frame is the snapshot or a replayed world, none from the prediction that already hit in time), then later the server's world at a tick after the applied tick. The second apply is a no-op correction: `state()` before and after it are byte-identical, and the remote is damaged in both.
- Must not be tested: damage amounts, push magnitudes, exact frame counts passed per step (only their effect), any call-twice determinism.

## Playtest steps

- P-NET-78 Late hits under jitter. One machine: `sudo tc qdisc add dev lo root netem delay 40ms 30ms distribution normal` (remove with `sudo tc qdisc del dev lo root`). Terminal 1: `./play --host` with `bots = 3` and `bot_team = 2` in the server config. Terminal 2: `./play --connect 127.0.0.1`, join team 1, medium suit with a disc launcher and a chaingun. For one minute each, with and without the `tc` rule: direct-hit discs and chaingun bursts at bots crossing at 10-20 m.
  - Correct: with the jitter on, a hit you see land (the local thump) is followed by the server's confirmation (the pling) about as often as with the jitter off, and the struck bot is knocked where you saw the hit.
  - Wrong: with the jitter on, clearly more thumps go unconfirmed (several per minute more), or a bot you saw hit is knocked a moment later from somewhere else.
  - Over-corrected: with the jitter on you get plings for shots that visibly passed a bot with no thump, more often than with it off.

Supersedes no existing step.

## Sequencing

1. Server: frames from the history in `GameServer::tick`; `game_server.hpp` doc lines.
2. Client: `replays_late`, the `judge` frames and the per-step `late_frames` in `applySnapshot`; `game_client.hpp` doc paragraph.
3. Close issue 26-11-19-11 (delete the issue file and the `// ISSUE 26-11-19-11` line in `world_step.cpp`).

Steps 1 and 2 are independent. Runs after part a and after PLAN-own-reconcile, PLAN-own-shot-feedback and PLAN-correction-blending-b have merged (all edit `game_client.hpp`/`.cpp`). Not in parallel with PLAN-remote-rounds-prediction (it also extends `applySnapshot`) or PLAN-knock-tolerant-basis (it also changes `GameServer::tick`'s `stepWorld` call); whichever merges second rebases on the other. Disjoint from PLAN-net-adaptive-resend-{a,b,c} and PLAN-provisional-hit-marker except that adaptive-resend-b edits `game_host`, not `game_server`: may run in parallel with those.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (doc additions to existing functions only).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none: the frame range follows from the late window arithmetic).
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist (P-NET-78 follows part a's P-NET-77; the uncommitted plans use ids up to P-NET-76); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (the kernel stays pure in its arguments; the frames are inputs).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
