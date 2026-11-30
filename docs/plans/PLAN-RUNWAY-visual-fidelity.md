# PLAN-RUNWAY-visual-fidelity: what is left of the visual fidelity work

Status: runway (not implementable; no coder reads this as a task)
Related: docs/backlog/MAJOR3-render-mesh-lod.md, docs/plans/PLAN-mesh-lod.md (draft), docs/plans/PLAN-core-head-ultra-socket.md (draft), docs/plans/PLAN-backside-leftovers.md (umbrella)
Art sources: docs/background/suit.md, core.md, deep.md, merc.md
Owner: planner + developer.

The series is merged: mesh inspection and exposure, mesh quality and the round parts, the CORE head and beard, the MERC head, DEEP's boot, straps and mail, the seat form, tassets, neck fillets and the thruster roots, trunks and flight pose, the arm, hand and tube-switch followers, the look-down neck and hips, ground lean, terrain refinement (1 m cells, classic maps from 8 m samples), scene light, star level, local lights from explosions, rounds and thrusters, and the sun shadow of terrain and structures.
Its current state is in `docs/STATUS.md` and `docs/status/presentation.md`, `animation.md`, `maps.md`; what a human still has to judge is in `docs/PLAYTEST.md`.
No plan is ready. Every piece below waits for a session with the developer, for a measurement, or for another piece.
A piece becomes its own `PLAN-<slug>.md` in the template's shape; this file shrinks as they land.
The thruster-root, tube-root, shading-blob and switch-path leftovers of the back of the suits are `PLAN-backside-leftovers.md`'s, not this file's.

## Decisions that still bind

Modelling and meshes:
- Procedural only: C++ builders (distance-function solids through surface nets, lofts, plate solids). No Blender, no asset import.
- Mesh levels are a builder quality parameter (`render/mesh_quality.hpp`); the lower distance levels are further values of it, built by the same builders. No simplifier library.
- Speed first below `ultra`: any draw or triangle that is not needed may be cut; a rounder sphere or tube is a gain worth some cost. Where the trade is unclear the developer compares two branches on the integrated GPU.
- DEEP plates stay smooth with hard wedge edges; MERC keeps its flat faces; roundness is a turn bound as well as a chord bound.
- Forms may reach past the suit's box envelope, drawn only (seat form, neck fillets). The box model (`suitBody`, `BodyProportions`) is adapted to the drawn result later, possibly with the thruster positions; until then stows, armour, holds and thruster roots stay on the box model and each form plan re-seats what would sink into the new surface.
- Pairs: `art-ultra` for mesh, head and form plans; animation, terrain and tooling stay on the existing pairs.

Lighting:
- Stays in the current renderer; the Filament call is the developer's and open (ISSUE 26-07-16-00 (a)).
- One key light per map, authored on the sky's sun entry. Only a light with a visible disc casts; a shadow removes the whole key light.
- A locally lit surface may exceed 1 and bloom. One merged light per agent for all its thrusters.
- `sun_shadows` is a normal graphics setting, on by default, live, in the same tier as `local_lights` (0 to 128, default 32 until P-PERF-13 measures it). Today only the environment switch `UNBOUND_NO_SUN_SHADOWS` exists.

Heads and beard:
- CORE's tentacles react to inertia: they wriggle slowly all the time and show inertia (they swing through a disc jump's look-down and look-up and settle further back at speed). The swing is the last piece of the series.
- DEEP mandibles are skipped. MERC body plates are discussed after everything else is decided.
- The CORE head is unsocketed with no ring or rim at `high`; the recess returns at `ultra` (`PLAN-core-head-ultra-socket`).

Thrusters:
- No swung-out stations and no continuous arc: the legs seat in flight (`flightTuck`, with the pack carve), both merged; every main fires straight down at every flight lean.
- The OUTER mains of each side may swing outward, into the plane of the inner mains, which opens the backward-inward directions. The inner mains stay. The heavy's outer two per side are the case in view; whether the light and medium are covered is for the plan to confirm.
- "Not straight across": a left-side main may not fire straight across to the right; back-right is fine. If the left-most pods would hit the left centre orbs they may extend a little (read as a pod moving outward within its own cone; confirm in the plan).
- The trunk-root fairing was dropped (`generated/probe/roots-2/`): 3.5 mm into a stowed small gun on the heavy, trunk starts up to 3 mm inside firable columns. If taken up again: a leaf `render/root_fairing` united into CORE's chest skin (`core_muscle`) and DEEP's ridge mesh (`suit_mesh.cpp`), about 1 mm of skin toward the stow.

Terrain:
- The drawn terrain is the collision surface; the interpolant never overshoots (slope-limited cubic clamped to the cell's corner range); the target cell is 1 m or finer where authored.

## Pieces to plan

### Interrupted carry paths (ISSUE 26-10-19-00)

Decided by the developer; not planned.
- Continue the path for all four hand-carry cases: lowering into, kept in, raised out of, put away from the carry. A gun carries on or turns back on the path it is on. Not the jump-acceptance option; not split into the moving cases only.
- New `SlotPathKind` values in `unbound/kinematics/slot_path.hpp` (`presentation.slot_paths`); the carry rules (`unbound/kinematics/hand_carry_slot.hpp`, `animation/hand_carry.hpp`, `animation/tube_switch.hpp` `tubeGunPaths`) return paths. Snapshot version bump, both kernel hashes change, replays invalidated: accepted, bundled with other pending snapshot changes if any.
- Pair: high. Not read yet: `hand_carry_slot.hpp`, `hand_carry.hpp`.

### The outer mains swing out

See the decision above; not planned.
- Start from what is on main: the slide table (`thrusterSlideMm`, an orb slid along a jet where its rest position is blocked), the main fields and the heel-orb rule. Measure what is still refused before designing anything: ISSUE 26-11-25-19 (mains blocked between jets by an orb of their own cluster: medium `k_main_upper` 510 of 3240 directions, heavy `k_main_upper` 225 and `k_main_rear` 56; probe `generated/probe/rf-4/` found no slide row that clears them) and ISSUE 26-11-16-13 (firing positions with the seat form: the mains fire through it, up to `k_seat_column_overlap_mm`).
- Earlier probes (`generated/probe/firing-table-1` to `-4`, `thruster-layout-1` to `-3`): upright every pod may fire along every direction its role allows; a main shifted out to about 230 mm from the mid-plane (light, medium) or 340 to 390 mm (heavy) fires straight down at any lean to 60 degrees and its physically open share rises from 34 to 55 % to about 80 %, but the role's cones then cap it at 40 to 50 %, so the cones are re-cut for the swung station. These predate the slide and field work; re-run before trusting the figures.
- Not checked: swung pods against stowed guns, tube rest ends, arms and each other; the trunks' reach and path past the stow; how it reads from behind.
- Touches `animation/thruster_firing.hpp`, `thruster_exhaust.hpp`, `modelling/suit/thruster_field.hpp`, the pack carve, trunks. Pair: high (a rule across several tables). Ask the developer first about light and medium.

### Sun shadows: edges, the key, entities

Stage 1 (terrain and structures) is merged; the developer, after playing it: the shadows look good, no large defects, except SAWTOOTH EDGES on shadow boundaries.
- Edges (ISSUE 26-11-22-17 for far cameras). Read, not measured: `render/shadow_fit.hpp` targets 250 mm per texel and caps the map at 4096 texels (`k_shadow_sizes` 1024, 2048, 4096); at 4096 the texel is 0.02 to 0.64 m over the 22 maps, 0.96 m at worst (a sun 8 degrees up; probe `sun-shadow-1`). The lookup is four comparisons half a texel apart, each bilinear over 2 x 2 texels (`terrain.frag` `sunShadow`), so an edge is about two texels soft and steps at the texel size. Measure first: which maps show it, and whether bias contributes. Done when a 600 m free view of `katabatic_t2` reads smooth at 720p and near shadows are unchanged.
- The `sun_shadows` key: a small plan (config, app, shell, serve, as `local_lights`), with the frame-time measurement.
- Stage 2, entities cast, replacing the contact disc (ISSUE 26-09-07-06): after the mesh detail-level work (`PLAN-mesh-lod`). Stage 3, entities take the sun shadow: after stage 2. Both in this series.
- Not established: nothing GPU-side of stages 2 and 3 has been run; entity shaders have no world position (`entity.frag`), so receiving needs a design.

### Local lights on suits

`PLAN-local-lights-entities` is not written: suits are not lit by local lights (`entity.frag` has no world position, so the lights are folded per draw on the CPU).
- Waits for the developer's look at the world and thruster lights (P-REN-108, P-REN-109) and for P-PERF-13, which also fixes the `local_lights` default.

### Mesh detail by distance

`PLAN-mesh-lod.md` is a draft with its own findings and open decisions (draw count first, then triangle levels, which wait for P-PERF-09 to P-PERF-12). Stage 2 of the sun shadows waits for it.

### CORE head recess at `ultra`

`PLAN-core-head-ultra-socket.md`: a draft with five open questions, the main one how to mesh the recess without making the adaptive mesher the plan.

### CORE beard swing

Not written; last of the series. A render-side per-agent follower (as `animation/body_motion_drive` keeps one) that offsets the rest strands of `coreBeardStrands`, with a slow constant wriggle.
- Settle: the follower's rule and bounds (nothing enters the first-person view or the chest at any swing); glow through the existing tone bits; whether the arm follower is shared.
- Rest-state items it may absorb: ISSUE 26-11-15-02 (a) looking up the strands stand as a brush leaning forward about 45 degrees from plumb, (b) the heavy's beard is 116 mm and reads as a collar, (c) pinched S-bent strands at 40 to 49 degrees down; ISSUE 26-11-18-05 (c) the beard is hidden between chin and chest at -89.

### MERC body plates (VF-09)

Torso and limb plates shaped beyond single boxes, in MERC's faceted language (`render/merc_armour_mesh`). Pair: art-ultra. Discussed with the developer last; no draft yet. The head (`render::mercBrowLens`) is merged.

### The look-down numbers, after the playtest

Mechanism and numbers are merged (neck share 0.5, head limit 75 degrees, hip shift from a 45 degree look, the hold pivot following the hips); judged by P-MOV-29 and P-ARM-60.
- After them: whether to lower the head limit toward 70 (helmet against yoke, measured 0.3 / 3.1 / 10.0 mm only with a backward lean), whether to take the heavy's wider steady intervals (six heavy chaingun, disc and shuriken entries reach 10 to 15 degrees further down; `generated/probe/neck-12/steady_heavy.txt`, ISSUE 26-11-28-02), and the beard's re-drape for the lower chin.
- Only a longer neck in the box model gives a trapezius slope rising up the neck (`neck-form-2`: behind the neck the look-up limit leaves -6 to +10 mm, in front the look down 40 to 75 mm below the yoke's top); the developer chose side fillets. Ridges flanking the helmet were offered and not chosen.
- Not established: the first-person picture straight down with the own body in view; the drawn hips' 120 ms lag against the hold frame on a fast look down; arms against the neck fillet in throw and carry.

### Terrain, follow-ups

- Finer cells only where needed (cliffs, cave interiors such as `rabbit_hole`'s inside) with coarser open ground. The grid is uniform by construction: an architecture follow-up.
- A coarser draw of far terrain, the only place drawn and collided ground would differ.
- The tutorial stays at 2 m cells (ISSUE 26-11-14-18 (e): `terrain_shipped_faces_test` and `tutorial_map_test` fail at refine 2; its bound is owed a restatement).

## Open decisions for the developer

- Light and medium in the swing of the outer mains: covered or not (fewer mains per side).
- ISSUE 26-07-16-00 (a): weigh a Filament backend if lighting work exceeds a couple of weeks.
- ISSUE 26-11-14-15 (b): suit-owned held items (gun, pack, the box at the head) draw with the suit lighting and so are 1.2 to 1.4 times brighter than before the exposure gain; keep, or draw them flat. Whether the suit exposure is re-tuned against the scene light (P-REN-113) is the same look.
- Heavy main-thruster taste points were accepted by `PLAN-backside-leftovers` (the heavy's bundle look, ISSUE 26-11-16-01 closed there); nothing is held here.
- Developer action: `docs/background/` (human-owned) does not yet say that the MERC head has a brow edge and ear stumps, that CORE's chin tentacles grow with suit size, or where the main thrusters root.

## Open issues touching this work

Filed, not planned; each has its own file in `docs/issues/`.

Light and shading:
- 26-07-16-00 scene lighting contrast (and the Filament call); 26-11-14-15 suit-lit colour (DEEP undersuit near-black, held-item exposure, CORE heavy highlights, thruster and chevron hues).
- 26-11-22-17 shadow edges stair-step under far cameras; 26-09-07-06 the contact disc.
- 26-11-21-03, 26-11-22-13, 26-11-23-06 structure faces away from the sun, in flat ambient, sunlit tilted stripes.
- 26-11-18-14 skatepark moonlight contrast; 26-11-18-16 distant ridges black; 26-11-19-01 height fade reads grey at distance; 26-11-25-02 feature highlight dims all local lights; 26-11-25-03 crystal light leaks through a cliff; 26-11-25-23 openings vanish in shadow.

Meshes and forms:
- 26-11-15-03 mesh seams; 26-11-14-16 inspection views; 26-11-16-06, 26-11-16-11, 26-11-16-20 DEEP feet, hip and shoulder shot leftovers; 26-11-16-09 upper-arm mail fan; 26-11-16-10 neck mail plates a third of nominal size; 26-11-16-15 seat form; 26-11-17-03 tasset plates; 26-11-18-06 neck fillet (double ridge from behind); 26-11-16-07 structure roundness shots.
- 26-10-20-07 pack ridge look; 26-10-12-02 back and up-jet read; 26-10-24-00 chevron lips and wing ends; 26-10-24-04 arm armour look.
- 26-07-19-01 terrain renderer polish; 26-11-14-18 terrain refinement leftovers.

Thrusters and flames:
- 26-11-25-16 flames pass the legs and heel orbs (leg animation, out of scope of the backside plan); 26-11-25-19 mains blocked by their own cluster; 26-11-16-13 firing positions with the seat form; 26-10-01-15 flames through arms and guns; 26-10-01-16 raised mains; 26-11-14-17 slew leftovers.
- 26-11-17-05 jet visuals; 26-11-16-03 `addThrusters` piece counts untestable; 26-11-16-04 roots float with the camera inside a suit; 26-10-01-04 pod lighting; 26-10-10-03 thruster layout leftovers.

Poses:
- 26-10-19-00 interrupted carry paths (above); 26-11-14-19 backward ground lean capped by a gun clash; 26-11-17-13 and 26-11-17-14 hand followers; 26-11-18-00 and 26-11-18-05 look-down leftovers; 26-10-19-03 tubes read as rails.

In `PLAN-backside-leftovers`: 26-11-24-11, 26-11-25-06, 26-11-25-07, 26-11-26-01, 26-11-24-19, 26-11-16-18, 26-11-17-02, 26-11-29-02, 26-11-28-01, 26-11-17-12, 26-11-26-02.
In `PLAN-RUNWAY-sidearms`: the side-arm items.

## Probe lessons

- A probe's sanity line must prove the data is compiled in and reproduce the previous round's numbers; patches stack, so state the base. A wrong sanity expectation is the probe's finding, not a reason to bend the result.
- Fix the decision rule before the run; print rejection reasons per criterion from the first round.
- The prober cannot render (no video device). Pictures come from the scene viewer outside the sandbox and the art critic.
- Targets tagged `manual` (`pack_ridge_test`, `mount_mesh_test`, `suit_mesh_test` and others in `render`) are skipped by `//...`: a brief names them or runs `//:smoke`.
- A search tool run at a wall-time budget is a snapshot of an unfinished descent; judge a body change by the deterministic report, not by the search's counts.
- A clearance rule over a geometry that moved (roots, seat form, tuck) is re-measured on the merged code; the earlier figures in a note are history.

## For the orchestrator

Run nothing from this file as a task. Wake the planner when the developer is present and picks a piece above.
