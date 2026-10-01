# PLAN-plate-redesign-first-pass: scale mail, chevron guards, forearm hulls, a new helmet and team-coloured plates for the light and the medium

Status: ready
High pair: no (additive mesh generators and a palette remap; the risk is in the look, judged by the art critic and the developer over art rounds, as in PLAN-deep-plates)
Backlog source: docs/backlog/plate-redesign-first-pass.md (quoted in full under "The draft")
Concept sources:
- `csvs/unbound - armors - public summary.csv` row `commonalities`: "all armors share the some visual features. these are: thrusters, 'skiing'-boots and the multi-functional 3rd arm(-array). furthermore all armors have a fair amount of emissive highlights."
- same file, row `style`: "thrusters are permissive features, slightly glowing when inactive, brightly when active."
- `docs/art/deep-core-armor-design-language.md` 3.3 "Scale-mail: overlapping, staggered, angular plates ... Chest: a cascade of downward-pointing chevron plates running from sternum to abdomen ... Joints: clearly articulated. The dark undersuit shows at elbows, knees, hips, and waist."; 3.4 "A faceted, angular dome ... A cluster of about 6–8 small round yellow optics"; 1 "Undersuit: Dark flexible nanomaterial suit worn under all armor."
- `docs/art/deep/deep_medium_suit_draft.png`: the reference for the helmet (the draft: "This is the part where you shall stick to the artwork").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## The draft

Quoted from `docs/backlog/plate-redesign-first-pass.md` ("chin" means shin):

> * chin guards are 3 chevrons (pointing up), each is half the length of the lower leg length, overlap by 1/3rd of their length, i.e., they go over the knee, which is by design (knee joint cannot clip these)
> * all joint spheres are generally too large
> * though you might add spheres for the glutaeus
> * breast plate shall be removed for light, but whole breast and upper arms are covered in scale mail, i.e. overlapping small chevrons (pointing down, maybe 5cm width, 8cm length)
> * medium larger chevrons (pointing down) shall be more, from neck to groin, broadest chevrons at the chest, much smaller below, but also a bit smaller at the neck, in short, cover the body when standing without much visual gap.
> * medium neck armor can go away, undersuit is fine there
> * medium adds shoulder armor ontop of scales: 4 chevrons.. also make the chins have 4 chevrons, differentiating from the light, we have longer legs anyway
> * lower arms shall have one solid hull on the upper/outer side for both armors, where the elbow-side is elongated in a triangular shape to protect the elbow
> * back to the feet: the rear side shall always also have a full-metal tube (v shaped on top) that closes with the chevrons overlapping over them
> * light shall also have armored feet
> * the thrusters in the medium thin the sidewards shape comically. All thrusters will be movable parts (parallel/later plan) so the suit itself shall just provide the sockets. just make sure to have a place there, once the thrusters are there, without cutting into the model
> * helm shall have three optics left and three right in a slanted line. four for the medium, see artwork. You may in general spend more polygons on the helmet and try to model armor plates there. the grill for the mouth can go. ...
> * emissive parts shall always be where the chevrons overlapp -> there the plate shall glow in the player color, the rest of the armor shall default to team color in dulled metallic (so red and blue atm, but this will change to dark gray and dark blue). Bright emissives are the eyes. All thruster glow in bright effect color.
> * by extension, all light changes apply to medium, and all medium changes to heavy. Further heavy changes come in a follow up plan once we are happy with the first two sets of armor

Decisions taken with the developer on 2026-10-01 (recorded here, binding):
- D1. The medium's 4 shin chevrons cover the same span as the light's 3 (from 1/6 of the shin above the knee down to the ankle); each is therefore shorter than half a shin. The light's chevrons are exactly half a shin long.
- D2. The rear shin tube's "V on top" is a notch: its top edge is lowest on the rear centre line (room for the back of the thigh when the knee bends).
- D3. The forearm hull is centred between the outward side and the elbow's point side (in the forearm's frame: between `+x` and `-y`; at the ready pose the point of the elbow faces down and back, the inside of the bend faces up). The draft's literal "upper" side would put the elbow triangle into the bend.
- D4. Each side's optics lie on a straight line, the inner optic lowest, rising outward (a V seen from the front).
- D5. Without a team (team 0: roam, duel, FFA) the plates take the player's own colour, dulled the same way.
- D6. Only the large chevrons (torso, shoulder, shin) glow at their overlaps; scale mail and thigh plates do not.
- D7 (planner, from the draft's "might"): two gluteal spheres are drawn as undersuit inside the abdomen part (no new body part).
- D8 (planner): "player colour" is the body colour the suit is drawn with today (the roster colour, pulled toward the team hue by `teamTinted`); "effect colour" is the roster effect colour, as today.

## Goal

The light and the medium get the armour the developer described: scale mail on the light's breast and on every upper arm, a cascade of larger chevrons from neck to groin on the medium, chevron shin guards over the knee with a rear tube, one forearm hull with an elbow guard, armoured feet, smaller joints, a new helmet with slanted optic lines, and plates in the team colour with the player's colour glowing at every chevron overlap.
This replaces the first-pass plate bands of PLAN-deep-plates, which the developer judged against his vision after playtesting (backlog `housekeeping.md`, "playtest findings 10-01: redesign plates"), and it gives the colour roles the design language and the armour CSV ask for ("a fair amount of emissive highlights").
The heavy takes the medium's kit (its own shell is PLAN-deep-heavy-shell).

## Scope

- In:
  - `unbound/modelling/suit/armor.hpp`: the new `ArmorLayout` (fields below), its relations.
  - `src/unbound/render/suit_mesh.*`: `ChevronShape` gains `span` and `lip_tone` and accepts an upward point; new `buildTubeShell` with keep-out spheres; `podKeepOuts`; `armorOvershoot`; `buildSuitMeshes` rebuilt per part as below.
  - Colours (3D mesh model only): plates in the dulled team colour (player colour without a team), emissive tone in the player colour, faint glow on emissive seams, bright glow on the optics, a more metallic plate highlight.
  - `tests/render_sim/suit_mesh_step_world_test.cc`: the envelope with the guard overshoot.
- Out (non-goals and follow-ups):
  - The heavy's own changes (shell, dorsal mounts): PLAN-deep-heavy-shell.
  - Moving or re-modelling thrusters and pods (`docs/backlog/shoulder-thruster-redesign.md`): pods stay where `suitThrusters` puts them; the armour only keeps clear of them (keep-out spheres), so a moved pod moves its window with no other edit.
  - The team colours themselves (red/blue to dark gray/dark blue) and local colour overrides (`NEXT--4--add-advanced-customizable-color-handling.md`).
  - Scale mail on the medium's chest flanks beside the chevrons; scale mail on the light's abdomen; glow on scale laps (D6).
  - `body` and `capsule` suit models, the 2D backend, debris glow levels, hands, grippers, weapons, the pack (its slits keep their emissive tone and now glow faintly; nothing else changes on it).
  - No change to `BodyProportions`, bones, poses, physics, wire, config keys or key bindings.

## Current state

- `unbound/modelling/suit/armor.hpp` (PLAN-deep-plates `a8c4ae0`): `PlateBand`, `ArmorLayout` (`upper_arm`, `forearm`, `thigh`, `shin` bands, `limb_overlap_percent`, `chest_chevrons`, `abdomen_chevrons`, `chevron_overlap_percent`, `plate_thickness`, `shoulder_caps`, `neck_rings`, `helmet_facets`, `helmet_optics`, `boots`), `k_armor_layouts`, `armorLayout`, `detail::plateBandValid`, `detail::armorLayoutValid`, `detail::withPlateThickness`; test `armor_test.cc`.
- `src/unbound/render/suit_mesh.hpp` / `.cpp`: `buildLoft`, `buildFacetedSolid`, `buildFacetedLoft`, `PlateBandShape`/`buildPlateBand`, `ChevronShape`/`buildChevron` (wing ends fixed at `x = ±half.x·4/5`, `drop >= 0`), `NozzleShape`/`buildNozzle`/`nozzleOutlet`, `buildThrusterPod`/`thrusterPodOutlet`, `buildThrusterSockets`, `appendMesh`, `buildSuitMeshes` (26 parts, each in its bone's rest frame, every vertex inside the part's primitive within `k_suit_mesh_envelope_tolerance_mm`), `k_loft_segments` 12, `k_loft_rings` 6, `k_limb_taper` 4/5, `k_suit_mesh_vertex_max` 1500. Test `suit_mesh_test.cc` (1653 lines).
- Thruster pods and sockets are separate meshes (PLAN-thruster-pods `6d37528`); `suitThrusters`/`derivedThrusters` (`modelling/suit/suit_geometry.hpp`): the medium has one `k_boot_shin` pod per side on the rear of the shin at mid height (`forward = -leg_radius`), the heavy also a `k_boot_ankle` pod outside each ankle; the light has none. Today the shin band's arc is narrowed by bisection around the boot pod, which is what makes the medium's shin read thin from the side (the draft's "thin the sidewards shape comically").
- Palette: `suitMeshPalette(body_color, effect_color)` in `render/entity_visual_tuning.hpp` = `{body, effect, body·k_undersuit_tone_scale (0.5), effect}`; callers `entity_effects.cpp` (`addThrusters`, `addSuitBody`, `addFirstPersonArms`) and `debris.cpp`; the renderer passes `teamTinted(roster colour, team_id)` as `body_color` (`renderer3d_impl.cpp` lines ~349, ~585, ~1253). `EntityRenderer::addRigidMesh` gives only `MeshTone::k_emissive` faces the emissive term; `k_glow_suit_seam` (`render/glow_tuning.hpp`) is `GlowLevel::k_none`, so the chest and pack slits do not glow today. `k_suit_lighting` (`render/entity_shader_uniforms.hpp`) has `tone_specular = {0.20, 0.30, 0, 0}`. The optics are `k_secondary` (effect colour, unlit by glow).
- `teamColor`, `teamTinted` live in `render/visuals.hpp` (`:visuals`); `render:entity_effects` has no edge to `:visuals` (keep it so).
- ISSUES "Deep-plates leftovers": (d) "chevrons stop short of the flank" and (e) "plate/undersuit contrast depends on the tint" are addressed here; the shin-arc deviation and "shin undersuit ~0.62 r" become moot.
- PLAYTEST §GO is the current armour's section.

## Design

### Principle

Everything is built from `armorLayout`, `suitBody`, `suitSkeleton` and `suitThrusters`; no generator holds a position or size literal for a body part or a pod. Every vertex stays inside its part's primitive, with exactly two documented exceptions, the guards that reach past a joint by design: the shin chevrons reach above the knee and the forearm hull's elbow tip reaches past the elbow (`armorOvershoot`). Where armour lies, the undersuit loft is drawn thinner so that it never shows through.

### Layout data (`armor.hpp`, integer)

`ArmorLayout` is replaced by:

| Field | Light | Medium | Heavy | Meaning / source |
|---|---|---|---|---|
| `plate_thickness` | 6 mm | 9 mm | 10 mm | unchanged |
| `scale_width` | 50 mm | 50 mm | 50 mm | draft: "maybe 5cm width" |
| `scale_length` | 80 mm | 80 mm | 80 mm | draft: "8cm length" |
| `scale_overlap_percent` | 40 | 40 | 40 | was `limb_overlap_percent`; scale mail and the thigh band |
| `chest_scales` | true | false | false | draft: light breast in scale mail; the medium's breast is its chevrons |
| `thigh` | none | 3 x 8, 100 | 3 x 8, 100 | unchanged |
| `chest_chevrons` | 0 | 5 | 5 | draft: breast plate removed on the light; "shall be more" on the medium (was 4); engineering count |
| `abdomen_chevrons` | 0 | 4 | 4 | "from neck to groin" (was 3); engineering count |
| `chevron_overlap_percent` | 30 | 30 | 30 | unchanged; torso and shoulder cascades |
| `neck_chevron_span_percent` | 70 | 70 | 70 | top chest chevron: "a bit smaller at the neck" |
| `chest_chevron_span_percent` | 90 | 90 | 90 | the other chest chevrons: "broadest at the chest" (was 80) |
| `abdomen_top_span_percent` | 70 | 70 | 70 | "much smaller below" |
| `abdomen_bottom_span_percent` | 50 | 50 | 50 | linear taper toward the groin |
| `shoulder_chevrons` | 0 | 4 | 4 | draft: "medium adds shoulder armor ontop of scales: 4 chevrons" |
| `shin_chevrons` | 3 | 4 | 4 | draft |
| `helmet_facets` | 12 | 12 | 12 | "more polygons on the helmet" (was 8) |
| `helmet_optics` | 6 | 8 | 8 | draft: three per side, four for the medium |
| `helmet_crest_plates` | 3 | 4 | 4 | "model armor plates there" (artwork: plates over the crown); engineering count |

Spans are a percentage of the torso part's half width at which a chevron's wing ends. Removed fields: `upper_arm`, `forearm`, `shin` (every suit now has upper-arm scale mail, a forearm hull, shin chevrons and a rear tube), `shoulder_caps` (replaced by `shoulder_chevrons`), `neck_rings` (draft: "neck armor can go away"), `boots` (draft: "light shall also have armored feet": every suit has boots).

### Builders (`suit_mesh.hpp`)

- `buildChevron` generalised: `span` (where the wing ends, share of `half.x`, was fixed 4/5) and `lip_tone` (the tone of each wing's bottom face, the visible step where it laps the next); `drop < 0` gives a chevron pointing up. With the defaults (`span = 0.8f`, `lip_tone = k_primary`, `drop >= 0`) the output is identical to today's.
- `buildTubeShell`: a faceted partial tube along a segment, its facets separate closed slabs, its start edge a V (a tip past the start or a notch into the shell), cut around keep-out spheres. Used for the forearm hull (tip at the elbow) and the rear shin tube (notch at the knee).
- `podKeepOuts(suit, bone)`: one sphere of twice the pod radius about each pod riding `bone`. Twice the radius contains the pod's ball, its bell in every gimbal direction (rim at about 1.66 r) and its socket collar (about 1.95 r), so the armour leaves the pod's whole swing free.
- `armorOvershoot(suit, kind)`: how far the shin and forearm guards reach past their part's near joint.

Internal helpers in `suit_mesh.cpp` (anonymous namespace, tested through `buildSuitMeshes`): a rigid transform of a mesh into a frame (positions and normals rotated, winding kept for a right-handed basis), and a positive non-uniform scale (positions scaled, normals by the inverse scale and renormalised, winding kept).

### Per part (`buildSuitMeshes`)

`A = armorLayout(suit)`, `t = A.plate_thickness`, `r` the part's radius, `a`/`b` a segment part's ends, `u` the unit direction `a -> b`, `L = |b - a|`.

| Part | Armour | Undersuit |
|---|---|---|
| Joint spheres (`k_shoulder_joint`, `k_elbow_joint`, `k_wrist_joint`, `k_hip_joint`, `k_knee_joint`) | medium/heavy shoulder: `A.shoulder_chevrons` chevrons (pauldron, below) | a sphere loft of radius `k_joint_draw_share · r` (draft: "too large"); the knee's radius is also at most the shin guard's inner clearance `g` (below) |
| `k_chest` | light: scale mail; medium/heavy: `A.chest_chevrons` chevrons; no slits any more | as today, front pulled back under the armour |
| `k_abdomen` | `A.abdomen_chevrons` chevrons | as today, plus two gluteal spheres (D7) |
| `k_neck` | none | a straight circular loft of radius `r` |
| `k_upper_arm` | scale mail on every suit | thinned under it |
| `k_forearm` | the hull with the elbow tip | thinned under it |
| `k_thigh` | `A.thigh` band, its knee-side end above the shin guard | as today |
| `k_shin` | `A.shin_chevrons` chevrons pointing up over the front, the rear tube with its notch, both clear of every pod keep-out | thinned under both |
| `k_foot` | the boot shell on every suit | replaced by the shell |
| `k_head` | dome, brow chevron, two cheek plates, `A.helmet_crest_plates` crest plates; no grille | none |
| `k_visor` | `A.helmet_optics` optics in two slanted lines, `k_emissive` | none |
| `k_backpack` | unchanged | unchanged |

Geometry, part by part (exact rules for the Doxygen are in the API sketch):

- Scale mail on a limb (`k_upper_arm`): `buildPlateBand` with `start`/`end` `r / 2` (at most `L / 3`) in from `a` and `b`, `radius = r`, `side` the arm's outward side (`+x`, as today), `arc = 1`, `overlap = A.scale_overlap_percent / 100`, `thickness = t`, `plates = max(3, round(2 π r / scale_width))`, `rows = max(1, round(band_length · (1 + overlap) / scale_length))`. The rows lap toward `b`, so each row covers the upper point of the next and the visible lower outline of every plate is a downward chevron.
- Scale mail on the light's chest: `buildPlateBand` on the vertical segment through the chest box's centre from `t` below its top face to `3 t` above its bottom face, `radius = half.x`, `side = +z`, `arc = 1/2` (the front from flank to flank), counts as above with `2 π r · arc` measured at `radius = half.x`; then every vertex's `z` (and the normals) scaled by `half.z / half.x`, so the band follows the chest's inscribed ellipse and stays inside the box. Undersuit: every chest ring but the shared one has its front (`z > 0`) half scaled into the ellipse of factor `cos(D/2) - 3 t / half.x`, `D = π / plates` (inside the scales' inner faces including the lap drop).
- Torso chevrons (medium/heavy): the chest cascade runs from `t` below the chest's top face to `3 t` above its bottom face; the abdomen's from 13/20 of its half height above its centre (as today) to `t` above its bottom face. Each lapping over the next by `A.chevron_overlap_percent` of its pitch (as today). Spans: chest chevron 0 `neck_chevron_span_percent`, the others `chest_chevron_span_percent`; abdomen chevron `k` of `n` linear from `abdomen_top_span_percent` (k = 0) to `abdomen_bottom_span_percent` (k = n - 1; one chevron takes the top value). Every chevron but the last of its part has `lip_tone = k_emissive` (D6, the overlap glows); the last has `k_primary`. The undersuit pull-back rule of today holds against each chevron's own outer chord (from `half.z` on the centre line to `half.z · sqrt(1 - span²)` at `x = ±span · half.x`).
- Pauldron (`k_shoulder_joint`, `A.shoulder_chevrons > 0`): a cascade of that many chevrons (span 0.8, `drop = height / 2`, overlap `A.chevron_overlap_percent`, all but the lowest with an emissive lip) built in a virtual box of half extents `(3/4 R, 3/5 R, 4/5 R)` centred on the joint centre, `R` the joint's primitive radius, then rotated into the joint's frame so that the box's `+z` is `unit(+x + y)` (outward and up, mirrored on the left by the mirror rule), its `+y` is `unit(y - x)` and its `+x` is `+z` (forward). The box is chosen so that every chevron vertex lies inside the sphere of radius `R`: the cascade runs from near the top of the shoulder down over its outer side.
- Shin chevrons (`k_shin`): `n = A.shin_chevrons`, `R = r` (the shin's radius). The stack spans from `s_top = -L/6` (above the knee, along `u` from `a`) to `s_bottom = L` (the ankle), raised by the smallest whole millimetre for which no chevron vertex lies inside a sphere of `podKeepOuts(suit, shin bone)` (only the heavy's ankle pods raise it). `S = s_bottom - s_top`; chevron length `l = S / (1 + (n - 1) · 2/3)` (overlap one third of a chevron, pitch `2 l / 3`; for the light `l = L / 2` exactly, D1). Chevron `k` (0 at the top) spans `[s_top + k · 2l/3, s_top + k · 2l/3 + l]`, its point on the front centre line at the top of that span, its wing ends `l / 2` lower; built as `buildChevron` with `half = (R, S/2, R)` in a virtual box whose `+y` is `-u` and `+z` the shin frame's `+z` (front) made orthogonal to `u`, `span = 0.8`, `height = l / 2`, `drop = -l / 2`, `thickness = t`, lip emissive on all but the lowest. The upper chevron laps over the lower one.
- Shin guard inner clearance: `g = 2 R / √5 - 2 t - 1 mm` (the wing's outer chord passes `2R/√5` from the axis; minus the wing and its tuck). The knee's drawn sphere radius is `min(k_joint_draw_share · r_knee, g)`; every ring of the thigh's undersuit loft whose distance from the knee along the thigh is at most `armorOvershoot(suit, k_shin)` has radius at most `g`.
- Rear shin tube: `buildTubeShell` with `start = a + R u`, `end = b`, `radius = R - 2 t`, `side` the shin frame's `-z` (rear) made orthogonal to `u`, `arc = 3/4` (front edges 45° either side of the front, inside the chevron wings that end 53° either side: the wings lap over the tube, draft "closes with the chevrons overlapping over them"), `facets = 8`, `thickness = t`, `start_point = -R` (D2: the notch, `R` deep on the rear centre line), keep-out `podKeepOuts(suit, shin bone)`. On the medium the rear facets' top pieces fall away above its boot pod, so the pod sits in the notch; on the heavy the outer facets are also cut around the ankle pod.
- Thigh band: its knee-side end lies `max(r / 2, armorOvershoot(suit, k_shin) + t)` from the knee (at most `L_thigh / 3`); hip side `r / 2` as today.
- Forearm hull: `buildTubeShell` with `start = a`, `end = b - (r / 2) u` (at most `L / 3`), `radius = r`, `side = unit(+x - y)` made orthogonal to `u` (D3), `arc = 1/2`, `facets = 6`, `thickness = t`, `start_point = r_elbow` (the elbow joint's primitive radius, so the tip covers the elbow), no keep-out. `armorOvershoot(suit, k_forearm) = r_elbow`.
- Undersuit under a shell or band: every limb loft ring has radius at most `min` over the armour on that part of `radius · cos(D/2) - 2 t` (`D` the angular step of the band or shell; for the tube use its `radius`), and for the shin also at most `g`; otherwise the taper rule of today.
- Boots: today's medium boot shell rule on every suit.
- Gluteal spheres (`k_abdomen`): two `k_undersuit` sphere lofts (`buildLoft`, `k_loft_rings` rings, `k_loft_segments` points) of radius `ρ = min(half.x, half.y, half.z) / 2` at `(±half.x / 2, -half.y + ρ, -half.z + ρ)` from the abdomen box's centre (rear, bottom): inside the box.
- Helmet (`k_head`, bone frame, head sphere radius `h`): the dome is `buildFacetedLoft` of `A.helmet_facets` sides through `k_helmet_rings` rings of the head ovoid, scaled to lie at least `2 t` inside the head sphere; on it, each a separate closed hard-edged `k_primary` solid lying between the dome and the head sphere: a brow chevron (`buildChevron`, point down on the centre line) across the forehead just above the optics; two mirrored cheek plates from below each optic line's outer end down and forward to the chin centre line, meeting there in a downward point (the artwork's mandible; the grille is gone); `A.helmet_crest_plates` elongated hexagonal plates along the sagittal centre line from the brow over the crown toward the back, each lapping over the next toward the back. Shapes otherwise follow `docs/art/deep/deep_medium_suit_draft.png`; the art critic compares.
- Optics (`k_visor`, D4): per side `A.helmet_optics / 2` closed hexagonal prisms through the visor box's depth, centres evenly spaced on the straight line from `(±half.x / 5, -half.y / 2)` to `(±half.x · 4/5, +half.y / 2)` of the box's front, radius `min(2/5 · spacing, half.y / 2)`, all `k_emissive`.

### Colours (3D, `mesh` model only)

| Tone | Today | Now | Source |
|---|---|---|---|
| `k_primary` (plates) | body colour | `suitArmorColor(team_id, roster colour)`: `dulledArmorColor(teamColor(team_id).value_or(roster colour))` | draft "team color in dulled metallic"; D5 |
| `k_secondary` (pod bell and socket floors) | effect colour | unchanged | |
| `k_undersuit` | body colour × 0.5 | armour colour × `k_undersuit_tone_scale` | relation kept |
| `k_emissive` (chevron lips, pack slits, optics) | effect colour | the body colour as passed today (`teamTinted`, D8) | draft "glow in the player color" |

- `dulledArmorColor(c)`: `y = 0.2126 r + 0.7152 g + 0.0722 b`; each channel `(y + (c - y) · k_armor_saturation) · k_armor_value`; alpha kept. `k_armor_saturation = 0.5`, `k_armor_value = 0.75` (engineering, tuned in art rounds), in `render/entity_visual_tuning.hpp`.
- Metallic: `k_suit_lighting.tone_specular[k_primary]` 0.20 → 0.35 (its static_assert keeps it at most 0.5).
- Glow: `k_glow_suit_seam` `k_none` → `k_faint` (every suit mesh draw: the chevron lips and the pack slits glow faintly); new `k_glow_suit_optics = GlowLevel::k_bright`, used for the `k_visor` part's draw in `addSuitBody` and `addFirstPersonArms` (draft: "Bright emissives are the eyes"). Thruster outlets and flames keep their effect colour and levels ("All thruster glow in bright effect color" already holds).
- Plumbing: `suitArmorColor` lives in `render/visuals.hpp` (it needs `teamColor`); the renderer computes it and passes it down. `addSuitBody`, `addFirstPersonArms` and `addThrusters` gain `SDL_FColor armor_color` right after `body_color`; `DebrisSuit` gains `RenderColor armor_color`. Every `suitMeshPalette` call passes it. `body` and `capsule` keep drawing with `body_color` exactly as before.

### Files and dependency direction

- `unbound/modelling/suit/armor.hpp`, `armor_test.cc`.
- `src/unbound/render/suit_mesh.hpp/.cpp`, `suit_mesh_test.cc`; `entity_visual_tuning.hpp` (+ its test), `visuals.hpp` (+ `visuals_test.cc`), `glow_tuning.hpp`, `entity_shader_uniforms.hpp`, `entity_effects.hpp/.cpp`, `debris.hpp/.cpp`, `renderer3d_impl.cpp`; `tests/render_sim/suit_mesh_step_world_test.cc`.
- No new target, no new dependency edge. `render:suit_mesh` already depends on `modelling` (`suitThrusters`, `thrusterBone` come from `modelling:suit`). `entity_effects` stays off `:visuals`.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| layout table | above | `armor.hpp` | draft and engineering, as stated per row |
| `k_suit_mesh_vertex_max` | 4000 (was 1500) | `suit_mesh.hpp` | engineering: the light's chest scale mail is ~66 plates of 36 vertices plus its loft |
| `k_joint_draw_share` | 3/5 | `suit_mesh.hpp` | draft "too large"; engineering: just under the thinned limb undersuit |
| `k_helmet_rings` | 10 | `suit_mesh.hpp` | draft "more polygons on the helmet" (was `k_loft_rings`, 6) |
| shin stack | top `L/6` above the knee, length `l = S / (1 + (n-1)·2/3)` | `suit_mesh.cpp` | draft: half a shin, 1/3 overlap, over the knee; D1 |
| tube | radius `R - 2t`, arc 3/4, 8 facets, notch `R`, starts `R` below the knee | `suit_mesh.cpp` | draft; D2; engineering (front edges inside the 53° wing ends) |
| hull | arc 1/2, 6 facets, tip `r_elbow` | `suit_mesh.cpp` | draft; D3; engineering |
| pod keep-out | 2 × pod radius | `suit_mesh.cpp` | engineering: contains ball, gimballed bell and collar |
| pauldron box | `(3/4, 3/5, 4/5) R`, tilted 45° | `suit_mesh.cpp` | engineering: inside the joint sphere |
| `k_armor_saturation`, `k_armor_value` | 0.5, 0.75 | `entity_visual_tuning.hpp` | draft "dulled"; engineering |
| primary specular | 0.35 | `entity_shader_uniforms.hpp` | draft "metallic"; engineering |
| `k_glow_suit_seam`, `k_glow_suit_optics` | `k_faint`, `k_bright` | `glow_tuning.hpp` | draft; armour CSV "emissive highlights" |

### Public API sketch

```cpp
// unbound/modelling/suit/armor.hpp  (replaces ArmorLayout; PlateBand and plateBandValid stay)

/// \brief The armour a suit's body meshes carry. Counts of 0 and `false` mean "none". Spans are
///   the percentage of a torso part's half width at which a chevron's wing ends.
struct ArmorLayout {
    MilliMeterI32 plate_thickness;
    MilliMeterI32 scale_width;
    MilliMeterI32 scale_length;
    U8 scale_overlap_percent;
    bool chest_scales;
    PlateBand thigh;
    U8 chest_chevrons;
    U8 abdomen_chevrons;
    U8 chevron_overlap_percent;
    U8 neck_chevron_span_percent;
    U8 chest_chevron_span_percent;
    U8 abdomen_top_span_percent;
    U8 abdomen_bottom_span_percent;
    U8 shoulder_chevrons;
    U8 shin_chevrons;
    U8 helmet_facets;
    U8 helmet_optics;
    U8 helmet_crest_plates;
    constexpr bool operator==(ArmorLayout const&) const = default;
};

/// \brief The Deep armour layout of `suit`: `k_armor_layouts[suit]`.
/// \pre `suit` valid.
/// \detail Static_asserted for every suit: `plate_thickness > 0`; `0 < scale_width <=
///   scale_length`; `scale_overlap_percent < 100` and `chevron_overlap_percent < 100`; the thigh
///   band valid (`plateBandValid`); every span in (0, 100); `neck_chevron_span_percent <=
///   chest_chevron_span_percent`; `abdomen_bottom_span_percent <= abdomen_top_span_percent <=
///   chest_chevron_span_percent`; the breast is covered exactly one way (`chest_scales` exactly
///   when `chest_chevrons == 0`); `abdomen_chevrons > 0` only with `chest_chevrons > 0`;
///   `shin_chevrons >= 1`; `helmet_facets >= 6`; `helmet_optics` even and in [6, 8];
///   `helmet_crest_plates >= 1`. Across suits: the light has `chest_scales`, no chevrons on chest,
///   abdomen or shoulders and no thigh band; the medium has more shin chevrons and more optics
///   than the light; the heavy's layout equals the medium's in every field but
///   `plate_thickness`, which is not smaller.
[[nodiscard]] constexpr ArmorLayout armorLayout(suit::SuitType suit);
```

```cpp
// src/unbound/render/suit_mesh.hpp  (changes and additions)

/// \brief The most vertices one body part's mesh may have.
inline constexpr std::size_t k_suit_mesh_vertex_max = 4000;
/// \brief A joint sphere's drawn radius as a share of its primitive radius.
inline constexpr float k_joint_draw_share = 3.0f / 5.0f;
/// \brief Rings of the helmet dome's faceted loft.
inline constexpr int k_helmet_rings = 10;

/// \brief One chevron on the front (`+z`) of a box centred on the origin with half extents
///   `half` (x right, y up, z forward): its point on the centre line at height `top_y - drop`,
///   its two ends at `x = ±(span · half.x)` and height `top_y`, `height` tall. `drop < 0`: the
///   point is above the ends (a chevron pointing up).
struct ChevronShape {
    std::array<float, 3> half{};
    float top_y = 0.0f;
    float drop = 0.0f;
    float height = 0.0f;
    float thickness = 0.0f;
    float span = 0.8f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone lip_tone = MeshTone::k_primary;
};

/// \brief Two mirrored, closed, hard-edged wings.
/// \pre every half extent, `height` and `thickness` positive; `0 < span < 1`; `max(top_y, top_y
///   - drop) <= half.y`; `min(top_y, top_y - drop) - height >= -half.y`; `2 * thickness <=
///   half.z * (1 + e)` with `e = sqrt(1 - span²)`. Returns an empty mesh when a half extent,
///   `height` or `thickness` is not positive or `span` is outside (0, 1).
/// \detail As today with `4/5` replaced by `span` and the end depth `3/5 · half.z` by `e ·
///   half.z` (the inscribed ellipse's depth at `x = span · half.x`): the right wing's outer
///   surface runs from the centre line (lower edge on `z = half.z`) to its end (lower edge at `z =
///   e · half.z`); its upper edge is `thickness` further in than its lower edge; its inner surface
///   is the outer moved by `thickness` along `-z`, its inner lower edge also `min(2 * thickness,
///   height / 2, outer height + half.y)` lower (the lip). The wing's bottom face (the lip, facing
///   down and forward) is two triangles whose 6 vertices have `lip_tone`; the other 30 vertices
///   of the wing have `tone`. Any sign of `drop`: the point's edges are `drop` lower than the
///   ends' (higher for `drop < 0`). Left wing = right wing mirrored in `x`, winding kept outward.
///   Every vertex inside the box. `vertices = 72`, `triangles = 24`. With `span = 0.8`, `lip_tone
///   == tone` and `drop >= 0` the mesh is the one of before this plan, vertex for vertex.
[[nodiscard]] EntityMeshData buildChevron(ChevronShape const& chevron);

/// \brief A sphere the armour keeps out of (mm, the frame of the mesh being built).
struct KeepOutSphere {
    std::array<float, 3> center{};
    float radius = 0.0f;
};

/// \brief A faceted partial tube on the segment `start` -> `end` (mm), centred around the unit
///   direction `side` (orthogonal to the segment), with a V-shaped start edge.
struct TubeShellShape {
    std::array<float, 3> start{};
    std::array<float, 3> end{};
    std::array<float, 3> side{};
    float radius = 0.0f;
    float arc = 1.0f;         ///< share of the circumference, (0, 1]
    int facets = 2;           ///< even, >= 2
    float thickness = 0.0f;
    float start_point = 0.0f; ///< > 0: a tip past `start`; < 0: a notch into the shell
    MeshTone tone = MeshTone::k_primary;
};

/// \brief The shell's facets as separate closed, hard-edged slabs, each cut around `keep_out`.
/// \pre `facets >= 2` and even; `0 < arc <= 1`; `0 < thickness < radius`; `start != end`; `side`
///   unit and orthogonal to the segment; `start_point > -L` (`L = |end - start|`); every sphere
///   radius positive. Returns an empty mesh when `facets < 2`, `facets` odd, `radius <= 0`,
///   `thickness <= 0` or `start == end`. A non-unit or non-orthogonal `side` is unspecified.
/// \detail With `u` the unit direction start -> end, angle `θ` about the segment measured from
///   `side` (positive toward `cross(u, side)`), `H = π · arc`: facet `k` (`k = 0 .. facets - 1`)
///   spans `θ ∈ [-H + 2Hk/facets, -H + 2H(k+1)/facets]`; `θ = 0` is a facet boundary. The start
///   profile is `p(θ) = -start_point · (1 - |θ| / H)` along `u` from `start` (so the centre line
///   reaches `-start_point`, the shell's two outer edges `0`). A facet's outer face is the planar
///   quad with corners on the circle of `radius` at its two boundary angles, at along-coordinates
///   `p(θ)` and `L`; its inner face is the outer moved `thickness` toward the segment along the
///   facet's inward normal; four side quads close it (`buildFacetedSolid`, 24 vertices, 12
///   triangles). Keep-out: for every sphere whose distance from the facet's slab cross-section
///   (the facet extruded along the segment's line) is below its radius, the facet loses the
///   along-interval `[c - ρ, c + ρ]` (`c` the sphere centre's along-coordinate, `ρ` its radius);
///   the remaining intervals become separate slabs with flat (perpendicular) cut edges; a piece
///   that would keep any of the start profile while it also touches a removed interval (the
///   interval's lower bound below `max(0, -start_point) + 1 mm`) is dropped, so the facet then
///   starts at the interval's upper bound; pieces shorter than 1 mm are dropped. Without keep-out
///   `vertices = 24 · facets`, `triangles = 12 · facets`; each cut adds or removes whole slabs of
///   24 vertices. Every vertex is within `radius` (1e-3 mm) of the segment's line, its
///   along-coordinate in `[min(0, -start_point), L]`, and at least 0 mm outside every keep-out
///   sphere. Each slab closed, counter-clockwise seen from outside; all vertices `tone`. The mesh
///   is mirror-symmetric in the plane through the segment and `side`.
[[nodiscard]] EntityMeshData buildTubeShell(TubeShellShape const& shell,
                                            std::span<KeepOutSphere const> keep_out);

/// \brief The keep-out spheres of every pod of `suitThrusters(suit)` whose `thrusterBone` is
///   `bone`, in suit order, in that bone's rest frame (origin `suitSkeleton(suit).joint[bone]`,
///   axes `(right, up, forward)`): centre the pod's centre, radius twice the pod's radius. Empty
///   when no pod rides `bone`.
/// \pre `suit` valid.
[[nodiscard]] std::vector<KeepOutSphere> podKeepOuts(suit::SuitType suit, Bone bone);

/// \brief How far (mm) `kind`'s armour reaches past the part's near joint `a`, against its
///   segment direction: `k_shin`: `L / 6` (the shin chevrons over the knee, `L` the shin's
///   length); `k_forearm`: the elbow joint part's primitive radius (the hull's elbow tip); 0 for
///   every other kind.
/// \pre `suit` valid.
[[nodiscard]] float armorOvershoot(suit::SuitType suit, BodyPartKind kind);
```

`buildSuitMeshes(suit)`'s `\detail` keeps its general clauses (order, bone frames, not empty, at most `k_suit_mesh_vertex_max` vertices, unit normals, valid tones, outward winding, every `k_primary`/`k_secondary`/`k_emissive` triangle hard-edged, every undersuit loft smooth, left mirrors right, the chest's lowest and the abdomen's highest ring coincide, deterministic) and the `k_backpack` clause, and replaces every other per-kind clause with these (`A = armorLayout(suit)`, `t`, `r`, `a`, `b`, `u`, `L` as in the Design):

```cpp
///   - Envelope: every vertex, moved into the body frame, lies inside or within
///     `k_suit_mesh_envelope_tolerance_mm` of the part's primitive solid; for `k_shin` and
///     `k_forearm` instead of the capsule `a`-`b` the capsule from `a - armorOvershoot(suit,
///     kind) · u` to `b` of the same radius.
///   - Joint spheres: only `k_undersuit` vertices, except a `k_shoulder_joint` when
///     `A.shoulder_chevrons > 0`; the undersuit sphere's ring points lie on the sphere of radius
///     `k_joint_draw_share · r` about the part's centre (the knee: `min(k_joint_draw_share · r,
///     g)`, `g = 2 R / √5 - 2 t - 1` with `R` the shin's radius). With `A.shoulder_chevrons > 0`
///     the shoulder joint also has exactly `72 · A.shoulder_chevrons` chevron vertices, all within
///     the part's radius of its centre, every one of them at or above the centre's height minus
///     `r / 5` and at most `r / 5` inward of the centre (`x >= -r / 5` on a right part); exactly the lip vertices of all
///     but the lowest chevron are `k_emissive`, `12 · (A.shoulder_chevrons - 1)` of them.
///   - `k_chest`: no `k_emissive` vertex unless it is a chevron lip. With `A.chest_scales`: the
///     loft and `buildPlateBand` scale mail, `36 · rows · plates` `k_primary` vertices with
///     `plates = max(3, round(π · half.x / A.scale_width))` and `rows = max(1, round(H · (1 +
///     A.scale_overlap_percent / 100) / A.scale_length))`, `H` the band's height (`half.y · 2 - 4 t`),
///     every scale vertex with `z > 0` within the chest's inscribed ellipse (`(x / half.x)² + (z /
///     half.z)² <= 1`, 0.5 mm); no undersuit vertex with `z > 0` outside the ellipse of factor
///     `cos(π / (2 plates)) - 3 t / half.x` (shared ring excepted). With `A.chest_chevrons > 0`:
///     the loft and `72 · A.chest_chevrons` chevron vertices; chevron 0 has span
///     `A.neck_chevron_span_percent / 100`, the others `A.chest_chevron_span_percent / 100`; the
///     cascade runs from `t` below the top face to `3 t` above the bottom face; exactly the lips
///     of all but the last are `k_emissive`.
///   - `k_abdomen`: the loft, two `k_undersuit` gluteal sphere lofts of radius `ρ = min(half.x,
///     half.y, half.z) / 2` at `(±half.x / 2, -half.y + ρ, -half.z + ρ)` from the box centre, and
///     `72 · A.abdomen_chevrons` chevron vertices (spans linear from `abdomen_top` to
///     `abdomen_bottom`, from 13/20 of the half height above the centre to `t` above the bottom
///     face; lips of all but the last `k_emissive`).
///   - `k_neck`: only `k_undersuit` vertices, a straight circular loft of radius `r`.
///   - `k_upper_arm`: the loft and `buildPlateBand` scale mail of `rows · plates` plates with
///     `plates = max(3, round(2 π r / A.scale_width))`, `rows = max(1, round(B · (1 +
///     A.scale_overlap_percent / 100) / A.scale_length))`, `B` the band's length (`start`/`end`
///     `min(r / 2, L / 3)` in from `a` and `b`), `side` `+x`; no `k_emissive` vertex.
///   - `k_forearm`: the loft and `buildTubeShell({a, b - min(r / 2, L / 3) u, side, r, 1/2, 6,
///     t, r_elbow, k_primary}, {})` with `side = unit(+x - y)` made orthogonal to `u`
///     (`r_elbow` the elbow joint part's radius): exactly 144 `k_primary` vertices; the tip vertex
///     lies `r_elbow` behind `a` along `-u`.
///   - `k_thigh`: as today, the band's knee-side end `min(L / 3, max(r / 2,
///     armorOvershoot(suit, k_shin) + t))` from `b`; every loft ring whose distance from `b` is at
///     most `armorOvershoot(suit, k_shin)` has radius at most `g`.
///   - `k_shin`: the loft; `72 · A.shin_chevrons` chevron vertices pointing up on the front
///     (`+z` side) whose stack runs from `L / 6` above `a` (along `-u`) to `b`, raised from `b`
///     only as far as needed to clear `podKeepOuts(suit, shin bone)` (whole millimetres), each
///     chevron `l = S / (1 + (n - 1) · 2 / 3)` long, consecutive tops `2 l / 3` apart, the higher
///     lapping over the lower, lips of all but the lowest `k_emissive`; and `buildTubeShell({a + R
///     u, b, side, R - 2 t, 3/4, 8, t, -R, k_primary}, podKeepOuts(suit, shin bone))`, `side` the
///     rear (`-z`) made orthogonal to `u`. No shin vertex lies inside a `podKeepOuts` sphere. No
///     `k_secondary` vertex. Every loft ring has radius at most `g` and at most `(R - 2 t) cos(3 π
///     / 32) - 2 t`.
///   - Under every band, hull and tube: every loft ring of that part has radius at most the
///     shell's `radius · cos(D / 2) - 2 t` (`D` its angular step); otherwise today's taper.
///   - `k_foot` (every suit): only a closed `buildFacetedLoft` boot shell of `k_primary`, its
///     lowest vertices on the box's bottom face.
///   - `k_head`: only `k_primary` vertices (no grille), hard-edged, in `4 + A.helmet_crest_plates`
///     closed solids (connected components): the dome, the brow chevron's two wings, two cheek
///     plates and the crest plates; every vertex within the head sphere; the dome's vertices at
///     least `2 t` inside it.
///   - `k_visor`: only `k_emissive` vertices, in `A.helmet_optics` closed hard-edged solids, half
///     on each side of `x = 0`; on each side the solids' centroids lie on one straight line (1 mm)
///     and their height rises strictly with `|x|`.
```

```cpp
// src/unbound/render/entity_visual_tuning.hpp

/// \brief Saturation kept by `dulledArmorColor` (engineering).
constexpr double k_armor_saturation = 0.5;
/// \brief Brightness kept by `dulledArmorColor` (engineering).
constexpr double k_armor_value = 0.75;

/// \brief `c` as dull metal: with `y = 0.2126 r + 0.7152 g + 0.0722 b`, each channel `(y + (c -
///   y) · k_armor_saturation) · k_armor_value`; alpha kept. Pure. A gray stays gray (scaled by
///   `k_armor_value`); black stays black; no channel exceeds `max(r, g, b)` of `c`.
[[nodiscard]] constexpr SDL_FColor dulledArmorColor(SDL_FColor c);

/// \brief The four-tone palette of every generated suit mesh draw (`MeshTone` order): primary
///   `armor_color`; secondary `effect_color`; undersuit `armor_color` with RGB scaled by
///   `k_undersuit_tone_scale` (alpha kept); emissive `identity_color`. Pure.
[[nodiscard]] constexpr std::array<SDL_FColor, 4> suitMeshPalette(SDL_FColor armor_color,
                                                                  SDL_FColor identity_color,
                                                                  SDL_FColor effect_color);
```

```cpp
// src/unbound/render/visuals.hpp

/// \brief The plate colour of a suit on `team_id`: `dulledArmorColor(teamColor(team_id))` for a
///   team with a hue, else `dulledArmorColor(player_color)` (team 0 and teams without a hue).
///   Pure. Two players of one team get the same colour whatever their own colours.
[[nodiscard]] constexpr SDL_FColor suitArmorColor(std::uint8_t team_id, SDL_FColor player_color);
```

```cpp
// src/unbound/render/glow_tuning.hpp
inline constexpr GlowLevel k_glow_suit_seam = GlowLevel::k_faint;     // was k_none
/// The suit's optics (the `k_visor` part's emissive): "Bright emissives are the eyes".
inline constexpr GlowLevel k_glow_suit_optics = GlowLevel::k_bright;
```

`addSuitBody`, `addFirstPersonArms`, `addThrusters` (`render/entity_effects.hpp`) gain `SDL_FColor armor_color` right after `body_color`; their `\brief` changes `suitMeshPalette(body_color, effect_color)` to `suitMeshPalette(armor_color, body_color, effect_color)` and adds: "the `k_visor` part is drawn with `glowForAlpha(k_glow_suit_optics, 1)`, every other mesh part with `glowForAlpha(k_glow_suit_seam, 1)`". `DebrisSuit` gains `RenderColor armor_color`; its mesh palette is `suitMeshPalette(armor_color, body_color, effect_color)`. The renderer passes `suitArmorColor(state.team_id, untinted roster colour)` (for the ego `s.ego_body_color`, for bots without a roster tag `k_bot_body_color`).

## Acceptance criteria

Each holds for the light, the medium and the heavy suit, and every picture at 1280x720 and 1920x1080.

1. `armorLayout(suit)` holds its `static_assert`ed relations; `unbound/modelling` gains no dependency and no floating point.
2. `buildSuitMeshes(suit)` satisfies every clause of its Doxygen for all 26 parts; every part is still one mesh and one draw.
3. Every vertex is inside its part's primitive (0.5 mm), except the shin and forearm guards, which stay inside the capsule extended by `armorOvershoot`; the `stepWorld` smoke holds through running, jetting, skiing and looking up and down.
4. The light shows scale mail over the breast and both upper arms, no breast plate, bare undersuit on thighs, abdomen and neck, small joints, the forearm hull with its elbow tip, three up-pointing shin chevrons over the knee with the rear tube, boots.
5. The medium (and the heavy) shows the chevron cascade from below the neck to the groin, broadest on the chest, narrower at the neck and much narrower on the abdomen; a four-chevron pauldron on each shoulder over the upper-arm scale mail; four shin chevrons; no neck rings; its shins as wide from the side as from the front (no narrowed band), the boot pod sitting in the tube's notch with no plate through it.
6. No shin vertex lies inside a pod keep-out sphere, for every suit and every pod (the heavy's ankle pods included).
7. Helmet: no grille; dome, brow, cheek plates and crest plates read as plates; the optics are two slanted lines, inner low and outer high, three per side on the light and four on the medium and the heavy, glowing brightly.
8. Colours (mesh model): in a team mode two teammates' plates have the same dull team colour and differ in their glowing chevron lips and optics; an enemy's plates have the other team's colour; without teams the plates are the dulled player colour. The chevron lips and the pack slits glow faintly; thruster outlets and flames are unchanged. `body` and `capsule` look exactly as before.
9. Chevrons read as overlapping plates with a glowing seam under each lap, not as stripes; scale mail does not glow.
10. Nothing under `src/unbound/physics/`, `src/unbound/animation/`, `unbound/modelling/suit/` other than `armor.hpp`/`armor_test.cc` is modified; `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
11. Pictures (scene viewer, `--suit-model mesh`): each suit front, three-quarter, side and back standing; the shins and the knee at a crouch and mid-stride (side view); an arm in a small-gun hand-over (elbow bent); the head close up from the front and three-quarter; the three suits side by side at 5 m and 20 m; one picture each with `--ego-team 1`, `--ego-team 2` and team 0; first person with a small gun.

## Test contract

Relations only; no layout number, scale size, span, glow level or colour value appears as a literal other than through `armorLayout` or the named constants.

- `armorLayout` (`//unbound/modelling:armor_test`): each `static_assert`ed relation checked at run time for every suit; constant-expression use; the across-suit relations (light vs medium, heavy equals medium but for thickness).
- `buildChevron`:
  - Classes: `drop > 0`, `drop == 0`, `drop < 0`; `span` 0.8 (default) and two other values in (0, 1); `lip_tone` equal to and different from `tone`.
  - Assert: 72 vertices, 24 triangles; both wings closed and outward; mirror symmetry; every vertex inside the box; the wing end's outer lower edge at `x = span · half.x` and `z = sqrt(1 - span²) · half.z`; the point is lower than the ends by `drop` (higher for negative `drop`); with `lip_tone != tone` exactly 12 vertices have `lip_tone` and they form the two faces whose normals point down (negative `y`) and forward; with the defaults and `drop >= 0` the mesh equals a reference built with the same inputs before this plan's change (keep one existing case as a regression).
  - Empty results: non-positive half extent, `height`, `thickness`; `span` 0 or 1. A chevron violating the box preconditions is not tested.
- `buildTubeShell`:
  - Classes: `start_point` positive, zero, negative; `arc` 1 and below 1; `facets` 2 and more; keep-out empty, far away, crossing one facet mid-length, covering a facet's whole length, reaching into the start profile, past `end`.
  - Assert: counts by the closed form without keep-out; each slab closed and outward; every vertex within `radius` of the line, along-coordinate in `[min(0, -start_point), L]`; mirror symmetry about the plane of the segment and `side`; the vertices on `θ = 0` of the start profile at along `-start_point`, the outer edges' start at 0; a far sphere leaves the mesh identical to no keep-out; a crossing sphere adds exactly one slab (24 vertices) to each facet it cuts and no vertex lies inside it; a sphere covering a facet removes its 24 vertices; a sphere reaching into the start profile leaves that facet starting at the interval's upper bound.
  - Empty results: `facets` 0, 1, odd; non-positive `radius` or `thickness`; `start == end`. Non-unit or non-orthogonal `side`: not tested.
- `podKeepOuts`: for every suit and every bone, one sphere per pod with `thrusterBone == bone`, in suit order, radius twice the pod's, centre the pod's centre minus the bone's joint; empty for a bone without pods (the light's shins; any arm bone).
- `armorOvershoot`: `k_shin` is a sixth of the shin's length, `k_forearm` the elbow joint's radius, every other kind 0, for every suit.
- `dulledArmorColor`: a gray input stays gray at `k_armor_value` times its level; black stays black; alpha kept; saturation drops (the spread `max - min` of the channels shrinks by `k_armor_saturation · k_armor_value`); no channel above the input's maximum.
- `suitMeshPalette`: each tone as documented, for distinct inputs.
- `suitArmorColor`: two different player colours on team 1 give equal results; team 1 and team 2 differ; team 0 gives `dulledArmorColor(player_color)`.
- `buildSuitMeshes`: every clause above, per suit and part, reading `armorLayout`, `suitBody`, `suitSkeleton`, `podKeepOuts`, `armorOvershoot`; solids counted as connected components; the knee and thigh clearances with `g` computed from the shin's radius and `plate_thickness`.
- Smoke (`tests/render_sim/suit_mesh_step_world_test.cc`): the existing `stepWorld` scenario, all three suits, with the envelope extended by `armorOvershoot` for `k_shin` and `k_forearm`.
- Must not be tested: the layout's numbers, `k_joint_draw_share`, `k_helmet_rings`, `k_armor_saturation`/`k_armor_value`, glow levels, the specular value, chevron counts as literals, picture content, frame time.

## Playtest steps

1. `./play` with default settings in `roam` (team 0), third person (Z), each suit in turn. Walk around it, crouch, stride.
   - Correct: light: scale mail on breast and upper arms, slim bare thighs and waist, small joints, a forearm hull with an elbow point, three shin chevrons over the knee, boots. Medium: chevrons from neck to groin, a four-chevron pauldron, four shin chevrons, shins full width from the side. Plates dull in your own colour; thin glowing lines under each chevron lap; eyes bright.
   - Wrong: undersuit poking through a chevron or the tube, a knee sphere showing through the shin guard, a guard spinning around the leg, the pod intersecting a plate, the grille still there.
   - Over-corrected: the scale mail reads as noise at 10 m, or the glow lines dominate the silhouette; say which part.
2. A `tdm` match (STATUS "Testing a team mode (tdm) by hand", `game_mode = tdm`), one player per team, plus a teammate if possible: plates in the team colours, every player's own colour in the glowing seams and eyes. Tell friend from foe at 30 m by plate colour alone.
3. Compare the helmet with `docs/art/deep/deep_medium_suit_draft.png`: name the three largest differences.
4. Jet and dash with the medium and the heavy and look at the shins from behind: flames leave the boot pods freely; nothing of the tube is burnt through or hidden in the flame.
5. Hold a small gun and bend the arm (hand-over): the elbow tip stays on the outside of the bend.
6. A full bot fight: note any frame-rate drop against before this plan.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit. Disjoint from PLAN-ski-and-attach-remodel (no shared file); can run in parallel with it. Must not run in parallel with PLAN-deep-heavy-shell (same files).

1. `buildChevron` generalisation (`span`, `lip_tone`, negative `drop`; defaults keep every current mesh identical), `KeepOutSphere`, `TubeShellShape`, `buildTubeShell`, `podKeepOuts`, `armorOvershoot` (shin `L / 6`, forearm the elbow radius; unused by `buildSuitMeshes` yet), `k_suit_mesh_vertex_max = 4000`, `k_joint_draw_share`, `k_helmet_rings`; their tests.
2. Colours: `dulledArmorColor`, `k_armor_*`, `suitMeshPalette(armor, identity, effect)`, `suitArmorColor`, glow constants, primary specular; `armor_color` through `addSuitBody`, `addFirstPersonArms`, `addThrusters`, `DebrisSuit` and `renderer3d_impl.cpp`; the visor's bright draw; tests. (The chest slits and pack slits start to glow faintly here.)
3. Torso, shoulders, neck, joints: `ArmorLayout` gains the scale, chest, span, shoulder fields and loses `shoulder_caps` and `neck_rings` (`limb_overlap_percent` renamed `scale_overlap_percent`); `buildSuitMeshes` for joints (draw share; knee still `k_joint_draw_share` only, `g` lands in step 4), chest (light scale mail, medium cascade with lips, slits removed), abdomen (cascade, glutes), pauldron, bare neck; layout and mesh tests for these parts.
4. Limbs: `ArmorLayout` gains `shin_chevrons` and loses `upper_arm`, `forearm`, `shin`, `boots`; upper-arm scale mail, forearm hull, shin chevrons and tube with keep-out, thigh knee-side end, `g` on knee and thigh, boots on every suit; the envelope clause with `armorOvershoot` and the `stepWorld` smoke updated in the same commit (the smoke fails without it).
5. Helmet and optics: `helmet_crest_plates`, `helmet_facets = 12`; dome, brow, cheeks, crest, no grille; optic lines; tests.
6. Pictures (criterion 11) and the gates; art rounds change only `armor.hpp` values and the engineering constants named in "Numbers".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (render and modelling data only; `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
