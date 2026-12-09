/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubd_drop.map.ubd (acceptance criteria 17 to 21), checked as relations:
// the play circle and the structure census use the documented numbers; tower heights are
// read from one rest level (corner top - 10 m); footprints are sampled on a 0.25 m grid. No tower
// or sphere centre is pinned -- maps are retuned by hand. The map holds two spawn zones, team 1
// covering the play circle's southern fifth and team 2 its northern fifth, each inside the circle,
// its arc 2 m inside the wall. The spawn tests check the bands as relations and spawn every suit
// through selectSpawn for both teams, letting it stand 100 ticks with no input.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_grid_mm = 250.0;
constexpr double k_tol_mm = 1.0;  // authored structure numbers

GameMap const& dropMap() {
    static GameMap const k_map = loadMap("maps/ubd_drop.map.ubd");
    return k_map;
}

double terrainAt(double x_mm, double y_mm) {
    return sampleGround(dropMap(), x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
}

double topOf(StructurePrimitive const& s) { return s.center_z_mm + s.half_z_mm; }
double baseOf(StructurePrimitive const& s) { return s.center_z_mm - s.half_z_mm; }
double rhoOf(StructurePrimitive const& s) { return std::hypot(s.center_x_mm, s.center_y_mm); }

// Azimuth from +x counter-clockwise, rounded to the nearest 15 degrees, in [0, 360).
int azimuth15(StructurePrimitive const& s) {
    double deg = std::atan2(s.center_y_mm, s.center_x_mm) * 180.0 / std::numbers::pi;
    int const a = static_cast<int>(std::lround(deg / 15.0)) * 15;
    return ((a % 360) + 360) % 360;
}

struct Census {
    std::vector<StructurePrimitive> corners;
    std::vector<StructurePrimitive> inner;
    std::vector<StructurePrimitive> outer;
    std::vector<StructurePrimitive> big_spheres;
    std::vector<StructurePrimitive> small_spheres;
};

// Rings by distance from the centre: frusta inside 100 m are the inner ring, beyond 150 m a corner
// tower, the rest the outer ring. The thresholds only separate the classes; the ring radii
// themselves are checked as relations below.
Census const& census() {
    static Census const k_census = [] {
        Census c;
        for (StructurePrimitive const& s : dropMap().structures) {
            if (s.kind == StructureKind::k_frustum) {
                double const rho = rhoOf(s);
                if (rho > 150000.0) {
                    c.corners.push_back(s);
                } else if (rho < 100000.0) {
                    c.inner.push_back(s);
                } else {
                    c.outer.push_back(s);
                }
            } else if (s.kind == StructureKind::k_sphere) {
                (s.radius_mm > 2000.0 ? c.big_spheres : c.small_spheres).push_back(s);
            }
        }
        return c;
    }();
    return k_census;
}

double cornerTop() {
    EXPECT_FALSE(census().corners.empty());
    return census().corners.empty() ? 0.0 : topOf(census().corners.front());
}

// (min, max) of the terrain on the 0.25 m grid inside `radius_mm` of (cx, cy).
std::pair<double, double> terrainRangeInDisc(double cx, double cy, double radius_mm) {
    double lo = std::numeric_limits<double>::infinity();
    double hi = -std::numeric_limits<double>::infinity();
    for (double dx = -radius_mm; dx <= radius_mm; dx += k_grid_mm) {
        for (double dy = -radius_mm; dy <= radius_mm; dy += k_grid_mm) {
            if (dx * dx + dy * dy > radius_mm * radius_mm) continue;
            double const h = terrainAt(cx + dx, cy + dy);
            lo = std::min(lo, h);
            hi = std::max(hi, h);
        }
    }
    return {lo, hi};
}

// --- what the map holds ---

// A play circle of 200 m radius.
TEST(DropMapTest, PlayAreaIsTheTwoHundredMetreCircleAtTheCentre) {
    ASSERT_TRUE(dropMap().play_bounds.has_value());
    EXPECT_EQ(dropMap().play_bounds->shape, PlayBoundsShape::k_circle);
    EXPECT_DOUBLE_EQ(dropMap().play_bounds->center_x_mm, 0.0);
    EXPECT_DOUBLE_EQ(dropMap().play_bounds->center_y_mm, 0.0);
    EXPECT_DOUBLE_EQ(dropMap().play_bounds->radius_mm, 200000.0);
    EXPECT_EQ(effectivePlayBounds(dropMap()), *dropMap().play_bounds);
}

TEST(DropMapTest, HoldsFourCornerTowersWithTheirDocumentedRadii) {
    ASSERT_EQ(census().corners.size(), 4u);
    for (StructurePrimitive const& s : census().corners) {
        EXPECT_NEAR(s.top_radius_mm, 5000.0, k_tol_mm);
        EXPECT_NEAR(s.radius_mm, 6000.0, k_tol_mm);
    }
    // One per quadrant.
    int quadrants = 0;
    for (StructurePrimitive const& s : census().corners) {
        quadrants |= 1 << ((s.center_x_mm > 0 ? 1 : 0) + (s.center_y_mm > 0 ? 2 : 0));
    }
    EXPECT_EQ(quadrants, 0b1111);
}

TEST(DropMapTest, CornerTowersStandOneMetreInsideTheCircleBeyondBothRings) {
    ASSERT_TRUE(dropMap().play_bounds.has_value());
    double const r = dropMap().play_bounds->radius_mm;
    double outer_max = 0.0;
    for (StructurePrimitive const& s : census().outer) outer_max = std::max(outer_max, rhoOf(s));
    double inner_max = 0.0;
    for (StructurePrimitive const& s : census().inner) inner_max = std::max(inner_max, rhoOf(s));
    double outer_min = std::numeric_limits<double>::infinity();
    for (StructurePrimitive const& s : census().outer) outer_min = std::min(outer_min, rhoOf(s));
    EXPECT_LT(inner_max, outer_min);
    for (StructurePrimitive const& s : census().corners) {
        EXPECT_NEAR(rhoOf(s), r - 1000.0, k_tol_mm);
        EXPECT_GT(rhoOf(s), outer_max);
    }
}

// Each ring is one circle of towers; the ring towers are 0.5 m wider than a 1 m top
// radius and narrower than the corner towers.
TEST(DropMapTest, HoldsTwoRingsOfTwelveNarrowTowersAlternatingAtFifteenDegrees) {
    ASSERT_EQ(census().inner.size(), 12u);
    ASSERT_EQ(census().outer.size(), 12u);
    ASSERT_FALSE(census().corners.empty());
    double const corner_top_r = census().corners.front().top_radius_mm;
    std::vector<int> inner_az;
    std::vector<int> outer_az;
    auto check_ring = [&](std::vector<StructurePrimitive> const& ring, std::vector<int>& az) {
        double const rho0 = rhoOf(ring.front());
        for (StructurePrimitive const& s : ring) {
            EXPECT_NEAR(rhoOf(s), rho0, k_tol_mm);
            EXPECT_NEAR(s.top_radius_mm, 1500.0, k_tol_mm);
            EXPECT_GE(s.radius_mm, s.top_radius_mm);
            EXPECT_LT(s.radius_mm, corner_top_r);
            az.push_back(azimuth15(s));
        }
    };
    check_ring(census().inner, inner_az);
    check_ring(census().outer, outer_az);
    std::ranges::sort(inner_az);
    std::ranges::sort(outer_az);
    std::vector<int> want_outer;
    std::vector<int> want_inner;
    for (int a = 0; a < 360; a += 30) {
        want_outer.push_back(a);  // includes 90 = north
        want_inner.push_back(a + 15);
    }
    EXPECT_EQ(outer_az, want_outer);
    EXPECT_EQ(inner_az, want_inner);
}

TEST(DropMapTest, HoldsOneBigSphereAboveTheCentreAndSixteenSmallOnes) {
    ASSERT_EQ(census().big_spheres.size(), 1u);
    StructurePrimitive const& big = census().big_spheres.front();
    EXPECT_NEAR(big.radius_mm, 3000.0, k_tol_mm);
    EXPECT_NEAR(big.center_x_mm, 0.0, k_tol_mm);
    EXPECT_NEAR(big.center_y_mm, 0.0, k_tol_mm);
    ASSERT_EQ(census().small_spheres.size(), 16u);
    for (StructurePrimitive const& s : census().small_spheres) {
        EXPECT_NEAR(s.radius_mm, 1000.0, k_tol_mm);
    }
    EXPECT_EQ(dropMap().structures.size(), 45u);
}

TEST(DropMapTest, HoldsOneSpawnZonePerTeam) {
    ASSERT_EQ(dropMap().spawn_zones.size(), 2u);
    // One per team; the order of the zones in the map is not part of the contract.
    std::vector<int> teams;
    for (SpawnZone const& z : dropMap().spawn_zones) teams.push_back(z.team_id);
    std::ranges::sort(teams);
    EXPECT_EQ(teams, (std::vector<int>{1, 2}));
}

// --- tower heights from one rest level ---

TEST(DropMapTest, AllCornerTopsAreEqual) {
    for (StructurePrimitive const& s : census().corners) {
        EXPECT_NEAR(topOf(s), cornerTop(), k_tol_mm);
    }
}

TEST(DropMapTest, ThePeakTerrainIsTenMetresAboveTheCornerTops) {
    double peak = -std::numeric_limits<double>::infinity();
    double const r = effectivePlayBounds(dropMap()).radius_mm;
    for (double x = -r; x <= r; x += 1000.0) {
        for (double y = -r; y <= r; y += 1000.0) {
            if (x * x + y * y > r * r) continue;
            peak = std::max(peak, terrainAt(x, y));
        }
    }
    // Heightfield quantization and the 1 m search grid near the rounded peak.
    EXPECT_NEAR(peak - cornerTop(), 10000.0, 50.0);
}

void expectRingHeights(std::vector<StructurePrimitive> const& ring, std::vector<int> const& lowest,
                       std::vector<int> const& highest) {
    double lo = std::numeric_limits<double>::infinity();
    double hi = -std::numeric_limits<double>::infinity();
    for (StructurePrimitive const& s : ring) {
        lo = std::min(lo, topOf(s));
        hi = std::max(hi, topOf(s));
    }
    // The highest ring tops sit 25 m above the lowest.
    EXPECT_NEAR(hi - lo, 25000.0, k_tol_mm);
    EXPECT_NEAR(lo, cornerTop() - 15000.0, k_tol_mm);
    for (StructurePrimitive const& s : ring) {
        int const az = azimuth15(s);
        if (std::ranges::find(lowest, az) != lowest.end()) {
            EXPECT_NEAR(topOf(s), lo, k_tol_mm) << "azimuth " << az;
        }
        if (std::ranges::find(highest, az) != highest.end()) {
            EXPECT_NEAR(topOf(s), hi, k_tol_mm) << "azimuth " << az;
        }
    }
}

TEST(DropMapTest, OuterRingIsLowestNorthAndSouthHighestEastAndWest) {
    expectRingHeights(census().outer, {90, 270}, {0, 180});
}

TEST(DropMapTest, InnerRingIsLowestNearEastAndWestHighestNearNorthAndSouth) {
    expectRingHeights(census().inner, {15, 345, 165, 195}, {75, 105, 255, 285});
}

// --- no tower under water ---

TEST(DropMapTest, EveryTowerTopClearsItsFootprintAndItsBaseIsBuried) {
    for (auto const* ring : {&census().corners, &census().inner, &census().outer}) {
        for (StructurePrimitive const& s : *ring) {
            auto const [lo, hi] = terrainRangeInDisc(s.center_x_mm, s.center_y_mm, s.radius_mm);
            EXPECT_GE(topOf(s) - hi, 2000.0) << s.center_x_mm << "," << s.center_y_mm;
            EXPECT_LT(baseOf(s), lo) << s.center_x_mm << "," << s.center_y_mm;
        }
    }
}

// --- spawn zones: the outer fifths of the play circle ---

SpawnZone const& zoneOf(std::uint8_t team) {
    for (SpawnZone const& z : dropMap().spawn_zones) {
        if (z.team_id == team) return z;
    }
    ADD_FAILURE() << "no spawn zone for team " << int{team};
    return dropMap().spawn_zones.front();
}

// +1 for the northern team (2), -1 for the southern team (1).
double sideOf(std::uint8_t team) { return team == 2 ? 1.0 : -1.0; }

bool inZone(std::uint8_t team, double x_mm, double y_mm) {
    return pointInOrOnPlanShape(dropMap(), zoneOf(team).footprint, x_mm, y_mm);
}

TEST(DropMapTest, EverySpawnZoneVertexLiesInItsTeamsBandInsideTheCircle) {
    GameMap const& map = dropMap();
    double const r = map.play_bounds->radius_mm;
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        PlanShape const& fp = zoneOf(team).footprint;
        ASSERT_EQ(fp.shape, RegionShape::k_polygon);
        ASSERT_GE(fp.point_count, 3u);
        for (std::uint32_t i = 0; i < fp.point_count; ++i) {
            RegionPoint const& v = map.region_points[fp.first_point + i];
            EXPECT_GE(sideOf(team) * v.y_mm, 0.6 * r) << "team " << int{team};
            EXPECT_LE(std::hypot(v.x_mm, v.y_mm), r - 2000.0 + 1.0) << "team " << int{team};
        }
    }
}

TEST(DropMapTest, EachSpawnBandHoldsItsOpenWaterAndItsCornerTowerTops) {
    GameMap const& map = dropMap();
    double const r = map.play_bounds->radius_mm;
    double const x0 = std::sqrt((r - 2000.0) * (r - 2000.0) - 0.6 * r * 0.6 * r);
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        double const s = sideOf(team);
        EXPECT_TRUE(inZone(team, 0.0, s * (r - 10000.0))) << "team " << int{team};
        for (double const sx : {-1.0, 1.0}) {
            EXPECT_TRUE(inZone(team, sx * 0.6 * x0, s * (0.6 * r + 5000.0)))
                << "team " << int{team};
        }
        EXPECT_FALSE(inZone(team, 0.0, 0.0));
        EXPECT_FALSE(inZone(team, 0.0, s * 0.5 * r));
    }
    int towers = 0;
    for (StructurePrimitive const& t : census().corners) {
        if (std::abs(t.center_y_mm) < 0.6 * r) continue;
        ++towers;
        std::uint8_t const team = t.center_y_mm > 0.0 ? 2 : 1;
        // The arc runs 2 m inside the wall, the tower axis may sit just outside it; the point of
        // the tower top 3 m nearer the centre is inside the band.
        double const rho = rhoOf(t);
        double const k = (rho - 3000.0) / rho;
        EXPECT_TRUE(inZone(team, t.center_x_mm * k, t.center_y_mm * k))
            << t.center_x_mm << "," << t.center_y_mm;
    }
    EXPECT_EQ(towers, 4);
}

TEST(DropMapTest, SelectSpawnWithoutARequestLandsInTheTeamsBandAndStandsFor100Ticks) {
    GameMap const& map = dropMap();
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        for (suit::SuitType const t :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            SpawnPoint const p = selectSpawn(map, team, {}, 0.0, 0.0, {}, 0.0, std::nullopt);
            EXPECT_TRUE(inZone(team, p.x_mm, p.y_mm)) << "team " << int{team};
            double const surface =
                spawnSurfaceHeight(map, p.x_mm * mm, p.y_mm * mm).numerical_value_in(mm);

            WorldState world;
            world.rules.constraint = freeHeading();  // the 3D game
            PlayerState agent;
            agent.spawn.agent_id = 1;
            agent.spawn.team_id = team;
            agent.spawn.suit_type = t;
            agent.live.vitals.energy = suit::describe(t).energy;
            agent.live.vitals.armor = suit::describe(t).armor;
            agent.live.body.position =
                Vec3Point<ExactLength>{static_cast<std::int64_t>(std::llround(p.x_mm)) * mm,
                                       static_cast<std::int64_t>(std::llround(p.y_mm)) * mm,
                                       static_cast<std::int64_t>(std::llround(surface)) * mm};
            agent.live.body.prev_position = agent.live.body.position;
            world.agents.push_back(agent);
            WorldInput input;
            input.agent_inputs = {PlayerInputState{}};
            for (int tick = 0; tick < 100; ++tick) {
                world = stepWorld(world, input, map);
                ASSERT_EQ(world.agents.size(), 1u);
                AgentBody const& b = world.agents[0].live.body;
                double const z = static_cast<double>(b.position.z.numerical_value_in(mm));
                double const x = static_cast<double>(b.position.x.numerical_value_in(mm));
                double const y = static_cast<double>(b.position.y.numerical_value_in(mm));
                EXPECT_NEAR(z, surface, 100.0)
                    << "team " << int{team} << " suit " << static_cast<int>(t) << " tick " << tick;
                EXPECT_LE(std::hypot(x, y), bounds.radius_mm + 1.0);
            }
        }
    }
}

TEST(DropMapTest, SelectSpawnHonoursARequestInsideTheBand) {
    GameMap const& map = dropMap();
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        for (double const x : {-50000.0, 50000.0}) {
            double const y = sideOf(team) * 150000.0;
            SpawnPoint const p = selectSpawn(map, team, {}, x, y, {}, 0.0, std::nullopt);
            EXPECT_DOUBLE_EQ(p.x_mm, x) << "team " << int{team};
            EXPECT_DOUBLE_EQ(p.y_mm, y) << "team " << int{team};
        }
    }
}

// --- spheres ---

TEST(DropMapTest, BigSphereBottomIsAboveThePeakTerrain) {
    ASSERT_EQ(census().big_spheres.size(), 1u);
    StructurePrimitive const& big = census().big_spheres.front();
    auto const [lo, hi] = terrainRangeInDisc(big.center_x_mm, big.center_y_mm, big.radius_mm);
    EXPECT_GT(big.center_z_mm - big.radius_mm, hi);
}

TEST(DropMapTest, EverySmallSphereFloatsAboveTheTerrainAndClearsEveryTower) {
    for (StructurePrimitive const& sp : census().small_spheres) {
        auto const [lo, hi] = terrainRangeInDisc(sp.center_x_mm, sp.center_y_mm, sp.radius_mm);
        EXPECT_GT(sp.center_z_mm - sp.radius_mm, hi) << sp.center_x_mm << "," << sp.center_y_mm;
        // No point of the sphere (surface samples and the centre) lies inside a tower.
        for (int lat = -6; lat <= 6; ++lat) {
            double const phi = lat * std::numbers::pi / 12.0;
            for (int lon = 0; lon < 24; ++lon) {
                double const th = lon * std::numbers::pi / 12.0;
                Vec3<double> const p{sp.center_x_mm + sp.radius_mm * std::cos(phi) * std::cos(th),
                                     sp.center_y_mm + sp.radius_mm * std::cos(phi) * std::sin(th),
                                     sp.center_z_mm + sp.radius_mm * std::sin(phi)};
                for (auto const* ring : {&census().corners, &census().inner, &census().outer}) {
                    for (StructurePrimitive const& t : *ring) {
                        EXPECT_FALSE(structureContainsPoint(t, p))
                            << "sphere at " << sp.center_x_mm << "," << sp.center_y_mm;
                    }
                }
            }
        }
    }
}

// --- the wedge where a corner tower meets the play circle ---
// step() documents that a structure push-out resolved after the play-area clamp in the same tick
// is not re-clamped, so a body driven into the wedge between a corner tower and the circle wall
// may end a tick outside the circle, by an amount the contract does not bound. This is a report,
// not an assertion: it runs every suit into every wedge (each run must keep its agent) and
// records how many ticks ended outside and the worst excess.
TEST(DropMapTest, SkiingIntoTheCornerTowerWedgeReportsAnyOvershoot) {
    GameMap const& map = dropMap();
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    double const r = bounds.radius_mm;
    double worst_mm = 0.0;
    int ticks_outside = 0;
    for (StructurePrimitive const& tower : census().corners) {
        double const tower_az = std::atan2(tower.center_y_mm, tower.center_x_mm);
        for (double const side : {-1.0, 1.0}) {
            // The wedge azimuth: walk along the wall away from the tower until the base footprint
            // does not reach it.
            double wedge = tower_az;
            for (int k = 0; k < 2000; ++k) {
                double const az = tower_az + side * k * 1e-4;
                if (std::hypot(r * std::cos(az) - tower.center_x_mm,
                               r * std::sin(az) - tower.center_y_mm) > tower.radius_mm) {
                    wedge = az;
                    break;
                }
            }
            for (double const back_deg : {2.0, 5.0, 10.0}) {
                for (suit::SuitType const t :
                     {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
                    double const start_az = wedge + side * back_deg * std::numbers::pi / 180.0;
                    double const sx = (r - 3000.0) * std::cos(start_az);
                    double const sy = (r - 3000.0) * std::sin(start_az);
                    double const tx = r * std::cos(wedge);
                    double const ty = r * std::sin(wedge);
                    double const len = std::hypot(tx - sx, ty - sy);
                    WorldState world;
                    world.rules.constraint = freeHeading();
                    PlayerState agent;
                    agent.spawn.agent_id = 1;
                    agent.spawn.suit_type = t;
                    agent.live.vitals.energy = suit::describe(t).energy;
                    agent.live.vitals.armor = suit::describe(t).armor;
                    agent.live.body.position = Vec3Point<ExactLength>{
                        static_cast<std::int64_t>(std::llround(sx)) * mm,
                        static_cast<std::int64_t>(std::llround(sy)) * mm,
                        static_cast<std::int64_t>(std::llround(terrainAt(sx, sy) + 50.0)) * mm};
                    agent.live.body.prev_position = agent.live.body.position;
                    agent.live.body.velocity = Vec3<ExactSpeed>{
                        static_cast<std::int64_t>(std::llround(40000.0 * (tx - sx) / len)) *
                            (mm / s),
                        static_cast<std::int64_t>(std::llround(40000.0 * (ty - sy) / len)) *
                            (mm / s),
                        0 * (mm / s)};
                    world.agents.push_back(agent);
                    PlayerInputState in;
                    in.controls.ski_held = true;
                    WorldInput input;
                    input.agent_inputs = {in};
                    for (int tick = 0; tick < 120; ++tick) {
                        world = stepWorld(world, input, map);
                        ASSERT_EQ(world.agents.size(), 1u);
                        AgentBody const& b = world.agents[0].live.body;
                        double const x = static_cast<double>(b.position.x.numerical_value_in(mm));
                        double const y = static_cast<double>(b.position.y.numerical_value_in(mm));
                        if (!boundsContain(bounds, x, y)) {
                            ++ticks_outside;
                            worst_mm = std::max(worst_mm, std::hypot(x, y) - r);
                        }
                    }
                }
            }
        }
    }
    RecordProperty("ticks_outside", ticks_outside);
    RecordProperty("worst_excess_mm", std::to_string(worst_mm));
    std::cout << "corner wedge: " << ticks_outside << " ticks outside, worst " << worst_mm
              << " mm\n";
}

// The map's one objective is a MERC (team 0) flag stand on the apex of the sphere centred on the
// map's axis, read from that sphere rather than pinned.
TEST(DropMapTest, TheOnlyObjectiveIsAMercFlagStandOnTheAxisSpheresApex) {
    ASSERT_EQ(dropMap().objectives.size(), 1u);
    MapObjective const& stand = dropMap().objectives.front();
    EXPECT_EQ(stand.kind, ObjectiveKind::k_flag_stand);
    EXPECT_EQ(stand.team_id, 0);
    EXPECT_NEAR(stand.x_mm, 0.0, k_tol_mm);
    EXPECT_NEAR(stand.y_mm, 0.0, k_tol_mm);

    std::vector<StructurePrimitive> axis_spheres;
    for (StructurePrimitive const& s : dropMap().structures) {
        if (s.kind == StructureKind::k_sphere && rhoOf(s) <= k_tol_mm) axis_spheres.push_back(s);
    }
    ASSERT_EQ(axis_spheres.size(), 1u);
    StructurePrimitive const& sphere = axis_spheres.front();
    EXPECT_NEAR(stand.z_mm, sphere.center_z_mm + sphere.radius_mm, k_tol_mm);
}

}  // namespace
}  // namespace unbound
