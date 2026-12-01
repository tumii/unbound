/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Jetting straight back end to end: an airborne agent of each suit holds jet and back (no up or
// down) through stepWorld at several view pitches; its body motion is resolved per 10 ms frame as
// a renderer resolves it. thrusterPodPoses with the table of the drawn tuck's step fires both
// shoulder orbs, for the resolved motion and for applyLookPose of it.
#include <gtest/gtest.h>

#include <cstdint>
#include <numbers>
#include <span>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_frame_ns = 10'000'000;
constexpr std::int64_t k_run_ns = 1'200'000'000;
constexpr std::uint64_t k_agent = 1;

PlayerState flyer(suit::SuitType suit) {
    PlayerState agent;
    agent.spawn.agent_id = k_agent;
    agent.spawn.suit_type = suit;
    agent.live.vitals.energy = suit::describe(suit).energy;
    agent.live.vitals.armor = suit::describe(suit).armor;
    agent.live.body.grounded = false;
    agent.live.body.position = Vec3Point<ExactLength>{0 * mm, -20'000 * mm, 30'000 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    return agent;
}

int litShoulders(PlayerState const& agent, BodyMotion const& motion,
                 ThrusterClearance const& table) {
    render::ThrusterPodPoses const poses =
        render::thrusterPodPoses(agent, AgentPresentation{}, weaponAimOf(agent), motion, table);
    std::span<ThrusterGeometry const> const specs = suitThrusters(agent.spawn.suit_type);
    int lit = 0;
    for (std::size_t i = 0; i < poses.count; ++i) {
        if (specs[i].role == ThrusterRole::k_shoulder && poses.pods[i].firing) ++lit;
    }
    return lit;
}

// Under free heading the view's heading is +y; each tick the energy is refilled (the jets' drain
// is not under test).
TEST(ShoulderPassSmokeTest, JettingStraightBackFiresBothShouldersAtEveryViewPitch) {
    GameMap const map = wideFlatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (double const pitch_deg : {-40.0, -15.0, 0.0, 20.0}) {
            SCOPED_TRACE(testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
            double const pitch = pitch_deg * std::numbers::pi / 180.0;
            WorldState world;
            world.rules.constraint = freeHeading();
            world.agents.push_back(flyer(suit));
            PlayerInputState in;
            in.controls.view_yaw = yawToQuantum(std::numbers::pi / 2.0);
            in.controls.view_pitch = pitchToQuantum(pitch);
            in.controls.jet_held = true;
            in.controls.move_back = true;
            in.controls.thrust_z = 0;
            BodyMotionHold hold;
            std::int64_t next_frame_ns = 0;
            std::int64_t const start_ns = toNanos(world.tick);
            BodyMotion motion;
            while (toNanos(world.tick) - start_ns < k_run_ns) {
                world.agents.front().live.vitals.energy = suit::describe(suit).energy;
                in.controls.tick = world.tick + k_physics_tick_ns * ns;
                WorldInput wi;
                wi.agent_inputs.push_back(AgentInput(in));
                world = stepWorld(world, wi, map, nullptr, nullptr);
                std::int64_t const now_ns = toNanos(world.tick) - start_ns;
                if (now_ns < next_frame_ns) continue;
                next_frame_ns += k_frame_ns;
                PlayerState const& b = world.agents.front();
                ASSERT_FALSE(b.live.body.grounded);
                motion = resolveBodyMotion(hold, b, weaponAimOf(b), toNanos(world.tick));
                pruneBodyMotionHold(hold);
            }
            PlayerState const& last = world.agents.front();
            ASSERT_TRUE(last.live.body.jetting);
            ThrusterClearance const table =
                buildThrusterClearance(suit, thrusterTuckStep(flightTuckOf(suit, motion)),
                                       MilliMeterF64{k_thruster_flame_length});
            EXPECT_EQ(litShoulders(last, motion, table), 2) << "third-person motion";
            EXPECT_EQ(litShoulders(last, applyLookPose(motion, pitch), table), 2)
                << "applyLookPose";
        }
    }
}

}  // namespace
}  // namespace unbound
