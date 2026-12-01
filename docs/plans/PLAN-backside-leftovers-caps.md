# PLAN-backside-leftovers-caps: the faction skin on the shoulder balls

Status: draft (parked by the orchestrator: the art critic found all 45 before/after stills pixel-identical; the shoulder ball (0.6 of the core joint radius) sits 16 to 27 mm inside the upper arm's cap on every suit, so it is never visible on a living suit, and the bald cap is the upper arm's own shoulder end where its pattern runs to its pole. Needs a planner revision aimed at the arm cap. The implemented branch `worktree-agent-a8ba53d67a9d735dd` is kept unmerged (reviewer mergeable for the code); stills under generated/sv/backside-leftovers-caps/ with before/)
Pair: art-ultra (judged by how the shoulders look; the code is one render loop and its contract text)
Backlog source: the developer's decision on open point O1 of `docs/reports/2026-11-30-unattended.md` ("P-REN-140 step 2 named shoulder tops; the shoulder balls are limb skin and stay plain … a follow-up for the caps is yours to decide"): planned now, under the umbrella `docs/plans/PLAN-backside-leftovers.md`.
Concept sources: none (render look). `docs/background/` is unaffected: each faction keeps its own pattern.
Order: after PLAN-backside-leftovers-skin and -deep (landed). Independent of PLAN-backside-leftovers-slivers (disjoint files). Never in parallel with another plan that edits `render/suit_mesh.cpp`.

## Goal

Seen from above a shoulder, the faction skin now covers the yoke and chest tops beside the neck, but the shoulder ball next to them is a plain sphere in the undersuit colour. This plan gives each shoulder ball the faction's skin: DEEP's plate mail, MERC's hex lattice or CORE's pebbled rough skin. It uses the same two mappings the torso uses: a ring about the vertical axis on the ball's sides, and the flat from-above mapping on its up-facing faces, so its top continues the yoke top's cells at rest.

## Scope

- In:
  - `render/suit_mesh.cpp` `buildSuitMeshes`: the right `k_shoulder_joint` base (its ball) takes the mail tone, ring and flat top mapping wherever the suit wears its faction skin (`skinOnSuit`); the left ball follows as its mirrored twin;
  - `render/suit_mesh.hpp`: the new predicate `skinCovers` and the Skin clause text;
  - `render/faction_style.hpp`: the `SkinStyle` sentence naming the skinned parts (doc only);
  - `render/suit_mesh_test.cc`: the coder updates the three existing tests and two helpers that pin today's "only `scaleMailCovers` kinds carry mail" rule (Sequencing step 2).
- Out:
  - elbow, knee and hip balls: they stay plain. A follow-up if the developer wants every joint skinned;
  - DEEP light: it wears no plate mail at all (`skinOnSuit` false without `scale_mail`), so its balls stay plain like its torso (ISSUE 26-12-01-04);
  - armour (DEEP's shoulder chevrons, MERC's shoulder plates) and CORE heavy's shoulder dome shells: unchanged; a ball under them shows its new skin only where it is visible;
  - `unbound/modelling/suit/armor.hpp` `scaleMailCovers`: unchanged. It also places DEEP's plate armour, and its target has 649 dependents;
  - cell alignment where the ball meets the yoke or the upper arm: a seam there is accepted, as at the torso's ring/top seam (P-REN-140).

## Current state

- `armor.hpp:157-180` `scaleMailCovers(kind)`: true for `k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`; false for the joints (`k_shoulder_joint` included), head, jaw, backpack, hands and feet.
- `faction_style.hpp:48-54`, `faction_style.hpp:107`: DEEP wears `k_plate_mail` (only with the layout's `scale_mail`, so medium and heavy), MERC `k_hex_lattice`, CORE `k_rough_skin`. `mail_pattern.hpp:63` `skinOnSuit(skin, scale_mail)`: `scale_mail` for plate mail, true otherwise. In the scene viewer, `--ego-team 1` is CORE, 2 DEEP and 3 MERC (the shot scripts in `generated/sv/backside-leftovers-skin/`).
- `suit_mesh.cpp:1484-1491` `partMesh`, `k_shoulder_joint`: `base = sphereMesh(a, radius * k_joint_draw_share, quality)`; armour = `shoulderArmour(...)`. `suit_mesh.cpp:114-124` `sphereMesh`: a loft of rings stacked along `-y` (poles at `±y`), every vertex `MeshTone::k_undersuit`, no mail bit. So today the ball draws plain on every faction.
- `suit_mesh.cpp:2835-2911` `buildSuitMeshes`, right and centre parts only (a left part is `mirroredPart` of its twin at `suit_mesh.cpp:2957`):
  - `hasAnatomy(kind) && skinOnSuit(...) && scaleMailCovers(kind)`: every base vertex gets `mailTone(k_undersuit, mailAxis(part, joint))`, then `bakeSkinRing(base, axis)`;
  - the chain join of the torso and of the leg;
  - the flat pass (`suit_mesh.cpp:2899-2911`): for each torso kind (`k_neck` … `k_pelvis`) with `skinOnSuit && scaleMailCovers`, `planeMapSkin(base, joint, kind == k_chest ? anvil_box : nullopt)`, `joint` being `skeleton.joint[bodyPartBones(kind, side).bone]`.
- `skin_plane.hpp:45-77` `planeSkinVertex`/`planeMapSkin`: a mail triangle whose face normal has `up >= k_skin_top_min_up` (cos 50°) gets flat copies with `axis k_neg_z`, `a = b.right`, `t = -b.forward`, `b` the body point (mesh position plus the part's rest joint), girth `k_skin_plane_girth_mm`. So two parts mapped this way share one plane pattern in the body frame at rest.
- `suit_mesh.cpp:1560-1573` `mirroredPart`: mirrors in `x`, negates `skin_ring[1]` on every mail vertex (flat copies included) and swaps `k_pos_x`/`k_neg_x` axes; `k_neg_y` and `k_neg_z` are kept. A left ball built from a skinned right ball is therefore skinned, with its flat arc `-a_right = b.right` of its own place.
- `suit_mesh.hpp:221-232` `bakeSkinRing(mesh, along)`: girth = the length of the mesh's smoothed outline across `along` (for the ball about `-y`: its equator), `skin_t_mm = dot(position, along)`.
- Tests that pin today's rule (`suit_mesh_test.cc`):
  - `SuitSkinTest.CoveredPartsCarryTheMailToneOnExactlyTheirUndersuit` (line 3036; `mail = on_suit && scaleMailCovers(kind)`, count from `buildUndersuitPartMesh`, flat copies only for `isTorsoMailKind`);
  - `SuitSkinTest.CoveredVerticesCarryTheBakedRingAndNoOtherDoes` (line 3090);
  - `GrownMuscleTest.ACoveredPartsSkinCarriesTheMailToneAndNothingElseDoes` (line 6655);
  - the helpers `isTorsoMailKind` (line 933) and `documentedMailAxis` (line 3001).

## Design

All in `src/unbound/render`; no new dependency edge; no wire, sim or config change.

1. `suit_mesh.hpp`/`.cpp`: new `bool skinCovers(BodyPartKind kind)` (declared in the header, defined in the `.cpp` so the header gains no include): `scaleMailCovers(kind) || kind == BodyPartKind::k_shoulder_joint`.
2. `buildSuitMeshes`, right and centre parts, right after the `hasAnatomy` block: when `part.kind == k_shoulder_joint && skinOnSuit(style.skin, layout.scale_mail)`, set every base vertex's tone to `mailTone(MeshTone::k_undersuit, MeshAxis::k_neg_y)`, then `bakeSkinRing(meshes[i].base, MeshAxis::k_neg_y)`. The ring runs about the vertical axis, the same axis as the sphere's own rings, so its poles lie at the ball's top and bottom. The shader's end-cap fade already turns the bottom pole plain, and the flat mapping (step 3) replaces the top.
3. The flat pass also maps the right shoulder ball: the loop's `torso` test becomes `torso || part.kind == k_shoulder_joint`, its skip test reads `skinCovers` instead of `scaleMailCovers`, and the shoulder ball passes `std::nullopt` as box. `joint` is the upper-arm bone's rest joint (the loop's existing `bodyPartBones(kind, side).bone`), so the ball's top shares the yoke top's plane coordinates at rest.
4. The other two `scaleMailCovers` uses in `buildSuitMeshes` (the anatomy block and the chain join) stay: the shoulder has no anatomy and joins no chain.
5. Left ball: nothing to add. `mirroredPart` of the right ball gives the left one tone `k_neg_y`, the ring with its sine negated, and flat copies whose arc is its own `b.right`.
6. Contract text:
   - `suit_mesh.hpp`'s Skin clause (lines 271-282) is extended as in the sketch below;
   - `faction_style.hpp`'s last `SkinStyle` sentence becomes "Each on the parts `skinCovers` names (render/suit_mesh.hpp; `skinOnSuit`), and CORE's on the feet as well".

Look consequences (for the art round, no tuning value involved):
- DEEP medium and heavy: the ball draws plate mail in the plate-mail shade of the primary colour, like the yoke, instead of the plain undersuit colour; most of it sits under the shoulder chevrons.
- MERC light (no shoulder plates) and CORE light and medium (no armour) show the whole ball. MERC medium and heavy show it under their plates, and CORE heavy under its milky dome.
- Cells around a ball are whole by construction (`skinRingCells`). A small ball takes few hex or plate cells around (cell 48 mm and 50 mm, `mail_pattern.hpp`), CORE's pebbles many (10 mm).

### Public API sketch

`src/unbound/render/suit_mesh.hpp`, next to `bakeSkinRing`:

```cpp
/// \brief Whether the base of a part of `kind` takes the faction's skin on a suit that wears it
///   (`skinOnSuit`): every kind `scaleMailCovers` names, and `k_shoulder_joint` (the drawn
///   shoulder ball); false for every other kind (head, jaw, backpack, hands, feet, and the
///   elbow, hip, knee and ankle joints). CORE's feet carry its skin by their own clause. Pure.
[[nodiscard]] bool skinCovers(BodyPartKind kind);
```

`buildSuitMeshes`' Skin clause, the sentences that change (the rest of the clause stays):

```cpp
///   Skin: with `skinOnSuit(style.skin, A.scale_mail) && skinCovers(kind)`, every vertex of the
///   part's anatomy undersuit (the `buildUndersuitPartMesh` vertices), and for `k_shoulder_joint`
///   every vertex of its ball (the base's vertices before the flat copies), has tone
///   `mailTone(k_undersuit, axis)`: `axis` `k_neg_y` for `k_neck`, `k_yoke`, `k_chest`,
///   `k_abdomen`, `k_pelvis` and `k_shoulder_joint`; for `k_upper_arm`, … (unchanged). … Those
///   vertices carry `bakeSkinRing(m, axis)`'s ring, `m` the undersuit alone (for the shoulder:
///   the ball alone) (a left part: …). Flat faces: after the chain join below, the base of every
///   mailed torso part (`k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) and of the
///   shoulder ball is `planeMapSkin(base, joint, box)` (render/skin_plane.hpp), `joint` its bone's
///   rest joint (the upper arm's for the shoulder ball), `box` the anvil box on `k_chest` and
///   nullopt otherwise. … So the top of a shoulder ball maps on the same plane as the yoke top
///   beside it.
```

### Blast radius

| changed file | target | rdeps |
|---|---|---|
| `render/suit_mesh.hpp` (one declaration, doc) | `//src/unbound/render:suit_mesh` | 44 |
| `render/suit_mesh.cpp` | `:suit_mesh` | 44 |
| `render/faction_style.hpp` (doc only) | `:faction_style` | 94 |
| `render/suit_mesh_test.cc` (three tests, two helpers) | test | 0 |

Four files in one module, plus an untracked shot script under `generated/`. About 40 coder turns plus the art round. No header that most of the tree includes.

### Derived data

None baked. The shoulder ball's base grows by the flat copies of its up-facing triangles (index count unchanged). No test pins the shoulder base's vertex count (`suit_mesh_quality_test.cc` counts ring structure only on feet). No snapshot, wire, hash or table changes.

## Acceptance criteria

1. `suit_mesh.hpp` declares `skinCovers` with the Doxygen above, and the Skin clause names the shoulder ball, its axis `k_neg_y` and its flat mapping as in the sketch. `faction_style.hpp`'s `SkinStyle` sentence names `skinCovers`.
2. `buildSuitMeshes` for every suit and every faction style whose `skinOnSuit` holds: each shoulder ball's base carries the mail bit on every vertex, and its up-facing triangles map flat. On DEEP light, the elbow, knee, hip and ankle balls of every suit, every armour mesh and every dome shell: no mail bit (`suit_mesh_test` passes with the updated tests listed under "Tests I rewrote or deleted" in the coder's commit message).
3. `scaleMailCovers` and `armor.hpp` unchanged (`git diff --stat` shows no file outside `src/unbound/render`).
4. Shots under `generated/sv/backside-leftovers-caps/` (Sequencing step 3), judged by the art critic against `before/`:
   - on CORE light and medium and MERC light, the shoulder ball shows the faction pattern, its top continuing the yoke top's cells;
   - on DEEP medium and heavy, the visible part of the ball shows plate mail in the yoke's shade;
   - no pinched or stretched cells at the ball's top; the ring/top seam is no harder than the yoke's;
   - DEEP light unchanged; at 1280x720 and 1920x1080.
5. `bazel build //...`, `tools/run_tests.sh` and the four merge gates of CLAUDE.md pass.

## Test contract

- `skinCovers(kind)`: true for exactly the nine kinds `scaleMailCovers` names plus `k_shoulder_joint`. False for `k_head`, `k_jaw`, `k_backpack`, `k_hand`, `k_foot`, `k_elbow_joint`, `k_hip_joint`, `k_knee_joint` and `k_ankle_joint`. Iterate over every `BodyPartKind` and state the rule as a relation (`scaleMailCovers(k) || k == k_shoulder_joint`).
- `buildSuitMeshes`, each suit, each faction style (the existing `SuitSkinTest` parameters), right and left shoulder parts:
  - with `skinOnSuit(style.skin, armorLayout(suit).scale_mail)`:
    - every base vertex has the mail bit, palette tone `k_undersuit` and axis `k_neg_y` (left too);
    - every mail vertex has a unit `skin_ring` and `skin_girth_mm > 0`;
    - a vertex whose girth is not `k_skin_plane_girth_mm` (a ring vertex) has `skin_t_mm == -position[1]` within 1e-3 (`dot(position, -y)`);
    - every non-degenerate triangle (`|cross(p1 - p0, p2 - p0)| > 1e-9` mm², planeMapSkin's own threshold) whose corners all carry the plane girth has a face normal with `up >= k_skin_top_min_up` (within 1e-6);
    - no non-degenerate triangle with three ring corners has such a normal, and no triangle mixes ring and flat corners (planeMapSkin's contract; the sphere's pole triangles may be degenerate and are skipped);
    - on the right ball, each flat vertex equals `planeSkinVertex(v, SkinFace::k_top, joint)` of the ring vertex at its position (same position and normal), `joint = suitSkeleton(suit).joint[Bone of bodyPartBones(k_shoulder_joint, k_right)]`;
  - without it (DEEP light): no base vertex has the mail bit;
  - the left ball's `skin_ring[1]` is the right's negated at mirrored positions (the existing `ALeftPartsRingIsItsRightTwinsWithSinNegated` covers it once the kind is skinned);
  - the elbow, hip, knee and ankle balls never carry the mail bit; armour and shell vertices never do (existing assertions).
- Do not test: cell counts, pattern constants, the look, vertex counts of the ball.
- Smoke: the shots of Sequencing step 3 (no automated GPU test exists for entity draws).
- The coder updates `CoveredPartsCarryTheMailToneOnExactlyTheirUndersuit`, `CoveredVerticesCarryTheBakedRingAndNoOtherDoes` and `GrownMuscleTest.ACoveredPartsSkinCarriesTheMailToneAndNothingElseDoes`:
  - `scaleMailCovers` becomes `skinCovers`;
  - the shoulder's covered count is its ball's vertices (the base's vertices before the first flat copy), not `buildUndersuitPartMesh`'s;
  - `isTorsoMailKind`'s flat-copy expectation extends to `k_shoulder_joint`;
  - `documentedMailAxis` returns `k_neg_y` for it (it already does for every non-limb kind).
  The coder lists the changes under "Tests I rewrote or deleted". Any other test that reads the shoulder base's tone or vertex count and fails is updated the same way and listed.

## Playtest steps

P-REN-143 Skinned shoulder balls (stills `generated/sv/backside-leftovers-caps/`, before in `before/`). `./play`, `suit_model = mesh`, flat map, third person at 1280x720 and 1920x1080. Each faction (CORE, DEEP, MERC) and each suit, sword and pistol: look down over each shoulder from about 0.6 m above and outside it, then from above-behind at 1.5 m, then raise and swing the arms (fire the pistol, switch weapons).
- Correct: the ball carries the same pattern as the yoke beside it, pebbles on CORE, hex cells with glowing seams on MERC and plate mail on DEEP medium and heavy. Its top continues the yoke top's cells at rest. Under DEEP's chevrons and MERC's plates the visible rim of the ball is patterned. DEEP light is unchanged (plain).
- Wrong: a plain ball beside a patterned yoke; cells pinched to a point or stretched into streaks on the ball's top; a bright ring or line where the ball's sides meet its top.
- Acceptable: the ball's cells slide against the yoke's while the arm moves (the skin rides the arm); a seam where the ball enters the yoke or the upper arm.

## Sequencing

1. `suit_mesh.hpp`/`.cpp`: declare and define `skinCovers` (unused yet), with the Skin clause text and the `faction_style.hpp` sentence. Builds green on its own.
2. `buildSuitMeshes`: Design 2 and 3. In the same commit, update the three tests and two helpers named in the test contract, so the tree stays green.
3. Shots, from a worktree build outside the sandbox, `--at 200` (a 10 ms multiple), `--slot 1 --suit-model mesh --weapons sword,pistol --camera free --camera-frame body`, for teams 1, 2 and 3 and suits light (h = 1450), medium (1550) and heavy (1750):
   - `yl_t<team>_<suit>`: `--camera-at -480,-30,<h+380> --look-at -120,-30,<h>` (left shoulder from above-outside);
   - `yr_t<team>_<suit>`: `--camera-at 480,-30,<h+380> --look-at 120,-30,<h>` (right shoulder);
   - `shb_t<team>_<suit>`: `--camera-at 900,-900,<h+900> --look-at 150,-60,<h> --size 1920x1080` (above-behind).

   Save them under `O=/ai/unbound/generated/sv/backside-leftovers-caps` with a `shots.sh` beside them (model: `generated/sv/backside-leftovers-skin/extra.sh` and `extra2.sh`). Run the same script from a `main` build with `O=…/backside-leftovers-caps/before` first.
4. Orchestrator, with the merge:
   - `docs/status/presentation.md`: "every mailed torso part (neck, yoke, chest, abdomen, pelvis) and DEEP's ridge map their up-facing triangles … flat" becomes "every mailed torso part (neck, yoke, chest, abdomen, pelvis), the shoulder balls and DEEP's ridge …". Also add that the shoulder balls carry the faction skin (`render/suit_mesh.hpp` `skinCovers`);
   - `docs/PLAYTEST.md`: P-REN-140 (2) "(the shoulder balls stay limb skin, plain)" becomes "(the shoulder balls: P-REN-143)"; add P-REN-143;
   - umbrella `PLAN-backside-leftovers.md`: this plan is part of the series.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; `skinCovers` has no precondition (a total function over the enum).
- [x] Current state cited from `armor.hpp`, `faction_style.hpp`, `mail_pattern.hpp`, `suit_mesh.cpp` (`partMesh`, `sphereMesh`, `buildSuitMeshes`, `mirroredPart`), `suit_mesh.hpp`, `skin_plane.hpp`, `suit_mesh_test.cc`, `suit_mesh_quality_test.cc`.
- [x] No geometric premise needs a probe: no position, normal or index changes. The flat top's continuity with the yoke follows from `planeSkinVertex`'s body-frame mapping. The left ball's correctness follows from `mirroredPart` negating the sine of every mail vertex.
- [x] Not established: how visible the ball is per suit and faction (the prober cannot render; the art round shoots it), and whether the few hex or plate cells around a small ball read well.
- [x] P-REN-143 free (PLAYTEST ends at P-REN-141; P-REN-142 is reserved by the slivers plan); issue IDs 26-12-01-02 and 26-12-01-04 exist.
- [x] Every acceptance criterion holds for every suit and faction, DEEP light as the stated exception.
- [x] No new dependency edge; no simulation change; every In line has a criterion.
- [x] Open questions empty.
