#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"

// Generated suit meshes (PLAN-suit-mesh-pipeline, PLAN-plate-redesign-second-pass): the two mesh
// builders every suit layer is made of -- a smooth loft through elliptical rings and a hard-edged
// solid from planar faces --, the armour pieces built from them (chevrons, surface chevrons, scale
// mail, shells, thruster orbs), and two layers per body part of a suit (PLAN-anatomy-mesh): the
// base (anatomy undersuit, joints, helmet shell, boots, pack) and the armour on top. Built in code
// at start-up; no SDL, no file format. Mesh convention (EntityRenderer::addRigidMesh): local axes
// `(x, y, z) = (right, up, forward)`, millimetres at true size, counter-clockwise winding seen from
// outside in that coordinate space.
namespace unbound::render3d {

/// \brief Points per loft ring of every suit mesh loft (the `body` model's 24 segments).
inline constexpr int k_loft_segments = 24;
/// \brief Rings per suit mesh loft.
inline constexpr int k_loft_rings = 6;
/// \brief Rings pole to pole of every suit joint and gluteal sphere loft.
inline constexpr int k_suit_sphere_rings = 12;
/// \brief Segments around and rings of a thruster orb's ball surface, and rings of its dish
///   (`buildThrusterOrb`).
inline constexpr int k_pod_segments = 24;
inline constexpr int k_pod_rings = 12;
inline constexpr int k_pod_dish_rings = 4;
/// \brief How many equal strips across a `buildTubeShell` facet a keep-out sphere reaches is split
///   into, so the notch follows the sphere's outline (engineering: about 5 mm strips on the shin
///   tube).
inline constexpr int k_tube_keep_out_strips = 8;
/// \brief Facets per wing of every chevron of a suit mesh (`ChevronShape::facets`): enough that a
///   wing follows the curve of the part it sits on.
inline constexpr int k_chevron_facets = 4;
/// \brief How deep a surface chevron's V is, as a share of its length (`buildSurfaceChevron`):
///   shallow enough that a chevron covers `length (1 - 2 k_surface_chevron_point_share)` along its
///   run everywhere, more than a scale-mail row's pitch, so neighbouring rows and runs lap.
inline constexpr double k_surface_chevron_point_share = 1.0 / 8.0;
/// \brief The V depth share of the chevrons of a single-column run (straps, breast band, dorsal
///   ridge), which only need `length (1 - k_run_chevron_point_share)` of cover per pitch: deeper,
///   so the run reads as chevrons.
inline constexpr double k_run_chevron_point_share = 1.0 / 4.0;
/// \brief A limb segment's radius at its far joint as a share of its radius at its near joint.
inline constexpr double k_limb_taper = 4.0 / 5.0;
/// \brief The most vertices one body part's mesh may have.
inline constexpr std::size_t k_suit_mesh_vertex_max = 24000;
/// \brief A joint sphere's drawn radius as a share of its primitive radius.
inline constexpr float k_joint_draw_share = 3.0f / 5.0f;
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
    float point_share = static_cast<float>(k_surface_chevron_point_share);
};

/// \brief Two closed, hard-edged wings meeting at the tip.
/// \pre `width`, `length`, `thickness` positive, `lift >= 0`, `0 <= point_share <= 1/2`;
///   `toward`, `normal` unit and orthogonal. Returns an empty mesh when `width`, `length` or
///   `thickness` is not positive, `lift < 0` or `point_share` is outside [0, 1/2]; non-unit or
///   non-orthogonal axes give an unspecified result.
/// \detail In the tip's frame (`A = cross(normal, toward)` across, `T = toward`, `N = normal`),
///   with `d = point_share * length`: the leading V runs from the tip `(0, 0)`
///   to the ends `(+-width / 2, -d)`, the trailing V is the leading one moved `-(length - d)`
///   along `T`, so the chevron spans `[-length, 0]` along `T` and covers `length - d` along `T`
///   at every across position (`length - 2 d` between any two across positions' covers). A corner
///   at along-coordinate `y` has its inner face at `lift * (-y / length)` along `N` (0 at the tip,
///   `lift` at the trailing ends) and its outer face `thickness` further out. Each wing is
///   `buildFacetedSolid` of its 6 planar quads (24 vertices, 12 triangles); the `+A` wing first.
///   The trailing quad of each wing (4 vertices) has `lip_tone`, the others `tone`. `vertices =
///   48`, `triangles = 24`. Every vertex's `N`-coordinate is in `[0, lift + thickness]`; every
///   inner-face vertex's is `lift * (-y / length)` exactly (1e-3 mm). Mirror-symmetric in the
///   plane through the tip spanned by `T` and `N`. Each wing is closed and wound counter-clockwise
///   seen from outside.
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
///   Pitch `p = length * (1 - overlap)`. The rows fill `[0, S]` exactly, every one scaled alike:
///   with `m = round((S - length) / p)` (rounded half up), `f = S / (length + m p)`,
///   `L' = f length` and `p' = f p`, there are `R = S >= length ? m + 1 : 0` rows, row `i`'s tips
///   at `s_i = L' + i p'` (the last on the last ring, the first row's trailing edge on the first),
///   so every row step is `p'` and `p' / L' = p / length` (`f` is 1 when `S - length` is a whole
///   number of pitches). Its column count (`round` half up) is
///   `n_i = max(3, round(2 pi rho_i / width), ceil(pi / acos(rho_i / (rho_i + thickness))))`,
///   `rho_i` the mean of the two axis lengths of the ring at `s_i - L' / 2` (the last term seats a
///   flat scale: on circular rings its corners at the tip stand at most `thickness` off the ring,
///   so the layer stays within `4 * thickness`, modelling/suit/armor.hpp `armorReach`; on oval
///   rings no bound is part of this contract). With
///   `P(s, t) = centre + axis_a cos t + axis_b sin t` of the ring at `s`, scale `j` of row `i` has
///   its tip at `P(s_i, t)`, `t = 2 pi (j + (i odd ? 1/2 : 0)) / n_i`; it lies along the surface:
///   `toward` the unit direction from `P(s_i - L', t)` to the tip, its `length` the distance
///   between those two points (so its trailing centre is on the surface at `s_i - L'`; `L'` exactly
///   on a straight tube), `normal` the unit ring-point direction from the centre at `s_i` made
///   orthogonal to `toward`, `width = 2 rho_tip tan(pi / n_i)` (`rho_tip` the mean axis length of
///   the ring at `s_i`), `thickness`, `lift = 2 * thickness` for rows `i >= 1` and 0 for row 0
///   (nothing laps under it, so it lies flush at the first ring), `tone` and `lip_tone` both `tone`
///   (no lip), `point_share` the default. With the half-column offset and
///   `p < length (1 - 2 k_surface_chevron_point_share)` every row laps the gaps of the row before.
///   Scales are emitted row by row, column by column; a scale any of whose vertices lies inside a
///   `keep_out` sphere is left out. Without keep-outs `vertices = 48 * sum(n_i)`. On a straight
///   circular tube (equal circular rings of radius `rho` along a line) every vertex lies at least
///   `rho - 1e-3` and at most `rho / cos(pi / n) + 3 * thickness` from the axis, and in every
///   overlap the lower row (larger `s`) lies outside: each trailing-edge inner vertex of row
///   `i + 1` is farther from the axis than the outer vertices of row `i` at the same
///   along-coordinate. When every ring's centre and `axis_a` lie in a plane `P` and `axis_b` is
///   orthogonal to `P`, the mesh is mirror-symmetric in `P` as a set of triangles. Deterministic.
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
///   side quads close it (`buildFacetedSolid`, 24 vertices, 12 triangles). Keep-out: a sphere
///   (along-coordinate `c` of its centre, radius `ρ`) reaches a facet when its distance from the
///   facet's slab cross-section (the facet's outer and inner chords, extruded along the segment's
///   line) is below `ρ` and `[c - ρ, c + ρ]` neither ends at or before the facet's least
///   start-profile along-coordinate nor begins at or after `L`. A facet no sphere reaches is one
///   slab as above. A facet some sphere reaches is split across into `k_tube_keep_out_strips`
///   equal strips (each the part of the facet between two chord points at fractions `i / M` and
///   `(i + 1) / M` from its first boundary corner, `M = k_tube_keep_out_strips`, with the start
///   profile `p` at the matching angles `θ0 + (θ1 - θ0) i / M`; the strips share the facet's outer
///   and inner planes, so the facet still reads as one plate). Each strip loses, for every sphere
///   at distance `d < ρ` from the strip's cross-section, the along-interval `[c - sqrt(ρ^2 - d^2),
///   c + sqrt(ρ^2 - d^2)]` (so the notch follows the sphere's outline to within a strip);
///   intervals that end at or before the strip's least start-profile along-coordinate or begin at
///   or after `L` are ignored. The remaining along-ranges of a slab or strip become separate slabs,
///   each starting at every boundary angle at the larger of `p(θ)` and the cut before it and
///   ending at the cut after it or `L` (flat, perpendicular cut edges). The first range, which
///   keeps the start profile, is dropped when the first interval's lower bound is below `max(0,
///   -start_point) + 1 mm`, so the facet then starts at that interval's upper bound; a range
///   shorter than 1 mm at either boundary angle is dropped. Without keep-out `vertices = 24 *
///   facets`, `triangles = 12 * facets`; each cut adds or removes whole slabs of 24 vertices. With
///   `D = 2 H / facets` the facet's angular step, every outer-face vertex of a facet no sphere
///   reaches lies on the circle of `radius` about the segment's line (1e-3 mm; a split facet's
///   strip corners lie on its outer chord between those) and every inner-face vertex of such a
///   facet `sqrt(radius^2 - 2 radius thickness cos(D / 2) + thickness^2)` from it, so every vertex
///   is within `radius` of the line exactly when `thickness <= 2 radius cos(D / 2)` (a strip's
///   vertices lie between its facet's corners, so they are no farther out); not otherwise (e.g.
///   `facets = 2` with `arc = 1`, the struct's defaults, where the inner corners lie `sqrt(radius^2
///   + thickness^2)` out). Every vertex's along-coordinate is in `[min(0, -start_point), L]`, and
///   every vertex lies at least 0 mm outside every keep-out sphere. Each slab closed,
///   counter-clockwise seen from outside; all vertices `tone`. Without keep-out, or with a keep-out
///   set that is itself mirror-symmetric in the plane through the segment and `side`, the mesh is
///   mirror-symmetric in that plane.
[[nodiscard]] EntityMeshData buildTubeShell(TubeShellShape const& shell,
                                            std::span<KeepOutSphere const> keep_out);

/// \brief The keep-out spheres of every pod of `suitThrusters(suit)` whose `thrusterBone` is
///   `bone`, in suit order, in that bone's rest frame (origin `suitSkeleton(suit).joint[bone]`,
///   axes `(right, up, forward)`): centre the pod's centre, radius the pod's ball radius `r`
///   (PLAN-thruster-housings fix round 1: the shin plates' notch fits the orb). Empty when no pod
///   rides `bone`.
/// \pre `suit` valid.
[[nodiscard]] std::vector<KeepOutSphere> podKeepOuts(suit::SuitType suit, Bone bone);

/// \brief The keep-out spheres the scale mail of `bone` leaves out around its pods, in suit order,
///   in that bone's rest frame (as `podKeepOuts`): per pod (centre `c`, ball radius `r`, `n`
///   `k_thruster_idle_axis` in mesh axes) the sphere of centre `c + r n` and radius
///   `sqrt(2) r`, the sphere through the orb's lip circle that holds the orb's whole exhaust half
///   `{|p - c| <= r, (p - c) . n >= 0}`, so no scale enters the cut-out of an orb resting along
///   `n`; scales on the lip side may reach into the orb, which hides them.
///   Empty when no pod rides `bone`.
/// \pre `suit` valid.
[[nodiscard]] std::vector<KeepOutSphere> podScaleKeepOuts(suit::SuitType suit, Bone bone);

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
///   `k_pod_cut_radius_share r`, `r = radius`). Ball surface: `k_pod_segments` x `k_pod_rings`,
///   ring `i` at polar angle `acos(h) + (pi - acos(h)) i / k_pod_rings` from `+z` (`h =
///   k_pod_rim_height_share`), then the lower pole; smooth (each normal its unit position, 1e-3);
///   tone `k_undersuit`. Dish: `k_pod_segments` x `k_pod_dish_rings` on the cut sphere from the
///   rim (radius `k_pod_outlet_radius_share r` at `z = h r`) to the floor point `(0, 0,
///   k_pod_outlet_depth_share r)`, each normal the unit vector from the vertex to the cut sphere's
///   centre, tone `k_emissive`; the rim is duplicated per tone (hard edge). Every vertex within
///   `r` of the origin (1e-3); every dish vertex on the cut sphere (1e-3) with `p r <= z <= h r`
///   (`p = k_pod_outlet_depth_share`); no other tones. Closed (every geometric edge has two
///   faces), counter-clockwise seen from outside, deterministic.
/// \pre `radius > 0`; otherwise the mesh is empty.
[[nodiscard]] EntityMeshData buildThrusterOrb(float radius);

/// \brief The glowing outlet of `buildThrusterOrb(radius)` (the dish floor): centre `(0, 0,
///   k_pod_outlet_depth_share * radius)`, radius `k_pod_outlet_radius_share * radius`.
[[nodiscard]] NozzleOutlet thrusterPodOutlet(float radius);

/// \brief Appends `mesh` to `into`: its vertices after `into`'s, its indices offset by `into`'s
///   former vertex count. Appending to an empty mesh copies `mesh`.
void appendMesh(EntityMeshData& into, EntityMeshData const& mesh);

/// \brief The undersuit loft rings of part `part_index` of `suitCoreBody(suit)` in the frame of
///   its bone (as `buildSuitMeshes`): the rings the scale mail and straps are laid on. They are no
///   longer drawn (PLAN-anatomy-mesh: the anatomy undersuit replaced the loft). Ordered by
///   decreasing height at rest (body-frame up); empty for a part without an undersuit loft
///   (`k_head`, `k_jaw`, `k_yoke`, `k_pelvis`, `k_backpack`, `k_hand`, `k_foot`, and the joint
///   spheres, whose lofts are sphere lofts).
/// \pre `suit` valid; `part_index < suitCoreBody(suit).size()`.
/// \detail Limb segments and the neck: `k_loft_rings` circles perpendicular to the segment,
///   centred on it, ring `i` at `along = i / (k_loft_rings - 1)` from `a` with radius exactly `r
///   (1 - (1 - k_limb_taper) along^2)` (limbs) or `r` (neck), never reduced for armour; in that
///   order, reversed when `b` lies higher than `a` (the neck), and in `a` to `b` order when both
///   ends are equally high (the forearm at rest). Chest and abdomen: the torso profile rings
///   (`k_loft_rings`, from the top face down), each symmetric front to back about its centre (its
///   forward half axis equals its backward one; no pull-back); the chest's lowest and the
///   abdomen's highest ring coincide in the body frame, at the chest joint's height (the waist
///   where the two torso blocks meet). The abdomen's rings span its block from its bottom face
///   up to the chest joint's height only: its telescoped extension into the chest
///   (`buildCoreBody`, PLAN-body-proportions) carries no ring.
///   A left part's rings are its right twin's mirrored in `x` (centre and both axes).
///   Deterministic.
[[nodiscard]] std::vector<LoftRing> undersuitRings(suit::SuitType suit, std::size_t part_index);

/// \brief One part's two mesh-mode layers (PLAN-anatomy-mesh P1): `base` (never empty) and `armor`
///   (no vertices when the part has no armour). Both in the part's bone rest frame.
struct SuitPartMeshes {
    EntityMeshData base;
    EntityMeshData armor;
};

/// \brief The two mesh-mode layers (PLAN-anatomy-mesh P1) of every part of `suitCoreBody(suit)`
///   (the un-inflated mannequin; PLAN-mannequin-skeleton D4), in its order, each in the rest frame
///   of the part's bone (`bodyPartBones(kind, side).bone`): local `(x, y, z) = (right, up,
///   forward)` of the body frame, origin on `suitSkeleton(suit).joint[bone]`, millimetres.
///   Base: `buildUndersuitPartMesh(suit, i)` (render/anatomy_mesh.hpp) for every `hasAnatomy`
///   centre or right part (a left part's base is its right twin's mirrored, as every left layer
///   below; it equals the left part's own `buildUndersuitPartMesh` only up to the surface nets'
///   sampling) of the kinds `k_neck`, `k_yoke`, `k_chest`, `k_abdomen`, `k_pelvis`, `k_upper_arm`,
///   `k_forearm`, `k_thigh`, `k_shin`; the joint sphere lofts, the ankle, jaw and hand stand-ins,
///   the helmet shell, the boot and the pack's cushion and front face as stated per kind below.
///   Armour: the plates stated per kind below, in that order; empty (no vertices) exactly when
///   the per-kind rule adds nothing: always for `k_jaw`, `k_yoke`, `k_pelvis`, `k_elbow_joint`,
///   `k_hand`, `k_hip_joint`, `k_knee_joint`, `k_ankle_joint`, `k_foot`; for `k_neck`,
///   `k_upper_arm`, `k_thigh` without scale mail; for `k_abdomen` without scale mail and with
///   `A.abdomen_chevrons == 0` (the light); for `k_shoulder_joint` with `A.shoulder_chevrons == 0`.
///   No base vertex is `k_emissive` or `k_secondary`.
/// \pre `suit` valid.
/// \detail With `A = armorLayout(suit)`, `t = A.plate_thickness`, `ts = A.scale_thickness`, `S =
///   A.scale_mail ? 4 ts : 0`, `p_s = A.scale_length (1 - A.scale_overlap_percent / 100)`, `K =
///   k_chevron_facets` (every `buildChevron` below has `facets = K`), for every part ("the mesh"
///   is the base followed by the armour):
///   - the mesh not empty, at most `k_suit_mesh_vertex_max` vertices, unit normals, every tone a
///     `MeshTone` value, counter-clockwise seen from outside (positive enclosed volume);
///   - anatomy base (`hasAnatomy` kinds): every vertex lies within `undersuitCellMm(suit, i)` of
///     the drawn part `suitBody(suit)[i]` (the undersuit fits in the drawn part, PLAN-anatomy-mesh
///     P2); the envelope clause below holds for the armour only;
///   - envelope: every vertex, moved into the body frame, lies within `armorReach(A, kind) +
///     k_suit_mesh_envelope_tolerance_mm` of the part's primitive solid (the backpack's box
///     narrowed at each height to the linear taper from `half_extents.right` at the top face to
///     `taper_bottom_half_right` at the bottom face, continuous, without integer truncation; for
///     `k_shin` and `k_forearm` the capsule from `a - armorOvershoot(suit, kind) u` to `b`, `u` the
///     unit direction `a -> b`). On the PLAN-mannequin-skeleton core layer this envelope is
///     measured, not promised (D2) for `k_abdomen` (10.0 mm, light), `k_upper_arm` (up to 2.6 mm),
///     `k_forearm` (up to 18.3 mm), `k_thigh` (up to 16.3 mm), `k_shin` (up to 6.4 mm) and `k_foot`
///     (up to 10.4 mm): the limb lofts taper by `k_limb_taper` rather than to the conic capsule's
///     end radius, the boot ignores the box's rounding. On the PLAN-thruster-orbs slim pack
///     `k_backpack` is measured, not promised (PLAN-thruster-orbs, restored in step 4,
///     PLAN-pack-mounts): the cushion's `4 t` inset reaches past the slab's centre, so the shell is
///     inside out (enclosed volume -3.81, -7.29 and -12.21 litres on the light, medium and heavy;
///     the cushion corner's normal points forward) and lies up to 10.2, 12.4 and 13.9 mm past its
///     envelope;
///   - every plate (chevron, surface chevron, scale, hull, tube facet, boot, brow, cheek, crest,
///     the pack's front face) is hard-edged; the joint spheres, the helmet dome and the pack's
///     cushion are smooth (vertices shared between neighbouring triangles);
///   - the armour of a part with `undersuitRings` non-empty starts, when `A.scale_mail &&
///     scaleMailCovers(kind)`, with exactly `buildScaleMail(
///     {undersuitRings(suit, i), A.scale_width, A.scale_length, A.scale_overlap_percent / 100,
///     ts, k_primary}, Q)` with `Q = podKeepOuts(suit, the part's bone)` for `k_shin` and empty
///     otherwise (centre and right parts; a left part is its right twin's mirrored, below); then
///     the plates below; no scale vertex is `k_emissive`;
///   - `k_jaw`, `k_hand`, `k_ankle_joint` (no dedicated builder): base
///     `buildMannequinPartMesh(part, joint)` (render/mannequin_mesh.hpp) of the core part with
///     every vertex `k_undersuit`;
///   - joint spheres (`k_elbow_joint`, `k_knee_joint`): base only, a smooth
///     `k_undersuit` sphere loft of `k_suit_sphere_rings` rings of `k_loft_segments` points (its
///     ring points on the sphere of radius `k_joint_draw_share * r` about the part's centre, the
///     end rings 5 degrees from the poles); `k_hip_joint`: the same with radius `min(r, r_thigh)`
///     (`r_thigh` the thigh part's radius: the hip as thick as the thigh); `k_shoulder_joint`: base
///     the sphere loft of `k_joint_draw_share * r`, armour `72 K * A.shoulder_chevrons` chevron
///     vertices, the pauldron: a cascade of `buildChevron` chevrons of span 0.8, each point `height
///     / 2` below its ends, lapping by `A.chevron_overlap_percent`, in a virtual box of half
///     extents
///     `(3/4, 3/5, 4/5) r` centred on the joint from `2 t` below its top face to its bottom face,
///     the box's `+z` turned to `unit(+x + y)`, its `+y` to `unit(y - x)`, `lift = 2 t`, the lower
///     chevron outside the one above, every vertex at or above the centre's height minus `r / 5`
///     and at most `r / 5` inward of the centre (`x >= -r / 5` on a right part); exactly the lips
///     of all but the topmost (first) chevron `k_emissive` (`12 K * (A.shoulder_chevrons - 1)`
///     vertices), the rest `k_primary`;
///   - `k_head` (PLAN-anatomy-mesh Design §Helmet; `E` the core head ellipsoid grown by `inflation
///     - t`, semi-axes `(s_r, s_u, s_f)` about its centre; the visor band, which the brow and
///     cheeks frame, is `s_u / 4` either side of `body_proportions.eye_up`): base every vertex
///     `k_primary` (the team-colour shell), armour every vertex `k_secondary` (D24: the plates
///     read against the shell from every side); every vertex of both layers has
///     `helmetEnvelopeOutsideMm <= 0.5` (anatomy.hpp; the armour-reach envelope above does not
///     apply). Base: `buildHelmetShellMesh(suit)` (render/anatomy_mesh.hpp, the dome with the chin
///     guard blended in). Armour, hard-edged: the brow chevron (`buildChevron`, `lift = 0`, point
///     down on the centre line, thickness `t`) across the forehead just above the visor band, its
///     virtual box of half extents `(s_r k - 0.6 t, s_u, s_f k - 0.6 t)` with `k = sqrt(1 - (y_b /
///     s_u)^2)`, `y_b` the chevron's mean height above the centre (the box's inscribed ellipse is
///     `E`'s horizontal section at the brow, pulled in by `0.6 t`); two mirrored cheek plates from
///     the centre line under the visor out to below the outermost `suitHelmetOptics` optic, down to
///     the jaw and in to a downward point at the chin centre line (each about 1 mm short of the
///     mirror plane), `t` thick, their outer face `0.8 t` outside the shell; and
///     `A.helmet_crest_plates` elongated hexagonal plates along the sagittal centre line from above
///     the brow over the crown toward the back, each lapping over the next toward the back, their
///     front ends `0.2 t` inside and back ends `0.8 t` outside the shell, extruded `t` inward. Each
///     point the cheek and crest plates place in a unit direction `u` (shares of the semi-axes)
///     lies on the ray from `E`'s centre through `centre + u * semi`, at that ray's first point on
///     the shell solid's surface
///     (`helmetShellOutsideMm == 0`; over the jaw the chin guard) moved along the ray by the stated
///     offset, so the plates stand on the shell, the cheek plates on the chin guard;
///   - `k_backpack` (`w(y)` the box's half width at height `y`: the continuous linear taper from
///     `taper_bottom_half_right` at the bottom face to `half_extents.right` at the top face, as in
///     the envelope above; `hy = half.up`; `rear`, `front` the box's rear and front faces; `D =
///     front - rear - 4 t`): `k_primary` except the ridge lips. Base: the shell's smooth cushion,
///     `17 x 9` vertices and `256` triangles: grid point `(j, k)` (`j = -8 .. 8`, `k = -4 .. 4`,
///     row by row from `k = -4`) at `u = sin(pi j / 16)`, `v = sin(pi k / 8)`, `x = u w(y)`, `y =
///     centre.y + v hy`, `z = front - D c(u) c(v)`, `c(s) = (1 - s^4)^(1/4)`: `rear + 4 t` deep on
///     the centre line, curving forward on every side to meet the front face at the box's front rim
///     (no box corner, no top, bottom or side face); every vertex's normal the normalised sum of
///     its triangles' unit normals. Then the hard-edged front face on the box's front: one vertex
///     per rim point of the cushion (`48`, around the rim) and the point `(centre.x, centre.y,
///     front)`, all normal `+z`, `48` triangles. Armour: the dorsal ridge down the cushion's centre
///     line over `v` in `[-4/5, 4/5]`: with `H = max(1.6 hy, A.scale_length)` (a pack shorter than
///     one scale still carries one chevron, which then reaches below `v = -4/5`), `m = round((H -
///     A.scale_length) / p_s)` (rounded half up), `f = H / (A.scale_length + m p_s)`, `n = m + 1`
///     surface chevrons
///     (`48 n` vertices), chevron `k`'s tip on the centre line `f (A.scale_length + k p_s)` below
///     `v = 4/5`, laid along the cushion like scale mail (`toward` from the centre-line point `f
///     A.scale_length` above the tip to the tip, its length their distance, `normal` backward
///     made orthogonal to `toward`), `A.scale_width` wide, `t` thick, `lift = 2 t` (0 for the
///     first, which nothing laps under), `point_share = k_run_chevron_point_share`; its
///     `k_emissive` vertices exactly the lips of all but the first, `8 (n - 1)`; no other
///     `k_emissive` vertex;
///   - `k_chest` (centre `c`, half sizes `half`; `hx' = half.x + S`, `hz' = half.z + S`, `hy =
///     half.y`; `x_s = (r_neck + |a.right|) / 2` with `r_neck` the `k_neck` part's radius and `a`
///     the right `k_shoulder_joint` part's centre, in the body frame, `e = sqrt(1 - (x_s
///     / hx')^2)`): armour the scale mail (medium/heavy), then the two straps' surface chevrons
///     (`+x` side first; each `A.scale_width` wide, `A.scale_length` long, `t` thick, `lift = 2
///     t`, `point_share = k_run_chevron_point_share`, as the band's below): a top run at `x =
///     +-x_s` on the plane `y = hy` from `z = -e hz'` forward, `n_top = max(1, floor((2 e hz' -
///     A.scale_length) / p_s) + 1)` chevrons pointing forward (`normal`
///     up), chevron `k`'s tip at `z = -e hz' + A.scale_length + k p_s`; then a front run at
///     `(+-x_s, e hz')` pointing down (`normal` the inscribed ellipse's of half axes `hx'`, `hz'`
///     there), chevron `k`'s tip at `y = hy - A.scale_length - k p_s`, `n_front = (hy - y_end) >=
///     A.scale_length ? floor((hy - y_end - A.scale_length) / p_s) + 1 : 0` with `y_end = hy / 2`
///     when `A.strap_band_rows > 0`, else `hy - t`; the lips of all but the first chevron of each
///     run `k_emissive`; then with `A.strap_band_rows > 0` the breast band: `A.strap_band_rows *
///     n_c` surface chevrons, `n_c = max(1, round(1.6 hx' / A.scale_width))` columns, column `j`'s
///     tip at `x = -0.8 hx' + (j + 1/2) 1.6 hx' / n_c` on that ellipse's front (its `normal`
///     there), pointing down, `1.6 hx' / n_c` wide, row `r`'s tips at `y = hy / 2 -
///     A.scale_length - r p_s`, the lips of rows `>= 1` `k_emissive`; else (`A.chest_chevrons >
///     0`) `72 K * A.chest_chevrons` cascade vertices: a cascade down the front of the box grown by
///     `S_c = A.scale_mail ? S + t : 0` in `x` and `z` (one plate thickness off the scale mail;
///     each lapping the next by `A.chevron_overlap_percent` of its pitch, each point
///     `0.35 * span * (half.x + S_c)` below its ends) from `t` below the top face (the first
///     chevron's ends) to `3 t` above the bottom face (the last one's lower edge at its point),
///     chevron 0 of span `A.neck_chevron_span_percent / 100`, the others
///     `A.chest_chevron_span_percent / 100`, `lift = 2 t`, the lower chevron outside, the lips of
///     all but the first (topmost) `k_emissive` (`12 K * (A.chest_chevrons - 1)`); no other
///     `k_emissive` vertex; heights relative to `c`;
///   - `k_abdomen`: armour the scale mail (medium/heavy), then `72 K * A.abdomen_chevrons` chevron
///   vertices: a cascade as
///     the chest's (on the box grown by `S_c`, `lift = 2 t`) from 13/20 of the half height above
///     the centre to `t` above the bottom face, chevron `k` of `n` of span linear from
///     `A.abdomen_top_span_percent / 100` (`k = 0`) to `A.abdomen_bottom_span_percent / 100` (`k =
///     n - 1`; one chevron takes the top value); lips of all but the first `k_emissive`;
///   - `k_neck`, `k_upper_arm`, `k_thigh`: armour the scale mail (medium/heavy); nothing else (no
///     plate band);
///   - `k_forearm` (`r` its radius, `L = |b - a|`): armour the scale mail (medium/heavy), then
///     `buildTubeShell({a, b - min(r / 2, L / 3) u, side, r + S + t, 1/2, 6, t, r_elbow,
///     k_primary}, {})` with `side = unit(+x - y)` made orthogonal to `u` (`r_elbow` the elbow
///     joint part's radius): 144 vertices; its tip vertex lies `r_elbow` behind `a` along `-u`;
///   - `k_shin` (`R` its radius, `L = |b - a|`, `n = A.shin_chevrons`): armour the scale mail
///     (medium/heavy, cut by `podScaleKeepOuts(suit, shin bone)`), then `72 K n` chevron vertices
///     pointing up on the front (`+z` side): a stack running from `L / 6` above `a` (along `-u`) to
///     `b` raised from `b` by the smallest whole millimetre for which no chevron vertex lies inside
///     a sphere of `podKeepOuts(suit, shin bone)` (when no raise below `L` clears them, the shin
///     has no chevrons); with `Sp` the stack's length and `l = Sp / (3/2 + (n - 1) 2/3)`, chevron
///     `k` (0 at the top) has its point `k 2l/3` below the stack's top, is `l` tall with its ends
///     `l / 2` below its point (`drop = -l / 2`), so it spans `3l/2` along the shin and two
///     neighbours lap by `l / 3` at every `x`; each a `buildChevron` of span 0.8, `thickness = t`,
///     `lift = 2 t` in a virtual box of half extents `(R + S, Sp / 2, R + S)` whose `+y` is `-u`
///     and `+z` the frame's `+z` made orthogonal to `u`, each lower chevron outside the one above,
///     the lips of all but the topmost `k_emissive` (`12 K (n - 1)` vertices); then
///     `buildTubeShell({a + R u, b, rear, R + S + t, 3/4, 8, t, -R, k_primary}, podKeepOuts(suit,
///     shin bone))`, `rear` the frame's `-z` made orthogonal to `u`; no shin plate (chevron or
///     tube) vertex inside a `podKeepOuts` sphere and no scale vertex inside a `podScaleKeepOuts`
///     sphere (the anatomy base is not held out of them); no `k_secondary` vertex;
///   - `k_foot` (every suit): base only, `k_primary` vertices, a closed `buildFacetedLoft` boot
///   shell (8
///     points per ring) through rings running along local `forward` from the box's rear face to
///     its front face, its lowest vertices on the box's bottom face (the flat sole);
///   - each layer of a left part is its right twin's (the same kind on `k_right`) mirrored in
///     `x`: the same vertices in the same order with `position.x` and `normal.x` negated, and every
///     triangle's second and third index swapped.
///   In the bone's frame `+x` is the elbow's and knee's hinge axis, which the posed bone keeps on
///   the limb's side while the limb is bent (`detail::limbFrames`), so no armour turns around its
///   limb. Deterministic: two calls give identical meshes.
[[nodiscard]] std::array<SuitPartMeshes, k_body_part_max> buildSuitMeshes(suit::SuitType suit);

}  // namespace unbound::render3d
