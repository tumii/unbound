# Mesh detail by distance and load (render LOD)

Handover from a read of the 3D entity path; the developer takes it over and plans it with the planner.
Goal: keep the full-detail meshes (the CORE head's round shell and eye sockets) for close views, and stop paying for them when an agent is a few pixels tall.

## Absorbs

- [26-11-01-08](../issues/high-26-11-01-08-core-head-triangle-count.md): the CORE head. With LOD the 3 mm shell can stay as level 0; the issue's done-condition (a full CORE team holds its frame budget) is met by the far levels instead of coarsening the close-up.
- Item (a) of [26-07-19-01](../issues/low-26-07-19-01-terrain-mesh-render-polish.md): terrain chunk culling. Optional: same idea, other renderer.
- PLAYTEST P-WIN-02 says "add scale-mail LOD if it hurts". This is that LOD, for every suit.

## What exists today

Nothing reduces geometry. Every agent is drawn at full detail every frame, wherever it is.

- Meshes are procedural and built once at start-up: `buildSuitMeshUpload` in `src/unbound/render/renderer3d_impl.cpp`, which calls `buildSuitMeshes` (`render/suit_mesh.hpp`) per suit and faction, then `buildHelmetStyleMeshes` (`render/helmet_style_mesh.hpp`), then hands, arms, mannequin, pods and flags. Everything goes into one vertex/index buffer pair in `EntityRenderer` (`render/entity_renderer.hpp`, `m_rigid_meshes`).
- Left parts are mirrored copies of right parts (`mirroredPart`, end of `buildSuitMeshes`), and a left-handed basis draws the reversed-winding range.
- `SuitMeshTable` (`render/entity_effects.hpp`) holds one mesh index per suit and part: `base_mesh`, `armor_mesh`, `shell_mesh`, `optics_mesh`, `hand_mesh`, `mannequin_mesh`, `pod_mesh`, `arm`. There is no detail level.
- `suitMeshDraws` and `helmetOpticsDraw` (`render/entity_effects.cpp`) emit one `SuitMeshDraw` per posed part. Debris draws `base_mesh` and `optics_mesh` per piece (around `entity_effects.cpp` line 2080), so the full head is also drawn on head debris.
- `EntityRenderer` does no frustum or distance culling. `addRigidDraw` records every draw. Back-face culling is the only culling.
- The terrain renderer draws every chunk (`terrain_renderer.cpp`, "No culling yet").
- Load signals: the profiler's main-thread budget `k_main_frame_budget_ns` (60 Hz, `unbound/profile/profile_data.hpp`) and the `render.acquire` scope in `render/gpu_context.cpp`, where the swapchain wait shows a GPU that is behind. SDL_GPU has no timestamp queries, so GPU time cannot be measured directly.

## Measured

Triangles per drawn agent: the sum over `buildSuitMeshes` parts (base + armour + shell), plus helmet optics. Hands, arms, pods and weapons are not included. Built with `-c opt`.

| faction | light | medium | heavy | head share (heavy) |
|---|---|---|---|---|
| MERC (slit visor) | 75,912 | 82,448 | 89,228 | 208 tris |
| CORE (twin domes) | 126,108 | 151,692 | 208,624 | 112,436 tris, 54 % |
| DEEP (compound optics) | 67,752 | 80,580 | 85,140 | 972 tris |

- The biggest non-head part is the backpack (kind 7): 7.5k to 31k.
- CORE heavy also carries 16k triangles of translucent dome shell.
- Build time per suit and faction is 0.13 to 1.3 s (DEEP heavy is the slowest), against about 10 s for a viewer launch today.

Scale:
- 16 CORE heavies come to about 3.3M triangles a frame, about 200M a second at 60 Hz.
- At 1080p with a 90° horizontal FOV (about 59° vertical), a 2 m agent at 50 m is about 38 px tall and its head about 5 px.
- At 10 m the CORE head covers about 450 px² with about 55k front-facing triangles, around 100 triangles per pixel. Sub-pixel triangles are the worst case for rasterisation (2x2 quad shading).

Not measured: frame time. Nobody has measured whether this costs frames on real hardware.

The probe that produced the table is `generated/probe/tricount/` (git-ignored). Rerun it with `bazel build -c opt --features=-layering_check //generated/probe/tricount && bazel-bin/generated/probe/tricount/tricount`.

## Measure first

Host with 16 CORE heavy bots, open the Profile window, and compare `suit_model = body` with `mesh`: main frame time and `render.acquire`. Do the same with MERC for contrast. This is P-WIN-02 widened to CORE.
The result sets the priority. If the frame holds on the target machine, B and C are good practice, not urgent; A is cheap either way.

## Idea, in three plan-sized pieces

### A. Skip draws outside the view (small, `Pair: low` candidate)

- At upload, store a bounding sphere per `MeshRange` / `RigidMeshRanges`.
- In `addRigidDraw` (and the primitive `addDraw` callers where cheap), test the transformed sphere against the six planes of `m_view_proj`, and drop the draw if it is outside.
- No visual change. It saves the vertex work of every agent behind the camera, usually half or more.
- Check: nothing else (screenshots, scene viewer) relies on the entity lists holding off-screen draws.

### B. Detail levels and choosing one (medium, likely two plans: generation, then selection)

Generation. There are two routes, and the developer decides:

1. **Builder route.** Pass a detail factor through the builders' resolution settings: `k_core_shell_cell_mm` (helmet), `undersuitCellMm` (anatomy), the CORE skin cell (`k_core_skin_cell_max_mm`), `k_core_dome_segments` and rings, and the loft segment and ring counts.
   - No new dependency, and every level is a clean extraction from the shape functions.
   - Touches roughly 6 to 10 builders and tests that pin cell sizes.
   - The head issue already found that coarse cells bring back the crease and the non-manifold socket rim.
   - The `joinSkinChain` seams and the baked mail-skin rings must close at every level.
2. **Simplifier route (recommended).** Run a quadric simplifier (meshoptimizer; check BCR, else vendor it) over every finished `EntityMeshData` once, in `buildSuitMeshUpload`.
   - One function, and it covers future meshes too.
   - Lock border vertices so the joined part seams stay closed.
   - Do not collapse across tone edges (`MeshTone`, `mailTone`) or skin-ring discontinuities: lock those vertices, or weight them as attributes.
   - Adds a third-party dependency, which is the developer's call.

Selection:
- `SuitMeshTable`'s per-part indices gain a level dimension. Probably base, armour, shell and optics only; hands and arm pieces are small.
- `suitMeshDraws`, `helmetOpticsDraw` and the debris path take a level.
- The renderer picks a level per agent from its projected height in pixels: suit height, distance, the current vertical FOV and viewport height. Using projected height makes scoped zoom correct for free.
- Hysteresis between levels avoids flicker.
- First-person scopes (`k_first_person_arms`, `k_first_person_body`) always draw level 0.

Rough budget: level 1 at about 1/4 of the triangles, level 2 at about 1/16.

Costs:
- About a third more mesh memory.
- Start-up time: cheap with the simplifier route; with the builder route, coarse builds cost about 1/8 per doubling of the cell.
- Popping at the level switch, which needs screenshot review by the art-critic.

### C. Scale with load (small, after B)

- A config option for mesh detail: `high | medium | low | auto`. Wire it through the config page, `docs/KEYS.md` if a key is involved, and a `P-CFG` playtest step.
- `auto` shifts a level bias up when the smoothed main frame time stays over `k_main_frame_budget_ns` (with `render.acquire` as the GPU-wait signal), and recovers slowly.
- Render-side only. No sim or wire impact, so determinism is untouched.

## Open decisions for the developer

- Is the new dependency (meshoptimizer) acceptable, or the builder route instead?
- Pixel thresholds for the levels: what screen size counts as "close enough to see the sockets"?
- Does C ship with B, or wait for a measured need?
- Should the head issue (26-11-01-08) close on B landing, or does it also want its adaptive-cell mesher?
