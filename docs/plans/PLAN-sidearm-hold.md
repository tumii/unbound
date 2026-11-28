# PLAN-sidearm-hold: a straighter side-arm wrist (light), a hand gap that lets the heavy support

Status: ready
Pair: high
Backlog source: docs/backlog/sidearm-improvements.md
Concept sources: guidance/unbound - armors - public summary.csv row `side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time`; guidance/unbound - weapons - public summary.csv row `general,"... side arms are mounted to the right arm, always ready"`. No `guidance/deviation-*.md` or `under-playtest-*.md` touches them.
Runway: docs/plans/PLAN-RUNWAY-sidearms.md (piece SA-4; decisions 8, 18, 20, 22, 23, 24)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The draft: "primary hand is straighter, further forward to make the wrist angle smaller (currently, they would brake the wrist of the person firing a weapon...)", and "same arm pose applies to all side-arms".
Today every suit holds a side arm with the arm folded to about half its reach: the forearm comes up from out and below, nearly across the barrel. At level aim the wrist is bent about 71 degrees ulnar and 74 degrees into extension.
This plan adds a wrist measure and a wrist bound as hard rules of the hold search and ships new side-arm rows for the light suit. The light then holds its side arm in a centred two-handed stance with the wrist within 30 degrees at level aim.
It also opens a 4 mm gap between the supporting left hand and the gripping right hand. Today the heavy's two hands touch, so it gets no support; with the gap the heavy's left hand supports the side arm too.
Medium and heavy right-arm rows follow in SA-4b (out of scope, below).

## Scope

- In:
  - `tools/arm_layout` hold search:
    - a right-wrist measure `wristAngles`;
    - a pitch-dependent wrist bound, hard for the side-arm class of the suits `holdWristRuled` names (the light);
    - a support-reach rule (left support margin at least 50 mm at |pitch| <= 30) for every suit's side-arm class;
    - in `searchHold`, the wrist as its own tier of the objective and a grip-right floor for side-arm keys;
    - the wrist and support columns in the report's `fail` lines.
  - `animation/steady_hold`: `k_support_hand_gap` (4 mm) between the right fingers and the supporting palm.
  - Data:
    - the light suit's `k_side_arm` curve in `k_hold_curves` (probe rows, below);
    - the side-arm rows of `k_steady_pitch_intervals`, re-searched for every suit (the heavy gains rows);
    - `k_hold_cover_residuals` regenerated;
    - the kernel hash.
  - Doc sentences that say the heavy has no side-arm support.
  - The existing tests the new rows and the gap break (listed under "Expected test changes").
- Out (non-goals and follow-ups):
  - The medium and heavy side-arm rows. They stay as they are and are not under the wrist rule. That is SA-4b; see "Out of scope / follow-ups".
  - The wrists of the small and medium hand-held classes. They are as bent as today's side arms (probe `sidearm-hold-1`: up to about 100 degrees), but the draft asks only for side arms.
  - ISSUE 26-11-28-07, the heavy's left elbow pop when switching into a steadied tube gun. It gets a plan of its own after this one (runway decision 20).
  - ISSUE 26-11-04-04 (a), the crossbow limb cap. The light's hold changes under it; the limb half span is not touched.
  - The ring link and draw animation (SA-6) and the reloads (SA-7).

## Current state

- **Hold rows.** `unbound/modelling/suit/hold_table.hpp` `k_hold_curves[suit][HoldClass::k_side_arm]`: seven keys at pitches -89, -60, -30, 0, 30, 60, 89. Each key has a grip point, a barrel and an elbow pole in the hold frame (origin the shoulder pivot on the capsule axis; axes right, horizontal forward, up).
  - The light's key 0 is grip (90, 380, 20), barrel (-4, 1000, 5), elbow hint (475, -100, -250).
  - `holdAt` interpolates grip, pole and barrel linearly between keys and normalises the barrel.
  - The `k_hold_curves` Doxygen promises the barrel within 2 degrees of the aim `(0, cos p, sin p)` at every whole degree -89..89 (`hold_table_test`).
  - The rows place the muzzle the simulation fires from (`kinematics/weapon_pose.hpp` `heldGunMuzzleAnchor`), so a row change changes the kernel hash.
- **Hold search** (`tools/arm_layout/hold_search.hpp/.cpp`; a tool library, nothing in the game links it):
  - `measureHold` measures one sample: aim error, view cover and gun share, the right wrist target's reach margin, the right arm's limits, and clips.
  - `holdHardFailure` lists the hard rules; `holdUnyieldingFailure` equals it for hand-held classes.
  - `searchHold` refines a curve key by key with coordinate descent under the lexicographic `Score` (hard, yields, depth, residual, distance, aim) within `k_hold_budget_s` (30 s).
  - `hold_search_test` `HoldMatrixTest` asserts that every sample of the shipped rows has no unyielding failure and that every residual is listed. A new hard rule is therefore enforced on the shipped rows by that test.
  - No wrist angle is measured anywhere. The right hand's `hand_forward` is the held gun's barrel and its `hand_up` the gun's right (`human_arm_pose.hpp`, "`k_grip`").
- **CLI.** `tools/arm_layout/search_main.cpp`:
  - `search --hold [--suit S] [--class side|...] [--report] [--rows FILE]` refines or reports. It prints `key`, `fail`, `yield`, `residual` and `summary ... hard N residuals M` lines, then the whole table and the `k_hold_cover_residuals` and `k_hold_yields` arrays as C++.
  - `search --suit S --steady` prints the `k_steady_pitch_intervals` entries of that suit.
- **Support hand.** `src/unbound/animation/steady_hold.hpp/.cpp` `supportHandTarget`: palm `gripPalmPoint(grip_box, weapon, suit, k_left) - grip_box.right * (2 t)`, where `t` is the index finger's half thickness. `supportMargin` is that target's reach margin.
  - `unbound/modelling/suit/steady_pitch.hpp` `k_steady_pitch_intervals` has side-arm rows for light and medium only. Its Doxygen: "the heavy suit lists no side arm, since the search finds no support pitch for it".
  - `human_arm_pose.hpp` line 335: "(every heavy side arm on the shipped tables)".
  - ISSUE 26-09-19-01 (h): the heavy's free arm with a side arm drawn.
- **Measured** (probe `sidearm-hold-1`, BASE `9fd3a5f`), today's right wrist in the settled side-arm hold:
  - deviation +46..+86 and flexion -61..-86 at pitches -60..60, every suit; at level the light is +70.8 / -73.7, at 0.54 of the arm's reach.
  - With the support forced on, the heavy's left hand overlaps the right hand by about 2 mm at every pitch (the light and medium are clear). Below -45 its left arm also enters the chest and abdomen.
- **Versions** (`docs/STATUS.md`): snapshot 83, replay 9; kernel hash in `src/unbound/physics/kernel_identity_test.cc` line 62, `k_kernel_identity_hash`.

## Design

### The wrist measure and bound (decisions 22 and 23)

- **The measure.** The right forearm direction `d = unit(wrist - elbow)` in the hand frame: `f = hand_forward` (barrel), `u = hand_up` (gun right), `n = cross(u, f)` (gun up, the thumb side).
  - Deviation `atan2(d·n, d·f)`: positive is ulnar, the forearm rising toward the wrist.
  - Flexion `atan2(d·u, d·f)`: positive is flexion toward the palm; negative is extension, the elbow out to the gun's right.
  - Measured on the look-posed arms (`arms_posed.right` in `measureHold`), the arms the limits are checked on.
- **The bound** applies to ulnar deviation and to |flexion|:
  - 30 degrees at view pitch >= 0, widening linearly to 45 degrees at -30 and staying 45 down to -60 (`holdWristMaxDeg`);
  - radial deviation at most 10 degrees;
  - no wrist rule beyond |pitch| 60.
  - The numbers are the developer's (runway decision 23). The looking-down widening exists because extended arms at -30 bring the gun onto the view axis, where the hands cover it (gun share) and the left hand falls short (probe `sidearm-hold-3`).
- **Which suits.** The rule applies to a side-arm sample of a suit `holdWristRuled` names: the light only, until SA-4b ships medium and heavy rows (decision 24). For other suits `HoldMeasure::wrist` stays empty and the rule never fires.

### The support rule

- At |pitch| <= 30, every suit's side-arm sample needs `supportMargin >= 50 mm`: `k_steady_release_band`, the margin from which the support's reach weight is 1.
- The margin is measured from the left shoulder of the zero and of the look-posed motion; the smaller counts.
- Today's rows meet it on every suit (probe `sidearm-hold-2`, `SUMMARY today`: support failures 0; minimum margins light 136, medium 99, heavy 104 mm).
- The left arm's own limits and clips stay `search --steady`'s concern.

### The search

- `searchHold`'s `Score` gains a wrist tier: the summed `holdWristExcessDeg` over the samples, compared after `yields` and before `depth`.
- `hard` and `depth` are evaluated on the measure with `wrist` reset. So the search never turns the barrel against the aim rule to lower the wrist; it did that when the wrist was an ordinary hard failure (probe `sidearm-hold-2`).
- A side-arm candidate key with `grip.right < k_hold_side_arm_grip_right_min` (0 mm) counts 1000 unyielding failures: the gun is never left of the body axis (decision 22).
- The search alone does not produce the light rows: the side-arm curve is a coherent stance across seven keys, which coordinate descent from today's rows does not find. The light rows below come from probes (method below) and are pasted. The new rules keep them enforced, and re-running `search --hold` on them keeps `hard 0` because the search moves a key only to remove a failure.

### The light rows

- **Stance.**
  - The gun sits centred under the crosshair (grip `right` 0..10 mm at -30..30) and about 0.85 of the arm's reach out (grip `forward` 465..542 mm).
  - Elbow bend direction +30 degrees (out and down) at every key -60..60.
  - At ±60 and beyond the gun swings back out to the right (grip `right` 379 mm at -60, 301 at +60). There the support is not required (support band ±30); the light's support intervals end at -40 or -70 below and at 80 above.
- **Method.**
  - Probe `sidearm-hold-5` (BASE `9fd3a5f`): a grid of hand-built keys per key pitch, each with a forearm of exact target deviation and flexion, the bend direction shared by the keys -60..60. Then a 120 s `searchHold` with the rules above.
  - Probe `sidearm-hold-7`: integration of those rows into a real tree.
  - Probes `sidearm-hold-8` to `-10`: the repair below.
- **Repair** (probes `sidearm-hold-8` to `-10`):
  - the barrels of keys -60..60 clamped to within 1.5 degrees of their key's aim;
  - key -60 shifted by (105, 0, 60) mm (right, forward, up), grip and pole together.
  - This makes the table's barrel promise and held_arm_model A4 / body_no_clip A7 hold airborne at -45. Round 7's rows broke them: the searched barrels sat 2.02 degrees off at -30 and 0 (the search used its aim-error slack to lower the wrist tier), and the extended arm entered the abdomen and pelvis airborne at -45.
  - Shifting key -60 alone reaches -45 by half the shift and leaves -30..89 untouched, where the support, gun-share and cover rules apply.
  - Probe `sidearm-hold-10` (BASE `3290b47`, on round 7's integrated tree): of 100 candidates, 27 keep barrel 0, hard 0, A4 0 and A7 0; this one has residuals 0 and the smallest shift.
- **The rows to paste:** replace the light suit's `k_side_arm` curve, the first `HoldCurve{{ ... }}` of the first `SuitHoldCurves` in `k_hold_curves`, with these keys in the file's three-line layout:

  ```
  {.grip = {.right = 90 * mm, .forward = 164 * mm, .up = -492 * mm}, .barrel = {-5, 23, -1000}, .elbow_hint = {.right = 475 * mm, .forward = -112 * mm, .up = -181 * mm}},
  {.grip = {.right = 379 * mm, .forward = 189 * mm, .up = -523 * mm}, .barrel = {-9, 504, -864}, .elbow_hint = {.right = 509 * mm, .forward = -145 * mm, .up = -356 * mm}},
  {.grip = {.right = 6 * mm, .forward = 465 * mm, .up = -285 * mm}, .barrel = {-6, 878, -478}, .elbow_hint = {.right = 204 * mm, .forward = 238 * mm, .up = -801 * mm}},
  {.grip = {.right = 4 * mm, .forward = 542 * mm, .up = -44 * mm}, .barrel = {0, 1000, 26}, .elbow_hint = {.right = -189 * mm, .forward = 281 * mm, .up = -438 * mm}},
  {.grip = {.right = 1 * mm, .forward = 505 * mm, .up = 195 * mm}, .barrel = {0, 864, 504}, .elbow_hint = {.right = 161 * mm, .forward = 498 * mm, .up = -113 * mm}},
  {.grip = {.right = 301 * mm, .forward = 433 * mm, .up = 230 * mm}, .barrel = {-12, 489, 872}, .elbow_hint = {.right = 431 * mm, .forward = 429 * mm, .up = -146 * mm}},
  {.grip = {.right = 160 * mm, .forward = 1 * mm, .up = 342 * mm}, .barrel = {-5, 17, 1000}, .elbow_hint = {.right = 475 * mm, .forward = 30 * mm, .up = -279 * mm}},
  ```

- **Measured on these rows** (probe `sidearm-hold-10` stage 2, every test of the tree run):
  - the hold report reads `hard 0` on every suit and class;
  - the light side-arm residuals 0;
  - `k_hold_yields` unchanged;
  - the light's wrist at level about 21 degrees ulnar and 5 flexion, against today's 71 / -74 (probe `sidearm-hold-5` before the clamp; the clamp moved key 0's barrel by 0.5 degrees).
- **Hand-moved keys.** The `k_hold_curves` `\detail` "Keys moved by hand after the search" gains a sentence:
  > the light's `k_side_arm` keys -60..60 have their barrels within 1.5 degrees of their key's aim (the search used its 2-degree aim-error slack to lower the wrist tier, which broke the barrel promise between keys), and its key -60 is moved (105, 0, 60) mm with its pole so that the right arm stays clear of the abdomen airborne at -45 (A4, A7);
  
  plus a sentence of the promise: "every light `k_side_arm` key has `grip.right >= 0`".

### The hand gap

- `k_support_hand_gap` = 4 mm (engineering).
- The supporting palm moves to `gripPalmPoint(grip_box, weapon, suit, k_left) - grip_box.right * (2 t + k_support_hand_gap)`.
- Probes `sidearm-hold-7` and `-10` re-ran `search --steady` with the gap on the final rows. Side-arm support intervals, today -> after:
  - light: pistol and wrist crossbow -80..80 -> -40..80; revolver, shotgun, ball launcher and wrist crossbow ex -80..80 -> -70..80; thumper -80..85 -> -70..85;
  - medium: unchanged (pistol and wrist crossbow -40..50, the other five -89..50);
  - heavy: none -> -40..35 for all seven side arms. That closes ISSUE 26-09-19-01 (h): the heavy's free arm no longer points forward with an open hand at level aim.
- Presentation only: the support target is not read by the simulation, so no hash change.

### Modules, files, dependencies

- `tools/arm_layout`:
  - `hold_search.hpp/.cpp` gain an include of `src/unbound/animation/human_arm_types.hpp`, already a dependency through `//src/unbound/animation:human_arm`.
  - `search_main.cpp`.
- `src/unbound/animation`: `steady_hold.hpp/.cpp`, and `human_arm_pose.hpp` (one doc sentence).
- `unbound/modelling/suit`: `hold_table.hpp` (the light side-arm curve, residuals, Doxygen), `steady_pitch.hpp` (side-arm rows, Doxygen).
- `src/unbound/physics/kernel_identity_test.cc`: the hash constant.
- No new dependency edge, no new target.

### Public API sketch

`tools/arm_layout/hold_search.hpp`, after `k_hold_budget_s`:

```cpp
/// \brief The side-arm wrist bound at view pitch 0 and above (degrees): ulnar deviation and
///   |flexion| at most this (`holdWristMaxDeg`). Developer decision.
inline constexpr double k_hold_wrist_level_max_deg = 30.0;

/// \brief The side-arm wrist bound at view pitch -30 and below (degrees). Developer decision.
inline constexpr double k_hold_wrist_down_max_deg = 45.0;

/// \brief The largest radial deviation of a side-arm wrist (degrees), at every pitch the wrist
///   rule applies at. Engineering.
inline constexpr double k_hold_wrist_radial_max_deg = 10.0;

/// \brief The wrist rule applies at view pitches with |pitch| at most this (degrees).
inline constexpr double k_hold_wrist_band_deg = 60.0;

/// \brief The support rule applies at view pitches with |pitch| at most this (degrees).
inline constexpr double k_hold_support_band_deg = 30.0;

/// \brief The least left support margin there (mm): `k_steady_release_band`, from which the
///   support's reach weight is 1 (`hold_search.cpp` static_asserts the two equal).
inline constexpr double k_hold_support_margin_min_mm = 50.0;

/// \brief The least `grip.right` of a side-arm key the search accepts: the gun never left of the
///   body axis. Developer decision.
inline constexpr MilliMeterI32 k_hold_side_arm_grip_right_min = 0 * mm;

/// \brief The side-arm wrist bound at view pitch `pitch_deg` (degrees), for ulnar deviation and
///   |flexion|: `k_hold_wrist_level_max_deg` at `pitch_deg >= 0`, `k_hold_wrist_down_max_deg` at
///   `pitch_deg <= -30`, and `level + (down - level) * (-pitch_deg / 30)` in between (continuous,
///   non-increasing in `pitch_deg` on [-30, 0]). Pure.
[[nodiscard]] constexpr double holdWristMaxDeg(double pitch_deg);

/// \brief Whether the side-arm rows of `suit` are held to the wrist rule: true for `k_light`, false
///   for `k_medium` and `k_heavy` (their rows are not re-searched yet). Pure.
[[nodiscard]] constexpr bool holdWristRuled(suit::SuitType suit);

/// \brief A right wrist's bend, in degrees: the forearm direction `d = unit(wrist - elbow)` in
///   the hand frame `f = hand_forward` (the held gun's barrel), `u = hand_up` (the gun's right),
///   `n = cross(u, f)` (the gun's up, the thumb side). `deviation_deg = atan2(d·n, d·f)`: positive
///   is ulnar (the forearm rising toward the wrist), negative radial. `flexion_deg = atan2(d·u,
///   d·f)`: positive is flexion (toward the palm), negative extension (the elbow out to the gun's
///   right). Both 0 when the forearm runs along the barrel.
struct WristAngles {
    double deviation_deg = 0.0;
    double flexion_deg = 0.0;
};

/// \brief The wrist angles of the right arm `arm` (`WristAngles`). Pure.
/// \pre `arm.wrist != arm.elbow`; `arm.hand_forward` and `arm.hand_up` unit and orthogonal.
[[nodiscard]] WristAngles wristAngles(HumanArmPose const& arm);
```

`struct HoldMeasure` gains two members and their Doxygen sentences:

```cpp
    /// For a `k_side_arm` sample of a `holdWristRuled` suit: `wristAngles` of the look-posed right
    /// arm (the arms `limits_ok` is measured on); empty otherwise.
    std::optional<WristAngles> wrist;
    /// For a `k_side_arm` sample: the smaller `supportMargin(suit, grip box, weapon, left
    /// shoulder)` (mm) over the zero and the look-posed motion, the grip box the held box with
    /// `weaponGripHalfExtents`; empty otherwise.
    std::optional<double> support_margin_mm;
```

New free functions:

```cpp
/// \brief How far the wrist of `m` leaves its bound (degrees; 0 inside): 0 unless
///   `cls == HoldClass::k_side_arm`, `|pitch_deg| <= k_hold_wrist_band_deg` and `m.wrist` is
///   engaged; otherwise `max(0, |flexion| - B) + max(0, deviation - B) + max(0,
///   -k_hold_wrist_radial_max_deg - deviation)` with `B = holdWristMaxDeg(pitch_deg)`. Pure.
[[nodiscard]] double holdWristExcessDeg(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief How far the support margin of `m` falls short (mm; 0 when met): 0 unless
///   `cls == HoldClass::k_side_arm`, `|pitch_deg| <= k_hold_support_band_deg` and
///   `m.support_margin_mm` is engaged; otherwise `max(0, k_hold_support_margin_min_mm -
///   *m.support_margin_mm)`. Pure.
[[nodiscard]] double holdSupportDeficitMm(HoldClass cls, double pitch_deg, HoldMeasure const& m);
```

Changed contracts (Doxygen updated with these sentences):
- `holdHardFailure(cls, pitch_deg, m)`: its rule list gains "`holdWristExcessDeg(cls, pitch_deg, m) > 0`, or `holdSupportDeficitMm(cls, pitch_deg, m) > 0`". `holdUnyieldingFailure` for a hand-held class stays equal to it.
- `holdFailureDepth`: gains "plus `holdSupportDeficitMm` (mm)". The wrist excess is not part of the depth; the search ranks it in its own tier.
- `measureHold`: the `\brief` names the two new members as above.
- `searchHold` `\detail`:
  - the objective becomes "(the unyielding failures, then the yield entries, then the summed `holdWristExcessDeg`, then the summed `holdFailureDepth` of the hard-failing samples, then the cover residual, then the L1 distance, then the summed aim error)";
  - the unyielding failures and the depth are evaluated on each measure with `wrist` reset (the wrist counts only in its tier);
  - a `k_side_arm` candidate key with `grip.right < k_hold_side_arm_grip_right_min` counts 1000 unyielding failures.

`src/unbound/animation/steady_hold.hpp`:

```cpp
/// \brief The gap between the right hand's fingers and the supporting left palm (mm): with the
///   fingers' thickness alone the heavy's two hands overlap. Engineering.
inline constexpr MilliMeterF64 k_support_hand_gap = 4.0 * mm;
```

`supportHandTarget`'s Doxygen changes in two places:
- palm `gripPalmPoint(grip_box, weapon, suit, k_left) - grip_box.right * (2 t + k_support_hand_gap)`;
- the relation: "at `2 (k_weapon_trigger_half_extents.right + palm_half.up) + 2 t + k_support_hand_gap` from the right palm along `-grip_box.right`".

The report's `fail` line in `search_main.cpp` gains ` wrist <dev>/<flex>` (one decimal each, or `-` when `wrist` is empty) and ` support <margin>` (one decimal, or `-`) after `up %.5f`.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l`, at HEAD `9fd3a5f`:

| Target | Header(s) | Dependents | Step |
|---|---|---|---|
| `//tools/arm_layout:hold_search` | `hold_search.hpp` | 5 | 1 |
| `//src/unbound/animation:human_arm` | `steady_hold.hpp`, `human_arm_pose.hpp` (doc) | 183 | 2 |
| `//unbound/modelling:suit` | `steady_pitch.hpp` (data, doc) | 609 | 2, 3 |
| `//unbound/modelling:hold_table` | `hold_table.hpp` (data, doc) | 528 | 2, 3 |

- The wide headers change only by data and Doxygen.
- Size: 8 production files plus the expected test changes, in three modules (`tools/arm_layout`, `src/unbound/animation`, `unbound/modelling/suit`) plus the hash constant in a physics test. That is at the limit; it stays one plan because the rule, the rows it enforces and the data the rows invalidate must land together.
- About 60 to 100 coder turns.

### Derived data

| Data | In scope | How |
|---|---|---|
| `k_hold_curves` light side-arm curve | yes | pasted, step 3 |
| `k_steady_pitch_intervals` side-arm rows | yes | `search --steady` per suit, steps 2 and 3 |
| `k_hold_cover_residuals` | yes | `search --hold --report`, steps 2 and 3 |
| `k_hold_yields` | checked, unchanged | the report's array equals `hold_yields.hpp` (probe `sidearm-hold-7`) |
| Kernel hash | yes | step 3, value from the test's failure message |
| Snapshot, replay version | no | presentation and hold data only |
| STATUS versions block | orchestrator | after merge |
| The heavy's six stale non-side-arm steady rows (ISSUE 26-11-28-02) | no | left as they are; `search --steady` prints different values for them, which are not pasted |

Relation tests the new values touch, with their current state:
- `hold_table_test` barrel promise (2 degrees);
- held_arm_model A4 and body_no_clip A7 (airborne -45);
- `HoldMatrixTest` (every hard rule);
- `support_search_test` (the side-arm rows equal the search);
- `look_pitch_view_test`'s crossbow limb rule (ISSUE 26-11-04-04 (a)).
All pass on the final rows (probe `sidearm-hold-10` stage 2: 851 tests, 848 pass), except those listed under "Expected test changes".

Residuals after the change (probe `sidearm-hold-10`): 420 -> 421 entries; side-arm residuals light 2 -> 0, medium 8 -> 11, heavy 18 -> 18; every other suit and class unchanged.

### Expected test changes

These existing tests encode today's behaviour and change with this plan. The coder updates them in the step named; everything else stays green (probe `sidearm-hold-10`).
- `src/unbound/animation/support_hold_test.cc` (step 2):
  - `SupportHandTargetTest.ThePalmLiesBesideTheRightPalmOnTheGunsLeftBeyondTheRightFingers`: the expected palm distance gains `k_support_hand_gap`.
  - `SettledSupportTest.AHeavyPistolKeepsTheLeftArmReady`: the heavy pistol now supports at level. The test keeps its intent at view pitch 60, outside the heavy's interval, where the left arm is the ready pose.
  - `SupportPutAwayTest.FromAHeavyPistolTheFirstTickShowsTheReadyPose`: the same move to view pitch 60.
- `src/unbound/animation/held_arm_model_test.cc` (step 2): `SteadyPitchTableTest.TheHeavySuitListsNoSideArm` is deleted. `SteadyPitchTableTest.EveryCarriedGunOfEverySuitIsListed` drops its `suit != k_heavy` exclusion for side arms, since every heavy side arm is listed now.
- `src/unbound/physics/kernel_identity_test.cc` (step 3): `k_kernel_identity_hash` becomes `0xef993b0f32a3d353`, measured on probe `sidearm-hold-10`'s final tree (BASE `3290b47`). If main has moved, take the value the test prints.
- `tools/arm_layout/support_search_test.cc`, `hold_search_test.cc` `HoldMatrixTest`, `unbound/modelling/hold_table_test.cc`: no change. They pass on the regenerated data and now enforce the wrist and support rules and the barrel promise on it.

## Acceptance criteria

1. `bazel run //tools/arm_layout:search -- --hold --report` prints `hard 0` in every `summary` line (every suit and class), and its `k_hold_cover_residuals` equals the array in `hold_table.hpp`. `hold_search_test`'s `HoldMatrixTest` passes.
2. For every light side arm at every check pitch with |pitch| <= 60, `holdWristExcessDeg` is 0. For every suit's side arms at |pitch| <= 30, `holdSupportDeficitMm` is 0. Both follow from criterion 1, because `holdHardFailure` includes them.
3. `holdWristRuled` is true for the light and false for medium and heavy.
4. Every light `k_side_arm` key in `k_hold_curves` has `grip.right >= 0`. `git diff` of `hold_table.hpp` changes, among the curves, only the light suit's `k_side_arm` curve.
5. `k_steady_pitch_intervals` lists every heavy side arm with a non-empty interval. `support_search_test` passes for all three suits.
6. `supportHandTarget`'s palm lies `2 (k_weapon_trigger_half_extents.right + palm_half.up) + 2 t + k_support_hand_gap` from the right palm along `-grip_box.right`, for every suit and side arm (`support_hold_test`).
7. `hold_table_test`, `held_arm_model_test` and `body_no_clip_test` pass.
8. `kernel_identity_test` passes with the new hash. The snapshot and replay versions are unchanged.
9. The Doxygen of `steady_pitch.hpp` (`k_steady_pitch_intervals`) and `human_arm_pose.hpp` (the side-arm hold paragraph) no longer says the heavy lists no side arm. `grep -rn 'every heavy side arm\|lists no side arm' src unbound tools` finds nothing.
10. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

From the API sketch alone:
- **`wristAngles(arm)`:** take the hand frame `f`, `u` and `n = cross(u, f)`, and an elbow placed at `wrist - L d`.
  - `d = f` gives (0, 0) within 1e-9.
  - `d = f cos a + n sin a` gives deviation `a`, flexion 0. Take `a` at ±10 and ±40 degrees: positive is ulnar.
  - `d = f cos a + u sin a` gives flexion `a`, deviation 0: positive is flexion, `-u` is extension.
  - The result does not depend on `L` or on the wrist's position.
  - `\pre` violation (`wrist == elbow`): undefined; not tested.
- **`holdWristMaxDeg`:**
  - `holdWristMaxDeg(0)` and `holdWristMaxDeg(30)` equal `k_hold_wrist_level_max_deg`;
  - `holdWristMaxDeg(-30)` and `holdWristMaxDeg(-60)` equal `k_hold_wrist_down_max_deg`;
  - `holdWristMaxDeg(-15)` is their mean;
  - non-increasing in the pitch on [-30, 0], continuous at -30 and 0 (compare at ±1e-9).
- **`holdWristRuled`:** light true, medium false, heavy false.
- **`holdWristExcessDeg`:** with `B = holdWristMaxDeg(p)`:
  - 0 for any class other than `k_side_arm`, for an empty `wrist`, and at |p| = 60 + 1e-6 (outside the band) whatever the angles;
  - inside the band, 0 at deviation `B` and at flexion `±B`, and 1 at `B + 1` and `±(B + 1)`;
  - deviation `-k_hold_wrist_radial_max_deg` gives 0, one degree less gives 1;
  - the terms add: deviation `B + 1` with flexion `B + 2` gives 3.
- **`holdSupportDeficitMm`:**
  - 0 for another class, an empty margin, or |p| = 30 + 1e-6;
  - inside the band, margin `k_hold_support_margin_min_mm` gives 0, `+1` gives 0, `-1` gives 1.
- **`holdHardFailure`:** a `HoldMeasure` that keeps every other rule fails exactly when `holdWristExcessDeg > 0` or `holdSupportDeficitMm > 0`.
- **`holdFailureDepth`:**
  - grows by exactly `holdSupportDeficitMm`;
  - does not change with the wrist angles;
  - `holdUnyieldingFailure` still equals `holdHardFailure` for hand-held classes.
- **`measureHold`:**
  - light, side arm, any pitch: `wrist` and `support_margin_mm` are engaged;
  - medium or heavy side arm: `wrist` is empty, `support_margin_mm` engaged;
  - `k_small`, `k_medium`, `k_large`, `k_arm`: both are empty.
- **`searchHold`** (`hold_search_smoke_test` style, short budget, the light's side-arm class from the shipped rows):
  - every key of the result has `grip.right >= k_hold_side_arm_grip_right_min`;
  - the result has no unyielding failure.
- **`supportHandTarget`:** the palm relation of acceptance criterion 6, for every suit and side arm.
- **Smoke:** through `humanArmPoses` (the entry point the renderers use), a settled light pistol at view pitch 0:
  - the right arm's `wristAngles` stays within `holdWristMaxDeg(0)` for ulnar deviation and |flexion|, and the radial bound;
  - the left arm's hold is `HandHold::k_support`;
  - a settled heavy pistol at view pitch 0 also has the left hold `k_support`.
- **Not tested:** the literal rows, intervals, residual values or the gap's 4 mm (use the constants); the bound's literal degrees outside the relations above; the search's run time.

## Playtest steps

P-ARM-73. Run `./play`, light suit with the pistol drawn, then the same with the revolver and the shotgun. View first person and third person (F5) from the side and the front, at view pitch 0, then sweep the look slowly from 60 degrees down to 60 up. Then the heavy with the pistol at level.
- **Correct:**
  - the light holds the gun in both hands at the bottom centre of the first-person view;
  - from the side, both arms reach forward almost straight, the right forearm runs roughly along the barrel and the back of the hand does not fold back;
  - looking up past about 50 degrees the gun swings out to the right and the left hand lets go smoothly; looking down past about 40 degrees the left hand lets go;
  - on the heavy at level, the left hand closes round the right hand; it lets go below -40 and above 35.
- **Wrong:**
  - the gun left of the crosshair;
  - the right wrist visibly kinked at level aim;
  - a hand popping between poses during the look sweep;
  - the heavy's two hands interpenetrating.
- **Over-corrected:** the arms locked fully straight, or the gun so far out that it is a speck.
- **Known, not this step:**
  - the medium and heavy right arms keep today's folded hold (SA-4b);
  - the heavy's left elbow pops when switching into a steadied tube gun (ISSUE 26-11-28-07).

## Sequencing

Each step builds and leaves a green tree.

1. **Search rules** (`tools/arm_layout` only, 5 dependents).
   - `hold_search.hpp/.cpp`: the constants, `holdWristMaxDeg`, `WristAngles`, `wristAngles`, the two `HoldMeasure` members, `holdWristExcessDeg`, `holdSupportDeficitMm`, the changed `holdHardFailure`, `holdFailureDepth` and `measureHold`, and the search's wrist tier and grip-right rule.
   - `holdWristRuled` returns false for every suit in this step, so today's light rows pass. Its Doxygen says so until step 3 switches the light on and writes the final sentence of the API sketch.
   - `search_main.cpp`: the `fail` line columns.
   - Today's rows keep the support rule on every suit (minimum margins 136, 99, 104 mm) and the grip-right rule, so `HoldMatrixTest` stays green.
2. **Hand gap and support rows** (`src/unbound/animation`, data).
   - `k_support_hand_gap`, `supportHandTarget` and its Doxygen.
   - Run `bazel run //tools/arm_layout:search -- --suit S --steady` for light, medium and heavy, and replace only the side-arm entries of each suit in `k_steady_pitch_intervals` with what it prints (`k_pistol`, `k_revolver`, `k_shotgun`, `k_thumper`, `k_ball_launcher`, `k_wrist_crossbow`, `k_wrist_crossbow_ex`). Add, remove and resize as needed.
   - Leave every non-side-arm entry, even where the heavy's search prints other values (ISSUE 26-11-28-02, out of scope).
   - Update the Doxygen sentences of `steady_pitch.hpp` and `human_arm_pose.hpp` (criterion 9).
   - Run `bazel run //tools/arm_layout:search -- --hold --report` and replace `k_hold_cover_residuals` with the array it prints.
   - Update the support and steady-table tests listed under "Expected test changes".
   - The kernel hash does not change in this step.
3. **The light rows.**
   - Paste the seven keys above.
   - `holdWristRuled` returns true for `k_light`.
   - The `k_hold_curves` Doxygen sentences (hand-moved keys, `grip.right >= 0`).
   - Re-run the light's `search --steady`. It should print the light values listed above; paste them if they differ.
   - Re-run `search --hold --report`; it must print `hard 0` everywhere. Paste its residuals.
   - Update `k_kernel_identity_hash`.
4. `tools/run_tests.sh` and the merge gates.

Expected run times (probe `sidearm-hold-7`):
- `search --steady`: about 10 s per suit after the build;
- `search --hold --report` for every suit and class: about 30 s;
- `bazel test //...`: about 11 to 17 minutes.
Nothing here runs `search --hold` without `--report`. The rows are pasted, not searched.

- Not beside another plan that edits `hold_table.hpp`, `steady_pitch.hpp` or `steady_hold`. Not beside SA-6 or SA-7. Not beside the planned elbow-pop plan (ISSUE 26-11-28-07), which comes after this one.

## Out of scope / follow-ups

- **SA-4b `PLAN-sidearm-hold-medium-heavy.md`:** new medium and heavy side-arm rows under the wrist rule (`holdWristRuled` extended), not written yet.
  - Probe `sidearm-hold-6`: with a bend varying by at most 30 degrees between keys, the medium reaches `hard 8` (all gun share at +15..+30 and -30..-60), the heavy `hard 80`.
  - A centred pistol about 600 mm out shows under the 0.8 % gun-share floor, and the heavy's left hand cannot reach the support at -30 and -45.
  - Start from `generated/probe/sidearm-hold-6/output.txt` (`CURVE G medium`).
- The wrists of the small and medium hand-held classes (up to about 100 degrees today, probe `sidearm-hold-1`).
- ISSUE 26-11-28-07: its own plan after this one.
- The search measures only the look-posed body. Airborne leans (A4/A7) are fixed by hand after it, as for the earlier hand-moved keys. Adding a few driven states to the search would remove that manual step (a follow-up for the developer).

## Open questions

None.
