/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/suit_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <utility>

#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/boot_form.hpp"
#include "src/unbound/render/core_muscle.hpp"
#include "src/unbound/render/dome_shell_mesh.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/female_form.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "src/unbound/render/merc_armour_mesh.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/rigid_plate.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "src/unbound/render/skin_plane.hpp"
#include "src/unbound/render/spine_foot.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"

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

/// \brief The polar angle of ring `i` of a sphere loft of `bands + 1` rings, from the lower
///   pole: the end rings `k_pole_angle_rad` from the poles, the others evenly between.
double polarAngle(int i, int bands) {
    return k_pole_angle_rad +
           (std::numbers::pi - 2.0 * k_pole_angle_rad) * i / static_cast<double>(bands);
}

/// \brief A smooth `k_undersuit` sphere loft about `center` of `radius`:
///   `bandsOverArc(radius, pi, quality) + 1` rings of `segmentsAround(radius, quality)` points on
///   the sphere.
EntityMeshData sphereMesh(P3 const& center, double radius, render::MeshQuality quality) {
    int const bands = render::bandsOverArc(radius, std::numbers::pi, quality);
    std::vector<LoftRing> rings;
    for (int i = 0; i <= bands; ++i) {
        double const polar = polarAngle(i, bands);
        double const ring_radius = radius * std::sin(polar);
        rings.push_back(makeRing(center + P3{0.0, -radius * std::cos(polar), 0.0},
                                 P3{ring_radius, 0.0, 0.0}, P3{0.0, 0.0, ring_radius}));
    }
    return buildLoft(rings, render::segmentsAround(radius, quality), MeshTone::k_undersuit);
}

/// \brief `raw` made orthogonal to the unit `axis` and unit.
P3 orthogonalUnit(P3 const& raw, P3 const& axis) {
    return unitOrZero(raw - (axis * dotP(raw, axis)));
}

/// \brief How far a lapped piece's upper (trailing) edge stands out past its lower (leading)
///   edge, in layer thicknesses: the lower piece's inner face then clears the upper piece's outer
///   face wherever they lap by at most half a piece (`armorReach`).
constexpr double k_lap_lift_share = 2.0;
/// \brief Points per ring of the faceted boot shell (a multiple of 4: one point on the sole).
constexpr int k_boot_segments = 8;

/// \brief The foot profile's rings in the foot's box (centre `center`, half sizes `half`).
std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> footRings(P3 const& center,
                                                                       P3 const& half) {
    std::array<LoftRing, static_cast<std::size_t>(k_loft_rings)> rings{};
    double const sole = center.y - half.y;
    double const rear = center.z - half.z;
    for (std::size_t i = 0; i < rings.size(); ++i) {
        BootProfileRing const& ring = k_boot_profile[i];
        double const half_height = half.y * ring.depth;
        rings[i] = makeRing(P3{center.x, sole + half_height, rear + 2.0 * half.z * ring.along},
                            P3{half.x * ring.width, 0.0, 0.0}, P3{0.0, half_height, 0.0});
    }
    return rings;
}

/// \brief The foot in its box (centre `center`, half sizes `half`): a faceted `k_primary` boot
///   shell of `k_boot_segments` points per ring through `footRings`.
EntityMeshData footMesh(P3 const& center, P3 const& half) {
    return buildFacetedLoft(footRings(center, half), k_boot_segments, MeshTone::k_primary);
}

/// \brief The foot in its box as `footMesh`, smooth: `loftSegments(footRings, quality)` rounded up
///   to a multiple of `k_boot_segments` points per ring through `footRings`, every vertex `tone`.
///   Every ring point of `footMesh` is then a ring point of this mesh. With `capped` the mesh is a
///   `buildCappedLoft` (flat heel and toe discs with vertices of their own), otherwise a
///   `buildLoft`; the wall vertices are the same in both.
EntityMeshData footSkinMesh(P3 const& center, P3 const& half, render::MeshQuality quality,
                            MeshTone tone, bool capped) {
    auto const rings = footRings(center, half);
    int const fine = loftSegments(rings, quality);
    int const segments = ((fine + k_boot_segments - 1) / k_boot_segments) * k_boot_segments;
    return capped ? buildCappedLoft(rings, segments, tone) : buildLoft(rings, segments, tone);
}

/// \brief Lays the skin of `footSkinMesh`'s `mesh` ring by ring: a vertex of ring point `j` takes
///   `phi = 2 pi j / segments` about its own ring (`segments` the loft's points per ring: its
///   vertices less the two fan centres, over `k_loft_rings`), not the mean of the whole foot, and
///   every vertex the girth of the largest ring, so the scales shrink evenly to toe and heel. The
///   two fan centres keep their ring.
void ringFootSkin(EntityMeshData& mesh) {
    std::size_t const points = mesh.vertices.size() - 2;
    std::size_t const segments = points / static_cast<std::size_t>(k_loft_rings);
    float girth = 0.0f;
    for (std::size_t first = 0; first < points; first += segments) {
        float length = 0.0f;
        for (std::size_t j = 0; j < segments; ++j) {
            auto const& a = mesh.vertices[first + j].position;
            auto const& b = mesh.vertices[first + ((j + 1) % segments)].position;
            length += std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
        }
        girth = std::max(girth, length);
    }
    for (std::size_t v = 0; v < mesh.vertices.size(); ++v) {
        mesh.vertices[v].skin_girth_mm = girth;
        if (v >= points) continue;
        double const phi = 2.0 * std::numbers::pi * static_cast<double>(v % segments) /
                           static_cast<double>(segments);
        mesh.vertices[v].skin_ring = {static_cast<float>(std::cos(phi)),
                                      static_cast<float>(std::sin(phi))};
    }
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

/// \brief The shin chevrons reach `L / k_shin_overshoot_divisor` above the knee.
constexpr double k_shin_overshoot_divisor = 6.0;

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
/// \brief The spine chevrons of a `k_scale_plates` ridge: their count and their span as a share of
///   the ridge's half width; the stack's length is `k_spine_ridge_inset_share` of the ridge's
///   height.
constexpr int k_spine_chevrons = 3;
constexpr double k_spine_chevron_span = 0.8;
/// \brief A pauldron chevron's point drops below its ends by this share of its height.
constexpr double k_pauldron_drop_height_share = 0.5;
/// \brief The pauldron's half extent along its cap frame (toward the neck and away from it), as a
///   share of the shoulder joint's radius.
constexpr double k_pauldron_half_y_share = 3.0 / 5.0;
/// \brief How far below the cap's top its cascade starts, in plate thicknesses: so the top
///   chevron's ends stay above the shoulder rather than reaching in toward the neck.
constexpr double k_pauldron_top_inset_share = 2.0;
/// \brief The half arc (rad) the pauldron wraps about the shoulder, front and back of its facing:
///   from the front it covers the shoulder's top and front.
constexpr double k_pauldron_half_arc = 0.4 * std::numbers::pi;

/// \brief The plate thickness of `layout` in mm.
double thicknessMm(ArmorLayout const& layout) {
    return static_cast<double>(layout.plate_thickness.numerical_value_in(mm));
}

/// \brief How far (mm) the `k_scale_plates` spine ridge's rear stands forward of the pack's rear
///   plane where the chevrons lie (`spineRidgeRearMm`'s inset, which returns to the plane below
///   them): the reach of a lapped cast layer with `layout.abdomen_chevrons > 0`, so a chevron stack
///   on it ends on that plane; else 0.
double spineRidgeInsetMm(ArmorLayout const& layout) {
    return layout.abdomen_chevrons > 0
               ? static_cast<double>(k_plate_seat_gap.numerical_value_in(mm)) +
                     (3.0 * thicknessMm(layout))
               : 0.0;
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

/// \brief How far (mm) in front of a torso part a front cast starts; a cast reaches twice that.
constexpr double k_cast_distance_mm = 1000.0;
/// \brief The breastplate's grid.
constexpr int k_breastplate_rows = 6;
constexpr int k_breastplate_cols = 7;
/// \brief The share of the chest's half width the breastplate covers on each side: it wraps onto
///   the chest's side roundings.
constexpr double k_breastplate_span = 0.85;
/// \brief How tall (mm) a chevron plate's glowing lip band is: its row 0 to row 1 on the outer
///   face, thin, yet an unbroken line at 3 m at 720p.
constexpr double k_chevron_lip_band_mm = 6.0;
/// \brief A lit chevron's bevel rise for plate thickness `thickness`: `k_chevron_lip_rise_mm`, at
///   most half the plate, so the top edge keeps a real thickness on any suit.
double chevronLipRise(double thickness) {
    return std::min(static_cast<double>(k_chevron_lip_rise_mm), thickness / 2.0);
}
/// \brief A MERC chest shell: its rows from and to these shares of the chest's half height, its
///   columns across this share of the half width at the row's height.
constexpr double k_chest_shell_top_share = 0.55;
constexpr double k_chest_shell_bottom_share = -0.35;
constexpr double k_chest_shell_span = 0.6;
/// \brief DEEP's chest shell, one curved chevron: its grid (rows down the chest, columns across),
///   its half reach as a share of the half width at the row's height (scale plates show at its
///   edges), and its point's lower edge as a share of the chest's half height.
constexpr int k_deep_chest_shell_rows = 5;
constexpr int k_deep_chest_shell_cols = 9;
constexpr double k_deep_chest_shell_span = 0.9;
constexpr double k_deep_chest_shell_point_share = -0.85;
/// \brief The fixed-point steps that solve a chest shell point's cast (converged on the rounding).
constexpr int k_chest_shell_seat_steps = 6;
/// \brief The most of a shell's shortest grid chord its rim band may take, below
///   `buildShellPlate`'s half.
constexpr double k_shell_rim_chord_share = 0.45;
/// \brief The most of a shell's shortest column chord its side band may take.
constexpr double k_shell_side_rim_chord_share = 0.85;
/// \brief `shape` with a shell's glow: the whole outline a bevelled lit rim of `band` (at most
///   `k_shell_rim_chord_share` of the shortest grid chord), turning over the edge into a lit band
///   on the inner face, the rest of the inner face an ember. With `side_band > 0` the first and
///   last columns' rim has that width (at most `k_shell_side_rim_chord_share` of the shortest
///   chord between columns) and `band` is capped by the chords between rows alone.
ShellPlateShape glowing(ShellPlateShape shape, float band = k_shell_rim_band_mm,
                        float side_band = 0.0f) {
    shape.underside_tone = MeshTone::k_ember;
    shape.lip_tone = MeshTone::k_emissive;
    double shortest = std::numeric_limits<double>::infinity();
    double shortest_column = shortest;
    auto const point = [&](int i, int j) { return toP3(shape.inner[(i * shape.cols) + j]); };
    for (int i = 0; i < shape.rows; ++i) {
        for (int j = 0; j < shape.cols; ++j) {
            if (i + 1 < shape.rows)
                shortest = std::min(shortest, lengthP(point(i + 1, j) - point(i, j)));
            if (j + 1 < shape.cols)
                shortest_column = std::min(shortest_column, lengthP(point(i, j + 1) - point(i, j)));
        }
    }
    if (side_band > 0.0f) {
        shape.rim_side_band_mm = static_cast<float>(std::min(
            static_cast<double>(side_band), k_shell_side_rim_chord_share * shortest_column));
    } else {
        shortest = std::min(shortest, shortest_column);
    }
    shape.rim_band_mm =
        static_cast<float>(std::min(static_cast<double>(band), k_shell_rim_chord_share * shortest));
    shape.lip_edge_thickness =
        static_cast<float>(static_cast<double>(shape.thickness) -
                           chevronLipRise(static_cast<double>(shape.thickness)));
    return shape;
}

/// \brief The core parts a torso plate is cast onto, and the rest joint of the bone whose frame the
///   plate is built in; with `seat_of` the seat form of that suit and `gender` is part of the cast
///   surface (male: `seatFormOutsideMm`, female: `femaleSeatOutsideMm`), with `hip_join` filled
///   out toward the hip balls (half of `seatJoinOutsideMm` or `femaleSeatJoinOutsideMm`, a bound a
///   cast may take); with `bust_of` both breasts of that suit's female body are smoothly joined to
///   the parts (`bustForm`, `bustBlendMm`).
struct CastFrame {
    std::span<BodyPart const> parts;
    FrameOffsetMm joint;
    std::optional<suit::SuitType> seat_of = std::nullopt;
    bool hip_join = false;
    Gender gender = Gender::k_male;
    std::optional<suit::SuitType> bust_of = std::nullopt;
};

/// \brief The smooth minimum `min(x, y) - max(k - |x - y|, 0)^2 / (4k)`.
/// \pre `k > 0`.
double smoothMin(double x, double y, double k) {
    double const reach = std::max(k - std::fabs(x - y), 0.0);
    return std::min(x, y) - (reach * reach / (4.0 * k));
}

/// \brief The seat of `frame.seat_of` at body-frame point `p` (right, forward, up): the male seat
///   form or the female seat by `frame.gender`, with `hip_join` half of the form filled out toward
///   the hip balls.
/// \pre `frame.seat_of` set.
double frameSeatOutsideMm(CastFrame const& frame, std::array<double, 3> const& p) {
    suit::SuitType const suit = *frame.seat_of;
    if (frame.gender == Gender::k_female) {
        return frame.hip_join ? 0.5 * femaleSeatJoinOutsideMm(suit, p[0], p[1], p[2])
                              : femaleSeatOutsideMm(suit, p[0], p[1], p[2]);
    }
    return frame.hip_join ? 0.5 * seatJoinOutsideMm(suit, p[0], p[1], p[2])
                          : seatFormOutsideMm(suit, p[0], p[1], p[2]);
}

/// \brief How far body-frame point `p` (right, forward, up) lies outside `frame`'s cast surface:
///   the parts' union; with `bust_of` smoothly joined with both breasts; then, with `seat_of`,
///   united with the frame's seat (`frameSeatOutsideMm`).
double frameOutsideMm(CastFrame const& frame, std::array<double, 3> const& p) {
    double outside = std::numeric_limits<double>::infinity();
    for (BodyPart const& part : frame.parts) {
        outside = std::min(outside, bodyPartOutsideMm(part, p[0], p[1], p[2]));
    }
    if (frame.bust_of.has_value()) {
        outside = smoothMin(outside, eggFormOutsideMm(bustForm(*frame.bust_of), p[0], p[1], p[2]),
                            bustBlendMm(*frame.bust_of));
    }
    if (frame.seat_of.has_value()) outside = std::min(outside, frameSeatOutsideMm(frame, p));
    return outside;
}

/// \brief One grid point of a torso plate: its inner point and the surface normal there, in the
///   bone frame.
struct SeatedPoint {
    P3 point;
    P3 normal;
};

/// \brief The cast of `frame`'s parts, from `origin` along the unit `direction` (both in the bone
///   frame's mesh axes), moved `offset` along the hit's normal, in the bone frame; nothing on a
///   miss. The cast surface is the parts' union; with `bust_of` smoothly joined with both breasts;
///   then, with `seat_of`, united with the frame's seat (`frameSeatOutsideMm`).
std::optional<SeatedPoint> seat(CastFrame const& frame, P3 const& origin, P3 const& direction,
                                double offset) {
    double const jr = mmD(frame.joint.right);
    double const jf = mmD(frame.joint.forward);
    double const ju = mmD(frame.joint.up);
    std::array<double, 3> const from{origin.x + jr, origin.z + jf, origin.y + ju};
    std::array<double, 3> const along{direction.x, direction.z, direction.y};
    auto const with_forms = [&](std::array<double, 3> const& p) {
        return frameOutsideMm(frame, p);
    };
    std::optional<SurfaceHit> const hit =
        frame.seat_of.has_value() || frame.bust_of.has_value()
            ? surfaceHit(with_forms, from, along, 2.0 * k_cast_distance_mm)
            : surfaceHit(frame.parts, from, along, 2.0 * k_cast_distance_mm);
    if (!hit.has_value()) return std::nullopt;
    P3 const normal{hit->normal[0], hit->normal[2], hit->normal[1]};
    P3 const point{hit->point[0] - jr, hit->point[2] - ju, hit->point[1] - jf};
    return SeatedPoint{.point = point + (normal * offset), .normal = normal};
}

/// \brief A single-layer `buildShellPlate` of `rows` x `cols` grid points `points` (row-major) of
///   plate thickness `thickness`, every vertex `k_primary` but the row-0 lip (`lip_tone`): without
///   `lip_edge_thickness` the row-0 edge face; with it the plate tapers to that thickness at row 0
///   and the lip is row 0's outer face. Empty when a cast missed (a point is absent).
EntityMeshData seatedPlate(std::vector<std::optional<SeatedPoint>> const& points, int rows,
                           int cols, double thickness, MeshTone lip_tone,
                           std::optional<float> lip_edge_thickness) {
    ShellPlateShape shape{
        .rows = rows,
        .cols = cols,
        .thickness = static_cast<float>(thickness),
        .layer_gap = 0.0f,
        .inset = k_shell_outer_inset,
        .standoff = 0.0f,
        .standoff_half = 1.0f,
        .tone = MeshTone::k_primary,
        .standoff_tone = MeshTone::k_undersuit,
        .double_layer = false,
        .lip_tone = lip_tone,
        .lip_edge_thickness = lip_edge_thickness,
    };
    for (std::optional<SeatedPoint> const& point : points) {
        if (!point.has_value()) return {};
        shape.inner.push_back(toFloat3(point->point));
        shape.normal.push_back(toFloat3(point->normal));
    }
    return buildShellPlate(shape);
}

/// \brief A torso box part's sizes in its bone frame: centre, top half sizes, bottom half width,
///   rounding.
struct TorsoBox {
    P3 center;
    P3 half;
    double bottom_half_x = 0.0;
    double rounding = 0.0;
};

/// \brief The half width of `box` at height `y` relative to its centre: linear from the bottom
///   face's to the top face's.
double halfWidthAt(TorsoBox const& box, double y) {
    return box.bottom_half_x +
           ((box.half.x - box.bottom_half_x) * (y + box.half.y) / (2.0 * box.half.y));
}

/// \brief `part`'s `TorsoBox` in the frame of the rest joint `joint`.
TorsoBox torsoBox(BodyPart const& part, FrameOffsetMm joint) {
    P3 const half = halfSizes(part.half_extents);
    double const bottom = mmD(part.taper_bottom_half_right);
    return TorsoBox{.center = localPoint(part.a, joint),
                    .half = half,
                    .bottom_half_x = bottom > 0.0 ? bottom : half.x,
                    .rounding = mmD(part.rounding)};
}

/// \brief The front cast onto `frame` at `(x, y)` relative to `box`'s centre, moved `offset` out.
std::optional<SeatedPoint> frontSeat(CastFrame const& frame, TorsoBox const& box, double x,
                                     double y, double offset) {
    return seat(frame, box.center + P3{x, y, k_cast_distance_mm}, P3{0.0, 0.0, -1.0}, offset);
}

/// \brief The breastplate on `box`: `k_breastplate_rows` x `k_breastplate_cols`, row `i` (0 the
///   top) from `hy - rounding / 4` down to `-hy + rounding`, columns across
///   `k_breastplate_span` of the half width at the row's height, offset `k_plate_seat_gap`.
EntityMeshData breastplate(CastFrame const& frame, TorsoBox const& box, double thickness) {
    double const top = box.half.y - (box.rounding / 4.0);
    double const bottom = -box.half.y + box.rounding;
    std::vector<std::optional<SeatedPoint>> points;
    for (int i = 0; i < k_breastplate_rows; ++i) {
        double const y = top - ((top - bottom) * i / (k_breastplate_rows - 1));
        double const reach = k_breastplate_span * halfWidthAt(box, y);
        for (int j = 0; j < k_breastplate_cols; ++j) {
            double const x = (-1.0 + (2.0 * j / (k_breastplate_cols - 1))) * reach;
            points.push_back(frontSeat(frame, box, x, y, mmD(k_plate_seat_gap)));
        }
    }
    return seatedPlate(points, k_breastplate_rows, k_breastplate_cols, thickness,
                       MeshTone::k_primary, std::nullopt);
}

/// \brief One seated chevron plate of `height` (row 0 to its lower edge), three rows of `2K + 1`
///   columns: grid point `(row, j)` is `seat_at(j, drop, offset)` with row 0 (the top edge) at
///   drop 0 and offset `base + k_lap_lift_share thickness`, row 1 at drop `band = min(
///   k_chevron_lip_band_mm, height / 3)` and the offset interpolated linearly toward row 2, row 2
///   (the lower edge) at drop `height` and offset `base`; with `lit` the plate is `r =
///   chevronLipRise(thickness)` thinner at row 0 and the lip (row 0's outer face) is `k_emissive`,
///   else every vertex `k_primary` and the thickness whole; without `lifted` a lift of `r` when
///   `lit`, else every row at offset `base` (a plate lapping nothing: its top outer corner flush
///   with a plate butted above at `base`, its lit slant proud). Empty when a cast missed.
template <typename SeatAt>
EntityMeshData seatedChevron(SeatAt seat_at, double height, double thickness, double base, bool lit,
                             bool lifted = true) {
    double const band = std::min(k_chevron_lip_band_mm, height / 3.0);
    double const lip_rise = chevronLipRise(thickness);
    double const lift = lifted ? k_lap_lift_share * thickness : (lit ? lip_rise : 0.0);
    std::array<double, 3> const row_drop{0.0, band, height};
    int const columns = (2 * k_chevron_facets) + 1;
    std::vector<std::optional<SeatedPoint>> points;
    for (double const drop : row_drop) {
        double const offset = base + (lift * (1.0 - (drop / height)));
        for (int j = 0; j < columns; ++j) points.push_back(seat_at(j, drop, offset));
    }
    return seatedPlate(
        points, static_cast<int>(row_drop.size()), columns, thickness,
        lit ? MeshTone::k_emissive : MeshTone::k_primary,
        lit ? std::optional<float>{static_cast<float>(thickness - lip_rise)} : std::nullopt);
}

/// \brief Chevron `k` of a cascade on a torso box: its ends' height `ends_y` (relative to the
///   box's centre), wing reach `reach`, point drop `drop`, height and the cascade's pitch.
struct CascadeChevron {
    double ends_y = 0.0;
    double reach = 0.0;
    double drop = 0.0;
    double height = 0.0;
    double pitch = 0.0;
};

/// \brief Chevron `k` of the `seatedCascade` of `count` chevrons on `box` from `top` to `bottom`
///   with `overlap` and spans `span_of` (as `seatedCascade` places it).
template <typename SpanOf>
CascadeChevron cascadeChevron(TorsoBox const& box, double top, double bottom, int count,
                              double overlap, SpanOf span_of, int k) {
    double const taper = (box.half.x - box.bottom_half_x) / (2.0 * box.half.y);
    double const last_drop_share = k_chevron_drop_slope * span_of(count - 1);
    double const pitch = (top - bottom - (last_drop_share * halfWidthAt(box, top))) /
                         (count + overlap - (last_drop_share * taper * (count - 1)));
    double const ends_y = top - (k * pitch);
    double const reach = span_of(k) * halfWidthAt(box, ends_y);
    return CascadeChevron{.ends_y = ends_y,
                          .reach = reach,
                          .drop = k_chevron_drop_slope * reach,
                          .height = pitch * (1.0 + overlap),
                          .pitch = pitch};
}

/// \brief A cascade of `count` chevron plates down the front of `box`: the first one's ends at
///   `top`, the last one's lower edge at its point at `bottom` (relative to the centre), chevron
///   `k` of span `span_of(k)` (a share of the half width) with its point `k_chevron_drop_slope *
///   span * hx(y_e)` below its ends (`hx(y_e)` the half width at its ends' height), lapping the
///   next by `overlap` of the pitch; each a `seatedChevron` of front casts on base offset `base`,
///   lit for `k > 0`, and for `k = 0` too when `first_lit`; every chevron lifted `2 t` but the
///   first when `first_flat`, which takes `seatedChevron`'s unlifted form: lifted only by the bevel
///   rise when lit (row 0 at `base + r`), all its rows at `base` when unlit.
template <typename SpanOf>
EntityMeshData seatedCascade(CastFrame const& frame, TorsoBox const& box, double top, double bottom,
                             int count, double overlap, double thickness, double base,
                             SpanOf span_of, bool first_lit = false, bool first_flat = false) {
    EntityMeshData mesh;
    if (count <= 0) return mesh;
    for (int k = 0; k < count; ++k) {
        CascadeChevron const c = cascadeChevron(box, top, bottom, count, overlap, span_of, k);
        auto const seat_at = [&](int j, double row_drop, double offset) {
            double const share = static_cast<double>(j - k_chevron_facets) / k_chevron_facets;
            double const edge_y = c.ends_y - (c.drop * (1.0 - std::fabs(share)));
            return frontSeat(frame, box, share * c.reach, edge_y - row_drop, offset);
        };
        appendMesh(mesh, seatedChevron(seat_at, c.height, thickness, base, first_lit || k > 0,
                                       !first_flat || k > 0));
    }
    return mesh;
}

/// \brief The `k_spine_chevrons` chevrons down the rear of `suit`'s spine ridge with rear inset
///   `inset`, in the frame of the chest bone's rest joint `chest_joint`. The stack is a cascade on
///   the ridge's outline as a `TorsoBox`, seated by `spineRidgeRearSeat` at base offset
///   `k_plate_seat_gap`, lit for `k > 0`. Its top is the lower of two heights:
///   `spineRidgeWholeSectionTopMm`, and `k_spine_chevron_socket_gap_mm` below the bottom
///   (`low[2]`) of the lowest box of `tubeRootSockets(suit, inset)`. The first keeps it clear of
///   the socket's boss and of the crown; the second, on a suit with a tube-root socket, hangs the
///   stack at least that gap under the socket. Columns run from `+x`, so the plate faces `-z`.
EntityMeshData spineChevrons(suit::SuitType suit, ArmorLayout const& layout,
                             FrameOffsetMm chest_joint, double inset) {
    BodyLandmarks const landmarks = bodyLandmarks(suitGeometry(suit).body_proportions);
    double const ridge_top = mmD(landmarks.backpack_top);
    double const ridge_floor = mmD(suitGeometry(suit).stow_floor_up);
    double const half_height = (ridge_top - ridge_floor) / 2.0;
    double const center_up = (ridge_top + ridge_floor) / 2.0;
    double const top_half_x = spineRidgeHalfWidthMm(suit, ridge_top);
    double const thickness = thicknessMm(layout);
    TorsoBox const box{.center = P3{0.0, center_up, 0.0},
                       .half = P3{top_half_x, half_height, 0.0},
                       .bottom_half_x = top_half_x / 2.0,
                       .rounding = 0.0};
    double top = spineRidgeWholeSectionTopMm(suit) - center_up;
    for (TubeRootSocket const& socket : tubeRootSockets(suit, inset)) {
        top = std::min(top, socket.low[2] - k_spine_chevron_socket_gap_mm - center_up);
    }
    double const bottom = half_height - (k_spine_ridge_inset_share * 2.0 * half_height);
    double const overlap = layout.chevron_overlap_percent / 100.0;
    auto const span_of = [](int) { return k_spine_chevron_span; };
    P3 const joint{mmD(chest_joint.right), mmD(chest_joint.up), mmD(chest_joint.forward)};
    EntityMeshData mesh;
    for (int k = 0; k < k_spine_chevrons; ++k) {
        CascadeChevron const c =
            cascadeChevron(box, top, bottom, k_spine_chevrons, overlap, span_of, k);
        auto const seat_at = [&](int j, double row_drop,
                                 double offset) -> std::optional<SeatedPoint> {
            double const share = static_cast<double>(k_chevron_facets - j) / k_chevron_facets;
            double const edge_y = c.ends_y - (c.drop * (1.0 - std::fabs(share)));
            std::optional<SpineRidgeSeat> const hit =
                spineRidgeRearSeat(suit, share * c.reach, center_up + edge_y - row_drop, inset);
            if (!hit.has_value()) return std::nullopt;
            P3 const normal{hit->normal[0], hit->normal[2], hit->normal[1]};
            P3 const point{hit->point[0], hit->point[2], hit->point[1]};
            return SeatedPoint{.point = point + (joint * -1.0) + (normal * offset),
                               .normal = normal};
        };
        appendMesh(mesh, seatedChevron(seat_at, c.height, thickness, mmD(k_plate_seat_gap), k > 0));
    }
    return mesh;
}

/// \brief The inner point of DEEP's chest shell at `(x, y)` relative to `box`'s centre: a front
/// cast
///   at the height `y` clamped below the chest's top rounding, its `x` solved so the point moved
///   `offset` along the hit's normal lands at `x`, then placed at `y` with that normal. So the
///   plate follows the chest's curve across and no grid point falls over the top corner.
std::optional<SeatedPoint> chestShellSeat(CastFrame const& frame, TorsoBox const& box, double x,
                                          double y, double offset) {
    double const cast_y = std::min(y, box.half.y - box.rounding);
    double cast_x = x;
    std::optional<SeatedPoint> seated;
    for (int k = 0; k < k_chest_shell_seat_steps; ++k) {
        seated = frontSeat(frame, box, cast_x, cast_y, offset);
        if (!seated.has_value()) return std::nullopt;
        cast_x += x - (seated->point.x - box.center.x);
    }
    seated->point.x = box.center.x + x;
    seated->point.y = box.center.y + y;
    return seated;
}

/// \brief DEEP's chest shell on `box`, one curved chevron: `k_deep_chest_shell_rows` x
///   `k_deep_chest_shell_cols`, with the reach `R(y) = k_deep_chest_shell_span hx(y)`, the ends'
///   height `y_e = hy - rounding / 4`, the drop `D = k_chevron_drop_slope R(y_e)` and at column `j`
///   of half count `K`, `c = |j - K| / K`: rows even from `top(c) = y_e - D (1 - c)` down to
///   `bottom(c) = k_deep_chest_shell_point_share hy + D c`, `x = (-1 + j / K) R(y)`, placed by
///   `chestShellSeat`; offset
///   `k_plate_seat_gap + 4 t + k_shell_gap`, two `k_chest_shell_layer` layers on `k_undersuit`
///   standoffs `3 t + k_shell_gap` long, glowing. Empty when a cast misses.
EntityMeshData chestShell(CastFrame const& frame, TorsoBox const& box, double thickness) {
    int const half_cols = (k_deep_chest_shell_cols - 1) / 2;
    double const y_ends = box.half.y - (box.rounding / 4.0);
    double const drop = k_chevron_drop_slope * k_deep_chest_shell_span * halfWidthAt(box, y_ends);
    double const point = k_deep_chest_shell_point_share * box.half.y;
    double const offset = mmD(k_plate_seat_gap) + (4.0 * thickness) + mmD(k_shell_gap);
    ShellPlateShape shape{
        .rows = k_deep_chest_shell_rows,
        .cols = k_deep_chest_shell_cols,
        .thickness = static_cast<float>(mmD(k_chest_shell_layer)),
        .layer_gap = static_cast<float>(mmD(k_shell_layer_gap)),
        .inset = k_shell_outer_inset,
        .standoff = static_cast<float>((3.0 * thickness) + mmD(k_shell_gap)),
        .standoff_half = static_cast<float>(k_shell_standoff_half_share * thickness),
        .tone = MeshTone::k_primary,
        .standoff_tone = MeshTone::k_undersuit,
    };
    for (int i = 0; i < k_deep_chest_shell_rows; ++i) {
        for (int j = 0; j < k_deep_chest_shell_cols; ++j) {
            double const c = static_cast<double>(std::abs(j - half_cols)) / half_cols;
            double const top = y_ends - (drop * (1.0 - c));
            double const bottom = point + (drop * c);
            double const y = top - ((top - bottom) * i / (k_deep_chest_shell_rows - 1));
            double const reach = k_deep_chest_shell_span * halfWidthAt(box, y);
            double const x = (-1.0 + (static_cast<double>(j) / half_cols)) * reach;
            std::optional<SeatedPoint> const seated = chestShellSeat(frame, box, x, y, offset);
            if (!seated.has_value()) return {};
            shape.inner.push_back(toFloat3(seated->point));
            shape.normal.push_back(toFloat3(seated->normal));
        }
    }
    return buildShellPlate(glowing(std::move(shape)));
}

}  // namespace

EntityMeshData chestArmour(BodyPart const& part, FrameOffsetMm joint, ArmorLayout const& layout) {
    double const thickness = thicknessMm(layout);
    std::array<BodyPart, 1> const parts{part};
    CastFrame const frame{.parts = parts, .joint = joint};
    TorsoBox const box = torsoBox(part, joint);
    EntityMeshData mesh = breastplate(frame, box, thickness);
    int const count = layout.chest_chevrons;
    appendMesh(mesh, seatedCascade(
                         frame, box, box.half.y - thickness, -box.half.y + (3.0 * thickness), count,
                         layout.chevron_overlap_percent / 100.0, thickness,
                         mmD(k_plate_seat_gap) + thickness, [&](int k) {
                             return k_breastplate_span * torsoChevronSpan(layout, true, k, count);
                         }));
    if (layout.chest_shell) appendMesh(mesh, chestShell(frame, box, thickness));
    return mesh;
}

namespace {

/// \brief The female DEEP breastplate's rows across each breast: `2 k_deep_female_arc_steps + 1`
///   of them, `k_deep_female_arc_step` (rad) apart on the breast's arc, and as many columns.
constexpr int k_deep_female_arc_steps = 3;
constexpr double k_deep_female_arc_step = 22.0 * std::numbers::pi / 180.0;
/// \brief The female DEEP breastplate's grid: the rows (the top, the end of the top rounding, the
///   row above the bust, the bust rows, the floor) and the columns of its right half (the midline,
///   the bust columns, the edge).
constexpr int k_deep_female_breast_rows = (2 * k_deep_female_arc_steps) + 5;
constexpr int k_deep_female_breast_half_cols = (2 * k_deep_female_arc_steps) + 3;
static_assert(k_deep_female_breastplate_vertices ==
              2 * ((12 * (k_deep_female_breast_rows - 1) * (k_deep_female_breast_half_cols - 1)) +
                   (6 *
                    ((2 * (k_deep_female_breast_half_cols - 1)) + k_deep_female_breast_rows - 1))));
/// \brief The female DEEP breastplate's floor row, at least this share of the chest's rounding
///   above its bottom face.
constexpr double k_deep_female_floor_rounding_share = 0.2;
/// \brief The largest step (mm) in drop between a female DEEP chest chevron's grid rows below its
///   lip band, and the columns of its right half (the point's column first).
constexpr double k_deep_female_chevron_row_gap_mm = 20.0;
constexpr int k_deep_female_chevron_half_cols = (2 * k_chevron_facets) + 1;
/// \brief DEEP's chest shell over the female chest: its grid, `chestShell`'s refined once.
constexpr int k_deep_female_chest_shell_rows = (2 * k_deep_chest_shell_rows) - 1;
constexpr int k_deep_female_chest_shell_cols = (2 * k_deep_chest_shell_cols) - 1;
static_assert(k_deep_female_chest_shell_vertices ==
              (36 * (k_deep_female_chest_shell_rows + 1) * (k_deep_female_chest_shell_cols + 1)) +
                  (36 * (k_deep_female_chest_shell_rows - 1) *
                   (k_deep_female_chest_shell_cols - 1)) +
                  144);
/// \brief The female chest shell's lower edge rises toward its ends by this share of the male
///   shell's point drop: a shallow point under both breasts.
constexpr double k_deep_female_shell_bottom_drop_share = 1.0 / 3.0;
/// \brief A female chest shell vertex is lit with the surface's normal when its own lies within
///   this cosine of it (the layers' faces and the rim's slants, not the side faces).
constexpr double k_deep_female_shell_smooth_cos = 0.8;

/// \brief One grid point of a `mirroredPlate`: its inner and its outer corner and the normal its
///   outer corner is lit with, in the bone frame.
struct PlatePoint {
    P3 inner;
    P3 outer;
    P3 normal;
};

/// \brief A draped plate that is mirror-symmetric across `x = 0`, triangle by triangle. `points`
///   is the right half's grid of `rows` x `cols` points (row-major, column 0 on the plane `x =
///   0`); the left half is the right half's mesh mirrored (`mirroredInX`), and follows it. With
///   `lip_tone` the outer face of every row-0 cell has that tone.
/// \pre `rows >= 2`, `cols >= 2`, `points.size() == rows * cols`; the grid runs as a torso
///   plate's does: at every point, (the next column's point minus it) cross (the next row's point
///   minus it) points from the outer corners toward the inner ones.
/// \detail Cells row by row; per cell its inner face, its outer face, then a side face on each of
///   its edges that lies on the half's outline (row 0, the last column, the last row; none on the
///   plane `x = 0`, where the halves meet, and none between cells). Each face is two triangles of
///   their own vertices (`buildFacetedSolid`), every vertex `k_primary` but the lip's: `12 (rows
///   - 1)(cols - 1) + 6 (2 (cols - 1) + rows - 1)` vertices per half. The winding follows the
///   grid's order alone (never the cell's shape), so every edge of the two halves together is
///   shared by exactly two triangles that run along it in opposite directions: one closed plate,
///   however far a cell bends. The inner and the outer face of a cell split on the same diagonal,
///   the one that makes the outer face a ridge (the diagonal whose midpoint stands further out
///   along the corners' summed normals), so a curved plate folds outward everywhere; a side face
///   splits from its first inner corner. Every vertex of an outer face carries its grid point's
///   normal, so the plate's face is lit as one smooth sheet like a flat plate's, not as facets;
///   every other face keeps its flat normal, so the plate's edges stay hard. Empty when a point
///   is absent (a cast missed).
EntityMeshData mirroredPlate(std::vector<std::optional<PlatePoint>> const& points, int rows,
                             int cols, std::optional<MeshTone> lip_tone) {
    for (std::optional<PlatePoint> const& point : points) {
        if (!point.has_value()) return {};
    }
    auto const at = [&](int i, int j) -> PlatePoint const& {
        return *points[(static_cast<std::size_t>(i) * static_cast<std::size_t>(cols)) +
                       static_cast<std::size_t>(j)];
    };
    struct Corner {
        P3 position;
        P3 normal;
    };
    std::vector<FacetedFace> faces;
    std::vector<std::optional<std::array<P3, 3>>> smooth;
    auto const add = [&](Corner const& a, Corner const& b, Corner const& c, MeshTone tone,
                         bool rounded) {
        faces.push_back(FacetedFace{
            .corners = {toFloat3(a.position), toFloat3(b.position), toFloat3(c.position)},
            .tone = tone});
        smooth.push_back(rounded ? std::optional<std::array<P3, 3>>{{a.normal, b.normal, c.normal}}
                                 : std::nullopt);
    };
    auto const quad = [&](std::array<Corner, 4> const& q, bool first_diagonal, MeshTone tone,
                          bool rounded) {
        if (first_diagonal) {
            add(q[0], q[1], q[2], tone, rounded);
            add(q[0], q[2], q[3], tone, rounded);
        } else {
            add(q[0], q[1], q[3], tone, rounded);
            add(q[1], q[2], q[3], tone, rounded);
        }
    };
    for (int i = 0; i + 1 < rows; ++i) {
        for (int j = 0; j + 1 < cols; ++j) {
            std::array<PlatePoint const*, 4> const ring{&at(i, j), &at(i, j + 1), &at(i + 1, j + 1),
                                                        &at(i + 1, j)};
            std::array<Corner, 4> inner{};
            std::array<Corner, 4> outer{};
            P3 out{};
            for (std::size_t k = 0; k < ring.size(); ++k) {
                inner[k] = {.position = ring[k]->inner, .normal = ring[k]->normal};
                outer[k] = {.position = ring[k]->outer, .normal = ring[k]->normal};
                out = out + ring[k]->normal;
            }
            bool const ridge = dotP(((outer[0].position + outer[2].position) * 0.5) -
                                        ((outer[1].position + outer[3].position) * 0.5),
                                    out) >= 0.0;
            quad(inner, ridge, MeshTone::k_primary, false);
            quad({outer[0], outer[3], outer[2], outer[1]}, ridge,
                 lip_tone.has_value() && i == 0 ? *lip_tone : MeshTone::k_primary, true);
            std::array<bool, 4> const on_outline{i == 0, j + 2 == cols, i + 2 == rows, false};
            for (std::size_t k = 0; k < ring.size(); ++k) {
                if (!on_outline[k]) continue;
                std::size_t const next = (k + 1) % ring.size();
                quad({inner[k], outer[k], outer[next], inner[next]}, true, MeshTone::k_primary,
                     false);
            }
        }
    }
    EntityMeshData mesh = buildFacetedSolid(faces);
    for (std::size_t f = 0; f < smooth.size(); ++f) {
        if (!smooth[f].has_value()) continue;
        for (std::size_t k = 0; k < 3; ++k) {
            mesh.vertices[(3 * f) + k].normal = toFloat3((*smooth[f])[k]);
        }
    }
    appendMesh(mesh, mirroredInX(mesh));
    return mesh;
}

/// \brief How far the bone-frame point `p` lies outside `frame`'s cast surface (`frameOutsideMm`).
double frameOutsideAt(CastFrame const& frame, P3 const& p) {
    return frameOutsideMm(frame, {p.x + mmD(frame.joint.right), p.z + mmD(frame.joint.forward),
                                  p.y + mmD(frame.joint.up)});
}

/// \brief The cast from `origin` along the unit `direction` (bone frame) onto the surface that
///   stands `level` outside `frame`'s cast surface (`frameOutsideMm = level`): the hit and that
///   surface's normal there; nothing on a miss. The hit lies on the ray, so a front cast keeps
///   its `(x, y)`, and the surfaces of two levels never cross.
std::optional<SeatedPoint> levelSeat(CastFrame const& frame, P3 const& origin, P3 const& direction,
                                     double level) {
    double const jr = mmD(frame.joint.right);
    double const jf = mmD(frame.joint.forward);
    double const ju = mmD(frame.joint.up);
    std::optional<SurfaceHit> const hit =
        surfaceHit([&](std::array<double, 3> const& p) { return frameOutsideMm(frame, p) - level; },
                   {origin.x + jr, origin.z + jf, origin.y + ju},
                   {direction.x, direction.z, direction.y}, 2.0 * k_cast_distance_mm);
    if (!hit.has_value()) return std::nullopt;
    return SeatedPoint{.point = P3{hit->point[0] - jr, hit->point[2] - ju, hit->point[1] - jf},
                       .normal = P3{hit->normal[0], hit->normal[2], hit->normal[1]}};
}

/// \brief The plate point of one cast ray: its inner corner the `levelSeat` at `inner_level`, its
///   outer corner and its normal the `levelSeat` at `outer_level`; with `midline` both corners'
///   `x` and the normal's `x` are zero (the normal unit again). Nothing when a cast misses.
std::optional<PlatePoint> platePoint(CastFrame const& frame, P3 const& origin, P3 const& direction,
                                     double inner_level, double outer_level, bool midline) {
    std::optional<SeatedPoint> const inner = levelSeat(frame, origin, direction, inner_level);
    std::optional<SeatedPoint> const outer = levelSeat(frame, origin, direction, outer_level);
    if (!inner.has_value() || !outer.has_value()) return std::nullopt;
    PlatePoint point{.inner = inner->point, .outer = outer->point, .normal = outer->normal};
    if (midline) {
        point.inner.x = 0.0;
        point.outer.x = 0.0;
        point.normal.x = 0.0;
        point.normal = unitOrZero(point.normal);
    }
    return point;
}

/// \brief The front-cast `platePoint` at `(x, y)` relative to `box`'s centre, on the midline for
///   `x == 0`.
std::optional<PlatePoint> frontPlatePoint(CastFrame const& frame, TorsoBox const& box, double x,
                                          double y, double inner_level, double outer_level) {
    return platePoint(frame, box.center + P3{x, y, k_cast_distance_mm}, P3{0.0, 0.0, -1.0},
                      inner_level, outer_level, x == 0.0);
}

/// \brief The female DEEP breastplate on `box` (the core chest of `suit`'s female body, `frame`
///   with `bust_of`): a `mirroredPlate` of `k_deep_female_breast_rows` rows and
///   `k_deep_female_breast_half_cols` columns per half that covers both breasts down to below
///   their lowest point and out to their flanks, its inner face on the surface `k_plate_seat_gap`
///   outside the body and its outer face on the one `thickness` further out.
/// \detail With `B = bustForm(suit)` (semi-axes `rx`, `ru`, `rd`), `x_b`, `y_r` its centre
///   relative to the box's centre, `s = k_deep_female_arc_step`, `n = k_deep_female_arc_steps`:
///   rows at `hy - rounding / 4`, `hy - rounding`, `y_r + ru + blend / 4`, then `y_r + r sin(k
///   s)` for `k = n .. -n` (`r = ru` above the centre, `rd` below; the row's width share `w =
///   cos(k s)`), then the floor `max(y_r - rd - blend / 4, -hy +
///   k_deep_female_floor_rounding_share rounding)`; `w = 0` on the rows off the bust. Columns of
///   the right half, with `e = k_breastplate_span hx(y)`: the midline; for `c = 1 .. 2n + 1` the
///   front cast at `x = (1 - w) e c / (2n + 2) + w (x_b + rx w sin((c - n - 1) s))`, so the
///   columns spread evenly on a flat row and stand `s` apart on the breast's arc at its centre
///   row; the edge, on a row where the breast's flank `x_b + rx w` lies past `e` the cast from
///   the right toward `-x` at the bust centre's depth (onto the flank), else the front cast at
///   `e`. Both corners of a grid point lie on its cast ray (`platePoint`). Empty when a cast
///   misses.
EntityMeshData femaleBreastplate(CastFrame const& frame, TorsoBox const& box, double thickness,
                                 suit::SuitType suit) {
    EggForm const bust = bustForm(suit);
    double const rx = bust.radii[0];
    double const x_b = bust.center[0] - mmD(frame.joint.right) - box.center.x;
    double const y_r = bust.center[2] - mmD(frame.joint.up) - box.center.y;
    double const bust_z = bust.center[1] - mmD(frame.joint.forward);
    double const margin = bustBlendMm(suit) / 4.0;
    struct Row {
        double y = 0.0;
        double width_share = 0.0;
    };
    std::vector<Row> grid_rows{{.y = box.half.y - (box.rounding / 4.0)},
                               {.y = box.half.y - box.rounding},
                               {.y = y_r + bust.radii[2] + margin}};
    for (int k = k_deep_female_arc_steps; k >= -k_deep_female_arc_steps; --k) {
        double const angle = k * k_deep_female_arc_step;
        grid_rows.push_back(
            {.y = y_r + ((k >= 0 ? bust.radii[2] : bust.radius_down) * std::sin(angle)),
             .width_share = std::cos(angle)});
    }
    grid_rows.push_back(
        {.y = std::max(y_r - bust.radius_down - margin,
                       -box.half.y + (k_deep_female_floor_rounding_share * box.rounding))});
    double const gap = mmD(k_plate_seat_gap);
    int const last = k_deep_female_breast_half_cols - 1;
    std::vector<std::optional<PlatePoint>> points;
    for (Row const& row : grid_rows) {
        double const w = row.width_share;
        double const edge = k_breastplate_span * halfWidthAt(box, row.y);
        for (int c = 0; c < last; ++c) {
            double const angle = (c - k_deep_female_arc_steps - 1) * k_deep_female_arc_step;
            double const x =
                c == 0 ? 0.0
                       : ((1.0 - w) * edge * c / last) + (w * (x_b + (rx * w * std::sin(angle))));
            points.push_back(frontPlatePoint(frame, box, x, row.y, gap, gap + thickness));
        }
        bool const flank = x_b + (rx * w) > edge;
        points.push_back(
            flank ? platePoint(frame,
                               P3{box.center.x + k_cast_distance_mm, box.center.y + row.y, bust_z},
                               P3{-1.0, 0.0, 0.0}, gap, gap + thickness, false)
                  : frontPlatePoint(frame, box, edge, row.y, gap, gap + thickness));
    }
    return mirroredPlate(points, k_deep_female_breast_rows, k_deep_female_breast_half_cols,
                         std::nullopt);
}

/// \brief The female DEEP chest cascade: `seatedCascade`'s chevrons (the same ends, reaches,
///   drops, heights and lips, every chevron lifted `2 t`, lit for `k > 0`) on a finer grid, each
///   a `mirroredPlate`, so a chevron bends over the breasts and its two wings are mirror images.
///   The right half's columns `j = 0 .. N - 1`, `N = k_deep_female_chevron_half_cols`, at `x =
///   reach j / (N - 1)`; rows at drop 0, `band = min(k_chevron_lip_band_mm, height / 3)`, then
///   the fewest equal steps of at most `k_deep_female_chevron_row_gap_mm` down to `height`. A
///   grid point is the front cast at its `(x, y)`: its inner corner on the surface `base + 2 t (1
///   - drop / height)` outside the body, its outer corner on the one `t` further out, a lit
///   chevron's row 0 `chevronLipRise(t)` less. So seen from the front every lip is the same band,
///   and where two chevrons overlap the lower one's lip lies outside the upper one's face.
template <typename SpanOf>
EntityMeshData femaleChestCascade(CastFrame const& frame, TorsoBox const& box, double top,
                                  double bottom, int count, double overlap, double thickness,
                                  double base, SpanOf span_of) {
    EntityMeshData mesh;
    int const cols = k_deep_female_chevron_half_cols;
    for (int k = 0; k < count; ++k) {
        CascadeChevron const c = cascadeChevron(box, top, bottom, count, overlap, span_of, k);
        double const band = std::min(k_chevron_lip_band_mm, c.height / 3.0);
        int const steps = std::max(
            1, static_cast<int>(std::ceil((c.height - band) / k_deep_female_chevron_row_gap_mm)));
        std::vector<double> row_drop{0.0, band};
        for (int i = 1; i <= steps; ++i) {
            row_drop.push_back(band + ((c.height - band) * i / steps));
        }
        bool const lit = k > 0;
        std::vector<std::optional<PlatePoint>> points;
        for (double const drop : row_drop) {
            double const level = base + (k_lap_lift_share * thickness * (1.0 - (drop / c.height)));
            double const plate =
                lit && drop == 0.0 ? thickness - chevronLipRise(thickness) : thickness;
            for (int j = 0; j < cols; ++j) {
                double const share = static_cast<double>(j) / (cols - 1);
                double const y = c.ends_y - (c.drop * (1.0 - share)) - drop;
                points.push_back(
                    frontPlatePoint(frame, box, share * c.reach, y, level, level + plate));
            }
        }
        appendMesh(mesh, mirroredPlate(
                             points, static_cast<int>(row_drop.size()), cols,
                             lit ? std::optional<MeshTone>{MeshTone::k_emissive} : std::nullopt));
    }
    return mesh;
}

/// \brief `mesh` (bone frame) lit as a smooth sheet over `frame`'s cast surface: a vertex whose
///   normal lies within `k_deep_female_shell_smooth_cos` of the surface's gradient there takes
///   the gradient, one as close to its opposite takes the opposite; every other vertex (a side
///   face's) keeps its normal, so outlines stay hard.
EntityMeshData smoothedOver(CastFrame const& frame, EntityMeshData mesh) {
    constexpr double k_half_step = 0.5;
    for (EntityVertex& vertex : mesh.vertices) {
        P3 const p = toP3(vertex.position);
        auto const slope = [&](P3 const& axis) {
            return frameOutsideAt(frame, p + (axis * k_half_step)) -
                   frameOutsideAt(frame, p + (axis * -k_half_step));
        };
        P3 const gradient = unitOrZero(
            P3{slope(P3{1.0, 0.0, 0.0}), slope(P3{0.0, 1.0, 0.0}), slope(P3{0.0, 0.0, 1.0})});
        double const along = dotP(toP3(vertex.normal), gradient);
        if (std::fabs(along) < k_deep_female_shell_smooth_cos) continue;
        vertex.normal = toFloat3(gradient * (along > 0.0 ? 1.0 : -1.0));
    }
    return mesh;
}

/// \brief DEEP's chest shell over the female chest: `chestShell`'s layers, standoffs, rim and
///   glow on `k_deep_female_chest_shell_rows` x `k_deep_female_chest_shell_cols`, one dome over
///   both breasts that reaches round their underside. With `R(y) = k_deep_chest_shell_span
///   hx(y)`, `y_e = hy - rounding / 4`, `D = k_chevron_drop_slope R(y_e)`, `c = |j - K| / K`:
///   rows even from `top(c) = y_e - D (1 - c)` (the male shell's top edge) down to `bottom(c) =
///   f + k_deep_female_shell_bottom_drop_share D c`, `f` the breastplate's floor height `max(y_r
///   - rd - blend / 4, -hy + k_deep_female_floor_rounding_share rounding)`; `x = (-1 + j / K)
///   R(y)`. Every grid point is the front cast at its `(x, y)` onto the surface `k_plate_seat_gap
///   + 4 t + k_shell_gap` outside the chest smoothly joined with both breasts (`levelSeat`), with
///   that surface's normal, so the shell fills the valley and stays that far from the body
///   everywhere. The left half's grid points are the right half's mirrored across `x = 0`. The
///   mesh is `buildShellPlate`'s, lit as a smooth sheet (`smoothedOver`). Empty when a cast
///   misses.
EntityMeshData deepFemaleChestShell(CastFrame const& frame, TorsoBox const& box, double thickness,
                                    suit::SuitType suit) {
    int const rows = k_deep_female_chest_shell_rows;
    int const cols = k_deep_female_chest_shell_cols;
    int const half_cols = (cols - 1) / 2;
    EggForm const bust = bustForm(suit);
    double const y_r = bust.center[2] - mmD(frame.joint.up) - box.center.y;
    double const floor =
        std::max(y_r - bust.radius_down - (bustBlendMm(suit) / 4.0),
                 -box.half.y + (k_deep_female_floor_rounding_share * box.rounding));
    double const y_ends = box.half.y - (box.rounding / 4.0);
    double const drop = k_chevron_drop_slope * k_deep_chest_shell_span * halfWidthAt(box, y_ends);
    double const level = mmD(k_plate_seat_gap) + (4.0 * thickness) + mmD(k_shell_gap);
    ShellPlateShape shape{
        .rows = rows,
        .cols = cols,
        .thickness = static_cast<float>(mmD(k_chest_shell_layer)),
        .layer_gap = static_cast<float>(mmD(k_shell_layer_gap)),
        .inset = k_shell_outer_inset,
        .standoff = static_cast<float>((3.0 * thickness) + mmD(k_shell_gap)),
        .standoff_half = static_cast<float>(k_shell_standoff_half_share * thickness),
        .tone = MeshTone::k_primary,
        .standoff_tone = MeshTone::k_undersuit,
    };
    for (int i = 0; i < rows; ++i) {
        std::vector<SeatedPoint> right;
        for (int j = half_cols; j < cols; ++j) {
            double const c = static_cast<double>(j - half_cols) / half_cols;
            double const top = y_ends - (drop * (1.0 - c));
            double const bottom = floor + (k_deep_female_shell_bottom_drop_share * drop * c);
            double const y = top - ((top - bottom) * i / (rows - 1));
            double const x = c * k_deep_chest_shell_span * halfWidthAt(box, y);
            std::optional<SeatedPoint> seated = levelSeat(
                frame, box.center + P3{x, y, k_cast_distance_mm}, P3{0.0, 0.0, -1.0}, level);
            if (!seated.has_value()) return {};
            if (j == half_cols) {
                seated->point.x = 0.0;
                seated->normal.x = 0.0;
                seated->normal = unitOrZero(seated->normal);
            }
            right.push_back(*seated);
        }
        for (int j = 0; j < cols; ++j) {
            SeatedPoint seated = right[static_cast<std::size_t>(std::abs(j - half_cols))];
            if (j < half_cols) {
                seated.point.x = -seated.point.x;
                seated.normal.x = -seated.normal.x;
            }
            shape.inner.push_back(toFloat3(seated.point));
            shape.normal.push_back(toFloat3(seated.normal));
        }
    }
    return smoothedOver(frame, buildShellPlate(glowing(std::move(shape))));
}

/// \brief The chest's DEEP armour on the female body of `suit` (core chest `part`, rest joint
///   `joint`): `femaleBreastplate`, then `chestArmour`'s cascade as a `femaleChestCascade` and,
///   with `layout.chest_shell`, `deepFemaleChestShell`, every cast landing on a surface a set
///   distance outside the chest smoothly joined with both breasts.
EntityMeshData deepFemaleChestArmour(BodyPart const& part, FrameOffsetMm joint,
                                     ArmorLayout const& layout, suit::SuitType suit) {
    double const thickness = thicknessMm(layout);
    std::array<BodyPart, 1> const parts{part};
    CastFrame const frame{.parts = parts, .joint = joint, .bust_of = suit};
    TorsoBox const box = torsoBox(part, joint);
    EntityMeshData mesh = femaleBreastplate(frame, box, thickness, suit);
    int const count = layout.chest_chevrons;
    appendMesh(mesh, femaleChestCascade(
                         frame, box, box.half.y - thickness, -box.half.y + (3.0 * thickness), count,
                         layout.chevron_overlap_percent / 100.0, thickness,
                         mmD(k_plate_seat_gap) + thickness, [&](int k) {
                             return k_breastplate_span * torsoChevronSpan(layout, true, k, count);
                         }));
    if (layout.chest_shell) appendMesh(mesh, deepFemaleChestShell(frame, box, thickness, suit));
    return mesh;
}

/// \brief The abdomen's cascade top: a share of its half height above its centre.
double abdomenCascadeTop(TorsoBox const& box) { return box.half.y * k_abdomen_chevron_top_share; }

/// \brief The abdomen's armour (core abdomen `part`, rest joint `joint`): with `abdomen_chevrons >
///   0` the cascade cast onto the abdomen alone, from `k_abdomen_chevron_top_share` of its half
///   height above the centre to `t` above its bottom face.
EntityMeshData abdomenArmour(BodyPart const& part, FrameOffsetMm joint, ArmorLayout const& layout) {
    double const thickness = thicknessMm(layout);
    std::array<BodyPart, 1> const parts{part};
    CastFrame const frame{.parts = parts, .joint = joint};
    TorsoBox const box = torsoBox(part, joint);
    int const count = layout.abdomen_chevrons;
    return seatedCascade(frame, box, abdomenCascadeTop(box), -box.half.y + thickness, count,
                         layout.chevron_overlap_percent / 100.0, thickness, mmD(k_plate_seat_gap),
                         [&](int k) { return torsoChevronSpan(layout, false, k, count); });
}

/// \brief The span share of the pelvis cascade's last chevron: the stack narrows toward the crotch.
constexpr double k_pelvis_bottom_span = 0.35;
/// \brief How far (mm) below the crotch the hip tasset reaches: it laps the thigh's top.
constexpr double k_tasset_below_crotch_mm = 60.0;
/// \brief The largest step (mm) in drop (height) between a hip tasset chevron's grid rows below its
///   lip band: the rows at which the plate is fitted onto the cast set.
constexpr double k_tasset_row_gap_mm = 20.0;
/// \brief The hip tasset's half depth ahead of (and at) the centre line, as a share of the pelvis'
///   half depth at the row's height; behind it the layout's `hip_tasset_rear_percent` applies.
constexpr double k_tasset_half_depth_share = 0.7;
/// \brief The share of a chevron's length its down-pointing stack's successor starts below it, and
///   its full extent in chevron lengths (`l` tall, its point `l / 2` below its ends).
constexpr double k_stack_pitch_share = 2.0 / 3.0;
constexpr double k_stack_extent_share = 3.0 / 2.0;

/// \brief The radius (mm) of the circular arc a hip tasset chevron follows front to back.
constexpr double k_tasset_arc_radius_mm = 200.0;
/// \brief How far (mm, along `x`) a hip tasset chevron's inner face stays outside the plate it
///   laps, past that plate's thickness.
constexpr double k_tasset_lap_gap_mm = 1.0;

/// \brief How far (mm) the hip tasset's arc lies inside its crest at depth `d` from the pelvis'
///   centre: `R - sqrt(max(R^2 - d^2, 0))`, `R = k_tasset_arc_radius_mm`.
double tassetArc(double d) {
    double const r = k_tasset_arc_radius_mm;
    return r - std::sqrt(std::max((r * r) - (d * d), 0.0));
}

/// \brief A hip tasset chevron's inner surface `x(y, z) = line.a + line.b (y - top) - tassetArc(z
///   - c.z)` (`y`, `z` relative to the pelvis' centre) and its lower edge's height per column.
struct TassetSurface {
    RestingLine line;
    double top = 0.0;
    std::vector<double> lower_edge;
};

/// \brief The right hip tasset on the core `pelvis` (rest joint of `frame`): `m =
///   hip_tasset_chevrons` down-pointing rigid chevrons over `[y_0, y_1] = [hy - t, -hy -
///   k_tasset_below_crotch_mm]` relative to the pelvis' centre, `l = (y_0 - y_1) / (3/2 + (m - 1)
///   2/3)`, chevron `k` with its ends at `y_0 - k 2l/3`, its point `l / 2` lower, `l` tall; column
///   `j` at depth `c.z + w_j hz(y) (j - K) / K`, `w_j = k_tasset_half_depth_share` for `j >= K` and
///   `layout.hip_tasset_rear_percent / 100` for `j < K` (`hz(y)` the pelvis' half
///   depth at the row's height clamped to the box, linear from the top face's to the bottom
///   face's); rows at drop 0, `band = min(k_chevron_lip_band_mm, l / 3)`, then the fewest equal
///   steps of at most `k_tasset_row_gap_mm` down to `l`. The inner face of chevron `k` is the
///   `TassetSurface` whose line is `restingLine` over the grid points, heights relative to the
///   centre column's row 0, values `f + tassetArc`: the floor `f` is the `x` of the cast along
///   `-x` from `k_cast_distance_mm` right of the centre onto `frame`'s parts (the core pelvis,
///   the drawn right hip ball and the core right thigh) and its seat form filled out toward the
///   hip balls (`seatJoinOutsideMm`, for a female frame `femaleSeatJoinOutsideMm`) plus
///   `k_plate_seat_gap`, and for `k > 0`, at a grid point at
///   or above chevron `k - 1`'s lower edge in its column (within 1e-6), at least chevron `k -
///   1`'s surface there plus `t + k_tasset_lap_gap_mm`. Each grid point's normal is the grid's
///   (the cross product of its central differences along the row and down the column, the point
///   itself standing in for a neighbour past an edge, turned to `x > 0`); the plate a
///   `seatedPlate` of thickness `t`, lit for `k > 0` as `seatedChevron` lights one (tapered by
///   `chevronLipRise` at row 0, the lip `k_emissive`), no lap lift. Empty when `m == 0` or a cast
///   missed.
EntityMeshData hipTasset(CastFrame const& frame, BodyPart const& pelvis,
                         ArmorLayout const& layout) {
    EntityMeshData mesh;
    int const count = layout.hip_tasset_chevrons;
    if (count == 0) return mesh;
    TorsoBox const box = torsoBox(pelvis, frame.joint);
    double const thickness = thicknessMm(layout);
    double const bottom_z = mmD(pelvis.taper_bottom_half_forward);
    double const half_z_bottom = bottom_z > 0.0 ? bottom_z : box.half.z;
    double const top = box.half.y - thickness;
    double const bottom = -box.half.y - k_tasset_below_crotch_mm;
    double const chevron_length =
        (top - bottom) / (k_stack_extent_share + ((count - 1) * k_stack_pitch_share));
    double const band = std::min(k_chevron_lip_band_mm, chevron_length / 3.0);
    int const steps =
        std::max(1, static_cast<int>(std::ceil((chevron_length - band) / k_tasset_row_gap_mm)));
    std::vector<double> row_drop{0.0, band};
    for (int i = 1; i <= steps; ++i) {
        row_drop.push_back(band + ((chevron_length - band) * i / steps));
    }
    std::size_t const rows = row_drop.size();
    std::size_t const columns = (2 * static_cast<std::size_t>(k_chevron_facets)) + 1;
    auto const at = [&](std::size_t i, std::size_t j) { return (i * columns) + j; };
    std::optional<TassetSurface> previous;
    for (int k = 0; k < count; ++k) {
        double const ends_y = top - (k * k_stack_pitch_share * chevron_length);
        std::vector<double> ys(rows * columns);
        std::vector<double> zs(rows * columns);
        std::vector<double> heights(rows * columns);
        std::vector<double> values(rows * columns);
        TassetSurface surface{.line = {}, .top = ends_y - (chevron_length / 2.0), .lower_edge = {}};
        for (std::size_t i = 0; i < rows; ++i) {
            for (std::size_t j = 0; j < columns; ++j) {
                double const share = (static_cast<double>(j) - k_chevron_facets) / k_chevron_facets;
                double const y =
                    ends_y - (chevron_length / 2.0 * (1.0 - std::fabs(share))) - row_drop[i];
                double const clamped = std::clamp(y, -box.half.y, box.half.y);
                double const half_z = half_z_bottom + ((box.half.z - half_z_bottom) *
                                                       (clamped + box.half.y) / (2.0 * box.half.y));
                double const depth_share = share < 0.0 ? layout.hip_tasset_rear_percent / 100.0
                                                       : k_tasset_half_depth_share;
                double const z = depth_share * half_z * share;
                std::optional<SeatedPoint> const hit =
                    seat(frame, box.center + P3{k_cast_distance_mm, y, z}, P3{-1.0, 0.0, 0.0}, 0.0);
                if (!hit.has_value()) return {};
                double floor = hit->point.x + mmD(k_plate_seat_gap);
                if (previous.has_value() && y >= previous->lower_edge[j] - 1e-6) {
                    floor = std::max(floor, previous->line.a +
                                                (previous->line.b * (y - previous->top)) -
                                                tassetArc(z) + thickness + k_tasset_lap_gap_mm);
                }
                ys[at(i, j)] = y;
                zs[at(i, j)] = z;
                heights[at(i, j)] = y - surface.top;
                values[at(i, j)] = floor + tassetArc(z);
            }
        }
        surface.line = restingLine(heights, values);
        std::vector<std::optional<SeatedPoint>> points(rows * columns);
        for (std::size_t n = 0; n < points.size(); ++n) {
            double const x = surface.line.a + (surface.line.b * heights[n]) - tassetArc(zs[n]);
            points[n] = SeatedPoint{.point = P3{x, box.center.y + ys[n], box.center.z + zs[n]},
                                    .normal = {}};
        }
        for (std::size_t i = 0; i < rows; ++i) {
            for (std::size_t j = 0; j < columns; ++j) {
                P3 const along_row = points[at(i, j + 1 < columns ? j + 1 : j)]->point -
                                     points[at(i, j > 0 ? j - 1 : j)]->point;
                P3 const down_column = points[at(i + 1 < rows ? i + 1 : i, j)]->point -
                                       points[at(i > 0 ? i - 1 : i, j)]->point;
                P3 const normal = unitOrZero(crossP(along_row, down_column));
                points[at(i, j)]->normal = normal.x < 0.0 ? normal * -1.0 : normal;
            }
        }
        bool const lit = k > 0;
        appendMesh(mesh, seatedPlate(points, static_cast<int>(rows), static_cast<int>(columns),
                                     thickness, lit ? MeshTone::k_emissive : MeshTone::k_primary,
                                     lit ? std::optional<float>{static_cast<float>(
                                               thickness - chevronLipRise(thickness))}
                                         : std::nullopt));
        for (std::size_t j = 0; j < columns; ++j) surface.lower_edge.push_back(ys[at(rows - 1, j)]);
        previous = surface;
    }
    return mesh;
}

/// \brief The offset (mm, mesh axes) from the rest joint `to` to the rest joint `from`: a point in
///   `from`'s bone frame plus it is the point in `to`'s.
P3 jointShift(FrameOffsetMm from, FrameOffsetMm to) {
    return P3{mmD(from.right) - mmD(to.right), mmD(from.up) - mmD(to.up),
              mmD(from.forward) - mmD(to.forward)};
}

/// \brief The pelvis' armour (core `pelvis`, rest joint `joint`; core `abdomen`, rest joint
///   `abdomen_joint`; `hip_parts` the drawn right hip ball and the core right thigh): with `n =
///   pelvis_chevrons > 0` the front cascade cast onto the pelvis and `suit`'s seat of `gender`
///   (male `seatFormOutsideMm`, female `femaleSeatOutsideMm`), every chevron lit,
///   continuing the abdomen's: with `L` the abdomen cascade's last chevron (`cascadeChevron` of
///   `abdomenArmour`'s cascade) moved into the pelvis' frame, the first chevron's ends at `L.ends_y
///   - L.height` and its reach `L.reach` (so its top edge runs along `L`'s lower edge), lifted
///   only by the bevel rise `r` (row 0 at `k_plate_seat_gap + r`);
///   spans linear from that share of the pelvis' half width to `k_pelvis_bottom_span`, the last
///   one's point's lower edge at `-hy + 2 t`, base offset `k_plate_seat_gap`. Then the right hip
///   tasset (`hipTasset`, resting on the pelvis, `hip_parts` and the seat of `gender` filled out
///   toward the hip balls) and the left (the right mirrored in `x`).
EntityMeshData pelvisArmour(suit::SuitType suit, BodyPart const& pelvis, FrameOffsetMm joint,
                            BodyPart const& abdomen, FrameOffsetMm abdomen_joint,
                            std::array<BodyPart, 2> const& hip_parts, ArmorLayout const& layout,
                            Gender gender) {
    double const thickness = thicknessMm(layout);
    double const gap = mmD(k_plate_seat_gap);
    double const overlap = layout.chevron_overlap_percent / 100.0;
    std::array<BodyPart, 1> const parts{pelvis};
    TorsoBox const box = torsoBox(pelvis, joint);
    EntityMeshData mesh;
    int const count = layout.pelvis_chevrons;
    int const abdomen_count = layout.abdomen_chevrons;
    if (count > 0 && abdomen_count > 0) {
        TorsoBox const ab = torsoBox(abdomen, abdomen_joint);
        auto const abdomen_span = [&](int k) {
            return torsoChevronSpan(layout, false, k, abdomen_count);
        };
        CascadeChevron const last =
            cascadeChevron(ab, abdomenCascadeTop(ab), -ab.half.y + thickness, abdomen_count,
                           overlap, abdomen_span, abdomen_count - 1);
        double const dy = ab.center.y + jointShift(abdomen_joint, joint).y - box.center.y;
        double const top = last.ends_y + dy - last.height;
        double const first = last.reach / halfWidthAt(box, top);
        mesh = seatedCascade(
            CastFrame{.parts = parts, .joint = joint, .seat_of = suit, .gender = gender}, box, top,
            -box.half.y + (2.0 * thickness), count, overlap, thickness, gap,
            [&](int k) {
                return count > 1 ? first + ((k_pelvis_bottom_span - first) * k / (count - 1))
                                 : first;
            },
            true, true);
    }
    std::array<BodyPart, 3> const tasset_parts{pelvis, hip_parts[0], hip_parts[1]};
    EntityMeshData const right = hipTasset(CastFrame{.parts = tasset_parts,
                                                     .joint = joint,
                                                     .seat_of = suit,
                                                     .hip_join = true,
                                                     .gender = gender},
                                           pelvis, layout);
    appendMesh(mesh, right);
    appendMesh(mesh, mirroredInX(right));
    return mesh;
}

/// \brief How far a limb's hull stops short of a joint, as a share of the
///   segment's radius (at most a third of the segment): the undersuit and the joint show there.
constexpr double k_band_end_inset_share = 0.5;
/// \brief Facets of the shin's closed greave.
constexpr int k_tube_facets = 8;
/// \brief The shin chevrons' span, and the share of a chevron's length its successor starts
///   below it (overlap one third).
constexpr double k_shin_chevron_span = 0.8;
constexpr double k_shin_chevron_pitch_share = 2.0 / 3.0;
/// \brief A shin chevron's full extent along the shin in chevron lengths: `l` tall, its ends
///   `l / 2` below its point.
constexpr double k_shin_chevron_extent_share = 3.0 / 2.0;
/// \brief Where a shin chevron's mid-height lies below its point, in chevron lengths.
constexpr double k_shin_chevron_mid_share = 3.0 / 4.0;
/// \brief DEEP's shin shell, one up-pointing chevron: its grid (rows along the shin, columns
///   across), its point's start as a share of the length above `a`, the rise of its point over its
///   ends as a share of the length, and its half arc about the front (rad), wide over the shin.
constexpr int k_deep_shin_shell_rows = 6;
constexpr int k_deep_shin_shell_cols = 9;
constexpr double k_deep_shin_shell_over_knee = 1.0 / 6.0;
constexpr double k_deep_shin_shell_rise = 0.2;
constexpr double k_deep_shin_shell_half_arc = 0.3 * std::numbers::pi;
/// \brief The shin shell's rim on its side edges (mm). Those edges face 54 degrees off the front,
///   and their side faces turn away from it: 20 mm along the arc shows about 12 mm from the front,
///   the chest rim's width.
constexpr float k_deep_shin_shell_side_band_mm = 20.0f;
/// \brief A MERC shin shell's half arc about the front (rad).
constexpr double k_shin_shell_half_arc = 0.3 * std::numbers::pi;
/// \brief The shell plates' grid: rows along the part, columns across.
constexpr int k_shell_rows = 4;
constexpr int k_shell_cols = 5;
/// \brief The boot shell's rows (foot-profile along shares, instep to toe) and columns (shares of
///   the ring's half width).
constexpr std::array<double, k_shell_rows> k_boot_shell_along{0.35, 0.55, 0.75, 0.95};
constexpr std::array<double, k_shell_cols> k_boot_shell_across{-0.7, -0.35, 0.0, 0.35, 0.7};
/// \brief The heavy's shoulder shell: its rows from and to these shares of the cap's half height,
///   its columns across this share of the cap's half width; it overhangs the pauldron (broader
///   shoulders), its standoffs near its edges.
constexpr double k_shoulder_shell_top_share = 0.9;
constexpr double k_shoulder_shell_bottom_share = -1.1;
constexpr double k_shoulder_shell_span = 1.0;
/// \brief Where the upper arm's chevrons start, as a share of its length (level with the
///   shoulder joint's centre, right under the pauldron's lower edge), and their half arc about its
///   outer side (rad, front to back).
constexpr double k_upper_arm_plates_from = 0.0;
constexpr double k_upper_arm_chevron_half_arc = 0.35 * std::numbers::pi;
/// \brief Where the thigh's chevrons start, as a share of its length (below the tasset's lap), how
///   far their centre direction turns outward from the front, and their half arc about it (rad).
constexpr double k_thigh_plates_from = 0.25;
constexpr double k_thigh_plate_outward = 0.6;
constexpr double k_thigh_chevron_half_arc = 0.4 * std::numbers::pi;
/// \brief What every part's mesh reads beyond the part itself.
struct PartContext {
    suit::SuitType suit;
    ArmorLayout layout;
    ForearmHull forearm_hull;
    double thigh_radius;
    double shin_overshoot;
    double foot_growth;
    bool skin_boot;
    bool round_boot;
    render::MeshQuality quality;
    BodyPart upper_arm;
    BodyPart core_upper_arm;
    std::array<BodyPart, 2> hip_parts;
    BodyPart abdomen;
    FrameOffsetMm abdomen_joint;
    std::vector<ThrusterGeometry> heel_pods;
    Gender gender = Gender::k_male;
};

/// \brief The limb taper: `radius` at `a` (`along` 0) to `k_limb_taper` of it at `b` (`along`
///   1), fuller near `a`.
double taperedRadius(double radius, double along) {
    return radius * (1.0 - (1.0 - k_limb_taper) * along * along);
}

/// \brief The forearm hull `hull` (`forearmHull`, rest body frame) as a mesh in its bone's frame,
///   its axis starting at `a` (the bone's joint): `buildTubeShell` from `a` to `a + axis *
///   front_along`, `side` the hull's, radius `elbow_outer_radius` at `a` and `front_outer_radius`
///   at its end, arc `k_forearm_hull_arc`, `k_forearm_hull_facets` facets, plate `thickness`, its
///   start a tip reaching `tip` behind `a`.
EntityMeshData forearmHullMesh(P3 const& a, ForearmHull const& hull) {
    auto const mesh_axes = [](Vec3<double> const& v) { return P3{v.x, v.z, v.y}; };
    auto const mm_of = [](Length v) { return v.numerical_value_in(mm); };
    P3 const axis = mesh_axes(hull.axis);
    TubeShellShape const shell{
        .start = toFloat3(a),
        .end = toFloat3(a + (axis * mm_of(hull.front_along))),
        .side = toFloat3(mesh_axes(hull.side)),
        .radius = static_cast<float>(mm_of(hull.elbow_outer_radius)),
        .arc = static_cast<float>(k_forearm_hull_arc),
        .facets = k_forearm_hull_facets,
        .thickness = static_cast<float>(mm_of(hull.thickness)),
        .start_point = static_cast<float>(mm_of(hull.tip)),
        .tone = MeshTone::k_primary,
        .end_radius = static_cast<float>(mm_of(hull.front_outer_radius)),
    };
    return buildTubeShell(shell);
}

/// \brief The shell plate shape of `layout` over the grid `inner` / `normal` (`k_shell_rows` x
///   `k_shell_cols`) whose standoffs reach `standoff` inward: two layers of `plate_thickness`
///   `k_shell_layer_gap` apart, inset `k_shell_outer_inset`, standoff half section
///   `k_shell_standoff_half_share` thicknesses, `k_primary` on `k_undersuit` standoffs.
ShellPlateShape shellShape(std::vector<std::array<float, 3>> inner,
                           std::vector<std::array<float, 3>> normal, double standoff,
                           ArmorLayout const& layout) {
    double const thickness = thicknessMm(layout);
    return ShellPlateShape{
        .inner = std::move(inner),
        .normal = std::move(normal),
        .rows = k_shell_rows,
        .cols = k_shell_cols,
        .thickness = static_cast<float>(thickness),
        .layer_gap = static_cast<float>(mmD(k_shell_layer_gap)),
        .inset = k_shell_outer_inset,
        .standoff = static_cast<float>(standoff),
        .standoff_half = static_cast<float>(k_shell_standoff_half_share * thickness),
        .tone = MeshTone::k_primary,
        .standoff_tone = MeshTone::k_undersuit,
    };
}

/// \brief The direction (unnormalised, mesh axes) the shoulder cap faces: up over the shoulder's
///   top, a little outward and a little forward.
constexpr P3 k_cap_normal{0.5, 1.0, 0.15};

/// \brief The shoulder cap frame in the upper-arm bone's mesh axes: `normal = unit(k_cap_normal)`,
///   `across` backward (`-z` made orthogonal to `normal`), `along = cross(normal, across)` toward
///   the neck.
struct CapFrame {
    P3 normal;
    P3 along;
    P3 across;
};

/// \brief The cast onto `frame`'s parts in the cap frame `cap` at the angle `angle` about `along`
///   (from `normal` toward `across`) and the height `y` along `along`: from `center + y along +
///   k_cast_distance_mm d` along `-d`, `d = cos(angle) normal + sin(angle) across`, moved `offset`
///   out.
std::optional<SeatedPoint> capSeat(CastFrame const& frame, CapFrame const& cap, P3 const& center,
                                   double angle, double y, double offset) {
    P3 const d = (cap.normal * std::cos(angle)) + (cap.across * std::sin(angle));
    return seat(frame, center + (cap.along * y) + (d * k_cast_distance_mm), d * -1.0, offset);
}

/// \brief The shoulder joint's armour (centre `center`, core radius `radius`), cast onto
///   `frame`'s parts (the drawn shoulder ball and the drawn upper arm): with `n = shoulder_chevrons
///   > 0` the pauldron, `n` chevrons in the cap frame, `B_y = k_pauldron_half_y_share radius`, from
///   `top = B_y - k_pauldron_top_inset_share t` down to `-B_y`, pitch `(top + B_y) / (n + o +
///   k_pauldron_drop_height_share (1 + o))` (`o` the overlap share), height `pitch (1 + o)`, the
///   point `k_pauldron_drop_height_share` heights below the ends, each a `seatedChevron` of cap
///   casts at the angle `k_pauldron_half_arc s_j (j - K) / K`, `s_j = rear_arc_share` for `j > K`
///   (the backward wing), else 1, the rows' heights from the unscaled `(j - K) / K`, base offset
///   `k_plate_seat_gap`, lit for `k > 0`; then with `shoulder_shell` the shoulder shell: a
///   `k_shell_rows` x `k_shell_cols` grid of cap casts, rows from `k_shoulder_shell_top_share B_y`
///   down to `k_shoulder_shell_bottom_share B_y`, glowing, columns at the angle `(-1 + j / 2)
///   k_shoulder_shell_span k_pauldron_half_arc`, offset `k_plate_seat_gap + 3 t + k_shell_gap`, its
///   standoffs `2 t + k_shell_gap` down to the lower rows' outer face. A plate whose cast misses is
///   left out.
EntityMeshData shoulderArmour(CastFrame const& frame, P3 const& center, double radius,
                              ArmorLayout const& layout, double rear_arc_share) {
    EntityMeshData mesh;
    int const count = layout.shoulder_chevrons;
    if (count == 0) return mesh;
    double const thickness = thicknessMm(layout);
    double const gap = mmD(k_plate_seat_gap);
    P3 const facing = unitOrZero(k_cap_normal);
    P3 const across = orthogonalUnit(P3{0.0, 0.0, -1.0}, facing);
    CapFrame const cap{.normal = facing, .along = crossP(facing, across), .across = across};
    double const half_y = radius * k_pauldron_half_y_share;
    double const overlap = layout.chevron_overlap_percent / 100.0;
    double const top = half_y - (k_pauldron_top_inset_share * thickness);
    double const pitch =
        (top + half_y) / (count + overlap + (k_pauldron_drop_height_share * (1.0 + overlap)));
    double const height = pitch * (1.0 + overlap);
    double const drop = height * k_pauldron_drop_height_share;
    for (int k = 0; k < count; ++k) {
        double const ends_y = top - (k * pitch);
        auto const seat_at = [&](int j, double row_drop, double offset) {
            double const share = static_cast<double>(j - k_chevron_facets) / k_chevron_facets;
            double const edge_y = ends_y - (drop * (1.0 - std::fabs(share)));
            double const arc = k_pauldron_half_arc * (share > 0.0 ? rear_arc_share : 1.0);
            return capSeat(frame, cap, center, arc * share, edge_y - row_drop, offset);
        };
        appendMesh(mesh, seatedChevron(seat_at, height, thickness, gap, k > 0));
    }
    if (!layout.shoulder_shell) return mesh;
    double const shell_top = k_shoulder_shell_top_share * half_y;
    double const shell_bottom = k_shoulder_shell_bottom_share * half_y;
    double const offset = gap + (3.0 * thickness) + mmD(k_shell_gap);
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    for (int i = 0; i < k_shell_rows; ++i) {
        double const y = shell_top - ((shell_top - shell_bottom) * i / (k_shell_rows - 1));
        for (int j = 0; j < k_shell_cols; ++j) {
            double const angle = (-1.0 + (2.0 * j / (k_shell_cols - 1))) * k_shoulder_shell_span *
                                 k_pauldron_half_arc;
            std::optional<SeatedPoint> const point = capSeat(frame, cap, center, angle, y, offset);
            if (!point.has_value()) return mesh;
            inner.push_back(toFloat3(point->point));
            normal.push_back(toFloat3(point->normal));
        }
    }
    appendMesh(mesh,
               buildShellPlate(glowing(shellShape(std::move(inner), std::move(normal),
                                                  (2.0 * thickness) + mmD(k_shell_gap), layout))));
    return mesh;
}

/// \brief The upper arm `a`-`b`'s `m = upper_arm_chevrons` down-pointing chevrons on its outer
///   side (`end_radius` its radius at `b`), cast onto `frame`'s parts (the core upper arm): over
///   `[x_0, x_1] = [k_upper_arm_plates_from L, L - min(k_band_end_inset_share end_radius, L / 3)]`
///   along the segment, `l = (x_1 - x_0) / (3/2 + (m - 1) 2/3)`, chevron `k` (0 at the top) with
///   its ends at `x_0 + k 2l/3` and its point `l / 2` below them, `l` tall; a `seatedChevron`
///   whose column `j` is cast at the angle `k_upper_arm_chevron_half_arc (j - K) / K` from `o`
///   (`+x` made orthogonal to the segment) toward `w` (`+z` made orthogonal to it), from
///   `k_cast_distance_mm` out toward the axis, base offset `k_plate_seat_gap`, lit for `k > 0`.
///   Empty when `m == 0`.
EntityMeshData upperArmChevrons(CastFrame const& frame, P3 const& a, P3 const& b, double end_radius,
                                ArmorLayout const& layout) {
    EntityMeshData mesh;
    int const count = layout.upper_arm_chevrons;
    if (count == 0) return mesh;
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    P3 const out = orthogonalUnit(P3{1.0, 0.0, 0.0}, axis);
    P3 const front = orthogonalUnit(P3{0.0, 0.0, 1.0}, axis);
    double const from = k_upper_arm_plates_from * length;
    double const to = length - std::min(end_radius * k_band_end_inset_share, length / 3.0);
    double const chevron_length =
        (to - from) / (k_shin_chevron_extent_share + ((count - 1) * k_shin_chevron_pitch_share));
    double const thickness = thicknessMm(layout);
    for (int k = 0; k < count; ++k) {
        double const ends = from + (k * k_shin_chevron_pitch_share * chevron_length);
        auto const seat_at = [&](int j, double row_drop, double offset) {
            double const share = static_cast<double>(j - k_chevron_facets) / k_chevron_facets;
            double const phi = k_upper_arm_chevron_half_arc * share;
            double const along =
                ends + (chevron_length / 2.0 * (1.0 - std::fabs(share))) + row_drop;
            P3 const radial = (out * std::cos(phi)) + (front * std::sin(phi));
            return seat(frame, a + (axis * along) + (radial * k_cast_distance_mm), radial * -1.0,
                        offset);
        };
        appendMesh(mesh,
                   seatedChevron(seat_at, chevron_length, thickness, mmD(k_plate_seat_gap), k > 0));
    }
    return mesh;
}

/// \brief The thigh `a`-`b`'s `m = thigh_chevrons` down-pointing chevrons on its front-outer side
///   (`end_radius` its radius at `b`), cast onto `frame`'s parts (the core thigh): `d =
///   unit(forward + k_thigh_plate_outward right)` made orthogonal to the segment, `w = cross(u,
///   d)` normalised; over `[x_0, x_1] = [k_thigh_plates_from L, L - min(k_band_end_inset_share
///   end_radius, L / 3)]` by the upper arm's stack rule; column `j` cast at the angle
///   `k_thigh_chevron_half_arc (j - K) / K` from `d` toward `w`, from `k_cast_distance_mm` out
///   toward the axis, base offset `k_plate_seat_gap`, lit and lifted for `k > 0` (the first one's
///   top edge lies on the thigh at the base offset). Empty when `m == 0`.
EntityMeshData thighChevrons(CastFrame const& frame, P3 const& a, P3 const& b, double end_radius,
                             ArmorLayout const& layout) {
    EntityMeshData mesh;
    int const count = layout.thigh_chevrons;
    if (count == 0) return mesh;
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    P3 const centre = orthogonalUnit(P3{k_thigh_plate_outward, 0.0, 1.0}, axis);
    P3 const across = unitOrZero(crossP(axis, centre));
    double const from = k_thigh_plates_from * length;
    double const to = length - std::min(end_radius * k_band_end_inset_share, length / 3.0);
    double const chevron_length =
        (to - from) / (k_stack_extent_share + ((count - 1) * k_stack_pitch_share));
    double const thickness = thicknessMm(layout);
    for (int k = 0; k < count; ++k) {
        double const ends = from + (k * k_stack_pitch_share * chevron_length);
        auto const seat_at = [&](int j, double row_drop, double offset) {
            double const share = static_cast<double>(j - k_chevron_facets) / k_chevron_facets;
            double const phi = k_thigh_chevron_half_arc * share;
            double const along =
                ends + (chevron_length / 2.0 * (1.0 - std::fabs(share))) + row_drop;
            P3 const radial = (centre * std::cos(phi)) + (across * std::sin(phi));
            return seat(frame, a + (axis * along) + (radial * k_cast_distance_mm), radial * -1.0,
                        offset);
        };
        appendMesh(mesh, seatedChevron(seat_at, chevron_length, thickness, mmD(k_plate_seat_gap),
                                       k > 0, k > 0));
    }
    return mesh;
}

/// \brief The shin's `count` up-pointing chevrons on the front of the conic shin `a`-`b` (unit
///   direction `axis`, length `length`, radius `radius` at `a` and `end_radius` at `b`, `front`
///   the shin frame's `+z` made orthogonal to the segment), stacked from `top` (along the segment
///   from `a`, negative above the knee) to `length`: chevron `k` (0 at the top) has its point at
///   `top + k * 2l/3`, is `l` tall and has its ends `l / 2` below its point, so it spans `[top + k
///   * 2l/3, top + k * 2l/3 + 3l/2]` and laps the next by `l / 3` at every `x`; `l = S / (3/2 +
///   (count - 1) * 2/3)`, `S = length - top`; chevron `k` built in a virtual box of half extents
///   `(ρ_k, S / 2, ρ_k)` whose `+y` is `-axis` and `+z` is `front`, `ρ_k` the cone's radius at its
///   mid-height (`top + k 2l/3 + 3l/4`, clamped to `[0, length]`) plus a plate thickness (the
///   greave's outer face).
EntityMeshData shinChevrons(P3 const& a, P3 const& axis, P3 const& front, double length,
                            double radius, double end_radius, int count, double top,
                            ArmorLayout const& layout) {
    EntityMeshData mesh;
    double const stack = length - top;
    double const chevron_length =
        stack / (k_shin_chevron_extent_share + ((count - 1) * k_shin_chevron_pitch_share));
    double const thickness = thicknessMm(layout);
    P3 const box_y = axis * -1.0;
    P3 const box_x = crossP(box_y, front);
    P3 const center = a + (axis * ((top + length) / 2.0));
    for (int k = 0; k < count; ++k) {
        double const pitch = k * k_shin_chevron_pitch_share * chevron_length;
        double const mid =
            std::clamp(top + pitch + (k_shin_chevron_mid_share * chevron_length), 0.0, length);
        double const seat = radius + ((end_radius - radius) * mid / length) + thickness;
        double const chevron_top = (stack / 2.0) - pitch;
        ChevronShape const shape{
            .half = toFloat3(P3{seat, stack / 2.0, seat}),
            .top_y = static_cast<float>(chevron_top - (chevron_length / 2.0)),
            .drop = static_cast<float>(-chevron_length / 2.0),
            .height = static_cast<float>(chevron_length),
            .thickness = static_cast<float>(thickness),
            .lift = static_cast<float>(k_lap_lift_share * thickness),
            .span = static_cast<float>(k_shin_chevron_span),
            .tone = MeshTone::k_primary,
            .lip_tone = k > 0 ? MeshTone::k_emissive : MeshTone::k_primary,
            .facets = k_chevron_facets,
        };
        appendMesh(mesh, intoFrame(buildChevron(shape), center, box_x, box_y, front));
    }
    return mesh;
}

/// \brief The conic shin `a`-`b`'s armour (`radius` at `a`, `end_radius` at `b`, `t` the plate
///   thickness): the closed greave (`buildTubeShell` from `radius` below `a` to `b`, radii
///   `radius + t` and `end_radius + t`, notched `radius` deep at the back), the front chevron
///   stack from `overshoot` above `a` to `b` seated on the greave, and with `layout.shin_shell` the
///   shin shell: one up-pointing chevron, `k_deep_shin_shell_rows` x `k_deep_shin_shell_cols`, at
///   column `j` of half count `K`, `c = |j - K| / K`, rows even from `top(c) = L (-
///   k_deep_shin_shell_over_knee + k_deep_shin_shell_rise c)` to `L`, over
///   `k_deep_shin_shell_half_arc` either side of the front, `4 t + k_shell_gap` off the cone (its
///   radius clamped to `radius` above `a`), its standoffs down to the greave, glowing.
EntityMeshData shinPlates(P3 const& a, P3 const& b, double radius, double end_radius,
                          double overshoot, ArmorLayout const& layout) {
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    double const thickness = thicknessMm(layout);
    P3 const front = orthogonalUnit(P3{0.0, 0.0, 1.0}, axis);
    TubeShellShape const greave{
        .start = toFloat3(a + (axis * radius)),
        .end = toFloat3(b),
        .side = toFloat3(front * -1.0),
        .radius = static_cast<float>(radius + thickness),
        .arc = 1.0f,
        .facets = k_tube_facets,
        .thickness = static_cast<float>(thickness),
        .start_point = static_cast<float>(-radius),
        .tone = MeshTone::k_primary,
        .end_radius = static_cast<float>(end_radius + thickness),
    };
    EntityMeshData mesh = buildTubeShell(greave);
    appendMesh(mesh, shinChevrons(a, axis, front, length, radius, end_radius, layout.shin_chevrons,
                                  -overshoot, layout));
    if (!layout.shin_shell) return mesh;
    P3 const across = unitOrZero(crossP(axis, front));
    double const gap = mmD(k_shell_gap);
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    int const half_cols = (k_deep_shin_shell_cols - 1) / 2;
    for (int i = 0; i < k_deep_shin_shell_rows; ++i) {
        for (int j = 0; j < k_deep_shin_shell_cols; ++j) {
            double const c = static_cast<double>(std::abs(j - half_cols)) / half_cols;
            double const top =
                length * (-k_deep_shin_shell_over_knee + (k_deep_shin_shell_rise * c));
            double const x = top + ((length - top) * i / (k_deep_shin_shell_rows - 1));
            double const out = radius + ((end_radius - radius) * std::max(x, 0.0) / length) +
                               (4.0 * thickness) + gap;
            double const phi = k_deep_shin_shell_half_arc * (j - half_cols) / half_cols;
            P3 const radial = (front * std::cos(phi)) + (across * std::sin(phi));
            inner.push_back(toFloat3(a + (axis * x) + (radial * out)));
            normal.push_back(toFloat3(radial));
        }
    }
    ShellPlateShape shape =
        shellShape(std::move(inner), std::move(normal), (3.0 * thickness) + gap, layout);
    shape.rows = k_deep_shin_shell_rows;
    shape.cols = k_deep_shin_shell_cols;
    appendMesh(mesh, buildShellPlate(glowing(std::move(shape), k_shell_rim_band_mm,
                                             k_deep_shin_shell_side_band_mm)));
    return mesh;
}

/// \brief The boot box of centre `center` and half sizes `half`.
BootBox bootBox(P3 const& center, P3 const& half) {
    return BootBox{.center = {center.x, center.y, center.z}, .half = {half.x, half.y, half.z}};
}

/// \brief The boot shell plate over the instep and toe of the boot in its box (centre `center`,
///   half sizes `half`, as `footMesh`): a grid on the foot profile's rings at
///   `k_boot_shell_along`, interpolated linearly between the profile's neighbouring rings, at the
///   ring ellipses' points of across shares `k_boot_shell_across`, moved `k_shell_gap` along the
///   ellipse's normal; its standoffs down to the ellipse. With `rise > 0` each point lies a further
///   ridge-rule rise out (`mercRidgeOffset`, the ridge on the across share 0). With `glow` the
///   shell's glow (`glowing`).
EntityMeshData bootShellOver(P3 const& center, P3 const& half, std::span<double const> alongs,
                             std::span<double const> acrosses, double rise,
                             ArmorLayout const& layout, bool glow) {
    double const gap = mmD(k_shell_gap);
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    for (double const along : alongs) {
        BootRing const ring = bootRingAt(bootBox(center, half), along);
        double const half_width = ring.half_width;
        double const half_height = ring.half_height;
        P3 const ring_center{ring.center[0], ring.center[1], ring.center[2]};
        for (double const across : acrosses) {
            double const up = std::sqrt(1.0 - (across * across));
            P3 const n = unitOrZero(P3{across / half_width, up / half_height, 0.0});
            P3 const point = ring_center + P3{across * half_width, half_height * up, 0.0};
            double const offset = mercRidgeOffset(
                static_cast<float>(gap), static_cast<float>(rise), static_cast<float>(across),
                static_cast<float>(acrosses.back()), 0.0f, 0.0f, 0.0f, false);
            inner.push_back(toFloat3(point + (n * offset)));
            normal.push_back(toFloat3(n));
        }
    }
    ShellPlateShape shape = shellShape(std::move(inner), std::move(normal), gap, layout);
    shape.rows = static_cast<int>(alongs.size());
    shape.cols = static_cast<int>(acrosses.size());
    return buildShellPlate(glow ? glowing(std::move(shape)) : shape);
}

/// \brief DEEP's boot shell: `bootShellOver` at `k_boot_shell_along` and `k_boot_shell_across`,
///   glowing.
EntityMeshData bootShell(P3 const& center, P3 const& half, ArmorLayout const& layout) {
    return bootShellOver(center, half, k_boot_shell_along, k_boot_shell_across, 0.0, layout, true);
}

/// \brief `buildMannequinPartMesh(part, joint)` (render/mannequin_mesh.hpp) with every vertex
///   `k_undersuit`: the mesh-mode stand-in of a part kind without a dedicated builder.
EntityMeshData undersuitMannequinMesh(BodyPart const& part, FrameOffsetMm joint) {
    EntityMeshData mesh = buildMannequinPartMesh(part, joint);
    for (EntityVertex& vertex : mesh.vertices) {
        vertex.tone = static_cast<std::uint32_t>(MeshTone::k_undersuit);
    }
    return mesh;
}

/// \brief The form of the style's boot solid: the skin boot nosed, the capped smooth boot round,
///   the faceted boot the octagon.
BootSection bootSection(PartContext const& context) {
    if (context.skin_boot) return BootSection::k_nosed;
    return context.round_boot ? BootSection::k_round : BootSection::k_octagon;
}

/// \brief The grown boot box of the `k_foot` part `part`, in the frame of its bone with rest joint
///   `joint`: the core foot box, its half sizes grown by `context.foot_growth`.
BootBox footBox(BodyPart const& part, FrameOffsetMm joint, PartContext const& context) {
    P3 const half = halfSizes(part.half_extents);
    return bootBox(localPoint(part.a, joint),
                   P3{half.x + context.foot_growth, half.y + context.foot_growth,
                      half.z + context.foot_growth});
}

/// \brief Whether the carve of the right foot's heel orbs reaches the boot of the right `k_foot`
///   part `part` (`bootCarved` on `footBox`), so its base is the carved boot, not the loft.
bool footCarved(BodyPart const& part, FrameOffsetMm joint, PartContext const& context) {
    return bootCarved(footBox(part, joint, context), bootSection(context), joint, context.heel_pods,
                      context.quality);
}

/// \brief The two layers of `part` (a centre or right-side part) in the frame of its bone, whose
///   rest joint is `joint` (`buildSuitMeshes`); with `carved_boot` (`footCarved` of a `k_foot`
///   part) the foot's base is the carved boot, else its loft; the base of a `hasAnatomy` kind and
///   of `k_head` is left empty here, `buildSuitMeshes` fills it.
SuitPartMeshes partMesh(BodyPart const& part, FrameOffsetMm joint, PartContext const& context,
                        bool carved_boot) {
    P3 const a = localPoint(part.a, joint);
    P3 const b = localPoint(part.b, joint);
    P3 const half = halfSizes(part.half_extents);
    ArmorLayout const& layout = context.layout;
    double const radius = radiusMm(part);
    switch (part.kind) {
        case BodyPartKind::k_head:
        case BodyPartKind::k_neck:
            return {.base = {}, .armor = {}};
        case BodyPartKind::k_pelvis:
            return {.base = {},
                    .armor = pelvisArmour(context.suit, part, joint, context.abdomen,
                                          context.abdomen_joint, context.hip_parts, layout,
                                          context.gender)};
        case BodyPartKind::k_thigh: {
            std::array<BodyPart, 1> const parts{part};
            return {.base = {},
                    .armor = thighChevrons(CastFrame{.parts = parts, .joint = joint}, a, b,
                                           mmD(part.end_radius), layout)};
        }
        case BodyPartKind::k_upper_arm: {
            std::array<BodyPart, 1> const parts{part};
            return {.base = {},
                    .armor = upperArmChevrons(CastFrame{.parts = parts, .joint = joint}, a, b,
                                              mmD(part.end_radius), layout)};
        }
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_ankle_joint:
            return {.base = undersuitMannequinMesh(part, joint), .armor = {}};
        case BodyPartKind::k_yoke:
            return {.base = {}, .armor = {}};
        case BodyPartKind::k_chest:
            return {.base = {},
                    .armor = context.gender == Gender::k_female
                                 ? deepFemaleChestArmour(part, joint, layout, context.suit)
                                 : chestArmour(part, joint, layout)};
        case BodyPartKind::k_abdomen:
            return {.base = {}, .armor = abdomenArmour(part, joint, layout)};
        case BodyPartKind::k_backpack:
            return {.base = {}, .armor = {}};
        case BodyPartKind::k_shoulder_joint: {
            BodyPart ball = part;
            ball.radius = static_cast<int>(std::floor(radius * k_joint_draw_share)) * mm;
            std::array<BodyPart, 2> const parts{ball, context.upper_arm};
            return {.base = sphereMesh(a, radius * k_joint_draw_share, context.quality),
                    .armor = shoulderArmour(
                        CastFrame{.parts = parts, .joint = joint}, a, radius, layout,
                        k_pauldron_rear_arc_share[static_cast<std::size_t>(context.suit)])};
        }
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_knee_joint:
            return {.base = sphereMesh(a, radius * k_joint_draw_share, context.quality),
                    .armor = {}};
        case BodyPartKind::k_hip_joint:
            return {.base = sphereMesh(a, std::min(radius, context.thigh_radius), context.quality),
                    .armor = {}};
        case BodyPartKind::k_forearm:
            return {.base = {}, .armor = forearmHullMesh(a, context.forearm_hull)};
        case BodyPartKind::k_shin:
            return {.base = {},
                    .armor = shinPlates(a, b, radius, mmD(part.end_radius), context.shin_overshoot,
                                        layout)};
        case BodyPartKind::k_foot: {
            P3 const boot{half.x + context.foot_growth, half.y + context.foot_growth,
                          half.z + context.foot_growth};
            MeshTone const tone = context.skin_boot ? MeshTone::k_undersuit : MeshTone::k_primary;
            EntityMeshData base =
                carved_boot ? buildCarvedBootMesh(bootBox(a, boot), bootSection(context), joint,
                                                  context.heel_pods, context.quality, tone)
                : context.skin_boot  ? footSkinMesh(a, boot, context.quality, tone, false)
                : context.round_boot ? footSkinMesh(a, boot, context.quality, tone, true)
                                     : footMesh(a, boot);
            return {.base = std::move(base),
                    .armor = layout.boot_shell ? bootShell(a, boot, layout) : EntityMeshData{}};
        }
    }
    return {};
}

/// \brief The signed model axis nearest `direction` (ties: `y` before `z` before `x`).
MeshAxis nearestMeshAxis(P3 const& direction) {
    double const ax = std::fabs(direction.x);
    double const ay = std::fabs(direction.y);
    double const az = std::fabs(direction.z);
    if (ay >= az && ay >= ax) return direction.y >= 0.0 ? MeshAxis::k_pos_y : MeshAxis::k_neg_y;
    if (az >= ax) return direction.z >= 0.0 ? MeshAxis::k_pos_z : MeshAxis::k_neg_z;
    return direction.x >= 0.0 ? MeshAxis::k_pos_x : MeshAxis::k_neg_x;
}

/// \brief The axis the scale mail of `part` (a centre or right part of a `scaleMailCovers` kind,
///   rest joint `joint`) runs along: `k_neg_y` for the neck and the torso, the signed model axis
///   nearest the rest direction `b - a` for the limbs.
MeshAxis mailAxis(BodyPart const& part, FrameOffsetMm joint) {
    bool const limb = part.kind == BodyPartKind::k_upper_arm ||
                      part.kind == BodyPartKind::k_forearm || part.kind == BodyPartKind::k_thigh ||
                      part.kind == BodyPartKind::k_shin;
    if (!limb) return MeshAxis::k_neg_y;
    return nearestMeshAxis(localPoint(part.b, joint) - localPoint(part.a, joint));
}

/// \brief The box in which the mail of `suit`'s anvil maps flat per face, body frame: the anvil
///   (`spineAnvil`) from the pack's top up, grown by `2 k_pack_shell_mm` in `|right|`, to the rear
///   and up and by `k_pack_shell_mm` in front; nullopt on a suit without an anvil.
std::optional<SkinBox> anvilSkinBox(suit::SuitType suit) {
    std::optional<SpineAnvil> const anvil = spineAnvil(suit);
    if (!anvil.has_value()) return std::nullopt;
    BodyLandmarks const landmarks = bodyLandmarks(suitGeometry(suit).body_proportions);
    double const t = k_pack_shell_mm;
    double const x = anvil->half_width + (2.0 * t);
    return SkinBox{
        .low = {-x, mmD(landmarks.backpack_rear) - (2.0 * t), mmD(landmarks.backpack_top)},
        .high = {x, anvil->front + t, anvil->top + (2.0 * t)}};
}

/// \brief `mesh` mirrored in `x` (`mirroredInX`) with every mail tone's axis mirrored too:
///   `k_pos_x` and `k_neg_x` swap.
EntityMeshData mirroredPart(EntityMeshData const& mesh) {
    EntityMeshData mirrored = mirroredInX(mesh);
    for (EntityVertex& vertex : mirrored.vertices) {
        std::optional<MeshAxis> const axis = mailAxisOf(vertex.tone);
        if (!axis.has_value()) continue;
        vertex.skin_ring[1] = -vertex.skin_ring[1];
        if (*axis == MeshAxis::k_pos_x) {
            vertex.tone = mailTone(paletteToneOf(vertex.tone), MeshAxis::k_neg_x);
        } else if (*axis == MeshAxis::k_neg_x) {
            vertex.tone = mailTone(paletteToneOf(vertex.tone), MeshAxis::k_pos_x);
        }
    }
    return mirrored;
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

EntityMeshData buildTubeShell(TubeShellShape const& shell) {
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
    double const end_radius = shell.end_radius > 0.0f ? shell.end_radius : shell.radius;
    bool const conic = end_radius != radius;
    double const thickness = shell.thickness;
    double const half_arc = std::numbers::pi * static_cast<double>(shell.arc);
    double const start_point = shell.start_point;
    auto const profile = [&](double theta) {
        return -start_point * (1.0 - (std::fabs(theta) / half_arc));
    };
    auto const radial = [&](double theta) {
        return (side * std::cos(theta)) + (side_normal * std::sin(theta));
    };
    auto const at_along = [&](P3 const& edge, double along) {
        if (!conic) return edge;
        return edge * ((radius + ((end_radius - radius) * along / length)) / radius);
    };
    EntityMeshData mesh;
    for (int k = 0; k < shell.facets; ++k) {
        double const theta0 = -half_arc + (2.0 * half_arc * k / shell.facets);
        double const theta1 = -half_arc + (2.0 * half_arc * (k + 1) / shell.facets);
        P3 const out = radial((theta0 + theta1) / 2.0);
        P3 const edge0 = radial(theta0) * radius;
        P3 const edge1 = radial(theta1) * radius;
        P3 const inset = out * -thickness;
        double const s0 = profile(theta0);
        double const s1 = profile(theta1);
        std::array<P3, 4> const outer{start + (axis * s0) + at_along(edge0, s0),
                                      start + (axis * s1) + at_along(edge1, s1),
                                      start + (axis * length) + at_along(edge1, length),
                                      start + (axis * length) + at_along(edge0, length)};
        appendMesh(mesh, prismMesh(outer, inset, out, shell.tone));
    }
    return mesh;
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

EntityMeshData buildThrusterOrb(float radius, render::MeshQuality quality) {
    if (!(radius > 0.0f)) return {};
    double const r = radius;
    double const rim_polar = std::acos(k_pod_rim_height_share);
    double const rim_angle =
        std::atan2(k_pod_outlet_radius_share, k_pod_cut_center_share - k_pod_rim_height_share);
    int const segments = render::segmentsAround(r, quality);
    int const ball_rings = render::bandsOverArc(r, std::numbers::pi - rim_polar, quality);
    int const dish_rings = render::bandsOverArc(k_pod_cut_radius_share * r, rim_angle, quality);
    P3 const up{0.0, 0.0, 1.0};
    P3 const first{1.0, 0.0, 0.0};
    P3 const second{0.0, 1.0, 0.0};
    auto const azimuth = [segments](int j) { return 2.0 * std::numbers::pi * j / segments; };
    EntityMeshData mesh;
    auto const add_vertex = [&](P3 const& p, P3 const& normal, MeshTone tone) {
        mesh.vertices.push_back(EntityVertex{.position = toFloat3(p),
                                             .normal = toFloat3(unitOrZero(normal)),
                                             .tone = static_cast<std::uint32_t>(tone)});
    };
    std::vector<P3> rim;
    for (int ring = 0; ring < ball_rings; ++ring) {
        for (int j = 0; j < segments; ++j) {
            P3 const p = spherePoint(
                P3{}, r, up, first, second,
                rim_polar + ((std::numbers::pi - rim_polar) * ring / ball_rings), azimuth(j));
            if (ring == 0) rim.push_back(p);
            add_vertex(p, p, MeshTone::k_undersuit);
        }
    }
    add_vertex(P3{0.0, 0.0, -r}, P3{0.0, 0.0, -1.0}, MeshTone::k_undersuit);
    auto const ball = [segments](int ring, int j) {
        return static_cast<std::uint32_t>((ring * segments) + (j % segments));
    };
    auto const ball_pole = static_cast<std::uint32_t>(ball_rings * segments);
    std::vector<std::array<std::uint32_t, 3>> triangles;
    for (int ring = 0; ring + 1 < ball_rings; ++ring) {
        for (int j = 0; j < segments; ++j) {
            triangles.push_back({ball(ring, j), ball(ring + 1, j), ball(ring + 1, j + 1)});
            triangles.push_back({ball(ring, j), ball(ring + 1, j + 1), ball(ring, j + 1)});
        }
    }
    for (int j = 0; j < segments; ++j) {
        triangles.push_back({ball(ball_rings - 1, j), ball_pole, ball(ball_rings - 1, j + 1)});
    }
    P3 const cut_center{0.0, 0.0, k_pod_cut_center_share * r};
    double const cut_radius = k_pod_cut_radius_share * r;
    auto const dish_base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (int ring = 0; ring < dish_rings; ++ring) {
        for (int j = 0; j < segments; ++j) {
            P3 const p =
                ring == 0 ? rim[static_cast<std::size_t>(j)]
                          : spherePoint(cut_center, cut_radius, P3{0.0, 0.0, -1.0}, first, second,
                                        rim_angle * (dish_rings - ring) / dish_rings, azimuth(j));
            add_vertex(p, cut_center - p, MeshTone::k_emissive);
        }
    }
    P3 const floor{0.0, 0.0, k_pod_outlet_depth_share * r};
    add_vertex(floor, cut_center - floor, MeshTone::k_emissive);
    auto const dish = [dish_base, segments](int ring, int j) {
        return dish_base + static_cast<std::uint32_t>((ring * segments) + (j % segments));
    };
    auto const dish_floor = static_cast<std::uint32_t>(mesh.vertices.size() - 1);
    for (int ring = 0; ring + 1 < dish_rings; ++ring) {
        for (int j = 0; j < segments; ++j) {
            triangles.push_back({dish(ring, j), dish(ring + 1, j), dish(ring + 1, j + 1)});
            triangles.push_back({dish(ring, j), dish(ring + 1, j + 1), dish(ring, j + 1)});
        }
    }
    for (int j = 0; j < segments; ++j) {
        triangles.push_back({dish(dish_rings - 1, j), dish_floor, dish(dish_rings - 1, j + 1)});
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

namespace {

/// \brief The sphere-tracing field of `surfaceHit`: the least `bodyPartOutsideMm` over `parts`
///   at `p` (axes `(right, forward, up)`).
double unionOutsideMm(std::span<BodyPart const> parts, P3 const& p) {
    double outside = std::numeric_limits<double>::infinity();
    for (BodyPart const& part : parts) {
        outside = std::min(outside, bodyPartOutsideMm(part, p.x, p.y, p.z));
    }
    return outside;
}

}  // namespace

std::optional<SurfaceHit> surfaceHit(std::span<BodyPart const> parts,
                                     std::array<double, 3> const& origin,
                                     std::array<double, 3> const& direction, double max_mm) {
    if (parts.empty()) return std::nullopt;
    return surfaceHit(
        [parts](std::array<double, 3> const& p) {
            return unionOutsideMm(parts, {p[0], p[1], p[2]});
        },
        origin, direction, max_mm);
}

void appendMesh(EntityMeshData& into, EntityMeshData const& mesh) {
    auto const offset = static_cast<std::uint32_t>(into.vertices.size());
    into.vertices.insert(into.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
    into.indices.reserve(into.indices.size() + mesh.indices.size());
    for (std::uint32_t const index : mesh.indices) into.indices.push_back(index + offset);
}

namespace {

/// \brief How far the boot's half sizes exceed the core foot box's on `suit`: `min(drawnInflation(
///   k_shin, inflation), ⌊inflation - (1 - 1 / sqrt 2) rounding⌋)`, `rounding` the drawn foot's
///   edge rounding. The second term keeps a point on an edge of the grown box (inset `inflation -
///   growth` from both faces of the drawn box) inside the drawn foot's rounded edge.
double bootGrowth(suit::SuitType suit) {
    double const inflation = mmD(suitGeometry(suit).body_proportions.inflation);
    double rounding = 0.0;
    for (BodyPart const& part : suitBody(suit)) {
        if (part.kind == BodyPartKind::k_foot) rounding = mmD(part.rounding);
    }
    return std::min(
        mmD(drawnInflation(BodyPartKind::k_shin, suitGeometry(suit).body_proportions.inflation)),
        std::floor(inflation - ((1.0 - (1.0 / std::numbers::sqrt2)) * rounding)));
}

/// \brief The MERC torso plate's column shares across a piece, outermost `k_merc_torso_span`.
constexpr double k_merc_torso_span = 0.9;
constexpr std::array<double, 5> k_merc_torso_columns{-k_merc_torso_span, -0.45, 0.0, 0.45,
                                                     k_merc_torso_span};
/// \brief The abdomen's and pelvis' column shares: narrower than the chest's, whose outer casts
///   would miss their rounded corners.
constexpr std::array<double, 5> k_merc_lower_torso_columns{-0.85, -0.45, 0.0, 0.45, 0.85};
/// \brief The forearm tube's round segments: fine enough that the tube's chords stay within 0.5 mm
///   of the circle the forearm's mounts sit on.
constexpr int k_merc_forearm_segments = 32;
/// \brief The chest ridge row's height as a share of the chest's half height.
constexpr double k_merc_chest_ridge_share = 0.1;
/// \brief The female chest gem's grid on the wearer's right half: rows top to bottom, columns from
///   the midline outward, and the grid point over the breast's apex.
constexpr int k_merc_female_chest_rows = 5;
constexpr int k_merc_female_chest_cols = 4;
constexpr int k_merc_female_apex_row = 2;
constexpr int k_merc_female_apex_col = 1;
/// \brief The gem's rim edges (both halves) and its vertices: three per triangle, two front
///   triangles per grid cell of each half, two wall triangles and one back triangle per rim edge.
constexpr int k_merc_female_rim_edges =
    2 * ((2 * (k_merc_female_chest_cols - 1)) + (k_merc_female_chest_rows - 1));
static_assert(k_merc_female_chest_plate_vertices ==
              3 * ((4 * (k_merc_female_chest_rows - 1) * (k_merc_female_chest_cols - 1)) +
                   (3 * k_merc_female_rim_edges)));
/// \brief How far above and below the breasts' centre the gem's upper and lower bust rows lie, as
///   shares of the bust's upward and downward semi-axes.
constexpr double k_merc_female_bust_upper_share = 0.75;
constexpr double k_merc_female_bust_lower_share = 0.55;
/// \brief Where the gem's column between the breast's centre and its edge lies, as a share of
///   that span.
constexpr double k_merc_female_mid_column_share = 0.6;
/// \brief How far in front of the bust's centre a flank vertex is cast from the side, as a share
///   of the bust's forward semi-axis at the row.
constexpr double k_merc_female_flank_forward_share = 0.3;
/// \brief The floor row's outer column past the breast's centre, as a share of the bust's width
///   semi-axis.
constexpr double k_merc_female_bottom_span_share = 0.5;
/// \brief The lowest the gem's floor row may lie above the chest box's bottom face, as a share of
///   the box's rounding: low enough to pass under the bust, high enough for its casts to hit.
constexpr double k_merc_female_floor_rounding_share = 0.2;
/// \brief The gem's lift fit: sample steps per facet edge, the largest lift (mm) and the
///   bisection's steps.
constexpr int k_merc_female_lift_samples = 6;
constexpr double k_merc_female_lift_max_mm = 80.0;
constexpr int k_merc_female_lift_steps = 16;
/// \brief The heavy's female chest shell: its half width past the breast's centre as a share of
///   the bust's width semi-axis, its half height as a share of the bust's upward semi-axis, how
///   steeply its outer face falls back above and below the ridge and along the wings, and the
///   lattice steps its depth is fitted on.
constexpr double k_merc_female_shell_span_share = 0.6;
constexpr double k_merc_female_shell_height_share = 0.5;
constexpr double k_merc_female_shell_rise_slope = 0.25;
constexpr double k_merc_female_shell_wing_slope = 0.3;
constexpr int k_merc_female_shell_samples = 32;
/// \brief The share of its column shares the pelvis plate keeps at its bottom row.
constexpr double k_merc_pelvis_narrowing = 0.45;
/// \brief The upper-arm tube's start as a share of the part's length.
constexpr double k_merc_upper_arm_from = 0.1;
/// \brief The heavy's coarse shell grid: rows and columns of every MERC shell.
constexpr int k_merc_shell_grid = 3;
/// \brief The cells of a MERC shell's grid, and the vertices of one `buildShellPlate` cell.
constexpr std::size_t k_merc_shell_cells = 4;
constexpr std::size_t k_plate_cell_vertices = 36;
/// \brief The MERC boot shell's foot-profile rows and across columns.
constexpr std::array<double, 3> k_merc_boot_along{0.35, 0.65, 0.95};
constexpr std::array<double, 3> k_merc_boot_across{-0.7, 0.0, 0.7};
/// \brief The MERC shin shell's rows: first row and step as shares of the shin's length.
constexpr double k_merc_shin_shell_from = 0.2;
constexpr double k_merc_shin_shell_step = 0.3;

/// \brief `rows` heights from `top` to `bottom` in equal steps.
std::vector<double> evenRows(double top, double bottom, int rows) {
    std::vector<double> heights;
    for (int i = 0; i < rows; ++i) heights.push_back(top + ((bottom - top) * i / (rows - 1)));
    return heights;
}

/// \brief The least slope (rise over run) of a torso facet, so that neighbouring facets differ
///   clearly in tone. Engineering.
constexpr double k_merc_torso_min_slope = 0.14;
/// \brief The samples per side of the grid a torso facet is fitted over.
constexpr int k_merc_fit_samples = 9;

/// \brief The two to four planes of a torso piece, in the part's box frame: the height along `+z`
///   at `(x, y)` is `peak - across |x| - (y >= y_ridge ? up (y - y_ridge) : down (y_ridge - y))`.
struct TorsoFacets {
    double peak = 0.0;
    double across = 0.0;
    double up = 0.0;
    double down = 0.0;
    double y_ridge = 0.0;
};

/// \brief The height of `facets` at `(x, y)`.
double facetHeight(TorsoFacets const& facets, double x, double y) {
    double const above = y - facets.y_ridge;
    return facets.peak - (facets.across * std::fabs(x)) -
           (above >= 0.0 ? facets.up * above : -facets.down * above);
}

/// \brief The half width of a torso piece at height `y`: `sigma_max hx(y)`, scaled linearly from 1
///   at the top height to `narrowing` at the bottom height.
double footprintAt(TorsoBox const& box, std::span<double const> heights, double sigma_max,
                   double narrowing, double y) {
    double const along = (heights.front() - y) / (heights.front() - heights.back());
    return sigma_max * (1.0 + ((narrowing - 1.0) * along)) * halfWidthAt(box, y);
}

/// \brief The planes of a torso piece over `heights`: `across` and, with a ridge row at `ridge`,
///   `up` and `down` follow the part's fall from the ridge to the piece's edge plus `t` over the
///   run, at least `k_merc_torso_min_slope`; without a ridge row one plane on each side of the
///   keel, tilted as the part's front. `peak` is the lowest that keeps the facets
///   `k_plate_seat_gap` in front of every cast sample and every front vertex of `base` inside the
///   piece's footprint, so nothing of the undersuit shows through.
TorsoFacets fitFacets(CastFrame const& frame, TorsoBox const& box, EntityMeshData const& base,
                      std::span<double const> heights, std::optional<double> const& ridge,
                      double sigma_max, double narrowing, double t) {
    auto const front_at = [&](double x, double y) {
        std::optional<SeatedPoint> const hit = frontSeat(frame, box, x, y, 0.0);
        return hit.has_value() ? std::optional<double>(hit->point.z) : std::nullopt;
    };
    double const top = heights.front();
    double const bottom = heights.back();
    double const y_ridge = ridge.value_or(top);
    auto const slope = [&](double x_0, double y_0, double x_1, double y_1) {
        std::optional<double> const from = front_at(x_0, y_0);
        std::optional<double> const to = front_at(x_1, y_1);
        double const run = std::hypot(x_1 - x_0, y_1 - y_0);
        double const fall = from.has_value() && to.has_value() ? *from - *to : 0.0;
        return std::max((fall + t) / run, k_merc_torso_min_slope);
    };
    double const x_edge = footprintAt(box, heights, sigma_max, narrowing, y_ridge);
    TorsoFacets facets{.across = slope(0.0, y_ridge, x_edge, y_ridge), .y_ridge = y_ridge};
    if (ridge.has_value()) {
        facets.up = slope(0.0, y_ridge, 0.0, top);
        facets.down = slope(0.0, y_ridge, 0.0, bottom);
    } else {
        std::optional<double> const upper = front_at(0.0, top);
        std::optional<double> const lower = front_at(0.0, bottom);
        facets.down =
            upper.has_value() && lower.has_value() ? (*upper - *lower) / (top - bottom) : 0.0;
    }
    double peak = -std::numeric_limits<double>::infinity();
    auto const keep_clear = [&](double x, double y, double z) {
        peak = std::max(peak, z + mmD(k_plate_seat_gap) - facetHeight(facets, x, y));
    };
    for (int i = 0; i < k_merc_fit_samples; ++i) {
        double const y = top + ((bottom - top) * i / (k_merc_fit_samples - 1));
        double const reach = footprintAt(box, heights, sigma_max, narrowing, y);
        for (int j = 0; j < k_merc_fit_samples; ++j) {
            double const x = reach * (-1.0 + (2.0 * j / (k_merc_fit_samples - 1)));
            std::optional<double> const z = front_at(x, y);
            if (z.has_value()) keep_clear(x, y, *z);
        }
    }
    for (EntityVertex const& vertex : base.vertices) {
        P3 const p = toP3(vertex.position) - box.center;
        if (p.z <= 0.0 || p.y > top || p.y < bottom) continue;
        if (std::fabs(p.x) <= footprintAt(box, heights, sigma_max, narrowing, p.y)) {
            keep_clear(p.x, p.y, p.z + box.center.z);
        }
    }
    facets.peak = peak;
    return facets;
}

/// \brief The closed wedge behind a grid plate: `rim` the plate grid's perimeter, counter-clockwise
///   seen along `-normal`, each point's wall running straight back along `-normal` to the plane
///   through `back` normal to `normal`, with a back face and a lid just under the plate.
///   `k_primary`. The walls continue the plate's side faces, so no background shows between plate
///   and body.
EntityMeshData plateSkirt(std::span<P3 const> rim, P3 const& normal, P3 const& back) {
    auto const behind = [&](P3 const& p) { return p - (normal * dotP(p - back, normal)); };
    P3 middle{};
    for (P3 const& p : rim) middle = middle + (p * (1.0 / static_cast<double>(rim.size())));
    std::vector<FacetedFace> faces;
    FacetedFace back_face{.corners = {}, .tone = MeshTone::k_primary};
    for (std::size_t k = 0; k < rim.size(); ++k) {
        P3 const& p = rim[k];
        P3 const& q = rim[(k + 1) % rim.size()];
        faces.push_back(FacetedFace{
            .corners = {toFloat3(p), toFloat3(behind(p)), toFloat3(behind(q)), toFloat3(q)},
            .tone = MeshTone::k_primary});
        faces.push_back(FacetedFace{.corners = {toFloat3(behind(middle)), toFloat3(p), toFloat3(q)},
                                    .tone = MeshTone::k_primary});
        faces.back().corners[0] = toFloat3(middle);
        faces.push_back(FacetedFace{
            .corners = {toFloat3(behind(middle)), toFloat3(behind(q)), toFloat3(behind(p))},
            .tone = MeshTone::k_primary});
    }
    return buildFacetedSolid(faces);
}

/// \brief The perimeter of the `rows` x `cols` grid `points` (row 0 the top, columns left to
///   right), counter-clockwise from the bottom left.
std::vector<P3> gridRim(std::vector<std::optional<SeatedPoint>> const& points, int rows, int cols) {
    auto const at = [&](int i, int j) {
        return points[static_cast<std::size_t>((i * cols) + j)]->point;
    };
    std::vector<P3> rim;
    for (int j = 0; j < cols - 1; ++j) rim.push_back(at(rows - 1, j));
    for (int i = rows - 1; i > 0; --i) rim.push_back(at(i, cols - 1));
    for (int j = cols - 1; j > 0; --j) rim.push_back(at(0, j));
    for (int i = 0; i < rows - 1; ++i) rim.push_back(at(i, 0));
    return rim;
}

/// \brief One single-layer piece of the torso plate on `box`: rows at `heights`, column `j` at
///   `σ_j s_i hx(y)` (`σ` = `columns`, `s_i` falling linearly from 1 at the top row to `narrowing`
///   at the bottom row), every grid point on `facets`, normals `+z`: each facet is one plane.
EntityMeshData mercTorsoPiece(TorsoBox const& box, TorsoFacets const& facets,
                              std::span<double const> heights, double narrowing,
                              std::array<double, 5> const& columns, double t) {
    auto const rows = static_cast<int>(heights.size());
    std::vector<std::optional<SeatedPoint>> points;
    for (int i = 0; i < rows; ++i) {
        double const y = heights[static_cast<std::size_t>(i)];
        double const share = 1.0 + ((narrowing - 1.0) * i / (rows - 1));
        for (double const sigma : columns) {
            double const x = sigma * share * halfWidthAt(box, y);
            points.push_back(SeatedPoint{
                .point = P3{box.center.x + x, box.center.y + y, facetHeight(facets, x, y)},
                .normal = P3{0.0, 0.0, 1.0}});
        }
    }
    auto const cols = static_cast<int>(columns.size());
    EntityMeshData mesh = seatedPlate(points, rows, cols, t, MeshTone::k_primary, std::nullopt);
    appendMesh(mesh, plateSkirt(gridRim(points, rows, cols), P3{0.0, 0.0, 1.0}, box.center));
    return mesh;
}

/// \brief The chest's MERC armour: the chest piece, 5 rows, then with `chest_shell` the coarse
///   double shell, parallel to the plate's facets, `k_shell_gap + t` off
///   its outer face, on `k_primary` standoffs.
EntityMeshData mercChestArmour(BodyPart const& part, FrameOffsetMm joint, double t,
                               MercArmour const& armour, EntityMeshData const& base) {
    std::array<BodyPart, 1> const parts{part};
    CastFrame const frame{.parts = parts, .joint = joint};
    TorsoBox const box = torsoBox(part, joint);
    double const top = box.half.y - (box.rounding / 4.0);
    double const bottom = -box.half.y + box.rounding;
    double const ridge = k_merc_chest_ridge_share * box.half.y;
    std::array<double, 5> const heights{top, (top + ridge) / 2.0, ridge, (ridge + bottom) / 2.0,
                                        bottom};
    TorsoFacets const facets =
        fitFacets(frame, box, base, heights, ridge, k_merc_torso_span, 1.0, t);
    EntityMeshData mesh = mercTorsoPiece(box, facets, heights, 1.0, k_merc_torso_columns, t);
    if (!armour.chest_shell) return mesh;
    double const lift = t + mmD(k_shell_gap) + t;
    ShellPlateShape shape{
        .rows = k_merc_shell_grid,
        .cols = k_merc_shell_grid,
        .thickness = static_cast<float>(2.0 * mmD(k_chest_shell_layer)),
        .layer_gap = 0.0f,
        .inset = k_shell_outer_inset,
        .standoff = static_cast<float>(lift - t),
        .standoff_half = static_cast<float>(k_shell_standoff_half_share * t),
        .tone = MeshTone::k_primary,
        .standoff_tone = MeshTone::k_primary,
        .double_layer = false,
    };
    for (double const y :
         {k_chest_shell_top_share * box.half.y, ridge, k_chest_shell_bottom_share * box.half.y}) {
        double const reach = k_chest_shell_span * halfWidthAt(box, y);
        for (int j = 0; j < k_merc_shell_grid; ++j) {
            double const x = (j - 1.0) * reach;
            shape.inner.push_back(
                toFloat3(P3{box.center.x + x, box.center.y + y, facetHeight(facets, x, y) + lift}));
            shape.normal.push_back(toFloat3(P3{0.0, 0.0, 1.0}));
        }
    }
    EntityMeshData shell = buildShellPlate(shape);
    for (std::size_t cell = 0; cell < k_merc_shell_cells; ++cell) {
        auto const first =
            shell.vertices.begin() + static_cast<std::ptrdiff_t>(cell * k_plate_cell_vertices);
        auto const last = first + static_cast<std::ptrdiff_t>(k_plate_cell_vertices);
        auto const face = std::find_if(
            first, last, [](EntityVertex const& vertex) { return vertex.normal[2] > 0.9f; });
        if (face == last) continue;
        std::array<float, 3> const outer = face->normal;
        std::for_each(first, last, [&outer](EntityVertex& vertex) {
            if (std::fabs(vertex.normal[2]) < 0.5f) vertex.normal = outer;
        });
    }
    appendMesh(mesh, shell);
    return mesh;
}

/// \brief One vertex of the female chest gem: the point of the body's surface it stands on and
///   the unit direction it is lifted along, in the bone frame.
struct GemVertex {
    P3 surface;
    P3 out;
};

/// \brief One flat facet, its corners counter-clockwise seen from outside.
struct GemTriangle {
    P3 a;
    P3 b;
    P3 c;
};

/// \brief `p` mirrored across the plane `x = mirror_x`.
P3 mirroredAcross(P3 const& p, double mirror_x) { return P3{(2.0 * mirror_x) - p.x, p.y, p.z}; }

/// \brief The facets of the gem's right half over its `k_merc_female_chest_rows` x
///   `k_merc_female_chest_cols` grid `at(row, column)` (row 0 the top, column 0 the midline): two
///   per cell, split along the diagonal that runs toward the apex grid point, so eight facets meet
///   at the apex and every other facet's long edge points at it.
template <typename At>
std::vector<GemTriangle> gemHalfFacets(At at) {
    std::vector<GemTriangle> facets;
    for (int i = 0; i + 1 < k_merc_female_chest_rows; ++i) {
        for (int j = 0; j + 1 < k_merc_female_chest_cols; ++j) {
            P3 const top_left = at(i, j);
            P3 const top_right = at(i, j + 1);
            P3 const bottom_left = at(i + 1, j);
            P3 const bottom_right = at(i + 1, j + 1);
            bool const above = i < k_merc_female_apex_row;
            bool const outward = j >= k_merc_female_apex_col;
            if (above == outward) {
                facets.push_back({top_left, bottom_left, top_right});
                facets.push_back({bottom_left, bottom_right, top_right});
            } else {
                facets.push_back({top_left, bottom_left, bottom_right});
                facets.push_back({top_left, bottom_right, top_right});
            }
        }
    }
    return facets;
}

/// \brief The largest `z` of `facets` over `(x, y)`, each facet taken as a height field over its
///   projection; nothing where no facet lies over the point.
std::optional<double> facetHeightAt(std::span<GemTriangle const> facets, double x, double y) {
    std::optional<double> height;
    for (GemTriangle const& f : facets) {
        double const d = ((f.b.y - f.c.y) * (f.a.x - f.c.x)) + ((f.c.x - f.b.x) * (f.a.y - f.c.y));
        if (std::fabs(d) < 1e-9) continue;
        double const wa = (((f.b.y - f.c.y) * (x - f.c.x)) + ((f.c.x - f.b.x) * (y - f.c.y))) / d;
        double const wb = (((f.c.y - f.a.y) * (x - f.c.x)) + ((f.a.x - f.c.x) * (y - f.c.y))) / d;
        double const wc = 1.0 - wa - wb;
        if (wa < -1e-9 || wb < -1e-9 || wc < -1e-9) continue;
        double const z = (wa * f.a.z) + (wb * f.b.z) + (wc * f.c.z);
        height = height.has_value() ? std::max(*height, z) : z;
    }
    return height;
}

/// \brief The faces of the box of half sizes `half` about `center`, `k_primary`.
void appendBoxFaces(std::vector<FacetedFace>& faces, P3 const& center, P3 const& half) {
    auto const corner = [&](double sx, double sy, double sz) {
        return toFloat3(center + P3{sx * half.x, sy * half.y, sz * half.z});
    };
    for (double const s : {-1.0, 1.0}) {
        faces.push_back(FacetedFace{
            .corners = {corner(s, -1, -1), corner(s, s, -s), corner(s, 1, 1), corner(s, -s, s)},
            .tone = MeshTone::k_primary});
        faces.push_back(FacetedFace{
            .corners = {corner(-1, s, -1), corner(-s, s, s), corner(1, s, 1), corner(s, s, -s)},
            .tone = MeshTone::k_primary});
        faces.push_back(FacetedFace{
            .corners = {corner(-1, -1, s), corner(s, -s, s), corner(1, 1, s), corner(-s, s, s)},
            .tone = MeshTone::k_primary});
    }
}

/// \brief The heavy's chest shell over the female gem `gem` (its front facets, both halves): a
///   closed slab `2 k_chest_shell_layer` thick, one calm band across both breasts that bridges the
///   valley. Its base outline spans `|x - mid_x| <= x_s`, `|y - ridge_y| <= a` (`x_s = x_b +
///   k_merc_female_shell_span_share rx`, `a = k_merc_female_shell_height_share ru`); its outer
///   face is inset by the slab's thickness on every side, so a chamfer as wide as the slab is
///   thick runs round it and outlines it from the front. Outer face at depth `Z - s_y |y -
///   ridge_y| - s_x max(|x - mid_x| - x_b, 0)`: flat between the two apexes, falling back along
///   the wings and above and below the ridge; the base lies the slab's thickness behind. `Z` is
///   the lowest that keeps the base `t + k_shell_gap` in front of the gem on a lattice of
///   `k_merc_female_shell_samples` steps each way. Two `k_primary` standoffs join the gem's apexes
///   to the base.
EntityMeshData femaleChestShell(std::span<GemTriangle const> gem, double mid_x, double ridge_y,
                                double x_b, double rx, double ru, std::array<P3, 2> const& apexes,
                                double t) {
    double const slab = 2.0 * mmD(k_chest_shell_layer);
    double const gap = t + mmD(k_shell_gap);
    double const x_s = x_b + (k_merc_female_shell_span_share * rx);
    double const a = k_merc_female_shell_height_share * ru;
    auto const fall = [&](double dx, double dy) {
        return (k_merc_female_shell_rise_slope * std::fabs(dy)) +
               (k_merc_female_shell_wing_slope * std::max(std::fabs(dx) - x_b, 0.0));
    };
    double peak = -std::numeric_limits<double>::infinity();
    for (int m = 0; m <= k_merc_female_shell_samples; ++m) {
        for (int n = 0; n <= k_merc_female_shell_samples; ++n) {
            double const dx = x_s * (-1.0 + (2.0 * m / k_merc_female_shell_samples));
            double const dy = a * (-1.0 + (2.0 * n / k_merc_female_shell_samples));
            std::optional<double> const under = facetHeightAt(gem, mid_x + dx, ridge_y + dy);
            if (under.has_value()) peak = std::max(peak, *under + gap + slab + fall(dx, dy));
        }
    }
    for (P3 const& apex : apexes) {
        peak = std::max(peak, apex.z + gap + slab + fall(apex.x - mid_x, apex.y - ridge_y));
    }
    std::array<double, 5> const base_x{-x_s, -x_b, 0.0, x_b, x_s};
    std::array<double, 3> const base_y{a, 0.0, -a};
    std::array<double, 5> const outer_x{-x_s + slab, -x_b, 0.0, x_b, x_s - slab};
    std::array<double, 3> const outer_y{a - slab, 0.0, -a + slab};
    auto const outer = [&](std::size_t r, std::size_t s) {
        return toFloat3(
            P3{mid_x + outer_x[s], ridge_y + outer_y[r], peak - fall(outer_x[s], outer_y[r])});
    };
    auto const base = [&](std::size_t r, std::size_t s) {
        return toFloat3(
            P3{mid_x + base_x[s], ridge_y + base_y[r], peak - slab - fall(base_x[s], base_y[r])});
    };
    std::vector<FacetedFace> faces;
    auto const add = [&](std::array<float, 3> const& p, std::array<float, 3> const& q,
                         std::array<float, 3> const& r, std::array<float, 3> const& s) {
        faces.push_back(FacetedFace{.corners = {p, q, r, s}, .tone = MeshTone::k_primary});
    };
    for (std::size_t r = 0; r + 1 < base_y.size(); ++r) {
        for (std::size_t s = 0; s + 1 < base_x.size(); ++s) {
            add(outer(r, s), outer(r + 1, s), outer(r + 1, s + 1), outer(r, s + 1));
            add(base(r, s), base(r, s + 1), base(r + 1, s + 1), base(r + 1, s));
        }
    }
    std::size_t const last_row = base_y.size() - 1;
    std::size_t const last_col = base_x.size() - 1;
    for (std::size_t s = 0; s < last_col; ++s) {
        add(outer(0, s), outer(0, s + 1), base(0, s + 1), base(0, s));
        add(outer(last_row, s + 1), outer(last_row, s), base(last_row, s), base(last_row, s + 1));
    }
    for (std::size_t r = 0; r < last_row; ++r) {
        add(outer(r + 1, last_col), base(r + 1, last_col), base(r, last_col), outer(r, last_col));
        add(outer(r, 0), base(r, 0), base(r + 1, 0), outer(r + 1, 0));
    }
    double const post = k_shell_standoff_half_share * t;
    for (P3 const& apex : apexes) {
        double const from = apex.z - t;
        double const to = peak - slab;
        appendBoxFaces(faces, P3{apex.x, apex.y, (from + to) / 2.0},
                       P3{post, post, (to - from) / 2.0});
    }
    return buildFacetedSolid(faces);
}

/// \brief The chest's MERC armour on the female body of `suit`: a closed faceted gem over both
///   breasts with a valley between them, mirror-symmetric across the chest box's centre `x`.
///   The right half is a grid of `k_merc_female_chest_rows` x `k_merc_female_chest_cols` vertices.
///   Rows, heights relative to the box centre: `top = hy - rounding / 4`; `y_u = min(y_r +
///   k_merc_female_bust_upper_share ru, (top + y_r) / 2)`; `y_r`, the breasts' centre height; `y_r
///   - k_merc_female_bust_lower_share rd`; `floor = max(y_r - rd - blend / 4, -hy +
///   k_merc_female_floor_rounding_share rounding)`, at or below the bust's lowest point. Columns:
///   the midline, `x_b` (the breast's centre), `x_b + k_merc_female_mid_column_share (edge -
///   x_b)` and `edge`, where `edge` is `k_merc_torso_span hx(y)` on the two rows above the bust,
///   `x_b + k_merc_female_bottom_span_share rx` on the floor row and the bust's flank on the two
///   bust rows. A vertex stands on the front cast onto the chest smoothly joined with both breasts
///   (the box centre's depth on a miss), lifted along `+z`; a flank vertex stands on the cast
///   from the side toward `-x` at depth `bust centre + k_merc_female_flank_forward_share ry w`
///   (`w` the bust's width share at the row's height), lifted along the surface normal there.
///   Every vertex is lifted by one shared `lift + t`. Facets as `gemHalfFacets`, mirrored for the
///   left half. Behind its rim the gem is closed by walls back to the box centre's plane, each
///   rim point's wall ending at most `k_merc_torso_span hx(y)` from the centre `x`, and a back
///   face; a wall is two triangles, the left half's split the mirror image of the right half's.
///   With `chest_shell`, `femaleChestShell` follows.
/// \detail `lift` is the smallest value of at least `k_plate_seat_gap`, found by bisection up to
///   `k_merc_female_lift_max_mm`, with which every facet's samples (barycentric steps of `1 /
///   k_merc_female_lift_samples`) lie at least `k_plate_seat_gap + t` outside the cast surface, so
///   a plate of thickness `t` under the outer face clears the body by the seat gap.
EntityMeshData mercFemaleChestArmour(BodyPart const& part, FrameOffsetMm joint, double t,
                                     MercArmour const& armour, suit::SuitType suit) {
    std::array<BodyPart, 1> const parts{part};
    CastFrame const frame{.parts = parts, .joint = joint, .bust_of = suit};
    TorsoBox const box = torsoBox(part, joint);
    double const seat_gap = mmD(k_plate_seat_gap);
    EggForm const bust = bustForm(suit);
    double const rx = bust.radii[0];
    double const ry = bust.radii[1];
    double const ru = bust.radii[2];
    double const rd = bust.radius_down;
    double const x_b = bust.center[0] - mmD(joint.right) - box.center.x;
    double const y_r = bust.center[2] - mmD(joint.up) - box.center.y;
    double const bust_z = bust.center[1] - mmD(joint.forward);
    double const top = box.half.y - (box.rounding / 4.0);
    double const floor =
        std::max(y_r - rd - (bustBlendMm(suit) / 4.0),
                 -box.half.y + (k_merc_female_floor_rounding_share * box.rounding));
    double const y_u = std::min(y_r + (k_merc_female_bust_upper_share * ru), (top + y_r) / 2.0);
    double const y_l = y_r - (k_merc_female_bust_lower_share * rd);
    std::array<double, k_merc_female_chest_rows> const heights{top, y_u, y_r, y_l, floor};
    std::array<double, k_merc_female_chest_rows> const flank_share{
        0.0, 0.0, 1.0,
        std::sqrt(1.0 - (k_merc_female_bust_lower_share * k_merc_female_bust_lower_share)), 0.0};
    std::vector<GemVertex> grid;
    for (std::size_t i = 0; i < heights.size(); ++i) {
        double const y = heights[i];
        double const share = flank_share[i];
        bool const flank = share > 0.0;
        double const edge =
            flank ? x_b + (rx * share)
                  : (i + 1 == heights.size() ? x_b + (k_merc_female_bottom_span_share * rx)
                                             : k_merc_torso_span * halfWidthAt(box, y));
        for (double const x :
             {0.0, x_b, x_b + (k_merc_female_mid_column_share * (edge - x_b)), edge}) {
            bool const side = flank && x == edge;
            double const depth = bust_z + (k_merc_female_flank_forward_share * ry * share);
            std::optional<SeatedPoint> const hit =
                side ? seat(frame, P3{box.center.x + k_cast_distance_mm, box.center.y + y, depth},
                            P3{-1.0, 0.0, 0.0}, 0.0)
                     : frontSeat(frame, box, x, y, 0.0);
            P3 const fallback{box.center.x + x, box.center.y + y, side ? depth : box.center.z};
            P3 const along = side ? P3{1.0, 0.0, 0.0} : P3{0.0, 0.0, 1.0};
            grid.push_back(hit.has_value()
                               ? GemVertex{.surface = hit->point, .out = side ? hit->normal : along}
                               : GemVertex{.surface = fallback, .out = along});
        }
    }
    auto const lifted = [&](double lift) {
        return [&grid, lift, t](int i, int j) {
            GemVertex const& vertex =
                grid[static_cast<std::size_t>((i * k_merc_female_chest_cols) + j)];
            return vertex.surface + (vertex.out * (lift + t));
        };
    };
    std::array<double, 3> const joint_at{mmD(joint.right), mmD(joint.forward), mmD(joint.up)};
    auto const clear = [&](double lift) {
        for (GemTriangle const& f : gemHalfFacets(lifted(lift))) {
            for (int m = 0; m <= k_merc_female_lift_samples; ++m) {
                for (int n = 0; m + n <= k_merc_female_lift_samples; ++n) {
                    double const u = static_cast<double>(m) / k_merc_female_lift_samples;
                    double const v = static_cast<double>(n) / k_merc_female_lift_samples;
                    P3 const p = (f.a * (1.0 - u - v)) + (f.b * u) + (f.c * v);
                    double const outside = frameOutsideMm(
                        frame, {p.x + joint_at[0], p.z + joint_at[1], p.y + joint_at[2]});
                    if (outside < seat_gap + t) return false;
                }
            }
        }
        return true;
    };
    double lift = seat_gap;
    if (!clear(lift)) {
        double low = seat_gap;
        double high = k_merc_female_lift_max_mm;
        for (int step = 0; step < k_merc_female_lift_steps; ++step) {
            double const middle = (low + high) / 2.0;
            (clear(middle) ? high : low) = middle;
        }
        lift = high;
    }
    auto const at = lifted(lift);
    double const mid_x = box.center.x;
    std::vector<GemTriangle> gem = gemHalfFacets(at);
    std::size_t const half_count = gem.size();
    for (std::size_t k = 0; k < half_count; ++k) {
        gem.push_back({mirroredAcross(gem[k].a, mid_x), mirroredAcross(gem[k].c, mid_x),
                       mirroredAcross(gem[k].b, mid_x)});
    }
    std::vector<P3> rim;
    int const last_row = k_merc_female_chest_rows - 1;
    int const last_col = k_merc_female_chest_cols - 1;
    for (int j = 0; j < last_col; ++j) rim.push_back(at(last_row, j));
    for (int i = last_row; i > 0; --i) rim.push_back(at(i, last_col));
    for (int j = last_col; j > 0; --j) rim.push_back(at(0, j));
    std::size_t const right_count = rim.size();
    rim.push_back(at(0, 0));
    for (std::size_t k = right_count; k > 1; --k) {
        rim.push_back(mirroredAcross(rim[k - 1], mid_x));
    }
    auto const root = [&](P3 const& p) {
        double const y = std::clamp(p.y - box.center.y, -box.half.y, box.half.y);
        double const reach = k_merc_torso_span * halfWidthAt(box, y);
        return P3{mid_x + std::clamp(p.x - mid_x, -reach, reach), p.y, box.center.z};
    };
    P3 middle{};
    for (P3 const& p : rim) middle = middle + (root(p) * (1.0 / static_cast<double>(rim.size())));
    std::vector<FacetedFace> faces;
    auto const add = [&](P3 const& a, P3 const& b, P3 const& c) {
        faces.push_back(FacetedFace{.corners = {toFloat3(a), toFloat3(b), toFloat3(c)},
                                    .tone = MeshTone::k_primary});
    };
    for (GemTriangle const& f : gem) add(f.a, f.b, f.c);
    for (std::size_t k = 0; k < rim.size(); ++k) {
        P3 const& p = rim[k];
        P3 const& q = rim[(k + 1) % rim.size()];
        if (k < rim.size() / 2) {
            add(p, root(p), root(q));
            add(p, root(q), q);
        } else {
            add(p, root(p), q);
            add(q, root(p), root(q));
        }
        add(middle, root(q), root(p));
    }
    EntityMeshData mesh = buildFacetedSolid(faces);
    if (!armour.chest_shell) return mesh;
    std::array<P3, 2> const apexes{
        at(k_merc_female_apex_row, k_merc_female_apex_col),
        mirroredAcross(at(k_merc_female_apex_row, k_merc_female_apex_col), mid_x)};
    appendMesh(mesh, femaleChestShell(gem, mid_x, box.center.y + y_r, x_b, rx, ru, apexes, t));
    return mesh;
}

/// \brief The shoulder's MERC armour (centre `center`, core radius `radius`) in the cap frame: a
///   flat two-plane roof, ridge over the top, 3 rows x 3 columns, rows at `0.9 B_y`, `-0.1 B_y`,
///   `-1.1 B_y`, columns `u = (-1 + j) w` across, `w = sin(0.4 π) radius`. Its height `P - a |u|`
///   along the cap normal has `a` at least `k_merc_torso_min_slope` and at least `t / w`; `P` is
///   the lowest that keeps it `k_plate_seat_gap` over the largest solid under the footprint:
///   `frame`'s parts sampled on a 9 x 9 grid. Closed by `plateSkirt` down to the joint's centre.
///   With `shoulder_shell` a single slab `2 t` thick on the same planes, a gap `t + k_shell_gap`
///   off the plate's outer face.
EntityMeshData mercShoulderArmour(CastFrame const& frame, P3 const& center, double radius, double t,
                                  MercArmour const& armour, ArmorLayout const& layout) {
    P3 const facing = unitOrZero(k_cap_normal);
    P3 const across = orthogonalUnit(P3{0.0, 0.0, -1.0}, facing);
    CapFrame const cap{.normal = facing, .along = crossP(facing, across), .across = across};
    double const half_y = radius * k_pauldron_half_y_share;
    double const top = k_shoulder_shell_top_share * half_y;
    double const bottom = k_shoulder_shell_bottom_share * half_y;
    double const width = std::sin(k_pauldron_half_arc) * radius;
    double const slope = std::max(k_merc_torso_min_slope, t / width);
    double peak = -std::numeric_limits<double>::infinity();
    for (int i = 0; i < k_merc_fit_samples; ++i) {
        double const v = top + ((bottom - top) * i / (k_merc_fit_samples - 1));
        for (int j = 0; j < k_merc_fit_samples; ++j) {
            double const u = width * (-1.0 + (2.0 * j / (k_merc_fit_samples - 1)));
            P3 const start =
                center + (cap.across * u) + (cap.along * v) + (cap.normal * k_cast_distance_mm);
            std::optional<SeatedPoint> const hit = seat(frame, start, cap.normal * -1.0, 0.0);
            if (!hit.has_value()) continue;
            peak = std::max(peak, dotP(hit->point - center, cap.normal) + mmD(k_plate_seat_gap) +
                                      (slope * std::fabs(u)));
        }
    }
    auto const grid = [&](double lift) {
        std::vector<std::optional<SeatedPoint>> points;
        for (double const v : evenRows(top, bottom, k_merc_shell_grid)) {
            for (int j = 0; j < k_merc_shell_grid; ++j) {
                double const u = (j - 1.0) * width;
                points.push_back(
                    SeatedPoint{.point = center + (cap.across * u) + (cap.along * v) +
                                         (cap.normal * (peak + lift - (slope * std::fabs(u)))),
                                .normal = cap.normal});
            }
        }
        return points;
    };
    std::vector<std::optional<SeatedPoint>> const plate = grid(0.0);
    EntityMeshData mesh = seatedPlate(plate, k_merc_shell_grid, k_merc_shell_grid, t,
                                      MeshTone::k_primary, std::nullopt);
    appendMesh(
        mesh, plateSkirt(gridRim(plate, k_merc_shell_grid, k_merc_shell_grid), cap.normal, center));
    if (!armour.shoulder_shell) return mesh;
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    for (std::optional<SeatedPoint> const& point : grid((2.0 * t) + mmD(k_shell_gap))) {
        inner.push_back(toFloat3(point->point));
        normal.push_back(toFloat3(point->normal));
    }
    ShellPlateShape shape =
        shellShape(std::move(inner), std::move(normal), t + mmD(k_shell_gap), layout);
    shape.rows = k_merc_shell_grid;
    shape.cols = k_merc_shell_grid;
    shape.thickness = static_cast<float>(2.0 * t);
    shape.double_layer = false;
    appendMesh(mesh, buildShellPlate(shape));
    return mesh;
}

/// \brief The heavy's MERC shin shell on the conic shin `a`-`b` (`radius` at `a`, `end_radius` at
///   `b`): 3 rows x 3 columns, row `i` at `x_i = L (0.2 + 0.3 i)`, column `j` at `φ_j = (-1 + j)
///   0.3 π` from `front`, each point at the round `(1 + e)(r(x_i) + t) + k_shell_gap` plus the
///   ridge rise on column 1, which clears the tube's apex; standoffs `e (r(x_1) + t) +
///   k_shell_gap`.
EntityMeshData mercShinShell(P3 const& a, P3 const& axis, P3 const& front, double length,
                             double radius, double end_radius, double t,
                             ArmorLayout const& layout) {
    P3 const across = unitOrZero(crossP(axis, front));
    double const gap = mmD(k_shell_gap);
    double const apex = 1.0 + k_merc_edge_share;
    auto const round_at = [&](double x) {
        return radius + ((end_radius - radius) * x / length) + t;
    };
    std::vector<std::array<float, 3>> inner;
    std::vector<std::array<float, 3>> normal;
    for (int i = 0; i < k_merc_shell_grid; ++i) {
        double const x = length * (k_merc_shin_shell_from + (k_merc_shin_shell_step * i));
        for (int j = 0; j < k_merc_shell_grid; ++j) {
            float const sigma = static_cast<float>(j) - 1.0f;
            double const phi = sigma * k_shin_shell_half_arc;
            double const out =
                mercRidgeOffset(static_cast<float>((apex * round_at(x)) + gap),
                                static_cast<float>(t), sigma, 1.0f, 0.0f, 0.0f, 0.0f, false);
            P3 const radial = (front * std::cos(phi)) + (across * std::sin(phi));
            inner.push_back(toFloat3(a + (axis * x) + (radial * out)));
            normal.push_back(toFloat3(radial));
        }
    }
    double const mid_x = length * (k_merc_shin_shell_from + k_merc_shin_shell_step);
    ShellPlateShape shape = shellShape(std::move(inner), std::move(normal),
                                       ((apex - 1.0) * round_at(mid_x)) + gap, layout);
    shape.rows = k_merc_shell_grid;
    shape.cols = k_merc_shell_grid;
    EntityMeshData mesh = buildShellPlate(shape);
    for (EntityVertex& vertex : mesh.vertices) {
        P3 const n = toP3(vertex.normal);
        if (std::fabs(dotP(n, axis)) < 0.7) continue;
        P3 const from_axis = toP3(vertex.position) - a;
        vertex.normal = toFloat3(unitOrZero(from_axis - (axis * dotP(from_axis, axis))));
    }
    return mesh;
}

/// \brief The edged tube along the unit `axis` from `a`, between the along-coordinates `from` and
///   `to`, of outer round radii `radius_from` and `radius_to`, its ridge along `edge`.
EdgedTubeShape mercTube(P3 const& a, P3 const& axis, double from, double to, double radius_from,
                        double radius_to, P3 const& edge, double t) {
    return EdgedTubeShape{.start = toFloat3(a + (axis * from)),
                          .end = toFloat3(a + (axis * to)),
                          .edge = toFloat3(edge),
                          .radius = static_cast<float>(radius_from),
                          .end_radius = static_cast<float>(radius_to),
                          .thickness = static_cast<float>(t)};
}

/// \brief The MERC armour of `part` (a centre or right-side part of `suit`) in the frame of its
///   bone, whose rest joint is `joint` (`buildSuitMeshes`' `k_faceted_plates` clauses).
EntityMeshData mercPartArmour(BodyPart const& part, FrameOffsetMm joint, PartContext const& context,
                              suit::SuitType suit, EntityMeshData const& base) {
    MercArmour const armour = mercArmour(suit);
    P3 const a = localPoint(part.a, joint);
    P3 const b = localPoint(part.b, joint);
    P3 const half = halfSizes(part.half_extents);
    double const t = thicknessMm(context.layout);
    double const seat_gap = mmD(k_plate_seat_gap);
    double const radius = radiusMm(part);
    double const end_radius = mmD(part.end_radius);
    double const length = lengthP(b - a);
    P3 const axis = unitOrZero(b - a);
    auto const cone = [&](double x) { return radius + ((end_radius - radius) * x / length); };
    double const end_inset = std::min(k_band_end_inset_share * end_radius, length / 3.0);
    auto const seated_tube = [&](double from, double to, P3 const& edge) {
        return mercTube(a, axis, from, to, cone(from) + seat_gap + t, cone(to) + seat_gap + t, edge,
                        t);
    };
    switch (part.kind) {
        case BodyPartKind::k_chest:
            return context.gender == Gender::k_female
                       ? mercFemaleChestArmour(part, joint, t, armour, suit)
                       : mercChestArmour(part, joint, t, armour, base);
        // ISSUE 26-12-18-03 the female pelvis plate's top stands proud of the abdomen plate
        case BodyPartKind::k_abdomen:
        case BodyPartKind::k_pelvis: {
            bool const abdomen = part.kind == BodyPartKind::k_abdomen;
            if (!(abdomen ? armour.abdomen_plate : armour.pelvis_plate)) return {};
            std::array<BodyPart, 1> const parts{part};
            TorsoBox const box = torsoBox(part, joint);
            std::vector<double> const heights =
                abdomen ? evenRows(box.half.y - (box.rounding / 4.0), -box.half.y + t, 3)
                        : evenRows(box.half.y - t, -box.half.y + (2.0 * t), 3);
            double const narrowing = abdomen ? 1.0 : k_merc_pelvis_narrowing;
            TorsoFacets const facets = fitFacets(
                CastFrame{.parts = parts,
                          .joint = joint,
                          .seat_of = abdomen ? std::nullopt : std::optional(suit),
                          .gender = context.gender},
                box, base, heights, std::nullopt, k_merc_lower_torso_columns.back(), narrowing, t);
            return mercTorsoPiece(box, facets, heights, narrowing, k_merc_lower_torso_columns, t);
        }
        case BodyPartKind::k_shoulder_joint: {
            if (!armour.shoulder_plates) return {};
            BodyPart ball = part;
            ball.radius = static_cast<int>(std::floor(radius * k_joint_draw_share)) * mm;
            BodyPart tube_top = context.core_upper_arm;
            double const arm_radius = radiusMm(tube_top);
            double const lift = seat_gap + t + (k_merc_edge_share * (arm_radius + seat_gap + t));
            tube_top.radius = static_cast<int>(std::ceil(arm_radius + lift)) * mm;
            std::array<BodyPart, 2> const parts{ball, tube_top};
            return mercShoulderArmour(CastFrame{.parts = parts, .joint = joint}, a, radius, t,
                                      armour, context.layout);
        }
        case BodyPartKind::k_upper_arm: {
            if (!armour.upper_arms) return {};
            return buildEdgedTube(seated_tube(k_merc_upper_arm_from * length, length - end_inset,
                                              orthogonalUnit(P3{1.0, 0.0, 0.0}, axis)));
        }
        case BodyPartKind::k_thigh: {
            if (!armour.thighs) return {};
            EdgedTubeShape shape =
                seated_tube(k_thigh_plates_from * length, length - end_inset,
                            orthogonalUnit(P3{k_thigh_plate_outward, 0.0, 1.0}, axis));
            shape.arc = 0.75f;
            return buildEdgedTube(shape);
        }
        case BodyPartKind::k_forearm: {
            ForearmHull const& hull = context.forearm_hull;
            auto const mm_of = [](Length v) { return v.numerical_value_in(mm); };
            double const front = mm_of(hull.front_along);
            double const near_radius = mm_of(hull.elbow_outer_radius);
            double const far_radius = mm_of(hull.front_outer_radius);
            double const from = k_joint_draw_share * mm_of(hull.tip);
            P3 const hull_axis{hull.axis.x, hull.axis.z, hull.axis.y};
            EdgedTubeShape shape =
                mercTube(a, hull_axis, from, front,
                         near_radius + ((far_radius - near_radius) * from / front), far_radius,
                         orthogonalUnit(P3{1.0, 0.0, 0.0}, hull_axis), t);
            shape.segments = k_merc_forearm_segments;
            shape.self_glow = true;
            return buildEdgedTube(shape);
        }
        case BodyPartKind::k_shin: {
            P3 const front = orthogonalUnit(P3{0.0, 0.0, 1.0}, axis);
            EdgedTubeShape shape =
                mercTube(a, axis, radius, length, cone(radius) + t, end_radius + t, front, t);
            shape.self_glow = true;
            EntityMeshData mesh = buildEdgedTube(shape);
            if (armour.shin_shell) {
                appendMesh(mesh, mercShinShell(a, axis, front, length, radius, end_radius, t,
                                               context.layout));
            }
            return mesh;
        }
        case BodyPartKind::k_foot: {
            if (!armour.boot_shell) return {};
            P3 const boot{half.x + context.foot_growth, half.y + context.foot_growth,
                          half.z + context.foot_growth};
            return bootShellOver(a, boot, k_merc_boot_along, k_merc_boot_across, t, context.layout,
                                 false);
        }
        default:
            return {};
    }
}

/// \brief The part of a skin chain: its mesh, axis and the offset of its `t` in the chain's frame.
struct SkinLink {
    std::reference_wrapper<EntityMeshData> mesh;
    MeshAxis along = MeshAxis::k_neg_y;
    float offset = 0.0f;
};

/// \brief Joins `links` (one chain of baked parts): one mean girth, and `skin_t_mm` running on
///   across each junction, the middle of two neighbours' overlap, scaled per part by the mean
///   girth over its own. Consecutive runs on different axes are joined apart.
///   A mesh with no baked ring (empty, or of no extent across its axis) is left out.
void joinSkinChain(std::vector<SkinLink> links) {
    auto const range = [](SkinLink const& link) {
        float low = link.mesh.get().vertices.front().skin_t_mm + link.offset;
        float high = low;
        for (EntityVertex const& vertex : link.mesh.get().vertices) {
            low = std::min(low, vertex.skin_t_mm + link.offset);
            high = std::max(high, vertex.skin_t_mm + link.offset);
        }
        return std::pair<float, float>{low, high};
    };
    std::erase_if(links, [](SkinLink const& link) {
        return link.mesh.get().vertices.empty() ||
               link.mesh.get().vertices.front().skin_girth_mm <= 0.0f;
    });
    std::size_t begin = 0;
    while (begin < links.size()) {
        std::size_t end = begin + 1;
        while (end < links.size() && links[end].along == links[begin].along) ++end;
        std::span<SkinLink> run(links.data() + begin, end - begin);
        std::ranges::stable_sort(run, {}, [&](SkinLink const& link) {
            auto const [low, high] = range(link);
            return low + high;
        });
        float mean = 0.0f;
        for (SkinLink const& link : run) mean += link.mesh.get().vertices.front().skin_girth_mm;
        mean /= static_cast<float>(run.size());
        float previous_end = 0.0f;
        float placed_end = 0.0f;
        for (std::size_t i = 0; i < run.size(); ++i) {
            auto const [low, high] = range(run[i]);
            float const own = run[i].mesh.get().vertices.front().skin_girth_mm;
            float const scale = mean / own;
            float const junction = i == 0 ? low : 0.5f * (previous_end + low);
            float const start = i == 0 ? low : placed_end;
            for (EntityVertex& vertex : run[i].mesh.get().vertices) {
                vertex.skin_t_mm = start + scale * (vertex.skin_t_mm + run[i].offset - junction);
                vertex.skin_girth_mm = mean;
            }
            if (i + 1 < run.size()) {
                float const next_low = range(run[i + 1]).first;
                float const next_junction = 0.5f * (high + next_low);
                placed_end = start + scale * (next_junction - junction);
            }
            previous_end = high;
        }
        begin = end;
    }
}

}  // namespace

void bakeSkinRing(EntityMeshData& mesh, MeshAxis along) {
    if (mesh.vertices.empty()) return;
    bakeSkinRingFrom(mesh, along, mesh.vertices);
}

void bakeSkinRingFrom(EntityMeshData& mesh, MeshAxis along, std::span<EntityVertex const> outline) {
    constexpr std::size_t k_bins = 72;
    constexpr float k_tau = 6.2831853f;
    float const bin_angle = k_tau / static_cast<float>(k_bins);
    std::array<float, 3> const a = meshAxisVector(along);
    std::array<float, 3> const e2 = a[1] != 0.0f ? std::array<float, 3>{0.0f, 0.0f, 1.0f}
                                                 : std::array<float, 3>{0.0f, 1.0f, 0.0f};
    std::array<float, 3> const e1{a[1] * e2[2] - a[2] * e2[1], a[2] * e2[0] - a[0] * e2[2],
                                  a[0] * e2[1] - a[1] * e2[0]};
    auto const dot = [](std::array<float, 3> const& u, std::array<float, 3> const& v) {
        return u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
    };
    float centre1 = 0.0f;
    float centre2 = 0.0f;
    for (EntityVertex const& vertex : outline) {
        centre1 += dot(vertex.position, e1);
        centre2 += dot(vertex.position, e2);
    }
    centre1 /= static_cast<float>(outline.size());
    centre2 /= static_cast<float>(outline.size());
    auto const angle_of = [&](EntityVertex const& vertex) {
        return std::atan2(dot(vertex.position, e1) - centre1, dot(vertex.position, e2) - centre2);
    };
    std::array<float, k_bins> radius{};
    std::array<int, k_bins> count{};
    for (EntityVertex const& vertex : outline) {
        float const bin = (angle_of(vertex) + k_tau / 2.0f) / bin_angle;
        std::size_t const i = std::min(static_cast<std::size_t>(bin), k_bins - 1);
        radius[i] +=
            std::hypot(dot(vertex.position, e1) - centre1, dot(vertex.position, e2) - centre2);
        ++count[i];
    }
    float last = 0.0f;
    for (std::size_t i = 0; i < 2 * k_bins; ++i) {
        std::size_t const b = i % k_bins;
        if (i < k_bins && count[b] > 0) {
            radius[b] /= static_cast<float>(count[b]);
            last = radius[b];
        } else if (count[b] == 0) {
            radius[b] = last;
        } else {
            last = radius[b];
        }
    }
    for (int pass = 0; pass < 3; ++pass) {
        std::array<float, k_bins> const previous = radius;
        for (std::size_t i = 0; i < k_bins; ++i) {
            radius[i] = 0.25f * previous[(i + k_bins - 1) % k_bins] + 0.5f * previous[i] +
                        0.25f * previous[(i + 1) % k_bins];
        }
    }
    std::array<float, k_bins + 1> walked{};
    for (std::size_t i = 0; i < k_bins; ++i) {
        float const r0 = radius[i];
        float const r1 = radius[(i + 1) % k_bins];
        walked[i + 1] = walked[i] + std::hypot(0.5f * (r0 + r1) * bin_angle, r1 - r0);
    }
    float const girth = walked[k_bins];
    if (girth <= 0.0f) return;
    for (EntityVertex& vertex : mesh.vertices) {
        float const place = (angle_of(vertex) + k_tau / 2.0f) / bin_angle - 0.5f;
        float const whole = std::floor(place);
        float const share = place - whole;
        float s = 0.0f;
        if (whole < 0.0f) {
            s = (walked[k_bins - 1] - girth) * (1.0f - share) + walked[0] * share;
        } else {
            auto const i = std::min(static_cast<std::size_t>(whole), k_bins - 1);
            s = walked[i] * (1.0f - share) + walked[i + 1] * share;
        }
        float const phi = k_tau * s / girth;
        vertex.skin_ring = {std::cos(phi), std::sin(phi)};
        vertex.skin_girth_mm = girth;
        vertex.skin_t_mm = dot(vertex.position, a);
    }
}

namespace {

/// \brief Gives every vertex of `mesh` past `end` along `start -> end` the plain undersuit tone.
void clearSkinPastEnd(EntityMeshData& mesh, P3 const& start, P3 const& end) {
    P3 const axis{end.x - start.x, end.y - start.y, end.z - start.z};
    for (EntityVertex& vertex : mesh.vertices) {
        double const past = ((vertex.position[0] - end.x) * axis.x) +
                            ((vertex.position[1] - end.y) * axis.y) +
                            ((vertex.position[2] - end.z) * axis.z);
        if (past > 0.0) vertex.tone = static_cast<std::uint32_t>(MeshTone::k_undersuit);
    }
}

/// \brief One grid point of a CORE dome before relaxing, in the bone frame: the spoke the point
///   slides on (`origin`, unit `direction`) and `floor`, the least height along it.
struct DomeSpoke {
    P3 origin;
    P3 direction;
    double floor = 0.0;
};

/// \brief The Jacobi passes that stretch a dome over its floor, and the free passes after them
///   that round the creases where it leaves the floor.
constexpr int k_dome_stretch_passes = 800;
constexpr int k_dome_ease_passes = 8;
/// \brief A site's footprint shares and its rise as a share of its stated size. Chest: half
///   widths over `hx` and `hy`, centre height over `hy`, rise over `hz`.
constexpr double k_dome_chest_share_x = 0.7;
constexpr double k_dome_chest_share_y = 0.55;
constexpr double k_dome_chest_centre_y = 0.15;
constexpr double k_dome_chest_rise = 0.12;
/// \brief Shoulder: the half arc about the cap normal (radians), rise over the joint's radius.
constexpr double k_dome_shoulder_arc = 0.22 * std::numbers::pi;
constexpr double k_dome_shoulder_rise = 0.1;
/// \brief Shin: centre and half reach along the length, half arc (radians) about the axis, rise
///   over the radius at the centre.
constexpr double k_dome_shin_centre = 0.45;
constexpr double k_dome_shin_reach = 0.3;
constexpr double k_dome_shin_arc = 0.3 * std::numbers::pi;
constexpr double k_dome_shin_rise = 0.25;
/// \brief Boot: centre and half reach along the profile, across share, rise over the half height.
constexpr double k_dome_boot_centre = 0.7;
constexpr double k_dome_boot_reach = 0.2;
constexpr double k_dome_boot_across = 0.5;
constexpr double k_dome_boot_rise = 0.2;

/// \brief Settling a cast spoke onto the true gap: step (mm), most steps, the `outside` it never
///   goes under (mm), and the least gradient length a first-order distance divides by.
constexpr double k_dome_settle_step_mm = 0.5;
constexpr int k_dome_settle_steps = 120;
constexpr double k_dome_settle_stop_mm = 0.5;
constexpr double k_dome_least_slope = 0.05;
/// \brief A signed distance bound in the body frame, `(right, forward, up)`.
using BodyOutside = std::function<double(std::array<double, 3> const&)>;

/// \brief The first-order true distance of `p` from the zero set of `outside`: `outside` over the
///   length of its central-difference gradient (half step 0.5 mm). The bounds a skin is made of
///   fall short of the distance off an ellipsoid's smallest axis; this undoes that near the
///   surface.
double firstOrderDistance(BodyOutside const& outside, std::array<double, 3> const& p) {
    double constexpr k_half = 0.5;
    auto const slope = [&](std::size_t axis) {
        std::array<double, 3> high = p;
        std::array<double, 3> low = p;
        high[axis] += k_half;
        low[axis] -= k_half;
        return (outside(high) - outside(low)) / (2.0 * k_half);
    };
    double const length = std::hypot(slope(0), slope(1), slope(2));
    return outside(p) / std::max(length, k_dome_least_slope);
}

/// \brief The spoke from `origin` along the unit `direction` (bone frame, rest joint `joint`) with
///   its floor where it first stands `lift` off `outside`, cast in from `k_cast_distance_mm` out,
///   then settled inward in steps of `k_dome_settle_step_mm` while the next step's
///   `firstOrderDistance` stays at least `lift` and its `outside` above `k_dome_settle_stop_mm`;
///   nothing on a miss.
std::optional<DomeSpoke> castSpoke(BodyOutside const& outside, FrameOffsetMm joint,
                                   P3 const& origin, P3 const& direction, double lift) {
    double const jr = mmD(joint.right);
    double const jf = mmD(joint.forward);
    double const ju = mmD(joint.up);
    P3 const start = origin + (direction * k_cast_distance_mm);
    std::optional<SurfaceHit> const hit =
        surfaceHit([&](std::array<double, 3> const& p) { return outside(p) - lift; },
                   {start.x + jr, start.z + jf, start.y + ju},
                   {-direction.x, -direction.z, -direction.y}, 2.0 * k_cast_distance_mm);
    if (!hit.has_value()) return std::nullopt;
    std::array<double, 3> settled = hit->point;
    for (int step = 0; step < k_dome_settle_steps; ++step) {
        std::array<double, 3> const next{settled[0] - (k_dome_settle_step_mm * direction.x),
                                         settled[1] - (k_dome_settle_step_mm * direction.z),
                                         settled[2] - (k_dome_settle_step_mm * direction.y)};
        if (firstOrderDistance(outside, next) < lift || outside(next) <= k_dome_settle_stop_mm) {
            break;
        }
        settled = next;
    }
    P3 const point{settled[0] - jr, settled[2] - ju, settled[1] - jf};
    return DomeSpoke{
        .origin = origin, .direction = direction, .floor = dotP(point - origin, direction)};
}

/// \brief One relaxing pass of the heights `height` of a polar grid (`DomeShellShape`'s order):
///   each point takes the polar Laplacian's mean of its neighbours, the centre its first
///   ring's mean; an outer-ring point the mean of its two neighbours on the ring with `free_rim`,
///   else it stays.
std::vector<double> relaxedDome(std::vector<double> const& height, bool free_rim) {
    int const rings = k_core_dome_rings;
    int const segments = k_core_dome_segments;
    auto const at = [&](int ring, int j) -> double {
        if (ring == 0) return height[0];
        return height[static_cast<std::size_t>(1 + ((ring - 1) * segments) +
                                               ((j + segments) % segments))];
    };
    std::vector<double> relaxed(height.size());
    double mean = 0.0;
    for (int j = 0; j < segments; ++j) mean += at(1, j) / segments;
    relaxed[0] = mean;
    double const step = 2.0 * std::numbers::pi / segments;
    for (int ring = 1; ring <= rings; ++ring) {
        double const around = 1.0 / (ring * ring * step * step);
        double const skew = 1.0 / (2.0 * ring);
        for (int j = 0; j < segments; ++j) {
            std::size_t const index = static_cast<std::size_t>(1 + ((ring - 1) * segments) + j);
            double const sides = at(ring, j - 1) + at(ring, j + 1);
            double const rim = free_rim ? sides / 2.0 : at(ring, j);
            relaxed[index] = ring == rings ? rim
                                           : (((1.0 + skew) * at(ring + 1, j)) +
                                              ((1.0 - skew) * at(ring - 1, j)) + (around * sides)) /
                                                 (2.0 + (2.0 * around));
        }
    }
    return relaxed;
}

/// \brief The smooth shell over `spokes` (`DomeShellShape`'s order): the heights start on the
///   floors and are relaxed `k_dome_stretch_passes` times, kept on or above their floors and the
///   rim on its own, so the rim follows the skin and the dome stretches over the muscles and
///   bridges the grooves between them; `k_dome_ease_passes` free passes round its creases, and the
///   whole dome rises by what that took off, so every point keeps its floor. Normals from the
///   grid's differences. Thickness `k_core_dome_thickness_mm`, every vertex `k_emissive`.
DomeShellShape domeOverSpokes(std::vector<DomeSpoke> const& spokes) {
    int const rings = k_core_dome_rings;
    int const segments = k_core_dome_segments;
    std::vector<double> height;
    for (DomeSpoke const& spoke : spokes) height.push_back(spoke.floor);
    for (int pass = 0; pass < k_dome_stretch_passes; ++pass) {
        height = relaxedDome(height, false);
        for (std::size_t i = 0; i < height.size(); ++i) {
            height[i] = std::max(height[i], spokes[i].floor);
        }
    }
    for (int pass = 0; pass < k_dome_ease_passes; ++pass) height = relaxedDome(height, true);
    double shortfall = 0.0;
    for (std::size_t i = 0; i < height.size(); ++i) {
        shortfall = std::max(shortfall, spokes[i].floor - height[i]);
    }
    std::vector<P3> points;
    for (std::size_t i = 0; i < height.size(); ++i) {
        points.push_back(spokes[i].origin + (spokes[i].direction * (height[i] + shortfall)));
    }
    auto const at = [&](int ring, int j) -> P3 const& {
        if (ring == 0) return points[0];
        return points[static_cast<std::size_t>(1 + ((ring - 1) * segments) +
                                               ((j + segments) % segments))];
    };
    DomeShellShape shape{.rings = rings,
                         .segments = segments,
                         .thickness = k_core_dome_thickness_mm,
                         .tone = MeshTone::k_emissive,
                         .rim_tone = MeshTone::k_emissive};
    std::vector<P3> normals(points.size(), P3{});
    for (int ring = 1; ring <= rings; ++ring) {
        for (int j = 0; j < segments; ++j) {
            std::size_t const index = static_cast<std::size_t>(1 + ((ring - 1) * segments) + j);
            P3 const out = at(std::min(ring + 1, rings), j) - at(ring - 1, j);
            P3 const around = at(ring, j + 1) - at(ring, j - 1);
            P3 const normal = unitOrZero(crossP(out, around));
            normals[index] = dotP(normal, spokes[index].direction) < 0.0 ? normal * -1.0 : normal;
            normals[0] = normals[0] + (ring == 1 ? normals[index] : P3{});
        }
    }
    normals[0] = unitOrZero(normals[0]);
    for (std::size_t i = 0; i < points.size(); ++i) {
        shape.inner.push_back(toFloat3(points[i]));
        shape.normal.push_back(toFloat3(normals[i]));
    }
    return shape;
}

/// \brief The dome of a site: `spoke_at(rho, theta, lift)` for its centre and every ring point,
///   `lift = g + rise (1 - rho²)`, `g = k_core_dome_gap_mm`. Empty when a spoke is missing.
template <typename SpokeAt>
DomeShellShape coreDome(double rise, SpokeAt const& spoke_at) {
    double const gap = k_core_dome_gap_mm;
    std::vector<DomeSpoke> spokes;
    std::optional<DomeSpoke> const centre = spoke_at(0.0, 0.0, gap + rise);
    if (!centre.has_value()) return {};
    spokes.push_back(*centre);
    for (int ring = 1; ring <= k_core_dome_rings; ++ring) {
        double const rho = static_cast<double>(ring) / k_core_dome_rings;
        for (int j = 0; j < k_core_dome_segments; ++j) {
            double const theta = 2.0 * std::numbers::pi * j / k_core_dome_segments;
            std::optional<DomeSpoke> const spoke =
                spoke_at(rho, theta, gap + (rise * (1.0 - (rho * rho))));
            if (!spoke.has_value()) return {};
            spokes.push_back(*spoke);
        }
    }
    return domeOverSpokes(spokes);
}

/// \brief A breast dome's footprint as a share of the breast's semi-axes right and up: small
///   enough that the dome, its thickness included, stays on its own side of the mirror plane.
constexpr double k_dome_breast_share = 0.8;

/// \brief The dome grid over the right breast of `suit`'s female chest `part` (part `index`, rest
///   joint `joint` of its bone).
/// \detail With `B = bustForm(suit)`, `x_b = B.center[0] - joint.right` and `y_b = B.center[2] -
///   joint.up`: the spokes go along `+z` from the chest box centre's depth through `(x_b +
///   k_dome_breast_share ρ B.radii[0] cos θ, y_b + k_dome_breast_share ρ B.radii[2] sin θ)`, cast
///   outside `coreSkinOutsideMm(suit, Gender::k_female, index, ·)`, rise `k_dome_chest_rise hz`
///   as the male chest site.
DomeShellShape femaleBreastDome(suit::SuitType suit, std::size_t index, BodyPart const& part,
                                FrameOffsetMm joint) {
    TorsoBox const box = torsoBox(part, joint);
    EggForm const breast = bustForm(suit);
    double const x_b = breast.center[0] - mmD(joint.right);
    double const y_b = breast.center[2] - mmD(joint.up);
    BodyOutside const outside = [suit, index](std::array<double, 3> const& p) {
        return coreSkinOutsideMm(suit, Gender::k_female, index, p[0], p[1], p[2]);
    };
    return coreDome(k_dome_chest_rise * box.half.z, [&](double rho, double theta, double lift) {
        double const x = x_b + (k_dome_breast_share * rho * breast.radii[0] * std::cos(theta));
        double const y = y_b + (k_dome_breast_share * rho * breast.radii[2] * std::sin(theta));
        return castSpoke(outside, joint, P3{x, y, box.center.z}, P3{0.0, 0.0, 1.0}, lift);
    });
}

/// \brief The CORE heavy's dome grid of part `index` of `suit` (a centre or right part, rest joint
///   `joint` of its bone) on the body and skin of `context.gender`, empty for a part without a
///   site (`buildSuitMeshes`' clause). On the female chest: the right breast's dome
///   (`femaleBreastDome`).
DomeShellShape coreDomeShape(suit::SuitType suit, std::span<BodyPart const> body, std::size_t index,
                             FrameOffsetMm joint, PartContext const& context) {
    BodyPart const& part = body[index];
    auto const skin_of = [suit, gender = context.gender](std::size_t i) {
        return [suit, gender, i](std::array<double, 3> const& p) {
            return coreSkinOutsideMm(suit, gender, i, p[0], p[1], p[2]);
        };
    };
    P3 const a = localPoint(part.a, joint);
    switch (part.kind) {
        case BodyPartKind::k_chest: {
            if (context.gender == Gender::k_female) {
                return femaleBreastDome(suit, index, part, joint);
            }
            TorsoBox const box = torsoBox(part, joint);
            BodyOutside const outside = skin_of(index);
            return coreDome(
                k_dome_chest_rise * box.half.z, [&](double rho, double theta, double lift) {
                    double const x = rho * k_dome_chest_share_x * box.half.x * std::cos(theta);
                    double const y = (k_dome_chest_centre_y * box.half.y) +
                                     (rho * k_dome_chest_share_y * box.half.y * std::sin(theta));
                    return castSpoke(outside, joint, box.center + P3{x, y, 0.0}, P3{0.0, 0.0, 1.0},
                                     lift);
                });
        }
        case BodyPartKind::k_shoulder_joint: {
            std::size_t arm = index;
            for (std::size_t i = 0; i < body.size(); ++i) {
                if (body[i].kind == BodyPartKind::k_upper_arm && body[i].side == part.side) arm = i;
            }
            double const radius = radiusMm(part);
            BodyPart ball = part;
            ball.radius = static_cast<int>(std::floor(radius * k_joint_draw_share)) * mm;
            std::array<BodyPart, 1> const balls{ball};
            BodyOutside const skin = skin_of(arm);
            BodyOutside const outside = [&](std::array<double, 3> const& p) {
                return std::min(skin(p), bodyPartOutsideMm(balls[0], p[0], p[1], p[2]));
            };
            P3 const facing = unitOrZero(k_cap_normal);
            P3 const across = orthogonalUnit(P3{0.0, 0.0, -1.0}, facing);
            P3 const along = crossP(facing, across);
            return coreDome(
                k_dome_shoulder_rise * radius, [&](double rho, double theta, double lift) {
                    double const polar = k_dome_shoulder_arc * rho;
                    P3 const round = (across * std::cos(theta)) + (along * std::sin(theta));
                    P3 const direction = (facing * std::cos(polar)) + (round * std::sin(polar));
                    return castSpoke(outside, joint, a, direction, lift);
                });
        }
        case BodyPartKind::k_shin: {
            P3 const b = localPoint(part.b, joint);
            double const length = lengthP(b - a);
            P3 const axis = unitOrZero(b - a);
            P3 const front = orthogonalUnit(P3{0.0, 0.0, 1.0}, axis);
            P3 const side = unitOrZero(crossP(axis, front));
            double const radius = radiusMm(part);
            double const end_radius = mmD(part.end_radius);
            double const rise =
                k_dome_shin_rise * (radius + ((end_radius - radius) * k_dome_shin_centre));
            BodyOutside const outside = skin_of(index);
            return coreDome(rise, [&](double rho, double theta, double lift) {
                double const x =
                    length * (k_dome_shin_centre + (k_dome_shin_reach * rho * std::sin(theta)));
                double const phi = k_dome_shin_arc * rho * std::cos(theta);
                return castSpoke(outside, joint, a + (axis * x),
                                 (front * std::cos(phi)) + (side * std::sin(phi)), lift);
            });
        }
        case BodyPartKind::k_foot: {
            P3 const half = halfSizes(part.half_extents);
            P3 const boot{half.x + context.foot_growth, half.y + context.foot_growth,
                          half.z + context.foot_growth};
            P3 const low{a.x, a.y - boot.y, a.z - boot.z + (2.0 * boot.z * k_dome_boot_centre)};
            double const rise =
                k_dome_boot_rise * bootRingAt(bootBox(a, boot), k_dome_boot_centre).half_height;
            return coreDome(rise, [&](double rho, double theta, double lift) {
                double const along =
                    k_dome_boot_centre + (k_dome_boot_reach * rho * std::sin(theta));
                double const share = k_dome_boot_across * rho * std::cos(theta);
                BootRing const ring = bootRingAt(bootBox(a, boot), along);
                P3 const ring_center{ring.center[0], ring.center[1], ring.center[2]};
                double const up = std::sqrt(1.0 - (share * share));
                P3 const normal =
                    unitOrZero(P3{share / ring.half_width, up / ring.half_height, 0.0});
                P3 const target = ring_center +
                                  P3{share * ring.half_width, ring.half_height * up, 0.0} +
                                  (normal * lift);
                return std::optional<DomeSpoke>(DomeSpoke{.origin = low,
                                                          .direction = unitOrZero(target - low),
                                                          .floor = lengthP(target - low)});
            });
        }
        default:
            return {};
    }
}

}  // namespace

std::array<EntityMeshData, k_body_part_max> anatomyBaseMeshes(suit::SuitType suit, Gender gender,
                                                              render::SuitMeshStyle const& style) {
    bool const grown = style.armour == render::ArmourStyle::k_grown_muscle;
    std::span<BodyPart const> const body = genderCoreBody(suit, gender);
    Skeleton const& skeleton = suitSkeleton(suit);
    bool const skin = skinOnSuit(style.skin, armorLayout(suit).scale_mail);
    std::array<EntityMeshData, k_body_part_max> bases{};
    auto const joint_of = [&](BodyPart const& part) {
        return skeleton.joint[toUnderlying(bodyPartBones(part.kind, part.side).bone)];
    };
    for (std::size_t i = 0; i < body.size() && i < bases.size(); ++i) {
        BodyPart const& part = body[i];
        if (part.side == BodySide::k_left || !hasAnatomy(part.kind)) continue;
        FrameOffsetMm const joint = joint_of(part);
        bases[i] = grown ? buildCoreSkinPartMesh(suit, gender, i)
                         : buildUndersuitPartMesh(suit, gender, i);
        if (skin && scaleMailCovers(part.kind)) {
            std::uint32_t const tone = mailTone(MeshTone::k_undersuit, mailAxis(part, joint));
            for (EntityVertex& vertex : bases[i].vertices) vertex.tone = tone;
            bakeSkinRing(bases[i], mailAxis(part, joint));
            if (grown && part.kind == BodyPartKind::k_forearm) {
                clearSkinPastEnd(bases[i], localPoint(part.a, joint), localPoint(part.b, joint));
            }
        }
    }
    auto const join_kinds = [&](std::initializer_list<BodyPartKind> kinds) {
        std::vector<SkinLink> links;
        for (std::size_t i = 0; i < body.size() && i < bases.size(); ++i) {
            BodyPart const& part = body[i];
            if (part.side == BodySide::k_left) continue;
            if (std::ranges::find(kinds, part.kind) == kinds.end()) continue;
            if (!skin || !scaleMailCovers(part.kind)) continue;
            FrameOffsetMm const joint = joint_of(part);
            MeshAxis const along = mailAxis(part, joint);
            P3 const shift = localPoint(part.a, FrameOffsetMm{}) - localPoint(part.a, joint);
            std::array<float, 3> const a = meshAxisVector(along);
            links.push_back(
                SkinLink{std::ref(bases[i]), along,
                         static_cast<float>(shift.x * a[0] + shift.y * a[1] + shift.z * a[2])});
        }
        joinSkinChain(std::move(links));
    };
    join_kinds({BodyPartKind::k_neck, BodyPartKind::k_yoke, BodyPartKind::k_chest,
                BodyPartKind::k_abdomen, BodyPartKind::k_pelvis});
    if (!grown) join_kinds({BodyPartKind::k_thigh, BodyPartKind::k_shin});
    std::optional<SkinBox> const anvil_box = anvilSkinBox(suit);
    for (std::size_t i = 0; i < body.size() && i < bases.size(); ++i) {
        BodyPart const& part = body[i];
        bool const torso = part.kind == BodyPartKind::k_neck || part.kind == BodyPartKind::k_yoke ||
                           part.kind == BodyPartKind::k_chest ||
                           part.kind == BodyPartKind::k_abdomen ||
                           part.kind == BodyPartKind::k_pelvis;
        if ((!torso && part.kind != BodyPartKind::k_upper_arm) || part.side == BodySide::k_left) {
            continue;
        }
        if (!skin || !scaleMailCovers(part.kind)) continue;
        // ISSUE 26-12-01-04 DEEP light: the torso draws no scale pattern
        planeMapSkin(bases[i], joint_of(part),
                     part.kind == BodyPartKind::k_chest ? anvil_box : std::optional<SkinBox>{});
    }
    for (std::size_t i = 0; i < body.size() && i < bases.size(); ++i) {
        if (body[i].side != BodySide::k_left || !hasAnatomy(body[i].kind)) continue;
        bases[i] = mirroredPart(bases[rightTwin(body, i)]);
    }
    return bases;
}

std::array<SuitPartMeshes, k_body_part_max> buildSuitMeshes(suit::SuitType suit,
                                                            render::SuitMeshStyle const& style,
                                                            render::MeshQuality quality) {
    return buildSuitMeshes(suit, Gender::k_male, style, quality);
}

std::array<SuitPartMeshes, k_body_part_max> buildSuitMeshes(suit::SuitType suit, Gender gender,
                                                            render::SuitMeshStyle const& style,
                                                            render::MeshQuality quality,
                                                            SuitPackBuild pack) {
    std::span<BodyPart const> const body = genderCoreBody(suit, gender);
    Skeleton const& skeleton = suitSkeleton(suit);
    double thigh_radius = 0.0;
    ArmorLayout const layout = armorLayout(suit);
    BodyPart upper_arm{};
    BodyPart core_upper_arm{};
    std::array<BodyPart, 2> hip_parts{};
    BodyPart abdomen{};
    for (BodyPart const& part : genderBody(suit, gender)) {
        if (part.kind == BodyPartKind::k_upper_arm && part.side == BodySide::k_right) {
            upper_arm = part;
        }
    }
    for (BodyPart const& part : body) {
        if (part.kind == BodyPartKind::k_thigh && part.side == BodySide::k_right) {
            thigh_radius = radiusMm(part);
            hip_parts[1] = part;
        }
        if (part.kind == BodyPartKind::k_abdomen) abdomen = part;
        if (part.kind == BodyPartKind::k_upper_arm && part.side == BodySide::k_right) {
            core_upper_arm = part;
        }
    }
    for (BodyPart const& part : body) {
        if (part.kind == BodyPartKind::k_hip_joint && part.side == BodySide::k_right) {
            hip_parts[0] = part;
            hip_parts[0].radius =
                static_cast<int>(std::floor(std::min(radiusMm(part), thigh_radius))) * mm;
        }
    }
    std::vector<ThrusterGeometry> heel_pods;
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        bool const heel =
            pod.role == ThrusterRole::k_heel_outer || pod.role == ThrusterRole::k_heel_inner;
        if (heel && pod.side == ThrusterSide::k_right) heel_pods.push_back(pod);
    }
    PartContext const context{.suit = suit,
                              .layout = layout,
                              .forearm_hull = forearmHull(suit, BodySide::k_right),
                              .thigh_radius = thigh_radius,
                              .shin_overshoot = armorOvershoot(suit, BodyPartKind::k_shin),
                              .foot_growth = bootGrowth(suit),
                              .skin_boot = style.armour == render::ArmourStyle::k_grown_muscle,
                              .round_boot = style.armour == render::ArmourStyle::k_scale_plates,
                              .quality = quality,
                              .upper_arm = upper_arm,
                              .core_upper_arm = core_upper_arm,
                              .hip_parts = hip_parts,
                              .abdomen = abdomen,
                              .abdomen_joint = skeleton.joint[toUnderlying(
                                  bodyPartBones(BodyPartKind::k_abdomen, BodySide::k_center).bone)],
                              .heel_pods = std::move(heel_pods),
                              .gender = gender};
    bool const grown = style.armour == render::ArmourStyle::k_grown_muscle;
    std::array<EntityMeshData, k_body_part_max> anatomy_bases =
        anatomyBaseMeshes(suit, gender, style);
    std::array<SuitPartMeshes, k_body_part_max> meshes{};
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        BodyPart const& part = body[i];
        if (part.side == BodySide::k_left) continue;
        Bone const bone = bodyPartBones(part.kind, part.side).bone;
        FrameOffsetMm const joint = skeleton.joint[toUnderlying(bone)];
        bool const carved_boot =
            part.kind == BodyPartKind::k_foot && footCarved(part, joint, context);
        meshes[i] = partMesh(part, joint, context, carved_boot);
        if (hasAnatomy(part.kind)) meshes[i].base = std::move(anatomy_bases[i]);
        if (part.kind == BodyPartKind::k_head) {
            meshes[i].base = buildHelmetStyleMeshes(suit, style.helmet, quality).shell;
        }
        if (style.armour == render::ArmourStyle::k_faceted_plates) {
            meshes[i].armor = mercPartArmour(part, joint, context, suit, meshes[i].base);
        }
        if (grown) meshes[i].armor = {};
        if (grown && part.kind == BodyPartKind::k_foot) {
            std::uint32_t const tone = mailTone(MeshTone::k_undersuit, MeshAxis::k_pos_z);
            for (EntityVertex& vertex : meshes[i].base.vertices) vertex.tone = tone;
            bakeSkinRing(meshes[i].base, MeshAxis::k_pos_z);
            if (carved_boot) {
                bootSkinRing(footBox(part, joint, context), meshes[i].base);
            } else {
                ringFootSkin(meshes[i].base);
            }
        }
        if (grown && suit == suit::SuitType::k_heavy) {
            meshes[i].shell = buildDomeShell(coreDomeShape(suit, body, i, joint, context));
            if (gender == Gender::k_female && part.kind == BodyPartKind::k_chest) {
                appendMesh(meshes[i].shell, mirroredInX(meshes[i].shell));
            }
        }
    }
    std::optional<SkinBox> const anvil_box = anvilSkinBox(suit);
    FrameOffsetMm const chest_joint = skeleton.joint[toUnderlying(Bone::k_chest)];
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        if (body[i].kind != BodyPartKind::k_backpack) continue;
        if (pack == SuitPackBuild::k_skipped) {
            meshes[i] = {};
            continue;
        }
        EntityMeshData slot;
        EntityMeshData plates;
        if (style.armour == render::ArmourStyle::k_faceted_plates) {
            slot = buildPackRidgeMesh(suit, chest_joint);
        } else if (!grown) {
            double const inset = spineRidgeInsetMm(layout);
            slot = buildDrawnSpineRidgeMesh(suit, chest_joint, inset);
            std::uint32_t const tone = mailTone(MeshTone::k_undersuit, MeshAxis::k_neg_y);
            for (EntityVertex& vertex : slot.vertices) vertex.tone = tone;
            if (anvil_box.has_value()) {
                double const pack_top = anvil_box->low[2] - mmD(chest_joint.up);
                std::vector<EntityVertex> below;
                std::ranges::copy_if(slot.vertices, std::back_inserter(below),
                                     [&](EntityVertex const& vertex) {
                                         return static_cast<double>(vertex.position[1]) < pack_top;
                                     });
                bakeSkinRingFrom(slot, MeshAxis::k_neg_y, below);
            } else {
                bakeSkinRing(slot, MeshAxis::k_neg_y);
            }
            // ISSUE 26-12-01-06 DEEP heavy: a gathered fan of skin lines on the stem under the
            // socket ISSUE 26-12-01-01 DEEP heavy: the anvil-top block's step edge cuts the
            // flat-mapped scales ISSUE 26-12-01-03 DEEP heavy: stippled glint on ridge ledges
            // narrower than a scale
            planeMapSkin(slot, chest_joint, anvil_box);
            if (layout.abdomen_chevrons > 0) {
                plates = spineChevrons(suit, layout, chest_joint, inset);
            }
        }
        bool const cup = style.armour == render::ArmourStyle::k_faceted_plates;
        for (ArmSocket const& socket : armSockets(suit)) {
            appendMesh(slot, cup ? buildArmSocketMesh(socket, chest_joint, quality)
                                 : buildArmPadMesh(
                                       socket, chest_joint, quality,
                                       grown ? ArmPadShading::k_smooth : ArmPadShading::k_faceted));
        }
        meshes[i] = SuitPartMeshes{.base = std::move(slot), .armor = std::move(plates)};
    }
    for (std::size_t i = 0; i < body.size() && i < meshes.size(); ++i) {
        if (body[i].side != BodySide::k_left) continue;
        SuitPartMeshes const& twin = meshes[rightTwin(body, i)];
        meshes[i] = SuitPartMeshes{.base = mirroredPart(twin.base),
                                   .armor = mirroredPart(twin.armor),
                                   .shell = mirroredPart(twin.shell)};
    }
    return meshes;
}

}  // namespace unbound::render3d
