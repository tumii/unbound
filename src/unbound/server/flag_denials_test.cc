/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// findFlagDenials over hand-built world steps, from the header's rules. Flags and agents sit on
// whole mm, velocities on whole mm/s; every distance is derived from the header's constants
// (k_flag_denial_radius_mm, k_flag_grab_half_height_mm, k_flag_denial_step,
// k_flag_denial_window), never from a value the implementation happens to produce.
#include "src/unbound/server/flag_denials.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/match_stats.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

std::int64_t mmOf(MilliMeterF64 v) { return std::llround(v.numerical_value_in(mm)); }

std::int64_t radiusMm() { return mmOf(k_flag_denial_radius_mm); }
std::int64_t grabRadiusMm() { return mmOf(k_flag_grab_radius_mm); }
std::int64_t halfHeightMm() { return mmOf(k_flag_grab_half_height_mm); }

// Whole ms of a duration constant.
std::int64_t msOf(NanosecondI64 v) { return v.numerical_value_in(ns) / 1'000'000; }

NanosecondI64 msTime(std::int64_t v) { return v * 1'000'000 * ns; }

Vec3Point<ExactLength> at(std::int64_t x, std::int64_t y, std::int64_t z = 0) {
    return {x * mm, y * mm, z * mm};
}

Vec3<ExactSpeed> speed(std::int64_t vx, std::int64_t vy = 0, std::int64_t vz = 0) {
    return {vx * mm / s, vy * mm / s, vz * mm / s};
}

PlayerState agentAt(std::uint64_t id, std::uint8_t team, Vec3Point<ExactLength> position,
                    Vec3<ExactSpeed> velocity = {}) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.team_id = team;
    p.spawn.suit_type = suit::SuitType::k_light;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.arm.item = ArmItem::k_grenade;
    p.live.body.grounded = true;
    p.live.body.position = position;
    p.live.body.prev_position = position;
    p.live.body.velocity = velocity;
    return p;
}

// One world step: `before` and `after` share agents (candidates are read from `after`) and flags
// until an event helper changes `after`'s flag as the step would have.
struct Step {
    GameMap map = flatFloor();
    WorldState before;
    WorldState after;
    WorldStepEvents events;
    MatchState match;

    Step() {
        before.tick = tickFromNanos(1'000'000'000);
        after.tick = before.tick + 10'000'000 * ns;
    }

    PlayerState& add(PlayerState p) {
        match.teams[p.spawn.agent_id] = p.spawn.team_id;
        before.agents.push_back(p);
        after.agents.push_back(p);
        return after.agents.back();
    }

    std::size_t flag(std::uint8_t team, FlagPhase phase, Vec3Point<ExactLength> position,
                     Vec3<ExactSpeed> velocity = {}) {
        FlagState f;
        f.spawn.team_id = team;
        f.spawn.stand = phase == FlagPhase::k_home ? position : at(-90'000, -90'000);
        f.live.phase = phase;
        f.live.position = position;
        f.live.velocity = velocity;
        before.flags.push_back(f);
        after.flags.push_back(f);
        return before.flags.size() - 1;
    }

    void event(FlagEventKind kind, std::uint64_t agent, std::size_t i, FlagEventOrigin origin) {
        FlagEvent e;
        e.kind = kind;
        e.agent = agent;
        e.flag_team = before.flags[i].spawn.team_id;
        e.agent_team = match.teams[agent];
        e.origin = origin;
        events.flags.push_back(e);
    }

    void grab(std::uint64_t agent, std::size_t i, FlagEventOrigin origin) {
        event(FlagEventKind::k_grabbed, agent, i, origin);
        after.flags[i].live.phase = FlagPhase::k_carried;
        after.flags[i].live.holder = agent;
        after.flags[i].live.velocity = {};
    }

    void returned(std::uint64_t agent, std::size_t i, FlagEventOrigin origin) {
        event(FlagEventKind::k_returned, agent, i, origin);
        after.flags[i].live.phase = FlagPhase::k_home;
        after.flags[i].live.position = after.flags[i].spawn.stand;
        after.flags[i].live.velocity = {};
    }

    [[nodiscard]] std::vector<FlagDenial> run() const {
        return findFlagDenials(map, before, after, events, match);
    }
};

void expectOne(std::vector<FlagDenial> const& got, FlagDenialKind kind, std::uint64_t actor,
               std::uint64_t denied, NanosecondI64 margin) {
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].kind, kind);
    EXPECT_EQ(got[0].actor, actor);
    EXPECT_EQ(got[0].denied, denied);
    EXPECT_QUANTITY_EQ(margin, got[0].margin);
}

// The standard grab: agent 1 (team 2) grabs team 1's dropped flag at the origin; agent 2 (team 1,
// may return its own dropped flag) stands `enemy_x` mm away.
Step droppedGrab(std::int64_t enemy_x, std::int64_t enemy_z = 0) {
    Step st;
    st.add(agentAt(1, 2, at(0, 0)));
    st.add(agentAt(2, 1, at(enemy_x, 0, enemy_z)));
    std::size_t const f = st.flag(1, FlagPhase::k_dropped, at(0, 0));
    st.grab(1, f, FlagEventOrigin::k_ground);
    return st;
}

// The standard return: agent 1 (team 1) returns its own dropped flag at the origin; agent 2
// (team 2, may grab it) stands 1000 mm away.
Step droppedReturn(FlagEventOrigin origin) {
    Step st;
    st.add(agentAt(1, 1, at(0, 0)));
    st.add(agentAt(2, 2, at(1000, 0)));
    std::size_t const f = st.flag(1, FlagPhase::k_dropped, at(0, 0));
    st.returned(1, f, origin);
    return st;
}

// --- kinds ------------------------------------------------------------------------------------

TEST(FindFlagDenialsTest, AGrabIsADenialNamingActorDeniedFlagAndTeam) {
    Step const st = droppedGrab(1000);
    std::vector<FlagDenial> const got = st.run();
    expectOne(got, FlagDenialKind::k_denial, 1, 2, 0 * ns);
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].flag_index, 0u);
    EXPECT_EQ(got[0].flag_team, 1u);
}

TEST(FindFlagDenialsTest, AnAgentReturnOfAnyNonTimerOriginIsAClutchReturn) {
    for (FlagEventOrigin const origin :
         {FlagEventOrigin::k_ground, FlagEventOrigin::k_air, FlagEventOrigin::k_none}) {
        Step const st = droppedReturn(origin);
        expectOne(st.run(), FlagDenialKind::k_clutch_return, 1, 2, 0 * ns);
    }
}

TEST(FindFlagDenialsTest, ATimerReturnGivesNothingEvenWithAnEnemyAtTheFlag) {
    Step const st = droppedReturn(FlagEventOrigin::k_timer);
    EXPECT_TRUE(st.run().empty());
}

TEST(FindFlagDenialsTest, CapturedDroppedAndThrownEventsGiveNothing) {
    for (FlagEventKind const kind :
         {FlagEventKind::k_captured, FlagEventKind::k_dropped, FlagEventKind::k_thrown}) {
        Step st;
        st.add(agentAt(1, 2, at(0, 0)));
        st.add(agentAt(2, 1, at(1000, 0)));
        std::size_t const f = st.flag(1, FlagPhase::k_dropped, at(0, 0));
        st.event(kind, 1, f, FlagEventOrigin::k_none);
        EXPECT_TRUE(st.run().empty()) << static_cast<int>(kind);
    }
}

// --- flag lookup --------------------------------------------------------------------------------

TEST(FindFlagDenialsTest, AnEventOfATeamWithoutAFlagGivesNothing) {
    Step st = droppedGrab(1000);
    st.events.flags[0].flag_team = 3;
    EXPECT_TRUE(st.run().empty());
}

TEST(FindFlagDenialsTest, OfTwoFlagsOfOneTeamTheOneWhoseAfterStateMatchesIsUsed) {
    // Flag 0 lies at the enemy's feet but stays dropped; flag 1 lies far away and is grabbed.
    Step far_grab;
    far_grab.add(agentAt(1, 2, at(40'000, 0)));
    far_grab.add(agentAt(2, 1, at(0, 0)));
    far_grab.flag(1, FlagPhase::k_dropped, at(500, 0));
    std::size_t const far = far_grab.flag(1, FlagPhase::k_dropped, at(40'000, 0));
    far_grab.grab(1, far, FlagEventOrigin::k_ground);
    EXPECT_TRUE(far_grab.run().empty()) << "the near flag was not the one grabbed";

    // The same, with the near flag the grabbed one (index 1).
    Step near_grab;
    near_grab.add(agentAt(1, 2, at(500, 0)));
    near_grab.add(agentAt(2, 1, at(0, 0)));
    near_grab.flag(1, FlagPhase::k_dropped, at(40'000, 0));
    std::size_t const near = near_grab.flag(1, FlagPhase::k_dropped, at(500, 0));
    near_grab.grab(1, near, FlagEventOrigin::k_ground);
    std::vector<FlagDenial> const got = near_grab.run();
    expectOne(got, FlagDenialKind::k_denial, 1, 2, 0 * ns);
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].flag_index, near);
}

// --- candidates ---------------------------------------------------------------------------------

TEST(FindFlagDenialsTest, ATeammateOfTheActorIsNoCandidate) {
    Step st = droppedGrab(1000);
    st.match.teams[2] = 2;
    st.after.agents[1].spawn.team_id = 2;
    EXPECT_TRUE(st.run().empty());
}

TEST(FindFlagDenialsTest, AnEnemyWithoutArmorOrInSpawnHoldOrOverchargedIsNoCandidate) {
    {
        Step st = droppedGrab(1000);
        st.after.agents[1].live.vitals.armor = 0;
        EXPECT_TRUE(st.run().empty()) << "armor 0";
    }
    {
        Step st = droppedGrab(1000);
        st.after.agents[1].live.vitals.spawn_hold_remaining_ns = 10'000'000 * ns;
        EXPECT_TRUE(st.run().empty()) << "spawn hold";
    }
    {
        Step st = droppedGrab(1000);
        st.after.agents[1].live.vitals.overcharge_remaining_ns = 10'000'000 * ns;
        EXPECT_TRUE(st.run().empty()) << "overcharged";
    }
}

TEST(FindFlagDenialsTest, AnEnemyWhoseArmCannotHandleAFlagIsNoCandidate) {
    for (ArmItem const item : {ArmItem::k_weapon, ArmItem::k_grapple, ArmItem::k_flag}) {
        Step st = droppedGrab(1000);
        st.after.agents[1].live.arm.item = item;
        EXPECT_TRUE(st.run().empty()) << static_cast<int>(item);
    }
    for (ArmItem const item :
         {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_marker_turret}) {
        Step st = droppedGrab(1000);
        st.after.agents[1].live.arm.item = item;
        EXPECT_EQ(st.run().size(), 1u) << static_cast<int>(item);
    }
}

TEST(FindFlagDenialsTest, AStandGrabBesideTheDefenderIsNoDenialAndTheSameFlagDroppedIs) {
    Step stand;
    stand.add(agentAt(1, 2, at(0, 0)));
    stand.add(agentAt(2, 1, at(500, 0)));
    std::size_t const f = stand.flag(1, FlagPhase::k_home, at(0, 0));
    stand.grab(1, f, FlagEventOrigin::k_stand);
    EXPECT_TRUE(stand.run().empty());

    Step const dropped = droppedGrab(500);
    expectOne(dropped.run(), FlagDenialKind::k_denial, 1, 2, 0 * ns);
}

TEST(FindFlagDenialsTest, AFlyingFlagQualifiesAnEnemyOfEitherTeam) {
    // Agent 1 (team 3) catches team 1's flag; the enemy is of the flag's team, then of another.
    for (std::uint8_t const enemy_team : {1, 2}) {
        Step st;
        st.add(agentAt(1, 3, at(0, 0)));
        st.add(agentAt(2, enemy_team, at(1000, 0)));
        std::size_t const f = st.flag(1, FlagPhase::k_flying, at(0, 0));
        st.grab(1, f, FlagEventOrigin::k_air);
        expectOne(st.run(), FlagDenialKind::k_denial, 1, 2, 0 * ns);
    }
}

TEST(FindFlagDenialsTest, RabbitAStandGrabOfTheTeamZeroFlagNextToAnotherPlayerIsADenial) {
    Step st;
    st.add(agentAt(1, 0, at(0, 0)));
    st.add(agentAt(2, 0, at(1000, 0)));
    std::size_t const f = st.flag(0, FlagPhase::k_home, at(0, 0));
    st.grab(1, f, FlagEventOrigin::k_stand);
    expectOne(st.run(), FlagDenialKind::k_denial, 1, 2, 0 * ns);
}

TEST(FindFlagDenialsTest, AReturnWithAnApproachingEnemyIsAClutchReturnDenyingIt) {
    // Agent 1 (team 1) returns its own dropped flag; agent 2 (team 2) runs at it and is inside
    // the radius after two coarse steps.
    std::int64_t const v = 4'000;
    std::int64_t const start = radiusMm() + v * 2 * msOf(k_flag_denial_step) / 1000;
    Step st;
    st.add(agentAt(1, 1, at(0, 0)));
    st.add(agentAt(2, 2, at(start, 0), speed(-v)));
    std::size_t const f = st.flag(1, FlagPhase::k_dropped, at(0, 0));
    st.returned(1, f, FlagEventOrigin::k_ground);
    expectOne(st.run(), FlagDenialKind::k_clutch_return, 1, 2, 2 * k_flag_denial_step);
}

// --- boundaries at t = 0 ------------------------------------------------------------------------

TEST(FindFlagDenialsTest, HorizontalBoundaryIsInclusiveAtTheDenialRadius) {
    ASSERT_EQ(static_cast<double>(radiusMm()), k_flag_denial_radius_mm.numerical_value_in(mm))
        << "test setup: the radius is a whole mm";
    expectOne(droppedGrab(radiusMm()).run(), FlagDenialKind::k_denial, 1, 2, 0 * ns);
    EXPECT_TRUE(droppedGrab(radiusMm() + 1).run().empty());
}

TEST(FindFlagDenialsTest, AnEnemyBetweenTheGrabAndTheDenialRadiusIsDeniedAtZero) {
    ASSERT_LT(grabRadiusMm() + 1, radiusMm());
    for (std::int64_t const x :
         {grabRadiusMm() + 1, (grabRadiusMm() + radiusMm()) / 2, radiusMm() - 1}) {
        expectOne(droppedGrab(x).run(), FlagDenialKind::k_denial, 1, 2, 0 * ns);
    }
}

TEST(FindFlagDenialsTest, VerticalBoundaryIsInclusiveAtTheGrabHalfHeight) {
    expectOne(droppedGrab(0, halfHeightMm()).run(), FlagDenialKind::k_denial, 1, 2, 0 * ns);
    EXPECT_TRUE(droppedGrab(0, halfHeightMm() + 1).run().empty());
}

// --- line of sight ------------------------------------------------------------------------------

StructurePrimitive box(double cx, double cy, double half_x, double half_y, double z_bottom,
                       double z_top) {
    StructurePrimitive b;
    b.kind = StructureKind::k_box;
    b.center_x_mm = cx;
    b.center_y_mm = cy;
    b.center_z_mm = (z_bottom + z_top) / 2.0;
    b.half_x_mm = half_x;
    b.half_y_mm = half_y;
    b.half_z_mm = (z_top - z_bottom) / 2.0;
    return b;
}

TEST(FindFlagDenialsTest, ASlabBetweenTheEnemyAndTheFlagRulesTheTouchOutAndWithoutItCounts) {
    // The flag lies on a deck whose top is inside the vertical bound; the enemy stands on the
    // floor below it, inside the denial radius. Light suit's core fits under the deck.
    std::int64_t const deck_top = halfHeightMm() - 100;
    std::int64_t const deck_bottom = deck_top - 1000;
    Step st;
    st.add(agentAt(1, 2, at(0, 0, deck_top)));
    st.add(agentAt(2, 1, at(500, 0)));
    std::size_t const f = st.flag(1, FlagPhase::k_dropped, at(0, 0, deck_top));
    st.grab(1, f, FlagEventOrigin::k_ground);
    expectOne(st.run(), FlagDenialKind::k_denial, 1, 2, 0 * ns);

    st.map.structures.push_back(box(0.0, 0.0, 1500.0, 1500.0, static_cast<double>(deck_bottom),
                                    static_cast<double>(deck_top)));
    EXPECT_TRUE(st.run().empty());
}

TEST(FindFlagDenialsTest, AnEnemyBlockedAtFirstButClearLaterHasTheLaterSampleAsMargin) {
    // A wall across the line from (1400, y) to the pole at the origin: the line crosses the wall's
    // plane at x = 700 at y / 2, so the enemy walking along +y is blocked while y / 2 is inside
    // the wall's half width and clear beyond it, always inside the radius.
    constexpr std::int64_t k_x = 1400;
    constexpr double k_wall_half_y = 275.0;
    std::int64_t const v = 2'000;
    double const pole_top = k_flag_pole_height_mm.numerical_value_in(mm);

    Step st;
    st.add(agentAt(1, 2, at(0, 0)));
    st.add(agentAt(2, 1, at(k_x, 0), speed(0, v)));
    std::size_t const f = st.flag(1, FlagPhase::k_dropped, at(0, 0));
    st.grab(1, f, FlagEventOrigin::k_ground);
    expectOne(st.run(), FlagDenialKind::k_denial, 1, 2, 0 * ns);

    st.map.structures.push_back(box(700.0, 0.0, 50.0, k_wall_half_y, 0.0, pole_top + 2000.0));
    // First coarse sample whose line clears the wall's near face (x = 650) by its half width.
    std::int64_t n = 0;
    while (static_cast<double>(v * n * msOf(k_flag_denial_step) / 1000) * 650.0 / k_x <=
           k_wall_half_y + 1.0)
        ++n;
    ASSERT_GT(n, 0);
    std::int64_t const y_at_n = v * n * msOf(k_flag_denial_step) / 1000;
    ASSERT_LE(k_x * k_x + y_at_n * y_at_n, radiusMm() * radiusMm())
        << "test setup: still inside the radius";
    ASSERT_LT(n * k_flag_denial_step, k_flag_denial_window);
    expectOne(st.run(), FlagDenialKind::k_denial, 1, 2, n * k_flag_denial_step);
}

// --- window and coarse step ---------------------------------------------------------------------

constexpr std::int64_t k_run_speed = 4'000;  // mm/s, a whole m/s

// An enemy at `start` mm on +x running straight at the flag at the origin.
Step runAt(std::int64_t start) {
    Step st;
    st.add(agentAt(1, 2, at(0, 0)));
    st.add(agentAt(2, 1, at(start, 0), speed(-k_run_speed)));
    std::size_t const f = st.flag(1, FlagPhase::k_dropped, at(0, 0));
    st.grab(1, f, FlagEventOrigin::k_ground);
    return st;
}

// Travel of the running enemy in `t_ms` ms, in whole mm.
std::int64_t travel(std::int64_t t_ms) { return k_run_speed * t_ms / 1000; }

TEST(FindFlagDenialsTest, ATouchOnTheLastSampleBeforeTheWindowHasThatSampleAsMargin) {
    std::int64_t const last_ms = msOf(k_flag_denial_window) - msOf(k_flag_denial_step);
    std::int64_t const start = radiusMm() + travel(last_ms) - 1;
    expectOne(runAt(start).run(), FlagDenialKind::k_denial, 1, 2,
              k_flag_denial_window - k_flag_denial_step);
    EXPECT_QUANTITY_EQ(9 * k_flag_denial_step, k_flag_denial_window - k_flag_denial_step);
}

TEST(FindFlagDenialsTest, ATouchFirstPredictedAtTheWindowGivesNothing) {
    std::int64_t const last_ms = msOf(k_flag_denial_window) - msOf(k_flag_denial_step);
    std::int64_t const start = radiusMm() + travel(last_ms) + 1;
    EXPECT_TRUE(runAt(start).run().empty());
}

TEST(FindFlagDenialsTest, ALoneEnemyCrossingBetweenCoarseSamplesGetsTheLaterSampleUnrefined) {
    // Inside the radius after 3.5 coarse steps.
    std::int64_t const step_ms = msOf(k_flag_denial_step);
    std::int64_t const start = radiusMm() + travel(3 * step_ms + step_ms / 2);
    expectOne(runAt(start).run(), FlagDenialKind::k_denial, 1, 2, 4 * k_flag_denial_step);
}

// --- tie refinement -----------------------------------------------------------------------------

// Two enemies running at the flag from +x (id `id_a`) and -x (id `id_b`).
Step twoRunners(std::uint64_t id_a, std::int64_t start_a, std::uint64_t id_b,
                std::int64_t start_b) {
    Step st;
    st.add(agentAt(1, 2, at(0, 0)));
    st.add(agentAt(id_a, 1, at(start_a, 0), speed(-k_run_speed)));
    st.add(agentAt(id_b, 1, at(-start_b, 0), speed(k_run_speed)));
    std::size_t const f = st.flag(1, FlagPhase::k_dropped, at(0, 0));
    st.grab(1, f, FlagEventOrigin::k_ground);
    return st;
}

constexpr std::int64_t k_tick_ms = k_physics_tick_ns / 1'000'000;  // the header's refinement step

TEST(FindFlagDenialsTest, ATieOnACoarseSampleGoesToTheEarlierFineTouch) {
    std::int64_t const m_ms = 4 * msOf(k_flag_denial_step);
    // Id 7 is at radius - 1 mm on m - 40 ms, id 3 only on m - 10 ms; both first touch at m.
    std::int64_t const early = radiusMm() - 1 + travel(m_ms - 4 * k_tick_ms);
    std::int64_t const late = radiusMm() - 1 + travel(m_ms - k_tick_ms);
    expectOne(twoRunners(7, early, 3, late).run(), FlagDenialKind::k_denial, 1, 7,
              msTime(m_ms - 4 * k_tick_ms));
    expectOne(twoRunners(3, late, 7, early).run(), FlagDenialKind::k_denial, 1, 7,
              msTime(m_ms - 4 * k_tick_ms));
}

TEST(FindFlagDenialsTest, ATieThatRefinementCannotSplitGoesToTheLowerIdAtTheCoarseSample) {
    std::int64_t const m_ms = 4 * msOf(k_flag_denial_step);
    std::int64_t const start = radiusMm() + travel(m_ms);
    expectOne(twoRunners(7, start, 3, start).run(), FlagDenialKind::k_denial, 1, 3, msTime(m_ms));
    expectOne(twoRunners(3, start, 7, start).run(), FlagDenialKind::k_denial, 1, 3, msTime(m_ms));
}

TEST(FindFlagDenialsTest, TwoEnemiesTouchingAtZeroGoToTheLowerIdAtZero) {
    expectOne(twoRunners(7, 1000, 3, 1000).run(), FlagDenialKind::k_denial, 1, 3, 0 * ns);
    Step still;
    still.add(agentAt(1, 2, at(0, 0)));
    still.add(agentAt(9, 1, at(500, 0)));
    still.add(agentAt(4, 1, at(-2000, 0)));
    std::size_t const f = still.flag(1, FlagPhase::k_dropped, at(0, 0));
    still.grab(1, f, FlagEventOrigin::k_ground);
    expectOne(still.run(), FlagDenialKind::k_denial, 1, 4, 0 * ns);
}

TEST(FindFlagDenialsTest, EnemiesWithDifferentCoarseMarginsGiveTheSmallerUnrefined) {
    std::int64_t const step_ms = msOf(k_flag_denial_step);
    // Id 7 touches 10 ms after its first coarse step (coarse margin 2 steps); id 3 at 4 steps.
    std::int64_t const near = radiusMm() + travel(step_ms + k_tick_ms);
    std::int64_t const far = radiusMm() + travel(4 * step_ms);
    expectOne(twoRunners(7, near, 3, far).run(), FlagDenialKind::k_denial, 1, 7,
              2 * k_flag_denial_step);
}

// --- moving flag --------------------------------------------------------------------------------

// Agent 1 (team 2) catches or picks up team 1's flag; agent 2 (team 1) stands at the origin; the
// flag was at `x` mm with velocity -`v` mm/s along x.
Step movingFlag(FlagPhase phase, std::int64_t x, std::int64_t v) {
    Step st;
    st.add(agentAt(1, 2, at(x, 0)));
    st.add(agentAt(2, 1, at(0, 0)));
    std::size_t const f = st.flag(1, phase, at(x, 0), speed(-v));
    st.grab(1, f,
            phase == FlagPhase::k_flying ? FlagEventOrigin::k_air : FlagEventOrigin::k_ground);
    return st;
}

TEST(FindFlagDenialsTest, AFlyingFlagReachesAStillEnemyThroughItsOwnVelocityFromBeforeTheStep) {
    std::int64_t const v = 10'000;
    std::int64_t const step_ms = msOf(k_flag_denial_step);
    Step probe;
    std::int64_t const dt_ms =
        (probe.after.tick - probe.before.tick).numerical_value_in(ns) / 1'000'000;
    ASSERT_GT(dt_ms, 0);
    // Counting dt, the flag is at exactly the radius on the second coarse sample; without dt it
    // would still be v * dt beyond it there.
    std::int64_t const x = radiusMm() + v * (dt_ms + 2 * step_ms) / 1000;
    expectOne(movingFlag(FlagPhase::k_flying, x, v).run(), FlagDenialKind::k_denial, 1, 2,
              2 * k_flag_denial_step);
}

TEST(FindFlagDenialsTest, ADroppedFlagWithAStaleVelocityIsTreatedAsStill) {
    std::int64_t const v = 10'000;
    std::int64_t const x = radiusMm() + v * 2 * msOf(k_flag_denial_step) / 1000;
    EXPECT_TRUE(movingFlag(FlagPhase::k_dropped, x, v).run().empty());
    expectOne(movingFlag(FlagPhase::k_dropped, radiusMm(), v).run(), FlagDenialKind::k_denial, 1, 2,
              0 * ns);
}

// --- zone flags ---------------------------------------------------------------------------------

// Makes team 0 flag `i` of `st` a zone flag, before its event is recorded.
void linkToZone(Step& st, std::size_t i, std::uint8_t owner) {
    for (WorldState* w : {&st.before, &st.after}) {
        w->flags[i].spawn.zone_index = 0;
        w->flags[i].live.owner_team = owner;
    }
}

TEST(FindFlagDenialsTest, TheGrabOfADroppedZoneFlagBesideAnEnemyIsNoDenial) {
    for (bool const zone : {true, false}) {
        SCOPED_TRACE(zone);
        Step st;
        st.add(agentAt(1, 2, at(0, 0)));
        st.add(agentAt(2, 1, at(1000, 0)));
        std::size_t const f = st.flag(0, FlagPhase::k_dropped, at(0, 0));
        if (zone) linkToZone(st, f, 0);
        st.grab(1, f, FlagEventOrigin::k_ground);
        if (zone) st.events.flags.back().zone_index = 0;
        EXPECT_EQ(st.run().size(), zone ? 0u : 1u);
    }
}

TEST(FindFlagDenialsTest, TheOwnersReturnOfItsZoneFlagBesideAnEnemyIsNoClutchReturn) {
    Step st;
    st.add(agentAt(1, 1, at(0, 0)));
    st.add(agentAt(2, 2, at(1000, 0)));
    std::size_t const f = st.flag(0, FlagPhase::k_dropped, at(0, 0));
    linkToZone(st, f, 1);
    st.returned(1, f, FlagEventOrigin::k_ground);
    st.events.flags.back().zone_index = 0;
    EXPECT_TRUE(st.run().empty());
    EXPECT_EQ(droppedReturn(FlagEventOrigin::k_ground).run().size(), 1u) << "a team flag's return";
}

TEST(FindFlagDenialsTest, AMercFlagsDenialIsTheSameWithAZoneFlagOnEitherSideOfIt) {
    for (std::size_t const merc : {std::size_t{0}, std::size_t{1}}) {
        SCOPED_TRACE(merc);
        std::size_t const zone = 1 - merc;
        Step st;
        st.add(agentAt(1, 2, at(0, 0)));       // grabs the MERC flag
        st.add(agentAt(2, 1, at(1000, 0)));    // denied by that grab
        st.add(agentAt(3, 1, at(40'000, 0)));  // grabs the zone flag
        st.add(agentAt(4, 2, at(41'000, 0)));  // beside that grab
        for (std::size_t i = 0; i < 2; ++i) {
            (void)st.flag(0, FlagPhase::k_dropped, i == merc ? at(0, 0) : at(40'000, 0));
        }
        linkToZone(st, zone, 0);
        st.grab(3, zone, FlagEventOrigin::k_ground);
        st.events.flags.back().zone_index = 0;
        st.grab(1, merc, FlagEventOrigin::k_ground);

        std::vector<FlagDenial> const got = st.run();
        expectOne(got, FlagDenialKind::k_denial, 1, 2, 0 * ns);
        ASSERT_EQ(got.size(), 1u);
        EXPECT_EQ(got[0].flag_index, merc);
    }
}

// --- several events -----------------------------------------------------------------------------

TEST(FindFlagDenialsTest, SeveralEventsGiveOneResultPerQualifyingEventInEventOrder) {
    Step st;
    st.add(agentAt(1, 2, at(0, 0)));       // grabs team 1's flag
    st.add(agentAt(3, 1, at(1000, 0)));    // denied by that grab
    st.add(agentAt(5, 2, at(40'000, 0)));  // returns team 2's flag
    st.add(agentAt(6, 1, at(41'000, 0)));  // denied by that return
    std::size_t const red = st.flag(1, FlagPhase::k_dropped, at(0, 0));
    std::size_t const blue = st.flag(2, FlagPhase::k_dropped, at(40'000, 0));
    st.returned(5, blue, FlagEventOrigin::k_ground);
    st.event(FlagEventKind::k_dropped, 3, red, FlagEventOrigin::k_none);
    st.grab(1, red, FlagEventOrigin::k_ground);

    std::vector<FlagDenial> const got = st.run();
    ASSERT_EQ(got.size(), 2u);
    EXPECT_EQ(got[0].kind, FlagDenialKind::k_clutch_return);
    EXPECT_EQ(got[0].actor, 5u);
    EXPECT_EQ(got[0].denied, 6u);
    EXPECT_EQ(got[0].flag_index, blue);
    EXPECT_EQ(got[0].flag_team, 2u);
    EXPECT_EQ(got[1].kind, FlagDenialKind::k_denial);
    EXPECT_EQ(got[1].actor, 1u);
    EXPECT_EQ(got[1].denied, 3u);
    EXPECT_EQ(got[1].flag_index, red);
    EXPECT_EQ(got[1].flag_team, 1u);
}

}  // namespace
}  // namespace unbound
