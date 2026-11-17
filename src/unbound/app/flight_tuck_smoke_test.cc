// The flight tuck end to end: an agent of each suit jets straight up through stepWorld while it
// moves forward at the flight lean's full speed; its body motion is resolved per 10 ms frame as a
// renderer resolves it. The drawn motion reaches the full tuck of the largest lean, and
// thrusterPodPoses with the table of the drawn tuck's step fires every main the tuck gain's claim
// covers at that lean.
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
#include "unbound/modelling/suit/suit_geometry.hpp"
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
constexpr std::int64_t k_run_ns = 1'500'000'000;
constexpr std::uint64_t k_agent = 1;

// Whether `k_flight_tuck_gain`'s claim covers a main of role `r` at forward lean `lean`: every
// main, but the upper mains only up to 12.5 degrees (the rest pack blocks them above).
bool promisedDown(ThrusterRole r, double lean) {
    if (r == ThrusterRole::k_main_upper) return lean <= 12.5 * std::numbers::pi / 180.0 + 1e-9;
    return r == ThrusterRole::k_main_lower || r == ThrusterRole::k_main_lower_outer ||
           r == ThrusterRole::k_main_rear;
}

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

// Under free heading the view's heading is +y. Each tick the test holds the forward speed at
// k_air_lean_full_speed and the energy full (drag and the jets' drain are not under test) and
// jets straight up (thrust_z only, no move keys).
TEST(FlightTuckSmokeTest, JettingUpAtFullForwardSpeedTheDrawnLegsTuckAndEveryMainFires) {
    GameMap const map = wideFlatFloor();
    std::int32_t const full_mm_s =
        static_cast<std::int32_t>(k_air_lean_full_speed.numerical_value_in(mm / s));
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        WorldState world;
        world.rules.constraint = freeHeading();
        world.agents.push_back(flyer(suit));
        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(std::numbers::pi / 2.0);
        in.controls.jet_held = true;
        in.controls.thrust_z = 1;
        BodyMotionHold hold;
        std::int64_t next_frame_ns = 0;
        std::int64_t const start_ns = toNanos(world.tick);
        BodyMotion motion;
        while (toNanos(world.tick) - start_ns < k_run_ns) {
            PlayerState& a = world.agents.front();
            a.live.body.velocity.x = 0 * mm / s;
            a.live.body.velocity.y = full_mm_s * mm / s;
            a.live.vitals.energy = suit::describe(suit).energy;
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
        EXPECT_NEAR(motion.root_pitch, k_air_lean_max, 1.0 * std::numbers::pi / 180.0);
        double const full_tuck = flightTuck(k_air_lean_max);
        double const drawn = flightTuckOf(suit, motion);
        EXPECT_NEAR(drawn, full_tuck, 1.0 * std::numbers::pi / 180.0);

        ThrusterClearance const table = buildThrusterClearance(
            suit, thrusterTuckStep(drawn), MilliMeterF64{k_thruster_flame_length});
        render::ThrusterPodPoses const poses =
            render::thrusterPodPoses(last, AgentPresentation{}, weaponAimOf(last), motion, table);
        std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
        for (std::size_t i = 0; i < poses.count; ++i) {
            if (promisedDown(specs[i].role, motion.root_pitch))
                EXPECT_TRUE(poses.pods[i].firing) << "pod " << i;
        }
    }
}

}  // namespace
}  // namespace unbound
