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
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/muscle.hpp"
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

/// \brief `v` in millimetres.
double mmD(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

double radiusMm(BodyPart const& part) {
    return static_cast<double>(part.radius.numerical_value_in(mm));
}

/// \brief The polar angle of ring `i` of a sphere loft of `k_suit_sphere_rings` rings, from the
///   lower pole: the end rings `k_pole_angle_rad` from the poles, the others evenly between.
double polarAngle(int i) {
    return k_pole_angle_rad + (std::numbers::pi - 2.0 * k_pole_angle_rad) * i /
                                  static_cast<double>(k_suit_sphere_rings - 1);
}

/// \brief A smooth `k_undersuit` sphere loft about `center` of `radius`: `k_suit_sphere_rings`
///   rings of `k_loft_segments` points on the sphere.
EntityMeshData sphereMesh(P3 const& center, double radius) {
    std::vector<LoftRing> rings;
    for (int i = 0; i < k_suit_sphere_rings; ++i) {
        double const polar = polarAngle(i);
        double const ring_radius = radius * std::sin(polar);
        rings.push_back(makeRing(center + P3{0.0, -radius * std::cos(polar), 0.0},
                                 P3{ring_radius, 0.0, 0.0}, P3{0.0, 0.0, ring_radius}));
    }
    return buildLoft(rings, k_loft_segments, MeshTone::k_undersuit);
}

/// \brief `raw` made orthogonal to the unit `axis` and unit.
P3 orthogonalUnit(P3 const& raw, P3 const& axis) {
    return unitOrZero(raw - (axis * dotP(raw, axis)));
}

/// \brief Two unit vectors perpendicular to the unit `axis` and to each other.
std::pair<P3, P3> perpendicularPair(P3 const& axis) {
    P3 const reference = std::fabs(axis.x) < 0.9 ? P3{1.0, 0.0, 0.0} : P3{0.0, 1.0, 0.0};
    P3 const first = unitOrZero(crossP(axis, reference));
    return {first, crossP(axis, first)};
}

/// \brief The rings of a circular loft from `a` to `b`: ring `i` at `a + (b - a) * i /
///   (k_loft_rings - 1)` of radius `radius_at(i / (k_loft_rings - 1))`, perpendicular to the
///   segment and centred on it; in that order, reversed when `b` lies higher (`y`) than `a`, so the
///   rings run down.
template <typename RadiusAt>
std::vector<LoftRing> segmentRings(P3 const& a, P3 const& b, RadiusAt radius_at) {
    P3 const axis = unitOrZero(b - a);
    auto const [first, second] = perpendicularPair(axis);
    std::vector<LoftRing> rings;
    for (int i = 0; i < k_loft_rings; ++i) {
        double const along = i / static_cast<double>(k_loft_rings - 1);
        double const radius = radius_at(along);
        rings.push_back(makeRing(a + (b - a) * along, first * radius, second * radius));
    }
    if (b.y > a.y) std::reverse(rings.begin(), rings.end());
    return rings;
}

/// \brief The torso's shared ring: centred on the mirror plane at height `y`, its half axes
///   `k_waist_top_share` of the abdomen box's half width and half depth.
LoftRing sharedTorsoRing(double y, P3 const& abdomen_half) {
    return makeRing(P3{0.0, y, 0.0}, P3{abdomen_half.x * k_waist_top_share, 0.0, 0.0},
                    P3{0.0, 0.0, abdomen_half.z * k_waist_top_share});
}

/// \brief How far a lapped piece's upper (trailing) edge stands out past its lower (leading)
///   edge, in layer thicknesses: the lower piece's inner face then clears the upper piece's outer
///   face wherever they lap by at most half a piece (`armorReach`).
constexpr double k_lap_lift_share = 2.0;
/// \brief The rings of a vertical loft through a box (centre `center`, half sizes `half`) along
///   `profile` (from the bottom face up), each centred in the box's depth with its forward half
///   axis equal to its backward one, ring `shared_index` replaced by `shared`; returned from the
///   top down.
std::vector<LoftRing> torsoRings(P3 const& center, P3 const& half, Profile const& profile,
                                 std::size_t shared_index, LoftRing const& shared) {
    std::vector<LoftRing> rings;
    double const bottom = center.y - half.y;
    for (std::size_t i = 0; i < profile.size(); ++i) {
        ProfileRing const& ring = profile[i];
        rings.push_back(i == shared_index
                            ? shared
                            : makeRing(P3{center.x, bottom + 2.0 * half.y * ring.along, center.z},
                                       P3{half.x * ring.width, 0.0, 0.0},
                                       P3{0.0, 0.0, half.z * ring.depth}));
    }
    std::reverse(rings.begin(), rings.end());
    return rings;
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
            .facets = k_chevron_facets,
        };
        appendMesh(mesh, buildChevron(shape));
    }
    return mesh;
}

/// \brief The plate thickness of `layout` in mm.
double thicknessMm(ArmorLayout const& layout) {
    return static_cast<double>(layout.plate_thickness.numerical_value_in(mm));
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

/// \brief The scale mail of a part over `rings` for a suit wearing `layout` (nothing without
///   `layout.scale_mail`): `buildScaleMail` of scales `scale_width` x `scale_length`, lapping by
///   `scale_overlap_percent`, `scale_thickness` thick, `k_primary`, cut by `keep_out`.
EntityMeshData scaleMailOver(std::vector<LoftRing> const& rings, ArmorLayout const& layout,
                             std::span<KeepOutSphere const> keep_out) {
    if (!layout.scale_mail) return {};
    return buildScaleMail(
        ScaleMailShape{
            .rings = rings,
            .width = static_cast<float>(layout.scale_width.numerical_value_in(mm)),
            .length = static_cast<float>(layout.scale_length.numerical_value_in(mm)),
            .overlap = static_cast<float>(layout.scale_overlap_percent / 100.0),
            .thickness = static_cast<float>(layout.scale_thickness.numerical_value_in(mm)),
            .tone = MeshTone::k_primary},
        keep_out);
}

/// \brief How far (mm) the plates of a part sit outside its undersuit: `4 * scale_thickness` over
///   scale mail, 0 without.
double plateSurface(ArmorLayout const& layout) {
    return layout.scale_mail
               ? 4.0 * static_cast<double>(layout.scale_thickness.numerical_value_in(mm))
               : 0.0;
}

/// \brief The plates' pitch along a strap, the breast band and the dorsal ridge: a scale's length
///   less its lap.
double scalePitch(ArmorLayout const& layout) {
    return static_cast<double>(layout.scale_length.numerical_value_in(mm)) *
           (1.0 - (layout.scale_overlap_percent / 100.0));
}

/// \brief How many lapped pieces a run holds and how much they are scaled (`runLayout`).
struct RunLayout {
    int count;
    double scale;
};

/// \brief How a run of lapped pieces of `length` at `pitch` fills `total` exactly.
/// \pre `length > 0`, `pitch > 0`.
/// \detail `count = m + 1` pieces with `m = round((total - length) / pitch)` (rounded half up),
///   all scaled by `scale = total / (length + m pitch)`, so the first piece's trailing end and the
///   last one's tip sit on the run's ends and every step is `scale * pitch`; `{0, 1}` when `total <
///   length`.
RunLayout runLayout(double total, double length, double pitch) {
    if (total < length) return {.count = 0, .scale = 1.0};
    int const steps = static_cast<int>(std::lround((total - length) / pitch));
    return {.count = steps + 1, .scale = total / (length + (steps * pitch))};
}

/// \brief The surface chevrons of the chest's two straps and, with `layout.strap_band_rows > 0`,
///   its breast band (centre `center`, half sizes `half`, plates `surface` outside the box in `x`
///   and `z`, the straps at `x = +-strap_x`): per side (`+x` first) the top run over the box's top
///   face from back to front, then the front run down the front to the band (or to `t` below the
///   top); then the band's rows. Every lip but the first chevron's of a run (or of row 0) is
///   `k_emissive`.
EntityMeshData strapMesh(P3 const& center, P3 const& half, double surface, double strap_x,
                         ArmorLayout const& layout) {
    double const thickness = thicknessMm(layout);
    double const length = static_cast<double>(layout.scale_length.numerical_value_in(mm));
    double const width = static_cast<double>(layout.scale_width.numerical_value_in(mm));
    double const pitch = scalePitch(layout);
    double const hx = half.x + surface;
    double const hz = half.z + surface;
    double const hy = half.y;
    double const e = std::sqrt(std::max(0.0, 1.0 - ((strap_x / hx) * (strap_x / hx))));
    auto const ellipse_normal = [&](double x, double z) {
        return unitOrZero(P3{x / (hx * hx), 0.0, z / (hz * hz)});
    };
    auto const chevron = [&](P3 const& tip, P3 const& toward, P3 const& normal, double across,
                             bool lip) {
        return buildSurfaceChevron(SurfaceChevron{
            .tip = toFloat3(center + tip),
            .toward = toFloat3(toward),
            .normal = toFloat3(normal),
            .width = static_cast<float>(across),
            .length = static_cast<float>(length),
            .thickness = static_cast<float>(thickness),
            .lift = static_cast<float>(k_lap_lift_share * thickness),
            .tone = MeshTone::k_primary,
            .lip_tone = lip ? MeshTone::k_emissive : MeshTone::k_primary,
            .point_share = static_cast<float>(k_run_chevron_point_share),
        });
    };
    bool const band = layout.strap_band_rows > 0;
    double const strap_end = band ? hy / 2.0 : hy - thickness;
    int const top_count =
        std::max(1, static_cast<int>(std::floor(((2.0 * e * hz) - length) / pitch)) + 1);
    int const front_count =
        hy - strap_end >= length
            ? static_cast<int>(std::floor((hy - strap_end - length) / pitch)) + 1
            : 0;
    EntityMeshData mesh;
    for (double const side : {1.0, -1.0}) {
        double const x = side * strap_x;
        for (int k = 0; k < top_count; ++k) {
            appendMesh(mesh, chevron(P3{x, hy, (-e * hz) + length + (k * pitch)}, P3{0.0, 0.0, 1.0},
                                     P3{0.0, 1.0, 0.0}, width, k > 0));
        }
        for (int k = 0; k < front_count; ++k) {
            appendMesh(mesh, chevron(P3{x, hy - length - (k * pitch), e * hz}, P3{0.0, -1.0, 0.0},
                                     ellipse_normal(x, e * hz), width, k > 0));
        }
    }
    if (!band) return mesh;
    int const columns = std::max(1, static_cast<int>(std::lround(1.6 * hx / width)));
    double const column_width = 1.6 * hx / columns;
    for (int row = 0; row < layout.strap_band_rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            double const x = (-0.8 * hx) + ((column + 0.5) * column_width);
            double const z = hz * std::sqrt(std::max(0.0, 1.0 - ((x / hx) * (x / hx))));
            appendMesh(mesh,
                       chevron(P3{x, (hy / 2.0) - length - (row * pitch), z}, P3{0.0, -1.0, 0.0},
                               ellipse_normal(x, z), column_width, row > 0));
        }
    }
    return mesh;
}

/// \brief The armour of the chest or abdomen (`part.kind`, centre `center`, half sizes `half`) of
///   a suit wearing `layout`, over its undersuit `rings`: the scale mail, the chest's straps and
///   band, and the chevron cascade on the box grown by `S_c` (the plate surface plus one plate
///   thickness over scale mail) in `x` and `z` (each lower chevron outside, lips of all but the
///   first `k_emissive`).
EntityMeshData torsoArmourMesh(BodyPart const& part, P3 const& center, P3 const& half,
                               std::vector<LoftRing> const& rings, double strap_x,
                               ArmorLayout const& layout) {
    bool const chest = part.kind == BodyPartKind::k_chest;
    int const count = chest ? layout.chest_chevrons : layout.abdomen_chevrons;
    double const thickness = thicknessMm(layout);
    double const surface = plateSurface(layout);
    double const cascade_surface = layout.scale_mail ? surface + thickness : 0.0;
    auto const span_of = [&](int k) { return torsoChevronSpan(layout, chest, k, count); };
    EntityMeshData mesh = scaleMailOver(rings, layout, {});
    if (chest) appendMesh(mesh, strapMesh(center, half, surface, strap_x, layout));
    CascadeShape const cascade{
        .half = half + P3{cascade_surface, 0.0, cascade_surface},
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

/// \brief The shoulder joint's pauldron (centre `center`, radius `radius`): with
///   `layout.shoulder_chevrons > 0` a
///   cascade of that many chevrons in a virtual box of half extents `(3/4, 3/5, 4/5) * radius`
///   centred on the joint, from `k_pauldron_top_inset_share` plate thicknesses below its top face
///   to its bottom face, turned so that the box's `+z` is `unit(+x + y)` (outward and up), its `+y`
///   `unit(y - x)` and its `+x` backward (`-z`; the chevron is symmetric in its `x`).
EntityMeshData pauldronMesh(P3 const& center, double radius, ArmorLayout const& layout) {
    EntityMeshData mesh;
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

/// \brief How far (in plate thicknesses) the brow's virtual box sits inside the shell's horizontal
///   section at the brow: the chevron's lifted upper edge, where the section narrows, then stays in
///   the helmet envelope.
constexpr double k_brow_sink_share = 0.6;
/// \brief The brow chevron's span, its point's drop below its ends and its height (shares of the
///   shell's up semi-axis, which is also its virtual box's half height), and the gap (share of the
///   up semi-axis) between the visor band's top and the point's lower edge.
constexpr double k_brow_span = 0.8;
constexpr double k_brow_drop_share = 0.15;
constexpr double k_brow_height_share = 0.12;
constexpr double k_brow_gap_share = 0.02;
/// \brief A cheek plate's outline as `(x, y)` unit-sphere shares of the shell ellipsoid: its top on
///   the centre line just under the visor (the visor's bottom less the gap), its outer top below
///   the outermost optic, its jaw corner and its chin point. The plates' centre-line corners stay
///   `k_cheek_centre_gap_mm` from the mirror plane.
constexpr double k_cheek_top_gap_share = 0.05;
constexpr std::array<double, 2> k_cheek_jaw{0.55, -0.45};
constexpr double k_cheek_chin_y_share = -0.78;
constexpr double k_cheek_centre_gap_mm = 1.0;
/// \brief The crest plates' run over the crown, as angles from straight up (positive toward the
///   front), their width as a share of the shell's right semi-axis.
constexpr double k_crest_front_angle_rad = 0.7;
constexpr double k_crest_back_angle_rad = -1.2;
constexpr double k_crest_width_share = 0.24;
/// \brief How far a helmet plate's outer face stands out of the shell, in plate thicknesses: its
///   inner face sits `1 - k_plate_stand_share` thicknesses inside, so each plate shows a readable
///   edge while staying in the helmet envelope (one plate thickness outside the shell).
constexpr double k_plate_stand_share = 0.8;
/// \brief The tone of every helmet plate (orchestrator decision D24): the effect colour, so the
///   brow, cheeks and crest read against the team-colour shell from every side.
constexpr MeshTone k_helmet_plate_tone = MeshTone::k_secondary;

/// \brief The helmet shell in the head bone's frame: `center` and `semi` the shell ellipsoid's
///   centre and semi-axes `(right, up, forward)`; `suit` the suit whose `helmetShellOutsideMm`
///   is the shell solid; `joint` the head joint in the body frame as `(right, up, forward)` mm,
///   which maps a head-frame point into the body frame.
struct HelmetShell {
    P3 center;
    P3 semi;
    suit::SuitType suit;
    P3 joint;
};

/// \brief How far the head-bone-frame point `p` lies outside `shell`'s solid
///   (`helmetShellOutsideMm`; `joint` is the head joint in the body frame).
double shellOutside(HelmetShell const& shell, P3 const& p) {
    return helmetShellOutsideMm(shell.suit, p.x + shell.joint.x, p.z + shell.joint.z,
                                p.y + shell.joint.y);
}

/// \brief The point of `shell` in the unit-sphere direction `u` (shares of the semi-axes): along
///   the ray from the centre through the ellipsoid point `center + u * semi` (componentwise), the
///   first point on the shell solid's surface (`helmetShellOutsideMm == 0`, bisection to 1e-3 mm;
///   over the jaw the chin guard, elsewhere the ellipsoid), moved `offset` (mm) along the ray.
P3 shellPoint(HelmetShell const& shell, P3 const& u, double offset) {
    P3 const direction = unitOrZero(P3{u.x * shell.semi.x, u.y * shell.semi.y, u.z * shell.semi.z});
    double low = 0.0;
    double high = 4.0 * std::max({shell.semi.x, shell.semi.y, shell.semi.z});
    while (high - low > 1e-3) {
        double const middle = (low + high) / 2.0;
        if (shellOutside(shell, shell.center + (direction * middle)) >= 0.0) {
            high = middle;
        } else {
            low = middle;
        }
    }
    return shell.center + (direction * (high + offset));
}

/// \brief The unit-sphere direction on the front of the head (`z >= 0`) of shares `(x, y)`.
P3 frontShare(std::array<double, 2> share) {
    double const x = share[0];
    double const y = share[1];
    return unitOrZero(P3{x, y, std::sqrt(std::max(0.0, 1.0 - (x * x) - (y * y)))});
}

/// \brief One cheek plate (right, `x >= 0`) of `shell` whose visor band's bottom is `visor_bottom`
///   (relative height): a hexahedron of hard-edged triangles from the centre line under the visor
///   out to below the outermost optic (`outer_optic`, relative to the centre), down to the jaw
///   corner and in to the chin point, its outer face `k_plate_stand_share * thickness` outside the
///   shell, its inner face `thickness` further in; every vertex `k_helmet_plate_tone`.
EntityMeshData cheekPlate(HelmetShell const& shell, double visor_bottom, P3 const& outer_optic,
                          double thickness) {
    double const gap = k_cheek_centre_gap_mm / shell.semi.x;
    double const top_y = (visor_bottom / shell.semi.y) - k_cheek_top_gap_share;
    P3 const optic_share{outer_optic.x / shell.semi.x, 0.0, outer_optic.z / shell.semi.z};
    double const across = std::sqrt(std::max(0.0, 1.0 - (top_y * top_y)));
    double const outer_x = across * unitOrZero(optic_share).x;
    std::array<std::array<double, 2>, 4> const outline{{
        {gap, k_cheek_chin_y_share},
        k_cheek_jaw,
        {gap, top_y},
        {outer_x, top_y},
    }};
    std::array<P3, 8> corner{};
    for (std::size_t bits = 0; bits < corner.size(); ++bits) {
        double const offset = ((bits & 4U) != 0U) ? k_plate_stand_share * thickness
                                                  : (k_plate_stand_share - 1.0) * thickness;
        corner[bits] = shellPoint(shell, frontShare(outline[bits & 3U]), offset);
    }
    return hexahedronTriangleMesh(corner, k_helmet_plate_tone);
}

/// \brief `count` crest plates along the sagittal centre line of `shell`, from
///   `k_crest_front_angle_rad` over the crown to `k_crest_back_angle_rad`: each an elongated planar
///   hexagon (points at its two ends, shoulders a quarter in) of width `k_crest_width_share *
///   semi.x`, its front end `(1 - k_plate_stand_share) * thickness` inside and its back end
///   `k_plate_stand_share * thickness` outside the shell, extruded `thickness` inward, each lapping
///   over the next toward the back by `overlap` of its pitch; every vertex `k_helmet_plate_tone`.
EntityMeshData crestPlates(HelmetShell const& shell, int count, double overlap, double thickness) {
    EntityMeshData mesh;
    if (count <= 0) return mesh;
    double const pitch = (k_crest_front_angle_rad - k_crest_back_angle_rad) / (count + overlap);
    double const half_width = shell.semi.x * k_crest_width_share / 2.0;
    auto const on_meridian = [&](double angle, double offset) {
        return shellPoint(shell, P3{0.0, std::cos(angle), std::sin(angle)}, offset);
    };
    for (int k = 0; k < count; ++k) {
        double const front_angle = k_crest_front_angle_rad - (k * pitch);
        double const back_angle = front_angle - (pitch * (1.0 + overlap));
        P3 const front = on_meridian(front_angle, (k_plate_stand_share - 1.0) * thickness);
        P3 const back = on_meridian(back_angle, k_plate_stand_share * thickness);
        P3 const along = back - front;
        P3 const lateral{half_width, 0.0, 0.0};
        std::array<P3, 6> const outline{
            front, front + (along * 0.25) + lateral, front + (along * 0.75) + lateral,
            back,  front + (along * 0.75) - lateral, front + (along * 0.25) - lateral,
        };
        P3 const middle = front + (along * 0.5);
        P3 const outward = unitOrZero(crossP(along, lateral));
        P3 const facing = dotP(outward, middle - shell.center) >= 0.0 ? outward : outward * -1.0;
        appendMesh(mesh, prismMesh(outline, facing * -thickness, facing, k_helmet_plate_tone));
    }
    return mesh;
}

/// \brief The helmet's armour on `shell` (the visor band's top and bottom at `visor_top` and
///   `visor_bottom` relative to its centre, `outer_optic` the outermost right optic relative to
///   it): the brow chevron, the two cheek plates and the crest plates.
EntityMeshData helmetPlates(HelmetShell const& shell, double visor_top, double visor_bottom,
                            P3 const& outer_optic, ArmorLayout const& layout) {
    double const thickness = thicknessMm(layout);
    double const up = shell.semi.y;
    double const drop = up * k_brow_drop_share;
    double const height = up * k_brow_height_share;
    double const top_y = visor_top + (up * k_brow_gap_share) + drop + height;
    double const brow_y = (top_y - (height / 2.0) - (drop / 2.0)) / up;
    double const section = std::sqrt(std::max(0.0, 1.0 - (brow_y * brow_y)));
    double const sink = k_brow_sink_share * thickness;
    ChevronShape const brow{
        .half = toFloat3(P3{(shell.semi.x * section) - sink, up, (shell.semi.z * section) - sink}),
        .top_y = static_cast<float>(top_y),
        .drop = static_cast<float>(drop),
        .height = static_cast<float>(height),
        .thickness = static_cast<float>(thickness),
        .lift = 0.0f,
        .span = static_cast<float>(k_brow_span),
        .tone = k_helmet_plate_tone,
        .lip_tone = k_helmet_plate_tone,
        .facets = k_chevron_facets,
    };
    EntityMeshData mesh = translated(buildChevron(brow), shell.center);
    EntityMeshData const cheek = cheekPlate(shell, visor_bottom, outer_optic, thickness);
    appendMesh(mesh, cheek);
    appendMesh(mesh, mirroredInX(cheek));
    appendMesh(mesh, crestPlates(shell, layout.helmet_crest_plates,
                                 layout.chevron_overlap_percent / 100.0, thickness));
    return mesh;
}

/// \brief The pack shell's cushion grid: columns per side and rows per half, and how far (in
///   plate thicknesses) its rear sits in front of the box's rear face on the centre line.
constexpr int k_pack_cushion_columns = 8;
constexpr int k_pack_cushion_rows = 4;
constexpr double k_pack_rear_inset_share = 4.0;
/// \brief The cushion profile's exponent: `c(s) = (1 - s^4)^(1/4)`, flat in the middle and
///   curling to the front at the rim.
constexpr double k_pack_cushion_power = 4.0;
/// \brief The share of the pack's half height the dorsal ridge runs over, each side of centre.
constexpr double k_ridge_height_share = 0.8;

/// \brief The cushion profile `(1 - |s|^4)^(1/4)` (1 in the middle, 0 at `|s| = 1`).
double cushion(double s) {
    double const outer = std::pow(std::min(1.0, std::fabs(s)), k_pack_cushion_power);
    return std::pow(std::max(0.0, 1.0 - outer), 1.0 / k_pack_cushion_power);
}

/// \brief A smooth surface through a grid of `points` (`rows` rows of `columns` points, row by
///   row): one vertex per point with the normalised sum of its triangles' unit normals, two
///   triangles per cell, each wound to face away from `inside`.
EntityMeshData smoothGrid(std::vector<P3> const& points, std::size_t rows, std::size_t columns,
                          P3 const& inside, MeshTone tone) {
    std::vector<std::uint32_t> indices;
    std::vector<P3> sums(points.size());
    auto const at = [columns](std::size_t row, std::size_t column) {
        return static_cast<std::uint32_t>((row * columns) + column);
    };
    for (std::size_t row = 0; row + 1 < rows; ++row) {
        for (std::size_t column = 0; column + 1 < columns; ++column) {
            std::array<std::array<std::uint32_t, 3>, 2> triangles{{
                {at(row, column), at(row, column + 1), at(row + 1, column + 1)},
                {at(row, column), at(row + 1, column + 1), at(row + 1, column)},
            }};
            for (std::array<std::uint32_t, 3>& triangle : triangles) {
                P3 normal = crossP(points[triangle[1]] - points[triangle[0]],
                                   points[triangle[2]] - points[triangle[0]]);
                P3 const middle =
                    (points[triangle[0]] + points[triangle[1]] + points[triangle[2]]) * (1.0 / 3.0);
                if (dotP(normal, middle - inside) < 0.0) {
                    std::swap(triangle[1], triangle[2]);
                    normal = normal * -1.0;
                }
                for (std::uint32_t const corner : triangle) {
                    indices.push_back(corner);
                    sums[corner] = sums[corner] + unitOrZero(normal);
                }
            }
        }
    }
    EntityMeshData mesh;
    for (std::size_t i = 0; i < points.size(); ++i) {
        mesh.vertices.push_back(EntityVertex{.position = toFloat3(points[i]),
                                             .normal = toFloat3(unitOrZero(sums[i])),
                                             .tone = static_cast<std::uint32_t>(tone)});
    }
    mesh.indices = std::move(indices);
    return mesh;
}

/// \brief The backpack (centre `center`, half sizes `half`) as one shell inside its tapered box:
///   a smooth cushion `4 t` in front of the rear face on the centre line, curving forward on every
///   side (`z = front - D c(u) c(v)`, `c` the cushion profile, `x = u w(y)`, `y = centre.y + v
///   half.y`, `u`, `v` on a grid denser toward the rim) to meet the flat front face at the box's
///   front rim (the base); then the dorsal ridge (the armour), a run of surface chevrons down the
///   cushion's centre line over `|v| <= k_ridge_height_share`, laid along the cushion, filling it
///   exactly
///   (`runLayout`), lips of all but the first `k_emissive`.
SuitPartMeshes packMesh(BodyPart const& pack, P3 const& center, P3 const& half,
                        ArmorLayout const& layout) {
    double const thickness = thicknessMm(layout);
    double const taper = static_cast<double>(pack.taper_bottom_half_right.numerical_value_in(mm));
    double const bottom_half_width = taper > 0.0 ? taper : half.x;
    double const front = center.z + half.z;
    double const rear = center.z - half.z + (k_pack_rear_inset_share * thickness);
    double const depth = front - rear;
    auto const half_width_at = [&](double v) {
        return bottom_half_width + ((half.x - bottom_half_width) * (v + 1.0) / 2.0);
    };
    auto const point_at = [&](double u, double v) {
        return P3{center.x + (u * half_width_at(v)), center.y + (v * half.y),
                  front - (depth * cushion(u) * cushion(v))};
    };
    auto const grid_share = [](int index, int per_side) {
        return std::sin(std::numbers::pi * index / (2.0 * per_side));
    };
    int const columns = (2 * k_pack_cushion_columns) + 1;
    int const rows = (2 * k_pack_cushion_rows) + 1;
    std::vector<P3> grid;
    for (int k = -k_pack_cushion_rows; k <= k_pack_cushion_rows; ++k) {
        for (int j = -k_pack_cushion_columns; j <= k_pack_cushion_columns; ++j) {
            grid.push_back(point_at(grid_share(j, k_pack_cushion_columns),
                                    grid_share(k, k_pack_cushion_rows)));
        }
    }
    EntityMeshData mesh =
        smoothGrid(grid, static_cast<std::size_t>(rows), static_cast<std::size_t>(columns), center,
                   MeshTone::k_primary);
    std::vector<P3> rim;
    auto const grid_point = [&](int row, int column) {
        return grid[static_cast<std::size_t>((row * columns) + column)];
    };
    for (int column = 0; column < columns - 1; ++column) rim.push_back(grid_point(0, column));
    for (int row = 0; row < rows - 1; ++row) rim.push_back(grid_point(row, columns - 1));
    for (int column = columns - 1; column > 0; --column)
        rim.push_back(grid_point(rows - 1, column));
    for (int row = rows - 1; row > 0; --row) rim.push_back(grid_point(row, 0));
    EntityMeshData face;
    P3 const face_center{center.x, center.y, front};
    for (P3 const& point : rim) {
        face.vertices.push_back(
            EntityVertex{.position = toFloat3(P3{point.x, point.y, front}),
                         .normal = {0.0f, 0.0f, 1.0f},
                         .tone = static_cast<std::uint32_t>(MeshTone::k_primary)});
    }
    face.vertices.push_back(EntityVertex{.position = toFloat3(face_center),
                                         .normal = {0.0f, 0.0f, 1.0f},
                                         .tone = static_cast<std::uint32_t>(MeshTone::k_primary)});
    auto const middle = static_cast<std::uint32_t>(rim.size());
    for (std::size_t i = 0; i < rim.size(); ++i) {
        auto const here = static_cast<std::uint32_t>(i);
        auto const next = static_cast<std::uint32_t>((i + 1) % rim.size());
        P3 const normal = crossP(rim[here] - face_center, rim[next] - face_center);
        bool const forward = normal.z >= 0.0;
        face.indices.push_back(middle);
        face.indices.push_back(forward ? here : next);
        face.indices.push_back(forward ? next : here);
    }
    appendMesh(mesh, face);
    SuitPartMeshes layers{.base = std::move(mesh), .armor = {}};
    double const length = static_cast<double>(layout.scale_length.numerical_value_in(mm));
    double const span = 2.0 * k_ridge_height_share * half.y;
    RunLayout const run = runLayout(std::max(span, length), length, scalePitch(layout));
    double const piece = run.scale * length;
    double const step = run.scale * scalePitch(layout);
    double const top = center.y + (k_ridge_height_share * half.y);
    auto const centre_line = [&](double y) { return point_at(0.0, (y - center.y) / half.y); };
    for (int k = 0; k < run.count; ++k) {
        double const tip_y = top - piece - (k * step);
        P3 const tip = centre_line(tip_y);
        P3 const tail = centre_line(tip_y + piece);
        P3 const toward = unitOrZero(tip - tail);
        appendMesh(layers.armor,
                   buildSurfaceChevron(SurfaceChevron{
                       .tip = toFloat3(tip),
                       .toward = toFloat3(toward),
                       .normal = toFloat3(orthogonalUnit(P3{0.0, 0.0, -1.0}, toward)),
                       .width = static_cast<float>(layout.scale_width.numerical_value_in(mm)),
                       .length = static_cast<float>(lengthP(tip - tail)),
                       .thickness = static_cast<float>(thickness),
                       .lift = k > 0 ? static_cast<float>(k_lap_lift_share * thickness) : 0.0f,
                       .tone = MeshTone::k_primary,
                       .lip_tone = k > 0 ? MeshTone::k_emissive : MeshTone::k_primary,
                       .point_share = static_cast<float>(k_run_chevron_point_share),
                   }));
    }
    return layers;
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
/// \brief What every part's mesh reads beyond the part itself.
struct PartContext {
    ArmorLayout layout;
    double elbow_radius;
    double thigh_radius;
    double strap_x;
    double shin_overshoot;
    std::vector<KeepOutSphere> shin_keep_out;
    std::vector<KeepOutSphere> shin_scale_keep_out;
    double visor_top;
    double visor_bottom;
    P3 helmet_semi;
    P3 outer_optic;
    suit::SuitType suit;
    P3 head_joint;
};

/// \brief The limb taper: `radius` at `a` (`along` 0) to `k_limb_taper` of it at `b` (`along`
///   1), fuller near `a`.
double taperedRadius(double radius, double along) {
    return radius * (1.0 - (1.0 - k_limb_taper) * along * along);
}

/// \brief The forearm `a`-`b` of `radius`'s hull: `buildTubeShell` from `a` to
///   `min(k_band_end_inset_share * radius, L / 3)` before `b`, radius `radius + surface +
///   thickness`, on the side between outward and the elbow's point (`unit(+x - y)` made orthogonal
///   to the segment), its start a tip reaching `elbow_radius` past `a`.
EntityMeshData forearmHull(P3 const& a, P3 const& b, double radius, double elbow_radius,
                           double surface, ArmorLayout const& layout) {
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    double const inset = std::min(radius * k_band_end_inset_share, length / 3.0);
    double const thickness = thicknessMm(layout);
    TubeShellShape const hull{
        .start = toFloat3(a),
        .end = toFloat3(b - (axis * inset)),
        .side = toFloat3(orthogonalUnit(P3{1.0, -1.0, 0.0}, axis)),
        .radius = static_cast<float>(radius + surface + thickness),
        .arc = static_cast<float>(k_hull_arc),
        .facets = k_hull_facets,
        .thickness = static_cast<float>(thickness),
        .start_point = static_cast<float>(elbow_radius),
        .tone = MeshTone::k_primary,
    };
    return buildTubeShell(hull, {});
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
            .facets = k_chevron_facets,
        };
        appendMesh(mesh, intoFrame(buildChevron(shape), center, box_x, box_y, front));
    }
    return mesh;
}

/// \brief The shin `a`-`b` of `radius`'s plates over its scale mail (`surface` out): the
///   up-pointing chevrons from `overshoot` above `a` down to `b` in a box of half width `radius +
///   surface`, raised by the smallest whole millimetre that keeps them out of every keep-out
///   sphere, and the rear tube (`buildTubeShell` from `radius` below `a` to `b`, radius `radius +
///   surface + thickness`, notched `radius` deep, cut around the keep-outs).
EntityMeshData shinPlates(P3 const& a, P3 const& b, double radius, double overshoot, double surface,
                          std::span<KeepOutSphere const> keep_out, ArmorLayout const& layout) {
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    double const thickness = thicknessMm(layout);
    P3 const front = orthogonalUnit(P3{0.0, 0.0, 1.0}, axis);
    int const count = layout.shin_chevrons;
    EntityMeshData mesh;
    for (int raise = 0; static_cast<double>(raise) < length; ++raise) {
        EntityMeshData candidate = shinChevrons(a, axis, front, radius + surface, count, -overshoot,
                                                length - raise, layout);
        if (!touchesKeepOut(candidate, keep_out)) {
            mesh = std::move(candidate);
            break;
        }
    }
    TubeShellShape const tube{
        .start = toFloat3(a + (axis * radius)),
        .end = toFloat3(b),
        .side = toFloat3(front * -1.0),
        .radius = static_cast<float>(radius + surface + thickness),
        .arc = static_cast<float>(k_tube_arc),
        .facets = k_tube_facets,
        .thickness = static_cast<float>(thickness),
        .start_point = static_cast<float>(-radius),
        .tone = MeshTone::k_primary,
    };
    appendMesh(mesh, buildTubeShell(tube, keep_out));
    return mesh;
}

/// \brief The undersuit rings of `part` (a centre or right-side part) in the frame of its bone,
///   whose rest joint is `joint` (`undersuitRings`); `abdomen_half` the abdomen box's half sizes;
///   `waist_y` the chest joint's height in that frame, where the chest's lowest and the abdomen's
///   highest ring meet.
std::vector<LoftRing> partRings(BodyPart const& part, FrameOffsetMm joint, P3 const& abdomen_half,
                                double waist_y) {
    P3 const a = localPoint(part.a, joint);
    P3 const b = localPoint(part.b, joint);
    P3 const half = halfSizes(part.half_extents);
    double const radius = radiusMm(part);
    switch (part.kind) {
        case BodyPartKind::k_neck:
            return segmentRings(a, b, [radius](double) { return radius; });
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_shin:
            return segmentRings(a, b,
                                [radius](double along) { return taperedRadius(radius, along); });
        case BodyPartKind::k_chest:
            return torsoRings(a, half, k_chest_profile, 0, sharedTorsoRing(waist_y, abdomen_half));
        case BodyPartKind::k_abdomen: {
            double const bottom = a.y - half.y;
            P3 const below_waist_center{a.x, (bottom + waist_y) / 2.0, a.z};
            P3 const below_waist_half{half.x, (waist_y - bottom) / 2.0, half.z};
            return torsoRings(below_waist_center, below_waist_half, k_abdomen_profile,
                              k_abdomen_profile.size() - 1, sharedTorsoRing(waist_y, abdomen_half));
        }
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_pelvis:
        case BodyPartKind::k_backpack:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_ankle_joint:
        case BodyPartKind::k_foot:
            return {};
    }
    return {};
}

/// \brief `buildMannequinPartMesh(part, joint)` (render/mannequin_mesh.hpp) with every vertex
///   `k_undersuit`: the mesh-mode stand-in of a part kind without a dedicated builder
///   (PLAN-mannequin-skeleton D4).
EntityMeshData undersuitMannequinMesh(BodyPart const& part, FrameOffsetMm joint) {
    EntityMeshData mesh = buildMannequinPartMesh(part, joint);
    for (EntityVertex& vertex : mesh.vertices) {
        vertex.tone = static_cast<std::uint32_t>(MeshTone::k_undersuit);
    }
    return mesh;
}

/// \brief The two layers of `part` (a centre or right-side part) in the frame of its bone, whose
///   rest joint is `joint`, over its undersuit `rings` (`buildSuitMeshes`); the base of a
///   `hasAnatomy` kind and of `k_head` is left empty here, `buildSuitMeshes` fills it.
SuitPartMeshes partMesh(BodyPart const& part, FrameOffsetMm joint,
                        std::vector<LoftRing> const& rings, PartContext const& context) {
    P3 const a = localPoint(part.a, joint);
    P3 const b = localPoint(part.b, joint);
    P3 const half = halfSizes(part.half_extents);
    ArmorLayout const& layout = context.layout;
    double const radius = radiusMm(part);
    double const surface = plateSurface(layout);
    auto const scales = [&](std::span<KeepOutSphere const> keep_out) {
        return scaleMailCovers(part.kind) ? scaleMailOver(rings, layout, keep_out)
                                          : EntityMeshData{};
    };
    switch (part.kind) {
        case BodyPartKind::k_head:
            return {.base = {},
                    .armor = helmetPlates(HelmetShell{.center = a,
                                                      .semi = context.helmet_semi,
                                                      .suit = context.suit,
                                                      .joint = context.head_joint},
                                          context.visor_top, context.visor_bottom,
                                          context.outer_optic, layout)};
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_pelvis:
            return {.base = {}, .armor = {}};
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_ankle_joint:
            return {.base = undersuitMannequinMesh(part, joint), .armor = {}};
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
            return {.base = {},
                    .armor = torsoArmourMesh(part, a, half, rings, context.strap_x, layout)};
        case BodyPartKind::k_backpack:
            return packMesh(part, a, half, layout);
        case BodyPartKind::k_shoulder_joint:
            return {.base = sphereMesh(a, radius * k_joint_draw_share),
                    .armor = pauldronMesh(a, radius, layout)};
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_knee_joint:
            return {.base = sphereMesh(a, radius * k_joint_draw_share), .armor = {}};
        case BodyPartKind::k_hip_joint:
            return {.base = sphereMesh(a, std::min(radius, context.thigh_radius)), .armor = {}};
        case BodyPartKind::k_neck:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_thigh:
            return {.base = {}, .armor = scales({})};
        case BodyPartKind::k_forearm: {
            EntityMeshData armor = scales({});
            appendMesh(armor, forearmHull(a, b, radius, context.elbow_radius, surface, layout));
            return {.base = {}, .armor = std::move(armor)};
        }
        case BodyPartKind::k_shin: {
            EntityMeshData armor = scales(context.shin_scale_keep_out);
            appendMesh(armor, shinPlates(a, b, radius, context.shin_overshoot, surface,
                                         context.shin_keep_out, layout));
            return {.base = {}, .armor = std::move(armor)};
        }
        case BodyPartKind::k_foot:
            return {.base = footMesh(a, half), .armor = {}};
    }
    return {};
}

/// \brief `ring` mirrored in `x` (centre and both axes).
LoftRing mirroredRing(LoftRing ring) {
    ring.center[0] = -ring.center[0];
    ring.axis_a[0] = -ring.axis_a[0];
    ring.axis_b[0] = -ring.axis_b[0];
    return ring;
}

/// \brief The abdomen box's half sizes of `body`.
P3 abdomenHalf(std::span<BodyPart const> body) {
    for (BodyPart const& part : body) {
        if (part.kind == BodyPartKind::k_abdomen) return halfSizes(part.half_extents);
    }
    return {};
}

/// \brief The index in `body` of the right twin of `body[index]` (`index` itself for a centre or
///   right part).
std::size_t rightTwin(std::span<BodyPart const> body, std::size_t index) {
    if (body[index].side != BodySide::k_left) return index;
    for (std::size_t twin = 0; twin < body.size(); ++twin) {
        if (body[twin].kind == body[index].kind && body[twin].side == BodySide::k_right) {
            return twin;
        }
    }
    return index;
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

EntityMeshData buildChevron(ChevronShape const& chevron) {
    P3 const half = toP3(chevron.half);
    if (half.x <= 0.0 || half.y <= 0.0 || half.z <= 0.0 || chevron.height <= 0.0f ||
        chevron.thickness <= 0.0f || !(chevron.lift >= 0.0f) || !(chevron.span > 0.0f) ||
        !(chevron.span < 1.0f) || chevron.facets < 1) {
        return {};
    }
    int const facets = chevron.facets;
    double const end_angle = std::asin(static_cast<double>(chevron.span));
    double const step = end_angle / facets;
    double const sag = 1.0 - std::cos(step / 2.0);
    double const end_x = half.x * std::sin(end_angle);
    double const center_upper = static_cast<double>(chevron.top_y) - chevron.drop;
    double const center_lower = center_upper - chevron.height;
    double const end_lower = static_cast<double>(chevron.top_y) - chevron.height;
    auto const clearance = [&](int k) {
        double gap = 0.0;
        for (int const piece : {k - 1, k}) {
            if (piece < 0 || piece >= facets) continue;
            gap = std::max(gap, sag / std::cos((piece + 0.5) * step));
        }
        return gap;
    };
    auto const corner_at = [&](int k, bool upper, bool outer) {
        double const angle = k * step;
        double const x = half.x * std::sin(angle);
        double const lower_y = center_lower + ((end_lower - center_lower) * x / end_x);
        double const z = (half.z * (std::cos(angle) + clearance(k))) +
                         (upper ? chevron.lift : 0.0f) + (outer ? chevron.thickness : 0.0f);
        return P3{x, lower_y + (upper ? static_cast<double>(chevron.height) : 0.0), z};
    };
    EntityMeshData mesh;
    for (int k = 0; k < facets; ++k) {
        std::array<P3, 8> corner{};
        for (std::size_t bits = 0; bits < corner.size(); ++bits) {
            corner[bits] =
                corner_at(k + static_cast<int>(bits & 1U), (bits & 2U) != 0U, (bits & 4U) != 0U);
        }
        EntityMeshData piece = hexahedronTriangleMesh(corner, chevron.tone);
        for (std::size_t v = k_hexahedron_top_first_vertex;
             v < k_hexahedron_top_first_vertex + k_hexahedron_top_vertices; ++v) {
            piece.vertices[v].tone = static_cast<std::uint32_t>(chevron.lip_tone);
        }
        appendMesh(mesh, piece);
    }
    appendMesh(mesh, mirroredInX(mesh));
    return mesh;
}

EntityMeshData buildSurfaceChevron(SurfaceChevron const& chevron) {
    if (!(chevron.width > 0.0f) || !(chevron.length > 0.0f) || !(chevron.thickness > 0.0f) ||
        !(chevron.lift >= 0.0f) || !(chevron.point_share >= 0.0f) ||
        !(chevron.point_share <= 0.5f)) {
        return {};
    }
    P3 const tip = toP3(chevron.tip);
    P3 const toward = toP3(chevron.toward);
    P3 const normal = toP3(chevron.normal);
    P3 const across = crossP(normal, toward);
    double const length = chevron.length;
    double const point_depth = static_cast<double>(chevron.point_share) * length;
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
            double const y = (at_end ? -point_depth : 0.0) - (leading ? 0.0 : length - point_depth);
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
    RunLayout const run = runLayout(total, length, pitch);
    double const scaled_length = run.scale * length;
    double const scaled_pitch = run.scale * pitch;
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
    for (int i = 0; i < run.count; ++i) {
        double const tip_at = std::min(scaled_length + (i * scaled_pitch), total);
        double const row_radius = mean_radius(ring_at(tip_at - (scaled_length / 2.0)));
        double const seated =
            std::ceil(std::numbers::pi /
                      std::acos(row_radius / (row_radius + static_cast<double>(shape.thickness))));
        int const columns =
            std::max({3,
                      static_cast<int>(std::lround(2.0 * std::numbers::pi * row_radius /
                                                   static_cast<double>(shape.width))),
                      static_cast<int>(seated)});
        std::array<P3, 3> const ring = ring_at(tip_at);
        std::array<P3, 3> const trailing = ring_at(std::max(0.0, tip_at - scaled_length));
        double const width = 2.0 * mean_radius(ring) * std::tan(std::numbers::pi / columns);
        double const shift = i % 2 == 1 ? 0.5 : 0.0;
        for (int j = 0; j < columns; ++j) {
            double const angle = 2.0 * std::numbers::pi * (j + shift) / columns;
            P3 const radial = (ring[1] * std::cos(angle)) + (ring[2] * std::sin(angle));
            P3 const tip = ring[0] + radial;
            P3 const tail =
                trailing[0] + (trailing[1] * std::cos(angle)) + (trailing[2] * std::sin(angle));
            P3 const toward = unitOrZero(tip - tail);
            SurfaceChevron const scale{
                .tip = toFloat3(tip),
                .toward = toFloat3(toward),
                .normal = toFloat3(orthogonalUnit(radial, toward)),
                .width = static_cast<float>(width),
                .length = static_cast<float>(lengthP(tip - tail)),
                .thickness = shape.thickness,
                .lift = i > 0 ? static_cast<float>(k_lap_lift_share * shape.thickness) : 0.0f,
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
    auto const reaches = [&](KeepOutSphere const& sphere, std::array<P3, 4> const& section,
                             double profile_low) {
        P3 const offset = toP3(sphere.center) - start;
        double const along = dotP(offset, axis);
        double const reach = sphere.radius;
        return sectionDistance(section, offset - (axis * along)) < reach &&
               along + reach > profile_low && along - reach < length;
    };
    for (int k = 0; k < shell.facets; ++k) {
        double const theta0 = -half_arc + (2.0 * half_arc * k / shell.facets);
        double const theta1 = -half_arc + (2.0 * half_arc * (k + 1) / shell.facets);
        P3 const out = radial((theta0 + theta1) / 2.0);
        P3 const corner0 = radial(theta0) * radius;
        P3 const corner1 = radial(theta1) * radius;
        P3 const inset = out * -thickness;
        std::array<P3, 4> const facet_section{corner0, corner1, corner1 + inset, corner0 + inset};
        double const facet_low = std::min(profile(theta0), profile(theta1));
        bool const touched = std::ranges::any_of(keep_out, [&](KeepOutSphere const& sphere) {
            return reaches(sphere, facet_section, facet_low);
        });
        int const strips = touched ? k_tube_keep_out_strips : 1;
        for (int strip = 0; strip < strips; ++strip) {
            double const f0 = static_cast<double>(strip) / strips;
            double const f1 = static_cast<double>(strip + 1) / strips;
            P3 const edge0 = corner0 + ((corner1 - corner0) * f0);
            P3 const edge1 = corner0 + ((corner1 - corner0) * f1);
            std::array<P3, 4> const section{edge0, edge1, edge1 + inset, edge0 + inset};
            double const p0 = profile(theta0 + ((theta1 - theta0) * f0));
            double const p1 = profile(theta0 + ((theta1 - theta0) * f1));
            std::vector<std::pair<double, double>> removed;
            for (KeepOutSphere const& sphere : keep_out) {
                P3 const offset = toP3(sphere.center) - start;
                double const along = dotP(offset, axis);
                double const reach = sphere.radius;
                double const apart = sectionDistance(section, offset - (axis * along));
                if (!(apart < reach)) continue;
                double const chord = std::sqrt((reach * reach) - (apart * apart));
                double const low = along - chord;
                double const high = along + chord;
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
                    start + (axis * s0) + edge0, start + (axis * s1) + edge1,
                    start + (axis * e) + edge1, start + (axis * e) + edge0};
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
    }
    return mesh;
}

std::vector<KeepOutSphere> podKeepOuts(suit::SuitType suit, Bone bone) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(bone)];
    std::vector<KeepOutSphere> spheres;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != bone) continue;
        spheres.push_back(
            KeepOutSphere{.center = toFloat3(localPoint(pod.center, joint)),
                          .radius = static_cast<float>(pod.radius.numerical_value_in(mm))});
    }
    return spheres;
}

std::vector<KeepOutSphere> podScaleKeepOuts(suit::SuitType suit, Bone bone) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(bone)];
    std::vector<KeepOutSphere> spheres;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (thrusterBone(pod) != bone) continue;
        double const r = static_cast<double>(pod.radius.numerical_value_in(mm));
        unbound::Vec3<double> const idle = k_thruster_idle_axis;
        P3 const center = localPoint(pod.center, joint) + (P3{idle.x, idle.z, idle.y} * r);
        spheres.push_back(KeepOutSphere{.center = toFloat3(center),
                                        .radius = static_cast<float>(std::numbers::sqrt2 * r)});
    }
    return spheres;
}

float armorOvershoot(suit::SuitType suit, BodyPartKind kind) {
    for (BodyPart const& part : suitCoreBody(suit)) {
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

/// \brief The point at polar angle `polar` from the unit `axis` and azimuth `azimuth` (from
///   `first` toward `second`, the unit pair orthogonal to `axis`) on the sphere of `radius` about
///   `center`.
P3 spherePoint(P3 const& center, double radius, P3 const& axis, P3 const& first, P3 const& second,
               double polar, double azimuth) {
    P3 const around = (first * std::cos(azimuth)) + (second * std::sin(azimuth));
    return center + (((axis * std::cos(polar)) + (around * std::sin(polar))) * radius);
}

}  // namespace

EntityMeshData buildThrusterOrb(float radius) {
    if (!(radius > 0.0f)) return {};
    double const r = radius;
    double const rim_polar = std::acos(k_pod_rim_height_share);
    P3 const up{0.0, 0.0, 1.0};
    P3 const first{1.0, 0.0, 0.0};
    P3 const second{0.0, 1.0, 0.0};
    auto const azimuth = [](int j) { return 2.0 * std::numbers::pi * j / k_pod_segments; };
    EntityMeshData mesh;
    auto const add_vertex = [&](P3 const& p, P3 const& normal, MeshTone tone) {
        mesh.vertices.push_back(EntityVertex{.position = toFloat3(p),
                                             .normal = toFloat3(unitOrZero(normal)),
                                             .tone = static_cast<std::uint32_t>(tone)});
    };
    std::vector<P3> rim;
    for (int ring = 0; ring < k_pod_rings; ++ring) {
        for (int j = 0; j < k_pod_segments; ++j) {
            P3 const p = spherePoint(
                P3{}, r, up, first, second,
                rim_polar + ((std::numbers::pi - rim_polar) * ring / k_pod_rings), azimuth(j));
            if (ring == 0) rim.push_back(p);
            add_vertex(p, p, MeshTone::k_undersuit);
        }
    }
    add_vertex(P3{0.0, 0.0, -r}, P3{0.0, 0.0, -1.0}, MeshTone::k_undersuit);
    auto const ball = [](int ring, int j) {
        return static_cast<std::uint32_t>((ring * k_pod_segments) + (j % k_pod_segments));
    };
    auto const ball_pole = static_cast<std::uint32_t>(k_pod_rings * k_pod_segments);
    std::vector<std::array<std::uint32_t, 3>> triangles;
    for (int ring = 0; ring + 1 < k_pod_rings; ++ring) {
        for (int j = 0; j < k_pod_segments; ++j) {
            triangles.push_back({ball(ring, j), ball(ring + 1, j), ball(ring + 1, j + 1)});
            triangles.push_back({ball(ring, j), ball(ring + 1, j + 1), ball(ring, j + 1)});
        }
    }
    for (int j = 0; j < k_pod_segments; ++j) {
        triangles.push_back({ball(k_pod_rings - 1, j), ball_pole, ball(k_pod_rings - 1, j + 1)});
    }
    P3 const cut_center{0.0, 0.0, k_pod_cut_center_share * r};
    double const cut_radius = k_pod_cut_radius_share * r;
    double const rim_angle =
        std::atan2(k_pod_outlet_radius_share, k_pod_cut_center_share - k_pod_rim_height_share);
    auto const dish_base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (int ring = 0; ring < k_pod_dish_rings; ++ring) {
        for (int j = 0; j < k_pod_segments; ++j) {
            P3 const p =
                ring == 0 ? rim[static_cast<std::size_t>(j)]
                          : spherePoint(cut_center, cut_radius, P3{0.0, 0.0, -1.0}, first, second,
                                        rim_angle * (k_pod_dish_rings - ring) / k_pod_dish_rings,
                                        azimuth(j));
            add_vertex(p, cut_center - p, MeshTone::k_emissive);
        }
    }
    P3 const floor{0.0, 0.0, k_pod_outlet_depth_share * r};
    add_vertex(floor, cut_center - floor, MeshTone::k_emissive);
    auto const dish = [dish_base](int ring, int j) {
        return dish_base +
               static_cast<std::uint32_t>((ring * k_pod_segments) + (j % k_pod_segments));
    };
    auto const dish_floor = static_cast<std::uint32_t>(mesh.vertices.size() - 1);
    for (int ring = 0; ring + 1 < k_pod_dish_rings; ++ring) {
        for (int j = 0; j < k_pod_segments; ++j) {
            triangles.push_back({dish(ring, j), dish(ring + 1, j), dish(ring + 1, j + 1)});
            triangles.push_back({dish(ring, j), dish(ring + 1, j + 1), dish(ring, j + 1)});
        }
    }
    for (int j = 0; j < k_pod_segments; ++j) {
        triangles.push_back(
            {dish(k_pod_dish_rings - 1, j), dish_floor, dish(k_pod_dish_rings - 1, j + 1)});
    }
    for (std::array<std::uint32_t, 3> triangle : triangles) {
        P3 const a = toP3(mesh.vertices[triangle[0]].position);
        P3 const b = toP3(mesh.vertices[triangle[1]].position);
        P3 const c = toP3(mesh.vertices[triangle[2]].position);
        P3 const normal = toP3(mesh.vertices[triangle[0]].normal) +
                          toP3(mesh.vertices[triangle[1]].normal) +
                          toP3(mesh.vertices[triangle[2]].normal);
        if (dotP(crossP(b - a, c - a), normal) < 0.0) std::swap(triangle[1], triangle[2]);
        mesh.indices.insert(mesh.indices.end(), triangle.begin(), triangle.end());
    }
    return mesh;
}

NozzleOutlet thrusterPodOutlet(float radius) {
    return NozzleOutlet{
        .center = {0.0f, 0.0f, static_cast<float>(k_pod_outlet_depth_share * radius)},
        .radius = static_cast<float>(k_pod_outlet_radius_share * radius)};
}

void appendMesh(EntityMeshData& into, EntityMeshData const& mesh) {
    auto const offset = static_cast<std::uint32_t>(into.vertices.size());
    into.vertices.insert(into.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
    into.indices.reserve(into.indices.size() + mesh.indices.size());
    for (std::uint32_t const index : mesh.indices) into.indices.push_back(index + offset);
}

std::vector<LoftRing> undersuitRings(suit::SuitType suit, std::size_t part_index) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    std::size_t const twin = rightTwin(body, part_index);
    BodyPart const& part = body[twin];
    Skeleton const& skeleton = suitSkeleton(suit);
    FrameOffsetMm const joint =
        skeleton.joint[toUnderlying(bodyPartBones(part.kind, part.side).bone)];
    double const waist_y = localPoint(skeleton.joint[toUnderlying(Bone::k_chest)], joint).y;
    std::vector<LoftRing> rings = partRings(part, joint, abdomenHalf(body), waist_y);
    if (twin != part_index) {
        for (LoftRing& ring : rings) ring = mirroredRing(ring);
    }
    return rings;
}

std::array<SuitPartMeshes, k_body_part_max> buildSuitMeshes(suit::SuitType suit) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    Skeleton const& skeleton = suitSkeleton(suit);
    double thigh_radius = 0.0;
    double neck_radius = 0.0;
    double shoulder_x = 0.0;
    double visor_top = 0.0;
    double visor_bottom = 0.0;
    P3 helmet_semi{};
    P3 outer_optic{};
    ArmorLayout const layout = armorLayout(suit);
    FrameOffsetMm const head_joint = skeleton.joint[toUnderlying(Bone::k_head)];
    BodyProportions const& proportions = suitGeometry(suit).body_proportions;
    for (BodyPart const& part : body) {
        if (part.kind == BodyPartKind::k_thigh && part.side == BodySide::k_right) {
            thigh_radius = radiusMm(part);
        }
        if (part.kind == BodyPartKind::k_neck) neck_radius = radiusMm(part);
        if (part.kind == BodyPartKind::k_shoulder_joint && part.side == BodySide::k_right) {
            shoulder_x = std::fabs(static_cast<double>(part.a.right.numerical_value_in(mm)));
        }
        if (part.kind == BodyPartKind::k_head) {
            double const grow = static_cast<double>(
                (proportions.inflation - layout.plate_thickness).numerical_value_in(mm));
            helmet_semi = halfSizes(part.half_extents) + P3{grow, grow, grow};
            std::span<EyeOrb const> const optics = suitHelmetOptics(suit);
            outer_optic =
                localPoint(optics.back().center, head_joint) - localPoint(part.a, head_joint);
            double const band = helmet_semi.y / 4.0;
            double const eye = localPoint(FrameOffsetMm{.right = 0 * mm,
                                                        .forward = part.a.forward,
                                                        .up = proportions.eye_up},
                                          head_joint)
                                   .y -
                               localPoint(part.a, head_joint).y;
            visor_top = eye + band;
            visor_bottom = eye - band;
        }
    }
    PartContext const context{
        .layout = layout,
        .elbow_radius = armorOvershoot(suit, BodyPartKind::k_forearm),
        .thigh_radius = thigh_radius,
        .strap_x = (neck_radius + shoulder_x) / 2.0,
        .shin_overshoot = armorOvershoot(suit, BodyPartKind::k_shin),
        .shin_keep_out = podKeepOuts(suit, Bone::k_right_shin),
        .shin_scale_keep_out = podScaleKeepOuts(suit, Bone::k_right_shin),
        .visor_top = visor_top,
        .visor_bottom = visor_bottom,
        .helmet_semi = helmet_semi,
        .outer_optic = outer_optic,
        .suit = suit,
        .head_joint = P3{mmD(head_joint.right), mmD(head_joint.up), mmD(head_joint.forward)}};
    std::array<SuitPartMeshes, k_body_part_max> meshes{};
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        BodyPart const& part = body[i];
        if (part.side == BodySide::k_left) continue;
        Bone const bone = bodyPartBones(part.kind, part.side).bone;
        meshes[i] =
            partMesh(part, skeleton.joint[toUnderlying(bone)], undersuitRings(suit, i), context);
        if (hasAnatomy(part.kind)) meshes[i].base = buildUndersuitPartMesh(suit, i);
        if (part.kind == BodyPartKind::k_head) meshes[i].base = buildHelmetShellMesh(suit);
    }
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        if (body[i].side != BodySide::k_left) continue;
        SuitPartMeshes const& twin = meshes[rightTwin(body, i)];
        meshes[i] =
            SuitPartMeshes{.base = mirroredInX(twin.base), .armor = mirroredInX(twin.armor)};
    }
    return meshes;
}

}  // namespace unbound::render3d
