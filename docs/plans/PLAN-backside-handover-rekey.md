# PLAN-backside-handover-rekey: tube swing anchors re-keyed against trunks, stowed guns and the right arm

Status: ready
Pair: low (recommended: four steps, about 8 files, no sim, no wire, no threads; every number and the search's order are written down; the rows to ship come from probe rekey-2)
Backlog source: docs/backlog/final-backside-redesign.md (series step 9, sub-plan 9b3 of `PLAN-backside-handover`): "handover animations should not be blocked or clip, the place between hip and arm should suffice for all weapons".
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,(...) when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it (...)". No deviation file touches it.
Owner of the plan: planner + developer.

## Goal

A tube gun drawn or stowed on the heavy today swings through the main orbs (-57 mm), the waist orbs (-28 mm) and the thruster trunks (-42 mm). On the medium it swings through the other stowed gun (-12 mm). The tube search does not score the trunks, the other stowed guns or the right arm, so it never saw these clashes. This plan gives the search those obstacles, re-keys each slot's swing anchor with it, and records what a swing cannot fix as measured deviations. The suits' backside then reads as one body that the guns move around, not through.

## Scope

- In:
  - `measureTubeRightArm` gains an overload that takes the switch keys.
  - The tube search's score adds the rest trunks, the other stowed guns, the right arm, the lift arm, the swing's place beside the stow and a comfort term. Its refinement becomes a per-slot grid, then a coordinate descent, on the swing anchor only.
  - The five swing anchors of `k_tube_rows` are re-keyed.
  - The Doxygen figures are refreshed.
  - ISSUE 26-10-19-05 is closed.
- Out:
  - Moving `hand_over` or `take_over`. The right arm reads them (developer, planner session), and they stay as today.
  - Key directions, tube bases, `stow_right` and `k_tube_hand_back_out` stay hand-set.
  - The heavy's stowing gun against the gun on the large carrier (deviation below). Its fix is the large arm lifting its gun during a tube switch: umbrella follow-up, 9d.
  - Tube shapes against trunks: ISSUE 26-11-23-08 and 26-11-23-09, sub-plan 9c.
  - DEEP's tube roots: ISSUE 26-11-24-11, moved to `PLAN-backside-finish`.
  - Issue and status text: the orchestrator's (see "Derived data").

## Current state

- `tools/arm_layout/tube_search.hpp`/`.cpp`:
  - `tubeRowScore(suit, row, sample_mm)` scores body, main and waist orbs, reach, held step and leg length. No trunks, no stowed guns, no arm.
  - `refineTubeRow(suit, seed, budget_s)` nudges the hand-over, take-over and swing anchors by a ±10 → 1 mm coordinate descent, under `k_tube_budget_s = 30` s per slot. Constants: `k_tube_step_first_mm`, `k_tube_step_last_mm`, `k_tube_search_sample_mm = 40`, `k_tube_search_margin_mm = 3`, `k_tube_search_step_mm = 19`, `k_tube_report_mm = 15`.
  - `tubeReport` prints the right arm with `measureTubeRightArm(layout, k_tube_report_mm)`, i.e. the table's keys.
  - `\todo ISSUE 26-10-19-05` sits on `tubeRowScore`.
- `tools/arm_layout/search_main.cpp` `runTubes` (line 530) calls `refineTubeRow(type, row, k_tube_budget_s * slots)` and prints the score before and after, the row and `tubeReport`.
- `src/unbound/animation/tube_layout.hpp`:
  - `measureTubePaths(layout, keys, sample_mm, extra)` measures the switching gun against body, main and waist orbs, the other stowed guns (`stowed_gun_mm`) and the caller's spheres (`extra_mm`; the rest trunks from `render::trunkObstacles(render::restThrusterTrunks(suit))`).
  - `measureTubeRightArm(layout, sample_mm)` reads the table's keys (`tube_layout.cpp:746`).
  - `measureLiftArmClearance(layout, keys)` takes keys.
- The right arm on the measured legs depends only on `hand_over` and `take_over`:
  - the incoming tube leg blends from ready to the grip on the `hand_over` box (`human_arm_pose.cpp:304-307`);
  - the outgoing leg after the take-over blends from the grip on the `take_over` box to ready (`human_arm_pose.cpp:360-363`).
  So with those two keys fixed, `humanArmPoses` gives the exact arm for any candidate swing.
- `unbound/modelling/suit/tube_arms.hpp` `k_tube_rows` (line 160). Today's swing anchors (right, forward, up mm):
  - light small {220, -259, 1100};
  - medium small {210, -279, 1240};
  - medium medium {330, -269, 1435};
  - heavy small {230, -303, 1300};
  - heavy medium {280, -323, 1675}.
  Its Doxygen says the search refines the hand-over, take-over and swing anchors, and gives the lift arm as "light 0 ms, medium 3 ms, heavy 11 ms".
- The switch path leaves the stow toward the swing anchor and returns from the swing's mirror, `swing_back` (`tubeSwitchKeysOf`). So one anchor sets both stow ends of a slot.
- Issues: ISSUE 26-10-19-02 (tube clearance residuals; stays open, refreshed by the orchestrator) and ISSUE 26-10-19-05 (search refines only the anchors, runs out of its budget; closed here).

### Probes (BASE 0e317fc)

- **rekey-1** (`generated/probe/rekey-1/`): the per-slot swing search without the comfort term.
  - Sanity: the keys overload with the table's keys equals the table's arm measure, field for field. The seed figures equal the shipped Doxygen.
  - It showed that above the 3 mm margin, clearance is free to such a score: light small main fell 30.7 → 4.1 for 149 mm less path. Hence the comfort term.
- **rekey-2** (`generated/probe/rekey-2/`): the search below with the comfort term; then its anchors pasted into `k_tube_rows`.
  - Sanity: the seed lines reproduce rekey-1. The split per stowed gun reproduces `stowed_gun_mm`. The report's figures equal the search's.
  - Every hard sum is 0.
  - All 14 test targets that read the table pass: `arm_layout_test`, `interrupted_switch_test`, `thruster_layout_check_test`, `tube_layout_test`, `tube_stow_turn_test`, `tube_switch_test`, `weapon_clearance_test`, `hand_carry_test`, `human_arm_pose_test`, `motion_relations_test`, `second_stow_gun_smoke_test`, `thruster_trunk_test`, `tube_search_smoke_test`, `tube_arms_test`.
  - Search time per slot (no budget hit): light small 133 s, medium small 121 s, medium medium 337 s, heavy small 138 s, heavy medium 308 s. About 17 min for all suits in sequence.

Least clearance (mm, 15 mm report sampling, rest trunks as spheres), today → rekey-2:

| slot | main | waist | trunks | stowed guns | right forearm |
|---|---|---|---|---|---|
| light small | 30.7 → 25.1 | – | 6.3 → 6.3 | – | 46.0 → 42.3 |
| medium small | 0.0 → 0.0 (at the stow) | – | 0.8 → 0.8 (at the stow) | 28.2 → 28.2 | 58.3 → 58.7 |
| medium medium | 148.4 → 111.1 | – | 3.3 → 3.3 | -12.3 → 6.0 | 14.1 → 10.6 |
| heavy small | -57.3 → 4.2 | -1.7 → 19.4 | -42.0 → -4.0 (at the stow) | -72.4 → -72.6 | 81.0 → 71.7 |
| heavy medium | 74.2 → 100.5 | -27.8 → 5.1 | -12.8 → 20.2 | -90.6 → -90.4 | 14.6 → 14.2 |

The heavy's stowed-gun residual: split per stowed gun, it is the gun on the large carrier, the probe's `impaler_l` stand-in on the small slot. On the medium slot it is a chaingun S, which the measure's loadout puts on the large carrier. It occurs on the outgoing tube leg at 138–144 ms, as the gun comes back onto its stow from behind. The swing cannot move that approach clear: the search left it unchanged.

## Design

Modules: `animation` (one overload), `tools/arm_layout` (score and search), `modelling` (five anchors and Doxygen, data only). No new dependency edge: `tools/arm_layout:tube_search` already depends on `//src/unbound/animation:tube_layout` and `//src/unbound/render:thruster_trunk`. No sim, net or threading change; the search stays single-threaded.

Decisions:
- The search moves only the swing anchors. Then `hand_over` and `take_over` stay the table's, the slots score independently (a slot's score reads only its own row entries and the shared, fixed hand-over keys), and the right arm in the score is exact.
- Hard requirements outrank soft clearances by weight: one mm of hard violation costs 10⁶. The largest soft sum on any slot is under 1000 mm. So the search never gives up a requirement for clearance.
- Residuals a swing cannot reach are recorded as deviations in `measureTubePaths`' Doxygen (developer, umbrella). There are two:
  - heavy small, a stowed gun 4.0 mm into a rest trunk at the stow;
  - heavy, the stowing gun against the gun on the large carrier: -72.6 mm on the small slot, -90.4 mm on the medium slot.

Numbers (all engineering, probe rekey-1/rekey-2):
- margin 3 mm (`k_tube_search_margin_mm`, kept);
- comfort 25 mm (keeps light small main at 25.1 instead of 4.1);
- weights 10⁶ / 10³ / 10;
- grid ±80 mm in 40 mm steps (125 points);
- descent steps 20, 10, 5, 2, 1 mm;
- budget 900 s per slot (2.7 times the slowest measured slot);
- held step 19 mm (`k_tube_search_step_mm`, kept).

### Public API sketch

`src/unbound/animation/tube_layout.hpp`, added after the existing `measureTubeRightArm`:

```cpp
/// \brief `measureTubeRightArm` with the switching gun on the paths of `keys` in place of the
///   table's: the same samples (`tubeSampleShares(layout, keys)`), the same legs (holder other
///   than `Holder::k_right_hand`), the same capsules and inflation; the gun pose at each share is
///   `tubeIncomingPoseOn` / `tubeOutgoingPoseOn` with `keys`. The right arm is `humanArmPoses` of
///   the layout state, which reads the table's keys; on these legs it depends only on the
///   `hand_over` and `take_over` keys, hence the precondition. With the table's keys
///   (`*tubeSwitchKeys(suit, slot, gun)`) every field equals `measureTubeRightArm(layout,
///   sample_mm)`. Pure.
/// \pre `layout` from `tubeLayoutState`; `sample_mm > 0`; `keys`' directions unit within 1/1000;
///   `keys.hand_over` and `keys.take_over` equal the table's for the layout's suit, slot and gun
///   (otherwise the arm and the gun disagree: the result is unspecified).
[[nodiscard]] TubeRightArmClearance measureTubeRightArm(TubeLayoutState const& layout,
                                                        TubeSwitchKeys const& keys,
                                                        double sample_mm);
```

The two-argument `measureTubeRightArm` stays and returns `measureTubeRightArm(layout, *tubeSwitchKeys(suit, *tubeSlotOf(layout.state, layout.slot), gun), sample_mm)` (its Doxygen gains "equals the keys overload with the table's keys").

`tools/arm_layout/tube_search.hpp` (replacing the constants `k_tube_budget_s`, `k_tube_step_first_mm`, `k_tube_step_last_mm`, and the functions `tubeRowScore` and `refineTubeRow`; `k_tube_search_sample_mm`, `k_tube_search_margin_mm`, `k_tube_search_step_mm`, `k_tube_report_mm`, `tubeReport`'s signature and `tubeRowText` stay):

```cpp
/// \brief The tube search's time budget per slot (seconds): 900, about 2.7 times the slowest
///   slot's full refinement.
inline constexpr double k_tube_budget_s = 900.0;

/// \brief The grid stage: every swing anchor offset whose three components are multiples of
///   `k_tube_grid_step_mm` in [-k_tube_grid_reach_mm, k_tube_grid_reach_mm] (125 points with the
///   seed itself).
inline constexpr int k_tube_grid_reach_mm = 80;
inline constexpr int k_tube_grid_step_mm = 40;

/// \brief The coordinate descent's steps (mm), in order.
inline constexpr std::array<int, 5> k_tube_descent_steps_mm{20, 10, 5, 2, 1};

/// \brief The clearance (mm) below which the comfort term counts.
inline constexpr double k_tube_comfort_mm = 25.0;

/// \brief The weights of a slot score's terms: hard, soft, comfort; the length's weight is 1.
inline constexpr double k_tube_hard_weight = 1.0e6;
inline constexpr double k_tube_soft_weight = 1.0e3;
inline constexpr double k_tube_comfort_weight = 10.0;

/// \brief One slot's score terms (see `tubeSlotScore`) and their weighted total.
struct TubeSlotScore {
    double hard;
    double soft;
    double comfort;
    double length;
    /// \brief `k_tube_hard_weight * hard + k_tube_soft_weight * soft + k_tube_comfort_weight *
    ///   comfort + length`.
    [[nodiscard]] double total() const;
};

/// \brief The score of `row`'s slot `slot` on `suit`, with the sphere obstacles `trunks`.
/// \detail Over every gun `g` of `tubeSlotGuns(suit, slot)` with an engaged `tubeLayoutState(suit,
///   slot, g)` (`L`), with `K = tubeSwitchKeysOf(row, suit, slot, g)`, `m = measureTubePaths(L,
///   K, sample_mm, trunks)`, `a = measureTubeRightArm(L, K, sample_mm)`, `l =
///   measureLiftArmClearance(L, K)`, `M = k_tube_search_margin_mm` and `+(x) = max(0, x)`:
///   - `hard` sums `+(-m.body_mm) + +(m.right_reach_mm) + +(m.left_reach_mm) + +(m.held_step_mm -
///     k_tube_search_step_mm) + +(M - a.upper_arm_mm) + +(M - a.forearm_mm) + +(l.inside_ms -
///     k_switch_lift_inside_max_ms) + +(-l.return_mm) + +(K.stow.anchor.right + 1 mm -
///     K.swing.anchor.right)` (the last in mm: the swing lies right of every gun's stowed rear
///     face). 0 exactly when every hand target is in reach, the driven point moves at most
///     `k_tube_search_step_mm` per ms, both right arm capsules keep `M`, the lift arm holds the
///     gun at most `k_switch_lift_inside_max_ms` samples and clears it on its way back, no body
///     part is entered and the swing lies right of every stow.
///   - `soft` sums, over `c` in `m.main_mm, m.waist_mm, m.extra_mm, m.stowed_gun_mm`, `+(M - c)`;
///     `comfort` sums `+(k_tube_comfort_mm - c)` over the same (`+inf` adds 0). So `comfort >=
///     soft >= 0`.
///   - `length` is the sum of every incoming and outgoing leg length of `m`, divided by the gun
///     count; 0 with no gun.
///   Deterministic, pure.
/// \pre `suit` valid; `row.slots[slot]` engaged; `row.hand_over` and `row.take_over` equal
///   `k_tube_rows[suit]`'s (the right arm reads the table's); `sample_mm > 0`; every sphere of
///   `trunks` finite with `radius_mm >= 0`.
[[nodiscard]] TubeSlotScore tubeSlotScore(suit::SuitType suit, StowSlot slot,
                                          TubeSuitRow const& row, double sample_mm,
                                          std::span<TubeObstacleSphere const> trunks);

/// \brief The score of `row` on `suit`: the sum of `tubeSlotScore(suit, s, row, sample_mm,
///   trunks).total()` over every engaged slot `s`, with `trunks =
///   render::trunkObstacles(render::restThrusterTrunks(suit))`.
/// \pre as `tubeSlotScore`, for every engaged slot.
[[nodiscard]] double tubeRowScore(suit::SuitType suit, TubeSuitRow const& row, double sample_mm);

/// \brief The result of one refinement: the row, its score (`tubeRowScore` at
///   `k_tube_search_sample_mm` for a row, `tubeSlotScore(...).total()` for a slot), the seconds it
///   took, the number of scored candidates (the seed counted) and whether the budget cut it short.
struct TubeSearchResult {
    TubeSuitRow row;
    double score;
    double seconds;
    std::size_t evaluations;
    bool budget_hit;
};

/// \brief Refines the swing anchor of `seed`'s slot `slot` on `suit`; nothing else of the row
///   changes.
/// \detail Scores with `tubeSlotScore` at `k_tube_search_sample_mm` and the rest trunks
///   (`render::trunkObstacles(render::restThrusterTrunks(suit))`, computed once). Keeps a
///   candidate only when its total is strictly below the best so far. First the grid: offsets
///   `(dr, df, du)` of the seed's swing anchor, `dr` outermost and `du` innermost, each running
///   from `-k_tube_grid_reach_mm` to `+k_tube_grid_reach_mm` in `k_tube_grid_step_mm` steps,
///   the zero offset skipped. Then the descent from the grid's best: for each step of
///   `k_tube_descent_steps_mm` in order, sweeps repeat while a sweep improved. A sweep visits
///   `right`, `forward`, `up` in that order. On each it tries `+step`, then `-step`, keeps the
///   first strictly better one and goes on to the next coordinate. Before each candidate, once
///   `budget_s` seconds (wall clock from the call) have passed, no further candidate is scored
///   and `budget_hit` is true. No randomness: the result is a function of the arguments whenever
///   `budget_hit` is false. With `budget_s <= 0` the result is the seed with its score, 1
///   evaluation, `budget_hit` true.
/// \pre as `tubeSlotScore` for `seed`; `budget_s` finite.
[[nodiscard]] TubeSearchResult refineTubeSlot(suit::SuitType suit, StowSlot slot,
                                              TubeSuitRow const& seed, double budget_s);

/// \brief `refineTubeSlot` on every engaged slot of `seed`, one after the other, each with
///   `budget_s`: the swing anchors of the slots' results merged into `seed`. `score` is
///   `tubeRowScore` of the merged row at `k_tube_search_sample_mm` (the slots score
///   independently, so it equals the sum of the slots' scores); `seconds` and `evaluations` are
///   the slots' sums; `budget_hit` is true when any slot's is.
/// \pre as `refineTubeSlot`.
[[nodiscard]] TubeSearchResult refineTubeRow(suit::SuitType suit, TubeSuitRow const& seed,
                                             double budget_s);
```

`tubeReport`'s right-arm line uses `measureTubeRightArm(*layout, tubeSwitchKeysOf(row, suit, slot, gun), k_tube_report_mm)`, so the report measures the row it prints. Its brief is amended to say so; the tube measures `measureTubeClearance` and `tubeMaxStretch` still read the shipped table, as today. `runTubes` (`search_main.cpp`) calls `refineTubeRow(type, row, k_tube_budget_s)` and also prints `budget_hit`; its Doxygen says the budget is per slot.

`unbound/modelling/suit/tube_arms.hpp` `k_tube_rows`: the swing anchors become (right, forward, up mm):
- light small {216, -214, 1125};
- medium small {225, -255, 1240};
- medium medium {255, -287, 1480};
- heavy small {285, -388, 1348};
- heavy medium {320, -383, 1673}.
Every other field is unchanged. The Doxygen's first sentence becomes "hand-authored from the pack, hip and thruster geometry; `tools/arm_layout --tubes` then refines only each slot's swing anchor (`refineTubeSlot`). `hand_over` and `take_over`, the key directions, `stow_right` and every tube are hand-set and not searched: the right arm reads the hand-over keys." The lift-arm sentence becomes "measured: light 0 ms, medium 1 ms, heavy 7 ms".

`measureTubePaths`' `\detail` figure list becomes (15 mm, rest trunks; least per suit and slot, with gun, path and ms of the switch):
- light small: body 0.0 (in 0); main 25.1 (chaingun S, in 3.6); trunks 6.3 (chaingun S, in 0); stowed guns none;
- medium small: body 0.0 (in 0); main 0.0 (chaingun S, in 0); trunks 0.8 (chaingun S, in 0); stowed guns 28.2 (disc launcher S, in 0);
- medium medium: body 0.0 (in 0); main 111.1 (disc launcher M, in 31.0); trunks 3.3 (chaingun S, in 0); stowed guns 6.0 (disc launcher M, in 0);
- heavy small: body 0.0 (chaingun S, in 0); main 4.2 (chaingun S, in 0); waist 19.4 (disc launcher S, in 25.5); trunks -4.0 (chaingun S, in 0); stowed guns -72.6 (chaingun S, out 142.7);
- heavy medium: body 0.0 (chaingun S, in 0); main 100.5 (disc launcher M, in 34.5); waist 5.1 (disc launcher M, in 30.0); trunks 20.2 (disc launcher M, in 30.0); stowed guns -90.4 (chaingun M, out 143.7).
Shares per path: 259 to 341 on average per suit and slot, 358 at most.

A paragraph is added below the list: "Deviations (the swing anchor cannot reach them):
- heavy small: a stowed gun lies 4.0 mm into a rest trunk at its stow;
- heavy: each gun returning to its stow passes through the gun on the large carrier over the last 10 ms of the outgoing tube leg. On the small slot that is -72.6 mm (the large stand-in); on the medium slot -90.4 mm (the loadout's chaingun S on the large carrier)."

`measureTubeRightArm`'s figures become (least per suit and slot, upper arm; forearm, with gun, path and ms):
- light small 122.5 (impaler S, out 20.0); 42.3 (impaler S, in 44.5);
- medium small 126.9 (disc launcher S, out 20.0); 58.7 (impaler S, in 44.5);
- medium medium 105.7 (disc launcher M, out 20.0); 10.6 (impaler M, in 44.5);
- heavy small 162.3 (impaler S, out 20.0); 71.7 (impaler S, in 45.5);
- heavy medium 132.7 (impaler M, in 37.0); 14.2 (impaler M, in 45.0).
The promise line becomes "(measured least: 105.7 and 10.6)".

`measureTubeClearance`'s promised `shape_step_mm` excess ("at most 3.0") is re-read from `tube_switch_test`'s `[measured] ... shape step` lines on the re-keyed tree and updated only when it changed. The other promised figures (`own_stow_mm`, `stow_body_mm`, `rest_body_mm`, `rest_main_mm`) measure stowed and drawn states, which no swing anchor changes.

### Blast radius

| header | target | rdeps |
|---|---|---|
| `src/unbound/animation/tube_layout.hpp` | `//src/unbound/animation:tube_layout` | 19 |
| `tools/arm_layout/tube_search.hpp` | `//tools/arm_layout:tube_search` | 4 |
| `unbound/modelling/suit/tube_arms.hpp` | `//unbound/modelling:tube_arms` | 190 (127 tests; manual ones among them: `weapon_clearance_test`, `layout_search_test`, `pack_ridge_test`, `mount_mesh_test`, `suit_mesh_test`, `suit_mesh_quality_test`, `joint_limit_build_test`, `joint_limits_rigor_test`, `//:smoke`) |

`tube_arms.hpp` is included by most of the animation tree. Its edit is five numbers and Doxygen, in one step of its own (step 3). Size: about 8 files (3 headers, 3 sources, `search_main.cpp`, the closed issue file). Three modules, but the `modelling` change is data only. About 60–90 coder turns.

### Derived data

- `k_tube_rows` swing anchors: in scope (step 3).
- Doxygen figures in `tube_layout.hpp` and `tube_arms.hpp`: in scope (steps 3–4).
- ISSUE 26-10-19-02 figures, ISSUE 26-11-23-08 figures (tubes against trunks change with the paths), `docs/status/animation.md`'s tube line, and the umbrella: the orchestrator's, from `search --tubes --report` on the merged tree.
- No snapshot version, kernel hash, hold table, layout or baked map: the tube switch is presentation only.
- Relation tests the new anchors touch, with their margins on the rekey-2 tree:
  - right arm `upper_arm_mm >= 0` (least 105.7) and `forearm_mm >= 0` (least 10.6);
  - reach `<= 0`: right at most -137.2, left at most -52.0 (unchanged);
  - held step `<= 20` (largest 18.6);
  - lift arm `inside_ms <= 17` (largest 7) and `return_mm >= 0` (least 25.0);
  - `shape_step_mm <= end_step_mm + 20` (holds; figure re-read in step 4);
  - `KeysSitWhereTheRowsSay`: swing right of the stow (holds).
  All 14 table-reading targets pass on that tree.

## Acceptance criteria

- `tube_layout.hpp` declares `measureTubeRightArm(TubeLayoutState const&, TubeSwitchKeys const&, double)` with the Doxygen above; the two-argument overload delegates to it with the table's keys.
- `tube_search.hpp` declares `TubeSlotScore`, `tubeSlotScore`, `tubeRowScore`, `TubeSearchResult` (with `budget_hit`), `refineTubeSlot` and `refineTubeRow` with the Doxygen above. `k_tube_step_first_mm` and `k_tube_step_last_mm` are gone.
- `tubeReport` measures the right arm on the printed row's keys.
- In `k_tube_rows`, `git diff` shows exactly the five swing anchors above changed; every other row field is unchanged.
- The commit of step 3 quotes the `runTubes` output on the pre-paste tree (new search, old rows). That output names the five swing anchors above, with `budget_hit` false on every suit.
- The Doxygen figure lists of `measureTubePaths` and `measureTubeRightArm`, the deviation paragraph, and `k_tube_rows`' search and lift-arm sentences read as in the Design.
- `docs/issues/low-26-10-19-05-tube-search-scope.md` is deleted, and `grep -rn 'ISSUE 26-10-19-05'` finds nothing.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass. The manual targets in the blast-radius table pass when run explicitly.

## Test contract

Tests come from the headers above. The new search tests go in a new `tools/arm_layout/tube_search_test.cc`, `size = "large"`. Overload tests go in `src/unbound/animation/tube_layout_test.cc`.

- `measureTubeRightArm(layout, keys, sample_mm)`:
  - Every suit, slot and gun of `tubeSlotGuns`, with `keys = *tubeSwitchKeys(suit, slot, gun)` at 15 mm: all six fields equal the two-argument result exactly.
  - A candidate class: keys from `tubeSwitchKeysOf(row, ...)` where `row` is the shipped row with one slot's swing anchor moved by +40 mm `right`. Every field is finite or `+inf`; the `*_ms` fields lie in [0, the suit's switch duration in ms].
  - Precondition violated (`hand_over` or `take_over` not the table's): unspecified; not tested.
- `tubeSlotScore(suit, slot, row, k_tube_search_sample_mm, trunks)` with `trunks = render::trunkObstacles(render::restThrusterTrunks(suit))`:
  - Every engaged shipped slot: `hard == 0`; `comfort >= soft >= 0`; `length > 0`; `total()` equals `k_tube_hard_weight * hard + k_tube_soft_weight * soft + k_tube_comfort_weight * comfort + length` (by the named constants).
  - A row whose slot swing anchor has `right = 0 mm` (left of every stowed rear face): `hard > 0`, and its total exceeds the shipped slot's.
  - `trunks` empty: `soft` is at most the value with the trunks (an obstacle removed never adds).
  - Deterministic: two calls give equal terms.
  - The light's medium slot (not engaged) violates the precondition; not tested.
- `tubeRowScore(suit, row, sample_mm)`: on the shipped light and heavy rows, it equals the sum of `tubeSlotScore(...).total()` over the engaged slots with the rest trunks.
- `refineTubeSlot`:
  - `budget_s = 0` on the shipped heavy medium slot: the result row equals the seed; `score == tubeSlotScore(...).total()` of the seed; `evaluations == 1`; `budget_hit`.
  - Full budget on the shipped light small slot (about 130 s): `budget_hit` false. `score` is at most the seed's total and equals `tubeSlotScore` of the result row. The result differs from the seed in no field but that slot's swing anchor.
- `refineTubeRow`: `budget_s = 0` on every shipped row: the row equals the seed and `budget_hit` holds. `evaluations` equals the engaged slot count.
- Smoke: `tube_search_smoke_test` (exists) still finds every report field per gun.
- Must not be tested:
  - the weights', comfort's, grid's and steps' values;
  - the shipped anchors' numbers;
  - any clearance figure from the Doxygen lists (measured, not promised);
  - that the heavy's `soft` is positive;
  - that a full refinement from the shipped row returns the shipped row (the grid may find another optimum from a new seed).

## Playtest steps

- P-ARM-68 Tube swings clear of the back on the heavy: `./play`, local match, `suit_model mesh`, heavy CORE then DEEP. Loadout: a chaingun S and a disc launcher M in the tube slots, a large gun on the large carrier. Third person from behind and from the right side at 2 m, 1280x720. Switch 1, 2, 1, 2 and watch each in a replay at 25 %. Then the medium with a chaingun S and a disc launcher M, and the light with a grenade launcher S.
  - Correct: drawing, the gun leaves its stow backward and outward and swings to the right hip without passing through the main orbs, the waist orbs or the thruster trunks; the medium's disc launcher M draws without crossing the stowed chaingun S.
  - Wrong: a barrel through a main orb or a waist orb on the draw; the gun crossing the right forearm before the hand-over.
  - Over-corrected: the swing flung far behind the suit (more than about half a body depth), or a visible kink where the gun turns.
  - Known: on the heavy, in the last frame before a stowing gun lands on its stow, it passes through the hanging large gun (deviation, follow-up in the umbrella). The stowed small gun touches a trunk at rest. Say whether either shows at playing speed.

## Sequencing

1. **animation**: add the keys overload of `measureTubeRightArm` to `tube_layout.hpp`/`.cpp`; the two-argument one delegates. Builds alone; no behaviour change.
2. **tools**: rewrite `tube_search.hpp`/`.cpp` (constants, `TubeSlotScore`, `tubeSlotScore`, `tubeRowScore`, `TubeSearchResult::budget_hit`, `refineTubeSlot`, `refineTubeRow`, the report's arm on the row's keys). Update `runTubes` in `search_main.cpp`. Delete `docs/issues/low-26-10-19-05-tube-search-scope.md` and its `\todo` line. `bazel build //tools/arm_layout:all` passes; rows unchanged.
3. **modelling (data)**: on the step-2 tree, before touching the table, run `bazel run //tools/arm_layout:search -- --tubes` (about 17 min; `--suit light|medium|heavy` runs one suit). The printed swing anchors must equal the five above with `budget_hit` false. If they differ, the step-2 search does not follow its Doxygen: fix the search, not the numbers. Paste the five anchors into `k_tube_rows` and update its two Doxygen sentences. The commit message quotes the printed score lines and rows.
4. **animation (Doxygen)**: run `bazel run //tools/arm_layout:search -- --tubes --report` and `bazel test //src/unbound/animation:tube_switch_test --test_output=all`. Refresh the `measureTubePaths` and `measureTubeRightArm` figure lists, add the deviation paragraph, and re-check the `shape_step_mm` excess figure. The report must reproduce the Design's figures to 0.1; a mismatch means the rows were not pasted exactly.

Steps 1–2 touch disjoint files from `PLAN-backside-finish` (render only) and `PLAN-backside-slide-rows` (modelling `thruster_slide.hpp`, animation `thruster_firing`), so they can run in parallel. Step 3 rebuilds most of the animation tree. Merge it apart from a sibling plan's step that edits `tube_arms.hpp` (none of the drafts does).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Search premise carries probe results (rekey-1, rekey-2, BASE 0e317fc) with passed sanity lines; derived data is listed.
- [x] P-ARM-68 is free; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the shared-header edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants untouched (presentation and tools only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
