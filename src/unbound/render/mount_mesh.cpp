#include "src/unbound/render/mount_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "src/unbound/core/vec3.hpp"
#include "src/unbound/render/loft_mesh.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::render3d {

namespace {

using V = Vec3<double>;

/// \brief Points per ring of a tube or socket loft.
constexpr int k_tube_segments = 16;
constexpr int k_socket_segments = 24;

/// \brief Rings along a yoke's half-ring (`k + 1` rings at `θ = π k / k_yoke_arc_rings`), points
///   per ring of its tube and its pivot balls, the balls' rings pole to pole and how far (radians)
///   their end rings keep from the poles.
constexpr int k_yoke_arc_rings = 24;
constexpr int k_yoke_tube_segments = 12;
constexpr int k_yoke_ball_rings = 10;
constexpr double k_yoke_ball_pole_rad = std::numbers::pi / 36.0;

/// \brief Rings from the pole to the rim and points per ring of a pan's spherical faces.
constexpr int k_pan_rings = 8;
constexpr int k_pan_segments = 24;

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
    double const fork = mount.fork_radius_mm;
    double const tube = mount.fork_tube_mm;
    std::vector<LoftRing> arc;
    for (int k = 0; k <= k_yoke_arc_rings; ++k) {
        double const theta = std::numbers::pi * k / k_yoke_arc_rings;
        V const radial{std::cos(theta), 0.0, std::sin(theta)};
        V const center = radial * fork;
        arc.push_back(
            LoftRing{.center = {static_cast<float>(center.x), 0.0f, static_cast<float>(center.z)},
                     .axis_a = {static_cast<float>(radial.x * tube), 0.0f,
                                static_cast<float>(radial.z * tube)},
                     .axis_b = {0.0f, static_cast<float>(tube), 0.0f}});
    }
    EntityMeshData mesh = buildLoft(arc, k_yoke_tube_segments, MeshTone::k_undersuit);
    double const ball = 1.5 * tube;
    for (double const side : {1.0, -1.0}) {
        std::vector<LoftRing> rings;
        for (int k = 0; k < k_yoke_ball_rings; ++k) {
            double const polar =
                k_yoke_ball_pole_rad +
                ((std::numbers::pi - (2.0 * k_yoke_ball_pole_rad)) * k / (k_yoke_ball_rings - 1));
            double const ring = ball * std::sin(polar);
            rings.push_back(LoftRing{.center = {static_cast<float>(side * fork),
                                                static_cast<float>(-ball * std::cos(polar)), 0.0f},
                                     .axis_a = {static_cast<float>(ring), 0.0f, 0.0f},
                                     .axis_b = {0.0f, 0.0f, static_cast<float>(ring)}});
        }
        EntityMeshData const sphere = buildLoft(rings, k_yoke_tube_segments, MeshTone::k_undersuit);
        auto const base = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(), sphere.vertices.begin(), sphere.vertices.end());
        for (std::uint32_t const index : sphere.indices) mesh.indices.push_back(base + index);
    }
    return mesh;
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

}  // namespace unbound::render3d
