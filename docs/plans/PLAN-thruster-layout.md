# PLAN-thruster-layout: search orb positions until every orb's field of fire is strictly clear, then assert it

Status: ready
High pair: no
Backlog source: docs/backlog/remodelling-prompt.md, "Step 2: model the thrusters" (plan 2b of step 2; runs after docs/plans/PLAN-thruster-orbs.md is merged)
Concept sources: as PLAN-thruster-orbs (`csvs/unbound - armors - public summary.csv` ",general,…" and ",style,…"; `csvs/unbound - numbers - armors.csv` ",#thrusters,2,4,8"; `csvs/unbound - movement.csv` "… you can jet/dash in 26 different directions").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Inherits PLAN-thruster-orbs D1 to D9 and P1 to P7. They are restated here only where this plan acts on them:
- D2 (developer): "strict. it is fine to un-compact the clusters … the heavy may be bulkier (also in the x axis, it should be roughly capsule sized). that said, 50cm sounds rather far; if staggering the thrusters helps (not directly aligned in y), that is totally fine. the main goal for the main thrusters is that they WORK, the rough double v form is desired, but not the must … if in doubt, implement, test/fotograph and send to the developer." Strict on the 26 jet directions, for every orb against the body (arms excluded), the pack and every other orb, at rest.
- D5 (developer): a direction with "no reasonable firing solution (none or single thrusters firing)" is a defect: "fix it (call the developer when in doubt)".

## Planner decisions for this plan

- L1 Positions are found by a deterministic greedy descent from PLAN-thruster-orbs' first-pass rows, run by a tool. They are not hand-tuned. The tool's output is pasted into `k_suit_geometry_inputs`.
- L2 The objective is lexicographic: (number of strict-field violations, compactness score). The score is integer mm:
  - the sum over right twins of the L1 distance from the first-pass position, with movement toward the back (`forward` decreasing) counted double;
  - plus 4 × the amount by which an orb pokes outside its suit's capsule radius horizontally (`sqrt(right² + forward²) + r - describe(type).radius`, when positive).
  This encodes "compact" and "roughly capsule sized" as preferences, not limits.
- L3 Every candidate keeps PLAN-thruster-orbs R1 to R7, so the draft's placement words still hold. The pack's lower edge follows the inner mains (R2), so moving them moves the pack: `backpack_bottom_up = L.up + r`, `backpack_bottom_half_right = L.right + r`.
- L4 Coverage is asserted after the strict fields hold. For every suit, each of the 26 world exhausts, in every pose of the pose set, `thrusterPodPoses` fires at least `k_thruster_min_firing` orbs. The search does not optimise coverage; a coverage failure is a stop condition for the developer (D5).
- L5 This plan's art round judges the fields of fire, the clipping and the compactness. The orb and pack look were judged in PLAN-thruster-orbs.

## Goal

The draft promises that every orb can fire along every jet direction its role allows, without its flame passing through the suit, the pack or another orb. This plan makes that promise true for all three suits and turns it, plus "at least two orbs fire for every direction, also when leaning", into tests. Those positions are then what the high-detail refit (step 4) meshes around.

## Scope

- In:
  - `thrusterPlacementRelationsHold` (R1 to R7 as one constexpr predicate).
  - The layout-search library and binary under `tools/thruster_layout/`.
  - The searched rows (positions and the two derived pack fields).
  - The strict-field and coverage assertions replacing PLAN-thruster-orbs' measurement.
  - The kernel-hash update if the throw origin moves again.
  - The art round on `thruster_orbs_a_fields.sh`.
- Out (do not add):
  - Changing the forbidden sets, the cones, the fire rule, the orb or pack shapes, the flame length or margins.
  - Adding roles or orbs.
  - Optimising coverage inside the search.
  - Housings (step 4); arms (step 3).

## Current state (after PLAN-thruster-orbs)

- `unbound/modelling/suit/suit_geometry.hpp`: `ThrusterLayout`/`ThrusterPlacement`, `derivedThrusters(layout)`, the first-pass rows, and R1 to R7 as separate static_asserts in `k_suit_geometries`' block.
- `unbound/modelling/suit/body_proportions.hpp`: the pack fields; `buildBody(p)` is constexpr, so it can be called at run time.
- `src/unbound/animation/thruster_firing.hpp`: `thrusterFieldViolations(parts, pods, length)`, `suitThrusterFieldViolations`, `thrusterFiring`, `buildThrusterClearance`.
- `src/unbound/render/entity_effects.hpp`: `thrusterPodPoses`.
- The measured test (PLAN-thruster-orbs A8) logs the violations and coverage, asserting nothing. Read its last log before starting; it is the baseline.
- `tools/` has no thruster tool. Tools may depend on `//unbound/...` and `//src/unbound/...` libraries (as `tools/scene_viewer` does).

## Design

### `thrusterPlacementRelationsHold` (modelling)

- In `suit_geometry.hpp`, R1 to R7 (PLAN-thruster-orbs Design §Placement relations) become one constexpr predicate over `(type, body proportions, layout)`.
- `k_suit_geometries`' block static_asserts it per row, replacing the separate asserts. The semantics are unchanged.
- `describe(type)` supplies the thruster count and the role set for `type`.

### The search (`tools/thruster_layout/`)

- `layout_search.hpp/.cpp`, target `//tools/thruster_layout:layout_search` (cc_library). Deps: `//unbound/modelling:suit`, `//unbound/common/suit` (as needed), `//src/unbound/animation:thruster_firing`, and the render target holding `entity_visual_tuning.hpp`.
- `search_main.cpp`, target `//tools/thruster_layout:search` (cc_binary). Usage: `bazel run //tools/thruster_layout:search -- --suit light|medium|heavy [--verbose]`. It prints the row's `.thrusters = {...}` initializer and the two pack fields as C++ ready to paste, then the violation count and the score. With `--verbose` it also prints every remaining violation as `role side direction(o,f,u) obstacle`.
- Evaluation of a candidate `(body, layout)`: `violations = thrusterFieldViolations(buildBody(body), derivedThrusters(layout), 3000 mm)`. The flame length is the render's `k_thruster_flame_length_mm` (`src/unbound/render/entity_visual_tuning.hpp`), read directly; the library depends on the render target that holds that header.
- Moves:
  - For each right twin `q` in table order, each axis in the order right, forward, up, each step in {10, 20, 40, 80} mm, and each sign (`-` first), move `right[q].center` along the axis.
  - A move of the inner main pair also re-derives the two pack fields (L3).
  - A move is admissible iff `thrusterPlacementRelationsHold` and `right > 0` hold after it.
- Descent:
  - Evaluate every admissible move. Take the one with the smallest (violations, score); ties go to the earliest move in the order above.
  - Apply it if strictly better than the current state; repeat until no move improves. Deterministic.
- Starts, all run, best final kept (fewest violations, then score, then start order):
  - (s1) the first-pass row;
  - (s2) s1 with every back orb (`thrusterBone == k_chest`) moved back by `K = 1.6 r + 5`;
  - (s3) s1 with the k-th main pair (table order) moved outward by `k * K / 2`;
  - (s4) s2 and s3 combined.
- API: `searchThrusterLayout(type) -> SearchResult {BodyProportions body; ThrusterLayout layout; std::size_t violations; I64 score;}`. Runtime is unconstrained, but evaluations should reuse the early-exit sampling `flameObstaclePart` already allows.

### Coverage (asserted, L4)

- Pose set per suit:
  - rest (zero `BodyMotion`);
  - `root_pitch = +k_air_lean_max` and `-k_air_lean_max`;
  - `root_roll = +k_air_lean_max` and `-k_air_lean_max`;
  - the standing `bodyMotionTarget` at view pitch +60° and at -60°.
- For each pose and each of the 26 world exhausts `w = normalized(jet direction)` (heading `(0, 1, 0)`; `state.body.jetting = true`; the force breakdown's thrust along `-w`), the number of firing orbs in `thrusterPodPoses` is at least `k_thruster_min_firing`.

### Simulation

- Moving the inner mains moves the pack bottom, but `arm.root` reads `backpack_top` and `backpack_rear`, which do not depend on the mains. So the throw origin should not move.
- If `kernel_identity_test` fails anyway, update the hash in its own commit with the message "sim change: throw origin follows the searched pack (PLAN-thruster-layout)" and say why in the report.

### Demotion

- As PLAN-thruster-orbs, families (b) and (d) only. Its "Demoted" table moves to ISSUES at that merge. New entries go in this plan's table.

Demoted (filled by the coder):

| Family | Test / assert | Suit | Measured |
|---|---|---|---|

### Public API sketch

```cpp
// unbound/modelling/suit/suit_geometry.hpp

/// \brief Whether `layout` and the pack fields of `body` satisfy PLAN-thruster-orbs' placement
///   relations R1..R7 for suit `type` (role set and order for `type`, mirror pairs and count
///   `2 * describe(type).thruster_count`, disjoint balls, the inner mains under the pack's lower
///   edge and spanning it, the steep and flat main steps, the shoulder at the shoulder edge and
///   chin height behind the back, the hip at waist height inward of the shoulder behind the waist,
///   the ankle orbs' sides and shared height, the pack's taper and rounding), each exactly as the
///   relation is written there. Pure, constexpr. \pre `type` valid.
[[nodiscard]] constexpr bool thrusterPlacementRelationsHold(suit::SuitType type,
    BodyProportions const& body, ThrusterLayout const& layout);

// tools/thruster_layout/layout_search.hpp

/// \brief A searched layout and its pack-adjusted body proportions, with its remaining strict-
///   field violation count and compactness score (PLAN-thruster-layout L2).
struct SearchResult { BodyProportions body; ThrusterLayout layout; std::size_t violations;
                      I64 score; };

/// \brief The compactness score of `layout` for suit `type` (L2): the sum over right twins of
///   `|Δright| + |Δup| + (Δforward < 0 ? 2 : 1) * |Δforward|` from the first-pass row's twin of the
///   same index, plus `4 * max(0, ceil(sqrt(right² + forward²)) + pod_radius -
///   describe(type).radius)` per twin. Integer mm. \pre `type` valid; `layout` has the role set of
///   `type`'s first-pass row.
[[nodiscard]] I64 layoutScore(suit::SuitType type, ThrusterLayout const& layout);

/// \brief The best layout the descent of PLAN-thruster-layout Design §The search finds for
///   `type`, from starts s1..s4. Every state it visits satisfies `thrusterPlacementRelationsHold`;
///   `result.violations == thrusterFieldViolations(buildBody(result.body),
///   derivedThrusters(result.layout), k_thruster_flame_length_mm * mm).size()`; `result.violations` is at
///   most the first-pass row's count; `result.score == layoutScore(type, result.layout)`. Every
///   body field other than `backpack_bottom_up` and `backpack_bottom_half_right` equals the
///   suit's row. Deterministic: two calls return equal results. \pre `type` valid.
[[nodiscard]] SearchResult searchThrusterLayout(suit::SuitType type);
```

## Acceptance criteria

Each holds for every suit.

- B1 The thruster layout and the two pack fields of each row are the search tool's output, or a hand edit of it that is logged in the plan's run log with the reason. `thrusterPlacementRelationsHold` is static_asserted per row.
- B2 `suitThrusterFieldViolations(suit, 3000 mm)` is empty: asserted, replacing the measured log.
- B3 Coverage (Design §Coverage) is at least `k_thruster_min_firing` for all 26 exhausts in all 7 poses: asserted.
- B4 PLAN-thruster-orbs A4 still holds (the light's up-back case).
- B5 The tool builds, runs deterministically and prints paste-ready rows. Its library test finds a zero-violation light layout.
- B6 `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. The three `thruster_orbs_*` scripts are rerun at both sizes for the art critic.

## Test contract

- `thrusterPlacementRelationsHold`:
  - True for every suit row.
  - For one row per relation group, a hand-made variant that breaks exactly one relation gives false: the inner main lifted by 1 mm off the pack edge; M as flat as it is steep; the shoulder's outer edge moved by more than `r`; the hip above `chest_joint_up`; the inner ankle's `up` differing from the outer's; the pack's bottom wider than its top.
- `layoutScore`: 0 for the first-pass row; a move back by `d` scores `2 d` and a move forward by `d` scores `d`; an orb pushed horizontally outside the capsule by `e` adds `4 e`.
- `searchThrusterLayout`:
  - Deterministic (two calls equal).
  - The result satisfies `thrusterPlacementRelationsHold`; `violations` is the documented recount and not above the first-pass count; `score == layoutScore`; the body differs from the row only in the two pack fields.
  - Light: `violations == 0`.
  - Medium and heavy runs are not required in the test (cost); the rows' B2 assertion covers them. May be `size = "large"`.
- B2 and B3 as assertions, in place of PLAN-thruster-orbs' measured test (same inputs; failure messages name suit, pose, exhaust, role, side and obstacle).
- Must not be tested: the searched positions or pack values, the step sizes, the start order beyond determinism, run time.

## Playtest steps

Settings as PLAN-thruster-orbs Playtest (`./play --host`, `testbed`, `suit_model = body`, third person, `bind_up` on E, a second client watching), each suit, 1280×720 then 1920×1080.

1. Hover, then jet in each of the eight horizontal directions with and without E (up) and Space (down).
   - Correct: in every direction at least two orbs fire. No flame passes through the suit, the pack or another orb. Flames leave the dishes exactly against the thrust.
   - Wrong: a direction with one or no flame; a flame through an orb.
2. Fly fast forward and sideways (lean), and hover looking down.
   - Correct: as step 1. Orbs whose flame would cross another orb or the body go dark and keep aiming.
3. Judge the silhouette from behind and the side.
   - Correct: the heavy's mains read as two nested V's (or an equally tidy cluster); the orbs sit close to the body.
   - Wrong: the clusters stand far off the back.
   - Over-corrected: orbs pressed so tight that dishes face into each other at rest.

## Sequencing

1. **Relations predicate (green).** Lift R1 to R7 into `thrusterPlacementRelationsHold`, static_assert it per row, and remove the separate asserts. Tests.
2. **Search tool (green).** `layout_search` library (`layoutScore`, `searchThrusterLayout`), `search` binary, BUILD files, and the library test (light). Run `bazel run //tools/thruster_layout:search -- --suit light|medium|heavy --verbose` and save the outputs in the run log.
3. **Rows (green).** Paste each suit's result into `k_suit_geometry_inputs` (positions and the two pack fields). Rebuild and fix any demotion fallout (families b, d). If `kernel_identity_test` fails, update the hash in its own commit (Design §Simulation).
4. **Assertions (green).** Turn PLAN-thruster-orbs' measured test into B2 and B3.
5. **Pictures.** Run the three `thruster_orbs_*` scripts at both sizes into `/tmp/unbound_sv/thruster_layout/` for the art critic.

Steps 1 and 2 can run in parallel with work that does not touch `suit_geometry.hpp`. The plan cannot run in parallel with any plan touching `unbound/modelling/suit/` or the thruster animation files.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator, who forwards it to the developer: "if in doubt, implement, test/fotograph and send to the developer"):
- (1) For some suit, the best search result still has violations. Paste it anyway (the strict assertion stays a measured log for that suit only, marked in the test). Run `thruster_orbs_a_fields.sh` for that suit, and report the `--verbose` violation list grouped by (role, side, direction, obstacle) with the picture paths.
- (2) B2 holds but B3 fails. Report suit, pose, exhaust and firing count, plus pictures of that case (`thruster_orbs_a_fields.sh` with the matching action string, or the nearest case). Do not change the fire rule.
- (3) Any layout that satisfies B2 needs a relation of R1 to R7 broken (seen as the descent stalling on a relation boundary with violations left). Report which relation and how far.

## Out of scope / follow-ups

- Step 4 meshes housings, yokes and the pack integration around these positions.
- If the developer accepts a residual after a stop: a per-role exception list in `thrusterFieldViolations` (not designed here).
- Optimising coverage inside the search (would need data-taking versions of `thrusterFiring` and the table).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (L2's weights are planner choices; the step sizes and starts are engineering; the rest are inherited).
- [x] No new dependency edge violates MAP.md (`tools/thruster_layout` → modelling, animation, render header for the constant; tools sit above every module).
- [x] Simulation invariants hold (no kernel change expected; a hash update path is stated).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
