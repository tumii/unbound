#include "src/unbound/render/helmet_style_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/loft_mesh.hpp"
#include "src/unbound/render/surface_hit.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

using Point = std::array<double, 3>;

/// \brief How far (mm) in front of the head centre a dome's cast starts.
constexpr double k_dome_cast_start_mm = 1000.0;
/// \brief How far (mm) a dome's cast reaches.
constexpr double k_dome_cast_reach_mm = 2000.0;
/// \brief How far (radians) a dome loft's end rings lie from the poles.
constexpr double k_dome_pole_angle_rad = std::numbers::pi / 36.0;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief `offset` as `(right, forward, up)` millimetres.
Point pointOf(FrameOffsetMm const& offset) {
    return {mmOf(offset.right), mmOf(offset.forward), mmOf(offset.up)};
}

/// \brief The smooth minimum `min(x, y) - max(k - |x - y|, 0)^2 / (4k)`.
/// \pre `k > 0`.
double smoothMin(double x, double y, double k) {
    double const reach = std::max(k - std::fabs(x - y), 0.0);
    return std::min(x, y) - (reach * reach / (4.0 * k));
}

/// \brief The unsocketed `k_twin_domes` solid: the grown head, the grown lowered and narrowed chin
///   and their blend width.
struct CoreHeadSolid {
    BodyPart head;
    BodyPart chin;
    double blend_mm = 0.0;
};

/// \brief `suit`'s `CoreHeadSolid`.
CoreHeadSolid coreHeadSolid(suit::SuitType suit) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    MilliMeterI32 const grow = p.inflation - armorLayout(suit).plate_thickness;
    BodyPart head{};
    BodyPart jaw{};
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.kind == BodyPartKind::k_head) head = part;
        if (part.kind == BodyPartKind::k_jaw) jaw = part;
    }
    MilliMeterI32 const half_drop = static_cast<std::int32_t>(std::lround(
                                        0.5 * k_core_chin_drop_share * mmOf(jaw.half_extents.up))) *
                                    mm;
    jaw.half_extents.up += half_drop;
    jaw.a.up -= half_drop;
    jaw.taper_bottom_half_right =
        static_cast<std::int32_t>(
            std::lround(k_core_chin_taper_share * mmOf(jaw.taper_bottom_half_right))) *
        mm;
    return {.head = inflatedPart(head, grow),
            .chin = inflatedPart(jaw, grow),
            .blend_mm = 2.0 * mmOf(jaw.rounding)};
}

/// \brief `B` of `helmetStyleOutsideMm` at `q` (body frame).
double blendedOutsideMm(CoreHeadSolid const& solid, Point const& q) {
    return smoothMin(bodyPartOutsideMm(solid.head, q[0], q[1], q[2]),
                     bodyPartOutsideMm(solid.chin, q[0], q[1], q[2]), solid.blend_mm);
}

/// \brief The domes of `solid` on `suit` (`coreHelmetDomes`).
/// \pre The cast hits; it does on every shipped suit (it starts in front of the head, aimed
///   through it); otherwise the program aborts rather than seat a dome nowhere.
std::array<HelmetDome, 2> domesOn(suit::SuitType suit, CoreHeadSolid const& solid) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    double const half_right = mmOf(p.helmet_half.right);
    double const radius = k_core_dome_radius_share * half_right;
    std::optional<SurfaceHit> const hit = surfaceHit(
        [&solid](Point const& q) { return blendedOutsideMm(solid, q); },
        {k_core_dome_right_share * half_right,
         mmOf(bodyLandmarks(p).head_center.forward) + k_dome_cast_start_mm, mmOf(p.eye_up)},
        {0.0, -1.0, 0.0}, k_dome_cast_reach_mm);
    if (!hit.has_value()) std::abort();
    double const sink = radius * (1.0 - k_core_dome_proud_share);
    Point const center{hit->point[0] - (sink * hit->normal[0]),
                       hit->point[1] - (sink * hit->normal[1]),
                       hit->point[2] - (sink * hit->normal[2])};
    return {HelmetDome{.center = center, .radius = radius},
            HelmetDome{.center = {-center[0], center[1], center[2]}, .radius = radius}};
}

/// \brief `S` of `helmetStyleOutsideMm` at `q` (body frame).
double socketOutsideMm(std::array<HelmetDome, 2> const& domes, Point const& q) {
    double socket = -std::numeric_limits<double>::infinity();
    for (HelmetDome const& dome : domes) {
        double const away =
            std::hypot(q[0] - dome.center[0], q[1] - dome.center[1], q[2] - dome.center[2]);
        socket = std::max(socket, k_core_socket_gap_mm + dome.radius - away);
    }
    return socket;
}

/// \brief The `k_twin_domes` shell's distance at `q` (body frame).
double socketedOutsideMm(CoreHeadSolid const& solid, std::array<HelmetDome, 2> const& domes,
                         Point const& q) {
    return -smoothMin(-blendedOutsideMm(solid, q), -socketOutsideMm(domes, q),
                      k_core_socket_rim_mm);
}

/// \brief The surface-nets grid over the bounds of `solid` in the frame whose origin is `joint`
///   (body frame) with local axes `(right, up, forward)`: grown by two cells of `cell`, rounded up
///   to whole cells, centred on the bounds.
SurfaceNetsGrid gridAround(CoreHeadSolid const& solid, Point const& joint, double cell) {
    Point const head = pointOf(solid.head.a);
    Point const head_half = pointOf(solid.head.half_extents);
    Point const chin = pointOf(solid.chin.a);
    Point chin_half = pointOf(solid.chin.half_extents);
    chin_half[0] = std::max(chin_half[0], mmOf(solid.chin.taper_bottom_half_right));
    SurfaceNetsGrid grid{.min_mm = {}, .cell_mm = cell, .cells = {}};
    constexpr std::array<std::size_t, 3> k_body_axis_of_local{0, 2, 1};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        std::size_t const body_axis = k_body_axis_of_local[axis];
        double const low = std::min(head[body_axis] - head_half[body_axis],
                                    chin[body_axis] - chin_half[body_axis]) -
                           joint[body_axis];
        double const high = std::max(head[body_axis] + head_half[body_axis],
                                     chin[body_axis] + chin_half[body_axis]) -
                            joint[body_axis];
        int const cells = static_cast<int>(std::ceil((high - low + (4.0 * cell)) / cell));
        grid.cells[axis] = cells;
        grid.min_mm[axis] = ((low + high) * 0.5) - (0.5 * cell * cells);
    }
    return grid;
}

/// \brief A smooth `k_emissive` sphere about `center` (local axes) of `radius`, with `buildLoft`'s
///   two fan centres moved out from the end rings' planes to the poles.
EntityMeshData domeMesh(std::array<float, 3> const& center, double radius) {
    std::vector<LoftRing> rings;
    for (int i = 0; i < k_dome_rings; ++i) {
        double const polar =
            k_dome_pole_angle_rad + ((std::numbers::pi - 2.0 * k_dome_pole_angle_rad) * i /
                                     static_cast<double>(k_dome_rings - 1));
        auto const ring_radius = static_cast<float>(radius * std::sin(polar));
        rings.push_back(
            LoftRing{.center = {center[0], center[1] - static_cast<float>(radius * std::cos(polar)),
                                center[2]},
                     .axis_a = {ring_radius, 0.0f, 0.0f},
                     .axis_b = {0.0f, 0.0f, ring_radius}});
    }
    EntityMeshData mesh = buildLoft(rings, k_dome_segments, MeshTone::k_emissive);
    std::size_t const first_fan_center =
        static_cast<std::size_t>(k_dome_rings) * static_cast<std::size_t>(k_dome_segments);
    mesh.vertices[first_fan_center].position = {center[0], center[1] - static_cast<float>(radius),
                                                center[2]};
    mesh.vertices[first_fan_center + 1].position = {
        center[0], center[1] + static_cast<float>(radius), center[2]};
    return mesh;
}

/// \brief The `k_twin_domes` helmet of `suit`.
HelmetMeshes twinDomeMeshes(suit::SuitType suit) {
    CoreHeadSolid const solid = coreHeadSolid(suit);
    std::array<HelmetDome, 2> const domes = domesOn(suit, solid);
    Point const joint = pointOf(suitSkeleton(suit).joint[toUnderlying(Bone::k_head)]);
    auto const outside = [&](std::array<double, 3> const& local) {
        return socketedOutsideMm(solid, domes,
                                 {local[0] + joint[0], local[2] + joint[1], local[1] + joint[2]});
    };
    HelmetMeshes meshes;
    meshes.shell = buildSurfaceNets(outside, gridAround(solid, joint, k_core_shell_cell_mm),
                                    MeshTone::k_primary);
    for (EntityVertex& vertex : meshes.shell.vertices) {
        Point const q{vertex.position[0] + joint[0], vertex.position[2] + joint[1],
                      vertex.position[1] + joint[2]};
        if (socketOutsideMm(domes, q) > blendedOutsideMm(solid, q)) {
            vertex.tone = static_cast<std::uint32_t>(MeshTone::k_undersuit);
        }
    }
    for (HelmetDome const& dome : domes) {
        EntityMeshData const mesh = domeMesh({static_cast<float>(dome.center[0] - joint[0]),
                                              static_cast<float>(dome.center[2] - joint[2]),
                                              static_cast<float>(dome.center[1] - joint[1])},
                                             dome.radius);
        auto const offset = static_cast<std::uint32_t>(meshes.optics.vertices.size());
        meshes.optics.vertices.insert(meshes.optics.vertices.end(), mesh.vertices.begin(),
                                      mesh.vertices.end());
        for (std::uint32_t const index : mesh.indices)
            meshes.optics.indices.push_back(index + offset);
    }
    return meshes;
}

}  // namespace

std::array<HelmetDome, 2> coreHelmetDomes(suit::SuitType suit) {
    return domesOn(suit, coreHeadSolid(suit));
}

double helmetStyleOutsideMm(suit::SuitType suit, render::HelmetStyle style, double right,
                            double forward, double up) {
    switch (style) {
        case render::HelmetStyle::k_compound_optics:
            return helmetShellOutsideMm(suit, right, forward, up);
        case render::HelmetStyle::k_twin_domes:
            break;
    }
    CoreHeadSolid const solid = coreHeadSolid(suit);
    return socketedOutsideMm(solid, domesOn(suit, solid), {right, forward, up});
}

HelmetMeshes buildHelmetStyleMeshes(suit::SuitType suit, render::HelmetStyle style) {
    switch (style) {
        case render::HelmetStyle::k_compound_optics:
            return {.shell = buildHelmetShellMesh(suit), .optics = {}};
        case render::HelmetStyle::k_twin_domes:
            break;
    }
    return twinDomeMeshes(suit);
}

}  // namespace unbound::render3d
