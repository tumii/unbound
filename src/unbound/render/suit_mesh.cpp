#include "src/unbound/render/suit_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <utility>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

struct P3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

P3 operator+(P3 const& a, P3 const& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator-(P3 const& a, P3 const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator*(P3 const& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dotP(P3 const& a, P3 const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P3 crossP(P3 const& a, P3 const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double lengthP(P3 const& a) { return std::sqrt(dotP(a, a)); }
P3 unitOrZero(P3 const& a) {
    double const len = lengthP(a);
    return len > 0.0 ? a * (1.0 / len) : P3{};
}

P3 toP3(std::array<float, 3> const& v) {
    return {static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2])};
}

std::array<float, 3> toFloat3(P3 const& v) {
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

/// \brief The angle a sphere loft's end rings keep from its poles (5 degrees): small enough that
///   the flat end caps read as the sphere's poles.
constexpr double k_pole_angle_rad = std::numbers::pi / 36.0;

/// \brief The torso's shared ring (the chest's lowest, the abdomen's highest) as a share of the
///   abdomen box's half width and half depth.
constexpr double k_waist_top_share = 0.9;

/// \brief One ring of a lofted profile: where it sits along the part (0 at the start, 1 at the
///   end) and its two half axes as shares of the part's half sizes.
struct ProfileRing {
    double along;
    double width;
    double depth;
};

using Profile = std::array<ProfileRing, static_cast<std::size_t>(k_loft_rings)>;

/// \brief The chest from its bottom face (along 0) to its top face (along 1), widest at the
///   shoulders. Ring 0's shares are unused: it is the torso's shared ring.
constexpr Profile k_chest_profile{{
    {0.0, 0.0, 0.0},
    {0.3, 0.9, 0.92},
    {0.6, 0.97, 1.0},
    {0.85, 1.0, 0.96},
    {0.95, 0.92, 0.82},
    {1.0, 0.72, 0.58},
}};

/// \brief The abdomen from its bottom face (the hips, along 0) to its top face (along 1): wider
///   at the hips, narrowest at the waist. The last ring's shares are unused: it is the torso's
///   shared ring.
constexpr Profile k_abdomen_profile{{
    {0.0, 0.8, 0.74},
    {0.15, 0.97, 0.92},
    {0.35, 0.94, 0.92},
    {0.65, 0.84, 0.86},
    {0.85, 0.86, 0.88},
    {1.0, 0.0, 0.0},
}};

/// \brief The foot from its rear face (along 0) to its front face (along 1): `width` a share of
///   the box's half width, `depth` the ring's full height as a share of the box's full height.
constexpr Profile k_foot_profile{{
    {0.0, 0.6, 0.75},
    {0.1, 0.88, 0.95},
    {0.35, 0.95, 1.0},
    {0.65, 1.0, 0.7},
    {0.88, 0.85, 0.5},
    {1.0, 0.5, 0.3},
}};

/// \brief The head ovoid's half width and half depth as shares of the head radius at the
///   equator; the visor box stands out of it in front.
constexpr double k_head_width_share = 0.88;
constexpr double k_head_depth_share = 0.9;
/// \brief How much narrower the head ovoid gets toward the chin (its lower pole).
constexpr double k_head_chin_narrowing = 0.18;

LoftRing makeRing(P3 const& center, P3 const& axis_a, P3 const& axis_b) {
    return LoftRing{toFloat3(center), toFloat3(axis_a), toFloat3(axis_b)};
}

/// \brief `offset - joint` in mesh axes `(right, up, forward)`, mm.
P3 localPoint(FrameOffsetMm offset, FrameOffsetMm joint) {
    return {static_cast<double>((offset.right - joint.right).numerical_value_in(mm)),
            static_cast<double>((offset.up - joint.up).numerical_value_in(mm)),
            static_cast<double>((offset.forward - joint.forward).numerical_value_in(mm))};
}

/// \brief A box's half sizes in mesh axes `(right, up, forward)`, mm.
P3 halfSizes(FrameOffsetMm half_extents) {
    return {static_cast<double>(half_extents.right.numerical_value_in(mm)),
            static_cast<double>(half_extents.up.numerical_value_in(mm)),
            static_cast<double>(half_extents.forward.numerical_value_in(mm))};
}

double radiusMm(BodyPart const& part) {
    return static_cast<double>(part.radius.numerical_value_in(mm));
}

/// \brief The polar angle of ring `i` of a sphere loft, from the lower pole: the end rings
///   `k_pole_angle_rad` from the poles, the others evenly between.
double polarAngle(int i) {
    return k_pole_angle_rad +
           (std::numbers::pi - 2.0 * k_pole_angle_rad) * i / static_cast<double>(k_loft_rings - 1);
}

EntityMeshData sphereMesh(P3 const& center, double radius) {
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> rings{};
    for (int i = 0; i < k_loft_rings; ++i) {
        double const polar = polarAngle(i);
        double const ring_radius = radius * std::sin(polar);
        rings[static_cast<std::size_t>(i)] =
            makeRing(center + P3{0.0, -radius * std::cos(polar), 0.0}, P3{ring_radius, 0.0, 0.0},
                     P3{0.0, 0.0, ring_radius});
    }
    return buildLoft(rings, k_loft_segments, MeshTone::k_undersuit);
}

/// \brief The rings of the head ovoid inside the head sphere (centre `center`, `radius`).
std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> headRings(P3 const& center,
                                                                       double radius) {
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> rings{};
    for (int i = 0; i < k_loft_rings; ++i) {
        double const polar = polarAngle(i);
        double const chin = 1.0 - k_head_chin_narrowing * std::max(0.0, std::cos(polar));
        double const ring_radius = radius * std::sin(polar) * chin;
        rings[static_cast<std::size_t>(i)] =
            makeRing(center + P3{0.0, -radius * std::cos(polar), 0.0},
                     P3{ring_radius * k_head_width_share, 0.0, 0.0},
                     P3{0.0, 0.0, ring_radius * k_head_depth_share});
    }
    return rings;
}

/// \brief Two unit vectors perpendicular to the unit `axis` and to each other.
std::pair<P3, P3> perpendicularPair(P3 const& axis) {
    P3 const reference = std::fabs(axis.x) < 0.9 ? P3{1.0, 0.0, 0.0} : P3{0.0, 1.0, 0.0};
    P3 const first = unitOrZero(crossP(axis, reference));
    return {first, crossP(axis, first)};
}

/// \brief A circular loft from `a` to `b`: ring `i` at `a + (b - a) * i / (k_loft_rings - 1)` of
///   radius `radius_at(i / (k_loft_rings - 1))`.
template <typename RadiusAt>
EntityMeshData segmentMesh(P3 const& a, P3 const& b, RadiusAt radius_at) {
    P3 const axis = unitOrZero(b - a);
    auto const [first, second] = perpendicularPair(axis);
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> rings{};
    for (int i = 0; i < k_loft_rings; ++i) {
        double const along = i / static_cast<double>(k_loft_rings - 1);
        double const radius = radius_at(along);
        rings[static_cast<std::size_t>(i)] =
            makeRing(a + (b - a) * along, first * radius, second * radius);
    }
    return buildLoft(rings, k_loft_segments, MeshTone::k_undersuit);
}

/// \brief A limb segment: the full `radius` at `a`, `k_limb_taper` of it at `b`, fuller near `a`
///   (the radius falls with the square of the way along).
EntityMeshData limbMesh(P3 const& a, P3 const& b, double radius) {
    return segmentMesh(a, b, [radius](double along) {
        return radius * (1.0 - (1.0 - k_limb_taper) * along * along);
    });
}

/// \brief The torso's shared ring: centred on the mirror plane at height `y`, its half axes
///   `k_waist_top_share` of the abdomen box's half width and half depth.
LoftRing sharedTorsoRing(double y, P3 const& abdomen_half) {
    return makeRing(P3{0.0, y, 0.0}, P3{abdomen_half.x * k_waist_top_share, 0.0, 0.0},
                    P3{0.0, 0.0, abdomen_half.z * k_waist_top_share});
}

/// \brief The chevron's end as a share of the torso's half width, and the inscribed ellipse's
///   depth there as a share of the half depth (`sqrt(1 - (4/5)^2) = 3/5`).
constexpr double k_chevron_end_share = 4.0 / 5.0;
constexpr double k_chevron_end_depth_share = 3.0 / 5.0;
/// \brief How far below its outer lower edge a chevron wing's inner lower edge sits, in plate
///   thicknesses: the bottom face becomes a bevelled lip facing down and forward, seen from the
///   front as a continuous step where one chevron laps the next.
constexpr double k_chevron_lip_share = 2.0;
/// \brief Samples across a chevron wing when the undersuit is fitted under it.
constexpr int k_chevron_fit_samples = 32;

/// \brief How far a torso ring of half width `width` and half depth `depth` (centred in the box
///   of half sizes `half`) has its front pulled back (its centre moved back by half of it, its
///   forward half axis shortened by half of it) so that, at every `x` the chevron wings cover
///   (`|x| <= half.x * 4 / 5`), its front lies at least `2 * thickness` behind the wings' outer
///   chord (`half.z` on the centre line to `half.z * 3 / 5` at the wing's end): the smallest such
///   amount, at least `2 * thickness`, at most `1.5 * depth`.
double chevronClearInset(double width, double depth, P3 const& half, double thickness) {
    double inset = 2.0 * thickness;
    double const reach = std::min(width, half.x * k_chevron_end_share);
    for (int i = 0; i <= k_chevron_fit_samples; ++i) {
        double const x = reach * i / k_chevron_fit_samples;
        double const share = width > 0.0 ? x / width : 1.0;
        double const s = std::sqrt(std::max(0.0, 1.0 - (share * share)));
        double const chord =
            half.z *
            (1.0 - ((1.0 - k_chevron_end_depth_share) * x / (half.x * k_chevron_end_share)));
        inset = std::max(inset, 2.0 * ((depth * s) - chord + (2.0 * thickness)) / (1.0 + s));
    }
    return std::min(inset, 1.5 * depth);
}

/// \brief A vertical loft through a box (centre `center`, half sizes `half`) along `profile`,
///   with ring `shared_index` replaced by `shared`; when `chevron_thickness > 0` every other
///   ring's front pulled back by `chevronClearInset` (its back stays), so chevrons of that
///   thickness cover it.
EntityMeshData torsoMesh(P3 const& center, P3 const& half, Profile const& profile,
                         std::size_t shared_index, LoftRing const& shared,
                         double chevron_thickness) {
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> rings{};
    double const bottom = center.y - half.y;
    for (std::size_t i = 0; i < rings.size(); ++i) {
        ProfileRing const& ring = profile[i];
        double const front_inset = chevron_thickness > 0.0
                                       ? chevronClearInset(half.x * ring.width, half.z * ring.depth,
                                                           half, chevron_thickness)
                                       : 0.0;
        rings[i] = makeRing(
            P3{center.x, bottom + 2.0 * half.y * ring.along, center.z - (front_inset / 2.0)},
            P3{half.x * ring.width, 0.0, 0.0},
            P3{0.0, 0.0, (half.z * ring.depth) - (front_inset / 2.0)});
    }
    rings[shared_index] = shared;
    return buildLoft(rings, k_loft_segments, MeshTone::k_undersuit);
}

/// \brief Points per ring of the faceted boot shell (a multiple of 4: one point on the sole).
constexpr int k_boot_segments = 8;

/// \brief The foot in its box (centre `center`, half sizes `half`): with `boots` a faceted
///   `k_primary` boot shell of `k_boot_segments` points per ring, otherwise the undersuit loft.
EntityMeshData footMesh(P3 const& center, P3 const& half, bool boots) {
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> rings{};
    double const sole = center.y - half.y;
    double const rear = center.z - half.z;
    for (std::size_t i = 0; i < rings.size(); ++i) {
        ProfileRing const& ring = k_foot_profile[i];
        double const half_height = half.y * ring.depth;
        rings[i] = makeRing(P3{center.x, sole + half_height, rear + 2.0 * half.z * ring.along},
                            P3{half.x * ring.width, 0.0, 0.0}, P3{0.0, half_height, 0.0});
    }
    if (boots) return buildFacetedLoft(rings, k_boot_segments, MeshTone::k_primary);
    return buildLoft(rings, k_loft_segments, MeshTone::k_undersuit);
}

/// \brief The six quads of a hexahedron of corners `corner[bits]` (bit 0: `+x` side, bit 1: `+y`
///   side, bit 2: `+z` side), each counter-clockwise seen from outside.
constexpr std::array<std::array<std::size_t, 4>, 6> k_hexahedron_faces{{
    {0, 4, 6, 2},
    {1, 3, 7, 5},
    {0, 1, 5, 4},
    {2, 6, 7, 3},
    {0, 2, 3, 1},
    {4, 5, 7, 6},
}};

/// \brief A hexahedron of corners `corner[bits]` (bit 0: `+x` side, bit 1: `+y` side, bit 2: `+z`
///   side), every face in `tone`.
EntityMeshData hexahedronMesh(std::array<P3, 8> const& corner, MeshTone tone) {
    std::array<FacetedFace, 6> faces{};
    for (std::size_t f = 0; f < k_hexahedron_faces.size(); ++f) {
        for (std::size_t const c : k_hexahedron_faces[f]) {
            faces[f].corners.push_back(toFloat3(corner[c]));
        }
        faces[f].tone = tone;
    }
    return buildFacetedSolid(faces);
}

/// \brief A closed prism over the convex planar polygon `outer` and its copy moved by `inset`:
///   the outer face, the inner face and one quad per edge, as `buildFacetedSolid`. `outward` is a
///   direction the outer face is to face (the polygon is reversed when it runs the other way).
template <std::size_t N>
EntityMeshData prismMesh(std::array<P3, N> outer, P3 const& inset, P3 const& outward,
                         MeshTone tone) {
    P3 newell{};
    for (std::size_t i = 0; i < N; ++i) newell = newell + crossP(outer[i], outer[(i + 1) % N]);
    if (dotP(newell, outward) < 0.0) std::reverse(outer.begin(), outer.end());
    std::array<FacetedFace, N + 2> faces{};
    for (std::size_t i = 0; i < N; ++i) {
        faces[0].corners.push_back(toFloat3(outer[i]));
        faces[1].corners.push_back(toFloat3(outer[N - 1 - i] + inset));
        P3 const& here = outer[i];
        P3 const& next = outer[(i + 1) % N];
        faces[i + 2].corners = {toFloat3(here), toFloat3(here + inset), toFloat3(next + inset),
                                toFloat3(next)};
    }
    for (FacetedFace& face : faces) face.tone = tone;
    return buildFacetedSolid(faces);
}

/// \brief As `hexahedronMesh`, each quad split into two triangles of their own vertices and flat
///   normals (the quads need not be planar).
EntityMeshData hexahedronTriangleMesh(std::array<P3, 8> const& corner, MeshTone tone) {
    std::array<FacetedFace, 12> faces{};
    for (std::size_t f = 0; f < k_hexahedron_faces.size(); ++f) {
        std::array<std::size_t, 4> const& q = k_hexahedron_faces[f];
        faces[2 * f].corners = {toFloat3(corner[q[0]]), toFloat3(corner[q[1]]),
                                toFloat3(corner[q[2]])};
        faces[(2 * f) + 1].corners = {toFloat3(corner[q[0]]), toFloat3(corner[q[2]]),
                                      toFloat3(corner[q[3]])};
        faces[2 * f].tone = tone;
        faces[(2 * f) + 1].tone = tone;
    }
    return buildFacetedSolid(faces);
}

/// \brief The bottom (`-y`) quad of `hexahedronTriangleMesh`: its two triangles' six vertices,
///   the third quad of `k_hexahedron_faces`.
constexpr std::size_t k_hexahedron_bottom_first_vertex = 12;
constexpr std::size_t k_hexahedron_bottom_vertices = 6;

/// \brief The shortest piece (mm) a tube shell facet keeps, and the margin past the start profile
///   a keep-out interval must begin at for the profile piece to stay.
constexpr double k_tube_min_piece_mm = 1.0;
/// \brief A pod keep-out sphere's radius as a multiple of the pod's radius.
constexpr double k_pod_keep_out_share = 2.0;
/// \brief The shin chevrons reach `L / k_shin_overshoot_divisor` above the knee.
constexpr double k_shin_overshoot_divisor = 6.0;

/// \brief The distance from `point` (orthogonal to the segment, relative to it) to the convex
///   quad `section` (in the same plane): 0 inside, else the least distance to an edge.
double sectionDistance(std::array<P3, 4> const& section, P3 const& point) {
    P3 const normal = crossP(section[1] - section[0], section[3] - section[0]);
    bool inside = true;
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < section.size(); ++i) {
        P3 const& here = section[i];
        P3 const& next = section[(i + 1) % section.size()];
        P3 const edge = next - here;
        if (dotP(crossP(edge, point - here), normal) < 0.0) inside = false;
        double const edge_length_sq = dotP(edge, edge);
        double const t = edge_length_sq > 0.0
                             ? std::clamp(dotP(point - here, edge) / edge_length_sq, 0.0, 1.0)
                             : 0.0;
        nearest = std::min(nearest, lengthP(point - (here + (edge * t))));
    }
    return inside ? 0.0 : nearest;
}

/// \brief How far (mm) a plate row's shoulders stay below the row before where they lap under it.
constexpr double k_lap_clearance_mm = 1.0;
/// \brief The most a plate's outer face may drop toward its near end, in plate thicknesses.
constexpr double k_lap_drop_max_share = 1.9;

/// \brief How far a band's plate faces drop from their far end to their near end: `thickness`,
///   or more where needed so that every shoulder of a staggered row lies at least
///   `k_lap_clearance_mm` under the row before it along the ray through that shoulder (the
///   flat faces of the two rows are turned by half a step against each other), at most
///   `k_lap_drop_max_share * thickness`. `far_height` is the faces' far-end distance from the
///   segment and `half_step_cos` the cosine of half the angular step.
double lapDrop(double length, int rows, double overlap, double far_height, double half_step_cos,
               double thickness) {
    double needed = thickness;
    double const pitch = length / rows;
    double const goal = (far_height * ((1.0 / half_step_cos) - 1.0)) + k_lap_clearance_mm;
    auto const row_length = [&](int row) {
        return std::min(length, (row * pitch) + (pitch * (1.0 + overlap))) - (row * pitch);
    };
    for (int row = 0; row + 1 < rows; ++row) {
        double const above_near = row * pitch;
        double const above_length = row_length(row);
        double const below_near = (row + 1) * pitch;
        double const below_length = row_length(row + 1);
        for (double const share : {0.25, 0.75}) {
            double const at = below_near + (below_length * share);
            if (at > above_near + above_length) continue;
            double const below_rise = (at - below_near) / below_length;
            double const above_rise = (at - above_near) / above_length;
            double const gain = ((1.0 - below_rise) / half_step_cos) - (1.0 - above_rise);
            if (gain > 0.0) needed = std::max(needed, goal / gain);
        }
    }
    return std::min(needed, k_lap_drop_max_share * thickness);
}

/// \brief `mesh` mirrored in `x`: `position.x` and `normal.x` negated, every triangle's second
///   and third index swapped (the winding stays counter-clockwise seen from outside).
EntityMeshData mirroredInX(EntityMeshData mesh) {
    for (EntityVertex& vertex : mesh.vertices) {
        vertex.position[0] = -vertex.position[0];
        vertex.normal[0] = -vertex.normal[0];
    }
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        std::swap(mesh.indices[i + 1], mesh.indices[i + 2]);
    }
    return mesh;
}

/// \brief `mesh` moved by `offset`.
EntityMeshData translated(EntityMeshData mesh, P3 const& offset) {
    for (EntityVertex& vertex : mesh.vertices) {
        vertex.position = toFloat3(toP3(vertex.position) + offset);
    }
    return mesh;
}

/// \brief The share of the chest's half height above its centre where the chevron cascade
///   starts (the sternum), below the shoulders' rounding.
constexpr double k_chest_chevron_top_share = 0.7;
/// \brief Where the abdomen's chevrons start and end, as shares of its half height above (and
///   below, negative) its centre: the cascade continues from the chest and stops above the hips.
///   The top stays below the abdomen loft's ring next to the shared waist ring (at 7/10 of the
///   half height), whose front is pulled back; the shared ring's is not.
constexpr double k_abdomen_chevron_top_share = 0.65;
constexpr double k_abdomen_chevron_bottom_share = -0.4;
/// \brief A chevron's point drops below its ends by this share of the ends' distance from the
///   centre line.
constexpr double k_chevron_drop_slope = 0.35;
/// \brief The chest's emissive slits run from this share to that share of the torso's shared
///   ring's half width out from the centre line.
constexpr double k_slit_inner_share = 0.15;
constexpr double k_slit_outer_share = 0.6;

/// \brief `count` chevrons down the front of a torso box (centre `center`, half sizes `half`),
///   the first one's ends at `top` and the last one's lower edge at its point at `bottom`
///   (heights relative to `center`), each lapping over the next by the layout's chevron overlap.
EntityMeshData chevronCascade(P3 const& center, P3 const& half, int count, double top,
                              double bottom, ArmorLayout const& layout) {
    EntityMeshData mesh;
    if (count <= 0) return mesh;
    double const overlap = layout.chevron_overlap_percent / 100.0;
    double const drop = half.x * k_chevron_end_share * k_chevron_drop_slope;
    double const pitch = (top - bottom - drop) / (count + overlap);
    for (int k = 0; k < count; ++k) {
        ChevronShape const shape{
            .half = toFloat3(half),
            .top_y = static_cast<float>(top - (k * pitch)),
            .drop = static_cast<float>(drop),
            .height = static_cast<float>(pitch * (1.0 + overlap)),
            .thickness = static_cast<float>(layout.plate_thickness.numerical_value_in(mm)),
            .tone = MeshTone::k_primary,
        };
        appendMesh(mesh, translated(buildChevron(shape), center));
    }
    return mesh;
}

/// \brief The two emissive slits under the chest's lowest chevron: thin strips on the torso's
///   shared ring (`shared`, centred on the mirror plane) from `k_slit_inner_share` to
///   `k_slit_outer_share` of its half width out on each side, between the heights `low` and
///   `low + thickness`, from `thickness` inside to `thickness` outside its surface.
EntityMeshData chestSlits(LoftRing const& shared, double low, double thickness) {
    double const half_width = static_cast<double>(shared.axis_a[0]);
    double const half_depth = static_cast<double>(shared.axis_b[2]);
    double const center_z = static_cast<double>(shared.center[2]);
    auto const surface_z = [&](double x) {
        double const share = x / half_width;
        return center_z + (half_depth * std::sqrt(std::max(0.0, 1.0 - (share * share))));
    };
    std::array<P3, 8> corner{};
    for (std::size_t bits = 0; bits < corner.size(); ++bits) {
        double const x =
            half_width * (((bits & 1U) != 0U) ? k_slit_outer_share : k_slit_inner_share);
        double const y = low + (((bits & 2U) != 0U) ? thickness : 0.0);
        double const z = surface_z(x) + (((bits & 4U) != 0U) ? thickness : -thickness);
        corner[bits] = P3{x, y, z};
    }
    EntityMeshData mesh = hexahedronMesh(corner, MeshTone::k_emissive);
    appendMesh(mesh, mirroredInX(mesh));
    return mesh;
}

/// \brief The chest or abdomen (`part.kind`) of a suit wearing `layout`: its undersuit loft (the
///   front pulled back by twice the plate thickness where it carries chevrons) and its chevrons;
///   the chest also its two slits.
EntityMeshData torsoArmourMesh(BodyPart const& part, P3 const& center, P3 const& half,
                               P3 const& abdomen_half, ArmorLayout const& layout) {
    bool const chest = part.kind == BodyPartKind::k_chest;
    int const count = chest ? layout.chest_chevrons : layout.abdomen_chevrons;
    double const thickness = static_cast<double>(layout.plate_thickness.numerical_value_in(mm));
    double const inset = count > 0 ? thickness : 0.0;
    LoftRing const shared =
        sharedTorsoRing(chest ? center.y - half.y : center.y + half.y, abdomen_half);
    EntityMeshData mesh = chest ? torsoMesh(center, half, k_chest_profile, 0, shared, inset)
                                : torsoMesh(center, half, k_abdomen_profile,
                                            k_abdomen_profile.size() - 1, shared, inset);
    if (chest) {
        appendMesh(mesh, chevronCascade(center, half, count, half.y * k_chest_chevron_top_share,
                                        -half.y + (3.0 * thickness), layout));
        appendMesh(mesh, chestSlits(shared, center.y - half.y + thickness, thickness));
    } else {
        appendMesh(mesh, chevronCascade(center, half, count, half.y * k_abdomen_chevron_top_share,
                                        half.y * k_abdomen_chevron_bottom_share, layout));
    }
    return mesh;
}

/// \brief Rings and segments of a shoulder cap: a faceted half dome from the joint sphere's
///   equator to `k_pole_angle_rad` short of its top.
constexpr int k_cap_rings = 4;
constexpr int k_cap_segments = 8;

/// \brief The shoulder joint (centre `center`, radius `radius`): with `layout.shoulder_caps` an
///   undersuit sphere inside the cap, of the cap's least face distance from `center` less the
///   plate thickness, then the cap (a `buildFacetedLoft` half dome of `k_cap_rings` rings of
///   `k_cap_segments` points on the joint sphere, from its equator up); otherwise the pipeline's
///   sphere.
EntityMeshData shoulderMesh(P3 const& center, double radius, ArmorLayout const& layout) {
    if (!layout.shoulder_caps) return sphereMesh(center, radius);
    std::array<LoftRing, static_cast<std::size_t>(k_cap_rings)> rings{};
    for (int i = 0; i < k_cap_rings; ++i) {
        double const polar = (std::numbers::pi / 2.0) +
                             ((std::numbers::pi / 2.0 - k_pole_angle_rad) * i / (k_cap_rings - 1));
        double const ring_radius = radius * std::sin(polar);
        rings[static_cast<std::size_t>(i)] =
            makeRing(center + P3{0.0, -radius * std::cos(polar), 0.0}, P3{ring_radius, 0.0, 0.0},
                     P3{0.0, 0.0, ring_radius});
    }
    EntityMeshData const cap = buildFacetedLoft(rings, k_cap_segments, MeshTone::k_primary);
    double inner = radius;
    for (std::size_t v = 0; v + 2 < cap.vertices.size(); v += 3) {
        double const distance =
            dotP(toP3(cap.vertices[v].normal), toP3(cap.vertices[v].position) - center);
        if (distance > 1e-6) inner = std::min(inner, distance);
    }
    double const thickness = static_cast<double>(layout.plate_thickness.numerical_value_in(mm));
    EntityMeshData mesh = sphereMesh(center, std::max(inner - thickness, radius / 2.0));
    appendMesh(mesh, cap);
    return mesh;
}

/// \brief The neck `a`-`b` of `radius`: with `layout.neck_rings > 0` an undersuit loft of `radius
///   cos(pi / helmet_facets) - 2 * plate_thickness` (inside every ring's flat faces, the limb
///   bands' allowance), then the rings: ring `i` of `n` spans `[i p, min(L, i p + p (1 +
///   chevron_overlap))]` from `a` (`L` the neck's length, `p = L / n`; the rings reuse the
///   layout's chevron overlap), a `buildFacetedLoft` frustum of `helmet_facets` sides from
///   `radius` at its lower end to `radius - plate_thickness` at its upper end, so each ring laps
///   over the one below; otherwise the pipeline's neck.
EntityMeshData neckMesh(P3 const& a, P3 const& b, double radius, ArmorLayout const& layout) {
    if (layout.neck_rings == 0) {
        return segmentMesh(a, b, [radius](double) { return radius; });
    }
    double const thickness = static_cast<double>(layout.plate_thickness.numerical_value_in(mm));
    double const under =
        (radius * std::cos(std::numbers::pi / layout.helmet_facets)) - (2.0 * thickness);
    EntityMeshData mesh = segmentMesh(a, b, [under](double) { return under; });
    P3 const segment = b - a;
    double const length = lengthP(segment);
    P3 const axis = unitOrZero(segment);
    auto const [first, second] = perpendicularPair(axis);
    double const pitch = length / layout.neck_rings;
    double const overlap = layout.chevron_overlap_percent / 100.0;
    for (int i = 0; i < layout.neck_rings; ++i) {
        double const near = i * pitch;
        double const far = std::min(length, near + (pitch * (1.0 + overlap)));
        std::array<LoftRing, 2> const rings{
            makeRing(a + (axis * near), first * radius, second * radius),
            makeRing(a + (axis * far), first * (radius - thickness), second * (radius - thickness)),
        };
        appendMesh(mesh, buildFacetedLoft(rings, layout.helmet_facets, MeshTone::k_primary));
    }
    return mesh;
}

/// \brief The grille slats on the helmet's lower front: their heights below the head's centre
///   and their half height, as shares of the head radius, and their half width and depth.
constexpr std::array<double, 3> k_slat_drop_shares{0.38, 0.5, 0.62};
constexpr double k_slat_half_height_share = 0.03;
constexpr double k_slat_half_width_share = 0.3;
constexpr double k_slat_depth_share = 0.12;

/// \brief The helmet in the head sphere (centre `center`, `radius`): a `buildFacetedLoft` dome of
///   `layout.helmet_facets` sides through the head ovoid's rings (`k_primary`), and three
///   undersuit grille slats on its lower front, each a box whose front corners lie on the sphere.
EntityMeshData helmetMesh(P3 const& center, double radius, ArmorLayout const& layout) {
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> const rings =
        headRings(center, radius);
    EntityMeshData mesh = buildFacetedLoft(rings, layout.helmet_facets, MeshTone::k_primary);
    double const half_width = radius * k_slat_half_width_share;
    double const half_height = radius * k_slat_half_height_share;
    for (double const drop_share : k_slat_drop_shares) {
        double const low = -(radius * drop_share) - half_height;
        double const high = -(radius * drop_share) + half_height;
        double const widest = std::max(low * low, high * high);
        double const front =
            std::sqrt(std::max(0.0, (radius * radius) - (half_width * half_width) - widest));
        double const back = front - (radius * k_slat_depth_share);
        std::array<P3, 8> corner{};
        for (std::size_t bits = 0; bits < corner.size(); ++bits) {
            corner[bits] =
                center + P3{((bits & 1U) != 0U) ? half_width : -half_width,
                            ((bits & 2U) != 0U) ? high : low, ((bits & 4U) != 0U) ? front : back};
        }
        appendMesh(mesh, hexahedronMesh(corner, MeshTone::k_undersuit));
    }
    return mesh;
}

/// \brief An optic's circumradius as a share of the visor's quarter height, and the distance
///   between neighbouring optics' centres in a row as a multiple of the radius.
constexpr double k_optic_radius_share = 0.8;
constexpr double k_optic_spacing = 2.4;

/// \brief `layout.helmet_optics` hexagonal prisms of `k_secondary` in the visor box (centre
///   `center`, half sizes `half`), through its full depth: the upper row the larger half, centred
///   at `half.y / 2` above the centre, the lower row `half.y / 2` below it and staggered by half a
///   spacing; each prism separate from the others.
EntityMeshData opticsMesh(P3 const& center, P3 const& half, ArmorLayout const& layout) {
    int const count = layout.helmet_optics;
    int const upper = (count + 1) / 2;
    int const lower = count - upper;
    double const radius = std::min(half.y / 2.0 * k_optic_radius_share,
                                   half.x / (k_optic_spacing * (upper + 0.5) / 2.0));
    double const spacing = radius * k_optic_spacing;
    EntityMeshData mesh;
    auto const add_row = [&](int in_row, double y, double shift) {
        for (int k = 0; k < in_row; ++k) {
            double const x = ((k - ((in_row - 1) / 2.0)) * spacing) + shift;
            std::array<P3, 6> hexagon{};
            for (std::size_t c = 0; c < hexagon.size(); ++c) {
                double const angle = std::numbers::pi / 3.0 * static_cast<double>(c);
                hexagon[c] = center + P3{x + (radius * std::cos(angle)),
                                         y + (radius * std::sin(angle)), half.z};
            }
            appendMesh(mesh, prismMesh(hexagon, P3{0.0, 0.0, -2.0 * half.z}, P3{0.0, 0.0, 1.0},
                                       MeshTone::k_secondary));
        }
    };
    add_row(upper, half.y / 2.0, 0.0);
    add_row(lower, -half.y / 2.0, (upper == lower) ? spacing / 2.0 : 0.0);
    return mesh;
}

/// \brief The share of the backpack's bottom half width the spine ridge's half width takes, the
///   share of the ridge's half width its rear flat keeps, and the shares of the pack's half depth
///   at which the ridge's side facets turn toward its rear and the lobes' rear face meets the
///   ridge (negative: behind the pack's centre plane). The lobes' rear face slopes from there
///   back to the pack's rear face at their outer edge, so the ridge stands out of a valley.
constexpr double k_ridge_half_width_share = 0.22;
constexpr double k_ridge_rear_flat_share = 0.3;
constexpr double k_ridge_shoulder_depth_share = -0.2;
constexpr double k_lobe_inner_rear_depth_share = -0.45;
/// \brief How far below the pack's top face the lobes stop, as a share of its full height.
constexpr double k_lobe_top_drop_share = 0.1;
/// \brief The pack slits' extent across a lobe's rear face, as shares of the lobe's width.
constexpr double k_pack_slit_inner_share = 0.2;
constexpr double k_pack_slit_outer_share = 0.6;

/// \brief The backpack (centre `center`, half sizes `half`): the spine ridge (a hexagonal prism
///   along `y`, full depth, pointed toward the rear), a lobe on each side (a hexahedron from
///   inside the ridge out to the slanted side face, from the bottom face to just below the top
///   face, its rear face sloping from part-way in at the ridge to the pack's rear face at its
///   outer edge), and one emissive slit on each lobe's rear face.
EntityMeshData packMesh(BodyPart const& pack, P3 const& center, P3 const& half,
                        ArmorLayout const& layout) {
    double const thickness = static_cast<double>(layout.plate_thickness.numerical_value_in(mm));
    double const taper = static_cast<double>(pack.taper_bottom_half_right.numerical_value_in(mm));
    double const bottom_half_width = taper > 0.0 ? taper : half.x;
    double const bottom_y = center.y - half.y;
    double const slope = (half.x - bottom_half_width) / (2.0 * half.y);
    double const low = bottom_y;
    double const high = center.y + half.y;
    double const front = center.z + half.z;
    double const rear = center.z - half.z;
    double const ridge = bottom_half_width * k_ridge_half_width_share;
    std::array<P3, 6> const ridge_section{
        P3{center.x - ridge, low, front},
        P3{center.x + ridge, low, front},
        P3{center.x + ridge, low, center.z + (half.z * k_ridge_shoulder_depth_share)},
        P3{center.x + (ridge * k_ridge_rear_flat_share), low, rear},
        P3{center.x - (ridge * k_ridge_rear_flat_share), low, rear},
        P3{center.x - ridge, low, center.z + (half.z * k_ridge_shoulder_depth_share)},
    };
    EntityMeshData mesh =
        prismMesh(ridge_section, P3{0.0, high - low, 0.0}, P3{0.0, -1.0, 0.0}, MeshTone::k_primary);
    double const lobe_top = high - (2.0 * half.y * k_lobe_top_drop_share);
    double const lobe_inner_rear = center.z + (half.z * k_lobe_inner_rear_depth_share);
    auto const lobe_outer_x = [&](double y) {
        return center.x + bottom_half_width + (slope * (y - bottom_y));
    };
    double const lobe_inner_x = center.x + (ridge / 2.0);
    std::array<P3, 8> lobe{};
    for (std::size_t bits = 0; bits < lobe.size(); ++bits) {
        bool const outer = (bits & 1U) != 0U;
        double const y = ((bits & 2U) != 0U) ? lobe_top : low;
        double const back = outer ? rear : lobe_inner_rear;
        lobe[bits] =
            P3{outer ? lobe_outer_x(y) : lobe_inner_x, y, ((bits & 4U) != 0U) ? front : back};
    }
    EntityMeshData side = hexahedronTriangleMesh(lobe, MeshTone::k_primary);
    double const slit_width = lobe_outer_x(center.y) - lobe_inner_x;
    std::array<P3, 8> slit{};
    for (std::size_t bits = 0; bits < slit.size(); ++bits) {
        double const share =
            ((bits & 1U) != 0U) ? k_pack_slit_outer_share : k_pack_slit_inner_share;
        double const face_z = lobe_inner_rear + ((rear - lobe_inner_rear) * share);
        slit[bits] = P3{lobe_inner_x + (slit_width * share),
                        center.y + (((bits & 2U) != 0U) ? thickness : 0.0),
                        face_z + (((bits & 4U) != 0U) ? thickness : -thickness)};
    }
    appendMesh(side, hexahedronTriangleMesh(slit, MeshTone::k_emissive));
    appendMesh(mesh, side);
    appendMesh(mesh, mirroredInX(side));
    return mesh;
}

/// \brief How far a limb's plate band stops short of each of its joints, as a share of the
///   segment's radius: the undersuit and the joint sphere show between two bands.
constexpr double k_band_end_inset_share = 0.5;

/// \brief What every part's mesh reads beyond the part itself.
struct PartContext {
    suit::SuitType suit;
    P3 abdomen_half;
    ArmorLayout layout;
};

/// \brief The band `layout` puts on a limb segment of `kind`.
PlateBand limbBand(ArmorLayout const& layout, BodyPartKind kind) {
    switch (kind) {
        case BodyPartKind::k_upper_arm:
            return layout.upper_arm;
        case BodyPartKind::k_forearm:
            return layout.forearm;
        case BodyPartKind::k_thigh:
            return layout.thigh;
        case BodyPartKind::k_shin:
            return layout.shin;
        default:
            return PlateBand{.rows = 0, .plates = 0, .arc_percent = 0};
    }
}

/// \brief The direction a band on a right-side limb segment of `kind` is centred on, in the
///   bone's rest frame before it is made orthogonal to the segment: the arms' outer side (`+x`,
///   away from the body), the legs' front (`+z`).
P3 limbBandSide(BodyPartKind kind) {
    bool const arm = kind == BodyPartKind::k_upper_arm || kind == BodyPartKind::k_forearm;
    return arm ? P3{1.0, 0.0, 0.0} : P3{0.0, 0.0, 1.0};
}

/// \brief The plate band of `band` on the segment `a`-`b` of radius `radius`: it runs from
///   `k_band_end_inset_share * radius` past `a` to as far before `b` (the joints between bands
///   show undersuit), around `limbBandSide(kind)` made orthogonal to the segment, `arc` its share
///   of the circumference.
PlateBandShape limbBandShape(P3 const& a, P3 const& b, double radius, PlateBand band, double arc,
                             BodyPartKind kind, ArmorLayout const& layout) {
    P3 const segment = b - a;
    double const length = lengthP(segment);
    P3 const axis = unitOrZero(segment);
    double const inset = std::min(radius * k_band_end_inset_share, length / 3.0);
    P3 const raw_side = limbBandSide(kind);
    P3 const side = unitOrZero(raw_side - (axis * dotP(raw_side, axis)));
    return PlateBandShape{
        .start = toFloat3(a + (axis * inset)),
        .end = toFloat3(b - (axis * inset)),
        .side = toFloat3(side),
        .radius = static_cast<float>(radius),
        .rows = band.rows,
        .plates = band.plates,
        .arc = static_cast<float>(arc),
        .overlap = static_cast<float>(layout.limb_overlap_percent / 100.0),
        .thickness = static_cast<float>(layout.plate_thickness.numerical_value_in(mm)),
        .tone = MeshTone::k_primary,
    };
}

/// \brief The undersuit radius under `shape`: `radius cos(D / 2) - 2 * thickness`.
double underBandRadius(PlateBandShape const& shape) {
    double const step = 2.0 * std::numbers::pi * static_cast<double>(shape.arc) / shape.plates;
    return (static_cast<double>(shape.radius) * std::cos(step / 2.0)) -
           (2.0 * static_cast<double>(shape.thickness));
}

/// \brief A limb segment `a`-`b` of `radius` carrying `band`: the pipeline's limb loft held to
///   the radius under the band, then the band's plates.
EntityMeshData armouredLimbMesh(P3 const& a, P3 const& b, double radius, PlateBand band,
                                BodyPartKind kind, ArmorLayout const& layout) {
    PlateBandShape const shape =
        limbBandShape(a, b, radius, band, band.arc_percent / 100.0, kind, layout);
    double const under = underBandRadius(shape);
    EntityMeshData mesh = segmentMesh(a, b, [radius, under](double along) {
        return std::min(under, radius * (1.0 - (1.0 - k_limb_taper) * along * along));
    });
    appendMesh(mesh, buildPlateBand(shape));
    return mesh;
}

/// \brief The angular margin (rad) a shin's band keeps from its pods and sockets.
constexpr double k_pod_band_margin_rad = 0.02;
/// \brief Bisection steps for the shin band's arc.
constexpr int k_arc_search_steps = 40;
/// \brief Samples per triangle edge when an obstacle's surface is scanned for the band's gap.
constexpr int k_clearance_samples = 8;

/// \brief A conservative arc `<= max_arc` (bisection on an upper bound of the plates' reach, so
///   possibly smaller than the largest that would fit) for which the band of `shape` (with that
///   arc) keeps every plate at least `k_pod_band_margin_rad` in angle about the segment from
///   every sampled point of `obstacle`'s triangles that lies as far from the segment as a plate
///   can reach inward, the band centred on `shape.side`.
double bandArcClearOf(PlateBandShape shape, EntityMeshData const& obstacle, double max_arc) {
    P3 const start = toP3(shape.start);
    P3 const axis = unitOrZero(toP3(shape.end) - start);
    P3 const side = toP3(shape.side);
    P3 const side_normal = crossP(axis, side);
    double const thickness = shape.thickness;
    double const radius = shape.radius;
    double const shell =
        (radius * std::cos(std::numbers::pi * max_arc / shape.plates)) - (2.0 * thickness);
    double nearest_gap = std::numbers::pi;
    auto const consider = [&](P3 const& point) {
        P3 const offset = point - start;
        P3 const radial = offset - (axis * dotP(offset, axis));
        if (lengthP(radial) < shell) return;
        double const angle = std::fabs(std::atan2(dotP(radial, side_normal), dotP(radial, side)));
        nearest_gap = std::min(nearest_gap, angle);
    };
    for (std::size_t t = 0; t + 2 < obstacle.indices.size(); t += 3) {
        P3 const p0 = toP3(obstacle.vertices[obstacle.indices[t]].position);
        P3 const p1 = toP3(obstacle.vertices[obstacle.indices[t + 1]].position);
        P3 const p2 = toP3(obstacle.vertices[obstacle.indices[t + 2]].position);
        for (int i = 0; i <= k_clearance_samples; ++i) {
            for (int j = 0; i + j <= k_clearance_samples; ++j) {
                double const s = static_cast<double>(i) / k_clearance_samples;
                double const r = static_cast<double>(j) / k_clearance_samples;
                consider(p0 + ((p1 - p0) * s) + ((p2 - p0) * r));
            }
        }
    }
    auto const reach = [&](double arc) {
        double const step = 2.0 * std::numbers::pi * arc / shape.plates;
        double const inner_height = (radius * std::cos(step / 2.0)) - (2.0 * thickness);
        return (std::numbers::pi * arc) +
               std::atan2(radius * std::sin(step / 2.0), std::max(inner_height, 1e-6));
    };
    double const limit = nearest_gap - k_pod_band_margin_rad;
    if (reach(max_arc) <= limit) return max_arc;
    double low = 0.0;
    double high = max_arc;
    for (int i = 0; i < k_arc_search_steps; ++i) {
        double const middle = (low + high) / 2.0;
        (reach(middle) <= limit ? low : high) = middle;
    }
    return low;
}

/// \brief What a right shin's band must keep clear of, in the right shin's rest frame (mesh
///   axes): the shin's sockets (`buildThrusterSockets`) and a sphere loft on each pod's ball, or an
///   empty mesh when no pod rides the right shin.
EntityMeshData rightShinPodObstacles(suit::SuitType suit) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(Bone::k_right_shin)];
    EntityMeshData obstacles = buildThrusterSockets(suit, Bone::k_right_shin);
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != Bone::k_right_shin) continue;
        appendMesh(obstacles, sphereMesh(localPoint(pod.center, joint),
                                         static_cast<double>(pod.radius.numerical_value_in(mm))));
    }
    return obstacles;
}

/// \brief A right shin `a`-`b` of `radius` carrying `band` and pods: as `armouredLimbMesh`, the
///   band's arc narrowed (`bandArcClearOf`) so no plate reaches `obstacles`.
EntityMeshData podShinMesh(P3 const& a, P3 const& b, double radius, PlateBand band,
                           ArmorLayout const& layout, EntityMeshData const& obstacles) {
    PlateBandShape shape =
        limbBandShape(a, b, radius, band, band.arc_percent / 100.0, BodyPartKind::k_shin, layout);
    shape.arc = static_cast<float>(bandArcClearOf(shape, obstacles, band.arc_percent / 100.0));
    double const under = underBandRadius(shape);
    EntityMeshData mesh = segmentMesh(a, b, [radius, under](double along) {
        return std::min(under, radius * (1.0 - (1.0 - k_limb_taper) * along * along));
    });
    appendMesh(mesh, buildPlateBand(shape));
    return mesh;
}

/// \brief The mesh of `part` (a centre or right-side part) in the frame of its bone, whose rest
///   joint is `joint`.
EntityMeshData partMesh(BodyPart const& part, FrameOffsetMm joint, PartContext const& context) {
    P3 const a = localPoint(part.a, joint);
    P3 const b = localPoint(part.b, joint);
    P3 const half = halfSizes(part.half_extents);
    P3 const& abdomen_half = context.abdomen_half;
    switch (part.kind) {
        case BodyPartKind::k_head:
            return helmetMesh(a, radiusMm(part), context.layout);
        case BodyPartKind::k_visor:
            return opticsMesh(a, half, context.layout);
        case BodyPartKind::k_neck:
            return neckMesh(a, b, radiusMm(part), context.layout);
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
            return torsoArmourMesh(part, a, half, abdomen_half, context.layout);
        case BodyPartKind::k_backpack:
            return packMesh(part, a, half, context.layout);
        case BodyPartKind::k_shoulder_joint:
            return shoulderMesh(a, radiusMm(part), context.layout);
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_wrist_joint:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
            return sphereMesh(a, radiusMm(part));
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_shin: {
            PlateBand const band = limbBand(context.layout, part.kind);
            if (band.rows == 0) return limbMesh(a, b, radiusMm(part));
            if (part.kind == BodyPartKind::k_shin) {
                EntityMeshData const obstacles = rightShinPodObstacles(context.suit);
                if (!obstacles.vertices.empty()) {
                    return podShinMesh(a, b, radiusMm(part), band, context.layout, obstacles);
                }
            }
            return armouredLimbMesh(a, b, radiusMm(part), band, part.kind, context.layout);
        }
        case BodyPartKind::k_foot:
            return footMesh(a, half, context.layout.boots);
    }
    return {};
}

}  // namespace

EntityMeshData buildLoft(std::span<LoftRing const> rings, int segments, MeshTone tone) {
    if (rings.size() < 2 || segments < 3) return {};
    for (LoftRing const& ring : rings) {
        if (lengthP(toP3(ring.axis_a)) == 0.0 || lengthP(toP3(ring.axis_b)) == 0.0) return {};
    }
    std::size_t const ring_count = rings.size();
    auto const segment_count = static_cast<std::size_t>(segments);
    std::vector<P3> positions;
    positions.reserve(ring_count * segment_count + 2);
    for (LoftRing const& ring : rings) {
        P3 const center = toP3(ring.center);
        P3 const axis_a = toP3(ring.axis_a);
        P3 const axis_b = toP3(ring.axis_b);
        for (std::size_t j = 0; j < segment_count; ++j) {
            double const t = 2.0 * std::numbers::pi * static_cast<double>(j) /
                             static_cast<double>(segment_count);
            positions.push_back(center + axis_a * std::cos(t) + axis_b * std::sin(t));
        }
    }
    positions.push_back(toP3(rings.front().center));
    positions.push_back(toP3(rings.back().center));
    auto const first_center = static_cast<std::uint32_t>(ring_count * segment_count);
    std::uint32_t const last_center = first_center + 1;

    bool const forward_winding = dotP(crossP(toP3(rings[0].axis_a), toP3(rings[0].axis_b)),
                                      toP3(rings[1].center) - toP3(rings[0].center)) >= 0.0;
    auto const point = [segment_count](std::size_t ring, std::size_t j) {
        return static_cast<std::uint32_t>(ring * segment_count + j % segment_count);
    };

    std::vector<P3> normal_sums(positions.size());
    std::vector<std::uint32_t> indices;
    indices.reserve(6 * segment_count * ring_count);
    auto const add_triangle = [&indices](std::uint32_t i0, std::uint32_t i1, std::uint32_t i2) {
        indices.push_back(i0);
        indices.push_back(i1);
        indices.push_back(i2);
    };
    auto const add_face_normal = [&normal_sums](std::initializer_list<std::uint32_t> corners,
                                                P3 const& normal) {
        P3 const unit = unitOrZero(normal);
        for (std::uint32_t const corner : corners) normal_sums[corner] = normal_sums[corner] + unit;
    };

    for (std::size_t r = 0; r + 1 < ring_count; ++r) {
        for (std::size_t j = 0; j < segment_count; ++j) {
            std::uint32_t const p00 = point(r, j);
            std::uint32_t const p01 = point(r, j + 1);
            std::uint32_t const p10 = point(r + 1, j);
            std::uint32_t const p11 = point(r + 1, j + 1);
            P3 const diagonal_normal =
                crossP(positions[p11] - positions[p00], positions[p10] - positions[p01]);
            if (forward_winding) {
                add_triangle(p00, p01, p11);
                add_triangle(p00, p11, p10);
                add_face_normal({p00, p01, p10, p11}, diagonal_normal);
            } else {
                add_triangle(p00, p11, p01);
                add_triangle(p00, p10, p11);
                add_face_normal({p00, p01, p10, p11}, diagonal_normal * -1.0);
            }
        }
    }
    std::size_t const last_ring = ring_count - 1;
    for (std::size_t j = 0; j < segment_count; ++j) {
        std::uint32_t const first_j = point(0, j);
        std::uint32_t const first_next = point(0, j + 1);
        std::uint32_t const last_j = point(last_ring, j);
        std::uint32_t const last_next = point(last_ring, j + 1);
        std::array<std::uint32_t, 3> const start_cap =
            forward_winding ? std::array<std::uint32_t, 3>{first_center, first_next, first_j}
                            : std::array<std::uint32_t, 3>{first_center, first_j, first_next};
        std::array<std::uint32_t, 3> const end_cap =
            forward_winding ? std::array<std::uint32_t, 3>{last_center, last_j, last_next}
                            : std::array<std::uint32_t, 3>{last_center, last_next, last_j};
        for (std::array<std::uint32_t, 3> const& cap : {start_cap, end_cap}) {
            add_triangle(cap[0], cap[1], cap[2]);
            add_face_normal({cap[0], cap[1], cap[2]},
                            crossP(positions[cap[1]] - positions[cap[0]],
                                   positions[cap[2]] - positions[cap[0]]));
        }
    }

    EntityMeshData mesh;
    mesh.vertices.reserve(positions.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
        mesh.vertices.push_back(EntityVertex{.position = toFloat3(positions[i]),
                                             .normal = toFloat3(unitOrZero(normal_sums[i])),
                                             .tone = static_cast<std::uint32_t>(tone)});
    }
    mesh.indices = std::move(indices);
    return mesh;
}

EntityMeshData buildFacetedSolid(std::span<FacetedFace const> faces) {
    EntityMeshData mesh;
    for (FacetedFace const& face : faces) {
        std::size_t const corner_count = face.corners.size();
        if (corner_count < 3) continue;
        P3 newell{};
        for (std::size_t i = 0; i < corner_count; ++i) {
            P3 const current = toP3(face.corners[i]);
            P3 const next = toP3(face.corners[(i + 1) % corner_count]);
            newell = newell + P3{(current.y - next.y) * (current.z + next.z),
                                 (current.z - next.z) * (current.x + next.x),
                                 (current.x - next.x) * (current.y + next.y)};
        }
        std::array<float, 3> const normal = toFloat3(unitOrZero(newell));
        auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
        for (std::array<float, 3> const& corner : face.corners) {
            mesh.vertices.push_back(EntityVertex{.position = corner,
                                                 .normal = normal,
                                                 .tone = static_cast<std::uint32_t>(face.tone)});
        }
        for (std::size_t k = 1; k + 1 < corner_count; ++k) {
            mesh.indices.push_back(base);
            mesh.indices.push_back(base + static_cast<std::uint32_t>(k));
            mesh.indices.push_back(base + static_cast<std::uint32_t>(k + 1));
        }
    }
    return mesh;
}

EntityMeshData buildFacetedLoft(std::span<LoftRing const> rings, int segments, MeshTone tone) {
    EntityMeshData const smooth = buildLoft(rings, segments, tone);
    EntityMeshData mesh;
    mesh.vertices.reserve(smooth.indices.size());
    mesh.indices.reserve(smooth.indices.size());
    for (std::size_t i = 0; i + 2 < smooth.indices.size(); i += 3) {
        P3 const p0 = toP3(smooth.vertices[smooth.indices[i]].position);
        P3 const p1 = toP3(smooth.vertices[smooth.indices[i + 1]].position);
        P3 const p2 = toP3(smooth.vertices[smooth.indices[i + 2]].position);
        std::array<float, 3> const normal = toFloat3(unitOrZero(crossP(p1 - p0, p2 - p0)));
        for (P3 const& corner : {p0, p1, p2}) {
            mesh.indices.push_back(static_cast<std::uint32_t>(mesh.vertices.size()));
            mesh.vertices.push_back(EntityVertex{.position = toFloat3(corner),
                                                 .normal = normal,
                                                 .tone = static_cast<std::uint32_t>(tone)});
        }
    }
    return mesh;
}

EntityMeshData buildPlateBand(PlateBandShape const& band) {
    P3 const start = toP3(band.start);
    P3 const segment = toP3(band.end) - start;
    double const length = lengthP(segment);
    if (band.rows < 1 || band.plates < 3 || band.radius <= 0.0f || band.thickness <= 0.0f ||
        length <= 0.0) {
        return {};
    }
    P3 const along_unit = segment * (1.0 / length);
    P3 const side = toP3(band.side);
    P3 const side_normal = crossP(along_unit, side);
    double const radius = band.radius;
    double const thickness = band.thickness;
    double const pitch = length / band.rows;
    double const step = 2.0 * std::numbers::pi * static_cast<double>(band.arc) / band.plates;
    double const half_width_slope = std::tan(step / 2.0);
    double const far_height = radius * std::cos(step / 2.0);
    double const drop =
        lapDrop(length, band.rows, band.overlap, far_height, std::cos(step / 2.0), thickness);
    EntityMeshData mesh;
    for (int row = 0; row < band.rows; ++row) {
        double const near = row * pitch;
        double const far = std::min(length, near + (pitch * (1.0 + band.overlap)));
        double const plate_length = far - near;
        double const shift = (row % 2 == 1) ? step / 2.0 : 0.0;
        for (int plate = 0; plate < band.plates; ++plate) {
            double const angle = ((plate - ((band.plates - 1) / 2.0)) * step) + shift;
            P3 const out = (side * std::cos(angle)) + (side_normal * std::sin(angle));
            P3 const lateral = crossP(along_unit, out);
            auto const outer_point = [&](double at, double side_sign) {
                double const height = far_height - drop + (drop * (at - near) / plate_length);
                return start + (along_unit * at) + (out * height) +
                       (lateral * (side_sign * height * half_width_slope));
            };
            double const quarter = plate_length / 4.0;
            std::array<P3, 6> const outer{
                outer_point(near, 0.0),           outer_point(near + quarter, 1.0),
                outer_point(far - quarter, 1.0),  outer_point(far, 0.0),
                outer_point(far - quarter, -1.0), outer_point(near + quarter, -1.0),
            };
            appendMesh(mesh, prismMesh(outer, out * -thickness, out, band.tone));
        }
    }
    return mesh;
}

EntityMeshData buildChevron(ChevronShape const& chevron) {
    P3 const half = toP3(chevron.half);
    if (half.x <= 0.0 || half.y <= 0.0 || half.z <= 0.0 || chevron.height <= 0.0f ||
        chevron.thickness <= 0.0f || !(chevron.span > 0.0f) || !(chevron.span < 1.0f)) {
        return {};
    }
    bool const default_span = chevron.span == 0.8f;
    double const span = static_cast<double>(chevron.span);
    double const thickness = chevron.thickness;
    double const end_x = half.x * (default_span ? k_chevron_end_share : span);
    double const end_z =
        half.z * (default_span ? k_chevron_end_depth_share : std::sqrt(1.0 - (span * span)));
    double const center_upper = static_cast<double>(chevron.top_y) - chevron.drop;
    double const center_lower = center_upper - chevron.height;
    double const end_upper = chevron.top_y;
    double const end_lower = end_upper - chevron.height;
    double const bevel =
        std::min(k_chevron_lip_share * thickness, static_cast<double>(chevron.height) / 2.0);
    std::array<P3, 8> corner{};
    for (std::size_t bits = 0; bits < corner.size(); ++bits) {
        bool const at_end = (bits & 1U) != 0U;
        bool const upper = (bits & 2U) != 0U;
        bool const outer = (bits & 4U) != 0U;
        double const x = at_end ? end_x : 0.0;
        double const lower_y = at_end ? end_lower : center_lower;
        double const upper_y = at_end ? end_upper : center_upper;
        double const lower_z = at_end ? end_z : half.z;
        double const z = lower_z - (upper ? thickness : 0.0) - (outer ? 0.0 : thickness);
        double const lip = (!upper && !outer) ? -std::min(bevel, lower_y + half.y) : 0.0;
        corner[bits] = P3{x, (upper ? upper_y : lower_y) + lip, z};
    }
    EntityMeshData mesh = hexahedronTriangleMesh(corner, chevron.tone);
    for (std::size_t v = k_hexahedron_bottom_first_vertex;
         v < k_hexahedron_bottom_first_vertex + k_hexahedron_bottom_vertices; ++v) {
        mesh.vertices[v].tone = static_cast<std::uint32_t>(chevron.lip_tone);
    }
    appendMesh(mesh, mirroredInX(mesh));
    return mesh;
}

EntityMeshData buildTubeShell(TubeShellShape const& shell,
                              std::span<KeepOutSphere const> keep_out) {
    P3 const start = toP3(shell.start);
    P3 const segment = toP3(shell.end) - start;
    double const length = lengthP(segment);
    if (shell.facets < 2 || shell.facets % 2 != 0 || !(shell.radius > 0.0f) ||
        !(shell.thickness > 0.0f) || !(length > 0.0)) {
        return {};
    }
    P3 const axis = segment * (1.0 / length);
    P3 const side = toP3(shell.side);
    P3 const side_normal = crossP(axis, side);
    double const radius = shell.radius;
    double const thickness = shell.thickness;
    double const half_arc = std::numbers::pi * static_cast<double>(shell.arc);
    double const start_point = shell.start_point;
    double const profile_end = std::max(0.0, -start_point) + k_tube_min_piece_mm;
    auto const profile = [&](double theta) {
        return -start_point * (1.0 - (std::fabs(theta) / half_arc));
    };
    auto const radial = [&](double theta) {
        return (side * std::cos(theta)) + (side_normal * std::sin(theta));
    };
    EntityMeshData mesh;
    for (int k = 0; k < shell.facets; ++k) {
        double const theta0 = -half_arc + (2.0 * half_arc * k / shell.facets);
        double const theta1 = -half_arc + (2.0 * half_arc * (k + 1) / shell.facets);
        P3 const out = radial((theta0 + theta1) / 2.0);
        P3 const corner0 = radial(theta0) * radius;
        P3 const corner1 = radial(theta1) * radius;
        P3 const inset = out * -thickness;
        std::array<P3, 4> const section{corner0, corner1, corner1 + inset, corner0 + inset};
        double const p0 = profile(theta0);
        double const p1 = profile(theta1);
        std::vector<std::pair<double, double>> removed;
        for (KeepOutSphere const& sphere : keep_out) {
            P3 const offset = toP3(sphere.center) - start;
            double const along = dotP(offset, axis);
            double const reach = sphere.radius;
            P3 const across = offset - (axis * along);
            if (!(sectionDistance(section, across) < reach)) continue;
            double const low = along - reach;
            double const high = along + reach;
            if (high <= std::min(p0, p1) || low >= length) continue;
            removed.emplace_back(low, high);
        }
        std::sort(removed.begin(), removed.end());
        auto const emit = [&](double cut_before, double cut_after) {
            double const s0 = std::max(p0, cut_before);
            double const s1 = std::max(p1, cut_before);
            double const e = std::min(length, cut_after);
            if (e - s0 < k_tube_min_piece_mm || e - s1 < k_tube_min_piece_mm) return;
            std::array<P3, 4> const outer{
                start + (axis * s0) + corner0, start + (axis * s1) + corner1,
                start + (axis * e) + corner1, start + (axis * e) + corner0};
            appendMesh(mesh, prismMesh(outer, inset, out, shell.tone));
        };
        bool keeps_profile = true;
        double cursor = -std::numeric_limits<double>::infinity();
        for (auto const& [low, high] : removed) {
            if (keeps_profile) {
                if (low >= profile_end) emit(cursor, low);
                keeps_profile = false;
                cursor = high;
                continue;
            }
            if (low > cursor) emit(cursor, low);
            cursor = std::max(cursor, high);
        }
        emit(cursor, length);
    }
    return mesh;
}

std::vector<KeepOutSphere> podKeepOuts(suit::SuitType suit, Bone bone) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(bone)];
    std::vector<KeepOutSphere> spheres;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != bone) continue;
        spheres.push_back(KeepOutSphere{
            .center = toFloat3(localPoint(pod.center, joint)),
            .radius = static_cast<float>(k_pod_keep_out_share *
                                         static_cast<double>(pod.radius.numerical_value_in(mm)))});
    }
    return spheres;
}

float armorOvershoot(suit::SuitType suit, BodyPartKind kind) {
    for (BodyPart const& part : suitBody(suit)) {
        if (part.side != BodySide::k_right) continue;
        if (kind == BodyPartKind::k_shin && part.kind == BodyPartKind::k_shin) {
            return static_cast<float>(lengthP(localPoint(part.b, part.a)) /
                                      k_shin_overshoot_divisor);
        }
        if (kind == BodyPartKind::k_forearm && part.kind == BodyPartKind::k_elbow_joint) {
            return static_cast<float>(radiusMm(part));
        }
    }
    return 0.0f;
}

EntityMeshData buildNozzle(NozzleShape const& nozzle) {
    if (nozzle.radius <= 0.0f || nozzle.depth <= 0.0f || nozzle.segments < 3) return {};
    P3 const center = toP3(nozzle.center);
    P3 const axis = toP3(nozzle.axis);
    auto const [u, v] = perpendicularPair(unitOrZero(axis));
    double const outer = nozzle.radius;
    double const inner = outer * 3.0 / 4.0;
    P3 const back_center = center - (axis * static_cast<double>(nozzle.depth));
    auto const count = static_cast<std::size_t>(nozzle.segments);
    auto const point = [&](P3 const& middle, double radius, std::size_t k) {
        double const t =
            2.0 * std::numbers::pi * static_cast<double>(k % count) / static_cast<double>(count);
        return middle + (((u * std::cos(t)) + (v * std::sin(t))) * radius);
    };
    auto const face = [](std::vector<P3> corners, P3 const& outward, MeshTone tone) {
        P3 newell{};
        for (std::size_t i = 0; i < corners.size(); ++i) {
            newell = newell + crossP(corners[i], corners[(i + 1) % corners.size()]);
        }
        if (dotP(newell, outward) < 0.0) std::reverse(corners.begin(), corners.end());
        FacetedFace out{.corners = {}, .tone = tone};
        for (P3 const& corner : corners) out.corners.push_back(toFloat3(corner));
        return out;
    };
    std::vector<FacetedFace> faces;
    for (std::size_t k = 0; k < count; ++k) {
        faces.push_back(face({point(center, outer, k), point(center, outer, k + 1),
                              point(center, inner, k + 1), point(center, inner, k)},
                             axis, nozzle.ring_tone));
    }
    for (std::size_t k = 0; k < count; ++k) {
        P3 const middle = point(center, 1.0, k) + point(center, 1.0, k + 1) - (center * 2.0);
        faces.push_back(face({point(center, inner, k), point(center, inner, k + 1),
                              point(back_center, inner, k + 1), point(back_center, inner, k)},
                             middle * -1.0, nozzle.ring_tone));
    }
    std::vector<P3> floor;
    for (std::size_t k = 0; k < count; ++k) floor.push_back(point(back_center, inner, k));
    faces.push_back(face(floor, axis, nozzle.floor_tone));
    for (std::size_t k = 0; k < count; ++k) {
        P3 const middle = point(center, 1.0, k) + point(center, 1.0, k + 1) - (center * 2.0);
        faces.push_back(face({point(center, outer, k), point(center, outer, k + 1),
                              point(back_center, outer, k + 1), point(back_center, outer, k)},
                             middle, nozzle.ring_tone));
    }
    std::vector<P3> back;
    for (std::size_t k = 0; k < count; ++k) back.push_back(point(back_center, outer, k));
    faces.push_back(face(back, axis * -1.0, nozzle.ring_tone));
    return buildFacetedSolid(faces);
}

NozzleOutlet nozzleOutlet(NozzleShape const& nozzle) {
    P3 const floor_center =
        toP3(nozzle.center) - (toP3(nozzle.axis) * static_cast<double>(nozzle.depth));
    return NozzleOutlet{.center = toFloat3(floor_center), .radius = nozzle.radius * 3.0f / 4.0f};
}

/// \brief Segments of every pod ball and bell and every socket collar.
constexpr int k_pod_segments = 8;
/// \brief The bell of a pod of ball radius `r`, as shares of `r`: its rim centre's height above
///   the ball's centre, its outer radius and its depth.
constexpr double k_pod_bell_center_share = 1.5;
constexpr double k_pod_bell_radius_share = 0.7;
constexpr double k_pod_bell_depth_share = 0.6;
/// \brief A socket collar as shares of its pod's radius: its outer radius and its depth.
constexpr double k_socket_radius_share = 1.25;
constexpr double k_socket_depth_share = 1.0;
/// \brief How far (shares of the pod's radius) a socket's rim sits along the pod's idle axis from
///   the pod's centre: a main's at its equator ("sunken in deeper"), every other pod's half a
///   radius back.
constexpr double k_main_socket_rim_share = 0.0;
constexpr double k_pod_socket_rim_share = -0.5;

namespace {

/// \brief The bell of `buildThrusterPod(radius)`.
NozzleShape podBell(float radius) {
    double const r = radius;
    return NozzleShape{.center = {0.0f, 0.0f, static_cast<float>(r * k_pod_bell_center_share)},
                       .axis = {0.0f, 0.0f, 1.0f},
                       .radius = static_cast<float>(r * k_pod_bell_radius_share),
                       .depth = static_cast<float>(r * k_pod_bell_depth_share),
                       .segments = k_pod_segments,
                       .ring_tone = MeshTone::k_primary,
                       .floor_tone = MeshTone::k_secondary};
}

}  // namespace

EntityMeshData buildThrusterPod(float radius) {
    if (!(radius > 0.0f)) return {};
    double const r = radius;
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> rings{};
    for (int i = 0; i < k_loft_rings; ++i) {
        double const theta = std::numbers::pi * (i + 1) / static_cast<double>(k_loft_rings + 1);
        double const ring_radius = r * std::sin(theta);
        rings[static_cast<std::size_t>(i)] =
            makeRing(P3{0.0, 0.0, r * std::cos(theta)}, P3{ring_radius, 0.0, 0.0},
                     P3{0.0, ring_radius, 0.0});
    }
    EntityMeshData mesh = buildFacetedLoft(rings, k_pod_segments, MeshTone::k_primary);
    appendMesh(mesh, buildNozzle(podBell(radius)));
    return mesh;
}

NozzleOutlet thrusterPodOutlet(float radius) { return nozzleOutlet(podBell(radius)); }

EntityMeshData buildThrusterSockets(suit::SuitType suit, Bone bone) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(bone)];
    EntityMeshData mesh;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != bone) continue;
        unbound::Vec3<double> const idle = thrusterIdleAxis(pod.role, pod.side);
        P3 const axis{idle.x, idle.z, idle.y};
        double const radius = static_cast<double>(pod.radius.numerical_value_in(mm));
        double const rim_share =
            pod.role == ThrusterRole::k_main ? k_main_socket_rim_share : k_pod_socket_rim_share;
        appendMesh(
            mesh,
            buildNozzle(NozzleShape{
                .center = toFloat3(localPoint(pod.center, joint) + (axis * (rim_share * radius))),
                .axis = toFloat3(axis),
                .radius = static_cast<float>(radius * k_socket_radius_share),
                .depth = static_cast<float>(radius * k_socket_depth_share),
                .segments = k_pod_segments,
                .ring_tone = MeshTone::k_primary,
                .floor_tone = MeshTone::k_primary}));
    }
    return mesh;
}

void appendMesh(EntityMeshData& into, EntityMeshData const& mesh) {
    auto const offset = static_cast<std::uint32_t>(into.vertices.size());
    into.vertices.insert(into.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
    into.indices.reserve(into.indices.size() + mesh.indices.size());
    for (std::uint32_t const index : mesh.indices) into.indices.push_back(index + offset);
}

std::array<EntityMeshData, k_body_part_max> buildSuitMeshes(suit::SuitType suit) {
    std::span<BodyPart const> const body = suitBody(suit);
    Skeleton const& skeleton = suitSkeleton(suit);
    P3 abdomen_half{};
    for (BodyPart const& part : body) {
        if (part.kind == BodyPartKind::k_abdomen) abdomen_half = halfSizes(part.half_extents);
    }
    PartContext const context{
        .suit = suit, .abdomen_half = abdomen_half, .layout = armorLayout(suit)};
    std::array<EntityMeshData, k_body_part_max> meshes{};
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        BodyPart const& part = body[i];
        if (part.side == BodySide::k_left) continue;
        Bone const bone = bodyPartBones(part.kind, part.side).bone;
        meshes[i] = partMesh(part, skeleton.joint[toUnderlying(bone)], context);
    }
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        BodyPart const& part = body[i];
        if (part.side != BodySide::k_left) continue;
        for (std::size_t twin = 0; twin < body.size(); ++twin) {
            if (body[twin].kind == part.kind && body[twin].side == BodySide::k_right) {
                meshes[i] = mirroredInX(meshes[twin]);
                break;
            }
        }
    }
    return meshes;
}

}  // namespace unbound::render3d
