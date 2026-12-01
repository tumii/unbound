/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/overview/overview.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// buildOverviewFrame's own contract (both overloads): order preserved, caps enforced by
// truncation keeping the first entries, is_viewer set on exactly the matching id, heading zeroed
// below the documented speed floor, and the WorldState overload matching the span overload on
// identical data. OverviewSource's members are spans, so every test below keeps its own backing
// vector alive for as long as the span into it is read.
namespace unbound {
namespace {

PlayerState makePlayer(std::uint64_t id, std::int64_t x_mm, std::int64_t y_mm,
                       suit::SuitType suit = suit::SuitType::k_light, std::uint8_t team_id = 0) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(x_mm), exactLengthFromMm(y_mm), 0 * mm};
    p.spawn.suit_type = suit;
    p.spawn.team_id = team_id;
    return p;
}

PlayerState withVelocity(PlayerState p, std::int64_t vx_mm_s, std::int64_t vy_mm_s) {
    p.live.body.velocity = Vec3<ExactSpeed>{vx_mm_s * (mm / s), vy_mm_s * (mm / s), 0 * (mm / s)};
    return p;
}

ProjectileState makeShot(std::int64_t x_mm, std::int64_t y_mm,
                         weapon::ProjectileType kind = weapon::ProjectileType::k_ball) {
    ProjectileState p;
    p.live.position =
        Vec3Point<ExactLength>{exactLengthFromMm(x_mm), exactLengthFromMm(y_mm), 0 * mm};
    p.spawn.weapon = referenceWeapon(kind);
    return p;
}

Explosion makeBlast(std::int64_t x_mm, std::int64_t y_mm, TickPoint spawn,
                    weapon::WeaponType source_weapon = weapon::k_default_arm_throw) {
    Explosion e;
    e.position = Vec3Point<ExactLength>{exactLengthFromMm(x_mm), exactLengthFromMm(y_mm), 0 * mm};
    e.spawn_timestamp = spawn;
    e.source_weapon = source_weapon;
    return e;
}

TEST(BuildOverviewFrameTest, EmptySourceGivesEmptyVectorsTickAndMapDims) {
    GameMap const map = makeFlatMap();
    OverviewSource source;
    source.now = tickFromNanos(5'000'000);
    OverviewFrame const frame = buildOverviewFrame(source, map);
    EXPECT_TRUE(frame.agents.empty());
    EXPECT_TRUE(frame.shots.empty());
    EXPECT_TRUE(frame.blasts.empty());
    EXPECT_EQ(frame.tick_ns, 5'000'000);
    EXPECT_EQ(frame.map_width_mm, 2'000'000);  // makeFlatMap is 2000 m x 2000 m
    EXPECT_EQ(frame.map_depth_mm, 2'000'000);
}

TEST(BuildOverviewFrameTest, OneAgentCopiesPositionTeamAndSuit) {
    GameMap const map = makeFlatMap();
    std::vector<PlayerState> const agents = {makePlayer(7, 1234, -5678, suit::SuitType::k_heavy,
                                                        /*team_id=*/3)};
    OverviewSource source;
    source.agents = agents;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.agents.size(), 1u);
    OverviewAgent const& oa = frame.agents[0];
    EXPECT_EQ(oa.agent_id, 7u);
    EXPECT_EQ(oa.x_mm, 1234);
    EXPECT_EQ(oa.y_mm, -5678);
    EXPECT_EQ(oa.team_id, 3);
    EXPECT_EQ(oa.suit, suit::SuitType::k_heavy);
}

TEST(BuildOverviewFrameTest, IsViewerIsSetOnlyForTheMatchingId) {
    GameMap const map = makeFlatMap();
    std::vector<PlayerState> const agents = {makePlayer(7, 0, 0)};
    OverviewSource source;
    source.agents = agents;

    source.viewer_agent_id = 7;
    EXPECT_TRUE(buildOverviewFrame(source, map).agents[0].is_viewer);

    source.viewer_agent_id = 99;
    EXPECT_FALSE(buildOverviewFrame(source, map).agents[0].is_viewer);

    source.viewer_agent_id = std::nullopt;
    EXPECT_FALSE(buildOverviewFrame(source, map).agents[0].is_viewer);
}

TEST(BuildOverviewFrameTest,
     HeadingIsZeroBelowTheSpeedFloorAndAUnitDirectionTimesAThousandAtOrAboveIt) {
    GameMap const map = makeFlatMap();

    auto heading_for = [&](std::int64_t vx, std::int64_t vy) {
        std::vector<PlayerState> const agents = {withVelocity(makePlayer(0, 0, 0), vx, vy)};
        OverviewSource source;
        source.agents = agents;
        return buildOverviewFrame(source, map).agents[0];
    };

    // Zero velocity -> zero heading.
    OverviewAgent oa = heading_for(0, 0);
    EXPECT_EQ(oa.heading_milli_x, 0);
    EXPECT_EQ(oa.heading_milli_y, 0);

    // 50 mm/s < the 100 mm/s floor -> still zero.
    oa = heading_for(50, 0);
    EXPECT_EQ(oa.heading_milli_x, 0);
    EXPECT_EQ(oa.heading_milli_y, 0);

    // (300, 400) mm/s -> magnitude 500, unit (0.6, 0.8) * 1000 = (600, 800).
    oa = heading_for(300, 400);
    EXPECT_EQ(oa.heading_milli_x, 600);
    EXPECT_EQ(oa.heading_milli_y, 800);

    // (-1000, 0) mm/s -> unit (-1, 0) * 1000 = (-1000, 0).
    oa = heading_for(-1000, 0);
    EXPECT_EQ(oa.heading_milli_x, -1000);
    EXPECT_EQ(oa.heading_milli_y, 0);
}

TEST(BuildOverviewFrameTest, AgentOrderIsPreserved) {
    GameMap const map = makeFlatMap();
    std::vector<PlayerState> const agents = {makePlayer(5, 0, 0), makePlayer(1, 0, 0),
                                             makePlayer(9, 0, 0)};
    OverviewSource source;
    source.agents = agents;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.agents.size(), 3u);
    EXPECT_EQ(frame.agents[0].agent_id, 5u);
    EXPECT_EQ(frame.agents[1].agent_id, 1u);
    EXPECT_EQ(frame.agents[2].agent_id, 9u);
}

TEST(BuildOverviewFrameTest, AgentsOverTheCapAreTruncatedKeepingTheFirstEntries) {
    GameMap const map = makeFlatMap();
    std::vector<PlayerState> agents;
    for (std::uint64_t i = 0; i < k_overview_agent_cap + 5; ++i) {
        agents.push_back(makePlayer(i, 0, 0));
    }
    OverviewSource source;
    source.agents = agents;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.agents.size(), k_overview_agent_cap);
    for (std::size_t i = 0; i < k_overview_agent_cap; ++i) {
        EXPECT_EQ(frame.agents[i].agent_id, i) << "index " << i;
    }
}

TEST(BuildOverviewFrameTest, OneShotCopiesPositionAndKind) {
    GameMap const map = makeFlatMap();
    std::vector<ProjectileState> const shots = {
        makeShot(4321, -1111, weapon::ProjectileType::k_mortar_shell)};
    OverviewSource source;
    source.projectiles = shots;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.shots.size(), 1u);
    EXPECT_EQ(frame.shots[0].x_mm, 4321);
    EXPECT_EQ(frame.shots[0].y_mm, -1111);
    EXPECT_EQ(frame.shots[0].kind, weapon::ProjectileType::k_mortar_shell);
}

TEST(BuildOverviewFrameTest, ShotOrderIsPreservedAndOverTheCapIsTruncatedKeepingTheFirstEntries) {
    GameMap const map = makeFlatMap();
    std::vector<ProjectileState> shots;
    for (std::int64_t i = 0; i < static_cast<std::int64_t>(k_overview_shot_cap) + 5; ++i) {
        shots.push_back(makeShot(i, 0));
    }
    OverviewSource source;
    source.projectiles = shots;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.shots.size(), k_overview_shot_cap);
    for (std::size_t i = 0; i < k_overview_shot_cap; ++i) {
        EXPECT_EQ(frame.shots[i].x_mm, static_cast<std::int32_t>(i)) << "index " << i;
    }
}

TEST(BuildOverviewFrameTest, BlastCopiesPositionAndRoundsTheSourceWeaponsRadius) {
    GameMap const map = makeFlatMap();
    TickPoint const now = tickFromNanos(1'000'000'000);
    std::vector<Explosion> const blasts = {
        makeBlast(100, -200, now), makeBlast(0, 0, now, weapon::WeaponType::k_disc_launcher_s)};
    OverviewSource source;
    source.now = now;
    source.explosions = blasts;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.blasts.size(), 2u);
    EXPECT_EQ(frame.blasts[0].x_mm, 100);
    EXPECT_EQ(frame.blasts[0].y_mm, -200);
    EXPECT_EQ(frame.blasts[0].radius_mm, std::lround(toMillimetersF64(explosionRadius(blasts[0]))));
    EXPECT_EQ(frame.blasts[1].radius_mm, std::lround(toMillimetersF64(explosionRadius(blasts[1]))));
}

TEST(BuildOverviewFrameTest, BlastKindIsItsSourceWeaponsBody) {
    GameMap const map = makeFlatMap();
    TickPoint const now = tickFromNanos(1'000'000'000);
    std::vector<Explosion> const blasts = {makeBlast(0, 0, now, weapon::WeaponType::k_mortar)};
    OverviewSource source;
    source.now = now;
    source.explosions = blasts;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.blasts.size(), 1u);
    EXPECT_EQ(frame.blasts[0].kind, weapon::ProjectileType::k_mortar_shell);
}

TEST(BuildOverviewFrameTest, BlastAgeIsNowMinusSpawnAndMayBeNegative) {
    GameMap const map = makeFlatMap();
    TickPoint const now = tickFromNanos(1'000'000'000);

    // Spawned in the past: a positive age.
    std::vector<Explosion> const past_blast = {makeBlast(0, 0, tickFromNanos(600'000'000))};
    OverviewSource past_source;
    past_source.now = now;
    past_source.explosions = past_blast;
    EXPECT_EQ(buildOverviewFrame(past_source, map).blasts[0].age_ns, 400'000'000);

    // Spawned "in the future" relative to now: kept as a negative age, not clamped.
    std::vector<Explosion> const future_blast = {makeBlast(0, 0, tickFromNanos(1'500'000'000))};
    OverviewSource future_source;
    future_source.now = now;
    future_source.explosions = future_blast;
    EXPECT_EQ(buildOverviewFrame(future_source, map).blasts[0].age_ns, -500'000'000);
}

TEST(BuildOverviewFrameTest, BlastsOverTheCapAreTruncatedKeepingTheFirstEntries) {
    GameMap const map = makeFlatMap();
    TickPoint const now = tickFromNanos(0);
    std::vector<Explosion> blasts;
    for (std::int64_t i = 0; i < static_cast<std::int64_t>(k_overview_blast_cap) + 5; ++i) {
        blasts.push_back(makeBlast(i, 0, now));
    }
    OverviewSource source;
    source.now = now;
    source.explosions = blasts;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.blasts.size(), k_overview_blast_cap);
    for (std::size_t i = 0; i < k_overview_blast_cap; ++i) {
        EXPECT_EQ(frame.blasts[i].x_mm, static_cast<std::int32_t>(i)) << "index " << i;
    }
}

FlagState makeFlagHome(std::uint8_t team_id, std::int64_t x_mm, std::int64_t y_mm) {
    FlagState flag;
    flag.spawn.team_id = team_id;
    flag.live.phase = FlagPhase::k_home;
    flag.spawn.stand =
        Vec3Point<ExactLength>{exactLengthFromMm(x_mm), exactLengthFromMm(y_mm), 0 * mm};
    flag.live.position = flag.spawn.stand;
    return flag;
}

FlagState makeFlagCarried(std::uint8_t team_id, std::int64_t stand_x_mm, std::int64_t stand_y_mm,
                          std::int64_t pos_x_mm, std::int64_t pos_y_mm) {
    FlagState flag;
    flag.spawn.team_id = team_id;
    flag.live.phase = FlagPhase::k_carried;
    flag.spawn.stand = Vec3Point<ExactLength>{exactLengthFromMm(stand_x_mm),
                                              exactLengthFromMm(stand_y_mm), 0 * mm};
    flag.live.position =
        Vec3Point<ExactLength>{exactLengthFromMm(pos_x_mm), exactLengthFromMm(pos_y_mm), 0 * mm};
    return flag;
}

TEST(BuildOverviewFrameTest, NoFlagsGivesEmptyVector) {
    GameMap const map = makeFlatMap();
    OverviewSource source;
    EXPECT_TRUE(buildOverviewFrame(source, map).flags.empty());
}

TEST(BuildOverviewFrameTest, HomeFlagReportsAtHomeAndStandPosition) {
    GameMap const map = makeFlatMap();
    std::vector<FlagState> const flags = {makeFlagHome(1, 1000, 2000)};
    OverviewSource source;
    source.flags = flags;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.flags.size(), 1u);
    EXPECT_TRUE(frame.flags[0].at_home);
    EXPECT_EQ(frame.flags[0].x_mm, 1000);
    EXPECT_EQ(frame.flags[0].y_mm, 2000);
    EXPECT_EQ(frame.flags[0].stand_x_mm, 1000);
    EXPECT_EQ(frame.flags[0].stand_y_mm, 2000);
    EXPECT_EQ(frame.flags[0].team_id, 1u);
}

TEST(BuildOverviewFrameTest, CarriedFlagReportsNotAtHomeAndBothPositions) {
    GameMap const map = makeFlatMap();
    std::vector<FlagState> const flags = {makeFlagCarried(2, 1000, 2000, 300, 400)};
    OverviewSource source;
    source.flags = flags;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.flags.size(), 1u);
    EXPECT_FALSE(frame.flags[0].at_home);
    EXPECT_EQ(frame.flags[0].x_mm, 300);
    EXPECT_EQ(frame.flags[0].y_mm, 400);
    EXPECT_EQ(frame.flags[0].stand_x_mm, 1000);
    EXPECT_EQ(frame.flags[0].stand_y_mm, 2000);
}

TEST(BuildOverviewFrameTest, NineFlagsKeepsTheFirstEight) {
    GameMap const map = makeFlatMap();
    std::vector<FlagState> flags;
    for (std::int64_t i = 0; i < 9; ++i) {
        flags.push_back(makeFlagHome(1, i, 0));
    }
    OverviewSource source;
    source.flags = flags;
    OverviewFrame const frame = buildOverviewFrame(source, map);
    ASSERT_EQ(frame.flags.size(), k_overview_flag_cap);
    for (std::size_t i = 0; i < k_overview_flag_cap; ++i) {
        EXPECT_EQ(frame.flags[i].x_mm, static_cast<std::int32_t>(i));
    }
}

TEST(BuildOverviewFrameTest, WorldStateOverloadMatchesTheSpanOverloadOnTheSameData) {
    GameMap const map = makeFlatMap();
    WorldState world;
    world.tick = tickFromNanos(2'000'000'000);
    world.agents = {makePlayer(0, 100, 200, suit::SuitType::k_medium, 1),
                    makePlayer(1, -100, -200, suit::SuitType::k_light, 2)};
    world.projectiles = {makeShot(50, 60, weapon::ProjectileType::k_disc)};
    world.explosions = {makeBlast(10, 20, tickFromNanos(1'900'000'000))};
    world.flags = {makeFlagHome(1, 1000, 2000)};

    OverviewFrame const via_world = buildOverviewFrame(world, map, /*viewer_agent_id=*/1);

    OverviewSource source;
    source.agents = world.agents;
    source.projectiles = world.projectiles;
    source.explosions = world.explosions;
    source.flags = world.flags;
    source.now = world.tick;
    source.viewer_agent_id = 1;
    OverviewFrame const via_span = buildOverviewFrame(source, map);

    EXPECT_EQ(via_world, via_span);
}

// --- knowledge ---

AgentKnowledge entryOf(std::uint64_t id, NanosecondI64 gathered,
                       std::optional<TickPoint> until = std::nullopt) {
    AgentKnowledge e;
    e.agent_id = id;
    e.gathered = gathered;
    e.tracked_until = until;
    return e;
}

// Team 1's knowledge as of `at`. Agents: 1 the viewer (team 1), 2 a teammate, 10..14 enemies
// (team 2) with 0, 1, 2, 3 and 4 quarters, 15 an enemy tracked with nothing gathered.
struct KnowledgeScene {
    GameMap map = makeFlatMap();
    TickPoint at = tickFromNanos(9'000'000'000);
    std::vector<PlayerState> agents{
        makePlayer(1, 0, 0, suit::SuitType::k_light, 1),
        makePlayer(2, 1000, 0, suit::SuitType::k_light, 1),
        makePlayer(10, 2000, 0, suit::SuitType::k_light, 2),
        makePlayer(11, 3000, 0, suit::SuitType::k_light, 2),
        makePlayer(12, 4000, 0, suit::SuitType::k_light, 2),
        makePlayer(13, 5000, 0, suit::SuitType::k_light, 2),
        makePlayer(14, 6000, 0, suit::SuitType::k_light, 2),
        makePlayer(15, 7000, 0, suit::SuitType::k_light, 2),
    };
    TeamKnowledge knowledge;
    KnowledgeScene() {
        knowledge.side = KnowledgeSide{1, 1};
        knowledge.updated_at = at;
        knowledge.agents = {
            entryOf(10, 0 * ns),
            entryOf(11, k_info_quarter_duration),
            entryOf(12, k_info_quarter_duration * 2),
            entryOf(13, k_info_quarter_duration * 3),
            entryOf(14, k_info_gathered_max),
            entryOf(15, 0 * ns, at + k_laser_track_duration),
        };
    }
    OverviewSource source(bool with_knowledge = true) const {
        OverviewSource src;
        src.agents = agents;
        src.now = at;
        src.viewer_agent_id = 1;
        src.knowledge = with_knowledge ? &knowledge : nullptr;
        return src;
    }
};

OverviewAgent const* rowOf(OverviewFrame const& frame, std::uint64_t id) {
    for (OverviewAgent const& a : frame.agents) {
        if (a.agent_id == id) return &a;
    }
    return nullptr;
}

TEST(BuildOverviewFrameKnowledgeTest, AnEnemyWithNoQuartersHasNoRow) {
    KnowledgeScene const scene;
    OverviewFrame const frame = buildOverviewFrame(scene.source(), scene.map);
    EXPECT_EQ(rowOf(frame, 10), nullptr);
    EXPECT_EQ(frame.agents.size(), scene.agents.size() - 1);
}

TEST(BuildOverviewFrameKnowledgeTest, AnEnemyWithOneToThreeQuartersIsSparse) {
    KnowledgeScene const scene;
    OverviewFrame const frame = buildOverviewFrame(scene.source(), scene.map);
    for (std::uint64_t const id : {11u, 12u, 13u}) {
        OverviewAgent const* row = rowOf(frame, id);
        ASSERT_NE(row, nullptr) << id;
        EXPECT_TRUE(row->sparse) << id;
    }
}

TEST(BuildOverviewFrameKnowledgeTest, FullAndTrackedEnemiesAreNotSparse) {
    KnowledgeScene const scene;
    OverviewFrame const frame = buildOverviewFrame(scene.source(), scene.map);
    for (std::uint64_t const id : {14u, 15u}) {
        OverviewAgent const* row = rowOf(frame, id);
        ASSERT_NE(row, nullptr) << id;
        EXPECT_FALSE(row->sparse) << id;
    }
}

TEST(BuildOverviewFrameKnowledgeTest, TheViewerAndATeammateAreUnaffected) {
    KnowledgeScene const scene;
    OverviewFrame const with = buildOverviewFrame(scene.source(), scene.map);
    OverviewFrame const without = buildOverviewFrame(scene.source(false), scene.map);
    for (std::uint64_t const id : {1u, 2u}) {
        ASSERT_NE(rowOf(with, id), nullptr) << id;
        ASSERT_NE(rowOf(without, id), nullptr) << id;
        EXPECT_EQ(*rowOf(with, id), *rowOf(without, id)) << id;
    }
    EXPECT_TRUE(rowOf(with, 1)->is_viewer);
}

TEST(BuildOverviewFrameKnowledgeTest, NullKnowledgeShowsEveryAgentInFull) {
    KnowledgeScene const scene;
    OverviewSource plain;
    plain.agents = scene.agents;
    plain.now = scene.at;
    plain.viewer_agent_id = 1;
    OverviewFrame const frame = buildOverviewFrame(scene.source(false), scene.map);
    EXPECT_EQ(frame, buildOverviewFrame(plain, scene.map));
    ASSERT_EQ(frame.agents.size(), scene.agents.size());
    for (OverviewAgent const& a : frame.agents) EXPECT_FALSE(a.sparse) << a.agent_id;
}

TEST(BuildOverviewFrameKnowledgeTest, LeftOutEnemiesDoNotCountTowardsTheCap) {
    KnowledgeScene scene;
    // One unknown enemy first, then a full cap of fully known ones.
    std::vector<PlayerState> agents{makePlayer(10, 0, 0, suit::SuitType::k_light, 2)};
    for (std::uint64_t i = 0; i < k_overview_agent_cap; ++i) {
        agents.push_back(makePlayer(100 + i, 0, 0, suit::SuitType::k_light, 2));
        scene.knowledge.agents.push_back(entryOf(100 + i, k_info_gathered_max));
    }
    OverviewSource src = scene.source();
    src.agents = agents;
    OverviewFrame const frame = buildOverviewFrame(src, scene.map);
    ASSERT_EQ(frame.agents.size(), k_overview_agent_cap);
    EXPECT_EQ(rowOf(frame, 10), nullptr);
    EXPECT_NE(rowOf(frame, 100 + k_overview_agent_cap - 1), nullptr);
}

}  // namespace
}  // namespace unbound
