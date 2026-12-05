# PLAN-backside-leftovers-caps: the faction skin over the shoulder caps

Status: ready (revision 2: aimed at the upper arm's shoulder end)
Pair: art-ultra (judged by how the shoulders look; the code is one condition, its contract text and one test helper)
Backlog source: the developer's decision on open point O1 of `docs/reports/2026-11-30-unattended.md` ("P-REN-140 step 2 named shoulder tops; the shoulder balls are limb skin and stay plain … a follow-up for the caps is yours to decide"); umbrella `docs/plans/PLAN-backside-leftovers.md`, L4.
Concept sources: none (render look). `docs/background/` is unaffected: each faction keeps its own pattern.
Order: independent of PLAN-backside-leftovers-slivers (disjoint files). Never in parallel with another plan that edits `render/suit_mesh.cpp` or `render/suit_mesh_test.cc`.
Branch: a fresh branch from `main`. The first round's branch `worktree-agent-a8ba53d67a9d735dd` (skinned shoulder balls) is discarded unmerged (developer, 2026-12-05): its ball sits 16 to 27 mm inside the upper arm and only ever shows on death debris.

## Revision 2 (developer decision, 2026-12-05)

The first round skinned the shoulder ball, and all 45 before/after stills came out pixel-identical. The bare cap seen from above is the upper arm's own shoulder end. Its mail ring runs along the arm (`k_neg_y` at rest), so at the top the ring's cells pinch toward the pole, and the shader's end-cap fade (`k_skin_cap_fade_start` 0.5 to `_end` 0.85 of `|n · axis|`) turns them plain. This plan gives that end the same flat from-above mapping the yoke top already has.

## Goal

Seen from above or behind, a shoulder shows the faction skin across the yoke and stops at a plain, smooth cap on the arm. After this plan, the upper arm's up-facing faces carry the yoke top's flat mapping: CORE pebbles, MERC hex cells, DEEP plate mail on medium and heavy. At rest the cap's cells continue the yoke top's in plan view, and when the arm moves the pattern rides with it.

## Scope

- In:
  - `render/suit_mesh.cpp` `buildSuitMeshes`, the flat pass (around line 2900): the right `k_upper_arm` base is mapped like the mailed torso parts, box nullopt; the left arm follows as its mirrored twin;
  - `render/suit_mesh.hpp`: the Skin clause's "Flat faces" sentence names the upper arms;
  - `render/suit_mesh_test.cc`: the coder widens the helper `isTorsoMailKind` to the upper arm and renames it (Sequencing 1), because 16 existing test instances pin today's torso-only rule (probe -1).
- Out:
  - the shoulder ball (`k_shoulder_joint`): stays plain; the discarded branch is not merged;
  - forearm, thigh and shin: no flat mapping (their up-facing ends lie inside the elbow, hip and knee);
  - DEEP light: no skin anywhere (`skinOnSuit` false, ISSUE 26-12-01-04);
  - armour (DEEP's shoulder chevrons, MERC's plates) and CORE heavy's shoulder dome shell: unchanged; the cap shows its new skin only where it is visible;
  - `unbound/modelling/suit/armor.hpp` `scaleMailCovers`: unchanged (it already names `k_upper_arm`), and so is `faction_style.hpp`'s `SkinStyle` sentence ("Each on the parts `scaleMailCovers` names"), which stays true;
  - the ring/top seam's raggedness: as on the torso (ISSUE 26-12-01-02), accepted here.

## Current state

- `suit_mesh.cpp` `buildSuitMeshes`, right and centre parts:
  - with `skinOnSuit(style.skin, layout.scale_mail) && scaleMailCovers(part.kind)`, every anatomy base vertex gets `mailTone(k_undersuit, mailAxis(part, joint))`, then `bakeSkinRing(base, mailAxis(part, joint))`;
  - `mailAxis` (around line 1538) is `k_neg_y` for torso kinds, and for limbs the model axis nearest `b - a`;
  - CORE (`k_grown_muscle`) takes its base from `buildCoreSkinPartMesh`, the others from `buildUndersuitPartMesh`.
- The flat pass (around lines 2898-2914) reads:
  ```cpp
  bool const torso = part.kind == k_neck || … || part.kind == k_pelvis;
  if (!torso || part.side == BodySide::k_left) continue;
  if (!skinOnSuit(style.skin, layout.scale_mail) || !scaleMailCovers(part.kind)) continue;
  FrameOffsetMm const joint = skeleton.joint[toUnderlying(bodyPartBones(part.kind, part.side).bone)];
  planeMapSkin(meshes[i].base, joint, part.kind == BodyPartKind::k_chest ? anvil_box : std::optional<SkinBox>{});
  ```
- `skin_plane.hpp` `planeMapSkin` / `planeSkinVertex`: a mail triangle whose face normal has `up >= k_skin_top_min_up` (cos 50°) gets flat copies with axis `k_neg_z`, `a = b.right`, `t = -b.forward`, `b` the body point (mesh position plus the part's rest joint), girth `k_skin_plane_girth_mm`. So two parts mapped this way share one plane pattern in the body frame at rest. A mesh without mail comes back unchanged.
- `suit_mesh.cpp` `mirroredPart` (around line 1562) mirrors in `x`, negates `skin_ring[1]` on every mail vertex (flat copies included) and swaps only `k_pos_x`/`k_neg_x`. A left arm built from a mapped right arm therefore carries flat copies whose arc is its own `b.right`, with `k_neg_z` kept.
- The Skin clause of `buildSuitMeshes` in `suit_mesh.hpp` (lines 273-295): "Flat faces: after the chain join below, the base of every mailed torso part (`k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) is `planeMapSkin(base, joint, box)` …".
- `suit_mesh_test.cc`: the helper `isTorsoMailKind` (around line 935) is used at around lines 2981, 3083, 6502 and 6694, and by `mapsFlat` (around line 8373, `FlatSkinTest`).

## Probe

`generated/probe/backside-leftovers-caps-1/` (BASE 71a687c). For each suit and faction it builds `buildSuitMeshes` on `main` and counts the right upper arm's non-degenerate mail triangles with face normal `up >= k_skin_top_min_up`. "Above yoke" means no yoke vertex within 15 mm in plan view stands higher.

Sanity: today no upper-arm triangle is flat, and the yoke has flat vertices on every skinned row and none on DEEP light.

| suit | faction | ring axis | up-facing triangles | above the yoke | flat copies added | cap height (body up, mm) |
|---|---|---|---|---|---|---|
| light | MERC / CORE | `k_neg_y` | 117 / 152 | all | 80 / 101 | 1481-1507 / 1483-1512 |
| light | DEEP | (no skin) | 0 | - | 0 | - |
| medium | MERC, DEEP / CORE | `k_neg_y` | 141 / 168 | all | 101 / 117 | 1643-1669 / 1641-1670 |
| heavy | MERC, DEEP / CORE | `k_neg_y` | 139 / 235 | all | 90 / 160 | 1804-1834 / 1762-1835 |

With the pass extended (round B), every one of those triangles is flat on all 8 skinned rows.

`suit_mesh_test` then fails 16 instances:
- `BuildSuitMeshesTest.AnAnatomyPartsBaseIsItsUndersuitMesh/1,/2` (line 2986, vertex count);
- `GrownMuscleTest.AnAnatomyBaseIsTheCoreSkin/0-2` (line 6507, vertex count);
- `GrownMuscleTest.ACoveredPartsSkinCarriesTheMailToneAndNothingElseDoes/0-2` (line 6701, the flat copies' tone);
- `SuitSkinTest.CoveredPartsCarryTheMailToneOnExactlyTheirUndersuit/1-8` (line 971 via 3046, mail on copies).

Each assumes flat copies only on `isTorsoMailKind` kinds.

## Design

All in `src/unbound/render`; no new dependency edge; no wire, sim or config change.

1. `buildSuitMeshes`, the flat pass: the first skip becomes
   ```cpp
   if ((!torso && part.kind != BodyPartKind::k_upper_arm) || part.side == BodySide::k_left) continue;
   ```
   The `skinOnSuit && scaleMailCovers` skip, `joint` (the upper arm's bone, `bodyPartBones(k_upper_arm, k_right).bone`) and the box argument (nullopt for every kind but `k_chest`) stay as they are. The right arm's up-facing faces map flat. The left arm is `mirroredPart` of the right, so nothing else changes.
2. `suit_mesh.hpp`, the Skin clause: "the base of every mailed torso part (`k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) is `planeMapSkin(base, joint, box)`" becomes "the base of every mailed torso part (`k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) and of the right upper arm (the left being its mirrored twin) is `planeMapSkin(base, joint, box)`". Likewise "So every mail triangle of those parts whose face normal has `up >= k_skin_top_min_up` …" stays, now covering the upper arms. Add the sentence: "So the shoulder end of an upper arm maps on the same plane as the yoke top beside it at rest, and rides the arm when it moves."

Look consequences (for the art round; no tuning value involved):
- CORE light and medium and MERC light show the whole cap. MERC medium and heavy show it beside their shoulder plates, DEEP medium and heavy around their chevrons, CORE heavy under its milky dome.
- Between ring and flat faces, the ring's end-cap fade (from `|n · axis|` 0.5) still leaves a thin half-faded band before the flat faces start (up ≥ cos 50° = 0.643), as on the torso.

### Public API sketch

No new or changed function. The contract change is the Skin clause text of `buildSuitMeshes` (Design 2):

```cpp
///   … Flat faces: after the chain join below, the base of every mailed torso part (`k_neck`,
///   `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) and of the right upper arm (the left being its
///   mirrored twin) is `planeMapSkin(base, joint, box)` (render/skin_plane.hpp), `joint` its
///   bone's rest joint, `box` the anvil box on `k_chest` and nullopt otherwise. … So the shoulder
///   end of an upper arm maps on the same plane as the yoke top beside it at rest, and rides the
///   arm when it moves.
```

### Blast radius

| changed file | target | rdeps |
|---|---|---|
| `render/suit_mesh.cpp` | `//src/unbound/render:suit_mesh` | 44 |
| `render/suit_mesh.hpp` (doc only) | `:suit_mesh` | 44 |
| `render/suit_mesh_test.cc` (one helper) | test (manual, smoke) | 0 |

Three files in one module, plus an untracked shot script under `generated/`. About 20 coder turns plus the art round.

### Derived data

None baked. Each upper arm's base grows by its flat copies (80 to 160 vertices, probe -1), and its index count is unchanged. No snapshot, wire, hash or table changes. `suit_mesh_quality_test.cc` counts ring structure only on feet.

## Acceptance criteria

1. The flat pass in `buildSuitMeshes` includes `k_upper_arm`. `suit_mesh.hpp`'s Skin clause names the upper arms as in the sketch. `git diff --stat main` shows only `src/unbound/render/suit_mesh.cpp`, `suit_mesh.hpp` and `suit_mesh_test.cc`.
2. On every suit and faction whose `skinOnSuit` holds, every non-degenerate up-facing mail triangle of both upper arms' bases has three flat vertices with axis `k_neg_z`. On DEEP light no upper-arm vertex carries mail. No forearm, thigh or shin vertex has the plane girth. `suit_mesh_test` passes, with the helper change listed under "Tests I rewrote or deleted" in the coder's commit message.
3. Shots under `generated/sv/backside-leftovers-caps/arm/` (Sequencing 2), judged by the art critic against `arm/before/`:
   - first, the after set differs from before at the shoulders in `shb_t1_medium` and `sq_t3_light_r` (a pixel-identical set: stop and report);
   - on CORE light and medium and MERC light, the cap shows the faction pattern from its top down to the arm's sides, with no plain dome;
   - at rest (the left arm in every shot; the right arm is raised by the pistol) the cap's cells continue the yoke top's in plan view;
   - DEEP medium and heavy: the visible part of the cap shows plate mail in the yoke's shade;
   - no cells pinched to a point or stretched into streaks on the cap; the ring/top seam no harder than the yoke's;
   - DEEP light unchanged;
   - at 1280x720 and 1920x1080.
4. `bazel build //...`, `tools/run_tests.sh` and the four merge gates of CLAUDE.md pass.

## Test contract

- `buildSuitMeshes`, each suit, each faction (the existing `SuitSkinTest` parameters), right and left `k_upper_arm` bases:
  - with `skinOnSuit(style.skin, armorLayout(suit).scale_mail)`:
    - every non-degenerate triangle (`|cross(p1 - p0, p2 - p0)| > 1e-9`) whose three corners have the mail bit and whose unit face normal has `up >= k_skin_top_min_up + 1e-6` has three vertices with `skin_girth_mm == k_skin_plane_girth_mm` and axis `k_neg_z`;
    - at least one such triangle exists;
    - on the right arm, each flat vertex equals `planeSkinVertex(v, SkinFace::k_top, joint)` of the ring vertex `v` at its position (same position and normal), `joint` the upper arm bone's rest joint;
    - the ring vertices (the base's first `buildUndersuitPartMesh` / `buildCoreSkinPartMesh` vertices) keep their ring tone, `skin_ring` and girth;
  - without it (DEEP light): no base vertex has the mail bit;
  - the left arm's flat vertices are the right's mirrored: position `x` negated, `skin_ring[1]` negated, axis `k_neg_z`;
  - forearm, thigh and shin bases have no vertex with the plane girth.
- The coder widens `suit_mesh_test.cc`'s `isTorsoMailKind` to also return true for `k_upper_arm`, renames it `mapsTopFlat` (its comment: "the kinds whose mail maps its up-facing faces flat: the torso and the upper arm"), and updates its callers and `mapsFlat`. Probe -1 found exactly the 16 failing instances listed above.
  This is the coder's change because the tree must stay green. The tester adds the cases above, extending `FlatSkinTest.EveryUpFacingMailTriangleOfTheTorsoAndRidgeIsFlatAlongNegZ` through `mapsFlat` or in a sibling.
- Do not test: cell counts, pattern constants, the look, the arm's vertex counts.
- Smoke: the shots of Sequencing 2 (no automated GPU test exists for entity draws).

## Playtest steps

P-REN-143 Skin over the shoulder caps (stills `generated/sv/backside-leftovers-caps/arm/`, before in `arm/before/`). `./play`, `suit_model = mesh`, flat map, third person at 1280x720 and 1920x1080. Each faction (CORE, DEEP, MERC) and each suit, sword and pistol:
1. Look down over each shoulder from about 1 m above and outside it.
2. Look from above-behind at 1.5 m.
3. Raise and swing the arms (fire the pistol, switch weapons).

- Correct:
  - the shoulder cap carries the same pattern as the yoke beside it: pebbles on CORE, hex cells with glowing seams on MERC, plate mail on DEEP medium and heavy;
  - at rest the cap's cells continue the yoke top's;
  - DEEP light is unchanged (plain).
- Wrong: a plain dome on the arm's top beside a patterned yoke; cells pinched to a point or stretched into streaks on the cap; a bright line where the cap's sides meet its top.
- Acceptable: the cap's cells slide against the yoke's while the arm moves (the skin rides the arm); a soft half-faded band between the cap's sides and its top, as on the torso.

## Sequencing

1. `suit_mesh.cpp` (Design 1), `suit_mesh.hpp` (Design 2), and in the same commit the `suit_mesh_test.cc` helper change of the test contract, so the tree stays green. `bazel test //src/unbound/render:suit_mesh_test` (manual-tagged; name it) passes.
2. Shots, from a build outside the sandbox. Common flags: `--at 200 --slot 1 --suit-model mesh --weapons sword,pistol --camera free --camera-frame body`. For teams 1, 2 and 3 (CORE, DEEP, MERC) and suits light (`h` = 1510), medium (1670) and heavy (1835), `h` being the arm's top from probe -1:
   - `shb_t<team>_<suit>`: `--camera-at 900,-900,<h+900> --look-at 150,-60,<h> --size 1920x1080` (above-behind; the first round's working view);
   - `sq_t<team>_<suit>_l`: `--camera-at -700,-500,<h+600> --look-at -150,0,<h>` (the resting left shoulder, above-behind-outside);
   - `sq_t<team>_<suit>_r`: `--camera-at 700,-500,<h+600> --look-at 150,0,<h>` (the right shoulder).

   Write `generated/sv/backside-leftovers-caps/arm/shots.sh` with `O=${O:-/ai/unbound/generated/sv/backside-leftovers-caps/arm}`, then run it from a `main` build with `O=…/arm/before` first. The first round's `yl_*`/`yr_*` views at 380 mm above the shoulder framed nothing usable; do not reuse them.
3. Orchestrator, with the merge:
   - `docs/status/presentation.md`: "every mailed torso part (neck, yoke, chest, abdomen, pelvis) and DEEP's ridge map their up-facing triangles … flat" becomes "every mailed torso part (neck, yoke, chest, abdomen, pelvis), the upper arms and DEEP's ridge …";
   - `docs/PLAYTEST.md`: P-REN-140 (2) "(the shoulder balls stay limb skin, plain)" becomes "(the shoulder caps: P-REN-143)"; add P-REN-143;
   - discard the branch `worktree-agent-a8ba53d67a9d735dd` and its worktree;
   - umbrella `PLAN-backside-leftovers.md`: L4 landed.

## Out of scope / follow-ups

- Skinning the joint balls (shoulder, elbow, knee) if death debris ever reads wrong with plain balls.

## Open questions

None.

## Ready checklist (planner)

- [x] No new or changed function; the changed contract text is sketched.
- [x] Every number has a source: triangle counts, heights and the 16 failing instances from probe -1; the fade thresholds from `entity.frag` and `skin_plane.hpp`.
- [x] Current state cited from `suit_mesh.cpp` (`buildSuitMeshes` flat pass, `mailAxis`, `mirroredPart`), `suit_mesh.hpp`, `skin_plane.hpp`, `faction_style.hpp`, `suit_mesh_test.cc`, and the art critic's finding in `docs/reports/2026-11-30-unattended.md` (D18, O6).
- [x] Probe with passed sanity: `generated/probe/backside-leftovers-caps-1/`, BASE 71a687c. Not established: the look on screen (no GPU in the prober), so criterion 3 opens with a before/after difference check.
- [x] P-REN-143 free (PLAYTEST ends at P-REN-141; P-REN-142 is the slivers plan's); issue IDs 26-12-01-02 and 26-12-01-04 exist.
- [x] Every criterion holds for every suit and faction, DEEP light as the stated exception.
- [x] No new dependency edge; no simulation change; every In line has a criterion.
- [x] Open questions empty.
