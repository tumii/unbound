# Analysis: layer-0-only call sites (multi-layer sim consumption)

**A survey, not a living plan.** It is the site-by-site inventory
[PLAN-multilayer-sim.md](PLAN-multilayer-sim.md) item 4 asks for ("extend the
terrain-only helpers as they bite — currently all layer-0 only, documented gaps
not silent"): what each call site assumes and what breaks on a real multi-layer
map (`maps/cave.fpsmap` — layer 0 floor, layer 1 ceiling with four walled
elevator shafts + one open skylight, layer 2 mountain top). The phasing lives in
the plan; follow that, not this.

Companion to [PLAN-structures.md](PLAN-structures.md), whose "Multi-valued
height: what a box breaks, and how each system copes" made the same per-system
disposition for structure primitives. Several sites below are already
dispositioned *there* for structures; this gives the *layer* answer at the same
call site rather than re-litigating.

Method: grepped `sampleGround|layers\[0\]|layers\.at(0)|\.layers` across `src/`,
read every call site and its immediate caller. `MapLayer::kinds` (hole/wall) is
parsed by `loadMap` but **read by no production code outside
`world/map_data.*` and `world/map_compile_lib.cpp`**. `cave.fpsmap` carries zero
`StructurePrimitive`s — its shafts are baked entirely as `CellKind` wall/hole
cells — so `map.structures.empty()` is true there and every structure-support
path in `physics_world.cpp` is a no-op. **The cave map currently behaves as a
single flat heightfield equal to its layer-0 floor:** nothing above the floor
collides, supports, blocks, or renders.

Snapshot date: 2026-07-31.

**Status update (same day):** findings #1 and #2 are **LANDED** — the sim now
consumes multi-layer maps (see STATUS.md). The paragraph above describing the
cave as a flat room is the *pre-consumption* state, kept because it is what the
survey measured; it is no longer true. Findings #3–#7 stand as written.

## Ranked findings

### 1. REQUIRED — player ground contact reads layer 0 only

`step()`'s `ground0` ([physics_world.cpp:338](../src/fpsz/physics/physics_world.cpp#L338))
and `ground1` ([physics_world.cpp:821](../src/fpsz/physics/physics_world.cpp#L821))
both call `sampleGround`, which is `map.layers.at(0)` unconditionally.

On `cave.fpsmap`: grounding, the walk/ski slope normal, and the fall-through
test all resolve against the floor no matter where the body is in z. A player
skiing up a shaft gets **no support from the wall** — `CellKind` is never read
here — so the plan's "ski the shaft walls" hook, the whole point of the fixture,
does nothing. A body that reaches layer 2 is not standing on anything the
physics recognizes: `ground1` still reports the floor far below, so it falls
through the ceiling (which also stops nothing from below) back to the floor.

Required for a cave-shaped map to be playable at all. This *is* the plan's
Phases 1–3; tracked there, not separately in ISSUES.

### 2. REQUIRED (same class) — projectile ground collision reads layer 0 only

The ground block at [projectile.cpp:244](../src/fpsz/physics/projectile.cpp#L244)
uses the same `sampleGround` and only stops/bounces against the layer-0 height.

On `cave.fpsmap`: a round fired at the ceiling or up a shaft flies through solid
rock until it exits the map bounds or descends back below the floor — no
ceiling detonation, no registering a shot through the skylight. Structures are
irrelevant here (the cave has none).

Same fix as #1: one query, two call sites. Tracked by the plan.

### 3. DEFERRED, DOCUMENTED — aim/spawn raycast is layer-0 only

`intersectRayWithHeightfield`
([heightfield_pick.cpp:15](../src/fpsz/render3d/heightfield_pick.cpp#L15))
raymarches against `sampleGround`; its header already says "layer 0" explicitly.

A mouselook aim ray or map-select spawn pick passes through the ceiling/mountain
and lands on the floor underneath — you cannot aim at or click to spawn on a
ceiling cell, shaft wall, or mountain top, even once #1 lets a body stand there.

Matches PLAN-structures' accepted disposition for this exact function
("left terrain-only initially; extending the raymarch is a later, self-contained
upgrade"). Extend once #1 makes upper layers reachable — until then the gap is
invisible, there is nothing to aim at. Filed in ISSUES.

### 4. DEFERRED, DOCUMENTED — spawn height ignores layers above 0

`spawnSurfaceHeight` ([map_data.cpp:281](../src/fpsz/world/map_data.cpp#L281))
takes the max of layer-0 terrain and every structure top at (x, y), never a
higher `MapLayer`. Its sole caller `makeSpawnState`
([session.cpp:326](../src/fpsz/app/session.cpp#L326)) feeds both the local spawn
factory and `GameHost`'s. The server's own spawn clamp
([game_host.cpp:128](../src/fpsz/server/game_host.cpp#L128)) is purely
horizontal, so it adds no layer gap of its own.

Every spawn resolves its z to the floor; you can never spawn on the mountain top
or a ceiling ledge. Not blocking — the cave is reachable on foot from a floor
spawn. Same shape as PLAN-structures' "spawning on roofs deferred" call. Filed
in ISSUES.

### 5. DEFERRED, DOCUMENTED, LOW — birds-eye / 2D slice views read layer 0 only

`drawGround` ([renderer.cpp:379](../src/fpsz/render/renderer.cpp#L379)) and
`drawBirdsEyeView` ([renderer.cpp:798](../src/fpsz/render/renderer.cpp#L798))
sample layer 0 exclusively.

The 2D slice shows only the floor line — no ceiling, no mountain, no indication
a shaft exists at a given x. Birds-eye normalizes its shading against the
floor's height range, so the cave reads as a flat room and shafts are not
visually distinguishable.

Exactly the disposition PLAN-structures already gives these two functions: the
2D view is the movement/netcode test bench, not an authoring view; honest about
showing only the floor, not silently wrong. Cosmetic. Filed in ISSUES.

### 6. OUT OF SCOPE — 3D terrain mesh/render reads layer 0 only

`buildTerrainChunks` ([terrain_mesh.cpp:29](../src/fpsz/render3d/terrain_mesh.cpp#L29)),
`TerrainRenderer`'s height-range palette
([terrain_renderer.cpp:60](../src/fpsz/render3d/terrain_renderer.cpp#L60)) and
`StructureRenderer`'s matching read
([structure_renderer.cpp:55](../src/fpsz/render3d/structure_renderer.cpp#L55))
all mesh/shade layer 0 only, so nothing above the floor is drawn.

The plan scopes this out explicitly under "Not the sim's job": rendering layers
> 0 is a separate render task once the sim consumes them. No ISSUES entry.

### 7. TOOLING, LOW, LATENT — `ground_relative` placement resolves against layer 0

`placeStructures` ([map_compile_lib.cpp:203](../src/fpsz/world/map_compile_lib.cpp#L203))
resolves a `ground_relative` structure's z via `sampleGround` — layer 0 — before
mirroring. A structure authored to sit on an upper layer would land far below.
Not currently exercised: no checked-in map combines multi-layer with structures.
Compiler-side, folded into the consolidated ISSUES entry as a one-line flag.

## Summary

| # | Site | Blocking? | Tracked by |
|---|---|---|---|
| 1 | `physics_world.cpp` `step()` ground0/ground1 | **Required** | PLAN-multilayer-sim Phases 1–3 |
| 2 | `projectile.cpp` ground block | **Required** | PLAN-multilayer-sim Phases 1–3 |
| 3 | `heightfield_pick` aim/spawn raycast | Deferred, documented | ISSUES (consolidated entry) |
| 4 | `spawnSurfaceHeight` / `makeSpawnState` | Deferred, documented | ISSUES (consolidated entry) |
| 5 | `renderer.cpp` 2D slice + birds-eye | Deferred, cosmetic | ISSUES (consolidated entry) |
| 6 | 3D terrain/structure mesh + shading | Out of scope | PLAN-multilayer-sim "Not the sim's job" |
| 7 | `map_compile_lib` `ground_relative` | Latent, unexercised | ISSUES (one-line flag) |
