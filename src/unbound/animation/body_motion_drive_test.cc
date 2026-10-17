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
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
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
// the torso bends or the body leans forward (root_roll zero); standing that is the whole
// documented follow range [-74, +65] degrees.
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
        // lookPose's follow range [-(D + B), F] (kinematics/look_rig.hpp), whole degrees inside it.
        double const lean_rate =
            k_look_lean_back_max / (k_aim_frame_max_elevation - k_look_bend_knee);
        double const low_deg = -(k_look_neck_down_limit + k_look_bend_down_max) / k_deg;
        double const high_deg =
            ((k_look_neck_up_limit - k_look_bend_knee * lean_rate) / (1.0 - lean_rate)) / k_deg;
        for (double pitch_deg = std::ceil(low_deg - 1e-9); pitch_deg <= high_deg;
             pitch_deg += 1.0) {
            WeaponAim const aim = aimAt(pitch_deg);
            EXPECT_NEAR(headWorldPitch(standing, aim, bodyMotionTarget(standing, aim)),
                        std::asin(aim.frame.z), 1e-9)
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
        int clamped_down = 0;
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
            } else if (unclamped < -k_look_neck_down_limit) {
                ++clamped_down;
                EXPECT_EQ(motion.head_pitch, -k_look_neck_down_limit);
                EXPECT_GT(world, theta - 1e-12);
            }
        }
        EXPECT_GT(clamped_up, 0) << suit::name(suit);
        EXPECT_GT(clamped_down, 0) << suit::name(suit);
    }
}

// --- bodyMotionTarget: the flags ---

TEST(BodyMotionTargetTest, EachSupportFlagAloneSuppressesTheLean) {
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
            EXPECT_EQ(held.root_pitch, 0.0) << suit::name(suit) << " flag " << flag;
            EXPECT_EQ(held.root_roll, 0.0) << suit::name(suit) << " flag " << flag;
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

TEST(ApproachBodyMotionTest, ZeroAndNegativeElapsedReturnTheCurrentMotion) {
    for (std::int64_t const elapsed :
         {std::int64_t{0}, std::int64_t{-1}, std::int64_t{-50'000'000}}) {
        expectSameMotion(k_from, approachBodyMotion(k_from, k_to, elapsed));
    }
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

TEST(BodyMotionHoldTest, TheSamePoseTimeTwiceIsIdempotent) {
    BodyMotionHold hold;
    static_cast<void>(resolveBodyMotion(hold, agent(3, 0.0), aimAt(0.0), k_t0));
    BodyMotion const once = resolveBodyMotion(hold, agent(3, 15'000.0), aimAt(0.0), k_t0 + k_frame);
    BodyMotion const twice =
        resolveBodyMotion(hold, agent(3, 15'000.0), aimAt(0.0), k_t0 + k_frame);
    expectSameMotion(once, twice);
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

TEST(BodyMotionHoldTest, TwoAgentsAreIndependent) {
    BodyMotionHold hold;
    BodyMotion const a0 = resolveBodyMotion(hold, agent(1, 0.0), aimAt(0.0), k_t0);
    static_cast<void>(resolveBodyMotion(hold, agent(2, -9'000.0), aimAt(-30.0), k_t0));
    BodyMotion const a1 = resolveBodyMotion(hold, agent(1, 15'000.0), aimAt(0.0), k_t0 + k_frame);
    BodyMotion const b1 = resolveBodyMotion(hold, agent(2, -9'000.0), aimAt(-30.0), k_t0 + k_frame);
    expectMotionNear(
        approachBodyMotion(a0, bodyMotionTarget(agent(1, 15'000.0), aimAt(0.0)), k_frame), a1,
        1e-12);
    expectSameMotion(bodyMotionTarget(agent(2, -9'000.0), aimAt(-30.0)), b1);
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

// The horizontal speed above which the leg term limits the half step (bodyMotionTarget).
double legLimitedMmS(suit::SuitType suit) {
    return restLegLength(suit).numerical_value_in(mm) * k_step_half_leg_share /
           (static_cast<double>(k_step_half_time_ns) * 1e-9);
}

// The half step bodyMotionTarget documents for horizontal speed `speed_mm_s`.
Length halfStep(suit::SuitType suit, double speed_mm_s) {
    Length const timed = speed_mm_s * static_cast<double>(k_step_half_time_ns) * 1e-9 * mm;
    return std::min<Length>(restLegLength(suit) * k_step_half_leg_share, timed);
}

void expectNoStride(BodyMotion const& m) {
    EXPECT_QUANTITY_EQ(m.stride_forward, 0.0 * mm);
    EXPECT_QUANTITY_EQ(m.stride_right, 0.0 * mm);
    EXPECT_QUANTITY_EQ(m.stride_lift, 0.0 * mm);
    EXPECT_EQ(m.stride_phase, 0.0);
}

TEST(BodyMotionTargetStrideTest, AtOrBelowTheMinimumSpeedTheLegsRestAndAboveItTheyStep) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        expectNoStride(bodyMotionTarget(walking(suit, minWalkMmS() - 1.0, 0.0), aimAt(0.0)));
        expectNoStride(bodyMotionTarget(walking(suit, minWalkMmS(), 0.0), aimAt(0.0)));
        BodyMotion const above =
            bodyMotionTarget(walking(suit, minWalkMmS() + 1.0, 0.0), aimAt(0.0));
        EXPECT_GT(above.stride_forward, 0.0 * mm);
        EXPECT_GT(above.stride_lift, 0.0 * mm);
    }
}

// Below the leg-limited speed the half step grows with the speed (the time term); beyond it the
// half step is the leg term, the same at every faster speed. The lift is the smaller of its leg
// term and half the half step.
TEST(BodyMotionTargetStrideTest, TheHalfStepIsTheSmallerOfTheTimeAndTheLegTerms) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        double const leg_limited = legLimitedMmS(suit);
        ASSERT_GT(leg_limited, minWalkMmS());
        double const slow = std::round((minWalkMmS() + leg_limited) / 2.0);
        double const fast = std::round(leg_limited * 2.0);
        BodyMotion const at_slow = bodyMotionTarget(walking(suit, slow, 0.0), aimAt(0.0));
        BodyMotion const at_fast = bodyMotionTarget(walking(suit, fast, 0.0), aimAt(0.0));
        BodyMotion const faster = bodyMotionTarget(walking(suit, fast * 2.0, 0.0), aimAt(0.0));
        EXPECT_QUANTITY_NEAR(at_slow.stride_forward, halfStep(suit, slow), 1e-9 * mm);
        EXPECT_LT(at_slow.stride_forward, restLegLength(suit) * k_step_half_leg_share);
        EXPECT_QUANTITY_NEAR(at_fast.stride_forward, restLegLength(suit) * k_step_half_leg_share,
                             1e-9 * mm);
        EXPECT_QUANTITY_NEAR(faster.stride_forward, at_fast.stride_forward, 1e-9 * mm);
        EXPECT_GT(at_fast.stride_forward, at_slow.stride_forward);
        for (BodyMotion const& m : {at_slow, at_fast}) {
            EXPECT_QUANTITY_NEAR(m.stride_lift,
                                 std::min<Length>(restLegLength(suit) * k_step_lift_leg_share,
                                                  m.stride_forward / 2.0),
                                 1e-9 * mm);
        }
    }
}

// The two stride fields are the half step (shortened by the side-step factor 1 / sqrt(1 + 3 c^2),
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
        double const speed = std::round(legLimitedMmS(suit) / 2.0);
        for (Travel const& t : {Travel{speed, 0.0, 1.0, 0.0}, Travel{-speed, 0.0, -1.0, 0.0},
                                Travel{0.0, -speed, 0.0, 1.0}, Travel{0.0, speed, 0.0, -1.0},
                                Travel{3000.0, 3000.0, r, -r}}) {
            double const s_mm_s = std::hypot(t.vx, t.vy);
            Length const a = halfStep(suit, s_mm_s) / std::sqrt(1.0 + 3.0 * t.right * t.right);
            BodyMotion const m = bodyMotionTarget(walking(suit, t.vx, t.vy), aimAt(0.0));
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " v " << t.vx << "," << t.vy);
            EXPECT_QUANTITY_NEAR(m.stride_forward, a * t.ahead, 1e-6 * mm);
            EXPECT_QUANTITY_NEAR(m.stride_right, a * t.right, 1e-6 * mm);
            EXPECT_GT(m.stride_lift, 0.0 * mm);
            EXPECT_EQ(m.stride_phase, 0.0);
        }
    }
}

// Only a grounded suit off its skis steps: airborne, skiing and attached without the ground
// keep the legs still at any speed.
TEST(BodyMotionTargetStrideTest, AirborneSkiingOrAttachedSuppressTheStride) {
    for (suit::SuitType const suit : k_suits) {
        double const speed = legLimitedMmS(suit);
        PlayerState const walker = walking(suit, speed, -speed / 3.0);
        ASSERT_GT(bodyMotionTarget(walker, aimAt(0.0)).stride_forward, 0.0 * mm);
        PlayerState flying = walker;
        flying.live.body.grounded = false;
        PlayerState skiing = walker;
        skiing.live.body.skiing = true;
        AgentPresentation on_structure;
        on_structure.structure_supported = true;
        for (auto const& [state, presentation] :
             {std::pair{flying, AgentPresentation{}}, std::pair{skiing, AgentPresentation{}},
              std::pair{flying, on_structure}}) {
            SCOPED_TRACE(suit::name(suit));
            expectNoStride(bodyMotionTarget(state, aimAt(10.0), presentation));
        }
    }
}

// On a structure top, or skiing a face within the layer (grounded), any horizontal normal or
// a level face: the body does not lean onto it, and the normal changes nothing in the target.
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
                    EXPECT_EQ(m.root_pitch, 0.0);
                    EXPECT_EQ(m.root_roll, 0.0);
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
    PlayerState state = walking(suit, legLimitedMmS(suit), 400.0);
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
        PlayerState const terrain = walking(suit, legLimitedMmS(suit), 400.0);
        for (double const z : {1.0, k_walk_support_cos}) {
            PlayerState const top = onStructure(suit, z);
            for (double const pitch_deg : {-60.0, 0.0, 30.0, 55.0}) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " z " << z << " pitch " << pitch_deg);
                BodyMotion const expected = bodyMotionTarget(terrain, aimAt(pitch_deg));
                BodyMotion const m = bodyMotionTarget(top, aimAt(pitch_deg));
                EXPECT_GT(abs(m.stride_forward) + abs(m.stride_right), 0.0 * mm);
                expectSameMotion(expected, m);
                EXPECT_QUANTITY_EQ(m.stride_forward, expected.stride_forward);
                EXPECT_QUANTITY_EQ(m.stride_right, expected.stride_right);
                EXPECT_QUANTITY_EQ(m.stride_lift, expected.stride_lift);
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

// Inside the full look range it is the target's half step; at any pitch it is that same value.
TEST(UntaperedHalfStepTest, IsTheLevelHalfStepAtEveryViewPitch) {
    for (suit::SuitType const suit : k_suits) {
        for (auto const [vx, vy] : std::vector<std::pair<double, double>>{
                 {legLimitedMmS(suit) / 2.0, 0.0}, {1400.0, -900.0}, {0.0, 5000.0}}) {
            PlayerState const state = walking(suit, std::round(vx), std::round(vy));
            BodyMotion const level = bodyMotionTarget(state, aimAt(0.0));
            Length const level_step = hypot(level.stride_forward, level.stride_right);
            Length const at_level = untaperedHalfStep(state, aimAt(0.0));
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " v " << vx << "," << vy);
            EXPECT_QUANTITY_NEAR(at_level, level_step, 1e-9 * mm);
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
    return resolveBodyMotion(hold, state, aimAt(pitch_deg), k_t0 + k_frame).stride_phase;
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

TEST(BodyMotionHoldStrideTest, WhereTheTaperedHalfStepIsZeroThePhaseIsUnchanged) {
    BodyMotionHold hold;
    PlayerState const state = walking(suit::SuitType::k_medium, 1400.0, 300.0);
    static_cast<void>(resolveBodyMotion(hold, state, aimAt(0.0), k_t0));
    double const walked = resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + k_frame).stride_phase;
    ASSERT_GT(walked, 0.0);
    for (double const pitch_deg : zeroScalePitchesDeg()) {
        ASSERT_EQ(walkLookScale(std::asin(aimAt(pitch_deg).frame.z)), 0.0);
    }
    int t = 2;
    for (double const pitch_deg : zeroScalePitchesDeg()) {
        EXPECT_EQ(resolveBodyMotion(hold, state, aimAt(pitch_deg), k_t0 + t * k_frame).stride_phase,
                  walked)
            << pitch_deg;
        ++t;
    }
}

// A rider skiing a steep face does not advance the phase; on a walkable top it does, at the
// terrain walker's cadence.
TEST(BodyMotionHoldStrideTest, OnAStructureTopThePhaseAdvancesAsOnTerrain) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState top = onStructure(suit, 1.0);
        top.spawn.agent_id = 4;
        PlayerState terrain = walking(suit, legLimitedMmS(suit), 400.0);
        terrain.spawn.agent_id = 4;
        PlayerState steep = walking(suit, legLimitedMmS(suit), 400.0);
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

// Inside the look taper a settled stance foot moves in the world with the body, at (1 - k) times
// the ground speed along the travel (bodyMotionTarget's walking promise).
TEST(BodyMotionHoldStrideTest, InsideTheLookTaperAStanceFootMovesForwardAtTheUntakenShare) {
    constexpr std::int64_t k_tick_ns = 10'000'000;
    for (suit::SuitType const suit : k_suits) {
        double const speed = std::round(legLimitedMmS(suit) / 200.0) * 100.0;
        ASSERT_GT(speed, minWalkMmS());
        auto const step_mm = static_cast<std::int32_t>(std::lround(speed * k_tick_ns * 1e-9));
        ASSERT_NEAR(static_cast<double>(step_mm), speed * k_tick_ns * 1e-9, 1e-9);
        for (double const pitch_deg : taperPitchesDeg()) {
            WeaponAim const aim = aimAt(pitch_deg);
            double const k = walkLookScale(std::asin(aim.frame.z));
            ASSERT_GT(k, 0.0);
            ASSERT_LT(k, 1.0);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
            PlayerState state = walking(suit, speed, 0.0);
            BodyMotionHold hold;
            double previous = 0.0;
            bool in_stance = false;
            int stances = 0;
            int stance_ticks = 0;
            Vec3<Length> first{};
            Length worst{};
            for (int t = 0; t < 1000 && stances < 2; ++t) {
                state.live.body.position.x += step_mm * mm;
                BodyMotion const m = resolveBodyMotion(hold, state, aim, k_t0 + t * k_tick_ns);
                bool const settled = t * k_tick_ns > 3 * k_body_motion_snap_ns;
                Vec3<Length> const foot = torsoSkeletonPose(state, aim.frame, m)
                                              .bones[toUnderlying(Bone::k_right_foot)]
                                              .origin;
                if (settled && m.stride_phase < previous) {
                    in_stance = true;
                    first = foot;
                    stance_ticks = 0;
                } else if (in_stance && m.stride_phase >= 0.5) {
                    in_stance = false;
                    ++stances;
                }
                if (in_stance) {
                    Length const body_moved = static_cast<double>(stance_ticks) * step_mm * mm;
                    Vec3<Length> const expected{body_moved * (1.0 - k), 0.0 * mm, 0.0 * mm};
                    worst = std::max(worst, magnitude(foot - first - expected));
                    ++stance_ticks;
                }
                previous = m.stride_phase;
            }
            EXPECT_EQ(stances, 2);
            EXPECT_LT(worst, 5.0 * mm);
        }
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
        PlayerState const state = walking(suit, legLimitedMmS(suit) * 3.0, 0.0);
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
            EXPECT_QUANTITY_NEAR(m.stride_forward, level.stride_forward * k, 1e-9 * mm);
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

// Whether every stance position of `leg_foot` under `m` (stride and drop) puts the foot on its
// target: the stance rate torsoSkeletonPose promises within reach holds against mid stance.
bool stanceInReach(PlayerState const& state, BodyMotion m, Bone leg_foot) {
    Vec3<double> const aim = aimAt(0.0).frame;
    BoneFrame const t =
        torsoSkeletonPose(state, aim, BodyMotion{}).bones[toUnderlying(Bone::k_pelvis)];
    Vec3<Length> const per_phase = (t.forward * m.stride_forward + t.right * m.stride_right) * -4.0;
    double const shift = leg_foot == Bone::k_right_foot ? 0.0 : 0.5;
    auto const foot = [&](double u) {
        m.stride_phase = u + shift >= 1.0 ? u + shift - 1.0 : u + shift;
        return torsoSkeletonPose(state, aim, m).bones[toUnderlying(leg_foot)].origin;
    };
    Vec3<Length> const mid = foot(0.25);
    for (int i = 0; i < 50; ++i) {
        double const u = i / 100.0;
        if (magnitude(foot(u) - mid - per_phase * (u - 0.25)) > 1e-6 * mm) return false;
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
// stance target of both feet is within reach; 10 mm less leaves one out of reach somewhere.
TEST(WalkDropTest, IsTheSmallestTenMmStepThatKeepsEveryStanceTargetInReach) {
    for (suit::SuitType const suit : k_suits) {
        double const speed = legLimitedMmS(suit) * 3.0;
        bool short_misses = false;
        for (int k = 0; k < 16; ++k) {
            double const a = k * std::numbers::pi / 8.0;
            PlayerState const state = walking(suit, speed * std::cos(a), speed * std::sin(a));
            BodyMotion m = bodyMotionTarget(state, aimAt(0.0));
            EXPECT_QUANTITY_NEAR(m.drop, walkDrop(suit), 1e-9 * mm);
            for (Bone const foot : {Bone::k_right_foot, Bone::k_left_foot}) {
                EXPECT_TRUE(stanceInReach(state, m, foot))
                    << suit::name(suit) << " direction " << k << " foot " << toUnderlying(foot);
                BodyMotion shallower = m;
                shallower.drop = walkDrop(suit) - 10.0 * mm;
                if (!stanceInReach(state, shallower, foot)) short_misses = true;
            }
        }
        EXPECT_TRUE(short_misses) << suit::name(suit) << ": 10 mm less keeps every stance in reach";
    }
}

TEST(BodyMotionTargetStrideTest, ThePhaseIsAlwaysZero) {
    for (suit::SuitType const suit : k_suits) {
        for (PlayerState const& state :
             {grounded(suit), walking(suit, 1500.0, 700.0), airborne(suit, 9000.0, 0.0)}) {
            EXPECT_EQ(bodyMotionTarget(state, aimAt(-20.0)).stride_phase, 0.0);
        }
    }
}

// --- approachBodyMotion: the stride fields ---

TEST(ApproachBodyMotionStrideTest, ThePhaseStaysAndTheAmplitudesApproachLikeTheOtherFields) {
    BodyMotion from = k_from;
    from.stride_phase = 0.3;
    from.stride_forward = 120.0 * mm;
    from.stride_right = -40.0 * mm;
    from.stride_lift = 10.0 * mm;
    BodyMotion to = k_to;
    to.stride_phase = 0.0;
    to.stride_forward = -60.0 * mm;
    to.stride_right = 80.0 * mm;
    to.stride_lift = 50.0 * mm;
    for (std::int64_t const elapsed :
         {std::int64_t{-5}, std::int64_t{0}, k_frame, std::int64_t{400'000'000}}) {
        BodyMotion const m = approachBodyMotion(from, to, elapsed);
        SCOPED_TRACE(elapsed);
        EXPECT_EQ(m.stride_phase, from.stride_phase);
        double const share = (m.root_pitch - from.root_pitch) / (to.root_pitch - from.root_pitch);
        for (auto const field :
             {&BodyMotion::stride_forward, &BodyMotion::stride_right, &BodyMotion::stride_lift}) {
            EXPECT_QUANTITY_NEAR(m.*field, from.*field + (to.*field - from.*field) * share,
                                 1e-9 * mm);
        }
    }
}

// --- resolveBodyMotion: the phase ---

PlayerState walker(std::uint64_t id, double vx_mm_s, double vy_mm_s = 0.0) {
    PlayerState state = walking(suit::SuitType::k_medium, vx_mm_s, vy_mm_s);
    state.spawn.agent_id = id;
    return state;
}

// The phase advance resolveBodyMotion documents for `state` over `elapsed_ns`, before wrapping.
double phaseAdvance(PlayerState const& state, std::int64_t elapsed_ns) {
    BodyMotion const target = bodyMotionTarget(state, aimAt(0.0));
    double const a_t = std::hypot(target.stride_forward.numerical_value_in(mm),
                                  target.stride_right.numerical_value_in(mm));
    double const speed =
        std::hypot(static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
                   static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)));
    return speed * (static_cast<double>(elapsed_ns) * 1e-9) / (4.0 * a_t);
}

TEST(BodyMotionHoldStrideTest, AFirstCallAndASnapGiveThePhaseZero) {
    BodyMotionHold hold;
    PlayerState const state = walker(3, 1400.0, 300.0);
    EXPECT_EQ(resolveBodyMotion(hold, state, aimAt(0.0), k_t0).stride_phase, 0.0);
    EXPECT_GT(resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + k_frame).stride_phase, 0.0);
    EXPECT_EQ(resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + k_frame + k_body_motion_snap_ns + 1)
                  .stride_phase,
              0.0);
    EXPECT_EQ(resolveBodyMotion(hold, state, aimAt(0.0), k_t0).stride_phase, 0.0);
}

TEST(BodyMotionHoldStrideTest, ThePhaseAdvancesByGroundDistanceOverFourHalfSteps) {
    for (auto const [vx, vy] : std::vector<std::pair<double, double>>{
             {400.0, 0.0}, {1400.0, 300.0}, {-900.0, 0.0}, {0.0, 6000.0}}) {
        BodyMotionHold hold;
        PlayerState const state = walking(suit::SuitType::k_medium, vx, vy);
        static_cast<void>(resolveBodyMotion(hold, state, aimAt(0.0), k_t0));
        double const expected = phaseAdvance(state, k_frame);
        ASSERT_LT(expected, 1.0);
        double const phase =
            resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + k_frame).stride_phase;
        EXPECT_NEAR(phase, expected, 1e-9) << vx << "," << vy;
        double const again =
            resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + 2 * k_frame).stride_phase;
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
    double const phase = resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + elapsed).stride_phase;
    EXPECT_GE(phase, 0.0);
    EXPECT_LT(phase, 1.0);
    EXPECT_NEAR(phase, advance - std::floor(advance), 1e-9);
    // Every tick of a long walk stays in [0, 1).
    double previous = phase;
    int wraps = 0;
    for (int t = 1; t <= 600; ++t) {
        double const p =
            resolveBodyMotion(hold, state, aimAt(0.0), k_t0 + elapsed + t * k_frame).stride_phase;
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
    double const walked =
        resolveBodyMotion(hold, walker(3, 1400.0), aimAt(0.0), k_t0 + k_frame).stride_phase;
    ASSERT_GT(walked, 0.0);
    for (int t = 2; t < 40; ++t) {
        EXPECT_EQ(
            resolveBodyMotion(hold, walker(3, 0.0), aimAt(0.0), k_t0 + t * k_frame).stride_phase,
            walked);
    }
}

TEST(BodyMotionHoldStrideTest, TwoAgentsPhasesAreIndependent) {
    BodyMotionHold hold;
    static_cast<void>(resolveBodyMotion(hold, walker(1, 1400.0), aimAt(0.0), k_t0));
    static_cast<void>(resolveBodyMotion(hold, walker(2, 0.0), aimAt(0.0), k_t0));
    double const a =
        resolveBodyMotion(hold, walker(1, 1400.0), aimAt(0.0), k_t0 + k_frame).stride_phase;
    double const b =
        resolveBodyMotion(hold, walker(2, 0.0), aimAt(0.0), k_t0 + k_frame).stride_phase;
    EXPECT_NEAR(a, phaseAdvance(walker(1, 1400.0), k_frame), 1e-9);
    EXPECT_EQ(b, 0.0);
    EXPECT_EQ(heldBodyMotion(hold, 1).stride_phase, a);
}

// Criterion 3: walking at a steady speed with settled amplitudes, a stance foot's world position
// (the posed foot origin; the pose follows the body's position) stays within 5 mm over its
// stance: the body's advance and the foot's backward motion cancel (walkDrop keeps every stance
// target within the leg's reach; bodyMotionTarget's walking promise).
TEST(BodyMotionHoldStrideTest, AtASteadyWalkAStanceFootStaysPutInTheWorld) {
    constexpr std::int64_t k_tick_ns = 10'000'000;
    for (suit::SuitType const suit : k_suits) {
        double const leg_limited = legLimitedMmS(suit);
        for (double const speed : {std::round(leg_limited / 200.0) * 100.0,
                                   std::round(leg_limited / 100.0) * 100.0 + 500.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " speed " << speed);
            ASSERT_GT(speed, minWalkMmS());
            PlayerState state = walking(suit, speed, 0.0);
            auto const step_mm = static_cast<std::int32_t>(std::lround(speed * k_tick_ns * 1e-9));
            ASSERT_NEAR(static_cast<double>(step_mm), speed * k_tick_ns * 1e-9, 1e-9);
            BodyMotionHold hold;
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
                if (settled && m.stride_phase < previous) {
                    in_stance = true;
                    first = foot;
                } else if (in_stance && m.stride_phase >= 0.5) {
                    in_stance = false;
                    ++stances;
                }
                if (in_stance) widest = std::max(widest, magnitude(foot - first));
                previous = m.stride_phase;
            }
            EXPECT_EQ(stances, 2);
            EXPECT_LT(widest, 5.0 * mm);
        }
    }
}

// --- applyLookPose ---

TEST(ApplyLookPoseTest, WithoutARootPitchTheLookFieldsAreLookPosesExactly) {
    for (int pitch_deg = -95; pitch_deg <= 95; ++pitch_deg) {
        double const theta = pitch_deg * k_deg;
        BodyMotion const m = applyLookPose(BodyMotion{}, theta);
        LookPose const pose = lookPose(theta);
        EXPECT_EQ(m.torso_pitch, pose.torso_pitch) << pitch_deg;
        EXPECT_EQ(m.head_pitch, pose.head_pitch) << pitch_deg;
    }
}

TEST(ApplyLookPoseTest, EveryOtherFieldIsCopiedBitForBit) {
    BodyMotion const in{.root_pitch = 0.11,
                        .root_roll = -0.07,
                        .torso_pitch = 0.9,
                        .head_pitch = -0.9,
                        .drop = 37.5 * mm,
                        .stride_phase = 0.3,
                        .stride_forward = 120.25 * mm,
                        .stride_right = -40.5 * mm,
                        .stride_lift = 30.0 * mm,
                        .foot_pitch = 0.05,
                        .foot_roll = -0.02,
                        .board_roll = 0.13,
                        .foot_lift = 12.0 * mm};
    for (double const pitch_deg : {-89.0, -30.0, 0.0, 45.0, 89.0}) {
        BodyMotion out = applyLookPose(in, pitch_deg * k_deg);
        out.torso_pitch = in.torso_pitch;
        out.head_pitch = in.head_pitch;
        EXPECT_EQ(out, in) << pitch_deg;
    }
}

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

}  // namespace
}  // namespace unbound
