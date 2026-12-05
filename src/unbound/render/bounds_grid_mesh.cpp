/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/bounds_grid_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>

#include "src/unbound/render/bounds_grid_tuning.hpp"

namespace unbound::render3d {

namespace {

TerrainVertex makeVertex(float x_mm, float y_mm, float z_mm, std::array<float, 3> const& normal) {
    return TerrainVertex{{x_mm, y_mm, z_mm}, normal};
}

// One face's quad in its own (base, tangent1, tangent2) parametrization, with `normal` the
// inward-pointing unit vector: tangent1 x tangent2 must equal `normal` for the two triangles
// (v0,v1,v2)/(v0,v2,v3) to wind CCW seen from inside the play area (buildBoundsGridMesh's own
// doc). `out` receives 4 vertices and 6 indices (offset by the vertex base already in `out`).
void appendFace(BoundsGridMesh* out, std::array<float, 3> const& base,
                std::array<float, 3> const& tangent1, std::array<float, 3> const& tangent2,
                std::array<float, 3> const& normal) {
    std::uint32_t const first = static_cast<std::uint32_t>(out->vertices.size());
    auto const at = [&](float u, float v) {
        return makeVertex(base[0] + tangent1[0] * u + tangent2[0] * v,
                          base[1] + tangent1[1] * u + tangent2[1] * v,
                          base[2] + tangent1[2] * u + tangent2[2] * v, normal);
    };
    out->vertices.push_back(at(0.0f, 0.0f));
    out->vertices.push_back(at(1.0f, 0.0f));
    out->vertices.push_back(at(1.0f, 1.0f));
    out->vertices.push_back(at(0.0f, 1.0f));
    out->indices.push_back(first + 0);
    out->indices.push_back(first + 1);
    out->indices.push_back(first + 2);
    out->indices.push_back(first + 0);
    out->indices.push_back(first + 2);
    out->indices.push_back(first + 3);
}

/// \brief The unit direction from a circle's centre toward boundary vertex `index` of
///   k_bounds_circle_segments, index k_bounds_circle_segments wrapping to 0 so the ring closes
///   exactly.
std::array<double, 2> circleDirection(int index) {
    int const wrapped = index % unbound::render::k_bounds_circle_segments;
    double const angle = 2.0 * std::numbers::pi * static_cast<double>(wrapped) /
                         static_cast<double>(unbound::render::k_bounds_circle_segments);
    return {std::cos(angle), std::sin(angle)};
}

/// \brief Appends the quad (a0, a1, a2, a3) with one normal per vertex as the two triangles
///   (a0, a1, a2) and (a0, a2, a3).
void appendQuad(BoundsGridMesh* out, std::array<TerrainVertex, 4> const& corners) {
    std::uint32_t const first = static_cast<std::uint32_t>(out->vertices.size());
    out->vertices.insert(out->vertices.end(), corners.begin(), corners.end());
    for (std::uint32_t const offset : {0u, 1u, 2u, 0u, 2u, 3u}) {
        out->indices.push_back(first + offset);
    }
}

/// \brief The circle wall of buildBoundsGridMesh.
/// \detail Per segment the corners run bottom-start, top-start, top-end, bottom-end, so the
///   first edge is +z and the second heads along the CCW tangent: z x tangent is the inward
///   radial direction, CCW seen from inside.
BoundsGridMesh buildCircleWall(PlayBoundsMm const& bounds, double z_min_mm, double z_max_mm) {
    if (!(bounds.radius_mm > 0.0) || !(z_min_mm < z_max_mm)) {
        throw std::invalid_argument("buildBoundsGridMesh: degenerate circle or z range");
    }
    float const z_min = static_cast<float>(z_min_mm);
    float const z_max = static_cast<float>(z_max_mm);
    auto const vertex_at = [&](int index, float z) {
        std::array<double, 2> const dir = circleDirection(index);
        return makeVertex(static_cast<float>(bounds.center_x_mm + dir[0] * bounds.radius_mm),
                          static_cast<float>(bounds.center_y_mm + dir[1] * bounds.radius_mm), z,
                          {static_cast<float>(-dir[0]), static_cast<float>(-dir[1]), 0.0f});
    };
    BoundsGridMesh mesh;
    for (int i = 0; i < unbound::render::k_bounds_circle_segments; ++i) {
        appendQuad(&mesh, {vertex_at(i, z_min), vertex_at(i, z_max), vertex_at(i + 1, z_max),
                           vertex_at(i + 1, z_min)});
    }
    return mesh;
}

/// \brief The circle annulus of buildBoundsRingMesh.
/// \detail Per segment the corners run inner-start, outer-start, outer-end, inner-end: radial
///   out then CCW tangent, whose cross product is +z.
BoundsGridMesh buildCircleRing(PlayBoundsMm const& bounds, double z_mm, double ring_width_mm) {
    if (!(bounds.radius_mm > 0.0) || !(ring_width_mm > 0.0) || ring_width_mm > bounds.radius_mm) {
        throw std::invalid_argument("buildBoundsRingMesh: ring_width_mm out of range");
    }
    float const z = static_cast<float>(z_mm);
    double const inner_radius_mm = bounds.radius_mm - ring_width_mm;
    auto const vertex_at = [&](int index, double radius_mm) {
        std::array<double, 2> const dir = circleDirection(index);
        return makeVertex(static_cast<float>(bounds.center_x_mm + dir[0] * radius_mm),
                          static_cast<float>(bounds.center_y_mm + dir[1] * radius_mm), z,
                          {0.0f, 0.0f, 1.0f});
    };
    BoundsGridMesh mesh;
    for (int i = 0; i < unbound::render::k_bounds_circle_segments; ++i) {
        appendQuad(&mesh, {vertex_at(i, inner_radius_mm), vertex_at(i, bounds.radius_mm),
                           vertex_at(i + 1, bounds.radius_mm), vertex_at(i + 1, inner_radius_mm)});
    }
    return mesh;
}

}  // namespace

BoundsGridMesh buildBoundsGridMesh(PlayBoundsMm const& bounds, double z_min_mm, double z_max_mm) {
    if (bounds.shape == PlayBoundsShape::k_circle) {
        return buildCircleWall(bounds, z_min_mm, z_max_mm);
    }
    if (!(bounds.min_x_mm < bounds.max_x_mm) || !(bounds.min_y_mm < bounds.max_y_mm) ||
        !(z_min_mm < z_max_mm)) {
        throw std::invalid_argument("buildBoundsGridMesh: degenerate bounds or z range");
    }

    float const min_x = static_cast<float>(bounds.min_x_mm);
    float const max_x = static_cast<float>(bounds.max_x_mm);
    float const min_y = static_cast<float>(bounds.min_y_mm);
    float const max_y = static_cast<float>(bounds.max_y_mm);
    float const z_min = static_cast<float>(z_min_mm);
    float const z_max = static_cast<float>(z_max_mm);
    float const width_x = max_x - min_x;
    float const width_y = max_y - min_y;
    float const height_z = z_max - z_min;

    BoundsGridMesh mesh;

    // min_x face: inward normal +x; tangent1 = +y, tangent2 = +z (y x z = x).
    appendFace(&mesh, {min_x, min_y, z_min}, {0.0f, width_y, 0.0f}, {0.0f, 0.0f, height_z},
               {1.0f, 0.0f, 0.0f});
    // max_x face: inward normal -x; tangent1 = +z, tangent2 = +y (z x y = -x).
    appendFace(&mesh, {max_x, min_y, z_min}, {0.0f, 0.0f, height_z}, {0.0f, width_y, 0.0f},
               {-1.0f, 0.0f, 0.0f});
    // min_y face: inward normal +y; tangent1 = +z, tangent2 = +x (z x x = y).
    appendFace(&mesh, {min_x, min_y, z_min}, {0.0f, 0.0f, height_z}, {width_x, 0.0f, 0.0f},
               {0.0f, 1.0f, 0.0f});
    // max_y face: inward normal -y; tangent1 = +x, tangent2 = +z (x x z = -y).
    appendFace(&mesh, {min_x, max_y, z_min}, {width_x, 0.0f, 0.0f}, {0.0f, 0.0f, height_z},
               {0.0f, -1.0f, 0.0f});

    return mesh;
}

BoundsGridMesh buildBoundsRingMesh(PlayBoundsMm const& bounds, double z_mm, double ring_width_mm) {
    if (bounds.shape == PlayBoundsShape::k_circle) {
        return buildCircleRing(bounds, z_mm, ring_width_mm);
    }
    if (!(bounds.min_x_mm < bounds.max_x_mm) || !(bounds.min_y_mm < bounds.max_y_mm)) {
        throw std::invalid_argument("buildBoundsRingMesh: degenerate bounds");
    }
    double const width_x_mm = bounds.max_x_mm - bounds.min_x_mm;
    double const width_y_mm = bounds.max_y_mm - bounds.min_y_mm;
    if (!(ring_width_mm > 0.0) || 2.0 * ring_width_mm > std::min(width_x_mm, width_y_mm)) {
        throw std::invalid_argument("buildBoundsRingMesh: ring_width_mm out of range");
    }

    float const min_x = static_cast<float>(bounds.min_x_mm);
    float const max_x = static_cast<float>(bounds.max_x_mm);
    float const min_y = static_cast<float>(bounds.min_y_mm);
    float const max_y = static_cast<float>(bounds.max_y_mm);
    float const z = static_cast<float>(z_mm);
    float const w = static_cast<float>(ring_width_mm);
    float const width_x = max_x - min_x;
    float const width_y = max_y - min_y;
    std::array<float, 3> const up{0.0f, 0.0f, 1.0f};

    BoundsGridMesh mesh;
    // Bottom and top strips span the full x width (x cross y = z), so the four corners are
    // covered without a separate mitered piece.
    appendFace(&mesh, {min_x, min_y, z}, {width_x, 0.0f, 0.0f}, {0.0f, w, 0.0f}, up);
    appendFace(&mesh, {min_x, max_y - w, z}, {width_x, 0.0f, 0.0f}, {0.0f, w, 0.0f}, up);
    // Left and right strips fill the remaining y span between the two strips above.
    appendFace(&mesh, {min_x, min_y + w, z}, {w, 0.0f, 0.0f}, {0.0f, width_y - 2.0f * w, 0.0f}, up);
    appendFace(&mesh, {max_x - w, min_y + w, z}, {w, 0.0f, 0.0f}, {0.0f, width_y - 2.0f * w, 0.0f},
               up);
    return mesh;
}

PlayBoundsMm insetBounds(PlayBoundsMm const& bounds, double inset_mm) {
    if (bounds.shape == PlayBoundsShape::k_circle) {
        if (inset_mm < 0.0 || inset_mm >= bounds.radius_mm) {
            throw std::invalid_argument("insetBounds: inset_mm out of range");
        }
        return circleBounds(bounds.center_x_mm, bounds.center_y_mm, bounds.radius_mm - inset_mm);
    }
    double const width_mm = bounds.max_x_mm - bounds.min_x_mm;
    double const height_mm = bounds.max_y_mm - bounds.min_y_mm;
    double const smaller_side_mm = std::min(width_mm, height_mm);
    if (inset_mm < 0.0 || inset_mm >= smaller_side_mm / 2.0) {
        throw std::invalid_argument("insetBounds: inset_mm out of range");
    }
    return PlayBoundsMm{bounds.min_x_mm + inset_mm, bounds.max_x_mm - inset_mm,
                        bounds.min_y_mm + inset_mm, bounds.max_y_mm - inset_mm};
}

}  // namespace unbound::render3d
