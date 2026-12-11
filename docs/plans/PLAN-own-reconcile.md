# PLAN-own-reconcile: Reconcile keeps own rounds, own blasts and remotes consistent across lean and partial snapshots

Status: ready
Pair: high
Backlog source: docs/reports/2026-12-10-netcode-16v16-audit.md (rows 31 and 32, N51 and N64) plus the netcode feels-local work (developer: "local feel must be ping independent: shots fired fire exactly when and where I press them; late external forces are fine and may be blended toward the truth. Anything fixable losslessly is auto-go.")
Concept sources: guidance/unbound - netcode.csv rows "(user): local filter gets updated continuously with local input and as often as possible by server data", "hit-dection: based on uncertainties; preliminary by client but ground-truth is the server's state", "movement: no instantanious movement (warping) possible due to approach". No guidance/deviation-*.md touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On a joined client, a snapshot that agrees with the prediction must change nothing: today three of every four snapshots (lean) and every partial tick replay without the rounds in flight at the snapshot tick, so an own disc jump loses its push for one snapshot and snaps back, and a remote an own round killed comes back to life for one snapshot. The client replay also re-judges the player's own shots against the corrected body and drops shots the server keeps; an own round the server ended keeps flying until the next full snapshot; and a refused placement stays until the next snapshot. After this plan the local feel no longer depends on ping in these cases (TARGET: deterministic prediction, server-authoritative netcode with a zero-ping feel for own actions): only the server's verdict refuses an own action, and only the server's word ends an own round early.

## Scope

- In:
  1. Client replay never refuses the local agent's own logged actions on launch-basis plausibility (`k_implausible_origin`, `k_implausible_velocity`); the projectile-id check and every gate stay; the server path is untouched (audit item NEW-C part (b)).
  2. A predicted history in `GameClient`: per predicted or replayed tick, that tick's agents and projectiles. A lean or incomplete `applySnapshot` seeds the replay's rounds from the history at the snapshot tick S (minus flag rounds of flags the snapshot does not show flying and minus the rounds of actions the replay re-applies), rebuilds the round of any flying flag the seed lacks, and keeps the replayed rounds; the history is rewritten with the replayed ticks. Without an entry for S the call keeps today's behaviour (N51, audit #31).
  3. `k_rejected` verdicts also purge the action's rounds from the history (a rejected round never comes back) and erase the action's predicted placement at once (issue 26-07-03-02).
  4. `GameClient::endOwnRound`: the session calls it for every own `k_explosion` and `k_despawn` event; the round leaves every predicted world after the end tick (state(), the history, every later predicted and replayed step) up to a snapshot at or after the end tick (audit NEW-E).
  5. On an incomplete tick, agents the tick lacks join the replay from the history at S, in the history's (server) order, and keep their replayed state and presentation (audit #32a); issue 26-11-04-10 closes.
- Out (non-goals and follow-ups):
  - Server-side lead-aware tolerances and re-basing refused shots (NEW-C (a) and (c), developer sign-off pending). `judgeBasis`, its tolerances and `checkAuthoredActions` stay as they are.
  - Own explosion sound and visual leads (NEW-A, NEW-B), the correction smoother threshold (NEW-D), remote rounds in prediction (#30), pinning the own record into part 0 (#32b, wire), a reconcile profile scope or a cheaper replay (#29).
  - The session's rule that an incomplete tick lacking the own agent is held back (`lacks_own_agent`, `client_session.cpp:980-983`) stays; only its comment changes (step 5).
  - `local_session.cpp`'s simulated-ping `GameClient` gets the history and the replay marker through `GameClient` automatically; it is not wired to `endOwnRound`.
  - Restoring a turret that a refused protector-turret placement destroyed in prediction (it comes back with the next snapshot).
  - Any change to the wire, the snapshot format, `WorldState`/`PlayerState`/`ProjectileState`/`AgentInput` fields, or serialization.

## Current state

Read on current `main` for this plan.

- `src/unbound/client/game_client.hpp` / `.cpp` (`//src/unbound/client:game_client`):
  - `predict` (cpp:80-120) steps `m_world` in DECIDE mode for the local agent (cpp:88-91), logs performed local actions with seqs (cpp:95-101), the input log (cpp:114-118). Header doc hpp:81-99 carries `\todo ISSUE 26-07-03-02` (hpp:97).
  - `applyVerdicts` (cpp:126-148): `k_applied_late` sets `applied_at`; `k_rejected` erases the action and removes its id range (`roundsSpawnedBy` of the local agent's current state, or 1) from `m_world.projectiles` only (cpp:136-146). Header hpp:104-112 says a refused placement stays until the next snapshot.
  - `applySnapshot` (cpp:176-294): `!complete` forces `full = false` (cpp:178); uncovered agents = agents of the pre-call world absent from `authoritative` (cpp:179-188), their presentation saved (cpp:189-193); on `!full` the predicted projectiles and explosions are moved out (cpp:194-200); `m_world = authoritative` (cpp:201); logs pruned (cpp:217-225); `in_flight` = no-verdict actions at/before S with seq above `actions_received` (cpp:226-234); correction fold (cpp:235); `foldAuthoritativeChanges` (cpp:236-240); uncovered agents appended at the END in their present-tick state (cpp:241-246, `ISSUE 26-11-04-10` at cpp:243); flag rounds rebuilt unless in the authoritative or saved lists (cpp:247-248); replay (cpp:249-271) through `stepWorld` (cpp:266-267), with the local agent's actions passed as an authored list; uncovered agents and presentation put back (cpp:272-284); on `!full` the replayed rounds are thrown away and the pre-call list restored plus rebuilt flags (cpp:285-293). Header contract hpp:114-164.
  - `rebuildMissingFlagProjectiles` (cpp:296-315), private, hpp:255-259. `LoggedAction` hpp:307-311. Members hpp:278-316.
- Client re-judge: the replay's authored list goes `stepWorld` -> `stepAuthored` (`src/unbound/physics/world_step.cpp:218-228`, call at :224) -> `judgeBasis` for every in-time spawn (`src/unbound/physics/action_gate.cpp:149-150`), with the 2 m / 20 m/s tolerances (`action_gate.hpp:32-38`). Today a full-snapshot replay therefore deletes own in-time rounds the server accepts after an unpredicted knock, and the lean restore (cpp:285-291) only hides it on lean ticks. `ownsFreshIds` (action_gate.cpp:109-112, applied at :151-155) is the projectile-id check. `stepAuthored` is declared at `action_gate.hpp:221-250`, `checkAuthoredActions` at :252-275 (cpp:174-196, the server's late-action judge, called from `server/game_server.cpp:900`). `stepWorld` is declared at `src/unbound/physics/world_state.hpp:270-272`, defined at `world_step.cpp:155-157`.
- Placements: `world_step.cpp:363-404` mints a placed deployable from `next.next_deployable_id` in the agent pass (blocked placements mint none, :372-378; a protector placement zeroes the owner's other protector, :380-392); hover-mine conversions mint later in the same step (:565-577, `mine_hovers` true). `DeployableState` has no placement tick (`unbound/state/deployable.hpp:18-131`).
- Events: `DespawnEvent`/`ExplosionEvent` carry `tick` = the produced tick E of the server step that flagged the round `should_despawn` (`world_step.cpp:572`, :648, :658). The world at E still holds the flagged round (its impact frame); the carry-forward of the step producing E + 1 drops it (`world_step.cpp:276-283`), so E + 1 is the first world without it. A mine blast's `projectile_id` is `deployableProjectileId(...)` (:715-717), never an own round id; a hover-mine conversion also emits a `DespawnEvent` for the settled round (:569-576).
- Flags: a flying flag's projectile has id `flagProjectileId(i, launches)` (`unbound/game/flag.hpp:39`), weapon `k_flag_throw` and the launcher as `spawn.owner`; the launcher cannot catch it until `k_flag_owner_catch_grace_ns` after its `spawn_timestamp` (`flag_step.cpp:39-47`, `flag_step.hpp`). `advanceFlags` erases every `k_flag_throw` projectile that is not the projectile of a `k_flying` flag. `rebuildMissingFlagProjectiles` builds a round with owner UINT64_MAX and `spawn_timestamp` = the world's tick, so a rebuilt round of a flag the local agent threw is catchable by it at once. Own-round ids are `(agent_id << 32) | spawn count` and the server keeps the count across lives (`game_server.cpp:677-682`), so an id never repeats for one agent.
- Session: `src/unbound/session/client_session.cpp` feeds `k_game_events` only to the reconstructor, the explosion feed and sounds (:892-911); verdicts at :934-938; `apply_authoritative` :552-580; the newest-tick apply with the `lacks_own_agent` hold-back and its comment at :968-983; `// ISSUE 26-07-03-02 ...` at :1166; input log capacity 256 (:196).
- Issues: `docs/issues/low-26-07-03-02-client-prediction-own-actions.md` (only item (b): refused placement stays) closes. `docs/issues/low-26-11-04-10-partial-tick-replay-approximation.md` closes: its first "done when" ("uncovered agents replay from a state at the snapshot tick, for example a short history of predicted states per tick") is exactly item 5; the remaining fallback (no history entry at S) only occurs when the client has not predicted through S or S is more than the history capacity back, and is a documented contract case, not an approximation of a normal tick. Its other half (own record in part 0) is #32b's wire plan.
- Status: `docs/status/network.md` line 7 describes the partial apply and names the issue (orchestrator updates it).
- Tests that pin today's contract and change with it (coder rewrites them to the new contract, keeping intent, and lists them): in `src/unbound/client/game_client_test.cc` the `GameClientPartialSnapshotTest` cases `AnUncoveredRemoteKilledInTheReplayIsPutBackLast` (:1152, relies on the partial snapshot's own rounds being replayed and the remote put back last), `AnUncoveredShootingLocalAgentEndsAsBeforeTheCall` (:1187), `AnUncoveredRemoteKeepsItsPresentationEntry` (:1125), `AnIncompleteFullSnapshotKeepsThePredictedRounds` (:1026), `AnUncoveredRemoteStaysAsBeforeAndCoveredAgentsReconcile` (:961), `AnUncoveredLocalAgentStaysAsBeforeAndARemoteReconciles` (:985), `WithNoTickToReplayUncoveredAgentsStayAsBefore` (:1005); possibly `LeanSnapshot*` (:369-547), `src/unbound/client/remote_thrown_flag_test.cc` (a flying flag's round is kept from the history when its id matches, rebuilt otherwise; :127 and :158 should still hold) and `src/unbound/client/carried_remote_test.cc` `AnUncoveredRemoteKeepsItsStateAndNextStepsOnItsHeldLevels` (:283; its prediction is exact, so it should still hold). Tests that apply snapshots to a client that never predicted (`server/snapshot_parts_test.cc:333`, `client/client_actions_test.cc:317-352`) take the history-miss path and are unchanged.

## Design

Modules touched: physics (marker only), client (all logic), session (wiring and comments). No new module edge: client already depends on physics and game, session on client (MAP.md, `scripts/dependency_rules.txt:20-22`); the only new target dep is `//src/unbound/client:game_client` -> `//unbound/game:flag` (for `flagProjectileId`).

### Physics: a client-only replay marker

- `stepAuthored` gains a trailing `bool judge_basis = true`. False skips `judgeBasis` for in-time spawns (`action_gate.cpp:149-150`); `ownsFreshIds`, `roundsSpawnedBy` bookkeeping and the step's own gates are unchanged. `checkAuthoredActions` keeps calling it with the default.
- `stepWorld` gains a trailing `std::optional<std::uint64_t> prejudged_agent = std::nullopt`. In the agent loop (`world_step.cpp:221-228`) the authored branch passes `judge_basis = !(prejudged_agent && *prejudged_agent == prev.agents[i].spawn.agent_id)`. Nothing else reads it. It is not part of `WorldInput`, so `serializeWorldInput`, replays and the server history never see it.
- Only `GameClient::applySnapshot`'s replay passes it (the local agent id). The server, host, kernel identity test, replays and every other caller keep the default, so their results are bit-identical.
- `world_state.hpp` gains `#include <optional>` (it includes only `<cstdint>` and `<vector>` today). No caller takes the address of `stepWorld` or `stepAuthored` (checked by grep), so the defaulted trailing parameters compile everywhere unchanged.

### Client: predicted history

- Private `struct PredictedFrame { TickPoint tick; std::vector<PlayerState> agents; std::vector<ProjectileState> projectiles; };` and `std::deque<PredictedFrame> m_history;` capacity `m_log_capacity` (the constructor's `input_log_capacity`, 256 in the session), oldest dropped first. Empty at construction.
- Written after every `predict()` step (after `m_world = next`, cpp:91, and the ended-round removal below) and after every replayed step of `applySnapshot` (after the ended-round removal), as `{m_world.tick, m_world.agents, m_world.projectiles}`. When the history is full, reuse the dropped front frame's vectors (copy-assign into them) so steady state allocates nothing; this is a cost choice, not a contract.
- `applySnapshot`: look up the frame with `tick == S` before changing anything (copy it out). Clear `m_history` before the replay loop; each replayed step appends. So after the call the history is exactly the replayed ticks (S, now]. Exception: a lean or incomplete call with no frame for S (a "history miss") clears the history after the call, because the restored pre-call rounds and the replayed ones disagree; the next lean or incomplete calls then also miss until `predict()` has written their S, and a full snapshot always works. A history miss can only happen when no predict() since construction (or since the last miss) reached S (S after the client's tick included: then nothing is replayed, as today), or S lies more than `input_log_capacity` ticks back. Snapshot ticks only grow (`client_session.cpp:559` drops a tick at or below the last applied one), so after a hit the next snapshot's S lies in the rewritten (S, now] and hits again.
- Memory: at 32 agents a frame is tens of KB; in steady state the history holds about stamp + 5 ticks (under 40); the cap bounds a stall at 256 frames. Engineering choice; no CSV row.

### Client: lean and incomplete applies (`!full` after `!complete` forces it)

With a history hit (frame F at S):
1. Start world: `m_world = authoritative`, loadouts, overrides (as today, cpp:201-208).
2. Incomplete only: every agent of `F.agents` whose id `authoritative` lacks is "uncovered (seeded)". Insert each, in `F.agents` order, right after the nearest agent that precedes it in `F.agents` and is already in `m_world.agents`, or at the front when none is. Agents of the pre-call `m_world` that neither `authoritative` nor `F` holds are "uncovered (kept)": today's path (appended after the correction fold, put back after the replay, presentation restored).
3. Correction fold (cpp:235) runs after step 2, so seeded agents are folded from their pre-call presentation entry over the correction exactly like covered agents; `foldAuthoritativeChanges` is unchanged (covered agents only).
4. Rounds: `m_world.projectiles = F.projectiles` minus (a) every `k_flag_throw` round whose id is not `flagProjectileId(i, flags[i].live.launches)` of a flag `i` that is `k_flying` in `authoritative`, and minus (b) every round whose id lies in `[first_projectile_id, first_projectile_id + n)` of a "re-applied action". `authoritative.projectiles` is not used on this path. Then `rebuildMissingFlagProjectiles(&m_world, {})` adds the round of every k_flying flag the seed lacks.
   - Flags: a seeded flag round whose id matches a flying flag of the snapshot is the same flight (same flag, same launch count) and keeps its true owner and `spawn_timestamp`; rebuilding it instead would give it owner UINT64_MAX and restart its timestamp, so on every lean tick the local thrower could catch its own just-thrown flag back in prediction (a snap into the hands, undone by the next full snapshot). A seeded round of a flag the snapshot shows caught, dropped or returned (or relaunched, other id) is dropped, so no ghost flag is replayed. This is today's lean rule (preserved round kept, missing one rebuilt) applied to the history at S. `game_client.cpp` includes `unbound/game/flag.hpp` and `//src/unbound/client:game_client` gains the dep `//unbound/game:flag` (client -> game is allowed, `scripts/dependency_rules.txt:20`; the target already depends on `//unbound/game:match_phase`).
   - Re-applied actions are exactly the logged actions the replay loop below passes to a step: no-verdict actions with tick > S (at their tick); when the input log holds S + 1, the in-flight ones (no verdict, tick at/before S, seq above `actions_received`); applied-late ones whose `applied_at` is a tick the input log holds (in (S, now]). When the local agent was seeded from F in step 2 (uncovered), its state at S already performed every logged action at/before S, so the in-flight list is empty and applied-late actions whose own tick is at/before S are not passed either (they would be applied twice and refused as `k_bad_projectile_id`). When the start world holds no local agent at all, the replay spawns nothing for it and nothing is removed. An action the replay does not pass keeps its seeded rounds (for example S == now: no replay step, so an in-flight action's rounds stay seeded and the next snapshot re-applies it).
   - `n` (the own-round count, one private helper shared with `applyVerdicts`): 0 when `first_projectile_id == 0`; 1 for a `k_arm_throw` (a nonzero id means exactly one thrown round; `roundsSpawnedBy` of the current arm item would give 0 after the thrower picked up a flag); for a `k_fire`, `weapon::describe(loadout.weapons[action.slot]).firing.pellets` of the local agent's loadout: its body's in the start world (the remembered loadout after `applyLoadouts`), else its remembered loadout (`m_loadouts`), else 1. Multi-pellet weapons exist (`weapons.hpp:131` 8 pellets, :449 7), so "1 when there is no body" would leave 7 duplicate ids.
5. Replay (cpp:249-271), with `prejudged_agent = m_local_agent_id`, the ended-round removal and the history append after each step; with a seeded local agent, the in-flight and tick-at/before-S applied-late actions are left out as said in step 4.
6. After the replay: projectiles stay as replayed; explosions = the pre-call explosions (the sim reads only same-tick explosions, `grapple_step.cpp:860`, so this only keeps the uninterrupted list); seeded agents stay as replayed, state and presentation (one the replay kills is gone); kept agents are put back as today.

With a history miss: today's code path unchanged (cpp:179-293), plus the replay marker and the ended-round removal in the replay, then `m_history.clear()`.

Full and complete applies: unchanged except the replay marker, the ended-round removal and the history rewrite.

### Client: verdicts

- `LoggedAction` gains `std::optional<std::uint64_t> placed_deployable_id`. After every `predict()` step and every replayed step, for each `events.actions` record of the local agent whose action is a `k_arm_throw` with `armPlaces(local agent's arm item, arm weapon)` before the step, pair it with the deployables the step minted for the local agent: those of the step's result with an id at or above the step's start world `next_deployable_id`, owner the local agent and `spawn.mine_hovers == false`, in ascending id order. When the step has as many such placement records (in `events.actions` order) as minted deployables, the k-th record's logged entry (matched by seq) gets the k-th id; otherwise (a blocked placement mints none, `world_step.cpp:372-378`, so a step with a blocked one and a placed one cannot be paired) every placement record of that step gets nullopt. One placement and nothing minted: nullopt. Placements happen in the agent pass in performed order (late ones first) before hover-mine conversion, and remotes never act on the client, so the pairing is exact; a replay step that applies an in-flight placement late plus an in-time one is the only two-placement case, and it is rare.
- `k_rejected` (cpp:136-146): the purged id range uses the own-round count `n` of the lean step 4 (with the local agent of state() as the body), not `roundsSpawnedBy` of the current arm item; erase that range from `m_world.projectiles` (as today) and from every `m_history` frame's projectiles; and when `placed_deployable_id` is set, erase from `m_world.deployables` the deployable with that id and owner the local agent. The history holds no deployables (every snapshot carries them, and the replay no longer re-applies a rejected action), so nothing else is needed.

### Client: rounds ended on the server's word

- `std::unordered_map<std::uint64_t, TickPoint> m_ended_rounds;` (id -> earliest end tick).
- Semantics follow the server world exactly: at E the round is still there (flagged, its impact frame), from E + 1 on it is gone. So every removal below applies to worlds whose tick is AFTER E, never at E; a round the prediction ended at E too is then untouched everywhere (its frame at E keeps the flagged round, later frames lack it already).
- `endOwnRound(id, end_tick)`: record (keep the earlier tick on a repeat); erase the id from `m_world.projectiles` when `m_world.tick > end_tick`, and from every history frame with `tick > end_tick`.
- Replay and `predict()`: after each `stepWorld` whose result has tick t, erase every round whose id has an entry with `end_tick < t`, before the history append. In the replay this also removes a copy seeded from a frame at or before E, spawned again by an in-flight or late action, or adopted from a full snapshot older than E. In `predict()` it covers a call made while the client was not yet past E (normally the client is already ahead; the map is empty or tiny, so the lookup costs nothing).
- At the end of every `applySnapshot`, drop the entries with `end_tick <= S` (a snapshot at S >= E holds the round at most flagged, and its own replay already removed every later copy).
- Session (`client_session.cpp:892-911`): after the existing feeds, `if (client)` call `client->endOwnRound(e.projectile_id, e.tick)` for every delivered event with `kind == NetEventKind::k_explosion || kind == NetEventKind::k_despawn` and `owner == joiner_link.local_id`.

### Accepted side effect

Keeping the replayed rounds on lean ticks means a replay that moves an own round's hit or burst after `now` (only when the prediction was wrong) lets a later `predict()` report that hit (`PredictedTick::local_hit`) once more. This already happens after full snapshots today; the blast-sound and blast-visual leads of `PLAN-own-shot-feedback` carry their own once-per-id guard, which covers lean replays as well.

### Numbers

No new tuning constant. History capacity = the existing input-log capacity (`k_input_log_capacity = 256`, `client_session.cpp:196`), an engineering choice: it covers any lead (`k_max_lead_ticks = 30`, :457) plus a 2.2 s stall.

### Public API sketch

`src/unbound/physics/world_state.hpp` (append to the existing stepWorld Doxygen, signature extended):

```cpp
/// \detail `prejudged_agent`: when it names an agent of `prev`, that agent's authored action list
///   is applied with `stepAuthored(..., judge_basis = false)`: its in-time spawns are never refused
///   as `k_implausible_origin` or `k_implausible_velocity` and never rerun for that reason. Its
///   projectile-id check (`k_bad_projectile_id`), every gate of step() and every other agent are
///   unaffected; a deciding (intents) input of that agent is unaffected. nullopt (the default) or
///   an id no agent of `prev` has changes nothing: the result is exactly that of the call without
///   it. A client's reconciliation replay passes its own agent, whose actions only the server
///   judges; the server, the host and every recorded or hashed path leave it unset.
WorldState stepWorld(WorldState const& prev, WorldInput const& input, GameMap const& map,
                     WorldStepTiming* timing_out = nullptr, WorldStepEvents* events_out = nullptr,
                     std::vector<AgentDebugSample>* debug_out = nullptr,
                     std::optional<std::uint64_t> prejudged_agent = std::nullopt);
```

`src/unbound/physics/action_gate.hpp` (stepAuthored Doxygen gains the paragraph; checkAuthoredActions states it always judges):

```cpp
/// \detail `judge_basis` false: in-time spawns skip the plausibility judgement (no
///   `k_implausible_origin`, no `k_implausible_velocity`); the projectile-id judgement of every
///   spawn, late or in time, and the rerun without a refused spawn are unchanged. true (the
///   default) is the behaviour above. checkAuthoredActions always judges (true).
[[nodiscard]] AgentStep stepAuthored(PlayerState const& prev, PlayerControls const& controls,
                                     std::vector<AgentAction> actions, TickPoint now,
                                     GameMap const& map, MovementConstraint const& constraint,
                                     SolidSet solids, std::uint8_t live_owned_placed_count,
                                     std::span<RubberPatch const> rubber_patches = {},
                                     bool judge_basis = true);
```

`src/unbound/client/game_client.hpp`:

```cpp
/// Class \detail, new paragraph:
/// \detail Predicted history: after every predict() step and every replayed step of
///   applySnapshot the client keeps that tick's agents and projectiles as the step left them (after
///   the endOwnRound removal), at most `input_log_capacity` ticks, oldest dropped first; empty at
///   construction. applySnapshot reads it at the snapshot tick and replaces it (see there).

/// predict(): delete the `\todo ISSUE 26-07-03-02` line; add:
/// \detail Removes from the step's result every round endOwnRound ended at a tick before the
///   produced tick (see there), then appends the predicted tick to the predicted history.

/// Class-level definition used below, "own-round count" of a logged action: 0 when its
///   `first_projectile_id` is 0; 1 for a `k_arm_throw`; for a `k_fire`, the `pellets` of
///   `weapons[slot]` in the local agent's loadout (its body's, else the one remembered through
///   the constructor or setAgentLoadout, else 1).

/// \brief Applies the server's verdicts on logged actions, in order.
/// \detail `k_rejected`: the action leaves the log, and at once: its predicted projectiles (ids
///   `first_projectile_id` .. `+ own-round count - 1`, the body being the local agent of
///   state()) are removed from state() and from every tick of the predicted history, so no later
///   applySnapshot brings them back; when the action is a placement (a `k_arm_throw` of a placing arm item) whose newest
///   predicted or replayed step created a deployable, that deployable (same id, owned by the
///   local agent) is removed from state(); nothing when the placement was blocked, when the
///   deployable is already gone, or when that step performed several placements of the local
///   agent and minted a different number of deployables (then it stays until the next snapshot). A protector turret the placement's step destroyed stays
///   destroyed until the next snapshot. `k_applied_late`: the action is replayed at
///   `applied_at` (as a late action, with its own tick) instead of at its own tick. A verdict for
///   a seq not in the log is ignored.
void applyVerdicts(std::vector<ActionVerdict> const& verdicts);

/// \brief Ends round `projectile_id` on the server's word: the server's k_explosion or
///   k_despawn event for it, `end_tick` the event's tick (the server world at `end_tick` still
///   holds the round, flagged `should_despawn`; every later world lacks it).
/// \detail Every world after `end_tick` loses the round, none at or before it: every projectile
///   with that id is removed from state() at once when state().tick is after `end_tick`, and from
///   every tick of the predicted history after `end_tick` (ticks at or before it keep it). Until
///   an applySnapshot whose `authoritative.tick >= end_tick` returns, every predict() step and
///   every replayed step producing a tick after `end_tick` removes that id from its result before
///   the step is kept: so neither a history seed, nor a full snapshot older than `end_tick` that
///   carries the round, nor an in-flight or late action the replay re-applies, nor a call made
///   while state().tick is at or before `end_tick` keeps it past `end_tick`. That applySnapshot
///   forgets the id. A second call for the same id keeps the earlier of the two ticks. An id
///   state() does not hold (the prediction already ended the round, or never had it) changes
///   nothing in state(). It acts on whatever round has that id; the session passes only events
///   whose owner is the local agent. When the prediction flagged the round at `end_tick` too,
///   the call changes nothing in state() or in any later apply.
void endOwnRound(std::uint64_t projectile_id, TickPoint end_tick);

/// \brief Server-authoritative correction: adopts `authoritative` (tick S <= the client's
///   current tick) and replays the ticks after it in APPLY mode for the local agent, so
///   prediction continues from corrected ground truth.
/// \detail Replay inputs: [keep today's paragraph on `actions_received`, per-tick logged
///   controls, in-flight actions at S + 1, applied-late actions, remotes' carried controls and
///   log pruning, hpp:117-129, verbatim]. Every replayed step passes stepWorld's
///   `prejudged_agent` = the local agent: a logged action is never refused in the replay as
///   `k_implausible_origin` or `k_implausible_velocity` (only the server's k_rejected verdict
///   refuses it); the projectile-id check and every gate still apply.
/// \detail Full and complete (`full` and `complete` true, the defaults): the replay starts from
///   `authoritative` as given, projectiles and explosions included, and state() keeps what the
///   replay produced.
/// \detail Lean or incomplete (`full` false, or `complete` false, which treats `full` as false),
///   when the predicted history holds tick S (a "history hit"): the replay starts from
///   `authoritative` with the history's projectiles at S instead of `authoritative`'s own, less
///   (a) every k_flag_throw round whose id is not flagProjectileId(i, launches) of a flag i that
///   is k_flying in `authoritative` (a matching one is kept as it was, owner and spawn tick
///   included) and (b) every round whose id lies in `first_projectile_id` .. `+ own-round count -
///   1` (body: the local agent of the replay's start world) of a logged action some replayed step
///   passes (a no-verdict action with tick after S; an in-flight one when S + 1 is replayed; an
///   applied-late one whose `applied_at` is replayed), so no id is in flight twice; an action no
///   step passes keeps its rounds. Then every k_flying flag of `authoritative` whose projectile
///   the start world lacks gets it rebuilt (flagProjectileFromState, owner UINT64_MAX). After the
///   replay state() keeps the replayed projectiles; its explosions are those of state() before the
///   call.
/// \detail Lean or incomplete without tick S in the history (a "history miss": no predict()
///   since construction or since the last miss reached S, or S lies more than
///   `input_log_capacity` ticks back): the replay starts from `authoritative`'s projectiles plus
///   the rebuilt projectile of every k_flying flag whose projectile is in neither
///   `authoritative.projectiles` nor state() before the call; afterwards state()'s projectiles are
///   those of state() before the call plus the rebuilt flag rounds, its explosions those of
///   state() before the call, and the predicted history is emptied.
/// \detail Incomplete (`complete` false), uncovered agents. On a history hit, every agent of the
///   history at S whose agent_id `authoritative` lacks joins the replay's start world in its
///   history state, placed right after the nearest agent before it in the history's agent order
///   that the start world already holds (first when none), so the start world keeps the
///   history's order; it is folded and replayed exactly like an agent of `authoritative` (steps
///   (1) and (3) of presentation(), not (2)) and keeps its replayed state and presentation; one
///   the replay kills is gone after the call. When the local agent joins this way, its history
///   state already performed every logged action at/before S: no in-flight action and no
///   applied-late action whose own tick is at/before S is passed in the replay (only logged
///   actions with a tick after S are). Every agent of state() before the call that
///   `authoritative` lacks and that is not joined this way (on a history hit: one the history at
///   S lacks; on a history miss: every one) is appended to the start world in its state before
///   the call, in its order in state(), takes part in every replayed step, and is set back to its
///   state and presentation() entry before the call afterwards (appended after the other agents
///   when the replay killed it); what it does to other agents during the replay is not specified.
///   Predicted hits are forgotten and lastSnapshot() is built as today: [keep hpp:156-160 and
///   lastSnapshot()'s doc verbatim].
/// \detail Equivalence: when `authoritative` is the world the uninterrupted prediction held at
///   S (for a lean call without projectiles and explosions; for an incomplete call with any
///   subset of its agents, in the prediction's order), every logged action at/before S has a seq
///   at/below `actions_received`, no logged action has a verdict, no endOwnRound entry disagrees
///   with the prediction and the history holds S, state() after the call equals state() before
///   it, every field (flying flags included).
/// \detail History: after the call the predicted history holds exactly the replayed ticks
///   (S, now], each as the replay left it, except after a history miss (emptied). The ended-round
///   entries of endOwnRound with an end tick at/before S are forgotten.
void applySnapshot(WorldState const& authoritative, bool full = true,
                   std::uint64_t actions_received = k_every_action_received,
                   bool complete = true);
```

`PredictedTick`, `predict`'s signature, `state()`, `presentation()`, `lastSnapshot()` and the constructors keep their signatures.

### Blast radius

| Changed header | Bazel target | `rdeps(//..., target)` |
|---|---|---|
| `src/unbound/physics/world_state.hpp` | `//src/unbound/physics:types` | 373 |
| `src/unbound/physics/action_gate.hpp` | `//src/unbound/physics:sim` | 360 |
| `src/unbound/client/game_client.hpp` | `//src/unbound/client:game_client` | 33 |

The two physics headers are widely included: their edit (defaulted trailing parameters, Doxygen, `world_step.cpp`, `action_gate.cpp`) is step 1, one commit of its own, with no other change. `client_session.cpp` changes no header. Expected size: about 11 files (3 headers, 3 sources, `client_session.cpp`, `src/unbound/client/BUILD.bazel` (the `//unbound/game:flag` dep), `game_client_test.cc` and possibly `remote_thrown_flag_test.cc`/`carried_remote_test.cc` rewrites, 2 issue deletions), 3 modules (physics, client, session), 80-120 coder turns.

### Derived data

None changes, and the reviewer checks each:
- Kernel identity: `src/unbound/physics/kernel_identity_test.cc` folds the serialized world (`SnapshotSections::k_full | k_loadouts`) of every tick of two decide-path `stepWorld` scenarios (:460, :759) into FNV hashes compared with `k_kernel_identity_hash = 0x8c43565b2cb25b1f` and the ski-lock constant. The new parameter defaults to unset, adds no state field, and the scenarios pass no authored list, so both hashes are unchanged: `bazel test //src/unbound/physics:kernel_identity_test` passes and `git diff main -- src/unbound/physics/kernel_identity_test.cc unbound/common/game_version.hpp` is empty.
- Snapshot format and wire: no serialized struct changes; `k_snapshot_format_version` stays 86 (`src/unbound/sync/serialization.hpp:44`); `git diff main -- src/unbound/sync src/unbound/net unbound/state` is empty.
- Server: `git diff main -- src/unbound/server` is empty; `checkAuthoredActions` and the in-time server step judge exactly as before.
- No baked maps, hold tables, layouts or relation-test margins are involved.

## Acceptance criteria

1. `stepWorld` without `prejudged_agent`, and `stepAuthored`/`checkAuthoredActions` with the default, give results identical to `main` for every input; the kernel identity test and every server test pass unmodified.
2. `stepWorld` with `prejudged_agent` naming an authoring agent performs that agent's in-time spawn whose basis origin is 3 m off (or whose shooter velocity is 30 m/s off), with no `RejectedAction`; another agent's equally bad spawn in the same call is still refused; the prejudged agent's spawn with a spent projectile id is still refused as `k_bad_projectile_id`.
3. Equivalence (headline): with a correct prediction, a lean, full or incomplete `applySnapshot` at any S with a history hit leaves `state()` equal in every field to the uninterrupted prediction, a flying flag included. In particular an own disc fired at T and bursting at B with T <= S < B <= now keeps its self-push (local agent position and velocity bit-identical to the uninterrupted twin), and a remote an own round killed at K with S < K <= now stays absent.
4. A replayed in-flight action (tick <= S, seq above `actions_received`), an applied-late action with `applied_at` in (S, now], and an in-flight fire of a multi-pellet weapon give exactly one round per id after a lean apply; an in-flight action under a lean apply with S == now (no replayed step) keeps its rounds.
5. A reconcile that moves the local agent 3 m (full or lean) keeps the rounds of its logged in-time actions after S.
6. A round of a `k_rejected` action is absent from `state()` after the verdict and after every later lean, incomplete or full apply whose snapshot lacks it.
7. A refused placement's predicted deployable is absent from `state()` right after `applyVerdicts`, before any snapshot; other deployables are untouched.
8. After `endOwnRound(id, E)` the round is absent from every world after E: from `state()` at once (state() past E), from every later predicted tick, and after every later apply (lean seed from a frame at or before E, full snapshot older than E carrying it, in-flight re-spawn), until a snapshot with tick >= E; the history frame at E is untouched; an `endOwnRound` the prediction agrees with (it flagged the round at E) changes nothing.
9. On an incomplete tick with a history hit, uncovered agents replay from the history at S, the agent order after the call equals the uninterrupted prediction's, and an uncovered remote an own round kills in the replay is gone.
10. A history miss behaves exactly as `main` for rounds, explosions and uncovered agents, apart from the replay marker and the ended-round removal.
11. The session ends own rounds on own `k_explosion`/`k_despawn` events; `docs/issues/low-26-07-03-02-*` and `docs/issues/low-26-11-04-10-*` are deleted with every `ISSUE` link to them (`game_client.hpp:97`, `game_client.cpp:243`, `client_session.cpp:1166`); `python3 scripts/check_docs_refs.py --check`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
12. A flag the local agent throws stays uncatchable by it for `k_flag_owner_catch_grace_ns` in the prediction across lean applies: the flying flag's round keeps its owner and `spawn_timestamp` from the history; a seeded flag round whose flag `authoritative` shows not flying is gone after the call, and every flying flag has exactly one round.

## Test contract

Tester writes from the headers; fixtures in `game_client_test.cc` (`makeFlatMap`, `makeAgent`, `egoInput`, `threeAgents`, `stepLogged`, `worldSignature`, `agentWire`) and `net_session_test.cc` (`LoopbackLink`, `sendPredicted`, `queueAuthored`) already exist.

- `stepWorld(..., prejudged_agent)` (physics tests): classes: unset; set to the authoring agent; set to another agent; set to an absent id; deciding input of the named agent. Boundaries: origin 2 m off (passes either way) vs 2 m + 1 mm and 3 m (refused only without the marker); velocity likewise around 20 m/s. Assert the round exists or not and `events.rejected_actions` contents. `k_bad_projectile_id` still refused with the marker.
- `stepAuthored(..., judge_basis)`: same classes directly; a late spawn (tick < now) is never basis-judged either way.
- `GameClient::applySnapshot` (client tests), each against an uninterrupted twin client compared with `worldSignature` or `agentWire` and projectile ids:
  - lean apply, own disc jump, S between fire and burst (criterion 3); also S equal to the fire tick and S == now (no replay).
  - lean apply, own round kills a shieldless 1-armor remote after S: remote absent, equal to twin.
  - full apply of the same world (with the projectiles) gives the same state as the lean apply.
  - incomplete apply missing a remote, and missing the local agent: equal to twin, agent order equal.
  - in-flight action under a lean seed (`actions_received` below its seq): one round per id; the same with a multi-pellet weapon (every pellet id once); applied-late with `applied_at` in (S, now]: one round per id; in-flight action under a lean apply with S == now: its rounds are still present.
  - incomplete apply missing the local agent while one of its actions is in flight (seq above `actions_received`): its rounds present once, no `k_bad_projectile_id` effect (the round ids equal the twin's).
  - reconcile moving the ego 3 m (and one with velocity 30 m/s off), full and lean: the logged in-time action's round ids are present.
  - history miss: lean apply with S older than the history (small `input_log_capacity`) behaves as `main` (pre-call rounds kept); the next lean apply before a predict reaches its S also misses; a full apply then repopulates.
  - flying flag on a lean apply: exactly one round per flying flag, none for a flag caught or returned at S (existing `remote_thrown_flag_test` cases stay valid); a flag the local agent threw (a `k_arm_throw` while holding the flag, fixtures as `remote_thrown_flag_test.cc`) keeps its round's `spawn.owner` and `spawn_timestamp` across a lean apply, and the local agent standing at the launch point does not hold the flag again after predicting a few more ticks (as the twin).
- `applyVerdicts`: rejected round absent now and after a following lean apply at an S before its fire tick; rejected placement deployable absent at once; blocked placement (no deployable) changes nothing; verdict for an unknown seq ignored.
- `endOwnRound`: absent at once (state() past E); absent after a lean apply at S < E (seeded copy removed after E) and after a full apply at S < E carrying it; a call with state().tick <= E leaves the round until predict() passes E, then it is gone; present-and-ended equivalence (prediction flagged it at E: no change, also through a lean apply at S < E); a full apply at S >= E forgets it (a later full snapshot with a different round of a fresh id is untouched); repeated call keeps the earlier tick.
- Smoke (net session, the entry points the app uses): `NetSessionTest`-style loop as `CorrectionsAreNoOpsWhenPredictionIsPerfect` (`net_session_test.cc:579`) with a lossless latency-only `LoopbackLink` and the ego firing a disc at its feet every 40 ticks; the test makes three of every four received snapshots lean by clearing their projectiles and explosions and applying them with `full = false` (as the host's lean cut carries none; `GameServer::snapshot()` has no section argument), the fourth full: every apply leaves `worldSignature(client.state())` unchanged.
- Must not be tested: the history capacity value, the memory size of frames, the 2 m / 20 m/s tolerance values themselves (test relations around whatever `action_gate.hpp` says), the order of private bookkeeping, internal helper names.

## Playtest steps

Ids P-NET-56 to P-NET-60 are free on `main` (highest used: P-NET-50) and unused by the sibling netcode plans drafted alongside (they take 51-54 and 61-67); the orchestrator renumbers on a clash. Ping: a joiner on one machine with `sudo tc qdisc add dev lo root netem delay 75ms` (150 ms RTT; `delay 100ms` for 200 ms), removed with `sudo tc qdisc del dev lo root`; `./play --host` (host config `bots = 4`, `game_mode = tdm`) and `./play --connect 127.0.0.1`.

- P-NET-56 Disc jump at ping (joiner, light suit, then medium, spinfusor): disc at your feet while running, ten times, at 150 and 200 ms. Correct: you lift at once and the arc stays as on the host. Wrong: a dip or snap back down a moment after the jump, then a push up again (rubber band). Over-corrected: a jump higher than on the host (a doubled push).
- P-NET-57 Kills hold at ping (joiner, 200 ms, disc a bot to death from 20-40 m): Correct: the bot falls once and stays gone. Wrong: it reappears alive for a split second, then dies again. Over-corrected: a bot the server says survived (no kill line in the feed) stays invisible for more than half a second.
- P-NET-58 Return fire after a knock (joiner, medium suit, 200 ms; the host discs you from close range, you fire back at once): Correct: every round you fire flies until it hits something; a round that earns a hit confirm never vanished mid-flight first. Wrong: a round vanishing mid-flight about a ping later while the hit confirm still arrives. (Rounds the server refuses for a very hard knock can still vanish; that is NEW-C (a), not this step.)
- P-NET-59 Own round ends where the server says (joiner, 200 ms, disc a strafing bot that changes direction): Correct: when the blast shows at the bot, your disc is gone, at the latest a ping after the blast appears. Wrong: the disc flies on past the bot for up to a quarter second while its blast is drawn elsewhere. Also with `netem delay 75ms loss 5%`: remote movement and your own movement look the same as without loss.
- P-NET-60 Own flag throw at ping (joiner, 200 ms; host config `game_mode = ctf`, `bots = 2`): take the enemy flag and throw it ahead of you while running after it, five times. Correct: the flag flies off and lands as on the host; you can pick it up only after the usual short delay. Wrong: the flag snaps back into your hands a moment after the throw, then flies on again when the next correction arrives.

## Sequencing

1. Physics marker (one commit, widely included headers): `world_state.hpp` and `action_gate.hpp` signatures and Doxygen, `world_step.cpp` passes `judge_basis`, `action_gate.cpp` honours it. Build `//...`, test `//src/unbound/physics/...` and the kernel identity test.
2. `GameClient` history, lean/incomplete seed (flag-round rule, own-round count, re-applied-action dedupe) and kept replay, the replay marker, verdict purge and placement erase (`game_client.hpp`, `game_client.cpp`, `src/unbound/client/BUILD.bazel`); rewrite the existing tests that pin the old lean contract. The marker must be in the same commit as keeping the replayed rounds (keeping them without it deletes own in-time rounds on every lean tick after an unpredicted knock).
3. `endOwnRound` and the ended-round removal (`game_client.*`).
4. Incomplete-tick seeding from the history (`game_client.*`); rewrite the `GameClientPartialSnapshotTest` cases listed above; delete `docs/issues/low-26-11-04-10-partial-tick-replay-approximation.md` and the link at `game_client.cpp:243`.
5. Session (`client_session.cpp`): `endOwnRound` calls in the `k_game_events` case; delete the `ISSUE 26-07-03-02` line at :1166 and the `\todo` at `game_client.hpp:97`; delete `docs/issues/low-26-07-03-02-client-prediction-own-actions.md`; reword the hold-back comment at :968-972 to its remaining reason: "An incomplete tick missing our own agent while we have one is held back: last_applied_snapshot_ns stays and its parts stay held, so a late part can still complete it with our own record."

Steps 2-4 touch the same files and run in order. Not parallel with any plan touching `src/unbound/client/game_client.*`, the `k_game_events` case or the predict loop of `client_session.cpp`, `judgeBasis`/`stepAuthored` (NEW-C (a)), or `stepWorld`'s signature: of the plans drafted alongside, `PLAN-own-shot-feedback` (PredictedTick, predict, applyVerdicts, client_session) runs strictly before or after this one, and `PLAN-correction-blending-b` (one comment line at `game_client.cpp:69`) only merges with a trivial conflict. Parallel-safe with plans confined to server, net, sync, render or audio.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none here: no geometric premise); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
