/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubd_tutorial.map.ubd against the layout's relations: the extruded 2D strip and
// its profile bands, the valley under the 2D gap that is the bowl between B and C, the volcano's
// one mountain with a round crater pit and no groove at the valley, the C-D band,
// the building sites, the East building's rooms and doorways, pillars A-D with their stoppers,
// B's knoll, the leg B gap, the course and spawn zones, leg A's walls, leg E's orbs and the bowl
// zone; then the per-suit physics: no suit jets out of the valley, a light suit skis from the
// valley's north slope to C, a light and a medium disc jump reach B, every leg A wall locks a
// rider, and the grapple from D hooks the first orb.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

constexpr double k_crater_x = -254.0;
constexpr double k_crater_y = 224.0;
constexpr double k_rim_z = 130.0;
constexpr double k_crater_r = 15.0;
constexpr double k_rim_w = 6.0;
constexpr double k_crater_floor_z = 1.0;
constexpr double k_map_half_x = 270.0;
constexpr double k_map_half_y = 240.0;
constexpr double k_lowland_z = 1.0;
constexpr double k_x_b = 40.0;
constexpr double k_leg_b_gap = 103.0;
constexpr double k_r_a = 5.0;
constexpr double k_r_cap = 10.0;
constexpr double k_x_a = k_x_b + k_r_cap + k_leg_b_gap + k_r_a;
constexpr double k_y_n = 70.0;
constexpr double k_top_z = 36.0;
constexpr double k_hill_z = 26.0;
constexpr double k_floor_z = 7.0;
constexpr double k_valley_x0 = 18.0;
constexpr double k_valley_x1 = 56.0;
constexpr double k_valley_flat_y = 3.0;
constexpr double k_valley_floor_z = -49.0;
constexpr double k_kicker_x = 16.0;
constexpr double k_kicker_z = 2.566;
constexpr double k_hill_y = 60.0;
constexpr double k_quantum = 0.003;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

/// \brief The baked generated tutorial map, loaded once.
GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/ubd_tutorial.map.ubd");
    return k_map;
}

/// \brief Whether (x, y, z) in metres is inside the column's solid intervals or any
///   structure of `map`.
bool solidAt(GameMap const& map, double x_m, double y_m, double z_m) {
    if (pointInSolidColumn(map, x_m * 1000.0 * mm, y_m * 1000.0 * mm, z_m * 1000.0 * mm)) {
        return true;
    }
    Vec3<double> const p{x_m * 1000.0, y_m * 1000.0, z_m * 1000.0};
    return std::any_of(map.structures.begin(), map.structures.end(),
                       [&](StructurePrimitive const& s) { return structureContainsPoint(s, p); });
}

/// \brief solidAt on the generated map.
bool solidAt(double x_m, double y_m, double z_m) { return solidAt(tutorialMap(), x_m, y_m, z_m); }

/// \brief The highest solid surface at (x, y) at or below `from_z_m`, metres, to 1 mm.
/// \pre Some z at or below `from_z_m` is solid.
double surfaceBelow(GameMap const& map, double x_m, double y_m, double from_z_m) {
    double z = from_z_m;
    while (!solidAt(map, x_m, y_m, z)) z -= 0.25;
    double lo = z;
    double hi = z + 0.25;
    while (hi - lo > 0.001) {
        double const mid = (lo + hi) / 2.0;
        (solidAt(map, x_m, y_m, mid) ? lo : hi) = mid;
    }
    return lo;
}

/// \brief surfaceBelow on the generated map.
double surface(double x_m, double y_m, double from_z_m = 200.0) {
    return surfaceBelow(tutorialMap(), x_m, y_m, from_z_m);
}

/// \brief The top layer's terrain height at (x, y) of `map`, metres (regions and structures
///   ignored): the outdoor surface, above any cavity the lower layers bound.
double topLayer(GameMap const& map, double x_m, double y_m) {
    return layerSurfaceAt(map, static_cast<std::uint32_t>(map.layers.size() - 1), x_m * 1000.0 * mm,
                          y_m * 1000.0 * mm)
               .height_mm.numerical_value_in(mm) /
           1000.0;
}

// -- Strip -----------------------------------------------------------------------------------

TEST(TutorialMapTest, StripIsExtrudedAcrossItsCore) {
    for (double x = -260.0; x <= 16.0; x += 2.0) {
        double const mid = surface(x, 0.0);
        EXPECT_NEAR(surface(x, 6.0), mid, 0.001) << "x=" << x;
        EXPECT_NEAR(surface(x, -6.0), mid, 0.001) << "x=" << x;
    }
}

TEST(TutorialMapTest, ProfileKnotsSampleWithinTheirBands) {
    struct Knot {
        double x;
        double z;
        double tol;
    };
    std::vector<Knot> const knots = {
        {-164.0, 20.0, 3.1}, {-150.0, 20.0, 3.1}, {-120.0, 12.0, 3.1}, {-90.0, 12.0, 3.1},
        {-70.0, 18.0, 3.1},  {-26.0, 18.0, 0.6},  {6.0, -2.0, 0.6},    {16.0, 3.0, 0.6},
    };
    for (Knot const& k : knots) {
        EXPECT_NEAR(topLayer(tutorialMap(), k.x, 0.0), k.z, k.tol) << "x=" << k.x;
    }
    EXPECT_NEAR(topLayer(tutorialMap(), k_kicker_x, 0.0), k_kicker_z, k_quantum);
}

// -- Valley ----------------------------------------------------------------------------------

TEST(TutorialMapTest, TheValleyFloorLiesBetweenWallsOverFiftyMetresHigh) {
    for (double x = k_valley_x0; x <= k_valley_x1; x += 2.0) {
        EXPECT_NEAR(surface(x, 0.0), k_valley_floor_z, k_quantum) << "x=" << x;
    }
    EXPECT_GT(surface(k_kicker_x, 0.0) - k_valley_floor_z, 50.0);
    EXPECT_GT(surface(k_valley_x1 + 2.0, 0.0) - k_valley_floor_z, 50.0);
}

TEST(TutorialMapTest, TheValleyRisesFromItsFloorToTheHills) {
    for (double x : {30.0, 40.0, 50.0}) {
        for (double sign : {1.0, -1.0}) {
            double highest = topLayer(tutorialMap(), x, sign * k_valley_flat_y);
            for (double ay = k_valley_flat_y + 1.0; ay <= k_hill_y; ay += 1.0) {
                double const z = topLayer(tutorialMap(), x, sign * ay);
                EXPECT_GE(z, highest - 1.0) << x << "," << sign * ay;
                highest = std::max(highest, z);
            }
            EXPECT_NEAR(topLayer(tutorialMap(), x, sign * k_hill_y), k_hill_z, 1.0) << x;
        }
    }
}

// -- Volcano ---------------------------------------------------------------------------------

/// \brief Whether (x, y) lies inside the map's sample rectangle.
bool insideMap(double x_m, double y_m) {
    return std::abs(x_m) <= k_map_half_x && std::abs(y_m) <= k_map_half_y;
}

TEST(TutorialMapTest, TheCraterIsARoundPitInsideAFlatRim) {
    for (double deg = 0.0; deg < 360.0; deg += 10.0) {
        double const a = deg * std::numbers::pi / 180.0;
        auto const at = [&](double d) {
            return std::pair{k_crater_x + d * std::cos(a), k_crater_y + d * std::sin(a)};
        };
        auto const [rx, ry] = at(k_crater_r + k_rim_w / 2.0);
        if (insideMap(rx, ry)) EXPECT_GE(surface(rx, ry), k_rim_z - 1.0) << deg;
        auto const [ox, oy] = at(k_crater_r + 0.2);
        if (insideMap(ox, oy)) EXPECT_GE(surface(ox, oy), k_rim_z - 1.0) << deg;
        auto const [ix, iy] = at(k_crater_r - 0.2);
        if (insideMap(ix, iy)) {
            EXPECT_NEAR(surface(ix, iy, k_crater_floor_z + 5.0), k_crater_floor_z, k_quantum)
                << deg;
        }
        for (double d = 0.0; d < k_crater_r - 1.0; d += 2.0) {
            auto const [px, py] = at(d);
            if (insideMap(px, py)) {
                EXPECT_NEAR(surface(px, py), k_crater_floor_z, k_quantum) << deg << " d=" << d;
            }
        }
    }
}

// The rays stay clear of the river, which leaves the flank between the -45 and -11.25 degree
// rays and cuts its own steeper bed.
TEST(TutorialMapTest, TheVolcanoFallsSteeplyFromItsRimThenEasesOut) {
    for (double deg : {-90.0, -67.5, -45.0, -11.25, 0.0}) {
        double const a = deg * std::numbers::pi / 180.0;
        double const r_top = k_crater_r + k_rim_w;
        auto const z_at = [&](double d) {
            return topLayer(tutorialMap(), k_crater_x + d * std::cos(a),
                            k_crater_y + d * std::sin(a));
        };
        auto const inside = [&](double d) {
            return insideMap(k_crater_x + d * std::cos(a), k_crater_y + d * std::sin(a));
        };
        for (double d = r_top; d + 2.0 <= r_top + 150.0 && inside(d + 2.0); d += 2.0) {
            double const step = z_at(d + 2.0) - z_at(d);
            EXPECT_LE(step, 1.0) << deg << " d=" << d;
            EXPECT_GE(step, -6.0) << deg << " d=" << d;
        }
        EXPECT_GE(z_at(r_top) - z_at(r_top + 30.0), 40.0) << deg;
    }
}

TEST(TutorialMapTest, NoGrooveWhereTheVolcanoMeetsTheValley) {
    for (double y : {20.0, 30.0, 40.0, 50.0}) {
        std::vector<double> z;
        for (double x = 0.0; x <= 16.0; x += 2.0) z.push_back(topLayer(tutorialMap(), x, y));
        for (std::size_t i = 1; i + 1 < z.size(); ++i) {
            double const west = *std::max_element(z.begin(), z.begin() + static_cast<long>(i));
            double const east = *std::max_element(z.begin() + static_cast<long>(i) + 1, z.end());
            EXPECT_FALSE(z[i] < west - 1.0 && z[i] < east - 1.0) << "y=" << y << " i=" << i;
        }
    }
}

// -- Band, sites ----------------------------------------------------------------------------

TEST(TutorialMapTest, CdBandIsNearlyFlat) {
    for (double x = 60.0; x <= 138.0; x += 2.0) {
        if (std::abs(x - 79.0) <= 5.0 || std::abs(x - 119.0) <= 5.0) continue;
        EXPECT_NEAR(surface(x, -k_y_n), k_lowland_z, 0.6) << "x=" << x;
    }
}

TEST(TutorialMapTest, BuildingSitesAreFlatLowland) {
    for (double x = -260.0; x <= -6.0; x += 8.0) {
        for (double y = -230.0; y <= -20.0; y += 8.0) {
            EXPECT_NEAR(topLayer(tutorialMap(), x, y), k_lowland_z, k_quantum) << x << "," << y;
        }
    }
    for (double x = 60.0; x <= 166.0; x += 2.0) {
        for (double y = -24.0; y <= 24.0; y += 8.0) {
            if (std::abs(y) >= 16.0) {
                EXPECT_NEAR(topLayer(tutorialMap(), x, y), k_lowland_z, k_quantum) << x << "," << y;
            } else {
                EXPECT_LE(topLayer(tutorialMap(), x, y), k_lowland_z + k_quantum)
                    << "the canyon only cuts below the site " << x << "," << y;
            }
        }
    }
}

// -- Canyon ----------------------------------------------------------------------------------

constexpr double k_canyon_flat_half = 6.0;
constexpr double k_canyon_wall = 6.0;

TEST(TutorialMapTest, TheCanyonFloorRunsFromTheValleyToTheEastEdge) {
    for (double x = k_valley_x0; x <= k_map_half_x; x += 2.0) {
        EXPECT_NEAR(topLayer(tutorialMap(), x, 0.0), k_valley_floor_z, k_quantum) << "x=" << x;
    }
}

TEST(TutorialMapTest, TheCanyonIsFlatAcrossItsFloorAndRisesOutward) {
    for (double x : {70.0, 110.0, 200.0, 260.0}) {
        for (double y = -k_canyon_flat_half; y <= k_canyon_flat_half; y += 1.0) {
            EXPECT_NEAR(topLayer(tutorialMap(), x, y), k_valley_floor_z, k_quantum)
                << x << "," << y;
        }
        for (double sign : {1.0, -1.0}) {
            double prev = topLayer(tutorialMap(), x, sign * k_canyon_flat_half);
            for (double ay = k_canyon_flat_half + 0.5; ay <= k_canyon_flat_half + k_canyon_wall;
                 ay += 0.5) {
                double const z = topLayer(tutorialMap(), x, sign * ay);
                EXPECT_GE(z, prev - k_quantum) << x << "," << sign * ay;
                prev = z;
            }
        }
    }
}

/// \brief The East slab: the widest box over the canyon at the East site's middle.
StructurePrimitive eastSlab() {
    StructurePrimitive best;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_box) continue;
        Vec3<double> const p{110'000.0, 0.0, st.center_z_mm};
        if (!structureContainsPoint(st, p)) continue;
        if (st.center_z_mm - st.half_z_mm < k_valley_floor_z * 1000.0) continue;
        if (st.half_x_mm > best.half_x_mm) best = st;
    }
    return best;
}

TEST(TutorialMapTest, EverySupportUnderTheEastSlabReachesItAndStandsOnTheGround) {
    StructurePrimitive const slab = eastSlab();
    ASSERT_GT(slab.half_x_mm, 0.0);
    double const underside = slab.center_z_mm - slab.half_z_mm;
    int supports = 0;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_box || st.center_z_mm >= underside) continue;
        if (std::abs(st.center_x_mm - slab.center_x_mm) + st.half_x_mm > slab.half_x_mm) continue;
        if (std::abs(st.center_y_mm - slab.center_y_mm) + st.half_y_mm > slab.half_y_mm) continue;
        ++supports;
        EXPECT_NEAR(st.center_z_mm + st.half_z_mm, underside, 1.0)
            << st.center_x_mm << "," << st.center_y_mm;
        double const bottom_m = (st.center_z_mm - st.half_z_mm) / 1000.0;
        for (double fx : {-1.0, 0.0, 1.0}) {
            for (double fy : {-1.0, 0.0, 1.0}) {
                double const x = (st.center_x_mm + fx * st.half_x_mm) / 1000.0;
                double const y = (st.center_y_mm + fy * st.half_y_mm) / 1000.0;
                EXPECT_LE(bottom_m, topLayer(tutorialMap(), x, y) + k_quantum)
                    << st.center_x_mm << "," << st.center_y_mm << " at " << x << "," << y;
            }
        }
    }
    EXPECT_GT(supports, 0);
}

// -- East building ---------------------------------------------------------------------------

struct Room {
    double probe_x;
};
std::array<Room, 4> const k_rooms = {Room{77.0}, Room{90.0}, Room{102.0}, Room{132.0}};
std::array<double, 4> const k_cross_walls = {70.5, 83.5, 96.5, 117.5};

TEST(TutorialMapTest, SlabRoomsAndDoorways) {
    for (double x : {59.0, 64.0, 69.0, 148.0, 155.0, 159.0}) {
        EXPECT_NEAR(surface(x, 0.0, 20.0), k_floor_z, 0.001) << "x=" << x;
    }
    for (Room const& r : k_rooms) {
        EXPECT_FALSE(solidAt(r.probe_x, 0.0, k_floor_z + 1.0)) << r.probe_x;
        EXPECT_NEAR(surface(r.probe_x, 0.0, k_floor_z + 1.0), k_floor_z, 0.001) << r.probe_x;
    }
    for (std::size_t i = 0; i < k_cross_walls.size(); ++i) {
        double const w = k_cross_walls[i];
        EXPECT_FALSE(solidAt(w, 0.0, 9.0)) << "wall " << w;
        EXPECT_TRUE(solidAt(w, 5.0, 9.0)) << "wall " << w;
        EXPECT_TRUE(solidAt(w, -5.0, 9.0)) << "wall " << w;
    }
    EXPECT_FALSE(solidAt(132.0, 14.5, 9.0));
    EXPECT_TRUE(solidAt(126.0, 14.5, 9.0));
    EXPECT_TRUE(solidAt(146.5, 0.0, 9.0));
    EXPECT_NEAR(surface(100.0, 0.0), k_top_z, 0.001);
    EXPECT_NEAR(surface(132.0, 0.0), k_top_z, 0.001);
}

// The roof's footprint (ROOF_X, |y| <= ROOF_HALF_Y in the generator), which the outer shell
// closes from the slab up to the roof.
constexpr double k_roof_x0 = 70.0;
constexpr double k_roof_x1 = 156.5;
constexpr double k_roof_half_y = 15.0;
constexpr double k_door_h = 4.0;

TEST(TutorialMapTest, TheEastBlocksOuterShellIsClosedAboveTheDoors) {
    auto const expect_shell = [](double out_x, double out_y, double in_x, double in_y) {
        for (double z = k_floor_z + k_door_h + 1.0; z <= k_top_z - 2.0; z += 1.0) {
            EXPECT_TRUE(solidAt(out_x + 0.6 * in_x, out_y + 0.6 * in_y, z))
                << out_x << "," << out_y << "," << z;
        }
    };
    for (double x = k_roof_x0 + 1.0; x <= k_roof_x1 - 1.0; x += 1.0) {
        expect_shell(x, k_roof_half_y + 0.5, 0.0, -1.0);
        expect_shell(x, -k_roof_half_y - 0.5, 0.0, 1.0);
    }
    for (double y = -k_roof_half_y + 1.0; y <= k_roof_half_y - 1.0; y += 1.0) {
        expect_shell(k_roof_x0 - 0.5, y, 1.0, 0.0);
        expect_shell(k_roof_x1 + 0.5, y, -1.0, 0.0);
    }
    EXPECT_FALSE(solidAt(132.0, k_roof_half_y - 0.5, k_floor_z + 2.0)) << "north door";
    EXPECT_FALSE(solidAt(k_roof_x0 + 0.5, 0.0, k_floor_z + 2.0)) << "west entry";
}

TEST(TutorialMapTest, TheRoofReachesTheEastMostLegAWall) {
    for (double y : {-k_roof_half_y + 1.0, 0.0, k_roof_half_y - 1.0}) {
        EXPECT_NEAR(
            spawnSurfaceHeight(tutorialMap(), (k_roof_x1 - 0.5) * 1000.0 * mm, y * 1000.0 * mm)
                .numerical_value_in(mm),
            k_top_z * 1000.0, 1.0)
            << y;
    }
}

// Each pad is a flat raised top in the C-D band; one cell (2 m) outside it the band lies lower by
// at least half the pad's rise.
TEST(TutorialMapTest, TheCdBandPadsAreFlatRaisedSteps) {
    constexpr double k_pad_half_x = 3.0;
    constexpr double k_pad_half_y = 2.0;
    for (double px : {79.0, 119.0}) {
        double const top = topLayer(tutorialMap(), px, -k_y_n);
        EXPECT_GT(top, k_lowland_z + k_quantum) << px;
        for (double dx = -k_pad_half_x; dx <= k_pad_half_x; dx += 1.0) {
            for (double dy = -k_pad_half_y; dy <= k_pad_half_y; dy += 1.0) {
                EXPECT_NEAR(topLayer(tutorialMap(), px + dx, -k_y_n + dy), top, k_quantum)
                    << px + dx << "," << dy;
            }
        }
        double const rise = top - k_lowland_z;
        for (auto [dx, dy] :
             {std::pair{k_pad_half_x + 2.0, 0.0}, std::pair{-k_pad_half_x - 2.0, 0.0},
              std::pair{0.0, k_pad_half_y + 2.0}, std::pair{0.0, -k_pad_half_y - 2.0}}) {
            EXPECT_LE(topLayer(tutorialMap(), px + dx, -k_y_n + dy), top - rise / 2.0)
                << px + dx << "," << dy;
        }
    }
}

// -- Pillars ---------------------------------------------------------------------------------

struct Pillar {
    char const* zone;
    double x, y, top_r;
    double from_deg, to_deg;
};
std::array<Pillar, 4> const k_pillars = {
    Pillar{"pillar_a", k_x_a, k_y_n, k_r_a, 150.0, -30.0},
    Pillar{"pillar_b", k_x_b, k_y_n, k_r_cap, 240.0, 60.0},
    Pillar{"pillar_c", k_x_b, -k_y_n, k_r_cap, -30.0, -210.0},
    Pillar{"pillar_d", k_x_a, -k_y_n, k_r_a, 60.0, -120.0},
};

TEST(TutorialMapTest, PillarTopsCapsAndStoppers) {
    for (Pillar const& p : k_pillars) {
        EXPECT_NEAR(surface(p.x, p.y), k_top_z, 0.001) << p.zone;
        double const mid = (p.from_deg + p.to_deg) / 2.0 * std::numbers::pi / 180.0;
        double const open = mid + std::numbers::pi;
        double const inner = p.top_r - 1.0;
        EXPECT_NEAR(surface(p.x + inner * std::cos(open), p.y + inner * std::sin(open)), k_top_z,
                    0.001)
            << p.zone;
        double const rim = p.top_r - 0.25;
        EXPECT_TRUE(solidAt(p.x + rim * std::cos(mid), p.y + rim * std::sin(mid), k_top_z + 1.0))
            << p.zone;
        EXPECT_FALSE(solidAt(p.x + rim * std::cos(open), p.y + rim * std::sin(open), k_top_z + 1.0))
            << p.zone;
        double const outside = p.top_r + 0.5;
        EXPECT_FALSE(
            solidAt(p.x + outside * std::cos(open), p.y + outside * std::sin(open), k_top_z - 0.5))
            << p.zone;
    }
    EXPECT_TRUE(solidAt(k_x_b + k_r_cap - 0.5, k_y_n, k_top_z - 0.5));
    EXPECT_TRUE(solidAt(k_x_b + k_r_cap - 0.5, -k_y_n, k_top_z - 0.5));
}

constexpr double k_column_r = 5.0;

/// \brief The lowest bottom (metres) among the structures centred on B's axis.
double bColumnBottom() {
    double bottom = k_top_z;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (std::hypot(st.center_x_mm - k_x_b * 1000.0, st.center_y_mm - k_y_n * 1000.0) > 100.0) {
            continue;
        }
        bottom = std::min(bottom, (st.center_z_mm - st.half_z_mm) / 1000.0);
    }
    return bottom;
}

TEST(TutorialMapTest, PillarBStandsOnARoundedKnoll) {
    double const bottom = bColumnBottom();
    for (int i = 0; i < 8; ++i) {
        double const a = i * std::numbers::pi / 4.0;
        double const r = k_column_r + 1.0;
        double const z = topLayer(tutorialMap(), k_x_b + r * std::cos(a), k_y_n + r * std::sin(a));
        EXPECT_GE(z, k_hill_z - 2.0) << i;
        EXPECT_LE(z, k_hill_z + 0.5) << i;
        EXPECT_LT(bottom, z) << i;
    }
    for (double deg : {90.0, 45.0, 0.0, 180.0, 135.0}) {
        double const a = deg * std::numbers::pi / 180.0;
        auto const z_at = [&](double r) {
            return topLayer(tutorialMap(), k_x_b + r * std::cos(a), k_y_n + r * std::sin(a));
        };
        for (double r = 6.0; r + 2.0 <= 50.0; r += 2.0) {
            EXPECT_GE(z_at(r + 2.0) - z_at(r), -2.0) << deg << " r=" << r;
        }
    }
}

TEST(TutorialMapTest, LegBGapIsTheDesignedGap) {
    double b_east = k_x_b;
    while (solidAt(b_east + 0.01, k_y_n, k_top_z - 0.5)) b_east += 0.01;
    double a_west = k_x_a;
    while (solidAt(a_west - 0.01, k_y_n, k_top_z - 0.5)) a_west -= 0.01;
    EXPECT_NEAR(a_west - b_east, k_leg_b_gap, 0.1);
}

// -- Zones -----------------------------------------------------------------------------------

TEST(TutorialMapTest, CourseZonesExistOnceWithASpan) {
    std::vector<std::string> const names = {
        "start",         "move_left",  "move_right", "step",     "bowl_exit",       "building",
        "gap",           "valley",     "entry_1",    "entry_2",  "entry_3",         "entry_4",
        "room_1",        "room_2",     "room_3",     "room_4",   "grenade_targets", "boss",
        "balcony_north", "roof",       "roof_edge",  "pillar_a", "pillar_b",        "pillar_c",
        "pillar_d",      "pipe_mouth", "top_floor"};
    for (std::string const& name : names) {
        auto const count = std::count_if(tutorialMap().zones.begin(), tutorialMap().zones.end(),
                                         [&](MapZone const& z) { return z.name == name; });
        ASSERT_EQ(count, 1) << name;
        MapZone const& zone = *std::find_if(tutorialMap().zones.begin(), tutorialMap().zones.end(),
                                            [&](MapZone const& z) { return z.name == name; });
        EXPECT_EQ(zone.kind, MapZoneKind::k_course) << name;
        EXPECT_TRUE(zone.z_span.has_value()) << name;
        if (name.starts_with("entry_")) {
            RegionAabbMm const box = planShapeAabbMm(zone.footprint, tutorialMap().region_points);
            EXPECT_GE(box.max_x_mm - box.min_x_mm, 2000.0) << name;
        }
    }
}

// Smoke: every melee weapon booth's zone (boothZoneName) is a course zone of the built map.
TEST(TutorialMapTest, EveryMeleeBoothZoneExists) {
    int melee_booths = 0;
    for (tutorial::Booth const& b : tutorial::booths()) {
        if (b.kind != tutorial::BoothKind::k_weapon ||
            weapon::category(b.weapon) != weapon::WeaponCategoryType::k_melee) {
            continue;
        }
        ++melee_booths;
        std::string const name = tutorial::boothZoneName(b);
        auto const it = std::find_if(tutorialMap().zones.begin(), tutorialMap().zones.end(),
                                     [&](MapZone const& z) { return z.name == name; });
        ASSERT_NE(it, tutorialMap().zones.end()) << name;
        EXPECT_EQ(it->kind, MapZoneKind::k_course) << name;
    }
    EXPECT_EQ(melee_booths, std::count_if(weapon::k_weapons.begin(), weapon::k_weapons.end(),
                                          [](weapon::WeaponDescription const& row) {
                                              return row.category ==
                                                     weapon::WeaponCategoryType::k_melee;
                                          }));
}

TEST(TutorialMapTest, SpawnZoneSpansContainTheirSurface) {
    ASSERT_FALSE(tutorialMap().spawn_zones.empty());
    for (SpawnZone const& s : tutorialMap().spawn_zones) {
        ASSERT_TRUE(s.z_span.has_value());
        RegionPoint const a = planShapeAnchorMm(s.footprint, tutorialMap().region_points);
        double const z =
            spawnSurfaceHeight(tutorialMap(), a.x_mm * mm, a.y_mm * mm).numerical_value_in(mm);
        EXPECT_GE(z, s.z_span->min_mm) << a.x_mm << "," << a.y_mm;
        EXPECT_LE(z, s.z_span->max_mm) << a.x_mm << "," << a.y_mm;
    }
}

// -- Physics ---------------------------------------------------------------------------------

/// \brief Metres to whole millimetres, rounded.
std::int64_t toMm(double m) { return std::llround(m * 1000.0); }

/// \brief The highest feet z among `samples`, metres. \pre `samples` is not empty.
double highestZ(std::vector<course_dims::Sample> const& samples) {
    std::int64_t top = samples.front().z_mm;
    for (course_dims::Sample const& s : samples) top = std::max(top, s.z_mm);
    return static_cast<double>(top) / 1000.0;
}

TEST(TutorialMapPhysicsTest, NoSuitJetsOutOfTheValley) {
    for (suit::SuitType suit : k_suits) {
        course_dims::Maneuver m;
        m.suit = suit;
        m.feet_x_mm = toMm(52.0);
        m.feet_y_mm = 0;
        m.feet_z_mm = toMm(-48.5);
        m.plan.forward = false;
        m.max_ticks = 1200;
        EXPECT_LT(highestZ(course_dims::runManeuver(tutorialMap(), m)), k_lowland_z)
            << static_cast<int>(suit);
    }
}

/// \brief Whether any sample after the settled one is grounded on B's cap (within R_CAP of
///   its centre, at most 1 m below TOP_Z).
bool landsOnB(std::vector<course_dims::Sample> const& samples) {
    return std::any_of(samples.begin() + 1, samples.end(), [](course_dims::Sample const& s) {
        double const x = static_cast<double>(s.x_mm) / 1000.0;
        double const y = static_cast<double>(s.y_mm) / 1000.0;
        return s.grounded && std::hypot(x - k_x_b, y - k_y_n) <= k_r_cap &&
               static_cast<double>(s.z_mm) / 1000.0 >= k_top_z - 1.0;
    });
}

/// \brief Whether any sample after the settled one is grounded on C's cap (within R_CAP of
///   its centre, at most 1 m below TOP_Z).
bool landsOnC(std::vector<course_dims::Sample> const& samples) {
    return std::any_of(samples.begin() + 1, samples.end(), [](course_dims::Sample const& s) {
        double const x = static_cast<double>(s.x_mm) / 1000.0;
        double const y = static_cast<double>(s.y_mm) / 1000.0;
        return s.grounded && std::hypot(x - k_x_b, y + k_y_n) <= k_r_cap &&
               static_cast<double>(s.z_mm) / 1000.0 >= k_top_z - 1.0;
    });
}

/// \brief How the leg C skier steers: where the jet starts, when forward is released and when
///   the jet is released.
struct LegCSteer {
    double jet_start_m = 0.0;
    double release_distance_m = 0.0;
    double release_speed_m_s = 0.0;
    double apex_margin_m = 0.0;
};

/// \brief A light suit settled on the valley's north slope at (X_B, 50) facing south, holding
///   forward and ski every tick, for 2000 ticks. From the first tick its feet lie south of
///   y = -jet_start_m it jets (jet held, thrust_z +1); forward is released for good once its plan
///   distance to C's centre is below release_distance_m or its southward speed exceeds
///   release_speed_m_s, and the jet is released for good once its feet rise apex_margin_m above
///   TOP_Z.
/// \detail This models a player steering onto C's cap: holding forward through the jet aims the
///   thrust 45 degrees forward and flies into C's column below the cap's overhang.
std::vector<course_dims::Sample> skiAcrossTheValley(LegCSteer const& steer) {
    course_dims::Maneuver m;
    m.suit = suit::SuitType::k_light;
    m.feet_x_mm = toMm(k_x_b);
    m.feet_y_mm = toMm(50.0);
    m.feet_z_mm = toMm(topLayer(tutorialMap(), k_x_b, 50.0) + 0.5);
    m.yaw = yawToQuantum(-std::numbers::pi / 2);
    m.max_ticks = 2000;
    bool jetting = false;
    bool forward = true;
    bool spent = false;
    return course_dims::runScripted(
        tutorialMap(), m, [&](std::int32_t, course_dims::Sample const& last) {
            double const x = static_cast<double>(last.x_mm) / 1000.0;
            double const y = static_cast<double>(last.y_mm) / 1000.0;
            double const z = static_cast<double>(last.z_mm) / 1000.0;
            if (!spent && y < -steer.jet_start_m) jetting = true;
            if (jetting &&
                (std::hypot(x - k_x_b, y + k_y_n) < steer.release_distance_m ||
                 -static_cast<double>(last.vy_mm_s) / 1000.0 > steer.release_speed_m_s)) {
                forward = false;
            }
            if (jetting && z > k_top_z + steer.apex_margin_m) {
                jetting = false;
                spent = true;
            }
            PlayerInputState in;
            in.controls.view_yaw = m.yaw;
            in.controls.move_forward = forward;
            in.controls.ski_held = true;
            in.controls.jet_held = jetting;
            in.controls.thrust_z = jetting ? std::int8_t{1} : std::int8_t{0};
            return in;
        });
}

// Leg C is a technique, not one lucky input: several steering choices over the grid land on C,
// so the ski line is robust to a player's timing. Skiing alone (no jet) never reaches the cap:
// the jet is part of the lesson.
TEST(TutorialMapPhysicsTest, ALightSuitSkisFromTheValleysNorthSlopeToC) {
    int landings = 0;
    for (double jet_start : {10.0, 20.0, 30.0, 40.0, 50.0}) {
        for (double distance : {12.0, 20.0, 30.0}) {
            for (double speed : {8.0, 16.0, 1000.0}) {
                for (double margin : {0.5, 2.0, 4.0}) {
                    if (landsOnC(skiAcrossTheValley({jet_start, distance, speed, margin}))) {
                        ++landings;
                    }
                }
            }
        }
    }
    EXPECT_GE(landings, 3);
    EXPECT_FALSE(landsOnC(skiAcrossTheValley({1.0e9, 0.0, 1000.0, 0.0})));
}

/// \brief A light-suit manoeuvre from 2 m inside A's west edge, heading -x, flying `plan`.
course_dims::Maneuver fromA(course_dims::FlightPlan const& plan) {
    course_dims::Maneuver m;
    m.suit = suit::SuitType::k_light;
    m.feet_x_mm = toMm(k_x_a - k_r_a + 2.0);
    m.feet_y_mm = toMm(k_y_n);
    m.feet_z_mm = toMm(k_top_z + 0.5);
    m.yaw = yawToQuantum(std::numbers::pi);
    m.plan = plan;
    m.max_ticks = 900;
    return m;
}

/// \brief Whether some plan of the disc-jump search from A lands on B for `suit`.
bool someDiscJumpLandsOnB(suit::SuitType suit) {
    for (std::int32_t jump : {0, 5, 10, 20, 30}) {
        for (std::int32_t delay : {5, 10, 15, 20, 25, 30, 40}) {
            for (std::int64_t behind : {0, 500, 1000, 1500}) {
                for (std::int32_t jet : {100, 150, 200, 250, 300, -1}) {
                    course_dims::FlightPlan plan;
                    plan.disc = true;
                    plan.jump_tick = jump;
                    plan.fire_tick = jump + delay;
                    plan.aim_behind_mm = behind;
                    plan.jet_ticks = jet;
                    course_dims::Maneuver m = fromA(plan);
                    m.suit = suit;
                    if (landsOnB(course_dims::runManeuver(tutorialMap(), m))) return true;
                }
            }
        }
    }
    return false;
}

TEST(TutorialMapPhysicsTest, LightAndMediumDiscJumpsReachB) {
    EXPECT_TRUE(someDiscJumpLandsOnB(suit::SuitType::k_light));
    EXPECT_TRUE(someDiscJumpLandsOnB(suit::SuitType::k_medium));
}

// -- Legs A, C and E: walls, bowl and orbs ----------------------------------------------------

/// \brief The map zone named `name`. \pre It exists.
MapZone const& zoneNamed(std::string_view name) {
    return *std::find_if(tutorialMap().zones.begin(), tutorialMap().zones.end(),
                         [&](MapZone const& z) { return z.name == name; });
}

RegionAabbMm zoneBox(std::string_view name) {
    return planShapeAabbMm(zoneNamed(name).footprint, tutorialMap().region_points);
}

RegionPoint zoneCentre(std::string_view name) {
    return planShapeAnchorMm(zoneNamed(name).footprint, tutorialMap().region_points);
}

constexpr double k_top_z_mm = k_top_z * 1000.0;

/// \brief The leg A walls: boxes whose lower edge is at A's top (1 mm), whose x span touches A's
///   rim band (the outer 0.5 m of its top) east of A's centre and which run from
///   south of A's zone (toward the roof; the ring's own segments do not) into it, south to north.
std::vector<StructurePrimitive> legAWalls() {
    RegionAabbMm const a = zoneBox("pillar_a");
    double const a_cx = 0.5 * (a.min_x_mm + a.max_x_mm);
    std::vector<StructurePrimitive> walls;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_box) continue;
        if (std::abs(st.center_z_mm - st.half_z_mm - k_top_z_mm) > 1.0) continue;
        if (st.center_x_mm <= a_cx) continue;
        if (st.center_x_mm - st.half_x_mm > a.max_x_mm ||
            st.center_x_mm + st.half_x_mm < a.max_x_mm - 500.0) {
            continue;
        }
        if (st.center_y_mm - st.half_y_mm >= a.min_y_mm) continue;
        if (st.center_y_mm + st.half_y_mm <= a.min_y_mm) continue;
        walls.push_back(st);
    }
    std::sort(walls.begin(), walls.end(),
              [](StructurePrimitive const& a, StructurePrimitive const& b) {
                  return a.center_y_mm < b.center_y_mm;
              });
    return walls;
}

/// \brief A leg A wall face: its plan x (mm) and the sign of the x direction from the face away
///   from the wall.
struct RideFace {
    double x_mm;
    double out;
};

/// \brief The face of leg A wall `w` that looks toward pillar A, whichever side of A it stands on;
///   looking north, the wall is on the rider's left when `out` is positive, else on its right.
/// \pre The map has a zone named "pillar_a".
RideFace rideFace(StructurePrimitive const& w) {
    RegionAabbMm const a = zoneBox("pillar_a");
    bool const east_of_a = w.center_x_mm > 0.5 * (a.min_x_mm + a.max_x_mm);
    return east_of_a ? RideFace{w.center_x_mm - w.half_x_mm, -1.0}
                     : RideFace{w.center_x_mm + w.half_x_mm, 1.0};
}

/// \brief A point on pillar `p`'s rim band (top radius - 0.25 m) at plan bearing `deg`, metres.
std::pair<double, double> rimPoint(Pillar const& p, double deg) {
    double const a = deg * std::numbers::pi / 180.0;
    double const r = p.top_r - 0.25;
    return {p.x + r * std::cos(a), p.y + r * std::sin(a)};
}

/// \brief The top (metres) of the solid on pillar `p`'s rim band at bearing `deg`.
double rimTopAt(Pillar const& p, double deg) {
    auto const [x, y] = rimPoint(p, deg);
    return surface(x, y, k_top_z + 100.0);
}

/// \brief Pillar A's stopper top, metres: the rim's top at A's north (inside its sweep).
double aStopperTop() { return rimTopAt(k_pillars[0], 90.0); }

/// \brief The plan corners (mm) of box `st`, yawed about its centre.
std::array<std::pair<double, double>, 4> planCorners(StructurePrimitive const& st) {
    double const c = std::cos(st.yaw_rad);
    double const sn = std::sin(st.yaw_rad);
    std::array<std::pair<double, double>, 4> out;
    std::size_t i = 0;
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            double const lx = sx * st.half_x_mm;
            double const ly = sy * st.half_y_mm;
            out[i++] = {st.center_x_mm + c * lx - sn * ly, st.center_y_mm + sn * lx + c * ly};
        }
    }
    return out;
}

/// \brief The box standing on A's top whose centre lies inside A's top at plan bearing `deg`
///   (2 degrees) from A's centre, one of A's stopper segments; nullptr when there is none.
StructurePrimitive const* aSegmentAt(double deg) {
    Pillar const& a = k_pillars[0];
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_box) continue;
        if (std::abs(st.center_z_mm - st.half_z_mm - k_top_z_mm) > 1.0) continue;
        double const dx = st.center_x_mm / 1000.0 - a.x;
        double const dy = st.center_y_mm / 1000.0 - a.y;
        if (std::hypot(dx, dy) > a.top_r) continue;
        if (std::abs(std::atan2(dy, dx) * 180.0 / std::numbers::pi - deg) <= 2.0) return &st;
    }
    return nullptr;
}

// ISSUE 26-12-01-12 Tutorial pillar ring segments sparkle at their seams
TEST(TutorialMapLegsTest, OneWallRidesAsRimBandFromTheRoofIntoTheRingsEastSegment) {
    std::vector<StructurePrimitive> const walls = legAWalls();
    ASSERT_EQ(walls.size(), 1U);
    StructurePrimitive const& w = walls[0];
    Pillar const& a = k_pillars[0];
    double const face = w.center_x_mm - w.half_x_mm;
    EXPECT_GE(face, (a.x + a.top_r - 0.5) * 1000.0) << "ride face on A's rim band";
    EXPECT_LE(face, (a.x + a.top_r) * 1000.0) << "ride face on A's rim band";
    EXPECT_NEAR(w.center_y_mm - w.half_y_mm, zoneBox("roof").max_y_mm, 1.0) << "south end";
    StructurePrimitive const* seg = aSegmentAt(22.5);
    ASSERT_NE(seg, nullptr) << "A keeps its +22.5 degree segment";
    bool overlaps = false;
    for (auto const& [x, y] : planCorners(*seg)) {
        overlaps =
            overlaps || (x >= w.center_x_mm - w.half_x_mm && x <= w.center_x_mm + w.half_x_mm &&
                         y >= w.center_y_mm - w.half_y_mm && y <= w.center_y_mm + w.half_y_mm);
    }
    EXPECT_TRUE(overlaps) << "the north end overlaps the ring's east segment";
    EXPECT_NEAR(w.center_z_mm - w.half_z_mm, k_top_z_mm, 1.0) << "lower edge at A's top";
    EXPECT_NEAR(w.center_z_mm + w.half_z_mm, aStopperTop() * 1000.0, 1.0)
        << "top at A's stopper top";
}

TEST(TutorialMapLegsTest, AsEastRimIsClosedByTheWallAndTheLoneSegmentSouthOfTheOpeningIsGone) {
    Pillar const& a = k_pillars[0];
    for (double deg = 30.0; deg <= 150.0; deg += 10.0) {
        auto const [x, y] = rimPoint(a, deg);
        EXPECT_TRUE(solidAt(x, y, k_top_z + 1.0)) << deg;
    }
    for (double deg : {-22.5, -60.0, -90.0, -120.0}) {
        auto const [x, y] = rimPoint(a, deg);
        EXPECT_FALSE(solidAt(x, y, k_top_z + 1.0)) << deg;
    }
    for (double d : {-1.0, 0.0, 1.0}) {
        EXPECT_TRUE(solidAt(a.x + a.top_r - 0.1, a.y + d, k_top_z + 1.0))
            << "inside the wall " << d;
    }
}

TEST(TutorialMapLegsTest, PillarBsTubeClosesItsWestHalfAboveTheStopperAndLeavesTheEastOpen) {
    Pillar const& b = k_pillars[1];
    // 75 degrees lies in the stopper's sweep and outside the tube's; 180 inside the tube's.
    double const stopper_top = rimTopAt(b, 75.0);
    double const tube_top = rimTopAt(b, 180.0);
    ASSERT_GT(stopper_top, k_top_z + 1.0);
    ASSERT_GT(tube_top, stopper_top + 1.0);
    for (double deg : {255.0, 225.0, 180.0, 135.0, 105.0}) {
        auto const [x, y] = rimPoint(b, deg);
        for (double z = stopper_top + 0.5; z <= tube_top - 0.5; z += 0.5) {
            EXPECT_TRUE(solidAt(x, y, z)) << deg << " z=" << z;
        }
    }
    for (double deg : {300.0, 0.0}) {
        auto const [x, y] = rimPoint(b, deg);
        for (double z = stopper_top + 0.5; z <= tube_top + 1.0; z += 0.5) {
            EXPECT_FALSE(solidAt(x, y, z)) << deg << " z=" << z;
        }
    }
    auto const [sx, sy] = rimPoint(b, 270.0);
    EXPECT_FALSE(solidAt(sx, sy, k_top_z + 1.0)) << "south stays open below the stopper top";
}

TEST(TutorialMapLegsTest, PillarBsTubeRisesAtLeastTwiceAsHighOverTheTopAsItsStopper) {
    Pillar const& b = k_pillars[1];
    // 75 degrees lies in the stopper's sweep and outside the tube's; 180 inside the tube's.
    double const stopper_rise = rimTopAt(b, 75.0) - k_top_z;
    double const tube_rise = rimTopAt(b, 180.0) - k_top_z;
    ASSERT_GT(stopper_rise, 1.0) << "setup: B has a stopper";
    EXPECT_GE(tube_rise, 2.0 * stopper_rise);
}

TEST(TutorialMapLegsTest, NothingButPillarAStandsWithinOneAndAHalfMetresOfTheRideFace) {
    std::vector<StructurePrimitive> const walls = legAWalls();
    ASSERT_EQ(walls.size(), 1U);
    StructurePrimitive const& w = walls[0];
    RideFace const f = rideFace(w);
    RegionAabbMm const a = zoneBox("pillar_a");
    for (int i = 0; i <= 15; ++i) {
        double const d = 0.05 + 1.45 * i / 15.0;
        double const x = f.x_mm / 1000.0 + f.out * d;
        for (double y = (w.center_y_mm - w.half_y_mm) / 1000.0;
             y <= (w.center_y_mm + w.half_y_mm) / 1000.0; y += 0.5) {
            bool const in_a = x * 1000.0 >= a.min_x_mm && x * 1000.0 <= a.max_x_mm &&
                              y * 1000.0 >= a.min_y_mm && y * 1000.0 <= a.max_y_mm;
            if (in_a) continue;
            for (double z = (w.center_z_mm - w.half_z_mm) / 1000.0;
                 z <= (w.center_z_mm + w.half_z_mm) / 1000.0; z += 0.5) {
                EXPECT_FALSE(solidAt(x, y, z)) << x << " " << y << " " << z;
            }
        }
    }
}

/// \brief The leg E orbs: spheres centred above TOP_Z.
std::vector<StructurePrimitive> legEOrbs() {
    std::vector<StructurePrimitive> orbs;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind == StructureKind::k_sphere && st.center_z_mm > k_top_z_mm) orbs.push_back(st);
    }
    return orbs;
}

TEST(TutorialMapLegsTest, OneOrbFourMetresWestOfDMidwayToTheRoofsSouthEdge) {
    std::vector<StructurePrimitive> const orbs = legEOrbs();
    ASSERT_EQ(orbs.size(), 1U);
    RegionPoint const d = zoneCentre("pillar_d");
    EXPECT_NEAR(orbs[0].center_x_mm, d.x_mm - 4000.0, 1.0);
    EXPECT_NEAR(orbs[0].center_y_mm, 0.5 * (d.y_mm + zoneBox("roof").min_y_mm), 1.0);
}

TEST(TutorialMapLegsTest, TheBowlZoneLiesBelowThePillarTops) {
    MapZone const& bowl = zoneNamed("bowl");
    ASSERT_TRUE(bowl.z_span.has_value());
    EXPECT_LT(bowl.z_span->max_mm, k_top_z_mm);
}

TEST(TutorialMapLegsTest, ASpawnZoneIsLinkedToTheRoofEdge) {
    auto const index =
        static_cast<std::int32_t>(&zoneNamed("roof_edge") - tutorialMap().zones.data());
    EXPECT_TRUE(std::any_of(tutorialMap().spawn_zones.begin(), tutorialMap().spawn_zones.end(),
                            [&](SpawnZone const& s) { return s.zone_index == index; }));
}

/// \brief The spawn zone linked to the course zone `name`, or null.
SpawnZone const* spawnZoneFor(std::string_view name) {
    auto const index = static_cast<std::int32_t>(&zoneNamed(name) - tutorialMap().zones.data());
    auto const it = std::find_if(tutorialMap().spawn_zones.begin(), tutorialMap().spawn_zones.end(),
                                 [&](SpawnZone const& s) { return s.zone_index == index; });
    return it == tutorialMap().spawn_zones.end() ? nullptr : &*it;
}

bool spawnHolds(SpawnZone const& s, double x_m, double y_m) {
    return pointInOrOnPlanShape(tutorialMap(), s.footprint, x_m * 1000.0, y_m * 1000.0);
}

/// \brief Expects `s` to hold (cx, cy) and eight points `r` metres from it.
void expectSpawnHoldsDisc(SpawnZone const& s, double cx, double cy, double r, char const* what) {
    EXPECT_TRUE(spawnHolds(s, cx, cy)) << what;
    for (int i = 0; i < 8; ++i) {
        double const a = i * std::numbers::pi / 4.0;
        EXPECT_TRUE(spawnHolds(s, cx + r * std::cos(a), cy + r * std::sin(a))) << what << " " << i;
    }
}

TEST(TutorialMapLegsTest, PillarTopSpawnZonesCoverTheTopToWithinOneAndAHalfMetresOfItsRim) {
    for (Pillar const& p : k_pillars) {
        SpawnZone const* s = spawnZoneFor(p.zone);
        ASSERT_NE(s, nullptr) << p.zone;
        RegionPoint const c = zoneCentre(p.zone);
        EXPECT_TRUE(spawnHolds(*s, c.x_mm / 1000.0, c.y_mm / 1000.0)) << p.zone;
        expectSpawnHoldsDisc(*s, p.x, p.y, p.top_r - 1.5, p.zone);
    }
}

TEST(TutorialMapLegsTest, TheRoofSpawnZoneCoversTheRoofToWithinOneAndAHalfMetresOfItsEdge) {
    SpawnZone const* s = spawnZoneFor("roof");
    ASSERT_NE(s, nullptr);
    RegionPoint const c = zoneCentre("roof");
    EXPECT_TRUE(spawnHolds(*s, c.x_mm / 1000.0, c.y_mm / 1000.0));
    double const x0 = k_roof_x0 + 1.5;
    double const x1 = k_roof_x1 - 1.5;
    double const y1 = k_roof_half_y - 1.5;
    for (int i = 0; i <= 8; ++i) {
        double const x = x0 + (x1 - x0) * i / 8.0;
        double const y = -y1 + 2.0 * y1 * i / 8.0;
        EXPECT_TRUE(spawnHolds(*s, x, y1)) << x;
        EXPECT_TRUE(spawnHolds(*s, x, -y1)) << x;
        EXPECT_TRUE(spawnHolds(*s, x0, y)) << y;
        EXPECT_TRUE(spawnHolds(*s, x1, y)) << y;
    }
}

TEST(TutorialMapLegsTest, TheVolcanoBottomSpawnZoneCoversTheBottomToWithinOneAndAHalfMetres) {
    constexpr double k_volcano_bottom_r = 8.0;
    SpawnZone const* s = spawnZoneFor("volcano_bottom");
    ASSERT_NE(s, nullptr);
    RegionPoint const c = zoneCentre("volcano_bottom");
    EXPECT_TRUE(spawnHolds(*s, c.x_mm / 1000.0, c.y_mm / 1000.0));
    expectSpawnHoldsDisc(*s, k_crater_x, k_crater_y, k_volcano_bottom_r - 1.5, "volcano_bottom");
}

// A pick on roof_edge's disc, which the roof's spawn zone also holds, meets roof_edge first.
TEST(TutorialMapLegsTest, TheRoofEdgeSpawnZoneComesBeforeTheRoofsThatHoldsIt) {
    SpawnZone const* edge = spawnZoneFor("roof_edge");
    SpawnZone const* roof = spawnZoneFor("roof");
    ASSERT_NE(edge, nullptr);
    ASSERT_NE(roof, nullptr);
    EXPECT_LT(edge, roof);
    RegionPoint const a = planShapeAnchorMm(edge->footprint, tutorialMap().region_points);
    EXPECT_TRUE(spawnHolds(*roof, a.x_mm / 1000.0, a.y_mm / 1000.0));
}

// -- Legs A, C and E: physics --------------------------------------------------------------

// The rider starts 1 m off the rider face drifting north along it and 2 m/s toward it: the side
// key alone gives an airborne body no sideways speed, so without the drift no wall is reached.
// Every suit locks, so the legs can be redone in any suit.
TEST(TutorialMapPhysicsTest, TheLegAWallLocksARiderOfEverySuitDriftingAlongAndTowardItsRideFace) {
    std::vector<StructurePrimitive> const walls = legAWalls();
    ASSERT_EQ(walls.size(), 1U);
    StructurePrimitive const& w = walls[0];
    RideFace const f = rideFace(w);
    for (suit::SuitType const suit : k_suits) {
        course_dims::Maneuver m;
        m.suit = suit;
        m.airborne = true;
        m.feet_x_mm = std::llround(f.x_mm + f.out * 1000.0);
        m.feet_y_mm = std::llround(w.center_y_mm - w.half_y_mm + 1000.0);
        m.feet_z_mm = std::llround(w.center_z_mm - w.half_z_mm + 2000.0);
        m.start_vy_mm_s = 10000;
        m.start_vx_mm_s = std::llround(-f.out * 2000.0);
        m.yaw = yawToQuantum(std::numbers::pi / 2);
        m.max_ticks = 100;
        std::vector<course_dims::Sample> const samples = course_dims::runScripted(
            tutorialMap(), m, [&](std::int32_t, course_dims::Sample const&) {
                PlayerInputState in;
                in.controls.view_yaw = m.yaw;
                in.controls.move_forward = true;
                in.controls.ski_held = true;
                in.controls.attach_held = true;
                in.controls.move_left = f.out > 0.0;
                in.controls.move_right = f.out < 0.0;
                return in;
            });
        EXPECT_TRUE(std::any_of(samples.begin(), samples.end(),
                                [](course_dims::Sample const& s) { return s.ski_locked; }))
            << "suit " << static_cast<int>(suit);
    }
}

/// \brief Whether a `suit` rider at rest beside wall `w`'s ride face, its capsule well within
///   the lock's reach of it, feet at `feet_z_mm`, looking north along the wall and holding ski,
///   attach and forward, takes a ski lock within 60 ticks.
bool restingRiderLocks(StructurePrimitive const& w, suit::SuitType suit, double feet_z_mm) {
    auto const radius = static_cast<double>(suit::describe(suit).radius.numerical_value_in(mm));
    course_dims::Maneuver m;
    m.suit = suit;
    m.airborne = true;
    RideFace const f = rideFace(w);
    m.feet_x_mm = std::llround(f.x_mm + f.out * (radius + 150.0));
    m.feet_y_mm = std::llround(w.center_y_mm);
    m.feet_z_mm = std::llround(feet_z_mm);
    m.yaw = yawToQuantum(std::numbers::pi / 2);
    m.max_ticks = 60;
    std::vector<course_dims::Sample> const samples =
        course_dims::runScripted(tutorialMap(), m, [&](std::int32_t, course_dims::Sample const&) {
            PlayerInputState in;
            in.controls.view_yaw = m.yaw;
            in.controls.move_forward = true;
            in.controls.ski_held = true;
            in.controls.attach_held = true;
            return in;
        });
    return std::any_of(samples.begin(), samples.end(),
                       [](course_dims::Sample const& s) { return s.ski_locked; });
}

TEST(TutorialMapPhysicsTest, TheLegAWallLocksARiderOfEverySuitWithItsFeetAtTheLowerEdge) {
    std::vector<StructurePrimitive> const walls = legAWalls();
    ASSERT_EQ(walls.size(), 1U);
    StructurePrimitive const& w = walls[0];
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(restingRiderLocks(w, suit, w.center_z_mm - w.half_z_mm))
            << "suit " << static_cast<int>(suit);
    }
}

TEST(TutorialMapPhysicsTest, TheLegAWallLocksARiderOfEverySuitWithItsFeetJustBelowTheTop) {
    std::vector<StructurePrimitive> const walls = legAWalls();
    ASSERT_EQ(walls.size(), 1U);
    StructurePrimitive const& w = walls[0];
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(restingRiderLocks(w, suit, w.center_z_mm + w.half_z_mm - 200.0))
            << "suit " << static_cast<int>(suit);
    }
}

/// \brief Whether sample `s` is grounded inside course zone `name` (footprint and z span).
bool groundedIn(course_dims::Sample const& s, std::string_view name) {
    MapZone const& zone = zoneNamed(name);
    if (!s.grounded) return false;
    if (!pointInOrOnPlanShape(tutorialMap(), zone.footprint, static_cast<double>(s.x_mm),
                              static_cast<double>(s.y_mm))) {
        return false;
    }
    auto const z = static_cast<double>(s.z_mm);
    return !zone.z_span.has_value() || (z >= zone.z_span->min_mm && z <= zone.z_span->max_mm);
}

// Leg A as taught: ride the wall low, then let go of everything but back where it ends, and drop
// onto A. The rider starts west of the ride face just above the lower edge, near the wall's south
// end, flying north and drifting into the face.
TEST(TutorialMapPhysicsTest, EverySuitRidingLegAsWallLowThenHoldingBackLandsOnA) {
    std::vector<StructurePrimitive> const walls = legAWalls();
    ASSERT_EQ(walls.size(), 1U);
    StructurePrimitive const& w = walls[0];
    RideFace const f = rideFace(w);
    double const release_y_mm = zoneCentre("pillar_a").y_mm - 10000.0;
    for (suit::SuitType const suit : k_suits) {
        course_dims::Maneuver m;
        m.suit = suit;
        m.airborne = true;
        m.feet_x_mm = std::llround(f.x_mm + f.out * 1000.0);
        m.feet_y_mm = std::llround(w.center_y_mm - w.half_y_mm + 1000.0);
        m.feet_z_mm = std::llround(w.center_z_mm - w.half_z_mm + 500.0);
        m.start_vy_mm_s = 15000;
        m.start_vx_mm_s = std::llround(-f.out * 2000.0);
        m.yaw = yawToQuantum(std::numbers::pi / 2);
        m.max_ticks = 1500;
        bool locked = false;
        bool letting_go = false;
        std::vector<course_dims::Sample> const samples = course_dims::runScripted(
            tutorialMap(), m, [&](std::int32_t, course_dims::Sample const& last) {
                locked = locked || last.ski_locked;
                if (locked && !last.ski_locked && static_cast<double>(last.y_mm) > release_y_mm) {
                    letting_go = true;
                }
                PlayerInputState in;
                in.controls.view_yaw = m.yaw;
                if (letting_go) {
                    in.controls.move_back = true;
                } else {
                    in.controls.move_forward = true;
                    in.controls.ski_held = true;
                    in.controls.attach_held = true;
                    in.controls.move_left = f.out > 0.0;
                    in.controls.move_right = f.out < 0.0;
                }
                return in;
            });
        EXPECT_TRUE(letting_go) << "suit " << static_cast<int>(suit);
        EXPECT_TRUE(
            std::any_of(samples.begin(), samples.end(),
                        [](course_dims::Sample const& s) { return groundedIn(s, "pillar_a"); }))
            << "suit " << static_cast<int>(suit);
    }
}

/// \brief The leg E orb. \pre The map has one.
StructurePrimitive const& legEOrb() {
    static StructurePrimitive const k_orb = legEOrbs().front();
    return k_orb;
}

/// \brief A `suit` grapple rider settled on D's top at (D's centre + (0, dy_mm)) casting at the
///   orb: throw held for 60 ticks then released, looking at the orb; once attached it holds
///   forward without jet until its feet reach `release_y_mm`, presses throw once there to let go,
///   then holds no keys. `release_y_mm` empty: never lets go.
std::vector<course_dims::Sample> swingFromD(suit::SuitType suit, double dy_mm,
                                            std::optional<double> release_y_mm,
                                            std::int32_t ticks) {
    StructurePrimitive const& orb = legEOrb();
    RegionPoint const d = zoneCentre("pillar_d");
    course_dims::Maneuver m;
    m.suit = suit;
    m.weapons = course_dims::k_probe_weapons;
    m.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_grapple;
    m.feet_x_mm = std::llround(d.x_mm);
    m.feet_y_mm = std::llround(d.y_mm + dy_mm);
    m.feet_z_mm = toMm(k_top_z + 0.5);
    m.max_ticks = ticks;
    std::optional<course_dims::Sample> start;
    bool attached = false;
    bool released = false;
    return course_dims::runScripted(
        tutorialMap(), m, [&](std::int32_t t, course_dims::Sample const& last) {
            if (!start.has_value()) start = last;
            double const dx = orb.center_x_mm - static_cast<double>(start->x_mm);
            double const dy = orb.center_y_mm - static_cast<double>(start->y_mm);
            double const dz = orb.center_z_mm - (static_cast<double>(start->z_mm) + 1500.0);
            PlayerInputState in;
            in.controls.view_yaw = yawToQuantum(std::atan2(dy, dx));
            in.controls.view_pitch = pitchToQuantum(std::atan2(dz, std::hypot(dx, dy)));
            in.controls.aim_target =
                Vec3Point<ExactLength>{exactLengthFromMm(std::llround(orb.center_x_mm)),
                                       exactLengthFromMm(std::llround(orb.center_y_mm)),
                                       exactLengthFromMm(std::llround(orb.center_z_mm))};
            in.intents.throw_held = t < 60;
            attached = attached || last.grapple_attached;
            if (attached && !released && last.grapple_attached) {
                if (release_y_mm.has_value() && static_cast<double>(last.y_mm) >= *release_y_mm) {
                    in.intents.throw_held = true;
                    released = true;
                } else {
                    in.controls.move_forward = true;
                }
            }
            return in;
        });
}

bool hooks(std::vector<course_dims::Sample> const& samples) {
    return samples.size() > 61 &&
           std::any_of(samples.begin() + 61, samples.end(),
                       [](course_dims::Sample const& s) { return s.grapple_attached; });
}

TEST(TutorialMapPhysicsTest, TheGrappleFromDsTopCentreHooksTheOrbInEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_TRUE(hooks(swingFromD(suit, 0.0, std::nullopt, 301)))
            << "suit " << static_cast<int>(suit);
    }
}

TEST(TutorialMapPhysicsTest, TheGrappleFromTwoMetresSouthOfDsCentreMissesTheOrbInEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_FALSE(hooks(swingFromD(suit, -2000.0, std::nullopt, 301)))
            << "suit " << static_cast<int>(suit);
    }
}

// Leg E as taught: hook the orb from D's centre, swing north without jetting and let go over the
// roof's south part.
TEST(TutorialMapPhysicsTest, EverySuitSwingingFromDAndLettingGoNearTheRoofLandsOnIt) {
    double const release_y_mm = zoneBox("roof").min_y_mm - 10000.0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<course_dims::Sample> const samples = swingFromD(suit, 0.0, release_y_mm, 1500);
        EXPECT_TRUE(hooks(samples)) << "suit " << static_cast<int>(suit);
        EXPECT_TRUE(std::any_of(samples.begin(), samples.end(),
                                [](course_dims::Sample const& s) { return groundedIn(s, "roof"); }))
            << "suit " << static_cast<int>(suit);
    }
}

// -- SW building -----------------------------------------------------------------------------

constexpr double k_sw_x1 = -4.0;
constexpr double k_sw_y1 = -18.0;
constexpr double k_sw_roof_z = 45.0;
constexpr std::array<double, 4> k_floor_tops = {8.0, 15.0, 22.0, 29.0};
constexpr double k_opening_y0 = -26.0;
constexpr double k_opening_y1 = -19.0;
constexpr double k_opening_z0 = 28.0;
constexpr double k_opening_z1 = 36.0;
constexpr double k_tunnel_x = -254.0;
constexpr double k_tunnel_half_w = 5.0;
constexpr double k_tunnel_h = 5.0;
/// \brief The niche opening in the north wall: x and z ranges, metres.
constexpr double k_niche_x0 = -8.0;
constexpr double k_niche_x1 = -5.0;
constexpr double k_niche_z0 = 35.5;
constexpr double k_niche_z1 = 38.0;

TEST(TutorialMapArmoryTest, TheEastWallIsSolidExceptAtThePipeOpening) {
    double const x = k_sw_x1 - 0.5;
    for (double y = -239.0; y <= -19.0; y += 2.0) {
        for (double z = 0.0; z <= 44.0; z += 2.0) {
            bool const in_opening =
                y >= k_opening_y0 && y <= k_opening_y1 && z >= k_opening_z0 && z <= k_opening_z1;
            if (!in_opening) EXPECT_TRUE(solidAt(x, y, z)) << y << "," << z;
        }
    }
    EXPECT_FALSE(
        solidAt(x, (k_opening_y0 + k_opening_y1) / 2.0, (k_opening_z0 + k_opening_z1) / 2.0));
}

TEST(TutorialMapArmoryTest, TheNorthWallIsSolidExceptAtTheTunnelMouthAndTheNicheOpening) {
    double const y = k_sw_y1 - 0.5;
    for (double x = -269.0; x <= -5.0; x += 2.0) {
        for (double z = 0.0; z <= 44.0; z += 2.0) {
            bool const in_mouth = std::abs(x - k_tunnel_x) < k_tunnel_half_w && z > k_lowland_z &&
                                  z < k_lowland_z + k_tunnel_h;
            bool const in_niche =
                x > k_niche_x0 && x < k_niche_x1 && z > k_niche_z0 && z < k_niche_z1;
            if (!in_mouth && !in_niche) EXPECT_TRUE(solidAt(x, y, z)) << x << "," << z;
        }
    }
    EXPECT_FALSE(solidAt((k_niche_x0 + k_niche_x1) / 2.0, y, (k_niche_z0 + k_niche_z1) / 2.0));
}

// The mouth is a passage, not a sill or a slope: walking forward from the armory's ground floor
// carries every suit through the north wall into the tunnel.
TEST(TutorialMapPhysicsTest, EverySuitWalksFromTheArmoryIntoTheTunnel) {
    for (suit::SuitType suit : k_suits) {
        course_dims::Maneuver m;
        m.suit = suit;
        m.feet_x_mm = toMm(k_tunnel_x);
        m.feet_y_mm = toMm(-25.0);
        m.feet_z_mm = toMm(k_lowland_z + 0.5);
        m.yaw = yawToQuantum(std::numbers::pi / 2);
        m.max_ticks = 600;
        std::vector<course_dims::Sample> const samples = course_dims::runScripted(
            tutorialMap(), m, [&](std::int32_t, course_dims::Sample const&) {
                PlayerInputState in;
                in.controls.view_yaw = m.yaw;
                in.controls.move_forward = true;
                return in;
            });
        EXPECT_TRUE(std::any_of(
            samples.begin(), samples.end(),
            [](course_dims::Sample const& s) { return s.grounded && s.y_mm >= toMm(-10.0); }))
            << static_cast<int>(suit) << " end " << samples.back().x_mm << ","
            << samples.back().y_mm << "," << samples.back().z_mm << " g" << samples.back().grounded
            << " n" << samples.size();
    }
}

TEST(TutorialMapArmoryTest, TheRoofCoversTheSite) {
    for (double x = -268.0; x <= k_sw_x1 - 2.0; x += 4.0) {
        for (double y = -238.0; y <= k_sw_y1 - 2.0; y += 4.0) {
            EXPECT_TRUE(solidAt(x, y, k_sw_roof_z - 0.5)) << x << "," << y;
        }
    }
}

// -- SW site carve ---------------------------------------------------------------------------

/// \brief Whether column x lies within the tunnel cavity's columns, a cell's margin included.
bool nearTunnelColumns(double x_m) { return std::abs(x_m - k_tunnel_x) < k_tunnel_half_w + 3.0; }

TEST(TutorialMapSwCarveTest, OneZSpanVoidCarvesTheSiteRectangleFromTheLowland) {
    GameMap const& map = tutorialMap();
    int found = 0;
    for (Region const& r : map.regions) {
        if (r.sign != RegionSign::k_void || r.extent != RegionExtent::k_z_span ||
            r.shape != RegionShape::k_polygon || r.point_count != 4) {
            continue;
        }
        double x0 = 1e18;
        double x1 = -1e18;
        double y0 = 1e18;
        double y1 = -1e18;
        for (std::uint32_t i = 0; i < r.point_count; ++i) {
            RegionPoint const& q = map.region_points[r.first_point + i];
            x0 = std::min(x0, q.x_mm);
            x1 = std::max(x1, q.x_mm);
            y0 = std::min(y0, q.y_mm);
            y1 = std::max(y1, q.y_mm);
        }
        if (std::abs(x0 + k_map_half_x * 1000.0) > 0.5 || std::abs(x1 - k_sw_x1 * 1000.0) > 0.5 ||
            std::abs(y0 + k_map_half_y * 1000.0) > 0.5 || std::abs(y1 - k_sw_y1 * 1000.0) > 0.5) {
            continue;
        }
        ++found;
        EXPECT_NEAR(r.z_min_mm, k_lowland_z * 1000.0, 0.5);
        EXPECT_GT(r.z_max_mm, r.z_min_mm);
    }
    EXPECT_EQ(found, 1);
}

/// \brief Inside-the-site columns within 2 m of the north line, outside the tunnel's columns.
std::vector<std::pair<double, double>> besideTheNorthWall() {
    std::vector<std::pair<double, double>> out;
    for (double x = -269.0; x <= k_sw_x1 - 0.5; x += 1.0) {
        if (nearTunnelColumns(x)) continue;
        for (double d : {0.01, 0.5, 1.0, 1.9}) out.emplace_back(x, k_sw_y1 - d);
    }
    return out;
}

/// \brief Inside-the-site columns within 2 m of the east line.
std::vector<std::pair<double, double>> besideTheEastWall() {
    std::vector<std::pair<double, double>> out;
    for (double y = -239.0; y <= k_sw_y1 - 0.5; y += 1.0) {
        for (double d : {0.01, 0.5, 1.0, 1.9}) out.emplace_back(k_sw_x1 - d, y);
    }
    return out;
}

/// \brief The column is solid 1 mm under the floor and open 1 mm above it at each of `columns`.
void expectTheFloorAt(std::vector<std::pair<double, double>> const& columns) {
    GameMap const& map = tutorialMap();
    for (auto const& [x, y] : columns) {
        EXPECT_TRUE(pointInSolidColumn(map, x * 1000.0 * mm, y * 1000.0 * mm,
                                       (k_lowland_z * 1000.0 - 1.0) * mm))
            << x << "," << y;
        EXPECT_FALSE(pointInSolidColumn(map, x * 1000.0 * mm, y * 1000.0 * mm,
                                        (k_lowland_z * 1000.0 + 1.0) * mm))
            << x << "," << y;
    }
}

TEST(TutorialMapSwCarveTest, TheFloorIsFlatLowlandUpToTheNorthWall) {
    expectTheFloorAt(besideTheNorthWall());
}

TEST(TutorialMapSwCarveTest, TheFloorIsFlatLowlandUpToTheEastWall) {
    expectTheFloorAt(besideTheEastWall());
}

/// \brief A point just outside a line paired with the point half a metre inside the wall box.
using OutsideAndWall = std::pair<std::pair<double, double>, std::pair<double, double>>;

/// \brief Just beyond a line the ground rises above the floor somewhere, and wherever it does
///   the ground there and the wall are solid at the step's mid-height: no air gap between them.
void expectNoGapOutside(std::vector<OutsideAndWall> const& pairs) {
    int risen = 0;
    for (auto const& [outside, wall] : pairs) {
        double const h = topLayer(tutorialMap(), outside.first, outside.second);
        if (h <= k_lowland_z + 0.01) continue;
        ++risen;
        double const mid = (k_lowland_z + h) / 2.0;
        EXPECT_TRUE(solidAt(wall.first, wall.second, mid))
            << wall.first << "," << wall.second << " z " << mid;
        EXPECT_TRUE(solidAt(outside.first, outside.second, mid))
            << outside.first << "," << outside.second << " z " << mid;
    }
    EXPECT_GT(risen, 0);
}

TEST(TutorialMapSwCarveTest, NoAirGapOpensOutsideTheNorthWall) {
    std::vector<OutsideAndWall> pairs;
    for (double x = -269.0; x <= k_sw_x1 - 0.5; x += 1.0) {
        if (nearTunnelColumns(x)) continue;
        pairs.push_back({{x, k_sw_y1 + 0.05}, {x, k_sw_y1 - 0.5}});
    }
    expectNoGapOutside(pairs);
}

TEST(TutorialMapSwCarveTest, NoAirGapOpensOutsideTheEastWall) {
    std::vector<OutsideAndWall> pairs;
    for (double y = -239.0; y <= k_sw_y1 - 0.5; y += 1.0) {
        pairs.push_back({{k_sw_x1 + 0.05, y}, {k_sw_x1 - 0.5, y}});
    }
    expectNoGapOutside(pairs);
}

/// \brief Walks `suit` forward from (x, y) on the hall floor along `yaw_rad`; the last sample.
course_dims::Sample walkIntoAWall(suit::SuitType suit, double x_m, double y_m, double yaw_rad) {
    course_dims::Maneuver m;
    m.suit = suit;
    m.feet_x_mm = toMm(x_m);
    m.feet_y_mm = toMm(y_m);
    m.feet_z_mm = toMm(k_lowland_z + 0.5);
    m.yaw = yawToQuantum(yaw_rad);
    m.max_ticks = 300;
    std::vector<course_dims::Sample> const samples =
        course_dims::runScripted(tutorialMap(), m, [&](std::int32_t, course_dims::Sample const&) {
            PlayerInputState in;
            in.controls.view_yaw = m.yaw;
            in.controls.move_forward = true;
            return in;
        });
    return samples.back();
}

/// \brief Grounded, or its feet within 2 cm of the floor.
bool onTheFloor(course_dims::Sample const& s) {
    return s.grounded || std::abs(s.z_mm - toMm(k_lowland_z)) <= 20;
}

// x = -98 lies where the ground outside the north wall rises above the floor, x = -50 where it
// does not; likewise y = -154 and y = -120 along the east wall.
TEST(TutorialMapPhysicsTest, EverySuitWalksIntoTheNorthWallOnTheFloorWhereverTheGroundOutsideLies) {
    for (suit::SuitType suit : k_suits) {
        course_dims::Sample const risen = walkIntoAWall(suit, -98.0, -25.0, std::numbers::pi / 2);
        course_dims::Sample const flat = walkIntoAWall(suit, -50.0, -25.0, std::numbers::pi / 2);
        EXPECT_TRUE(onTheFloor(risen)) << static_cast<int>(suit) << " z " << risen.z_mm;
        EXPECT_TRUE(onTheFloor(flat)) << static_cast<int>(suit) << " z " << flat.z_mm;
        EXPECT_NEAR(risen.y_mm, flat.y_mm, 10) << static_cast<int>(suit);
        EXPECT_LT(risen.y_mm, toMm(k_sw_y1));
    }
}

TEST(TutorialMapPhysicsTest, EverySuitWalksIntoTheEastWallOnTheFloorWhereverTheGroundOutsideLies) {
    for (suit::SuitType suit : k_suits) {
        course_dims::Sample const risen = walkIntoAWall(suit, -12.0, -154.0, 0.0);
        course_dims::Sample const flat = walkIntoAWall(suit, -12.0, -120.0, 0.0);
        EXPECT_TRUE(onTheFloor(risen)) << static_cast<int>(suit) << " z " << risen.z_mm;
        EXPECT_TRUE(onTheFloor(flat)) << static_cast<int>(suit) << " z " << flat.z_mm;
        EXPECT_NEAR(risen.x_mm, flat.x_mm, 10) << static_cast<int>(suit);
        EXPECT_LT(risen.x_mm, toMm(k_sw_x1));
    }
}

// -- The hall floor and belt along the north wall, where the outside ground's carve cuts the rise
// --

/// \brief The north wall's inner (hall-side) face, metres: the strip floors stand against it.
constexpr double k_north_inner_y = k_sw_y1 - 1.0;

double suitRadiusMm(suit::SuitType suit) {
    return suitCapsule(suit).radiusMm().numerical_value_in(mm);
}

/// \brief Where a capsule of `suit` stopped by the inner north wall has its feet, mm.
double northWallStopYMm(suit::SuitType suit) {
    return static_cast<double>(toMm(k_north_inner_y)) - suitRadiusMm(suit);
}

TEST(TutorialMapNorthWallTest, TheHallFloorBearsEverySuitLevelUpToTheInnerNorthWall) {
    constexpr double k_x_mm = -100'000.0;
    double const floor_mm = static_cast<double>(toMm(k_lowland_z));
    for (suit::SuitType suit : k_suits) {
        double const radius = suitRadiusMm(suit);
        for (double y = -23'000.0; y <= northWallStopYMm(suit) + 1e-6; y += 100.0) {
            BearingFace const face = bearingFace(
                tutorialMap(), FootprintDisc{k_x_mm * mm, y * mm, radius * mm}, floor_mm * mm);
            ASSERT_TRUE(face.found) << y;
            EXPECT_NEAR(face.height_mm.numerical_value_in(mm), floor_mm, 1.0)
                << static_cast<int>(suit) << " y " << y;
            EXPECT_GE(face.normal_z, 0.999) << static_cast<int>(suit) << " y " << y;
        }
    }
}

TEST(TutorialMapNorthWallTest, TheTopLayerOnTheBeltOutsideTheNorthWallLeansLittle) {
    GameMap const& map = tutorialMap();
    auto const top = static_cast<std::uint32_t>(map.layers.size() - 1);
    for (double d = 0.1; d <= 2.0 + 1e-9; d += 0.1) {
        double const y = k_sw_y1 + d;
        LayerSurface const s = layerSurfaceAt(map, top, -100'000.0 * mm, toMm(y) * 1.0 * mm);
        EXPECT_GE(s.normal_z, 0.9) << "y " << y;
    }
}

TEST(TutorialMapNorthWallTest, EverySuitWalksOnTheFloorUpToTheInnerNorthWall) {
    for (suit::SuitType suit : k_suits) {
        course_dims::Sample const last = walkIntoAWall(suit, -100.0, -25.0, std::numbers::pi / 2);
        EXPECT_TRUE(onTheFloor(last)) << static_cast<int>(suit) << " z " << last.z_mm;
        EXPECT_NEAR(static_cast<double>(last.y_mm), northWallStopYMm(suit), 10.0)
            << static_cast<int>(suit);
    }
}

/// \brief Skis `suit` from feet (x, y) on the hall floor along `yaw_rad` for `run_ms`: forward
///   held throughout, ski and the attach key held from 300 ms on. Sample i is the state at i ticks.
std::vector<course_dims::Sample> skiAtTheNorthWall(suit::SuitType suit, double x_m, double y_m,
                                                   double yaw_rad, std::int64_t run_ms) {
    constexpr std::int64_t k_tick_ms = k_physics_tick_ns / 1'000'000;
    course_dims::Maneuver m;
    m.suit = suit;
    m.feet_x_mm = toMm(x_m);
    m.feet_y_mm = toMm(y_m);
    m.feet_z_mm = toMm(k_lowland_z);
    m.yaw = yawToQuantum(yaw_rad);
    m.max_ticks = static_cast<std::int32_t>(run_ms / k_tick_ms);
    return course_dims::runScripted(
        tutorialMap(), m, [&](std::int32_t t, course_dims::Sample const&) {
            PlayerInputState in;
            in.controls.view_yaw = m.yaw;
            in.controls.move_forward = true;
            bool const late = static_cast<std::int64_t>(t) * k_tick_ms >= 300;
            in.controls.ski_held = late;
            in.controls.attach_held = late;
            return in;
        });
}

/// \brief The sample at `ms` into the run (fails when the run is shorter).
course_dims::Sample sampleAtMs(std::vector<course_dims::Sample> const& run, std::int64_t ms) {
    auto const i = static_cast<std::size_t>(ms / (k_physics_tick_ns / 1'000'000));
    EXPECT_LT(i, run.size());
    return i < run.size() ? run[i] : course_dims::Sample{};
}

TEST(TutorialMapNorthWallTest, EverySuitSkiingStraightIntoTheInnerNorthWallStopsAtItsFace) {
    for (suit::SuitType suit : k_suits) {
        std::vector<course_dims::Sample> const run =
            skiAtTheNorthWall(suit, -100.0, -30.0, std::numbers::pi / 2, 5000);
        EXPECT_NEAR(static_cast<double>(sampleAtMs(run, 4000).y_mm), northWallStopYMm(suit), 10.0)
            << static_cast<int>(suit);
    }
}

TEST(TutorialMapNorthWallTest, EverySuitSkiingDiagonallyIntoTheInnerNorthWallRunsAlongItsFace) {
    for (suit::SuitType suit : k_suits) {
        std::vector<course_dims::Sample> const run =
            skiAtTheNorthWall(suit, -120.0, -26.0, std::numbers::pi / 6, 6000);
        course_dims::Sample const at4 = sampleAtMs(run, 4000);
        EXPECT_NEAR(static_cast<double>(at4.y_mm), northWallStopYMm(suit), 10.0)
            << static_cast<int>(suit);
        EXPECT_GE(at4.vx_mm_s, 7000) << static_cast<int>(suit);
        // No lock onto a phantom face south of the wall.
        for (std::size_t i = 0; i < run.size(); ++i) {
            if (!run[i].ski_locked) continue;
            EXPECT_GE(static_cast<double>(run[i].y_mm), northWallStopYMm(suit) - 100.0)
                << static_cast<int>(suit) << " at " << i * (k_physics_tick_ns / 1'000'000)
                << " ms, z " << run[i].z_mm;
        }
    }
}

/// \brief The armory's strip floors: boxes against the north wall's inner face whose top is a
/// floor top, ordered east to west.
std::vector<StructurePrimitive> stripFloors() {
    std::vector<StructurePrimitive> out;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_box) continue;
        double const top = (st.center_z_mm + st.half_z_mm) / 1000.0;
        double const max_y = (st.center_y_mm + st.half_y_mm) / 1000.0;
        double const cx = st.center_x_mm / 1000.0;
        bool const is_top = std::any_of(k_floor_tops.begin(), k_floor_tops.end(),
                                        [&](double t) { return std::abs(t - top) < k_quantum; });
        if (is_top && std::abs(max_y - (k_sw_y1 - 1.0)) < k_quantum && cx < k_sw_x1 &&
            cx > -270.0) {
            out.push_back(st);
        }
    }
    std::sort(out.begin(), out.end(),
              [](auto const& a, auto const& b) { return a.center_x_mm > b.center_x_mm; });
    return out;
}

/// \brief The strip floor whose top is `top`; fails the test when there is none.
StructurePrimitive stripFloorAt(double top) {
    for (StructurePrimitive const& st : stripFloors()) {
        if (std::abs((st.center_z_mm + st.half_z_mm) / 1000.0 - top) < k_quantum) return st;
    }
    ADD_FAILURE() << "no strip floor at " << top;
    return {};
}

TEST(TutorialMapArmoryTest, FourStripFloorsStepDownWestwardAlongTheNorthWall) {
    std::vector<StructurePrimitive> const floors = stripFloors();
    ASSERT_EQ(floors.size(), 4u);
    double const hall_x0 = -269.0;
    double const hall_x1 = k_sw_x1 - 1.0;
    double const quarter = (hall_x1 - hall_x0) / 4.0;
    for (std::size_t q = 0; q < floors.size(); ++q) {
        StructurePrimitive const& f = floors[q];
        double const qd = static_cast<double>(q);
        EXPECT_NEAR((f.center_x_mm + f.half_x_mm) / 1000.0, hall_x1 - quarter * qd, k_quantum) << q;
        EXPECT_NEAR((f.center_x_mm - f.half_x_mm) / 1000.0, hall_x1 - quarter * (qd + 1.0),
                    k_quantum)
            << q;
        EXPECT_NEAR(2.0 * f.half_y_mm / 1000.0, 5.0, k_quantum) << q;
        EXPECT_EQ(f.center_y_mm, floors[0].center_y_mm) << q;
        if (q > 0) EXPECT_LT(f.center_z_mm, floors[q - 1].center_z_mm) << q;
    }
    StructurePrimitive const& west = floors.back();
    EXPECT_LT((west.center_x_mm - west.half_x_mm) / 1000.0, k_tunnel_x);
    EXPECT_GT((west.center_x_mm + west.half_x_mm) / 1000.0, k_tunnel_x);
    double const south = (floors[0].center_y_mm - floors[0].half_y_mm) / 1000.0;
    for (double top : k_floor_tops) {
        for (double x = -260.0; x < hall_x1; x += 20.0) {
            EXPECT_FALSE(solidAt(x, south - 2.0, top - 0.5)) << top << " x=" << x;
        }
    }
}

// -- Leaky pipe ------------------------------------------------------------------------------

constexpr std::array<double, 3> k_pipe_a = {70.0, -12.0, 39.0};
constexpr std::array<double, 3> k_pipe_b = {-5.0, -22.5, 32.0};
constexpr double k_pipe_r = 3.0;
constexpr std::size_t k_pipe_segments = 15;
/// \brief The pipe segment just past the hole, whose start the catch ramp meets.
constexpr std::size_t k_pipe_catch_segment = 9;

/// \brief The arcs whose axis midpoint lies within 1 m (plan) of the A-B segment and projects onto
///   it (not past either end), ordered from A.
std::vector<StructurePrimitive> pipeArcs() {
    double const ex = k_pipe_b[0] - k_pipe_a[0];
    double const ey = k_pipe_b[1] - k_pipe_a[1];
    double const len2 = ex * ex + ey * ey;
    std::vector<std::pair<double, StructurePrimitive>> found;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_arc) continue;
        double const x = st.center_x_mm / 1000.0;
        double const y = st.center_y_mm / 1000.0;
        double const t = ((x - k_pipe_a[0]) * ex + (y - k_pipe_a[1]) * ey) / len2;
        if (t < 0.0 || t > 1.0) continue;
        if (std::hypot(x - (k_pipe_a[0] + t * ex), y - (k_pipe_a[1] + t * ey)) <= 1.0) {
            found.emplace_back(t, st);
        }
    }
    std::sort(found.begin(), found.end(),
              [](auto const& a, auto const& b) { return a.first < b.first; });
    std::vector<StructurePrimitive> arcs;
    for (auto const& f : found) arcs.push_back(f.second);
    return arcs;
}

/// \brief The open quarter's centre angle of `arc`, degrees in [0, 360), 0 below the axis.
double openCentreDeg(StructurePrimitive const& arc) {
    double const deg =
        (arc.sweep_start_rad + arc.sweep_rad + (2.0 * std::numbers::pi - arc.sweep_rad) / 2.0) *
        180.0 / std::numbers::pi;
    return std::fmod(std::fmod(deg, 360.0) + 360.0, 360.0);
}

TEST(TutorialMapArmoryTest, FifteenPipeSegmentsLieInOrderOnTheLineWithEqualSpacing) {
    std::vector<StructurePrimitive> const arcs = pipeArcs();
    ASSERT_EQ(arcs.size(), k_pipe_segments);
    double const plan_len = std::hypot(k_pipe_b[0] - k_pipe_a[0], k_pipe_b[1] - k_pipe_a[1]);
    for (std::size_t i = 0; i < arcs.size(); ++i) {
        double const t = (static_cast<double>(i) + 0.5) / static_cast<double>(k_pipe_segments);
        for (std::size_t c = 0; c < 3; ++c) {
            double const want = k_pipe_a[c] + t * (k_pipe_b[c] - k_pipe_a[c]);
            double const got = c == 0   ? arcs[i].center_x_mm
                               : c == 1 ? arcs[i].center_y_mm
                                        : arcs[i].center_z_mm;
            EXPECT_NEAR(got / 1000.0, want, 0.01) << "segment " << i << " axis " << c;
        }
        if (i > 0) {
            double const step = std::hypot(arcs[i].center_x_mm - arcs[i - 1].center_x_mm,
                                           arcs[i].center_y_mm - arcs[i - 1].center_y_mm);
            EXPECT_NEAR(step / 1000.0, plan_len / static_cast<double>(k_pipe_segments), 0.01) << i;
        }
    }
}

TEST(TutorialMapArmoryTest, EveryPipeSegmentIsAThreeQuarterPipeWithItsGapOnTheClock) {
    std::vector<StructurePrimitive> const arcs = pipeArcs();
    ASSERT_EQ(arcs.size(), k_pipe_segments);
    for (std::size_t i = 0; i < arcs.size(); ++i) {
        EXPECT_NEAR(arcs[i].sweep_rad * 180.0 / std::numbers::pi, 270.0, 1e-3) << i;
        EXPECT_TRUE(arcs[i].arc_concave) << i;
        double const centre = openCentreDeg(arcs[i]);
        double const off = std::fmod(centre + 1e-3, 30.0);
        EXPECT_LT(off, 2e-3) << "segment " << i << " gap at " << centre;
    }
    EXPECT_NEAR(openCentreDeg(arcs[0]), 180.0, 1e-3) << "segment 0's gap is at 12 o'clock";
}

TEST(TutorialMapArmoryTest, ThePipeRidesFromTheRoofTopToTheTopFloor) {
    std::vector<StructurePrimitive> const arcs = pipeArcs();
    ASSERT_EQ(arcs.size(), k_pipe_segments);
    double const dz = (arcs[1].center_z_mm - arcs[0].center_z_mm) / 1000.0;
    double const mouth_axis_z = arcs.front().center_z_mm / 1000.0 - dz / 2.0;
    double const end_axis_z = arcs.back().center_z_mm / 1000.0 + dz / 2.0;
    EXPECT_NEAR(arcs.front().radius_mm / 1000.0, k_pipe_r, 1e-3);
    EXPECT_NEAR(mouth_axis_z - arcs.front().radius_mm / 1000.0, k_top_z, 0.05);
    EXPECT_NEAR(end_axis_z - arcs.back().radius_mm / 1000.0, k_floor_tops.back(), 0.05);
}

/// \brief The pipe's end point (the axis one half step past the last segment's centre), metres.
std::array<double, 3> pipeEnd(std::vector<StructurePrimitive> const& arcs) {
    std::array<double, 3> end{};
    StructurePrimitive const& a = arcs[arcs.size() - 2];
    StructurePrimitive const& b = arcs.back();
    end[0] = (b.center_x_mm + (b.center_x_mm - a.center_x_mm) / 2.0) / 1000.0;
    end[1] = (b.center_y_mm + (b.center_y_mm - a.center_y_mm) / 2.0) / 1000.0;
    end[2] = (b.center_z_mm + (b.center_z_mm - a.center_z_mm) / 2.0) / 1000.0;
    return end;
}

TEST(TutorialMapArmoryTest, ThePipeEndsOverTheTopFloorFlushWithItsTop) {
    std::vector<StructurePrimitive> const arcs = pipeArcs();
    ASSERT_EQ(arcs.size(), k_pipe_segments);
    StructurePrimitive const top = stripFloorAt(k_floor_tops.back());
    std::array<double, 3> const end = pipeEnd(arcs);
    // The end may sit on the floor's east edge (the wall's inner face); boundary included.
    EXPECT_GE(end[0] * 1000.0, top.center_x_mm - top.half_x_mm - 1.0);
    EXPECT_LE(end[0] * 1000.0, top.center_x_mm + top.half_x_mm + 1.0);
    EXPECT_GT(end[1] * 1000.0, top.center_y_mm - top.half_y_mm);
    EXPECT_LT(end[1] * 1000.0, top.center_y_mm + top.half_y_mm);
    EXPECT_NEAR(end[2] - arcs.back().radius_mm / 1000.0, (top.center_z_mm + top.half_z_mm) / 1000.0,
                0.001);
}

// A light rider coming down the pipe's last 5 m and walking on leaves it onto the top floor and
// reaches the top_floor zone.
TEST(TutorialMapPhysicsTest, ALightRiderLeavingThePipeLandsInTheTopFloorZone) {
    std::vector<StructurePrimitive> const arcs = pipeArcs();
    ASSERT_EQ(arcs.size(), k_pipe_segments);
    std::array<double, 3> const end = pipeEnd(arcs);
    double const dx = k_pipe_b[0] - k_pipe_a[0];
    double const dy = k_pipe_b[1] - k_pipe_a[1];
    double const dz = k_pipe_b[2] - k_pipe_a[2];
    double const len = std::sqrt(dx * dx + dy * dy + dz * dz);
    double const r = arcs.back().radius_mm / 1000.0;
    course_dims::Maneuver m;
    m.suit = suit::SuitType::k_light;
    m.feet_x_mm = toMm(end[0] - 5.0 * dx / len);
    m.feet_y_mm = toMm(end[1] - 5.0 * dy / len);
    m.feet_z_mm = toMm(end[2] - 5.0 * dz / len - r + 0.3);
    m.yaw = yawToQuantum(std::atan2(dy, dx));
    m.airborne = true;
    constexpr double k_speed_mm_s = 8000.0;
    m.start_vx_mm_s = std::llround(k_speed_mm_s * dx / len);
    m.start_vy_mm_s = std::llround(k_speed_mm_s * dy / len);
    m.start_vz_mm_s = std::llround(k_speed_mm_s * dz / len);
    m.max_ticks = 600;
    std::vector<course_dims::Sample> const samples =
        course_dims::runScripted(tutorialMap(), m, [&](std::int32_t, course_dims::Sample const&) {
            PlayerInputState in;
            in.controls.view_yaw = m.yaw;
            in.controls.move_forward = true;
            return in;
        });
    ASSERT_FALSE(samples.empty());
    MapZone const& zone = zoneNamed("top_floor");
    EXPECT_TRUE(std::any_of(samples.begin(), samples.end(),
                            [&](course_dims::Sample const& s) {
                                return s.grounded && mapZoneContains(tutorialMap(), zone,
                                                                     static_cast<double>(s.x_mm),
                                                                     static_cast<double>(s.y_mm),
                                                                     static_cast<double>(s.z_mm));
                            }))
        << "end " << samples.back().x_mm << "," << samples.back().y_mm << "," << samples.back().z_mm
        << " n" << samples.size();
}

/// \brief The fraction of the pipe's plan length from A at which (x_mm, y_mm) projects.
double pipeT(std::int64_t x_mm, std::int64_t y_mm) {
    double const ex = k_pipe_b[0] - k_pipe_a[0];
    double const ey = k_pipe_b[1] - k_pipe_a[1];
    return ((static_cast<double>(x_mm) / 1000.0 - k_pipe_a[0]) * ex +
            (static_cast<double>(y_mm) / 1000.0 - k_pipe_a[1]) * ey) /
           (ex * ex + ey * ey);
}

/// \brief The pipe axis z at plan fraction t, metres.
double pipeAxisZ(double t) { return k_pipe_a[2] + t * (k_pipe_b[2] - k_pipe_a[2]); }

TEST(TutorialMapArmoryTest, SegmentsSevenAndEightAreOpenAtTheBottom) {
    std::vector<StructurePrimitive> const arcs = pipeArcs();
    ASSERT_EQ(arcs.size(), k_pipe_segments);
    for (std::size_t i : {7U, 8U}) {
        double const centre = openCentreDeg(arcs[i]);
        // 0 degrees is straight below the axis: 6 o'clock.
        EXPECT_LT(std::min(centre, 360.0 - centre), 1e-3)
            << "segment " << i << " gap at " << centre;
    }
}

TEST(TutorialMapArmoryTest, ThePipeHoleZoneHoldsTheFloorOfTheOpenSegments) {
    std::vector<StructurePrimitive> const arcs = pipeArcs();
    ASSERT_EQ(arcs.size(), k_pipe_segments);
    ASSERT_EQ(std::count_if(tutorialMap().zones.begin(), tutorialMap().zones.end(),
                            [](MapZone const& z) { return z.name == "pipe_hole"; }),
              1);
    MapZone const& zone = zoneNamed("pipe_hole");
    EXPECT_EQ(zone.kind, MapZoneKind::k_course);
    EXPECT_TRUE(zone.z_span.has_value());
    for (std::size_t i : {7U, 8U}) {
        double const floor_z = arcs[i].center_z_mm / 1000.0 - k_pipe_r + 0.5;
        EXPECT_TRUE(mapZoneContains(tutorialMap(), zone, static_cast<double>(arcs[i].center_x_mm),
                                    static_cast<double>(arcs[i].center_y_mm), floor_z * 1000.0))
            << "segment " << i;
    }
}

TEST(TutorialMapArmoryTest, TheCoursesPipeHoleZoneHoldsTheFloorOfTheFirstSegment) {
    std::vector<StructurePrimitive> const arcs = pipeArcs();
    ASSERT_EQ(arcs.size(), k_pipe_segments);
    tutorial::CourseMap const course = tutorial::resolveCourseMap(tutorialMap());
    ASSERT_LT(course.pipe_hole_zone, tutorialMap().zones.size());
    MapZone const& zone = tutorialMap().zones[course.pipe_hole_zone];
    EXPECT_EQ(zone.name, tutorial::k_pipe_hole_zone_name);
    double const floor_z = arcs[0].center_z_mm / 1000.0 - k_pipe_r + 0.5;
    EXPECT_TRUE(mapZoneContains(tutorialMap(), zone, static_cast<double>(arcs[0].center_x_mm),
                                static_cast<double>(arcs[0].center_y_mm), floor_z * 1000.0));
}

/// \brief A rider of `suit` placed on the pipe floor at plan fraction `t0`, moving along the axis
///   at `speed_mm_s`, holding forward and ski; when `dash_at` is set, it dashes (forward + jet +
///   the dash intent, no ski) on the first tick its feet reach plan fraction *dash_at.
std::vector<course_dims::Sample> ridePipe(suit::SuitType suit, double t0, double speed_mm_s,
                                          std::optional<double> dash_at) {
    double const dx = k_pipe_b[0] - k_pipe_a[0];
    double const dy = k_pipe_b[1] - k_pipe_a[1];
    double const dz = k_pipe_b[2] - k_pipe_a[2];
    double const len = std::sqrt(dx * dx + dy * dy + dz * dz);
    course_dims::Maneuver m;
    m.suit = suit;
    m.feet_x_mm = toMm(k_pipe_a[0] + t0 * dx);
    m.feet_y_mm = toMm(k_pipe_a[1] + t0 * dy);
    m.feet_z_mm = toMm(pipeAxisZ(t0) - k_pipe_r + 0.3);
    m.yaw = yawToQuantum(std::atan2(dy, dx));
    m.airborne = true;
    m.start_vx_mm_s = std::llround(speed_mm_s * dx / len);
    m.start_vy_mm_s = std::llround(speed_mm_s * dy / len);
    m.start_vz_mm_s = std::llround(speed_mm_s * dz / len);
    m.max_ticks = 1000;
    bool dashed = false;
    return course_dims::runScripted(
        tutorialMap(), m, [&](std::int32_t, course_dims::Sample const& last) {
            PlayerInputState in;
            in.controls.view_yaw = m.yaw;
            in.controls.move_forward = true;
            in.controls.ski_held = true;
            if (dash_at.has_value() && !dashed && pipeT(last.x_mm, last.y_mm) >= *dash_at) {
                dashed = true;
                in.controls.ski_held = false;
                in.controls.jet_held = true;
                in.intents.dash_pressed = true;
            }
            return in;
        });
}

// A rider of every suit dashes (forward + jet + the dash intent) as its feet enter segment 7 and
// lands on the pipe floor past segment 8 (the hole spans segments 7 and 8). The rider starts at
// segment 5 with the speed the same suit reaches entering segment 4 when it starts at the mouth
// with a push and holds forward and ski (the pipe floor is closed up to the hole).
TEST(TutorialMapPhysicsTest, EverySuitDashesAcrossThePipeHole) {
    double const seg = 1.0 / static_cast<double>(k_pipe_segments);
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        std::vector<course_dims::Sample> const lead = ridePipe(s, 0.5 * seg, 3000.0, std::nullopt);
        auto const at4 = std::find_if(lead.begin(), lead.end(), [&](course_dims::Sample const& x) {
            return pipeT(x.x_mm, x.y_mm) >= 4.0 * seg;
        });
        ASSERT_NE(at4, lead.end()) << "suit " << static_cast<int>(s) << " never reached segment 4";
        double const speed = std::hypot(at4->vx_mm_s, at4->vy_mm_s, at4->vz_mm_s);
        std::vector<course_dims::Sample> const samples = ridePipe(s, 5.0 * seg, speed, 7.0 * seg);
        ASSERT_FALSE(samples.empty());
        bool const crossed =
            std::any_of(samples.begin(), samples.end(), [&](course_dims::Sample const& x) {
                double const t = pipeT(x.x_mm, x.y_mm);
                return x.grounded && t >= 9.0 * seg && t <= 1.0 &&
                       static_cast<double>(x.z_mm) / 1000.0 > pipeAxisZ(t) - k_pipe_r - 0.5;
            });
        course_dims::Sample const& end = samples.back();
        EXPECT_TRUE(crossed) << "suit " << static_cast<int>(s) << " start speed " << speed
                             << " mm/s; end t=" << pipeT(end.x_mm, end.y_mm) << " z=" << end.z_mm
                             << " axis z=" << pipeAxisZ(pipeT(end.x_mm, end.y_mm)) * 1000.0;
    }
}

/// \brief The speed `suit` has entering segment 4 when it starts at the mouth with a push and
///   holds forward and ski (as EverySuitDashesAcrossThePipeHole measures it), mm/s; 0 if never.
double pipeEntrySpeed(suit::SuitType suit) {
    double const seg = 1.0 / static_cast<double>(k_pipe_segments);
    std::vector<course_dims::Sample> const lead = ridePipe(suit, 0.5 * seg, 3000.0, std::nullopt);
    auto const at4 = std::find_if(lead.begin(), lead.end(), [&](course_dims::Sample const& x) {
        return pipeT(x.x_mm, x.y_mm) >= 4.0 * seg;
    });
    return at4 == lead.end() ? 0.0 : std::hypot(at4->vx_mm_s, at4->vy_mm_s, at4->vz_mm_s);
}

/// \brief Whether some sample stands on the pipe floor (grounded, not below it) at plan fraction
///   >= t_min.
bool groundedInPipeFrom(std::vector<course_dims::Sample> const& samples, double t_min) {
    return std::any_of(samples.begin(), samples.end(), [&](course_dims::Sample const& x) {
        double const t = pipeT(x.x_mm, x.y_mm);
        return x.grounded && t >= t_min && t <= 1.0 &&
               static_cast<double>(x.z_mm) / 1000.0 > pipeAxisZ(t) - k_pipe_r - 0.5;
    });
}

// The lesson needs the dash: a light rider at the same entry speed that only holds forward and ski
// drops into the hole and never stands on segment 10's floor.
TEST(TutorialMapPhysicsTest, ALightRiderWithoutADashFallsIntoThePipeHole) {
    double const seg = 1.0 / static_cast<double>(k_pipe_segments);
    double const speed = pipeEntrySpeed(suit::SuitType::k_light);
    ASSERT_GT(speed, 0.0) << "test setup: the light rider never reached segment 4";
    std::vector<course_dims::Sample> const samples =
        ridePipe(suit::SuitType::k_light, 5.0 * seg, speed, std::nullopt);
    ASSERT_TRUE(std::any_of(samples.begin(), samples.end(), [&](course_dims::Sample const& x) {
        return pipeT(x.x_mm, x.y_mm) >= 7.0 * seg;
    })) << "test setup: the rider must reach the hole";
    EXPECT_FALSE(groundedInPipeFrom(samples, 10.0 * seg));
}

// From the mouth with a push, holding forward and ski and never dashing, a rider of every suit
// first leaves the pipe floor (drops below it) at or past the hole's first segment: the hole is the
// first floor opening.
TEST(TutorialMapPhysicsTest, EverySuitRidingFromTheMouthFirstLeavesThePipeAtTheHole) {
    double const seg = 1.0 / static_cast<double>(k_pipe_segments);
    for (suit::SuitType const s : k_suits) {
        std::vector<course_dims::Sample> const samples =
            ridePipe(s, 0.5 * seg, 3000.0, std::nullopt);
        auto const out =
            std::find_if(samples.begin(), samples.end(), [&](course_dims::Sample const& x) {
                double const t = pipeT(x.x_mm, x.y_mm);
                return t >= 0.0 && t <= 1.0 &&
                       static_cast<double>(x.z_mm) / 1000.0 < pipeAxisZ(t) - k_pipe_r - 0.5;
            });
        ASSERT_NE(out, samples.end()) << "suit " << static_cast<int>(s) << " never left the pipe";
        EXPECT_GE(pipeT(out->x_mm, out->y_mm), 7.0 * seg) << "suit " << static_cast<int>(s);
    }
}

// The ski-around route: a light rider entering segment 7 high on the left wall (9 o'clock, looking
// along travel) with the pipe's entry speed, holding forward and ski, passes the 8/9 joint;
// steering back toward the axis from segment 10 on (left-side gaps follow), it stands in the
// top_floor zone.
TEST(TutorialMapPhysicsTest, ALightRiderSkiingAroundTheHoleOnTheLeftWallReachesTheTopFloor) {
    double const seg = 1.0 / static_cast<double>(k_pipe_segments);
    double const speed = pipeEntrySpeed(suit::SuitType::k_light);
    ASSERT_GT(speed, 0.0);
    double const dx = k_pipe_b[0] - k_pipe_a[0];
    double const dy = k_pipe_b[1] - k_pipe_a[1];
    double const dz = k_pipe_b[2] - k_pipe_a[2];
    double const plan = std::hypot(dx, dy);
    double const len = std::sqrt(dx * dx + dy * dy + dz * dz);
    double const lx = -dy / plan;  // left of travel
    double const ly = dx / plan;
    double const t0 = 7.0 * seg + 0.01;
    double const off = k_pipe_r - 0.6;
    course_dims::Maneuver m;
    m.suit = suit::SuitType::k_light;
    m.feet_x_mm = toMm(k_pipe_a[0] + t0 * dx + off * lx);
    m.feet_y_mm = toMm(k_pipe_a[1] + t0 * dy + off * ly);
    m.feet_z_mm = toMm(pipeAxisZ(t0) - 0.5);
    m.yaw = yawToQuantum(std::atan2(dy, dx));
    m.airborne = true;
    m.start_vx_mm_s = std::llround(speed * dx / len);
    m.start_vy_mm_s = std::llround(speed * dy / len);
    m.start_vz_mm_s = std::llround(speed * dz / len);
    m.max_ticks = 1000;
    std::vector<course_dims::Sample> const samples =
        course_dims::runScripted(tutorialMap(), m, [&](std::int32_t, course_dims::Sample const& x) {
            PlayerInputState in;
            in.controls.view_yaw = m.yaw;
            in.controls.move_forward = true;
            in.controls.ski_held = true;
            double const t = pipeT(x.x_mm, x.y_mm);
            double const lat =
                (static_cast<double>(x.x_mm) / 1000.0 - (k_pipe_a[0] + t * dx)) * lx +
                (static_cast<double>(x.y_mm) / 1000.0 - (k_pipe_a[1] + t * dy)) * ly;
            // Past the catch segment the rider steers back toward the axis (right of travel).
            in.controls.move_right = t >= 10.0 * seg && lat > 0.3;
            return in;
        });
    ASSERT_FALSE(samples.empty());
    EXPECT_TRUE(groundedInPipeFrom(samples, 10.0 * seg)) << "stopped at the 8/9 joint";
    MapZone const& zone = zoneNamed("top_floor");
    course_dims::Sample const& end = samples.back();
    EXPECT_TRUE(std::any_of(samples.begin(), samples.end(),
                            [&](course_dims::Sample const& s) {
                                return s.grounded && mapZoneContains(tutorialMap(), zone,
                                                                     static_cast<double>(s.x_mm),
                                                                     static_cast<double>(s.y_mm),
                                                                     static_cast<double>(s.z_mm));
                            }))
        << "end t=" << pipeT(end.x_mm, end.y_mm) << " z=" << end.z_mm
        << " axis z=" << pipeAxisZ(pipeT(end.x_mm, end.y_mm)) * 1000.0;
}

// The catch segment past the hole does not stop a rider: from its start, every suit holding
// forward and ski reaches segment 10's floor.
TEST(TutorialMapPhysicsTest, EverySuitRidesFromTheCatchSegmentIntoSegmentTen) {
    double const seg = 1.0 / static_cast<double>(k_pipe_segments);
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        double const speed = pipeEntrySpeed(s);
        ASSERT_GT(speed, 0.0) << "suit " << static_cast<int>(s);
        std::vector<course_dims::Sample> const samples = ridePipe(
            s, (static_cast<double>(k_pipe_catch_segment) + 0.05) * seg, speed, std::nullopt);
        ASSERT_FALSE(samples.empty());
        EXPECT_TRUE(groundedInPipeFrom(samples, 10.0 * seg)) << "suit " << static_cast<int>(s);
    }
}

TEST(TutorialMapArmoryTest, ThePipeStaysClearOfTheTwoDSlice) {
    for (StructurePrimitive const& arc : pipeArcs()) {
        double const half = arc.length_mm / 2.0;
        double const outer = arc.radius_mm + arc.thickness_mm;
        for (double sign : {-1.0, 1.0}) {
            // Local +y runs along travel; yaw is the heading minus 90 degrees.
            double const heading = arc.yaw_rad + std::numbers::pi / 2.0;
            double const end_y = arc.center_y_mm + sign * half * std::sin(heading);
            EXPECT_GE(std::abs(end_y) - outer, 500.0) << arc.center_x_mm;
        }
    }
}

// -- Booths ----------------------------------------------------------------------------------

/// \brief The floor top a booth for a weapon of category `c` stands on, metres.
double boothFloor(weapon::WeaponCategoryType c) {
    switch (c) {
        case weapon::WeaponCategoryType::k_side_arm:
            return k_floor_tops[3];
        case weapon::WeaponCategoryType::k_small:
            return k_floor_tops[2];
        case weapon::WeaponCategoryType::k_medium:
            return k_floor_tops[1];
        case weapon::WeaponCategoryType::k_large:
            return k_floor_tops[0];
        default:
            return k_lowland_z;
    }
}

/// \brief How many zones of the tutorial map are named `name`.
long zoneCount(std::string_view name) {
    return std::count_if(tutorialMap().zones.begin(), tutorialMap().zones.end(),
                         [&](MapZone const& z) { return z.name == name; });
}

/// \brief Whether `zone`'s plan footprint lies inside the strip floor whose top is `top`.
bool footprintOnFloor(MapZone const& zone, double top) {
    StructurePrimitive const f = stripFloorAt(top);
    RegionAabbMm const a = planShapeAabbMm(zone.footprint, tutorialMap().region_points);
    return a.min_x_mm >= f.center_x_mm - f.half_x_mm && a.max_x_mm <= f.center_x_mm + f.half_x_mm &&
           a.min_y_mm >= f.center_y_mm - f.half_y_mm && a.max_y_mm <= f.center_y_mm + f.half_y_mm;
}

TEST(TutorialMapArmoryTest, EveryWeaponHasOneBoothOnItsCategorysFloor) {
    for (auto i = std::uint8_t{1}; i < static_cast<std::uint8_t>(weapon::WeaponType::k_count);
         ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (w == weapon::WeaponType::k_flag_throw) continue;
        std::string const name = "booth_" + std::string(weapon::name(w));
        ASSERT_EQ(zoneCount(name), 1) << name;
        MapZone const& zone = zoneNamed(name);
        EXPECT_EQ(zone.kind, MapZoneKind::k_course) << name;
        ASSERT_TRUE(zone.z_span.has_value()) << name;
        if (w == weapon::WeaponType::k_ball_launcher) {
            EXPECT_GT(zone.z_span->min_mm / 1000.0, k_floor_tops.back()) << "the niche's floor";
            continue;
        }
        double const tol = boothFloor(weapon::category(w)) == k_lowland_z ? 0.1 : k_quantum;
        EXPECT_NEAR(zone.z_span->min_mm / 1000.0, boothFloor(weapon::category(w)), tol) << name;
        if (boothFloor(weapon::category(w)) != k_lowland_z) {
            EXPECT_TRUE(footprintOnFloor(zone, boothFloor(weapon::category(w)))) << name;
        }
    }
}

TEST(TutorialMapArmoryTest, TheSuitBoothsStandOnTheirFloors) {
    std::vector<std::pair<std::string, double>> const suits = {
        {"booth_suit_light", k_floor_tops[2]},
        {"booth_suit_medium", k_floor_tops[1]},
        {"booth_suit_heavy", k_floor_tops[0]}};
    for (auto const& [name, top] : suits) {
        ASSERT_EQ(zoneCount(name), 1) << name;
        ASSERT_TRUE(zoneNamed(name).z_span.has_value()) << name;
        EXPECT_NEAR(zoneNamed(name).z_span->min_mm / 1000.0, top, k_quantum) << name;
        EXPECT_TRUE(footprintOnFloor(zoneNamed(name), top)) << name;
    }
}

/// \brief Every zone whose name starts with "booth_".
std::vector<MapZone const*> boothZones() {
    std::vector<MapZone const*> out;
    for (MapZone const& z : tutorialMap().zones) {
        if (z.name.starts_with("booth_")) out.push_back(&z);
    }
    return out;
}

TEST(TutorialMapArmoryTest, NoBoothHasAPadUnderItsFootprint) {
    std::vector<MapZone const*> const booths = boothZones();
    ASSERT_FALSE(booths.empty());
    for (MapZone const* z : booths) {
        ASSERT_TRUE(z->z_span.has_value()) << z->name;
        RegionAabbMm const a = planShapeAabbMm(z->footprint, tutorialMap().region_points);
        double const bottom = z->z_span->min_mm;
        for (double fx = 0.1; fx < 1.0; fx += 0.2) {
            for (double fy = 0.1; fy < 1.0; fy += 0.2) {
                double const x = a.min_x_mm + fx * (a.max_x_mm - a.min_x_mm);
                double const y = a.min_y_mm + fy * (a.max_y_mm - a.min_y_mm);
                for (double dz = 10.0; dz <= 200.0; dz += 10.0) {
                    EXPECT_FALSE(solidAt(x / 1000.0, y / 1000.0, (bottom + dz) / 1000.0))
                        << z->name << " at " << x << "," << y << " +" << dz << " mm";
                }
            }
        }
    }
}

// Booths on different floors stack in plan by design; footprints overlap only within one floor.
TEST(TutorialMapArmoryTest, NoTwoBoothFootprintsOnAFloorOverlap) {
    std::vector<MapZone const*> const booths = boothZones();
    for (MapZone const* z : booths) ASSERT_TRUE(z->z_span.has_value()) << z->name;
    for (std::size_t i = 0; i < booths.size(); ++i) {
        RegionAabbMm const a = planShapeAabbMm(booths[i]->footprint, tutorialMap().region_points);
        for (std::size_t j = i + 1; j < booths.size(); ++j) {
            if (booths[i]->z_span->max_mm <= booths[j]->z_span->min_mm ||
                booths[j]->z_span->max_mm <= booths[i]->z_span->min_mm) {
                continue;
            }
            RegionAabbMm const b =
                planShapeAabbMm(booths[j]->footprint, tutorialMap().region_points);
            bool const overlap = a.min_x_mm < b.max_x_mm && b.min_x_mm < a.max_x_mm &&
                                 a.min_y_mm < b.max_y_mm && b.min_y_mm < a.max_y_mm;
            EXPECT_FALSE(overlap) << booths[i]->name << " / " << booths[j]->name;
        }
    }
}

// -- Pipe mouth, top floor and its spawn ------------------------------------------------------

TEST(TutorialMapArmoryTest, ASpawnZoneIsLinkedToTheTopFloor) {
    auto const index =
        static_cast<std::int32_t>(&zoneNamed("top_floor") - tutorialMap().zones.data());
    EXPECT_TRUE(std::any_of(tutorialMap().spawn_zones.begin(), tutorialMap().spawn_zones.end(),
                            [&](SpawnZone const& s) { return s.zone_index == index; }));
}

// -- Tunnel, half pipe, crater shaft and spiral -------------------------------------------------

constexpr double k_tunnel_floor_z = k_lowland_z;
constexpr double k_tunnel_y0 = -18.0;
constexpr double k_tunnel_y1 = k_crater_y - k_crater_r;
constexpr double k_y_mid = (k_tunnel_y0 + k_tunnel_y1) / 2.0;
constexpr double k_half_pipe_r = 2.0;
constexpr double k_lane_dx = 3.0;
constexpr double k_ceiling_z = k_tunnel_floor_z + k_tunnel_h;
constexpr std::size_t k_platforms = 12;
constexpr double k_platform_w = 2.0;
constexpr double k_platform_rise = 10.0;
constexpr double k_platform_span_deg = 30.0;
constexpr double k_platform_step_deg = 40.0;
constexpr double k_spiral_start_deg = 280.0;

TEST(TutorialMapTunnelTest, TheTunnelIsOpenBetweenSolidSideWallsUnderAnEarthCeiling) {
    for (double y = -17.0; y <= 207.0; y += 2.0) {
        for (double dx : {0.0, 4.0, -4.0}) {
            EXPECT_FALSE(solidAt(k_tunnel_x + dx, y, 3.5)) << dx << "," << y;
        }
        for (double dx : {5.5, -5.5})
            EXPECT_TRUE(solidAt(k_tunnel_x + dx, y, 3.5)) << dx << "," << y;
        if (surface(k_tunnel_x, y) > k_ceiling_z + 2.0) {
            EXPECT_TRUE(solidAt(k_tunnel_x, y, k_ceiling_z + 0.5)) << y;
        }
    }
}

TEST(TutorialMapTunnelTest, TheTunnelFloorIsClosedAcrossItsWidth) {
    for (double y = -17.3; y <= 207.0; y += 2.0) {
        for (double x = k_tunnel_x - 4.9; x <= k_tunnel_x + 4.9; x += 0.35) {
            EXPECT_GE(surface(x, y, k_ceiling_z - 0.5), k_tunnel_floor_z - k_half_pipe_r - 0.4)
                << x << "," << y;
        }
    }
}

TEST(TutorialMapTunnelTest, TheGrooveRunsOnTheRightThenCrossesToTheLeft) {
    double const bottom = k_tunnel_floor_z - k_half_pipe_r;
    double const from = k_ceiling_z - 0.5;
    EXPECT_NEAR(surface(k_tunnel_x + k_lane_dx, 0.0, from), bottom, 0.1);
    EXPECT_NEAR(surface(k_tunnel_x - k_lane_dx, 0.0, from), k_tunnel_floor_z, k_quantum);
    EXPECT_NEAR(surface(k_tunnel_x - k_lane_dx, 150.0, from), bottom, 0.1);
    EXPECT_NEAR(surface(k_tunnel_x + k_lane_dx, 150.0, from), k_tunnel_floor_z, k_quantum);
}

TEST(TutorialMapTunnelTest, TwoQuarterBendsFormTheSAtTheMiddle) {
    int bends = 0;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_bend) continue;
        double const y = st.center_y_mm / 1000.0;
        if (std::abs(st.center_x_mm / 1000.0 - k_tunnel_x) > k_tunnel_half_w) continue;
        if (y < k_y_mid - 6.0 || y > k_y_mid + 6.0) continue;
        EXPECT_NEAR(st.bend_rad * 180.0 / std::numbers::pi, 90.0, 1e-3);
        ++bends;
    }
    EXPECT_EQ(bends, 2);
}

/// \brief The bowls (bends of centreline radius 0) inside the tunnel.
std::vector<StructurePrimitive> tunnelBowls() {
    std::vector<StructurePrimitive> bowls;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_bend || st.bend_radius_mm != 0.0) continue;
        if (std::abs(st.center_x_mm / 1000.0 - k_tunnel_x) > k_tunnel_half_w) continue;
        double const y = st.center_y_mm / 1000.0;
        if (y < k_tunnel_y0 || y > k_tunnel_y1) continue;
        bowls.push_back(st);
    }
    return bowls;
}

/// \brief A lane-end ramp: the lane's centre line x, its end line y, the direction toward the
///   end (+1 north, -1 south) and the y of the ramp's foot (the box's edge away from the end).
struct LaneEndRamp {
    double lane_x = 0.0;
    double end_y = 0.0;
    double dir = 0.0;
    double foot_y = 0.0;
};

/// \brief The tunnel's lane-end ramps (boxes inside the tunnel whose top is inset on a y side),
///   south to north.
std::vector<LaneEndRamp> laneEndRamps() {
    std::vector<LaneEndRamp> ramps;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_box) continue;
        if (st.top_inset_neg_y_mm == 0.0 && st.top_inset_pos_y_mm == 0.0) continue;
        double const cx = st.center_x_mm / 1000.0;
        double const cy = st.center_y_mm / 1000.0;
        double const hy = st.half_y_mm / 1000.0;
        if (std::abs(cx - k_tunnel_x) > k_tunnel_half_w) continue;
        if (cy < k_tunnel_y0 - 1.0 || cy > k_tunnel_y1 + 1.0) continue;
        double const dir = st.top_inset_neg_y_mm > 0.0 ? 1.0 : -1.0;  // inset away from the end
        // The box is clipped to the tunnel's inner face, so its centre is off the lane; the lane
        // whose centre line it straddles is the south (east) or north (west) one.
        double const lane_x = cx > k_tunnel_x ? k_tunnel_x + k_lane_dx : k_tunnel_x - k_lane_dx;
        EXPECT_LT(std::abs(cx - lane_x), st.half_x_mm / 1000.0) << "ramp off its lane";
        ramps.push_back(
            {.lane_x = lane_x, .end_y = cy + dir * hy, .dir = dir, .foot_y = cy - dir * hy});
    }
    std::sort(ramps.begin(), ramps.end(),
              [](LaneEndRamp const& a, LaneEndRamp const& b) { return a.end_y < b.end_y; });
    return ramps;
}

/// \brief The groove's floor height on a lane's centre line.
constexpr double k_groove_floor_z = k_tunnel_floor_z - k_half_pipe_r;

TEST(TutorialMapTunnelTest, NoBowlIsLeftInTheTunnel) { EXPECT_TRUE(tunnelBowls().empty()); }

// On each lane's centre line the surface rises monotonically from the groove floor over the ramp
// and reaches the tunnel floor within 0.05 m of the end line.
TEST(TutorialMapTunnelTest, EachHalfPipeLaneEndsInARampAtItsTunnelEnd) {
    std::vector<LaneEndRamp> const ramps = laneEndRamps();
    ASSERT_EQ(ramps.size(), 2U);
    // The south lane runs east of the axis and ends south, the north lane west and north.
    EXPECT_EQ(ramps[0].dir, -1.0);
    EXPECT_EQ(ramps[1].dir, 1.0);
    EXPECT_GT(ramps[0].lane_x, k_tunnel_x);
    EXPECT_LT(ramps[1].lane_x, k_tunnel_x);
    EXPECT_LT(ramps[0].end_y, k_y_mid);
    EXPECT_GT(ramps[1].end_y, k_y_mid);
    double const from = k_ceiling_z - 0.5;
    for (std::size_t i = 0; i < 2; ++i) {
        LaneEndRamp const& r = ramps[i];
        double const start = r.foot_y - r.dir * 1.0;
        EXPECT_NEAR(surface(r.lane_x, start, from), k_groove_floor_z, 0.1) << i;
        double prev = -1e9;
        for (double y = start; (y - r.end_y) * r.dir < -0.01; y += r.dir * 0.05) {
            double const s = surface(r.lane_x, y, from);
            EXPECT_GE(s, prev - k_quantum) << "ramp " << i << " y=" << y;
            EXPECT_LE(s, k_tunnel_floor_z + k_quantum) << "ramp " << i << " y=" << y;
            prev = s;
        }
        EXPECT_NEAR(surface(r.lane_x, r.end_y - r.dir * 0.05, from), k_tunnel_floor_z, k_quantum)
            << i;
    }
}

TEST(TutorialMapTunnelTest, TheFloorIsClosedAtTheLaneEnds) {
    std::vector<LaneEndRamp> const ramps = laneEndRamps();
    ASSERT_EQ(ramps.size(), 2U);
    for (std::size_t i = 0; i < 2; ++i) {
        LaneEndRamp const& r = ramps[i];
        double const lo = std::min(r.foot_y - r.dir * 3.0, r.end_y);
        double const hi = std::max(r.foot_y - r.dir * 3.0, r.end_y);
        for (double y = lo + 0.05; y <= hi - 0.05; y += 0.25) {
            for (double x = k_tunnel_x - 4.9; x <= k_tunnel_x + 4.9; x += 0.25) {
                EXPECT_GE(surface(x, y, k_ceiling_z - 0.5), k_groove_floor_z - 0.4)
                    << "end " << i << " at " << x << "," << y;
            }
        }
    }
}

/// \brief Skis a rider of `suit` along a lane's centre line toward its end from 20 m before the
///   end line at 15 m/s, forward and ski held, 3 s.
std::vector<course_dims::Sample> skiUpRamp(suit::SuitType suit, LaneEndRamp const& r) {
    double const dir = r.dir;
    double const y0 = r.end_y - dir * 20.0;
    course_dims::Maneuver m;
    m.suit = suit;
    m.feet_x_mm = toMm(r.lane_x);
    m.feet_y_mm = toMm(y0);
    m.feet_z_mm = toMm(surface(r.lane_x, y0, k_ceiling_z - 0.5) + 0.05);
    m.yaw = yawToQuantum(dir * std::numbers::pi / 2);
    m.airborne = true;
    m.start_vy_mm_s = std::llround(dir * 15000.0);
    m.max_ticks = static_cast<std::int32_t>(3'000'000'000LL / k_physics_tick_ns);
    return course_dims::runScripted(tutorialMap(), m,
                                    [&](std::int32_t, course_dims::Sample const&) {
                                        PlayerInputState in;
                                        in.controls.view_yaw = m.yaw;
                                        in.controls.move_forward = true;
                                        in.controls.ski_held = true;
                                        return in;
                                    });
}

/// \brief The sample's horizontal speed, mm/s.
double horizontalSpeedMmS(course_dims::Sample const& s) {
    return std::hypot(static_cast<double>(s.vx_mm_s), static_cast<double>(s.vy_mm_s));
}

// The ramp turns the ride up onto the floor: until the feet first rise above the tunnel floor no
// tick keeps less than 0.8 of the previous tick's horizontal speed, the feet cross the end line
// with at least half the speed they had 8 m before it, and the rider is grounded beyond the end
// line still moving forward.
TEST(TutorialMapPhysicsTest, EverySuitSkisUpEachLaneEndRampAndOutOfThePipe) {
    std::vector<LaneEndRamp> const ramps = laneEndRamps();
    ASSERT_EQ(ramps.size(), 2U);
    for (LaneEndRamp const& r : ramps) {
        for (suit::SuitType suit : k_suits) {
            std::vector<course_dims::Sample> const samples = skiUpRamp(suit, r);
            ASSERT_GT(samples.size(), 2U);
            std::string const label =
                "dir " + std::to_string(r.dir) + " suit " + std::to_string(static_cast<int>(suit));
            auto const along = [&](course_dims::Sample const& s) {
                return (static_cast<double>(s.y_mm) / 1000.0 - r.end_y) * r.dir;  // < 0 before
            };
            bool rose = false;
            std::optional<double> speed_8m;
            std::optional<double> speed_at_end;
            bool grounded_beyond = false;
            for (std::size_t i = 1; i < samples.size(); ++i) {
                course_dims::Sample const& s = samples[i];
                if (!rose) {
                    rose = static_cast<double>(s.z_mm) / 1000.0 > k_tunnel_floor_z;
                    EXPECT_GE(horizontalSpeedMmS(s), 0.8 * horizontalSpeedMmS(samples[i - 1]))
                        << label << " tick " << i;
                }
                if (!speed_8m && along(s) >= -8.0) speed_8m = horizontalSpeedMmS(s);
                if (!speed_at_end && along(s) >= 0.0) speed_at_end = horizontalSpeedMmS(s);
                double const forward = static_cast<double>(s.vy_mm_s) * r.dir;
                grounded_beyond =
                    grounded_beyond || (s.grounded && along(s) > 0.0 && forward > 0.0);
            }
            EXPECT_TRUE(rose) << label;
            ASSERT_TRUE(speed_8m.has_value()) << label;
            ASSERT_TRUE(speed_at_end.has_value()) << label;
            EXPECT_GE(*speed_at_end, 0.5 * *speed_8m) << label;
            EXPECT_TRUE(grounded_beyond) << label;
        }
    }
}

TEST(TutorialMapTunnelTest, TheTunnelPassesBelowTheTwoDStrip) {
    double const s = surface(k_tunnel_x, 0.0);
    EXPECT_NEAR(s, topLayer(tutorialMap(), k_tunnel_x, 0.0), k_quantum);
    EXPECT_GT(s, k_ceiling_z);
    EXPECT_FALSE(solidAt(k_tunnel_x, 0.0, 3.5));
}

TEST(TutorialMapTunnelTest, TheNorthWallOpensOnlyAtTheTunnelMouth) {
    double const y = k_sw_y1 - 0.5;
    EXPECT_FALSE(solidAt(k_tunnel_x, y, 3.0));
    EXPECT_FALSE(solidAt(k_tunnel_x + k_tunnel_half_w - 0.5, y, k_ceiling_z - 0.5));
    EXPECT_FALSE(solidAt(k_tunnel_x - k_tunnel_half_w + 0.5, y, k_tunnel_floor_z + 0.5));
    EXPECT_TRUE(solidAt(k_tunnel_x + k_tunnel_half_w + 0.5, y, 3.0));
    EXPECT_TRUE(solidAt(k_tunnel_x - k_tunnel_half_w - 0.5, y, 3.0));
    EXPECT_TRUE(solidAt(k_tunnel_x, y, k_ceiling_z + 0.5));
}

TEST(TutorialMapTunnelTest, TheTunnelOpensOntoTheCraterFloor) {
    EXPECT_FALSE(solidAt(k_tunnel_x, 208.0, 3.5));
    for (double y = k_tunnel_y1 - 4.0; y <= k_crater_y; y += 0.5) {
        EXPECT_FALSE(solidAt(k_tunnel_x, y, k_tunnel_floor_z + 0.5)) << y;
        EXPECT_GE(surface(k_tunnel_x + 4.0, y, k_ceiling_z - 0.5), k_tunnel_floor_z - k_quantum)
            << y;
    }
}

TEST(TutorialMapTunnelTest, TheCraterFloorUnderThePlatformsIsTheTunnelFloor) {
    for (double deg = 0.0; deg < 360.0; deg += 15.0) {
        double const a = deg * std::numbers::pi / 180.0;
        for (double d = 0.0; d < k_crater_r - 1.0; d += 1.0) {
            double const x = k_crater_x + d * std::cos(a);
            double const y = k_crater_y + d * std::sin(a);
            if (!insideMap(x, y)) continue;
            EXPECT_NEAR(surface(x, y, k_tunnel_floor_z + k_platform_rise - 1.5), k_tunnel_floor_z,
                        k_quantum)
                << deg << " d=" << d;
        }
    }
}

/// \brief The solid absolute-span polygon regions inside the crater circle, by ascending top.
std::vector<Region> spiralPlatforms() {
    std::vector<Region> out;
    for (Region const& r : tutorialMap().regions) {
        if (r.sign != RegionSign::k_solid || r.extent != RegionExtent::k_z_span ||
            r.shape != RegionShape::k_polygon) {
            continue;
        }
        bool inside = true;
        for (std::uint32_t i = 0; i < r.point_count; ++i) {
            RegionPoint const& p = tutorialMap().region_points[r.first_point + i];
            inside = inside && std::hypot(p.x_mm / 1000.0 - k_crater_x,
                                          p.y_mm / 1000.0 - k_crater_y) <= k_crater_r + 0.1;
        }
        if (inside) out.push_back(r);
    }
    std::sort(out.begin(), out.end(),
              [](Region const& a, Region const& b) { return a.z_max_mm < b.z_max_mm; });
    return out;
}

/// \brief The angle (degrees in [0, 360)) of `p` about the crater centre, counter-clockwise from
/// +x.
double craterAngleDeg(RegionPoint const& p) {
    double const deg = std::atan2(p.y_mm / 1000.0 - k_crater_y, p.x_mm / 1000.0 - k_crater_x) *
                       180.0 / std::numbers::pi;
    return std::fmod(deg + 360.0, 360.0);
}

/// \brief `deg` minus `from`, wrapped to [-180, 180).
double angleFrom(double deg, double from) {
    double const d = std::fmod(deg - from, 360.0);
    double const wrapped = d < 0.0 ? d + 360.0 : d;
    return wrapped >= 180.0 ? wrapped - 360.0 : wrapped;
}

TEST(TutorialMapSpiralTest, TwelvePlatformsRiseTenMetresAndFortyDegreesApartAgainstTheWall) {
    std::vector<Region> const plats = spiralPlatforms();
    ASSERT_EQ(plats.size(), k_platforms);
    for (std::size_t k = 0; k < plats.size(); ++k) {
        Region const& r = plats[k];
        EXPECT_NEAR(r.z_max_mm / 1000.0,
                    k_tunnel_floor_z + k_platform_rise * static_cast<double>(k + 1), k_quantum)
            << k;
        EXPECT_LT(r.z_min_mm, r.z_max_mm) << k;
        double const start = k_spiral_start_deg + k_platform_step_deg * static_cast<double>(k);
        double lo = 1e9;
        double hi = -1e9;
        for (std::uint32_t i = 0; i < r.point_count; ++i) {
            RegionPoint const& p = tutorialMap().region_points[r.first_point + i];
            double const d = std::hypot(p.x_mm / 1000.0 - k_crater_x, p.y_mm / 1000.0 - k_crater_y);
            EXPECT_GE(d, k_crater_r - k_platform_w - 0.01) << k;
            EXPECT_LE(d, k_crater_r + 0.01) << k;
            double const a = angleFrom(craterAngleDeg(p), start);
            lo = std::min(lo, a);
            hi = std::max(hi, a);
        }
        EXPECT_NEAR(lo, 0.0, 0.01) << k;
        EXPECT_NEAR(hi, k_platform_span_deg, 0.01) << k;
    }
}

TEST(TutorialMapSpiralTest, NoPlatformBlocksTheTunnelMouth) {
    for (Region const& r : spiralPlatforms()) {
        if (r.z_min_mm >= 7000.0) continue;
        for (std::uint32_t i = 0; i < r.point_count; ++i) {
            double const a = craterAngleDeg(tutorialMap().region_points[r.first_point + i]);
            EXPECT_FALSE(a > 260.0 && a < 280.0) << a;
        }
    }
    for (double z = k_tunnel_floor_z + 0.5; z < 7.0; z += 1.0) {
        for (double d = 0.0; d < k_crater_r; d += 0.5) {
            EXPECT_FALSE(solidAt(k_crater_x, k_crater_y - d, z)) << d << "," << z;
        }
    }
}

TEST(TutorialMapZonesTest, TheFinaleZonesExistWithSpansAndABottomSpawn) {
    for (std::string_view name : {"tunnel_entrance", "volcano_bottom", "crater_glow"}) {
        ASSERT_EQ(zoneCount(name), 1) << name;
        MapZone const& z = zoneNamed(name);
        EXPECT_EQ(z.kind, MapZoneKind::k_course) << name;
        ASSERT_TRUE(z.z_span.has_value()) << name;
        EXPECT_NEAR(z.z_span->min_mm / 1000.0, k_tunnel_floor_z, k_quantum) << name;
    }
    RegionAabbMm const box = zoneBox("tunnel_entrance");
    EXPECT_LT(box.max_y_mm / 1000.0, k_sw_y1);
    EXPECT_GE(box.min_x_mm / 1000.0, k_tunnel_x - k_tunnel_half_w - k_quantum);
    EXPECT_LE(box.max_x_mm / 1000.0, k_tunnel_x + k_tunnel_half_w + k_quantum);
    for (std::string_view name : {"volcano_bottom", "crater_glow"}) {
        RegionPoint const c = zoneCentre(name);
        EXPECT_NEAR(c.x_mm / 1000.0, k_crater_x, k_quantum) << name;
        EXPECT_NEAR(c.y_mm / 1000.0, k_crater_y, k_quantum) << name;
        RegionAabbMm const b = zoneBox(name);
        EXPECT_LT((b.max_x_mm - b.min_x_mm) / 2000.0, k_crater_r - k_platform_w) << name;
    }
    auto const index =
        static_cast<std::int32_t>(&zoneNamed("volcano_bottom") - tutorialMap().zones.data());
    EXPECT_TRUE(std::any_of(tutorialMap().spawn_zones.begin(), tutorialMap().spawn_zones.end(),
                            [&](SpawnZone const& s) { return s.zone_index == index; }));
}

TEST(TutorialMapZonesTest, TheBotZonesLieInTheHallSouthOfTheFloorsWithoutSpawnZones) {
    for (std::string_view name : {"bot_heavy", "bot_medium_a", "bot_medium_b", "bot_ring"}) {
        ASSERT_EQ(zoneCount(name), 1) << name;
        MapZone const& z = zoneNamed(name);
        EXPECT_EQ(z.kind, MapZoneKind::k_course) << name;
        ASSERT_TRUE(z.z_span.has_value()) << name;
        RegionAabbMm const b = zoneBox(name);
        EXPECT_GT(b.min_x_mm / 1000.0, -k_map_half_x) << name;
        EXPECT_LT(b.max_y_mm / 1000.0, k_sw_y1) << name;
        EXPECT_GT(b.min_y_mm / 1000.0, -k_map_half_y) << name;
        RegionPoint const c = zoneCentre(name);
        double const floor = topLayer(tutorialMap(), c.x_mm / 1000.0, c.y_mm / 1000.0);
        EXPECT_LT(z.z_span->min_mm / 1000.0, floor) << name;
        EXPECT_GT(z.z_span->max_mm / 1000.0, floor + 2.0) << name;
        auto const index = static_cast<std::int32_t>(&z - tutorialMap().zones.data());
        EXPECT_TRUE(std::none_of(tutorialMap().spawn_zones.begin(), tutorialMap().spawn_zones.end(),
                                 [&](SpawnZone const& s) { return s.zone_index == index; }))
            << name;
    }
    std::vector<StructurePrimitive> const floors = stripFloors();
    ASSERT_FALSE(floors.empty());
    double const south_mm = static_cast<double>(floors[0].center_y_mm - floors[0].half_y_mm);
    for (std::string_view name : {"bot_heavy", "bot_medium_a", "bot_medium_b", "bot_ring"}) {
        EXPECT_NEAR(zoneCentre(name).y_mm, south_mm - 87000.0, 1.0) << name;
    }
    EXPECT_LT(zoneCentre("bot_heavy").x_mm, zoneCentre("bot_medium_a").x_mm);
    EXPECT_LT(zoneCentre("bot_medium_a").x_mm, zoneCentre("bot_medium_b").x_mm);
    EXPECT_LT(zoneCentre("bot_medium_b").x_mm, zoneCentre("bot_ring").x_mm);
}

// spawnSurfaceHeight reports the armory roof over a zone no spawn zone links, so the hall floor
// is read as the first surface below the zone's span.
TEST(TutorialMapZonesTest, EachBotZoneCentreStandsOverTheHallFloor) {
    for (std::string_view name : {"bot_heavy", "bot_medium_a", "bot_medium_b", "bot_ring"}) {
        RegionPoint const c = zoneCentre(name);
        ASSERT_TRUE(zoneNamed(name).z_span.has_value()) << name;
        double const from_z = static_cast<double>(zoneNamed(name).z_span->max_mm) / 1000.0;
        EXPECT_NEAR(surface(static_cast<double>(c.x_mm) / 1000.0,
                            static_cast<double>(c.y_mm) / 1000.0, from_z),
                    k_lowland_z, k_quantum)
            << name;
    }
}

/// \brief The point at radius CRATER_R - PLATFORM_W / 2 and mid-angle of platform `k`, metres.
std::pair<double, double> platformMid(int k) {
    double const deg = k_spiral_start_deg + k_platform_step_deg * k + k_platform_span_deg / 2.0;
    double const a = deg * std::numbers::pi / 180.0;
    double const r = k_crater_r - k_platform_w / 2.0;
    return {k_crater_x + r * std::cos(a), k_crater_y + r * std::sin(a)};
}

// A fixed controller, no search: jump, then jet while the ballistic apex stays below 2 m over
// platform 1's top, steer the plan speed toward platform 1's middle once above its top.
TEST(TutorialMapPhysicsTest, EverySuitHopsFromTheFirstPlatformOntoTheSecond) {
    auto const [x0, y0] = platformMid(0);
    auto const [x1, y1] = platformMid(1);
    double const top0 = k_tunnel_floor_z + k_platform_rise;
    double const top1 = top0 + k_platform_rise;
    for (suit::SuitType const suit : k_suits) {
        course_dims::Maneuver m;
        m.suit = suit;
        m.feet_x_mm = toMm(x0);
        m.feet_y_mm = toMm(y0);
        m.feet_z_mm = toMm(top0 + 0.5);
        m.yaw = yawToQuantum(std::atan2(y1 - y0, x1 - x0));
        m.max_ticks = 600;
        std::vector<course_dims::Sample> const samples = course_dims::runScripted(
            tutorialMap(), m, [&](std::int32_t t, course_dims::Sample const& last) {
                double const x = static_cast<double>(last.x_mm) / 1000.0;
                double const y = static_cast<double>(last.y_mm) / 1000.0;
                double const z = static_cast<double>(last.z_mm) / 1000.0;
                double const vz = std::max(static_cast<double>(last.vz_mm_s) / 1000.0, 0.0);
                double const dist = std::hypot(x1 - x, y1 - y);
                PlayerInputState in;
                in.controls.view_yaw = yawToQuantum(std::atan2(y1 - y, x1 - x));
                in.intents.jump_pressed = t == 0;
                bool const jet = t > 0 && dist > 0.7 && z + vz * vz / 19.6 < top1 + 2.0;
                in.controls.jet_held = jet;
                in.controls.thrust_z = jet ? std::int8_t{1} : std::int8_t{0};
                double const ux = (x1 - x) / std::max(dist, 1e-6);
                double const uy = (y1 - y) / std::max(dist, 1e-6);
                double const toward = (static_cast<double>(last.vx_mm_s) * ux +
                                       static_cast<double>(last.vy_mm_s) * uy) /
                                      1000.0;
                double const want = std::min(4.0, dist);
                in.controls.move_forward = z > top1 + 0.5 && toward < want - 0.3;
                in.controls.move_back = z > top1 + 0.5 && toward > want + 0.3;
                return in;
            });
        double const start1 = k_spiral_start_deg + k_platform_step_deg;
        bool const landed =
            std::any_of(samples.begin() + 1, samples.end(), [&](course_dims::Sample const& s) {
                double const x = static_cast<double>(s.x_mm) / 1000.0;
                double const y = static_cast<double>(s.y_mm) / 1000.0;
                double const a = angleFrom(craterAngleDeg(RegionPoint{static_cast<double>(s.x_mm),
                                                                      static_cast<double>(s.y_mm)}),
                                           start1);
                double const d = std::hypot(x - k_crater_x, y - k_crater_y);
                return s.grounded && std::abs(static_cast<double>(s.z_mm) / 1000.0 - top1) < 0.1 &&
                       a >= 0.0 && a <= k_platform_span_deg && d >= k_crater_r - k_platform_w - 0.5;
            });
        EXPECT_TRUE(landed) << "suit " << static_cast<int>(suit);
    }
}

TEST(TutorialMapPhysicsTest, ALightSuitSkisNorthAlongTheWalkwayInsideTheTunnel) {
    course_dims::Maneuver m;
    m.suit = suit::SuitType::k_light;
    m.feet_x_mm = toMm(k_tunnel_x - k_lane_dx);
    m.feet_y_mm = toMm(-15.0);
    m.feet_z_mm = toMm(k_tunnel_floor_z + 0.5);
    m.yaw = yawToQuantum(std::numbers::pi / 2);
    m.max_ticks = 1500;
    std::vector<course_dims::Sample> const samples =
        course_dims::runScripted(tutorialMap(), m, [&](std::int32_t, course_dims::Sample const&) {
            PlayerInputState in;
            in.controls.view_yaw = m.yaw;
            in.controls.move_forward = true;
            in.controls.ski_held = true;
            return in;
        });
    bool reached = false;
    for (course_dims::Sample const& s : samples) {
        double const x = static_cast<double>(s.x_mm) / 1000.0;
        double const y = static_cast<double>(s.y_mm) / 1000.0;
        EXPECT_LT(std::abs(x - k_tunnel_x), k_tunnel_half_w) << "y=" << y;
        EXPECT_LT(static_cast<double>(s.z_mm) / 1000.0, k_ceiling_z) << "y=" << y;
        if (y >= 60.0) {
            reached = true;
            break;
        }
    }
    EXPECT_TRUE(reached);
}

TEST(TutorialMapTunnelTest, TheCraterSideMouthIsOpenFromFloorToCeiling) {
    for (double y = 205.0; y <= k_crater_y - k_crater_r + 4.0; y += 0.25) {
        for (double dx = -4.5; dx <= 4.5; dx += 0.5) {
            for (double z = k_tunnel_floor_z + 0.25; z < k_ceiling_z - 0.25; z += 0.5) {
                EXPECT_FALSE(solidAt(k_tunnel_x + dx, y, z)) << dx << "," << y << "," << z;
            }
        }
    }
}

// Walking north along the east walkway carries every suit out of the tunnel onto the crater floor.
TEST(TutorialMapPhysicsTest, EverySuitWalksFromTheTunnelOntoTheCraterFloor) {
    for (suit::SuitType const suit : k_suits) {
        course_dims::Maneuver m;
        m.suit = suit;
        m.feet_x_mm = toMm(k_tunnel_x + 4.0);
        m.feet_y_mm = toMm(200.0);
        m.feet_z_mm = toMm(k_tunnel_floor_z + 0.5);
        m.yaw = yawToQuantum(std::numbers::pi / 2);
        m.max_ticks = 600;
        std::vector<course_dims::Sample> const samples = course_dims::runScripted(
            tutorialMap(), m, [&](std::int32_t, course_dims::Sample const&) {
                PlayerInputState in;
                in.controls.view_yaw = m.yaw;
                in.controls.move_forward = true;
                return in;
            });
        EXPECT_TRUE(std::any_of(
            samples.begin(), samples.end(),
            [](course_dims::Sample const& s) {
                return s.grounded && s.y_mm >= toMm(k_crater_y - k_crater_r + 3.0) &&
                       std::abs(static_cast<double>(s.z_mm) / 1000.0 - k_crater_floor_z) < 0.1;
            }))
            << static_cast<int>(suit) << " end " << samples.back().x_mm << ","
            << samples.back().y_mm << "," << samples.back().z_mm << " g" << samples.back().grounded
            << " n" << samples.size();
    }
}

// The way back: walking south from the crater floor carries every suit into the tunnel.
TEST(TutorialMapPhysicsTest, EverySuitWalksFromTheCraterFloorIntoTheTunnel) {
    for (suit::SuitType const suit : k_suits) {
        course_dims::Maneuver m;
        m.suit = suit;
        m.feet_x_mm = toMm(k_tunnel_x + 4.0);
        m.feet_y_mm = toMm(k_crater_y - 4.0);
        m.feet_z_mm = toMm(k_crater_floor_z + 0.5);
        m.yaw = yawToQuantum(-std::numbers::pi / 2);
        m.max_ticks = 600;
        std::vector<course_dims::Sample> const samples = course_dims::runScripted(
            tutorialMap(), m, [&](std::int32_t, course_dims::Sample const&) {
                PlayerInputState in;
                in.controls.view_yaw = m.yaw;
                in.controls.move_forward = true;
                return in;
            });
        EXPECT_TRUE(std::any_of(samples.begin(), samples.end(), [](course_dims::Sample const& s) {
            return s.grounded && s.y_mm <= toMm(200.0);
        })) << static_cast<int>(suit);
    }
}

// The hole cells at both tunnel ends have no ceiling layers and a pocket under them: the end boxes
// must close their footprint, so beside the tunnel the first surface down is never the pocket.
TEST(TutorialMapTunnelTest, TheEndBoxesCloseTheHoleCellsBesideTheTunnel) {
    for (auto const [y0, y1] : {std::pair{-19.9, -18.1}, std::pair{208.1, 209.9}}) {
        for (double y = y0; y <= y1; y += 0.25) {
            for (double side : {-1.0, 1.0}) {
                for (double u = k_tunnel_half_w; u <= k_tunnel_half_w + 3.0; u += 0.25) {
                    double const x = k_tunnel_x + side * u;
                    EXPECT_GE(surface(x, y, k_ceiling_z - 0.5), k_tunnel_floor_z - 0.01)
                        << x << "," << y;
                }
            }
        }
    }
}

// -- Flag stands -------------------------------------------------------------------------------

constexpr double k_slice_half_y = 14.0;
constexpr double k_deep_stand_x = -190.0;
constexpr double k_deep_stand_y = 24.0;

/// \brief The tutorial map's flag stand of `team`, or nullopt.
std::optional<MapObjective> standOf(std::uint8_t team) {
    for (MapObjective const& o : tutorialMap().objectives) {
        if (o.kind == ObjectiveKind::k_flag_stand && o.team_id == team) return o;
    }
    return std::nullopt;
}

/// \brief The rim's middle at the crater's NW (135 degrees), metres.
std::pair<double, double> rimNorthWest() {
    double const a = 135.0 * std::numbers::pi / 180.0;
    double const r = k_crater_r + k_rim_w / 2.0;
    return {k_crater_x + r * std::cos(a), k_crater_y + r * std::sin(a)};
}

TEST(TutorialMapFlagTest, TwoFlagStandsOneForEachTeamOutsideTheTwoDSlice) {
    ASSERT_EQ(tutorialMap().objectives.size(), 2U);
    for (MapObjective const& o : tutorialMap().objectives) {
        EXPECT_EQ(o.kind, ObjectiveKind::k_flag_stand);
        EXPECT_GT(std::abs(o.y_mm / 1000.0), k_slice_half_y) << static_cast<int>(o.team_id);
    }
    EXPECT_TRUE(standOf(1).has_value());
    EXPECT_TRUE(standOf(2).has_value());
}

TEST(TutorialMapFlagTest, TheCoreStandIsOnTheRimAtItsNorthWest) {
    std::optional<MapObjective> const core = standOf(1);
    ASSERT_TRUE(core.has_value());
    auto const [nx, ny] = rimNorthWest();
    double const x = core->x_mm / 1000.0;
    double const y = core->y_mm / 1000.0;
    EXPECT_LE(std::hypot(x - nx, y - ny), 3.0);
    double const d = std::hypot(x - k_crater_x, y - k_crater_y);
    EXPECT_GT(d, k_crater_r);
    EXPECT_LT(d, k_crater_r + k_rim_w);
    EXPECT_GE(core->z_mm / 1000.0, k_rim_z - 1.0);
}

TEST(TutorialMapFlagTest, TheDeepStandIsNorthOfTheStart) {
    std::optional<MapObjective> const deep = standOf(2);
    ASSERT_TRUE(deep.has_value());
    EXPECT_LE(
        std::hypot(deep->x_mm / 1000.0 - k_deep_stand_x, deep->y_mm / 1000.0 - k_deep_stand_y),
        10.0);
}

// Each pole base rests on the ground: the first solid surface below a point 3 m over the stand is
// the stand's own height to within 0.1 m, and the base itself is not inside rock.
TEST(TutorialMapFlagTest, BothStandsRestOnSolidFootingNeitherFloatingNorBuried) {
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::optional<MapObjective> const o = standOf(team);
        ASSERT_TRUE(o.has_value()) << static_cast<int>(team);
        double const x = o->x_mm / 1000.0;
        double const y = o->y_mm / 1000.0;
        double const z = o->z_mm / 1000.0;
        EXPECT_NEAR(surface(x, y, z + 3.0), z, 0.1) << static_cast<int>(team);
        EXPECT_FALSE(solidAt(x, y, z + 0.05)) << static_cast<int>(team);
        EXPECT_FALSE(solidAt(x, y, z + 1.5)) << static_cast<int>(team);
    }
}

/// \brief Whether `s` is grounded within `tol_m` of `top_m` and within `r_m` (plan) of (x, y).
bool groundedNear(course_dims::Sample const& s, double x_m, double y_m, double top_m, double r_m,
                  double tol_m = 0.1) {
    double const sx = static_cast<double>(s.x_mm) / 1000.0;
    double const sy = static_cast<double>(s.y_mm) / 1000.0;
    return s.grounded && std::abs(static_cast<double>(s.z_mm) / 1000.0 - top_m) < tol_m &&
           std::hypot(sx - x_m, sy - y_m) <= r_m;
}

/// \brief A hop from the feet at (x0, y0, top0) to the ledge whose top is `top1`, aimed at
///   (x1, y1): jump, jet while the ballistic apex stays below 2 m over top1, steer the plan speed
///   toward (x1, y1) once above top1 (the controller of the platform hop test). Returns the first
///   sample grounded on top1 within `land_r_m` of (x1, y1), or nullopt.
std::optional<course_dims::Sample> hop(suit::SuitType suit, double x0, double y0, double top0,
                                       double x1, double y1, double top1, double land_r_m) {
    course_dims::Maneuver m;
    m.suit = suit;
    m.feet_x_mm = toMm(x0);
    m.feet_y_mm = toMm(y0);
    m.feet_z_mm = toMm(top0 + 0.5);
    m.yaw = yawToQuantum(std::atan2(y1 - y0, x1 - x0));
    m.max_ticks = 600;
    std::vector<course_dims::Sample> const samples = course_dims::runScripted(
        tutorialMap(), m, [&](std::int32_t t, course_dims::Sample const& last) {
            double const x = static_cast<double>(last.x_mm) / 1000.0;
            double const y = static_cast<double>(last.y_mm) / 1000.0;
            double const z = static_cast<double>(last.z_mm) / 1000.0;
            double const vz = std::max(static_cast<double>(last.vz_mm_s) / 1000.0, 0.0);
            double const dist = std::hypot(x1 - x, y1 - y);
            PlayerInputState in;
            in.controls.view_yaw = yawToQuantum(std::atan2(y1 - y, x1 - x));
            in.intents.jump_pressed = t == 0;
            bool const jet = t > 0 && dist > 0.7 && z + vz * vz / 19.6 < top1 + 2.0;
            in.controls.jet_held = jet;
            in.controls.thrust_z = jet ? std::int8_t{1} : std::int8_t{0};
            double const ux = (x1 - x) / std::max(dist, 1e-6);
            double const uy = (y1 - y) / std::max(dist, 1e-6);
            double const toward =
                (static_cast<double>(last.vx_mm_s) * ux + static_cast<double>(last.vy_mm_s) * uy) /
                1000.0;
            double const want = std::min(4.0, dist);
            in.controls.move_forward = z > top1 + 0.5 && toward < want - 0.3;
            in.controls.move_back = z > top1 + 0.5 && toward > want + 0.3;
            return in;
        });
    auto const it = std::find_if(samples.begin() + 1, samples.end(), [&](auto const& s) {
        return groundedNear(s, x1, y1, top1, land_r_m);
    });
    if (it == samples.end()) return std::nullopt;
    return *it;
}

/// \brief The point on the rim's middle circle at `deg` about the crater centre, metres.
std::pair<double, double> rimAt(double deg) {
    double const a = deg * std::numbers::pi / 180.0;
    double const r = k_crater_r + k_rim_w / 2.0;
    return {k_crater_x + r * std::cos(a), k_crater_y + r * std::sin(a)};
}

// The CORE flag is reachable on foot and jet: a light suit hops up the spiral platform by platform
// (each hop from the previous landing), jets from the top platform over the wall onto the rim,
// then walks counter-clockwise along the rim to the CORE stand. Each leg starts with a fresh energy
// pool.
TEST(TutorialMapPhysicsTest, ALightSuitClimbsTheSpiralOntoTheRimAndWalksToTheCoreStand) {
    std::optional<MapObjective> const core = standOf(1);
    ASSERT_TRUE(core.has_value());
    suit::SuitType const suit = suit::SuitType::k_light;
    auto [x, y] = platformMid(0);
    double top = k_tunnel_floor_z + k_platform_rise;
    for (int k = 1; k < static_cast<int>(k_platforms); ++k) {
        auto const [x1, y1] = platformMid(k);
        double const top1 = top + k_platform_rise;
        std::optional<course_dims::Sample> const land = hop(suit, x, y, top, x1, y1, top1, 2.0);
        ASSERT_TRUE(land.has_value()) << "platform " << k;
        x = static_cast<double>(land->x_mm) / 1000.0;
        y = static_cast<double>(land->y_mm) / 1000.0;
        top = top1;
    }
    double const last_deg = k_spiral_start_deg +
                            k_platform_step_deg * static_cast<double>(k_platforms - 1) +
                            k_platform_span_deg / 2.0;
    auto const [rx, ry] = rimAt(last_deg);
    double const rim_top = surface(rx, ry);
    EXPECT_GE(rim_top, k_rim_z - 1.0);
    std::optional<course_dims::Sample> const on_rim =
        hop(suit, x, y, top, rx, ry, rim_top, k_rim_w / 2.0);
    ASSERT_TRUE(on_rim.has_value()) << "onto the rim";

    // Walk the rim counter-clockwise to the stand through waypoints on it. Where the north arc
    // meets the map's edge the waypoints move inward, onto the strip the edge leaves.
    auto const rim_path_at = [](double deg) {
        double const a = deg * std::numbers::pi / 180.0;
        double r = k_crater_r + k_rim_w / 2.0;
        if (std::sin(a) > 0.0) r = std::min(r, (k_map_half_y - 0.5 - k_crater_y) / std::sin(a));
        r = std::max(r, k_crater_r + 0.4);
        return std::pair{k_crater_x + r * std::cos(a), k_crater_y + r * std::sin(a)};
    };
    std::vector<std::pair<double, double>> waypoints;
    for (double deg = std::fmod(last_deg, 360.0) + 10.0; deg < 135.0; deg += 5.0) {
        waypoints.push_back(rim_path_at(deg));
    }
    double const sx = core->x_mm / 1000.0;
    double const sy = core->y_mm / 1000.0;
    waypoints.emplace_back(sx, sy);
    course_dims::Maneuver m;
    m.suit = suit;
    m.feet_x_mm = on_rim->x_mm;
    m.feet_y_mm = on_rim->y_mm;
    m.feet_z_mm = on_rim->z_mm + 500;
    m.max_ticks = 4000;
    std::size_t next = 0;
    std::vector<course_dims::Sample> const walk = course_dims::runScripted(
        tutorialMap(), m, [&](std::int32_t, course_dims::Sample const& last) {
            double const px = static_cast<double>(last.x_mm) / 1000.0;
            double const py = static_cast<double>(last.y_mm) / 1000.0;
            while (next + 1 < waypoints.size() &&
                   std::hypot(waypoints[next].first - px, waypoints[next].second - py) < 0.8) {
                ++next;
            }
            auto const [wx, wy] = waypoints[next];
            PlayerInputState in;
            in.controls.view_yaw = yawToQuantum(std::atan2(wy - py, wx - px));
            in.controls.move_forward = std::hypot(wx - px, wy - py) > 0.3;
            return in;
        });
    EXPECT_TRUE(std::any_of(walk.begin(), walk.end(),
                            [&](course_dims::Sample const& s) {
                                return groundedNear(s, sx, sy, core->z_mm / 1000.0, 1.0, 0.2);
                            }))
        << "end " << walk.back().x_mm << "," << walk.back().y_mm << "," << walk.back().z_mm
        << " waypoint " << next << "/" << waypoints.size();
}

// The stand zones the tutorial's respawns face each hold their own team's flag stand.
TEST(TutorialMapTest, EachStandZoneContainsItsTeamsFlagStand) {
    GameMap const& map = tutorialMap();
    std::vector<MapObjective> const stands = flagStandObjectives(map);
    for (auto const& [team, name] :
         {std::pair{tutorial::k_core_team, tutorial::k_core_stand_zone_name},
          std::pair{tutorial::k_deep_team, tutorial::k_deep_stand_zone_name}}) {
        auto const zone =
            std::ranges::find_if(map.zones, [&](MapZone const& z) { return z.name == name; });
        ASSERT_NE(zone, map.zones.end()) << name;
        auto const stand =
            std::ranges::find_if(stands, [&](MapObjective const& o) { return o.team_id == team; });
        ASSERT_NE(stand, stands.end()) << name;
        EXPECT_TRUE(mapZoneContains(map, *zone, stand->x_mm, stand->y_mm, stand->z_mm)) << name;
    }
}

// -- Signs -----------------------------------------------------------------------------------

/// \brief Every k_text sign of the map whose text is `text`.
std::vector<MapSign const*> textSigns(std::string_view text) {
    std::vector<MapSign const*> out;
    for (MapSign const& s : tutorialMap().signs) {
        if (s.content.source == SignSource::k_text && s.content.text == text) out.push_back(&s);
    }
    return out;
}

/// \brief The highest solid z, metres, of the column at (x, y) between `from_z` and 30 m above
///   it (found by stepping 5 cm up from a solid start).
double solidTopAbove(double x, double y, double from_z) {
    double z = from_z;
    while (z < from_z + 30.0 && solidAt(x, y, z + 0.05)) z += 0.05;
    return z;
}

TEST(TutorialMapSignsTest, EachPillarCarriesItsLetterOverItsTopAboveTheStopper) {
    std::array<char const*, 4> const letters = {"A", "B", "C", "D"};
    for (std::size_t i = 0; i < k_pillars.size(); ++i) {
        Pillar const& p = k_pillars[i];
        std::vector<MapSign const*> const signs = textSigns(letters[i]);
        ASSERT_EQ(signs.size(), 1U) << letters[i];
        MapSign const& s = *signs[0];
        EXPECT_LE(std::hypot(s.x_mm / 1000.0 - p.x, s.y_mm / 1000.0 - p.y), p.top_r) << letters[i];
        double const mid = (p.from_deg + p.to_deg) / 2.0 * std::numbers::pi / 180.0;
        double const rim = p.top_r - 0.25;
        double const stopper_top =
            solidTopAbove(p.x + rim * std::cos(mid), p.y + rim * std::sin(mid), k_top_z + 0.5);
        EXPECT_GT(stopper_top, k_top_z) << "test premise: " << letters[i] << " has a stopper";
        EXPECT_GT(s.z_mm / 1000.0, stopper_top) << letters[i];
    }
}

TEST(TutorialMapSignsTest, TheLetterEStandsOverTheRoofAboveItsTop) {
    std::vector<MapSign const*> const signs = textSigns("E");
    ASSERT_EQ(signs.size(), 1U);
    RegionAabbMm const roof = zoneBox("roof");
    EXPECT_GE(signs[0]->x_mm, roof.min_x_mm);
    EXPECT_LE(signs[0]->x_mm, roof.max_x_mm);
    EXPECT_GE(signs[0]->y_mm, roof.min_y_mm);
    EXPECT_LE(signs[0]->y_mm, roof.max_y_mm);
    EXPECT_GT(signs[0]->z_mm / 1000.0, k_top_z);
}

TEST(TutorialMapSignsTest, TheLetterFHangsOverThePipesMiddle) {
    std::vector<MapSign const*> const signs = textSigns("F");
    ASSERT_EQ(signs.size(), 1U);
    std::vector<StructurePrimitive> const arcs = pipeArcs();
    ASSERT_EQ(arcs.size(), k_pipe_segments);
    double const mid_x = (arcs.front().center_x_mm + arcs.back().center_x_mm) / 2.0;
    double const mid_y = (arcs.front().center_y_mm + arcs.back().center_y_mm) / 2.0;
    double const mid_z = (arcs.front().center_z_mm + arcs.back().center_z_mm) / 2.0;
    EXPECT_LE(std::hypot(signs[0]->x_mm - mid_x, signs[0]->y_mm - mid_y), 2000.0);
    EXPECT_GT(signs[0]->z_mm, mid_z + arcs.front().radius_mm);
}

/// \brief Whether `s` faces -y (its readable face looks south).
bool facesSouth(MapSign const& s) {
    if (!s.yaw_rad.has_value()) return false;
    return std::abs(std::remainder(*s.yaw_rad + std::numbers::pi / 2.0, 2.0 * std::numbers::pi)) <
           1e-3;
}

/// \brief Whether `s` faces +x (its readable face looks east).
bool facesEast(MapSign const& s) {
    if (!s.yaw_rad.has_value()) return false;
    return std::abs(std::remainder(*s.yaw_rad, 2.0 * std::numbers::pi)) < 1e-3;
}

struct BoothSigns {
    std::vector<MapSign const*> names;
    std::vector<MapSign const*> stats;
};

/// \brief How far (plan) from its booth zone's centre a booth's own signs stand at most, mm: well
///   inside the booth pitch, so a sign is never taken for a neighbour's.
constexpr double k_booth_sign_reach_mm = 4000.0;

/// \brief The name and stats signs that carry booth `b`'s weapon or suit within
///   k_booth_sign_reach_mm (plan) of its zone's centre; a name sign carries a prefix exactly when
///   `b` is an arm booth.
BoothSigns signsOf(tutorial::Booth const& b) {
    BoothSigns out;
    RegionPoint const c = zoneCentre(tutorial::boothZoneName(b));
    bool const arm = b.kind == tutorial::BoothKind::k_arm_weapon;
    for (MapSign const& s : tutorialMap().signs) {
        if (std::hypot(s.x_mm - c.x_mm, s.y_mm - c.y_mm) > k_booth_sign_reach_mm) continue;
        SignContent const& c2 = s.content;
        if (b.kind != tutorial::BoothKind::k_suit && c2.weapon == b.weapon) {
            if (c2.source == SignSource::k_weapon_name && c2.text.empty() != arm) {
                out.names.push_back(&s);
            }
            if (c2.source == SignSource::k_weapon_stats) out.stats.push_back(&s);
        }
        if (b.kind == tutorial::BoothKind::k_suit && c2.suit == b.suit) {
            if (c2.source == SignSource::k_suit_name) out.names.push_back(&s);
            if (c2.source == SignSource::k_suit_stats) out.stats.push_back(&s);
        }
    }
    return out;
}

/// \brief Whether booth `b` is the Easter-egg booth in the niche above the top floor, the one
///   booth without signs or a stand.
bool nicheBooth(tutorial::Booth const& b) {
    MapZone const& zone = zoneNamed(tutorial::boothZoneName(b));
    return zone.z_span.has_value() && zone.z_span->min_mm / 1000.0 > k_floor_tops.back();
}

TEST(TutorialMapSignsTest, EveryBoothHasOneNameSignAboveAndBehindItsZoneFacingSouthOrEast) {
    for (tutorial::Booth const& b : tutorial::booths()) {
        std::string const name = tutorial::boothZoneName(b);
        BoothSigns const signs = signsOf(b);
        if (nicheBooth(b)) {
            EXPECT_TRUE(signs.names.empty() && signs.stats.empty()) << name;
            continue;
        }
        ASSERT_EQ(signs.names.size(), 1U) << name;
        MapSign const& s = *signs.names[0];
        ASSERT_TRUE(zoneNamed(name).z_span.has_value()) << name;
        EXPECT_GT(s.z_mm, zoneNamed(name).z_span->min_mm) << name;
        if (facesSouth(s)) {
            EXPECT_GT(s.y_mm, zoneBox(name).max_y_mm) << name;
        } else {
            EXPECT_TRUE(facesEast(s)) << name;
            EXPECT_LT(s.x_mm, zoneBox(name).min_x_mm) << name;
        }
    }
}

/// \brief The box structure whose face toward the reader carries `s`: for a south-facing sign,
///   `s` within 0.3 m south of (or on) its min-y face and inside its x and z extents; for an
///   east-facing one, within 0.3 m east of (or on) its max-x face and inside its y and z extents;
///   nullptr without one.
StructurePrimitive const* standUnder(MapSign const& s) {
    bool const south = facesSouth(s);
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_box) continue;
        if (std::abs(s.z_mm - st.center_z_mm) > st.half_z_mm) continue;
        if (south) {
            double const face = st.center_y_mm - st.half_y_mm;
            if (s.y_mm > face + 10.0 || s.y_mm < face - 300.0) continue;
            if (std::abs(s.x_mm - st.center_x_mm) > st.half_x_mm) continue;
        } else {
            double const face = st.center_x_mm + st.half_x_mm;
            if (s.x_mm < face - 10.0 || s.x_mm > face + 300.0) continue;
            if (std::abs(s.y_mm - st.center_y_mm) > st.half_y_mm) continue;
        }
        return &st;
    }
    return nullptr;
}

TEST(TutorialMapSignsTest, EveryBoothHasOneStatsSignOnTheFaceOfAStandBehindItsZone) {
    for (tutorial::Booth const& b : tutorial::booths()) {
        if (nicheBooth(b)) continue;
        std::string const name = tutorial::boothZoneName(b);
        BoothSigns const signs = signsOf(b);
        ASSERT_EQ(signs.stats.size(), 1U) << name;
        MapSign const& s = *signs.stats[0];
        ASSERT_TRUE(facesSouth(s) || facesEast(s)) << name;
        StructurePrimitive const* stand = standUnder(s);
        ASSERT_NE(stand, nullptr) << name;
        if (facesSouth(s)) {
            EXPECT_GE(stand->center_y_mm - stand->half_y_mm, zoneBox(name).max_y_mm - 1.0) << name;
        } else {
            EXPECT_LE(stand->center_x_mm + stand->half_x_mm, zoneBox(name).min_x_mm + 1.0) << name;
        }
    }
}

TEST(TutorialMapSignsTest, StandFootprintsOverlapNoBoothZoneAndNoOtherStand) {
    struct Placed {
        std::string name;
        StructurePrimitive const* stand;
    };
    std::vector<Placed> stands;
    for (tutorial::Booth const& b : tutorial::booths()) {
        if (nicheBooth(b)) continue;
        BoothSigns const signs = signsOf(b);
        ASSERT_EQ(signs.stats.size(), 1U) << tutorial::boothZoneName(b);
        StructurePrimitive const* stand = standUnder(*signs.stats[0]);
        ASSERT_NE(stand, nullptr) << tutorial::boothZoneName(b);
        stands.push_back({tutorial::boothZoneName(b), stand});
    }
    auto overlaps = [](double a0, double a1, double b0, double b1) { return a0 < b1 && b0 < a1; };
    for (std::size_t i = 0; i < stands.size(); ++i) {
        StructurePrimitive const& a = *stands[i].stand;
        double const a_bottom = a.center_z_mm - a.half_z_mm;
        double const a_top = a.center_z_mm + a.half_z_mm;
        for (tutorial::Booth const& b : tutorial::booths()) {
            std::string const pad = tutorial::boothZoneName(b);
            MapZone const& zone = zoneNamed(pad);
            if (!overlaps(a_bottom, a_top, zone.z_span->min_mm, zone.z_span->max_mm)) continue;
            RegionAabbMm const box = zoneBox(pad);
            EXPECT_FALSE(overlaps(a.center_x_mm - a.half_x_mm, a.center_x_mm + a.half_x_mm,
                                  box.min_x_mm, box.max_x_mm) &&
                         overlaps(a.center_y_mm - a.half_y_mm, a.center_y_mm + a.half_y_mm,
                                  box.min_y_mm, box.max_y_mm))
                << stands[i].name << " stand / " << pad << " pad";
        }
        for (std::size_t j = i + 1; j < stands.size(); ++j) {
            StructurePrimitive const& c = *stands[j].stand;
            if (&a == &c) {
                ADD_FAILURE() << stands[i].name << " and " << stands[j].name << " share a stand";
                continue;
            }
            EXPECT_FALSE(overlaps(a_bottom, a_top, c.center_z_mm - c.half_z_mm,
                                  c.center_z_mm + c.half_z_mm) &&
                         overlaps(a.center_x_mm - a.half_x_mm, a.center_x_mm + a.half_x_mm,
                                  c.center_x_mm - c.half_x_mm, c.center_x_mm + c.half_x_mm) &&
                         overlaps(a.center_y_mm - a.half_y_mm, a.center_y_mm + a.half_y_mm,
                                  c.center_y_mm - c.half_y_mm, c.center_y_mm + c.half_y_mm))
                << stands[i].name << " / " << stands[j].name;
        }
    }
}

// -- Crater wall: no teleport ----------------------------------------------------------------

/// \brief The bearings (degrees in [0, 360)) where two crater wall pieces meet on the inner face:
///   the inner vertices shared by two solid z_span polygons of the wall's annulus.
std::vector<double> craterWallJointsDeg() {
    std::vector<double> inner;
    for (Region const& r : tutorialMap().regions) {
        if (r.sign != RegionSign::k_solid || r.extent != RegionExtent::k_z_span ||
            r.shape != RegionShape::k_polygon) {
            continue;
        }
        bool in_annulus = true;
        bool reaches_out = false;
        for (std::uint32_t i = 0; i < r.point_count; ++i) {
            RegionPoint const& p = tutorialMap().region_points[r.first_point + i];
            double const d = std::hypot(p.x_mm / 1000.0 - k_crater_x, p.y_mm / 1000.0 - k_crater_y);
            in_annulus = in_annulus && d >= k_crater_r - 0.1 && d <= k_crater_r + k_rim_w + 0.1;
            reaches_out = reaches_out || d > k_crater_r + 1.0;
        }
        if (!in_annulus || !reaches_out) continue;
        for (std::uint32_t i = 0; i < r.point_count; ++i) {
            RegionPoint const& p = tutorialMap().region_points[r.first_point + i];
            double const d = std::hypot(p.x_mm / 1000.0 - k_crater_x, p.y_mm / 1000.0 - k_crater_y);
            if (d < k_crater_r + 0.1) inner.push_back(craterAngleDeg(p));
        }
    }
    std::sort(inner.begin(), inner.end());
    std::vector<double> joints;
    for (std::size_t i = 0; i + 1 < inner.size(); ++i) {
        if (std::abs(inner[i + 1] - inner[i]) < 0.01 &&
            (joints.empty() || std::abs(joints.back() - inner[i]) >= 0.01)) {
            joints.push_back(inner[i]);
        }
    }
    return joints;
}

// A rider on the crater's inner wall, airborne 0.05 m off it at 25 m/s along it (rising, level
// or falling), holding forward, ski, attach, the side key toward the wall and jet, across three
// joints of the wall's pieces in both directions and at heights level with and between the spiral
// platforms: no tick moves its feet vertically by more than its own vertical motion that tick plus
// one capsule height.
TEST(TutorialMapPhysicsTest, ARiderOnTheCraterWallIsNeverLiftedFurtherThanItMoves) {
    std::vector<double> const joints = craterWallJointsDeg();
    ASSERT_GE(joints.size(), 6U);
    std::array<double, 3> const picked = {joints[joints.size() / 6], joints[joints.size() / 2],
                                          joints[joints.size() * 5 / 6]};
    for (suit::SuitType const suit : k_suits) {
        double const height_mm =
            static_cast<double>(suit::describe(suit).height.numerical_value_in(mm));
        double const radius_m =
            static_cast<double>(suit::describe(suit).radius.numerical_value_in(mm)) / 1000.0;
        for (double const joint : picked) {
            for (int const dir : {1, -1}) {
                for (double const h : {35.0, 60.0, 90.0, 95.0, 120.0}) {
                    for (std::int64_t const vz : {-10000, 0, 10000}) {
                        double const start = (joint - dir * 3.0) * std::numbers::pi / 180.0;
                        double const r = k_crater_r - radius_m - 0.05;
                        double const tx = -std::sin(start) * dir;
                        double const ty = std::cos(start) * dir;
                        course_dims::Maneuver m;
                        m.suit = suit;
                        m.airborne = true;
                        m.feet_x_mm = toMm(k_crater_x + r * std::cos(start));
                        m.feet_y_mm = toMm(k_crater_y + r * std::sin(start));
                        m.feet_z_mm = toMm(k_crater_floor_z + h);
                        m.start_vx_mm_s = std::llround(25000.0 * tx);
                        m.start_vy_mm_s = std::llround(25000.0 * ty);
                        m.start_vz_mm_s = vz;
                        m.max_ticks = 300;
                        std::vector<course_dims::Sample> const samples = course_dims::runScripted(
                            tutorialMap(), m, [&](std::int32_t, course_dims::Sample const& last) {
                                PlayerInputState in;
                                in.controls.view_yaw = yawToQuantum(
                                    std::atan2(static_cast<double>(last.vy_mm_s) + ty,
                                               static_cast<double>(last.vx_mm_s) + tx));
                                in.controls.move_forward = true;
                                in.controls.ski_held = true;
                                in.controls.attach_held = true;
                                in.controls.jet_held = true;
                                in.controls.move_right = dir > 0;
                                in.controls.move_left = dir < 0;
                                return in;
                            });
                        for (std::size_t i = 1; i < samples.size(); ++i) {
                            course_dims::Sample const& a = samples[i - 1];
                            course_dims::Sample const& b = samples[i];
                            double const max_vz = static_cast<double>(
                                std::max(std::abs(a.vz_mm_s), std::abs(b.vz_mm_s)));
                            double const dz = static_cast<double>(std::abs(b.z_mm - a.z_mm));
                            ASSERT_LE(dz, max_vz * static_cast<double>(k_physics_tick_ns) / 1e9 +
                                              height_mm)
                                << "suit " << static_cast<int>(suit) << " joint " << joint
                                << " dir " << dir << " h " << h << " vz " << vz << " tick " << i;
                        }
                    }
                }
            }
        }
    }
}

// -- Armory gallery: layout relations ------------------------------------------------------------

/// \brief The booth zone of `b`.
MapZone const& boothZoneOf(tutorial::Booth const& b) {
    return zoneNamed(tutorial::boothZoneName(b));
}

/// \brief The booth zone of the k_weapon booth for `w`.
MapZone const& weaponBoothZone(weapon::WeaponType w) {
    return zoneNamed("booth_" + std::string(weapon::name(w)));
}

/// \brief The plan centre of `zone`'s footprint AABB, mm.
RegionPoint boxCentre(MapZone const& zone) {
    RegionAabbMm const a = planShapeAabbMm(zone.footprint, tutorialMap().region_points);
    return RegionPoint{(a.min_x_mm + a.max_x_mm) / 2.0, (a.min_y_mm + a.max_y_mm) / 2.0};
}

/// \brief Whether `zone`'s floor (z_span min) is the floor top `top`.
bool onFloor(MapZone const& zone, double top) {
    return zone.z_span.has_value() && std::abs(zone.z_span->min_mm / 1000.0 - top) < 0.1;
}

// Criterion: on each sized floor the armour booth comes first from the east.
TEST(TutorialMapGalleryTest, OnEachSizedFloorTheArmourBoothIsTheEastMost) {
    for (std::size_t f = 0; f < 3; ++f) {
        double const top = k_floor_tops[f];
        std::string east_most;
        double east_x = -1e12;
        std::size_t count = 0;
        for (tutorial::Booth const& b : tutorial::booths()) {
            MapZone const& z = boothZoneOf(b);
            if (!onFloor(z, top)) continue;
            ++count;
            if (boxCentre(z).x_mm > east_x) {
                east_x = boxCentre(z).x_mm;
                east_most = z.name;
            }
        }
        EXPECT_GT(count, 1U) << "floor " << top;
        EXPECT_TRUE(east_most.starts_with("booth_suit_")) << "floor " << top << ": " << east_most;
    }
}

TEST(TutorialMapGalleryTest, TheTopFloorHoldsTheSideArmsOnly) {
    std::set<std::string> on_top;
    for (tutorial::Booth const& b : tutorial::booths()) {
        MapZone const& z = boothZoneOf(b);
        if (onFloor(z, k_floor_tops.back())) on_top.insert(z.name);
    }
    EXPECT_EQ(on_top,
              (std::set<std::string>{"booth_pistol", "booth_revolver", "booth_shotgun",
                                     "booth_thumper", "booth_impaler_xs", "booth_imploder_xs"}));
}

// Criterion: the ground cluster under the medium floor, columns by payload, rows by chassis.
TEST(TutorialMapGalleryTest, TheGroundThrowablesFormAGridByPayloadAndChassisUnderTheMediumFloor) {
    using W = weapon::WeaponType;
    // Columns west to east; within each, rows north to south.
    std::array<std::array<W, 5>, 4> const grid = {{
        {W::k_ground_mine_explosive, W::k_mine_explosive, W::k_grenade_sticky_explosive,
         W::k_grenade_impact_explosive, W::k_grenade_bouncy_explosive},
        {W::k_ground_mine_impulse, W::k_mine_impulse, W::k_grenade_sticky_impulse,
         W::k_grenade_impact_impulse, W::k_grenade_bouncy_impulse},
        {W::k_ground_mine_shock, W::k_mine_shock, W::k_grenade_sticky_shock,
         W::k_grenade_impact_shock, W::k_grenade_bouncy_shock},
        {W::k_ground_mine_rubber, W::k_mine_rubber, W::k_grenade_sticky_rubber,
         W::k_grenade_impact_rubber, W::k_grenade_bouncy_rubber},
    }};
    constexpr double k_line_mm = 300.0;  // "one column" / "one row": within 0.3 m
    std::array<double, 4> column_x{};
    for (std::size_t c = 0; c < grid.size(); ++c) {
        column_x[c] = boxCentre(weaponBoothZone(grid[c][0])).x_mm;
        for (std::size_t r = 0; r < grid[c].size(); ++r) {
            MapZone const& z = weaponBoothZone(grid[c][r]);
            EXPECT_TRUE(onFloor(z, k_lowland_z)) << z.name;
            EXPECT_NEAR(boxCentre(z).x_mm, column_x[c], k_line_mm) << z.name;
            double const row_y = boxCentre(weaponBoothZone(grid[0][r])).y_mm;
            EXPECT_NEAR(boxCentre(z).y_mm, row_y, k_line_mm) << z.name;
            if (r > 0) {
                EXPECT_LT(boxCentre(z).y_mm, boxCentre(weaponBoothZone(grid[c][r - 1])).y_mm)
                    << z.name << " south of the row before";
            }
        }
        if (c > 0) EXPECT_GT(column_x[c], column_x[c - 1]) << "column " << c;
    }
    StructurePrimitive const medium = stripFloorAt(k_floor_tops[1]);
    double const mid_x = (column_x.front() + column_x.back()) / 2.0;
    EXPECT_NEAR(mid_x, medium.center_x_mm, 1000.0) << "x-centred under the medium floor";
    RegionAabbMm const north =
        planShapeAabbMm(weaponBoothZone(grid[0][0]).footprint, tutorialMap().region_points);
    EXPECT_LE(north.max_y_mm, medium.center_y_mm - medium.half_y_mm)
        << "the north row south of the medium floor's edge";

    double const bouncy_y = boxCentre(weaponBoothZone(grid[0][4])).y_mm;
    MapZone const& melee = weaponBoothZone(W::k_sword);
    MapZone const& baton = weaponBoothZone(W::k_shock_baton);
    EXPECT_LT(boxCentre(melee).y_mm, bouncy_y);
    EXPECT_LT(boxCentre(baton).y_mm, bouncy_y);
    EXPECT_NEAR(boxCentre(melee).x_mm, column_x[1], k_line_mm) << "melee in the impulse column";
    EXPECT_NEAR(boxCentre(baton).x_mm, column_x[2], k_line_mm) << "baton in the shock column";
}

// Criterion: the west line, north to south, against the west wall in front of the large floor.
TEST(TutorialMapGalleryTest, TheWestLineRunsFromTheProtectorToTheArmGunsAlongTheWestWall) {
    using W = weapon::WeaponType;
    std::vector<MapZone const*> line = {
        &weaponBoothZone(W::k_protector), &weaponBoothZone(W::k_marker),
        &weaponBoothZone(W::k_railgun), &weaponBoothZone(W::k_grapple)};
    std::size_t arm_booths = 0;
    for (tutorial::Booth const& b : tutorial::booths()) {
        if (b.kind != tutorial::BoothKind::k_arm_weapon) continue;
        line.push_back(&boothZoneOf(b));
        ++arm_booths;
    }
    EXPECT_GT(arm_booths, 0U);
    StructurePrimitive const large = stripFloorAt(k_floor_tops[0]);
    double const west_face = large.center_x_mm - large.half_x_mm;  // the hall's west inner face
    for (std::size_t i = 0; i < line.size(); ++i) {
        MapZone const& z = *line[i];
        EXPECT_TRUE(onFloor(z, k_lowland_z)) << z.name;
        RegionAabbMm const a = planShapeAabbMm(z.footprint, tutorialMap().region_points);
        EXPECT_GE(a.min_x_mm, west_face) << z.name;
        EXPECT_LE(boxCentre(z).x_mm - west_face, 5000.0) << z.name << " within 5 m of the wall";
        if (i > 0) EXPECT_LT(boxCentre(z).y_mm, boxCentre(*line[i - 1]).y_mm) << z.name;
    }
    RegionAabbMm const first = planShapeAabbMm(line[0]->footprint, tutorialMap().region_points);
    EXPECT_LE(first.max_y_mm, large.center_y_mm - large.half_y_mm) << "south of the large floor";
    EXPECT_LE(first.max_x_mm, large.center_x_mm + large.half_x_mm) << "in front of it";
}

// Every arm booth's name tag carries "UTILITY ARM:" (the developer's wording); no other sign has a
// prefix.
TEST(TutorialMapSignsTest, OnlyTheArmBoothNameTagsCarryTheUtilityArmPrefix) {
    std::size_t arm_booths = 0;
    for (tutorial::Booth const& b : tutorial::booths()) {
        if (b.kind == tutorial::BoothKind::k_arm_weapon) ++arm_booths;
    }
    std::size_t prefixed = 0;
    for (MapSign const& s : tutorialMap().signs) {
        bool const name_sign = s.content.source == SignSource::k_weapon_name ||
                               s.content.source == SignSource::k_suit_name;
        if (!name_sign || s.content.text.empty()) continue;
        ++prefixed;
        EXPECT_EQ(s.content.text, "UTILITY ARM:");
        ASSERT_EQ(s.content.source, SignSource::k_weapon_name);
        EXPECT_EQ(weapon::category(s.content.weapon), weapon::WeaponCategoryType::k_small)
            << weapon::name(s.content.weapon);
        RegionPoint const c =
            zoneCentre("booth_arm_" + std::string(weapon::name(s.content.weapon)));
        EXPECT_LE(std::hypot(s.x_mm - c.x_mm, s.y_mm - c.y_mm), k_booth_sign_reach_mm)
            << "beside its own arm booth";
    }
    EXPECT_EQ(prefixed, arm_booths);
}

// -- Armory gallery: the pipe's extension and the niche ----------------------------------------

/// \brief The arcs on the pipe's line (within 1 m in plan) beyond B, away from A.
std::vector<StructurePrimitive> pipeExtensionArcs() {
    double const ex = k_pipe_b[0] - k_pipe_a[0];
    double const ey = k_pipe_b[1] - k_pipe_a[1];
    double const len2 = ex * ex + ey * ey;
    std::vector<StructurePrimitive> out;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_arc) continue;
        double const x = st.center_x_mm / 1000.0;
        double const y = st.center_y_mm / 1000.0;
        double const t = ((x - k_pipe_a[0]) * ex + (y - k_pipe_a[1]) * ey) / len2;
        if (t <= 1.0 || t > 1.2) continue;
        if (std::hypot(x - (k_pipe_a[0] + t * ex), y - (k_pipe_a[1] + t * ey)) <= 1.0) {
            out.push_back(st);
        }
    }
    return out;
}

TEST(TutorialMapGalleryTest, ThePipeContinuesIntoTheHouseOpenBelowAtBsHeight) {
    std::vector<StructurePrimitive> const ext = pipeExtensionArcs();
    ASSERT_FALSE(ext.empty()) << "an extension past B";
    StructurePrimitive const top = stripFloorAt(k_floor_tops.back());
    double const top_mm = top.center_z_mm + top.half_z_mm;
    for (StructurePrimitive const& arc : ext) {
        EXPECT_NEAR(arc.center_z_mm / 1000.0, k_pipe_b[2], 0.01) << "axis z equals B's";
        EXPECT_NEAR(arc.center_z_mm - arc.radius_mm, top_mm, 1.0) << "floor flush with the top";
        EXPECT_TRUE(arc.arc_concave);
        double const open = openCentreDeg(arc);
        EXPECT_TRUE(open < 1e-3 || open > 360.0 - 1e-3) << "open quarter at 6 o'clock: " << open;
        EXPECT_LT(arc.center_x_mm / 1000.0, k_sw_x1) << "inside the house";
    }
    // The extension's top is closed: its shell is solid at the crown, straight above the axis.
    StructurePrimitive const& a = ext.front();
    bool crown = false;
    for (double dz = -300.0; dz <= 300.0; dz += 25.0) {
        crown = crown || solidAt(a.center_x_mm / 1000.0, a.center_y_mm / 1000.0,
                                 (a.center_z_mm + a.radius_mm + dz) / 1000.0);
    }
    EXPECT_TRUE(crown);
}

TEST(TutorialMapGalleryTest, TheBallLauncherBoothLiesInTheNicheBehindTheNorthWall) {
    MapZone const& z = weaponBoothZone(weapon::WeaponType::k_ball_launcher);
    ASSERT_TRUE(z.z_span.has_value());
    EXPECT_GT(z.z_span->min_mm / 1000.0, k_floor_tops.back());
    RegionPoint const c = boxCentre(z);
    EXPECT_GT(c.y_mm / 1000.0, k_sw_y1 - 1.0) << "north of the north wall's inner face";
    // Reachable from the hall: open from the booth's centre straight south through the wall.
    double const z_mid = z.z_span->min_mm / 1000.0 + 1.0;
    for (double y = c.y_mm / 1000.0; y >= k_sw_y1 - 2.0; y -= 0.25) {
        EXPECT_FALSE(solidAt(c.x_mm / 1000.0, y, z_mid)) << "y " << y;
    }
}

// Every suit standing on the top floor below the niche's opening reaches the ball launcher booth
// with a jump and a measured jet.
TEST(TutorialMapPhysicsTest, EverySuitReachesTheNicheBoothFromTheTopFloor) {
    MapZone const& zone = weaponBoothZone(weapon::WeaponType::k_ball_launcher);
    ASSERT_TRUE(zone.z_span.has_value());
    double const niche_floor_m = zone.z_span->min_mm / 1000.0;
    RegionPoint const target = boxCentre(zone);
    double const wall_face_m = k_sw_y1 - 1.0;  // the north wall's inner face
    for (suit::SuitType suit : k_suits) {
        bool reached = false;
        std::string tried;
        // West of the pipe extension's end, 1.2 m off the wall's face, on the top floor.
        for (double const start_x : {-7.6, -7.9}) {
            course_dims::Maneuver m;
            m.suit = suit;
            m.feet_x_mm = toMm(start_x);
            m.feet_y_mm = toMm(wall_face_m - 1.2);
            m.feet_z_mm = toMm(k_floor_tops.back() + 0.05);
            m.max_ticks = 400;
            std::vector<course_dims::Sample> const samples = course_dims::runScripted(
                tutorialMap(), m, [&](std::int32_t t, course_dims::Sample const& last) {
                    PlayerInputState in;
                    double const z = static_cast<double>(last.z_mm) / 1000.0;
                    double const vz = std::max(0.0, static_cast<double>(last.vz_mm_s) / 1000.0);
                    in.controls.view_yaw =
                        yawToQuantum(std::atan2(target.y_mm - static_cast<double>(last.y_mm),
                                                target.x_mm - static_cast<double>(last.x_mm)));
                    in.intents.jump_pressed = t == 0;
                    if (z + vz * vz / 19.6 < niche_floor_m + 0.8) {
                        in.controls.jet_held = true;
                        in.controls.thrust_z = 1;
                    }
                    in.controls.move_forward = z > niche_floor_m + 0.1;
                    return in;
                });
            bool const in_zone =
                std::any_of(samples.begin(), samples.end(), [&](course_dims::Sample const& s) {
                    return mapZoneContains(tutorialMap(), zone, static_cast<double>(s.x_mm),
                                           static_cast<double>(s.y_mm),
                                           static_cast<double>(s.z_mm));
                });
            reached = reached || in_zone;
            tried += " x" + std::to_string(start_x) + (in_zone ? " ok" : " miss") + " end " +
                     std::to_string(samples.back().x_mm) + "," +
                     std::to_string(samples.back().y_mm) + "," +
                     std::to_string(samples.back().z_mm) + ";";
        }
        EXPECT_TRUE(reached) << "suit " << static_cast<int>(suit) << tried;
    }
}

// -- The hill over the tunnel ----------------------------------------------------------------

/// \brief Half the width of the tunnel's bounded layer pair footprint, metres, as the generator
///   builds it: the cavity's half width plus two 2 m cells, less 1 m.
constexpr double k_roof_half_m = k_tunnel_half_w + 2.0 * 2.0 - 1.0;

/// \brief Walks `suit` on the surface at y `y_m` from `from_x_m` toward `to_x_m` (forward, view
///   along x) and returns every sample.
std::vector<course_dims::Sample> walkAlongX(suit::SuitType suit, double y_m, double from_x_m,
                                            double to_x_m) {
    course_dims::Maneuver m;
    m.suit = suit;
    m.feet_x_mm = toMm(from_x_m);
    m.feet_y_mm = toMm(y_m);
    m.feet_z_mm = toMm(topLayer(tutorialMap(), from_x_m, y_m) + 0.5);
    m.yaw = yawToQuantum(to_x_m > from_x_m ? 0.0 : std::numbers::pi);
    m.max_ticks = 1500;
    return course_dims::runScripted(tutorialMap(), m,
                                    [&](std::int32_t, course_dims::Sample const&) {
                                        PlayerInputState in;
                                        in.controls.view_yaw = m.yaw;
                                        in.controls.move_forward = true;
                                        return in;
                                    });
}

/// \brief Every suit walking on the hill over the tunnel crosses the roof in both directions
///   without being stopped where the pair's floor layer dives under the roof slab.
TEST(TutorialMapPhysicsTest, EverySuitWalksAcrossTheHillOverTheTunnelBothWays) {
    constexpr double k_y = 135.0;
    double const west = k_tunnel_x - 14.0;
    double const east = k_tunnel_x + 14.0;
    ASSERT_GT(west, -k_map_half_x);
    ASSERT_GT(k_y, k_tunnel_y0);
    ASSERT_LT(k_y, k_tunnel_y1);
    for (suit::SuitType const suit : k_suits) {
        for (bool const eastward : {true, false}) {
            double const from = eastward ? west : east;
            double const to = eastward ? east : west;
            std::vector<course_dims::Sample> const samples = walkAlongX(suit, k_y, from, to);
            ASSERT_FALSE(samples.empty());
            bool crossed = false;
            double slowest = 1e9;
            for (course_dims::Sample const& s : samples) {
                double const x = static_cast<double>(s.x_mm) / 1000.0;
                if (eastward ? x > to : x < to) {
                    crossed = true;
                    break;
                }
                if (std::abs(x - k_tunnel_x) < k_roof_half_m) {
                    slowest = std::min(slowest, std::hypot(static_cast<double>(s.vx_mm_s),
                                                           static_cast<double>(s.vy_mm_s)) /
                                                    1000.0);
                    EXPECT_GT(static_cast<double>(s.z_mm) / 1000.0, k_ceiling_z)
                        << "suit " << static_cast<int>(suit) << " under the roof at x " << x;
                }
            }
            EXPECT_TRUE(crossed) << "suit " << static_cast<int>(suit) << " eastward " << eastward
                                 << " ended at x " << samples.back().x_mm;
            EXPECT_GE(slowest, 1.0)
                << "suit " << static_cast<int>(suit) << " eastward " << eastward;
        }
    }
}

}  // namespace
}  // namespace unbound
