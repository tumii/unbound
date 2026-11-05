# PLAN-ski-lock-steer-feel: lock climb scaled by speed, a gentler and slower lock tilt

Status: ready (starts after PLAN-ski-lock-intent is merged)
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-04.md ("up/down steering on walls while steering too responsive."); issue `docs/issues/high-26-10-31-06-ski-lock-mirror-gate-cycle.md`
Concept sources: guidance/unbound - movement.csv row ",on wall: forward + ski,""wallrun/-slide (accelerate up to normal run speed, slide above)""". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Steering a wall lock up and down with the side keys feels controlled: the climb follows your travel without the stopped-rider swing of issue 26-10-31-06, and a side key tilts the line less steeply (30 instead of 45 degrees) and half as fast.
Wall riding is a core movement of the jetpack-shooter target; a lock that swings by itself or overreacts to a tap makes it unusable in a fight.

## Scope

- In:
  1. The toward (climb) key's tilt scales with the speed along the lock line: the full tilt at `k_ski_min_speed` or faster either way along the line, a share below it, none at rest, signed by the travel. The velocity mirror gate is removed for the climb. Closes issue 26-10-31-06.
  2. The full steer angle `k_ski_lock_steer_angle` becomes 30 degrees.
  3. While a side key steers a lock, the heading chases its command at half the ski heading's gain and max rate; with no key (the line easing back to level, a lock forming) it chases at today's rate.
- Out (non-goals and follow-ups):
  - The away (descend) key keeps today's rule, gate included: a descent speeds up the travel it follows, so it cannot swing. Its documented inversion for a slow backward rider (away rises along the travel below the gate) stays, and is not an issue of this plan.
  - The side keys stay judged from the view's yaw (`skiLockSteer` with `walk_direction_for(dir_x, 0)`): the developer kept the view coupling.
  - No change to the lock entry rule, the assist, the edge, `k_ski_heading_gain`/`k_ski_heading_max_rate` for ground skiing, or the drawn board (it follows the heading and so shows the smaller tilt on its own).

## Current state

On `main` after PLAN-ski-lock-intent (line numbers below are of 8041898, before it; the coder finds the moved code in `src/unbound/physics/ski_step.cpp`'s `skiTickStart`):

- `skiLockSteeredLine(level, normal, up, steer, velocity)` (`src/unbound/physics/ski_field.cpp:180-190`, doc `ski_field.hpp:174-193`): `steer == 0` returns `level`; otherwise `angle = steer * k_ski_lock_steer_angle`, `rise = dot(velocity, level) <= -k_ski_min_speed ? -sin(angle) : sin(angle)`, result `level * cos(angle) + face_up * rise`. It carries `// ISSUE 26-10-31-06` (line 186).
- `k_ski_lock_steer_angle = pi / 4` (`ski_field.hpp:166`); used only by `skiLockSteeredLine` and tests.
- `skiLockSteer(normal, side_walk)` (`ski_field.cpp`, doc `ski_field.hpp:168-178`): `-dot(side_walk, o)` clamped to [-1, 1].
- Heading: rule 5 (today `physics_world.cpp:776-797`, after the intent plan in `skiTickStart`): with a command, `h = stepSkiHeading(base, command, n)`, or `h = command` when `base` is zero or on the one-tick reversal (`lock_flip`). `stepSkiHeading` (`ski_field.cpp:125-145`) turns by `clamp(k_ski_heading_gain * D, +-k_ski_heading_max_rate) * k_physics_tick`, `k_ski_heading_gain = 3/s`, `k_ski_heading_max_rate = 2 rad/s` (`physics/constants.hpp:66-69`), `k_physics_tick = 10 ms` (`unbound/kinematics/tuning.hpp:17`). Ground skiing uses the same function.
- `k_ski_min_speed = 8 m/s` (`unbound/kinematics/suit.hpp:25`).
- The swing (issue 26-10-31-06): a stopped rider holding the toward key slides back down its tilted line to the gate, the tilt mirrors, it climbs along its travel, falls below the gate, the tilt mirrors back; traced period about 2 s on a plumb wall, medium suit, from z 60 m. A hysteresis band on the gate does not end it (the climb always ends at rest, and the slide back reaches the band again); only a climb tilt that vanishes at rest does.
- Tests: `ski_field_test.cc:843-896` (`SkiLockSteeredLineTest`: `TiltsByTheSteerTimesTheFullAngle` and `PositiveSteerRisesAtRestAndAlongTheLine` pass zero velocity and expect a climb tilt at rest; `TheTiltMirrorsFromTheMinimumSpeedBackward` pins the climb gate); `ski_step_test.cc:1425-1850` (`SkiLockSteerStepTest`, rides at `k_ride_vy_mms = 12000`); smoke `src/unbound/app/ski_lock_steer_smoke_test.cc` (60 toward ticks then 120 away ticks, relations only).
- PLAYTEST: P-MOV-05 bullets 2-4 and P-MOV-20 describe the steering ("Judge the 45 degree tilt").

## Design

### Rules

- **Climb (steer > 0):** with `u = dot(velocity, level)`, `s = clamp(u / k_ski_min_speed, -1, 1)`, `t = steer * k_ski_lock_steer_angle * s`; the line is `level * cos(t) + m * sin(t)`. Continuous in the velocity, so a climb that slows ends on the level line and a stopped rider holding the toward key rides a level lock (holds height while the assist is funded, slides with an empty pool like any level lock). No swing, no state.
- **Descend (steer < 0):** today's rule, unchanged.
- **Tilt rate:** on a tick with `lock` and `lock_steer != 0`, rule 5 uses `stepSkiHeadingAt(base, command, n, k_ski_lock_tilt_gain, k_ski_lock_tilt_max_rate)`; on every other tick `stepSkiHeading` as today. The one-tick reversal and the zero-base case are unchanged.

### Numbers

- `k_ski_lock_steer_angle = pi / 6` (30 degrees): developer decision from playtest ("too steep"). Below 90 degrees as `skiLockAssist` needs.
- `k_ski_lock_tilt_gain = k_ski_heading_gain / 2` (1.5/s) and `k_ski_lock_tilt_max_rate = k_ski_heading_max_rate / 2` (1 rad/s): developer decision ("too fast", half today's). In `physics/constants.hpp` beside the ski heading constants.
- The climb's full-tilt speed is `k_ski_min_speed` (8 m/s), the speed the gate already used.

Derived (recomputed, for the playtest and the reviewer):
- From level to the full 30 degrees (0.524 rad): the first turn rate is `min(1.5 * 0.524, 1.0) = 0.785 rad/s`, under the cap, so the tilt approaches exponentially with time constant 1/1.5 = 0.67 s: 63 % (19 degrees) after 0.67 s, 95 % after 2 s. Today: 45 degrees, capped at 2 rad/s for the first 0.06 s, then time constant 0.33 s: 63 % (28 degrees) after about 0.34 s.
- Vertical speed at full tilt riding 12 m/s along the line: `12 * sin 30 = 6 m/s` (today `12 * sin 45 = 8.5 m/s`); at 20 m/s: 10 m/s (today 14.1 m/s).
- Release (no key) from 30 degrees: chased at the ski rate, offset 0.524 rad, `3 * 0.524 = 1.57 < 2` rad/s, time constant 0.33 s.
- Switching from the toward to the away key: offset up to 60 degrees (1.05 rad), `1.5 * 1.05 = 1.57 > 1` rad/s, so the first 0.37 rad turn at the 1 rad/s cap, then exponential.

### Files

`src/unbound/physics/constants.hpp`, `ski_field.hpp/.cpp`, `ski_step.hpp/.cpp` (rule 5 text and call), plus test adaptations. One module, no new dependency edge, no wire or format change.

### Public API sketch

`src/unbound/physics/constants.hpp` (beside `k_ski_heading_max_rate`):

```cpp
/// \brief How fast a lock's heading chases a side key's tilted line, per radian of offset: half
///   the ski heading's gain (engineering choice, tuned by playtest).
inline constexpr PerSecondF64 k_ski_lock_tilt_gain = k_ski_heading_gain / 2.0;

/// \brief The limit on a lock heading's turn rate while a side key tilts it, rad/s: half the ski
///   heading's (engineering choice, tuned by playtest).
inline constexpr PerSecondF64 k_ski_lock_tilt_max_rate = k_ski_heading_max_rate / 2.0;
```

`src/unbound/physics/ski_field.hpp`:

```cpp
/// \brief As `stepSkiHeading`, with `gain` and `max_rate` in place of `k_ski_heading_gain` and
///   `k_ski_heading_max_rate`.
/// \pre As `stepSkiHeading`; `gain > 0`; `max_rate > 0`.
/// \detail Turns `heading` toward `command` about `normal` by `clamp(gain * D, -max_rate,
///   +max_rate) * k_physics_tick`; every property of `stepSkiHeading` holds with these rates
///   (unit result in the plane, at most `max_rate * k_physics_tick` from the projected heading,
///   no overshoot, the D = +-pi tie-break). `stepSkiHeading(h, c, n)` returns exactly
///   `stepSkiHeadingAt(h, c, n, k_ski_heading_gain, k_ski_heading_max_rate)` (bit for bit). Pure.
[[nodiscard]] Vec3<double> stepSkiHeadingAt(Vec3<double> const& heading,
                                            Vec3<double> const& command,
                                            Vec3<double> const& normal, PerSecondF64 gain,
                                            PerSecondF64 max_rate);

/// \brief The angle a fully steered lock line makes with the level line, radians (30 degrees,
///   engineering choice, tuned by playtest). Below 90 degrees because `skiLockAssist` needs a
///   heading with a level part.
inline constexpr double k_ski_lock_steer_angle = std::numbers::pi / 6.0;

/// \brief The lock line `level` tilted up or down the face by `steer`.
/// \pre `isSkiLockFace(normal, up)`; `normal`, `up`, `level` unit; `level` perpendicular to
///   `normal` and to `up` (a `skiLockLine` result); `-1 <= steer <= 1`.
/// \detail `steer == 0` returns `level` unchanged (bit for bit). With `m` the in-face up direction
///   (`up` minus its `normal` part, normalized) and `u = dot(velocity, level)`:
///   - Climb, `steer > 0`: `s = clamp(u / k_ski_min_speed, -1, 1)`, `t = steer *
///     k_ski_lock_steer_angle * s`, result `level * cos(t) + m * sin(t)`. The line rises along the
///     travel: along `level` when `u > 0`, along `-level` when `u < 0`; by the full `steer *
///     k_ski_lock_steer_angle` from `|u| >= k_ski_min_speed`, by the share `|u| / k_ski_min_speed`
///     of it below, and not at all at rest (`u == 0` returns a line equal to `level`). The result
///     is continuous in `velocity`, so no velocity flips it: a climb that slows ends on the level
///     line, and a stopped rider holding the key rides a level lock.
///   - Descent, `steer < 0`: `e = steer * k_ski_lock_steer_angle`, result `level * cos(e) + m *
///     sin(e)`, with the `m` term negated when `u <= -k_ski_min_speed`: it falls along the travel
///     at that speed or faster backward, along `level` below it (a descent speeds up the travel it
///     follows, so it never swings).
///   The result is a unit vector perpendicular to `normal` with a positive dot with `level`; its
///   angle to `level` is `|t|` when climbing and `|steer| * k_ski_lock_steer_angle` when
///   descending. Pure.
[[nodiscard]] Vec3<double> skiLockSteeredLine(Vec3<double> const& level, Vec3<double> const& normal,
                                              Vec3<double> const& up, double steer,
                                              Vec3<Speed> const& velocity);
```

`src/unbound/physics/ski_step.hpp`, `skiTickStart` rule 5, the sentence on the command becomes:
"With a command, `h = stepSkiHeadingAt(base, command, n, k_ski_lock_tilt_gain, k_ski_lock_tilt_max_rate)` while `lock` and `lock_steer != 0` (a side key tilts the lock), `h = stepSkiHeading(base, command, n)` otherwise, or `h = command` when `base` is zero, or when `lock`, `prev.live.body.ski_locked` and `dot(base, level) < 0` [the reversal text unchanged]."
The key-release sentence stays true (with no key the line returns to level at the ski rate).

### Blast radius

| Changed header | Target | Reverse deps (of 1160) |
|---|---|---|
| `physics/constants.hpp` | `//src/unbound/physics:types` | 210 |
| `physics/ski_field.hpp`, `physics/ski_step.hpp` | `//src/unbound/physics:sim` | 203 |

Both are a sim change's unavoidable cost; the plan edits each header once (step 1 the declarations and constants, step 2 only `.cpp` files and `ski_step.hpp`'s doc). Size: 5 non-test files in one module plus test adaptations; about 50 coder turns.

### Derived data

- Kernel hash: the identity scenario holds side keys on staggered cycles and may hold one while locked; run `kernel_identity_test` after step 2 and re-pin only on failure, both values in the commit message.
- No snapshot, replay, wire, map or layout change. The drawn board's tilt follows the stored heading and needs no change.
- Relation tests whose margins the new numbers shrink (all relations, no literal; the coder runs them and adapts only on failure, keeping intent):
  - `SkiLockSteerStepTest.TheSideKeysClimbAndDescendATerrainHalfPipe` compares with a twin after 0.25 s: the climb tilt then reaches `30 * (1 - e^(-0.375))` = 9.4 degrees (today about 26 degrees); positive, so the sign of the comparison holds.
  - `...TheAwayKeyLeavesATerrainPipeLockForSkiingWithinTheExitBound` needs the 60-degree contour (x 3464 mm on `z = x^2 / 4000`) from x 4500 mm within 2 s: about 2.1 m of height at a tilt that reaches 16 degrees after 0.5 s at 12 m/s plus gravity along the descent; expected inside 1.5 s, margin unmeasured.
  - `ski_lock_steer_smoke_test.cc`: 0.6 s toward key (tilt reaches 18 degrees), then 1.2 s away; relations only.

## Acceptance criteria

1. Stopped rider (plumb structure wall, every suit, locked at rest with z at 60 m, ski and attach held, the toward key held 15 s): after the first second, no tick has `velocity.z > 0`, and z at 15 s is at most z at 1 s (no swing; the issue's trace rose 0.4 to 0.6 m per swing).
2. Riding at `k_ride_vy_mms` (12 m/s, above `k_ski_min_speed`) on a plumb wall, a terrain face and a terrain half pipe, the toward key ends higher and slower than its no-key twin and the away key lower (`expectSteersAgainstATwin` keeps passing).
3. Travelling backward along `level` at 12 m/s or faster (S held), the toward key climbs along the travel (`TheTowardKeyStillClimbsWhenTravellingBackwardWithSHeld` keeps passing).
4. A slow backward rider (between 0 and `k_ski_min_speed` along `-level`) holding the toward key rises along its travel (new; today it falls).
5. `skiLockSteeredLine` with `|u| >= k_ski_min_speed` and `steer = +-1` makes the angle `k_ski_lock_steer_angle` with `level`, and `k_ski_lock_steer_angle` is 30 degrees (the documented contract).
6. On a tick whose `prev` is locked and skiing, that stays locked, with a side key held and no line reversal (neither S nor the view crosses the line's sign), the stored heading turns by at most `k_ski_lock_tilt_max_rate * k_physics_tick` plus one stored-heading quantum; on such a tick with no key, a turn larger than that is allowed (the release eases at the ski rate).
7. `stepSkiHeadingAt(h, c, n, k_ski_heading_gain, k_ski_heading_max_rate) == stepSkiHeading(h, c, n)` bit for bit.
8. `docs/issues/high-26-10-31-06-ski-lock-mirror-gate-cycle.md` is deleted and the `// ISSUE 26-10-31-06` line in `ski_field.cpp` is gone; `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

`skiLockSteeredLine` (unit, `ski_field_test.cc`):
- `steer == 0`: returns `level` bit for bit for any velocity (kept).
- Climb `steer > 0`: classes `u = 0` (equals `level`), `0 < u < k_ski_min_speed` (rises along `level`, angle `steer * angle * u / k_ski_min_speed` within 1e-9), `u >= k_ski_min_speed` (full angle), `-k_ski_min_speed < u < 0` (rises along `-level`: `dot(result, up) < 0`, angle by the share), `u <= -k_ski_min_speed` (full angle, mirrored). Boundaries: `u` at `+-k_ski_min_speed` and 0.001 mm/s inside and outside give angles continuous across each (difference within 1e-6 rad). Continuity: across a sweep of `u` from `-2 * k_ski_min_speed` to `+2 * k_ski_min_speed` the angle to `level`, signed by `dot(result, up)`, is monotone non-decreasing for `steer > 0`.
- Descent `steer < 0`: today's classes (falls along `level` below the gate, mirrored at and beyond `-k_ski_min_speed`).
- Every case: unit, perpendicular to `normal`, positive dot with `level`, on plumb, 60.5-degree and slightly overhanging lock faces.
- Precondition violations (`|steer| > 1`, non-unit inputs): undefined, not tested.

`stepSkiHeadingAt` (unit): equals `stepSkiHeading` bit for bit at the ski constants over a sweep of offsets including +-pi; at the lock constants each turn is at most `k_ski_lock_tilt_max_rate * k_physics_tick`, never overshoots, and a command equal to the heading returns the heading.

`step()` (`ski_step_test.cc`): acceptance 1 (from z 60 m, 15 s, every suit), 4 (via `step()`, every suit), 6 (every suit, with the stored-heading quantum as tolerance, derived from `k_attach_normal_scale`), and the steer and release comparisons of acceptance 2-3.

Smoke: `ski_lock_steer_smoke_test.cc` keeps its scenario (KeyMapper, `egoContextFrom`, `stepWorld`, toward then away key along a wall, every suit); no new smoke file.

Must not be tested: 30 degrees or 1.5/s as literals outside the one contract check of acceptance 5 (derive from the constants), exact heights or speeds, the time constants above.

## Playtest steps

New step P-MOV-22 (P-MOV-21 is taken by PLAN-ski-lock-intent):

- P-MOV-22 Lock steer feel (`./play --host`, map `skatepark`, 3D first person, `speed_unit kmh`, default keys, light then heavy): ride a wall-run wall of the upper floor's midline line (ski + W, looking along it) at speed.
  - Tap the side key toward the wall: the line tilts up gently, about two thirds of the way in under a second, and you climb at most about half your speed upward. Hold it: you climb until your speed runs low, then ride level at the new height. Wrong: a jerk upward, or no climb. Over: so slow that a tap does nothing.
  - Stop on the wall (let the climb run out) and keep holding the toward key for 10 s: you stay at your height while energy lasts, then slide down steadily. Wrong: you rock back and forth (the old 2 s swing).
  - Hold the away key, then release: you descend, gaining speed, and the line eases level noticeably faster than it tilted.
  - Judge the 30 degree tilt and the slower tilt rate in a fight (ride, aim, steer).

Rewrites the orchestrator applies on landing:
- P-MOV-05 bullet 3 becomes "Stop on a wall and hold the toward key: you hold your height (energy draining), then slide down when empty. Wrong: a climb from a standstill, or a swing."
- P-MOV-20 "Judge the 45 degree tilt" becomes "Judge the 30 degree tilt".

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green.

1. Add `k_ski_lock_tilt_gain` and `k_ski_lock_tilt_max_rate` to `constants.hpp`; add `stepSkiHeadingAt` to `ski_field.hpp/.cpp` and make `stepSkiHeading` call it with the ski constants. No behaviour change: `kernel_identity_test` passes unchanged. Commit.
2. In `ski_field.cpp`, rewrite `skiLockSteeredLine` to the climb and descent rules above, set `k_ski_lock_steer_angle` to `pi / 6`, update its Doxygen; remove the `// ISSUE 26-10-31-06` line and delete `docs/issues/high-26-10-31-06-ski-lock-mirror-gate-cycle.md`. In `ski_step.cpp`'s `skiTickStart`, use `stepSkiHeadingAt` with the lock tilt constants while `lock && lock_steer != 0`; update rule 5's text in `ski_step.hpp`. Run the suite; adapt the tests that pinned the climb at rest or the climb gate (`SkiLockSteeredLineTest.TiltsByTheSteerTimesTheFullAngle`, `PositiveSteerRisesAtRestAndAlongTheLine`, `TheTiltMirrorsFromTheMinimumSpeedBackward`) and any other the suite names, keeping intent; list them under "Tests I rewrote or deleted". Run `kernel_identity_test`; re-pin only on failure, both values in the commit message. Commit.

Runs only after PLAN-ski-lock-intent is merged (it needs `ski_step.cpp`); no other plan may edit `ski_field.*`, `ski_step.*` or `constants.hpp` at the same time.

## Open questions

None. Decided with the developer: the climb scales with speed (no hysteresis state); the full steer angle is 30 degrees; a side key tilts at half the ski heading's gain and rate; the view coupling of the side keys stays.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
