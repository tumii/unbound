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
- a **manifest** (JSON or house custom format — see the Phase 0 decision)
  carrying the scales, mirroring, and the structure list (and, later,
  prefabs and presentation metadata).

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
      "radius_mm": 2000, "sweep_deg": 90.0, "length_mm": 30000,
      "concave": true, "thickness_mm": 300, "edge": "rounded",
      "mirror": false }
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

### Manifest I/O: JSON library vs house custom format (decide at Phase 0)

Both are viable; the choice is deferred to Phase 0 kickoff. The facts that
decide it:

- The house precedent (`config/game_config.cpp`) is a **flat
  `key = value`** per-domain format driven by a field-descriptor table — it
  has no nesting and no arrays. A manifest needs **lists of records**
  (structures, layers) and later **nested prefabs**, so "custom like the
  configs" means writing a new small recursive parser, not reusing the
  config one. Cost: a few hundred lines + tests; benefit: zero third-party
  deps, full control, one house style.
- **nlohmann/json** is a single header, tool-scoped only (never in
  game/server BUILD deps): near-zero integration cost, and JSON is what
  external terrain tools and future editors emit/consume natively —
  interoperability is much of this format's point.
- Lean JSON unless a strong no-third-party stance wins: the manifest is an
  interchange format first, and hand-rolled parsers earn their keep only
  where the format is ours alone (as the configs are).

### What stays out (deliberately)

Skyboxes / per-map presentation and custom mesh assets are **later**: the
manifest may not carry sections nothing consumes. When a sky system exists,
it gets an optional manifest section — additive, no format redesign. Same
for an interactive editor: this plan's deliverable *is* the stable
interchange format an editor would read/write.

## Phases — each ships alone, gated

**Phase 0 — manifest + compiler core.** Decide manifest I/O (above). New
tool `world/map_compile` (thin `main` over a unit-testable lib target):
parse the manifest, load 16-bit PNG layers (stb_image), decode heights via
the integer-mm affine map, validate multi-layer hole masks, bake normals by
central differences, emit the flat structure list (absolute z only), write
`.fpsmap` v3 through the existing `saveMap`. Tool-only deps: stb_image
(+ the JSON header if chosen). *Acceptance:* synthetic-image unit tests (a
known inclined plane decodes to the exact analytic normal; z endpoints
exact in mm; a mask mismatch fails the bake); manifest→`GameMap` structure
fields round-trip; a compiled map loads and plays.

**Phase 1 — placement + mirroring.** `ground_relative` z (terrain sampled
at the structure's (x, y), pre-mirror); the `mirror` axis/point field for
terrain (shared seam row, post-mirror normal bake) and structures
(reflection transforms above, `"mirror": false` opt-out, overlap warning).
*Acceptance:* mirror unit tests — height symmetry exact to the float bit,
structure copies land at reflected positions with the transformed yaw for
all three kinds; a corner mirror quadruples counts; seam normals symmetric.

**Phase 2 — rolling-hills convergence gate.** Export the generator's
terrain to a 16-bit PNG + manifest (structures export 1:1 — they are
already mm doubles); compile; compare against the generator's `.fpsmap`
numerically: max height delta (bounded by `z_step_mm / 2` by construction)
and max normal angle delta (finite-difference vs analytic). If the deltas
are negligible — confirmed by a user playtest on the compiled map —
**retire `gen_rolling_hills`** and make the PNG + manifest the shipped
map's source; one pipeline, not two. If not, the generator stays and the
compiler remains additive. *Acceptance:* the comparison report itself +
the user's call.

**Phase 3 — prefabs ("custom structures just for this map").** A `prefabs`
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

- **Schema churn.** `StructurePrimitive` is still growing under
  PLAN-structures (v3 just added thickness/edge). The compiler targets the
  `GameMap` struct, not file bytes, so it inherits format bumps for free —
  but the manifest field set should be finalized only after the structure
  set settles (post PLAN-structures Phase 2).
- **Convergence gate honesty (Phase 2).** Finite-difference normals are
  close to analytic but not byte-identical; retiring the generator shifts
  replay pins and, marginally, ski feel. The gate is numeric *plus*
  playtest — do not retire on the numbers alone.
- **Determinism.** The compiler must be deterministic (same inputs → same
  `.fpsmap` bytes) so maps are reproducible from source; no wall-clock, no
  parallel-nondeterministic loops in the bake. Runtime determinism is
  untouched by construction (the game never sees the source assets).
- **Dependency creep.** stb_image / the JSON header stay in the tool's
  BUILD deps only; a lint tripwire is cheap (no `#include` of either
  outside `world/map_compile*`).

## Touch list

- **`world/map_compile.cpp`** (new) — thin CLI main.
- **`world/map_compile_lib.{hpp,cpp}`** (new) — manifest parse, PNG decode,
  height/normal bake, layer-mask validation, mirror, structure emit;
  unit-tested.
- **`world/map_compile_test.cc`** (new) — synthetic fixtures per phase.
- **`world/gen_rolling_hills.cpp`** — Phase 2: gains the PNG + manifest
  export used by the convergence gate; retired if the gate passes.
- **`world/BUILD.bazel`** — tool + lib + test targets.
- **third-party** — stb_image (+ JSON header if chosen), tool-scoped.
- **`docs/`** — manifest schema reference once Phase 0 lands (or a
  commented example manifest checked in beside a test fixture).
