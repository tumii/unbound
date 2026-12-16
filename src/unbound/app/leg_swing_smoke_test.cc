/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The leg swing end to end: an agent of each suit, 10 m over flat ground, holds forward, the jet
// and up through stepWorld; its body motion is resolved per 10 ms frame with the leg swing input a
// renderer builds (steeredJetDirection, landingApproach). Climbing, the legs trail back along the
// plume; released and falling with forward held, the legs are down again by touchdown.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/leg_swing.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/landing_approach.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_frame_ns = 10'000'000;
constexpr std::int64_t k_climb_ns = 500'000'000;
constexpr std::int64_t k_fall_limit_ns = 20'000'000'000;
constexpr std::uint64_t k_agent = 1;

PlayerState flyer(suit::SuitType suit) {
    PlayerState agent;
    agent.spawn.agent_id = k_agent;
    agent.spawn.suit_type = suit;
    agent.live.vitals.energy = suit::describe(suit).energy;
    agent.live.vitals.armor = suit::describe(suit).armor;
    agent.live.body.grounded = false;
    agent.live.body.position = Vec3Point<ExactLength>{0 * mm, -20'000 * mm, 10'000 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    return agent;
}

double stepSizeMm(FootStep const& f) {
    double const r = f.right.numerical_value_in(mm);
    double const w = f.forward.numerical_value_in(mm);
    double const u = f.lift.numerical_value_in(mm);
    return std::sqrt(r * r + w * w + u * u);
}

double stepDistanceMm(FootStep const& a, FootStep const& b) {
    return stepSizeMm(FootStep{
        .right = a.right - b.right, .forward = a.forward - b.forward, .lift = a.lift - b.lift});
}

LegSwingInput swingInput(PlayerState const& state, GameMap const& map) {
    return LegSwingInput{.steer = steeredJetDirection(state, freeHeading()),
                         .near_surface = render::landingApproach(state, map)};
}

TEST(LegSwingSmokeTest, ClimbingTheLegsTrailThePlumeAndTheyAreDownByTouchdown) {
    GameMap const map = wideFlatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        WorldState world;
        world.rules.constraint = freeHeading();
        world.agents.push_back(flyer(suit));
        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(std::numbers::pi / 2.0);
        in.controls.move_forward = true;
        in.controls.jet_held = true;
        in.controls.thrust_z = 1;
        BodyMotionHold hold;
        std::int64_t const start_ns = toNanos(world.tick);
        std::int64_t next_frame_ns = 0;
        BodyMotion motion;
        std::optional<BodyMotion> climb_target;
        bool climbing = true;
        bool landed = false;
        BodyMotion last_air_target;
        bool approached = false;
        while (toNanos(world.tick) - start_ns < k_fall_limit_ns) {
            if (climbing) world.agents.front().live.vitals.energy = suit::describe(suit).energy;
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map, nullptr, nullptr);
            std::int64_t const now_ns = toNanos(world.tick) - start_ns;
            if (now_ns < next_frame_ns) continue;
            next_frame_ns += k_frame_ns;
            PlayerState const& b = world.agents.front();
            WeaponAim const aim = weaponAimOf(b);
            LegSwingInput const input = swingInput(b, map);
            motion = resolveBodyMotion(hold, b, aim, toNanos(world.tick), {}, input);
            pruneBodyMotionHold(hold);
            if (climbing && now_ns >= k_climb_ns) {
                ASSERT_FALSE(b.live.body.grounded);
                for (FootStep const& foot : {motion.left_foot, motion.right_foot}) {
                    EXPECT_LT(foot.forward, 0.0 * mm);
                    EXPECT_GT(foot.pitch, 0.0);
                }
                climb_target = bodyMotionTarget(b, aim, {}, 0.0, std::nullopt, input);
                climbing = false;
                in.controls.jet_held = false;
                in.controls.thrust_z = 0;
                continue;
            }
            if (climbing) continue;
            if (b.live.body.grounded) {
                landed = true;
                double const swing_size = stepSizeMm(climb_target->right_foot);
                ASSERT_GT(swing_size, 0.0);
                for (auto const [drawn, settled] :
                     {std::pair{motion.left_foot, last_air_target.left_foot},
                      std::pair{motion.right_foot, last_air_target.right_foot}}) {
                    EXPECT_LE(stepDistanceMm(drawn, settled), 0.1 * swing_size)
                        << "swing step " << swing_size << " mm";
                }
                break;
            }
            approached = approached || input.near_surface;
            // The flight target under the held keys (their lean included): the pose the legs must
            // be back in by touchdown.
            last_air_target = bodyMotionTarget(b, aim, {}, 0.0, std::nullopt, input);
        }
        EXPECT_TRUE(landed);
        EXPECT_TRUE(approached);
    }
}

}  // namespace
}  // namespace unbound
