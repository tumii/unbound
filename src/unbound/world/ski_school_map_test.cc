/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubdev_ski_school.map.ubd, checked as relations against its generator's documented
// layout (maps/ubdev_ski_school_source/gen_ski_school.py): three identical cosine valleys centred
// on y = -40, 0, +40 m with half width 18 m, a terrain falling toward +x (steeper on the head west
// of -205 m than on the gentle part east of -185 m), one floating structured wall south of the
// valleys, one spawn zone per team clear of the valleys and the wall, and the map internal.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

/// Millimetres per metre.
constexpr double k_m = 1000.0;

// Documented in the generator: valley centres, half width.
constexpr double k_valley_centres_m[] = {-40.0, 0.0, 40.0};
constexpr double k_valley_half_width_m = 18.0;
constexpr double k_valley_period_m = 40.0;
// Outside the outer valleys: |y| >= 40 + 18 m.
constexpr double k_outside_valleys_m = 58.0;
// The head ends and the gentle part begins (the blend lies between).
constexpr double k_head_end_m = -205.0;
constexpr double k_gentle_start_m = -185.0;

GameMap const& skiMap() {
    static GameMap const k_map = loadMap("maps/ubdev_ski_school.map.ubd");
    return k_map;
}

double halfXM() { return skiMap().width_m / 2.0; }
double halfYM() { return skiMap().depth_m / 2.0; }

// Ground height in mm at (x, y) given in metres.
double groundMm(double x_m, double y_m) {
    return layerSurfaceAt(skiMap(), 0, x_m * k_m * mm, y_m * k_m * mm)
        .height_mm.numerical_value_in(mm);
}

// x samples on the head, in the blend and on the gentle part.
constexpr double k_sample_xs_m[] = {-230.0, -212.0, -200.0, -192.0, -150.0, 0.0, 100.0, 220.0};

StructurePrimitive const& theWall() { return skiMap().structures.front(); }

// --- valley identity ---

TEST(SkiSchoolMapTest, TheMiddleValleyRepeatsFortyMetresNorthAndSouth) {
    ASSERT_EQ(skiMap().layers.size(), 1u);
    for (double const x : k_sample_xs_m) {
        for (double const dy : {0.0, 6.0, -6.0, 12.0, -12.0, 17.0, -17.0}) {
            double const here = groundMm(x, dy);
            EXPECT_NEAR(groundMm(x, dy - k_valley_period_m), here, 1e-6) << x << "," << dy;
            EXPECT_NEAR(groundMm(x, dy + k_valley_period_m), here, 1e-6) << x << "," << dy;
        }
    }
}

// --- fall ---

TEST(SkiSchoolMapTest, AlongTheMiddleValleyTheGroundStrictlyFallsWithX) {
    for (double x = -halfXM() + 2.0; x + 2.0 <= halfXM() - 2.0; x += 2.0) {
        EXPECT_GT(groundMm(x, 0.0), groundMm(x + 2.0, 0.0)) << "x " << x;
    }
}

TEST(SkiSchoolMapTest, TheHeadDropsMorePerMetreThanTheGentlePart) {
    double const head_lo = -halfXM() + 2.0;
    double const head_hi = k_head_end_m - 1.0;
    double const gentle_lo = k_gentle_start_m + 1.0;
    double const gentle_hi = halfXM() - 2.0;
    double const head_drop =
        (groundMm(head_lo, 0.0) - groundMm(head_hi, 0.0)) / (head_hi - head_lo);
    double const gentle_drop =
        (groundMm(gentle_lo, 0.0) - groundMm(gentle_hi, 0.0)) / (gentle_hi - gentle_lo);
    EXPECT_GT(gentle_drop, 0.0);
    EXPECT_GT(head_drop, gentle_drop);
    // Also locally: every 2 m step on the head drops more than every step on the gentle part.
    double max_gentle_step = 0.0;
    for (double x = gentle_lo; x + 2.0 <= gentle_hi; x += 2.0) {
        max_gentle_step = std::max(max_gentle_step, groundMm(x, 0.0) - groundMm(x + 2.0, 0.0));
    }
    for (double x = head_lo; x + 2.0 <= head_hi; x += 2.0) {
        EXPECT_GT(groundMm(x, 0.0) - groundMm(x + 2.0, 0.0), max_gentle_step) << "x " << x;
    }
}

// --- cross-section ---

TEST(SkiSchoolMapTest, EachValleyIsLowestAtItsCentreAndRisesMonotonicallyToTheRidge) {
    for (double const x : k_sample_xs_m) {
        double const ridge = groundMm(x, -halfYM() + 2.0);
        for (double const c : k_valley_centres_m) {
            double const floor = groundMm(x, c);
            EXPECT_LT(floor, ridge) << "x " << x << " valley " << c;
            for (double const side : {-1.0, 1.0}) {
                double prev = floor;
                for (double d = 0.5; d <= k_valley_half_width_m; d += 0.5) {
                    double const h = groundMm(x, c + side * d);
                    EXPECT_GE(h, floor) << "x " << x << " valley " << c << " d " << side * d;
                    EXPECT_GE(h, prev) << "x " << x << " valley " << c << " d " << side * d;
                    EXPECT_LE(h, ridge) << "x " << x << " valley " << c << " d " << side * d;
                    prev = h;
                }
                EXPECT_NEAR(groundMm(x, c + side * k_valley_half_width_m), ridge, 1e-6)
                    << "x " << x << " valley " << c << " reaches the ridge at its edge";
            }
        }
    }
}

TEST(SkiSchoolMapTest, BetweenAndOutsideTheValleysTheGroundIsTheRidgePlane) {
    for (double const x : k_sample_xs_m) {
        double const ridge = groundMm(x, -halfYM() + 2.0);
        std::vector<double> ys;
        for (double y = 18.0; y <= 22.0; y += 0.5) {
            ys.push_back(y);
            ys.push_back(-y);
        }
        for (double y = k_outside_valleys_m; y <= halfYM() - 2.0; y += 3.0) {
            ys.push_back(y);
            ys.push_back(-y);
        }
        for (double const y : ys) EXPECT_NEAR(groundMm(x, y), ridge, 1e-6) << x << "," << y;
    }
}

// --- the wall ---

TEST(SkiSchoolMapTest, TheOnlyStructureIsAStructuredBox) {
    ASSERT_EQ(skiMap().structures.size(), 1u);
    EXPECT_EQ(theWall().kind, StructureKind::k_box);
    EXPECT_EQ(theWall().surface, StructureSurface::k_structured);
}

TEST(SkiSchoolMapTest, TheWallsLargeFacesArePlumbAndParallelToX) {
    ASSERT_EQ(skiMap().structures.size(), 1u);
    StructurePrimitive const& w = theWall();
    EXPECT_NEAR(w.pitch_rad, 0.0, 1e-9);
    EXPECT_NEAR(w.roll_rad, 0.0, 1e-9);
    // Yaw a multiple of a quarter turn; the thin local axis then lies along world y.
    double const quarters = w.yaw_rad / (std::numbers::pi / 2.0);
    double const q = std::round(quarters);
    EXPECT_NEAR(quarters, q, 1e-9);
    bool const swapped = static_cast<long>(std::abs(q)) % 2 == 1;
    double const thin_world_y = swapped ? w.half_x_mm : w.half_y_mm;
    double const long_world_x = swapped ? w.half_y_mm : w.half_x_mm;
    EXPECT_LT(thin_world_y, long_world_x);
    EXPECT_LT(thin_world_y, w.half_z_mm);
    StructureBounds const b = structureBounds(w);
    EXPECT_LT(b.max_mm.y - b.min_mm.y, b.max_mm.x - b.min_mm.x);
}

TEST(SkiSchoolMapTest, TheWallFloatsAtLeast2Point4MetresAboveTheGroundUnderIt) {
    ASSERT_EQ(skiMap().structures.size(), 1u);
    StructurePrimitive const& w = theWall();
    StructureBounds const b = structureBounds(w);
    double const bottom = w.center_z_mm - w.half_z_mm;
    int samples = 0;
    for (double x = std::ceil(b.min_mm.x / k_m); x <= b.max_mm.x / k_m; x += 2.0) {
        for (double const y : {b.min_mm.y / k_m, w.center_y_mm / k_m, b.max_mm.y / k_m}) {
            ++samples;
            EXPECT_GE(bottom - groundMm(x, y), 2.4 * k_m) << x << "," << y;
        }
    }
    EXPECT_GT(samples, 0);
}

TEST(SkiSchoolMapTest, TheWallLiesSouthOfEveryValley) {
    ASSERT_EQ(skiMap().structures.size(), 1u);
    EXPECT_LT(structureBounds(theWall()).max_mm.y, -k_outside_valleys_m * k_m);
}

// --- spawn zones ---

TEST(SkiSchoolMapTest, EachTeamHasOneSpawnZoneClearOfTheValleysAndTheWall) {
    GameMap const& map = skiMap();
    ASSERT_EQ(map.spawn_zones.size(), 2u);
    int teams = 0;
    StructureBounds const wall = structureBounds(theWall());
    for (SpawnZone const& z : map.spawn_zones) {
        ASSERT_TRUE(z.team_id == 1 || z.team_id == 2);
        teams |= 1 << z.team_id;
        ASSERT_EQ(z.footprint.shape, RegionShape::k_circle);
        double const cx = z.footprint.center_x_mm;
        double const cy = z.footprint.center_y_mm;
        double const r = z.footprint.radius_mm;
        for (double const c : k_valley_centres_m) {
            EXPECT_GE(std::abs(cy - c * k_m) - r, k_valley_half_width_m * k_m)
                << "team " << int{z.team_id} << " overlaps valley " << c;
        }
        double const dx = std::max({wall.min_mm.x - cx, 0.0, cx - wall.max_mm.x});
        double const dy = std::max({wall.min_mm.y - cy, 0.0, cy - wall.max_mm.y});
        EXPECT_GT(std::hypot(dx, dy), r) << "team " << int{z.team_id} << " overlaps the wall";
    }
    EXPECT_EQ(teams, 0b110);
}

// --- catalogue ---

TEST(SkiSchoolMapTest, TheCatalogueHasTheMapAsInternalNotListed) {
    MapCatalog const c = discoverMapCatalog("maps");
    std::string const stem = "ubdev_ski_school";
    EXPECT_NE(std::ranges::find(c.all, stem), c.all.end());
    EXPECT_EQ(std::ranges::find(c.listed, stem), c.listed.end());
}

}  // namespace
}  // namespace unbound
