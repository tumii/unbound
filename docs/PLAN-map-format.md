# Plan: authorable map format (image heightmap + JSON manifest)

Proposed, phased; design decisions user-confirmed 2026-07-23. Companion to
[PLAN-structures.md](PLAN-structures.md): that plan defines what a map
*contains*; this one defines how a human *authors* one. Today the only
authoring path is a compiled C++ generator (`gen_rolling_hills.cpp`) — edit,
rebuild, rerun. This plan replaces that loop with editable source assets and
a compile step.

## The idea

A map's **source** becomes two authorable assets:

- a **heightmap image** per layer (16-bit grayscale PNG; 1 px = 1 grid
  sample), painted in any image editor or terrain generator;
- a **manifest** (JSON, via nlohmann/json) carrying the scales, mirroring,
  and the structure list (and, later, prefabs and presentation metadata).

A new tool, **`map_compile`**, bakes source assets into the existing binary
`.fpsmap`. Compilation is always an explicit tool run — no in-game manifest
loading or live reload (launching on a new map is near-instant, so the loop
is fast anyway). The game and server keep loading `.fpsmap` unchanged: no
image/manifest parsing anywhere near the sim, no new runtime dependencies,
`sampleGround` and the loader stay byte-identical. The tool is where normals
are computed (central differences on the height grid) — the bake step
`map_data.hpp` promises stays, it just moves from the analytic generator
into the compiler.

## Binding design decisions

### Manifest schema (integer-mm scales, human angles)

Lengths are **millimetres** (matching `StructurePrimitive` and the engine's
fixed-point theme; scales/offsets are *integers*), angles are **degrees**
(converted to radians at bake). One manifest per map, next to its image(s):

```json
{
  "name": "rolling_hills",
  "cell_size_mm": 4000,
  "mirror": "n",
  "layers": [
    { "heightmap": "ground0.png", "z_zero_mm": -20000, "z_step_mm": 2 }
  ],
  "structures": [
    { "kind": "wedge", "center_mm": [10000, 20000, 0], "ground_relative": true,
      "yaw_deg": 45.0, "half_mm": [4500, 1500, 3600] },
    { "kind": "arc", "center_mm": [0, 50000, 16000], "yaw_deg": 0.0,
      "radius_mm": 2000, "sweep_start_deg": 0.0, "sweep_deg": 90.0,
      "length_mm": 30000, "concave": true, "thickness_mm": 300,
      "edge": "rounded", "mirror": false }
  ]
}
```

- **Scales are per-map manifest data, never fixed.** `cell_size_mm` is the
  integer horizontal pitch per pixel. Height decodes per layer as
  `height_mm = z_zero_mm + px * z_step_mm` — an integer-mm affine map, so
  every decoded height is an exact millimetre and the 16-bit quantization
  step is exactly `z_step_mm` (e.g. step 2 → 131 m of range at 2 mm
  resolution). 8-bit input is rejected.
- **`z_zero_mm`/`z_step_mm` are per-layer** — each layer positions its own
  height range.
- **Extent is fence-post**, matching the engine grid: a W×H px image yields
  `width_mm = (W - 1) * cell_size_mm`.
- **Structure records** mirror `StructurePrimitive` 1:1 (kind + that kind's
  field subset). `ground_relative: true` makes `center_mm[2]` an offset
  from the terrain height sampled at (x, y) — resolved by the compiler, so
  hand-placing on terrain needs no height archaeology.

### Layer doctrine (working; confirmed at the caves decision point)

Layers alternate **ground, ceiling, ground, ceiling, …** from the bottom
up: layer 0 is the terrain (a ground); layer 1 is the first ceiling (the
underside of the first elevated slab); layer 2 that slab's walkable top;
and so on. In each pair (ceiling *n*, ground *n+1*) the two surfaces bound
one physical slab.

- **Pixel value 0 is the NO-SURFACE sentinel on layers > 0** (a hole in the
  slab). Layer 0 must be fully defined — value 0 there is just a height.
- **Hole masks must be identical across a slab's ceiling/ground pair** — a
  hole in the slab is a gap in both its faces. Values are integers, so the
  compiler validates exact mask equality and fails the bake on mismatch.
- Runtime still samples **layer 0 only**; multi-layer *sampling* stays
  gated on PLAN-structures Phase 4 (caves/interiors). The compiler accepts,
  validates, and writes multi-layer manifests from Phase 0 — the format is
  ready, the sim consumption is deliberately not.

### Mirroring (compile-time, exact)

`mirror` names **the mirror axis (edge) or mirror point (corner)** of the
authored image: `n | e | s | w` reflects across that edge (2× area);
`ne | nw | se | sw` names a corner, reflecting across both edges through it
(4× area). E.g. `mirror: "e"` — the east edge is the axis, the authored
image becomes the west half; `mirror: "ne"` — the authored image becomes
the south-west quadrant.

- **Terrain:** the seam sample row/column is **shared**, not duplicated (an
  authored W-wide image mirrors to `2W - 1` samples), so no flat one-cell
  plateau appears at the seam. Normals are baked **after** mirroring, so
  the seam's normal is exactly symmetric — the mirror gives, for free and
  exactly, the `h(x,y) == h(x,-y)` style invariant `gen_rolling_hills`
  maintains by hand for slice mode and gameplay symmetry.
- **Structures:** every authored structure gets a reflected copy per mirror
  plane. All three primitives are symmetric across their local x–z plane,
  so **reflection closes over the existing primitive set as a yaw
  transform — no new fields**: across an e/w seam plane,
  `x' = 2·x_seam − x`, `yaw' = π − yaw`; across an n/s plane,
  `y' = 2·y_seam − y`, `yaw' = −yaw`. Corner mirrors compose both.
- **Per-structure `"mirror": false`** opts a structure out of copying — for
  self-symmetric pieces placed on the seam (the bridge pattern), which
  would otherwise coincide with their own mirror image. The compiler
  additionally warns when a mirrored copy overlaps its source.

### Manifest I/O: nlohmann/json (decided, landed)

**nlohmann/json**, vendored as a single header under `third_party/json` and
visibility-restricted to `world/map_compile*` so it never enters the game/
server BUILD graph. JSON is what external terrain tools and future editors
emit/consume natively — interoperability is much of this format's point.
stb_image (the PNG layers) is vendored the same tool-scoped way.

### What stays out (deliberately)

Skyboxes / per-map presentation and custom mesh assets are **later**: the
manifest may not carry sections nothing consumes. When a sky system exists,
it gets an optional manifest section — additive, no format redesign. Same
for an interactive editor: this plan's deliverable *is* the stable
interchange format an editor would read/write.

## Phases — each ships alone, gated

**Phases 0–1 — LANDED** (`world/map_compile`; see STATUS.md "Map authoring").
Manifest parse (nlohmann/json), 16-bit PNG decode (stb_image), integer-mm
affine height decode, central-difference normals, multi-layer hole-mask
validation, the flat structure list, compile-time shared-seam mirroring
(terrain + structure reflection, `"mirror": false` opt-out, on-seam overlap
warning), and `ground_relative` z — all unit-tested. Tool deps are
visibility-restricted to the tool, never in the game/server graph.

**Phase 2 — rolling-hills convergence gate — LANDED (numeric; playtest
deferred).** `world/map_export` bakes any `.fpsmap` back to a 16-bit PNG +
manifest; the generator's map was exported once to `maps/rolling_hills_source/`
and `map_compile` now produces the shipped `.fpsmap` from it. Numeric
convergence generator → compiled: height delta max 2.0 mm (= `z_step_mm/2`,
z_step 4 mm), normal angle (central-diff vs analytic) mean 0.10° / p99 0.23° /
max 2.28°. `gen_rolling_hills` is **deprecated and out of the loop** (kept as
the reference the source was exported from) — per the user the compiled map
ships now and the gameplay playtest (GPU-only) is deferred to a later pass.
**Phase 2.5 — multi-layer authoring validation (3-layer cave) — LANDED.** Stress
the dormant multi-layer + hole-mask path on a realistic authored map: a central
cave with multiple exits to the surface (layer 0 = cave floor; layer 1 =
ceiling; layer 2 = mountain top; exits = identical holes in the slab's
ceiling/ground pair). **Pure format/compiler validation** — the runtime
samples layer 0 only (multi-layer *consumption* is built by the parallel sim
stream, gated on PLAN-structures Phase 4), so there is no cave walkthrough
here. The two streams share only the format contract (`.fpsmap` layers + the
layer doctrine + hole-mask rules); the cave map is the handoff fixture the sim
stream targets. Delivered: `maps/cave_source/` (`gen_cave.py` + three PNG
layers + `cave.json`) → `maps/cave.fpsmap` (101×101, 1037 identical exit-hole
pixels on the slab pair); a `MultiExitCavePreservesAllHoles` unit test plus the
existing mask-mismatch / dangling-ceiling / layer-0 tests cover the mechanics.
No visualizer.
**Phase 3 — vertical connectors (kind-mask walls) — LANDED.** A per-layer
optional **kind mask** (an 8-bit image beside a height layer: 0 = surface,
1 = hole, 2 = WALL_UP, 3 = WALL_DOWN, 4 = WALL_BOTH) lets a column carry a
straight vertical wall between its height on layer n and the paired layer's
height — the skiable *sides* a hole's opening lacks (an elevator shaft = a slab
hole for the opening + walls lining it). WALL_UP on layer n pairs WALL_DOWN on
n+1 (WALL_BOTH does both, so shafts stack through a middle layer), validated at
bake like the hole masks; holes stay the height-PNG sentinel, so the mask adds
walls without disturbing them. The per-cell kind is written into the `.fpsmap`
(`MapLayer.kinds`, `CellKind`) as the sim contract. Bake: a wall cell gets a
**horizontal** normal (summed direction to neighbouring hole cells —
z-invariant; straight faces + corners fall out); surface cells keep the
up-facing gradient normal; holes are skipped. **Pure format/compiler
validation** — *which* surface a body contacts at a shared (x, y) is multi-layer
selection the sim stream owns; see
[PLAN-multilayer-sim.md](PLAN-multilayer-sim.md). Delivered: `maps/cave.fpsmap`'s
four side shafts are walled (256 WALL_UP ⇔ 256 WALL_DOWN) with the central
skylight left open; `MapCompileWall.*` tests cover wall normals + pairing.

**Phase 4 — prefabs ("custom structures just for this map").** A `prefabs`
manifest section: named groups of primitives in a local frame, instanced
with position/yaw (and optionally a local mirror) — the manifest equivalent
of `appendHouse`/`appendBridgeUnit`. Kept last: the flat list is sufficient
to ship, and prefab semantics are cheaper to design with real authored maps
in hand. *Acceptance:* instancing round-trip tests; the rolling-hills house
expressed as a prefab matches its C++-generated primitive list.

**Out of scope:** skybox/presentation sections; custom meshes; runtime
sampling of layers past 0 (PLAN-structures Phase 4 decides); manifest
loading or auto-compilation inside the game; an interactive editor
(enabled by, not part of, this plan).

## Risks

- **Schema churn.** The compiler targets the `GameMap` struct, not file
  bytes, so it inherits any format change for free. The structure set has
  settled (box/wedge/arc), so the manifest field set is stable; the `.fpsmap`
  format is now a single unversioned dev format (GUIDELINES).
- **Convergence gate honesty (Phase 2).** Finite-difference normals are close
  to analytic but not byte-identical (max 2.28° here); retiring the generator
  shifts replay pins and, marginally, ski feel. Retired on the numbers with the
  gameplay playtest deferred (user call, GPU-only) — revisit feel when a
  playtest is possible.
- **Determinism.** The compiler must be deterministic (same inputs → same
  `.fpsmap` bytes) so maps are reproducible from source; no wall-clock, no
  parallel-nondeterministic loops in the bake. Runtime determinism is
  untouched by construction (the game never sees the source assets).
- **Dependency creep.** stb_image and the JSON header are visibility-
  restricted to `world/map_compile*`, so they cannot enter the game/server
  graph (stronger than a lint tripwire).

## Touch list

- **`world/map_compile.cpp` + `map_compile_lib.{hpp,cpp}` + `map_compile_test.cc`**,
  **`world/BUILD.bazel`**, **`third_party/{json,stb}`** — LANDED (Phases 0–1):
  manifest parse, PNG decode, height/normal bake, layer-mask validation,
  mirror, `ground_relative`, structure emit; unit-tested, tool-scoped deps.
- **`world/gen_rolling_hills.cpp`** — Phase 2: gains the PNG + manifest
  export used by the convergence gate; retired if the gate passes.
- **`world/map_compile_lib` + `map_compile_test`** — Phase 3: per-layer
  kind-mask parse, wall-pair matching validation, horizontal wall-normal bake;
  a walled-shaft variant of the cave fixture.
- **`docs/`** — a commented example manifest beside a test fixture (Phase
  2/2.5); the layer doctrine above is the format contract the parallel sim
  stream reads.
