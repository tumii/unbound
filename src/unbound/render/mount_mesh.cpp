#include "src/unbound/render/mount_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/render/loft_mesh.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::render3d {

namespace {

using V = Vec3<double>;

/// \brief Points per ring of a tube or socket loft.
constexpr int k_tube_segments = 16;
constexpr int k_socket_segments = 24;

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

/// \brief The grid shifts `buildPackShellMesh` tries, in order: thirds of a cell along local `y`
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
                             double radius_mm, FrameOffsetMm bone_joint) {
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
    return buildLoft(rings, k_tube_segments, MeshTone::k_primary);
}

EntityMeshData buildArmSocketMesh(ArmSocket const& socket, FrameOffsetMm chest_joint) {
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
    return buildLoft(rings, k_socket_segments, MeshTone::k_primary);
}

EntityMeshData buildPackShellMesh(suit::SuitType suit, FrameOffsetMm chest_joint) {
    PackBounds const bounds = packShellBounds(suit);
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
    auto const outside = [&](std::array<double, 3> const& local) {
        return packShellOutsideMm(suit, local[0] + joint[0], local[2] + joint[1],
                                  local[1] + joint[2]);
    };
    EntityMeshData best;
    std::size_t best_folded = std::numeric_limits<std::size_t>::max();
    for (std::array<double, 2> const& shift : k_pack_grid_shifts) {
        SurfaceNetsGrid grid = centred;
        for (std::size_t axis = 1; axis < 3; ++axis) {
            grid.min_mm[axis] -= shift[axis - 1] * k_pack_cell_mm;
            grid.cells[axis] += 1;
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
