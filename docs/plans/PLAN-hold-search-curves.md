# PLAN-hold-search-curves: the hold search scores by the report's rule and stops by evaluations

Status: ready
Pair: normal (tool-only, but the search's evaluation becomes multi-threaded; a cold coder needs the tier order and the monotonicity argument right)
Backlog source: none (ISSUE 26-11-17-15, `docs/issues/low-26-11-17-15-hold-search-medium-failures.md`, closed by this plan)
Concept sources: none (tooling; no CSV row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`tools/arm_layout` `search --hold` must never end worse than the curve it starts from, measured by the same report the shipped table is checked against, and must give the same curves on every run on any machine load. Today it scores candidates with a cheaper rule on a subset of the guns and stops on wall-clock time. So a body change that needs new curves cannot be judged: a new hard failure could come from the change or from the search.

## Scope

- In:
  - The search's evaluation uses the report's rule on every gun: the exact holder rule and every gun of `holdGunSet`, evaluated in parallel and reduced in a fixed order.
  - The hard tier counts exactly the report's predicate, and the key constraints get a tier of their own above it.
  - An evaluation cap per key replaces the time budget.
  - The fast holder rule and `holdRepresentatives` are deleted, because nothing uses them after the change.
  - The result reports evaluations per key and whether the cap stopped each key.
  - The issue is closed.
- Out (non-goals):
  - Changing any shipped curve, residual list, yield list or the kernel hash. Developer decision: the shipped rows stay; a passing but different search result does not replace them.
  - The objective's soft tiers (wrist, depth, residual, distance, aim) and their order below the yield tier.
  - ISSUE 26-10-18-12: core-layer gun clips, coarse sampling, standing body only.
  - ISSUE 26-11-18-05 (look-down leftovers).
  - The `--steady`, `--tubes` and `--carry` stages.

## Current state

Read for this plan: `tools/arm_layout/hold_search.hpp`, `hold_search.cpp`, `search_main.cpp`, `hold_search_smoke_test.cc`, `BUILD.bazel`; `unbound/modelling/suit/hold_table.hpp`; `src/unbound/animation/held_arm_model.hpp`.

- `searchHold(table, suit, cls, seed, curves, double budget_s)` (`hold_search.hpp`, `.cpp`) refines one key at a time.
  - Each key gets `budget_s / 7` of `steady_clock` time (`share`, `out_of_time`). `runHold` (`search_main.cpp`) passes `k_hold_budget_s` = 30.0.
  - The descent is coordinate descent over 8 parameters: steps {80, 40, 20, 10, 5, 2, 1} mm and {8, 4, 2, 1, 0.5, 0.25, 0.25} degrees, 16 candidates per pass, the best strictly better one applied.
  - Each key's samples are the check pitches strictly between its neighbouring keys. The aim frame is the view (`armLayoutAim`), so a sample's `holdAt` elevation is its view pitch. Exactly these samples depend on that key.
- The evaluation (`evaluate` lambda) has three blind spots against the report:
  1. It measures only `holdRepresentatives(holdGunSet(suit, cls))`: 5 of the 12 guns for medium medium.
  2. It uses `measureHold(..., exact = false)`: the right arm's joint limits with the anatomy fallback (`armTrunkClips`), and `holder_clip` = the arm's 10 mm axis samples within radius of a gun part, trigger dropped (`armGunClips`). The report (`holdReport`) uses `exact = true`: `heldArmPoseViolations`, where `holder_clip` counts the right arm's `k_limb` finding (an overlap with the other arm, a leg or its own shoulder ball) and its `k_arm_gun` finding (5 mm samples, trigger included, elbow sphere included). The fast rule never measures `k_limb`.
  3. Its `hard` tier counts `holdUnyieldingFailure` on a measure with `wrist` reset, so a side-arm wrist excess is not counted. The report counts it (`holdHardFailure` includes `holdWristExcessDeg > 0`).

  Also, the partner spread (+1) and the side-arm grip-right floor (+1000) are added into `hard`.
- `parallelMap` (anonymous namespace, `hold_search.cpp`) already evaluates `f(i)` over `hardware_concurrency` workers into an index-ordered vector. Only `holdReport` uses it.
- `runHold` passes the same `bakedTable(type)` to `searchHold` and to `printHoldReport`, so there is no table mismatch.
- `BUILD.bazel` line 49 links the issue in a comment (`# ISSUE 26-11-17-15 ...`), and the comment above it says "within a time budget". The usage text in `search_main.cpp` `usage()` says "within their budget".
- The shipped rows keep the key constraints, checked from `k_hold_curves`: every side-arm `grip.right` >= 0, all three suits; the small-to-medium grip spread is at most 53 mm on medium and at most 16 mm on heavy (light's small and medium rows are equal).

Verdicts of the investigation:

- **H2 holds (score mismatch).** Probe `generated/probe/hold-search-1/` (BASE `36da4e3`) replayed neck-9's 300 s medium medium result on today's body. The search's own score counts 0 failures on every key; the exact report on every gun counts 5 (keys -89: 5, -60: 3, overlapping samples). Of the 5:
  - 2 are on guns the search never scores (`disc_launcher_m`, `shuriken_launcher_m` at -89, `k_arm_gun`, 7.8 to 9.4 mm deep);
  - 2 are on unscored guns that the fast rule passes (`imploder_s`, `imploder_m` at -80, `k_limb`, 5.9 mm);
  - 1 is on a scored gun that the fast rule passes (`grenade_launcher_s` at -80, `k_limb`, 2.8 mm).

  The draft's "all `limits`" was a misreading: every failure is `limits 1 clip 0/1`, one holder-clip finding.
- **H1 holds by construction (load dependence).** A fresh idle 300 s search on `36da4e3` ends at 0 failures, but keys -89 and -60 still stopped on time (42.9 s each). neck-9's 5 and 23 came from a variant tree and depend on where the cut lands.
- **H3 is refuted.** Both read the same table.
- **H4 is moot.** The hard count per key never moved.
- **The exact rule costs the same as the fast one:** 3.62 ms against 3.55 ms per measure (hold-search-1, one thread).
- **Every shipped curve passes the exact report.** It gives 0 unyielding failures for every suit and class. The yields are light arm 2, medium arm 10, heavy large 162, every other class 0 (hold-search-1 `sanity` lines).

## Design

Files: `tools/arm_layout/hold_search.hpp`, `hold_search.cpp`, `search_main.cpp`, `BUILD.bazel` (comment, and deps if `unused_deps` asks), `hold_search_smoke_test.cc` (call sites follow the API), and the deleted issue file. One module subtree (`tools/arm_layout`), no new dependency edge.

1. **`measureHold` has one rule, the exact one.**
   - Delete the `exact` parameter and the fast branch, together with `armGunClips` and `armTrunkClips`. Drop any include or dep left unused (`scripts/unused_deps.py --check`).
   - `holdReport` calls `measureHold(table, case, curve)`.
   - Delete `holdRepresentatives` (no user remains).
2. **The search's evaluation.** For key `k`, the cases are every gun of `holdGunSet(suit, cls)` (ascending `WeaponType`) at every check pitch strictly between the neighbouring keys (unchanged). The measures come from `parallelMap<HoldMeasure>(cases.size(), ...)`. The score is summed in a sequential loop over the cases in index order, so the floating-point sums do not depend on the thread count.
3. **The score's tiers, compared lexicographically in this order:**
   1. `constraint`: +1 when the key's grip is more than `k_hold_small_medium_spread_mm` from the partner class's key in `curves` (only for `k_small` and `k_medium` with a partner carrier); +1 when a `k_side_arm` key has `grip.right < k_hold_side_arm_grip_right_min`.
   2. `hard`: the number of cases with `holdUnyieldingFailure(cls, pitch, m)` on the measure as measured, wrist included (the report's predicate).
   3. `yields`: the summed `holdYieldKinds(...).size()`.
   4. Then, unchanged: the wrist excess sum, the depth (`holdFailureDepth` over cases with `holdHardFailure` on the measure with `wrist` reset, as today), the residual, the L1 distance from the seed, the aim error sum.

   **Why the result is never worse.**
   - Key `k` changes exactly the samples in its open interval. So a step's change of the report's total unyielding count equals the change of `hard` over the key's cases.
   - A step is applied only when it is strictly better lexicographically. So with `constraint` at 0, `hard` never rises, and `yields` rises only when `hard` falls.
   - The shipped seeds have constraint 0 at every key. In `runHold` the medium search's partner is the small search's result, which kept its spread to the shipped medium row (the distance is symmetric). So the medium seed also starts at constraint 0.
4. **The cap.** `k_hold_key_evaluations` = 1000 evaluations per key, replacing `k_hold_budget_s`.
   - Source: probe `generated/probe/hold-search-2/` (BASE `36da4e3`) ran the design above with a cap of 1500. No key reached the cap. The evaluations to convergence were medium medium 664, 225, 353, 177, 161, 177, 175 (keys -89 to 89) and heavy large 137, 193, 241, 257, 257, 321, 249. The rule fixed before the run picks the smallest of {250, 500, 1000, 1500} at or above the largest converged count (664), which is 1000.
   - The seed's evaluation counts as the first. Before each candidate evaluation, the key stops when its count has reached the cap. So a key uses at most the cap, and a cap of 1 keeps every seed key unchanged (hold-search-2 `cap1_equal_seed 1`).
   - The wall-clock `share` and `out_of_time` go away. `seconds` stays in the result for information only.
5. **Determinism.** The same arguments give the same curve, the same counts and the same `evaluations` and `capped`, whatever the hardware thread count. hold-search-2: with a cap of 100, 16 and 3 workers gave identical curves (`deterministic 1`).
6. **Run time** (16 hardware threads, idle; hold-search-2):
   - medium medium converged in 80.5 s, heavy large in 164.1 s;
   - one evaluation of medium medium's 11-pitch keys takes about 50 ms.
   - Expected `search --hold` over every suit: 10 to 25 min. Only these two classes were measured; the rest are scaled by gun count.
   - The side arm, small and arm classes have fewer guns (7, 6, 2).
7. **Progress output** (stderr): each key's line gives `evals N` and ` (cap)` when the cap stopped it, in place of ` (budget)`. The format is not a contract.
8. `search_main.cpp`:
   - `runHold` passes `tools::k_hold_key_evaluations`;
   - its Doxygen and `usage()` say "within their evaluation cap" in place of "within their budget";
   - the `searched ...` line keeps its form: `searched <suit> <class> in <s> s, <n> hard failures, <m> yields`.

### Public API sketch

`tools/arm_layout/hold_search.hpp`:

```cpp
/// \brief The search's evaluation cap per key: a key stops after this many evaluations of its
///   objective (its seed's included). The smallest of {250, 500, 1000, 1500} at or above the most
///   evaluations a key needed to converge on the shipped medium/medium and heavy/large rows
///   (664). Engineering.
inline constexpr std::size_t k_hold_key_evaluations = 1000;
```
(`k_hold_budget_s` is deleted; the file header comment's "within a hard time budget" becomes "within an evaluation cap per key".)

`HoldMeasure`'s Doxygen changes only in its `limits_ok` and `clip` sentences:

```cpp
///   `limits_ok` (look-posed; always true for the robot arms, whose hinge has no table): for a
///   hand-held class no right-arm `k_limits` finding of `heldArmPoseViolations` (the greenlight
///   included). `clip`: the number of the gun's part samples strictly inside the look-posed core
///   body (human arms excepted; the trigger box excepted, it sits in the fist), for a hand-held
///   class plus one per right-arm `k_limb` and one per right-arm `k_arm_gun` finding of
///   `heldArmPoseViolations` (so `holder_clip` is 0, 1 or 2), and for the robot arms plus the
///   `armFiringViolationsAt` entries of kinds `k_hint_chord`, `k_arm_body`, `k_arm_head`,
///   `k_arm_gun`, `k_gun_body`, `k_gun_head` and `k_view`; `gun_clip` the gun's own samples of
///   that count, `holder_clip` the rest, so `clip == gun_clip + holder_clip` always.
```

```cpp
/// \brief The measure of `c` held by `curve` (`HoldMeasure`): the held-arm model's holder rule,
///   `wrist` engaged for a `k_side_arm` sample of a `holdWristRuled` suit, `support_margin_mm` and
///   `elbow_lateral_mm` for every `k_side_arm` sample. Pure, deterministic.
/// \pre `table.suit == c.state.spawn.suit_type`, well formed; `c` from `holdCase`.
[[nodiscard]] HoldMeasure measureHold(JointLimitTable const& table, HoldCase const& c,
                                      HoldCurve const& curve);

/// \brief The measures (`measureHold`) of `curve` for every gun of `holdGunSet(suit, cls)` at
///   every pitch of `holdCheckPitches()`, gun-major, pitch ascending. Deterministic (evaluated in
///   parallel threads; the order does not depend on their count).
/// \pre `table.suit == suit`; `suit` has a carrier of `cls`.
[[nodiscard]] std::vector<HoldSampleReport> holdReport(JointLimitTable const& table,
                                                       suit::SuitType suit, HoldClass cls,
                                                       HoldCurve const& curve);

/// \brief The refined curve and what it reached: the curve; the unyielding failures
///   (`holdUnyieldingFailure`) and the yield entries (`holdYieldKinds`) of `holdReport` of it;
///   per key the evaluations its refinement used and whether the cap stopped it (false when the
///   descent converged first); the seconds used (refinement and final report; informational, no
///   contract depends on them).
struct HoldSearchResult {
    HoldCurve curve;
    std::size_t hard_failures = 0;
    std::size_t yields = 0;
    std::array<std::size_t, k_hold_key_count> evaluations{};
    std::array<bool, k_hold_key_count> capped{};
    double seconds = 0.0;
};

/// \brief The local refinement of `seed` for `suit` and `cls`, one key at a time from the first,
///   at most `key_evaluations` objective evaluations per key.
/// \detail Per key its grip (right, forward, up), its barrel (yaw and pitch of the direction, in
///   degrees, about the hold frame's up and right) and its elbow hint (right, forward, up) form
///   the state. The key's cases: every gun of `holdGunSet(suit, cls)` at every check pitch
///   strictly between its neighbouring keys (-90 below the first, +90 above the last), measured
///   by `measureHold`, the rule `holdReport` uses. The objective, lexicographic:
///   (1) the key constraints broken: +1 for `k_small` and `k_medium` (when the suit has the
///   partner class's carrier) when the grip lies more than `k_hold_small_medium_spread_mm` from
///   the partner class's key of `curves`, +1 for `k_side_arm` when `grip.right <
///   k_hold_side_arm_grip_right_min`; (2) the cases with `holdUnyieldingFailure` (the wrist
///   included); (3) the summed `holdYieldKinds` sizes; (4) the summed `holdWristExcessDeg`;
///   (5) the summed `holdFailureDepth` of the cases with `holdHardFailure`, both on the measure
///   with `wrist` reset; (6) the cover residual (the cover above `k_hold_cover_max` and the gun
///   share below `holdGunMin(cls)` over the `holdResidual` cases); (7) the L1 distance (mm) of
///   grip and elbow hint from the seed's key; (8) the summed aim error (degrees).
///   Coordinate descent: each parameter in turn by -s, +s, the best strictly better move
///   applied, steps 80, 40, 20, 10, 5, 2, 1 mm and 8, 4, 2, 1, 0.5, 0.25, 0.25 degrees, each
///   step until no move improves; no restarts, no random sampling. The seed key's evaluation is
///   the first; before each further evaluation the key stops when it has used
///   `key_evaluations` (`capped` true) and keeps the best found. So `evaluations[k] <=
///   key_evaluations` for every key, and with `key_evaluations == 1` the result's curve equals
///   `seed`.
///   Never worse: if no key of `seed` breaks a key constraint, then the result breaks none,
///   `hard_failures` is at most the number of unyielding failures of `holdReport(table, suit,
///   cls, seed)`, and when the two are equal `yields` is at most the seed's yield entries.
///   Deterministic: the same arguments give the same result (curve, counts, `evaluations`,
///   `capped`) whatever the number of hardware threads (each evaluation's measures are computed
///   in parallel and summed in case order). Prints its progress to stderr (not a contract).
///   No cap promises `hard_failures == 0`.
/// \pre `table.suit == suit`; `suit` has a carrier of `cls`; `key_evaluations >= 1` (0 is
///   undefined).
[[nodiscard]] HoldSearchResult searchHold(JointLimitTable const& table, suit::SuitType suit,
                                          HoldClass cls, HoldCurve const& seed,
                                          SuitHoldCurves const& curves,
                                          std::size_t key_evaluations);
```

`holdRepresentatives` is deleted from the header.

### Blast radius

- `//tools/arm_layout:hold_search` (`hold_search.hpp`): 5 dependents (`bazel query 'rdeps(//..., //tools/arm_layout:hold_search)'`: itself, `:search`, `:hold_search_test`, `:hold_search_smoke_test`, `:carry_probe_smoke_test`).
- `//tools/arm_layout:search` (`search_main.cpp`): 2 (itself, `:carry_probe_smoke_test`).
- No shared header is touched; `hold_table.hpp` (522 dependents) stays untouched.
- Size: about 6 files, one module subtree, about 40 to 60 coder turns, plus one full `search --hold` run (10 to 25 min).

### Derived data

- None changes. No curve is pasted, so `k_hold_curves`, `k_hold_cover_residuals`, `k_hold_yields`, `k_steady_pitch_intervals`, the kernel identity hash and STATUS's version block are untouched (out of scope by the developer's decision).
- The full run's printed table and lists will differ from the shipped ones (for example heavy large ends at 2 yields against 162 in hold-search-2). They are not pasted.
- `docs/MAP.md` already calls `search` "deterministic"; after this plan that holds for `--hold` too.

## Acceptance criteria

1. `hold_search.hpp` declares `k_hold_key_evaluations` = 1000 with the source comment above. It has no `k_hold_budget_s`, no `holdRepresentatives`, no `exact` parameter on `measureHold`, and `searchHold` takes `std::size_t key_evaluations`. The `HoldSearchResult` fields are as sketched.
2. `hold_search.cpp` contains no `steady_clock` use inside the refinement's stop rule, and no `armGunClips` or `armTrunkClips`. Each evaluation's measures go through `parallelMap`, and the sum runs in case order.
3. `searchHold` with `key_evaluations == 1` returns `seed` unchanged, for every suit and every class with a carrier (test).
4. Two calls of `searchHold` with the same arguments give identical results (test).
5. From the shipped row with a small cap, every class with a carrier of every suit ends with `hard_failures` 0 and `yields` at most the shipped row's report yields (test).
6. A seed with unyielding failures and no broken key constraint, refined with a small cap, ends with at most as many (test).
7. The last commit's message contains the `searched ...` lines of `bazel run //tools/arm_layout:search -- --hold` on the branch: one per suit and class with a carrier (12 lines). Every line reads `0 hard failures`. The yields read at most 2 for light arm, 10 for medium arm, 162 for heavy large and 0 for every other class.
8. `docs/issues/low-26-11-17-15-hold-search-medium-failures.md` is deleted, and the `# ISSUE 26-11-17-15` line in `tools/arm_layout/BUILD.bazel` is removed. The comment above it says "within an evaluation cap per key".
9. `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

Tester: `tools/arm_layout/hold_search_smoke_test.cc` and `hold_search_test.cc` (both `exclusive`; keep them so, because the search is multi-threaded). Use small caps (1 to 5) in unit and smoke tests. An evaluation of an 11-pitch key on 12 guns takes about 50 ms on 16 threads, longer on fewer.

- **`searchHold`.** Input classes:
  - Cap 1, every suit and every class with a carrier: `curve == seed`, every `evaluations[k] == 1`, every `capped[k]` true.
  - Small cap N (for example 4), medium medium:
    - every `evaluations[k] <= N`;
    - `capped[k]` true implies `evaluations[k] == N`;
    - `hard_failures` equals the `holdUnyieldingFailure` count over `holdReport(table, suit, cls, r.curve)`, and `yields` the `holdYieldKinds` total.
  - Determinism: two calls with identical arguments give equal `curve`, `hard_failures`, `yields`, `evaluations` and `capped`.
  - Never worse from the shipped row, every suit and class with a carrier, small cap: `hard_failures == 0` and `yields` at most the shipped row's report yield count, computed in the test from `holdReport` on `holdCurve(suit, cls)`. Do not use the literal 162.
  - Never worse from a failing seed: medium `k_side_arm` with key 3's (pitch 0) `grip.forward` moved back by 300 mm. The seed is valid if its `holdReport` has at least one unyielding failure; assert that first. Then, with a small cap, `hard_failures` is at most the seed's count. Use the side arm because its only key constraint is the grip-right floor, which this move keeps. A small or medium seed moved this far would break the 60 mm spread constraint, and the never-worse contract does not cover a seed that breaks a constraint.
  - Constraint: the light side-arm refinement keeps every key's `grip.right >= k_hold_side_arm_grip_right_min` (existing test; the argument becomes a cap).
- **Preconditions:** `key_evaluations == 0` is undefined; do not test it.
- **`measureHold`:** only the signature changes. Existing tests follow it. A hand-held measure's `holder_clip` is at most 2; assert this over the shipped medium medium grid via `holdReport`.
- **`holdReport`:** unchanged contract. The existing checks stand.
- **Smoke scenario:** `searchHold` on medium medium from the shipped row with cap 3. Assert `hard_failures` 0, the result equal to a second identical call, and `hard_failures` equal to the report's count.
- **Must not be tested:**
  - the value of `k_hold_key_evaluations`;
  - evaluation counts at convergence;
  - seconds or any wall-time bound (the old seconds-bound smoke test is replaced by the evaluation-bound one);
  - the stderr progress format;
  - exact curve values of a search result;
  - the thread count (not controllable from the API; hold-search-2 measured it).

## Playtest steps

None (tooling; no runtime change).

## Sequencing

1. **One commit, `tools/arm_layout` only:**
   - In `hold_search.hpp` and `.cpp`: the exact-only `measureHold`, the deleted fast helpers and `holdRepresentatives`, the new score tiers, the parallel evaluation, the cap and the new result fields.
   - In `search_main.cpp`: the `runHold` call, its Doxygen, `usage()`.
   - Existing test call sites follow the API: `hold_search_smoke_test.cc`'s seconds bound becomes the evaluation bound, its `holdRepresentatives` loop is removed, and the budgets become caps. List them under "Tests I rewrote or deleted".
   - Fix BUILD deps per `unused_deps`.

   Builds and tests green on its own.
2. **One commit:** delete the issue file, then edit the `BUILD.bazel` comment and remove its issue line. Run `bazel run //tools/arm_layout:search -- --hold` (10 to 25 min). Paste its 12 `searched ...` lines into this commit's message.

The plan touches no file outside `tools/arm_layout` (and the issue file), so it can run in parallel with any plan that leaves `tools/arm_layout` alone.

## Out of scope / follow-ups

- The residual tier still trades away aim error. In hold-search-1 the summed aim error of medium medium key -89 went from 11.9° to 24.6° while its residual fell. Within the 2° rule this is allowed, but it moves keys far. Review the soft tiers when curves are next regenerated.
- The exact `holder_clip` is a count of finding kinds (0 to 2), so the depth tier has no gradient toward removing a `k_limb` or `k_arm_gun` failure. If a body change shows the search unable to clear such failures, add the findings' `depth_mm` to the depth tier.
- Regenerating the shipped rows with the rescored search: for example heavy large reached 2 yields against the shipped 162 in hold-search-2. This needs the developer's decision and a plan of its own (residuals, yields, kernel hash).
- `docs/plans/PLAN-RUNWAY-visual-fidelity.md` lines 408 and 470 name this issue as a tooling blocker; the orchestrator updates them when this lands.
- ISSUE 26-10-18-12 (a) to (c) stay open.

## Open questions

None. Decided with the developer:
- the budget counts evaluations (deterministic, threaded);
- "reproduce" means never worse than the seed under the report, and the shipped rows stay;
- the acceptance covers every suit and class.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (hold-search-1, hold-search-2, `k_hold_curves`), and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from the code read for this plan.
- [x] The search premises carry probe results with passed sanity lines (`generated/probe/hold-search-1/`, `generated/probe/hold-search-2/`, BASE `36da4e3`); derived data is listed.
- [x] No playtest ID needed; the issue ID exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; no shared header; 6 files, one module.
- [x] Simulation invariants untouched (tool only).
- [x] Acceptance criteria and the test contract cover every "In" line.
- [x] Open questions empty.
