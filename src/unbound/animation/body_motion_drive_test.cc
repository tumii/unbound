// PLAN-body-motion: animation/body_motion_drive.hpp against its Doxygen: crouchDrop's bounds, the
// target motion's input classes, the smoothing and the per-agent hold. Relations only; no angle,
// time or drop value of today's tables is asserted.
#include "src/unbound/animation/body_motion_drive.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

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
    state.suit_type = suit;
    state.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.body.prev_position = state.body.position;
    state.body.grounded = true;
    return state;
}

PlayerState airborne(suit::SuitType suit, double vx_mm_s, double vy_mm_s, double vz_mm_s = 0.0) {
    PlayerState state = grounded(suit);
    state.body.grounded = false;
    state.body.velocity =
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

TEST(CrouchDropTest, IsPositiveAMultipleOfTenMmAndAtMostTheCap) {
    for (suit::SuitType const suit : k_suits) {
        Length const drop = crouchDrop(suit);
        SCOPED_TRACE(suit::name(suit));
        EXPECT_GT(drop, 0.0 * mm);
        double const tens = drop.numerical_value_in(mm) / 10.0;
        EXPECT_EQ(tens, std::round(tens));
        Length const cap =
            MilliMeterF64{suit::describe(suit).height} * k_crouch_drop_cap_percent / 100.0;
        EXPECT_LE(drop, cap);
    }
}

// --- bodyMotionTarget: the look ---

TEST(BodyMotionTargetTest, ALevelAimOnTheGroundWithoutSkisIsTheZeroMotion) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        expectSameMotion(BodyMotion{}, bodyMotionTarget(grounded(suit), aimAt(0.0)));
    }
}

TEST(BodyMotionTargetTest, TheTorsoIsUprightAtALevelLookAndBendsMoreTheFurtherItLooksEitherWay) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = grounded(suit);
        EXPECT_EQ(bodyMotionTarget(state, aimAt(0.0)).torso_pitch, 0.0);
        for (double const sign : {-1.0, 1.0}) {
            double previous = 0.0;
            for (double pitch_deg = 5.0; pitch_deg <= 90.0; pitch_deg += 5.0) {
                double const torso = bodyMotionTarget(state, aimAt(sign * pitch_deg)).torso_pitch;
                EXPECT_GT(torso, previous) << suit::name(suit) << " pitch " << sign * pitch_deg;
                previous = torso;
            }
        }
    }
}

// The head bone's world pitch is the look's pitch times the head share, clamped to the head
// limit, whether the torso bends or the body leans forward (root_roll zero).
TEST(BodyMotionTargetTest, TheHeadsWorldPitchIsTheClampedShareOfTheLook) {
    for (suit::SuitType const suit : k_suits) {
        for (PlayerState const& state :
             {grounded(suit),
              airborne(suit, k_air_lean_full_speed.numerical_value_in(mm / s) / 2.0, 0.0)}) {
            for (double pitch_deg = -89.0; pitch_deg <= 89.0; pitch_deg += 1.0) {
                WeaponAim const aim = aimAt(pitch_deg);
                BodyMotion const motion = bodyMotionTarget(state, aim);
                ASSERT_EQ(motion.root_roll, 0.0);
                double const theta = std::asin(aim.frame.z);
                double const expected =
                    std::clamp(theta * k_head_look_share, -k_head_look_limit, k_head_look_limit);
                EXPECT_NEAR(headWorldPitch(state, aim, motion), expected, 1e-9)
                    << suit::name(suit) << " pitch " << pitch_deg;
            }
        }
    }
}

// Either side of the pitch where the head clamp starts: below it the head follows the look, past
// it the head holds the limit.
TEST(BodyMotionTargetTest, PastTheClampPitchTheHeadHoldsItsLimitOnBothSides) {
    double const clamp_theta = k_head_look_limit / k_head_look_share;
    ASSERT_LT(clamp_theta, std::numbers::pi / 2.0);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = grounded(suit);
        for (double const sign : {-1.0, 1.0}) {
            auto const head = [&](double theta) {
                WeaponAim const aim = aimAt(sign * theta / k_deg);
                return headWorldPitch(state, aim, bodyMotionTarget(state, aim));
            };
            double const below = head(clamp_theta - 2.0 * k_deg);
            double const at = head(clamp_theta);
            double const beyond = head(clamp_theta + 2.0 * k_deg);
            double const further = head(std::numbers::pi / 2.0 - 1.0 * k_deg);
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " sign " << sign);
            EXPECT_LT(std::abs(below), std::abs(at));
            EXPECT_NEAR(at, sign * k_head_look_limit, 1e-9);
            EXPECT_NEAR(beyond, sign * k_head_look_limit, 1e-9);
            EXPECT_NEAR(further, sign * k_head_look_limit, 1e-9);
        }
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
        for (int flag = 0; flag < 3; ++flag) {
            PlayerState state = flying;
            state.body.grounded = flag == 0;
            state.body.structure_supported = flag == 1;
            state.body.wall_supported = flag == 2;
            BodyMotion const held = bodyMotionTarget(state, aimAt(0.0));
            EXPECT_EQ(held.root_pitch, 0.0) << suit::name(suit) << " flag " << flag;
            EXPECT_EQ(held.root_roll, 0.0) << suit::name(suit) << " flag " << flag;
        }
    }
}

TEST(BodyMotionTargetTest, SkiingCrouchesByTheSuitsDropAndNotSkiingDoesNot) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = grounded(suit);
        EXPECT_QUANTITY_EQ(bodyMotionTarget(state, aimAt(10.0)).drop, 0.0 * mm);
        state.body.skiing = true;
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
        other.agent_id = 17;
        other.loadout.weapons = defaultLoadout(suit).weapons;
        other.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        other.arm.item = ArmItem::k_weapon;
        other.body.position = Vec3Point<ExactLength>{-5000 * mm, 9000 * mm, 40 * mm};
        for (double const pitch_deg : {-60.0, 0.0, 35.0}) {
            SCOPED_TRACE(::testing::Message() << suit::name(suit) << " pitch " << pitch_deg);
            expectSameMotion(bodyMotionTarget(base, aimAt(pitch_deg)),
                             bodyMotionTarget(other, aimAt(pitch_deg)));
        }
    }
}

// --- the waist under the standing target (PLAN-body-motion fix round 1) ---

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
            Length const a = MilliMeterF64{p.abdomen_half.forward} * side;
            Length const c = MilliMeterF64{p.chest_half.forward} * side;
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
            EXPECT_LE(dot(rel, chest.up), 2.0 * MilliMeterF64{p.chest_half.up} + 1e-6 * mm);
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
    state.agent_id = id;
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

}  // namespace
}  // namespace unbound
