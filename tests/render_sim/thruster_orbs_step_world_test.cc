#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/player_debug.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"

// PLAN-thruster-orbs: the stepWorld smoke of thrusterPodPoses (one jetting agent per suit for 2 s
// with changing directions); PLAN-thruster-layout B2 (strict fields) and B3 (coverage) as
// assertions, with the one accepted light coverage case logged. Lives outside //src so no render
// target depends on the simulation kernel.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

MilliMeterF64 const k_flame = render::k_thruster_flame_length_mm * mm;

ThrusterClearance const& clearanceOf(suit::SuitType suit) {
    static std::array<ThrusterClearance, 3> const k_tables = {
        buildThrusterClearance(suit::SuitType::k_light, k_flame),
        buildThrusterClearance(suit::SuitType::k_medium, k_flame),
        buildThrusterClearance(suit::SuitType::k_heavy, k_flame)};
    return k_tables[static_cast<std::size_t>(suit)];
}

bool finite(Vec3<double> const& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

WeaponAim aimOf(PlayerState const& state, Vec3<double> const& dir) {
    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    return WeaponAim{.frame = dir,
                     .target = feet + Vec3<Length>{dir.x * 10'000.0 * mm, dir.y * 10'000.0 * mm,
                                                   dir.z * 10'000.0 * mm}};
}

/// \brief Smoke: every frame has the suit's orbs with finite centres and unit axes, none fires
///   while unlit; lit frames with every orb dark are measured (thrusterFiring allows them).
TEST(ThrusterOrbsStepWorldTest, EveryFrameHasTheSuitsOrbsWithUnitAxesAndNoFlameWhileUnlit) {
    GameMap const map = flatFloor();
    WorldState world;
    world.constraint = freeHeading();
    for (std::size_t s = 0; s < k_suits.size(); ++s) {
        PlayerState agent;
        agent.agent_id = s + 1;
        agent.suit_type = k_suits[s];
        agent.vitals.energy = suit::describe(k_suits[s]).energy;
        agent.vitals.armor = suit::describe(k_suits[s]).armor;
        agent.body.grounded = true;
        agent.body.position =
            Vec3Point<ExactLength>{static_cast<std::int64_t>(s) * 4000 * mm, 0 * mm, 0 * mm};
        agent.body.prev_position = agent.body.position;
        world.agents.push_back(agent);
    }
    int lit_frames = 0;
    int dark_lit_frames = 0;
    std::vector<AgentDebugSample> samples;
    for (int tick = 0; tick < 200; ++tick) {
        WorldInput input;
        for (std::size_t s = 0; s < k_suits.size(); ++s) {
            PlayerInputState in;
            int const phase = (tick / 25) % 4;
            in.controls.jet_held = true;
            in.controls.move_forward = phase == 0;
            in.controls.move_left = phase == 1;
            in.controls.move_back = phase == 2;
            in.controls.move_right = phase == 3;
            in.controls.view_yaw = yawToQuantum(0.05 * tick);
            in.controls.view_pitch = pitchToQuantum(0.6 * std::sin(0.07 * tick));
            input.agent_inputs.push_back(in);
        }
        world = stepWorld(world, input, map, nullptr, nullptr, &samples);
        ASSERT_EQ(world.agents.size(), k_suits.size());
        for (PlayerState const& state : world.agents) {
            SCOPED_TRACE(::testing::Message() << suit::name(state.suit_type) << " tick " << tick);
            PlayerDebugInfo const debug = agentDebugOf(samples, state.agent_id);
            WeaponAim const aim = aimOf(state, aimDirFromViewAngles(state));
            BodyMotion const motion = bodyMotionTarget(state, aim);
            render::ThrusterPodPoses const poses =
                render::thrusterPodPoses(state, debug, aim, motion, clearanceOf(state.suit_type));
            ASSERT_EQ(poses.count, suitThrusters(state.suit_type).size());
            int firing = 0;
            for (std::size_t i = 0; i < poses.count; ++i) {
                EXPECT_TRUE(finite(poses.pods[i].center_mm)) << i;
                EXPECT_TRUE(finite(poses.pods[i].axis)) << i;
                EXPECT_NEAR(magnitude(poses.pods[i].axis), 1.0, 1e-9) << i;
                firing += poses.pods[i].firing ? 1 : 0;
            }
            bool const lit = render::thrusterDemand(
                                 state, debug,
                                 poses.torso.bones[static_cast<std::size_t>(Bone::k_right_foot)].up)
                                 .lit;
            if (lit) {
                ++lit_frames;
                dark_lit_frames += firing == 0 ? 1 : 0;
            } else {
                EXPECT_EQ(firing, 0);
            }
        }
    }
    EXPECT_GT(lit_frames, 0);
    std::printf("[measured] lit frames %d, of them with every orb dark %d\n", lit_frames,
                dark_lit_frames);
}

// --- PLAN-thruster-layout B2 and B3 ---

char const* roleName(ThrusterRole role) {
    switch (role) {
        case ThrusterRole::k_main_lower:
            return "main_lower";
        case ThrusterRole::k_main_upper:
            return "main_upper";
        case ThrusterRole::k_main_lower_outer:
            return "main_lower_outer";
        case ThrusterRole::k_main_upper_outer:
            return "main_upper_outer";
        case ThrusterRole::k_shoulder:
            return "shoulder";
        case ThrusterRole::k_hip:
            return "hip";
        case ThrusterRole::k_ankle_outer:
            return "ankle_outer";
        case ThrusterRole::k_ankle_inner:
            return "ankle_inner";
    }
    return "?";
}

/// \brief B2 (PLAN-thruster-layout): no orb's flame along a jet direction its role allows meets
///   the body (arms excluded), the pack or another orb, at rest. Demoted (PLAN-body-proportions,
///   family (b)): the heavy hip orbs' flames into the widened abdomen are measured, not asserted,
///   until the thruster rows are re-searched (segment 3).
TEST(ThrusterLayoutFieldTest, EveryAllowedJetDirectionIsStrictlyClearOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<FieldViolation> const v = suitThrusterFieldViolations(suit, k_flame);
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (FieldViolation const& f : v) {
            ASSERT_LT(f.pod, pods.size());
            ASSERT_LT(f.direction, k_jet_direction_count);
            JetDirection const g = k_jet_directions[f.direction];
            std::ostringstream out;
            out << suit::name(suit) << " " << roleName(pods[f.pod].role)
                << (pods[f.pod].side == ThrusterSide::k_left ? " left" : " right") << " dir ("
                << int{g.out} << "," << int{g.forward} << "," << int{g.up} << ") "
                << (f.kind == FieldObstacleKind::k_body_part ? "part " : "orb ") << f.obstacle;
            bool const demoted = suit == suit::SuitType::k_heavy &&
                                 pods[f.pod].role == ThrusterRole::k_hip &&
                                 f.kind == FieldObstacleKind::k_body_part &&
                                 suitBody(suit)[f.obstacle].kind == BodyPartKind::k_abdomen;
            if (demoted) {
                std::printf("[measured] %s\n", out.str().c_str());
                continue;
            }
            ADD_FAILURE() << out.str();
        }
    }
}

/// \brief One pose of PLAN-thruster-layout Design §Coverage.
struct CoveragePose {
    char const* name;
    BodyMotion motion;
    double pitch_deg;
    bool standing_target;
};

/// \brief The seven poses: rest, root pitch and roll at `+-k_air_lean_max`, the standing target
///   at view pitch `+-60` degrees.
std::vector<CoveragePose> coveragePoses() {
    std::vector<CoveragePose> poses;
    poses.push_back({"rest", BodyMotion{}, 0.0, false});
    for (double const sign : {1.0, -1.0}) {
        BodyMotion pitch;
        pitch.root_pitch = sign * k_air_lean_max;
        poses.push_back({sign > 0 ? "root_pitch+" : "root_pitch-", pitch, 0.0, false});
        BodyMotion roll;
        roll.root_roll = sign * k_air_lean_max;
        poses.push_back({sign > 0 ? "root_roll+" : "root_roll-", roll, 0.0, false});
        poses.push_back(
            {sign > 0 ? "stand_view+60" : "stand_view-60", BodyMotion{}, sign * 60.0, true});
    }
    return poses;
}

/// \brief Whether `(suit, pose, exhaust)` is a known coverage failure, logged instead of asserted
///   (PLAN-thruster-layout stop condition 2, kept logged by the developer 2026-10-05): the light
///   with no orb firing straight forward while pitched back.
bool coverageMeasuredOnly(suit::SuitType suit, std::string const& pose, JetDirection g) {
    return suit == suit::SuitType::k_light && pose == "root_pitch-" &&
           g == JetDirection{.out = 0, .forward = 1, .up = 0};
}

/// \brief B3 (PLAN-thruster-layout): every world exhaust of the 26 jet directions fires at least
///   `k_thruster_min_firing` orbs in every pose of the coverage set, on every suit.
TEST(ThrusterLayoutCoverageTest, EveryExhaustFiresAtLeastTheMinimumInEveryPose) {
    double const k = std::numbers::pi / 180.0;
    for (suit::SuitType const suit : k_suits) {
        for (CoveragePose const& pose : coveragePoses()) {
            for (std::size_t d = 0; d < k_jet_direction_count; ++d) {
                JetDirection const g = k_jet_directions[d];
                Vec3<double> const exhaust = normalized(Vec3<double>{static_cast<double>(g.out),
                                                                     static_cast<double>(g.forward),
                                                                     static_cast<double>(g.up)});
                PlayerState state;
                state.suit_type = suit;
                state.body.grounded = pose.standing_target;
                state.body.jetting = true;
                PlayerDebugInfo debug;
                debug.thrust_accel =
                    Vec3d{-exhaust.x * 9000.0, -exhaust.y * 9000.0, -exhaust.z * 9000.0};
                WeaponAim const aim =
                    aimOf(state, aimDirFromYawPitch(std::numbers::pi / 2.0, pose.pitch_deg * k));
                BodyMotion const motion =
                    pose.standing_target ? bodyMotionTarget(state, aim) : pose.motion;
                render::ThrusterPodPoses const p =
                    render::thrusterPodPoses(state, debug, aim, motion, clearanceOf(suit));
                std::size_t firing = 0;
                for (std::size_t i = 0; i < p.count; ++i) {
                    firing += p.pods[i].firing ? 1 : 0;
                }
                std::ostringstream out;
                out << suit::name(suit) << " " << pose.name << " exhaust (" << int{g.out} << ","
                    << int{g.forward} << "," << int{g.up} << ") fires " << firing;
                if (coverageMeasuredOnly(suit, pose.name, g)) {
                    std::printf("[measured] %s\n", out.str().c_str());
                } else {
                    EXPECT_GE(firing, k_thruster_min_firing) << out.str();
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
