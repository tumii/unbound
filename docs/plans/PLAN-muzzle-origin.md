# PLAN-muzzle-origin: rounds, throws and flag throws leave the drawn muzzle while moving

Status: ready
Pair: normal
Backlog source: docs/backlog/fix-muzzle-and-aim-line.md (part 1 of 3; parts 2 and 3 under "Out of scope / follow-ups")
Concept sources: guidance/unbound - gunplay.csv row "inheritance": "weapons inherit your speed, i.e. if you move at 200kph and throw a grenade at maybe 50kph it will fly with 250kph and not drop somewhere behind you" (kept: the basis' `shooter_velocity` is untouched); guidance/unbound - netcode.csv row "hit-dection": "based on uncertainties; preliminary by client but ground-truth is the server's state" (kept: the server judge uses the same rule as the client). No `guidance/deviation-*.md` or `under-playtest-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A moving player's round, grenade or flag starts where the drawn gun or throwing arm is, not one tick of travel ahead of it. At skiing speed (30 m/s) the lead is 300 mm today, so streaks visibly start in front of the gun. The cause is a time-base mismatch inside the sim: a newborn round's `prev_position` is the muzzle at the tick's *end*, while every renderer draws bodies from the tick's *start*. The client computes its predicted shot with the same functions, so fixing the sim fixes host, client and the server's plausibility judge together. The plan also closes two aim reports as explained, with the explanation written into the code docs.

## Scope

- In:
  - A new shared function `tickStartLaunchBasis` moves a launch basis' origin back by the author's displacement over the tick. The decide path (`stepWorld`) and the server judge (`judgeBasis` via `stepAuthored`) apply it to fires, projectile throws and flag throws.
  - The heavy's ballistic solve starts from the same moved origin. The presentation tilt cache's reuse check compares the same moved origin.
  - 26-10-31-04 is recorded as intended: rounds converge on the aim point and diverge past it. The rule goes on `fireLaunchBasis`; the scene runner's 10 m look aim goes on `k_aim_distance_mm`.
  - 26-10-28-07 is recorded as a rule on `PlayerControls::aim_target`: after the laser warm-up, the heavy's ballistic aim follows the view's laser mark, not the aim point.
  - Re-pin the kernel hash; delete the three closed issues and their code links.
- Out (non-goals; do not add):
  - The grapple cast and placements: they keep their post-step origins. The grapple hook has its own sub-tick back-extrapolation in `buildFrameScene`.
  - `fireLaunchBasis`, `throwLaunchBasis`, `flagThrowLaunchBasis`, `spawnFiredProjectile` and `spawnThrownProjectile` keep their geometry exactly. They stay pure pose functions of the given state; only their callers in the decide path, the judge and the ballistic solve wrap them.
  - Drawn-flag interpolation: the flying flag is drawn at `flag.live.position` with no sub-tick blend.
  - Remote shooters as seen by a joined client (reconstructed rounds against a snapshot-drawn body).
  - Changing the ballistic aim to cast toward `aim_target`. The developer chose documentation.
  - Anything in `weapon_pose.hpp`, `weapon_geometry.hpp` or animation (parts 2 and 3).

## Current state

Verified by reading the code and by probes on `main` at `60cbfb8`.

- **Decide path.** `src/unbound/physics/world_step.cpp`:
  - :182 sets `next.tick = prev.tick + tick`. :221-226 step every agent with `now = next.tick`.
  - :285-331 is the fire loop over `next.agents[i]` (the **post-step** agent). It sets `fire->basis = fireLaunchBasis(agent, ballisticAimTarget(...), id)` (:298), spawns pellets with `spawnFromBasis`, and pushes a `FireEvent` with the round's pre-step position, i.e. `basis.origin`.
  - `catchUpLateRound(fired, fire->tick, next.tick, ...)` (:92-115) steps zero times for an in-time fire, because `fire->tick == now == next.tick` (physics_world.cpp:2042 `action.tick = now`).
  - The projectile pass (:498) then gives the round its first `stepProjectile` in the same tick.
  - Throws: :352 (flag, `flagThrowLaunchBasis` then `launchFlag`) and :395 (projectile throw, `throwLaunchBasis`, same spawn and pass). `launchFlagProjectile` (flag_step.cpp:187-199) appends the flag's projectile with `prev_position = position` before that pass.
- **Judge.** `src/unbound/physics/action_gate.cpp:55-100` `judgeBasis(author, action, map)` rebuilds the server origin with `fireLaunchBasis` / `flagThrowLaunchBasis` / `throwLaunchBasis` / `grappleLaunchBasis` / `placementLaunchBasis`. It judges the stepped author and refuses an origin farther than `k_action_origin_tolerance_mm` (2000 mm, action_gate.hpp:30).
  - In apply mode the server spawns from the client's own basis: world_step.cpp:293 refines the basis only when `decidingAimTarget` has a value, i.e. on the decide path. So a client's origin is authoritative within that tolerance.
- **Basis functions.**
  - `fireLaunchBasis` (projectile.cpp:1232-1237) is `basisAt(author, muzzlePoint(author, weaponAim(author, aim_target, view), id & 0xFFFFFFFF), aim_target)`.
  - `throwLaunchBasis` (projectile.cpp:1239-1242) is `throwOrigin(author, aim.frame)`.
  - `flagThrowLaunchBasis` (action_gate.cpp:230-233) is `throwOrigin`, built through `viewBasis`.
  - Production callers: world_step.cpp:298/352/395, action_gate.cpp:66/70/78, ballistic_aim.cpp:217/225 and app/ballistic_tilt.cpp:88. `spawnFiredProjectile` and `spawnThrownProjectile` (projectile.cpp:1262-1290) are called only by tests.
- **Body time base.** `step()` sets `out.live.body.prev_position = prev.live.body.position` (physics_world.cpp:1896 and :2003). `buildFrameScene` (shell/frame_scene.cpp:57-60) draws every agent at `lerpPoint(prev_position, position, agent_frac)` and moves a set `aim_target` by the same offset (frame_scene.hpp:126-130, 141-147).
- **Round time base.** The 3D renderer draws a round's head at `lerp(prev_position, position, frac)` (renderer3d_impl.cpp:2055). `seedTrail` (:1097-1121) and `beamMuzzleFromFlight` (:1046-1048) treat `prev_position` at age 0 as "the muzzle". The 2D renderer reads `prev_position` the same way (renderer2d_impl.cpp:392, renderer.cpp:1952).
- **Probe (scene_trace, flat map, medium suit, disc launcher M, mid-air).**
  - Still: the round at tick 610 is at x = 1942 with vx = 138820 mm/s, so its origin is 1942 − 1388 = **554 mm** ahead of the feet at x = 0.
  - Moving at about 7.9 m/s: agent x = 2376 at tick 600 and 2455 at 610. The round is at 4476 with vx = 146737, so its origin is 4476 − 1467 = 3009 = post-step feet 2455 + **554**.
  - So a newborn round's `prev_position` is the muzzle of the post-step pose, while the body is drawn from `prev_position`. The drawn round leads the drawn gun by the tick's displacement at every sub-tick fraction.
- **Ballistic aim.** `ballisticLaunch` (ballistic_aim.hpp:128-147, .cpp:210-232) solves from `O1`/`O2` = `fireLaunchBasis(author, …).origin`. `ballisticAimApplies` (:83-95) needs a warm wrist laser, the large laser on, free heading, the large carrier and a gravity round. The decide path aims at `ballisticAimTarget` (world_step.cpp:298).
  - `BallisticTiltCache::update` (app/ballistic_tilt.cpp:69-100) runs once per tick on the session's tick agents. Its reuse check compares `fireLaunchBasis(agent, previous aim point, id).origin` with `previous->launch.muzzle`.
- **26-10-28-07 probe (scene_trace).** Heavy, mortar, still, level look, aim point (15000, 0, 900), an enemy heavy at x = 15 m.
  - The first press (laser cold) launches with vz = −8895 mm/s, toward the low aim point.
  - The press at 3 s (laser warm) launches with vz = −553 mm/s, onto the view ray's laser mark on the enemy's head.
  - A medium chaingun S held 3 s with the same level look and low aim point launches all 8 rounds with identical velocity (vz = −96981), toward the aim point. So held input is not the cause; the cause is `ballisticAimTarget`.
- **26-10-31-04 arithmetic.**
  - The scene runner's scripted look sets `aim_target` `k_aim_distance_mm` = 10 m out (tools/scene_viewer/scene_runner.hpp:28, scene_runner.cpp:145-159, :381-383).
  - Probe: the medium pistol aimed at a point 15 m out leaves with vy/vx = 8115/827627 = 0.0098 rad over about 14.4 m, so the muzzle sits about 141 mm right of the eye.
  - With a 10 m aim point the round crosses the view ray at 10 m and then keeps about 0.0141 rad to the left. At `fov_deg` 90 across 1280 px (640 px/rad) that is about 9 px, the issue's measurement. The shotgun's "left and up" follows the same way from a muzzle right of and below the eye.
  - In play the aim point is the crosshair pick (renderer3d_impl.cpp:381 `crosshairPick`), so rounds land on the crosshair.
- Issues closed here: `docs/issues/high-26-09-03-22-fire-origin-not-at-muzzle-moving.md` (link projectile.hpp:748), `docs/issues/low-26-10-31-04-side-arm-shots-left-of-crosshair.md` (link weapon_pose_test.cc:858), `docs/issues/low-26-10-28-07-held-fire-ignores-aim-height.md` (link physics_world.cpp:611).
- STATUS "Weapons, projectiles, deployables" and "Arms, animation, rig" ("rounds leave `heldGunMuzzleAnchor`'s muzzle, throws leave `throwOrigin`") describe the pose; the orchestrator adds "at the start of the spawn tick" when this lands.

## Design

- **Rule.** A spawn of a fire, projectile throw or flag throw launches from its pose point translated by `prev_position − position` of the stepped author: where that point is drawn at sub-tick fraction 0. The round then takes its usual first `stepProjectile` in its spawn tick, so `(prev_position, position)` of a newborn round spans the same tick as the body's.
- **One shared function.** `tickStartLaunchBasis(author, basis)` is declared in `src/unbound/physics/action_gate.hpp` and defined in `action_gate.cpp`. Exact integer arithmetic on `ExactLength`: `origin += prev_position − position`; no rounding, no double. It wraps the existing basis functions at their production call sites:
  - `world_step.cpp` :298 (fire, after `ballisticAimTarget`), :352 (flag throw), :395 (projectile throw);
  - `action_gate.cpp` `judgeBasis` for `k_fire`, the flag throw and the projectile throw (not `k_grapple_cast`, not placements);
  - `ballistic_aim.cpp` for `O1` and `O2`, so the solved arc starts where the round starts, and `BallisticLaunch::muzzle` is the moved `O2`;
  - `app/ballistic_tilt.cpp:88`, the reuse check's muzzle, so it compares like with like.

  The basis functions themselves and the two `spawn*Projectile` helpers are unchanged. Many tests build states with `prev_position` unset; wrapping only at the call sites keeps them valid.
- **Why the judge can't drift.** The client predicts its fire through the same `stepWorld` decide path, so its authored origin is the moved one. The judge rebuilds it from the stepped author, whose `prev_position` is the server's own pre-step position, with the same function. Equal when prediction is right; within the 2 m tolerance otherwise, as today.
- **Owner grace.** A forward-moving shooter's round now starts up to one tick of travel behind the post-step muzzle, possibly inside the post-step capsule. `k_owner_collision_grace` (100 ms) already lets a round pass its owner. Rounds separate from the owner at the launch speed, as before.
- **Not changed.** Snapshot layout and wire (`k_snapshot_format_version` stays 76); `FireEvent` fields (the position is now the moved origin, same meaning: "the round's pre-step position"); the remote reconstructor; any presentation pose.
- **Dependency edges.** None new. `app:ballistic_tilt` already depends on `physics:sim` (it calls `fireLaunchBasis` today).
- **Numbers.** No new constants. `k_action_origin_tolerance_mm` (2000 mm) and `k_owner_collision_grace` (100 ms) are read, not changed.

### Public API sketch

New, `src/unbound/physics/action_gate.hpp`, placed right after `flagThrowLaunchBasis`:

```cpp
/// \brief `basis` moved to the start of the tick `author` was just stepped through: `origin`
///   becomes `basis.origin + (author.live.body.prev_position - author.live.body.position)`,
///   exact in whole mm; `aim_target`, `shooter_velocity`, `yaw` and `pitch` are returned as given.
/// \pre `author` is the state step() produced this tick, so `author.live.body.prev_position` is
///   the position it started the tick at (step() sets it; a hand-built state must set it too).
///   The formula is applied to every state; no input is undefined.
/// \detail Reads only `author.live.body.position` and `author.live.body.prev_position`. A still
///   author (`prev_position == position`) gets `basis` back unchanged. The pose points the launch
///   bases start from (`fireLaunchBasis`' muzzle, `throwLaunchBasis`' and `flagThrowLaunchBasis`'
///   throw origin) belong to the post-step pose and translate with the body. Every renderer draws
///   an agent at `lerp(prev_position, position, f)` with the tick's look and its aim point moved
///   by the same offset (shell/frame_scene.hpp `buildFrameScene`). So at `f = 0` the drawn point is
///   the post-step point plus `prev_position - position`, which is this origin within the 1 mm
///   rounding of the pose point. A spawn takes its first `stepProjectile` in the tick it is
///   created, so a round launched from this origin has its `prev_position`, at the tick it first
///   appears, on the point drawn at `f = 0`. The decide path (`stepWorld`), the server judge
///   (`stepAuthored`, `checkAuthoredActions`) and `ballisticLaunch` launch fires, projectile throws
///   and flag throws from this. Grapple casts and placements do not. Pure.
[[nodiscard]] LaunchBasis tickStartLaunchBasis(PlayerState const& author, LaunchBasis basis);
```

Changed Doxygen only (signatures unchanged):

- `fireLaunchBasis` (action_gate.hpp): keep the `\brief`. Append to `\detail`:
  > The decide path and the server judge launch from `tickStartLaunchBasis(author, fireLaunchBasis(...))`. A round flies from its origin toward `aim_target` (`roundDirection`). So, for a still author and a round no force bends, it crosses the eye's view ray at the aim point. Past the aim point it keeps the angle between the origin-to-aim and eye-to-aim lines, on the side opposite the muzzle: a gun held right of the eye puts its rounds left of the view ray beyond the aim point. In play the aim point is what the crosshair covers, so a round lands where the crosshair is. A producer whose aim point lies nearer than what the round hits sees the round a fixed angle off its view.
- `throwLaunchBasis` and `flagThrowLaunchBasis` (action_gate.hpp): append "The decide path and the server judge launch from `tickStartLaunchBasis` of it."
- `stepAuthored` (action_gate.hpp): in "The server origin of an in-time spawn is …", say that for a fire, a projectile throw and a flag throw it is `tickStartLaunchBasis(stepped author, …)` of the named basis. Grapple and placement are unchanged.
- `ballisticLaunch` (ballistic_aim.hpp):
  - `O1 = tickStartLaunchBasis(author, fireLaunchBasis(author, Q, first_projectile_id)).origin`, and the same for `O2` with `T1`;
  - `muzzle` is that `O2`;
  - the `\pre` "`author` is the stepped state" stays.

  `ballisticAimTarget` `\detail`: "The shot's real origin is `tickStartLaunchBasis(author, fireLaunchBasis(author, result, first_projectile_id)).origin`, a third muzzle point near `O2` …". `BallisticLaunch::muzzle`: "The second-pass muzzle `O2` (at the tick's start, `tickStartLaunchBasis`), whole mm."
- `world_state.hpp` decide-path paragraph (:130-137):
  - "a `k_fire` takes `first_projectile_id = …` and then `tickStartLaunchBasis(agent, fireLaunchBasis(post-step agent, …))`";
  - "a projectile `k_arm_throw` takes `tickStartLaunchBasis` of `throwLaunchBasis`";
  - "a flag `k_arm_throw` takes `tickStartLaunchBasis` of `flagThrowLaunchBasis`";
  - placement and grapple sentences unchanged.
- `spawnFiredProjectile` and `spawnThrownProjectile` (projectile.hpp): add one `\detail` sentence: "The origin is `state`'s own pose point; `tickStartLaunchBasis` is not applied (stepWorld applies it)." Delete the `\todo ISSUE 26-09-03-22` line.
- `PlayerControls::aim_target` (unbound/state/controls.hpp:61-64): append:
  > Fires, throws and casts launch toward it, with one exception: a shot from the large carrier with a gravity round while `ballisticAimApplies` holds (the wrist laser warm, the large laser on, free heading) flies onto the laser mark the view ray ends on (`ballisticAimTarget`, physics/ballistic_aim.hpp). So a producer whose view does not look at its aim point (a bot, a script) reaches the aim point with that weapon only while the laser is cold or off.
- `LaunchBasis` (unbound/state/controls.hpp:159-162): "`origin`: a muzzle or the throw origin as drawn at the start of the spawn tick (`tickStartLaunchBasis`, physics/action_gate.hpp), a placement centre or the grapple muzzle".
- `k_aim_distance_mm` (tools/scene_viewer/scene_runner.hpp:26-28): append "Rounds converge on this point and cross the look ray there, so in a scene picture taken past 10 m a right-hand gun's rounds sit a fixed angle left of the frame centre (and above it, for a muzzle below the eye); `fireLaunchBasis` states the rule."

### Blast radius

| Changed file | Target | rdeps (`bazel query 'rdeps(//..., T)' \| grep -c '^//'`) | Kind |
|---|---|---|---|
| `src/unbound/physics/action_gate.hpp`, `ballistic_aim.hpp` | `//src/unbound/physics:sim` | 199 | new decl + docs |
| `src/unbound/physics/world_state.hpp`, `projectile.hpp` | `//src/unbound/physics:types` | 206 | docs |
| `src/unbound/physics/action_gate.cpp`, `world_step.cpp`, `ballistic_aim.cpp`, `physics_world.cpp` | `:sim` (srcs) | relink only | logic; link removal |
| `src/unbound/app/ballistic_tilt.cpp` | `//src/unbound/app:ballistic_tilt` | 14 | one call |
| `tools/scene_viewer/scene_runner.hpp` | `//tools/scene_viewer:scene_runner` | 15 | doc |
| `unbound/state/controls.hpp` | `//unbound/state:controls` | 316 (of 1050 cc targets) | doc only, own last step |
| `src/unbound/physics/kernel_identity_test.cc`, `weapon_pose_test.cc` | tests | – | hash re-pin; link removal |

- Size: 12 files plus 3 issue deletions plus test fallout. All logic is in `physics`. The other three packages get one call (`app`) or doc lines (`tools`, `state`), so the plan exceeds "three modules" only by doc edits.
- The one tree-wide header (`state/controls.hpp`) is a doc-only step of its own, last, so the logic steps rebuild only the physics subtree.
- Expected 40-70 coder turns.

### Derived data

- **Kernel hash `k_kernel_identity_hash`** (`src/unbound/physics/kernel_identity_test.cc:50`, now `0x719ebbdc10effc3b`): **in scope**. A moving shooter's rounds change, so the coder re-pins it and names the new value in the commit message. The orchestrator updates STATUS "Current versions".
- **Snapshot version** 76: unchanged (no layout or range change). **Replay version** 5: unchanged (playback reads recorded snapshots).
- **Hold tables, arm layouts, baked maps**: none.
- **Relation tests and their margins:**
  - `SpawnThrownProjectileTest.LeavesTheThrowersCapsuleBeforeTheOwnerGraceEndsAtPitchMinus60Up` (projectile_test.cc:2424) calls `spawnThrownProjectile` directly, which is unchanged. Unaffected; the throw clearance invariant on `throwOrigin` is stated for a still thrower.
  - `hold_fire_smoke_test`: rested body, displacement 0, unaffected.
- **Tests that compare a moving or falling shooter's origin with the post-step muzzle** follow the behaviour change: likely `muzzle_alignment_smoke_test.cc`, `steep_aim_smoke_test.cc`, `authored_actions_test.cc`, `ballistic_aim_test.cc` (its `suitAt` sets `prev_position = feet`, so mostly unaffected), `app/ballistic_tilt_test.cc` and the net/client action smokes. The coder adapts each to the new rule, keeping its intent, and lists them under "Tests I rewrote or deleted".
- **PLAYTEST:** the orchestrator removes "(ISSUE 26-10-31-04: shots measured about 12 px off in the viewer.)" from P-WPN-47. P-WPN-10, -11, -29 and P-ARM-04 stay (their side-view, barrel and remote parts belong to parts 2 and 3).

## Acceptance criteria

1. `tickStartLaunchBasis` is declared in `src/unbound/physics/action_gate.hpp` with the sketch's Doxygen and defined in `action_gate.cpp` with exact `ExactLength` arithmetic: no `double`, no rounding.
2. `world_step.cpp` sets `fire->basis`, the projectile-throw basis and the flag-throw basis on the decide path through `tickStartLaunchBasis(agent, …)`. Grapple-cast and placement bases are unchanged (diff shows no change on those lines).
3. `judgeBasis` in `action_gate.cpp` derives the server origin of `k_fire`, the flag throw and the projectile throw through `tickStartLaunchBasis(author, …)`; grapple and placement branches are unchanged.
4. `ballistic_aim.cpp` computes `O1` and `O2` as `tickStartLaunchBasis(author, fireLaunchBasis(…)).origin`. `app/ballistic_tilt.cpp`'s reuse check wraps its `fireLaunchBasis` call the same way.
5. `fireLaunchBasis`, `throwLaunchBasis`, `flagThrowLaunchBasis`, `spawnFiredProjectile`, `spawnThrownProjectile` and `spawnFromBasis` have unchanged bodies.
6. The Doxygen edits listed under "Changed Doxygen only" are in place, in `action_gate.hpp`, `ballistic_aim.hpp`, `world_state.hpp`, `projectile.hpp`, `state/controls.hpp` and `scene_runner.hpp`.
7. `k_kernel_identity_hash` is re-pinned, and the commit message names old and new values. `k_snapshot_format_version` is unchanged.
8. The three issue files are deleted, and `grep -rn 'ISSUE 26-09-03-22\|ISSUE 26-10-31-04\|ISSUE 26-10-28-07' src unbound tools tests` is empty.
9. The tests named in the test contract exist and pass. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

All in physics unless named. `tickStartLaunchBasis` is fixed point, so equalities are exact.

**`tickStartLaunchBasis(author, basis)`**
- Still author (`prev_position == position`), any basis: returns `basis` field for field.
- Moving author, displacement `d = position − prev_position`:
  - `result.origin == basis.origin − d` per axis;
  - `aim_target`, `shooter_velocity`, `yaw` and `pitch` are equal to the input's.
  - Classes: `d` positive and negative on each axis, zero on some axes; `|d|` of 1 mm (boundary); `d` of 2 m along one axis (a depenetration-sized step).
- Reads nothing else: two authors equal in `position` and `prev_position` but differing in look, velocity, suit and loadout give equal results.
- No precondition violation is undefined: a hand-built state with `prev_position` left default still yields the formula.

**Decide path through `stepWorld`.** Mid-air shooter with a horizontal velocity of at least 20 m/s on a yaw off the axes, view level and perpendicular to the motion (strafing), aim point on the view ray 50 m out. Covers every suit and one weapon per hold class the suit has (`holdClassForSlot`), plus the arm slot where the suit can carry an arm weapon. The ballistic aim is off (the laser cold, `laser_warmup_ns` 0). For the fire tick, with `A` the produced agent:
- `|A.live.body.position − A.live.body.prev_position| >= 150 mm` (non-vacuous).
- `FireEvent.position == tickStartLaunchBasis(A, fireLaunchBasis(A, effectiveAimTarget(A, aim_target), id)).origin` exactly, with `id` the event's projectile id. The produced round with that id has `prev_position` equal to it.
- Projectile throw (arm grenade, same motion): `FireEvent.position == tickStartLaunchBasis(A, throwLaunchBasis(A, aim)).origin` exactly.
- Flag throw (CTF carrier, same motion). Observable relation, without private constants: the flag projectile's `prev_position` minus `tickStartLaunchBasis(A, flagThrowLaunchBasis(A, aim)).origin` equals the same difference for a still carrier (where `tickStartLaunchBasis` changes nothing).
- Still shooter (grounded at rest, zero velocity): `FireEvent.position == fireLaunchBasis(A, …).origin`, unchanged behaviour.
- Grapple cast while moving: the hook's start is still `grappleLaunchBasis(A, …).origin`, not moved.

**Judge (`checkAuthoredActions` / `stepAuthored`).**
- The action list the decide path produced for the moving shooter above, applied as authored actions, is accepted (no `RejectedAction`) and yields bit-identical rounds and `FireEvent`s. Fire, projectile throw and flag throw each.
- Moving author: an authored fire whose origin is the moved server origin plus an offset of exactly `k_action_origin_tolerance_mm` along one axis passes; plus 1 mm more is refused `k_implausible_origin`. This shows the judge measures from the moved origin.

**`ballisticLaunch`.** Moving heavy, mortar, warm laser, mark on a wall: `launch->muzzle == tickStartLaunchBasis(author, fireLaunchBasis(author, T1, id)).origin`, with `T1` built as the header states. Still heavy: equal to `fireLaunchBasis(...)` of the same point.

**Convergence (26-10-31-04).** Every projectile weapon each suit may carry in each of its carrier slots (hand-held, large, arm; via `weaponFitsLoadout`):
- Setup: still shooter grounded at rest on a flat floor, view level at a yaw off the axes, `aim_target` the eye plus view × 50 m rounded to mm, laser cold. Spin-up weapons get `spin_ns` at their spin-up. Fire one shot; for pattern weapons take the pellet whose `pelletMix` is `{0, 0}`.
- Where the round crosses the vertical plane through the aim point perpendicular to the view, its lateral offset from the aim point is at most `1 mm + 0.5 mm × n + 50 000 mm × (sqrt(3)/2 mm/s) / launch speed`. Here `n` is the ticks flown: origin rounding, per-tick position rounding (`projectile.cpp` rounds positions to whole mm each step) and the velocity rounding bound of `spawnFromBasis`.
- For a round whose body is not `affected_by_gravity`, the vertical offset meets the same bound.
- Rounds that expire, despawn, stick or settle before the plane are skipped; at least one weapon per hold class must reach it.

**Smoke (end to end; lives in `tests/render_sim/` or `src/unbound/app/`, the homes allowed to reach both `physics:sim` and `shell:frame_scene`).** A medium suit skis or jets sideways at about 30 m/s and fires its small-carrier gun. Step it through `stepWorld` and feed the produced agent to `buildFrameScene` as the ego with `agent_frac = 0`, `pose_frac = 0`. Then `muzzlePoint(scene.ego, weaponAimOf(scene.ego), id & 0xFFFFFFFF)` lies within 1 mm per axis of the new round's `prev_position`, and of the `FireEvent` position. Repeat with the arm grenade throw against `throwOrigin(scene.ego, weaponAimOf(scene.ego).frame)`.

**Net (in `src/unbound/net/` beside `client_actions_smoke_test.cc`).** A joined client that fires while moving: its predicted round and the host's round with the same id have equal positions at the first tick both hold. The server's origin does not replace the predicted one.

**Do not test.** The exact displacement or speed numbers, the kernel hash value beyond its existing test, `k_action_origin_tolerance_mm`'s value (use the constant), the 554 mm probe offset, or pixel positions.

## Playtest steps

The orchestrator files this as **P-WPN-58** (next free; WPN ends at 57). World checks at 1280x720.

- P-WPN-58 Moving muzzle (`./play --host`, `/force mode roam`, `/dev_test_map testbed`, medium suit with pistol and chaingun S, then heavy with the default heavy loadout):
  - Ski or jet sideways (strafe) at about 110 km/h on the HUD and fire the pistol, then the chaingun, at a wall about 20 m off. Do it in first person, then third-person port 1, then in a recorded replay at 25 % speed.
    - Correct: every streak starts at the drawn barrel tip and stays where it was fired while you move on.
    - Wrong: streaks start beside or in front of the gun on the side you travel toward. That is the old lead, about 0.3 m at 110 km/h.
    - Over-corrected: streaks start behind the gun, trailing your travel.
  - Same run, throw a grenade (hold F, release). Correct: it leaves the utility arm's hand, not ahead of it.
  - `/force mode ctf`, then `/force map katabatic_ta`; take the enemy flag and throw it while jetting. Correct: it starts at the hand. Known: the flying flag steps per tick (not sub-tick blended).
  - Heavy, mortar, laser on, moving at about 60 km/h: the round lands at the laser dot as it does standing. Wrong: consistently short or long by about a body length.
  - Joined client (second instance `./play --connect 127.0.0.1`), same pistol strafe. Correct: your own streaks start at your muzzle, and no shot is refused (no "refused" line in the console or the event log).

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green.

1. **Declare and define `tickStartLaunchBasis`** (`action_gate.hpp`, `action_gate.cpp`), no callers. Build `//src/unbound/physics:sim`.
2. **Wire the rule** in one commit, because decide path and judge must change together or the action-equivalence tests fail in between:
   - `world_step.cpp` (fire, projectile throw, flag throw);
   - `judgeBasis` in `action_gate.cpp` (fire, flag throw, projectile throw);
   - `ballistic_aim.cpp` (`O1`, `O2`);
   - `app/ballistic_tilt.cpp:88`;
   - the physics Doxygen edits (`action_gate.hpp`, `ballistic_aim.hpp`, `world_state.hpp`, `projectile.hpp`, including the `\todo ISSUE 26-09-03-22` removal).

   Re-pin `k_kernel_identity_hash`. Adapt existing tests that pinned the old origin for a moving or falling shooter, and list them in the report. Commit message names old and new hash.
3. **Close the explained issues.**
   - Append the `k_aim_distance_mm` doc (`tools/scene_viewer/scene_runner.hpp`).
   - Delete the `// ISSUE 26-10-31-04` line in `src/unbound/physics/weapon_pose_test.cc` and the `// ISSUE 26-10-28-07` line in `src/unbound/physics/physics_world.cpp`.
   - Delete `docs/issues/high-26-09-03-22-fire-origin-not-at-muzzle-moving.md`, `docs/issues/low-26-10-31-04-side-arm-shots-left-of-crosshair.md` and `docs/issues/low-26-10-28-07-held-fire-ignores-aim-height.md`.
   - Run `python3 scripts/check_docs_refs.py --check`.
4. **Doc-only edit of `unbound/state/controls.hpp`** (`PlayerControls::aim_target`, `LaunchBasis`). Last, alone: it rebuilds 316 targets.

Parallelism: files are disjoint from `PLAN-remote-short-rounds.md` and the net-18+ plans only if those do not touch `world_step.cpp`, `action_gate.*` or `kernel_identity_test.cc`. The orchestrator checks before running side by side. Parts 2 and 3 below touch other files and may run after this plan or beside it.

## Out of scope / follow-ups

This is part 1 of `fix-muzzle-and-aim-line.md`. The next plans:

- **Part 2, `PLAN-side-view-aim` (closes 26-09-29-19, 26-09-29-20; normal).** Thread the session's optional slice into `weaponAim` and `weaponAimOf`. In a slice, the steep band blends toward the slice end nearer the target.
  - Cost: `unbound/kinematics/weapon_pose.hpp` has 334 rdeps. Non-test callers sit in physics (`action_gate.cpp`, `projectile.cpp`, `grapple_step.cpp`), render (`renderer.cpp`, `renderer3d_impl.cpp`, `renderer2d_impl.cpp`, `entity_effects.cpp`), app (`world_overlays.cpp`, `preview_overlays.cpp`), animation (`view_cover.cpp`, `held_arm_model.cpp`) and tools (`arm_layout`, `bench`). `FrameScene` already carries `slice`.
  - Shape: an API-stable first step (a new overload with an optional slice, old signature kept), then callers by module, possibly two plans.
  - Finding for 26-09-29-20 (a): `detail::aimBasis(aim, heading)` is now reached only by `throwOrigin`, whose heading is the aim's own horizontal, and `speedLanceAxis`, whose forward lies on the view-yaw heading. So its short-vector fallback is unreachable from current callers. The held gun no longer uses it: `heldGunAt` keeps `right` horizontal. Item (a) becomes "document unreachable + test"; (b) is tester work on `steepAimFrame`.
- **Part 3, `PLAN-chaingun-barrel-phase` (closes 26-10-18-14; likely low).** `chaingunSpinAngle` (`src/unbound/animation/weapon_motion.hpp:297-312`) sets its full-spin phase from the wall clock (`now mod period`), not from the shots. Anchor it to the slot's shot count and cooldown so a drawn barrel sits at the ring's top, where `weaponMuzzles` puts the round, on every shot; check the large chaingun's two clusters. Presentation only: no kernel hash change.
- Grapple cast at the tick's start: excluded. The hook's own sub-tick back-extrapolation (`buildFrameScene`) has to be checked first.
- Flying flag drawn without sub-tick blending (`flag.live.position`, renderer3d_impl.cpp:1484): steps per tick. No issue filed; the developer decides.
- Remote moving shooters (a P-WPN-29 variant while moving): a joined client draws remotes from snapshots and rebuilds their rounds from `FireEvent`s. This plan does not claim alignment there.
- The first-person viewmodel aims at the frame's own crosshair pick with the frame's mouselook (`weaponAimForLook`). Its drawn muzzle can differ from the tick pose by the angle the tick's displacement subtends at the aim point (millimetres at normal ranges). Not asserted.
- 26-09-29-00 (b): the 3D projectile head's sub-tick fraction bypasses the per-snapshot hold, so heads can step back after a time-scale drop. Separate, open.
- Architecture note for the developer: `state/controls.hpp` mixes the per-tick control datum with `LaunchBasis` and the action kinds and is included by 316 targets. A doc line there rebuilds a third of the tree. Splitting `LaunchBasis`/`AgentAction` into a leaf header would contain future edits.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (554 mm probe offset, 9 px from 141 mm / 10 m × 640 px/rad, the 50 m bound's three terms).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result (scene_trace: moving and still disc; cold and warm mortar; held chaingun); derived data is listed.
- [x] Playtest and issue IDs are free or exist (P-WPN-58 free; 26-09-03-22, 26-10-31-04, 26-10-28-07, 26-09-29-00, 26-09-29-19, 26-09-29-20, 26-10-18-14 exist); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the tree-wide header edit is a step of its own; the plan fits the size limit (logic in one module).
- [x] Simulation invariants hold: pure `stepWorld`, exact fixed-point shift, affine time untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
