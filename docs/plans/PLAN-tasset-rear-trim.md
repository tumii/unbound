# PLAN-tasset-rear-trim: the medium's tasset ends short of its mains' exhaust

Status: ready
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (armour); developer, 2026-11-17, in `docs/plans/PLAN-RUNWAY-visual-fidelity.md` ("fine with the tasset for now, we can prune it back a bit in a follow up")
Concept sources: none (drawn armour; no `guidance/` row, no deviation file)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Since the box model's backpack ends at the stow floor, more of the medium's main exhaust directions are firable, and its rigid hip tasset reaches 12.1 mm into one of them; the accepted overlap was raised from 8 to 14 mm to let that pass.
The medium's tasset is narrowed behind its centre line so that it reaches 4.7 mm at most, and the bound goes back to 8 mm. The heavy's tasset stays as it is: narrowing it makes its overlap worse.

## Scope

- In: a per-suit rear depth share of the hip tasset in the armour layout row; the tasset's rear columns use it; `k_tasset_column_overlap_mm` returns to 8.
- Out: the tasset's front half, its heights, chevron count, the rigid fit, every other plate.

## Current state

- `src/unbound/render/suit_mesh.cpp` `hipTasset`: column `j` of a chevron sits at depth `z = k_tasset_half_depth_share * hz(y) * share`, `share = (j - K) / K` in [-1, 1] (negative: behind the pelvis' centre), `k_tasset_half_depth_share = 0.7` (private). Its Doxygen and the `k_pelvis` clause of `buildSuitMeshes` (`suit_mesh.hpp`) state "`z_j = c.z + 0.7 hz(y) (j - K) / K`".
- `src/unbound/render/suit_mesh.hpp`: `k_tasset_column_overlap_mm = 14.0`, "an accepted overlap (the heavy's tassets beside its waist orbs, the medium's beside its mains)".
- `unbound/modelling/suit/armor.hpp`: `ArmorLayout` (integer fields per suit; `hip_tasset_chevrons` 0 / 2 / 2), its row table, `validArmorLayout`-style checks (`hip_tasset_chevrons <= 4`) and the monotonic check between lighter and heavier suits.

## Design

`ArmorLayout` gains `U8 hip_tasset_rear_percent`: the tasset's half depth behind the centre line as a percentage of the pelvis' half depth. Rows: light 70 (unused: no tasset), medium 50, heavy 70. Validity: `<= 100`, and `> 0` when `hip_tasset_chevrons > 0`. It is not part of the lighter/heavier monotonic rule.

`hipTasset`: `z = (share < 0 ? layout.hip_tasset_rear_percent / 100.0 : k_tasset_half_depth_share) * hz(y) * share`.

Probe `generated/probe/tasset-trim-1/` (BASE `bd7d4a9`; the rear share for both suits by environment, the bound set to 0 so every vertex inside a column is listed; whole `suit_mesh_test` per share). Deepest tasset vertex inside a firable column, mm:

| Rear share | medium | heavy |
|---|---|---|
| 0.7 (today) | 12.07 | 6.01 |
| 0.6 | 8.48 | 7.62 |
| 0.5 | 4.68 | 7.99 |
| 0.4 | 1.19 | 9.67 |
| 0.3 | 0 | 10.56 |

No other case of `suit_mesh_test` fails at any share. Sanity: 0.7 reproduces the known 12.07 and 6.01. Rule fixed before the run: the largest share with both suits at most 8.0 mm; one shared value (0.5) meets it with 0.015 mm to spare on the heavy, so the share is per suit: medium 0.5 (4.68 mm, 3.3 mm under the bound), heavy 0.7 (6.01 mm, 2.0 mm under).

### Public API sketch

`unbound/modelling/suit/armor.hpp`:

```cpp
    U8 hip_tasset_chevrons;
    /// The hip tasset's half depth behind the pelvis' centre line, as a percentage of the pelvis'
    /// half depth at the row's height (its front half is 70 %). Read only with
    /// `hip_tasset_chevrons > 0`.
    U8 hip_tasset_rear_percent;
```

The struct comment gains "`hip_tasset_rear_percent`: how far the tasset reaches behind the hip's centre line"; the validity function's Doxygen gains "`hip_tasset_rear_percent <= 100`, and `> 0` when `hip_tasset_chevrons > 0`".

`src/unbound/render/suit_mesh.hpp`:

```cpp
/// \brief How deep (mm) a hip tasset vertex may lie inside a firable rest exhaust column: an
///   accepted overlap (the heavy's tassets beside its waist orbs, the medium's beside its
///   mains).
inline constexpr double k_tasset_column_overlap_mm = 8.0;
```

`buildSuitMeshes`, `k_pelvis` clause: "column `j` at depth `z_j = c.z + w_j hz(y) (j - K) / K`, `w_j = 0.7` for `j >= K` (the centre column and those ahead of it) and `A.hip_tasset_rear_percent / 100` for `j < K`".

### Blast radius

- `armor.hpp` (`//unbound/modelling:suit`): included by most of the tree; one field and three row entries: step 1, alone. `suit_mesh.hpp/.cpp` (`//src/unbound/render:suit_mesh`, 37 dependents): one constant, one line, Doxygen.
- Size: 3 files, about 15 coder turns.

### Derived data

- None of kernel hash, tables, layouts (drawn armour). `tools/mesh_stats` counts unchanged (same grid).
- Tests whose contract changes (the tester's): `suit_mesh_test.cc` cases that compute the tasset's column depths from 0.7 for every column; the armour layout's validity and row tests.

## Acceptance criteria

- `armorLayout(medium).hip_tasset_rear_percent == 50`, heavy 70, and the validity check accepts all three rows and rejects a row with a tasset and a rear percent of 0 or above 100.
- On the medium, the tasset's inner grid columns behind the centre sit at `hip_tasset_rear_percent / 100` of the pelvis' half depth times the column share; the centre column and those ahead are unchanged; the heavy's tasset is vertex for vertex the parent commit's.
- Every pelvis and thigh armour vertex meets the torso clearance clause with `k_tasset_column_overlap_mm == 8.0` on every suit.
- Vertex counts, order, mirror rule and lit vertices of the pelvis armour are unchanged.

## Test contract

`ArmorLayout` validity: the classes rear percent 0 with and without a tasset, 1, 100, 101.

`buildSuitMeshes` (medium, heavy): the documented column depths for `j < K`, `j == K`, `j > K`; the rigid-surface, resting and lap relations of the tasset (unchanged contract) still hold on the narrowed plate; torso clearance with the constant.

Smoke: every suit and style still builds non-empty meshes with positive volume.

Not to be tested: the row values as tuning (beyond the relation "the medium's rear share is below its front share"), the measured depths.

## Playtest steps

- P-REN-99 Medium tasset from behind (DEEP medium, `tools/scene_viewer/scenes/deep_plates_h_mail_hip_shoulder.sh` `medium_hip_back` and `medium_hip_side`, and in game jetting straight up, from behind): the tasset is a little shorter toward the back than toward the front, and the mains' flames pass behind it. Correct: an even plate whose rear edge stops ahead of the flame. Wrong: a flame through the plate; a visible step or kink where the rear half begins. Over: a tasset so short at the back that the hip ball shows from behind.

## Sequencing

1. `armor.hpp`: the field, the three row entries, validity and Doxygen. Builds alone (nothing reads it).
2. `suit_mesh.cpp/.hpp`: the rear share in `hipTasset`, its Doxygen, the clause, the constant back to 8.

Not in parallel with another plan on `suit_mesh.cpp` or on `//unbound/modelling:suit` headers.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (drawn armour only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: the look of the asymmetric plate (the prober cannot render); the figures after `PLAN-foot-thruster-move` (it changes which columns are firable for the foot pods only, not for the mains or the waist pods, so the tasset's figures should stand; the acceptance check with the 8 mm bound finds a difference).
