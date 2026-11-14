# PLAN-RUNWAY-visual-fidelity: the pieces of the visual fidelity work

Status: runway (not implementable; no coder reads this as a task)
Backlog source: docs/backlog/improve-visual-fidelity.md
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

**VF-04 Round primitives pass.** Lofts, pods, domes, joint balls and structure arcs (`k_arc_segments` 24, `k_sphere_rings` 12) under VF-03's rule.
- Module: `render:suit_mesh`, `primitives`, `structure_mesh`. Pair: normal. Needs VF-03.

**VF-05 CORE mouth tentacles.** A chin beard of tentacles growing with suit size (four small ones on the light, a fuller beard on the medium, a full hanging beard on the heavy), with glow as dots in a line or dimmer lines.
- The tentacles lag and swing with the head's motion: skinned tubes (`render/tube_skin.hpp`) driven by a render-side per-agent memory, as the body motion has. Likely two plans: the beard as posed tubes at rest, then the inertia follower.
- To settle: the follower's rule and bounds (nothing enters the first-person view or the chest at any swing); glow through the existing tone bits; whether VF-12's follower is shared.

**VF-06 DEEP mandibles.** Mandible-like mouth pieces growing with suit size.
- To settle: how they sit with the heavy's chin shell plates.

**VF-07 MERC head.** Rounder, a deliberate edge above the slits, ear stumps continuing that edge sideways, longer vertical slits.

VF-05 to VF-07: module `render` helmet files only; pair normal each; need VF-00 and VF-03.

**VF-08 Thruster roots below the lowest stow.** The main thrusters' drawn roots and stalks attach below the lowest stow instead of on the back; orb centres do not move.
- Module: `render/thruster_root`, `render/thruster_stalk`. Pair: art-ultra.
- To settle: where the lowest stow ends per suit (`modelling/suit/tube_arms.hpp`), and that the new stalk path clears the stowed guns and the pack.
- Touches ISSUE 26-10-12-02 (b) and 26-10-01-15 (a).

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

## Order

1. VF-00, VF-01, VF-10, VF-20 (disjoint files, parallel).
2. VF-03, VF-11, VF-21 then VF-22.
3. VF-04, VF-05, VF-06, VF-07 (parallel after the helmet split), VF-08, VF-12, VF-23.
4. VF-10b and the lighting steps, when the developer commits to them.

## Developer actions outside the plans

- Update `docs/background/` where the draft changes the art canon: `deep.md` (mandibles), `merc.md` (rounder head, brow edge, ear stumps), `core.md` (mouth tentacles by suit size), `suit.md` (main thrusters below the lowest stow).

## Open questions (for the detailed plans)

None. Lighting stays in the current renderer (no Filament); after VF-01 lands the developer judges the picture and decides whether VF-30 to VF-32 become plans.
