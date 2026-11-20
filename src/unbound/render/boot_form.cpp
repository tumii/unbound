#include "src/unbound/render/boot_form.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <utility>

#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

namespace unbound::render3d {
namespace {

using V = Vec3<double>;

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

/// \brief Mesh-frame `p` of a bone with rest joint `joint` in the body frame.
V bodyPoint(std::array<double, 3> const& p, FrameOffsetMm joint) {
    return V{p[0] + mmOf(joint.right), p[2] + mmOf(joint.forward), p[1] + mmOf(joint.up)};
}

/// \brief The share of `box`'s length at mesh-frame `z`: 0 on the heel face, 1 on the toe face,
///   not clamped.
double alongOf(BootBox const& box, double z) {
    return (z - (box.center[2] - box.half[2])) / (2.0 * box.half[2]);
}

/// \brief The `width` and `depth` shares of a boot ring.
struct ProfileShares {
    double width;
    double depth;
};

/// \brief The profile's shares at `at` in [0, 1], linear between the neighbouring profile rings.
ProfileShares linearShares(double at) {
    std::size_t next = 1;
    while (next + 1 < k_boot_profile.size() && k_boot_profile[next].along < at) ++next;
    BootProfileRing const& low = k_boot_profile[next - 1];
    BootProfileRing const& high = k_boot_profile[next];
    double const share = (at - low.along) / (high.along - low.along);
    return {.width = low.width + ((high.width - low.width) * share),
            .depth = low.depth + ((high.depth - low.depth) * share)};
}

/// \brief The ring of `box` at `at` in [0, 1] with the shares `width` and `depth`.
BootRing ringOf(BootBox const& box, double at, double width, double depth) {
    double const half_height = box.half[1] * depth;
    return BootRing{.half_width = box.half[0] * width,
                    .half_height = half_height,
                    .center = {box.center[0], box.center[1] - box.half[1] + half_height,
                               box.center[2] - box.half[2] + (2.0 * box.half[2] * at)}};
}

/// \brief The largest signed distance from `(dx, dy)` to the eight edge lines of the octagon
///   through `(A cos t, B sin t)` at `t = 2 pi j / 8`.
double octagonOutside(double a, double b, double dx, double dy) {
    constexpr int k_points = 8;
    double value = -std::numeric_limits<double>::infinity();
    for (int j = 0; j < k_points; ++j) {
        double const t0 = 2.0 * std::numbers::pi * static_cast<double>(j) / k_points;
        double const t1 = 2.0 * std::numbers::pi * static_cast<double>(j + 1) / k_points;
        double const x0 = a * std::cos(t0);
        double const y0 = b * std::sin(t0);
        double const ex = (a * std::cos(t1)) - x0;
        double const ey = (b * std::sin(t1)) - y0;
        double const length = std::hypot(ex, ey);
        value = std::max(value, (((dx - x0) * ey) - ((dy - y0) * ex)) / length);
    }
    return value;
}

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

BootRing bootRingAt(BootBox const& box, double along) {
    double const at = std::clamp(along, 0.0, 1.0);
    ProfileShares const shares = linearShares(at);
    return ringOf(box, at, shares.width, shares.depth);
}

BootRing bootEasedRingAt(BootBox const& box, double along) {
    double const at = std::clamp(along, 0.0, 1.0);
    ProfileShares shares = linearShares(at);
    for (std::size_t i = 1; i + 1 < k_boot_profile.size(); ++i) {
        BootProfileRing const& ring = k_boot_profile[i];
        double const offset = at - ring.along;
        if (std::abs(offset) >= k_boot_ease_along) continue;
        BootProfileRing const& before = k_boot_profile[i - 1];
        BootProfileRing const& after = k_boot_profile[i + 1];
        double const bend =
            (offset + k_boot_ease_along) * (offset + k_boot_ease_along) / (4.0 * k_boot_ease_along);
        double const width_in = (ring.width - before.width) / (ring.along - before.along);
        double const width_out = (after.width - ring.width) / (after.along - ring.along);
        double const depth_in = (ring.depth - before.depth) / (ring.along - before.along);
        double const depth_out = (after.depth - ring.depth) / (after.along - ring.along);
        shares.width = ring.width + (width_in * offset) + ((width_out - width_in) * bend);
        shares.depth = ring.depth + (depth_in * offset) + ((depth_out - depth_in) * bend);
    }
    return ringOf(box, at, shares.width, shares.depth);
}

double bootSolidOutsideMm(BootBox const& box, BootSection section, std::array<double, 3> const& p) {
    double const heel = box.center[2] - box.half[2];
    double const along = alongOf(box, p[2]);
    BootRing const ring =
        section == BootSection::k_octagon ? bootRingAt(box, along) : bootEasedRingAt(box, along);
    double const dx = p[0] - ring.center[0];
    double const dy = p[1] - ring.center[1];
    double const a = ring.half_width;
    double const b = ring.half_height;
    double const across = section == BootSection::k_octagon
                              ? octagonOutside(a, b, dx, dy)
                              : (std::hypot(dx / a, dy / b) - 1.0) * std::min(a, b);
    double const ends = std::max(heel - p[2], p[2] - (heel + (2.0 * box.half[2])));
    double const value = std::max(across, ends);
    if (section != BootSection::k_nosed) return value;
    double const round = box.half[1] * k_boot_profile.back().depth;
    double const blend = std::max(round - std::abs(across - ends), 0.0);
    return value + (blend * blend / (4.0 * round));
}

double heelColumnRadiusMm(ThrusterGeometry const& pod) {
    return (k_pod_outlet_radius_share * mmOf(pod.radius)) + mmOf(k_thruster_exhaust_margin) +
           k_pack_carve_extra_mm;
}

double heelConeCarveMm(ThrusterGeometry const& pod, V const& q) {
    double const sign = mmOf(pod.center.right) > 0.0 ? 1.0 : -1.0;
    double const out = sign * (q.x - mmOf(pod.center.right));
    double const forward = q.y - mmOf(pod.center.forward);
    double const up = q.z - mmOf(pod.center.up);
    double const hull_out = pod.role == ThrusterRole::k_heel_outer ? std::max(out, 0.0) : 0.0;
    double const hull_forward = std::min(forward, 0.0);
    double const hull_up = std::min(up, 0.0);
    double const along = std::hypot(hull_out, hull_forward, hull_up);
    double const off = std::hypot(out - hull_out, forward - hull_forward, up - hull_up);
    double const angle = k_heel_carve_cone_deg * std::numbers::pi / 180.0;
    double const cone = along > 0.0 ? (along * std::sin(angle)) - (off * std::cos(angle)) : -off;
    return cone + heelColumnRadiusMm(pod);
}

double bootCarveMm(std::span<ThrusterGeometry const> pods, V const& q) {
    double carve = -std::numeric_limits<double>::infinity();
    for (ThrusterGeometry const& pod : pods) {
        double const distance =
            std::hypot(q.x - mmOf(pod.center.right), q.y - mmOf(pod.center.forward),
                       q.z - mmOf(pod.center.up));
        carve = std::max(carve, mmOf(pod.radius) + k_pack_orb_gap_mm - distance);
        if (pod.role == ThrusterRole::k_heel_outer || pod.role == ThrusterRole::k_heel_inner) {
            carve = std::max(carve, heelConeCarveMm(pod, q));
        }
    }
    return carve;
}

SurfaceNetsGrid bootGrid(BootBox const& box, render::MeshQuality quality) {
    double const cell = k_boot_cell_mm * render::meshCellScale(quality);
    SurfaceNetsGrid grid{.min_mm = {}, .cell_mm = cell, .cells = {}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        grid.min_mm[axis] = box.center[axis] - box.half[axis] - (2.0 * cell);
        grid.cells[axis] =
            static_cast<int>(std::ceil(((2.0 * box.half[axis]) + (4.0 * cell)) / cell));
    }
    return grid;
}

bool bootCarved(BootBox const& box, BootSection section, FrameOffsetMm joint,
                std::span<ThrusterGeometry const> pods, render::MeshQuality quality) {
    if (pods.empty()) return false;
    SurfaceNetsGrid const grid = bootGrid(box, quality);
    for (int k = 0; k <= grid.cells[2]; ++k) {
        for (int j = 0; j <= grid.cells[1]; ++j) {
            for (int i = 0; i <= grid.cells[0]; ++i) {
                std::array<double, 3> const p{grid.min_mm[0] + (grid.cell_mm * i),
                                              grid.min_mm[1] + (grid.cell_mm * j),
                                              grid.min_mm[2] + (grid.cell_mm * k)};
                if (bootSolidOutsideMm(box, section, p) < 0.0 &&
                    bootCarveMm(pods, bodyPoint(p, joint)) > 0.0) {
                    return true;
                }
            }
        }
    }
    return false;
}

// ISSUE 26-11-20-01 carved boot leftovers: MERC start-up cost and soft facets, heavy scoop ridge,
// CORE lattice streaks
EntityMeshData buildCarvedBootMesh(BootBox const& box, BootSection section, FrameOffsetMm joint,
                                   std::span<ThrusterGeometry const> pods,
                                   render::MeshQuality quality, MeshTone tone) {
    SurfaceNetsGrid const base = bootGrid(box, quality);
    auto const outside = [&](std::array<double, 3> const& p) {
        return std::max(bootSolidOutsideMm(box, section, p),
                        bootCarveMm(pods, bodyPoint(p, joint)));
    };
    constexpr std::size_t k_shifts = 27;
    EntityMeshData best;
    std::size_t best_folded = std::numeric_limits<std::size_t>::max();
    for (std::size_t shift = 0; shift < k_shifts; ++shift) {
        std::array<std::size_t, 3> const thirds{shift % 3, (shift / 3) % 3, shift / 9};
        SurfaceNetsGrid grid = base;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            grid.min_mm[axis] -= static_cast<double>(thirds[axis]) / 3.0 * base.cell_mm;
        }
        EntityMeshData mesh = buildSurfaceNets(outside, grid, tone);
        std::size_t const folded = foldedTriangles(mesh);
        if (folded < best_folded) {
            best_folded = folded;
            best = std::move(mesh);
        }
        if (best_folded == 0) break;
    }
    return best;
}

void bootSkinRing(BootBox const& box, EntityMeshData& mesh) {
    double girth = 0.0;
    for (BootProfileRing const& ring : k_boot_profile) {
        double const a = box.half[0] * ring.width;
        double const b = box.half[1] * ring.depth;
        girth = std::max(girth, std::numbers::pi * ((3.0 * (a + b)) -
                                                    std::sqrt(((3.0 * a) + b) * (a + (3.0 * b)))));
    }
    for (EntityVertex& vertex : mesh.vertices) {
        BootRing const ring = bootRingAt(box, alongOf(box, vertex.position[2]));
        double const phi = std::atan2((vertex.position[1] - ring.center[1]) / ring.half_height,
                                      (vertex.position[0] - ring.center[0]) / ring.half_width);
        vertex.skin_ring = {static_cast<float>(std::cos(phi)), static_cast<float>(std::sin(phi))};
        vertex.skin_girth_mm = static_cast<float>(girth);
    }
}

}  // namespace unbound::render3d
