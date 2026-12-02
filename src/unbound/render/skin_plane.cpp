/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/skin_plane.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <vector>

#include "src/unbound/render/mail_pattern.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {
namespace {

using mp_units::si::unit_symbols::mm;

static_assert(k_skin_plane_girth_mm == 24.0f * k_mail_scale_width_mm);
static_assert(k_skin_plane_girth_mm == 25.0f * k_hex_cell_mm);
static_assert(k_skin_plane_girth_mm == 120.0f * k_skin_cell_mm);

/// \brief The body point `(right, forward, up)` (mm) of mesh position `position` on a part whose
///   rest joint is `joint`.
std::array<double, 3> bodyPoint(std::array<float, 3> const& position, FrameOffsetMm joint) {
    return {
        static_cast<double>(position[0]) + static_cast<double>(joint.right.numerical_value_in(mm)),
        static_cast<double>(position[2]) +
            static_cast<double>(joint.forward.numerical_value_in(mm)),
        static_cast<double>(position[1]) + static_cast<double>(joint.up.numerical_value_in(mm))};
}

/// \brief Whether `tone` carries the mail bit.
bool isMail(std::uint32_t tone) { return (tone & k_tone_mail_bit) != 0u; }

}  // namespace

SkinFace skinFaceOf(std::array<double, 3> const& normal, std::array<double, 3> const& centroid,
                    std::optional<SkinBox> const& box) {
    if (normal[1] >= k_skin_top_min_up) return SkinFace::k_top;
    if (!box.has_value()) return SkinFace::k_ring;
    for (std::size_t axis = 0; axis < 3; ++axis) {
        if (centroid[axis] < box->low[axis] || centroid[axis] > box->high[axis]) {
            return SkinFace::k_ring;
        }
    }
    return std::abs(normal[2]) >= std::abs(normal[0]) ? SkinFace::k_rear : SkinFace::k_side;
}

EntityVertex planeSkinVertex(EntityVertex const& vertex, SkinFace face, FrameOffsetMm joint) {
    std::array<double, 3> const b = bodyPoint(vertex.position, joint);
    MeshAxis axis = MeshAxis::k_neg_y;
    double a = b[0];
    double t = -b[2];
    if (face == SkinFace::k_top) {
        axis = MeshAxis::k_neg_z;
        t = -b[1];
    } else if (face == SkinFace::k_side) {
        a = b[0] >= 0.0 ? b[1] : -b[1];
    }
    double const phi = 2.0 * std::numbers::pi * a / static_cast<double>(k_skin_plane_girth_mm);
    std::uint32_t const axis_bits = k_tone_mail_axis_mask << k_tone_mail_axis_shift;
    EntityVertex mapped = vertex;
    mapped.tone =
        (vertex.tone & ~axis_bits) | (static_cast<std::uint32_t>(axis) << k_tone_mail_axis_shift);
    mapped.skin_ring = {static_cast<float>(std::cos(phi)), static_cast<float>(std::sin(phi))};
    mapped.skin_girth_mm = k_skin_plane_girth_mm;
    mapped.skin_t_mm = static_cast<float>(t);
    return mapped;
}

void planeMapSkin(EntityMeshData& mesh, FrameOffsetMm joint, std::optional<SkinBox> const& box) {
    constexpr std::uint32_t k_none = std::numeric_limits<std::uint32_t>::max();
    constexpr double k_degenerate_mm2 = 1e-9;
    std::vector<std::array<std::uint32_t, 3>> copies(mesh.vertices.size(),
                                                     {k_none, k_none, k_none});
    for (std::size_t first = 0; first + 2 < mesh.indices.size(); first += 3) {
        std::array<std::uint32_t, 3> const corner{mesh.indices[first], mesh.indices[first + 1],
                                                  mesh.indices[first + 2]};
        if (!isMail(mesh.vertices[corner[0]].tone) || !isMail(mesh.vertices[corner[1]].tone) ||
            !isMail(mesh.vertices[corner[2]].tone)) {
            continue;
        }
        std::array<std::array<double, 3>, 3> p{};
        for (std::size_t k = 0; k < 3; ++k) {
            for (std::size_t axis = 0; axis < 3; ++axis) {
                p[k][axis] = static_cast<double>(mesh.vertices[corner[k]].position[axis]);
            }
        }
        std::array<double, 3> const u{p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]};
        std::array<double, 3> const v{p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]};
        std::array<double, 3> normal{(u[1] * v[2]) - (u[2] * v[1]), (u[2] * v[0]) - (u[0] * v[2]),
                                     (u[0] * v[1]) - (u[1] * v[0])};
        double const length = std::hypot(normal[0], normal[1], normal[2]);
        if (!(length > k_degenerate_mm2)) continue;
        for (double& component : normal) component /= length;
        std::array<double, 3> centroid{};
        for (std::uint32_t const index : corner) {
            std::array<double, 3> const b = bodyPoint(mesh.vertices[index].position, joint);
            for (std::size_t axis = 0; axis < 3; ++axis) centroid[axis] += b[axis] / 3.0;
        }
        SkinFace const face = skinFaceOf(normal, centroid, box);
        if (face == SkinFace::k_ring) continue;
        std::size_t const slot = static_cast<std::size_t>(face) - 1;
        for (std::size_t k = 0; k < 3; ++k) {
            std::uint32_t& copy = copies[corner[k]][slot];
            if (copy == k_none) {
                copy = static_cast<std::uint32_t>(mesh.vertices.size());
                mesh.vertices.push_back(planeSkinVertex(mesh.vertices[corner[k]], face, joint));
            }
            mesh.indices[first + k] = copy;
        }
    }
}

}  // namespace unbound::render3d
