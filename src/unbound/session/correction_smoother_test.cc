/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/correction_smoother.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <numbers>
#include <optional>

#include "gtest/gtest.h"
#include "src/unbound/session/render_smoothing.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

void expectVec(Vec3i const& got, Millimeters x, Millimeters y, Millimeters z) {
    EXPECT_EQ(got.x, x);
    EXPECT_EQ(got.y, y);
    EXPECT_EQ(got.z, z);
}

// A smoother holding the offset (x, y, z), from one correction whose after is the origin.
CorrectionSmoother withOffset(Millimeters x, Millimeters y, Millimeters z) {
    CorrectionSmoother smoother;
    smoother.onCorrection(Vec3i{x, y, z}, Vec3i{});
    return smoother;
}

constexpr auto k_snap_mm_int = static_cast<Millimeters>(CorrectionSmoother::k_snap_mm);

TEST(CorrectionSmootherTest, AFreshSmootherHasAZeroOffset) {
    expectVec(CorrectionSmoother{}.offsetMm(), 0, 0, 0);
}

TEST(CorrectionSmootherTest, ACorrectionAddsBeforeMinusAfter) {
    CorrectionSmoother smoother;
    smoother.onCorrection(Vec3i{1030, 960, 500}, Vec3i{1000, 1000, 500});
    expectVec(smoother.offsetMm(), 30, -40, 0);
}

TEST(CorrectionSmootherTest, TwoCorrectionsSum) {
    CorrectionSmoother smoother;
    smoother.onCorrection(Vec3i{30, -40, 0}, Vec3i{});
    smoother.onCorrection(Vec3i{0, 10, 20}, Vec3i{5, 0, 0});
    expectVec(smoother.offsetMm(), 25, -30, 20);
}

TEST(CorrectionSmootherTest, ACorrectionLongerThanTheSnapDistanceZeroesTheOffset) {
    expectVec(withOffset(k_snap_mm_int + 1, 0, 0).offsetMm(), 0, 0, 0);
}

TEST(CorrectionSmootherTest, ACorrectionJustUnderTheSnapDistanceIsKept) {
    expectVec(withOffset(k_snap_mm_int - 1, 0, 0).offsetMm(), k_snap_mm_int - 1, 0, 0);
}

TEST(CorrectionSmootherTest, TheSnapAppliesToTheSummedOffset) {
    CorrectionSmoother smoother = withOffset(k_snap_mm_int - 1, 0, 0);
    smoother.onCorrection(Vec3i{2, 0, 0}, Vec3i{});
    expectVec(smoother.offsetMm(), 0, 0, 0);
}

TEST(CorrectionSmootherTest, RepeatedAdvanceTickReachesExactlyZeroAndStaysThere) {
    CorrectionSmoother smoother = withOffset(1500, -1000, 700);
    int calls = 0;
    auto const is_zero = [&] {
        Vec3i const o = smoother.offsetMm();
        return o.x == 0 && o.y == 0 && o.z == 0;
    };
    while (!is_zero() && calls < 10'000) {
        (void)smoother.advanceTick();
        ++calls;
    }
    ASSERT_TRUE(is_zero()) << "the offset never reached zero";
    for (int i = 0; i < 10; ++i) (void)smoother.advanceTick();
    expectVec(smoother.offsetMm(), 0, 0, 0);
}

TEST(CorrectionSmootherTest, AnOffsetShorterThanOneMmAfterADecayBecomesZero) {
    // A 1 mm offset decays to k_decay_per_tick mm, under 1 mm for every factor in (0, 1).
    ASSERT_GT(CorrectionSmoother::k_decay_per_tick, 0.0);
    ASSERT_LT(CorrectionSmoother::k_decay_per_tick, 1.0);
    CorrectionSmoother smoother = withOffset(1, 0, 0);
    (void)smoother.advanceTick();
    expectVec(smoother.offsetMm(), 0, 0, 0);
}

TEST(CorrectionSmootherTest, ResetZeroesTheOffset) {
    CorrectionSmoother smoother = withOffset(30, -40, 7);
    smoother.reset();
    expectVec(smoother.offsetMm(), 0, 0, 0);
}

// offsetMm rounds each axis on its own, half away from zero: after one decay every axis equals
// std::llround of its own decayed value, and a mirrored offset reads as the exact mirror.
TEST(CorrectionSmootherTest, OffsetMmRoundsEachAxisHalfAwayFromZero) {
    double const k = CorrectionSmoother::k_decay_per_tick;
    for (Millimeters n = 10; n <= 200; n += 10) {
        CorrectionSmoother positive = withOffset(n, -(n + 5), 2 * n);
        CorrectionSmoother negative = withOffset(-n, n + 5, -2 * n);
        (void)positive.advanceTick();
        (void)negative.advanceTick();
        Vec3i const p = positive.offsetMm();
        Vec3i const q = negative.offsetMm();
        EXPECT_EQ(p.x, std::llround(static_cast<double>(n) * k)) << "n = " << n;
        EXPECT_EQ(p.y, std::llround(static_cast<double>(-(n + 5)) * k)) << "n = " << n;
        EXPECT_EQ(p.z, std::llround(static_cast<double>(2 * n) * k)) << "n = " << n;
        EXPECT_EQ(q.x, -p.x) << "n = " << n;
        EXPECT_EQ(q.y, -p.y) << "n = " << n;
        EXPECT_EQ(q.z, -p.z) << "n = " << n;
    }
}

TEST(CorrectionSmootherTest, AFreshSmootherAdvancesToZeros) {
    CorrectionSmoother smoother;
    RenderOffset const r = smoother.advanceTick();
    expectVec(r.position_mm, 0, 0, 0);
    expectVec(r.prev_position_mm, 0, 0, 0);
}

// A single knock of several metres (under the snap distance) eases; a 20 m one is a teleport.
TEST(CorrectionSmootherTest, ASingleKnockOfSeveralMetresIsKept) {
    for (Millimeters n : {4000, 5000, 6000}) {
        ASSERT_LT(static_cast<double>(n), CorrectionSmoother::k_snap_mm);
        expectVec(withOffset(n, 0, 0).offsetMm(), n, 0, 0);
    }
}

TEST(CorrectionSmootherTest, ATwentyMetreCorrectionZeroesTheOffset) {
    ASSERT_GT(20000.0, CorrectionSmoother::k_snap_mm);
    expectVec(withOffset(20000, 0, 0).offsetMm(), 0, 0, 0);
}

// advanceTick returns {after the decay, before it}, and the smoother then reads the decayed one.
TEST(CorrectionSmootherTest, AdvanceTickReturnsTheDecayedOffsetAndTheOffsetBefore) {
    double const k = CorrectionSmoother::k_decay_per_tick;
    CorrectionSmoother smoother = withOffset(1000, -600, 333);
    RenderOffset const r = smoother.advanceTick();
    expectVec(r.prev_position_mm, 1000, -600, 333);
    expectVec(r.position_mm, std::llround(1000 * k), std::llround(-600 * k), std::llround(333 * k));
    Vec3i const now = smoother.offsetMm();
    expectVec(r.position_mm, now.x, now.y, now.z);
}

// A correction folded between two calls shows up in the next prev_position_mm on top of the
// previous position_mm, so the drawn lerp continues from the last frame.
TEST(CorrectionSmootherTest, ACorrectionBetweenTicksLandsOnTopOfThePreviousPosition) {
    CorrectionSmoother smoother = withOffset(1000, -2000, 400);
    RenderOffset const first = smoother.advanceTick();
    smoother.onCorrection(Vec3i{130, 0, 50}, Vec3i{100, 40, 50});
    RenderOffset const second = smoother.advanceTick();
    EXPECT_LE(std::llabs(second.prev_position_mm.x - (first.position_mm.x + 30)), 1);
    EXPECT_LE(std::llabs(second.prev_position_mm.y - (first.position_mm.y - 40)), 1);
    EXPECT_LE(std::llabs(second.prev_position_mm.z - first.position_mm.z), 1);
}

TEST(CorrectionSmootherTest, WithoutCorrectionsEachPrevIsThePreviousPosition) {
    CorrectionSmoother smoother = withOffset(3000, 1700, -900);
    RenderOffset last = smoother.advanceTick();
    for (int i = 0; i < 80; ++i) {
        RenderOffset const next = smoother.advanceTick();
        EXPECT_LE(std::llabs(next.prev_position_mm.x - last.position_mm.x), 1) << i;
        EXPECT_LE(std::llabs(next.prev_position_mm.y - last.position_mm.y), 1) << i;
        EXPECT_LE(std::llabs(next.prev_position_mm.z - last.position_mm.z), 1) << i;
        last = next;
    }
    expectVec(last.position_mm, 0, 0, 0);
}

TEST(CorrectionSmootherTest, ResetZeroesWhatAdvanceTickReturns) {
    CorrectionSmoother smoother = withOffset(30, -40, 7);
    smoother.reset();
    RenderOffset const r = smoother.advanceTick();
    expectVec(r.position_mm, 0, 0, 0);
    expectVec(r.prev_position_mm, 0, 0, 0);
}

PlayerState agentAt(std::uint64_t id, Vec3Point<ExactLength> const& position) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.live.body.position = position;
    return agent;
}

TEST(LocalAgentPositionMmTest, IsThePresentAgentsRenderPosition) {
    Vec3Point<ExactLength> const position{1234 * mm, -567 * mm, 89 * mm};
    WorldState world;
    world.agents.push_back(agentAt(3, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm}));
    world.agents.push_back(agentAt(7, position));
    std::optional<Vec3i> const got = localAgentPositionMm(world, 7);
    ASSERT_TRUE(got.has_value());
    Vec3i const expected = toRenderVec3i(position);
    expectVec(*got, expected.x, expected.y, expected.z);
}

TEST(LocalAgentPositionMmTest, TheFirstAgentWithTheIdIsTaken) {
    Vec3Point<ExactLength> const first{100 * mm, 0 * mm, 0 * mm};
    WorldState world;
    world.agents.push_back(agentAt(7, first));
    world.agents.push_back(agentAt(7, Vec3Point<ExactLength>{900 * mm, 0 * mm, 0 * mm}));
    std::optional<Vec3i> const got = localAgentPositionMm(world, 7);
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(got->x, toRenderVec3i(first).x);
}

TEST(LocalAgentPositionMmTest, IsNulloptForAnAbsentId) {
    WorldState world;
    world.agents.push_back(agentAt(3, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm}));
    EXPECT_FALSE(localAgentPositionMm(world, 7).has_value());
}

TEST(LocalAgentPositionMmTest, IsNulloptForAnEmptyWorld) {
    EXPECT_FALSE(localAgentPositionMm(WorldState{}, 0).has_value());
}

TEST(LocalAgentPositionMmTest, IsNulloptForASpawnHeldAgent) {
    WorldState world;
    world.agents.push_back(agentAt(7, Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm}));
    world.agents.back().live.vitals.spawn_hold_remaining_ns = 1 * ns;
    EXPECT_FALSE(localAgentPositionMm(world, 7).has_value());
}

TEST(LocalAgentPositionMmTest, ASpawnHeldFirstMatchHidesALaterUnheldOne) {
    WorldState world;
    world.agents.push_back(agentAt(7, Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm}));
    world.agents.back().live.vitals.spawn_hold_remaining_ns = 1 * ns;
    world.agents.push_back(agentAt(7, Vec3Point<ExactLength>{900 * mm, 0 * mm, 0 * mm}));
    EXPECT_FALSE(localAgentPositionMm(world, 7).has_value());
}

// ---- OwnRoundOffsets ----------------------------------------------------------------------

constexpr std::uint64_t k_owner = 4;

ProjectileState roundOf(std::uint64_t id, std::uint64_t owner) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = owner;
    return p;
}

WorldState worldWith(std::initializer_list<ProjectileState> rounds) {
    WorldState world;
    world.projectiles = rounds;
    return world;
}

RenderOffset offsetOf(Vec3i pos, Vec3i prev) {
    return RenderOffset{.position_mm = pos, .prev_position_mm = prev};
}

void expectOffset(RenderOffset const& got, RenderOffset const& want) {
    expectVec(got.position_mm, want.position_mm.x, want.position_mm.y, want.position_mm.z);
    expectVec(got.prev_position_mm, want.prev_position_mm.x, want.prev_position_mm.y,
              want.prev_position_mm.z);
}

TEST(OwnRoundOffsetsTest, AFreshTrackerHasNoEntries) {
    EXPECT_TRUE(OwnRoundOffsets{}.offsets().empty());
}

TEST(OwnRoundOffsetsTest, FirstSightTakesTheEgoOffsetBothFields) {
    OwnRoundOffsets offsets;
    RenderOffset const ego = offsetOf(Vec3i{400, -200, 50}, Vec3i{470, -235, 59});
    offsets.advanceTick(worldWith({roundOf(1, k_owner)}), k_owner, ego);
    ASSERT_EQ(offsets.offsets().count(1), 1u);
    expectOffset(offsets.offsets().at(1), ego);
}

TEST(OwnRoundOffsetsTest, FirstSightAtZeroIsTrackedAtZero) {
    OwnRoundOffsets offsets;
    offsets.advanceTick(worldWith({roundOf(1, k_owner)}), k_owner, RenderOffset{});
    ASSERT_EQ(offsets.offsets().count(1), 1u);
    expectOffset(offsets.offsets().at(1), RenderOffset{});
}

TEST(OwnRoundOffsetsTest, TheSecondCallDecaysAndShiftsPositionIntoPrev) {
    double const k = CorrectionSmoother::k_decay_per_tick;
    OwnRoundOffsets offsets;
    WorldState const world = worldWith({roundOf(1, k_owner)});
    RenderOffset const ego = offsetOf(Vec3i{400, -200, 50}, Vec3i{470, -235, 59});
    offsets.advanceTick(world, k_owner, ego);
    offsets.advanceTick(world, k_owner, ego);
    expectOffset(
        offsets.offsets().at(1),
        offsetOf(Vec3i{std::llround(400 * k), std::llround(-200 * k), std::llround(50 * k)},
                 ego.position_mm));
}

TEST(OwnRoundOffsetsTest, LaterEgoOffsetsNeverChangeATrackedRound) {
    OwnRoundOffsets offsets;
    WorldState const world = worldWith({roundOf(1, k_owner)});
    offsets.advanceTick(world, k_owner, RenderOffset{});
    offsets.advanceTick(world, k_owner, offsetOf(Vec3i{900, 900, 900}, Vec3i{1000, 1000, 1000}));
    offsets.advanceTick(world, k_owner, offsetOf(Vec3i{800, 800, 800}, Vec3i{900, 900, 900}));
    expectOffset(offsets.offsets().at(1), RenderOffset{});
}

TEST(OwnRoundOffsetsTest, ARoundOfAnotherOwnerGetsNoEntry) {
    OwnRoundOffsets offsets;
    offsets.advanceTick(worldWith({roundOf(1, k_owner), roundOf(2, k_owner + 1)}), k_owner,
                        offsetOf(Vec3i{10, 0, 0}, Vec3i{12, 0, 0}));
    EXPECT_EQ(offsets.offsets().count(1), 1u);
    EXPECT_EQ(offsets.offsets().count(2), 0u);
    EXPECT_EQ(offsets.offsets().size(), 1u);
}

TEST(OwnRoundOffsetsTest, ARoundThatLeftLosesItsEntryAndOnReturnTakesTheCurrentEgo) {
    OwnRoundOffsets offsets;
    offsets.advanceTick(worldWith({roundOf(1, k_owner)}), k_owner,
                        offsetOf(Vec3i{300, 0, 0}, Vec3i{350, 0, 0}));
    offsets.advanceTick(worldWith({}), k_owner, RenderOffset{});
    EXPECT_EQ(offsets.offsets().count(1), 0u);
    RenderOffset const now = offsetOf(Vec3i{0, 77, 0}, Vec3i{0, 90, 0});
    offsets.advanceTick(worldWith({roundOf(1, k_owner)}), k_owner, now);
    ASSERT_EQ(offsets.offsets().count(1), 1u);
    expectOffset(offsets.offsets().at(1), now);
}

TEST(OwnRoundOffsetsTest, ARoundNoLongerOfTheOwnerLosesItsEntry) {
    OwnRoundOffsets offsets;
    offsets.advanceTick(worldWith({roundOf(1, k_owner)}), k_owner,
                        offsetOf(Vec3i{300, 0, 0}, Vec3i{350, 0, 0}));
    offsets.advanceTick(worldWith({roundOf(1, k_owner + 1)}), k_owner, RenderOffset{});
    EXPECT_TRUE(offsets.offsets().empty());
}

TEST(OwnRoundOffsetsTest, ResetEmptiesTheOffsets) {
    OwnRoundOffsets offsets;
    offsets.advanceTick(worldWith({roundOf(1, k_owner), roundOf(2, k_owner)}), k_owner,
                        offsetOf(Vec3i{10, 0, 0}, Vec3i{12, 0, 0}));
    offsets.reset();
    EXPECT_TRUE(offsets.offsets().empty());
}

// Starting at 3 mm (whose decayed value rounds back to 3), the entry still reaches exactly zero
// and stays tracked at zero while the round lives; every prev is the previous position.
TEST(OwnRoundOffsetsTest, ASmallOffsetReachesExactlyZeroAndItsEntryStays) {
    OwnRoundOffsets offsets;
    WorldState const world = worldWith({roundOf(1, k_owner)});
    offsets.advanceTick(world, k_owner, offsetOf(Vec3i{3, 0, 0}, Vec3i{4, 0, 0}));
    RenderOffset last = offsets.offsets().at(1);
    bool reached_zero = false;
    for (int i = 0; i < 100; ++i) {
        offsets.advanceTick(world, k_owner, offsetOf(Vec3i{3, 0, 0}, Vec3i{4, 0, 0}));
        ASSERT_EQ(offsets.offsets().count(1), 1u) << i;
        RenderOffset const now = offsets.offsets().at(1);
        expectVec(now.prev_position_mm, last.position_mm.x, last.position_mm.y, last.position_mm.z);
        if (now.position_mm.x == 0) reached_zero = true;
        if (reached_zero) expectVec(now.position_mm, 0, 0, 0);
        last = now;
    }
    EXPECT_TRUE(reached_zero) << "the offset never reached zero";
}

TEST(OwnRoundOffsetsTest, EachPrevIsThePreviousPositionForALargeOffset) {
    OwnRoundOffsets offsets;
    WorldState const world = worldWith({roundOf(9, k_owner)});
    offsets.advanceTick(world, k_owner, offsetOf(Vec3i{5000, -3200, 1100}, Vec3i{}));
    RenderOffset last = offsets.offsets().at(9);
    for (int i = 0; i < 200; ++i) {
        offsets.advanceTick(world, k_owner, RenderOffset{});
        RenderOffset const now = offsets.offsets().at(9);
        expectVec(now.prev_position_mm, last.position_mm.x, last.position_mm.y, last.position_mm.z);
        last = now;
    }
    expectVec(last.position_mm, 0, 0, 0);
}

// ---- agentPositionsMm ---------------------------------------------------------------------

TEST(AgentPositionsMmTest, AnEmptyWorldGivesAnEmptyMap) {
    EXPECT_TRUE(agentPositionsMm(WorldState{}).empty());
}

TEST(AgentPositionsMmTest, EveryBodiedAgentAppearsAtItsRenderPosition) {
    Vec3Point<ExactLength> const a{1234 * mm, -567 * mm, 89 * mm};
    Vec3Point<ExactLength> const b{-40 * mm, 300 * mm, 2000 * mm};
    WorldState world;
    world.agents.push_back(agentAt(3, a));
    world.agents.push_back(agentAt(7, b));
    std::map<std::uint64_t, Vec3i> const got = agentPositionsMm(world);
    ASSERT_EQ(got.size(), 2u);
    Vec3i const want_a = toRenderVec3i(a);
    Vec3i const want_b = toRenderVec3i(b);
    expectVec(got.at(3), want_a.x, want_a.y, want_a.z);
    expectVec(got.at(7), want_b.x, want_b.y, want_b.z);
}

TEST(AgentPositionsMmTest, ASpawnHeldAgentIsAbsent) {
    WorldState world;
    world.agents.push_back(agentAt(3, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm}));
    world.agents.push_back(agentAt(7, Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm}));
    world.agents.back().live.vitals.spawn_hold_remaining_ns = 1 * ns;
    std::map<std::uint64_t, Vec3i> const got = agentPositionsMm(world);
    EXPECT_EQ(got.count(3), 1u);
    EXPECT_EQ(got.count(7), 0u);
}

TEST(AgentPositionsMmTest, ForARepeatedIdTheFirstAgentCounts) {
    Vec3Point<ExactLength> const first{100 * mm, 0 * mm, 0 * mm};
    WorldState world;
    world.agents.push_back(agentAt(7, first));
    world.agents.push_back(agentAt(7, Vec3Point<ExactLength>{900 * mm, 0 * mm, 0 * mm}));
    std::map<std::uint64_t, Vec3i> const got = agentPositionsMm(world);
    ASSERT_EQ(got.count(7), 1u);
    EXPECT_EQ(got.at(7).x, toRenderVec3i(first).x);
}

TEST(AgentPositionsMmTest, ASpawnHeldFirstCopyHidesALaterUnheldOne) {
    WorldState world;
    world.agents.push_back(agentAt(7, Vec3Point<ExactLength>{100 * mm, 0 * mm, 0 * mm}));
    world.agents.back().live.vitals.spawn_hold_remaining_ns = 1 * ns;
    world.agents.push_back(agentAt(7, Vec3Point<ExactLength>{900 * mm, 0 * mm, 0 * mm}));
    EXPECT_EQ(agentPositionsMm(world).count(7), 0u);
}

// ---- RemoteCorrections --------------------------------------------------------------------

constexpr std::uint64_t k_local = 1;
constexpr std::uint64_t k_remote = 7;
constexpr auto k_remote_snap_mm = static_cast<Millimeters>(RemoteCorrections::k_snap_mm);

using Positions = std::map<std::uint64_t, Vec3i>;

// One reconcile moving `id` from `before` to the origin.
void correct(RemoteCorrections& c, std::uint64_t id, Vec3i const& before) {
    c.onReconcile(Positions{{id, before}}, Positions{{id, Vec3i{}}}, k_local);
}

Millimeters decayedMm(double mm_value) {
    return static_cast<Millimeters>(std::llround(mm_value * RemoteCorrections::k_decay_per_tick));
}

TEST(RemoteCorrectionsTest, AFreshInstanceHasNoOffsets) {
    EXPECT_TRUE(RemoteCorrections{}.offsets().empty());
}

TEST(RemoteCorrectionsTest, ACorrectionInBothMapsCreatesAnEntry) {
    RemoteCorrections c;
    c.onReconcile(Positions{{k_remote, Vec3i{1600, 50, -20}}},
                  Positions{{k_remote, Vec3i{1000, 50, -20}}}, k_local);
    c.advanceTick();
    ASSERT_EQ(c.offsets().count(k_remote), 1u);
    expectVec(c.offsets().at(k_remote).prev_position_mm, 600, 0, 0);
}

// advanceTick publishes the offset before the decay as prev and the decayed one as position.
TEST(RemoteCorrectionsTest, AdvanceTickPublishesTheDecayedOffsetAndTheOffsetBefore) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{600, -300, 100});
    c.advanceTick();
    RenderOffset const got = c.offsets().at(k_remote);
    expectVec(got.prev_position_mm, 600, -300, 100);
    expectVec(got.position_mm, decayedMm(600), decayedMm(-300), decayedMm(100));
}

TEST(RemoteCorrectionsTest, CorrectionsSumAcrossReconciles) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{300, 0, 0});
    correct(c, k_remote, Vec3i{200, 0, 40});
    c.advanceTick();
    expectVec(c.offsets().at(k_remote).prev_position_mm, 500, 0, 40);
}

TEST(RemoteCorrectionsTest, ACorrectionJustOverTheSnapDistanceLeavesNoEntry) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{k_remote_snap_mm + 1, 0, 0});
    c.advanceTick();
    EXPECT_EQ(c.offsets().count(k_remote), 0u);
}

TEST(RemoteCorrectionsTest, ACorrectionJustUnderTheSnapDistanceIsKept) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{0, k_remote_snap_mm - 1, 0});
    c.advanceTick();
    ASSERT_EQ(c.offsets().count(k_remote), 1u);
    expectVec(c.offsets().at(k_remote).prev_position_mm, 0, k_remote_snap_mm - 1, 0);
}

// The snap applies to the summed offset, and the dropped entry leaves offsets() at once.
TEST(RemoteCorrectionsTest, ASumPastTheSnapDistanceDropsTheEntryAtOnce) {
    RemoteCorrections c;
    Millimeters const part = k_remote_snap_mm * 3 / 5;
    correct(c, k_remote, Vec3i{part, 0, 0});
    c.advanceTick();
    ASSERT_EQ(c.offsets().count(k_remote), 1u);
    correct(c, k_remote, Vec3i{part, 0, 0});
    EXPECT_EQ(c.offsets().count(k_remote), 0u);
    c.advanceTick();
    EXPECT_EQ(c.offsets().count(k_remote), 0u);
}

TEST(RemoteCorrectionsTest, OffsetsAreUnchangedByAReconcileUntilTheNextAdvanceTick) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{400, 0, 0});
    EXPECT_TRUE(c.offsets().empty());
    c.advanceTick();
    RenderOffset const published = c.offsets().at(k_remote);
    correct(c, k_remote, Vec3i{100, 0, 0});
    expectVec(c.offsets().at(k_remote).position_mm, published.position_mm.x, 0, 0);
    expectVec(c.offsets().at(k_remote).prev_position_mm, published.prev_position_mm.x, 0, 0);
}

TEST(RemoteCorrectionsTest, AnIdMissingFromBeforeDropsItsEntryAtOnce) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{400, 0, 0});
    c.advanceTick();
    ASSERT_EQ(c.offsets().count(k_remote), 1u);
    c.onReconcile(Positions{}, Positions{{k_remote, Vec3i{}}}, k_local);
    EXPECT_EQ(c.offsets().count(k_remote), 0u);
    c.advanceTick();
    EXPECT_EQ(c.offsets().count(k_remote), 0u);
}

TEST(RemoteCorrectionsTest, AnIdMissingFromAfterDropsItsEntryAtOnce) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{400, 0, 0});
    c.advanceTick();
    ASSERT_EQ(c.offsets().count(k_remote), 1u);
    c.onReconcile(Positions{{k_remote, Vec3i{400, 0, 0}}}, Positions{}, k_local);
    EXPECT_EQ(c.offsets().count(k_remote), 0u);
    c.advanceTick();
    EXPECT_EQ(c.offsets().count(k_remote), 0u);
}

TEST(RemoteCorrectionsTest, AnIdInNeitherMapDropsItsEntry) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{400, 0, 0});
    c.advanceTick();
    c.onReconcile(Positions{}, Positions{}, k_local);
    EXPECT_EQ(c.offsets().count(k_remote), 0u);
}

TEST(RemoteCorrectionsTest, TheLocalIdNeverGetsAnEntry) {
    RemoteCorrections c;
    c.onReconcile(Positions{{k_local, Vec3i{400, 0, 0}}, {k_remote, Vec3i{300, 0, 0}}},
                  Positions{{k_local, Vec3i{}}, {k_remote, Vec3i{}}}, k_local);
    c.advanceTick();
    EXPECT_EQ(c.offsets().count(k_local), 0u);
    EXPECT_EQ(c.offsets().count(k_remote), 1u);
}

// After a published position p, a reconcile adding d makes the next prev p + d (within 1 mm).
TEST(RemoteCorrectionsTest, ACorrectionBetweenTicksLandsOnTopOfThePreviousPosition) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{513, -277, 91});
    for (int i = 0; i < 3; ++i) c.advanceTick();
    RenderOffset const before = c.offsets().at(k_remote);
    Vec3i const d{123, 45, -67};
    correct(c, k_remote, d);
    c.advanceTick();
    RenderOffset const after = c.offsets().at(k_remote);
    EXPECT_LE(std::abs(after.prev_position_mm.x - (before.position_mm.x + d.x)), 1);
    EXPECT_LE(std::abs(after.prev_position_mm.y - (before.position_mm.y + d.y)), 1);
    EXPECT_LE(std::abs(after.prev_position_mm.z - (before.position_mm.z + d.z)), 1);
}

// Without corrections each prev is the previous position; the offset reaches exactly zero,
// publishes zero once and is dropped on the next call.
TEST(RemoteCorrectionsTest, AnEntryReachesExactlyZeroAndIsDroppedOneCallLater) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{k_remote_snap_mm - 1, -3, 2});
    c.advanceTick();
    RenderOffset last = c.offsets().at(k_remote);
    bool reached_zero = false;
    for (int i = 0; i < 500 && !reached_zero; ++i) {
        c.advanceTick();
        ASSERT_EQ(c.offsets().count(k_remote), 1u) << "dropped before publishing zero, call " << i;
        RenderOffset const now = c.offsets().at(k_remote);
        expectVec(now.prev_position_mm, last.position_mm.x, last.position_mm.y, last.position_mm.z);
        reached_zero = now.position_mm.x == 0 && now.position_mm.y == 0 && now.position_mm.z == 0;
        last = now;
    }
    ASSERT_TRUE(reached_zero) << "the offset never reached zero";
    c.advanceTick();
    EXPECT_EQ(c.offsets().count(k_remote), 0u);
}

// A small offset whose decayed value rounds back to itself still reaches zero.
TEST(RemoteCorrectionsTest, ASmallOffsetStillReachesZeroAndGoes) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{2, 0, 0});
    bool gone = false;
    for (int i = 0; i < 100 && !gone; ++i) {
        c.advanceTick();
        gone = c.offsets().count(k_remote) == 0;
    }
    EXPECT_TRUE(gone);
}

TEST(RemoteCorrectionsTest, ResetEmptiesIt) {
    RemoteCorrections c;
    correct(c, k_remote, Vec3i{400, 0, 0});
    correct(c, k_remote + 1, Vec3i{0, 400, 0});
    c.advanceTick();
    ASSERT_FALSE(c.offsets().empty());
    c.reset();
    EXPECT_TRUE(c.offsets().empty());
    c.advanceTick();
    EXPECT_TRUE(c.offsets().empty());
}

// ---- RemoteLookSmoother -------------------------------------------------------------------

PlayerState lookingAgent(std::uint64_t id, std::uint16_t yaw, std::int16_t pitch) {
    PlayerState agent = agentAt(id, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm});
    agent.live.look.view_yaw = yaw;
    agent.live.look.view_pitch = pitch;
    return agent;
}

WorldState lookWorld(std::uint16_t yaw, std::int16_t pitch) {
    WorldState world;
    world.agents.push_back(lookingAgent(k_remote, yaw, pitch));
    return world;
}

double degrees(double deg) { return deg * std::numbers::pi / 180.0; }

void expectLook(LookQuanta const& got, std::uint16_t yaw, std::int16_t pitch) {
    EXPECT_EQ(got.yaw, yaw);
    EXPECT_EQ(got.pitch, pitch);
}

TEST(RemoteLookSmootherTest, FirstSightIsExact) {
    RemoteLookSmoother s;
    s.advanceTick(lookWorld(12345, -2345), k_local);
    ASSERT_EQ(s.looks().count(k_remote), 1u);
    expectLook(s.looks().at(k_remote), 12345, -2345);
}

TEST(RemoteLookSmootherTest, AConstantTargetStaysExact) {
    RemoteLookSmoother s;
    WorldState const world = lookWorld(54321, 4321);
    for (int i = 0; i < 30; ++i) {
        s.advanceTick(world, k_local);
        expectLook(s.looks().at(k_remote), 54321, 4321);
    }
}

TEST(RemoteLookSmootherTest, OneCallAfterAYawStepMovesStrictlyTowardTheTarget) {
    RemoteLookSmoother s;
    std::uint16_t const from = yawToQuantum(degrees(10.0));
    std::uint16_t const to = yawToQuantum(degrees(100.0));
    s.advanceTick(lookWorld(from, 0), k_local);
    s.advanceTick(lookWorld(to, 0), k_local);
    LookQuanta const got = s.looks().at(k_remote);
    EXPECT_GT(got.yaw, from);
    EXPECT_LT(got.yaw, to);
    EXPECT_EQ(got.pitch, 0);
}

TEST(RemoteLookSmootherTest, OneCallAfterAPitchStepMovesStrictlyTowardTheTarget) {
    RemoteLookSmoother s;
    std::int16_t const from = pitchToQuantum(degrees(-30.0));
    std::int16_t const to = pitchToQuantum(degrees(40.0));
    s.advanceTick(lookWorld(1000, from), k_local);
    s.advanceTick(lookWorld(1000, to), k_local);
    LookQuanta const got = s.looks().at(k_remote);
    EXPECT_GT(got.pitch, from);
    EXPECT_LT(got.pitch, to);
    EXPECT_EQ(got.yaw, 1000);
}

// From 170 deg to -170 deg the drawn yaw moves up through 180 deg (the 20 deg arc), not down
// through 0 (the 340 deg one).
TEST(RemoteLookSmootherTest, AYawStepAcrossTheWrapTakesTheShortArc) {
    RemoteLookSmoother s;
    std::uint16_t const from = yawToQuantum(degrees(170.0));
    std::uint16_t const to = yawToQuantum(degrees(-170.0));  // 190 deg as a quantum
    ASSERT_GT(to, from);
    s.advanceTick(lookWorld(from, 0), k_local);
    s.advanceTick(lookWorld(to, 0), k_local);
    std::uint16_t const got = s.looks().at(k_remote).yaw;
    EXPECT_GT(got, from);
    EXPECT_LT(got, to);
}

// The same across the wrap from the other side: 350 deg to 10 deg goes up through 0.
TEST(RemoteLookSmootherTest, AYawStepUpAcrossZeroTakesTheShortArc) {
    RemoteLookSmoother s;
    std::uint16_t const from = yawToQuantum(degrees(350.0));
    std::uint16_t const to = yawToQuantum(degrees(10.0));
    s.advanceTick(lookWorld(from, 0), k_local);
    s.advanceTick(lookWorld(to, 0), k_local);
    std::uint16_t const got = s.looks().at(k_remote).yaw;
    EXPECT_TRUE(got > from || got < to) << got;
    EXPECT_NE(got, to);
}

TEST(RemoteLookSmootherTest, AYawStepJustOverTheSnapAngleSnaps) {
    RemoteLookSmoother s;
    std::uint16_t const from = yawToQuantum(degrees(5.0));
    std::uint16_t const to = yawToQuantum(degrees(5.0) + RemoteLookSmoother::k_snap_rad + 0.01);
    s.advanceTick(lookWorld(from, 0), k_local);
    s.advanceTick(lookWorld(to, 0), k_local);
    expectLook(s.looks().at(k_remote), to, 0);
}

TEST(RemoteLookSmootherTest, AYawStepJustUnderTheSnapAngleDoesNotSnap) {
    RemoteLookSmoother s;
    std::uint16_t const from = yawToQuantum(degrees(5.0));
    std::uint16_t const to = yawToQuantum(degrees(5.0) + RemoteLookSmoother::k_snap_rad - 0.01);
    s.advanceTick(lookWorld(from, 0), k_local);
    s.advanceTick(lookWorld(to, 0), k_local);
    std::uint16_t const got = s.looks().at(k_remote).yaw;
    EXPECT_GT(got, from);
    EXPECT_LT(got, to);
}

TEST(RemoteLookSmootherTest, APitchStepJustOverTheSnapAngleSnaps) {
    RemoteLookSmoother s;
    double const half = RemoteLookSmoother::k_snap_rad / 2.0 + 0.01;
    std::int16_t const from = pitchToQuantum(-half);
    std::int16_t const to = pitchToQuantum(half);
    s.advanceTick(lookWorld(1000, from), k_local);
    s.advanceTick(lookWorld(1000, to), k_local);
    expectLook(s.looks().at(k_remote), 1000, to);
}

TEST(RemoteLookSmootherTest, APitchStepJustUnderTheSnapAngleDoesNotSnap) {
    RemoteLookSmoother s;
    double const half = RemoteLookSmoother::k_snap_rad / 2.0 - 0.01;
    std::int16_t const from = pitchToQuantum(-half);
    std::int16_t const to = pitchToQuantum(half);
    s.advanceTick(lookWorld(1000, from), k_local);
    s.advanceTick(lookWorld(1000, to), k_local);
    std::int16_t const got = s.looks().at(k_remote).pitch;
    EXPECT_GT(got, from);
    EXPECT_LT(got, to);
}

TEST(RemoteLookSmootherTest, ASpawnHeldAgentSnaps) {
    RemoteLookSmoother s;
    std::uint16_t const to = yawToQuantum(degrees(100.0));
    std::int16_t const pitch_to = pitchToQuantum(degrees(20.0));
    s.advanceTick(lookWorld(yawToQuantum(degrees(10.0)), 0), k_local);
    WorldState held = lookWorld(to, pitch_to);
    held.agents.back().live.vitals.spawn_hold_remaining_ns = 1 * ns;
    s.advanceTick(held, k_local);
    expectLook(s.looks().at(k_remote), to, pitch_to);
}

TEST(RemoteLookSmootherTest, TheLocalIdGetsNoEntry) {
    RemoteLookSmoother s;
    WorldState world = lookWorld(100, 200);
    world.agents.push_back(lookingAgent(k_local, 300, 400));
    s.advanceTick(world, k_local);
    EXPECT_EQ(s.looks().count(k_local), 0u);
    EXPECT_EQ(s.looks().count(k_remote), 1u);
}

TEST(RemoteLookSmootherTest, AnAbsentAgentLosesItsEntryAndItsNextSightSnaps) {
    RemoteLookSmoother s;
    s.advanceTick(lookWorld(yawToQuantum(degrees(10.0)), 0), k_local);
    s.advanceTick(WorldState{}, k_local);
    EXPECT_EQ(s.looks().count(k_remote), 0u);
    std::uint16_t const to = yawToQuantum(degrees(100.0));
    s.advanceTick(lookWorld(to, 0), k_local);
    expectLook(s.looks().at(k_remote), to, 0);
}

TEST(RemoteLookSmootherTest, ForARepeatedIdTheFirstAgentCounts) {
    RemoteLookSmoother s;
    WorldState world = lookWorld(1111, 222);
    world.agents.push_back(lookingAgent(k_remote, 33333, -4444));
    s.advanceTick(world, k_local);
    expectLook(s.looks().at(k_remote), 1111, 222);
}

// From a gap of 120 deg (at, not over, the snap angle) in yaw and in pitch at once, the published
// quanta equal the constant target after at most 22 calls.
TEST(RemoteLookSmootherTest, AGapAtTheSnapAngleIsExactWithin22Calls) {
    RemoteLookSmoother s;
    double const half_pitch = RemoteLookSmoother::k_snap_rad / 2.0;
    std::uint16_t const from = yawToQuantum(degrees(30.0));
    std::uint16_t const to = yawToQuantum(degrees(30.0) + RemoteLookSmoother::k_snap_rad);
    // One quantum inside the snap angle on each axis, so the gap is at or under it after
    // quantisation.
    std::int16_t const pitch_from = static_cast<std::int16_t>(pitchToQuantum(-half_pitch) + 1);
    std::int16_t const pitch_to = pitchToQuantum(half_pitch);
    std::uint16_t const yaw_to = static_cast<std::uint16_t>(to - 1);
    s.advanceTick(lookWorld(from, pitch_from), k_local);
    WorldState const target = lookWorld(yaw_to, pitch_to);
    s.advanceTick(target, k_local);
    EXPECT_NE(s.looks().at(k_remote).yaw, yaw_to) << "a gap under the snap angle must not snap";
    for (int i = 1; i < 22; ++i) s.advanceTick(target, k_local);
    expectLook(s.looks().at(k_remote), yaw_to, pitch_to);
}

TEST(RemoteLookSmootherTest, ResetEmptiesIt) {
    RemoteLookSmoother s;
    s.advanceTick(lookWorld(100, 200), k_local);
    ASSERT_FALSE(s.looks().empty());
    s.reset();
    EXPECT_TRUE(s.looks().empty());
}

TEST(RemoteLookSmootherTest, AFreshInstanceHasNoLooks) {
    EXPECT_TRUE(RemoteLookSmoother{}.looks().empty());
}

}  // namespace
}  // namespace unbound
