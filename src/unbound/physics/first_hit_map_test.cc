/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// firstSolidHit on baked maps: the same answer with the map's structure grid and without it, and
// the smoke of a tick's flight straight at a pipe's wall.
namespace unbound {
namespace {

using V = Vec3<double>;
using Rng = std::mt19937_64;

double uniform(Rng& rng, double lo, double hi) {
    // Built from the raw bits: std::uniform_real_distribution differs between standard libraries.
    return lo + (hi - lo) * static_cast<double>(rng() >> 11U) * 0x1.0p-53;
}

void expectSameBits(V const& a, V const& b) {
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

}  // namespace

TEST(FirstSolidHitMapTest, TheGridChangesNoAnswerAndTheHitIsTheEarliestOfAllSolids) {
    struct Size {
        double radius;
        double axis;
    };
    constexpr std::array<Size, 3> k_sizes = {{{0.0, 0.0}, {120.0, 0.0}, {400.0, 1000.0}}};
    constexpr int k_paths = 300;
    for (std::string const name : {"katabatic_t2", "ubd_skatepark"}) {
        SCOPED_TRACE(name);
        GameMap const map = loadMap("maps/" + name + ".map.ubd");
        SolidSet const gridded{map};
        SolidSet const plain{map.structures};
        ASSERT_NE(gridded.grid(), nullptr);
        ASSERT_EQ(plain.grid(), nullptr);
        ASSERT_GT(map.structures.size(), 50u);
        Rng rng(11);
        int hits = 0;
        for (int n = 0; n < k_paths; ++n) {
            StructurePrimitive const& s = map.structures[rng() % map.structures.size()];
            Size const size = k_sizes[static_cast<std::size_t>(n) % k_sizes.size()];
            double const length = n % 2 == 0 ? 700.0 : 20000.0;
            MovingBody const body{
                .bottom_mm = {s.center_x_mm + uniform(rng, -8000, 8000),
                              s.center_y_mm + uniform(rng, -8000, 8000),
                              s.center_z_mm + uniform(rng, -4000, 4000)},
                .motion_mm = {uniform(rng, -length, length), uniform(rng, -length, length),
                              uniform(rng, -length, length) / 2.0},
                .radius_mm = size.radius,
                .axis_mm = size.axis};
            std::optional<SolidHit> const a = firstSolidHit(gridded, body);
            std::optional<SolidHit> const b = firstSolidHit(plain, body);
            ASSERT_EQ(a.has_value(), b.has_value()) << "path " << n;

            std::optional<double> earliest;
            for (StructurePrimitive const& solid : map.structures) {
                std::optional<FirstHit> const one = firstHit(solid, body);
                if (one && (!earliest || one->t < *earliest)) earliest = one->t;
            }
            ASSERT_EQ(a.has_value(), earliest.has_value()) << "path " << n;
            if (!a) continue;
            ++hits;
            EXPECT_EQ(a->solid_index, b->solid_index) << "path " << n;
            EXPECT_EQ(a->hit.t, b->hit.t) << "path " << n;
            expectSameBits(a->hit.normal, b->hit.normal);
            expectSameBits(a->hit.point_mm, b->hit.point_mm);
            EXPECT_NEAR(a->hit.t * magnitude(body.motion_mm), *earliest * magnitude(body.motion_mm),
                        1e-3)
                << "path " << n;
        }
        EXPECT_GT(hits, k_paths / 10);
        EXPECT_LT(hits, k_paths);
    }
}

// Smoke: one tick's flight of a point (694 mm) from inside each pipe of the skatepark straight at
// its ride surface, 300 mm away.
TEST(FirstSolidHitMapTest, APointFlyingAtAPipesWallStopsAtIt) {
    constexpr double k_travel_mm = 694.0;
    constexpr double k_gap_mm = 300.0;
    GameMap const map = loadMap("maps/ubd_skatepark.map.ubd");
    SolidSet const solids{map};
    int pipes = 0;
    int met_first = 0;
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        StructurePrimitive const& s = map.structures[i];
        if (s.kind != StructureKind::k_arc || !s.arc_concave || s.slope != 0.0) continue;
        if (s.radius_mm <= k_gap_mm) continue;
        ++pipes;
        double const angle = s.sweep_start_rad + s.sweep_rad / 2.0;
        V const out{std::sin(angle) * std::cos(s.yaw_rad), std::sin(angle) * std::sin(s.yaw_rad),
                    -std::cos(angle)};
        V const wall = V{s.center_x_mm, s.center_y_mm, s.center_z_mm} + out * s.radius_mm;
        MovingBody const point{.bottom_mm = wall - out * k_gap_mm, .motion_mm = out * k_travel_mm};
        std::optional<SolidHit> const hit = firstSolidHit(solids, point);
        ASSERT_TRUE(hit.has_value()) << "pipe " << i;
        EXPECT_LE(hit->hit.t * k_travel_mm, k_gap_mm + 1e-3) << "pipe " << i;
        if (hit->solid_index != i) continue;
        ++met_first;
        EXPECT_NEAR(hit->hit.t * k_travel_mm, k_gap_mm, 1e-3) << "pipe " << i;
        EXPECT_NEAR(dot(hit->hit.normal, out), -1.0, 1e-6) << "pipe " << i;
        EXPECT_NEAR(magnitude(hit->hit.point_mm - wall), 0.0, 1e-3) << "pipe " << i;
    }
    EXPECT_GT(pipes, 0);
    EXPECT_GT(met_first, 0);
}

}  // namespace unbound
