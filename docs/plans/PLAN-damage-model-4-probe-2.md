# PLAN-damage-model-4-probe-2: second measurement round on the part 4 probe branch

Status: done (round 2 measured on branch `worktree-agent-a64e02b4157daf43d`, head `1ae71d0`; branch kept until plan 4b is ready)
Pair: normal
Backlog source: the damage model series (`PLAN-damage-model-handover.md`, part 4). Developer, 2026-11-07, after the first probe round:
- "Ski turn at contacts": while skiing, each surface contact first turns the velocity up to 30 degrees toward that face, speed kept, and the contact rule takes only the rest.
- "Accept: falls hurt, rarely kill."
Concept sources: none beyond the handover's part 4 rule.
Owner of the plan: planner + developer.

**This plan is not merged.**

**Orchestrator**
- Run the coder only, on the existing probe branch `worktree-agent-a64e02b4157daf43d` (worktree `/ai/unbound/.claude/worktrees/agent-a64e02b4157daf43d`, head `6ac1d6f`).
- No tester, no reviewer, no merge, and no docs.
- Hand the planner the new head commit, then keep the branch until 4b is ready.

**Coder**
- Read `PLAN-damage-model-4-probe.md` (rules R1-R6, already on the branch) and `tools/course_dims/probe_results/part4.txt` (round 1) first.
- Implement R6′ and R7 below, rerun the measurements, append round 2 to the results file, commit, and stop.
- Do not fix tests, re-pin hashes or edit docs.

## Goal

Round 1 showed that the rule works on open ground. Three tutorial half-pipe courses fail, though: a skier at about 9.4 m/s loses its speed at the seams between pipe segments, because the contact with the next segment's face removes the normal speed. Round 1 also showed that a straight-down (90°) ski landing gets no turn: the body has no tangential velocity and, on its first engaged tick, no ski heading.

This round extends the ski turn to every surface contact while skiing (the developer's decision) and gives the straight-down turn a direction. Then it measures again.

## Current state (on the branch at `6ac1d6f`)

- R6 (the ski turn at tick start) is in the agent step right after `new_v = ski_hold.velocity;`.
  - It acts when `ski.engaged && !ski.lock`, against `ski.surface.normal`.
  - Its fallback direction is `ski.heading` projected onto the surface plane. On a body's first engaged tick that heading is zero (`SkiStart::heading` is `prev.live.body.ski_heading` while not engaged), so a straight drop is not turned. Round 1 showed this: the floor rows at 90° with ski cost the same as without.
- R2: `body_contacts.cpp`'s `resolve_wall` and `resolve_impact` call `resolveContactVelocity(new_v, n, k_impact_bounce_fraction)` and accumulate `impact_demand` and `removed_normal_speed` (round-1 commit; read the diff `git diff 97122dc 6ac1d6f -- src/`).
- `keys.view_forward` (horizontal unit vector of the view yaw) is available in the agent step (`physics_world.cpp`, `MoveKeys const keys = moveKeys(...)`).

## Design

**Shared turn.** Factor the R6 rotation into one function in `physics_world.hpp/.cpp`, used by both R6′ and R7:

```cpp
/// \brief `velocity` turned toward the plane with unit normal `normal` by at most `max_turn_rad`,
///   keeping its magnitude, when it moves into the plane (dot < 0); unchanged otherwise.
/// \detail With s = |velocity|, w = −dot(velocity, normal), α = asin(min(1, w / s)),
///   α' = max(0, α − max_turn_rad), and t̂ = the unit of velocity's in-plane part, or else the unit
///   of `fallback`'s in-plane part, the result is s·(cos α'·t̂ − sin α'·normal). It is unchanged
///   when w <= 0, s == 0, or both in-plane parts are shorter than 1e-9 of their vectors' scale.
Vec3<Speed> skiTurnVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal,
                            Vec3<double> const& fallback, double max_turn_rad);
```

**R6′ (the tick-start turn).** It is R6 calling `skiTurnVelocity(new_v, ski.surface.normal, fallback, k_ski_turn_per_tick_rad)`. The fallback is `ski.heading` when that has an in-plane part, else `keys.view_forward`.

**R7 (the turn at contacts).** `resolveBodyContacts` gains `bool ski_engaged` and `Vec3<double> ski_fallback` (the same fallback as R6′). When `ski_engaged`, `resolve_wall` and `resolve_impact` first set `new_v = skiTurnVelocity(new_v, n, ski_fallback, k_ski_turn_per_tick_rad)` against the contact's own normal n. The contact rule (R1/R2) then resolves what is left, and its w is the one that counts for `impact_demand` and `removed_normal_speed`.
- Rubber patches still come first and are unchanged.
- Pass `ski.engaged && !ski.lock` as `ski_engaged`, as R6 does. A locked wall-run keeps today's behaviour.

The limit is the same 30° per contact. A tick with two contacts can turn twice, by design: each surface the field meets turns the velocity.

## Measurements

Append a section `# Round 2 (R6′, R7)` to `tools/course_dims/probe_results/part4.txt`, with the same four subsections as round 1:
1. `## contact_probe`: the full output of `bazel run -c opt //tools/course_dims:contact_probe`.
2. `## physics and tutorial tests`: `bazel test //src/unbound/tutorial:tutorial_map_test //src/unbound/physics/... //unbound/kinematics/... --keep_going --test_output=errors`. For each failing case, give the assertion line, expected vs actual, truncated at 20 lines. State the wall time of `tutorial_map_test`.
3. `## all tests`: the failing targets of `bazel test //... --keep_going` not listed in 2.
4. `## notes`. In particular:
   - whether each of the three pipe courses (`EverySuitDashesAcrossThePipeHole`, `ALightRiderSkiingAroundTheHoleOnTheLeftWallReachesTheTopFloor`, `EverySuitRidesFromTheCatchSegmentIntoSegmentTen`) passes;
   - whether `ALightRiderWithoutADashFallsIntoThePipeHole` still passes (the lesson needs the dash);
   - the ski-lock tests' results.

Expected run time: the probe takes under a minute (`-c opt`); the tests take the usual suite time.

## Acceptance criteria

1. The branch builds (`bazel build //...`).
2. `skiTurnVelocity`, R6′ and R7 are implemented as written, and R6 calls the shared function.
3. The results file has the round 2 section, committed on the branch ("probe: part 4 round 2, ski turn at contacts (not for merge)").
4. Nothing is merged.

## Test contract

None (measurement branch).

## Playtest steps

None. The developer may play the branch.

## Sequencing

1. `skiTurnVelocity`, with R6 rewritten onto it, and R6′'s fallback. Build.
2. R7 in `resolveBodyContacts` and its caller. Build.
3. Measurements, append, commit.

## Open questions

None.

## Out of scope / follow-ups

- 4b: the real change, written from rounds 1 and 2.
