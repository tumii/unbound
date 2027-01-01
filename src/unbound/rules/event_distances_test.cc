/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/event_distances.hpp"

#include <cstdint>
#include <limits>
#include <vector>

#include "gtest/gtest.h"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// foldEventOrigins over hand-built worlds and event lists: every case is one or more folds in
// tick order, asserting only the returned distances (3D, rounded to the nearest mm); what the
// memory keeps or forgets is read from the distances of a later fold.
namespace unbound {
namespace {

Vec3Point<ExactLength> at(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

PlayerState body(std::uint64_t id, Vec3Point<ExactLength> position) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position = position;
    return p;
}

ProjectileState round(std::uint64_t id) {
    ProjectileState r;
    r.spawn.id = id;
    return r;
}

FlagState flag(std::uint8_t team, Vec3Point<ExactLength> stand, Vec3Point<ExactLength> position) {
    FlagState f;
    f.spawn.team_id = team;
    f.spawn.stand = stand;
    f.live.phase = FlagPhase::k_dropped;
    f.live.position = position;
    return f;
}

WorldState world(std::vector<PlayerState> agents = {}, std::vector<ProjectileState> rounds = {},
                 std::vector<FlagState> flags = {}) {
    WorldState w;
    w.agents = std::move(agents);
    w.projectiles = std::move(rounds);
    w.flags = std::move(flags);
    return w;
}

FireEvent fire(std::uint64_t projectile_id, Vec3Point<ExactLength> muzzle) {
    FireEvent e;
    e.owner = 1;
    e.projectile_id = projectile_id;
    e.position = muzzle;
    return e;
}

DamageEvent hit(std::uint64_t target, std::uint64_t projectile_id, Vec3Point<ExactLength> where,
                std::int32_t amount = 40) {
    DamageEvent e;
    e.source_owner = 1;
    e.target_agent = target;
    e.amount = amount;
    e.position = where;
    e.projectile_id = projectile_id;
    return e;
}

DeathEvent death(std::uint64_t victim, bool midair = true) {
    return DeathEvent{
        .killer = 1, .victim = victim, .cause = DamageSource::k_projectile, .midair = midair};
}

FlagEvent flagEvent(FlagEventKind kind, std::uint64_t agent, std::uint8_t team,
                    FlagEventOrigin origin = FlagEventOrigin::k_none) {
    return FlagEvent{.kind = kind, .agent = agent, .flag_team = team, .origin = origin};
}

WorldStepEvents flags(std::vector<FlagEvent> list) {
    WorldStepEvents e;
    e.flags = std::move(list);
    return e;
}

// ---- rounds ----

TEST(FoldEventOriginsTest, ARoundFiredAndKillingInTheSameStepMeasuresMuzzleToHit) {
    EventOrigins o;
    WorldStepEvents e;
    e.fires = {fire(7, at(0, 0, 0))};
    e.damage = {hit(2, 7, at(3000, 4000, 0))};
    e.deaths = {death(2)};
    StepDistances const d = foldEventOrigins(o, world(), world(), e);
    ASSERT_EQ(d.death_mm.size(), 1u);
    EXPECT_EQ(d.death_mm[0], 5000);
}

TEST(FoldEventOriginsTest, ARoundKillingStepsLaterMeasuresFromItsMuzzle) {
    EventOrigins o;
    WorldStepEvents fired;
    fired.fires = {fire(7, at(100, 0, 0))};
    (void)foldEventOrigins(o, world(), world({}, {round(7)}), fired);
    (void)foldEventOrigins(o, world({}, {round(7)}), world({}, {round(7)}), WorldStepEvents{});
    WorldStepEvents kill;
    kill.damage = {hit(2, 7, at(100, 0, 1200))};
    kill.deaths = {death(2)};
    StepDistances const d = foldEventOrigins(o, world({}, {round(7)}), world(), kill);
    ASSERT_EQ(d.death_mm.size(), 1u);
    EXPECT_EQ(d.death_mm[0], 1200) << "a round keeps its muzzle through the step it ends in";
}

TEST(FoldEventOriginsTest, ARoundThatLeftTheWorldForgetsItsMuzzle) {
    EventOrigins o;
    WorldStepEvents fired;
    fired.fires = {fire(7, at(0, 0, 0))};
    (void)foldEventOrigins(o, world(), world({}, {round(7)}), fired);
    WorldStepEvents kill;
    kill.damage = {hit(2, 7, at(0, 0, 1200))};
    kill.deaths = {death(2)};
    StepDistances const d = foldEventOrigins(o, world(), world(), kill);
    ASSERT_EQ(d.death_mm.size(), 1u);
    EXPECT_EQ(d.death_mm[0], 0);
}

TEST(FoldEventOriginsTest, AHitWithoutARoundGivesZero) {
    EventOrigins o;
    WorldStepEvents e;
    e.fires = {fire(7, at(0, 0, 0))};
    e.damage = {hit(2, 0, at(0, 0, 900))};  // melee or collision: projectile_id 0
    e.deaths = {death(2)};
    StepDistances const d = foldEventOrigins(o, world(), world(), e);
    ASSERT_EQ(d.death_mm.size(), 1u);
    EXPECT_EQ(d.death_mm[0], 0);
}

TEST(FoldEventOriginsTest, AnUnknownRoundGivesZero) {
    EventOrigins o;
    WorldStepEvents e;
    e.damage = {hit(2, 9, at(0, 0, 900))};
    e.deaths = {death(2)};
    StepDistances const d = foldEventOrigins(o, world(), world(), e);
    ASSERT_EQ(d.death_mm.size(), 1u);
    EXPECT_EQ(d.death_mm[0], 0);
}

TEST(FoldEventOriginsTest, AGroundedDeathGivesZero) {
    EventOrigins o;
    WorldStepEvents e;
    e.fires = {fire(7, at(0, 0, 0))};
    e.damage = {hit(2, 7, at(0, 0, 900))};
    e.deaths = {death(2, false)};
    StepDistances const d = foldEventOrigins(o, world(), world(), e);
    ASSERT_EQ(d.death_mm.size(), 1u);
    EXPECT_EQ(d.death_mm[0], 0);
}

TEST(FoldEventOriginsTest, TwoDeathsInOneStepEachMeasureTheirOwnRound) {
    EventOrigins o;
    WorldStepEvents e;
    e.fires = {fire(7, at(0, 0, 0)), fire(8, at(0, 0, 0))};
    e.damage = {hit(2, 7, at(0, 1000, 0)), hit(3, 8, at(0, 0, 2000))};
    e.deaths = {death(3), death(2)};
    StepDistances const d = foldEventOrigins(o, world(), world(), e);
    ASSERT_EQ(d.death_mm.size(), 2u);
    EXPECT_EQ(d.death_mm[0], 2000);
    EXPECT_EQ(d.death_mm[1], 1000);
}

TEST(FoldEventOriginsTest, AZeroAmountLaterHitDoesNotWinAttribution) {
    EventOrigins o;
    WorldStepEvents e;
    e.fires = {fire(7, at(0, 0, 0)), fire(8, at(0, 0, 0))};
    e.damage = {hit(2, 7, at(0, 1000, 0)), hit(2, 8, at(0, 3000, 0), 0)};
    e.deaths = {death(2)};
    StepDistances const d = foldEventOrigins(o, world(), world(), e);
    ASSERT_EQ(d.death_mm.size(), 1u);
    EXPECT_EQ(d.death_mm[0], 1000);
}

TEST(FoldEventOriginsTest, TheLastPositiveHitWinsAttribution) {
    EventOrigins o;
    WorldStepEvents e;
    e.fires = {fire(7, at(0, 0, 0)), fire(8, at(0, 0, 0))};
    e.damage = {hit(2, 7, at(0, 1000, 0)), hit(2, 8, at(0, 3000, 0))};
    e.deaths = {death(2)};
    StepDistances const d = foldEventOrigins(o, world(), world(), e);
    ASSERT_EQ(d.death_mm.size(), 1u);
    EXPECT_EQ(d.death_mm[0], 3000);
}

// ---- rounding and clamping ----

TEST(FoldEventOriginsTest, DistancesRoundToTheNearestMillimetre) {
    auto measure = [](Vec3Point<ExactLength> to) {
        EventOrigins o;
        WorldStepEvents e;
        e.fires = {fire(7, at(0, 0, 0))};
        e.damage = {hit(2, 7, to)};
        e.deaths = {death(2)};
        return foldEventOrigins(o, world(), world(), e).death_mm.at(0);
    };
    EXPECT_EQ(measure(at(1, 1, 0)), 1);  // 1.414
    EXPECT_EQ(measure(at(1, 1, 1)), 2);  // 1.732
}

TEST(FoldEventOriginsTest, AFarDistanceClampsToInt32Max) {
    EventOrigins o;
    WorldStepEvents e;
    e.fires = {fire(7, at(-3'000'000'000, 0, 0))};
    e.damage = {hit(2, 7, at(3'000'000'000, 0, 0))};
    e.deaths = {death(2)};
    StepDistances const d = foldEventOrigins(o, world(), world(), e);
    ASSERT_EQ(d.death_mm.size(), 1u);
    EXPECT_EQ(d.death_mm[0], std::numeric_limits<std::int32_t>::max());
}

// ---- flags ----

constexpr std::uint8_t k_team = 2;

TEST(FoldEventOriginsTest, AThrowCaughtInTheAirLaterMeasuresThrowerToCatcher) {
    EventOrigins o;
    WorldState const thrower_there = world({body(1, at(0, 0, 0)), body(3, at(0, 9000, 0))});
    StepDistances const thrown = foldEventOrigins(
        o, thrower_there, thrower_there, flags({flagEvent(FlagEventKind::k_thrown, 1, k_team)}));
    ASSERT_EQ(thrown.flag_mm.size(), 1u);
    EXPECT_EQ(thrown.flag_mm[0], 0);
    WorldState const before = world({body(1, at(0, 0, 0)), body(3, at(0, 9000, 0))});
    WorldState const after = world({body(1, at(0, 0, 0)), body(3, at(0, 6000, 8000))});
    StepDistances const caught = foldEventOrigins(
        o, before, after,
        flags({flagEvent(FlagEventKind::k_grabbed, 3, k_team, FlagEventOrigin::k_air)}));
    ASSERT_EQ(caught.flag_mm.size(), 1u);
    EXPECT_EQ(caught.flag_mm[0], 10000) << "the catcher's position is read from `after`";
}

TEST(FoldEventOriginsTest, AGroundPickUpGivesZeroAndClearsTheThrow) {
    EventOrigins o;
    WorldState const w = world({body(1, at(0, 0, 0)), body(3, at(0, 5000, 0))});
    (void)foldEventOrigins(o, w, w, flags({flagEvent(FlagEventKind::k_thrown, 1, k_team)}));
    StepDistances const picked = foldEventOrigins(
        o, w, w,
        flags({flagEvent(FlagEventKind::k_grabbed, 3, k_team, FlagEventOrigin::k_ground)}));
    ASSERT_EQ(picked.flag_mm.size(), 1u);
    EXPECT_EQ(picked.flag_mm[0], 0);
    StepDistances const caught = foldEventOrigins(
        o, w, w, flags({flagEvent(FlagEventKind::k_grabbed, 3, k_team, FlagEventOrigin::k_air)}));
    EXPECT_EQ(caught.flag_mm.at(0), 0) << "the pick-up cleared the remembered throw";
}

TEST(FoldEventOriginsTest, ATouchReturnAfterAThrowMeasuresFlagToStandAndClearsTheThrow) {
    EventOrigins o;
    WorldState const w = world({body(1, at(0, 0, 0)), body(3, at(0, 5000, 0))}, {},
                               {flag(k_team, at(0, 0, 0), at(3000, 0, 4000))});
    (void)foldEventOrigins(o, w, w, flags({flagEvent(FlagEventKind::k_thrown, 1, k_team)}));
    StepDistances const returned = foldEventOrigins(
        o, w, w,
        flags({flagEvent(FlagEventKind::k_returned, 3, k_team, FlagEventOrigin::k_ground)}));
    EXPECT_EQ(returned.flag_mm.at(0), 5000);
    StepDistances const caught = foldEventOrigins(
        o, w, w, flags({flagEvent(FlagEventKind::k_grabbed, 3, k_team, FlagEventOrigin::k_air)}));
    EXPECT_EQ(caught.flag_mm.at(0), 0) << "the return cleared the remembered throw";
}

TEST(FoldEventOriginsTest, AnInterceptionMeasuresFlagToStand) {
    EventOrigins o;
    WorldState const before =
        world({body(3, at(0, 0, 0))}, {}, {flag(k_team, at(100, 0, 0), at(100, 0, 2500))});
    WorldState const after =
        world({body(3, at(0, 0, 0))}, {}, {flag(k_team, at(100, 0, 0), at(100, 0, 0))});
    StepDistances const d = foldEventOrigins(
        o, before, after,
        flags({flagEvent(FlagEventKind::k_returned, 3, k_team, FlagEventOrigin::k_air)}));
    EXPECT_EQ(d.flag_mm.at(0), 2500) << "the flag's place is read from `before`";
}

TEST(FoldEventOriginsTest, AReturnWithoutThatFlagInBeforeGivesZero) {
    EventOrigins o;
    WorldState const w = world({body(3, at(0, 0, 0))});
    StepDistances const d = foldEventOrigins(
        o, w, w,
        flags({flagEvent(FlagEventKind::k_returned, 3, k_team, FlagEventOrigin::k_ground)}));
    EXPECT_EQ(d.flag_mm.at(0), 0);
}

TEST(FoldEventOriginsTest, ATimerReturnGivesZero) {
    EventOrigins o;
    WorldState const w = world({}, {}, {flag(k_team, at(0, 0, 0), at(3000, 0, 4000))});
    StepDistances const d = foldEventOrigins(
        o, w, w,
        flags({flagEvent(FlagEventKind::k_returned, 0, k_team, FlagEventOrigin::k_timer)}));
    EXPECT_EQ(d.flag_mm.at(0), 0);
}

TEST(FoldEventOriginsTest, ADropThenAnAirCatchGivesZero) {
    EventOrigins o;
    WorldState const w = world({body(1, at(0, 0, 0)), body(3, at(0, 5000, 0))});
    StepDistances const d = foldEventOrigins(
        o, w, w,
        flags({flagEvent(FlagEventKind::k_dropped, 1, k_team),
               flagEvent(FlagEventKind::k_grabbed, 3, k_team, FlagEventOrigin::k_air)}));
    ASSERT_EQ(d.flag_mm.size(), 2u);
    EXPECT_EQ(d.flag_mm[0], 0);
    EXPECT_EQ(d.flag_mm[1], 0);
}

TEST(FoldEventOriginsTest, AThrowThenADropForgetsTheThrow) {
    EventOrigins o;
    WorldState const w = world({body(1, at(0, 0, 0)), body(3, at(0, 5000, 0))});
    (void)foldEventOrigins(o, w, w, flags({flagEvent(FlagEventKind::k_thrown, 1, k_team)}));
    StepDistances const d = foldEventOrigins(
        o, w, w,
        flags({flagEvent(FlagEventKind::k_dropped, 3, k_team),
               flagEvent(FlagEventKind::k_grabbed, 3, k_team, FlagEventOrigin::k_air)}));
    EXPECT_EQ(d.flag_mm.at(1), 0);
}

TEST(FoldEventOriginsTest, ATeamAboveTheMaximumGivesZeroAndChangesNothing) {
    EventOrigins o;
    WorldState const w = world({body(1, at(0, 0, 0)), body(3, at(0, 5000, 0))});
    (void)foldEventOrigins(o, w, w, flags({flagEvent(FlagEventKind::k_thrown, 1, k_team)}));
    std::uint8_t const too_high = k_max_teams + 1;
    WorldState const moved = world({body(1, at(0, 0, 9000)), body(3, at(0, 5000, 0))});
    StepDistances const d = foldEventOrigins(
        o, moved, moved,
        flags({flagEvent(FlagEventKind::k_thrown, 1, too_high),
               flagEvent(FlagEventKind::k_grabbed, 3, too_high, FlagEventOrigin::k_air),
               flagEvent(FlagEventKind::k_dropped, 3, too_high)}));
    ASSERT_EQ(d.flag_mm.size(), 3u);
    EXPECT_EQ(d.flag_mm[0], 0);
    EXPECT_EQ(d.flag_mm[1], 0);
    EXPECT_EQ(d.flag_mm[2], 0);
    // The real team's remembered throw is untouched: its catch still measures from the throw.
    StepDistances const caught = foldEventOrigins(
        o, w, w, flags({flagEvent(FlagEventKind::k_grabbed, 3, k_team, FlagEventOrigin::k_air)}));
    EXPECT_EQ(caught.flag_mm.at(0), 5000);
}

TEST(FoldEventOriginsTest, TwoFlagsThrowsAreKeptApart) {
    EventOrigins o;
    WorldState const throwers = world({body(1, at(0, 0, 0)), body(2, at(0, 0, 1000))});
    (void)foldEventOrigins(o, throwers, throwers,
                           flags({flagEvent(FlagEventKind::k_thrown, 1, 1),
                                  flagEvent(FlagEventKind::k_thrown, 2, 2)}));
    WorldState const catcher = world({body(3, at(0, 0, 4000))});
    StepDistances const d = foldEventOrigins(
        o, catcher, catcher,
        flags({flagEvent(FlagEventKind::k_grabbed, 3, 1, FlagEventOrigin::k_air),
               flagEvent(FlagEventKind::k_grabbed, 3, 2, FlagEventOrigin::k_air)}));
    ASSERT_EQ(d.flag_mm.size(), 2u);
    EXPECT_EQ(d.flag_mm[0], 4000);
    EXPECT_EQ(d.flag_mm[1], 3000);
}

// ---- zone flags ----

constexpr std::uint8_t k_merc_flag = 0;

FlagEvent zoneEvent(FlagEventKind kind, std::uint64_t agent,
                    FlagEventOrigin origin = FlagEventOrigin::k_none) {
    FlagEvent e = flagEvent(kind, agent, k_merc_flag, origin);
    e.zone_index = 0;
    return e;
}

FlagState zoneFlag(Vec3Point<ExactLength> stand, Vec3Point<ExactLength> position) {
    FlagState f = flag(k_merc_flag, stand, position);
    f.spawn.zone_index = 0;
    return f;
}

TEST(FoldEventOriginsTest, AZoneFlagsThrowCatchAndReturnGiveZeroAndKeepARememberedMercThrow) {
    EventOrigins o;
    WorldState const thrown = world({body(1, at(0, 0, 0))});
    (void)foldEventOrigins(o, thrown, thrown,
                           flags({flagEvent(FlagEventKind::k_thrown, 1, k_merc_flag)}));

    // Each in a step of its own, thrown from elsewhere, so a remembered zone throw would show.
    WorldState const w = world({body(2, at(0, 0, 9000)), body(4, at(0, 0, 2000))}, {},
                               {zoneFlag(at(0, 0, 0), at(3000, 0, 4000))});
    for (FlagEvent const& e :
         {zoneEvent(FlagEventKind::k_thrown, 2),
          zoneEvent(FlagEventKind::k_grabbed, 4, FlagEventOrigin::k_air),
          zoneEvent(FlagEventKind::k_returned, 4, FlagEventOrigin::k_ground),
          zoneEvent(FlagEventKind::k_returned, 4, FlagEventOrigin::k_air),
          zoneEvent(FlagEventKind::k_dropped, 4), zoneEvent(FlagEventKind::k_captured, 4)}) {
        StepDistances const d = foldEventOrigins(o, w, w, flags({e}));
        ASSERT_EQ(d.flag_mm.size(), 1u);
        EXPECT_EQ(d.flag_mm[0], 0) << static_cast<int>(e.kind);
    }

    WorldState const caught = world({body(3, at(0, 5000, 0))});
    StepDistances const d = foldEventOrigins(
        o, caught, caught,
        flags({flagEvent(FlagEventKind::k_grabbed, 3, k_merc_flag, FlagEventOrigin::k_air)}));
    EXPECT_EQ(d.flag_mm.at(0), 5000);
}

TEST(FoldEventOriginsTest, AReturnBesideAZoneFlagOfTheSameTeamMeasuresTheFlagWithoutAZone) {
    FlagState const merc = flag(k_merc_flag, at(0, 0, 0), at(3000, 0, 4000));
    FlagState const zone = zoneFlag(at(0, 0, 0), at(0, 0, 700));
    auto const measure = [](std::vector<FlagState> in_world) {
        EventOrigins o;
        WorldState const w = world({body(3, at(0, 0, 0))}, {}, std::move(in_world));
        return foldEventOrigins(o, w, w,
                                flags({flagEvent(FlagEventKind::k_returned, 3, k_merc_flag,
                                                 FlagEventOrigin::k_ground)}))
            .flag_mm.at(0);
    };
    EXPECT_EQ(measure({zone, merc}), 5000);
    EXPECT_EQ(measure({merc, zone}), 5000);
    EXPECT_EQ(measure({zone}), 0) << "no flag of that team without a zone";
}

// ---- alignment ----

TEST(FoldEventOriginsTest, ResultSizesFollowTheEventLists) {
    EventOrigins o;
    WorldStepEvents e;
    e.deaths = {death(2), death(3, false), death(4)};
    e.flags = {flagEvent(FlagEventKind::k_captured, 1, 1),
               flagEvent(FlagEventKind::k_dropped, 1, 2)};
    StepDistances const d = foldEventOrigins(o, world(), world(), e);
    EXPECT_EQ(d.death_mm.size(), e.deaths.size());
    EXPECT_EQ(d.flag_mm.size(), e.flags.size());
    StepDistances const none = foldEventOrigins(o, world(), world(), WorldStepEvents{});
    EXPECT_TRUE(none.death_mm.empty());
    EXPECT_TRUE(none.flag_mm.empty());
}

}  // namespace
}  // namespace unbound
