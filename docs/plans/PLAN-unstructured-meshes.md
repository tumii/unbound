# PLAN-unstructured-meshes: procedural rock and cliff meshes, faceted glowing crystals with their light

Status: ready
Pair: art-ultra
Backlog source: none (the draft was given in the planning session; quoted below)
Concept sources: none (no `guidance/` CSV row covers map visuals; checked `guidance/deviation-*.md` and `guidance/under-playtest-*.md`: none touch structures or map rendering)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The draft, verbatim:

> add new type of map entities (next to terrain and structures): unstructured terrain.
> this encompasses rocks, cliffs, trees etc.
> they shall be able to be composed from blocks like structured terrain but usually get a mesh to make them visually more pleasing. Also, you cannot attach to them.
> We start with rocks, that default to capsule shapes, but may be tilted in a direction. next are cliffs, basically unstructured walls that are modelled as walls (with round corners) from a collision perspective, but are not skiable, though you may stand and ski on unstructured terrain, if it is horizontal and large enough.
> add a small dev test map with some rocks, tilted and not and a mini stonehenge and a cliff and a glowing crystal, tilted on the side on the cliff as mvp.

Decisions taken with the developer:
- **Meshes:** each feature's mesh is procedural: the union of its collision blocks plus seeded noise, meshed by surface nets, bounded to a few cm of the collision surface.
- **The crystal:** it juts tilted from the cliff, glows with bloom, and lights its surroundings with a static local light in its colour.

This is part 6 of the unstructured-terrain series. It starts after both of these are on `main`:
- part 4, `PLAN-unstructured-authoring`: manifest features and the `rock_garden` dev map;
- part 5, `PLAN-unstructured-band-mesher`: `buildSurfaceNetsBand`, surface nets sampled only in bricks the surface can cross.

## Goal

Rocks and cliffs stop looking like grey capsules and boxes. Each feature is drawn as one weathered solid: blocks merge smoothly, edges are softened, and the surface carries a little relief and tonal variation. It never strays more than a few centimetres from what bodies collide with. A crystal is a faceted, glowing prism that blooms and casts its colour on the cliff and ground around it. This is the "visually more pleasing" half of the draft, and the look the dev map was built to show.

## Scope

- In:
  - New render leaf `src/unbound/render/feature_mesh.{hpp,cpp}`:
    - the block and feature distance functions;
    - the mesh cell rule;
    - the feature meshes (surface nets for rock, cliff and non-capsule crystal blocks; a faceted hexagonal prism for capsule crystal blocks);
    - `featureLights`.
  - `buildStructureMesh`: a structure inside a feature run emits no geometry.
  - `StructureBatch` gains `feature` and `emissive`; `mergeStructureBatches` keeps feature batches apart.
  - `StructureFragUniforms` gains a `feature` vec4. `makeStructureFragUniforms` takes the batch's feature data.
  - `structure.frag`: feature draws skip the grid and the crease outline, take a tone variation by look, and add their emission. `tools/shaders/recompile.sh` regenerates `structure.frag.spv`.
  - `StructureRenderer` appends the feature meshes.
  - `Renderer3d` adds `featureLights(map)` to the frame's local lights.
  - Scene script `tools/scene_viewer/scenes/map_h_rock_garden.sh` for the art critic.
- Out (the coder must not touch these):
  - The 2D view and the overview map: features keep drawing their primitives' slices and footprints.
  - Collision, the sim, the map format, the manifest, `rock_garden`'s layout.
  - Trees; per-feature light keys in the manifest.
  - `surface_nets.{hpp,cpp}`: the narrow-band mesher is part 5's, used as it is.
  - The editor (part 7).

## Current state

- **`src/unbound/render/surface_nets.hpp`** (`:surface_nets`, 60 dependents):
  - `buildSurfaceNets(sdf, grid, tone) -> EntityMeshData`.
  - After part 5, also `buildSurfaceNetsBand(sdf, grid, lipschitz, tone)`: the same triangles, sampling only the bricks of `k_surface_nets_brick_cells` cells whose centre value is within `lipschitz` × half diagonal of 0.
  - It is deterministic and samples `sdf` once per grid corner.
  - Each vertex lies in its cell, and its normal is the unit central-difference gradient.
  - The mesh is closed when `sdf > 0` on the whole grid boundary.
  - Open issues ISSUE 26-10-05-00 and ISSUE 26-11-02-16 (ambiguous faces can open a mesh).
  - The mannequin meshes use it at start-up.
- **`src/unbound/render/structure_mesh.hpp`** (`:structure_mesh`, 28 dependents):
  - `StructureVertex` is position, normal, `local_position`, `edge_mm` (52 bytes).
  - `StructureBatch {first_index, index_count, style}`.
  - `k_no_edge_mm` (`:80`) marks a non-crease edge.
  - `buildStructureMesh` emits one batch per structure in map order (the rule in its `\detail`), capsules included since part 3.
- **`src/unbound/render/structure_renderer.{hpp,cpp}`** (`:structure_renderer`, 15 dependents):
  - The constructor (`structure_renderer.cpp:114`) builds `buildStructureMesh(map)` plus the styled region walls, merges batches (`mergeStructureBatches`: equal `style` and contiguous), and uploads once.
  - `render()` pushes `makeStructureFragUniforms(…, style, light, shadow)` per draw.
  - `renderDepth()` draws the same draws for the sun shadow map.
  - `StructureFragUniforms` is 13 vec4, 208 bytes (`static_assert`).
- **`src/unbound/render/shaders/structure.frag`:**
  - Applies a height palette with the fill blended by its alpha, a structure-local grid (1 m, `grid_color`), a crease-edge outline (`edge_mm`, `outline_color`), the key light, sun shadow, local lights (slot 2) and fog.
  - Adds an `emissive` term after fog weighting (`color = mix(fog, lit, fog) + emissive * fog`, `:299`); rubber patch rims already use it.
  - GLSL is compiled to the checked-in `.spv` by `tools/shaders/recompile.sh`; Bazel only embeds the `.spv`.
- **Bloom:** the scene target is HDR (`k_scene_color_format` R16G16B16A16_FLOAT). Bloom's bright pass keeps what exceeds `k_bloom_threshold` = 1 (`render/glow_tuning.hpp:17`). `glowPeak(GlowLevel::k_bright)` = `k_glow_peak_bright` = 2.
- **Local lights:**
  - `render/local_light.hpp` `LocalLight {position_mm, radius_mm, color}`; up to `k_max_local_lights` = 128 per frame.
  - `render/local_lights.hpp` provides `lightHue`, `packLocalLights` (keeps the most important by `localLightImportance` when over the limit; overview packs none) and `localLightAt` (the shader's light term). Terrain and structures receive local lights.
  - `Renderer3d` (`render/renderer3d_impl.cpp`, target `:backend_3d`) clears `m_local_lights` each frame (`:1568`), appends thruster, round and explosion lights, then packs them (`:2112`).
  - The `Renderer3d` constructor builds `m_structure` from the map (`:333`). A map change builds a new renderer.
- **Part 4 (on `main` before this plan):**
  - `GameMap::features` (`world/map_feature.hpp`: `look`, `first_structure`, `structure_count`, `seed`); feature blocks are `k_unstructured` structures in contiguous runs after every other structure.
  - Allowed block kinds: box, wedge, frustum, sphere, capsule.
  - `rock_garden` holds:
    - 4 capsule rocks (one a half-buried dome of radius 4000);
    - 5 trilithons of 3 boxes each, and a box altar;
    - a 4-point cliff (4 vertical round caps and 3 yawed boxes, 13 m tall, 60 m long);
    - one capsule crystal (radius 400, half length 1500, cyan fill (0.35, 0.85, 1.0, 1)).
- **Scene viewer:** `--map <name>` loads `maps/<name>.fpsmap`; `--camera free --camera-frame world --camera-at … --look-at …` places a world camera (`tools/scene_viewer/scenes/bend_a_facets.sh` is the pattern for map shots).

## Design

Modules: `src/unbound/render` only, plus one scene script under `tools/scene_viewer/scenes/`.
- **New target** `//src/unbound/render:feature_mesh`, deps:
  - `:structure_mesh` (vertex and batch types, `k_no_edge_mm`), `:surface_nets`, `:entity_vertex`, `:local_light`, `:local_lights` (`lightHue`), `:glow` (`glowPeak`);
  - `//src/unbound/world:map_data`, `//src/unbound/world:structure_frame`;
  - `//unbound/structure:structure_primitive`, `//unbound/common:types`.
- **Dependents:** `:structure_renderer` and `:backend_3d` gain a dep on `:feature_mesh`.
- **No new package edge:** render → world exists.
- **Determinism:** no sim, wire or map change. The mesh is built once per map load, on the render thread, like the structure mesh, from the map and each feature's seed alone, so every client builds the same mesh.

### Block distance (`featureBlockDistanceMm`)

The signed distance-like field of one block, negative inside. Its zero set is the block's surface, and its sign is `structureContainsPoint`'s.
- **Sphere:** `|p − c| − R`. **Capsule:** distance to the axis segment minus R. Both exact.
- **Box (plain, tilted or tapered) and wedge:** in the local frame (`structureLocalPoint`), the maximum over the solid's face planes of the signed plane distance:
  - plain box: `max(|x| − hx, |y| − hy, |z| − hz)`;
  - tapered box: the bottom and top planes plus four side planes, each through its bottom edge and its top edge as `structureCorners` gives them;
  - wedge: bottom, the two `±y` sides, the `−x` back, and the slope through `(−hx, ·, −hz)` and `(hx, ·, hz)`.

  This is exact inside and a lower bound of the distance outside.
- **Frustum (yaw ignored):** `max((ρ − r(z))·cos α, zb − z, z − zt)`, with `r(z)` linear from `radius_mm` at the bottom to `top_radius_mm` at the top and `tan α = (radius_mm − top_radius_mm)/(2·half_z_mm)`. This is the perpendicular distance to the cone, so a cylinder (α = 0) gives `ρ − r`.

Every case is 1-Lipschitz: `|f(p) − f(q)| <= |p − q|`.

### Feature field and mesh

- **Collision distance:** `featureCollisionDistanceMm(map, feature, p)` = the minimum of `featureBlockDistanceMm` over the run's blocks: the collision union.
- **Visual field** (internal), for rock, cliff and the non-capsule blocks of a crystal:
  - `v(p) = smin_k(blocks) + relief(p)`.
  - `smin_k` folds the block distances with the polynomial smooth minimum `smin(a, b) = min(a, b) − h²·k/4`, `h = max(k − |a − b|, 0)/k`, with `k = k_feature_blend_mm`. It lies at most `k/4` below the plain minimum, which rounds and fills the inside joints (a lintel on its uprights).
  - `relief(p)` is seeded 3D value noise, three octaves from a base wavelength `k_feature_relief_wavelength_mm` (weights 4/7, 2/7, 1/7), scaled so `|relief| <= k_feature_relief_mm`. The seed is `MapFeature::seed`; octave o uses seed + o.
  - The noise is the probe's (`hash3`/`valueNoise`/`relief` in `generated/probe/unstructured-meshes-2/probe.patch`).
  - The art coder may reshape it (scale, octaves, a stronger horizontal component on cliffs) as long as `|relief| <= k_feature_relief_mm` holds and `k_feature_field_lipschitz` stays a true bound of the field's slope. The test samples it.
- **Slope bound** `k_feature_field_lipschitz`:
  - The smooth minimum of 1-Lipschitz fields is 1-Lipschitz, since its partial derivatives are non-negative and sum to 1.
  - Trilinear value noise with smoothstep weights and lattice values in [−1, 1] changes by at most 3 per lattice unit along an axis, so 3√3 in any direction.
  - So the field's slope is at most `1 + 3√3·k_feature_relief_mm·Σ_o w_o·2^o / k_feature_relief_wavelength_mm` = `1 + 3√3·50·(12/7)/1500` ≈ 1.297 with the start values.
  - The constant is that expression, written as a `constexpr` of the other constants, so tuning them keeps it true. A reshaped noise updates the expression.
- **Mesh:**
  - Cell: `k_feature_cell_mm` = 150, fixed for every feature (probe round 2, below).
  - Grid: the feature's bounding box (the union of its blocks' `structureBounds`) grown by `2·cell + k_feature_relief_mm + k_feature_blend_mm` on every side. So `v > 0` on the whole boundary and the mesh is closed.
  - Meshed by `buildSurfaceNetsBand(v, grid, k_feature_field_lipschitz, MeshTone::k_primary)`.
  - Each surface-nets vertex becomes a `StructureVertex` with its position and normal, `local_position` = its world position (the shader's tone noise reads world position), and every `edge_mm` component `k_no_edge_mm`.
- **Crystal capsule blocks:** a hexagonal prism with pyramid tips, flat-shaded, in the capsule's frame (`structureAxes`; z the axis):
  - the rim at local z = ±`half_z_mm` with its six corners at radius `radius_mm` and angles `60°·i + φ`, `φ = (seed mod 60)°`;
  - the apexes at local z = ±(`half_z_mm` + `radius_mm`);
  - six side quads and twelve tip triangles, each with its flat outward normal.

  Every point lies inside or on the capsule (the hexagon is inscribed in the radius-R circle, each tip cone inside the end hemisphere), so `featureCollisionDistanceMm <= 0` at every crystal vertex, to float rounding.
- **Bound:** every rock, cliff or non-capsule crystal vertex satisfies `|featureCollisionDistanceMm(v)| <= k_feature_mesh_bound_mm` = `k_feature_relief_mm + k_feature_blend_mm/4 + k_feature_cell_mm/2` = 162.5 mm.
  - Relief and blend move the zero set by at most 50 and 37.5 mm.
  - A surface-nets vertex sits close to the zero set; the probe measured a few mm on smooth parts.
  - Probe round 2 measured at most 72.4 mm over the wall, rock, dome and trilithon at every cell from 50 to 150 mm, so the bound holds with a margin of 90 mm.
- **Batch:** one `StructureBatch` per feature, after every structure batch, in `map.features` order:
  - `style` = the run's first block style with `grid_color.a = 0` and `outline_color.a = 0`;
  - `feature = true`;
  - `emissive = glowPeak(GlowLevel::k_bright)` for a crystal, 0 otherwise.

### Structure mesh and renderer

- **`buildStructureMesh`:** a structure whose index lies in a feature run emits no geometry; its batch keeps its place with `index_count 0`. Crease suppression still counts it as a solid (`solids` = `map.structures`), unchanged.
- **`StructureBatch`** gains `bool feature = false;` and `float emissive = 0.0f;`. `mergeStructureBatches` merges only batches equal in style, feature and emissive.
- **`StructureRenderer`'s constructor:** after `buildStructureMesh(map)` it calls `appendFeatureMeshes(map, &mesh)`, before the region walls. Features cast sun shadows through `renderDepth` like every structure draw.
- **`StructureFragUniforms`** gains `float feature[4]` after `shadow`: 14 vec4 + the shadow block, 224 bytes, with `static_assert` updated.
  - `x` = 1 on a feature draw, else 0;
  - `y` = the batch's emissive;
  - `z` = the look (0 rock, 1 cliff, 2 crystal);
  - `w` = 0.

  `makeStructureFragUniforms` gains the trailing parameters `bool feature, float emissive, FeatureLook look`. The look comes from the batch: `StructureBatch` also carries `std::uint8_t look = 0` (merged like emissive). In overview `feature[1]` (emission) is 0, matching overview's "no local lights" look.
- **`structure.frag`:**
  - The `FragParams` block gains `vec4 feature;` at the end, in the C++ order.
  - When `feature.x > 0`:
    - no grid and no crease outline;
    - the unlit albedo becomes `fill.rgb · (1 + k_feature_tone_depth · n(v_world_pos))`, n a zero-mean noise in [−1, 1] at `k_feature_tone_scale_mm`, with a horizontal strata term added for the cliff look;
    - `emissive += hue(fill.rgb) · feature.y` (hue: the colour over its largest channel, as `lightHue`), so a crystal's brightest channel reaches `k_glow_peak_bright` (2 > 1) and blooms.
  - Everything else (palette blend, key light, shadow, local lights, fog) is unchanged.
  - The tone noise, strata and their constants are the art coder's.
  - Regenerate `structure.frag.spv` with `tools/shaders/recompile.sh`; `--check` must pass.

### Crystal light (`featureLights`)

One `LocalLight` per crystal feature, in `map.features` order:
- position: the mean of its blocks' centres;
- radius: `k_crystal_light_radius_mm`;
- colour: `lightHue(first block's fill rgb) · k_crystal_light_intensity`;
- none when `lightHue` is nullopt (a black or invalid fill).

`Renderer3d` builds the list once in its constructor (`m_feature_lights`) and appends it to `m_local_lights` each frame before packing. Overview packs none, as for every light.

### Constants (start values; the art pair tunes them inside the stated bounds)

| Constant | Start | Bound / source |
|---|---|---|
| `k_feature_relief_mm` | 50 | ≤ 50: "a few cm" (developer decision) |
| `k_feature_relief_wavelength_mm` | 1500 | art |
| `k_feature_blend_mm` | 150 | ≤ 200 (≤ 50 mm joint fill) |
| `k_feature_cell_mm` | 150 | probe round 2: the largest tested cell with every case within 75 mm; the art pair may lower it, not raise it |
| `k_feature_field_lipschitz` | ≈ 1.297 | derived from the relief constants (expression above) |
| `k_feature_mesh_bound_mm` | 162.5 | derived: relief + blend/4 + cell/2 |
| `k_crystal_light_radius_mm` | 8000 | art; must reach the cliff face and the ground under the crystal (7.5 m below its top) |
| `k_crystal_light_intensity` | 1.0 | art |
| `k_feature_tone_depth` (shader) | 0.12 | ≤ 0.25, art |
| `k_feature_tone_scale_mm` (shader) | 700 | art |

The bounds are the contract the tester pins (relations, not values). The start values are not pinned.

### Public API sketch

`src/unbound/render/feature_mesh.hpp` (new):

```cpp
// Meshes for unstructured terrain features (GameMap::features): one weathered solid per rock or
// cliff from the union of its collision blocks, a faceted prism per crystal capsule block, and the
// crystal's static light. Pure; StructureRenderer and Renderer3d call it once per map.
namespace unbound::render3d {

/// \brief The most the noise relief moves a feature's surface off its blocks, in mm.
inline constexpr double k_feature_relief_mm = 50.0;
/// \brief The base wavelength of the relief noise, in mm.
inline constexpr double k_feature_relief_wavelength_mm = 1500.0;
/// \brief The smooth-union width between a feature's blocks, in mm: the union lies at most a
///   quarter of it outside the plain union.
inline constexpr double k_feature_blend_mm = 150.0;
/// \brief The surface-nets cell of every feature mesh, in mm.
inline constexpr double k_feature_cell_mm = 150.0;
/// \brief A bound on the slope of a feature's visual field (smooth union plus relief): 1 for the
///   union plus 3 sqrt(3) * k_feature_relief_mm * (sum over the octaves of weight * 2^octave) /
///   k_feature_relief_wavelength_mm for the value noise. buildSurfaceNetsBand's `lipschitz`.
inline constexpr double k_feature_field_lipschitz = /* that expression, constexpr */;
/// \brief How far a rock or cliff mesh vertex may lie from its collision surface:
///   k_feature_relief_mm + k_feature_blend_mm / 4 + k_feature_cell_mm / 2.
inline constexpr double k_feature_mesh_bound_mm =
    k_feature_relief_mm + (k_feature_blend_mm / 4.0) + (k_feature_cell_mm / 2.0);

/// \brief A signed distance-like field of one feature block: negative inside, positive outside,
///   zero on its surface.
/// \pre `block.kind` is k_box, k_wedge, k_frustum, k_sphere or k_capsule, with the shape fields
///   the bake guarantees (box: boxShapeValid and half extents > 0; wedge: half extents > 0;
///   frustum: radius_mm > 0, top_radius_mm >= 0, half_z_mm > 0; sphere and capsule: radius_mm >
///   0, capsule half_z_mm >= 0).
/// \detail Its sign is structureContainsPoint's (negative where it holds, positive where it does
///   not) away from the surface (|value| > 1e-6 mm). Sphere and capsule: the exact Euclidean
///   signed distance. Box (plain, tilted, tapered) and wedge: in the local frame, the largest
///   signed distance to the solid's face planes (exact inside, at most the true distance
///   outside). Frustum: max((rho - r(z)) cos(alpha), bottom z - z, z - top z), r(z) linear between
///   the radii, tan(alpha) = (radius_mm - top_radius_mm) / (2 half_z_mm). 1-Lipschitz in every
///   case: |f(p) - f(q)| <= |p - q|. Pure.
[[nodiscard]] double featureBlockDistanceMm(StructurePrimitive const& block, Vec3d const& p_mm);

/// \brief The minimum of featureBlockDistanceMm over the structures of `feature`'s run: the
///   collision union's field.
/// \pre `feature`'s run lies in `map.structures` (mapFeaturesError(map) empty), every block as
///   featureBlockDistanceMm requires.
[[nodiscard]] double featureCollisionDistanceMm(GameMap const& map, MapFeature const& feature,
                                                Vec3d const& p_mm);

/// \brief Appends one batch per `map.features` entry, in order, to `mesh`: its vertices, its
///   indices (offset to the appended vertices) and its StructureBatch.
/// \pre As featureCollisionDistanceMm for every feature.
/// \detail Rock and cliff, and every non-capsule block of a crystal: the surface-nets mesh
///   (buildSurfaceNetsBand, cell k_feature_cell_mm, lipschitz k_feature_field_lipschitz) of the
///   smooth union of the blocks plus seeded relief (seed MapFeature::seed), closed, each vertex
///   with |featureCollisionDistanceMm(v)| <= k_feature_mesh_bound_mm. A crystal's capsule block: a
///   hexagonal prism of six flat side quads between rims at local z = -+half_z_mm (corners at
///   radius_mm) and six flat tip triangles to apexes at local z = -+(half_z_mm + radius_mm),
///   in the capsule's frame (structureAxes), each face with its outward flat normal; every vertex
///   has featureCollisionDistanceMm <= 1e-3. Every appended vertex's edge_mm is k_no_edge_mm in
///   all four components and its local_position its world position. The batch: style = the
///   first block's style with grid_color.a and outline_color.a 0, feature = true, look =
///   the feature's look, emissive = glowPeak(GlowLevel::k_bright) for a crystal and 0 otherwise.
///   Deterministic: the same map gives the same vertices and indices. Batches already in `mesh`
///   are unchanged. A map without features appends nothing.
void appendFeatureMeshes(GameMap const& map, StructureMesh* mesh);

/// \brief The radius of a crystal's light, in mm.
inline constexpr double k_crystal_light_radius_mm = 8000.0;
/// \brief A crystal light's colour as a multiple of its fill's hue.
inline constexpr float k_crystal_light_intensity = 1.0f;

/// \brief The static lights of `map`'s crystals: one per k_crystal feature in map.features order
///   whose first block's fill has a hue (render::lightHue of its rgb), at the mean of its blocks'
///   centres, radius k_crystal_light_radius_mm, colour lightHue(fill rgb) *
///   k_crystal_light_intensity. Rocks and cliffs give none. Pure.
[[nodiscard]] std::vector<render::LocalLight> featureLights(GameMap const& map);

}  // namespace unbound::render3d
```

`src/unbound/render/structure_mesh.hpp`:
- `StructureBatch` gains:

```cpp
    bool feature = false;       ///< a feature mesh (appendFeatureMeshes), not a map structure
    std::uint8_t look = 0;      ///< FeatureLook of a feature batch, 0 otherwise
    float emissive = 0.0f;      ///< emission peak of a feature batch (crystal), 0 otherwise
```

- `buildStructureMesh`'s `\detail` gains: "A structure inside a run of `map.features` emits no geometry: its batch has `index_count` 0 and keeps its place in the batch list; it still counts as a solid for crease suppression."

`src/unbound/render/structure_renderer.hpp`:
- `StructureFragUniforms` gains `float feature[4];` after `shadow`, `static_assert(sizeof(StructureFragUniforms) == 224)`, and the doc sentence "then `feature`: x 1 on a feature draw, else 0; y the draw's emission peak (0 in overview); z its look; w 0".
- `makeStructureFragUniforms` gains `bool feature, float emissive, std::uint8_t look` (last), documented as that mapping.
- `mergeStructureBatches`' `\detail`: "consecutive batches with equal style, feature, look and emissive merge."
- The class comment: "the structure mesh, then the feature meshes (render/feature_mesh.hpp), then the styled region walls".

### Blast radius

| Changed header | Target | rdeps (of 1605) |
|---|---|---|
| `render/structure_mesh.hpp` | `:structure_mesh` | 28 |
| `render/structure_renderer.hpp` | `:structure_renderer` | 15 |
| `render/feature_mesh.hpp` | `:feature_mesh` (new) | new |

Every other file is a `.cpp`, the shader and its `.spv`, BUILD, or the new scene script.

Files:
- `feature_mesh.{hpp,cpp}` (new);
- `structure_mesh.{hpp,cpp}`;
- `structure_renderer.{hpp,cpp}`;
- `renderer3d_impl.cpp`;
- `shaders/structure.frag` and `.spv`;
- `src/unbound/render/BUILD.bazel`;
- `tools/scene_viewer/scenes/map_h_rock_garden.sh`.

That is 12 files, 2 modules (render and a tools script). Expected size: about 100 coder turns plus the art loop.

### Derived data

- **Structure meshes of maps without features:** unchanged. `buildStructureMesh` only skips run structures, and the new batch fields default to the old behaviour.
- **`structure.frag.spv`:** regenerated.
- **`StructureFragUniforms`:** grows from 208 to 224 bytes; `structure_renderer_test`'s size pin moves with it.
- **No change:** kernel hash, snapshot version, map files, replays.
- **For the orchestrator:** `docs/status/presentation.md` gains a line for feature meshes and the crystal light.

### Probe

`generated/probe/unstructured-meshes-1/` and `generated/probe/unstructured-meshes-2/`, BASE `7cd48090d4eeeeef0c68f007c920a271c1f3619d`. Both use the dense `buildSurfaceNets`, `-c opt`, the relief noise above and the `rock_garden` shapes. Sanity in both rounds: a radius-1000 sphere at a 50 mm cell stays within 0.90 mm (bound 86.6), and `smin(0, 0)` at k 150 is −37.5 = −k/4.

- **Round 1** (a cell scaled to the feature's length, plain union):
  - A per-length cell fails on both counts:
    - at 128 cells along the longest extent the cliff's cell is 469 mm and it strays 217 mm;
    - at 256 cells the half-buried dome alone costs 1.2 s at 9 M corners.
  - Dense meshing costs volume, not area. Rejected; this led to part 5 (narrow band) and to a fixed cell.
- **Round 2** (fixed cell, smooth union k 150, relief 50). Largest |collision distance| over the vertices:

  | Cell (mm) | Wall (10 m segment) | Rock | Dome | Trilithon |
  |---|---|---|---|---|
  | 50 | 67.4 | 41.1 | 39.3 | 49.2 |
  | 75 | 67.2 | 40.3 | 38.9 | 50.8 |
  | 100 | 66.9 | 39.7 | 39.2 | 72.4 |
  | 150 | 72.3 | 37.2 | 37.4 | 67.3 |

  - The error is the relief and the blend, not the cell. Every cell passes the 75 mm rule; 150 is the largest.
  - At 150 mm:
    - the wall has about 53 visible vertices per m² (63.6 as printed, over-reported by the probe's end-area slip of 237 vs 284 m²);
    - dense times are wall 41 ms, rock 5 ms, dome 34 ms, trilithon 3 ms;
    - 16–43% of the grid corners lie within two cells of the surface.
- **Estimates for `rock_garden` at 150 mm** (derived, not measured):
  - about 100 k vertices for the cliff (about 1900 m²);
  - under 0.3 s for every feature mesh with the band mesher, against about 1 s dense (the cliff's box is about 4.7 M corners at the probe's rate).
- **Not probed:**
  - the look at 150 mm (the art critic judges it);
  - relief detail: its finest octave (375 mm wavelength) is only 2.5 cells, so the art pair may lengthen the wavelength or lower the cell.

## Acceptance criteria

1. `featureBlockDistanceMm` agrees in sign with `structureContainsPoint` and is 1-Lipschitz, for every allowed kind, tilted and tapered cases included. It is exact for sphere and capsule.
2. For every feature of `rock_garden`, `appendFeatureMeshes` gives a closed mesh: every edge is shared by two triangles, except where surface nets' ISSUE 26-11-02-16 applies, which is counted and reported, not hidden. Every vertex is within `k_feature_mesh_bound_mm` of the collision surface (`featureCollisionDistanceMm`). The crystal's vertices are inside or on its capsule.
3. In `rock_garden` no map structure batch that is a feature block draws (`index_count` 0). Each feature has one batch, with `feature` true, its look, and emission only on the crystal.
4. `structure.frag`'s `FragParams` matches `StructureFragUniforms`, and `tools/shaders/recompile.sh --check` passes.
5. `featureLights(rock_garden)` returns one light, in the crystal's colour hue, at the crystal's centre. `Renderer3d` adds it every frame (see `renderer3d_impl.cpp` in the diff).
6. Maps without features draw as before: `buildStructureMesh` of `tilt_park` and `pipe_park` is equal to the parent commit's, and the existing structure mesh and renderer tests pass except the uniform size pin, which is updated.
7. Load cost: `appendFeatureMeshes` builds the meshes through `buildSurfaceNetsBand`, never the dense mesher (read in the diff). The tester's smoke prints the `rock_garden` build time without asserting it; the estimate is under 0.3 s in opt.
8. The art critic accepts the `map_h_rock_garden.sh` shots (see "Art review").

## Test contract

Tests use `feature_mesh.hpp`, `structure_mesh.hpp`, `structure_renderer.hpp`, `map_data.hpp`, `structure_contains.hpp` and `structure_frame.hpp`. Maps are built in C++ from blocks, or loaded from `//maps:rock_garden_fpsmap`.

**`featureBlockDistanceMm`:**
- Per kind, including a tilted box (pitch and roll), a tapered box, a wedge, a frustum with a cone and one with equal radii, a sphere, an upright capsule and a tilted capsule:
  - on sampled points in a box twice the block's bounds, the sign agrees with `structureContainsPoint` wherever |value| > 1e-6;
  - for random pairs, `|f(p) − f(q)| <= |p − q| + 1e-9`.
- Sphere and capsule: at points at known distance d outside (along a radial/normal ray), the value is d to 1e-9 relative.
- Out-of-precondition kinds (arc, bend) are not called and not tested.

**`featureCollisionDistanceMm`:** it equals the minimum over the blocks, and a point inside one block of a two-block feature is negative.

**Constants as relations:**
- `k_feature_mesh_bound_mm` equals relief + blend/4 + cell/2.
- `k_feature_field_lipschitz` bounds the visual field's slope: the field is internal, so check it through its parts. Over random point pairs in a rock's grid box, `|featureCollisionDistanceMm(p) − featureCollisionDistanceMm(q)| <= |p − q|`. The mesh test below covers the whole: a mesh missing parts of its surface would fail closedness.

**`appendFeatureMeshes`:**
- **Rock/cliff mesh:** for a capsule rock, a tilted capsule rock, a three-box trilithon and a four-point cliff (the `rock_garden` shapes, built in C++):
  - non-empty;
  - every vertex within `k_feature_mesh_bound_mm`;
  - closed: every edge in exactly two triangles, with surface nets' ambiguous-face exceptions counted and printed (ISSUE 26-11-02-16);
  - unit normals;
  - every vertex's `edge_mm` equal to `k_no_edge_mm`;
- **Crystal:** a capsule crystal gives 6 side quads and 12 tip triangles, so `index_count == 6·6 + 12·3`. Every vertex has `featureCollisionDistanceMm <= 1e-3`, and every face normal points away from the axis (for the sides) or along ±axis (the tips' z component sign).
- **Batches:** one appended batch per feature, in order, after the existing batches. `feature` true, `look` the feature's look, `emissive == glowPeak(k_bright)` on a crystal and 0 on others. Style alpha of grid and outline is 0, and the fill is the first block's.
- **Determinism:** two calls give identical vertices and indices.
- **Seed:** changing a rock's seed changes its vertices; the bound still holds.
- **No features:** nothing is appended.

**`buildStructureMesh`:** on a map with one structure and one feature, the feature's block batches have `index_count` 0, and the structure's batch is unchanged from a map without the feature.

**`mergeStructureBatches`:** two contiguous batches with equal style but different `feature`, `look` or `emissive` stay apart; equal ones merge.

**`makeStructureFragUniforms`:**
- `feature[0..3]` mapping per input: overview zeroes the emission.
- The struct is 224 bytes, with `feature` at byte offset 208.

**`featureLights`:**
- One light per crystal with a hue, none for rocks and cliffs, none for a crystal with black fill.
- Position = the mean of block centres; colour hue = the fill's hue (channel ratios kept); radius `k_crystal_light_radius_mm`.

**Smoke:**
- Load `rock_garden.fpsmap`, run `buildStructureMesh` and `appendFeatureMeshes`.
- 12 feature batches; bounds as above for every rock and cliff vertex; one feature light.
- Print the total build time (opt or not); assert nothing about it.

**Must not be tested:**
- the constants' start values;
- vertex positions;
- shader output pixels;
- the noise function's values.

## Art review

Scene script `tools/scene_viewer/scenes/map_h_rock_garden.sh` (pattern: `bend_a_facets.sh`; `--map rock_garden --camera free --camera-frame world --size 1280x720 --at 500`, the suit spawned out of frame at `--spawn-xy 0,-35000,300`). Run after `bazel build //tools/scene_viewer //maps:rock_garden_fpsmap && cp -f bazel-bin/maps/rock_garden.fpsmap maps/`. World cameras:

| Shot | camera_at (mm) | look_at (mm) | Judges |
|---|---|---|---|
| `rocks_wide` | -38000,-2000,6000 | -40000,10000,1500 | the three western rocks read as stone, not capsules; relief visible but subtle |
| `rock_lying_close` | -35000,9000,2200 | -35000,15000,800 | the lying rock's ends and ground contact |
| `dome` | -24000,-26000,4000 | -30000,-20000,500 | the half-buried dome blends into the ground line |
| `henge` | 0,-16000,4000 | 0,0,2000 | trilithons as weathered stone, lintel joints softened, no grid lines |
| `henge_close` | 2500,-9500,1800 | 0,-7000,2500 | one trilithon close: no seams between blocks, no outline |
| `cliff_wide` | 10000,0,8000 | 37000,5000,6000 | the cliff as one rock wall, rounded corners, strata, the crystal visible |
| `crystal_close` | 30500,4500,7000 | 33800,4700,6800 | faceted cyan crystal, bloom halo, cyan light on the cliff face and the ground below |
| `cliff_top` | 33000,-20000,16000 | 37000,0,12000 | the walkable top reads as rock, not a flat slab |

- **Correct:**
  - stone, not primitives;
  - relief of a few centimetres;
  - soft, not sharp, block joints;
  - no grid lines or crease outlines on features;
  - the crystal faceted, glowing and lighting its surroundings;
  - nothing floating off or sunk into where a suit would stand.
- **Wrong:**
  - visible surface-nets stair steps;
  - holes or cracks (ISSUE 26-11-02-16);
  - a grid on rocks;
  - a crystal without bloom or light;
  - colours far from the authored fills.

The coder adds the script with the shots exactly as tabled. The art critic judges them; the art coder may add shots but not drop these.

## Playtest steps

The orchestrator files this as P-MAP-90 (P-MAP-87 to P-MAP-89 come from part 4).
- First: `bazel build //... && cp -f bazel-bin/maps/*.fpsmap maps/`, then `./play --host`, `/dev_test_map rock_garden`, `bots 0`, at 1280x720 and at 1920x1080, `glow_percent` default.
- Walk round every feature and stand on the dome, the cliff top and a lintel.
- The boots touch the rock, neither floating nor sunk by more than a few cm.
- The crystal glows and tints the cliff and the ground cyan within a few metres, and the tint fades with distance.
- In the 2D view, features still draw their primitive outlines (unchanged).
- Map-select overview: features draw without the crystal's light.
- **Wrong:**
  - visible gaps between a boot and the rock;
  - the crystal's light reaching across the whole map;
  - a frame-rate drop on entering `rock_garden` compared with `tilt_park`.

## Sequencing

Each step builds and leaves the tree green.

1. **Headers and BUILD:**
   - `structure_mesh.hpp` (`StructureBatch` fields);
   - `structure_renderer.hpp` (uniform field, `makeStructureFragUniforms` parameters with defaults at the call site, merge rule);
   - `render/BUILD.bazel` (`:feature_mesh` target with an empty implementation stub that appends nothing and returns no lights, deps on `:structure_renderer` and `:backend_3d`);
   - `feature_mesh.hpp` with the full API.

   `structure.frag` gains the `feature` vec4 at the end of `FragParams` (unused yet); `.spv` regenerated.
2. **Distance:** `feature_mesh.cpp` block distance, collision distance, cell and bound.
3. **Feature meshes:** rock and cliff (surface nets, relief, smooth union), then crystal prisms, then `featureLights`.
4. **Structure mesh:** `buildStructureMesh` skips run structures; `mergeStructureBatches` with the new fields; `StructureRenderer` appends feature meshes and pushes the feature uniforms.
5. **Shader:** the feature branch (no grid or outline, tone, emission); `.spv`.
6. **Lights:** `Renderer3d` appends `featureLights` each frame.
7. **Scene script:** `map_h_rock_garden.sh`. Then the art loop on constants, tone and relief, inside the bounds.

Disjoint from every other ready plan in `docs/plans/` except those touching `structure.frag` or `structure_renderer` (none today).

## Out of scope / follow-ups

- **Part 7, editor (JS):** show, select and edit features in `./run_map_editor`.
- **Mesh build on a worker thread or cached per map:** needed only if maps with many large cliffs make the load slow. The smoke prints the time.
- **ISSUE 26-11-02-16** (ambiguous faces can open a surface-nets mesh) applies to feature meshes too. Counted by the tests, not fixed here.
- **Trees.**

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
