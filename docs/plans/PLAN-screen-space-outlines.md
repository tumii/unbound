# PLAN-screen-space-outlines: structure outlines from a screen-space edge test

Status: ready
Pair: art-ultra
Backlog source: docs/backlog/improve-outlines.md
Concept sources: none (no `guidance/` row covers structure outlines; checked `grep -rli outline guidance/`: no hits). TARGET.md says nothing on outlines.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Structure outlines become consistent: every real edge (outer and inner corner, silhouette) gets one line, and a join between two pieces that continue the same surface gets none. Today's per-face crease edges cannot do that: they miss silhouettes of round shapes (pillars) and keep seam lines wherever the coplanar-suppression rule has a gap (partial edges, arcs, caps). The backlog draft asks for:

> - outer and inner real edges shall get a line
> - merging of any two blocks that is not an inner or outer corner shall not get a line
> - check if we can get a "view" outline, so that round structures, like pillars, have an outline from every view direction

Its bad examples (`screenshots/screenshot_20261127_{154358,094306,093422,093221,092440,092433}.png`): a seam across katabatic_ta's bevelled base plate, an arx_novena_ta pillar with no outline, seams between aqueduct pipe pieces and where arches cross and meet piers, and seam fragments where dangerous_crossing_ta's tower blocks and tapered blocks stack.

## Scope

- In:
  - A structure-only G-buffer prepass (surface position relative to the camera, smooth normal) drawn before the scene pass, on frames where any outline can show.
  - `structure.frag` takes its outline mask from a 4-neighbour edge test on that G-buffer instead of per-vertex edge distances. A line is drawn on the nearer side of an empty neighbour (silhouette), a step off the plane, or a normal turn above 15°.
  - A smooth (analytic) normal per structure vertex, so tessellation seams of round shapes never draw.
  - A pure C++ mirror of the edge rule (`render/structure_outline.hpp`) that the shader follows and the tester tests.
  - A scene script with stills of the draft's bad examples at 720p and 1080p.
  - Closing ISSUE 26-11-25-08 and 26-11-03-26, and items (c) and (e) of ISSUE 26-09-13-02.
- Out (non-goals and follow-ups):
  - Lines where a structure meets terrain (developer decision: none, as today). Terrain stays out of the G-buffer.
  - Removing the now-unused CPU crease machinery (`StructureVertex::edge_mm`, `creaseContinues`, `StructurePlanarFace`, `k_outline_*` in `structure_mesh.hpp`, the edge slots in `styled_region_wall_mesh`, `k_no_edge_mm` in `feature_mesh`) and its tests: follow-up plan, see the end.
  - Outlines on entities, features (rocks, cliffs, crystals keep "no outline"), terrain or the 2D renderer.
  - Anti-aliasing the lines, outline width settings, smooth normals for styled region walls, the overview thin-rail coverage (ISSUE 26-09-13-02 (a)) and the grid items (b), (d).

## Current state

- `src/unbound/render/structure_mesh.hpp`: `StructureVertex {position, normal, local_position, edge_mm}`, `static_assert(sizeof == 52)`. `normal` is the flat facet normal everywhere: arcs, frustums, spheres, capsules and bends are faceted (`facetNormal`, `structure_mesh.cpp:596`). The facet counts come from `structureArcSegments` (≤ `k_structure_turn_rad` 7.5° per segment), `k_bend_step_rad` (15°), `k_arc_edge_segments` (6 quads per rounded-lip semicircle, 30° each) and `k_structure_fixed_sphere_rings` (12). `edge_mm` holds the distance to each face edge, `k_no_edge_mm` on tessellation seams. After building, `creaseContinues` removes an edge where another structure's coplanar visible face continues it (header lines 140-166, 227-246).
- Vertices are created by `makeVertex` (`structure_mesh.cpp:91`) through `addQuad`/`addTri` (one normal for all corners; 24 call sites), by `feature_mesh.cpp:293,313` (aggregate `StructureVertex{position, normal, position, {k_no_edge_mm x4}}`) and by `styled_region_wall_mesh.cpp:69,86`.
- `src/unbound/render/shaders/structure.vert` passes `in_edge_mm` (location 3) through. `structure.frag:296` `outlineComponentMask` draws a band per edge component, and `:405-409` mixes `u.outline_color` in by `outline_mask * outline_color.a`, never on a feature (`is_feature`). The fragment samplers are set 2: binding 0 `sampler2DShadow shadow_map`. Fragment uniforms are set 3, slot 0 `FragParams` (224 bytes, mirrored by `StructureFragUniforms`, pinned by `structure_renderer_test.cc:20`).
- `src/unbound/render/structure_renderer.{hpp,cpp}`: three pipelines (`m_pipeline` cull NONE for structures and features, `m_pipeline_walls` cull BACK for styled region walls, `m_pipeline_shadow` depth-only), one vertex and one index buffer, `m_draws`/`m_wall_draws` from `mergeStructureBatches`. `render()` binds the shadow sampler at slot 0 after each pipeline bind and pushes `makeStructureFragUniforms` per draw. `createShader(..., num_fragment_uniform_buffers = 3, num_fragment_samplers = 1)` (`structure_renderer.cpp:42`). Vertex attributes 0-3 = position, normal, local_position, edge_mm (`:220-237`).
- `makeStructureFragUniforms` replaces an alpha-0 outline colour with a darkened fill in `overview` (map select), so overview always shows outlines. Stock maps author outline alpha 0, so in play only maps with an authored outline colour show lines (every classic port and its default: `STRUCTURE_OUTLINE_RGBA` in `maps/tools/classic_placement.py`, `docs/status/maps.md`).
- Frame flow (`src/unbound/render/renderer3d_impl.cpp:2128-2160`, `gpu_context.cpp:229-255`): `GpuContext::renderFrame` calls the upload callback (`m_entity->prepare`, spawn zones) on the command buffer before the single scene pass begins. The scene pass then draws skybox, stars, terrain, structures, spawn zones, entities and the bounds grid, all into `k_scene_color_format` (`R16G16B16A16_FLOAT`) plus `k_depth_format` (`D32_FLOAT`, reverse Z: `k_depth_compare_op` GREATER, `k_depth_clear` 0, `gpu_context.hpp:27-36`). Scene depth is stored DONT_CARE and is not sampleable. No MSAA anywhere (`SDL_GPU_SAMPLECOUNT_1`).
- `src/unbound/render/detail_level.hpp` `DetailScale {px_per_radian, ortho_px_per_mm}`: `renderer3d_impl.cpp:1612-1617` fills it per frame (`m_height / cam.vertical_fov`, or `m_height / (2 * ortho_half_height_mm)` for the orthographic map-select camera).
- SDL3 (`external/+http_archive+sdl3_src/include/SDL3/SDL_gpu.h:685-720`): `R32G32B32A32_FLOAT` and `R16G16B16A16_FLOAT` are universally supported for both SAMPLER and COLOR_TARGET usage, so no fallback path is needed.
- Shaders: GLSL is compiled by hand with `tools/shaders/recompile.sh` into checked-in `.spv` files, which `glsl_shader(...)` in `src/unbound/render/BUILD.bazel` embeds; `recompile.sh --check` reports stale ones.
- Docs: `docs/status/presentation.md` "Structure outlines" (line 35) describes the coplanar suppression rule. Issues: `low-26-11-25-08-partial-crease-on-cap.md` and `low-26-11-03-26-rim-highlight-dashes.md` are about the per-edge rule. `low-26-09-13-02-structure-outline-and-grid.md` items (c) (outline union gaps) and (e) (dashes where a crease meets a floor, region rims) are too. The class `StructureRenderer` carries `/// \todo ISSUE 26-09-13-02`, which stays because items (a), (b), (d) remain.

## Design

All changes are in `src/unbound/render/` (one module). No new cross-module edge. The new leaf `:structure_outline` depends only on `:detail_level`.

### The edge rule

For a covered pixel p (a structure fragment), the outline draws at p when any of its four neighbours q at `(±r, 0)` and `(0, ±r)` pixels (r = `outlineRadiusPx(height)`) gives a line:

1. q not covered (sky, terrain, or anything that is not a structure): line (silhouette on the structure side).
2. Otherwise, if p and q do not *join* and p is the nearer one (`|p.offset| <= |q.offset|`): line. They join when both hold:
   - the normals agree: `dot(p.normal, q.normal) >= cos(k_outline_crease_deg)` with `k_outline_crease_deg = 15` (developer decision). That hides near-coplanar joins of fitted classic pieces and taper changes under 15°; a 20° ramp onto a deck gets a line.
   - the step is small: `max(|dot(p.normal, q.offset - p.offset)|, |dot(q.normal, p.offset - q.offset)|) <= max(k_outline_min_step_mm, k_outline_step_px * r * footprint_mm)`. Here `footprint_mm` is the size of one pixel at p (`outlineFootprintMm`), `k_outline_step_px = 1.0` (a step shows once it spans one neighbour distance on screen), and `k_outline_min_step_mm = 2.0`, which absorbs float and authoring noise between coplanar pieces (today's coplanar tolerance is 1 mm, `k_outline_coplanar_plane_tol_mm`).
3. A neighbour outside the target counts as p itself (no line).

The line is r pixels wide and lies on the nearer surface. Coplanar seams join (same normal, zero step), so they draw nothing. Inner and outer corners turn by more than 15°, so they draw. A pillar's silhouette against sky, terrain or a farther structure is case 1 or a step, from every view.

Numbers: `outlineRadiusPx(h) = max(1, floor(h / 720 + 0.5))`, so 720p → 1, 1080p → 2, 1440p → 2, 2160p → 3 (engineering choice: about the width of today's band, `k_outline_min_px` 1.25 per side). Perspective footprint: `max(distance_mm, 1) / px_per_radian`; at 720p with a 1 rad vertical FOV that is 27.8 mm at 20 m, so a 50 mm ledge at 20 m draws and a 2 mm offset never does. Orthographic: `1 / ortho_px_per_mm`.

Curved shapes would hit rule 2 on every facet seam with flat normals (bend steps up to 15°, lip quads 30°). The G-buffer therefore carries `StructureVertex::smooth_normal`, the ideal surface's normal at the vertex, which is continuous across tessellation seams. Within a facet, the deviation from the tangent plane stays under one footprint until the view is within about 4° of grazing (half facet angle 3.75° → `sin(3.75°) / cos(i) > 1` only for `i > 86°`), that is, at the silhouette, where a line is drawn anyway. Styled region walls and features keep flat normals as smooth normals (region loops get a vertex per terrain cell, so their turns stay well under 15° on shipped maps).

### Smooth normals (`structure_mesh`)

- `StructureVertex` gains `std::array<float, 3> smooth_normal{}` as its last member, after `edge_mm`. The `static_assert` becomes `sizeof(StructureVertex) == 64`. It goes last so that the existing aggregate inits in `feature_mesh.cpp` keep compiling; every builder still sets it explicitly.
- `buildStructureMesh` fills it as follows. Planar faces (box, wedge, tapered box, all caps, end rings, flat-cut ends, frustum caps): equal to `normal`. Arc shells: the radial direction from the arc axis, in local coordinates, on `normal`'s side. Rounded lip: the direction from the lip profile's centre. Frustum side: `normalize(cos θ · H, sin θ · H, r_bottom − r_top)` at the vertex's angle θ, with H the full height (before yaw; frustums ignore yaw). A frustum apex vertex takes its facet's normal. Sphere: from the centre. Capsule: from the closest point of its axis segment. Bend: from the tube's centre circle at that revolution step. Local smooth normals go through `LocalToWorld::normal` like the facet normals do (it handles yaw, the sloped-arc shear and tilt). `addQuad`/`addTri` gain overloads that take one smooth normal per corner. The winding swap moves each corner's smooth normal with its vertex.
- `feature_mesh.cpp` and `styled_region_wall_mesh.cpp` set `smooth_normal = normal`.

### Outline surfaces (`structure_renderer` + shaders)

- New fragment shader `shaders/structure_outline_surface.frag` (+ `.spv`, `glsl_shader` target `structure_outline_surface_frag`). Inputs are locations 0 (`v_world_pos`), 1 (`v_normal`) and 4 (`v_smooth_normal`). Uniform set 3 slot 0 is `vec4 camera_pos_mm`. Output 0 = `vec4(v_world_pos - camera_pos_mm.xyz, 1.0)` and output 1 = `vec4(s * normalize(v_smooth_normal), 0.0)`, where `s = dot(v_normal, camera_pos_mm.xyz - v_world_pos) < 0 ? -1 : 1`, so normals face the camera (structures draw double-sided).
- `structure.vert` gains `layout(location = 4) in vec3 in_smooth_normal` and `out v_smooth_normal` (location 4), plus `invariant gl_Position;`, so the prepass and the scene pass rasterise identical depths. In sequencing step 4 it drops `in_edge_mm`/`v_edge_mm`.
- `StructureRenderer` owns:
  - outline textures: `m_outline_position` `R32G32B32A32_FLOAT` and `m_outline_normal` `R16G16B16A16_FLOAT`, both with usage COLOR_TARGET | SAMPLER, and `m_outline_depth` `k_depth_format`. They are created at 1×1 in the constructor and recreated when the size changes.
  - `m_outline_sampler`: nearest, clamp to edge.
  - two pipelines built like `m_pipeline`/`m_pipeline_walls` (same vertex layout, cull NONE and BACK), with `structure_outline_surface.frag`, two colour targets in the formats above, the depth test `k_depth_compare_op` with depth write, and no blending.
  - the frame state: whether this frame's surfaces are ready, and the `StructureOutlineParams` value.

  The vertex layout gets a fifth attribute, location 4 `FLOAT3` at `offsetof(StructureVertex, smooth_normal)`, on every pipeline that uses `structure.vert`.
- `renderOutlineSurfaces` (API below) records its own render pass from the upload callback. `render()` binds three fragment samplers after each pipeline bind (0 shadow, 1 outline position, 2 outline normal; `createShader` for `structure.frag` with 3 samplers) and passes `StructureOutlineParams` into `makeStructureFragUniforms`: the frame's value when ready, else `{}`. It clears the ready flag at its end.
- `structure.frag`: `layout(set = 2, binding = 1) uniform sampler2D outline_position; binding = 2 outline_normal;` and `FragParams` gains `vec4 outline_params` after `feature`. `outline_mask` becomes the result of a function that mirrors `outlineEdgeAt` exactly, using `texelFetch` at `ivec2(gl_FragCoord.xy)` and the four neighbours (clamped as rule 3). It returns 0 when `outline_params.x < 0.5` or when p is not covered. It also returns 0 when p's stored offset differs from this fragment's `v_world_pos - camera_pos_mm.xyz` by more than the join step tolerance (the fragment is not the front surface). The `is_feature` exclusion and the `mix` with `outline_color` stay. The header comment names `render/structure_outline.hpp` `outlineEdgeAt` as the written definition, and the constants carry "keep in sync" (the pattern of `paint_outline.hpp` and `line_fade.hpp`).
- `renderer3d_impl.cpp`: hoist the `DetailScale` built at `:1612` into a local variable used both for `m_entity->setDetailScale` and for the new call. In the upload callback (`:2152`), before `m_entity->prepare(cmd)`, call `m_structure->renderOutlineSurfaces(cmd, mvp_f, cam_x, cam_y, cam_z, map_select, static_cast<std::uint32_t>(m_width), static_cast<std::uint32_t>(m_height), detail_scale)`.

Cost: the prepass runs only when `structureOutlinesWanted` holds, that is, on map select and on maps with an authored outline colour (every classic map), never on a stock map in play. When it runs it costs one more structure draw and 28 bytes per pixel (16 + 8 + 4; about 58 MB at 1080p).

No config keys, no bindings, no wire or map format change.

### Public API sketch

`src/unbound/render/structure_outline.hpp` (new, `:structure_outline`, `srcs structure_outline.cpp`, deps `:detail_level`):

```cpp
/// \brief Smallest angle (degrees) between two surfaces' normals that draws an outline between them.
inline constexpr double k_outline_crease_deg = 15.0;
/// \brief A step off the plane draws once it exceeds this many neighbour distances on screen.
inline constexpr float k_outline_step_px = 1.0f;
/// \brief Steps up to this size (mm) never draw, at any distance.
inline constexpr float k_outline_min_step_mm = 2.0f;
/// \brief The target height (px) at which outlines are one pixel wide.
inline constexpr std::uint32_t k_outline_reference_height_px = 720;

/// \brief One G-buffer texel of the outline surfaces.
/// \detail `offset_mm` is the surface point minus the camera position (world mm); `normal` is the
///   unit smooth normal turned to face the camera. `covered` false means no structure at that texel.
struct OutlineSample {
    bool covered = false;
    std::array<float, 3> offset_mm{};
    std::array<float, 3> normal{};
};

/// \brief The neighbour distance and line width (px) for a render target `height_px` tall.
/// \detail `max(1, floor(height_px / k_outline_reference_height_px + 0.5))`: 1 below 1080, 2 at
///   1080 to 1799, 3 at 1800 to 2519. Pure.
[[nodiscard]] int outlineRadiusPx(std::uint32_t height_px);

/// \brief The size (mm) of one pixel at `distance_mm` from the camera.
/// \detail `scale.ortho_px_per_mm > 0`: `1 / ortho_px_per_mm`, whatever the distance. Else
///   `scale.px_per_radian > 0`: `max(distance_mm, 1) / px_per_radian`. Else (unset scale): 0. Pure.
[[nodiscard]] float outlineFootprintMm(DetailScale const& scale, float distance_mm);

/// \brief Whether two covered samples continue one surface (no outline between them).
/// \pre `p.covered` and `q.covered`; normals unit length; `radius_px >= 1`, `footprint_mm >= 0`.
/// \detail True iff `dot(p.normal, q.normal) >= cos(k_outline_crease_deg)` AND
///   `max(|dot(p.normal, q.offset_mm - p.offset_mm)|, |dot(q.normal, p.offset_mm - q.offset_mm)|)
///   <= max(k_outline_min_step_mm, k_outline_step_px * radius_px * footprint_mm)`. Symmetric in p
///   and q. Pure.
[[nodiscard]] bool outlineSurfacesJoin(OutlineSample const& p, OutlineSample const& q,
                                       float footprint_mm, int radius_px);

/// \brief Whether the outline draws at sample `p`, given its four neighbours `radius_px` pixels
///   away (+x, -x, +y, -y in any order).
/// \pre Normals of covered samples unit length; `radius_px >= 1`, `footprint_mm >= 0`.
/// \detail False when `p` is not covered. Otherwise true iff some neighbour q is not covered, or
///   `!outlineSurfacesJoin(p, q, footprint_mm, radius_px)` and `|p.offset_mm| <= |q.offset_mm|` (the
///   line goes on the nearer surface; on a tie both sides draw). A caller passes `p` itself for a
///   neighbour outside the target. structure.frag implements exactly this rule. Pure.
[[nodiscard]] bool outlineEdgeAt(OutlineSample const& p, std::span<OutlineSample const, 4> neighbours,
                                 float footprint_mm, int radius_px);
```

`src/unbound/render/structure_mesh.hpp`:

```cpp
/// \brief One structure mesh vertex: ... (existing text) ... and `smooth_normal`.
/// \detail ... (existing text). `smooth_normal` is unit length and on the same side as `normal`
///   (positive dot product). On a planar face (box, wedge, tapered box, every cap, end ring and
///   flat cut, frustum caps) it equals `normal`. On a curved surface (arc shell, rounded lip,
///   frustum side, sphere, capsule, bend tube) it is the untessellated surface's normal at the
///   vertex's position, so vertices at one position on adjacent facets of one curved surface carry
///   equal smooth normals: an arc shell's is perpendicular to the arc axis along the radial line
///   through the vertex; a frustum side's is perpendicular to the side line from the bottom rim to
///   the top rim at the vertex's angle, pointing outward (an apex vertex takes its facet's normal);
///   a sphere's is parallel to the vertex minus the centre; a capsule's to the vertex minus the
///   closest point of its axis segment. Feature meshes and styled region walls carry `normal`.
struct StructureVertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::array<float, 3> local_position{};
    std::array<float, 4> edge_mm{};
    std::array<float, 3> smooth_normal{};
};
static_assert(sizeof(StructureVertex) == 64);
```

`src/unbound/render/structure_renderer.hpp`:

```cpp
/// \brief The outline pass parameters structure.frag reads as `outline_params`.
/// \detail `radius_px` 0 means no outline surfaces this frame (structure.frag draws no outline).
struct StructureOutlineParams {
    float radius_px = 0.0f;
    float footprint_per_mm = 0.0f;   ///< 1 / px_per_radian (perspective), else 0
    float footprint_ortho_mm = 0.0f; ///< 1 / ortho_px_per_mm (orthographic), else 0
    float crease_cos = 0.0f;         ///< cos(k_outline_crease_deg)
};

/// \brief The structure fragment uniform block, ... fifteen vec4, 240 bytes: ... (existing text),
///   then `outline_params` (StructureOutlineParams: x radius px, y footprint per mm, z orthographic
///   footprint mm, w crease cosine).
struct StructureFragUniforms { /* existing members */ float outline_params[4]; };
static_assert(sizeof(StructureFragUniforms) == 240);

/// \brief ... (existing text). `outline_params = {outline.radius_px, outline.footprint_per_mm,
///   outline.footprint_ortho_mm, outline.crease_cos}`, copied whatever `overview` and `feature`
///   are.
[[nodiscard]] StructureFragUniforms makeStructureFragUniforms(
    float camera_x_mm, float camera_y_mm, float camera_z_mm, bool overview,
    HeightRangeMm const& range, StructureStyle const& style, render::SceneLight const& light,
    render::ShadowFragUniforms const& shadow, bool feature = false, float emissive = 0.0f,
    std::uint8_t look = 0, StructureOutlineParams const& outline = {});

/// \brief Whether any outline can show this frame: true iff some batch in `batches` is not a
///   feature and either `overview` holds (overview substitutes an outline colour) or its
///   `style.outline_color.a > 0`. False for an empty span or one holding only feature batches.
///   Pure.
[[nodiscard]] bool structureOutlinesWanted(std::span<StructureBatch const> batches, bool overview);

/// \brief The outline parameters for a target `height_px` tall seen with `scale`:
///   `{outlineRadiusPx(height_px), ortho ? 0 : 1 / px_per_radian, ortho ? 1 / ortho_px_per_mm : 0,
///   cos(k_outline_crease_deg)}`, where ortho means `scale.ortho_px_per_mm > 0`; an unset scale
///   gives 0 for both footprints. Pure.
[[nodiscard]] StructureOutlineParams structureOutlineParams(std::uint32_t height_px,
                                                            DetailScale const& scale);

// class StructureRenderer, new member:
/// \brief Records the outline surfaces for this frame: a render pass of its own, outside any other
///   pass, that draws every structure, feature and styled region wall (the same index ranges and
///   cull modes as render()) into the position and normal targets (`width_px` x `height_px`,
///   recreated on a size change; cleared to 0, depth cleared to k_depth_clear).
/// \pre Called on `cmd` before the scene pass that calls render() with the same `mvp`, camera and
///   `overview`; `mvp` 16 floats, column-major.
/// \detail Records nothing, and render() then draws no outline, when `width_px` or `height_px` is
///   0 or `structureOutlinesWanted` is false over this renderer's structure and wall batches.
///   Otherwise the next render() pushes `structureOutlineParams(height_px, scale)` and samples
///   these targets; render() resets the flag, so a frame without this call draws no outline.
///   Texel content: `OutlineSample` as rgba (xyz offset mm and w 1 where covered, 0 elsewhere;
///   normal xyz facing the camera).
void renderOutlineSurfaces(SDL_GPUCommandBuffer* cmd, float const mvp[16], float camera_x_mm,
                           float camera_y_mm, float camera_z_mm, bool overview,
                           std::uint32_t width_px, std::uint32_t height_px,
                           DetailScale const& scale);
```

`render()`'s Doxygen adds: fragment samplers 1 and 2 are the outline position and normal targets, bound after every pipeline bind. The outline parameters come from the last `renderOutlineSurfaces` this frame, else `{}`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `structure_mesh.hpp` (`StructureVertex` grows) | `//src/unbound/render:structure_mesh` | 31 |
| `structure_renderer.hpp` | `:structure_renderer` | 15 |
| `structure_outline.hpp` (new) | `:structure_outline` | 0 |
| `feature_mesh.cpp`, `styled_region_wall_mesh.cpp` (no header change) | `:feature_mesh` / `:styled_region_wall_mesh` | 19 / 21 |
| `renderer3d_impl.cpp` | `:backend_3d` | 12 |

No header that most of the tree includes is touched. `structure_mesh.hpp` (31) changes in a step of its own (step 2), API-additive. Size: about 14 hand-edited files plus 3 regenerated `.spv`, one module, roughly 120 coder turns.

### Derived data

- `.spv` blobs: `structure.vert.spv`, `structure.frag.spv` and the new `structure_outline_surface.frag.spv` are regenerated with `tools/shaders/recompile.sh`, in scope.
- No map, bake, kernel hash, snapshot version or hold table changes; `.fpsmap` files are untouched (the vertex layout is built at load).
- `structure_renderer_test.cc` pins the block size at 224 and `feature` at offset 208: the coder updates it to 240 and adds nothing else (tests are the tester's).
- Docs (orchestrator): `docs/status/presentation.md` "Structure outlines" line, P-REN-134.
- No relation tests depend on these values.

## Acceptance criteria

- `src/unbound/render/structure_outline.hpp` declares the API above, and `structure.frag`'s outline function cites `outlineEdgeAt` and uses the same constants (15°, 1.0 px, 2.0 mm, 720 px), each marked keep-in-sync.
- `structure.frag` and `structure.vert` no longer read `edge_mm` (no `v_edge_mm`, no `outlineComponentMask`), and the structure pipelines' vertex layout has no `edge_mm` attribute.
- `tools/shaders/recompile.sh --check` exits 0.
- `StructureRenderer::render` draws an outline only after `renderOutlineSurfaces` ran in the same frame, and `renderOutlineSurfaces` records no pass when `structureOutlinesWanted` is false (readable in `structure_renderer.cpp`).
- Every curved builder in `structure_mesh.cpp` (arc shell, rounded lip, frustum side, sphere, capsule, bend) writes per-corner smooth normals, and every planar builder, `feature_mesh.cpp` and `styled_region_wall_mesh.cpp` writes `smooth_normal = normal`.
- `tools/scene_viewer/scenes/outline_a_maps.sh` exists, and its stills (1280x720 and 1920x1080, shot at 300 ms) show:
  - (a) arx_novena_ta round pillars with an unbroken outline down both sides against the sky and against the aqueduct;
  - (b) the arx_novena_ta arcade with lines where the arches meet the piers (a real inner corner) and no diagonal or short stray strokes on the soffits or haunches;
  - (c) the arx_novena_ta half-pipe trough with no line across the trough where straight pieces join, and with lines at the trough's rims;
  - (d) katabatic_ta's bevelled base plate with no seam line across the bevel and a line along the bevel's top edge;
  - (e) dangerous_crossing_ta's base tower with lines at every block corner and step, and no partial horizontal seam on a flat face where blocks stack coplanar.

  Each line is 1 px wide at 720p and 2 px at 1080p.
- ISSUE 26-11-25-08 and ISSUE 26-11-03-26 are deleted, with every code link (`grep -rn '26-11-25-08\|26-11-03-26' src tools maps` empty). Items (c) and (e) are removed from `docs/issues/low-26-09-13-02-structure-outline-and-grid.md`, whose "Where" no longer names "structure outline union".
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` all exit 0.

## Test contract

- `outlineRadiusPx`: 0 → 1, 719 → 1, 720 → 1, 1079 → 1, 1080 → 2, 1799 → 2, 1800 → 3. The result is never below 1 and never falls as the height grows.
- `outlineFootprintMm`:
  - orthographic scale: the same value at distances 0, 1 and 10⁶, equal to `1 / ortho_px_per_mm`;
  - perspective: proportional to the distance above 1 mm, and the same at distances 0, 0.5 and 1 (floored);
  - unset scale: 0;
  - both fields positive: the orthographic rule, as documented.
- `outlineSurfacesJoin`:
  - identical samples: join;
  - same plane, q shifted along the plane by any amount: join;
  - normals 14° apart, zero step: join. 16° apart: no join;
  - parallel normals, q off the plane by 0.99× and 1.01× of `max(k_outline_min_step_mm, k_outline_step_px * r * footprint)`: join and no join, checked once where the footprint term dominates and once where the 2 mm floor dominates (footprint 0);
  - symmetry: swapping p and q gives the same result;
  - preconditions: uncovered input or non-unit normals are undefined; do not test.
- `outlineEdgeAt`:
  - p uncovered → false, whatever the neighbours;
  - all four neighbours equal to p → false;
  - one neighbour uncovered (the other three equal to p), in each of the four positions → true;
  - one neighbour at a 16° crease: p nearer → true, p farther → false;
  - one neighbour far behind (a step above the tolerance): p nearer → true, p farther → false;
  - a neighbour that joins → false;
  - an equal-distance non-joining neighbour (tie) → true.
- `structureOutlinesWanted`:
  - empty span → false;
  - only feature batches (even with outline alpha > 0, even in overview) → false;
  - one structure batch with outline alpha 0: false in play, true in overview;
  - one with alpha > 0 → true in both.
- `structureOutlineParams`: the radius equals `outlineRadiusPx(height)`; for a perspective scale the orthographic footprint is 0 and the per-mm footprint is the reciprocal of `px_per_radian`, and the reverse for an orthographic scale; `crease_cos` equals `cos(k_outline_crease_deg)`.
- `makeStructureFragUniforms`: the block is 240 bytes with `outline_params` at offset 224; `outline_params` copies the given `StructureOutlineParams` in every combination of `overview` and `feature`, and is all zero with the default argument.
- `buildStructureMesh` `smooth_normal`:
  - unit length within 1e-5, and positive dot with `normal`, on every vertex of a map holding each kind (box, wedge, tapered box, arc with rounded and flat lips, frustum with and without apex, sphere, capsule, bend);
  - equals `normal` on a box's and a wedge's vertices;
  - on an arc shell, perpendicular to the arc axis and parallel to the radial line through the vertex;
  - on a frustum side, perpendicular to the bottom-to-top side line at that angle;
  - on a sphere, parallel to the vertex minus the centre;
  - continuity: vertices at equal positions on one curved surface of one structure carry smooth normals within 1e-5 of each other (frustum side seams, arc shell seams, bend steps);
  - feature mesh and styled region wall vertices: `smooth_normal == normal`.
- Smoke scenario: `tools/scene_viewer/scenes/outline_a_maps.sh` runs through the real `renderOutlineSurfaces` → `render` path on arx_novena_ta, which has outline alpha > 0. The existing `//tools/scene_viewer:scene_viewer_smoke_test` keeps passing.
- Do not test: the constants' values (15°, 1.0, 2.0, 720) as literals beyond the documented `outlineRadiusPx` boundaries, GPU texture formats, pipeline objects, shader output pixels, or the exact facet counts.

## Playtest steps

P-REN-134 (next free; P-REN-133 is the highest in `docs/PLAYTEST.md`). Run it at 1280x720, then again at 1920x1080 (`./play --configure`, graphics):

1. `./play`, local match on arx_novena_ta, third person. Walk round a pair of round pillars at 5, 20 and 60 m.
   - Correct: one thin dark line down each side of each pillar from every direction, and a line where the pillar meets its base and the lintel.
   - Wrong: a pillar without side lines from some direction, or vertical lines on the pillar's face (facet seams).
   - Over-corrected: lines thick enough to read as black stripes at 60 m.
2. Same map: fly along the aqueduct arcade and over the half-pipe trough.
   - Correct: arches have one line at their rim and where they meet the piers. No diagonal strokes across soffits. No line across the trough where pipe pieces join. Rounded lips show a line only where they are a silhouette.
   - Wrong: dashes along a rim, short disconnected strokes on haunches, or a line across the trough floor.
3. katabatic_ta, the base plate's bevelled side, as in `screenshot_20261127_154358`.
   - Correct: no seam line across the bevel, and a line along its top edge.
   - Wrong: a line that stops halfway along a face.
4. dangerous_crossing_ta, the base tower, as in `screenshot_20261127_092440`/`092433`; point the laser at the block corner.
   - Correct: every block corner and step is lined. A flat face spanning stacked blocks shows no seam.
   - Wrong: a horizontal line fragment on a flat face, or a speck at the laser point (if a speck stays and no outline is involved, file it as a geometry crack).
5. A stock map (rolling_hills_1600x1600) in play: no structure outlines, as before. Then map select on arx_novena_ta: outlines on every structure. Thin rails may read as solid dark lines from far away (ISSUE 26-09-13-02 (a) stays open).

Known: a structure that touches the terrain gets no line along the contact (developer decision). Small taper changes under 15° between stacked frustums read as one surface.

## Sequencing

1. Add `src/unbound/render/structure_outline.{hpp,cpp}` and the `:structure_outline` `cc_library` (deps `:detail_level`). Nothing uses it yet. The tree builds.
2. In a commit of its own: `StructureVertex::smooth_normal` (static_assert 64), the per-corner `addQuad`/`addTri` overloads, smooth normals in every builder of `structure_mesh.cpp`, and `smooth_normal = normal` in `feature_mesh.cpp` and `styled_region_wall_mesh.cpp`. The pipelines still read attributes 0-3 by `offsetof`, so the frame is unchanged. Run `bazel test --config=quiet //src/unbound/render/...` and `//src/unbound/world/...` (`box_cuts_mesh_test` reads mesh vertices).
3. Outline surfaces, unused by the colour shader:
   - `structure.vert`: location 4 smooth normal in and out, `invariant gl_Position`; `edge_mm` is still passed through;
   - new `structure_outline_surface.frag` and its `glsl_shader` target;
   - `tools/shaders/recompile.sh`;
   - in `StructureRenderer`: attribute 4 on every pipeline, the outline textures, sampler and pipelines, `renderOutlineSurfaces`, `structureOutlinesWanted` and `structureOutlineParams`;
   - BUILD deps (`:structure_outline`, `:structure_outline_surface_frag`, `:detail_level`);
   - in `renderer3d_impl.cpp`: the hoisted `DetailScale` and the call in the upload callback.

   The frame looks unchanged. Builds and passes on its own.
4. Switch the colour shader:
   - `structure.frag`: the outline samplers, `outline_params` and the `outlineEdgeAt` mirror; remove `v_edge_mm` and `outlineComponentMask`;
   - `structure.vert`: drop `in_edge_mm`/`v_edge_mm`; drop attribute 3 (`edge_mm`) from the pipelines, keeping location 4;
   - `createShader` for `structure.frag` with 3 samplers; `render()` binds samplers 1 and 2;
   - `StructureFragUniforms` and `makeStructureFragUniforms` at 240 bytes, with `structure_renderer_test.cc` updated to the new size;
   - `recompile.sh`.
5. Add `tools/scene_viewer/scenes/outline_a_maps.sh`, in the style of `scene_light_a_maps.sh`: default out `/tmp/unbound_sv/outline_a_maps`, free cameras (`--camera free --camera-at ... --look-at ...`), `--at 300`, both sizes. Pick each camera from the map sources (`maps/<map>_source/<map>.json`) so the named feature fills the middle third of the frame. Put the Correct and Wrong lists of stills (a)-(e) in its header comment.
6. Delete `docs/issues/low-26-11-25-08-partial-crease-on-cap.md` and `low-26-11-03-26-rim-highlight-dashes.md` and their code links (`grep -rn 'ISSUE 26-11-25-08\|ISSUE 26-11-03-26'`). Remove items (c) and (e), and "structure outline union" in "Where", from `low-26-09-13-02-structure-outline-and-grid.md`. In `low-26-09-13-11-map-visual-glitches.md` item (b), keep only the authoring point (the rolling_hills arc rails sink into the hillside). Delete its outline half: a buried structure now draws no line along the terrain, and "crease outline pass" leaves "Where".

Steps 2-4 touch `structure_mesh`/`structure_renderer`/`structure.frag`. They cannot run in parallel with another plan that edits those files or `renderer3d_impl.cpp`'s frame callbacks.

## Open questions

None. Decided with the developer: screen-space edges over patching the crease rules; no line at structure-terrain contact; crease angle 15°.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (radius boundaries 1079/1080/1799/1800, footprint 27.8 mm at 20 m, facet deviation onset at 86°).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (SDL format guarantees from `SDL_gpu.h`).
- [x] No geometric, manoeuvre or search premise: the edge rule is a pixel test whose outcome is judged from stills and P-REN-134, and its pure mirror is unit-tested. No probe was run. Derived data is listed.
- [x] P-REN-134 is free; the issue IDs exist; shot time 300 ms is a multiple of 10 ms; no "with tests" in coder steps.
- [x] No new dependency edge outside `render`; no include cycle (`:structure_outline` → `:detail_level` only).
- [x] Blast radius filled in; the `structure_mesh.hpp` change is a step of its own; one module, about 14 files plus regenerated `.spv`.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

## Out of scope / follow-ups

- **Next plan (`Pair: low`)**: remove the dead CPU crease machinery. That is `StructureVertex::edge_mm` (the vertex goes back to 52 bytes, with `smooth_normal` taking its place in the layout), `creaseContinues`, `StructurePlanarFace`, `FaceEdgeSlots`, the suppression pass and `k_outline_coplanar_*`, `k_outline_touch_tolerance_mm`, `k_outline_edge_inset_mm` and `k_no_edge_mm` in `structure_mesh.hpp`. It also covers the edge slots in `styled_region_wall_mesh` and `feature_mesh`, and rewriting or deleting the edge assertions in `structure_mesh_test.cc` (84 references), `structure_mesh_capsule_test.cc`, `structure_mesh_tilt_test.cc`, `pipe_mesh_test.cc`, `region_wall_mesh_test.cc`, `feature_mesh_test.cc` and `world/box_cuts_mesh_test.cc`. It is kept separate because those test rewrites would double this plan's size.
- Smooth normals for styled region walls, if P-REN-134 shows seam lines on small round entrances.
- Anti-aliased outline edges (today's band was anti-aliased; the screen-space line is pixel-hard).
