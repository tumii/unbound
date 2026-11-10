# PLAN-tube-skin: a striped tube as one skinned draw

Status: ready
Pair: high
Backlog source: docs/backlog/MAJOR3-render-mesh-lod.md (goal "stop paying for them when an agent is a few pixels tall"; measurement moved the cost from triangles to draw count, see Current state)
Concept sources: none. Render-side engineering only; no `guidance/` row and no `guidance/deviation-*.md` or `under-playtest-*.md` touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Depends on: `PLAN-tube-detail` landed (`thinnedTubePath`, `tubeDetailLevel`, `EntityRenderer::projectedSizePx`). Do not start before it is on `main`.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A striped tube (CORE's thruster stalks and tentacle arms) is drawn as one smooth skin in one draw, plus its two end balls, instead of about five primitives per path sample. A CORE heavy records 1,687 draws, 999 of them in `addThrusters` and `addArm` and most of those striped-tube pieces; the per-draw CPU work is what a frame pays for. The skin is also rounder than the chain of frusta and balls it replaces, so the close-up look improves.

## Scope

- In:
  - A new vertex shader `shaders/tube.vert` (with its `.spv`) that places the rings of one static grid mesh on up to 24 path rings sent as uniforms; it feeds the existing `entity.frag`.
  - A pure leaf `render/tube_skin.hpp`: the ring datum, the grid mesh, the uniform block and its builder, and the CPU statement of the shader's placement.
  - `EntityRenderer::addSkinnedTube` with its own opaque pipeline and draw list.
  - `addStripedTube` (`render/entity_effects.cpp`) draws through it at every detail level.
- Out (non-goals and follow-ups; do not build any of these here):
  - `addTubeArms` (the weapon tubes, flattened sections, CORE and MERC): the next plan, written once this plan's look is accepted. The shader and the ring datum here already carry an elliptic section for it.
  - `addTelescopingTube` (DEEP), jointed arms, any other primitive.
  - `entity.vert`, `entity.frag`, `EntityVertUniforms`, `spawn_zone_renderer.cpp`: not edited. The spawn-zone renderer shares `entity.vert`; a separate vertex shader keeps it out of this change.
  - Translucent or outlined tubes, instancing, a dynamic vertex buffer.

## Current state

Read for this plan at `3b6a242`; `PLAN-tube-detail` adds `render/detail_level.hpp` (`tubeDetailLevel`, `tubeDetailStride`), `thinnedTubePath` and `EntityRenderer::projectedSizePx` without changing any draw:

- `addStripedTube(entity_renderer, path, body_color, stripe_color, stripe_glow)` (`render/entity_effects.cpp` line 1940): for `N = path.size()` samples a sphere per sample, an `addOrientedFrustumSide` per pair, and three stripes of `addOrientedStripe` pieces of radius `π r / k_striped_tube_stripe_divisor` (24) at angles `2πk / 3` through `tubeMitredPoint`: about `5 N - 4` draws, at every distance. Callers: `addThrusters` (`ThrusterStyle::k_tentacle_stalk`, 12 pieces, radius 25 mm) and `addTentacle` (8 pieces per knot span; `robotArmCurve` has at most 6 knots, so at most 41 samples).
- `render/tube_path.hpp` `TubeSample`: `center_mm`, unit `tangent`, `normal`, `across` with `across = cross(tangent, normal)`, `radius_mm` (namespace `unbound::render`, `unbound::Vec3<double>`).
- `render/entity_renderer.cpp`:
  - One vertex and one index buffer hold every mesh (`append`, `append_toned`, lines 177 to 245); `EntityVertex` (`render/entity_vertex.hpp`, 44 bytes: `position`, `normal`, `tone`, `skin_ring`, `skin_girth_mm`, `skin_t_mm`) with six vertex attributes (lines 317 to 341).
  - `createShader` (line 153) declares one uniform buffer per stage; `make_pipeline(translucent, cull_mode)` (line 343) builds a pipeline from `vert` and `frag`; the opaque pipeline culls back faces, front face counter-clockwise.
  - `render()` (line 813) pushes `EntityVertUniforms` to vertex slot 0 and `EntityFragUniforms` to fragment slot 0 before every draw, so no uniform state carries from one draw to the next.
  - `addRigidDraw` shows the palette convention for toned meshes: `palette[tone]`, `tone_glow = (0, 0, 0, 1)` so only `MeshTone::k_emissive` glows, the draw's `view` direction and current `m_lighting`.
  - `m_frustum` and `sphereOutside` (`render/view_cull.hpp`) cull rigid draws.
- `shaders/entity.vert` outputs locations 0 to 7 (`v_normal`, flat `v_tone`, `v_model_position`, flat `v_mail_axis`, `v_skin_ring`, flat `v_skin_girth_mm`, `v_around`, `v_skin_t_mm`); `entity.frag` reads all eight. A vertex whose tone has no mail bit (`tone & 4 == 0`) is shaded from `v_normal` and `v_tone` alone.
- Shaders: GLSL beside checked-in SPIR-V in `src/unbound/render/shaders/`; `tools/shaders/recompile.sh` compiles every `.vert` and `.frag` there with `glslc` (present at `/usr/bin/glslc`); a `glsl_shader(name, spv)` rule embeds one (`BUILD.bazel` line 2806, `entity_vert`).
- SDL (source in the Bazel repository cache, `src/gpu/SDL_sysgpu.h`): `UNIFORM_BUFFER_SIZE` 32768 and `MAX_UNIFORM_BUFFERS_PER_STAGE` 4; `SDL_gpu.h`: "Subsequent draw calls in this command buffer will use this uniform data" and "It is valid to push uniform data during a render or compute pass". A 1,232-byte block per tube draw is within the buffer size.
- Probes:
  - `generated/probe/agent-draws-2/` (BASE `3b6a242082e869078f41a42086a02086951a3ac0`, sanity passed): CORE heavy mesh mode `addThrusters` 870 draws and 92 µs, `addArm` 129, `addCarrierArms` 619 (of which the large tentacle arm is striped tube, the rest weapon tubes); CORE light 655 and medium 1,124 draws in total.
  - `generated/probe/tube-skin-1/` (BASE `72aea1b786ae6d5e48eed82857b33be333d31322`, no fixes; sanity: `buildUvSphere` 528 triangles outward, 0 inward by the same checker): with ring point `centre + across (w cos θ) + normal (d sin θ)` on paths of the real `sampleTube(knotSpline(...))` (straight along x, straight up, a five-knot bend, a three-knot diagonal; round and 1.6 : 0.6 flattened), the triangle order `(j,k) (j+1,k) (j,k+1)` and `(j,k+1) (j+1,k) (j+1,k+1)` faces outward for all 6,144 triangles (0 inward, 0 degenerate), and the smooth normal `A cos θ / |A|² + B sin θ / |B|²` (`A = across w`, `B = normal d`) has a cosine of at least 0.943 with the face normal.

## Design

One module (`src/unbound/render`). No sim, wire, config, key or thread change. One new shader.

- New leaf `src/unbound/render/tube_skin.hpp` / `.cpp`, target `:tube_skin` (deps `:camera3d`, `:entity_vertex`), namespace `unbound::render3d`. Pure.
- New shader target `glsl_shader(name = "tube_vert", spv = "shaders/tube.vert.spv")`; `entity_renderer` depends on `:tube_vert` and `:tube_skin`.
- Numbers (engineering, in `tube_skin.hpp`):
  - `k_tube_skin_sides = 24`: one side is 15°, and its width `2π r / 24` equals today's stripe diameter (`2 π r / k_striped_tube_stripe_divisor`), so a stripe is one side.
  - `k_tube_skin_max_rings = 24`: covers a stalk (13 samples) in one draw; a tentacle arm of 41 samples takes two. The uniform block is 64 + 16 + 3 * 24 * 16 = 1,232 bytes.
  - `k_tube_skin_stripe_count = 3`, on sides 0, 8 and 16 (angles 0°, 120°, 240° at the side's first edge, as `addStripedTube`'s `θ = 2πk / 3`).
- The grid mesh (`buildTubeSkinMesh`): per ring `j` in `[0, 24)` and side `k` in `[0, 24)` two vertices, the side's two edges, so every triangle has one tone at all three corners: `position = (cos θ, sin θ, j)` with `θ = 2π k / 24` for the first and `2π (k + 1) / 24` for the second; `tone = MeshTone::k_emissive` on a stripe side, `k_primary` otherwise; other fields zero. 1,152 vertices. Indices by segment `j` in `[0, 23)`, then side `k`: the two triangles of the probe's order, `(j,k,first) (j+1,k,first) (j,k,second)` and `(j,k,second) (j+1,k,first) (j+1,k,second)`. Segment `j` owns indices `[144 j, 144 (j + 1))`, so a tube of `n` rings draws the first `144 (n - 1)` indices.
- The shader `shaders/tube.vert` (complete; the same outputs as `entity.vert`):

```glsl
#version 450

layout(location = 0) in vec3 in_position;
layout(location = 2) in uint in_tone;
layout(location = 3) in vec2 in_skin_ring;
layout(location = 4) in float in_skin_girth_mm;
layout(location = 5) in float in_skin_t_mm;

layout(set = 1, binding = 0) uniform TubeParams {
    mat4 mvp;
    vec4 ring_count;
    vec4 center[24];
    vec4 across[24];
    vec4 normal[24];
} u;

layout(location = 0) out vec3 v_normal;
layout(location = 1) flat out uint v_tone;
layout(location = 2) out vec3 v_model_position;
layout(location = 3) flat out vec3 v_mail_axis;
layout(location = 4) out vec2 v_skin_ring;
layout(location = 5) flat out float v_skin_girth_mm;
layout(location = 6) out vec3 v_around;
layout(location = 7) out float v_skin_t_mm;

void main() {
    int ring = int(clamp(in_position.z, 0.0, u.ring_count.x - 1.0) + 0.5);
    vec3 a = u.across[ring].xyz;
    vec3 b = u.normal[ring].xyz;
    vec3 local = u.center[ring].xyz + a * in_position.x + b * in_position.y;
    gl_Position = u.mvp * vec4(local, 1.0);
    v_normal = a * (in_position.x / max(dot(a, a), 1e-12)) +
               b * (in_position.y / max(dot(b, b), 1e-12));
    v_tone = in_tone;
    v_model_position = local;
    v_mail_axis = vec3(0.0);
    v_around = vec3(0.0);
    v_skin_ring = in_skin_ring;
    v_skin_girth_mm = in_skin_girth_mm;
    v_skin_t_mm = in_skin_t_mm;
}
```

  Its header comment states, in the file's own style, what the block holds and that `tube_skin.hpp` `tubeSkinPoint` is its CPU statement. `in_normal` (location 1) is not declared; the pipeline's vertex input still describes all six attributes.
- Precision. Ring centres are sent relative to the first ring (`center[0]` is zero) and `mvp = view_proj * translation(first centre)` is composed in double and narrowed once, as every other draw does; so a tube far from the world origin does not shimmer.
- `EntityRenderer`:
  - Constructor: `m_tube_mesh = append_toned(buildTubeSkinMesh())` after `m_hemisphere_mesh`; a third shader `tube_vert` from `k_tube_vert_spv`; `make_pipeline` takes the vertex shader as a parameter and builds `m_tube_pipeline` (opaque, cull back) from `tube_vert` and `frag`; released in the destructor like the others.
  - `addSkinnedTube(rings, palette, emissive_glow)`: nothing for fewer than two rings. More than 24 rings: consecutive chunks of at most 24 that share their boundary ring (chunk `c` starts on the last ring of chunk `c - 1`). Per chunk: skipped when `sphereOutside(m_frustum, mean of the chunk's centres, largest distance from that mean to a centre plus the largest of |across_mm| and |normal_mm| plus k_rigid_cull_slack_mm)`; else one entry in the new list `m_tubes`: `tubeVertUniforms(m_view_proj, chunk)`, the index count `tubeSkinIndexCount(chunk.size())`, the palette, `glow`, `tone_glow = (0, 0, 0, 1)`, `view` (unit direction from the chunk's mean centre to the camera), the current `m_lighting`. `begin()` clears `m_tubes`.
  - `render()`: the early return also checks `m_tubes`; after the opaque list and before the translucent one, when `m_tubes` is not empty: bind `m_tube_pipeline`, and per entry push its `TubeVertUniforms` to vertex slot 0 and an `EntityFragUniforms` filled as for a rigid draw (`view[3] = skinPatternSwitch(SkinPattern::k_none)`) to fragment slot 0, then `SDL_DrawGPUIndexedPrimitives(pass, index_count, 1, m_tube_mesh.first_index, m_tube_mesh.vertex_offset, 0)`. The next pipeline bind and the per-draw pushes of the following lists restore their own state.
- `addStripedTube` picks the tube's level by its size on screen, the first use of `detail_level.hpp`: `L = tubeDetailLevel(entity_renderer.projectedSizePx(path[path.size() / 2].center_mm, path.front().radius_mm))` and `Q = thinnedTubePath(path, tubeDetailStride(L))` (near: every sample; mid: every second; far: every fourth; first and last always). No hysteresis: a level change swaps a skin for a coarser skin of the same curve where the tube is at most 8 px (mid) or 2 px (far) wide, and switches off stripes narrower than a third of a pixel; playtest step P-REN-71 judges it. `entity_effects` gains the dep `:detail_level`. Then, at every level: rings `{Q[j].center_mm, Q[j].across * r_j, Q[j].normal * r_j}`; one `addSkinnedTube(rings, {body_color, body_color, body_color, S}, G)` with `S = stripe_color, G = stripe_glow` at `k_near` and `k_mid` and `S = body_color, G = 0` at `k_far`; and a sphere of its radius at the first and at the last sample of `Q` in `body_color` (the end balls `thrusterTentaclePath` and the gripper hub rely on). No frusta, no stripe pieces, no interior spheres. 3 draws per tube of up to 24 rings.
- Look that changes, for the art-critic: a stripe is a glowing band one side wide in the skin instead of a raised thin cylinder; bends are smooth instead of ball joints; rings stand perpendicular to their own sample's frame, so a sharp bend pinches slightly on its inside where the old stripes were mitred.
- Expected effect (probe counts): a 13-sample stalk goes from 61 draws to 3; `addThrusters` of a CORE heavy from 870 to about 100 (stalk ends and pods remain).

### Public API sketch

`src/unbound/render/tube_skin.hpp`:

```cpp
/// \brief Sides around a tube skin (engineering): one side spans 15 degrees.
inline constexpr std::size_t k_tube_skin_sides = 24;
/// \brief Rings one tube skin draw can place (engineering).
inline constexpr std::size_t k_tube_skin_max_rings = 24;
/// \brief Stripe sides of the skin, evenly spaced: sides `0, 8, 16`.
inline constexpr std::size_t k_tube_skin_stripe_count = 3;

/// \brief One cross-section of a tube: its centre (world mm) and its two half axes, each a
///   direction scaled by the section's half extent along it. A round section of radius `r` on a
///   path frame is `{centre, across * r, normal * r}`.
struct TubeRing {
    Vec3 center_mm{};
    Vec3 across_mm{};
    Vec3 normal_mm{};
};

/// \brief The static grid every tube skin draws: `k_tube_skin_max_rings` rings of
///   `k_tube_skin_sides` sides.
/// \detail Per ring `j` and side `k`, two vertices: `position = (cos θ, sin θ, j)` with `θ = 2π k
///   / k_tube_skin_sides` and with `θ = 2π (k + 1) / k_tube_skin_sides`; `tone` is
///   `MeshTone::k_emissive` when `k` is a multiple of `k_tube_skin_sides /
///   k_tube_skin_stripe_count`, else `MeshTone::k_primary`; every other field zero. So all three
///   corners of a triangle carry one tone. Indices: for segment `j` (rings `j` and `j + 1`) in
///   increasing order, then side `k`: the triangles `(j, first) (j + 1, first) (j, second)` and
///   `(j, second) (j + 1, first) (j + 1, second)` of that side's vertices. Segment `j` owns the
///   indices `[tubeSkinIndexCount(j + 1), tubeSkinIndexCount(j + 2))`. Placed by `tubeSkinPoint`
///   on rings whose `across_mm x normal_mm` points against the direction to the next ring (the
///   frame of `sampleTube`: `across = cross(tangent, normal)`), every triangle is
///   counter-clockwise seen from outside.
[[nodiscard]] EntityMeshData buildTubeSkinMesh();

/// \brief The number of leading indices of `buildTubeSkinMesh` that draw a tube of `ring_count`
///   rings: `6 * k_tube_skin_sides * (ring_count - 1)`; 0 for fewer than two rings.
/// \pre `ring_count <= k_tube_skin_max_rings`.
[[nodiscard]] constexpr std::size_t tubeSkinIndexCount(std::size_t ring_count);

/// \brief Where the tube shader puts grid vertex `vertex` on `rings`: with `j =
///   min(round(vertex.position[2]), rings.size() - 1)`, `rings[j].center_mm + rings[j].across_mm *
///   vertex.position[0] + rings[j].normal_mm * vertex.position[1]`. The CPU statement of
///   `shaders/tube.vert`.
/// \pre `rings` non-empty; `vertex` from `buildTubeSkinMesh`.
[[nodiscard]] Vec3 tubeSkinPoint(std::span<TubeRing const> rings, EntityVertex const& vertex);

/// \brief The tube shader's vertex uniform block, byte for byte (std140): `mvp`, `ring_count` (x:
///   the number of rings; yzw 0), then per ring `center`, `across`, `normal` (xyz; w 0).
struct TubeVertUniforms {
    float mvp[16];
    float ring_count[4];
    float center[k_tube_skin_max_rings][4];
    float across[k_tube_skin_max_rings][4];
    float normal[k_tube_skin_max_rings][4];
};
static_assert(sizeof(TubeVertUniforms) == 1232);

/// \brief The uniforms that draw `rings` under `view_proj`.
/// \pre `1 <= rings.size() <= k_tube_skin_max_rings`.
/// \detail `mvp` is `view_proj * translation(rings[0].center_mm)` composed in double and narrowed;
///   `center[j]` is `rings[j].center_mm - rings[0].center_mm` (so `center[0]` is zero), `across[j]`
///   and `normal[j]` the ring's half axes; entries from `rings.size()` on are zero; `ring_count[0]`
///   is `rings.size()`. So `mvp * (center[j] + across[j] x + normal[j] y, 1)` equals `view_proj *
///   (tubeSkinPoint(rings, vertex), 1)` up to float rounding.
[[nodiscard]] TubeVertUniforms tubeVertUniforms(Mat4 const& view_proj,
                                                std::span<TubeRing const> rings);
```

`src/unbound/render/entity_renderer.hpp`:

```cpp
/// \brief Submits an OPAQUE tube skin through `rings`: one closed-sided, open-ended surface whose
///   cross-section at ring `j` is the ellipse `center_mm + across_mm cos θ + normal_mm sin θ`,
///   straight between consecutive rings, with smooth normals.
/// \pre Every ring's `across_mm` and `normal_mm` are perpendicular and non-zero, and `across_mm x
///   normal_mm` points against the direction to the next ring (a `sampleTube` frame scaled by the
///   radius satisfies this); otherwise the surface is drawn inside out and culled.
/// \detail Each fragment takes `palette[tone]` (alpha ignored): `palette[MeshTone::k_primary]`
///   on the body sides, `palette[MeshTone::k_emissive]` on the `k_tube_skin_stripe_count` stripe
///   sides, which also add the emissive term at `emissive_glow`; the other tones are unused. Lit
///   with the lighting current at the call. Fewer than two rings draw nothing. More than
///   `k_tube_skin_max_rings` rings are drawn as consecutive pieces that share their boundary
///   ring. A piece whose bounding sphere is outside the view volume of `begin()` is not recorded.
///   The ends are open: the caller closes them.
void addSkinnedTube(std::span<TubeRing const> rings, std::array<SDL_FColor, 4> const& palette,
                    float emissive_glow = 0.0f);
```

`src/unbound/render/entity_effects.hpp`, `addStripedTube` (signature unchanged), replacing its `\detail`:

```cpp
/// \detail With `L = tubeDetailLevel(entity_renderer.projectedSizePx(path[path.size() /
///   2].center_mm, path.front().radius_mm))` and `Q = thinnedTubePath(path, tubeDetailStride(L))`:
///   one `EntityRenderer::addSkinnedTube` through the rings `{Q[j].center_mm,
///   Q[j].across * r_j, Q[j].normal * r_j}` with body `body_color` and, at `k_near` and `k_mid`,
///   stripes `stripe_color` glowing `stripe_glow`; at `k_far` the stripe sides take `body_color`
///   and no glow. A sphere of its radius at the first and at the last sample of `Q` in
///   `body_color` closes the ends. Lighting unchanged.
```

### Blast radius

Counted with `bazel query 'rdeps(//..., <target>)' | wc -l`; the tree has 1279 targets.

| file | target | dependents |
|---|---|---|
| `render/tube_skin.hpp` (new), `shaders/tube.vert` (new) | `:tube_skin`, `:tube_vert` | 0 before; afterwards `entity_renderer` and its 24 |
| `render/entity_renderer.hpp` (one public member, private members) | `:entity_renderer` | 24 |
| `render/entity_effects.hpp` (one Doxygen block) | `:entity_effects` | 18 |

No header the whole tree includes is touched; the shared `entity.vert` and `entity_shader_uniforms.hpp` are not edited. Expected size: 9 coder files (`tube.vert`, `tube.vert.spv`, `tube_skin.hpp/.cpp`, `BUILD.bazel`, `entity_renderer.hpp/.cpp`, `entity_effects.hpp/.cpp`) plus tests; one module; about 90 coder turns.

### Derived data

- `shaders/tube.vert.spv` is generated by `tools/shaders/recompile.sh` and committed; `tools/shaders/recompile.sh --check` must name no stale file.
- Scene-viewer shots that show CORE stalks or tentacle arms change; no checked-in image depends on them.
- None else: no sim or state change, no config key, no map input. The orchestrator updates MAP (`tube_skin`, the shader) and STATUS "Rendering 3D".

## Acceptance criteria

- `shaders/tube.vert` is the shader of the Design section; `tools/shaders/recompile.sh --check` passes; `entity.vert`, `entity.frag`, `entity_shader_uniforms.hpp` and `spawn_zone_renderer.cpp` are unchanged in the diff.
- `tube_skin.hpp` declares the constants, `TubeRing`, `buildTubeSkinMesh`, `tubeSkinIndexCount`, `tubeSkinPoint`, `TubeVertUniforms` (1,232 bytes) and `tubeVertUniforms` with the sketched Doxygen; `:tube_skin` depends on `:camera3d` and `:entity_vertex` only.
- `EntityRenderer` builds a tube pipeline from `tube_vert` and the entity fragment shader with the opaque state, uploads the grid mesh once, records tube draws in a list of their own that `begin()` clears, and draws them in `render()` between the opaque and the translucent lists with one vertex and one fragment uniform push per draw.
- `addSkinnedTube` splits more than `k_tube_skin_max_rings` rings into pieces that share a ring, and skips a piece by the documented sphere test.
- `addStripedTube` issues exactly one `addSkinnedTube` and two `addSphere` calls for a path of two or more samples at every level, and nothing for fewer; it no longer calls `addOrientedFrustumSide` or `addOrientedStripe`.
- Both callers of `addStripedTube` (`addThrusters`, `addTentacle`) are unchanged, so the rule holds for every suit with a tentacle stalk or tentacle arm (light, medium, heavy) and for both robot arms.
- `bazel test //src/unbound/render:all //tests/render_sim:all //tools/scene_viewer:scene_viewer_smoke_test` passes; the merge gates of CLAUDE.md pass.
- Art-critic, on shots the orchestrator takes at 1280x720 of one CORE heavy from about 3 m, 10 m and 40 m (orbit camera, mesh model): the stalks and tentacle arms are closed, lit from outside (not black, not inside out), continuous through their bends, with three stripes that glow, and they meet their end balls without a gap.
- New comments describe the code as it is; no inline comments are added outside the shader's header comment.

## Test contract

From `tube_skin.hpp`, `tube_path.hpp`, `camera3d.hpp` and `entity_vertex.hpp` alone (`tube_skin_test.cc`, deps `:tube_skin`, `:tube_path`, `:camera3d`, `:entity_vertex`, gtest). `EntityRenderer` and the shader need a GPU and are not tested; `tubeSkinPoint` is their stated rule.

`buildTubeSkinMesh`, `tubeSkinIndexCount`
- Counts through the constants: vertices `2 * sides * max_rings`; indices `tubeSkinIndexCount(max_rings)`; every index below the vertex count.
- `tubeSkinIndexCount`: 0 for 0 and 1 ring; strictly increasing by `6 * sides` per ring from 2 to the maximum.
- Every triangle's three vertices carry one tone; exactly `k_tube_skin_stripe_count` sides per segment are emissive, the same sides in every segment, evenly spaced around the ring; all other triangles are primary.
- The first `tubeSkinIndexCount(n)` indices reference only vertices of rings below `n`, for several `n`.

Winding and placement (the relation `generated/probe/tube-skin-1` measured)
- For paths from `sampleTube(knotSpline(knots), ...)` (a straight one, a vertical one, a bent one with several knots, tapering radius) turned into rings `{center, across * r, normal * r}`, and for the same rings flattened (different half extents): every triangle among the first `tubeSkinIndexCount(n)` indices, placed by `tubeSkinPoint`, has a geometric normal with a positive dot product with the vector from the segment's axis midpoint to the triangle's centroid.
- Every placed vertex of ring `j` lies on that ring's ellipse (its offset from `center_mm` is `across_mm x + normal_mm y` with `x² + y² = 1`); vertices of ring indices at or above `rings.size()` land on the last ring.

`tubeVertUniforms`
- `ring_count[0]` equals the ring count; `center[0]` is zero; `center[j]` equals the centre difference to ring 0; `across` and `normal` copy the half axes; entries beyond the count are zero.
- Relation: for a camera's `view_proj` and rings placed hundreds of metres from the origin, `mvp * (center[j] + across[j] x + normal[j] y, 1)` equals `view_proj * (tubeSkinPoint(...), 1)` within a float tolerance scaled to the clip-space magnitude.
- More than the maximum or zero rings is a precondition violation: do not test.

Smoke scenario: a stalk-like path (one cubic span, 12 pieces, radius 25 mm) as rings; the first `tubeSkinIndexCount(13)` indices placed by `tubeSkinPoint` form a surface whose every vertex is within the largest ring radius of the path's polyline and whose triangles all face outward.

Must not be tested: the literal values 24, 24, 3 and 1,232 other than through the constants and `sizeof`, vertex order inside the mesh beyond the stated index ownership per segment, colours, anything needing a GPU.

## Playtest steps

- P-REN-71 CORE tubes as skins (`./play --host`, server cfg `game_mode = tdm`, `map_path = maps/skatepark.fpsmap`, graphics `suit_model = mesh`, 1920x1080, then 1280x720; chat `/force bot spawn 1 4 h`, `/force bot spawn 1 2 l`):
  - Look at the thruster stalks and the tentacle arms from 2 m, 10 m and 50 m, from the front, behind and below, while the bots jet and turn; look at your own tentacle arm in first person on a CORE suit.
  - Walk from 50 m up to 2 m toward a CORE heavy and back, and repeat at the narrowest FOV from 100 m, watching for the moment a tube changes.
  - Correct: each stalk and arm is one smooth round tube, lit like the suit, with three glowing stripes running its length, joined to its end balls; no dark or see-through stretch from any side; nothing shimmers when you are far from the map's centre; farther away the tubes stay continuous lines of the same thickness and you cannot point to the moment a level changes.
  - Wrong: a tube is black, hollow or missing from some angle (inside out), shows a gap at a ball, a twist of the stripes that flips between frames, or shimmer; a tube visibly pops or flickers when you cross a distance; the stalks lose their glow at a distance where you still noticed it before.
  - Over-corrected: tubes visibly fatter or thinner than before, stripes so wide they read as panels, or tubes visibly angular or stripeless within about 5 m at 1080p.
- P-PERF-11 Tube skins, measured (the iGPU machine, 1920x1080, same server cfg; chat `/force bot spawn 1 16 h`; F3):
  - Note `render.agents` and `render.passes` facing the 16 CORE heavies at about 5 m, 15 m and 40 m.
  - Correct: at every distance both are clearly below the facing figures of P-PERF-10 (before any tube work, at about 10 m: 3.1 ms and 4.5 ms).
  - Wrong: `render.passes` is unchanged or higher (the uniform pushes cost more than the draws they replace); report the figures.

## Sequencing

Each step builds on its own (`bazel build //src/unbound/render:all`). Starts after `PLAN-tube-detail` has landed (it uses its functions); can run beside `PLAN-agent-cull`.

1. `tube_skin.hpp` / `.cpp` and the `cc_library` `tube_skin`. Commit.
2. `shaders/tube.vert`; run `tools/shaders/recompile.sh`; add `tube.vert.spv` and the `glsl_shader` `tube_vert`. Commit.
3. `entity_renderer`: deps `:tube_skin`, `:tube_vert`; the mesh upload, the third shader, `make_pipeline` taking the vertex shader, `m_tube_pipeline`, `m_tubes`, `addSkinnedTube`, the `render()` block, the destructor, the Doxygen and one paragraph in the class comment. Commit.
4. `entity_effects`: BUILD dep `:detail_level`; `addStripedTube` with the level rule through `addSkinnedTube`; its Doxygen. Commit.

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
