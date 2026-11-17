# PLAN-arm-lift-turn: the utility arm turns into its switch lift instead of jumping

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (pose continuity, VF-12 part 2c); ISSUE 26-11-08-05
Concept sources: none (presentation only; no `guidance/` row covers the utility arm's idle motion, no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

During a tube switch the empty utility arm's hand segment jumps a quarter turn (hanging down to straight back) within 4.5 ms and jumps back at the end, so the arm teleports.
The developer accepts the lifted pose (runway decision 22) and wants a movement toward it: the drawn arm turns into the lift at a bounded rate and turns back after the switch, through the arm follower that already carries every other change of the arm's pose.

## Scope

- In: the arm follower (`resolveArmFollow`) follows the arm through the tube lift; while the lift is on, the drawn arm may turn at `k_switch_lift_turn_rad_s`.
- In: `measureLiftArmClearance` measures the turning arm (how long a switching gun is inside it, and the return turn), and the tube report prints that.
- In: ISSUE 26-11-08-05 closed (pose accepted).
- Out: `armPose`, `tubeLiftWeight`, `k_switch_lift_blend` and the `k_switch_lift` keyframe stay as they are: the authored target still jumps; only the drawn arm lags behind it.
- Out: the two-segment arm (still not followed); the tube table and its search objective.
- Out: making the gun wait for the arm (the simulation's switch time is fixed).

## Current state

- `src/unbound/animation/arm_pose.hpp/.cpp`: the idle arm is `blend(FK(k_idle), FK(k_switch_lift), L)`, `L = tubeLiftWeight(state, now, presentation)`.
- `src/unbound/animation/arm_rig.hpp` `armKeyframeDirections`: `k_idle` is `{leaning, back, (0, 0, -1)}`, `k_switch_lift` is `{leaning, back, back}`, `back = (0, -1, 0)`: the two differ in the hand segment only, by 90 degrees.
- `src/unbound/animation/tube_switch.hpp`: `k_switch_lift_blend = 0.03` (4.5 ms of 150 ms); `tubeLiftWeight` is 1 while any tube gun is more than that share from both ends of its path. The `// ISSUE 26-11-08-05` line sits above `tubeLiftWeight`.
- `src/unbound/animation/arm_follow.hpp/.cpp` `resolveArmFollow`: "Not followed: `P.segment_count != 3` or `tubeLiftWeight(state, now, presentation) > 0`. The entry becomes invalid; nullopt." So the lift is drawn exactly as authored, and the arm snaps at both of its ends. Otherwise `allowed = dt * (max(entry.rate_rad_s, rate) + k_arm_follow_floor_rad_s)` (540 deg/s floor) and each segment direction is `slewedAxis` toward the goal. Called once per frame per drawn agent by `render/renderer3d_impl.cpp` `resolveArmFollows`; the drawn arm reads `heldArmFollow`.
- `src/unbound/animation/tube_layout.hpp/.cpp` `measureLiftArmClearance(layout, keys)` returns `LiftArmClearance{mm, ms, lift}` for the blended arm at 1 ms steps. Readers: `src/unbound/animation/tube_switch_test.cc` (`EXPECT_GE(lift.mm, 0.0)`), `tools/arm_layout/tube_search.cpp` (the report line "lift arm %.1f (%.0f ms, lift %.2f)"), its description in `tools/arm_layout/tube_search.hpp`.
- `unbound/modelling/suit/tube_arms.hpp` (the `k_tube_rows` comment): "Asserted: the utility arm, blended from `k_idle` toward `k_switch_lift` by the lift weight at every 1 ms, keeps clear of the gun box on both paths (`measureLiftArmClearance`); least per suit and slot: ...".
- `docs/issues/low-26-11-08-05-*.md`: "Done when an empty utility arm stays close to the pack during a tube switch's lift, or the developer accepts the pose."

## Design

One module (`src/unbound/animation`) plus the report tool and one comment in `unbound/modelling`. No sim, wire, thread or config change; the follower's memory stays in the renderer.

**Follower.** In `resolveArmFollow`:
- "Not followed" is `P.segment_count != 3` only.
- With `lifting = tubeLiftWeight(state, now, presentation) > 0`: `allowed = dt * max(max(entry.rate_rad_s, rate) + k_arm_follow_floor_rad_s, lifting ? k_switch_lift_turn_rad_s : 0)`.
- Everything else (snap, waypoint rule, on-target test) unchanged. The return after the switch runs at the floor rate (90 degrees in 167 ms).

**Measure.** `measureLiftArmClearance` models that motion on a fresh switch: the hand segment turns from its idle to its lift direction at `k_switch_lift_turn_rad_s` from the switch's start and stays; after the switch it turns back with the gun at its path ends.

Probes (BASE `4d2b768`):
- `generated/probe/arm-lift-3/`: the turning arm against every suit, slot and gun. With a quarter turn in 90 ms (1000 deg/s) a switching gun is inside the arm for at most 0 ms on the light, 3 ms on the medium (medium slot, chaingun M) and 11 ms on the heavy (medium slot); the return turn keeps at least 205.0 / 25.0 / 88.8 mm. Faster turns shorten it (heavy: 2 ms at 10 ms, 0 at 5 ms); an arm that never lifts is inside for up to 13 ms. Rule fixed before the run: the slowest turn of the tested set with at most 17 ms (one frame at 60 Hz) inside on every suit; 90 ms was the slowest tested. Sanity: the production blend reproduced `arm-lift-2`'s 206.3 and 205.0 mm exactly.
- `generated/probe/arm-lift-4/`: `armSweepBlocked` is false between the idle and the lift directions in both orders on every suit at view pitches -89, -60, -30, 0, 30, 60, 89, so the follower's waypoint rule never detours the lift.

Numbers:

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_switch_lift_turn_rad_s` | 1000 deg/s in radians | probe `arm-lift-3` (quarter turn in 90 ms) | `tube_switch.hpp` |
| `k_switch_lift_inside_max_ms` | 17.0 | one frame at 60 Hz (engineering) | `tube_layout.hpp` |

### Public API sketch

`src/unbound/animation/tube_switch.hpp`:

```cpp
/// \brief The rate (radians per second; 1000 degrees per second) at which the drawn utility arm
///   may turn while a tube switch lifts it (`resolveArmFollow`): a quarter turn of the hand
///   segment in 90 ms, slow enough to read as a movement, fast enough that a switching gun is
///   inside the arm for less than a frame (`measureLiftArmClearance`). Engineering.
inline constexpr double k_switch_lift_turn_rad_s = 1000.0 * std::numbers::pi / 180.0;
```

`k_switch_lift_blend`'s comment loses "checked by `measureLiftArmClearance`" and gains "the drawn arm follows this target at `k_switch_lift_turn_rad_s`".

`src/unbound/animation/arm_follow.hpp`, `resolveArmFollow` `\detail`, the changed parts:

```cpp
///   - Not followed: `P.segment_count != 3`. The entry becomes invalid; nullopt.
///   - Snap: (unchanged)
///   - Otherwise, with `lifting = tubeLiftWeight(state, now, presentation) > 0` and `allowed =
///     (pose_ns - last_ns) * 1e-9 * max(max(entry.rate_rad_s, rate) + k_arm_follow_floor_rad_s,
///     lifting ? k_switch_lift_turn_rad_s : 0)`: (rest unchanged)
///   ... Consequences: no segment turns by more than `allowed` in a followed, unsnapped step;
///   while the authored pose moves only by its own timed motion (one branch of `armPose`, fixed
///   ends) and no tube switch lifts the arm, the result stays nullopt at any frame rate; through
///   a tube switch's lift the authored idle arm jumps by its hand segment's quarter turn
///   (`k_switch_lift_blend`) and the drawn arm turns after it: toward the lift at up to
///   `k_switch_lift_turn_rad_s` while `lifting`, back at the floor rate after it, so a lift
///   shorter than the turn never reaches the lifted pose; (rest unchanged)
```

`src/unbound/animation/tube_layout.hpp`:

```cpp
/// \brief The most 1 ms samples of a fresh tube switch a switching gun may be inside the turning
///   utility arm: one frame at 60 Hz.
inline constexpr double k_switch_lift_inside_max_ms = 17.0;

/// \brief The turning utility arm against a switching gun: `inside_ms` how many 1 ms samples of
///   the switch have the arm inside the gun box, `return_mm` the least distance over the arm's
///   turn back after the switch.
struct LiftArmClearance {
    double inside_ms;
    double return_mm;
};

/// \brief The utility arm, turning into its switch lift as the arm follower draws it on a fresh
///   switch, against the folded gun box of `layout`'s gun on both switch paths of `keys`, pitch
///   0, zero motion.
/// \detail The arm at hand direction `h` is `armForward` from the utility root
///   (`detail::weaponArmRootOn(state, torso, 1)`) with the first two segment directions of
///   `armKeyframeDirections(k_idle, suit, 1)` and `h` as the third; its distance to a box is the
///   least `liftBoxDistance - segment_radius` over 41 evenly spaced points of each segment axis
///   (negative: inside, at most minus the segment radius). With `h_0`, `h_1` the hand directions
///   of `k_idle` and `k_switch_lift`, `D` the suit's switch duration in ms:
///   - `inside_ms`: the number of `t` in `0, 1, ..., D` (ms) at which the arm at `h =
///     slewedAxis(h_0, h_1, k_switch_lift_turn_rad_s * t / 1000)` has a negative distance to the
///     incoming or the outgoing box at switch share `t / D`;
///   - `return_mm`: the least distance, over `i = 0..40`, of the arm at `h = slewedAxis(h_1, h_0,
///     (i / 40) * angle(h_0, h_1))` to both boxes at share 1.
///   Pure.
/// \pre `layout` from `tubeLayoutState`; `keys`' directions unit within 1/1000.
[[nodiscard]] LiftArmClearance measureLiftArmClearance(TubeLayoutState const& layout,
                                                       TubeSwitchKeys const& keys);
```

`unbound/modelling/suit/tube_arms.hpp`, the `k_tube_rows` comment, the sentence from "Asserted: the utility arm" to "heavy medium 73.8 (149 ms, lift 0.22)." becomes: "Asserted: a switching gun is inside the utility arm, which turns into `k_switch_lift` at `k_switch_lift_turn_rad_s`, for at most `k_switch_lift_inside_max_ms` samples of a switch, and the arm's turn back clears the gun (`measureLiftArmClearance`); measured: light 0 ms, medium 3 ms, heavy 11 ms."

`tools/arm_layout/tube_search.cpp`: the report line becomes `"%s %-20.*s lift arm inside %.0f ms, return %.1f mm"` with `lift.inside_ms`, `lift.return_mm`; `tube_search.hpp`'s description of that line follows.

### Blast radius

- `tube_switch.hpp` (`//src/unbound/animation:tube_switch`): 167 dependents. One new constant and one comment: sequencing step 1, alone.
- `unbound/modelling/suit/tube_arms.hpp`: a comment only, in the same first step (it rebuilds most of the tree once).
- `arm_follow.hpp` (`:arm_follow`): 15 dependents, Doxygen only. `tube_layout.hpp` (`:tube_layout`): 10 dependents, the struct's fields change (readers: one test, one tool).
- Size: 8 files plus the issue file; one module, one tool, one comment; about 50 coder turns.

### Derived data

- None of hold tables, layouts, baked maps, kernel hash, snapshot version: nothing the simulation or the tube search reads changes (`measureLiftArmClearance` is reported, not part of the search objective: `tube_search.cpp` prints it only).
- Tests whose contract changes (the tester's): `tube_switch_test.cc` `EverySlotGunsSwitchPathsStayInReachAndLogTheirClearance` (its lift assertion), `arm_follow_test.cc` cases that pin "not followed during the lift".
- `docs/STATUS.md`'s arm paragraph, if it states that the lift is not followed (orchestrator).

## Acceptance criteria

- `resolveArmFollow` returns directions (not nullopt) on the frames after a fresh tube switch starts for an agent with an empty utility arm, each hand-segment step at most `allowed`, and reaches the lifted pose; after the switch it turns back at no more than the floor rate; holds for the light, medium and heavy.
- With no tube switch, `resolveArmFollow`'s results are unchanged (same values as on the parent commit for the same inputs).
- A two-segment arm is still not followed.
- `measureLiftArmClearance(...).inside_ms <= k_switch_lift_inside_max_ms` and `.return_mm >= 0` for every suit, tube slot and gun of `tubeSlotGuns`.
- `tools/arm_layout --tubes --report` prints the new lift line for every gun.
- `docs/issues/low-26-11-08-05-*.md` and the `// ISSUE 26-11-08-05` line in `tube_switch.hpp` are gone.
- The `tube_arms.hpp` comment states the measured figures the test output shows.

## Test contract

`resolveArmFollow` (additions; existing classes stay):
- Lift start: entry on the idle pose, a tube switch started (`tubeLiftWeight > 0`), frames 5 ms apart: every result is engaged until the hand segment has turned the quarter turn; per step the hand segment turns by at most `allowed` (the documented formula) and by `allowed` exactly while further than that from the target; the first two segments stay on target.
- Lift reached and held: once on target the result is nullopt while the lift lasts.
- Return: after the last gun's path ends the hand turns back at `dt * k_arm_follow_floor_rad_s` per step (no authored rate) and ends on the idle pose.
- A lift shorter than the turn (the switch interrupted so that `tubeLiftWeight` falls to 0 early): the arm turns back from where it is; no snap.
- Frame rate independence of the bound: the same switch at 2 ms and at 16 ms steps both satisfy the per-step bound.
- Not followed: a two-segment arm during a lift (entry invalid, nullopt).
- Each of the three suits.

`measureLiftArmClearance`:
- For every suit, slot and gun: `inside_ms` in `[0, D + 1]`, at most `k_switch_lift_inside_max_ms`; `return_mm >= 0`.
- Relation: `inside_ms` is 0 on the light.
- Not to be tested: the measured 3 and 11 ms, the turn rate's value, the sample counts.

Smoke: a world stepped through a tube switch on the heavy with the follower resolved every frame at 60 Hz: the drawn arm (`armPose` with `motion.utility_arm = heldArmFollow(...)`) never moves its hand segment by more than `allowed` between frames and is on the idle pose again 400 ms after the switch.

Not to be tested: `k_switch_lift_blend`, the keyframe directions, internal entry fields beyond the documented ones.

## Playtest steps

- P-ARM-57 Arm lift (each suit, third person from the side and from behind, empty utility arm; switch between the two tube guns, and on the heavy `sword,chaingun_s,impaler_m,pistol,mortar,railgun` with `switch:2`, `switch:4`, `switch:3`): the arm's hand segment swings back and up as the switch starts and swings down again after it. Correct: a quick, visible swing; at most a single frame with the gun through the arm on the medium and heavy. Wrong: the hand segment popping between two poses; the arm going through the carry or throw pose on its way; the arm staying up after the switch. Over: a swing so slow that the gun visibly passes through the arm for several frames.

## Sequencing

1. `tube_switch.hpp`: `k_switch_lift_turn_rad_s`, the `k_switch_lift_blend` comment, the issue line removed; `tube_arms.hpp` comment with the figures of the probe (0, 3, 11 ms). Delete the issue file. Builds alone.
2. `tube_layout.hpp/.cpp`: the constant, the struct, the new measure. In the same commit the two readers so the tree builds: `tools/arm_layout/tube_search.cpp/.hpp` (report line) and the one use in `tube_switch_test.cc` (replace the `lift.mm` assertion by the two documented ones; the tester owns the rest of that file).
3. `arm_follow.hpp/.cpp`: the follower change.
4. Run `tools/arm_layout --tubes --report`, compare the lift lines with the `tube_arms.hpp` comment, correct the comment if a figure differs.

Disjoint from the suit-mesh plans. Not in parallel with another plan on `arm_follow`, `tube_layout` or `tube_switch.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`tube_layout` gains no edge: `slewedAxis` is in `thruster_slew.hpp`, `:tube_layout` gains the dep `:thruster_slew`, a header-only leaf over `common:vec3` and `modelling:suit`).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: the probe turned the arm continuously from the switch's first instant; the follower starts on the first frame after it, so at 60 Hz one frame can show the gun through the arm on the medium and heavy (the idle arm is inside for at most 13 ms of a switch). Interrupted switches (several guns mid-path) were not measured. The look.
