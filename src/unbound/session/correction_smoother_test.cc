#include "src/unbound/session/correction_smoother.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

#include "gtest/gtest.h"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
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

TEST(CorrectionSmootherTest, DecayMultipliesTheOffsetByTheDecayFactor) {
    CorrectionSmoother smoother = withOffset(300, -400, 120);
    smoother.decay();
    double const k = CorrectionSmoother::k_decay_per_tick;
    expectVec(smoother.offsetMm(), std::llround(300 * k), std::llround(-400 * k),
              std::llround(120 * k));
}

TEST(CorrectionSmootherTest, RepeatedDecayReachesExactlyZeroAndStaysThere) {
    CorrectionSmoother smoother = withOffset(1500, -1000, 700);
    int calls = 0;
    auto const is_zero = [&] {
        Vec3i const o = smoother.offsetMm();
        return o.x == 0 && o.y == 0 && o.z == 0;
    };
    while (!is_zero() && calls < 10'000) {
        smoother.decay();
        ++calls;
    }
    ASSERT_TRUE(is_zero()) << "the offset never reached zero";
    for (int i = 0; i < 10; ++i) smoother.decay();
    expectVec(smoother.offsetMm(), 0, 0, 0);
}

TEST(CorrectionSmootherTest, AnOffsetShorterThanOneMmAfterADecayBecomesZero) {
    // A 1 mm offset decays to k_decay_per_tick mm, under 1 mm but rounding to 1 on its own.
    ASSERT_LT(CorrectionSmoother::k_decay_per_tick, 1.0);
    ASSERT_GE(std::llround(CorrectionSmoother::k_decay_per_tick), 1)
        << "test setup: the decayed offset must not round to zero by itself";
    CorrectionSmoother smoother = withOffset(1, 0, 0);
    smoother.decay();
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
        positive.decay();
        negative.decay();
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

}  // namespace
}  // namespace unbound
