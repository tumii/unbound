# PLAN-marker-turret-fixes: turrets settle, the marker beam shows only with a target, deployables do not overlap, a joiner sees placed deployables

Status: ready
High pair: no
Backlog source: `docs/backlog/housekeeping.md` "playtest findings 09-30" (quoted below) and the developer's request of 2026-10-01 in the planning conversation:
- housekeeping.md: "marker turrets can be placed inside each other (maybe more deployables are affected?)"; "marker turrets fire their laser at out of range targets apparently (either the beam is not as long as the range, or they fire out of range, it looks like a defect)".
- Developer 2026-10-01: "a bug found while playtesting: enemy marker turrets aim jitters even when ego is standing still; we also had an instance where the joiner did not see the hosts marker placed, but after the joiner respawned, it was there -> can he loose the event? marker turrets shall NOT fire if nobody is in range and marker turrets shall not be placable inside each other."
- Developer decision 2026-10-01 (planning): the landing turn rule applies to both turrets (protector and marker), one tower rule.
Concept sources: none changed. `csvs/unbound - gunplay.csv` has no marker row; the marker's numbers are `weapon::Marker` (developer 2026-09-28).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A placed marker turret aims calmly at a standing enemy and draws its beam only while it has an enemy to mark. No deployable can be placed inside another, and a joining client sees every deployable the server has, whatever state the joiner is in.
All four are playtest defects that make the marker (the one new arm item) look broken online.

## Scope

- In:
  1. `turnYawLimited` lands: once the target is within this tick's reach from a near-rest rate, the yaw becomes the target and the rate 0. Both turrets use it.
  2. `DeployableState::tracked_agent` (the marker's chosen target this tick) is on the wire. The marker beam (`turret_beams`) is drawn only while it is set.
  3. `placementBlocked`: a placement whose solid overlaps a live deployable is refused and the arm pouch slot is refunded. This holds for every placed kind (mine, protector, marker).
  4. A lean snapshot's deployables are adopted by `GameClient::applySnapshot` (today they are discarded). The "joiner does not see the host's marker until respawn" symptom is reproduced by a test and fixed at its root.
- Out:
  - No feedback cue (sound, HUD text) for a refused placement; a follow-up if playtest asks.
  - No change to the marker's range, turn limits or colours, and no 2D marker beams (ISSUES "Wrist-laser leftovers" (a)).
  - No hover-mine settling rule (`mineFromProjectile` does not go through placement).
  - No oriented-box overlap test (the circle test below is deliberate).

## Current state

- `src/unbound/physics/deployable_step.hpp` / `.cpp`: `turnYawLimited` (l. ~453): trapezoidal profile whose braking test is discrete. It passes the target by up to `|r|·dt` and then creeps and cycles within about `accel·dt²` (+1 quantum) forever. The header documents this cycle, and ISSUES "Arm-aim-aids leftovers" (a) records it: "~0.14°, ~25 cm beam-end shimmer at 100 m". `stepProtector` and `stepMarker` call it every tick.
- `stepMarker` (same header): steps 1-4 pick a target (hostile, alive, not spawn-held, within `Marker::range`, in line of sight), turn toward it, snap the pitch and set `marked_agent` from the beam's first hit. Without a target the aim stays frozen.
- `src/unbound/app/preview_overlays.cpp` (l. ~146): one `turret_beams` entry for **every** live marker, whether or not it has a target. That is the "fires at out-of-range targets" symptom: a turret that lost its target keeps drawing a 100 m beam along its frozen aim.
- `src/unbound/physics/world_step.cpp` l. ~263-305: placement. The protector placement first destroys the owner's live protector, then `placedDeployable(...)` is appended with no overlap check. The pouch slot was already paid at charge commit (`physics_world.cpp` l. ~2037-2141).
- `deployableHalfExtents(kind)` (`physics/deployable.hpp`): mine {300,300,50}, protector {500,500,500}, marker {150,150,100} mm.
- `src/unbound/client/game_client.cpp` `applySnapshot` (l. ~128-205): for `full == false` it restores the pre-snapshot projectiles, explosions **and deployables**, although the lean encoding carries deployables (`game_host.cpp` l. ~1041: lean = `k_agents_only | k_deployables`). `session.cpp` passes `full = (sections == SnapshotSections::k_full)`. A full snapshot is every 4th (`GameHost::k_full_snapshot_period = 4`).
- `src/unbound/sync/serialization.hpp`: `k_snapshot_format_version = 56`; every deployable carries `marked_agent` (u8 presence + u64).
- Tests: `physics/deployable_step_test.cc` has `TurnYawLimitedTest.*` and `StepProtectorTurnRateTest.*`. `TurnYawLimitedTest.AtRestOneQuantumOffTheTargetItDoesNotRest` and `...SettlesInTheDocumentedCycle` pin today's cycling and are superseded by this plan.
- ISSUES closed by this plan: "Arm-aim-aids leftovers" (a) and the "a targetless turret shows a 100 m beam" part of (d).

## Design

### 1. Landing turn rule (`turnYawLimited`, both turrets)

Radians as today: `y`, `r`, `dt_s`, `e` = shortest signed angle from `y` to `t` in (-pi, pi].
With a target, in this order:
1. **Land**: if `|r| <= accel_max·dt_s` and `|e| <= accel_max·dt_s²`, return `{target_yaw, 0}` exactly (the quantum `*target_yaw`, rate 0).
2. Otherwise the braking test uses the **step-ahead error** `e_next = e - r·dt_s`. The desired rate is 0 when `r` turns toward the target and `|e_next| <= r²/(2·accel_max)`, else `sign(e)·rate_max`. Rate change is clamped to `accel_max·dt_s`, rate to `±rate_max`, and the yaw moves by `new_rate·dt_s` (unchanged).

Without a target: unchanged (the rate decays toward 0).
The landing step changes the rate by at most `accel_max·dt_s` and moves the yaw by at most `accel_max·dt_s² <= rate_max·dt_s` (the case whenever `accel_max·dt_s <= rate_max`, true for both turrets). So the rate and accel limits still hold on every call.
Engineering choice. It removes the dither, and neither turret's limits change.

### 2. `tracked_agent` and the beam gate

- `DeployableState::tracked_agent : std::optional<std::uint64_t>`, meaningful for `k_marker_turret` only (default empty for every kind).
- `stepMarker` sets `next.tracked_agent` to the step-2 target's `agent_id`, or empty when there is no candidate. Every other rule is unchanged.
- Wire: after `marked_agent`, the same shape (u8 presence 0/1, any other value rejected, then u64). Bump `k_snapshot_format_version` to 57 and add a line to its history comment. No back-compat reader (GUIDELINES "On-disk formats are unversioned in dev"). Replays recorded before the bump stop decoding, which is accepted.
- `buildPreviewOverlays`: a turret beam exists only for a marker with `hitpoints > 0` **and** `tracked_agent` set. The marker tubes are unchanged (they already need `marked_agent`).

### 3. No overlapping placements

- New pure `placementBlocked(kind, center, deployables, replaced_owner)` in `deployable_step.hpp`.
- Overlap between a new solid of `kind` at `center` and a live deployable `d` (`hitpoints > 0`): horizontal centre distance `< hypot(h.x, h.y) + hypot(d.half_extents.x, d.half_extents.y)` **and** `|center.z - d.center.z| < h.z + d.half_extents.z`, where `h = deployableHalfExtents(kind)`.
- This is a circle-in-plan test (the bounding circle of each box), conservative and yaw-free. Touching is not blocking. Engineering choice.
- `replaced_owner`: when set, a live `k_protector_turret` owned by that agent does not block, because the protector placement destroys it first.
- `world_step.cpp` order for a placement, per agent:
  1. compute the basis;
  2. if `placementBlocked(kind, basis.origin, next.deployables, kind == k_protector_turret ? agent_id : nullopt)`, place nothing, destroy nothing, and refund the pouch: the placer's `arm.items_ready` in `next` becomes `min(items_ready + 1, armCapacity(suit, arm.item))`;
  3. else destroy the own protector (protector kind only) and append the placed deployable as today.
- This runs inside `stepWorld`, so server and client prediction agree.

### 4. The joiner sees deployables

- `GameClient::applySnapshot(full = false)` keeps restoring the predicted projectiles and explosions only. Deployables come from the lean snapshot, like everything else it carries.
- Own in-flight placements are re-created by the replay loop that follows, exactly as after a full snapshot.
- Update `applySnapshot`'s and `applyVerdicts`' Doxygen: "a rejected predicted placement's deployable stays until the next snapshot" (was "full snapshot").
- **Root-cause step for the respawn symptom.** Before changing code, write the reproduction test in the test contract (host places a marker; joiner in each of four states). Whichever state still fails after the lean fix is traced and fixed in the same plan; name the root cause in the commit message. Suspects, in order:
  - the joining session's view for a bodiless or spawn-held joiner (`app/session.cpp` joining thread main, `render_world` / `SessionView::deployables`) built from a world that is not refreshed from snapshots;
  - the kill-cam/held path.

### Public API sketch

```cpp
// physics/deployable.hpp, DeployableState
/// The hostile agent the marker turns toward this tick (stepMarker step 2's target), empty when
/// no hostile agent is a candidate -- k_marker_turret only; drives whether the beam is drawn.
std::optional<std::uint64_t> tracked_agent;

// physics/deployable_step.hpp
/// \brief One yaw step toward `target_yaw` under a turn-rate and turn-acceleration limit: the
///   tower rule of the protector and the marker.
/// \pre `rate_max > 0` (rad/s); `accel_max > 0` (rad/s^2); `dt > 0`; `accel_max * dt_s <= rate_max`.
/// \detail Radians: y = yawFromQuantum(yaw), r = radiansFromAngleUnitsPerSecond(yaw_rate), dt_s
///   = dt in s, e = the shortest signed angle from y to the target in (-pi, pi].
///   With a target: (1) LAND -- when |r| <= accel_max*dt_s and |e| <= accel_max*dt_s^2 the
///   result is exactly {*target_yaw, 0}. (2) Otherwise the desired rate is 0 when r turns toward
///   the target and |e - r*dt_s| <= r^2 / (2*accel_max), else sign(e)*rate_max; the rate moves
///   toward it by at most accel_max*dt_s, is clamped to [-rate_max, rate_max], and the yaw moves
///   by new_rate*dt_s. Without a target the desired rate is 0 (the rate decays).
///   Promises for every call: |new rate| <= rate_max; |new rate - r| <= accel_max*dt_s (+1 unit
///   of rounding); the yaw moves by at most rate_max*dt_s (+1 quantum); the turn takes the
///   shorter way round. For a fixed target, from any yaw and any rate within +/-rate_max, repeated
///   calls reach {target, 0} within T = 2*rate_max/accel_max + 2*sqrt(2*pi/accel_max) + 0.5 s of
///   ticks and then return {target, 0} unchanged on every further call. Pure.
[[nodiscard]] YawStep turnYawLimited(std::uint16_t yaw, std::int32_t yaw_rate,
                                     std::optional<std::uint16_t> target_yaw, double rate_max,
                                     double accel_max, NanosecondI64 dt);

/// \brief Whether a new deployable of `kind` centred at `center` would overlap a live one.
/// \detail With h = deployableHalfExtents(kind): true iff some d in `deployables` with
///   d.hitpoints > 0 -- skipping a k_protector_turret owned by `*replaced_owner` when it is set
///   -- has a horizontal centre distance < hypot(h.x, h.y) + hypot(d.half_extents.x,
///   d.half_extents.y) AND |center.z - d.center.z| < h.z + d.half_extents.z (bounding circles in
///   plan, strict: touching does not block). Every kind blocks and is blocked, any owner, any
///   team. Pure.
/// \pre `kind != k_box`.
[[nodiscard]] bool placementBlocked(DeployableKind kind, Vec3Point<ExactLength> center,
                                    std::vector<DeployableState> const& deployables,
                                    std::optional<std::uint64_t> replaced_owner);

/// stepMarker: \detail gains, after step 2: "`next.tracked_agent` = the target's agent_id, or
///   empty without a target."

// physics/physics_world.hpp (stepWorld's doc, placement paragraph) gains:
///   A placement whose basis origin is placementBlocked (replaced_owner = the placer for a
///   protector, else empty) places nothing, destroys nothing, and refunds one arm pouch slot:
///   the placer's arm.items_ready becomes min(items_ready + 1, armCapacity(suit, arm.item)).

// client/game_client.hpp, applySnapshot \detail: "When false (lean snapshot), projectiles and
///   explosions are preserved from the client's predicted state; deployables are the snapshot's."

// app/preview_overlays.hpp, buildPreviewOverlays: "`turret_beams`: one per deployable with kind
///   k_marker_turret, hitpoints > 0 and tracked_agent set, ..." (rest unchanged).
```

## Acceptance criteria

1. For both turrets' limits (`Protector`, `Marker`), a still target is reached and then held with `aim_yaw == target` and `aim_yaw_rate == 0` on every later tick. No tick-to-tick yaw change remains while the target stands still.
2. The rate and acceleration limits hold on every call, the landing call included.
3. A marker with no candidate (nobody hostile in range, or no line of sight) has no `tracked_agent` and no drawn beam. With a candidate it has both.
4. A placement of each placeable kind (mine, protector, marker) whose solid overlaps any live deployable places nothing and leaves the placer's `items_ready` one higher (capped at capacity). A non-overlapping placement is unchanged from today.
5. A protector placed where only the placer's own previous protector stands still replaces it. Someone else's protector blocks it.
6. A joiner's `GameClient::state().deployables` equals the server's after any snapshot, lean or full, up to the replayed own actions.
7. The reproduction test passes for all four joiner states (alive, spawn-held after death, on the spawn screen without a body, spectating).
8. `k_snapshot_format_version` is 57; `tracked_agent` round-trips; a presence byte above 1 is rejected.

## Test contract

- `turnYawLimited`:
  - classes: target ahead/behind across the wrap; start at rest / at full rate toward / at full rate away; target within the landing window / just outside it; no target.
  - Assert: landing returns exactly `{target, 0}`; the settle bound T from the Doxygen; idempotence at `{target, 0}`; the three per-call limits.
  - Replace `AtRestOneQuantumOffTheTargetItDoesNotRest` and the cycling half of `...SettlesInTheDocumentedCycle` (they pin the old rule).
  - Use the `Protector` and `Marker` rows' limits read from their extensions, never literals.
- `stepProtector`: existing behavioural tests keep passing. Add one: a projectile hovering still (motion free, zero velocity is fine) is tracked to a constant `aim_yaw` after the settle time.
- `stepMarker`:
  - `tracked_agent` equals the nearest visible hostile's id;
  - empty when the only hostile is beyond `Marker::range`, behind a solid, dead, or spawn-held;
  - `marked_agent` rules unchanged.
- `placementBlocked`:
  - classes: each kind against each kind;
  - horizontal boundary exactly at the sum of bounding radii (not blocked) and 1 mm inside it (blocked);
  - vertical separation at the sum of half heights (not blocked);
  - dead deployables ignored;
  - `replaced_owner` skips only that owner's protector (not their marker, not another owner's protector).
  - Precondition `kind != k_box`: not tested (undefined).
- `stepWorld` placement: two placements of the same kind at the same aim by one agent. The second is refused with the refund. Repeat for mine, protector and marker. The protector case: the second placement by the same owner at the same spot **replaces**, because its own protector does not block.
- `GameClient::applySnapshot`: a lean snapshot whose deployables differ from the predicted ones (added, removed, turret aim changed) replaces them. Own predicted projectiles survive a lean apply as before.
- Serialization: `tracked_agent` round-trip (set / empty); a presence byte of 2 throws.
- `buildPreviewOverlays`: no turret beam for a marker without `tracked_agent`; one beam with it.
- **Smoke / reproduction** (`src/unbound/app/` next to `killcam_smoke_test.cc`, or `server/game_host_test.cc` if the session path is not needed):
  - host session plus one joiner over the loopback link;
  - the host's agent places a marker;
  - the test asserts the marker id appears in what the joiner **renders** (the published `SessionView::deployables`, not only `GameClient::state()`) within 2 × `k_full_snapshot_period` snapshots;
  - repeat with the joiner alive, killed and spawn-held, on the spawn screen with no body, and spectating.
- Do not test: the numeric settle time of a particular start, `Marker`/`Protector` tuning values, the exact refund timer state.

## Playtest steps

1. Host `drop` or `testbed`, a bot or second client on the other team, `marker` arm item. Place a marker 10-20 m from a standing enemy.
   - Correct: the beam end rests still on the enemy (no shimmer) and holds while they stand.
   - Wrong: the beam end crawls or flickers by centimetres.
   - Over-corrected: the turret visibly lags a walking target by more than before.
2. Same, and walk the enemy out past 100 m or behind a wall.
   - Correct: the beam disappears the moment they are out of range or sight.
   - Wrong: a frozen beam stays.
3. Place two markers at the same spot (aim unchanged, wait for the pouch).
   - Correct: the second does not appear and the pouch pip is not spent.
   - Repeat with a mine on a protector and a protector on a marker.
4. Two machines: the joiner stands, dies and waits in the kill-cam, sits on the spawn screen and spectates while the host places a marker each time.
   - Correct: the joiner sees it within about a second every time.
5. Protector: throw a disc past a placed protector.
   - Correct: the turret settles on its bearing without the old overshoot sweep and still hits as often as before.

## Sequencing

1. `DeployableState::tracked_agent` plus serialization (version 57, round-trip test). Builds alone.
2. `stepMarker` sets it; `buildPreviewOverlays` gates the beam. Tests.
3. `turnYawLimited` landing rule; replace the two superseded tests; protector/marker behavioural tests.
4. `placementBlocked` plus its tests; then the `world_step.cpp` placement order and refund, plus the `stepWorld` tests.
5. Reproduction smoke test (expected to fail); `GameClient::applySnapshot` lean fix; trace and fix any joiner state still failing; smoke green.

Steps 1-4 each leave a green tree. Step 5's failing test is committed together with its fix, not before.
This plan is disjoint from the other 2026-10-01 plans except PLAN-mortar-arming, which touches `physics/projectile.*` only, so both can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (limits from `Protector`/`Marker`; overlap test and landing window are engineering, stated).
- [x] No new dependency edge (physics, client, app files already depend on what they read).
- [x] Simulation invariants hold (`stepWorld` pure; integer state; the refund is deterministic).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
