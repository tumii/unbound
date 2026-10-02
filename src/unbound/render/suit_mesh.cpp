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

/// \brief The `count` rings of the head ovoid inside the head sphere (centre `center`, `radius`),
///   from the chin up: ring `i` at the polar angle `k_pole_angle_rad + (pi - 2 k_pole_angle_rad) i
///   / (count - 1)` from the lower pole.
std::vector<LoftRing> headRings(P3 const& center, double radius, int count) {
    std::vector<LoftRing> rings;
    for (int i = 0; i < count; ++i) {
        double const polar = k_pole_angle_rad + ((std::numbers::pi - 2.0 * k_pole_angle_rad) * i /
                                                 static_cast<double>(count - 1));
        double const chin = 1.0 - k_head_chin_narrowing * std::max(0.0, std::cos(polar));
        double const ring_radius = radius * std::sin(polar) * chin;
        rings.push_back(makeRing(center + P3{0.0, -radius * std::cos(polar), 0.0},
                                 P3{ring_radius * k_head_width_share, 0.0, 0.0},
                                 P3{0.0, 0.0, ring_radius * k_head_depth_share}));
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

/// \brief The torso's shared ring: centred on the mirror plane at height `y`, its half axes
///   `k_waist_top_share` of the abdomen box's half width and half depth.
LoftRing sharedTorsoRing(double y, P3 const& abdomen_half) {
    return makeRing(P3{0.0, y, 0.0}, P3{abdomen_half.x * k_waist_top_share, 0.0, 0.0},
                    P3{0.0, 0.0, abdomen_half.z * k_waist_top_share});
}

/// \brief The default chevron's end as a share of the box's half width, and the inscribed
///   ellipse's depth there as a share of the half depth (`sqrt(1 - (4/5)^2) = 3/5`).
constexpr double k_chevron_end_share = 4.0 / 5.0;
constexpr double k_chevron_end_depth_share = 3.0 / 5.0;
/// \brief How far a lapped piece's upper (trailing) edge stands out past its lower (leading)
///   edge, in layer thicknesses: the lower piece's inner face then clears the upper piece's outer
///   face wherever they lap by at most half a piece (`armorReach`).
constexpr double k_lap_lift_share = 2.0;
/// \brief Samples across a chevron wing when the undersuit is fitted under it.
constexpr int k_chevron_fit_samples = 32;

/// \brief How far a torso ring of half width `width` and half depth `depth` (centred in the box
///   of half sizes `half`) has its front pulled back (its centre moved back by half of it, its
///   forward half axis shortened by half of it) so that, at every `x` the chevron wings of span
///   `span` cover (`|x| <= span * half.x`), its front lies at least `2 * thickness` behind the
///   wings' outer chord (`half.z` on the centre line to `half.z * sqrt(1 - span^2)` at the wing's
///   end): the smallest such amount, at least `2 * thickness`, at most `1.5 * depth`.
double chevronClearInset(double width, double depth, P3 const& half, double thickness,
                         double span) {
    double inset = 2.0 * thickness;
    double const end_x = half.x * span;
    double const end_depth_share = std::sqrt(1.0 - (span * span));
    double const reach = std::min(width, end_x);
    for (int i = 0; i <= k_chevron_fit_samples; ++i) {
        double const x = reach * i / k_chevron_fit_samples;
        double const share = width > 0.0 ? x / width : 1.0;
        double const s = std::sqrt(std::max(0.0, 1.0 - (share * share)));
        double const chord = half.z * (1.0 - ((1.0 - end_depth_share) * x / end_x));
        inset = std::max(inset, 2.0 * ((depth * s) - chord + (2.0 * thickness)) / (1.0 + s));
    }
    return std::min(inset, 1.5 * depth);
}

/// \brief Samples around a torso ring when its front is fitted inside an ellipse, and bisection
///   steps for the amount; the samples include the loft's own `k_loft_segments` points.
constexpr int k_ring_fit_samples = 4 * k_loft_segments;
constexpr int k_inset_search_steps = 40;

/// \brief How far a torso ring of half width `width` and half depth `depth` (centred in the box
///   of half sizes `half`) has its front pulled back (as `chevronClearInset`) so that every point
///   of it with `z > 0` lies within the ellipse of half axes `factor * half.x` and `factor *
///   half.z`: the least such amount found by bisection (sampled), 0 when none is needed, at most
///   `1.5 * depth`.
double ellipseClearInset(double width, double depth, P3 const& half, double factor) {
    auto const fits = [&](double inset) {
        double const center_z = -inset / 2.0;
        double const forward = depth - (inset / 2.0);
        for (int i = 0; i < k_ring_fit_samples; ++i) {
            double const t = 2.0 * std::numbers::pi * i / k_ring_fit_samples;
            double const x = width * std::cos(t);
            double const z = center_z + (forward * std::sin(t));
            if (z <= 0.0) continue;
            double const ex = x / (factor * half.x);
            double const ez = z / (factor * half.z);
            if ((ex * ex) + (ez * ez) > 1.0) return false;
        }
        return true;
    };
    double high = 1.5 * depth;
    if (fits(0.0)) return 0.0;
    if (!fits(high)) return high;
    double low = 0.0;
    for (int i = 0; i < k_inset_search_steps; ++i) {
        double const middle = (low + high) / 2.0;
        (fits(middle) ? high : low) = middle;
    }
    return high;
}

/// \brief A vertical loft through a box (centre `center`, half sizes `half`) along `profile`,
///   with ring `shared_index` replaced by `shared`; every other ring's front pulled back by
///   `front_inset(width, depth)` of its half width and half depth (its back stays).
template <typename FrontInset>
EntityMeshData torsoMesh(P3 const& center, P3 const& half, Profile const& profile,
                         std::size_t shared_index, LoftRing const& shared, FrontInset front_inset) {
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> rings{};
    double const bottom = center.y - half.y;
    for (std::size_t i = 0; i < rings.size(); ++i) {
        ProfileRing const& ring = profile[i];
        double const inset = front_inset(half.x * ring.width, half.z * ring.depth);
        rings[i] = makeRing(
            P3{center.x, bottom + 2.0 * half.y * ring.along, center.z - (inset / 2.0)},
            P3{half.x * ring.width, 0.0, 0.0}, P3{0.0, 0.0, (half.z * ring.depth) - (inset / 2.0)});
    }
    rings[shared_index] = shared;
    return buildLoft(rings, k_loft_segments, MeshTone::k_undersuit);
}

/// \brief Points per ring of the faceted boot shell (a multiple of 4: one point on the sole).
constexpr int k_boot_segments = 8;

/// \brief The foot in its box (centre `center`, half sizes `half`): a faceted `k_primary` boot
///   shell of `k_boot_segments` points per ring through the foot profile's rings.
EntityMeshData footMesh(P3 const& center, P3 const& half) {
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> rings{};
    double const sole = center.y - half.y;
    double const rear = center.z - half.z;
    for (std::size_t i = 0; i < rings.size(); ++i) {
        ProfileRing const& ring = k_foot_profile[i];
        double const half_height = half.y * ring.depth;
        rings[i] = makeRing(P3{center.x, sole + half_height, rear + 2.0 * half.z * ring.along},
                            P3{half.x * ring.width, 0.0, 0.0}, P3{0.0, half_height, 0.0});
    }
    return buildFacetedLoft(rings, k_boot_segments, MeshTone::k_primary);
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

/// \brief The top (`+y`) quad of `hexahedronTriangleMesh`: its two triangles' six vertices,
///   the fourth quad of `k_hexahedron_faces`.
constexpr std::size_t k_hexahedron_top_first_vertex = 18;
constexpr std::size_t k_hexahedron_top_vertices = 6;

/// \brief The bottom (`-y`) quad's index in `k_hexahedron_faces`.
constexpr std::size_t k_hexahedron_bottom_face = 2;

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

/// \brief Where the abdomen's chevrons start, as a share of its half height above its centre:
///   below the abdomen loft's ring next to the shared waist ring (at 7/10 of the half height),
///   whose front is pulled back; the shared ring's is not.
constexpr double k_abdomen_chevron_top_share = 0.65;
/// \brief A torso chevron's point drops below its ends by this share of the ends' distance from
///   the centre line.
constexpr double k_chevron_drop_slope = 0.35;
/// \brief A pauldron chevron's point drops below its ends by this share of its height.
constexpr double k_pauldron_drop_height_share = 0.5;
/// \brief The pauldron's virtual box as shares of the shoulder joint's radius.
constexpr double k_pauldron_half_x_share = 3.0 / 4.0;
constexpr double k_pauldron_half_y_share = 3.0 / 5.0;
constexpr double k_pauldron_half_z_share = 4.0 / 5.0;
/// \brief How far below the pauldron box's top face its cascade starts, in plate thicknesses: so
///   the top chevron's ends stay above the shoulder rather than reaching in toward the neck.
constexpr double k_pauldron_top_inset_share = 2.0;
/// \brief The span every pauldron chevron takes.
constexpr double k_pauldron_span = 0.8;

/// \brief A cascade of chevrons down the front of a box: `count` chevrons, the first one's ends
///   at `top` and the last one's lower edge at its point at `bottom` (heights relative to the
///   box's centre), each lapping the next by `overlap` of its pitch, each with a lift of
///   `k_lap_lift_share` thicknesses so the lower one lies outside. Chevron `k`'s point drops
///   `half.x * span_k * drop_slope + height * drop_height_share` below its ends; every lip but the
///   first chevron's is `k_emissive`.
struct CascadeShape {
    P3 half;
    double top = 0.0;
    double bottom = 0.0;
    int count = 0;
    double overlap = 0.0;
    double thickness = 0.0;
    double drop_slope = 0.0;
    double drop_height_share = 0.0;
};

/// \brief The chevrons of `cascade` (box centred on the origin), chevron `k` of span
///   `span_of(k)`.
template <typename SpanOf>
EntityMeshData chevronCascade(CascadeShape const& cascade, SpanOf span_of) {
    EntityMeshData mesh;
    int const count = cascade.count;
    if (count <= 0) return mesh;
    double const overlap = cascade.overlap;
    double const last_fixed_drop = cascade.half.x * span_of(count - 1) * cascade.drop_slope;
    double const pitch = (cascade.top - cascade.bottom - last_fixed_drop) /
                         (count + overlap + (cascade.drop_height_share * (1.0 + overlap)));
    double const height = pitch * (1.0 + overlap);
    for (int k = 0; k < count; ++k) {
        double const span = span_of(k);
        ChevronShape const shape{
            .half = toFloat3(cascade.half),
            .top_y = static_cast<float>(cascade.top - (k * pitch)),
            .drop = static_cast<float>((cascade.half.x * span * cascade.drop_slope) +
                                       (height * cascade.drop_height_share)),
            .height = static_cast<float>(height),
            .thickness = static_cast<float>(cascade.thickness),
            .lift = static_cast<float>(k_lap_lift_share * cascade.thickness),
            .span = static_cast<float>(span),
            .tone = MeshTone::k_primary,
            .lip_tone = k > 0 ? MeshTone::k_emissive : MeshTone::k_primary,
        };
        appendMesh(mesh, buildChevron(shape));
    }
    return mesh;
}

/// \brief The plate thickness of `layout` in mm.
double thicknessMm(ArmorLayout const& layout) {
    return static_cast<double>(layout.plate_thickness.numerical_value_in(mm));
}

/// \brief `mesh` with every position's and normal's `z` scaled by `factor > 0` (normals by its
///   inverse, renormalised); the winding is kept.
EntityMeshData scaledInZ(EntityMeshData mesh, double factor) {
    for (EntityVertex& vertex : mesh.vertices) {
        vertex.position[2] = static_cast<float>(vertex.position[2] * factor);
        P3 const normal = toP3(vertex.normal);
        vertex.normal = toFloat3(unitOrZero(P3{normal.x, normal.y, normal.z / factor}));
    }
    return mesh;
}

/// \brief `mesh` turned into the frame of the orthonormal right-handed basis `(x_axis, y_axis,
///   z_axis)` (a mesh point `p` goes to `x_axis p.x + y_axis p.y + z_axis p.z`, normals alike) and
///   moved by `origin`; the winding is kept.
EntityMeshData intoFrame(EntityMeshData mesh, P3 const& origin, P3 const& x_axis, P3 const& y_axis,
                         P3 const& z_axis) {
    for (EntityVertex& vertex : mesh.vertices) {
        P3 const p = toP3(vertex.position);
        P3 const n = toP3(vertex.normal);
        vertex.position = toFloat3(origin + (x_axis * p.x) + (y_axis * p.y) + (z_axis * p.z));
        vertex.normal = toFloat3((x_axis * n.x) + (y_axis * n.y) + (z_axis * n.z));
    }
    return mesh;
}

/// \brief The light's breast scale mail on the chest box (centre `center`, half sizes `half`):
///   `buildPlateBand` on the vertical segment through the centre from `thickness` below the top
///   face to `3 * thickness` above the bottom face, `radius = half.x`, `side = +z`, `arc = 1/2`,
///   then scaled in `z` by `half.z / half.x` (onto the chest's inscribed ellipse).
PlateBandShape chestScaleShape(P3 const& half, ArmorLayout const& layout) {
    double const thickness = thicknessMm(layout);
    double const top = half.y - thickness;
    double const bottom = -half.y + (3.0 * thickness);
    double const overlap = layout.scale_overlap_percent / 100.0;
    double const arc = 0.5;
    double const radius = half.x;
    double const width = static_cast<double>(layout.scale_width.numerical_value_in(mm));
    double const length = static_cast<double>(layout.scale_length.numerical_value_in(mm));
    int const plates =
        std::max(3, static_cast<int>(std::lround(2.0 * std::numbers::pi * radius * arc / width)));
    int const rows =
        std::max(1, static_cast<int>(std::lround((top - bottom) * (1.0 + overlap) / length)));
    return PlateBandShape{.start = {0.0f, static_cast<float>(top), 0.0f},
                          .end = {0.0f, static_cast<float>(bottom), 0.0f},
                          .side = {0.0f, 0.0f, 1.0f},
                          .radius = static_cast<float>(radius),
                          .rows = rows,
                          .plates = plates,
                          .arc = static_cast<float>(arc),
                          .overlap = static_cast<float>(overlap),
                          .thickness = static_cast<float>(thickness),
                          .tone = MeshTone::k_primary};
}

/// \brief The span of torso chevron `k` of `count` on the chest (`chest`) or the abdomen.
double torsoChevronSpan(ArmorLayout const& layout, bool chest, int k, int count) {
    if (chest) {
        return (k == 0 ? layout.neck_chevron_span_percent : layout.chest_chevron_span_percent) /
               100.0;
    }
    double const top = layout.abdomen_top_span_percent / 100.0;
    double const bottom = layout.abdomen_bottom_span_percent / 100.0;
    return count > 1 ? top + ((bottom - top) * k / (count - 1)) : top;
}

/// \brief The radius share of each gluteal sphere: half the abdomen box's least half size.
constexpr double k_glute_radius_share = 0.5;

/// \brief The chest or abdomen (`part.kind`) of a suit wearing `layout`: its undersuit loft (the
///   front pulled back under its armour) and its armour (the light's breast scale mail, or the
///   chevron cascade); the abdomen also its two gluteal spheres.
EntityMeshData torsoArmourMesh(BodyPart const& part, P3 const& center, P3 const& half,
                               P3 const& abdomen_half, ArmorLayout const& layout) {
    bool const chest = part.kind == BodyPartKind::k_chest;
    int const count = chest ? layout.chest_chevrons : layout.abdomen_chevrons;
    double const thickness = thicknessMm(layout);
    LoftRing const shared =
        sharedTorsoRing(chest ? center.y - half.y : center.y + half.y, abdomen_half);
    Profile const& profile = chest ? k_chest_profile : k_abdomen_profile;
    std::size_t const shared_index = chest ? 0 : k_abdomen_profile.size() - 1;
    auto const span_of = [&](int k) { return torsoChevronSpan(layout, chest, k, count); };
    if (chest && layout.chest_scales) {
        PlateBandShape const band = chestScaleShape(half, layout);
        double const step = std::numbers::pi * static_cast<double>(band.arc) * 2.0 / band.plates;
        double const factor = std::cos(step / 2.0) - (3.0 * thickness / half.x);
        EntityMeshData mesh =
            torsoMesh(center, half, profile, shared_index, shared,
                      [&](double w, double d) { return ellipseClearInset(w, d, half, factor); });
        appendMesh(mesh, translated(scaledInZ(buildPlateBand(band), half.z / half.x), center));
        return mesh;
    }
    EntityMeshData mesh =
        torsoMesh(center, half, profile, shared_index, shared, [&](double w, double d) {
            double inset = 0.0;
            for (int k = 0; k < count; ++k) {
                inset = std::max(inset, chevronClearInset(w, d, half, thickness, span_of(k)));
            }
            return inset;
        });
    if (!chest) {
        double const glute = std::min({half.x, half.y, half.z}) * k_glute_radius_share;
        for (double const side : {1.0, -1.0}) {
            appendMesh(
                mesh, sphereMesh(center + P3{side * half.x / 2.0, -half.y + glute, -half.z + glute},
                                 glute));
        }
    }
    CascadeShape const cascade{
        .half = half,
        .top = chest ? half.y - thickness : half.y * k_abdomen_chevron_top_share,
        .bottom = chest ? -half.y + (3.0 * thickness) : -half.y + thickness,
        .count = count,
        .overlap = layout.chevron_overlap_percent / 100.0,
        .thickness = thickness,
        .drop_slope = k_chevron_drop_slope,
        .drop_height_share = 0.0,
    };
    appendMesh(mesh, translated(chevronCascade(cascade, span_of), center));
    return mesh;
}

/// \brief The shoulder joint (centre `center`, radius `radius`): an undersuit sphere of
///   `k_joint_draw_share * radius`, then with `layout.shoulder_chevrons > 0` the pauldron, a
///   cascade of that many chevrons in a virtual box of half extents `(3/4, 3/5, 4/5) * radius`
///   centred on the joint, from `k_pauldron_top_inset_share` plate thicknesses below its top face
///   to its bottom face, turned so that the box's `+z` is `unit(+x + y)` (outward and up), its `+y`
///   `unit(y - x)` and its `+x` backward (`-z`; the chevron is symmetric in its `x`).
EntityMeshData shoulderMesh(P3 const& center, double radius, ArmorLayout const& layout) {
    EntityMeshData mesh = sphereMesh(center, radius * k_joint_draw_share);
    if (layout.shoulder_chevrons == 0) return mesh;
    double const thickness = thicknessMm(layout);
    P3 const box{radius * k_pauldron_half_x_share, radius * k_pauldron_half_y_share,
                 radius * k_pauldron_half_z_share};
    CascadeShape const cascade{
        .half = box,
        .top = box.y - (k_pauldron_top_inset_share * thickness),
        .bottom = -box.y,
        .count = layout.shoulder_chevrons,
        .overlap = layout.chevron_overlap_percent / 100.0,
        .thickness = thickness,
        .drop_slope = 0.0,
        .drop_height_share = k_pauldron_drop_height_share,
    };
    EntityMeshData const pauldron = chevronCascade(cascade, [](int) { return k_pauldron_span; });
    double const diagonal = std::numbers::sqrt2 / 2.0;
    appendMesh(mesh, intoFrame(pauldron, center, P3{0.0, 0.0, -1.0}, P3{-diagonal, diagonal, 0.0},
                               P3{diagonal, diagonal, 0.0}));
    return mesh;
}

/// \brief The neck `a`-`b` of `radius`: a straight circular undersuit loft.
EntityMeshData neckMesh(P3 const& a, P3 const& b, double radius) {
    return segmentMesh(a, b, [radius](double) { return radius; });
}

/// \brief The optic line's ends as shares of the visor's half width, and an optic's circumradius
///   as a share of the spacing between neighbouring optics' centres.
constexpr double k_optic_inner_share = 1.0 / 5.0;
constexpr double k_optic_outer_share = 4.0 / 5.0;
constexpr double k_optic_radius_share = 2.0 / 5.0;

/// \brief The brow chevron's virtual box (half width and half depth as shares of the head
///   radius; its half height is the head radius), its span, its point's drop below its ends and
///   its height (shares of the head radius), and the gap (share of the head radius) between the
///   visor box's top and the point's lower edge.
constexpr double k_brow_half_x_share = 0.8;
constexpr double k_brow_half_z_share = 0.85;
constexpr double k_brow_span = 0.8;
constexpr double k_brow_drop_share = 0.15;
constexpr double k_brow_height_share = 0.12;
constexpr double k_brow_gap_share = 0.02;
/// \brief A cheek plate's outline as `(x, y)` shares of the head radius from the head's centre:
///   its top on the centre line just under the visor (the visor's bottom less the gap), its outer
///   top on the side below the optic line's outer end, its jaw corner and its chin point. The
///   plates' centre-line corners stay `k_cheek_centre_gap_mm` from the mirror plane.
constexpr double k_cheek_top_gap_share = 0.05;
constexpr std::array<double, 2> k_cheek_outer_top{0.66, -0.02};
constexpr std::array<double, 2> k_cheek_jaw{0.55, -0.45};
constexpr double k_cheek_chin_y_share = -0.78;
constexpr double k_cheek_centre_gap_mm = 1.0;
/// \brief The crest plates' run over the crown, as angles from straight up (positive toward the
///   front), their width as a share of the head radius, and how far (in plate thicknesses) a
///   plate's front end sits under its back end.
constexpr double k_crest_front_angle_rad = 0.7;
constexpr double k_crest_back_angle_rad = -1.2;
constexpr double k_crest_width_share = 0.24;

/// \brief The point at distance `distance` from the head centre in the direction of `(x, y)`
///   (shares of the head radius) on the front of the head (`z >= 0`).
P3 headFrontPoint(P3 const& center, double radius, std::array<double, 2> share, double distance) {
    double const x = share[0];
    double const y = share[1];
    P3 const direction = unitOrZero(P3{x, y, std::sqrt(std::max(0.0, 1.0 - (x * x) - (y * y)))});
    return center + (direction * distance);
}

/// \brief One cheek plate (right, `x >= 0`) of a head of `radius` about `center` whose visor box
///   bottom is `visor_bottom` (relative height): a hexahedron of hard-edged triangles from the
///   centre line under the visor out to below the optic line's outer end, down to the jaw corner
///   and in to the chin point, its outer face `thickness / 2` inside the head sphere, its inner
///   face `thickness` further in.
EntityMeshData cheekPlate(P3 const& center, double radius, double visor_bottom, double thickness) {
    double const gap = k_cheek_centre_gap_mm / radius;
    std::array<std::array<double, 2>, 4> const outline{{
        {gap, k_cheek_chin_y_share},
        k_cheek_jaw,
        {gap, (visor_bottom / radius) - k_cheek_top_gap_share},
        k_cheek_outer_top,
    }};
    double const outer = radius - (thickness / 2.0);
    std::array<P3, 8> corner{};
    for (std::size_t bits = 0; bits < corner.size(); ++bits) {
        std::array<double, 2> const& share = outline[bits & 3U];
        double const distance = ((bits & 4U) != 0U) ? outer : outer - thickness;
        corner[bits] = headFrontPoint(center, radius, share, distance);
    }
    return hexahedronTriangleMesh(corner, MeshTone::k_primary);
}

/// \brief `count` crest plates along the sagittal centre line of a head of `radius` about
///   `center`, from `k_crest_front_angle_rad` over the crown to `k_crest_back_angle_rad`: each an
///   elongated planar hexagon (points at its two ends, shoulders a quarter in) of width
///   `k_crest_width_share * radius`, its front end `2 thickness` and its back end `thickness`
///   inside the head sphere, extruded `thickness` inward, each lapping over the next toward the
///   back by `overlap` of its pitch.
EntityMeshData crestPlates(P3 const& center, double radius, int count, double overlap,
                           double thickness) {
    EntityMeshData mesh;
    if (count <= 0) return mesh;
    double const pitch = (k_crest_front_angle_rad - k_crest_back_angle_rad) / (count + overlap);
    double const half_width = radius * k_crest_width_share / 2.0;
    auto const on_meridian = [&](double angle, double distance) {
        return center + (P3{0.0, std::cos(angle), std::sin(angle)} * distance);
    };
    for (int k = 0; k < count; ++k) {
        double const front_angle = k_crest_front_angle_rad - (k * pitch);
        double const back_angle = front_angle - (pitch * (1.0 + overlap));
        P3 const front = on_meridian(front_angle, radius - (2.0 * thickness));
        P3 const back = on_meridian(back_angle, radius - thickness);
        P3 const along = back - front;
        P3 const lateral{half_width, 0.0, 0.0};
        std::array<P3, 6> const outline{
            front, front + (along * 0.25) + lateral, front + (along * 0.75) + lateral,
            back,  front + (along * 0.75) - lateral, front + (along * 0.25) - lateral,
        };
        P3 const middle = front + (along * 0.5);
        P3 const outward = unitOrZero(crossP(along, lateral));
        P3 const facing = dotP(outward, middle - center) >= 0.0 ? outward : outward * -1.0;
        appendMesh(mesh, prismMesh(outline, facing * -thickness, facing, MeshTone::k_primary));
    }
    return mesh;
}

/// \brief The helmet in the head sphere (centre `center`, `radius`; the visor box's top and bottom
///   at `visor_top` and `visor_bottom` relative to the centre): the dome (a `buildFacetedLoft` of
///   `layout.helmet_facets` sides through `k_helmet_rings` rings of the head ovoid, scaled about
///   the centre by `(radius - 2 t) / radius`), the brow chevron, the two cheek plates and the
///   crest plates.
EntityMeshData helmetMesh(P3 const& center, double radius, double visor_top, double visor_bottom,
                          ArmorLayout const& layout) {
    double const thickness = thicknessMm(layout);
    double const dome_scale = (radius - (2.0 * thickness)) / radius;
    std::vector<LoftRing> rings = headRings(P3{}, radius, k_helmet_rings);
    for (LoftRing& ring : rings) {
        ring = makeRing(center + (toP3(ring.center) * dome_scale), toP3(ring.axis_a) * dome_scale,
                        toP3(ring.axis_b) * dome_scale);
    }
    EntityMeshData mesh = buildFacetedLoft(rings, layout.helmet_facets, MeshTone::k_primary);
    double const drop = radius * k_brow_drop_share;
    double const height = radius * k_brow_height_share;
    ChevronShape const brow{
        .half = toFloat3(
            P3{radius * k_brow_half_x_share, radius, (radius * k_brow_half_z_share) - thickness}),
        .top_y = static_cast<float>(visor_top + (radius * k_brow_gap_share) + drop + height),
        .drop = static_cast<float>(drop),
        .height = static_cast<float>(height),
        .thickness = static_cast<float>(thickness),
        .lift = 0.0f,
        .span = static_cast<float>(k_brow_span),
        .tone = MeshTone::k_primary,
        .lip_tone = MeshTone::k_primary,
    };
    appendMesh(mesh, translated(buildChevron(brow), center));
    EntityMeshData const cheek = cheekPlate(center, radius, visor_bottom, thickness);
    appendMesh(mesh, cheek);
    appendMesh(mesh, mirroredInX(cheek));
    appendMesh(mesh, crestPlates(center, radius, layout.helmet_crest_plates,
                                 layout.chevron_overlap_percent / 100.0, thickness));
    return mesh;
}

/// \brief The optics in the visor box (centre `center`, half sizes `half`): per side
///   `layout.helmet_optics / 2` hexagonal prisms of `k_emissive` through the box's full depth,
///   their centres evenly spaced on the straight line from `(+-half.x / 5, -half.y / 2)` to
///   `(+-half.x * 4 / 5, +half.y / 2)` of the box (inner low, outer high), circumradius
///   `min(2/5 * spacing, half.y / 2)`; the right side first; each prism separate from the others.
EntityMeshData opticsMesh(P3 const& center, P3 const& half, ArmorLayout const& layout) {
    int const per_side = layout.helmet_optics / 2;
    P3 const inner{half.x * k_optic_inner_share, -half.y / 2.0, 0.0};
    P3 const outer{half.x * k_optic_outer_share, half.y / 2.0, 0.0};
    double const spacing = per_side > 1 ? lengthP(outer - inner) / (per_side - 1) : half.y;
    double const radius = std::min(spacing * k_optic_radius_share, half.y / 2.0);
    EntityMeshData right;
    for (int k = 0; k < per_side; ++k) {
        double const share = per_side > 1 ? static_cast<double>(k) / (per_side - 1) : 0.0;
        P3 const middle = inner + ((outer - inner) * share);
        std::array<P3, 6> hexagon{};
        for (std::size_t c = 0; c < hexagon.size(); ++c) {
            double const angle = std::numbers::pi / 3.0 * static_cast<double>(c);
            hexagon[c] = center + P3{middle.x + (radius * std::cos(angle)),
                                     middle.y + (radius * std::sin(angle)), half.z};
        }
        appendMesh(right, prismMesh(hexagon, P3{0.0, 0.0, -2.0 * half.z}, P3{0.0, 0.0, 1.0},
                                    MeshTone::k_emissive));
    }
    EntityMeshData mesh = right;
    appendMesh(mesh, mirroredInX(right));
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

/// \brief How far a limb's scale mail, band or hull stops short of a joint, as a share of the
///   segment's radius (at most a third of the segment): the undersuit and the joint show there.
constexpr double k_band_end_inset_share = 0.5;
/// \brief The forearm hull: its share of the circumference and its facets.
constexpr double k_hull_arc = 0.5;
constexpr int k_hull_facets = 6;
/// \brief The rear shin tube: its share of the circumference and its facets.
constexpr double k_tube_arc = 0.75;
constexpr int k_tube_facets = 8;
/// \brief The shin chevrons' span, and the share of a chevron's length its successor starts
///   below it (overlap one third).
constexpr double k_shin_chevron_span = 0.8;
constexpr double k_shin_chevron_pitch_share = 2.0 / 3.0;
/// \brief A shin chevron's full extent along the shin in chevron lengths: `l` tall, its ends
///   `l / 2` below its point.
constexpr double k_shin_chevron_extent_share = 3.0 / 2.0;
/// \brief The margin (mm) the shin guard's inner clearance keeps, and the one a shin loft ring
///   keeps from a pod keep-out sphere.
constexpr double k_guard_clearance_margin_mm = 1.0;
constexpr double k_keep_out_margin_mm = 1.0;
/// \brief The thinnest a limb loft ring is drawn (mm).
constexpr double k_min_ring_radius_mm = 1.0;

/// \brief What every part's mesh reads beyond the part itself.
struct PartContext {
    P3 abdomen_half;
    ArmorLayout layout;
    double elbow_radius;
    double shin_radius;
    double shin_overshoot;
    std::vector<KeepOutSphere> shin_keep_out;
    double visor_top;
    double visor_bottom;
};

/// \brief The shin guard's inner clearance `g = 2 R / sqrt(5) - 2 t - 1 mm` for a shin of radius
///   `shin_radius`: the wing's outer chord passes `2 R / sqrt(5)` from the axis, less the wing and
///   its tuck.
double guardClearance(double shin_radius, ArmorLayout const& layout) {
    return (2.0 * shin_radius / std::sqrt(5.0)) - (2.0 * thicknessMm(layout)) -
           k_guard_clearance_margin_mm;
}

/// \brief The undersuit radius under a shell of `radius` with angular step `step`: `radius
///   cos(step / 2) - 2 * thickness`.
double underShellRadius(double radius, double step, double thickness) {
    return (radius * std::cos(step / 2.0)) - (2.0 * thickness);
}

/// \brief The limb taper: `radius` at `a` (`along` 0) to `k_limb_taper` of it at `b` (`along`
///   1), fuller near `a`.
double taperedRadius(double radius, double along) {
    return radius * (1.0 - (1.0 - k_limb_taper) * along * along);
}

/// \brief `raw` made orthogonal to the unit `axis` and unit.
P3 orthogonalUnit(P3 const& raw, P3 const& axis) {
    return unitOrZero(raw - (axis * dotP(raw, axis)));
}

/// \brief The scale mail of a limb segment `a`-`b` of `radius`: `buildPlateBand` from `inset`
///   past `a` to as far before `b` (`inset = min(k_band_end_inset_share * radius, L / 3)`), around
///   `side` all the way, `plates = max(3, round(2 pi radius / scale_width))`, `rows = max(1,
///   round(B (1 + overlap) / scale_length))` with `B` the band's length.
PlateBandShape scaleMailShape(P3 const& a, P3 const& b, double radius, P3 const& side,
                              ArmorLayout const& layout) {
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    double const inset = std::min(radius * k_band_end_inset_share, length / 3.0);
    double const band_length = length - (2.0 * inset);
    double const overlap = layout.scale_overlap_percent / 100.0;
    double const width = static_cast<double>(layout.scale_width.numerical_value_in(mm));
    double const scale_length = static_cast<double>(layout.scale_length.numerical_value_in(mm));
    int const plates =
        std::max(3, static_cast<int>(std::lround(2.0 * std::numbers::pi * radius / width)));
    int const rows =
        std::max(1, static_cast<int>(std::lround(band_length * (1.0 + overlap) / scale_length)));
    return PlateBandShape{.start = toFloat3(a + (axis * inset)),
                          .end = toFloat3(b - (axis * inset)),
                          .side = toFloat3(orthogonalUnit(side, axis)),
                          .radius = static_cast<float>(radius),
                          .rows = rows,
                          .plates = plates,
                          .arc = 1.0f,
                          .overlap = static_cast<float>(overlap),
                          .thickness = static_cast<float>(thicknessMm(layout)),
                          .tone = MeshTone::k_primary};
}

/// \brief The undersuit radius under `shape`: `radius cos(D / 2) - 2 * thickness`, `D = 2 pi arc
///   / plates`.
double underBandRadius(PlateBandShape const& shape) {
    double const step = 2.0 * std::numbers::pi * static_cast<double>(shape.arc) / shape.plates;
    return underShellRadius(shape.radius, step, shape.thickness);
}

/// \brief The upper arm `a`-`b` of `radius`: the limb loft held under its scale mail, then the
///   scale mail on its outer side (`+x`).
EntityMeshData upperArmMesh(P3 const& a, P3 const& b, double radius, ArmorLayout const& layout) {
    PlateBandShape const shape = scaleMailShape(a, b, radius, P3{1.0, 0.0, 0.0}, layout);
    double const under = underBandRadius(shape);
    EntityMeshData mesh = segmentMesh(a, b, [radius, under](double along) {
        return std::min(under, taperedRadius(radius, along));
    });
    appendMesh(mesh, buildPlateBand(shape));
    return mesh;
}

/// \brief The forearm `a`-`b` of `radius`: the limb loft held under its hull, then the hull
///   (`buildTubeShell`) from `a` to `min(k_band_end_inset_share * radius, L / 3)` before `b`, on
///   the side between outward and the elbow's point (`unit(+x - y)` made orthogonal to the
///   segment), its start a tip reaching `elbow_radius` past `a`.
EntityMeshData forearmMesh(P3 const& a, P3 const& b, double radius, double elbow_radius,
                           ArmorLayout const& layout) {
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    double const inset = std::min(radius * k_band_end_inset_share, length / 3.0);
    double const thickness = thicknessMm(layout);
    TubeShellShape const hull{
        .start = toFloat3(a),
        .end = toFloat3(b - (axis * inset)),
        .side = toFloat3(orthogonalUnit(P3{1.0, -1.0, 0.0}, axis)),
        .radius = static_cast<float>(radius),
        .arc = static_cast<float>(k_hull_arc),
        .facets = k_hull_facets,
        .thickness = static_cast<float>(thickness),
        .start_point = static_cast<float>(elbow_radius),
        .tone = MeshTone::k_primary,
    };
    double const under =
        underShellRadius(radius, 2.0 * std::numbers::pi * k_hull_arc / k_hull_facets, thickness);
    EntityMeshData mesh = segmentMesh(a, b, [radius, under](double along) {
        return std::min(under, taperedRadius(radius, along));
    });
    appendMesh(mesh, buildTubeShell(hull, {}));
    return mesh;
}

/// \brief The thigh `a`-`b` of `radius`: the limb loft (held under its band, if any, and every
///   ring within `knee_reach` of `b`, and the first ring beyond, held to `clearance`), then
///   `layout.thigh`'s band (if any) around the front from `min(k_band_end_inset_share * radius, L /
///   3)` past `a` to `min(L / 3, max(k_band_end_inset_share * radius, knee_reach + thickness))`
///   before `b`.
EntityMeshData thighMesh(P3 const& a, P3 const& b, double radius, double knee_reach,
                         double clearance, ArmorLayout const& layout) {
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    double const thickness = thicknessMm(layout);
    PlateBand const band = layout.thigh;
    double under = radius;
    PlateBandShape shape{};
    if (band.rows > 0) {
        double const near_inset = std::min(radius * k_band_end_inset_share, length / 3.0);
        double const far_inset = std::min(
            length / 3.0, std::max(radius * k_band_end_inset_share, knee_reach + thickness));
        shape = PlateBandShape{.start = toFloat3(a + (axis * near_inset)),
                               .end = toFloat3(b - (axis * far_inset)),
                               .side = toFloat3(orthogonalUnit(P3{0.0, 0.0, 1.0}, axis)),
                               .radius = static_cast<float>(radius),
                               .rows = band.rows,
                               .plates = band.plates,
                               .arc = static_cast<float>(band.arc_percent / 100.0),
                               .overlap = static_cast<float>(layout.scale_overlap_percent / 100.0),
                               .thickness = static_cast<float>(thickness),
                               .tone = MeshTone::k_primary};
        under = underBandRadius(shape);
    }
    EntityMeshData mesh = segmentMesh(a, b, [&](double along) {
        double const ring = std::min(under, taperedRadius(radius, along));
        double const spacing = length / (k_loft_rings - 1);
        bool const near_knee = (1.0 - along) * length < knee_reach + spacing - 1e-9;
        return near_knee ? std::min(ring, clearance) : ring;
    });
    if (band.rows > 0) appendMesh(mesh, buildPlateBand(shape));
    return mesh;
}

/// \brief The largest radius (at least `k_min_ring_radius_mm`, at most `radius`) a ring centred
///   on the segment through `a` along the unit `axis` at `along` can have so that every point of
///   it stays `k_keep_out_margin_mm` outside every sphere of `keep_out`.
double ringClearOf(P3 const& a, P3 const& axis, double along, double radius,
                   std::span<KeepOutSphere const> keep_out) {
    double ring = radius;
    for (KeepOutSphere const& sphere : keep_out) {
        P3 const offset = toP3(sphere.center) - a;
        double const sphere_along = dotP(offset, axis);
        double const from_axis = lengthP(offset - (axis * sphere_along));
        double const reach = static_cast<double>(sphere.radius) + k_keep_out_margin_mm;
        double const gap = std::fabs(sphere_along - along);
        if (gap >= reach) continue;
        ring = std::min(ring, from_axis - std::sqrt((reach * reach) - (gap * gap)));
    }
    return std::max(ring, k_min_ring_radius_mm);
}

/// \brief Whether a vertex of `mesh` lies inside a sphere of `keep_out`.
bool touchesKeepOut(EntityMeshData const& mesh, std::span<KeepOutSphere const> keep_out) {
    for (EntityVertex const& vertex : mesh.vertices) {
        for (KeepOutSphere const& sphere : keep_out) {
            if (lengthP(toP3(vertex.position) - toP3(sphere.center)) <
                static_cast<double>(sphere.radius)) {
                return true;
            }
        }
    }
    return false;
}

/// \brief The shin's `count` up-pointing chevrons on the front of the shin `a`-`b` (unit
///   direction `axis`, radius `radius`, `front` the shin frame's `+z` made orthogonal to the
///   segment), stacked from `top` (along the segment from `a`, negative above the knee) to
///   `bottom`: chevron `k` (0 at the top) has its point at `top + k * 2l/3`, is `l` tall and has
///   its ends `l / 2` below its point, so it spans `[top + k * 2l/3, top + k * 2l/3 + 3l/2]` and
///   laps the next by `l / 3` at every `x`; `l = S / (3/2 + (count - 1) * 2/3)`, `S = bottom -
///   top`; built in a virtual box of half extents `(radius, S / 2, radius)` whose `+y` is `-axis`
///   and `+z` is `front`.
EntityMeshData shinChevrons(P3 const& a, P3 const& axis, P3 const& front, double radius, int count,
                            double top, double bottom, ArmorLayout const& layout) {
    EntityMeshData mesh;
    if (count <= 0) return mesh;
    double const stack = bottom - top;
    double const length =
        stack / (k_shin_chevron_extent_share + ((count - 1) * k_shin_chevron_pitch_share));
    P3 const box_y = axis * -1.0;
    P3 const box_x = crossP(box_y, front);
    P3 const center = a + (axis * ((top + bottom) / 2.0));
    for (int k = 0; k < count; ++k) {
        double const chevron_top = (stack / 2.0) - (k * k_shin_chevron_pitch_share * length);
        ChevronShape const shape{
            .half = toFloat3(P3{radius, stack / 2.0, radius}),
            .top_y = static_cast<float>(chevron_top - (length / 2.0)),
            .drop = static_cast<float>(-length / 2.0),
            .height = static_cast<float>(length),
            .thickness = static_cast<float>(thicknessMm(layout)),
            .lift = static_cast<float>(k_lap_lift_share * thicknessMm(layout)),
            .span = static_cast<float>(k_shin_chevron_span),
            .tone = MeshTone::k_primary,
            .lip_tone = k > 0 ? MeshTone::k_emissive : MeshTone::k_primary,
        };
        appendMesh(mesh, intoFrame(buildChevron(shape), center, box_x, box_y, front));
    }
    return mesh;
}

/// \brief The shin `a`-`b` of `radius`: the limb loft (every ring held to the guard clearance, to
///   the radius under the rear tube and clear of the pod keep-outs), the up-pointing chevrons
///   from `overshoot` above `a` down to `b`, raised by the smallest whole millimetre that keeps
///   them out of every keep-out sphere, and the rear tube (`buildTubeShell` from `radius` below
///   `a` to `b`, radius `radius - 2 t`, notched `radius` deep, cut around the keep-outs).
EntityMeshData shinMesh(P3 const& a, P3 const& b, double radius, double overshoot,
                        std::span<KeepOutSphere const> keep_out, ArmorLayout const& layout) {
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    double const thickness = thicknessMm(layout);
    P3 const front = orthogonalUnit(P3{0.0, 0.0, 1.0}, axis);
    double const clearance = guardClearance(radius, layout);
    double const tube_radius = radius - (2.0 * thickness);
    double const under =
        std::min(clearance,
                 underShellRadius(tube_radius, 2.0 * std::numbers::pi * k_tube_arc / k_tube_facets,
                                  thickness));
    EntityMeshData mesh = segmentMesh(a, b, [&](double along) {
        return ringClearOf(a, axis, along * length, std::min(under, taperedRadius(radius, along)),
                           keep_out);
    });
    int const count = layout.shin_chevrons;
    EntityMeshData chevrons;
    for (int raise = 0; static_cast<double>(raise) < length; ++raise) {
        EntityMeshData candidate =
            shinChevrons(a, axis, front, radius, count, -overshoot, length - raise, layout);
        if (!touchesKeepOut(candidate, keep_out)) {
            chevrons = std::move(candidate);
            break;
        }
    }
    appendMesh(mesh, chevrons);
    TubeShellShape const tube{
        .start = toFloat3(a + (axis * radius)),
        .end = toFloat3(b),
        .side = toFloat3(front * -1.0),
        .radius = static_cast<float>(tube_radius),
        .arc = static_cast<float>(k_tube_arc),
        .facets = k_tube_facets,
        .thickness = static_cast<float>(thickness),
        .start_point = static_cast<float>(-radius),
        .tone = MeshTone::k_primary,
    };
    appendMesh(mesh, buildTubeShell(tube, keep_out));
    return mesh;
}

/// \brief The mesh of `part` (a centre or right-side part) in the frame of its bone, whose rest
///   joint is `joint`.
EntityMeshData partMesh(BodyPart const& part, FrameOffsetMm joint, PartContext const& context) {
    P3 const a = localPoint(part.a, joint);
    P3 const b = localPoint(part.b, joint);
    P3 const half = halfSizes(part.half_extents);
    P3 const& abdomen_half = context.abdomen_half;
    ArmorLayout const& layout = context.layout;
    double const clearance = guardClearance(context.shin_radius, layout);
    switch (part.kind) {
        case BodyPartKind::k_head:
            return helmetMesh(a, radiusMm(part), context.visor_top, context.visor_bottom, layout);
        case BodyPartKind::k_visor:
            return opticsMesh(a, half, layout);
        case BodyPartKind::k_neck:
            return neckMesh(a, b, radiusMm(part));
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
            return torsoArmourMesh(part, a, half, abdomen_half, layout);
        case BodyPartKind::k_backpack:
            return packMesh(part, a, half, layout);
        case BodyPartKind::k_shoulder_joint:
            return shoulderMesh(a, radiusMm(part), layout);
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_wrist_joint:
        case BodyPartKind::k_hip_joint:
            return sphereMesh(a, radiusMm(part) * k_joint_draw_share);
        case BodyPartKind::k_knee_joint:
            return sphereMesh(a, std::min(radiusMm(part) * k_joint_draw_share, clearance));
        case BodyPartKind::k_upper_arm:
            return upperArmMesh(a, b, radiusMm(part), layout);
        case BodyPartKind::k_forearm:
            return forearmMesh(a, b, radiusMm(part), context.elbow_radius, layout);
        case BodyPartKind::k_thigh:
            return thighMesh(a, b, radiusMm(part), context.shin_overshoot, clearance, layout);
        case BodyPartKind::k_shin:
            return shinMesh(a, b, radiusMm(part), context.shin_overshoot, context.shin_keep_out,
                            layout);
        case BodyPartKind::k_foot:
            return footMesh(a, half);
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
        chevron.thickness <= 0.0f || !(chevron.lift >= 0.0f) || !(chevron.span > 0.0f) ||
        !(chevron.span < 1.0f)) {
        return {};
    }
    bool const default_span = chevron.span == 0.8f;
    double const span = static_cast<double>(chevron.span);
    double const end_x = half.x * (default_span ? k_chevron_end_share : span);
    double const end_z =
        half.z * (default_span ? k_chevron_end_depth_share : std::sqrt(1.0 - (span * span)));
    double const center_upper = static_cast<double>(chevron.top_y) - chevron.drop;
    double const center_lower = center_upper - chevron.height;
    double const end_upper = chevron.top_y;
    double const end_lower = end_upper - chevron.height;
    std::array<P3, 8> corner{};
    for (std::size_t bits = 0; bits < corner.size(); ++bits) {
        bool const at_end = (bits & 1U) != 0U;
        bool const upper = (bits & 2U) != 0U;
        bool const outer = (bits & 4U) != 0U;
        double const lower_y = at_end ? end_lower : center_lower;
        double const upper_y = at_end ? end_upper : center_upper;
        double const z = (at_end ? end_z : half.z) + (upper ? chevron.lift : 0.0f) +
                         (outer ? chevron.thickness : 0.0f);
        corner[bits] = P3{at_end ? end_x : 0.0, upper ? upper_y : lower_y, z};
    }
    EntityMeshData mesh = hexahedronTriangleMesh(corner, chevron.tone);
    for (std::size_t v = k_hexahedron_top_first_vertex;
         v < k_hexahedron_top_first_vertex + k_hexahedron_top_vertices; ++v) {
        mesh.vertices[v].tone = static_cast<std::uint32_t>(chevron.lip_tone);
    }
    appendMesh(mesh, mirroredInX(mesh));
    return mesh;
}

EntityMeshData buildSurfaceChevron(SurfaceChevron const& chevron) {
    if (!(chevron.width > 0.0f) || !(chevron.length > 0.0f) || !(chevron.thickness > 0.0f) ||
        !(chevron.lift >= 0.0f)) {
        return {};
    }
    P3 const tip = toP3(chevron.tip);
    P3 const toward = toP3(chevron.toward);
    P3 const normal = toP3(chevron.normal);
    P3 const across = crossP(normal, toward);
    double const length = chevron.length;
    double const half_length = length / 2.0;
    double const half_width = static_cast<double>(chevron.width) / 2.0;
    auto const point = [&](double a, double y, bool outer) {
        double const n = (static_cast<double>(chevron.lift) * (-y / length)) +
                         (outer ? chevron.thickness : 0.0f);
        return tip + (across * a) + (toward * y) + (normal * n);
    };
    EntityMeshData mesh;
    for (double const side : {1.0, -1.0}) {
        std::array<P3, 8> corner{};
        for (std::size_t bits = 0; bits < corner.size(); ++bits) {
            bool const at_end = (bits & 1U) != 0U;
            bool const leading = (bits & 2U) != 0U;
            bool const outer = (bits & 4U) != 0U;
            double const a = at_end ? side * half_width : 0.0;
            double const y = (at_end ? -half_length : 0.0) - (leading ? 0.0 : half_length);
            corner[bits] = point(a, y, outer);
        }
        P3 centroid{};
        for (P3 const& c : corner) centroid = centroid + (c * (1.0 / 8.0));
        std::array<FacetedFace, 6> faces{};
        for (std::size_t f = 0; f < k_hexahedron_faces.size(); ++f) {
            std::array<std::size_t, 4> q = k_hexahedron_faces[f];
            P3 const face_normal = crossP(corner[q[1]] - corner[q[0]], corner[q[2]] - corner[q[0]]);
            P3 const face_center =
                (corner[q[0]] + corner[q[1]] + corner[q[2]] + corner[q[3]]) * 0.25;
            if (dotP(face_normal, face_center - centroid) < 0.0) std::reverse(q.begin(), q.end());
            for (std::size_t const index : q) faces[f].corners.push_back(toFloat3(corner[index]));
            bool const trailing = f == k_hexahedron_bottom_face;
            faces[f].tone = trailing ? chevron.lip_tone : chevron.tone;
        }
        appendMesh(mesh, buildFacetedSolid(faces));
    }
    return mesh;
}

EntityMeshData buildScaleMail(ScaleMailShape const& shape,
                              std::span<KeepOutSphere const> keep_out) {
    std::vector<LoftRing> const& rings = shape.rings;
    if (rings.size() < 2 || !(shape.width > 0.0f) || !(shape.length > 0.0f) ||
        !(shape.thickness > 0.0f) || !(shape.overlap >= 0.0f) || !(shape.overlap <= 0.5f)) {
        return {};
    }
    std::vector<double> arc{0.0};
    for (std::size_t k = 0; k < rings.size(); ++k) {
        if (lengthP(toP3(rings[k].axis_a)) == 0.0 || lengthP(toP3(rings[k].axis_b)) == 0.0) {
            return {};
        }
        if (k == 0) continue;
        double const step = lengthP(toP3(rings[k].center) - toP3(rings[k - 1].center));
        if (!(step > 0.0)) return {};
        arc.push_back(arc.back() + step);
    }
    double const total = arc.back();
    double const length = shape.length;
    double const pitch = length * (1.0 - static_cast<double>(shape.overlap));
    int const rows =
        total >= length ? static_cast<int>(std::floor((total - length) / pitch)) + 1 : 0;
    auto const segment_of = [&](double at) {
        std::size_t k = 0;
        while (k + 2 < rings.size() && arc[k + 1] <= at) ++k;
        return k;
    };
    auto const ring_at = [&](double at) {
        std::size_t const k = segment_of(at);
        double const t = (at - arc[k]) / (arc[k + 1] - arc[k]);
        auto const mix = [t](std::array<float, 3> const& lo, std::array<float, 3> const& hi) {
            return toP3(lo) + ((toP3(hi) - toP3(lo)) * t);
        };
        return std::array<P3, 3>{mix(rings[k].center, rings[k + 1].center),
                                 mix(rings[k].axis_a, rings[k + 1].axis_a),
                                 mix(rings[k].axis_b, rings[k + 1].axis_b)};
    };
    auto const mean_radius = [](std::array<P3, 3> const& ring) {
        return (lengthP(ring[1]) + lengthP(ring[2])) / 2.0;
    };
    EntityMeshData mesh;
    for (int i = 0; i < rows; ++i) {
        double const tip_at = (i * pitch) + length;
        int const columns = std::max(
            3, static_cast<int>(std::lround(2.0 * std::numbers::pi *
                                            mean_radius(ring_at((i * pitch) + (length / 2.0))) /
                                            static_cast<double>(shape.width))));
        std::array<P3, 3> const ring = ring_at(tip_at);
        std::size_t const k = segment_of(tip_at);
        P3 const toward = unitOrZero(toP3(rings[k + 1].center) - toP3(rings[k].center));
        double const width = 2.0 * mean_radius(ring) * std::tan(std::numbers::pi / columns);
        double const shift = i % 2 == 1 ? 0.5 : 0.0;
        for (int j = 0; j < columns; ++j) {
            double const angle = 2.0 * std::numbers::pi * (j + shift) / columns;
            P3 const radial = (ring[1] * std::cos(angle)) + (ring[2] * std::sin(angle));
            P3 const tip = ring[0] + radial;
            SurfaceChevron const scale{
                .tip = toFloat3(tip),
                .toward = toFloat3(toward),
                .normal = toFloat3(orthogonalUnit(radial, toward)),
                .width = static_cast<float>(width),
                .length = shape.length,
                .thickness = shape.thickness,
                .lift = static_cast<float>(k_lap_lift_share * shape.thickness),
                .tone = shape.tone,
                .lip_tone = shape.tone,
            };
            EntityMeshData piece = buildSurfaceChevron(scale);
            if (!touchesKeepOut(piece, keep_out)) appendMesh(mesh, piece);
        }
    }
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

namespace {

/// \brief The polar angle (from `+z`) of the edge of a pod's cut-out on its ball: where the
///   cut-out's wall of radius `k_pod_outlet_radius_share * r` meets the ball (`z = 0.8 r`).
double podCutPolarAngle() { return std::asin(k_pod_outlet_radius_share); }

/// \brief The point at polar angle `polar` from the unit `axis` and azimuth `azimuth` (from
///   `first` toward `second`, the unit pair orthogonal to `axis`) on the sphere of `radius` about
///   `center`.
P3 spherePoint(P3 const& center, double radius, P3 const& axis, P3 const& first, P3 const& second,
               double polar, double azimuth) {
    P3 const around = (first * std::cos(azimuth)) + (second * std::sin(azimuth));
    return center + (((axis * std::cos(polar)) + (around * std::sin(polar))) * radius);
}

/// \brief A smooth spherical cap about `center` of `radius`: a pole vertex on `axis`, then
///   `rings` rings of `segments` points at the polar angles `polar_of(k)` (`k = 1 .. rings`, the
///   pole at `polar_of(0)` excluded), every vertex's normal the radial direction (negated when
///   `inward`), fanned from the pole and quadded ring to ring, counter-clockwise seen from the
///   side the normals face.
template <typename PolarOf>
EntityMeshData sphereCap(P3 const& center, double radius, P3 const& axis, int rings, int segments,
                         PolarOf polar_of, bool inward, MeshTone tone) {
    auto const [first, second] = perpendicularPair(axis);
    EntityMeshData mesh;
    double const facing = inward ? -1.0 : 1.0;
    auto const add = [&](P3 const& p) {
        mesh.vertices.push_back(EntityVertex{.position = toFloat3(p),
                                             .normal = toFloat3(unitOrZero(p - center) * facing),
                                             .tone = static_cast<std::uint32_t>(tone)});
    };
    add(center + (axis * radius));
    for (int k = 1; k <= rings; ++k) {
        for (int j = 0; j < segments; ++j) {
            add(spherePoint(center, radius, axis, first, second, polar_of(k),
                            2.0 * std::numbers::pi * j / segments));
        }
    }
    auto const at = [segments](int ring, int j) {
        return static_cast<std::uint32_t>(1 + ((ring - 1) * segments) + (j % segments));
    };
    auto const triangle = [&](std::uint32_t i0, std::uint32_t i1, std::uint32_t i2) {
        mesh.indices.push_back(i0);
        if (inward) {
            mesh.indices.push_back(i2);
            mesh.indices.push_back(i1);
        } else {
            mesh.indices.push_back(i1);
            mesh.indices.push_back(i2);
        }
    };
    for (int j = 0; j < segments; ++j) triangle(0, at(1, j), at(1, j + 1));
    for (int k = 1; k < rings; ++k) {
        for (int j = 0; j < segments; ++j) {
            triangle(at(k, j), at(k + 1, j), at(k + 1, j + 1));
            triangle(at(k, j), at(k + 1, j + 1), at(k, j + 1));
        }
    }
    return mesh;
}

}  // namespace

EntityMeshData buildThrusterPod(float radius) {
    if (!(radius > 0.0f)) return {};
    double const r = radius;
    double const cut = podCutPolarAngle();
    P3 const up{0.0, 0.0, 1.0};
    P3 const first{1.0, 0.0, 0.0};
    P3 const second{0.0, 1.0, 0.0};
    EntityMeshData mesh;
    auto const ball_point = [&](int ring, int j) {
        return spherePoint(P3{}, r, up, first, second,
                           cut + ((std::numbers::pi - cut) * ring / k_pod_rings),
                           2.0 * std::numbers::pi * j / k_pod_segments);
    };
    for (int ring = 0; ring < k_pod_rings; ++ring) {
        for (int j = 0; j < k_pod_segments; ++j) {
            P3 const p = ball_point(ring, j);
            mesh.vertices.push_back(
                EntityVertex{.position = toFloat3(p),
                             .normal = toFloat3(unitOrZero(p)),
                             .tone = static_cast<std::uint32_t>(MeshTone::k_primary)});
        }
    }
    mesh.vertices.push_back(EntityVertex{.position = {0.0f, 0.0f, -radius},
                                         .normal = {0.0f, 0.0f, -1.0f},
                                         .tone = static_cast<std::uint32_t>(MeshTone::k_primary)});
    auto const at = [](int ring, int j) {
        return static_cast<std::uint32_t>((ring * k_pod_segments) + (j % k_pod_segments));
    };
    auto const pole = static_cast<std::uint32_t>(k_pod_rings * k_pod_segments);
    for (int ring = 0; ring + 1 < k_pod_rings; ++ring) {
        for (int j = 0; j < k_pod_segments; ++j) {
            for (std::uint32_t const index : {at(ring, j), at(ring + 1, j), at(ring + 1, j + 1),
                                              at(ring, j), at(ring + 1, j + 1), at(ring, j + 1)}) {
                mesh.indices.push_back(index);
            }
        }
    }
    for (int j = 0; j < k_pod_segments; ++j) {
        for (std::uint32_t const index :
             {at(k_pod_rings - 1, j), pole, at(k_pod_rings - 1, j + 1)}) {
            mesh.indices.push_back(index);
        }
    }
    double const floor_z = k_pod_outlet_depth_share * r;
    std::vector<FacetedFace> recess;
    std::vector<std::array<float, 3>> floor;
    for (int j = 0; j < k_pod_segments; ++j) {
        P3 const rim0 = ball_point(0, j);
        P3 const rim1 = ball_point(0, j + 1);
        P3 const low0{rim0.x, rim0.y, floor_z};
        P3 const low1{rim1.x, rim1.y, floor_z};
        recess.push_back(
            FacetedFace{.corners = {toFloat3(rim0), toFloat3(low0), toFloat3(low1), toFloat3(rim1)},
                        .tone = MeshTone::k_primary});
        floor.push_back(toFloat3(low0));
    }
    for (FacetedFace& face : recess) {
        P3 const middle = (toP3(face.corners[0]) + toP3(face.corners[2])) * 0.5;
        P3 newell{};
        for (std::size_t i = 0; i < face.corners.size(); ++i) {
            newell = newell + crossP(toP3(face.corners[i]),
                                     toP3(face.corners[(i + 1) % face.corners.size()]));
        }
        if (dotP(newell, P3{middle.x, middle.y, 0.0}) > 0.0) {
            std::reverse(face.corners.begin(), face.corners.end());
        }
    }
    recess.push_back(FacetedFace{.corners = floor, .tone = MeshTone::k_secondary});
    appendMesh(mesh, buildFacetedSolid(recess));
    return mesh;
}

NozzleOutlet thrusterPodOutlet(float radius) {
    return NozzleOutlet{
        .center = {0.0f, 0.0f, static_cast<float>(k_pod_outlet_depth_share * radius)},
        .radius = static_cast<float>(k_pod_outlet_radius_share * radius)};
}

EntityMeshData buildThrusterSockets(suit::SuitType suit, Bone bone) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(bone)];
    double const cap = std::numbers::pi *
                       static_cast<double>(k_pod_cup_half_angle.numerical_value_in(deg)) / 180.0;
    int const rings = k_pod_rings / 2;
    auto const polar_of = [cap, rings](int k) { return cap * k / rings; };
    EntityMeshData mesh;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != bone) continue;
        unbound::Vec3<double> const idle = thrusterIdleAxis(pod.role, pod.side);
        P3 const axis{-idle.x, -idle.z, -idle.y};
        P3 const center = localPoint(pod.center, joint);
        double const r = static_cast<double>(pod.radius.numerical_value_in(mm));
        double const inner = k_pod_cup_inner_share * r;
        double const outer = k_pod_cup_outer_share * r;
        appendMesh(mesh, sphereCap(center, outer, axis, rings, k_pod_segments, polar_of, false,
                                   MeshTone::k_primary));
        appendMesh(mesh, sphereCap(center, inner, axis, rings, k_pod_segments, polar_of, true,
                                   MeshTone::k_primary));
        auto const [first, second] = perpendicularPair(axis);
        std::vector<FacetedFace> rim;
        for (int j = 0; j < k_pod_segments; ++j) {
            double const a0 = 2.0 * std::numbers::pi * j / k_pod_segments;
            double const a1 = 2.0 * std::numbers::pi * (j + 1) / k_pod_segments;
            P3 const o0 = spherePoint(center, outer, axis, first, second, cap, a0);
            P3 const o1 = spherePoint(center, outer, axis, first, second, cap, a1);
            P3 const i0 = spherePoint(center, inner, axis, first, second, cap, a0);
            P3 const i1 = spherePoint(center, inner, axis, first, second, cap, a1);
            FacetedFace face{.corners = {toFloat3(o0), toFloat3(o1), toFloat3(i1), toFloat3(i0)},
                             .tone = MeshTone::k_primary};
            P3 newell{};
            for (std::size_t i = 0; i < face.corners.size(); ++i) {
                newell = newell + crossP(toP3(face.corners[i]),
                                         toP3(face.corners[(i + 1) % face.corners.size()]));
            }
            if (dotP(newell, axis) > 0.0) std::reverse(face.corners.begin(), face.corners.end());
            rim.push_back(face);
        }
        appendMesh(mesh, buildFacetedSolid(rim));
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
    double shin_radius = 0.0;
    double visor_top = 0.0;
    double visor_bottom = 0.0;
    FrameOffsetMm const head_joint = skeleton.joint[toUnderlying(Bone::k_head)];
    for (BodyPart const& part : body) {
        if (part.kind == BodyPartKind::k_shin && part.side == BodySide::k_right) {
            shin_radius = radiusMm(part);
        }
        if (part.kind == BodyPartKind::k_visor) {
            for (BodyPart const& head : body) {
                if (head.kind != BodyPartKind::k_head) continue;
                double const offset =
                    localPoint(part.a, head_joint).y - localPoint(head.a, head_joint).y;
                double const half_height = halfSizes(part.half_extents).y;
                visor_top = offset + half_height;
                visor_bottom = offset - half_height;
            }
        }
    }
    PartContext const context{.abdomen_half = abdomen_half,
                              .layout = armorLayout(suit),
                              .elbow_radius = armorOvershoot(suit, BodyPartKind::k_forearm),
                              .shin_radius = shin_radius,
                              .shin_overshoot = armorOvershoot(suit, BodyPartKind::k_shin),
                              .shin_keep_out = podKeepOuts(suit, Bone::k_right_shin),
                              .visor_top = visor_top,
                              .visor_bottom = visor_bottom};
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
