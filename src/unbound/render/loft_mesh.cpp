/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/loft_mesh.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <utility>
#include <vector>

namespace unbound::render3d {

namespace {

struct P3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

P3 operator+(P3 const& a, P3 const& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator-(P3 const& a, P3 const& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator*(P3 const& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dotP(P3 const& a, P3 const& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P3 crossP(P3 const& a, P3 const& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double lengthP(P3 const& a) { return std::sqrt(dotP(a, a)); }
P3 unitOrZero(P3 const& a) {
    double const len = lengthP(a);
    return len > 0.0 ? a * (1.0 / len) : P3{};
}

P3 toP3(std::array<float, 3> const& v) {
    return {static_cast<double>(v[0]), static_cast<double>(v[1]), static_cast<double>(v[2])};
}

std::array<float, 3> toFloat3(P3 const& v) {
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

}  // namespace

EntityMeshData buildLoft(std::span<LoftRing const> rings, int segments, MeshTone tone) {
    if (rings.size() < 2 || segments < 3) return {};
    for (LoftRing const& ring : rings) {
        if (lengthP(toP3(ring.axis_a)) == 0.0 || lengthP(toP3(ring.axis_b)) == 0.0) return {};
    }
    std::size_t const ring_count = rings.size();
    auto const segment_count = static_cast<std::size_t>(segments);
    std::vector<P3> positions;
    positions.reserve(ring_count * segment_count + 2);
    for (LoftRing const& ring : rings) {
        P3 const center = toP3(ring.center);
        P3 const axis_a = toP3(ring.axis_a);
        P3 const axis_b = toP3(ring.axis_b);
        for (std::size_t j = 0; j < segment_count; ++j) {
            double const t = 2.0 * std::numbers::pi * static_cast<double>(j) /
                             static_cast<double>(segment_count);
            positions.push_back(center + axis_a * std::cos(t) + axis_b * std::sin(t));
        }
    }
    positions.push_back(toP3(rings.front().center));
    positions.push_back(toP3(rings.back().center));
    auto const first_center = static_cast<std::uint32_t>(ring_count * segment_count);
    std::uint32_t const last_center = first_center + 1;

    bool const forward_winding = dotP(crossP(toP3(rings[0].axis_a), toP3(rings[0].axis_b)),
                                      toP3(rings[1].center) - toP3(rings[0].center)) >= 0.0;
    auto const point = [segment_count](std::size_t ring, std::size_t j) {
        return static_cast<std::uint32_t>(ring * segment_count + j % segment_count);
    };

    std::vector<P3> normal_sums(positions.size());
    std::vector<std::uint32_t> indices;
    indices.reserve(6 * segment_count * ring_count);
    auto const add_triangle = [&indices](std::uint32_t i0, std::uint32_t i1, std::uint32_t i2) {
        indices.push_back(i0);
        indices.push_back(i1);
        indices.push_back(i2);
    };
    auto const add_face_normal = [&normal_sums](std::initializer_list<std::uint32_t> corners,
                                                P3 const& normal) {
        P3 const unit = unitOrZero(normal);
        for (std::uint32_t const corner : corners) normal_sums[corner] = normal_sums[corner] + unit;
    };

    for (std::size_t r = 0; r + 1 < ring_count; ++r) {
        for (std::size_t j = 0; j < segment_count; ++j) {
            std::uint32_t const p00 = point(r, j);
            std::uint32_t const p01 = point(r, j + 1);
            std::uint32_t const p10 = point(r + 1, j);
            std::uint32_t const p11 = point(r + 1, j + 1);
            P3 const diagonal_normal =
                crossP(positions[p11] - positions[p00], positions[p10] - positions[p01]);
            if (forward_winding) {
                add_triangle(p00, p01, p11);
                add_triangle(p00, p11, p10);
                add_face_normal({p00, p01, p10, p11}, diagonal_normal);
            } else {
                add_triangle(p00, p11, p01);
                add_triangle(p00, p10, p11);
                add_face_normal({p00, p01, p10, p11}, diagonal_normal * -1.0);
            }
        }
    }
    std::size_t const last_ring = ring_count - 1;
    for (std::size_t j = 0; j < segment_count; ++j) {
        std::uint32_t const first_j = point(0, j);
        std::uint32_t const first_next = point(0, j + 1);
        std::uint32_t const last_j = point(last_ring, j);
        std::uint32_t const last_next = point(last_ring, j + 1);
        std::array<std::uint32_t, 3> const start_cap =
            forward_winding ? std::array<std::uint32_t, 3>{first_center, first_next, first_j}
                            : std::array<std::uint32_t, 3>{first_center, first_j, first_next};
        std::array<std::uint32_t, 3> const end_cap =
            forward_winding ? std::array<std::uint32_t, 3>{last_center, last_j, last_next}
                            : std::array<std::uint32_t, 3>{last_center, last_next, last_j};
        for (std::array<std::uint32_t, 3> const& cap : {start_cap, end_cap}) {
            add_triangle(cap[0], cap[1], cap[2]);
            add_face_normal({cap[0], cap[1], cap[2]},
                            crossP(positions[cap[1]] - positions[cap[0]],
                                   positions[cap[2]] - positions[cap[0]]));
        }
    }

    EntityMeshData mesh;
    mesh.vertices.reserve(positions.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
        mesh.vertices.push_back(EntityVertex{.position = toFloat3(positions[i]),
                                             .normal = toFloat3(unitOrZero(normal_sums[i])),
                                             .tone = static_cast<std::uint32_t>(tone)});
    }
    mesh.indices = std::move(indices);
    return mesh;
}

EntityMeshData buildCappedLoft(std::span<LoftRing const> rings, int segments, MeshTone tone) {
    EntityMeshData const smooth = buildLoft(rings, segments, tone);
    if (smooth.vertices.empty()) return {};
    std::size_t const ring_count = rings.size();
    auto const segment_count = static_cast<std::size_t>(segments);
    std::size_t const wall_count = ring_count * segment_count;
    auto const first_ring_base = static_cast<std::uint32_t>(wall_count);
    auto const first_center = static_cast<std::uint32_t>(wall_count + segment_count);
    auto const last_ring_base = first_center + 1;
    auto const last_center = static_cast<std::uint32_t>(wall_count + 2 * segment_count + 1);
    auto const smooth_center = static_cast<std::uint32_t>(wall_count);
    auto const smooth_last_ring = static_cast<std::uint32_t>((ring_count - 1) * segment_count);

    bool const forward_winding = dotP(crossP(toP3(rings[0].axis_a), toP3(rings[0].axis_b)),
                                      toP3(rings[1].center) - toP3(rings[0].center)) >= 0.0;
    auto const position = [&smooth](std::size_t index) {
        return toP3(smooth.vertices[index].position);
    };
    auto const point = [segment_count](std::size_t ring, std::size_t j) {
        return ring * segment_count + j % segment_count;
    };
    std::vector<P3> normal_sums(wall_count);
    for (std::size_t r = 0; r + 1 < ring_count; ++r) {
        for (std::size_t j = 0; j < segment_count; ++j) {
            std::size_t const p00 = point(r, j);
            std::size_t const p01 = point(r, j + 1);
            std::size_t const p10 = point(r + 1, j);
            std::size_t const p11 = point(r + 1, j + 1);
            P3 const diagonal_normal =
                crossP(position(p11) - position(p00), position(p10) - position(p01));
            P3 const unit = unitOrZero(forward_winding ? diagonal_normal : diagonal_normal * -1.0);
            for (std::size_t const corner : {p00, p01, p10, p11}) {
                normal_sums[corner] = normal_sums[corner] + unit;
            }
        }
    }

    EntityMeshData mesh;
    mesh.vertices.reserve(wall_count + 2 * segment_count + 2);
    for (std::size_t i = 0; i < wall_count; ++i) {
        mesh.vertices.push_back(EntityVertex{.position = smooth.vertices[i].position,
                                             .normal = toFloat3(unitOrZero(normal_sums[i])),
                                             .tone = static_cast<std::uint32_t>(tone)});
    }
    std::size_t const wall_indices = 6 * segment_count * (ring_count - 1);
    auto const cap_normal = [&](std::size_t first_triangle) {
        P3 const p0 = position(smooth.indices[first_triangle]);
        P3 const p1 = position(smooth.indices[first_triangle + 1]);
        P3 const p2 = position(smooth.indices[first_triangle + 2]);
        return toFloat3(unitOrZero(crossP(p1 - p0, p2 - p0)));
    };
    std::array<float, 3> const first_normal = cap_normal(wall_indices);
    std::array<float, 3> const last_normal = cap_normal(wall_indices + 3);
    auto const add_cap_vertex = [&](std::size_t source, std::array<float, 3> const& normal) {
        mesh.vertices.push_back(EntityVertex{.position = smooth.vertices[source].position,
                                             .normal = normal,
                                             .tone = static_cast<std::uint32_t>(tone)});
    };
    for (std::size_t j = 0; j < segment_count; ++j) add_cap_vertex(j, first_normal);
    add_cap_vertex(smooth_center, first_normal);
    for (std::size_t j = 0; j < segment_count; ++j) {
        add_cap_vertex(smooth_last_ring + j, last_normal);
    }
    add_cap_vertex(smooth_center + 1, last_normal);

    mesh.indices.reserve(smooth.indices.size());
    for (std::size_t i = 0; i < smooth.indices.size(); ++i) {
        std::uint32_t index = smooth.indices[i];
        if (i >= wall_indices) {
            if (index == smooth_center) {
                index = first_center;
            } else if (index == smooth_center + 1) {
                index = last_center;
            } else if (index < segment_count) {
                index += first_ring_base;
            } else {
                index = index - smooth_last_ring + last_ring_base;
            }
        }
        mesh.indices.push_back(index);
    }
    return mesh;
}

EntityMeshData buildFacetedLoft(std::span<LoftRing const> rings, int segments, MeshTone tone) {
    EntityMeshData const smooth = buildLoft(rings, segments, tone);
    EntityMeshData mesh;
    mesh.vertices.reserve(smooth.indices.size());
    mesh.indices.reserve(smooth.indices.size());
    for (std::size_t i = 0; i + 2 < smooth.indices.size(); i += 3) {
        P3 const p0 = toP3(smooth.vertices[smooth.indices[i]].position);
        P3 const p1 = toP3(smooth.vertices[smooth.indices[i + 1]].position);
        P3 const p2 = toP3(smooth.vertices[smooth.indices[i + 2]].position);
        std::array<float, 3> const normal = toFloat3(unitOrZero(crossP(p1 - p0, p2 - p0)));
        for (P3 const& corner : {p0, p1, p2}) {
            mesh.indices.push_back(static_cast<std::uint32_t>(mesh.vertices.size()));
            mesh.vertices.push_back(EntityVertex{.position = toFloat3(corner),
                                                 .normal = normal,
                                                 .tone = static_cast<std::uint32_t>(tone)});
        }
    }
    return mesh;
}

int loftSegments(std::span<LoftRing const> rings, render::MeshQuality quality) {
    double largest = 0.0;
    for (LoftRing const& ring : rings) {
        for (std::array<float, 3> const& axis : {ring.axis_a, ring.axis_b}) {
            double const length = std::sqrt(static_cast<double>(axis[0]) * axis[0] +
                                            static_cast<double>(axis[1]) * axis[1] +
                                            static_cast<double>(axis[2]) * axis[2]);
            if (length > largest) largest = length;
        }
    }
    return render::segmentsAround(largest, quality);
}

}  // namespace unbound::render3d
