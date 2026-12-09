/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The gait end to end: an agent of each suit strafes left and right through stepWorld on a flat
// floor, its legs resolved as a renderer resolves them. On every frame the feet keep the gait's
// invariants; at each sideways turn at running speed the foot on the old travel side is down.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/gait.hpp"
#include "src/unbound/animation/gait_state.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::int64_t k_frame_ns = 1'000'000'000 / 60;
constexpr std::int64_t k_run_ns = 3'000'000'000;
constexpr std::uint64_t k_agent = 1;

PlayerState strafer(suit::SuitType suit) {
    PlayerState agent;
    agent.spawn.agent_id = k_agent;
    agent.spawn.suit_type = suit;
    agent.live.vitals.energy = suit::describe(suit).energy;
    agent.live.vitals.armor = suit::describe(suit).armor;
    agent.live.body.grounded = true;
    agent.live.body.position = Vec3Point<ExactLength>{-1500 * mm, 0 * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    return agent;
}

// A foot is down within `k_gait_plant_flight_ns` plus two frames of a held foot leaving the ground.
// The clock starts on the first frame a foot that was held and planted is seen not planted.
class AirWatch {
   public:
    void see(GaitState const& gait, std::int64_t now_ns) {
        for (std::size_t foot = 0; foot < 2; ++foot) {
            if (m_was_held[foot] && !gait.feet[foot].planted) {
                ++departures;
                if (!m_watching) m_left_ns = now_ns;
                m_watching = true;
            }
            m_was_held[foot] = gait.feet[foot].held && gait.feet[foot].planted;
        }
        if (m_watching && (gait.feet[0].planted || gait.feet[1].planted)) m_watching = false;
        if (m_watching) {
            worst_air_ns = std::max(worst_air_ns, now_ns - m_left_ns);
            EXPECT_LE(now_ns - m_left_ns, k_gait_plant_flight_ns + 2 * k_frame_ns)
                << "t " << now_ns;
        }
    }
    int departures = 0;
    std::int64_t worst_air_ns = 0;

   private:
    std::array<bool, 2> m_was_held = {false, false};
    bool m_watching = false;
    std::int64_t m_left_ns = 0;
};

void expectFootInvariants(FootStep const& step, double side, suit::SuitType suit, Speed speed) {
    EXPECT_LE(hypot(step.right, step.forward), legSweepRadius(suit) + 1e-6 * mm);
    EXPECT_GE(step.right * side, -1e-6 * mm);
    EXPECT_GE(step.lift, 0.0 * mm);
    EXPECT_GE(step.pitch, 0.0);
    EXPECT_LE(step.pitch, gaitToeOff(speed));
}

class GaitStrafeTest : public ::testing::TestWithParam<std::int64_t> {};

TEST_P(GaitStrafeTest, TheFeetKeepTheirPlaceLandBetweenTurnsAndKeepTheAirBound) {
    GameMap const map = flatFloor();
    std::int64_t const k_strafe_leg_ns = GetParam();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        WorldState world;
        world.agents.push_back(strafer(suit));
        PlayerInputState in;
        // The heading is +y, so the fixture's strafe along x is sideways.
        in.controls.view_yaw = yawToQuantum(std::numbers::pi / 2.0);
        BodyMotionHold hold;
        std::int64_t next_frame_ns = 0;
        double previous_sideways = 0.0;
        AirWatch air;
        std::array<bool, 2> was_planted = {true, true};
        int landings = 0;
        int turns = 0;
        // The foot on the old travel side at the last turn, until it is seen planted: on the
        // turn's frame or the next one.
        std::optional<std::size_t> old_side_foot;
        int frames_since_turn = 0;
        std::int64_t const start_ns = toNanos(world.tick);
        while (toNanos(world.tick) - start_ns < k_run_ns) {
            std::int64_t const since_ns = toNanos(world.tick) - start_ns;
            bool const to_right = (since_ns / k_strafe_leg_ns) % 2 == 0;
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            in.controls.move_right = to_right;
            in.controls.move_left = !to_right;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map, nullptr, nullptr);
            if (toNanos(world.tick) - start_ns < next_frame_ns) continue;
            next_frame_ns += k_frame_ns;

            PlayerState const& a = world.agents.front();
            ASSERT_TRUE(a.live.body.grounded);
            WeaponAim const aim = weaponAimOf(a);
            BodyMotion const m = resolveBodyMotion(hold, a, aim, toNanos(world.tick));
            pruneBodyMotionHold(hold);
            GaitState const& gait = hold.at(k_agent).gait;
            SCOPED_TRACE(::testing::Message() << "t " << toNanos(world.tick) - start_ns);
            EXPECT_GE(gait.phase, 0.0);
            EXPECT_LT(gait.phase, 1.0);
            Speed const lagged = gait.speed_mm_s * mm / s;
            expectFootInvariants(m.left_foot, -1.0, suit, lagged);
            expectFootInvariants(m.right_foot, 1.0, suit, lagged);

            detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
            Vec3<double> const velocity{
                static_cast<double>(a.live.body.velocity.x.numerical_value_in(mm / s)),
                static_cast<double>(a.live.body.velocity.y.numerical_value_in(mm / s)), 0.0};
            double const sideways = dot(velocity, heading.right);
            air.see(gait, toNanos(world.tick));
            for (std::size_t foot = 0; foot < 2; ++foot) {
                if (!was_planted[foot] && gait.feet[foot].planted) ++landings;
                was_planted[foot] = gait.feet[foot].planted;
            }
            if (sideways * previous_sideways < 0.0) {
                if (turns > 0) EXPECT_GE(landings, 1) << "before turn " << turns;
                ++turns;
                landings = 0;
                old_side_foot = static_cast<std::size_t>(
                    previous_sideways > 0.0 ? GaitFoot::k_right : GaitFoot::k_left);
                frames_since_turn = 0;
            }
            if (old_side_foot.has_value()) {
                if (gait.feet[*old_side_foot].planted) {
                    old_side_foot.reset();
                } else if (++frames_since_turn > 1) {
                    ADD_FAILURE() << "old-side foot not down within a frame of turn " << turns;
                    old_side_foot.reset();
                }
            }
            if (sideways != 0.0) previous_sideways = sideways;
        }
        EXPECT_GE(turns, 3);
        EXPECT_GT(air.departures, 0);
    }
}

INSTANTIATE_TEST_SUITE_P(StrafeLegs, GaitStrafeTest,
                         ::testing::Values(std::int64_t{400'000'000}, std::int64_t{300'000'000}));

// A reversal from a run, reached at 16 start offsets: the air bound after the plant's foot leaves.
TEST(GaitSmokeTest, AfterAReversalAFootIsDownWithinThePlantFlight) {
    GameMap const map = flatFloor();
    int watched = 0;
    std::int64_t worst_air_ns = 0;
    for (suit::SuitType const suit : k_suits) {
        for (int offset = 0; offset < 16; ++offset) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " offset " << offset);
            WorldState world;
            world.agents.push_back(strafer(suit));
            world.agents.front().live.body.position.x = -6000 * mm;
            PlayerInputState in;
            in.controls.view_yaw = yawToQuantum(std::numbers::pi / 2.0);
            BodyMotionHold hold;
            AirWatch air;
            std::int64_t const start_ns = toNanos(world.tick);
            std::int64_t const turn_ns = 500'000'000 + offset * k_frame_ns;
            std::int64_t next_frame_ns = 0;
            while (toNanos(world.tick) - start_ns < turn_ns + 600'000'000) {
                bool const to_right = toNanos(world.tick) - start_ns < turn_ns;
                in.controls.tick = world.tick + k_physics_tick_ns * ns;
                in.controls.move_right = to_right;
                in.controls.move_left = !to_right;
                WorldInput wi;
                wi.agent_inputs.push_back(AgentInput(in));
                world = stepWorld(world, wi, map, nullptr, nullptr);
                if (toNanos(world.tick) - start_ns < next_frame_ns) continue;
                next_frame_ns += k_frame_ns;
                PlayerState const& a = world.agents.front();
                static_cast<void>(resolveBodyMotion(hold, a, weaponAimOf(a), toNanos(world.tick)));
                air.see(hold.at(k_agent).gait, toNanos(world.tick));
            }
            EXPECT_GT(air.departures, 0);
            worst_air_ns = std::max(worst_air_ns, air.worst_air_ns);
            watched += air.departures > 0 ? 1 : 0;
        }
    }
    std::printf("[measured] reversals watched %d, worst air %.1f ms\n", watched,
                static_cast<double>(worst_air_ns) * 1e-6);
}

}  // namespace
}  // namespace unbound
