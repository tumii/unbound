# PLAN-seat-carry: the glutes follow the thighs

Status: ready
Pair: normal
Backlog source: none; the developer's request in the planning session: "buttox not attached to feet for female models (screenshot_20261220_223858) => shall move correctly with them." Developer decisions (2026-12-21): fix by blending on the GPU (not by cutting the cheeks into their own pieces); the male seat gets the same fix.
Concept sources: none (drawn only; no `guidance/` row covers the body mesh). `docs/background/` is unaffected.
Owner of the plan: planner + developer.

## Goal

Every mesh suit's glutes are part of the rigid pelvis mesh, so when a thigh swings (flight lean, legs trailing back, ski crouch, stride) the cheeks keep their rest place and hang loose behind the moving legs (screenshot `screenshots/screenshot_20261220_223858.png`, female medium MERC, legs trailing in flight). This plan lets each pelvis vertex near a glute follow its thigh by a baked weight, blended in the entity vertex shader. The cheeks then stay on the legs in every pose, on both genders, in mesh and mannequin models, and the rest pose stays exactly as it is.

## Scope

- In:
  - Tone bits 8-16 of `EntityVertex::tone` carry a blend weight and a side (`render/entity_vertex.hpp`).
  - A blended rigid draw in `EntityRenderer`, opaque and translucent. Its weighted vertices are placed at `(1 - w) · pelvis frame + w · carry frame` in `shaders/entity.vert`, with two carry frames (right and left thigh) per draw.
  - The seat-carry weight rule and the posed carry frames (`render/seat_carry.hpp`, new).
  - The weights baked into the `k_pelvis` base, armour and shell meshes of every suit, faction and gender, and into the male and female mannequins' `k_pelvis`, at upload (`render/suit_mesh_upload.cpp`).
  - The pelvis draws of the third-person body, the first-person body and the mannequin body pass the carry frames (`render/entity_effects.cpp`).
  - One scene script for the art critic.
- Out:
  - Any change to the glute forms, `buildSuitMeshes`, `anatomyBaseMeshes` or `buildMannequinMeshes` (the meshes they return stay byte-equal; only the upload bakes weights).
  - Blending any part other than `k_pelvis` (the abdomen, the hip tassets as separate parts, thighs, knees).
  - Dual-quaternion skinning or volume preservation. Linear blending thins a half-weighted band at large swings (see Design); that is accepted.
  - Debris and the info-page pictures: they draw the pelvis rigid (no carry frames), so the weights have no effect there.
  - The flame clearance and thruster tests: they work on rest meshes, which do not change.
  - Mesh LOD (`docs/plans/PLAN-mesh-lod.md`): a later coarser pelvis mesh is baked by the same `bakeSeatCarry`.

## Current state

Read for this plan at `7881554c1`:
- **Rigid part meshes.** `render/entity_effects.hpp` `suitMeshDraws` / `suitMeshDrawsOn` (`entity_effects.cpp:2041`) draw each part's base, armour and shell mesh on the part's posed bone frame (`BodyPartPose::frame_*`, `animation/body_pose.hpp:56`) through `addSuitMeshDraws` → `EntityRenderer::addRigidMesh` / `addTranslucentRigidMesh` (`entity_effects.cpp:224`). The mannequin (`suit_model = body`) draws each part with `addMannequinPart` (`entity_effects.cpp:272`) on the same frames, at three sites: whole body `:2416`, first-person arms `:2467`, first-person body `:2495`.
- **Mesh frame.** Every suit and mannequin mesh is in its bone's rest frame: local `(x, y, z) = (right, up, forward)` of the body frame, origin `suitSkeleton(suit).joint[bodyPartBones(kind, side).bone]` (`suit_mesh.hpp:260`, `mannequin_mesh.hpp:86`). The female body shares the skeleton (`female_body.hpp:171`). `joint[k_pelvis] = (0, 0, hip_up)` and `joint[k_right_thigh] = (hip_half_width, 0, hip_up)`; the left joints mirror the right ones (`unbound/modelling/suit/skeleton.hpp:180,196,205`).
- **Posed frames.** Every posed bone frame is orthonormal and right-handed within 1e-9. A leg at rest relative to the root has the root's axes exactly (`animation/skeleton_pose.hpp:95-115`).
- **Glutes.** Male: `seatForm(suit)` (`render/seat_form.hpp`), an ellipsoid "fixed to the pelvis". Female: `femaleGluteForm(suit)` (`render/female_form.hpp`), an `EggForm` (`unbound/modelling/suit/female_bust.hpp:18`, body frame `(right, forward, up)`, `radius_down` below the centre). Both are meshed into the `k_pelvis` base.
- **Entity shader records.** Each draw writes one 304-byte `EntityInstance` record (`render/entity_instances.hpp`): `vert.mvp`, `vert.normal_matrix`, `vert.radius_range` (x, y the tracer's ring scales; z, w written 0 by every draw, `entity_renderer.cpp:958`, and by the spawn zones, `k_entity_unit_radius_range = {1, 1, 0, 0}`, `entity_shader_uniforms.hpp:205`). `prepare()` (`entity_renderer.cpp:991`) writes the opaque records sorted by mesh range, then tubes, translucent, outline and ghost-shell records. So the record order is not the submission order. `shaders/entity.vert` reads `inst[first_record + gl_InstanceIndex]`. `v_model_position` (the un-moved model point) drives the skin pattern in `entity.frag`. `v_camera` is used only by tube stripes.
- **Tone bits.** Bits 0-1 palette, 2 mail, 3-5 mail axis, 6 self-glow, 7 ember. "Every other bit is zero" (`entity_vertex.hpp:28-31`). `entity.frag` tests only those bits by mask (`entity.frag:403-405,481,533`).
- **Culling.** `addRigidDraw` (`entity_renderer.cpp:867`) drops a draw whose `placedSphere(ranges.bound, …)` grown by `k_rigid_cull_slack_mm` is outside the frustum.
- **Upload.** `buildMaleItem` / `buildFemaleItem` (`suit_mesh_upload.cpp:92,104`) call `buildSuitMeshes`. `buildRestItem` (`:112`) builds the male and female mannequins. `buildStartSuitMeshUpload` reuses the rest item, and its mannequins are promised byte-equal to the full upload's (`suit_mesh_upload.hpp:62`).
- **Shaders.** `.spv` files are checked in. `tools/shaders/recompile.sh` regenerates them, and `tools/run_tests.sh` fails a stale one when `glslc` is present.
- **Issues.** None is closed. Related, unchanged: `nit-26-11-16-15-seat-form-leftovers`, `low-26-12-18-04-female-seat-seam-torn-lattice`, `low-26-09-03-00-entity-renderer-test-seam` (no headless GPU seam; the shader path is checked by scene, not by unit test).

## Design

### Weight rule (probe seat-carry-1, -2)

For suit `s`, gender `g` and a body-frame point `p = (right, forward, up)` (mm):
- `B = genderCoreBody(s, g)`; `H` = `a` of `B`'s right `k_hip_joint`; `Th` = `B`'s right `k_thigh`.
- The right glute `G`: `femaleGluteForm(s)` for `k_female`, `seatForm(s)` for `k_male`. Only `G.center` and `G.radii` are used.
- `S(t) = t²(3 - 2t)` of `t` clamped to `[0, 1]`.
- `o = bodyPartOutsideMm(Th, |right|, forward, up)`.
- `w(p) = S(1 - max(o, 0) / (2 G.radii[2])) · S(2 |right| / G.center[0]) · S(2 (H.forward - forward) / (H.forward - G.center[1]))`.

Read as: full weight on and inside the thigh solid, fading out to zero two glute heights (`2 G.radii[2]`) away from it; zero on the midline and full from half the cheek's centre outward; zero on and in front of the hip ball's centre plane and full from halfway to the glute's centre depth backward.

The vertex follows the right thigh for `right > 0` and the left for `right < 0`. At `right = 0`, `w = 0`.

So the weight field is continuous across the midline and the hip plane. Vertices of the two sides that meet there move together, and the mesh does not tear.

Probe results (BASE `7881554c1`). The metric: the share of right-side cheek vertices lying within 8 mm of the rest thigh mesh that still lie within 8 mm of the swung thigh mesh. It uses the MERC base meshes, with the thigh swung about its joint.
- seat-carry-1 (`probes/seat-carry-1/`): rigid seat 0.00–0.19 at 55° back and 0.00–0.55 at 90° forward.
- seat-carry-1: two glute-box rules (no thigh proximity) 0.36–0.86. Both rejected: the fold lags behind the thigh.
- seat-carry-2 (`probes/seat-carry-2/`, patch cumulative on round 1): this rule (reach `2 G.radii[2]`) keeps 1.000 on all six bodies at 55° back and 90° forward.
- seat-carry-2: the reach `G.radii[2]` keeps 0.974–1.000, but only 0.789 on the medium female at 90° forward, so it is rejected.
- With this rule, 1,613–2,520 pelvis base vertices are weighted per body, 122–272 of them fully. The largest blended displacement is 77–168 mm at 55° and 119–257 mm at 90° (heavy female largest).

Sanity, both rounds: at 0° every retention is 1.000 and every displacement 0. The rigid rule weights no vertex. Round 2 reproduced round 1's contact counts and rows exactly. The chosen rule's midline weight is ≤ 0.0008 and its weight in front of the hip plane is 0.

Glute numbers the rule reads (seat-carry-1 `BODY` lines, mm, `(right, forward, up)`):

| body | thigh joint | glute centre | glute radii |
|---|---|---|---|
| light male | (85, 0, 955) | (85.0, -37.0, 978.8) | (62.9, 74.0, 68.2) |
| light female | (85, 0, 955) | (76.3, -55.0, 947.1) | (75.0, 79.0, 79.0) |
| medium male | (98, 0, 1060) | (98.0, -43.0, 1091.2) | (73.1, 86.0, 82.8) |
| medium female | (98, 0, 1060) | (88.3, -72.0, 1050.8) | (87.4, 92.0, 92.0) |
| heavy male | (120, 0, 1160) | (120.0, -54.0, 1180.1) | (91.8, 108.0, 84.9) |
| heavy female | (120, 0, 1160) | (109.6, -92.0, 1148.4) | (110.2, 116.0, 116.0) |

The hip ball centre `H` equals the thigh joint on every body.

### Carry frames

For a pelvis mesh point `q` (pelvis-local), the point carried by side `σ`'s thigh is where `q` would be drawn if it were rigid on that thigh. With `T` the posed `k_thigh` part of side `σ` and `d = joint[k_pelvis] - joint[thigh_σ]` (body-frame mm, `suitSkeleton(suit)`):
- carry origin `T.frame_origin + T.frame_right · d.right + T.frame_forward · d.forward + T.frame_up · d.up`;
- carry axes `T`'s axes.

At rest (thigh axes equal to the pelvis axes and the thigh joint at its rest offset), the carry frame equals the pelvis frame. Weights then change nothing.

### Tone encoding

Bits 8-15 hold `round(255 · w)`; bit 16 is the left side. A weight that rounds to 0 leaves bits 8-16 clear, so an unweighted vertex's tone is byte-equal to today's. Ember and the other low bits are untouched.

### Shader blend

`entity.vert`: a record with `radius_range.w == 1` is blended, and `uint(radius_range.z)` is the index of its right carry record (the left one is next).

For a vertex with `w > 0` in such a draw:
- `gl_Position = mix(mvp · p, mvp_c · p, w)`;
- the normal is `mix(N · n, N_c · n, w)` (normalized in the fragment stage);
- `v_mail_axis` and `v_around` use the blended 3×3 `mix(N, N_c, w)`.

`mvp_c` and `N_c` are the carry record's `mvp` and `normal_matrix`.

The following are unchanged:
- `v_model_position` stays the model point `p`, so the skin pattern stays pinned to the skin;
- `v_camera` stays the draw's.

Every other record (`radius_range.w == 0`: every other draw, the spawn zones, the tubes) and every vertex with `w == 0` takes today's path, bit for bit.

Clip-space blending equals world-space blending, because `view_proj` is linear.

### Records

`prepare()` writes, after the ghost-shell records, two carry records per blended draw (right, then left), in blended-draw submission order (opaque first, then translucent).

A carry record is an `EntityInstance` with:
- `vert.mvp = view_proj · model(carry)` and `vert.normal_matrix = model(carry)`;
- `radius_range = {1, 1, 0, 0}`;
- `frag` zeroed (never drawn).

The blended draw's own record gets `radius_range[2] = float(index of its right carry record)` and `radius_range[3] = 1`. The record count stays far below 2^24, so the index is exact in a float. The capacity rule counts the carry records.

### Culling

A blended draw is culled against `blendedPlacedSphere`: the pelvis-placed sphere's centre, with radius `r + max(|c_R - c_0|, |c_L - c_0|)`, `c_σ` the mesh sphere's centre placed on carry frame `σ`. Every blended point `(1 - w) a + w b`, with `|a - c_0| <= r` and `|b - c_σ| <= r`, lies within `r + |c_σ - c_0|` of `c_0`.

### Linear-blend thinning

A vertex of weight `w` between a pelvis point and its thigh-carried point moves along the chord, not the arc. At a swing `θ`, the half-weighted band's distance from the pivot shrinks by up to `1 - cos(θ/2)`: 11 % at 55°, 29 % at 90°. Accepted; the art critic judges the crouch shots.

### Files and dependency direction

All in `//src/unbound/render`, plus one shader and one scene; no new module edge.
- `render/entity_vertex.hpp`: tone constants and helpers (leaf).
- `render/rigid_blend.hpp/.cpp` (new, untyped like the renderer): `RigidFrame`, `CarryFrames`, `blendedMeshPoint`, `blendedPlacedSphere`. Deps `:camera3d`, `:entity_vertex`, `:view_cull`.
- `render/entity_renderer.hpp/.cpp` + `shaders/entity.vert` (+ `.spv`). Gains a dep on `:rigid_blend`.
- `render/seat_carry.hpp/.cpp` (new). Deps:
  - `:entity_vertex`, `:female_form`, `:seat_form`;
  - `//src/unbound/animation:body_pose`;
  - `//unbound/common:gender`, `:suit`, `:units`, `:vec3`, `:enum`;
  - `//unbound/modelling:suit`, `:female_body`, `:body_solid`, `:frame_offset`.

  Its typed frames use the same `unbound::Vec3` types as `SuitMeshDraw`.
- `render/suit_mesh_upload.hpp/.cpp`: bake (dep `:seat_carry`).
- `render/entity_effects.hpp/.cpp`: `SuitMeshDraw::carry`, the mannequin pelvis (deps `:seat_carry`, `:rigid_blend`).
- `tools/scene_viewer/scenes/seat_carry_a_poses.sh` (new).

No sim, wire, config or key change. No thread change: the draws are recorded on the render thread as today.

### Public API sketch

`render/entity_vertex.hpp` (extend the bit list in the `k_tone_palette_mask` comment: "bits 8-15 the blend weight (`k_tone_blend_shift`), bit 16 the blend side (`k_tone_blend_left_bit`)"):

```cpp
/// \brief The shift of a tone's blend weight byte (bits 8-15): `round(255 w)` of the weight `w`
///   in [0, 1] with which the vertex follows its draw's carry frame (`EntityRenderer::
///   addBlendedRigidMesh`); 0 on every vertex of every draw that is not blended.
inline constexpr std::uint32_t k_tone_blend_shift = 8u;
/// \brief The mask of the blend weight byte once shifted down.
inline constexpr std::uint32_t k_tone_blend_mask = 0xFFu;
/// \brief The tone bit that makes a weighted vertex follow the left carry frame; clear: the right.
///   Set only together with a non-zero weight byte.
inline constexpr std::uint32_t k_tone_blend_left_bit = 0x10000u;

/// \brief `tone` with bits 8-16 replaced: weight byte `q = round(255 clamp(weight, 0, 1))` and
///   `k_tone_blend_left_bit` set exactly when `left` and `q > 0`. Every other bit of `tone` is kept.
///   Pure.
/// \pre `weight` finite.
/// \detail So `blendTone(t, 0.0, l) == (t & ~0x1FF00u)` for either `l`, and a weight below
///   `0.5 / 255` gives the same. `blendWeightOf(blendTone(t, w, l))` is within `0.5 / 255` of
///   `clamp(w, 0, 1)`.
[[nodiscard]] constexpr std::uint32_t blendTone(std::uint32_t tone, double weight, bool left);

/// \brief The blend weight of `tone`: its weight byte divided by 255, in [0, 1]. Pure.
[[nodiscard]] constexpr double blendWeightOf(std::uint32_t tone);

/// \brief Whether `tone` follows the left carry frame (`k_tone_blend_left_bit` set). Pure.
[[nodiscard]] constexpr bool blendLeftOf(std::uint32_t tone);
```

`render/rigid_blend.hpp` (new):

```cpp
// A blended rigid draw: a mesh placed on one frame whose weighted vertices (tone bits 8-16,
// render/entity_vertex.hpp) move toward one of two carry frames. The CPU statement of what
// shaders/entity.vert does with such a draw, and its bounding sphere. Pure; no SDL.
namespace unbound::render3d {

/// \brief A placement: a mesh point `(x, y, z)` lands on `origin_mm + right x + up y + forward z`.
struct RigidFrame {
    Vec3 origin_mm{};
    Vec3 right{};
    Vec3 up{};
    Vec3 forward{};
};

/// \brief The two frames a blended draw's weighted vertices follow: `right` for a vertex whose
///   `k_tone_blend_left_bit` is clear, `left` for one with it set.
struct CarryFrames {
    RigidFrame right;
    RigidFrame left;
};

/// \brief Where `EntityRenderer::addBlendedRigidMesh(…, frame, carry, …)` draws a mesh vertex at
///   `position` with `tone`: `(1 - w) P(frame) + w P(c)`, `P(f)` the vertex placed on frame `f`,
///   `w = blendWeightOf(tone)`, `c = carry.left` when `blendLeftOf(tone)` else `carry.right`.
///   Pure.
/// \detail `w == 0` gives `P(frame)` exactly, whatever `carry`; `carry.right == carry.left ==
///   frame` gives `P(frame)` for every tone (up to rounding).
[[nodiscard]] Vec3 blendedMeshPoint(RigidFrame const& frame, CarryFrames const& carry,
                                    std::array<float, 3> const& position, std::uint32_t tone);

/// \brief A sphere holding every `blendedMeshPoint(frame, carry, p, tone)` of every point `p`
///   within `mesh_sphere` and every tone: centre `c_0 = placedSphere(mesh_sphere, frame…)
///   .center_mm`, radius `R + max(|c_R - c_0|, |c_L - c_0|)`, `R` the largest radius
///   `placedSphere` gives on the three frames and `c_R`, `c_L` the placed centres on
///   `carry.right`, `carry.left`. Pure.
/// \pre The three frames' axes mutually orthogonal (as `placedSphere`).
/// \detail Equals `placedSphere(mesh_sphere, frame…)` when both carry frames equal `frame`.
[[nodiscard]] BoundingSphere blendedPlacedSphere(BoundingSphere const& mesh_sphere,
                                                 RigidFrame const& frame,
                                                 CarryFrames const& carry);

}  // namespace unbound::render3d
```

`render/entity_renderer.hpp` (new members next to `addRigidMesh`):

```cpp
/// \brief `addRigidMesh` on `frame`, except that each vertex is drawn where `blendedMeshPoint(
///   frame, carry, position, tone)` puts it, its normal turned by the same blend of the two
///   frames' rotations (`(1 - w) R_frame + w R_carry` applied to the model normal, then
///   normalized). Its skin pattern stays on the un-moved model point, so the pattern rides on the
///   skin. A mesh without weighted vertices draws exactly as `addRigidMesh` on `frame`.
/// \pre As `addRigidMesh` for `frame`; both carry frames unit, orthogonal and of `frame`'s
///   handedness.
/// \detail Culled like `addRigidMesh`, but against `blendedPlacedSphere(mesh bound, frame,
///   carry)` grown by `k_rigid_cull_slack_mm`. The draw record carries `radius_range[2]` = the
///   index of its right carry record and `radius_range[3] = 1`; `prepare()` writes the two carry
///   records (`view_proj · model`, `model`; right then left) after every other record, in the
///   order the blended draws were added.
void addBlendedRigidMesh(std::size_t mesh_index, RigidFrame const& frame,
                         CarryFrames const& carry, std::array<SDL_FColor, 4> const& palette,
                         float emissive_glow = 0.0f, SkinPattern skin = SkinPattern::k_none);

/// \brief `addTranslucentRigidMesh`'s blended twin: as `addBlendedRigidMesh`, every palette
///   alpha times `alpha`; nothing when `alpha <= 0`. Sorted back to front by `frame`'s placed
///   centre, as every translucent draw.
void addTranslucentBlendedRigidMesh(std::size_t mesh_index, RigidFrame const& frame,
                                    CarryFrames const& carry,
                                    std::array<SDL_FColor, 4> const& palette, float alpha,
                                    float emissive_glow = 0.0f,
                                    SkinPattern skin = SkinPattern::k_none);
```

`render/seat_carry.hpp` (new):

```cpp
// The seat carry: how far each point of the pelvis follows the thigh beside it, so the glutes
// (render/seat_form.hpp, render/female_form.hpp) move with the legs, and the posed frames it
// follows. Drawn only. Body frame `(right, forward, up)` at rest, mm.
namespace unbound::render3d {

/// \brief The weight in [0, 1] with which body-frame point `(right, forward, up)` of `suit`'s
///   body of `gender` follows the thigh on its side (right for `right > 0`, left for `right < 0`).
///   With `B = genderCoreBody(suit, gender)`, `H` the `a` of `B`'s right `k_hip_joint`, `Th`
///   `B`'s right `k_thigh`, `G` the right glute (`femaleGluteForm(suit)` for `k_female`,
///   `seatForm(suit)` for `k_male`; centre `c`, radii `r`), `S(t) = t²(3 - 2t)` of `t` clamped to
///   [0, 1] and `o = bodyPartOutsideMm(Th, |right|, forward, up)`:
///   `S(1 - max(o, 0) / (2 r[2])) · S(2 |right| / c[0]) · S(2 (H.forward - forward) / (H.forward -
///   c[1]))`. Pure, deterministic.
/// \pre `suit` valid; `gender` declared; finite point.
/// \detail Even in `right`. 0 at `right = 0` and wherever `forward >= H.forward`; 1 inside the
///   thigh solid where `|right| >= c[0] / 2` and `forward <= (H.forward + c[1]) / 2`; 0 wherever
///   the point lies `2 r[2]` or more outside the thigh solid. Continuous in the point.
[[nodiscard]] double seatCarryWeight(suit::SuitType suit, Gender gender, double right,
                                     double forward, double up);

/// \brief Gives every vertex of `pelvis_mesh`, a mesh in the `k_pelvis` bone's rest frame of
///   `suit` (local `(x, y, z) = (right, up, forward)` of the body frame minus
///   `suitSkeleton(suit).joint[k_pelvis]`), its carry: `tone = blendTone(tone, seatCarryWeight(
///   suit, gender, J.right + x, J.forward + z, J.up + y), x < 0)`, `J` that joint. Positions,
///   normals, skin fields and indices unchanged.
/// \pre `suit` valid; `gender` declared.
void bakeSeatCarry(EntityMeshData& pelvis_mesh, suit::SuitType suit, Gender gender);

/// \brief One posed frame: origin and unit axes, as a `BodyPartPose`'s bone frame.
struct CarryFrame {
    Vec3<Length> origin{};
    Vec3<double> right{};
    Vec3<double> up{};
    Vec3<double> forward{};
};

/// \brief The frames the right and the left weighted pelvis vertices follow.
struct SeatCarry {
    CarryFrame right;
    CarryFrame left;
};

/// \brief The seat carry of `poses` (`bodyPartPosesOn` of a `suit` body, either layer): per side,
///   with `T` the posed `k_thigh` part of that side and `d = J[k_pelvis] - J[thigh]` (`J =
///   suitSkeleton(suit).joint`, the side's thigh bone), origin `T.frame_origin + T.frame_right
///   d.right + T.frame_forward d.forward + T.frame_up d.up` and `T`'s axes. Pure.
/// \pre `suit` valid; `poses` holds a right and a left `k_thigh` part.
/// \detail Where a thigh frame has the pelvis frame's axes and its origin at the pelvis origin
///   plus those axes applied to `J[thigh] - J[k_pelvis]` (the rest relation), that side's carry
///   frame equals the pelvis frame (origin within 1e-6 mm).
[[nodiscard]] SeatCarry seatCarryFrames(suit::SuitType suit, BodyPartPoses const& poses);

}  // namespace unbound::render3d
```

`render/entity_effects.hpp`:

```cpp
// SuitMeshDraw gains:
///   `carry`: for a `k_pelvis` draw of `suitMeshDraws` (base, armour and shell), the
///   `seatCarryFrames(suit, poses)` of the posed parts, and the draw goes through
///   `addBlendedRigidMesh` (`addTranslucentBlendedRigidMesh` when translucent); empty for every
///   other draw.
std::optional<unbound::render3d::SeatCarry> carry;
```

The `suitMeshDraws` contract gains that sentence. `addSuitBody` / `addFirstPersonBody`'s mannequin branch (`suit_model = body`) draws the `k_pelvis` mannequin part through `addBlendedRigidMesh` with the same carry. The first-person-arms branch draws no pelvis and is unchanged.

`render/suit_mesh_upload.hpp`: `buildSuitMeshUpload`'s contract gains:

> Every `k_pelvis` base, armour and shell mesh of `buildSuitMeshes` (male and female, every faction), and the `k_pelvis` mesh of `buildMannequinMeshes(suit)` and `buildMannequinMeshes(suit, k_female)`, is appended after `bakeSeatCarry(mesh, suit, gender)`. Every other mesh is appended as built.

`buildStartSuitMeshUpload`'s byte-equality clause then holds with the baked mannequins.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on `7881554c1`:

| changed header | target | rdeps |
|---|---|---|
| `render/entity_vertex.hpp` | `:entity_vertex` | 124 |
| `render/entity_renderer.hpp` | `:entity_renderer` | 39 |
| `render/entity_effects.hpp` | `:entity_effects` | 32 |
| `render/suit_mesh_upload.hpp` | `:suit_mesh_upload` | below `:entity_effects` |
| `render/seat_carry.hpp`, `render/rigid_blend.hpp` | new | 0 |

`entity_vertex.hpp` is the widest. Step 1 edits it alone, adding constants and three `constexpr` functions (API-stable; nothing existing changes).

Size: 14 files (5 new). One module plus a shader and a scene. About 100–130 coder turns. That is slightly over the dozen-file guide; it stays one plan because the renderer path cannot be judged without the weights, and every file lies in `//src/unbound/render`.

### Derived data

- Uploaded pelvis meshes: tones change (bits 8-16) on weighted vertices; positions do not.
- `buildSuitMeshes`, `anatomyBaseMeshes`, `buildMannequinMeshes` outputs: unchanged.
- `entity.vert.spv`: regenerated (`tools/shaders/recompile.sh`).
- Kernel hash, snapshot version, wire, maps, hold tables, flame clearance tables: unchanged; nothing in the sim moves.
- `suit_mesh_upload_test` assertions that compare uploaded pelvis meshes byte-for-byte with `buildSuitMeshes` output: the tester updates them to the baked contract.
- Relation tests (clearance, stow, orb, column) run on rest meshes and are unaffected.

## Acceptance criteria

- `entity_vertex.hpp` declares `k_tone_blend_shift`, `k_tone_blend_mask`, `k_tone_blend_left_bit`, `blendTone`, `blendWeightOf`, `blendLeftOf` as sketched. The bit-list comment names bits 8-16.
- `render/rigid_blend.hpp`, `render/seat_carry.hpp` exist with the sketched declarations and Doxygen; BUILD targets `:rigid_blend`, `:seat_carry`.
- `shaders/entity.vert` blends exactly when `radius_range.w == 1` and the vertex's weight byte is non-zero. Its header comment states the record layout of a blended draw and its carry records. `entity.vert.spv` is regenerated (`tools/shaders/recompile.sh --check` passes).
- `EntityRenderer::addBlendedRigidMesh` and `addTranslucentBlendedRigidMesh` exist as sketched. `prepare()` writes the carry records after every other record, and the capacity counts them.
- For every suit (light, medium, heavy), gender and faction, the uploaded `k_pelvis` base, armour and shell meshes and both mannequin pelvises carry exactly `bakeSeatCarry`'s tones. Every other uploaded mesh is byte-equal to its builder's output.
- `suitMeshDraws` sets `carry` on every `k_pelvis` draw and on no other draw.
- Rest pose: for a standing agent at rest, every weighted pelvis vertex's `blendedMeshPoint` lies within 0.01 mm of its rigid placement (follows from `seatCarryFrames`' rest clause).
- Scene `tools/scene_viewer/scenes/seat_carry_a_poses.sh` exists; its stills pass the art critic (shots and Correct/Wrong text below).
- `docs/status/presentation.md`'s body-gender bullet (orchestrator) names the seat carry: "the glutes follow the thighs (`render/seat_carry.hpp`), blended in `entity.vert`".

## Test contract

- `blendTone` / `blendWeightOf` / `blendLeftOf`:
  - weight 0, 1, 0.5, below 0 (clamped to 0), above 1 (clamped to 1);
  - just below and above `0.5 / 255` (the 0/1 byte boundary);
  - `left` true with weight 0 leaves bit 16 clear;
  - every low bit (0-7) and bits 17-31 of the input kept, for an input with all of them set;
  - an input that already has bits 8-16 set is overwritten, not or-ed;
  - round trip within `0.5 / 255`.
- `blendedMeshPoint`:
  - weight 0 gives the rigid placement exactly, for arbitrary carry frames;
  - weight 1 gives the carry placement of the right or left frame by the side bit;
  - weight byte 128 gives the midpoint within 1e-3 mm;
  - all three frames equal: every tone gives the rigid placement.
- `blendedPlacedSphere`:
  - equal frames give `placedSphere`;
  - for random frames (rotations up to 120° about arbitrary axes, translations up to 500 mm), random sphere points and the weights 0, 1 and random: every blended point lies inside.
- `seatCarryWeight`, each suit × gender:
  - 0 at `right = 0`;
  - 0 for a point with `forward >= H.forward`;
  - 1 at a point inside the core right thigh with `|right| >= c[0]/2` and `forward <= (H.forward + c[1])/2` (take the thigh's axis point 1 mm behind `(H.forward + c[1])/2` at `right = Th.a.right`);
  - 0 at a point `2 r[2] + 1` mm outside the thigh solid;
  - in [0, 1] on a grid over `femaleSeatJoinBounds` / `seatJoinBounds`;
  - even in `right`;
  - continuous: at most 0.05 change between grid neighbours 1 mm apart.

  Name relations: use the forms and parts, never literal mm.
- `bakeSeatCarry`:
  - each vertex's tone equals `blendTone(original, seatCarryWeight(at its body point), x < 0)`;
  - positions, normals, skin fields and indices are unchanged;
  - a mesh lying wholly in front of the hip plane keeps every tone.
- `seatCarryFrames`:
  - on `bodyPartPosesOn` of a rest `restSkeletonPose`, both frames equal the `k_pelvis` part's frame (origin within 1e-6 mm, axes within 1e-9);
  - with the right thigh frame rotated 55° about its right axis about the thigh origin, the right carry frame maps the right thigh joint's pelvis-local offset onto the thigh's posed origin, and the left frame is unchanged.
- `suitMeshDraws`: on a posed state, exactly the `k_pelvis` draws carry `carry`, and it equals `seatCarryFrames` of the same poses.
- `buildSuitMeshUpload` / `buildStartSuitMeshUpload`:
  - the baked-pelvis clause;
  - the start upload's mannequins are byte-equal to the full upload's;
  - every non-pelvis mesh is unchanged.

  Long; may be in a `manual`/`smoke` tagged test as the existing upload tests are.
- Must not be tested:
  - exact weights at interior points;
  - the 8 mm retention numbers of the probe;
  - shader output (no GPU seam, ISSUE 26-09-03-00);
  - the `S` exponent shape beyond the stated endpoints.
- Smoke: `seat_carry_a_poses.sh` runs to completion on every shot (the art critic's batch).

## Scene for the art critic

`tools/scene_viewer/scenes/seat_carry_a_poses.sh`:
- Format: the `leg_swing_a_directions.sh` / `female_a_bodies.sh` format, at 1280x720.
- Per suit (light, medium, heavy) × gender (`--gender female`, `--gender male`) × model (`--suit-model mesh` with armour on; `--suit-model body`), `--ego-team 0` (MERC).
- One extra CORE heavy female row in `mesh` (`--ego-team 1`) for the translucent dome shell.
- Output: `<out>/<suit>_<gender>_<model>_<shot>/`.

Shots:
- `flat_forward` (`--camera back` and `--camera side`): `--map ubd_drop --spawn air --spawn-xy 60000,0 --do "jet:1500@0,move:f:1500@0" --at 400`.
- `ski` (`--camera side`): `--do "ski:1000@200" --at 900`.
- `rest` (`--camera back`): `--map flat --at 100`.

Correct:
- Legs trailing (flat_forward): the cheeks turn with the legs. The fold under each cheek stays on the back of its thigh, and the lower back stays where it is.
- Ski crouch: the cheeks stretch over the backs of the bent thighs, with no gap between cheek and thigh.
- Rest: identical to today's rest look.

Wrong:
- A cheek hanging behind a thigh that has swung away (today's look).
- A tear or a crack along the midline or across the lower back.
- A cheek pushed through the pack or the stowed gun.
- The skin pattern sliding over the cheek.
- A cheek pulled flat to a ridge at the crouch.

## Playtest steps

- P-REN-150 Glutes follow the legs in play.
  - Setup: `./play --host` on `flat`, mode tdm, `bots 4`, 3D, 1280x720, `suit_model = mesh`, then `body`; `player_gender = female`, then `male`. Each suit in turn, third person.
  - (1) Jet forward fast so the legs trail behind, then ski down a slope, then run and stop. Watch from behind and from the side at 2–3 m.
    - Correct: in every motion the cheeks stay on the tops of the thighs and turn with them, smoothly and with no flicker at frame rate.
    - Wrong: a cheek standing off behind a trailing leg; a cheek that jumps or shimmers frame to frame.
    - Over-corrected: the whole lower back swinging with each stride.
- Supersedes: none. P-REN-93 (seat form at rest) and P-REN-149 (female bodies) stay.

## Sequencing

1. `render/entity_vertex.hpp`: the tone blend constants and three functions. Builds alone; nothing uses them yet. (124 rdeps rebuild once.)
2. `render/rigid_blend.hpp/.cpp` + BUILD `:rigid_blend`. Builds alone.
3. `shaders/entity.vert` blend path and its comment; `tools/shaders/recompile.sh`; commit the `.spv`. Then `EntityRenderer::addBlendedRigidMesh` / `addTranslucentBlendedRigidMesh`, the carry records in `prepare()`, the capacity count, and the BUILD dep. Without weighted meshes nothing changes on screen.
4. `render/seat_carry.hpp/.cpp` + BUILD `:seat_carry`. Builds alone.
5. `render/suit_mesh_upload.cpp/.hpp`: bake the pelvis meshes and mannequin pelvises; BUILD dep. Still nothing changes on screen (weights are ignored without carry frames).
6. `render/entity_effects.hpp/.cpp`: `SuitMeshDraw::carry`, `addSuitMeshDraws` routing, the mannequin pelvis in the whole-body and first-person-body branches; BUILD deps.
7. `tools/scene_viewer/scenes/seat_carry_a_poses.sh`.

Steps 1–3 and step 4 touch disjoint files. The plan runs alone against any other plan editing `entity_renderer.*`, `entity_effects.*` or `suit_mesh_upload.*` (today none is ready; `PLAN-mesh-lod` is a draft that will touch the upload).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (14 files, one module; stated).
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
