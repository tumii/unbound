/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/loft_mesh.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/plate_mesh.hpp"
#include "src/unbound/render/surface_hit.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"

// Generated suit meshes: the armour pieces built on the loft (render/loft_mesh.hpp) and plate
// (render/plate_mesh.hpp) builders (chevrons, shells, thruster orbs), and three layers
// per body part of a suit: the base (anatomy undersuit, joints, helmet shell, boots, the pack
// slot's mounts), the armour on top and a translucent shell.
// Built in code at start-up; no SDL, no file format. Mesh convention
// (EntityRenderer::addRigidMesh): local axes `(x, y, z) = (right, up, forward)`, millimetres at
// true size, counter-clockwise winding seen from outside in that coordinate space.
namespace unbound::render3d {

/// \brief Rings per suit mesh loft.
inline constexpr int k_loft_rings = 6;
/// \brief A limb segment's radius at its far joint as a share of its radius at its near joint.
inline constexpr double k_limb_taper = 4.0 / 5.0;
/// \brief The most vertices one body part's mesh may have.
inline constexpr std::size_t k_suit_mesh_vertex_max = 32000;
/// \brief How far (mm) a suit mesh vertex may lie outside its part's primitive solid: the float
///   rounding of integer-mm solids.
inline constexpr float k_suit_mesh_envelope_tolerance_mm = 0.5f;
/// \brief How far (mm) a hip tasset vertex may lie past `armorReach(A, k_pelvis)` of the pelvis
///   union at rest: the rigid tasset stands off the pelvis side above the hip.
inline constexpr float k_tasset_overhang_mm = 50.0f;
/// \brief How deep (mm) a hip tasset vertex may lie inside a firable rest exhaust column of one of
///   its checked rays (`buildSuitMeshes`): an accepted overlap (the heavy's tassets beside its
///   waist orbs).
inline constexpr double k_tasset_column_overlap_mm = 8.0;

/// \brief The share of the pauldron's half arc (`0.4 π`, `buildSuitMeshes`' `k_shoulder_joint`
///   clause) the shoulder chevrons' backward wing reaches, per suit (light, medium, heavy): the
///   heavy's 0.9 keeps the wing ends clear of its anvil at rest (engineering, measured at
///   0.9: every chevron vertex has `spineRidgeOutsideMm` (render/pack_ridge.hpp) at the DEEP
///   inset of at least 11.4 mm); 1 where nothing is near.
inline constexpr std::array<double, 3> k_pauldron_rear_arc_share{1.0, 1.0, 0.9};

/// \brief How far (mm) below a tube-root socket's box (`tubeRootSockets`, render/spine_foot.hpp)
///   the spine chevrons' stack starts (art: the socket is the ridge's top block and the stack
///   hangs under it with a seam of air, so no plate runs into the block's faces or corners).
inline constexpr double k_spine_chevron_socket_gap_mm = 4.0;

/// \brief One chevron on the front (`+z`) of a virtual box centred on the origin with half
///   extents `half` (x right, y up, z forward): its point on the centre line at height `top_y -
///   drop`, its two ends at `x = +-(span * half.x)` and height `top_y`, `height` tall; `drop < 0`
///   points it up. It sits ON the box: each wing is `facets` pieces whose inner lower edge clears
///   the box's inscribed front (the elliptic cylinder of half axes `half.x`, `half.z`), its upper
///   edge `lift` further out.
struct ChevronShape {
    std::array<float, 3> half{};
    float top_y = 0.0f;
    float drop = 0.0f;
    float height = 0.0f;
    float thickness = 0.0f;
    float lift = 0.0f;
    float span = 0.8f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone lip_tone = MeshTone::k_primary;
    int facets = 1;
};

/// \brief Two mirrored, closed, hard-edged wings.
/// \pre every half extent, `height`, `thickness` positive; `lift >= 0`; `0 < span < 1`;
///   `facets >= 1`; `max(top_y, top_y - drop) <= half.y`; `min(top_y, top_y - drop) - height >=
///   -half.y`. Returns an empty mesh when a half extent, `height` or `thickness` is not positive,
///   `lift < 0`, `span` is outside (0, 1) or `facets < 1`.
/// \detail With `K = facets`, `E = asin(span)`, `D = E / K` and `delta = 1 - cos(D / 2)`: the right
///   wing (`x >= 0`) is `K` hexahedra, piece `k` from corner `k` to corner `k + 1` (`k = 0 .. K -
///   1`, from the centre line out). Corner `k` lies at `x_k = half.x sin(k D)` (so corner 0 is on
///   the centre line and corner `K` at the end, `x = span * half.x`); its inner lower edge point
///   is at `z_k = half.z (cos(k D) + g_k)`, `g_k` the larger of `delta / cos((k - 1/2) D)` and
///   `delta / cos((k + 1/2) D)` over the pieces next to the corner (one at each end): each piece's
///   inner lower edge is the chord between two points of the inscribed ellipse moved out along `z`
///   by at least the gap between that chord and the ellipse, so no point of it lies inside the
///   elliptic cylinder `(x / half.x)^2 + (z / half.z)^2 < 1` (1e-3 mm). Heights: the lower edge
///   runs from `top_y - drop - height` on the centre line to `top_y - height` at the end, the
///   upper edge `height` above it, both linear in `x` (the point's edges `drop` lower than the
///   ends', higher for `drop < 0`). At every corner the upper edge is `lift` further out (larger
///   `z`) than the lower edge, and the outer surface is the inner moved `thickness` along `+z`.
///   The top face of each piece (its two upper edges, inner and outer) is the lip: where this
///   chevron is the lower of a lap it is the visible step. Each piece's six quads are two
///   triangles each of their own three vertices with their flat normal (36 vertices, 12
///   triangles); its top face's two triangles (6 vertices) have `lip_tone`, the other 30 `tone`.
///   The left wing is the right mirrored in `x` (winding kept outward). `vertices = 72 K`,
///   `triangles = 24 K`, `lip_tone` vertices `12 K`. Every vertex lies in `|x| <= span * half.x`,
///   `|y| <= half.y`, `z <= half.z (1 + max_k g_k) + lift + thickness`.
/// \todo ISSUE 26-10-03-00 Fix heavy knee horns
[[nodiscard]] EntityMeshData buildChevron(ChevronShape const& chevron);

/// \brief A faceted partial tube on the segment `start` -> `end` (mm), centred around the unit
///   direction `side` (orthogonal to the segment), with a V-shaped start edge. The tube is conic:
///   its circle's radius at along-coordinate `x` (from `start`) is `radius + (end_radius' - radius)
///   x / L` (`L = |end - start|`, `end_radius'` = `end_radius`, or `radius` when `end_radius` is
///   0).
struct TubeShellShape {
    std::array<float, 3> start{};
    std::array<float, 3> end{};
    std::array<float, 3> side{};
    float radius = 0.0f;
    float arc = 1.0f;  ///< share of the circumference, (0, 1]
    int facets = 2;    ///< even, >= 2
    float thickness = 0.0f;
    float start_point = 0.0f;  ///< > 0: a tip past `start`; < 0: a notch into the shell
    MeshTone tone = MeshTone::k_primary;
    float end_radius = 0.0f;  ///< the radius at `end`; 0: equal to `radius`
};

/// \brief The shell's facets as separate closed, hard-edged slabs.
/// \pre `facets >= 2` and even; `0 < arc <= 1`; `0 < thickness < min(radius, end_radius')`;
///   `start != end`; `side` unit and orthogonal to the segment; `start_point > -L` (`L = |end -
///   start|`). Returns an empty mesh when `facets < 2`, `facets` odd, `radius <= 0`, `thickness <=
///   0` or `start == end`. A non-unit or non-orthogonal `side` is unspecified.
/// \detail Conic shells: every clause below holds with the interpolated radius `r(x)` (struct
///   `TubeShellShape`) in place of `radius`, at each point's along-coordinate `x` (a start-profile
///   corner at `x = p(θ)` lies on the circle of `r(p(θ))`); the outer face of a facet is planar
///   (its two boundary lines meet at the cone's apex). With `end_radius` 0 (or equal to `radius`)
///   the mesh is the cylindrical one below. With `u` the unit direction start -> end, angle `θ`
///   about the segment measured from `side` (positive toward `cross(u, side)`), `H = π * arc`:
///   facet `k` (`k = 0 .. facets - 1`, emitted in that order) spans `θ ∈ [-H + 2Hk/facets, -H +
///   2H(k+1)/facets]`; `θ = 0` is a facet boundary. The start profile is `p(θ) = -start_point * (1
///   - |θ| / H)` along `u` from `start` (so the centre line reaches `-start_point`, the shell's two
///   outer edges `0`). A facet's outer face is the planar quad with corners on the circle of
///   `radius` at its two boundary angles, at along-coordinates `p(θ)` and `L`; its inner face is
///   the outer moved `thickness` toward the segment along the facet's inward normal (the unit
///   direction of its mid angle, negated); four side quads close it (`buildFacetedSolid`, 24
///   vertices, 12 triangles). `vertices = 24 * facets`, `triangles = 12 * facets`. With `D = 2 H /
///   facets` the facet's angular step, every outer-face vertex lies on the circle of `radius`
///   about the segment's line (1e-3 mm) and every inner-face vertex `sqrt(radius^2 - 2 radius
///   thickness cos(D / 2) + thickness^2)` from it, so every vertex is within `radius` of the line
///   exactly when `thickness <= 2 radius cos(D / 2)`; not otherwise (e.g. `facets = 2` with `arc =
///   1`, the struct's defaults, where the inner corners lie `sqrt(radius^2 + thickness^2)` out).
///   Every vertex's along-coordinate is in `[min(0, -start_point), L]`. Each slab closed,
///   counter-clockwise seen from outside; all vertices `tone`. The mesh is mirror-symmetric in the
///   plane through the segment and `side`.
[[nodiscard]] EntityMeshData buildTubeShell(TubeShellShape const& shell);

/// \brief How far (mm) `kind`'s armour reaches past the part's near joint `a`, against its
///   segment direction: `k_shin`: `L / 6` (the shin chevrons over the knee, `L` the shin's
///   length `|b - a|`); `k_forearm`: the elbow joint part's primitive radius (the hull's elbow
///   tip); 0 for every other kind. Read from the right-side parts of `suitCoreBody(suit)`.
/// \pre `suit` valid.
[[nodiscard]] float armorOvershoot(suit::SuitType suit, BodyPartKind kind);

/// \brief Where a pod's glowing outlet sits in the pod's frame (mm) and its radius.
struct NozzleOutlet {
    std::array<float, 3> center{};
    float radius = 0.0f;
};

/// \brief A thruster orb of ball radius `radius` (mm) in its own frame, `+z` the exhaust: the
///   ball minus the cut sphere (centre `(0, 0, k_pod_cut_center_share r)`, radius
///   `k_pod_cut_radius_share r`, `r = radius`). `vertices = S B + 1 + S D + 1`, in this order: the
///   ball's `B` rings of `S` points, its lower pole, the dish's `D` rings of `S` points, its
///   floor point; the pole and the floor point are the centres of the two closing fans and belong
///   to no ring. Ball surface: `S = segmentsAround(radius, quality)` points per ring and `B =
///   bandsOverArc(radius, pi - acos(h), quality)` rings, ring `i` (`0 <= i < B`, ring 0 the rim)
///   at polar angle `acos(h) + (pi - acos(h)) i / B` from `+z` (`h = k_pod_rim_height_share`),
///   then the lower pole `(0, 0, -r)`; smooth (each normal its unit position, 1e-3);
///   tone `k_undersuit`. Dish: `D = bandsOverArc(k_pod_cut_radius_share * radius, rim_angle,
///   quality)` rings of `S` points, dish ring 0 being the ball's ring 0 again (the rim's
///   positions with the dish's normals and tone, counted in `D`), then the floor point
///   (`rim_angle = atan2(k_pod_outlet_radius_share,
///   k_pod_cut_center_share - h)`, the rim's angle from the cut sphere's `-z` axis), on the cut
///   sphere from the rim (radius `k_pod_outlet_radius_share r` at `z = h r`), evenly in that
///   angle, to the floor point `(0, 0, k_pod_outlet_depth_share r)`, each normal the unit vector
///   from the vertex to the cut sphere's centre, tone `k_emissive`; the rim is duplicated per tone
///   (hard edge). Every vertex within `r` of the origin (1e-3); every dish vertex on the cut sphere
///   (1e-3) with `p r <= z <= h r`
///   (`p = k_pod_outlet_depth_share`); no other tones. Closed (every geometric edge has two
///   faces), counter-clockwise seen from outside, deterministic.
/// \pre `radius > 0`; otherwise the mesh is empty. `quality` a declared enumerator.
[[nodiscard]] EntityMeshData buildThrusterOrb(
    float radius, render::MeshQuality quality = render::MeshQuality::k_high);

/// \brief The glowing outlet of `buildThrusterOrb(radius)` (the dish floor): centre `(0, 0,
///   k_pod_outlet_depth_share * radius)`, radius `k_pod_outlet_radius_share * radius`.
[[nodiscard]] NozzleOutlet thrusterPodOutlet(float radius);

/// \brief The first point where the ray from `origin` along `direction` meets the union of
///   `parts` (all in one frame, mm, axes `(right, forward, up)` as `bodyPartOutsideMm` reads
///   them), by sphere tracing `F = min over parts of bodyPartOutsideMm`: steps of `0.9 F` while
///   `F > 0.01`, at most `max_mm` along the ray and 512 steps; the normal is the unit
///   central-difference gradient of `F` with half step 0.5 mm. Nothing on a miss (the ray leaves
///   `max_mm` or the step budget without reaching `F <= 0.01`), or when `origin` is inside the
///   union (`F(origin) < 0`). An origin with `0 <= F(origin) <= 0.01` is its own hit. Calls the
///   `outside` overload (render/surface_hit.hpp) with the least `bodyPartOutsideMm` over `parts`.
/// \pre `direction` unit; `max_mm > 0`; `parts` non-empty and well formed.
/// \detail Safe because `bodyPartOutsideMm` never exceeds the Euclidean distance: no step passes
///   through the surface. The returned point has `|F| <= 0.01 mm`. Pure, deterministic.
[[nodiscard]] std::optional<SurfaceHit> surfaceHit(std::span<BodyPart const> parts,
                                                   std::array<double, 3> const& origin,
                                                   std::array<double, 3> const& direction,
                                                   double max_mm);

/// \brief Appends `mesh` to `into`: its vertices after `into`'s, its indices offset by `into`'s
///   former vertex count. Appending to an empty mesh copies `mesh`.
void appendMesh(EntityMeshData& into, EntityMeshData const& mesh);

/// \brief One part's three mesh-mode layers: `base` (never empty), `armor` and `shell` (no
///   vertices when the part has none; `shell` is drawn translucent). All in the part's bone rest
///   frame.
struct SuitPartMeshes {
    EntityMeshData base;
    EntityMeshData armor;
    EntityMeshData shell{};
};

/// \brief Gives every vertex of `mesh` its skin ring around axis `along`, so a pattern can wrap the
///   part evenly and close on itself.
/// \detail In the plane across `along`, about the mean of the vertices, the mean radius per one of
///   72 equal angular bins, smoothed by three passes of the circular kernel `(1/4, 1/2, 1/4)`,
///   gives the closed outline; `skin_girth_mm` is
///   its length on every vertex, `skin_t_mm` is `dot(position, along)`, and `skin_ring = (cos phi,
///   sin phi)` with `phi = 2 pi s / girth`, `s` the distance walked along the outline to the
///   vertex's angle. `phi` turns positively about `along`. An empty bin takes the previous filled
///   bin's radius. Any cross-section star-shaped about its mean works; a mesh of no extent across
///   `along` keeps zero `skin_ring`, `skin_girth_mm` and `skin_t_mm`. Pure in `mesh`'s other
///   fields.
void bakeSkinRing(EntityMeshData& mesh, MeshAxis along);

/// \brief `bakeSkinRing(mesh, along)` with the centre and the outline taken from `outline`'s
///   vertex positions instead of `mesh`'s, then every vertex of `mesh` given its ring from that
///   outline (its angle about that centre).
/// \pre `outline` holds at least one vertex.
/// \detail `bakeSkinRingFrom(m, a, m.vertices)` equals `bakeSkinRing(m, a)` bit for bit. An
///   outline of no extent across `along` leaves `mesh` unchanged. Pure in `mesh`'s other fields.
void bakeSkinRingFrom(EntityMeshData& mesh, MeshAxis along, std::span<EntityVertex const> outline);

/// \brief The armour plates of `buildSuitMeshes`' `k_chest` clause built from `layout` instead of
///   `armorLayout(suit)`: the breastplate, the cascade (with `layout.chest_chevrons > 0`) and the
///   shell (with `layout.chest_shell`), in the chest bone's rest frame (`right`, `up`, `forward`
///   about `joint`), every vertex as that clause states. So a layout the shipped suits do not use
///   can be built: with `layout.chest_chevron_span_percent` near 100 (99) on a chest that tapers, a
///   chevron's lower points overhang the breastplate's span onto the bare chest; a chevron is
///   left out only when one of its front casts misses the chest. Pure.
/// \pre `part` is a suit's core `k_chest` part (`suitCoreBody`), `joint` the chest bone's rest
///   joint (`suitSkeleton(suit).joint[k_chest]`); `detail::armorLayoutValid(layout)`.
[[nodiscard]] EntityMeshData chestArmour(BodyPart const& part, FrameOffsetMm joint,
                                         ArmorLayout const& layout);

/// \brief The mesh-mode layers of every part of `suitCoreBody(suit)` (the un-inflated
///   mannequin), in its order, each in the rest frame of the part's bone (`bodyPartBones(kind,
///   side).bone`): local `(x, y, z) = (right, up, forward)` of the body frame, origin on
///   `suitSkeleton(suit).joint[bone]`, millimetres. The checked rays of a vertex `v` of part kind
///   `K`: the rays `r` of `suitExhaustRays(suit)` (animation/thruster_firing.hpp) with pod role
///   `ρ = suitThrusters(suit)[r.pod].role` for which `isThrusterObstacle(K, ρ, r.direction)`
///   (animation/thruster_exhaust.hpp) holds, and, when `v` is a hip tasset vertex, `ρ` is not a
///   main role (`isMainThruster`). So a main's forward-and-down column may pass the legs, and any
///   main column may pass the tassets: the legs and the tassets they carry are not a blocker for
///   the mains (as the fields of fire are built). Every clause below that bounds how deep a vertex
///   or surface point `v` lies in the firable columns (exhaust columns) evaluates
///   `exhaustCarveMm` over the checked rays of `v` only (their columns are the checked columns of
///   `v`): "outside every firable column" reads
///   `exhaustCarveMm(checked rays of v, v) <= 0`, and a bound `b` reads `exhaustCarveMm(checked
///   rays of v, v) <= b`. Base: `buildUndersuitPartMesh(suit, i)`
///   (render/anatomy_mesh.hpp) for every `hasAnatomy` centre or right part (a left part's base is
///   its right twin's mirrored, as every left layer below; it equals the left part's own
///   `buildUndersuitPartMesh` only up to the surface nets' sampling) of the kinds `k_neck`,
///   `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`,
///   the `k_chest` included (its undersuit draws no pack; the `k_backpack` base does); the
///   joint sphere lofts, the ankle, jaw and hand stand-ins, the helmet shell, the boot and the pack
///   slot's ridge and sockets as stated per kind below. Armour: the plates stated per kind below,
///   in that order; empty (no vertices) exactly when the per-kind rule adds nothing: always for
///   `k_jaw`, `k_neck`, `k_yoke`, `k_elbow_joint`, `k_hand`, `k_hip_joint`, `k_knee_joint`,
///   `k_ankle_joint`, and `k_head` (empty for every suit and style); for `k_foot` without
///   `A.boot_shell`; for `k_abdomen` with `A.abdomen_chevrons == 0` (the light); for
///   `k_shoulder_joint` with `A.shoulder_chevrons == 0`; for `k_upper_arm` with
///   `A.upper_arm_chevrons == 0` (the light); for `k_pelvis` with `A.pelvis_chevrons == 0 &&
///   A.hip_tasset_chevrons == 0` (the light); for `k_thigh` with `A.thigh_chevrons == 0` (the
///   light). Skin: with `skinOnSuit(style.skin, A.scale_mail) && scaleMailCovers(kind)`, every
///   vertex of the part's anatomy undersuit (the `buildUndersuitPartMesh` vertices) has tone
///   `mailTone(k_undersuit, axis)`: `axis` `k_neg_y` for `k_neck`, `k_yoke`, `k_chest`,
///   `k_abdomen`, `k_pelvis`; for `k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin` the signed model
///   axis nearest the part's rest direction `b - a` in its bone frame (ties: `y` before `z` before
///   `x`); a left part's axis is its right twin's mirrored
///   (`k_pos_x` and `k_neg_x` swap). No other vertex has the mail bit, and none on a suit for which
///   `skinOnSuit` is false, except the `k_scale_plates` ridge of `k_backpack`, on every suit, as
///   its clause states. Those vertices carry `bakeSkinRing(undersuit, axis)`'s ring, read from the
///   undersuit alone (a left part: its right twin's with `sin phi` negated, so the ring still turns
///   positively about the part's axis). Flat faces: after the chain join below, the base of every
///   mailed torso part (`k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`) and of the right
///   upper arm (the left being its mirrored twin) is `planeMapSkin(base, joint, box)`
///   (render/skin_plane.hpp), `joint` its bone's rest joint, `box` the anvil box on `k_chest` and
///   nullopt otherwise. The anvil box, with `spineAnvil(suit)`'s `X`, `G`, `U`, `t =
///   k_pack_shell_mm` and `L` the body landmarks: `{(-(X + 2t), L.backpack_rear - 2t,
///   L.backpack_top), (X + 2t, G + t, U + 2t)}`, nullopt on a suit without an anvil. So every mail
///   triangle of those parts whose face normal has `up >= k_skin_top_min_up`, and on a suit with
///   an anvil every mail triangle of `k_chest` whose centroid lies in the box, has three flat
///   vertices (`planeSkinVertex`: girth `k_skin_plane_girth_mm`, axis `k_neg_z` on an up-facing
///   triangle and `k_neg_y` on the box's other faces), copies appended after the part's ring
///   vertices; every other triangle keeps its ring vertices, whose tone, ring, girth and
///   `skin_t_mm` are as this clause states. So the shoulder end of an upper arm maps on the same
///   plane as the yoke top beside it at rest, and rides the arm when it moves. A left part's flat
///   copies are its right twin's under the mirror rule below: `skin_ring[1]` negated, `skin_t_mm`
///   and the `k_neg_z` or `k_neg_y` axis kept.
///   The chain statements below are about the ring vertices. The covered parts of one chain (neck
///   to pelvis; thigh and shin), split into runs of consecutive parts on one axis, then share one
///   `skin_girth_mm`, their mean, so one cell count. The arms are not joined: the upper arm and the
///   forearm run along different axes. Within a run, ordered by the middle of their extents, a
///   part's `skin_t_mm` is affine in its position along the axis with slope that mean girth over
///   its own. A part's extent is its bake's range of `skin_t_mm` plus its joint along the axis. The
///   junction of two neighbours is the plane in the middle of their overlap, half way between the
///   upper part's high end and the lower part's low end. The first part anchors the run: its low
///   end keeps its body-frame value. Each later part continues the previous one, so the two
///   `skin_t_mm` agree at the junction plane to float rounding (0.05 mm) and rows are continuous
///   there, at the rest pose. That is all that holds: columns line up only approximately, since
///   each part's angle comes from its own outline, and away from the plane in a telescoping overlap
///   the two parts' rows are off. A run of one part has `skin_t_mm` equal to its position along the
///   axis plus an offset. A left part's `skin_t_mm` equals its right twin's. A later mesh takes the
///   faction's skin the same way: a vertex toned `mailTone(k_undersuit, axis)` with a baked ring,
///   `axis` the signed mesh axis its rows run along, draws as the faction's pattern (the hex
///   lattice and the rough skin in the undersuit colour, the plate mail in its shade of the
///   primary), armour draws carrying the pattern whenever the armour layer is drawn. No base vertex
///   is `k_secondary`; the only `k_emissive` base vertices are the pans' lips.
/// \pre `suit` valid.
/// \detail With `A = armorLayout(suit)`, `t = A.plate_thickness`, `g_s = k_plate_seat_gap`, `K =
///   k_chevron_facets` (every `buildChevron` below has `facets = K`), for every part ("the mesh" is
///   the base followed by the armour):
///   - the mesh not empty, at most `k_suit_mesh_vertex_max` vertices, unit normals, every tone's
///     palette index (`paletteToneOf`) a `MeshTone` value, mail bits only as stated above,
///     counter-clockwise seen from outside (positive enclosed volume);
///   - anatomy base (`hasAnatomy` kinds): every vertex lies within
///     `undersuitCellMm(suit, i)` of the drawn part `suitBody(suit)[i]` (the undersuit fits in the
///     drawn part), except `k_pelvis`, whose base carries the glutes (`buildUndersuitPartMesh`):
///     every vertex of it lies within one cell of the drawn part or of the seat form filled out
///     toward the hip balls (`seatJoinOutsideMm`, render/seat_form.hpp) grown by `k_seat_blend_mm
///     / 4`, so it reaches past the drawn pelvis behind the hips. A pelvis base vertex of the seat
///     form (one with `seatFormOutsideMm <= k_seat_blend_mm / 4`) may lie inside a firable rest
///     exhaust column, by at most `k_seat_column_overlap_mm`
///     (`exhaustCarveMm(checked rays of v, v) <= k_seat_column_overlap_mm`), on every style: an
///     accepted overlap, measured on the light and the medium; and `k_yoke`, whose base carries the
///     neck fillets: every vertex of it lies within one cell of the drawn part or of the form
///     (`neckFormOutsideMm`, render/neck_form.hpp) grown by `k_neck_fillet_blend_mm / 4`. A yoke
///     base vertex of the form (one with `neckFormOutsideMm <= k_neck_fillet_blend_mm / 4`) keeps
///     at least `k_neck_fillet_clear_mm` to the drawn helmet shell at every head pitch of the look
///     rig's range, on every style. The within-one-cell sentences of this clause bind the
///     undersuit base only: with `k_grown_muscle` the yoke's skin is bounded by the
///     `coreMuscleReachMm` clause of that block instead, while the helmet clearance binds its
///     skin as well. The envelope clause below holds for the armour only;
///   - envelope: every vertex, moved into the body frame, lies within `armorReach(A, kind) +
///     k_suit_mesh_envelope_tolerance_mm` of the part's primitive solid (the backpack's box
///     narrowed at each height to the linear taper from `half_extents.right` at the top face to
///     `taper_bottom_half_right` at the bottom face, continuous, without integer truncation; for
///     `k_shin` and `k_forearm` the capsule from `a - armorOvershoot(suit, kind) u` to `b`, `u` the
///     unit direction `a -> b`; for `k_pelvis` the union of the core pelvis
///     with both sides' hip balls `B` (below) and core thighs and the seat form filled out toward
///     the hip balls (`seatJoinOutsideMm`), at rest only, the hip tassets' vertices within
///     `armorReach(A, k_pelvis) + k_tasset_overhang_mm + k_suit_mesh_envelope_tolerance_mm` of
///     it; posed, the thigh swings under the tasset, which rides the pelvis bone, and nothing
///     bounds the pelvis armour against the posed parts). On the mannequin core layer this
///     envelope is measured, not promised for `k_forearm` (up to 4.2 mm, heavy), `k_shin` (up
///     to 3.1 mm, heavy) and `k_foot` (up to 52.8 mm, heavy): the forearm hull follows the linear
///     cone `r(x)` while the capsule's flank, tangent to its two end spheres, lies a little inside
///     it, the shin's plates sit on the shin's own cone, which the capsule started `armorOvershoot`
///     above `a` narrows, the boot is grown by `γ`
///     (`k_foot` below) past the core box and ignores the box's rounding. By design the heavy's
///     shin shell reaches `6 t + k_shell_gap + k_shell_layer_gap` (67 mm) past the core shin, 7 mm
///     past the full-inflation envelope (nothing is cleared against the front of the shin).
///     `k_backpack` has no envelope: its slot holds the pack ridge and the arm sockets' cups or
///     pads, which reach past the pack part;
///   - every plate (chevron, seated torso plate, hull, tube facet, shell plate) is
///     hard-edged, as are a plated suit's arm pads (every triangle has its own three vertices
///     with its flat normal); the joint spheres, the helmet dome, the pack ridge, the sockets'
///     cups, a grown suit's arm pads and the `k_foot` base's wall are smooth (vertices shared
///     between neighbouring triangles); the `k_foot` base's heel and toe caps on `k_scale_plates`
///     are hard-edged (vertices of their own, one flat normal each); a carved `k_foot` base
///     (`k_foot` below) is smooth all over on every style, its normals the carved solid's gradient;
///   - `k_jaw`, `k_hand`, `k_ankle_joint` (no dedicated builder): base
///     `buildMannequinPartMesh(part, joint)` (render/mannequin_mesh.hpp) of the core part with
///     every vertex `k_undersuit`;
///   - joint spheres (`k_elbow_joint`, `k_knee_joint`): base only, a smooth
///     `k_undersuit` sphere loft of `bandsOverArc(R, pi, quality) + 1` rings of
///     `segmentsAround(R, quality)` points (its ring points on the sphere of radius `R =
///     k_joint_draw_share * r` about the part's centre, the end rings 5 degrees from the poles,
///     the others evenly between); `k_hip_joint`: the same with radius `min(r, r_thigh)`
///     (`r_thigh` the thigh part's radius: the hip as thick as the thigh); `k_shoulder_joint`: base
///     the sphere loft of `k_joint_draw_share * r`;
///   - seated chevrons: a seated chevron plate of height `h` is a `buildShellPlate` grid of 3 rows
///     x `2K + 1` columns seated by casting (as the torso plates below), row 0 its top edge at
///     offset `o + 2 t`, row 1 the lip band `b = min(6 mm, h / 3)` further along the chevron at
///     offset `o + 2 t (1 - b / h)`, row 2 `h` further at offset `o` (`o` the plate's base
///     offset; every offset runs along the hit's surface normal), thickness `t`, lit or unlit: a
///     lit plate is `r = min(k_chevron_lip_rise_mm, t / 2)` thinner at row 0, its lip (row 0's
///     outer face alone, a shallow slant) `k_emissive`, one line at its top edge, `36 * 2 * 2K`
///     vertices with `12 K` of them `k_emissive`; at column `j` a lit vertex is exactly
///     `p_0j + (t - r) n_0j` or `p_1j + t n_1j` (`p`, `n` a grid point and its normal), so in
///     height it lies at most `(t - r) |n_0j.y|` from row 0's inner point on the row-0 side and at
///     most `t |n_1j.y|` from row 1's on the row-1 side, and may lie above row 0's inner point only
///     by such a normal lean; an unlit plate is all `k_primary`, `36 * 2 * 2K` vertices; each lower
///     chevron's top edge lies `2 t` out over the upper one's lower edge where they lap (measured
///     along the hit normal);
///   - `k_shoulder_joint` armour (right part: `J` its centre, `r` its radius, in the upper-arm
///     bone's frame; casts onto `{D, U}`, `D` the drawn shoulder ball (the core part with radius
///     `⌊k_joint_draw_share r⌋` mm) and `U` the drawn right `k_upper_arm` of `suitBody(suit)`, so
///     the plates lie on the visible undersuit rather than under it): with `n =
///     A.shoulder_chevrons > 0` the pauldron, `n` seated chevrons in the cap frame `n_c =
///     unit(0.5, 1, 0.15)` (up over the shoulder's top, a little outward and forward; mesh axes),
///     `e_x` = `-z` made orthogonal to `n_c` (backward), `e_y = cross(n_c, e_x)` (toward the neck),
///     with `B_y = 3/5 r`, `o = A.chevron_overlap_percent / 100`, `top = B_y - 2 t`, pitch `p =
///     (top + B_y) / (n + o + (1 + o) / 2)`, height `h = p (1 + o)`: chevron `k` has its ends at
///     `y_e = top - k p` and its point `h / 2` below them (down the cap, away from the neck);
///     column `j` at the angle `ψ_j = 0.4 π s_j (j - K) / K` about `e_y` (from `n_c` toward `e_x`,
///     so the plates wrap over the shoulder's front and back), `s_j =
///     k_pauldron_rear_arc_share[suit]` for `j > K` (the backward wing), else 1; the rows' heights
///     use the unscaled `(j - K) / K`: row 0 at `y = y_e - (h / 2)(1 - |j - K|
///     / K)`, rows 1 and 2 `b` and `h` below it in `y`; each grid point cast from `J + y e_y + 1000
///     d_j` along `-d_j`, `d_j = cos ψ_j n_c + sin ψ_j e_x`; base offset `g_s`; lit for `k > 0`.
///     Then with `A.shoulder_shell` the shoulder shell, 4 rows x 5 columns, rows from `0.9 B_y`
///     down to `-1.1 B_y`, column `j` at the angle `(-1 + j / 2) 0.4 π`, the same casts at offset
///     `g_s + 3 t + k_shell_gap` (so it overhangs the pauldron's ends, its standoffs near its
///     edges), two layers of `t` `k_shell_layer_gap` apart, inset `k_shell_outer_inset`, `standoff
///     = 2 t + k_shell_gap` long from the shell's inner face (the standoffs stand at the inner
///     grid's bilinear points, whose chords sag toward the ball, so their ends lie outside `{D, U}`
///     and within the pauldron's stack, at most `g_s + 3 t` out, not on any one row),
///     `standoff_half = k_shell_standoff_half_share t`, tone `k_primary`, standoffs `k_undersuit`,
///     the shell's glow. The pauldron sits on the drawn ball where
///     that is outermost, otherwise on the upper arm's top, and no pauldron vertex lies more than
///     `g_s + 3 t` outside `{D, U}` (nor inside it). Envelope: the pauldron and shell are held to
///     `armorReach(A, k_shoulder_joint)` outside `{D, U}` (of the part's side), not outside the
///     core joint part; this envelope is stated at rest only. On a suit with an anvil
///     (`spineAnvil(suit)` set, render/pack_ridge.hpp) every vertex of the right `k_shoulder_joint`
///     armour at rest, in the body frame (vertex plus the upper arm's rest joint), has
///     `spineRidgeOutsideMm(suit, ·, I) >= k_stow_gap - 1 mm`, `I` the DEEP inset `g_s + 3 t`
///     (measured on the heavy: chevrons 11.37, shell 5.46);
///   - `k_head`: base `buildHelmetStyleMeshes(suit, style.helmet, quality).shell`
///     (render/helmet_style_mesh.hpp), its tones as stated there (`k_primary`, the team-colour
///     shell); the armour-reach envelope above does not apply. The joint balls, the smooth foot
///     (base and skin), `buildArmSocketMesh` and `buildArmPadMesh` are built at `quality` by
///     `segmentsAround` / `loftSegments` / `bandsOverArc`; hard-edged parts and plates do not read
///     it. Armour empty for every suit and style. With any helmet style but `k_compound_optics` the
///     base obeys `buildHelmetStyleMeshes`' clearance clause instead of the envelope. With
///     `k_compound_optics`: `helmetEnvelopeOutsideMm <= 0.5` (anatomy.hpp, the dome with the chin
///     guard blended in); no `k_head` vertex is `k_secondary`;
///   - `k_backpack` (in the chest bone's frame, `chest_joint =
///     suitSkeleton(suit).joint[Bone::k_chest]`): base `buildPackRidgeMesh(suit, chest_joint)`
///     (render/pack_ridge.hpp, the pack body cut off at the stow floor) with `style.armour ==
///     k_faceted_plates`; with `k_scale_plates`, `I = g_s + 3 t` with `A.abdomen_chevrons > 0`,
///     else 0, `buildDrawnSpineRidgeMesh(suit, chest_joint, I)` (render/spine_foot.hpp: the
///     ridge with a neck at every main trunk's root), every vertex `mailTone(k_undersuit,
///     k_neg_y)`, foot and necks included; its ring `bakeSkinRing(·, k_neg_y)` on a suit without
///     an anvil (`spineAnvil(suit)` nullopt) and `bakeSkinRingFrom(·, k_neg_y, below)` on a suit
///     with one, `below` the ridge's vertices with body `up < L.backpack_top` in mesh order, so
///     the anvil's width does not enter the girth; so the rows of the
///     ridge's rear run on down the foot's rear band, flanks and necks without a seam (the
///     foot's underside faces along the mail axis and draws as an end cap: plain and without a
///     highlight), on every suit, joining no skin chain; then `planeMapSkin(·, chest_joint, box)`
///     with the Skin clause's anvil box (its up-facing ledges and, on a suit with an anvil, every
///     triangle with its centroid in the box map flat on appended copies; the ring vertices keep
///     the bake); then,
///     in `armSockets(suit)` order, `buildArmSocketMesh` (render/mount_mesh.hpp, the cup) of every
///     entry with `k_faceted_plates` and `buildArmPadMesh(·, chest_joint, quality,
///     ArmPadShading::k_faceted)` (the pad, hard-edged) of every entry with `k_scale_plates`,
///     keeping their tones (the `k_grown_muscle` block replaces this base); no
///     housing, no
///     stalk tube, no base vertex emissive (no other clause draws a housing or a stalk either).
///     Armour: with `k_scale_plates` and `A.abdomen_chevrons > 0`, three `seatedChevron` plates of
///     3 rows x `2K + 1` columns down the ridge's rear, counted from the top, the first unlit, each
///     non-empty, no grid cell folded, each cell a closed slab of positive volume, lit as the
///     chest's cascade: placed as a cascade on the ridge's outline (half width
///     `spineRidgeHalfWidthMm`), top the lower of `spineRidgeWholeSectionTopMm` and
///     `k_spine_chevron_socket_gap_mm` below the bottom (`low[2]`) of the lowest box of
///     `tubeRootSockets(suit, I)` (render/spine_foot.hpp). The first height keeps the socket's
///     boss and the crown bare; the second hangs the stack under the tube-root socket: no
///     chevron vertex has `up` above that box's `low[2]`, and every chevron vertex has
///     `spineRidgeDrawnOutsideMm(suit, ·, I) > 0` (none inside the drawn ridge or its socket;
///     measured: of the vertices less than 40 mm below a socket's box none has a drawn value below
///     8.7 mm on the medium, 11.0 mm on the heavy); same count on every such suit;
///     lowest point `3/4 (T - F)` below `T`; span 4/5 of the half width; overlap
///     `A.chevron_overlap_percent / 100`, every grid point on `spineRidgeRearSeat(suit, x, y, I)`
///     moved along its normal, base offset `g_s`, in the chest bone's frame. At rest every such
///     vertex lies outside every firable column, at least `k_stow_gap - 1 mm` from every stow solid
///     and outside every orb's cavity. Armour empty otherwise (the pack part stays the landmark
///     the orbs, carrier roots and arm roots ride). No
///     vertex of the slot lies below `suitGeometry(suit).stow_floor_up` less `k_pack_cell_mm` in
///     the body frame, except the ridge's (`k_scale_plates`: the spine ridge; `k_faceted_plates`:
///     the pack ridge with its fall), none of which lies below
///     `spineRidgeBottomMm(suit)` less `k_pack_cell_mm`. At rest every vertex of either ridge lies
///     at least `k_stow_gap - 1 mm` from every stow solid of `armLayoutStows(suit)` and from each
///     solid's mirror image in `x`, and outside every firable column;
///   - the shell's glow: the chest, shoulder, shin and boot shells have
///     `underside_tone = k_ember`, `lip_tone = k_emissive`, `lip_edge_thickness = th - r` with `th`
///     the shell's layer thickness and `r` its capped bevel rise (`k_chevron_lip_rise_mm`, at most
///     `th / 2`), `rim_band_mm` the smaller of `k_shell_rim_band_mm` and
///     0.45 of the shell's shortest grid chord (on the shin shell, whose side rim is set apart,
///     of its shortest chord between rows); each plate's vertex count follows
///     `buildShellPlate`;
///   - torso plates: every torso plate below is a `buildShellPlate` grid (render/plate_mesh.hpp)
///     seated by casting: a cast is `surfaceHit` onto the named core parts of `suitCoreBody(suit)`
///     in the body frame, its point and normal then moved into the part's bone rest frame; a
///     grid point at offset `o` has inner point `hit.point + o * hit.normal` and normal
///     `hit.normal`. A front cast at `(x, y)` (relative to the part's centre `c`) starts at `(x, y,
///     c.z + 1000)` and runs along `-z`. Unless stated otherwise a plate is single layer,
///     `thickness t`, no standoff, every vertex `k_primary` (lip `k_primary`). A plate whose cast
///     misses is left out (no shipped suit has one). With `hy`, `hx` the part's top half height and
///     width, `hx_b` its bottom half width (`taper_bottom_half_right`, or `hx` when 0), `rho` its
///     rounding, `hx(y) = hx_b + (hx - hx_b)(y + hy) / (2 hy)`:
///   - `k_chest` (core chest `C`, casts onto `{C}`): base as every anatomy part (above). Armour:
///     the breastplate, 6 rows x 7 columns, row `i` (0 the top, its lip edge) at `y_i = (hy - rho /
///     4) - ((hy - rho / 4) - (-hy + rho)) i / 5`, column `j` at `x = (-1 + j / 3) 0.85 hx(y_i)`,
///     front casts at offset `g_s` (`36 * 5 * 6` vertices); then with `A.chest_chevrons > 0` the
///     cascade: `n = A.chest_chevrons` chevron plates from `top = hy - t` (the first one's ends)
///     to `bottom = -hy + 3 t` (the last one's lower edge at its point), chevron `k` of span
///     `σ_k = 0.85 s_k` (every row of chevron `k` places its columns by the half width at its
///     ends' height, `hx(y_e)`, while the chest tapers below; so a point of the chevron at height
///     `y` lies inside the breastplate's span `0.85 hx(y)` exactly when `s_k hx(y_e) <= hx(y)`,
///     which holds down to its lowest point `y_e - d_k - h` on the shipped layouts but not for
///     every valid one, e.g. with `A.chest_chevron_span_percent` near 100. Where it fails the
///     chevron's lower points overhang the breastplate's edge onto the bare chest; their front
///     casts still hit the chest while `|x| = 0.85 s_k hx(y_e) (|j - K| / K) < hx(y)` (and `y`
///     clear of the box's rounded bottom edge). Nothing guarantees that for every valid layout:
///     a cast that misses leaves the whole chevron out (its plate is empty), and the counts below
///     do not hold;
///     `s_k = A.neck_chevron_span_percent / 100` for `k = 0`, else
///     `A.chest_chevron_span_percent / 100`), `o = A.chevron_overlap_percent / 100`, pitch `p`
///     solving `p (n + o) = top - bottom - 0.35 σ_(n-1) hx(top - (n - 1) p)`, height `h = p (1 +
///     o)`; chevron `k` has its ends at `y_e = top - k p`, its point `d_k = 0.35 σ_k hx(y_e)`
///     below them, and is a grid of 3 rows x `2K + 1` columns, column `j` at `x_j = σ_k hx(y_e)
///     (j - K) / K`, row 0 (the top edge) at `y = y_e - d_k (1 - |j - K| / K)` with offset `g_s +
///     3 t` (on the breastplate, lifted `2 t`), row 1 the lip band `b = min(6 mm, h / 3)` below
///     it with offset `g_s + t + 2 t (1 - b / h)`, row 2 at `y - h` with offset `g_s + t`, front
///     casts; lit for `k > 0` (`k = 0` unlit, its edge square): the seated chevrons' bevel and its
///     lit-vertex rule, so the lip reads from the front as a band about `b` tall (`36 * 2 * 2K`
///     vertices, for `k > 0` `12 K` of them `k_emissive`); each lower chevron's top edge lies `2 t`
///     out over the upper one's lower edge; then with `A.chest_shell` the shell, one curved
///     chevron over the breast, 5 rows x 9 columns: column `j`, `c = |j - 4| / 4`, reach `0.9
///     hx(y)`, the ends' height `y_e = hy - rho / 4`, `D = 0.35` times the reach at `y_e`, `top(c)
///     = y_e - D (1 - c)`, `bottom(c) = -0.85 hy + D c`, row `i` at `y = top(c) - (top(c) -
///     bottom(c)) i / 4`, `x = (-1 + j / 4)` times the reach at that `y`. Each inner point stands
///     at exactly that `(x, y)`: a front cast at `min(y, hy - rho)`, its own `x` solved so the hit
///     moved `g_s + 4 t + k_shell_gap` along its normal lands at `x`, that normal kept; so the
///     wing edges lie at the reach, the top edge at `top(c)`, and the plate curves with the chest
///     across and never over its top corner, and every chevron lies under the shell. Over every
///     chest chevron point, on both wings, the shell's body-side surface stands at least
///     `k_shell_gap - 1 mm` higher along `+z`. Two layers of `k_chest_shell_layer`
///     `k_shell_layer_gap` apart, inset `k_shell_outer_inset`, `standoff = 3 t + k_shell_gap`
///     (their lowest points between `g_s` and `g_s + t` off the chest, so within the breastplate),
///     `standoff_half = k_shell_standoff_half_share t`, standoffs `k_undersuit`, the shell's glow
///     (below). The chevrons' lips and the shell's glow are the only `k_emissive` vertices;
///   - `k_abdomen` (core abdomen `A_b`, casts onto `{A_b}`, in the abdomen bone's frame): armour
///     with `A.abdomen_chevrons > 0` a cascade as the chest's from `top = 13/20 hy` to `bottom =
///     -hy + t`, chevron `k` of `n` of span linear from `A.abdomen_top_span_percent / 100` (`k =
///     0`) to `A.abdomen_bottom_span_percent / 100` (`k = n - 1`; one chevron takes the top
///     value), spans `s_k` themselves (no breastplate), row offsets `g_s + 2 t`, interpolated, and
///     `g_s`; lips as the chest's, the same lit-vertex rule;
///   - `k_yoke`: base as every anatomy part. Armour empty (no straps);
///   - torso clearance: at rest, every `k_chest`, `k_yoke`, `k_abdomen`, `k_pelvis` and `k_thigh`
///     armour vertex moved into the body frame lies outside every checked column
///     (`exhaustCarveMm(checked rays of v, v) <= 0`) except a hip tasset vertex, which lies at
///     most `k_tasset_column_overlap_mm` inside one (the heavy's waist orbs fire down beside the
///     tassets), at least `k_stow_gap - 1 mm` from every stow solid of
///     `armLayoutStows(suit)`
///     (`weaponBoxOutsideMm`) and outside every orb's cavity (`|v - c| >= R
///     + k_pack_orb_gap_mm` for every orb of `suitThrusters(suit)`, centre `c`, radius `R`; it
///     holds by the distances);
///   - `k_neck`: armour empty (no plate band);
///   - `k_pelvis`, `k_thigh` (cast onto the core parts: there the visible undersuit lies on or
///     inside the core part, so plates seated on it lie close on what is drawn; the pelvis' casts
///     take the seat form as part of the surface, the tassets' filled out toward the hip balls
///     (`seatJoinOutsideMm`), so no pelvis armour vertex lies deeper than
///     `k_suit_mesh_envelope_tolerance_mm` inside a glute (`seatFormOutsideMm`) and a plate lies
///     on the glute where it stands past the core pelvis);
///   - `k_pelvis` (core pelvis `P_v`, centre `c`, its sizes `hy`, `hz` below, in the pelvis
///     bone's frame; a centre part, so it carries both sides' tassets): armour with `n =
///     A.pelvis_chevrons > 0` first a cascade as the abdomen's, casts onto `{P_v}` and the seat
///     form (which lies behind the front the cascade is cast on), placed so it
///     continues the abdomen's: with `L` the abdomen cascade's last chevron (its ends' height
///     `y_L`, reach `x_L`, drop `d_L = 0.35 x_L`, height `h_L`, as the `k_abdomen`
///     clause below places them) moved into the pelvis' frame, the first chevron's ends at `top =
///     y_L - h_L` and its reach `x_L` (the same grid reach as `L`), so with the same drop `d_L`
///     its inner-face row 0 runs along `L`'s inner-face lower row (row 2) at every column, at the
///     same heights (within `g_s`): butt-jointed below `L`, no pelvis inner-face grid row above
///     `L`'s, so no pelvis chevron lies in front of an abdomen chevron and the abdomen's lips stay
///     whole (`L`'s outer face sags back at its bottom rounding by up to 8 mm, measured, not
///     promised, over the pelvis' top edge); the last one's point's lower edge at `bottom = -hy + 2
///     t`; chevron `k` of span linear from `x_L / hx(top)` (`k = 0`) to 0.35 (`k = n - 1`; one
///     chevron takes the first value); the first chevron lifted only `r` (row 0 at offset `g_s +
///     r`, so its top outer corner lies at `g_s + t`, about flush with `L`'s lower edge, its lit
///     slant proud of it; interpolated, `g_s` at the lower edge), each further one with row offsets
///     `g_s + 2 t`, interpolated, and `g_s`, so its top edge lies `2 t` out over the one above's
///     lower edge, as every seated cascade (above); every chevron's lip `k_emissive` (the first
///     one's marks the joint under `L`). Then with `m = A.hip_tasset_chevrons > 0` the right tasset
///     followed by the left (the right mirrored in `x`, the same vertex order): `m` down-pointing
///     rigid chevrons over the heights `[y_0, y_1] = [c.y + hy - t, c.y - hy - 60]` (60 mm below
///     the crotch, the pelvis' bottom face, so it laps the thigh's top), `l = (y_0 - y_1) / (3/2 +
///     (m - 1) 2/3)`, chevron `k` (0 at the top) with its ends at `y_0 - k 2l/3` and its point `l /
///     2` below them, `h = l`; column `j` at depth `z_j = c.z + w_j hz(y) (j - K) / K`, `w_j = 0.7`
///     for `j >= K` (the centre column and those ahead of it) and `A.hip_tasset_rear_percent / 100`
///     for `j < K` (`hz(y)` the pelvis' half depth at the row's height `y` clamped to `[c.y - hy,
///     c.y + hy]`, linear from `half_extents.forward` at the top face to
///     `taper_bottom_half_forward` at the bottom face, or the top's when 0), row 0 at `y = y_0 - k
///     2l/3 - (l / 2)(1 - |j - K| / K)`, row 1 `b` below it, then rows in the fewest equal steps of
///     at most 20 mm down to the lower edge `l` below row 0, `36 * (R - 1) * 2K` vertices for `R`
///     rows. Every inner-face grid point of chevron `k` lies on one surface `x(y, z) = a_k + b_k (y
///     - y_k) - arc(z - c.z)`, `arc(d) = 200 - sqrt(200^2 - d^2)` (mm), `y_k` the height of its
///     centre column's row 0: straight down its height, one circular arc of radius 200 mm front to
///     back, so one evenly shaded plate.
///     `(a_k, b_k)` is `restingLine` (render/rigid_plate.hpp) over the grid points, heights `y -
///     y_k`, values `f + arc(z - c.z)`, with the floor `f = s + g_s`, `s` the `x` of the cast
///     along `-x` from `(c.x + 1000, y, z)` onto `{P_v, B, T}` and the seat form filled out toward
///     the hip balls (the solid of `seatJoinOutsideMm`; `B` the drawn right hip ball, the core
///     `k_hip_joint` part with radius `⌊min(r, r_thigh)⌋` mm as the base sphere draws it, `T` the
///     core right `k_thigh`); for `k > 0` the floor of a grid point at or above (within 1e-6
///     mm) chevron `k - 1`'s lower edge in its column is at least `x_{k-1}(y, z) + t + 1`. So at
///     every grid point the inner face lies at least `g_s` outside the cast set along `x` (to
///     1e-3 mm) and touches that floor at one grid point at least; the inner face of chevron `k
///     > 0` lies at least `t + 1` outside chevron `k - 1`'s inner surface along `x` at every
///     such lapped grid point. Each grid point's normal is the grid's own (central differences,
///     one-sided at the edges, pointing outward), the outer face `t` along it; no lap lift. That
///     clearance is along `x`, not along the tilted normal the upper plate's outer face is
///     extruded on: across the plates it is smaller, and at the wing ends the lower chevron's
///     inner face meets the upper one's outer face (measured, not promised: a clearance of about
///     0.2 mm on the medium and an overlap of about 0.1 mm on the heavy, hidden under the lower
///     plate). Lit for `k > 0`
///     (the taper and lip of every lit chevron). The plate stands off the pelvis side above the
///     hip (measured, not promised: up to 72.8 mm on the medium and 75.9 mm
///     on the heavy at a grid point); between grid points the cast set may bulge toward the inner
///     face (not bounded by the construction);
///   - `k_thigh` (`L = |b - a|`, `u` the unit direction `a -> b`, `R_b` its end radius, casts onto
///     `{the core part}`): armour empty when `m = A.thigh_chevrons == 0`, else `m` down-pointing
///     seated chevrons on its front-outer side by the upper arm's rule below, but over `[x_0, x_1]
///     = [L / 4, L - min(R_b / 2, L / 3)]`, columns at the angle `φ_j = 0.4 π (j - K) / K` from `d`
///     (`unit(0.6, 0, 1)` made orthogonal to `u`: forward and outward) toward `w = cross(u, d)`
///     normalised (a true angle: `d` and `w` are orthonormal), each grid point cast from `a + along
///     u + 1000 (cos φ_j d + sin φ_j w)` toward the axis; base offset `g_s`; lit for `k > 0`; the
///     first chevron unlifted (all three rows at offset `g_s`: its top edge lies on the thigh,
///     nothing laps it from above), each further one lifted as every seated chevron; no plate on
///     the back of the thigh;
///   - `k_upper_arm` (`L = |b - a|`, `u` the unit direction `a -> b`, `R_b` its end radius, casts
///     onto `{the core part}`): armour empty when `m = A.upper_arm_chevrons == 0`, else `m`
///     down-pointing seated chevrons on its outer side over `[x_0, x_1] = [0, L - min(R_b / 2, L /
///     3)]` along `u`: `l = (x_1 - x_0) / (3/2 + (m - 1) 2/3)`, chevron `k` (0 at the top) with
///     its ends at `x_0 + k 2l/3` and its point `l / 2` below them, `h = l`; column `j` at the
///     parameter `φ_j = 0.35 π (j - K) / K` from `o` (`+x` made orthogonal to `u`) toward `w` (`+z`
///     made orthogonal to `u`; `o` and `w` are each orthogonal to `u` but not to each other, so
///     `φ_j` is a parameter, not a true angle), row 0 at along `x_0 + k 2l/3 + (l / 2)(1 - |j - K|
///     / K)`, rows 1 and 2 `b` and `l` further along; each grid point cast from `a + along u + 1000
///     (cos φ_j o + sin φ_j w)` toward the axis (`-(cos φ_j o + sin φ_j w)`); base offset `g_s`
///     along the hit's surface normal; lit for `k > 0` (chevron 0's ends start level with the
///     shoulder joint's centre, right below the pauldron's lower edge, so no mail band shows
///     between them at rest);
///   - `k_forearm`, with `H = forearmHull(suit, k_right)` (unbound/modelling/suit/forearm_hull.hpp,
///     rest body frame; mesh axes `(x, y, z) = (right, up, forward)`): armour `buildTubeShell({a,
///     a + H.axis * H.front_along, H.side, H.elbow_outer_radius, k_forearm_hull_arc,
///     k_forearm_hull_facets, H.thickness, H.tip, k_primary, H.front_outer_radius})`: 144
///     vertices, conic, wrapping over the top of the forearm, the facet boundary at the shell's
///     `side` its ridge (`forearmRidgePoint`); its tip vertex lies `H.tip` behind `a` along
///     `-H.axis`;
///   - arm clearance: at rest every `k_shoulder_joint`, `k_upper_arm` and `k_forearm` armour
///     vertex moved into the body frame lies at least `k_stow_gap - 1 mm` from every stow solid and
///     outside every orb's cavity (`|v - c| >= R + k_pack_orb_gap_mm`, as the torso clause); its
///     column clearance is measured, not promised: the rest columns run through the arms' own
///     core parts, the pauldron and the shoulder shell (the arms move, so they are not a
///     blocker);
///   - `k_shin` (`R_a` its radius, `R_b` its end radius, `L = |b - a|`, `u` the unit direction `a
///     -> b`, `r(x) = R_a + (R_b - R_a) x / L` the cone's radius at along-coordinate `x` from `a`,
///     `f` the frame's `+z` made orthogonal to `u`, `s = unit(cross(u, f))`, `n =
///     A.shin_chevrons`): armour the closed greave `buildTubeShell({a + R_a u, b, -f, R_a + t, 1,
///     8, t, -R_a, k_primary, R_b + t})` (192 vertices; its inner face on the conic undersuit, the
///     knee-pit notch at the back); then `72 K n` chevron vertices: a stack of `n` up-pointing
///     chevrons running from `L / 6` above `a` (along `-u`) to `b`; with `Sp = 7 L / 6` the
///     stack's length and `l = Sp / (3/2 + (n - 1) 2/3)`, chevron `k` (0 at the top) has its point
///     `k 2l/3` below the stack's top, is `l` tall with its ends `l / 2` below its point (`drop =
///     -l / 2`), so it spans `3l/2` along the shin and two neighbours lap by `l / 3` at every `x`;
///     each a `buildChevron` of span 0.8, `thickness = t`, `lift = 2 t` in a virtual box centred on
///     the stack's mid point, of half extents `(rho_k, Sp / 2, rho_k)`, `rho_k = r(x_k) + t` with
///     `x_k` the along-coordinate of its mid-height (`3l/4` below its point) clamped to `[0, L]`,
///     whose
///     `+y` is `-u` and `+z` is `f` (each chevron seated on the greave's outer face at its height;
///     the lowest ends at `b`), each lower chevron outside the one above, the lips of all but the
///     topmost `k_emissive` (`12 K (n - 1)` vertices); then with `A.shin_shell` the shin shell
///     `buildShellPlate` (render/plate_mesh.hpp), one up-pointing chevron from over the knee to
///     the foot, 6 rows x 9 columns: `c = |j - 4| / 4`, `top(c) = -L / 6 + c L / 5`, row `i` at
///     `x_ij = top(c) + (L - top(c)) i / 5`, column `j` at angle `φ_j = 0.3 π (-1 + j / 4)` from
///     `f` toward `s`, `p_ij = a + x_ij u + (r(x_ij) + 4 t + k_shell_gap) (cos φ_j f + sin φ_j s)`,
///     `r` clamped to `R_a` above `a`, `n_ij` that radial direction; `thickness = t`, `layer_gap =
///     k_shell_layer_gap`, `inset = k_shell_outer_inset`, `standoff = 3 t + k_shell_gap` (the posts
///     reach into the greave and end within it; above `a` a post may end short of it),
///     `standoff_half = k_shell_standoff_half_share t`, tone `k_primary`, standoffs `k_undersuit`,
///     the shell's glow, its side rim 20 mm (at most 0.85 of the shortest chord between columns)
///     so it shows from the front about as wide as the chest's rim. Every plate vertex lies at
///     least `4 t + k_shell_gap - 1.5 mm` off the cone: the cast points exactly that plus 1.5 mm,
///     the rim's points on chords sagging up to 1.5 mm; so the shell clears the chevrons;
///     no `k_secondary` vertex. Thruster clearance: at rest, with `rays` the checked rays of `v`
///     and every orb of `suitThrusters(suit)` (centre `c`, radius `R`), every armour vertex `v`
///     moved into the body frame has `exhaustCarveMm(rays, v) <= 0` and
///     `|v - c| >= R + k_pack_orb_gap_mm` (animation/thruster_housing.hpp; it holds by the
///     distances, nothing is carved). Base the undersuit alone; no housing on any part of any
///     suit;
///   - `k_foot` (every suit): base `k_primary` vertices, a `buildCappedLoft` (smooth wall,
///     flat heel and toe discs) of `S` points per ring, `S` being `loftSegments(rings, quality)`
///     rounded up to a multiple of 8,
///     through rings inscribed in the core foot box with half sizes
///     grown by `γ = min(drawnInflation(k_shin, inflation), ⌊inflation - (1 - 1 / sqrt 2) rho⌋)`
///     (mm) (centre kept; `inflation` the suit row's, `rho` the drawn foot's `rounding`: the second
///     term keeps the rings' points on the grown box's edges inside the drawn foot's rounded
///     edges), running along local `forward` from its rear face to its front face, its lowest
///     vertices on its bottom face (the flat sole), so the boot's half sizes grow from the light to
///     the medium to the heavy. So `S` is never lower at `k_ultra` than at `k_high`, every ring
///     vertex lies on its ring's ellipse and the two cap centres (the capped loft's end fans) are
///     the centres of the rear and the front ring. When `bootCarved(box, section, joint, heel,
///     quality)` (render/boot_form.hpp), the base is instead `buildCarvedBootMesh` with the same
///     arguments and the style's tone: the boot less a round socket about each of its own heel orbs
///     and less each orb's firing cone. Here `box` is the grown boot box above, `section` is
///     `k_octagon` for the faceted boot, `k_nosed` for the skin boot and `k_round` otherwise (the
///     round solids ease the taper across each inner profile ring, so near such a ring their
///     surface lies off the loft's ring by the bound `bootEasedRingAt` states), and `heel` is the
///     `k_right` entries of `suitThrusters(suit)` with role `k_heel_outer` or `k_heel_inner` (the
///     left boot is the mirrored right one). The ring-point, cap and sole clauses then do not apply
///     to that base. It is closed, with unit normals, within `k_suit_mesh_vertex_max`, and every
///     vertex lies at least `R + k_pack_orb_gap_mm - cell` from each of those orbs' centres (`R`
///     the orb's radius, `cell = k_boot_cell_mm * meshCellScale(quality)`). Otherwise the loft is
///     unchanged. On the shipped suits the medium and heavy boots are carved and the light's are
///     not. Armour empty unless `A.boot_shell`, then the boot shell
///     `buildShellPlate` of 4 rows x 5 columns on the boot box (centre `C`, half sizes `H`, sole
///     `C.y - H.y`, rear `C.z - H.z`): row `i` at foot-profile along `α_i` in
///     `{0.35, 0.55, 0.75, 0.95}`, whose ring
///     interpolates the boot's profile rings linearly between its neighbours (half width `A = H.x
///     width(α)`, half height `B = H.y depth(α)`, centre `(C.x, sole + B, rear + 2 H.z α)`, as the
///     boot places its rings); column `j` at across share `σ_j` in `{-0.7, -0.35, 0, 0.35, 0.7}`;
///     `p_ij` = ring centre `+ (σ_j A, B sqrt(1 - σ_j^2), 0) + k_shell_gap n_ij`, `n_ij =
///     unit(σ_j / A, sqrt(1 - σ_j^2) / B, 0)` (the ellipse's normal); the shape as the shin
///     shell's, its glow too, but `standoff = k_shell_gap`. Every base and armour vertex inside the
///     drawn foot part of `suitBody(suit)` (`bodyPartOutsideMm <=
///     k_suit_mesh_envelope_tolerance_mm`); the thruster clearance clause of `k_shin` holds for the
///     armour;
///   - each layer of a left part is its right twin's (the same kind on `k_right`) mirrored in
///     `x`: the same vertices in the same order with `position.x` and `normal.x` negated, a mail
///     tone's axis mirrored (`k_pos_x` and `k_neg_x` swap; every other tone kept), `skin_ring[1]`
///     negated on every vertex with the mail bit (ring vertices and flat copies alike; `skin_t_mm`
///     and `skin_girth_mm` kept), and every triangle's second and third index swapped.
///   In the bone's frame `+x` is the elbow's and knee's hinge axis, which the posed bone keeps on
///   the limb's side while the limb is bent (`detail::limbFrames`), so no armour turns around its
///   limb. Deterministic: two calls give identical meshes.
///   These clauses hold for every `SuitMeshStyle`; only the Skin clause varies with `style.skin`,
///   `style.helmet` changes only the `k_head` part: its base, and
///   `style.armour` other than `k_scale_plates` replaces every armour clause above by its block
///   below, `k_grown_muscle` the anatomy bases too and `k_faceted_plates` the `k_foot` base.
///   Every clause not about armour or anatomy bases (mail tones, mirror rule, vertex budget with
///   its `k_head` exception, unit normals, winding, determinism) holds for every armour style but
///   as the `k_grown_muscle` block states. With `style.armour == k_grown_muscle` (`U` the plain
///   `undersuitOutsideMm(suit, i, ·)`):
///   - every part's armour is empty, on every suit;
///   - the base of every `hasAnatomy` part is `buildCoreSkinPartMesh(suit, i)`
///     (render/core_muscle.hpp) in place of `buildUndersuitPartMesh`, with the Skin clause's tones;
///     every other base as above;
///   - every skin vertex lies within `coreMuscleReachMm(suit, kind) + coreSkinCellMm(suit, i)`
///     outside the drawn part `suitBody(suit)[i]` (on `k_pelvis` the reach covers the glutes the
///     skin carries, on `k_yoke` the neck fillets), or on `k_chest` within `coreSkinCellMm(suit,
///     i)` of the spine ridge, which the chest's skin carries;
///   - `k_backpack`: base the arm pads alone (`buildArmPadMesh(·, chest_joint, quality,
///     ArmPadShading::k_smooth)` of every `armSockets(suit)` entry, in that order), armour empty:
///     the ridge is the chest skin's;
///   - `k_foot` on every suit: base a closed smooth `buildLoft` of `S` points per ring, `S` being
///     `loftSegments(rings, quality)` rounded up to a multiple of 8, through the rings of the
///     `k_foot` clause, so its ring vertices are the wall vertices of the `k_foot` clause's base,
///     in the same order; every vertex `mailTone(k_undersuit, k_pos_z)` with `bakeSkinRing(base,
///     k_pos_z)`'s `skin_t_mm`; ring laid per loft ring: ring point `j` has `phi = 2 pi j / S`
///     about its own ring, on the right foot, sin phi negated on the left by the mirror rule, the
///     fan centres keeping the bake's ring, and every vertex's `skin_girth_mm` the largest ring's
///     perimeter, so the scales shrink evenly to toe and heel. Its lowest vertices lie on its
///     bottom face. Every base vertex lies inside the drawn foot part as the `k_foot` clause
///     states. A carved boot (the `k_foot` clause's `bootCarved`, section `k_nosed`: heel and toe
///     close in a dome, without the flat end faces) has that
///     clause's `buildCarvedBootMesh` base instead, with the same tone and `skin_t_mm` bake and
///     `bootSkinRing(box, base)` in place of the per-loft-ring layout: each vertex's `phi` is its
///     angle about the boot ring at its own place along the boot, sin phi negated on the left,
///     and every `skin_girth_mm` the largest profile ring's ellipse perimeter;
///   - the Skin clause's tones, ring bake and flat faces read the core skin, not the plain
///     undersuit (so the anvil box maps the anvil the `k_chest` skin carries), and the
///     foot wears them too, as its clause above states; the thigh
///     and shin are not joined, so each keeps its own girth and its pattern's cells one size; a
///     `k_forearm` skin vertex past the host's end `b` along its axis stays plain `k_undersuit`,
///     so no pattern pinches on the domed wrist end;
///   - clearance at rest: every skin vertex with `U > 1 mm` (a muscle's, not plain skin) of
///     `k_chest`, `k_abdomen`, `k_pelvis`, `k_yoke`, `k_thigh` lies outside every
///     checked column (`exhaustCarveMm(checked rays of v, v) <= 0`), except a `k_pelvis`
///     vertex of the seat form (`seatFormOutsideMm <= k_seat_blend_mm / 4`, the anatomy-base
///     clause above), which lies at most `k_seat_column_overlap_mm` inside one; and every such
///     vertex of those kinds and `k_upper_arm`, `k_forearm`, `k_shin`, the seat form's included,
///     lies at least `k_stow_gap - 1 mm` from every stow solid and `k_pack_orb_gap_mm` outside
///     every orb; it holds by the table's and the seat form's values, nothing is carved;
///   - the bases of one suit's `hasAnatomy` parts together have at most
///     `k_core_skin_suit_triangle_max` triangles.
///   - `shell` is empty for every part of every style and suit but this style's `k_heavy`; there
///     it is non-empty exactly for `k_chest`, both `k_shoulder_joint`, both `k_shin`, both
///     `k_foot`, each one dome (`buildDomeShell`, render/dome_shell_mesh.hpp) of
///     `k_core_dome_rings` x `k_core_dome_segments`, `k_core_dome_thickness_mm`, every vertex
///     `k_emissive`, drawn translucent with `SkinPattern::k_milk_shell`, so a dome is a milky body
///     of the palette's player colour. No part has a band. A left part's layers are its right
///     twin's mirrored (the mirror rule above). Each grid point `(rho, θ)`, `rho = ring /
///     k_core_dome_rings`, `θ = 2 π j / k_core_dome_segments`, has a spoke; its floor is where the
///     spoke, cast inward, first stands `lift = g + H (1 - rho²)` off the site's outside function
///     `F` by the first-order distance `D = F / max(|∇F|, 0.05)` (central differences, half step
///     0.5 mm), settled in at most 120 steps of 0.5 mm and never closer than `F = 0.5`; `g =
///     k_core_dome_gap_mm`. Shipped
///     sites (right side), in the bone frame: chest: spokes along `+z` through `c + (0.7 hx rho cos
///     θ, 0.15 hy + 0.55 hy rho sin θ)`, outside `coreSkinOutsideMm(suit, chest)`, `H = 0.12 hz`;
///     shoulder (`k_shoulder_joint`, which rides the upper-arm bone; `J`, the cap frame `n_c`,
///     `e_x`, `e_y` as the shoulder armour's): spokes from `J` along `cos(0.22 π rho) n_c +
///     sin(0.22 π rho)(cos θ e_x + sin θ e_y)`, outside the least of the drawn ball and
///     `coreSkinOutsideMm(suit, upper arm)`, `H = 0.1 r`; at rest every shell vertex stands at
///     least `k_core_dome_socket_clear_mm` off the `armSockets` roots' joint balls;
///     shin (`a`, `u`, `L`, `f`, `s` as the `k_shin` clause): spokes from `a + L (0.45 + 0.3 rho
///     sin θ) u` along `cos φ f + sin φ s`, `φ = 0.3 π rho cos θ`, outside `coreSkinOutsideMm(suit,
///     shin)`, `H = 0.25 r(0.45 L)`;
///     boot: no cast: the floor is the point at along `α = 0.7 + 0.2 rho sin θ`, across `σ = 0.5
///     rho cos θ` of the boot box's interpolated profile ring (half width `A(α)`, half height
///     `B(α)`) moved `lift` along the ellipse's normal, which lies in the ring's plane (`z` 0), the
///     spoke from the sole under `α = 0.7` to it, `H = 0.2 B(0.7)`. So every shell vertex lies
///     forward of the ankle joint's centre, every shell vertex within the half width `H.x` of the
///     boot's widest section of its centre across, and every inner grid point outside the boot's
///     cross-section through its own `z` by at least `g - 0.5 mm` (section, not surface);
///     Every dome stays on one bone's solids: it assumes no surface shared across a joint.
///     The heights along the spokes are stretched smooth over the floors: the outer ring stays on
///     its floors, every inner point on or above its own, so a dome bridges the grooves between
///     muscles instead of following them; a few free passes then round the creases and the whole
///     dome rises by what they took off. So at every inner-face grid point of a cast site `D >=
///     g - 0.6 mm`, `F > 0` and `F <= k_core_dome_standoff_max_mm`; on its outer ring, which the
///     settling's stop places and the free passes only raise, `D >= lift - 0.6 mm = g - 0.6 mm`
///     and `F <= k_core_dome_rim_standoff_max_mm`. An inner point stands on or above its floor,
///     so `D >= lift` is not implied there. Normals are the grid's differences; two neighbouring
///     grid
///     vertices turn at most `k_core_dome_turn_max_deg`. At rest the shell's surface, between its
///     vertices too, lies outside every orb cavity, at least `k_stow_gap - 1 mm` from every stow
///     solid and outside every firable column.
///   With `style.armour == k_faceted_plates`, `M = mercArmour(suit)`, `e = k_merc_edge_share`,
///   every piece named by its flag in `M` (render/merc_armour_mesh.hpp):
///   - armour empty exactly for `k_jaw`, `k_neck`, `k_yoke`, `k_backpack` (base as before: the
///     pack ridge and the sockets), every joint kind but
///     `k_shoulder_joint`, `k_hand`; `k_head` (whatever `style.helmet`);
///     `k_foot` without `M.boot_shell`; `k_abdomen`, `k_pelvis`, `k_upper_arm`, `k_thigh` without
///     their flags; `k_shoulder_joint` without `M.shoulder_plates`;
///   - `k_foot` (every suit): base `k_primary` vertices, a closed `buildFacetedLoft` boot shell
///     (8 points per ring) through the rings of the `k_foot` clause above, so every vertex of
///     this base lies on a ring point or a cap centre of that clause's smooth base and the bounds,
///     the sole and the growth stated there hold for it; hard-edged, the same at every `quality`.
///     A carved boot (the `k_foot` clause's `bootCarved`, section `k_octagon`) has that clause's
///     `buildCarvedBootMesh` base instead, `k_primary`: the same eight-sided solid, cut; its
///     vertices are shared and their normals the solid's gradient, so it is not hard-edged, and
///     its cell follows `quality`;
///   - tones: no armour vertex `k_secondary` or `k_emissive`, none with a mail bit; every armour
///     vertex `k_primary` but the undersuit-toned standoffs of the shoulder, shin and boot
///     shells; `k_tone_self_glow_bit` set on exactly the forearm and shin tubes' vertices (not on
///     the heavy's shin shell);
///   - edged tubes (`buildEdgedTube`, thickness `t`, in the part's bone frame, `a`, `b`, `u` the
///     unit direction `a -> b`, `L = |b - a|`, `r(x)` the core cone's radius at along-coordinate
///     `x`, `R_a` and `R_b` its end radii, `arc = 1` but for the thigh): forearm from `s_0 =
///     k_joint_draw_share H.tip` to `H.front_along` along `H.axis` (`H = forearmHull(suit,
///     k_right)`, moved into the bone frame), outer round radius the hull's outer radius, linear
///     from `H.elbow_outer_radius` at `a` to `H.front_outer_radius` at `H.front_along`, `edge` =
///     `+x` made orthogonal to the axis, 32 segments: the hull's ridge line (`forearmRidgePoint`,
///     45 degrees from `edge`) lies on the round part within 0.5 mm, so the forearm's mounts keep
///     their seats; shin from `R_a` to `L`, radius `r(x) + t`, `edge` = `+z` made orthogonal to
///     `u`; upper arm from `L / 10` to `L - min(R_b / 2, L / 3)`, radius `r(x) + g_s + t`, `edge` =
///     `+x` made orthogonal to `u`; thigh from `L / 4` to `L - min(R_b / 2, L / 3)`, radius `r(x) +
///     g_s + t`, `edge = unit(0.6, 0, 1)` made orthogonal to `u`, `arc = 0.75`;
///   - grid plates: the shin and boot shells' offsets are `mercRidgeOffset`'s, rise `t`, `σ` the
///     across share from the ridge column; the torso and shoulder plates and the chest and
///     shoulder shells lie on planes instead (below). No plate has a gap, groove or strip;
///   - torso plate (`buildShellPlate` single layer, thickness `t`, normals `+z`, ridge column the
///     middle one of 5, `x_j = σ_j hx(y)`, heights relative to the part's centre): every grid point
///     lies on the piece's planes, one per facet, at depth `peak - a |x| - b |y - y_r|`, not on the
///     cast surface, `b` the upward slope above `y_r` and the downward slope below it (two values
///     on the chest). `a` and `b` follow the core's fall from the ridges to the edge plus `t` over
///     the run, at least 0.14; `peak` is the lowest that keeps the planes `g_s` in front of the
///     core and of the base's front vertices inside the footprint, so no undersuit shows through.
///     A piece without a ridge row is two planes either side of the keel, tilted as the part's
///     front. Chest, `σ = (-0.9, -0.45, 0, 0.45, 0.9)`, 5 rows from `hy - rho / 4` to `-hy + rho`
///     with the ridge row `y_r = 0.1 hy` in the middle and one row halfway to each edge: one
///     continuous plate, four flat facets, highest where the ridges cross. Abdomen, `σ = (-0.85,
///     -0.45, 0, 0.45, 0.85)`, 3 rows from `hy - rho / 4` to `-hy + t`, keel only. Pelvis, the
///     abdomen's `σ`, 3 rows from `hy - t` to `-hy + 2 t`, keel only, the shares scaling linearly
///     to `0.45 σ` at the bottom row, its casts onto the core pelvis and the seat form. The
///     abdomen's and pelvis' outer `σ` of 0.85 are trimmed from 0.9;
///   - every torso piece and the shoulder plate carry after their grid a closed wedge
///     (`plateSkirt`, `k_primary`): walls from the plate's rim straight back to the part's centre
///     plane, a back face and a lid, so no background shows between plate and body;
///   - shoulder plate (`M.shoulder_plates`): single layer, two planes in the cap frame, 3 rows x 3
///     columns, rows at `0.9 B_y`, `-0.1 B_y`, `-1.1 B_y`, `u = (-1 + j) sin(0.4 π) r` along `e_x`,
///     height `P - a |u|` along `n_c`, `a = max(0.14, t / w)`, `w = sin(0.4 π) r`, `P` the lowest
///     keeping `g_s` over the drawn ball `D` and the core upper arm with its radius `r_a` grown by
///     `g_s + t + e (r_a + g_s
///     + t)`, rounded up to a whole mm (the upper-arm tube's apex radius), sampled under the
///     footprint;
///   - heavy shells, 3 rows x 3 columns, ridge column 1; the shin and boot shells double layer.
///     Chest shell after the chest plate and its wedge, one slab `2 k_chest_shell_layer` thick,
///     rows `0.55 hy`, `0.1 hy`, `-0.35 hy`, `x = (-1 + j) 0.6 hx(y)`, on the plate's planes lifted
///     `2 t + k_shell_gap` along `+z`: a parallel gap `t + k_shell_gap` off the plate's outer face,
///     standoffs that long and `k_primary`, its side faces lit as its outer face. Shoulder shell
///     after the plate's wedge, one slab `2 t` thick on the plate's planes lifted likewise,
///     standoffs `t + k_shell_gap`. Shin shell after the tube, `x_i = L (0.2 + 0.3 i)`, `φ_j = (-1
///     + j) 0.3 π` from the shin's `edge`, each point at radius `(1
///     + e)(r(x_i) + t) + k_shell_gap` plus the rise, normal radial, `standoff = e (r(x_1) + t) +
///     k_shell_gap`, layers `t`. Boot shell as the `k_foot` clause, without its glow, with `α_i` in
///     `{0.35, 0.65, 0.95}`, `σ_j` in `{-0.7, 0, 0.7}`, the rise added along each normal. The shin
///     shell's end faces carry radial normals, as a tube's;
///   - envelope: every armour vertex in the body frame lies within `mercArmourReachMm(suit, kind) +
///     k_suit_mesh_envelope_tolerance_mm` of the part's primitive solid (forearm and shin: the
///     capsule of the envelope clause above, measured, not promised, as there; shoulder: `{D, U}`,
///     `U` the drawn upper arm of `suitBody(suit)`; pelvis: the core pelvis with the hip balls,
///     thighs and the seat form, at rest); the head's armour is held to no envelope; the foot's
///     armour lies inside the drawn foot. Of the pelvis plate's 408 vertices 8 lie inside a glute,
///     hidden in the base, by up to 18.5 mm (medium) and 10.8 mm (heavy) of `seatFormOutsideMm`
///     (measured, not promised; the skirt's back face, `plateSkirt`, lies on the plane through the
///     pelvis' centre, which the glutes' fronts cross; the light has no pelvis plate);
///   - clearance at rest, of the surfaces and not only the vertices: every `k_chest`, `k_abdomen`,
///     `k_pelvis`, `k_thigh` armour point outside
///     every firable column, at least `k_stow_gap - 1 mm` from every stow solid, outside every orb
///     cavity; every `k_shoulder_joint`, `k_upper_arm`, `k_forearm` point the stow and orb clauses
///     (their column clearance measured, not promised); `k_shin` and `k_foot` the `k_shin` thruster
///     clearance;
///   - ridges, outer faces: on the boot shell's first row the ridge column's top lies `2 t` above
///     the scale-plate shell's body-side face at the same place (that plate's own edge is
///     bevelled); the shin shell's peak stands its plain stack plus
///     `t` off the surface it is placed on; the chest shell's peak stands
///     `t + k_shell_gap + 2 k_chest_shell_layer` above the chest plate's.
/// \pre `suit` valid; every field of `style` a declared enumerator; `quality` a declared
///   enumerator.
/// \detail Equals `buildSuitMeshes(suit, Gender::k_male, style, quality)`.
/// \todo ISSUE 26-10-24-00 Torso chevron lips and wing ends read poorly from above and far
/// \todo ISSUE 26-10-24-01 Torso armour contract and tests loose off the shipped layouts
/// \todo ISSUE 26-10-24-04 Arm armour: medium cap reads as a decal, shoulder armour in firable
/// columns
/// \todo ISSUE 26-10-18-13 Heavy silhouette and scene-viewer shot gaps
/// \todo ISSUE 26-11-16-11 DEEP hip and shoulder shots: small leftovers
/// \todo ISSUE 26-11-16-13 Thruster firing positions redone with the seat form and the final roots
[[nodiscard]] std::array<SuitPartMeshes, k_body_part_max> buildSuitMeshes(
    suit::SuitType suit, render::SuitMeshStyle const& style,
    render::MeshQuality quality = render::MeshQuality::k_high);

/// \brief Whether `buildSuitMeshes` builds the `k_backpack` part (the pack ridge or spine ridge,
///   its chevrons and the arm sockets or pads), the costly part that depends on neither gender.
enum class SuitPackBuild : std::uint8_t {
    k_built,    ///< every part, as the contract states
    k_skipped,  ///< every `k_backpack` part's base, armour and shell empty, every other part equal
};

/// \brief The vertices of the female MERC chest plate (the gem): the first vertices of the chest's
///   armour in `buildSuitMeshes(suit, Gender::k_female, ...)` with `k_faceted_plates`; the heavy's
///   chest shell and its standoffs follow them.
inline constexpr std::size_t k_merc_female_chest_plate_vertices = 324;

/// \brief The vertices of the female DEEP breastplate: the first vertices of the chest's armour in
///   `buildSuitMeshes(suit, Gender::k_female, ...)` with `k_scale_plates`, its right half then its
///   left; the chest chevrons and the heavy's chest shell follow them.
inline constexpr std::size_t k_deep_female_breastplate_vertices = 2232;
/// \brief The vertices of the female DEEP chest shell: the last vertices of the chest's armour in
///   `buildSuitMeshes(suit, Gender::k_female, ...)` with `k_scale_plates` on a suit whose layout
///   has `chest_shell` (the chest chevrons lie between the breastplate and them); the last 144 of
///   them are its four standoffs.
inline constexpr std::size_t k_deep_female_chest_shell_vertices = 11232;

/// \brief `suit`'s meshes on the body of `gender` in mesh style `style` at `quality`, in part order
///   of `genderCoreBody(suit, gender)` (the male part order). With `pack == k_skipped` every
///   `k_backpack` part is empty (base, armour, shell) and every other part equals the
///   `k_built` result's; with `k_built` the `k_backpack` parts are equal for both genders.
///   - `Gender::k_male`: exactly `buildSuitMeshes(suit, style, quality)`: every part's base, armour
///     and shell, every vertex field and index.
///   - `Gender::k_female`, `k_grown_muscle`: the grown-muscle clauses on `genderCoreBody(suit,
///     k_female)` and `genderBody(suit, k_female)`, the skin `buildCoreSkinPartMesh(suit,
///     k_female, i)` and every site cast outside `coreSkinOutsideMm(suit, k_female, ·)`, except:
///     - the bases together have at most `k_female_core_skin_suit_triangle_max` triangles;
///     - envelope: on `k_pelvis` every skin vertex lies within `coreSkinCellMm` of the female
///       undersuit pelvis's solid (`coreSkinOutsideMm(suit, k_female, ·)` there) in place of the
///       reach clause; on `k_chest` within `coreMuscleReachMm(suit, k_chest) + coreSkinCellMm`
///       outside `smin(drawn chest, eggFormOutsideMm(bustForm(suit), ·), bustBlendMm(suit))`, or
///       within a cell of the ridge;
///     - clearance: a `k_pelvis` seat vertex (`femaleSeatOutsideMm <= k_female_seat_blend_mm / 4`)
///       lies at most `k_female_seat_column_overlap_mm` inside one checked column; on the light,
///       a `k_pelvis` skin vertex lies outside every orb (`|v - c| >= R`) in place of `R +
///       k_pack_orb_gap_mm`; every other clause as the male's;
///     - heavy shell: the `k_chest` shell is two domes, the right one then its mirror (the mirror
///       rule), each with the dome clauses of the chest site against `coreSkinOutsideMm(suit,
///       k_female, chest, ·)`; with `B = bustForm(suit)`, `x_b = B.center[0]`, `y_b =
///       B.center[2]` (body frame), the ray along `+z` from each breast's apex `(±x_b,
///       B.center[1] + B.radii[1], y_b)` crosses a dome; each dome closed on its own, and the
///       two apart: every vertex of the right dome has `x > 0` in the chest's bone frame, so
///       the valley's skin shows between them. Shipped rule: spokes along `+z` through `(x_b +
///       0.8 ρ B.radii[0] cos θ, y_b + 0.8 ρ B.radii[2] sin θ)` (bone frame, `x_b` and `y_b`
///       less the joint), `H = 0.12 hz`.
///   - `Gender::k_female`, `k_scale_plates`: the scale-plate clauses of `buildSuitMeshes(suit,
///     style, quality)` on `genderCoreBody(suit, k_female)` and `genderBody(suit, k_female)` in
///     place of `suitCoreBody(suit)` and `suitBody(suit)` (every "drawn" and "core" part there is
///     the female one, the reach still `armorReach(armorLayout(suit), kind)`), except:
///     - the base of every anatomy part is `anatomyBaseMeshes(suit, Gender::k_female, style)[i]`;
///     - armour and shell are non-empty on exactly the parts where the male's are;
///     - `k_chest` (in place of the breastplate, chest cascade and chest shell clauses): the
///       breastplate, then the chest chevrons, then with `chest_shell` the shell. Every cast
///       lands on a level surface `F = d` of `F = smin(bodyPartOutsideMm(core chest, ·),
///       eggFormOutsideMm(bustForm(suit), ·), bustBlendMm(suit))`, the surface `d` outside the
///       chest smoothly joined with both breasts (`smin(f, g, k) = min(f, g) - max(k - |f - g|,
///       0)² / (4 k)`, as in render/anatomy_mesh.hpp); the hit lies on the cast's ray, so a front
///       cast keeps its `(x, y)` and the surfaces of two levels never cross, also not in the
///       valley between the breasts. A cast stops within 0.01 mm of its level (`surfaceHit`,
///       render/surface_hit.hpp), so a cast point's `F` is its level to that tolerance. In the
///       chest's bone frame, `c`
///       the chest part's `a` minus the joint (`c.x = 0`), `hx(y)` its half width at height `y`
///       relative to `c`, `hy`, `ρ` its half height and rounding, `B = bustForm(suit)` with
///       semi-axes `rx`, `ry`, `ru` and `rd` (down), `x_b = B.center[0] - joint.right`, `y_r =
///       B.center[2] - joint.up - c.y`, `m = bustBlendMm(suit) / 4`, `s = 22°`, `g =
///       k_plate_seat_gap`:
///       - breastplate: the first `k_deep_female_breastplate_vertices` vertices. Every grid point
///         has an inner corner, its cast onto `F = g`, and an outer corner, the same cast onto `F
///         = g + t`. Its right half is a grid of 11 rows x 9 columns. Rows at `y`: `hy - ρ / 4`;
///         `hy - ρ`; `y_r + ru + m`; `y_r + r sin(k s)` for `k = 3 .. -3` (`r = ru` for `k >= 0`,
///         else `rd`; the row's width share `w = cos(k s)`); the floor `max(y_r - rd - m, -hy + ρ /
///         5)`, below the bust's lowest point `y_r - rd` on every suit (`w = 0` on the four rows
///         off the bust). Columns, with `e = 0.85 hx(y)`: the midline `x = 0`; for `n = 1 .. 7` the
///         front cast at `x = (1 - w) e n / 8 + w (x_b + rx w sin((n - 4) s))` (spread evenly on a
///         flat row, `s` apart on the breast's arc on its centre row); the edge: on a row with `x_b
///         + rx w > e` the cast from the right toward `-x` at height `y` and depth `B.center[1] -
///         joint.forward`, which lands past the breast's flank `x_b + rx w`, else the front cast at
///         `x = e`. So the plate covers both breasts to below their lowest point and round their
///         flanks: seen from the front, no vertex of the chest base that lies on a breast
///         (`eggFormOutsideMm < 3 mm`, its normal's `z` above 0.2) is outside the plate's outline
///         or in front of its outer face;
///       - breastplate mesh: per half `12 * 10 * 8 + 6 * (2 * 8 + 10)` vertices; per grid cell
///         two triangles of the inner face and two of the outer face, split on the diagonal that
///         makes the outer face a ridge; side faces only along the top row, the floor row and
///         the edge column, none between cells and none on the midline. The winding follows the
///         grid's order, not the cell's shape. The left half is the right half mirrored across
///         `x = 0`, vertex by vertex and triangle by triangle (positions and normals with `x`
///         negated, the winding turned), so the plate is exactly mirror-symmetric and closed:
///         every edge is shared by exactly two triangles that run along it in opposite
///         directions, and the enclosed volume is positive. Each outer-face vertex carries the
///         normal of the surface `F = g + t` at its grid point (the plate's face is lit as one
///         smooth sheet with a valley between the breasts); inner and side faces carry their
///         flat normals;
///       - chest chevrons: the chest cascade clause's chevrons (the same count, ends, reaches,
///         point drops, heights, lap lift `2 t`, lips, base offset `g + t`; lit for `k > 0`),
///         each built as the breastplate is: a right half of `R` rows x 9 columns (`x = reach j
///         / 8`, `j = 0 .. 8`; rows at drop `q` = 0, `band = min(k_chevron_lip_band_mm, h / 3)`,
///         then the fewest equal steps of at most 20 mm down to the height `h`), `12 * 8 (R - 1)
///         + 6 * (16 + R - 1)` vertices, then its mirror image. A grid point is the front cast at
///         its `(x, y)`: the inner corner onto `F = g + t + 2 t (1 - q / h)`, the outer corner
///         onto the level `t` higher, on a lit chevron's row 0 `chevronLipRise(t)` less. So a
///         chevron bends over both breasts and dips into the valley, each is exactly
///         mirror-symmetric and closed as the breastplate is, and seen from the front every lip
///         is the same band along the chevron's top edge, unbroken through the midline. The
///         outer face of a lit chevron's row-0 cells is `k_emissive`; every other vertex is
///         `k_primary`;
///       - chest shell (heavy): the last `k_deep_female_chest_shell_vertices` vertices, the
///         chest shell clause's layers, standoffs, rim and glow on 9 rows x 17 columns. Its top
///         edge is the male shell's (`top(c) = y_e - D (1 - c)`, `c = |j - 8| / 8`); its lower
///         edge is `bottom(c) = f + D c / 3`, `f` the breastplate's floor height, so the shell
///         reaches round the underside of both breasts with a shallow point on the midline; rows
///         even between them, `x = (-1 + j / 8) 0.9 hx(y)`. Each grid point is the front cast at
///         its `(x, y)` onto `F = g + 4 t + k_shell_gap`, with that surface's normal: one dome
///         over both breasts, shallower in the valley than the plates below. Only the grid
///         points lie on that level: the rim's refined points (`buildShellPlate`) lie on chords
///         between grid points, and a chord across the dome dips below it. Every shell vertex
///         but the standoffs (the last 144) lies at `F >= g + 4 t`, the highest level a chest
///         chevron's outer corner is cast onto. The left half's grid points are the right
///         half's mirrored. A vertex whose flat normal lies within
///         `acos(0.8)` of the gradient of `F` at its position (or of its opposite) carries that
///         gradient (or its opposite) instead: the layers' faces are lit as smooth sheets, the
///         side faces keep their flat normals. The clause "over every chest chevron point the
///         shell's body-side surface stands at least `k_shell_gap - 1 mm` higher" is not
///         promised;
///     - `k_pelvis`: the cascade casts onto the core pelvis and `femaleSeatOutsideMm(suit, ·)`,
///       the tassets' floor casts onto `{P_v, B, T}` (the female hip ball and thigh) and the solid
///       of `femaleSeatJoinOutsideMm(suit, ·)`; no pelvis armour vertex lies deeper than
///       `k_suit_mesh_envelope_tolerance_mm` inside `femaleSeatOutsideMm`. The tassets hang
///       straight down from the hip flare, so they stand off the slimmer thigh like a short
///       skirt;
///     - envelope: the male clause on the female solids, the chest's solid `F` (all of the
///       chest's armour, shell included, within `armorReach(A, k_chest) +
///       k_suit_mesh_envelope_tolerance_mm`), the pelvis' with `femaleSeatJoinOutsideMm` in
///       place of `seatJoinOutsideMm`, and the hip tassets within `armorReach(A, k_pelvis) +
///       k_tasset_overhang_mm + 55 mm` of it at rest (measured 54.03 mm on the medium, 32.06 mm
///       on the heavy);
///     - clearance: the torso clearance clause, with a hip tasset vertex at most
///       `k_female_seat_column_overlap_mm` (render/female_form.hpp) inside one checked column
///       (measured 25.47 mm on the heavy, at a vertex).
///   - `Gender::k_female`, `k_faceted_plates`: the faceted clause of `buildSuitMeshes(suit, style,
///     quality)` on `genderCoreBody(suit, k_female)` and `genderBody(suit, k_female)` in place of
///     `suitCoreBody(suit)` and `suitBody(suit)` (every "drawn" and "core" part there is the
///     female one, the reach still `mercArmourReachMm(suit, kind)`), except:
///     - the base of every anatomy part is `anatomyBaseMeshes(suit, Gender::k_female, style)[i]`;
///     - armour is non-empty on exactly the parts where the male's is;
///     - the forearm tube is the male one (`forearmHull` is gender-independent);
///     - the pelvis plate casts onto the female core pelvis and `femaleSeatOutsideMm(suit, ·)`;
///     - the chest plate (in place of the 5-column chest clause) is a closed faceted solid, the
///       gem, the first `k_merc_female_chest_plate_vertices` vertices of the chest's armour. In
///       the chest's bone frame, `c` the chest part's `a` minus the joint, `hx(y)` its half width
///       at height `y` relative to `c`, `hy`, `ρ` its half height and rounding, `B =
///       bustForm(suit)` with semi-axes `rx`, `ry`, `ru` (right, forward, up) and `rd` (down),
///       `x_b = B.center[0] - joint.right - c.x`, `y_r = B.center[2] - joint.up - c.y`, `S` the
///       surface `smin(bodyPartOutsideMm(core chest, ·), eggFormOutsideMm(B, ·),
///       bustBlendMm(suit)) = 0`:
///       - extent: its right half is a grid of 5 rows x 4 columns. Rows `y ∈ {top, y_u, y_r, y_l,
///         floor}`: `top = hy - ρ / 4`, `y_u = min(y_r + 0.75 ru, (top + y_r) / 2)`, `y_l = y_r -
///         0.55 rd`, `floor = max(y_r - rd - bustBlendMm(suit) / 4, -hy + ρ / 5)`, so the lowest
///         row lies at or below the bust's lowest point `y_r - rd` on every suit. Columns `x ∈ {0,
///         x_b, x_b + 0.6 (e - x_b), e}` with `e = 0.9 hx(y)` on the rows `top` and `y_u`, `e = x_b
///         + 0.5 rx` on `floor`, and `e` the bust's flank on `y_r` and `y_l`;
///       - vertices: each stands on `S` and is lifted by `L + t`, `L >= k_plate_seat_gap` one
///         shared lift. A vertex of the columns `0`, `x_b`, the third and of `e` on `top`, `y_u`
///         and `floor` stands on the front cast at `(x, y)` (`c.z` on a miss) and is lifted
///         along `+z`. A flank vertex (`e` on `y_r`, `y_l`) stands on the cast from the right
///         toward `-x` at height `y` and depth `B.center[1] - joint.forward + 0.3 ry w` (`w` 1 on
///         `y_r`, `sqrt(1 - 0.55²)` on `y_l`) and is lifted along the surface normal there, so
///         the gem reaches round the bust's widest point; a flank cast that misses falls back
///         to the point `(c.x + x_b + rx w, y)` at that depth, lifted along `+x`. `L` is the
///         smallest lift, by bisection up to 80 mm, with which every facet lies at least
///         `k_plate_seat_gap + t` outside `S` at its barycentric samples in steps of 1/6: a plate
///         of thickness `t` under the outer face clears the body by the seat gap. When no lift
///         up to 80 mm clears, `L` is 80 mm and the clearance is not promised;
///       - facets: flat triangles, two per grid cell, each cell split along the diagonal that
///         runs toward the apex vertex `(x_b, y_r)`: eight facets meet at each apex, the valley
///         is the one crease along `x = 0`. The left half is the right half mirrored, vertices
///         and diagonals alike, so the plate is mirror-symmetric across `x = c.x` (every vertex
///         has its mirror image within 0.01 mm);
///       - behind its rim the gem is closed by walls back to the plane `z = c.z`, each rim
///         point's wall ending at `|x - c.x| = min(|x - c.x|, 0.9 hx(y))`, and a back face on
///         that plane; no lid, no inner face. The wall behind a rim edge is two triangles, and
///         the left half's split is the mirror image of the right half's, so the walls and the
///         back face are mirror-symmetric across `x = c.x` triangle by triangle, like the
///         facets;
///       - apex: the vertex at `(±x_b, y_r)` lies at least `k_plate_seat_gap + t` in front of the
///         breast's apex depth `B.center[1] - joint.forward + ry`;
///       - valley: at row `y_r` the plate's vertex at `x = 0` lies at least 10 mm behind its
///         vertices at `x = ±x_b`;
///       - no front vertex of the chest base (`z > c.z`) lies in front of the gem;
///     - the heavy's chest shell follows the gem in the chest's armour: one closed slab `T = 2
///       k_chest_shell_layer` thick, one band across both breasts that bridges the valley, then
///       two `k_primary` standoff boxes from the gem's apexes to the slab. With `x_s = x_b + 0.6
///       rx`, `a = 0.5 ru`, `dx = x - c.x`, `dy = y - c.y - y_r`: its base (inner face) spans
///       `|dx| <= x_s`, `|dy| <= a`; its outer face spans `|dx| <= x_s - T`, `|dy| <= a - T`, so
///       a chamfer `T` wide joins them on all four sides. The outer face lies at depth `Z - 0.25
///       |dy| - 0.3 max(|dx| - x_b, 0)`, flat between the apexes, and the base `T` behind the
///       same rule; `Z` is the lowest that keeps the base `t + k_shell_gap` in front of the gem
///       on a 33 x 33 lattice over the base and at both apexes. So at row `y_r` the shell is as
///       far forward at `x = 0` as over the breasts: the valley clause holds for the plate, not
///       for the heavy's armour as a whole. Mirror-symmetric across `x = c.x` like the plate.
///       Every face keeps its own flat normal (`buildFacetedSolid`): the chamfers are lit as
///       themselves, not as the outer face, unlike the male chest shell's side faces;
///     - envelope: the male clause on the female solids, with the chest's solid the core chest
///       smoothly joined with both breasts (`smin` by `bustBlendMm(suit)`), the pelvis' the male
///       pelvis solid with `femaleSeatJoinOutsideMm` in place of the seat form, and the pelvis
///       reach `mercArmourReachMm(suit, k_pelvis) + 3 mm` (measured +2.73 mm on the heavy);
///     - clearance: the male clause, unchanged.
///   Deterministic.
/// \pre `suit` valid; `gender` declared; every field of `style` a declared enumerator; `quality` a
///   declared enumerator; `pack` a declared enumerator.
[[nodiscard]] std::array<SuitPartMeshes, k_body_part_max> buildSuitMeshes(
    suit::SuitType suit, Gender gender, render::SuitMeshStyle const& style,
    render::MeshQuality quality = render::MeshQuality::k_high,
    SuitPackBuild pack = SuitPackBuild::k_built);

/// \brief The base layer of every anatomy part of `suit`'s body of `gender` in mesh style `style`,
///   in part order; entry `i` is empty unless `hasAnatomy(suitCoreBody(suit)[i].kind)`. Not grown
///   (`style.armour != k_grown_muscle`): `buildUndersuitPartMesh(suit, gender, i)` per right or
///   centre part, then, when the style's skin is on the suit (`skinOnSuit`) and the kind is mail
///   covered (`scaleMailCovers`), the mail tone, the skin ring, the skin chains (neck to pelvis,
///   thigh to shin) and the plane mapping (torso and upper arm, the anvil box on the chest) as
///   `buildSuitMeshes` does them, on the parts of `genderCoreBody(suit, gender)`; then each left
///   part is the mirrored right, exactly: the same vertices in the same order with `position[0]`
///   and `normal[0]` negated, `skin_ring[1]` negated and the mail axis `k_pos_x`/`k_neg_x` swapped
///   on mail-toned vertices, every other field equal, and the same indices with each triangle's
///   second and third index swapped. Grown: `buildCoreSkinPartMesh(suit, gender, i)` per right
///   or centre part of `genderCoreBody(suit, gender)`, with the Skin clause's tones and ring bake
///   as `buildSuitMeshes` does them, each left part the mirrored right. Deterministic.
/// \pre `suit` valid; `gender` declared; every field of `style` a declared enumerator.
/// \detail `buildSuitMeshes(suit, style, quality)[i].base` equals `anatomyBaseMeshes(suit,
///   Gender::k_male, style)[i]` for every anatomy part `i` and every `quality`: `buildSuitMeshes`
///   reads its anatomy bases from it.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> anatomyBaseMeshes(
    suit::SuitType suit, Gender gender, render::SuitMeshStyle const& style);

}  // namespace unbound::render3d
