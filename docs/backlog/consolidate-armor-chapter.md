# Armour / suit look: status-quo handover for the consolidating plan

For: the `planner` with the developer, starting cold. State: `main` at `f0a2c11`.
Scope: the mesh-mode suit look (undersuit, armour layer, helmet, boots, pack shell), as far as it decides what the armour plan may do.
`suit_model` = `mesh` is the default 3D model; `body` (surface-nets mannequin) and `capsule` draw no armour; 2D always draws capsules.

## 1. What is on screen today

Draw path: `buildSuitMeshes(suit)` (`src/unbound/render/suit_mesh.hpp/.cpp`) builds `{base, armor}` per part of `suitCoreBody(suit)` once at start-up, in the bone rest frame.
The upload goes to `SuitMeshTable::base_mesh/armor_mesh` (`renderer3d_impl.cpp`). `suitMeshDraws` / `addSuitBody` (`render/entity_effects.cpp`) draw them, the armour only when `FrameScene::mesh_armor` is set (always in the game; `--mesh-armor off` in the scene viewer).
The per-kind contract is the long `\detail` of `buildSuitMeshes` (`suit_mesh.hpp` l.305-465). The data is `ArmorLayout` / `k_armor_layouts` (`unbound/modelling/suit/armor.hpp`).

Shared by all three suits (base layer):
- Plain undersuit, no muscles: `buildUndersuitPartMesh` (`render/anatomy_mesh.hpp`), surface nets, very dark `k_undersuit` tone.
- Joint spheres: elbow, knee, hip (as thick as the thigh), shoulder.
- Plain team-colour helmet shell with the chin guard blended in: `buildHelmetShellMesh`. Its optics come from `buildEyeOrbs`: 6 on the light, 8 on the medium and heavy.
- Boot: `buildFacetedLoft` shell on the foot box, `k_primary`.
- Pack shell on `k_backpack`: `buildPackShellMesh` (`render/mount_mesh.hpp`) meshes `animation/pack_shell.hpp` by surface nets. It has a spine, cowls over the chest mains, socket bosses, L-brackets to the shoulder orbs (the heavy's bent outboard of its arms), non-shoulder chest stalks and arm sockets.
- Shin stalks; thruster orbs (`buildThrusterOrb`, drawn by entity_effects); arm meshes (`arm_mesh.hpp`); hands.

Armour layer per suit (`k_armor_layouts`; the heavy equals the medium except `plate_thickness` 10 vs 9; light 6):

| Piece | Light | Medium | Heavy | Code (suit_mesh.cpp) |
|---|---|---|---|---|
| Scale mail (48-vertex `SurfaceChevron` scales, 50x80, ts 3, lap 40 %) on neck, chest, abdomen, upper arm, forearm, thigh, shin | none | yes | yes | `scaleMailOver` -> `buildScaleMail` on `undersuitRings` (loft rings, not the anatomy surface) |
| Chest | harness: top and front strap runs, 3-row breast band, back runs and belt wrap ending buried in the pack | 5-chevron cascade on a virtual box | same, t 10 | `strapMesh`, `torsoArmourMesh`, `chevronCascade` |
| Abdomen | bare | 4-chevron cascade | same | `torsoArmourMesh` |
| Pauldron (shoulder joint) | 2 chevrons | 4 | 4 | `pauldronMesh` (`buildChevron`, virtual box) |
| Forearm | hull | hull + mail | same | `forearmHull` (`buildTubeShell`, 6 facets) |
| Shin | 3 chevrons + rear tube | 4 + rear tube + mail | same | `shinPlates` / `shinChevrons` (raise rule around boot pods) |
| Yoke, pelvis, head, hands, feet | no armour | no armour | no armour | |

The heavy has no identity of its own beyond thicker plates on a bigger body: no outer shell, no mount frame, no heavy plates.
Emissive "lips" glow on all but the top chevron of every stack (`k_glow_suit_seam`).
`k_suit_mesh_vertex_max` is 32000 per part. `buildSuitMeshes` takes about 0.1 / 0.2 / 0.25 s per suit (light / medium / heavy, last measured before the simple pass).
`armorReach` (armor.hpp) is now read only by the envelope tests (`suit_mesh_test.cc` l.520, `tests/render_sim/suit_mesh_step_world_test.cc` l.217). No animation or flame code reads it any more.

## 2. What exists but is unused or unfinished

**`render:plate_mesh`** (`src/unbound/render/plate_mesh.hpp/.cpp`) is live, not unused.
- It holds `FacetedFace` / `buildFacetedSolid`, `SurfaceChevron` / `buildSurfaceChevron`, `k_chevron_facets`, `k_joint_draw_share` and the point shares.
- Dependents: `render:suit_mesh` (BUILD l.1340; it uses `buildFacetedSolid` and `buildSurfaceChevron`) and `render:arm_mesh` (BUILD l.1944; it uses `buildFacetedSolid`). The audit's "none outside its own BUILD" is wrong for this package.
- Unused inside it: `DrapedChevron` / `buildDrapedChevron`. Its only caller would be `armor_fit`, which does not call it yet. It has no test.

**`render:armor_fit`** (`src/unbound/render/armor_fit.hpp/.cpp`, 725 lines) is almost unused.
- Its only dependent is `render:suit_mesh` (BUILD l.1334; `suit_mesh.cpp` l.15 includes it). The single call is `armorBoundOutsideMm` inside `armorEnvelopeExcessMm` (`suit_mesh.cpp` l.1454-1466), and nothing calls `armorEnvelopeExcessMm` in the tree (no test, no tool).
- Never used: `k_flex_ring_mm`, `k_mail_cast_reach_mm`, `mailCastOutsideMm`, `MailSurface` / `mailSurface`, `castSurface`, `castSheet`, `armorKeepOutMm` (orbs, stalks, sockets), `mailScales`, `mailGapsOf` / `mailGaps`, `ArmorPiece` / `armorPieceThickness`.
- It has **no test file** and never had a tester or reviewer pass. No issue file tracks that owed pass. MAP.md l.194 says "not yet laid by `suit_mesh`".
- Its premises (cast on the muscled undersuit, compact-pods mounts) predate PLAN-suit-simple-pass. The code still compiles against today's plain undersuit, but no number in it has been re-checked.
- So the claim "nothing depends on it" holds in substance (no live caller) but not in BUILD terms. Deleting it means removing `:armor_fit` from `suit_mesh`'s deps, removing `armorEnvelopeExcessMm` and the rule lines `scripts/dependency_rules.txt` l.615-619.

Other leftovers:
- **`TubeShellShape::end_radius`** (conic shells, `suit_mesh.hpp`) is in place. Today's callers pass 0, which draws the old cylinder.
- **Stale and dead in `suit_mesh`**: the `dorsal ridge` wording at `suit_mesh.cpp` l.464 and in the 26-10-03-00 link title. No ridge is drawn.
- **Probe on disk, gitignored**: `/ai/unbound/.handover/armor-handover.md` holds the gap tables, envelope baselines, stale kernel and helmet hashes, and the open mail questions. `.handover/armor-probe/` holds a `cc_binary` printing gaps and bounds per part; copy it to a `tmp_probe/` package to build it, and never commit it.
  - Its baselines were measured on the muscled undersuit before simple-pass and pack-shell. Re-measure them.
  - Today's armour then stood outside the full-inflation envelope on chest (light/medium/heavy 7.8 / 22.9 / 11.8 mm), abdomen (- / 15.0 / 2.0) and shin (21.6 / 20.3 / 2.1). Those are the numbers to re-take first.

**PLAN-armor-refit** (`docs/plans/PLAN-armor-refit.md`, superseded 2026-10-20)

| Step | State |
|---|---|
| 1 Plate leaf, `DrapedChevron`, `end_radius` | on main (merge `d301174`) |
| 2 `armor_fit` basics, `armorBoundOutsideMm`, `armorEnvelopeExcessMm` | on main, untested; baseline logged only in `.handover` |
| 3 Mail and coverage | half done. `mailScales` / `mailGaps` exist but `buildSuitMeshes` does not use them. `scaleMailCovers` still lacks yoke and pelvis. `buildScaleMail`, `ScaleMailShape`, `undersuitRings`, `torsoRings`, `podScaleKeepOuts` are not deleted. It stopped on stop condition 2: the torso mail has gaps at the chest corners, yoke, pelvis and crotch, and the layer bound measured 15-31 mm against the 12.5 mm wanted |
| 4 Frontal stack (`pelvis_chevrons`, `frontStack`) | never started |
| 5 Draped pauldron and shin, conic shells, boot, harness re-cast; delete `armorReach` / `armorOvershoot` | never started |
| 6 R5 flame-meets-armour log, smoke | never started |
| 7 Scene scripts `armor_a..d`, art round | never started |

Two developer decisions carry over, per the status line: R1' (no hip ring; pelvis mail laps the thighs like a tasset) and R2' (one chevron stack from neck to crotch on uncut mail, a few mm proud; clipping when bent accepted).
R3 (heavy keeps the medium layout, heavy plates postponed), R4' (no dorsal ridge) and R5 (flames against armour measured, not asserted) were also set and are not revoked.

**PLAN-deep-heavy-shell** (`docs/plans/PLAN-deep-heavy-shell.md`, superseded 2026-10-05): nothing landed.
- There is no `buildShellPlate`, `buildOuterShell`, `outer_shell`, `dorsal_mount` or `shellCovers` in the tree.
- Its pod moves (D4) and housing stem are void: housings were removed and orbs now sit on stalks and L-brackets.
- Reusable ideas live only in the plan text: double-slab shell plates on four brackets, coverage of chest, upper arms, shins, boots and a two-plate chin guard, no thigh shells, an empty mount frame on the back's left, and no stripes yet.
- Its neck measurements (heavy visible neck about 165 mm, 7.5 % of height) predate the mannequin re-proportioning and are stale.

## 3. Open issues and playtest steps in this chapter

Armour and plates (`docs/issues/`):
- `26-10-11-00` Chest armour rings keep the untapered chest depth: a shelf over the abdomen, stepped bands at +89 look. Linked at `suit_mesh.hpp` l.464.
- `26-10-03-00` Heavy plate artifacts: T-slits under the chest cascade, strap whiskers at the neck, knee horns, collar spikes, elbow slivers; glow lips dot at 1080p. Item (c) is the dead ridge item.
- `26-10-01-03` Chevron lips too thick and bright; teardrop at the shin V; heavy shin raise leaves a bare ankle; pod notch cracks in the rear tube; shin shell open at the back with a black interior.
- `26-10-01-01` Plate contract and test gaps: tube literals, the untested "no chevrons" fallback, light pod direction pinned by probing, strap and band tested by counts only.
- `26-10-01-02` Suit-look taste: mushroom cap, slipper boots, feather upper arms, ribbed chest, helmet vs `deep_medium_suit_draft.png`, crest and chin tones.
- `26-10-10-04` Dark humanoid patches on the back of the mesh legs, on the thigh and shin mail; cause unknown.
- `26-10-05-00` Joint balls read as pink patches with jagged band edges; heavy boot pods hang off the shin with no bridge.
- `26-10-06-01` (c) Plain-undersuit taste: dark tone flattens form, V-wedge pelvis, pear-shaped heavy, ring abdomen, sphere helmet.
- `26-10-18-13` (a) A lone heavy at 50 m reads as a large medium; its side profile is a stack of parts.
- `26-09-28-06` The visor and undersuit colours need their own roles.
- `26-09-28-07` Mesh-mode test gaps and nits (plate offsets pinned only as "outside the shell"). Linked from `plate_mesh.hpp` l.48.
- Not filed: the owed tester pass on `armor_fit` / `DrapedChevron`.

Pack shell and orbs, which the armour must fit around:
- `26-10-20-07` Pack shell look: cowls lost the C-lip, shading streaks, dark on dark.
- `26-10-20-06` Pack shell sub-cell features; stow margin 0.17 mm.
- `26-10-20-03` (high) The light utility arm's ready path passes 53 mm through its bracket.
- `26-10-20-04` (high) The heavy's guns 18/21 pass through the pack body.
- `26-10-20-05` Ready paths graze the brackets on medium and heavy.
- `26-10-10-03` (c) Shoulder orbs on brackets read as antennae on light and medium.
- `26-10-12-02` The stowed launcher box reads as a pack slab; the shoulder flame column dominates.
- `26-10-01-04` Pods lit outside suit lighting; the pack reads as a bolted-on box.
- `26-10-01-15` Flames pass through arms and guns.
- `26-10-05-01` Measured residuals of the thruster, pack and carriers.

Gate, not look: `26-10-20-01` (high) `scripts/dependency-graph.sh --check` is red on main (sky, serve->shell). Any new rule lines are judged on a red baseline until it is fixed.

Playtest (`docs/PLAYTEST.md`):
- P-REN-02 Mesh figure: dark smooth figure, no pack, hard visor.
- P-REN-03 Proportions; armour off still reads three classes; waist and hips (known: 26-10-11-00); helmet vs the draft.
- P-REN-04 Joints and eyes.
- P-REN-05 Plates, the armour step itself: light harness, 2-chevron cap and bare limbs; medium and heavy mail neck to ankle under the cascade, 4-chevron pauldron, forearm hull and shin chevrons. Its "no pack" sub-step predates the pack shell.
- P-REN-07 Shading.
- P-REN-08 Friend or foe; three suits told apart at 50 m.
- P-REN-21 / 22 / 23 Pack shell shape, pack and flames, pack and weapon switch.

Backlog (`docs/backlog/`, human-owned):
- `small-thruster-update.md` asks for thicker medium and heavy shoes ("reads like extension of chin guards"), back-of-foot orbs moved in, and possibly a triangular cut-out in the foot armour.
- `plate-redesign-second-pass-light-and-thrusters.md` is the older draft, mostly delivered: plates on top of the body, the lower chevron further out, no upper-arm armour on the light, round orbs.
- `add-advanced-customizable-color-handling.md` covers the armour base and emissive colour roles.

Guidance and art sources:
- `guidance/unbound - armors - public summary.csv`:
  - `differences`: "silhouette of light/medium/heavy armor is distinct, notable difference in size".
  - `thrusters,general`: "build into armor, no big backpack jetpack".
  - `commonalities`: "a fair amount of emissive highlights".
- `guidance/unbound - fluff.csv` `design`: alliance "flowing forms, octopus-inspired", miners "layered forms, insect-inspired", mercs "basic geometric forms".
- `docs/art/deep-core-armor-design-language.md`:
  - §3.3 the Deep signature: scale mail, a chest chevron cascade, hexagonal limb plates, a dark undersuit at the joints.
  - §3.6 the heavy is additive: an appliqué double-layer shell on visible brackets over the medium's plates, plus the left mount frame.
  - §3.7 the light has scale plates only at the thrusters and the breastplate.
  - §4 shell plates are 2-3x the scale thickness.
- `guidance/` holds no `deviation-*.md` on the suit look.

## 4. Constraints the plan must respect

- **Dependency direction** (`docs/MAP.md`, `scripts/dependency_rules.txt` l.575-631):
  - Today's edges: `render:suit_mesh -> {plate_mesh, armor_fit, mount_mesh, loft_mesh, anatomy_mesh, mannequin_mesh, surface_nets, animation, modelling}`; `render:armor_fit -> {animation, modelling, plate_mesh, entity_vertex}`; `render:arm_mesh -> {plate_mesh, suit_mesh}`; `render:mount_mesh -> {animation:pack_shell, surface_nets, loft_mesh}`.
  - `animation` and `modelling` never depend on `render`; `modelling` depends on `common` only.
  - `armorEnvelopeExcessMm` sits in `suit_mesh` because placing it in `armor_fit` would make a cycle.
  - New rule lines need `scripts/dependency-graph.sh --check`, which is already red (26-10-20-01).
- **Presentation only**: no kernel-hash change. Armour, helmet and pack shell are never read by the sim.
  - `eye_height`, `shoulder_up`, `head_radius` and the body rows feed the sim. Re-proportioning them is a re-solve with a hash re-pin, outside an armour plan unless the developer says so.
- **Flame contracts** (`animation/thruster_firing.hpp`, `pack_shell.hpp`):
  - A flame is promised to clear only the drawn body `suitBody` (arms excluded) by `k_thruster_clearance_margin_mm`, plus the pack body.
  - The pack body (spine, cowls, bosses) is a flame obstacle carved so that every open jet cell stays open (`exhaustClearsPack` true for every allowed jet). The brackets are never obstacles.
  - Armour is not an obstacle. Anything standing past the drawn body can be crossed by a flame, and R5's log was never written.
  - A piece that should block flames, such as a heavy shell plate, would need its solid in `animation` (as `pack_shell` is) and the open-cell carve. That is a contract change.
- **Room for armour**:
  - The drawn body is the core inflated by half of `inflation` on torso and limbs (light/medium/heavy 20/40/60 mm, so 10/20/30 drawn) and by the full amount on head and foot (`drawnInflation`, `body.hpp`).
  - Arm, stow and flame clearances are proven on the full-inflation envelope (`envelopePart`), so the armour room on torso and limbs is about 10/20/30 mm.
  - `armorBoundOutsideMm` encodes exactly this bound. The shipped envelope test uses the looser `armorReach` (up to 5t + 12 on the chest) and keeps its exceedances as `[measured]` (`suit_mesh.hpp` l.333-345).
- **Keep-outs**: orbs, stalks, arm sockets (`armorKeepOutMm`, or `podKeepOuts` / `podScaleKeepOuts` today), the pack shell and brackets, and stows on `stow_floor_up` with a 0.17 mm margin at the cowl fillet.
- **Tests that pin today's look**. They are rewritten in the same commit as the contract changes. Per the developer's rule, tests pinning exact tuning values are deleted, not ported.
  - `src/unbound/render/suit_mesh_test.cc` (114 tests). Armour-specific: envelope, `ALimbSegmentCarriesItsArmour`, forearm hull, shin stack and rear tube, pauldron, torso spans, strap and band or cascade counts, harness buried in the pack, emissive lips exactly documented, `ScaleMailFollowsTheUndersuit...`, the `BuildScaleMailTest` and `PodKeepOutsTest` families, `ArmorOvershootTest`, the armour-empty kinds, hard-edged plates, left = mirrored right, deterministic.
  - `unbound/modelling/suit/armor_test.cc` (layout static_asserts, `scaleMailCovers`, `armorReach`) and the static_asserts in `armor.hpp`, which say the heavy equals the medium except `plate_thickness`. A heavy shell breaks that assert by design.
  - `tests/render_sim/suit_mesh_step_world_test.cc` (posed envelope via `armorReach`), `pack_shell_contract_test.cc`, `pack_shell_measure_test.cc`; `src/unbound/animation/pack_shell_test.cc`, `pack_shell_smoke_test.cc`; `src/unbound/render/mount_mesh_test.cc`.
  - `tools/scene_viewer/scene_viewer_smoke_test.cc`: a mesh-mode smoke per suit.
- **Scene scripts**:
  - Existing: `tools/scene_viewer/scenes/{deep_plates_*,plate_second_pass_a,suit_mesh_*,suit_shading_*,pack_shell_a_views}.sh`.
  - Shot flags: `--suit-model mesh --mesh-armor on|off`.
  - Gap: `--body-color` does not repaint the suit or pack (26-10-20-02), so no bright-primary shot is possible.
- **Docs rule**: comments and knowledge docs carry no history. Closing an issue deletes its file and every `ISSUE <id>` link.

## 5. Decisions for the developer

D1 What happens to `armor_fit` and `DrapedChevron`:
- (a) Delete both (about 900 lines plus BUILD and rule lines) and plan the armour on today's builders.
- (b) Keep and finish them: the owed tester pass first, then re-measure gaps on the plain undersuit with the `.handover` probe.
- (c) Keep only `armorBoundOutsideMm` (the honest envelope) and `armorKeepOutMm`, then delete the mail casts.

D2 Medium and heavy mail:
- (a) Keep the loft-ring mail as is and fix only 26-10-10-04 and 26-10-11-00 (taper the chest rings).
- (b) Re-try cast mail with arc-length columns, a sloped yoke axis and draped scales; this hit stop condition 2 before.
- (c) Drop full-body mail for now in favour of mail on limbs and a flat or painted torso until textures exist.
- (d) Answer the earlier questions first: is the yoke mailed, and are the crotch and inner thigh exempt under a tasset (R1')?

D3 The frontal chevron stack (R2'): build the one neck-to-crotch stack on uncut mail (refit step 4), or keep the 5+4 cascades and only fix 26-10-03-00 (a) and 26-10-01-03 (a) (thinner lips, darker seam glow).

D4 The heavy's identity (CSV "distinct silhouette", 26-10-18-13 (a), design doc §3.6):
- (a) No heavy pieces in this chapter (R3 stands).
- (b) Thicker plates and a bulkier pauldron and boot only.
- (c) A minimal appliqué kit: chest, upper-arm and shin shell plates on brackets, from the deep-heavy-shell plan text. The `armor.hpp` heavy=medium static_assert then goes, and a rule is needed on whether shells are flame obstacles (§4).
- (d) The full kit with the chin guard and the left mount frame. The mount frame collides with the bracket and arm issues 26-10-20-03/04/05.

D5 Light (§3.7): keep the harness, 2-chevron cap, forearm hull and shin plates, or reduce to plates at the thrusters and the breastplate.

D6 Small pieces to bundle or leave out:
- Close the shin shell back (26-10-01-03 (e)).
- Bridge the heavy boot pods (26-10-05-00 (b)).
- Thicker medium and heavy shoes (`small-thruster-update.md`).
- Delete the dead `armorReach` / `armorOvershoot` contracts, or replace them with `armorBoundOutsideMm` as the asserted envelope.

D7 Pack shell look (26-10-20-07) and the bracket and ready-path collisions (26-10-20-03/04/05): in this plan, since the armour sits against the pack, or in a separate pack and arm plan.

D8 Flames versus armour: keep R5 as a measured log only, or promise that armour standing past the drawn body never meets a fired flame.

D9 Taste items to settle before the plan:
- From 26-10-01-02 and 26-10-06-01 (c): helmet form vs the draft, crest and chin tones, joint-band size, undersuit tone.
- The two design-doc open decisions that touch this chapter: orange vs yellow emissive, and hazard stripes as decals (still "no stripes yet").

D10 Shape of the work: one High-pair plan, or a sequence. The old handover proposed landing the stack, pieces, flame log and smoke ahead of the mail, since they do not depend on the mail answer.
