/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/overview_log.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// OverviewLog: which moment of the match its two answers show. Every world here carries the number
// of the tick() call it was handed to as its tick, so a delayed answer names the call it came from.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr std::uint32_t k_generation = 0;

constexpr std::int64_t delayTicks(int delay_s) {
    return std::int64_t{delay_s} * 1'000'000'000 / k_physics_tick_ns;
}

// Two agents, one of them moving with `call`, and a flag at its stand.
WorldState quietWorld(std::int64_t call) {
    WorldState world;
    world.tick = tickFromNanos(call * k_physics_tick_ns);
    world.agents = {makeAgent(static_cast<double>(call), 0.0, 1), makeAgent(-3000.0, 0.0, 2)};
    FlagState flag;
    flag.spawn.stand =
        Vec3Point<ExactLength>{exactLengthFromMm(4000), exactLengthFromMm(0), 0 * mm};
    flag.live.position = flag.spawn.stand;
    world.flags = {flag};
    return world;
}

// quietWorld after a kill (agent 2 is gone), a shot, a blast and a flag grab.
WorldState eventfulWorld(std::int64_t call) {
    WorldState world = quietWorld(call);
    world.agents.pop_back();
    ProjectileState shot;
    shot.spawn.weapon = weapon::WeaponType::k_disc_launcher_s;
    world.projectiles = {shot};
    Explosion blast;
    blast.source_weapon = weapon::WeaponType::k_disc_launcher_s;
    blast.spawn_timestamp = world.tick;
    world.explosions = {blast};
    world.flags.front().live.phase = FlagPhase::k_carried;
    world.flags.front().live.holder = 1;
    world.flags.front().live.position = world.agents.front().live.body.position;
    return world;
}

Bytes liveOverview(WorldState const& world, GameMap const& map) {
    return encodeOverview(buildOverviewFrame(world, map, std::nullopt));
}

Bytes terrainOf(GameMap const& map) {
    return encodeOverviewTerrain(
        buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells));
}

void expectEmptyFrameOf(Bytes const& answer, GameMap const& map) {
    OverviewFrame expected;
    OverviewFrame const sized = buildOverviewFrame(WorldState{}, map, std::nullopt);
    expected.map_width_mm = sized.map_width_mm;
    expected.map_depth_mm = sized.map_depth_mm;
    EXPECT_EQ(decodeOverview(answer), expected);
}

// A log on one map, handed quietWorld(call) at every call.
struct RunningLog {
    GameMap map = flatFloor();
    OverviewLog log;
    std::int64_t calls = 0;

    explicit RunningLog(int delay_s) : log(delay_s) {}

    void tickTo(std::int64_t call) {
        while (calls < call) {
            ++calls;
            log.tick(quietWorld(calls), map, k_generation);
        }
    }

    Bytes delayedAnswer() const { return log.overview(true, quietWorld(calls), map); }
    // The call the delayed answer's frame was handed to; 0 for the empty frame.
    std::int64_t shownCall() const {
        return decodeOverview(delayedAnswer()).tick_ns / k_physics_tick_ns;
    }
};

// --- live answers ------------------------------------------------------------------------------

TEST(OverviewLogTest, WithoutADelayItAnswersTheWorldAsItIsNow) {
    RunningLog r(0);
    for (std::int64_t const call : {0, 1, 250}) {
        r.tickTo(call);
        WorldState const now = eventfulWorld(call + 7);
        EXPECT_EQ(r.log.overview(false, now, r.map), liveOverview(now, r.map)) << call;
        EXPECT_EQ(r.log.terrain(false, r.map, k_generation), terrainOf(r.map)) << call;
    }
}

TEST(OverviewLogTest, WithADelayAnUndelayedMatchIsStillAnsweredLive) {
    RunningLog r(1);
    for (std::int64_t const call : {std::int64_t{0}, std::int64_t{1}, 2 * delayTicks(1)}) {
        r.tickTo(call);
        WorldState const now = eventfulWorld(call + 7);
        EXPECT_EQ(r.log.overview(false, now, r.map), liveOverview(now, r.map)) << call;
        EXPECT_EQ(r.log.terrain(false, r.map, k_generation), terrainOf(r.map)) << call;
    }
}

TEST(OverviewLogTest, ALogWithoutADelayKeepsNothingToAnswerADelayedQueryWith) {
    RunningLog r(0);
    r.tickTo(250);
    expectEmptyFrameOf(r.log.overview(true, eventfulWorld(250), r.map), r.map);
}

// --- delayed answers ---------------------------------------------------------------------------

TEST(OverviewLogTest, ADelayedQueryOnAnEmptyLogGetsTheMapAndNothingOfTheWorld) {
    RunningLog r(1);
    expectEmptyFrameOf(r.log.overview(true, eventfulWorld(42), r.map), r.map);
    EXPECT_EQ(r.log.terrain(true, r.map, k_generation), terrainOf(r.map));
}

TEST(OverviewLogTest, TheFirstFrameIsDueExactlyTheDelayAfterItsCall) {
    for (int const delay_s : {1, 3}) {
        SCOPED_TRACE(delay_s);
        RunningLog r(delay_s);
        r.tickTo(delayTicks(delay_s));
        expectEmptyFrameOf(r.delayedAnswer(), r.map);
        r.tickTo(delayTicks(delay_s) + 1);
        EXPECT_EQ(r.delayedAnswer(), liveOverview(quietWorld(1), r.map));
    }
}

TEST(OverviewLogTest, ADelayedAnswerIsTheNewestKeptFrameThatIsOldEnough) {
    std::int64_t const delay = delayTicks(1);
    RunningLog r(1);
    std::int64_t last = 0;
    // Several windows long, so frames that have been dropped must not come back.
    for (std::int64_t call = delay + 1; call <= 5 * delay; ++call) {
        r.tickTo(call);
        std::int64_t const shown = r.shownCall();
        ASSERT_GE(call - shown, delay) << "younger than the delay at call " << call;
        ASSERT_LT(call - shown, delay + k_overview_log_period_ticks)
            << "a newer frame was due at call " << call;
        ASSERT_GE(shown, last) << "went back at call " << call;
        ASSERT_EQ(r.delayedAnswer(), liveOverview(quietWorld(shown), r.map)) << call;
        last = shown;
    }
}

TEST(OverviewLogTest, AMatchThatTurnsDelayedIsLateAtOnce) {
    RunningLog r(1);
    std::int64_t const call = 2 * delayTicks(1);
    for (std::int64_t c = 1; c <= call; ++c) {
        r.tickTo(c);
        (void)r.log.overview(false, quietWorld(c), r.map);
    }
    EXPECT_GT(r.shownCall(), 0) << "the frames of the undelayed time were not kept";
    EXPECT_GE(call - r.shownCall(), delayTicks(1));
}

// --- map changes -------------------------------------------------------------------------------

TEST(OverviewLogTest, AfterAMapChangeDelayedAnswersStayOnTheOldMapUntilTheDelayHasPassed) {
    GameMap const old_map = flatFloor();
    GameMap const new_map = hillyGroundWithRoundShaft();
    Bytes const old_terrain = terrainOf(old_map);
    Bytes const new_terrain = terrainOf(new_map);
    ASSERT_NE(old_terrain, new_terrain) << "test setup";
    std::int64_t const delay = delayTicks(1);
    std::int64_t const change = 2 * delay;

    OverviewLog log(1);
    for (std::int64_t call = 1; call <= change; ++call) {
        log.tick(quietWorld(call), old_map, 0);
    }
    for (std::int64_t call = change + 1; call <= change + 2 * delay; ++call) {
        // The change restarts the world, its tick included.
        WorldState const world = quietWorld(call - change);
        log.tick(world, new_map, 1);
        OverviewFrame const frame = decodeOverview(log.overview(true, world, new_map));
        bool const on_old =
            frame.map_width_mm == buildOverviewFrame(world, old_map, std::nullopt).map_width_mm;
        ASSERT_EQ(log.terrain(true, new_map, 1), on_old ? old_terrain : new_terrain)
            << "the terrain is not the frame's at call " << call;
        ASSERT_FALSE(frame.agents.empty()) << call;
        if (call <= change + delay) {
            ASSERT_TRUE(on_old) << "the new map showed early at call " << call;
        }
        if (call >= change + delay + k_overview_log_period_ticks) {
            ASSERT_FALSE(on_old) << "the old map stayed at call " << call;
        }
        ASSERT_EQ(log.overview(false, world, new_map), liveOverview(world, new_map)) << call;
        ASSERT_EQ(log.terrain(false, new_map, 1), new_terrain) << call;
    }
}

TEST(OverviewLogTest, WhileNoFrameIsDueTheAnswerIsOnTheMapPlayedNow) {
    GameMap const old_map = flatFloor();
    GameMap const new_map = hillyGroundWithRoundShaft();
    OverviewLog log(1);
    log.tick(quietWorld(1), old_map, 0);
    log.tick(quietWorld(1), new_map, 1);
    expectEmptyFrameOf(log.overview(true, quietWorld(1), new_map), new_map);
    EXPECT_EQ(log.terrain(true, new_map, 1), terrainOf(new_map));
}

TEST(OverviewLogTest, TheTerrainOfAGenerationIsTheSameBytesAtEveryQuery) {
    RunningLog r(1);
    Bytes const first = r.log.terrain(false, r.map, k_generation);
    for (std::int64_t call = 1; call <= 3 * delayTicks(1); ++call) {
        r.tickTo(call);
        ASSERT_EQ(r.log.terrain(true, r.map, k_generation), first) << call;
        ASSERT_EQ(r.log.terrain(false, r.map, k_generation), first) << call;
    }
}

// --- no leak -----------------------------------------------------------------------------------

// Two logs see the same worlds up to call `same_until` and different ones after it. No delayed
// answer may tell them apart until the delay after that call has passed.
TEST(OverviewLogNoLeakTest, EventsShowInNoAnswerBeforeTheDelayHasPassed) {
    GameMap const map = flatFloor();
    std::int64_t const delay = delayTicks(1);
    // From the first call on, inside the first window, and after it, at several places between two
    // kept frames.
    for (std::int64_t const same_until : {std::int64_t{0}, std::int64_t{1}, std::int64_t{9},
                                          std::int64_t{10}, delay + 13, 2 * delay, 2 * delay + 1}) {
        SCOPED_TRACE(same_until);
        OverviewLog quiet(1);
        OverviewLog eventful(1);
        bool told_apart = false;
        for (std::int64_t call = 1; call <= same_until + delay + k_overview_log_period_ticks;
             ++call) {
            WorldState const a = quietWorld(call);
            WorldState const b = call <= same_until ? a : eventfulWorld(call);
            quiet.tick(a, map, k_generation);
            eventful.tick(b, map, k_generation);
            Bytes const from_a = quiet.overview(true, a, map);
            Bytes const from_b = eventful.overview(true, b, map);
            ASSERT_EQ(quiet.terrain(true, map, k_generation),
                      eventful.terrain(true, map, k_generation))
                << call;
            if (call <= same_until + delay) {
                ASSERT_EQ(from_a, from_b) << "leaked at call " << call;
            }
            told_apart = told_apart || from_a != from_b;
        }
        EXPECT_TRUE(told_apart) << "the events never showed, so equality above proves nothing";
    }
}

TEST(OverviewLogNoLeakTest, AMapChangeShowsInNoAnswerBeforeTheDelayHasPassed) {
    GameMap const map = flatFloor();
    GameMap const other = hillyGroundWithRoundShaft();
    std::int64_t const delay = delayTicks(1);
    std::int64_t const same_until = delay + 13;  // a frame is due, so no answer needs the live map
    OverviewLog stays(1);
    OverviewLog changes(1);
    for (std::int64_t call = 1; call <= same_until + delay; ++call) {
        bool const changed = call > same_until;
        WorldState const a = quietWorld(call);
        WorldState const b = changed ? quietWorld(call - same_until) : a;
        GameMap const& b_map = changed ? other : map;
        std::uint32_t const b_generation = changed ? 1 : 0;
        stays.tick(a, map, 0);
        changes.tick(b, b_map, b_generation);
        ASSERT_EQ(stays.overview(true, a, map), changes.overview(true, b, b_map)) << call;
        ASSERT_EQ(stays.terrain(true, map, 0), changes.terrain(true, b_map, b_generation)) << call;
    }
}

}  // namespace
}  // namespace unbound
