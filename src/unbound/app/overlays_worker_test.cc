/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/overlays_worker.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "src/unbound/app/agent_path_cache.hpp"
#include "src/unbound/app/ballistic_tilt.hpp"
#include "src/unbound/app/world_overlays.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// OverlaysWorker's contract: collected parts equal buildWorldOverlayParts with one AgentPathCache
// plus a BallisticTiltCache fed the same jobs; a reset epoch is never picked up and restarts the
// tilt cache; `wants` gates one job at a time per tick; one profile frame per job with
// "overlays.parts" then "overlays.tilts". Every test waits idle before it observes, so nothing
// depends on thread timing.
namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

TickPoint const k_t0 = tickFromNanos(5'000'000'000);
TickPoint tickAt(int i) { return k_t0 + std::int64_t{10'000'000} * i * ns; }

std::shared_ptr<GameMap const> wideFlatMap() {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return std::make_shared<GameMap const>(std::move(map));
}

PlayerState agentAt(std::uint64_t id, suit::SuitType suit, double x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position = Vec3Point<ExactLength>{std::llround(x_mm) * mm, 0 * mm, 0 * mm};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    for (InventorySlot const s : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                  InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        p.spawn.loadout.weapons[static_cast<std::size_t>(s)] = weapon::WeaponType::k_none;
    }
    return p;
}

// The ego (0): a heavy with a mortar drawn on its large carrier, its warm laser on the floor
// 30 m ahead, standing at `x_mm`; agent 1 (team 2) launched upward 5 m to its side, lasering.
WorldState worldAt(TickPoint tick, double x_mm) {
    PlayerState heavy = agentAt(0, suit::SuitType::k_heavy, x_mm);
    auto const w4 = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    heavy.spawn.loadout.weapons[w4] = weapon::WeaponType::k_mortar;
    heavy.live.slots.magazine_rounds[w4] = magazineRounds(weapon::WeaponType::k_mortar);
    heavy.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    heavy.live.look.laser_warmup_ns = k_laser_warmup_ns;
    heavy.live.look.guided = true;
    double const eye_z = eyePoint(heavy).z.numerical_value_in(mm);
    heavy.live.look.view_pitch = pitchToQuantum(-std::atan2(eye_z, 30'000.0));

    PlayerState other = agentAt(1, suit::SuitType::k_light, x_mm);
    other.spawn.team_id = 2;
    other.live.body.position.y = 5'000 * mm;
    other.live.body.prev_position = other.live.body.position;
    other.live.body.grounded = false;
    other.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 10'000 * (mm / s)};
    other.live.look.laser_on = true;
    other.live.look.laser_warmup_ns = k_laser_warmup_ns;

    WorldState world;
    world.tick = tick;
    world.agents = {heavy, other};
    return world;
}

TeamKnowledge trackingOne(TickPoint tick) {
    TeamKnowledge knowledge;
    knowledge.side = KnowledgeSide{0, 0};
    knowledge.updated_at = tick;
    AgentKnowledge entry;
    entry.agent_id = 1;
    entry.gathered = k_info_gathered_max;
    entry.tracked_until = tick + k_laser_track_duration;
    knowledge.agents.push_back(entry);
    return knowledge;
}

profile::ThreadProfileSettings settings() {
    return profile::ThreadProfileSettings{"overlays-test", std::nullopt, 0, std::nullopt};
}

void submit(OverlaysWorker& worker, WorldState const& world,
            std::shared_ptr<GameMap const> const& map, std::optional<TeamKnowledge> knowledge,
            std::optional<std::uint64_t> lasered = std::nullopt) {
    worker.submit(world, map, freeHeading(), true, 0, nullptr, std::move(knowledge), lasered);
}

WorldOverlayParts directParts(WorldState const& world, GameMap const& map,
                              TeamKnowledge const* knowledge,
                              std::optional<std::uint64_t> lasered = std::nullopt,
                              AgentPathCache* paths = nullptr) {
    WorldOverlayInputs in;
    in.world = &world;
    in.map = &map;
    in.constraint = freeHeading();
    in.ego_has_body = true;
    in.ego_id = 0;
    in.knowledge = knowledge;
    in.lasered_agent = lasered;
    return buildWorldOverlayParts(in, paths);
}

void expectTiltsEqual(std::vector<BallisticTilt> const& expected,
                      std::vector<BallisticTilt> const& actual) {
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_EQ(expected[i].agent_id, actual[i].agent_id);
        EXPECT_EQ(expected[i].elevation_rad, actual[i].elevation_rad);
        EXPECT_EQ(expected[i].aim_point_mm.x, actual[i].aim_point_mm.x);
        EXPECT_EQ(expected[i].aim_point_mm.y, actual[i].aim_point_mm.y);
        EXPECT_EQ(expected[i].aim_point_mm.z, actual[i].aim_point_mm.z);
        EXPECT_EQ(expected[i].agent_position_mm.x, actual[i].agent_position_mm.x);
    }
}

// Exact: the worker runs the same pure computation on a copy of the same inputs. (The geometry
// types' defaulted operator== is deleted, Vec3d having none.)
bool same(Vec3d const& a, Vec3d const& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

void expectBeamsEqual(std::vector<OverlayBeamGeometry> const& expected,
                      std::vector<OverlayBeamGeometry> const& actual) {
    ASSERT_EQ(expected.size(), actual.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        EXPECT_TRUE(same(expected[i].start_mm, actual[i].start_mm)) << i;
        EXPECT_TRUE(same(expected[i].end_mm, actual[i].end_mm)) << i;
        EXPECT_EQ(expected[i].owner_id, actual[i].owner_id);
        EXPECT_EQ(expected[i].team_id, actual[i].team_id);
    }
}

void expectTubeEqual(OverlayTubeGeometry const& expected, OverlayTubeGeometry const& actual) {
    EXPECT_EQ(expected.agent_id, actual.agent_id);
    EXPECT_EQ(expected.team_id, actual.team_id);
    EXPECT_EQ(expected.radius_mm, actual.radius_mm);
    ASSERT_EQ(expected.centers_mm.size(), actual.centers_mm.size());
    for (std::size_t i = 0; i < expected.centers_mm.size(); ++i) {
        EXPECT_TRUE(same(expected.centers_mm[i], actual.centers_mm[i])) << i;
    }
}

void expectPartsEqual(WorldOverlayParts const& expected, WorldOverlayParts const& actual) {
    EXPECT_EQ(expected.tick, actual.tick);
    expectBeamsEqual(expected.agent_beams, actual.agent_beams);
    expectBeamsEqual(expected.turret_beams, actual.turret_beams);
    ASSERT_EQ(expected.tracked_tubes.size(), actual.tracked_tubes.size());
    for (std::size_t i = 0; i < expected.tracked_tubes.size(); ++i) {
        expectTubeEqual(expected.tracked_tubes[i], actual.tracked_tubes[i]);
    }
    ASSERT_EQ(expected.lasered_tube.has_value(), actual.lasered_tube.has_value());
    if (expected.lasered_tube) expectTubeEqual(*expected.lasered_tube, *actual.lasered_tube);
    expectTiltsEqual(expected.tilts, actual.tilts);
}

}  // namespace

TEST(OverlaysWorkerTest, FreshItHoldsNothingAndWantsAJob) {
    OverlaysWorker worker(settings());
    EXPECT_EQ(worker.held(), nullptr);
    EXPECT_TRUE(worker.wants(k_t0));
    EXPECT_EQ(worker.jobs(), 0u);
    EXPECT_EQ(worker.liveProfile(), nullptr);
    worker.collect();
    EXPECT_EQ(worker.held(), nullptr);
}

TEST(OverlaysWorkerTest, WantsStaysFalseFromSubmitUntilTheJobIsCollected) {
    std::shared_ptr<GameMap const> const map = wideFlatMap();
    OverlaysWorker worker(settings());
    submit(worker, worldAt(k_t0, 0.0), map, std::nullopt);
    EXPECT_FALSE(worker.wants(k_t0));
    EXPECT_FALSE(worker.wants(tickAt(1)));
    worker.waitIdle();
    EXPECT_FALSE(worker.wants(tickAt(1))) << "finished but not collected";
    worker.collect();
    ASSERT_NE(worker.held(), nullptr);
    EXPECT_EQ(worker.held()->tick, k_t0);
    EXPECT_FALSE(worker.wants(k_t0)) << "the held tick";
    EXPECT_TRUE(worker.wants(tickAt(1))) << "another tick";
    EXPECT_EQ(worker.jobs(), 1u);
    EXPECT_NE(worker.liveProfile(), nullptr);
}

TEST(OverlaysWorkerTest, CollectedPartsEqualTheSynchronousCallsOverASequence) {
    std::shared_ptr<GameMap const> const map = wideFlatMap();
    OverlaysWorker worker(settings());
    BallisticTiltCache direct;
    AgentPathCache paths;
    bool any_tilt = false;
    bool any_tube = false;
    double x_mm = 0.0;
    for (int i = 0; i < 8; ++i) {
        SCOPED_TRACE(i);
        x_mm += (i % 2 == 0) ? 5.0 : 400.0;  // within and beyond the tilt reuse tolerances
        WorldState const world = worldAt(tickAt(i), x_mm);
        TeamKnowledge const knowledge = trackingOne(world.tick);
        std::optional<std::uint64_t> const lasered =
            (i % 3 == 0) ? std::optional<std::uint64_t>{1} : std::nullopt;
        ASSERT_TRUE(worker.wants(world.tick));
        submit(worker, world, map, knowledge, lasered);
        WorldOverlayParts expected = directParts(world, *map, &knowledge, lasered, &paths);
        expected.tilts = direct.update(world.tick, world.agents, *map, freeHeading());
        worker.waitIdle();
        worker.collect();
        ASSERT_NE(worker.held(), nullptr);
        expectPartsEqual(expected, *worker.held());
        any_tilt = any_tilt || !expected.tilts.empty();
        any_tube = any_tube || !expected.tracked_tubes.empty();
    }
    EXPECT_TRUE(any_tilt) << "the comparison covered tilts";
    EXPECT_TRUE(any_tube) << "the comparison covered tracked tubes";
    EXPECT_EQ(worker.jobs(), 8u);
}

TEST(OverlaysWorkerTest, AResetDropsHeldPartsAndNeverCollectsTheOlderEpoch) {
    std::shared_ptr<GameMap const> const map = wideFlatMap();
    OverlaysWorker worker(settings());
    submit(worker, worldAt(k_t0, 0.0), map, std::nullopt);
    worker.waitIdle();
    worker.collect();
    ASSERT_NE(worker.held(), nullptr);

    submit(worker, worldAt(tickAt(1), 0.0), map, std::nullopt);
    worker.reset();
    EXPECT_EQ(worker.held(), nullptr);
    EXPECT_TRUE(worker.wants(tickAt(1)));
    worker.waitIdle();
    worker.collect();
    EXPECT_EQ(worker.held(), nullptr) << "the job of the older epoch is never picked up";
    EXPECT_GE(worker.jobs(), 1u) << "reset keeps the count";
}

TEST(OverlaysWorkerTest, TheFirstJobAfterAResetMatchesAFreshTiltCache) {
    std::shared_ptr<GameMap const> const map = wideFlatMap();
    OverlaysWorker worker(settings());
    submit(worker, worldAt(k_t0, 0.0), map, std::nullopt);
    worker.waitIdle();
    worker.collect();
    ASSERT_NE(worker.held(), nullptr);
    ASSERT_FALSE(worker.held()->tilts.empty());
    worker.reset();

    // A small move: a kept cache could reuse the earlier solve; a fresh one solves anew.
    WorldState const later = worldAt(tickAt(1), 5.0);
    submit(worker, later, map, std::nullopt);
    worker.waitIdle();
    worker.collect();
    ASSERT_NE(worker.held(), nullptr);
    BallisticTiltCache fresh;
    expectTiltsEqual(fresh.update(later.tick, later.agents, *map, freeHeading()),
                     worker.held()->tilts);
}

TEST(OverlaysWorkerTest, TheFirstJobAfterAResetMatchesAFreshPathCache) {
    std::shared_ptr<GameMap const> const map = wideFlatMap();
    OverlaysWorker worker(settings());
    TeamKnowledge const k0 = trackingOne(k_t0);
    submit(worker, worldAt(k_t0, 0.0), map, k0, std::uint64_t{1});
    worker.waitIdle();
    worker.collect();
    ASSERT_NE(worker.held(), nullptr);
    worker.reset();

    // One tick later: a kept path cache would reuse the earlier paths; a fresh one predicts anew.
    WorldState const later = worldAt(tickAt(1), 5.0);
    TeamKnowledge const k1 = trackingOne(later.tick);
    submit(worker, later, map, k1, std::uint64_t{1});
    worker.waitIdle();
    worker.collect();
    ASSERT_NE(worker.held(), nullptr);
    AgentPathCache fresh;
    WorldOverlayParts expected = directParts(later, *map, &k1, std::uint64_t{1}, &fresh);
    BallisticTiltCache tilts;
    expected.tilts = tilts.update(later.tick, later.agents, *map, freeHeading());
    ASSERT_TRUE(expected.lasered_tube.has_value()) << "the comparison covers a path";
    expectPartsEqual(expected, *worker.held());
}

TEST(OverlaysWorkerTest, EachJobIsOneProfiledFrameOfPartsThenTilts) {
    std::shared_ptr<GameMap const> const map = wideFlatMap();
    OverlaysWorker worker(settings());
    for (int i = 0; i < 3; ++i) {
        submit(worker, worldAt(tickAt(i), 0.0), map, std::nullopt);
        worker.waitIdle();
        worker.collect();
    }
    profile::ThreadCapture const capture = worker.capture();
    EXPECT_EQ(capture.thread_name, settings().thread_name);
    EXPECT_EQ(worker.jobs(), 3u);
    EXPECT_EQ(capture.frames.size(), worker.jobs());
    for (profile::FrameRecord const& frame : capture.frames) {
        std::vector<std::string_view> depth_zero;
        for (profile::ScopeEvent const& scope : frame.scopes) {
            if (scope.depth == 0) depth_zero.push_back(scope.name);
        }
        EXPECT_EQ(depth_zero, (std::vector<std::string_view>{"overlays.parts", "overlays.tilts"}));
    }
}

}  // namespace unbound::app
