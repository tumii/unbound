/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubd_cave.map.ubd, checked against the Contract section of its generator
// (maps/ubd_cave_source/gen_cave.py) as relations: the shape, the mirror symmetry, the plaza, the
// trough, the outer floor, the bowl, the middle hole and holes open to the sky, the hole wedges,
// the hole colours, the clearance, the crater top, the spawn zones and the sun. Terrain column
// checks keep at least 10 degrees off both axes, where the walls stand, and off the origin's orb;
// the middle-hole checks sample r 23 and 25 m. The structures (the four axis walls, their two
// tunnels each and the highway pipe) are checked on structure columns: the heights, every 10 mm
// from 0 to 50 m, some structure contains. The orb is checked on the origin's structure column: one
// floating run whose top is the team-0 flag stand. The minimap levels (overview_level.hpp) are the
// floor and the top: on the floor without a held level, on the top, a held climb through the middle
// hole and the mirror-symmetric boundary.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/overview_surface.hpp"
#include "src/unbound/world/paint_outline.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/terrain_paint.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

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

// The shipped cave map, loaded once with its region index built.
GameMap const& caveMap() {
    static GameMap const k_map = [] {
        GameMap m = loadMap("maps/ubd_cave.map.ubd");
        buildRegionIndex(&m);
        return m;
    }();
    return k_map;
}

// Degrees to radians.
double rad(double deg) { return deg * k_pi / 180.0; }

// The height of `layer`'s surface at a point, all in mm.
double layerAt(std::size_t layer, double x_mm, double y_mm) {
    return layerSurfaceAt(caveMap(), layer, x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
}

// The solid intervals of the map's column at a point given in mm.
std::vector<SolidInterval> column(double x_mm, double y_mm) {
    return solidIntervals(caveMap(), x_mm * mm, y_mm * mm);
}

// The top and the bottom of a bounded solid interval, in mm.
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

// Expects the highest top under the ceiling within 1 mm of `want` along each sample bearing
// from radius r0 to r1 (mm).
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
    EXPECT_EQ(m.overview_layer, std::optional<std::uint32_t>{2});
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
    // The Contract keeps the floor flat out to spawn_r_out_m + wedge_spawn_margin_m (120 + 2 m).
    expectFloorBand(k_outer_lip + 50.0, 122.0 * k_m, k_outer);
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

// --- crater, holes, wedges ---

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

constexpr double k_spawn_r_out = 120000.0;
// The wedge's run from its foot up to the line, `Layout.wedge_run_m`.
constexpr double k_wedge_run = 8000.0;
constexpr double k_authored_cell = 2000.0;

// Layer `layer`'s height `r_mm` out on the radial at `deg`.
double layerOnRadial(std::size_t layer, double deg, double r_mm) {
    return layerAt(layer, r_mm * std::cos(rad(deg)), r_mm * std::sin(rad(deg)));
}

TEST(UbdCaveMap, BehindEachHoleTheFloorRisesAsAWedgeIntoTheCeiling) {
    double const hole_out = k_hole_d + k_hole_r;
    // Steepest rise per 0.5 m step: 80 degrees, short of vertical.
    double const max_step = 500.0 * std::tan(rad(80.0));
    for (double const psi : k_hole_deg) {
        // Flat up to one authored 2 m cell short of the foot on the bisector: refinement
        // interpolates across the authored cell the foot lies in.
        double const flat_end = hole_out - k_wedge_run;
        for (double r = k_spawn_r_out; r <= flat_end - k_authored_cell; r += 500.0) {
            EXPECT_NEAR(layerOnRadial(k_floor, psi, r), k_outer, 1.0) << psi << " deg r " << r;
        }
        std::optional<double> met;
        std::optional<double> foot;
        double prev = layerOnRadial(k_floor, psi, flat_end);
        for (double r = flat_end + 500.0; r <= hole_out + 20000.0; r += 500.0) {
            double const f = layerOnRadial(k_floor, psi, r);
            EXPECT_LE(f - prev, max_step) << psi << " deg r " << r << " too steep";
            if (!foot && f > k_outer + 50.0) foot = r;
            EXPECT_GE(f, prev) << psi << " deg r " << r << " floor falls";
            if (layerOnRadial(k_ceiling, psi, r) - f < 1.0) {
                met = r;
                break;
            }
            prev = f;
        }
        ASSERT_TRUE(met.has_value()) << psi << " deg: the floor never meets the ceiling";
        // The top meets the roof at the hole's outermost point, within one authored 2 m cell.
        EXPECT_LE(*met, hole_out + k_authored_cell) << psi << " deg";
        // No floor sample inside the hole reaches the ceiling: the meeting lies at or past its
        // edge, up to the 1 m baked cell the interpolation spans.
        EXPECT_GE(*met, hole_out - 1000.0) << psi << " deg";
        ASSERT_TRUE(foot.has_value()) << psi << " deg";
        EXPECT_LT(layerOnRadial(k_floor, psi, *foot + 1000.0) - layerOnRadial(k_floor, psi, *foot),
                  1500.0)
            << psi << " deg: no flattening foot at r " << *foot;
        for (double const r : {141000.0, 145000.0, 150000.0}) {
            double const x = r * std::cos(rad(psi));
            double const y = r * std::sin(rad(psi));
            std::vector<SolidInterval> const c = column(x, y);
            ASSERT_EQ(c.size(), 1u) << psi << " deg r " << r;
            ASSERT_TRUE(c[0].upper.has_value()) << psi << " deg r " << r;
            EXPECT_NEAR(hi(c[0]), layerAt(k_top, x, y), 1.0) << psi << " deg r " << r;
        }
    }
}

TEST(UbdCaveMap, TheWedgeFollowsEachHolesCircleOverItsOuterQuarter) {
    // Inside: 1.5 m spans the 1 m baked cell plus margin, well within the wedge's run. Outside:
    // the bake refines 2 m authored cells, and layers touch after refinement only over a whole
    // authored cell whose four corners touch (map_compile_lib.hpp, bakeMap's refine step); 3 m
    // clears the authored cell's diagonal, 2 sqrt 2 m.
    constexpr double k_in = 1500.0;
    constexpr double k_out = 3000.0;
    for (double const psi : k_hole_deg) {
        double const cx = k_hole_d * std::cos(rad(psi));
        double const cy = k_hole_d * std::sin(rad(psi));
        for (double const off : {-45.0, -30.0, -15.0, 0.0, 15.0, 30.0, 45.0}) {
            double const a = rad(psi + off);
            double const xi = cx + (k_hole_r - k_in) * std::cos(a);
            double const yi = cy + (k_hole_r - k_in) * std::sin(a);
            EXPECT_LE(layerAt(k_floor, xi, yi), layerAt(k_ceiling, xi, yi) - 1000.0)
                << psi << " deg off " << off << " inside";
            double const xo = cx + (k_hole_r + k_out) * std::cos(a);
            double const yo = cy + (k_hole_r + k_out) * std::sin(a);
            EXPECT_NEAR(layerAt(k_floor, xo, yo), layerAt(k_ceiling, xo, yo), 1.0)
                << psi << " deg off " << off << " outside";
        }
    }
}

TEST(UbdCaveMap, TheWedgeFootStaysOutsideTheSpawnZonesAtEveryBearing) {
    // The Contract keeps the floor flat out to spawn_r_out_m + wedge_spawn_margin_m (120 + 2 m).
    for (int a = 0; a < 360; ++a) {
        EXPECT_NEAR(layerOnRadial(k_floor, a, k_spawn_r_out + 2000.0), k_outer, 1.0) << a << " deg";
    }
}

TEST(UbdCaveMap, EachWedgeFadesIntoTheRimBeforeTheWalls) {
    for (double const psi : k_hole_deg) {
        for (double const off : {-40.0, -25.0, 25.0, 40.0}) {
            for (double r = 125000.0; r <= 160000.0; r += 500.0) {
                EXPECT_NEAR(layerOnRadial(k_floor, psi + off, r), k_outer, 1.0)
                    << psi + off << " deg r " << r;
            }
        }
    }
}

TEST(UbdCaveMap, TheWedgeLeavesNoSlitUnderTheRoofAtTheHolesRim) {
    double const hole_out = k_hole_d + k_hole_r;
    for (double const psi : k_hole_deg) {
        // The column under the roof is solid from the floor to the top: no open slit.
        for (double r = hole_out + 500.0; r <= hole_out + 6000.0; r += 250.0) {
            double const x = r * std::cos(rad(psi));
            double const y = r * std::sin(rad(psi));
            std::vector<SolidInterval> const c = column(x, y);
            ASSERT_EQ(c.size(), 1u) << psi << " deg r " << r;
            ASSERT_TRUE(c[0].upper.has_value()) << psi << " deg r " << r;
            EXPECT_NEAR(hi(c[0]), layerAt(k_top, x, y), 1.0) << psi << " deg r " << r;
        }
    }
}

TEST(UbdCaveMap, NoFloorSampleInsideAHoleReachesTheCeiling) {
    // One baked 1 m cell inside the rim, so no sample interpolates with one outside the circle.
    double const reach = k_hole_r - 1000.0;
    for (double const psi : k_hole_deg) {
        double const cx = k_hole_d * std::cos(rad(psi));
        double const cy = k_hole_d * std::sin(rad(psi));
        for (double dx = -reach; dx <= reach; dx += 1370.0) {
            for (double dy = -reach; dy <= reach; dy += 1370.0) {
                if (std::hypot(dx, dy) > reach) continue;
                double const x = cx + dx;
                double const y = cy + dy;
                EXPECT_LT(layerAt(k_floor, x, y), layerAt(k_ceiling, x, y) - 1.0)
                    << psi << " deg at " << dx << "," << dy;
            }
        }
        // The outward rim on the bisector, just inside the circle.
        double const r = k_hole_d + reach;
        EXPECT_LT(layerOnRadial(k_floor, psi, r), layerOnRadial(k_ceiling, psi, r) - 1.0) << psi;
    }
}

TEST(UbdCaveMap, ASolidSealFillsTheCaveJustOutsideEachHolesOuterArc) {
    for (double const psi : k_hole_deg) {
        double const cx = k_hole_d * std::cos(rad(psi));
        double const cy = k_hole_d * std::sin(rad(psi));
        // Within the seal's angular reach off the hole's outward direction, just past the edge.
        for (double const off : {-15.0, -10.0, -5.0, 0.0, 5.0, 10.0, 15.0}) {
            double const a = rad(psi + off);
            double const x = cx + (k_hole_r + 250.0) * std::cos(a);
            double const y = cy + (k_hole_r + 250.0) * std::sin(a);
            std::vector<SolidInterval> const c = column(x, y);
            ASSERT_EQ(c.size(), 1u) << psi << " deg off " << off;
            ASSERT_TRUE(c[0].upper.has_value()) << psi << " deg off " << off;
            EXPECT_NEAR(hi(c[0]), layerAt(k_top, x, y), 1.0) << psi << " deg off " << off;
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

// Degrees from `deg` to the nearest hole bisector.
double offBisectors(double deg) {
    double best = 360.0;
    for (double const psi : k_hole_deg) {
        double const d = std::abs(std::remainder(deg - psi, 360.0));
        best = std::min(best, d);
    }
    return best;
}

TEST(UbdCaveMap,
     CeilingClearsTheFloorBy20MetresAtTheHighway15At125And10At145And20DegreesOffTheBisectors) {
    struct Ring {
        double r_mm;
        double min_mm;
        double min_off_deg;
    };
    for (Ring const ring : {Ring{k_highway, 20000.0, 0.0}, Ring{125000.0, 15000.0, 0.0},
                            Ring{145000.0, 10000.0, 20.0}}) {
        for (int a = 0; a < 360; a += 5) {
            if (offBisectors(a) < ring.min_off_deg) continue;
            EXPECT_GE(layerOnRadial(k_ceiling, a, ring.r_mm) - layerOnRadial(k_floor, a, ring.r_mm),
                      ring.min_mm)
                << "r " << ring.r_mm << " at " << a;
        }
    }
    for (double const psi : k_hole_deg) {
        for (double off = -5.0; off <= 5.0; off += 1.0) {
            EXPECT_LT(layerOnRadial(k_ceiling, psi + off, 145000.0) -
                          layerOnRadial(k_floor, psi + off, 145000.0),
                      1.0)
                << "r 145000 at " << psi + off;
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

// The mean of a spawn zone's polygon vertices.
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
            EXPECT_LE(r, k_spawn_r_out + 10.0) << p.x_mm << "," << p.y_mm;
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
constexpr double k_highway_lining_clear = 20.0;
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
// structure column is open strictly inside the circle and occupied just outside the wall's circle
// of radius `r` + `clear` about the same axis.
void expectTunnel(double at, double axis_z, double r, std::initializer_list<double> ds,
                  double clear = 0.0) {
    for (double const a : k_wall_deg) {
        for (double const d : ds) {
            double const h = std::sqrt(r * r - d * d);
            double const hw = std::sqrt((r + clear) * (r + clear) - d * d);
            for (double const across : k_across) {
                Xy const p = wallPoint(a, at + d, across);
                expectSpan(p, axis_z - h + 20.0, axis_z + h - 20.0, false, "tunnel");
                EXPECT_TRUE(structureAt(p.x, p.y, axis_z - hw - 40.0))
                    << a << " deg d " << d << " across " << across << " below the tunnel";
                EXPECT_TRUE(structureAt(p.x, p.y, axis_z + hw + 40.0))
                    << a << " deg d " << d << " across " << across << " above the tunnel";
            }
        }
    }
}

TEST(UbdCaveMap, EachWallHasACircularHighwayTunnelOfThePipesRadiusAboutThePipeAxis) {
    expectTunnel(k_highway, k_highway_axis_z, k_highway_tunnel_r, {0.0, 3000.0, -3000.0, 5900.0},
                 k_highway_lining_clear);
}

// The highway is only the pipe's lower part, so over the pipe axis the wall's lining is the first
// solid: halfway between the ride radius and the lining's radius the column is still open, so the
// lining stands behind the ride surface and never on it.
TEST(UbdCaveMap, OverThePipeAxisTheHighwayTunnelsLiningStandsClearBehindTheRideRadius) {
    for (double const a : k_wall_deg) {
        for (double const d : {0.0, 1500.0, -1500.0}) {
            double const half = k_highway_tunnel_r + k_highway_lining_clear / 2.0;
            double const z = k_highway_axis_z + std::sqrt(half * half - d * d);
            for (double const across : k_across) {
                Xy const p = wallPoint(a, k_highway + d, across);
                EXPECT_FALSE(structureAt(p.x, p.y, z)) << a << " deg d " << d << " across "
                                                       << across << " lining inside the clearance";
            }
        }
    }
}

TEST(UbdCaveMap, EachWallHasACircularOuterTunnelWhoseLowestPointIsOnTheOuterFloor) {
    expectTunnel(k_outer_tunnel_at, k_outer_tunnel_axis_z, k_outer_tunnel_r,
                 {0.0, 1000.0, -1000.0, 1400.0});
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

// gen_cave.py's Contract (mm): each house's middle 124 m out along its wall, `house_length_m` by
// `house_depth_m` inside; the cellar floor, the outer floor, `storey_m`, `door_height_m`,
// `parapet_height_m`, `roof_pitch_deg`, `house_wall_m`. The upper floor (ramp platform and balcony
// deck) lies `storey_m` over the outer floor, the eaves two storeys; the gable spans
// `house_depth_m` + `house_wall_m`.
constexpr double k_house_at = 124000.0;
constexpr double k_house_length = 14000.0;
constexpr double k_house_depth_in = 10000.0;
constexpr double k_cellar_floor = 9000.0;
constexpr double k_storey = 3000.0;
constexpr double k_upper_floor = k_outer + k_storey;
constexpr double k_door_height = 2400.0;
constexpr double k_parapet = 1000.0;
constexpr double k_house_wall = 300.0;
constexpr double k_sides[] = {1.0, -1.0};

// World (x, y) of plan point (a, b) in metres of the house on side `sg` of wall `deg`:
// u = house_centre_m + house_length_m / 2 - a, v = sg (wall_half_thickness_m + b).
Xy plan(double deg, double sg, double a_m, double b_m) {
    return wallPoint(deg, k_house_at + 0.5 * k_house_length - a_m * 1000.0,
                     sg * (2000.0 + b_m * 1000.0));
}

// The top (to 0.1 mm) of the highest structure at `p` below z1; nullopt if none above z0.
std::optional<double> structureTopBelow(Xy p, double z0, double z1) {
    for (double z = z1; z >= z0; z -= k_column_step) {
        if (!structureAt(p.x, p.y, z)) continue;
        double in = z;
        double out = z + k_column_step;
        while (out - in > 0.1) {
            double const mid = 0.5 * (in + out);
            (structureAt(p.x, p.y, mid) ? in : out) = mid;
        }
        return in;
    }
    return std::nullopt;
}

// Neither a structure nor the terrain fills any 10 mm sample of [z0, z1] at `p`.
void expectOpen(Xy p, double z0, double z1, std::string const& what) {
    EXPECT_FALSE(solidBetween(p.x, p.y, z0, z1)) << what << ": terrain in " << z0 << "-" << z1;
    expectSpan(p, z0, z1, false, what.c_str());
}

std::string house(double deg, double sg) {
    return std::to_string(deg) + " deg side " + std::to_string(sg);
}

TEST(UbdCaveMap, TheTwoHousesOfEachWallAreMirrorImages) {
    constexpr double k_points[][2] = {{7.0, 10.15}, {8.0, 1.5},  {6.0, 7.0}, {6.0, 12.0},
                                      {6.0, 0.5},   {7.0, 5.15}, {2.5, 5.0}, {12.0, 3.0},
                                      {7.0, 5.0},   {8.0, 8.1}};
    for (double const a : k_wall_deg) {
        for (auto const& ab : k_points) {
            Xy const p = plan(a, 1.0, ab[0], ab[1]);
            Xy const q = plan(a, -1.0, ab[0], ab[1]);
            EXPECT_EQ(structureColumn(p.x, p.y), structureColumn(q.x, q.y))
                << a << " deg plan " << ab[0] << "," << ab[1];
            EXPECT_EQ(column(p.x, p.y).size(), column(q.x, q.y).size())
                << a << " deg plan " << ab[0] << "," << ab[1] << " terrain";
        }
    }
}

TEST(UbdCaveMap, EachHousesFrontDoorLetsAHeavyWalkInBetweenSolidJambs) {
    constexpr double k_heavy_height = 2200.0;
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            std::string const what = house(a, sg) + " front door";
            expectOpen(plan(a, sg, 7.0, 10.15), k_outer + 1.0, k_outer + k_heavy_height + 100.0,
                       what);
            for (double const jamb : {5.8, 8.2}) {
                Xy const j = plan(a, sg, jamb, 10.15);
                EXPECT_TRUE(structureAt(j.x, j.y, k_outer + 0.5 * k_door_height))
                    << what << " jamb at a " << jamb;
            }
        }
    }
}

TEST(UbdCaveMap, UnderEachDownChannelAndUnderTheWallTheCellarIsOpenFromItsFloorToTheOuterFloor) {
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            for (double const b : {0.5, -1.0}) {
                std::string const what = house(a, sg) + " cellar at b " + std::to_string(b);
                Xy const p = plan(a, sg, 6.0, b);
                std::optional<double> const top = highestTopUnderCeiling(p.x, p.y);
                ASSERT_TRUE(top.has_value()) << what;
                EXPECT_NEAR(*top, k_cellar_floor, 1.0) << what;
                expectOpen(p, k_cellar_floor + 1.0, k_outer - 1.0, what);
            }
        }
    }
}

TEST(UbdCaveMap, EachUpRampEndsAtTheUpperFloorAndEachDownRampsLandingAtTheFloor) {
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            std::optional<double> const head =
                structureTopBelow(plan(a, sg, 8.0, 1.5), k_outer, k_upper_floor + 2000.0);
            ASSERT_TRUE(head.has_value()) << house(a, sg);
            EXPECT_NEAR(*head, k_upper_floor, 1.0) << house(a, sg) << " up-ramp head";
            std::optional<double> const landing =
                structureTopBelow(plan(a, sg, 6.0, 7.0), k_cellar_floor, k_upper_floor - 1000.0);
            ASSERT_TRUE(landing.has_value()) << house(a, sg);
            EXPECT_NEAR(*landing, k_outer, 1.0) << house(a, sg) << " landing";
        }
    }
}

// Contract: the `upper_rails` walls (the stairwell's sides toward the upper corridor) stand only
// `parapet_height_m` above the upper floor; every other upper wall stands a full storey.
TEST(UbdCaveMap, EachStairwellIsRailedTowardTheCorridorAndWalledTowardTheRooms) {
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            for (auto const& [pa, pb, name] : {std::tuple{7.0, 5.0, "corridor-side rail"},
                                               std::tuple{8.0, 8.1, "front end rail"}}) {
                std::string const what = house(a, sg) + " " + name;
                Xy const p = plan(a, sg, pa, pb);
                std::optional<double> const top =
                    structureTopBelow(p, k_outer, k_upper_floor + 2500.0);
                ASSERT_TRUE(top.has_value()) << what;
                EXPECT_NEAR(*top, k_upper_floor + k_parapet, 1.0) << what;
                expectOpen(p, k_upper_floor + k_parapet + 10.0, k_upper_floor + k_storey - 10.0,
                           what);
            }
            Xy const w = plan(a, sg, 9.0, 5.0);
            for (double const z :
                 {k_upper_floor + k_parapet + 10.0, k_upper_floor + k_storey - 10.0}) {
                EXPECT_TRUE(structureAt(w.x, w.y, z)) << house(a, sg) << " room-side wall z " << z;
            }
        }
    }
}

TEST(UbdCaveMap, EachBalconyStandsAtTheUpperFloorWithAOneMetreParapet) {
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            std::optional<double> const deck =
                structureTopBelow(plan(a, sg, 6.0, 12.0), k_outer, k_upper_floor + 2000.0);
            ASSERT_TRUE(deck.has_value()) << house(a, sg);
            EXPECT_NEAR(*deck, k_upper_floor, 1.0) << house(a, sg) << " balcony";
            std::optional<double> const rail =
                structureTopBelow(plan(a, sg, 6.0, 13.2), k_outer, k_upper_floor + 3000.0);
            ASSERT_TRUE(rail.has_value()) << house(a, sg);
            EXPECT_NEAR(*rail, *deck + k_parapet, 1.0) << house(a, sg) << " parapet";
        }
    }
}

// `front_ground`'s first window spans a 1.5-3.5; `window_sill_m` 1 m, `window_height_m` 1.2 m.
TEST(UbdCaveMap, EachHousesFrontWindowIsOpenFromItsSillForItsHeightWithWallAboveAndBelow) {
    constexpr double k_sill = 1000.0;
    constexpr double k_window = 1200.0;
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            std::string const what = house(a, sg) + " front window";
            Xy const p = plan(a, sg, 2.5, 10.15);
            expectOpen(p, k_outer + k_sill + 10.0, k_outer + k_sill + k_window - 10.0, what);
            expectSpan(p, k_outer + 10.0, k_outer + k_sill - 10.0, true, what.c_str());
            expectSpan(p, k_outer + k_sill + k_window + 10.0, k_upper_floor - 400.0, true,
                       what.c_str());
        }
    }
}

// `pillar_a` (5, 9), halfway across the `balcony_depth_m` 3 m deck from the front's outer face.
TEST(UbdCaveMap, TwoPillarsCarryEachBalconyFromTheOuterFloorToTheDeck) {
    double const b = (k_house_depth_in + k_house_wall + 1500.0) / 1000.0;
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            for (double const pa : {5.0, 9.0}) {
                std::string const what = house(a, sg) + " pillar at a " + std::to_string(pa);
                expectSpan(plan(a, sg, pa, b), k_outer + 300.0, k_upper_floor - 400.0, true,
                           what.c_str());
            }
            expectOpen(plan(a, sg, 7.0, b), k_outer + 10.0, k_upper_floor - 400.0,
                       house(a, sg) + " between the pillars");
        }
    }
}

TEST(UbdCaveMap, EachHousesRidgeStandsAtTheFortyDegreeGablesTopWellUnderTheCeiling) {
    // The gable spans the front's outer face: half its depth times tan(roof_pitch_deg) over the
    // eaves at two storeys.
    double const front = k_house_depth_in + k_house_wall;
    double const ridge = k_outer + 2.0 * k_storey + 0.5 * front * std::tan(rad(40.0));
    for (double const a : k_wall_deg) {
        for (double const sg : k_sides) {
            Xy const p = plan(a, sg, 7.0, 0.5 * front / 1000.0);
            double const ceiling = layerAt(k_ceiling, p.x, p.y);
            std::optional<double> const top = structureTopBelow(p, k_outer, ceiling - 1.0);
            ASSERT_TRUE(top.has_value()) << house(a, sg);
            EXPECT_NEAR(*top, ridge, 10.0) << house(a, sg) << " ridge";
            EXPECT_GE(ceiling, *top + 2000.0) << house(a, sg) << " ceiling over the ridge";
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
// The flag stand's height in mm; nullopt when the map has none.
std::optional<double> standZ() {
    for (MapObjective const& o : caveMap().objectives) {
        if (o.kind == ObjectiveKind::k_flag_stand) return o.z_mm;
    }
    return std::nullopt;
}

TEST(UbdCaveMap, TheOrbIsOneFloatingRunAtTheOriginWhoseTopCarriesTheStand) {
    std::optional<double> const stand_z = standZ();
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

// The structures containing a point, given in mm.
std::vector<StructurePrimitive const*> structuresContaining(double x_mm, double y_mm, double z_mm) {
    std::vector<StructurePrimitive const*> out;
    for (StructurePrimitive const& s : caveMap().structures) {
        if (structureContainsPoint(s, Vec3<double>{x_mm, y_mm, z_mm})) out.push_back(&s);
    }
    return out;
}

void expectRgba(LayerRgba const& c, double r, double g, double b, double a) {
    EXPECT_NEAR(c.r, r, 1e-6);
    EXPECT_NEAR(c.g, g, 1e-6);
    EXPECT_NEAR(c.b, b, 1e-6);
    EXPECT_NEAR(c.a, a, 1e-6);
}

// The one structure just under the stand is white, outlined black, with a light grid that shows.
TEST(UbdCaveMap, TheOrbIsWhiteWithABlackOutline) {
    std::optional<double> const stand_z = standZ();
    ASSERT_TRUE(stand_z.has_value());
    std::vector<StructurePrimitive const*> const hits =
        structuresContaining(0.0, 0.0, *stand_z - 1000.0);
    ASSERT_EQ(hits.size(), 1u);
    StructureStyle const& st = hits[0]->style;
    expectRgba(st.fill_color, 1.0, 1.0, 1.0, 1.0);
    expectRgba(st.outline_color, 0.0, 0.0, 0.0, 1.0);
    for (double const c : {st.grid_color.r, st.grid_color.g, st.grid_color.b}) {
        EXPECT_GE(c, 0.85);
        EXPECT_LT(c, 1.0);
    }
}

// A heavy standing on the apex is covered: the orb reaches at least 4 m out at its centre height.
TEST(UbdCaveMap, TheOrbIsWiderThanAHeavyStandingOnItsApex) {
    std::optional<double> const stand_z = standZ();
    ASSERT_TRUE(stand_z.has_value());
    EXPECT_NEAR(*stand_z, 29000.0, 1.0);  // the apex stays at 29 m
    std::vector<StructurePrimitive const*> const hits =
        structuresContaining(0.0, 0.0, *stand_z - 1000.0);
    ASSERT_EQ(hits.size(), 1u);
    double const z = *stand_z - 5000.0;
    // Every 5 degrees round the vertical axis, 4 m out.
    for (int deg = 0; deg < 360; deg += 5) {
        double const x = 4000.0 * std::cos(rad(deg));
        double const y = 4000.0 * std::sin(rad(deg));
        EXPECT_TRUE(structureContainsPoint(*hits[0], Vec3<double>{x, y, z})) << deg << " deg";
    }
}

// --- dressing ---

// gen_cave.py's Contract (mm): the crater radius, the wall's half thickness, a house's half length
// and depth.
constexpr double k_crater = 48000.0;
constexpr double k_wall_half = 2000.0;
// A house's reach from its middle along the wall (half its length plus the end walls) and out from
// the wall's face (its depth, the front wall and the balcony).
constexpr double k_house_half_length = 7300.0;
constexpr double k_house_depth = 13300.0;

// Quadrant index of (x, y): 0 NE, 1 NW, 2 SW, 3 SE.
int quadrant(double x, double y) { return y > 0.0 ? (x > 0.0 ? 0 : 1) : (x < 0.0 ? 2 : 3); }

// The outline colour of the hole in each quadrant, read from the baked regions.
std::vector<LayerRgba> holeOutlines() {
    std::vector<LayerRgba> out(4);
    std::vector<bool> seen(4, false);
    for (Region const& r : caveMap().regions) {
        if (r.shape != RegionShape::k_circle || r.sign != RegionSign::k_void || r.base_layer != 3 ||
            std::abs(r.radius_mm - k_hole_r) > 1.0 || !r.style) {
            continue;
        }
        int const q = quadrant(r.center_x_mm, r.center_y_mm);
        out[q] = r.style->outline_color;
        seen[q] = true;
    }
    for (int q = 0; q < 4; ++q) EXPECT_TRUE(seen[q]) << "no hole in quadrant " << q;
    return out;
}

bool sameRgb(LayerRgba const& a, LayerRgba const& b) {
    return std::abs(a.r - b.r) <= 1e-6f && std::abs(a.g - b.g) <= 1e-6f &&
           std::abs(a.b - b.b) <= 1e-6f;
}

bool isWhite(LayerRgba const& c) { return c.r == 1.0f && c.g == 1.0f && c.b == 1.0f; }

std::vector<bool> featureMembers() {
    std::vector<bool> in(caveMap().structures.size(), false);
    for (MapFeature const& f : caveMap().features) {
        for (std::uint32_t i = 0; i < f.structure_count; ++i) in[f.first_structure + i] = true;
    }
    return in;
}

// Whether the structure's centre lies in one of the house boxes along wall `deg`.
bool inHouseBox(StructurePrimitive const& s, double deg) {
    double const c = std::cos(rad(deg));
    double const sn = std::sin(rad(deg));
    double const u = s.center_x_mm * c + s.center_y_mm * sn;
    double const v = -s.center_x_mm * sn + s.center_y_mm * c;
    return std::abs(u - k_house_at) <= k_house_half_length + 500.0 && std::abs(v) >= k_wall_half &&
           std::abs(v) <= k_wall_half + k_house_depth + 500.0 && s.center_z_mm >= k_cellar_floor;
}

TEST(UbdCaveMap, EachHouseIsOutlinedInItsQuadrantsColour) {
    std::vector<LayerRgba> const hole = holeOutlines();
    std::vector<bool> const member = featureMembers();
    GameMap const& m = caveMap();
    int per_quadrant[4] = {0, 0, 0, 0};
    int house_records = 0;
    for (std::size_t i = 0; i < m.structures.size(); ++i) {
        StructurePrimitive const& s = m.structures[i];
        bool const orb =
            s.kind == StructureKind::k_sphere && s.center_x_mm == 0.0 && s.center_y_mm == 0.0;
        if (member[i] || orb) continue;
        int const q = quadrant(s.center_x_mm, s.center_y_mm);
        LayerRgba const& o = s.style.outline_color;
        if (o.a > 0.5f && !isWhite(o)) {
            EXPECT_TRUE(sameRgb(o, hole[q])) << "structure " << i << " at " << s.center_x_mm << ","
                                             << s.center_y_mm << " quadrant " << q;
            ++per_quadrant[q];
        }
        if (std::ranges::any_of(k_wall_deg, [&](double a) { return inHouseBox(s, a); })) {
            ++house_records;
            EXPECT_GT(o.a, 0.5f) << "house record " << i << " has no outline";
            EXPECT_TRUE(sameRgb(o, hole[q]))
                << "house record " << i << " at " << s.center_x_mm << "," << s.center_y_mm;
        }
    }
    for (int q = 0; q < 4; ++q) EXPECT_GE(per_quadrant[q], 14) << "quadrant " << q;
    EXPECT_GE(house_records, 8 * 7);
}

std::optional<StructurePrimitive> theBend() {
    std::optional<StructurePrimitive> bend;
    int n = 0;
    for (StructurePrimitive const& s : caveMap().structures) {
        if (s.kind != StructureKind::k_bend) continue;
        ++n;
        bend = s;
    }
    EXPECT_EQ(n, 1);
    return bend;
}

TEST(UbdCaveMap, TheHighwayIsObsidianWithAWhiteOutline) {
    std::optional<StructurePrimitive> const bend = theBend();
    ASSERT_TRUE(bend.has_value());
    LayerRgba const& f = bend->style.fill_color;
    EXPECT_LE(f.r, 0.05f);
    EXPECT_LE(f.g, 0.05f);
    EXPECT_LE(f.b, 0.05f);
    EXPECT_EQ(f.a, 1.0f);
    LayerRgba const& o = bend->style.outline_color;
    EXPECT_EQ(o.r, 1.0f);
    EXPECT_EQ(o.g, 1.0f);
    EXPECT_EQ(o.b, 1.0f);
    EXPECT_EQ(o.a, 1.0f);
}

TEST(UbdCaveMap, TheBowlIsPaintedLikeTheHighway) {
    GameMap const& m = caveMap();
    ASSERT_EQ(m.terrain_paints.size(), 1u);
    TerrainPaint const& p = m.terrain_paints[0];
    EXPECT_EQ(p.layer_mask, 1u << k_floor);
    std::optional<StructurePrimitive> const bend = theBend();
    ASSERT_TRUE(bend.has_value());
    EXPECT_EQ(p.fill_color, bend->style.fill_color);
    EXPECT_TRUE(pointInPaintOutline(p.outline, 0.0, 0.0));
    for (int a = 0; a < 360; a += 45) {
        double const c = std::cos(rad(a));
        double const sn = std::sin(rad(a));
        EXPECT_TRUE(
            pointInPaintOutline(p.outline, (k_crater - 1000.0) * c, (k_crater - 1000.0) * sn))
            << a << " deg inside";
        EXPECT_FALSE(
            pointInPaintOutline(p.outline, (k_crater + 1000.0) * c, (k_crater + 1000.0) * sn))
            << a << " deg outside";
    }
}

struct Ends {
    Vec3<double> upper, lower;
};

Ends capsuleEnds(StructurePrimitive const& s) {
    Vec3<double> const axis{std::sin(s.pitch_rad) * std::cos(s.yaw_rad),
                            std::sin(s.pitch_rad) * std::sin(s.yaw_rad), std::cos(s.pitch_rad)};
    Vec3<double> const c{s.center_x_mm, s.center_y_mm, s.center_z_mm};
    return {{c.x + s.half_z_mm * axis.x, c.y + s.half_z_mm * axis.y, c.z + s.half_z_mm * axis.z},
            {c.x - s.half_z_mm * axis.x, c.y - s.half_z_mm * axis.y, c.z - s.half_z_mm * axis.z}};
}

StructurePrimitive const& firstBlock(MapFeature const& f) {
    return caveMap().structures[f.first_structure];
}

TEST(UbdCaveMap, ThreeCrystalClustersPerQuadrantHangFromTheCeilingInItsColour) {
    std::vector<LayerRgba> const hole = holeOutlines();
    int per_quadrant[4] = {0, 0, 0, 0};
    int crystals = 0;
    for (MapFeature const& f : caveMap().features) {
        if (f.look != FeatureLook::k_crystal) continue;
        ++crystals;
        ASSERT_GT(f.structure_count, 0u);
        StructurePrimitive const& first = firstBlock(f);
        int const q = quadrant(first.center_x_mm, first.center_y_mm);
        ++per_quadrant[q];
        EXPECT_TRUE(sameRgb(first.style.fill_color, hole[q]))
            << "crystal at " << first.center_x_mm << "," << first.center_y_mm;
        for (std::uint32_t i = 0; i < f.structure_count; ++i) {
            StructurePrimitive const& s = caveMap().structures[f.first_structure + i];
            ASSERT_EQ(s.kind, StructureKind::k_capsule);
            Ends const e = capsuleEnds(s);
            double const top = e.upper.z + s.radius_mm;
            double const bottom = e.lower.z - s.radius_mm;
            EXPECT_GE(top, layerAt(k_ceiling, e.upper.x, e.upper.y) + 500.0)
                << s.center_x_mm << "," << s.center_y_mm << " upper end not in the rock";
            EXPECT_LE(top, layerAt(k_top, e.upper.x, e.upper.y) - 1000.0)
                << s.center_x_mm << "," << s.center_y_mm << " upper end near the top";
            EXPECT_LE(bottom, layerAt(k_ceiling, e.lower.x, e.lower.y) - 1500.0)
                << s.center_x_mm << "," << s.center_y_mm << " does not hang";
            EXPECT_GE(bottom, layerAt(k_floor, e.lower.x, e.lower.y) + 20000.0)
                << s.center_x_mm << "," << s.center_y_mm << " hangs too low";
        }
    }
    EXPECT_EQ(crystals, 12);
    for (int q = 0; q < 4; ++q) EXPECT_EQ(per_quadrant[q], 3) << "quadrant " << q;
}

TEST(UbdCaveMap, TwelveRocksPerQuadrantSitSunkOnThePlaza) {
    int per_quadrant[4] = {0, 0, 0, 0};
    int rocks = 0;
    for (MapFeature const& f : caveMap().features) {
        if (f.look != FeatureLook::k_rock) continue;
        ++rocks;
        ASSERT_GT(f.structure_count, 0u);
        StructurePrimitive const& first = firstBlock(f);
        ++per_quadrant[quadrant(first.center_x_mm, first.center_y_mm)];
        for (std::uint32_t i = 0; i < f.structure_count; ++i) {
            StructurePrimitive const& s = caveMap().structures[f.first_structure + i];
            double const x = s.center_x_mm;
            double const y = s.center_y_mm;
            double const r = std::hypot(x, y);
            double const reach = s.radius_mm + s.half_z_mm;
            double const off_axis = std::asin(std::min(std::abs(x), std::abs(y)) / r);
            EXPECT_GE(off_axis, rad(10.0) - 1e-9) << x << "," << y;
            EXPECT_GT(r - reach, k_crater) << x << "," << y;
            EXPECT_LT(r + reach, k_inner_lip) << x << "," << y;
            Ends const e = capsuleEnds(s);
            EXPECT_LT(e.lower.z - s.radius_mm, layerAt(k_floor, e.lower.x, e.lower.y))
                << x << "," << y << " not sunk";
            EXPECT_LE(e.upper.z + s.radius_mm, layerAt(k_floor, x, y) + 4000.0)
                << x << "," << y << " too tall";
        }
    }
    EXPECT_EQ(rocks, 48);
    for (int q = 0; q < 4; ++q) EXPECT_EQ(per_quadrant[q], 12) << "quadrant " << q;
}

TEST(UbdCaveMap, RocksAndCrystalsAreMirrorSymmetricAboutBothAxes) {
    auto const has = [](FeatureLook look, double x, double y, double z) {
        return std::ranges::any_of(caveMap().features, [&](MapFeature const& f) {
            StructurePrimitive const& s = firstBlock(f);
            return f.look == look && std::abs(s.center_x_mm - x) <= 1.0 &&
                   std::abs(s.center_y_mm - y) <= 1.0 && std::abs(s.center_z_mm - z) <= 1.0;
        });
    };
    for (MapFeature const& f : caveMap().features) {
        StructurePrimitive const& s = firstBlock(f);
        double const x = s.center_x_mm;
        double const y = s.center_y_mm;
        double const z = s.center_z_mm;
        EXPECT_TRUE(has(f.look, -x, y, z)) << x << "," << y << " mirrored in x";
        EXPECT_TRUE(has(f.look, x, -y, z)) << x << "," << y << " mirrored in y";
        EXPECT_TRUE(has(f.look, -x, -y, z)) << x << "," << y << " mirrored in both";
    }
}

// No feature's solid reaches the orb's column or the columns just past the highway's lips (the
// orb and lip tests above check those columns whole; this names the features as the cause).
TEST(UbdCaveMap, SmokeNoFeatureStandsAtTheOriginOrAtTheLips) {
    std::vector<bool> const member = featureMembers();
    GameMap const& m = caveMap();
    std::vector<Xy> points{{0.0, 0.0}};
    for (double const deg : k_highway_deg) {
        for (double const r : {k_inner_lip - 100.0, k_outer_lip + 100.0}) {
            points.push_back({r * std::cos(rad(deg)), r * std::sin(rad(deg))});
        }
    }
    for (std::size_t i = 0; i < m.structures.size(); ++i) {
        if (!member[i]) continue;
        for (Xy const p : points) {
            for (double z = 0.0; z <= k_column_top; z += 100.0) {
                if (structureContainsPoint(m.structures[i], Vec3<double>{p.x, p.y, z})) {
                    ADD_FAILURE() << "feature structure " << i << " at " << p.x << "," << p.y
                                  << " z " << z;
                    break;
                }
            }
        }
    }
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

// --- minimap levels ---

// Yields the grid's columns: a whole-map grid at most 4 m apart, both halves of both axes.
template <typename F>
void forEachGridColumn(F&& f) {
    for (double x = -198.0 * k_m; x <= 198.0 * k_m; x += 4.0 * k_m) {
        for (double y = -198.0 * k_m; y <= 198.0 * k_m; y += 4.0 * k_m) f(x, y);
    }
}

TEST(UbdCaveMap, HasTwoLevelsTheFloorAndTheTopAndTheMinimapStartsOnTheFloor) {
    GameMap const& m = caveMap();
    EXPECT_EQ(overviewLevelLayers(m), (std::vector<std::uint32_t>{2, 4}));
    EXPECT_TRUE(isClosedGroundLayer(m, 0));
    OverviewLevels const levels = buildOverviewLevels(m, 8, 8);
    EXPECT_EQ(levels.terrains.size(), 2u);
    EXPECT_EQ(levels.default_level, 0u);
    ASSERT_TRUE(m.spawn_layer.has_value());
    EXPECT_EQ(defaultOverviewLayer(m), *m.spawn_layer);
}

TEST(UbdCaveMap, FeetOnTheFloorWithoutAHeldLevelAreLevelZero) {
    GameMap const& m = caveMap();
    std::vector<std::uint32_t> const layers = overviewLevelLayers(m);
    int failures = 0;
    forEachGridColumn([&](double x, double y) {
        double const feet = layerAt(k_floor, x, y);
        std::uint32_t const level =
            overviewLevelAt(m, layers, x * mm, y * mm, feet * mm, std::nullopt);
        if (level != 0u && failures++ < 10) ADD_FAILURE() << x << ", " << y << " -> " << level;
    });
    EXPECT_EQ(failures, 0);
}

TEST(UbdCaveMap, FeetOnTheTopAreLevelOne) {
    GameMap const& m = caveMap();
    std::vector<std::uint32_t> const layers = overviewLevelLayers(m);
    int failures = 0;
    forEachGridColumn([&](double x, double y) {
        double const feet = layerAt(k_top, x, y);
        std::uint32_t const level =
            overviewLevelAt(m, layers, x * mm, y * mm, feet * mm, std::nullopt);
        if (level != 1u && failures++ < 10) ADD_FAILURE() << x << ", " << y << " -> " << level;
    });
    EXPECT_EQ(failures, 0);
}

// Smoke: the minimap's own entry point (overviewLevelAt with the held level, as frame_assembly
// calls it) on a climb up the middle hole.
TEST(UbdCaveMap, AHeldClimbUpTheMiddleHoleSwitchesOnceToTheTopPastTheBoundary) {
    GameMap const& m = caveMap();
    MilliMeterF64 const o = milliMetersF64(0.0);
    double const boundary = overviewLevelBoundary(m, 0, o, o).numerical_value_in(mm);
    double const floor = layerAt(k_floor, 0.0, 0.0);
    double const ceiling = layerAt(k_ceiling, 0.0, 0.0);
    double const top = layerAt(k_top, 0.0, 0.0);
    EXPECT_GT(boundary, ceiling);
    EXPECT_LT(boundary, top);

    std::optional<std::uint32_t> held;
    int switches = 0;
    std::optional<double> switch_feet;
    for (double feet = floor; feet <= top + 2.0 * k_m; feet += 1.0 * k_m) {
        std::uint32_t const level = overviewLevelAt(m, o, o, feet * mm, held);
        if (held && level != *held) {
            ++switches;
            EXPECT_EQ(*held, 0u);
            EXPECT_EQ(level, 1u);
            switch_feet = feet;
        }
        if (!held) EXPECT_EQ(level, 0u) << "the climb starts on the floor";
        held = level;
    }
    EXPECT_EQ(switches, 1);
    EXPECT_EQ(held, std::optional<std::uint32_t>{1});
    ASSERT_TRUE(switch_feet.has_value());
    double const threshold = boundary + k_overview_level_hysteresis_mm;
    EXPECT_GE(*switch_feet + k_overview_level_probe_mm, threshold);
    EXPECT_LT(*switch_feet - 1.0 * k_m + k_overview_level_probe_mm, threshold)
        << "the switch is at the first step past the threshold";
}

TEST(UbdCaveMap, TheLevelBoundaryIsMirrorSymmetricAboutBothAxes) {
    GameMap const& m = caveMap();
    MilliMeterF64 const tol = milliMetersF64(1.0);
    for (auto const [x, y] :
         {std::pair{37.3, 61.9}, std::pair{103.7, 22.1}, std::pair{150.9, 171.3}}) {
        MilliMeterF64 const px = milliMetersF64(x * k_m);
        MilliMeterF64 const py = milliMetersF64(y * k_m);
        MilliMeterF64 const b = overviewLevelBoundary(m, 0, px, py);
        EXPECT_QUANTITY_NEAR(b, overviewLevelBoundary(m, 0, -px, py), tol) << x << ", " << y;
        EXPECT_QUANTITY_NEAR(b, overviewLevelBoundary(m, 0, px, -py), tol) << x << ", " << y;
    }
}

}  // namespace
}  // namespace unbound
