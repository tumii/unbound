/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/mount_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/pack_wings.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/render/loft_mesh.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::render3d {

namespace {

using V = Vec3<double>;

/// \brief The cube edge (mm) of a housing's ray grid (engineering).
constexpr double k_ray_voxel_mm = 16.0;

/// \brief `v` in millimetres.
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief Body-frame point `p` (`(right, forward, up)`) in mesh axes relative to `joint`.
std::array<float, 3> meshPoint(V const& p, FrameOffsetMm joint) {
    return {static_cast<float>(p.x - mmOf(joint.right)), static_cast<float>(p.z - mmOf(joint.up)),
            static_cast<float>(p.y - mmOf(joint.forward))};
}

/// \brief Body-frame direction `d` in mesh axes.
std::array<float, 3> meshDirection(V const& d) {
    return {static_cast<float>(d.x), static_cast<float>(d.z), static_cast<float>(d.y)};
}

/// \brief The grid shifts `buildPackSurfaceMesh` tries, in order: thirds of a cell along local `y`
///   and `z` (the grid stays centred in `x`).
constexpr std::array<std::array<double, 2>, 9> k_pack_grid_shifts{{{0.0, 0.0},
                                                                   {1.0 / 3.0, 0.0},
                                                                   {0.0, 1.0 / 3.0},
                                                                   {1.0 / 3.0, 1.0 / 3.0},
                                                                   {2.0 / 3.0, 0.0},
                                                                   {0.0, 2.0 / 3.0},
                                                                   {2.0 / 3.0, 1.0 / 3.0},
                                                                   {1.0 / 3.0, 2.0 / 3.0},
                                                                   {2.0 / 3.0, 2.0 / 3.0}}};

/// \brief The grid shifts `buildThrusterHousingMesh` tries, in order: thirds of a cell along
///   local `x`, `y` and `z`, the unshifted grid first.
constexpr std::array<std::array<double, 3>, 27> k_housing_grid_shifts = [] {
    std::array<std::array<double, 3>, 27> shifts{};
    for (std::size_t k = 0; k < shifts.size(); ++k) {
        shifts[k] = {static_cast<double>(k % 3) / 3.0, static_cast<double>((k / 3) % 3) / 3.0,
                     static_cast<double>(k / 9) / 3.0};
    }
    return shifts;
}();

/// \brief How many triangles of `mesh` have a vertex whose normal does not point to the triangle's
///   counter-clockwise side (`dot(face normal, vertex normal) <= 0`).
std::size_t foldedTriangles(EntityMeshData const& mesh) {
    std::size_t folded = 0;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        auto const at = [&](std::size_t k) {
            std::array<float, 3> const& p = mesh.vertices[mesh.indices[t + k]].position;
            return V{p[0], p[1], p[2]};
        };
        V const face = cross(at(1) - at(0), at(2) - at(0));
        for (std::size_t k = 0; k < 3; ++k) {
            std::array<float, 3> const& n = mesh.vertices[mesh.indices[t + k]].normal;
            if (dot(face, V{n[0], n[1], n[2]}) <= 0.0) {
                ++folded;
                break;
            }
        }
    }
    return folded;
}

}  // namespace

EntityMeshData buildTubeMesh(std::array<double, 3> const& from, std::array<double, 3> const& to,
                             double radius_mm, FrameOffsetMm bone_joint,
                             render::MeshQuality quality) {
    V const a{from[0], from[1], from[2]};
    V const b{to[0], to[1], to[2]};
    V const axis = normalized(b - a);
    V const reference = std::fabs(axis.z) < 0.9 ? V{0.0, 0.0, 1.0} : V{1.0, 0.0, 0.0};
    V const first = normalized(cross(axis, reference)) * radius_mm;
    V const second = normalized(cross(axis, first)) * radius_mm;
    std::vector<LoftRing> const rings{LoftRing{.center = meshPoint(a, bone_joint),
                                               .axis_a = meshDirection(first),
                                               .axis_b = meshDirection(second)},
                                      LoftRing{.center = meshPoint(b, bone_joint),
                                               .axis_a = meshDirection(first),
                                               .axis_b = meshDirection(second)}};
    return buildLoft(rings, loftSegments(rings, quality), MeshTone::k_primary);
}

EntityMeshData buildArmSocketMesh(ArmSocket const& socket, FrameOffsetMm chest_joint,
                                  render::MeshQuality quality) {
    double const j = socket.joint_radius_mm;
    std::vector<LoftRing> rings;
    for (std::size_t k = 0; k < k_socket_depth_share.size(); ++k) {
        double const radius = (k_socket_radius_share[k] * j) + k_socket_radius_extra_mm[k];
        V const center{socket.root[0], socket.root[1] + k_socket_sink_mm,
                       socket.root[2] - (k_socket_depth_share[k] * j)};
        rings.push_back(LoftRing{.center = meshPoint(center, chest_joint),
                                 .axis_a = meshDirection(V{radius, 0.0, 0.0}),
                                 .axis_b = meshDirection(V{0.0, radius, 0.0})});
    }
    return buildLoft(rings, loftSegments(rings, quality), MeshTone::k_primary);
}

EntityMeshData buildArmPadMesh(ArmSocket const& socket, FrameOffsetMm chest_joint,
                               render::MeshQuality quality, ArmPadShading shading) {
    double const j = socket.joint_radius_mm;
    double const radius = k_arm_pad_radius_share * j;
    double const top = k_arm_pad_top_share * j;
    std::array<std::array<double, 2>, 3> const profile{
        {{k_socket_depth_share[0] * j,
          (k_socket_radius_share[0] * j) + k_socket_radius_extra_mm[0]},
         {top + k_arm_pad_bevel_mm, radius},
         {top, radius - k_arm_pad_bevel_mm}}};
    std::vector<LoftRing> rings;
    for (std::array<double, 2> const& circle : profile) {
        V const center{socket.root[0], socket.root[1] + k_socket_sink_mm,
                       socket.root[2] - circle[0]};
        rings.push_back(LoftRing{.center = meshPoint(center, chest_joint),
                                 .axis_a = meshDirection(V{circle[1], 0.0, 0.0}),
                                 .axis_b = meshDirection(V{0.0, circle[1], 0.0})});
    }
    int const segments = loftSegments(rings, quality);
    return shading == ArmPadShading::k_faceted
               ? buildFacetedLoft(rings, segments, MeshTone::k_primary)
               : buildLoft(rings, segments, MeshTone::k_primary);
}

EntityMeshData buildPackSurfaceMesh(PackBounds const& bounds,
                                    std::function<double(double, double, double)> const& outside,
                                    FrameOffsetMm chest_joint) {
    std::array<double, 3> const joint{mmOf(chest_joint.right), mmOf(chest_joint.forward),
                                      mmOf(chest_joint.up)};
    std::array<std::size_t, 3> constexpr k_body_axis_of_local{0, 2, 1};
    SurfaceNetsGrid centred{.min_mm = {}, .cell_mm = k_pack_cell_mm, .cells = {}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        std::size_t const body_axis = k_body_axis_of_local[axis];
        double const low = bounds.low[body_axis] - joint[body_axis];
        double const high = bounds.high[body_axis] - joint[body_axis];
        int const cells =
            static_cast<int>(std::ceil((high - low + (4.0 * k_pack_cell_mm)) / k_pack_cell_mm));
        centred.cells[axis] = cells;
        centred.min_mm[axis] = ((low + high) * 0.5) - (0.5 * k_pack_cell_mm * cells);
    }
    auto const field = [&](std::array<double, 3> const& local) {
        return outside(local[0] + joint[0], local[2] + joint[1], local[1] + joint[2]);
    };
    EntityMeshData best;
    std::size_t best_folded = std::numeric_limits<std::size_t>::max();
    for (std::array<double, 2> const& shift : k_pack_grid_shifts) {
        SurfaceNetsGrid grid = centred;
        for (std::size_t axis = 1; axis < 3; ++axis) {
            grid.min_mm[axis] -= shift[axis - 1] * k_pack_cell_mm;
            grid.cells[axis] += 1;
        }
        EntityMeshData mesh = buildSurfaceNets(field, grid, MeshTone::k_primary);
        std::size_t const folded = foldedTriangles(mesh);
        if (folded < best_folded) {
            best_folded = folded;
            best = std::move(mesh);
        }
        if (best_folded == 0) break;
    }
    return best;
}

EntityMeshData buildPackShellMesh(suit::SuitType suit, FrameOffsetMm chest_joint) {
    return buildPackSurfaceMesh(
        packShellBounds(suit),
        [suit](double r, double f, double u) { return packShellOutsideMm(suit, r, f, u); },
        chest_joint);
}

namespace {

/// \brief Whether the segment of `ray` meets the box `[low, high]` grown by the ray's radius
///   (slab clipping); false means every point of the column lies outside the box.
bool rayReachesBox(ExhaustRay const& ray, V const& low, V const& high) {
    std::array<double, 3> const origin{ray.origin.x, ray.origin.y, ray.origin.z};
    std::array<double, 3> const direction{ray.direction.x, ray.direction.y, ray.direction.z};
    std::array<double, 3> const lo{low.x, low.y, low.z};
    std::array<double, 3> const hi{high.x, high.y, high.z};
    double enter = 0.0;
    double leave = ray.length;
    for (std::size_t a = 0; a < 3; ++a) {
        double const min = lo[a] - ray.radius_mm;
        double const max = hi[a] + ray.radius_mm;
        if (direction[a] == 0.0) {
            if (origin[a] < min || origin[a] > max) return false;
            continue;
        }
        double t0 = (min - origin[a]) / direction[a];
        double t1 = (max - origin[a]) / direction[a];
        if (t0 > t1) std::swap(t0, t1);
        enter = std::max(enter, t0);
        leave = std::min(leave, t1);
        if (enter > leave) return false;
    }
    return true;
}

/// \brief The distance from `p` to the segment from `a` to `b`.
double segmentDistance(V const& p, V const& a, V const& b) {
    V const ab = b - a;
    double const span = dot(ab, ab);
    double const s = span > 0.0 ? std::clamp(dot(p - a, ab) / span, 0.0, 1.0) : 0.0;
    V const rest = p - (a + (ab * s));
    return std::sqrt(dot(rest, rest));
}

/// \brief A grid of cubes of edge `k_ray_voxel_mm` from `low`, each listing the rays whose column
///   grown by `slack` meets it.
struct RayVoxels {
    V low;
    std::array<int, 3> cells{};
    std::vector<std::vector<ExhaustRay>> lists;

    /// \brief The list of the cube holding `p`; null outside the grid.
    [[nodiscard]] std::vector<ExhaustRay> const* at(V const& p) const {
        std::array<double, 3> const q{p.x - low.x, p.y - low.y, p.z - low.z};
        std::array<int, 3> c{};
        for (std::size_t a = 0; a < 3; ++a) {
            double const cell = std::floor(q[a] / k_ray_voxel_mm);
            if (cell < 0.0 || cell >= static_cast<double>(cells[a])) return nullptr;
            c[a] = static_cast<int>(cell);
        }
        return &lists[static_cast<std::size_t>((((c[0] * cells[1]) + c[1]) * cells[2]) + c[2])];
    }
};

/// \brief The ray grid over `[low, high]`: a ray is listed in every cube whose centre lies within
///   its `radius_mm + slack` plus the cube's half diagonal of its segment, so every point of the
///   cube within `radius_mm + slack` of the ray's column lies in a cube that lists it.
RayVoxels rayVoxels(std::span<ExhaustRay const> rays, V const& low, V const& high, double slack) {
    RayVoxels voxels{.low = low, .cells = {}, .lists = {}};
    std::array<double, 3> const span{high.x - low.x, high.y - low.y, high.z - low.z};
    for (std::size_t a = 0; a < 3; ++a) {
        voxels.cells[a] = std::max(1, static_cast<int>(std::ceil(span[a] / k_ray_voxel_mm)));
    }
    voxels.lists.resize(
        static_cast<std::size_t>(voxels.cells[0] * voxels.cells[1] * voxels.cells[2]));
    double const half_diagonal = std::sqrt(3.0) * k_ray_voxel_mm / 2.0;
    for (int i = 0; i < voxels.cells[0]; ++i) {
        for (int j = 0; j < voxels.cells[1]; ++j) {
            for (int k = 0; k < voxels.cells[2]; ++k) {
                V const center = low + (V{i + 0.5, j + 0.5, k + 0.5} * k_ray_voxel_mm);
                auto& list = voxels.lists[static_cast<std::size_t>(
                    (((i * voxels.cells[1]) + j) * voxels.cells[2]) + k)];
                for (ExhaustRay const& ray : rays) {
                    double const d = segmentDistance(center, ray.origin,
                                                     ray.origin + (ray.direction * ray.length));
                    if (d <= ray.radius_mm + slack + half_diagonal) list.push_back(ray);
                }
            }
        }
    }
    return voxels;
}

}  // namespace

EntityMeshData buildThrusterHousingMesh(suit::SuitType suit, std::size_t pod,
                                        FrameOffsetMm bone_joint) {
    ThrusterHousing const housing = thrusterHousing(suit, pod);
    double const ball = housing.ball_radius_mm + k_pack_orb_gap_mm + k_pack_shell_mm;
    V const low{std::min(housing.center.x - ball, housing.anchor.x - housing.bridge_radius_mm),
                std::min(housing.center.y - ball, housing.anchor.y - housing.bridge_radius_mm),
                std::min(housing.center.z - ball, housing.anchor.z - housing.bridge_radius_mm)};
    V const high{std::max(housing.center.x + ball, housing.anchor.x + housing.bridge_radius_mm),
                 std::max(housing.center.y + ball, housing.anchor.y + housing.bridge_radius_mm),
                 std::max(housing.center.z + ball, housing.anchor.z + housing.bridge_radius_mm)};
    double const grow = (k_pack_shell_mm / 4.0) + (2.0 * k_housing_cell_mm);
    V const grid_low = low - V{grow, grow, grow};
    V const grid_high = high + V{grow, grow, grow};
    std::vector<ExhaustRay> rays;
    for (ExhaustRay const& ray : suitExhaustRays(suit)) {
        if (rayReachesBox(ray, grid_low, grid_high)) rays.push_back(ray);
    }
    V const joint{mmOf(bone_joint.right), mmOf(bone_joint.forward), mmOf(bone_joint.up)};
    std::array<double, 3> const local_low{grid_low.x - joint.x, grid_low.z - joint.z,
                                          grid_low.y - joint.y};
    std::array<double, 3> const local_high{grid_high.x - joint.x, grid_high.z - joint.z,
                                           grid_high.y - joint.y};
    SurfaceNetsGrid base{.min_mm = local_low, .cell_mm = k_housing_cell_mm, .cells = {}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        base.cells[axis] =
            static_cast<int>(std::ceil((local_high[axis] - local_low[axis]) / k_housing_cell_mm)) +
            1;
    }
    double reach = 0.0;
    for (ExhaustRay const& ray : rays) reach = std::max(reach, ray.radius_mm);
    reach += k_housing_carve_round_mm;
    double const depth =
        std::max(k_pack_shell_mm, housing.bridge_radius_mm) + (k_pack_shell_mm / 4.0);
    RayVoxels const voxels = rayVoxels(
        rays, grid_low - V{k_housing_cell_mm, k_housing_cell_mm, k_housing_cell_mm},
        grid_high + V{2.0 * k_housing_cell_mm, 2.0 * k_housing_cell_mm, 2.0 * k_housing_cell_mm},
        k_housing_carve_round_mm + depth);
    auto const outside = [&](std::array<double, 3> const& local) {
        V const p{local[0] + joint.x, local[2] + joint.y, local[1] + joint.z};
        double const uncut = thrusterHousingOutsideMm(housing, {}, p);
        if (uncut >= reach) return uncut;
        std::vector<ExhaustRay> const* near = voxels.at(p);
        return thrusterHousingOutsideMm(housing, near != nullptr ? *near : rays, p);
    };
    EntityMeshData best;
    std::size_t best_folded = std::numeric_limits<std::size_t>::max();
    for (std::array<double, 3> const& shift : k_housing_grid_shifts) {
        SurfaceNetsGrid grid = base;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            grid.min_mm[axis] -= shift[axis] * k_housing_cell_mm;
        }
        EntityMeshData mesh = buildSurfaceNets(outside, grid, MeshTone::k_primary);
        std::size_t const folded = foldedTriangles(mesh);
        if (folded < best_folded) {
            best_folded = folded;
            best = std::move(mesh);
        }
        if (best_folded == 0) break;
    }
    return best;
}

}  // namespace unbound::render3d
