// The gait end to end: an agent of each suit strafes left and right through stepWorld on a flat
// floor, its legs resolved as a renderer resolves them. On every frame the feet keep the gait's
// invariants; at each sideways turn at running speed the foot on the old travel side is down.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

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
constexpr std::int64_t k_strafe_leg_ns = 400'000'000;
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

void expectFootInvariants(FootStep const& step, double side, suit::SuitType suit, Speed speed) {
    EXPECT_LE(hypot(step.right, step.forward), legSweepRadius(suit) + 1e-6 * mm);
    EXPECT_GE(step.right * side, -1e-6 * mm);
    EXPECT_GE(step.lift, 0.0 * mm);
    EXPECT_GE(step.pitch, 0.0);
    EXPECT_LE(step.pitch, gaitToeOff(speed));
}

TEST(GaitSmokeTest, StrafingLeftAndRightTheFeetKeepTheirPlaceAndTheOuterFootIsDownAtEachTurn) {
    GameMap const map = flatFloor();
    // A strafe leg spends its start turning round, so it peaks short of the top speed.
    Speed const running = k_run_top_speed * 0.8;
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
        double peak_sideways = 0.0;
        double fastest = 0.0;
        int turns = 0;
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
            peak_sideways = std::max(peak_sideways, std::abs(sideways));
            fastest = std::max(fastest, peak_sideways);
            if (sideways * previous_sideways < 0.0 &&
                peak_sideways >= running.numerical_value_in(mm / s)) {
                ++turns;
                GaitFoot const outer =
                    previous_sideways > 0.0 ? GaitFoot::k_right : GaitFoot::k_left;
                EXPECT_TRUE(gait.feet[static_cast<std::size_t>(outer)].planted)
                    << "turn " << turns << " from " << previous_sideways;
                peak_sideways = 0.0;
            }
            if (sideways != 0.0) previous_sideways = sideways;
        }
        EXPECT_GE(turns, 3) << "fastest " << fastest << " mm/s";
    }
}

}  // namespace
}  // namespace unbound
