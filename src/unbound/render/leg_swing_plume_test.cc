/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The leg swing against the thrusters it follows: steeredJetDirection (animation/leg_swing.hpp) is
// the direction a dark, pre-aimed suit's thrusterDemand points against, so legs and pre-aim agree;
// and how far the flames of the swung, jetting suit reach into its legs is logged (measured, not
// promised).
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <string>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/leg_swing.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_tuck.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/rules.hpp"

namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

using V = Vec3<double>;

// Every combination of move keys and jet/thrust that steers somewhere.
std::array<HeldControls, 8> steeringKeys() {
    return {HeldControls{.move_forward = true},
            HeldControls{.move_right = true, .move_forward = true},
            HeldControls{.move_left = true},
            HeldControls{.move_back = true, .jet_held = true, .thrust_z = 1},
            HeldControls{.jet_held = true, .thrust_z = 1},
            HeldControls{.jet_held = true, .thrust_z = -1},
            HeldControls{.move_right = true, .move_back = true, .jet_held = true, .thrust_z = -1},
            HeldControls{.move_forward = true, .thrust_z = 1}};
}

TEST(LegSwingPreAimTest, ADarkPreAimedSuitExhaustsAgainstTheSteeredJetDirection) {
    Slice slice;
    slice.direction = Vec3d{0.6, -0.8, 0.0};
    for (MovementConstraint const& constraint : {freeHeading(), MovementConstraint{slice}}) {
        for (std::uint16_t const yaw : {std::uint16_t{0}, yawToQuantum(2.1)}) {
            for (HeldControls const& held : steeringKeys()) {
                PlayerState state;
                state.spawn.suit_type = suit::SuitType::k_medium;
                state.live.look.held = held;
                state.live.look.view_yaw = yaw;
                V const d = steeredJetDirection(state, constraint);
                double const n = std::sqrt(dot(d, d));
                ThrusterDemand const demand =
                    thrusterDemand(state, AgentPresentation{}, V{0.0, 0.0, 1.0}, constraint);
                if (n == 0.0) {
                    EXPECT_FALSE(demand.aimed);
                    continue;
                }
                ASSERT_TRUE(demand.aimed);
                EXPECT_FALSE(demand.lit);
                EXPECT_NEAR(demand.exhaust.x, -d.x / n, 1e-12);
                EXPECT_NEAR(demand.exhaust.y, -d.y / n, 1e-12);
                EXPECT_NEAR(demand.exhaust.z, -d.z / n, 1e-12);
            }
        }
    }
}

bool legPart(BodyPartKind kind) {
    return kind == BodyPartKind::k_hip_joint || kind == BodyPartKind::k_thigh ||
           kind == BodyPartKind::k_knee_joint || kind == BodyPartKind::k_shin ||
           kind == BodyPartKind::k_ankle_joint || kind == BodyPartKind::k_foot;
}

// Each suit jetting up and along each of the eight move directions at view yaw 0 and pitch 0,
// legs swung by the target: the deepest flame sample (every 10 mm along each firing pod's axis,
// out to the flame length) inside a drawn leg part is logged.
TEST(LegSwingPlumeTest, FlamesIntoSwungLegsAreLogged) {
    double const flame_mm = MilliMeterF64{k_thruster_flame_length}.numerical_value_in(mm);
    for (suit::SuitType const suit : k_suits) {
        double deepest = 0.0;
        std::string where = "none";
        for (int k = 0; k < 8; ++k) {
            double const a = k * std::numbers::pi / 4.0;
            PlayerState state;
            state.spawn.suit_type = suit;
            state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 10'000 * mm};
            state.live.body.grounded = false;
            HeldControls held{.jet_held = true, .thrust_z = 1};
            held.move_right = std::cos(a) > 0.1;
            held.move_left = std::cos(a) < -0.1;
            held.move_forward = std::sin(a) > 0.1;
            held.move_back = std::sin(a) < -0.1;
            state.live.look.held = held;
            V const d = steeredJetDirection(state, freeHeading());
            state.live.body.jetting = true;
            state.live.body.jet_thrust_dir = d * (1.0 / std::sqrt(dot(d, d)));
            V const frame = aimDirFromYawPitch(0.0, 0.0);
            WeaponAim const aim =
                weaponAim(state, eyePoint(state) + frame * (10'000.0 * mm), frame);
            BodyMotion const motion =
                bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, LegSwingInput{.steer = d});
            ThrusterClearance const table =
                buildThrusterClearance(suit, thrusterTuckStep(flightTuckOf(suit, motion)),
                                       MilliMeterF64{k_thruster_flame_length});
            ThrusterPodPoses const pods =
                thrusterPodPoses(state, AgentPresentation{}, aim, motion, table);
            BodyPartPoses const body =
                posedBodyPartPoses(state, aim, tickFromNanos(1'000'000'000), motion);
            for (std::size_t i = 0; i < pods.count; ++i) {
                if (!pods.pods[i].firing) continue;
                for (double t = 0.0; t <= flame_mm; t += 10.0) {
                    V const p = pods.pods[i].center_mm + pods.pods[i].axis * t;
                    for (std::size_t j = 0; j < body.count; ++j) {
                        if (!legPart(body.parts[j].kind)) continue;
                        double const depth =
                            -posedBodyPartOutsideMm(state, BodyLayer::k_drawn, body.parts[j],
                                                    Vec3<Length>{p.x * mm, p.y * mm, p.z * mm});
                        if (depth > deepest) {
                            deepest = depth;
                            where = "move " + std::to_string(k * 45) + " deg, pod " +
                                    std::to_string(i) + ", part kind " +
                                    std::to_string(static_cast<int>(body.parts[j].kind));
                        }
                    }
                }
            }
        }
        std::printf("[measured] %s flame into swung legs %.2f mm (%s)\n",
                    std::string(suit::name(suit)).c_str(), deepest, where.c_str());
        EXPECT_TRUE(std::isfinite(deepest));
    }
}

}  // namespace
}  // namespace unbound::render
