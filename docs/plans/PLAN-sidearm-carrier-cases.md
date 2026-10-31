# PLAN-sidearm-carrier-cases: the arm and hold searches stop covering side arms on carriers they can no longer ride

Status: ready
Pair: normal (no sim, wire or threading change, but a long-running test matrix may need judgement)
Backlog source: none of its own; prepares docs/plans/PLAN-wrist-crossbow.md and follows docs/plans/PLAN-arm-slot-weapons.md
Concept sources: guidance/unbound - loadout.csv row "sidearm (sa),all armors; plenty unique weapons to choose from, some (very few) armor specific weapons"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second of three plans. `PLAN-arm-slot-weapons.md` must have landed: this plan reads its `carrierTakes`. `PLAN-wrist-crossbow.md` follows.

## Goal

Side arms now ride only the side-arm carrier, yet the arm-layout, hold and tube models still enumerate them on the small and medium carriers. Those cases can no longer occur, and each new side arm would drag in tube, steady and residual data for them. Removing them cuts test time and lets the two wrist crossbows land with side-arm-carrier data alone.

## Scope

- In:
  - Every enumeration of guns per carrier in `animation` and `tools/arm_layout` reads `carrierTakes`.
  - The table rows that existed only for those cases go: 76 `k_hold_cover_residuals` rows and 12 `k_steady_pitch_intervals` rows.
  - Doxygen of the changed enumerations.
- Out (non-goals and follow-ups):
  - Re-running any search: hold curves, tube rows and steady intervals of other guns keep their values.
  - Removing general code that answers a raw array with a side arm on a small carrier (`carrierClass`, `heldGunBox`, `weaponTriggerBox`, `tubeStowKey`).
  - The large carrier's gun set (`holdGunSet`'s `k_large` branch): no side arm in it.
  - Any `weapon_geometry.hpp` or hold-curve change.

## Current state

Enumerations that pair a side arm with a larger carrier, all in the header doc and the code:

- `src/unbound/animation/held_arm_model.cpp` `heldCases`: "ranks at or below `c`".
- `src/unbound/animation/arm_layout.cpp` `armLayoutStows`: `add_carrier(k_small, {k_side_arm, k_small})`, `add_carrier(k_medium, {k_side_arm, k_small, k_medium})`.
- `src/unbound/animation/arm_layout.cpp` `handMountViolations`: "ranks `<= c`".
- `src/unbound/animation/tube_layout.cpp` `tubeSlotGuns`: side-arm, small, and on the medium slot medium.
- `tools/arm_layout/hold_search.cpp` `holdGunSet`: hand-held classes, "ranks at or below the class".
- `tools/arm_layout/layout_search.cpp` `searchSteadyIntervals`: takes its guns from `heldCases`, skipping the side-arm carrier, so it follows `heldCases` without an edit.

Tables holding the results:

- `unbound/modelling/suit/hold_table.hpp` `k_hold_cover_residuals`: 453 rows. 79 name a side arm; 3 of those have `.cls = HoldClass::k_side_arm`, so 76 go. `tools/arm_layout/hold_search_test.cc` `EverySampleKeepsTheHoldRulesAndEveryResidualIsListedAtItsValue` demands that a residual is listed exactly when the report finds one.
- `unbound/modelling/suit/steady_pitch.hpp` `k_steady_pitch_intervals`: 42 rows, 12 of them the four side arms on the three suits. A side-arm carrier never steadies, so a side arm's row is not read in play once side arms ride only that carrier.

`largestWeaponOf` filters by the weapon's own category and is unchanged. `placedOn` is unchanged: a side arm placed on `k_side_arm` fills no other position.

Issues: 26-10-19-14 (heavy thin guns get no steady) still holds for small guns; do not touch it.

## Design

- Modules: `animation`, `modelling` (data rows and docs only), `tools/arm_layout`. No new edge: `animation` and `tools/arm_layout` already include `unbound/game/loadout.hpp`.
- Threads: none.
- Numbers: 453 - 76 = 377 residual rows; 42 - 12 = 30 steady rows. Both come from the counts above and are checked by the tests, not by this text.
- Curves stay: the coder deletes rows and never pastes `search` output. A hold or steady value of another gun must not move.

### Public API sketch

No signature changes. Doxygen changes, in the words the tester reads:

```cpp
/// \brief The cases of `set` for `suit`. The guns: for every carrier class `c` of `k_side_arm`,
///   `k_small`, `k_medium` (in that order) whose capacity `describe(suit).capacity` is non-zero,
///   every weapon (ascending `WeaponType`) of `k_side_arm`, `k_small` or `k_medium` category with
///   `carrierTakes(c, category(weapon))`, each on carrier `c` (`placedOn(suit, weapon, c)`).
///   The rest as today.
[[nodiscard]] std::vector<HeldArmCase> heldCases(/* unchanged */);

/// \brief The stow obstacles of `suit` at rest: for the small carrier (when `capacity.small > 0`)
///   every `k_small` weapon, then for the medium carrier (when `capacity.medium > 0`) every
///   `k_small` and `k_medium` weapon, each in `weapon::WeaponType` order. The rest as today.
[[nodiscard]] std::vector<ArmLayoutStow> armLayoutStows(suit::SuitType suit);

/// \brief `handMountViolations`: as today, with the pair filter "`w`'s category is `k_side_arm`,
///   `k_small` or `k_medium` and `carrierTakes(c, category(w))`".

/// \brief The guns a stow slot's tubes carry: `k_small` every small weapon; `k_medium` every
///   small and medium weapon, each in the weapon table's order; empty when the suit has no such
///   slot (`tubeArm` nullopt). A side arm is never stowed on a tube.
/// \pre `suit` valid.
[[nodiscard]] std::vector<weapon::WeaponType> tubeSlotGuns(suit::SuitType suit, StowSlot slot);

/// \brief The guns the hold rules cover for `cls` on `suit`, ascending `WeaponType`: for a
///   hand-held class every weapon whose category is `k_side_arm`, `k_small` or `k_medium` with
///   `carrierTakes(holdClassCarrier(cls), category)`; `k_large` and `k_arm` as today. Empty for a
///   class the suit has no carrier of. Pure.
[[nodiscard]] std::vector<weapon::WeaponType> holdGunSet(suit::SuitType suit, HoldClass cls);
```

`steady_pitch.hpp`: "The searched steady intervals, every gun a small or medium carrier holds, of every suit; a gun not listed has `k_no_steady_pitch`, which is every side arm, since a side-arm carrier never steadies."

`hold_table.hpp` `k_hold_cover_residuals`: no doc change beyond the array size.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/modelling/suit/hold_table.hpp` | `//unbound/modelling:hold_table` | 299 |
| `unbound/modelling/suit/steady_pitch.hpp` | `//unbound/modelling:suit` | 362 |
| `src/unbound/animation/arm_layout.hpp` | `//src/unbound/animation:arm_layout` | 46 |
| `src/unbound/animation/held_arm_model.hpp` | `//src/unbound/animation:held_arm_model` | 12 |
| `src/unbound/animation/tube_layout.hpp` | `//src/unbound/animation:tube_layout` | 5 |
| `tools/arm_layout/hold_search.hpp` | `//tools/arm_layout:hold_search` | 4 |

The two `modelling` tables reach many targets but change as data only, so they go in one small step of their own.

Expected size: 10 production files (5 headers, 3 `.cpp`, 2 tables), perhaps 2 test files, 3 modules, about 40 coder turns. Three modules is at the guide's limit; all three lie on the path from one enumeration rule to its data, and neither table can be cut without the enumeration change.

## Acceptance criteria

1. `heldCases`, `armLayoutStows`, `handMountViolations`, `tubeSlotGuns` and `holdGunSet`, on each of light, medium and heavy, return no side arm on any carrier but the side-arm carrier.
2. The same functions keep every small and medium gun on every carrier they covered before, for each suit: the sets differ only by the removed side arms.
3. `k_hold_cover_residuals` has no row of a side arm with a class other than `k_side_arm`, and every row it keeps is byte-identical.
4. `k_steady_pitch_intervals` has no side-arm row, and every row it keeps is byte-identical.
5. `k_hold_curves` and `k_tube_rows` are untouched (`git diff` shows no change to their rows).
6. `k_kernel_identity_hash` is untouched.
7. `tools/run_tests.sh` and the three merge gates pass.

## Test contract

Do not test: searched values, row counts as literals, cover or residual numbers.

- `tubeSlotGuns`: for each suit and each slot it has, no result has side-arm category, and every result satisfies `carrierTakes` for that slot's carrier. Empty for a slot the suit lacks.
- `holdGunSet`: for each suit and hand-held class, the result equals the weapons of category side arm, small or medium with `carrierTakes(holdClassCarrier(cls), category)`; empty when the suit has no such carrier.
- `heldCases`: for each suit and both sets, every case satisfies `carrierTakes(c.carrier, category(c.weapon))`. Side-arm-category weapons appear on `k_side_arm` and only there; the pistol still appears there with its driven cases.
- `armLayoutStows`: for each suit, no stow's weapon has side-arm category.
- `handMountViolations`: for each suit, no violation names a side arm on a small or medium carrier.
- `k_steady_pitch_intervals`: no entry's weapon has side-arm category.
- `k_hold_cover_residuals`: for every entry with a side-arm weapon, `cls == k_side_arm`.
- Smoke: `HoldMatrixTest`, `held_arm_model_test` and `tube_hold_test` pass unchanged on all three suits.

Existing suites to check (the coder edits one only if it fails because it enumerated the removed cases, and lists it for the tester's audit): `held_arm_model_test.cc`, `held_arm_report_test.cc`, `tube_hold_test.cc`, `tube_switch_test.cc`, `weapon_motion_test.cc`, `tools/arm_layout/hold_search_test.cc`. A test that placed a thumper or a pistol on a small carrier to reach a steady or a stow moves to `k_chaingun_s`; a test of raw-array behaviour of `carrierClass` stays.

## Playtest steps

None: nothing a player sees changes. If a held pose of a small or medium gun changed, that is a bug, and the byte-identical criteria above catch it.

## Sequencing

1. `holdGunSet` and its header, `heldCases`, `armLayoutStows`, `handMountViolations`, `tubeSlotGuns` and their Doxygen. Commit with the table edits of step 2: `HoldMatrixTest` is red in between, because the listed residuals outnumber the report.
2. `hold_table.hpp`: delete every `k_hold_cover_residuals` row with a side-arm `.weapon` and `.cls` other than `k_side_arm`, and set the array size. `steady_pitch.hpp`: delete the side-arm rows and set the size. Use a throwaway script run outside the tree, or careful edits; never paste `search` output.
3. Fix the suites the run names, per the test contract.

Runs alone: it touches the tables `PLAN-wrist-crossbow.md` adds to.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
