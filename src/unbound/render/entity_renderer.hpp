/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/detail_level.hpp"
#include "src/unbound/render/entity_instances.hpp"
#include "src/unbound/render/entity_shader_uniforms.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "src/unbound/render/mesh_view.hpp"
#include "src/unbound/render/rigid_blend.hpp"
#include "src/unbound/render/scene_light.hpp"
#include "src/unbound/render/tube_skin.hpp"
#include "src/unbound/render/view_cull.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"

// Entity draw pass for the 3D render path.
//
// Owns four graphics pipelines sharing the entity shaders -- OPAQUE (depth
// test + write, no blend: players/bots, projectiles), TRANSLUCENT (depth
// test ON, write OFF, standard alpha blend: explosions, trails), GHOST_SHELL
// (translucent blend, cull NONE: the spawn countdown shell) and OUTLINE
// (translucent blend, cull FRONT: addOutlineCapsule) -- plus one vertex/index buffer pair holding
// the shared meshes, uploaded once at construction: one canonical capsule per suit type (sized from
// the suit table by the caller; per-suit meshes rather than one unit capsule scaled per draw,
// because capsules with different radius/height ratios do NOT uniform-scale into each other and a
// non-uniform scale would break the normal transform -- see shaders/entity.vert) and one unit
// sphere that projectiles/explosions/trails scale uniformly per draw. addOrientedBox (weapon
// models) and addOrientedCone (thruster flames) are the genuinely non-uniform-scale primitives:
// each draws one shared unit mesh, non-uniformly scaled per draw via its own basis matrix, with a
// SEPARATELY derived normal-transform matrix (see addDraw's own doc comment) rather than reusing
// the placement matrix the way every uniform-scale add* above does.
//
// Draw API shape: begin(view_proj, camera) resets the per-frame submit
// lists; add*() calls accumulate draws CPU-side (cheap -- one matrix build
// each, no GPU work); prepare(cmd) writes one EntityInstance record per draw
// (render/entity_instances.hpp: the draw's vertex and fragment data) into one
// storage buffer and uploads it on the frame's command buffer before the scene
// pass; render(cmd, pass) records everything into the caller's render pass as
// instanced batches: a run of consecutive draws of one mesh range is one GPU
// draw whose instances read their records by index, and the opaque list is
// ordered by mesh range, so each distinct range is one batch there. All OPAQUE
// draws come first, then the tube skins (own pipeline,
// see below), then the TRANSLUCENT draws sorted
// back-to-front by view depth (dot(camera_forward, center - camera_pos)) so
// alpha blending composes correctly, then the OUTLINE draws (own list, same
// depth sort), then the GHOST_SHELL draws (own small list, same depth sort,
// always last -- see addGhostShell). The opaque and translucent pipelines
// cull back faces (front face CCW -- primitives.hpp guarantees outward-CCW
// winding, and camera3d's no-y-flip projection preserves it on screen); the
// ghost-shell pipeline shares the translucent blend state but culls NOTHING,
// because the spawn countdown's translucent shell (render/view_tuning.hpp's
// k_spawn_ghost_shell_margin_scale) can enclose the camera itself -- a
// closed, outward-wound solid rasterizes to nothing under back-face culling
// once the eye is inside it, since every triangle then presents its back
// face. Drawing both winding directions always shows the one hit surface
// from inside, and both hemispheres from outside (a slightly denser look
// there -- see addGhostShell). The outline pipeline instead culls FRONT
// faces -- see addOutlineCapsule's own doc for why that confines an enlarged
// shell's colour to the thin silhouette ring instead of tinting the whole
// face.
//
// Every add* takes a trailing `glow` (default 0): the emissive peak before alpha
// (render/glow.hpp glowForAlpha). The entity shader adds `color.rgb / max(color.rgb) * glow` to
// the lit colour, so a glowing draw can exceed 1.0 in the HDR scene target and the bloom pass
// spreads it into a halo. `glow <= 0` (or NaN) draws exactly as without it. A colour whose rgb is
// all zero gains no emissive term whatever `glow` is. addTranslucentCapsule and addOutlineCapsule
// also take a `rim_exponent`: when positive, the emissive term is weighted by
// `pow(1 - |dot(normal, view_dir)|, rim_exponent)`, so a shell glows at its silhouette and not
// over the face that covers the body. begin()'s `emissive` switch turns every emissive term off
// for the frame.
//
// The constructor also takes extra meshes (render/entity_vertex.hpp EntityMeshData, e.g. the suit
// meshes of render/suit_mesh.hpp), appended to the same buffers and drawn rigidly by addRigidMesh /
// addTranslucentRigidMesh. Every vertex carries a tone that picks its colour from a four-entry
// palette sent with the draw; every built-in mesh is tone 0 and every other add* sends four copies
// of its one colour, so those draws look the same as with one colour.
//
// Tube skins (addSkinnedTube) draw one static grid mesh (render/tube_skin.hpp buildTubeSkinMesh)
// through their own OPAQUE pipeline (cull back), built from shaders/tube.vert and the entity
// fragment shader: the vertex shader places the grid's rings on up to k_tube_skin_max_rings path
// rings pushed per draw as TubeVertUniforms, so a whole tube is one draw; its fragment data is a
// record like every other draw's, its index pushed next to the rings. They have their own list,
// recorded after the opaque draws and before the translucent ones.
//
// Rigid-mesh draws (addRigidMesh, addTranslucentRigidMesh), tube skin pieces (addSkinnedTube) and
// the built-in primitives (spheres, ghost shells, hemispheres, boxes, wedges, cones, frusta,
// cylinders and tubes) whose bounding sphere lies wholly outside the view volume of begin()'s
// `view_proj` are not recorded; before the first begin() nothing is outside. Capsules and the ski
// dish record always.
//
// Every draw carries the lighting (render/entity_shader_uniforms.hpp EntityLighting) that was
// current when it was recorded -- k_flat_entity_lighting unless setLighting chose another since
// begin() -- and the unit direction from its centre to the camera, which the highlight uses.
// prepare() also writes the lighting's EntityLighting::scene_lit into
// EntityFragUniforms::exposure.
//
// Render-layer code is untyped -- no mp-units cross into render3d
// (GUIDELINES.md); this speaks only SDL, camera3d's plain-double math, and
// plain numbers (world millimetres). Suit capsule dimensions therefore
// arrive as plain floats from the caller (main.cpp converts from the suit
// table at its call site).

/// \todo ISSUE 26-09-03-09 Rename unbound::render3d namespace to unbound::render
namespace unbound::render3d {

class EntityRenderer {
   public:
    /// \brief One suit capsule's shape in the primitives.hpp parametrization: `cylinder_height_mm`
    ///   is the straight section only (the suit table's height minus two radii); total height =
    ///   cylinder + 2 * radius.
    struct CapsuleDims {
        float radius_mm = 0.0f;
        float cylinder_height_mm = 0.0f;
    };

    /// \brief One canonical capsule mesh per suit type. Indexed by the caller's suit -> slot
    ///   mapping (main.cpp constructs the array in suit::SuitType order).
    static constexpr int k_suit_mesh_count = toUnderlying(suit::SuitType::k_count);

    /// \brief Uploads the shared meshes to GPU buffers and creates the four graphics pipelines
    ///   matching `color_format` (the swapchain format) and `depth_format` (the GpuContext depth
    ///   texture format). The shaders are the embedded entity.vert/.frag SPIR-V. `extra_meshes`
    ///   are appended to the shared buffers after the built-in meshes; extra mesh `i` is drawn by
    ///   `addRigidMesh(i, ...)` / `addTranslucentRigidMesh(i, ...)`. An empty mesh is kept as an
    ///   empty range (its draws are ignored).
    /// \pre `device` must outlive this renderer. Every index of an extra mesh is below its own
    ///   vertex count.
    /// \throws std::runtime_error on any GPU-object creation failure.
    EntityRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                   SDL_GPUTextureFormat depth_format,
                   std::array<CapsuleDims, k_suit_mesh_count> const& suit_capsules,
                   std::span<EntityMeshData const> extra_meshes = {});
    ~EntityRenderer();

    EntityRenderer(EntityRenderer const&) = delete;
    EntityRenderer& operator=(EntityRenderer const&) = delete;
    EntityRenderer(EntityRenderer&&) = delete;
    EntityRenderer& operator=(EntityRenderer&&) = delete;

    /// \brief Starts a frame: stores the view-projection matrix (double math, narrowed to float32
    ///   per draw at upload -- camera3d.hpp) and the camera position/forward (world mm; `forward`
    ///   need not be unit length, it is normalized here) used for the translucent back-to-front
    ///   sort, the rim falloff's view direction and each draw's highlight direction, takes the
    ///   view volume of `view_proj` (`viewFrustum`, render/view_cull.hpp) for the rigid-mesh adds,
    ///   clears the submit lists, resets the lighting to `k_flat_entity_lighting`, resets the
    ///   detail scale to unset and resets the mesh view to `MeshView::k_shaded`.
    /// \detail `emissive` false makes prepare() write glow 0 (and no rim falloff) for every draw of
    ///   this frame, whatever their add* call passed (the `glow_percent` 0 path). It applies until
    ///   the next begin().
    void begin(Mat4 const& view_proj, Vec3 const& camera_pos_mm, Vec3 const& camera_forward,
               bool emissive = true);

    /// \brief Sets the pixel scale `projectedSizePx` answers with until the next `begin()`, which
    ///   resets it to the unset scale.
    void setDetailScale(DetailScale const& scale);

    /// \todo ISSUE 26-11-14-16 Mesh inspection view leftovers
    /// \brief Sets how `prepare()` and `render()` draw what is recorded this frame, until the next
    ///   `begin()`, which resets it to `MeshView::k_shaded`.
    /// \pre Called before `prepare()` of the frame: `prepare()` writes the view into the records
    ///   and the translucent order, `render()` picks the pipelines by it.
    /// \detail `k_shaded`: every list, as recorded. `k_wireframe`: the opaque and translucent
    ///   draws (translucent in submission order) through a line-fill copy of the opaque pipeline
    ///   and the tube draws through a line-fill copy of the tube pipeline, each with
    ///   `applyMeshView(uniforms, k_wireframe)`; outline and ghost-shell draws are skipped. On a
    ///   device without line fill SDL fills the triangles instead. `k_clay`: the opaque and tube
    ///   draws through their usual pipelines with `applyMeshView(uniforms, k_clay)`; translucent,
    ///   outline and ghost-shell draws are skipped. The recorded lists are not changed.
    void setMeshView(render::MeshView view);

    /// \brief The view `setMeshView` set this frame; `MeshView::k_shaded` after `begin()`.
    [[nodiscard]] render::MeshView meshView() const { return m_mesh_view; }

    /// \brief `render3d::projectedSizePx(scale, camera, at_mm, size_mm)` with the scale of
    ///   `setDetailScale` and the camera position of `begin()`: positive infinity while no scale
    ///   is set.
    [[nodiscard]] double projectedSizePx(Vec3 const& at_mm, double size_mm) const;

    /// \brief `roundDetailLevel(projectedSizePx(at_mm, radius_mm))`: the level a sphere, cylinder,
    ///   frustum or cone of that radius at that point is drawn at this frame; the highest level
    ///   while no detail scale is set.
    [[nodiscard]] std::size_t roundLevel(Vec3 const& at_mm, double radius_mm) const;

    /// \brief Sets the lighting every draw recorded from now on is rendered with, until the next
    ///   call or the next `begin()`, which resets it to `k_flat_entity_lighting`. Draws recorded
    ///   before the call keep the lighting they were recorded with.
    /// \detail A draw also records the unit direction from its centre (its model matrix's
    ///   translation) to the camera of `begin()`, which the highlight uses; it is zero when the
    ///   camera is on the centre. prepare() writes both as `EntityFragUniforms::light`,
    ///   `tone_specular` and `view`, and also writes `EntityLighting::scene_lit` (with exposure
    ///   and white) into `EntityFragUniforms::exposure`.
    void setLighting(EntityLighting const& lighting);

    /// \brief Submits an OPAQUE suit capsule.
    /// \detail `feet_pos_mm` is the ground-contact point (the capsule's LOWEST point) --
    ///   matching how physics anchors `AgentLive::body.position` and how the 2D drawCapsule takes
    ///   base_z; the renderer offsets to the mesh's center itself. `suit_index` selects the
    ///   canonical per-suit mesh (out-of-range indices are ignored). Color alpha is ignored
    ///   (opaque pipeline).
    void addCapsule(int suit_index, Vec3 const& feet_pos_mm, SDL_FColor const& color,
                    float glow = 0.0f);

    /// \brief Submits a TRANSLUCENT capsule shell (shield visuals): same feet anchor and per-suit
    ///   mesh as addCapsule, but uniform-scaled by `inflate_scale` (e.g. 1.08 for ~8% larger)
    ///   about the capsule's own center rather than drawn at scale 1.
    /// \detail The mesh is origin-centered in model space, so `translation(feet + half_height) *
    ///   uniformScale(inflate_scale)` (addDraw's composition) already scales about that center
    ///   before placing it in the world, exactly like addCapsule's scale=1.0 case. Drawn in the
    ///   translucent pass (alpha-blended, depth-sorted back-to-front) so it reads as a glow shell
    ///   around the opaque body. `suit_index` out of range is ignored. `rim_exponent > 0` weights
    ///   the `glow` emissive term by `pow(1 - |dot(normal, view_dir)|, rim_exponent)`, `view_dir`
    ///   being the direction from the camera (begin()) to the capsule's centre for the whole draw:
    ///   full glow at the silhouette, none where the shell faces the camera. `rim_exponent <= 0`
    ///   (the default) glows uniformly; a camera at the capsule's centre glows uniformly too.
    void addTranslucentCapsule(int suit_index, Vec3 const& feet_pos_mm, double inflate_scale,
                               SDL_FColor const& color, float glow = 0.0f,
                               float rim_exponent = 0.0f);

    /// \brief Submits an OUTLINE-only capsule shell: same feet anchor/per-suit mesh/`inflate_scale`
    ///   convention as `addTranslucentCapsule`, but through a front-face-culled pipeline instead of
    ///   the ordinary back-face-culled translucent one.
    /// \detail For a convex closed capsule, the enlarged mesh's back (far-side) faces project
    ///   behind the base capsule's own OPAQUE surface everywhere except the thin silhouette
    ///   annulus where the enlarged mesh's screen-space footprint extends past the base capsule's
    ///   -- so the ordinary depth test against the already-recorded opaque draw (`addCapsule`)
    ///   discards every fragment but that annulus, whatever `color.a`: the base capsule's own
    ///   visible face is never painted over, so a near-opaque `color` still reads as one flat,
    ///   saturated rim colour with the body's own colour untouched underneath, rather than
    ///   `addTranslucentCapsule`'s whole-face tint. Recorded in its own draw list, AFTER the
    ///   ordinary translucent pass (so it composites on top of e.g. the shield shell within that
    ///   same ring) but before the ghost-shell pass (which must stay last, see the header's own
    ///   doc). `suit_index` out of range is ignored.
    ///   `rim_exponent` weights the emissive term exactly as for `addTranslucentCapsule`.
    ///   Limitation: the outline depth-tests against the whole opaque scene, not the body alone,
    ///   so any opaque geometry nearer than the enlarged mesh's far side (ground under the feet, a
    ///   wall or slope behind the suit) cuts the ring there.
    void addOutlineCapsule(int suit_index, Vec3 const& feet_pos_mm, double inflate_scale,
                           SDL_FColor const& color, float glow = 0.0f, float rim_exponent = 0.0f);

    /// \brief Submits an OPAQUE sphere of `radius_mm` centered at `center_mm` (projectiles). Color
    ///   alpha is ignored (opaque pipeline). `radius_mm <= 0` is ignored.
    ///   Drawn with the unit mesh of `roundLevel(center_mm, radius_mm)`.
    void addSphere(Vec3 const& center_mm, double radius_mm, SDL_FColor const& color,
                   float glow = 0.0f);

    /// \todo ISSUE 26-12-13-07 Explosion dome has a stair-stepped outline and little halo
    /// \todo ISSUE 26-11-20-02 Backpedal heel wake runs along the sole
    /// \brief Submits a TRANSLUCENT sphere (explosions, trail puffs): alpha-blended, drawn after
    ///   all opaques, back-to-front. `radius_mm <= 0` is ignored.
    ///   Drawn with the unit mesh of `roundLevel(center_mm, radius_mm)`.
    void addTranslucentSphere(Vec3 const& center_mm, double radius_mm, SDL_FColor const& color,
                              float glow = 0.0f);

    /// \brief Submits a TRANSLUCENT sphere through the cull-NONE ghost-shell pipeline (see the
    ///   header comment): use this instead of addTranslucentSphere for any shell the camera can
    ///   end up inside (the spawn countdown shell).
    /// \detail Both hemispheres draw regardless of camera position, so from OUTSIDE the shell it
    ///   reads slightly denser than a single-surface translucent draw (near + far surface both
    ///   composite) -- an acceptable, arguably fitting trade for a hollow "materialization bubble"
    ///   that must never go invisible from inside. `radius_mm <= 0` is ignored.
    ///   Drawn with the unit mesh of `roundLevel(center_mm, radius_mm)`.
    void addGhostShell(Vec3 const& center_mm, double radius_mm, SDL_FColor const& color,
                       float glow = 0.0f);

    /// \brief Submits a TRANSLUCENT dish (one half of the ski disc's lens, render/ski_dish.hpp;
    ///   render/entity_effects.hpp addSkiDish draws the two halves): the spherical-cap
    ///   mesh (primitives.hpp buildSphericalCapMesh at k_ski_dish_mesh_height) scaled by
    ///   (long_radius_mm, short_radius_mm, height_mm / k_ski_dish_mesh_height) along (long_axis,
    ///   cross(up, long_axis), up), lowest point at `bottom_mm`, drawn cull-none in the
    ///   translucent pass like addGhostShell (the cap is open, so both of its sides must show).
    /// \pre `up` and `long_axis` are unit and perpendicular.
    /// \detail Any of `long_radius_mm`, `short_radius_mm`, `height_mm` `<= 0` is ignored.
    void addTranslucentDish(Vec3 const& bottom_mm, Vec3 const& up, Vec3 const& long_axis,
                            double long_radius_mm, double short_radius_mm, double height_mm,
                            SDL_FColor const& color, float glow = 0.0f);

    /// \brief Submits a TRANSLUCENT hemisphere (the buckler's projector and dome): the unit
    ///   hemisphere mesh (render/hemisphere_mesh.hpp) scaled uniformly by `radius_mm` about
    ///   `center_mm` (the full sphere's centre, on the open rim's plane), its pole at `center_mm +
    ///   pole * radius_mm`. Drawn cull-none in the ghost-shell list (after the ordinary translucent
    ///   and outline draws, depth-sorted with the other ghost shells by `center_mm`), like
    ///   addTranslucentDish, so both sides of the open shell show and a camera inside it sees it.
    ///   Every fragment takes `color`, alpha included. `glow` is the emissive peak as for every
    ///   add*. `rim_exponent > 0` weights it by the rim falloff of addTranslucentCapsule.
    /// \pre `pole` unit.
    /// \detail `radius_mm <= 0` or `color.a <= 0` draws nothing.
    void addTranslucentHemisphere(Vec3 const& center_mm, Vec3 const& pole, double radius_mm,
                                  SDL_FColor const& color, float glow = 0.0f,
                                  float rim_exponent = 0.0f);

    /// \brief Submits the camera-centred buckler view dome: the hemisphere of
    ///   `addTranslucentHemisphere` (same placement, same ghost-shell list) as one unlit draw with
    ///   `SkinPattern::k_view_ramp`: every fragment shows `palette[0]`'s rgb at the alpha of the
    ///   continuous piecewise-linear ramp through `(0, 0)`, `(15, palette[0].a)`, `(30,
    ///   palette[1].a)`, `(45, palette[2].a)`, `(60, palette[3].a)` (polar angle from the pole in
    ///   degrees, alpha), held at `palette[3].a` beyond 60. The alpha has no step at any ring edge
    ///   of the mesh; with no glow and no rim falloff.
    /// \pre `pole` unit.
    /// \detail `radius_mm <= 0`, or every palette alpha `<= 0`, draws nothing.
    void addTranslucentHemisphereRamp(Vec3 const& center_mm, Vec3 const& pole, double radius_mm,
                                      std::array<SDL_FColor, 4> const& palette);

    /// \brief Submits an OPAQUE oriented box (weapon models).
    /// \detail `forward`/`right`/`up` are an orthonormal basis (unit length; EITHER handedness is
    ///   accepted -- kinematics/weapon_pose.hpp's held pose is legitimately left-handed for some
    ///   aim directions, see below), `half_extents_mm` the box's half size along (right, up,
    ///   forward). Unlike every other add* above, this one is NOT uniform-scale: the per-instance
    ///   model matrix carries the basis with a different length baked into each column, so the
    ///   normal transform carried alongside it is a SEPARATE, correctly-derived matrix (right /
    ///   half_extents.x, up / half_extents.y, forward / half_extents.z as columns -- the
    ///   inverse-transpose of a rotation-times-diagonal-scale matrix, precomputed here rather than
    ///   in the shader) instead of reusing the placement matrix itself the way the uniform-scale
    ///   primitives do. A box is symmetric under mirroring any one local axis, so a left-handed
    ///   input basis describes the exact same solid as its right-handed mirror -- but only a
    ///   RIGHT-handed basis keeps the shared mesh's baked outward-CCW winding (primitives.hpp)
    ///   front-facing under the opaque pipeline's back-face cull; a left-handed one would mirror
    ///   the mesh and cull every face instead, drawing nothing. Detected here (the signed volume
    ///   `dot(right, cross(up, forward)) < 0`) and corrected by negating `right` for both matrices
    ///   -- geometrically a no-op, restores the winding. Lit like the capsules; opaque. Any half
    ///   extent `<= 0` is ignored.
    void addOrientedBox(Vec3 const& center_mm, Vec3 const& half_extents_mm, Vec3 const& forward,
                        Vec3 const& right, Vec3 const& up, SDL_FColor const& color,
                        float glow = 0.0f);

    /// \brief Submits an OPAQUE wedge (`buildWedgeMesh`'s prism) at `center_mm` with half extents
    ///   `half_extents_mm` along (right, up, forward) and that basis (unit, orthogonal). A
    ///   left-handed basis is corrected by negating `forward` for both matrices (the prism is
    ///   symmetric in its own `z`, so the solid is unchanged, as with `addOrientedBox`); `right` is
    ///   never negated, so the vertical face stays on the `-right` side. Any half extent `<= 0` is
    ///   ignored. Lit like the boxes.
    void addOrientedWedge(Vec3 const& center_mm, Vec3 const& half_extents_mm, Vec3 const& forward,
                          Vec3 const& right, Vec3 const& up, SDL_FColor const& color,
                          float glow = 0.0f);

    /// \brief `addOrientedBox`'s translucent twin (the melee trail's slabs): same
    ///   basis/handedness/normal-matrix handling, submitted to the translucent pass (alpha-blended,
    ///   depth-sorted back-to-front with the other translucent draws) instead of the opaque one.
    ///   Any half extent `<= 0` is ignored.
    void addTranslucentOrientedBox(Vec3 const& center_mm, Vec3 const& half_extents_mm,
                                   Vec3 const& forward, Vec3 const& right, Vec3 const& up,
                                   SDL_FColor const& color, float glow = 0.0f);

    /// \brief Submits an OPAQUE cone (thruster body highlights) with its apex at `apex_mm` and a
    ///   circular base of `base_radius_mm` centered at `base_center_mm`.
    /// \detail The shared unit cone mesh (`primitives.hpp` `buildCone`, apex at model +z, base at
    ///   model z = 0) is placed by a basis matrix whose +z column is `(apex_mm - base_center_mm)`
    ///   (so the model's height axis both orients AND scales to the requested apex/base span) and
    ///   whose other two columns are an orthonormal pair perpendicular to it (built here from an
    ///   arbitrary world reference, right-handed by construction -- the cone's circular
    ///   cross-section makes that pair's specific orientation irrelevant, unlike `addOrientedBox`'s
    ///   caller-supplied basis, so there is no left-handed case to correct), each scaled by
    ///   `base_radius_mm`. Non-uniform scale whenever `base_radius_mm != |apex_mm -
    ///   base_center_mm|`, so the normal transform is the same kind of separately-derived
    ///   inverse-transpose matrix `addOrientedBox` builds. Any half extent `<= 0` (via
    ///   `base_radius_mm <= 0` or a degenerate `apex_mm == base_center_mm`) is ignored.
    ///   Drawn with the unit mesh of `roundLevel((apex_mm + base_center_mm) / 2, base_radius_mm)`.
    void addOrientedCone(Vec3 const& apex_mm, Vec3 const& base_center_mm, double base_radius_mm,
                         SDL_FColor const& color, float glow = 0.0f);

    /// \brief Submits a TRANSLUCENT cone (thruster flames): same placement as `addOrientedCone`,
    ///   drawn in the alpha-blended, depth-sorted translucent pass instead of the opaque one.
    ///   Drawn with the unit mesh of `roundLevel((apex_mm + base_center_mm) / 2, base_radius_mm)`.
    /// \todo ISSUE 26-09-07-01 Fix tracer readability (thickness, contrast, defects)
    void addTranslucentOrientedCone(Vec3 const& apex_mm, Vec3 const& base_center_mm,
                                    double base_radius_mm, SDL_FColor const& color,
                                    float glow = 0.0f);

    /// \brief Submits a TRANSLUCENT truncated cone (frustum) from `start_mm` (radius
    ///   `start_radius_mm`) to `end_mm` (radius `end_radius_mm`) -- the chaingun tracer's own cone
    ///   segments (`ui::buildTracerCones`). Either radius may be 0 (a true cone tip, e.g. the
    ///   tracer's own tail segment); ignored if BOTH are `<= 0` or `start_mm == end_mm`.
    /// \detail Reuses the shared unit cylinder mesh (radius 1mm at each end) placed by the same
    ///   basis `addOrientedCylinder` builds, but with the basis's own x/y columns left at unit
    ///   length: the two radii are instead applied per-ring in the vertex shader (entity.vert's
    ///   `radius_range`, `in_position.z < 0` selects `start_radius_mm`, `>= 0` selects
    ///   `end_radius_mm`) since a single affine model matrix cannot give the mesh's two end rings
    ///   independent radii. `color` is the mean of `start_color` and `end_color` component-wise
    ///   (one alpha per cone, not per vertex -- the segments are short, ~10 per tracer window).
    ///   The side normals are the unit cylinder's radial normals: they ignore the taper, so the
    ///   frustum is lit as a cylinder. Drawn with the unit mesh of `roundLevel((start_mm + end_mm)
    ///   / 2, max(start_radius_mm, end_radius_mm))`.
    void addTranslucentOrientedCone(Vec3 const& start_mm, Vec3 const& end_mm,
                                    double start_radius_mm, double end_radius_mm,
                                    SDL_FColor const& start_color, SDL_FColor const& end_color,
                                    float glow = 0.0f);

    /// \brief Submits an OPAQUE truncated cone from `start_mm` (radius `start_radius_mm`) to
    ///   `end_mm` (radius `end_radius_mm`): the opaque twin of the four-radius
    ///   `addTranslucentOrientedCone`, same placement and per-ring radii, lit like the cylinders.
    ///   Either radius may be 0 (a true cone tip). Ignored when both radii are `<= 0` or `start_mm
    ///   == end_mm`. One radius negative and the other positive is undefined (the ring would be
    ///   mirrored through the axis); callers pass radii `>= 0`.
    /// \detail The shared unit cylinder mesh placed by `addOrientedCylinder`'s basis with unit
    ///   x/y columns; the two end radii are applied per ring in the vertex shader (`radius_range`,
    ///   carried by every opaque draw too). The lighting is approximate: the mesh's normals stay
    ///   radial, so the slant of a frustum is lit like a cylinder's side.
    ///   Drawn with the unit mesh of `roundLevel((start_mm + end_mm) / 2, max(start_radius_mm,
    ///   end_radius_mm))`.
    void addOrientedFrustum(Vec3 const& start_mm, Vec3 const& end_mm, double start_radius_mm,
                            double end_radius_mm, SDL_FColor const& color, float glow = 0.0f);

    /// \brief The translucent, capless counterpart of `addOrientedFrustum` (the jet trails'
    ///   segments): the side wall
    ///   of the frustum from `start_mm` (radius `start_radius_mm`) to `end_mm` (radius
    ///   `end_radius_mm`), no end caps, submitted to the translucent pass (alpha-blended, back-face
    ///   culled, depth-sorted back to front by the midpoint). Same placement and ignore rules as
    ///   `addOrientedFrustum`: ignored when both radii are `<= 0` or `start_mm == end_mm`; callers
    ///   pass radii `>= 0`.
    /// \detail Draws the side range of the unit cylinder mesh of `roundLevel((start_mm + end_mm) /
    ///   2, max(start_radius_mm, end_radius_mm))` (`m_cylinder_side_meshes`) with the per-ring
    ///   radii of `addOrientedFrustum`, so consecutive segments that share an end point and its
    ///   radius read as one skin with no disc at the joint.
    void addTranslucentFrustumSide(Vec3 const& start_mm, Vec3 const& end_mm, double start_radius_mm,
                                   double end_radius_mm, SDL_FColor const& color,
                                   float glow = 0.0f);

    /// \brief Submits an OPAQUE cylinder of `radius_mm` about `axis` (unit length, either sign),
    ///   spanning `center_mm +- axis * half_length_mm` (weapon barrels, arm segments, discs).
    /// \detail The shared unit cylinder mesh (`buildCylinder(1, 1, segments)` per level) is placed
    ///   by a basis whose +z column is `axis * half_length_mm` and whose other two columns are an
    ///   orthonormal pair perpendicular to it (built the same way as `addOrientedCone`'s, from an
    ///   arbitrary world reference, right-handed by construction) scaled by `radius_mm`; the
    ///   normal matrix is the separately derived inverse-transpose, as for `addOrientedBox`.
    ///   `radius_mm <= 0`, `half_length_mm <= 0` or a non-unit/zero `axis` (`|axis|` outside
    ///   `[0.999, 1.001]`) is ignored.
    ///   Drawn with the unit mesh of `roundLevel(center_mm, radius_mm)`.
    void addOrientedCylinder(Vec3 const& center_mm, Vec3 const& axis, double radius_mm,
                             double half_length_mm, SDL_FColor const& color, float glow = 0.0f);

    /// \brief A solid cylinder with an elliptical section: centre `center_mm`, unit `axis` along
    ///   its length, half length `half_length_mm`, half size `half_width_mm` along unit `across`
    ///   and `half_depth_mm` along unit `normal` (`axis`, `across`, `normal` mutually orthogonal;
    ///   either handedness). Drawn opaque with the unit cylinder of `roundLevel(center_mm,
    ///   max(half_width_mm, half_depth_mm))`, normals correct under the two different scales.
    ///   Nothing is drawn when a half size is not positive or `axis` is not unit (as
    ///   `addOrientedCylinder`).
    /// \detail The unit cylinder is placed by the basis `(across * half_width_mm, normal *
    ///   half_depth_mm, axis * half_length_mm)` with the model and inverse-transpose normal matrix
    ///   `addOrientedBox` builds; a left-handed basis is corrected by negating `across`, which
    ///   leaves the solid unchanged (the section is symmetric) and keeps the mesh's winding.
    void addOrientedEllipticCylinder(Vec3 const& center_mm, Vec3 const& axis, Vec3 const& across,
                                     Vec3 const& normal, double half_width_mm, double half_depth_mm,
                                     double half_length_mm, SDL_FColor const& color,
                                     float glow = 0.0f);

    /// \brief `addOrientedCylinder`'s translucent twin (the protector turret's shield shell's own
    ///   tower-hugging half): same placement/validity rules, submitted to the translucent pass
    ///   (alpha-blended, depth-sorted back-to-front with the other translucent draws) instead of
    ///   the opaque one.
    ///   Drawn with the unit mesh of `roundLevel(center_mm, radius_mm)`.
    void addTranslucentOrientedCylinder(Vec3 const& center_mm, Vec3 const& axis, double radius_mm,
                                        double half_length_mm, SDL_FColor const& color,
                                        float glow = 0.0f);

    /// \brief `addTranslucentOrientedCylinder` without its two flat end caps: only the side
    ///   wall, so consecutive segments of a translucent tube read as one even skin (the
    ///   trajectory preview's tube). Same placement/validity rules and translucent pass.
    /// \detail Draws the side-quad index range of the shared unit cylinder mesh (buildCylinder
    ///   emits the sides first), so no extra mesh is uploaded.
    ///   Drawn with the unit mesh of `roundLevel(center_mm, radius_mm)`.
    /// \todo ISSUE 26-09-03-00 Add a headless test seam for EntityRenderer primitives
    void addTranslucentOrientedTube(Vec3 const& center_mm, Vec3 const& axis, double radius_mm,
                                    double half_length_mm, SDL_FColor const& color,
                                    float glow = 0.0f);

    /// \brief Submits extra mesh `mesh_index` (see the constructor) as an OPAQUE rigid draw: a
    ///   mesh point `(x, y, z)` lands on `origin_mm + right * x + up * y + forward * z`; the normal
    ///   matrix is that model matrix.
    /// \pre `right`, `up`, `forward` unit and mutually orthogonal (either handedness: a
    ///   left-handed basis, `dot(right, cross(up, forward)) < 0`, mirrors the mesh and is drawn
    ///   with its triangle winding reversed, so the mirrored solid stays front-facing under the
    ///   back-face cull -- every posed bone frame `(right, up, forward)` is such a basis).
    /// \detail Each fragment takes `palette[tone]` of its vertex (alpha ignored, opaque
    ///   pipeline); faces of tone `MeshTone::k_emissive` add the emissive term at `emissive_glow`
    ///   (as every add*'s `glow`), the other tones none (`tone_glow = (0, 0, 0, 1)`).
    ///   `mesh_index` out of range or an empty mesh draws nothing, and so does a mesh whose
    ///   bounding sphere (`meshBoundingSphere`) placed on this basis (`placedSphere`) and grown by
    ///   1 mm is outside the view volume of the last `begin()` (`sphereOutside`); before the first
    ///   `begin()` nothing is outside. `skin`: the pattern drawn on the mesh's mail-toned vertices
    ///   (`mailTone`), written as `EntityFragUniforms::view[3] = skinPatternSwitch(skin)`;
    ///   `SkinPattern::k_none` draws them as their palette tone; `k_milk_shell` and `k_glass_orb`
    ///   shade every fragment of the draw, whatever its tone.
    void addRigidMesh(std::size_t mesh_index, Vec3 const& origin_mm, Vec3 const& right,
                      Vec3 const& up, Vec3 const& forward, std::array<SDL_FColor, 4> const& palette,
                      float emissive_glow = 0.0f, SkinPattern skin = SkinPattern::k_none);

    /// \brief `addRigidMesh`'s translucent twin: every palette alpha is multiplied by `alpha`; the
    ///   draw goes to the depth-sorted translucent pass (sorted by `origin_mm`). `alpha <= 0`
    ///   draws nothing; otherwise as `addRigidMesh`.
    void addTranslucentRigidMesh(std::size_t mesh_index, Vec3 const& origin_mm, Vec3 const& right,
                                 Vec3 const& up, Vec3 const& forward,
                                 std::array<SDL_FColor, 4> const& palette, float alpha,
                                 float emissive_glow = 0.0f,
                                 SkinPattern skin = SkinPattern::k_none);

    /// \brief `addRigidMesh` on `frame`, except that each vertex is drawn where `blendedMeshPoint(
    ///   frame, carry, position, tone)` puts it, its normal turned by the same blend of the two
    ///   frames' rotations (`(1 - w) R_frame + w R_carry` applied to the model normal, then
    ///   normalized). Its skin pattern stays on the un-moved model point, so the pattern rides on
    ///   the skin. A mesh without weighted vertices draws exactly as `addRigidMesh` on `frame`.
    /// \pre As `addRigidMesh` for `frame`; both carry frames unit, orthogonal and of `frame`'s
    ///   handedness.
    /// \detail Culled like `addRigidMesh`, but against `blendedPlacedSphere(mesh bound, frame,
    ///   carry)` grown by `k_rigid_cull_slack_mm`. The draw record carries `radius_range[2]` = the
    ///   index of its right carry record and `radius_range[3] = 1`; `prepare()` writes the two
    ///   carry records (`view_proj · model`, `model`; right then left) after every other record:
    ///   first for every opaque blended draw, then for every translucent one, each in the order
    ///   added.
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

    /// \brief Submits an OPAQUE tube skin through `rings`: one closed-sided, open-ended
    ///   surface whose cross-section at ring `j` is the ellipse `center_mm + across_mm cos θ +
    ///   normal_mm sin θ`, straight between consecutive rings, with smooth normals.
    /// \pre Every ring's `across_mm` and `normal_mm` are perpendicular and non-zero, and
    ///   `across_mm x normal_mm` points against the direction to the next ring (a `sampleTube`
    ///   frame scaled by the radius satisfies this); otherwise the surface is drawn inside out and
    ///   culled.
    /// \detail Each fragment takes `palette[tone]` (alpha ignored): `palette[MeshTone::k_primary]`
    ///   on the body sides, `palette[MeshTone::k_emissive]` on the `k_tube_skin_stripe_count`
    ///   stripes of `k_tube_skin_stripe_sides` sides each (`buildTubeSkinMesh`), which also add the
    ///   emissive term at `emissive_glow`; the other tones are unused. Drawn with
    ///   `SkinPattern::k_tube_stripe`: a stripe fragment takes the body colour mixed to the
    ///   stripe colour by `w = tubeStripeEdgeWeight(tubeStripeFaceOnPx(n, p, c, dx, dy)) *
    ///   tubeStripeFacingWeight(tubeStripeFacing(n, p, c))` (render/tube_skin.hpp), `n` the
    ///   interpolated tube normal (length 1 / radius), `p` the model position, `c` the camera in
    ///   that frame, `dx`, `dy` the screen derivatives of `p`, and its highlight strength and
    ///   emissive term (each in its own tone's hue) blended from the body's to the stripe's by `w`,
    ///   so a stripe draws only where the tube faces the camera, none reaches the tube's outline,
    ///   and none narrower than about a pixel face-on draws. The record's view direction (the
    ///   piece's mean ring centre to the camera) lights the highlight only. Lit with the lighting
    ///   current at the call. Fewer than two rings draw nothing. More than `k_tube_skin_max_rings`
    ///   rings are drawn as consecutive pieces that share their boundary ring. A piece whose
    ///   bounding sphere is outside the view volume of `begin()` is not recorded. The ends are
    ///   open: the caller closes them.
    void addSkinnedTube(std::span<TubeRing const> rings, std::array<SDL_FColor, 4> const& palette,
                        float emissive_glow = 0.0f);

    /// \brief Writes this frame's records and uploads them on `cmd`: sorts the translucent list
    ///   (submission order kept in `MeshView::k_wireframe`), the outline and the ghost-shell lists
    ///   back to front by view depth, orders the opaque list by `opaqueRecordOrder`, packs one
    ///   `EntityInstance` per recorded draw and tube piece (the draw's mvp, normal matrix and
    ///   radius range; its palette, glow and rim, zero while begin()'s `emissive` is false, tone
    ///   glow, lighting, view direction and skin, then `applyMeshView` of the current
    ///   mesh view), grows the record buffer by `entityInstanceCapacity`, and records one copy pass
    ///   on `cmd` (none when nothing is recorded). The records are written straight into the mapped
    ///   transfer buffer.
    /// \pre Called once per frame after the last add* and before `render`, on the frame's command
    ///   buffer outside any render pass.
    /// \detail Records are written opaque first (in `opaqueRecordOrder`), then one per tube piece
    ///   in submission order, then the translucent, outline and ghost-shell lists, each in its
    ///   sorted order; each list's `runBatches` batches start at the list's first record. A tube
    ///   piece's record has the vertex part zero and the fragment part of a rigid draw with no rim
    ///   and the tube-stripe skin.
    /// \throws std::runtime_error when the record buffer or its transfer buffer cannot be created
    ///   or mapped, or when the grown buffer would exceed 2^32 - 1 bytes (nothing is recorded or
    ///   uploaded then).
    void prepare(SDL_GPUCommandBuffer* cmd);

    /// \brief Records the accumulated draws into `pass` as instanced batches over the record buffer
    ///   `prepare` uploaded: the lists, pipelines and mesh-view rules of the class comment, one
    ///   `SDL_DrawGPUIndexedPrimitives` per `runBatches` batch (one per tube piece), the batch's
    ///   `EntityDrawParams` pushed on vertex slot 0 (slot 1 for tube pieces, after their
    ///   `TubeVertUniforms` on slot 0). After every pipeline bind `packSceneLight(light)` is pushed
    ///   on fragment uniform slot 0 (the shader's `SceneLight` block): the frame's scene light,
    ///   whose direction lights every draw and whose colours light the draws recorded with a
    ///   `scene_lit` lighting.
    /// \pre `pass` is begun by the caller with the matching colour and depth targets.
    /// \detail Draws nothing when `prepare` has not run since the last `begin()`. Binds the shared
    ///   buffers once, then the opaque pipeline (the opaque wire pipeline in
    ///   `MeshView::k_wireframe`) and the opaque batches, then the tube pipeline (tube wire) and
    ///   the tube pieces; `MeshView::k_clay` stops there; `MeshView::k_wireframe` then draws the
    ///   translucent batches through the opaque wire pipeline and stops; otherwise the translucent,
    ///   outline and ghost-shell pipelines follow, each with its batches. After every pipeline bind
    ///   the record buffer is bound as vertex and fragment storage buffer 0.
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                render::SceneLight const& light);

   private:
    // A contiguous index range within the shared buffers, drawn with a base
    // vertex offset (mesh indices are mesh-local, same scheme as
    // TerrainRenderer's ChunkDraw).
    using MeshRange = EntityMeshRange;

    // One recorded draw: everything prepare() packs into its record, precomputed at add time
    // (float32-narrowed matrices, upload-ready).
    struct PendingDraw {
        MeshRange mesh;
        float mvp[16] = {};
        float normal_matrix[16] = {};
        // Four rgba colours, one per MeshTone (EntityFragUniforms::palette): four copies of the
        // add* call's colour for every one-colour draw.
        float palette[16] = {};
        // The add* call's trailing `glow`: the emissive peak before alpha, written as
        // EntityFragUniforms::glow[0].
        float glow = 0.0f;
        // The emissive weight per tone (EntityFragUniforms::tone_glow): all 1 for every one-colour
        // draw.
        float tone_glow[4] = {};
        // The rim falloff written as EntityFragUniforms::glow[1..3]: the unit camera-to-centre
        // direction scaled by the rim exponent, or zero for a uniform glow.
        float rim[3] = {};
        // Per-ring radial scale applied in entity.vert BEFORE mvp (in_position.z < 0 -> start,
        // >= 0 -> end): 1.0/1.0 (a no-op) for every draw except the truncated-cone tracer segments
        // (addTranslucentOrientedCone's 6-argument overload), which is the only shape whose two end
        // rings need independent radii a single affine model matrix cannot express, its opaque
        // twin addOrientedFrustum and the capless addTranslucentFrustumSide.
        float radius_start_mm = 1.0f;
        float radius_end_mm = 1.0f;
        double view_depth_mm = 0.0;  // dot(camera_forward, center - camera_pos)
        // The lighting current when the draw was recorded (setLighting), written as
        // EntityFragUniforms::light and tone_specular.
        EntityLighting lighting = k_flat_entity_lighting;
        // The unit direction from the draw's centre to the camera, zero when the camera sits on
        // the centre; written as EntityFragUniforms::view.
        float view[3] = {};
        // The pattern on mail-toned vertices, or on every fragment for k_milk_shell and
        // k_glass_orb; written as EntityFragUniforms::view[3] (skinPatternSwitch).
        SkinPattern skin = SkinPattern::k_none;
        // The draw's index into m_carries for a blended rigid draw (addBlendedRigidMesh), -1 for
        // every other draw.
        std::int32_t carry = -1;
        // The index of the draw's right carry record, set by prepare() on a blended draw.
        std::uint32_t carry_record = 0;
    };

    // The two carry records of one blended rigid draw (right, then left): each its mvp (view_proj *
    // carry model) and normal matrix (the carry model), float32-narrowed.
    struct PendingCarry {
        float mvp[2][16] = {};
        float normal_matrix[2][16] = {};
    };

    // `model` places the mesh (mvp = view_proj * model); `normal_matrix` is what the shader's
    // mat3() extracts for lighting -- equal to `model` itself for every uniform-scale caller
    // (addCapsule et al: normalize() in the fragment stage absorbs a uniform scale factor
    // regardless of its sign, so reusing `model` is exact, not an approximation) and a distinct,
    // separately-derived matrix for addOrientedBox's non-uniform scale. Center (for the
    // translucent back-to-front sort) is read off `model`'s own translation column.
    // `radius_start_mm`/`radius_end_mm` default to 1.0 (a no-op radial scale, see PendingDraw) for
    // every caller except the truncated-cone tracer segments.
    void addDraw(std::vector<PendingDraw>* list, MeshRange const& mesh, Mat4 const& model,
                 Mat4 const& normal_matrix, SDL_FColor const& color, float glow,
                 double radius_start_mm = 1.0, double radius_end_mm = 1.0);

    /// \brief Whether a built-in mesh placed by `model` lies wholly outside the view volume of
    ///   `begin()`: its local points within `local_radius_mm` of the mesh origin, x and y further
    ///   scaled by `radial_scale` (the shader's per-ring radius), bounded in the world by
    ///   `modelSphere` grown by 1 mm.
    [[nodiscard]] bool modelOutsideView(Mat4 const& model, double local_radius_mm,
                                        double radial_scale = 1.0) const;

    /// \brief Appends a rigid draw of extra mesh `mesh_index` placed on `frame` to `list` (see
    ///   `addRigidMesh`): nothing for an index out of range, an empty mesh, or a mesh whose
    ///   bounding sphere on this basis (`blendedPlacedSphere` with `*carry` when given), grown by
    ///   1 mm, is outside the view volume of `begin()`; the reversed-winding range for a
    ///   left-handed basis; `palette` with every alpha times `alpha`, `tone_glow = (0, 0, 0, 1)`,
    ///   `skin` stored on the draw. With `carry`, the draw is blended: its two carry models go to
    ///   `m_carries` and the draw keeps their index.
    void addRigidDraw(std::vector<PendingDraw>* list, std::size_t mesh_index,
                      RigidFrame const& frame, CarryFrames const* carry,
                      std::array<SDL_FColor, 4> const& palette, float alpha, float emissive_glow,
                      SkinPattern skin);

    // One recorded tube skin piece (addSkinnedTube): its vertex uniforms, how many leading indices
    // of m_tube_mesh it draws, and the fragment state of a rigid draw.
    struct TubeDraw {
        TubeVertUniforms uniforms{};
        std::uint32_t index_count = 0;
        float palette[16] = {};
        float glow = 0.0f;
        float tone_glow[4] = {};
        EntityLighting lighting = k_flat_entity_lighting;
        float view[3] = {};
    };

    /// \brief The record `render` draws `draw` with: `vert` its mvp, normal matrix and radius
    ///   range `{start, end, 0, 0}`, or `{start, end, carry_record, 1}` for a blended draw; `frag`
    ///   its palette, glow and rim (zero while `!m_emissive`), tone glow, lighting, view with
    ///   `skinPatternSwitch(skin)` in w, then `applyMeshView` of `m_mesh_view`.
    [[nodiscard]] EntityInstance drawRecord(PendingDraw const& draw) const;

    /// \brief The record `render` draws tube piece `draw` with: `vert` zero; `frag` its palette,
    ///   glow (zero while `!m_emissive`), tone glow, lighting, view with
    ///   `skinPatternSwitch(SkinPattern::k_tube_stripe)` in w, rim zero, then
    ///   `applyMeshView` of `m_mesh_view`.
    [[nodiscard]] EntityInstance tubeRecord(TubeDraw const& draw) const;

    /// \brief Sets `draw`'s rim falloff: the unit direction from the camera to `center_mm` times
    ///   `rim_exponent`. Leaves it zero (uniform glow) when `rim_exponent <= 0` or the camera sits
    ///   at `center_mm`.
    void applyRimFalloff(PendingDraw* draw, Vec3 const& center_mm, float rim_exponent) const;

    /// \brief The model matrix of the unit hemisphere scaled by `radius_mm` about `center_mm`,
    ///   its pole along `pole` (unit): a right-handed basis, so the mesh keeps its winding.
    [[nodiscard]] static Mat4 hemisphereModel(Vec3 const& center_mm, Vec3 const& pole,
                                              double radius_mm);

    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_opaque_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_translucent_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_ghost_shell_pipeline = nullptr;  // translucent, cull NONE
    /// \todo ISSUE 26-09-20-04 Fix overcharge ring, shell and colour role
    SDL_GPUGraphicsPipeline* m_outline_pipeline = nullptr;  // translucent, cull FRONT
    /// \brief The tube skin pipeline: shaders/tube.vert and the entity fragment shader, opaque,
    ///   cull back.
    SDL_GPUGraphicsPipeline* m_tube_pipeline = nullptr;
    /// \brief The opaque pipeline with line fill: the wireframe view's opaque and translucent
    /// draws.
    SDL_GPUGraphicsPipeline* m_opaque_wire_pipeline = nullptr;
    /// \brief The tube pipeline with line fill: the wireframe view's tube draws.
    SDL_GPUGraphicsPipeline* m_tube_wire_pipeline = nullptr;
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUBuffer* m_index_buffer = nullptr;
    /// \brief The per-frame record buffer the entity shaders read (`EntityInstance` records).
    SDL_GPUBuffer* m_instance_buffer = nullptr;
    /// \brief The upload buffer `prepare` writes the records into, as large as the record buffer.
    SDL_GPUTransferBuffer* m_instance_upload = nullptr;
    /// \brief Records `m_instance_buffer` and `m_instance_upload` hold.
    std::uint32_t m_instance_capacity = 0;

    std::array<MeshRange, k_suit_mesh_count> m_capsule_meshes{};
    // Feet -> mesh-center z offset per suit (the mesh is origin-centered;
    // half of cylinder + 2*radius).
    std::array<double, k_suit_mesh_count> m_capsule_half_height_mm{};
    std::array<MeshRange, k_round_level_count> m_sphere_meshes{};  // unit spheres per level
    MeshRange m_box_mesh{};  // unit box (half extents 1mm), scaled per draw by addOrientedBox
    MeshRange m_wedge_mesh{};
    /// \brief Unit cones (base radius 1mm, height 1mm) per round level.
    std::array<MeshRange, k_round_level_count> m_cone_meshes{};
    /// \brief Unit cylinders (radius 1mm, half length 1mm) per round level.
    std::array<MeshRange, k_round_level_count> m_cylinder_meshes{};
    /// \brief Each level's `m_cylinder_meshes` side quads only (no caps).
    std::array<MeshRange, k_round_level_count> m_cylinder_side_meshes{};
    MeshRange m_dish_mesh{};        // unit spherical cap, scaled by addTranslucentDish
    MeshRange m_hemisphere_mesh{};  // unit hemisphere, by addTranslucentHemisphere(Ramp)
    /// \brief The tube skin grid (`buildTubeSkinMesh`), placed per draw by shaders/tube.vert.
    MeshRange m_tube_mesh{};

    // One extra mesh: its own index range, and the same triangles with their winding reversed
    // (drawn for a left-handed basis).
    struct RigidMeshRanges {
        MeshRange outward;
        MeshRange reversed;
        BoundingSphere bound;
    };
    std::vector<RigidMeshRanges> m_rigid_meshes;

    // Per-frame state (begin() resets).
    Mat4 m_view_proj = Mat4::identity();
    ViewFrustum m_frustum{};
    Vec3 m_camera_pos_mm{};
    Vec3 m_camera_forward{1.0, 0.0, 0.0};
    DetailScale m_detail_scale{};
    render::MeshView m_mesh_view = render::MeshView::k_shaded;
    bool m_emissive = true;
    EntityLighting m_lighting = k_flat_entity_lighting;
    std::vector<PendingDraw> m_opaque;
    std::vector<PendingDraw> m_translucent;
    std::vector<PendingDraw> m_ghost_shell;
    std::vector<PendingDraw> m_outline;
    // The carry models of the blended rigid draws, in the order they were added.
    std::vector<PendingCarry> m_carries;
    // prepare()'s scratch: one back-to-front list's sort keys, refilled per list, never shrunk.
    std::vector<DepthOrderKey> m_depth_keys;
    std::vector<TubeDraw> m_tubes;
    /// \brief Whether `prepare` has run since the last `begin()`.
    bool m_prepared = false;
    std::vector<EntityDrawBatch> m_opaque_batches;
    std::vector<EntityDrawBatch> m_translucent_batches;
    std::vector<EntityDrawBatch> m_outline_batches;
    std::vector<EntityDrawBatch> m_ghost_shell_batches;
    /// \brief The record of the first tube piece; piece `k` reads record `m_tube_first_record + k`.
    std::uint32_t m_tube_first_record = 0;
};

}  // namespace unbound::render3d
