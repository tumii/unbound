/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <tuple>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/surface_nets.hpp"

// buildSurfaceNetsBand against buildSurfaceNets on a stadium-sized wall: a 60 m x 5 m x 13 m cliff
// of four vertical cylinders and three yawed boxes, at a 150 mm cell.
namespace unbound::render3d {
namespace {

using Sdf = std::function<double(std::array<double, 3>)>;

double length2(double x, double y) { return std::sqrt(x * x + y * y); }

// A vertical (z-up) capped cylinder standing on z = 0.
Sdf cylinder(double cx, double cy, double radius, double height) {
    return [=](std::array<double, 3> p) {
        double const dr = length2(p[0] - cx, p[1] - cy) - radius;
        double const dz = std::fabs(p[2] - 0.5 * height) - 0.5 * height;
        return std::min(std::max(dr, dz), 0.0) + length2(std::max(dr, 0.0), std::max(dz, 0.0));
    };
}

// A box of half extents (hx, hy, hz) yawed by `yaw` about z, standing on z = 0.
Sdf yawedBox(double cx, double cy, double yaw, double hx, double hy, double hz) {
    double const c = std::cos(yaw);
    double const s = std::sin(yaw);
    return [=](std::array<double, 3> p) {
        double const dx = p[0] - cx;
        double const dy = p[1] - cy;
        std::array<double, 3> const q{std::fabs((c * dx) + (s * dy)) - hx,
                                      std::fabs((-s * dx) + (c * dy)) - hy,
                                      std::fabs(p[2] - hz) - hz};
        double const ox = std::max(q[0], 0.0);
        double const oy = std::max(q[1], 0.0);
        double const oz = std::max(q[2], 0.0);
        return std::sqrt((ox * ox) + (oy * oy) + (oz * oz)) +
               std::min(std::max({q[0], q[1], q[2]}), 0.0);
    };
}

using Key = std::tuple<std::array<float, 3>, std::array<float, 3>, std::uint32_t>;
using Tri = std::array<Key, 3>;

std::vector<Tri> canonicalTriangles(EntityMeshData const& m) {
    std::vector<Tri> out;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        Tri tri{};
        for (int k = 0; k < 3; ++k) {
            EntityVertex const& v = m.vertices.at(m.indices[t + k]);
            tri[k] = Key{v.position, v.normal, v.tone};
        }
        std::rotate(tri.begin(), std::min_element(tri.begin(), tri.end()), tri.end());
        out.push_back(tri);
    }
    std::sort(out.begin(), out.end());
    return out;
}

TEST(BuildSurfaceNetsBandSmokeTest, AStadiumWallGivesTheDenseTrianglesForFewerSdfCalls) {
    // In mm; the wall runs along x, 60 m long, about 5 m deep, 13 m tall.
    std::vector<Sdf> const parts{
        cylinder(3'000.0, 0.0, 2'500.0, 13'000.0),
        cylinder(22'000.0, 300.0, 2'200.0, 11'000.0),
        cylinder(38'000.0, -200.0, 2'400.0, 12'500.0),
        cylinder(57'000.0, 0.0, 2'500.0, 10'000.0),
        yawedBox(12'500.0, 0.0, 0.08, 9'000.0, 1'800.0, 4'500.0),
        yawedBox(30'000.0, 0.0, -0.12, 8'500.0, 2'000.0, 6'000.0),
        yawedBox(47'500.0, 0.0, 0.2, 9'000.0, 1'700.0, 5'000.0),
    };
    std::size_t dense_calls = 0;
    std::size_t band_calls = 0;
    auto wall = [&parts](std::array<double, 3> p) {
        double d = parts.front()(p);
        for (Sdf const& f : parts) d = std::min(d, f(p));
        return d;
    };
    Sdf const count_dense = [&](std::array<double, 3> p) {
        ++dense_calls;
        return wall(p);
    };
    Sdf const count_band = [&](std::array<double, 3> p) {
        ++band_calls;
        return wall(p);
    };
    double const cell = 150.0;
    // 1 m of margin round the wall; the ground side (z < 0) is open, the rest closed.
    SurfaceNetsGrid const g{{-1'000.0, -4'000.0, -500.0}, cell, {414, 54, 97}};
    EntityMeshData const dense = buildSurfaceNets(count_dense, g, MeshTone::k_primary);
    EntityMeshData const band = buildSurfaceNetsBand(count_band, g, 1.0, MeshTone::k_primary);
    ASSERT_FALSE(dense.indices.empty());
    EXPECT_EQ(canonicalTriangles(band), canonicalTriangles(dense));
    EXPECT_LT(band_calls, dense_calls);
}

}  // namespace
}  // namespace unbound::render3d
