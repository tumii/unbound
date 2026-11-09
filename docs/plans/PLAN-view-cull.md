# PLAN-view-cull: skip rigid-mesh draws outside the view

Status: ready
Pair: low
Backlog source: docs/backlog/MAJOR3-render-mesh-lod.md (piece "A. Skip draws outside the view"; pieces B and C are follow-up plans, see Scope)
Concept sources: none. Render-side engineering only; no `guidance/` row and no `guidance/deviation-*.md` or `under-playtest-*.md` touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The 3D entity pass stops submitting suit, hand, arm, pod, flag and debris meshes that lie wholly outside the camera's view volume. A mesh suit is 68k to 209k triangles and every one is vertex-shaded each frame wherever the agent stands; with a 90° horizontal view about three quarters of the agents around a camera are off screen (probe below). The picture does not change.

Backlog quote: "At upload, store a bounding sphere per `MeshRange` / `RigidMeshRanges`. In `addRigidDraw` […] test the transformed sphere against the six planes of `m_view_proj`, and drop the draw if it is outside. No visual change."

## Scope

- In:
  - A pure leaf `render/view_cull.hpp`: a mesh's bounding sphere, the six view-volume planes of a view-projection matrix, a placed sphere, and the sphere-outside test.
  - `EntityRenderer` keeps one bounding sphere per extra (rigid) mesh, takes the planes in `begin()`, and `addRigidMesh` / `addTranslucentRigidMesh` record nothing for a mesh whose sphere is outside.
- Out (non-goals and follow-ups; do not build any of these here):
  - Primitive draws (`addCapsule`, `addSphere`, `addOrientedBox`, cones, cylinders, dishes, hemispheres): unchanged. They are unit meshes of a few hundred triangles with non-uniform scale and a per-ring shader radius; the gain is draw-call count only and is unmeasured. Follow-up if a profile shows `render.world` CPU time in them.
  - Detail levels (backlog piece B, two plans: generation, then selection) and load scaling (piece C). They wait for the measurement in playtest step P-PERF-09 below; the developer has not run it yet. The open decisions of the backlog draft (meshoptimizer dependency, pixel thresholds, C with B, closing 26-11-01-08) stay open there.
  - Terrain chunk culling (`docs/issues/low-26-07-19-01-terrain-mesh-render-polish.md` item (a)): other renderer, stays in that issue.
  - Distance culling, occlusion culling, any statistic or HUD readout of culled draws.
  - `docs/issues/high-26-11-01-08-core-head-triangle-count.md` stays open: its done-condition is a measured frame budget, which this plan does not establish. Add no code link to it.

## Current state

Read for this plan at `f78b4b4`:

- `src/unbound/render/entity_renderer.hpp` / `.cpp`, target `//src/unbound/render:entity_renderer`, namespace `unbound::render3d`.
  - The constructor appends each `extra_meshes[i]` (`EntityMeshData`, `render/entity_vertex.hpp`: `vertices` of `EntityVertex` with `std::array<float, 3> position`, model-space mm) to the shared buffers and stores `RigidMeshRanges{outward, reversed}` in `m_rigid_meshes` (`entity_renderer.cpp` lines 229 to 245). No bound is kept.
  - `begin(view_proj, camera_pos_mm, camera_forward, emissive)` stores `m_view_proj` and clears the four draw lists. It is called once per frame, from `renderer3d_impl.cpp` line 1402, with the one view-projection matrix of the frame; there is one render pass and no second view.
  - `addRigidDraw` (private, `entity_renderer.cpp` line 773) returns early for an out-of-range index or an empty mesh, builds `basisModel(right, up, forward, origin_mm)` (the three vectors as columns, `origin_mm` as translation, no scale of its own) and calls `addDraw`. `addRigidMesh` and `addTranslucentRigidMesh` are its only callers.
  - `shaders/entity.vert` moves a rigid vertex only by `mvp` (`radius_range` is `{1, 1}` for every rigid draw), so a mesh's drawn extent is exactly its vertices under the model matrix.
  - The draw lists are private and read only by `render()`; nothing outside the class sees them. Glow is a screen-space bloom over the scene target, and the contact shadow is a separate cylinder primitive, so a dropped off-screen draw has no on-screen effect.
  - `EntityRenderer` needs a GPU device and has no headless test (`docs/issues/low-26-09-03-00-entity-renderer-test-seam.md`), so the logic of this plan lives in the pure leaf.
- Callers of the two rigid adds: `render/entity_effects.cpp` (suit parts, hands, arms, pods, helmet optics, debris pieces: 8 call sites) and `renderer3d_impl.cpp` line 1497 (flag pole). All pass posed bone frames or unit axes.
- `src/unbound/render/camera3d.hpp` / `.cpp`, target `:camera3d` (pure, std only): `Mat4` is column-major with `at(row, col)`, column vectors, `clip = projection * view * point`; depth is 0 (near) to 1 (far); no y-flip; `projectionMatrix` has a perspective and an orthographic branch (the map-select camera); `worldToScreen` gives pixel and view depth.
- STATUS "Rendering 3D" has no culling bullet. MAP lists `entity_renderer` under `:backend_3d`.

Probe `generated/probe/view-cull-1/` (BASE `f78b4b429a29652ac6894fa330542edc8bb726c4`, no prober fixes, all sanity lines reproduced: the default camera's centre ray lands on (640, 360) at 1280x720; CORE heavy 208,624 and MERC light 75,912 triangles as in the backlog table):

- The plane rule of the Design section classified 400,000 random points per camera exactly as `worldToScreen` (pixel inside the viewport and depth within near..far) for six cameras: four perspective (level, pitched, rolled with a 0.3 rad zoom FOV, near-vertical with a 1.9 rad FOV at 4:3) and two orthographic (top-down, and tilted with roll at 21:9). Disagreements: 0 in every row.
- A sphere reported outside by those planes never contained a visible sample point: 0 violations in 20,000 spheres per camera.
- Bounding sphere by AABB centre and farthest vertex, over base, armour and shell of every part of the 9 suit and faction combinations: largest radius 413.3 mm (MERC heavy backpack), largest centre offset from the part's frame origin 438.8 mm (CORE heavy). Every part sphere is part-sized, so the sphere is tight enough.
- With the largest radius and a 90° horizontal FOV at 16:9, 74.5 % of spheres placed at random bearings 5 to 100 m around the camera are outside.

## Design

One module (`src/unbound/render`), one new leaf, one edited class. No sim, wire, config, key, shader or thread change: `EntityRenderer` is used on the main thread only, as today.

- New files `src/unbound/render/view_cull.hpp` and `view_cull.cpp`, target `//src/unbound/render:view_cull`, `visibility = ["//visibility:public"]`, deps `:camera3d` and `:entity_vertex`. Namespace `unbound::render3d`. Pure: std only, no SDL, no mp-units.
- New edge `render:entity_renderer -> render:view_cull` (inside the render package; no rule in `scripts/dependency_rules.txt` changes).
- Plane rule (probe-confirmed). With `r0..r3` the rows of `view_proj` (`r_i = (at(i,0), at(i,1), at(i,2), at(i,3))`), the raw planes are, in this order: left `r3 + r0`, right `r3 - r0`, bottom `r3 + r1`, top `r3 - r1`, near `r2`, far `r3 - r2`. Each raw plane `(a, b, c, d)` is divided by `sqrt(a² + b² + c²)`; when that length is not above 0 the plane becomes normal `(0, 0, 0)`, offset `1`, which rejects nothing. A point `p` is on the inner side of a plane when `dot(normal, p) + offset >= 0`. The near plane is `r2` alone because clip depth starts at 0.
- Sphere of a mesh: centre is the centre of the axis-aligned box of the vertex positions, radius the largest distance from that centre to a vertex, both computed in double from the float positions.
- Placed sphere: centre `origin + right * c.x + up * c.y + forward * c.z`, radius `r * max(|right|, |up|, |forward|)`. For mutually orthogonal axes this bounds the placed mesh for either handedness and for any axis lengths, so a non-unit basis cannot cause a wrong cull.
- `EntityRenderer`:
  - `RigidMeshRanges` gains `BoundingSphere bound`, set in the constructor from `meshBoundingSphere(mesh)` of the same `extra_meshes` entry.
  - New member `ViewFrustum m_frustum{}` (default: rejects nothing), set in `begin()` to `viewFrustum(view_proj)`.
  - `addRigidDraw`, after its two existing early returns: `BoundingSphere const placed = placedSphere(ranges.bound, origin_mm, right, up, forward);` then `if (sphereOutside(m_frustum, placed.center_mm, placed.radius_mm + k_rigid_cull_slack_mm)) return;`.
  - `k_rigid_cull_slack_mm = 1.0` in the anonymous namespace of `entity_renderer.cpp`: an engineering choice that covers the float32 narrowing of `mvp` and of the vertices (below 0.1 mm at 1 km from the origin), so the double-precision test never drops a triangle the GPU would have rasterised.
  - Translucent rigid draws are culled by the same call; the depth sort only sees fewer entries.
- Doxygen to update in `entity_renderer.hpp` (present tense, no history): the class comment gains one paragraph stating that rigid-mesh draws wholly outside the view volume of `begin()`'s `view_proj` are not recorded and that every other add* records always; `begin()`'s `\brief` names the view volume; `addRigidMesh`'s `\detail` and `addRigidDraw`'s `\brief` name the rule ("draws nothing when the mesh's bounding sphere on this basis, grown by 1 mm, is outside the view volume of `begin()`").

### Public API sketch

`src/unbound/render/view_cull.hpp`:

```cpp
/// \brief A sphere that contains a set of points: centre and radius in millimetres.
struct BoundingSphere {
    Vec3 center_mm{};
    double radius_mm = 0.0;
};

/// \brief One bounding plane of a view volume: a point `p` (world mm) is on its inner side when
///   `dot(normal, p) + offset >= 0`. `normal` is unit, or zero for a plane that rejects nothing.
struct FrustumPlane {
    Vec3 normal{};
    double offset = 0.0;
};

/// \brief The six planes of a view volume in the order left, right, bottom, top, near, far.
///   A default-constructed one rejects nothing.
struct ViewFrustum {
    std::array<FrustumPlane, 6> planes{};
};

/// \brief The bounding sphere of `mesh`'s vertex positions, in the mesh's own space.
/// \detail The centre is the centre of the axis-aligned box of the positions and the radius the
///   largest distance from it to a position, so every vertex lies within `radius_mm` of
///   `center_mm` (up to rounding of the last bit) and at least one vertex lies on the sphere. The
///   indices are not read: a vertex no triangle uses still counts. A mesh without vertices gives
///   the default sphere (centre zero, radius 0); a mesh of one vertex gives that vertex and
///   radius 0.
[[nodiscard]] BoundingSphere meshBoundingSphere(EntityMeshData const& mesh);

/// \brief The view volume of `view_proj` (`projectionMatrix(camera, aspect) * viewMatrix(camera)`
///   of render/camera3d.hpp, perspective or orthographic) as six inward planes in world space.
/// \detail A world point is on the inner side of all six planes exactly when it projects inside
///   the viewport and its view depth is within `near_mm..far_mm`: the same points for which
///   `worldToScreen` gives a pixel within `[0, w] x [0, h]`, not `behind`, at a `depth` in that
///   range. With `r0..r3` the rows of `view_proj`, the planes are `r3 + r0`, `r3 - r0`, `r3 + r1`,
///   `r3 - r1`, `r2`, `r3 - r2` in the order of `ViewFrustum`, each scaled to a unit normal (clip
///   depth runs from 0, so the near plane is `r2` alone). A plane whose normal has no length (a
///   degenerate matrix, e.g. all zero) becomes normal zero with offset 1 and rejects nothing.
///   `Mat4::identity()` gives the cube `-1 <= x, y <= 1`, `0 <= z <= 1`.
[[nodiscard]] ViewFrustum viewFrustum(Mat4 const& view_proj);

/// \brief `mesh_sphere` (in a mesh's own space) placed as `EntityRenderer::addRigidMesh` places
///   the mesh: a mesh point `(x, y, z)` lands on `origin_mm + right * x + up * y + forward * z`.
/// \pre `right`, `up`, `forward` mutually orthogonal. Any lengths and either handedness.
/// \detail The centre is the placed centre; the radius is `mesh_sphere.radius_mm` times the
///   longest of the three axes, so the result contains every placed point of the mesh sphere. For
///   unit axes the radius is unchanged. Axes that are not orthogonal give a sphere that may not
///   contain the placed mesh (not checked).
[[nodiscard]] BoundingSphere placedSphere(BoundingSphere const& mesh_sphere, Vec3 const& origin_mm,
                                          Vec3 const& right, Vec3 const& up, Vec3 const& forward);

/// \brief Whether the sphere of `radius_mm` about `center_mm` lies wholly on the outer side of at
///   least one plane of `frustum`: `dot(normal, center_mm) + offset < -radius_mm` for some plane.
/// \detail Conservative: true only when no point of the sphere is inside the view volume; false
///   for every sphere that touches or crosses it, and also for some spheres near an edge or
///   corner of the volume that miss it (they are outside no single plane). A sphere that exactly
///   touches a plane from outside (`== -radius_mm`) is not outside. A `radius_mm` below 0 counts
///   as 0, which makes this a point test. A NaN in `center_mm` or `radius_mm` gives false. A
///   default-constructed `frustum` gives false for every sphere.
[[nodiscard]] bool sphereOutside(ViewFrustum const& frustum, Vec3 const& center_mm,
                                 double radius_mm);
```

`src/unbound/render/entity_renderer.hpp` (signatures unchanged; contract added):

```cpp
/// \brief Starts a frame: stores the view-projection matrix [...existing text...] and takes the
///   view volume of `view_proj` (`viewFrustum`, render/view_cull.hpp) for the rigid-mesh adds.
void begin(Mat4 const& view_proj, Vec3 const& camera_pos_mm, Vec3 const& camera_forward,
           bool emissive = true);

/// \brief [...existing text...]
/// \detail [...existing text...] Draws nothing when the mesh's bounding sphere
///   (`meshBoundingSphere`) placed on this basis (`placedSphere`) and grown by 1 mm is outside
///   the view volume of the last `begin()` (`sphereOutside`); before the first `begin()` nothing
///   is outside.
void addRigidMesh(std::size_t mesh_index, Vec3 const& origin_mm, Vec3 const& right, Vec3 const& up,
                  Vec3 const& forward, std::array<SDL_FColor, 4> const& palette,
                  float emissive_glow = 0.0f, SkinPattern skin = SkinPattern::k_none);
```

`addTranslucentRigidMesh` keeps "otherwise as `addRigidMesh`", which now includes the rule.

### Blast radius

Counted with `bazel query 'rdeps(//..., <target>)' | wc -l`; the tree has 1279 targets.

| header | target | dependents |
|---|---|---|
| `render/view_cull.hpp` (new) | `//src/unbound/render:view_cull` | 0 before this plan; afterwards `entity_renderer` and its 24 |
| `render/entity_renderer.hpp` (private members and comments) | `//src/unbound/render:entity_renderer` | 24 |
| `render/camera3d.hpp` (read only, 48 dependents) and `render/entity_vertex.hpp` (read only, 63) | | not edited |

No header the whole tree includes is touched. Expected size: 5 coder files (`view_cull.hpp`, `view_cull.cpp`, `BUILD.bazel`, `entity_renderer.hpp`, `entity_renderer.cpp`) plus the tester's `view_cull_test.cc`; one module; about 30 coder turns.

### Derived data

None. Checked: no sim or state change (kernel hash and snapshot version stay), no shader edit (no `.spv` to recompile), no config key, no map or hold-table input, no body or placement number. The orchestrator adds the `view_cull` leaf to MAP's render section and one sentence to STATUS "Rendering 3D" when the plan lands.

## Acceptance criteria

- `src/unbound/render/view_cull.hpp` declares `BoundingSphere`, `FrustumPlane`, `ViewFrustum`, `meshBoundingSphere`, `viewFrustum`, `placedSphere` and `sphereOutside` with the Doxygen of the API sketch, and includes nothing beyond the standard library, `camera3d.hpp` and `entity_vertex.hpp`.
- `//src/unbound/render:view_cull` has exactly the deps `:camera3d` and `:entity_vertex`; `:entity_renderer` lists `:view_cull`.
- In `entity_renderer.cpp` the constructor sets one bound per `extra_meshes` entry from `meshBoundingSphere`, `begin()` sets `m_frustum` from its `view_proj` argument, and `addRigidDraw` returns before `addDraw` when `sphereOutside` holds for the placed sphere grown by `k_rigid_cull_slack_mm`. These are the only behavioural edits to the class; no other add* and not `render()` change.
- `EntityRenderer`'s public signatures are unchanged (no caller in `entity_effects.cpp` or `renderer3d_impl.cpp` is edited).
- The rule holds for every suit and faction and for every rigid mesh kind (suit parts, hands, arms, mannequin, pods, flags, debris) because the bound is computed from each uploaded mesh; no per-suit constant exists in the diff.
- `bazel test //src/unbound/render:all //tools/scene_viewer:scene_viewer_smoke_test` passes, and the merge gates of CLAUDE.md (`unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check`) pass.
- Shots of `tools/scene_viewer/scenes/body_a_three_suits.sh` and `tools/scene_viewer/scenes/arm_b_railgun_fire_third_person.sh` taken on the branch show every part that the same shots on `main` show (the orchestrator runs both; the art-critic compares).
- New and edited comments describe the code as it is: no plan name, no "now", no "new".

## Test contract

The tester writes `src/unbound/render/view_cull_test.cc` (target `view_cull_test`, deps `:view_cull`, `:camera3d`, `:entity_vertex`, gtest) from `view_cull.hpp` and `camera3d.hpp` alone. `EntityRenderer` is not tested (it needs a GPU device).

`meshBoundingSphere`
- Classes: no vertices; one vertex; several vertices symmetric about a point; an asymmetric cloud far from the origin; a mesh with a vertex no index uses.
- Assert: every vertex within the radius of the centre (a tolerance of a few float ulps of the coordinates); at least one vertex at the radius; the centre equals the box centre; the documented results for the empty and one-vertex meshes; the unused vertex is contained.

`viewFrustum` with `sphereOutside` at radius 0 (point test)
- Cameras: perspective and orthographic `Camera3D`, each at a position away from the origin, with non-zero yaw and pitch, and one with roll; at least two aspect ratios.
- Relation to pin: for points sampled inside and outside the volume, the point is inside all planes exactly when `worldToScreen` gives a pixel within the viewport, not `behind`, with `depth` within `near_mm..far_mm`. Keep sample points at least 1 mm away from every plane (place them by construction, e.g. along `screenRay` at chosen depths, 1 mm inside and 1 mm outside the near and far depths, and a pixel inside and outside each viewport edge).
- Each of the six planes rejects a point beyond it that the other five accept (left, right, bottom, top, nearer than near, farther than far).
- `Mat4::identity()`: the documented cube. An all-zero matrix and a default `ViewFrustum`: nothing is outside.

`sphereOutside` with a radius
- For each plane: a sphere whose centre is `radius + 1` mm beyond the plane is outside; at `radius - 1` mm beyond it is not; a sphere wholly inside is not; a sphere that contains the whole near part of the volume (camera inside the sphere) is not.
- Negative radius behaves as radius 0. NaN centre or radius gives false.
- Conservative property over sampled spheres: whenever the result is true, no sampled point of the sphere is inside by the `worldToScreen` relation.

`placedSphere`
- Unit right-handed basis and its left-handed mirror: same radius, centre as documented.
- Axes of different lengths: the radius scales by the longest axis; every placed corner point `center ± radius * axis_direction` of the mesh sphere lies within the result.
- Non-orthogonal axes are a precondition violation with an unchecked result: do not test.

Smoke scenario (the path `EntityRenderer` runs): build a small `EntityMeshData`, take `meshBoundingSphere`, build `viewFrustum(projectionMatrix(cam, 16.0 / 9.0) * viewMatrix(cam))`, place the sphere with `placedSphere` on a unit basis in front of the camera, behind it, and beside it beyond the horizontal field of view at the same distance; `sphereOutside` is false for the first and true for the other two; repeat with the orthographic camera.

Must not be tested: the 1 mm slack constant, the literal components of any plane (only the classification they give), which of several valid spheres a tighter algorithm might return (only containment, the touching vertex and the box centre), the share of draws culled, anything inside `EntityRenderer`.

## Playtest steps

- P-REN-66 Nothing vanishes at the screen edge (`./play --host`, server cfg `game_mode = tdm`, `map_path = maps/skatepark.fpsmap`, graphics `suit_model = mesh`, 1280x720; chat `/force bot spawn 1 8 h` and `/force bot spawn 2 8 h`):
  - Turn slowly so agents leave across the left, right, top and bottom edges, at about 2 m and at about 30 m; repeat at the narrowest FOV and in third person; look down at your own body in first person; watch a planted flag and a dying agent's debris cross an edge; open the top-down map select with agents near its border; fly the spectator camera through a group.
  - Correct: every limb, backpack, pod, hand, flag and debris piece stays drawn until the last of it has left the picture, and is there again in the first frame it re-enters.
  - Wrong: a part disappears or pops in while some of it is still on screen, most likely the backpack or a leg at 2 m, or anything in the map select.
  - Over-corrected: not applicable to the picture; that culling does anything is step P-PERF-09.
- P-PERF-09 Mesh cost and culling, measured (the backlog's "Measure first"; target machine, 1920x1080, same server cfg as P-REN-66; chat `/force bot spawn 1 16 h`; F3 Profile window):
  - Note the `main` frame time and `render.acquire` in three cases: `suit_model = mesh` facing the 16 CORE heavies at about 10 m; the same with your back to all of them; `suit_model = body` facing them. Repeat the three with `/force bot spawn 2 16 h` (DEEP, a light head) after a restart.
  - Correct for this plan: with your back to the group, the mesh figures are close to the body figures.
  - Wrong: back-turned and facing figures are the same while facing is over the 16.7 ms budget.
  - Report all figures. If facing the CORE group holds the budget, detail levels (backlog pieces B and C) are good practice only; if not, B is the next plan.

## Sequencing

Each step builds on its own (`bazel build //src/unbound/render:all`). No step touches a file of another open plan (none in `docs/plans/` names `entity_renderer` or `view_cull`), so this plan can run beside any of them.

1. Add `view_cull.hpp` and `view_cull.cpp` with the declarations and Doxygen of the API sketch and their implementations, and the `cc_library` `view_cull` in `src/unbound/render/BUILD.bazel` (place it next to `camera3d`; deps `:camera3d`, `:entity_vertex`). Commit.
2. In `BUILD.bazel` add `:view_cull` to `entity_renderer`'s deps. In `entity_renderer.hpp` include `view_cull.hpp`, add `BoundingSphere bound` to `RigidMeshRanges` and `ViewFrustum m_frustum{}` to the per-frame state. In `entity_renderer.cpp` add `k_rigid_cull_slack_mm`, set the bound in the constructor's `extra_meshes` loop, set `m_frustum` in `begin()`, and add the early return in `addRigidDraw` as written in Design. Update the class comment and the Doxygen of `begin`, `addRigidMesh` and `addRigidDraw`. Commit.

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
