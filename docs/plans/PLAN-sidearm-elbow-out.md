# PLAN-sidearm-elbow-out: the right elbow points outward on every side-arm hold

Status: ready
Pair: normal (data plus three small presentation rules; every number measured by probe; several relation tests to keep)
Backlog source: none (developer report, planning session 2026-11-30: screenshots `screenshots/screenshot_20261130_084122.png`, `screenshot_20261130_084323.png`, medium suit with the thumper, "when aiming a little bit down, the elbow goes inwards instead of outwards, leading to an extremely unnatural pose")
Concept sources: none (presentation; no CSV row). Builds on the side-arm hold decisions 22 (centred two-handed stance, grip never left of the body axis) and 23 (wrist bound) in `docs/plans/PLAN-RUNWAY-sidearms.md`.
Owner of the plan: planner + developer.

## Goal

With a side arm in hand, the right elbow bends outward and down, as in a real two-handed pistol stance, never inward across the chest. Today the light's elbow points inward from -15 to +20 degrees of view pitch (up to 77 mm), and the medium's at every pitch from -60 to +60 (up to 154 mm at -45). The hold search placed it there to keep the wrist straight with a centred gun.

Developer decisions (2026-11-30):
- The arm gets straighter, so the grip moves out rather than the wrist bending more. The fallback was an off-centre grip; the probes did not need it.
- The rule covers all three suits. The heavy already meets it (its elbow is at least 203 mm out everywhere) and keeps its rows.

## Scope

- In:
  - A new hard hold rule in the hold search (`tools/arm_layout`): on a side-arm sample with |pitch| <= 60, the right elbow lies at least 20 mm outward of the shoulder-wrist line.
  - New light and medium `k_side_arm` hold rows that meet it.
  - The derived data they invalidate, and three small repairs the new rows need:
    - a side-arm carry drop;
    - the medium pistol reload band;
    - the pistol magazine clearance.
- Out:
  - The heavy's rows.
  - The wrist bound and the centred-grip rule (both unchanged).
  - The other hold classes.
  - ISSUE 26-11-28-22 (medium arm in view looking down) and ISSUE 26-11-28-21 (the medium's recorded airborne cases). Both stay open unless their own tests say otherwise; the coder does not chase them.
  - The hold search's budget, seeds and algorithm.

## Current state

- `unbound/modelling/suit/hold_table.hpp`:
  - `k_hold_curves`: per suit and `HoldClass`, 7 keys (pitches -89, -60, -30, 0, 30, 60, 89), each with `grip`, `barrel` and `elbow_hint` (the right arm's elbow pole) in the hold frame (right, horizontal forward, up).
  - `k_hold_cover_residuals`: 413 entries.
  - The `\detail` lists keys moved by hand after the search.
- `unbound/kinematics/weapon_pose.hpp` `holdElbowPole` reads the pole. `src/unbound/animation/human_arm_pose.*` bends the right arm toward it (`settledHoldArms`).
- `tools/arm_layout/hold_search.hpp/.cpp`:
  - `HoldMeasure` (aim error, cover, reach margin, limits, clips, barrel up, `wrist`, `support_margin_mm`);
  - `holdHardFailure`, `holdFailureDepth`, `holdWristExcessDeg`, `holdSupportDeficitMm`;
  - `measureHold` builds the look-posed right arm (`arms_posed`) and the `detail::HoldFrame frame`;
  - `searchHold` adds 1000 unyielding failures for a side-arm key with `grip.right < k_hold_side_arm_grip_right_min` (0 mm);
  - `k_hold_budget_s = 30.0`.
  `tools/arm_layout/search_main.cpp` prints `fail ...` lines with `wrist` and `support` fields.
- `unbound/modelling/suit/steady_pitch.hpp` `k_steady_pitch_intervals`: medium `k_pistol` and `k_wrist_crossbow` side-arm support rows -40..50.
- `src/unbound/animation/reload_pose.cpp` `reloadPitchBand`: medium pistol `{-39.0, 29.0}`. The header doc lists every band.
- `src/unbound/animation/reload_hand.hpp`: `k_pistol_magazine_clearance = 10.0 * mm`.
- `src/unbound/animation/hand_carry.hpp`: `k_hand_carry_drop_mm = 350.0` for every hand gun. `hand_carry.cpp` `handCarryPose` builds the carry from the level held box (`firingWeaponPose` at a level look), so a lower level side-arm key lowers the side-arm carry.
- `src/unbound/physics/kernel_identity_test.cc` `k_kernel_identity_hash = 0x7249197e28d0c224ULL`. The simulation fires from the held muzzle, so the hold rows are sim-visible.

### Probe evidence

All probes are under `generated/probe/`. Rounds 1–8 are on BASE `ac23b32`, round 9 on `3c2d146`. Each round's `probe.patch` is cumulative, every sanity line passed, and no fix moved a number.

- `sidearm-elbow-1`: today's elbow offset from the shoulder-wrist line, along the hold frame's right, for every suit, side arm and pitch -60..60 (step 5). Every side arm gives the same values.
  - Light: negative at -15..+20, worst -77.4 at 0.
  - Medium: negative at every pitch, worst -153.5 at -45.
  - Heavy: at least +203.2.
- `sidearm-elbow-2`: the rule added to the search.
  - Light: hard 0 (keys -30 and 0 moved).
  - Medium: stuck at hard 119 from today's seed.
- `sidearm-elbow-3` to `-5`: medium seeds. Poles at +500 overshoot and break the wrist (extension past 45). Poles at +150..+250 come close. Round 5's seed 7 (key -30 grip forward +30 mm) reaches hard 0, residuals 0, centred rule kept.
- `sidearm-elbow-6`: the ±89 barrels pinned to today's values (the search had moved them, which breaks `weapon_pose_test`'s vertical fallback heading). A grid over the light key 0. Grip (4, 525, -110) with pole (250, 266, -1108) is hard 0 and clears the light airborne A4/A7 cases that the searched row (4, 507, -139) broke (1.1–5.7 mm abdomen clips, right-arm limits).
- `sidearm-elbow-7`: the side-arm carry fails only its reach gap (light -31.09 mm, medium -6.25 mm). The shared carry search has no candidate that clears every carrier. The medium pistol reload band clears at lo -36.
- `sidearm-elbow-8`: a side-arm carry drop sweep. 300 mm is the largest with every gap >= 0 on all suits: light reach +2.86, medium +24.46, heavy body +67.65; unseen guns unchanged (7). At light pitch 0, p 0.39–0.41, the left hand is 1.02 mm short of its magazine target at full reach. This is the loose-part overlap.
- `sidearm-elbow-9` (integration, BASE `3c2d146`): everything in this plan applied and the data regenerated.
  - `bazel test //...` 876 of 878 pass. The 2 failures are test expectations this plan changes (Test contract, items 3 and 4).
  - Merge-gate dependency scripts clean.
  - Residuals 413 -> 406.
  - Kernel hash `0xee984015f120775c`.
  - Elbow offsets over -60..60:

| suit | min elbow outward | wrist deviation | wrist flexion | reach |
|---|---|---|---|---|
| light | +33.0 mm | -1.0..39.8 | -38.4..8.4 | 0.713..0.871 |
| medium | +20.4 mm | -1.2..45.0 | -42.8..-3.8 | 0.801..0.895 |
| heavy (unchanged) | +203.2 mm | not ruled | not ruled | 0.487..0.561 |

## Design

### 1. The hold rule (tools/arm_layout, search side)

`hold_search.hpp/.cpp`:
- `HoldMeasure` gains `std::optional<double> elbow_lateral_mm`. `measureHold` engages it on every `k_side_arm` sample, every suit, from the look-posed right arm `r = arms_posed.right`: with `S = r.shoulder`, `u = unit(r.wrist - S)`, `e = r.elbow - S`, `elbow_lateral_mm = dot(e - u * dot(e, u), frame.right)` in mm (`frame` the sample's `detail::HoldFrame`).
- `k_hold_elbow_out_min_mm = 20.0` (engineering choice: visibly outward, not merely on the line).
- `holdElbowDeficitMm(cls, pitch_deg, m)`, plus `holdHardFailure` and `holdFailureDepth` gaining the term, as in the API sketch.
- `search_main.cpp`: the `fail` line gains ` elbow <mm|->` after `support`.
- `k_hold_budget_s` stays 30.

### 2. The rows (modelling)

Replace the light and medium `k_side_arm` curves in `k_hold_curves` with these keys (grip mm | barrel thousandths | elbow_hint mm; right, forward, up):

Light:

| key | grip | barrel | elbow_hint |
|---|---|---|---|
| -89 | 90, 164, -492 | -5, 23, -1000 | 475, -112, -181 |
| -60 | 379, 189, -523 | -11, 504, -864 | 509, -145, -356 |
| -30 | 1, 465, -285 | -6, 882, -470 | 389, 328, -1326 |
| 0 | 4, 525, -110 | 0, 1000, 26 | 250, 266, -1108 |
| 30 | 1, 505, 195 | 0, 864, 504 | 161, 498, -113 |
| 60 | 301, 433, 230 | -10, 489, 872 | 431, 429, -146 |
| 89 | 160, 1, 342 | -5, 17, 1000 | 475, 30, -279 |

Medium:

| key | grip | barrel | elbow_hint |
|---|---|---|---|
| -89 | 462, 395, -456 | 0, 18, -1000 | 1203, -125, 120 |
| -60 | 255, 582, -423 | -6, 519, -855 | 679, 206, -346 |
| -30 | 0, 535, -267 | -22, 878, -478 | 145, 246, -360 |
| 0 | 14, 560, -94 | 4, 1000, 23 | 150, 318, -343 |
| 30 | 0, 552, 185 | 0, 862, 508 | 305, 258, -368 |
| 60 | 204, 511, 234 | -6, 489, 872 | 272, 517, -188 |
| 89 | 219, 2, 373 | 0, 18, 1000 | 563, 34, -307 |

The `k_hold_curves` `\detail` is updated to say what it now holds:
- every side-arm curve keeps the right elbow at least `k_hold_elbow_out_min_mm` outward over -60..60 (`holdElbowDeficitMm`);
- the light's key 0 was set by hand (grip (4, 525, -110), pole (250, 266, -1108)) so that the arm stays clear of the abdomen and inside its limits airborne at pitch 0 (A4, A7);
- the light's and medium's side-arm ±89 barrels are kept from the previous rows (the vertical fallback heading).

The sentence about the medium's ±89 keys being "its one-handed row's" is kept only if still true of the medium rows above. The ±89 keys are unchanged in grip and pole; the barrels are pinned.

### 3. Derived data (regenerated by the coder, mechanically)

- `k_hold_cover_residuals`: replaced with the residual lines of `bazel run //tools/arm_layout:search -- --hold --report`, in its order; array size 406. The seven medium side-arm cover residuals at -65 disappear. The report prints its C++ lines (`printHoldReport`).
- `k_steady_pitch_intervals` (`steady_pitch.hpp`): medium `k_pistol` and `k_wrist_crossbow` side-arm rows -40..50 -> -89..50. This is the output of `bazel run //tools/arm_layout:search -- --suit medium --steady`. Every other light and medium row was printed unchanged.
- `k_kernel_identity_hash` -> `0xee984015f120775cULL`. Recompute it: if the coder's tree differs from the probe's, take the value the test prints and say so in the commit message.

### 4. Repairs the new rows need (animation)

- Side-arm carry (`hand_carry.hpp/.cpp`): `k_hand_carry_side_arm_drop_mm = 300.0` and `handCarryDropMm(HoldClass)` (API sketch). `handCarryPose` uses `handCarryDropMm(holdClassForSlot(state.spawn.suit_type, slot, state.spawn.loadout.weapons))` instead of `k_hand_carry_drop_mm`. The `handCarryPose` `\detail` says "`handCarryDropMm` of the slot's hold class" where it says `k_hand_carry_drop_mm`. `hand_carry` gains the BUILD dep `//unbound/modelling:hold_table` and includes `unbound/modelling/suit/hold_table.hpp`.
- Medium pistol reload band (`reload_pose.cpp` `k_pistol_bands`): `{-39.0, 29.0}` -> `{-36.0, 29.0}`. The `reloadPitchBand` doc lists the pistol bands as `{-31, 31}, {-36, 29}, {-7, 82}`.
- Pistol magazine clearance (`reload_hand.hpp`): `k_pistol_magazine_clearance` 10 mm -> 7 mm. The magazine's top face stops 7 mm below the fist, which shortens the left hand's travel by 3 mm. The light's left arm reaches the deepest point at level aim (it was 1.02 mm short at full reach).

### Public API sketch

```cpp
// tools/arm_layout/hold_search.hpp
/// \brief The side-arm elbow rule's minimum: on a side-arm sample with |pitch| <= 60 degrees the
///   right elbow lies at least this far (mm) outward of the shoulder-wrist line.
inline constexpr double k_hold_elbow_out_min_mm = 20.0;

struct HoldMeasure {
    // ... existing members ...
    /// For a `k_side_arm` sample (every suit): the look-posed right elbow's offset (mm) from the
    /// shoulder-wrist line along the hold frame's right, positive outward (toward the body's
    /// right): with `S` the shoulder, `u = unit(wrist - S)`, `e = elbow - S`, `dot(e - u * dot(e,
    /// u), right)`; empty for every other class.
    std::optional<double> elbow_lateral_mm;
};

/// \brief How far (mm) the elbow of `m` falls short of the outward minimum: 0 unless `cls ==
///   HoldClass::k_side_arm`, `|pitch_deg| <= k_hold_wrist_band_deg` (60) and
///   `m.elbow_lateral_mm` is engaged; otherwise `max(0, k_hold_elbow_out_min_mm -
///   *m.elbow_lateral_mm)`. Pure.
[[nodiscard]] double holdElbowDeficitMm(HoldClass cls, double pitch_deg, HoldMeasure const& m);

// holdHardFailure: additionally true when holdElbowDeficitMm(cls, pitch_deg, m) > 0.
// holdFailureDepth: additionally adds holdElbowDeficitMm(cls, pitch_deg, m) (mm).
// (Both Doxygen blocks name the new term in their rule lists.)

// src/unbound/animation/hand_carry.hpp
/// \brief How far (mm) a side arm's carry lies below its level held box, along the rest chest's
///   up; every other hand gun's carry lies `k_hand_carry_drop_mm` below.
inline constexpr double k_hand_carry_side_arm_drop_mm = 300.0;

/// \brief The carry drop (mm) of a hand gun of hold class `cls`: `k_hand_carry_side_arm_drop_mm`
///   for `HoldClass::k_side_arm`, `k_hand_carry_drop_mm` for every other class. Pure.
[[nodiscard]] constexpr double handCarryDropMm(HoldClass cls);
```

`handCarryPose`'s contract changes only in the drop term (above). Its probe identity (`carryBox` of the four constants) becomes "`carryBox` with `drop = handCarryDropMm(class of the slot)`".

### Blast radius

| changed header / file | target | dependents |
|---|---|---|
| `hold_table.hpp` (rows, residuals) | `//unbound/modelling:hold_table` | 549 |
| `steady_pitch.hpp` | `//unbound/modelling:suit` | 636 |
| `hand_carry.hpp` | `//src/unbound/animation:hand_carry` | 197 |
| `reload_hand.hpp` | `//src/unbound/animation:human_arm` | 189 |
| `reload_pose.cpp` | `//src/unbound/animation:reload_pose` | 190 |
| `hold_search.hpp/.cpp`, `search_main.cpp` | `//tools/arm_layout:hold_search` | 5 |

All edits are data or API-additive. No header the whole tree includes gets a signature change. 12 files (the table plus `hold_search.cpp`, `search_main.cpp`, `hand_carry.cpp`, `reload_pose.hpp`, the animation `BUILD.bazel` and `kernel_identity_test.cc`). 4 modules (tools/arm_layout, modelling, animation, physics test data). About 40–70 coder turns, dominated by two full test runs.

### Derived data

- In scope: `k_hold_cover_residuals` (406), the two medium steady rows, `k_kernel_identity_hash`, the `reloadPitchBand` doc, the `k_hold_curves` doc.
- Unchanged (checked in the integration probe): `k_hold_yields` (174 entries, as printed), the heavy rows, every other steady row, the snapshot version (no serialized field changes; only the kernel hash moves, as with every earlier hold-row change), the tube and carry search reports apart from the side-arm carrier.
- Margins the new numbers leave (probe 8, 9):
  - side-arm carry reach: light +2.86 mm, medium +24.46 mm;
  - heavy carry body gap: +67.65 mm;
  - medium wrist deviation: 45.0 at -35 (on the bound);
  - medium minimum elbow: +20.4 mm at +60.

## Acceptance criteria

1. `holdHardFailure` counts the elbow rule as stated. `search --hold --report` prints `hard 0` for every suit and class on the shipped rows (hold_search_test).
2. For light, medium and heavy, every side arm and every check pitch in [-60, 60], `measureHold(...).elbow_lateral_mm >= 20` mm.
3. The light and medium `k_side_arm` rows equal the two tables above, and the heavy rows are byte-equal to `ac23b32`.
4. `k_hold_cover_residuals` equals the report (406 entries). The medium pistol and wrist crossbow side-arm rows of `k_steady_pitch_intervals` read -89..50.
5. `handCarryDropMm(k_side_arm) == k_hand_carry_side_arm_drop_mm`, and every other class gives `k_hand_carry_drop_mm`. `handCarryPose` uses it.
6. `reloadPitchBand(k_medium, k_pistol) == {-36, 29}`. `k_pistol_magazine_clearance == 7 mm`.
7. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

1. `holdElbowDeficitMm`:
   - classes: a non-side-arm class gives 0; side arm with |pitch| > 60 gives 0 (boundary: 60 is ruled, 61 is not); an empty `elbow_lateral_mm` gives 0.
   - Side arm with |pitch| <= 60: lateral 21 gives 0, lateral 19 gives 1, lateral -10 gives 30 (one unit inside and outside the 20 mm boundary).
   - `holdHardFailure` is true exactly when the deficit is > 0 and nothing else fails; `holdFailureDepth` grows by the deficit.
2. `measureHold` on the shipped table:
   - `elbow_lateral_mm` is engaged for every side-arm sample of every suit and empty for the other classes;
   - it is >= `k_hold_elbow_out_min_mm` on every side-arm sample in [-60, 60] (light, medium, heavy).
   Assert the relation to the constant, not a value.
3. `handCarryDropMm`:
   - `k_side_arm` gives `k_hand_carry_side_arm_drop_mm`; `k_small`, `k_medium` and `k_large` give `k_hand_carry_drop_mm`.
   - Update `src/unbound/app/hand_carry_test.cc` `HandCarryPoseTest.IsTheLevelHeldBoxTurnedAndMovedOnTheRestChest`: its expected box uses `handCarryDropMm` of the slot's class, not `k_hand_carry_drop_mm`. Today it fails by exactly 50 mm on side-arm slots.
   - Update `tools/arm_layout/hand_carry_probe_test.cc`: the identity test and the gap test use the per-carrier candidate (side arm: drop `k_hand_carry_side_arm_drop_mm`).
4. `src/unbound/animation/sidearm_snap_test.cc` `TheRightHandTurnsIntoTheLinkHandThenIntoTheHold`:
   - The check `turnToLink(at(0.25)) < turnToLink(at(0.02))` assumes the hand starts away from the link hand. On the light at pitch 0 it starts 0.005 rad from it and drifts to 0.094 rad at 0.25 before landing on it by 1/2.
   - The draw contract (`sidearm_hand.hpp`) promises that the hand reaches the link hand by 1/2 and that every turn stays under the hand-follow jump limit, not a strictly shrinking turn.
   - Replace the check with: `turnToLink(at(0.45)) < turnToLink(at(0.25))` (kept), and `turnToLink` at 0.25 at most `max(turnToLink(at(0.02)), 0.2)` rad.
5. Smoke: the existing `held_arm_model_test` (A4), `body_no_clip_test` (A7), `sidearm_reload_test`, `hand_pose_test` (loose parts), `support_hold_test`, `support_search_test` and `hold_search_test` pass on the new data unchanged, apart from the residual and steady tables they compare against.
6. Do not test: the row values, the 20 / 300 / 7 / -36 literals, the hash.

## Playtest steps

- P-ARM-80 Side-arm elbow out: `./play --host` on `drop`, light then medium suit, loadout with the pistol and the thumper, 720p.
  - (1) First person, look from 45 degrees up to 45 degrees down slowly: the right forearm comes up from the lower right edge toward the centred gun, and the elbow (when visible) is below and to the right of the line from shoulder to hand.
  - (2) Third person or a bot holding each, side and front at 3 m, pitches -30, 0 and +30: the elbow points out and down.
  - (3) Switch from a robot-carried gun and back: the lowered side arm in the carry sits a little higher than before and the hand still holds it.
  - (4) Reload the pistol at level aim on the light: the magazine drops onto the open left palm with no overlap.
  - Wrong: the elbow tucked in front of the chest (the screenshots).
  - Over-corrected: a chicken-wing elbow far out to the side, or the wrist visibly bent back at -30..-40 on the medium (the wrist sits at its 45-degree bound there).

## Sequencing

1. `tools/arm_layout`: the measure, the constant, `holdElbowDeficitMm`, the hard-failure and depth terms, and the `fail` line field. Builds alone. With today's rows `hold_search_test` would now fail, so do not commit this step alone; steps 1–4 are one commit.
2. `hold_table.hpp`: the light and medium side-arm rows and the `\detail` text; `k_hold_cover_residuals` regenerated from the report.
3. `steady_pitch.hpp` (two medium rows); `reload_pose.cpp/.hpp` (band and doc); `reload_hand.hpp` (clearance); `hand_carry.hpp/.cpp` and BUILD (side-arm drop).
4. `kernel_identity_test.cc` hash. Then `tools/run_tests.sh` and the gate scripts. The two test expectations in Test contract items 3 and 4 are the tester's. Until the tester lands them, the coder reports exactly those two failing targets, as named there.

Conflicts:
- `PLAN-impaler-xs-arms.md` (residuals in `hold_table.hpp`): run one after the other. The second regenerates the residuals on the tree it finds.
- `PLAN-weapon-rename-imploder.md`: renames `k_wrist_crossbow` in `steady_pitch.hpp` and `hold_table.hpp`, which is textual only. Whichever lands second adapts the names.
- Not beside any other plan editing `hold_table.hpp`, `steady_pitch.hpp`, `hand_carry.*` or `reload_*`.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch with `\brief` and the input classes of `holdElbowDeficitMm`.
- [x] Numbers sourced: 20 mm (engineering), rows (probes 5, 6), 300 mm (probe 8), 7 mm (probe 8, the 1.02 mm shortfall plus margin), -36 (probe 7), hash (probe 9).
- [x] Current state cited from the code read (hold_search, hold_table, steady_pitch, reload_pose, reload_hand, hand_carry, kernel_identity_test).
- [x] Geometry premises probed (9 rounds, sanity lines passed); derived data listed.
- [x] P-ARM-80 free (highest used P-ARM-79).
- [x] No new dependency edge outside the allowed graph (`animation -> modelling` exists; probe 9's gate scripts clean).
- [x] Blast radius filled in; data-only edits to shared headers.
- [x] Simulation invariants: fixed-point state untouched; kernel hash rewritten as for every hold-row change; no serialized field.
- [x] Criteria and test contract cover every "In" line.
- [x] Open questions empty.

Not established: the integration ran on `3c2d146`. If `main` has moved under `hold_table.hpp`, `steady_pitch.hpp` or the carry and reload files since then, the coder regenerates the residuals and hash on the tree found.
