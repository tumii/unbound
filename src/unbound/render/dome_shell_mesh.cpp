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

/// \brief `a + share (b - a)`.
Point mixed(Point const& a, Point const& b, float share) {
    return {a[0] + (share * (b[0] - a[0])), a[1] + (share * (b[1] - a[1])),
            a[2] + (share * (b[2] - a[2]))};
}

/// \brief `p + scale n`.
Point moved(Point const& p, Point const& n, float scale) {
    return {p[0] + (scale * n[0]), p[1] + (scale * n[1]), p[2] + (scale * n[2])};
}

}  // namespace

EntityMeshData buildDomeRimBand(DomeShellShape const& shape, float width, float lift) {
    if (!wellFormed(shape) || !(width > 0.0f) || !(lift > 0.0f)) return {};
    auto const segments = static_cast<std::size_t>(shape.segments);
    auto const grid = [&](int ring, std::size_t j) {
        if (ring == 0) return std::size_t{0};
        return 1 + (static_cast<std::size_t>(ring - 1) * segments) + j;
    };
    auto const outer_at = [&](std::size_t i) {
        return moved(shape.inner[i], shape.normal[i], shape.thickness);
    };
    std::array<std::vector<Point>, 4> sections;
    for (std::size_t j = 0; j < segments; ++j) {
        float left = width;
        Point walked = outer_at(grid(shape.rings, j));
        Point walked_normal = shape.normal[grid(shape.rings, j)];
        for (int ring = shape.rings; ring > 0 && left > 0.0f; --ring) {
            std::size_t const from = grid(ring, j);
            std::size_t const to = grid(ring - 1, j);
            Point const a = outer_at(from);
            Point const b = outer_at(to);
            Point const step = difference(b, a);
            float const length = std::sqrt(dotProduct(step, step));
            float const share = length > left ? left / length : 1.0f;
            walked = mixed(a, b, share);
            walked_normal = unitOf(mixed(shape.normal[from], shape.normal[to], share));
            left -= length;
        }
        std::size_t const edge = grid(shape.rings, j);
        Point const out = unitOf(difference(outer_at(edge), walked));
        sections[0].push_back(moved(moved(outer_at(edge), shape.normal[edge], lift), out, lift));
        sections[1].push_back(moved(walked, walked_normal, lift));
        sections[2].push_back(moved(walked, walked_normal, -shape.thickness / 2.0f));
        sections[3].push_back(moved(shape.inner[edge], out, lift));
    }
    float const sign = turnsCounterClockwise(shape) ? 1.0f : -1.0f;
    auto const tone = static_cast<std::uint32_t>(shape.rim_tone);
    EntityMeshData mesh;
    auto const segment_count = static_cast<std::uint32_t>(segments);
    for (std::size_t face = 0; face < sections.size(); ++face) {
        std::vector<Point> const& from = sections[face];
        std::vector<Point> const& to = sections[(face + 1) % sections.size()];
        auto const first = static_cast<std::uint32_t>(mesh.vertices.size());
        for (std::size_t j = 0; j < segments; ++j) {
            std::size_t const next = (j + 1) % segments;
            std::size_t const last = (j + segments - 1) % segments;
            Point const raw = unitOf(
                crossProduct(difference(from[next], from[last]), difference(to[j], from[j])));
            Point const normal{sign * raw[0], sign * raw[1], sign * raw[2]};
            for (Point const& position : {from[j], to[j]}) {
                EntityVertex vertex{};
                vertex.position = position;
                vertex.normal = normal;
                vertex.tone = tone;
                mesh.vertices.push_back(vertex);
            }
        }
        for (std::uint32_t j = 0; j < segment_count; ++j) {
            std::uint32_t const a = first + (2 * j);
            std::uint32_t const d = a + 1;
            std::uint32_t const b = first + (2 * ((j + 1) % segment_count));
            std::uint32_t const c = b + 1;
            std::array<std::uint32_t, 6> const ccw{a, b, c, a, c, d};
            std::array<std::uint32_t, 6> const cw{a, c, b, a, d, c};
            for (std::uint32_t const index : sign > 0.0f ? ccw : cw) mesh.indices.push_back(index);
        }
    }
    return mesh;
}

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
        mesh.vertices.push_back(vertex);
    };
    for (std::size_t i = 0; i < points; ++i) {
        Point const& n = shape.normal[i];
        add_vertex(shape.inner[i], {-n[0], -n[1], -n[2]}, tone);
    }
    for (std::size_t i = 0; i < points; ++i) add_vertex(outer_of(i), shape.normal[i], tone);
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
