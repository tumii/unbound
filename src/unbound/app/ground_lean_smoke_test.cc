/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The on-foot lean end to end: an agent of each suit runs forward through stepWorld on a flat
// floor, then reverses; its body motion is resolved per 10 ms frame as a renderer resolves it.
// The body leans forward while running, the lean changes sign within 300 ms of the reversal, and
// a stance foot stays at the ground on every frame.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <numbers>
#include <utility>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr std::int64_t k_frame_ns = 10'000'000;
constexpr std::int64_t k_forward_ns = 1'500'000'000;
constexpr std::int64_t k_back_ns = 1'000'000'000;
constexpr std::int64_t k_sign_change_ns = 300'000'000;
constexpr std::uint64_t k_agent = 1;

PlayerState runner(suit::SuitType suit) {
    PlayerState agent;
    agent.spawn.agent_id = k_agent;
    agent.spawn.suit_type = suit;
    agent.live.vitals.energy = suit::describe(suit).energy;
    agent.live.vitals.armor = suit::describe(suit).armor;
    agent.live.body.grounded = true;
    agent.live.body.position = Vec3Point<ExactLength>{0 * mm, -20'000 * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    agent.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    return agent;
}

// Under free heading, forward and back move along the view's heading (+y). The start's lean
// between 200 and 400 ms is clearly above the lean at 1 s.
TEST(GroundLeanSmokeTest, TheBodyLeansIntoTheRunFlipsAfterAReversalAndKeepsStanceFeetDown) {
    GameMap const map = wideFlatFloor();
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        WorldState world;
        world.rules.constraint = freeHeading();
        world.agents.push_back(runner(suit));
        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(std::numbers::pi / 2.0);
        BodyMotionHold hold;
        std::int64_t next_frame_ns = 0;
        std::int64_t const start_ns = toNanos(world.tick);
        bool leaned_forward = false;
        std::int64_t flipped_after_ns = -1;
        int stance_feet = 0;
        double start_peak = 0.0;
        double at_one_second = 0.0;
        while (toNanos(world.tick) - start_ns < k_forward_ns + k_back_ns) {
            std::int64_t const since_ns = toNanos(world.tick) - start_ns;
            bool const forward = since_ns < k_forward_ns;
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            in.controls.move_forward = forward;
            in.controls.move_back = !forward;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            world = stepWorld(world, wi, map, nullptr, nullptr);
            std::int64_t const now_ns = toNanos(world.tick) - start_ns;
            if (now_ns < next_frame_ns) continue;
            next_frame_ns += k_frame_ns;

            PlayerState const& a = world.agents.front();
            ASSERT_TRUE(a.live.body.grounded);
            WeaponAim const aim = weaponAimOf(a);
            BodyMotion const m = resolveBodyMotion(hold, a, aim, toNanos(world.tick));
            pruneBodyMotionHold(hold);
            SCOPED_TRACE(::testing::Message() << "t " << now_ns);
            if (now_ns >= 200'000'000 && now_ns <= 400'000'000) {
                start_peak = std::max(start_peak, m.root_pitch);
            }
            if (now_ns == 1'000'000'000) at_one_second = m.root_pitch;
            if (forward && now_ns > k_forward_ns / 2) {
                EXPECT_GT(m.root_pitch, 0.0);
                leaned_forward = true;
            }
            if (!forward && flipped_after_ns < 0 && m.root_pitch < 0.0) {
                flipped_after_ns = now_ns - k_forward_ns;
            }
            SkeletonPose const rest = restSkeletonPose(a, aim.frame);
            SkeletonPose const posed = torsoSkeletonPose(a, aim.frame, m);
            for (auto const [foot, step] : {std::pair{Bone::k_left_foot, m.left_foot},
                                            std::pair{Bone::k_right_foot, m.right_foot}}) {
                if (step.lift != Length{} || m.foot_lift != Length{}) continue;
                ++stance_feet;
                EXPECT_QUANTITY_NEAR(rest.bones[toUnderlying(foot)].origin.z,
                                     posed.bones[toUnderlying(foot)].origin.z, 1e-3 * mm);
            }
        }
        EXPECT_TRUE(leaned_forward);
        EXPECT_GT(at_one_second, 0.0);
        EXPECT_GT(start_peak, at_one_second * 1.3);
        EXPECT_GE(flipped_after_ns, 0);
        EXPECT_LE(flipped_after_ns, k_sign_change_ns);
        EXPECT_GT(stance_feet, 0);
    }
}

}  // namespace
}  // namespace unbound
