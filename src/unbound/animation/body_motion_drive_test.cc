/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/body_motion_drive.hpp against its Doxygen: crouchDrop's bounds, the
// target motion's input classes, the smoothing and the per-agent hold. Relations only; no angle,
// time or drop value of today's tables is asserted.
#include "src/unbound/animation/body_motion_drive.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/leg_swing.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/steer_lean.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// Yaw 0: the heading is +x and its right -y (detail::headingBasis), so velocities along them are
// exact in integer mm/s.
constexpr double k_yaw = 0.0;

PlayerState grounded(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    return state;
}

PlayerState airborne(suit::SuitType suit, double vx_mm_s, double vy_mm_s, double vz_mm_s = 0.0) {
    PlayerState state = grounded(suit);
    state.live.body.grounded = false;
    state.live.body.velocity =
        Vec3<ExactSpeed>{static_cast<std::int32_t>(std::lround(vx_mm_s)) * mm / s,
                         static_cast<std::int32_t>(std::lround(vy_mm_s)) * mm / s,
                         static_cast<std::int32_t>(std::lround(vz_mm_s)) * mm / s};
    return state;
}

WeaponAim aimAt(double pitch_deg) {
    Vec3<double> const frame = aimDirFromYawPitch(k_yaw, pitch_deg * k_deg);
    return WeaponAim{.frame = frame, .target = frame * (10'000.0 * mm)};
}

void expectSameMotion(BodyMotion const& expected, BodyMotion const& actual) {
    EXPECT_EQ(expected.root_pitch, actual.root_pitch);
    EXPECT_EQ(expected.root_roll, actual.root_roll);
    EXPECT_EQ(expected.torso_pitch, actual.torso_pitch);
    EXPECT_EQ(expected.head_pitch, actual.head_pitch);
    EXPECT_QUANTITY_EQ(expected.drop, actual.drop);
}

void expectMotionNear(BodyMotion const& expected, BodyMotion const& actual, double tolerance) {
    EXPECT_NEAR(expected.root_pitch, actual.root_pitch, tolerance);
    EXPECT_NEAR(expected.root_roll, actual.root_roll, tolerance);
    EXPECT_NEAR(expected.torso_pitch, actual.torso_pitch, tolerance);
    EXPECT_NEAR(expected.head_pitch, actual.head_pitch, tolerance);
    EXPECT_QUANTITY_NEAR(expected.drop, actual.drop, tolerance * mm);
}

// The head bone's world pitch under `motion`.
double headWorldPitch(PlayerState const& state, WeaponAim const& aim, BodyMotion const& motion) {
    Vec3<double> const f =
        torsoSkeletonPose(state, aim.frame, motion).bones[toUnderlying(Bone::k_head)].forward;
    return std::asin(std::clamp(f.z, -1.0, 1.0));
}

// --- crouchDrop ---

TEST(CrouchDropTest, IsPositiveIncreasingWithTheSuitAndAtMostTheCap) {
    for (suit::SuitType const suit : k_suits) {
        Length const drop = crouchDrop(suit);
        SCOPED_TRACE(suit::name(suit));
        EXPECT_GT(drop, 0.0 * mm);
        Length const cap =
            MilliMeterF64{suit::describe(suit).height} * k_crouch_drop_cap_percent / 100.0;
        EXPECT_LE(drop, cap);
    }
    EXPECT_LT(crouchDrop(suit::SuitType::k_light), crouchDrop(suit::SuitType::k_medium));
    EXPECT_LT(crouchDrop(suit::SuitType::k_medium), crouchDrop(suit::SuitType::k_heavy));
}

// --- bodyMotionTarget: the look ---

TEST(BodyMotionTargetTest, ALevelAimOnTheGroundWithoutSkisIsTheZeroMotion) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        expectSameMotion(BodyMotion{}, bodyMotionTarget(grounded(suit), aimAt(0.0)));
    }
}

// The look fields are `applyLookPose` of the aim's pitch applied to the other rules' motion, on
// the ground and leaning in the air.
TEST(BodyMotionTargetTest, TheLookFieldsAreApplyLookPoseOfTheAimsPitch) {
    for (suit::SuitType const suit : k_suits) {
        for (PlayerState const& state :
             {grounded(suit),
              airborne(suit, k_air_lean_full_speed.numerical_value_in(mm / s) / 2.0, 0.0)}) {
            for (double pitch_deg = -89.0; pitch_deg <= 89.0; pitch_deg += 1.0) {
                WeaponAim const aim = aimAt(pitch_deg);
                BodyMotion const motion = bodyMotionTarget(state, aim);
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
                expectSameMotion(applyLookPose(motion, std::asin(aim.frame.z)), motion);
            }
        }
    }
}

// The head bone's world pitch is the look's pitch wherever the neck limit does not clamp, whether
// the torso bends or the body leans forward (root_roll zero); standing it is the clamped look for
// every view pitch up to lookPose's F.
TEST(BodyMotionTargetTest, TheHeadsWorldPitchIsTheLooksPitchWhereTheNeckDoesNotClamp) {
    for (suit::SuitType const suit : k_suits) {
        for (PlayerState const& state :
             {grounded(suit),
              airborne(suit, k_air_lean_full_speed.numerical_value_in(mm / s) / 2.0, 0.0)}) {
            for (double pitch_deg = -89.0; pitch_deg <= 89.0; pitch_deg += 1.0) {
                WeaponAim const aim = aimAt(pitch_deg);
                BodyMotion const motion = bodyMotionTarget(state, aim);
                ASSERT_EQ(motion.root_roll, 0.0);
                double const theta = std::asin(aim.frame.z);
                double const unclamped = theta + motion.torso_pitch + motion.root_pitch;
                if (unclamped < -k_look_neck_down_limit || unclamped > k_look_neck_up_limit) {
                    continue;
                }
                EXPECT_NEAR(headWorldPitch(state, aim, motion), theta, 1e-9)
                    << suit::name(suit) << " pitch " << pitch_deg;
            }
        }
        PlayerState const standing = grounded(suit);
        // Every whole degree up to lookPose's F (kinematics/look_rig.hpp).
        double const lean_rate =
            k_look_lean_back_max / (k_aim_frame_max_elevation - k_look_bend_knee);
        double const high_deg =
            ((k_look_neck_up_limit - k_look_bend_knee * lean_rate) / (1.0 - lean_rate)) / k_deg;
        for (double pitch_deg = -89.0; pitch_deg <= high_deg; pitch_deg += 1.0) {
            WeaponAim const aim = aimAt(pitch_deg);
            EXPECT_NEAR(headWorldPitch(standing, aim, bodyMotionTarget(standing, aim)),
                        std::clamp(std::asin(aim.frame.z), -k_aim_frame_max_elevation,
                                   k_aim_frame_max_elevation),
                        1e-9)
                << suit::name(suit) << " standing, pitch " << pitch_deg;
        }
    }
}

// Standing, where a neck limit clamps (outside the follow range), the head holds that limit and
// its world pitch stays on the level side of the look's (within rounding), never moving against it.
TEST(BodyMotionTargetTest, PastTheFollowRangeTheHeadHoldsTheNeckLimit) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = grounded(suit);
        double previous = -std::numbers::pi;
        int clamped_up = 0;
        for (double pitch_deg = -89.0; pitch_deg <= 89.0; pitch_deg += 1.0) {
            WeaponAim const aim = aimAt(pitch_deg);
            BodyMotion const motion = bodyMotionTarget(state, aim);
            double const theta = std::asin(aim.frame.z);
            double const world = headWorldPitch(state, aim, motion);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
            EXPECT_GE(motion.head_pitch, -k_look_neck_down_limit);
            EXPECT_LE(motion.head_pitch, k_look_neck_up_limit);
            EXPECT_GE(world, previous - 1e-12);
            previous = world;
            double const unclamped = theta + motion.torso_pitch;
            if (unclamped > k_look_neck_up_limit) {
                ++clamped_up;
                EXPECT_EQ(motion.head_pitch, k_look_neck_up_limit);
                EXPECT_LT(world, theta + 1e-12);
            }
            // Looking down the neck limit is never reached without a backward lean.
            if (motion.root_pitch >= 0.0) EXPECT_GT(motion.head_pitch, -k_look_neck_down_limit);
        }
        EXPECT_GT(clamped_up, 0) << suit::name(suit);
    }
}

// --- bodyMotionTarget: the flags ---

// Each support flag alone puts the body on foot: no flight lean, the on-foot lean instead.
TEST(BodyMotionTargetTest, EachSupportFlagAloneReplacesTheFlightLeanByTheOnFootLean) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const flying =
            airborne(suit, k_air_lean_full_speed.numerical_value_in(mm / s) / 2.0,
                     -k_air_lean_full_speed.numerical_value_in(mm / s) / 2.0);
        BodyMotion const free = bodyMotionTarget(flying, aimAt(0.0));
        EXPECT_GT(free.root_pitch, 0.0) << suit::name(suit);
        EXPECT_GT(free.root_roll, 0.0) << suit::name(suit);
        for (int flag = 0; flag < 2; ++flag) {
            PlayerState state = flying;
            state.live.body.grounded = flag == 0;
            AgentPresentation presentation;
            presentation.structure_supported = flag == 1;
            BodyMotion const held = bodyMotionTarget(state, aimAt(0.0), presentation);
            detail::HeadingBasis const heading = detail::headingBasis(aimAt(0.0).frame);
            Vec3<double> const v{
                static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
                static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)), 0.0};
            GroundLean const on_foot = groundLean(v, v, heading.horizontal, heading.right, 0.0);
            EXPECT_EQ(held.root_pitch, on_foot.pitch) << suit::name(suit) << " flag " << flag;
            EXPECT_EQ(held.root_roll, on_foot.roll) << suit::name(suit) << " flag " << flag;
            EXPECT_EQ(held.feet_level, 1.0) << suit::name(suit) << " flag " << flag;
        }
    }
}

TEST(BodyMotionTargetTest, SkiingCrouchesByTheSuitsDropAndNotSkiingDoesNot) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = grounded(suit);
        EXPECT_QUANTITY_EQ(bodyMotionTarget(state, aimAt(10.0)).drop, 0.0 * mm);
        state.live.body.skiing = true;
        EXPECT_QUANTITY_EQ(bodyMotionTarget(state, aimAt(10.0)).drop, crouchDrop(suit));
    }
}

// --- bodyMotionTarget: the velocity ---

TEST(BodyMotionTargetTest, AirborneTheBodyLeansIntoItsHorizontalVelocity) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        // Heading +x, its right -y.
        auto const at = [&](double vx, double vy) {
            return bodyMotionTarget(airborne(suit, vx, vy), aimAt(0.0));
        };
        SCOPED_TRACE(suit::name(suit));
        BodyMotion const still = at(0.0, 0.0);
        EXPECT_EQ(still.root_pitch, 0.0);
        EXPECT_EQ(still.root_roll, 0.0);
        BodyMotion const forward = at(full / 2.0, 0.0);
        EXPECT_GT(forward.root_pitch, 0.0);
        EXPECT_EQ(forward.root_roll, 0.0);
        BodyMotion const backward = at(-full / 2.0, 0.0);
        EXPECT_LT(backward.root_pitch, 0.0);
        EXPECT_EQ(backward.root_roll, 0.0);
        BodyMotion const right = at(0.0, -full / 2.0);
        EXPECT_GT(right.root_roll, 0.0);
        EXPECT_EQ(right.root_pitch, 0.0);
        BodyMotion const left = at(0.0, full / 2.0);
        EXPECT_LT(left.root_roll, 0.0);
        EXPECT_EQ(left.root_pitch, 0.0);
        EXPECT_GT(at(full, 0.0).root_pitch, forward.root_pitch);
        EXPECT_NEAR(at(full, 0.0).root_pitch, k_air_lean_max, 1e-12);
        EXPECT_EQ(at(3.0 * full, 0.0).root_pitch, at(full, 0.0).root_pitch);
        EXPECT_EQ(at(-3.0 * full, 0.0).root_pitch, at(-full, 0.0).root_pitch);
        EXPECT_EQ(at(0.0, -3.0 * full).root_roll, at(0.0, -full).root_roll);
        EXPECT_EQ(at(0.0, 3.0 * full).root_roll, at(0.0, full).root_roll);
    }
}

TEST(BodyMotionTargetTest, VerticalVelocityAloneGivesNoLean) {
    for (suit::SuitType const suit : k_suits) {
        for (double const vz : {-30'000.0, 30'000.0}) {
            BodyMotion const m = bodyMotionTarget(airborne(suit, 0.0, 0.0, vz), aimAt(0.0));
            EXPECT_EQ(m.root_pitch, 0.0) << suit::name(suit);
            EXPECT_EQ(m.root_roll, 0.0) << suit::name(suit);
        }
    }
}

// The target depends on `state` only through the suit, the velocity and the four body flags.
TEST(BodyMotionTargetTest, OtherStateFieldsDoNotChangeTheTarget) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const base = airborne(suit, 7'000.0, 3'000.0, 1'000.0);
        PlayerState other = base;
        other.spawn.agent_id = 17;
        other.spawn.loadout.weapons = defaultLoadout(suit).weapons;
        other.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        other.live.arm.item = ArmItem::k_weapon;
        other.live.body.position = Vec3Point<ExactLength>{-5000 * mm, 9000 * mm, 40 * mm};
        for (double const pitch_deg : {-60.0, 0.0, 35.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
            expectSameMotion(bodyMotionTarget(base, aimAt(pitch_deg)),
                             bodyMotionTarget(other, aimAt(pitch_deg)));
        }
    }
}

// --- the waist under the standing target ---

// At every standing view pitch the waist is closed (torsoSkeletonPose's waist rule): the chest
// box's bottom edge away from the bend lies in the plane of the bent abdomen box's top face, the
// chest's bottom face turns into the abdomen from there, and the abdomen box's top edge on that
// side lies on or inside the chest box, so no gap opens between them.
TEST(BodyMotionTargetTest, StandingTheChestMeetsTheAbdomenWithoutAGapAtEveryPitch) {
    for (suit::SuitType const suit : k_suits) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        Skeleton const& skeleton = suitSkeleton(suit);
        FrameOffsetMm const j_abdomen = skeleton.joint[toUnderlying(Bone::k_abdomen)];
        FrameOffsetMm const j_chest = skeleton.joint[toUnderlying(Bone::k_chest)];
        PlayerState const state = grounded(suit);
        int bent = 0;
        for (int pitch_deg = -89; pitch_deg <= 89; ++pitch_deg) {
            WeaponAim const aim = aimAt(pitch_deg);
            BodyMotion const m = bodyMotionTarget(state, aim);
            if (m.torso_pitch == 0.0) continue;
            ++bent;
            double const side = m.torso_pitch > 0.0 ? 1.0 : -1.0;
            Length const a = MilliMeterF64{p.abdomen.half_forward} * side;
            Length const c = MilliMeterF64{p.chest.half_forward} * side;
            SkeletonPose const pose = torsoSkeletonPose(state, aim.frame, m);
            BoneFrame const& abdomen = pose.bones[toUnderlying(Bone::k_abdomen)];
            BoneFrame const& chest = pose.bones[toUnderlying(Bone::k_chest)];
            Vec3<Length> const top =
                bonePoint(abdomen, FrameOffsetMm{.right = j_chest.right - j_abdomen.right,
                                                 .forward = j_chest.forward - j_abdomen.forward,
                                                 .up = j_chest.up - j_abdomen.up});
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
            Vec3<Length> const chest_edge = chest.origin - chest.forward * c;
            EXPECT_QUANTITY_NEAR(dot(chest_edge - top, abdomen.up), 0.0 * mm, 1e-6 * mm);
            EXPECT_LE(dot(chest.origin + chest.forward * c - top, abdomen.up), 0.0 * mm);
            Vec3<Length> const rel = (top - abdomen.forward * a) - chest.origin;
            EXPECT_LE(abs(dot(rel, chest.forward)), abs(c) + 1e-6 * mm);
            EXPECT_GE(dot(rel, chest.up), -1e-6 * mm);
            EXPECT_LE(dot(rel, chest.up),
                      MilliMeterF64{p.shoulder_up - p.chest_joint_up} + 1e-6 * mm);
        }
        EXPECT_GT(bent, 0) << suit::name(suit);
    }
}

// --- approachBodyMotion ---

BodyMotion const k_from{.root_pitch = 0.1,
                        .root_roll = -0.2,
                        .torso_pitch = 0.3,
                        .head_pitch = -0.4,
                        .drop = 20.0 * mm};
BodyMotion const k_to{.root_pitch = -0.25,
                      .root_roll = 0.15,
                      .torso_pitch = 0.05,
                      .head_pitch = 0.6,
                      .drop = 130.0 * mm};

// Each field's remaining share of the way to the target, 1 at `current`, 0 at `target`.
std::array<double, 5> remaining(BodyMotion const& m) {
    return {(m.root_pitch - k_to.root_pitch) / (k_from.root_pitch - k_to.root_pitch),
            (m.root_roll - k_to.root_roll) / (k_from.root_roll - k_to.root_roll),
            (m.torso_pitch - k_to.torso_pitch) / (k_from.torso_pitch - k_to.torso_pitch),
            (m.head_pitch - k_to.head_pitch) / (k_from.head_pitch - k_to.head_pitch),
            (m.drop - k_to.drop).numerical_value_in(mm) /
                (k_from.drop - k_to.drop).numerical_value_in(mm)};
}

TEST(ApproachBodyMotionTest, EveryFieldApproachesMonotonicallyAndNeverPassesTheTarget) {
    double previous_max = 1.0;
    for (std::int64_t elapsed = 1'000'000; elapsed <= 2'000'000'000; elapsed *= 2) {
        std::array<double, 5> const r = remaining(approachBodyMotion(k_from, k_to, elapsed));
        double largest = 0.0;
        for (double const share : r) {
            EXPECT_GE(share, 0.0) << elapsed;
            EXPECT_LT(share, previous_max) << elapsed;
            largest = std::max(largest, share);
        }
        previous_max = largest;
    }
}

TEST(ApproachBodyMotionTest, TwoStepsEqualOneStepOfTheirSum) {
    for (auto const [a, b] : std::vector<std::pair<std::int64_t, std::int64_t>>{
             {16'666'667, 16'666'667}, {1'000'000, 250'000'000}, {90'000'000, 7'000'000}}) {
        BodyMotion const two = approachBodyMotion(approachBodyMotion(k_from, k_to, a), k_to, b);
        BodyMotion const one = approachBodyMotion(k_from, k_to, a + b);
        SCOPED_TRACE(::testing::Message() << a << " + " << b);
        expectMotionNear(one, two, 1e-9);
    }
}

TEST(ApproachBodyMotionTest, AVeryLongElapsedTimeReachesTheTarget) {
    expectMotionNear(k_to, approachBodyMotion(k_from, k_to, 1'000'000'000'000), 1e-9);
}

// --- resolveBodyMotion, heldBodyMotion, pruneBodyMotionHold ---

PlayerState agent(std::uint64_t id, double vx_mm_s) {
    PlayerState state = airborne(suit::SuitType::k_medium, vx_mm_s, 0.0);
    state.spawn.agent_id = id;
    return state;
}

constexpr std::int64_t k_t0 = 5'000'000'000;
constexpr std::int64_t k_frame = 16'666'667;

TEST(BodyMotionHoldTest, AFirstCallSnapsToTheTarget) {
    BodyMotionHold hold;
    PlayerState const state = agent(3, 12'000.0);
    expectSameMotion(bodyMotionTarget(state, aimAt(20.0)),
                     resolveBodyMotion(hold, state, aimAt(20.0), k_t0));
    expectSameMotion(bodyMotionTarget(state, aimAt(20.0)), heldBodyMotion(hold, 3));
}

TEST(BodyMotionHoldTest, ALaterCallApproachesTheNewTarget) {
    BodyMotionHold hold;
    BodyMotion const first = resolveBodyMotion(hold, agent(3, 0.0), aimAt(0.0), k_t0);
    BodyMotion const target = bodyMotionTarget(agent(3, 15'000.0), aimAt(0.0));
    BodyMotion const second =
        resolveBodyMotion(hold, agent(3, 15'000.0), aimAt(0.0), k_t0 + k_frame);
    expectMotionNear(approachBodyMotion(first, target, k_frame), second, 1e-12);
    EXPECT_GT(second.root_pitch, first.root_pitch);
    EXPECT_LT(second.root_pitch, target.root_pitch);
}

TEST(BodyMotionHoldTest, AnEarlierPoseTimeSnapsToTheTarget) {
    BodyMotionHold hold;
    static_cast<void>(resolveBodyMotion(hold, agent(3, 0.0), aimAt(0.0), k_t0));
    BodyMotion const target = bodyMotionTarget(agent(3, 15'000.0), aimAt(0.0));
    expectSameMotion(target, resolveBodyMotion(hold, agent(3, 15'000.0), aimAt(0.0), k_t0 - 1));
}

TEST(BodyMotionHoldTest, AGapBeyondTheSnapTimeSnapsAndOneAtItApproaches) {
    BodyMotionHold hold;
    static_cast<void>(resolveBodyMotion(hold, agent(3, 0.0), aimAt(0.0), k_t0));
    BodyMotion const target = bodyMotionTarget(agent(3, 15'000.0), aimAt(0.0));
    expectSameMotion(target, resolveBodyMotion(hold, agent(3, 15'000.0), aimAt(0.0),
                                               k_t0 + k_body_motion_snap_ns + 1));

    BodyMotionHold at_limit;
    BodyMotion const first = resolveBodyMotion(at_limit, agent(3, 0.0), aimAt(0.0), k_t0);
    expectMotionNear(
        approachBodyMotion(first, target, k_body_motion_snap_ns),
        resolveBodyMotion(at_limit, agent(3, 15'000.0), aimAt(0.0), k_t0 + k_body_motion_snap_ns),
        1e-12);
}

TEST(BodyMotionHoldTest, AnAgentNotResolvedSinceThePreviousPruneIsDropped) {
    BodyMotionHold hold;
    static_cast<void>(resolveBodyMotion(hold, agent(1, 15'000.0), aimAt(0.0), k_t0));
    static_cast<void>(resolveBodyMotion(hold, agent(2, 15'000.0), aimAt(0.0), k_t0));
    pruneBodyMotionHold(hold);
    EXPECT_NE(heldBodyMotion(hold, 1).root_pitch, 0.0);
    EXPECT_NE(heldBodyMotion(hold, 2).root_pitch, 0.0);
    static_cast<void>(resolveBodyMotion(hold, agent(1, 15'000.0), aimAt(0.0), k_t0 + k_frame));
    pruneBodyMotionHold(hold);
    EXPECT_NE(heldBodyMotion(hold, 1).root_pitch, 0.0);
    expectSameMotion(BodyMotion{}, heldBodyMotion(hold, 2));
    EXPECT_EQ(hold.count(2), 0u);
}

TEST(BodyMotionHoldTest, HeldBodyMotionOfAnUnknownAgentIsZeroAndCreatesNoEntry) {
    BodyMotionHold hold;
    expectSameMotion(BodyMotion{}, heldBodyMotion(hold, 42));
    EXPECT_TRUE(hold.empty());
}

// --- the stride and the attached state ---

PlayerState walking(suit::SuitType suit, double vx_mm_s, double vy_mm_s) {
    PlayerState state = airborne(suit, vx_mm_s, vy_mm_s);
    state.live.body.grounded = true;
    return state;
}

double minWalkMmS() { return k_walk_min_speed.numerical_value_in(mm / s); }

// A brisk run; the tests below need no particular speed, only one well above a walk.
double briskRunMmS() { return k_run_top_speed.numerical_value_in(mm / s) / 2.0; }

void expectNoStride(BodyMotion const& m) {
    EXPECT_EQ(m.left_foot, FootStep{});
    EXPECT_EQ(m.right_foot, FootStep{});
}

// Airborne feet carry no stride, only the flight rule's seated step for the motion's lean.
void expectFlightFeet(suit::SuitType suit, BodyMotion const& m) {
    FootStep const seated = flightTuckStep(suit, flightTuck(m.root_pitch));
    EXPECT_EQ(m.left_foot, seated);
    EXPECT_EQ(m.right_foot, seated);
}

BodyMotion withoutFeet(BodyMotion m) {
    m.left_foot = FootStep{};
    m.right_foot = FootStep{};
    return m;
}

void expectSameFoot(FootStep const& expected, FootStep const& actual) {
    EXPECT_QUANTITY_NEAR(expected.right, actual.right, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(expected.forward, actual.forward, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(expected.lift, actual.lift, 1e-9 * mm);
    EXPECT_NEAR(expected.pitch, actual.pitch, 1e-12);
}

Length footReach(BodyMotion const& m) {
    return std::max<Length>(hypot(m.left_foot.right, m.left_foot.forward) + m.left_foot.lift,
                            hypot(m.right_foot.right, m.right_foot.forward) + m.right_foot.lift);
}

// The gait sample `resolveBodyMotion` documents for `state` aiming along `aim`.
GaitSample sampleOf(PlayerState const& state, WeaponAim const& aim) {
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    return GaitSample{
        .velocity_mm_s =
            {static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
             static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)), 0.0},
        .heading_right = heading.right,
        .heading_forward = heading.horizontal,
        .on_foot = state.live.body.grounded && !state.live.body.skiing,
        .view_elevation = std::asin(aim.frame.z)};
}

TEST(BodyMotionTargetStrideTest, AtOrBelowTheMinimumSpeedTheLegsRestAndAboveItTheyStep) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        expectNoStride(bodyMotionTarget(walking(suit, minWalkMmS() - 1.0, 0.0), aimAt(0.0)));
        expectNoStride(bodyMotionTarget(walking(suit, minWalkMmS(), 0.0), aimAt(0.0)));
        BodyMotion const above =
            bodyMotionTarget(walking(suit, minWalkMmS() + 1.0, 0.0), aimAt(0.0));
        EXPECT_GT(above.right_foot.forward, 0.0 * mm);
        // Lift is 0 in stance, so read it in the swing: above the largest stance share.
        double const in_swing = (k_gait_stance_share_max + 1.0) / 2.0;
        EXPECT_GT(bodyMotionTarget(walking(suit, minWalkMmS() + 1.0, 0.0), aimAt(0.0), {}, in_swing)
                      .right_foot.lift,
                  0.0 * mm);
    }
}

// The right foot lands at the half sweep (shortened by the side-step factor 1 / sqrt(1 + 3 c^2),
// c the right component) times the travel direction's components along the
// heading and its right (yaw 0: heading +x, right -y).
TEST(BodyMotionTargetStrideTest, TheStrideFollowsTheTravelDirectionAgainstTheHeading) {
    struct Travel {
        double vx;
        double vy;
        double ahead;
        double right;
    };
    double const r = 1.0 / std::sqrt(2.0);
    for (suit::SuitType const suit : k_suits) {
        double const speed = std::round(briskRunMmS() / 2.0);
        for (Travel const& t : {Travel{speed, 0.0, 1.0, 0.0}, Travel{-speed, 0.0, -1.0, 0.0},
                                Travel{0.0, -speed, 0.0, 1.0}, Travel{0.0, speed, 0.0, -1.0},
                                Travel{3000.0, 3000.0, r, -r}}) {
            double const s_mm_s = std::hypot(t.vx, t.vy);
            Length const a =
                gaitHalfSweep(suit, s_mm_s * mm / s) / std::sqrt(1.0 + 3.0 * t.right * t.right);
            BodyMotion const m = bodyMotionTarget(walking(suit, t.vx, t.vy), aimAt(0.0));
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " v " << t.vx << "," << t.vy);
            EXPECT_QUANTITY_NEAR(m.right_foot.forward, a * t.ahead, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(m.right_foot.right, a * (t.right + std::abs(t.right)), 1e-6 * mm);
        }
    }
}

// Only a grounded suit off its skis steps: airborne, skiing and attached without the ground
// keep the legs still at any speed.
TEST(BodyMotionTargetStrideTest, AirborneSkiingOrAttachedSuppressTheStride) {
    for (suit::SuitType const suit : k_suits) {
        double const speed = briskRunMmS();
        PlayerState const walker = walking(suit, speed, -speed / 3.0);
        ASSERT_GT(bodyMotionTarget(walker, aimAt(0.0)).right_foot.forward, 0.0 * mm);
        PlayerState flying = walker;
        flying.live.body.grounded = false;
        PlayerState skiing = walker;
        skiing.live.body.skiing = true;
        AgentPresentation on_structure;
        on_structure.structure_supported = true;
        SCOPED_TRACE(suit::name(suit));
        BodyMotion const in_flight = bodyMotionTarget(flying, aimAt(10.0));
        EXPECT_GT(in_flight.root_pitch, 0.0);
        expectFlightFeet(suit, in_flight);
        for (auto const& [state, presentation] :
             {std::pair{skiing, AgentPresentation{}}, std::pair{flying, on_structure}}) {
            expectNoStride(bodyMotionTarget(state, aimAt(10.0), presentation));
        }
    }
}

// On a structure top, or skiing a face within the layer (grounded), any horizontal normal or
// a level face: the body does not lean onto it (on a structure top it takes only the on-foot
// lean of its velocity, skiing with no key the ski stance's zero lean), both stand on level feet,
// and the normal changes nothing in the target.
TEST(BodyMotionTargetStrideTest, AttachedTheBodyDoesNotLeanAndTheNormalChangesNothing) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        for (int flag = 0; flag < 2; ++flag) {
            PlayerState base = airborne(suit, full / 2.0, -full / 3.0, 500.0);
            AgentPresentation presentation;
            presentation.structure_supported = flag == 0;
            base.live.body.grounded = flag == 1;
            base.live.body.skiing = flag == 1;
            for (double const pitch_deg : {-60.0, 0.0, 40.0}) {
                BodyMotion const reference = bodyMotionTarget(base, aimAt(pitch_deg), presentation);
                for (int k = 0; k <= 8; ++k) {
                    PlayerState state = base;
                    state.live.body.ski_normal =
                        k == 8 ? Vec3<double>{0.0, 0.0, 1.0}
                               : Vec3<double>{std::cos(k * 45.0 * k_deg),
                                              std::sin(k * 45.0 * k_deg), 0.0};
                    BodyMotion const m = bodyMotionTarget(state, aimAt(pitch_deg), presentation);
                    SCOPED_TRACE(::testing::Message() << suit::name(suit) << " flag " << flag
                                                      << " normal " << k << " pitch " << pitch_deg);
                    GroundLean on_foot;
                    if (flag == 0) {
                        detail::HeadingBasis const heading =
                            detail::headingBasis(aimAt(pitch_deg).frame);
                        Vec3<double> const v{
                            static_cast<double>(
                                state.live.body.velocity.x.numerical_value_in(mm / s)),
                            static_cast<double>(
                                state.live.body.velocity.y.numerical_value_in(mm / s)),
                            0.0};
                        on_foot = groundLean(v, v, heading.horizontal, heading.right,
                                             std::asin(aimAt(pitch_deg).frame.z));
                    }
                    EXPECT_EQ(m.feet_level, 1.0);
                    EXPECT_EQ(m.root_pitch, on_foot.pitch);
                    EXPECT_EQ(m.root_roll, on_foot.roll);
                    expectSameMotion(reference, m);
                    expectNoStride(m);
                }
            }
        }
    }
}

// --- walksOnFoot, untaperedHalfStep, the structure top ---

// A grounded walker on a structure top whose `ski_normal` has z component `normal_z` (horizontal
// part along +y); walking support ignores the ski normal (the sim grounds a body on a walkable
// structure top, so `grounded` alone says it stands).
PlayerState onStructure(suit::SuitType suit, double normal_z) {
    PlayerState state = walking(suit, briskRunMmS(), 400.0);
    state.live.body.ski_normal =
        Vec3<double>{0.0, std::sqrt(std::max(0.0, 1.0 - normal_z * normal_z)), normal_z};
    return state;
}

TEST(WalksOnFootTest, AGroundedSuitOffItsSkisAboveTheMinimumSpeedWalks) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        EXPECT_TRUE(walksOnFoot(walking(suit, minWalkMmS() + 1.0, 0.0)));
        EXPECT_TRUE(walksOnFoot(walking(suit, 0.0, -(minWalkMmS() + 1.0))));
        EXPECT_FALSE(walksOnFoot(walking(suit, minWalkMmS(), 0.0)));
        EXPECT_FALSE(walksOnFoot(walking(suit, 0.0, 0.0)));
        PlayerState fast = walking(suit, 3000.0, 0.0);
        PlayerState flying = fast;
        flying.live.body.grounded = false;
        PlayerState skiing = fast;
        skiing.live.body.skiing = true;
        EXPECT_FALSE(walksOnFoot(flying));
        EXPECT_FALSE(walksOnFoot(skiing));
    }
}

TEST(WalksOnFootTest, VerticalVelocityAloneDoesNotWalk) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = walking(suit, 0.0, 0.0);
        state.live.body.velocity.z = 5000 * mm / s;
        EXPECT_FALSE(walksOnFoot(state)) << suit::name(suit);
    }
}

// Off a structure the attach normal plays no part.
TEST(WalksOnFootTest, TheNormalIsIgnoredOffAStructure) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = walking(suit, 3000.0, 0.0);
        for (double const z : {-1.0, 0.0, 1.0}) {
            state.live.body.ski_normal = Vec3<double>{0.0, std::sqrt(1.0 - z * z), z};
            EXPECT_TRUE(walksOnFoot(state)) << suit::name(suit) << " z " << z;
        }
    }
}

// On a walkable structure top the target is that of the same walker on terrain.
TEST(BodyMotionTargetStrideTest, OnAWalkableStructureTopTheSuitStridesAsOnTerrain) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const terrain = walking(suit, briskRunMmS(), 400.0);
        for (double const z : {1.0, k_walk_support_cos}) {
            PlayerState const top = onStructure(suit, z);
            for (double const pitch_deg : {-60.0, 0.0, 30.0, 55.0}) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " z " << z << " pitch " << pitch_deg);
                BodyMotion const expected = bodyMotionTarget(terrain, aimAt(pitch_deg));
                BodyMotion const m = bodyMotionTarget(top, aimAt(pitch_deg));
                EXPECT_NE(m.right_foot, FootStep{});
                expectSameMotion(expected, m);
                EXPECT_EQ(m.right_foot, expected.right_foot);
                EXPECT_EQ(m.left_foot, expected.left_foot);
            }
        }
    }
}

TEST(UntaperedHalfStepTest, IsZeroExactlyWhenTheSuitDoesNotWalk) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        EXPECT_GT(untaperedHalfStep(walking(suit, 3000.0, 0.0), aimAt(0.0)), 0.0 * mm);
        EXPECT_GT(untaperedHalfStep(onStructure(suit, 1.0), aimAt(0.0)), 0.0 * mm);
        EXPECT_QUANTITY_EQ(untaperedHalfStep(walking(suit, minWalkMmS(), 0.0), aimAt(0.0)),
                           0.0 * mm);
        PlayerState skiing = walking(suit, 3000.0, 0.0);
        skiing.live.body.skiing = true;
        EXPECT_QUANTITY_EQ(untaperedHalfStep(skiing, aimAt(0.0)), 0.0 * mm);
    }
}

// At any pitch it is the level value.
TEST(UntaperedHalfStepTest, IsTheLevelHalfStepAtEveryViewPitch) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const [vx, vy] : std::vector<std::pair<double, double>>{
                 {briskRunMmS() / 2.0, 0.0}, {1400.0, -900.0}, {0.0, 5000.0}}) {
            PlayerState const state = walking(suit, std::round(vx), std::round(vy));
            Length const at_level = untaperedHalfStep(state, aimAt(0.0));
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " v " << vx << "," << vy);
            double const speed = std::hypot(std::round(vx), std::round(vy));
            double const across = std::round(vy) / speed;
            EXPECT_QUANTITY_NEAR(
                at_level,
                gaitHalfSweep(suit, speed * mm / s) / std::sqrt(1.0 + 3.0 * across * across),
                1e-9 * mm);
            for (double const pitch_deg : {-89.0, -86.0, -45.0, 30.0, 55.0, 70.0, 89.0}) {
                EXPECT_QUANTITY_NEAR(untaperedHalfStep(state, aimAt(pitch_deg)), at_level,
                                     1e-9 * mm)
                    << pitch_deg;
            }
        }
    }
}

// --- resolveBodyMotion: the cadence bound ---

// View pitches strictly inside the up and down look tapers, in degrees.
std::array<double, 4> taperPitchesDeg() {
    double const up = k_walk_zero_look_up - k_walk_full_look_up;
    double const down = k_walk_zero_look_down - k_walk_full_look_down;
    return {(k_walk_full_look_up + up / 3.0) / k_deg,
            (k_walk_full_look_up + up * 2.0 / 3.0) / k_deg,
            -(k_walk_full_look_down + down / 3.0) / k_deg,
            -(k_walk_full_look_down + down * 2.0 / 3.0) / k_deg};
}

// View pitches where the look scale is 0, in degrees.
std::array<double, 3> zeroScalePitchesDeg() {
    return {(k_walk_zero_look_up + (std::numbers::pi / 2.0 - k_walk_zero_look_up) / 2.0) / k_deg,
            89.0, -89.0};
}

double phaseAfterOneFrame(PlayerState const& state, double pitch_deg) {
    BodyMotionHold hold;
    static_cast<void>(resolveBodyMotion(hold, state, aimAt(pitch_deg), k_t0));
    static_cast<void>(resolveBodyMotion(hold, state, aimAt(pitch_deg), k_t0 + k_frame));
    return hold.at(state.spawn.agent_id).gait.phase;
}

// Inside the look taper the steps shorten but the cadence stays that of the level look.
TEST(BodyMotionHoldStrideTest, InsideTheLookTaperTheCadenceIsThatOfTheLevelLook) {
    for (auto const [vx, vy] :
         std::vector<std::pair<double, double>>{{400.0, 0.0}, {1400.0, 300.0}, {0.0, 6000.0}}) {
        PlayerState const state = walking(suit::SuitType::k_medium, vx, vy);
        double const level = phaseAfterOneFrame(state, 0.0);
        ASSERT_GT(level, 0.0);
        for (double const pitch_deg : taperPitchesDeg()) {
            double const k = walkLookScale(std::asin(aimAt(pitch_deg).frame.z));
            ASSERT_GT(k, 0.0);
            ASSERT_LT(k, 1.0);
            EXPECT_NEAR(phaseAfterOneFrame(state, pitch_deg), level, 1e-9)
                << vx << "," << vy << " pitch " << pitch_deg;
        }
    }
}

// A rider skiing a steep face does not advance the phase; on a walkable top it does, at the
// terrain walker's cadence.
TEST(BodyMotionHoldStrideTest, OnAStructureTopThePhaseAdvancesAsOnTerrain) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState top = onStructure(suit, 1.0);
        top.spawn.agent_id = 4;
        PlayerState terrain = walking(suit, briskRunMmS(), 400.0);
        terrain.spawn.agent_id = 4;
        PlayerState steep = walking(suit, briskRunMmS(), 400.0);
        steep.spawn.agent_id = 4;
        steep.live.body.skiing = true;
        steep.live.body.ski_normal = Vec3<double>{0.0, 1.0, 0.0};
        SCOPED_TRACE(suit::name(suit));
        double const on_top = phaseAfterOneFrame(top, 0.0);
        EXPECT_GT(on_top, 0.0);
        EXPECT_NEAR(on_top, phaseAfterOneFrame(terrain, 0.0), 1e-12);
        EXPECT_EQ(phaseAfterOneFrame(steep, 0.0), 0.0);
    }
}

// --- walkLookScale ---

TEST(WalkLookScaleTest, IsOneInsideTheFullRangeAndZeroBeyondTheZeroBounds) {
    for (double const theta : {-k_walk_full_look_down, -0.5 * k_walk_full_look_down, 0.0,
                               0.5 * k_walk_full_look_up, k_walk_full_look_up}) {
        EXPECT_EQ(walkLookScale(theta), 1.0) << theta;
    }
    for (double const theta :
         {k_walk_zero_look_up, k_walk_zero_look_up + 1e-6, std::numbers::pi / 2,
          -k_walk_zero_look_down, -k_walk_zero_look_down - 1e-6, -std::numbers::pi / 2}) {
        EXPECT_NEAR(walkLookScale(theta), 0.0, 1e-12) << theta;
    }
}

TEST(WalkLookScaleTest, IsContinuousInTheUnitIntervalAndFallsTowardTheEnds) {
    ASSERT_LT(k_walk_full_look_up, k_walk_zero_look_up);
    ASSERT_LT(k_walk_full_look_down, k_walk_zero_look_down);
    constexpr double k_step = 1e-4;
    double const steepest = 1.0 / std::min(k_walk_zero_look_up - k_walk_full_look_up,
                                           k_walk_zero_look_down - k_walk_full_look_down);
    double previous = walkLookScale(-std::numbers::pi / 2);
    for (double theta = -std::numbers::pi / 2 + k_step; theta <= std::numbers::pi / 2;
         theta += k_step) {
        double const scale = walkLookScale(theta);
        EXPECT_GE(scale, 0.0) << theta;
        EXPECT_LE(scale, 1.0) << theta;
        EXPECT_LE(std::abs(scale - previous), steepest * k_step * (1.0 + 1e-6)) << theta;
        // Rising toward the full range from below, falling from it above.
        if (theta < 0.0) EXPECT_GE(scale, previous) << theta;
        if (theta > 0.0) EXPECT_LE(scale, previous) << theta;
        previous = scale;
    }
}

// The stride and the walking drop are scaled by walkLookScale: at the view pitch where the scale
// is zero a walker has neither; inside the full range it has walkDrop.
TEST(BodyMotionTargetStrideTest, TheStrideAndTheWalkingDropFollowTheLookScale) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = walking(suit, briskRunMmS() * 3.0, 0.0);
        BodyMotion const level = bodyMotionTarget(state, aimAt(0.0));
        EXPECT_QUANTITY_NEAR(level.drop, walkDrop(suit), 1e-9 * mm) << suit::name(suit);
        for (double const pitch_deg : {-86.0, -85.0, 55.0, 58.0}) {
            WeaponAim const aim = aimAt(pitch_deg);
            double const k = walkLookScale(std::asin(aim.frame.z));
            ASSERT_GT(k, 0.0);
            ASSERT_LT(k, 1.0);
            BodyMotion const m = bodyMotionTarget(state, aim);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
            EXPECT_QUANTITY_NEAR(m.drop, walkDrop(suit) * k, 1e-9 * mm);
            EXPECT_QUANTITY_NEAR(m.right_foot.forward, level.right_foot.forward * k, 1e-9 * mm);
        }
        for (double const pitch_deg : {-89.0, 70.0, 89.0}) {
            WeaponAim const aim = aimAt(pitch_deg);
            ASSERT_EQ(walkLookScale(std::asin(aim.frame.z)), 0.0);
            BodyMotion const m = bodyMotionTarget(state, aim);
            expectNoStride(m);
            EXPECT_QUANTITY_EQ(m.drop, 0.0 * mm);
        }
    }
}

// --- walkDrop ---

// Whether every stance position of `leg_foot` of the steady gait at the drop `drop` puts the foot
// on its target, the body upright (walkDrop is the knee bend of the unleaned stride).
bool stanceInReach(PlayerState const& state, Length drop, Bone leg_foot) {
    WeaponAim const aim = aimAt(0.0);
    BoneFrame const t =
        torsoSkeletonPose(state, aim.frame, BodyMotion{}).bones[toUnderlying(Bone::k_pelvis)];
    double const vx = static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s));
    double const speed = std::hypot(vx, vy);
    Vec3<double> const d{vx / speed, vy / speed, 0.0};
    double const stance =
        gaitStanceShare(state.spawn.suit_type, speed * mm / s,
                        GaitTravel{.right = dot(d, t.right), .forward = dot(d, t.forward)});
    bool const right = leg_foot == Bone::k_right_foot;
    for (int i = 0; i < 50; ++i) {
        double const u = stance * i / 50.0;
        double const phase = right ? u : (u >= 0.5 ? u - 0.5 : u + 0.5);
        BodyMotion m = bodyMotionTarget(state, aim, {}, phase);
        m.drop = drop;
        m.root_pitch = 0.0;
        m.root_roll = 0.0;
        FootStep const& step = right ? m.right_foot : m.left_foot;
        Vec3<Length> const target = torsoSkeletonPose(state, aim.frame, BodyMotion{.drop = drop})
                                        .bones[toUnderlying(leg_foot)]
                                        .origin +
                                    t.forward * step.forward + t.right * step.right +
                                    t.up * step.lift;
        Vec3<Length> const placed =
            torsoSkeletonPose(state, aim.frame, m).bones[toUnderlying(leg_foot)].origin;
        if (magnitude(placed - target) > 1e-6 * mm) return false;
    }
    return true;
}

TEST(WalkDropTest, IsAPositiveMultipleOfTenMm) {
    for (suit::SuitType const suit : k_suits) {
        Length const drop = walkDrop(suit);
        EXPECT_GT(drop, 0.0 * mm) << suit::name(suit);
        double const tens = drop.numerical_value_in(mm) / 10.0;
        EXPECT_EQ(tens, std::round(tens)) << suit::name(suit);
    }
}

// The longest stride bodyMotionTarget produces, in 16 travel directions: with walkDrop every
// stance target of both feet is within reach; 10 mm less leaves one out of reach somewhere. The
// target's drop is walkDrop unless the on-foot lean's level stance needs more.
TEST(WalkDropTest, IsTheSmallestTenMmStepThatKeepsEveryStanceTargetInReach) {
    for (suit::SuitType const suit : k_suits) {
        double const speed = briskRunMmS() * 3.0;
        bool short_misses = false;
        for (int k = 0; k < 16; ++k) {
            double const a = k * std::numbers::pi / 8.0;
            PlayerState const state = walking(suit, speed * std::cos(a), speed * std::sin(a));
            BodyMotion const target = bodyMotionTarget(state, aimAt(0.0));
            EXPECT_QUANTITY_NEAR(
                target.drop,
                std::max(walkDrop(suit), levelStanceDrop(state, aimAt(0.0).frame, target)),
                1e-9 * mm);
            for (Bone const foot : {Bone::k_right_foot, Bone::k_left_foot}) {
                EXPECT_TRUE(stanceInReach(state, walkDrop(suit), foot))
                    << suit::name(suit) << " direction " << k << " foot " << toUnderlying(foot);
                if (!stanceInReach(state, walkDrop(suit) - 10.0 * mm, foot)) short_misses = true;
            }
        }
        EXPECT_TRUE(short_misses) << suit::name(suit) << ": 10 mm less keeps every stance in reach";
    }
}

// --- approachBodyMotion: the stride fields ---

TEST(ApproachBodyMotionStrideTest, TheFeetApproachLikeTheOtherFields) {
    BodyMotion from = k_from;
    from.right_foot = {.right = -40.0 * mm, .forward = 120.0 * mm, .lift = 10.0 * mm, .pitch = 0.2};
    BodyMotion to = k_to;
    to.right_foot = {.right = 80.0 * mm, .forward = -60.0 * mm, .lift = 50.0 * mm, .pitch = 0.6};
    for (std::int64_t const elapsed :
         {std::int64_t{-5}, std::int64_t{0}, k_frame, std::int64_t{400'000'000}}) {
        BodyMotion const m = approachBodyMotion(from, to, elapsed);
        SCOPED_TRACE(elapsed);
        double const share = (m.root_pitch - from.root_pitch) / (to.root_pitch - from.root_pitch);
        for (auto const field : {&FootStep::right, &FootStep::forward, &FootStep::lift}) {
            EXPECT_QUANTITY_NEAR(
                m.right_foot.*field,
                from.right_foot.*field + (to.right_foot.*field - from.right_foot.*field) * share,
                1e-9 * mm);
        }
        EXPECT_NEAR(m.right_foot.pitch,
                    from.right_foot.pitch + (to.right_foot.pitch - from.right_foot.pitch) * share,
                    1e-9);
    }
}

// --- resolveBodyMotion: the phase ---

PlayerState walker(std::uint64_t id, double vx_mm_s, double vy_mm_s = 0.0) {
    PlayerState state = walking(suit::SuitType::k_medium, vx_mm_s, vy_mm_s);
    state.spawn.agent_id = id;
    return state;
}

// The phase advance of the gait for `state` over `elapsed_ns`, before wrapping.
double phaseAdvance(PlayerState const& state, std::int64_t elapsed_ns) {
    double const speed =
        std::hypot(static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
                   static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)));
    return gaitCadence(state.spawn.suit_type, speed * mm / s) *
           (static_cast<double>(elapsed_ns) * 1e-9);
}

// `state`'s gait phase after resolving it at `pose_ns`.
double resolvedPhase(BodyMotionHold& hold, PlayerState const& state, std::int64_t pose_ns) {
    static_cast<void>(resolveBodyMotion(hold, state, aimAt(0.0), pose_ns));
    return hold.at(state.spawn.agent_id).gait.phase;
}

TEST(BodyMotionHoldStrideTest, AFirstCallAndASnapGiveThePhaseZero) {
    BodyMotionHold hold;
    PlayerState const state = walker(3, 1400.0, 300.0);
    EXPECT_EQ(resolvedPhase(hold, state, k_t0), 0.0);
    EXPECT_GT(resolvedPhase(hold, state, k_t0 + k_frame), 0.0);
    EXPECT_EQ(resolvedPhase(hold, state, k_t0 + k_frame + k_body_motion_snap_ns + 1), 0.0);
    EXPECT_EQ(resolvedPhase(hold, state, k_t0), 0.0);
}

TEST(BodyMotionHoldStrideTest, ThePhaseAdvancesAtTheCadence) {
    for (auto const [vx, vy] : std::vector<std::pair<double, double>>{
             {400.0, 0.0}, {1400.0, 300.0}, {-900.0, 0.0}, {0.0, 6000.0}}) {
        BodyMotionHold hold;
        PlayerState const state = walking(suit::SuitType::k_medium, vx, vy);
        static_cast<void>(resolveBodyMotion(hold, state, aimAt(0.0), k_t0));
        double const expected = phaseAdvance(state, k_frame);
        ASSERT_LT(expected, 1.0);
        double const phase = resolvedPhase(hold, state, k_t0 + k_frame);
        EXPECT_NEAR(phase, expected, 1e-9) << vx << "," << vy;
        double const again = resolvedPhase(hold, state, k_t0 + 2 * k_frame);
        EXPECT_NEAR(again, 2.0 * expected - std::floor(2.0 * expected), 1e-9) << vx << "," << vy;
    }
}

TEST(BodyMotionHoldStrideTest, ThePhaseWrapsIntoTheUnitInterval) {
    BodyMotionHold hold;
    PlayerState const state = walker(3, 6000.0);
    static_cast<void>(resolveBodyMotion(hold, state, aimAt(0.0), k_t0));
    std::int64_t const elapsed = k_body_motion_snap_ns;
    double const advance = phaseAdvance(state, elapsed);
    ASSERT_GT(advance, 1.0);
    double const phase = resolvedPhase(hold, state, k_t0 + elapsed);
    EXPECT_GE(phase, 0.0);
    EXPECT_LT(phase, 1.0);
    EXPECT_NEAR(phase, advance - std::floor(advance), 1e-9);
    // Every tick of a long walk stays in [0, 1).
    double previous = phase;
    int wraps = 0;
    for (int t = 1; t <= 600; ++t) {
        double const p = resolvedPhase(hold, state, k_t0 + elapsed + t * k_frame);
        EXPECT_GE(p, 0.0);
        EXPECT_LT(p, 1.0);
        if (p < previous) ++wraps;
        previous = p;
    }
    EXPECT_GT(wraps, 0);
}

TEST(BodyMotionHoldStrideTest, StandingThePhaseStopsAdvancing) {
    BodyMotionHold hold;
    static_cast<void>(resolveBodyMotion(hold, walker(3, 1400.0), aimAt(0.0), k_t0));
    ASSERT_GT(resolvedPhase(hold, walker(3, 1400.0), k_t0 + k_frame), 0.0);
    constexpr int k_lag_done_frames = 200;
    double const stopped = resolvedPhase(hold, walker(3, 0.0), k_t0 + k_lag_done_frames * k_frame);
    for (int t = 1; t < 40; ++t) {
        EXPECT_EQ(resolvedPhase(hold, walker(3, 0.0), k_t0 + (k_lag_done_frames + t) * k_frame),
                  stopped);
    }
}

// --- bodyMotionTarget's stride_phase ---

TEST(BodyMotionTargetStrideTest, WalkingFeetFollowTheStridePhaseAndNothingElseDoes) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = walking(suit, 6000.0, -2000.0);
        double const speed = std::hypot(6000.0, 2000.0);
        GaitTravel const travel{.right = 2000.0 / speed, .forward = 6000.0 / speed};
        double const theta = std::asin(aimAt(10.0).frame.z);
        BodyMotion const base = withoutFeet(bodyMotionTarget(state, aimAt(10.0)));
        for (int i = 0; i < 16; ++i) {
            double const phase = i / 16.0;
            BodyMotion const m = bodyMotionTarget(state, aimAt(10.0), {}, phase);
            expectSameFoot(
                steadyFootStep(suit, GaitFoot::k_left, travel, speed * mm / s, phase, theta),
                m.left_foot);
            expectSameFoot(
                steadyFootStep(suit, GaitFoot::k_right, travel, speed * mm / s, phase, theta),
                m.right_foot);
            EXPECT_EQ(withoutFeet(m), base);
        }
    }
}

TEST(BodyMotionTargetStrideTest, NotWalkingTheStridePhaseDoesNotMoveTheFeet) {
    PlayerState const standing = grounded(suit::SuitType::k_medium);
    PlayerState const flying = airborne(suit::SuitType::k_medium, 6000.0, 0.0);
    PlayerState skiing = walking(suit::SuitType::k_medium, 6000.0, 0.0);
    skiing.live.body.skiing = true;
    for (PlayerState const& state : {standing, skiing}) {
        for (int i = 0; i < 16; ++i) {
            expectNoStride(bodyMotionTarget(state, aimAt(0.0), {}, i / 16.0));
        }
    }
    for (int i = 0; i < 16; ++i) {
        expectFlightFeet(suit::SuitType::k_medium,
                         bodyMotionTarget(flying, aimAt(0.0), {}, i / 16.0));
    }
}

// --- resolveBodyMotion: the feet ---

TEST(BodyMotionHoldFeetTest, AFirstCallASnapAndATimeBackwardGiveTheTargetsFeetAtPhaseZero) {
    PlayerState const state = walker(3, 6000.0, 1000.0);
    BodyMotion const target = bodyMotionTarget(state, aimAt(0.0));
    ASSERT_NE(target.right_foot, FootStep{});
    BodyMotionHold hold;
    auto const expect_target = [&](BodyMotion const& m) {
        expectSameFoot(target.left_foot, m.left_foot);
        expectSameFoot(target.right_foot, m.right_foot);
    };
    expect_target(resolveBodyMotion(hold, state, aimAt(0.0), k_t0));
    static_cast<void>(resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + 7 * k_frame));
    expect_target(resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + 3 * k_frame));
    expect_target(
        resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + 3 * k_frame + k_body_motion_snap_ns + 1));
}

TEST(BodyMotionHoldFeetTest, InASteadyRunAtALevelLookTheFeetAreTheGaitsOverACycle) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = walking(suit, 8000.0, -3000.0);
        BodyMotionHold hold;
        static_cast<void>(resolveBodyMotion(hold, state, aimAt(0.0), k_t0));
        GaitSample const sample = sampleOf(state, aimAt(0.0));
        for (int t = 1; t <= 60; ++t) {
            BodyMotion const m = resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + t * k_frame);
            GaitState const& gait = hold.at(state.spawn.agent_id).gait;
            expectSameFoot(gaitFootStep(gait, GaitFoot::k_left, suit, sample), m.left_foot);
            expectSameFoot(gaitFootStep(gait, GaitFoot::k_right, suit, sample), m.right_foot);
        }
    }
}

// Resolving the same pose time twice changes nothing: neither a second approach toward a changed
// target nor a second advance of the gait phase.
TEST(BodyMotionHoldFeetTest, TheSamePoseTimeTwiceLeavesTheFeet) {
    PlayerState const state = walker(3, 8000.0);
    BodyMotionHold hold;
    static_cast<void>(resolveBodyMotion(hold, state, aimAt(0.0), k_t0));
    BodyMotion const once = resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + k_frame);
    EXPECT_EQ(resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + k_frame), once);

    BodyMotionHold changing;
    static_cast<void>(resolveBodyMotion(changing, agent(3, 0.0), aimAt(0.0), k_t0));
    BodyMotion const approached =
        resolveBodyMotion(changing, agent(3, 15'000.0), aimAt(0.0), k_t0 + k_frame);
    EXPECT_EQ(resolveBodyMotion(changing, agent(3, 15'000.0), aimAt(0.0), k_t0 + k_frame),
              approached);
}

// Off its feet the gait stands still, so the stride shrinks by the gait share alone, and that
// share moves as `approachBodyMotion` moves every other field; the feet settle on the flight
// rule's seated step (zero on skis, the seated step airborne with a forward lean).
TEST(BodyMotionHoldFeetTest, LeavingTheGroundTheStrideFadesAtTheRateOfTheOtherFields) {
    for (bool const skis : {false, true}) {
        PlayerState const run = walker(3, 8000.0);
        PlayerState off = run;
        off.live.body.grounded = skis;
        off.live.body.skiing = skis;
        BodyMotionHold hold;
        static_cast<void>(resolveBodyMotion(hold, run, aimAt(0.0), k_t0));
        double const share_before = hold.at(3).gait_share;
        static_cast<void>(resolveBodyMotion(hold, off, aimAt(0.0), k_t0 + k_frame));
        double const rate =
            approachBodyMotion(BodyMotion{}, BodyMotion{.root_pitch = 1.0}, k_frame).root_pitch;
        EXPECT_NEAR(hold.at(3).gait_share, share_before * (1.0 - rate), 1e-9);
        BodyMotion settled{};
        for (int t = 2; t < 300; ++t) {
            settled = resolveBodyMotion(hold, off, aimAt(0.0), k_t0 + t * k_frame);
        }
        FootStep const seated =
            skis ? FootStep{}
                 : flightTuckStep(suit::SuitType::k_medium, flightTuck(settled.root_pitch));
        if (!skis) EXPECT_GT(seated.forward, 0.0 * mm);
        for (FootStep const& foot : {settled.left_foot, settled.right_foot}) {
            EXPECT_QUANTITY_NEAR(foot.right, seated.right, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(foot.forward, seated.forward, 1.0 * mm);
            EXPECT_QUANTITY_NEAR(foot.lift, seated.lift, 1.0 * mm);
        }
    }
}

TEST(BodyMotionHoldFeetTest, StandingStillTheFeetGoToZero) {
    BodyMotionHold hold;
    static_cast<void>(resolveBodyMotion(hold, walker(3, 8000.0), aimAt(0.0), k_t0));
    BodyMotion settled{};
    for (int t = 1; t < 300; ++t) {
        settled = resolveBodyMotion(hold, walker(3, 0.0), aimAt(0.0), k_t0 + t * k_frame);
    }
    EXPECT_LT(footReach(settled), 1.0 * mm);
}

TEST(BodyMotionHoldFeetTest, WhereTheLookTaperIsZeroTheFeetSettleAtZero) {
    for (double const pitch_deg : zeroScalePitchesDeg()) {
        PlayerState const state = walker(3, 8000.0);
        BodyMotionHold hold;
        static_cast<void>(resolveBodyMotion(hold, state, aimAt(0.0), k_t0));
        BodyMotion settled{};
        for (int t = 1; t < 300; ++t) {
            settled = resolveBodyMotion(hold, state, aimAt(pitch_deg), k_t0 + t * k_frame);
        }
        EXPECT_LT(footReach(settled), 1.0 * mm) << pitch_deg;
    }
}

TEST(BodyMotionHoldFeetTest, ASkiersFeetAreAtRest) {
    PlayerState skier = walker(3, 8000.0);
    skier.live.body.skiing = true;
    BodyMotionHold hold;
    for (int t = 0; t < 60; ++t) {
        expectNoStride(resolveBodyMotion(hold, skier, aimAt(0.0), k_t0 + t * k_frame));
    }
}

// Each agent's resolved motion is the one it gets in a hold of its own.
TEST(BodyMotionHoldFeetTest, TwoAgentsFeetAreIndependent) {
    BodyMotionHold alone_1;
    BodyMotionHold alone_2;
    BodyMotionHold both;
    for (int t = 0; t < 60; ++t) {
        std::int64_t const now = k_t0 + t * k_frame;
        BodyMotion const a = resolveBodyMotion(alone_1, walker(1, 8000.0), aimAt(0.0), now);
        BodyMotion const b = resolveBodyMotion(alone_2, walker(2, -3000.0, 500.0), aimAt(0.0), now);
        EXPECT_EQ(resolveBodyMotion(both, walker(1, 8000.0), aimAt(0.0), now), a) << t;
        EXPECT_EQ(resolveBodyMotion(both, walker(2, -3000.0, 500.0), aimAt(0.0), now), b) << t;
    }
}

TEST(BodyMotionHoldFeetTest, TheUpperBodyIgnoresTheGait) {
    BodyMotionHold one;
    BodyMotionHold other;
    PlayerState const run = walker(3, 8000.0);
    static_cast<void>(resolveBodyMotion(one, run, aimAt(0.0), k_t0));
    static_cast<void>(resolveBodyMotion(other, run, aimAt(0.0), k_t0));
    other.at(3).gait = settledGait(suit::SuitType::k_medium, sampleOf(run, aimAt(0.0)), 0.4);
    for (int t = 1; t < 120; ++t) {
        // A reversal half way: the gait plants a foot, the rest of the motion must not see it.
        PlayerState const state = walker(3, t < 60 ? 8000.0 : -8000.0);
        BodyMotion const a = resolveBodyMotion(one, state, aimAt(5.0), k_t0 + t * k_frame);
        BodyMotion const b = resolveBodyMotion(other, state, aimAt(5.0), k_t0 + t * k_frame);
        EXPECT_EQ(withoutFeet(a), withoutFeet(b)) << t;
    }
}

// At a steady speed a stance foot's horizontal world position (the posed foot origin; the pose
// follows the body's position) stays within 5 mm over its stance: the body's advance and the
// foot's backward motion cancel (walkDrop keeps every stance target within the leg's reach).
TEST(BodyMotionHoldStrideTest, AtASteadyWalkAStanceFootStaysPutInTheWorld) {
    constexpr std::int64_t k_tick_ns = 10'000'000;
    for (suit::SuitType const suit : k_suits) {
        double const leg_limited = briskRunMmS();
        for (double const speed : {std::round(leg_limited / 200.0) * 100.0,
                                   std::round(leg_limited / 100.0) * 100.0 + 500.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " speed " << speed);
            ASSERT_GT(speed, minWalkMmS());
            PlayerState state = walking(suit, speed, 0.0);
            auto const step_mm = static_cast<std::int32_t>(std::lround(speed * k_tick_ns * 1e-9));
            ASSERT_NEAR(static_cast<double>(step_mm), speed * k_tick_ns * 1e-9, 1e-9);
            BodyMotionHold hold;
            double const stance_end =
                gaitStanceShare(suit, speed * mm / s, GaitTravel{.forward = 1.0}) -
                k_tick_ns * 1e-9 * gaitCadence(suit, speed * mm / s);
            double previous = 0.0;
            bool in_stance = false;
            int stances = 0;
            Vec3<Length> first{};
            Length widest{};
            for (int t = 0; t < 1000 && stances < 2; ++t) {
                state.live.body.position.x += step_mm * mm;
                BodyMotion const m =
                    resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + t * k_tick_ns);
                bool const settled = t * k_tick_ns > 3 * k_body_motion_snap_ns;
                Vec3<Length> const foot = torsoSkeletonPose(state, aimAt(0.0).frame, m)
                                              .bones[toUnderlying(Bone::k_right_foot)]
                                              .origin;
                double const phase = hold.at(state.spawn.agent_id).gait.phase;
                if (settled && phase < previous) {
                    in_stance = true;
                    first = foot;
                } else if (in_stance && phase >= stance_end) {
                    in_stance = false;
                    ++stances;
                }
                if (in_stance) {
                    widest = std::max(widest, hypot(foot.x - first.x, foot.y - first.y));
                }
                previous = phase;
            }
            EXPECT_EQ(stances, 2);
            EXPECT_LT(widest, 5.0 * mm);
        }
    }
}

// --- applyLookPose ---

TEST(ApplyLookPoseTest, AForwardRootPitchRaisesTheHeadByAsMuchUntilTheClamp) {
    double const lean = k_air_lean_max;
    int followed = 0;
    for (int pitch_deg = -89; pitch_deg <= 89; ++pitch_deg) {
        double const theta = pitch_deg * k_deg;
        BodyMotion const level = applyLookPose(BodyMotion{}, theta);
        BodyMotion const leaning = applyLookPose(BodyMotion{.root_pitch = lean}, theta);
        EXPECT_EQ(leaning.torso_pitch, level.torso_pitch) << pitch_deg;
        EXPECT_GE(leaning.head_pitch, level.head_pitch) << pitch_deg;
        double const unclamped = theta + level.torso_pitch + lean;
        if (level.head_pitch > -k_look_neck_down_limit && unclamped < k_look_neck_up_limit) {
            EXPECT_NEAR(leaning.head_pitch - level.head_pitch, lean, 1e-12) << pitch_deg;
            ++followed;
        }
    }
    EXPECT_GT(followed, 0);
}

TEST(ApplyLookPoseTest, TheNeckLimitsHoldForAFullLeanEitherWayAtEveryPitch) {
    for (double const lean : {-k_air_lean_max, k_air_lean_max}) {
        for (double pitch_deg = -95.0; pitch_deg <= 95.0; pitch_deg += 0.5) {
            double const head =
                applyLookPose(BodyMotion{.root_pitch = lean}, pitch_deg * k_deg).head_pitch;
            EXPECT_GE(head, -k_look_neck_down_limit) << lean << " " << pitch_deg;
            EXPECT_LE(head, k_look_neck_up_limit) << lean << " " << pitch_deg;
        }
    }
}

// A backward lean is where the down limit is reached: the head never passes it and holds it
// exactly wherever the look plus bend plus lean would.
TEST(ApplyLookPoseTest, ABackwardLeanHoldsTheHeadAtTheDownLimitWhereTheLookPassesIt) {
    for (double const lean : {-k_air_lean_max, -k_air_lean_max / 2.0}) {
        for (int pitch_deg = -90; pitch_deg <= 90; ++pitch_deg) {
            double const theta = pitch_deg * k_deg;
            double const head = applyLookPose(BodyMotion{.root_pitch = lean}, theta).head_pitch;
            double const reached =
                std::clamp(theta, -k_aim_frame_max_elevation, k_aim_frame_max_elevation) +
                lookPose(theta).torso_pitch + lean;
            SCOPED_TRACE(::testing::Message() << "lean " << lean << " pitch " << pitch_deg);
            EXPECT_LE(-k_look_neck_down_limit, head);
            if (reached < -k_look_neck_down_limit) EXPECT_EQ(head, -k_look_neck_down_limit);
        }
    }
}

// Smoke: a grounded player of every suit aiming straight down bends the neck, moves the hips
// back with the feet planted, and carries the head ahead of and below where it is at a level aim.
TEST(BodyMotionTargetTest, AGroundedPlayerAimingStraightDownBendsTheNeckAndMovesTheHipsBack) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = grounded(suit);
        WeaponAim const level_aim = aimAt(0.0);
        WeaponAim const down_aim = aimAt(-k_aim_frame_max_elevation / k_deg);
        BodyMotion const motion = bodyMotionTarget(state, down_aim);
        EXPECT_LT(motion.neck_pitch, 0.0);
        EXPECT_GT(motion.hip_back, 0.0);
        SkeletonPose const level =
            torsoSkeletonPose(state, level_aim.frame, bodyMotionTarget(state, level_aim));
        SkeletonPose const down = torsoSkeletonPose(state, down_aim.frame, motion);
        for (Bone const foot : {Bone::k_left_foot, Bone::k_right_foot}) {
            Vec3<Length> const a = level.bones[toUnderlying(foot)].origin;
            Vec3<Length> const b = down.bones[toUnderlying(foot)].origin;
            EXPECT_QUANTITY_NEAR(a.x, b.x, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(a.y, b.y, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(a.z, b.z, 1e-6 * mm);
        }
        // Yaw 0: the heading is +x.
        Vec3<Length> const head_level = level.bones[toUnderlying(Bone::k_head)].origin;
        Vec3<Length> const head_down = down.bones[toUnderlying(Bone::k_head)].origin;
        EXPECT_GT(head_down.x, head_level.x);
        EXPECT_LT(head_down.z, head_level.z);
    }
}

// A3: the drawn head of the upright body bent by applyLookPose carries the rest eye onto the
// look rig's eye point, at every look.
TEST(ApplyLookPoseTest, TheDrawnHeadCarriesTheRestEyeOntoTheLookEyeOffset) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = grounded(suit);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        FrameOffsetMm const eye = eyeRestPoint(suitGeometry(suit).body_proportions);
        for (int pitch_deg = -89; pitch_deg <= 89; ++pitch_deg) {
            double const theta = pitch_deg * k_deg;
            SkeletonPose const pose = torsoSkeletonPose(state, Vec3<double>{1.0, 0.0, 0.0},
                                                        applyLookPose(BodyMotion{}, theta));
            Vec3<Length> const drawn = restPointOn(suit, pose, Bone::k_head, eye) - feet;
            LookOffset const sim = lookEyeOffset(suit, theta);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
            EXPECT_QUANTITY_NEAR(sim.forward, drawn.x, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(0.0 * mm, drawn.y, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(sim.up, drawn.z, 1e-6 * mm);
        }
    }
}

// The tie between physics' sagittal lookPointOffset and torsoSkeletonPose, for torso and head
// pitches on a grid over the joint-limit ranges, either carrier, every suit (yaw 0: forward +x).
TEST(LookPointOffsetTieTest, MatchesTorsoSkeletonPoseOnTheChestAndTheHead) {
    std::array<FrameOffsetMm, 3> const points = {
        FrameOffsetMm{.right = 0 * mm, .forward = 0 * mm, .up = 1500 * mm},
        FrameOffsetMm{.right = 0 * mm, .forward = 180 * mm, .up = 1750 * mm},
        FrameOffsetMm{.right = 0 * mm, .forward = -90 * mm, .up = 1300 * mm}};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = grounded(suit);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        for (double torso_deg = -k_look_lean_back_max_deg; torso_deg <= k_look_bend_down_max_deg;
             torso_deg += 2.0) {
            for (double head_deg = -k_look_neck_down_limit_deg;
                 head_deg <= k_look_neck_up_limit_deg; head_deg += 7.0) {
                LookPose const look{.torso_pitch = torso_deg * k_deg,
                                    .head_pitch = head_deg * k_deg};
                SkeletonPose const pose = torsoSkeletonPose(
                    state, Vec3<double>{1.0, 0.0, 0.0},
                    BodyMotion{.torso_pitch = look.torso_pitch, .head_pitch = look.head_pitch});
                for (auto const [carrier, bone] : {std::pair{LookCarrier::k_chest, Bone::k_chest},
                                                   std::pair{LookCarrier::k_head, Bone::k_head}}) {
                    for (FrameOffsetMm const& r : points) {
                        Vec3<Length> const drawn = restPointOn(suit, pose, bone, r) - feet;
                        LookOffset const sim = lookPointOffset(suit, look, carrier, r);
                        SCOPED_TRACE(::testing::Message()
                                     << suit::name(suit) << " torso " << torso_deg << " head "
                                     << head_deg << " bone " << toUnderlying(bone));
                        EXPECT_QUANTITY_NEAR(sim.forward, drawn.x, 1e-6 * mm);
                        EXPECT_QUANTITY_NEAR(sim.up, drawn.z, 1e-6 * mm);
                    }
                }
            }
        }
    }
}

// The tie with nonzero neck pitch and hip shift: the eye on the head and a chest point.
TEST(LookPointOffsetTieTest, MatchesTorsoSkeletonPoseWithTheNeckAndTheHips) {
    FrameOffsetMm const chest_point{.right = 0 * mm, .forward = 180 * mm, .up = 1450 * mm};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = grounded(suit);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        FrameOffsetMm const eye = eyeRestPoint(suitGeometry(suit).body_proportions);
        for (double const torso : {-0.2, 0.0, 0.3}) {
            for (double const head : {-0.7, 0.0, 0.6}) {
                for (double const neck : {-0.5, 0.0, 0.2}) {
                    for (double const hip : {0.0, 0.07, 0.3}) {
                        LookPose const look{.torso_pitch = torso,
                                            .head_pitch = head,
                                            .neck_pitch = neck,
                                            .hip_back = hip};
                        SkeletonPose const pose =
                            torsoSkeletonPose(state, Vec3<double>{1.0, 0.0, 0.0},
                                              BodyMotion{.torso_pitch = torso,
                                                         .head_pitch = head,
                                                         .neck_pitch = neck,
                                                         .hip_back = hip});
                        SCOPED_TRACE(::testing::Message()
                                     << suit::name(suit) << " torso " << torso << " head " << head
                                     << " neck " << neck << " hip " << hip);
                        Vec3<Length> const drawn_eye =
                            restPointOn(suit, pose, Bone::k_head, eye) - feet;
                        LookOffset const sim_eye =
                            lookPointOffset(suit, look, LookCarrier::k_head, eye);
                        EXPECT_QUANTITY_NEAR(sim_eye.forward, drawn_eye.x, 1e-6 * mm);
                        EXPECT_QUANTITY_NEAR(sim_eye.up, drawn_eye.z, 1e-6 * mm);
                        Vec3<Length> const drawn_chest =
                            restPointOn(suit, pose, Bone::k_chest, chest_point) - feet;
                        LookOffset const sim_chest =
                            lookPointOffset(suit, look, LookCarrier::k_chest, chest_point);
                        EXPECT_QUANTITY_NEAR(sim_chest.forward, drawn_chest.x, 1e-6 * mm);
                        EXPECT_QUANTITY_NEAR(sim_chest.up, drawn_chest.z, 1e-6 * mm);
                    }
                }
            }
        }
    }
}

// --- applyLookPose and approachBodyMotion: the neck and the hips ---

TEST(ApplyLookPoseNeckHipTest, TheNeckFollowsTheResultsHeadAndTheHipsAreLookPoses) {
    for (double const lean : {0.0, -k_air_lean_max, k_air_lean_max}) {
        for (int pitch_deg = -95; pitch_deg <= 95; ++pitch_deg) {
            double const theta = pitch_deg * k_deg;
            BodyMotion const m = applyLookPose(BodyMotion{.root_pitch = lean}, theta);
            EXPECT_EQ(m.neck_pitch, lookNeckPitch(m.head_pitch)) << lean << " " << pitch_deg;
            EXPECT_EQ(m.hip_back, lookPose(theta).hip_back) << lean << " " << pitch_deg;
        }
    }
}

TEST(ApplyLookPoseNeckHipTest, WithoutARootPitchAllFourLookFieldsAreLookPosesExactly) {
    for (int pitch_deg = -95; pitch_deg <= 95; ++pitch_deg) {
        double const theta = pitch_deg * k_deg;
        BodyMotion const m = applyLookPose(BodyMotion{.neck_pitch = 0.4, .hip_back = 0.2}, theta);
        LookPose const pose = lookPose(theta);
        EXPECT_EQ((LookPose{.torso_pitch = m.torso_pitch,
                            .head_pitch = m.head_pitch,
                            .neck_pitch = m.neck_pitch,
                            .hip_back = m.hip_back}),
                  pose)
            << pitch_deg;
    }
}

TEST(ApplyLookPoseNeckHipTest, EveryOtherFieldIsCopiedBitForBit) {
    BodyMotion const in{
        .root_pitch = 0.11,
        .root_roll = -0.07,
        .torso_pitch = 0.9,
        .head_pitch = -0.9,
        .neck_pitch = 0.3,
        .hip_back = 0.25,
        .drop = 37.5 * mm,
        .left_foot = {.forward = -20.0 * mm, .lift = 5.0 * mm, .pitch = 0.1},
        .right_foot = {.right = -40.5 * mm, .forward = 120.25 * mm, .lift = 30.0 * mm},
        .foot_pitch = 0.05,
        .foot_roll = -0.02,
        .board_roll = 0.13,
        .foot_lift = 12.0 * mm,
        .feet_level = 0.5};
    for (double const pitch_deg : {-89.0, -60.0, -30.0, 0.0, 45.0, 89.0}) {
        BodyMotion out = applyLookPose(in, pitch_deg * k_deg);
        out.torso_pitch = in.torso_pitch;
        out.head_pitch = in.head_pitch;
        out.neck_pitch = in.neck_pitch;
        out.hip_back = in.hip_back;
        EXPECT_EQ(out, in) << pitch_deg;
    }
}

TEST(ApproachBodyMotionNeckHipTest, TheHipsMoveByTheSameShareAsTheTorso) {
    BodyMotion const from{.torso_pitch = 0.3, .hip_back = 0.02};
    BodyMotion const to{.torso_pitch = -0.1, .hip_back = 0.27};
    for (std::int64_t elapsed = 1'000'000; elapsed <= 2'000'000'000; elapsed *= 3) {
        BodyMotion const m = approachBodyMotion(from, to, elapsed);
        double const torso_share =
            (m.torso_pitch - to.torso_pitch) / (from.torso_pitch - to.torso_pitch);
        double const hip_share = (m.hip_back - to.hip_back) / (from.hip_back - to.hip_back);
        EXPECT_NEAR(hip_share, torso_share, 1e-9) << elapsed;
        EXPECT_GE(m.hip_back, from.hip_back) << elapsed;
        EXPECT_LE(m.hip_back, to.hip_back) << elapsed;
    }
}

TEST(ApproachBodyMotionNeckHipTest, TheNeckFollowsTheBlendedHeadWhateverTheInputsNeckPitches) {
    for (double const from_head : {-0.6, 0.4}) {
        for (double const to_head : {-0.8, 0.1}) {
            // Neck pitches that follow the rule and ones that do not.
            for (auto const [from_neck, to_neck] :
                 {std::pair{lookNeckPitch(from_head), lookNeckPitch(to_head)},
                  std::pair{0.5, -0.9}}) {
                BodyMotion const from{.head_pitch = from_head, .neck_pitch = from_neck};
                BodyMotion const to{.head_pitch = to_head, .neck_pitch = to_neck};
                for (std::int64_t const elapsed :
                     {std::int64_t{1}, std::int64_t{16'666'667}, std::int64_t{400'000'000}}) {
                    BodyMotion const m = approachBodyMotion(from, to, elapsed);
                    EXPECT_EQ(m.neck_pitch, lookNeckPitch(m.head_pitch))
                        << from_head << " " << to_head << " " << from_neck << " " << elapsed;
                }
            }
        }
    }
}

TEST(ApproachBodyMotionNeckHipTest, NoElapsedTimeReturnsTheCurrentMotionBitForBit) {
    BodyMotion const from{.root_pitch = 0.1,
                          .root_roll = -0.2,
                          .torso_pitch = 0.2,
                          .head_pitch = -0.3,
                          .neck_pitch = 0.7,
                          .hip_back = 0.15,
                          .drop = 20.0 * mm,
                          .left_foot = {.forward = -20.0 * mm, .lift = 5.0 * mm, .pitch = 0.1},
                          .right_foot = {.right = -40.5 * mm, .forward = 120.25 * mm},
                          .foot_pitch = 0.05,
                          .foot_roll = -0.02,
                          .board_roll = 0.13,
                          .foot_lift = 12.0 * mm,
                          .feet_level = 0.5};
    BodyMotion const to{.root_pitch = -0.25,
                        .root_roll = 0.15,
                        .torso_pitch = -0.1,
                        .head_pitch = 0.4,
                        .hip_back = 0.0,
                        .drop = 130.0 * mm,
                        .feet_level = 1.0};
    for (std::int64_t const elapsed :
         {std::int64_t{0}, std::int64_t{-1}, std::int64_t{-9'000}, std::int64_t{-50'000'000}}) {
        EXPECT_EQ(approachBodyMotion(from, to, elapsed), from) << elapsed;
    }
}

// --- the on-foot lean: groundLeanLookScale, leansOnFoot, groundLean ---

constexpr double k_unit = 1e-6;

TEST(GroundLeanLookScaleTest, IsOneInsideZeroBeyondAndLinearBetween) {
    double const full = k_ground_lean_full_look;
    double const zero = k_ground_lean_zero_look;
    for (double const sign : {1.0, -1.0}) {
        EXPECT_EQ(groundLeanLookScale(sign * 0.0), 1.0);
        EXPECT_EQ(groundLeanLookScale(sign * (full - k_unit)), 1.0);
        EXPECT_EQ(groundLeanLookScale(sign * full), 1.0);
        EXPECT_LT(groundLeanLookScale(sign * (full + k_unit)), 1.0);
        EXPECT_GT(groundLeanLookScale(sign * (zero - k_unit)), 0.0);
        EXPECT_EQ(groundLeanLookScale(sign * (zero + k_unit)), 0.0);
        EXPECT_EQ(groundLeanLookScale(sign * std::numbers::pi / 2.0), 0.0);
        for (double const t : {0.1, 0.25, 0.5, 0.9}) {
            EXPECT_NEAR(groundLeanLookScale(sign * (full + (zero - full) * t)), 1.0 - t, 1e-12);
        }
    }
    for (double theta = 0.0; theta <= 1.6; theta += 0.01) {
        EXPECT_EQ(groundLeanLookScale(theta), groundLeanLookScale(-theta));
        EXPECT_GE(groundLeanLookScale(theta), 0.0);
        EXPECT_LE(groundLeanLookScale(theta), 1.0);
    }
}

TEST(LeansOnFootTest, IsTheDocumentedTruthTableOfItsFiveInputs) {
    for (int bits = 0; bits < 32; ++bits) {
        PlayerState state = grounded(suit::SuitType::k_medium);
        AgentPresentation presentation;
        state.live.body.grounded = (bits & 1) != 0;
        presentation.structure_supported = (bits & 2) != 0;
        state.live.body.skiing = (bits & 4) != 0;
        state.live.body.ski_locked = (bits & 8) != 0;
        presentation.ski_preparing = (bits & 16) != 0;
        bool const expected = (bits & 3) != 0 && (bits & 28) == 0;
        EXPECT_EQ(leansOnFoot(state, presentation), expected) << "bits " << bits;
    }
}

TEST(LeansOnFootTest, SpeedPlaysNoPart) {
    for (double const speed : {0.0, 1.0, 5'000.0, 30'000.0}) {
        EXPECT_TRUE(leansOnFoot(walking(suit::SuitType::k_light, speed, -speed), {}));
        EXPECT_FALSE(leansOnFoot(airborne(suit::SuitType::k_light, speed, -speed), {}));
    }
}

// The heading basis of yaw 0 (detail::headingBasis): forward +x, right -y.
Vec3<double> const k_forward{1.0, 0.0, 0.0};
Vec3<double> const k_right{0.0, -1.0, 0.0};

double topMmS() { return k_run_top_speed.numerical_value_in(mm / s); }

double leanLength(GroundLean const& g) { return std::hypot(g.pitch, g.roll); }

TEST(GroundLeanTest, ZeroVelocitiesGiveNoLean) {
    for (double const theta : {-0.5, 0.0, 0.7}) {
        EXPECT_EQ(groundLean({}, {}, k_forward, k_right, theta), GroundLean{});
    }
}

// With w == v the lean points along v and grows linearly with speed to k_ground_lean_run at
// k_run_top_speed, the same forward, left and right while under the limits.
TEST(GroundLeanTest, ASteadyRunLeansAlongTheVelocityLinearlyInSpeed) {
    double const top = topMmS();
    GroundLean const at_top = groundLean(k_forward * top, k_forward * top, k_forward, k_right, 0.0);
    EXPECT_NEAR(at_top.pitch, std::min(k_ground_lean_run, k_ground_lean_max), 1e-12);
    EXPECT_NEAR(at_top.roll, 0.0, 1e-12);
    for (double const share : {0.1, 0.3, 0.5}) {
        Vec3<double> const v = k_forward * (top * share);
        GroundLean const g = groundLean(v, v, k_forward, k_right, 0.0);
        EXPECT_NEAR(g.pitch, at_top.pitch * share, 1e-12);
        for (Vec3<double> const& side : {k_right, k_right * -1.0}) {
            Vec3<double> const vs = side * (top * share);
            GroundLean const gs = groundLean(vs, vs, k_forward, k_right, 0.0);
            EXPECT_NEAR(gs.pitch, 0.0, 1e-12);
            EXPECT_NEAR(gs.roll, dot(side, k_right) * g.pitch, 1e-12);
            EXPECT_NEAR(leanLength(gs), leanLength(g), 1e-12);
        }
        Vec3<double> const diagonal = (k_forward + k_right) * (top * share / std::sqrt(2.0));
        GroundLean const gd = groundLean(diagonal, diagonal, k_forward, k_right, 0.0);
        EXPECT_NEAR(gd.pitch, gd.roll, 1e-12);
        EXPECT_NEAR(leanLength(gd), leanLength(g), 1e-12);
    }
}

TEST(GroundLeanTest, VerticalVelocityIsIgnored) {
    Vec3<double> const v{3'000.0, 1'000.0, 0.0};
    Vec3<double> const up{0.0, 0.0, 4'000.0};
    EXPECT_EQ(groundLean(v + up, v - up, k_forward, k_right, 0.2),
              groundLean(v, v, k_forward, k_right, 0.2));
}

// Over velocities and lagged velocities in every direction up to four times the top speed: the
// length never exceeds k_ground_lean_max and the pitch never goes below -k_ground_lean_back_max.
TEST(GroundLeanTest, NeverLongerThanTheMaximumNorFurtherBackThanTheBackMaximum) {
    double const top = topMmS();
    for (int i = 0; i < 16; ++i) {
        for (int j = 0; j < 16; ++j) {
            for (double const sv : {0.0, 0.5, 1.0, 4.0}) {
                for (double const sw : {0.0, 1.0, 4.0}) {
                    double const a = i * std::numbers::pi / 8.0;
                    double const b = j * std::numbers::pi / 8.0;
                    Vec3<double> const v{top * sv * std::cos(a), top * sv * std::sin(a), 0.0};
                    Vec3<double> const w{top * sw * std::cos(b), top * sw * std::sin(b), 0.0};
                    GroundLean const g = groundLean(v, w, k_forward, k_right, 0.0);
                    EXPECT_LE(leanLength(g), k_ground_lean_max + 1e-12);
                    EXPECT_GE(g.pitch, -k_ground_lean_back_max - 1e-12);
                }
            }
        }
    }
}

// A backward run and a hard stop lean back by at most k_ground_lean_back_max; the sideways part
// of the lean is kept.
// A backward and rightward run keeps the roll of the unclamped lean.
TEST(GroundLeanTest, ABackwardRunAndAHardStopAreClampedAndKeepTheirRoll) {
    double const top = topMmS();
    Vec3<double> const back = k_forward * -top;
    GroundLean const run_back = groundLean(back, back, k_forward, k_right, 0.0);
    EXPECT_NEAR(run_back.pitch, -std::min(k_ground_lean_back_max, k_ground_lean_run), 1e-12);
    Vec3<double> const fast = k_forward * (2.0 * top);
    GroundLean const stop = groundLean({}, fast, k_forward, k_right, 0.0);
    EXPECT_NEAR(stop.pitch, -k_ground_lean_back_max, 1e-12);
    EXPECT_NEAR(stop.roll, 0.0, 1e-12);
    Vec3<double> const back_right = (k_forward * -1.0 + k_right * 0.5) * (top * 0.5);
    GroundLean const g = groundLean(back_right, back_right, k_forward, k_right, 0.0);
    GroundLean const roll_only =
        groundLean(k_right * (top * 0.25), k_right * (top * 0.25), k_forward, k_right, 0.0);
    double const unclamped_length = std::hypot(k_ground_lean_run * 0.5, roll_only.roll);
    ASSERT_LE(unclamped_length, k_ground_lean_max);
    EXPECT_NEAR(g.roll, roll_only.roll, 1e-12);
    EXPECT_GE(g.pitch, -k_ground_lean_back_max - 1e-12);
    EXPECT_LT(g.pitch, 0.0);
}

TEST(GroundLeanTest, AVelocityAgainstTheLaggedOneLeansFurtherIntoTheVelocity) {
    double const top = topMmS();
    for (Vec3<double> const& dir : {k_forward, k_right, k_right * -1.0}) {
        Vec3<double> const v = dir * (top * 0.25);
        GroundLean const steady = groundLean(v, v, k_forward, k_right, 0.0);
        GroundLean const against = groundLean(v, v * -1.0, k_forward, k_right, 0.0);
        GroundLean const from_rest = groundLean(v, {}, k_forward, k_right, 0.0);
        double const along_steady =
            steady.pitch * dot(dir, k_forward) + steady.roll * dot(dir, k_right);
        double const along_rest =
            from_rest.pitch * dot(dir, k_forward) + from_rest.roll * dot(dir, k_right);
        double const along_against =
            against.pitch * dot(dir, k_forward) + against.roll * dot(dir, k_right);
        EXPECT_GT(along_rest, along_steady);
        EXPECT_GE(along_against, along_rest);
    }
}

TEST(GroundLeanTest, IsScaledByTheLookScaleAndZeroFromTheZeroLook) {
    Vec3<double> const v{4'000.0, -2'500.0, 0.0};
    Vec3<double> const w{1'000.0, 1'000.0, 0.0};
    GroundLean const level = groundLean(v, w, k_forward, k_right, 0.0);
    for (double theta = -1.5; theta <= 1.5; theta += 0.05) {
        GroundLean const g = groundLean(v, w, k_forward, k_right, theta);
        EXPECT_NEAR(g.pitch, level.pitch * groundLeanLookScale(theta), 1e-12);
        EXPECT_NEAR(g.roll, level.roll * groundLeanLookScale(theta), 1e-12);
    }
    for (double const sign : {1.0, -1.0}) {
        EXPECT_EQ(groundLean(v, w, k_forward, k_right, sign * k_ground_lean_zero_look),
                  (GroundLean{}));
    }
}

// --- bodyMotionTarget: on foot ---

Vec3<double> velocityOf(PlayerState const& state) {
    return {static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
            static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)), 0.0};
}

// On foot (grounded, and on a structure top): the root lean is groundLean's, feet_level 1, the
// drop at least levelStanceDrop of the result and at least the walking drop.
TEST(BodyMotionTargetGroundLeanTest, OnFootTheRootLeanIsGroundLeansAndTheFeetAreLevel) {
    double const top = topMmS();
    for (suit::SuitType const suit : k_suits) {
        for (bool const on_structure : {false, true}) {
            for (int k = 0; k < 8; ++k) {
                double const a = k * std::numbers::pi / 4.0;
                for (double const speed : {0.0, minWalkMmS() + 2.0, top * 0.5, top}) {
                    PlayerState state = walking(suit, speed * std::cos(a), speed * std::sin(a));
                    AgentPresentation presentation;
                    if (on_structure) {
                        state.live.body.grounded = false;
                        presentation.structure_supported = true;
                    }
                    for (double const pitch_deg : {-50.0, 0.0, 30.0}) {
                        WeaponAim const aim = aimAt(pitch_deg);
                        double const theta = std::asin(aim.frame.z);
                        detail::HeadingBasis const h = detail::headingBasis(aim.frame);
                        Vec3<double> const v = velocityOf(state);
                        for (double const phase : {0.0, 0.3, 0.7}) {
                            BodyMotion const m = bodyMotionTarget(state, aim, presentation, phase);
                            GroundLean const g = groundLean(v, v, h.horizontal, h.right, theta);
                            SCOPED_TRACE(::testing::Message()
                                         << suit::name(suit) << " structure " << on_structure
                                         << " dir " << k << " speed " << speed << " pitch "
                                         << pitch_deg << " phase " << phase);
                            EXPECT_EQ(m.root_pitch, g.pitch);
                            EXPECT_EQ(m.root_roll, g.roll);
                            EXPECT_EQ(m.feet_level, 1.0);
                            EXPECT_GE(m.drop, levelStanceDrop(state, aim.frame, m) - 1e-9 * mm);
                            if (walksOnFoot(state)) {
                                EXPECT_GE(m.drop,
                                          walkDrop(suit) * walkLookScale(theta) - 1e-9 * mm);
                            }
                        }
                    }
                }
            }
        }
    }
}

TEST(BodyMotionTargetGroundLeanTest, OnFootTheLaggedVelocityIsThePushReference) {
    double const top = topMmS();
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = walking(suit, top * 0.4, -top * 0.2);
        Vec3<double> const v = velocityOf(state);
        WeaponAim const aim = aimAt(10.0);
        detail::HeadingBasis const h = detail::headingBasis(aim.frame);
        for (Vec3<double> const& w :
             {Vec3<double>{}, Vec3<double>{-top, 0.0, 0.0}, Vec3<double>{0.0, top * 0.3, 0.0}}) {
            BodyMotion const m = bodyMotionTarget(state, aim, {}, 0.25, w);
            GroundLean const g = groundLean(v, w, h.horizontal, h.right, std::asin(aim.frame.z));
            EXPECT_EQ(m.root_pitch, g.pitch) << suit::name(suit);
            EXPECT_EQ(m.root_roll, g.roll) << suit::name(suit);
            EXPECT_GE(m.drop, levelStanceDrop(state, aim.frame, m) - 1e-9 * mm);
        }
    }
}

TEST(BodyMotionTargetGroundLeanTest, AnEmptyLaggedVelocityIsTheCurrentVelocity) {
    double const top = topMmS();
    for (suit::SuitType const suit : k_suits) {
        for (PlayerState const& state :
             {walking(suit, top * 0.7, top * 0.1), walking(suit, 0.0, 0.0),
              airborne(suit, top, -top), walking(suit, -top * 0.5, 0.0)}) {
            WeaponAim const aim = aimAt(-20.0);
            EXPECT_TRUE(bodyMotionTarget(state, aim, {}, 0.4) ==
                        bodyMotionTarget(state, aim, {}, 0.4, velocityOf(state)))
                << suit::name(suit);
        }
    }
}

// Airborne and locked: feet_level 0; skiing on the ground and preparing (the ski stance):
// feet_level 1; in none of them has the lagged velocity an effect.
TEST(BodyMotionTargetGroundLeanTest, OffFootTheFeetAreNotLevelAndTheLaggedVelocityIsIgnored) {
    double const top = topMmS();
    for (suit::SuitType const suit : k_suits) {
        PlayerState const flying = airborne(suit, top, -top * 0.5);
        PlayerState skiing = walking(suit, top, top * 0.3);
        skiing.live.body.skiing = true;
        PlayerState locked = skiing;
        locked.live.body.ski_locked = true;
        double const n = std::sqrt(0.3 * 0.3 + 0.95 * 0.95);
        locked.live.body.ski_normal = Vec3<double>{0.3 / n, 0.0, 0.95 / n};
        PlayerState const preparing = walking(suit, top * 0.5, 0.0);
        AgentPresentation preparing_presentation;
        preparing_presentation.ski_preparing = true;
        for (auto const& [state, presentation, level] :
             {std::tuple{flying, AgentPresentation{}, 0.0},
              std::tuple{skiing, AgentPresentation{}, 1.0},
              std::tuple{locked, AgentPresentation{}, 0.0},
              std::tuple{preparing, preparing_presentation, 1.0},
              std::tuple{airborne(suit, 0.0, 0.0), preparing_presentation, 1.0}}) {
            WeaponAim const aim = aimAt(5.0);
            BodyMotion const m = bodyMotionTarget(state, aim, presentation, 0.2);
            SCOPED_TRACE(suit::name(suit));
            EXPECT_EQ(m.feet_level, level);
            for (Vec3<double> const& w : {Vec3<double>{}, Vec3<double>{-top, top, 0.0},
                                          Vec3<double>{3.0 * top, 0.0, 0.0}}) {
                EXPECT_TRUE(m == bodyMotionTarget(state, aim, presentation, 0.2, w));
            }
        }
    }
}

// A walking target with its root lean taken out needs at most the walking drop (plus 1 mm) to
// put its feet on their targets.
TEST(LevelStanceDropTest, AnUnleanedWalkingTargetNeedsAtMostTheWalkingDrop) {
    double const top = topMmS();
    for (suit::SuitType const suit : k_suits) {
        for (int k = 0; k < 16; ++k) {
            double const a = k * std::numbers::pi / 8.0;
            for (double const speed : {minWalkMmS() + 2.0, top * 0.5, top}) {
                PlayerState const state = walking(suit, speed * std::cos(a), speed * std::sin(a));
                for (int p = 0; p < 16; ++p) {
                    BodyMotion m = bodyMotionTarget(state, aimAt(0.0), {}, p / 16.0);
                    m.root_pitch = 0.0;
                    m.root_roll = 0.0;
                    EXPECT_LE(levelStanceDrop(state, aimAt(0.0).frame, m),
                              walkDrop(suit) + 1.0 * mm)
                        << suit::name(suit) << " dir " << k << " speed " << speed << " phase " << p;
                }
            }
        }
    }
}

TEST(ApproachBodyMotionTest, FeetLevelApproachesLikeTheOtherFields) {
    BodyMotion const current{.root_pitch = 0.0, .feet_level = 0.0};
    BodyMotion const target{.root_pitch = 0.1, .feet_level = 1.0};
    for (std::int64_t const elapsed : {std::int64_t{0}, k_frame, k_body_motion_time_constant_ns}) {
        BodyMotion const m = approachBodyMotion(current, target, elapsed);
        double const share = 1.0 - std::exp(-static_cast<double>(elapsed) /
                                            static_cast<double>(k_body_motion_time_constant_ns));
        EXPECT_NEAR(m.feet_level, share, 1e-12);
        EXPECT_NEAR(m.feet_level, m.root_pitch / 0.1, 1e-9);
    }
}

// --- resolveBodyMotion: the lagged velocity and the on-foot lean ---

constexpr std::int64_t k_10ms = 10'000'000;

PlayerState runner(std::uint64_t id, suit::SuitType suit, double vx_mm_s, double vy_mm_s) {
    PlayerState state = walking(suit, vx_mm_s, vy_mm_s);
    state.spawn.agent_id = id;
    return state;
}

TEST(BodyMotionHoldGroundLeanTest, ASnapSetsTheLaggedVelocityToTheVelocity) {
    for (suit::SuitType const suit : k_suits) {
        BodyMotionHold hold;
        auto const expect_lagged = [&](PlayerState const& state) {
            Vec3<double> const lagged = hold.at(4).lagged_velocity_mm_s;
            Vec3<double> const v = velocityOf(state);
            EXPECT_EQ(lagged.x, v.x) << suit::name(suit);
            EXPECT_EQ(lagged.y, v.y) << suit::name(suit);
            EXPECT_EQ(lagged.z, 0.0) << suit::name(suit);
        };
        PlayerState first = runner(4, suit, 3'000.0, -1'000.0);
        first.live.body.velocity.z = ExactSpeed{700 * mm / s};
        static_cast<void>(resolveBodyMotion(hold, first, aimAt(0.0), k_t0));
        expect_lagged(first);
        PlayerState const later = runner(4, suit, -2'000.0, 500.0);
        static_cast<void>(
            resolveBodyMotion(hold, later, aimAt(0.0), k_t0 + k_body_motion_snap_ns + 1));
        expect_lagged(later);
        PlayerState const earlier = runner(4, suit, 1'000.0, 1'000.0);
        static_cast<void>(resolveBodyMotion(hold, earlier, aimAt(0.0), k_t0));
        expect_lagged(earlier);
    }
}

TEST(BodyMotionHoldGroundLeanTest, ASnapOnFootTakesTheSteadyLean) {
    for (suit::SuitType const suit : k_suits) {
        BodyMotionHold hold;
        PlayerState const state = runner(4, suit, 3'000.0, -1'000.0);
        BodyMotion const m = resolveBodyMotion(hold, state, aimAt(0.0), k_t0);
        BodyMotion const target = bodyMotionTarget(state, aimAt(0.0));
        EXPECT_EQ(m.root_pitch, target.root_pitch);
        EXPECT_EQ(m.root_roll, target.root_roll);
        EXPECT_EQ(m.feet_level, 1.0);
    }
}

// The lagged velocity moves toward the velocity by 1 - exp(-elapsed / k_ground_lean_lag_ns).
TEST(BodyMotionHoldGroundLeanTest, TheLaggedVelocityFollowsTheVelocityWithItsTimeConstant) {
    BodyMotionHold hold;
    static_cast<void>(
        resolveBodyMotion(hold, runner(4, suit::SuitType::k_medium, 0.0, 0.0), aimAt(0.0), k_t0));
    PlayerState const moving = runner(4, suit::SuitType::k_medium, 4'000.0, -2'000.0);
    std::int64_t now = k_t0;
    Vec3<double> expected{};
    for (int i = 0; i < 30; ++i) {
        now += k_10ms;
        static_cast<void>(resolveBodyMotion(hold, moving, aimAt(0.0), now));
        double const share = 1.0 - std::exp(-static_cast<double>(k_10ms) /
                                            static_cast<double>(k_ground_lean_lag_ns));
        expected = expected + (velocityOf(moving) - expected) * share;
        Vec3<double> const lagged = hold.at(4).lagged_velocity_mm_s;
        EXPECT_NEAR(lagged.x, expected.x, 1e-6);
        EXPECT_NEAR(lagged.y, expected.y, 1e-6);
        EXPECT_EQ(lagged.z, 0.0);
    }
}

// A standing start: the lean rises above the steady value for the speed and settles back to it
// within about a second.
TEST(BodyMotionHoldGroundLeanTest, AStandingStartOvershootsTheSteadyLeanAndSettles) {
    double const speed = topMmS() * 0.5;
    for (suit::SuitType const suit : k_suits) {
        BodyMotionHold hold;
        static_cast<void>(resolveBodyMotion(hold, runner(4, suit, 0.0, 0.0), aimAt(0.0), k_t0));
        PlayerState const moving = runner(4, suit, speed, 0.0);
        double const steady = bodyMotionTarget(moving, aimAt(0.0)).root_pitch;
        ASSERT_GT(steady, 0.0);
        double peak = 0.0;
        double at_settle = 0.0;
        for (int i = 1; i <= 200; ++i) {
            BodyMotion const m = resolveBodyMotion(hold, moving, aimAt(0.0), k_t0 + i * k_10ms);
            peak = std::max(peak, m.root_pitch);
            if (i == 130) at_settle = m.root_pitch;
        }
        SCOPED_TRACE(suit::name(suit));
        EXPECT_GT(peak, steady * 1.3);
        EXPECT_NEAR(at_settle, steady, steady * 0.05);
    }
}

// A sideways reversal: the roll crosses zero and overshoots the steady roll of the new direction.
// At yaw 0 the heading's right is -y.
TEST(BodyMotionHoldGroundLeanTest, AReversalCrossesZeroAndOvershootsIntoTheNewDirection) {
    double const speed = topMmS() * 0.5;
    for (suit::SuitType const suit : k_suits) {
        BodyMotionHold hold;
        PlayerState const to_right = runner(4, suit, 0.0, -speed);
        PlayerState const to_left = runner(4, suit, 0.0, speed);
        static_cast<void>(resolveBodyMotion(hold, to_right, aimAt(0.0), k_t0));
        std::int64_t now = k_t0;
        for (int i = 0; i < 200; ++i) {
            now += k_10ms;
            static_cast<void>(resolveBodyMotion(hold, to_right, aimAt(0.0), now));
        }
        double const before = heldBodyMotion(hold, 4).root_roll;
        double const steady_left = bodyMotionTarget(to_left, aimAt(0.0)).root_roll;
        ASSERT_GT(before, 0.0);
        ASSERT_LT(steady_left, 0.0);
        double lowest = before;
        for (int i = 0; i < 200; ++i) {
            now += k_10ms;
            lowest = std::min(lowest, resolveBodyMotion(hold, to_left, aimAt(0.0), now).root_roll);
        }
        SCOPED_TRACE(suit::name(suit));
        EXPECT_LT(lowest, steady_left * 1.05);
        EXPECT_NEAR(heldBodyMotion(hold, 4).root_roll, steady_left, -steady_left * 0.05);
    }
}

// Steady running: the lean equals the steady target, and both drawn feet stand at their rest
// height on every frame while in stance (no lift).
TEST(BodyMotionHoldGroundLeanTest, InASteadyRunTheLeanIsSteadyAndStanceFeetStayOnTheGround) {
    double const top = topMmS();
    for (suit::SuitType const suit : k_suits) {
        for (auto const [vx, vy] :
             {std::pair{top, 0.0}, std::pair{0.0, -top * 0.6}, std::pair{-top * 0.5, top * 0.5}}) {
            BodyMotionHold hold;
            PlayerState const state = runner(4, suit, vx, vy);
            WeaponAim const aim = aimAt(0.0);
            SkeletonPose const rest = restSkeletonPose(state, aim.frame);
            static_cast<void>(resolveBodyMotion(hold, state, aim, k_t0));
            int stance_frames = 0;
            for (int i = 1; i <= 600; ++i) {
                BodyMotion const m = resolveBodyMotion(hold, state, aim, k_t0 + i * k_10ms);
                if (i < 300) continue;
                BodyMotion const target = bodyMotionTarget(state, aim);
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " v " << vx << "," << vy << " frame " << i);
                EXPECT_NEAR(m.root_pitch, target.root_pitch, 1e-6);
                EXPECT_NEAR(m.root_roll, target.root_roll, 1e-6);
                SkeletonPose const posed = torsoSkeletonPose(state, aim.frame, m);
                for (auto const [foot, step] : {std::pair{Bone::k_left_foot, m.left_foot},
                                                std::pair{Bone::k_right_foot, m.right_foot}}) {
                    if (step.lift != Length{}) continue;
                    ++stance_frames;
                    EXPECT_QUANTITY_NEAR(rest.bones[toUnderlying(foot)].origin.z,
                                         posed.bones[toUnderlying(foot)].origin.z, 1e-6 * mm);
                }
            }
            EXPECT_GT(stance_frames, 0);
        }
    }
}

// The documented snap of the approached feet_level: 0 below k_feet_level_snap, 1 above
// 1 - k_feet_level_snap, else unchanged.
double snappedFeetLevel(double approached) {
    if (approached < k_feet_level_snap) return 0.0;
    if (approached > 1.0 - k_feet_level_snap) return 1.0;
    return approached;
}

// Take-off and landing: feet_level follows the approach's share and then the snap, so it moves
// continuously between 1 and 0, reaches exactly 0 in flight and exactly 1 after landing, and a
// snap moves it by less than k_feet_level_snap.
TEST(BodyMotionHoldGroundLeanTest, TakeOffAndLandingBlendTheLevelFeetAndSnapAtTheEnds) {
    double const share = 1.0 - std::exp(-static_cast<double>(k_10ms) /
                                        static_cast<double>(k_body_motion_time_constant_ns));
    for (suit::SuitType const suit : k_suits) {
        BodyMotionHold hold;
        PlayerState const run = runner(4, suit, topMmS() * 0.5, 0.0);
        PlayerState flight = run;
        flight.live.body.grounded = false;
        std::int64_t now = k_t0;
        static_cast<void>(resolveBodyMotion(hold, run, aimAt(0.0), now));
        double previous = heldBodyMotion(hold, 4).feet_level;
        ASSERT_EQ(previous, 1.0);
        int snaps = 0;
        for (int i = 0; i < 400; ++i) {
            bool const flying = i < 200;
            now += k_10ms;
            double const level =
                resolveBodyMotion(hold, flying ? flight : run, aimAt(0.0), now).feet_level;
            double const approached = previous + ((flying ? 0.0 : 1.0) - previous) * share;
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " frame " << i);
            EXPECT_NEAR(level, snappedFeetLevel(approached), 1e-12);
            EXPECT_LT(std::abs(level - approached), k_feet_level_snap);
            if (level != approached && (level == 0.0 || level == 1.0)) ++snaps;
            if (i == 199) EXPECT_EQ(level, 0.0);
            previous = level;
        }
        EXPECT_EQ(previous, 1.0) << suit::name(suit);
        EXPECT_GE(snaps, 2) << suit::name(suit);
    }
}

// Where the documented leg rule puts `foot`'s ankle target under `m` (detail::legAnkleTarget with
// the root lean's axes, the rest pelvis axes and the share feet_level).
Vec3<Length> ankleTargetOf(PlayerState const& state, WeaponAim const& aim, BodyMotion const& m,
                           Bone foot) {
    SkeletonPose const rest = restSkeletonPose(state, aim.frame);
    SkeletonPose const leaned = torsoSkeletonPose(
        state, aim.frame, BodyMotion{.root_pitch = m.root_pitch, .root_roll = m.root_roll});
    bool const level = (m.root_pitch != 0.0 || m.root_roll != 0.0) && m.feet_level != 0.0;
    return detail::legAnkleTarget(
        leaned.bones[toUnderlying(foot)].origin, rest.bones[toUnderlying(foot)].origin.z,
        leaned.bones[toUnderlying(Bone::k_pelvis)], rest.bones[toUnderlying(Bone::k_pelvis)],
        foot == Bone::k_right_foot ? m.right_foot : m.left_foot, m.foot_lift,
        level ? m.feet_level : 0.0);
}

// Take-off and landing from a run: on every frame with feet_level > 0 the drop is at least
// levelStanceDrop and each drawn foot is on its ankle target (the drop being below the cap);
// the drop does not jump: between two 10 ms frames it changes by no more than the approach's
// share of the larger settled drop (with half that again for the change of levelStanceDrop with
// the smoothed fields).
TEST(BodyMotionHoldGroundLeanTest, TakeOffAndLandingKeepTheDropContinuous) {
    double const share = 1.0 - std::exp(-static_cast<double>(k_10ms) /
                                        static_cast<double>(k_body_motion_time_constant_ns));
    for (suit::SuitType const suit : k_suits) {
        BodyMotionHold hold;
        PlayerState const run = runner(4, suit, topMmS(), 0.0);
        PlayerState flight = run;
        flight.live.body.grounded = false;
        WeaponAim const aim = aimAt(0.0);
        std::int64_t now = k_t0;
        static_cast<void>(resolveBodyMotion(hold, run, aim, now));
        for (int i = 0; i < 300; ++i) {
            now += k_10ms;
            static_cast<void>(resolveBodyMotion(hold, run, aim, now));
        }
        BodyMotion previous = heldBodyMotion(hold, 4);
        Length const settled = std::max(previous.drop, bodyMotionTarget(flight, aim).drop);
        ASSERT_GT(settled, 0.0 * mm);
        int level_frames = 0;
        for (int i = 0; i < 400; ++i) {
            PlayerState const& state = i < 200 ? flight : run;
            now += k_10ms;
            BodyMotion const m = resolveBodyMotion(hold, state, aim, now);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " frame " << i);
            EXPECT_LE(abs(m.drop - previous.drop), settled * share * 1.5 + 1e-6 * mm);
            previous = m;
            if (m.feet_level == 0.0) continue;
            ++level_frames;
            Length const stance = levelStanceDrop(state, aim.frame, m);
            EXPECT_GE(m.drop, stance - 1e-9 * mm);
            if (stance >= restLegLength(suit) * k_level_stance_drop_cap_share) continue;
            SkeletonPose const posed = torsoSkeletonPose(state, aim.frame, m);
            for (Bone const foot : {Bone::k_left_foot, Bone::k_right_foot}) {
                Vec3<Length> const miss =
                    ankleTargetOf(state, aim, m, foot) - posed.bones[toUnderlying(foot)].origin;
                EXPECT_LE(magnitude(miss), 1e-6 * mm) << "foot " << toUnderlying(foot);
            }
        }
        EXPECT_GT(level_frames, 100) << suit::name(suit);
    }
}

// --- the utility arm override is the renderer's, never the drive's ---

UtilityArmDirections someArm() {
    return UtilityArmDirections{
        {Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, 1.0, 0.0}, Vec3<double>{1.0, 0.0, 0.0}}};
}

TEST(UtilityArmOverrideTest, ADefaultMotionHasNoOverride) {
    EXPECT_FALSE(BodyMotion{}.utility_arm.has_value());
}

TEST(UtilityArmOverrideTest, DirectionsCompareComponentForComponent) {
    UtilityArmDirections const a = someArm();
    UtilityArmDirections b = someArm();
    EXPECT_TRUE(a == b);
    b.segment[2].z = 1e-300;
    EXPECT_FALSE(a == b);
    BodyMotion with_a;
    with_a.utility_arm = a;
    EXPECT_FALSE(with_a == BodyMotion{});
}

TEST(UtilityArmOverrideTest, TheTargetLeavesItUnset) {
    for (double const vx : {0.0, 9'000.0}) {
        EXPECT_FALSE(bodyMotionTarget(agent(3, vx), aimAt(20.0)).utility_arm.has_value()) << vx;
        EXPECT_FALSE(bodyMotionTarget(airborne(suit::SuitType::k_medium, vx, 0.0), aimAt(-30.0))
                         .utility_arm.has_value())
            << vx;
    }
}

TEST(UtilityArmOverrideTest, AnApproachStepLeavesItUnsetEvenWhenTheInputsHadOne) {
    BodyMotion current;
    current.utility_arm = someArm();
    BodyMotion target;
    target.utility_arm = someArm();
    EXPECT_FALSE(approachBodyMotion(current, target, k_frame).utility_arm.has_value());
    EXPECT_FALSE(approachBodyMotion(BodyMotion{}, target, k_frame).utility_arm.has_value());
}

TEST(UtilityArmOverrideTest, TheHoldLeavesItUnset) {
    BodyMotionHold hold;
    EXPECT_FALSE(resolveBodyMotion(hold, agent(3, 0.0), aimAt(0.0), k_t0).utility_arm.has_value());
    EXPECT_FALSE(resolveBodyMotion(hold, agent(3, 12'000.0), aimAt(0.0), k_t0 + k_frame)
                     .utility_arm.has_value());
    EXPECT_FALSE(heldBodyMotion(hold, 3).utility_arm.has_value());
}

// --- the flight tuck ---

// The rotation angle (radians) between two orthonormal frames.
double frameAngle(BoneFrame const& a, BoneFrame const& b) {
    double const trace = dot(a.right, b.right) + dot(a.forward, b.forward) + dot(a.up, b.up);
    return std::acos(std::clamp((trace - 1.0) / 2.0, -1.0, 1.0));
}

// Both feet at the flight step of tuck `phi`, nothing else.
BodyMotion seated(suit::SuitType suit, double phi) {
    BodyMotion m;
    m.left_foot = flightTuckStep(suit, phi);
    m.right_foot = m.left_foot;
    return m;
}

TEST(FlightTuckTest, IsZeroForALevelOrBackwardLeanAndPositiveForAForwardOne) {
    EXPECT_EQ(flightTuck(0.0), 0.0);
    EXPECT_EQ(flightTuck(-0.2), 0.0);
    EXPECT_EQ(flightTuck(-k_air_lean_max), 0.0);
    EXPECT_GT(flightTuck(1.0 * k_deg), 0.0);
}

TEST(FlightTuckTest, IsMonotoneAndCappedAtTheMaximum) {
    double previous = flightTuck(0.0);
    for (int i = 1; i <= 400; ++i) {
        double const t = flightTuck(i * 0.1 * k_deg);
        EXPECT_GE(t, previous);
        EXPECT_LE(t, k_flight_tuck_max);
        previous = t;
    }
    double const cap_pitch = k_flight_tuck_max / k_flight_tuck_gain;
    EXPECT_LT(flightTuck(cap_pitch * 0.9), k_flight_tuck_max);
    EXPECT_DOUBLE_EQ(flightTuck(cap_pitch * 1.1), k_flight_tuck_max);
    EXPECT_DOUBLE_EQ(flightTuck(1.5), k_flight_tuck_max);
}

TEST(FlightTuckStepTest, IsTheZeroStepAtZeroTuck) {
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(flightTuckStep(suit, 0.0), FootStep{}) << suit::name(suit);
    }
}

TEST(FlightTuckStepTest, ForwardAndLiftRiseStrictlyWithTheTuckAndRightAndPitchStayZero) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        FootStep previous = flightTuckStep(suit, 0.0);
        for (int i = 1; i <= 40; ++i) {
            FootStep const step = flightTuckStep(suit, k_flight_tuck_max * i / 40.0);
            EXPECT_GT(step.forward, previous.forward);
            EXPECT_GT(step.lift, previous.lift);
            EXPECT_QUANTITY_EQ(step.right, 0.0 * mm);
            EXPECT_EQ(step.pitch, 0.0);
            previous = step;
        }
    }
}

// Both feet at the step: each thigh turns by the tuck about a hip that stays put, its knee coming
// forward and up; each shin and foot keeps its rest orientation; left and right alike.
TEST(FlightTuckStepTest, SeatsTheThighsByTheTuckAndKeepsTheShinsAndHipsAtRest) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = airborne(suit, 0.0, 0.0);
        WeaponAim const aim = aimAt(0.0);
        SkeletonPose const rest = torsoSkeletonPose(state, aim.frame, BodyMotion{});
        for (double const deg : {10.0, 20.0, 30.0, 40.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " phi " << deg);
            SkeletonPose const pose =
                torsoSkeletonPose(state, aim.frame, seated(suit, deg * k_deg));
            for (auto const& [thigh, shin, foot] :
                 {std::array{Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot},
                  std::array{Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot}}) {
                BoneFrame const& t0 = rest.bones[toUnderlying(thigh)];
                BoneFrame const& t1 = pose.bones[toUnderlying(thigh)];
                EXPECT_NEAR(frameAngle(t0, t1), deg * k_deg, 0.1 * k_deg);
                EXPECT_LE(
                    frameAngle(rest.bones[toUnderlying(shin)], pose.bones[toUnderlying(shin)]),
                    0.1 * k_deg);
                EXPECT_LE(
                    frameAngle(rest.bones[toUnderlying(foot)], pose.bones[toUnderlying(foot)]),
                    0.1 * k_deg);
                EXPECT_QUANTITY_NEAR(t0.origin.x, t1.origin.x, 1e-6 * mm);
                EXPECT_QUANTITY_NEAR(t0.origin.y, t1.origin.y, 1e-6 * mm);
                EXPECT_QUANTITY_NEAR(t0.origin.z, t1.origin.z, 1e-6 * mm);
                // Yaw 0: the heading is +x. The knee swings ahead of and above its rest place.
                BoneFrame const& k0 = rest.bones[toUnderlying(shin)];
                BoneFrame const& k1 = pose.bones[toUnderlying(shin)];
                EXPECT_GT(k1.origin.x, k0.origin.x);
                EXPECT_GT(k1.origin.z, k0.origin.z);
            }
            BoneFrame const& l = pose.bones[toUnderlying(Bone::k_left_shin)];
            BoneFrame const& r = pose.bones[toUnderlying(Bone::k_right_shin)];
            EXPECT_QUANTITY_NEAR(l.origin.x, r.origin.x, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(l.origin.z, r.origin.z, 1e-6 * mm);
        }
    }
}

TEST(FlightTuckOfTest, RoundTripsTheStepOverTheRange) {
    for (suit::SuitType const suit : k_suits) {
        for (int i = 0; i <= 80; ++i) {
            double const phi = k_flight_tuck_max * i / 80.0;
            EXPECT_NEAR(flightTuckOf(suit, seated(suit, phi)), phi, 1e-9)
                << suit::name(suit) << " " << phi;
        }
    }
}

TEST(FlightTuckOfTest, IsZeroForTheZeroMotionLevelFeetAndAFootBehind) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        EXPECT_EQ(flightTuckOf(suit, BodyMotion{}), 0.0);
        BodyMotion level = seated(suit, 20.0 * k_deg);
        level.feet_level = 1.0;
        EXPECT_EQ(flightTuckOf(suit, level), 0.0);
        level.feet_level = 0.5;
        EXPECT_EQ(flightTuckOf(suit, level), 0.0);
        BodyMotion behind = seated(suit, 20.0 * k_deg);
        behind.left_foot.forward = -behind.left_foot.forward;
        EXPECT_EQ(flightTuckOf(suit, behind), 0.0);
    }
}

TEST(FlightTuckOfTest, AWalkingStrideGivesZero) {
    for (suit::SuitType const suit : k_suits) {
        BodyMotion const walker =
            bodyMotionTarget(walking(suit, briskRunMmS(), 0.0), aimAt(0.0), {}, 0.25);
        ASSERT_NE(walker.left_foot, walker.right_foot);
        BodyMotion unlevelled = walker;
        unlevelled.feet_level = 0.0;
        EXPECT_EQ(flightTuckOf(suit, walker), 0.0) << suit::name(suit);
        EXPECT_EQ(flightTuckOf(suit, unlevelled), 0.0) << suit::name(suit);
    }
}

TEST(FlightTuckOfTest, AStepBeyondTheLargestClampsToTheMaximum) {
    for (suit::SuitType const suit : k_suits) {
        BodyMotion far = seated(suit, k_flight_tuck_max);
        far.left_foot.forward += 50.0 * mm;
        far.right_foot.forward += 80.0 * mm;
        EXPECT_DOUBLE_EQ(flightTuckOf(suit, far), k_flight_tuck_max) << suit::name(suit);
    }
}

TEST(FlightTuckOfTest, ReadsOnlyTheSmallerForwardStepNotTheLift) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        BodyMotion const m = seated(suit, 15.0 * k_deg);
        BodyMotion lifted = m;
        lifted.left_foot.lift = 0.0 * mm;
        lifted.right_foot.lift = 300.0 * mm;
        EXPECT_EQ(flightTuckOf(suit, lifted), flightTuckOf(suit, m));
        BodyMotion uneven = m;
        uneven.right_foot = flightTuckStep(suit, 30.0 * k_deg);
        EXPECT_NEAR(flightTuckOf(suit, uneven), 15.0 * k_deg, 1e-9);
    }
}

// --- bodyMotionTarget: the flight rule's feet per class ---

TEST(BodyMotionTargetFlightTuckTest, AirborneForwardSeatsBothFeetAtTheTuckOfTheLean) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        for (double const share : {0.1, 0.5, 1.0, 2.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " share " << share);
            BodyMotion const m = bodyMotionTarget(airborne(suit, full * share, 0.0), aimAt(0.0));
            EXPECT_GT(m.root_pitch, 0.0);
            FootStep const want = flightTuckStep(suit, flightTuck(m.root_pitch));
            EXPECT_GT(want.forward, 0.0 * mm);
            EXPECT_EQ(m.left_foot, want);
            EXPECT_EQ(m.right_foot, want);
            EXPECT_EQ(m.feet_level, 0.0);
        }
    }
}

TEST(BodyMotionTargetFlightTuckTest, AFasterForwardFlightTucksNoLess) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        Length previous{};
        for (int i = 0; i <= 12; ++i) {
            BodyMotion const m = bodyMotionTarget(airborne(suit, full * i / 10.0, 0.0), aimAt(0.0));
            EXPECT_GE(m.right_foot.forward, previous) << suit::name(suit) << " " << i;
            previous = m.right_foot.forward;
        }
    }
}

TEST(BodyMotionTargetFlightTuckTest, AirborneBackwardOrSidewaysKeepsTheLegsStraight) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        for (auto const& [vx, vy] : {std::pair{-full, 0.0}, std::pair{-full / 2.0, 0.0},
                                     std::pair{0.0, full}, std::pair{0.0, -full}}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " v " << vx << "," << vy);
            BodyMotion const m = bodyMotionTarget(airborne(suit, vx, vy), aimAt(0.0));
            expectNoStride(m);
            EXPECT_EQ(m.feet_level, 0.0);
        }
    }
}

// Preparing to ski in flight is the ski stance: no flight lean, straight legs on level feet.
TEST(BodyMotionTargetFlightTuckTest, PreparingInFlightKeepsTheLegsStraight) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    AgentPresentation preparing;
    preparing.ski_preparing = true;
    for (suit::SuitType const suit : k_suits) {
        BodyMotion const m = bodyMotionTarget(airborne(suit, full, 0.0), aimAt(0.0), preparing);
        SCOPED_TRACE(suit::name(suit));
        expectNoStride(m);
        EXPECT_EQ(m.root_pitch, 0.0);
        EXPECT_EQ(m.root_roll, 0.0);
        EXPECT_EQ(m.feet_level, 1.0);
    }
}

TEST(BodyMotionTargetFlightTuckTest, StructureSupportedDoesNotTuckAndStandsLevel) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    AgentPresentation attached;
    attached.structure_supported = true;
    for (suit::SuitType const suit : k_suits) {
        BodyMotion const m = bodyMotionTarget(airborne(suit, full, 0.0), aimAt(0.0), attached);
        SCOPED_TRACE(suit::name(suit));
        expectNoStride(m);
        EXPECT_EQ(m.feet_level, 1.0);
    }
}

TEST(BodyMotionTargetFlightTuckTest, OnTheGroundSkiingOrLockedTheFeetAreNotSeated) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        BodyMotion const standing = bodyMotionTarget(grounded(suit), aimAt(0.0));
        expectNoStride(standing);
        EXPECT_EQ(standing.feet_level, 1.0);
        BodyMotion const walker = bodyMotionTarget(walking(suit, briskRunMmS(), 0.0), aimAt(0.0));
        EXPECT_NE(walker.left_foot, walker.right_foot);
        EXPECT_EQ(walker.feet_level, 1.0);
        PlayerState skiing = walking(suit, full, 0.0);
        skiing.live.body.skiing = true;
        BodyMotion const ski = bodyMotionTarget(skiing, aimAt(0.0));
        expectNoStride(ski);
        EXPECT_EQ(ski.feet_level, 1.0);
        PlayerState locked = skiing;
        locked.live.body.ski_locked = true;
        double const n = std::sqrt(0.3 * 0.3 + 0.95 * 0.95);
        locked.live.body.ski_normal = Vec3<double>{0.3 / n, 0.0, 0.95 / n};
        BodyMotion const lock = bodyMotionTarget(locked, aimAt(0.0));
        expectNoStride(lock);
        EXPECT_EQ(lock.feet_level, 0.0);
    }
}

// --- resolveBodyMotion: the flight feet ---

// The largest change of any foot field between two motions.
Length footJump(BodyMotion const& a, BodyMotion const& b) {
    Length worst{};
    for (auto const& [p, q] :
         {std::pair{a.left_foot, b.left_foot}, std::pair{a.right_foot, b.right_foot}}) {
        worst = std::max<Length>(
            {worst, abs(p.right - q.right), abs(p.forward - q.forward), abs(p.lift - q.lift)});
    }
    return worst;
}

PlayerState flier(std::uint64_t id, suit::SuitType suit, double vx_mm_s) {
    PlayerState state = airborne(suit, vx_mm_s, 0.0);
    state.spawn.agent_id = id;
    return state;
}

// Held in a forward flight, the drawn feet settle on the seated step of the drawn lean.
TEST(BodyMotionHoldFlightTest, TheFlightFeetReachTheDrawnMotion) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const still = flier(7, suit, 0.0);
        PlayerState const fast = flier(7, suit, full);
        BodyMotionHold hold;
        static_cast<void>(resolveBodyMotion(hold, still, aimAt(0.0), k_t0));
        BodyMotion m{};
        for (int t = 1; t < 300; ++t)
            m = resolveBodyMotion(hold, fast, aimAt(0.0), k_t0 + t * k_frame);
        EXPECT_NEAR(m.root_pitch, k_air_lean_max, 1e-6);
        EXPECT_NEAR(flightTuckOf(suit, m), flightTuck(m.root_pitch), 1e-6);
        EXPECT_EQ(m.left_foot, m.right_foot);
    }
}

// A first call (a snap) in flight draws the target's seated feet, and the next frame keeps them.
TEST(BodyMotionHoldFlightTest, ASnapInFlightDrawsTheSeatedFeetWithoutAPop) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const fast = flier(8, suit, full);
        BodyMotion const target = bodyMotionTarget(fast, aimAt(0.0));
        BodyMotionHold hold;
        BodyMotion const first = resolveBodyMotion(hold, fast, aimAt(0.0), k_t0);
        expectSameFoot(target.left_foot, first.left_foot);
        expectSameFoot(target.right_foot, first.right_foot);
        BodyMotion const next = resolveBodyMotion(hold, fast, aimAt(0.0), k_t0 + k_frame);
        EXPECT_QUANTITY_NEAR(footJump(first, next), 0.0 * mm, 1e-6 * mm);
    }
}

// From a run into a forward flight and back no foot jumps: quartering the frame time at least
// halves the largest change between frames (a jump would not shrink with the frame). The flight
// ends seated and the run ends with the seat gone.
TEST(BodyMotionHoldFlightTest, WalkToFlightAndBackDoesNotJump) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::array<Length, 2> largest{};
        std::array<std::int64_t, 2> const frames_ns = {1'000'000, 250'000};
        for (std::size_t k = 0; k < 2; ++k) {
            PlayerState run = walking(suit, briskRunMmS(), 0.0);
            run.spawn.agent_id = 9;
            PlayerState const fly = flier(9, suit, full);
            BodyMotionHold hold;
            std::int64_t t = k_t0;
            BodyMotion prev = resolveBodyMotion(hold, run, aimAt(0.0), t);
            auto const go = [&](PlayerState const& state, std::int64_t span_ns) {
                for (std::int64_t const end = t + span_ns; t < end;) {
                    t += frames_ns[k];
                    BodyMotion const m = resolveBodyMotion(hold, state, aimAt(0.0), t);
                    largest[k] = std::max(largest[k], footJump(prev, m));
                    prev = m;
                }
            };
            go(run, 1'000'000'000);
            go(fly, 3'000'000'000);
            EXPECT_NEAR(flightTuckOf(suit, prev), flightTuck(prev.root_pitch), 1e-3);
            EXPECT_GT(prev.right_foot.forward, 0.0 * mm);
            go(run, 3'000'000'000);
            EXPECT_QUANTITY_NEAR(hold.at(9).flight_feet.forward, 0.0 * mm, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(hold.at(9).flight_feet.lift, 0.0 * mm, 1e-6 * mm);
        }
        EXPECT_LT(largest[1], largest[0] / 2.0);
    }
}

// --- the leg swing (bodyMotionTarget's and resolveBodyMotion's `leg_swing`) ---

void expectIdenticalMotion(BodyMotion const& expected, BodyMotion const& actual) {
    EXPECT_EQ(expected.root_pitch, actual.root_pitch);
    EXPECT_EQ(expected.root_roll, actual.root_roll);
    EXPECT_EQ(expected.torso_pitch, actual.torso_pitch);
    EXPECT_EQ(expected.head_pitch, actual.head_pitch);
    EXPECT_EQ(expected.neck_pitch, actual.neck_pitch);
    EXPECT_EQ(expected.hip_back, actual.hip_back);
    EXPECT_QUANTITY_EQ(expected.drop, actual.drop);
    EXPECT_EQ(expected.left_foot, actual.left_foot);
    EXPECT_EQ(expected.right_foot, actual.right_foot);
    EXPECT_EQ(expected.foot_pitch, actual.foot_pitch);
    EXPECT_EQ(expected.foot_roll, actual.foot_roll);
    EXPECT_EQ(expected.board_roll, actual.board_roll);
    EXPECT_QUANTITY_EQ(expected.foot_lift, actual.foot_lift);
    EXPECT_EQ(expected.feet_level, actual.feet_level);
}

// An up-and-back jet seen from the heading at yaw 0 (+x forward, -y right), drifting right.
LegSwingInput const k_swing_input{.steer = Vec3<double>{-1.0, -0.3, 1.0}};

// The root axes bodyMotionTarget documents for `motion` aiming along `aim`.
BoneFrame targetRoot(WeaponAim const& aim, BodyMotion const& motion) {
    detail::HeadingBasis const h = detail::headingBasis(aim.frame);
    return detail::rolledFrame(detail::pitchedFrame(BoneFrame{.origin = {},
                                                              .right = h.right,
                                                              .forward = h.horizontal,
                                                              .up = Vec3<double>{0.0, 0.0, 1.0}},
                                                    motion.root_pitch),
                               motion.root_roll);
}

struct SwingCase {
    char const* name;
    PlayerState state;
    AgentPresentation presentation;
};

// Every state class: standing, walking, skiing, locked, preparing and airborne.
std::vector<SwingCase> swingCases(suit::SuitType suit) {
    double const top = topMmS();
    PlayerState skiing = walking(suit, top, top * 0.3);
    skiing.live.body.skiing = true;
    PlayerState locked = skiing;
    locked.live.body.grounded = false;
    locked.live.body.ski_locked = true;
    locked.live.body.ski_normal = Vec3<double>{1.0, 0.0, 0.0};
    AgentPresentation preparing;
    preparing.ski_preparing = true;
    PlayerState airborne_skiing = airborne(suit, top, 0.0);
    airborne_skiing.live.body.skiing = true;
    return {{"standing", grounded(suit), {}},
            {"walking", walking(suit, top, top * 0.3), {}},
            {"skiing", skiing, {}},
            {"locked", locked, {}},
            {"preparing", walking(suit, top * 0.5, 0.0), preparing},
            {"preparing airborne", airborne(suit, top, 0.0), preparing},
            {"airborne skiing", airborne_skiing, {}},
            {"airborne", airborne(suit, top, -top * 0.5, 2000.0), {}}};
}

TEST(BodyMotionTargetLegSwingTest, TheDefaultInputIsTheCallWithoutIt) {
    for (suit::SuitType const suit : k_suits) {
        for (SwingCase const& c : swingCases(suit)) {
            SCOPED_TRACE(c.name);
            WeaponAim const aim = aimAt(10.0);
            std::optional<Vec3<double>> const lagged = Vec3<double>{500.0, 0.0, 0.0};
            expectIdenticalMotion(
                bodyMotionTarget(c.state, aim, c.presentation, 0.25, lagged),
                bodyMotionTarget(c.state, aim, c.presentation, 0.25, lagged, LegSwingInput{}));
        }
    }
}

// The flight lean bodyMotionTarget documents for an airborne `state` aiming along `aim` with the
// steer `steer`: the velocity lean V plus the key lean, capped by flightLean at k_air_lean_max.
SteerLean expectedFlightLean(PlayerState const& state, WeaponAim const& aim,
                             Vec3<double> const& steer) {
    detail::HeadingBasis const h = detail::headingBasis(aim.frame);
    Vec3<double> const v{
        static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
        static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)),
        static_cast<double>(state.live.body.velocity.z.numerical_value_in(mm / s))};
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    SteerLean const velocity_lean{
        .pitch = k_air_lean_max * std::clamp(dot(v, h.horizontal) / full, -1.0, 1.0),
        .roll = k_air_lean_max * std::clamp(dot(v, h.right) / full, -1.0, 1.0)};
    return flightLean(velocity_lean, steerShareOf(steer, h.horizontal, h.right), k_air_lean_max);
}

// The ski stance's lean for `steer` aiming along `aim`.
SteerLean expectedSkiLean(WeaponAim const& aim, Vec3<double> const& steer) {
    detail::HeadingBasis const h = detail::headingBasis(aim.frame);
    return skiSteerLean(steerShareOf(steer, h.horizontal, h.right));
}

void expectRoot(SteerLean const& expected, BodyMotion const& m) {
    EXPECT_NEAR(m.root_pitch, expected.pitch, 1e-12);
    EXPECT_NEAR(m.root_roll, expected.roll, 1e-12);
}

// The look fields applyLookPose gives the root of `m` at the aim's elevation.
void expectLookOfTheRoot(WeaponAim const& aim, BodyMotion const& m) {
    BodyMotion root;
    root.root_pitch = m.root_pitch;
    root.root_roll = m.root_roll;
    BodyMotion const look = applyLookPose(root, std::asin(std::clamp(aim.frame.z, -1.0, 1.0)));
    EXPECT_EQ(m.torso_pitch, look.torso_pitch);
    EXPECT_EQ(m.head_pitch, look.head_pitch);
    EXPECT_EQ(m.neck_pitch, look.neck_pitch);
    EXPECT_EQ(m.hip_back, look.hip_back);
}

// Airborne, not skiing: the root is the flight lean of the velocity and the held keys, both feet
// the swing taken in that root, and the rest is the flight rule's (no drop, no level feet, the
// look of the leaned root).
TEST(BodyMotionTargetLegSwingTest, AirborneNotSkiingASwingSetsBothFeetAndTheFootRoll) {
    for (suit::SuitType const suit : k_suits) {
        for (PlayerState const& state :
             {airborne(suit, 0.0, 0.0), airborne(suit, 12'000.0, -6'000.0, 3000.0),
              airborne(suit, -9'000.0, 4'000.0)}) {
            WeaponAim const aim = aimAt(-20.0);
            BodyMotion const with =
                bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, k_swing_input);
            expectRoot(expectedFlightLean(state, aim, k_swing_input.steer), with);
            std::optional<LegSwing> const swing = legSwingOf(k_swing_input, targetRoot(aim, with));
            ASSERT_TRUE(swing.has_value());
            FootStep const step = legSwingStep(suit, *swing);
            EXPECT_EQ(with.left_foot, step);
            EXPECT_EQ(with.right_foot, step);
            EXPECT_EQ(with.foot_roll, legSwingFootRoll(*swing));
            EXPECT_QUANTITY_EQ(with.drop, 0.0 * mm);
            EXPECT_EQ(with.feet_level, 0.0);
            EXPECT_EQ(with.foot_pitch, 0.0);
            EXPECT_EQ(with.board_roll, 0.0);
            expectLookOfTheRoot(aim, with);
        }
    }
}

// A steer with no swing: pure down leaves the motion as without any input; a forward down-jet
// leans the body toward the key and seats the feet at that lean's tuck, with no foot roll.
TEST(BodyMotionTargetLegSwingTest, AnEmptySwingLeavesTheFlightRule) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = airborne(suit, 15'000.0, 0.0);
        WeaponAim const aim = aimAt(0.0);
        LegSwingInput const down{.steer = Vec3<double>{0.0, 0.0, -1.0}};
        expectIdenticalMotion(bodyMotionTarget(state, aim),
                              bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, down));
        // A down-jet has no swing; its forward part is a held key.
        LegSwingInput const forward_down{.steer = Vec3<double>{1.0, 0.0, -1.0}};
        BodyMotion const m = bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, forward_down);
        expectRoot(expectedFlightLean(state, aim, forward_down.steer), m);
        expectFlightFeet(suit, m);
        EXPECT_EQ(m.foot_roll, 0.0);
        EXPECT_EQ(m.feet_level, 0.0);
    }
}

// Off the flight rule's swing the steer swings no leg: standing, walking and locked it changes
// nothing; in the ski stance (skiing on the ground, preparing on the ground or in the air) it
// leans the root by skiSteerLean on level feet (straight, or a walker's stride); airborne skiing it
// leans the root by the flight lean and the feet keep that lean's tuck.
TEST(BodyMotionTargetLegSwingTest, OffTheFlightRuleTheSwingHasNoEffect) {
    for (suit::SuitType const suit : k_suits) {
        for (SwingCase const& c : swingCases(suit)) {
            std::string const name = c.name;
            if (name == "airborne") continue;
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " " << name);
            WeaponAim const aim = aimAt(10.0);
            BodyMotion const without = bodyMotionTarget(c.state, aim, c.presentation, 0.25);
            BodyMotion const with =
                bodyMotionTarget(c.state, aim, c.presentation, 0.25, std::nullopt, k_swing_input);
            if (name == "standing" || name == "walking" || name == "locked") {
                expectIdenticalMotion(without, with);
            } else if (name == "airborne skiing") {
                expectRoot(expectedFlightLean(c.state, aim, k_swing_input.steer), with);
                expectFlightFeet(suit, with);
                EXPECT_EQ(with.foot_roll, 0.0);
            } else {
                expectRoot(expectedSkiLean(aim, k_swing_input.steer), with);
                // A walker preparing to ski keeps the walking rule's stride.
                if (walksOnFoot(c.state)) {
                    EXPECT_EQ(with.left_foot, without.left_foot);
                    EXPECT_EQ(with.right_foot, without.right_foot);
                } else {
                    expectNoStride(with);
                }
                EXPECT_EQ(with.feet_level, 1.0);
                EXPECT_EQ(with.foot_roll, 0.0);
                EXPECT_EQ(with.foot_pitch, 0.0);
                EXPECT_EQ(with.board_roll, 0.0);
            }
        }
    }
}

// Field `i` of the feet: 0..3 the left foot's right, forward, lift (mm) and pitch, 4..7 the right
// foot's.
double footField(BodyMotion const& m, int i) {
    FootStep const& f = i < 4 ? m.left_foot : m.right_foot;
    switch (i % 4) {
        case 0:
            return f.right.numerical_value_in(mm);
        case 1:
            return f.forward.numerical_value_in(mm);
        case 2:
            return f.lift.numerical_value_in(mm);
        default:
            return f.pitch;
    }
}

// From the tuck of a forward lean the swing comes in monotonically, without overshoot, and is
// reached within a second of 10 ms frames.
TEST(ResolveBodyMotionLegSwingTest, FromTheTuckTheFeetAndFootRollMoveMonotonicallyOntoTheSwing) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = airborne(suit, 20'000.0, 0.0);
        state.spawn.agent_id = 7;
        WeaponAim const aim = aimAt(0.0);
        BodyMotionHold hold;
        std::int64_t now = 1'000'000'000;
        BodyMotion const start = resolveBodyMotion(hold, state, aim, now);
        ASSERT_GT(flightTuckOf(suit, start), 0.0);
        BodyMotion const target =
            bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, k_swing_input);
        BodyMotion previous = start;
        for (int frame = 1; frame <= 100; ++frame) {
            now += 10'000'000;
            BodyMotion const m = resolveBodyMotion(hold, state, aim, now, {}, k_swing_input);
            for (int i = 0; i < 8; ++i) {
                double const from = footField(start, i);
                double const to = footField(target, i);
                double const v = footField(m, i);
                EXPECT_LE(std::abs(v - to), std::abs(footField(previous, i) - to) + 1e-9)
                    << suit::name(suit) << " field " << i << " frame " << frame;
                EXPECT_GE(v, std::min(from, to) - 1e-9);
                EXPECT_LE(v, std::max(from, to) + 1e-9);
            }
            EXPECT_LE(std::abs(m.foot_roll - target.foot_roll),
                      std::abs(previous.foot_roll - target.foot_roll) + 1e-12);
            EXPECT_GE(m.foot_roll, std::min(start.foot_roll, target.foot_roll) - 1e-12);
            EXPECT_LE(m.foot_roll, std::max(start.foot_roll, target.foot_roll) + 1e-12);
            previous = m;
        }
        for (int i = 0; i < 8; ++i) {
            double const tolerance = i % 4 == 3 ? 1e-3 : 1.0;
            EXPECT_NEAR(footField(previous, i), footField(target, i), tolerance)
                << suit::name(suit) << " field " << i;
        }
        EXPECT_NEAR(previous.foot_roll, target.foot_roll, 1e-3);
    }
}

TEST(ResolveBodyMotionLegSwingTest, ASnapLandsOnTheSwingTarget) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = airborne(suit, 20'000.0, 5'000.0);
        state.spawn.agent_id = 9;
        WeaponAim const aim = aimAt(0.0);
        BodyMotionHold hold;
        std::int64_t const t0 = 1'000'000'000;
        static_cast<void>(resolveBodyMotion(hold, state, aim, t0));
        BodyMotion const m =
            resolveBodyMotion(hold, state, aim, t0 + k_body_motion_snap_ns + 1, {}, k_swing_input);
        BodyMotion const target =
            bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, k_swing_input);
        EXPECT_EQ(m.left_foot, target.left_foot);
        EXPECT_EQ(m.right_foot, target.right_foot);
        EXPECT_EQ(m.foot_roll, target.foot_roll);
    }
}

// --- the key lean (bodyMotionTarget's `leg_swing.steer` in flight and in the ski stance) ---

// At yaw 0 and a level aim the heading is +x and its right -y.
LegSwingInput keyed(double forward, double right) {
    return LegSwingInput{.steer = Vec3<double>{forward, -right, 0.0}};
}

TEST(BodyMotionTargetKeyLeanTest, HoveringAKeyLeansTheKeyLeanTowardIt) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const hover = airborne(suit, 0.0, 0.0);
        BodyMotion const forward =
            bodyMotionTarget(hover, aimAt(0.0), {}, 0.0, std::nullopt, keyed(1.0, 0.0));
        EXPECT_DOUBLE_EQ(forward.root_pitch, k_air_steer_lean);
        EXPECT_NEAR(forward.root_roll, 0.0, 1e-15);
        BodyMotion const right =
            bodyMotionTarget(hover, aimAt(0.0), {}, 0.0, std::nullopt, keyed(0.0, 1.0));
        EXPECT_DOUBLE_EQ(right.root_roll, k_air_steer_lean);
        EXPECT_NEAR(right.root_pitch, 0.0, 1e-15);
    }
}

TEST(BodyMotionTargetKeyLeanTest, AtFullForwardSpeedTheBackKeyTakesTheKeyLeanAway) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        BodyMotion const m = bodyMotionTarget(airborne(suit, full, 0.0), aimAt(0.0), {}, 0.0,
                                              std::nullopt, keyed(-1.0, 0.0));
        EXPECT_NEAR(m.root_pitch, k_air_lean_max - k_air_steer_lean, 1e-12) << suit::name(suit);
        EXPECT_NEAR(m.root_roll, 0.0, 1e-12) << suit::name(suit);
    }
}

TEST(BodyMotionTargetKeyLeanTest, ADiagonalFullSpeedWithNoKeyLeansTheCapAlongTheDiagonal) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        for (auto const [vx, vy] : {std::pair{1.0, 1.0}, std::pair{1.0, -1.0}, std::pair{-1.0, 1.0},
                                    std::pair{-1.0, -1.0}}) {
            BodyMotion const m = bodyMotionTarget(airborne(suit, vx * full, vy * full), aimAt(0.0));
            EXPECT_NEAR(std::hypot(m.root_pitch, m.root_roll), k_air_lean_max, 1e-12)
                << suit::name(suit);
            EXPECT_NEAR(std::abs(m.root_pitch), std::abs(m.root_roll), 1e-12);
        }
    }
}

TEST(BodyMotionTargetKeyLeanTest, NoFlightStateLeansLongerThanTheCap) {
    double const full = k_air_lean_full_speed.numerical_value_in(mm / s);
    for (suit::SuitType const suit : k_suits) {
        for (int i = -4; i <= 4; ++i) {
            for (int j = -4; j <= 4; ++j) {
                PlayerState const state = airborne(suit, full * i / 2.0, full * j / 2.0, 3000.0);
                for (int k = -1; k < 8; ++k) {
                    double const a = k * std::numbers::pi / 4.0;
                    LegSwingInput const input =
                        k < 0 ? LegSwingInput{} : keyed(std::cos(a), std::sin(a));
                    for (double const pitch_deg : {-45.0, 0.0, 30.0}) {
                        BodyMotion const m =
                            bodyMotionTarget(state, aimAt(pitch_deg), {}, 0.0, std::nullopt, input);
                        EXPECT_LE(std::hypot(m.root_pitch, m.root_roll), k_air_lean_max + 1e-12)
                            << suit::name(suit) << " v " << i << "," << j << " key " << k;
                    }
                }
            }
        }
    }
}

PlayerState groundSkier(suit::SuitType suit) {
    PlayerState state = walking(suit, briskRunMmS(), 0.0);
    state.live.body.skiing = true;
    return state;
}

// The hip-to-ankle distance (mm) of one leg of `state` posed by `motion`.
double legSpanMm(PlayerState const& state, WeaponAim const& aim, BodyMotion const& motion,
                 Bone thigh, Bone foot) {
    SkeletonPose const pose = torsoSkeletonPose(state, aim.frame, motion);
    return magnitude(pose.bones[toUnderlying(foot)].origin - pose.bones[toUnderlying(thigh)].origin)
        .numerical_value_in(mm);
}

TEST(BodyMotionTargetKeyLeanTest, AGroundSkierWithNoKeyCrouchesUnleanedOnLevelFeet) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        for (double const pitch_deg : {-30.0, 0.0, 20.0}) {
            WeaponAim const aim = aimAt(pitch_deg);
            BodyMotion const m = bodyMotionTarget(groundSkier(suit), aim);
            EXPECT_EQ(m.root_pitch, 0.0);
            EXPECT_EQ(m.root_roll, 0.0);
            EXPECT_EQ(m.feet_level, 1.0);
            EXPECT_QUANTITY_EQ(m.drop, crouchDrop(suit));
            expectNoStride(m);
            expectLookOfTheRoot(aim, m);
        }
    }
}

TEST(BodyMotionTargetKeyLeanTest, AGroundSkierLeansIntoTheKeyAndTheInsideKneeBendsDeeper) {
    WeaponAim const aim = aimAt(0.0);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState const state = groundSkier(suit);
        BodyMotion const right =
            bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, keyed(0.0, 1.0));
        EXPECT_DOUBLE_EQ(right.root_roll, k_ski_steer_lean);
        EXPECT_NEAR(right.root_pitch, 0.0, 1e-15);
        EXPECT_GT(right.drop, crouchDrop(suit));
        EXPECT_EQ(right.feet_level, 1.0);
        BodyMotion crouched;
        crouched.drop = crouchDrop(suit);
        EXPECT_NEAR(legSpanMm(state, aim, right, Bone::k_left_thigh, Bone::k_left_foot),
                    legSpanMm(state, aim, crouched, Bone::k_left_thigh, Bone::k_left_foot), 1e-6);
        EXPECT_LT(legSpanMm(state, aim, right, Bone::k_right_thigh, Bone::k_right_foot),
                  legSpanMm(state, aim, crouched, Bone::k_right_thigh, Bone::k_right_foot));
        BodyMotion const back =
            bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, keyed(-1.0, 0.0));
        EXPECT_DOUBLE_EQ(back.root_pitch, -k_ski_steer_lean_back);
        EXPECT_GE(back.drop, crouchDrop(suit));
    }
}

TEST(BodyMotionTargetKeyLeanTest, LockedAndOnFootAnyKeyChangesNothing) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState locked = groundSkier(suit);
        locked.live.body.grounded = false;
        locked.live.body.ski_locked = true;
        locked.live.body.ski_normal = Vec3<double>{1.0, 0.0, 0.0};
        AgentPresentation attached;
        attached.structure_supported = true;
        for (auto const& [name, state, presentation] :
             {std::tuple{"standing", grounded(suit), AgentPresentation{}},
              std::tuple{"walking", walking(suit, briskRunMmS(), 400.0), AgentPresentation{}},
              std::tuple{"on a structure", airborne(suit, 900.0, 0.0), attached},
              std::tuple{"locked", locked, AgentPresentation{}}}) {
            for (int k = 0; k < 8; ++k) {
                double const a = k * std::numbers::pi / 4.0;
                for (double const z : {0.0, 1.0}) {
                    LegSwingInput input = keyed(std::cos(a), std::sin(a));
                    input.steer.z = z;
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " " << name << " key " << k << " z " << z);
                    WeaponAim const aim = aimAt(10.0);
                    expectIdenticalMotion(
                        bodyMotionTarget(state, aim, presentation, 0.25),
                        bodyMotionTarget(state, aim, presentation, 0.25, std::nullopt, input));
                }
            }
        }
    }
}

// A walker preparing to ski takes the walking rule's feet and drop and keeps the ski stance's
// lean and level feet, the drop raised to levelStanceDrop.
TEST(BodyMotionTargetKeyLeanTest, AWalkerInTheSkiStanceTakesTheWalkingFeetAndTheSkiLean) {
    AgentPresentation preparing;
    preparing.ski_preparing = true;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = walking(suit, briskRunMmS(), 300.0);
        ASSERT_TRUE(walksOnFoot(state));
        for (double const pitch_deg : {-20.0, 0.0, 25.0}) {
            WeaponAim const aim = aimAt(pitch_deg);
            double const theta = std::asin(std::clamp(aim.frame.z, -1.0, 1.0));
            for (LegSwingInput const& input :
                 {LegSwingInput{}, keyed(0.0, 1.0), keyed(-1.0, 0.0)}) {
                SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
                BodyMotion const m =
                    bodyMotionTarget(state, aim, preparing, 0.3, std::nullopt, input);
                BodyMotion const unkeyed = bodyMotionTarget(state, aim, preparing, 0.3);
                expectRoot(expectedSkiLean(aim, input.steer), m);
                EXPECT_EQ(m.feet_level, 1.0);
                EXPECT_EQ(m.left_foot, unkeyed.left_foot);
                EXPECT_EQ(m.right_foot, unkeyed.right_foot);
                EXPECT_NE(m.left_foot, m.right_foot);
                EXPECT_QUANTITY_EQ(m.drop, std::max(walkDrop(suit) * walkLookScale(theta),
                                                    levelStanceDrop(state, aim.frame, m)));
            }
        }
    }
}

// Skiing with a key pressed and released, the drawn motion settles on each target and its feet
// stay level throughout.
TEST(ResolveBodyMotionKeyLeanTest, AKeyPressAndReleaseOnSkisSettlesAndKeepsTheFeetLevel) {
    WeaponAim const aim = aimAt(0.0);
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        PlayerState state = groundSkier(suit);
        state.spawn.agent_id = 11;
        BodyMotionHold hold;
        std::int64_t t = k_t0;
        static_cast<void>(resolveBodyMotion(hold, state, aim, t));
        BodyMotion m{};
        for (LegSwingInput const& input : {keyed(0.0, 1.0), LegSwingInput{}, keyed(1.0, -1.0)}) {
            for (int frame = 0; frame < 240; ++frame) {
                t += k_frame;
                m = resolveBodyMotion(hold, state, aim, t, {}, input);
                EXPECT_EQ(m.feet_level, 1.0) << frame;
            }
            BodyMotion const target = bodyMotionTarget(state, aim, {}, 0.0, std::nullopt, input);
            expectMotionNear(target, m, 1e-6);
            expectSameFoot(target.left_foot, m.left_foot);
            expectSameFoot(target.right_foot, m.right_foot);
        }
    }
}

}  // namespace
}  // namespace unbound
