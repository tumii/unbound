/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/dome_shell_mesh.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace unbound::render3d {

namespace {

using Point = std::array<float, 3>;

Point difference(Point const& a, Point const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }

Point crossProduct(Point const& a, Point const& b) {
    return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]),
            (a[0] * b[1]) - (a[1] * b[0])};
}

float dotProduct(Point const& a, Point const& b) {
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

/// \brief The unit of `v`; the zero vector stays zero.
Point unitOf(Point const& v) {
    float const length = std::sqrt(dotProduct(v, v));
    if (length <= 0.0f) return {0.0f, 0.0f, 0.0f};
    return {v[0] / length, v[1] / length, v[2] / length};
}

/// \brief The one face over the grid: its vertices start at `first`, `flip` swaps the winding.
void addFaceTriangles(EntityMeshData& mesh, std::uint32_t first, int rings, int segments,
                      bool flip) {
    auto const at = [&](int ring, int j) {
        int const wrapped = j % segments;
        return first + static_cast<std::uint32_t>(1 + ((ring - 1) * segments) + wrapped);
    };
    auto const triangle = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
        mesh.indices.push_back(a);
        mesh.indices.push_back(flip ? c : b);
        mesh.indices.push_back(flip ? b : c);
    };
    for (int j = 0; j < segments; ++j) {
        triangle(first, at(1, j), at(1, j + 1));
        for (int ring = 1; ring < rings; ++ring) {
            triangle(at(ring, j), at(ring + 1, j), at(ring + 1, j + 1));
            triangle(at(ring, j), at(ring + 1, j + 1), at(ring, j + 1));
        }
    }
}

/// \brief Whether `shape` has its documented counts and a positive thickness.
bool wellFormed(DomeShellShape const& shape) {
    if (shape.rings < 1 || shape.segments < 3 || !(shape.thickness > 0.0f)) return false;
    std::size_t const points =
        1 + (static_cast<std::size_t>(shape.rings) * static_cast<std::size_t>(shape.segments));
    return shape.inner.size() == points && shape.normal.size() == points;
}

/// \brief Whether `j` turns counter-clockwise about the centre, seen from the centre's `+normal`.
bool turnsCounterClockwise(DomeShellShape const& shape) {
    float turn = 0.0f;
    for (int j = 0; j < shape.segments; ++j) {
        auto const here = static_cast<std::size_t>(1 + j);
        auto const next = static_cast<std::size_t>(1 + ((j + 1) % shape.segments));
        turn += dotProduct(crossProduct(difference(shape.inner[here], shape.inner[0]),
                                        difference(shape.inner[next], shape.inner[0])),
                           shape.normal[0]);
    }
    return turn >= 0.0f;
}

}  // namespace

EntityMeshData buildDomeShell(DomeShellShape const& shape) {
    if (!wellFormed(shape)) return {};
    std::size_t const points = shape.inner.size();
    EntityMeshData mesh;
    auto const tone = static_cast<std::uint32_t>(shape.tone);
    auto const rim_tone = static_cast<std::uint32_t>(shape.rim_tone);
    auto const outer_of = [&](std::size_t i) {
        Point const& p = shape.inner[i];
        Point const& n = shape.normal[i];
        return Point{p[0] + (shape.thickness * n[0]), p[1] + (shape.thickness * n[1]),
                     p[2] + (shape.thickness * n[2])};
    };
    auto const add_vertex = [&](Point const& position, Point const& normal, std::uint32_t t) {
        EntityVertex vertex{};
        vertex.position = position;
        vertex.normal = normal;
        vertex.tone = t;
        vertex.skin_t_mm = 1.0f;
        mesh.vertices.push_back(vertex);
    };
    for (std::size_t i = 0; i < points; ++i) {
        Point const& n = shape.normal[i];
        add_vertex(shape.inner[i], {-n[0], -n[1], -n[2]}, tone);
    }
    for (std::size_t i = 0; i < points; ++i) add_vertex(outer_of(i), shape.normal[i], tone);
    for (std::size_t i = 0; i < 2 * points; ++i) {
        std::size_t const point = i % points;
        int const ring =
            point == 0
                ? 0
                : 1 + static_cast<int>((point - 1) / static_cast<std::size_t>(shape.segments));
        mesh.vertices[i].skin_t_mm = static_cast<float>(ring) / static_cast<float>(shape.rings);
    }
    bool const counter_clockwise = turnsCounterClockwise(shape);
    addFaceTriangles(mesh, 0, shape.rings, shape.segments, counter_clockwise);
    addFaceTriangles(mesh, static_cast<std::uint32_t>(points), shape.rings, shape.segments,
                     !counter_clockwise);
    auto const rim_index = [&](int j) {
        return 1 +
               (static_cast<std::size_t>(shape.rings - 1) *
                static_cast<std::size_t>(shape.segments)) +
               static_cast<std::size_t>(j % shape.segments);
    };
    for (int j = 0; j < shape.segments; ++j) {
        std::size_t const here = rim_index(j);
        std::size_t const next = rim_index(j + 1);
        Point const low_a = shape.inner[here];
        Point const low_b = shape.inner[next];
        Point const high_a = outer_of(here);
        Point const high_b = outer_of(next);
        Point flat = unitOf(crossProduct(difference(low_b, low_a), difference(high_a, low_a)));
        Point const middle{(low_a[0] + low_b[0]) / 2.0f, (low_a[1] + low_b[1]) / 2.0f,
                           (low_a[2] + low_b[2]) / 2.0f};
        bool const away = dotProduct(flat, difference(middle, shape.inner[0])) >= 0.0f;
        if (!away) flat = {-flat[0], -flat[1], -flat[2]};
        auto const first = static_cast<std::uint32_t>(mesh.vertices.size());
        add_vertex(low_a, flat, rim_tone);
        add_vertex(low_b, flat, rim_tone);
        add_vertex(high_b, flat, rim_tone);
        add_vertex(high_a, flat, rim_tone);
        for (std::uint32_t const offset : {0u, 1u, 2u, 0u, 2u, 3u}) {
            mesh.indices.push_back(first + (away ? offset : (4u - offset) % 4u));
        }
    }
    return mesh;
}

}  // namespace unbound::render3d
