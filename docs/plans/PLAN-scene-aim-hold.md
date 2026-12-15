# PLAN-scene-aim-hold: a scripted shooter whose aim target is gone keeps its aim

Status: ready
Pair: low
Backlog source: docs/backlog/advent-learning-improve-10.md ("fix IN GENERAL that after a kill, the bot snaps to zero (wherever that is) with its view, that looks highly unnatural, let it aim where it did before, if the pitch is large, it may smoothly look back at the horizontal.")
Concept sources: none (scene tooling, not game design).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

First of three plans for the video-10 rework: this one, then `PLAN-lesson-pair-grid.md` (independent, may run in parallel), then `PLAN-advent-10-rework.md` (waits for both).

## Goal

In `scene_replay`/`scene_viewer` scripts, an agent that aims at another agent (`aim_at`, `aim_lead`) snaps its view to its scripted `look` (default yaw 0, pitch 0) when the target dies, because dead agents leave `world.agents`. In first-person captures this reads as a jerk to an arbitrary direction, and any shots fired afterwards go that way too. From now on the shooter keeps its last view, and a steep pitch eases back toward level.

## Scope

- In: `sceneInputsForTick` resolves a winning `aim_at`/`aim_lead` whose target is absent from `world.agents` with the hold rule below. Its header contract changes to match. ISSUE 26-12-14-17 closes.
- Out:
  - Stopping fire after a kill. Scripts choose when to fire; video 10's scripts do that in `PLAN-advent-10-rework.md`.
  - `aim_point` and plain `look` ticks are unchanged.
  - Game bots (`src/unbound`) are untouched.
  - Re-capturing the footage of older advent videos.

## Current state

- `tools/scene_viewer/scene_runner.cpp` `sceneInputsForTick` (about line 421). For each agent it resolves aims in this order:
  - a winning `aim_lead` with a live target goes through `leadAim`/`laggedAim`;
  - else an `aim_point`;
  - else a live `aim_at` target goes through `facingCapsule`;
  - else `aim_target = aimTargetFor(agent, view_yaw, view_pitch)`, where `view_yaw`/`view_pitch` are what `inputForTick` resolved from the scripted `look`s. That is the agent's spawn yaw/pitch when it has no `look`, and is usually 0/0.
- `liveAgent` looks agents up by `agent_id`. `src/unbound/physics/world_step.cpp:1141` erases agents with `armor <= 0`, so a killed target is absent from the next tick on.
- Contract text: `tools/scene_viewer/scene_runner.hpp` lines 128–162. It says "A winning `aim_at` on an absent agent takes the look-ray rule" and "A winning `aim_lead` whose target is dead or absent takes the look-ray rule, as `aim_at` does".
- Winner rule: `aimLeadForTick`/`aimAtTargetForTick`/`aimPointForTick` (`scene_script.hpp` lines 883–915). The greatest `at_ms` wins, and on a tie `aim_lead` beats `aim_at`, which beats `aim_point`. Exactly one of the three has a value when any aim action has started.
- `laggedAim` (`scene_aim_lead.hpp`) is the existing first-order lag: `α = 10 / (lag_ms + 10)`, `p0 + llround(α (target − p0))`.
- Angles: `unbound/common/angle.hpp`. A turn is 65536 quanta, so 10° = 1820.44 quanta. Pitch is an `int16` clamped to ±16384.
- Tests that pin the old rule, which the tester rewrites: `scene_aim_lead_inputs_test.cc` `APrunedTargetTakesTheLookRay`, and `scene_runner_test.cc` `AWinningAimAtOnAnAbsentAgentTakesTheLookRayOverAnEarlierAimPoint`.
- Issue: `docs/issues/low-26-12-14-17-scene-aim-at-lost-target-turns-away.md`, linked from `scene_script.hpp:160` (`\todo ISSUE 26-12-14-17`).

## Design

One change in `scene_runner.cpp`, plus two constants and the contract text in `scene_runner.hpp`. No new files, no new dependencies.

Hold rule. It applies when the winning aim action is an `aim_lead` (`aimLeadForTick` has a value) or an `aim_at` (`aimAtTargetForTick` has a value) and its target is not in `world.agents`. The entry is then:
- `view_yaw = agent.live.look.view_yaw` (held exactly);
- `view_pitch = p0 + llround(α (clamp(p0, −k_scene_aim_hold_pitch_band, +k_scene_aim_hold_pitch_band) − p0))`, with `p0 = agent.live.look.view_pitch` and `α = 10 / (k_scene_aim_hold_level_ms + 10)`. A pitch inside the band is held. A pitch outside it approaches the band edge smoothly, one first-order step per tick, until rounding stops it within `ceil(0.5 / α)` quanta of the edge;
- `aim_target = aimTargetFor(agent, view_yaw, view_pitch)` with those values;
- the laser rules are unchanged (`script.laser` still applies; no `aim_lead` tap).

The rule is stateless: it reads only the agent's current view, so a replay of the same script gives the same inputs. A target that was absent from the start (for example a wrong index) also holds the spawn view. This is acceptable, because such scripts were broken before.

Constants, in `scene_runner.hpp`, both engineering choices:
- `inline constexpr std::int16_t k_scene_aim_hold_pitch_band = 1820;` (10°, the "large pitch" threshold).
- `inline constexpr std::int64_t k_scene_aim_hold_level_ms = 300;` (the easing time constant; α = 1/31).

### Public API sketch

`sceneInputsForTick`'s signature is unchanged. Its `\detail` replaces the two look-ray sentences quoted under Current state with this:

```cpp
/// \brief Pitch half-band, in angle quanta (10 degrees), inside which a held aim keeps its pitch.
///   Engineering choice.
inline constexpr std::int16_t k_scene_aim_hold_pitch_band = 1820;
/// \brief Time constant, ms, of a held aim's pitch easing toward the band. Engineering choice.
inline constexpr std::int64_t k_scene_aim_hold_level_ms = 300;

/// ... (unchanged text up to the aim rules) ...
///   Held aim: when the winning aim action (`aimLeadForTick` or `aimAtTargetForTick` has a
///   value) names an agent absent from `world.agents` (dead and pruned, or never spawned), the
///   entry keeps the acting agent's own current view instead of the look ray of the scripted
///   `look`: `view_yaw = agent.live.look.view_yaw`; with `p0 = agent.live.look.view_pitch`,
///   `b = k_scene_aim_hold_pitch_band` and `α = 10 / (k_scene_aim_hold_level_ms + 10)`,
///   `view_pitch = p0 + llround(α (clamp(p0, -b, b) - p0))`, so a pitch with `|p0| <= b` is
///   kept exactly and a steeper one moves toward the nearer band edge by α of its excess per
///   tick, never crossing it; `aim_target = aimTargetFor(agent, view_yaw, view_pitch)`. A
///   later scripted `look` does not override a held aim, just as it never overrides a live
///   `aim_at`. `controls.laser_held` follows the `script.laser` rule only. An `aim_point`
///   that wins is unaffected.
/// \pre `world.agents` non-empty.
[[nodiscard]] WorldInput sceneInputsForTick(SceneScript const& script, WorldState const& world,
                                            std::int64_t tick);
```

### Blast radius

- `//tools/scene_viewer:scene_runner` (testonly): 40 reverse dependencies (`bazel query 'rdeps(//..., //tools/scene_viewer:scene_runner)'`), all in `tools/` and `tests/`. Nothing in `src/` includes it.
- Size: 2 files changed (`scene_runner.hpp`, `scene_runner.cpp`), 1 issue file deleted, 1 `\todo` link removed from `scene_script.hpp`. 1 module. About 20 coder turns.

### Derived data

- No kernel hash, snapshot version or map changes. Scene inputs are not sim state.
- Scene trace tests (`scene_trace_test` in `tools/scene_viewer/BUILD.bazel`, `# expect` lines) and advent capture checks can move only where a shooter's target dies and the scene goes on. If a `bazel test //tools/scene_viewer/...` expectation moves, the coder runs that scene and re-pins it, naming each moved line and the reason in the commit message.
- Older advent capture scripts that use `aim_at`/`aim_lead`: 03, 04, 05 (branch-only footage) and 08 `flag.sh`. They are not re-run here; their checks pin lines before the kills. Video 10's own scripts are re-pinned by `PLAN-advent-10-rework.md`.

## Acceptance criteria

- With an `aim_at` or `aim_lead` winning on an absent target, the entry's `view_yaw` equals the agent's `live.look.view_yaw`. Its `view_pitch` follows the formula above, and its `aim_target` is `aimTargetFor` of those.
- With the target present, every output is bit-identical to today's (live `aim_at`, live `aim_lead`, `aim_point`, no aim action).
- `docs/issues/low-26-12-14-17-scene-aim-at-lost-target-turns-away.md` is deleted, and `grep -rn "26-12-14-17" tools src docs` finds nothing.
- `tools/run_tests.sh` is green.

## Test contract

`sceneInputsForTick` (build a world as the existing `scene_aim_lead_inputs_test.cc` does, then drop the target from `world.agents`):
- Classes:
  - winner `aim_at` with the target absent;
  - winner `aim_lead` with the target absent, with a lag of 0 and above 0;
  - winner `aim_point` with an earlier `aim_at` on an absent agent (aim_point still wins: the point is used and the view comes from `look`);
  - target present (unchanged behaviour);
  - target absent and a later `look` action (the held view wins).
- Pitch boundaries (`b` = the band constant; use relations, not the literal): `p0 = 0`, `p0 = b`, `p0 = −b` (held exactly); `p0 = b + 1` and `p0 = −b − 1` (moves by at most 1 quantum and never past the band edge); `p0 = 16384` and `−16384` (moves toward the band edge, the result strictly between `b` and `p0`).
- Iterating the step (feeding the output pitch back as `p0`) from `p0 = 16384` is monotone non-increasing, never below `b`, and ends within `ceil(0.5 / α)` quanta of `b`.
- `view_yaw` is equal to the agent's yaw for yaws 0, 1, 32768 and 65535.
- `aim_target` equals `aimTargetFor(agent, out_yaw, out_pitch)`.
- Rewrite the two tests named under Current state to the new contract.
- Smoke (scene_runner level): a two-agent script where agent 0 runs `aim_at:1@0` with disc taps until the target dies. Agent 0 has no `look` action, and the target stands where the facing yaw is far from 0, e.g. 90°. After the death tick the agent's view yaw stays within 1 quantum of its yaw on the death tick for the rest of the run, and is not near 0.
- Do not test the numeric value of the two constants or the step size beyond the relations above.

## Playtest steps

None. Nothing here needs a human eye beyond what the tests assert. Video 10's playtest step covers the look.

## Sequencing

1. `scene_runner.hpp`: the two constants and the contract text. `scene_runner.cpp`: the hold branch, before the look-ray fallback. Delete the issue file and the `\todo ISSUE 26-12-14-17` line in `scene_script.hpp`. Build `//tools/scene_viewer/...`.
2. Run `tools/run_tests.sh`. Re-pin any scene expectation that moved, as described under Derived data.

This plan can run in parallel with `PLAN-lesson-pair-grid.md` (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise (a pure input rule); derived data listed.
- [x] Playtest: none, by reason.
- [x] Issue ID exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; size small.
- [x] Simulation invariants untouched (tool-side input only).
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
