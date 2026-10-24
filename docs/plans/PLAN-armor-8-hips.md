# PLAN-armor-8-hips: the medium's cascade continued to the crotch, a chevron tasset on each hip, chevron plates on the thighs

Status: in-progress (parked: one art blocker for the developer, branch worktree-agent-a4edd10eb200d69db)
Pair: normal (three new armour pieces on the shared seating and grid rules; one layout extension; presentation only)
Backlog source:
- docs/backlog/consolidate-armor-chapter.md, §2's carried-over decisions:
  - R1': "no hip ring; pelvis mail laps the thighs like a tasset";
  - R2': "one chevron stack from neck to crotch on uncut mail, a few mm proud; clipping when bent accepted".
- Settled in planning:
  - "Thigh hex plates" and "Pelvis tasset" for the medium (inherited by the heavy), with the developer's correction "not hex plates but chevron-ones, we do not use hex plates for DEEP";
  - "Light thigh: none".
Concept sources:
- `docs/art/deep-core-armor-design-language.md` §3.3: "Chest: a cascade of downward-pointing chevron plates running from sternum to abdomen"; "Limbs: elongated ... plates overlapping along the thighs and shins" (as chevrons, per the developer); "Joints: ... The dark undersuit shows at elbows, knees, hips, and waist."
- `docs/art/deep/deep_medium_suit_draft.png`: the medium's thighs carry large overlapping plates on the front and outer side.
- `guidance/unbound - armors - public summary.csv` row `,differences,"silhouette of light/medium/heavy armor is distinct, ..."`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The medium's (and so the heavy's) chevron line runs from the neck to the crotch, its hips carry a chevron tasset on each side, and its thighs carry three lapping chevron plates on the front and outer side, as in the draft.
The light keeps bare thighs and hips.
The waist and the hip joints stay dark undersuit.

## Scope

- In:
  - `k_pelvis` armour (today always empty):
    - with `pelvis_chevrons > 0`, the front cascade's continuation;
    - with `hip_tasset_chevrons > 0`, one chevron stack per side on the pelvis's outer side.
  - `k_thigh` armour (today empty): with `thigh_chevrons > 0`, the front-outer chevron stack.
  - `ArmorLayout`: `+ pelvis_chevrons` (0 / 2 / 2), `+ hip_tasset_chevrons` (0 / 2 / 2), `+ thigh_chevrons` (0 / 3 / 3). Validity: each `<= 4`. `armorLayoutExtends` compares all three.
  - `armorReach` for `k_pelvis` and `k_thigh`.
- Out:
  - A hip ring (decision R1').
  - Heavy thigh shells: the design doc's "thighs optional", left out.
  - The knee joint ball.
  - Butt and back-of-thigh plates: the mains' columns run behind the legs.

## Current state

- After PLAN-armor-6 and -7:
  - `surfaceHit`, the cast-and-offset grid rule (`k_plate_seat_gap`), the chevron grid (2 rows x `2K + 1` columns, top row lifted `2t`, lips `k_emissive` except the first, `k_chevron_lip_share`);
  - the abdomen cascade (4 chevrons, on the core abdomen, down to `t` above its bottom face);
  - the shin stack rule;
  - every armour piece's clearance clause (firable columns, stows, cavities).
- `buildSuitMeshes`' `k_pelvis` and `k_thigh` armour are empty (since PLAN-armor-2 their mail is the shader pattern).
- Parts: `k_pelvis` rides the pelvis bone, a box tapering to the crotch (medium: top half width 140, bottom 55 under `anatomyHost`'s `min(bottom, hip_half_width)`, depth 102 to 86, rounding 45, from `crotch_up` 940 to `abdomen_joint_up` 1181, plus its telescoped top). `k_thigh` rides the thigh bone, conic (86 to 62 on the medium). `k_hip_joint` rides the thigh bone and is drawn as thick as the thigh.
- The mains fire down and back behind the hips; the heavy's waist orbs fire down beside the hips, their column clearing the drawn pelvis side by margin plus slack (`thruster_placement.hpp`, `k_waist`).
- STATUS: the mesh-mode bullet. PLAYTEST P-REN-03 (waist and hips), P-REN-05.

## Design

Notation as PLAN-armor-6 and -7 (`t`, `g_s`, `K`, casts in the body frame on core parts, results in the bone rest frame; `x` right, `y` up, `z` forward).

### Pelvis front cascade (`pelvis_chevrons > 0`)

On the core pelvis part `P_v` (centre `c`, half height `hy`, top and bottom half widths `hx`, `hx_b` as `anatomyHost` gives them):
- `n = pelvis_chevrons` chevrons by PLAN-armor-6's cascade rule (pitch, height, lap, drop slope) over `[top, bottom] = [hy - t, -hy + 2t]` relative to `c`;
- spans linear from `abdomen_bottom_span_percent / 100` (`k = 0`, continuing the abdomen's last span) to `k_pelvis_bottom_span` (`k = n - 1`);
- front casts onto `{P_v}`, row offsets `g_s + 2t` (row 0) and `g_s`;
- lips `k_emissive` for every chevron: each laps under the abdomen's last chevron, so even the first one's top edge is a visible step.

`k_pelvis_bottom_span = 0.35` (engineering: the stack narrows toward the crotch).

### Hip tasset (`hip_tasset_chevrons > 0`), per side

Outer direction `o = unit(+right)`, across `w = forward`, along `-up`. `m = hip_tasset_chevrons` down-pointing chevrons over `[y_0, y_1] = [c.y + hy - t, crotch_up + k_tasset_below_crotch_mm]` (heights in the body frame). It follows the shin's stack rule, pointing down:
- `l = (y_0 - y_1) / (3/2 + (m - 1) 2/3)`;
- chevron `k` has its ends at `y_0 - k 2l/3`, its point `l / 2` lower, and is `l` tall.

Grid per chevron, 2 rows x `2K + 1` columns:
- column `j` at across `z_j = c.z + k_tasset_half_depth_share hz(y) (j - K) / K`;
- row 0 the top edge at `y_0 - k 2l/3 - (l / 2)(1 - |j - K| / K)`, row 1 `l` lower;
- each cast from `(σ 1000, z_j, y)` along `-σ o`, onto `{P_v, hip joint, thigh}` (core parts of that side: the tasset rides over the hip ball and the thigh's top);
- offsets `g_s + 2t` and `g_s`; thickness `t`; lips `k_emissive` for `k > 0`.

Numbers (engineering):
- `k_tasset_below_crotch_mm = 60`: the tasset laps the thigh's top, as R1' asks.
- `k_tasset_half_depth_share = 0.7`.

The tasset rides the pelvis bone, so a thigh swung far forward or out passes under it. That clipping is accepted (R2').

### Thigh chevrons (`thigh_chevrons > 0`)

On the core thigh part `T` (`a` hip, `b` knee, `L`, `u`, conic `r(x)`):
- centre direction `d = unit(forward + k_thigh_plate_outward right)` made orthogonal to `u`, across `w = cross(u, d)` normalised;
- `m = thigh_chevrons` down-pointing chevrons over `[x_0, x_1] = [k_thigh_plates_from L, L - min(r(L) k_band_end_inset_share, L / 3)]`, by the same down-pointing stack rule as the tasset (along `u`);
- grid per chevron: column `j` at angle `φ_j = k_thigh_chevron_half_arc (j - K) / K` from `d` toward `w`, cast from the axis point plus `1000 (cos φ_j d + sin φ_j w)` toward the axis onto `{T}`;
- rows and offsets as the upper arm's (PLAN-armor-7); lips `k_emissive` for `k > 0`.

Numbers (engineering):
- `k_thigh_plates_from = 0.25`: below the tasset's lap.
- `k_thigh_plate_outward = 0.6`: the plates centre on the front-outer side, as in the draft.
- `k_thigh_chevron_half_arc = 0.4 pi`.

### Layout and reach

- `ArmorLayout`: `+ U8 pelvis_chevrons (0, 2, 2)`, `+ U8 hip_tasset_chevrons (0, 2, 2)`, `+ U8 thigh_chevrons (0, 3, 3)`. Validity: each `<= 4`; `pelvis_chevrons > 0` only with `abdomen_chevrons > 0` (it continues that cascade). `armorLayoutExtends`: each not smaller.
- `armorReach`: `k_pelvis = (pelvis_chevrons > 0 || hip_tasset_chevrons > 0) ? g_s + 3t : 0`; `k_thigh = thigh_chevrons > 0 ? g_s + 3t : 0`.
- Envelope: the tasset's casts land on the hip joint and the thigh as well. `k_pelvis`' armour is measured against the union of the core pelvis and that side's hip joint and thigh parts, which the clause states.

### Clearances (contract, tested)

As the earlier region plans, for the `k_pelvis` and `k_thigh` armour at rest: outside every firable column and orb cavity, and at least `k_stow_gap - 1 mm` from every stow solid.
By the numbers:
- the heavy's tasset stands `g_s + 3t - inflation / 2 = 1 mm` past the drawn hip, inside the waist column's margin plus slack (10 mm);
- the medium has no waist orb, and its mains fire behind the legs.

A violation is a plan defect: stop and report.

### Public API sketch

```cpp
// unbound/modelling/suit/armor.hpp
///   `pelvis_chevrons`: the front cascade's continuation on the pelvis, to the crotch;
///   `hip_tasset_chevrons`: the chevron stack on each hip's outer side; `thigh_chevrons`: the
///   chevron stack on each thigh's front-outer side.
//    ArmorLayout: + U8 pelvis_chevrons (0, 2, 2); + U8 hip_tasset_chevrons (0, 2, 2);
//                 + U8 thigh_chevrons (0, 3, 3).
// armorLayoutValid: + each <= 4; + `pelvis_chevrons == 0 || abdomen_chevrons > 0`.
// armorLayoutExtends: + the three counts not smaller.
// armorReach: + k_pelvis, k_thigh as Design.

// src/unbound/render/suit_mesh.hpp, buildSuitMeshes' \detail:
//   - `k_pelvis`: armour empty exactly when `pelvis_chevrons == 0 && hip_tasset_chevrons == 0`,
//     else the cascade, then the right part's tasset (a centre part: the pelvis carries both
//     sides' tassets, the left the right's mirrored in `x`, in that order), as Design;
//   - `k_thigh`: armour empty exactly when `thigh_chevrons == 0`, else the stack as Design;
//   - the envelope sentence for `k_pelvis` (the union) and the clearance clause.
```

## Acceptance criteria

1. The medium and heavy show one chevron line from the neck to the crotch (chest, abdomen, pelvis); a chevron tasset on each hip lapping the thigh's top; three chevrons on each thigh's front-outer side. The light shows none of these.
2. The pelvis carries both tassets, mirror-symmetric about the body's mid plane.
3. Every cast hits; rows lie at their documented offsets.
4. The clearance clause holds for every suit.
5. `armorLayoutExtends` holds for both pairs with the new fields; validity rejects `pelvis_chevrons > 0` without abdomen chevrons.
6. Kernel hash unchanged; all gates green.

## Test contract

`buildSuitMeshes`:
- per suit, piece counts by the layout fields;
- cast and offset relations at the grid points;
- the lap relation of each stack and of the pelvis' first chevron under the abdomen's last (the pelvis chevron's top row, moved to the body frame, lies outside the abdomen's last chevron's lower row where they overlap in `x`);
- the tassets' mirror symmetry within the pelvis mesh;
- left thigh = mirrored right thigh;
- the lip tones;
- criterion 4;
- the vertex cap;
- determinism;
- the envelope with the new `armorReach` and the pelvis union.

`armorLayoutValid` / `armorLayoutExtends` / `armorReach`: the new fields and formulas, the new validity clause, one false case per comparison.

Smoke: `tests/render_sim/suit_mesh_step_world_test.cc`'s posed envelope; `scene_viewer_smoke_test`.

Do not test: the shares as literals; the look; clipping under strong thigh swing (accepted).

## Playtest steps

P-REN-03 (waist and hips) and P-REN-05 (plates). Per suit, `--suit-model mesh --weapons melee,none,none,none,none,none --at 100 --size 1280x720`:
- `--camera front --distance 2500`;
- `--camera side --distance 2500`;
- `--camera free --camera-frame body --camera-at 900,900,1000 --look-at 100,0,900` (hip three-quarter);
- running: `tools/scene_viewer/scenes/deep_plates_c_medium_motion.sh` (existing, `move:f`).
- Correct:
  - on the medium and heavy the chevron line runs on down to the crotch;
  - the hips carry two-chevron tassets over the hip balls;
  - the thighs carry three lapping chevrons on the front-outer side;
  - the light's legs stay bare;
  - while running, thighs swing under the tassets with brief clipping at most.
- Wrong: plates on the back of the thighs; a ring round the hips; a tasset in a flame (heavy waist orbs, `--do "jet:800@0"`); plates floating off the thigh.
- Over-corrected: the hips armoured so heavily that the waist joint no longer shows; thigh plates wrapping all round.

## Sequencing

1. `armor.hpp`: the fields, validity, extends, reach. One commit.
2. `suit_mesh`: the three pieces, Doxygen, tests. One commit; the visible change.
3. Tester pass.

It runs after PLAN-armor-7-arms (shared files). PLAN-armor-9-heavy-head follows it.

Hand-over notes for the orchestrator: P-REN-03 and P-REN-05 texts updated; MAP unchanged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (decisions R1' and R2'; the developer's chevron rule; engineering shares named).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; hash pinned unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
