/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/correction_smoother.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <optional>

#include "gtest/gtest.h"
#include "src/unbound/session/render_smoothing.hpp"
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

}  // namespace
}  // namespace unbound
