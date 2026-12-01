/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The hover end to end through stepWorld, the app's own entry: an agent of each suit 20 m above a
// flat floor with a full pool holds the jet with no move key and no vertical thrust. From rest it
// stays put and pays the gravity share of the drain; moving level it brakes to a standstill without
// changing altitude; falling it brakes to a vertical standstill without bouncing upward.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_altitude_mm = 20'000;
constexpr int k_brake_ticks = 200;  // 2 s

class HoverInPlaceSmokeTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    GameMap const m_map = flatFloor();

    WorldState worldWith(std::int64_t vx_mm_s, std::int64_t vz_mm_s) const {
        PlayerState p;
        p.spawn.agent_id = 1;
        p.spawn.suit_type = GetParam();
        p.live.vitals.energy = suit::describe(GetParam()).energy;
        p.live.vitals.armor = suit::describe(GetParam()).armor;
        p.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, k_altitude_mm * mm};
        p.live.body.prev_position = p.live.body.position;
        p.live.body.velocity = Vec3<ExactSpeed>{vx_mm_s * mm / s, 0 * mm / s, vz_mm_s * mm / s};
        WorldState w;
        w.agents = {p};
        return w;
    }

    WorldState hoverTick(WorldState const& w) const {
        PlayerInputState in;
        in.controls.jet_held = true;  // no move key, thrust_z 0: a hover
        WorldInput input;
        input.agent_inputs = {in};
        return stepWorld(w, input, m_map);
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, HoverInPlaceSmokeTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

// Milli-energy charged so far: whole units gone plus the carried remainder.
std::int64_t chargedMillis(std::int32_t full, PlayerState const& a) {
    return (std::int64_t{full} - a.live.vitals.energy) * 1000 + a.live.body.jet_drain_millis;
}

void expectAtRest(PlayerState const& a) {
    EXPECT_QUANTITY_EQ(ExactSpeed{0 * mm / s}, a.live.body.velocity.x);
    EXPECT_QUANTITY_EQ(ExactSpeed{0 * mm / s}, a.live.body.velocity.y);
    EXPECT_QUANTITY_EQ(ExactSpeed{0 * mm / s}, a.live.body.velocity.z);
}

double speedMmS(PlayerState const& a) {
    Vec3<Speed> const v{a.live.body.velocity};
    return magnitude(v).numerical_value_in(mm / s);
}

TEST_P(HoverInPlaceSmokeTest, FromRestKeepsPositionAndVelocityAndDrainsTheGravityShare) {
    std::int32_t const full = suit::describe(GetParam()).energy;
    double const share = k_gravity.numerical_value_in(mm / (s * s)) /
                         thrustAccel(GetParam()).numerical_value_in(mm / (s * s));
    std::int64_t const per_tick = std::llround(10000 * share);
    WorldState w = worldWith(0, 0);
    Vec3Point<ExactLength> const start = w.agents[0].live.body.position;
    for (int t = 1; t <= 100; ++t) {
        w = hoverTick(w);
        ASSERT_EQ(w.agents.size(), 1u);
        PlayerState const& a = w.agents[0];
        ASSERT_TRUE(a.live.body.jetting) << t;
        EXPECT_QUANTITY_EQ(start.x, a.live.body.position.x) << t;
        EXPECT_QUANTITY_EQ(start.y, a.live.body.position.y) << t;
        EXPECT_QUANTITY_EQ(start.z, a.live.body.position.z) << t;
        expectAtRest(a);
        EXPECT_EQ(chargedMillis(full, a), per_tick * t) << t;
    }
}

TEST_P(HoverInPlaceSmokeTest, MovingLevelBrakesToAStandstillAtConstantAltitude) {
    WorldState w = worldWith(5000, 0);
    ExactLength const altitude = w.agents[0].live.body.position.z;
    double last_speed = speedMmS(w.agents[0]);
    bool stopped = false;
    // Until the standstill: the pool never runs dry on the way.
    for (int t = 1; t <= k_brake_ticks && !stopped; ++t) {
        w = hoverTick(w);
        PlayerState const& a = w.agents[0];
        ASSERT_TRUE(a.live.body.jetting) << t;
        EXPECT_QUANTITY_EQ(altitude, a.live.body.position.z) << t;
        EXPECT_GT(a.live.vitals.energy, 0) << t;
        double const speed = speedMmS(a);
        EXPECT_LE(speed, last_speed) << t;
        last_speed = speed;
        stopped = speed == 0.0;
    }
    EXPECT_TRUE(stopped);
    expectAtRest(w.agents[0]);
}

TEST_P(HoverInPlaceSmokeTest, FallingBrakesToAVerticalStandstillWithoutOvershoot) {
    WorldState w = worldWith(0, -1000);
    ExactSpeed last_vz = w.agents[0].live.body.velocity.z;
    bool stopped = false;
    // Until the vertical standstill, then a few ticks more to catch an upward overshoot.
    int after_stop = 10;
    for (int t = 1; t <= k_brake_ticks + 10 && after_stop > 0; ++t) {
        w = hoverTick(w);
        PlayerState const& a = w.agents[0];
        ASSERT_TRUE(a.live.body.jetting) << t;
        ExactSpeed const vz = a.live.body.velocity.z;
        EXPECT_LE(vz, 0 * mm / s) << t;
        EXPECT_GE(vz, last_vz) << t;
        last_vz = vz;
        if (!stopped && vz == 0 * mm / s) {
            EXPECT_LE(t, k_brake_ticks);
            stopped = true;
        }
        if (stopped) --after_stop;
    }
    EXPECT_TRUE(stopped);
    EXPECT_QUANTITY_EQ(ExactSpeed{0 * mm / s}, w.agents[0].live.body.velocity.z);
}

}  // namespace
}  // namespace unbound
