/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubd_cave.map.ubd, checked against the Contract section of its generator
// (maps/ubd_cave_source/gen_cave.py) as relations: the shape, the mirror symmetry, the plaza, the
// trough, the outer floor, the bowl, the middle hole and holes open to the sky, the cliffs, the
// hole colours, the clearance, the crater top, the spawn zones and the sun. Terrain column checks
// keep at least 10 degrees off both axes, where the walls stand, and off the origin's orb; the
// middle-hole checks sample r 23 and 25 m. The
// structures (the four axis walls, their two tunnels each and the highway pipe) are checked on
// structure columns: the heights, every 10 mm from 0 to 50 m, some structure contains. The orb is
// checked on the origin's structure column: one floating run whose top is the team-0 flag stand.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// mm per m.
constexpr double k_m = 1000.0;
constexpr double k_pi = std::numbers::pi;
constexpr std::size_t k_floor = 2;
constexpr std::size_t k_ceiling = 3;
constexpr std::size_t k_top = 4;
// The documented contract values (mm).
constexpr double k_plaza = 10000.0;
constexpr double k_outer = 11500.0;
constexpr double k_highway = 101333.3;
constexpr double k_inner_lip = 98935.4;
constexpr double k_outer_lip = 105805.5;
constexpr double k_pipe_low = 9500.0;
constexpr double k_middle_hole = 24000.0;
constexpr double k_pock_keepout = 52000.0;
constexpr double k_hole_r = 28000.0;
constexpr double k_hole_d = 112000.0;
// Column sample angles, off both axes and off the grid (degrees).
constexpr double k_column_deg[] = {13.0, 33.0, 61.0, 118.0, 207.0, 299.0};
constexpr double k_hole_deg[] = {45.0, 135.0, 225.0, 315.0};

GameMap const& caveMap() {
    static GameMap const k_map = [] {
        GameMap m = loadMap("maps/ubd_cave.map.ubd");
        buildRegionIndex(&m);
        return m;
    }();
    return k_map;
}

double rad(double deg) { return deg * k_pi / 180.0; }

double layerAt(std::size_t layer, double x_mm, double y_mm) {
    return layerSurfaceAt(caveMap(), layer, x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
}

std::vector<SolidInterval> column(double x_mm, double y_mm) {
    return solidIntervals(caveMap(), x_mm * mm, y_mm * mm);
}

double hi(SolidInterval const& iv) { return iv.upper->height_mm.numerical_value_in(mm); }
double lo(SolidInterval const& iv) { return iv.lower->height_mm.numerical_value_in(mm); }

// The top of the highest solid interval ending below the ceiling there; nullopt when none.
std::optional<double> highestTopUnderCeiling(double x_mm, double y_mm) {
    double const ceil = layerAt(k_ceiling, x_mm, y_mm);
    std::optional<double> best;
    for (SolidInterval const& iv : column(x_mm, y_mm)) {
        if (!iv.upper || hi(iv) >= ceil - 1.0) continue;
        best = std::max(best.value_or(hi(iv)), hi(iv));
    }
    return best;
}

// Whether any solid lies strictly inside (z0, z1) at the column.
bool solidBetween(double x_mm, double y_mm, double z0, double z1) {
    for (SolidInterval const& iv : column(x_mm, y_mm)) {
        double const a = iv.lower ? lo(iv) : -1e18;
        double const b = iv.upper ? hi(iv) : 1e18;
        if (a < z1 && b > z0) return true;
    }
    return false;
}

void expectFloorBand(double r0, double r1, double want) {
    for (double const deg : k_column_deg) {
        for (int k = 0; k <= 20; ++k) {
            double const r = r0 + (r1 - r0) * k / 20.0;
            double const x = r * std::cos(rad(deg));
            double const y = r * std::sin(rad(deg));
            std::optional<double> const top = highestTopUnderCeiling(x, y);
            ASSERT_TRUE(top.has_value()) << deg << " deg r " << r;
            EXPECT_NEAR(*top, want, 1.0) << deg << " deg r " << r;
        }
    }
}

// --- shape ---

TEST(UbdCaveMap, HasFiveLayersOneMetreCellsA400MetreSquareAndOnlyTheOneFlagMode) {
    GameMap const& m = caveMap();
    EXPECT_EQ(m.layers.size(), 5u);
    EXPECT_NEAR(m.cell_size_m, 1.0, 1e-9);
    EXPECT_NEAR(m.width_m, 400.0, 1e-6);
    EXPECT_NEAR(m.depth_m, 400.0, 1e-6);
    EXPECT_EQ(m.spawn_layer, std::optional<std::uint32_t>{2});
    EXPECT_EQ(m.overview_layer, std::optional<std::uint32_t>{4});
    EXPECT_TRUE(m.flag_modes.one_flag);
    EXPECT_FALSE(m.flag_modes.two_flag);
}

TEST(UbdCaveMap, EveryLayerIsMirrorSymmetricAboutBothAxes) {
    int failures = 0;
    for (double x = 0.37 * k_m; x < 199.0 * k_m; x += 6.13 * k_m) {
        for (double y = 0.71 * k_m; y < 199.0 * k_m; y += 6.29 * k_m) {
            for (std::size_t l = 0; l < 5; ++l) {
                double const a = layerAt(l, x, y);
                double const bx = layerAt(l, -x, y);
                double const by = layerAt(l, x, -y);
                if ((std::abs(a - bx) > 2.0 || std::abs(a - by) > 2.0) && ++failures <= 10) {
                    ADD_FAILURE() << "layer " << l << " at " << x << "," << y << ": " << a << " "
                                  << bx << " " << by;
                }
            }
        }
    }
    EXPECT_EQ(failures, 0);
}

// --- floors ---

TEST(UbdCaveMap, PlazaFloorIsThePlazaHeightFromTheCraterEdgeToTheInnerLip) {
    expectFloorBand(52.0 * k_m, k_inner_lip - 50.0, k_plaza);
}

TEST(UbdCaveMap, OuterFloorIsOneAndAHalfMetresAboveThePlazaPastTheOuterLip) {
    expectFloorBand(k_outer_lip + 50.0, 132.0 * k_m, k_outer);
}

TEST(UbdCaveMap, TroughIsOpenFromBelowThePipesLowestPointToTheCeiling) {
    for (double const deg : k_column_deg) {
        for (int k = 0; k <= 20; ++k) {
            double const r = (k_inner_lip + 50.0) + (k_outer_lip - k_inner_lip - 100.0) * k / 20.0;
            double const x = r * std::cos(rad(deg));
            double const y = r * std::sin(rad(deg));
            double const ceil = layerAt(k_ceiling, x, y);
            EXPECT_FALSE(solidBetween(x, y, k_pipe_low, ceil - 1.0)) << deg << " deg r " << r;
            std::optional<double> const top = highestTopUnderCeiling(x, y);
            ASSERT_TRUE(top.has_value()) << deg << " deg r " << r;
            EXPECT_LE(*top, 8500.0) << deg << " deg r " << r;
        }
    }
}

TEST(UbdCaveMap, BowlFloorIsSixteenMetresUnderThePlazaAtTheOriginAndBelowItInsideTheCrater) {
    EXPECT_NEAR(layerAt(k_floor, 0.0, 0.0), k_plaza - 16000.0, 5.0);
    for (int a = 0; a < 360; a += 15) {
        EXPECT_NEAR(layerAt(k_floor, 48.5 * k_m * std::cos(rad(a)), 48.5 * k_m * std::sin(rad(a))),
                    k_plaza, 1.0)
            << a << " deg r 48.5";
        for (double r = 1.0; r <= 47.0; r += 2.0) {
            EXPECT_LT(layerAt(k_floor, r * k_m * std::cos(rad(a)), r * k_m * std::sin(rad(a))),
                      k_plaza)
                << a << " deg r " << r;
        }
    }
}

// --- crater, holes, cliffs ---

// The column's last solid interval ends at the floor: nothing above it, and it has a top.
void expectOpenToSky(double x, double y) {
    std::vector<SolidInterval> const c = column(x, y);
    ASSERT_FALSE(c.empty()) << x << "," << y;
    ASSERT_TRUE(c.back().upper.has_value()) << x << "," << y;
    EXPECT_NEAR(hi(c.back()), layerAt(k_floor, x, y), 1.0) << x << "," << y;
}

TEST(UbdCaveMap, MiddleHoleIsOpenFromTheFloorToTheSkyAndRockClosesOverTheBowlsRimOutsideIt) {
    for (double const deg : {20.0, 110.0, 200.0, 290.0}) {
        double const c = std::cos(rad(deg));
        double const s = std::sin(rad(deg));
        expectOpenToSky((k_middle_hole - 1.0 * k_m) * c, (k_middle_hole - 1.0 * k_m) * s);
        double const x = (k_middle_hole + 1.0 * k_m) * c;
        double const y = (k_middle_hole + 1.0 * k_m) * s;
        double const ceil = layerAt(k_ceiling, x, y);
        EXPECT_TRUE(std::ranges::any_of(
            column(x, y),
            [&](SolidInterval const& iv) { return iv.lower && std::abs(lo(iv) - ceil) <= 50.0; }))
            << deg << " deg";
    }
}

TEST(UbdCaveMap, EachHoleIsOpenFromTheFloorToTheSkyJustInsideItsOuterWall) {
    for (double const psi : k_hole_deg) {
        double const cx = k_hole_d * std::cos(rad(psi));
        double const cy = k_hole_d * std::sin(rad(psi));
        for (double k = -44.0; k <= 44.0; k += 11.0) {
            double const a = rad(psi + k);
            expectOpenToSky(cx + 27.9 * k_m * std::cos(a), cy + 27.9 * k_m * std::sin(a));
        }
    }
}

TEST(UbdCaveMap, OutwardOfEachHoleTheColumnIsSolidFromBelowTheFloorToTheTop) {
    for (double const psi : k_hole_deg) {
        double const cx = k_hole_d * std::cos(rad(psi));
        double const cy = k_hole_d * std::sin(rad(psi));
        for (double const d : {28.1, 40.0}) {
            for (double k = -44.0; k <= 44.0; k += 11.0) {
                double const a = rad(psi + k);
                double const x = cx + d * k_m * std::cos(a);
                double const y = cy + d * k_m * std::sin(a);
                std::vector<SolidInterval> const c = column(x, y);
                ASSERT_EQ(c.size(), 1u) << psi << " d " << d << " k " << k;
                if (c[0].lower) EXPECT_LT(lo(c[0]), layerAt(k_floor, x, y));
                ASSERT_TRUE(c[0].upper.has_value());
                EXPECT_NEAR(hi(c[0]), layerAt(k_top, x, y), 1.0) << psi << " d " << d << " k " << k;
            }
        }
    }
}

TEST(UbdCaveMap, TowardTheMapCentreEachHoleLeavesTheCaveOpen) {
    for (double const psi : k_hole_deg) {
        double const r = k_hole_d - 28.1 * k_m;
        double const x = r * std::cos(rad(psi));
        double const y = r * std::sin(rad(psi));
        EXPECT_FALSE(
            solidBetween(x, y, layerAt(k_floor, x, y) + 1.0, layerAt(k_ceiling, x, y) - 1.0))
            << psi;
    }
}

// The quadrant colour a hole's outline shows: 0 yellow, 1 blue, 2 green, 3 red, -1 none.
int colourClass(LayerRgba const& c) {
    if (c.r > c.b && c.g > c.b && std::abs(c.r - c.g) < 0.3f) return 0;
    if (c.b > c.r && c.b > c.g) return 1;
    if (c.g > c.r && c.g > c.b) return 2;
    if (c.r > c.g && c.r > c.b) return 3;
    return -1;
}

TEST(UbdCaveMap, FourHolesOnTheBisectorsCarryTheirQuadrantColours) {
    GameMap const& m = caveMap();
    int holes = 0;
    for (Region const& r : m.regions) {
        if (r.shape != RegionShape::k_circle || r.sign != RegionSign::k_void || r.base_layer != 3 ||
            std::abs(r.radius_mm - k_hole_r) > 1.0) {
            continue;
        }
        ++holes;
        EXPECT_NEAR(std::hypot(r.center_x_mm, r.center_y_mm), k_hole_d, 1.0);
        EXPECT_NEAR(std::abs(r.center_x_mm), std::abs(r.center_y_mm), 1.0);
        ASSERT_TRUE(r.style.has_value());
        // NE yellow, NW blue, SW green, SE red.
        int const want =
            r.center_y_mm > 0.0 ? (r.center_x_mm > 0.0 ? 0 : 1) : (r.center_x_mm < 0.0 ? 2 : 3);
        EXPECT_EQ(colourClass(r.style->outline_color), want)
            << r.center_x_mm << "," << r.center_y_mm;
    }
    EXPECT_EQ(holes, 4);
}

// --- clearance and top ---

TEST(UbdCaveMap, CeilingClearsTheFloorBy20MetresAtTheHighway15At125And10At145) {
    struct Ring {
        double r_mm;
        double min_mm;
    };
    for (Ring const ring :
         {Ring{k_highway, 20000.0}, Ring{125000.0, 15000.0}, Ring{145000.0, 10000.0}}) {
        for (int a = 0; a < 360; a += 5) {
            double const x = ring.r_mm * std::cos(rad(a));
            double const y = ring.r_mm * std::sin(rad(a));
            EXPECT_GE(layerAt(k_ceiling, x, y) - layerAt(k_floor, x, y), ring.min_mm)
                << "r " << ring.r_mm << " at " << a;
        }
    }
}

bool inPockKeepoutOrHole(double x, double y) {
    if (std::hypot(x, y) <= k_pock_keepout) return true;
    return std::ranges::any_of(k_hole_deg, [&](double psi) {
        return std::hypot(x - k_hole_d * std::cos(rad(psi)), y - k_hole_d * std::sin(rad(psi))) <=
               k_hole_r;
    });
}

TEST(UbdCaveMap, TopIsWithinFourMetresBelowAndOneAboveFiftyMetresInsideThePocks) {
    int failures = 0;
    for (double x = -158.0 * k_m; x <= 158.0 * k_m; x += 1.7 * k_m) {
        for (double y = -158.0 * k_m; y <= 158.0 * k_m; y += 1.9 * k_m) {
            if (std::hypot(x, y) > 158.0 * k_m || inPockKeepoutOrHole(x, y)) continue;
            double const z = layerAt(k_top, x, y);
            if ((z < 46000.0 || z > 51000.0) && ++failures <= 10) {
                ADD_FAILURE() << x << "," << y << ": " << z;
            }
        }
    }
    EXPECT_EQ(failures, 0);
}

TEST(UbdCaveMap, TopIsEightyMetresPastTheRimCrest) {
    for (int a = 0; a < 360; a += 5) {
        for (double const r : {193.0, 196.0, 199.5}) {
            EXPECT_NEAR(layerAt(k_top, r * k_m * std::cos(rad(a)), r * k_m * std::sin(rad(a))),
                        80000.0, 2.0)
                << a << " r " << r;
        }
    }
    EXPECT_NEAR(layerAt(k_top, 199.5 * k_m, 199.5 * k_m), 80000.0, 2.0);
}

// --- spawn zones ---

RegionPoint vertexAverage(SpawnZone const& z) {
    GameMap const& m = caveMap();
    RegionPoint avg{};
    for (std::uint32_t i = 0; i < z.footprint.point_count; ++i) {
        avg.x_mm += m.region_points[z.footprint.first_point + i].x_mm;
        avg.y_mm += m.region_points[z.footprint.first_point + i].y_mm;
    }
    avg.x_mm /= z.footprint.point_count;
    avg.y_mm /= z.footprint.point_count;
    return avg;
}

TEST(UbdCaveMap, EightSpawnZonesFourPerTeamOnTheOuterFloorInTheirOwnHalf) {
    GameMap const& m = caveMap();
    ASSERT_EQ(m.spawn_zones.size(), 8u);
    int count[3] = {0, 0, 0};
    for (SpawnZone const& z : m.spawn_zones) {
        ASSERT_TRUE(z.team_id == 1 || z.team_id == 2);
        ++count[z.team_id];
        ASSERT_EQ(z.footprint.shape, RegionShape::k_polygon);
        ASSERT_GT(z.footprint.point_count, 2u);
        for (std::uint32_t i = 0; i < z.footprint.point_count; ++i) {
            RegionPoint const p = m.region_points[z.footprint.first_point + i];
            if (z.team_id == 1) {
                EXPECT_LT(p.y_mm, 0.0);
            } else {
                EXPECT_GT(p.y_mm, 0.0);
            }
            double const r = std::hypot(p.x_mm, p.y_mm);
            EXPECT_GE(r, 108000.0 - 0.01) << p.x_mm << "," << p.y_mm;
            EXPECT_LE(r, 132010.0) << p.x_mm << "," << p.y_mm;
            double const off_x_axis = std::abs(std::asin(std::abs(p.y_mm) / r));
            EXPECT_GE(off_x_axis, rad(10.0) - 1e-6) << p.x_mm << "," << p.y_mm;
            EXPECT_LE(off_x_axis, rad(80.0) + 1e-6) << p.x_mm << "," << p.y_mm;
        }
        RegionPoint const c = vertexAverage(z);
        EXPECT_NEAR(spawnSurfaceHeight(m, c.x_mm * mm, c.y_mm * mm).numerical_value_in(mm), k_outer,
                    1.0);
    }
    EXPECT_EQ(count[1], 4);
    EXPECT_EQ(count[2], 4);
}

// --- sun ---

TEST(UbdCaveMap, HasABlueSunEightTimesTheRealSunsDiameter) {
    ASSERT_TRUE(caveMap().skybox.sun.has_value());
    SkySun const& s = *caveMap().skybox.sun;
    EXPECT_NEAR(s.diameter_rad, rad(8.0 * 0.53), rad(0.01));
    EXPECT_GT(s.color[2], s.color[0]);
    EXPECT_GT(s.color[2], s.color[1]);
}

// --- sky and play bounds ---

TEST(UbdCaveMap, HasASkyImageWithASun) {
    EXPECT_GT(caveMap().skybox.face_size, 0u);
    EXPECT_TRUE(caveMap().skybox.sun.has_value());
}

TEST(UbdCaveMap, PlayBoundsAreACircleOfTwoHundredMetresAboutTheOrigin) {
    ASSERT_TRUE(caveMap().play_bounds.has_value());
    PlayBoundsMm const& b = *caveMap().play_bounds;
    EXPECT_EQ(b.shape, PlayBoundsShape::k_circle);
    EXPECT_NEAR(b.center_x_mm, 0.0, 1e-6);
    EXPECT_NEAR(b.center_y_mm, 0.0, 1e-6);
    EXPECT_NEAR(b.radius_mm, 200000.0, 1e-6);
}

// --- walls, tunnels, highway (structure columns) ---

constexpr double k_wall_deg[] = {0.0, 90.0, 180.0, 270.0};
constexpr double k_highway_axis_z = 15500.0;
constexpr double k_highway_tunnel_r = 6000.0;
constexpr double k_outer_tunnel_at = 145000.0;
constexpr double k_outer_tunnel_axis_z = 13000.0;
constexpr double k_outer_tunnel_r = 1500.0;
constexpr double k_column_top = 50000.0;
constexpr double k_column_step = 10.0;

bool structureAt(double x, double y, double z) {
    Vec3<double> const p{x, y, z};
    return std::ranges::any_of(caveMap().structures, [&](StructurePrimitive const& s) {
        return structureContainsPoint(s, p);
    });
}

// The structure column at (x, y): occupancy every 10 mm from 0 to 50 m.
std::vector<bool> structureColumn(double x, double y) {
    std::vector<bool> out;
    for (double z = 0.0; z <= k_column_top + 0.5; z += k_column_step) {
        out.push_back(structureAt(x, y, z));
    }
    return out;
}

// World (x, y) of a point `along` out on wall `deg`'s axis and `across` along its normal.
struct Xy {
    double x, y;
};
Xy wallPoint(double deg, double along, double across) {
    double const c = std::cos(rad(deg));
    double const s = std::sin(rad(deg));
    return {along * c - across * s, along * s + across * c};
}

// Every sample of [z0, z1] (10 mm apart, both ends included) is occupied, or none is.
void expectSpan(Xy p, double z0, double z1, bool occupied, char const* what) {
    int bad = 0;
    for (double z = z0;; z += k_column_step) {
        double const zz = std::min(z, z1);
        if (structureAt(p.x, p.y, zz) != occupied && ++bad <= 3) {
            ADD_FAILURE() << what << " at " << p.x << "," << p.y << " z " << zz
                          << (occupied ? " is open" : " is occupied");
        }
        if (zz >= z1) break;
    }
}

constexpr double k_body_along[] = {60000.0, 80000.0, 135000.0, 170000.0};
constexpr double k_across[] = {-1900.0, 0.0, 1900.0};

TEST(UbdCaveMap, EachWallIsSolidWithoutAGapFromBelowSixToAboveFortyFiveMetresAwayFromItsTunnels) {
    for (double const a : k_wall_deg) {
        for (double const along : k_body_along) {
            for (double const across : k_across) {
                expectSpan(wallPoint(a, along, across), 6100.0, 44900.0, true, "wall body");
            }
        }
    }
}

TEST(UbdCaveMap, EachWallIsFourMetresThickNothingStandsJustBesideIt) {
    for (double const a : k_wall_deg) {
        for (double const along : {60000.0, 80000.0, 170000.0}) {
            for (double const across : {-2100.0, 2100.0}) {
                expectSpan(wallPoint(a, along, across), 12000.0, 40000.0, false, "beside wall");
            }
        }
    }
}

// A circular tunnel of radius `r` about (`at`, `axis_z`) through every wall: at along = at + d the
// structure column is open strictly inside the circle and occupied just outside it.
void expectTunnel(double at, double axis_z, double r, std::initializer_list<double> ds) {
    for (double const a : k_wall_deg) {
        for (double const d : ds) {
            double const h = std::sqrt(r * r - d * d);
            for (double const across : k_across) {
                Xy const p = wallPoint(a, at + d, across);
                expectSpan(p, axis_z - h + 20.0, axis_z + h - 20.0, false, "tunnel");
                EXPECT_TRUE(structureAt(p.x, p.y, axis_z - h - 40.0))
                    << a << " deg d " << d << " across " << across << " below the tunnel";
                EXPECT_TRUE(structureAt(p.x, p.y, axis_z + h + 40.0))
                    << a << " deg d " << d << " across " << across << " above the tunnel";
            }
        }
    }
}

TEST(UbdCaveMap, EachWallHasACircularHighwayTunnelOfThePipesRadiusAboutThePipeAxis) {
    expectTunnel(k_highway, k_highway_axis_z, k_highway_tunnel_r, {0.0, 3000.0, -3000.0, 5900.0});
}

TEST(UbdCaveMap, EachWallHasACircularOuterTunnelWhoseLowestPointIsOnTheOuterFloor) {
    expectTunnel(k_outer_tunnel_at, k_outer_tunnel_axis_z, k_outer_tunnel_r,
                 {0.0, 1000.0, -1000.0, 1400.0});
    EXPECT_NEAR(k_outer_tunnel_axis_z - k_outer_tunnel_r, k_outer, 1e-9);
}

constexpr double k_highway_deg[] = {20.0, 70.0, 160.0, 250.0, 340.0};
constexpr double k_highway_s[] = {-2200.0, -1000.0, 0.0, 2000.0, 4200.0};

TEST(UbdCaveMap, HighwayRideSurfaceIsThePipesCircleAllRoundTheRing) {
    for (double const deg : k_highway_deg) {
        for (double const s : k_highway_s) {
            double const r = k_highway + s;
            double const x = r * std::cos(rad(deg));
            double const y = r * std::sin(rad(deg));
            std::optional<double> top;
            for (double z = 15000.0; z >= 0.0; z -= k_column_step) {
                if (structureAt(x, y, z)) {
                    top = z;
                    break;
                }
            }
            ASSERT_TRUE(top.has_value()) << deg << " deg s " << s;
            EXPECT_NEAR(*top, k_highway_axis_z - std::sqrt(36.0e6 - s * s), 20.0)
                << deg << " deg s " << s;
        }
    }
}

TEST(UbdCaveMap, HighwayEndsAtItsLipsNothingStandsOverTheFloorJustOutsideThem) {
    for (double const deg : k_highway_deg) {
        for (double const r : {k_inner_lip - 100.0, k_outer_lip + 100.0}) {
            Xy const p{r * std::cos(rad(deg)), r * std::sin(rad(deg))};
            expectSpan(p, layerAt(k_floor, p.x, p.y) + k_column_step, k_column_top, false,
                       "past a lip");
        }
    }
}

TEST(UbdCaveMap, WallsTunnelsAndHighwayAreMirrorSymmetricAboutBothAxes) {
    std::vector<Xy> points;
    for (double const a : k_wall_deg) {
        for (double const along : k_body_along) {
            for (double const across : k_across) points.push_back(wallPoint(a, along, across));
        }
        for (double const d : {0.0, 3000.0, -3000.0, 5900.0}) {
            for (double const across : k_across) {
                points.push_back(wallPoint(a, k_highway + d, across));
            }
        }
        for (double const d : {0.0, 1000.0, -1000.0, 1400.0}) {
            for (double const across : k_across) {
                points.push_back(wallPoint(a, k_outer_tunnel_at + d, across));
            }
        }
    }
    for (double const deg : k_highway_deg) {
        for (double const s : k_highway_s) {
            points.push_back(
                {(k_highway + s) * std::cos(rad(deg)), (k_highway + s) * std::sin(rad(deg))});
        }
    }
    for (Xy const p : points) {
        std::vector<bool> const here = structureColumn(p.x, p.y);
        EXPECT_EQ(here, structureColumn(-p.x, p.y)) << p.x << "," << p.y << " mirrored in x";
        EXPECT_EQ(here, structureColumn(p.x, -p.y)) << p.x << "," << p.y << " mirrored in y";
    }
}

// --- arch ---

// u_end = middle_hole_radius_m + hidden_overlap_m; rho = wall_inner_m - u_end (mm).
constexpr double k_arch_u_end = 24100.0;
constexpr double k_arch_rho = 23900.0;
constexpr double k_wall_top = 45000.0;

TEST(UbdCaveMap, InsideTheWallsInnerEndTheArchIsOpenUnderItsCircleAndSolidAboveIt) {
    for (double const a : k_wall_deg) {
        Xy const end = wallPoint(a, k_arch_u_end, 0.0);
        double const z_s = layerAt(k_ceiling, end.x, end.y) - k_arch_rho;
        for (double const u : {24500.0, 30000.0, 36000.0, 42000.0, 47500.0}) {
            double const du = u - k_arch_u_end;
            double const arc = z_s + std::sqrt(k_arch_rho * k_arch_rho - du * du);
            for (double const v : k_across) {
                Xy const p = wallPoint(a, u, v);
                double const floor = layerAt(k_floor, p.x, p.y);
                if (arc - 50.0 > floor) expectSpan(p, floor, arc - 50.0, false, "under the arch");
                if (arc + 50.0 < k_wall_top - 50.0) {
                    expectSpan(p, arc + 50.0, k_wall_top - 50.0, true, "over the arch");
                }
            }
        }
    }
}

TEST(UbdCaveMap, NoStructureStandsInsideTheMiddleHoleOnAWallsAxis) {
    for (double const a : k_wall_deg) {
        for (double const v : k_across) {
            expectSpan(wallPoint(a, 23900.0, v), 0.0, k_column_top, false,
                       "inside the middle hole");
        }
    }
}

TEST(UbdCaveMap, PastTheArchsFootTheWallIsSolidFromSixToFortyFiveMetres) {
    for (double const a : k_wall_deg) {
        for (double const u : {48500.0, 60000.0}) {
            for (double const v : k_across) {
                expectSpan(wallPoint(a, u, v), 6050.0, 44950.0, true, "wall past the arch foot");
            }
        }
    }
}

TEST(UbdCaveMap, NoWallStructurePokesThroughTheTop) {
    int failures = 0;
    for (double const a : k_wall_deg) {
        for (double u = 24500.0; u <= 60000.0; u += 500.0) {
            for (double const v : {-2100.0, 0.0, 2100.0}) {
                Xy const p = wallPoint(a, u, v);
                double const top = layerAt(k_top, p.x, p.y);
                for (double z = top; z <= top + 40000.0; z += 50.0) {
                    if (structureAt(p.x, p.y, z)) {
                        if (++failures <= 10) {
                            ADD_FAILURE() << a << " deg u " << u << " v " << v << ": structure at "
                                          << z << " over the top at " << top;
                        }
                        break;
                    }
                }
            }
        }
    }
}

// --- houses and cellars ---

// gen_cave.py's Contract (mm): each house centred 124 m out along its wall, its front 10 m from the
// axis; the cellar floor; the ground slab's and the upper slab's tops; the shell top.
constexpr double k_house_at = 124000.0;
constexpr double k_cellar_floor = 9000.0;
constexpr double k_upper_floor = 14500.0;
constexpr double k_shell_top = 17500.0;
constexpr double k_sides[] = {1.0, -1.0};

// The highest occupied sample of the structure column at `p` between z0 and z1; nullopt if none.
std::optional<double> highestStructure(Xy p, double z0, double z1) {
    for (double z = z1; z >= z0; z -= k_column_step) {
        if (structureAt(p.x, p.y, z)) return z;
    }
    return std::nullopt;
}

TEST(UbdCaveMap, UnderEachHouseTheCellarIsOpenFromItsFloorUpToTheGroundSlab) {
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            Xy const p = wallPoint(a, k_house_at, sg * 6000.0);
            bool floor_at_cellar = false;
            for (SolidInterval const& iv : column(p.x, p.y)) {
                if (iv.upper && std::abs(hi(iv) - k_cellar_floor) <= 1.0) floor_at_cellar = true;
            }
            EXPECT_TRUE(floor_at_cellar) << a << " deg side " << sg;
            EXPECT_FALSE(
                solidBetween(p.x, p.y, k_cellar_floor + 1.0, layerAt(k_ceiling, p.x, p.y) - 1.0))
                << a << " deg side " << sg;
            expectSpan(p, 9020.0, 11180.0, false, "cellar");
            expectSpan(p, 11220.0, 11480.0, true, "ground slab");
        }
    }
}

TEST(UbdCaveMap, APassageUnderEachWallJoinsItsTwoCellars) {
    for (double const a : k_wall_deg) {
        Xy const p = wallPoint(a, k_house_at, 0.0);
        std::optional<double> const top = highestTopUnderCeiling(p.x, p.y);
        ASSERT_TRUE(top.has_value()) << a << " deg";
        EXPECT_NEAR(*top, k_cellar_floor, 1.0) << a << " deg";
        expectSpan(p, 9020.0, 11480.0, false, "passage");
        expectSpan(p, 11520.0, 44900.0, true, "wall over the passage");
    }
}

TEST(UbdCaveMap, EachHouseHasADoorInItsFrontAWalkerFitsThrough) {
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            Xy const p = wallPoint(a, k_house_at, sg * 9850.0);
            expectSpan(p, 11520.0, 13880.0, false, "door");
            EXPECT_TRUE(structureAt(p.x, p.y, 14000.0)) << a << " deg side " << sg << " lintel";
        }
    }
}

TEST(UbdCaveMap, EachSlabHasAHatchTheGroundOnesOverTheCellar) {
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            Xy const ground = wallPoint(a, k_house_at + 3000.0, sg * 3500.0);
            expectSpan(ground, 11000.0, 14000.0, false, "ground hatch");
            Xy const upper = wallPoint(a, k_house_at - 3000.0, sg * 3500.0);
            EXPECT_TRUE(structureAt(upper.x, upper.y, 11350.0))
                << a << " deg side " << sg << " ground slab under the upper hatch";
            expectSpan(upper, k_upper_floor - 500.0, k_shell_top - 100.0, false, "upper hatch");
        }
    }
}

TEST(UbdCaveMap, EachHouseHasAGableRoofOfFortyDegreesWithTheCaveWellClearOfTheRidge) {
    double const ridge = k_shell_top + 4000.0 * std::tan(rad(40.0));
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            Xy const mid = wallPoint(a, k_house_at, sg * 6000.0);
            std::optional<double> const top = highestStructure(mid, 12000.0, 30000.0);
            ASSERT_TRUE(top.has_value()) << a << " deg side " << sg;
            EXPECT_NEAR(*top, ridge, 60.0) << a << " deg side " << sg;
            EXPECT_GE(layerAt(k_ceiling, mid.x, mid.y), ridge + 5000.0) << a << " deg side " << sg;
            for (double const v : {2200.0, 9800.0}) {
                Xy const eave = wallPoint(a, k_house_at, sg * v);
                std::optional<double> const t = highestStructure(eave, 12000.0, 30000.0);
                ASSERT_TRUE(t.has_value()) << a << " deg side " << sg << " v " << v;
                EXPECT_LT(*t, 18000.0) << a << " deg side " << sg << " v " << v;
            }
        }
    }
}

TEST(UbdCaveMap, NothingStandsOverTheOuterFloorAlongsideTheWallAwayFromTheHouses) {
    for (double const a : k_wall_deg) {
        for (double const along : {135000.0, 110000.0}) {
            for (double const sg : k_sides) {
                expectSpan(wallPoint(a, along, sg * 6000.0), 12000.0, 25000.0, false,
                           "away from the houses");
            }
        }
    }
}

// --- orb and flag stand ---

TEST(UbdCaveMap, HasExactlyOneFlagStandForTeamZeroOnBothMirrorAxes) {
    int stands = 0;
    for (MapObjective const& o : caveMap().objectives) {
        if (o.kind != ObjectiveKind::k_flag_stand) continue;
        ++stands;
        EXPECT_EQ(o.team_id, 0);
        EXPECT_NEAR(o.x_mm, 0.0, 1.0);
        EXPECT_NEAR(o.y_mm, 0.0, 1.0);
    }
    EXPECT_EQ(stands, 1);
}

// The origin's structure column, sampled every 10 mm from the floor to 20 m past the top, is one
// occupied run (the orb) whose top is the stand and whose bottom floats well clear of the floor.
TEST(UbdCaveMap, TheOrbIsOneFloatingRunAtTheOriginWhoseTopCarriesTheStand) {
    std::optional<double> stand_z;
    for (MapObjective const& o : caveMap().objectives) {
        if (o.kind == ObjectiveKind::k_flag_stand) stand_z = o.z_mm;
    }
    ASSERT_TRUE(stand_z.has_value());
    double const floor = layerAt(k_floor, 0.0, 0.0);
    double const above = layerAt(k_top, 0.0, 0.0) + 20000.0;
    int runs = 0;
    bool prev = false;
    std::optional<double> bottom;
    std::optional<double> top;
    for (double z = floor; z <= above; z += k_column_step) {
        bool const here = structureAt(0.0, 0.0, z);
        if (here && !prev) {
            ++runs;
            if (!bottom) bottom = z;
        }
        if (here) top = z;
        prev = here;
    }
    ASSERT_EQ(runs, 1);
    EXPECT_NEAR(*top, *stand_z, k_column_step);
    EXPECT_GT(*bottom, floor + 15000.0);
}

// --- smoke ---

TEST(UbdCaveMap, SmokeEachTeamsFirstZoneSpawnsOnTheOuterFloorUnderOpenCave) {
    GameMap map = loadMap("maps/ubd_cave.map.ubd");
    buildRegionIndex(&map);
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        auto const it = std::ranges::find_if(map.spawn_zones,
                                             [&](SpawnZone const& z) { return z.team_id == team; });
        ASSERT_NE(it, map.spawn_zones.end()) << int{team};
        RegionPoint const c = vertexAverage(*it);
        double const surface =
            spawnSurfaceHeight(map, c.x_mm * mm, c.y_mm * mm).numerical_value_in(mm);
        EXPECT_NEAR(surface, k_outer, 1.0) << int{team};
        double const ceil = layerSurfaceAt(map, k_ceiling, c.x_mm * mm, c.y_mm * mm)
                                .height_mm.numerical_value_in(mm);
        ASSERT_GT(ceil, surface) << int{team};
        for (SolidInterval const& iv : solidIntervals(map, c.x_mm * mm, c.y_mm * mm)) {
            double const a = iv.lower ? lo(iv) : -1e18;
            double const b = iv.upper ? hi(iv) : 1e18;
            EXPECT_FALSE(a < ceil - 1.0 && b > surface + 1.0)
                << "team " << int{team} << " solid " << a << ".." << b;
        }
    }
}

}  // namespace
}  // namespace unbound
