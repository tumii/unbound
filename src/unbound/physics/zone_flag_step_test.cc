/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/action_gate.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/flag_step.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/agent_fixtures.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Zone flags in physics/flag_step.hpp: who captures, grabs and returns them, whose they become, and
// the zone index on every flag event.
namespace unbound {
namespace {

constexpr NanosecondI64 k_dt = 10'000'000 * ns;  // one 100 Hz tick

// Indices into the flags of zoneMap(): the zone flags come before the team flags, so an owned zone
// flag is always the first flag its owner calls its own.
constexpr std::size_t k_zone_a = 0;
constexpr std::size_t k_zone_b = 1;
constexpr std::size_t k_team1 = 2;
constexpr std::size_t k_team2 = 3;
// The zones the two linked stands name; neither equals its flag's index.
constexpr std::int32_t k_zone_a_index = 2;
constexpr std::int32_t k_zone_b_index = 0;

MapObjective standAt(std::uint8_t team, double x_mm, double y_mm, std::int32_t zone_index) {
    return MapObjective{.kind = ObjectiveKind::k_flag_stand,
                        .team_id = team,
                        .x_mm = x_mm,
                        .y_mm = y_mm,
                        .z_mm = 0.0,
                        .zone_index = zone_index};
}

// A flat floor with two linked team 0 stands, a stand of team 1 and one of team 2, far enough apart
// that nobody touches two flags at once.
GameMap zoneMap() {
    GameMap map = flatFloor();
    map.objectives = {standAt(0, 0.0, -5000.0, k_zone_a_index),
                      standAt(0, 0.0, 5000.0, k_zone_b_index),
                      standAt(1, -6000.0, 0.0, k_objective_unlinked),
                      standAt(2, 6000.0, 0.0, k_objective_unlinked)};
    return map;
}

WorldState zoneWorld() {
    WorldState world;
    world.rules.flag_return_ns = 30'000'000'000 * ns;
    world.flags = initialFlags(zoneMap());
    return world;
}

// A living agent with a grenade arm, its feet at `at`.
PlayerState handAt(std::uint64_t id, std::uint8_t team, Vec3Point<ExactLength> const& at) {
    PlayerState p = freshAgent();
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    p.live.arm.item = ArmItem::k_grenade;
    p.live.body.position = at;
    p.live.body.prev_position = at;
    return p;
}

// Adds to `world` an agent at `at` that carries flag `flag`.
void addCarrier(WorldState* world, std::uint64_t id, std::uint8_t team, std::size_t flag,
                Vec3Point<ExactLength> const& at) {
    PlayerState p = handAt(id, team, at);
    p.live.arm.item = ArmItem::k_flag;
    p.live.arm.items_ready = 1;
    world->agents.push_back(p);
    world->flags[flag].live.phase = FlagPhase::k_carried;
    world->flags[flag].live.holder = id;
    world->flags[flag].live.position = at;
}

// Somewhere no stand of zoneMap() is in reach.
Vec3Point<ExactLength> awayFromEveryStand() {
    return Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
}

void expectSamePoint(Vec3Point<ExactLength> const& expected, Vec3Point<ExactLength> const& actual) {
    EXPECT_QUANTITY_EQ(expected.x, actual.x);
    EXPECT_QUANTITY_EQ(expected.y, actual.y);
    EXPECT_QUANTITY_EQ(expected.z, actual.z);
}

void expectSameFlags(std::vector<FlagState> const& expected, std::vector<FlagState> const& actual) {
    ASSERT_EQ(actual.size(), expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        SCOPED_TRACE(::testing::Message() << "flag " << i);
        EXPECT_EQ(actual[i].spawn.team_id, expected[i].spawn.team_id);
        EXPECT_EQ(actual[i].spawn.zone_index, expected[i].spawn.zone_index);
        expectSamePoint(expected[i].spawn.stand, actual[i].spawn.stand);
        EXPECT_EQ(actual[i].live.phase, expected[i].live.phase);
        EXPECT_EQ(actual[i].live.owner_team, expected[i].live.owner_team);
        EXPECT_EQ(actual[i].live.holder, expected[i].live.holder);
        EXPECT_EQ(actual[i].live.launches, expected[i].live.launches);
        EXPECT_QUANTITY_EQ(expected[i].live.return_remaining_ns,
                           actual[i].live.return_remaining_ns);
        expectSamePoint(expected[i].live.position, actual[i].live.position);
        EXPECT_QUANTITY_EQ(expected[i].live.velocity.x, actual[i].live.velocity.x);
        EXPECT_QUANTITY_EQ(expected[i].live.velocity.y, actual[i].live.velocity.y);
        EXPECT_QUANTITY_EQ(expected[i].live.velocity.z, actual[i].live.velocity.z);
    }
}

WorldStepEvents touch(WorldState* world) {
    WorldStepEvents events;
    resolveFlagTouches(zoneMap(), world, &events);
    return events;
}

void expectTouchDoesNothing(WorldState world) {
    WorldState const before = world;
    WorldStepEvents const events = touch(&world);
    EXPECT_TRUE(events.flags.empty());
    expectSameFlags(before.flags, world.flags);
    ASSERT_EQ(world.agents.size(), before.agents.size());
    for (std::size_t i = 0; i < world.agents.size(); ++i) {
        EXPECT_EQ(world.agents[i].live.arm.item, before.agents[i].live.arm.item) << i;
    }
}

// --- CAPTURE ---

TEST(ZoneFlagCaptureTest, ACarrierAtItsHomeTeamFlagTakesTheZoneForItsTeam) {
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        for (std::size_t const zone : {k_zone_a, k_zone_b}) {
            SCOPED_TRACE(::testing::Message() << "team " << int{team} << " zone flag " << zone);
            WorldState world = zoneWorld();
            addCarrier(&world, 4, team, zone,
                       world.flags[team == 1 ? k_team1 : k_team2].spawn.stand);

            WorldStepEvents const events = touch(&world);

            FlagState const& captured = world.flags[zone];
            EXPECT_EQ(captured.live.phase, FlagPhase::k_home);
            expectSamePoint(captured.spawn.stand, captured.live.position);
            EXPECT_EQ(captured.live.owner_team, team);
            EXPECT_EQ(world.agents[0].live.arm.item, ArmItem::k_grenade) << "the arm is released";
            EXPECT_EQ(world.agents[0].live.arm.items_ready, 0);
            for (std::size_t i = 0; i < world.flags.size(); ++i) {
                if (i != zone) EXPECT_EQ(world.flags[i].live.owner_team, 0) << i;
            }
            ASSERT_EQ(events.flags.size(), 1u);
            EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_captured);
            EXPECT_EQ(events.flags[0].agent, 4u);
            EXPECT_EQ(events.flags[0].flag_team, 0);
            EXPECT_EQ(events.flags[0].agent_team, team);
            EXPECT_EQ(events.flags[0].zone_index,
                      zone == k_zone_a ? k_zone_a_index : k_zone_b_index);
        }
    }
}

TEST(ZoneFlagCaptureTest, NothingIsCapturedWhileTheTeamFlagIsAway) {
    for (FlagPhase const phase : {FlagPhase::k_carried, FlagPhase::k_dropped}) {
        SCOPED_TRACE(static_cast<int>(phase));
        WorldState world = zoneWorld();
        addCarrier(&world, 4, 1, k_zone_a, world.flags[k_team1].spawn.stand);
        if (phase == FlagPhase::k_carried) {
            addCarrier(&world, 9, 2, k_team1, awayFromEveryStand());
        } else {
            world.flags[k_team1].live.phase = phase;
            world.flags[k_team1].live.position = awayFromEveryStand();
        }
        expectTouchDoesNothing(world);
    }
}

TEST(ZoneFlagCaptureTest, NothingIsCapturedAtTheTeamFlagLyingInTheField) {
    WorldState world = zoneWorld();
    world.flags[k_team1].live.phase = FlagPhase::k_dropped;
    world.flags[k_team1].live.position = awayFromEveryStand();
    addCarrier(&world, 4, 1, k_zone_a, awayFromEveryStand());
    expectTouchDoesNothing(world);
}

TEST(ZoneFlagCaptureTest, TheStandOfAnOwnedZoneFlagCapturesNothing) {
    for (std::size_t const carried : {k_zone_b, k_team2}) {
        SCOPED_TRACE(::testing::Message() << "carried flag " << carried);
        WorldState world = zoneWorld();
        world.flags[k_zone_a].live.owner_team = 1;
        addCarrier(&world, 4, 1, carried, world.flags[k_zone_a].spawn.stand);
        expectTouchDoesNothing(world);
    }
}

// The team flag decides, also when an owned zone flag comes before it among the flags.
TEST(ZoneFlagCaptureTest, AnOwnedZoneFlagThatIsAwayDoesNotBlockACaptureAtTheTeamFlag) {
    WorldState world = zoneWorld();
    world.flags[k_zone_a].live.owner_team = 1;
    addCarrier(&world, 4, 1, k_zone_b, world.flags[k_team1].spawn.stand);
    addCarrier(&world, 9, 2, k_zone_a, awayFromEveryStand());

    WorldStepEvents const events = touch(&world);

    EXPECT_EQ(world.flags[k_zone_b].live.phase, FlagPhase::k_home);
    EXPECT_EQ(world.flags[k_zone_b].live.owner_team, 1);
    EXPECT_EQ(world.flags[k_zone_a].live.phase, FlagPhase::k_carried);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].zone_index, k_zone_b_index);
}

TEST(ZoneFlagCaptureTest, CapturingTheEnemyTeamFlagChangesNoOwner) {
    WorldState world = zoneWorld();
    world.flags[k_zone_b].live.owner_team = 2;
    addCarrier(&world, 4, 1, k_team2, world.flags[k_team1].spawn.stand);

    WorldStepEvents const events = touch(&world);

    EXPECT_EQ(world.flags[k_team2].live.phase, FlagPhase::k_home);
    EXPECT_EQ(world.flags[k_team1].live.owner_team, 0);
    EXPECT_EQ(world.flags[k_team2].live.owner_team, 0);
    EXPECT_EQ(world.flags[k_zone_a].live.owner_team, 0);
    EXPECT_EQ(world.flags[k_zone_b].live.owner_team, 2);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_captured);
    EXPECT_EQ(events.flags[0].flag_team, 2);
    EXPECT_EQ(events.flags[0].agent_team, 1);
    EXPECT_EQ(events.flags[0].zone_index, k_flag_no_zone);
}

TEST(ZoneFlagCaptureTest, AnUnlinkedTeamZeroFlagIsCapturedWithoutGettingAnOwner) {
    WorldState world = zoneWorld();
    world.flags[k_zone_a].spawn.zone_index = k_flag_no_zone;
    addCarrier(&world, 4, 1, k_zone_a, world.flags[k_team1].spawn.stand);

    WorldStepEvents const events = touch(&world);

    EXPECT_EQ(world.flags[k_zone_a].live.phase, FlagPhase::k_home);
    EXPECT_EQ(world.flags[k_zone_a].live.owner_team, 0);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_captured);
    EXPECT_EQ(events.flags[0].zone_index, k_flag_no_zone);
}

TEST(ZoneFlagCaptureTest, ATeamZeroCarrierCapturesAtNoStand) {
    for (std::size_t const stand : {k_zone_b, k_team1, k_team2}) {
        SCOPED_TRACE(::testing::Message() << "stand " << stand);
        WorldState world = zoneWorld();
        addCarrier(&world, 4, 0, k_zone_a, world.flags[stand].spawn.stand);
        expectTouchDoesNothing(world);
    }
}

// --- GRAB and RETURN ---

TEST(ZoneFlagTouchTest, TheOwnerLeavesItsZoneFlagOnTheStand) {
    WorldState world = zoneWorld();
    world.flags[k_zone_a].live.owner_team = 1;
    world.agents = {handAt(4, 1, world.flags[k_zone_a].spawn.stand)};
    expectTouchDoesNothing(world);
}

TEST(ZoneFlagTouchTest, TheOwnerReturnsItsDroppedZoneFlagAndKeepsIt) {
    WorldState world = zoneWorld();
    FlagState& flag = world.flags[k_zone_a];
    flag.live.owner_team = 1;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = awayFromEveryStand();
    world.agents = {handAt(4, 1, awayFromEveryStand())};

    WorldStepEvents const events = touch(&world);

    EXPECT_EQ(flag.live.phase, FlagPhase::k_home);
    expectSamePoint(flag.spawn.stand, flag.live.position);
    EXPECT_EQ(flag.live.owner_team, 1);
    EXPECT_EQ(world.agents[0].live.arm.item, ArmItem::k_grenade);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned);
    EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_ground);
    EXPECT_EQ(events.flags[0].zone_index, k_zone_a_index);
}

// Zone flag A, owned by `owner`, launched by an agent that is not in the world.
WorldState flyingZoneFlag(std::uint8_t owner) {
    WorldState world = zoneWorld();
    world.flags[k_zone_a].live.owner_team = owner;
    launchFlagProjectile(&world, k_zone_a, awayFromEveryStand(),
                         Vec3<ExactSpeed>{3000 * (mm / s), 0 * (mm / s), 0 * (mm / s)}, 99);
    return world;
}

TEST(ZoneFlagTouchTest, TheOwnerInterceptsItsFlyingZoneFlagHomeAndKeepsIt) {
    WorldState world = flyingZoneFlag(1);
    ASSERT_EQ(world.flags[k_zone_a].live.owner_team, 1) << "a launch keeps the owner";
    world.agents = {handAt(4, 1, awayFromEveryStand())};

    WorldStepEvents const events = touch(&world);

    EXPECT_EQ(world.flags[k_zone_a].live.phase, FlagPhase::k_home);
    EXPECT_EQ(world.flags[k_zone_a].live.owner_team, 1);
    EXPECT_TRUE(world.projectiles.empty());
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_returned);
    EXPECT_EQ(events.flags[0].origin, FlagEventOrigin::k_air);
    EXPECT_EQ(events.flags[0].zone_index, k_zone_a_index);
}

TEST(ZoneFlagTouchTest, EveryOtherTeamCatchesAnOwnedFlyingZoneFlag) {
    for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{2}}) {
        SCOPED_TRACE(int{team});
        WorldState world = flyingZoneFlag(1);
        world.agents = {handAt(4, team, awayFromEveryStand())};

        WorldStepEvents const events = touch(&world);

        EXPECT_EQ(world.flags[k_zone_a].live.phase, FlagPhase::k_carried);
        EXPECT_EQ(world.flags[k_zone_a].live.owner_team, 1);
        ASSERT_EQ(events.flags.size(), 1u);
        EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed);
        EXPECT_EQ(events.flags[0].zone_index, k_zone_a_index);
    }
}

TEST(ZoneFlagTouchTest, AnEnemyGrabsAnOwnedZoneFlagAndItsCaptureChangesTheOwner) {
    WorldState world = zoneWorld();
    world.flags[k_zone_a].live.owner_team = 1;
    world.agents = {handAt(4, 2, world.flags[k_zone_a].spawn.stand)};

    WorldStepEvents const grab = touch(&world);

    ASSERT_EQ(world.flags[k_zone_a].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(world.flags[k_zone_a].live.holder, 4u);
    EXPECT_EQ(world.flags[k_zone_a].live.owner_team, 1) << "a grab keeps the owner";
    ASSERT_EQ(grab.flags.size(), 1u);
    EXPECT_EQ(grab.flags[0].kind, FlagEventKind::k_grabbed);
    EXPECT_EQ(grab.flags[0].origin, FlagEventOrigin::k_stand);
    EXPECT_EQ(grab.flags[0].zone_index, k_zone_a_index);

    world.agents[0].live.body.position = world.flags[k_team2].spawn.stand;
    WorldStepEvents const capture = touch(&world);

    EXPECT_EQ(world.flags[k_zone_a].live.phase, FlagPhase::k_home);
    EXPECT_EQ(world.flags[k_zone_a].live.owner_team, 2);
    ASSERT_EQ(capture.flags.size(), 1u);
    EXPECT_EQ(capture.flags[0].kind, FlagEventKind::k_captured);
    EXPECT_EQ(capture.flags[0].agent_team, 2);
}

TEST(ZoneFlagTouchTest, AnUnownedZoneFlagIsGrabbedByEveryTeamAndReturnedByNone) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_dropped}) {
        for (std::uint8_t const team : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}}) {
            SCOPED_TRACE(::testing::Message()
                         << "phase " << static_cast<int>(phase) << " team " << int{team});
            WorldState world = zoneWorld();
            FlagState& flag = world.flags[k_zone_a];
            flag.live.phase = phase;
            if (phase == FlagPhase::k_dropped) flag.live.position = awayFromEveryStand();
            world.agents = {handAt(4, team, flag.live.position)};

            WorldStepEvents const events = touch(&world);

            EXPECT_EQ(flag.live.phase, FlagPhase::k_carried);
            EXPECT_EQ(flag.live.holder, 4u);
            EXPECT_EQ(flag.live.owner_team, 0);
            ASSERT_EQ(events.flags.size(), 1u);
            EXPECT_EQ(events.flags[0].kind, FlagEventKind::k_grabbed);
            EXPECT_EQ(events.flags[0].flag_team, 0);
            EXPECT_EQ(events.flags[0].zone_index, k_zone_a_index);
        }
    }
}

// --- timer return, drops and throws ---

// What a drop, a throw or a timed return of owned zone flag B has to leave and report.
void expectKeptOwnerAndOneEvent(WorldState const& world, WorldStepEvents const& events,
                                FlagPhase phase, FlagEventKind kind) {
    EXPECT_EQ(world.flags[k_zone_b].live.phase, phase);
    EXPECT_EQ(world.flags[k_zone_b].live.owner_team, 1);
    ASSERT_EQ(events.flags.size(), 1u);
    EXPECT_EQ(events.flags[0].kind, kind);
    EXPECT_EQ(events.flags[0].zone_index, k_zone_b_index);
}

// Owned zone flag B carried by agent 4 of the enemy team.
WorldState carriedZoneFlagWorld() {
    WorldState world = zoneWorld();
    world.flags[k_zone_b].live.owner_team = 1;
    addCarrier(&world, 4, 2, k_zone_b, awayFromEveryStand());
    return world;
}

TEST(ZoneFlagAdvanceTest, TheTimerReturnKeepsTheOwnerAndNamesTheZone) {
    WorldState world = zoneWorld();
    FlagState& flag = world.flags[k_zone_b];
    flag.live.owner_team = 1;
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = awayFromEveryStand();
    flag.live.return_remaining_ns = k_dt;

    WorldStepEvents events;
    advanceFlags(&world, zoneMap(), k_dt, &events);

    expectKeptOwnerAndOneEvent(world, events, FlagPhase::k_home, FlagEventKind::k_returned);
    EXPECT_EQ(events.flags.at(0).origin, FlagEventOrigin::k_timer);
}

TEST(ZoneFlagAdvanceTest, ADeadOrMissingCarriersDropKeepsTheOwnerAndNamesTheZone) {
    for (bool const present : {true, false}) {
        SCOPED_TRACE(present);
        WorldState world = carriedZoneFlagWorld();
        world.agents[0].live.vitals.armor = 0;
        if (!present) world.agents.clear();

        WorldStepEvents events;
        advanceFlags(&world, zoneMap(), k_dt, &events);

        expectKeptOwnerAndOneEvent(world, events, FlagPhase::k_flying, FlagEventKind::k_dropped);
    }
}

TEST(ZoneFlagAdvanceTest, AForcedDropKeepsTheOwnerAndNamesTheZone) {
    WorldState world = carriedZoneFlagWorld();
    DamageEvent hit;
    hit.target_agent = 4;
    hit.flag_drop = FlagDropKind::k_in_place;

    WorldStepEvents events;
    applyForcedFlagDrops(&world, world.agents, {hit}, &events);

    expectKeptOwnerAndOneEvent(world, events, FlagPhase::k_flying, FlagEventKind::k_dropped);
}

TEST(ZoneFlagAdvanceTest, AnOverchargedCarriersDropKeepsTheOwnerAndNamesTheZone) {
    WorldState world = carriedZoneFlagWorld();
    world.agents[0].live.vitals.overcharge_remaining_ns = k_overcharge_ns;

    WorldStepEvents events;
    dropFlagsOfOverchargedCarriers(&world, &events);

    expectKeptOwnerAndOneEvent(world, events, FlagPhase::k_flying, FlagEventKind::k_dropped);
}

TEST(ZoneFlagAdvanceTest, AThrowKeepsTheOwnerAndNamesTheZone) {
    WorldState world = carriedZoneFlagWorld();
    Vec3Point<ExactLength> const target{3000 * mm, 0 * mm, 1000 * mm};

    WorldStepEvents events;
    launchFlag(&world, world.agents[0], flagThrowLaunchBasis(world.agents[0], target), &events);

    expectKeptOwnerAndOneEvent(world, events, FlagPhase::k_flying, FlagEventKind::k_thrown);
}

// --- stepWorld ---

// Steps `*world` and a copy that went through a snapshot, expects the same flags of both, and
// returns the step's flag events.
std::vector<FlagEvent> stepBesideADecodedTwin(WorldState* world, WorldInput const& input,
                                              GameMap const& map) {
    WorldState const decoded = deserializeWorldState(
        serializeWorldState(*world, SnapshotSections::k_full | SnapshotSections::k_loadouts));
    expectSameFlags(world->flags, decoded.flags);
    WorldStepEvents events;
    *world = stepWorld(*world, input, map, nullptr, &events);
    expectSameFlags(world->flags, stepWorld(decoded, input, map).flags);
    return events.flags;
}

bool holdsKind(std::vector<FlagEvent> const& events, FlagEventKind kind) {
    for (FlagEvent const& e : events) {
        if (e.kind == kind) return true;
    }
    return false;
}

// Smoke: an agent of team 1 takes the flag of a linked stand, runs it to its own stand a few metres
// away and owns it; an agent of team 2 then runs up and takes it from the stand. Every tick a world
// decoded from a snapshot steps to the same flags.
TEST(StepWorldZoneFlagTest, AZoneFlagIsCapturedThenTakenByTheEnemyAlsoFromEveryDecodedTick) {
    GameMap map = flatFloor();
    map.objectives = {standAt(0, 3000.0, 0.0, 0), standAt(1, 0.0, 0.0, k_objective_unlinked)};
    map.zones.resize(1);
    map.zones[0].kind = MapZoneKind::k_flag;
    WorldState world;
    world.flags = initialFlags(map);
    world.agents = {handAt(1, 1, world.flags[0].spawn.stand),
                    handAt(2, 2, Vec3Point<ExactLength>{7000 * mm, 0 * mm, 0 * mm})};
    PlayerInputState run_left;
    run_left.controls.move_left = true;  // toward -x

    WorldInput first_runs;
    first_runs.agent_inputs = {run_left, PlayerInputState{}};
    bool captured = false;
    for (int t = 0; t < 500 && !captured; ++t) {
        SCOPED_TRACE(::testing::Message() << "capture run, tick " << t);
        captured =
            holdsKind(stepBesideADecodedTwin(&world, first_runs, map), FlagEventKind::k_captured);
        ASSERT_EQ(world.agents.size(), 2u);
        ASSERT_FALSE(HasFailure());
    }
    ASSERT_TRUE(captured) << "the zone flag was never brought home";
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_home);
    EXPECT_EQ(world.flags[0].live.owner_team, 1);

    WorldInput second_runs;
    second_runs.agent_inputs = {PlayerInputState{}, run_left};
    bool taken = false;
    for (int t = 0; t < 500 && !taken; ++t) {
        SCOPED_TRACE(::testing::Message() << "enemy run, tick " << t);
        taken =
            holdsKind(stepBesideADecodedTwin(&world, second_runs, map), FlagEventKind::k_grabbed);
        ASSERT_EQ(world.agents.size(), 2u);
        ASSERT_FALSE(HasFailure());
    }
    ASSERT_TRUE(taken) << "the enemy never took the owned zone flag";
    EXPECT_EQ(world.flags[0].live.phase, FlagPhase::k_carried);
    EXPECT_EQ(world.flags[0].live.holder, 2u);
    EXPECT_EQ(world.flags[0].live.owner_team, 1) << "it stays team 1's until team 2 captures it";
}

}  // namespace
}  // namespace unbound
