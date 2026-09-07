#include "src/unbound/render/bounds_grid_mesh.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>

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

}  // namespace

BoundsGridMesh buildBoundsGridMesh(PlayBoundsMm const& bounds, double z_min_mm, double z_max_mm) {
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
