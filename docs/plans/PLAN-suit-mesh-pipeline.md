# PLAN-suit-mesh-pipeline: generated meshes per body part, with tones, and the undersuit as the first layer

Status: ready (start only after PLAN-death-debris is merged; it extends the posed parts and the debris pieces of the earlier plans)
High pair: yes (it changes the entity shader's uniform layout, which two render passes share and which broke silently once before, and adds a vertex format)
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "Look at the current art work ... target is to reach a similar level of fidelity. ... the box-based approximations are rather off-putting to look at for the "first time viewer""
- "Without changing the rendering engine and without some professional modeller, just Claude"
- "I'd always also allow the capsule-only view and maybe some intermediate level of detail to allow any machine to run this"
- "the light version is basically just the undersuit (with a bit less bulky person in), the medium version adds the scale plate ..., and the heavy version adds the additional ring of tank armor plates"
- "AFTER the basic animations and basic proportions are less comic, we shall add the meshes, for L/M in the first run, then extend to H."
- "the plates themself may be dull in the beginning and we can glow them up once they are where they should be."
- Plate style, asked and answered 2026-09-30: "Faceted plates, smooth undersuit".
- Mesh tones, asked and answered 2026-09-30: "Tone per vertex, one draw per part": "A new entity vertex with a small tone index, and the shader picks the colour from a four-entry palette sent with the draw (primary, secondary, undersuit, emissive)."
Concept sources: `docs/art/deep-core-armor-design-language.md` section 1 "Undersuit": "Dark flexible nanomaterial suit worn under all armor. It is visible in joints and gaps."; "Color scheme (3 colors, strict roles)"; section 4 "Build in layers: 1. Undersuit. 2. Scale-plate set, shared between Medium and Heavy. 3. Heavy outer-shell kit" and "Material IDs: primary gray, secondary yellow, and emissive ... on separate masks". `csvs/unbound - armors - public summary.csv` row "commonalities": "all armors have a fair amount of emissive highlights."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A suit can be drawn from one generated mesh per body part instead of one primitive per part, each mesh rigid on its bone and carrying up to four tones, and the first layer of those meshes exists for all three suits: a smooth, tapered undersuit figure with the backpack and visor as hard-edged equipment.
This is the pipeline every later armour layer (the light's plates, the medium's scale mail, the heavy's shell) is added to; on its own it already replaces boxes and tubes with a body.
It is a third suit model beside the capsule and the primitive body, so the cheaper views stay.

## Scope

- In:
  - Entity vertex with a tone index; a four-colour palette and a per-tone emissive weight in the entity fragment uniforms; every existing entity draw keeps its look.
  - `EntityRenderer`: extra meshes registered at construction, `addRigidMesh`.
  - `src/unbound/render/suit_mesh.hpp` / `.cpp` (`:suit_mesh`): the loft and faceted-solid builders and `buildSuitMeshes(suit)`, one mesh per body part.
  - `BodyPartPose` carries its bone's frame; `DebrisPiece` carries a frame and draws its part's mesh.
  - `suit_model` gains the value `mesh` (config, scene viewer, `SuitModel`); the 3D backend draws bodies and debris from meshes in that mode.
- Out (non-goals and follow-ups):
  - No armour plates, no helmet shape beyond a smooth head, no gauntlets, no boots beyond a rounded foot: the plate plans.
  - Hands, the wrist laser box, robotic arms and grippers, weapons, thrusters, flags and deployables stay the primitives they are, in every suit model.
  - The default `suit_model` stays `body`. The plate plan for light and medium flips it.
  - No lighting change (ambient, diffuse, specular, shadows), no textures, no instancing.
  - The 2D backend draws the `mesh` model exactly as `body`.
  - No mesh file format and no external tool: meshes are built in code at start-up.
  - Nothing under `src/unbound/physics/` or `unbound/` changes.

## Current state

- `render/entity_renderer.hpp` / `.cpp`: one vertex and one index buffer holding the shared meshes (per-suit capsules, unit sphere, box, wedge, cone, cylinder, dish) in `TerrainVertex` layout (position, normal), built and uploaded in the constructor; `add*` calls queue `PendingDraw`s; `render` pushes `EntityVertUniforms` and `EntityFragUniforms` per draw and issues one indexed draw each.
- `render/shaders/entity.vert`, `entity.frag` and their checked-in `.spv` (regenerated with `tools/shaders/recompile.sh`, which needs `glslc`; `--check` compares).
- `render/entity_shader_uniforms.hpp`: `EntityVertUniforms` (144 bytes), `EntityFragUniforms {color[4], glow[4]}` (32 bytes), shared by `entity_renderer.cpp` and `spawn_zone_renderer.cpp`. Its header comment records that the two once diverged and every zone vertex collapsed.
- `render/primitives.hpp`: `MeshData {vertices, indices}` of `TerrainVertex`; the primitive builders; winding is counter-clockwise seen from outside.
- `render/suit_model.hpp`: `SuitModel {k_body, k_capsule}` and its tokens; `config/game_config_fields.cpp` (`{"body", "capsule"}`); `tools/scene_viewer/scene_script.cpp` (`--suit-model`).
- `render/entity_effects.cpp` `addSuitBody`: per part of `posedBodyPartPoses`, a primitive in `bodyPartTone`.
- `animation/body_pose.hpp`: `BodyPartPose`, `bodyPartPosesOn(state, pose)` (each part placed on `bodyPartBones(kind, side).bone`).
- `render/debris.hpp`: `DebrisPiece {part, velocity, spin, ...}`, `stepDebris` turns the part rigidly.
- `unbound/modelling/suit/`: `BodyPart` (shape, `a`, `b`, `radius`, `half_extents`, taper), `suitBody`, `suitSkeleton`, `bodyPartBones`.
- `render/entity_visual_tuning.hpp`: `bodyPartTone`, `k_arm_darken_scale`.
- STATUS.md sections "PLAN-suit-body-model", "PLAN-add-glow". ISSUES.md: nothing closed.

## Design

### Tones

`MeshTone`: `k_primary` (0), `k_secondary` (1), `k_undersuit` (2), `k_emissive` (3). A vertex carries one.
A draw carries a palette of four straight-alpha colours and the fragment's colour is `palette[tone]`.
For a suit drawn with `body_color` and `effect_color`: primary `body_color`; secondary `effect_color`; undersuit `body_color` with its RGB scaled by `k_undersuit_tone_scale`; emissive `effect_color`. This mapping lives in exactly one function, `suitMeshPalette(body_color, effect_color)` in `render/entity_visual_tuning.hpp`, and every suit mesh draw (body, first-person arms, debris) calls it: the colour model the developer stated on 2026-09-30 (see "Out of scope / follow-ups") will replace this one function.
The emissive term of PLAN-add-glow is weighted per tone: `emissive = hue(palette[tone]) * glow.x * tone_glow[tone] * rim_weight`.

Every existing draw (primitives, shells, trails, zones) uses vertices of tone 0, a palette of four copies of its one colour and `tone_glow = (1, 1, 1, 1)`, so its pixels do not change.
A suit mesh draw uses `tone_glow = (0, 0, 0, 1)` and `glow.x = glowForAlpha(k_glow_suit_seam, 1)`: only emissive-tone faces glow.

### Vertex and uniforms

- `EntityVertex {float position[3]; float normal[3]; std::uint32_t tone;}` (28 bytes), in a new leaf `render/entity_vertex.hpp` with `MeshTone` and `EntityMeshData {vertices, indices}`.
- The entity pipelines take a third vertex attribute (location 2, 32-bit unsigned integer). `entity.vert` passes it on as a `flat` integer; `entity.frag` indexes the palette with it (clamped to 0..3).
- `EntityFragUniforms` becomes `{float palette[16]; float glow[4]; float tone_glow[4];}` (96 bytes, std140: a `vec4[4]` and two `vec4`). `EntityVertUniforms` is unchanged.
- `spawn_zone_renderer.cpp` draws with the same shaders: it switches to `EntityVertex` (tone 0) and the new fragment layout in the same commit as the shader. Its pixels do not change.
- The primitives stay `TerrainVertex` in `primitives.hpp` (terrain shares that type); `EntityRenderer` converts them to `EntityVertex` with tone 0 when it fills its buffer.
- The `.spv` files are regenerated with `tools/shaders/recompile.sh` and committed; `recompile.sh --check` must pass.

### EntityRenderer

- The constructor takes `std::span<EntityMeshData const> extra_meshes` after the capsule dimensions and appends them to the shared buffers; extra mesh `i` is addressed by index `i`.
- `addRigidMesh(mesh_index, origin_mm, right, up, forward, palette, emissive_glow)`: an opaque draw of that mesh with the model matrix whose columns are `right`, `up`, `forward` (unit, orthogonal) and `origin_mm`, in the mesh convention below; the normal matrix is the model matrix. An index out of range is ignored. `addTranslucentRigidMesh` is its blended twin with one extra `alpha` that multiplies every palette alpha (the debris fade).

Mesh convention: local axes `(x, y, z) = (right, up, forward)` as `buildBoxMesh`, millimetres at true size, the origin on the bone's joint; counter-clockwise winding seen from outside.

### Meshes

`buildSuitMeshes(suit)` returns one `EntityMeshData` per entry of `suitBody(suit)`, same order, each in the local frame of the part's `bone` (`bodyPartBones(kind, side).bone`; the bone's rest axes are the body frame's, so local `right`, `forward`, `up` are the body frame's and the origin is that bone's rest joint).

Two builders:

- `buildLoft(rings, segments, tone)`: a closed, smooth-shaded tube through elliptical rings. A ring is a centre and two half-axis vectors, so a loft can run along any direction: down the rest direction of an arm or leg segment (from the part's `a` to its `b`, the ring planes perpendicular to it), up the torso, forward along the foot. Vertices are shared between neighbouring faces; normals are the normalised sum of the adjacent face normals; both ends are closed by a fan to the end ring's centre.
- `buildFacetedSolid(faces, tone per face)`: a convex solid from its planar polygon faces, every face with its own vertices and its own flat normal.

Per part kind, every vertex inside or on the part's primitive solid (the sphere, capsule, cylinder or box of `BodyPart`, the backpack's taper included), so every clearance promise written against the primitives still bounds the drawn body:

| Kind | Mesh | Tone |
|---|---|---|
| `k_head` | loft: an ovoid inscribed in the head sphere, slightly narrower at the chin | undersuit |
| `k_visor` | faceted box, the part's own | secondary |
| `k_neck` | loft, straight | undersuit |
| `k_chest` | loft of elliptical rings inscribed in the chest box: widest at the shoulders, narrower at its bottom | undersuit |
| `k_abdomen` | loft inscribed in the abdomen box: its top ring equal to the chest's bottom ring, narrowest at the waist, wider at the hips | undersuit |
| `k_backpack` | faceted trapezoid prism (the tapered box) | primary; its bottom face emissive-tone slots are left to the plate plan |
| `k_shoulder_joint`, `k_elbow_joint`, `k_wrist_joint`, `k_hip_joint`, `k_knee_joint` | loft: a sphere (rings on its axis) | undersuit |
| `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin` | loft of circular rings along the segment, the full part radius at the near joint tapering to `k_limb_taper` of it at the far joint | undersuit |
| `k_foot` | loft along local `forward`: a rounded boot inscribed in the foot box, flat sole | undersuit |

Limb lofts are circular on purpose: an arm bone's roll about its own axis is not anatomically defined yet (PLAN-skeleton-joint-tree), and a circular section looks the same at any roll.
A left part's mesh is the mirror image of its right twin's (x negated, winding restored).
Segment count `k_loft_segments` around and `k_loft_rings` along; every part stays under `k_suit_mesh_vertex_max` vertices.

### Posed frames

`BodyPartPose` gains `frame_origin`, `frame_right`, `frame_forward`, `frame_up`: the posed frame of the part's `bone`. `bodyPartPosesOn` fills them from `pose.bones[bones.bone]`.
`DebrisPiece` gains the same four fields, copied at spawn and moved and turned rigidly with the part by `stepDebris`.

### Drawing

`SuitModel` gains `k_mesh` (token `mesh`). In the 3D backend:
- at start-up the three suits' mesh sets are built once and handed to the `EntityRenderer`; a table maps (suit, part index) to a mesh index;
- `addSuitBody` with `k_mesh`: per part, `addRigidMesh(index, frame_origin, frame_right, frame_up, frame_forward, palette, glow)`; hands and the wrist laser box as in `k_body`;
- `addFirstPersonArms` with `k_mesh`: the elbow joint, forearm and wrist joint meshes, hands and laser box as before;
- `addDebris` with `k_mesh`: each piece's mesh at its frame, opaque or translucent by its alpha; the two palm pieces stay boxes;
- debris is spawned for `k_mesh` as for `k_body` (the capsule model still has none).
`k_body` and `k_capsule` draw exactly as before.

### Files and dependency direction

- New leaf `render/entity_vertex.hpp`, target `:entity_vertex` (no deps).
- New `render/suit_mesh.hpp` / `.cpp`, target `:suit_mesh` (no SDL; deps `:entity_vertex`, `//unbound/common:suit`, `//unbound/modelling:suit`, `//unbound/modelling:frame_offset`). New rule lines `render:suit_mesh -> common`, `-> modelling`, `-> render:entity_vertex`; `render:backend_3d -> render:suit_mesh`; `render:entity_renderer` (or the target that owns it) `-> render:entity_vertex`; `render:entity_shader_uniforms` stays dependency-free.
- `animation/body_pose.hpp`, `render/debris.*`: the frame fields.
- `render/suit_model.hpp`, `config/game_config_fields.cpp` (`{"body", "capsule", "mesh"}`), `tools/scene_viewer/scene_script.cpp`.
- No thread, wire or map change.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_undersuit_tone_scale` | 0.5 | `entity_visual_tuning.hpp` | engineering: dark, and still carrying the team hue until plates exist |
| `k_glow_suit_seam` | a `GlowLevel` equal to the visor's existing level | `glow_tuning.hpp` | engineering; no emissive face exists yet, so nothing glows in this plan |
| `k_loft_segments` | 12 | `suit_mesh.hpp` | engineering |
| `k_loft_rings` | 6 | same | engineering |
| `k_limb_taper` | 4/5 | same | engineering |
| `k_suit_mesh_vertex_max` | 400 | same | engineering: a body stays near 6 000 vertices |
| envelope tolerance | 0.5 mm | the mesh contract | engineering: float rounding of integer-mm solids |

### Public API sketch

```cpp
// src/unbound/render/entity_vertex.hpp

/// \brief Which palette entry a mesh vertex takes its colour from.
enum class MeshTone : std::uint32_t { k_primary = 0, k_secondary = 1, k_undersuit = 2, k_emissive = 3 };

/// \brief One entity mesh vertex: position (mm, model space), unit normal, tone (a `MeshTone`
///   value). 28 bytes, no padding (static_asserted).
struct EntityVertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::uint32_t tone = 0;
};

/// \brief A standalone entity mesh: triangle-list indices (3 per triangle), counter-clockwise
///   seen from outside.
struct EntityMeshData {
    std::vector<EntityVertex> vertices;
    std::vector<std::uint32_t> indices;
};
```

```cpp
// src/unbound/render/entity_shader_uniforms.hpp

/// \brief Mirrors `shaders/entity.frag`'s fragment uniform block byte-for-byte: `palette` (four
///   rgba colours, straight alpha, indexed by the vertex tone), `glow` (x: emissive peak before
///   alpha; yzw: the rim falloff, as before), `tone_glow` (the emissive weight of each tone).
///   The fragment colour is `palette[tone].rgb * light + hue(palette[tone]) * glow.x *
///   tone_glow[tone] * rim_weight`, alpha `palette[tone].a`. With four equal palette entries and
///   `tone_glow == (1, 1, 1, 1)` the output equals the one-colour shader's of before.
struct EntityFragUniforms {
    float palette[16];
    float glow[4];
    float tone_glow[4];
};
static_assert(sizeof(EntityFragUniforms) == 96);

/// \brief The fragment uniforms of a one-colour draw: four copies of `color`, `glow`, and
///   `tone_glow` all 1.
[[nodiscard]] constexpr EntityFragUniforms uniformColorFragUniforms(float const color[4],
                                                                    float const glow[4]);
```

```cpp
// src/unbound/render/entity_renderer.hpp  (additions)

    /// \brief As before, plus `extra_meshes`: appended to the shared buffers after the built-in
    ///   meshes; extra mesh `i` is drawn by `addRigidMesh(i, ...)`. An empty mesh is kept as an
    ///   empty range (its draws are ignored).
    EntityRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                   SDL_GPUTextureFormat depth_format,
                   std::array<CapsuleDims, k_suit_mesh_count> const& suit_capsules,
                   std::span<EntityMeshData const> extra_meshes = {});

    /// \brief Submits extra mesh `mesh_index` as an OPAQUE rigid draw: a mesh point `(x, y, z)`
    ///   lands on `origin_mm + right * x + up * y + forward * z`.
    /// \pre `right`, `up`, `forward` unit and mutually orthogonal (either handedness: a
    ///   left-handed basis mirrors the mesh and is drawn with its winding corrected, as
    ///   `addOrientedBox`).
    /// \detail Each fragment takes `palette[tone]` of its vertex; faces of tone `k_emissive` add
    ///   the emissive term at `emissive_glow`, the other tones none. `mesh_index` out of range or
    ///   an empty mesh draws nothing.
    void addRigidMesh(std::size_t mesh_index, Vec3 const& origin_mm, Vec3 const& right,
                      Vec3 const& up, Vec3 const& forward,
                      std::array<SDL_FColor, 4> const& palette, float emissive_glow = 0.0f);

    /// \brief `addRigidMesh`'s translucent twin: every palette alpha is multiplied by `alpha`; the
    ///   draw goes to the depth-sorted translucent pass. `alpha <= 0` draws nothing.
    void addTranslucentRigidMesh(std::size_t mesh_index, Vec3 const& origin_mm, Vec3 const& right,
                                 Vec3 const& up, Vec3 const& forward,
                                 std::array<SDL_FColor, 4> const& palette, float alpha,
                                 float emissive_glow = 0.0f);
```

```cpp
// src/unbound/render/suit_mesh.hpp

/// \brief One elliptical cross-section of a loft: its centre and its two half axes as vectors
///   (mm, model space). The ring's points are `center + axis_a cos t + axis_b sin t`.
struct LoftRing {
    std::array<float, 3> center{};
    std::array<float, 3> axis_a{};
    std::array<float, 3> axis_b{};
};

/// \brief A closed, smooth-shaded tube through `rings` in order, `segments` points per ring, both
///   ends closed by a fan to the end ring's centre, every vertex of tone `tone`.
/// \pre `rings.size() >= 2`; `segments >= 3`; every ring's axes non-zero and not parallel;
///   consecutive ring centres distinct; the rings wind the same way about the tube's axis.
///   Returns an empty mesh otherwise where that can be checked (sizes, zero axes).
/// \detail `vertices = rings.size() * segments + 2`; `triangles = 2 * segments * (rings.size() -
///   1) + 2 * segments`. Neighbouring faces share their vertices; a vertex normal is the
///   normalised sum of the normals of the faces around it. The mesh is closed (every edge is
///   shared by exactly two triangles) and wound counter-clockwise seen from outside.
[[nodiscard]] EntityMeshData buildLoft(std::span<LoftRing const> rings, int segments,
                                       MeshTone tone);

/// \brief One planar, convex face of a faceted solid: its corners in order, counter-clockwise
///   seen from outside, and its tone.
struct FacetedFace {
    std::vector<std::array<float, 3>> corners;
    MeshTone tone = MeshTone::k_primary;
};

/// \brief A hard-edged mesh of `faces`: every face has its own vertices, all with the face's
///   flat normal and tone, fanned from its first corner.
/// \pre every face has at least 3 corners, planar and convex. A face with fewer than 3 corners is
///   skipped.
/// \detail A face of `n` corners gives `n` vertices and `n - 2` triangles. When the faces enclose
///   a solid the mesh is closed in the sense that every geometric edge has two faces.
[[nodiscard]] EntityMeshData buildFacetedSolid(std::span<FacetedFace const> faces);

/// \brief The most vertices one body part's mesh may have.
inline constexpr std::size_t k_suit_mesh_vertex_max = 400;

/// \brief One mesh per part of `suitBody(suit)`, in its order, each in the rest frame of the
///   part's bone (`bodyPartBones(kind, side).bone`): local `(x, y, z) = (right, up, forward)` of
///   the body frame, origin on `suitSkeleton(suit).joint[bone]`, millimetres.
/// \pre `suit` valid.
/// \detail For every part:
///   - not empty, at most `k_suit_mesh_vertex_max` vertices, unit normals, every tone a
///     `MeshTone` value, counter-clockwise seen from outside (positive enclosed volume);
///   - every vertex, moved back into the body frame by adding the bone's rest joint, lies inside
///     or within 0.5 mm of the part's primitive solid (sphere; capsule; cylinder; box; the
///     backpack's box narrowed at each height to `backpackHalfRightAt`);
///   - `k_visor` and `k_backpack` are faceted (each triangle's three vertex normals equal its
///     face normal) with tone `k_secondary` and `k_primary`; every other part is a loft (closed,
///     shared vertices) of tone `k_undersuit`;
///   - a limb segment's (`k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`) cross-sections are
///     circles about the segment `a`-`b`, so the mesh is unchanged by any rotation about that
///     segment;
///   - a left part's mesh is its right twin's mirrored in `x`.
///   The chest's lowest ring and the abdomen's highest ring coincide in the body frame.
///   Deterministic: two calls give identical meshes.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildSuitMeshes(suit::SuitType suit);
```

```cpp
// src/unbound/animation/body_pose.hpp  (BodyPartPose, added fields)

    /// The posed frame of the part's bone (`bodyPartBones(kind, side).bone`): its joint and its
    /// unit, orthogonal axes. A part's mesh is rigid in this frame.
    Vec3<Length> frame_origin{};
    Vec3<double> frame_right{};
    Vec3<double> frame_forward{};
    Vec3<double> frame_up{};
```

`DebrisPiece` gains the same four fields (as `Vec3<double>` in mm and unit axes), with the sentence in `spawnDebris`: "the frame is the part's `frame_*`" and in `stepDebris`: "the frame's origin moves and its axes turn with the part".

`SuitModel` gains `k_mesh`, token `mesh`: "every suit's body parts draw their generated meshes (3D backend); the 2D backend draws `k_body`."

## Acceptance criteria

Each holds for the light, the medium and the heavy suit and at 1280x720 and 1920x1080.

1. With `suit_model` `body` or `capsule`, and for every non-suit draw (projectiles, shells, trails, the ski dish, spawn zones, deployables, weapons, arms), pictures equal the pictures before this plan.
2. `tools/shaders/recompile.sh --check` passes; `sizeof(EntityFragUniforms) == 96`; `entity_renderer.cpp` and `spawn_zone_renderer.cpp` both push the new layout.
3. `buildSuitMeshes(suit)` satisfies every clause of its Doxygen for all 26 parts.
4. With `suit_model = mesh` the body is drawn from 26 meshes, one draw each, rigid on its bone in every pose the animation plans produce (standing, looking up and down, leaning, crouching, walking, every arm hold).
5. The undersuit is the darkened body colour, the backpack the body colour, the visor the effect colour.
6. First person with `mesh` shows the forearm, wrist and hand attached; debris with `mesh` shows the same parts the body had.
7. The 2D view with `mesh` equals the 2D view with `body`.
8. `suit_model = mesh` parses in the config, the settings UI and `--suit-model mesh`; the default is still `body`.
9. Nothing under `src/unbound/physics/` or `unbound/` is modified; `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` pass; `scripts/dependency_rules.txt` gains exactly the listed edges.
10. Pictures: front, side and back of each suit with `mesh`, standing; one mid-stride, one looking straight up, one first-person with a small gun; one death at 200 ms. The figure reads as a body (no gaps at shoulders, elbows, hips, knees in any of them; the torso one continuous form from shoulders to hips).

## Test contract

Relations only.

- `buildLoft` (`//src/unbound/render:suit_mesh_test`): the vertex and triangle counts; closed (every edge in exactly two triangles); outward winding (positive volume; each triangle's geometric normal agrees in sign with its vertices' normals); unit normals; a straight circular loft's side normals are radial; every vertex has the given tone; classes: two rings, many rings, a tapering tube, an elliptical tube; the documented empty results (too few rings, too few segments, a zero axis).
- `buildFacetedSolid`: per-face vertex and triangle counts; flat normals equal to the face's; tones per face; a box from six faces is closed and outward; a face with fewer than three corners is skipped.
- `buildSuitMeshes`: criterion 3 clause by clause, per suit and part, reading `suitBody`, `suitSkeleton` and `bodyPartBones` for the envelope; determinism.
- `uniformColorFragUniforms`: four equal palette entries, `tone_glow` all 1, `glow` copied; constant-expression use.
- `bodyPartPosesOn`: the frame fields equal the part's bone's frame, on the rest pose and on a moved pose; every existing field unchanged.
- `spawnDebris` / `stepDebris`: a piece's frame starts as the part's and afterwards keeps its position and orientation relative to the part (the part's centre expressed in the frame is constant; the axes stay orthonormal).
- `SuitModel` tokens, config field, scene script flag: `mesh` parses and round-trips; an unknown word is still rejected with the existing error text.
- `EntityRenderer::addRigidMesh` and the shader are GPU code: not unit-tested. Criteria 1, 4, 5 and 10 cover them by pictures, and `recompile.sh --check` by the merge gate.
- Smoke scenario: for each suit, `buildSuitMeshes` once and a world from `testing/map_fixtures.hpp` stepped through `stepWorld` (in `tests/render_sim/`): at every tick each of the 26 posed parts has an orthonormal frame, and the part's mesh vertices transformed by that frame lie inside or within 0.5 mm of the posed part's primitive (the part's `a`, `b`, `radius`, `box`), for the limb segments within 2 mm (a solved arm's segment may differ from its rest length by that much).
- Must not be tested: vertex counts as literals other than through the documented closed forms and the maximum, ring positions, the taper value, colours, picture content.

## Playtest steps

1. Set `suit_model = mesh` in the graphics settings. Third person (Z), each suit: a dark, smooth figure with a hard-edged pack and visor, thicker at the shoulders and hips than at the waist, limbs tapering toward wrists and ankles.
   - Wrong: a gap or a step at a joint; a limb that twists visibly while it moves; a part lit from the wrong side (inside-out); the pack or visor in the undersuit's dark tone.
2. Move through everything the animation plans added (look up and down, fly, ski, walk, switch guns, reload): the meshes follow exactly as the boxes did.
3. Tell friend from foe at 50 m with `mesh`: note whether the darker body makes that harder than with `body`.
4. First person: forearms and hands as expected.
5. Kill a bot: the pieces are the body's own parts.
6. Switch `suit_model` between `capsule`, `body` and `mesh` while playing; each switches at once, and `body` and `capsule` look exactly as they did.
7. Spawn zones, projectiles, explosions, shield shells, the ski dish: unchanged.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit.

1. `entity_vertex.hpp`; `EntityFragUniforms` and `uniformColorFragUniforms`; both shaders and their `.spv`; `EntityRenderer` (vertex conversion, the third attribute, the new uniform push) and `spawn_zone_renderer.cpp`, together. Pictures must be unchanged after this step alone.
2. `EntityRenderer`: `extra_meshes`, `addRigidMesh`, `addTranslucentRigidMesh`.
3. `suit_mesh.hpp` / `.cpp` with both builders and `buildSuitMeshes`; tests.
4. `BodyPartPose` frames; `DebrisPiece` frames.
5. `SuitModel::k_mesh`, config, scene viewer; the 3D backend's mesh table, `addSuitBody`, `addFirstPersonArms`, `addDebris` in mesh mode.
6. Gates; pictures.

Steps 3 and 4 are independent of 1 and 2. Step 1 cannot be split: the shader, its two users and the vertex layout must change together.
Not parallel with any plan that edits the entity shaders, `entity_renderer.*`, `spawn_zone_renderer.cpp` or `render/entity_effects.*`.
The art critic judges criterion 10's pictures after the reviewer.

Orchestrator write-back: MAP.md (`render`: `:entity_vertex`, `:suit_mesh`, the new uniform layout), STATUS.md, PLAYTEST.md (the seven steps), KEYS.md unchanged.

## Out of scope / follow-ups

- Next: Deep plates for the light and the medium (thruster plates and breastplate on the light; chevron chest, hexagonal limb plates, the faceted helmet with its optic cluster and the spine-ridge pack on the medium), faceted, in the primary tone with emissive slits; it flips the default `suit_model` to `mesh`. It must first define the roll of the arm and leg bones (elbow and knee hinge axes), because plates are not rotation-symmetric.
- Then the heavy's bolted-on outer shell.
- Gauntlets, boots, weapon and robotic-arm meshes; thruster nozzles in the secondary tone.
- The colour model (developer, 2026-09-30): "the 2 main tones will be fixed per team (gray vs blue) and the player color selection will be the color of the emissives (visor, some body glow and shield) and effect color (for jets, ski-effect, laser). There will be an option to force team colors per side though, to also have the same effects etc. cross the board for better differentiability." Until `docs/backlog/NEXT--4--add-advanced-customizable-color-handling.md` is planned, `suitMeshPalette` maps the two colours the shell resolves today; the colour plan changes that function and what the shell passes, nothing in the meshes.
- Lighting (lower ambient, specular, rim), a contact shadow, instancing: the rendering plan the developer put "some way down the road".
- The direction noted on 2026-09-30 stands: the ego view and firing position are expected to follow the state in a later batch; nothing here depends on them staying fixed.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (the new edges are listed; `:suit_mesh` reaches `modelling` and `common` only).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes; render code stays untyped).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
