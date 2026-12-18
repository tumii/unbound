# PLAN-female-deep-armour: DEEP's scale plates over the female body

Status: ready
Pair: art-ultra (judged by how the female DEEP chest and hips read; one module, no sim, wire or threading change)
Backlog source: none; the developer's request of 26-12-17, quoted in `docs/plans/PLAN-RUNWAY-female.md` (FB-6).
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female` with `PLAN-female-merc-armour` (FB-5) merged. This plan edits the same files and must not run in parallel with FB-5 or FB-7.

## Goal

A female agent of the DEEP faction (team 2) in `suit_model = mesh` wears scale plates fitted to her body:
- the breastplate, the chevron cascade and the heavy's chest shell follow both breasts;
- the pelvis cascade and the hip tassets sit over her round seat and hip flare;
- every other plate sits on her slimmer limbs.

## Scope

- In:
  - The female `k_scale_plates` branch of `buildSuitMeshes(suit, gender, style, quality, pack)`: every part on the female bodies; the female chest (a refined breastplate, cascade and shell cast onto chest and breasts); the pelvis cascade and tassets cast onto the female seat.
  - `buildSuitMeshUpload`: the female DEEP table from the overload with `SuitPackBuild::k_skipped`.
  - The scene script `tools/scene_viewer/scenes/female_c_deep_armour.sh`.
- Out:
  - CORE (FB-7).
  - The DEEP shoulder, forearm and boot shapes: they take the female parts through the male rules and need no new code.
  - Narrower female tassets. The female tassets flare out as a short skirt; see Design.

## Current state (after FB-5)

- `src/unbound/render/suit_mesh.hpp` (`:suit_mesh`, 47 dependents):
  - `SuitPackBuild`;
  - `buildSuitMeshes(suit, gender, style, quality, pack)`, whose female branch for `style.armour != k_faceted_plates` returns the male armour and shell with the female anatomy bases;
  - the DEEP chest clause (6 rows × 7 columns breastplate `y_i = (hy - rho/4) - ((hy - rho/4) - (-hy + rho)) i / 5`, `x = (-1 + j/3) 0.85 hx(y_i)`, `36 * 5 * 6` vertices; cascade; heavy shell 5 × 9) at lines ~515–556;
  - the pelvis cascade and tasset clauses at lines ~574–640;
  - the envelope clause with `k_tasset_overhang_mm` (50) at lines ~355–372;
  - torso clearance with `k_tasset_column_overlap_mm` (8) at lines ~563–572.
- `src/unbound/render/suit_mesh.cpp`:
  - `CastFrame {parts, joint, seat_of, hip_join, gender, bust_of}` and `seat()` with the bust and the female seat (FB-5).
  - `breastplate(frame, box, thickness)` (line ~525) loops `k_breastplate_rows` × `k_breastplate_cols`.
  - `seatedCascade` (~606), `chestShell(frame, box, thickness)` (~702), `chestArmour(part, joint, layout)` (~738, public, frame `{parts, joint}`), `hipTasset` (~831).
  - `pelvisArmour(suit, pelvis, joint, abdomen, abdomen_joint, hip_parts, layout)` (~936): the cascade frame is `{parts, joint, seat_of = suit}`, the tasset frame `{tasset_parts, joint, seat_of = suit, hip_join = true}`.
  - `partMesh` (~1451): `k_chest` calls `chestArmour`, `k_pelvis` calls `pelvisArmour`.
- `renderer3d_impl.cpp` `buildSuitMeshUpload`, female pass:
  - faceted: the overload with `k_skipped`;
  - scale plates: `anatomyBaseMeshes(suit, k_female, style)` only;
  - grown: male indices.

## Design

Probes `female-merc-2` (chest, pelvis) and `female-merc-3` (tassets) at BASE `d51ba3426` carried this code. Their renders show the DEEP chest plates and chevrons following the breasts on all three suits, the heavy's shell included.

**Female `k_scale_plates` branch.** As FB-5's faceted branch: the parts of `genderCoreBody(suit, k_female)` and `genderBody(suit, k_female)`, `context.gender = k_female`, the female anatomy bases. With that:
- `k_chest`: `deepFemaleChestArmour(part, joint, layout, suit)` (new, internal).
  - Frame `{parts = {chest}, joint, bust_of = suit}`, so every cast lands on the chest smoothly joined with both breasts (`smin` by `bustBlendMm`).
  - The breastplate refined once: `breastplate(frame, box, t, 2 k_breastplate_rows - 1, 2 k_breastplate_cols - 1)`, i.e. 11 rows × 13 columns. `breastplate` gains `rows` and `cols` parameters, with today's constants as defaults.
  - Then the male cascade and, with `layout.chest_shell`, `chestShell`, both with this frame.
  - The refinement lets the plate follow the breasts' curvature: with 6 × 7 points, about 23–34 mm apart, the plate would cut across them.
- `k_pelvis`: `pelvisArmour` gains a `Gender gender` parameter and passes it into both frames. So the cascade casts onto `femaleSeatOutsideMm`, and the tassets onto `0.5 femaleSeatJoinOutsideMm` (`seat()` from FB-5).
  - The tasset floor's `B` and `T` are the female hip ball and thigh (`context.hip_parts` from the female body).
- Every other part takes its female core part through the male rules.

**The female tassets (decided by the fixed rule of probe `female-merc-3`).** Two variants were measured on the female body:
- the tassets cast onto the female seat: they lie on the hip flare;
- the tassets cast onto the male seat: the flare pokes 9.19 / 14.09 mm through them (medium / heavy).

The rule took the female seat, accepting its column overlap while it stays ≤ `k_female_seat_column_overlap_mm` (27):
- measured non-main column depth 18.90 / 25.47 mm (male 4.30 on the heavy; the male limit `k_tasset_column_overlap_mm` is 8);
- they flare out:
  - the outermost tasset point is at 319.9 / 349.9 mm against the male 242.7 / 268.7;
  - the tassets lie up to 54.03 / 32.06 mm past `armorReach + k_tasset_overhang_mm` of the female pelvis solid (male −10.28 / −20.30).
- The rigid plate runs straight down from the widest point of the hip, so it stands off the slimmer thigh like a short skirt.
- That is the accepted look of this plan; a narrower tasset is a follow-up.

**Measured on the female DEEP armour** (`probes/female-merc-2/output.txt`, `probes/female-merc-3/output.txt`, at the vertices; values are light / medium / heavy, and only the medium and heavy have pelvis, abdomen and thigh armour):

| measurement | female | male |
|---|---|---|
| chest, envelope: worst excess past `armorReach(A, k_chest)` (7 / 37 / 60 mm) of the core chest smoothly joined with the breasts | 0.01 / 0.01 / −2.10 | 0.01 / 0.01 / −0.33 |
| chest, exhaust columns (depth) | ≤ −34.09 | — |
| chest, stows (margin) | ≥ 237.15 | — |
| chest, orbs (margin) | ≥ 266.96 | — |
| chest armour vertices | 4320 / 7200 / 10656 | 1080 / 3960 / 7416 |
| abdomen, upper arm, envelope excess | ≤ 0.01 | — |
| thigh, envelope excess | −0.93 / −0.99 (medium / heavy) | — |
| abdomen, upper arm, thigh, exhaust columns (depth) | ≤ −19.61 | — |
| abdomen, upper arm, thigh, stows and orbs (margin) | ≥ 108.96 | — |
| pelvis cascade, envelope excess | −0.78 / −0.80 (medium / heavy) | — |
| pelvis cascade, exhaust columns (depth) | −105.24 / −89.89 | — |
| tassets, distance outside `femaleSeatOutsideMm` | ≥ 0.65 / 0.77 | — |
| pelvis armour, stows (margin) | ≥ 117.42 / 120.59 | — |
| pelvis armour, orbs (margin) | ≥ 123.75 / 118.16 | — |

**Renderer.** The FB-5 female-pass condition widens from `armour == k_faceted_plates` to `armour != k_grown_muscle`, and the `anatomyBaseMeshes` path goes away. Update the doc comment.
- Start-up (`probes/female-merc-5`, `-c opt`): the female DEEP build without the pack takes 139 / 155 / 126 ms.
- The `anatomyBaseMeshes` call it replaces took 139 / 180 / 143 ms (`probes/female-merc-4`), so start-up stays about the same.

**Scene `female_c_deep_armour.sh`.**
- As FB-5's `female_b_merc_armour.sh`, on team 2; default `out` `/tmp/unbound_sv/female/female_c_deep_armour`; `stowed_side` with `armour_core_a_views.sh`'s loadouts.
- Correct:
  - on every suit, the breastplate and chevrons curve over both breasts with a visible valley between them; no undersuit shows through the plates;
  - on the heavy, the curved chest shell sits over the breasts;
  - on medium and heavy, the hip tassets hang from the widest point of the hips and flare out like a short skirt (accepted);
  - the pelvis cascade sits over the round seat.
- Wrong:
  - a breast poking through a plate;
  - a flat plate cutting across the breasts;
  - a tasset floating off the hip at its top edge;
  - a plate through a stowed gun or an orb.

### Public API sketch

No new function. `breastplate` and `pelvisArmour` are internal. The overload's `\brief` (FB-5) gains a female `k_scale_plates` clause, and its non-faceted clause narrows to `k_grown_muscle`:

```cpp
///   - `Gender::k_female`, `k_scale_plates`: the scale-plate clauses of `buildSuitMeshes(suit,
///     style, quality)` on `genderCoreBody(suit, k_female)` and `genderBody(suit, k_female)`
///     (reach still `armorReach(armorLayout(suit), kind)`), except:
///     - the base of every anatomy part is `anatomyBaseMeshes(suit, Gender::k_female, style)[i]`;
///     - armour and shell are non-empty on exactly the parts where the male's are;
///     - `k_chest`: every cast (breastplate, cascade, shell) lands on `smin(bodyPartOutsideMm(core
///       chest, ·), eggFormOutsideMm(bustForm(suit), ·), bustBlendMm(suit))`; the breastplate has
///       11 rows x 13 columns, row `i` at `y_i = (hy - rho / 4) - ((hy - rho / 4) - (-hy + rho)) i
///       / 10`, column `j` at `x = (-1 + j / 6) 0.85 hx(y_i)` (`36 * 10 * 12` vertices); the
///       shell's clause "over every chest chevron point the shell's body-side surface stands at
///       least `k_shell_gap - 1 mm` higher" is not promised (not measured on the female);
///     - `k_pelvis`: the cascade casts onto the core pelvis and `femaleSeatOutsideMm(suit, ·)`, the
///       tassets' floor casts onto `{P_v, B, T}` (the female hip ball and thigh) and the solid of
///       `femaleSeatJoinOutsideMm(suit, ·)`; no pelvis armour vertex lies deeper than
///       `k_suit_mesh_envelope_tolerance_mm` inside `femaleSeatOutsideMm`;
///     - envelope: the male clause on the female solids, the chest's solid the core chest smoothly
///       joined with both breasts (`smin` by `bustBlendMm(suit)`), the pelvis' with
///       `femaleSeatJoinOutsideMm` in place of `seatJoinOutsideMm`, and the hip tassets within
///       `armorReach(A, k_pelvis) + k_tasset_overhang_mm + 55 mm` of it at rest (measured 54.03
///       mm, medium: the tassets hang straight from the flare);
///     - clearance: the torso clearance clause, with a hip tasset vertex at most
///       `k_female_seat_column_overlap_mm` inside one checked column (measured 25.47 mm, heavy).
///   - `Gender::k_female`, `k_grown_muscle`: the male result with the female anatomy bases (the
///     male skin, so equal to the male result).
```

### Blast radius

| target | dependents | change |
|---|---|---|
| `//src/unbound/render:suit_mesh` (`suit_mesh.hpp`) | 47 | doc comment only |
| `//src/unbound/render:backend_3d` | 17 | one condition in the female pass |

Files:
- `src/unbound/render/suit_mesh.hpp` and `suit_mesh.cpp`;
- `src/unbound/render/renderer3d_impl.cpp`;
- `tools/scene_viewer/scenes/female_c_deep_armour.sh` (new).

Four files, one module plus a scene. No BUILD or dependency-rule change.

### Derived data

- None in the sim. The male meshes are bit-identical. Start-up is unchanged within about 40 ms.
- `docs/status/presentation.md` line 20 (DEEP leaves "the male chest and pelvis armour still cover the forms"): the orchestrator updates it at merge.
- The planner updates P-REN-149's "Known and accepted" list in the runway.

## Acceptance criteria

1. Male equality and the female MERC and CORE results are unchanged (test).
2. Female DEEP on every suit:
   - armour and shell are on the male's parts;
   - the light's chest armour has `36 * 10 * 12` vertices;
   - the chest armour is mirror-symmetric;
   - the envelope and clearance clauses hold as stated (test).
3. A female DEEP agent draws the female plates and a male one the unchanged male plates. The art critic judges `female_c_deep_armour.sh`.
4. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

Same file choice and quality rule as FB-5.

**`buildSuitMeshes(suit, Gender::k_female, DEEP style, quality, pack)`**, every suit:
- Parts: `armor` non-empty exactly where the male build's is, and `shell` likewise.
- Bases: anatomy parts equal `anatomyBaseMeshes(suit, Gender::k_female, style)[i]`.
- Chest:
  - vertex count `36 * 10 * 12` on the light (breastplate alone, `A.chest_chevrons == 0` and no shell there);
  - mirror symmetry of the chest armour (each vertex's `(-x, y, z)` twin within 0.01 mm).
- Envelope, at rest, body frame:
  - every chest armour vertex lies within `armorReach(A, k_chest) + k_suit_mesh_envelope_tolerance_mm` of the chest-and-breasts solid;
  - abdomen, upper arm and thigh: of their female core parts;
  - every pelvis armour vertex that is not a tasset: within `armorReach(A, k_pelvis) + tolerance` of the female pelvis solid (core pelvis, both female hip balls with radius `⌊min(r, r_thigh)⌋`, both female core thighs, and `femaleSeatJoinOutsideMm`);
  - every tasset vertex within that `+ k_tasset_overhang_mm + 55 mm`. The tassets follow the cascade in the pelvis armour's vertex order, right then left; find their first vertex as the existing male tassets tests do (`suit_mesh_test.cc`, `tasset_begin`). The probe found it at index 1152 on medium and heavy.
  - Boundary: the medium's tassets reach 54.03 mm past the overhang, so a test at `+ 54 mm` must fail on the medium.
- Seat: every pelvis armour vertex has `femaleSeatOutsideMm >= -k_suit_mesh_envelope_tolerance_mm`.
- Clearance, the male helpers:
  - chest, abdomen, pelvis cascade and thigh vertices outside every checked column;
  - tasset vertices at most `k_female_seat_column_overlap_mm` inside (non-main rays only, as the male clause);
  - every such vertex at least `k_stow_gap - 1 mm` from every stow solid and outside every orb cavity.
- With `pack == k_skipped`: as FB-5's `pack` case, DEEP style.
- Determinism.
- Do not test: the refined grid's spacing, the tassets' outermost `x`, the shell-over-chevron clause on the female.

**FB-5 tests that change.** The FB-5 case "female, non-faceted: armour and shell equal the male's" narrows to the grown style.

**Scene script.** A `SceneGenderTest` case: `female_c_deep_armour.sh`'s line for one suit and view parses (gender female, team 2, model `mesh`).

**Smoke scenario.** Run `female_c_deep_armour.sh`. It writes 15 shot directories, which the art critic judges.

## Playtest steps

None new. The planner updates the held `P-REN-149` in the runway: DEEP leaves its "Known and accepted" line, and the tasset skirt is added as accepted. No PLAYTEST.md step is superseded.

## Sequencing

1. `suit_mesh.cpp`:
   - `breastplate` rows/cols parameters;
   - `deepFemaleChestArmour` and its `partMesh` dispatch;
   - `pelvisArmour`'s `gender` parameter;
   - the female `k_scale_plates` branch of the overload;
   - `suit_mesh.hpp` doc.
   - Builds; the male output is unchanged.
2. `renderer3d_impl.cpp`: the widened condition and its doc comment.
3. `tools/scene_viewer/scenes/female_c_deep_armour.sh`.

Each step builds and leaves the tree green.

## Out of scope / follow-ups

- Narrower female tassets: a tasset floor that follows the thigh below the flare instead of hanging straight. It would need its own probe, since the male-seat variant let the flare through.
- The shell-over-chevron clause measured on the female heavy.

## Open questions

None. A look call taken in the developer's absence (26-12-18), listed in the runway: the female tassets flare out as a short skirt. The rule fixed before probe `female-merc-3` chose it, because the alternative let the hip flare through the plates.

## Ready checklist (planner)

- [x] API sketch: the overload's female clauses with `\brief`; no new function.
- [x] Every number has a source (`probes/female-merc-2`, `-3`, `-4`, `-5`, BASE `d51ba3426`). Probe `female-merc-3`'s sanity line on `max(carve_nonmain)` failed: its brief named a field the code did not print. Its tasset numbers come from its own lines, and the 27 mm bound holds for both its numbers and round 2's (24.89 / 25.47).
- [x] Current state cited from code (as FB-5 leaves it).
- [x] Geometric premises probed; not measured: the shell-over-chevron clause (not promised).
- [x] Playtest: none new; runway step updated by the planner.
- [x] Scene shot times 100 and 300 ms.
- [x] No new dependency edge.
- [x] Blast radius: 4 files.
- [x] Simulation invariants: no sim code.
- [x] Acceptance and test contract cover the scope.
- [x] Open questions empty.
