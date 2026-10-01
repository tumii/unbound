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

/// \brief Points per loft ring of every suit mesh loft.
inline constexpr int k_loft_segments = 12;
/// \brief Rings per suit mesh loft.
inline constexpr int k_loft_rings = 6;
/// \brief A limb segment's radius at its far joint as a share of its radius at its near joint.
inline constexpr double k_limb_taper = 4.0 / 5.0;
/// \brief The most vertices one body part's mesh may have.
inline constexpr std::size_t k_suit_mesh_vertex_max = 1500;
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

/// \brief One chevron on the front (`+z`, forward) of a torso box centred on the origin with half
///   extents `half` (x right, y up, z forward): its point on the centre line at height `top_y -
///   drop`, its two ends at `x = +-(half.x * 4 / 5)` and height `top_y`, `height` tall.
struct ChevronShape {
    std::array<float, 3> half{};
    float top_y = 0.0f;
    float drop = 0.0f;
    float height = 0.0f;
    float thickness = 0.0f;
    MeshTone tone = MeshTone::k_primary;
};

/// \brief Two mirrored, closed, hard-edged wings.
/// \pre every half extent, `height` and `thickness` positive; `drop >= 0`; `top_y <= half.y`;
///   `top_y - drop - height >= -half.y`; `2 * thickness <= half.z * 8 / 5`. Returns an empty
///   mesh when a half extent, `height` or `thickness` is not positive.
/// \detail The right wing (`x >= 0`) is a hexahedron: its outer surface runs from the centre
///   line, where it is on the box's front face (`z = half.z`) at its lower edge, to its end at `x
///   = half.x * 4 / 5`, where its lower edge is at `z = half.z * 3 / 5` (the inscribed ellipse's
///   depth there); at both places its upper edge (`height` above the lower) is `thickness`
///   further in (smaller `z`) than its lower edge; at the centre line the lower edge is at
///   `top_y - drop - height`, the upper at `top_y - drop`, at the end `top_y - height` and
///   `top_y`. Its inner surface is the outer moved by `thickness` along `-z`, except that the
///   inner lower edge also sits `min(2 * thickness, height / 2, its outer height + half.y)` lower
///   than the outer lower edge: the bottom face is a lip facing down and forward, seen from the
///   front as a continuous step where the chevron laps the next (and never below the box's
///   bottom). So the point is lower than the ends by `drop` on the outer surface. Each of its six
///   quads is two triangles of their own three vertices with their flat normal (36 vertices, 12
///   triangles). The right wing comes first; the left wing is the right wing mirrored in `x`
///   (positions and normals, winding kept outward). Every vertex is inside the box. `vertices =
///   72`, `triangles = 24`; all vertices have `tone`.
[[nodiscard]] EntityMeshData buildChevron(ChevronShape const& chevron);

/// \brief A built-in thruster nozzle: a hard-edged ring of outer radius `radius` around `center`
///   (mm, model space) whose opening faces along the unit `axis`, with a recessed floor.
struct NozzleShape {
    std::array<float, 3> center{};
    std::array<float, 3> axis{};
    float radius = 0.0f;
    float depth = 0.0f;
    int segments = 8;
    MeshTone ring_tone = MeshTone::k_primary;
    MeshTone floor_tone = MeshTone::k_secondary;
};

/// \brief The ring and its floor as one closed, hard-edged solid.
/// \pre `radius > 0`, `depth > 0`, `segments >= 3`, `axis` unit. Returns an empty mesh when
///   `radius` or `depth` is not positive or `segments < 3`; a non-unit `axis` gives an
///   unspecified result.
/// \detail With `(u, v)` two unit vectors orthogonal to `axis` and to each other, point `k` (`k =
///   0 .. segments - 1`) of a circle of radius `s` about a centre `m` is `m + (u cos t + v sin t)
///   s` at `t = 2 pi k / segments`. The rim is a flat annulus in the plane through `center`
///   perpendicular to `axis`, between the circles of radius `radius * 3 / 4` and `radius` about
///   `center`; the inner wall runs from the rim's inner circle `depth` against `axis` to the floor,
///   the polygon of the circle of radius `radius * 3 / 4` about `center - axis * depth`; the outer
///   wall runs from the rim's outer circle to the back face, the polygon of the circle of radius
///   `radius` about `center - axis * depth`. Emitted as `buildFacetedSolid` of, in order, the
///   `segments` rim quads, the `segments` inner-wall quads, the floor, the `segments` outer-wall
///   quads and the back face: `vertices = 14 * segments`, `triangles = 8 * segments - 4`. Every
///   vertex is within `radius` of the line through `center` along `axis` and between the rim's
///   plane and the plane `depth` behind it (nothing reaches past the rim along `axis`). Floor
///   vertices have `floor_tone`, all others `ring_tone`. Closed in the sense that every geometric
///   edge has two faces, wound counter-clockwise seen from outside (the solid is the annular wall;
///   the floor faces into the cup); the floor's normal is `axis`, the back face's `-axis`.
[[nodiscard]] EntityMeshData buildNozzle(NozzleShape const& nozzle);

/// \brief Where the glowing outlet of a nozzle built with `nozzle` sits: `center - axis * depth`
///   (the floor's centre) and the floor's radius `radius * 3 / 4`.
struct NozzleOutlet {
    std::array<float, 3> center{};
    float radius = 0.0f;
};

/// \brief The outlet of `nozzle`: `{center - axis * depth, radius * 3 / 4}`. Pure, no
///   precondition beyond finite inputs.
[[nodiscard]] NozzleOutlet nozzleOutlet(NozzleShape const& nozzle);

/// \brief A thruster pod of ball radius `radius` (mm) in its own frame, `+z` the exhaust: a
///   hard-edged ball (`buildFacetedLoft` of `k_loft_rings` rings on the sphere about the
///   origin along `z`, ring `i` at `z = radius cos θ_i` of radius `radius sin θ_i`, `θ_i =
///   π (i + 1) / (k_loft_rings + 1)`, 8 segments, `k_primary`), then `buildNozzle({(0, 0, 1.5
///   radius), (0, 0, 1), 0.7 radius, 0.6 radius, 8, k_primary, k_secondary})`.
/// \pre `radius > 0`; otherwise the mesh is empty.
/// \detail Every vertex lies within `1.7 * radius` of the origin and at `z <= 1.5 * radius`;
///   `k_secondary` vertices exactly on the bell's floor, all at `z = 0.9 * radius`, outside the
///   ball; hard-edged; closed per solid; counter-clockwise seen from outside. Deterministic.
[[nodiscard]] EntityMeshData buildThrusterPod(float radius);

/// \brief The glowing outlet of `buildThrusterPod(radius)`: the bell's `nozzleOutlet`, centre
///   `(0, 0, 0.9 radius)`, radius `0.525 radius`.
[[nodiscard]] NozzleOutlet thrusterPodOutlet(float radius);

/// \brief The socket collars of every pod of `suitThrusters(suit)` whose `thrusterBone` is
///   `bone`, in suit order, in that bone's rest frame (mesh axes `(right, up, forward)`, origin
///   on `suitSkeleton(suit).joint[bone]`): per pod, `buildNozzle` with `axis` its
///   `thrusterIdleAxis` in mesh axes, `center` the pod's centre moved along `axis` by `s *
///   radius` (`s = 0` for `k_main`, `-0.5` otherwise), `radius = 1.25 *` the pod's radius,
///   `depth` the pod's radius, 8 segments, both tones `k_primary`. Empty when no pod rides
///   `bone`.
/// \pre `suit` valid.
[[nodiscard]] EntityMeshData buildThrusterSockets(suit::SuitType suit, Bone bone);

/// \brief The nozzle of thruster `index` of `suitThrusters(suit)` in the local frame of the part
///   whose mesh contains it (mesh axes `(right, up, forward)`, origin on the rest joint of the
///   part's bone): `k_backpack` for a thruster whose `thrusterBone` is `k_chest`; the shin of its
///   side (`k_left` when its centre's `right < 0`, else `k_right`) for a boot role.
///   `radius` the thruster's; `depth` half of it; `segments` 8; tones `k_primary` ring and
///   `k_secondary` floor; `axis` out of the part's surface: down (`(0, -1, 0)`) for `k_main`; for
///   a shoulder role the outward unit normal of the pack's slanted side face on its side
///   (`(+-2 h.up, -(h.right - b), 0)` normalised, `h` the pack's half extents, `b` its
///   `taper_bottom_half_right`, or `h.right` when that is 0); back (`(0, 0, -1)`) for a boot role;
///   `center` the thruster's centre in that frame moved against `axis` by the smallest whole
///   number `k >= 0` of millimetres for which every vertex of `buildNozzle` of the result lies
///   inside or within `k_suit_mesh_envelope_tolerance_mm` of the part's primitive solid (the
///   pack's box narrowed by its taper; the shin's capsule).
/// \pre `suit` valid; `index < suitThrusters(suit).size()`.
/// \detail Reads only `suitThrusters`, `suitBody` and `suitSkeleton`: a thruster moved or a part
///   resized in the modelling data moves the nozzle with it. The search stops at `k = 4096`.
[[nodiscard]] NozzleShape suitNozzle(suit::SuitType suit, std::size_t index);

/// \brief Appends `mesh` to `into`: its vertices after `into`'s, its indices offset by `into`'s
///   former vertex count. Appending to an empty mesh copies `mesh`.
void appendMesh(EntityMeshData& into, EntityMeshData const& mesh);

/// \brief One mesh per part of `suitBody(suit)`, in its order, each in the rest frame of the
///   part's bone (`bodyPartBones(kind, side).bone`): local `(x, y, z) = (right, up, forward)` of
///   the body frame, origin on `suitSkeleton(suit).joint[bone]`, millimetres.
/// \pre `suit` valid.
/// \detail For every part:
///   - not empty, at most `k_suit_mesh_vertex_max` vertices, unit normals, every tone a
///     `MeshTone` value, counter-clockwise seen from outside (positive enclosed volume; each
///     triangle's geometric normal agrees in sign with its vertices' normals);
///   - every vertex, moved back into the body frame by adding the bone's rest joint, lies inside
///     or within `k_suit_mesh_envelope_tolerance_mm` of the part's primitive solid (sphere;
///     capsule; cylinder; box; the backpack's box narrowed at each height to its
///     `backpackHalfRightAt` half width, the linear taper from `half_extents.right` at the top
///     face to `taper_bottom_half_right` at the bottom face);
///   - every `k_primary`, `k_secondary` and `k_emissive` triangle is hard-edged (its three vertex
///     normals equal its face normal); every undersuit loft is smooth;
///   - `k_head` is hard-edged with `k_primary` and `k_undersuit` vertices only: the helmet, a
///     `buildFacetedLoft` dome of `armorLayout(suit).helmet_facets` sides through the head
///     ovoid's rings (`k_primary`), then three grille slats on its lower front (`k_undersuit`
///     boxes);
///   - `k_visor` has only `k_secondary` vertices, in `armorLayout(suit).helmet_optics` separate
///     closed hard-edged solids (hexagonal prisms through the visor box's depth, in two rows);
///   - `k_backpack` is hard-edged with `k_primary` and `k_emissive` vertices only (no nozzle): a
///     spine ridge (a hexagonal prism along `up`, the pack's full depth, pointed toward the rear)
///     and a lobe on each side whose outer face is the slanted side face and whose bottom is the
///     bottom face; each lobe's rear face slopes from part-way into the pack's depth at the ridge
///     back to the pack's rear face at its outer edge, so the ridge stands out of a valley; one
///     `k_emissive` slit on each lobe's rear face;
///   - `k_foot` has `k_primary` vertices exactly when `armorLayout(suit).boots`: then it is only a
///     closed `buildFacetedLoft` boot shell through the foot loft's rings (below), its lowest
///     vertices on the box's bottom face; otherwise the foot loft below;
///   - every other part (and every part not named above as replaced) starts with a loft
///     (`buildLoft` with `k_loft_rings` rings of `k_loft_segments` points: closed, shared
///     vertices, `k_loft_rings * k_loft_segments + 2` vertices) of tone `k_undersuit`; any armour
///     follows it in the same mesh;
///   - the joint spheres (`k_shoulder_joint`, `k_elbow_joint`, `k_wrist_joint`, `k_hip_joint`,
///     `k_knee_joint`) are lofts whose ring points lie on the part's sphere, except a shoulder
///     joint when `armorLayout(suit).shoulder_caps`: its loft's ring points lie on a smaller
///     sphere about the same centre (inside the cap's faces, by at least the plate thickness), and
///     the cap follows, a `buildFacetedLoft` half dome of `k_primary` (rings from the sphere's
///     equator up to near its top, closed by flat end fans): every cap vertex lies in the upper
///     half (local `y` at or above the centre's) and within the part's radius of its centre, and
///     the dome's ring corners lie on the part's sphere (the two fan centres lie inside it, one
///     on the centre itself);
///   - `k_chest` and `k_abdomen` start with their undersuit loft; with `A = armorLayout(suit)`,
///     when the part carries chevrons (`A.chest_chevrons`, `A.abdomen_chevrons`) every ring but
///     the shared one has its front pulled back (its back unchanged) by at least `2 *
///     A.plate_thickness` and as much more as keeps its front, at every `x` the wings span, at
///     least `2 * A.plate_thickness` behind the wings' outer chord (from `half.z` on the centre
///     line to `half.z * 3 / 5` at `x = +-half.x * 4 / 5`), so no undersuit shows through a
///     chevron; the loft is followed by that many `buildChevron` chevrons (72 `k_primary`
///     vertices each) cascading down the part's front, each lapping over the next by
///     `A.chevron_overlap_percent` of its pitch; the chest's run from 7/10 of its half height above
///     its centre to three plate thicknesses above its bottom face, the abdomen's from 13/20 of its
///     half height above its centre (below the abdomen ring next to the shared ring) to 2/5 of it
///     below; the chest then has two `k_emissive` slits
///     one plate thickness tall, one on each side of `x = 0`, on the shared ring's surface just
///     above its bottom face (under the lowest chevron);
///   - `k_elbow_joint`, `k_wrist_joint`, `k_hip_joint`, `k_knee_joint`: only `k_undersuit`
///     vertices (the undersuit shows at the joints);
///   - a limb segment's (`k_upper_arm`, `k_forearm`, `k_thigh`, `k_shin`) mesh starts with an
///     undersuit loft whose rings are circles perpendicular to the segment `a`-`b`, and whose two
///     cap centres lie on `a` and on `b`; every ring point is within the part's radius `r` of the
///     line through `a` and `b`. The segment's band is `armorLayout(suit)`'s `upper_arm`,
///     `forearm`, `thigh` or `shin`. Every ring is centred on the segment (all its points equally
///     far from the line, so the loft looks the same at any roll), ring `i` at `along = i /
///     (k_loft_rings - 1)` with radius `r (1 - (1 - k_limb_taper) along^2)` (`r` at `a`,
///     `k_limb_taper r` at `b`) when the band has `rows == 0`, and otherwise the smaller of that
///     and the band's `radius cos(D / 2) - 2 * thickness`
///     (`D = 2 pi arc / plates` of the band's shape below). When the band has `rows > 0` the loft
///     is followed by `buildPlateBand` of the band's shape (exactly `rows * plates` plates, `36 *
///     rows * plates` `k_primary` vertices): `start` and `end` on the segment, `r / 2` (at most a
///     third of the segment) in from `a` and from `b`; `radius = r`; `rows`, `plates` the band's;
///     `arc = arc_percent / 100` (narrowed on a shin with a pod, below); `overlap =
///     limb_overlap_percent / 100`; `thickness = plate_thickness`; tone `k_primary`; `side` the
///     limb's outer side made orthogonal to the segment (unit): for the arms `+x` (right, away
///     from the body on a right part), for the legs `+z` (forward, the front). In the bone's
///     frame `+x` is the elbow's and knee's hinge axis, which the posed bone keeps on the limb's
///     side while the limb is bent (`detail::limbFrames`), so a band never turns around its limb.
///     A band with `rows == 0` adds no `k_primary` vertex;
///   - a shin with a pod (a shin bone some pod of `suitThrusters` has as `thrusterBone`; by the
///     mirror rule both shins of a suit with boot pods) whose band has `rows > 0`: its band's arc
///     is narrowed to a conservative share, not above `arc_percent / 100`, for which an upper
///     bound of every plate's angular reach about the segment stays at least 0.02 rad short of
///     every sampled point (on the triangles) of that shin's `buildThrusterSockets` mesh and of a
///     sphere loft on each of that shin's pods' balls that lies as far from the segment as a plate
///     reaches inward; so no plate overlaps a socket or a pod at rest. The share is found by
///     bisection and may be somewhat smaller than the largest that would fit. The shin's loft is
///     the limb loft above (centred rings) under the narrowed band. No shin has a `k_secondary`
///     vertex, and no shin mesh contains a socket or a pod (they are separate meshes);
///   - `k_neck` starts with a straight circular loft from `a` to `b` of the part's radius `r`, or
///     with `A = armorLayout(suit)` and `A.neck_rings > 0` of `r cos(pi / A.helmet_facets) - 2 *
///     A.plate_thickness` (inside every ring's flat faces); it has `k_primary` vertices exactly
///     when `A.neck_rings > 0`: then `A.neck_rings` hard-edged frustums follow, stacked from `a`
///     to `b` with pitch `p = |b - a| / A.neck_rings`, ring `i` spanning `[i p, min(|b - a|, i p +
///     p (1 + A.chevron_overlap_percent / 100))]` from `a` (the rings reuse the chevron overlap),
///     each of `A.helmet_facets` sides with its corners `r` from the segment at its lower end and
///     `r - A.plate_thickness` at its upper end, so each laps over the one below;
///   - the foot loft (without boots) runs along local `forward` from the box's rear face to its
///     front face, every ring's lowest point on the box's bottom face (the flat sole);
///   - a left part's mesh is its right twin's (the same kind on `k_right`) mirrored in `x`: the
///     same vertices in the same order with `position.x` and `normal.x` negated, and every
///     triangle's second and third index swapped.
///   The chest's lowest ring and the abdomen's highest ring coincide in the body frame (the same
///   centre and the same half axes): the torso is one continuous form across the two parts.
///   Deterministic: two calls give identical meshes.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> buildSuitMeshes(suit::SuitType suit);

}  // namespace unbound::render3d
