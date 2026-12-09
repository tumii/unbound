/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The follower, the rollout and the stand lookup on flatFlagCourse, plus the spawn grid and seed
// family the search starts from.

#include "tools/route_search/route_run.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/route/route.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "tools/route_search/route_search.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

constexpr std::int64_t k_own_x = -400000;
constexpr std::int64_t k_enemy_x = 400000;
constexpr std::int32_t k_max_energy = 1000;

GameMap const& course() {
    static GameMap const* const k_map = new GameMap(flatFlagCourse());
    return *k_map;
}

RouteStands stands() { return *routeStands(course(), 1); }

/// A valid team-1 route on the course with `approach` waypoints and `ret` return waypoints.
Route makeRoute(std::vector<RouteWaypoint> approach, std::vector<RouteWaypoint> ret = {}) {
    Route r;
    r.map_name = "flat";
    r.spawn_x_mm = -500000;
    r.spawn_y_mm = 0;
    r.approach = std::move(approach);
    r.ret = std::move(ret);
    r.policies.resize(r.approach.size() + r.ret.size() + 2);
    return r;
}

/// A spawned team-1 body moved to (x, y, z) mm, at rest.
PlayerState agentAt(Route const& r, std::int64_t x, std::int64_t y, std::int64_t z) {
    PlayerState a =
        makeSpawnState(course(), static_cast<double>(r.spawn_x_mm),
                       static_cast<double>(r.spawn_y_mm), Loadout{r.suit, r.weapons}, fromNanos(0));
    a.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
    a.live.body.velocity = Vec3<ExactSpeed>{};
    a.live.vitals.energy = k_max_energy;
    return a;
}

std::uint16_t yawTo(std::int64_t fx, std::int64_t fy, std::int64_t tx, std::int64_t ty) {
    return yawToQuantum(std::atan2(static_cast<double>(ty - fy), static_cast<double>(tx - fx)));
}

int yawDelta(std::uint16_t a, std::uint16_t b) {
    return static_cast<int>(static_cast<std::int16_t>(static_cast<std::uint16_t>(b - a)));
}

// The k_high candidates, computed from legalSpawnGrid's documented rule: per serving zone, the
// fractions (2i+1)/16 of its bounding box on both axes (y outer, x inner), rounded to whole mm,
// kept where spawnPickAllowed accepts them.
std::vector<std::vector<RouteWaypoint>> legalFineGrid(GameMap const& map, std::uint8_t team) {
    std::vector<std::vector<RouteWaypoint>> zones;
    for (SpawnZone const& z : map.spawn_zones) {
        if (z.team_id != team && z.team_id != 0) continue;
        double x0 = 0.0;
        double x1 = 0.0;
        double y0 = 0.0;
        double y1 = 0.0;
        if (z.footprint.shape == RegionShape::k_circle) {
            x0 = z.footprint.center_x_mm - z.footprint.radius_mm;
            x1 = z.footprint.center_x_mm + z.footprint.radius_mm;
            y0 = z.footprint.center_y_mm - z.footprint.radius_mm;
            y1 = z.footprint.center_y_mm + z.footprint.radius_mm;
        } else if (z.footprint.shape == RegionShape::k_polygon && z.footprint.point_count > 0) {
            RegionPoint const& p0 = map.region_points[z.footprint.first_point];
            x0 = x1 = p0.x_mm;
            y0 = y1 = p0.y_mm;
            for (std::uint32_t k = 0; k < z.footprint.point_count; ++k) {
                RegionPoint const& p = map.region_points[z.footprint.first_point + k];
                x0 = std::min(x0, p.x_mm);
                x1 = std::max(x1, p.x_mm);
                y0 = std::min(y0, p.y_mm);
                y1 = std::max(y1, p.y_mm);
            }
        } else {
            continue;
        }
        std::vector<RouteWaypoint> legal;
        for (int j = 0; j < 8; ++j) {
            for (int i = 0; i < 8; ++i) {
                RouteWaypoint const w{std::llround(x0 + (x1 - x0) * (2 * i + 1) / 16.0),
                                      std::llround(y0 + (y1 - y0) * (2 * j + 1) / 16.0)};
                if (spawnPickAllowed(map, team, {}, static_cast<double>(w.x_mm),
                                     static_cast<double>(w.y_mm), {}, 0.0)) {
                    legal.push_back(w);
                }
            }
        }
        zones.push_back(std::move(legal));
    }
    return zones;
}

// routeStands

TEST(RouteStands, FlatCourseTeamOneOwnsTheNegativeSide) {
    std::optional<RouteStands> const s = routeStands(course(), 1);
    ASSERT_TRUE(s.has_value());
    EXPECT_LT(s->own.x_mm, 0);
    EXPECT_GT(s->enemy.x_mm, 0);
}

TEST(RouteStands, FlatCourseTeamTwoIsTheMirror) {
    std::optional<RouteStands> const one = routeStands(course(), 1);
    std::optional<RouteStands> const two = routeStands(course(), 2);
    ASSERT_TRUE(one.has_value());
    ASSERT_TRUE(two.has_value());
    EXPECT_GT(two->own.x_mm, 0);
    EXPECT_LT(two->enemy.x_mm, 0);
    EXPECT_EQ(two->own, one->enemy);
    EXPECT_EQ(two->enemy, one->own);
}

TEST(RouteStands, MapWithOneStandGivesNullopt) {
    GameMap map = flatFlagCourse();
    std::erase_if(map.objectives, [](MapObjective const& o) {
        return o.kind == ObjectiveKind::k_flag_stand && o.team_id == 2;
    });
    EXPECT_FALSE(routeStands(map, 1).has_value());
    EXPECT_FALSE(routeStands(map, 2).has_value());
}

// legalSpawnGrid

TEST(LegalSpawnGrid, FlatCoursePointsAreAllowedInsideTheirTeamCircle) {
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::vector<RouteWaypoint> const grid = legalSpawnGrid(course(), team);
        ASSERT_FALSE(grid.empty());
        RouteStands const s = *routeStands(course(), team);
        // The team's circle: 50 m radius, centred 100 m behind its own stand, outward along x.
        double const cx = static_cast<double>(s.own.x_mm) + (s.own.x_mm < 0 ? -100000.0 : 100000.0);
        for (RouteWaypoint const& p : grid) {
            EXPECT_TRUE(spawnPickAllowed(course(), team, {}, static_cast<double>(p.x_mm),
                                         static_cast<double>(p.y_mm), {}, 0.0));
            EXPECT_LE(std::hypot(static_cast<double>(p.x_mm) - cx, static_cast<double>(p.y_mm)),
                      50000.0);
        }
    }
}

TEST(LegalSpawnGrid, TeamsGetDisjointPoints) {
    std::vector<RouteWaypoint> const one = legalSpawnGrid(course(), 1);
    std::vector<RouteWaypoint> const two = legalSpawnGrid(course(), 2);
    for (RouteWaypoint const& p : one) {
        for (RouteWaypoint const& q : two) {
            EXPECT_NE(p, q);
        }
    }
}

TEST(LegalSpawnGrid, NoZoneForTheTeamGivesEmpty) {
    GameMap map = flatFlagCourse();
    std::erase_if(map.spawn_zones, [](SpawnZone const& z) { return z.team_id == 2; });
    EXPECT_TRUE(legalSpawnGrid(map, 2).empty());
    EXPECT_FALSE(legalSpawnGrid(map, 1).empty());
}

TEST(LegalSpawnGrid, DefaultGridIsEven) {
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_EQ(legalSpawnGrid(course(), team),
                  legalSpawnGrid(course(), team, SpawnGrid::k_even));
    }
}

TEST(LegalSpawnGrid, HighPointsAreAllowed) {
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::vector<RouteWaypoint> const grid = legalSpawnGrid(course(), team, SpawnGrid::k_high);
        ASSERT_FALSE(grid.empty());
        for (RouteWaypoint const& p : grid) {
            EXPECT_TRUE(spawnPickAllowed(course(), team, {}, static_cast<double>(p.x_mm),
                                         static_cast<double>(p.y_mm), {}, 0.0));
        }
    }
}

TEST(LegalSpawnGrid, HighKeepsTheDocumentedShareOfEachZonesLegalFinePoints) {
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::size_t expected = 0;
        for (std::vector<RouteWaypoint> const& legal : legalFineGrid(course(), team)) {
            expected += (legal.size() * 20 + 99) / 100;
        }
        EXPECT_EQ(legalSpawnGrid(course(), team, SpawnGrid::k_high).size(), expected)
            << "team " << int{team};
    }
}

TEST(LegalSpawnGrid, HighPointsAreLegalFinePoints) {
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::vector<RouteWaypoint> all;
        for (std::vector<RouteWaypoint> const& legal : legalFineGrid(course(), team)) {
            all.insert(all.end(), legal.begin(), legal.end());
        }
        for (RouteWaypoint const& p : legalSpawnGrid(course(), team, SpawnGrid::k_high)) {
            EXPECT_NE(std::find(all.begin(), all.end(), p), all.end())
                << "team " << int{team} << " (" << p.x_mm << ", " << p.y_mm << ")";
        }
    }
}

TEST(LegalSpawnGrid, HighOnLevelGroundIsTheFirstLegalPointsInGridOrder) {
    // The flat course has one height everywhere, so ties keep grid order (y outer, x inner).
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::vector<RouteWaypoint> expected;
        for (std::vector<RouteWaypoint> const& legal : legalFineGrid(course(), team)) {
            std::size_t const keep = (legal.size() * 20 + 99) / 100;
            expected.insert(expected.end(), legal.begin(),
                            legal.begin() + static_cast<std::ptrdiff_t>(keep));
        }
        EXPECT_EQ(legalSpawnGrid(course(), team, SpawnGrid::k_high), expected);
    }
}

TEST(LegalSpawnGrid, HighWithNoZoneForTheTeamGivesEmpty) {
    GameMap map = flatFlagCourse();
    std::erase_if(map.spawn_zones, [](SpawnZone const& z) { return z.team_id == 2; });
    EXPECT_TRUE(legalSpawnGrid(map, 2, SpawnGrid::k_high).empty());
    EXPECT_FALSE(legalSpawnGrid(map, 1, SpawnGrid::k_high).empty());
}

// seedRoutes

TEST(SeedRoutes, EachGridGives112SeedsPerSpawnPointInGridOrder) {
    for (SpawnGrid g : {SpawnGrid::k_even, SpawnGrid::k_high}) {
        std::vector<RouteWaypoint> const grid = legalSpawnGrid(course(), 1, g);
        std::vector<Route> const seeds =
            seedRoutes(course(), "flat", 1, suit::SuitType::k_light, g);
        ASSERT_EQ(seeds.size(), grid.size() * 112);
        for (std::size_t i = 0; i < seeds.size(); ++i) {
            EXPECT_EQ(seeds[i].spawn_x_mm, grid[i / 112].x_mm) << "seed " << i;
            EXPECT_EQ(seeds[i].spawn_y_mm, grid[i / 112].y_mm) << "seed " << i;
        }
    }
}

TEST(SeedRoutes, SizeIsGridTimes112AndEverySeedIsValid) {
    std::vector<RouteWaypoint> const grid = legalSpawnGrid(course(), 1);
    std::vector<Route> const seeds = seedRoutes(course(), "flat", 1, suit::SuitType::k_light);
    ASSERT_EQ(seeds.size(), grid.size() * 112);
    for (Route const& r : seeds) {
        EXPECT_TRUE(routeShapeValid(r));
        EXPECT_EQ(r.map_name, "flat");
        EXPECT_EQ(r.team, 1);
        EXPECT_EQ(r.suit, suit::SuitType::k_light);
        EXPECT_EQ(r.weapons, k_route_weapons);
        EXPECT_TRUE(r.ret.empty());
        EXPECT_EQ(r.limits, HumanLimits{});
    }
}

TEST(SeedRoutes, OrderFollowsTheDocumentedNesting) {
    std::vector<RouteWaypoint> const grid = legalSpawnGrid(course(), 1);
    std::vector<Route> const seeds = seedRoutes(course(), "flat", 1, suit::SuitType::k_light);
    ASSERT_GE(grid.size(), 2U);
    for (std::size_t i = 0; i < 112; ++i) {
        EXPECT_EQ(seeds[i].spawn_x_mm, grid[0].x_mm);
        EXPECT_EQ(seeds[i].spawn_y_mm, grid[0].y_mm);
    }
    EXPECT_EQ(seeds[112].spawn_x_mm, grid[1].x_mm);
    EXPECT_EQ(seeds[112].spawn_y_mm, grid[1].y_mm);

    RouteStands const s = stands();
    Route const& first = seeds[0];
    // lateral -0.45 of the 800 m stand distance, on p = (-u.y, u.x) = (0, 1): y = -360 m.
    ASSERT_EQ(first.approach.size(), 1U);
    EXPECT_LE(std::llabs(first.approach[0].x_mm - (s.own.x_mm + s.enemy.x_mm) / 2), 1);
    EXPECT_LE(std::llabs(first.approach[0].y_mm - (-360000)), 1);
    for (LegPolicy const& p : first.policies) {
        EXPECT_EQ(p, (LegPolicy{80, 30}));
    }
    EXPECT_EQ(first.enemy_arrive_dz_mm, 0);
    EXPECT_EQ(first.home_arrive_dz_mm, 0);

    // Innermost: arrive, then jump, then jet, then behind.
    EXPECT_EQ(seeds[1].enemy_arrive_dz_mm, 1500);
    EXPECT_EQ(seeds[1].home_arrive_dz_mm, 1500);
    EXPECT_EQ(seeds[2].policies[0].jump, LegJump::k_disc_45_behind);
    EXPECT_EQ(seeds[4].policies[0], (LegPolicy{60, 20}));
    EXPECT_EQ(seeds[8].approach.size(), 2U);
    EXPECT_EQ(seeds[16].approach[0].y_mm, seeds[0].approach[0].y_mm + 120000);
}

TEST(SeedRoutes, BehindZeroHasOneWaypointBehindFarHasTwo) {
    std::vector<Route> const seeds = seedRoutes(course(), "flat", 1, suit::SuitType::k_light);
    RouteStands const s = stands();
    ASSERT_EQ(seeds[0].approach.size(), 1U);
    ASSERT_EQ(seeds[8].approach.size(), 2U);
    EXPECT_EQ(seeds[8].policies.size(), 4U);
    // 100 m beyond the enemy stand along own -> enemy.
    EXPECT_LE(std::llabs(seeds[8].approach[1].x_mm - (s.enemy.x_mm + 100000)), 1);
    EXPECT_LE(std::llabs(seeds[8].approach[1].y_mm - s.enemy.y_mm), 1);
}

TEST(SeedRoutes, LateralZeroWaypointIsTheStandsMidpoint) {
    std::vector<Route> const seeds = seedRoutes(course(), "flat", 1, suit::SuitType::k_light);
    RouteStands const s = stands();
    Route const& mid = seeds[3 * 16];  // lateral index 3 = 0
    ASSERT_FALSE(mid.approach.empty());
    EXPECT_LE(std::llabs(mid.approach[0].x_mm - (s.own.x_mm + s.enemy.x_mm) / 2), 1);
    EXPECT_LE(std::llabs(mid.approach[0].y_mm - (s.own.y_mm + s.enemy.y_mm) / 2), 1);
}

TEST(SeedRoutes, ModesFamilyGives224SeedsPerSpawnPointAndEveryOneIsValid) {
    for (SpawnGrid g : {SpawnGrid::k_even, SpawnGrid::k_high}) {
        std::vector<RouteWaypoint> const grid = legalSpawnGrid(course(), 1, g);
        std::vector<Route> const seeds =
            seedRoutes(course(), "flat", 1, suit::SuitType::k_light, g, SeedFamily::k_modes);
        ASSERT_EQ(seeds.size(), grid.size() * 224);
        for (std::size_t i = 0; i < seeds.size(); ++i) {
            EXPECT_EQ(seeds[i].spawn_x_mm, grid[i / 224].x_mm) << "seed " << i;
            EXPECT_EQ(seeds[i].spawn_y_mm, grid[i / 224].y_mm) << "seed " << i;
            EXPECT_TRUE(routeShapeValid(seeds[i])) << "seed " << i;
        }
    }
}

TEST(SeedRoutes, PlainIsTheDefaultFamily) {
    EXPECT_EQ(seedRoutes(course(), "flat", 1, suit::SuitType::k_light),
              seedRoutes(course(), "flat", 1, suit::SuitType::k_light, SpawnGrid::k_even,
                         SeedFamily::k_plain));
}

/// The k_modes pattern `pattern`'s documented policy of `leg` on a seed whose last leg is `last`.
LegPolicy modesPattern(std::size_t pattern, std::size_t leg, std::size_t last, std::int32_t on,
                       std::int32_t off) {
    bool const end = leg == 0 || leg == last;
    LegPolicy p{on, off, LegMode::k_low, LegJump::k_none};
    if (pattern == 1 || (pattern == 2 && end)) p.mode = LegMode::k_high;
    if (pattern == 3 && end) p.jump = LegJump::k_disc_45_behind;
    return p;
}

TEST(SeedRoutes, ModesOrderPutsThePatternBetweenJetAndArrive) {
    std::vector<Route> const seeds = seedRoutes(course(), "flat", 1, suit::SuitType::k_light,
                                                SpawnGrid::k_even, SeedFamily::k_modes);
    ASSERT_GE(seeds.size(), 224U);
    // Innermost arrive (2), then pattern (4), then jet (2), then behind (2), then lateral.
    EXPECT_EQ(seeds[0].enemy_arrive_dz_mm, 0);
    EXPECT_EQ(seeds[1].enemy_arrive_dz_mm, 1500);
    EXPECT_EQ(seeds[1].home_arrive_dz_mm, 1500);
    EXPECT_EQ(seeds[1].policies, seeds[0].policies);
    EXPECT_EQ(seeds[8].policies[0].jet_on_pct, 60);
    EXPECT_EQ(seeds[8].policies[0].jet_off_pct, 20);
    EXPECT_EQ(seeds[0].approach.size(), 1U);
    EXPECT_EQ(seeds[16].approach.size(), 2U);
    EXPECT_EQ(seeds[32].approach[0].y_mm, seeds[0].approach[0].y_mm + 120000);
}

TEST(SeedRoutes, ModesPatternsHaveTheirDocumentedPerLegValues) {
    std::vector<Route> const seeds = seedRoutes(course(), "flat", 1, suit::SuitType::k_light,
                                                SpawnGrid::k_even, SeedFamily::k_modes);
    ASSERT_GE(seeds.size(), 224U);
    for (std::size_t base : {0U, 8U, 16U, 24U}) {  // behind {0, far} x jet {80/30, 60/20}
        for (std::size_t pattern = 0; pattern < 4; ++pattern) {
            for (std::size_t arrive = 0; arrive < 2; ++arrive) {
                Route const& r = seeds[base + pattern * 2 + arrive];
                std::size_t const last = r.approach.size() + 1;
                ASSERT_EQ(r.policies.size(), last + 1);
                bool const fast = (base / 8) % 2 == 0;
                for (std::size_t leg = 0; leg <= last; ++leg) {
                    EXPECT_EQ(r.policies[leg],
                              modesPattern(pattern, leg, last, fast ? 80 : 60, fast ? 30 : 20))
                        << "base " << base << " pattern " << pattern << " leg " << leg;
                }
            }
        }
    }
}

// startFollower

TEST(StartFollower, StartsOnLegZeroWithTheFirstPolicysJump) {
    Route r = makeRoute({{0, 0}});
    r.policies[0].jump = LegJump::k_disc_45_behind;
    FollowerState const f = startFollower(r);
    EXPECT_EQ(f.leg, 0U);
    EXPECT_EQ(f.leg_ticks, 0);
    EXPECT_FALSE(f.carrying);
    EXPECT_FALSE(f.jetting);
    EXPECT_TRUE(f.jump_pending);
    EXPECT_EQ(f.flick_tick, -1);
    EXPECT_FALSE(f.yaw_set);
    r.policies[0].jump = LegJump::k_none;
    EXPECT_FALSE(startFollower(r).jump_pending);
}

// followRoute

TEST(FollowRoute, FirstCallFacesLegZeroTarget) {
    Route const r = makeRoute({{-450000, 200000}});
    PlayerState const a = agentAt(r, -500000, 0, 10000);
    FollowerState f = startFollower(r);
    PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
    EXPECT_EQ(in.controls.view_yaw, yawTo(-500000, 0, -450000, 200000));
    EXPECT_EQ(in.controls.view_pitch, 0);
}

TEST(FollowRoute, FirstCallWithoutApproachFacesTheEnemyStand) {
    Route const r = makeRoute({});
    PlayerState const a = agentAt(r, -500000, 30000, 10000);
    FollowerState f = startFollower(r);
    PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
    EXPECT_EQ(in.controls.view_yaw, yawTo(-500000, 30000, k_enemy_x, 0));
}

TEST(FollowRoute, TurnsByAtMostMaxYawStepThenLandsOnTarget) {
    Route const r = makeRoute({{0, 0}});
    FollowerState f = startFollower(r);
    std::uint16_t const first =
        followRoute(r, stands(), course(), agentAt(r, -500000, 0, 10000), k_max_energy, &f)
            .controls.view_yaw;
    // The waypoint is now nearly behind the agent.
    PlayerState const behind = agentAt(r, 200000, 10000, 10000);
    std::uint16_t const target = yawTo(200000, 10000, 0, 0);
    std::uint16_t prev = first;
    int calls = 0;
    while (prev != target && calls < 200) {
        std::uint16_t const yaw =
            followRoute(r, stands(), course(), behind, k_max_energy, &f).controls.view_yaw;
        int const step = std::abs(yawDelta(prev, yaw));
        int const remaining = std::abs(yawDelta(prev, target));
        if (remaining > r.limits.max_yaw_step) {
            EXPECT_EQ(step, r.limits.max_yaw_step) << "call " << calls;
            EXPECT_LT(std::abs(yawDelta(yaw, target)), remaining) << "turns the short way";
        } else {
            EXPECT_EQ(yaw, target);
        }
        prev = yaw;
        ++calls;
    }
    EXPECT_EQ(prev, target);
    EXPECT_GT(calls, 10);
    EXPECT_EQ(followRoute(r, stands(), course(), behind, k_max_energy, &f).controls.view_yaw,
              target);
}

TEST(FollowRoute, AlwaysMovesForwardAndSkis) {
    Route const r = makeRoute({{0, 0}});
    FollowerState f = startFollower(r);
    for (int i = 0; i < 20; ++i) {
        PlayerState const a = agentAt(r, -500000 + i * 5000, 0, i % 2 == 0 ? 1000 : 10000);
        PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
        EXPECT_TRUE(in.controls.move_forward);
        EXPECT_TRUE(in.controls.ski_held);
    }
}

TEST(FollowRoute, JetHysteresisBetweenOffAndOnPercent) {
    Route const r = makeRoute({{0, 300000}});  // a far waypoint leg: no final-zone override
    FollowerState f = startFollower(r);
    auto jet_at = [&](std::int32_t energy) {
        PlayerState a = agentAt(r, -500000, 0, 10000);
        a.live.vitals.energy = energy;
        PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
        EXPECT_EQ(in.controls.thrust_z, in.controls.jet_held ? 1 : 0);
        return in.controls.jet_held;
    };
    // on: energy * 100 > 1000 * 80; off: energy * 100 < 1000 * 30.
    EXPECT_FALSE(jet_at(800));
    EXPECT_TRUE(jet_at(801));
    EXPECT_TRUE(jet_at(500));
    EXPECT_TRUE(jet_at(300));
    EXPECT_FALSE(jet_at(299));
    EXPECT_FALSE(jet_at(500));
    EXPECT_FALSE(jet_at(800));
}

TEST(FollowRoute, WaypointAdvancesInsideRadiusOnlyAfterMinLegTicks) {
    Route const r = makeRoute({{0, 0}, {0, 300000}});
    FollowerState f = startFollower(r);
    PlayerState const inside = agentAt(r, -(k_leg_radius_mm - 1), 0, 10000);
    for (int i = 0; i < r.limits.min_leg_ticks; ++i) {
        (void)followRoute(r, stands(), course(), inside, k_max_energy, &f);
        EXPECT_EQ(f.leg, 0U) << "call " << i;
    }
    EXPECT_EQ(f.leg_ticks, r.limits.min_leg_ticks);
    (void)followRoute(r, stands(), course(), inside, k_max_energy, &f);
    EXPECT_EQ(f.leg, 1U);
    EXPECT_EQ(f.leg_ticks, 1);  // reset to 0, then this call counted
}

TEST(FollowRoute, WaypointDoesNotAdvanceJustOutsideRadius) {
    Route const r = makeRoute({{0, 0}});
    FollowerState f = startFollower(r);
    PlayerState const outside = agentAt(r, -(k_leg_radius_mm + 1), 0, 10000);
    for (int i = 0; i < 3 * r.limits.min_leg_ticks; ++i) {
        (void)followRoute(r, stands(), course(), outside, k_max_energy, &f);
    }
    EXPECT_EQ(f.leg, 0U);
}

TEST(FollowRoute, AdvancingSetsTheNewLegsJump) {
    Route r = makeRoute({{0, 0}});
    r.policies[1].jump = LegJump::k_disc_45_behind;
    FollowerState f = startFollower(r);
    EXPECT_FALSE(f.jump_pending);
    PlayerState const inside = agentAt(r, -1000, 0, 10000);  // 10 m up: the jump cannot start yet
    for (int i = 0; i <= r.limits.min_leg_ticks; ++i) {
        (void)followRoute(r, stands(), course(), inside, k_max_energy, &f);
    }
    EXPECT_EQ(f.leg, 1U);
    EXPECT_TRUE(f.jump_pending);
}

TEST(FollowRoute, FinalLegNeverAdvancesAtTheStand) {
    Route const r = makeRoute({});
    FollowerState f = startFollower(r);
    PlayerState const at = agentAt(r, k_enemy_x, 0, 1000);
    for (int i = 0; i < 3 * r.limits.min_leg_ticks; ++i) {
        (void)followRoute(r, stands(), course(), at, k_max_energy, &f);
    }
    EXPECT_EQ(f.leg, 0U);
}

/// A grounded agent on the flat course, 1 m above the surface.
PlayerState groundedAt(Route const& r, std::int64_t x, std::int64_t y) {
    PlayerState a = agentAt(r, x, y, 1000);
    a.live.body.grounded = true;
    return a;
}

TEST(FollowRoute, DiscJumpRunsTheFlickOnceThenResumes) {
    Route r = makeRoute({{0, 300000}});
    r.policies[0].jump = LegJump::k_disc_45_behind;
    FollowerState f = startFollower(r);
    PlayerState const a = groundedAt(r, -500000, 0);
    ASSERT_EQ(a.live.vitals.shield, k_shield_max_hitpoints);

    for (int k = 0; k < k_flick_ticks; ++k) {
        PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
        EXPECT_EQ(in.intents.jump_pressed, k == 0) << "tick " << k;
        EXPECT_EQ(static_cast<std::uint16_t>(in.controls.view_yaw - f.yaw),
                  k_flick_yaw_offsets[static_cast<std::size_t>(k)])
            << "tick " << k;
        EXPECT_EQ(in.controls.view_pitch, k_flick_pitches[static_cast<std::size_t>(k)])
            << "tick " << k;
        EXPECT_FALSE(in.controls.move_forward);
        EXPECT_FALSE(in.controls.move_left);
        EXPECT_FALSE(in.controls.move_right);
        EXPECT_FALSE(in.controls.jet_held);
        EXPECT_EQ(in.controls.thrust_z, 0);
        EXPECT_EQ(in.intents.fire_pressed, k == k_flick_fire_tick) << "tick " << k;
        EXPECT_EQ(in.controls.fire_held, k == k_flick_fire_tick) << "tick " << k;
        EXPECT_FALSE(in.controls.aim_target.has_value());
        EXPECT_FALSE(f.jump_pending);
    }
    EXPECT_EQ(f.flick_tick, -1);
    for (int i = 0; i < 30; ++i) {
        PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
        EXPECT_FALSE(in.intents.jump_pressed) << "call " << i;
        EXPECT_FALSE(in.intents.fire_pressed) << "call " << i;
        EXPECT_TRUE(in.controls.move_forward) << "call " << i;
        EXPECT_EQ(in.controls.view_yaw, f.yaw) << "call " << i;
        EXPECT_EQ(in.controls.view_pitch, 0) << "call " << i;
    }
}

TEST(FollowRoute, AJumpPendingMidFlickRestartsTheFlickWhenGrounded) {
    Route r = makeRoute({{0, 0}});
    r.limits.min_leg_ticks = 1;
    r.policies[0].jump = LegJump::k_disc_45_behind;
    r.policies[1].jump = LegJump::k_disc_45_behind;
    FollowerState f = startFollower(r);
    PlayerInputState const first =
        followRoute(r, stands(), course(), groundedAt(r, -500000, 0), k_max_energy, &f);
    ASSERT_TRUE(first.intents.jump_pressed) << "test setup: leg 0's flick starts";
    ASSERT_EQ(f.flick_tick, 1);
    ASSERT_EQ(f.leg, 0U);

    PlayerInputState const in =
        followRoute(r, stands(), course(), groundedAt(r, -1000, 0), k_max_energy, &f);
    EXPECT_EQ(f.leg, 1U) << "the leg advances mid-flick";
    EXPECT_TRUE(in.intents.jump_pressed) << "the new leg's jump starts at once";
    EXPECT_EQ(in.controls.view_pitch, k_flick_pitches[0]) << "the flick restarts at tick 0";
    EXPECT_EQ(f.flick_tick, 1);
    EXPECT_FALSE(f.jump_pending);
}

TEST(FollowRoute, DiscJumpWaitsForTheShieldThreshold) {
    Route r = makeRoute({{0, 300000}});
    r.policies[0].jump = LegJump::k_disc_45_behind;
    FollowerState f = startFollower(r);
    PlayerState a = groundedAt(r, -500000, 0);
    std::int32_t const threshold = k_shield_max_hitpoints * k_disc_min_shield_pct / 100;
    a.live.vitals.shield = threshold - 1;
    for (int i = 0; i < 5; ++i) {
        EXPECT_FALSE(followRoute(r, stands(), course(), a, k_max_energy, &f).intents.jump_pressed);
    }
    EXPECT_TRUE(f.jump_pending);
    a.live.vitals.shield = threshold;
    EXPECT_TRUE(followRoute(r, stands(), course(), a, k_max_energy, &f).intents.jump_pressed);
}

TEST(FollowRoute, DiscJumpWaitsWhileAirborne) {
    Route r = makeRoute({{0, 300000}});
    r.policies[0].jump = LegJump::k_disc_45_behind;
    FollowerState f = startFollower(r);
    PlayerState high = agentAt(r, -500000, 0, k_disc_surface_mm + 1000);
    high.live.body.grounded = false;
    for (int i = 0; i < 5; ++i) {
        PlayerInputState const in = followRoute(r, stands(), course(), high, k_max_energy, &f);
        EXPECT_FALSE(in.intents.jump_pressed);
        EXPECT_FALSE(in.intents.fire_pressed);
    }
    EXPECT_TRUE(f.jump_pending);
    EXPECT_TRUE(followRoute(r, stands(), course(), groundedAt(r, -500000, 0), k_max_energy, &f)
                    .intents.jump_pressed);
}

// (5b) leg-0 hold

/// A team-1 route with one far waypoint (no final zone), leg 0's jump set and the hysteresis
/// `on`/`off` on every leg.
Route legZeroJumpRoute(std::int32_t on, std::int32_t off) {
    Route r = makeRoute({{0, 300000}});
    for (LegPolicy& p : r.policies) {
        p.jet_on_pct = on;
        p.jet_off_pct = off;
    }
    r.policies[0].jump = LegJump::k_disc_45_behind;
    return r;
}

using Hysteresis = std::pair<std::int32_t, std::int32_t>;

TEST(FollowRouteLegZeroHold, PendingLegZeroJumpKeepsTheJetOffForEveryHysteresis) {
    for (auto const& [on, off] : std::vector<Hysteresis>{{80, 30}, {1, 0}, {100, 0}, {50, 49}}) {
        Route const r = legZeroJumpRoute(on, off);
        ASSERT_TRUE(routeShapeValid(r));
        FollowerState f = startFollower(r);
        PlayerState const high = agentAt(r, -500000, 0, 10000);  // airborne: the jump stays pending
        for (int i = 0; i < 20; ++i) {
            PlayerInputState const in = followRoute(r, stands(), course(), high, k_max_energy, &f);
            EXPECT_FALSE(in.controls.jet_held) << on << "/" << off << " call " << i;
            EXPECT_EQ(in.controls.thrust_z, 0) << on << "/" << off << " call " << i;
            EXPECT_FALSE(in.intents.jump_pressed) << on << "/" << off << " call " << i;
        }
        EXPECT_TRUE(f.jump_pending) << on << "/" << off;
        EXPECT_EQ(f.leg, 0U);
    }
}

TEST(FollowRouteLegZeroHold, HoldKeepsTheHysteresisState) {
    // on=1/off=0 at full energy: step 3 turns the hysteresis on; the hold masks only the input.
    Route const r = legZeroJumpRoute(1, 0);
    FollowerState f = startFollower(r);
    PlayerInputState const in =
        followRoute(r, stands(), course(), agentAt(r, -500000, 0, 10000), k_max_energy, &f);
    EXPECT_FALSE(in.controls.jet_held);
    EXPECT_TRUE(f.jetting);
    EXPECT_TRUE(f.jump_pending);
}

TEST(FollowRouteLegZeroHold, JetFollowsTheHysteresisAgainAfterTheFlick) {
    for (auto const& [on, off] : std::vector<Hysteresis>{{80, 30}, {1, 0}}) {
        Route const r = legZeroJumpRoute(on, off);
        FollowerState f = startFollower(r);
        PlayerState const high = agentAt(r, -500000, 0, 10000);
        for (int i = 0; i < 5; ++i) {
            EXPECT_FALSE(
                followRoute(r, stands(), course(), high, k_max_energy, &f).controls.jet_held);
        }
        PlayerState const ground = groundedAt(r, -500000, 0);
        for (int k = 0; k < k_flick_ticks; ++k) {
            PlayerInputState const in =
                followRoute(r, stands(), course(), ground, k_max_energy, &f);
            EXPECT_EQ(in.intents.jump_pressed, k == 0) << "flick tick " << k;
        }
        ASSERT_FALSE(f.jump_pending);
        ASSERT_EQ(f.flick_tick, -1);
        // Full energy is above every on threshold below 100: the jet is on again.
        PlayerInputState const full = followRoute(r, stands(), course(), high, k_max_energy, &f);
        EXPECT_TRUE(full.controls.jet_held) << on << "/" << off;
        EXPECT_EQ(full.controls.thrust_z, 1) << on << "/" << off;
        // Energy 0 is below every off > 0, so the jet turns off; with off = 0 it stays on.
        PlayerState empty = high;
        empty.live.vitals.energy = 0;
        PlayerInputState const drained =
            followRoute(r, stands(), course(), empty, k_max_energy, &f);
        EXPECT_EQ(drained.controls.jet_held, off == 0) << on << "/" << off;
    }
}

TEST(FollowRouteLegZeroHold, JumpOnALaterLegHoldsNothing) {
    Route r = makeRoute({{0, 0}, {0, 300000}});
    r.policies[1].jump = LegJump::k_disc_45_behind;
    FollowerState f = startFollower(r);
    PlayerState const inside = agentAt(r, -1000, 0, 10000);  // airborne: leg 1's jump stays pending
    for (int i = 0; i <= r.limits.min_leg_ticks; ++i) {
        PlayerInputState const in = followRoute(r, stands(), course(), inside, k_max_energy, &f);
        EXPECT_TRUE(in.controls.jet_held) << "call " << i;
    }
    ASSERT_EQ(f.leg, 1U);
    ASSERT_TRUE(f.jump_pending);
    for (int i = 0; i < 5; ++i) {
        PlayerInputState const in = followRoute(r, stands(), course(), inside, k_max_energy, &f);
        EXPECT_TRUE(in.controls.jet_held) << "leg 1 call " << i;
        EXPECT_FALSE(in.intents.jump_pressed);
    }
    EXPECT_TRUE(f.jump_pending);
}

TEST(FollowRouteLegZeroHold, LegZeroWithoutAJumpJetsOnTheFirstCallAtFullEnergy) {
    for (auto const& [on, off] : std::vector<Hysteresis>{{80, 30}, {1, 0}, {50, 49}}) {
        Route r = legZeroJumpRoute(on, off);
        r.policies[0].jump = LegJump::k_none;
        FollowerState f = startFollower(r);
        ASSERT_FALSE(f.jump_pending);
        PlayerInputState const in =
            followRoute(r, stands(), course(), agentAt(r, -500000, 0, 10000), k_max_energy, &f);
        EXPECT_TRUE(in.controls.jet_held) << on << "/" << off;
        EXPECT_EQ(in.controls.thrust_z, 1) << on << "/" << off;
    }
}

/// The input for one call with the agent in the enemy stand's final zone, moving with `vy` sideways
/// to the feet-to-stand line (+x).
PlayerInputState finalZoneCall(std::int64_t vy) {
    Route const r = makeRoute({});
    FollowerState f = startFollower(r);
    PlayerState a = agentAt(r, k_enemy_x - 50000, 0, 10000);
    a.live.body.velocity = Vec3<ExactSpeed>{ExactSpeed{}, vy * mm / s, ExactSpeed{}};
    return followRoute(r, stands(), course(), a, k_max_energy, &f);
}

TEST(FollowRoute, FinalZoneStrafesAgainstDrift) {
    PlayerInputState const left = finalZoneCall(k_drift_threshold_mm_s + 200);
    EXPECT_TRUE(left.controls.move_right);
    EXPECT_FALSE(left.controls.move_left);
    PlayerInputState const right = finalZoneCall(-(k_drift_threshold_mm_s + 200));
    EXPECT_TRUE(right.controls.move_left);
    EXPECT_FALSE(right.controls.move_right);
    PlayerInputState const slow = finalZoneCall(k_drift_threshold_mm_s - 200);
    EXPECT_FALSE(slow.controls.move_left);
    EXPECT_FALSE(slow.controls.move_right);
}

TEST(FollowRoute, OutsideTheFinalZoneNeverStrafes) {
    Route const r = makeRoute({});
    FollowerState f = startFollower(r);
    PlayerState a = agentAt(r, k_enemy_x - k_final_zone_mm - 50000, 0, 10000);
    a.live.body.velocity = Vec3<ExactSpeed>{ExactSpeed{}, 5000 * mm / s, ExactSpeed{}};
    PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
    EXPECT_FALSE(in.controls.move_left);
    EXPECT_FALSE(in.controls.move_right);
}

TEST(FollowRoute, FinalZoneForcesJetBelowArriveHeightAndCutsItAboveTheBand) {
    Route r = makeRoute({});
    r.enemy_arrive_dz_mm = 5000;
    std::int64_t const stand_z = stands().enemy.z_mm;
    {
        FollowerState f = startFollower(r);
        PlayerState a = agentAt(r, k_enemy_x - 50000, 0, stand_z + 2000);
        a.live.vitals.energy = 500;  // between off and on: the hysteresis alone keeps it off
        PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
        EXPECT_TRUE(in.controls.jet_held);
        EXPECT_EQ(in.controls.thrust_z, 1);
    }
    {
        FollowerState f = startFollower(r);
        PlayerState const a =
            agentAt(r, k_enemy_x - 50000, 0, stand_z + 5000 + k_arrive_band_mm + 1000);
        // Full energy: the hysteresis alone would switch it on.
        PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
        EXPECT_FALSE(in.controls.jet_held);
        EXPECT_EQ(in.controls.thrust_z, 0);
    }
}

// followRoute: leg modes

/// An airborne agent at (x, y, z) mm moving with horizontal speed `vx` mm/s along +x.
PlayerState airborneAt(Route const& r, std::int64_t x, std::int64_t y, std::int64_t z,
                       std::int64_t vx = 0) {
    PlayerState a = agentAt(r, x, y, z);
    a.live.body.grounded = false;
    a.live.body.velocity = Vec3<ExactSpeed>{vx * mm / s, ExactSpeed{}, ExactSpeed{}};
    return a;
}

/// One followRoute call with the agent's energy set to `energy`.
PlayerInputState callWithEnergy(Route const& r, PlayerState a, std::int32_t energy,
                                FollowerState* f) {
    a.live.vitals.energy = energy;
    return followRoute(r, stands(), course(), a, k_max_energy, f);
}

TEST(FollowRouteModes, DefaultJetsUpAndMovesForwardOutsideTheFinalZone) {
    Route const r = makeRoute({{0, 300000}});
    FollowerState f = startFollower(r);
    PlayerInputState const in =
        callWithEnergy(r, airborneAt(r, -500000, 0, 10000), k_max_energy, &f);
    EXPECT_TRUE(in.controls.jet_held);
    EXPECT_EQ(in.controls.thrust_z, 1);
    EXPECT_TRUE(in.controls.move_forward);
}

TEST(FollowRouteModes, LowJetsForwardOnly) {
    Route r = makeRoute({{0, 300000}});
    r.policies[0].mode = LegMode::k_low;
    FollowerState f = startFollower(r);
    PlayerInputState const in =
        callWithEnergy(r, airborneAt(r, -500000, 0, 10000), k_max_energy, &f);
    EXPECT_TRUE(in.controls.jet_held);
    EXPECT_EQ(in.controls.thrust_z, 0);
    EXPECT_TRUE(in.controls.move_forward);
}

/// A k_low waypoint leg at (0, 300000) followed by a leg of mode `next`, the agent short of the
/// waypoint at rest (so the reserve's speed is k_reserve_min_hspeed_mm_s), and the reserve
/// followRoute documents for that state.
struct LowLegCase {
    Route route;
    PlayerState agent;
    double reserve = 0.0;
};

LowLegCase lowLegBefore(LegMode next) {
    double const regen =
        static_cast<double>(suit::describe(suit::SuitType::k_light).energy_regen_per_second);
    double const keep = static_cast<double>(k_max_energy) * k_high_leg_reserve_pct / 100.0;
    // Put the reserve near 55 % of max energy: inside the hysteresis band, so only the gate can
    // cut the jet.
    double const cut = keep - 0.55 * k_max_energy;
    std::int64_t const plan_mm =
        std::llround(cut * static_cast<double>(k_reserve_min_hspeed_mm_s) / regen);
    LowLegCase c;
    c.route = makeRoute({{0, 300000}});
    c.route.policies[0].mode = LegMode::k_low;
    c.route.policies[1].mode = next;
    c.agent = airborneAt(c.route, 0, 300000 - plan_mm, 10000);
    c.reserve = std::max(0.0, keep - regen * static_cast<double>(plan_mm) /
                                         static_cast<double>(k_reserve_min_hspeed_mm_s));
    return c;
}

TEST(FollowRouteModes, LowBeforeHighKeepsTheReserve) {
    LowLegCase const c = lowLegBefore(LegMode::k_high);
    auto const at = static_cast<std::int32_t>(std::floor(c.reserve));
    // Inside the hysteresis band, so the hysteresis alone stays on.
    ASSERT_GT(at * 100, k_max_energy * c.route.policies[0].jet_off_pct);
    ASSERT_LT((at + 1) * 100, k_max_energy * c.route.policies[0].jet_on_pct);
    FollowerState f = startFollower(c.route);
    EXPECT_TRUE(callWithEnergy(c.route, c.agent, k_max_energy, &f).controls.jet_held);
    EXPECT_TRUE(callWithEnergy(c.route, c.agent, at + 1, &f).controls.jet_held);
    PlayerInputState const gated = callWithEnergy(c.route, c.agent, at, &f);
    EXPECT_FALSE(gated.controls.jet_held);
    EXPECT_EQ(gated.controls.thrust_z, 0);
    EXPECT_TRUE(gated.controls.move_forward);
    // The gate leaves the hysteresis on: one unit more jets again.
    EXPECT_TRUE(callWithEnergy(c.route, c.agent, at + 1, &f).controls.jet_held);
}

TEST(FollowRouteModes, LowBeforeANonHighLegHasNoReserve) {
    for (LegMode next : {LegMode::k_default, LegMode::k_low}) {
        LowLegCase const c = lowLegBefore(next);
        auto const at = static_cast<std::int32_t>(std::floor(c.reserve));
        FollowerState f = startFollower(c.route);
        EXPECT_TRUE(callWithEnergy(c.route, c.agent, k_max_energy, &f).controls.jet_held);
        EXPECT_TRUE(callWithEnergy(c.route, c.agent, at, &f).controls.jet_held)
            << static_cast<int>(next);
    }
}

TEST(FollowRouteModes, LowOnTheLastLegHasNoReserve) {
    Route r = makeRoute({});
    r.policies[1].mode = LegMode::k_low;
    FollowerState f = startFollower(r);
    FlagEvent const grab{.kind = FlagEventKind::k_grabbed, .agent = 0, .flag_team = 2};
    noteFlagEvents(r, std::span<FlagEvent const>(&grab, 1), 0, &f);
    ASSERT_EQ(f.leg, 1U);
    // Far from the own stand: outside its final zone, so the mode applies.
    PlayerState const a = airborneAt(r, k_own_x + k_final_zone_mm + 200000, 0, 10000);
    PlayerInputState const full = callWithEnergy(r, a, k_max_energy, &f);
    EXPECT_TRUE(full.controls.jet_held);
    EXPECT_EQ(full.controls.thrust_z, 0);
    std::int32_t const low = k_max_energy * (r.policies[1].jet_off_pct + 1) / 100;
    EXPECT_TRUE(callWithEnergy(r, a, low, &f).controls.jet_held);
}

TEST(FollowRouteModes, HighKeepsJettingDownToOneEnergyAndStopsAtZero) {
    Route r = makeRoute({{0, 300000}});
    r.policies[0].mode = LegMode::k_high;
    FollowerState f = startFollower(r);
    PlayerState const a = airborneAt(r, -500000, 0, 10000);  // at rest: no landing release
    PlayerInputState const full = callWithEnergy(r, a, k_max_energy, &f);
    EXPECT_TRUE(full.controls.jet_held);
    EXPECT_EQ(full.controls.thrust_z, 1);
    std::int32_t const below_off = k_max_energy * r.policies[0].jet_off_pct / 100 - 1;
    EXPECT_TRUE(callWithEnergy(r, a, below_off, &f).controls.jet_held);
    EXPECT_TRUE(callWithEnergy(r, a, 1, &f).controls.jet_held);
    EXPECT_FALSE(callWithEnergy(r, a, 0, &f).controls.jet_held);
    // Off again until energy rises above the on share.
    std::int32_t const at_on = k_max_energy * r.policies[0].jet_on_pct / 100;
    EXPECT_FALSE(callWithEnergy(r, a, at_on, &f).controls.jet_held);
}

/// One call on a k_high waypoint leg at (300000, 0) with the agent `plan_mm` short of it along x,
/// `h_mm` above the flat ground, moving toward it at `vx` mm/s, full energy.
PlayerInputState highLegCall(std::int64_t plan_mm, std::int64_t h_mm, std::int64_t vx,
                             bool grounded = false) {
    Route r = makeRoute({{300000, 0}});
    r.policies[0].mode = LegMode::k_high;
    FollowerState f = startFollower(r);
    PlayerState a = airborneAt(r, 300000 - plan_mm, 0, h_mm, vx);
    a.live.body.grounded = grounded;
    return followRoute(r, stands(), course(), a, k_max_energy, &f);
}

// 100 m up at 50 m/s with no vertical speed lands roughly 226 m ahead; the plans below sit well
// inside each landing band.
constexpr std::int64_t k_band_h_mm = 100000;
constexpr std::int64_t k_band_v_mm_s = 50000;

TEST(FollowRouteModes, HighLandingPastTheTargetCutsJetAndForward) {
    PlayerInputState const in = highLegCall(100000, k_band_h_mm, k_band_v_mm_s);
    EXPECT_FALSE(in.controls.jet_held);
    EXPECT_EQ(in.controls.thrust_z, 0);
    EXPECT_FALSE(in.controls.move_forward);
}

TEST(FollowRouteModes, HighLandingInsideTheCoastShareReleasesForwardOnly) {
    PlayerInputState const in = highLegCall(300000, k_band_h_mm, k_band_v_mm_s);
    EXPECT_FALSE(in.controls.move_forward);
    EXPECT_TRUE(in.controls.jet_held);  // full energy: the hysteresis is on
    EXPECT_EQ(in.controls.thrust_z, 1);
}

TEST(FollowRouteModes, HighLandingShortOfTheCoastShareKeepsForward) {
    PlayerInputState const far = highLegCall(1000000, k_band_h_mm, k_band_v_mm_s);
    EXPECT_TRUE(far.controls.move_forward);
    EXPECT_TRUE(far.controls.jet_held);
    EXPECT_EQ(far.controls.thrust_z, 1);
    // Grounded and still: the landing estimate is 0.
    PlayerInputState const still = highLegCall(100000, 1000, 0, true);
    EXPECT_TRUE(still.controls.move_forward);
}

void expectFinalZoneJetRule(LegMode mode) {
    Route r = makeRoute({});
    r.policies[0].mode = mode;
    r.enemy_arrive_dz_mm = 5000;
    std::int64_t const stand_z = stands().enemy.z_mm;
    {
        FollowerState f = startFollower(r);
        PlayerState a = agentAt(r, k_enemy_x - 50000, 0, stand_z + 2000);
        a.live.vitals.energy = 500;  // between off and on: the hysteresis alone keeps it off
        PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
        EXPECT_TRUE(in.controls.jet_held);
        EXPECT_EQ(in.controls.thrust_z, 1);
        EXPECT_TRUE(in.controls.move_forward);
    }
    {
        FollowerState f = startFollower(r);
        PlayerState const a =
            agentAt(r, k_enemy_x - 50000, 0, stand_z + 5000 + k_arrive_band_mm + 1000);
        PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
        EXPECT_FALSE(in.controls.jet_held);
        EXPECT_EQ(in.controls.thrust_z, 0);
    }
    {
        // Inside the band at full energy: the hysteresis decides, thrust_z 1 whatever the mode.
        FollowerState f = startFollower(r);
        PlayerState const a = agentAt(r, k_enemy_x - 50000, 0, stand_z + 5000 + 500);
        PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
        EXPECT_TRUE(in.controls.jet_held);
        EXPECT_EQ(in.controls.thrust_z, 1);
    }
}

TEST(FollowRouteModes, FinalZoneIgnoresTheMode) {
    for (LegMode m : {LegMode::k_default, LegMode::k_low, LegMode::k_high}) {
        SCOPED_TRACE(static_cast<int>(m));
        expectFinalZoneJetRule(m);
    }
}

/// Calls followRoute with `a` for twice min_leg_ticks calls; returns the leg after them.
std::size_t legAfterManyCalls(Route const& r, PlayerState const& a, FollowerState* f) {
    for (int i = 0; i < 2 * r.limits.min_leg_ticks; ++i) {
        (void)followRoute(r, stands(), course(), a, k_max_energy, f);
    }
    return f->leg;
}

TEST(FollowRouteModes, HighLegWaitsForTheGroundBetweenTheRadii) {
    static_assert(k_high_advance_radius_mm < k_leg_radius_mm);
    Route r = makeRoute({{0, 0}, {0, 300000}});
    r.policies[0].mode = LegMode::k_high;
    std::int64_t const plan = (k_high_advance_radius_mm + k_leg_radius_mm) / 2;
    FollowerState f = startFollower(r);
    EXPECT_EQ(legAfterManyCalls(r, airborneAt(r, -plan, 0, 10000), &f), 0U);
    (void)followRoute(r, stands(), course(), groundedAt(r, -plan, 0), k_max_energy, &f);
    EXPECT_EQ(f.leg, 1U);
}

TEST(FollowRouteModes, HighLegAdvancesAirborneInsideTheHighRadius) {
    Route r = makeRoute({{0, 0}, {0, 300000}});
    r.policies[0].mode = LegMode::k_high;
    FollowerState f = startFollower(r);
    EXPECT_EQ(legAfterManyCalls(r, airborneAt(r, -(k_high_advance_radius_mm - 1), 0, 10000), &f),
              1U);
}

TEST(FollowRouteModes, LowAndDefaultLegsAdvanceAirborne) {
    for (LegMode m : {LegMode::k_default, LegMode::k_low}) {
        Route r = makeRoute({{0, 0}, {0, 300000}});
        r.policies[0].mode = m;
        FollowerState f = startFollower(r);
        std::int64_t const plan = (k_high_advance_radius_mm + k_leg_radius_mm) / 2;
        EXPECT_EQ(legAfterManyCalls(r, airborneAt(r, -plan, 0, 10000), &f), 1U)
            << static_cast<int>(m);
    }
}

TEST(FollowRouteModes, NoFireOrAimOutsideAFlick) {
    for (LegMode m : {LegMode::k_default, LegMode::k_low, LegMode::k_high}) {
        Route r = makeRoute({{0, 300000}});
        r.policies[0].mode = m;
        FollowerState f = startFollower(r);
        for (int i = 0; i < 20; ++i) {
            PlayerState const a = i % 2 == 0 ? groundedAt(r, -500000 + i * 1000, 0)
                                             : airborneAt(r, -500000, 0, 50000, 30000);
            PlayerInputState const in = followRoute(r, stands(), course(), a, k_max_energy, &f);
            EXPECT_FALSE(in.intents.fire_pressed);
            EXPECT_FALSE(in.controls.fire_held);
            EXPECT_FALSE(in.intents.jump_pressed);
            EXPECT_FALSE(in.controls.aim_target.has_value());
        }
    }
}

// noteFlagEvents

TEST(NoteFlagEvents, GrabLeavesThePendingJumpAndFlickAlone) {
    Route const r = makeRoute({{0, 0}}, {{0, 1000}});
    FollowerState f = startFollower(r);
    f.leg = 1;
    f.jump_pending = true;
    f.flick_tick = 2;
    FlagEvent const grab{.kind = FlagEventKind::k_grabbed, .agent = 0, .flag_team = 2};
    noteFlagEvents(r, std::span<FlagEvent const>(&grab, 1), 0, &f);
    EXPECT_EQ(f.leg, 2U);
    EXPECT_TRUE(f.jump_pending);
    EXPECT_EQ(f.flick_tick, 2);
}

TEST(NoteFlagEvents, OwnGrabMovesToFirstReturnLegAndCarries) {
    Route r = makeRoute({{0, 0}}, {{0, 1000}, {0, 2000}});
    r.policies[2].jump = LegJump::k_disc_45_behind;
    FollowerState f = startFollower(r);
    f.leg = 1;
    f.leg_ticks = 37;
    f.jump_pending = false;
    FlagEvent const grab{.kind = FlagEventKind::k_grabbed, .agent = 7, .flag_team = 2};
    noteFlagEvents(r, std::span<FlagEvent const>(&grab, 1), 7, &f);
    EXPECT_EQ(f.leg, 2U);
    EXPECT_TRUE(f.carrying);
    EXPECT_EQ(f.leg_ticks, 0);
    EXPECT_FALSE(f.jump_pending);
    EXPECT_EQ(f.flick_tick, -1);
}

TEST(NoteFlagEvents, OwnGrabWithoutReturnWaypointsGoesToTheOwnStandLeg) {
    Route const r = makeRoute({{0, 0}});
    FollowerState f = startFollower(r);
    f.leg = 1;
    f.jump_pending = true;
    FlagEvent const grab{.kind = FlagEventKind::k_grabbed, .agent = 0, .flag_team = 2};
    noteFlagEvents(r, std::span<FlagEvent const>(&grab, 1), 0, &f);
    EXPECT_EQ(f.leg, 2U);
    EXPECT_TRUE(f.carrying);
    EXPECT_TRUE(f.jump_pending);
}

TEST(NoteFlagEvents, OtherAgentsGrabAndCapturesChangeNothing) {
    Route const r = makeRoute({{0, 0}});
    FollowerState f = startFollower(r);
    f.leg = 1;
    f.leg_ticks = 12;
    FollowerState const before = f;
    std::vector<FlagEvent> const events = {
        {.kind = FlagEventKind::k_grabbed, .agent = 5, .flag_team = 2},
        {.kind = FlagEventKind::k_captured, .agent = 0, .flag_team = 2, .agent_team = 1},
    };
    noteFlagEvents(r, events, 0, &f);
    EXPECT_EQ(f, before);
}

// searchRouteVariants (seeds only)

/// The plain seed family alone, for the grid-only variant searches.
constexpr std::array<SeedFamily, 1> k_plain_only = {SeedFamily::k_plain};

SearchOptions seedsOnly(std::int32_t jobs) {
    SearchOptions o;
    o.jobs = jobs;
    o.max_rollouts_per_start = 0;
    return o;
}

SearchResult const& singleGrid(SpawnGrid g) {
    static SearchResult const* const k_even = [] {
        SearchOptions o = seedsOnly(8);
        o.grid = SpawnGrid::k_even;
        return new SearchResult(searchRoute(course(), "flat", o));
    }();
    static SearchResult const* const k_high = [] {
        SearchOptions o = seedsOnly(8);
        o.grid = SpawnGrid::k_high;
        return new SearchResult(searchRoute(course(), "flat", o));
    }();
    return g == SpawnGrid::k_even ? *k_even : *k_high;
}

SearchResult const& bothGrids() {
    static SearchResult const* const k_r = [] {
        std::array<SpawnGrid, 2> const grids = {SpawnGrid::k_even, SpawnGrid::k_high};
        return new SearchResult(
            searchRouteVariants(course(), "flat", seedsOnly(8), k_plain_only, grids));
    }();
    return *k_r;
}

TEST(SearchRoute, ResultNamesItsGrid) {
    EXPECT_EQ(singleGrid(SpawnGrid::k_even).grid, SpawnGrid::k_even);
    EXPECT_EQ(singleGrid(SpawnGrid::k_high).grid, SpawnGrid::k_high);
}

TEST(SearchRouteVariants, OneEntryEqualsSearchRouteWithThatGrid) {
    for (SpawnGrid g : {SpawnGrid::k_even, SpawnGrid::k_high}) {
        std::array<SpawnGrid, 1> const grids = {g};
        EXPECT_EQ(searchRouteVariants(course(), "flat", seedsOnly(8), k_plain_only, grids),
                  singleGrid(g));
    }
}

TEST(SearchRouteVariants, RolloutsAndSeedTiersAreSumsOverTheGrids) {
    SearchResult const& even = singleGrid(SpawnGrid::k_even);
    SearchResult const& high = singleGrid(SpawnGrid::k_high);
    EXPECT_EQ(bothGrids().rollouts, even.rollouts + high.rollouts);
    for (std::size_t t = 0; t < even.seed_tiers.size(); ++t) {
        EXPECT_EQ(bothGrids().seed_tiers[t], even.seed_tiers[t] + high.seed_tiers[t])
            << "tier " << t;
    }
}

TEST(SearchRouteVariants, KeepsTheBetterSearchWithTiesToTheEarlierEntry) {
    SearchResult const& even = singleGrid(SpawnGrid::k_even);
    SearchResult const& high = singleGrid(SpawnGrid::k_high);
    SearchResult const& kept = betterScore(high.score, even.score) ? high : even;
    EXPECT_EQ(bothGrids().score, kept.score);
    EXPECT_EQ(bothGrids().route, kept.route);
    EXPECT_EQ(bothGrids().grid, kept.grid);
    RouteScore const& best_seed = betterScore(high.best_seed_score, even.best_seed_score)
                                      ? high.best_seed_score
                                      : even.best_seed_score;
    EXPECT_EQ(bothGrids().best_seed_score, best_seed);
    EXPECT_FALSE(betterScore(bothGrids().best_seed_score, bothGrids().score));
}

TEST(SearchRouteVariants, OrderMattersOnlyOnTies) {
    std::array<SpawnGrid, 2> const reversed = {SpawnGrid::k_high, SpawnGrid::k_even};
    SearchResult const flipped =
        searchRouteVariants(course(), "flat", seedsOnly(8), k_plain_only, reversed);
    EXPECT_FALSE(betterScore(flipped.score, bothGrids().score));
    EXPECT_FALSE(betterScore(bothGrids().score, flipped.score));
    EXPECT_EQ(flipped.rollouts, bothGrids().rollouts);
    EXPECT_EQ(flipped.seed_tiers, bothGrids().seed_tiers);
}

TEST(SearchRouteVariants, IndependentOfJobs) {
    std::array<SpawnGrid, 2> const grids = {SpawnGrid::k_even, SpawnGrid::k_high};
    EXPECT_EQ(searchRouteVariants(course(), "flat", seedsOnly(1), k_plain_only, grids),
              searchRouteVariants(course(), "flat", seedsOnly(4), k_plain_only, grids));
}

SearchResult const& modesEven() {
    static SearchResult const* const k_r = [] {
        SearchOptions o = seedsOnly(8);
        o.family = SeedFamily::k_modes;
        return new SearchResult(searchRoute(course(), "flat", o));
    }();
    return *k_r;
}

TEST(SearchRoute, ResultNamesItsFamily) {
    EXPECT_EQ(singleGrid(SpawnGrid::k_even).family, SeedFamily::k_plain);
    EXPECT_EQ(modesEven().family, SeedFamily::k_modes);
    EXPECT_EQ(modesEven().grid, SpawnGrid::k_even);
}

TEST(SearchRouteVariants, OneFamilyAndOneGridEqualsSearchRoute) {
    std::array<SeedFamily, 1> const families = {SeedFamily::k_modes};
    std::array<SpawnGrid, 1> const grids = {SpawnGrid::k_even};
    EXPECT_EQ(searchRouteVariants(course(), "flat", seedsOnly(8), families, grids), modesEven());
}

TEST(SearchRouteVariants, SumsAndKeepsOverTheFamilies) {
    std::array<SeedFamily, 2> const families = {SeedFamily::k_plain, SeedFamily::k_modes};
    std::array<SpawnGrid, 1> const grids = {SpawnGrid::k_even};
    SearchResult const both = searchRouteVariants(course(), "flat", seedsOnly(8), families, grids);
    SearchResult const& plain = singleGrid(SpawnGrid::k_even);
    SearchResult const& modes = modesEven();
    EXPECT_EQ(both.rollouts, plain.rollouts + modes.rollouts);
    for (std::size_t t = 0; t < both.seed_tiers.size(); ++t) {
        EXPECT_EQ(both.seed_tiers[t], plain.seed_tiers[t] + modes.seed_tiers[t]) << "tier " << t;
    }
    SearchResult const& kept = betterScore(modes.score, plain.score) ? modes : plain;
    EXPECT_EQ(both.score, kept.score);
    EXPECT_EQ(both.route, kept.route);
    EXPECT_EQ(both.family, kept.family);
    EXPECT_EQ(both.grid, SpawnGrid::k_even);
    EXPECT_FALSE(betterScore(both.best_seed_score, both.score));
}

// rollRoute

std::vector<Route> sampleRoutes() {
    std::vector<Route> const seeds = seedRoutes(course(), "flat", 1, suit::SuitType::k_light);
    std::vector<Route> out;
    for (std::size_t i = 0; i < seeds.size(); i += 61) {
        out.push_back(seeds[i]);
    }
    return out;
}

void expectTierConsistent(RouteScore const& s) {
    EXPECT_EQ(s.tier >= 4, s.capture_tick >= 0 && s.end == RouteEnd::k_captured);
    EXPECT_EQ(s.tier == 2 || s.tier == 3, s.grab_tick >= 0 && s.capture_tick < 0);
    EXPECT_EQ(s.tier == 0 || s.tier == 2, s.end == RouteEnd::k_lost_body);
    EXPECT_EQ(s.min_gap_home_mm == -1, s.grab_tick < 0);
    EXPECT_GE(s.tier, 0);
    EXPECT_LE(s.tier, 5);
}

TEST(RollRoute, IsDeterministic) {
    Route const r = seedRoutes(course(), "flat", 1, suit::SuitType::k_light)[48];
    RolloutOptions opts;
    opts.keep_trace = true;
    EXPECT_EQ(rollRoute(course(), r, opts), rollRoute(course(), r, opts));
}

TEST(RollRoute, TraceCoversEveryTickAndObeysTheYawLimitOutsideFlicks) {
    RolloutOptions opts;
    opts.keep_trace = true;
    for (Route const& r : sampleRoutes()) {
        RolloutResult const res = rollRoute(course(), r, opts);
        std::size_t const expected = res.score.end == RouteEnd::k_lost_body
                                         ? static_cast<std::size_t>(res.score.ticks)
                                         : static_cast<std::size_t>(res.score.ticks) + 1;
        ASSERT_EQ(res.trace.size(), expected);
        if (res.trace.empty()) continue;
        EXPECT_EQ(res.trace[0].tick, 0);
        EXPECT_EQ(res.trace[0].armor, res.score.start_armor);
        for (std::size_t k = 0; k < res.trace.size(); ++k) {
            EXPECT_EQ(res.trace[k].tick, static_cast<std::int32_t>(k));
        }
        std::size_t flick_end = 0;
        for (std::size_t k = 1; k + 1 < res.trace.size(); ++k) {
            if (res.trace[k].jump_pressed) flick_end = k + static_cast<std::size_t>(k_flick_ticks);
            if (k < flick_end) continue;  // the flick is exempt from the yaw limit
            EXPECT_LE(std::abs(yawDelta(res.trace[k - 1].view_yaw, res.trace[k].view_yaw)),
                      r.limits.max_yaw_step)
                << "row " << k;
        }
        RouteTraceRow const& last = res.trace.back();
        if (res.score.end != RouteEnd::k_lost_body) {
            EXPECT_FALSE(last.jet_held || last.ski_held || last.fire_pressed || last.jump_pressed ||
                         last.move_left || last.move_right);
        }
        // The same run without a trace gives the same score and an empty trace.
        RolloutResult const plain = rollRoute(course(), r, RolloutOptions{});
        EXPECT_EQ(plain.score, res.score);
        EXPECT_TRUE(plain.trace.empty());
    }
}

TEST(RollRoute, TickZeroIsTheSpawnedBody) {
    RolloutOptions opts;
    opts.keep_trace = true;
    for (Route const& r : sampleRoutes()) {
        PlayerState const spawned = makeSpawnState(course(), static_cast<double>(r.spawn_x_mm),
                                                   static_cast<double>(r.spawn_y_mm),
                                                   Loadout{r.suit, r.weapons}, fromNanos(0));
        RolloutResult const res = rollRoute(course(), r, opts);
        EXPECT_EQ(res.score.start_armor, spawned.live.vitals.armor);
        ASSERT_FALSE(res.trace.empty());
        RouteTraceRow const& row0 = res.trace[0];
        EXPECT_EQ(row0.tick, 0);
        EXPECT_EQ(row0.armor, spawned.live.vitals.armor);
        EXPECT_EQ(row0.energy, spawned.live.vitals.energy);
        EXPECT_FALSE(row0.grounded);
        EXPECT_EQ(row0.vx_mm_s, 0);
        EXPECT_EQ(row0.vy_mm_s, 0);
        EXPECT_EQ(row0.vz_mm_s, 0);
        EXPECT_EQ(row0.x_mm, r.spawn_x_mm);
        EXPECT_EQ(row0.y_mm, r.spawn_y_mm);
    }
}

TEST(RollRoute, SomeFlatCourseSeedStillCapturesAfterItsGrab) {
    bool captured = false;
    for (Route const& r : seedRoutes(course(), "flat", 1, suit::SuitType::k_light)) {
        RouteScore const s = rollRoute(course(), r, RolloutOptions{}).score;
        if (s.end != RouteEnd::k_captured) continue;
        captured = true;
        EXPECT_GE(s.grab_tick, 0);
        EXPECT_GT(s.capture_tick, s.grab_tick);
        EXPECT_LE(s.ticks, k_max_rollout_ticks);
        EXPECT_GE(s.tier, 4);
        break;
    }
    EXPECT_TRUE(captured);
}

TEST(RollRoute, TierIsConsistentWithTheEvents) {
    for (Route const& r : sampleRoutes()) {
        expectTierConsistent(rollRoute(course(), r, RolloutOptions{}).score);
    }
}

TEST(RollRoute, ArmorBudgetSeparatesTierFiveFromFour) {
    for (Route const& r : sampleRoutes()) {
        RolloutOptions all;
        all.armor_budget_pct = 100;
        RolloutOptions none;
        none.armor_budget_pct = 0;
        RouteScore const a = rollRoute(course(), r, all).score;
        RouteScore const n = rollRoute(course(), r, none).score;
        if (a.end != RouteEnd::k_captured) {
            EXPECT_EQ(a, n);
            continue;
        }
        EXPECT_EQ(a.tier, 5);
        EXPECT_EQ(n.tier, a.end_armor < a.start_armor ? 4 : 5);
    }
}

/// Plan half-width of the enclosure's inside, mm: 1.6 m across, so a light body (radius 300 mm)
/// can shift at most 1 m per axis inside it, well under k_stall_min_motion_mm.
constexpr double k_cell_half_mm = 800.0;
/// Height of the enclosure's roof underside, mm: above the 10 m flying start plus a body.
constexpr double k_cell_roof_mm = 20000.0;

StructurePrimitive cellBox(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = cx;
    box.center_y_mm = cy;
    box.center_z_mm = cz;
    box.half_x_mm = hx;
    box.half_y_mm = hy;
    box.half_z_mm = hz;
    return box;
}

/// The flat course with team 1's spawn point (-500 m, 0) shut in a closed cell (four 1 m walls and
/// a roof on the ground); team 1's spawn zone spans only the ground in z, so the body starts
/// inside the cell, k_spawn_height_above_ground_mm up.
GameMap enclosedSpawnCourse() {
    GameMap map = flatFlagCourse();
    constexpr double k_x = -500000.0;
    constexpr double k_wall = 1000.0;
    constexpr double k_outer = k_cell_half_mm + k_wall;
    constexpr double k_half_height = k_cell_roof_mm / 2.0;
    map.structures.push_back(cellBox(k_x - k_cell_half_mm - k_wall / 2.0, 0.0, k_half_height,
                                     k_wall / 2.0, k_outer, k_half_height));
    map.structures.push_back(cellBox(k_x + k_cell_half_mm + k_wall / 2.0, 0.0, k_half_height,
                                     k_wall / 2.0, k_outer, k_half_height));
    map.structures.push_back(cellBox(k_x, -k_cell_half_mm - k_wall / 2.0, k_half_height,
                                     k_cell_half_mm, k_wall / 2.0, k_half_height));
    map.structures.push_back(cellBox(k_x, k_cell_half_mm + k_wall / 2.0, k_half_height,
                                     k_cell_half_mm, k_wall / 2.0, k_half_height));
    map.structures.push_back(
        cellBox(k_x, 0.0, k_cell_roof_mm + k_wall / 2.0, k_outer, k_outer, k_wall / 2.0));
    for (SpawnZone& zone : map.spawn_zones) {
        if (zone.team_id == 1) zone.z_span = ZSpanMm{-1000.0, 1000.0};
    }
    return map;
}

TEST(RollRouteStall, EnclosedSpawnStartsInsideTheCell) {
    GameMap const map = enclosedSpawnCourse();
    Route const r = makeRoute({});
    RolloutOptions opts;
    opts.keep_trace = true;
    RolloutResult const res = rollRoute(map, r, opts);
    ASSERT_FALSE(res.trace.empty());
    EXPECT_LT(res.trace[0].z_mm, static_cast<std::int64_t>(k_cell_roof_mm));
    for (RouteTraceRow const& row : res.trace) {
        EXPECT_LE(std::abs(row.x_mm - r.spawn_x_mm), static_cast<std::int64_t>(k_cell_half_mm));
        EXPECT_LE(std::abs(row.y_mm - r.spawn_y_mm), static_cast<std::int64_t>(k_cell_half_mm));
    }
}

TEST(RollRouteStall, ARouteShutInACellFarFromItsTargetStallsAfterTheWindow) {
    GameMap const map = enclosedSpawnCourse();
    Route const r = makeRoute({});
    ASSERT_TRUE(spawnPickAllowed(map, r.team, {}, static_cast<double>(r.spawn_x_mm),
                                 static_cast<double>(r.spawn_y_mm), {}, 0.0));
    RouteScore const s = rollRoute(map, r, RolloutOptions{}).score;
    EXPECT_EQ(s.end, RouteEnd::k_stalled);
    EXPECT_GE(s.ticks, k_stall_window_ticks);
    EXPECT_LT(s.ticks, k_max_rollout_ticks);
    EXPECT_LT(s.grab_tick, 0);
    EXPECT_LT(s.capture_tick, 0);
}

TEST(RollRouteStall, ARouteShutInACellInsideItsFinalZoneNeverStalls) {
    GameMap map = enclosedSpawnCourse();
    for (MapObjective& objective : map.objectives) {
        if (objective.team_id == 2) {
            objective.x_mm = -500000.0;
            objective.y_mm = 60000.0;
        }
    }
    Route const r = makeRoute({});
    ASSERT_TRUE(spawnPickAllowed(map, r.team, {}, static_cast<double>(r.spawn_x_mm),
                                 static_cast<double>(r.spawn_y_mm), {}, 0.0));
    ASSERT_LT(60000, k_final_zone_mm);
    RouteScore const s = rollRoute(map, r, RolloutOptions{}).score;
    EXPECT_NE(s.end, RouteEnd::k_stalled);
    EXPECT_EQ(s.end, RouteEnd::k_timeout);
    EXPECT_EQ(s.ticks, k_max_rollout_ticks);
}

}  // namespace
}  // namespace unbound::route_search
