#include "src/unbound/render/mount_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "src/unbound/core/vec3.hpp"
#include "src/unbound/render/loft_mesh.hpp"
#include "src/unbound/render/surface_nets.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::render3d {

namespace {

using V = Vec3<double>;

/// \brief Points per ring of a tube or socket loft.
constexpr int k_tube_segments = 16;
constexpr int k_socket_segments = 24;

/// \brief Rings from the pole to the rim and points per ring of a pan's spherical faces.
constexpr int k_pan_rings = 8;
constexpr int k_pan_segments = 24;

/// \brief Cells of margin around a surface-nets solid.
constexpr int k_margin_cells = 2;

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

/// \brief A cube grid of half edge `half` (mm) about mesh point `center`, cell `cell`, grown by
///   `k_margin_cells` cells.
SurfaceNetsGrid cubeGrid(std::array<double, 3> const& center, double half, double cell) {
    double const reach = half + (k_margin_cells * cell);
    int const cells = static_cast<int>(std::ceil(2.0 * reach / cell));
    return SurfaceNetsGrid{.min_mm = {center[0] - reach, center[1] - reach, center[2] - reach},
                           .cell_mm = cell,
                           .cells = {cells, cells, cells}};
}

/// \brief `mesh` hard-edged: every triangle gets its own three vertices (same positions and tones)
///   with the triangle's unit normal, so no normal points across a thin surface-nets shell's rim.
EntityMeshData faceted(EntityMeshData const& mesh) {
    EntityMeshData out;
    out.vertices.reserve(mesh.indices.size());
    out.indices.reserve(mesh.indices.size());
    for (std::size_t k = 0; k + 2 < mesh.indices.size(); k += 3) {
        std::array<EntityVertex, 3> corners{mesh.vertices[mesh.indices[k]],
                                            mesh.vertices[mesh.indices[k + 1]],
                                            mesh.vertices[mesh.indices[k + 2]]};
        auto const at = [&corners](std::size_t c) {
            return V{corners[c].position[0], corners[c].position[1], corners[c].position[2]};
        };
        V const normal = cross(at(1) - at(0), at(2) - at(0));
        if (magnitude(normal) <= 0.0) continue;
        V const n = normalized(normal);
        for (EntityVertex corner : corners) {
            corner.normal = {static_cast<float>(n.x), static_cast<float>(n.y),
                             static_cast<float>(n.z)};
            out.indices.push_back(static_cast<std::uint32_t>(out.vertices.size()));
            out.vertices.push_back(corner);
        }
    }
    return out;
}

}  // namespace

EntityMeshData buildPanMesh(ThrusterMount const& mount, FrameOffsetMm bone_joint) {
    V const c{mount.center[0], mount.center[1], mount.center[2]};
    V const s{mount.axis[0], mount.axis[1], mount.axis[2]};
    V const reference = std::fabs(s.z) < 0.9 ? V{0.0, 0.0, 1.0} : V{1.0, 0.0, 0.0};
    V const e1 = normalized(cross(s, reference));
    V const e2 = cross(s, e1);
    double const beta = mount.pan_deg * std::numbers::pi / 180.0;
    double const inner = mount.pan_inner_mm;
    double const outer = inner + mount.pan_thickness_mm;
    auto const direction = [&](int ring, int segment) {
        double const theta = beta * ring / k_pan_rings;
        double const phi = 2.0 * std::numbers::pi * segment / k_pan_segments;
        return (s * std::cos(theta)) +
               (((e1 * std::cos(phi)) + (e2 * std::sin(phi))) * std::sin(theta));
    };
    EntityMeshData mesh;
    auto const vertex = [&](V const& p, V const& n, MeshTone tone) {
        mesh.vertices.push_back(EntityVertex{.position = meshPoint(p, bone_joint),
                                             .normal = meshDirection(n),
                                             .tone = static_cast<std::uint32_t>(tone)});
        return static_cast<std::uint32_t>(mesh.vertices.size() - 1);
    };
    auto const triangle = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c3) {
        mesh.indices.push_back(a);
        mesh.indices.push_back(b);
        mesh.indices.push_back(c3);
    };
    for (double const sign : {1.0, -1.0}) {
        double const radius = sign > 0.0 ? outer : inner;
        std::uint32_t const pole = vertex(c + (s * radius), s * sign, MeshTone::k_primary);
        std::uint32_t const first = pole + 1;
        for (int ring = 1; ring <= k_pan_rings; ++ring) {
            for (int segment = 0; segment < k_pan_segments; ++segment) {
                V const d = direction(ring, segment);
                vertex(c + (d * radius), d * sign, MeshTone::k_primary);
            }
        }
        auto const at = [&](int ring, int segment) {
            return first + static_cast<std::uint32_t>(((ring - 1) * k_pan_segments) +
                                                      (segment % k_pan_segments));
        };
        for (int segment = 0; segment < k_pan_segments; ++segment) {
            if (sign > 0.0) {
                triangle(pole, at(1, segment), at(1, segment + 1));
            } else {
                triangle(pole, at(1, segment + 1), at(1, segment));
            }
        }
        for (int ring = 1; ring < k_pan_rings; ++ring) {
            for (int segment = 0; segment < k_pan_segments; ++segment) {
                std::uint32_t const a = at(ring, segment);
                std::uint32_t const b = at(ring, segment + 1);
                std::uint32_t const c2 = at(ring + 1, segment);
                std::uint32_t const d2 = at(ring + 1, segment + 1);
                if (sign > 0.0) {
                    triangle(a, c2, d2);
                    triangle(a, d2, b);
                } else {
                    triangle(a, d2, c2);
                    triangle(a, b, d2);
                }
            }
        }
    }
    std::uint32_t const rim = static_cast<std::uint32_t>(mesh.vertices.size());
    for (int segment = 0; segment < k_pan_segments; ++segment) {
        V const d = direction(k_pan_rings, segment);
        double const phi = 2.0 * std::numbers::pi * segment / k_pan_segments;
        V const across = (e1 * std::cos(phi)) + (e2 * std::sin(phi));
        V const lip = normalized((across * std::cos(beta)) - (s * std::sin(beta)));
        vertex(c + (d * outer), lip, MeshTone::k_emissive);
        vertex(c + (d * inner), lip, MeshTone::k_emissive);
    }
    for (int segment = 0; segment < k_pan_segments; ++segment) {
        std::uint32_t const o0 = rim + static_cast<std::uint32_t>(2 * segment);
        std::uint32_t const i0 = o0 + 1;
        std::uint32_t const o1 =
            rim + static_cast<std::uint32_t>(2 * ((segment + 1) % k_pan_segments));
        std::uint32_t const i1 = o1 + 1;
        triangle(o0, i0, i1);
        triangle(o0, i1, o1);
    }
    for (std::size_t k = 0; k + 2 < mesh.indices.size(); k += 3) {
        std::swap(mesh.indices[k + 1], mesh.indices[k + 2]);
    }
    return mesh;
}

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

EntityMeshData buildYokeMesh(ThrusterMount const& mount) {
    ThrusterMount local = mount;
    local.center = {0.0, 0.0, 0.0};
    local.axis = {0.0, 0.0, 1.0};
    V const pivot{1.0, 0.0, 0.0};
    double const cell = mount.fork_tube_mm / 3.0;
    auto const sdf = [&local, pivot](std::array<double, 3> q) {
        return yokeOutsideMm(local, pivot, q[0], q[1], q[2]);
    };
    return faceted(buildSurfaceNets(sdf, cubeGrid({0.0, 0.0, 0.0}, yokeBoundMm(mount), cell),
                                    MeshTone::k_undersuit));
}

EntityMeshData buildArmSocketMesh(ArmSocket const& socket, FrameOffsetMm chest_joint) {
    double const j = socket.joint_radius_mm;
    std::vector<LoftRing> rings;
    for (std::size_t k = 0; k < k_socket_depth_share.size(); ++k) {
        double const radius = (k_socket_radius_share[k] * j) + k_socket_radius_extra_mm[k];
        V const center{socket.root[0], socket.root[1],
                       socket.root[2] - (k_socket_depth_share[k] * j)};
        rings.push_back(LoftRing{.center = meshPoint(center, chest_joint),
                                 .axis_a = meshDirection(V{radius, 0.0, 0.0}),
                                 .axis_b = meshDirection(V{0.0, radius, 0.0})});
    }
    return buildLoft(rings, k_socket_segments, MeshTone::k_primary);
}

}  // namespace unbound::render3d
