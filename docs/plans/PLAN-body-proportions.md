# PLAN-body-proportions: graded V-taper and a telescoping torso

Status: ready
High pair: no
Backlog source: docs/backlog/remodelling-prompt.md (Step 1: "based on the real human proportions of athletic male persons"; light "lean decathlon-athlete", medium "muscular sprinter", heavy "extrem robust linebacker"); re-plan segment 1 of 4 of the developer's order of 2026-10-06 (run log `docs/reports/2026-10-05-player-model-redesign.md` D28 (1), O2, O12 (b)).
Concept sources: csvs/unbound - armors - public summary.csv rows "silhouette of light/medium/heavy armor is distinct, notable difference in size. different parties feature unique patterns (see fluff) but share the armor-specific silhouettes"; csvs/unbound - loadout.csv rows "light,fastest armor (best weight/thrust relation)", "heavy,most durable and most firepower, yet far slower armor".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The three mannequins (body mode) and the muscled undersuit (mesh mode) currently read as wrong body types. The pelvis looks like trunks or briefs, the medium barely tapers, the heavy is pear-shaped, and the abdomen looks like a rubber ring. This pass reshapes the torso and the shoulder and hip widths so each class reads as its type at a glance: lean light, strongly V-shaped medium, robust heavy with a thick waist. That is the CSV's "distinct silhouette" per armour class. Segments 2-4 (look-pitch and first-person view, pod layout and pack mounts, arm base and arm length) are planned against the body this plan lands. So the body must be decided first, and nothing downstream is re-solved here.

## Scope

- In:
  - S1. New width rows in `k_suit_geometry_inputs` (`unbound/modelling/suit/suit_geometry.hpp`) for the three suits: shoulders, chest, abdomen, pelvis, hips, thighs, upper arms, joint balls and yoke base (table in Design §Rows). Heights, depths, head, helmet, neck, forearms, shins, feet, hands and backpack stay unchanged.
  - S2. A telescoping torso in `buildCoreBody` (`unbound/modelling/suit/body.hpp`). The abdomen block extends up into the chest by `abdomen.rounding`, and the pelvis block extends up into the abdomen by `pelvis.rounding`. This removes the groove at both seams in both layers and in mesh mode.
  - S3. A silhouette measure `bodySilhouette` (`body_proportions.hpp`) and the per-class targets `silhouetteTarget` (`suit_geometry.hpp`), both public, both static_asserted on the table.
  - S4. New static_asserted proportion clauses: the torso narrows downward, the pelvis tapers to a V between the thighs, and each telescoped extension stays inside its neighbour. The documentation (`k_suit_geometries` "Proportions" paragraph and sources, `buildCoreBody`, `torsoBox`, `BodyProportions`) follows.
  - S5. Keep the suite green: delete the three searched-row reproduction tests; demote the named measured families to ISSUES; leave the thruster, arm, ready, firing and carrier rows untouched as data.
- Out (non-goals and follow-ups):
  - The undersuit tone (`k_undersuit_tone_scale`), the mesh cell (D22) and the muscle relief percent stay as they are (developer, 2026-10-06: "shape only"). They stay in ISSUES "Anatomy-mesh leftovers" (a) and "Suit-mesh-pipeline leftovers" (a).
  - Helmet, eyes, jaw and neck are untouched. Whenever the helmet is next touched, the eyes go back to the old V forms and the heavy gets one extra eye out of line, forming a flat triangle with the lower two (developer, O2; for a later plan, not this one).
  - The heavy's "neck as wide as the head" and "boxing-glove hands" (O2) are out of scope.
  - Thruster rows, utility-arm layout, arm-ready rows, firing positions, carrier segment lengths, pack size: unchanged as data, re-planned in segments 3-4. Do not re-run `//tools/thruster_layout:search` or `//tools/arm_layout:search`.
  - Armour meshes (mesh mode with `--mesh-armor on`) are not refitted; that is PLAN-armor-refit (held).
  - No change to heights, `eye_up`, `shoulder_up`, chest/abdomen/pelvis depths or the backpack. This keeps the simulation identical (Design §Sim).
  - The elbow ring stays at widest capsule end + 6 mm (developer, O2); the rule is unchanged.

## Current state

- `unbound/modelling/suit/body_proportions.hpp`: `BodyProportions` (integer mm), `TorsoBlock {top_half_right, bottom_half_right, half_forward, rounding}`, `bodyLandmarks`. `waist_back = -(max(abdomen.half_forward, pelvis.half_forward) + inflation / 2)`.
- `unbound/modelling/suit/body.hpp`: `buildCoreBody` builds 30 parts. The torso blocks are `detail::torsoBox` over `chest_joint_up..shoulder_up` (chest), `abdomen_joint_up..chest_joint_up` (abdomen) and `crotch_up..abdomen_joint_up` (pelvis), stacked edge to edge ("meet or overlap by 1 mm"). `buildBody` = core grown by `drawnInflation` (helmet and feet: full `inflation`; backpack: 0; every other part: `inflation / 2`). `partsAdjacent`: chest-abdomen and abdomen-pelvis are adjacent, thigh-abdomen is not.
- `unbound/modelling/suit/body_solid.hpp`: `bodyPartOutsideMm(part, right, forward, up)`. A box's `rounding` rounds its edges inside its half extents.
- `unbound/modelling/suit/suit_geometry.hpp`:
  - `k_suit_geometry_inputs` (rows at ~l.738/832/930) and `k_suit_geometries`; the documented invariants are at ~l.1039-1236.
  - `detail::proportionsHold` (~l.1557) and `proportionsGrowWithSuit` (~l.1616).
  - `thrusterPlacementRelationsHold` (R1-R7, ~l.640-729). R4 ties the shoulder orb's outer edge to `shoulder_half_width + shoulder_joint_radius + inflation` within `r`; R6 ties the ankle orbs to `hip_half_width`.
  - `derivedHandover`, `derivedSwing` and `derivedHandBack` read `hip_half_width`, `hip_joint_radius`, `shoulder_half_width` and `upper_arm_radius.start`. These are presentation only (animation keys), not read by `stepWorld`.
- `unbound/modelling/suit/anatomy.hpp` / `muscle.hpp`: muscles are seated in percent of the host's half extents, and the undersuit is contained in the drawn part (relational). `anatomyHost` clamps the pelvis bottom to `hip_half_width`; this becomes a no-op with the new rows, and the code stays.
- Joint-limit tables are baked at build time from the core body (`animation/joint_limit_gen`, genrules `joint_limits_{light,medium,heavy}_gen`). `JointLimitsRestTest.TheRestPoseOfEverySuitIsAllOk` (`animation/joint_limits_scenarios_test.cc:166`) needs the rest pose all_ok.
- Rest clip-freedom: `BodySelfOverlapsTest.TheRestPoseOfEverySuitIsClipFreeInTheCoreLayer` (`animation/body_overlap_test.cc:94`); `BodyNoClipTest.TheCoreMannequinNeverClipsItselfOverTheDrivenSetWithTheArmsAtRest` (`animation/body_no_clip_test.cc:206`).
- Searched-row reproduction tests: `tools/arm_layout/layout_search_test.cc` `LightSearchTest.ReproducesTheLightRow` (l.229), `SearchReproducibilityTest.ReproducesTheMediumAndHeavyRows` (l.232), `LightReadySearchTest.ReproducesTheLightRowsReadyPath` (l.336).
- Sim: `physics/weapon_pose.hpp` `firingPoint` reads `shoulder_up`, the steep standoffs (`L.chest_front`, `L.head_front`) and the throw offset (`derivedArmRoot` ← `L.backpack_rear`, `L.backpack_top` ← `waist_back`, backpack rows). Kernel identity hash `0x999096ef7d230c40` (`physics/kernel_identity_test.cc:48`).
- STATUS "Mannequin skeleton", "Joint limits", "Anatomy mesh". ISSUES touched: "Anatomy-mesh leftovers" (a) (trunks, V-taper, pear, waist ring), "Mannequin-skeleton leftovers" (a) (large hip patches seen from the side), O2, O12 (b).
- Today's widths (core mm, light/medium/heavy): `chest.top_half_right` 165/190/235 against the leg's outer edge at the hip (`hip_half_width + hip_joint_radius`) 174/206/248. So the chest is narrower than the hips on every suit. Drawn shoulder-to-hip ratio is 130/125/125 %. Pelvis top 140/160/200 is wider than the abdomen 125/145/170 (a shelf). Pelvis bottom 115/130/165 is wider than `hip_half_width` 90/105/130 (a hem across the thighs).

## Design

### Torso construction (S2, `body.hpp`)

`buildCoreBody` changes only the vertical spans of two torso blocks:

| block | span (bottom .. top) | before |
|---|---|---|
| chest | `chest_joint_up .. shoulder_up` | unchanged |
| abdomen | `abdomen_joint_up .. chest_joint_up + abdomen.rounding` | `abdomen_joint_up .. chest_joint_up` |
| pelvis | `crotch_up .. abdomen_joint_up + pelvis.rounding` | `crotch_up .. abdomen_joint_up` |

`detail::torsoBox(kind, block, bottom_up, top_up)` is unchanged. Only the call sites pass the new tops, so each block's taper spreads over its new span: `top_half_right` sits at the new top face. With the rows' relations (S4), the lower block is never wider or deeper than the upper block at the seam. Its straight wall therefore fills the upper block's rounded lower edge, and its own rounded top edge lies inside the upper block. Each block stays a rigid part on its own bone, so under torso pitch the overlap slides like a telescope instead of opening a gap. The pelvis extension never reaches the chest (`pelvis.rounding < chest_joint_up - abdomen_joint_up`). The abdomen extension never reaches the yoke or the shoulder line (`abdomen.rounding < shoulder_up - chest_joint_up`).

`buildBody`, `drawnInflation`, `envelopePart`, `partsAdjacent` and the part order are unchanged. The drawn layer inherits the telescoping, because inflating both blocks by the same `inflation / 2` keeps every relation. Mesh mode inherits it through `anatomyHost` (core parts).

### Silhouette measure (S3)

New in `body_proportions.hpp` (data leaf; pure integer arithmetic), the drawn half widths a viewer sees from the front:

- `shoulder = shoulder_half_width + max(shoulder_joint_radius, upper_arm_radius.start) + inflation / 2`
- `chest = chest.top_half_right + inflation / 2`
- `waist = abdomen.bottom_half_right + inflation / 2`
- `hip = hip_half_width + max(hip_joint_radius, thigh_radius.start) + inflation / 2`

`inflation / 2` is `drawnInflation` of every one of these parts.

New in `suit_geometry.hpp` (it knows `SuitType`), the per-class targets (developer 2026-10-06, "graded by class"):

| suit | `v_taper_min_percent` (100·shoulder/hip ≥) | `chest_over_hip_min_percent` (100·chest/hip ≥) | `waist_share_max_percent` (100·waist/chest ≤) |
|---|---|---|---|
| light | 133 | 105 | 70 |
| medium | 150 | 105 | 70 |
| heavy | 140 | 105 | 80 |

Across suits (static_asserted): the V-taper percent orders light < heavy < medium, and the heavy's waist share is the largest of the three (robust, thick waist). Each comparison is evaluated as a cross product (`100 * shoulder >= v * hip`), never with a truncated quotient.

### Rows (S1)

Every value is core mm. Each one is a first pass that meets S3/S4 (computed by the planner, approved by the developer 2026-10-06). The art critic judges the look. Fields not listed keep their current values.

| field | light (was) | medium (was) | heavy (was) |
|---|---|---|---|
| `shoulder_half_width` | 175 (175) | 235 (200) | 260 (240) |
| `upper_arm_radius` | {48, 40} | {60, 46} ({57, 46}) | {76, 58} ({72, 58}) |
| `shoulder_joint_radius` (= `upper_arm_radius.start + 6`) | 54 (54) | 66 (63) | 82 (78) |
| `elbow_joint_radius` (rule unchanged) | 46 | 52 | 64 |
| `yoke_bottom_half_right` (= `chest.top_half_right`) | 175 (165) | 215 (190) | 260 (230) |
| `chest` {top, bottom, fwd, rnd} | {175, 130, 110, 40} ({165, 125, ..}) | {215, 165, 125, 45} ({190, 145, ..}) | {260, 200, 160, 55} ({235, 180, ..}) |
| `abdomen` | {130, 115, 100, 40} ({125, 125, ..}) | {165, 140, 112, 45} ({145, 145, ..}) | {200, 190, 145, 50} ({170, 170, ..}) |
| `pelvis` | {115, 48, 100, 40} ({140, 115, 100, 45}) | {140, 55, 112, 45} ({160, 130, 112, 50}) | {190, 68, 145, 55} ({200, 165, 145, 60}) |
| `hip_half_width` | 85 (90) | 98 (105) | 120 (130) |
| `thigh_radius` | {74, 55} ({78, 55}) | {86, 62} ({95, 62}) | {105, 75} ({115, 75}) |
| `hip_joint_radius` | 80 (84) = thigh + 6 | 92 (101) = thigh + 6 | 108 (118) = thigh + 3 |

Resulting silhouettes (drawn half widths shoulder / chest / waist / hip; V %, chest/hip %, waist/chest %):

- light: 239 / 185 / 125 / 175; 136.6, 105.7, 67.6. Was 239 / 175 / 135 / 184; 129.9.
- medium: 321 / 235 / 160 / 210; 152.9, 111.9, 68.1. Was 283 / 210 / 165 / 226; 125.2.
- heavy: 372 / 290 / 220 / 258; 144.2, 112.4, 75.9. Was 348 / 265 / 200 / 278; 125.2.

Checked by hand against the existing clauses, which all still hold:

- `abdomen_joint_up >= hip_up + hip_joint_radius + 20`: 1059 ≥ 1055, 1181 ≥ 1172, 1301 ≥ 1288.
- `2 * (hip_half_width - thigh_radius.start) >= 20`: 22, 24, 30.
- Rounding below every half size: pelvis bottoms 48/55/68 exceed roundings 40/45/55.
- Across rows, `shoulder_half_width`, `hip_half_width`, `chest.top_half_right` and `thigh_radius.start` are strictly increasing.
- Every part lies inside the capsule radius 300/500/700.
- Thruster R4: |orb outer − shoulder edge| = |250−249| = 1 ≤ 35, |305−341| = 36 ≤ 40, |395−402| = 7 ≤ 45.
- R5 (heavy hip orb `right` 245 < shoulder orb 350) and R6 (outer ankles 240 > 98 and 300 > 120; inner 0 < 70 < 120) hold.
- Rest elbow inner edge against chest bottom (core, ~4° abduction): about 22 / 43 / 23 mm clear (was 27 / 28 / 23).

### New proportion clauses (S4)

These are added to `detail::proportionsHold` and to the "Proportions" paragraph of `k_suit_geometries`, per row:

- P1, the torso narrows downward: `chest.top_half_right > chest.bottom_half_right >= abdomen.top_half_right >= abdomen.bottom_half_right >= pelvis.top_half_right > pelvis.bottom_half_right`, and `chest.half_forward >= abdomen.half_forward >= pelvis.half_forward`.
- P2, the pelvis is a V between the thighs: `pelvis.bottom_half_right <= hip_half_width - thigh_radius.start / 2` (integer `/`).
- P3, the extensions stay inside their neighbours: `abdomen.rounding < shoulder_up - chest_joint_up` and `pelvis.rounding < chest_joint_up - abdomen_joint_up`.
- P4, silhouette: `bodySilhouette(p)` meets `silhouetteTarget(type)` (three inequalities as cross products).
- The `rounding < half size` clause uses the new spans: abdomen half-up `(chest_joint_up + abdomen.rounding - abdomen_joint_up + 1) / 2`, pelvis half-up `(abdomen_joint_up + pelvis.rounding - crotch_up + 1) / 2`.

Across rows, added to `proportionsGrowWithSuit`'s sibling check in the final `static_assert` (a new `detail::silhouettesGraded(light, medium, heavy)`): V-taper light < heavy < medium, and waist share heavy > light and heavy > medium (cross products).

The "Sources" paragraph names this plan for the widths: "PLAN-body-proportions (developer 2026-10-06): graded V-taper, telescoping torso; heights, depths, head and pack of PLAN-mannequin-skeleton unchanged". It replaces "widths and radii chosen per stature type so the core clears itself at rest" for the fields in the Rows table.

### Sim (no change)

`stepWorld` reads only heights (`shoulder_up`, `eye_up`), `chest.half_forward`, the helmet, `waist_back` (abdomen/pelvis depths) and the backpack. None of them change, and `derivedArmRoot`, the throw offset and the steep standoffs are identical. The kernel identity hash must stay `0x999096ef7d230c40`. If it changes, the coder stops (stop condition 3), because some sim path reads a width this plan did not expect.

### Downstream: keeping the suite green (S5)

- The thruster, arm-layout, arm-ready, firing and carrier rows are not edited. With the rows above, every `static_assert` on them still holds. If one fails anyway, that is stop condition 1. Do not shift an orb or a row to make it pass.
- Delete these three tests, whose subject is "the shipped row equals the search tool's output":
  - `LightSearchTest.ReproducesTheLightRow`
  - `SearchReproducibilityTest.ReproducesTheMediumAndHeavyRows`
  - `LightReadySearchTest.ReproducesTheLightRowsReadyPath`

  Also delete their helper `expectReproducesTheRow` if nothing else uses it. Change the row comments that say "the rows equal the tool's output" to "searched on the PLAN-thruster-orbs/-mannequin-skeleton body; re-searched in segments 3-4 (PLAN-body-proportions)".
- Demotable families. A test may be changed from asserting to logging (`RecordProperty` or the existing "measured" pattern of that file) only if it asserts a count, margin or reach of the shipped rows in one of these families:
  - (a) `armFiringViolations` / `armReadyViolations` / `handMountViolations` counts;
  - (b) thruster field, coverage or clearance counts on the shipped layout (`layout_search_test` `HasNoMoreViolationsThanTheFirstPass`, `LightFindsAZeroViolationLayout`, the thruster_firing coverage tests);
  - (c) held-gun reach and steadying shortfalls, A7 held shares;
  - (d) carrier pair and hand-over reach;
  - (e) armour-mesh overshoot against the envelope (`render_sim`).

  Every demotion is listed with its HEAD value and the value before this plan in a new ISSUES entry "Body-proportions demotions" (the orchestrator writes ISSUES; the coder reports the list in its final message). A failing test outside (a)-(e) is a regression to fix, not to demote.
- The joint-limit tables regenerate by themselves (genrules). `JointLimitsRestTest`, `BodySelfOverlapsTest...RestPose...` and `BodyNoClipTest...ArmsAtRest` must pass unchanged. If one fails on a suit, apply the A7 fallback in Sequencing.

### Public API sketch

```cpp
// unbound/modelling/suit/body_proportions.hpp

/// \brief The drawn half widths a viewer sees from the front (body frame, mm, from the mirror
///   plane): the outer edge at the shoulders, the chest's top face, the waist (the abdomen's bottom
///   face) and the outer edge of the legs at the hip joints.
struct BodySilhouette {
    MilliMeterI32 shoulder;
    MilliMeterI32 chest;
    MilliMeterI32 waist;
    MilliMeterI32 hip;
    constexpr bool operator==(BodySilhouette const&) const = default;
};

/// \brief The silhouette of `p`'s drawn mannequin, each exactly this expression with
///   `h = p.inflation / 2` (the `drawnInflation` of every part involved):
///   `shoulder = shoulder_half_width + max(shoulder_joint_radius, upper_arm_radius.start) + h`;
///   `chest = chest.top_half_right + h`; `waist = abdomen.bottom_half_right + h`;
///   `hip = hip_half_width + max(hip_joint_radius, thigh_radius.start) + h`.
///   Pure integer arithmetic (`/` truncates toward zero). Reads no other field.
/// \pre `p.inflation >= 0`.
[[nodiscard]] constexpr BodySilhouette bodySilhouette(BodyProportions const& p);
```

```cpp
// unbound/modelling/suit/suit_geometry.hpp

/// \brief A suit class's silhouette targets in percent (PLAN-body-proportions, developer
///   2026-10-06: graded by class): the V-taper `100 * shoulder / hip` at least
///   `v_taper_min_percent`, the chest over the hips `100 * chest / hip` at least
///   `chest_over_hip_min_percent`, the waist share `100 * waist / chest` at most
///   `waist_share_max_percent` (`BodySilhouette` fields).
struct SilhouetteTarget {
    I32 v_taper_min_percent;
    I32 chest_over_hip_min_percent;
    I32 waist_share_max_percent;
    constexpr bool operator==(SilhouetteTarget const&) const = default;
};

/// \brief The silhouette targets of `t`: light {133, 105, 70} (lean), medium {150, 105, 70}
///   (the strongest V), heavy {140, 105, 80} (robust, thick waist). So the V-taper minimum orders
///   light < heavy < medium and the heavy allows the largest waist share. Pure.
/// \pre `t` is `k_light`, `k_medium` or `k_heavy`.
[[nodiscard]] constexpr SilhouetteTarget silhouetteTarget(suit::SuitType t);
```

Doxygen changes on existing declarations (behaviour the tester pins):

- `buildCoreBody` `\detail`, torso bullet, replaced by: "chest: the torso block `chest` spanning `chest_joint_up .. shoulder_up`; abdomen: `abdomen` spanning `abdomen_joint_up .. chest_joint_up + abdomen.rounding`; pelvis: `pelvis` spanning `crotch_up .. abdomen_joint_up + pelvis.rounding`. Each as `torsoBox`: centre `(0, 0, (bottom + top) / 2)`, half `(top_half_right, half_forward, (top - bottom + 1) / 2)`, bottom half width `bottom_half_right`, its rounding. So the abdomen reaches `abdomen.rounding` into the chest and the pelvis `pelvis.rounding` into the abdomen (a telescoping torso, PLAN-body-proportions). With the table's clauses P1 and P3 (`k_suit_geometries`), at each seam height (`chest_joint_up`, `abdomen_joint_up`) every point `(x, y, seam)` with `|x| <= w - 1` and `|y| <= d - 1` lies inside the union of the two blocks. Here `w` is the lower block's half width at the seam (its taper interpolated linearly between its bottom and top faces) and `d` its `half_forward`. No groove opens at a seam."
- `k_suit_geometries` "Proportions" paragraph: add P1-P4 as stated in Design §New proportion clauses, with the new half-up spans in the rounding clause and the across-row grading. Replace "neighbouring blocks meet or overlap by 1 mm" wherever it appears (`buildCoreBody`, `torsoBox`) with the telescoping wording.
- `suitBody` `\detail`: add "the silhouette meets `silhouetteTarget(t)` (`bodySilhouette`; static_asserted)".

## Acceptance criteria

- A1. Rows: every field in Design §Rows has its new value, and every other `BodyProportions` field is byte-identical to `main`. No thruster, firing, carrier, arm, arm-ready, backpack, height or depth value changed (diff of `k_suit_geometry_inputs` limited to the Rows table).
- A2. `buildCoreBody` gives the abdomen and the pelvis the spans of Design §Torso construction. The chest and every other part are unchanged. `buildBody` is still the core part by part through `inflatedPart(part, drawnInflation(kind, inflation))`.
- A3. P1-P4 and the across-row grading are static_asserted on all three rows, and the build fails if any clause is broken (the reviewer checks this by reading the code; no compile-fail test).
- A4. `bodySilhouette` and `silhouetteTarget` exist with the documented Doxygen. On every suit the shipped row meets its target.
- A5. No groove, on every suit, in both the core and the drawn layer: at both seam heights the probe points of `buildCoreBody`'s `\detail` lie inside the union of the two blocks (`bodyPartOutsideMm <= 0` for at least one).
- A6. Kernel identity hash unchanged (`0x999096ef7d230c40`); `kernel_identity_test` untouched.
- A7. `JointLimitsRestTest.TheRestPoseOfEverySuitIsAllOk`, `BodySelfOverlapsTest.TheRestPoseOfEverySuitIsClipFreeInTheCoreLayer` and `BodyNoClipTest.TheCoreMannequinNeverClipsItselfOverTheDrivenSetWithTheArmsAtRest` pass unchanged on all suits.
- A8. The three reproduction tests are deleted. Every other change to an existing test is either the fix of a literal that pinned an old body value (replaced by the relation it meant), or a demotion in families (a)-(e), listed with before/HEAD values in the coder's final report.
- A9. `tools/run_tests.sh` green; `python3 scripts/unused_deps.py --check` clean; `scripts/dependency-graph.sh --check` clean (no new edge: both new declarations live in `//unbound/modelling:suit`).
- A10. Art (critic, 720p only): from the front, on each suit, the shoulders are clearly wider than the hips; the chest is wider than the legs at the hip; the pelvis reads as the lower torso running into the thighs, not as trunks or briefs, front and back; no ring or groove at the waist. The medium shows the strongest V. The heavy reads robust (broad shoulders, thick waist), not pear-shaped. Checked in body mode and in mesh mode with `--mesh-armor off`.

## Test contract

Tests live beside the code (`unbound/modelling/suit/body_test.cc`, `suit_geometry_test.cc`); the tester reads only the headers.

`bodySilhouette(p)`:
- Classes: each of the three `suitGeometry(t).body_proportions`. A hand-made `BodyProportions` where `shoulder_joint_radius > upper_arm_radius.start` and one where it is smaller (the max picks the larger). The same for `hip_joint_radius` against `thigh_radius.start`. Odd `inflation` (truncation: `h = inflation / 2`). `inflation == 0` (drawn = core).
- Assert each field equals its documented expression. Changing a field the formula does not read (e.g. `stature`, `chest.half_forward`) leaves the result unchanged.
- Boundary: `inflation == 0`. Negative `inflation` violates the precondition (undefined, not tested).

`silhouetteTarget(t)`:
- Assert the relations the brief promises: the V-taper minimum orders light < heavy < medium; the heavy's waist-share maximum is the largest; every field is positive and the waist-share maximum is below 100. Do not pin the individual numbers (tuning values).

Table relations, through `suitGeometry(t)` for every `t`:
- `bodySilhouette(body_proportions)` meets `silhouetteTarget(t)` (cross products).
- Across suits, the V-taper percent (as a cross product) orders light < heavy < medium, and the heavy's waist share is the largest.
- P1 (torso narrows downward, widths and depths), P2 (`pelvis.bottom_half_right <= hip_half_width - thigh_radius.start / 2`), P3 (extensions inside the neighbour). These are header promises on `k_suit_geometries`; test them as relations on the rows.

`buildCoreBody` / `suitCoreBody` / `suitBody`:
- Spans: the abdomen part's top face is at `chest_joint_up + abdomen.rounding` and its bottom at `abdomen_joint_up`; the pelvis part's top at `abdomen_joint_up + pelvis.rounding` and its bottom at `crotch_up` (`a.up ± half_extents.up`, within the documented `+1` rounding up).
- No groove (A5): for every suit, both layers (`suitCoreBody`, `suitBody`) and both seams, sample `x` in {0, w/2, w − 1} with `y = 0`, and `y` in {0, d/2, d − 1} with `x = 0`. Each point at the seam height is inside the upper or the lower block (`bodyPartOutsideMm <= 0`). Here `w` is the lower block's half width at the seam (interpolated linearly as documented) and `d` its `half_forward`; for the drawn layer both are grown by `inflation / 2`. This test discriminates: it fails on `main`'s stacked blocks.
- Unchanged: the chest part, every limb, head and backpack part equals what the documented formulas give from the row (relations, not literals).

Smoke (end to end, the path the app uses): extend `tests/render_sim/mannequin_step_world_test.cc` (or the existing mesh-mode smoke in `tests/render_sim/suit_mesh_step_world_test.cc`) with one scenario. Step a standing medium and a heavy agent through `stepWorld` for one second, build the body-mode and mesh-mode draws, and assert that every drawn torso part (chest, abdomen, pelvis) is present and its mesh non-empty. Also assert that the abdomen mesh's highest vertex lies above `chest_joint_up` (the telescoped abdomen is drawn; body frame of the posed chest bone, within one mesh cell).

Must not be tested: the individual row values (175, 235, ...), the target percents, mesh triangle counts, muscle positions, exact silhouette numbers, the old body values, and anything in `detail::`.

## Playtest steps

Exact settings: run from the repo root after `bazel build //tools/scene_viewer //...`.

1. `tools/scene_viewer/scenes/mannequin_a_lineup.sh /tmp/unbound_sv/body-proportions/lineup` (body mode, lineup light/medium/heavy, front/side/back, 9 m). Look at `front_1280x720/`.
   - Correct: three clearly different torsos. The light is slim with modest shoulders; the medium is a strong V (shoulders about 1.5 times the hips); the heavy is broad-shouldered with a thick waist. The pelvis narrows between the thighs.
   - Wrong: hips or thighs as wide as the shoulders; a pale band or groove around the waist; a box with a horizontal hem over the thighs.
   - Over-corrected: comic-book shoulders on the light, arms visibly splayed off the body at rest, a wasp waist on the heavy.
2. `tools/scene_viewer/scenes/anatomy_a_undersuit.sh /tmp/unbound_sv/body-proportions/undersuit` (mesh mode, armour off). Same judgement, front and back. From behind, the glutes read as part of the body, not as briefs.
3. In game: `./play --host`, graphics `suit_model` = body, then mesh. Switch to a third-person view (`Z`) and turn the camera around your own suit while standing, walking and skiing.
   - Correct: no gap opens at the waist when the torso pitches (ski crouch, look up and down); the abdomen slides under the chest.
   - Wrong: a dark slit or a sharp ledge at either seam while moving.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own unless it says otherwise. Do not run in parallel with any plan that edits `suit_geometry.hpp`, `body.hpp` or the layout tools.

1. `body_proportions.hpp`: add `BodySilhouette` and `bodySilhouette`. `suit_geometry.hpp`: add `SilhouetteTarget` and `silhouetteTarget`. Neither is wired into the static_asserts yet. Unit tests for both functions (on hand-made proportions and on the relations of `silhouetteTarget`). Green, with no behaviour change.
2. `suit_geometry.hpp`: the new rows (Design §Rows), P1, P2 and P4 in `proportionsHold`, `detail::silhouettesGraded` in the final `static_assert`, and the doc paragraphs (Proportions, Sources, `suitBody`). The spans are still stacked.
   - Run the full suite. Fix literal-pinning tests to their relations, delete the three reproduction tests and update the row comments, demote families (a)-(e) as specified. Add the table-relation tests. The joint-limit tables regenerate. Green.
   - The rows must land before the spans: with `main`'s rows the pelvis top is wider than the abdomen, so telescoping first would push the pelvis out of the abdomen.
3. `body.hpp`: telescoping spans in `buildCoreBody` and `torsoBox` Doxygen. In `suit_geometry.hpp`: P3, and the rounding clause in `proportionsHold` on the new spans. Add the span and no-groove tests. The tables regenerate. Green.
4. Smoke scenario (Test contract). Re-run the scene scripts of Playtest steps 1-2 into `/tmp/unbound_sv/body-proportions/r1/` for the art critic (720p is what is judged).

Fallback if A7 fails on a suit (at step 2 or 3), applied in this order and only to that suit:
1. Rest arm clips the chest or abdomen: lower `chest.bottom_half_right` and `abdomen.top_half_right` together in 5 mm steps, up to 15 mm, keeping P1 and P4.
2. Leg or hip clips: lower `pelvis.top_half_right` and `abdomen.bottom_half_right` together in 5 mm steps, up to 10 mm, keeping P1 and P4 (the heavy's waist share may drop toward 70).

If neither restores A7, stop (stop condition 2). Report every fallback step taken, with its values.

Stop conditions (the coder stops and reports; the orchestrator brings it to the developer):
1. A thruster (R1-R7), arm, carrier or firing `static_assert` fails with the new rows.
2. The A7 fallback (Sequencing) does not restore A7.
3. The kernel identity hash changes.
4. A test outside families (a)-(e) fails and the cause is the body change itself, not a stale literal.

## Open questions

None. (Developer decisions 2026-10-06: graded V-taper by class; telescoping torso; shape only, tone and cell unchanged; keep the searched rows as data and drop the row-copy tests.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (rows: planner first pass approved by the developer; targets: the developer's grading; the rest is unchanged from PLAN-mannequin-skeleton and the run log).
- [x] No new dependency edge violates MAP.md; no include cycle (both additions in `//unbound/modelling:suit`, which `suit_geometry.hpp` already includes).
- [x] Simulation invariants in GUIDELINES.md hold (no sim input changes; hash pinned unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line (S1 A1; S2 A2/A5; S3 A4; S4 A3; S5 A7/A8/A9).
- [x] Open questions empty.
