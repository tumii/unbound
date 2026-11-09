# PLAN-merc-flag-grab: a MERC agent takes a MERC flag

Status: ready
Pair: normal
Backlog source: docs/backlog/MINOR1-enable-rabbit.md (part 1 of 4; the draft's `rabbit` preset is ffa on `rabbit_hole`, whose only flag is team 0)
Concept sources: guidance/unbound - gametypes.csv row "tdm / general": "each team as n lifes + every player has 2 spare ones (after team lifes are used up); there is a flag, who holds it scores double". No `guidance/deviation-*.md` or `under-playtest-*.md` touches flags or modes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

In a teamless mode every agent is on team 0 (MERC) and Rabbit Hole's flag is a team 0 flag, so today nobody can take it from its stand and touching it on the ground sends it home.
This plan makes a team 0 flag an enemy flag to every team 0 agent, as two MERC agents already are enemies to each other, so a one-flag free-for-all ("rabbit") can be played at all.

## Scope

- In: a team 0 agent grabs a team 0 flag that is home, dropped or flying (catchable), and never returns or captures it.
- In: the shared predicate `flagIsOwn` that sim and presentation read; `flagHandleable` follows it, so the flag reach pose (`animation/arm_reach.cpp`) reaches for such a flag with no change of its own.
- Out: any scoring for holding or killing (PLAN-flag-score-rules), config keys and presets (PLAN-flag-score-config), scoreboard (PLAN-ffa-score-column).
- Out: map edits, flag art or colours, bot behaviour toward flags, the "Longest pass" stat (it already excludes team 0: `rules/match_stats.hpp` "the same team that is not team 0").

## Current state

- `unbound/kinematics/flag.hpp` `flagHandleable(flag, agent_team)`: `flag.spawn.team_id != agent_team` gives home-or-dropped, else dropped only. For agent team 0 and flag team 0 that is the own-team branch: a home flag is not handleable.
- `src/unbound/physics/flag_step.cpp` `resolveFlagTouches`:
  - CAPTURE picks `own_index` as the first flag with `spawn.team_id == agent.spawn.team_id` (no team 0 exception in code, although the Doxygen in `flag_step.hpp` says "an agent on team 0 has no own flag and never captures").
  - GRAB skips every flag with `flag.spawn.team_id == agent.spawn.team_id`.
  - RETURN takes every flag with `flag.spawn.team_id == agent.spawn.team_id` that `flagTakeable`: a team 0 agent touching a dropped team 0 flag sends it home.
- `unbound/game/game_mode.hpp` `k_merc_team = 0`: "two agents on it are always enemies to each other".
- `maps/rabbit_hole_source/gen_rabbit_hole.py`: one objective, `{"kind": "flag_stand", "team": 0}` in the cavern.
- Users of `flagHandleable`: `flag_step.cpp` (`flagTakeable`) and `src/unbound/animation/arm_reach.cpp:75` only.
- Kernel identity: `src/unbound/physics/kernel_identity_test.cc`, `k_kernel_identity_hash = 0xa1e0ff80cac346f6`, a "six-agent, two-team scenario ... two flag stands".
- STATUS.md "Deployables ... Flag: `physics/flag*.hpp`, `resolveFlagTouches` (capture > grab > return)" describes the pass.

## Design

- Modules: `//unbound/kinematics` (one predicate, leaf header) and `//src/unbound/physics` (`flag_step.cpp`, `flag_step.hpp` Doxygen). No new package edge (`kinematics -> game` is in `scripts/dependency_rules.txt`); `//unbound/kinematics:flag` gains the dep `//unbound/game:game_mode` for `k_merc_team`.
- One rule, one place: `flagIsOwn`. `flagHandleable` and all three branches of `resolveFlagTouches` read it; no branch compares team ids itself any more.
- `stepWorld` stays pure and fixed-point; no state, wire or map format change.
- Behaviour that changes: only pairs of a team 0 agent and a team 0 flag. Every pair with a numbered team on either side keeps today's result.

### Public API sketch

`unbound/kinematics/flag.hpp`:

```cpp
/// \brief Whether `flag` is the own flag of an agent on `agent_team`: `agent_team` is a numbered
///   team (not `k_merc_team`) and equals `flag.spawn.team_id`. A team 0 agent has no own flag: to
///   it every flag, a team 0 flag included, is another team's. Pure; ignores phase.
[[nodiscard]] constexpr bool flagIsOwn(FlagState const& flag, std::uint8_t agent_team);

/// \brief Whether an agent on `agent_team` may grab or return `flag` by touch: a flag that is not
///   its own (`!flagIsOwn`) while `k_home` or `k_dropped`; its own flag while `k_dropped`. False
///   for `k_carried` and `k_flying` whatever the team. The GRAB-or-RETURN target rule of
///   `resolveFlagTouches`. Pure.
[[nodiscard]] constexpr bool flagHandleable(FlagState const& flag, std::uint8_t agent_team);
```

`src/unbound/physics/flag_step.hpp`, `resolveFlagTouches` (signature unchanged; the Doxygen's three rules read):

```cpp
///   (1) CAPTURE -- an agent with `arm_item == k_flag` touching the first flag that is its own
///   (`flagIsOwn`) while that flag is `k_home` returns the flag it carries and releases the arm
///   (`k_captured`); a team 0 agent has no own flag and never captures, also on a map with two
///   team 0 flags; (2) GRAB -- an agent with `armCanHandleFlag(arm_item)` touching a flag that is
///   not its own (`!flagIsOwn`: any flag for a team 0 agent) that is `k_home`, `k_dropped`, or
///   `k_flying` and catchable by it carries it ...; (3) RETURN -- an agent with
///   `armCanHandleFlag(arm_item)` touching its own flag (`flagIsOwn`) that is `k_dropped`, or
///   `k_flying` and catchable by it, returns it home; a team 0 agent never returns a flag.
```

The rest of that Doxygen (order, one action per agent per tick, catch grace, arm release, events) stays as it is.

### Blast radius

- `unbound/kinematics/flag.hpp`, `//unbound/kinematics:flag`: 281 dependents of 1275 targets. The edit is one added function and one rewritten body; it is step 1 alone.
- `src/unbound/physics/flag_step.hpp`, `//src/unbound/physics:sim`: 246 dependents; comment-only edit, in step 2 with the `.cpp`.
- Size: 4 files (`kinematics/flag.hpp`, `kinematics/BUILD.bazel`, `physics/flag_step.cpp`, `physics/flag_step.hpp`), 2 modules, about 25 coder turns.

### Derived data

- Kernel hash: expected unchanged. The identity scenario is two-team with numbered-team flags, and this plan changes results only for a team 0 agent with a team 0 flag. If `kernel_identity_test` fails, the coder does not rewrite the hash: it reports the failing value in the hand-off and stops, because a changed hash means a numbered-team pair changed behaviour.
- Snapshot version, replay version, baked maps, hold tables: untouched (no serialized field, no geometry).
- Existing tests: any case that pins a team 0 agent returning or not grabbing a team 0 flag is now wrong and is the tester's to replace; cases with a team 0 agent and a numbered flag (`TeamZeroAgentGrabsAnyFlag`) stay valid.

## Acceptance criteria

- `flagIsOwn` exists in `unbound/kinematics/flag.hpp` with the Doxygen above; `flagHandleable` and the capture, grab and return branches of `resolveFlagTouches` call it, and no team-id comparison between agent and flag remains in `flag_step.cpp`'s touch pass.
- For every arm item with `armCanHandleFlag(item)`, a team 0 agent touching a team 0 flag that is home, dropped, or flying and catchable ends the tick carrying it, with a `k_grabbed` event of origin k_stand, k_ground or k_air respectively.
- A team 0 agent carrying a team 0 flag and touching a second team 0 flag at home emits no `k_captured` and keeps carrying.
- For numbered teams 1 and 2, capture, grab and return give the same results as before (the existing `flag_step_test` cases for numbered teams pass unedited).
- `k_kernel_identity_hash` in `src/unbound/physics/kernel_identity_test.cc` is not edited by this plan's commits.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`flagIsOwn(flag, agent_team)`:
- Classes: agent team 0 with flag team 0, 1, 2 (always false); agent team t in 1..k_max_teams with flag team t (true) and with another numbered team or team 0 (false). Every `FlagPhase` gives the same answer.

`flagHandleable(flag, agent_team)`:
- Phase x relation table: not own x {home, dropped} true; not own x {carried, flying} false; own x dropped true; own x {home, carried, flying} false. The "not own" rows include the team 0 agent with a team 0 flag.

`resolveFlagTouches`:
- Team 0 agent, team 0 flag: home grab, ground grab, air catch after the owner grace, no catch by the launcher inside `k_flag_owner_catch_grace_ns` (boundary: one tick under and at the grace); never a `k_returned` with an agent; no capture with two team 0 flags.
- Numbered teams: one case each of capture, grab, return to show nothing moved.
- Gates unchanged: armor 0, spawn hold, overcharge, an arm item that cannot handle a flag.
- Smoke: `stepWorld` on a flat map with one team 0 flag stand and two team 0 agents: the first walks onto the stand and carries the flag; it is killed; the flag drops; the second touches it and carries it; the flag never reads `k_home` between the drop and the second grab.
- Do not test: `k_flag_grab_radius_mm` or the grace as numbers, private helpers of `flag_step.cpp` (`flagTakeable`, `flyingFlagCatchable`), the kernel hash value.

## Playtest steps

- P-MOD-66 MERC flag in ffa: `./play --host`, `/force map rabbit_hole`, `/force mode ffa`, `/force bot spawn 0 2`; once with each suit.
  - Correct: walking onto the stand in the cavern picks the flag up and the arm reaches for it on approach; after your death the flag stays where it fell, and you or a bot can pick it up there; a thrown flag can be caught again by you after a moment and by a bot at once; left alone it goes home after `flag_return_s` (60 s).
  - Wrong: the flag stays on the stand when touched, or a touch on the fallen flag sends it home.
  - Over-corrected: in `/force mode ctf` on `skatepark` a player returns the enemy flag or captures without its own flag at home.

## Sequencing

1. `unbound/kinematics/BUILD.bazel`: add `//unbound/game:game_mode` to `:flag`. `unbound/kinematics/flag.hpp`: add `flagIsOwn`, rewrite `flagHandleable` on it with the Doxygen above. Builds and passes on its own (the touch pass still filters by team id, so behaviour is unchanged).
2. `src/unbound/physics/flag_step.cpp`: the three branches read `flagIsOwn`; `src/unbound/physics/flag_step.hpp`: the Doxygen above. Commit message names the behaviour change ("team 0 agents take team 0 flags").

Runs in parallel with PLAN-flag-score-rules (disjoint files). PLAN-flag-score-config's rabbit playtest needs this plan landed.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none here).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data listed. The "hash unchanged" expectation is derived from the scenario's header comment, not measured: the plan tells the coder what to do if it does not hold.
- [x] P-MOD-66 is free (last is P-MOD-65); no issue IDs named; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the shared-header edit is step 1 alone; the plan fits the size limit.
- [x] Simulation invariants hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
