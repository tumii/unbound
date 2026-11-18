# PLAN-mesh-lod: suit mesh detail by distance (dynamic LOD)

Status: draft (findings and open decisions; no plan-sized piece is ready yet)
Pair: to be set per piece (see "Pieces")
Backlog source: docs/backlog/MAJOR3-render-mesh-lod.md
Related: docs/plans/PLAN-RUNWAY-visual-fidelity.md decisions 2, 9, 10, 16 (quality parameter, builder route for distance levels, speed first below `ultra`, per-frame primitive levels)
Owner of the plan: planner + developer.

## Goal

Keep full-detail suit meshes for close views and stop paying for them when an agent is a few pixels tall: pick a coarser mesh per agent by its size on screen.

## What already landed since the backlog item was written

Read for this draft.
- **Item A of the backlog (skip draws outside the view) is done:**
  - rigid entity draws and terrain chunks outside the frustum are not drawn (`render/view_cull.hpp`, `render/terrain_chunk_cull.hpp`);
  - an agent whose draw-reach sphere is outside draws only its shadow and cord (`render/agent_cull.hpp`).
- **Per-frame primitives already have levels by on-screen size:**
  - spheres, cylinders, frusta and cones pick one of four unit meshes by on-screen radius (`render/detail_level.hpp` `roundDetailLevel`, chord bound `k_round_chord_px = 0.25`);
  - striped tubes thin by screen size.
  - `DetailScale` and `projectedSizePx` give the pixels a world size covers this frame; `EntityRenderer::setDetailScale` is set per frame (`renderer3d_impl.cpp:1495`).
- **Suit meshes have a quality parameter** (`render/mesh_quality.hpp`, `MeshQuality {k_high, k_ultra}`, graphics key `mesh_quality`, applied on relaunch):
  - chord error 0.5 / 0.25 mm, cell scale 1 / 0.71, segment turn 7.5 / 5 degrees;
  - one table set is built at start-up (`buildSuitMeshUpload(quality)`, `renderer3d_impl.cpp:205`) and chosen per agent only by faction (`meshesFor(state)`, `:810`; about 12 call sites for agents and the ego).
- **The CORE head was rebuilt** (issue 26-11-01-08 closed). Today's totals at `high`, from `mesh_stats` on BASE `7858cdc` (`generated/probe/mesh-lod-1/`):

  | faction | light | medium | heavy |
  |---|---|---|---|
  | MERC | 92,432 | 99,012 | 106,148 |
  | CORE | 86,700 | 90,784 | 119,536 |
  | DEEP | 84,328 | 97,188 | 101,900 |

  The backlog's CORE heavy figure was 208,624.

## Measured: coarser levels through today's builders

Probe mesh-lod-1 (BASE `7858cdc`, `generated/probe/mesh-lod-1/`):
- **Sanity:** the `high` and `ultra` tables are byte-identical before and after the patch.
- **Patch:** `MeshQuality` gains `k_medium` (chord error 2 mm, cell scale 2, turn 15 degrees) and `k_low` (8 mm, 4, 30 degrees).
- **Every builder completes** at both levels for all nine suits. Build time barely changes: 0.2 to 2.0 s per suit at `high`, the same at `low`.
- **They barely shrink:** medium is 77 to 86 % of `high` and low is 71 to 83 %, against the backlog's target of about 25 % and 6 %.
- **Fixed-detail parts:** 177 of 276 part rows stay at exactly 100 % at `low`: head, jaw, neck, yoke, chest, abdomen, pelvis, upper arm, forearm, hand, thigh, shin and ankle in most suits. The MERC and DEEP backpacks stay at 97 to 99 %. Only joint balls, the CORE head and optics, the CORE backpack and some feet fall below 60 %.
- **Cause, read in the code:** only the CORE helmet multiplies its cell by `meshCellScale(quality)` (`helmet_twin_domes.cpp:170`). The other big builders take fixed cells with no quality argument:
  - `undersuitCellMm(suit, part)` (`render/anatomy_mesh.hpp:22`);
  - `coreSkinCellMm` (`core_muscle.hpp:419`, capped by `k_core_skin_cell_max_mm = 14`);
  - `k_pack_cell_mm = 6` and `k_housing_cell_mm = 4` (`mount_mesh.hpp:89,122`);
  - `mannequinCellMm`.
  
  `segmentsAround` also floors at `k_mesh_min_segments = 12`.

Conclusion: no piece is easy yet. Selecting a level per agent is mechanical (`meshesFor` gains a level), but with today's builders it saves about 20 %. The builders have to coarsen first, and that is where the risk lies. The backlog's warnings still hold there: `joinSkinChain` seams, baked mail-skin rings, tone edges, the CORE socket rim.

## Measured: draw count is the cost, and instancing removes it

Probe draw-instancing-1 (BASE `6c4a7e0`, `generated/probe/draw-instancing-1/`):
- Setup: RX 7700 XT, RADV, 1920x1080 offscreen. Small 256-triangle spheres, drawn one per draw with today's two uniform pushes, against one instanced draw over a storage buffer.
- 27,000 draws: recording 3,989 µs against 83 µs, frame 5,620 µs against 990 µs.
- 5,000 draws: frame 1,301 µs against 311 µs.
- The images are byte-identical at every count.
- `debug_mode` changes nothing on this machine (no validation layer installed).

After instancing, the remaining 27,000-draw frame (about 1 ms) is mostly GPU time for 6.9 M triangles. That is where pieces 2 and 3 (triangle levels) start to pay.

## Pieces (order decided 2026-11-18: draw count first)

0. **Instanced entity draws:** its own plan, `docs/plans/PLAN-entity-instancing.md` (pair high). It goes first.
   - Per-agent draws today (probe agent-draws-3, BASE `3986fe3`): CORE heavy 790, MERC heavy 695, DEEP heavy 289.
   - The carrier arms make up 541 of each MERC and CORE heavy's draws (tube-arm stripes, piece 4).
1. **LOD-0, measure** (playtest, no code): the frame-time steps P-PERF-09 (mesh cost facing 16 CORE heavies: "If facing the CORE group holds the budget, mesh detail levels are good practice only; if not, they are the next plan"), P-PERF-10 and P-PERF-11 are unrun. Run them after piece 0 together with its P-PERF-12. Their result decides whether pieces 2 to 4 are urgent.
2. **LOD-1, builders coarsen** (pair high or art-ultra; about 6 to 8 builders):
   - pass `quality` into `undersuitCellMm`, `coreSkinCellMm`, the pack and housing cells, and the mannequin cell, scaling each by `meshCellScale(quality)`;
   - lower `k_mesh_min_segments` for the coarse levels;
   - add `k_medium` and `k_low` as internal levels: the config key stays `high | ultra`; note that `mesh_quality_test` pins "medium" as an unknown token;
   - acceptance: per-suit totals at most 40 % (medium) and 15 % (low) of `high`, seams closed, and art-critic shots at the distances where each level is used.
   - A probe per builder family comes first: seam and manifold checks at the coarse cells.
3. **LOD-2, selection** (pair normal):
   - `m_suit_meshes` holds one table set per level;
   - each agent's level is the coarsest whose chord error projects to at most `k_round_chord_px` (0.25 px), from `projectedSizePx` of the suit height at the agent. For a 1.8 m suit: `high` above about 225 px tall, medium from about 225 px down to about 56 px, low below;
   - hysteresis of about 10 % per agent, kept by agent id as `m_hand_follow_hold` is;
   - the ego in first person always draws the configured level;
   - debris uses its agent's level;
   - start-up builds every level (time measured in piece 2);
   - memory: about a third more mesh data.
4. **LOD-3, fewer draws built per agent** (after piece 0; it then saves CPU build time in `render.agents`, not draw submission):
   - stripe chains drawn as spheres and cylinders (tube-arm stripes, `entity_effects.cpp` `addTubeArms`) become one `addSkinnedTube` each, the way tentacles already are: own plan `docs/plans/PLAN-tube-arm-skin.md` (ready; smooth skin and flat bands decided 2026-11-18);
   - far agents skip primitive groups whose projected radius is below about half a pixel (thruster detail, carrier-arm segments, fingers).
   
   The art critic judges both at the distances where they apply.
5. **LOD-4, scale with load** (backlog C): `auto` bias from the main frame time; after piece 3.

## Open decisions for the developer

Decided 2026-11-18: draw count first (piece 0); triangle levels wait for the measurements after it.

1. Level ladder: two coarse levels (2 mm and 8 mm chord error) as probed, or one?
2. Selection rule: the 0.25 px projected chord error (the round primitives' bound), or explicit pixel thresholds per level?
3. Piece 4's rule: which parts a far agent may drop, judged by the art critic at which distances.

## Follow-ups noticed

- `GpuContext` always asks SDL for `debug_mode` (`gpu_context.cpp:21`). On a machine with the Khronos validation layer installed, SDL then enables it for every call ("expect debug level performance", `SDL_gpu_vulkan.c:12072-12081`). This was not measured here, because the layer is not installed. Planned as `docs/plans/PLAN-gpu-debug-opt-in.md` (ready).

## Not established

- Any frame time on real hardware.
- Whether the coarse builders keep seams closed (no check ran at the coarse cells beyond "builds without error").
- Start-up time with all levels built: same order per suit per level as `high`, so about 2 to 3 times today's suit build at start-up.
