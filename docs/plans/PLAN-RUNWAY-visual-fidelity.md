# PLAN-RUNWAY-visual-fidelity: the pieces of the visual fidelity work

Status: runway (not implementable; no coder reads this as a task)
Backlog source: docs/backlog/improve-visual-fidelity.md, docs/backlog/improve-visual-fidelity-body-modelling.md
Related backlog: docs/backlog/MAJOR3-render-mesh-lod.md
Art sources: docs/background/suit.md, core.md, deep.md, merc.md
Owner: planner + developer.

This file cuts the draft into plan-sized pieces, records the decisions taken so far, and lists what each detailed plan still has to settle or probe.
Each piece becomes its own `PLAN-<slug>.md` in the template's shape; this file is trimmed as they are written.
Sizes and pairs below are estimates from reading the code, not measurements.

## Decisions taken with the developer

1. **Modelling route: stay procedural.** Suits stay C++ builders (distance-function solids through surface nets, lofts, plate solids). No Blender, no asset import. The tooling added is inspection (VF-00).
2. **Mesh tiers: a builder quality parameter.** Each builder takes a quality level (`high`, `ultra`) and sizes cells and segments by curvature. No simplifier library.
3. **Terrain: a finer sim grid, refined at bake by a per-map factor.** The drawn terrain stays exactly the collision surface. Sources and the editor keep the authored grid. The target cell per map is decided by probe (VF-21).
4. **Lighting scope to size: per-map sun, sun shadows, local lights.** Investigation only; no lighting plan is committed by this runway beyond the exposure fix (VF-01).
5. **Fable 5.2: `Pair: art-ultra`** (`art-coder-ultra`, `art-critic-ultra`) for the mesh and head plans (VF-03 to VF-08). Animation, terrain and tooling plans stay on the existing pairs.
6. **VF-08 moves only the drawn roots.** Orb centres and `modelling:suit` stay as they are.
7. **VF-10b rule: an orb fires wherever it would realistically add force in the wanted direction.** The clearance margins are suspected stale or too generous (mains not firing downward with a free line of fire) and are re-derived.
8. **VF-05 tentacles react to inertia.**
9. **Distance levels take the builder route too.** VF-03's quality parameter also covers the lower levels `MAJOR3-render-mesh-lod.md` selects by distance; no simplifier.
10. **Speed first below `ultra`.** Any draw or triangle that is not needed may be cut; a rounder sphere or tube is a gain worth some cost. Where the trade is unclear the developer compares two branches on the integrated GPU.
11. **DEEP plates stay as they are in kind**: smooth plates, hard wedge outer edges. The request is about the vertex count of round shapes (the back of the boots and the like).
12. **Structures get their own roundness bound.**
13. **Beard swing is the last piece of the series.** Wanted: the tentacles wriggle slowly all the time and show inertia (they swing through a disc jump's look-down and look-up and settle further back at speed).
14. **MERC body plates (VF-09) are discussed after everything else is decided.**
16. **Per-frame primitives get detail levels now.** Several unit spheres and capsules, picked by size on screen: rounder close up, cheaper far away. `MAJOR3-render-mesh-lod.md` needs these levels anyway and builds on them. Triangle count is not today's bottleneck; the gain now is the close-up.
17. **VF-12 is solver-driven.** Animations state only the target; a live solver moves each arm from its current drawn pose toward it, so a changed target continues from where the arm is, never from another animation's first frame. Joint angle limits always hold (hard); movement rates are bounded where possible (soft). The distorted side texture of VF-16 was seen on the DEEP medium and is expected on CORE too.
18. **VF-13 and VF-14 forms may reach past the suit's envelope, drawn only, for now.** The box model (`suitBody`, `BodyProportions`) is adapted to the drawn result after the VF series, possibly together with the thruster positions and their adaptation to the thrust direction. Until then stows, armour, holds and thruster roots stay on the box model, and each form plan re-seats what would sink into the new surface. Series order: VF-16 small fixes, VF-15 utility arm root, VF-13 hips and seat (after VF-08 lands: its knee sits where the cheeks grow), VF-14 neck.
15. **VF-08 direction (body-modelling draft, clarified 2026-11-16; replaces decision 6's "below the lowest stow"):** the main-thruster trunks root HIGHER, optimally emerging from the back ridge, and form around the stow: first only down, then, once clear of the stow, directly to the orb, so the stowed weapon lies on them. On the heavy the tubes may lie one next to the other. Orb positions stay. Firing positions that use the flexible base are a follow-up.
    - Probe `generated/probe/thruster-roots-1/` (BASE `2e15e04`, sanity passed, no fixes): today the lower-back roots sit 12 to 48 mm below the stow floor and at rest clear the small-slot guns by 42.3 mm (light) and 8.6 mm (medium) over every allowed jet; the heavy is 1.8 mm inside through its pod pair of role 5, whose orb lies 200 mm above the floor. Lowering the roots (margins to 100 mm) never helps. So the present rule is "below the stow" already; the new rule is a different path, not a different margin.
19. **Tasset (2026-11-17, answers held item 4):** the rigid plate is taken as probed; its stand-off from the pelvis side and the heavy's slight reach into the waist jets' exhaust are accepted.
20. **Thruster roots (2026-11-17, answers held item 7):** the roots come from the ridge. If two layers fit below the light stow (between it and the back of the model), use two layers. If the waist thrusters root here too: three roots in the lower row per side (the outermost is the waist thruster's) and two in the upper row, a stacked layout per side.
21. **Thruster layout and firing (2026-11-17, answers held item 8, replaces the two-station model):** the foot thruster moves to the backward-outward diagonal (seen from above) so it frees the mains; check it against the shoulder thrusters' downward cone. The heavy's second foot thruster may go diagonally down-forward and a bit outward, so the two form a cluster that hinders no main at most leans. The mains of a side keep a zig-zag (bottom centre, above outward, below outward, above outward) lying in one plane, by default such that the upper row can fire downward too and the inner row outward. That whole plane may tilt and shift a bit with the wanted exhaust; the trunks keep the connection. Wanted: most directions at most leans; not firing straight into the opposite direction or upward is fine.
22. **Arm lift (2026-11-17, answers held item 9):** the utility arm may rise and tilt during a switch as today; it gets a movement target instead of teleporting.

## What the code says today

- **Meshes.** Built once at start-up by `buildSuitMeshUpload` (`render/renderer3d_impl.cpp`) through `buildSuitMeshes` (`render/suit_mesh.hpp`) and `buildHelmetStyleMeshes` (`render/helmet_style_mesh.hpp`). Resolution is fixed constants: `k_loft_segments` 24, `k_loft_rings` 6, `k_pod_segments` 24, `k_pod_rings` 12, `k_dome_segments` 24, `k_dome_rings` 12 (`suit_mesh.hpp`, `helmet_style_mesh.hpp`), `k_core_shell_cell_mm` 3, `k_core_skin_cell_max_mm` 14, `k_pack_cell_mm` 6, `k_housing_cell_mm` 4.
- **Only the mannequin sizes cells by curvature** (`render/mannequin_mesh.hpp`: `k_mannequin_cells_per_curvature` 3.5, 4 to 32 mm).
- **The CORE head is uniform 3 mm**: 58,564 / 80,708 / 110,276 triangles (light / medium / heavy) against 972 to 1,224 for the DEEP helmet (ISSUE 26-11-01-08; counts from `MAJOR3-render-mesh-lod.md`).
- **Facets on round parts.** A loft of 24 segments has a chord sagitta of `r (1 - cos 7.5°)`, about 2.1 mm at a 250 mm radius, whatever the part's size.
- **Colour.** `world/team_palette.hpp` holds CORE `48,62,85` and DEEP `56,59,64`, equal to the art docs' hex values. The swapchain is SDR (`render/gpu_context.cpp`), and `k_suit_lighting` is ambient 0.30 to 0.55, diffuse 0.45 (`render/entity_shader_uniforms.hpp`), capped at 1. So only a fully key-lit face reaches the hex value. Plate-mail fragments are further multiplied by `k_mail_primary_shade` 0.6 (`shaders/entity.frag`). ISSUE 26-10-20-07 (c) measured the shell at about `21,27,37` and the undersuit at `10,13,18`.
- **Lighting.** One directional light, the constant `k_light_dir` repeated in `entity.frag` and `terrain.frag`; terrain ambient 0.65 and diffuse 0.35 are shader constants. One render pass. The only shadow is the contact disc (`render/contact_shadow.hpp`). Open items: ISSUE 26-07-16-00.
- **Terrain.** `render/terrain_mesh.hpp` draws each cell as the sim's two triangles (`world/terrain_square.hpp`). Cells: 1 m on 3 maps, 2 m on 9, 4 m on 10. The five classic TA imports are 1023 x 1023 (one 1055 x 1167) at 2 m, 27 to 31 MB baked. `TerrainRenderer::render` draws every chunk (ISSUE 26-07-19-01 (a)).
- **Body motion.** `animation/body_motion_drive.hpp` keeps one smoothed motion per agent (`k_body_motion_time_constant_ns` 120 ms, snap after 1 s). It leans up to `k_air_lean_max` 15° in flight; a grounded body does not lean.
- **Thrusters.** Pod aims snap (ISSUE 26-10-01-16 (a)). Mains sit below the belt by rule (`mainThrusterDrop`, `modelling/suit/thruster_placement.hpp`); the drawn roots are cast on the body (`render/thruster_root.hpp`) and the flame column reads from the back (ISSUE 26-10-12-02 (b)). Firing gaps: ISSUE 26-10-01-15 (b), (c).
- **Pose transitions.** An interrupted tube switch restarts from the held pose (ISSUE 26-10-19-00); that issue's fix idea needs `AgentPresentation` and a replay format change.
- **Detail levels.** View culling exists (`render/view_cull.hpp`, `agent_cull.hpp`); tubes thin by screen size (`render/detail_level.hpp`). No mesh level by distance.
- **Eyes.** The scene viewer has `--suit-model` and `--body-color` but no wireframe or normals view. The triangle-count probe lives only in `generated/probe/tricount/`.

## Blast radius of the headers the pieces touch

Dependents by `bazel query 'rdeps(//..., <target>)' | wc -l`:

| Target | Dependents | Touched by |
|---|---|---|
| `//src/unbound/world:map_data` | 639 | VF-22 only if `GameMap` changes; the plan must keep the refine inside `map_compile_lib` |
| `//unbound/modelling:suit` | 507 | VF-08 only if orb centres move |
| `//src/unbound/animation:body_motion_drive` | 83 | VF-11 |
| `//src/unbound/render:helmet_style_mesh` | 33 | VF-03, VF-05, VF-06, VF-07 |
| `//src/unbound/render:entity_shader_uniforms` | 32 | VF-01, VF-31 |
| `//src/unbound/render:suit_mesh` | 31 | VF-03, VF-04 |

## The pieces

### Tooling and colour

**VF-00 Mesh inspection.** Scene viewer wireframe and normals views, a checked-in triangle-count tool (per suit, faction, part and quality; build time), and one canned sheet per faction and suit (front, side, back, head close-up, 720p).
- Why first: it is how the art coder and the art-critic judge every later mesh piece, and it gives the before pictures.
- Module: `tools/scene_viewer`, a new `tools/mesh_stats`, a fill-mode switch in `render:entity_renderer`. Pair: normal.
- To settle: whether SDL_GPU's line fill mode serves, read from the SDL source; the viewer runs only outside the sandbox.

**VF-01 Suit exposure.** CORE and DEEP plates and muscles read as slate blue and grey; the undersuit may stay darker.
- Module: `render:entity_shader_uniforms`, `shaders/entity.frag`, `render/entity_lighting`. Pair: normal.
- To settle: the relation to promise (for example, a mean lit primary within a stated share of the palette value) and how MERC's bone white stays below the cap; whether `k_mail_primary_shade` changes.
- Probe: pixel values sampled from scene-viewer pictures per faction, before and after, on a day and a night sky.
- Closes part of ISSUE 26-10-20-07 (c) and 26-07-16-00 (d).

### Models (Fable art coder and art-critic)

**VF-03 Quality tiers and curvature-sized meshing.** A `MeshQuality` level through the builders, a graphics config key, cells and segments sized from a chord-error bound; the CORE head rebuilt under the same rule.
- Also splits `helmet_style_mesh.cpp` into one file per helmet style, so VF-05, VF-06 and VF-07 can run side by side.
- Module: `render` mesh builders (about 6 to 10), `config` for the key. Pair: high (a rewrite of mesh sizing across builders).
- The parameter is one ordered scale: the distance levels below `high` are further values of it, built by the same builders. VF-03 delivers `high` and `ultra`; building and selecting the lower levels is the MAJOR3 plan, which follows it.
- To settle: the bound per tier (proposal to test: 0.5 mm for high, 0.25 mm for ultra, which gives 32 and 44 segments at a 100 mm radius); how adaptive cells keep the CORE socket rim manifold; start-up time per tier.
- Closes ISSUE 26-11-01-08 when the head count falls.

Findings from the fidelity sheets (`generated/sv/fidelity-sheet/`, all factions and suits) and `mesh_stats`, and the scope the developer chose from them:
- The distance-function parts (undersuit, CORE skin, DEEP head, hands) are already smooth; their cells follow curvature per part. They are not the gap.
- The CORE head is the one over-meshed part: its wireframe is solid white at 0.8 m (60,828 / 82,908 / 112,436 triangles; the whole suit is 126,108 / 151,692 / 208,624). In scope: rebuild it with cells sized by curvature, and add the `high` / `ultra` setting.
- Fixed-segment primitives show as polygons close up (DEEP's shoulder rings, arcs, pods, joint balls, tubes, flag poles). In scope (VF-04).
- MERC's body is a few large flat boxes and its head has 208 triangles. In scope: the head is VF-07; the body plates are the new piece VF-09.
- Every gun is drawn as plain boxes. Not in scope (the developer did not select it).

**VF-09 MERC body plates.** Torso and limb plates shaped beyond single boxes, in MERC's faceted language (`render/merc_armour_mesh`). Pair: art-ultra. Needs VF-00 (landed); independent of VF-03.

**VF-04 Round primitives pass.** Lofts, pods, domes, joint balls and structure arcs (`k_arc_segments` 24, `k_sphere_rings` 12) under VF-03's rule.
- Module: `render:suit_mesh`, `primitives`, `structure_mesh`. Pair: normal. Needs VF-03.

**VF-05 CORE mouth tentacles.** A chin beard of tentacles growing with suit size (four small ones on the light, a fuller beard on the medium, a full hanging beard on the heavy), with glow as dots in a line or dimmer lines.
- The tentacles lag and swing with the head's motion: skinned tubes (`render/tube_skin.hpp`) driven by a render-side per-agent memory, as the body motion has. Likely two plans: the beard as posed tubes at rest, then the inertia follower.
- To settle: the follower's rule and bounds (nothing enters the first-person view or the chest at any swing); glow through the existing tone bits; whether VF-12's follower is shared.

**VF-06 DEEP mandibles.** Skipped for now (developer's decision). Mandible-like mouth pieces growing with suit size.
- To settle: how they sit with the heavy's chin shell plates.

**VF-07 MERC head.** Rounder, a deliberate edge above the slits, ear stumps continuing that edge sideways, longer vertical slits.

VF-05 to VF-07: module `render` helmet files only; pair normal each; need VF-00 and VF-03.

**VF-08 Thruster roots below the lowest stow.** The main thrusters' drawn roots and stalks attach below the lowest stow instead of on the back; orb centres do not move.
- Module: `render/thruster_root`, `render/thruster_stalk`. Pair: art-ultra.
- To settle: where the lowest stow ends per suit (`modelling/suit/tube_arms.hpp`), and that the new stalk path clears the stowed guns and the pack.
- Touches ISSUE 26-10-12-02 (b) and 26-10-01-15 (a).

Pieces from `docs/backlog/improve-visual-fidelity-body-modelling.md` (pictures in `screenshots/`, not yet read against the code):

**VF-13 Hips and seat.** The upper legs are modelled into the lower torso with a seat, on every model ("the individual has no glutaeus", `screenshot_20261116_084052.png`, `_084137.png`). Pair: art-ultra.
- To settle: which builders carry the pelvis and thigh per model (undersuit, CORE skin, mannequin, plate suits); the stow, belt and main-thruster clearances that read the lower torso; the seated and crouched leg poses.

**VF-14 Neck into the torso.** A gradual, human-like transition from the upper body to the neck (`screenshot_20261116_084409.png`). Pair: art-ultra.
- To settle: the shape per faction; how it sits with the head-pitch request below and the beard's torso clearance (`render/core_beard` reads the neck, yoke and chest skins).

**VF-15 Utility arm root.** The CORE utility arm starts as blocks (`screenshot_20261116_084121.png`); on CORE and DEEP it shall emerge from the ridge on a flat round spot, slightly raised, instead of sitting in a socket. Pair: art-ultra.
- To settle: the socket's builders (`render/mount_mesh`, `animation/thruster_mount.hpp` arm-socket constants) and what reads the socket shape.

**VF-16 Small model fixes.** The armour texture on the medium's side is distorted; DEEP armour still draws straps although it has no backpack (`screenshot_20261116_084505.png`): remove them. Pair: low candidate once the loci are read.
- To settle: which faction and part the distorted texture is on (ask the developer if the pictures do not show it).

### Animation (existing pairs, parallel to the model pieces)

**VF-10 Thruster slew.** Pod axes turn quickly but continuously to the firing direction, from a per-agent memory like the body motion's.
- To settle: what the flame does while the axis crosses a forbidden cone. Closes ISSUE 26-10-01-16 (a).

**VF-10b When orbs fire.** An orb fires wherever it would realistically add force in the wanted direction.
- Probe first: per suit, orb and jet direction, list where the firing rule keeps an orb dark although its flame clears the drawn body, pack and stows, and which margin or forbidden cone closes it (`animation/thruster_firing.hpp`, `thruster_exhaust.hpp`, `modelling/suit/thruster_field.hpp`). The mains pointing down are the sanity case.
- Then re-derive the margins and cones from the current geometry. Starts from ISSUE 26-10-01-15 (b), (c). Separate plan, after VF-10 and VF-08.

**VF-11 Ground lean.** Running and strafing lean the body into the acceleration; on a direction change the body lines up with the pushing feet; the head stays on the view.
- Module: `animation:body_motion_drive` (83 dependents). Pair: normal.
- To settle: lean from acceleration or velocity; the first-person eye must not sway; margins of the body-motion promises and the hold clearances at the new lean (probe over real poses).

**VF-12 Pose continuity.** Arm poses follow targets from the current drawn pose, so a new animation starts where the last one was (grenade throw into flag reach).
- Design direction: render-side per-agent memory, as the body motion has; no state, wire or replay change.
- To settle: blend in joint space or hand-target space; clearance during a blend; behaviour on replay seeks. Likely three plans: the follower with the utility arm, the tube switch (closes ISSUE 26-10-19-00), the hands.

### Terrain (existing pairs)

**VF-20 Terrain chunk culling.** Skip chunks outside the view. Prerequisite for finer grids. Closes ISSUE 26-07-19-01 (a). Pair: low candidate.

**VF-21 Refinement probe.** Per shipped map and per factor (cells of 2 m, 1 m, 0.5 m): the largest and mean gap between today's triangles and the refined surface, baked size, bake time, and sim cost through `tools/bench`. Decision rule fixed before the run: the coarsest cell whose gap falls under a stated bound.

VF-21 result (`generated/probe/terrain-refine-1/`, BASE `f381436`, sanity passed, no fixes; pictures in `generated/sv/terrain-refine/`):
- Faceting (99th-percentile crease angle between neighbouring triangles) about halves with every halving of the cell: raindance_t2 12.8 degrees at 4 m, 7.1 at 2 m, 3.9 at 1 m, 2.0 at 0.5 m; rolling_hills 5.1, 2.6, 1.4, 0.7; katabatic_ta 11.3 at 2 m, 6.0 at 1 m, 3.1 at 0.5 m; drop 4.5 at 1 m, 2.3 at 0.5 m. There is no knee: the target cell is a budget choice. The rough 4 m imports (katabatic_t2 47 degrees, dangerous_crossing 30, raindance_t1 26) gain most; rolling_hills shows almost no visible change.
- The collision surface moves: 99 % of points by under 8 cm on rolling_hills and 16 cm on raindance_t2 (largest 18 and 58 cm); at authored cliffs by metres (katabatic_ta 6.4 m, tutorial 27.7 m).
- Catmull-Rom overshoots at steps (katabatic_ta 2.1 m, tutorial 12.8 m); the slope-limited cubic never overshoots and gives the same faceting within 0.3 degrees.
- Refining each layer on its own breaks multi-layer maps: layers that touch come apart or cross (cave 14 to 17 mm, rabbit_hole 0.41 to 0.93 m, tutorial 0.94 to 8.2 m, either kernel). skatepark's five layers stay intact.
- Size: 16 bytes per sample and layer. rolling_hills at 1 m is 41 MB of samples, a TA map 79 MB at 1 m and 315 MB at 0.5 m. Refinement itself takes under 1.2 s per map.
- Sim cost not yet measured (a `tools/bench` round belongs to VF-22's planning).

Decisions after VF-21:
- Target cell 1 m, or finer where authored. The TA imports stay at 2 m (their import is not trusted yet).
- The interpolant must never overshoot: the slope-limited cubic, clamped to the cell's corner range.
- Two plans: single-layer maps first (`PLAN-terrain-refine-single-layer.md`, ready), then multi-layer maps.
- Multi-layer direction (to probe before planning): refine every layer on its own, then restore contact and order: where a cell's four corners of two neighbouring layers meet, the upper takes the lower's refined heights; elsewhere the upper is raised to the lower where it would dip under it. Both steps keep every value inside its own cell's corner range. Open: bounded pairs' unused samples, the tutorial map's generated geometry and its `tutorial_map_test`.
- Wish, not planned: finer cells only where needed (cliffs, cave interiors such as rabbit_hole's inside) with coarser open ground. The grid is uniform by construction, so this is an architecture follow-up after both plans.
- Sim cost at 1 m: flat for 16 standing agents (137 against 133 microseconds per step on raindance_t2).

**VF-22 Bake-time refinement.** A per-map refine factor in the manifest; `map_compile` inserts samples on a smooth curve through the authored ones, so authored samples keep their heights.
- To settle: the curve; multi-layer maps, bounded pairs, carved regions and region loops on the finer grid; normals.
- Derived data: every refined `.fpsmap`, the kernel hash where its scenario maps change, replays, package size.

**VF-23 Map opt-in.** Set the factor per map from VF-21, rebake, and re-derive the per-map tests (`rabbit_hole_map_test`, `cave_map_test`, `classic_maps_test`, the tutorial map's distances).

A coarser draw of far terrain (the draft's low level) is a follow-up after VF-23, and the only place drawn and collided ground would differ.

### Lighting (investigation result, estimates)

| Step | Content | Size |
|---|---|---|
| VF-30 | Per-map sun: direction, colour and ambient as uniforms shared by terrain, structure and entity shaders, following the map's sun disc (`render/sky.hpp`) | 1 plan |
| VF-31 | Sun shadow map: a depth pass before the scene pass, depth-only pipelines for terrain, structures, rigid and skinned entity draws, sampling in three fragment shaders; replaces the contact disc | 2 to 3 plans |
| VF-32 | Local lights: a per-frame list of point lights from flames, explosions and glow, read by the three fragment shaders, no shadows | 1 to 2 plans |

- Total: about five plans, all inside `render`. Shadows are the costly part: the renderer has one pass today, and large maps need cascades.
- VF-01 is re-tuned once VF-30 lands.
- ISSUE 26-07-16-00 (a) asks to weigh a Filament backend if lighting exceeds a couple of weeks; that call is the developer's and is open.

## Plans written

- VF-00: `PLAN-mesh-inspection.md` (ready).
- VF-01: `PLAN-suit-exposure.md` (ready).
- VF-10: `PLAN-thruster-slew.md` (ready). A pod lights only once it is aimed.
- VF-20: `PLAN-terrain-chunk-cull.md` (ready, `Pair: low`).
- VF-22/23 single-layer: `PLAN-terrain-refine-single-layer.md` (ready).
- VF-22/23 multi-layer: `PLAN-terrain-refine-multi-layer.md` (ready, requires the single-layer plan merged). Probe `generated/probe/terrain-refine-2/`: the contact-and-order rule brings broken contacts and crossings to 0 on cave, skatepark, testbed and tutorial with no overshoot and no solid-or-void change away from moved surfaces. All six multi-layer maps are refined (rabbit_hole to 0.5 m). The tutorial's own test passes 111 of 115 on the probe's refined file (`generated/probe/terrain-refine-3/`); three of the four failures read normals the probe did not bake by the bake's rule, so the plan refines the tutorial last with a keep-or-revert rule.
- VF-03: `PLAN-core-head-mesh-quality.md` (ready, `Pair: art-ultra`). The developer chose the unsocketed head with no ring or rim at `high` and the domes enlarged so the eyes stay as wide; the recess returns at `ultra` through `PLAN-core-head-ultra-socket.md` (draft, open questions). Probe `generated/probe/core-head-1/`, `core-head-2/`: closed at every cell, 1,876 / 2,652 / 3,704 shell triangles at 16 mm against 60,828 / 82,908 / 112,436 today. Quality is a chord-error bound (0.5 mm high, 0.25 mm ultra) that scales cells by `sqrt` of the ratio; VF-04 applies it to the other builders. The `graphics` key `mesh_quality` and its way to the renderer's start-up build: `PLAN-mesh-quality-key.md` (ready, `Pair: low`, requires the head plan merged; adds the scene viewer flag `--mesh-quality`). An adaptive mesher (fine cells only where needed) was considered and set aside; it would bring back the recessed socket if missed.
- Helmet split (named under VF-03, not part of the head plan): `PLAN-helmet-style-split.md` (ready, `Pair: low`, after the head plan). CORE and MERC heads each in their own source and test file inside the existing target. The DEEP head lives in `render/anatomy_mesh`, so VF-06 does not need the split.
- VF-04, first part: `PLAN-round-suit-parts.md` (ready, `Pair: art-ultra`, after the head, key and split plans). Probe `generated/probe/round-primitives-1/`: the chord bound alone changes almost nothing (24 segments are within 0.5 mm below a 55 mm radius), so the rule adds a turn bound, 7.5 degrees at `high` and 5 at `ultra` (48 and 72 segments round), accepted by the developer by number. Follow-ups still to write: DEEP hard-edged parts as round shapes with hard segment edges (MERC keeps flat faces), drawn primitives and tubes, structures.
- VF-05, rest beard: `PLAN-core-mouth-tentacles.md` (ready, `Pair: art-ultra`, no unmerged requirement). 4 / 8 / 14 tentacles of 60 / 120 / 200 mm, dim stripes on the existing tube skin, a new leaf `render/core_beard`. The shape is a table over the head pitch: each tentacle follows a direction field that turns tangent to the chest skin, and freezes (rides rigidly with the head) where it would jump. Probes `generated/probe/core-beard-5/`, `-6/`: clear of the chest while the root is (light to 23 degrees down, medium to 13, heavy to 1), never more than 14.6 mm of movement per 2 degrees; looking 49 degrees down the heavy's beard is fully inside the chest with the chin (the developer's accepted route; the backlog request below ends it). The swing is the plan after it, not written.
- VF-07: `PLAN-merc-head-brow.md` (ready, `Pair: art-ultra`, after the helmet split). The dome gets 20 azimuths and 11 rings of flat facets; the blades are replaced by one convex lens whose sharp rim is the brow edge and sweeps back into two ear stumps of 30 mm; stitches 18 mm instead of 10. Probe `generated/probe/merc-head-1/`. Closes ISSUE 26-11-02-00.
- Classic maps: `PLAN-classic-maps-unsample.md` (ready). Instead of a re-import (the `.mis` / `.ter` inputs are not in the repository and regeneration overwrites hand-edited manifests), the original 8 m samples are taken back out of the checked-in 4 m heightmaps and the bake refines once, 8 m to 1 m. Probe `generated/probe/reimport-2/`: the originals sit at the odd indices on both axes of all six T1 and T2 maps, heights unedited (15.62 mm on T2, 33.2 mm on T1).
- VF-08: `PLAN-thruster-roots-ridge.md` (ready, `Pair: art-ultra`, no unmerged requirement). Main trunks root on the chest beside the ridge about 30 mm above the stow floor, just under the small slot's carrier tube, drop to a knee 30 mm below the floor and go to the orb from there; side by side at 40 mm on the medium and heavy; MERC's stilt bends at the knee. Probes `generated/probe/thruster-roots-1/` to `-3/`: 20 to 28 mm clear of the small-slot guns at rest over every jet. Waist, shoulder and foot roots unchanged (the heavy's waist trunk stays 1.8 mm inside a gun: follow-up). Not established: the posed body, the look.
- VF-04, per-frame primitives: `PLAN-round-primitive-levels.md` (ready, `Pair: normal`). Four unit spheres, cylinders and cones (8, 12, 24, 48 segments), picked per draw by the radius in pixels so the chord gap stays under a quarter pixel; no probe (closed formula); the speed effect is the developer's A/B of the merge commit against its parent (P-REN-88).
- VF-04, DEEP round shapes: `PLAN-deep-round-boot.md` (ready, `Pair: art-ultra`). The DEEP boot base becomes the smooth quality-sized loft CORE's foot already is, in the armour tone; MERC keeps eight flat sides. The fixed-count scan of `render/` found no other DEEP round shape with a fixed count; the foot's six profile rings along its length are untouched (follow-up if the heel still reads angular).
- VF-04, structures: `PLAN-structure-roundness.md` (ready, `Pair: normal`). Each curved structure takes its count from radius and sweep: at most 7.5 degrees per facet and 10 mm of chord gap (today 15 degrees and up to 86 mm). Probe `generated/probe/structures-round-1/`: about 1.19 times the curved triangles over all maps; with the sphere bands also sized (planner's arithmetic) about 1.35.
- VF-16: `PLAN-deep-straps-mail-ring.md` (ready, `Pair: art-ultra`). DEEP's shoulder straps go; the plate mail takes its arc from the baked skin ring as the other two skins do (today `radius * atan2` about the bone's axis, which stretches plates into wedges on a part that is not a cylinder) and fades on end caps. The cause is read from the shader, not from a shot; the plan's first step confirms it or stops.
- VF-15: `PLAN-arm-pad-round-tube-base.md` (ready, `Pair: art-ultra`, after `PLAN-round-primitive-levels`). CORE and DEEP draw a low round pad instead of the socket cup (the socket solid and all that is placed against it stay); the "blocks" are read as the flattened first pieces of CORE's carrier tubes, drawn as boxes today, now flattened round pieces.
- Merge order inside `suit_mesh.cpp`: `PLAN-deep-round-boot`, `PLAN-deep-straps-mail-ring`, `PLAN-arm-pad-round-tube-base`, then VF-13 and VF-14 (one at a time).
- VF-13: `PLAN-seat-form.md` (ready, `Pair: art-ultra`, requires `PLAN-thruster-roots-ridge` merged and goes last of the `suit_mesh.cpp` plans). One glute ellipsoid per side on the pelvis of every mesh suit, apex 0.6 thigh radii (44 / 52 / 65 mm) behind the back plane, top half a thigh radius above the stow floor; the pelvis base is its smooth union; the main trunks' casts and the DEEP and MERC pelvis armour casts take the form as surface. Probe `generated/probe/seat-form-1/` (BASE `6f28cf8`): at rest 22.9 mm to the nearest orb, 32.8 mm to the nearest gun, trunks 7.7 / 11.3 / 20.1 mm from the small-slot guns; 0.6 was the top of the grid, not a found limit. Not established: every moving pose, the tassets on the form. At the size limit (12 files).
- VF-14 neck: not written. It overlaps the backlog request "Head sinks into the chest when looking down" (both reshape the neck and what the chin meets) and it changes the CORE beard's drape table (`render/core_beard` reads the neck, yoke and chest skins). Developer decision, 2026-11-16: planned together with the head-pitch request, as one plan series (neck shape, how the neck bends, one beard re-computation). It starts once the developer has placed the draft request below in `docs/backlog/`.
- VF-12, part 0: `PLAN-throw-in-view.md` (ready, `Pair: normal`; runs before part 1, same files). Developer decisions, 2026-11-16: the throw is two coded poses (raised back, hand on the release point); the simulation's release point moves into the first-person frame; the hand rests there 60 ms. `throw_offset` becomes a literal per suit: light (200, 113, 250), medium (200, 38, 250), heavy (240, 135, 300) mm right, up, forward of the eye; the follow-through pose and the derivation from the old release keyframe are removed; the kernel hash may change. Probe `generated/probe/throw-in-view-1/` (BASE `2cb6a1e`). Not established: the medium meets the 5 mm depth rule nowhere (9.8 mm deeper in the yoke, 1.9 mm into the helmet, accepted); the heavy's capsule margin at pitch -60 falls to 16.6 mm; upright body only.
- VF-12, part 1: `PLAN-arm-pose-continuity.md` (ready, `Pair: normal`). The three-segment utility arm chases its authored pose (`armPose`) at a bounded turn rate (the authored motion's own rate plus 540 deg/s), exact while nothing interrupts, with a detour through the carry or fling-ready pose when the direct turn would cross the body; the drawn directions ride in `BodyMotion::utility_arm`. Probes `generated/probe/pose-continuity-1/` (BASE `5628c5e`), `pose-continuity-2/` (BASE `42d9c68`). Planner decisions to confirm: the authored pose stays the one description of the motion and the solver chases it (rather than animations giving only end poses); the floor rate; the tube lift and the two-segment arm are not followed. Parts 2 and 3 (tube switch, hands) not written.
- VF-12, tube hand-over: `PLAN-tube-handover-low.md` (ready, `Pair: normal`; rewritten after the developer's second decision). Developer, 2026-11-16: the left hip hand-over (`hand_back`) is too high, and the left hand was meant to lead the gun by its muzzle. New rule: the outgoing left-hand leg is driven by the muzzle face; `hand_back`'s muzzle sits at the right hand-over's height (one gun length lower), 60 mm further out. Probes `generated/probe/tube-handover-1/` to `-4/` (BASE `23d2246`, `12c86b8`, `a7ded5c`). Residuals: the left tube runs 16 to 31 mm into the main orbs on the small slots and up to 52 mm into the other stowed gun on the medium slot; the gun's free end moves up to 24 mm per ms. Not run: the test suite on the exact variant. Independent of the two arm plans (different files).
- VF-12, part 2a: `PLAN-slot-path-memory.md` (ready, `Pair: normal`). Developer decisions, 2026-11-16: an interrupted gun carries on or turns back on the path it is on (no blend, no new geometry); the memory lives in the folded presentation, not in the renderer. `AgentPresentation::slot_paths` (per slot: path kind, path time at the latest switch stamp, direction), `slotPathAt` and `foldSlotPaths` in `kinematics/slot_path.hpp`; the three carry predicates move to `kinematics/hand_carry_slot.hpp`; snapshot version 80 -> 81, both kernel hashes change. No reader, no picture change. Disjoint from throw-in-view and tube-handover-low except the hash constants.
- VF-12, part 2b: `PLAN-interrupted-tube-switch.md` (ready, `Pair: high`), written on `main` at `def1fd0` after 2a (4e3f850) and the hand-over plan (c6fc019) merged. Roles: incoming, outgoing (also the current gun coming back, reversed), returning (a drawn gun no longer wanted, back along its draw path; one per stow slot). `tubeGunPaths` gives each gun its own path fraction; tube ends, fold fraction and lift weight become functions of it; hands hold by path holder, the current draw wins the right hand at its hand-over. `tubeSwitchPosesAt` and the tube search are untouched. No probe (no new geometry). Limits kept: hand-carry paths restart, hands may hop (part 3). Earlier design notes, kept for reference:
  - A light has one tube gun, a medium or heavy two (one per stow slot), so `TubeSwitchPoses {incoming, outgoing}` becomes one optional gun per stow slot, each with path kind and path fraction from `slotPathAt` (two guns can be on draw paths at once: X -> S interrupted by -> M).
  - Guns, tube ends and `weaponOpenFraction` become functions of each gun's own path fraction, not of the switch's clock; `tubeSwitchPosesAt(p_in, p_out)` stays for the tube search and the layout measure.
  - Hands: a hand holds the gun whose holder it is, in either direction; the current slot's draw wins the right hand (as the side-arm draw already does); approach blends between holds are part 3's.
  - `slotStowProgress` calls `slotStowDuration`. Limits to state: carry paths restart as today; a side arm turned back late in its stow arrives after the switch gate lifts.
  - Expect `Pair: high` (rewrite of `tube_switch`, `human_arm_pose.cpp`'s switch block). Closes ISSUE 26-10-19-00.
- VF-12, part 2c (the utility arm's lift during a tube switch, ISSUE 26-11-08-05): not written; needs a clearance probe (`measureLiftArmClearance`) for a lift pose close to the pack, and decides whether the arm follower runs through the lift.
- Hip tasset facets (ISSUE 26-11-16-08): not written, four probes, no rule found yet. Cause: the pelvis is a tapered wedge (half width at hip height 68 / 84 / 102 mm) and the thigh top stands at 159 / 184 / 228 mm, leaving a notch 38 / 40 / 57 mm deep under the waist that the upper tasset plate is draped across (`generated/probe/flank-form-1/`, BASE `b60545b`). Tried: plate normals from the grid, bridging, smoothing (`generated/probe/tasset-facets-1/`, BASE `ab0323c`: none evens the plate; bridging stands 44 to 52 mm off and breaks the armour reach and the heavy's exhaust check); a hip ellipsoid on the body axis in four sizes (`flank-form-2/`, `flank-form-3/`, BASE `27b9caa`: the largest brings the heavy's worst middle fold from 118 to 29 degrees but leaves the medium at 60 and the uneven-facet count at 28 of 32 and 25 of 46, pokes out of the pelvis front (cascade tests) and puts heavy tasset armour up to 10 mm into the waist jets' exhaust). The fixed rule dropped the ellipsoid. Open with the developer: rigid plate, or a pelvis and hip rework as body modelling. Probes cannot render (no video device in the prober's sandbox).
- Hip tasset: `PLAN-tasset-rigid-plate.md` (ready, `Pair: art-ultra`, 2026-11-17, after decision 19). Each chevron one rigid plate (straight down, a 200 mm arc front to back) resting on the cast set, the lower lapping outside the upper; a new leaf `render/rigid_plate` (`restingLine`); two public bounds in `suit_mesh.hpp` (50 mm past the armour reach, 8 mm into a firable column). Probes `generated/probe/tasset-rigid-1/`, `-2/`. Not established: the tasset against arms, held guns and switching guns in any pose; the look. Shares `suit_mesh.cpp`: not in parallel with another suit-mesh plan. Closes ISSUE 26-11-16-08.
- VF-12, part 2c: `PLAN-arm-lift-turn.md` (ready, `Pair: normal`, 2026-11-17, after decision 22). The arm follower runs through the tube lift; while the lift is on the drawn arm turns at 1000 deg/s (the hand segment's quarter turn in 90 ms) and turns back at the follower's floor rate after the switch. `measureLiftArmClearance` now measures that motion (a switching gun inside the arm for at most 17 ms; measured 0 / 3 / 11 ms on light / medium / heavy; return clear by 205 / 25 / 89 mm). Probes `generated/probe/arm-lift-3/`, `-4/` (BASE `4d2b768`). Closes ISSUE 26-11-08-05. Not established: interrupted switches; the first-frame lag at 60 Hz.
- Developer, 2026-11-16 evening (unattended from here): the planner uses its best judgement, marks each plan `ready` as it becomes so (the orchestrator picks them up), and holds back plans that need a design direction. Tasset: "Rigid plate now". Thruster roots: expected obvious after probing. Main thrusters: dynamic repositioning so most can fire in most situations (just not straight across). Neck: no draft; mimic a human looking down (head forward to 70 to 80 degrees, hip slightly back, so you can look between your feet). Beard swing and MERC plates (VF-09) are parked until the developer is back. Decisions taken unattended are listed under "Unattended decisions" at the end of this file.
- Still to write after that: VF-12 parts 2b, 2c and 3; VF-10b (VF-08 has landed); the hip tasset facets (ISSUE 26-11-16-08); the beard swing; VF-09 last.
- VF-11: `PLAN-ground-lean.md` (ready, `Pair: high`). Shoulder-pivot lean with level feet; 8 degrees forward and sideways, 3 backward (probes `generated/probe/ground-lean-1/`, `ground-lean-2/`). VF-12 must not start on `body_motion.hpp` before it lands.

## Handover (planner session of 2026-11-14)

State of the plan files, so a fresh planner session can continue without the conversation.

**Merged (per `git log` on 2026-11-16):** the head, key, helmet split, round-suit-parts, MERC head and CORE beard plans. No model plan is waiting.

**Drafts:**
- `PLAN-core-head-ultra-socket.md`: five open questions, the main one how to mesh the recess.

**Decided by the planner while the developer was away (to confirm or change):**
- Beard: drawn wherever `addSuitBody` draws a CORE mesh suit (so also model shots and the info page), not on debris, not in first person; skipped under half a pixel of root radius; overlapping strands on the heavy accepted (up to 5 mm).
- MERC head: the ear stumps are 30 mm, not longer, so their tips stay within 10 mm of the `head_reach` sphere on the light and the idle-arm clearance covers them; the brow stands 8 mm out; the rim plane rises 10 degrees toward the back so the ears sit above the brow.

**Decisions of this session not recorded elsewhere:**
- VF-06 (DEEP mandibles) is skipped for now. The DEEP head is built in `render/anatomy_mesh`, not in the helmet file.
- Roundness is a turn bound, not only a chord bound: 7.5 degrees per segment at `high`, 5 at `ultra`, accepted by number without pictures.
- MERC keeps its flat faces and angles. DEEP's hard-edged parts (boots, greaves, hulls) shall read as round shapes with hard segment edges and "can get some love": a follow-up plan after `PLAN-round-suit-parts`; MERC and DEEP boots share one builder today (`footMesh`, `k_boot_segments` 8 in `render/suit_mesh.cpp`).

**Still to plan, in the developer's order:**
1. VF-07: written.
2. VF-05 rest beard: written and merged. Its swing plan is the last piece of the series (decision 13): a render-side follower per agent (as `animation/body_motion_drive` keeps one) that offsets the rest strands of `coreBeardStrands`, with a slow constant wriggle.
3. VF-04 follow-ups, decided in direction, not yet written:
   - DEEP round shapes (decision 11): raise the segment counts of DEEP's round shapes under the `mesh_quality` rule (`footMesh`, `k_boot_segments` 8 in `render/suit_mesh.cpp`, shared with MERC, which keeps its count); the wedge edges stay hard. Needs a read of which DEEP builders still carry fixed counts after `PLAN-round-suit-parts`.
   - Parts drawn per frame (decision 10): `render/entity_renderer.cpp` keeps one unit sphere (16 rings, 24 segments) and one unit capsule (8 cap rings, 24 segments) scaled per draw. A CORE light makes 605 primitive draws per agent, a MERC light 281, a DEEP light 73 (`generated/probe/agent-draws-2/`; thrusters 210, carrier arms 267, utility arm 122 on CORE). Direction proposed to the developer: several unit meshes picked by projected size, so small and far primitives get fewer triangles and near ones more, on a branch the developer compares against `main` on the integrated GPU. The draw count itself is `MAJOR3-render-mesh-lod.md`'s subject.
   - Structures (decision 12; `render/structure_mesh.hpp`: `k_arc_segments` 24, `k_sphere_rings` 12, radii in metres): the turn bound would give every arc 48 segments, the chord bound thousands; the plan proposes a bound of its own from a probe over the shipped structures.
4. Not started, each needs its own reading and probes:
   - VF-08: written (`PLAN-thruster-roots-ridge.md`). Next to write: the per-frame primitive levels (decision 16), the DEEP round shapes, the structures bound.
   - VF-13 to VF-16 (body-modelling draft).
   - VF-10b (probe first, after VF-08 landed).
   - VF-12 pose continuity (open with the developer: joint space or hand-target space; options put to the developer on 2026-11-16).
   - VF-09 MERC body plates (decision 14: last).

**Draft backlog request (for the developer to place in `docs/backlog/`; agents do not write there):**

> **Head sinks into the chest when looking down.**
> With `body_motion` on, the head pitches against the chest by up to 49 degrees down (`k_look_neck_down_limit_deg`, `unbound/kinematics/look_rig.hpp`; `animation/body_motion.hpp` pitches the head frame about the chest's right axis at the head joint). The chin then enters the torso: on the CORE suits the chin's underside is inside the drawn chest skin from about 20 degrees down on the heavy, and at 49 degrees on every suit (probes `generated/probe/core-beard-2/`, `core-beard-3/`, BASE `dd174af`: at rest the heavy's chin is 5 to 26 mm above the chest skin; the head joint lies 52 to 124 mm above the chin's underside, so a pitch swings the chin back and down into the yoke).
> Wanted: looking down reads as a neck bending, with the chin staying outside the chest on every suit and faction. Ideas: split the pitch between neck and head with the pivot nearer the chin, move the head forward as it pitches, or limit the drawn head pitch and let the torso take the rest. The first-person eye must not move.
> To check when planning: MERC and DEEP heads (only the CORE head was measured), the neck part's own clearance, the hold clearances that read the head, and `PLAN-core-mouth-tentacles`, whose beard is promised clear of the chest only up to the pitch where the chin still is.

## Order

1. VF-00, VF-01, VF-10, VF-20 (disjoint files, parallel).
2. VF-03, VF-11, VF-21 then VF-22.
3. VF-04, VF-05, VF-06, VF-07 (parallel after the helmet split), VF-08, VF-12, VF-23.
4. VF-10b and the lighting steps, when the developer commits to them.

## Developer actions outside the plans

- Update `docs/background/` where the draft changes the art canon: `deep.md` (mandibles), `merc.md` (rounder head, brow edge, ear stumps), `core.md` (mouth tentacles by suit size), `suit.md` (main thrusters below the lowest stow).

## Open questions (for the detailed plans)

None. Lighting stays in the current renderer (no Filament); after VF-01 lands the developer judges the picture and decides whether VF-30 to VF-32 become plans.

## Unattended decisions (2026-11-16 evening, for the developer to read)

1. `PLAN-interrupted-tube-switch.md` marked ready without a probe: it adds no geometry, every pose is an existing path function at a fraction the tube search already covers.
2. Interrupted switch, hands: a hand holds the gun whose path holder it is; the current slot's draw takes the right hand once it reaches its hand-over, so a no-longer-wanted gun that was already in the right hand travels back unheld for at most a third of the switch (50 ms) in the worst case (interrupted later than two thirds through its draw). Chosen over delaying the new gun, which the simulation would not wait for.
3. Interrupted switch, lift: the utility arm's lift weight follows each gun's place on its path (up while any gun is mid-path) instead of the switch's clock.
5. `PLAN-deep-boot-rim.md` marked ready, `Pair: low` (ISSUE 26-11-16-05): a new loft builder with hard-edged end caps, used by DEEP's foot only; CORE keeps the soft ends, as you decided the two need not match. No probe (a normal rule on existing positions). It shares `suit_mesh.cpp` with the tasset plan, so the two must not run side by side.
10. Merged overnight: `PLAN-interrupted-tube-switch` (05ed4a5) and `PLAN-deep-boot-rim` (b5a0d4d). The interrupted-switch coder found a case my plan called impossible: two tube guns can both be on a stow path (heavy: small gun to medium gun, on to the large slot, on to a third slot, all within one switch time; the medium gun is then put away from the hand carry while the small one is still on its way). Today the later slot wins and the other snaps to its stow (ISSUE 26-11-17-01). My recommendation, not planned yet because it needs the rewritten hand rules read first: a second stow role as the returning role has, one per stow slot; each hand keeps the gun it already holds (the left hand stays with the gun further along its path, the right hand takes the gun leaving the carry), and the other gun travels unheld until that hand is free. Rare (three switches inside 150 ms through the large slot), so it ranks below hands part 3.
9. **Held: utility arm lift during a tube switch (ISSUE 26-11-08-05).** Two probes (`generated/probe/arm-lift-1/`, `arm-lift-2/`, BASE `58fe38f`), 15 poses. The arm cannot stay close to the pack: every pose that folds it in or stands it up beside the pack runs into the switching gun on the medium or the heavy (the stowed gun swings through exactly that space). Three poses clear every gun on every suit: today's (hand straight back, reaching 753 to 781 mm behind the arm's root, 85 to 129 mm up), hand 45 degrees up and back (636 to 664 back, 367 to 411 up), and the throw's raised-back pose `k_fling_ready` (546 back, 346 up, leaning 45 degrees to the right). The rule I had fixed (smallest back plus up reach) keeps today's pose by a hair (882 against 892 for the raised-back pose), so I wrote no plan. The lift also cannot be slowed: at any blend longer than today's 4.5 ms the arm touches a gun on the heavy. Your call: accept today's pose and close the issue, or take the raised-back pose (about 22 cm less rearward line, a pose the arm already uses before a throw; a one-keyframe change I can plan in minutes).
7. **Held: thruster root re-plan (ISSUE 26-11-16-01, -14, -02).** Not obvious after all; no probe was needed to see it. The heavy has four mains per side; trunks that lie side by side need about 36 to 40 mm between centres (root radius 18.75 mm growing to 25 mm, at most 6 mm overlap allowed), so four of them span 110 to 120 mm whatever the first one's position. The ridge is 48 mm half-wide at root height and the heavy's flat back ends at about 140 mm (abdomen half width 190, corner rounding 50). Moving the innermost root right against the ridge and tightening the pitch to the limit brings the outermost from 188 mm to about 169 mm: still on the corner. Two staggered rows do not work either: an upper-row trunk running straight down passes 20 mm beside a lower-row root (17 mm overlap). So "all mains side by side beside the ridge, the heavy's outermost included" needs one of: (a) thinner trunks at the root (share 0.4 instead of 0.75, 10 mm radius: four fit within 128 mm; ISSUE 26-11-02-12 is the open decision on trunk taper), (b) two layers, the outer mains' trunks riding on top of the inner ones for the first stretch, (c) the heavy's two outer mains rooting elsewhere (flank or lower back) by design. I recommend (a): it is one constant, keeps every trunk on the back, and reads as tentacles thickening toward the thruster. Tell me which, and I write the plan with the waist-trunk knee and the gap-free trunk-to-thruster transition in it.
8. **Held: main thrusters repositioning so most can fire in most situations.** Today every pod has one fixed rest centre on its bone; which pods fire comes from a per-pod table of clear exhaust directions built for that centre (`src/unbound/animation/thruster_firing.hpp`), and the pack is carved along the same rest columns. Moving pods with the wanted exhaust changes the thruster table, the clearance tables, the pack carve and the trunks together. I need the model from you before probing: do pods move between a few fixed stations (say rest and one or two swung-out positions per pod, each with its own table) or continuously along an arc about their root; how far may a pod travel (the trunk's length is the natural bound); and does "not straight across" mean a pod never fires across the body's mid-plane, or only never through the body. It also depends on item 7 (root positions).
   **Groundwork done overnight (four probes, `generated/probe/firing-table-1/` to `-4/`, BASE `673e0c5`), which also answers VF-10b:** the dark mains are not stale margins and not the forbidden cones. Upright, every thruster may fire along every direction its role allows, straight down included. But the mains sit directly behind the legs: for a world-down exhaust their flames really meet the body from 5 to 7 degrees of forward lean on every suit, and on the medium and heavy they meet the foot thrusters from 1 to 3 degrees. The coarse clearance table is wrong only in a band of one or two degrees on three pods; a finer table gains nothing. The cones only matter from 25 degrees on. Pods outside the legs' outline stay clear: a main shifted sideways fires straight down at any lean up to 60 degrees once its centre is at about 230 mm from the mid-plane on the light and medium (today 50 and 120) and about 340 to 390 mm on the heavy (today 50 to 220); moving it 100 mm further back instead only buys 6 to 8 degrees. With the pod out there, the share of all directions it can physically fire rises from 34 to 55 % to about 80 %, but the role's cones then cap what it may fire at 40 to 50 % (and stop the straight-down case at 25 degrees of lean), so the cones have to be re-cut for the swung-out position.
   **Model I would plan from this, if you agree:** each main has two stations, its rest centre and a swung-out centre just outside the legs' outline at the same height (light and medium about 230 mm out; heavy about 340 mm and outward, which is wide with four mains per side: perhaps only the heavy's outer two swing). A pod goes out when the wanted exhaust is closed at rest and open out there, moves with a slew like the axis slew, and has its own clearance table and field of fire at the swung-out station. Not yet checked: the swung-out pods against stowed guns, tube rest ends, the arms and each other; the trunks' reach and their path past the stow; how it reads from behind. VF-10b as written (re-derive margins) can be closed as "no gain"; its goal is met by this plan instead.
6. Neck and look-down: not started tonight. It changes the look rig the simulation's eye reads (`unbound/kinematics/look_rig.hpp`: neck limit 49 degrees, torso bend 25, both found by self-overlap search), so it moves the kernel hash, the hold clearances and the first-person camera, and needs a search of its own. Not a held decision, unfinished work: it is a series, and I did not get a plan to the point where every premise is probed. Model I would plan (from your direction): (1) the neck bone (`Bone::k_neck`, today rigid on the chest) takes a share of the downward look about the neck's base, carrying the head forward, and the head pitches the rest about its own joint, so neck plus head reach 70 to 80 degrees without the jaw entering the yoke (today's 49 degree limit is the jaw meeting the yoke with the head pivoting in place); (2) a new `hip_back` in `BodyMotion` and in the look rig: the pelvis and everything above it shift back over planted feet (leg IK as `drop` uses) as the look goes below about -60 degrees, so at -89 the eye is over the feet and the chest is out of the view line; (3) `lookPose` / `lookEyeOffset` and `torsoSkeletonPose` change together (the simulation's eye reads the first, the drawn body the second). Probes still to run before any of it is ready: the jaw/yoke/neck self-overlap search over the neck share and limits for all three suits and factions' heads; the eye staying inside the capsule and `throwOrigin`'s capsule margin with `hip_back`; every held gun and the hand carry staying out of the body from -60 to -89 (this is what fixed `k_waist_abdomen_share`); the first-person view cover at -89. Derived data it will move: kernel hashes, hold-table relation tests, `k_look_*` limits. Suggested split: neck share first (drawn and eye together, no hip shift), `hip_back` second.
4. Tasset, rigid plate (your choice): each chevron is one plate, straight down its height and a 200 mm arc front to back, resting on the body and lapping the plate above. With today's two chevrons it stands up to 60 to 76 mm off the pelvis side and the heavy's reaches 6 mm into the waist jets' exhaust (`generated/probe/tasset-rigid-1/`, BASE `27b9caa`). Three and four shorter plates and a narrower rear half were tested (`generated/probe/tasset-rigid-2/`, BASE `24d5c62`): more plates do not help, each lower plate has to lap outside the one above, so the largest stand-off stays at 76 to 84 mm; the heavy's exhaust overlap is 6 mm at best (two plates) and up to 14 mm with more. My rule (at most 40 mm, exhaust clear) is met by nothing, so **the tasset plan is held for your direction**. What is established: the rigid plate itself is even (worst bend between facets 5 to 7 degrees, was 93 to 118). What you need to decide: accept a tasset that stands about 6 to 7.5 cm off the pelvis side at its deepest (mean 18 to 36 mm) with two plates, and how the heavy's 6 mm into the waist jets' exhaust is resolved (shorten the heavy's tasset at the rear, move the waist pods in the thruster re-plan, or allow the overlap as the seat form's is allowed); or fix the cause with a pelvis and hip rework.
