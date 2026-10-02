#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"

// Generated suit meshes (PLAN-suit-mesh-pipeline): the two mesh builders every suit layer is made
// of -- a smooth loft through elliptical rings and a hard-edged solid from planar faces -- and
// the first layer built with them, one mesh per body part of a suit (the smooth undersuit figure
// with the backpack and visor as hard-edged equipment). Built in code at start-up; no SDL, no file
// format. Mesh convention (EntityRenderer::addRigidMesh): local axes `(x, y, z) = (right, up,
// forward)`, millimetres at true size, counter-clockwise winding seen from outside in that
// coordinate space.
namespace unbound::render3d {

/// \brief Points per loft ring of every suit mesh loft (the `body` model's 24 segments).
inline constexpr int k_loft_segments = 24;
/// \brief Rings per suit mesh loft.
inline constexpr int k_loft_rings = 6;
/// \brief Rings pole to pole of every suit joint and gluteal sphere loft.
inline constexpr int k_suit_sphere_rings = 12;
/// \brief Segments around and rings of a thruster orb's ball surface (`buildThrusterPod`).
inline constexpr int k_pod_segments = 24;
inline constexpr int k_pod_rings = 12;
/// \brief A limb segment's radius at its far joint as a share of its radius at its near joint.
inline constexpr double k_limb_taper = 4.0 / 5.0;
/// \brief The most vertices one body part's mesh may have.
inline constexpr std::size_t k_suit_mesh_vertex_max = 24000;
/// \brief A joint sphere's drawn radius as a share of its primitive radius.
inline constexpr float k_joint_draw_share = 3.0f / 5.0f;
/// \brief Rings of the helmet dome's faceted loft.
inline constexpr int k_helmet_rings = 10;
/// \brief How far (mm) a suit mesh vertex may lie outside its part's primitive solid: the float
///   rounding of integer-mm solids.
inline constexpr float k_suit_mesh_envelope_tolerance_mm = 0.5f;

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
///   consecutive ring centres distinct; the rings wind the same way about the tube's axis (the
///   sign of `dot(cross(axis_a, axis_b), next centre - centre)` is the same along the tube).
///   Returns an empty mesh (no vertices, no indices) for fewer than 2 rings, fewer than 3
///   segments or a ring with a zero axis vector; the other conditions are not checked (the result
///   is then unspecified).
/// \detail `vertices = rings.size() * segments + 2`: ring `r`'s point `j` (at `t = 2 pi j /
///   segments`) is vertex `r * segments + j`, then the first ring's centre, then the last ring's
///   centre. `triangles = 2 * segments * (rings.size() - 1) + 2 * segments`: per pair of
///   consecutive rings one quad of two triangles per `j`, then one fan triangle per `j` at each
///   end. Neighbouring faces share their vertices. The faces of a loft are its side quads (a
///   quad's normal is the unit cross product of its two diagonals, pointing outward) and its fan
///   triangles; a vertex normal is the normalised sum of the normals of the faces around it, so on
///   a straight circular tube (equal circular rings along a line) every vertex of a ring that is
///   not an end ring has the radial normal, while an end ring's normals lean toward its cap. The
///   mesh is closed (every edge is shared by exactly two triangles) and wound counter-clockwise
///   seen from outside (positive enclosed volume) for either winding direction of the rings: the
///   triangle order follows the sign above.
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
/// \pre every face planar and convex, its corners counter-clockwise seen from outside. A face
///   with fewer than 3 corners is skipped (it adds nothing).
/// \detail Faces are emitted in order. A face of `n` corners gives `n` vertices (its corners in
///   order, each with the face's unit normal, the direction from which the corners run
///   counter-clockwise, and the face's tone) and `n - 2` triangles `(0, k, k + 1)` for `k = 1 ..
///   n - 2` of its own vertices, each counter-clockwise seen from outside. When the faces enclose
///   a solid the mesh is closed in the sense that every geometric edge has two faces (vertices
///   are not shared between faces), and its enclosed volume is positive.
[[nodiscard]] EntityMeshData buildFacetedSolid(std::span<FacetedFace const> faces);

/// \brief As `buildLoft`, hard-edged: every triangle has its own three vertices, all with the
///   triangle's flat unit normal (the unit cross product of its second and third corner less its
///   first). `vertices = 3 * triangles`, `triangles` and their order and corner positions as
///   `buildLoft`'s for the same input. Closed in the sense that every geometric edge has two
///   faces; counter-clockwise seen from outside; every vertex has `tone`.
/// \pre as `buildLoft`. Returns an empty mesh exactly when `buildLoft` does.
[[nodiscard]] EntityMeshData buildFacetedLoft(std::span<LoftRing const> rings, int segments,
                                              MeshTone tone);

/// \brief A plate band on the segment from `start` to `end` (mm, model space) of envelope radius
///   `radius`, centred around the unit direction `side` (orthogonal to the segment).
struct PlateBandShape {
    std::array<float, 3> start{};
    std::array<float, 3> end{};
    std::array<float, 3> side{};
    float radius = 0.0f;
    int rows = 0;
    int plates = 0;
    float arc = 1.0f;      ///< share of the circumference, (0, 1]
    float overlap = 0.0f;  ///< share of a row's pitch it laps over the next, [0, 1)
    float thickness = 0.0f;
    MeshTone tone = MeshTone::k_primary;
};

/// \brief `rows * plates` closed, hard-edged hexagonal plates.
/// \pre `rows >= 1`, `plates >= 3`, `0 < arc <= 1`, `0 <= overlap < 1`, `0 < thickness <
///   radius`, `start != end`, `side` unit and orthogonal to the segment. Returns an empty mesh
///   when a count, the radius or the thickness is not positive, `plates < 3`, or `start ==
///   end`; a non-unit or non-orthogonal `side` gives an unspecified result.
/// \detail With `L` the segment's length, `u` its unit direction from `start` to `end`, pitch `p
///   = L / rows`, angular step `D = 2 pi arc / plates`: row `i` (`i = 0 .. rows - 1`, from
///   `start`) spans `[i p, min(L, i p + p (1 + overlap))]` along the segment; plate `j` of a row
///   is centred at the angle `(j - (plates - 1) / 2) D` from `side` about the segment (positive
///   toward `cross(u, side)`), odd rows shifted by `+D / 2`. A plate is a hexagon (a point at each
///   end along the segment, two shoulders a quarter of its length in from each end) extruded
///   inward (toward the segment, along its centre direction) by `thickness`. Its planar outer
///   face is `h_far = radius cos(D / 2)` from the segment at its far end (toward `end`) and `d`
///   closer at its near end (toward `start`), so each row's near edge lies under the row before.
///   `d` is `thickness`, raised where needed (to at most `1.9 * thickness`) so that every
///   shoulder of a row lies at least 1 mm under the previous row's outer face along the ray
///   through that shoulder (the rows' flat faces are turned half a step against each other, so a
///   broad plate's shoulder would otherwise rise through the row above). Where the face is `h`
///   from the segment its shoulders are `h tan(D / 2)` to each side, so every outer shoulder lies
///   exactly on the plane through the segment at `+-D / 2` from the plate's centre angle and
///   neighbouring plates of a row share their outer shoulder edges (no overlap, no gap on the
///   outer faces; `radius sin(D / 2)` at the far end). The inner faces and side quads of
///   neighbours do overlap, under the outer faces. Every vertex is within `radius` of the
///   segment (1e-3 mm) and between the planes through `start` and `end` perpendicular to it.
///   `vertices = 36 * rows * plates`, `triangles = 20 * rows * plates`; plates are emitted row by
///   row, plate by plate, each as `buildFacetedSolid` of its outer hexagon, its inner hexagon and
///   its six side quads (36 vertices); each plate is closed and wound counter-clockwise seen from
///   outside; all vertices have `tone`.
[[nodiscard]] EntityMeshData buildPlateBand(PlateBandShape const& band);

/// \brief One chevron on the front (`+z`) of a virtual box centred on the origin with half
///   extents `half` (x right, y up, z forward): its point on the centre line at height `top_y -
///   drop`, its two ends at `x = +-(span * half.x)` and height `top_y`, `height` tall; `drop < 0`
///   points it up. It sits ON the box: its inner surface's lower edge lies on the box's inscribed
///   front (z = half.z on the centre line, z = e * half.z at the end, e = sqrt(1 - span^2)), its
///   upper edge `lift` further out.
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
};

/// \brief Two mirrored, closed, hard-edged wings.
/// \pre every half extent, `height`, `thickness` positive; `lift >= 0`; `0 < span < 1`;
///   `max(top_y, top_y - drop) <= half.y`; `min(top_y, top_y - drop) - height >= -half.y`.
///   Returns an empty mesh when a half extent, `height` or `thickness` is not positive, `lift < 0`
///   or `span` is outside (0, 1).
/// \detail The right wing (`x >= 0`) is a hexahedron. Its inner surface runs from the centre
///   line, where its lower edge is on `z = half.z`, to its end at `x = span * half.x`, where its
///   lower edge is on `z = e * half.z`; at both places its upper edge (`height` above the lower)
///   is `lift` further out (larger `z`) than its lower edge. Heights: on the centre line the lower
///   edge is at `top_y - drop - height` and the upper at `top_y - drop`, at the end `top_y -
///   height` and `top_y` (the point's edges `drop` lower than the ends', higher for `drop < 0`).
///   Its outer surface is the inner moved `thickness` along `+z`. The top face (the two upper
///   edges, inner and outer) is the lip: where this chevron is the lower of a lap it is the
///   visible step. Each of the six quads is two triangles of their own three vertices with their
///   flat normal (36 vertices, 12 triangles); the top face's two triangles (6 vertices) have
///   `lip_tone`, the other 30 `tone`. The left wing is the right mirrored in `x` (winding kept
///   outward). `vertices = 72`, `triangles = 24`. Every vertex lies in `|x| <= half.x`, `|y| <=
///   half.y`, `z <= half.z + lift + thickness`, and no vertex of the inner surface lies inside the
///   inscribed elliptic cylinder `(x / half.x)^2 + (z / half.z)^2 < 1` (1e-3 mm). With `span ==
///   0.8f` the end shares are exactly `4/5` and `3/5`.
[[nodiscard]] EntityMeshData buildChevron(ChevronShape const& chevron);

/// \brief A small chevron laid on a surface: its leading point `tip` (mm), pointing along the unit
///   tangent `toward`, the surface's outward unit normal `normal` at the tip (orthogonal to
///   `toward`), `width` across, `length` along, `thickness`, `lift`.
struct SurfaceChevron {
    std::array<float, 3> tip{};
    std::array<float, 3> toward{};
    std::array<float, 3> normal{};
    float width = 0.0f;
    float length = 0.0f;
    float thickness = 0.0f;
    float lift = 0.0f;
    MeshTone tone = MeshTone::k_primary;
    MeshTone lip_tone = MeshTone::k_primary;
};

/// \brief Two closed, hard-edged wings meeting at the tip.
/// \pre `width`, `length`, `thickness` positive, `lift >= 0`; `toward`, `normal` unit and
///   orthogonal. Returns an empty mesh when `width`, `length` or `thickness` is not positive or
///   `lift < 0`; non-unit or non-orthogonal axes give an unspecified result.
/// \detail In the tip's frame (`A = cross(normal, toward)` across, `T = toward`, `N = normal`),
///   with `h = length / 2`: the leading V runs from the tip `(0, 0)` to the ends `(+-width / 2,
///   -(length - h))`, the trailing V is the leading one moved `-h` along `T`, so the chevron spans
///   `[-length, 0]` along `T`. A corner at along-coordinate `y` has its inner face at `lift * (-y
///   / length)` along `N` (0 at the tip, `lift` at the trailing ends) and its outer face
///   `thickness` further out. Each wing is `buildFacetedSolid` of its 6 planar quads (24
///   vertices, 12 triangles); the `+A` wing first. The trailing quad of each wing (4 vertices) has
///   `lip_tone`, the others `tone`. `vertices = 48`, `triangles = 24`. Every vertex's
///   `N`-coordinate is in `[0, lift + thickness]`; every inner-face vertex's is `lift * (-y /
///   length)` exactly (1e-3 mm). Mirror-symmetric in the plane through the tip spanned by `T`
///   and `N`. Each wing is closed and wound counter-clockwise seen from outside.
[[nodiscard]] EntityMeshData buildSurfaceChevron(SurfaceChevron const& chevron);

/// \brief A sphere the armour keeps out of (mm, the frame of the mesh being built).
struct KeepOutSphere {
    std::array<float, 3> center{};
    float radius = 0.0f;
};

/// \brief Chevron scale mail laid on the surface through `rings` (in order; the scales point from
///   the first ring toward the last).
struct ScaleMailShape {
    std::vector<LoftRing> rings;
    float width = 0.0f;
    float length = 0.0f;
    float overlap = 0.0f;  ///< share of a scale's length a row laps over the next, [0, 0.5]
    float thickness = 0.0f;
    MeshTone tone = MeshTone::k_primary;
};

/// \brief Rows of `buildSurfaceChevron` scales, every scale cut whole when it meets `keep_out`.
/// \pre at least 2 rings, consecutive centres distinct, every ring's axes non-zero, orthogonal;
///   `width`, `length`, `thickness` positive; `0 <= overlap <= 0.5`. Returns an empty mesh when a
///   condition but the axes' orthogonality is violated.
/// \detail Let `C` be the polyline through the ring centres, `S` its length, and the ring at
///   arc length `s` the linear interpolation (centre and both axes) of the two rings around `s`.
///   Pitch `p = length * (1 - overlap)`; `R = S >= length ? floor((S - length) / p) + 1 : 0` rows.
///   Row `i` has its tips at `s_i = i p + length`; its column count is `n_i = max(3, round(2 pi
///   rho_i / width))`, `rho_i` the mean of the two axis lengths of the ring at `i p + length / 2`.
///   Scale `j` of row `i` has its tip on the ring at `s_i` at angle `t = 2 pi (j + (i odd ? 1/2 :
///   0)) / n_i` (point `centre + axis_a cos t + axis_b sin t`), `toward` the unit direction of the
///   polyline segment containing `s_i` (toward the last ring), `normal` the unit ring-point
///   direction from the centre made orthogonal to `toward`, `width = 2 rho_tip tan(pi / n_i)`
///   (`rho_tip` the mean axis length of the ring at `s_i`), `length`, `thickness`, `lift = 2 *
///   thickness`, `tone` and `lip_tone` both `tone` (no lip). Scales are emitted row by row, column
///   by column; a scale any of whose vertices lies inside a `keep_out` sphere is left out.
///   Without keep-outs `vertices = 48 * sum(n_i)`. On a straight circular tube (equal circular
///   rings of radius `rho` along a line) every vertex lies at least `rho - 1e-3` and at most
///   `rho / cos(pi / n) + 3 * thickness` from the axis, and in every overlap the lower row (larger
///   `s`) lies outside: each trailing-edge inner vertex of row `i + 1` is farther from the axis
///   than the outer vertices of row `i` at the same along-coordinate. When every ring's centre and
///   `axis_a` lie in a plane `P` and `axis_b` is orthogonal to `P`, the mesh is mirror-symmetric in
///   `P` as a set of triangles. Deterministic.
[[nodiscard]] EntityMeshData buildScaleMail(ScaleMailShape const& shape,
                                            std::span<KeepOutSphere const> keep_out);

/// \brief A faceted partial tube on the segment `start` -> `end` (mm), centred around the unit
///   direction `side` (orthogonal to the segment), with a V-shaped start edge.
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
};

/// \brief The shell's facets as separate closed, hard-edged slabs, each cut around `keep_out`.
/// \pre `facets >= 2` and even; `0 < arc <= 1`; `0 < thickness < radius`; `start != end`; `side`
///   unit and orthogonal to the segment; `start_point > -L` (`L = |end - start|`); every sphere
///   radius positive. Returns an empty mesh when `facets < 2`, `facets` odd, `radius <= 0`,
///   `thickness <= 0` or `start == end`. A non-unit or non-orthogonal `side` is unspecified.
/// \detail With `u` the unit direction start -> end, angle `θ` about the segment measured from
///   `side` (positive toward `cross(u, side)`), `H = π * arc`: facet `k` (`k = 0 .. facets - 1`,
///   emitted in that order) spans `θ ∈ [-H + 2Hk/facets, -H + 2H(k+1)/facets]`; `θ = 0` is a facet
///   boundary. The start profile is `p(θ) = -start_point * (1 - |θ| / H)` along `u` from `start`
///   (so the centre line reaches `-start_point`, the shell's two outer edges `0`). A facet's outer
///   face is the planar quad with corners on the circle of `radius` at its two boundary angles, at
///   along-coordinates `p(θ)` and `L`; its inner face is the outer moved `thickness` toward the
///   segment along the facet's inward normal (the unit direction of its mid angle, negated); four
///   side quads close it (`buildFacetedSolid`, 24 vertices, 12 triangles). Keep-out: for every
///   sphere whose distance from the facet's slab cross-section (the facet's outer and inner
///   chords, extruded along the segment's line) is below its radius, the facet loses the
///   along-interval `[c - ρ, c + ρ]` (`c` the sphere centre's along-coordinate, `ρ` its radius);
///   intervals that end at or before the facet's least start-profile along-coordinate or begin at
///   or after `L` are ignored. The remaining along-ranges become separate slabs, each starting at
///   every boundary angle at the larger of `p(θ)` and the cut before it and ending at the cut
///   after it or `L` (flat, perpendicular cut edges). The first range, which keeps the start
///   profile, is dropped when the first interval's lower bound is below `max(0, -start_point) + 1
///   mm`, so the facet then starts at that interval's upper bound; a range shorter than 1 mm at
///   either boundary angle is dropped. Without keep-out `vertices = 24 * facets`, `triangles = 12 *
///   facets`; each cut adds or removes whole slabs of 24 vertices. With `D = 2 H / facets` the
///   facet's angular step, every outer-face vertex lies on the circle of `radius` about the
///   segment's line (1e-3 mm) and every inner-face vertex `sqrt(radius^2 - 2 radius thickness
///   cos(D / 2) + thickness^2)` from it, so every vertex is within `radius` of the line exactly
///   when `thickness <= 2 radius cos(D / 2)`; not otherwise (e.g. `facets = 2` with `arc = 1`,
///   the struct's defaults, where the inner corners lie `sqrt(radius^2 + thickness^2)` out).
///   Every vertex's along-coordinate is in `[min(0, -start_point), L]`, and every vertex lies at
///   least 0 mm outside every keep-out sphere. Each slab closed, counter-clockwise seen from
///   outside; all vertices `tone`. Without keep-out, or with a keep-out set that is itself
///   mirror-symmetric in the plane through the segment and `side`, the mesh is mirror-symmetric
///   in that plane.
[[nodiscard]] EntityMeshData buildTubeShell(TubeShellShape const& shell,
                                            std::span<KeepOutSphere const> keep_out);

/// \brief The keep-out spheres of every pod of `suitThrusters(suit)` whose `thrusterBone` is
///   `bone`, in suit order, in that bone's rest frame (origin `suitSkeleton(suit).joint[bone]`,
///   axes `(right, up, forward)`): centre the pod's centre, radius twice the pod's radius. Empty
///   when no pod rides `bone`.
/// \pre `suit` valid.
[[nodiscard]] std::vector<KeepOutSphere> podKeepOuts(suit::SuitType suit, Bone bone);

/// \brief How far (mm) `kind`'s armour reaches past the part's near joint `a`, against its
///   segment direction: `k_shin`: `L / 6` (the shin chevrons over the knee, `L` the shin's
///   length `|b - a|`); `k_forearm`: the elbow joint part's primitive radius (the hull's elbow
///   tip); 0 for every other kind. Read from the right-side parts of `suitBody(suit)`.
/// \pre `suit` valid.
[[nodiscard]] float armorOvershoot(suit::SuitType suit, BodyPartKind kind);

/// \brief Where a pod's glowing outlet sits in the pod's frame (mm) and its radius.
struct NozzleOutlet {
    std::array<float, 3> center{};
    float radius = 0.0f;
};

/// \brief A thruster orb of ball radius `radius` (mm) in its own frame, `+z` the exhaust.
/// \pre `radius > 0`; otherwise the mesh is empty.
/// \detail The ball surface: `k_pod_segments` x `k_pod_rings`, smooth (every ball vertex's normal
///   is its unit position, 1e-3), tone `k_primary`, missing the cap above `z = 0.8 radius`: ring
///   `i` (`i = 0 .. k_pod_rings - 1`) at the polar angle `acos(0.8) + (pi - acos(0.8)) i /
///   k_pod_rings` from `+z`, then the lower pole. The cut-out (modelling/suit/thruster.hpp
///   `k_pod_outlet_radius_share`, `k_pod_outlet_depth_share`): a hard-edged cylindrical wall
///   (`k_pod_segments` flat quads, tone `k_primary`) of radius `k_pod_outlet_radius_share *
///   radius` from the cut down to the floor disc at `z = k_pod_outlet_depth_share * radius`; the
///   floor's vertices (`k_pod_segments` of them) tone `k_secondary`, normal `+z`, exactly on that
///   plane; no other vertex is `k_secondary`. Every vertex within `radius` of the origin (1e-3)
///   and at `z <= 0.8 radius`; the mesh is closed (every geometric edge has two faces) and
///   counter-clockwise seen from outside. Deterministic.
[[nodiscard]] EntityMeshData buildThrusterPod(float radius);

/// \brief The glowing outlet of `buildThrusterPod(radius)`: centre `(0, 0,
///   k_pod_outlet_depth_share * radius)`, radius `k_pod_outlet_radius_share * radius`.
[[nodiscard]] NozzleOutlet thrusterPodOutlet(float radius);

/// \brief The socket cups of every pod of `suitThrusters(suit)` whose `thrusterBone` is `bone`,
///   in suit order, in that bone's rest frame (mesh axes `(right, up, forward)`, origin on
///   `suitSkeleton(suit).joint[bone]`): per pod a closed shell about the pod centre between radii
///   `k_pod_cup_inner_share * r` and `k_pod_cup_outer_share * r` over the polar cap of half angle
///   `k_pod_cup_half_angle` about `-thrusterIdleAxis` (in mesh axes); inner and outer surfaces
///   smooth (normals radial, inward on the inner surface), the rim annulus hard-edged; tone
///   `k_primary`. Every vertex's distance from its pod centre is in `[1.05 r, 1.2 r]` (1e-3) and
///   its direction from the centre within 45 degrees (1e-6 rad) of `-idle`. Empty when no pod
///   rides `bone`.
/// \pre `suit` valid.
/// \detail Per pod, in order: the outer surface (a pole vertex on the cap axis, then
///   `k_pod_rings / 2` rings of `k_pod_segments` points at polar angles `45 deg * k / (k_pod_rings
///   / 2)`, `k = 1 ..`), the inner surface (the same at the inner radius), then the rim's
///   `k_pod_segments` flat quads between the two last rings.
[[nodiscard]] EntityMeshData buildThrusterSockets(suit::SuitType suit, Bone bone);

/// \brief Appends `mesh` to `into`: its vertices after `into`'s, its indices offset by `into`'s
///   former vertex count. Appending to an empty mesh copies `mesh`.
void appendMesh(EntityMeshData& into, EntityMeshData const& mesh);

/// \brief One mesh per part of `suitBody(suit)`, in its order, each in the rest frame of the
///   part's bone (`bodyPartBones(kind, side).bone`): local `(x, y, z) = (right, up, forward)` of
///   the body frame, origin on `suitSkeleton(suit).joint[bone]`, millimetres.
/// \pre `suit` valid.
/// \detail With `A = armorLayout(suit)` and `t = A.plate_thickness` (mm), for every part:
///   - not empty, at most `k_suit_mesh_vertex_max` vertices, unit normals, every tone a
///     `MeshTone` value, counter-clockwise seen from outside (positive enclosed volume; each
///     triangle's geometric normal agrees in sign with its vertices' normals);
///   - envelope: every vertex, moved back into the body frame by adding the bone's rest joint,
///     lies within `armorReach(A, kind) + k_suit_mesh_envelope_tolerance_mm` of the part's
///     primitive solid (sphere; capsule; cylinder; box; the backpack's box narrowed at each height
///     to its `backpackHalfRightAt` half width, the linear taper from `half_extents.right` at the
///     top face to `taper_bottom_half_right` at the bottom face); for `k_shin` and `k_forearm`
///     instead of the capsule `a`-`b` the capsule from `a - armorOvershoot(suit, kind) * u` to `b`
///     of the same radius (`u` the unit direction `a -> b`): the guards that reach past the near
///     joint;
///   - every `k_primary`, `k_secondary` and `k_emissive` triangle is hard-edged (its three vertex
///     normals equal its face normal); every undersuit loft is smooth;
///   - `k_head` (head sphere radius `h` about the part's centre, `t = A.plate_thickness`): only
///     `k_primary` vertices (no grille), hard-edged, in `4 + A.helmet_crest_plates` closed solids
///     (connected components, joined where they share a position): the dome, a
///     `buildFacetedLoft` of `A.helmet_facets` sides through `k_helmet_rings` rings of the head
///     ovoid scaled about the centre by `(h - 2 t) / h`; the brow chevron (`buildChevron`, point
///     down on the centre line, its two wings meeting there) across the forehead just above the
///     visor box; two mirrored cheek plates from the centre line under the visor out to below the
///     optic line's outer end, down to the jaw and in to a downward point at the chin centre line
///     (each about 1 mm short of the mirror plane, so the two stay separate solids); and
///     `A.helmet_crest_plates` elongated hexagonal plates along the sagittal centre line from
///     above the brow over the crown toward the back, each lapping over the next toward the back.
///     Every vertex lies within the head sphere; the dome's vertices at least `2 t` inside it;
///   - `k_visor`: only `k_emissive` vertices, in `A.helmet_optics` closed hard-edged solids
///     (hexagonal prisms through the visor box's depth), half on each side of `x = 0`: per side
///     their centres evenly spaced on the straight line from `(+-half.x / 5, -half.y / 2)` to
///     `(+-half.x * 4 / 5, +half.y / 2)` of the box (the right side's first), circumradius
///     `min(2/5 * spacing, half.y / 2)`; on each side the solids' centroids lie on one straight
///     line (1 mm) and their height rises strictly with `|x|`;
///   - `k_backpack` is hard-edged with `k_primary` and `k_emissive` vertices only (no nozzle): a
///     spine ridge (a hexagonal prism along `up`, the pack's full depth, pointed toward the rear)
///     and a lobe on each side whose outer face is the slanted side face and whose bottom is the
///     bottom face; each lobe's rear face slopes from part-way into the pack's depth at the ridge
///     back to the pack's rear face at its outer edge, so the ridge stands out of a valley; one
///     `k_emissive` slit on each lobe's rear face;
///   - `k_foot` (every suit): only `k_primary` vertices, a closed `buildFacetedLoft` boot shell
///     (8 points per ring) through rings running along local `forward` from the box's rear face to
///     its front face, its lowest vertices on the box's bottom face (the flat sole);
///   - every other part (and every part not named above as replaced) starts with a loft
///     (`buildLoft` with `k_loft_rings` rings of `k_loft_segments` points: closed, shared
///     vertices, `k_loft_rings * k_loft_segments + 2` vertices) of tone `k_undersuit`; any armour
///     follows it in the same mesh;
///   - joint spheres (`k_shoulder_joint`, `k_elbow_joint`, `k_wrist_joint`, `k_hip_joint`,
///     `k_knee_joint`): only `k_undersuit` vertices, a sphere loft whose ring points lie on the
///     sphere of radius `k_joint_draw_share * r` about the part's centre (`r` its radius; the knee:
///     `min(k_joint_draw_share * r, g)`, `g` the shin guard clearance below), except
///     a `k_shoulder_joint` when `A.shoulder_chevrons > 0` (`A = armorLayout(suit)`, `t =
///     A.plate_thickness`): after that loft it has exactly `72 * A.shoulder_chevrons` chevron
///     vertices (the pauldron: a cascade of `buildChevron` chevrons of span 0.8, each point
///     `height / 2` below its ends, lapping by `A.chevron_overlap_percent`, in a virtual box of
///     half extents `(3/4, 3/5, 4/5) * r` centred on the joint from `2 t` below its top face to its
///     bottom face, the box's `+z` turned to `unit(+x + y)`, its `+y` to `unit(y - x)`), each with
///     `lift = 2 t`, the lower chevron outside the one above, every one of them at or above the
///     centre's height minus `r / 5` and at most `r / 5` inward of the centre (`x >= -r / 5` on a
///     right part); exactly the lip vertices of all but the topmost (first) chevron are
///     `k_emissive`, `12 * (A.shoulder_chevrons - 1)` of them, the rest `k_primary`;
///   - `k_chest`: no `k_emissive` vertex unless it is a chevron lip. It starts with its undersuit
///     loft. With `A.chest_scales`: then `buildPlateBand` scale mail, `36 * rows * plates`
///     `k_primary` vertices with `plates = max(3, round(pi * half.x / A.scale_width))` and `rows =
///     max(1, round(H * (1 + A.scale_overlap_percent / 100) / A.scale_length))`, `H` the band's
///     height (`half.y * 2 - 4 t`): the band on the vertical segment through the box's centre from
///     `t` below its top face down to `3 t` above its bottom face (the rows lap downward), `radius
///     = half.x`, `side = +z`, `arc = 1/2`, `overlap = A.scale_overlap_percent / 100`, `thickness =
///     t`, then every vertex's `z` (from the box's centre; normals by the inverse, renormalised)
///     scaled by `half.z / half.x`; every scale vertex with `z > 0` lies within the chest's
///     inscribed ellipse (`(x / half.x)^2 + (z / half.z)^2 <= 1`, 0.5 mm, from the box's centre).
///     Every loft ring but the shared one has its front pulled back (centre moved back and forward
///     half axis shortened by half the amount each, its back unchanged) by the least amount
///     (sampled, bisection) for which no point of it with `z > 0` lies outside the ellipse of
///     factor `f = cos(pi / (2 plates)) - 3 t / half.x` (half axes `f half.x`, `f half.z`), so no
///     undersuit vertex with `z > 0` lies outside it (shared ring excepted). With
///     `A.chest_chevrons > 0`: then `72 * A.chest_chevrons` chevron vertices, a cascade down the
///     front (each lapping over the next by `A.chevron_overlap_percent` of its pitch, each point
///     `0.35 * span * half.x` below its ends) from `t` below the top face (the first chevron's
///     ends) to `3 t` above the bottom face (the last one's lower edge at its point); chevron 0 has
///     span `A.neck_chevron_span_percent / 100`, the others `A.chest_chevron_span_percent / 100`;
///     each with `lift = 2 t`, the lower chevron outside the one above; exactly the lips of all
///     but the first (topmost) are `k_emissive` (`12 * (A.chest_chevrons - 1)` vertices); every
///     loft ring but the shared one has its front pulled back by at least `2 t`
///     and as much more as keeps its front, at every `x` a chevron's wings span, at least `2 t`
///     behind that chevron's outer chord (from `half.z` on the centre line to `half.z * sqrt(1 -
///     span^2)` at `x = +-span * half.x`), for every chevron of the part;
///   - `k_abdomen`: its undersuit loft (fronts pulled back as the chest's chevron rule when
///     `A.abdomen_chevrons > 0`, unchanged otherwise), two `k_undersuit` gluteal sphere lofts
///     (`k_loft_rings` rings of `k_loft_segments` points, ring points on the sphere) of radius `rho
///     = min(half.x, half.y, half.z) / 2` centred at `(+-half.x / 2, -half.y + rho, -half.z +
///     rho)` from the box centre (the `+x` one first), then `72 * A.abdomen_chevrons` chevron
///     vertices: a cascade as the chest's from 13/20 of the half height above the centre to `t`
///     above the bottom face, chevron `k` of `n` of span linear from `A.abdomen_top_span_percent /
///     100` (`k = 0`) to `A.abdomen_bottom_span_percent / 100` (`k = n - 1`; one chevron takes the
///     top value); lips of all but the first `k_emissive`;
///   - `k_neck`: only `k_undersuit` vertices, a straight circular loft from `a` to `b` of radius
///     `r`;
///   - a limb segment (`k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`; `a`, `b` its ends, `u` the
///     unit direction `a -> b`, `L = |b - a|`, `r` its radius) starts with an undersuit loft whose
///     rings are circles perpendicular to the segment, centred on it (all points of a ring equally
///     far from the line, so the loft looks the same at any roll), ring `i` at `along = i /
///     (k_loft_rings - 1)`, and whose two cap centres lie on `a` and on `b`; ring `i`'s radius is
///     the taper `r (1 - (1 - k_limb_taper) along^2)` held to at most the radius under the part's
///     armour, `radius cos(D / 2) - 2 t` of its band, hull or tube (`D` the angular step: `2 pi arc
///     / plates` for a band, `2 pi arc / facets` for a shell), and to the further limits below; the
///     armour follows the loft. `side` vectors are made orthogonal to the segment (unit). In the
///     bone's frame `+x` is the elbow's and knee's hinge axis, which the posed bone keeps on the
///     limb's side while the limb is bent (`detail::limbFrames`), so no armour turns around its
///     limb. Let `g = 2 R / sqrt(5) - 2 t - 1` mm, `R` the shin's radius (the shin guard's inner
///     clearance);
///   - `k_upper_arm`: the loft and `buildPlateBand` scale mail, all `k_primary`: `start`, `end`
///     `min(r / 2, L / 3)` in from `a` and `b`, `radius = r`, `side = +x`, `arc = 1`, `plates =
///     max(3, round(2 pi r / A.scale_width))`, `rows = max(1, round(B (1 + A.scale_overlap_percent
///     / 100) / A.scale_length))` with `B` the band's length, `overlap =
///     A.scale_overlap_percent / 100`, `thickness = t` (the rows lap toward `b`); no `k_emissive`
///     vertex;
///   - `k_forearm`: the loft and `buildTubeShell({a, b - min(r / 2, L / 3) u, side, r, 1/2, 6,
///     t, r_elbow, k_primary}, {})` with `side = unit(+x - y)` made orthogonal to `u` (between
///     outward and the elbow's point side; `r_elbow` the elbow joint part's radius): exactly 144
///     `k_primary` vertices; the tip vertex lies `r_elbow` behind `a` along `-u`;
///   - `k_thigh`: the loft, then with `A.thigh.rows > 0` `buildPlateBand` of `A.thigh` (`36 *
///     rows * plates` `k_primary` vertices; `side = +z`, `radius = r`, `arc = arc_percent / 100`,
///     `overlap = A.scale_overlap_percent / 100`, `thickness = t`) from `min(r / 2, L / 3)` past
///     `a` to `min(L / 3, max(r / 2, armorOvershoot(suit, k_shin) + t))` before `b` (clear of the
///     shin guard over the knee); every loft ring whose distance from `b` is at most
///     `armorOvershoot(suit, k_shin)`, and the first ring beyond that distance, has radius at most
///     `g` (so the loft between them stays inside the guard's clearance; exactly: every ring whose
///     distance from `b` is below `armorOvershoot(suit, k_shin) + L / (k_loft_rings - 1)`);
///   - `k_shin` (`R = r`, `n = A.shin_chevrons`): the loft; `72 n` chevron vertices pointing up on
///     the front (`+z` side), a stack running from `L / 6` above `a` (along `-u`) to `b` raised
///     from `b` by the smallest whole millimetre for which no chevron vertex lies inside a sphere
///     of `podKeepOuts(suit, shin bone)` (when no raise below `L` clears them, the shin has no
///     chevrons); with `S` the stack's length and `l = S / (3/2 + (n - 1) 2/3)`, chevron `k` (0 at
///     the top) has its point `k 2l/3` below the stack's top, is `l` tall (`height = l`) with its
///     ends `l / 2` below its point (`drop = -l / 2`), so it spans `3l/2` along the shin and the
///     two lap by `l / 3` at every `x`, each lower chevron outside the one above with a glowing
///     lip on its upper edge; each a `buildChevron` of span 0.8, `thickness = t`, `lift = 2 t` in
///     a virtual box of half extents `(R, S / 2, R)` whose `+y` is `-u` and `+z` the frame's `+z`
///     made orthogonal to `u`; lips of all but the topmost `k_emissive` (`12 (n - 1)` vertices);
///     then `buildTubeShell({a + R u, b, side, R - 2 t, 3/4, 8, t, -R, k_primary},
///     podKeepOuts(suit, shin bone))`, `side` the rear (`-z`) made orthogonal to `u`. Every loft
///     ring has radius at most `g` and at most `(R - 2 t) cos(3 pi / 32) - 2 t`, and less where
///     needed so that every ring point lies 1 mm outside every `podKeepOuts` sphere, but never
///     below 1 mm (a ring that cannot clear a sphere at 1 mm radius stays at 1 mm). No shin vertex
///     lies inside a `podKeepOuts` sphere. No `k_secondary` vertex; no shin mesh contains a socket
///     or a pod (they are separate meshes);
///   - a left part's mesh is its right twin's (the same kind on `k_right`) mirrored in `x`: the
///     same vertices in the same order with `position.x` and `normal.x` negated, and every
///     triangle's second and third index swapped.
///   The chest's lowest ring and the abdomen's highest ring coincide in the body frame (the same
///   centre and the same half axes): the torso is one continuous form across the two parts.
///   Deterministic: two calls give identical meshes.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildSuitMeshes(suit::SuitType suit);

}  // namespace unbound::render3d
