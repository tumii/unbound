/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_world.hpp"

#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// Flat ground at z=0, up-normal everywhere -- no on-disk asset needed.
GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

// GameConfig::bots (bot count).
TEST(MakeWorldTest, ZeroBotsYieldsJustTheEgo) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    PlayerState const ego =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    std::mt19937 rng(0xB0715EEDu);

    WorldState const world = makeWorld(ego, slice, clampedTo(slice), map, rng,
                                       seedBotRoster(0, 0, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(world.agents.size(), 1u);
    EXPECT_EQ(world.agents[0].spawn.agent_id, k_ego_agent_id);
}

TEST(MakeWorldTest, DefaultThreeBotsAreUntagged) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    PlayerState const ego =
        makeSpawnState(map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
    std::mt19937 rng(0xB0715EEDu);

    WorldState const world = makeWorld(ego, slice, clampedTo(slice), map, rng,
                                       seedBotRoster(3, 0, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(world.agents.size(), 4u);  // ego + 3 bots
    EXPECT_EQ(world.agents[0].spawn.team_id, 0);
    for (std::size_t i = 1; i < world.agents.size(); ++i) {
        EXPECT_EQ(world.agents[i].spawn.team_id, 0);
    }
}

TEST(SpawnBotsTest, CountPastThreeCyclesSuits) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(5, 0, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 5u);
    std::vector<suit::SuitType> const expected = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                  suit::SuitType::k_heavy, suit::SuitType::k_light,
                                                  suit::SuitType::k_medium};
    for (std::size_t i = 0; i < bots.size(); ++i) {
        EXPECT_EQ(bots[i].spawn.suit_type, expected[i]);
        EXPECT_EQ(bots[i].spawn.agent_id, k_ego_agent_id + 1 + i);
    }
}

// One body per roster entry, carrying that entry's own id, team and suit
// (a roster mixes /bot spawn batches, so neither ids nor teams need be uniform).
TEST(SpawnBotsTest, EachBodyTakesItsEntrysIdTeamAndSuit) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);
    std::vector<BotEntry> const roster = {
        BotEntry{.agent_id = 40, .team = 1, .suit = suit::SuitType::k_heavy},
        BotEntry{.agent_id = 7, .team = 2, .suit = suit::SuitType::k_heavy},
        BotEntry{.agent_id = 91, .team = 2, .suit = suit::SuitType::k_medium},
    };

    std::vector<PlayerState> const bots =
        spawnBots(map, slice, clampedTo(slice), rng, roster, 0 * ns);

    ASSERT_EQ(bots.size(), roster.size());
    for (std::size_t i = 0; i < bots.size(); ++i) {
        EXPECT_EQ(bots[i].spawn.agent_id, roster[i].agent_id);
        EXPECT_EQ(bots[i].spawn.team_id, roster[i].team);
        EXPECT_EQ(bots[i].spawn.suit_type, roster[i].suit);
    }
}

TEST(SpawnBotsTest, AllBotsTakeTheGivenTeamId) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(3, 2, k_ego_agent_id + 1), 0 * ns);

    for (PlayerState const& bot : bots) EXPECT_EQ(bot.spawn.team_id, 2);
}

// makeFlatMap's own extent plus one circular spawn zone bound to team 1, mirroring
// rules/spawn_select_test.cc's twoTeamZoneMap fixture shape.
GameMap makeFlatMapWithTeamZone(std::uint8_t team_id, double radius_mm) {
    GameMap map = makeFlatMap();
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 0.0;
    zone.footprint.center_y_mm = 0.0;
    zone.footprint.radius_mm = radius_mm;
    zone.team_id = team_id;
    map.spawn_zones.push_back(zone);
    return map;
}

// spawnBots' own doc contract: placement is fed to rules/spawn_select.hpp's selectSpawn, "which
// pulls it inside the team's spawn zone ... when the map declares one" -- every bot placed for a
// team with a declared zone must land inside that zone's own footprint.
TEST(SpawnBotsTest, EveryBotLandsInsideItsTeamsSpawnZoneOnAZonedMap) {
    GameMap const map = makeFlatMapWithTeamZone(/*team_id=*/1, /*radius_mm=*/3000.0);
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(4, 1, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 4u);
    for (PlayerState const& bot : bots) {
        double const x_mm = static_cast<double>(toMillimeters(bot.live.body.position.x));
        double const y_mm = static_cast<double>(toMillimeters(bot.live.body.position.y));
        EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[0].footprint, x_mm, y_mm))
            << "bot at (" << x_mm << ", " << y_mm << ") landed outside its team's zone";
    }
}

// A map tiny enough (1mm half-extent) that the "random offset along slice" every bot's request
// starts from is certain to land well outside it: selectSpawn's own doc says an out-of-zone
// request "is first clamped to the map extent", and -- with no zone declared here at all -- that
// clamp is the WHOLE placement rule, so every returned bot must stay within it.
TEST(SpawnBotsTest, BotsAreClampedToTheMapExtentWhenNoZoneApplies) {
    GameMap map = makeFlatMap();
    map.width_m = 0.002;
    map.depth_m = 0.002;
    map.cell_size_m = 0.002;
    double const half_w_mm = map.width_m * 1000.0 / 2.0;
    double const half_d_mm = map.depth_m * 1000.0 / 2.0;
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(4, 0, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 4u);
    for (PlayerState const& bot : bots) {
        double const x_mm = static_cast<double>(toMillimeters(bot.live.body.position.x));
        double const y_mm = static_cast<double>(toMillimeters(bot.live.body.position.y));
        EXPECT_LE(x_mm, half_w_mm + 1.0) << "x escaped the map extent";
        EXPECT_GE(x_mm, -half_w_mm - 1.0) << "x escaped the map extent";
        EXPECT_LE(y_mm, half_d_mm + 1.0) << "y escaped the map extent";
        EXPECT_GE(y_mm, -half_d_mm - 1.0) << "y escaped the map extent";
    }
}

// spawnBots' own doc contract's last clause: every pair placed in one batch stays at least
// k_bot_spawn_separation_mm apart in plan view. A non-zero, non-teamless team id (as
// AllBotsTakeTheGivenTeamId above also uses) so sameSide reads every earlier bot as a TEAMMATE, the
// case this separation applies to.
TEST(SpawnBotsTest, BotsInOneBatchClearMinBodyOverlapFromEachOther) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(6, 1, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 6u);
    for (std::size_t i = 0; i < bots.size(); ++i) {
        for (std::size_t j = i + 1; j < bots.size(); ++j) {
            double const dx_mm = static_cast<double>(toMillimeters(bots[i].live.body.position.x) -
                                                     toMillimeters(bots[j].live.body.position.x));
            double const dy_mm = static_cast<double>(toMillimeters(bots[i].live.body.position.y) -
                                                     toMillimeters(bots[j].live.body.position.y));
            EXPECT_GE(dx_mm * dx_mm + dy_mm * dy_mm,
                      k_bot_spawn_separation_mm * k_bot_spawn_separation_mm)
                << "bots " << i << " and " << j << " are too close";
        }
    }
}

// spawnBots' own doc contract: `constraint` is forwarded to selectSpawn as its clamp plane
// (rules/spawn_select.hpp), which -- when present -- walks a colliding bot's relocation only
// along that plane's own direction. A diagonal slice (never axis-aligned) so a bot that
// happened to land on an axis wouldn't hide a real off-slice escape, and enough bots (20, on a
// map this size) that some of them are certain to need relocating to clear each other's
// separation -- every one of them, including those, must still lie exactly on the line.
TEST(SpawnBotsTest, ClampedBotsLandExactlyOnTheSlice) {
    GameMap const map = makeFlatMap();
    Slice const slice{Vec3d{0.0, 0.0, 0.0}, normalized(Vec3d{1.0, 1.0, 0.0})};
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots = spawnBots(
        map, slice, clampedTo(slice), rng, seedBotRoster(20, 1, k_ego_agent_id + 1), 0 * ns);

    ASSERT_EQ(bots.size(), 20u);
    for (PlayerState const& bot : bots) {
        double const x_mm = static_cast<double>(toMillimeters(bot.live.body.position.x));
        double const y_mm = static_cast<double>(toMillimeters(bot.live.body.position.y));
        double const cross = (x_mm - slice.origin.x) * slice.direction.y -
                             (y_mm - slice.origin.y) * slice.direction.x;
        EXPECT_NEAR(cross, 0.0, 1.0) << "bot at (" << x_mm << ", " << y_mm << ") left the slice";
    }
}

// Every bot spawnBots places carries the hold passed in, exactly like
// makeSpawnState's own ego-facing field.
TEST(SpawnBotsTest, EveryBotCarriesTheGivenHold) {
    GameMap const map = makeFlatMap();
    Slice const slice;
    std::mt19937 rng(0xB0715EEDu);

    std::vector<PlayerState> const bots =
        spawnBots(map, slice, clampedTo(slice), rng, seedBotRoster(3, 0, k_ego_agent_id + 1),
                  333'000'000 * ns);

    ASSERT_EQ(bots.size(), 3u);
    for (PlayerState const& bot : bots)
        EXPECT_EQ(bot.live.vitals.spawn_hold_remaining_ns, 333'000'000 * ns);
}

// GameConfig::bot_team resolved against ModeRules::team_count (runPhysicsThread/
// runHostThread/runDedicatedServer's call-site rule): in range -> that team,
// otherwise teamless.
TEST(ResolveBotTeamTest, InRangeTeamResolvesToItself) {
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/2, /*team_count=*/2), 2);
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/1, /*team_count=*/4), 1);
}

TEST(ResolveBotTeamTest, OutOfRangeTeamResolvesToTeamless) {
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/3, /*team_count=*/2), 0);  // mode has no team 3
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/1, /*team_count=*/0), 0);  // roam: no teams at all
    EXPECT_EQ(resolveBotTeam(/*bot_team=*/0, /*team_count=*/2), 0);  // 0 always means teamless
}

// -- stemOfMapPath -------------------------------------------------------------

TEST(StemOfMapPathTest, DirectoriesAndExtensionAreStripped) {
    EXPECT_EQ(stemOfMapPath("maps/ubd_cave.ubdmap"), "ubd_cave");
}

TEST(StemOfMapPathTest, ABareNameWithoutExtensionIsUnchanged) {
    EXPECT_EQ(stemOfMapPath("ubd_cave"), "ubd_cave");
}

TEST(StemOfMapPathTest, OnlyTheLastExtensionIsRemoved) {
    EXPECT_EQ(stemOfMapPath("a.b.ubdmap"), "a.b");
}

TEST(StemOfMapPathTest, AnEmptyPathGivesAnEmptyStem) { EXPECT_EQ(stemOfMapPath(""), ""); }

// -- botsOnlyWorld -------------------------------------------------------------

// Mixed ids (not ascending), teams and suits, as a roster of several /bot spawn batches is.
std::vector<BotEntry> mixedRoster() {
    return {
        BotEntry{.agent_id = 12, .team = 1, .suit = suit::SuitType::k_heavy},
        BotEntry{.agent_id = 5, .team = 2, .suit = suit::SuitType::k_light},
        BotEntry{.agent_id = 30, .team = 0, .suit = suit::SuitType::k_medium},
    };
}

// freeHeading() differs from the default (clamped) constraint, so the constraint seen can only be
// the argument.
TEST(BotsOnlyWorldTest, CarriesTheGivenConstraintAndTheDefaultSlice) {
    GameMap const map = makeFlatMap();
    std::mt19937 rng(0xB0715EEDu);

    WorldState const world = botsOnlyWorld(map, freeHeading(), rng, mixedRoster(), 0 * ns);

    EXPECT_FALSE(world.rules.constraint.clamped());
    Slice const fresh;
    EXPECT_EQ(world.rules.slice.origin.x, fresh.origin.x);
    EXPECT_EQ(world.rules.slice.origin.y, fresh.origin.y);
    EXPECT_EQ(world.rules.slice.origin.z, fresh.origin.z);
    EXPECT_EQ(world.rules.slice.direction.x, fresh.direction.x);
    EXPECT_EQ(world.rules.slice.direction.y, fresh.direction.y);
    EXPECT_EQ(world.rules.slice.direction.z, fresh.direction.z);
}

TEST(BotsOnlyWorldTest, AClampedConstraintKeepsItsOwnPlane) {
    GameMap const map = makeFlatMap();
    std::mt19937 rng(0xB0715EEDu);
    Slice const plane{Vec3d{10.0, 20.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};

    WorldState const world = botsOnlyWorld(map, clampedTo(plane), rng, mixedRoster(), 0 * ns);

    ASSERT_TRUE(world.rules.constraint.clamped());
    EXPECT_EQ(world.rules.constraint.slice().origin.x, plane.origin.x);
    EXPECT_EQ(world.rules.constraint.slice().origin.y, plane.origin.y);
    EXPECT_EQ(world.rules.constraint.slice().direction.x, plane.direction.x);
    EXPECT_EQ(world.rules.constraint.slice().direction.y, plane.direction.y);
}

TEST(BotsOnlyWorldTest, OneAgentPerRosterEntryWithItsIdAndTeamAndNoEgo) {
    GameMap const map = makeFlatMap();
    std::mt19937 rng(0xB0715EEDu);
    std::vector<BotEntry> const roster = mixedRoster();

    WorldState const world = botsOnlyWorld(map, MovementConstraint{}, rng, roster, 0 * ns);

    ASSERT_EQ(world.agents.size(), roster.size());
    for (std::size_t i = 0; i < world.agents.size(); ++i) {
        EXPECT_EQ(world.agents[i].spawn.agent_id, roster[i].agent_id) << "agent " << i;
        EXPECT_EQ(world.agents[i].spawn.team_id, roster[i].team) << "agent " << i;
        EXPECT_NE(world.agents[i].spawn.agent_id, k_ego_agent_id);
    }
}

TEST(BotsOnlyWorldTest, AnEmptyRosterGivesNoAgents) {
    GameMap const map = makeFlatMap();
    std::mt19937 rng(0xB0715EEDu);

    WorldState const world = botsOnlyWorld(map, MovementConstraint{}, rng, {}, 0 * ns);

    EXPECT_TRUE(world.agents.empty());
}

// -- occupiedBy ----------------------------------------------------------------

TEST(OccupiedByTest, OnePointPerAgentInOrderWithItsTeamAndWholeMmPosition) {
    GameMap const map = makeFlatMap();
    WorldState world;
    double const xs_mm[3] = {1234.0, -500.0, 0.0};
    double const ys_mm[3] = {0.0, 250.0, -777.0};
    std::uint8_t const teams[3] = {2, 0, 1};
    for (std::size_t i = 0; i < 3; ++i) {
        PlayerState agent = makeSpawnState(map, xs_mm[i], ys_mm[i],
                                           defaultLoadout(suit::SuitType::k_light), 0 * ns);
        agent.spawn.agent_id = 10 + i;
        agent.spawn.team_id = teams[i];
        world.agents.push_back(agent);
    }

    std::vector<SpawnPoint> const points = occupiedBy(world);

    ASSERT_EQ(points.size(), world.agents.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        PlayerState const& agent = world.agents[i];
        EXPECT_EQ(points[i].team_id, agent.spawn.team_id) << "point " << i;
        EXPECT_EQ(points[i].x_mm, std::round(points[i].x_mm)) << "x is not whole mm at " << i;
        EXPECT_EQ(points[i].y_mm, std::round(points[i].y_mm)) << "y is not whole mm at " << i;
        EXPECT_NEAR(points[i].x_mm, static_cast<double>(toMillimeters(agent.live.body.position.x)),
                    1.0)
            << "point " << i;
        EXPECT_NEAR(points[i].y_mm, static_cast<double>(toMillimeters(agent.live.body.position.y)),
                    1.0)
            << "point " << i;
    }
}

TEST(OccupiedByTest, AnEmptyWorldGivesNoPoints) { EXPECT_TRUE(occupiedBy(WorldState{}).empty()); }

// -- resolvedRoster ------------------------------------------------------------

TEST(ResolvedRosterTest, TeamsInRangeAreKeptAndTheRestBecomeTeamless) {
    std::vector<BotEntry> const roster = {
        BotEntry{.agent_id = 7, .team = 1, .suit = suit::SuitType::k_light},
        BotEntry{.agent_id = 3, .team = 2, .suit = suit::SuitType::k_medium},
        BotEntry{.agent_id = 9, .team = 0, .suit = suit::SuitType::k_heavy},
        BotEntry{.agent_id = 4, .team = 3, .suit = suit::SuitType::k_light},
    };

    std::vector<BotEntry> const resolved = resolvedRoster(roster, /*team_count=*/2);

    ASSERT_EQ(resolved.size(), roster.size());
    EXPECT_EQ(resolved[0].team, 1);
    EXPECT_EQ(resolved[1].team, 2);  // team_count itself is in range
    EXPECT_EQ(resolved[2].team, 0);
    EXPECT_EQ(resolved[3].team, 0);  // above team_count
    for (std::size_t i = 0; i < roster.size(); ++i) {
        EXPECT_EQ(resolved[i].agent_id, roster[i].agent_id) << "order or id changed at " << i;
    }
}

TEST(ResolvedRosterTest, TheInputRosterKeepsItsRequestedTeams) {
    std::vector<BotEntry> const roster = {
        BotEntry{.agent_id = 1, .team = 2, .suit = suit::SuitType::k_light},
        BotEntry{.agent_id = 2, .team = 3, .suit = suit::SuitType::k_light},
    };

    std::vector<BotEntry> const resolved = resolvedRoster(roster, /*team_count=*/0);

    ASSERT_EQ(resolved.size(), 2u);
    EXPECT_EQ(resolved[0].team, 0);
    EXPECT_EQ(roster[0].team, 2);
    EXPECT_EQ(roster[1].team, 3);
}

// -- requestedBotTeam ----------------------------------------------------------

TEST(RequestedBotTeamTest, NegativeGivesZero) { EXPECT_EQ(requestedBotTeam(-1), 0); }

TEST(RequestedBotTeamTest, InRangeIsKept) {
    EXPECT_EQ(requestedBotTeam(0), 0);
    EXPECT_EQ(requestedBotTeam(1), 1);
    EXPECT_EQ(requestedBotTeam(k_max_teams), k_max_teams);
}

TEST(RequestedBotTeamTest, AboveTheMaximumClampsToIt) {
    EXPECT_EQ(requestedBotTeam(k_max_teams + 1), k_max_teams);
}

}  // namespace
}  // namespace unbound
