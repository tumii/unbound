# PLAN-body-flow: the pelvis flows into the thighs, the waist band goes, the heavy gets its legs

Status: ready (developer approved 2026-10-06)
High pair: yes (the exact box solid every clearance, mesh and search reads gets a second taper; both searched row sets are re-run and re-pasted; a possible kernel-hash re-pin)
Backlog source: docs/backlog/remodelling-prompt.md, Step 1 ("based on the real human proportions of athletic male persons"; light "lean decathlon-athlete", medium "muscular sprinter", heavy "extrem robust linebacker"). Follow-up pass of PLAN-body-proportions (run log `docs/reports/2026-10-05-player-model-redesign.md` O16; ISSUES "Body-proportions leftovers" (a) and (d)), after re-plan segments 1-4.
Concept sources: csvs/unbound - armors - public summary.csv row "silhouette of light/medium/heavy armor is distinct, notable difference in size. different parties feature unique patterns (see fluff) but share the armor-specific silhouettes"; csvs/unbound - loadout.csv row "heavy,most durable and most firepower, yet far slower armor".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Amendment (PLAN-thruster-relocation, developer 2026-10-10)

PLAN-thruster-relocation runs before this plan. The orbs are no longer searched rows: `derivedThrusterLayout(type, body_proportions)` places them by rule, so they follow this plan's body changes with nothing to paste. The pack's bottom fields no longer follow the mains. There are no mount rows and no `tools/thruster_layout`. Where this block and the text below disagree, this block wins:
- Precondition: PLAN-thruster-relocation is merged too.
- B5 and S8 cover `tools/arm_layout` only. Nothing is re-searched or pasted for the orbs or the pack bottom fields. The pack fields are literals that this plan's Design §Rows sets or keeps.
- Step 6 ("Pod re-search") becomes "Pod check": run `bazel test //unbound/modelling/... //src/unbound/animation/... //tests/render_sim/...` on the new body. PLAN-thruster-relocation's A1-A9 must hold as merged. If one fails, apply stop condition 1, reworded as "an A1-A9 criterion of PLAN-thruster-relocation fails on the new body"; report the violations and do not tune a rule.
- Family (a) of the step 7 / A9 wording reads "PLAN-thruster-relocation's A1-A9" instead of "compact-pods row assertions R8-R10, mount hits, coverage, reproduction".
- The "Consequences" bullets about hip orbs, ankle orbs and their pans read: waist and foot orbs move with the body by rule; no pans.
- Playtest step 3 runs PLAN-thruster-relocation's Playtest step 1 scripts instead of compact-pods' expectations.

Runs after PLAN-body-proportions (`3c97737`), PLAN-look-pitch, PLAN-compact-pods and PLAN-high-base-short-arm are all on `main`. The coder checks this before step 1. Names below follow those plans; where merged code differs in a name, use the merged name and say so in the report.

The developer's findings (O16, quoted from ISSUES "Body-proportions leftovers" (a)):
- "the pelvis reads as a high-cut leotard/thong (a V edge from hip to crotch framed by the pale hip balls)";
- "the abdomen still shows as a band (two shading lines; a measured residual of 5.4 / 6.0 / 6.0 mm core and 4.2 / 4.0 / 3.7 mm drawn just above the abdomen seam, 0.2-2.3 mm at the chest seam)";
- "the heavy's legs read thin under its torso";
- "the rectus abdominis and gluteus re-seated 18-42 mm higher on the telescoped boxes (rectus top 33 / 37 / 42 mm above `chest_joint_up`)";
- (d) "should the chest and abdomen muscles also follow their taper (they use `top_half_right`)?"

## Developer decisions (2026-10-06, this planning session)

- B1 **Depth taper and a hidden hip ball.** Torso blocks get a bottom depth. The pelvis thins front and back down to the thigh's radius at the crotch, so its front is flush with the thighs. Today it stands 26 / 26 / 40 mm proud, up to about 54 mm near the heavy's crotch, and that step is the leotard edge. The hip ball shrinks to `thigh_radius.start - 6` and sits wholly inside the thigh, so no pale frame shows.
- B2 **One straight side profile.** Telescoped blocks hide their seams only if each lower block thins no faster than the block above it. The chest's top depth is fixed (the sim's `chest_front`) and the pelvis bottom matches the thigh. The deepest torso that keeps both is one straight front line and one straight back line from the chest's top wall to the pelvis's bottom wall. Waist depth at the abdomen joint becomes 87 / 102 / 129 mm (was 100 / 112 / 145); the widths stay as they are.
- B3 **Heavier knee and calf, heavy only.** Thigh `{105, 75}` → `{108, 90}`, knee ball 81 → 96, shin `{75, 48}` → `{90, 58}`, ankle ball 54 → 64. The hip width and the V-taper stay. A new across-suit clause makes the heavy's knee the stoutest relative to its chest.
- B4 **One muscle rule for every torso host.** On the chest, abdomen and pelvis, a muscle's right and forward references are the box's half width and half depth at the anchor's height. Its up reference is the block's joint span, not the telescoped box. This answers ISSUES (d) with yes, and it puts the rectus and the glutes back at their pre-telescoping heights.
- B5 **Searched rows are re-run, not demoted.** `tools/thruster_layout` then `tools/arm_layout` re-search on the new body, and the rows are pasted. Every compact-pods and short-arm assertion and reproduction test stays asserted at the end. A changed arm root or throw origin is a sim change: re-pin the hash in its own commit (standing rule: firing positions and trajectories follow the redesign).
- Kept (earlier decisions): chest-pelvis stays `partsAdjacent` with no depth bound (O15); the pelvis muscles sit on the local pelvis width (O14, now the general rule B4); the elbow ring stays widest capsule end + 6 mm; the helmet, eyes, jaw and neck are untouched (the eyes return to the V forms whenever the helmet is next touched, O2).

## Planner decisions (engineering)

- E1 **Telescoping reaches both roundings.** The abdomen extends `chest.rounding + abdomen.rounding` above `chest_joint_up`, and the pelvis `abdomen.rounding + pelvis.rounding` above `abdomen_joint_up`. So the lower block's straight wall reaches the upper block's straight wall, and the two rounded edges no longer meet in a groove. Today the extension is the lower block's rounding alone, which leaves a groove of about 0.13 × rounding (the measured 5-6 mm).
- E2 **Depth fields hold at the straight-wall ends.** A rounded box reaches its stated sizes where its straight wall ends, `rounding` inside each face. The side-profile line is therefore anchored at `(crotch_up + pelvis.rounding, pelvis.bottom_half_forward)` and `(shoulder_up - chest.rounding, chest.half_forward)`. Each block's depth fields are the line's values (truncated) at its own straight-wall ends. With E1 the seams become exact equalities: `chest.bottom_half_forward == abdomen.half_forward` and `abdomen.bottom_half_forward == pelvis.half_forward`.
- E3 **The pack sits on the drawn back at its bottom edge.** `waist_back` was the deepest torso top face. On the slanted back that would float the body-mode pack 8-10 mm off the lower back at its bottom edge. It becomes the drawn back at `backpack_bottom_up`: `-(torsoHalfForwardAt(p, backpack_bottom_up) + inflation / 2)`. The pack moves about 8-15 mm forward and sinks into the chest toward its top. compact-pods' integrated pack already blends it there (developer 4b: "no gap").
- E4 **Fast path kept.** `bodyPartOutsideMm` keeps today's product formula for every box whose forward taper is 0 or equal to its forward half extent. Only the three torso blocks take the new polytope path, so the jaw, yoke, foot and backpack give bit-identical values.
- E5 **New fields are declared last** (`TorsoBlock::bottom_half_forward`, `BodyPart::taper_bottom_half_forward`, `BodyPartPose::taper_bottom_half_forward`) with default 0 = untapered. Positional initialisers elsewhere keep their meaning.
- E6 **Hand-over and swing anchors follow the leg's outer edge.** `derivedHandover` and `derivedSwing` read `max(hip_joint_radius, thigh_radius.start)` instead of `hip_joint_radius`, so they stay outside the leg when the ball is hidden. The heavy's value is unchanged (108); light and medium move 6 mm inward.

## Goal

Body mode and the mesh-mode undersuit should read as athletic bodies, not mannequins in a leotard. The pelvis runs into the thighs with no proud V edge and no pale frame. The abdomen shows no band. The heavy stands on legs that carry its linebacker torso. The muscles sit where the joints say. That is the CSV's "distinct silhouette" per class, finished on the body that segments 2-4 now sit on. The pods and the utility arm are re-searched so their compactness, clearance and shortest-arm guarantees hold on that body.

## Scope

- In:
  - S1. The box solid gets a forward taper: `BodyPart::taper_bottom_half_forward`, `inflatedPart`, `bodyPartOutsideMm` (exact distance to the doubly tapered rounded box, fast path E4), `BodyPartPose`, and every bounding helper that reads `taper_bottom_half_right` (Design §Solid).
  - S2. `TorsoBlock::bottom_half_forward`, `torsoBox` passing it through, `torsoHalfForwardAt` (the side-profile line), and `bodyLandmarks().waist_back` per E3.
  - S3. `buildCoreBody` telescoping per E1.
  - S4. New rows (Design §Rows): torso depths on the line (B2), the hidden hip ball (B1), the heavy's legs (B3), and the heavy pelvis bottom width 68 → 65 (P2 with the wider heavy thigh).
  - S5. Proportion clauses P1 (depth chain), P3 (extension containment), P5 (side profile), P6 (hidden hip ball), P7 (knee ball), P8 (across rows: the heavy has the stoutest legs), all static_asserted; docs on `k_suit_geometries`.
  - S6. The muscle reference rule B4 in `muscleSolids`.
  - S7. `derivedHandover` and `derivedSwing` per E6.
  - S8. Re-search and re-paste: the compact-pods rows (orbs, pack bottom fields, mount rows), then the short-arm rows (roots, `l`, hangs, ready). Hash re-pin if they change the sim (B5).
- Out (non-goals and follow-ups):
  - Armour meshes (`--mesh-armor on`): the scale-mail and chevron torso rings (`undersuitRings` / `torsoRings` in `render/suit_mesh.cpp`) keep today's untapered profile. Plates may float up to the depth loss off the lower chest. That is PLAN-armor-refit's job; overshoot tests there are measured (Design §Keeping the suite green, family (e)).
  - Width lips at the seams. The abdomen at the chest seam is 5-11 mm narrower per side than the chest bottom, and the pelvis V is narrower than the abdomen at the waist (the waist-to-hip pinch). Both are measured, not changed. A width chain like B2 would force the medium's waist wider; a follow-up if the art critic flags it.
  - The bulge under bend: at the −89° look the abdomen's front can stand up to about `e · sin(0.55 · 26°)` (≈ 25 mm heavy) out of the bent chest's front. A rigid telescope does this; it reads as a belly fold and is judged in pictures.
  - Undersuit tone, mesh cell (D22), muscle relief percents, helmet, eyes, heavy neck and hands, light and medium legs, heights, `eye_up`, `shoulder_up`, `chest.half_forward`: all unchanged.
  - No re-tuning of compact-pods knobs or the short-arm band. The tools are re-run as merged.

## Current state

Assumed on `main` (the coder verifies):
- `unbound/modelling/suit/body_proportions.hpp`: `TorsoBlock {top_half_right, bottom_half_right, half_forward, rounding}`, `BodyProportions`, `bodyLandmarks` (`waist_back = -(max(abdomen.half_forward, pelvis.half_forward) + inflation / 2)`), `BodySilhouette` / `bodySilhouette`, `backpackHalfRightAt`.
- `unbound/modelling/suit/body.hpp`: `BodyPart` (`taper_bottom_half_right`, `rounding` last), `inflatedPart`, `drawnInflation`, `partsAdjacent` (chest-pelvis exception, O15), `detail::torsoBox`. `buildCoreBody` spans the abdomen `abdomen_joint_up .. chest_joint_up + abdomen.rounding` and the pelvis `crotch_up .. abdomen_joint_up + pelvis.rounding`. Its Doxygen states the measured residual groove.
- `unbound/modelling/suit/body_solid.hpp`: `bodyPartOutsideMm`. The box is `P ⊕ B(ρ)` with `P` the product of an `(r, u)` trapezoid and an `f` interval (`detail::trapezoidDistanceMm`).
- `unbound/modelling/suit/suit_geometry.hpp`: rows in `k_suit_geometry_inputs` (light ~l.738, medium ~l.832, heavy ~l.930); `detail::proportionsHold` (~l.1651), `proportionsGrowWithSuit`, `detail::silhouettesGraded`, `horizontalExtent` (~l.1745); `derivedHandover` (~l.281), `derivedSwing` (~l.316), `derivedHandBack` (reads `backpack_forward`). Compact-pods and short-arm rows and their row checks.
- `unbound/modelling/suit/anatomy.hpp/.cpp`: `muscleSolids`. On a tapered `k_pelvis` host the right reference is the box's half width at the anchor height, interpolated over the telescoped box (anatomy.cpp ~l.122-131). Anchors and semi-axes are percents of the telescoped box's half extents about its centre, which is why the rectus and the glutes rose. `muscle.hpp` `MuscleSpec` doc.
- Box-bound consumers that read `taper_bottom_half_right`: `animation/arm_layout.cpp` (~l.240), `animation/body_overlap.cpp` (~l.78), `animation/joint_limit_build.cpp` (~l.121), `animation/thruster_firing.cpp` (~l.67), `render/anatomy_mesh.cpp` (~l.65), `render/mannequin_mesh.cpp` (~l.62, curvature ~l.90), `animation/body_pose.hpp` (`BodyPartPose`, ~l.49 and the copy ~l.132). Every distance query goes through `bodyPartOutsideMm` on the rest part, so the taper reaches all of them unchanged.
- Today's depth (core, light / medium / heavy): chest 110 / 125 / 160, abdomen and pelvis 100 / 112 / 145, untapered. Thigh start 74 / 86 / 105. Hip ball 80 / 92 / 108 (thigh + 6 / + 6 / + 3), in `k_secondary` (`render/mannequin_mesh.hpp` `mannequinTone`).
- Searched rows: compact-pods (`tools/thruster_layout`, `bazel run //tools/thruster_layout:search -- --suit <s> --verbose`; orbs, the two pack bottom fields, `k_thruster_mount_rows`; its row assertions R8-R10, mount hits, coverage, reproduction) and short-arm (`tools/arm_layout`, `search --suit <s> --verbose`, pasted light → medium → heavy with a rebuild between; its assertions A3-A7, A9, light reproduction (size large), `manual` all-suit reproduction and shortest test A2).
- STATUS "Body proportions" (l.393); ISSUES "Body-proportions leftovers" (a) and (d) closed by this plan; (b) stays (O15); (c) belongs to segments 3-4.

## Design

### Solid (S1, `body.hpp`, `body_solid.hpp`)

`BodyPart` gains `MilliMeterI32 taper_bottom_half_forward{}` after `rounding`: the bottom face's half depth, 0 meaning equal to `half_extents.forward`. `inflatedPart` grows a positive value by `delta`, as it does `taper_bottom_half_right`.

`bodyPartOutsideMm` for `k_box`, with `(r, f, u) = p - a`, `ρ = rounding`, `U = half_extents.up - ρ`:
- `R(u)` is linear from `bottom_r - ρ` at `u = -U` to `top_r - ρ` at `u = U` (`top_r = half_extents.right`, `bottom_r = taper_bottom_half_right` or `top_r` when 0).
- `F(u)` likewise from `bottom_f - ρ` to `top_f - ρ` (`top_f = half_extents.forward`, `bottom_f = taper_bottom_half_forward` or `top_f` when 0).
- `P = {|u| <= U, |r| <= R(u), |f| <= F(u)}`, a convex polytope. The solid is `P ⊕ B(ρ)`.
- Value: if `bottom_f == top_f`, today's formula (E4, unchanged code). Otherwise:
  1. Fold `r ← |r|`, `f ← |f|`.
  2. Take the four faces of `P` in the folded octant: top `u = U`, bottom `u = -U`, side `r = R(u)`, front `f = F(u)`. Each is a planar convex quad whose corners come from `R(±U)`, `F(±U)`, 0.
  3. If the point is on the inner side of all four planes, the value is the largest signed plane distance (each plane's normal unit length) minus `ρ`.
  4. Otherwise it is the smallest point-to-quad distance over the four quads, minus `ρ`. For each quad: when the projection onto its plane lies inside, the absolute plane distance; else the smallest point-to-segment distance over its four edges.
- Double arithmetic, no allocation, deterministic. The precondition grows by `bottom_f`: `0 <= rounding < min(top_f, bottom_f, half_extents.up, top_r, bottom_r)`.

Bounding helpers take the larger forward half size exactly as they take the larger right one: `max(half_extents.forward, taper_bottom_half_forward)` in each consumer listed in Current state, and in `horizontalExtent`. `mannequinCellMm`'s zero-rounding rule counts a positive `taper_bottom_half_forward` among the smallest half sizes. `BodyPartPose` gains `Length taper_bottom_half_forward{}` after `frame_up`, copied like `taper_bottom_half_right`.

### Torso (S2, S3, `body_proportions.hpp`, `body.hpp`)

`TorsoBlock` gains `MilliMeterI32 bottom_half_forward{}` after `rounding` (0 = equal to `half_forward`). `detail::torsoBox` passes it as the part's `taper_bottom_half_forward`.

Spans in `buildCoreBody` (only the two tops change):

| block | span (bottom .. top) | was |
|---|---|---|
| chest | `chest_joint_up .. shoulder_up` | same |
| abdomen | `abdomen_joint_up .. chest_joint_up + chest.rounding + abdomen.rounding` | `.. chest_joint_up + abdomen.rounding` |
| pelvis | `crotch_up .. abdomen_joint_up + abdomen.rounding + pelvis.rounding` | `.. abdomen_joint_up + pelvis.rounding` |

The side-profile line (new, public): with `u0 = crotch_up + pelvis.rounding`, `u1 = shoulder_up - chest.rounding`, `f0 = pelvis.bottom_half_forward`, `f1 = chest.half_forward`, `torsoHalfForwardAt(p, up) = f0 + (f1 - f0) * (clamp(up, u0, u1) - u0) / (u1 - u0)`, integer, `/` truncating.

`waist_back = -(torsoHalfForwardAt(p, backpack_bottom_up) + inflation / 2)` (E3). `backpack_forward`, `backpack_rear` and every landmark built on them follow.

### Rows (S4)

Core mm; unlisted fields keep their values. Depth values are `torsoHalfForwardAt` at the straight-wall ends (E2). They were computed by the planner with today's heights and roundings, and the static clauses P5 recheck them.

| field | light | medium | heavy |
|---|---|---|---|
| `chest` {top_r, bottom_r, fwd, rnd, bottom_fwd} | {175, 130, 110, 40, **95**} | {215, 165, 125, 45, **109**} | {260, 200, 160, 55, **139**} |
| `abdomen` | {130, 115, **95** (100), 40, **87**} | {165, 140, **109** (112), 45, **102**} | {200, 190, **139** (145), 50, **129**} |
| `pelvis` | {115, 48, **87** (100), 40, **74**} | {140, 55, **102** (112), 45, **86**} | {190, **65** (68), **129** (145), 55, **108**} |
| `hip_joint_radius` (= `thigh_radius.start - 6`) | **68** (80) | **80** (92) | **102** (108) |
| `thigh_radius` | {74, 55} | {86, 62} | **{108, 90}** ({105, 75}) |
| `knee_joint_radius` (= max(thigh.end, shin.start) + 6) | 61 | 68 | **96** (81) |
| `shin_radius` | unchanged | unchanged | **{90, 58}** ({75, 48}) |
| `ankle_joint_radius` | unchanged | unchanged | **64** (54) |

Line anchors: light (900, 74)-(1420, 110), medium (985, 86)-(1565, 125), heavy (1095, 108)-(1705, 160).

Hand checks against the clauses that stay:
- `abdomen_joint_up >= hip_up + hip_joint_radius + 20`: 1059 ≥ 1043, 1181 ≥ 1160, 1301 ≥ 1282.
- `2 (hip_half_width - thigh_radius.start) >= 20`: 22, 24, 24.
- P2 `pelvis.bottom_half_right <= hip_half_width - thigh_radius.start / 2`: 48 ≤ 48, 55 ≤ 55, 65 ≤ 66.
- Silhouette (hip = `hip_half_width + thigh_radius.start + h` now): light 239 / 185 / 125 / 169 → V 141.4 %, chest/hip 109.5 %; medium 321 / 235 / 160 / 204 → 157.4 %, 115.2 %; heavy unchanged 372 / 290 / 220 / 258 → 144.2 %. The grading light < heavy < medium holds; waist shares are unchanged.
- Rounding fits every new bottom depth and width (smallest 65 > 55).
- `thigh_radius.start` still strictly increases across suits (74 < 86 < 108).
- Extension tops: abdomen 1245 / 1380 / 1515 (≤ `u1`), pelvis 1139 / 1271 / 1406 (< `chest_joint_up` by 26 / 19 / 4).
- `waist_back` with the pre-pods pack bottoms: −97 / −121 / −159 (was −110 / −132 / −175). The pasted pack bottoms of step 6 change it slightly.

### Clauses (S5, `detail::proportionsHold`, final `static_assert`, "Proportions" paragraph of `k_suit_geometries`)

- P1, extended with depths: `chest.half_forward >= chest.bottom_half_forward == abdomen.half_forward >= abdomen.bottom_half_forward == pelvis.half_forward >= pelvis.bottom_half_forward > 0`. The width chain is unchanged.
- P3, replaced: `chest_joint_up + chest.rounding + abdomen.rounding <= shoulder_up - chest.rounding` and `abdomen_joint_up + abdomen.rounding + pelvis.rounding < chest_joint_up`. Each lower block's top face fits inside the upper block at that height: the lower `top_half_right` is at most the upper's half width there, and the lower `half_forward` at most the upper's half depth there. Both upper sizes are interpolated linearly between the upper's faces, as cross products.
- P5, side profile: `chest.bottom_half_forward == torsoHalfForwardAt(p, chest_joint_up + chest.rounding)`, `abdomen.bottom_half_forward == torsoHalfForwardAt(p, abdomen_joint_up + abdomen.rounding)`, and `pelvis.bottom_half_forward == thigh_radius.start` (the pelvis meets the thighs flush).
- P6, hidden hip ball: `hip_joint_radius == thigh_radius.start - 6`.
- P7, knee ball: `knee_joint_radius == max(thigh_radius.end, shin_radius.start) + 6`.
- The rounding-fits clause uses the new half-ups: abdomen `(chest_joint_up + chest.rounding + abdomen.rounding - abdomen_joint_up + 1) / 2`, pelvis `(abdomen_joint_up + abdomen.rounding + pelvis.rounding - crotch_up + 1) / 2`. Every block's `bottom_half_forward` joins the sizes the rounding must stay below.
- P8, across rows (in `detail::silhouettesGraded` or a sibling in the same `static_assert`): `thigh_radius.end / chest.top_half_right` is strictly larger on the heavy than on the light and on the medium (cross products). Today's heavy fails it (75/260 < 55/175).
- Sources paragraph: "PLAN-body-flow (developer 2026-10-06): depth taper on one side-profile line, hidden hip ball, heavy knee and calf". It replaces "the heavy suit's `hip_joint_radius` of 108 mm … thigh + 3" and the depth sources of PLAN-mannequin-skeleton for the torso depths.

### Muscles (S6, `anatomy.cpp`, docs in `anatomy.hpp`, `muscle.hpp`)

For a torso host (`k_chest`, `k_abdomen`, `k_pelvis`), with `[lo, hi]` its joint span (chest `chest_joint_up .. shoulder_up`, abdomen `abdomen_joint_up .. chest_joint_up`, pelvis `crotch_up .. abdomen_joint_up`), `c = (lo + hi) / 2` and `s = (hi - lo) / 2` (real):
- anchor height `u_A = c + anchor_up / 100 * s`;
- `w(u)` and `d(u)` are the host box's half width and half depth at height `u`, each linear between its bottom face value (`taper_bottom_*` or the top value when 0) at `a.up - half_extents.up` and its top value at `a.up + half_extents.up`;
- anchor `(anchor_right / 100 · w(u_A), a.forward + anchor_forward / 100 · d(u_A), u_A)`;
- semi-axes `(semi_right % · w(u_A), semi_forward % · d(u_A), semi_up % · s)`;
- the seat search's reference size is the largest of the box's half extents and its two bottom sizes.

Every other host (capsules) is unchanged. The existing pelvis-only branch is deleted, since it is the special case of this rule. `k_muscle_specs` numbers are unchanged. Consequence on the shipped table: every torso muscle's vertical extent lies inside its joint span (`|anchor_up| + semi_up <= 90` on every torso row). The rectus top returns to within the abdomen span (heavy about 1404 < 1410). Pecs and lats move slightly inward on the tapering chest.

### Anchors (S7)

`derivedHandover` and `derivedSwing`: `.right = hip_half_width + max(hip_joint_radius, thigh_radius.start) + inflation + k_stow_gap` (E6). `derivedHandBack` is unchanged as code; it follows `backpack_forward`.

### Keeping the suite green (S8)

Surfaces this plan moves, and the rows that measure against them:
- heavy shin and knee (+15 / +10 mm radius): the heavy ankle orbs and their pans (compact-pods C1 lower bound, pans, coverage);
- pelvis and lower abdomen back (−6 to −16 mm) and the pack (8-15 mm forward): hip orbs (C1 upper bound), mains, stows, the stow floor, the integrated pack;
- lower chest back and front (up to −21 mm at the chest joint): shoulder orbs, arm hang and ready paths, stows, steady and held reach;
- carrier anchors (E6, `backpack_forward`): hand-over, swing and hand-back keys.

Procedure:
- Step 5 (the body lands) may log, not assert, these test families only, each listed in the coder's report with HEAD and pre-plan values:
  - (a) compact-pods row assertions: R8-R10, mount hits, coverage, reproduction;
  - (b) short-arm row assertions: A3-A7, A9, both reproduction tests, the root region checks;
  - (c) arm firing, ready and hand-mount violation counts;
  - (d) carrier pair and hand-over reach;
  - (e) armour-mesh overshoot or float against the body (`render_sim`).
- Step 6 re-runs `tools/thruster_layout` for light, medium and heavy and pastes. Step 7 re-runs `tools/arm_layout` light → medium → heavy with a rebuild between pastes, per PLAN-high-base-short-arm Sequencing step 5. After step 7, families (a) and (b) are asserted again exactly as merged. (c) is asserted as merged; anything those plans already logged stays logged. (d) and (e) may stay logged; each is listed for ISSUES.
- The joint-limit tables regenerate by themselves. `JointLimitsRestTest.TheRestPoseOfEverySuitIsAllOk`, `BodySelfOverlapsTest.TheRestPoseOfEverySuitIsClipFreeInTheCoreLayer` and `BodyNoClipTest.TheCoreMannequinNeverClipsItselfOverTheDrivenSetWithTheArmsAtRest` must pass unchanged from step 5 on. If one fails on the heavy, use the fallback in Sequencing.
- Look-pitch's promises (eye on the drawn head, the view ray clear of body and guns, the eye in the capsule) and the gun clearance contracts are not in any family. A failure there is a stop.

Kernel hash: steps 1-4 and 8 must not change it (stop condition 4). Step 5 may change it only through `waist_back` (the pack): re-pin in its own commit, message "sim change: the pack sits on the drawn back at its bottom edge (PLAN-body-flow)". Steps 6-7 re-pin per their source plans' rules (compact-pods E1, short-arm step 5).

### Public API sketch

```cpp
// unbound/modelling/suit/body_proportions.hpp

/// \brief A torso block's horizontal sizes and edge radius. Its vertical span comes from two joint
///   heights and, for the abdomen and the pelvis, the roundings: the abdomen reaches
///   `chest.rounding + abdomen.rounding` and the pelvis `abdomen.rounding + pelvis.rounding` above
///   their upper joint into the block above (the telescoping torso, `buildCoreBody`).
///   `top_half_right` / `bottom_half_right`: half widths at the top / bottom face;
///   `half_forward` / `bottom_half_forward`: half depths at the top / bottom face (0: equal to
///   `half_forward`); `rounding`: edge radius. As for every rounded box (`bodyPartOutsideMm`), the
///   sizes are reached where the straight wall ends, `rounding` inside the top and bottom faces.
struct TorsoBlock {
    MilliMeterI32 top_half_right;
    MilliMeterI32 bottom_half_right;
    MilliMeterI32 half_forward;
    MilliMeterI32 rounding;
    MilliMeterI32 bottom_half_forward{};
    constexpr bool operator==(TorsoBlock const&) const = default;
};

/// \brief The torso's side-profile line at height `up` (body frame, mm): the half depth the front
///   and back of the torso blocks follow. With `u0 = crotch_up + pelvis.rounding`, `u1 =
///   shoulder_up - chest.rounding`, `f0 = pelvis.bottom_half_forward`, `f1 = chest.half_forward`:
///   `f0 + (f1 - f0) * (clamp(up, u0, u1) - u0) / (u1 - u0)`. So `f0` at and below `u0`, `f1` at
///   and above `u1`, and between them never outside `[min(f0, f1), max(f0, f1)]`, non-decreasing
///   in `up` when `f1 >= f0`. Pure integer arithmetic (`/` truncates toward zero). Reads no other
///   field.
/// \pre `u0 < u1`.
[[nodiscard]] constexpr MilliMeterI32 torsoHalfForwardAt(BodyProportions const& p,
                                                         MilliMeterI32 up);

// bodyLandmarks: only `waist_back` changes. Its field comment and the function's \brief read:
///   `waist_back = -(torsoHalfForwardAt(p, backpack_bottom_up) + inflation / 2)`: the drawn back
///   at the pack's bottom face (the torso blocks grow by half the `inflation`, `drawnInflation`),
///   so the pack's front face touches the drawn back at its bottom edge and lies inside the torso
///   above it (the back slants backward going up, PLAN-body-flow).
```

```cpp
// unbound/modelling/suit/body.hpp

// BodyPartShape::k_box doc gains: "`taper_bottom_half_forward` its bottom face's half depth
//   (0: equal to the top's)".

/// (BodyPart, new last field)
/// The bottom face's half depth of a box (0: equal to `half_extents.forward`; may differ from it
/// either way). Box only; 0 for every other shape.
MilliMeterI32 taper_bottom_half_forward{};

/// \brief `part` grown by `delta`: ... box every half extent, `rounding` and a positive
///   `taper_bottom_half_right` and `taper_bottom_half_forward` `+ delta` (0 stays 0). ...
///   (rest unchanged)
[[nodiscard]] constexpr BodyPart inflatedPart(BodyPart part, MilliMeterI32 delta);

// detail::torsoBox \brief: "... half extents `(top_half_right, half_forward, (top_up - bottom_up
//   + 1) / 2)` (rounded up), bottom half width `bottom_half_right`, bottom half depth
//   `bottom_half_forward`, its rounding."

// buildCoreBody \detail, torso bullet replaced by:
///   - chest: the torso block `chest` spanning `chest_joint_up .. shoulder_up`; abdomen: `abdomen`
///     spanning `abdomen_joint_up .. chest_joint_up + chest.rounding + abdomen.rounding`; pelvis:
///     `pelvis` spanning `crotch_up .. abdomen_joint_up + abdomen.rounding + pelvis.rounding`.
///     Each as `torsoBox`. So each lower block's straight wall reaches the upper block's straight
///     wall (a telescoping torso, PLAN-body-flow). With the table's clauses P1, P3 and P5
///     (`k_suit_geometries`), for every height `u` in `[crotch_up + pelvis.rounding, shoulder_up -
///     chest.rounding]` the union of the three blocks' fronts on the mirror plane lies within
///     1.5 mm of `torsoHalfForwardAt(p, u)`: the point `(0, ±(torsoHalfForwardAt(p, u) - 1.5),
///     u)` is inside at least one block and `(0, ±(torsoHalfForwardAt(p, u) + 1.5), u)` inside
///     none. In the drawn layer (`buildBody`) the same holds with `torsoHalfForwardAt(p, u) +
///     inflation / 2`. No groove and no ledge on the front or back. Across the width the seams
///     keep measured lips (the abdomen 5 to 11 mm inside the chest's bottom edge per side; the
///     pelvis's V inside the abdomen's bottom edge), not promised.
///   - hip joint: sphere at `j[thigh]`, `hip_joint_radius`, which the table keeps below
///     `thigh_radius.start` (P6): the ball lies inside the thigh capsule in both layers and is not
///     seen.
```

```cpp
// unbound/modelling/suit/body_solid.hpp

/// \brief How far `(right, forward, up)` (body frame, mm) lies outside `part`'s solid: negative
///   strictly inside, zero on the surface, positive outside, for every shape.
/// \detail ... (sphere, capsule, ellipsoid unchanged)
///   `k_box`, with `(r, f, u) = p - a`, `ρ = rounding`, `U = half_extents.up - ρ`, `top_r =
///   half_extents.right`, `bottom_r = taper_bottom_half_right` (or `top_r` when 0), `top_f =
///   half_extents.forward`, `bottom_f = taper_bottom_half_forward` (or `top_f` when 0): the solid
///   is `P ⊕ B(ρ)`, with `P = {|u| <= U, |r| <= R(u), |f| <= F(u)}`, `R` linear from `bottom_r -
///   ρ` at `u = -U` to `top_r - ρ` at `u = U`, `F` likewise from `bottom_f - ρ` to `top_f - ρ` (a
///   convex polytope symmetric in `r` and `f`). The value is the exact Euclidean signed distance
///   to that solid: outside `P`, the Euclidean distance to `P` minus `ρ`; inside `P`, the largest
///   signed distance to `P`'s six face planes minus `ρ`. When `bottom_f == top_f` it equals the
///   product formula `sqrt(max(d_trap, 0)² + max(d_slab, 0)²) - ρ` (either positive) or
///   `max(d_trap, d_slab) - ρ` (as before), with `d_trap` the exact 2D signed distance to the
///   `(r, u)` trapezoid of `P` and `d_slab = |f| - (top_f - ρ)`. So the top and bottom faces lie
///   at `u = ±half_extents.up`. `bottom_r` and `bottom_f` may each exceed or undercut the top's.
///   Lower-bound property, every shape: unchanged. Pure, deterministic, finite for finite input.
/// \pre `part` well formed: positive radii and half extents; for a box `0 <= rounding <
///   min(top_f, bottom_f, half_extents.up, top_r, bottom_r)`. A malformed part gives an
///   unspecified finite value.
[[nodiscard]] inline double bodyPartOutsideMm(BodyPart const& part, double right, double forward,
                                              double up);
```

```cpp
// src/unbound/animation/body_pose.hpp — BodyPartPose gains, after `frame_up`:
/// A box's `taper_bottom_half_forward` (`BodyPart`), as a length; zero for every other shape
/// and for an untapered box.
Length taper_bottom_half_forward{};
// bodyPartPoses' \detail lists it next to `taper_bottom_half_right` and `rounding`.

// src/unbound/render/mannequin_mesh.hpp — mannequinCellMm: "... or, for a box with `rounding ==
//   0`, its smallest half size, `taper_bottom_half_right` and `taper_bottom_half_forward`
//   included when positive. A taper otherwise does not count ..."
```

```cpp
// unbound/modelling/suit/anatomy.hpp — muscleSolids \detail, reference-size bullet replaced by:
///   - reference sizes, torso host (`k_chest`, `k_abdomen`, `k_pelvis`; PLAN-body-flow): its
///     joint span `[lo, hi]` (chest `chest_joint_up .. shoulder_up`, abdomen `abdomen_joint_up ..
///     chest_joint_up`, pelvis `crotch_up .. abdomen_joint_up`), `c = (lo + hi) / 2`, `s = (hi -
///     lo) / 2`; the anchor height `u_A = c + anchor_up / 100 * s`; `w(u)` and `d(u)` the host
///     box's half width and half depth at height `u`, linear between its bottom face (the bottom
///     taper, or the top value when 0) at `a.up - half_extents.up` and its top face at `a.up +
///     half_extents.up` (real arithmetic). The right, forward and up references are `w(u_A)`,
///     `d(u_A)` and `s`. The anchor is `(anchor_right / 100 * w(u_A), a.forward + anchor_forward
///     / 100 * d(u_A), u_A)`; the semi-axes are the semi percents of the three references. So
///     the muscles follow both tapers and sit on the joints, not on the telescoped box. A capsule
///     host: as before.
///   ... the search interval `[0, 2 * R + h]` with `R` the largest of a box host's half extents
///     and its two bottom sizes (a capsule's as before).
///   Consequence on the shipped `k_muscle_specs`: every torso muscle's solid has its vertical
///   extent (`center.up ± half_extents.up`) inside its host's joint span within 1 mm.
// muscle.hpp MuscleSpec \brief: "on a torso host the right and forward references are its half
//   width and half depth at the anchor's height, the up reference its joint span (`muscleSolids`)".
```

```cpp
// unbound/modelling/suit/suit_geometry.hpp

/// \brief The hand-over anchor of `p`: `(hip_half_width + max(hip_joint_radius,
///   thigh_radius.start) + inflation + k_stow_gap, k_handover_lead, bodyLandmarks(p).hip_up)`:
///   outside the leg's widest part at the hip (the hip ball or the thigh, whichever is larger)
///   grown by the full `inflation`, plus the gap. ... (rest unchanged)
[[nodiscard]] constexpr FrameOffsetMm derivedHandover(BodyProportions const& p);

/// \brief The swing anchor beside the right hip: `(hip_half_width + max(hip_joint_radius,
///   thigh_radius.start) + inflation + k_stow_gap, 0, bodyLandmarks(p).hip_up)`. ...
[[nodiscard]] constexpr FrameOffsetMm derivedSwing(BodyProportions const& p);

// k_suit_geometries "Proportions": P1 (depth chain), P3 (extension and containment), P5 (side
//   profile on `torsoHalfForwardAt`, pelvis flush with the thigh), P6 (hip ball =
//   thigh_radius.start - 6, hidden), P7 (knee ball = max(thigh end, shin start) + 6), the new
//   rounding half-ups, and across rows P8 (thigh_radius.end over chest.top_half_right largest on
//   the heavy), as stated in Design §Clauses.
```

## Acceptance criteria

- A1. Rows: every field in Design §Rows has its new value. Every other `BodyProportions` field is byte-identical to `main` at the start of step 5, except the compact-pods pack fields pasted in step 6.
- A2. `bodyPartOutsideMm` matches its Doxygen. Every box with `taper_bottom_half_forward` 0 or equal to `half_extents.forward` returns exactly what `main` returns (same code path).
- A3. `buildCoreBody` uses the spans of Design §Torso. `torsoBox` passes `bottom_half_forward`. `buildBody` is still `inflatedPart(part, drawnInflation(...))` part by part.
- A4. P1, P3, P5, P6, P7 per row and P8 across rows are static_asserted; breaking any fails the build (the reviewer checks by reading).
- A5. Side profile, every suit, both layers: the 1.5 mm front and back promise of `buildCoreBody`'s Doxygen holds at every whole millimetre of `[crotch_up + pelvis.rounding, shoulder_up - chest.rounding]`.
- A6. Hidden hip ball, every suit, both layers: every point of the hip-joint sphere is inside the thigh capsule (`bodyPartOutsideMm(thigh, ·) < 0`).
- A7. Muscles: every torso muscle's vertical extent lies inside its host's joint span within 1 mm, on every suit. `undersuitOutsideMm`'s containment and apex contracts still hold (existing tests unchanged).
- A8. `JointLimitsRestTest`, the rest `BodySelfOverlapsTest` and the arms-at-rest `BodyNoClipTest` pass unchanged on every suit from step 5 on.
- A9. After step 7, compact-pods' and short-arm's row assertions, coverage and reproduction tests are asserted exactly as merged, on rows pasted from this body. Every logged family-(c)-(e) case is listed with HEAD and pre-plan values.
- A10. Kernel hash: unchanged by steps 1-4 and 8. Changed in step 5 only through `waist_back`. Every re-pin is its own commit with the reason in its message.
- A11. `tools/run_tests.sh` green; `python3 scripts/unused_deps.py --check` clean; `scripts/dependency-graph.sh --check` clean (no new edge).
- A12. Art, judged on every suit at 720p and 1080p, body mode and mesh mode with `--mesh-armor off`:
  - front: no V edge from hip to crotch and no pale ball at the top of the thigh; the pelvis runs into the thighs;
  - front and side: no horizontal line or groove across the abdomen at either seam;
  - side: one straight front and back line from chest to crotch;
  - the heavy's legs carry its torso (knees and calves visibly heavier than the medium's);
  - in mesh mode the rectus sits below the chest and the glutes on the buttocks.
  - Under the ±89° look no gap opens at either seam (the bend bulge of Out of scope is accepted).

## Test contract

Tests sit beside the code (`body_solid_test.cc`, `body_test.cc`, `suit_geometry_test.cc`, `anatomy_test.cc`, `animation/body_pose_test.cc`); the tester reads headers only.

`bodyPartOutsideMm`, `k_box`:
- Classes:
  - untapered (both tapers 0);
  - right taper only;
  - forward taper narrower at the bottom;
  - forward taper wider at the bottom;
  - both tapers;
  - `rounding == 0`.
- Points, each class:
  - the centre;
  - inside near each face;
  - outside beyond each face, beyond each edge, beyond each corner;
  - on the top and bottom face centres (value 0 within 1e-9);
  - far away.
- Assert for every class:
  - With the forward taper 0 or equal to the top: equality with the documented product formula, tester-computed (within 1e-9).
  - Tapered, outside `P`: the value plus `ρ` equals a brute-force distance to `P`'s boundary (`P` sampled on a 0.25 mm grid of its four folded faces) within 0.3 mm, and is never larger than it by more than 1e-9 (exact, not an estimate).
  - Tapered, inside `P`: the largest signed face-plane distance minus `ρ` (1e-9).
  - Symmetry: the value is unchanged under `r → -r` and `f → -f`.
  - 1-Lipschitz: `|v(p) - v(q)| <= |p - q| + 1e-9` on random pairs.
  - `inflatedPart(part, δ)` lowers every outside value by `δ` (within 1e-9), for a tapered box too.
- Precondition: `rounding >= bottom_f` is unspecified; not tested.

`torsoHalfForwardAt(p, up)`:
- Classes: `up` below `u0`, at `u0`, between, at `u1`, above `u1`; rising (`f1 > f0`), flat (`f1 == f0`) and falling (`f1 < f0`) hand-made proportions; truncation (a value where `(f1 - f0)(up - u0)` does not divide).
- Assert the formula, the clamping, the bounds and, for `f1 >= f0`, monotonicity. Changing a field the formula does not read (`stature`, `abdomen.*`) leaves the value unchanged.
- `u0 >= u1` violates the precondition; not tested.

`bodyLandmarks`: `waist_back` equals its expression on the three rows and on a hand-made one; `backpack_forward` and `backpack_rear` follow by their documented expressions.

`inflatedPart`: a box with positive `taper_bottom_half_forward` grows it by `delta`; 0 stays 0.

`buildCoreBody` / `suitCoreBody` / `suitBody`:
- Spans: the abdomen's top face at `chest_joint_up + chest.rounding + abdomen.rounding`, the pelvis's at `abdomen_joint_up + abdomen.rounding + pelvis.rounding`, bottoms unchanged (`a.up ± half_extents.up`, within the documented `+1`). `taper_bottom_half_forward` equals the block's `bottom_half_forward`.
- Side profile (A5): every suit, both layers, every whole mm of the documented range, front and back, the inside/outside probes at ±1.5 mm. This must fail on `main` (groove and depth step).
- Hidden hip ball (A6): 26 unit directions times the hip radius from the hip centre, inside the thigh, both layers, both sides.
- Unchanged: every non-torso part equals its documented formula from the row (relations, not literals).

Table relations, per `suitGeometry(t).body_proportions`:
- P1 depth chain with its two equalities;
- P3 (containment as cross products);
- P5 on `torsoHalfForwardAt`, and `pelvis.bottom_half_forward == thigh_radius.start`;
- P6, P7;
- across suits P8;
- the silhouette still meets `silhouetteTarget`.
- Do not pin the row numbers.

`muscleSolids`:
- For each torso muscle on each suit: the solid's centre `up` equals `c + anchor_up / 100 * s` within 0.5 mm when the seat is horizontal (`k_out`, `k_in`, `k_front`, `k_back`). Its vertical extent lies in `[lo - 1, hi + 1]`.
- A `k_out` muscle's right semi-axis equals `semi_right % · w(u_A)` within 0.5 mm, with `w` per the doc. A `k_front` or `k_back` muscle's forward semi-axis likewise with `d`.
- Capsule-host muscles are unchanged in behaviour: their existing tests stay.

`derivedHandover`, `derivedSwing`:
- Classes: a hand-made row with `hip_joint_radius > thigh_radius.start` and one with it smaller.
- Assert the `max` and the rest of the expression. On every shipped row the anchor lies outside the drawn thigh and hip ball (`bodyPartOutsideMm > 0`).

`BodyPartPose`: a posed torso box carries the part's `taper_bottom_half_forward` as a length; `posedBodyPartOutsideMm` at the rest pose equals `bodyPartOutsideMm` of the rest part (existing pattern).

Smoke (`tests/render_sim/mannequin_step_world_test.cc`, the file PLAN-body-proportions extended):
- Step a standing heavy and a light agent through `stepWorld` for one second at view pitch −89°, then at +89°.
- Build the body-mode and the mesh-mode draws through the app path.
- Assert:
  - every torso and leg part is present with a non-empty mesh;
  - on the posed core body (`posedBodyPartOutsideMm`) the hip-joint sphere's 26 surface probes are inside the posed thigh;
  - the posed abdomen's front point at its joint-span centre is inside the union of the posed torso blocks.

Must not be tested:
- the row numbers (95, 108, 96, …), the line anchors, the depth values;
- the old body values, muscle positions as numbers, mesh triangle counts;
- the measured width lips and the bend bulge;
- the pasted search rows beyond their own plans' tests;
- anything in `detail::`.

## Playtest steps

Run from the repo root after `bazel build //...`. Pictures go to `/tmp/unbound_sv/body-flow/`.

1. Lineup and undersuit:
   - `tools/scene_viewer/scenes/mannequin_a_lineup.sh /tmp/unbound_sv/body-flow/lineup`
   - `tools/scene_viewer/scenes/anatomy_a_undersuit.sh /tmp/unbound_sv/body-flow/undersuit`
   - Look at `front_*`, `side_*` and `back_*` at 1280×720 and 1920×1080.
   - Correct: the pelvis is the lower torso running into the thighs, with no pale balls at the hips. The front of the torso is one plane down to the crotch. The heavy's knees and calves are thick.
   - Wrong: a V-shaped flat panel standing in front of the thighs; pale rings at the hip; a horizontal line or groove under the chest or above the hips.
   - Over-corrected: a wasp waist in the side view, a belly sticking out under the chest, the heavy's legs as wide as its hips, flat buttocks in mesh mode.
2. Per suit, close and pitched. For `<suit>` in light, medium, heavy; `<cam>` in front, side, back; `<pitch>` in −89, 0, 89; `<model>` in body, mesh:
   `bazel run //tools/scene_viewer -- --out /tmp/unbound_sv/body-flow/<model>_<suit>_<cam>_<pitch> --map $PWD/bazel-bin/maps/rolling_hills_1600x1600.fpsmap --suit <suit> --camera <cam> --distance 3000 --suit-model <model> --mesh-armor off --do 0:look:0,<pitch>@0 --at 500`
   - Correct at ±89: the abdomen slides into the chest and the pelvis; no slit opens front or back. A soft fold at the belly when bent down is accepted.
   - Wrong: a dark gap at either seam; the pelvis's top corner poking out of the back.
3. Pods and arm on the new body: re-run compact-pods' `thruster_orbs_{a_fields,b_close,c_pack}.sh` and short-arm's five scripts into `/tmp/unbound_sv/body-flow/pods/` and `/arm/`. Judge them by those plans' Playtest steps; nothing new is expected.
4. In game: `./play --host`, graphics `suit_model` = body, then mesh. Third person (`Z`), orbit your own suit standing, walking and skiing, and look fully down and up.
   - Correct: no seam line or gap at the waist in motion.
   - Wrong: a flicker or ledge where the pelvis meets the thighs.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own. The plan cannot run in parallel with any plan touching `unbound/modelling/suit/`, `src/unbound/animation/{arm_*,body_*,joint_limit*,thruster_*}`, `src/unbound/render/{mannequin_mesh,anatomy_mesh,suit_mesh}*`, `tools/thruster_layout/` or `tools/arm_layout/`.

0. **Preconditions.** The four segment plans are on `main`. Note the current kernel hash.
1. **Solid (no behaviour change).** `BodyPart::taper_bottom_half_forward`, `inflatedPart`, `bodyPartOutsideMm` polytope path with fast path, `BodyPartPose` field and copy, the bound helpers' `max` (seven call sites plus `horizontalExtent`), `mannequinCellMm`. Tests on hand-made boxes. Every shipped box is untapered in depth: the hash and all meshes are identical.
2. **Torso data (no behaviour change).** `TorsoBlock::bottom_half_forward` (rows leave it 0), `torsoBox` pass-through, `torsoHalfForwardAt` with tests. The hash is unchanged.
3. **Muscle rule.** B4 in `muscleSolids` and the docs. Mesh-mode muscles move, but no row and no sim value changes. Add the A7 tests.
4. **Anchors.** E6 in `derivedHandover` and `derivedSwing`, with tests. Values are unchanged on today's rows, because the hip ball is still the larger. The hash is unchanged.
5. **Body.**
   - New rows (Design §Rows) and the E1 spans in one commit: the extended spans need the depth chain, and the depths without the spans leave the seam grooves.
   - P1/P3/P5-P8 and the new rounding half-ups. `waist_back` per E3. The docs (`buildCoreBody`, `torsoBox`, `TorsoBlock`, `bodyLandmarks`, Proportions, Sources).
   - Replace literal-pinning tests with their relations. Log families (a)-(e) per Design §Keeping the suite green, each listed.
   - Add A5, A6 and the table tests. The joint-limit tables regenerate.
   - A hash change: its own commit per A10.
   - Green.
6. **Pod re-search.** `bazel run //tools/thruster_layout:search -- --suit light|medium|heavy --verbose`; paste orbs, the pack bottom fields and `k_thruster_mount_rows`; restore family (a) to asserted; re-pin per compact-pods E1 if needed. Keep the outputs for the report. Green.
7. **Arm re-search.** Per PLAN-high-base-short-arm step 5: light, rebuild, medium, rebuild, heavy, pasting each. Restore family (b) and (c) to their merged state. Run the `manual` all-suit reproduction and shortest test once and report it. Re-pin in its own commit if the sim changed. The arm search's runtime is unconstrained; run it in the background. Green.
8. **Smoke and pictures.** The smoke scenario. Playtest steps 1-3 into `/tmp/unbound_sv/body-flow/` for the art critic (720p and 1080p).

Fallback if A8 fails on the heavy at step 5: lower `thigh_radius.end` and `shin_radius.start` together in 5 mm steps, down to 80. Keep P7 by moving `knee_joint_radius` with them and keep P8. If that does not restore A8, stop (condition 2). Report every step taken.

Stop conditions (stop, commit the WIP on the branch, report to the orchestrator):
1. Step 6 ends with `excess > 0` or `mount_hits > 0` on some suit, or coverage fails (compact-pods stops 1-3 on the new body). Report as that plan asks.
2. A8 fails and the fallback does not restore it, or it fails on the light or medium.
3. Step 7: `searchArmLayout(suit).found == false`, or no admissible root (short-arm stops 1-2).
4. The kernel hash changes in steps 1-4 or 8, or in step 5 for a reason other than the pack.
5. A test outside families (a)-(e) fails because of the body, not a stale literal: look-pitch's eye and view-ray promises, gun clearance, body-motion promises, thruster fields, net, replay.

## Out of scope / follow-ups

- PLAN-armor-refit: torso rings and plates on the tapered depth; family (e) cases.
- Width continuity at the seams (lips, waist-to-hip pinch) if the art critic flags them.
- The helmet's eyes back to the V forms and the heavy's third eye (O2), the heavy's neck and hands (O2).
- Light and medium legs, if the heavy's change makes them read thin by comparison.

## Open questions

None. (Developer decisions 2026-10-06: B1 depth taper with a hidden hip ball; B2 one straight side profile; B3 heavy knee and calf only; B4 one muscle rule for every torso host; B5 re-run both searches.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (`torsoHalfForwardAt`, `bodyPartOutsideMm`).
- [x] Every number has a source:
  - developer: B1 hip ball −6, B2 the line, B3 the heavy leg values;
  - derived: the depth rows from the line (E2), heavy pelvis bottom 65 from P2;
  - engineering: the 1.5 mm and 0.3 mm test tolerances, the fallback steps.
- [x] No new dependency edge: everything sits in `//unbound/modelling:suit`, `animation`, `render` targets that already depend on it.
- [x] Simulation invariants hold: `stepWorld` stays pure. The sim changes only through `waist_back` (step 5) and the pasted rows (steps 6-7), each with its own re-pin commit.
- [x] Acceptance criteria and test contract cover every "In" line: S1 A2; S2 A3, A5; S3 A3, A5; S4 A1, A6; S5 A4; S6 A7; S7 tests; S8 A9, A10.
- [x] Open questions empty.
